// v24.3: o World pela rede. Quem hospeda simula tudo; os outros mandam ORDENS ("move 3 ...") e recebem QUADROS com o que mudou.
//   put_frame   (quem hospeda) relogio, turno, placar, atores e objetos que mudaram desde o ultimo quadro, sons, efeitos, tiros e numeros novos
//   get_frame   (cliente) poe isso no mundo dele, que foi aberto do mesmo mapa: os indices de atores e objetos sao os mesmos
//   puppet_update  so anima e desliza ate a posicao que chegou; nenhuma regra roda no cliente
// Codigo e formato NOSSOS. Nada do que chega e usado sem conferir o indice e o tamanho.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "../net.h"
#include "ft_world.h"

namespace ft {
namespace {
using f3v::NetIn; using f3v::NetOut;
std::uint64_t hash(const std::vector<std::uint8_t>& d) { std::uint64_t h = 1469598103934665603ull; for (std::uint8_t b : d) { h ^= b; h *= 1099511628211ull; } return h ? h : 1; }
void pv(NetOut& o, V3 p) { o.f32(p.x).f32(p.y).f32(p.z); }
V3 v3(NetIn& i) { V3 p; p.x = i.f32(); p.y = i.f32(); p.z = i.f32(); return p; }
int seq_at(const Sprite* s, const Seq* q) { if (!s || !q) return 65535; const auto k = q - s->seqs.data(); return k >= 0 && k < static_cast<std::ptrdiff_t>(s->seqs.size()) ? static_cast<int>(k) : 65535; }
const Seq* seq_of(const Sprite* s, int k) { return s && k >= 0 && k < static_cast<int>(s->seqs.size()) ? &s->seqs[static_cast<std::size_t>(k)] : nullptr; }
void put_items(NetOut& o, const std::vector<Item>& v) { const int n = static_cast<int>(std::min<std::size_t>(v.size(), 250)); o.u8(n); for (int k = 0; k < n; ++k) { const Item& i = v[static_cast<std::size_t>(k)]; o.str(i.ent).str(i.key).str(i.tag).str(i.w ? i.body : std::string()).i32(i.count).u16(std::clamp(i.loaded, 0, 60000)); } }
float ok(float v, float lo, float hi) { return std::clamp(v, lo, hi); }
}  // namespace

// ------------------------------------------------------------------------------------------------ ordens
bool World::fwd(const char* c, int a, int b, int k, int n, V3 p, bool f) { if (!relay) return false; char t[200]; std::snprintf(t, sizeof t, "%s %d %d %d %d %.2f %.2f %.2f %d", c, a, b, k, n, static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z), f ? 1 : 0); relay(t); return true; }
World::As::As(World& q, int s) : w(q), side(s), squad(q.squad), player(q.player), log(q.log.size()) { if (s == w.me) { side = -1; return; } std::vector<int> v; for (Actor& a : w.actors) { was.push_back({a.id, a.player}); a.player = a.side == s; if (a.player) v.push_back(a.id); } w.squad = v; w.player = v.empty() ? -1 : v[0]; }
World::As::~As() { if (side < 0) return; for (const auto& p : was) w.actors[static_cast<std::size_t>(p.first)].player = p.second; w.squad = squad; w.player = player; auto& m = w.mail[side]; for (std::size_t i = std::min(log, w.log.size()); i < w.log.size(); ++i) m.push_back(w.log[i]); w.log.resize(std::min(log, w.log.size())); }
void World::tell_all(const std::string& s) { log.push_back(s); if (match) for (const Side& q : match->sides) if (q.id != me && !q.gone) mail[q.id].push_back(s); }

bool World::command(int from, const std::string& line) {
    std::istringstream f(line); std::string c; int a = -1, b = 0, k = 0, n = 0, g = 0; V3 p; if (!(f >> c >> a >> b >> k >> n >> p.x >> p.y >> p.z >> g)) return false;
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || std::fabs(p.x) > 1e5f || std::fabs(p.y) > 1e5f || std::fabs(p.z) > 1e5f) return false;
    const int na = static_cast<int>(actors.size()), no = static_cast<int>(objs.size()); const auto act = [&](int i) { return i >= 0 && i < na && !actors[static_cast<std::size_t>(i)].off; }; const auto obj = [&](int i) { return i >= 0 && i < no; };
    if (match && !match->over.empty()) return false; if (!act(a) || actors[static_cast<std::size_t>(a)].side != from) return false; Actor& A = actors[static_cast<std::size_t>(a)]; const bool on = g != 0; As as(*this, from); player = a;
    if (c == "end") { if (tb.on) end_turn(); return true; } if (A.dead) return false;
    if (c == "move") return order_move(a, p, on); if (c == "stop") { order_stop(a); return true; } if (c == "attack") { if (act(b)) order_attack(a, b); return true; } if (c == "point") { order_attack_point(a, p); return true; }
    if (c == "use") { if (obj(b)) order_use(a, b); return true; } if (c == "walk") { A.walk_x = ok(p.x, -1, 1); A.walk_z = ok(p.z, -1, 1); A.walk_run = on; A.walk_t = std::fabs(p.x) + std::fabs(p.z) > 0.01f ? 0.5f : 0; if (A.walk_t <= 0) walk_dir(a, 0, 0, false, 0.02f); return true; }
    if (c == "stance") { set_stance(a, static_cast<Stance>(std::clamp(b, 0, 2))); return true; } if (c == "reload") return reload(a); if (c == "mode") { next_mode(a); return true; } if (c == "weapon") { next_weapon(a, b < 0 ? -1 : 1); return true; }
    if (c == "equip") return equip(a, b); if (c == "drop") return drop(a, b); if (c == "heal") return heal(a); if (c == "healother") { if (act(b)) order_heal(a, b); return true; } if (c == "item") return use_item(a, b, act(k) ? k : -1);
    // pegar e guardar: so de perto, ou da propria janela de roubo
    if (c == "take" || c == "put") { if (!obj(b)) return false; const Object& o = objs[static_cast<std::size_t>(b)]; if (o.steal < 0 && (o.gone || (o.kind != Object::CONTAINER && o.kind != Object::CORPSE && o.kind != Object::PICKUP) || (o.kind == Object::CONTAINER && o.locked) || std::hypot(o.p.x - A.p.x, o.p.z - A.p.z) > 16)) return false; return c == "take" ? take(a, b, k, n) : put(a, b, k, n); }
    if (c == "skill") { order_skill(a, std::clamp(b, 0, SK_COUNT - 1), act(k) ? k : -1, obj(n) ? n : -1); return true; } if (c == "talk") { if (act(b)) order_talk(a, b); return true; } if (c == "board") { if (act(b)) order_board(a, b); return true; } if (c == "leave") { if (act(b) && std::find(actors[static_cast<std::size_t>(b)].riders.begin(), actors[static_cast<std::size_t>(b)].riders.end(), a) != actors[static_cast<std::size_t>(b)].riders.end()) leave_vehicle(b); return true; }
    if (c == "watch") return set_overwatch(a); if (c == "sneak") { set_sneak(a, on); return true; } if (c == "aim") { set_aim(a, on, b); return true; } if (c == "sentry") { set_sentry(a, b); return true; }
    return false;
}
void World::set_sneak(int i, bool on) { if (fwd("sneak", i, 0, 0, 0, {}, on)) return; actors[static_cast<std::size_t>(i)].sneak = on; }
void World::set_aim(int i, bool on, int loc) { if (fwd("aim", i, loc, 0, 0, {}, on)) { actors[static_cast<std::size_t>(i)].aimed = on; actors[static_cast<std::size_t>(i)].aimloc = loc; return; } Actor& a = actors[static_cast<std::size_t>(i)]; a.aimed = on; a.aimloc = std::clamp(loc, 0, 8); }
void World::set_sentry(int i, int v) { if (fwd("sentry", i, v)) return; actors[static_cast<std::size_t>(i)].sentry = std::clamp(v, 0, 2); }

int World::enlist_side(const Actor& s, V3 at, int side, int team, int reuse) {
    Actor a = s; const int id = reuse >= 0 ? reuse : static_cast<int>(actors.size()); a.id = id; a.spr = sprite(a.sprite_name); if (!a.spr) return -1;
    a.p = a.home = a.net_p = at; a.side = side; a.group = -10 - side; a.team = team; a.player = side == me; a.npc = false; a.always_friend = false; a.seq = nullptr; a.seq_name.clear(); a.ord = Actor::IDLE; a.dead = a.off = a.busy = a.fallen = a.sleeping = false; a.foe = a.target = a.obj = -1; a.riding = -1; a.ap = a.ap_max; a.sentry = 1; a.stance = a.want = Stance::Stand;
    if (reuse >= 0) actors[static_cast<std::size_t>(id)] = std::move(a); else actors.push_back(std::move(a));
    if (side == me && std::find(squad.begin(), squad.end(), id) == squad.end()) squad.push_back(id); idle(actors[static_cast<std::size_t>(id)]); if (side == me && (player < 0 || actors[static_cast<std::size_t>(player)].dead)) player = id; return id;
}

// ------------------------------------------------------------------------------------------------ quem hospeda: o quadro
void World::put_frame(std::vector<std::uint8_t>& out, bool all) {
    NetOut o; o.f32(time).u8(tb.on ? 1 : 0).u8(tb.mode).u16(tb.round).u16(static_cast<int>(tb.at)).f32(tb.t); const std::size_t no_ = std::min<std::size_t>(tb.order.size(), 200); o.u8(static_cast<int>(no_)); for (std::size_t i = 0; i < no_; ++i) o.u16(tb.order[i]);
    if (match) { o.u8(1).f32(match->left).str(match->over).u8(match->win_team).u8(static_cast<int>(match->sides.size())); for (const Side& s : match->sides) o.u8(s.id).u8(s.team).i32(s.frags).i32(s.deaths).i32(s.score).f32(s.respawn_t).u8(s.gone); o.u8(static_cast<int>(match->flags.size())); for (const Match::Flag& f : match->flags) o.i32(f.obj).u8(f.team).i32(f.carrier).u8(f.at_home); } else o.u8(0);
    if (all) { net_a_.clear(); net_o_.clear(); net_i_.clear(); } net_a_.resize(actors.size(), 0); net_i_.resize(actors.size(), 0);
    NetOut b; int n = 0;
    for (const Actor& a : actors) {
        NetOut d; pv(d, a.p); d.u8(a.dir).u8(static_cast<int>(a.stance)).u8((a.dead ? 1 : 0) | (a.off ? 2 : 0) | (a.fallen ? 4 : 0) | (a.sneak ? 8 : 0) | (a.busy ? 16 : 0) | (a.overwatch ? 32 : 0) | (a.aimed ? 64 : 0) | (a.angry ? 128 : 0)).u8(a.crip).u16(std::clamp(a.hp, 0, 60000)).u16(std::clamp(a.hp_max, 0, 60000)).u16(static_cast<int>(ok(a.ap, 0, 600) * 100)).u16(static_cast<int>(ok(a.ap_max, 0, 600) * 100)).u16(seq_at(a.spr, a.seq)).u8(a.seq_n).f32(a.speed).u8(a.loop).u16(a.hand + 1).u16(a.armour + 1).u8(a.mode).u8(a.ord).u16(a.target + 1).u16(a.obj + 1).u8(a.aimloc).u16(a.riding + 1).u16(a.killer + 1).u8(a.sentry).u8(a.team);
        if (a.vehicle) d.f32(a.vyaw).f32(a.tyaw).f32(a.vspeed).f32(a.vmax);
        NetOut s; s.str(a.body.empty() ? a.sprite_name : a.body).str(a.saying).f32(a.say_left > 0 ? 1.f : 0.f).str(status(a)).i32(a.kills); put_items(s, a.inv);
        const std::size_t i = static_cast<std::size_t>(a.id); const std::uint64_t h1 = hash(d.d), h2 = hash(s.d); const bool c1 = h1 != net_a_[i], c2 = h2 != net_i_[i]; if (!c1 && !c2) continue; net_a_[i] = h1; net_i_[i] = h2; ++n;
        b.u16(a.id).u8((c1 ? 1 : 0) | (c2 ? 2 : 0)); if (c2) { b.i32(static_cast<int>(s.d.size())); b.raw(s.d.data(), s.d.size()); } if (c1) { b.u8(static_cast<int>(d.d.size())); b.raw(d.d.data(), d.d.size()); }
    }
    o.u16(n); o.raw(b.d.data(), b.d.size()); b.d.clear(); n = 0; const std::size_t had = net_o_.size(); net_o_.resize(objs.size(), 0);
    for (std::size_t i = 0; i < objs.size(); ++i) {
        const Object& q = objs[i]; NetOut d; d.u8((q.open ? 1 : 0) | (q.locked ? 2 : 0) | (q.broken ? 4 : 0) | (q.gone ? 8 : 0) | (q.on ? 16 : 0) | (q.hidden ? 32 : 0) | (q.anim ? 64 : 0) | (q.solid ? 128 : 0)).i32(q.hp); pv(d, q.p); d.u16(seq_at(q.spr, q.seq)).str(q.after).i32(q.steal).u8(q.sensor); put_items(d, q.items);
        const std::uint64_t h = hash(d.d); if (h == net_o_[i]) continue; net_o_[i] = h; const bool fresh = i >= base_objs_ && (all || i >= had); ++n; b.i32(static_cast<int>(i)).u8(fresh);
        if (fresh) b.u8(q.kind).str(q.key).str(q.title).str(q.sprite_name).str(q.tag).i32(q.slot).u8(q.dir).f32(q.bx).f32(q.by).f32(q.bz).u8(q.trap).i32(q.owner).i32(q.group); b.i32(static_cast<int>(d.d.size())); b.raw(d.d.data(), d.d.size());
    }
    o.i32(n); o.raw(b.d.data(), b.d.size()); o.raw(ev_.data(), ev_.size()); ev_.clear(); out = std::move(o.d);
}
// sons, efeitos, tiros e numeros deste passo (o jogo limpa os sons a cada quadro: por isso junta aqui, logo depois do update)
void World::collect_events() {
    NetOut o; for (SoundEv& s : sounds) if (s.name.size() < 200) { o.u8(1).str(s.name).f32(s.vol).u8(s.ui); pv(o, s.p); }
    for (Fx& f : fx) if (!f.sent) { f.sent = true; if (!f.spr || !f.seq) continue; std::string name; for (const auto& p : sprites_) if (p.second.get() == f.spr) { name = p.first; break; } if (name.empty()) continue; o.u8(2).str(name).u16(seq_at(f.spr, f.seq)).u8(f.dir).u8((f.flat ? 1 : 0) | (f.hold ? 2 : 0)); pv(o, f.p); }
    for (Shot& s : shots) if (!s.sent) { s.sent = true; o.u8(3).str(s.sprite).f32(s.left).f32(s.speed).f32(s.life); pv(o, s.p); pv(o, s.d); }
    for (FloatText& t : texts) if (!t.sent) { t.sent = true; o.u8(4).str(t.t).i32(static_cast<int>(t.rgb)); pv(o, t.p); }
    if (ev_.size() < (1u << 20)) ev_.insert(ev_.end(), o.d.begin(), o.d.end());
}

// ------------------------------------------------------------------------------------------------ cliente
bool World::get_frame(const std::vector<std::uint8_t>& in) {
    NetIn i(in); time = i.f32(); tb.on = i.u8() != 0; tb.mode = std::clamp(i.u8(), 0, 2); tb.round = i.u16(); tb.at = static_cast<std::size_t>(i.u16()); tb.t = i.f32(); tb.order.clear(); for (int n = i.u8(); n > 0 && !i.bad; --n) { const int a = i.u16(); if (a < static_cast<int>(actors.size())) tb.order.push_back(a); }
    if (i.u8()) { const float left = i.f32(); const std::string over = i.str(); const int wt = i.u8(); struct R { int id, team, f, d, s; float r; bool g; }; std::vector<R> rs; for (int n = i.u8(); n > 0 && !i.bad; --n) { R r; r.id = i.u8(); r.team = i.u8(); r.f = i.i32(); r.d = i.i32(); r.s = i.i32(); r.r = i.f32(); r.g = i.u8() != 0; rs.push_back(r); } std::vector<Match::Flag> fl; for (int n = i.u8(); n > 0 && !i.bad; --n) { Match::Flag f; f.obj = i.i32(); f.team = i.u8(); f.carrier = i.i32(); f.at_home = i.u8() != 0; fl.push_back(f); }
        if (i.bad) return false; if (match) { match->left = left; match->over = over; match->win_team = wt; for (const R& r : rs) if (Side* s = match->side(r.id)) { s->team = r.team; s->frags = r.f; s->deaths = r.d; s->score = r.s; s->respawn_t = r.r; s->gone = r.g; } match->flags = fl; } }
    // o modelo de um item: o do mapa ou da mochila de alguem com a mesma chave; senao o .ent
    const auto items = [&](NetIn& q, std::vector<Item>& v) { std::vector<Item> old; old.swap(v); for (int n = q.u8(); n > 0 && !q.bad; --n) { const std::string ent = q.str(), key = q.str(), tag = q.str(), body = q.str(); const int c = q.i32(), ld = q.u16(); if (q.bad) break; Item it; bool have = false; for (std::size_t k = 0; k < old.size() && !have; ++k) if (old[k].key == key && old[k].ent == ent) { it = old[k]; old.erase(old.begin() + static_cast<std::ptrdiff_t>(k)); have = true; }
            if (!have) { const auto m = net_items_.find(ent + "|" + key); if (m != net_items_.end()) { it = m->second; have = true; } } if (!have && !ent.empty()) have = item_model(ent, it); if (!have) { for (const Object& o : objs) for (const Item& z : o.items) if (!have && z.key == key) { it = z; have = true; } for (const Actor& a : actors) for (const Item& z : a.inv) if (!have && z.key == key) { it = z; have = true; } } if (!have) { it.key = key; it.title = title_of(key); it.ent = ent; }
            if (net_items_.size() < 2000) net_items_.emplace(ent + "|" + key, it); if (it.w && !body.empty() && it.body != body) { Item am; if (item_model(body, am)) { am.ent = body; load_ammo(it, am); } } it.tag = tag; it.count = std::clamp(c, 1, 999999); it.loaded = ld; v.push_back(it); } };
    for (int n = i.u16(); n > 0 && !i.bad; --n) {
        const int id = i.u16(), what = i.u8(); if (id >= static_cast<int>(actors.size())) return false; Actor& a = actors[static_cast<std::size_t>(id)];
        if (what & 2) { const int z = i.i32(); if (z < 0 || !i.need(static_cast<std::size_t>(z))) return false; NetIn q(i.p + i.o, static_cast<std::size_t>(z)); i.o += static_cast<std::size_t>(z); const std::string sp = q.str(); if (!sp.empty() && sp != (a.body.empty() ? a.sprite_name : a.body)) if (Sprite* s = sprite(sp)) { a.spr = s; a.body = sp; a.seq = nullptr; a.seq_name.clear(); } a.saying = q.str(); const bool talk = q.f32() > 0; a.say_left = talk ? 4.f : 0.f; const std::string st = q.str(); if (st != status(a) && st.size() < 4000) set_status(a, st); a.kills = q.i32(); items(q, a.inv); if (a.hand >= static_cast<int>(a.inv.size())) a.hand = -1; if (a.armour >= static_cast<int>(a.inv.size())) a.armour = -1; if (q.bad) return false; }
        if (what & 1) {
            const int z = i.u8(); if (!i.need(static_cast<std::size_t>(z))) return false; NetIn q(i.p + i.o, static_cast<std::size_t>(z)); i.o += static_cast<std::size_t>(z);
            const V3 p = v3(q); a.dir = std::clamp(q.u8(), 0, a.vehicle ? 31 : 7); a.stance = a.want = static_cast<Stance>(std::clamp(q.u8(), 0, 2)); const int f = q.u8(); const bool was_off = a.off, was_dead = a.dead; a.dead = f & 1; a.off = f & 2; a.fallen = f & 4; a.sneak = f & 8; a.busy = f & 16; a.overwatch = f & 32; if (a.side != me) a.aimed = f & 64; a.angry = f & 128; a.crip = static_cast<std::uint8_t>(q.u8() & 31); a.hp = q.u16(); a.hp_max = std::max(1, q.u16()); a.ap = static_cast<float>(q.u16()) / 100; a.ap_max = std::max(1.f, static_cast<float>(q.u16()) / 100);
            const int sq = q.u16(), sn = q.u8(); const float spd = ok(q.f32(), 0.05f, 20); const bool lp = q.u8() != 0; if (const Seq* s = seq_of(a.spr, sq)) { if (s != a.seq || sn != a.seq_n) { a.seq = s; a.seq_name = s->name; a.fi = -1; a.ft = 1; a.done = false; } a.seq_n = static_cast<std::uint8_t>(sn); a.loop = lp; if (a.fi < 0) a.speed = spd; }
            const int hd = q.u16() - 1, ar = q.u16() - 1; a.hand = hd < static_cast<int>(a.inv.size()) ? hd : -1; a.armour = ar < static_cast<int>(a.inv.size()) ? ar : -1; a.mode = q.u8(); a.ord = static_cast<Actor::Ord>(std::clamp(q.u8(), 0, static_cast<int>(Actor::BOARD))); a.target = q.u16() - 1; if (a.target >= static_cast<int>(actors.size())) a.target = -1; a.obj = q.u16() - 1; const int al = q.u8(); if (a.side != me) a.aimloc = std::clamp(al, 0, 8); const int ride = q.u16() - 1; a.killer = q.u16() - 1; a.sentry = std::clamp(q.u8(), 0, 2); a.team = q.u8();
            if (a.vehicle) { a.vyaw = q.f32(); a.tyaw = q.f32(); a.vspeed = q.f32(); a.vmax = q.f32(); } if (q.bad) return false;
            if (ride != a.riding) { if (a.riding >= 0) { auto& r = actors[static_cast<std::size_t>(a.riding)].riders; r.erase(std::remove(r.begin(), r.end(), id), r.end()); } a.riding = ride >= 0 && ride < static_cast<int>(actors.size()) && actors[static_cast<std::size_t>(ride)].vehicle ? ride : -1; if (a.riding >= 0) actors[static_cast<std::size_t>(a.riding)].riders.push_back(id); }
            a.net_p = p; if (a.net_new || was_off || (was_dead && !a.dead) || std::hypot(p.x - a.p.x, p.z - a.p.z) > 24 || std::fabs(p.y - a.p.y) > 14) { a.p = p; a.net_new = false; }
        }
    }
    for (int n = i.i32(); n > 0 && !i.bad; --n) {
        const int id = i.i32(); const bool fresh = i.u8() != 0; if (id < 0 || id > static_cast<int>(objs.size()) || (id == static_cast<int>(objs.size()) && !fresh) || id > 60000) return false;
        if (fresh) { Object q; q.kind = static_cast<Object::Kind>(std::clamp(i.u8(), 0, static_cast<int>(Object::FLAG))); q.key = i.str(); q.title = i.str(); q.sprite_name = i.str(); q.tag = i.str(); q.slot = i.i32(); q.dir = i.u8() & 7; q.bx = ok(i.f32(), 0, 200); q.by = ok(i.f32(), 0, 200); q.bz = ok(i.f32(), 0, 200); q.trap = i.u8(); q.owner = i.i32(); q.group = i.i32(); if (i.bad) return false; if (!q.sprite_name.empty()) q.spr = sprite(q.sprite_name); if (id == static_cast<int>(objs.size())) objs.push_back(std::move(q)); else objs[static_cast<std::size_t>(id)] = std::move(q); }
        const int z = i.i32(); if (z < 0 || !i.need(static_cast<std::size_t>(z))) return false; NetIn q(i.p + i.o, static_cast<std::size_t>(z)); i.o += static_cast<std::size_t>(z); Object& o = objs[static_cast<std::size_t>(id)];
        const int f = q.u8(); const bool was_wall = o.solid && (o.kind == Object::CONTAINER || o.kind == Object::BREAKABLE || (o.kind == Object::DOOR && o.locked)) && !o.broken; const bool lit = o.on; o.open = f & 1; o.locked = f & 2; o.broken = f & 4; o.gone = f & 8; o.on = f & 16; o.hidden = f & 32; o.anim = f & 64; o.solid = f & 128; o.hp = q.i32(); o.p = v3(q); const int sq = q.u16(); const std::string after = q.str(); o.steal = q.i32(); o.sensor = q.u8() != 0; items(q, o.items); if (q.bad) return false;
        if (const Seq* s = seq_of(o.spr, sq)) if (s != o.seq) { o.seq = s; o.fi = o.anim ? -1 : 0; o.ft = 0; for (int v : s->frames) if (v >= 0) { o.frame = v; break; } } o.after = after; const bool wall = o.solid && (o.kind == Object::CONTAINER || o.kind == Object::BREAKABLE || (o.kind == Object::DOOR && o.locked)) && !o.broken; if (wall != was_wall && !fresh) block(o, wall); if (o.kind == Object::LIGHT && lit != o.on) o.dirty_light();
    }
    while (!i.end()) {
        const int k = i.u8(); if (k == 1) { SoundEv s; s.name = i.str(); s.vol = ok(i.f32(), 0, 2); s.ui = i.u8() != 0; s.p = v3(i); if (!i.bad && sounds.size() < 200) sounds.push_back(s); }
        else if (k == 2) { Fx f; const std::string nm = i.str(); const int sq = i.u16(); f.dir = i.u8(); const int g = i.u8(); f.p = v3(i); if (i.bad) return false; f.spr = sprite(nm); f.seq = seq_of(f.spr, sq); f.fi = -1; f.ft = 1; f.flat = g & 1; f.hold = g & 2; if (f.seq && fx.size() < 800) fx.push_back(f); }
        else if (k == 3) { Shot s; s.sprite = i.str(); s.left = ok(i.f32(), 0, 2000); s.speed = ok(i.f32(), 0, 2000); s.life = i.f32(); s.p = v3(i); s.d = v3(i); if (!i.bad && shots.size() < 400) shots.push_back(s); }
        else if (k == 4) { FloatText t; t.t = i.str(); t.rgb = static_cast<std::uint32_t>(i.i32()); t.p = v3(i); if (!i.bad && texts.size() < 100) texts.push_back(t); }
        else return false;
    }
    return !i.bad;
}
void World::puppet_update(float dt) {
    time += dt; for (Actor& a : actors) {
        if (!a.spr || a.off || a.born_dead) continue; tick_anim(a, dt); a.fire_pending = false; if (a.say_left > 0) a.say_left -= dt; if (a.net_new) continue;
        if (a.riding >= 0) { a.p = actors[static_cast<std::size_t>(a.riding)].p; continue; }
        const float k = std::min(1.f, dt * 14); a.p.x += (a.net_p.x - a.p.x) * k; a.p.y += (a.net_p.y - a.p.y) * k; a.p.z += (a.net_p.z - a.p.z) * k;
    }
    for (std::size_t i = 0; i < shots.size();) { Shot& s = shots[i]; bool end = false; if (s.speed <= 0) { s.life -= dt; end = s.life <= 0; } else { const float st = std::min(s.left, s.speed * dt); const V3 q{s.p.x + s.d.x * st, s.p.y + s.d.y * st, s.p.z + s.d.z * st}; V3 h; end = ray(s.p, q, h); s.p = q; s.left -= st; end = end || s.left <= 0.01f; for (const Actor& a : actors) if (!end && !a.dead && !a.off && s.life > 0.02f && std::hypot(a.p.x - q.x, a.p.z - q.z) < a.bx * 0.5f && std::fabs(q.y - a.p.y - 4) < 6) end = true; s.life += dt; } if (end) shots.erase(shots.begin() + static_cast<std::ptrdiff_t>(i)); else ++i; }
    if (match) match->update(dt);
}
}  // namespace ft
