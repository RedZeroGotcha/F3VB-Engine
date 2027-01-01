#include "chargen.h"
#include <iterator>

#include <algorithm>
#include <cstring>

namespace f3v {

const char* special_code(int s) {
    static const char* c[SPECIAL_COUNT] = {"ST", "PE", "EN", "CH", "IN", "AG", "LK"};
    return s >= 0 && s < SPECIAL_COUNT ? c[s] : "?";
}

bool Character::inc(int s) {
    if (s < 0 || s >= SPECIAL_COUNT || points <= 0 || special[static_cast<std::size_t>(s)] >= kMaxStat) return false;
    ++special[static_cast<std::size_t>(s)];
    --points;
    return true;
}

bool Character::dec(int s) {
    if (s < 0 || s >= SPECIAL_COUNT || special[static_cast<std::size_t>(s)] <= kMinStat) return false;
    --special[static_cast<std::size_t>(s)];
    ++points;
    return true;
}

bool Character::toggle_tag(int k) {
    if (k < 1 || k > kSkills) return false;
    if (tags.erase(k)) return true;
    if (static_cast<int>(tags.size()) >= tags_needed()) return false;
    tags.insert(k);
    return true;
}

bool Character::toggle_trait(int t) {
    if (traits.count(t)) {
        if (t == T_GIFTED && points < 7) return false;                       // Gifted: os 7 pontos ja foram gastos
        if (t == T_SKILLED && static_cast<int>(tags.size()) > kTags) tags.erase(std::prev(tags.end()));   // tira a 4a marcada
        traits.erase(t);
        if (t == T_GIFTED) points -= 7;
        return true;
    }
    if (static_cast<int>(traits.size()) >= kMaxTraits) return false;
    traits.insert(t);
    if (t == T_GIFTED) points += 7;                                          // "+7 points to spend on primary attributes"
    return true;
}

int Character::skill_base(int k) const {
    if (k < 1 || k > kSkills) return 0;
    int b = skill_points[static_cast<std::size_t>(k - 1)] + (tags.count(k) ? kTagBonus : 0);
    if (has(T_GOOD_NATURED) && (k == 5 || k == 8 || k == 10)) b += 10;    // Good Natured: +10 Persuasion, Medic, Science
    return b;
}

// Bonus dos atributos. v23.3: MEDIDO no jogo original rodando no Wine (criacao de personagem): cada atributo baixado de 5 para 1
// (e ST/IN/LK/AG ate 9-10), lendo os 13 totais. Os coeficientes sairam inteiros e batem com os 4 prints anteriores:
//   Firearms/Melee +50 fixo (nao muda com NENHUM atributo); Unarmed 2ST+EN; Barter 3CH; Persuasion 3CH; Deception 2CH+IN;
//   Mechanics 2IN+PE; Medic 2IN+PE; Outdoorsman 2PE+EN; Science 3IN; Security 2PE+AG; Sneak 2PE+AG; Steal PE+2AG. LK nao entra.
// (ate o v23.2 eram chutes tematicos de 3 atributos e Firearms/Melee = 10 x AG: com AG 10 o F3VB dava 200 e o original 150)
int Character::skill_bonus(int k) const {
    const int st = special[S_ST], pe = special[S_PE], en = special[S_EN], ch = special[S_CH], in = special[S_IN], ag = special[S_AG];
    switch (k) {
        case 1: return 50;                   // Firearms
        case 2: return 50;                   // Melee
        case 3: return 2 * st + en;          // Unarmed
        case 4: return 3 * ch;               // Barter
        case 5: return 3 * ch;               // Persuasion
        case 6: return 2 * ch + in;          // Deception
        case 7: return 2 * in + pe;          // Mechanics
        case 8: return 2 * in + pe;          // Medic
        case 9: return 2 * pe + en;          // Outdoorsman
        case 10: return 3 * in;              // Science
        case 11: return 2 * pe + ag;         // Security
        case 12: return 2 * pe + ag;         // Sneak
        case 13: return pe + 2 * ag;         // Steal
        default: return 0;
    }
}

int Character::hit_points() const { return 100; }   // 100/100 nos dois prints (EN 5 e 6): nao depende de EN no inicio

std::string Character::derived(int i) const {
    const int st = special[S_ST], pe = special[S_PE], en = special[S_EN], ag = special[S_AG], lk = special[S_LK], in = special[S_IN];
    const int pe_sight = pe + (has(T_RED_SCARE) ? 2 : 0);
    const int evasion = (has(T_KAMIKAZE) ? -10 : 0) + (has(T_SMALL_FRAME) ? 10 : 0);
    const int seq = 2 * pe + (has(T_GOOD_NATURED) ? -4 : 0) + (has(T_KAMIKAZE) ? 4 : 0);
    const int melee = static_cast<int>(static_cast<float>(st) * melee_damage_mult() + 0.5f);
    switch (i) {
        case 1: return std::to_string(20 + ag);                    // Action Points: 20+AG (v23.3: medido no original, AG 1/5/10 -> 21/25/30)
        case 2: return std::to_string(25 + 25 * st - (has(T_SMALL_FRAME) ? 50 : 0));               // Carry Weight: 150 (ST 5), 175 (ST 6)
        case 3: return std::to_string(seq);                     // Combat Sequence: 10, 12
        case 4: return std::to_string(lk + crit_bonus()) + "%";                   // Critical Chance: 5% com LK 5
        case 5: return std::to_string(evasion);                                        // Evasion: 0 nos dois
        case 6: return std::to_string(en + (has(T_INC_METABOLISM) ? 2 : 0));                         // Healing Rate: 5, 6
        case 7: return "+" + std::to_string(melee);                   // Melee Damage: +5, +6
        case 8: return std::to_string(40 + 3 * pe_sight);                // Perception Range: 55, 58
        case 9: return "1/3";                                      // Perk Rate
        case 10: return std::to_string(5 + 2 * in) + "/1";         // Skill Rate: 15/1, 17/1
        case 11: return std::to_string((has(T_FERAL_KID) ? 4 : 3) * st);                    // Throwing Range: 15, 18
        // v23.3: o original mostra "-0%" (conferido no Wine, criacao de personagem: Biological/Flash/Radiation "-0%")
        case 12: return "-0%";                                     // Biological
        case 13: return "-0%";                                     // Flash
        case 14: return has(T_INC_METABOLISM) ? "-10%" : "-0%";                                      // Radiation
        default: return "";
    }
}

// .CRT = chunks (tag[4], u32 versao, u32 tamanho com cabecalho). GCRE: 7 x i32 SPECIAL, i32 1, 3 x i32, i32 idade, i32, i32, i32,
// i32 N, N x {i32 pericia (0-based), i32 pontos}. v4 (protótipo) traz so as pericias diferentes de 0; v5 (ficha salva) traz as 13.
bool Character::load_crt(const std::uint8_t* d, std::size_t size, bool take_special) {
    auto rd = [&](std::size_t o) -> std::int32_t { std::int32_t v; std::memcpy(&v, d + o, 4); return v; };
    std::size_t p = 0;
    while (d && p + 12 <= size) {
        std::uint32_t csize;
        std::memcpy(&csize, d + p + 8, 4);
        if (csize < 12 || p + csize > size) return false;
        if (!std::memcmp(d + p, "GCRE", 4)) {
            const std::size_t g = p + 12, end = p + csize;
            if (g + 64 > end) return false;
            if (take_special) for (int s = 0; s < SPECIAL_COUNT; ++s) special[static_cast<std::size_t>(s)] = std::clamp<int>(rd(g + 4 * static_cast<std::size_t>(s)), kMinStat, kMaxStat);
            const std::int32_t a = rd(g + 44);
            if (a >= 0 && a <= 99) age = a;            // v23.6: o original aceita 0..99 (medido no Wine)
            const std::int32_t n = rd(g + 60);
            if (n < 0 || n > 64 || g + 64 + 8ull * static_cast<std::size_t>(n) > end) return false;
            skill_points.fill(0);
            for (std::int32_t i = 0; i < n; ++i) {
                const std::int32_t k = rd(g + 64 + 8 * static_cast<std::size_t>(i)), v = rd(g + 68 + 8 * static_cast<std::size_t>(i));
                if (k >= 0 && k < kSkills) skill_points[static_cast<std::size_t>(k)] = std::clamp<int>(v, 0, 300);
            }
            return true;
        }
        p += csize;
    }
    return false;
}

}  // namespace f3v
