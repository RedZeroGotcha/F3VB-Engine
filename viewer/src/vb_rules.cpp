#include "vb_rules.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace f3v::vb {
namespace { std::string low(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; } bool has(const std::string& s, const char* q) { return s.find(q) != std::string::npos; } }
bool is_night(int h) { return h >= 18 || h < 6; }
int skill_check(const Character& c, int skill, int hour, const Options& o) { static const int d[4] = {20, 0, -10, -20}; return std::max(0, c.skill_total(skill) + (c.has(Character::T_NIGHT_PERSON) ? (is_night(hour) ? 10 : -10) : 0) + d[std::clamp(o.game_difficulty, 0, 3)]); }
int sequence(const Character& c) { return std::atoi(c.derived(3).c_str()); }
int critical_chance(const Character& c) { return std::atoi(c.derived(4).c_str()); }
int evasion(const Character& c) { return std::atoi(c.derived(5).c_str()); }
int healing_rate(const Character& c) { return std::max(1, std::atoi(c.derived(6).c_str())); }
float throw_range(const Character& c) { return static_cast<float>(std::atoi(c.derived(11).c_str())); }
int carry_weight(const Character& c) { return std::atoi(c.derived(2).c_str()); }
float attack_ap(const Character& c, float b, const Attack& a) { if ((a.melee || a.unarmed) && !a.thrown && c.has(Character::T_BRUISER)) b += 1; if ((a.firearm || a.thrown) && c.has(Character::T_FAST_SHOT)) b -= 1; return std::max(1.f, b); }
bool may_target(const Character& c, const Attack& a) { return !(c.has(Character::T_FAST_SHOT) && (a.firearm || a.thrown)); }
int hit_chance(const Character& c, int hour, const Attack& a, int ev) {
    const int skill = a.unarmed ? 3 : (a.melee || a.thrown) ? 2 : 1;      // texto 129: Melee cobre facas de arremesso e granadas
    int v = skill_check(c, skill, hour) / 2 + 20 + c.hit_bonus();          // HIPOTESE da conta: 130 de Firearms = 85%
    if (c.has(Character::T_ONE_HANDER) && !a.unarmed) v += a.two_handed || a.hand2 ? -10 : 10;
    return std::clamp(v + a.mode_acc - ev, 5, 95);
}
Critical critical(int chance, bool million, const Roll& r) {
    Critical k; if (chance <= 0 || r(1, 100) > chance) return k; if (million && r(1, 100) > std::min(100, chance * 5)) return k;
    k.on = true; k.severity = r(1, 100) + (million ? 30 : 0); if (k.severity <= 25) k.damage = 150; else if (k.severity <= 50) k.damage = 200; else if (k.severity <= 70) { k.damage = 200; k.knock = true; } else if (k.severity <= 85) { k.damage = 200; k.pierce = true; } else if (k.severity <= 100) { k.damage = 250; k.knock = k.stun = true; } else { k.damage = 300; k.knock = k.stun = k.pierce = true; } return k;
}
Fumble fumble(int luck, bool million, const Roll& r) {
    Fumble f; const int base = std::max(1, 6 - luck / 2); if (r(1, 100) > base) return f; if (million && r(1, 100) > std::min(100, base * 5)) return f;
    f.on = true; f.severity = r(1, 100) + (million ? 30 : 0); f.lose_ap = true; f.drop = f.severity > 60 && f.severity <= 90; f.hurt_self = f.severity > 90; return f;
}
int incoming(int dmg, int d, bool to_player) { static const int k[4] = {75, 100, 125, 150}; return to_player && dmg > 0 ? std::max(1, dmg * k[std::clamp(d, 0, 3)] / 100) : dmg; }
int rest_heal(const Character& c, int m) { return healing_rate(c) * std::max(0, m) / 60; }
int minutes_to_heal(const Character& c, int hp, int mx) { return hp >= mx ? 0 : (std::max(0, mx - hp) * 60 + healing_rate(c) - 1) / healing_rate(c); }
float chem_time(const Character& c) { return c.has(Character::T_CLEAN_LIVING) ? 0.5f : 1.f; }
float chem_addiction(const Character& c) { return (c.has(Character::T_CHEM_RELIANT) ? 2.f : 1.f) * (c.has(Character::T_CLEAN_LIVING) ? 0.5f : 1.f); }
bool is_thrown(const std::string& f0) { const std::string f = low(f0); return has(f, "grenade") || has(f, "dynamite") || has(f, "throwingknife") || has(f, "rock") || has(f, "flare"); }
bool two_handed(const std::string& c) { return c == "2HH" || c == "2HS" || c == "2H"; }
Blast blast_of(const std::string& f0) {
    const std::string f = low(f0); Blast b; if (has(f, "grenade_frag")) { b.radius = 12; b.type = 4; b.fx = "frag"; } else if (has(f, "dynamite")) { b.radius = 16; b.type = 4; b.fx = "dynamite"; } else if (has(f, "grenade_plasma")) { b.radius = 11; b.type = 5; b.fx = "plasma"; } else if (has(f, "grenade_emp")) { b.radius = 14; b.type = 3; b.fx = "emp"; } else if (has(f, "grenade_bio")) { b.radius = 13; b.type = 1; b.fx = "bio"; } return b;
}
bool fill_modes(const std::string& f0, Prototype& p) {
    if (!p.modes.empty()) return false; const std::string f = low(f0); struct D { const char* k; int lo, hi, range; float ap; int kind, cap, type; };      // kind: 2 tiro/arremesso, 6 SLASH, 8 THRUST, 9 golpe
    static const D d[] = {{"grenade_frag", 20, 35, 15, 12, 2, 330, 4}, {"grenade_plasma", 30, 45, 15, 12, 2, 330, 5}, {"grenade_emp", 15, 40, 15, 12, 2, 330, 3}, {"grenade_bio", 12, 24, 15, 12, 2, 330, 1}, {"dynamite", 30, 50, 15, 14, 2, 330, 4}, {"throwingknife", 4, 9, 15, 10, 2, 330, 4}, {"rock", 1, 5, 15, 8, 2, 330, 4}, {"flare", 1, 3, 15, 8, 2, 330, 5},
        {"baseballbat", 5, 12, 5, 12, 6, 325, 4}, {"machete", 7, 13, 5, 12, 6, 325, 4}, {"hatchet", 5, 11, 5, 11, 6, 325, 4}, {"crowbar", 5, 10, 5, 12, 6, 325, 4}, {"leadpipe", 4, 9, 5, 11, 6, 325, 4}, {"heavywrench", 5, 10, 5, 12, 6, 325, 4}, {"nightstick", 4, 8, 5, 10, 6, 325, 4}, {"tableleg", 3, 8, 5, 11, 6, 325, 4}, {"kitchenknife", 3, 7, 5, 9, 8, 585, 4}, {"switchblade", 3, 7, 5, 8, 8, 585, 4}, {"arcwelder", 6, 14, 5, 13, 8, 585, 2},
        {"handflamer", 8, 16, 14, 14, 2, 330, 5}, {"flamethrower", 10, 22, 30, 15, 2, 330, 5}, {"laserarraygun", 14, 26, 45, 16, 2, 330, 5}, {"railgun", 20, 34, 60, 20, 2, 330, 0}, {"autoloader", 5, 11, 20, 15, 2, 330, 0}, {"revolver", 7, 14, 20, 15, 2, 330, 0}, {"machinepistol", 5, 11, 40, 15, 2, 330, 0}, {"minigun", 5, 12, 50, 22, 1, 349, 0}};
    for (const D& q : d) if (has(f, q.k)) { Prototype::AttackMode m; m.range = q.range; m.ap = q.ap; m.dmg_min = q.lo; m.dmg_max = q.hi; m.kind = q.kind; m.caption = is_thrown(f0) ? 331 : q.cap; m.rounds = q.kind == 1 ? 9 : 1; p.modes.push_back(m); if (p.dmg_max <= 0) { p.dmg_min = q.lo; p.dmg_max = q.hi; } p.damage_type = q.type; return true; } return false;
}
}  // namespace f3v::vb
