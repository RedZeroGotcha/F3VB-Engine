// v24.3: sons de ambiente e musica que cada missao do Tactics traz (<ambientSound>, MX_ENV_*) e os objetivos da missao 11 na ordem certa
#include <cstdio>
#include "../src/ft/ft_campaign.h"
using namespace ft;
int main(int argc, char** argv) {
    Files f; std::string e; if (argc < 2 || !f.open(argv[1], e)) { std::printf("sem a pasta do Tactics\n"); return 2; } int bad = 0, maps = 0, amb = 0, mus = 0, files = 0, miss = 0, nozone = 0; const auto low = [](std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
    for (const std::string& m : f.list("campaigns/missions/", ".mis")) { Bytes b; Script s; if (!f.read(m, b, e) || !read_script(b, s, e)) { ++bad; continue; } ++maps; amb += static_cast<int>(s.ambient.size()); mus += !s.music.empty(); for (const Ambient& a : s.ambient) { for (const std::string& w : a.files) { ++files; if (!f.has(low(w))) { ++miss; if (miss < 6) std::printf("  falta %s em %s\n", w.c_str(), m.c_str()); } } if (!a.placed && !a.zone.empty() && !s.zone(a.zone)) { ++nozone; std::printf("  (dado do jogo) zona %s nao existe em %s\n", a.zone.c_str(), m.c_str()); } } }
    std::printf("%d missoes, %d sons de ambiente (%d arquivos, %d que o jogo nao tem), %d com musica propria\n", maps, amb, files, miss, mus); if (amb < 500 || mus < 24) { ++bad; std::printf("FALHA sons de ambiente\n"); }
    Campaign k; k.open(f, e); World lab(f); Actor hero; lab.make_recruit(k.heroes[0], hero, e); lab.starting_kit(hero); k.begin(hero, 0); CampaignState cs = k.st; World W(f); W.camp = &cs; World::Options o; o.mission = "campaigns/missions/core/mission11.mis"; o.seed = 3; o.squad = k.squad; o.peaceful = true;
    if (!W.load(o, e)) { std::printf("FALHA missao 11: %s\n", e.c_str()); return 1; } for (float t = 0; t < 5; t += 0.05f) W.update(0.05f); const int inv = W.script.team("Invaders");
    for (int r = 0; r < 3; ++r) { for (Actor& a : W.actors) if (!a.player && !a.dead && (r == 0 ? a.tag == "SM_South2" : !a.off && (a.hostile || a.team == inv))) W.kill(a.id, ""); for (float t = 0; t < 15; t += 0.05f) W.update(0.05f); }
    int done = 0; for (const auto& q : W.dir->objectives) done += q.done; std::printf("missao 11: %d de %zu objetivos (o ultimo ataque do sul antes do comandante)\n", done, W.dir->objectives.size()); if (done < 3) { ++bad; std::printf("FALHA objetivos da missao 11\n"); }
    std::printf("test_ft_ambient: %s\n", bad ? "FALHAS" : "tudo ok"); return bad != 0;
}
