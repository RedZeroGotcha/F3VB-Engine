// v24.3: ver ft_net.h
#include "ft_net.h"

#include <algorithm>

namespace ft {
using f3v::Net; using f3v::NetIn; using f3v::NetMsg; using f3v::NetOut;
namespace { std::string clean(const std::string& s, std::size_t n) { std::string o; for (char c : s) if (static_cast<unsigned char>(c) >= 32 && o.size() < n) o += c; return o; } }

bool Session::host(const std::string& ver, const std::string& name, const std::string& srv, int port, int max, const std::string& pw, std::string& err) {
    leave(); error.clear(); if (!net.host(port, f3v::NET_TACTICS, ver, name, srv, max, pw, err)) return false; server = srv; Side s; s.id = 0; s.team = 1; s.name = clean(name, 24); sides.assign(1, s); chat.clear(); phase = LOBBY; return true;
}
bool Session::join(const std::string& ver, const std::string& at, const std::string& name, const std::string& pw, std::string& err) { leave(); error.clear(); if (!net.join(at, f3v::NET_TACTICS, ver, name, pw, err)) return false; sides.clear(); chat.clear(); phase = LOBBY; return true; }
void Session::leave() { net.close(); phase = OFF; sides.clear(); want_load = false; ready_load_.clear(); }
Side* Session::mine() { for (Side& s : sides) if (s.id == me()) return &s; return nullptr; }
int Session::spent(const Side& s) const { int n = 0; for (const std::string& c : s.squad) n += cost ? cost(c) : 0; return n; }
int Session::team_count() const { return rules.type == MatchRules::SKIRMISH ? 8 : rules.map.find("motor") != std::string::npos ? 4 : rules.type == MatchRules::SCAVENGER ? 8 : 2; }
void Session::check(Side& s) {      // o que veio de fora cabe nas regras?
    s.team = std::clamp(s.team, 1, team_count()); if (static_cast<int>(s.squad.size()) > rules.max_members) s.squad.resize(static_cast<std::size_t>(rules.max_members)); for (std::size_t i = 0; i < s.squad.size();) { const std::string& c = s.squad[i]; const bool good = c.rfind("entities/mplayer/", 0) == 0 && c.size() < 80 && c.find("..") == std::string::npos && std::count(s.squad.begin(), s.squad.end(), c) == 1; if (good) ++i; else s.squad.erase(s.squad.begin() + static_cast<std::ptrdiff_t>(i)); }
    while (!s.squad.empty() && spent(s) > rules.game_points) s.squad.pop_back(); if (s.squad.empty()) s.ready = false;
}
void Session::put_rules(NetOut& o) const { o.u8(rules.type).str(rules.map).i32(rules.points).i32(rules.time).i32(rules.respawn_delay).u8(rules.turn).i32(rules.turn_time).u8(rules.max_members).i32(rules.game_points).u8((rules.respawn ? 1 : 0) | (rules.friendly_fire ? 2 : 0) | (rules.night ? 4 : 0) | (rules.teams ? 8 : 0)).str(server).i32(static_cast<int>(seed)).u8(static_cast<int>(sides.size())); for (const Side& s : sides) { o.u8(s.id).u8(s.team).str(s.name).u8(s.ready).u8(static_cast<int>(s.squad.size())); for (const std::string& c : s.squad) o.str(c); } }
bool Session::get_rules(NetIn& i) {
    MatchRules r; r.type = static_cast<MatchRules::Type>(std::clamp(i.u8(), 0, 3)); r.map = i.str(); r.points = std::clamp(i.i32(), 0, 9999); r.time = std::clamp(i.i32(), 0, 36000); r.respawn_delay = std::clamp(i.i32(), 0, 600); r.turn = i.u8() ? 1 : 0; r.turn_time = std::clamp(i.i32(), 5, 600); r.max_members = std::clamp(i.u8(), 1, 6); r.game_points = std::clamp(i.i32(), 0, 1000000); const int f = i.u8(); r.respawn = f & 1; r.friendly_fire = f & 2; r.night = f & 4; r.teams = f & 8; const std::string srv = clean(i.str(), 40); const unsigned sd = static_cast<unsigned>(i.i32());
    std::vector<Side> v; for (int n = i.u8(); n > 0 && !i.bad; --n) { Side s; s.id = i.u8(); s.team = i.u8(); s.name = clean(i.str(), 32); s.ready = i.u8() != 0; for (int k = i.u8(); k > 0 && !i.bad; --k) s.squad.push_back(i.str()); v.push_back(s); }
    if (i.bad || r.map.find("..") != std::string::npos || (!r.map.empty() && r.map.rfind("missions/", 0) != 0) || v.size() > 32) return false; rules = r; server = srv; seed = sd; for (Side& s : v) check(s); sides = std::move(v); return true;
}
void Session::lobby() { NetOut o; put_rules(o); net.send(-1, S_LOBBY, o); net.info(match_type_name(rules.type), static_cast<int>(sides.size())); }
void Session::change() { if (hosting()) { for (Side& s : sides) check(s); lobby(); } }
void Session::change_mine() { if (hosting()) { change(); return; } Side* s = mine(); if (!s) return; NetOut o; o.u8(s->team).u8(s->ready).u8(static_cast<int>(s->squad.size())); for (const std::string& c : s->squad) o.str(c); net.send(0, S_SIDE, o); }
void Session::say(const std::string& t) { const std::string s = clean(t, 160); if (s.empty()) return; Side* m = mine(); if (hosting()) { const std::string l = (m ? m->name : "?") + ": " + s; chat.push_back(l); NetOut o; o.str(l); net.send(-1, S_CHAT, o); } else { NetOut o; o.str(s); net.send(0, S_CHAT, o); } }
bool Session::can_start(std::string& why) const {
    if (!hosting()) { why = "Only the host can start."; return false; } if (rules.map.empty()) { why = "Choose a mission."; return false; } if (sides.size() < 2) { why = "At least two players are needed."; return false; }
    for (const Side& s : sides) if (s.squad.empty()) { why = s.name + " has no squad."; return false; } for (const Side& s : sides) if (!s.ready && s.id != 0) { why = "Not all players were ready"; return false; }
    if (rules.type != MatchRules::SKIRMISH || rules.teams) { int a = -1; bool two = false; for (const Side& s : sides) { if (a < 0) a = s.team; else two |= s.team != a; } if (!two) { why = "Everybody is on the same team."; return false; } } return true;
}
bool Session::start(std::string& err) { if (!can_start(err)) return false; ++seed; NetOut o; put_rules(o); net.lock(true); net.send(-1, S_START, o); phase = LOADING; want_load = true; wait_ = 0; ready_load_.clear(); return true; }
World::Options Session::options() { World::Options o; o.mission = rules.map; o.seed = seed; o.match = &rules; o.sides = sides; o.me = me(); o.authority = hosting(); o.test_kit = false; o.peaceful = false; return o; }
void Session::loaded(World& w) {
    want_load = false; first_ = true; send_ = 0; w.night = rules.night; if (hosting()) { ready_load_[0] = true; return; }
    w.relay = [this](const std::string& c) { NetOut o; o.str(c); net.send(0, S_CMD, o); }; net.send(0, S_LOADED, NetOut{});
}
void Session::to_lobby() { if (!hosting()) return; phase = LOBBY; net.lock(false); for (Side& s : sides) s.ready = false; net.send(-1, S_BACK, NetOut{}); lobby(); }

void Session::update(float dt, World* w) {
    if (phase == OFF) return; net.update(); if (net.state() == Net::FAILED) { const std::string e = net.error(); leave(); error = e.empty() ? "Connection to server was lost" : e; return; }
    if (hosting()) {
        for (int id : net.joined) { Side s; s.id = id; for (const auto& p : net.peers()) if (p.id == id) s.name = p.name; int cnt[9] = {0}; for (const Side& q : sides) ++cnt[std::clamp(q.team, 0, 8)]; s.team = cnt[1] <= cnt[2] ? 1 : 2; sides.push_back(s); chat.push_back(s.name + " joined the game."); NetOut o; o.str(chat.back()); net.send(-1, S_CHAT, o); lobby(); } net.joined.clear();
        for (int id : net.left) { for (std::size_t i = 0; i < sides.size(); ++i) if (sides[i].id == id) { const std::string l = sides[i].name + " left the game."; chat.push_back(l); NetOut o; o.str(l); net.send(-1, S_CHAT, o); if (w && w->match && phase >= LOADING) { w->match->quit(id); w->log.push_back(l); } sides.erase(sides.begin() + static_cast<std::ptrdiff_t>(i)); break; } if (phase == LOBBY) lobby(); } net.left.clear();
        if (phase == LOADING && w && !want_load) { wait_ += dt; bool all = true; for (const auto& p : net.peers()) all &= ready_load_.count(p.id) != 0; if (!all && wait_ > 90) for (const auto& p : std::vector<Net::Peer>(net.peers())) if (!ready_load_.count(p.id)) net.kick(p.id, "Loading took too long."); if (all) { phase = PLAY; net.send(-1, S_GO, NetOut{}); } }
    } else { net.joined.clear(); net.left.clear(); }
    NetMsg m; while (net.next(m)) {
        NetIn i(m.d);
        if (hosting()) {
            Side* s = nullptr; for (Side& q : sides) if (q.id == m.from) s = &q; if (!s) continue;
            if (m.type == S_SIDE && phase == LOBBY) { Side q = *s; q.team = i.u8(); q.ready = i.u8() != 0; q.squad.clear(); for (int k = i.u8(); k > 0 && !i.bad; --k) q.squad.push_back(i.str()); if (i.bad) continue; check(q); *s = q; lobby(); }
            else if (m.type == S_CHAT) { const std::string l = s->name + ": " + clean(i.str(), 160); chat.push_back(l); if (w) w->log.push_back(l); NetOut o; o.str(l); net.send(-1, S_CHAT, o); }
            else if (m.type == S_LOADED) ready_load_[m.from] = true; else if (m.type == S_CMD && w && phase == PLAY) w->command(m.from, i.str());
            continue;
        }
        switch (m.type) {
            case S_LOBBY: get_rules(i); if (phase == SCORE) phase = LOBBY; break;
            case S_CHAT: { const std::string l = clean(i.str(), 220); chat.push_back(l); if (w && phase >= LOADING) w->log.push_back(l); break; }
            case S_START: if (get_rules(i)) { phase = LOADING; want_load = true; } break;
            case S_GO: if (phase == LOADING) phase = PLAY; break;
            case S_FRAME: bytes += static_cast<int>(m.d.size()); if (w && phase >= LOADING && !want_load && !w->get_frame(m.d)) { leave(); error = "The host sent something this version cannot read."; return; } break;
            case S_LOG: if (w) for (int n = i.u16(); n > 0 && !i.bad; --n) w->log.push_back(i.str()); break;
            case S_BACK: phase = LOBBY; for (Side& s : sides) s.ready = false; break;
            default: break;
        }
    }
    if (chat.size() > 200) chat.erase(chat.begin(), chat.begin() + 100); if (w && w->match && !w->match->over.empty() && phase == PLAY) phase = SCORE;
}
void Session::after(World& w, float dt) {
    if (!hosting() || (phase != PLAY && phase != SCORE)) return; w.collect_events();
    for (auto& q : w.mail) if (!q.second.empty()) { NetOut o; const int n = static_cast<int>(std::min<std::size_t>(q.second.size(), 400)); o.u16(n); for (int k = 0; k < n; ++k) o.str(q.second[static_cast<std::size_t>(k)]); net.send(q.first, S_LOG, o); q.second.clear(); }
    send_ -= dt; if (send_ > 0) return; send_ = 0.05f; NetOut o; w.put_frame(o.d, first_); first_ = false; bytes += static_cast<int>(o.d.size()); net.send(-1, S_FRAME, o);
}
}  // namespace ft
