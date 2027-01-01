// v24.2: salvar e carregar no meio da missao. Em cada missao: joga 12 s com briga, salva, carrega num mundo NOVO, compara e joga mais 6 s.
// Uso: test_ft_save <pasta do Tactics> [parte do nome]
#include <cstdio>

#include "../src/ft/ft_campaign.h"
using namespace ft;
static void run(World& W, float s) { for (float t = 0; t < s; t += 0.05f) { W.update(0.05f); while (!W.dir->ui.empty()) { const UiEv u = W.dir->ui.front(); W.dir->ui.pop_front(); if (u.blocking) W.dir->close(u.id); } W.sounds.clear(); W.texts.clear(); W.log.clear(); } }
int main(int c, char** v) {
    if (c < 2) { std::printf("uso: test_ft_save <pasta do Fallout Tactics> [missao]\n"); return 2; }
    Files f; std::string e; if (!f.open(v[1], e)) { std::printf("%s\n", e.c_str()); return 2; } int ok = 0, bad = 0;
    for (const std::string& m : f.list("campaigns/missions/core/", ".mis")) {
        if (c > 2 && m.find(v[2]) == std::string::npos) continue; CampaignState cs; World A(f); A.camp = &cs; World::Options o; o.mission = m; o.seed = 3; if (!A.load(o, e)) { std::printf("%s: %s\n", m.c_str(), e.c_str()); ++bad; continue; }
        run(A, 2); int n = 0; for (Actor& a : A.actors) if (a.hostile && !a.dead && n < 3) { A.kill(a.id, ""); ++n; } for (Actor& a : A.actors) if (a.hostile && !a.dead && !A.squad.empty()) { A.order_attack(A.squad[0], a.id); break; } run(A, 10);
        const std::string s = A.snapshot(); std::vector<Actor> party; for (int i : A.squad) party.push_back(A.actors[static_cast<std::size_t>(i)]);
        CampaignState c2 = cs; World B(f); B.camp = &c2; if (!B.load(o, e) || !B.restore(s, party, e)) { std::printf("%s: carregar: %s\n", m.c_str(), e.c_str()); ++bad; continue; }
        int dif = 0; for (std::size_t i = 0; i < A.actors.size() && i < B.actors.size(); ++i) { const Actor &x = A.actors[i], &y = B.actors[i]; dif += x.hp != y.hp || x.dead != y.dead || x.inv.size() != y.inv.size() || std::abs(x.p.x - y.p.x) > 0.1f || x.crip != y.crip; } dif += A.actors.size() != B.actors.size() || A.objs.size() != B.objs.size() || A.squad != B.squad;
        run(B, 6); if (dif) { ++bad; std::printf("%s: %d diferenca(s) depois de carregar\n", m.c_str(), dif); } else ++ok;
    }
    std::printf("test_ft_save: %d ok, %d falha(s)\n", ok, bad); return bad ? 1 : 0;
}
