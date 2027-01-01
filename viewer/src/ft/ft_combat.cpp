// v24.2: o jeito de falar do combate do Fallout Tactics: frases de quem luta (taunts.txt), como cada um morreu e onde foi o golpe (combat.txt),
// filtro de palavroes (badwords.txt), tiro mirado e membros feridos. Os textos vem da copia da pessoa. Codigo NOSSO.
// MEDIDO no original: a penalidade de cada lugar (cabeca 20, olhos 30, bracos e virilha 15, pernas 10) e +1 AP no tiro mirado. HIPOTESE: quanto cada ferida atrapalha; com que frequencia falam.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "ft_world.h"

namespace ft {
namespace {
bool has(const std::string& s, const char* k) { return s.find(k) != std::string::npos; }
void swap_all(std::string& s, const std::string& a, const std::string& b) { if (a.empty()) return; for (std::size_t p = 0; (p = s.find(a, p)) != std::string::npos; p += b.size()) s.replace(p, a.size(), b); }
}  // namespace

const char* loc_key(int l) { static const char* k[] = {"", "torso", "head", "eyes", "right arm", "left arm", "groin", "left leg", "right leg"}; return k[std::clamp(l, 0, 8)]; }
int loc_penalty(int l) { static const int p[] = {0, 0, 20, 30, 15, 15, 15, 10, 10}; return p[std::clamp(l, 0, 8)]; }

void World::load_combat_text() {
    if (!lines_.empty()) return; Bytes d; std::string e; if (files.read("locale/game/combat.txt", d, e)) read_locale(d, combat_); lines_["?"].push_back("");
    // taunts.txt repete a mesma chave em cada frase: le linha por linha
    if (files.read("locale/game/taunts.txt", d, e)) { std::string s(d.begin(), d.end()); std::size_t i = 0; while (i < s.size()) { std::size_t n = s.find('\n', i); if (n == std::string::npos) n = s.size(); const std::string l = s.substr(i, n - i); i = n + 1; const std::size_t q = l.find('='), a = l.find('{'), b = l.rfind('}'); if (l.rfind("//", 0) == 0 || q == std::string::npos || a == std::string::npos || b == std::string::npos || b < a || q > a) continue; std::string k = low(l.substr(0, q)); while (!k.empty() && k.back() <= ' ') k.pop_back(); if (k.size() > 6 && k.compare(k.size() - 5, 5, "_miss") == 0) k += "ed"; lines_[k].push_back(l.substr(a + 1, b - a - 1)); } }
    if (files.read("locale/game/badwords.txt", d, e)) { std::string s(d.begin(), d.end()); std::size_t i = 0; while (i < s.size()) { std::size_t n = s.find('\n', i); if (n == std::string::npos) n = s.size(); const std::string l = s.substr(i, n - i); i = n + 1; const std::size_t a = l.find('{'), b = l.find('}'), c = l.find('{', b == std::string::npos ? l.size() : b), f = l.find('}', c == std::string::npos ? l.size() : c); if (a == std::string::npos || b == std::string::npos || c == std::string::npos || f == std::string::npos) continue; bad_.push_back({low(l.substr(a + 1, b - a - 1)), l.substr(c + 1, f - c - 1)}); } }
    if (files.read("tables/races.txt", d, e)) { std::string s(d.begin(), d.end()); const std::size_t end = s.find("usable_races"); std::size_t i = s.find("races = {"); while (i != std::string::npos && i < end) { const std::size_t a = s.find("{ {", i); if (a == std::string::npos || a > end) break; const std::size_t b = s.find('}', a), c = s.find('{', b), f = s.find('}', c); if (b == std::string::npos || c == std::string::npos || f == std::string::npos) break; phys_[low(s.substr(a + 3, b - a - 3))] = low(s.substr(c + 1, f - c - 1)); i = f; } }
}
std::string World::clean_words(const std::string& s0) const {      // opcao LANGUAGE FILTER
    if (!rules.clean) return s0; std::string s = " " + s0 + " "; for (const auto& w : bad_) { std::string l = low(s); for (std::size_t p = 0; (p = l.find(w.first, p)) != std::string::npos;) { s.replace(p, w.first.size(), w.second); l = low(s); p += std::max<std::size_t>(1, w.second.size()); } } return s.substr(1, s.size() - 2);
}
std::string World::phys_of(const Actor& a) const {
    const auto i = phys_.find(low(a.race)); if (i != phys_.end()) return i->second; std::string s = low(a.sprite_name); const std::size_t p = s.rfind('/'); if (p != std::string::npos) s = s.substr(p + 1); std::string best = "humanoid"; std::size_t n = 0; for (const auto& r : phys_) if (r.first.size() > n && s.rfind(r.first, 0) == 0) { n = r.first.size(); best = r.second; } return best;
}
std::string World::death_line(const Actor& t, const std::string& kind) const {
    std::string s; for (const std::string& k : {"extra" + phys_of(t) + "death" + low(kind), "extra" + phys_of(t) + "death", std::string("extrahumanoiddeath")}) { const auto i = combat_.find(k); if (i != combat_.end()) { s = i->second; break; } } if (s.empty()) return t.title + " was killed.";
    const std::string g = phys_of(t) != "humanoid" && phys_of(t) != "deathclaw" ? "thing" : t.female || has(low(t.sprite_name), "female") ? "female" : "male"; for (const char* k : {"he", "himself", "him", "his"}) { const auto i = combat_.find("combatsex" + g + k); const std::string v = i == combat_.end() ? std::string(" ") + k + " " : i->second; swap_all(s, std::string("<sex1_") + k + ">", v); swap_all(s, std::string("<sex_") + k + ">", v); }
    swap_all(s, "<person>", t.title); return clean_words(s);
}
void World::taunt(Actor& a, const char* what, float chance) {
    if (a.dead || a.vehicle || a.turret || a.say_left > 0 || taunt_t_ > time || rnd(0, 1) > chance) return; const std::string s = low(a.sprite_name), p = phys_of(a); if (p != "humanoid" && p != "deathclaw" && p.rfind("robot", 0) != 0) return;
    const std::string who = p == "deathclaw" ? "deathclaw" : p.rfind("robot", 0) == 0 ? "robot" : has(s, "ghoul") ? "ghoul" : has(s, "mutant") ? "mutant" : has(s, "reaver") ? "reaver" : has(s, "tribal") && a.npc ? "tribal" : has(s, "citizen") || a.coward ? "wimpy" : "generic";
    const auto i = lines_.find(who + "_" + what); if (i == lines_.end() || i->second.empty()) return; taunt_t_ = time + 1.6f; say(a.id, clean_words(i->second[static_cast<std::size_t>(rnd(0, static_cast<float>(i->second.size()) - 0.01f))]));
}
// onde pegou: mirado = o lugar pedido; senao sorteio. Critico num lugar deixa ferida (o medico cura)
int World::hit_place(const Actor& a) { if (a.aimed && a.aimloc > 0) return a.aimloc; const float r = rnd(0, 100); return r < 42 ? 1 : r < 50 ? 2 : r < 52 ? 3 : r < 63 ? 4 : r < 74 ? 5 : r < 80 ? 6 : r < 90 ? 7 : 8; }
void World::wound(Actor& t, int loc, int by) {
    if (t.dead || t.vehicle || t.turret || phys_of(t) != "humanoid") return; std::uint8_t b = 0; const char* say_k = "torso"; if (loc == 3) { b = 16; say_k = "eyes"; } else if (loc == 4) { b = 1; say_k = "arm"; } else if (loc == 5) { b = 2; say_k = "arm"; } else if (loc == 7) { b = 4; say_k = "leg"; } else if (loc == 8) { b = 8; say_k = "leg"; } else if (loc == 2) say_k = "head"; else if (loc == 6) say_k = "groin";
    if (b && !(t.crip & b) && rnd(0, 10) > static_cast<float>(t.special[EN_]) * 0.7f) { t.crip |= b; static const std::pair<int, const char*> n[] = {{1, "right arm"}, {2, "left arm"}, {4, "left leg"}, {8, "right leg"}}; std::string w = "eyes"; for (const auto& q : n) if (q.first == b) w = q.second; log.push_back(t.title + ": critical to the " + w + (b == 16 ? ", blinded" : ", crippled") + "."); }
    if (by >= 0) taunt(actors[static_cast<std::size_t>(by)], say_k, 0.6f);
}
// as mensagens de combate do proprio jogo (combat.txt). O \x01 na frente = so no registro de texto, sem aparecer no canto da tela
std::string World::fill(const std::string& key, const Actor& o, const Actor* t, int dmg, int loc) const {
    const auto g = [&](const std::string& k) { const auto i = combat_.find(k); return i == combat_.end() ? std::string() : i->second; }; std::string s = g(key); if (s.empty()) return o.title + (dmg ? " hit " + (t ? t->title : "") + " for " + std::to_string(dmg) + "." : " missed.");
    std::string am = g(dmg <= 0 ? "combatamountnodamage" : dmg == 1 ? "combatamountsingledamage" : "combatamountmultipledamage"); swap_all(am, "<amount>", std::to_string(dmg)); swap_all(s, "<amount_string>", am); swap_all(s, "<attacker>", o.title); if (t) swap_all(s, "<target>", t->title);
    if (loc > 0) { std::string l = t ? g("combatlocation" + phys_of(*t) + "0" + std::to_string(loc)) : ""; swap_all(s, "<location_string>", l.empty() ? loc_key(loc) : l); } swap_all(s, "<critical_string>", ""); return clean_words(s);
}
void World::hit_log(const Actor& o, const Actor& t, int dmg, bool crit, int loc) { log.push_back("\x01" + fill(std::string(crit ? "combatcriticalhittarget" : loc > 1 ? "combathittarget" : "combathittarget_1") + (loc > 1 ? "location" : ""), o, &t, dmg, loc)); }
float World::limb_speed(const Actor& a) const { const int n = (a.crip >> 2 & 1) + (a.crip >> 3 & 1); return n == 2 ? 0.45f : n == 1 ? 0.7f : 1.f; }


// ------------------------------------------------------------------------------------------------ v24.3: criticos, falhas, sangue
// Chance: a da ficha + o bonus do lugar mirado (tabela do BOS.exe: cabeca 10, olhos 30, bracos 7, virilha 8, pernas 5).
float World::crit_chance(const Actor& a) const { static const int b[] = {0, 0, 10, 30, 7, 7, 8, 5, 5}; return static_cast<float>(a.npc ? a.special[LK_] : a.dv.crit) + (a.aimed ? static_cast<float>(b[std::clamp(a.aimloc, 0, 8)]) : 0.f); }
bool World::drop_weapon(Actor& a) {
    if (a.hand < 0 || a.hand >= static_cast<int>(a.inv.size()) || a.turret || a.vehicle) return false; const int k = a.hand; if (!a.inv[static_cast<std::size_t>(k)].w || a.inv[static_cast<std::size_t>(k)].count > 1) return false;
    const bool busy = a.busy; a.busy = true; const bool ok = drop(a.id, k); a.busy = busy; return ok;
}
// As consequencias sao as das mensagens do jogo (combat.txt). HIPOTESE: a chance de cada uma (o jogo tem as frases, nao os pesos). Better Criticals soma 20 na tabela.
int World::crit_effect(Actor& a, Actor& t) {
    const auto msg = [&](const char* k) { const auto i = combat_.find(k); if (i != combat_.end() && (a.player || t.player)) { std::string s = i->second; const bool fem = t.female || has(low(t.sprite_name), "female"); swap_all(s, "<sex1_him>", fem ? " her " : " him "); swap_all(s, "<sex1_his>", fem ? " her " : " his "); log.push_back("\x01" + t.title + ":" + s); } };
    const float r = rnd(0, 100) + (a.build.rank(PK_BETTERCRIT) ? 20.f : 0.f) - (a.build.has(TR_HEAVYHAND) && a.hand < 0 ? 30.f : 0.f); const bool solid = phys_of(t).find("robot") != std::string::npos || t.turret || t.vehicle; const int loc = a.aimed ? a.aimloc : 0;
    if (!solid && loc == 2 && r > 55 && rnd(0, 1) < (t.build.rank(PK_BONEHEAD) ? 0.5f : 1.f)) { msg("criticalhitknockout"); knock(t, 6); return 200; }
    if (r < 45) { msg("criticalhitdoubledamage"); return 200; }
    if (r < 60) { hit_pass_ = true; msg("criticalhitbypassarmour"); return 150; }
    if (r < 75 && !solid) { if (rnd(0, 1) > 0.4f * static_cast<float>(t.build.rank(PK_STONEWALL))) { msg("criticalhitknockover"); knock(t, 1); } return 150; }
    if (r < 84 && !solid && t.hand >= 0) { if (drop_weapon(t)) msg("criticalhitdropweapon"); return 150; }
    if (r < 92 && !solid) { if (rnd(0, 1) < (t.build.rank(PK_BONEHEAD) ? 0.5f : 1.f)) { msg("criticalhitknockout"); knock(t, 5); } return 150; }
    msg("criticalhitmegadamage"); return 300;
}
// Falha critica de quem errou. HIPOTESE: 3% (menos com sorte); com Jinxed por perto, metade dos erros vira falha
void World::fumble(Actor& a) {
    bool jinx = false; for (int s : squad) jinx |= actors[static_cast<std::size_t>(s)].build.has(TR_JINXED) && !actors[static_cast<std::size_t>(s)].dead; if (a.dead || a.vehicle || a.turret || rnd(0, 100) > (jinx ? 35.f : std::max(0.5f, 4.f - 0.4f * static_cast<float>(a.special[LK_])))) return;
    const auto msg = [&](const char* k) { const auto i = combat_.find(k); if (i != combat_.end() && (a.player || squad_dist(a.p) < 80)) { std::string s = i->second; const bool fem = a.female || has(low(a.sprite_name), "female"); swap_all(s, "<sex1_his>", fem ? " her " : " his "); swap_all(s, "<sex1_himself>", fem ? " herself" : " himself"); log.push_back("\x01" + a.title + " missed," + s); } };
    const float r = rnd(0, 100); Item* h = a.hand >= 0 && a.hand < static_cast<int>(a.inv.size()) ? &a.inv[static_cast<std::size_t>(a.hand)] : nullptr;
    if (r < 45) { a.ap = std::max(0.f, a.ap - 3); msg("criticalmissloseap"); }
    else if (r < 65 && h && h->w && h->w->clip > 0 && h->loaded > 0) { h->loaded = 0; msg("criticalmissloseammo"); }
    else if (r < 85 && drop_weapon(a)) msg("criticalmissdropweapon");
    else if (!mode(a).ranged && !mode(a).thrown) { msg("criticalmisshitself"); a.hp = std::max(1, a.hp - static_cast<int>(rnd(1, 4))); }
    else { a.ap = std::max(0.f, a.ap - 2); msg("criticalmissfumble"); }
}
// sangue e faiscas do proprio jogo: esguicho comum, rajada = borrifo, dano grande = jorro; robo e carro soltam faisca
void World::blood(Actor& t, V3 from, DmgKind k, int dmg, bool burst) {
    const std::string s = low(t.sprite_name); const bool metal = t.vehicle || t.turret || has(s, "robot") || phys_of(t).find("robot") != std::string::npos; if (dmg <= 0 || (!metal && (rules.violence <= 0 || k != DmgKind::Normal))) return;
    Sprite* f = sprite(metal ? "sprites/impactfx/robotsparks.spr" : dmg * 4 > t.hp_max ? "sprites/impactfx/bloodgushing.spr" : burst ? "sprites/impactfx/bloodspraying.spr" : "sprites/impactfx/bloodspurting.spr"); if (!f || f->seqs.empty() || fx.size() > 120) return;
    const float up = t.by * (t.fallen || t.stance == Stance::Prone ? 0.2f : t.stance == Stance::Crouch ? 0.4f : 0.62f); fx.push_back({{t.p.x, t.p.y + up, t.p.z}, f, &f->seqs[static_cast<std::size_t>(rnd(0, static_cast<float>(f->seqs.size()) - 0.01f))], -1, 0, dir8(t.p.x - from.x, t.p.z - from.z), 1.f, false, false, 0});
    if (!metal && rules.violence >= 2 && t.hp * 3 < t.hp_max && t.hp > 0) if (Sprite* b = sprite("sprites/impactfx/bloodtrails.spr")) if (b->seqs.size() > 1) fx.push_back({t.p, b, &b->seqs[static_cast<std::size_t>(rnd(0, 2.99f))], -1, 0, 0, 1.f, true, true, 0});      // ferido grave deixa rastro
}
void World::push_away(int i, V3 from, float r, DmgKind k) {              // a explosao empurra quem ficou em pe
    Actor& a = actors[static_cast<std::size_t>(i)]; if (k != DmgKind::Explode || a.dead || a.vehicle || a.turret || a.riding >= 0) return; const float dx = a.p.x - from.x, dz = a.p.z - from.z, L = std::max(0.5f, std::sqrt(dx * dx + dz * dz)); float n = std::clamp((r - L) * 0.35f, 0.f, 5.f); V3 h; float y;
    for (; n > 0.4f; n -= 0.8f) { const V3 q{a.p.x + dx / L * n, a.p.y, a.p.z + dz / L * n}; if (!walkable(q, y) || std::fabs(y - a.p.y) > 2 || ray({a.p.x, a.p.y + 2, a.p.z}, {q.x, q.y + 2, q.z}, h)) continue; a.p = {q.x, y, q.z}; a.path.clear(); if (a.ord == Actor::MOVE) a.ord = Actor::IDLE; break; }
}
// Overwatch (turnos): quem guardou todos os AP atira no primeiro inimigo que se mexer na vista dele
bool World::set_overwatch(int i) { if (fwd("watch", i)) return true; Actor& a = actors[static_cast<std::size_t>(i)]; if (!tb.on || a.dead || a.ap + 0.01f < a.ap_max || !may_act(a)) { log.push_back(lg("overwatchRequiresAP")); return false; } a.overwatch = true; a.tb_done = true; log.push_back(lg("overwatchEnabled")); return true; }
void World::tick_watch() {
    if (!tb.on || tb.at >= tb.order.size()) return; const Actor& n = actors[static_cast<std::size_t>(tb.order[tb.at])]; if ((n.player && !match) || n.dead || n.ord != Actor::MOVE || n.path.empty()) return;
    for (int s : squad) { Actor& a = actors[static_cast<std::size_t>(s)]; if (!a.overwatch || a.dead || a.busy || a.ko > 0 || !enemies(a, n)) continue; const WMode& m = mode(a); if (!m.ranged || a.ap < static_cast<float>(attack_ap(a, m)) || hit_chance(a, n) < 0.25f || !sees(a, n.p, 6)) continue; const Item& h = hand(a); if (h.w && h.w->clip > 0 && h.loaded <= 0) continue;
        a.overwatch = false; a.ap -= static_cast<float>(attack_ap(a, m)); a.target = n.id; a.aim = aim_point(a, n); a.shots = 1; face(a, n.p); const std::string c = weapon(a).cls, st = stance_name(a.stance), an = m.anim.empty() ? "Single" : m.anim; const Seq* q = pick_seq(a, {st + "Attack" + c + an, st + "Attack" + c + "Single", "StandAttack" + c + "Single"}); log.push_back(a.title + ": overwatch!"); if (q) { a.fire_pending = false; anim(a, q->name, false, true); a.busy = true; } else fire(a); return; }
}

}  // namespace ft
