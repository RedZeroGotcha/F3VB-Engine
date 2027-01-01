// v24.1: a "historia" de cada missao do Fallout Tactics: times e quem gosta de quem, grupos, zonas, falas, objetivos e gatilhos.
// Codigo NOSSO. Formato medido nos 107 .mis (1.315 gatilhos lidos, 0 erros); o sentido de cada condicao/acao vem do EDITOR_README.txt que
// acompanha o jogo e da leitura das proprias missoes (docs/specs/fallout_tactics.md).
//   Script    o que esta no arquivo (so dados)
//   Director  roda os gatilhos em cima do World; o que e de tela (falas, textos, filme, fim) sai em ui e o jogo (ou o teste) responde
#pragma once
#include <deque>
#include <functional>
#include <iosfwd>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "ft_data.h"

namespace ft {

class World;

struct Zone { std::string name; float lo[3] = {0}, hi[3] = {0}; bool has(float x, float y, float z) const { return x >= lo[0] && x <= hi[0] && z >= lo[2] && z <= hi[2] && y >= lo[1] - 3 && y <= hi[1] + 3; } };
struct Speech { std::string name, event; bool window = false;      // v24.2: event = o "Speech Event" que a fala dispara (texto no fim do no; antes era lido como numero e as falas depois dele se perdiam)
    struct Line { std::string key, event; }; std::vector<Line> lines; };
struct MapMark { int x = 0, y = 0; std::string key; int kind = 0, radius = 0; };
struct Cmp { int op = 2, lo = 0, hi = 0; bool ok(int v) const { return op == 1 ? v > lo : op == 2 ? v >= lo && v <= hi : v < lo; } };     // 0 menos que, 1 mais que, 2 igual; sem o campo = igual a 0 (deduzido de 408 usos nas missoes: ver spec)
struct Trigger {
    std::string name; bool repeat = false;
    struct Step { std::string kind; Esh p; };
    std::vector<Step> actions, conds;
};
// v24.3: <ambientSound>: o que toca de fundo em cada zona da missao. Formato descoberto na v24.3 (docs/FORMATOS_TACTICS.md)
struct Ambient { std::string name, zone; std::vector<std::string> files, except; bool placed = false, loop = false, timed = false, day = false; float p[3] = {0}; int near_m = 5, far_m = 25, volume = 100, wait_lo = 0, wait_hi = 0; float var_vol = 0, var_pitch = 0; };
struct Script {
    std::vector<Ambient> ambient; std::string music; std::vector<std::string> stings;      // MX_ENV_DES e as pecas curtas MX_ENV_DES_SS1...
    std::vector<std::string> players, teams;                       // Player Index -> nome; time -> nome (0 = "No Team")
    std::vector<int> team_of, control;                             // por Player Index: time; 0 cenario, 1 computador, 2 pessoa
    std::vector<std::vector<int>> align;                           // [a][b]: -10 inimigo .. 10 amigo (o que a acha de b)
    std::vector<Zone> zones; std::vector<Speech> speech; std::vector<MapMark> marks; std::vector<Trigger> triggers;
    std::string speech_file; Zar minimap;
    const Zone* zone(const std::string& n) const;
    const Speech* node(const std::string& n) const;
    int team(const std::string& n) const;                          // -1 = nao tem
};
bool read_script(const Bytes& mis_file, Script& s, std::string& err);

// variaveis que passam de uma missao para a outra, e o que a missao mudou no mapa-mundi
struct CampaignState {
    std::map<std::string, std::string> vars;                       // CVAR_...
    std::map<std::string, std::string> missions;                   // mission_name_01 -> "Open" / "Visited" / "Done"
    std::vector<std::string> recruit_tags, stock_tags;             // mission01... (tables/campaign.txt)
    std::vector<std::string> encounters;                           // forcas de encontro ligadas
    int reputation = 0;
    float hours = 6.5f;                                              // relogio da campanha (horas desde o dia 1). v24.2: medido, a campanha comeca em 1/jan/2197 06:30
    bool night() const { const float h = hours - 24.f * static_cast<float>(static_cast<int>(hours / 24)); return h < 6 || h >= 20; }
};

struct UiEv {                                                      // coisas de tela; blocking = o gatilho so continua quando o jogo chamar close()
    enum Kind { FLOAT, TALK, TEXT, OBJECTIVE, OBJECTIVE_DONE, MOVIE, DEBRIEF, CENTER, END, SOUND } kind = TEXT;
    std::string key, text, arg; int unit = -1; bool blocking = false; int id = 0; float x = 0, y = 0, z = 0;
};

class Director {
public:
    Director(World& w, Script& s, CampaignState& c);
    void start();                                                  // gatilhos de abertura
    void update(float dt);
    void skip();                                                   // so o que a vitoria muda na campanha (missoes abertas, recrutas, estoque), sem jogar
    void close(int id);                                            // a janela (fala, texto, filme) foi fechada
    void spoke(const std::string& node, const std::string& event); // alguem disse esta fala
    bool talk(int actor);
    std::string gui, winner; float time_limit = 0; void skilled(const std::string& s) { skills_.push_back(low(s)); }      // v24.3: janela aberta (tutorial), pericia usada agora, tempo e vencedor da partida em rede
    std::vector<std::string> skills_, skills_now_;                                          // clique num personagem: abre a fala dele (se tiver)
    std::string say_node(int actor, const std::string& node, bool force);   // devolve o texto (flutuante) ou "" se abriu janela
    std::string line(const std::string& key) const;                // texto da missao
    struct Objective { std::string key; bool done = false; };
    struct Timer { float t = 0; bool down = false, run = false, show = false; };
    std::vector<Objective> objectives;
    std::map<std::string, std::string> vars;
    std::map<std::string, Timer> timers;
    std::vector<std::string> debrief;                              // chaves, na ordem
    std::string death_text;                                        // chave do texto se o esquadrao morrer
    bool exits_on = false, minimap_ok = true;
    std::string ended;                                             // "" ou "World Map", "Fail Screen", "Death Screen", "Win Screen"
    std::string next_mission;                                      // Goto Mission
    std::deque<UiEv> ui;
    std::unordered_map<std::string, std::string> text;             // arquivo de falas da missao
    int fired = 0;                                                 // gatilhos que ja dispararam
    std::vector<std::string> unknown;                              // tipos que este interpretador nao conhece (teste)
    std::vector<std::string> trace;                                // nomes, na ordem (log)
    void save_state(std::ostream& o) const; void load_state(const std::string& line);      // v24.2 (ft_save.cpp)
    bool idle() const { return open_.empty() && ui.empty(); }       // nenhuma janela esperando
    struct Want { int group = -1; std::string unit, type, attr, place, var, value, event, timer; bool inside = true, camp = false, state = true; Cmp cmp; }; Want want(const Trigger::Step& c) const;      // v24.2: a condicao em pedacos (o robo dos testes joga por ela)
    bool holds(const Trigger::Step& c);                            // publico para os testes
private:
    struct Run { std::size_t trig = 0, step = 0; float wait = 0; int block = 0; };
    bool act(const Trigger::Step& a, Run& r);                      // true = pode ir para a proxima
    int quantity(const std::string& type, const std::string& attr, const std::function<bool(int)>& who, const std::string& tag, const std::string& place, bool inside) const;
    UiEv& post(UiEv::Kind k, const std::string& key, bool blocking);
    World& w_; Script& s_; CampaignState& c_;
    std::vector<std::uint8_t> done_; std::vector<float> again_;
    std::vector<Run> runs_; std::vector<int> open_; int next_id_ = 1;
    std::vector<std::string> events_, heard_;                      // falas ditas desde a ultima olhada
    float t_ = 0, now_ = 0; bool restoring_ = false, free_exit_ = false, out_ = false;
};

}  // namespace ft
