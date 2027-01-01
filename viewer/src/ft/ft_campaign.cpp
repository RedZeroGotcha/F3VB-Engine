// v24.1: ver ft_campaign.h. Codigo NOSSO.
#include "ft_campaign.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace ft {
namespace {
std::vector<std::string> split(const std::string& s, char c) { std::vector<std::string> v; std::string q; std::stringstream ss(s); while (std::getline(ss, q, c)) v.push_back(q); if (!s.empty() && s.back() == c) v.push_back(""); return v; }
std::string trim(std::string s) { while (!s.empty() && static_cast<unsigned char>(s.back()) <= 32) s.pop_back(); std::size_t i = 0; while (i < s.size() && static_cast<unsigned char>(s[i]) <= 32) ++i; return s.substr(i); }
std::string clean(std::string s) { for (char& c : s) if (c == '|' || c == '\n' || c == '\r') c = ' '; return s; }
int num(const std::string& s) { return std::atoi(s.c_str()); }
}  // namespace

const Campaign::Place* Campaign::place(const std::string& n) const { const std::string k = low(n); for (const Place& p : places) if (p.name == k) return &p; return nullptr; }
std::string Campaign::state(const Place& p) const { const auto i = st.missions.find(p.name); if (i != st.missions.end()) return i->second; return p.open0 ? "Open" : ""; }

bool Campaign::open(Files& f, std::string& err) {
    f_ = &f; places.clear(); recruits_.clear(); stock_.clear(); heroes.clear();
    Bytes d; if (!f.read("campaigns/bos.cam", cam_, err)) return false;
    // lugares: <esh> com Name, Loc x, Loc y, Radius, MissionFile, State
    const char* t = "<esh>"; const std::size_t k = 6;
    for (std::size_t o = 0;;) {
        const auto i = std::search(cam_.begin() + static_cast<std::ptrdiff_t>(o), cam_.end(), t, t + k); if (i == cam_.end()) break;
        std::size_t p = static_cast<std::size_t>(i - cam_.begin()); Esh e; std::string er; const std::size_t p0 = p;
        if (!e.parse(cam_.data(), cam_.size(), p, er)) { o = p0 + 6; continue; }
        o = std::max(p, p0 + 6);
        if (!e.find("MissionFile")) continue;
        Place q; q.name = low(e.str("Name")); q.file = low(e.str("MissionFile")); q.x = e.num("Loc x"); q.y = e.num("Loc y"); q.radius = std::max(20, e.num("Radius", 30)); q.bunker = q.file.find("bunker") != std::string::npos; q.special = q.file.find("/special/") != std::string::npos; q.open0 = e.str("State") == "Visited";
        if (!q.file.empty()) places.push_back(q);
    }
    std::unordered_map<std::string, std::string> tx; if (f.read("locale/game/generic_mission.txt", d, err)) read_locale(d, tx);
    for (Place& p : places) { const auto i = tx.find(p.name); p.title = i != tx.end() ? i->second : p.name; }
    if (f.read("tables/campaign.txt", d, err)) {
        std::string s(d.begin(), d.end()); std::stringstream ss(s); std::string l; std::string block;
        while (std::getline(ss, l)) {
            const std::size_t c = l.find("//"); if (c != std::string::npos) l = l.substr(0, c);
            l = trim(l); if (l.empty()) continue;
            const std::size_t e = l.find('='); if (e != std::string::npos && l.find(';') == std::string::npos) { block = trim(l.substr(0, e)); continue; }
            const std::size_t a = l.find('{'), b = l.find('}');
            if (block == "forces") {                                   // { "Nome;align;min;max;ligada;cd",  "arquivo.ent;nivel;peso", ... }
                const std::size_t q = l.find('"'), r = l.rfind('"'); if (q != std::string::npos && r > q) { const auto v = split(l.substr(q + 1, r - q - 1), ';');
                    if (a != std::string::npos && a < q && v.size() >= 5) { Force F; F.name = trim(v[0]); F.align = low(trim(v[1])); F.lo = std::max(1, num(v[2])); F.hi = std::max(F.lo, num(v[3])); F.on = low(trim(v[4])) == "true"; forces.push_back(F); }
                    else if (v.size() >= 3 && !forces.empty()) forces.back().units.push_back({low(trim(v[0])), std::max(1, num(v[1])), std::max(1, num(v[2]))}); }
            }
            else if (block == "landscapes") { const std::size_t q = l.find('"'), r = l.rfind('"'); if (q != std::string::npos && r > q) lands.push_back(low(l.substr(q + 1, r - q - 1))); }
            else if (block == "recruitsPool" && a != std::string::npos && b != std::string::npos) { const auto v = split(l.substr(a + 1, b - a - 1), ';'); if (v.size() >= 3) recruits_.push_back({low(trim(v[0])), low(trim(v[1])), low(trim(v[2])), 1}); }
            else if (block == "quarterMaster" && a != std::string::npos && b != std::string::npos) { const auto v = split(l.substr(a + 1, b - a - 1), ';'); if (v.size() >= 3) stock_.push_back({low(trim(v[0])), "add", low(trim(v[2])), std::max(1, num(v[1]))}); }
            else if (block == "prefabs") { const std::size_t q = l.find('"'), r = l.rfind('"'); if (q != std::string::npos && r > q) heroes.push_back(low(l.substr(q + 1, r - q - 1))); }
        }
    }
    if (f.read("locale/game/encounters.txt", d, err)) read_locale(d, enc_text_); for (Force& q : forces) { const auto i = enc_text_.find(low(q.name)); q.title = i != enc_text_.end() ? i->second : q.name; }
    return !places.empty();
}

bool Campaign::map_image(std::vector<std::uint8_t>& out, int& W, int& H) {
    if (cam_.empty()) return false;
    constexpr int cell = 30, cols = 65, rows = 34; W = cols * cell; H = rows * cell; out.assign(static_cast<std::size_t>(W * H) * 4, 0);
    const char* t = "<zar>"; std::size_t o = 0; std::vector<std::uint8_t> px;
    for (int n = 0; n < cols * rows; ++n) {
        const auto i = std::search(cam_.begin() + static_cast<std::ptrdiff_t>(o), cam_.end(), t, t + 6); if (i == cam_.end()) return n > 0;
        o = static_cast<std::size_t>(i - cam_.begin()); Zar z; std::string e; if (!read_zar(cam_.data(), cam_.size(), o, z, e)) { o += 6; continue; }
        if (z.w <= 0 || z.h <= 0 || z.w > 512 || z.h > 512) continue;
        px.assign(static_cast<std::size_t>(z.w * z.h) * 4, 0); blend_zar(z, nullptr, px.data(), z.w, z.h, 0, 0);
        const int cx = (n / rows) * cell, cy = (n % rows) * cell;            // coluna por coluna
        for (int y = 0; y < cell; ++y) for (int x = 0; x < cell; ++x) {                                  // media dos pixels de cada quadradinho
            const int x0 = x * z.w / cell, x1 = std::max(x0 + 1, (x + 1) * z.w / cell), y0 = y * z.h / cell, y1 = std::max(y0 + 1, (y + 1) * z.h / cell); int s[3] = {0, 0, 0}, c = 0;
            for (int v = y0; v < y1; ++v) for (int u = x0; u < x1; ++u) { const std::uint8_t* q = &px[static_cast<std::size_t>(v * z.w + u) * 4]; for (int b = 0; b < 3; ++b) s[b] += q[b]; ++c; }
            std::uint8_t* q = &out[static_cast<std::size_t>((cy + y) * W + cx + x) * 4]; for (int b = 0; b < 3; ++b) q[b] = static_cast<std::uint8_t>(s[b] / c); q[3] = 255;
        }
    }
    return true;
}

bool Campaign::weights(int cx, int cy, std::vector<int>& a, std::vector<int>& b, std::vector<int>& c) const {
    constexpr int cols = 65, rows = 34; if (cx < 0 || cy < 0 || cx >= cols || cy >= rows) return false;
    if (tile_at_.empty()) { const char* t = "<campaign_tile>"; std::size_t o = 0; for (;;) { const auto i = std::search(cam_.begin() + static_cast<std::ptrdiff_t>(o), cam_.end(), t, t + 16); if (i == cam_.end()) break; o = static_cast<std::size_t>(i - cam_.begin()); tile_at_.push_back(o + 18); o += 18; } }
    const std::size_t n = static_cast<std::size_t>(cx * rows + cy); if (n >= tile_at_.size()) return false;
    std::size_t o = tile_at_[n]; auto i32 = [&](std::size_t p) { std::int32_t v = 0; if (p + 4 <= cam_.size()) std::memcpy(&v, &cam_[p], 4); return static_cast<int>(v); };
    for (std::vector<int>* v : {&a, &b, &c}) { const int k = i32(o); o += 4; if (k < 0 || k > 4096 || o + static_cast<std::size_t>(k) * 4 > cam_.size()) return false; v->clear(); for (int i = 0; i < k; ++i, o += 4) v->push_back(i32(o)); }
    return true;
}
bool Campaign::roll(float x, float y, const std::function<float()>& rnd, Roll& r) {
    std::vector<int> f, s, l; if (!weights(static_cast<int>(x) / 75, static_cast<int>(y) / 75, f, s, l)) return false;
    r = Roll{}; std::vector<int> sp; for (std::size_t i = 0; i < places.size(); ++i) if (places[i].special) sp.push_back(static_cast<int>(i));
    int sum = 0; for (std::size_t i = 0; i < f.size() && i < forces.size(); ++i) { const Force& q = forces[i]; if (!q.on && std::find(st.encounters.begin(), st.encounters.end(), low(q.name)) == st.encounters.end()) f[i] = 0; sum += f[i]; }
    int ssum = 0; for (std::size_t i = 0; i < s.size() && i < sp.size(); ++i) { if (!state(places[static_cast<std::size_t>(sp[i])]).empty()) s[i] = 0; ssum += s[i]; }
    auto pick = [&](const std::vector<int>& v, int total) { int k = static_cast<int>(rnd() * static_cast<float>(total)); for (std::size_t i = 0; i < v.size(); ++i) { if (k < v[i]) return static_cast<int>(i); k -= v[i]; } return -1; };
    if (ssum > 0 && rnd() * 100 < static_cast<float>(ssum) * (1.f + 0.5f * static_cast<float>(has_perk(PK_SCOUT)) + 1.f * static_cast<float>(has_perk(PK_EXPLORER)))) { const int k = pick(s, ssum); if (k >= 0) { r.special = sp[static_cast<std::size_t>(k)]; return true; } }
    if (sum <= 0 || rnd() * 100 >= static_cast<float>(std::min(sum, 60))) return false;
    r.force = pick(f, sum); int ls = 0; for (int v : l) ls += v; const int li = ls > 0 ? pick(l, ls) : static_cast<int>(rnd() * static_cast<float>(lands.size())); if (r.force < 0 || li < 0 || li >= static_cast<int>(lands.size())) return false;
    r.land = lands[static_cast<std::size_t>(li)]; const Force& q = forces[static_cast<std::size_t>(r.force)]; int w = 0; for (const auto& u : q.units) w += u.weight; const int n = q.lo + static_cast<int>(rnd() * static_cast<float>(q.hi - q.lo + 1));
    for (int i = 0; i < n && w > 0; ++i) { int k = static_cast<int>(rnd() * static_cast<float>(w)); for (const auto& u : q.units) { if (k < u.weight) { r.band.push_back(u); break; } k -= u.weight; } }
    return !r.band.empty();
}
bool Campaign::cell_image(int cx, int cy, std::vector<std::uint8_t>& px, int& w, int& h) const {
    constexpr int cols = 65, rows = 34; if (cx < 0 || cy < 0 || cx >= cols || cy >= rows) return false;
    if (cell_at_.empty()) { const char* t = "<zar>"; std::size_t o = 0; for (int n = 0; n < cols * rows; ++n) { const auto i = std::search(cam_.begin() + static_cast<std::ptrdiff_t>(o), cam_.end(), t, t + 6); if (i == cam_.end()) break; o = static_cast<std::size_t>(i - cam_.begin()); cell_at_.push_back(o); Zar z; std::string er; std::size_t p = o; if (read_zar(cam_.data(), cam_.size(), p, z, er)) o = std::max(p, o + 6); else o += 6; } }
    const std::size_t n = static_cast<std::size_t>(cx * rows + cy); if (n >= cell_at_.size()) return false;
    Zar z; std::string er; std::size_t p = cell_at_[n]; if (!read_zar(cam_.data(), cam_.size(), p, z, er) || z.w <= 0 || z.h <= 0 || z.w > 512 || z.h > 512) return false;
    w = z.w; h = z.h; px.assign(static_cast<std::size_t>(w * h) * 4, 0); blend_zar(z, nullptr, px.data(), w, h, 0, 0); return true;
}
int Campaign::has_perk(int p) const { int n = 0; for (const Actor& a : squad) n = std::max(n, a.build.rank(static_cast<PerkId>(p))); return n; }
void Campaign::look_around(float x, float y) { const int R = 1 + (has_perk(PK_SCOUT) ? 1 : 0); const int cx = static_cast<int>(x) / 75, cy = static_cast<int>(y) / 75; for (int j = -R; j <= R; ++j) for (int i = -R; i <= R; ++i) if (cx + i >= 0 && cy + j >= 0 && cx + i < 65 && cy + j < 34) cells.insert((cy + j) * 65 + cx + i); }

void Campaign::begin(const Actor& hero, int s) {
    st = CampaignState{}; cars.clear(); squad.assign(1, hero); reserve.clear(); stock.clear(); done_r_.clear(); done_s_.clear(); active = true; slot = s; mission.clear(); cells.clear(); world_state.clear(); label.clear(); done_r_.insert("mission00");      // medido no original: o grupo "mission00" (Robin, Jax, Torn) nunca aparece na lista de recrutas
    if (const Place* p = place("mission_name_01")) { px = p->x; py = p->y; fx = static_cast<float>(px); fy = static_cast<float>(py); look_around(fx, fy); }
}
void Campaign::take_from(World& w) {
    cars.clear(); for (const Actor& c : w.actors) if (c.vehicle && !c.dead && c.hp > 0 && c.vmax > 0) {        // o veiculo com gente do esquadrao dentro vai junto para a proxima missao
        bool in = false; for (int r : c.riders) in |= std::find(w.squad.begin(), w.squad.end(), r) != w.squad.end(); if (!in || cars.size() >= 2) continue;
        std::string ent = c.ent; Entity x; if (ent.empty() || !w.files.has(ent)) { ent.clear(); std::string er; for (const std::string& n : w.files.list("entities/", ".ent")) { if (n.find("vehicle") == std::string::npos) continue; Bytes b; Entity q; if (w.files.read(n, b, er) && read_entity_file(b, q, er) && q.type == "Vehicle" && q.p.str("Sprite") == c.sprite_name) { ent = n; break; } } }
        if (!ent.empty()) cars.push_back({ent, c.key, static_cast<int>(c.hp)});
    }
    std::vector<Actor> v; for (int i : w.squad) { const Actor& a = w.actors[static_cast<std::size_t>(i)]; if (a.dead || a.vehicle) continue; Actor c = a; c.spr = nullptr; c.seq = nullptr; c.path.clear(); c.riding = -1; c.foe = c.target = c.obj = -1; c.crip = 0; c.aimloc = 0; c.hp = c.hp_max; c.ap = c.ap_max; v.push_back(std::move(c)); }   // HIPOTESE: a viagem de volta cura todo mundo
    if (v.empty()) return;
    // so passa quem e da Irmandade: quem o mapa emprestou (refens, civis) fica
    std::stable_partition(v.begin(), v.end(), [&](const Actor& a) { for (const Actor& q : squad) if (q.title == a.title) return true; return a.ent.find("recruit") != std::string::npos || a.key.find("rec_") != std::string::npos || a.key.find("prefab") != std::string::npos; });
    squad.swap(v); if (squad.size() > 6) { for (std::size_t i = 6; i < squad.size(); ++i) reserve.push_back(squad[i]); squad.resize(6); }
}
void Campaign::update_pools(World& lab) {
    std::string e;
    for (const std::string& t : st.recruit_tags) if (done_r_.insert(t).second) for (const Entry& r : recruits_) if (r.tag == t) {
        if (r.op == "add") { bool have = false; for (const auto* v : {&squad, &reserve}) for (const Actor& a : *v) have |= a.ent == r.ent; if (have) continue; Actor a; e.clear(); lab.make_recruit(r.ent, a, e); if (e.empty()) { a.spr = nullptr; a.seq = nullptr; reserve.push_back(std::move(a)); } }
        else reserve.erase(std::remove_if(reserve.begin(), reserve.end(), [&](const Actor& a) { return a.ent == r.ent; }), reserve.end());
    }
    for (const std::string& t : st.stock_tags) if (done_s_.insert(t).second) for (const Entry& r : stock_) if (r.tag == t) { Item it; if (!lab.item_model(r.ent, it)) continue; it.ent = r.ent; if (it.kind == Item::WEAPON || it.kind == Item::ARMOUR) { it.count = 1; for (int k = 0; k < r.count; ++k) stock.push_back(it); } else { it.count = r.count; stock.push_back(it); } }
}

// ------------------------------------------------------------------------------------------------ jogo salvo
namespace {
void put_items(std::ostream& o, const std::vector<Item>& v) { for (const Item& i : v) if (!i.ent.empty()) o << "item|" << clean(i.ent) << '|' << i.count << '|' << i.loaded << '|' << clean(i.tag) << '|' << (i.w ? clean(i.body) : std::string()) << '\n'; }
void put_actor(std::ostream& o, const Actor& a, const char* where, const std::string& body = "") {
    // os itens sem modelo (.ent) nao sao gravados: os indices da arma na mao e da armadura contam so os gravados
    int hand = -1, arm = -1, n = 0; for (std::size_t i = 0; i < a.inv.size(); ++i) if (!a.inv[i].ent.empty()) { if (static_cast<int>(i) == a.hand) hand = n; if (static_cast<int>(i) == a.armour) arm = n; ++n; }
    o << "actor|" << where << '|' << clean(a.ent) << '|' << clean(a.title) << '|' << clean(a.key) << '|' << clean(a.sprite_name) << '|' << a.level << '|' << static_cast<long>(a.xp_total) << '|' << a.points << '|' << a.hp_max - a.mod_hp << '|' << static_cast<int>(a.ap_max) << '|' << hand << '|' << arm << '|' << a.sentry << '|' << a.kills;
    for (int i = 0; i < 7; ++i) o << '|' << a.base_stat(i);
    for (int i = 0; i < SK_COUNT; ++i) o << '|' << a.sk.extra[i] << (a.sk.tag[i] ? "t" : "");
    o << '|' << a.build.traits << '|' << a.perks_due << '|' << a.age << '|' << (a.female ? 1 : 0) << '|'; for (int i = 0; i < PK_COUNT; ++i) if (a.build.perk[i]) o << perk_def(i).key << ':' << static_cast<int>(a.build.perk[i]) << ';'; o << '|' << clean(a.face) << '|'; for (const float* c : {a.skin, a.hair, a.tcol}) for (int i = 0; i < 5; ++i) o << c[i] << ';'; o << '|' << a.has_skin << a.has_hair << a.has_tcol;
    o << '|' << body << '|' << a.clock << '\n'; put_items(o, a.inv);
}
}  // namespace
bool Campaign::save(const std::string& path, std::string& err) const {
    std::ostringstream o; o << "F3VB_TACTICS_SAVE|1\n" << "info|" << (squad.empty() ? "?" : clean(squad[0].title)) << '|' << (squad.empty() ? 1 : squad[0].level) << '|' << clean(mission) << '\n' << "pos|" << px << '|' << py << '|' << st.reputation << '|' << st.hours << '|' << fx << '|' << fy << '\n' << "label|" << clean(label) << '\n' << "cells|"; for (int c : cells) o << c << ';'; o << '\n'; for (const std::string& e : st.encounters) o << "force|" << clean(e) << '\n';
    for (const auto& c : cars) o << "car|" << clean(c.ent) << '|' << clean(c.key) << '|' << c.hp << '\n';
    for (const auto& v : st.vars) o << "var|" << clean(v.first) << '|' << clean(v.second) << '\n';
    for (const auto& v : st.missions) o << "mission|" << clean(v.first) << '|' << clean(v.second) << '\n';
    for (const std::string& t : st.recruit_tags) o << "rtag|" << t << '|' << (done_r_.count(t) ? 1 : 0) << '\n';
    for (const std::string& t : st.stock_tags) o << "stag|" << t << '|' << (done_s_.count(t) ? 1 : 0) << '\n';
    for (const Actor& a : squad) put_actor(o, a, "squad", World::status(a));
    for (const Actor& a : reserve) put_actor(o, a, "reserve", World::status(a));
    if (!world_state.empty()) for (const Actor& a : party) put_actor(o, a, "party", World::status(a));
    o << "stock\n"; put_items(o, stock); if (!world_state.empty()) o << "world|" << std::count(world_state.begin(), world_state.end(), '\n') << '\n' << world_state; o << "end\n";
    const std::string s = o.str(), tmp = path + ".tmp";                // grava ao lado e troca: queda de energia no meio nao estraga o jogo salvo
    { std::ofstream f(tmp, std::ios::binary); if (!f || !f.write(s.data(), static_cast<std::streamsize>(s.size()))) { err = "could not write " + path; return false; } }
    std::remove((path + ".bak").c_str()); std::rename(path.c_str(), (path + ".bak").c_str());
    if (std::rename(tmp.c_str(), path.c_str()) != 0) { err = "could not write " + path; return false; }
    return true;
}
bool Campaign::load(const std::string& path, World& lab, std::string& err) {
    std::ifstream f(path, std::ios::binary); std::string l; if (!f || !std::getline(f, l) || l.rfind("F3VB_TACTICS_SAVE", 0) != 0) { err = "not a F3VB Tactics save"; return false; }
    CampaignState s; std::vector<Actor> sq, re, pa; std::vector<Item> sk; std::set<std::string> dr, ds; std::vector<Item>* items = nullptr; int x = 0, y = 0; std::string mis, wst, lab_; std::vector<World::Options::Car> cr; std::set<int> cl; float wx = -1, wy = -1; bool end = false;
    while (std::getline(f, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        const auto v = split(l, '|'); if (v.empty()) continue;
        if (v[0] == "info" && v.size() > 3) mis = v[3];
        else if (v[0] == "pos" && v.size() > 3) { x = num(v[1]); y = num(v[2]); s.reputation = num(v[3]); if (v.size() > 4) s.hours = std::clamp(static_cast<float>(std::atof(v[4].c_str())), 0.f, 1e6f); if (v.size() > 6) { wx = static_cast<float>(std::atof(v[5].c_str())); wy = static_cast<float>(std::atof(v[6].c_str())); } }
        else if (v[0] == "label" && v.size() > 1) lab_ = v[1];
        else if (v[0] == "cells" && v.size() > 1) { for (const std::string& q : split(v[1], ';')) if (!q.empty()) cl.insert(std::clamp(num(q), 0, 65 * 34 - 1)); }
        else if (v[0] == "car" && v.size() > 3) { if (cr.size() < 2) cr.push_back({v[1], v[2], num(v[3])}); }
        else if (v[0] == "force" && v.size() > 1) s.encounters.push_back(v[1]);
        else if (v[0] == "world" && v.size() > 1) { for (int n = std::clamp(num(v[1]), 0, 2000000); n > 0 && std::getline(f, l); --n) wst += l + '\n'; }
        else if (v[0] == "var" && v.size() > 2) s.vars[v[1]] = v[2];
        else if (v[0] == "mission" && v.size() > 2) s.missions[v[1]] = v[2];
        else if (v[0] == "rtag" && v.size() > 2) { s.recruit_tags.push_back(v[1]); if (v[2] == "1") dr.insert(v[1]); }
        else if (v[0] == "stag" && v.size() > 2) { s.stock_tags.push_back(v[1]); if (v[2] == "1") ds.insert(v[1]); }
        else if (v[0] == "actor" && v.size() >= 15 + 7 + SK_COUNT) {
            Actor a; a.sheet = true; std::string e; if (!v[2].empty()) { lab.make_recruit(v[2], a, e); if (!e.empty()) a = Actor{}; }
            if (!a.fists.w) { Item it; if (lab.item_model("entities/weapons/punches/punchversion1.ent", it)) a.fists = it; }
            a.ent = v[2]; a.title = v[3]; a.key = v[4]; a.sprite_name = v[5]; a.level = std::clamp(num(v[6]), 1, 99); a.xp_total = static_cast<float>(num(v[7])); a.points = num(v[8]); a.hp = a.hp_max = std::clamp(num(v[9]), 1, 9999); a.ap = a.ap_max = static_cast<float>(std::clamp(num(v[10]), 1, 99)); a.sentry = std::clamp(num(v[13]), 0, 2); a.kills = num(v[14]);
            for (int i = 0; i < 7; ++i) a.special[i] = std::clamp(num(v[static_cast<std::size_t>(15 + i)]), 1, 20);
            for (int i = 0; i < SK_COUNT; ++i) { const std::string& q = v[static_cast<std::size_t>(22 + i)]; a.sk.extra[i] = std::clamp(num(q), 0, 500); a.sk.tag[i] = !q.empty() && q.back() == 't'; }
            { const std::size_t k = 22 + SK_COUNT; if (v.size() > k + 4) { a.build = Build{}; a.build.traits = static_cast<std::uint32_t>(num(v[k])); a.perks_due = std::clamp(num(v[k + 1]), 0, 50); a.age = num(v[k + 2]); a.female = v[k + 3] == "1"; for (const std::string& t : split(v[k + 4], ';')) { const std::size_t c = t.find(':'); if (c == std::string::npos) continue; for (int p = 0; p < PK_COUNT; ++p) if (t.substr(0, c) == perk_def(p).key) a.build.perk[p] = static_cast<std::uint8_t>(std::clamp(num(t.substr(c + 1)), 0, 9)); } if (v.size() > k + 7) { a.face = v[k + 5]; const auto c = split(v[k + 6], ';'); if (c.size() >= 15) for (int i = 0; i < 15; ++i) (i < 5 ? a.skin : i < 10 ? a.hair : a.tcol)[i % 5] = static_cast<float>(std::atof(c[static_cast<std::size_t>(i)].c_str())); if (v[k + 7].size() >= 3) { a.has_skin = v[k + 7][0] == '1'; a.has_hair = v[k + 7][1] == '1'; a.has_tcol = v[k + 7][2] == '1'; } } } } a.refresh(); { const std::size_t k = 22 + SK_COUNT + 8; if (v.size() > k) lab.set_status(a, v[k]); if (v.size() > k + 1) a.clock = static_cast<float>(std::atof(v[k + 1].c_str())); }
            a.inv.clear(); a.hand = num(v[11]); a.armour = num(v[12]); a.player = true; a.npc = false; a.group = 1; a.spr = nullptr; a.seq = nullptr;
            std::vector<Actor>& to = v[1] == "squad" ? sq : v[1] == "party" ? pa : re; to.push_back(std::move(a)); items = &to.back().inv;
        }
        else if (v[0] == "stock") items = &sk;
        else if (v[0] == "item" && v.size() > 4 && items) { Item it; if (lab.item_model(v[1], it)) { it.ent = v[1]; it.count = std::clamp(num(v[2]), 1, 99999); it.loaded = std::clamp(num(v[3]), 0, 9999); it.tag = v[4]; } else { it.title = v[1]; it.ent = v[1]; } if (v.size() > 5 && it.w && !v[5].empty()) { Item mo; if (lab.item_model(v[5], mo)) { mo.ent = v[5]; load_ammo(it, mo); } } items->push_back(it); }
        else if (v[0] == "end") end = true;
    }
    if (!end || sq.empty()) { err = "damaged save"; return false; }
    dr.insert("mission00");
    for (auto* q : {&sq, &re, &pa}) for (Actor& a : *q) { if (a.hand >= static_cast<int>(a.inv.size())) a.hand = -1; if (a.armour >= static_cast<int>(a.inv.size())) a.armour = -1; }
    st = std::move(s); cars = std::move(cr); squad = std::move(sq); reserve = std::move(re); stock = std::move(sk); done_r_ = std::move(dr); done_s_ = std::move(ds); px = x; py = y; mission = mis; world_state = std::move(wst); party = std::move(pa); label = lab_; for (Place& p : places) if (p.special) { p.x = p.y = 0; const auto i = st.vars.find("f3vb_at_" + p.name); if (i != st.vars.end()) { p.x = num(i->second); const std::size_t c = i->second.find(','); if (c != std::string::npos) p.y = num(i->second.substr(c + 1)); } } cells = std::move(cl); fx = wx < 0 ? static_cast<float>(x) : wx; fy = wy < 0 ? static_cast<float>(y) : wy; look_around(fx, fy); active = true; return true;
}
std::string Campaign::summary(const std::string& path) { std::ifstream f(path, std::ios::binary); std::string l; if (!f || !std::getline(f, l) || l.rfind("F3VB_TACTICS_SAVE", 0) != 0 || !std::getline(f, l)) return ""; const auto v = split(trim(l), '|'); return v.size() > 3 ? v[1] + "  Lv " + v[2] + (v[3].empty() ? "" : "  -  " + v[3]) : ""; }

}  // namespace ft
