// v24.2: jogo salvo no MEIO da missao: o estado do mapa em texto (vai dentro do .sav da campanha). O mapa e aberto de novo do arquivo do jogo e
// o estado e posto por cima: por isso atores e objetos sao achados pela ORDEM (a leitura do .mis e sempre igual). Codigo e formato NOSSOS.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

#include "ft_world.h"

namespace ft {
namespace {
std::string cl(std::string s) { for (char& c : s) if (c == '|' || c == '\n' || c == '\r') c = ' '; return s; }
std::vector<std::string> cut(const std::string& s) { std::vector<std::string> v; std::size_t p = 0; for (;;) { const std::size_t e = s.find('|', p); v.push_back(s.substr(p, e == std::string::npos ? e : e - p)); if (e == std::string::npos) break; p = e + 1; } return v; }
struct In { std::vector<std::string> v; std::size_t i = 1; std::string s() { return i < v.size() ? v[i++] : std::string(); } int n() { return std::atoi(s().c_str()); } float f() { const float x = static_cast<float>(std::atof(s().c_str())); return std::isfinite(x) ? x : 0.f; } bool b() { return n() != 0; } };
void items(std::ostream& o, const std::vector<Item>& v) { for (const Item& i : v) o << "i|" << cl(i.key) << '|' << cl(i.ent) << '|' << i.count << '|' << i.loaded << '|' << cl(i.tag) << '|' << (i.w ? cl(i.body) : std::string()) << '\n'; }
}  // namespace

std::string World::snapshot() const {
    std::ostringstream o; o << "w|" << actors.size() << '|' << base_actors_ << '|' << objs.size() << '|' << base_objs_ << '|' << time << '|' << kills << '|' << player << "\nsq"; for (int i : squad) o << '|' << i; o << '\n';
    for (const Actor& a : actors) {
        o << "a|" << a.id << '|' << a.p.x << '|' << a.p.y << '|' << a.p.z << '|' << a.yaw << '|' << a.dir << '|' << a.hp << '|' << a.hp_max << '|' << a.ap << '|' << a.dead << '|' << a.off << '|' << a.angry << '|' << a.always_friend << '|' << a.sleeping << '|' << a.group << '|' << a.team << '|' << static_cast<int>(a.stance)
          << '|' << a.player << '|' << a.fallen << '|' << a.riding << '|' << a.hand << '|' << a.armour << '|' << a.mode << '|' << a.kills << '|' << a.killer << '|' << a.sentry << '|' << cl(a.say_click) << '|' << cl(a.say_random) << '|' << cl(a.tag) << '|' << a.foe << '|' << a.alert << '|' << a.home.x << '|' << a.home.y << '|' << a.home.z << '|' << a.born_dead << '|' << a.npc << '|' << cl(a.title) << '|' << a.sneak << '|' << static_cast<int>(a.crip) << '|' << status(a) << '\n';
        if (!a.player) items(o, a.inv);
    }
    for (std::size_t i = 0; i < objs.size(); ++i) { const Object& b = objs[i];
        o << "o|" << i << '|' << static_cast<int>(b.kind) << '|' << b.open << '|' << b.locked << '|' << b.broken << '|' << b.gone << '|' << b.on << '|' << b.alarm << '|' << b.hidden << '|' << b.hp << '|' << b.p.x << '|' << b.p.y << '|' << b.p.z << '|' << cl(b.key) << '|' << cl(b.title) << '|' << cl(b.sprite_name) << '|' << cl(b.tag) << '|' << b.slot << '|' << b.dir << '|' << b.blast_min << '|' << b.blast_max << '|' << b.blast_r << '|' << b.delay << '|' << b.trap << '|' << b.owner << '|' << b.fuse << '|' << static_cast<int>(b.dkind) << '|' << b.special << '|' << b.sensor << '|' << (b.kind == Object::TRAP ? cl(b.look) : std::string()) << '\n'; items(o, b.items); }
    for (std::size_t g = 0; g < groups_.size(); ++g) { const Group& q = groups_[g]; o << "g|" << g << '|' << cl(q.state) << '|' << cl(q.arg) << '|' << q.follow << '|' << q.retreat_zone << '|' << cl(q.retreat) << '|' << cl(q.work) << '|' << q.never_leave << '|' << q.communicate << '\n'; }
    for (std::size_t a = 0; a < script.align.size(); ++a) { o << "al|" << a; for (int v : script.align[a]) o << '|' << v; o << '\n'; }
    if (dir) dir->save_state(o);
    return o.str();
}

bool World::restore(const std::string& s, const std::vector<Actor>& party, std::string& err) {
    std::istringstream f(s); std::string l; if (!std::getline(f, l)) { err = "no world state"; return false; }
    In h{cut(l)}; const std::size_t na = static_cast<std::size_t>(h.n()), ba = static_cast<std::size_t>(h.n()), no = static_cast<std::size_t>(h.n()), bo = static_cast<std::size_t>(h.n()); time = h.f(); kills = h.n(); const int pl = h.n();
    if (h.v[0] != "w" || ba != base_actors_ || bo != base_objs_ || na < ba || no < bo || na > ba + 200 || no > bo + 5000) { err = "the mission file is not the one of this save"; return false; }
    std::vector<std::pair<int, std::string>> status_later; std::string set_status_ready_; std::vector<int> sq; std::vector<Item>* inv = nullptr; std::vector<Item> pool; Actor* cur = nullptr; std::vector<std::pair<int, int>> eq(na, {-1, -1});
    auto item = [&](In& q) { const std::string key = q.s(), ent = q.s(); const int c = q.n(), ld = q.n(); const std::string tg = q.s(); Item it; bool ok = false;
        for (std::size_t k = 0; k < pool.size(); ++k) if (pool[k].key == key) { it = pool[k]; pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(k)); ok = true; break; }
        if (!ok && !ent.empty() && item_model(ent, it)) { it.ent = ent; ok = true; } if (!ok) for (const Actor& a : actors) { for (const Item& i : a.inv) if (i.key == key) { it = i; ok = true; break; } if (ok) break; }
        if (!ok) { it.key = key; it.title = title_of(key); it.ent = ent; } it.count = std::clamp(c, 1, 99999); it.loaded = std::clamp(ld, 0, 9999); it.tag = tg; const std::string am = q.s(); Item mo; if (it.w && !am.empty() && item_model(am, mo)) { mo.ent = am; load_ammo(it, mo); } inv->push_back(it); };
    while (std::getline(f, l)) {
        In q{cut(l)}; const std::string& k = q.v[0];
        if (k == "sq") { for (std::size_t i = 1; i < q.v.size(); ++i) sq.push_back(std::atoi(q.v[i].c_str())); }
        else if (k == "a") {
            const int id = q.n(); if (id < 0 || id >= static_cast<int>(na)) { err = "bad actor"; return false; }
            const bool party_one = std::find(sq.begin(), sq.end(), id) != sq.end();
            const std::size_t me = static_cast<std::size_t>(std::find(sq.begin(), sq.end(), id) - sq.begin());
            if (id >= static_cast<int>(actors.size())) { if (me < party.size()) { if (enlist(party[me], {}) < 0) { err = "recruit"; return false; } } else { err = "actor out of order"; return false; } }
            Actor& a = actors[static_cast<std::size_t>(id)]; cur = &a;
            const bool own = party_one && me < party.size(); if (own) { const Actor& p = party[me]; a.level = p.level; a.xp_total = p.xp_total; a.points = p.points; std::copy(p.special, p.special + 7, a.special); std::copy(p.mod, p.mod + 7, a.mod); a.mod_hp = p.mod_hp; a.sk = p.sk; a.build = p.build; a.perks_due = p.perks_due; a.age = p.age; a.female = p.female; a.face = p.face; a.inv = p.inv; a.refresh(); }
            a.p = {q.f(), q.f(), q.f()}; a.yaw = q.f(); a.dir = std::clamp(q.n(), 0, a.vehicle ? 31 : 7); if (a.vehicle) { const float z = static_cast<float>(a.dir - 4) * 3.14159265f / 16.f; a.vyaw = a.tyaw = std::atan2(std::cos(z) - std::sin(z), std::sin(z) + std::cos(z)); } a.hp = q.n(); a.hp_max = std::max(1, q.n()); a.ap = q.f(); a.dead = q.b(); a.off = q.b(); a.angry = q.b(); a.always_friend = q.b(); a.sleeping = q.b(); a.group = q.n(); a.team = q.n(); a.stance = a.want = static_cast<Stance>(std::clamp(q.n(), 0, 2)); a.player = q.b(); a.fallen = q.b(); a.riding = q.n(); eq[static_cast<std::size_t>(id)].first = q.n(); eq[static_cast<std::size_t>(id)].second = q.n();
            if (own) eq[static_cast<std::size_t>(id)] = {party[me].hand, party[me].armour};      // o .sav guarda so os itens com modelo: os indices sao os de la
            a.mode = std::max(0, q.n()); a.kills = q.n(); a.killer = q.n(); a.sentry = std::clamp(q.n(), 0, 2); a.say_click = q.s(); a.say_random = q.s(); a.tag = q.s(); a.foe = -1; q.n(); a.alert = q.f(); a.home = {q.f(), q.f(), q.f()}; a.born_dead = q.b(); a.npc = q.b(); a.title = q.s(); a.sneak = q.b(); a.crip = static_cast<std::uint8_t>(q.n() & 31); set_status_ready_ = q.s(); if (!own) { std::fill(a.mod, a.mod + 7, 0); a.mod_hp = 0; } status_later.push_back({id, set_status_ready_}); a.path.clear(); a.ord = Actor::IDLE; a.target = a.obj = -1; a.riders.clear(); if (a.vehicle) a.vmax = a.dead || a.hp * 4 <= a.hp_max ? 0.f : a.vmax0;      // v24.3: consertado continua consertado
            pool.clear(); if (!a.player) { pool.swap(a.inv); a.hand = a.armour = -1; } inv = &a.inv;
        }
        else if (k == "i" && inv) item(q);
        else if (k == "o") {
            cur = nullptr; const std::size_t i = static_cast<std::size_t>(q.n()); if (i >= no) { err = "bad object"; return false; } const int kind = q.n(); if (i >= objs.size()) { if (i != objs.size()) { err = "object out of order"; return false; } Object n; n.kind = static_cast<Object::Kind>(std::clamp(kind, 0, 11)); if (n.kind == Object::CORPSE) { n.bx = n.bz = 5; n.by = 2; } objs.push_back(std::move(n)); }
            Object& b = objs[i]; const bool op = q.b(), lk = q.b(), br = q.b(), gn = q.b(), on = q.b(); b.alarm = q.b(); b.hidden = q.b(); b.hp = q.n(); b.p = {q.f(), q.f(), q.f()}; const std::string key = q.s(), ti = q.s(), sp = q.s(), tg = q.s(); const int sl = q.n(); b.dir = q.n(); b.blast_min = q.n(); b.blast_max = q.n(); b.blast_r = q.f(); b.delay = q.f(); if (q.i < q.v.size()) { const int tp = q.n(), ow = q.n(); const float fu = q.f(); const int dk = q.n(), sp2 = q.n(); const bool se = q.b(); const std::string lk2 = q.s(); if (b.kind == Object::TRAP) { b.trap = tp; b.owner = ow < static_cast<int>(na) ? ow : -1; b.fuse = fu; b.dkind = static_cast<DmgKind>(std::clamp(dk, 0, 6)); b.special = sp2; b.sensor = se; b.look = lk2; } }
            if (i >= bo) { b.key = key; b.title = ti; b.sprite_name = sp; b.tag = tg; b.slot = sl; if (!sp.empty()) if ((b.spr = sprite(sp))) b.seq = b.spr->seq("default") ? b.spr->seq("default") : b.spr->seqs.empty() ? nullptr : &b.spr->seqs[0]; }
            const std::string tag0 = b.tag; b.tag = tg;
            if (b.kind == Object::DOOR) { if (lk != b.locked) lock(static_cast<int>(i), lk); if (op != b.open) use_door(static_cast<int>(i), op); }
            else { b.open = op; b.locked = lk; }
            if (br && !b.broken) { b.broken = true; b.solid = false; block(b, false); const Seq* z = nullptr; for (const char* n : {"Broken", "Destroyed", "Break", "Death", "Breaking"}) if (b.spr && (z = b.spr->seq(n))) break; if (z) { b.seq = z; b.fi = static_cast<int>(z->frames.size()) - 1; for (int w : z->frames) if (w >= 0) b.frame = w; b.anim = false; } }
            if (gn && !b.gone && b.solid) block(b, false); b.gone = gn;
            if (b.kind != Object::DOOR && b.on != on) { b.on = on; if (b.kind == Object::LIGHT) b.dirty_light(); else if (b.spr) if (const Seq* z = b.spr->seq(on ? "On" : "Off")) { b.seq = z; for (int w : z->frames) if (w >= 0) { b.frame = w; break; } } }
            if (b.kind == Object::CONTAINER && op && b.spr) if (const Seq* z = b.spr->seq("Opened") ? b.spr->seq("Opened") : b.spr->seq("Open")) { b.seq = z; for (int w : z->frames) if (w >= 0) b.frame = w; }
            pool.clear(); pool.swap(b.items); inv = &b.items;
        }
        else if (k == "g") { const std::size_t g = static_cast<std::size_t>(q.n()); if (g < groups_.size()) { Group& z = groups_[g]; z.state = q.s(); z.arg = q.s(); z.follow = q.n(); z.retreat_zone = q.n(); z.retreat = q.s(); z.work = q.s(); z.never_leave = q.b(); z.communicate = q.n(); } }
        else if (k == "al") { const std::size_t a = static_cast<std::size_t>(q.n()); if (a < script.align.size()) for (int& v : script.align[a]) v = q.n(); }
        else if (dir) dir->load_state(l);
    }
    (void)cur; squad.clear(); for (int i : sq) if (i >= 0 && i < static_cast<int>(actors.size())) squad.push_back(i);
    for (Actor& a : actors) {
        const auto e = eq[static_cast<std::size_t>(a.id)]; const int n = static_cast<int>(a.inv.size()); a.hand = e.first < n ? e.first : -1; a.armour = e.second < n ? e.second : -1; if (a.riding >= 0 && a.riding < static_cast<int>(actors.size())) actors[static_cast<std::size_t>(a.riding)].riders.push_back(a.id); else a.riding = -1;
        dress(a); a.seq = nullptr; a.seq_name.clear(); a.busy = false;
        if (a.dead) { const Seq* z = nullptr; for (const char* nm : {"Death", "StandFallback", "StandFallforward"}) if (a.spr && (z = a.spr->seq(nm))) break; if (z) { a.seq = z; a.loop = false; a.done = true; a.fi = static_cast<int>(z->frames.size()) - 1; for (int w : z->frames) if (w >= 0) a.frame = w; } else idle(a); }
        else if (!a.vehicle) idle(a);
    }
    for (const auto& s2 : status_later) set_status(actors[static_cast<std::size_t>(s2.first)], s2.second);
    player = pl >= 0 && pl < static_cast<int>(actors.size()) ? pl : squad.empty() ? 0 : squad[0]; shots.clear(); fx.clear(); texts.clear(); sounds.clear(); log.clear(); refresh_sides(); return true;
}

void Director::save_state(std::ostream& o) const {
    for (const auto& v : vars) o << "dv|" << cl(v.first) << '|' << cl(v.second) << '\n';
    for (const Objective& v : objectives) o << "do|" << cl(v.key) << '|' << v.done << '\n';
    for (const auto& v : timers) o << "dt|" << cl(v.first) << '|' << v.second.t << '|' << v.second.down << '|' << v.second.run << '|' << v.second.show << '\n';
    for (const std::string& v : debrief) o << "dd|" << cl(v) << '\n';
    o << "dx|" << cl(death_text) << '|' << exits_on << '|' << minimap_ok << '|' << cl(next_mission) << '|' << fired << '|' << t_ << '|' << now_ << '\n';
    o << "dn"; for (std::size_t i = 0; i < done_.size(); ++i) o << '|' << static_cast<int>(done_[i]) << ':' << again_[i]; o << '\n';
    for (const Run& r : runs_) o << "dr|" << r.trig << '|' << r.step << '|' << r.wait << '\n';
    for (const std::string& e : events_) o << "de|" << cl(e) << '\n';
}
void Director::load_state(const std::string& l) {
    In q{cut(l)}; const std::string& k = q.v[0];
    if (!restoring_) { restoring_ = true; vars.clear(); objectives.clear(); timers.clear(); debrief.clear(); runs_.clear(); open_.clear(); events_.clear(); heard_.clear(); ui.clear(); ended.clear(); }
    if (k == "dv") { const std::string a = q.s(); vars[a] = q.s(); } else if (k == "do") { Objective v; v.key = q.s(); v.done = q.b(); objectives.push_back(v); }
    else if (k == "dt") { const std::string a = q.s(); Timer t; t.t = q.f(); t.down = q.b(); t.run = q.b(); t.show = q.b(); timers[a] = t; } else if (k == "dd") debrief.push_back(q.s());
    else if (k == "dx") { death_text = q.s(); exits_on = q.b(); minimap_ok = q.b(); next_mission = q.s(); fired = q.n(); t_ = q.f(); now_ = q.f(); }
    else if (k == "dn") { for (std::size_t i = 0; i < done_.size() && i + 1 < q.v.size(); ++i) { const std::string& s = q.v[i + 1]; const std::size_t c = s.find(':'); done_[i] = static_cast<std::uint8_t>(std::clamp(std::atoi(s.c_str()), 0, 255)); again_[i] = c == std::string::npos ? 0.f : static_cast<float>(std::atof(s.c_str() + c + 1)); } }
    else if (k == "dr") { Run r; r.trig = static_cast<std::size_t>(std::max(0, q.n())); r.step = static_cast<std::size_t>(std::max(0, q.n())); r.wait = q.f(); if (r.trig < s_.triggers.size() && r.step <= s_.triggers[r.trig].actions.size()) runs_.push_back(r); }
    else if (k == "de") events_.push_back(q.s());
}

}  // namespace ft
