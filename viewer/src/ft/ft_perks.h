// v24.2: tracos (traits) e habilidades (perks) do Fallout Tactics.
// TRACOS: efeitos MEDIDOS no original, um por um (robo: liga o traco na ficha, le os numeros, desliga). HABILIDADES: o efeito vem do texto do
// proprio jogo (locale/game/perk.txt); o nivel, os atributos, as pericias e as racas pedidas vem da tabela do BOS.exe (v24.3: antes eram hipotese).
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "ft_rules.h"

namespace ft {

enum TraitId { TR_FASTMETA, TR_BRUISER, TR_SMALLFRAME, TR_ONEHAND, TR_FINESSE, TR_KAMIKAZE, TR_HEAVYHAND, TR_FASTSHOT, TR_BLOODY, TR_JINXED, TR_GOODNATURED, TR_CHEMRELIANT, TR_CHEMRESIST, TR_NIGHT, TR_SKILLED, TR_GIFTED, TR_COUNT };
const char* trait_key(int t);                                      // "fastMetabolism"...: os textos sao short_/name_/desc_ + chave

enum PerkId { PK_AWARE, PK_HTHATT, PK_HTHDMG, PK_MOVE, PK_RANGEDMG, PK_ROF, PK_MORECRIT, PK_TOUGH, PK_STRONGBACK, PK_SHARP, PK_SILENTRUN, PK_SURVIVAL, PK_MASTERTRADER, PK_EDUCATED, PK_HEALER, PK_BETTERCRIT,
    PK_SLAYER, PK_SNIPER, PK_SILENTDEATH, PK_ACTIONBOY, PK_LIFEGIVER, PK_DODGER, PK_MRFIXIT, PK_MEDIC, PK_MASTERTHIEF, PK_HEAVEHO, PK_GHOST, PK_PATHFINDER, PK_SCOUT, PK_RANGER, PK_SWIFT, PK_TAG,
    PK_ADRENALINE, PK_DEMOLITION, PK_GAMBLER, PK_GAINST, PK_GAINPE, PK_GAINEN, PK_GAINCH, PK_GAININ, PK_GAINAG, PK_GAINLK, PK_HARMLESS, PK_HEREANDNOW, PK_HTHEVADE, PK_LIGHTSTEP, PK_LIVINGANATOMY, PK_NEGOTIATOR,
    PK_PACKRAT, PK_PYRO, PK_QUICKREC, PK_SALESMAN, PK_THIEF, PK_STUNTMAN, PK_GUNNER, PK_LEADFOOT, PK_TUNNELRAT, PK_FLEXIBLE, PK_LONER, PK_TEAM, PK_LEADER, PK_HITDECK, PK_DIEHARD, PK_STAT,
    PK_NIGHTVISION, PK_FASTERHEAL, PK_RADRES, PK_SNAKEATER, PK_PICKPOCKET, PK_EXPLORER, PK_FLOWER, PK_QUICKPOCKETS, PK_MUTATE, PK_COMPREHEND, PK_STONEWALL, PK_WEAPONHAND, PK_CRAZYBOMBER, PK_ROADWARRIOR, PK_BRACING, PK_BONEHEAD,
    PK_BROWNNOSER, PK_DRUNKEN, PK_RADCHILD, PK_CANCEROUS, PK_BONSAI, PK_STEADYARM, PK_PSYCHOTIC, PK_TOUGHHIDE, PK_DEATHSENSE, PK_BRUTISH, PK_TALON, PK_HIDESCARS, PK_FRUIT, PK_BLUFF, PK_DIVINE, PK_COUNT };
struct PerkDef { const char* key; int ranks, level, st[7]; int sk, sk_min, sk2, sk2_min, op; const char* not_race; const char* only_race; };
const PerkDef& perk_def(int p);

// a posicao da habilidade na ficha binaria (.ent, bloco Attributes) e a ordem de locale/game/perk.txt; -1 = o F3VB ainda nao tem
int perk_from_file(int index);
struct Derived {                                                   // o que os tracos e habilidades somam
    int ac = 0, ap = 0, melee = 0, dmg = 0, ranged_dmg = 0, melee_dmg = 0, dr = 0, crit = 0, carry = 0, heal = 0, skill_points = 0, perk_rate = 3, poison = 0, rad = 0, xp = 0, hp_level = 0;
    int dt[6] = {0}, res[6] = {0};                                // DT e DR a mais: normal, energia, fogo, gas, explosao, eletrico
    int res_all = 0, fire_less = 0;                                // resistencias a mais (todas) e o que o fogo nao ganha
    int shot_ap = 0, melee_ap = 0;                                 // AP a menos por ataque
    bool no_natural_ac = false;                                    // Kamikaze: so a armadura conta
};
struct Build { std::uint32_t traits = 0; std::uint8_t perk[PK_COUNT] = {0}; bool has(TraitId t) const { return traits >> t & 1; } int rank(PerkId p) const { return perk[p]; } };
void trait_special(std::uint32_t traits, const int base[7], int out[7]);      // atributos com Bruiser, Small Frame, Gifted, Night Person (de dia)
void derive(const Build& b, const int sp[7], Derived& d, int skill_bonus[SK_COUNT]);
inline int carry_weight(const int sp[7], const Derived& d) { return 25 + 25 * sp[ST_] + d.carry; }
inline int melee_damage(const int sp[7], const Derived& d) { return std::max(1, sp[ST_] - 5) + d.melee; }
inline int heal_rate(const int sp[7], const Derived& d) { return std::max(1, sp[EN_] / 3) + d.heal; }
// habilidades que este personagem pode escolher agora
std::vector<int> perk_choices(const Build& b, const int sp[7], const Skills& sk, int level, const std::string& race = "human");

}  // namespace ft
