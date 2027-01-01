// v24.1: ver ft_rules.h
#include "ft_rules.h"

namespace ft {
namespace {
struct S { const char* key; const char* title; };
constexpr S kS[SK_COUNT] = {{"smallGuns", "Small Guns"}, {"bigGuns", "Big Guns"}, {"energyWeapons", "Energy Weapons"}, {"unarmed", "Unarmed"}, {"meleeWeapons", "Melee Weapons"}, {"throwing", "Throwing"}, {"firstAid", "First Aid"}, {"doctor", "Doctor"}, {"sneak", "Sneak"}, {"lockpick", "Lockpick"}, {"steal", "Steal"}, {"traps", "Traps"}, {"science", "Science"}, {"repair", "Repair"}, {"pilot", "Pilot"}, {"barter", "Barter"}, {"gambling", "Gambling"}, {"outdoorsman", "Outdoorsman"}, {"speech", "Speech"}};
}  // namespace
const char* skill_key(int s) { return s >= 0 && s < SK_COUNT ? kS[s].key : ""; }
const char* skill_title(int s) { return s >= 0 && s < SK_COUNT ? kS[s].title : ""; }
int skill_id(const std::string& k) { for (int i = 0; i < SK_COUNT; ++i) if (k == kS[i].key) return i; return -1; }
int skill_base(int s, const int p[7]) {
    switch (s) {
        case SK_SMALL: return 5 + 4 * p[AG_];
        case SK_BIG: case SK_ENERGY: return 2 * p[AG_];
        case SK_UNARMED: return 30 + 2 * (p[AG_] + p[ST_]);
        case SK_MELEE: return 20 + 2 * (p[AG_] + p[ST_]);
        case SK_THROW: return 4 * p[AG_];
        case SK_FIRSTAID: return 30 + 2 * (p[PE_] + p[IN_]);
        case SK_DOCTOR: return p[PE_] + p[IN_];
        case SK_SNEAK: case SK_STEAL: return 3 * p[AG_];
        case SK_LOCK: case SK_TRAPS: return 10 + p[PE_] + p[AG_];
        case SK_SCIENCE: return 4 * p[IN_];
        case SK_REPAIR: return 3 * p[IN_];
        case SK_PILOT: return 2 * (p[PE_] + p[AG_]);
        case SK_SPEECH: return 5 + 5 * p[CH_];
        case SK_BARTER: return 4 * p[CH_];
        case SK_GAMBLE: return 3 * p[LK_] + 2 * p[IN_];     // o texto diz 5 x LK, mas as fichas mostram isto (Mick 22, Farsight 24, Stitch 33)
        case SK_OUTDOOR: return 2 * (p[EN_] + p[IN_]);
        default: return 0;
    }
}
// Totais lidos na experiencia dos 60 recrutas (todos nasceram num destes valores). HIPOTESE: 210000 (nenhum recruta) e do 23 em diante.
int xp_for(int l) {
    static constexpr int t[] = {0, 0, 1000, 2000, 4000, 7000, 10000, 15000, 20000, 30000, 45000, 60000, 80000, 100000, 130000, 170000, 210000, 260000, 330000, 410000, 510000, 640000, 810000};
    constexpr int n = static_cast<int>(sizeof t / sizeof t[0]); return l < n ? t[std::max(0, l)] : t[n - 1] + 200000 * (l - n + 1);
}
int level_for(int xp) { int l = 1; while (l < 50 && xp >= xp_for(l + 1)) ++l; return l; }
// Medidas no original (chance mostrada - pericia + AC): espingarda (Short, alcance ~10 m, PE 4): 4,3 m +4; 4,8 m +1; 6,6 m -3; 10 m -27 ou
// menos. Rifle de caca (Long, 40 m, PE 8): 2 m -7; 8,6 m 0; 10 m 0. A reta entre os pontos e nossa (HIPOTESE), a percepcao estica a curva.
float range_points(const std::string& rc, float t, int pe) {
    t *= 1.f - 0.03f * static_cast<float>(pe - 5);
    float r = 0;
    if (rc == "Long" || rc == "Scoped") { const float near_t = rc == "Scoped" ? 0.22f : 0.12f; if (t < near_t) r = -11.f * (near_t - t) / near_t; }
    else if (t < 0.5f) r = std::min(10.f, 50.f * (0.5f - t));
    if (t > 0.5f) r -= t < 0.7f ? 20.f * (t - 0.5f) : 4.f + 80.f * (t - 0.7f);
    return r;
}
}  // namespace ft
