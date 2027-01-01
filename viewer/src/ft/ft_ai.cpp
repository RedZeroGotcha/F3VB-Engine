// v24.1: IA dos personagens do Fallout Tactics. Codigo NOSSO.
// Do jogo: naturezas, reacoes e pesos (tables/aitable.txt), Controller de cada grupo (pontos de patrulha com pausa e acao, zona de trabalho e de
// fuga, agressao, mobilidade, comunicacao), taticas (segurar, avancar, recuar, flanquear), dormindo, alarmes e cobertura.
// HIPOTESE: como as tabelas viram uma decisao (o texto do jogo da os pesos, nao a conta) e o alcance da visao.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "ft_world.h"

namespace ft {
namespace {
constexpr float kPi = 3.14159265f;
float len2(float x, float z) { return std::sqrt(x * x + z * z); }
float dist(const V3& a, const V3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
float tall(const Actor& a) { return a.by * (a.fallen || a.dead ? 0.2f : a.stance == Stance::Stand ? 1.f : a.stance == Stance::Crouch ? 0.66f : 0.3f); }
enum Dem { D_ATTACK, D_FLEE, D_COVER, D_WANDER, D_HEAL, D_EAT, D_TRAP, D_DISARM, D_ALARM, D_INVEST };
enum Ev { E_DAMAGE, E_SEE, E_CORPSE, E_TRAPSEEN, E_HEAR };
bool has(const std::string& s, const char* q) { return s.find(q) != std::string::npos; }
int nature_id(const std::string& n) { static const char* k[] = {"Default", "Dummy", "Critter", "Coward", "Aggressor", "Squeeler", "Patrol", "RepairBot", "Turret", "Looter"}; for (int i = 0; i < 10; ++i) if (n == k[i]) return i; return 0; }
}  // namespace

// tables/aitable.txt: nome = { { numeros }, ... } com comentarios //
void World::load_ai_tables() {
    if (ai_ok_) return;
    Bytes d; std::string e; std::string s; if (files.read("tables/aitable.txt", d, e)) s.assign(d.begin(), d.end());
    { std::string o; for (std::size_t i = 0; i < s.size(); ++i) { if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '/') { while (i < s.size() && s[i] != '\n') ++i; } if (i < s.size()) o += s[i]; } s.swap(o); }
    auto nums = [&](const char* name, float* out, int n) {
        const std::size_t p = s.find(name); if (p == std::string::npos) return false;
        std::size_t i = s.find('{', p); int depth = 0, k = 0;
        for (; i < s.size() && k < n; ++i) { if (s[i] == '{') ++depth; else if (s[i] == '}') { if (--depth <= 0) break; } else if ((s[i] >= '0' && s[i] <= '9') || s[i] == '-') { char* q = nullptr; out[k++] = static_cast<float>(std::strtod(s.c_str() + i, &q)); i = static_cast<std::size_t>(q - s.c_str()) - 1; } }
        return k == n;
    };
    ai_ok_ = nums("starting_demeanours", start_, 10) && nums("demeanours_versus_natures", &nature_[0][0], 100) && nums("demeanours_versus_events", &event_[0][0], 90);
    if (!ai_ok_) {                                                 // sem a tabela: pesos simples nossos
        for (int i = 0; i < 10; ++i) { start_[i] = i < 2 ? 3.f : 1.f; for (int k = 0; k < 10; ++k) nature_[i][k] = k == D_ATTACK ? (i == 1 ? 0.f : 6.f) : k == D_FLEE ? 3.f : 0.f; }
        for (auto& r : event_) { r[D_ATTACK] = 6; r[D_FLEE] = 3; } ai_ok_ = true;
    }
}

bool World::take_cover(Actor& a, V3 from) {                        // um ponto perto, escondido de quem atira, sem fugir da luta
    if (a.turret || !a.use_cover || a.tactic == "Advance" || a.nature == "Critter" || a.nature == "Aggressor") return false;
    float best = 1e9f; V3 to{}; bool ok = false;
    for (int k = 0; k < 14; ++k) {
        const float r = 7.f + static_cast<float>(k % 3) * 7.f, q = static_cast<float>(k) * 2.4f; V3 p{a.p.x + std::cos(q) * r, a.p.y + 1, a.p.z + std::sin(q) * r}; float y; if (!walkable(p, y)) continue; p.y = y;
        V3 h; const V3 e{from.x, from.y + 7, from.z}; if (!ray(e, {p.x, p.y + 3.f, p.z}, h)) continue;      // agachado ali ninguem o ve
        const float s = r + (std::fabs(dist(p, from) - dist(a.p, from)) > 12 ? 8.f : 0.f); if (s < best) { best = s; to = p; ok = true; }
    }
    if (!ok || !order_move(a.id, to, true)) return false;
    a.cover_t = 3.5f + rnd(0, 2); return true;
}
void World::alarm(int oi, int by) {
    if (oi < 0 || oi >= static_cast<int>(objs.size())) return;
    Object& o = objs[static_cast<std::size_t>(oi)]; if (o.on) return;
    o.on = true; if (o.spr) if (const Seq* s = o.spr->seq("On")) { o.seq = s; o.fi = -1; o.ft = 0; }
    sounds.push_back({"sound/game/alarm.wav", o.p, 1.f, false});
    if (by >= 0 && actors[static_cast<std::size_t>(by)].player) { log.push_back("Alarm disabled."); return; }   // pelo EDITOR_README: se a pessoa usa antes, o alarme fica inutil
    for (Actor& a : actors) if (a.npc && !a.dead && !a.off && a.group == o.group) { a.sleeping = false; a.alert = std::max(a.alert, 20.f); if (by >= 0) { a.last_seen = actors[static_cast<std::size_t>(by)].last_seen; if (a.foe < 0) a.foe = actors[static_cast<std::size_t>(by)].foe; } }
}

// v24.3: o que eles fazem alem de atirar (cada um so com o que tem na mochila do arquivo do mapa)
bool World::ai_extra(Actor& a, int fi, float d, bool see) {
    if (a.turret || a.busy || has(low(a.sprite_name), "robot") || phys_of(a) != "humanoid") return false; const Actor& foe = actors[static_cast<std::size_t>(fi)];
    // ferido: usa o que tiver de cura; a chance sobe quando a vida cai
    if (a.hp * 2 < a.hp_max && rnd(0, 1) < (a.hp * 4 < a.hp_max ? 0.5f : 0.15f)) for (std::size_t k = 0; k < a.inv.size(); ++k) if (a.inv[k].kind == Item::HEAL && a.inv[k].chem) { const int id = a.id; if (a.ap >= 1 && heal(id)) return true; break; }
    if (!see) return false;
    // trocar de arma: sem municao, com lancador a queima-roupa, ou de mao com alguem longe
    const auto score = [&](const Item& it) { if (!it.w || it.w->modes.empty()) return -1.f; const WMode& m = it.w->modes[0]; if (it.w->need_st > a.special[ST_] + 3) return -1.f; const bool far_w = m.ranged || m.thrown; if (it.w->clip > 0 && it.loaded <= 0 && !a.npc) return -1.f; float s = 0.5f * static_cast<float>(it.w->dmin + it.w->dmax) * m.mult * (0.3f + 0.01f * static_cast<float>(a.sk.v[std::clamp(m.skill, 0, SK_COUNT - 1)])) / static_cast<float>(std::max(1, m.ap)); if (!far_w && d > 14) s *= 0.15f; if (far_w && d > (m.thrown ? throw_range(a, m) : m.range) * 0.92f) s *= 0.2f; if (it.w->blast > 0 && d < it.w->blast + 6) s = -1; return s; };
    int near_f = 0; for (const Actor& f : actors) if (!f.dead && !f.off && f.id != a.id && !enemies(a, f) && f.npc && dist(f.p, foe.p) < 22) ++near_f;
    // granada: alvo a meia distancia, sem amigo por perto; mais provavel se ele tem companhia ou esta abaixado
    if (rnd(0, 1) < 0.07f) for (std::size_t k = 0; k < a.inv.size(); ++k) { const Item& it = a.inv[k]; if (!it.w || it.w->blast <= 0 || it.w->modes.empty() || !it.w->modes[0].thrown || near_f) continue; if (d < it.w->blast + 6 || d > throw_range(a, it.w->modes[0]) * 0.9f) continue; a.hand = static_cast<int>(k); a.mode = 0; idle(a); order_attack(a.id, fi); return true; }
    if (rnd(0, 1) < 0.25f) { const Item& h = hand(a); float bs = score(h) * 1.35f; int to = -2; for (std::size_t k = 0; k < a.inv.size(); ++k) if (static_cast<int>(k) != a.hand && a.inv[k].w && a.inv[k].w->blast <= 0) { const float s = score(a.inv[k]); if (s > bs) { bs = s; to = static_cast<int>(k); } } if (to >= 0 && a.ap >= 2) { a.hand = to; a.mode = 0; if (tb.on) a.ap -= 2; idle(a); } }
    return false;
}
// depois da briga: RepairBot conserta robos e torres; quem tem kit cuida do ferido do lado; o Looter revista o corpo; recarrega
bool World::ai_calm(Actor& a, int nat) {
    if (a.turret || a.busy || a.ord != Actor::IDLE || a.alert > 0) return false; const Item& h = hand(a); if (h.w && h.w->clip > 0 && h.loaded * 2 < h.w->clip && rnd(0, 1) < 0.2f) { reload(a.id); return true; }
    const float hl = nature_[nat][D_HEAL]; const bool bot = nat == 7; const bool can = bot || (phys_of(a) == "humanoid" && [&]() { for (const Item& i : a.inv) if (i.kind == Item::HEAL) return true; return false; }());
    if (can && (hl > 0 || time - a.hurt_t < 60 || rnd(0, 1) < 0.02f) && squad_dist(a.p) < 260) {
        int best = -1; float bd = bot ? 160.f : 60.f; for (const Actor& f : actors) { if (f.dead || f.off || f.vehicle || !f.npc || f.group != a.group || f.hp * 10 >= f.hp_max * 9) continue; const bool mach = f.turret || has(low(f.sprite_name), "robot"); if (mach != bot || (bot && f.id == a.id)) continue; const float d = dist(f.p, a.p); if (d < bd) { bd = d; best = f.id; } }
        if (best >= 0) {
            Actor& f = actors[static_cast<std::size_t>(best)]; if (bd > 9) return order_move(a.id, f.p, true);
            if (bot) { face(a, f.p); f.hp = std::min(f.hp_max, f.hp + 8); a.wait = 1.5f; sounds.push_back({"sound/game/userepairkit.wav", a.p, 0.6f, false}); if (squad_dist(f.p) < 120) texts.push_back({{f.p.x, f.p.y + f.by, f.p.z}, "+8", 0x60FF60, 0}); return true; }
            for (std::size_t k = 0; k < a.inv.size(); ++k) if (a.inv[k].kind == Item::HEAL) { if (a.inv[k].chem) return use_item(a.id, static_cast<int>(k), best); return heal_other(a.id, best); }
        }
    }
    if (nature_[nat][D_EAT] > 0 && !a.dirty) for (std::size_t i = 0; i < objs.size(); ++i) { const Object& o = objs[i]; if (o.kind != Object::CORPSE || o.gone || o.items.empty() || o.steal >= 0) continue; const float d = dist(o.p, a.p); if (d > 90 || (d > 9 && !sees(a, o.p, 3))) continue; if (d > 9) return order_move(a.id, o.p, false); a.dirty = true; if (a.spr->seq("CrouchPickup")) { anim(a, "CrouchPickup", false, true); a.busy = true; } take(a.id, static_cast<int>(i), -1); a.wait = 2; return true; }
    return false;
}

void World::tick_ai(Actor& a, float dt) {
    a.alert = std::max(0.f, a.alert - dt); a.cover_t = std::max(0.f, a.cover_t - dt); a.think -= dt; if (a.think > 0 || a.fallen) return;
    a.think = tb.on ? 0.05f : 0.25f + rnd(0, 0.1f);
    const float far_away = squad_dist(a.p); if (a.alert <= 0 && a.foe < 0 && far_away > 260) a.think = 1.f;      // longe: pensa 4x menos
    const int nat = nature_id(a.nature); if (nat == 1) return;     // Dummy: "nao faz nada, fica levando"
    // ---- quem ele percebe. HIPOTESE: alcance pela percepcao; pelas costas so de perto; agachado/deitado demora mais a ser visto
    int best = -1; float bd = 1e9f; const float view = (a.sleeping ? 14.f : 34.f + 9.f * static_cast<float>(a.special[PE_])) * (night && !has(low(a.sprite_name), "robot") ? 1.f - 0.3f * darkness(a.p) : 1.f);
    if (far_away < 420 || a.foe >= 0) for (const Actor& t : actors) {
        if (t.dead || t.off || t.id == a.id || (t.team == a.team && !a.angry) || !enemies(a, t)) continue;
        const float d = dist(a.p, t.p); float r = view * (t.stance == Stance::Crouch ? 0.7f : t.stance == Stance::Prone ? 0.45f : 1.f); if (a.alert > 0) r *= 1.4f; if (t.riding >= 0) continue; if (t.vehicle && t.riders.empty()) continue; if (t.vehicle) r *= 1.4f; if (t.sneak) r *= std::clamp(1.f - static_cast<float>(t.sk.v[SK_SNEAK] + (night && t.build.rank(PK_GHOST) ? static_cast<int>(20 * darkness(t.p)) : 0) + (night ? static_cast<int>(10 * darkness(t.p)) : 0) + (t.armour >= 0 && t.armour < static_cast<int>(t.inv.size()) ? t.inv[static_cast<std::size_t>(t.armour)].sneak : 0)) / 160.f, 0.25f, 1.f);
        if (d > r || d >= bd) continue;
        const int dd = std::abs(dir8(t.p.x - a.p.x, t.p.z - a.p.z) - a.dir), turn = std::min(dd, 8 - dd); if (turn > 2 && a.alert <= 0 && d > 16) continue;
        if (sees(a, t.p, tall(t))) { bd = d; best = t.id; }
    }
    if (a.sleeping) { if (best < 0) return; a.sleeping = false; }
    const Group G = a.group >= 0 && a.group < static_cast<int>(groups_.size()) ? groups_[static_cast<std::size_t>(a.group)] : Group{};
    if (best >= 0 || (a.foe >= 0 && a.alert > 0)) {
        const bool see = best >= 0, fresh = see && a.foe != best; if (fresh && a.alert <= 0) taunt(a, "advance", 0.4f); if (see) { a.foe = best; a.alert = std::max(a.alert, 9.f); a.last_seen = actors[static_cast<std::size_t>(best)].p; }
        const Actor& foe = actors[static_cast<std::size_t>(a.foe)]; if (foe.dead || foe.off) { a.foe = -1; if (a.ord == Actor::ATTACK && !a.busy) order_stop(a.id); return; }
        if (fresh) { const float r = 30.f + 30.f * static_cast<float>(G.communicate); for (Actor& f : actors) if (f.npc && !f.dead && !f.off && f.id != a.id && f.foe < 0 && f.group == a.group && enemies(f, foe) && dist(f.p, a.p) < r) { f.sleeping = false; f.alert = 8; f.last_seen = a.last_seen; f.foe = a.foe; } if (tb.mode && !tb.on && foe.player) { start_combat(); return; } }
        if (ai_extra(a, a.foe, see ? bd : 999.f, see)) return;
        // ---- decisao pelas tabelas do jogo
        const int ev = time - a.hurt_t < 2 ? E_DAMAGE : see ? E_SEE : E_HEAR; const float life = static_cast<float>(a.hp) / static_cast<float>(std::max(1, a.hp_max));
        float sc[10]; for (int k = 0; k < 10; ++k) sc[k] = nature_[nat][k] <= 0 || event_[ev][k] <= 0 ? 0.f : start_[k] + nature_[nat][k] * event_[ev][k] * 0.1f;
        if (sc[D_ATTACK] > 0) sc[D_ATTACK] += static_cast<float>(a.aggression - 5) * 0.5f;
        if (sc[D_FLEE] > 0) { sc[D_FLEE] += (1.f - life) * (nat == 4 || nat == 6 ? 2.f : 4.5f) - 1.f; if (a.tactic == "Retreat") sc[D_FLEE] += 0.8f; }
        if (nat == 0 && a.aggression <= 1 && ev != E_DAMAGE && !a.angry) sc[D_ATTACK] = 0;
        int al = -1; if (sc[D_ALARM] > 0 && !tb.on) { float ad = 200; for (std::size_t i = 0; i < objs.size(); ++i) { const Object& o = objs[i]; if (o.alarm && !o.on && (o.group < 0 || o.group == a.group) && dist(o.p, a.p) < ad) { ad = dist(o.p, a.p); al = static_cast<int>(i); } } }
        if (al < 0) sc[D_ALARM] = 0;
        if (al >= 0 && sc[D_ALARM] >= std::max(sc[D_ATTACK], sc[D_FLEE])) { if (!(a.ord == Actor::USE && a.obj == al)) order_use(a.id, al); return; }
        if (sc[D_FLEE] > sc[D_ATTACK] && !a.turret) { taunt(a, "flee", 0.15f);
            if (a.ord == Actor::MOVE) return;
            V3 to{}; bool have = false; if (const Zone* z = script.zone(G.retreat)) { to = {(z->lo[0] + z->hi[0]) / 2, z->lo[1], (z->lo[2] + z->hi[2]) / 2}; have = !z->has(a.p.x, a.p.y, a.p.z); }
            if (!have) { const float L = std::max(1.f, len2(a.p.x - foe.p.x, a.p.z - foe.p.z)); const float q = rnd(-0.6f, 0.6f), dx = (a.p.x - foe.p.x) / L, dz = (a.p.z - foe.p.z) / L; to = {a.p.x + (dx * std::cos(q) - dz * std::sin(q)) * 60, a.p.y, a.p.z + (dx * std::sin(q) + dz * std::cos(q)) * 60}; }
            if (dist(a.p, foe.p) < view * 1.3f && order_move(a.id, to, true)) return;
            if (sc[D_ATTACK] <= 0 || !see) { if (tb.on) a.tb_done = true; return; }
        }
        if (sc[D_ATTACK] <= 0) { if (tb.on) a.tb_done = true; return; }
        if (!see) {                                                // sabe que tem alguem: procura onde viu por ultimo
            if (a.ord == Actor::ATTACK && a.target >= 0 && !actors[static_cast<std::size_t>(a.target)].dead) return;
            if (a.tactic == "Hold" || a.turret || G.never_leave || a.cover_t > 0) { if (tb.on) a.tb_done = true; return; }
            if (a.ord == Actor::IDLE) { if (dist(a.p, a.last_seen) > 8) { if (!order_move(a.id, a.last_seen, true) && tb.on) a.tb_done = true; } else { a.foe = -1; if (tb.on) a.tb_done = true; } }
            return;
        }
        if (a.cover_t > 0) { if (a.ord == Actor::MOVE) return; if (a.want == Stance::Stand && a.spr->seq("Crouch") && !tb.on) a.want = Stance::Crouch; }
        if (ev == E_DAMAGE && a.cover_t <= 0 && mode(a).ranged && rnd(0, 1) < 0.45f && take_cover(a, foe.p)) return;
        // arma: rajada de perto, tiro de longe; sem alcance, chega mais perto pelo lado (flanco)
        const Item& h = hand(a);
        if (h.w && h.w->modes.size() > 1 && !a.busy) { int pick = 0; for (std::size_t i = 0; i < h.w->modes.size(); ++i) { const WMode& m = h.w->modes[i]; if (m.burst && bd < m.range * 0.45f) pick = static_cast<int>(i); } a.mode = pick; }
        const WMode& m = mode(a);
        if (m.ranged && !a.turret && a.want == Stance::Stand && bd > 30 && a.tactic != "Advance" && a.spr->seq("Crouch") && rnd(0, 1) < 0.08f) a.want = Stance::Crouch;
        if (a.tactic == "Flank" && m.ranged && bd > 45 && a.ord != Actor::MOVE && rnd(0, 1) < 0.12f) { const float L = std::max(1.f, bd), s = a.id % 2 ? 1.f : -1.f; const V3 to{foe.p.x - (foe.p.z - a.p.z) / L * s * 32, foe.p.y, foe.p.z + (foe.p.x - a.p.x) / L * s * 32}; if (order_move(a.id, to, true)) return; }
        if (a.tactic == "Retreat" && m.ranged && bd < 22 && !tb.on && a.ord != Actor::MOVE && rnd(0, 1) < 0.3f) { const float L = std::max(1.f, bd); if (order_move(a.id, {a.p.x + (a.p.x - foe.p.x) / L * 20, a.p.y, a.p.z + (a.p.z - foe.p.z) / L * 20}, true)) return; }
        if (a.ord == Actor::MOVE && a.cover_t <= 0 && bd < m.range * 0.9f) { a.path.clear(); a.ord = Actor::IDLE; }
        if (tb.on && a.ap < static_cast<float>(attack_ap(a, m))) { a.tb_done = true; return; }
        order_attack(a.id, a.foe); return;
    }
    if (tb.on) { a.tb_done = true; return; }
    // ---- calmo
    if (a.foe >= 0) { a.foe = -1; a.want = Stance::Stand; if (!a.turret && G.state != "Waypoints" && dist(a.p, a.home) > 6) order_move(a.id, a.home, false); }
    if ((nat == 6 || nat == 9) && a.ord == Actor::IDLE) for (const Actor& c : actors) if (c.dead && !c.born_dead && c.team == a.team && !c.off && dist(c.p, a.p) < 90 && time - c.hurt_t < 60 && !a.dirty && sees(a, c.p, 3)) { a.dirty = true; if (order_move(a.id, c.p, false)) { a.alert = 15; if (c.killer >= 0) a.last_seen = actors[static_cast<std::size_t>(c.killer)].p; return; } }   // Patrol: investiga o corpo de um aliado
    if (ai_calm(a, nat)) return;
    if (a.turret || a.ord != Actor::IDLE || a.busy || a.alert > 0) return;
    if (a.wait > 0) { a.wait -= 0.3f; return; }
    const bool run = a.move_prio > 8;                              // "acima de 8 corre em vez de andar"
    if (G.state == "Waypoints" || G.state == "RandomWaypoints") {
        const auto w = way_.find(low(G.arg)); if (w == way_.end() || w->second.empty()) return;
        const std::vector<Way>& v = w->second; std::size_t cur = a.wp % v.size();
        if (a.wp == 0 && !a.patrol.empty()) a.patrol.clear();
        if (dist(a.p, v[cur].p) < 9) {
            const Way& c = v[cur]; if (c.dir >= 0) a.dir = c.dir;
            if (c.next.empty()) { a.home = a.p; return; }          // -1 ou vazio: para aqui
            const int nx = c.next[static_cast<std::size_t>(rnd(0, static_cast<float>(c.next.size()) - 0.01f))]; bool ok = false;
            for (std::size_t i = 0; i < v.size(); ++i) if (v[i].index == nx) { a.wp = i; ok = true; break; }
            if (!ok) return;
            if (!c.action.empty() && c.action != "None") { const char* sq = c.action == "Magic Low" ? "StandMagiclow" : c.action == "Magic High" ? "StandMagichigh" : c.action == "Pick Up" ? "StandPickup" : "StandFidget"; for (const char* n : {sq, "StandMagichigh"}) if (a.spr->seq(n)) { anim(a, n, false, true); a.busy = true; break; } }
            a.wait = std::max(c.pause, a.mobility >= 9 ? 0.f : a.mobility <= 2 ? 3.f : 0.4f);
            if (a.wait > 0) return;
            cur = a.wp;
        }
        const float j = 2.2f; const V3 to{v[cur].p.x + static_cast<float>(a.id % 3 - 1) * j, v[cur].p.y, v[cur].p.z + static_cast<float>(a.id / 3 % 3 - 1) * j};
        if (!order_move(a.id, to, run) && !order_move(a.id, v[cur].p, run)) { a.wait = 2; ++a.think; }
    } else if (G.state == "Follow") {
        int t = -1; if (G.arg.empty()) t = player; else for (const Actor& x : actors) if (low(x.tag) == low(G.arg) && !x.dead) { t = x.id; break; }
        if (t >= 0 && dist(a.p, actors[static_cast<std::size_t>(t)].p) > 14) order_move(a.id, {actors[static_cast<std::size_t>(t)].p.x + static_cast<float>(a.id % 3 - 1) * 4, actors[static_cast<std::size_t>(t)].p.y, actors[static_cast<std::size_t>(t)].p.z + 4}, run || dist(a.p, actors[static_cast<std::size_t>(t)].p) > 40);
    } else if (G.state == "Flee") {
        if (const Zone* z = script.zone(G.retreat)) { if (!z->has(a.p.x, a.p.y, a.p.z)) order_move(a.id, {(z->lo[0] + z->hi[0]) / 2, z->lo[1], (z->lo[2] + z->hi[2]) / 2}, true); }
    } else if (G.state == "PerimeterZone") {
        if (const Zone* z = script.zone(G.work)) { const float t = rnd(0, 2 * kPi); order_move(a.id, {(z->lo[0] + z->hi[0]) / 2 + std::cos(t) * (z->hi[0] - z->lo[0]) * 0.45f, z->lo[1], (z->lo[2] + z->hi[2]) / 2 + std::sin(t) * (z->hi[2] - z->lo[2]) * 0.45f}, false); a.wait = 3; }
    } else if (!G.arg.empty() && G.state == "Stationary") {
        if (const Zone* z = script.zone(G.arg)) if (!z->has(a.p.x, a.p.y, a.p.z)) { V3 c{rnd(z->lo[0] + 1, std::max(z->lo[0] + 1.5f, z->hi[0] - 1)), z->lo[1], rnd(z->lo[2] + 1, std::max(z->lo[2] + 1.5f, z->hi[2] - 1))}; if (order_move(a.id, c, run)) a.home = c; else a.wait = 1; }
    }
}

// os do esquadrao que estao parados: sentinela (, . / no original): 0 so obedece, 1 responde a quem atira nele, 2 atira em quem ve
void World::tick_squad(Actor& a, float dt) {
    a.alert = std::max(0.f, a.alert - dt); a.think -= dt; if (a.think > 0 || a.sentry < 2 || a.ord != Actor::IDLE || a.busy || a.fallen || tb.on) return;
    a.think = 0.3f; int best = -1; float bc = 0.32f;                // so atira com 33% ou mais de chance (padrao parecido com o do original)
    for (const Actor& t : actors) { if (t.dead || t.off || t.player || !t.hostile) continue; const float d = dist(a.p, t.p); const WMode& m = mode(a); if (d > (m.ranged || m.thrown ? m.range * 0.92f : 12.f)) continue; const float c = hit_chance(a, t); if (c > bc && sees(a, t.p, tall(t))) { bc = c; best = t.id; } }
    if (best >= 0 && !mode(a).thrown) order_attack(a.id, best);
}

}  // namespace ft
