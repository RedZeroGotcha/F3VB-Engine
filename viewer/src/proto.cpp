// v20: prototipos de entidade (ver proto.h).
#include "proto.h"
#include <cctype>
#include <algorithm>

#include <cstring>

namespace f3v {

namespace {

bool printable(std::uint8_t c) { return c >= 32 && c < 127; }
std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a'); return s; }
bool ends_with_ci(const std::string& s, const char* suf) { const std::size_t n = std::strlen(suf); return s.size() >= n && lower(s.substr(s.size() - n)) == lower(suf); }
bool starts_with_ci(const std::string& s, const char* pre) { const std::size_t n = std::strlen(pre); return s.size() >= n && lower(s.substr(0, n)) == lower(pre); }

std::size_t find_tag(const std::uint8_t* d, std::size_t n, const char* tag, std::size_t from = 0) {
    for (std::size_t i = from; i + 4 <= n; ++i) if (std::memcmp(d + i, tag, 4) == 0) return i;
    return std::string::npos;
}

}  // namespace

std::string part_slot(const std::string& p) {
    static const char* kSlots[] = {"Hai", "Pon", "Mus", "Bea", "Bod", "Fee", "Bac", "Van", "Hea", "Han", "Sho", "Eye"};
    if (p.size() < 4 || p.find('.') != std::string::npos) return "";
    for (const char* s : kSlots) if (p.compare(0, 3, s) == 0 && p[3] >= 'A' && p[3] <= 'Z') return s;
    return "";
}

bool parse_prototype(const std::uint8_t* d, std::size_t n, const std::string& kind, Prototype& out) {
    for (std::size_t i = 0; i + 4 <= n; ++i) {                                // v23: nomes "....veg" (texto com tamanho antes)
        if (!(d[i] == '.' && (d[i + 1] | 32) == 'v' && (d[i + 2] | 32) == 'e' && (d[i + 3] | 32) == 'g')) continue;
        std::size_t b = i;
        while (b > 0 && d[b - 1] >= 0x21 && d[b - 1] < 0x7f && i - b < 80) --b;
        if (i > b) { std::string v(reinterpret_cast<const char*>(d + b), i + 4 - b); if (std::find(out.vegs.begin(), out.vegs.end(), v) == out.vegs.end()) out.vegs.push_back(v); }
    }
    out = Prototype();
    out.kind = kind;
    if (!d || n < 8) return false;
    // textos: u16 tamanho (3..96) + bytes imprimiveis
    for (std::size_t i = 0; i + 2 < n;) {
        const std::size_t len = static_cast<std::size_t>(d[i] | (d[i + 1] << 8));
        if (len >= 3 && len <= 96 && i + 2 + len <= n) {
            bool ok = true;
            for (std::size_t k = 0; k < len && ok; ++k) ok = printable(d[i + 2 + k]);
            if (ok) { out.texts.push_back({i, std::string(reinterpret_cast<const char*>(d + i + 2), len)}); i += 2 + len; continue; }
        }
        ++i;
    }
    {   // v22.1: numeros (GENT/GCRE/GIWP/GWAM); cada chunk: etiqueta, u32 versao, u32 tamanho, palavras u32
        auto word = [&](std::size_t tag_at, int k, std::int32_t& w) {
            const std::size_t o = tag_at + 12 + static_cast<std::size_t>(k) * 4;
            if (tag_at == std::string::npos || o + 4 > n) return false;
            std::memcpy(&w, d + o, 4); return true;
        };
        std::int32_t w = 0;
        const std::size_t gent = find_tag(d, n, "GENT");
        if (gent != std::string::npos) {
            if (word(gent, 0, w)) out.name_id = static_cast<std::uint32_t>(std::max(0, w));
            if (word(gent, 1, w)) out.desc_id = static_cast<std::uint32_t>(std::max(0, w));
            if (word(gent, 5, w) && w >= 0 && w < 100000) out.weight = w;      // v22.4
            if (word(gent, 6, w)) out.max_hp = w;
            if (word(gent, 7, w)) out.hp = w;
        }
        const std::size_t gc = find_tag(d, n, "GCRE");
        if (gc != std::string::npos) {
            bool ok = true;
            for (int k = 0; k < 7; ++k) { if (word(gc, k, w) && w >= 0 && w <= 20) out.special[k] = w; else ok = false; }
            // v22.2: conferido nos prototipos (Armstrong 1, insurgentes 2, Frank 3, cachorro 0; eyebot raca 5; mulheres genero 1): [10] raca, [11] idade,
            // [12] genero, [13] time (igual ao open-vanburen). Ate o v22.1 o [7] era lido como time (vale 1 ou 3: nao e o time).
            if (word(gc, 10, w)) out.race = w;
            if (word(gc, 11, w)) out.age = w;
            if (word(gc, 12, w)) out.gender = w;
            if (word(gc, 13, w)) out.team = w;
            out.has_stats = ok;
        }
        const std::size_t ga = find_tag(d, n, "GIAR");
        if (ga != std::string::npos) {
            static const int from[6] = {0, 1, 2, 3, 5, 4};                         // rotulo -> palavra do GIAR (ver proto.h)
            for (int k = 0; k < 6; ++k) if (word(ga, from[k], w) && w >= 0 && w <= 100) out.resist[k] = w;
            out.has_resist = true;
        }
        const std::size_t gam = find_tag(d, n, "GIAM");                           // v22.4: municao
        if (gam != std::string::npos) {
            if (word(gam, 0, w)) out.ammo_id = w;
            if (word(gam, 1, w) && w >= 0 && w < 10000) out.ammo_dmg_min = w;
            if (word(gam, 2, w) && w >= 0 && w < 10000) out.ammo_dmg_max = w;
        }
        const std::size_t gd = find_tag(d, n, "GDOR");
        if (gd != std::string::npos && word(gd, 0, w)) out.door_flags = static_cast<std::uint32_t>(w);
        const std::size_t gw = find_tag(d, n, "GIWP");
        if (gw != std::string::npos) {
            if (word(gw, 0, w)) out.weapon_type = w;
            if (word(gw, 1, w)) out.ammo_type = w;                                 // v22.4: municao (antes lido como dano)
            if (word(gw, 3, w)) out.ammo_type2 = w;
            if (word(gw, 5, w)) out.min_st = w / 65536;
            if (word(gw, 6, w)) out.ammo_loaded = w / 65536;
            if (word(gw, 7, w)) out.ammo_capacity = w / 65536;
            if (word(gw, 2, w) && w >= 0 && w < 100) out.reload_ap = w;
            for (std::size_t at = find_tag(d, n, "GWAM"); at != std::string::npos; ) {
                Prototype::AttackMode m;
                if (word(at, 6, w)) m.range = w;
                if (word(at, 0, w)) m.kind = w;
                if (word(at, 2, w) && w > 0 && w < 100) m.rounds = w;
                if (word(at, 5, w) && w > -100 && w < 100) m.acc = w;
                if (word(at, 15, w) && w > 0 && w < 10000) m.caption = w;
                {   // v23.2: depois do texto do modo vem o .veg do modo (u16 tamanho + texto): FX_WP_9mmAutoloader_Single_01.veg, ..._Burst_01.veg
                    const std::size_t so = at + 12 + 16 * 4;
                    if (so + 2 <= n) { std::uint16_t L = 0; std::memcpy(&L, d + so, 2);
                        if (L > 4 && L < 128 && so + 2 + L <= n) { std::string f(reinterpret_cast<const char*>(d + so + 2), L); while (!f.empty() && f.back() == 0) f.pop_back();
                            if (f.size() > 4 && f.rfind("FX_", 0) == 0) m.fx = f; } }
                }
                if (out.modes.empty() && word(at, 1, w) && w >= 0 && w < 8) out.damage_type = w;
                if (word(at, 12, w)) m.ap = static_cast<float>(w) / 65536.f;
                if (word(at, 9, w) && w > 0 && w < 1000) m.dmg_min = w;
                if (word(at, 10, w) && w > 0 && w < 1000) m.dmg_max = w;
                out.modes.push_back(m);
                std::size_t nx = std::string::npos;
                for (std::size_t j = at + 4; j + 4 <= n; ++j) if (std::memcmp(d + j, "GWAM", 4) == 0) { nx = j; break; }
                at = nx;
            }
        }
        if (out.dmg_max <= 1)                                    // armas corpo a corpo: o dano esta no modo (open-vanburen)
            for (const Prototype::AttackMode& m : out.modes) if (m.dmg_max > out.dmg_max) { out.dmg_min = m.dmg_min; out.dmg_max = m.dmg_max; }
        for (const ProtoText& t : out.texts) {
            std::string l = t.text; for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (out.icon_inv.empty() && l.find("_inv") != std::string::npos) out.icon_inv = t.text;
            if (out.icon_act.empty() && l.find("_act") != std::string::npos) out.icon_act = t.text;
        }
    }
    const std::size_t een2 = find_tag(d, n, "EEN2"), gcre = find_tag(d, n, "GCRE"), gitm = find_tag(d, n, "GITM"), gchr = find_tag(d, n, "GCHR");
    for (const ProtoText& t : out.texts) if (een2 == std::string::npos || t.at > een2) { out.model = t.text; break; }
    std::string last_part;
    for (const ProtoText& t : out.texts) {
        const std::string& s = t.text;
        if (s == out.model) continue;
        if (starts_with_ci(s, "skin_") && ends_with_ci(s, ".dds")) { if (out.skin.empty()) out.skin = s; continue; }
        if (starts_with_ci(s, "port_")) { out.portrait = s; continue; }
        if (ends_with_ci(s, ".amx")) { out.script = s; continue; }
        if (gchr != std::string::npos && t.at > gchr) { out.character_name = s; continue; }
        const bool after_gcre = gcre != std::string::npos && t.at > gcre;
        if (ends_with_ci(s, ".arm") || ends_with_ci(s, ".wea") || ends_with_ci(s, ".amo") || ends_with_ci(s, ".itm") || ends_with_ci(s, ".use")) {
            if (after_gcre && ends_with_ci(s, ".arm") && out.armor.empty()) out.armor = s;
            else if (after_gcre && ends_with_ci(s, ".wea") && out.weapon.empty()) out.weapon = s;
            else out.inventory.push_back(s);
            continue;
        }
        const std::string slot = part_slot(s);
        if (!slot.empty() && (kind != "ARM" || gitm == std::string::npos || t.at > gitm)) { out.parts.push_back(s); last_part = s; continue; }
        if (!last_part.empty() && ends_with_ci(s, "_lg.dds") && starts_with_ci(s, last_part.c_str())) { out.part_texture[last_part] = s.substr(0, s.size() - 4); continue; }
        if (kind == "WEA" && starts_with_ci(s, "WP_") && s.find('.') == std::string::npos && out.held_model.empty()) { out.held_model = s; continue; }
        if (kind == "CRT" && out.display_name.empty() && s.find('.') == std::string::npos && s != "<No Script>" && t.at > een2 && (gcre == std::string::npos || t.at < gcre)) out.display_name = s;
    }
    return !out.model.empty();
}

}  // namespace f3v
