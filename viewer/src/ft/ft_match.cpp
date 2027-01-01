// v24.3: ver ft_match.h
#include "ft_match.h"

#include <algorithm>
#include <cmath>

#include "ft_world.h"

namespace ft {
namespace { constexpr float kU = 4.f; float d2(const float* a, V3 b) { return std::hypot(a[0] - b.x, a[2] - b.z); } }

const char* match_type_name(int t) { static const char* k[] = {"Skirmish", "Assault", "Capture the Flag", "Scavenger"}; return k[std::clamp(t, 0, 3)]; }
std::vector<MatchMap> match_maps(Files& f) {
    static const char* dir[] = {"skirmish", "assault", "ctf", "scavenger"}; std::vector<MatchMap> v; std::unordered_map<std::string, std::string> tx; Bytes d; std::string e; for (const std::string& n : f.list("locale/", ".txt")) if (n.find("mission") != std::string::npos || n.find("/gui/") != std::string::npos || n.find("/game/") != std::string::npos) if (f.read(n, d, e)) read_locale(d, tx);
    for (int t = 0; t < 4; ++t) for (const std::string& m : f.list(std::string("missions/") + dir[t] + "/", ".mis")) { MatchMap q; q.file = m; q.type = t; q.title = m.substr(m.rfind('/') + 1); q.title.resize(q.title.size() - 4); std::string key = low(q.title); for (const auto& p : tx) if (p.first.rfind("name_multi_", 0) == 0) { std::string s = low(p.second); std::string a, b; for (char c : s) if (std::isalnum(static_cast<unsigned char>(c))) a += c; for (char c : key) if (std::isalnum(static_cast<unsigned char>(c))) b += c; if (a == b || (a.size() > 12 && b.size() > 12 && a.substr(0, 8) == b.substr(0, 8))) { q.title = p.second; const auto i = tx.find("desc" + p.first.substr(4)); if (i != tx.end()) q.desc = i->second; break; } } bool up = true; for (char& c : q.title) { if (up && c >= 'a' && c <= 'z') c = static_cast<char>(c - 32); up = c == ' '; } v.push_back(q); }
    return v;
}
std::vector<std::string> match_roster(Files& f) {
    std::vector<std::string> v; Bytes d; std::string e; if (f.read("tables/mplayer.txt", d, e)) { std::string l; for (std::uint8_t c : d) { if (c == '\n' || c == '\r') { if (l.size() > 4 && f.has(low(l))) v.push_back(low(l)); l.clear(); } else if (c >= 32) l += static_cast<char>(c); } if (f.has(low(l)) && !l.empty()) v.push_back(low(l)); }
    if (v.empty()) v = f.list("entities/mplayer/", ".chr"); return v;
}
int char_points(const Actor& a) { int n = 100 * a.level + 2 * a.hp_max; for (const Item& i : a.inv) n += std::min(4000, i.price) * std::max(1, i.kind == Item::AMMO ? i.count / 10 : i.count) / 12; return n / 10 * 10; }      // HIPOTESE: nivel, vida e o preco do que leva, na escala dos 10000 pontos do bos.cfg

Match::Match(World& w, const MatchRules& r, std::vector<Side> s) : rules(r), sides(std::move(s)), left(static_cast<float>(r.time)), w_(w) {
    if (rules.type == MatchRules::SKIRMISH && !rules.teams) { int t = 1; for (Side& q : sides) q.team = t++; }
    for (const Entity& x : w.mis.ents) if (x.type == "SpawnPoint") { float f[3]; if (x.p.pos("frame", f)) pts_.push_back({{f[0] * kU, f[1] * kU, f[2] * kU}, x.p.str("Type") == "Specific Team" ? x.p.num("desiredTeam") : 0}); }
}
Side* Match::side(int id) { for (Side& s : sides) if (s.id == id) return &s; return nullptr; }
std::vector<int> Match::teams() const { std::vector<int> v; for (const Side& s : sides) if (std::find(v.begin(), v.end(), s.team) == v.end()) v.push_back(s.team); std::sort(v.begin(), v.end()); return v; }
std::string Match::team_name(int t) const { if (rules.type == MatchRules::ASSAULT) return t == 1 ? "Defenders" : "Attackers"; if (rules.type == MatchRules::SKIRMISH && !rules.teams) for (const Side& s : sides) if (s.team == t) return s.name; return "Team " + std::to_string(t); }
int Match::alive(int id) const { int n = 0; for (const Side& s : sides) if (s.id == id) for (int a : s.actors) n += !w_.actors[static_cast<std::size_t>(a)].dead && !w_.actors[static_cast<std::size_t>(a)].off; return n; }
int Match::items_of(int id) const { int n = 0; for (const Side& s : sides) if (s.id == id) for (int a : s.actors) { const Actor& q = w_.actors[static_cast<std::size_t>(a)]; if (q.dead || q.off) continue; for (const Item& i : q.inv) if (low(i.tag) == "mp_item") n += i.count; } return n; }
int Match::team_score(int t) const { int n = 0; for (const Side& s : sides) if (s.team == t) n += rules.type == MatchRules::SCAVENGER ? items_of(s.id) : rules.type == MatchRules::SKIRMISH ? s.frags : s.score; return n; }

bool Match::spawn(Side& s, bool first, std::string& err) {
    // o ponto: do time; no mapa generico, o mais longe de todo mundo
    std::vector<const Point*> c; for (const Point& p : pts_) if (p.team == s.team) c.push_back(&p); const bool generic = c.empty(); if (generic) for (const Point& p : pts_) if (p.team == 0) c.push_back(&p); if (c.empty()) for (const Point& p : pts_) c.push_back(&p); if (c.empty()) { err = "this map has no spawn points"; return false; }
    const Point* at = c[static_cast<std::size_t>(s.id) % c.size()]; if (generic) { float bd = -1; for (const Point* p : c) { float d = 1e9f; for (const Side& o : sides) if (o.id != s.id) for (int i : o.actors) { const Actor& q = w_.actors[static_cast<std::size_t>(i)]; if (!q.dead && !q.off) d = std::min(d, d2(p->p, q.p)); } if (d > 1e8f) d = w_.random(1, 50); if (d > bd) { bd = d; at = p; } } }
    std::vector<int> old = s.actors; if (first) s.actors.clear(); int k = 0;
    for (std::size_t n = 0; n < s.squad.size() && n < static_cast<std::size_t>(rules.max_members); ++n, ++k) {
        const Point* pt = at; if (!generic && c.size() > 1) pt = c[(static_cast<std::size_t>(s.id) * 6 + n) % c.size()];
        V3 q{pt->p[0], pt->p[1], pt->p[2]}; float y; bool ok = false;
        for (int t = 0; t < 160 && !ok; ++t) { const float r = 0.25f * static_cast<float>(t), g = static_cast<float>(t) * 2.4f; V3 z{pt->p[0] + std::cos(g) * r, pt->p[1] + 2, pt->p[2] + std::sin(g) * r}; if (!w_.walkable(z, y) || std::fabs(y - pt->p[1]) > 8) continue; ok = true; z.y = y; for (const Actor& a : w_.actors) if (!a.dead && !a.off && std::hypot(a.p.x - z.x, a.p.z - z.z) < 3.4f && std::fabs(a.p.y - z.y) < 8) ok = false; if (ok) q = z; }
        if (!ok) { float gy; if (w_.ground(q.x, q.z, q.y + 2, gy)) q.y = gy; }
        Actor a; std::string e; w_.make_recruit(s.squad[n], a, e); if (!e.empty()) { err = e; return false; }
        const int id = w_.enlist_side(a, q, s.id, s.team, first || n >= old.size() ? -1 : old[n]); if (id < 0) { err = "no sprite: " + s.squad[n]; return false; } if (first || n >= old.size()) s.actors.push_back(id);
    }
    return k > 0;
}
bool Match::place_all(std::string& err) {
    for (Side& s : sides) if (!spawn(s, true, err)) return false;
    for (std::size_t i = 0; i < w_.objs.size(); ++i) if (w_.objs[i].kind == Object::FLAG) { Flag f; f.obj = static_cast<int>(i); f.team = w_.objs[i].group; f.home[0] = w_.objs[i].p.x; f.home[1] = w_.objs[i].p.y; f.home[2] = w_.objs[i].p.z; flags.push_back(f); }
    return true;
}
void Match::finish(int team, const std::string& why) { if (!over.empty()) return; win_team = team; over = why; }
void Match::quit(int id) { if (Side* s = side(id)) { s->gone = true; s->respawn_t = -1; for (int a : s->actors) { Actor& q = w_.actors[static_cast<std::size_t>(a)]; for (Flag& f : flags) if (f.carrier == a) { f.carrier = -1; f.t = 0; } if (!q.dead) q.off = true; } } }
void Match::killed(int i, int by) {
    if (!authority || !over.empty()) return; const Actor& t = w_.actors[static_cast<std::size_t>(i)]; Side* s = side(t.side); if (s) ++s->deaths;
    if (by >= 0) { const Actor& o = w_.actors[static_cast<std::size_t>(by)]; int os = o.side; if (o.vehicle && !o.riders.empty()) os = w_.actors[static_cast<std::size_t>(o.riders[0])].side; if (Side* k = side(os)) if (s && k != s) { k->frags += k->team == s->team ? -1 : 1; } }
    for (Flag& f : flags) if (f.carrier == i) { f.carrier = -1; f.t = 0; Object& o = w_.objs[static_cast<std::size_t>(f.obj)]; o.p = t.p; o.gone = false; }
    if (s && rules.respawn && alive(s->id) == 0 && s->respawn_t < 0) s->respawn_t = static_cast<float>(rules.respawn_delay);
}
void Match::update(float dt) {
    if (!authority) { left = std::max(0.f, left - dt); return; } if (!over.empty()) return;
    if (rules.time > 0) left = std::max(0.f, left - dt); tick_ -= dt;
    for (Side& s : sides) if (s.respawn_t >= 0) { s.respawn_t -= dt; if (s.respawn_t < 0) { std::string e; for (int a : s.actors) { Actor& q = w_.actors[static_cast<std::size_t>(a)]; for (Object& o : w_.objs) if (o.kind == Object::CORPSE && o.slot == q.id) { bool keep = false; for (const Item& i : o.items) keep |= low(i.tag) == "mp_item"; if (!keep) o.gone = true; } } spawn(s, false, e); } }
    // bandeiras: encostar na do outro time pega; na sua, caida, devolve; chegar na sua base com a do outro marca
    for (Flag& f : flags) {
        Object& o = w_.objs[static_cast<std::size_t>(f.obj)];
        if (f.carrier >= 0) { const Actor& c = w_.actors[static_cast<std::size_t>(f.carrier)]; if (c.dead || c.off) { f.carrier = -1; f.t = 0; continue; } o.p = {c.p.x + 1, c.p.y + (c.riding >= 0 ? 6.f : 4.f), c.p.z + 1}; const Side* s = side(c.side); if (!s) continue; for (Flag& own : flags) if (own.team == s->team && own.at_home && d2(own.home, c.p) < 6 && std::fabs(own.home[1] - c.p.y) < 9) { Side* m = side(c.side); ++m->score; f.carrier = -1; f.at_home = true; o.p = {f.home[0], f.home[1], f.home[2]}; w_.tell_all(m->name + " captured the flag of " + team_name(f.team) + "!"); w_.sounds.push_back({"sound/game/alarm.wav", o.p, 0.8f, false}); break; } continue; }
        if (!f.at_home) { f.t += dt; if (f.t > 45) { f.at_home = true; o.p = {f.home[0], f.home[1], f.home[2]}; w_.tell_all("The flag of " + team_name(f.team) + " returned to its base."); } }
        for (const Side& s : sides) { if (s.gone) continue; bool did = false; for (int a : s.actors) { const Actor& c = w_.actors[static_cast<std::size_t>(a)]; if (c.dead || c.off || std::hypot(c.p.x - o.p.x, c.p.z - o.p.z) > 4.5f || std::fabs(c.p.y - o.p.y) > 8) continue; if (s.team == f.team) { if (!f.at_home) { f.at_home = true; o.p = {f.home[0], f.home[1], f.home[2]}; w_.tell_all(s.name + " returned the flag of " + team_name(f.team) + "."); did = true; } } else { f.carrier = a; f.at_home = false; w_.tell_all(s.name + " has the flag of " + team_name(f.team) + "!"); did = true; } if (did) break; } if (did) break; }
    }
    if (tick_ > 0) return; tick_ = 0.5f;
    // fim
    const std::vector<int> ts = teams(); std::vector<int> up; for (int t : ts) { bool any = false; for (const Side& s : sides) if (s.team == t && !s.gone) any |= alive(s.id) > 0 || s.respawn_t >= 0; if (any) up.push_back(t); }
    if (w_.dir && w_.dir->ended == "MP" && w_.dir->winner.find("attack") != std::string::npos) { finish(2, "The attackers reached their objective."); return; }
    if (ts.size() > 1 && up.size() <= 1) { finish(up.empty() ? 0 : up[0], up.empty() ? "Everybody is dead." : team_name(up[0]) + " is the last one standing."); return; }
    if (rules.type != MatchRules::ASSAULT && rules.points > 0 && (rules.type != MatchRules::SKIRMISH || rules.respawn)) for (int t : ts) if (team_score(t) >= rules.points) { finish(t, team_name(t) + " reached the points limit."); return; }
    if (rules.time > 0 && left <= 0) { if (rules.type == MatchRules::ASSAULT) { finish(1, "Time expired: the defenders held."); return; } int best = -1, bt = 0; bool tie = false; for (int t : ts) { const int n = team_score(t); if (n > best) { best = n; bt = t; tie = false; } else if (n == best) tie = true; } finish(tie ? 0 : bt, tie ? "Time expired: a draw." : "Time expired: " + team_name(bt) + " wins."); }
}
}  // namespace ft
