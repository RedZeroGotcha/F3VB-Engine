// v22.3: o ragdoll de cada NPC humano da demo (Armstrong, insurgentes com e sem arma, mulheres) cai e ASSENTA em chao plano:
// em ate 4 s todos os corpos abaixo de 0,7 m, dormindo, sem andar sozinho (bug do v22.2: corpos voando/quicando).
//   test_ragdoll <pasta da demo>
#include <algorithm>
#include <cstdio>
#include "actor.h"
#include "actor_ragdoll.h"
#include "vfs.h"
#include "ground.h"
#include "map_build.h"
#include <cmath>
using namespace f3v;
int main(int argc, char** argv) {
    if (argc < 2) { std::printf("uso: test_ragdoll <pasta da demo>\n"); return 2; }
    Vfs v; std::string err;
    if (!v.open_demo(argv[1], err)) { std::printf("%s\n", err.c_str()); return 1; }
    int fail = 0;
    for (const char* proto : {"Critters00_TMCpl_Armstrong.CRT", "Critters00_TMCommunist_Insurgent.CRT", "Critters00_TMCommunist_Insurgent_Shiv.CRT",
                              "Critters00_TMCommunist_Insugent_Gun.CRT", "Critters00_TMCommunist_Insurgent_F1.CRT", "Critters00_TMVault_Dweller_F_B.CRT", "Critters00_TMFrank.CRT"}) {
        for (int anim : {AN_ATTACK, AN_IDLE, AN_WALK}) {
            MapEntity e; e.kind = "CRT"; e.prototype = proto; Actor a; ActorBuildOptions o;
            if (!build_actor(v, e, a, err, o)) { std::printf("[FALHA] %s: %s\n", proto, err.c_str()); ++fail; break; }
            a.yaw = 0.7f; a.play(anim, 0, false); a.animate(0.3f);
            ActorRagdoll R; const float push[3] = {1, 0, 0.3f};
            if (!ragdoll_start(a, R, push, 3.5f)) { std::printf("[FALHA] %s sem ragdoll: %s\n", proto, R.why.c_str()); ++fail; break; }
            double t = 0; float top = 0;
            for (int f = 0; f < 240; ++f) { t += 1.0 / 60; ragdoll_update(a, R, t, [](float, float, float) { return 0.f; }); }
            for (int i = 0; i < R.r.nb; ++i) top = std::max(top, R.r.b[i].x.y);
            const float px = R.r.b[0].x.x, pz = R.r.b[0].x.z;
            const bool ok = R.active && R.r.asleep && top < 0.7f;
            std::printf("%s %s anim %d: mais alto %.2f m, dormindo %d, pelve em (%.2f, %.2f)\n", ok ? "[ok]   " : "[FALHA]", proto, anim, top, R.r.asleep ? 1 : 0, px, pz);
            if (!ok) ++fail;
        }
    }
    {   // v22.4: junto das paredes do Junktown (print do autor: a insurgente morta "pendurada" na parede da porta do predio de tijolo).
        // O chao do ragdoll e procurado como no jogo (a partir do nivel onde o personagem estava); nenhum corpo pode subir mais que 0,7 m.
        MapData m; build_map(v, "00_03_Tutorial_Junktown", m, err, nullptr);
        Ground g; g.use_col = true; g.build(m);
        int tested = 0, bad = 0;
        for (float x = 20; x < 180 && tested < 250; x += 1.3f) for (float z = 20; z < 300 && tested < 250; z += 2.1f) {
            float y0; if (g.blocked(x, z) || !g.top(x, z, y0)) continue;
            float wx = 0, wz = 0; bool near = false;                                   // parede a menos de 1,5 unidade
            for (int k = 0; k < 8 && !near; ++k) { const float an = k * 0.785f, dx = std::sin(an) * 1.5f, dz = std::cos(an) * 1.5f; if (g.blocked(x + dx, z + dz)) { near = true; wx = dx; wz = dz; } }
            if (!near) continue;
            MapEntity e; e.kind = "CRT"; e.prototype = "Critters00_TMCommunist_Insugent_Gun.CRT"; Actor a; ActorBuildOptions o;
            if (!build_actor(v, e, a, err, o)) break;
            a.pos[0] = x; a.pos[1] = y0; a.pos[2] = z; a.yaw = std::atan2(wx, wz); a.play(AN_ATTACK, 0, false); a.animate(0.3f);
            ActorRagdoll R; const float push[3] = {wx, 0, wz};
            if (!ragdoll_start(a, R, push, 3.5f)) continue;
            ++tested;
            double t = 0;
            auto gr = [&](float gx, float gz, float) { float y; return g.height(gx, gz, y0 + 0.8f - Ground::kStepUp, y) ? y : y0; };
            for (int f = 0; f < 300; ++f) { t += 1.0 / 60; ragdoll_update(a, R, t, gr); }
            // flutuando = ate o corpo MAIS BAIXO (em relacao ao chao embaixo dele) esta longe do chao: membros pendurados na beira de um degrau nao contam
            float top = 1e9f; for (int i = 0; i < R.r.nb; ++i) { const float bx = R.r.b[i].x.x / R.k, bz = R.r.b[i].x.z / R.k; top = std::min(top, R.r.b[i].x.y / R.k - gr(bx, bz, 0)); }
            if (top * R.k > 0.7f) { ++bad; if (bad < 4) { std::printf("[FALHA] parede em (%.1f, %.1f) y0 %.2f: corpo %.2f m acima do chao embaixo dele | idade %.1f dormindo %d\n", x, z, y0, top * R.k, R.r.age, R.r.asleep ? 1 : 0);
                for (int i = 0; i < R.r.nb; ++i) { const float bx = R.r.b[i].x.x / R.k, bz = R.r.b[i].x.z / R.k; std::printf("    corpo %d (%.2f, %.2f, %.2f) chao %.2f\n", i, bx, R.r.b[i].x.y / R.k, bz, gr(bx, bz, 0)); } } }
        }
        std::printf("junto das paredes: %d quedas, %d com corpo flutuando mais de 0,7 m acima do chao\n", tested, bad);
        if (bad) ++fail;
    }
    std::printf(fail ? "%d FALHA(S)\n" : "tudo ok\n", fail);
    return fail ? 1 : 0;
}
