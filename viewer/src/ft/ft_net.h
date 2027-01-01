// v24.3: sala e partida em rede do Tactics por cima de ../net.h. Codigo e protocolo NOSSOS (so F3VB Tactics com F3VB Tactics).
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../net.h"
#include "ft_world.h"

namespace ft {
class Session {
public:
    enum Phase { OFF, LOBBY, LOADING, PLAY, SCORE } phase = OFF;
    f3v::Net net; MatchRules rules; std::vector<Side> sides; std::vector<std::string> chat; std::string server; unsigned seed = 1;
    std::function<int(const std::string&)> cost;                     // pontos de um .chr
    bool host(const std::string& version, const std::string& name, const std::string& server, int port, int max, const std::string& pw, std::string& err);
    bool join(const std::string& version, const std::string& address, const std::string& name, const std::string& pw, std::string& err);
    void leave(); bool on() const { return phase != OFF; } bool hosting() const { return net.state() == f3v::Net::HOST; } int me() const { return net.me(); }
    Side* mine(); int spent(const Side& s) const; int team_count() const;
    void change(); void change_mine();                               // quem hospeda mudou as regras; mudei meu time, esquadrao ou "pronto"
    void say(const std::string& t); bool can_start(std::string& why) const; bool start(std::string& err);
    bool want_load = false; World::Options options(); void loaded(World& w);      // o jogo abre o mapa com options() e avisa
    void update(float dt, World* w);                                 // antes do World::update
    void after(World& w, float dt);                                  // depois
    bool waiting() const { return phase == LOADING; } void to_lobby();
    std::string error;                                               // caiu: o motivo, em ingles
    int bytes = 0;
private:
    enum { S_LOBBY = 16, S_SIDE, S_CHAT, S_START, S_LOADED, S_FRAME, S_CMD, S_LOG, S_GO, S_BACK };
    void put_rules(f3v::NetOut& o) const; bool get_rules(f3v::NetIn& i); void lobby(); void check(Side& s); std::map<int, bool> ready_load_; float wait_ = 0, send_ = 0; bool first_ = true; MatchRules sent_;
};
}  // namespace ft
