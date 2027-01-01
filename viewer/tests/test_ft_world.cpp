// v24: simulacao do Fallout Tactics sem janela:  test_ft_world <pasta do jogo> [mapa] [--arena N]
// Em cada mapa: carrega, confere colisao/caminho, deixa o mundo andar, o jogador anda, ataca o inimigo mais perto com cada arma,
// abre portas e baus, saqueia, morre/mata. Confere invariantes (ninguem dentro da parede, municao, HP, nada de NaN).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>

#include "../src/ft/ft_world.h"
using namespace ft;
static int ok = 0, bad = 0;
static void check(bool c, const std::string& w) { c ? ++ok : ++bad; if (!c) std::printf("  [FALHOU] %s\n", w.c_str()); }
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("uso: test_ft_world <pasta do Fallout Tactics> [mapa.mis] [--arena N]"); return 0; }
    Files F; std::string e; if (!F.open(argv[1], e)) { std::printf("%s\n", e.c_str()); return 1; }
    std::vector<std::string> maps; int arena = 0;
    for (int i = 2; i < argc; ++i) { if (std::string(argv[i]) == "--arena") arena = std::atoi(argv[++i]); else maps.push_back(argv[i]); }
    if (maps.empty()) { maps = F.list("campaigns/missions/core/", ".mis"); for (auto& s : F.list("campaigns/missions/tutorials/", ".mis")) maps.push_back(s); for (auto& s : F.list("missions/", ".mis")) maps.push_back(s); }
    World W(F); std::set<std::string> miss;
    for (const std::string& mp : maps) {
        World::Options o; o.mission = mp; o.arena_enemies = mp.rfind("missions/", 0) == 0 ? (arena ? arena : 9) : 0;
        const double t0 = now(); e.clear();
        if (!W.load(o, e)) { check(false, mp + ": " + e); continue; }
        W.god = true; const double t1 = now(); int hostile = 0, turrets = 0, armed = 0, pat = 0, loot = 0, doors = 0, lock = 0;
        for (auto& a : W.actors) { hostile += a.hostile; turrets += a.turret; armed += a.hand >= 0; pat += !a.patrol.empty(); }
        for (auto& b : W.objs) { loot += static_cast<int>(b.items.size()); doors += b.kind == Object::DOOR; lock += b.locked; }
        Actor* P = &W.actors[static_cast<std::size_t>(W.player)]; const V3 s0 = P->p; float y;
        check(W.walkable(P->p, y), mp + ": jogador nasce em lugar andavel");
        for (int i = 0; i < 90; ++i) W.update(1 / 30.f);
        // anda ate 6 pontos
        int moved = 0; float walked = 0; for (int k = 0; k < 6; ++k) { P = &W.actors[static_cast<std::size_t>(W.player)]; P->hp = P->hp_max; const V3 a = P->p; if (!W.order_move(W.player, {s0.x + std::cos(static_cast<float>(k)) * 40, s0.y, s0.z + std::sin(static_cast<float>(k)) * 40}, k % 2)) continue; for (int i = 0; i < 150 && W.actors[static_cast<std::size_t>(W.player)].ord == Actor::MOVE; ++i) W.update(1 / 30.f); const V3 b = W.actors[static_cast<std::size_t>(W.player)].p; const float d = std::hypot(b.x - a.x, b.z - a.z); walked += d; moved += d > 1; }
        check(moved > 0, mp + ": jogador anda");
        // briga: vai atras dos inimigos com cada arma do conjunto
        int k0 = W.kills; const std::size_t nw = W.actors[static_cast<std::size_t>(W.player)].inv.size(); std::set<std::string> deaths; double worst = 0, sum = 0; int fr = 0;
        for (std::size_t w = 0; w < nw && W.enemies_left() > 0; ++w) {
            Actor* p = &W.actors[static_cast<std::size_t>(W.player)]; if (w >= p->inv.size() || p->inv[w].kind != Item::WEAPON) continue;
            p->hand = static_cast<int>(w); p->mode = 0; int best = -1; float bd = 1e9f; for (auto& a : W.actors) if (a.hostile && !a.dead) { const float d = std::hypot(a.p.x - p->p.x, a.p.z - p->p.z) + std::fabs(a.p.y - p->p.y) * 3; if (d < bd) { bd = d; best = a.id; } }
            W.order_attack(W.player, best);
            for (int i = 0; i < 600; ++i) { p = &W.actors[static_cast<std::size_t>(W.player)]; p->hp = p->hp_max; if (p->ord != Actor::ATTACK && !p->busy) break; const double q = now(); W.update(1 / 30.f); const double dt = now() - q; worst = std::max(worst, dt); sum += dt; ++fr; W.sounds.clear(); }
        }
        bool nan = false, neg = false; for (auto& a : W.actors) { nan |= !(a.p.x == a.p.x) || !(a.p.y == a.p.y); neg |= a.hp < 0 || a.hp > a.hp_max; if (a.dead) deaths.insert(a.seq_name); for (auto& i : a.inv) neg |= i.count < 0 || i.loaded < 0; }
        check(!nan && !neg, mp + ": estado coerente");
        // baus e portas
        int used = 0, tried = 0; for (std::size_t i = 0; i < W.objs.size() && tried < 4; ++i) if ((W.objs[i].kind == Object::CONTAINER || W.objs[i].kind == Object::DOOR) && !W.objs[i].locked) { ++tried; Actor& p = W.actors[static_cast<std::size_t>(W.player)]; p.busy = p.fallen = false; W.order_use(W.player, static_cast<int>(i)); const bool was = W.objs[i].open; for (int n = 0; n < 1500 && W.actors[static_cast<std::size_t>(W.player)].ord == Actor::USE; ++n) { W.actors[static_cast<std::size_t>(W.player)].hp = 80; W.update(1 / 30.f); } used += W.objs[i].open != was || W.objs[i].open; }
        for (auto& s : W.missing) miss.insert(low(s));
        std::string ds; for (auto& s : deaths) ds += s + " ";
        std::printf("%-46s %5.2fs nos %6zu lad %6zu | atores %3zu hostis %3d torres %d armados %3d patrulha %3d | itens %3d portas %d (%d tranc) | andou %.0f matou %d usou %d/%d | upd %.2f ms max %.1f | %s\n", mp.substr(mp.find('/') + 1).c_str(), t1 - t0, W.nav_nodes(), W.mis.inst.size(), W.actors.size(), hostile, turrets, armed, pat, loot, doors, lock, walked, W.kills - k0, used, tried, fr ? sum / fr * 1000 : 0, worst * 1000, ds.c_str());
        std::fflush(stdout); W.log.clear(); W.sounds.clear();
    }
    std::printf("faltam na pasta: %zu; test_ft_world: %d ok, %d falha(s)\n", miss.size(), ok, bad);
    return bad ? 1 : 0;
}
