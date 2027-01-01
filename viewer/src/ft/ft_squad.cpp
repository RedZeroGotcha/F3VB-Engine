// v24.1: esquadrao, turnos e o que os gatilhos mandam fazer no mundo. Codigo NOSSO.
#include <algorithm>
#include <cmath>

#include "ft_world.h"

namespace ft {
namespace {
float dist(const V3& a, const V3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
constexpr int kEnemy = -4;                                         // HIPOTESE: a matriz vai de -10 a 10; as missoes usam -4 ou menos quando um grupo "vira inimigo"
}  // namespace

bool World::enemies(const Actor& a, const Actor& b) const {
    if (a.id == b.id || (a.group == b.group && a.side < 0)) return false;
    if (a.side >= 0 && b.side >= 0) return a.team != b.team; if (a.side >= 0 || b.side >= 0) { if (a.vehicle || b.vehicle) return (a.vehicle ? a : b).player && [&] { const Actor& v = a.vehicle ? a : b; const Actor& o = a.vehicle ? b : a; return !v.riders.empty() && actors[static_cast<std::size_t>(v.riders[0])].side >= 0 && enemies(actors[static_cast<std::size_t>(v.riders[0])], o); }(); }
    if (a.player && b.player) return false;
    if ((a.angry && b.player && !a.always_friend) || (b.angry && a.player && !b.always_friend)) return true;
    if (a.team == b.team) return false;
    return align(a.team, b.team) <= kEnemy || align(b.team, a.team) <= kEnemy;
}
void World::refresh_sides() {
    const Actor* P = nullptr; for (const Actor& a : actors) if (a.player) { P = &a; break; }
    for (Actor& a : actors) { a.hostile = !a.player && P && enemies(a, *P); a.neutral = !a.player && !a.hostile; if (!a.hostile && a.ord == Actor::ATTACK && a.target >= 0 && actors[static_cast<std::size_t>(a.target)].player) { a.ord = Actor::IDLE; a.foe = a.target = -1; } }
}
bool World::has_tag(const std::string& t) const { const std::string k = low(t); for (const Actor& a : actors) if (low(a.tag) == k) return true; for (const Object& o : objs) if (low(o.tag) == k) return true; return false; }
bool World::at_exit(V3 p) const { return exit_.count((static_cast<std::int64_t>(std::floor(p.x)) << 32) ^ static_cast<std::uint32_t>(static_cast<int>(std::floor(p.z)))) != 0; }
void World::say(int a, const std::string& t) { Actor& x = actors[static_cast<std::size_t>(a)]; x.saying = t; x.say_left = std::clamp(2.f + static_cast<float>(t.size()) * 0.06f, 2.5f, 9.f); }
float World::squad_dist(V3 p) const { float d = 1e9f; for (int i : squad) { const Actor& a = actors[static_cast<std::size_t>(i)]; if (!a.dead) d = std::min(d, dist(a.p, p)); } return d; }

void World::give_xp(int n) {
    int alive = 0; for (int i : squad) alive += !actors[static_cast<std::size_t>(i)].dead; if (!alive || n <= 0) return;
    for (int i : squad) { Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead) continue; a.xp_total += static_cast<float>(n) / static_cast<float>(alive) * (1.f + 0.01f * static_cast<float>(a.dv.xp));
        while (a.xp_total >= static_cast<float>(xp_for(a.level + 1)) && a.level < 50) { ++a.level; const int h = hp_per_level(a.special) + a.dv.hp_level; a.hp_max += h; a.hp += h; a.points += std::max(0, points_per_level(a.special) + a.dv.skill_points); if (a.level % std::max(1, a.dv.perk_rate) == 0) ++a.perks_due; log.push_back(a.title + " reached level " + std::to_string(a.level) + "."); texts.push_back({{a.p.x, a.p.y + a.by, a.p.z}, "LEVEL UP", 0x90FF70, 0}); } }
    log.push_back("+" + std::to_string(n) + " XP");
}
void World::group_state(int g, const std::string& st, const std::string& arg) {
    if (g < 0) return;
    if (static_cast<std::size_t>(g) >= groups_.size()) groups_.resize(static_cast<std::size_t>(g) + 1);
    Group& G = groups_[static_cast<std::size_t>(g)]; G.state = st; G.arg = arg;
    for (Actor& a : actors) if (a.group == g && !a.player && !a.dead) {
        if (st == "Deactivate") { a.off = true; continue; }
        if (a.off) { a.off = false; a.home = a.p; }
        a.wp = 0; a.wait = 0; a.sleeping = false; if (a.ord == Actor::MOVE) { a.ord = Actor::IDLE; a.path.clear(); }
        if (st == "Waypoints") { const auto w = way_.find(low(arg)); if (w != way_.end()) for (std::size_t i = 0; i < w->second.size(); ++i) if (w->second[i].index == 0) { a.wp = i; break; } }
    }
}
void World::join(int i, int g) {
    if (g < 0) return;
    Actor& a = actors[static_cast<std::size_t>(i)]; a.group = g; if (static_cast<std::size_t>(g) < script.team_of.size()) a.team = script.team_of[static_cast<std::size_t>(g)]; a.angry = false; a.off = false;
    const auto k = std::find(squad.begin(), squad.end(), i);
    if (g == 1 && !a.dead) { a.player = true; a.npc = false; a.ord = Actor::IDLE; a.path.clear(); a.foe = -1; if (k == squad.end()) { squad.push_back(i); log.push_back(a.title + " joined the squad."); } }
    else if (k != squad.end()) { squad.erase(k); a.player = false; a.npc = true; if (player == i && !squad.empty()) player = squad[0]; }
    refresh_sides();
}
void World::object_state(const std::string& tag, bool on) {
    const std::string k = low(tag);
    for (std::size_t i = 0; i < objs.size(); ++i) {
        Object& o = objs[i]; if (low(o.tag) != k || o.gone) continue;
        if (o.kind == Object::DOOR) { use_door(static_cast<int>(i), on); continue; }
        if (o.kind == Object::TRAP && on) { blow(i); continue; }
        if (o.kind == Object::SPAWNFX && on) { const V3 p = o.p; const std::string fxn = o.fx_sprite, wav = o.fx_wav; o.on = true; if (Sprite* s = sprite(fxn.empty() ? "sprites/impactfx/explosion big.spr" : fxn)) if (!s->seqs.empty()) fx.push_back({p, s, &s->seqs[0], -1, 0, 0, 0, false, false, 0}); if (!wav.empty()) sounds.push_back({wav, p, 1.f, false}); continue; }
        if (o.on == on) continue;
        o.on = on; if (o.kind == Object::LIGHT) { o.dirty_light(); continue; }
        if (o.spr) if (const Seq* s = o.spr->seq(on ? "On" : "Off")) { o.seq = s; o.fi = -1; o.ft = 1; for (int q : s->frames) if (q >= 0) { o.frame = q; break; } }
    }
    for (Actor& a : actors) if (low(a.tag) == k && a.turret && a.npc) { if (!on) { a.nature = "Dummy"; a.foe = -1; a.ord = Actor::IDLE; } else if (a.nature == "Dummy") a.nature = "Turret"; }
}
void World::lock(int i, bool on) { Object& o = objs[static_cast<std::size_t>(i)]; if (o.kind != Object::DOOR || o.locked == on) return; block(o, on); o.locked = on; if (on && o.open) use_door(i, false); }
bool World::use_door(int i, bool op) {
    Object& o = objs[static_cast<std::size_t>(i)]; if (o.kind != Object::DOOR || o.open == op || !o.spr) return false;
    if (op && o.locked) lock(i, false);
    o.open = op; o.anim = true; o.fi = -1; o.ft = 1; o.open_t = 0; const char* q1 = op ? "OpeningIn" : "ClosingIn"; const char* q2 = op ? "Opening" : "Closing"; o.seq = o.spr->seq(q1) ? o.spr->seq(q1) : o.spr->seq(q2); o.after = op ? (o.spr->seq("OpenedIn") ? "OpenedIn" : "Opened") : "Closed";
    if (!o.seq) { o.anim = false; o.seq = o.spr->seq(op ? "Opened" : "Closed"); if (!o.seq) o.seq = &o.spr->seqs[0]; }
    sound("door" + o.sound + (op ? "open" : "close"), o.p); return true;
}
// chave com a mesma etiqueta da porta (manual do editor) ou a pericia: Lockpick + "Chance to Unlock" da porta, em %
bool World::try_unlock(int ai, int oi) {
    Actor& a = actors[static_cast<std::size_t>(ai)]; Object& o = objs[static_cast<std::size_t>(oi)]; if (a.npc) return false;
    if (!o.tag.empty()) for (int s : squad) for (const Item& i : actors[static_cast<std::size_t>(s)].inv) if (low(i.tag) == low(o.tag)) { lock(oi, false); log.push_back("Unlocked with " + i.title + "."); sound("unlock", o.p); return true; }
    int c = a.sk.v[SK_LOCK] + o.unlock; { int p = 0; for (const Item& i : a.inv) p = std::max(p, i.skill == SK_LOCK ? i.plus : 0); c += p; }      // +20 ou +40: esta no .ent da gazua
    if (c <= 0) { log.push_back("This lock is beyond your skill."); return false; }
    if (rnd(0, 100) < static_cast<float>(std::min(95, c))) { lock(oi, false); log.push_back("Lock picked."); give_xp(25); return true; }
    log.push_back("Lockpick failed (" + std::to_string(std::min(95, c)) + "%)."); return false;
}
void World::use_switch(int ai, int oi) {
    Object& o = objs[static_cast<std::size_t>(oi)]; Actor& a = actors[static_cast<std::size_t>(ai)];
    if (o.alarm) { alarm(oi, ai); return; }
    if (o.science && a.player) { const int c = a.sk.v[SK_SCIENCE] + o.unlock; if (rnd(0, 100) >= static_cast<float>(std::clamp(c, 0, 95))) { log.push_back("Science failed (" + std::to_string(std::clamp(c, 0, 95)) + "%)."); return; } give_xp(50); }
    o.on = !o.on; if (o.spr) if (const Seq* s = o.spr->seq(o.on ? "On" : "Off")) { o.seq = s; o.fi = -1; o.ft = 1; } sound("switch" + o.sound, o.p); if (a.player) log.push_back(o.title + (o.on ? ": on" : ": off"));
}
void World::kill(int i, const std::string& how) {
    Actor& t = actors[static_cast<std::size_t>(i)]; if (t.dead || t.off) return;
    const std::string h = low(how); const DmgKind k = h == "explode" ? DmgKind::Explode : h == "fire" ? DmgKind::Fire : h == "melt" ? DmgKind::Plasma : h == "cutinhalf" ? DmgKind::Energy : h == "electrify" ? DmgKind::Electric : DmgKind::Normal;
    t.killer = -1; die(t, t.hp_max * (h == "bighole" || h == "riddled" ? 1 : 0) + 1, k, h == "riddled");
}
void World::kill_tag(const std::string& tag, const std::string& how) {
    const std::string k = low(tag); for (std::size_t i = 0; i < actors.size(); ++i) if (low(actors[i].tag) == k) kill(static_cast<int>(i), how);
    for (std::size_t i = 0; i < objs.size(); ++i) if (low(objs[i].tag) == k && objs[i].kind == Object::BREAKABLE) break_object(objs[i], -1);
}
void World::hand_over(const std::string& unit, const std::string& item, bool to_human) {
    if (player < 0) return;
    const std::string u = low(unit), it = low(item);
    auto pull = [&](Actor& f, Actor& t) { for (std::size_t i = 0; i < f.inv.size(); ++i) if (low(f.inv[i].tag) == it || low(f.inv[i].key) == it) { t.inv.push_back(f.inv[i]); if (to_human) log.push_back("Received: " + f.inv[i].title); f.inv.erase(f.inv.begin() + static_cast<std::ptrdiff_t>(i)); for (int* q : {&f.hand, &f.armour}) { if (*q == static_cast<int>(i)) *q = -1; else if (*q > static_cast<int>(i)) --*q; } return true; } return false; };
    for (Actor& n : actors) if (low(n.tag) == u) { if (to_human) { if (pull(n, actors[static_cast<std::size_t>(player)])) return; } else for (int s : squad) if (pull(actors[static_cast<std::size_t>(s)], n)) return; }
}
void World::select(int i) { if (std::find(squad.begin(), squad.end(), i) != squad.end() && !actors[static_cast<std::size_t>(i)].dead) player = i; }

// ------------------------------------------------------------------------------------------------ historia: gatilhos, falas soltas, portas, minas
void World::tick_story(float dt) {
    if (dir) dir->update(dt);
    for (Actor& a : actors) if (!a.dead && !a.off && !a.say_random.empty() && a.say_left <= 0 && a.foe < 0 && time > a.say_t) { a.say_t = time + rnd(14, 34); if (dir && squad_dist(a.p) < 90) { const Speech* n = script.node(a.say_random); if (n && !n->window) { const std::string t = dir->say_node(a.id, a.say_random, false); if (!t.empty()) say(a.id, t); } } }
    for (std::size_t i = 0; i < objs.size(); ++i) {
        Object& o = objs[i];
        if (o.kind == Object::DOOR && !o.gone && (o.auto_close || o.sensor)) {
            bool near_door = false; for (const Actor& a : actors) if (!a.dead && !a.off && std::fabs(a.p.x - o.p.x) + std::fabs(a.p.z - o.p.z) < 14 && std::fabs(a.p.y - o.p.y) < 8) { near_door = true; break; }
            if (near_door) { o.open_t = 0; if (o.sensor && !o.open && !o.locked && !o.anim) use_door(static_cast<int>(i), true); } else if (o.open && !o.anim) { o.open_t += dt; if (o.open_t > 3) use_door(static_cast<int>(i), false); }
        } else if (o.kind == Object::TRAP && o.on && !o.gone) {
            int hit = -1; for (int s : squad) { const Actor& a = actors[static_cast<std::size_t>(s)]; if (a.dead || std::fabs(a.p.y - o.p.y) > 5) continue; const float d = std::hypot(a.p.x - o.p.x, a.p.z - o.p.z); if (o.hidden && d < 26 && rnd(0, 100) < static_cast<float>(a.sk.v[SK_TRAPS]) * dt * 0.8f) { o.hidden = false; log.push_back(a.title + " spotted a trap!"); } if (o.owner < 0 && o.sensor && d < 2.6f) { if (a.build.rank(PK_LIGHTSTEP) && rnd(0, 1) < 0.5f) { o.hidden = false; o.sensor = false; log.push_back(lg("trapFound", a.title, o.title)); } else hit = s; } }
            if (hit >= 0) { blow(i); continue; }
        }
    }
}

// ------------------------------------------------------------------------------------------------ turnos (manual p. 13 e 30): individual pela Sequencia, ou o esquadrao todo de uma vez
void World::set_turn_mode(int m) { tb.mode = std::clamp(m, 0, 2); if (!tb.mode && tb.on) end_combat(); }
void World::start_combat() {
    if (!tb.mode || tb.on || player < 0) return;
    tb.on = true; tb.round = 0; tb.quiet = 0; tb.order.clear(); tb.at = 0; log.push_back("Combat: turn based");
    for (Actor& a : actors) if (!a.dead && !a.busy && a.ord != Actor::IDLE) order_stop(a.id);
    next_turn();
}
void World::end_combat() { if (!tb.on) return; tb.on = false; tb.order.clear(); for (Actor& a : actors) { a.tb_done = false; if (!a.dead) a.ap = std::max(a.ap, a.ap_max * 0.5f); } log.push_back("Combat ended."); }
bool World::may_act(const Actor& a) const {
    if (!tb.on) return true;
    if (tb.at >= tb.order.size()) return false;
    const int cur = tb.order[tb.at]; if (cur == a.id) return !a.tb_done;
    return tb.mode == 2 && a.player && actors[static_cast<std::size_t>(cur)].player && !a.tb_done;
}
void World::end_turn() { if (fwd("end", player)) return;
    if (!tb.on || tb.at >= tb.order.size()) return;
    Actor& c = actors[static_cast<std::size_t>(tb.order[tb.at])]; if (!c.player) return;
    if (tb.mode == 2) { for (int s : squad) { actors[static_cast<std::size_t>(s)].tb_done = true; } } else c.tb_done = true;
}
void World::next_turn() {
    // nova rodada: quem esta perto ou ja esta na briga, por Sequencia (2 x percepcao, como no Fallout)
    auto fill = [&]() {
        ++tb.round; tb.order.clear(); tb.at = 0; for (std::size_t k = 0; k < objs.size(); ++k) if (objs[k].kind == Object::TRAP && !objs[k].gone && objs[k].fuse > 0 && (objs[k].fuse -= 5.f) <= 0) blow(k); std::vector<std::pair<int, int>> v; bool foes = false;
        for (Actor& a : actors) { if (a.dead || a.off || a.born_dead) continue; const bool in = human(a) || (a.npc && (a.foe >= 0 || a.alert > 0 || (a.hostile && squad_dist(a.p) < 150 && !a.sleeping))); a.tb_done = false; a.overwatch = false; if (!in) continue; if (a.hostile && (a.foe >= 0 || squad_dist(a.p) < 60)) foes = true; if (match && a.side >= 0) for (const Actor& e : actors) if (!foes && !e.dead && !e.off && e.side >= 0 && e.side != a.side && enemies(a, e) && std::hypot(e.p.x - a.p.x, e.p.z - a.p.z) < 130) foes = true; a.ap = a.ap_max; if (tb.mode == 2 && a.player && a.id != player) continue; v.push_back({-(a.special[PE_] * 2 * 100 + a.special[AG_] + (tb.mode == 2 && a.player ? 100000 : 0)), a.id}); }
        std::sort(v.begin(), v.end()); for (const auto& p : v) tb.order.push_back(p.second);
        tb.quiet = foes ? 0 : tb.quiet + 1;
    };
    if (tb.order.empty() || ++tb.at >= tb.order.size()) { fill(); if (tb.quiet >= 2 || tb.order.empty()) { end_combat(); return; } }
    tb.t = 0; Actor& c = actors[static_cast<std::size_t>(tb.order[tb.at])]; c.think = 0; if (c.player && !c.dead) { player = c.id; for (int s : squad) if (Actor& m = actors[static_cast<std::size_t>(s)]; !m.dead && !m.busy && m.ord != Actor::IDLE) order_stop(s); }      // ordem da rodada passada nao gasta o AP desta
}
void World::tick_turns(float dt) {
    if (!tb.on) return;
    if (tb.at >= tb.order.size()) { next_turn(); return; }
    tb.t += dt; Actor& c = actors[static_cast<std::size_t>(tb.order[tb.at])];
    for (const Actor& a : actors) if (a.busy && !a.dead) return;   // espera as animacoes de quem agiu ou apanhou
    if (!shots.empty()) return;
    if (c.dead || c.off) { if (!(tb.mode == 2 && c.player)) { next_turn(); return; } bool any = false; for (int s : squad) if (!actors[static_cast<std::size_t>(s)].dead && !actors[static_cast<std::size_t>(s)].tb_done) { tb.order[tb.at] = s; any = true; break; } if (!any) next_turn(); return; }
    if (match && human(c) && tb.t > static_cast<float>(match->rules.turn_time) && !c.busy) { order_stop(c.id); c.tb_done = true; }      // tempo do turno (net.turnTimeLimit)
    if (human(c)) { if (tb.mode == 2) { bool left = false; for (int s : squad) left |= !actors[static_cast<std::size_t>(s)].dead && !actors[static_cast<std::size_t>(s)].tb_done; if (!left) next_turn(); } else if (c.tb_done && c.ord == Actor::IDLE) next_turn(); return; }
    if (c.ord == Actor::IDLE && (c.tb_done || c.ap < 1)) { next_turn(); return; }
    if (tb.t > 9.f) { order_stop(c.id); c.ord = Actor::IDLE; next_turn(); }   // rede de seguranca: ninguem prende o turno
}
int World::move_cost(const Actor& a, V3 to) const {
    std::vector<V3> p; if (!find_path(a, to, p, true)) return -1;
    float L = 0; V3 q = a.p; for (const V3& s : p) { L += std::hypot(s.x - q.x, s.z - q.z); q = s; }
    return static_cast<int>(std::ceil(L / 5.f));
}

int World::enlist(const Actor& s, V3 at) {
    Actor a = s; a.id = static_cast<int>(actors.size()); a.spr = sprite(a.sprite_name); if (!a.spr) return -1;
    a.p = a.home = at; a.group = 1; a.team = script.team_of.size() > 1 ? script.team_of[1] : 1; a.player = true; a.npc = false; a.seq = nullptr; a.seq_name.clear(); a.ord = Actor::IDLE; a.dead = a.off = a.busy = a.fallen = false; a.foe = a.target = a.obj = -1; a.riding = -1;
    actors.push_back(std::move(a)); squad.push_back(actors.back().id); idle(actors.back()); refresh_sides(); return actors.back().id;
}
void World::discharge(int i) { squad.erase(std::remove(squad.begin(), squad.end(), i), squad.end()); Actor& a = actors[static_cast<std::size_t>(i)]; a.player = false; a.npc = true; a.off = true; a.group = -3; if (player == i && !squad.empty()) player = squad[0]; }

// ------------------------------------------------------------------------------------------------ gente nova: personagens da criacao e recrutas (.ent)
void World::make_recruit(const std::string& ent, Actor& out, std::string& err) {
    Bytes b; if (text.empty()) for (const char* t : {"locale/game/items.txt", "locale/game/characters.txt", "locale/game/misc.txt"}) if (files.read(t, b, err)) read_locale(b, text);
    Entity e; if (!model(ent, e) || e.type != "Actor") { err = "falta " + ent; return; }
    const std::size_t n = actors.size(); const int id = add_actor(e, {}); if (id < 0) { err = "sem sprite: " + ent; return; }
    Actor a = std::move(actors.back()); actors.resize(n); a.ent = low(ent); a.player = true; a.npc = false; a.group = 1;
    for (const char* h : {"Hand1", "Hand2", "unarmedSlot1", "Armour"}) if (const Prop* q = e.p.find(h)) if (q->v.size() > 32) { Bytes w(q->v.begin() + 4, q->v.end()); Entity x; Item it; std::string er; if (read_entity_file(w, x, er) && item_from(x, nullptr, it)) { if (h[0] == 'u') a.fists = it; else { a.inv.push_back(it); const int k = static_cast<int>(a.inv.size()) - 1; if (h[0] == 'A') { if (it.kind == Item::ARMOUR) a.armour = k; } else if (a.hand < 0 && it.w) a.hand = k; } } }
    if (const Prop* q = e.p.find("Inventory")) if (q->v.size() > 32) { Bytes w(q->v.begin() + 4, q->v.end()); Entity bag; std::string er; if (read_entity_file(w, bag, er)) for (int i = 0; i < bag.p.num("IListSz") && i < 64; ++i) {      // .chr: a mochila vai dentro do arquivo, um .ent por item
        const Prop* l = bag.p.find(("ILink" + std::to_string(i)).c_str()); if (!l || l->v.size() < 32) continue; Bytes x(l->v.begin() + 4, l->v.end()); Entity y; Item it; if (!read_entity_file(x, y, er) || !item_from(y, nullptr, it)) continue; const int n = bag.p.num(("ILinkCnt" + std::to_string(i)).c_str()); if (n > 0) it.count = n; if (it.ent.empty()) it.ent = low(y.p.str("EntPath")); a.inv.push_back(it); } }
    if (!a.fists.w) { Item it; if (item_model("entities/weapons/Punches/punchVersion1.ent", it)) a.fists = it; }
    out = std::move(a);
}

// O equipamento inicial nao esta em nenhum arquivo do jogo: o BOS.exe da um conjunto fixo e mais um punhado de itens por pericia marcada.
// Tabela levantada no executavel e conferida com a mochila do Mick no Wine (72 balas = 48 + 24, 3 lancas, 10 pedras, faca, garrafa...).
void World::starting_kit(Actor& a) {
    struct K { int skill; const char* ent; int n; int slot; };          // slot: 0 = mao, 2 = armadura, -1 = mochila
    static const K kKit[] = {
        {-1, "weapons/SMG/mp5Sub", 1, -1}, {-1, "items/drugs/stimpack", 1, -1}, {-1, "items/armor/bosLeather", 1, 2}, {-1, "items/ammo/ammo9mmBall", 48, -1}, {-1, "items/drinks/nukaNormal", 1, -1}, {-1, "items/food/happyPie", 1, -1},
        {SK_SMALL, "items/ammo/ammo9mmBall", 24, -1}, {SK_SMALL, "items/drinks/booze", 1, -1}, {SK_BIG, "items/food/happyPie", 1, -1}, {SK_BIG, "items/drinks/booze", 2, -1}, {SK_ENERGY, "items/food/donutFood", 3, -1}, {SK_ENERGY, "items/drinks/booze", 1, -1},
        {SK_UNARMED, "weapons/unarmed/brassKnuckles", 1, 0}, {SK_UNARMED, "items/drinks/rotGut", 3, -1}, {SK_UNARMED, "items/drugs/buffoutChem", 1, -1}, {SK_MELEE, "weapons/blades/knife", 1, 0}, {SK_MELEE, "weapons/blades/brokenBottle", 1, -1},
        {SK_THROW, "weapons/spear/spear", 3, 0}, {SK_THROW, "weapons/thrown/rock", 10, -1}, {SK_THROW, "weapons/Grenades/fragGrenade", 1, -1}, {SK_FIRSTAID, "items/Enhancers/firstAidKit", 1, -1}, {SK_FIRSTAID, "items/drugs/poisonChem", 2, -1}, {SK_FIRSTAID, "items/drugs/poisonAntidote", 1, -1},
        {SK_DOCTOR, "items/Enhancers/doctorsBag", 1, -1}, {SK_DOCTOR, "items/food/fruitFood", 3, -1}, {SK_DOCTOR, "weapons/blades/scalpel", 1, -1}, {SK_SNEAK, "weapons/melee/axeHandle", 1, -1}, {SK_LOCK, "items/food/stinkyFood", 1, -1}, {SK_LOCK, "items/money/pullTabs", 25, -1},
        {SK_STEAL, "items/money/pullTabs", 100, -1}, {SK_STEAL, "items/money/scripBOS", 30, -1}, {SK_TRAPS, "weapons/traps/spikeTrap", 4, -1}, {SK_TRAPS, "weapons/traps/grenadeTrap", 1, -1}, {SK_TRAPS, "weapons/explosives/antiPersonnelMine", 3, -1},
        {SK_SCIENCE, "items/drugs/mentatsChem", 1, -1}, {SK_SCIENCE, "items/papers/clipBoard02", 1, -1}, {SK_SCIENCE, "items/drinks/nukaClassic", 4, -1}, {SK_REPAIR, "weapons/melee/crowbar", 1, -1}, {SK_REPAIR, "items/Enhancers/toolKit", 1, -1}, {SK_REPAIR, "items/drinks/booze", 1, -1},
        {SK_PILOT, "items/drinks/beer", 6, -1}, {SK_PILOT, "items/drinks/booze", 1, -1}, {SK_PILOT, "items/drinks/xxxxxBeer", 2, -1}, {SK_PILOT, "items/books/catsPawMag", 1, -1}, {SK_BARTER, "items/books/catsPawMag", 1, -1}, {SK_BARTER, "items/money/pullTabs", 50, -1}, {SK_BARTER, "items/drinks/booze", 1, -1},
        {SK_GAMBLE, "items/money/scripBOS", 500, -1}, {SK_OUTDOOR, "items/drugs/radxChem", 1, -1}, {SK_OUTDOOR, "items/drugs/healingPowder", 1, -1}};
    for (const K& k : kKit) {
        if (k.skill >= 0 && !a.sk.tag[k.skill]) continue;
        const std::string ent = low(std::string("entities/") + k.ent + ".ent"); std::size_t at = a.inv.size();
        if (k.slot < 0) for (std::size_t i = 0; i < a.inv.size(); ++i) if (a.inv[i].ent == ent) at = i;
        if (at < a.inv.size()) { a.inv[at].count += k.n; continue; }
        Item it; if (!item_model(ent, it)) continue;
        it.ent = ent; it.count = k.n; a.inv.push_back(it);
        if (k.slot == 0 && it.w) a.hand = static_cast<int>(a.inv.size()) - 1;
        if (k.slot == 2 && it.kind == Item::ARMOUR) a.armour = static_cast<int>(a.inv.size()) - 1;
    }
    if (a.hand < 0) for (std::size_t i = 0; i < a.inv.size() && a.hand < 0; ++i) if (a.inv[i].w && a.inv[i].w->clip > 0) a.hand = static_cast<int>(i);     // sem pericia de mao: comeca com a MP5
}

}  // namespace ft
