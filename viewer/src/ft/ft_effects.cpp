// v24.3: o corpo e os itens de uso do Fallout Tactics: drogas, bebidas, comida, veneno, radiacao, overdose, vicio, livros, kits, armadilhas,
// minas, detonador, contador Geiger, municao especial, atordoar e derrubar. Codigo NOSSO.
// DO JOGO (.ent): fases, duracao, atributos, chance de vicio, dano e raio das minas. DO BOS.exe (so os numeros): dano e armadura de cada municao,
// niveis de radiacao, ritmo do veneno (50,5 s - 0,7 s por ponto, no minimo 7 s; dano = pontos / 10), overdose acima de 20 x (EN + 5), hora de droga =
// 20 minutos de relogio, custo em AP de cada acao. HIPOTESE (marcada abaixo): quanto a zona de radiacao da por segundo, quanto um livro ensina,
// overdose que passa com o tempo, chance de derrubar.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

#include "ft_world.h"

namespace ft {
namespace {
bool has(const std::string& s, const char* k) { return s.find(k) != std::string::npos; }
void swap_all(std::string& s, const std::string& a, const std::string& b) { for (std::size_t p = 0; (p = s.find(a, p)) != std::string::npos; p += b.size()) s.replace(p, a.size(), b); }
float gap(const V3& a, const V3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
// a ordem dos atributos na ficha binaria (tabela do BOS.exe)
constexpr const char* kAttr[62] = {"strength", "perception", "endurance", "charisma", "intelligence", "agility", "luck", "", "", "", "", "", "", "", "", "", "", "", "maxHitPoints", "maxCarryWeight", "maxActionPoints", "radiationResist", "poisonResist", "armorClass", "criticalChance", "fallover",
    "normalThresh", "energyThresh", "fireThresh", "gasThresh", "explodeThresh", "electricalThresh", "normalResist", "energyResist", "fireResist", "gasResist", "explodeResist", "electricalResist", "camoflage", "healRate", "meleeDamage", "bonusDamage", "skillPerLevel", "levelsPerPerk",
    "smallGuns", "bigGuns", "energyWeapons", "unarmed", "meleeWeapons", "throwing", "firstAid", "doctor", "sneak", "lockpick", "steal", "traps", "science", "repair", "pilot", "barter", "gambling", "outdoorsman"};
// nivel de radiacao -> forca, percepcao, resistencia, carisma, inteligencia, agilidade, (sorte), vida (tabela do BOS.exe)
constexpr int kRad[6][7] = {{0, 0, 0, 0, 0, 0, 0}, {-1, 0, 0, 0, 0, 0, 0}, {-1, 0, 0, 0, 0, -1, -3}, {-2, 0, -1, 0, 0, -2, -5}, {-4, -3, -3, -3, -1, -5, -15}, {-6, -5, -5, -5, -3, -6, -20}};
int rad_level_of(int p) { return p < 100 ? 0 : p < 200 ? 1 : p < 400 ? 2 : p < 600 ? 3 : p < 1000 ? 4 : 5; }
void drop_one(Actor& a, int k) { if (--a.inv[static_cast<std::size_t>(k)].count > 0) return; a.inv.erase(a.inv.begin() + k); for (int* q : {&a.hand, &a.armour}) { if (*q == k) *q = -1; else if (*q > k) --*q; } }
}  // namespace

int special_id(const std::string& n) { return n == "knockover" ? SP_KNOCK : n == "stun" ? SP_STUN : n == "poison" ? SP_POISON : n == "radiation" ? SP_RAD : SP_NONE; }
void variant_mult(const std::string& n, float& d, float& a) {
    struct V { const char* n; float d, a; }; static const V v[] = {{"Ball", 0.9f, 1.2f}, {"Armour Piercing", 0.75f, 0.5f}, {"Jacketed Hollow Point", 1.6f, 1.2f}, {"Full Metal Jacket", 1.f, 0.85f}, {"Explosive", 1.6f, 0.9f}, {"Large Explosive", 2.8f, 0.8f}, {"Composite", 0.9f, 0.7f}, {"Non-Lethal", 0.f, 1.5f}, {"Flame", 1.f, 0.8f}, {"Refined", 1.5f, 0.6f}, {"Depleted Uranuim", 1.f, 0.5f}};
    d = a = 1; for (const V& q : v) if (n == q.n) { d = q.d; a = q.a; }
}
Attribs read_attribs(const Esh& e) {
    Attribs v; if (e.num("Binary")) { if (const Prop* q = e.find("esbin")) for (int i = 0; i < 62 && q->v.size() >= static_cast<std::size_t>(20 + i * 4); ++i) { std::int32_t n; std::memcpy(&n, q->v.data() + 16 + i * 4, 4); if (n && n > -1001 && n < 1001 && *kAttr[i]) v.push_back({i, n}); } return v; }
    for (const char* k : {"Stats", "DerivedStats", "Skills"}) { Esh s; if (e.sub(k, s)) for (const Prop& p : s.props) for (int i = 0; i < 62; ++i) if (*kAttr[i] && p.key == kAttr[i]) if (const int n = s.num(p.key.c_str())) v.push_back({i, n}); }
    return v;
}

std::string World::lg(const std::string& key, const std::string& user, const std::string& thing, int n) const {
    const auto i = text.find("log_" + low(key)); std::string s = i == text.end() ? user + ": " + key : i->second; swap_all(s, "<user>", user); swap_all(s, "<thing>", thing); swap_all(s, "<amount>", std::to_string(n)); swap_all(s, "<location_string>", thing); return s;
}

// ------------------------------------------------------------------------------------------------ o que muda na ficha
// Refaz a soma de tudo que esta agindo (drogas na fase atual, abstinencia, radiacao). special[] guarda o valor JA somado; mod[] o que foi somado.
void World::rebuild(Actor& a) {
    int st[7] = {0}, hp = 0; Attribs m; const auto put = [&](const Attribs& t, int k, int d) { for (const auto& p : t) { const int v = p.second * k / d; if (p.first < 7) st[p.first] += v; else if (p.first == 18) hp += v; else m.push_back({p.first, v}); } };
    const bool psy = a.build.rank(PK_PSYCHOTIC) > 0;
    for (const Actor::Dose& d : a.doses) if (d.c && d.c->st[d.stage].on && d.c->st[d.stage].temp) put(d.c->st[d.stage].at, psy && low(d.c->key) == "psychochem" ? 2 : 1, 1);
    for (const Actor::Habit& h : a.habits) if (h.c && h.on) put(h.c->st[3].at, 1, psy && low(h.c->key) == "psychochem" ? 2 : 1);
    const int* r = kRad[std::clamp(a.rad_level, 0, 5)]; for (int i = 0; i < 6; ++i) st[i] += r[i]; hp += r[6];
    if (a.build.rank(PK_DRUNKEN)) for (const Actor::Dose& d : a.doses) if (d.c && d.c->booze) { m.push_back({47, 20}); break; }
    for (int i = 0; i < 7; ++i) { const int b = a.special[i] - a.mod[i], n = b > 10 ? b : std::clamp(b + st[i], 1, 10); a.mod[i] = n - b; a.special[i] = n; }
    const int full = a.hp_max - a.mod_hp; a.mod_hp = std::max(1, full + hp) - full; a.hp_max = full + a.mod_hp; a.hp = std::min(a.hp, a.hp_max); a.mods = std::move(m); const float share = a.ap_max > 0 ? a.ap / a.ap_max : 1; a.refresh(); a.ap = std::min(a.ap_max, share * a.ap_max);
}
void World::body_end(Actor& a, const std::string& key) { if (a.dead) return; if (a.player || squad_dist(a.p) < 90) log.push_back(lg(key, a.title)); a.killer = -1; die(a, 1, DmgKind::Normal, false); }
void World::add_poison(Actor& a, float n) {
    if (a.dead || a.vehicle || a.turret || has(phys_of(a), "robot")) return; if (n > 0) n -= n * static_cast<float>(std::clamp(a.dv.poison, 0, 100)) / 100.f;
    const int was = a.poison; a.poison = std::max(0, static_cast<int>(static_cast<float>(a.poison) + n)); const bool tell = a.player || squad_dist(a.p) < 60;
    a.poison_t = a.poison > 0 ? std::max(7.f, 50.5f - 0.7f * static_cast<float>(a.poison)) : 0;
    if (n > 0 && a.poison > was && tell) log.push_back(lg("poison", a.title)); else if (was > 0 && a.poison <= 0 && tell) log.push_back(lg("poisonCured", a.title)); else if (n < 0 && was > 0 && tell) log.push_back(lg("feelBetter1", a.title));
}
void World::add_rad(Actor& a, float n) {
    if (a.dead || a.vehicle || a.turret || has(phys_of(a), "robot")) return; if (n > 0) n -= n * static_cast<float>(std::clamp(a.dv.rad, 0, 100)) / 100.f;
    a.rad = std::clamp(static_cast<int>(std::lround(static_cast<float>(a.rad) + n)), 0, 2000); if (n < 0 && a.player) log.push_back(lg("feelBetter1", a.title));
    const int l = rad_level_of(a.rad); if (l == a.rad_level) return; const bool worse = l > a.rad_level; a.rad_level = l; if (worse && l > 0 && (a.player || squad_dist(a.p) < 60)) log.push_back(lg("radDamage" + std::to_string(l), a.title));
    rebuild(a); if (l == 5 && a.base_stat(EN_) + kRad[5][2] < 1) body_end(a, "radiationDeath");      // HIPOTESE: morre quem ficaria com a resistencia abaixo de 1 (regra da serie)
}
void World::add_overdose(Actor& a, int n) { if (n <= 0) return; a.overdose += n; if (a.overdose > 20 * (a.special[EN_] + 5)) { log.push_back(lg("overdose", a.title)); body_end(a, "overdoseDeath"); } }

bool World::take_chem(Actor& a, const std::shared_ptr<const Chem>& c) {
    if (!c || a.dead) return false;
    const int n = c->vmax > 0 ? static_cast<int>(rnd(static_cast<float>(c->vmin), static_cast<float>(c->vmax) + 0.99f)) : 0;
    const auto cure = [&](int h) { if (h > 0) { const int was = a.hp; a.hp = std::min(a.hp_max, a.hp + h); if (a.hp > was || !c->food) texts.push_back({{a.p.x, a.p.y + a.by, a.p.z}, "+" + std::to_string(a.hp - was), 0x60FF60, 0}); if (a.player) log.push_back(lg("heal", a.title, a.title, a.hp - was)); } };
    if (n) { if (c->to_poison) add_poison(a, static_cast<float>(n)); else if (c->to_rad) add_rad(a, static_cast<float>(n)); else cure(n); }
    for (const Chem::Stage* s = &c->st[0]; s->on; s = nullptr) {
        if (s->hp) { if (s->hp > 0) cure(s->hp); else a.hp += s->hp; } if (s->rad) add_rad(a, static_cast<float>(s->rad)); if (s->poison) add_poison(a, static_cast<float>(s->poison));
        if (!s->temp) for (const auto& p : s->at) { if (p.first < 7) { if (a.base_stat(p.first) < 10) a.special[p.first] += p.second; } else if (p.first == 18) { a.hp_max += p.second; a.hp += p.second; } }
        break;
    }
    const float k = (a.build.has(TR_CHEMRESIST) ? 0.5f : 1.f); auto sec = [&](float s) { return multiplayer && s > 0 ? std::clamp(s, 90.f, 240.f) : s * k; };
    if (c->st[0].on || c->st[1].on || c->st[2].on) { Actor::Dose d; d.c = c; d.left = c->st[0].on ? sec(c->st[0].secs) : 0; if (a.doses.size() < 24) a.doses.push_back(d); }
    if (c->addict > 0) {                                            // tracos: dobro ou metade da chance; Flower Child: metade
        float p = static_cast<float>(c->addict); if (a.build.has(TR_CHEMRELIANT)) p *= 2; if (a.build.has(TR_CHEMRESIST)) p *= 0.5f; if (a.build.rank(PK_FLOWER)) p *= 0.5f;
        Actor::Habit* h = nullptr; for (Actor::Habit& q : a.habits) if (q.c && q.c->key == c->key) h = &q;
        if (h) { h->on = false; h->left = 0; } else if (rnd(0, 100) < p) { a.habits.push_back({c, 0, false}); log.push_back(lg("addicted", a.title, title_of(c->key))); }
    }
    add_overdose(a, c->overdose); if (!a.dead) rebuild(a); return true;
}

void World::pass_time(Actor& a, float s) {
    if (s <= 0 || a.dead) return; bool dirty = false;
    for (std::size_t i = 0; i < a.doses.size();) {
        Actor::Dose& d = a.doses[i]; float left = s; bool gone = false;
        while (!gone) { if (d.left > left) { d.left -= left; break; } left -= d.left; dirty = true;
            do { ++d.stage; } while (d.stage < 3 && !d.c->st[d.stage].on);
            if (d.stage >= 3) { gone = true; break; }
            const Chem::Stage& q = d.c->st[d.stage]; d.left = (multiplayer && q.secs > 0 ? std::clamp(q.secs, 90.f, 240.f) : q.secs) * (a.build.has(TR_CHEMRESIST) ? 0.5f : 1.f);
            if (q.hp) { a.hp = std::min(a.hp_max, a.hp + q.hp); if (q.hp < 0 && a.player) log.push_back(lg("tookDamage", a.title, a.title, -q.hp)); } const int rd = q.rad, po = q.poison; if (rd) add_rad(a, static_cast<float>(rd)); if (po) add_poison(a, static_cast<float>(po)); if (a.dead) return;
            if (a.hp <= 0) { a.hp = 1; body_end(a, "genericHealDeath"); return; } if (i >= a.doses.size()) return; }
        if (gone) a.doses.erase(a.doses.begin() + static_cast<std::ptrdiff_t>(i)); else ++i;
    }
    for (std::size_t i = 0; i < a.habits.size();) {                 // a abstinencia comeca quando a droga acaba
        Actor::Habit& h = a.habits[i]; bool using_it = false; for (const Actor::Dose& d : a.doses) using_it |= d.c && d.c->key == h.c->key; if (using_it) { if (h.on) { h.on = false; dirty = true; } ++i; continue; }
        if (!h.on) { h.on = true; h.left = h.c->st[3].secs * (a.build.rank(PK_FLOWER) || a.build.has(TR_CHEMRELIANT) ? 0.5f : 1.f); dirty = true; if (a.player) { const auto t = text.find("desc_" + low(h.c->key).substr(0, low(h.c->key).find("chem")) + "addiction"); log.push_back(a.title + ": " + (t == text.end() ? std::string("withdrawal") : t->second)); } }
        h.left -= s; if (h.left <= 0) { a.habits.erase(a.habits.begin() + static_cast<std::ptrdiff_t>(i)); dirty = true; } else ++i;
    }
    if (dirty) rebuild(a);
}
void World::tick_body(Actor& a, float dt) {
    if (a.dead || a.vehicle) return; if (a.stun > 0) a.stun -= dt; if (a.ko > 0) a.ko -= dt;
    if (a.poison > 0 && (a.poison_t -= dt) <= 0) { const int d = std::max(1, a.poison / 10); a.hp -= d; a.hurt_t = time; if (a.player || squad_dist(a.p) < 60) log.push_back(lg("poisonDamage", a.title, "", d)); texts.push_back({{a.p.x, a.p.y + a.by, a.p.z}, std::to_string(d), 0x80E040, 0}); if (god && a.player) a.hp = std::max(1, a.hp); if (a.hp <= 0) { body_end(a, "poisonDeath"); return; } a.poison = std::max(0, a.poison - d); a.poison_t = std::max(7.f, 50.5f - 0.7f * static_cast<float>(a.poison)); if (!a.poison && a.player) log.push_back(lg("poisonCured", a.title)); }
    a.body_t += dt; if (a.body_t < 1) return; const float s = a.body_t; a.body_t = 0;
    if (a.overdose > 0 && rnd(0, 12) < s) { --a.overdose; if (a.overdose > 10 * (a.special[EN_] + 5) && rnd(0, 1) < 0.5f && a.hp > 1) { --a.hp; if (a.player) log.push_back(lg("overdoseDamage", a.title)); } }      // HIPOTESE: passa 1 ponto a cada 12 s; acima da metade do limite machuca
    if (!a.doses.empty() || !a.habits.empty()) pass_time(a, s);
}
std::vector<std::string> World::conditions(const Actor& a) const {
    std::vector<std::string> v; const auto t = [&](const char* k, const char* d) { const auto i = text.find(std::string("name_") + k); v.push_back(i == text.end() ? d : i->second); };
    if (a.poison > 0) t("poisoned", "Poisoned"); if (a.rad_level > 0) t("radiated", "Radiated"); if (a.crip & 16) t("blind", "Blind"); if (a.crip & 1) t("cripRArm", "Crippled right arm"); if (a.crip & 2) t("cripLArm", "Crippled left arm"); if (a.crip & 4) t("cripLLeg", "Crippled left leg"); if (a.crip & 8) t("cripRLeg", "Crippled right leg");
    if (a.ko > 0) t("unconcious", "Unconscious"); if (a.stun > 0) t("stunned", "Stunned"); bool ad = false, wd = false; for (const Actor::Habit& h : a.habits) (h.on ? wd : ad) = true; if (ad) t("addicted", "Addicted"); if (wd) t("withdrawl", "Withdrawal"); if (a.overdose > 10 * (a.special[EN_] + 5)) t("overdosed", "Overdosed");
    for (const Actor::Dose& d : a.doses) if (d.c && !d.c->food) v.push_back(title_of(d.c->key)); return v;
}
std::string World::status(const Actor& a) {                    // uma linha para o jogo salvo (sem '|')
    std::ostringstream o; o << a.rad << ' ' << a.poison << ' ' << a.overdose << ' ' << a.doses.size() << ' ' << a.habits.size(); for (const auto& d : a.doses) o << ' ' << d.stage << ' ' << d.left << ' ' << d.c->ent << '*'; for (const auto& h : a.habits) o << ' ' << h.on << ' ' << h.left << ' ' << h.c->ent << '*'; return o.str();
}
void World::set_status(Actor& a, const std::string& s) {
    for (int i = 0; i < 7; ++i) { a.special[i] -= a.mod[i]; a.mod[i] = 0; } a.hp_max -= a.mod_hp; a.mod_hp = 0; a.doses.clear(); a.habits.clear();
    std::istringstream f(s); int nd = 0, nh = 0; if (!(f >> a.rad >> a.poison >> a.overdose >> nd >> nh)) { a.rad = a.poison = a.overdose = a.rad_level = 0; rebuild(a); return; } a.rad = std::clamp(a.rad, 0, 2000); a.poison = std::clamp(a.poison, 0, 2000); a.overdose = std::clamp(a.overdose, 0, 2000); a.rad_level = rad_level_of(a.rad); a.poison_t = 20;
    const auto chem = [&]() { std::string e; f >> std::ws; std::getline(f, e, '*'); Item it; return item_model(e, it) ? it.chem : nullptr; };
    for (int i = 0; i < nd && i < 24; ++i) { Actor::Dose d; if (!(f >> d.stage >> d.left)) break; d.c = chem(); d.stage = std::clamp(d.stage, 0, 2); if (d.c && std::isfinite(d.left)) a.doses.push_back(d); }
    for (int i = 0; i < nh && i < 24; ++i) { Actor::Habit h; int on = 0; if (!(f >> on >> h.left)) break; h.on = on != 0; h.c = chem(); if (h.c && std::isfinite(h.left)) a.habits.push_back(h); }
    rebuild(a);
}

// ------------------------------------------------------------------------------------------------ escuro, arremesso, andar em silencio
// 0 = claro, 1 = escuro: de dia so no claro; de noite conforme as luzes do mapa por perto
float World::darkness(V3 p) const {
    if (!night) return 0; float k = 0;
    for (const Object& b : objs) if (b.kind == Object::LIGHT && !b.gone && b.on && b.radius > 0) { const float dx = p.x - b.p.x, dy = p.y - b.p.y, dz = p.z - b.p.z, d2 = dx * dx + dy * dy + dz * dz, r = b.radius * 1.3f; if (d2 < r * r) { const float q = 1.f - std::sqrt(d2) / r; k += q * std::max({b.rgb[0], b.rgb[1], b.rgb[2]}); } }
    return std::clamp(1.f - k * 1.4f, 0.f, 1.f);
}
bool World::goggles(const Actor& a) const { for (const Item& i : a.inv) if (has(low(i.key), "nightvisiongoggles")) return true; return false; }
// arremesso: 3 m por ponto de forca, no maximo o alcance da arma; Heave Ho! soma 2 de forca (texto do jogo; os 3 m sao a regra da serie)
float World::throw_range(const Actor& a, const WMode& m) const { return std::min(m.range, 12.f * static_cast<float>(std::max(1, a.special[ST_] + 2 * a.build.rank(PK_HEAVEHO)))); }
void World::loud(Actor& a) { if (!a.sneak || a.build.rank(PK_SILENTRUN)) return; a.sneak = false; if (a.player) log.push_back(a.title + " stopped sneaking."); }      // texto do Silent Running: sem ele, correr acaba com o Sneak

// ------------------------------------------------------------------------------------------------ usar um item da mochila
bool World::use_item(int i, int k, int target) { if (fwd("item", i, k, target)) return true;
    if (i < 0) return false; Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || k < 0 || k >= static_cast<int>(a.inv.size())) return false; const Item it = a.inv[static_cast<std::size_t>(k)]; const int ti = target < 0 ? i : target;
    if (it.kind == Item::WEAPON || it.kind == Item::ARMOUR || it.kind == Item::AMMO) return equip(i, k);
    if (tb.on && !may_act(a)) return false;
    const auto pay = [&](int c) { c = ap_cost(a, c); if (a.build.rank(PK_QUICKPOCKETS)) { if (c == 1) { if (rnd(0, 1) < 0.5f) c = 0; } else c /= 2; } if (a.ap < static_cast<float>(c)) { log.push_back(lg("badAP")); return false; } a.ap -= static_cast<float>(c); return true; };
    const auto noise_of = [&](const char* n) { sound(sound_n_.count(low(n)) ? n : "rustle_leathrustle", a.p, 0.7f); };
    if (it.chem) {
        Actor& t = actors[static_cast<std::size_t>(ti)]; if (t.dead || t.vehicle || t.turret || has(phys_of(t), "robot")) { log.push_back(lg("doesNothing")); return false; }
        if (ti != i && gap(a.p, t.p) > 9) { log.push_back(lg("badReachRange")); return false; } if (!pay(1)) return false;
        { const std::string kn = low(it.key); noise_of(it.chem->food || it.chem->booze ? "usefood" : has(kn, "stim") || has(kn, "trauma") ? "usestimpack" : has(kn, "psycho") || has(kn, "radaway") || has(kn, "poisonchem") || has(kn, "mutie") ? "usedrugneedle" : "usedrugboxed"); } drop_one(a, k); take_chem(t, it.chem);
        if (t.build.rank(PK_FRUIT) && has(low(it.key), "fruit") && !t.dead) { t.hp = std::min(t.hp_max, t.hp + 12); add_rad(t, -30); add_poison(t, -20); t.ap = t.ap_max; texts.push_back({{t.p.x, t.p.y + t.by + 1, t.p.z}, "+12", 0x60FF60, 0}); }      // Way of the Fruit. HIPOTESE: o texto so fala em "beneficios estranhos e maravilhosos"
        if (!a.busy && !a.dead) for (const char* n : {"StandMagichigh", "CrouchMagic", "StandMagiclow"}) if (a.spr->seq(n) && (n[0] == 'C') == (a.stance == Stance::Crouch)) { anim(a, n, false, true); a.busy = true; break; }
        return true;
    }
    if (it.kind == Item::HEAL) { if (it.skill == SK_DOCTOR || it.skill == SK_FIRSTAID) { if (ti == i) return heal_other(i, i); order_heal(i, ti); return true; } return heal(i); }
    if (it.kind == Item::BOOK) {
        const int s = it.skill >= 0 ? it.skill : SK_SMALL; a.refresh(); const int now = a.sk.v[s]; if (now >= 100) { log.push_back(lg("noBenefit", a.title)); return false; } if (!pay(1)) return false;
        int n = std::max(1, (100 - now) / 10); if (a.build.rank(PK_COMPREHEND)) n = n * 3 / 2; a.sk.extra[s] += n; a.refresh(); noise_of("usebook"); log.push_back(lg("learntSomething", a.title) + " " + skill_title(s) + " +" + std::to_string(n)); drop_one(a, k); return true;      // HIPOTESE: (100 - pericia) / 10, a regra da serie
    }
    if (it.kind == Item::TRAP) return lay_trap(i, k);
    if (it.kind == Item::TRIGGER) { detonate(i); return true; }
    if (it.kind == Item::GEIGER) { log.push_back(lg("geigerOn", a.title, "", a.rad)); sounds.push_back({"sound/game/usegieger.wav", a.p, 1.f, false}); return true; }
    if (it.kind == Item::TOOL) { if (target >= 0) { order_skill(i, it.skill, target, -1); return true; } log.push_back(lg("invalidTarget")); return false; }
    log.push_back(lg("doesNothing")); return false;
}

// ------------------------------------------------------------------------------------------------ armadilhas da mochila
bool World::lay_trap(int i, int k) {
    Actor& a = actors[static_cast<std::size_t>(i)]; const Item it = a.inv[static_cast<std::size_t>(k)]; float y; V3 p = a.p; if (!ground(p.x, p.z, p.y, y)) { log.push_back(lg("trapCannotLay", a.title, it.title)); return false; } p.y = y;
    const int cost = ap_cost(a, 4); if (a.ap < static_cast<float>(cost)) { log.push_back(lg("badAP")); return false; } a.ap -= static_cast<float>(cost);
    const float c = std::clamp(static_cast<float>(a.sk.v[SK_TRAPS]) + 20.f, 5.f, 95.f), r = rnd(0, 100); if (!a.busy) for (const char* n : {"StandPickup", "CrouchPickup"}) if (a.spr->seq(n)) { anim(a, n, false, true); a.busy = true; break; }
    const bool blew = r > 97 && r > c && !a.build.rank(PK_CRAZYBOMBER); if (r > c && !blew) { log.push_back(lg("trapFail", a.title, it.title)); return false; }
    Object o; o.kind = Object::TRAP; o.key = it.key; o.title = it.title; o.sprite_name = it.sprite; o.spr = sprite(it.sprite); o.p = p; o.bx = o.bz = 2; o.by = 1; o.on = true; o.owner = i; o.group = a.group; o.unlock = 25; o.trap = it.trap; o.sensor = it.trap == 0 || it.trap == 3; o.fuse = it.trap == 1 ? 10.f : -1.f; o.blast_r = it.radius * 4; o.blast_min = it.dmin; o.blast_max = it.dmax; o.dkind = it.dkind; o.special = it.special; o.look = it.variant; o.alarm = low(it.key) == "alarmtrap";
    if (o.spr) { o.seq = o.spr->seq("On") ? o.spr->seq("On") : o.spr->seq("default"); if (!o.seq && !o.spr->seqs.empty()) o.seq = &o.spr->seqs[0]; if (o.seq) for (int q : o.seq->frames) if (q >= 0) { o.frame = q; break; } }
    { Item one = it; one.count = 1; o.items.push_back(one); } drop_one(a, k); objs.push_back(std::move(o)); sound("metal_drop", a.p, 0.5f);
    if (blew) { log.push_back(lg("trapCriticalFail", a.title, it.title)); blow(objs.size() - 1); return false; }
    log.push_back(a.title + ": " + it.title + (it.trap == 1 ? " (10 s)" : it.trap == 2 ? " (detonator)" : "") + "."); return true;
}
void World::blow(std::size_t k) {
    if (k >= objs.size() || objs[k].gone) return; Object& q = objs[k]; q.gone = true; q.on = false; const V3 p = q.p; const float r = std::max(6.f, q.blast_r); const int d0 = q.blast_min, d1 = q.blast_max, own = q.owner, sp = q.special, g = q.group; const DmgKind kd = q.dkind; const bool al = q.alarm; float dm = 1, am = 1; variant_mult(q.look, dm, am);
    if (al) { sounds.push_back({"sound/game/alarm.wav", p, 1.f, false}); noise(p, 200, own); return; } (void)g; explode(p, r, d0, d1, own, kd, sp, dm, am);
}
void World::detonate(int i) { int n = 0; for (std::size_t k = 0; k < objs.size(); ++k) if (objs[k].kind == Object::TRAP && !objs[k].gone && objs[k].trap == 2 && objs[k].owner >= 0 && actors[static_cast<std::size_t>(objs[k].owner)].player) { ++n; blow(k); } if (!n && i >= 0) log.push_back(lg("doesNothing")); }

// zonas de radiacao, armadilhas mortais do cenario (prensa, eletricidade) e as minas de quem luta
void World::tick_hazards(float dt) {
    for (std::size_t k = 0; k < objs.size(); ++k) {
        if (objs[k].gone) continue; const Object::Kind kd = objs[k].kind;
        if (kd == Object::TRAP && objs[k].owner >= 0 && objs[k].on) {
            if (objs[k].fuse > 0 && !tb.on && (objs[k].fuse -= dt) <= 0) { blow(k); continue; }
            if (!objs[k].sensor) continue; const Actor& o = actors[static_cast<std::size_t>(objs[k].owner)];
            for (const Actor& a : actors) if (!a.dead && !a.off && enemies(a, o) && std::fabs(a.p.y - objs[k].p.y) < 5 && std::hypot(a.p.x - objs[k].p.x, a.p.z - objs[k].p.z) < 1.2f + a.bx * 0.5f) { blow(k); break; }
        } else if (kd == Object::RADZONE) {
            objs[k].open_t += dt; if (objs[k].open_t < 1) continue; const float s = objs[k].open_t; objs[k].open_t = 0; const V3 p = objs[k].p; const float r = objs[k].radius; bool click = false;
            for (std::size_t i = 0; i < actors.size(); ++i) { Actor& a = actors[i]; if (a.dead || a.off || a.npc || std::fabs(a.p.y - p.y) > 12) continue; const float d = std::hypot(a.p.x - p.x, a.p.z - p.z); if (d > r * 1.6f) continue; for (const Item& g : a.inv) click |= g.kind == Item::GEIGER; if (d > r) continue; if (a.build.rank(PK_RADCHILD) && a.hp < a.hp_max) ++a.hp; add_rad(a, s * 4.f * (1.2f - d / r)); }      // HIPOTESE: ate ~5 pontos por segundo no meio
            if (click && rnd(0, 4) < 1) sounds.push_back({"sound/game/usegieger.wav", p, 0.5f, false});
        } else if (kd == Object::DEATHTRAP && objs[k].on) {
            objs[k].open_t += dt; if (objs[k].open_t < objs[k].delay) continue; objs[k].open_t = 0; const Object o = objs[k];
            for (std::size_t i = 0; i < actors.size(); ++i) { const Actor& a = actors[i]; if (a.dead || a.off || std::fabs(a.p.x - o.p.x) > o.bx / 2 + 1 || std::fabs(a.p.z - o.p.z) > o.bz / 2 + 1 || a.p.y > o.p.y + o.by || a.p.y + 6 < o.p.y) continue; hurt(static_cast<int>(i), -1, o.blast_max, o.dkind, o.p, false); }
        }
    }
}

// ------------------------------------------------------------------------------------------------ municao, forca, golpes especiais
float World::ammo_dmg(const Actor& a) const { const Item& h = hand(a); float d = 1, m = 1; if (h.w) variant_mult(h.variant.empty() ? h.w->variant : h.variant, d, m); return d; }
float World::ammo_arm(const Actor& a) const { const Item& h = hand(a); float d = 1, m = 1; if (h.w) variant_mult(h.variant.empty() ? h.w->variant : h.variant, d, m); return m; }
int World::hit_special(const Actor& a) const { const Item& h = hand(a); if (a.build.rank(PK_TALON) && a.hand < 0) return SP_POISON; return h.special ? h.special : h.w ? h.w->special : 0; }
DmgKind World::hit_kind(const Actor& a) const { const Item& h = hand(a); return h.akind >= 0 ? static_cast<DmgKind>(h.akind) : h.w ? h.w->kind : DmgKind::Normal; }
int World::need_strength(const Actor& a) const { const Item& h = hand(a); if (!h.w || h.w->need_st <= 0) return 0; const int st = a.special[ST_] + 3 * a.build.rank(PK_WEAPONHAND) + (a.build.rank(PK_BRACING) && a.stance == Stance::Stand && mode(a).skill == SK_BIG ? 2 : 0); return std::max(0, h.w->need_st - st); }
void World::knock(Actor& t, float secs) {
    if (t.dead || t.turret || t.vehicle || !t.spr) return; const std::string st = stance_name(t.stance), n = t.spr->seq(st + "Fallback") ? st + "Fallback" : "StandFallback"; if (t.build.rank(PK_QUICKREC)) secs *= 0.5f;
    if (!t.fallen && t.spr->seq(n)) { anim(t, n, false, true); t.busy = true; t.fallen = true; t.fire_pending = false; t.shots = 0; } t.ko = std::max(t.ko, secs); if (secs > 3) t.ap = 0;
}
void World::special_hit(Actor& t, int sp, int dmg, int by) {
    (void)by; if (t.dead || t.vehicle || t.turret) return; const bool solid = has(phys_of(t), "robot");
    if (sp == SP_KNOCK && !solid) { float c = 55.f - 5.f * static_cast<float>(t.special[ST_]) + static_cast<float>(dmg) * 0.6f; if (t.build.rank(PK_STONEWALL)) c *= 0.4f; if (rnd(0, 100) < c) knock(t, 0.8f); }      // HIPOTESE: a chance
    else if (sp == SP_STUN) { if (rnd(0, 100) < 60.f - 4.f * static_cast<float>(t.special[EN_])) { t.stun = 3; t.ap = std::max(0.f, t.ap - 4); if (t.player || squad_dist(t.p) < 60) log.push_back(lg("stunned", t.title)); } }
    else if (sp == SP_POISON) add_poison(t, static_cast<float>(std::max(5, dmg)));
    else if (sp == SP_RAD) add_rad(t, static_cast<float>(std::max(5, dmg)));
}

std::vector<std::string> item_notes(const Item& it) {
    std::vector<std::string> v; char t[128]; static const char* n[62] = {"ST", "PE", "EN", "CH", "IN", "AG", "LK", "", "", "", "", "", "", "", "", "", "", "", "HP max", "Carry", "AP", "Rad res", "Poison res", "AC", "Crit", "", "DT normal", "DT energy", "DT fire", "DT gas", "DT explode", "DT electric", "Normal res", "Energy res", "Fire res", "Gas res", "Explode res", "Elec res", "", "Heal rate", "Melee dmg", "Bonus dmg", "", "", "Small Guns", "Big Guns", "Energy", "Unarmed", "Melee", "Throwing", "First Aid", "Doctor", "Sneak", "Lockpick", "Steal", "Traps", "Science", "Repair", "Pilot", "Barter", "Gambling", "Outdoorsman"};
    if (it.kind == Item::AMMO) { v.push_back(it.ammo_type); float d, a; variant_mult(it.variant, d, a); if (!it.variant.empty()) { std::snprintf(t, sizeof t, "Dmg x%.2g  Armor x%.2g", static_cast<double>(d), static_cast<double>(a)); v.push_back(t); } if (it.special == SP_KNOCK) v.push_back("Knocks down"); if (it.special == SP_STUN) v.push_back("Stuns"); if (it.special == SP_POISON) v.push_back("Poison"); return v; }
    if (it.heal_max > 0) { std::snprintf(t, sizeof t, it.heal_min == it.heal_max ? "Heals %d" : "Heals %d-%d", it.heal_min, it.heal_max); v.push_back(t); }
    if (it.chem) {
        const Chem& c = *it.chem; if (c.to_poison && c.vmax) v.push_back("Poison " + std::to_string(c.vmax)); const Chem::Stage& s = c.st[0]; if (s.poison) v.push_back("Poison " + std::string(s.poison > 0 ? "+" : "") + std::to_string(s.poison)); if (s.rad) v.push_back("Rads " + std::string(s.rad > 0 ? "+" : "") + std::to_string(s.rad));
        std::string l; int k = 0; if (s.on) for (const auto& p : s.at) { if (k && k % 3 == 0) { v.push_back(l); l.clear(); } l += (l.empty() ? "" : " ") + std::string(n[p.first]) + (p.second > 0 ? " +" : " ") + std::to_string(p.second); ++k; } if (!l.empty()) v.push_back(l);
        if (c.addict) v.push_back("Addictive: " + std::to_string(c.addict) + "%");
    }
    if (it.kind == Item::BOOK && it.skill >= 0) v.push_back(std::string("Teaches ") + skill_title(it.skill)); if (it.skill >= 0 && it.kind == Item::MISC) v.push_back(std::string(skill_title(it.skill)) + " +" + std::to_string(it.plus)); if (it.kind == Item::TOOL || (it.kind == Item::HEAL && it.skill >= 0)) { v.clear(); v.push_back(std::string(skill_title(it.skill)) + ": " + std::to_string(it.count) + " uses"); }
    if (it.kind == Item::TRAP) { std::snprintf(t, sizeof t, "Dmg: %d-%d", it.dmin, it.dmax); if (it.dmax > 0) v.push_back(t); v.push_back(it.trap == 1 ? "Timer: 10 s" : it.trap == 2 ? "Needs a detonator" : "Pressure"); }
    return v;
}
}  // namespace ft
