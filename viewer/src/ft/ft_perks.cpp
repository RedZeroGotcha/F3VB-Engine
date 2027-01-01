// v24.2: ver ft_perks.h
#include "ft_perks.h"

namespace ft {
namespace {
constexpr const char* kTrait[TR_COUNT] = {"fastMetabolism", "bruiser", "smallFrame", "oneHander", "finesse", "kamikaze", "heavyHanded", "fastShot", "bloodyMess", "jinxed", "goodNatured", "chemReliant", "chemResistant", "nightPerson", "skilled", "gifted"};
constexpr int N = -1;
// v24.3: a tabela ORIGINAL (nivel, atributos, pericias e racas de cada habilidade), lida no BOS.exe. Atributo negativo = "menos que". op: 1 = uma ou outra, 2 = as duas
constexpr PerkDef kPerk[PK_COUNT] = {
    {"awareness", 1, 3, {0, 5, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"bonusHtHAttacks", 1, 15, {0, 0, 0, 0, 0, 6, 0}, N, 0, N, 0, 0, "", ""},
    {"bonusHtHDamage", 3, 3, {6, 0, 0, 0, 0, 6, 0}, N, 0, N, 0, 0, "", ""},
    {"bonusMove", 2, 6, {0, 0, 0, 0, 0, 5, 0}, N, 0, N, 0, 0, "", ""},
    {"bonusRangedDamage", 2, 6, {0, 0, 0, 0, 0, 6, 6}, N, 0, N, 0, 0, "", ""},
    {"bonusRateofFire", 1, 15, {0, 6, 0, 0, 6, 7, 0}, N, 0, N, 0, 0, "", ""},
    {"moreCriticals", 3, 6, {0, 0, 0, 0, 0, 0, 6}, N, 0, N, 0, 0, "Mutant", ""},
    {"toughness", 3, 3, {0, 0, 6, 0, 0, 0, 6}, N, 0, N, 0, 0, "", ""},
    {"strongBack", 3, 3, {6, 0, 6, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"sharpshooter", 1, 9, {0, 7, 0, 0, 6, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"silentRunning", 1, 6, {0, 0, 0, 0, 0, 6, 0}, SK_SNEAK, 50, N, 0, 0, "", ""},
    {"survivalist", 1, 3, {0, 0, 6, 0, 6, 0, 0}, SK_OUTDOOR, 40, N, 0, 0, "", ""},
    {"masterTrader", 1, 12, {0, 0, 0, 7, 0, 0, 0}, SK_BARTER, 75, N, 0, 0, "Deathclaw Dog", ""},
    {"educated", 3, 6, {0, 0, 0, 0, 6, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"healer", 1, 3, {0, 7, 0, 0, 5, 6, 0}, SK_FIRSTAID, 40, N, 0, 0, "", ""},
    {"betterCriticals", 1, 9, {0, 6, 0, 0, 0, 4, 6}, N, 0, N, 0, 0, "Mutant", ""},
    {"slayer", 1, 24, {8, 0, 0, 0, 0, 8, 0}, SK_UNARMED, 80, N, 0, 0, "", ""},
    {"sniper", 1, 24, {0, 8, 0, 0, 0, 8, 0}, SK_SMALL, 80, N, 0, 0, "Deathclaw Dog", ""},
    {"silentDeath", 1, 18, {0, 0, 0, 0, 0, 10, 0}, SK_SNEAK, 80, SK_UNARMED, 80, 2, "", ""},
    {"actionBoy", 2, 12, {0, 0, 0, 0, 0, 5, 0}, N, 0, N, 0, 0, "", ""},
    {"lifegiver", 2, 12, {0, 0, 4, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"dodger", 1, 9, {0, 0, 0, 0, 0, 6, 0}, N, 0, N, 0, 0, "", ""},
    {"mrFixit", 1, 12, {0, 0, 0, 0, 0, 0, 0}, SK_REPAIR, 40, SK_SCIENCE, 40, 1, "Deathclaw Dog", ""},
    {"medic", 1, 12, {0, 0, 0, 0, 0, 0, 0}, SK_FIRSTAID, 40, SK_DOCTOR, 40, 1, "", ""},
    {"masterThief", 1, 12, {0, 0, 0, 0, 0, 0, 0}, SK_STEAL, 50, SK_LOCK, 50, 2, "", ""},
    {"heaveHo", 3, 6, {-9, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"ghost", 1, 6, {0, 0, 0, 0, 0, 0, 0}, SK_SNEAK, 60, N, 0, 0, "", ""},
    {"pathfinder", 2, 6, {0, 0, 6, 0, 0, 0, 0}, SK_OUTDOOR, 40, N, 0, 0, "", ""},
    {"scout", 1, 3, {0, 7, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"ranger", 1, 6, {0, 6, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"swiftLearner", 3, 3, {0, 0, 0, 0, 4, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"tag", 1, 12, {0, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"adrenalineRush", 1, 6, {-9, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"demolitionExpert", 1, 9, {0, 0, 0, 0, 0, 4, 0}, SK_TRAPS, 75, N, 0, 0, "", ""},
    {"gambler", 1, 6, {0, 0, 0, 0, 0, 0, 0}, SK_GAMBLE, 50, N, 0, 0, "", ""},
    {"gainStrength", 1, 12, {-10, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"gainPerception", 1, 12, {0, -10, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"gainEndurance", 1, 12, {0, 0, -10, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"gainCharisma", 1, 12, {0, 0, 0, -10, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"gainIntelligence", 1, 12, {0, 0, 0, 0, -10, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"gainAgility", 1, 12, {0, 0, 0, 0, 0, -10, 0}, N, 0, N, 0, 0, "", ""},
    {"gainLuck", 1, 12, {0, 0, 0, 0, 0, 0, -10}, N, 0, N, 0, 0, "", ""},
    {"harmless", 1, 6, {0, 0, 0, 0, 0, 0, 0}, SK_STEAL, 50, N, 0, 0, "Deathclaw", ""},
    {"hereandNow", 1, 3, {0, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"hthEvade", 1, 12, {0, 0, 0, 0, 0, 0, 0}, SK_UNARMED, 75, N, 0, 0, "", ""},
    {"lightStep", 1, 9, {0, 0, 0, 0, 0, 5, 5}, N, 0, N, 0, 0, "", ""},
    {"livingAnatomy", 1, 12, {0, 0, 0, 0, 0, 0, 0}, SK_DOCTOR, 60, N, 0, 0, "", ""},
    {"negotiator", 1, 6, {0, 0, 0, 0, 0, 0, 0}, SK_BARTER, 50, N, 0, 0, "", ""},
    {"packRat", 1, 6, {0, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"pyromaniac", 1, 9, {0, 0, 0, 0, 0, 0, 0}, SK_BIG, 75, N, 0, 0, "", ""},
    {"quickRecovery", 1, 6, {0, 0, 0, 0, 0, 5, 0}, N, 0, N, 0, 0, "", ""},
    {"salesman", 1, 6, {0, 0, 0, 0, 0, 0, 0}, SK_BARTER, 50, N, 0, 0, "Deathclaw Dog", ""},
    {"thief", 1, 3, {0, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"stuntMan", 1, 6, {6, 0, 6, 0, 0, 6, 0}, SK_PILOT, 60, N, 0, 0, "Deathclaw Dog", ""},
    {"gunner", 1, 3, {0, 0, 0, 0, 0, 6, 0}, SK_SMALL, 40, N, 0, 0, "", ""},
    {"leadFoot", 1, 3, {0, 6, 0, 0, 0, 6, 0}, SK_PILOT, 60, N, 0, 0, "Deathclaw Dog", ""},
    {"tunnelRat", 1, 8, {0, 0, 0, 0, 0, 6, 0}, N, 0, N, 0, 0, "", ""},
    {"flexible", 1, 4, {0, 0, 0, 0, 0, 6, 0}, N, 0, N, 0, 0, "", ""},
    {"loner", 1, 4, {0, 0, 0, -5, 0, 0, 0}, SK_OUTDOOR, 40, N, 0, 0, "", ""},
    {"teamPlayer", 1, 3, {0, 0, 0, 4, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"leader", 1, 4, {0, 0, 0, 6, 0, 0, 0}, N, 0, N, 0, 0, "Deathclaw Dog", ""},
    {"hitTheDeck", 1, 4, {0, 0, 0, 0, 0, 6, 0}, N, 0, N, 0, 0, "", ""},
    {"dieHard", 1, 2, {0, 0, 6, 0, 0, 0, 0}, SK_FIRSTAID, 40, N, 0, 0, "", ""},
    {"stat", 2, 3, {0, 0, 0, 0, 0, 6, 0}, SK_FIRSTAID, 75, SK_DOCTOR, 50, 2, "", ""},
    {"nightVision", 1, 3, {0, 6, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"fasterHealing", 3, 3, {0, 0, 6, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"radResistance", 2, 6, {0, 0, 6, 0, 4, 0, 0}, N, 0, N, 0, 0, "Ghoul", ""},
    {"snakeater", 2, 6, {0, 0, 3, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"pickpocket", 1, 15, {0, 0, 0, 0, 0, 8, 0}, SK_STEAL, 80, N, 0, 0, "", ""},
    {"explorer", 1, 9, {0, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"flowerChild", 1, 3, {0, 0, 5, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"quickPockets", 1, 3, {0, 0, 0, 0, 0, 5, 0}, N, 0, N, 0, 0, "", ""},
    {"mutate", 1, 9, {0, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"comprehension", 1, 3, {0, 0, 0, 0, 6, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"stonewall", 1, 3, {6, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"weaponHandling", 1, 12, {-7, 0, 0, 0, 0, 5, 0}, N, 0, N, 0, 0, "Deathclaw Dog", ""},
    {"crazyBomber", 1, 9, {0, 0, 0, 0, 6, 0, 0}, SK_TRAPS, 60, N, 0, 0, "Deathclaw Dog", ""},
    {"roadWarrior", 1, 12, {0, 0, 0, 0, 6, 0, 0}, SK_PILOT, 60, N, 0, 0, "Deathclaw Dog", ""},
    {"bracing", 1, 4, {0, 0, 5, 0, 0, 0, 0}, SK_BIG, 60, N, 0, 0, "", ""},
    {"boneHead", 1, 7, {7, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"brownNoser", 1, 2, {0, 0, 0, 5, 6, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"drunkenMaster", 1, 3, {0, 0, 0, 0, 0, 0, 0}, SK_UNARMED, 60, N, 0, 0, "RobotHumanoid", ""},
    {"radChild", 1, 3, {0, 0, 6, 0, 0, 0, 0}, N, 0, N, 0, 0, "", "Ghoul"},
    {"cancerousGrowth", 1, 6, {-7, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", "Ghoul"},
    {"bonsai", 1, 12, {0, 0, 0, 0, 0, 0, 0}, SK_OUTDOOR, 50, SK_SCIENCE, 40, 2, "", "Ghoul"},
    {"steadyArm", 1, 4, {6, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", "Mutant"},
    {"psychotic", 1, 8, {0, 0, 5, 0, 0, 0, 0}, N, 0, N, 0, 0, "", "Mutant"},
    {"toughHide", 1, 12, {0, 0, -8, 0, 0, 0, 0}, N, 0, N, 0, 0, "", "Mutant"},
    {"deathSense", 1, 4, {0, 0, 0, 0, 0, 0, 0}, N, 0, N, 0, 0, "", "Deathclaw"},
    {"brutishHulk", 1, 8, {7, 0, 5, 0, 0, 0, 0}, N, 0, N, 0, 0, "", "Deathclaw"},
    {"talonOfFear", 1, 12, {6, 0, 0, 0, 0, 0, 0}, SK_UNARMED, 60, N, 0, 0, "", "Deathclaw"},
    {"hideOfScars", 1, 10, {0, 0, 6, 0, 0, 0, 0}, N, 0, N, 0, 0, "", "Deathclaw"},
    {"wayOfTheFruit", 1, 6, {0, 0, 0, 6, 0, 0, 0}, N, 0, N, 0, 0, "Deathclaw Dog", ""},
    {"bluffMaster", 1, 8, {0, 0, 0, 3, 0, 0, 0}, N, 0, N, 0, 0, "", ""},
    {"divineFavour", 1, 14, {0, 0, 0, 8, 0, 0, 0}, N, 0, N, 0, 0, "", ""}};
}  // namespace

const char* trait_key(int t) { return t >= 0 && t < TR_COUNT ? kTrait[t] : ""; }
const PerkDef& perk_def(int p) { return kPerk[p >= 0 && p < PK_COUNT ? p : 0]; }

int perk_from_file(int i) {
    static constexpr const char* o[] = {"awareness", "bonusHtHAttacks", "bonusHtHDamage", "bonusMove", "bonusRangedDamage", "bonusRateofFire", "fasterHealing", "moreCriticals", "nightVision", "radResistance", "toughness", "strongBack", "sharpshooter", "silentRunning", "survivalist", "masterTrader", "educated", "healer", "fortuneFinder", "betterCriticals", "slayer", "sniper", "silentDeath", "actionBoy", "lifegiver", "dodger", "snakeater", "mrFixit", "medic", "masterThief", "heaveHo", "pickpocket", "ghost", "explorer", "flowerChild", "pathfinder", "scout", "mysteriousStranger", "ranger", "quickPockets", "swiftLearner", "tag", "mutate", "adrenalineRush", "cautiousNature", "comprehension", "demolitionExpert", "gambler", "gainStrength", "gainPerception", "gainEndurance", "gainCharisma", "gainIntelligence", "gainAgility", "gainLuck", "harmless", "hereandNow", "hthEvade", "lightStep", "livingAnatomy", "negotiator", "packRat", "pyromaniac", "quickRecovery", "salesman", "stonewall", "thief", "weaponHandling", "stuntMan", "crazyBomber", "roadWarrior", "gunner", "leadFoot", "tunnelRat", "bracing", "flexible", "bendTheRules", "breakTheRules", "loner", "teamPlayer", "leader", "hitTheDeck", "boneHead", "brownNoser", "dieHard", "drunkenMaster", "radChild", "cancerousGrowth", "bonsai", "steadyArm", "psychotic", "toughHide", "deathSense", "brutishHulk", "talonOfFear", "hideOfScars", "wayOfTheFruit", "stat", "twitchGamer", "bluffMaster"};
    if (i < 0 || i >= static_cast<int>(sizeof o / sizeof o[0])) return -1; const std::string k = o[i]; for (int p = 0; p < PK_COUNT; ++p) if (k == kPerk[p].key) return p; return -1;
}
void trait_special(std::uint32_t t, const int b[7], int o[7]) {
    for (int i = 0; i < 7; ++i) o[i] = b[i] + (t >> TR_GIFTED & 1 ? 1 : 0);
    if (t >> TR_BRUISER & 1) o[ST_] += 2;
    if (t >> TR_SMALLFRAME & 1) o[AG_] += 1;
    if (t >> TR_NIGHT & 1) { --o[PE_]; --o[IN_]; }                  // de dia; de noite +1 (a ficha do original mostra o do dia)
    for (int i = 0; i < 7; ++i) o[i] = std::clamp(o[i], 1, 10);
}
void derive(const Build& b, const int sp[7], Derived& d, int s[SK_COUNT]) {
    d = Derived{}; for (int i = 0; i < SK_COUNT; ++i) s[i] = 0; d.crit = sp[LK_]; d.poison = 5 * sp[EN_]; d.rad = 2 * sp[EN_];
    // ---- tracos (medidos)
    if (b.has(TR_FASTMETA)) { d.heal += 2; d.poison = d.rad = 0; }
    if (b.has(TR_BRUISER)) d.ap -= 2;
    if (b.has(TR_SMALLFRAME)) d.carry -= 50;
    if (b.has(TR_ONEHAND)) { s[SK_SMALL] += 10; s[SK_BIG] -= 30; s[SK_UNARMED] += 10; s[SK_THROW] += 10; }
    if (b.has(TR_FINESSE)) { d.dmg -= 25; d.crit += 10; }
    if (b.has(TR_KAMIKAZE)) { d.dmg += 25; d.no_natural_ac = true; }
    if (b.has(TR_HEAVYHAND)) d.melee += 4;
    if (b.has(TR_FASTSHOT)) d.shot_ap += 1;
    if (b.has(TR_GOODNATURED)) { for (int i = SK_SMALL; i <= SK_THROW; ++i) s[i] -= 10; s[SK_FIRSTAID] += 20; s[SK_DOCTOR] += 20; s[SK_BARTER] += 20; }
    if (b.has(TR_SKILLED)) { d.skill_points += 5; d.perk_rate = 4; }
    if (b.has(TR_GIFTED)) { d.skill_points -= 5; for (int i = 0; i < SK_COUNT; ++i) s[i] -= 10; }
    // ---- habilidades (texto do jogo)
    const auto r = [&](PerkId p) { return static_cast<int>(b.perk[p]); };
    d.melee_ap += r(PK_HTHATT); d.shot_ap += r(PK_ROF); d.melee_dmg += 15 * r(PK_HTHDMG); d.ranged_dmg += 15 * r(PK_RANGEDMG); d.crit += 5 * r(PK_MORECRIT); d.dr += 10 * r(PK_TOUGH); d.carry += 50 * (r(PK_STRONGBACK) + r(PK_PACKRAT));
    d.skill_points += 2 * r(PK_EDUCATED); d.ap += r(PK_ACTIONBOY); d.hp_level += 4 * r(PK_LIFEGIVER); d.ac += 5 * r(PK_DODGER); d.xp += 5 * r(PK_SWIFT); d.heal += 2 * r(PK_FASTERHEAL); d.rad += 15 * r(PK_RADRES); d.poison += 25 * r(PK_SNAKEATER);
    s[SK_OUTDOOR] += 25 * r(PK_SURVIVAL) + 15 * r(PK_RANGER); s[SK_REPAIR] += 10 * r(PK_MRFIXIT); s[SK_SCIENCE] += 10 * r(PK_MRFIXIT); s[SK_FIRSTAID] += 10 * r(PK_MEDIC); s[SK_DOCTOR] += 10 * (r(PK_MEDIC) + r(PK_LIVINGANATOMY));
    s[SK_STEAL] += 15 * r(PK_MASTERTHIEF) + 20 * r(PK_HARMLESS) + 10 * r(PK_THIEF); s[SK_LOCK] += 15 * r(PK_MASTERTHIEF) + 10 * r(PK_THIEF); s[SK_SNEAK] += 10 * r(PK_THIEF); s[SK_TRAPS] += 10 * r(PK_THIEF);
    if (b.perk[PK_BRUTISH]) d.hp_level += 3 + sp[EN_] / 2;           // Brutish Hulk: o dobro da vida por nivel
    d.heal += 2 * r(PK_CANCEROUS); d.ac += 15 * r(PK_TOUGHHIDE); d.res_all += 10 * r(PK_TOUGHHIDE) + 15 * r(PK_HIDESCARS); d.fire_less = 15 * r(PK_HIDESCARS);
    s[SK_GAMBLE] += 20 * r(PK_GAMBLER); s[SK_BARTER] += 20 * (r(PK_NEGOTIATOR) + r(PK_SALESMAN)); s[SK_PILOT] += 10 * r(PK_STUNTMAN);
}
std::vector<int> perk_choices(const Build& b, const int sp[7], const Skills& sk, int level, const std::string& race) {
    std::vector<int> v; const auto is = [&](const char* r) { if (!*r) return false; std::string q; for (const char* p = r; *p; ++p) q += static_cast<char>(*p >= 'A' && *p <= 'Z' ? *p | 32 : *p); std::string u; for (char ch : race) u += static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch | 32 : ch); return u.find(q) != std::string::npos; };
    for (int p = 0; p < PK_COUNT; ++p) {
        const PerkDef& d = kPerk[p]; if (b.perk[p] >= d.ranks || level < d.level || is(d.not_race) || (*d.only_race && !is(d.only_race))) continue;
        bool ok = true; for (int i = 0; i < 7; ++i) if ((d.st[i] > 0 && sp[i] < d.st[i]) || (d.st[i] < 0 && sp[i] >= -d.st[i])) ok = false;
        const bool a = d.sk < 0 || sk.v[d.sk] >= d.sk_min, c = d.sk2 < 0 || sk.v[d.sk2] >= d.sk2_min; if (!ok || (d.op == 1 ? !a && !c : !a || !c)) continue;
        if (p == PK_MUTATE && !b.traits) continue;
        v.push_back(p);
    }
    return v;
}
}  // namespace ft
