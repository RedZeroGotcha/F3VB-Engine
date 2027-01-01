// v24.1: pericias e numeros derivados do S.P.E.C.I.A.L. As formulas estao escritas nos textos do proprio jogo (locale/game/skill.txt, "mod_*")
// e foram conferidas nas fichas do original rodando (Mick, Farsight, Stitch: todos os valores iguais).
#pragma once
#include <algorithm>
#include <string>

namespace ft {

enum SkillId { SK_SMALL, SK_BIG, SK_ENERGY, SK_UNARMED, SK_MELEE, SK_THROW, SK_FIRSTAID, SK_DOCTOR, SK_SNEAK, SK_LOCK, SK_STEAL, SK_TRAPS, SK_SCIENCE, SK_REPAIR, SK_PILOT, SK_BARTER, SK_GAMBLE, SK_OUTDOOR, SK_SPEECH, SK_COUNT, SK_SHOWN = SK_SPEECH };   // a ficha do original mostra 18; "speech" existe so nos textos
enum StatId { ST_, PE_, EN_, CH_, IN_, AG_, LK_ };
const char* skill_key(int s);                                      // "smallGuns"...
const char* skill_title(int s);
int skill_base(int s, const int sp[7]);

struct Skills {
    int v[SK_COUNT] = {0}; bool tag[SK_COUNT] = {false}; int extra[SK_COUNT] = {0}, bonus[SK_COUNT] = {0};      // extra: pontos gastos; bonus: tracos e habilidades
    void compute(const int sp[7]) { for (int i = 0; i < SK_COUNT; ++i) v[i] = skill_base(i, sp) + (tag[i] ? 20 : 0) + extra[i] + bonus[i]; }
    int by_name(const std::string& n) const { for (int i = 0; i < SK_COUNT; ++i) if (n == skill_key(i)) return v[i]; return 0; }
};
inline int base_hp(const int sp[7]) { return 15 + sp[ST_] + 2 * sp[EN_]; }
inline int base_ap(const int sp[7]) { return 5 + sp[AG_] / 2; }
inline int hp_per_level(const int sp[7]) { return 3 + sp[EN_] / 2; }          // v24.2: medido nas 60 fichas de recruta do jogo
inline int points_per_level(const int sp[7]) { return 5 + 2 * sp[IN_]; }
int xp_for(int level);                                             // total para chegar no nivel (v24.2: a tabela sai das fichas dos recrutas)
int level_for(int xp);
int skill_id(const std::string& key);                              // -1 = nao e pericia
// chance de acerto a distancia, em pontos: medida no original (ver docs/specs): pericia - AC, +5 agachado, +15 deitado, curva da distancia
float range_points(const std::string& rclass, float dist_over_range, int pe);

}  // namespace ft
