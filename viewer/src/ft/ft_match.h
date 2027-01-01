// v24.3: partida em rede do Fallout Tactics: lados, regras (Skirmish, Assault, Capture the Flag, Scavenger), placar e fim. Codigo NOSSO.
// Dos arquivos do jogo: os 12 mapas de missions/, os pontos de nascer por time (SpawnTeam/SpawnGeneric), as bandeiras (CaptureItem), os itens
// marcados (MP_Item), os gatilhos "MP - ...", os 39 personagens de tables/mplayer.txt (.chr) e os padroes de core/bos.cfg ({net.*}).
// Do BOS.exe/manual nao saiu: quanto vale cada personagem em pontos (HIPOTESE: ver char_points).
#pragma once
#include <string>
#include <vector>

namespace ft {
class World; class Files; struct Actor;

struct MatchRules {
    enum Type { SKIRMISH, ASSAULT, CTF, SCAVENGER } type = SKIRMISH; std::string map;
    int points = 3, time = 900, respawn_delay = 10, turn = 0, turn_time = 20, max_members = 6, game_points = 10000;      // bos.cfg: pointsLimit 3, gameTimeLimit 900, turnTimeLimit 20, maxSquadMembers 6, gamePoints 10000
    bool respawn = false, friendly_fire = true, night = false, teams = false;      // teams: no Skirmish, times em vez de todos contra todos
};
struct Side { int id = 0, team = 0; std::string name; std::vector<std::string> squad; std::vector<int> actors; int frags = 0, deaths = 0, score = 0; float respawn_t = -1; bool gone = false, ready = false; };
struct MatchMap { std::string file, title, desc; int type = 0; };

const char* match_type_name(int type);
std::vector<MatchMap> match_maps(Files& f);                          // os mapas de missions/<tipo>/
std::vector<std::string> match_roster(Files& f);                     // os .chr de tables/mplayer.txt
int char_points(const Actor& a);

class Match {
public:
    Match(World& w, const MatchRules& r, std::vector<Side> s);
    MatchRules rules; std::vector<Side> sides; float left = 0;       // tempo que falta
    std::string over;                                                // "" enquanto joga; depois a frase em ingles
    int win_team = 0;
    bool authority = true;                                           // so quem hospeda decide
    bool place_all(std::string& err);                                // poe os esquadroes nos pontos de nascer do mapa
    void update(float dt); void killed(int actor, int by); void quit(int side);
    Side* side(int id); int team_score(int team) const; int alive(int side) const; std::vector<int> teams() const; std::string team_name(int t) const;
    struct Flag { int obj = -1, team = 0, carrier = -1; float home[3] = {0}; bool at_home = true; float t = 0; }; std::vector<Flag> flags;
    int items_of(int side) const;
private:
    World& w_; bool spawn(Side& s, bool first, std::string& err); void finish(int team, const std::string& why); float tick_ = 0;
    struct Point { float p[3]; int team; }; std::vector<Point> pts_;
};
}  // namespace ft
