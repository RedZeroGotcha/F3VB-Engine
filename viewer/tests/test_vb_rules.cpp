// v24.3: as regras do Van Buren (vb_rules.*) contra os numeros que os textos da demo prometem
#include <cstdio>
#include <random>
#include "../src/vb_rules.h"
using namespace f3v;
static int bad = 0, ok = 0;
static void t(bool c, const char* w) { if (c) ++ok; else { ++bad; std::printf("FALHA %s\n", w); } }
int main() {
    Character a; for (auto& s : a.special) s = 5; const Character n = a; std::mt19937 g(7); const vb::Roll r = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(g); };
    t(vb::is_night(22) && vb::is_night(3) && !vb::is_night(12) && vb::is_night(18) && !vb::is_night(6), "noite");
    const auto with = [&](int trait) { Character c = n; c.traits.insert(trait); return c; };
    const Character np = with(Character::T_NIGHT_PERSON), fs = with(Character::T_FAST_SHOT), br = with(Character::T_BRUISER), oh = with(Character::T_ONE_HANDER), om = with(Character::T_ONE_IN_MILLION);
    t(vb::skill_check(np, 1, 23) - vb::skill_check(n, 1, 23) == 10 && vb::skill_check(np, 1, 12) - vb::skill_check(n, 1, 12) == -10, "Night Person +-10");
    t(vb::skill_check(n, 1, 12, {3, 1}) <= vb::skill_check(n, 1, 12, {1, 1}), "dificuldade");
    vb::Attack gun; gun.firearm = true; vb::Attack fist; fist.unarmed = true; vb::Attack big = gun; big.two_handed = true;
    t(vb::attack_ap(fs, 5, gun) == vb::attack_ap(n, 5, gun) - 1, "Fast Shot -1"); t(vb::attack_ap(br, 3, fist) == vb::attack_ap(n, 3, fist) + 1, "Bruiser +1");
    t(!vb::may_target(fs, gun) && vb::may_target(n, gun), "Fast Shot sem mirado");
    { Character hi = n, h1 = oh; for (Character* c : {&hi, &h1}) c->skill_points.fill(20); t(vb::hit_chance(h1, 12, gun, 0) == vb::hit_chance(hi, 12, gun, 0) + 10 && vb::hit_chance(h1, 12, big, 0) == vb::hit_chance(hi, 12, big, 0) - 10, "One Hander +-10"); }
    for (int e = 0; e < 200; e += 20) { const int h = vb::hit_chance(n, 12, gun, e); t(h >= 5 && h <= 95, "acerto 5..95"); }
    int c0 = 0, c1 = 0, k0 = 0, k1 = 0; for (int i = 0; i < 20000; ++i) { const auto x = vb::critical(5, false, r), y = vb::critical(5, true, r); c0 += x.on; c1 += y.on; if (x.on) k0 += x.severity; if (y.on) k1 += y.severity; }
    t(c0 > 800 && c0 < 1200, "critico 5%"); t(c1 > 0 && k1 / c1 > k0 / c0, "One In a Million: critico pior");
    int f0 = 0; for (int i = 0; i < 20000; ++i) f0 += vb::fumble(5, false, r).on; t(f0 > 0 && f0 < 4000, "falha critica");
    t(vb::rest_heal(n, 0) == 0 && vb::rest_heal(n, 600) > vb::rest_heal(n, 60), "descanso cura"); { const int m = vb::minutes_to_heal(n, 10, 60); t(m > 0 && vb::rest_heal(n, m) >= 50, "ate curar"); }
    t(vb::incoming(100, 1, true) == 100 && vb::incoming(100, 3, true) > 100 && vb::incoming(100, 3, false) == 100, "dificuldade do combate");
    for (const char* f : {"WeaponsFrag_Grenade.WEA", "WeaponsDynamite.WEA", "WeaponsThrowing_Knife.WEA"}) std::printf("%s arremesso %d raio %.1f\n", f, vb::is_thrown(f), static_cast<double>(vb::blast_of(f).radius));
    std::printf("test_vb_rules: %d ok, %d falhas\n", ok, bad); return bad != 0;
}
