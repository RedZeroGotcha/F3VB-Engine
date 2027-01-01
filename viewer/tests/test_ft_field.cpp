// v24.3: veiculos, IA e habilidades de campo, com os arquivos do Tactics. Uso: test_ft_field <pasta do Tactics>
#include <cstdio>
#include <cmath>
#include "../src/ft/ft_world.h"
using namespace ft;
static int bad = 0; static void ok(bool c, const char* t, double v = 0) { std::printf("%s %s (%.2f)\n", c ? "ok  " : "FALHA", t, v); if (!c) ++bad; }
static void run(World& w, float s) { for (float t = 0; t < s; t += 1 / 30.f) { w.update(1 / 30.f); w.sounds.clear(); } }
int main(int argc, char** argv) {
    if (argc < 2) { std::puts("uso: test_ft_field <pasta do Tactics>"); return 2; }
    Files f; std::string e; if (!f.open(argv[1], e)) { std::puts(e.c_str()); return 2; }
    struct C { const char* mis; float dist; } cars[] = {{"campaigns/missions/core/mission04.mis", 60}, {"campaigns/missions/core/mission08.mis", 80}, {"campaigns/missions/core/mission09.mis", 60}, {"campaigns/missions/core/mission10.mis", 60}, {"campaigns/missions/core/mission19.mis", 0}, {"campaigns/missions/core/mission24.mis", 0}};
    for (const C& c : cars) {
        World w(f); World::Options o; o.mission = c.mis; o.story = false; if (!w.load(o, e)) { ok(false, e.c_str()); continue; }
        int v = -1; for (const Actor& a : w.actors) if (a.vehicle && !a.dead) v = a.id; std::printf("-- %s\n", c.mis); if (v < 0) { ok(false, "tem veiculo"); continue; }
        Actor& V = w.actors[static_cast<std::size_t>(v)]; ok(V.dv.ac > 0 && V.dv.dt[0] > 0 && V.dv.res[0] > 0, "AC, DT e DR do arquivo", V.dv.ac); w.god = false;
        const int p = w.player; w.actors[static_cast<std::size_t>(p)].p = {V.p.x + V.bx * 0.5f + 3, V.p.y, V.p.z}; for (Actor& a : w.actors) if (a.npc && !a.vehicle) a.off = true;      // campo vazio: so a mecanica
        w.actors[static_cast<std::size_t>(p)].riding = v; V.riders.push_back(p); V.player = true; V.npc = false; if (V.vmax <= 0) { V.hp = V.hp_max / 3; Actor& P = w.actors[static_cast<std::size_t>(p)]; Item kit; w.item_model("entities/items/enhancers/toolkit.ent", kit); kit.count = 20; P.inv.push_back(kit); P.sk.v[SK_REPAIR] = 200; for (int i = 0; i < 40 && V.vmax <= 0; ++i) { P.ap = 20; w.repair(p, v); } ok(V.vmax > 0, "quebrado: consertar faz andar", V.hp); }
        const V3 from = V.p; bool go = false; float best = 0; for (int k = 0; k < 16 && !go; ++k) { const float q = static_cast<float>(k) * 0.3927f; for (float L : {90.f, 50.f, 30.f}) { V3 to{from.x + std::cos(q) * L, from.y, from.z + std::sin(q) * L}; if (w.order_move(p, to, true)) { run(w, 14); best = std::max(best, std::hypot(V.p.x - from.x, V.p.z - from.z)); if (best > 20) { go = true; break; } } } } ok(best > (c.dist > 0 ? 20 : 4), "anda", best);
        // atirar de dentro
        for (Actor& a : w.actors) if (a.npc && !a.vehicle && !a.born_dead && !a.turret && a.off) { float y; bool put = false; for (int k = 0; k < 48 && !put; ++k) { const float q = static_cast<float>(k) * 0.524f, R = 22 + static_cast<float>(k / 12) * 6; V3 t{V.p.x + std::cos(q) * R, V.p.y + 1, V.p.z + std::sin(q) * R}; if (w.walkable(t, y) && std::fabs(y - V.p.y) < 6 && w.sees(V, {t.x, y, t.z}, 9)) { a.p = {t.x, y, t.z}; put = true; } } if (!put) continue; a.off = false; a.angry = true; a.hp = a.hp_max = 400; a.nature = "Dummy"; w.refresh_sides();
            Actor& P = w.actors[static_cast<std::size_t>(p)]; if (!V.turret_spr) { Item g; w.item_model("entities/weapons/rifles/ak47rifle.ent", g); if (!g.w) w.item_model("entities/weapons/smg/mp5sub.ent", g); g.loaded = 30; P.inv.push_back(g); P.hand = static_cast<int>(P.inv.size()) - 1; P.sk.v[SK_SMALL] = 150; } else P.sk.v[SK_BIG] = 150; for (int k = 0; k < 40 && a.hp == a.hp_max; ++k) { P.ap = P.ap_max; w.order_attack(p, a.id); run(w, 0.5f); }  std::printf("     alvo %s id %d hp %d de %d morto %d\n", a.title.c_str(), a.id, a.hp, a.hp_max, a.dead); ok(a.hp < a.hp_max, V.turret_spr ? "canhao do tanque acerta" : "passageiro atira de dentro", a.hp_max - a.hp);
            a.nature = "Aggressor"; a.off = true; break; }
        V.hp = 1; w.kill(v, "explode"); run(w, 1); ok(V.dead && w.actors[static_cast<std::size_t>(p)].riding < 0, "destruido: todos saem", w.actors[static_cast<std::size_t>(p)].hp);
    }
    {   // IA: ferido se cura; troca de arma; conserto; saque
        World w(f); World::Options o; o.mission = "campaigns/missions/core/mission02.mis"; o.story = false; if (!w.load(o, e)) { ok(false, e.c_str()); return 1; } w.god = true; std::puts("-- IA");
        const int p = w.player; int k = -1; for (const Actor& a : w.actors) if (a.npc && a.hostile && !a.turret && !a.born_dead && !a.vehicle && a.spr->seq("StandWalk")) { k = a.id; break; } if (k < 0) { ok(false, "sem inimigo"); return 1; }
        for (Actor& a : w.actors) if (a.npc && a.id != k) a.off = true; Actor& a = w.actors[static_cast<std::size_t>(k)]; float y; V3 at = w.actors[static_cast<std::size_t>(p)].p; for (int q = 0; q < 24; ++q) { V3 t{at.x + std::cos(q * 0.26f) * 30, at.y + 1, at.z + std::sin(q * 0.26f) * 30}; if (w.walkable(t, y) && w.sees(w.actors[static_cast<std::size_t>(p)], {t.x, y, t.z}, 9)) { a.p = {t.x, y, t.z}; break; } }
        Item st; w.item_model("entities/items/drugs/stimpack.ent", st); st.count = 3; a.inv.push_back(st); a.angry = true; a.sleeping = false; w.refresh_sides(); a.hp_max = 100; a.hp = 20; std::printf("     %s %s %s aggr %d phys %s d %.1f\n", a.title.c_str(), a.nature.c_str(), a.sprite_name.c_str(), a.aggression, w.phys_of(a).c_str(), std::hypot(a.p.x - at.x, a.p.z - at.z)); run(w, 12); std::printf("     foe %d ord %d hp %d\n", a.foe, a.ord, a.hp); int left = 0; for (const Item& i : a.inv) if (i.key == st.key) left += i.count; ok(left < 3, "ferido usa o estimulante", left);
        Item gr; w.item_model("entities/weapons/grenades/fraggrenade.ent", gr); gr.count = 5; a.inv.push_back(gr); a.hp = a.hp_max = 500; a.dead = false; bool thrown = false; for (int s = 0; s < 1500 && !thrown; ++s) { w.update(1 / 30.f); w.sounds.clear(); if (a.hand >= 0 && a.inv[static_cast<std::size_t>(a.hand)].key == gr.key && a.shots) thrown = true; } ok(thrown, "joga granada");
    }
    {   // habilidades
        std::puts("-- habilidades"); World w(f); World::Options o; o.mission = "campaigns/missions/core/mission01.mis"; o.story = false; if (!w.load(o, e)) return 1; Actor& P = w.actors[static_cast<std::size_t>(w.player)]; P.special[ST_] = 4; WMode m; m.range = 100; m.thrown = true; const float r0 = w.throw_range(P, m); P.build.perk[PK_HEAVEHO] = 1; ok(w.throw_range(P, m) == r0 + 24, "Heave Ho!", w.throw_range(P, m)); P.build.perk[PK_BRUTISH] = 1; P.refresh(); ok(P.dv.hp_level == 3 + P.special[EN_] / 2, "Brutish Hulk", P.dv.hp_level);
        for (int s = 0; s < 2; ++s) { P.build.perk[PK_SILENTRUN] = static_cast<std::uint8_t>(s); P.sneak = true; float mv = 0; const V3 q = P.p; for (int t = 0; t < 40; ++t) { w.walk_dir(P.id, 1, static_cast<float>(t % 2), true, 1 / 30.f); w.update(1 / 30.f); w.sounds.clear(); mv = std::hypot(P.p.x - q.x, P.p.z - q.z); } ok(P.sneak == (s == 1), s ? "Silent Running mantem o Sneak" : "correr acaba com o Sneak", mv); }
        w.night = true; float mx = 0, mn = 1; for (int x = w.mis.lo[0]; x < w.mis.hi[0]; x += 12) for (int z = w.mis.lo[2]; z < w.mis.hi[2]; z += 12) { const float d = w.darkness({static_cast<float>(x), P.p.y, static_cast<float>(z)}); mx = std::max(mx, d); mn = std::min(mn, d); } ok(mx > 0.9f, "escuro longe das luzes", mx); std::printf("     mais claro %.2f\n", mn);
        P.build.perk[PK_FRUIT] = 1; P.hp_max = 60; P.hp = 10; Item fr; w.item_model("entities/items/food/fruitfood.ent", fr); P.inv.push_back(fr); P.ap = P.ap_max; w.use_item(P.id, static_cast<int>(P.inv.size()) - 1); ok(P.hp >= 22, "Way of the Fruit", P.hp);
    }
    std::printf(bad ? "%d FALHAS\n" : "tudo ok\n", bad); return bad ? 1 : 0;
}
