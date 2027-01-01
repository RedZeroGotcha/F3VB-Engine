// v24.1: cache de texturas em disco, simplificador de malha (LOD) e empacotamento dos ossos para a placa. Sem janela.
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include "../src/gfx/gfx_internal.h"
#include "../src/meshlod.h"
#include "../src/texcache.h"
#include "../src/texcomp.h"
using namespace f3v;
static int ok = 0, bad = 0;
static void check(bool c, const char* w) { c ? ++ok : ++bad; if (!c) std::printf("  [FALHOU] %s\n", w); }
int main() {
    namespace fs = std::filesystem; const fs::path d = fs::temp_directory_path() / "f3vb_teste_cache"; fs::remove_all(d);
    Image im; im.w = 64; im.h = 32; im.rgba.resize(64 * 32 * 4); for (std::size_t i = 0; i < im.rgba.size(); ++i) im.rgba[i] = static_cast<std::uint8_t>(i * 37 + i / 91);
    const int codec = static_cast<int>(TexCodec::ASTC4x4); std::vector<TexLevel> lv(2), r; for (int k = 0; k < 2; ++k) { lv[k].w = 64 >> k; lv[k].h = 32 >> k; encode_texture(TexCodec::ASTC4x4, im, lv[k].data); }
    texcache_open(d.string()); const auto key = texcache_key(im, codec); check(!texcache_get(key, codec, r), "cache vazio nao acha"); texcache_put(key, codec, lv); texcache_put(key + 1, codec, lv);
    check(texcache_get(key, codec, r) && r.size() == 2 && r[0].data == lv[0].data && r[1].w == 32, "le o que gravou");
    texcache_open(d.string()); check(texcache_stats().entries == 2 && texcache_get(key, codec, r) && r[1].data == lv[1].data, "reabre com 2 texturas"); check(!texcache_get(key, 1, r), "codec diferente nao serve");
    im.rgba[5] ^= 1; check(texcache_key(im, codec) != key, "um byte muda a chave");
    const fs::path f = d / "textures.f3tc"; const auto full = fs::file_size(f); fs::resize_file(f, full - 100); texcache_open(d.string()); check(texcache_stats().entries == 1 && fs::file_size(f) == full / 2, "registro cortado sai do arquivo"); check(texcache_get(key, codec, r), "o registro inteiro continua valendo");
    texcache_put(key + 1, codec, lv); texcache_open(d.string()); check(texcache_stats().entries == 2, "grava de novo depois do corte");
    { std::FILE* h = std::fopen(f.string().c_str(), "r+b"); std::fseek(h, 200, SEEK_SET); std::fputc(0x5A, h); std::fputc(0xA5, h); std::fclose(h); texcache_open(d.string()); check(!texcache_get(key, codec, r) && texcache_stats().bad == 1, "dado trocado e descartado"); }
    texcache_open(""); check(!texcache_get(key, codec, r), "desligado"); fs::remove_all(d);
    // esfera com costura (coluna repetida, UV diferente)
    std::vector<float> p; std::vector<std::uint32_t> ix; const int U = 32, V = 16;
    for (int v = 0; v <= V; ++v) for (int u = 0; u <= U; ++u) { const double a = (u % U) * 6.283185307 / U, b = v * 3.14159265 / V; const bool pole = v == 0 || v == V; p.insert(p.end(), {pole ? 0.f : static_cast<float>(std::sin(b) * std::cos(a)), static_cast<float>(v == 0 ? 1.0 : v == V ? -1.0 : std::cos(b)), pole ? 0.f : static_cast<float>(std::sin(b) * std::sin(a))}); }
    for (int v = 0; v < V; ++v) for (int u = 0; u < U; ++u) { const std::uint32_t a = v * (U + 1) + u, b = a + 1, c = a + U + 1, e = c + 1; if (v) ix.insert(ix.end(), {a, b, e}); if (v < V - 1) ix.insert(ix.end(), {a, e, c}); }
    const std::size_t n0 = ix.size() / 3;
    for (std::size_t target : {n0 / 2, n0 / 4}) {
        const auto o = simplify_mesh(p, ix, target); check(o.size() / 3 <= target + target / 10, "chega perto do alvo mesmo com costura");
        std::map<std::array<float, 3>, int> id; std::map<std::pair<int, int>, int> ed; double vol = 0; auto P = [&](std::uint32_t v) { return std::array<float, 3>{p[v * 3], p[v * 3 + 1], p[v * 3 + 2]}; };
        for (std::size_t t = 0; t < o.size(); t += 3) { int q[3]; for (int k = 0; k < 3; ++k) q[k] = id.emplace(P(o[t + k]), static_cast<int>(id.size())).first->second; for (int k = 0; k < 3; ++k) ++ed[{q[k], q[(k + 1) % 3]}]; const auto a = P(o[t]), b = P(o[t + 1]), c = P(o[t + 2]); vol += (a[0] * (b[1] * c[2] - b[2] * c[1]) + a[1] * (b[2] * c[0] - b[0] * c[2]) + a[2] * (b[0] * c[1] - b[1] * c[0])) / 6.0; }
        bool closed = true; for (auto& [e, n] : ed) closed &= n == 1 && ed.count({e.second, e.first}); check(closed, "continua fechada (sem buraco nem triangulo virado)"); check(std::fabs(std::fabs(vol) - 4.18) < 0.5, "o volume se mantem");
        std::printf("  esfera: %zu -> %zu triangulos (alvo %zu), volume %.3f\n", n0, o.size() / 3, target, std::fabs(vol));
    }
    check(simplify_mesh(p, ix, n0) == ix, "alvo maior nao mexe");
    std::printf("test_engine_v241: %d ok, %d falha(s)\n", ok, bad); return bad ? 1 : 0;
}
