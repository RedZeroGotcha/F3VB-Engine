// v20: leitura minima dos prototipos de entidade da demo (.CRT criaturas/NPCs, .ARM armaduras, .WEA armas, .USE usaveis,
// .ITM/.AMO/.CON/.DOR), o suficiente para MONTAR o modelo 3D da entidade. Medido nos arquivos da demo (docs/specs/prototipos.md):
//   - chunks com etiqueta de 4 letras SEM tamanho fixo conhecido: EEN2 (modelo), EEOV (nome exibido, script, pele, inventario),
//     GENT, GCRE (criatura: SPECIAL...), GITM (item), GIWP (arma), GIAR (armadura), GOBJ, GCHR (personagem salvo: nome);
//   - textos sao "u16 tamanho + bytes" (latin-1).
//   CRT: 1o texto = modelo base (HumMNor, HumMStr, CR_Dog...); pele "Skin_*.dds"; retrato "port_*.dds"; partes do corpo
//        (HaiBald, MusStubble, BodPrisonSuit... + textura opcional "<Parte>_NN_LG.dds"); DEPOIS do GCRE: armadura (.ARM) e arma
//        (.WEA) equipadas. Antes do GCRE: inventario.
//   ARM: modelo no chao (GD_*), icone, e as partes que ela veste (HeaArmingCap, BodPowerArmor, HanPowerArmor...).
//   WEA: modelo no chao (GD_WP_*), icones, e o modelo NA MAO (WP_*: tem esqueleto proprio).
//   USE/ITM/AMO/CON/DOR: 1o texto = modelo.
// O resto (numeros de SPECIAL, pericias, pesos...) fica para quando precisarmos; o parser guarda todos os textos em ordem.
#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace f3v {

struct ProtoText { std::size_t at = 0; std::string text; };

struct Prototype {
    std::string kind;                                 // "CRT", "ARM", "WEA", "USE"...
    std::string model;                                // 1o texto do EEN2
    std::string display_name, script, skin, portrait;
    std::vector<std::string> parts;                   // partes do corpo (CRT) ou que a armadura veste (ARM)
    std::map<std::string, std::string> part_texture;  // parte -> textura propria (ex.: BacPrisonSuit -> BacPrisonSuit_13_LG)
    std::vector<std::string> inventory;               // arquivos .WEA/.AMO/... carregados (CRT, antes do GCRE)
    std::string armor, weapon;                        // equipados (CRT, depois do GCRE)
    std::string held_model;                           // WEA: modelo na mao (WP_*)
    std::string character_name;                       // GCHR (personagem salvo)
    std::vector<ProtoText> texts;                     // todos os textos, em ordem
    // v22.1: numeros dos chunks (layout do open-vanburen, MIT, conferido nos arquivos da demo: docs/OPEN_VANBUREN.md)
    // GENT (versao, tamanho, palavras): [0] id do nome no .stf (1-based, 0 = sem), [1] id da descricao, [6]/[7] vida
    std::uint32_t name_id = 0, desc_id = 0;
    int hp = 0, max_hp = 0;
    // GCRE: palavras [0..6] = ST PE EN CH IN AG LK; [7] = time (1 = do jogador/neutro, 3 = insurgentes...) HIPOTESE do time
    int special[7] = {0, 0, 0, 0, 0, 0, 0};
    int team = 0, race = 0, age = 0, gender = 0;   // GCRE [13] [10] [11] [12]
    bool has_stats = false;
    // GIWP: [0] tipo da arma, [1] tipo de MUNICAO (v22.4: ate o v22.3 era lido como dano minimo), [3] 2a municao, [5] ST minima (16.16),
    // [6] balas no pente (16.16), [7] capacidade do pente (16.16). O dano das armas de fogo/energia vem da MUNICAO (GIAM [1]/[2]):
    // conferido no print do original (Cattle Prod: Small Energy Cell, GIAM 19 12 20 -> "Damage 12-20", pente 20 -> "Ammo 7/20").
    // GWAM (um por modo): [1] tipo de dano, [6] alcance, [9]/[10] dano (corpo a corpo), [12] AP (16.16)
    int weapon_type = 0, dmg_min = 0, dmg_max = 0;
    int ammo_type = -1, ammo_type2 = -1, ammo_loaded = 0, ammo_capacity = 0, min_st = 0;
    int reload_ap = 0;                                // v23.2: GIWP [2] (20 nas armas de fogo, 15 na Machine Pistol, 0 nas facas): HIPOTESE = AP para recarregar
    // GIAM (municao): [0] id do tipo de municao, [1]/[2] dano min/max
    int ammo_id = -1, ammo_dmg_min = 0, ammo_dmg_max = 0;
    // GENT [5]: peso (v22.4; na demo so a .223 Minigun tem: 70 = o "Total Weight 70" do print do original)
    int weight = 0;
    // v23: efeitos (.veg) citados no prototipo, na ordem do arquivo. Armas: "_Idle_" = sempre ligado na arma (EEOV, o choque do
    // Cattle Prod); os outros = efeito do ataque (por modo no GWAM: clarao do tiro, golpe). Ex.: WeaponsCattleProd = Idle + Thrust.
    std::vector<std::string> vegs;
    // v23.2: GWAM conferido em todas as armas da demo (tools: gwam): [0] tipo do modo (2 SINGLE, 1 BURST, 6 SLASH, 8 THRUST, 9 BUTT SMASH),
    // [2] balas por ataque (rajada: 6 na Machine Pistol, 9 na 9mm, 12 na Minigun), [5] modificador de acerto (-15 nas rajadas),
    // [15] texto do modo no .stf (1-based: 330 SINGLE, 349 BURST, 325 SLASH, 585 THRUST, 2878 BUTT SMASH). O print do original mostra
    // "BURST" e "AP18" na mao: 9mm Machine Pistol, GWAM [12] = 18 (16.16).
    struct AttackMode { int range = 0; float ap = 0; int dmg_min = 0, dmg_max = 0; int kind = 0, rounds = 1, acc = 0, caption = 0; std::string fx; };   // fx: o .veg do modo (GWAM, depois do texto)
    std::vector<AttackMode> modes;
    std::string icon_inv, icon_act;
    // v22.3: GIAR (armaduras): 7 palavras. HIPOTESE pelo tipo de dano dos ataques (GWAM [1]: 0 armas de fogo, 2 eletrico, 4 corpo a corpo, 5 fogo/energia)
    // e pelos 6 rotulos do Inventory.int: [0] Ball [1] Bio [2] Elec [3] EMP [4] Norm [5] Heat ([6] sempre 0). resist[] fica na ordem dos rotulos.
    int resist[6] = {0, 0, 0, 0, 0, 0};             // Ball Bio Elec EMP Heat Norm (%)
    bool has_resist = false;
    int damage_type = 0;                              // GWAM [1] do 1o modo (WEA)
    std::uint32_t door_flags = 0;                     // GDOR [0]: 256 = comeca trancada (medido: so a Door02 do Vault, a da sala do gerador)                   // icones *_INV / *_ACT (EEN2)
};

bool parse_prototype(const std::uint8_t* data, std::size_t size, const std::string& kind, Prototype& out);

// "HaiBald" -> "Hai"; "" se nao for nome de parte
std::string part_slot(const std::string& part);

}  // namespace f3v
