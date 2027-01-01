// v24: leitores do Fallout Tactics. Sem argumento: dados sinteticos (RLE, inflate, limites, arquivos truncados). Com a pasta do jogo:
// abre TODOS os .til, .spr (com --tudo tambem descomprime e desenha cada quadro), .mis e .ent e confere as contagens.
//   test_ft [pasta do Fallout Tactics] [--tudo]
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "../src/ft/ft_data.h"

static int bad = 0, good = 0;
static void check(bool ok, const std::string& what) { ok ? ++good : ++bad; if (!ok) std::printf("[FALHOU] %s\n", what.c_str()); }
using namespace ft;

static void u32(Bytes& b, std::uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i))); }
static void tag(Bytes& b, const char* t, const char* v) { b.insert(b.end(), t, t + std::strlen(t) + 1); b.insert(b.end(), v, v + std::strlen(v) + 1); }

static void synthetic() {
    Bytes b; tag(b, "<zar>", "4"); u32(b, 4); u32(b, 2); b.push_back(1); u32(b, 2);
    const std::uint8_t pal[8] = {10, 20, 30, 0, 40, 50, 60, 0}; b.insert(b.end(), pal, pal + 8);
    b.push_back(1);                                                        // cor da sombra = 1
    const std::uint8_t rle[] = {(1 << 2) | 0, (2 << 2) | 1, 0, 1, (1 << 2) | 2, 0, 128, (4 << 2) | 3, 10, 20, 30, 40};
    u32(b, sizeof rle); b.insert(b.end(), rle, rle + sizeof rle);
    Zar z; std::size_t o = 0; std::string e;
    check(read_zar(b.data(), b.size(), o, z, e) && o == b.size() && z.w == 4 && z.h == 2 && z.def == 1, "zar sintetico");
    Bytes px(32, 0);
    check(blend_zar(z, nullptr, px.data(), 4, 2, 0, 0), "zar RLE completo");
    check(px[3] == 0 && px[4] == 30 && px[5] == 20 && px[6] == 10 && px[7] == 255 && px[8] == 60 && px[15] == 128 && px[16] == 60 && px[31] == 40, "zar cores (BGR) e alfa");
    check(blend_zar(z, nullptr, px.data(), 4, 2, -2, 1), "zar desenhado parcialmente fora");
    int crash = 0;
    for (std::size_t n = 0; n < b.size(); ++n) { Zar q; std::size_t p = 0; std::string x; if (read_zar(b.data(), n, p, q, x)) ++crash; }   // truncado = erro, nunca passa
    check(crash == 0, "zar truncado recusado em todos os tamanhos");
    Esh s; Bytes h; tag(h, "<esh>", "1"); u32(h, 1); u32(h, 2); h.push_back('H'); h.push_back('P'); u32(h, 3); u32(h, 4); u32(h, 34); o = 0;
    check(s.parse(h.data(), h.size(), o, e) && s.num("HP") == 34 && s.num("nada", 7) == 7, "<esh> sintetico");
    std::unordered_map<std::string, std::string> L; const char* t = "//name_x = {no}\nname_AK = {AK 47}\ndesc_ak={a\r\nb}\n";
    read_locale(Bytes(t, t + std::strlen(t)), L); check(L["name_ak"] == "AK 47" && L["desc_ak"] == "a b" && !L.count("name_x"), "textos {}");
}

int main(int argc, char** argv) {
    synthetic();
    std::string dir; bool all = false;
    for (int i = 1; i < argc; ++i) { if (std::string(argv[i]) == "--tudo") all = true; else dir = argv[i]; }
    if (!dir.empty()) {
        Files F; std::string e;
        check(F.open(dir, e), "pasta: " + e);
        std::printf("%s: %zu .bos, %zu arquivos\n", F.core().c_str(), F.archives(), F.files());
        Bytes d; int n = 0; std::map<int, int> types; std::map<int, std::map<std::string, int>> flags;
        for (const std::string& s : F.list("tiles/", ".til")) {
            Tile t; e.clear();
            bool ok = F.read(s, d, e) && read_tile(d, t, e);
            if (ok) for (const Zar& z : t.images) { Bytes px(static_cast<std::size_t>(z.w) * static_cast<std::size_t>(z.h) * 4, 0); if (!blend_zar(z, nullptr, px.data(), z.w, z.h, 0, 0)) { ok = false; e = "RLE"; } }
            if (!ok) check(false, s + ": " + e); else { ++n; ++types[t.type]; if (t.flags) ++flags[t.flags][s.substr(0, s.rfind('/'))]; }
        }
        check(n > 20000, "ladrilhos"); std::printf("ladrilhos ok: %d (parede %d, piso %d, objeto %d, escada %d, telhado %d)\n", n, types[0], types[1], types[2], types[3], types[4]);
        if (all) for (auto& f : flags) { std::printf(" flag %d:", f.first); int k = 0; for (auto& g : f.second) if (k++ < 7) std::printf(" [%s %d]", g.first.substr(6).c_str(), g.second); std::printf("\n"); }
        n = 0; int seqs = 0, frames = 0; std::map<int, int> ev;
        for (const std::string& s : F.list("sprites/", ".spr")) {
            Sprite p; e.clear();
            if (!F.read(s, d, e) || !p.parse(std::move(d), e)) { check(false, s + ": " + e); continue; }
            ++n; seqs += static_cast<int>(p.seqs.size());
            for (const Seq& q : p.seqs) { check(q.anim < static_cast<int>(p.anims.size()), s + " seq sem anim"); for (int f : q.frames) if (f < 0) ++ev[f]; }
            if (all) for (int a = 0; a < static_cast<int>(p.anims.size()); ++a) {
                e.clear(); const AnimData* A = p.open_anim(a, e);
                if (!A) { check(false, s + " anim " + p.anims[static_cast<std::size_t>(a)].name + ": " + e); continue; }
                const Anim& an = p.anims[static_cast<std::size_t>(a)];
                for (std::size_t i = 0; i < A->img.size(); ++i) if (A->img[i].has) {
                    const auto& L = A->img[i]; Bytes px(static_cast<std::size_t>(L.z.w) * static_cast<std::size_t>(L.z.h) * 4, 0);
                    if (!blend_zar(L.z, A->pal[i / (A->img.size() / 4)].data(), px.data(), L.z.w, L.z.h, 0, 0)) check(false, s + " quadro");
                }
                frames += an.frames * an.dirs; p.close_anims();
            }
        }
        check(n > 700, "sprites"); std::printf("sprites ok: %d, %d sequencias, %d quadros; eventos:", n, seqs, frames); for (auto& k : ev) { std::printf(" %d:%d", k.first, k.second); }
        std::printf("\n");
        n = 0; std::map<std::string, int> kinds; std::set<std::string> miss_t, miss_s; int ents = 0, badh = 0, okh = 0; std::size_t inst = 0;
        std::vector<std::string> mis = F.list("campaigns/", ".mis"); for (auto& s : F.list("missions/", ".mis")) mis.push_back(s);
        for (const std::string& s : mis) {
            Mission m; e.clear();
            if (!F.read(s, d, e) || !read_mission(d, m, e)) { check(false, s + ": " + e); continue; }
            ++n; ents += static_cast<int>(m.ents.size()); inst += m.inst.size();
            for (auto& t : m.tiles) if (!t.empty() && !F.has(t)) miss_t.insert(t);
            for (auto& x : m.ents) {
                ++kinds[x.type]; const std::string sp = x.p.str("Sprite"); if (!sp.empty() && !F.has(sp)) miss_s.insert(low(sp));
                for (const char* h : {"Hand1", "Armour", "Inventory", "unarmedSlot1"}) { const Prop* q = x.p.find(h); const int id = x.p.handle(h); if (id) { const Entity* y = m.at(id); (y && y->serial == (q->v[2] | (q->v[3] << 8))) ? ++okh : ++badh; } }
            }
        }
        check(n == static_cast<int>(mis.size()) && n > 20, "missoes"); check(okh > 1000 && badh * 50 < okh, "ligacoes entre entidades (indice + serie)");
        std::printf("missoes ok: %d, %zu ladrilhos colocados, %d entidades, ligacoes %d ok %d ruins; faltam %zu .til e %zu .spr\n", n, inst, ents, okh, badh, miss_t.size(), miss_s.size());
        int k = 0; for (auto& s : miss_s) if (k++ < 12) std::printf("  falta %s\n", s.c_str());
        for (auto& x : kinds) { std::printf(" %s:%d", x.first.c_str(), x.second); }
        std::printf("\n");
        n = 0; for (const std::string& s : F.list("entities/", ".ent")) { Entity x; e.clear(); if (!F.read(s, d, e) || !read_entity_file(d, x, e)) check(false, s + ": " + e); else ++n; }
        std::printf("modelos .ent ok: %d\n", n);
    }
    std::printf("test_ft: %d ok, %d falha(s)\n", good, bad);
    return bad ? 1 : 0;
}
