// v24.1: ver ft_script.h. Codigo NOSSO.
#include "ft_script.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "ft_world.h"

namespace ft {
namespace {
struct Rd {                                                        // leitor pequeno com limite (arquivo quebrado nao derruba)
    const Bytes& d; std::size_t o = 0; bool bad = false;
    bool need(std::size_t n) { if (o + n > d.size() || o + n < o) { bad = true; return false; } return true; }
    int u8() { return need(1) ? d[o++] : 0; }
    std::uint32_t u32() { if (!need(4)) return 0; const std::uint32_t v = d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | (static_cast<std::uint32_t>(d[o + 3]) << 24); o += 4; return v; }
    float f32() { const std::uint32_t v = u32(); float f; std::memcpy(&f, &v, 4); return f == f ? f : 0.f; }
    std::string str() { const std::uint32_t n = u32(); if (n > 4096 || !need(n)) { bad = true; return {}; } std::string s(d.begin() + static_cast<std::ptrdiff_t>(o), d.begin() + static_cast<std::ptrdiff_t>(o + n)); o += n; return s; }
    bool tag(const char* t) { const std::size_t k = std::strlen(t) + 1; if (!need(k) || std::memcmp(&d[o], t, k) != 0) { bad = true; return false; } o += k; while (o < d.size() && d[o]) ++o; ++o; return o <= d.size(); }   // <nome>\0versao\0
};
std::size_t find_tag(const Bytes& d, const char* t, std::size_t from) { const std::size_t k = std::strlen(t) + 1; if (from >= d.size()) return std::string::npos; const auto i = std::search(d.begin() + static_cast<std::ptrdiff_t>(from), d.end(), t, t + k); return i == d.end() ? std::string::npos : static_cast<std::size_t>(i - d.begin()); }
bool same(const std::string& a, const std::string& b) { return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return (x >= 'A' && x <= 'Z' ? x + 32 : x) == (y >= 'A' && y <= 'Z' ? y + 32 : y); }); }
// campos dos gatilhos: 9/4/19/21/26 = texto; 17 = grupo; 18/22 = comparacao; 20 = dois textos
int player_of(const Esh& p, const char* k) { const Prop* q = p.find(k); return q && q->v.size() >= 2 ? q->v[1] : -1; }
Cmp cmp_of(const Esh& p, const char* k) { Cmp c; const Prop* q = p.find(k); if (q && q->v.size() >= 5) { c.op = q->v[0]; c.lo = q->v[1] | (q->v[2] << 8); c.hi = q->v[3] | (q->v[4] << 8); } return c; }
bool flag(const Esh& p, const char* k, bool def) { const Prop* q = p.find(k); return q && !q->v.empty() ? q->v[0] != 0 : def; }
void two(const Esh& p, const char* k, std::string& a, std::string& b) { a = "Alive"; const Prop* q = p.find(k); if (!q) return; Rd r{q->v}; a = r.str(); b = r.str(); }
}  // namespace

const Zone* Script::zone(const std::string& n) const { for (const Zone& z : zones) if (same(z.name, n)) return &z; return nullptr; }
const Speech* Script::node(const std::string& n) const { for (const Speech& s : speech) if (same(s.name, n)) return &s; return nullptr; }
int Script::team(const std::string& n) const {
    for (std::size_t i = 0; i < teams.size(); ++i) if (same(teams[i], n)) return static_cast<int>(i);
    if (same(n, "PCs") || same(n, "BOS") || same(n, "Player") || same(n, "Human")) return team_of.size() > 1 ? team_of[1] : -1;   // nome antigo do time da pessoa
    return -1;
}

bool read_script(const Bytes& f, Script& s, std::string& err) {
    s = Script{};
    Rd h{f}; if (!h.tag("<world>")) { err = "nao e um .mis"; return false; }
    h.u32(); const std::uint32_t size = h.u32(); if (h.bad || size > (512u << 20)) { err = ".mis invalido"; return false; }
    Bytes d; if (!inflate_zlib(f.data() + h.o, f.size() - h.o, d, size, err)) return false;
    // cabecalho: arquivo de falas (o unico texto que comeca com "locale/") e o mini mapa
    { const std::size_t m = find_tag(d, "<mapManager>", 0); const char* k = "locale/"; const auto i = std::search(d.begin(), d.begin() + static_cast<std::ptrdiff_t>(std::min(m, std::min<std::size_t>(d.size(), 4096))), k, k + 7);
      const std::size_t p = static_cast<std::size_t>(i - d.begin()); if (p >= 4 && p + 7 < std::min<std::size_t>(d.size(), 4096)) { Rd r{d, p - 4}; s.speech_file = r.str(); }
      std::size_t z = find_tag(d, "<zar>", 0); if (z != std::string::npos && z < m) { std::string e; if (!read_zar(d.data(), d.size(), z, s.minimap, e)) s.minimap = Zar{}; } }
    std::size_t at = find_tag(d, "<entity_file>", 0); if (at == std::string::npos) at = 0;
    for (std::size_t o = find_tag(d, "<world_zone>", at); o != std::string::npos; o = find_tag(d, "<world_zone>", o + 8)) { Rd r{d, o}; r.tag("<world_zone>"); r.f32(); r.f32(); r.f32(); Zone z; z.name = r.str(); float a[6]; for (float& v : a) v = r.f32() * 4.f; if (r.bad) break; for (int i = 0; i < 3; ++i) { z.lo[i] = std::min(a[i], a[i + 3]); z.hi[i] = std::max(a[i], a[i + 3]); } s.zones.push_back(z); }
    const std::size_t team0 = find_tag(d, "<Team>", at);
    for (std::size_t o = find_tag(d, "<Player>", at); o != std::string::npos && o < team0; o = find_tag(d, "<Player>", o + 8)) { Rd r{d, o}; r.tag("<Player>"); s.players.push_back(r.str()); s.control.push_back(static_cast<int>(r.u32())); const std::size_t q = find_tag(d, "<PInfoH>", r.o); s.team_of.push_back(q != std::string::npos && q + 24 < d.size() ? d[q + 24] : 0); if (r.bad) break; }
    for (std::size_t o = team0; o != std::string::npos && s.teams.size() < 64; o = find_tag(d, "<Team>", o + 6)) { Rd r{d, o}; r.tag("<Team>"); s.teams.push_back(r.str()); if (r.bad) break; }
    std::size_t sp = find_tag(d, "<speechList>", team0 == std::string::npos ? at : team0);
    const std::size_t n = s.teams.size(); s.align.assign(n, std::vector<int>(n, 0));
    if (sp != std::string::npos && n && sp >= n * n) for (std::size_t i = 0; i < n; ++i) for (std::size_t j = 0; j < n; ++j) s.align[i][j] = static_cast<std::int8_t>(d[sp - n * n + i * n + j]);
    if (sp != std::string::npos) {
        Rd r{d, sp}; r.tag("<speechList>"); const std::uint32_t c = r.u32();
        for (std::uint32_t i = 0; i < c && i < 4096 && !r.bad; ++i) { if (!r.tag("<speech_node>")) break; Speech q; q.window = r.u8() != 0; q.name = r.str(); for (int k = 0; k < 6; ++k) { Speech::Line l; l.key = r.str(); l.event = r.str(); if (!l.key.empty() && l.key != "None") q.lines.push_back(l); } q.event = r.str(); if (!r.bad) s.speech.push_back(q); }
    }
    for (std::size_t o = find_tag(d, "<mnob>", sp == std::string::npos ? at : sp); o != std::string::npos; o = find_tag(d, "<mnob>", o + 6)) { Rd r{d, o}; r.tag("<mnob>"); MapMark m; m.x = static_cast<int>(r.u32()); m.y = static_cast<int>(r.u32()); m.key = r.str(); m.kind = static_cast<int>(r.u32()); m.radius = static_cast<int>(r.u32()); if (r.bad) break; s.marks.push_back(m); }
    std::size_t after = 0; for (std::size_t o = find_tag(d, "<ambientSound>", at); o != std::string::npos; o = find_tag(d, "<ambientSound>", o + 14)) {
        Rd r{d, o}; r.tag("<ambientSound>"); Ambient a; a.name = r.str(); r.u32(); r.u8(); std::uint32_t k = r.u32(); if (k > 64) break; for (; k && !r.bad; --k) a.files.push_back(r.str()); a.placed = r.u8() != 0; for (float& v : a.p) v = r.f32() * 4.f; a.near_m = static_cast<int>(r.u32()); a.far_m = static_cast<int>(r.u32()); a.volume = static_cast<int>(r.u32()); a.var_vol = r.f32(); a.var_pitch = r.f32(); a.loop = r.u8() != 0; a.wait_lo = static_cast<int>(r.u32()); a.wait_hi = static_cast<int>(r.u32()); a.timed = (r.u32() & 4) != 0; if (!r.need(17)) break; r.o += 17; a.day = r.u8() != 0;
        a.zone = r.str(); k = r.u32(); if (k > 256) break; for (; k && !r.bad; --k) a.except.push_back(r.str()); if (r.bad) break; after = r.o; s.ambient.push_back(std::move(a)); }
    if (after || sp != std::string::npos) {      // a musica vem logo depois: nome, quantas pecas curtas, nomes
        static const char kM[] = "MX_ENV"; const auto it = std::search(d.begin() + static_cast<std::ptrdiff_t>(after ? after : sp), d.end(), kM, kM + 6); const std::size_t p = static_cast<std::size_t>(it - d.begin()); if (it != d.end() && p >= 4) { Rd r{d, p - 4}; const std::string m = r.str(); std::uint32_t k = r.u32(); if (!r.bad && m.size() < 40 && k < 32) { s.music = m; for (; k && !r.bad; --k) s.stings.push_back(r.str()); if (r.bad) s.stings.clear(); } } }
    const std::size_t tm = find_tag(d, "<TriggerManager>", at); if (tm == std::string::npos) return true;
    Rd r{d, tm}; r.tag("<TriggerManager>"); const std::uint32_t c = r.u32();
    for (std::uint32_t i = 0; i < c && !r.bad; ++i) {
        if (!r.tag("<Trigger>")) break;
        Trigger t; t.name = r.str(); r.f32(); if (!r.need(6)) break; t.repeat = d[r.o + 5] != 0; r.o += 6;
        for (std::vector<Trigger::Step>* v : {&t.actions, &t.conds}) { const std::uint32_t k = r.u32(); for (std::uint32_t j = 0; j < k && !r.bad; ++j) { Trigger::Step q; q.kind = r.str(); std::string e; if (r.bad || !q.p.parse(d.data(), d.size(), r.o, e)) { r.bad = true; break; } v->push_back(std::move(q)); } }
        if (!r.bad) s.triggers.push_back(std::move(t));
    }
    if (r.bad) { err = "gatilhos quebrados"; return false; }
    return true;
}

// ------------------------------------------------------------------------------------------------ rodar
Director::Director(World& w, Script& s, CampaignState& c) : w_(w), s_(s), c_(c) { done_.assign(s.triggers.size(), 0); again_.assign(s.triggers.size(), 0.f);
    // v24.2: mapa sem "Toggle Exit Grids" (encontros, caravanas, especiais) ja nasce com a saida aberta: a missao Z23 pede "All Alive at Exit Grid" e nunca liga a grade
    bool toggles = false; for (const Trigger& t : s.triggers) for (const Trigger::Step& a : t.actions) { toggles |= a.kind == "Toggle Exit Grids"; free_exit_ |= a.kind == "End Mission" || a.kind == "Goto Mission"; }
    exits_on = !toggles; free_exit_ = !free_exit_;
}

std::string Director::line(const std::string& k) const { const auto i = text.find(low(k)); if (i != text.end()) return i->second; const auto j = w_.text.find(low(k)); return j == w_.text.end() ? std::string() : j->second; }
UiEv& Director::post(UiEv::Kind k, const std::string& key, bool blocking) { UiEv e; e.kind = k; e.key = key; e.text = line(key); e.blocking = blocking; e.id = next_id_++; if (blocking) open_.push_back(e.id); ui.push_back(std::move(e)); return ui.back(); }
void Director::close(int id) { open_.erase(std::remove(open_.begin(), open_.end(), id), open_.end()); }
void Director::spoke(const std::string& node, const std::string& ev) { if (!node.empty()) events_.push_back(low(node)); if (!ev.empty()) events_.push_back(low(ev)); }

std::string Director::say_node(int a, const std::string& name, bool force) {
    const Speech* n = s_.node(name); if (!n || n->lines.empty()) return {};
    const Speech::Line l = n->lines[static_cast<std::size_t>(w_.random(0, static_cast<float>(n->lines.size()) - 0.01f))];
    std::string t = line(l.key); spoke(n->name, l.event); if (!n->event.empty()) spoke("", n->event); if (t.empty()) t = force ? l.key : "";
    if (t.empty()) return {};
    if (n->window) { UiEv& e = post(UiEv::TALK, l.key, true); e.text = t; e.unit = a; return {}; }
    return t;
}
bool Director::talk(int i) {
    Actor& a = w_.actors[static_cast<std::size_t>(i)]; if (a.dead || a.say_click.empty()) return false;
    const std::string t = say_node(i, a.say_click, true); if (!t.empty()) w_.say(i, t);
    return true;
}

int Director::quantity(const std::string& type, const std::string& attr, const std::function<bool(int)>& who, const std::string& tag, const std::string& place, bool inside) const {
    const Zone* z = place.empty() || same(place, "Anywhere") ? nullptr : s_.zone(place);
    auto in = [&](const V3& p) { return !z || z->has(p.x, p.y, p.z) == inside; };
    int n = 0, best = 1 << 20; bool any = false;
    for (const Actor& a : w_.actors) {
        if (!who(a.id)) continue;
        if (type == "Alive") { if (!a.dead && in(a.p)) ++n; }
        else if (type == "Deaths") { if (a.dead && !a.born_dead && in(a.p)) ++n; }
        else if (type == "Kills") n += a.kills;
        else if (type == "IsAlert") { if (!a.dead && (a.foe >= 0 || a.alert > 0)) ++n; }
        else if (type == "Attribute") { any = true; best = std::min(best, attr == "hitPoints" ? (a.dead ? 0 : std::max(1, a.hp * 100 / std::max(1, a.hp_max))) : a.skill_of(attr)); }
        else if (type == "ItemsTagged") { if (!a.dead) for (const Item& i : a.inv) if (same(i.tag, attr)) n += std::max(1, i.count); }
        else if (type == "ItemsTaggedEquipped") { if (a.hand >= 0 && a.hand < static_cast<int>(a.inv.size()) && same(a.inv[static_cast<std::size_t>(a.hand)].tag, attr)) ++n; }
        else if (type == "Selected") { if (a.id == w_.player) ++n; }
    }
    if (!tag.empty()) for (const Object& o : w_.objs) if (o.kind != Object::CORPSE && same(o.tag, tag)) {      // alvo que e um objeto (alambique, gerador, porta)
        const bool dead = o.broken || o.gone;
        if (type == "Alive") { if (!dead && in(o.p)) ++n; } else if (type == "Deaths") { if (dead) ++n; } else if (type == "Attribute") { any = true; best = std::min(best, dead ? 0 : o.hp); }
        else if (type == "ItemsTagged") for (const Item& i : o.items) if (same(i.tag, attr)) n += std::max(1, i.count);
    }
    if (type == "Reputation") return c_.reputation;
    if (type == "Attribute") return any ? best : 1 << 20;
    return n;
}

Director::Want Director::want(const Trigger::Step& c) const {
    Want w; const Esh& p = c.p; w.var = low(p.str("Variable")); w.value = p.str("is Value"); w.camp = flag(p, "Campaign", false); w.event = low(p.str("Speech Event was")); w.unit = low(p.str("Unit")); w.state = flag(p, "ScriptState", true); w.timer = low(p.str("Timer")); w.place = p.str("at"); if (same(w.place, "Anywhere")) w.place.clear(); w.inside = flag(p, "inLocation", true);
    if (c.kind.rfind("Quantity - ", 0) == 0) { two(p, "type", w.type, w.attr); w.cmp = cmp_of(p, "has"); w.group = player_of(p, "Player"); if (c.kind == "Quantity - Player Kills") w.group = player_of(p, "of Player"); if (c.kind == "Quantity - Team") { w.group = -100 - s_.team(p.str("Team")); } }
    if (c.kind == "Timer") w.cmp = cmp_of(p, "is"); if (c.kind == "Can See") w.group = player_of(p, "Player2"); return w;
}
bool Director::holds(const Trigger::Step& c) {
    const std::string& k = c.kind; const Esh& p = c.p;
    if (k == "Always") return true;
    if (k == "Never") return false;
    if (k == "Variable") { const auto& m = flag(p, "Campaign", false) ? c_.vars : vars; const auto i = m.find(low(p.str("Variable"))); const std::string v = p.str("is Value"); if (i == m.end()) return same(v, "False") || same(v, "f") || v.empty();      // v24.2: variavel nunca posta = False (10 condicoes do jogo so fazem sentido assim: "Front Alarm" da missao 3)
        return same(i->second, v); }
    if (k == "Speech Occured") { const std::string e = low(p.str("Speech Event was")); for (const std::string& i : heard_) if (i == e) return true; return false; }
    if (k.rfind("Quantity - ", 0) == 0 && k != "Quantity - Player Kills") {
        std::string ty, at; two(p, "type", ty, at); const Cmp q = cmp_of(p, "has"); const std::string place = p.str("at"); const bool in = flag(p, "inLocation", true);
        if (k == "Quantity - Unit") { const std::string u = p.str("Unit"); if (!w_.has_tag(u)) return false; return q.ok(quantity(ty, at, [&](int a) { return same(w_.actors[static_cast<std::size_t>(a)].tag, u); }, u, place, in)); }
        if (k == "Quantity - Player") { const int g = player_of(p, "Player"); return g >= 0 && q.ok(quantity(ty, at, [&](int a) { return w_.actors[static_cast<std::size_t>(a)].group == g; }, "", place, in)); }
        const int t = s_.team(p.str("Team")); return t >= 0 && q.ok(quantity(ty, at, [&](int a) { return w_.actors[static_cast<std::size_t>(a)].team == t; }, "", place, in));
    }
    if (k == "Quantity - Player Kills") { const int g = player_of(p, "Player"); int n = 0; const int v = player_of(p, "of Player"); for (const Actor& a : w_.actors) if (a.dead && !a.born_dead && a.group == v && a.killer >= 0 && w_.actors[static_cast<std::size_t>(a.killer)].group == g) ++n; return cmp_of(p, "has killed").ok(n); }
    if (k == "Object Script State") { const bool want = flag(p, "ScriptState", true); const std::string u = p.str("Unit"); for (const Object& o : w_.objs) if (same(o.tag, u)) return o.state() == want; return false; }
    if (k == "All Alive at Exit Grid") { if (!exits_on) return false; int n = 0; for (int i : w_.squad) { const Actor& a = w_.actors[static_cast<std::size_t>(i)]; if (a.dead || a.vehicle) continue; ++n; if (!w_.at_exit(a.p)) return false; } return n > 0; }
    if (k == "Can See") {
        const int a = player_of(p, "Player1"), b = player_of(p, "Player2");       // "alcance de 100 metros, sem linha de visao" (EDITOR_README)
        for (const Actor& x : w_.actors) if (x.group == a && !x.dead && !x.off) for (const Actor& y : w_.actors) if (y.group == b && !y.dead && !y.off && std::hypot(x.p.x - y.p.x, x.p.z - y.p.z) < 400.f) return true;
        return false;
    }
    if (k == "Timer") { const auto i = timers.find(low(p.str("Timer"))); return i != timers.end() && cmp_of(p, "is").ok(static_cast<int>(std::floor(i->second.t))); }
    // v24.3: as quatro que faltavam
    if (k == "Gui Open") { const std::string g = low(p.str("Gui")); return !gui.empty() && (same(gui, g) || (g.empty() && same(gui, "Inventory"))); }      // tutorial: a janela que a pessoa abriu (sem nome = a mochila)
    if (k == "Skill Use Occured") { const std::string s = low(p.str("used Skill")); return std::find(skills_now_.begin(), skills_now_.end(), s) != skills_now_.end(); }
    if (k == "Main Actor Alive") { const int h = w_.hero; return h >= 0 && h < static_cast<int>(w_.actors.size()) && !w_.actors[static_cast<std::size_t>(h)].dead; }
    if (k == "MP - Game Timed Out") return time_limit > 0 && now_ > time_limit;
    if (k.rfind("MP - ", 0) == 0) return false;
    if (std::find(unknown.begin(), unknown.end(), "SE " + k) == unknown.end()) unknown.push_back("SE " + k);
    return false;
}

bool Director::act(const Trigger::Step& a, Run& r) {
    const std::string& k = a.kind; const Esh& p = a.p;
    auto each = [&](const std::string& tag, auto&& f) { for (Actor& x : w_.actors) if (same(x.tag, tag)) f(x); };
    auto group = [&](int g, auto&& f) { for (Actor& x : w_.actors) if (x.group == g && !x.player) f(x); };
    const int g = player_of(p, "Player");
    if (k == "Set Variable") { (flag(p, "Campaign", false) ? c_.vars : vars)[low(p.str("Variable"))] = p.str("Value"); }
    else if (k == "Wait") { if (r.wait <= 0) { r.wait = std::max(0.05f, static_cast<float>(p.num("Duration (secs)", 0))); if (!flag(p, "blocking", false)) r.wait = 0.05f; return false; } }
    else if (k == "Set Random Speech") each(p.str("Set Random Speech for Unit"), [&](Actor& x) { x.say_random = p.str("to"); x.say_t = w_.time + w_.random(1, 5); });
    else if (k == "Set Click Speech") each(p.str("Set Click Speech for Unit"), [&](Actor& x) { x.say_click = p.str("to"); });
    else if (k == "Force Speech") {
        const std::string node = p.str("will use speech node"), unit = p.str("Unit"); bool said = false;
        for (std::size_t i = 0; i < w_.actors.size() && !said; ++i) if (same(w_.actors[i].tag, unit) && !w_.actors[i].dead) { const std::string t = say_node(static_cast<int>(i), node, true); if (!t.empty()) w_.say(static_cast<int>(i), t); said = true; if (t.empty() && !open_.empty()) r.block = open_.back(); }
        if (r.block) return true;
    }
    else if (k == "Display World Text") { UiEv& e = post(UiEv::TEXT, p.str("Text Label"), true); r.block = e.id; }
    else if (k == "Toggle Exit Grids") { exits_on = flag(p, "Exit Grids On", false); if (exits_on) w_.log.push_back("@exit"); }
    else if (k == "Add Experience To Player") w_.give_xp(p.num("XP amount"));
    else if (k == "Add Experience") each(p.str("Set Unit"), [&](Actor& x) { if (x.player) w_.give_xp(p.num("XP amount")); });
    else if (k == "Player Move State - WayPoint") w_.group_state(g, "Waypoints", p.str("First Point"));
    else if (k == "Player Move State - Stationary") w_.group_state(g, "Stationary", p.str("At"));
    else if (k == "Player Move State - Deactivate") w_.group_state(g, "Deactivate", "");
    else if (k == "Player Move State - Follow") w_.group_state(g, "Follow", p.str("Follow"));
    else if (k == "Player Move State - Flee") w_.group_state(g, "Flee", "");
    else if (k == "Player Priority - Move State") group(g, [&](Actor& x) { x.move_prio = p.num("level (0-10)"); });
    else if (k == "Player Priority - Aggression") group(g, [&](Actor& x) { x.aggression = p.num("Level (0-10)"); });
    else if (k == "Player Priority - Mobility") group(g, [&](Actor& x) { x.mobility = p.num("Level (0-10)"); });
    else if (k == "Player Priority - Kill Unit") { const std::string u = p.str("Kill Unit"); int t = -1; for (const Actor& x : w_.actors) if (same(x.tag, u) && !x.dead) t = x.id; if (t >= 0) group(g, [&](Actor& x) { x.foe = t; x.alert = 60; x.last_seen = w_.actors[static_cast<std::size_t>(t)].p; }); }
    else if (k == "Player Priority - Kill Player") { const int v = player_of(p, "Kill Player"); group(g, [&](Actor& x) { float bd = 1e9f; for (const Actor& y : w_.actors) if (y.group == v && !y.dead && !y.off) { const float d = std::hypot(x.p.x - y.p.x, x.p.z - y.p.z); if (d < bd) { bd = d; x.foe = y.id; x.alert = 60; x.last_seen = y.p; } } }); }
    else if (k == "Set Team Alignment Matrix") { const int x = s_.team(p.str("Change")), y = s_.team(p.str("Alignment towards")); if (x >= 0 && y >= 0) { s_.align[static_cast<std::size_t>(x)][static_cast<std::size_t>(y)] = p.num("to (-10enemy..0neutral..10friend)"); w_.refresh_sides(); } }
    else if (k == "Change Team") { const int t = s_.team(p.str("Team")); if (t >= 0 && g >= 0) { for (Actor& x : w_.actors) if (x.group == g) { x.team = t; x.angry = false; } if (static_cast<std::size_t>(g) < s_.team_of.size()) s_.team_of[static_cast<std::size_t>(g)] = t; w_.refresh_sides(); } }
    else if (k == "Change Player") { const int to = player_of(p, "to Player"); const std::string u = p.str("Change Unit"); for (std::size_t i = 0; i < w_.actors.size(); ++i) if (same(w_.actors[i].tag, u)) w_.join(static_cast<int>(i), to); }
    else if (k == "Set object script state") { const bool on = flag(p, "Object State", true); w_.object_state(p.str("Set Unit"), on); }
    else if (k == "Lock/Unlock Door") { const bool lock = flag(p, "LockState", true); const std::string u = p.str("Door"); for (std::size_t i = 0; i < w_.objs.size(); ++i) if (same(w_.objs[i].tag, u)) w_.lock(static_cast<int>(i), lock); }
    else if (k == "Kill Entity") { const std::string u = p.str("Set Unit"); w_.kill_tag(u, p.str("Death Type")); }
    else if (k == "Zone of death") { const Zone* z = s_.zone(p.str("Location")); const bool out = flag(p, "Outside location", false); if (z) for (std::size_t i = 0; i < w_.actors.size(); ++i) { const Actor& x = w_.actors[i]; if (!x.dead && !x.off && z->has(x.p.x, x.p.y, x.p.z) != out) w_.kill(static_cast<int>(i), p.str("Death Type")); } }
    else if (k == "Add Objective") { const std::string o = p.str("Add Objective"); bool has = false; for (const Objective& q : objectives) has |= same(q.key, o); if (!has) { objectives.push_back({o, false}); post(UiEv::OBJECTIVE, o, false); } }
    else if (k == "Complete Objective") { const std::string o = p.str("Complete Objective"); for (Objective& q : objectives) if (same(q.key, o) && !q.done) { q.done = true; post(UiEv::OBJECTIVE_DONE, o, false); } }
    else if (k == "Set Death Text") death_text = p.str("Set Death Text to");
    else if (k == "Add text to Debrief text list") debrief.push_back(p.str("Keyname"));
    else if (k == "Display Debrief window and text") { UiEv& e = post(UiEv::DEBRIEF, "", true); e.text.clear(); for (const std::string& q : debrief) { const std::string t = line(q); if (!t.empty()) e.text += (e.text.empty() ? "" : "\n\n") + t; } r.block = e.id; }
    else if (k == "End Mission") { ended = p.str("Exit to", "World Map"); post(UiEv::END, ended, false); }
    else if (k == "Goto Mission") { next_mission = low(p.str("mission key")); if (ended.empty()) { ended = "World Map"; post(UiEv::END, ended, false); } }      // v24.2: tambem termina a missao (24 -> 25 -> 26 nao tem outro fim)
    else if (k == "Mission Complete") c_.missions[low(p.str("Complete Mission"))] = "Done";
    else if (k == "Open Mission") { std::string& m = c_.missions[low(p.str("Open Mission"))]; if (m != "Done") m = "Open"; }
    else if (k == "Set Mission State") { std::string& m = c_.missions[low(p.str("Set Mission"))]; if (m != "Done") m = p.str("State", "Visited"); }
    else if (k == "Modify RecruitPool list") { const std::string t = low(p.str("Tagname")); if (std::find(c_.recruit_tags.begin(), c_.recruit_tags.end(), t) == c_.recruit_tags.end()) c_.recruit_tags.push_back(t); }
    else if (k == "Add items to QuarterMaster list") { const std::string t = low(p.str("Tagname")); if (std::find(c_.stock_tags.begin(), c_.stock_tags.end(), t) == c_.stock_tags.end()) c_.stock_tags.push_back(t); }
    else if (k == "Set Random Encounter Enable") { if (flag(p, "Enabled to", false)) c_.encounters.push_back(low(p.str("Set Random Encounter"))); }
    else if (k == "Add Reputation") c_.reputation += p.num("Reputation Amount");
    else if (k == "Play Wav") { std::string f = low(p.str("Filename")); V3 at{}; bool have = false; each(p.str("Set Unit"), [&](Actor& x) { at = x.p; have = true; }); for (const Object& o : w_.objs) if (!have && same(o.tag, p.str("Set Unit"))) { at = o.p; have = true; } w_.sounds.push_back({f, at, 1.f, !have}); }
    else if (k == "Center View") { const std::string u = p.str("on Unit"); UiEv& e = post(UiEv::CENTER, u, false); bool have = false; each(u, [&](Actor& x) { e.x = x.p.x; e.y = x.p.y; e.z = x.p.z; e.unit = x.id; have = true; }); for (const Object& o : w_.objs) if (!have && same(o.tag, u)) { e.x = o.p.x; e.y = o.p.y; e.z = o.p.z; have = true; } if (!have) ui.pop_back(); }
    else if (k == "Give Item from NPC to Human" || k == "Give Item from Human to NPC") w_.hand_over(p.str("Unit"), p.str("Item"), k == "Give Item from NPC to Human");
    else if (k == "Play Bink Movie") { UiEv& e = post(UiEv::MOVIE, p.str("Archive Title Key"), true); e.arg = low(p.str("Bink File")); r.block = e.id; }
    else if (k == "Set Timer") { Timer& t = timers[low(p.str("to Timer"))]; const Prop* q = p.find(""); Cmp c; c.op = 0; if (q && q->v.size() >= 5) { c.op = q->v[0]; c.lo = q->v[1] | (q->v[2] << 8); c.hi = q->v[3] | (q->v[4] << 8); } const float v = static_cast<float>(std::max(c.lo, 0)); t.t = c.op == 1 ? t.t + v : c.op == 2 ? t.t - v : v; t.down = flag(p, "Decending", true); t.run = true; }
    else if (k == "Stop Timer") { timers[low(p.str("Timer"))].run = !flag(p, "Stop", true); }
    else if (k == "Show Timer") timers[low(p.str("Timer"))].show = flag(p, "Show", false);
    else if (k == "Jam/Unjam Minimap") minimap_ok = !flag(p, "Jam State", true);
    else if (k == "Start Combat Mode") w_.start_combat();
    else if (k == "MP - Team Victory") { winner = p.str("Winning Team"); ended = "MP"; post(UiEv::END, ended, false); }
    else if (k == "MP - Team with The Most Wins" || k == "MP - Team Meeting Condition Wins") {}      // quem conta os itens e decide e a partida (ft_match.cpp)
    else if (k == "Brain Extraction") { for (int i : w_.squad) if (Actor& a = w_.actors[static_cast<std::size_t>(i)]; !a.dead) a.stun = 30; }      // a pessoa entrega o cerebro ao Calculator: o personagem para, o final vem nos filmes
    else if (std::find(unknown.begin(), unknown.end(), "FAZ " + k) == unknown.end()) unknown.push_back("FAZ " + k);
    return true;
}

void Director::start() { update(0.f); }
void Director::update(float dt) {
    now_ += dt; for (auto& i : timers) if (i.second.run) i.second.t += i.second.down ? -dt : dt;
    if (ended.empty()) {
        t_ -= dt; if (t_ <= 0) {
            t_ = 0.25f;
            heard_.swap(events_); events_.clear(); skills_now_.swap(skills_); skills_.clear();
            for (std::size_t i = 0; i < s_.triggers.size(); ++i) {
                const Trigger& t = s_.triggers[i]; if (t.actions.empty() || (done_[i] && (!t.repeat || done_[i] == 2 || again_[i] > now_))) continue;
                if (t.conds.empty() && !same(t.name, "before_first_tick")) continue;
                bool ok = true; for (const Trigger::Step& c : t.conds) if (!holds(c)) { ok = false; break; }
                if (!ok) continue;
                done_[i] = 2; ++fired; trace.push_back(t.name); runs_.push_back({i, 0, 0, 0});
                // roda ja o que nao espera: um gatilho pode ligar a variavel que o proximo olha (a ordem do arquivo vale)
                Run& r = runs_.back(); while (r.step < t.actions.size() && !r.block && r.wait <= 0) { if (act(t.actions[r.step], r)) ++r.step; else break; }
            }
            heard_.clear();
            if (free_exit_ && ended.empty() && exits_on && !w_.tb.on) {        // sem gatilho de fim: sair pela grade leva ao mapa-mundi (depois de ter pisado fora dela)
                int n = 0; bool all = true; for (int i : w_.squad) { const Actor& a = w_.actors[static_cast<std::size_t>(i)]; if (a.dead || a.vehicle) continue; ++n; all &= w_.at_exit(a.p); }
                if (n && !all) out_ = true; else if (n && all && out_) { ended = "World Map"; post(UiEv::END, ended, false); }
            }
        }
        for (std::size_t j = 0; j < runs_.size();) {
            Run& r = runs_[j]; const Trigger& t = s_.triggers[r.trig];
            if (r.block && std::find(open_.begin(), open_.end(), r.block) == open_.end()) r.block = 0;
            if (r.wait > 0) { r.wait -= dt; if (r.wait <= 0) { r.wait = 0; ++r.step; } }
            while (r.step < t.actions.size() && !r.block && r.wait <= 0 && ended.empty()) { if (act(t.actions[r.step], r)) ++r.step; else break; }
            if (r.step >= t.actions.size() && !r.block && r.wait <= 0) { done_[r.trig] = 1; again_[r.trig] = now_ + 1.f; runs_.erase(runs_.begin() + static_cast<std::ptrdiff_t>(j)); } else ++j;
        }
    }
}

// "Pular a missao" do menu: aplica de todos os gatilhos so os passos que mexem na campanha. Existe porque a versao e experimental: um gatilho
// que falhe nao pode prender a campanha inteira.
void Director::skip() {
    static const char* kinds[] = {"Mission Complete", "Open Mission", "Set Mission State", "Modify RecruitPool list", "Add items to QuarterMaster list"};
    for (const Trigger& t : s_.triggers) for (const Trigger::Step& a : t.actions) for (const char* k : kinds) if (a.kind == k) { Run r; act(a, r); }
}

}  // namespace ft
