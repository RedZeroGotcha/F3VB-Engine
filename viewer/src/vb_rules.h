// v24.3: as regras do Van Buren que a ficha promete e que ate o v24.2 nao tinham efeito: tracos, critico, evasao, sequencia, cura com o tempo,
// alcance de arremesso, dificuldade, hora do dia. Codigo NOSSO. Os NUMEROS que estao nos textos da demo (English.stf 175-190: tracos; ficha do
// original) sao exatos; o que a demo nao diz esta marcado HIPOTESE. Sem janela e sem estado: tudo testavel (tests/test_vb_rules.cpp).
#pragma once
#include <functional>
#include <string>

#include "chargen.h"
#include "proto.h"

namespace f3v::vb {
using Roll = std::function<int(int lo, int hi)>;
bool is_night(int hour);                                               // 18:00 as 06:00 (texto 185)
struct Options { int game_difficulty = 1, combat_difficulty = 1; };     // 0 Easy, 1 Normal, 2 Hard, 3 Hardest (Options_Game)
int skill_check(const Character& c, int skill, int hour, const Options& o = {});      // total + Night Person (+-10) + dificuldade
int sequence(const Character& c); int critical_chance(const Character& c); int evasion(const Character& c); int healing_rate(const Character& c); float throw_range(const Character& c); int carry_weight(const Character& c);
struct Attack { bool firearm = false, melee = false, unarmed = false, thrown = false, two_handed = false, hand2 = false, targeted = false; int mode_acc = 0; };
float attack_ap(const Character& c, float base, const Attack& a);       // Bruiser +1 (mao e corpo a corpo), Fast Shot -1 (armas de fogo e arremesso)
bool may_target(const Character& c, const Attack& a);                   // Fast Shot: sem tiro mirado
int hit_chance(const Character& c, int hour, const Attack& a, int target_evasion);    // 5..95
// a tabela de critico: severidade 1..100 (+30 com One In a Million). HIPOTESE: as faixas (a demo cita a tabela, nao a mostra)
struct Critical { bool on = false; int severity = 0, damage = 100; bool knock = false, stun = false, pierce = false; };
Critical critical(int chance, bool million, const Roll& r);
struct Fumble { bool on = false; int severity = 0; bool lose_ap = false, drop = false, hurt_self = false; };
Fumble fumble(int luck, bool million, const Roll& r);
int incoming(int dmg, int combat_difficulty, bool to_player);           // HIPOTESE: 75 / 100 / 125 / 150 % do dano que o jogador leva
int rest_heal(const Character& c, int minutes);                         // Healing Rate por hora (HIPOTESE de ritmo)
int minutes_to_heal(const Character& c, int hp, int max_hp);
float chem_time(const Character& c); float chem_addiction(const Character& c);      // Clean Living, Chem Reliant (a demo nao tem nenhuma droga)
// arma da demo sem modo de ataque no arquivo (granadas, dinamite, taco...): modos pelo nome e pela classe. HIPOTESE: dano, alcance e AP
struct Blast { float radius = 0; int type = 0; std::string fx; };
bool fill_modes(const std::string& file, Prototype& p); Blast blast_of(const std::string& file); bool is_thrown(const std::string& file); bool two_handed(const std::string& weapon_class);
}  // namespace f3v::vb
