// v22.2: mundo dos scripts (ver world_rt.h). Tabela de natives e regras de acoes/mensagens/percepcao adaptadas do open-vanburen
// (MIT, src/game/world.cpp) e conferidas na desmontagem anotada dos .amx da demo (tools/py/f3vb/amxnames.py).
#include "world_rt.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace f3v::wrt {

namespace {
constexpr float kPi = 3.14159265358979f;
float as_f(std::int32_t v) { float f; std::memcpy(&f, &v, 4); return f; }
std::int32_t as_i(float f) { std::int32_t v; std::memcpy(&v, &f, 4); return v; }
std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a'); return s; }
bool read_vec(f3vb::amx::Machine& m, std::int32_t addr, float v[3]) {
    for (int i = 0; i < 3; ++i) { const auto c = m.read_cell(addr + 4 * i); if (!c) return false; v[i] = as_f(*c); }
    return true;
}
void write_vec(f3vb::amx::Machine& m, std::int32_t addr, float x, float y, float z) {
    m.write_cell(addr, as_i(x)); m.write_cell(addr + 4, as_i(y)); m.write_cell(addr + 8, as_i(z));
}
int deg_of(float dx, float dz) { int d = static_cast<int>(std::lround(std::atan2(dx, dz) * 180.f / kPi)); return ((d % 360) + 360) % 360; }
bool point_in_poly(const std::vector<float>& p, float x, float z) {
    bool in = false;
    const std::size_t n = p.size() / 2;
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const float xi = p[2 * i], zi = p[2 * i + 1], xj = p[2 * j], zj = p[2 * j + 1];
        if (((zi > z) != (zj > z)) && (x < (xj - xi) * (z - zi) / (zj - zi + 1e-9f) + xi)) in = !in;
    }
    return in;
}
std::uint32_t rgb_of(const std::vector<std::int32_t>& a, std::size_t k, std::uint32_t def) {
    if (a.size() < k + 3) return def;
    return (static_cast<std::uint32_t>(a[k] & 255) << 16) | (static_cast<std::uint32_t>(a[k + 1] & 255) << 8) | static_cast<std::uint32_t>(a[k + 2] & 255);
}
bool wildcard(const std::string& pat, const std::string& s) {
    std::size_t pi = 0, si = 0, star = std::string::npos, mark = 0;
    while (si < s.size()) {
        if (pi < pat.size() && pat[pi] == s[si]) { ++pi; ++si; }
        else if (pi < pat.size() && pat[pi] == '*') { star = pi++; mark = si; }
        else if (star != std::string::npos) { pi = star + 1; si = ++mark; }
        else return false;
    }
    while (pi < pat.size() && pat[pi] == '*') ++pi;
    return pi == pat.size();
}
}  // namespace

std::int32_t World::rnd(std::int32_t lo, std::int32_t hi) {
    if (hi < lo) std::swap(lo, hi);
    rng_ = rng_ * 1664525u + 1013904223u;
    return lo + static_cast<std::int32_t>((rng_ >> 8) % static_cast<std::uint32_t>(hi - lo + 1));
}

void World::clear() { ents_.clear(); by_map_.clear(); by_id_.clear(); msgs_.clear(); lists_.clear(); team_att_.clear(); squad_att_.clear(); map_ = nullptr; }

Ent* World::find(std::int32_t id) {
    if (id >= kEntBase && id < kPlayerId) return by_map(id - kEntBase);
    if (id == kPlayerId) return ents_.empty() ? nullptr : ents_[0].get();
    if (id == kMapScriptId) return ents_.size() > 1 ? ents_[1].get() : nullptr;
    const auto it = by_id_.find(id);
    return it == by_id_.end() ? nullptr : it->second;
}
std::size_t World::scripted() const { std::size_t n = 0; for (const auto& e : ents_) if (e->si) ++n; return n; }

bool World::pos(const Ent& e, float p[3], float& yaw) {
    if (host.get && host.get(e.id, p, yaw)) return true;
    p[0] = e.fallback_pos[0]; p[1] = e.fallback_pos[1]; p[2] = e.fallback_pos[2]; yaw = e.fallback_yaw;
    return e.kind != Kind::MapScript && e.kind != Kind::Zone;
}

void World::attach(Ent& e, const std::string& stem_in, const ScriptReader& read) {
    std::string stem = stem_in;
    if (stem.size() > 4 && lower(stem.substr(stem.size() - 4)) == ".amx") stem.resize(stem.size() - 4);
    if (stem.empty() || stem == "<No Script>") return;
    std::vector<std::uint8_t> bytes;
    if (!read || !read(stem, bytes)) { if (host.log && e.kind != Kind::MapScript) host.log("mundo: script " + stem + " nao achado (" + e.instance + ")"); return; }
    std::string err;
    e.si = ScriptInstance::from_bytes(bytes, stem, e.id, 1234u + static_cast<std::uint32_t>(e.id), err);
    if (!e.si) { if (host.log) host.log("mundo: script " + stem + ": " + err); return; }
    e.script_name = stem;
    const std::int32_t id = e.id;
    e.si->host->world = [this, id](const std::string& n, const std::vector<std::int32_t>& a, f3vb::amx::Machine& m, std::int32_t& ret) {
        const bool ok = native(find(id), n, a, m, ret);
        if (trace && id == trace && host.log && n.rfind("float", 0) != 0 && n != "Myself") host.log("  -> " + std::to_string(ret));
        return ok;
    };
}

void World::load(const MapData& map, const std::string& map_stem, const std::vector<Proto>& protos, const ScriptReader& read) {
    clear();
    map_ = &map; map_stem_ = map_stem;
    auto pc = std::make_unique<Ent>(); pc->id = kPlayerId; pc->kind = Kind::Player; pc->instance = "Protagonist"; pc->team = 1;
    pc->squad = 1;   // v23.2 (HIPOTESE): o grupo do jogador e um esquadrao (o OnAttacked dos bichos faz SetSquadAttitude(esquadrao do atacante, o seu, 3); com 0 ninguem virava inimigo)
    ents_.push_back(std::move(pc));
    // v23.5: o script do PROTAGONISTA (Scripts/AMX/Player.amx). No original o objeto que recebe uma pericia (UseSkill) manda a mensagem 2
    // para quem a usou; o OnMessage do Player.amx confere o kit NA MAO (IsItemEquipped "KitsTool_Kit.ITM" / "KitsFirst_Aid_Kit.ITM" /
    // "KitsSecurity_Kit.ITM") e responde 3 ao objeto, que entao age; sem o kit mostra 845/847/846 em vermelho (DisplayStringRef 255,0,0).
    // So o OnMessage dele roda aqui (o OnCreate monta times que o motor ja monta).
    attach(*ents_.back(), "Player", read);
    auto ms = std::make_unique<Ent>(); ms->id = kMapScriptId; ms->kind = Kind::MapScript; ms->instance = map_stem;
    ents_.push_back(std::move(ms));
    attach(*ents_.back(), map_stem, read);
    by_map_.assign(map.entities.size(), nullptr);
    for (std::size_t i = 0; i < map.entities.size(); ++i) {
        const MapEntity& me = map.entities[i];
        auto e = std::make_unique<Ent>();
        e->id = kEntBase + static_cast<std::int32_t>(i); e->map_idx = static_cast<int>(i);
        e->instance = me.instance; e->display = me.name; e->prototype = me.prototype;
        e->fallback_pos[0] = me.pos[0]; e->fallback_pos[1] = me.pos[1]; e->fallback_pos[2] = me.pos[2]; e->fallback_yaw = me.yaw;
        if (i < protos.size()) {
            const Proto& p = protos[i];
            e->kind = p.kind; e->team = p.team; e->race = p.race; e->gender = p.gender; e->locked = p.locked;
            for (int k = 0; k < 7; ++k) e->special[k] = p.special[k];
        }
        for (const std::string& it : me.items) if (!(it.size() > 4 && lower(it.substr(it.size() - 4)) == ".veg")) e->cargo.push_back(it);
        by_map_[i] = e.get();
        ents_.push_back(std::move(e));
        attach(*ents_.back(), me.script, read);
    }
    std::int32_t zid = kZoneBase;
    for (const MapTrigger& t : map.triggers) {
        if (t.kind != 1 || t.target.empty() || t.pts.size() < 3) continue;
        auto z = std::make_unique<Ent>(); z->id = zid++; z->kind = Kind::Zone; z->instance = t.target;
        for (const Vec3f& v : t.pts) { z->zone.push_back(v[0]); z->zone.push_back(v[2]); }
        by_id_[z->id] = z.get();
        ents_.push_back(std::move(z));
        attach(*ents_.back(), t.target, read);
    }
}

void World::load_globals(const std::string& text) {
    std::size_t p = 0;
    while (p < text.size()) {
        std::size_t q = text.find('\n', p); if (q == std::string::npos) q = text.size();
        std::string line = text.substr(p, q - p); p = q + 1;
        if (const std::size_t c = line.find(';'); c != std::string::npos) line.resize(c);
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos || line[0] == '[') continue;
        auto trim = [](std::string s) { while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back(); std::size_t i = 0; while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i; return s.substr(i); };
        const std::string k = trim(line.substr(0, eq));
        if (!k.empty()) globals[k] = std::atoi(trim(line.substr(eq + 1)).c_str());
    }
}

void World::start() {
    for (auto& e : ents_) if (e->si && e->kind != Kind::Player) { std::int32_t r; call(e->id, "OnCreate", {time_ms}, r); }
}

bool World::has_public(std::int32_t id, const std::string& fn) { Ent* e = find(id); return e && e->si && e->si->prog->find_public(fn) >= 0; }

bool World::call(std::int32_t id, const std::string& fn, const std::vector<std::int32_t>& args, std::int32_t& ret) {
    Ent* e = find(id);
    ret = 0;
    if (!e || !e->si) return false;
    const int i = e->si->prog->find_public(fn);
    if (i < 0) return false;
    e->si->vm->set_instruction_limit(1'500'000);
    if (trace && id == trace && host.log) {                              // depuracao: as funcoes do script chamadas (endereco em celulas, como o .dis)
        if (host.log) host.log("  " + fn + "(...)");
        e->si->vm->on_call_user = this;
        e->si->vm->on_call = [](void* u, std::int32_t a) { static_cast<World*>(u)->host.log("  call " + std::to_string(a / 4)); };
    } else e->si->vm->on_call = nullptr;
    ++call_depth_;
    const f3vb::amx::Err r = e->si->vm->call(i, std::span<const std::int32_t>(args.data(), args.size()), &ret);
    --call_depth_;
    if (r != f3vb::amx::Err::None) {
        ++vm_errors;
        if (host.log && vm_errors < 40) host.log("mundo: erro " + std::string(f3vb::amx::err_name(r)) + " em " + e->script_name + "::" + fn + " (" + e->instance + ")");
        return false;
    }
    return true;
}

int World::attitude(int a, int b) const {
    if (a == b && a) return 1;
    const auto it = team_att_.find({a, b});
    return it == team_att_.end() ? 0 : it->second;
}
bool World::enemies(std::int32_t a, std::int32_t b) {
    Ent* x = find(a); Ent* y = find(b);
    if (!x || !y) return false;
    if (attitude(x->team, y->team) == 3 || attitude(y->team, x->team) == 3) return true;
    if (x->squad && y->squad) { const auto it = squad_att_.find({x->squad, y->squad}); if (it != squad_att_.end() && it->second == 3) return true; }
    return false;
}
bool World::player_scripted() { Ent* p = find(kPlayerId); return p && (p->has_cur || !p->queue.empty()); }

int World::ai_state(std::int32_t id) {
    (void)id;
    return -1;
}

std::vector<World::SkillOption> World::usable_skills(std::int32_t id) {
    std::vector<SkillOption> out;
    Ent* e = find(id);
    if (!e || !e->si || e->destroyed || !e->active) return out;
    const int pi = e->si->prog->find_public("GetUsableSkills");
    if (pi < 0) return out;
    auto& vm = *e->si->vm;
    vm.heap_reset();
    const auto arr = vm.heap_alloc(26);
    if (!arr) return out;
    for (int i = 0; i < 26; ++i) vm.write_cell(*arr + i * 4, 0);   // v23.1: o heap nao vem zerado: sem isto sobravam entradas de chamadas antigas (lista crescendo, "PE")
    vm.preserve_heap = true;
    std::int32_t r = 0;
    const std::int32_t args[1] = {*arr};
    vm.set_instruction_limit(1'500'000);
    const auto err = vm.call(pi, std::span<const std::int32_t>(args, 1), &r);
    vm.preserve_heap = false;
    if (err != f3vb::amx::Err::None) { ++vm_errors; return out; }
    for (int i = 0; i < 26; i += 2) {
        const auto sr = vm.read_cell(*arr + i * 4), sk = vm.read_cell(*arr + (i + 1) * 4);
        if (!sr || !*sr) break;
        SkillOption o; o.strref = *sr; o.skill = sk ? *sk : 0; o.label = host.text ? host.text(*sr) : std::string();
        out.push_back(o);
    }
    return out;
}
bool World::player_has_script() const { return !ents_.empty() && ents_[0]->kind == Kind::Player && ents_[0]->si; }
bool World::use_skill(std::int32_t id, std::int32_t skill) {
    std::int32_t r = 0;
    if (player_has_script()) {                       // v23.5: o caminho do original (objeto -> 2 -> Player.amx confere o kit -> 3 -> objeto)
        const bool ok = call(id, "UseSkill", {kPlayerId, skill}, r);
        deliver();
        return ok;
    }
    const std::size_t before = msgs_.size();
    const bool ok = call(id, "UseSkill", {id, skill}, r);
    for (std::size_t i = before; i < msgs_.size(); ++i) if (msgs_[i].id == 2) msgs_[i].id = 3;   // (open-vanburen) os OnMessage so tratam o 3
    deliver();
    return ok;
}

void World::send(std::int32_t to, std::int32_t from, std::int32_t msg, const std::vector<std::int32_t>& args) { msgs_.push_back(Msg{to, from, msg, args}); }

void World::deliver() {
    int guard = 256;
    while (!msgs_.empty() && guard-- > 0) {
        Msg m = msgs_.front(); msgs_.pop_front();
        Ent* t = find(m.to);
        if (!t || t->destroyed || !t->si) continue;
        cur_args_ = m.args;
        std::int32_t r;
        call(t->id, "OnMessage", {m.from, m.id}, r);
    }
}

void World::notify_damage(std::int32_t target, std::int32_t source, int amount) {
    std::int32_t r;
    if (amount > 0) call(target, "OnDamage", {time_ms, source, amount, 0}, r);   // ve a vida de ANTES do golpe (escolhe a voz "e morre")
}
void World::notify_death(std::int32_t id) {
    Ent* e = find(id);
    if (!e) return;
    e->queue.clear(); e->has_cur = false;
    std::int32_t r; call(id, "OnDeath", {time_ms}, r);
}
// HIPOTESE (a regra da engine nao e conhecida): o alvo recebe OnAttacked e tambem quem tem script e esta a ate 40 unidades
// (o OnAttacked do Armstrong trata "atacaram um aliado" e "eu ataquei": e assim que ele defende o jogador).
void World::notify_attack(std::int32_t attacker, std::int32_t target, bool hit, int dmg) {
    if (frozen) { if (!hit && host.missed) host.missed(attacker, target); return; }
    float tp[3]; if (!pos(target, tp)) return;
    std::int32_t r;
    call(target, "OnAttacked", {attacker, target, hit ? 1 : 0, 0, dmg}, r);
    for (auto& e : ents_) {
        if (e->id == target || e->kind != Kind::Critter || !e->si || !e->active || e->destroyed) continue;
        if (host.dead && host.dead(e->id)) continue;
        float p[3], y; if (!pos(*e, p, y)) continue;
        if (std::hypot(p[0] - tp[0], p[2] - tp[2]) > 40.f) continue;
        call(e->id, "OnAttacked", {attacker, target, hit ? 1 : 0, 0, dmg}, r);
    }
}

// ------------------------------------------------------------------------------------------------ acoes
void World::finish(Ent& e) {
    if (e.has_cur && (e.cur.type == Action::Attack || e.cur.type == Action::JustAttack) && host.attack_end) host.attack_end(e.id);
    e.has_cur = false; e.started = false;
}

void World::begin(Ent& e) {
    e.cur = e.queue.front(); e.queue.pop_front(); e.has_cur = true; e.action_t = e.cur.seconds; e.move_t = 0; e.started = true;
    Action& a = e.cur;
    switch (a.type) {
        case Action::MoveToPos: {
            // HIPOTESE: o modo -1 (todos os scripts da demo) = "o padrao da engine"; aqui corre quando o destino esta a mais de 12 unidades
            // (o Armstrong acompanha o jogador correndo, como na demo, em vez de ficar para tras andando)
            float me[3], y; const bool far = pos(e, me, y) && std::hypot(a.x - me[0], a.z - me[2]) > 12.f;
            if (!host.move || !host.move(e.id, a.x, a.z, a.run != 0 || far)) e.has_cur = false;
            break;
        }
        case Action::MoveToEnt: {
            float tp[3];
            float me[3], y; const bool far = pos(e, me, y) && pos(a.target, tp) && std::hypot(tp[0] - me[0], tp[2] - me[2]) > 12.f;
            if (!pos(a.target, tp) || !host.move || !host.move(e.id, tp[0], tp[2], a.run != 0 || far)) { e.has_cur = false; break; }
            a.x = tp[0]; a.z = tp[2];
            break;
        }
        case Action::Wander: {
            bool ok = false;
            for (int t = 0; t < 10 && !ok; ++t) {
                const float fx = a.x + (a.x2 - a.x) * static_cast<float>(rnd(0, 999)) / 1000.f, fz = a.z + (a.z2 - a.z) * static_cast<float>(rnd(0, 999)) / 1000.f;
                if (host.walkable && !host.walkable(fx, fz)) continue;
                ok = host.move && host.move(e.id, fx, fz, false);
            }
            if (!ok) e.has_cur = false;
            break;
        }
        case Action::PlayAnim:
            if (e.kind == Kind::Door) { if (host.door) host.door(e.id, true); e.action_t = 1.5f; break; }
            { const float s = host.play_anim ? host.play_anim(e.id, a.a, a.b) : 0.f; e.action_t = s > 0.f ? s : 1.5f; }
            break;
        case Action::Attack: case Action::JustAttack: {
            const int r = host.attack ? host.attack(e.id, a.target, a.type == Action::Attack, true) : -1;
            if (r != 0) finish(e);
            break;
        }
        case Action::Speech: {
            const std::string t = host.text ? host.text(a.a) : std::string();
            if (!t.empty() && host.speech) host.speech(e.id, t, a.seconds, static_cast<std::uint32_t>(a.b));
            break;
        }
        case Action::Kill: if (host.add_hp && host.hp) host.add_hp(e.id, -(host.hp(e.id) + 1), 0); e.has_cur = false; break;
        case Action::Send: msgs_.push_back(Msg{e.id, 0, a.a, {}}); e.has_cur = false; break;
        case Action::Wait: break;
    }
}

void World::step(Ent& e, float dt) {
    if (host.dead && host.dead(e.id)) { e.queue.clear(); e.has_cur = false; return; }
    if (!e.has_cur && !e.queue.empty()) begin(e);
    if (!e.has_cur) return;
    Action& a = e.cur;
    e.move_t += dt;
    switch (a.type) {
        case Action::Wait: case Action::PlayAnim: case Action::Speech:
            e.action_t -= dt; if (e.action_t <= 0) finish(e);
            break;
        case Action::MoveToPos: case Action::Wander:
            if (!host.moving || !host.moving(e.id) || e.move_t > 40.f) { if (host.stop && e.move_t > 40.f) host.stop(e.id); finish(e); }
            break;
        case Action::MoveToEnt: {
            float tp[3], me[3], y;
            if (!pos(a.target, tp) || !pos(e, me, y)) { finish(e); break; }
            if (std::hypot(tp[0] - me[0], tp[2] - me[2]) < std::max(3.f, a.seconds)) { if (host.stop) host.stop(e.id); finish(e); break; }
            if (std::hypot(tp[0] - a.x, tp[2] - a.z) > 2.f && std::fmod(e.move_t, 1.f) < dt) { a.x = tp[0]; a.z = tp[2]; if (host.move) host.move(e.id, a.x, a.z, a.run != 0); }
            if (!host.moving || !host.moving(e.id) || e.move_t > 30.f) finish(e);
            break;
        }
        case Action::Attack: case Action::JustAttack: {
            const int r = host.attack ? host.attack(e.id, a.target, a.type == Action::Attack, false) : -1;
            if (r != 0 || e.move_t > 10.f) finish(e);
            break;
        }
        default: finish(e); break;
    }
}

void World::zones() {
    float pp[3], y;
    Ent* pc = find(kPlayerId);
    if (!pc || !pos(*pc, pp, y)) return;
    std::vector<std::array<float, 2>> xz; if (host.others) host.others(xz);
    for (auto& z : ents_) {
        if (z->kind != Kind::Zone || z->zone.size() < 6) continue;
        bool in = point_in_poly(z->zone, pp[0], pp[2]); for (const auto& q : xz) in = in || point_in_poly(z->zone, q[0], q[1]);      // v24.3: qualquer jogador do grupo
        std::int32_t r;
        if (in && !z->inside) { z->inside = true; call(z->id, "OnEnter", {kPlayerId, time_ms}, r); }
        else if (!in && z->inside) { z->inside = false; call(z->id, "OnLeave", {kPlayerId, time_ms}, r); }
        // quem mais entra/sai (o gatilho do Vault espera o Armstrong: 00_Vault_Door_Trigger)
        for (auto& o : ents_) {
            if (o->kind != Kind::Critter || !o->active || o->destroyed) continue;
            float op[3], oy; if (!pos(*o, op, oy)) continue;
            const bool oin = point_in_poly(z->zone, op[0], op[2]);
            const std::int32_t key = -o->id;          // valores negativos em values marcam "esta dentro" (so nas zonas)
            const bool was = z->values.count(key) > 0;
            if (oin && !was) { z->values[key] = 1; call(z->id, "OnEnter", {o->id, time_ms}, r); }
            else if (!oin && was) { z->values.erase(key); call(z->id, "OnLeave", {o->id, time_ms}, r); }
        }
    }
}

// HIPOTESE do open-vanburen (regra da engine desconhecida): portas com script abrem sozinhas para NPCs andando a menos de 5,5 unidades
// e fecham 2,5 s depois que todos sairam (7 unidades).
void World::doors(float dt) {
    if (!host.door || !host.door_open) return;
    for (auto& d : ents_) {
        if (d->kind != Kind::Door || !d->si || d->locked) continue;
        float dp[3], y; if (!pos(*d, dp, y)) continue;
        bool near = false, any = false;
        for (auto& o : ents_) {
            if (o->kind != Kind::Critter || !o->active || o->destroyed) continue;
            if (host.dead && host.dead(o->id)) continue;
            float op[3], oy; if (!pos(*o, op, oy)) continue;
            const float dd = std::hypot(op[0] - dp[0], op[2] - dp[2]);
            if (dd < 5.5f && host.moving && host.moving(o->id)) near = true;
            if (dd < 7.f) any = true;
        }
        const bool open = host.door_open(d->id);
        if (near && !open) { host.door(d->id, true); d->auto_opened = true; d->auto_close_t = 0; }
        else if (open && d->auto_opened) { if (any) d->auto_close_t = 0; else if ((d->auto_close_t += dt) > 2.5f) { host.door(d->id, false); d->auto_opened = false; } }
        else if (!open) d->auto_opened = false;
    }
}

namespace { struct PendingDlg { bool on = false, walking = false; std::int32_t npc = 0; float t = 0; }; PendingDlg g_pdlg; }

void World::update(float dt) {
    if (frozen) return;
    call_seq0_ = action_seq_;                                            // v23.2: comeco do quadro (ver ClearActions)
    time_ms += static_cast<int>(std::lround(dt * 1000.f));
    const double now = time_ms / 1000.0;
    Ent* pc = find(kPlayerId);
    if (!pc) return;
    if (host.dead && host.dead(kPlayerId)) return;                       // fim de jogo: o mundo para (os scripts giram sem o protagonista)
    deliver();
    percept_t_ += dt;
    const bool perceive = percept_t_ >= 0.5f;
    if (perceive) percept_t_ = 0;
    float pp[3], py; pos(*pc, pp, py);
    for (std::size_t k = 0; k < ents_.size(); ++k) {
        Ent& e = *ents_[k];
        if (e.destroyed || !e.active || e.kind == Kind::Zone) continue;
        if (e.kind == Kind::Player) { if (player_scripted()) step(e, dt); continue; }
        if (e.has_cur || !e.queue.empty()) step(e, dt);                  // criaturas e tambem portas/objetos (o console da Mesa poe A_PlayAnim na porta)
        const bool dead = host.dead && host.dead(e.id);
        if (e.si && !dead && now >= e.next_update) { e.next_update = now + 0.1; std::int32_t r; call(e.id, "OnUpdate", {time_ms}, r); }
        // percepcao (mensagem 1 = "alguem esta por perto"; HIPOTESE do open-vanburen): inimigos do jogador recebem a cada 0,5 s a ate 60 unidades;
        // os outros so quando o jogador entra na distancia (rearma a mais de 70). Aliados (time do jogador / atitude 1) e os animais nao recebem:
        // v23.2: os coiotes (00_Animals_Coyote) tem a mesma IA dos cachorros de rua: "Need to investigate" -> estado 5, que nao tem tratador
        // (funcao vazia, conferido com o rastreio de CALL do script): ficavam parados para sempre no Spelunking. Agora: "00_Animals_*" fora.
        // v23.2: e quem tem Percepcao 0 (janelas e barris com script: GetPrimaryAttribute(e, 1) = 0) nao percebe ninguem. Com o esquadrao do
        // jogador (pc->squad = 1) a janela atacada virava "inimiga", recebia a mensagem 1 a cada 0,5 s e o tratador limpava o A_Wait/A_SendMessage
        // que a faz sumir depois de quebrar
        if (perceive && e.kind == Kind::Critter && !dead && e.si && e.special[1] > 0 && e.script_name.rfind("00_Animals_", 0) != 0 &&
            !(e.team && e.team == pc->team) && attitude(e.team, pc->team) != 1) {
            float p[3], y; pos(e, p, y);
            const float d = std::hypot(p[0] - pp[0], p[2] - pp[2]);
            if (trace == e.id && host.log) host.log("percepcao: " + e.instance + " dist " + std::to_string(d) + " percebe " + std::to_string(e.perceives) + " inimigo " + std::to_string(enemies(e.id, kPlayerId)));
            if (d < 60.f) {
                if (enemies(e.id, kPlayerId) || !e.perceives) {
                    msgs_.push_back(Msg{e.id, kPlayerId, 1, {}});
                    // v22.3 (HIPOTESE, conferida no codigo dos insurgentes): quem percebe alguem VIRA para ele. O StateSearch dos insurgentes
                    // e DoNothing e o combate so comeca com o alvo a +-20 graus da frente (CanDetect = 2, UpdateEntityLists 1x por segundo);
                    // sem virar, os insurgentes ficavam parados para sempre no estado 5 (bug "alguns comunistas nao atacam").
                    if (enemies(e.id, kPlayerId) && !e.has_cur && e.queue.empty() && host.set_yaw && (!host.los || host.los(p[0], p[2], pp[0], pp[2])))
                        host.set_yaw(e.id, std::atan2(pp[0] - p[0], pp[2] - p[2]));
                }
                e.perceives = true;
            }
            else if (d > 70.f) e.perceives = false;
        }
    }
    zones();
    doors(dt);
    deliver();
    // StartDialogue(npc, pc) de script: quem fala anda ate o jogador primeiro (Frank no Vault); desiste em 15 s
    if (g_pdlg.on) {
        Ent* n = find(g_pdlg.npc);
        float np[3], ny;
        const bool far = n && pos(*n, np, ny) && !(host.dead && host.dead(n->id)) && std::hypot(np[0] - pp[0], np[2] - pp[2]) > 6.f && g_pdlg.t < 15.f;
        if (far) {
            if (!g_pdlg.walking) { g_pdlg.walking = true; Action ac; ac.type = Action::MoveToEnt; ac.target = kPlayerId; n->queue.clear(); finish(*n); n->queue.push_back(ac); }
            g_pdlg.t += dt;
        } else { g_pdlg = PendingDlg(); if (n && host.start_dialogue) host.start_dialogue(n->id); }
    }
}

std::string World::debug_line(std::int32_t id) {
    Ent* e = find(id);
    if (!e) return "?";
    std::string s = e->instance + " time " + std::to_string(e->team) + " esq " + std::to_string(e->squad) + (e->has_cur ? " acao " + std::to_string(static_cast<int>(e->cur.type)) : " parado") + " fila " + std::to_string(e->queue.size());
    return s;
}

void World::bind_dialog(ScriptInstance& si, std::int32_t npc) {
    si.host->world = [this, npc](const std::string& n, const std::vector<std::int32_t>& a, f3vb::amx::Machine& m, std::int32_t& ret) {
        return native(find(npc), n, a, m, ret);
    };
}

// ------------------------------------------------------------------------------------------------ natives
bool World::native(Ent* self, const std::string& n, const std::vector<std::int32_t>& a, f3vb::amx::Machine& m, std::int32_t& ret) {
    ++native_calls[n];
    ret = 0;
    if (trace && self && self->id == trace && host.log && n.rfind("float", 0) != 0 && n != "Myself") {
        std::string l = "[" + std::to_string(time_ms) + "] " + self->instance + " " + n + "(";
        for (std::size_t i = 0; i < a.size(); ++i) l += (i ? ", " : "") + std::to_string(a[i]);
        host.log(l + ")");
    }
    auto A = [&](std::size_t k) { return k < a.size() ? a[k] : 0; };
    auto E = [&](std::size_t k) { return find(A(k)); };
    auto str = [&](std::size_t k) { return k < a.size() ? m.read_string(a[k]) : std::string(); };
    auto enqueue = [&](std::int32_t id, const Action& ac) { if (Ent* e = find(id)) { e->queue.push_back(ac); e->queue.back().seq = action_seq_++; return 1; } return 0; };
    const char c0 = n.empty() ? 0 : n[0];
    // ---- identidade, tempo, sorte, globais
    if (n == "Myself") { ret = self ? self->id : 0; return true; }
    if (n == "Protagonist" || n == "PCSpeaker") { ret = kPlayerId; return true; }
    if (n == "RandomNumber") { ret = rnd(A(0), A(1)); return true; }
    if (n == "GetTimeStamp") { ret = time_ms; return true; }
    if (n == "SecondsPassed") { ret = (time_ms - A(0)) / 1000; return true; }
    if (n == "Hour") { ret = static_cast<std::int32_t>(((13 * 3600 + 13 * 60 + 13) + time_ms / 1000) / 3600 % 24); return true; }      // relogio do open-vanburen: 13:13:13
    if (n == "Minute") { ret = static_cast<std::int32_t>(((13 * 3600 + 13 * 60 + 13) + time_ms / 1000) / 60 % 60); return true; }
    if (n == "GetGlobal") { const auto it = globals.find(str(0)); ret = it == globals.end() ? 0 : it->second; return true; }
    if (n == "SetGlobal") { globals[str(0)] = A(1); if (host.log) host.log("mundo: SetGlobal(" + str(0) + ", " + std::to_string(A(1)) + ")"); return true; }
    if (n == "IncGlobal") { ret = globals[str(0)] += a.size() > 1 ? A(1) : 1; return true; }
    if (n == "DecGlobal") { ret = globals[str(0)] -= a.size() > 1 ? A(1) : 1; return true; }
    if (n == "GetMapID") { ret = 0; return true; }
    if (n == "SetValue") { if (Ent* e = E(0)) e->values[A(1)] = A(2); return true; }
    if (n == "GetValue") { if (Ent* e = E(0)) { const auto it = e->values.find(A(1)); ret = it == e->values.end() ? 0 : it->second; } return true; }
    // ---- propriedades
    if (n == "GetType") {
        Ent* e = E(0); if (!e) return true;
        switch (e->kind) { case Kind::Player: case Kind::Critter: ret = 1; break; case Kind::Item: case Kind::Usable: ret = 2; break; case Kind::Door: ret = 3; break; case Kind::Container: ret = 4; break; case Kind::Prop: ret = 5; break; default: ret = 6; }
        return true;
    }
    if (n == "GetRace") { if (Ent* e = E(0)) ret = e->race; return true; }
    if (n == "GetGender") { if (Ent* e = E(0)) ret = e->gender; return true; }
    if (n == "GetCurrentHP") { ret = host.hp ? host.hp(A(0)) : 1; return true; }
    if (n == "GetMaxHP") { ret = host.max_hp ? host.max_hp(A(0)) : 1; return true; }
    if (n == "IsDead") { Ent* e = E(0); ret = !e || e->destroyed || (host.dead && host.dead(A(0))) ? 1 : 0; return true; }
    if (n == "HasDied") { ret = host.dead && host.dead(A(0)) ? 1 : 0; return true; }
    if (n == "AddHP") {
        if (!E(0)) return true;
        if (A(1) < 0) notify_damage(A(0), self ? self->id : 0, -A(1));
        if (host.add_hp) host.add_hp(A(0), A(1), self ? self->id : 0);
        ret = host.hp ? host.hp(A(0)) : 0; return true;
    }
    if (n == "GetPrimaryAttribute") { Ent* e = E(0); ret = e && A(1) >= 0 && A(1) < 7 ? e->special[A(1)] : 5; return true; }
    if (n == "GetTotalSkill") { ret = host.skill ? host.skill(A(0), A(1)) : 50; return true; }
    if (n == "IsLocked") { Ent* e = E(0); ret = e && e->locked ? 1 : 0; return true; }
    if (n == "LockDoor") { if (Ent* e = E(0)) e->locked = true; return true; }
    if (n == "UnlockDoor") { if (Ent* e = E(0)) e->locked = false; return true; }
    if (n == "ActivateEntity") { if (Ent* e = E(0)) { e->active = true; if (host.active_changed) host.active_changed(e->id, true); } return true; }
    if (n == "DeactivateEntity") { if (Ent* e = E(0)) { e->active = false; if (host.log) host.log("mundo: DeactivateEntity(" + e->instance + ") pedido por " + (self ? self->instance : std::string("?"))); if (host.active_changed) host.active_changed(e->id, false); } return true; }
    if (n == "DestroyEntity") { if (Ent* e = E(0)) { e->destroyed = true; e->active = false; if (host.log) host.log("mundo: DestroyEntity(" + e->instance + ") pedido por " + (self ? self->instance : std::string("?"))); if (host.active_changed) host.active_changed(e->id, false); } return true; }
    if (n == "IsUnderFOW") { float p[3]; ret = pos(A(0), p) && host.under_fog && host.under_fog(p[0], p[2]) ? 1 : 0; return true; }
    if (n == "SetModel") { if (host.set_model) host.set_model(A(0), str(1)); else if (host.log) host.log("mundo: SetModel(" + std::to_string(A(0)) + ", " + str(1) + ") sem host"); return true; }
    // ---- posicao, geometria
    if (n == "GetPosition") { Ent* e = E(0); float p[3], y; if (e && pos(*e, p, y)) { write_vec(m, A(1), p[0], p[1], p[2]); ret = 1; } return true; }
    if (n == "GetFacing") { Ent* e = E(0); float p[3], y; if (e && pos(*e, p, y)) { const int d = static_cast<int>(std::lround(y * 180.f / kPi)); ret = ((d % 360) + 360) % 360; } return true; }
    if (n == "SetFacing") { if (host.set_yaw) host.set_yaw(A(0), static_cast<float>(A(1)) * kPi / 180.f); return true; }
    if (n == "SetFacingTarget") { float p[3], q[3]; if (pos(A(0), p) && pos(A(1), q) && host.set_yaw) host.set_yaw(A(0), std::atan2(q[0] - p[0], q[2] - p[2])); return true; }
    if (n == "GetDirectionToEntity") { float p[3], q[3]; if (pos(A(0), p) && pos(A(1), q)) ret = deg_of(q[0] - p[0], q[2] - p[2]); return true; }
    if (n == "Distance") { float p[3], q[3]; ret = pos(A(0), p) && pos(A(1), q) ? static_cast<std::int32_t>(std::lround(std::hypot(q[0] - p[0], q[2] - p[2]))) : 9999; return true; }
    if (n == "PointDistance") { float p[3], q[3]; ret = read_vec(m, A(0), p) && read_vec(m, A(1), q) ? static_cast<std::int32_t>(std::lround(std::hypot(q[0] - p[0], q[2] - p[2]))) : 9999; return true; }
    if (n == "GetLOS") { float p[3], q[3]; ret = pos(A(0), p) && pos(A(1), q) ? (!host.los || host.los(p[0], p[2], q[0], q[2]) ? 1 : 0) : 0; return true; }
    if (n == "GetLOSPoint") { float p[3], q[3]; ret = pos(A(0), p) && read_vec(m, A(1), q) ? (!host.los || host.los(p[0], p[2], q[0], q[2]) ? 1 : 0) : 0; return true; }
    if (n == "IsEntityInArea") { const std::string ar = lower(str(1)); ret = ar == lower(map_stem_) ? 1 : 0; return true; }
    if (n == "FindObjects") {                                      // (&lista, pos[3], raio float) -> quantos; a lista vai pelo 1o argumento
        float p[3]; if (!read_vec(m, A(1), p)) return true;
        const float r = as_f(A(2));
        std::vector<std::int32_t> found;
        for (auto& e : ents_) {
            if (e->kind == Kind::Zone || e->kind == Kind::MapScript || e->destroyed || !e->active) continue;
            float q[3], y; if (!pos(*e, q, y)) continue;
            if (std::hypot(q[0] - p[0], q[2] - p[2]) <= r) found.push_back(e->id);
        }
        if (const auto old = m.read_cell(A(0)); old && *old > 0) lists_.erase(*old);
        const std::int32_t h = next_list_++; lists_[h] = found; m.write_cell(A(0), h);
        ret = static_cast<std::int32_t>(found.size()); return true;
    }
    if (n == "MatchEntity") {
        const std::string pat = str(1); std::vector<std::int32_t> found;
        for (auto& e : ents_) if (!e->instance.empty() && wildcard(pat, e->instance)) found.push_back(e->id);
        if (const auto old = m.read_cell(A(0)); old && *old > 0) lists_.erase(*old);
        const std::int32_t h = next_list_++; lists_[h] = found; m.write_cell(A(0), h);
        ret = static_cast<std::int32_t>(found.size()); return true;
    }
    if (n == "GetObject") { const auto it = lists_.find(A(0)); if (it != lists_.end() && A(1) >= 0 && A(1) < static_cast<std::int32_t>(it->second.size())) ret = it->second[static_cast<std::size_t>(A(1))]; return true; }
    if (n == "FindEntity") { const std::string s = str(0); for (auto& e : ents_) if (e->instance == s) { ret = e->id; break; } return true; }
    if (n == "FindTeamMembers") return true;
    if (n == "GetWayPointCount") { const std::string s = str(0); if (map_) for (const MapPath& p : map_->paths) if (p.name == s) { ret = static_cast<std::int32_t>(p.pts.size()); break; } return true; }
    if (n == "GetWayPointPosition") {
        const std::string s = str(0);
        if (map_) for (const MapPath& p : map_->paths) if (p.name == s && A(1) >= 0 && static_cast<std::size_t>(A(1)) < p.pts.size()) { const Vec3f& v = p.pts[static_cast<std::size_t>(A(1))]; write_vec(m, A(2), v[0], v[1], v[2]); ret = 1; break; }
        return true;
    }
    if (n == "GetNearestPath") {
        float p[3]; if (!map_ || !pos(A(0), p)) return true;
        const MapPath* best = nullptr; float bd = 1e30f;
        for (const MapPath& q : map_->paths) if (!q.pts.empty()) { const float d = std::hypot(q.pts[0][0] - p[0], q.pts[0][2] - p[2]); if (d < bd) { bd = d; best = &q; } }
        if (!best) return true;
        for (std::size_t i = 0; i <= best->name.size(); ++i) m.write_cell(A(1) + static_cast<std::int32_t>(i) * 4, i < best->name.size() ? static_cast<unsigned char>(best->name[i]) : 0);
        ret = static_cast<std::int32_t>(best->pts.size()); return true;
    }
    if (n == "GetNavPointCount") { ret = map_ ? static_cast<std::int32_t>(map_->nav.size()) : 0; return true; }
    if (n == "GetNavPointPosition") { if (map_ && A(0) >= 0 && static_cast<std::size_t>(A(0)) < map_->nav.size()) { const Vec3f& v = map_->nav[static_cast<std::size_t>(A(0))].pos; write_vec(m, A(1), v[0], v[1], v[2]); ret = 1; } return true; }
    // ---- times e esquadroes (atitudes: 0 neutro, 1 aliado, 2 desconfiado, 3 inimigo; o proprio time/esquadrao = aliado)
    if (n == "GetTeam") { if (Ent* e = E(0)) ret = e->team; return true; }
    if (n == "GetSquadID") { if (Ent* e = E(0)) ret = e->squad; return true; }
    if (n == "GetTeamRank") { if (Ent* e = E(0)) ret = e->team_rank; return true; }
    if (n == "GetSquadRank") { if (Ent* e = E(0)) ret = e->squad_rank; return true; }
    if (n == "SetTeamRank") { if (Ent* e = E(0)) e->team_rank = A(1); return true; }
    if (n == "SetSquadRank") { if (Ent* e = E(0)) e->squad_rank = A(1); return true; }
    if (n == "CreateTeam") { ret = next_team_++; return true; }
    if (n == "CreateSquad") { ret = next_squad_++; return true; }
    if (n == "AddToTeam") { if (Ent* e = E(0)) e->team = A(1); return true; }
    if (n == "AddToSquad") { if (Ent* e = E(0)) e->squad = A(1); return true; }
    if (n == "GetTeamAttitude") { ret = attitude(A(0), A(1)); return true; }
    if (n == "SetTeamAttitude") {
        int& v = team_att_[{A(0), A(1)}];
        if (v != A(2) && host.log && A(0) < 100 && A(1) < 100) host.log("mundo: atitude do time " + std::to_string(A(0)) + " com o time " + std::to_string(A(1)) + " = " + std::to_string(A(2)));
        v = A(2); return true;
    }
    if (n == "GetSquadAttitude") { if (A(0) == A(1) && A(0)) ret = 1; else { const auto it = squad_att_.find({A(0), A(1)}); ret = it == squad_att_.end() ? 0 : it->second; } return true; }
    if (n == "SetSquadAttitude") { squad_att_[{A(0), A(1)}] = A(2); return true; }
    // ---- mensagens (argumentos extras por REFERENCIA)
    if (n == "SendMessage") {
        Msg mm{A(0), self ? self->id : 0, A(1), {}};
        for (std::size_t i = 2; i < a.size(); ++i) { const auto c = m.read_cell(a[i]); mm.args.push_back(c ? *c : 0); }
        msgs_.push_back(mm); ret = 1; return true;
    }
    if (n == "SendMessageToTeam") {
        for (auto& e : ents_) if (e->team == A(0) && (!self || e->id != self->id)) {
            Msg mm{e->id, self ? self->id : 0, A(1), {}};
            for (std::size_t i = 2; i < a.size(); ++i) { const auto c = m.read_cell(a[i]); mm.args.push_back(c ? *c : 0); }
            msgs_.push_back(mm);
        }
        ret = 1; return true;
    }
    if (n == "MessageArgCount") { ret = static_cast<std::int32_t>(cur_args_.size()); return true; }
    if (n == "MessageGetArg") { ret = A(0) >= 0 && static_cast<std::size_t>(A(0)) < cur_args_.size() ? cur_args_[static_cast<std::size_t>(A(0))] : 0; return true; }
    // ---- acoes (fila por entidade; valem tambem para o jogador)
    if (n == "ClearActions") {
        // v23.2: ClearActions apaga a fila de ANTES deste quadro; o que os scripts pediram neste mesmo quadro (o mesmo golpe: OnDamage e
        // OnAttacked) fica. Os scripts da demo
        // contam com isso: a janela (00_Shattering_Window) poe A_Wait + A_SendMessage (que depois faz o DestroyEntity) e o barril poe
        // A_Kill no OnDamage, e a include generica chama ClearActions logo em seguida ("entrou em combate"). Apagando tudo, a janela so
        // quebrava no 2o tiro e o barril nao morria.
        if (Ent* e = E(0)) {
            const bool mv = e->has_cur && e->cur.seq < call_seq0_ && (e->cur.type == Action::MoveToPos || e->cur.type == Action::MoveToEnt || e->cur.type == Action::Wander);
            std::deque<Action> keep; for (const Action& q : e->queue) if (q.seq >= call_seq0_) keep.push_back(q);
            e->queue = std::move(keep);
            if (!e->has_cur || e->cur.seq < call_seq0_) { if (mv && host.stop) host.stop(e->id); finish(*e); }
        }
        return true;
    }
    if (n == "IsIdle") { Ent* e = E(0); ret = !e || (!e->has_cur && e->queue.empty()) ? 1 : 0; return true; }
    if (c0 == 'A' && n.size() > 2 && n[1] == '_') {
        Action ac;
        if (n == "A_Wait") { ac.type = Action::Wait; ac.seconds = static_cast<float>(A(1)) / 1000.f; }
        else if (n == "A_MoveToPosition") { float p[3]; if (!read_vec(m, A(1), p)) return true; ac.type = Action::MoveToPos; ac.x = p[0]; ac.z = p[2]; ac.run = A(3) > 0 ? 1 : 0; }   // (e, pos, 0, -1) em todos os scripts da demo
        else if (n == "A_MoveToEntity") { ac.type = Action::MoveToEnt; ac.target = A(1); ac.seconds = static_cast<float>(A(2)); ac.run = A(3) > 0 ? 1 : 0; }   // (e, alvo, distancia de parada, modo): o Armstrong usa (alvo, 20, 2) em combate
        else if (n == "A_Wander") { float p[3], q[3]; if (!read_vec(m, A(1), p) || !read_vec(m, A(2), q)) return true; ac.type = Action::Wander; ac.x = std::min(p[0], q[0]); ac.z = std::min(p[2], q[2]); ac.x2 = std::max(p[0], q[0]); ac.z2 = std::max(p[2], q[2]); }
        // v23.2: A_PlayAnim(e, anim, ?, 1, sentido): o console da Mesa passa 0 no OnOpen e 1 no OnClose (abrir / fechar a porta)
        else if (n == "A_PlayAnim") { ac.type = Action::PlayAnim; ac.a = A(1); ac.b = a.size() >= 5 ? A(4) : -1; ac.seconds = 1.5f; }
        else if (n == "A_Attack") { ac.type = Action::Attack; ac.target = A(1); }
        else if (n == "A_JustAttack") { ac.type = Action::JustAttack; ac.target = A(1); }
        else if (n == "A_Kill") ac.type = Action::Kill;
        else if (n == "A_ReloadWeapon") { ac.type = Action::Wait; ac.seconds = 1.f; }
        else if (n == "A_SendMessage") { ac.type = Action::Send; ac.a = A(1); }
        else if (n == "A_FloatingSpeechText") { ac.type = Action::Speech; ac.a = A(1); ac.seconds = a.size() > 2 ? static_cast<float>(A(2)) / 1000.f : 3.f; ac.b = static_cast<std::int32_t>(rgb_of(a, 3, 0xffffff)); }
        else return false;
        ret = enqueue(A(0), ac); return true;
    }
    // ---- textos, diario
    if (n == "FloatingSpeechText") {
        const std::string t = host.text ? host.text(A(1)) : std::string();
        if (!t.empty() && host.speech && find(A(0))) host.speech(A(0), t, a.size() > 2 && A(2) > 0 ? static_cast<float>(A(2)) / 1000.f : 0.f, rgb_of(a, 3, 0xffffff));
        ret = 1; return true;
    }
    if (n == "FloatingDamageText") {
        std::string s = str(1); if (s.empty() || s[0] < 32 || s[0] > 126) s = std::to_string(A(1));
        if (host.float_text) host.float_text(A(0), s, rgb_of(a, 2, 0xff0000));
        ret = 1; return true;
    }
    if (n == "DisplayStringRef") { const std::string t = host.text ? host.text(A(0)) : std::string(); if (!t.empty() && host.message) host.message(t); return true; }
    if (n == "OpenTask") { for (auto& t : journal) if (t.id == A(0)) { t.state = 0; return true; } journal.push_back(JournalTask{A(0), 0, {}}); return true; }
    if (n == "AddEntry") { for (auto& t : journal) if (t.id == A(0)) { if (std::find(t.entries.begin(), t.entries.end(), A(1)) == t.entries.end()) t.entries.push_back(A(1)); return true; } journal.push_back(JournalTask{A(0), 0, {A(1)}}); return true; }
    if (n == "CloseTask") { for (auto& t : journal) if (t.id == A(0)) t.state = a.size() > 1 && A(1) ? A(1) : 1; return true; }
    // ---- som e efeitos
    if (n == "AttachSound") { std::string w = str(1); ret = !w.empty() && host.sound ? host.sound(A(0), w) : next_sound_++; return true; }
    if (n == "RemoveSound") { if (host.remove_sound) host.remove_sound(A(0)); return true; }
    if (n == "MapSoundSetActive") { map_sounds[str(1)] = A(2) != 0; if (host.map_sound) host.map_sound(str(1), A(2) != 0); return true; }
    if (n == "AttachVEG") { const std::string w = str(1); ret = host.attach_veg && !w.empty() ? host.attach_veg(A(0), w) : next_sound_++; return true; }
    if (n == "RemoveVEG") { if (host.remove_veg) host.remove_veg(A(a.size() > 1 ? 1 : 0)); return true; }
    if (n == "MapEffectResetElapsedTime") return true;
    if (n == "GetVEGID") { ret = host.veg_id ? host.veg_id(A(0), str(1)) : 0; return true; }
    if (n == "MapEffectSetActive") { map_effects[str(1)] = A(2) != 0; if (host.map_effect) host.map_effect(str(1), A(2) != 0); return true; }
    // ---- itens, grupo
    if (n == "IsInParty") return true;
    if (n == "HasItem" || n == "PartyHasItem") { const std::string it = str(n == "HasItem" ? 1 : 0); ret = host.has_item && host.has_item(n == "HasItem" ? A(0) : kPlayerId, it) ? 1 : 0; return true; }
    if (n == "IsItemEquipped") { ret = host.item_equipped ? (host.item_equipped(A(0), str(1)) ? 1 : 0) : (host.has_item && host.has_item(A(0), str(1)) ? 1 : 0); return true; }   // v23.5: na mao
    if (n == "EquipItem" || n == "GiveNewItem") { ret = 1; return true; }
    if (n == "StartStore") { if (host.message) host.message("(trading is not implemented yet)"); return true; }
    // ---- dialogo
    if (n == "IsInDialogue") { ret = host.in_dialogue && host.in_dialogue() ? 1 : 0; return true; }
    if (n == "StartDialogue") { g_pdlg = PendingDlg(); g_pdlg.on = true; g_pdlg.npc = A(0); ret = 1; return true; }
    ++unknown_natives[n];
    return false;
}


// ---------------------------------------------------------------------------------------------- v22.3: jogo salvo
void World::save_state(std::map<std::string, std::string>& out) const {
    static const char* hx = "0123456789abcdef";
    for (const auto& up : ents_) {
        const Ent& e = *up;
        if (e.si && e.si->vm && e.si->prog) {
            const std::vector<std::uint8_t> now = e.si->vm->data_snapshot();
            const std::vector<std::uint8_t>& ini = e.si->prog->initial_data();
            std::string d;
            std::size_t i = 0;
            while (i < now.size()) {
                const std::uint8_t b0 = i < ini.size() ? ini[i] : 0;
                if (now[i] == b0) { ++i; continue; }
                std::size_t j = i, same = 0;                       // junta trechos com ate 8 bytes iguais no meio
                while (j < now.size() && same < 8) { const std::uint8_t bj = j < ini.size() ? ini[j] : 0; same = now[j] == bj ? same + 1 : 0; ++j; }
                const std::size_t end = j - same;
                d += (d.empty() ? "" : ";") + std::to_string(i) + ":";
                for (std::size_t k = i; k < end; ++k) { d.push_back(hx[now[k] >> 4]); d.push_back(hx[now[k] & 15]); }
                i = end;
            }
            if (!d.empty()) out["vm_" + std::to_string(e.id)] = d;
        }
        std::string v = std::to_string(e.active ? 1 : 0) + "," + std::to_string(e.destroyed ? 1 : 0) + "," + std::to_string(e.locked ? 1 : 0) + "," +
                        std::to_string(e.team) + "," + std::to_string(e.inside ? 1 : 0) + "," + std::to_string(e.perceives ? 1 : 0);
        for (const auto& kv : e.values) v += "," + std::to_string(kv.first) + "=" + std::to_string(kv.second);
        out["ent_" + std::to_string(e.id)] = v;
    }
    std::string me;
    for (const auto& kv : map_effects) me += (me.empty() ? "" : "|") + kv.first + "=" + (kv.second ? "1" : "0");
    out["efeitos_mapa"] = me;
    std::string ms;
    for (const auto& kv : map_sounds) ms += (ms.empty() ? "" : "|") + kv.first + "=" + (kv.second ? "1" : "0");
    out["sons_mapa"] = ms;
}

int World::load_state(const std::map<std::string, std::string>& in) {
    int n = 0;
    auto hexv = [](char c) { return c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : 0); };
    for (const auto& up : ents_) {
        Ent& e = *up;
        const auto vt = in.find("vm_" + std::to_string(e.id));
        if (vt != in.end() && e.si && e.si->vm) {
            std::vector<std::uint8_t> mem = e.si->vm->data_snapshot();
            const std::string& t = vt->second;
            std::size_t p = 0;
            bool ok = true;
            while (p < t.size()) {
                std::size_t q = t.find(';', p); if (q == std::string::npos) q = t.size();
                const std::size_t c = t.find(':', p);
                if (c == std::string::npos || c > q) { ok = false; break; }
                std::size_t off = static_cast<std::size_t>(std::strtoul(t.substr(p, c - p).c_str(), nullptr, 10));
                for (std::size_t k = c + 1; k + 1 < q; k += 2, ++off) { if (off >= mem.size()) { ok = false; break; } mem[off] = static_cast<std::uint8_t>(hexv(t[k]) * 16 + hexv(t[k + 1])); }
                p = q + 1;
            }
            if (ok && e.si->vm->data_restore(mem)) ++n;
        }
        const auto et = in.find("ent_" + std::to_string(e.id));
        if (et != in.end()) {
            std::vector<std::string> f;
            std::size_t p = 0; const std::string& t = et->second;
            while (p <= t.size()) { std::size_t q = t.find(',', p); if (q == std::string::npos) q = t.size(); f.push_back(t.substr(p, q - p)); p = q + 1; }
            if (f.size() >= 6) {
                const bool act = f[0] == "1";
                if (act != e.active && host.active_changed) host.active_changed(e.id, act);
                e.active = act; e.destroyed = f[1] == "1"; e.locked = f[2] == "1"; e.team = std::atoi(f[3].c_str()); e.inside = f[4] == "1"; e.perceives = f[5] == "1";
                e.values.clear();
                for (std::size_t k = 6; k < f.size(); ++k) { const std::size_t eq = f[k].find('='); if (eq != std::string::npos) e.values[std::atoi(f[k].substr(0, eq).c_str())] = std::atoi(f[k].substr(eq + 1).c_str()); }
            }
        }
    }
    const auto mt = in.find("efeitos_mapa");
    if (mt != in.end()) {
        std::size_t p = 0; const std::string& t = mt->second;
        while (p < t.size()) { std::size_t q = t.find('|', p); if (q == std::string::npos) q = t.size(); const std::string it = t.substr(p, q - p); const std::size_t eq = it.find('=');
            if (eq != std::string::npos) { const std::string nm = it.substr(0, eq); const bool on = it.substr(eq + 1) == "1"; map_effects[nm] = on; if (host.map_effect) host.map_effect(nm, on); }
            p = q + 1; }
    }
    const auto st = in.find("sons_mapa");                       // v23
    if (st != in.end()) {
        std::size_t p = 0; const std::string& t = st->second;
        while (p < t.size()) { std::size_t q = t.find('|', p); if (q == std::string::npos) q = t.size(); const std::string it = t.substr(p, q - p); const std::size_t eq = it.find('=');
            if (eq != std::string::npos) { const std::string nm = it.substr(0, eq); const bool on = it.substr(eq + 1) == "1"; map_sounds[nm] = on; if (host.map_sound) host.map_sound(nm, on); }
            p = q + 1; }
    }
    return n;
}

}  // namespace f3v::wrt
