// v22.3: le TODOS os efeitos .veg da demo (parse_veg precisa consumir cada arquivo) e simula os efeitos dos mapas: o fogo do carro
// (FX_FireExtraLarge_01) tem que ter chamas aditivas e fumaca depois de 3 s. uso: test_vfx <pasta da demo>
#include "map_build.h"
#include "vfs.h"
#include "vfx.h"
#include <cstdio>
using namespace f3v;
int main(int argc, char** argv) {
    if (argc < 2) return 2;
    Vfs v; std::string err;
    if (!v.open_demo(argv[1], err)) { std::printf("demo: %s\n", err.c_str()); return 2; }
    int fails = 0, n = 0, eff = 0;
    for (const ResEntry* e : v.list(RT_VEG)) {
        std::vector<std::uint8_t> d; VfxFile f;
        if (!v.read(*e, d, err) || !parse_veg(d.data(), d.size(), f, err)) { std::printf("FALHA %s: %s\n", e->name.c_str(), err.c_str()); ++fails; continue; }
        ++n; eff += static_cast<int>(f.effects.size());
    }
    std::printf("%d arquivos .veg lidos, %d efeitos\n", n, eff);
    if (n < 100) { std::printf("FALHA: esperava >= 100 arquivos\n"); ++fails; }
    VfxSystem s;
    s.set_loader([&](const std::string& nm, std::vector<std::uint8_t>& d) { const ResEntry* e = v.find(nm, RT_VEG); return e && v.read(*e, d, err); });
    const int id = s.start("FX_FireExtraLarge_01.veg", 51, 0, 92, 0, true);
    if (!id) { std::printf("FALHA: fogo nao comecou (%s)\n", s.last_error.c_str()); return 1; }
    for (int i = 0; i < 180; ++i) s.update(1.f / 60, 51, 92);
    const float r[3] = {1, 0, 0}, u[3] = {0, 1, 0};
    std::vector<VfxBatch> b; s.build(r, u, b);
    std::size_t add = 0, blend = 0, sub = 0;
    for (const VfxBatch& x : b) { const std::size_t q = x.v.size() / 54; if (x.phase == VFX_ADD) add += q; else if (x.phase == VFX_BLEND) blend += q; else if (x.phase == VFX_REVSUB) sub += q;
        std::printf("  lote %-12s fase %d: %zu quads\n", x.texture.c_str(), x.phase, q); }
    std::printf("fogo extra grande depois de 3 s: %zu particulas | aditivo %zu, translucido %zu, decalque %zu\n", s.particles(), add, blend, sub);
    if (add < 20 || blend < 5 || sub < 1) { std::printf("FALHA: faltam chamas/fumaca/marca\n"); ++fails; }
    for (int i = 0; i < 600; ++i) s.update(1.f / 60, 51, 92);
    if (s.groups() != 1 || s.particles() > 2000) { std::printf("FALHA: o fogo em laco deveria seguir vivo e limitado (%zu grupos, %zu particulas)\n", s.groups(), s.particles()); ++fails; }
    MapData m; build_map(v, "00_03_Tutorial_Junktown", m, err, nullptr);
    int ok = 0; for (const MapEffect& e : m.effects) if (s.start(e.effect, e.pos[0], e.pos[1], e.pos[2], e.yaw, true)) ++ok;
    std::printf("Junktown: %d de %zu efeitos do mapa comecam\n", ok, m.effects.size());
    if (ok != static_cast<int>(m.effects.size())) ++fails;
    std::printf(fails ? "FALHA (%d)\n" : "tudo ok\n", fails);
    return fails ? 1 : 0;
}
