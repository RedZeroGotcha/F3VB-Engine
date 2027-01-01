// v24.1: veiculos do Fallout Tactics (missoes 4, 9...) e cuidar dos outros. Codigo NOSSO.
// Do jogo: velocidade, aceleracao, giro, lugares, tamanho, vida, AC, DT/DR ("Vehicle Attributes"), sons do motor, a torre do tanque e os sprites de 32
// direcoes. HIPOTESE: a conta de dirigir (o carro do original tem outra fisica) e quanto atrapalha atirar em movimento.
#include <algorithm>
#include <cmath>

#include "ft_world.h"

namespace ft {
namespace { constexpr float kU = 4.f, kPi = 3.14159265f; float len2(float x, float z) { return std::sqrt(x * x + z * z); } float dist(V3 a, V3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); } }

bool World::add_vehicle(const Entity& e, V3 p) {
    Actor a; a.id = static_cast<int>(actors.size()); a.slot = e.slot; a.sprite_name = e.p.str("Sprite"); a.spr = sprite(a.sprite_name); if (!a.spr) return false;
    a.vehicle = true; a.key = e.p.str("Display Name"); a.title = title_of(a.key); a.tag = e.p.str("Tag Name"); a.ent = low(e.p.str("EntPath")); a.p = a.home = p; a.team = -2; a.group = -2; a.nature = "Dummy"; a.neutral = true;
    a.bx = e.p.real("Length", 4) * kU * 0.9f; a.bz = a.bx; a.by = e.p.real("Height", 2) * kU; a.vmax = std::max(2.f, e.p.real("Max Speed", 8)) * kU; a.vturn = e.p.real("Turning Rate", 4); a.seats = std::clamp(e.p.num("Num Passangers", 5) + 1, 2, 7);
    a.hp = a.hp_max = 250; Esh at; if (e.p.sub("Current Attributes", at)) a.hp = a.hp_max = std::max(20, at.num("hitPoints", 250));
    { Esh va; if (e.p.sub("Vehicle Attributes", va)) { a.mods = read_attribs(va); for (const auto& m : a.mods) { const int i = m.first, v = m.second; if (i == 18 && a.hp_max == 250) a.hp = a.hp_max = std::max(20, v); else if (i == 23) a.dv.ac += v; else if (i >= 26 && i < 32) a.dv.dt[i - 26] += v; else if (i >= 32 && i < 38) a.dv.res[i - 32] += v; } } a.dv.no_natural_ac = true; }
    { const std::string s = low(a.sprite_name); a.rig = s.find("buggy") != std::string::npos ? "buggy" : s.find("scout") != std::string::npos ? "scout" : s.find("tank") != std::string::npos ? "tank" : "apc"; if (s.find("hummer") != std::string::npos) a.rig = "hum"; }
    a.vmax0 = a.vmax * (1.f + std::min(1.f, e.p.real("Acceleration", 1) * 0.1f));
    if (e.p.num("Gunner Enabled") || a.rig == "tank") { Item it; if (item_model("entities/vehicles/vehicletankturret.ent", it) && it.w) { it.loaded = 30; a.inv.push_back(it); a.hand = 0; a.turret_spr = sprite("sprites/vehicles/tank turret.spr"); } }      // o canhao de 75 mm do tanque
    a.dir = e.p.num("animationRotation") & 31; { const float q = static_cast<float>(a.dir - 4) * kPi / 16.f; a.vyaw = std::atan2(std::cos(q) - std::sin(q), std::sin(q) + std::cos(q)); }   // o inverso de dir32()
    a.tyaw = a.vyaw; if (e.p.str("currentAction") == "Broken") { a.vmax = 0; a.hp = std::min(a.hp, a.hp_max / 4); }
    for (const char* n : {"Parked", "Idle", "default"}) if (const Seq* s = a.spr->seq(a.vmax <= 0 ? "Broken" : n)) { a.seq = s; a.seq_name = n; for (int v : s->frames) if (v >= 0) { a.frame = v; break; } break; }
    if (!a.seq) return false;
    a.loop = true; actors.push_back(std::move(a)); return true;
}
bool World::fits_big(V3 p, float r, float& y) const {              // o carro cabe aqui? (centro e 8 pontos em volta, no mesmo piso)
    if (!walkable(p, y) || std::fabs(y - p.y) > 3.1f) return false;
    for (int k = 0; k < 8; ++k) { const float q = static_cast<float>(k) * kPi / 4; float g; const V3 s{p.x + std::cos(q) * r, y, p.z + std::sin(q) * r}; if (!walkable(s, g) || std::fabs(g - y) > 4) return false; }
    return true;
}
// encostou numa quina: contorna devagar pelo lado que mais aproxima do proximo ponto e, se continuar preso, refaz o caminho
void World::unstick(Actor& a, float dt) {
    const V3 t = a.path[a.step]; const float base = std::atan2(t.z - a.p.z, t.x - a.p.x);
    for (int k = 0; k < 9; ++k) {
        const float q = base + static_cast<float>((k + 1) / 2) * (k % 2 ? 1.f : -1.f) * kPi / 7.f; const V3 c{a.p.x + std::cos(q) * 1.6f, a.p.y, a.p.z + std::sin(q) * 1.6f}; float y;
        if (!walkable(c, y) || std::fabs(y - a.p.y) > 4) continue;
        const V3 n{a.p.x + std::cos(q) * 8 * dt, a.p.y, a.p.z + std::sin(q) * 8 * dt}; if (!walkable(n, y)) continue;
        a.p = {n.x, y, n.z}; float d = q - a.vyaw; while (d > kPi) d -= 2 * kPi; while (d < -kPi) d += 2 * kPi; a.vyaw += std::clamp(d, -2.f * dt, 2.f * dt); break;
    }
    if (len2(t.x - a.p.x, t.z - a.p.z) < 6 && a.step + 1 < a.path.size()) ++a.step;
    const int before = static_cast<int>((a.wait - dt) / 1.2f), now = static_cast<int>(a.wait / 1.2f);
    if (now > before) { std::vector<V3> p; if (find_path(a, a.path.back(), p, true) && !p.empty()) { a.path = std::move(p); a.step = 0; } }
}
void World::tick_vehicle(Actor& a, float dt) {
    // direcao do sprite: 32 passos; 0 = cima-esquerda, horario (como as 8 dos personagens x 4)
    auto dir32 = [](float dx, float dz) { const float sx = dx - dz, sy = -dx - dz, q = std::atan2(sx, -sy); return ((static_cast<int>(std::floor(q / (kPi / 16) + 0.5f)) % 32) + 32 + 4) % 32; };
    const bool driven = !a.riders.empty(); float want = 0; V3 to = a.p; const float was = a.vspeed;
    float drive_ = 1; if (driven) { const Actor& d = actors[static_cast<std::size_t>(a.riders[0])]; drive_ = std::clamp(0.7f + 0.006f * static_cast<float>(d.sk.v[SK_PILOT]), 0.7f, 1.3f) * (d.build.rank(PK_LEADFOOT) ? 1.25f : 1.f); if (tb.on && (!may_act(d) || d.ap < 0.2f)) drive_ = 0; }      // pericia Pilot; Lead Foot: +25%
    if (a.dead) return;
    if (driven && a.ord == Actor::MOVE && a.step < a.path.size()) {
        to = a.path[a.step]; const float L = len2(to.x - a.p.x, to.z - a.p.z); if (L < 5 || (a.step + 1 < a.path.size() && L < 9)) { if (++a.step >= a.path.size()) { a.ord = Actor::IDLE; a.path.clear(); } }
        const float yaw = std::atan2(to.z - a.p.z, to.x - a.p.x); float d = yaw - a.vyaw; while (d > kPi) d -= 2 * kPi; while (d < -kPi) d += 2 * kPi;
        const float turn = (0.7f + 0.35f * a.vturn) * dt; a.vyaw += std::clamp(d, -turn, turn); want = a.vmax * drive_ * 0.6f * std::clamp(1.2f - std::fabs(d), 0.12f, 1.f) * (a.step + 1 >= a.path.size() ? std::clamp(L / 24.f, 0.25f, 1.f) : 1.f);
    }
    a.vspeed += std::clamp(want - a.vspeed, -40.f * dt, 14.f * dt);
    if (a.vspeed > 0.2f) {
        const float dx = std::cos(a.vyaw), dz = std::sin(a.vyaw); V3 n{a.p.x + dx * a.vspeed * dt, a.p.y, a.p.z + dz * a.vspeed * dt}; float y;
        if (fits_big(n, 2.f, y)) { a.p = {n.x, a.p.y + (y - a.p.y) * std::min(1.f, dt * 12), n.z}; a.wait = 0; } else { a.vspeed *= 0.5f; a.wait += dt; if (a.step < a.path.size()) unstick(a, dt); if (a.wait > 6) { a.ord = Actor::IDLE; a.path.clear(); a.wait = 0; } }
        a.dir = dir32(dx, dz); if (a.target < 0) { float q = a.vyaw - a.tyaw; while (q > kPi) q -= 2 * kPi; while (q < -kPi) q += 2 * kPi; a.tyaw += std::clamp(q, -2 * dt, 2 * dt); }
        if (tb.on && driven) { Actor& d = actors[static_cast<std::size_t>(a.riders[0])]; d.ap = std::max(0.f, d.ap - a.vspeed * dt / 12.f); }      // turnos: dirigir gasta o AP de quem dirige
        a.dust_t -= dt * a.vspeed; if (a.dust_t < 0) { a.dust_t = 7; if (Sprite* s = sprite("sprites/impactfx/vehicledust.spr")) if (!s->seqs.empty() && fx.size() < 300) fx.push_back({{a.p.x - dx * a.bx * 0.45f, a.p.y + 0.3f, a.p.z - dz * a.bx * 0.45f}, s, &s->seqs[0], -1, 0, 0, 1.f, false, false, 0}); }
        for (std::size_t i = 0; i < actors.size(); ++i) { Actor& t = actors[i]; if (t.dead || t.off || t.vehicle || t.riding >= 0 || t.player || a.vspeed < 12 || !enemies(actors[static_cast<std::size_t>(a.riders.empty() ? 0 : a.riders[0])], t)) continue; if (len2(t.p.x - a.p.x, t.p.z - a.p.z) < 5 && std::fabs(t.p.y - a.p.y) < 6) hurt(t.id, a.riders[0], static_cast<int>(a.vspeed * 1.6f), DmgKind::Normal, a.p, false); }
    }
    a.engine_t -= dt; if (driven) { if (was < 0.6f && a.vspeed >= 0.6f) { rig_sound(a, "revup"); a.engine_t = 1.2f; } else if (was >= 0.6f && a.vspeed < 0.6f) { rig_sound(a, "revdown"); a.engine_t = 1.2f; } else if (a.engine_t <= 0) { a.engine_t = 2.2f; rig_sound(a, a.vspeed > 0.6f ? "move" : "idle", a.vspeed > 0.6f ? 0.5f : 0.25f); } }
    const char* n = a.vspeed > 0.6f ? "Driving" : driven ? "Idle" : "Parked"; if (a.vmax > 0) anim(a, a.spr->seq(n) ? n : "default", true);
}
void World::rig_sound(Actor& v, const char* what, float vol) { std::string n = "sound/game/veh" + v.rig + "_" + what + ".wav"; if (!files.has(n)) n = std::string("sound/game/vehapc_") + what + ".wav"; if (files.has(n)) sounds.push_back({n, v.p, vol, false}); }
// destruido: quem estava dentro sai machucado (as animacoes DeathExplode, DeathElectrify, Death sao do sprite)
void World::wreck(Actor& v) {
    const std::vector<int> r = v.riders; const int id = v.id; { Actor& q = actors[static_cast<std::size_t>(id)]; const std::string s = "sound/game/veh" + q.rig + "_death1.wav"; sounds.push_back({files.has(s) ? s : "sound/game/vehapc_death1.wav", q.p, 1.f, false}); }
    leave_vehicle(id); for (int k : r) hurt(k, -1, static_cast<int>(rnd(15, 40)), DmgKind::Explode, actors[static_cast<std::size_t>(id)].p, false);
}
// atirar de dentro: cada um com a arma dele, sem animacao de corpo; no tanque so o canhao (com a pericia do melhor atirador de armas grandes)
void World::ride(Actor& a, float dt) {
    (void)dt; Actor& v = actors[static_cast<std::size_t>(a.riding)]; if (a.ord != Actor::ATTACK) return; if (tb.on && !may_act(a)) return;
    const auto stop = [&]() { a.ord = Actor::IDLE; a.target = -1; v.target = -1; };
    if (a.target < 0 || actors[static_cast<std::size_t>(a.target)].dead) { stop(); return; }
    const Actor& t = actors[static_cast<std::size_t>(a.target)]; const bool gun = v.turret_spr && !v.inv.empty(); if (v.turret_spr && !gun) { stop(); return; }
    if (gun) { v.sk = a.sk; std::copy(a.special, a.special + 7, v.special); v.target = a.target; v.mode = 0; float q = std::atan2(t.p.z - v.p.z, t.p.x - v.p.x) - v.tyaw; while (q > kPi) q -= 2 * kPi; while (q < -kPi) q += 2 * kPi; v.tyaw += std::clamp(q, -2.5f * dt, 2.5f * dt); if (std::fabs(q) > 0.15f) return; }
    Actor& s = gun ? v : a; const WMode& m = mode(s); if (!m.ranged && !m.thrown) { if (a.player) log.push_back(lg("badReachRange")); stop(); return; }
    if (dist(v.p, t.p) > (m.thrown ? throw_range(a, m) : m.range) * 0.95f || !sees(v, t.p, t.by)) { if (a.player && !gun) log.push_back(lg("badReachRange")); stop(); return; }
    if (s.hand >= 0 && s.inv[static_cast<std::size_t>(s.hand)].w && s.inv[static_cast<std::size_t>(s.hand)].w->clip > 0 && s.inv[static_cast<std::size_t>(s.hand)].loaded <= 0) { if (gun || !reload(a.id)) stop(); a.busy = false; return; }
    const int cost = attack_ap(a, m); if (a.ap < static_cast<float>(cost)) { if (tb.on) stop(); return; }
    a.ap -= static_cast<float>(cost); s.aim = aim_point(s, t); if (gun) { const Sprite* q = v.turret_spr; (void)q; if (Sprite* f = v.turret_spr) if (const Seq* o = f->seq("AttackOverlay")) fx.push_back({v.p, f, o, -1, 0, v.dir, 1.f, false, false, 0}); }
    fire(s); if (tb.on) a.ord = Actor::IDLE; if (tb.mode && !tb.on && a.player) start_combat();
}
void World::order_board(int i, int v) { if (fwd("board", i, v)) return; Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || a.riding >= 0 || v < 0 || !actors[static_cast<std::size_t>(v)].vehicle || actors[static_cast<std::size_t>(v)].dead) return; if (actors[static_cast<std::size_t>(v)].vspeed > 3) { log.push_back(lg("vehicleMoving")); return; } a.ord = Actor::BOARD; a.target = v; a.path.clear(); a.repath = 0; a.obj = -1; }
void World::order_talk(int i, int t) { if (fwd("talk", i, t)) return; Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || !may_act(a) || t < 0 || t == i) return; a.ord = Actor::PICK; a.target = t; a.path.clear(); a.repath = 0; a.obj = -1; }
void World::leave_vehicle(int vi) { if (relay) { fwd("leave", player, vi); return; }
    if (vi < 0) return;
    Actor& v = actors[static_cast<std::size_t>(vi)]; int k = 0;
    for (int r : v.riders) { Actor& a = actors[static_cast<std::size_t>(r)]; a.riding = -1; float y; for (int t = 0; t < 48; ++t) { const float R = v.bx * 0.55f + 2.f + static_cast<float>(t / 12) * 3.f, q = static_cast<float>(k * 2 + t) * kPi / 6; const V3 c{v.p.x + std::cos(q) * R, v.p.y + 1, v.p.z + std::sin(q) * R}; if (walkable(c, y)) { a.p = {c.x, y, c.z}; break; } } ++k; a.ord = Actor::IDLE; a.path.clear(); idle(a); }
    if (!v.riders.empty() && !v.dead) rig_sound(v, "off"); v.riders.clear(); v.target = -1; v.ord = Actor::IDLE; v.path.clear(); v.player = false; v.npc = true;
}
void World::order_heal(int i, int t) { if (fwd("healother", i, t)) return; Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || !may_act(a) || t < 0) return; if (t == i) { heal(i); return; } a.ord = Actor::HEAL; a.target = t; a.path.clear(); a.repath = 0; a.obj = -1; }
void World::order_skill(int i, int sk, int t, int o) { if (fwd("skill", i, sk, t, o)) return;
    Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || !may_act(a)) return;
    if (o >= 0) {
        const Object& b = objs[static_cast<std::size_t>(o)]; const bool ok = (sk == SK_LOCK && (b.kind == Object::DOOR || b.kind == Object::CONTAINER)) || (sk == SK_TRAPS && b.kind == Object::TRAP) || ((sk == SK_SCIENCE || sk == SK_REPAIR) && b.kind == Object::SWITCH) || (sk == SK_STEAL && b.kind == Object::CONTAINER);
        if (ok) order_use(i, o); else log.push_back("That does nothing."); return;
    }
    if (t < 0) return; const Actor& T = actors[static_cast<std::size_t>(t)];
    if (sk == SK_FIRSTAID || sk == SK_DOCTOR) { if (T.vehicle) log.push_back("That does nothing."); else order_heal(i, t); return; }
    const bool machine = T.vehicle || low(T.sprite_name).find("robot") != std::string::npos;
    if ((sk == SK_STEAL && !T.player && !machine) || (sk == SK_REPAIR && machine)) { a.ord = Actor::HEAL; a.skill_use = sk; a.target = t; a.path.clear(); a.repath = 0; a.obj = -1; return; }
    log.push_back("That does nothing.");
}
// v24.3: roubar abre a janela com o que a pessoa carrega (menos o que esta na mao e vestido); cada item e um teste.
// HIPOTESE: Steal contra a percepcao; item pesado e de frente atrapalham (Pickpocket tira isso); pego = o grupo vira inimigo.
bool World::steal(int i, int ti) {
    Actor& a = actors[static_cast<std::size_t>(i)]; Actor& t = actors[static_cast<std::size_t>(ti)]; std::vector<Item> can; for (int k = 0; k < static_cast<int>(t.inv.size()); ++k) if (k != t.hand && k != t.armour) can.push_back(t.inv[static_cast<std::size_t>(k)]);
    if (can.empty()) { log.push_back(t.title + " has nothing to steal."); return false; } const int c = ap_cost(a, 2); if (a.ap < static_cast<float>(c)) { log.push_back(lg("badAP")); return false; } a.ap -= static_cast<float>(c);
    Object o; o.kind = Object::CORPSE; o.gone = true; o.steal = ti; o.slot = ti; o.title = t.title; o.key = t.key; o.p = t.p; o.items = can; int at = -1; for (std::size_t q = 0; q < objs.size(); ++q) if (objs[q].steal >= 0) at = static_cast<int>(q); if (at < 0) { objs.push_back(std::move(o)); at = static_cast<int>(objs.size()) - 1; } else objs[static_cast<std::size_t>(at)] = std::move(o);
    log.push_back("@steal:" + std::to_string(at)); return true;
}
bool World::steal_item(int i, int ti, const Item& it) {
    Actor& a = actors[static_cast<std::size_t>(i)]; Actor& t = actors[static_cast<std::size_t>(ti)]; if (t.dead || std::hypot(a.p.x - t.p.x, a.p.z - t.p.z) > 14) { log.push_back(lg("skillOutOfReach", a.title, t.title)); return false; }
    const int dd = std::abs(dir8(a.p.x - t.p.x, a.p.z - t.p.z) - t.dir), turn = std::min(dd, 8 - dd); const float hard = a.build.rank(PK_PICKPOCKET) ? 0.f : 3.f * std::max(0.f, it.weight) + (turn < 2 ? 25.f : 0.f);
    const float c = std::clamp(static_cast<float>(a.sk.v[SK_STEAL] + (a.sneak ? 15 : 0) + (t.sleeping || t.ko > 0 ? 40 : 0) - 4 * t.special[PE_]) - hard, 5.f, 95.f);
    if (rnd(0, 100) < c) { for (std::size_t k = 0; k < t.inv.size(); ++k) if (static_cast<int>(k) != t.hand && static_cast<int>(k) != t.armour && t.inv[k].key == it.key && t.inv[k].count == it.count) { t.inv.erase(t.inv.begin() + static_cast<std::ptrdiff_t>(k)); for (int* q : {&t.hand, &t.armour}) if (*q > static_cast<int>(k)) --*q; stack(a.inv, it); log.push_back("Stole " + it.title + "."); if (dir) dir->skilled("steal"); give_xp(10); return true; } return false; }
    log.push_back(lg("fail")); if (rnd(0, 1) < 0.5f && !t.always_friend) { log.push_back(lg("stealCaught", a.title)); a.sneak = false; if (!(a.build.rank(PK_BLUFF) && rnd(0, 10) < static_cast<float>(a.special[CH_]))) { for (Actor& f : actors) if (f.npc && !f.always_friend && f.group == t.group) f.angry = true; refresh_sides(); } }
    return false;
}
// conserto: precisa do kit de ferramentas (mensagem do jogo) e gasta um uso. Custo em AP da tabela (15 = todos). HIPOTESE: quanto conserta
static int kit_of(const Actor& a, int skill) { for (std::size_t n = 0; n < a.inv.size(); ++n) if (!a.inv[n].chem && a.inv[n].skill == skill && (a.inv[n].kind == Item::HEAL || a.inv[n].kind == Item::TOOL)) return static_cast<int>(n); return -1; }
static void use_up(Actor& a, int k) { if (k < 0 || --a.inv[static_cast<std::size_t>(k)].count > 0) return; a.inv.erase(a.inv.begin() + k); for (int* q : {&a.hand, &a.armour}) if (*q > k) --*q; }
bool World::repair(int i, int ti) {
    Actor& a = actors[static_cast<std::size_t>(i)]; Actor& t = actors[static_cast<std::size_t>(ti)]; if (t.hp >= t.hp_max) { log.push_back(lg("repairDoesntNeed", a.title, t.title)); return false; } const int k = kit_of(a, SK_REPAIR); if (k < 0) { log.push_back(lg("repairRequiresItem", a.title)); return false; }
    const int cost = ap_cost(a, 15); if (a.ap < static_cast<float>(cost)) { log.push_back(lg("badAP")); return false; } a.ap -= static_cast<float>(cost); sounds.push_back({"sound/game/userepairkit.wav", a.p, 1.f, false});
    if (rnd(0, 100) >= static_cast<float>(std::min(95, a.sk.v[SK_REPAIR] + 20))) { log.push_back(lg("repairFail", a.title)); return false; } const int n = static_cast<int>(rnd(10, 25)) + a.sk.v[SK_REPAIR] / 5; t.hp = std::min(t.hp_max, t.hp + n); if (t.vehicle && t.vmax <= 0 && t.hp * 2 >= t.hp_max) { t.vmax = t.vmax0; anim(t, "Parked", true, true); }      // consertado ate a metade: volta a andar
    texts.push_back({{t.p.x, t.p.y + t.by, t.p.z}, "+" + std::to_string(n), 0x60FF60, 0}); log.push_back(t.hp >= t.hp_max ? lg("repairFull", a.title, t.title) : lg("repair", a.title, t.title, n)); use_up(a, k); return true;
}
// First Aid: 10 AP e um kit de primeiros socorros; Doctor: 15 AP e a maleta, cura membros. (Tabela e mensagens do jogo.) STAT tira 2 AP por nivel, Healer soma 4-10.
bool World::heal_other(int i, int ti) {
    Actor& a = actors[static_cast<std::size_t>(i)]; Actor& t = actors[static_cast<std::size_t>(ti)]; if (t.dead) return false; const int bag = kit_of(a, SK_DOCTOR), aid = kit_of(a, SK_FIRSTAID);
    if (t.hp >= t.hp_max && !t.crip) { if (a.player) log.push_back(lg("healDoesntNeed", a.title, t.title)); return false; }
    const bool doc = (t.crip && bag >= 0) || (aid < 0 && bag >= 0); const int k = doc ? bag : aid;
    if (k < 0) { for (std::size_t n = 0; n < a.inv.size(); ++n) if (a.inv[n].kind == Item::HEAL && a.inv[n].chem && t.hp < t.hp_max) return use_item(i, static_cast<int>(n), ti); log.push_back(lg(t.crip ? "healRequiresDoctor" : "healRequiresFirstAid", a.title)); return false; }
    if (!doc && t.hp >= t.hp_max) { log.push_back(lg("healRequiresDoctor", a.title)); return false; }
    const int cost = ap_cost(a, std::max(1, (doc ? 15 : 10) - 2 * a.build.rank(PK_STAT))); if (a.ap < static_cast<float>(cost)) { log.push_back(lg("badAP")); return false; } a.ap -= static_cast<float>(cost); sounds.push_back({"sound/game/usemedkit.wav", a.p, 0.8f, false});
    const auto pose = [&]() { for (const char* n : {"CrouchMagic", "StandMagiclow"}) if (a.spr->seq(n)) { anim(a, n, false, true); a.busy = true; break; } }; const int sk = std::min(95, a.sk.v[doc ? SK_DOCTOR : SK_FIRSTAID] + 20);
    if (rnd(0, 100) >= static_cast<float>(sk)) { log.push_back(lg("healFail", a.title, t.title)); pose(); return false; }
    if (doc && t.crip) { for (int b : {16, 1, 2, 4, 8}) if (t.crip & b) { t.crip = static_cast<std::uint8_t>(t.crip & ~b); break; } log.push_back(t.crip ? a.title + " treats " + t.title + "." : lg("healAllCripples", a.title, t.title)); }
    if (t.hp < t.hp_max) { const int n = static_cast<int>(rnd(5, 12)) + sk / 8 + (a.build.rank(PK_HEALER) ? static_cast<int>(rnd(4, 10.99f)) : 0); const int was = t.hp; t.hp = std::min(t.hp_max, t.hp + n); texts.push_back({{t.p.x, t.p.y + t.by, t.p.z}, "+" + std::to_string(t.hp - was), 0x60FF60, 0}); log.push_back(t.hp >= t.hp_max ? lg("healFull", a.title, t.title) : lg("heal", a.title, t.title, t.hp - was)); }
    use_up(a, k); pose(); return true;
}

}  // namespace ft
