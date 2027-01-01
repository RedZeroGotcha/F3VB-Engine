// v24: ver ft_world.h. Codigo NOSSO; os numeros "do jogo" vem dos arquivos do Tactics, os marcados HIPOTESE sao escolha do F3VB.
#include "ft_world.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <queue>
#include <unordered_map>

namespace ft {
namespace {
constexpr float kU = 4.f;                    // posicao da entidade -> unidade do mapa
constexpr float kFps = 15.f;                 // "Next Engine Think" = 0,066 s: o jogo original pensa/anima a 15 Hz
constexpr float kStep = 3.05f;               // degrau que da para subir andando
constexpr int kTall = 8;                     // altura livre para passar
constexpr float kPi = 3.14159265f;
constexpr float kApStep = 5.f;               // turnos: unidades do mapa por AP andando (medido: entre 4,5 e 5,7)
float len2(float x, float z) { return std::sqrt(x * x + z * z); }
float dist(const V3& a, const V3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
bool has(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }
}  // namespace
// 8 direcoes da tela: 0 = cima-esquerda, 1 = cima, 2 = cima-direita, 3 = direita ... 7 = esquerda (medido nos .spr)
int dir8(float dx, float dz) {
    const float sx = dx - dz, sy = -dx - dz;                                 // eixo da tela (x para a direita, y para baixo)
    const float a = std::atan2(sx, -sy);                                     // 0 = cima, horario
    return ((static_cast<int>(std::floor(a / (kPi / 4) + 0.5f)) % 8) + 8 + 1) % 8;
}
namespace {
// passo da animacao (metros por quadro). No arquivo, alguns quadros valem 0: sao os do pe tocando o chao, nao a velocidade. Vale o maior.
float pace(const Seq* q) { float m = 0; if (q) for (float v : q->move) m = std::max(m, v); return m > 0.01f ? m : 0.14f; }
float eye(const Actor& a) { return a.by * (a.stance == Stance::Stand ? 0.82f : a.stance == Stance::Crouch ? 0.52f : 0.2f); }
float tall(const Actor& a) { return a.by * (a.fallen || a.dead ? 0.2f : a.stance == Stance::Stand ? 1.f : a.stance == Stance::Crouch ? 0.66f : 0.3f); }
}  // namespace
const char* stance_name(Stance s) { return s == Stance::Stand ? "Stand" : s == Stance::Crouch ? "Crouch" : "Prone"; }

// ---- colisao: para cada coluna 1x1 do mapa, a lista de blocos solidos [y0, y1). Nos do caminho a cada 2 unidades, um por andar.
struct Nav {
    int x0 = 0, z0 = 0, w = 0, d = 0, nw = 0, nd = 0;
    struct Span { std::int16_t y0, y1; std::uint8_t f; };                    // f: 1 = barra pessoas, 2 = barra tiros/visao
    std::vector<std::uint32_t> start; std::vector<Span> span;
    std::vector<std::uint32_t> ns; std::vector<std::int16_t> ny; std::vector<std::uint8_t> blocked, low;      // low (v24.3): 0 = cabe em pe, 1 = so agachado, 2 = so deitado (dutos de ventilacao, buracos)
    struct Ladder { int x0, x1, z0, z1, y0, y1; }; std::vector<Ladder> ladders;
    // v24.3: uma escada de mao e uma pilha de ladrilhos de 1 de altura. Ate o v24.2 cada ladrilho contava sozinho e so as escadas baixas funcionavam (2 de
    // cada 3 nao levavam a lugar nenhum; achado pela analise das missoes, test_ft_reach). Agora a pilha inteira liga o andar de baixo ao de cima.
    struct Link { int to; float x, z; }; std::unordered_map<int, std::vector<Link>> links; int stairs = 0;
    bool full(int x, int y, int z) const { for (std::uint32_t s = cs(x, z); s < ce(x, z); ++s) if ((span[s].f & 1) && y >= span[s].y0 && y < span[s].y1) return true; return false; }
    void link_ladders(const Mission& m, const std::vector<Tile>& T) {
        links.clear(); std::vector<Ladder> g; for (const TileInst& t : m.inst) if ((t.flags | T[t.tile].flags) & TF_CLIMBABLE) g.push_back({t.x0 - x0, t.x1 - x0, t.z0 - z0, t.z1 - z0, t.y0, t.y1});
        std::sort(g.begin(), g.end(), [](const Ladder& a, const Ladder& b) { return a.y0 < b.y0; }); std::vector<Ladder> v;
        for (const Ladder& t : g) { bool in = false; for (Ladder& q : v) if (std::abs(q.x0 - t.x0) < 3 && std::abs(q.z0 - t.z0) < 3 && t.y0 <= q.y1 + 2 && t.y1 >= q.y0 - 2) { q.x0 = std::min(q.x0, t.x0); q.x1 = std::max(q.x1, t.x1); q.z0 = std::min(q.z0, t.z0); q.z1 = std::max(q.z1, t.z1); q.y0 = std::min(q.y0, t.y0); q.y1 = std::max(q.y1, t.y1); in = true; break; } if (!in) v.push_back(t); }
        for (const Ladder& l : v) {
            if (l.y1 - l.y0 < 3) continue; const float cx = static_cast<float>(l.x0 + l.x1) * 0.5f, cz = static_cast<float>(l.z0 + l.z1) * 0.5f; struct C { int n; int y; float d; }; std::vector<C> c;
            for (int k = (l.z0 - 7) / 2; k <= (l.z1 + 7) / 2; ++k) for (int i = (l.x0 - 7) / 2; i <= (l.x1 + 7) / 2; ++i) { if (i < 0 || k < 0 || i >= nw || k >= nd) continue; const std::size_t u = static_cast<std::size_t>(k) * static_cast<std::size_t>(nw) + static_cast<std::size_t>(i);
                for (std::uint32_t n = ns[u]; n < ns[u + 1]; ++n) { const int y = ny[n]; if (y < l.y0 - 5 || y > l.y1 + 6) continue; const float px = static_cast<float>(i * 2) + 0.5f, pz = static_cast<float>(k * 2) + 0.5f, L = std::hypot(px - cx, pz - cz); bool free = true;      // sem parede entre o no e a escada, na altura do peito
                    for (float s = 1; s < L && free; s += 0.5f) { const float x = px + (cx - px) * s / L, z = pz + (cz - pz) * s / L; if (x > static_cast<float>(l.x0) - 1 && x < static_cast<float>(l.x1) + 1 && z > static_cast<float>(l.z0) - 1 && z < static_cast<float>(l.z1) + 1) break; free = !full(static_cast<int>(x), y + 5, static_cast<int>(z)); }
                    if (free) c.push_back({static_cast<int>(n), y, L}); } }
            std::sort(c.begin(), c.end(), [](const C& a, const C& b) { return a.y != b.y ? a.y < b.y : a.d < b.d; }); std::vector<C> lv; for (const C& q : c) { if (!lv.empty() && q.y - lv.back().y <= 4) { if (q.d < lv.back().d - 0.5f && q.y - lv.back().y <= 1) lv.back() = q; } else lv.push_back(q); }
            for (std::size_t i = 0; i + 1 < lv.size(); ++i) { links[lv[i].n].push_back({lv[i + 1].n, cx + static_cast<float>(x0), cz + static_cast<float>(z0)}); links[lv[i + 1].n].push_back({lv[i].n, cx + static_cast<float>(x0), cz + static_cast<float>(z0)}); } if (lv.size() > 1) ++stairs;
        }
    }

    void build(const Mission& m, const std::vector<Tile>& T) {
        x0 = m.lo[0]; z0 = m.lo[2]; int x1 = m.hi[0], z1 = m.hi[2];
        for (const TileInst& t : m.inst) { x0 = std::min(x0, t.x0); z0 = std::min(z0, t.z0); x1 = std::max(x1, t.x1); z1 = std::max(z1, t.z1); }
        w = std::clamp(x1 - x0, 1, 4096); d = std::clamp(z1 - z0, 1, 4096); nw = w / 2; nd = d / 2;
        start.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(d) + 1, 0);
        auto flags = [&](const TileInst& t) -> int {
            const int f = t.flags | T[t.tile].flags;
            if (f & TF_ETHEREAL) return 0;
            return (f & TF_WINDOW) ? 1 : 3;
        };
        auto each = [&](const TileInst& t, auto&& fn) { for (int z = std::max(t.z0, z0); z < std::min(t.z1, z0 + d); ++z) for (int x = std::max(t.x0, x0); x < std::min(t.x1, x0 + w); ++x) fn(static_cast<std::size_t>(z - z0) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x - x0)); };
        for (const TileInst& t : m.inst) { if ((t.flags | T[t.tile].flags) & TF_CLIMBABLE) ladders.push_back({t.x0 - 4, t.x1 + 4, t.z0 - 4, t.z1 + 4, t.y0 - 3, t.y1 + 3}); if (flags(t)) each(t, [&](std::size_t c) { ++start[c + 1]; }); }
        for (std::size_t i = 1; i < start.size(); ++i) start[i] += start[i - 1];
        span.resize(start.back());
        std::vector<std::uint32_t> at(start.begin(), start.end() - 1);
        for (const TileInst& t : m.inst) if (const int f = flags(t)) each(t, [&](std::size_t c) { span[at[c]++] = {static_cast<std::int16_t>(t.y0), static_cast<std::int16_t>(t.y1), static_cast<std::uint8_t>(f)}; });
        ns.assign(static_cast<std::size_t>(nw) * static_cast<std::size_t>(nd) + 1, 0);
        ny.clear(); low.clear();
        for (int k = 0; k < nd; ++k) for (int i = 0; i < nw; ++i) {
            const int x = i * 2, z = k * 2;
            std::int16_t seen[32]; int n = 0; std::uint8_t how[32];
            for (std::uint32_t s = cs(x, z); s < ce(x, z); ++s) {
                const std::int16_t y = span[s].y1; bool dup = false;
                for (int j = 0; j < n; ++j) dup |= seen[j] == y;
                if (!dup && n < 32 && (span[s].f & 1) && fits(x, z, y, 3)) seen[n++] = y;
            }
            std::sort(seen, seen + n); for (int j = 0; j < n; ++j) how[j] = fits(x, z, seen[j]) ? 0 : fits(x, z, seen[j], 6) ? 1 : 2;
            for (int j = 0; j < n; ++j) { ny.push_back(seen[j]); low.push_back(how[j]); }
            ns[static_cast<std::size_t>(k) * static_cast<std::size_t>(nw) + static_cast<std::size_t>(i) + 1] = static_cast<std::uint32_t>(ny.size());
        }
        blocked.assign(ny.size(), 0); link_ladders(m, T);
    }
    std::uint32_t cs(int x, int z) const { return x < 0 || z < 0 || x >= w || z >= d ? 0 : start[static_cast<std::size_t>(z) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)]; }
    std::uint32_t ce(int x, int z) const { return x < 0 || z < 0 || x >= w || z >= d ? 0 : start[static_cast<std::size_t>(z) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x) + 1]; }
    bool fits(int x, int z, int y, int tall = kTall) const {                                   // uma pessoa (3x3) cabe em pe com o pe em y
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
            if (x + dx < 0 || z + dz < 0 || x + dx >= w || z + dz >= d) return false;
            for (std::uint32_t s = cs(x + dx, z + dz); s < ce(x + dx, z + dz); ++s) if ((span[s].f & 1) && span[s].y1 > y + 3 && span[s].y0 < y + tall) return false;
        }
        return true;
    }
    int low_near(const V3& p) const { const int q = node(p.x, p.z, p.y, 1.6f); return q < 0 ? 0 : low[static_cast<std::size_t>(q)]; }
    int node(float wx, float wz, float y, float tol) const {                 // no mais perto desta coluna
        const int i = static_cast<int>(std::floor((wx - static_cast<float>(x0)) / 2)), k = static_cast<int>(std::floor((wz - static_cast<float>(z0)) / 2));
        return node_at(i, k, y, tol);
    }
    int node_at(int i, int k, float y, float tol) const {
        if (i < 0 || k < 0 || i >= nw || k >= nd) return -1;
        const std::size_t c = static_cast<std::size_t>(k) * static_cast<std::size_t>(nw) + static_cast<std::size_t>(i);
        int best = -1; float bd = tol;
        for (std::uint32_t n = ns[c]; n < ns[c + 1]; ++n) { const float e = std::fabs(static_cast<float>(ny[n]) - y); if (e <= bd) { bd = e; best = static_cast<int>(n); } }
        return best;
    }
    bool ladder(int x, int z, int ya, int yb) const { const int lo = std::min(ya, yb), hi = std::max(ya, yb); for (const Ladder& l : ladders) if (x + x0 >= l.x0 && x + x0 < l.x1 && z + z0 >= l.z0 && z + z0 < l.z1 && lo >= l.y0 && hi <= l.y1) return true; return false; }
};

World::World(Files& f) : files(f), nav_(std::make_unique<Nav>()) {}
World::~World() = default;
std::size_t World::nav_nodes() const { return nav_->ny.size(); }
float World::rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng_); }

Sprite* World::sprite(const std::string& name) {
    if (name.empty()) return nullptr;
    const std::string k = low(name);
    const auto it = sprites_.find(k);
    if (it != sprites_.end()) return it->second.get();
    auto& s = sprites_[k];
    Bytes d; std::string e; auto p = std::make_unique<Sprite>();
    if (files.read(k, d, e) && p->parse(std::move(d), e)) { p->name = k; s = std::move(p); }
    else missing.push_back(k);
    return s.get();
}

std::string World::title_of(const std::string& key) const {
    const auto it = text.find("name_" + low(key));
    if (it != text.end() && !it->second.empty()) return it->second;
    std::string s = key;
    if (s.rfind("CORE_", 0) == 0) s = s.substr(5);
    std::string o; for (char c : s) { if (c >= 'A' && c <= 'Z' && !o.empty() && o.back() >= 'a' && o.back() <= 'z') o += ' '; o += c == '_' ? ' ' : c; }
    if (!o.empty() && o[0] >= 'a' && o[0] <= 'z') o[0] = static_cast<char>(o[0] - 32);
    return o;
}

// ------------------------------------------------------------------------------------------------ armas e itens
DmgKind kind_id(const std::string& n) { return n == "energy" ? DmgKind::Energy : n == "fire" ? DmgKind::Fire : n == "gas" ? DmgKind::Gas : n == "explode" ? DmgKind::Explode : n == "electrical" ? DmgKind::Electric : DmgKind::Normal; }
static std::shared_ptr<const Chem> chem_from(const Entity& e, const std::string& key, const std::string& ent) {
    auto c = std::make_shared<Chem>(); c->key = key; c->ent = ent; c->vmin = e.p.num("Minimum"); c->vmax = std::max(c->vmin, e.p.num("Maximum")); c->overdose = e.p.num("Overdose Points"); c->food = e.p.str("Category") == "food";
    { const std::string k = low(key); c->booze = has(k, "beer") || has(k, "booze") || has(k, "rotgut") || has(k, "rum") || has(k, "flakey"); const std::string w = e.p.str("Effected Attribute"); c->to_poison = w == "poisonPoints"; c->to_rad = w == "radPoints"; }
    static const char* kn[4] = {"Primary", "Secondary", "Final", "Addiction"};
    for (int i = 0; i < 4; ++i) {
        Chem::Stage& s = c->st[i]; const std::string b = i < 3 ? "Effect[" + std::to_string(i) + "]" : "Addiction"; s.on = e.p.num((b + " Enabled").c_str(), 1) != 0;
        const float n = e.p.find((b + " Duration").c_str()) ? e.p.real((b + " Duration").c_str()) : 0; s.secs = n * (e.p.str((b + " Duration Type").c_str(), "Minutes") == "Hours" ? 1200.f : 60.f);      // BOS.exe: 1 hora de droga = 20 minutos de relogio
        Esh f; if (e.p.sub((std::string(kn[i]) + " Effect").c_str(), f)) { s.at = read_attribs(f); s.temp = f.num("Temporary Effect", 1) != 0; }
        if (e.p.sub((std::string(kn[i]) + " Status Effect").c_str(), f)) { s.hp = f.num("hitPoints"); s.rad = f.num("radPoints"); s.poison = f.num("poisonPoints"); }
    }
    if (!c->st[0].on) { c->st[0].at.clear(); c->st[0].hp = c->st[0].rad = c->st[0].poison = 0; }
    c->addict = c->st[3].on ? e.p.num("ChanceOfAddiction") : 0; return c;
}
std::shared_ptr<const Weapon> World::weapon_from(const Entity& e) const {
    auto w = std::make_shared<Weapon>();
    w->key = e.p.str("Display Name"); w->title = title_of(w->key);
    w->cls = e.p.str("Weapon Item Type"); w->ammo_type = e.p.str("Type of ammo"); w->sound = low(e.p.str("Sound Type")); w->sprite = e.p.str("Sprite");
    w->clip = e.p.num("Magazine capacity"); w->dmin = e.p.num("Minimum Damage", 1); w->dmax = std::max(w->dmin, e.p.num("MaximumDamage", w->dmin));
    w->weight = e.p.real("Weight"); w->price = e.p.num("ValueBase");
    for (int i = 0; i < 6; ++i) {
        Esh m; const std::string k = "Mode[" + std::to_string(i) + "]";
        if (!e.p.sub(k.c_str(), m) || !m.num("Enable this mode")) continue;
        WMode q; q.name = m.str("Display Name"); q.anim = m.str("Animation Name"); q.impact = m.str("Impact Sound FX"); q.light = m.str("Light FX");
        q.mult = m.real("Damage Multiplier", 1.f); q.ammo = m.num("Ammo Usage"); q.range = m.real("Maximum Range") * kU; q.rclass = m.str("Range Class");
        { const int sk = skill_id(m.str("Weapon Skill")); q.skill = sk >= 0 ? sk : SK_SMALL; }
        const std::string rc = m.str("Range Class"), cost = m.str("Action Cost (type)"), arc = m.str("Spread (Arc)");
        q.thrown = rc == "Thrown" || q.anim == "Throw"; q.projectile = m.num("Has Projectile") != 0; q.cone = arc == "Cone";
        q.ranged = !q.thrown && (rc == "Short" || rc == "Long" || rc == "Scoped");
        q.burst = q.ranged && q.ammo > 1 && arc != "Cone" && (arc == "Burst" || q.anim == "Burst");
        if (q.ranged && q.range <= 0) q.range = 140;
        if (q.thrown && q.range <= 0) q.range = 72;
        if (!q.ranged && !q.thrown) q.range = 6.5f;
        // v24.3: a tabela de custos do BOS.exe (o arquivo da o tipo, a tabela da o numero)
        { struct C { const char* n; int ap; }; static const C t[] = {{"H2H (Jab)", 6}, {"H2H (Kick)", 4}, {"H2H (Punch)", 3}, {"H2H (Side Kick)", 4}, {"H2H Expensive (Jab)", 8}, {"H2H Expensive (Punch)", 4}, {"H2H Expensive (Side Kick)", 6}, {"Melee Cheap", 3}, {"Melee", 4}, {"Melee Expensive", 5}, {"Ranged Burst", 5}, {"Ranged Spray", 6}, {"Ranged Single Cheap", 3}, {"Ranged Single", 4}, {"Ranged Single Expensive", 6}, {"Set Trap", 4}, {"Throw", 3}, {"Throw Expensive", 6}}; q.ap = 4; for (const C& c : t) if (cost == c.n) q.ap = c.ap; }
        if (const Prop* f = m.find("Impact fx")) if (f->v.size() > 5) q.fx = low(Esh{{*f}}.str("Impact fx"));
        w->modes.push_back(q);
    }
    if (w->modes.empty()) { WMode q; q.name = "attack"; q.anim = "One"; q.range = 6.5f; q.ap = 3; w->modes.push_back(q); }
    const std::string im = low(w->modes[0].impact) + " " + w->sound + " " + low(w->key);
    w->kind = has(im, "laser") ? DmgKind::Energy : has(im, "plasma") ? DmgKind::Plasma : has(im, "flame") || has(im, "fire") || has(im, "molotov") || has(im, "incend") ? DmgKind::Fire
            : has(im, "emp") || has(im, "prod") || has(im, "pulse") || has(im, "electr") ? DmgKind::Electric : has(im, "rocket") || has(im, "grenade") || has(im, "explo") ? DmgKind::Explode : DmgKind::Normal;
    // v24.3: o tipo de dano esta escrito no arquivo ("Default Base Damage Type"; sem ele = normal). O nome do som so decide se o fogo e plasma
    const std::string bt = e.p.str("Default Base Damage Type"); const bool pl = w->kind == DmgKind::Plasma; w->blast = e.p.real("Damage radius") * kU;
    w->kind = kind_id(bt); if (w->kind == DmgKind::Normal && w->blast > 0) w->kind = DmgKind::Explode; if (pl && (w->kind == DmgKind::Fire || w->kind == DmgKind::Energy)) w->kind = DmgKind::Plasma;
    w->special = special_id(e.p.str("Default Special Damage Type")); w->variant = e.p.str("Default Ammo Variant"); if (const Prop* f = e.p.find("Projectile sprite name")) if (f->v.size() > 5) w->bolt = low(Esh{{*f}}.str("Projectile sprite name"));
    { Esh rq; if (e.p.sub("Requirements", rq)) for (const auto& p : read_attribs(rq)) if (p.first == 0 && p.second > 0 && p.second <= 12) w->need_st = p.second; }
    return w;
}
bool World::model(const std::string& ent, Entity& e) const { Bytes d; std::string er; return files.read(ent, d, er) && read_entity_file(d, e, er); }

bool World::item_from(const Entity& e, const Mission*, Item& it) const {
    it = Item{}; it.tag = e.p.str("Tag Name"); it.ent = low(e.p.str("EntPath")); it.price = e.p.num("ValueBase"); it.weight = e.p.real("Weight"); it.key = e.p.str("Display Name"); it.title = title_of(it.key); it.sprite = e.p.str("Sprite"); it.count = std::max(1, e.p.num("Count", 1));
    if (e.type == "Weapon" || e.type == "VehicleWeapon") { it.kind = Item::WEAPON; it.w = weapon_from(e); it.title = it.w->title; it.loaded = it.w->clip; if (it.ent.empty()) it.ent = low(e.p.str("EntPath")); return true; }
    if (e.type == "Ammo") { it.kind = Item::AMMO; it.ammo_type = e.p.str("Ammo Type"); it.variant = e.p.str("Ammo Variant"); it.special = special_id(e.p.str("Special Damage Type")); { const std::string b = e.p.str("Base Damage Type"); if (!b.empty()) it.akind = static_cast<int>(kind_id(b)); } return true; }
    if (e.type == "Armour") {
        it.kind = Item::ARMOUR; it.body = low(e.p.str("Item Type")); Esh ef; 
        if (e.p.sub("Effect", ef)) if (const Prop* p = ef.find("esbin")) if (p->v.size() >= 16 + 40 * 4) {     // <attribs>: 23 = AC, 26.. = DT, 32.. = DR (normal, energia, fogo, gas, explosao)
            auto at = [&](int i) { std::int32_t v = 0; std::memcpy(&v, p->v.data() + 16 + i * 4, 4); return v > -500 && v < 500 ? v : 0; };
            it.ac = at(23);
            const int map[6] = {0, 1, 2, 2, 5, 4}; it.gas_dt = at(29); it.gas_dr = at(35);      // colunas: normal, energia, fogo, gas, explosao, eletrico (v24.2: conferido na mochila do original; plasma e "fire" nos arquivos das armas)
            for (int k = 0; k < 6; ++k) { it.dt[k] = at(26 + map[k]); it.dr[k] = at(32 + map[k]); }
        }
        if (Esh ds; e.p.sub("Effect", ef) && ef.sub("DerivedStats", ds) && !ds.props.empty()) {       // o outro jeito de gravar: por nome (bosLeather.ent)
            static const char* kn[6] = {"normal", "energy", "fire", "fire", "electrical", "explode"};
            if (ds.find("armorClass")) it.ac = ds.num("armorClass"); it.gas_dt = ds.num("gasThresh", it.gas_dt); it.gas_dr = ds.num("gasResist", it.gas_dr);
            for (int k = 0; k < 6; ++k) { const std::string t = std::string(kn[k]) + "Thresh", r = std::string(kn[k]) + "Resist"; if (ds.find(t.c_str())) it.dt[k] = ds.num(t.c_str()); if (ds.find(r.c_str())) it.dr[k] = ds.num(r.c_str()); }
        }
        if (Esh sk; e.p.sub("Effect", ef) && ef.sub("Skills", sk)) it.sneak = sk.num("sneak", 0);      // armadura de metal: -25 em Sneak
        return true;
    }
    if (e.type == "Consumable") {
        const auto c = chem_from(e, it.key, it.ent); it.chem = c; const std::string k = low(it.key); it.heal_min = (c->to_poison || c->to_rad ? 0 : c->vmin) + std::max(0, c->st[0].hp); it.heal_max = (c->to_poison || c->to_rad ? 0 : c->vmax) + std::max(0, c->st[0].hp);
        it.kind = has(k, "stim") || has(k, "heal") || has(k, "trauma") ? Item::HEAL : Item::CHEM; return true;
    }
    if (e.type == "SkillConsumable") { it.skill = skill_id(e.p.str("skillType")); it.kind = it.skill == SK_FIRSTAID || it.skill == SK_DOCTOR ? Item::HEAL : Item::TOOL; it.heal_min = 8; it.heal_max = 20; it.count = std::max(1, e.p.num("Remaining uses", 1)); return true; }
    if (e.type == "Book") { it.kind = Item::BOOK; it.skill = skill_id(e.p.str("Skill Effected")); if (it.skill < 0) it.skill = SK_SMALL; return true; }
    if (e.type == "Trap") { const std::string t = e.p.str("Trap Type", "Pressure Mine"); it.kind = Item::TRAP; it.trap = t == "Timer Mine" ? 1 : t == "Trigger Mine" ? 2 : t == "Item Trap" ? 3 : 0; it.radius = e.p.real("Damage Radius", 3); it.dmin = e.p.num("Min Damage"); it.dmax = e.p.num("Max Damage"); it.dkind = kind_id(e.p.str("Damage Base Type")); it.special = special_id(e.p.str("Damage Special Type")); it.variant = e.p.str("Ammo Variant"); return true; }
    if (e.type == "TrapTrigger") { it.kind = Item::TRIGGER; return true; }
    if (e.type == "Geiger" || has(low(it.key), "geiger")) { it.kind = Item::GEIGER; return true; }
    if (e.type == "Lockpick") { Esh f; if (e.p.sub("Effect", f)) for (const auto& p : read_attribs(f)) if (p.first == 53) it.plus = p.second; if (!it.plus) it.plus = 20; it.skill = SK_LOCK; return true; }
    return e.type == "GenericItem" || e.type == "Book" || e.type == "Keys" || e.type == "Lockpick" || e.type == "Holodisk" || e.type == "Collectable" || e.type == "Geiger" || e.type == "RepairObject" || e.type == "Trap" || e.type == "TrapTrigger" || e.type == "CaptureItem";
}
const Item& World::hand(const Actor& a) const { return a.hand >= 0 && a.hand < static_cast<int>(a.inv.size()) && a.inv[static_cast<std::size_t>(a.hand)].w ? a.inv[static_cast<std::size_t>(a.hand)] : a.fists; }
const Weapon& World::weapon(const Actor& a) const { static const Weapon none = [] { Weapon w; w.title = "Unarmed"; w.cls = "Unarmed"; WMode m; m.name = "punch"; m.anim = "One"; m.range = 6.5f; m.ap = 3; w.modes.push_back(m); w.dmax = 4; return w; }(); const Item& i = hand(a); return i.w ? *i.w : none; }
const WMode& World::mode(const Actor& a) const { const Weapon& w = weapon(a); return w.modes[static_cast<std::size_t>(a.mode) % w.modes.size()]; }

// ------------------------------------------------------------------------------------------------ carregar
int World::add_actor(const Entity& e, V3 p) {
    Actor a; a.id = static_cast<int>(actors.size()); a.slot = e.slot;
    a.sprite_name = e.p.str("Sprite"); a.spr = sprite(a.sprite_name);
    if (!a.spr) return -1;
    a.tag = e.p.str("Tag Name"); a.say_random = e.p.str("Random Speech"); a.say_click = e.p.str("Click Speech"); a.ent = low(e.p.str("EntPath"));
    a.recruiter = e.p.num("Is RecruitMaster") != 0; a.keeper = e.p.num("Is QuarterMaster") != 0;
    a.level = std::max(1, e.p.num("Level", 1)); a.always_friend = e.p.num("Always Friend") != 0;
    a.key = e.p.str("Display Name"); a.title = title_of(a.key); a.race = e.p.str("Race Type"); a.p = p; a.home = p;
    a.bx = static_cast<float>(std::max(1, a.spr->bx)); a.by = static_cast<float>(std::max(2, a.spr->by)); a.bz = static_cast<float>(std::max(1, a.spr->bz));
    a.has_skin = e.p.color("Skin", a.skin); a.has_hair = e.p.color("Hair", a.hair); a.has_tcol = e.p.color("Team", a.tcol); a.xp = e.p.num("XP Reward");
    Esh at;
    if (e.p.sub("Attributes", at)) if (const Prop* q = at.find("esbin")) if (q->v.size() >= 16 + 28) for (int i = 0; i < 7; ++i) { std::int32_t v = 0; std::memcpy(&v, q->v.data() + 16 + i * 4, 4); if (v > 0 && v <= 20) a.special[i] = v; }
    if (e.p.sub("Attributes", at)) {                               // pericias marcadas e pontos a mais: no bloco binario ou por nome
        const Prop* q = at.find("esbin");
        if (q && q->v.size() >= 16 + 4 * 68) for (int i = 0; i < SK_SHOWN; ++i) { a.sk.tag[i] = q->v[static_cast<std::size_t>(16 + 62 * 4 + i)] == 1; std::int32_t v = 0; std::memcpy(&v, q->v.data() + 16 + (44 + i) * 4, 4); if (v > 0 && v < 300) a.sk.extra[i] = v; if (i == 0) { std::memcpy(&v, q->v.data() + 16 + 7 * 4, 4); if (v > 0 && v < 1000000) a.xp_total = static_cast<float>(v); } }
        Esh sub; static const char* st[7] = {"strength", "perception", "endurance", "charisma", "intelligence", "agility", "luck"};
        if (at.sub("Stats", sub)) for (int i = 0; i < 7; ++i) { const int v = sub.num(st[i]); if (v > 0 && v <= 20) a.special[i] = v; }
        if (at.sub("Skills", sub)) for (const Prop& t : sub.props) { std::string k = t.key.rfind("tg", 0) == 0 ? t.key.substr(2) : ""; if (!k.empty()) { k[0] = static_cast<char>(k[0] | 32); const int i = skill_id(k); if (i >= 0) a.sk.tag[i] = true; } else { const int i = skill_id(t.key); if (i >= 0) a.sk.extra[i] = sub.num(t.key.c_str()); } }
    }
    // v24.2: a ficha binaria inteira (offsets em inteiros de 4 bytes a partir do 16): 7 experiencia, 14 idade, 16 sexo, 17 raca, 18 vida a mais pelos
    // niveis; no byte 62*4 comecam 18 pericias marcadas, 27 tracos (os 16 primeiros sao dos humanos), 6 racas, e no 62*4+56 um inteiro por habilidade
    int hp_more = 0; bool eff_ok = false;
    if (e.p.sub("Attributes", at)) if (const Prop* q = at.find("esbin")) if (q->v.size() >= 16 + 62 * 4 + 56 + 4) {
        const std::uint8_t* b = q->v.data() + 16; auto num = [&](std::size_t o) { std::int32_t v; std::memcpy(&v, b + o, 4); return static_cast<int>(v); };
        for (int i = 0; i < TR_COUNT; ++i) if (b[62 * 4 + 18 + i] == 1) a.build.traits |= 1u << i;
        for (std::size_t o = 62 * 4 + 56, i = 0; 16 + o + 4 <= q->v.size() && i < 100; o += 4, ++i) { const int r = num(o), p = perk_from_file(static_cast<int>(i)); if (p >= 0 && r > 0 && r < 10) a.build.perk[p] = static_cast<std::uint8_t>(r); }
        a.age = std::clamp(num(14 * 4), 0, 999); a.female = num(16 * 4) == 1; hp_more = std::clamp(num(18 * 4), 0, 2000); if (a.xp_total > 0) a.level = std::max(a.level, level_for(static_cast<int>(a.xp_total)));
        eff_ok = true; int eff[7]; trait_special(a.build.traits & ~(1u << TR_NIGHT), a.special, eff); for (int i = 0; i < 7; ++i) if (a.special[i] <= 10) a.special[i] = eff[i];      // o arquivo guarda os atributos sem os tracos (a vida dos Bruiser confirma)
    }
    const bool sheet_level = a.xp_total > 0; a.sheet = eff_ok; a.refresh();
    if (a.level > 1 && !sheet_level) for (int i = 0; i < SK_COUNT; ++i) a.sk.v[i] += 3 * (a.level - 1);   // HIPOTESE: "o nivel aumenta as pericias" (EDITOR_README), sem o numero
    // vida: a do arquivo; sem ela, a formula do Fallout (15 + forca + 2 x resistencia)
    a.hp = base_hp(a.special) + (sheet_level ? hp_more : (a.level - 1) * hp_per_level(a.special)); a.ap = static_cast<float>(base_ap(a.special) + a.dv.ap);
    if (e.p.sub("Current Attributes", at)) { a.hp = at.num("hitPoints", a.hp); a.ap = at.real("actionPoints", a.ap); }
    a.hp = std::max(1, a.hp); a.hp_max = a.hp; a.ap = std::max(4.f, a.ap); a.ap_max = a.ap;
    if (const Entity* f = mis.at(e.p.handle("unarmedSlot1"))) { Item it; if (f->type == "Weapon" && item_from(*f, &mis, it)) a.fists = it; }
    auto carry = [&](const Entity* x, int count) -> int { Item it; if (!x || !item_from(*x, &mis, it)) return -1; if (count > 0 && it.kind != Item::WEAPON) it.count = count; a.inv.push_back(it); return static_cast<int>(a.inv.size()) - 1; };
    for (const char* h : {"Hand1", "Hand2", "Hand1_", "Hand2_"}) { const int i = carry(mis.at(e.p.handle(h)), 0); if (i >= 0 && a.hand < 0 && a.inv[static_cast<std::size_t>(i)].kind == Item::WEAPON) a.hand = i; }
    a.armour = carry(mis.at(e.p.handle("Armour")), 0);
    if (a.armour >= 0 && a.inv[static_cast<std::size_t>(a.armour)].kind != Item::ARMOUR) a.armour = -1;
    if (const Entity* v = mis.at(e.p.handle("Inventory"))) for (int i = 0; i < v->p.num("IListSz"); ++i) carry(mis.at(v->p.handle(("ILink" + std::to_string(i)).c_str())), v->p.num(("ILinkCnt" + std::to_string(i)).c_str()));
    a.turret = !a.spr->seq("StandWalk") && !a.spr->seq("CrouchWalk");
    if (e.p.find("animationRotation")) a.dir = e.p.num("animationRotation") & 7; else a.dir = 0;
    { const std::string ps = e.p.str("Posture", e.p.str("Start Posture")); if (ps == "Crouch") a.stance = a.want = Stance::Crouch; else if (ps == "Prone") a.stance = a.want = Stance::Prone; }
    a.off = e.p.num("deactivated") != 0;
    if (e.p.num("Make Dead")) { a.born_dead = a.dead = true; a.hp = 0; a.want = a.stance = Stance::Stand; a.say_random = e.p.str("Death Type"); }
    actors.push_back(std::move(a));
    return actors.back().id;
}

void World::spawn_player(V3 p, const Options& o) {
    Entity e; e.type = "Actor"; Actor a; a.id = static_cast<int>(actors.size());
    for (const std::string& s : {o.player_sprite, std::string("sprites/characters/LeatherMale.spr"), std::string("sprites/characters/TribalMale.spr")}) if (!a.spr) { a.sprite_name = s; a.spr = sprite(s); }
    a.key = "player"; a.title = "Warrior"; a.race = "Human"; a.player = true; a.npc = false; a.team = script.team_of.size() > 1 ? script.team_of[1] : 1; a.group = 1; a.p = a.home = p;
    a.hp = a.hp_max = 80; a.ap = a.ap_max = 10; const int sp[7] = {6, 7, 6, 5, 6, 8, 6}; std::copy(sp, sp + 7, a.special); a.sk.tag[SK_SMALL] = a.sk.tag[SK_BIG] = a.sk.tag[SK_ENERGY] = true; for (int& x : a.sk.extra) x = 25; a.refresh(); a.level = 5;
    auto give = [&](const char* ent, int n) { Entity x; Item it; if (!model(ent, x) || !item_from(x, nullptr, it)) { missing.push_back(ent); return; } if (it.kind != Item::WEAPON || it.w->clip == 0) it.count = n; a.inv.push_back(it); };
    // conjunto de teste (como nas cenas de teste): uma arma de cada classe, com a municao dela
    give("entities/weapons/Rifles/ak47Rifle.ent", 1); give("entities/weapons/Pistols/berettaPistol.ent", 1); give("entities/weapons/SMG/uziSub.ent", 1);
    give("entities/weapons/Rifles/combatShotgun.ent", 1); give("entities/weapons/Heavy/browningM2.ent", 1); give("entities/weapons/Minigun/lightMiniGun.ent", 1);
    give("entities/weapons/rocket/rocketLauncher.ent", 1); give("entities/weapons/Rifles/laserRifle.ent", 1); give("entities/weapons/Rifles/plasmaRifle.ent", 1); give("entities/weapons/Heavy/flamerHeavy.ent", 1);
    give("entities/weapons/Blades/combatKnife.ent", 1); give("entities/weapons/Melee/cattleProd.ent", 1); give("entities/weapons/Spear/spear.ent", 3); give("entities/weapons/Grenades/fragGrenade.ent", 8);
    std::vector<std::string> need; for (const Item& i : a.inv) if (i.w && !i.w->ammo_type.empty() && i.w->clip > 0 && std::find(need.begin(), need.end(), i.w->ammo_type) == need.end()) need.push_back(i.w->ammo_type);
    for (const std::string& f : files.list("entities/items/ammo/", ".ent")) {
        Entity x; Item it; if (!model(f, x) || !item_from(x, nullptr, it)) continue;
        const auto n = std::find(need.begin(), need.end(), it.ammo_type);
        if (n != need.end()) { it.count = 240; if (it.ammo_type.find("ocket") != std::string::npos) it.count = 20; a.inv.push_back(it); need.erase(n); }
    }
    give("entities/items/Armor/raiderArmor.ent", 1); if (!a.inv.empty() && a.inv.back().kind == Item::ARMOUR) a.armour = static_cast<int>(a.inv.size()) - 1;
    give("entities/items/Drugs/stimPack.ent", 10); give("entities/items/Enhancers/firstAidKit.ent", 5);
    if (model("entities/weapons/Punches/punchVersion1.ent", e)) item_from(e, nullptr, a.fists);
    a.hand = 0;
    actors.push_back(std::move(a)); player = actors.back().id; squad.push_back(player);
    idle(actors.back());
}

bool World::load(const Options& o, std::string& err, const std::function<void(const char*)>& step) {
    auto say = [&](const char* s) { if (step) step(s); };
    rng_.seed(o.seed); actors.clear(); objs.clear(); shots.clear(); fx.clear(); texts.clear(); log.clear(); sounds.clear(); missing.clear(); player = -1; time = 0; kills = 0; tiles.clear(); teams.clear(); squad.clear(); way_.clear(); groups_.clear(); exit_.clear(); dir.reset(); match.reset(); mail.clear(); me = o.me; puppet = !o.authority; multiplayer = false; tb.on = false; tb.mode = 0; if (!camp) camp = &own;
    say("textos"); Bytes d; std::string e;
    if (text.empty()) for (const char* t : {"locale/game/items.txt", "locale/game/characters.txt", "locale/game/misc.txt", "locale/game/generic_mission.txt", "locale/game/ammo.txt", "locale/game/chems.txt", "locale/game/reason.txt", "locale/game/stat.txt"}) if (files.read(t, d, e)) read_locale(d, text);
    if (sound_n_.empty()) for (const std::string& s : files.list("sound/game/", ".wav")) {
        std::string k = s.substr(11, s.size() - 15); std::size_t n = k.size(); while (n > 0 && k[n - 1] >= '0' && k[n - 1] <= '9') --n;
        if (n < k.size() && k.size() - n < 3) { int& c = sound_n_[k.substr(0, n)]; c = std::max(c, std::atoi(k.c_str() + n)); } else sound_n_[k] = std::max(sound_n_[k], 0);
    }
    load_combat_text(); taunt_t_ = 0; say("missao"); if (!files.read(o.mission, d, err)) return false;
    mis = Mission{}; if (!read_mission(d, mis, err)) return false;
    mis.name = o.mission;
    if (!read_script(d, script, e)) log.push_back("script: " + e);
    teams = script.teams; load_ai_tables();
    dir = std::make_unique<Director>(*this, script, *camp);
    if (!script.speech_file.empty()) { Bytes t; if (files.read(script.speech_file, t, e)) read_locale(t, dir->text); }
    for (const TileInst& t : mis.inst) if (t.kind & 1) for (int z = t.z0; z < t.z1; ++z) for (int x = t.x0; x < t.x1; ++x) exit_[(static_cast<std::int64_t>(x) << 32) ^ static_cast<std::uint32_t>(z)] = 1;
    say("ladrilhos"); tiles.resize(mis.tiles.size());
    int bad = 0;
    for (std::size_t i = 1; i < tiles.size(); ++i) { Bytes t; if (!files.read(mis.tiles[i], t, e) || !read_tile(t, tiles[i], e)) { ++bad; missing.push_back(mis.tiles[i]); } tiles[i].name = mis.tiles[i]; }
    if (bad * 2 > static_cast<int>(tiles.size())) { err = "faltam " + std::to_string(bad) + " ladrilhos deste mapa"; return false; }
    say("colisao"); nav_ = std::make_unique<Nav>(); nav_->build(mis, tiles);
    say("entidades");
    V3 start{}; bool have = false; std::vector<V3> spawns; std::map<int, const Entity*> ctrl; groups_.assign(std::max<std::size_t>(script.players.size(), 2), Group{});
    for (const Entity& x : mis.ents) {
        if (x.type == "Controller") {
            const int g = x.p.num("Player Index", -1); ctrl.emplace(g, &x);
            if (g >= 0 && g < static_cast<int>(groups_.size())) { Group& G = groups_[static_cast<std::size_t>(g)]; G.state = x.p.str("Controller Type", "Stationary"); G.arg = x.p.str("Move Target Tag"); G.retreat = x.p.str("Retreat Zone"); G.work = x.p.str("Working Zone"); G.never_leave = x.p.num("Never Leave Zone") != 0; G.communicate = x.p.num("Communicate", 3); }
        }
        float f[3]; if (!x.p.pos("frame", f)) continue;
        const V3 p{f[0] * kU, f[1] * kU, f[2] * kU};
        if (x.type == "SpawnPoint") { spawns.push_back(p); if (!have && (x.p.str("Type") == "Specific Player" || spawns.size() == 1)) { start = p; have = true; } }
        else if (x.type == "WayPoint") {
            Way w; w.p = p; w.index = x.p.num("Waypoint Index"); w.pause = x.p.real("Pause Time"); w.action = x.p.str("Action"); if (x.p.num("Use Direction")) w.dir = x.p.num("animationRotation") & 7;
            const std::string l = x.p.str("Next Waypoint List"); for (std::size_t i = 0; i < l.size();) { char* q = nullptr; const long v = std::strtol(l.c_str() + i, &q, 10); if (q == l.c_str() + i) { ++i; continue; } if (v >= 0) w.next.push_back(static_cast<int>(v)); i = static_cast<std::size_t>(q - l.c_str()); }
            way_[low(x.p.str("Tag Name"))].push_back(w);
        }
    }
    auto snap = [&](V3 p) { float y; if (ground(p.x, p.z, p.y + 2, y)) p.y = y; return p; };
    for (const Entity& x : mis.ents) {
        float f[3]; if (!x.p.pos("frame", f)) continue;
        const V3 p{f[0] * kU, f[1] * kU, f[2] * kU};
        if (x.type == "Actor") {
            const int i = add_actor(x, snap(p)); if (i < 0) continue;
            Actor& a = actors[static_cast<std::size_t>(i)];
            const int pi = x.p.num("Player Index"); a.group = pi; a.team = pi >= 0 && pi < static_cast<int>(script.team_of.size()) ? script.team_of[static_cast<std::size_t>(pi)] : 0;
            // IA: o BaseAI ligado em "Attached" diz a natureza; o Controller do mesmo grupo (Player Index), a agressao e a patrulha
            if (const Entity* c = mis.at(x.p.handle("Attached"))) if (c->type == "BaseAI") { a.nature = c->p.str("Nature", "Default"); a.coward = a.nature == "Coward"; a.tactic = c->p.str("Tactic"); a.sleeping = c->p.num("Sleeping") != 0; a.use_cover = c->p.num("Use Cover", 1) != 0; }
            const auto g = ctrl.find(pi);
            if (g != ctrl.end()) { const Esh& c = g->second->p; a.aggression = c.num("Aggression", 5); a.mobility = c.num("Mobility", 5); a.move_prio = c.num("Move Type Priority", 5); if (c.str("Controller Type") == "Deactivate") a.off = true; }
            a.say_t = rnd(2, 14);
            if (a.born_dead) { const std::string k = a.say_random; a.say_random.clear(); for (const std::string& n : {"Death" + k, std::string("Death"), std::string("StandFallback")}) if (const Seq* q = a.spr->seq(n)) { a.seq = q; a.seq_name = n; for (int v : q->frames) if (v >= 0) a.frame = v; a.fi = static_cast<int>(q->frames.size()); a.done = true; break; }
                Object c; c.kind = Object::CORPSE; c.key = a.key; c.title = a.title; c.tag = a.tag; c.p = a.p; c.slot = a.id; c.bx = 5; c.by = 2; c.bz = 5; c.items = a.inv; a.inv.clear(); a.hand = a.armour = -1; objs.push_back(std::move(c)); }
            else idle(a);
            a.think = rnd(0, 0.4f);
            if (pi == 1 && !a.dead && !o.match) { a.player = true; a.npc = false; squad.push_back(a.id); }   // ja vem no esquadrao (Farsight e Stitch na missao 1)
            continue;
        }
        if (x.type == "Vehicle") { add_vehicle(x, snap(p)); continue; }
        Object b; b.slot = x.slot; b.p = p; b.key = x.p.str("Display Name"); b.title = title_of(b.key); b.sprite_name = x.p.str("Sprite"); b.sound = low(x.p.str("Type of sounds")); b.tag = x.p.str("Tag Name"); b.group = x.p.num("Player Index", -1);
        { const auto t = text.find("desc_" + low(b.key)); if (t != text.end()) b.look = t->second; }
        float fr[12]; if (x.p.frame("frame", fr)) b.dir = dir8(fr[6], fr[8]); if (x.p.find("animationRotation")) b.dir = x.p.num("animationRotation") & 7;
        if (x.type == "RotatingDoor" || x.type == "Door") { b.kind = Object::DOOR; b.locked = x.p.num("Is Locked") != 0; b.unlock = x.p.num("Chance to Unlock"); b.open = x.p.num("Is Open") != 0; b.auto_close = x.p.num("Auto Close") != 0; b.sensor = x.p.num("Sensor Open") != 0; b.solid = true; }
        else if (x.type == "Container") { b.kind = Object::CONTAINER; b.solid = true; if (const Entity* v = mis.at(x.p.handle("Inventory"))) for (int i = 0; i < v->p.num("IListSz"); ++i) { Item it; const Entity* q = mis.at(v->p.handle(("ILink" + std::to_string(i)).c_str())); if (q && item_from(*q, &mis, it)) { const int n = v->p.num(("ILinkCnt" + std::to_string(i)).c_str()); if (n > 0) it.count = n; b.items.push_back(it); } } }
        else if (x.type == "Breakable" || x.type == "StateBreakable" || x.type == "PowerNode") { b.kind = Object::BREAKABLE; b.on = x.p.num("On:", 1) != 0; b.solid = true; b.hp = x.type == "PowerNode" ? static_cast<int>(x.p.real("Max Hit Points", 40)) : 20; Esh at; if (x.p.sub("Current Attributes", at)) b.hp = std::max(1, at.num("hitPoints", 20)); b.blast_r = x.p.real("Damage Radius") * kU; b.blast_min = x.p.num("Min Damage"); b.blast_max = x.p.num("Max Damage"); }
        else if (x.type == "Light") { b.kind = Object::LIGHT; b.radius = x.p.real("Radius (meters)", 4) * kU; b.night = x.p.num("Night Only") != 0; b.on = true; if (const Prop* c = x.p.find("Color1")) if (c->v.size() >= 12) std::memcpy(b.rgb, c->v.data(), 12); b.sprite_name.clear(); }
        else if (x.type == "Switch" || x.type == "Alarm" || x.type == "ScienceSwitch") { b.kind = Object::SWITCH; b.on = x.p.num("On") != 0; b.alarm = x.type == "Alarm"; b.science = x.type == "ScienceSwitch"; b.unlock = x.p.num("Science Difficulty"); b.title = title_of(b.key.empty() ? x.type : b.key); }
        else if (x.type == "Scenary" || x.type == "StateScenary") { b.kind = Object::SCENERY; b.on = x.p.num("On:", 1) != 0; }
        else if (x.type == "Trap" && x.p.num("Activated")) { b.kind = Object::TRAP; b.on = true; b.hidden = x.p.num("Hidden") != 0; b.unlock = x.p.num("Difficulty"); b.blast_r = x.p.real("Damage Radius", 3) * kU; b.blast_min = x.p.num("Min Damage", 20); b.blast_max = x.p.num("Max Damage", 40); b.dkind = kind_id(x.p.str("Damage Base Type")); b.special = special_id(x.p.str("Damage Special Type")); b.look = x.p.str("Ammo Variant"); if (x.p.str("Trap Type") == "Trigger Mine" || x.p.str("Trap Type") == "Item Trap") b.sensor = false; else b.sensor = true; Item it; if (item_from(x, &mis, it)) b.items.push_back(it); }
        else if (x.type == "Radiation") { b.kind = Object::RADZONE; b.radius = x.p.real("Radius", 3) * kU; b.on = true; b.sprite_name.clear(); }
        else if (x.type == "Deathtrap") { b.kind = Object::DEATHTRAP; b.on = false;      // quem liga e o gatilho da missao
            b.blast_max = x.p.num("Damage", 20); b.dkind = kind_id(x.p.str("Damage Type")); b.delay = std::max(0.3f, x.p.real("Repeat Interval", 1)); }
        else if (x.type == "EffectSpawn") { b.kind = Object::SPAWNFX; if (const Prop* q = x.p.find("Sprite to use")) b.fx_sprite = Esh{{*q}}.str("Sprite to use"); b.fx_wav = low(x.p.str("Wav to play")); b.delay = x.p.real("Random delay"); b.sprite_name.clear(); }
        else if (x.type == "CaptureItem") { if (!o.match) continue; b.kind = Object::FLAG; b.group = x.p.num("CaptureTeam"); b.title = "Flag"; }
        else { Item it; if (!item_from(x, &mis, it)) continue; b.kind = Object::PICKUP; b.items.push_back(it); }
        if (!b.sprite_name.empty()) { b.spr = sprite(b.sprite_name); if (!b.spr) continue; b.bx = static_cast<float>(std::max(1, b.spr->bx)); b.by = static_cast<float>(std::max(1, b.spr->by)); b.bz = static_cast<float>(std::max(1, b.spr->bz)); if (b.dir % 4 >= 2) std::swap(b.bx, b.bz); }
        if (b.spr) { b.seq = b.spr->seq(b.kind == Object::DOOR || b.kind == Object::CONTAINER ? (b.open ? "Opened" : "Closed") : b.kind == Object::SWITCH || b.kind == Object::SCENERY ? (b.on ? "On" : "Off") : "default"); if (!b.seq && b.open) b.seq = b.spr->seq("OpenedIn"); if (!b.seq) b.seq = b.spr->seq("default"); if (!b.seq && !b.spr->seqs.empty()) b.seq = &b.spr->seqs[0]; if (b.seq) for (int q : b.seq->frames) if (q >= 0) { b.frame = q; break; } }
        objs.push_back(std::move(b));
    }
    for (Object& b : objs) if (b.kind == Object::CONTAINER || b.kind == Object::BREAKABLE || (b.kind == Object::DOOR && b.locked)) block(b, true);
    if (o.match) {                                                             // v24.3: partida em rede: os esquadroes vao para os pontos de nascer dos times
        base_actors_ = actors.size(); base_objs_ = objs.size(); match = std::make_unique<Match>(*this, *o.match, o.sides); match->authority = o.authority; multiplayer = true; if (!match->place_all(err)) return false; refresh_sides(); hero = squad.empty() ? -1 : squad[0]; if (player < 0 && !actors.empty()) player = squad.empty() ? 0 : squad[0]; if (o.match->turn) set_turn_mode(1); if (dir) dir->start(); return true;
    }
    if (!have) { for (const Actor& a : actors) if (a.neutral) { start = a.p; have = true; break; } }
    if (!have && !nav_->ny.empty()) {                                          // mapa sem ponto de nascer: o centro
        const float cx = static_cast<float>(mis.lo[0] + mis.hi[0]) / 2, cz = static_cast<float>(mis.lo[2] + mis.hi[2]) / 2;
        for (int r = 0; r < 200 && !have; r += 4) for (int k = 0; k < 16 && !have; ++k) { const float q = static_cast<float>(k) * kPi / 8; float y; V3 p{cx + std::cos(q) * static_cast<float>(r), static_cast<float>(mis.lo[1]), cz + std::sin(q) * static_cast<float>(r)}; if (walkable(p, y)) { p.y = y; start = p; have = true; } }
    }
    if (!have) { err = "mapa sem lugar para o jogador"; return false; }
    say("jogador"); 
    {   // o ponto pode cair num vao: procura o chao andavel mais perto
        V3 p = snap(start); float y;
        for (int r = 0; r < 40 && !walkable(p, y); ++r) { const float q = static_cast<float>(r) * 2.4f; p = snap({start.x + std::cos(q) * static_cast<float>(r), start.y, start.z + std::sin(q) * static_cast<float>(r)}); }
        if (!o.squad.empty()) {                                                // a campanha traz o esquadrao; quem o mapa ja colocou no grupo 1 e nao esta na lista continua (missao 1)
            for (std::size_t k = 0; k < o.squad.size(); ++k) {
                Actor a = o.squad[k]; V3 q = p; bool ok = false;
                for (int t = 0; t < 60 && !ok; ++t) { const float r = k ? 3.5f + 0.35f * static_cast<float>(t) : 0.2f * static_cast<float>(t), g = static_cast<float>(k) * 1.05f + static_cast<float>(t) * 0.9f; V3 c{p.x + std::cos(g) * r, p.y + 1, p.z + std::sin(g) * r}; if (!walkable(c, y)) continue; c.y = y; ok = true; for (const Actor& z : actors) if (z.group == 1 && dist(z.p, c) < 3.2f) ok = false; if (ok) q = c; }
                a.id = static_cast<int>(actors.size()); a.p = a.home = q; a.group = 1; a.team = script.team_of.size() > 1 ? script.team_of[1] : 1; a.player = true; a.npc = false; a.spr = sprite(a.sprite_name); if (!a.spr) continue;
                a.seq = nullptr; a.seq_name.clear(); a.stance = a.want = Stance::Stand; a.ap = a.ap_max; a.path.clear(); a.ord = Actor::IDLE; a.dead = a.fallen = a.busy = false; a.target = a.obj = -1; a.hp = std::max(1, a.hp);
                actors.push_back(std::move(a)); squad.insert(squad.begin() + static_cast<std::ptrdiff_t>(k), actors.back().id); idle(actors.back());
            }
            player = squad.empty() ? -1 : squad[static_cast<std::size_t>(std::clamp(o.leader, 0, static_cast<int>(squad.size()) - 1))];
        } else if (!squad.empty() && !o.test_kit) player = squad[0];
        else { const std::vector<int> old = squad; squad.clear(); spawn_player(p, o); squad.insert(squad.end(), old.begin(), old.end()); }
        if (player < 0) spawn_player(p, o);
    }
    if (o.arena_enemies > 0) {                                                 // cenas de teste: inimigos do proprio jogo nos outros pontos de nascer
        std::vector<std::string> ents = files.list(o.arena_kind == "all" ? "entities/actors/" : "entities/actors/" + low(o.arena_kind) + "/", ".ent");
        std::vector<V3> pts; for (const V3& s : spawns) if (dist(s, start) > 40) pts.push_back(s);
        for (int i = 0, n = 0; n < o.arena_enemies && i < o.arena_enemies * 6 && !ents.empty(); ++i) {
            Entity x; if (!model(ents[static_cast<std::size_t>(rnd(0, static_cast<float>(ents.size()) - 0.01f))], x) || x.type != "Actor") continue;
            V3 p = pts.empty() ? start : pts[static_cast<std::size_t>(n) % pts.size()]; float y; bool ok = false;
            for (int t = 0; t < 40 && !ok; ++t) { const float r = pts.empty() ? rnd(60, 160) : rnd(0, 14), q = rnd(0, 2 * kPi); V3 s{p.x + std::cos(q) * r, p.y + 3, p.z + std::sin(q) * r}; if (walkable(s, y)) { s.y = y; p = s; ok = true; } }
            if (!ok) continue;
            const int id = add_actor(x, p); if (id < 0) continue;
            Actor& a = actors[static_cast<std::size_t>(id)]; a.angry = !o.peaceful; a.nature = "Default"; a.group = 100 + n / 3; a.team = -1; a.aggression = 5; a.mobility = 5;
            // o .ent guarda a arma dentro dele mesmo (Hand1 = <entity>)
            for (const char* h : {"Hand1", "unarmedSlot1", "Armour"}) if (const Prop* q = x.p.find(h)) if (q->v.size() > 32) { Bytes b(q->v.begin() + 4, q->v.end()); Entity w; Item it; std::string er; if (read_entity_file(b, w, er) && item_from(w, nullptr, it)) { if (h[0] == 'u') a.fists = it; else { a.inv.push_back(it); if (h[0] == 'A') { if (it.kind == Item::ARMOUR) a.armour = static_cast<int>(a.inv.size()) - 1; } else if (it.w) a.hand = static_cast<int>(a.inv.size()) - 1; } } }
            if (a.hand < 0) { static const char* kArms[] = {"entities/weapons/Rifles/ak47Rifle.ent", "entities/weapons/Pistols/berettaPistol.ent", "entities/weapons/SMG/uziSub.ent", "entities/weapons/Melee/ironPipe.ent", "entities/weapons/Blades/machete.ent"}; Entity w; Item it; if (a.spr->seq("StandAttackRifleSingle") && model(kArms[n % 5], w) && item_from(w, nullptr, it)) { a.inv.push_back(it); a.hand = static_cast<int>(a.inv.size()) - 1; } }
            idle(a); ++n;
        }
    }
    for (const Options::Car& c : o.cars) {                                      // v24.2: o veiculo em que o esquadrao saiu da ultima missao vem junto
        Entity x; if (player < 0 || !model(c.ent, x) || x.type != "Vehicle") continue; const V3 s = actors[static_cast<std::size_t>(player)].p;
        for (int t = 0; t < 400; ++t) {
            const float r = 14 + 0.25f * static_cast<float>(t), q = static_cast<float>(t) * 0.77f; V3 p{s.x + std::cos(q) * r, s.y, s.z + std::sin(q) * r}; float y; if (!fits_big(p, 7, y)) continue; bool ok = true;
            for (const Actor& z : actors) if (!z.off && dist(z.p, p) < 12) ok = false;
            if (!ok) continue;
            p.y = y; if (add_vehicle(x, p)) { Actor& v = actors.back(); v.ent = c.ent; if (c.hp > 0) v.hp = std::min(c.hp, static_cast<int>(v.hp_max)); } break;
        }
    }
    for (std::size_t i = 0; i < o.band.size(); ++i) {                           // v24.2: encontro: o bando nasce junto, longe do esquadrao
        static V3 c; Entity x; if (!model(o.band[i].ent, x) || x.type != "Actor") continue; V3 p = start; float y; bool ok = false;
        if (i == 0) { ok = false; for (int t = 0; t < 200 && !ok; ++t) { const float r = rnd(70, 130), q = rnd(0, 2 * kPi); const V3 s{start.x + std::cos(q) * r, start.y + 3, start.z + std::sin(q) * r}; std::vector<V3> way; Actor probe; probe.p = start; if (walkable(s, y)) { c = {s.x, y, s.z}; budget_ = 1 << 20; ok = find_path(probe, c, way, false); } } if (!ok) c = start; }
        ok = false; for (int t = 0; t < 60 && !ok; ++t) { const float r = rnd(0, 8.f + static_cast<float>(t) * 0.4f), q = rnd(0, 2 * kPi); const V3 s{c.x + std::cos(q) * r, c.y + 3, c.z + std::sin(q) * r}; if (!walkable(s, y)) continue; ok = true; for (const Actor& z : actors) ok &= z.dead || std::hypot(z.p.x - s.x, z.p.z - s.z) > 3.2f; if (ok) p = {s.x, y, s.z}; }
        if (!ok) continue; const int id = add_actor(x, p); if (id < 0) continue; Actor& a = actors[static_cast<std::size_t>(id)];
        a.angry = !o.band_friend; a.always_friend = o.band_friend; a.nature = "Default"; a.group = 100; a.team = -1; a.aggression = 5; a.mobility = 5; if (a.level < o.band[i].level) { a.level = o.band[i].level; a.hp = a.hp_max = base_hp(a.special) + (a.level - 1) * hp_per_level(a.special); for (int& k : a.sk.extra) k += 4 * (a.level - 1); a.refresh(); }
        for (const char* h : {"Hand1", "unarmedSlot1", "Armour"}) if (const Prop* q = x.p.find(h)) if (q->v.size() > 32) { Bytes b(q->v.begin() + 4, q->v.end()); Entity w; Item it; std::string er; if (read_entity_file(b, w, er) && item_from(w, nullptr, it)) { if (h[0] == 'u') a.fists = it; else { a.inv.push_back(it); if (h[0] == 'A') { if (it.kind == Item::ARMOUR) a.armour = static_cast<int>(a.inv.size()) - 1; } else if (it.w) a.hand = static_cast<int>(a.inv.size()) - 1; } } }
        idle(a);
    }
    for (int i : squad) { Actor& a = actors[static_cast<std::size_t>(i)]; if (a.clock >= 0 && camp->hours > a.clock) { const float h = camp->hours - a.clock; pass_time(a, h * 1200.f); if (a.build.rank(PK_BONSAI)) { Item f; const int n = std::min(3, static_cast<int>(h / 8)); if (n > 0 && item_model("entities/items/food/fruitfood.ent", f)) { f.count = n; stack(a.inv, f); } }      // Bonsai: a arvore na cabeca da frutas (HIPOTESE: uma a cada 8 horas, 3 no maximo)
        if (!a.dead) a.hp = std::min(a.hp_max, a.hp + static_cast<int>(h / 3.f) * heal_rate(a.special, a.dv)); } a.clock = camp->hours; a.overwatch = false; }      // a viagem gasta as drogas; heal rate a cada 3 horas (regra da serie)
    refresh_sides();
    for (Actor& a : actors) if (a.neutral && !a.dead && !a.vehicle) { const int full = base_hp(a.special) + (a.level - 1) * hp_per_level(a.special); if (a.hp_max < full) a.hp_max = full; }   // feridos do mapa (missao 9): a vida cheia vem da formula
    hero = squad.empty() ? player : squad[0]; base_actors_ = actors.size(); base_objs_ = objs.size();
    if (o.story) { say("gatilhos"); dir->start(); }
    return true;
}

// ------------------------------------------------------------------------------------------------ chao, visao, caminho
bool World::ground(float x, float z, float near_y, float& y) const {
    const Nav& n = *nav_; const int cx = static_cast<int>(std::floor(x)) - n.x0, cz = static_cast<int>(std::floor(z)) - n.z0;
    float best = -1e9f, above = 1e9f;
    for (std::uint32_t s = n.cs(cx, cz); s < n.ce(cx, cz); ++s) if (n.span[s].f & 1) { const float t = n.span[s].y1; if (t <= near_y + kStep) best = std::max(best, t); else above = std::min(above, t); }
    if (best > -1e8f) { y = best; return true; }
    if (above < 1e8f) { y = above; return true; }
    return false;
}
bool World::walkable(V3 p, float& y, int tall) const {
    const Nav& n = *nav_; if (!ground(p.x, p.z, p.y, y) || std::fabs(y - p.y) > 12) return false;
    if (!n.fits(static_cast<int>(std::floor(p.x)) - n.x0, static_cast<int>(std::floor(p.z)) - n.z0, static_cast<int>(y), tall)) return false;
    for (const Object& b : objs) if (b.solid && !b.open && !b.gone && (b.kind != Object::DOOR || b.locked) && std::fabs(b.p.x - p.x) < b.bx / 2 + 1.2f && std::fabs(b.p.z - p.z) < b.bz / 2 + 1.2f && y < b.p.y + b.by && y + 6 > b.p.y) return false;
    return true;
}
bool World::ray(V3 a, V3 b, V3& hit) const {
    const Nav& n = *nav_; const float L = dist(a, b); const int k = std::max(1, static_cast<int>(L * 2)); int lx = -99999, lz = -99999; 
    for (int i = 1; i <= k; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(k); const V3 p{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
        const int x = static_cast<int>(std::floor(p.x)) - n.x0, z = static_cast<int>(std::floor(p.z)) - n.z0; (void)lx; (void)lz;
        for (std::uint32_t s = n.cs(x, z); s < n.ce(x, z); ++s) if ((n.span[s].f & 2) && p.y >= n.span[s].y0 && p.y < n.span[s].y1) { hit = p; return true; }
    }
    float bt = 2; for (const Object& o : objs) if (o.solid && !o.open && !o.gone && o.kind != Object::BREAKABLE) {      // portas fechadas e baus
        float t0 = 0, t1 = 1; const float lo[3] = {o.p.x - o.bx / 2, o.p.y, o.p.z - o.bz / 2}, hi[3] = {o.p.x + o.bx / 2, o.p.y + o.by, o.p.z + o.bz / 2}, s[3] = {a.x, a.y, a.z}, d[3] = {b.x - a.x, b.y - a.y, b.z - a.z}; bool in = true;
        for (int i = 0; i < 3 && in; ++i) { if (std::fabs(d[i]) < 1e-5f) { in = s[i] >= lo[i] && s[i] <= hi[i]; continue; } float u = (lo[i] - s[i]) / d[i], v = (hi[i] - s[i]) / d[i]; if (u > v) std::swap(u, v); t0 = std::max(t0, u); t1 = std::min(t1, v); in = t0 <= t1; }
        if (in && t0 < bt) bt = t0;
    }
    if (bt <= 1) { hit = {a.x + (b.x - a.x) * bt, a.y + (b.y - a.y) * bt, a.z + (b.z - a.z) * bt}; return true; }
    return false;
}
bool World::sees(const Actor& a, V3 b, float bh) const { V3 h; const V3 e{a.p.x, a.p.y + eye(a), a.p.z}; return !ray(e, {b.x, b.y + bh * 0.8f, b.z}, h) || !ray(e, {b.x, b.y + bh * 0.4f, b.z}, h); }
// a parte do alvo que da para ver daqui: o tiro vai nela. (Ate o v24.1 mirava sempre no meio do corpo: atras de um muro baixo ou caixote,
// o alvo era visto, a chance aparecia e todos os tiros batiam no obstaculo. Achado pelo robo que joga a campanha.)
V3 World::aim_point(const Actor& a, const Actor& t) const { const V3 e{a.p.x, a.p.y + eye(a), a.p.z}; V3 h; for (const float k : {0.55f, 0.8f, 0.4f, 0.95f}) { const V3 q{t.p.x, t.p.y + tall(t) * k, t.p.z}; if (!ray(e, q, h)) return q; } return {t.p.x, t.p.y + tall(t) * 0.55f, t.p.z}; }
bool World::roof_over(V3 p, float& ry) const {
    const Nav& n = *nav_; int c = 0; ry = 1e9f; const int x = static_cast<int>(std::floor(p.x)) - n.x0, z = static_cast<int>(std::floor(p.z)) - n.z0;
    for (std::uint32_t s = n.cs(x, z); s < n.ce(x, z); ++s) if (n.span[s].y0 >= p.y + 6) { ry = std::min(ry, static_cast<float>(n.span[s].y0)); ++c; }
    return c > 0;
}
int World::enemies_left() const { int n = 0; for (const Actor& a : actors) if (a.hostile && !a.dead && !a.off) ++n; return n; }

void World::block(Object& o, bool on) {                                       // marca os nos em volta como ocupados (portas trancadas, baus, barris)
    Nav& n = *nav_; const int r = 1;
    const int i0 = static_cast<int>(std::floor((o.p.x - o.bx / 2 - static_cast<float>(n.x0)) / 2)) - r + 1, i1 = static_cast<int>(std::floor((o.p.x + o.bx / 2 - static_cast<float>(n.x0)) / 2)) + r - 1 + 0;
    const int k0 = static_cast<int>(std::floor((o.p.z - o.bz / 2 - static_cast<float>(n.z0)) / 2)) - r + 1, k1 = static_cast<int>(std::floor((o.p.z + o.bz / 2 - static_cast<float>(n.z0)) / 2)) + r - 1 + 0;
    for (int k = k0; k <= k1; ++k) for (int i = i0; i <= i1; ++i) { if (i < 0 || k < 0 || i >= n.nw || k >= n.nd) continue; const std::size_t c = static_cast<std::size_t>(k) * static_cast<std::size_t>(n.nw) + static_cast<std::size_t>(i);
        for (std::uint32_t q = n.ns[c]; q < n.ns[c + 1]; ++q) if (std::fabs(static_cast<float>(n.ny[q]) - o.p.y) < 8) n.blocked[q] = static_cast<std::uint8_t>(std::clamp(n.blocked[q] + (on ? 1 : -1), 0, 255)); }
}

// tudo que se alcanca a pe a partir de um ponto. doors = conta as portas trancadas como abertas (chave, gazua ou gatilho)
std::vector<std::uint8_t> World::flood(V3 from, bool doors) const {
    const Nav& n = *nav_; std::vector<std::uint8_t> m(n.ny.size(), 0), b = n.blocked; if (m.empty()) return m;
    if (doors) for (const Object& o : objs) if (o.kind == Object::DOOR && o.locked) for (int k = static_cast<int>((o.p.z - o.bz / 2 - static_cast<float>(n.z0)) / 2) - 1; k <= static_cast<int>((o.p.z + o.bz / 2 - static_cast<float>(n.z0)) / 2) + 1; ++k) for (int i = static_cast<int>((o.p.x - o.bx / 2 - static_cast<float>(n.x0)) / 2) - 1; i <= static_cast<int>((o.p.x + o.bx / 2 - static_cast<float>(n.x0)) / 2) + 1; ++i) { if (i < 0 || k < 0 || i >= n.nw || k >= n.nd) continue; const std::size_t c = static_cast<std::size_t>(k) * static_cast<std::size_t>(n.nw) + static_cast<std::size_t>(i); for (std::uint32_t q = n.ns[c]; q < n.ns[c + 1]; ++q) if (std::fabs(static_cast<float>(n.ny[q]) - o.p.y) < 8) b[q] = 0; }
    std::vector<std::pair<int, int>> st; for (int r = 0; r < 5 && st.empty(); ++r) for (int dz = -r; dz <= r; ++dz) for (int dx = -r; dx <= r; ++dx) { const int i = static_cast<int>(std::floor((from.x - static_cast<float>(n.x0)) / 2)) + dx, k = static_cast<int>(std::floor((from.z - static_cast<float>(n.z0)) / 2)) + dz, q = n.node_at(i, k, from.y, 5); if (q >= 0 && st.empty()) { st.push_back({q, k * n.nw + i}); m[static_cast<std::size_t>(q)] = 1; } }
    while (!st.empty()) { const auto [q, c] = st.back(); st.pop_back(); const int ci = c % n.nw, ck = c / n.nw; const float y = n.ny[static_cast<std::size_t>(q)];
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) { const int i = ci + dx, k = ck + dz; if ((!dx && !dz) || i < 0 || k < 0 || i >= n.nw || k >= n.nd) continue; const std::size_t u = static_cast<std::size_t>(k * n.nw + i);
            for (std::uint32_t t = n.ns[u]; t < n.ns[u + 1]; ++t) { if (m[t] || b[t]) continue; if (std::fabs(static_cast<float>(n.ny[t]) - y) > kStep && (n.ladders.empty() || !n.ladder(i * 2, k * 2, static_cast<int>(y), n.ny[t]))) continue; m[t] = 1; st.push_back({static_cast<int>(t), static_cast<int>(u)}); } }
        const auto l = n.links.find(q); if (l != n.links.end()) for (const Nav::Link& e : l->second) if (!m[static_cast<std::size_t>(e.to)] && !b[static_cast<std::size_t>(e.to)]) { m[static_cast<std::size_t>(e.to)] = 1; st.push_back({e.to, static_cast<int>(std::upper_bound(n.ns.begin(), n.ns.end(), static_cast<std::uint32_t>(e.to)) - n.ns.begin()) - 1}); } }
    return m;
}
bool World::flooded(const std::vector<std::uint8_t>& m, V3 p, float r) const {
    const Nav& n = *nav_; const int R = static_cast<int>(r / 2) + 1, ci = static_cast<int>(std::floor((p.x - static_cast<float>(n.x0)) / 2)), ck = static_cast<int>(std::floor((p.z - static_cast<float>(n.z0)) / 2));
    for (int dz = -R; dz <= R; ++dz) for (int dx = -R; dx <= R; ++dx) { if (dx * dx + dz * dz > R * R) continue; const int i = ci + dx, k = ck + dz; if (i < 0 || k < 0 || i >= n.nw || k >= n.nd) continue; const std::size_t u = static_cast<std::size_t>(k) * static_cast<std::size_t>(n.nw) + static_cast<std::size_t>(i); for (std::uint32_t t = n.ns[u]; t < n.ns[u + 1]; ++t) if (m[t] && std::fabs(static_cast<float>(n.ny[t]) - p.y) <= 9) return true; }
    return false;
}
bool World::find_path(const Actor& a, V3 to, std::vector<V3>& out, bool avoid) const {
    const Nav& n = *nav_; out.clear(); if (n.ny.empty()) return false;
    if (a.npc && budget_ <= 0) return false;                                 // tenta de novo no proximo pensamento
    const int limit = a.vehicle ? 400000 : a.npc ? 12000 : 90000;
    auto near = [&](V3 p, int rmax, bool free) { int b = -1; for (int r = 0; r <= rmax && b < 0; ++r) for (int dz = -r; dz <= r && b < 0; ++dz) for (int dx = -r; dx <= r && b < 0; ++dx) { if (std::max(std::abs(dx), std::abs(dz)) != r) continue; const int q = n.node(p.x + static_cast<float>(dx) * 2, p.z + static_cast<float>(dz) * 2, p.y, r < 2 ? 4.f : 7.f); if (q >= 0 && (!free || !n.blocked[static_cast<std::size_t>(q)])) b = q; } return b; };
    const int s = near(a.p, 4, false), g = near(to, 6, true);
    if (s < 0 || g < 0) return false;
    // coluna de cada no (busca na lista por coluna)
    auto col = [&](int q) { return static_cast<int>(std::upper_bound(n.ns.begin(), n.ns.end(), static_cast<std::uint32_t>(q)) - n.ns.begin()) - 1; };
    static thread_local std::vector<float> cost; static thread_local std::vector<int> from; static thread_local std::vector<std::uint32_t> mark; static thread_local std::uint32_t gen = 0;
    if (mark.size() != n.ny.size()) { mark.assign(n.ny.size(), 0); cost.resize(n.ny.size()); from.resize(n.ny.size()); gen = 0; }
    ++gen;
    const int gc = col(g), gi = gc % n.nw, gk = gc / n.nw;
    std::vector<std::pair<int, int>> busy; if (avoid) for (const Actor& o : actors) if (o.id != a.id && !o.dead && o.ord != Actor::MOVE) busy.push_back({static_cast<int>((o.p.x - static_cast<float>(n.x0)) / 2), static_cast<int>((o.p.z - static_cast<float>(n.z0)) / 2)});
    struct Q { float f; int q, c; bool operator<(const Q& o) const { return f > o.f; } };
    std::priority_queue<Q> open; const int sc = col(s);
    auto h = [&](int c) { const float dx = static_cast<float>(std::abs(c % n.nw - gi)), dz = static_cast<float>(std::abs(c / n.nw - gk)); return std::max(dx, dz) + 0.4142f * std::min(dx, dz); };
    // v24.1: o carro e largo. Passar rente a parede custa caro (e um vao de pedestre, mais ainda), entao ele escolhe a rua
    static thread_local std::vector<std::uint8_t> room; if (a.vehicle) room.assign(n.ny.size(), 255);
    auto open_at = [&](int i, int k, float y) { if (i < 0 || k < 0 || i >= n.nw || k >= n.nd) return false; const std::size_t u = static_cast<std::size_t>(k * n.nw + i); for (std::uint32_t q = n.ns[u]; q < n.ns[u + 1]; ++q) if (!n.blocked[q] && std::fabs(static_cast<float>(n.ny[q]) - y) <= 4) return true; return false; };
    auto wide = [&](std::uint32_t q, int i, int k) -> float {
        std::uint8_t& r = room[q]; if (r == 255) { r = 0; const float y = static_cast<float>(n.ny[q]); for (int R = 1; R <= 4; ++R) { bool ok = true; for (int j = 0; j < 8 && ok; ++j) { constexpr int X[8] = {1, 1, 0, -1, -1, -1, 0, 1}, Z[8] = {0, 1, 1, 1, 0, -1, -1, -1}; ok = open_at(i + X[j] * R, k + Z[j] * R, y); } if (!ok) break; r = static_cast<std::uint8_t>(R); } }
        return r == 0 ? 250.f : r == 1 ? 60.f : r == 2 ? 10.f : r == 3 ? 2.f : 0.f;
    };
    cost[static_cast<std::size_t>(s)] = 0; from[static_cast<std::size_t>(s)] = -1; mark[static_cast<std::size_t>(s)] = gen; open.push({h(sc), s, sc});
    int best = s; float bh = h(sc); int pops = 0;
    while (!open.empty() && pops++ < limit) {
        const Q c = open.top(); open.pop();
        if (c.f > cost[static_cast<std::size_t>(c.q)] + h(c.c) + 1e-3f) continue;
        if (c.q == g) { best = g; break; }
        if (h(c.c) < bh) { bh = h(c.c); best = c.q; }
        const int ci = c.c % n.nw, ck = c.c / n.nw; const float y = n.ny[static_cast<std::size_t>(c.q)];
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
            const int i = ci + dx, k = ck + dz; if ((!dx && !dz) || i < 0 || k < 0 || i >= n.nw || k >= n.nd) continue;
            const int nc = k * n.nw + i; const std::size_t u = static_cast<std::size_t>(nc);
            for (std::uint32_t q = n.ns[u]; q < n.ns[u + 1]; ++q) {
                if (n.blocked[q] || (n.low[q] && (a.npc || a.vehicle))) continue;      // so quem a pessoa comanda se arrasta por dutos
                const float dy = std::fabs(static_cast<float>(n.ny[q]) - y); bool lad = false;
                if (dy > kStep) { if (a.vehicle || n.ladders.empty() || !n.ladder(i * 2, k * 2, static_cast<int>(y), n.ny[q])) continue; lad = true; }
                float w = (dx && dz ? 1.4142f : 1.f) * (n.low[q] == 2 ? 6.f : n.low[q] ? 3.f : 1.f) + (dy > 0 ? 0.1f : 0) + (lad ? 6.f + dy * 0.5f : 0);
                for (const auto& b : busy) if (std::abs(b.first - i) <= 1 && std::abs(b.second - k) <= 1) { w += 12; break; }
                if (a.vehicle) w += wide(q, i, k);
                const float nq = cost[static_cast<std::size_t>(c.q)] + w;
                if (mark[q] == gen && cost[q] <= nq) continue;
                mark[q] = gen; cost[q] = nq; from[q] = c.q; open.push({nq + h(nc), static_cast<int>(q), nc});
            }
        }
        if (!a.vehicle && !n.links.empty()) if (const auto l = n.links.find(c.q); l != n.links.end()) for (const Nav::Link& e : l->second) { const std::size_t q = static_cast<std::size_t>(e.to); if (n.blocked[q]) continue; const float nq = cost[static_cast<std::size_t>(c.q)] + 6.f + std::fabs(static_cast<float>(n.ny[q]) - y) * 0.5f; if (mark[q] == gen && cost[q] <= nq) continue; mark[q] = gen; cost[q] = nq; from[q] = c.q; const int nc = col(e.to); open.push({nq + h(nc), e.to, nc}); }
    }
    if (a.npc) budget_ -= pops;
    if (best == s && g != s) return false;
    std::vector<V3> r; for (int q = best; q >= 0; q = from[static_cast<std::size_t>(q)]) { const int c = col(q); r.push_back({static_cast<float>(n.x0 + (c % n.nw) * 2) + 0.5f, static_cast<float>(n.ny[static_cast<std::size_t>(q)]), static_cast<float>(n.z0 + (c / n.nw) * 2) + 0.5f}); }
    std::reverse(r.begin(), r.end());
    std::vector<V3> crowd; if (avoid) for (const Actor& o : actors) if (o.id != a.id && !o.dead && !o.off && o.ord != Actor::MOVE && len2(o.p.x - a.p.x, o.p.z - a.p.z) < 90) crowd.push_back(o.p);      // sem cortar caminho por cima de quem esta parado
    // alisa: pula os pontos do meio enquanto a reta for andavel no mesmo andar
    auto clear = [&](V3 p, V3 q) { const float L = len2(q.x - p.x, q.z - p.z); if (std::fabs(p.y - q.y) > 0.1f || L > 60) return false; for (const V3& b : crowd) { const float u = L > 0.01f ? std::clamp(((b.x - p.x) * (q.x - p.x) + (b.z - p.z) * (q.z - p.z)) / (L * L), 0.f, 1.f) : 0.f; if (len2(p.x + (q.x - p.x) * u - b.x, p.z + (q.z - p.z) * u - b.z) < 2.9f) return false; } const int k = static_cast<int>(L) + 1; for (int i = 1; i < k; ++i) { const float t = static_cast<float>(i) / static_cast<float>(k); const float x = p.x + (q.x - p.x) * t, z = p.z + (q.z - p.z) * t; const int w = n.node(x, z, p.y, 0.6f); float vy; if (a.vehicle && !fits_big({x, p.y, z}, 4.5f, vy)) return false; if (w < 0 || n.blocked[static_cast<std::size_t>(w)] || !n.fits(static_cast<int>(std::floor(x)) - n.x0, static_cast<int>(std::floor(z)) - n.z0, static_cast<int>(p.y))) return false; float gy; if (!ground(x, z, p.y, gy) || std::fabs(gy - p.y) > 0.6f) return false; } return true; };
    for (std::size_t i = 0; i < r.size();) { out.push_back(r[i]); std::size_t j = i + 1; while (j + 1 < r.size() && clear(r[i], r[j + 1])) ++j; i = j; if (i >= r.size()) break; }
    if (out.size() > 1) out.erase(out.begin());
    return !out.empty();
}

// ------------------------------------------------------------------------------------------------ animacao
const Seq* World::pick_seq(const Actor& a, const std::vector<std::string>& names) const { for (const std::string& n : names) if (const Seq* s = a.spr->seq(n)) return s; return nullptr; }
void World::anim(Actor& a, const std::string& name, bool loop, bool restart) {
    if (!restart && a.seq_name == name && a.seq) { a.loop = loop; return; }
    const Seq* s = a.spr ? a.spr->seq(name) : nullptr;
    if (!s) return;
    a.seq = s; ++a.seq_n; a.seq_name = name; a.loop = loop; a.fi = -1; a.ft = 1; a.done = false; a.speed = 1;
    tick_anim(a, 0);
}
static std::string cls_of(const Weapon& w) { return w.cls == "Unarmed" ? "" : w.cls; }
// Medido no original: o Mick (base TribalMale) vira LeatherMale com a armadura de couro e volta a TribalMale sem ela. O nome do corpo e
// "Item Type" da armadura + sexo (sprites/characters). Quem ja vem com corpo de armadura (recrutas) fica com o Tribal ao tirar (HIPOTESE).
void World::dress(Actor& a) {
    const std::string base = low(a.sprite_name), dir = "sprites/characters/"; if (base.rfind(dir, 0) != 0) return;
    const std::string sex = has(base, "female") ? "female" : "male", b0 = base.substr(dir.size()); std::string want = base;
    if (b0.rfind("tribal", 0) != 0 && b0.rfind("leather", 0) != 0 && b0.rfind("metal", 0) != 0 && b0.rfind("raider", 0) != 0 && b0.rfind("vault", 0) != 0 && b0.rfind("citizen", 0) != 0 && b0.rfind("reaver", 0) != 0 && b0.rfind("environmental", 0) != 0 && b0.rfind("power", 0) != 0) return;
    const bool worn = a.armour >= 0 && a.armour < static_cast<int>(a.inv.size()) && !a.inv[static_cast<std::size_t>(a.armour)].body.empty();
    if (worn) { const std::string t = a.inv[static_cast<std::size_t>(a.armour)].body; if (files.has(dir + t + sex + ".spr")) want = dir + t + sex + ".spr"; else if (files.has(dir + t + ".spr")) want = dir + t + ".spr"; }
    else if (b0.rfind("leather", 0) == 0 || b0.rfind("metal", 0) == 0 || b0.rfind("environmental", 0) == 0 || b0.rfind("power", 0) == 0) want = dir + "tribal" + sex + ".spr";
    if (want == a.body) return;
    if (Sprite* s = sprite(want)) { a.spr = s; a.body = want; a.seq = nullptr; a.seq_name.clear(); }
}
void World::idle(Actor& a) {
    if (a.player) dress(a);
    const std::string st = stance_name(a.stance), c = cls_of(weapon(a));
    for (const std::string& n : {st + "Breathe" + c, st + "Breathe", st + c, st, std::string("Stand"), std::string("default")}) if (a.spr && a.spr->seq(n)) { anim(a, n, true); break; }
    a.busy = false;
}
void World::tick_anim(Actor& a, float dt) {
    if (!a.seq || a.seq->frames.empty()) return;
    a.ft += dt * kFps * a.speed * (a.crip & 12 && a.ord != Actor::ATTACK ? limb_speed(a) : 1.f);
    const int n = static_cast<int>(a.seq->frames.size()), maxf = a.spr->anims[static_cast<std::size_t>(a.seq->anim)].frames;
    int guard = 0;
    while (a.ft >= 1 && guard++ < 64) {
        a.ft -= 1; ++a.fi;
        bool frame = false;
        while (a.fi < n && !frame) {
            const int f = a.seq->frames[static_cast<std::size_t>(a.fi)];
            if (f >= 0) { if (f < maxf) a.frame = f; frame = true; break; }
            const int p1 = a.fi + 1 < n ? a.seq->frames[static_cast<std::size_t>(a.fi + 1)] : 0;
            switch (f) {
                case -3: if (p1 > 10) a.speed = static_cast<float>(p1) / 100.f; a.fi += 2; break;            // velocidade em %
                case EV_FIRE: a.fire_pending = true; a.fi += 3; break;                                       // + 2 numeros (deslocamento do clarao)
                case EV_RELEASE: a.fire_pending = true; ++a.fi; break;
                case EV_STEP_L: case EV_STEP_R: step_sound(a); ++a.fi; break;
                case EV_LOOP: if (a.loop) a.fi = 0; else ++a.fi; if (guard++ > 60) return; break;
                default: ++a.fi; break;
            }
        }
        if (a.fi >= n) { if (a.loop) { a.fi = -1; a.ft += 1; } else { a.fi = n; a.done = true; a.ft = 0; return; } }
    }
}

void World::face(Actor& a, V3 to) { const float dx = to.x - a.p.x, dz = to.z - a.p.z; if (std::fabs(dx) + std::fabs(dz) > 0.05f) a.dir = dir8(dx, dz); }
std::string World::sound_pick(const std::string& stem) { const auto i = sound_n_.find(low(stem)); if (i == sound_n_.end()) return {}; return i->second > 0 ? i->first + std::to_string(1 + static_cast<int>(rnd(0, static_cast<float>(i->second) - 0.01f))) : i->first; }
void World::sound(const std::string& n, V3 p, float vol) { const std::string s = sound_pick(n); if (!s.empty() && sounds.size() < 64) sounds.push_back({"sound/game/" + s + ".wav", p, vol, false}); }
void World::step_sound(Actor& a) {
    if (time - a.step_t < 0.12f) return;
    a.step_t = time;
    // material do piso debaixo do pe (0 pedra, 1 cascalho, 2 metal, 3 madeira, 4 agua, 5 neve: medido nos nomes dos ladrilhos)
    int mat = 1; float by = -1e9f; const int x = static_cast<int>(std::floor(a.p.x)), z = static_cast<int>(std::floor(a.p.z));
    if (player < 0 || dist(a.p, actors[static_cast<std::size_t>(player)].p) >= 70) return;
    for (const TileInst& t : mis.inst) if (x >= t.x0 && x < t.x1 && z >= t.z0 && z < t.z1 && static_cast<float>(t.y1) <= a.p.y + 0.5f && static_cast<float>(t.y1) > by) { by = static_cast<float>(t.y1); mat = tiles[t.tile].material; }
    static const char* m[] = {"stone", "gravel", "metal", "wood", "water", "snow"};
    const std::string s = low(a.sprite_name); const char* arm = has(s, "power") || has(s, "environ") ? "pow" : has(s, "metal") ? "metal" : has(s, "leather") || has(s, "raider") ? "leath" : "";
    sound(std::string(a.stance == Stance::Prone ? "prone" : "stand") + (has(s, "mutant") || has(s, "huge") ? "heavy" : "normal") + arm + m[mat >= 0 && mat < 6 ? mat : 1], a.p, a.run ? 0.7f : 0.45f);
}
static std::string voice(const Actor& a) {                                     // prefixo do som de voz pelo sprite/raca
    const std::string s = low(a.sprite_name), r = low(a.race);
    struct K { const char* k; const char* v; };
    static const K t[] = {{"mutantdog", "dog"}, {"deathclawbaby", "babdeathclaw"}, {"deathclaw", "deathclaw"}, {"wolf", "wolf"}, {"dog", "dog"}, {"brahmin", "brahmin"}, {"rat", "rat"}, {"radscorp", "scorpion"}, {"wasp", "wasp"}, {"lizard", "lizard"}, {"behemoth", "rbtbeh"}, {"humanoid", "rbthum"}, {"loadlifter", "rbtload"}, {"mtt", "rbtmtt"}, {"pacif", "rbtpac"}, {"scurry", "rbtscur"}, {"security", "rbtsec"}, {"smallhover", "rbthov"}, {"popup", "rbtpopupturret"}, {"turret", "turret"}};
    for (const K& k : t) if (has(s, k.k)) return k.v;
    if (has(s, "mutant")) return "mutantm" + std::to_string(1 + a.id % 2);
    if (has(s, "ghoul")) return "ghoulm" + std::to_string(1 + a.id % 2);
    if (has(s, "female")) return "normalf" + std::to_string(1 + a.id % 3);
    return (has(s, "huge") || has(s, "large") ? "heavym" : "normalm") + std::to_string(2 + a.id % 4);
}

// ------------------------------------------------------------------------------------------------ ordens
bool World::order_move(int i, V3 to, bool run) { if (fwd("move", i, 0, 0, 0, to, run)) return true;
    if (i >= 0 && actors[static_cast<std::size_t>(i)].riding >= 0) i = actors[static_cast<std::size_t>(i)].riding;                // quem esta no carro dirige o carro
    Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || a.off || (a.turret && !a.vehicle) || (a.vehicle && a.vmax <= 0) || (!a.vehicle && !may_act(a))) return false;
    std::vector<V3> p; if (!find_path(a, to, p, true)) return false;
    a.path = std::move(p); a.step = 0; a.run = run; a.ord = Actor::MOVE; a.target = -1; a.obj = -1; a.wait = 0; a.stuck = 0;
    if (a.vehicle) return true;
    if (run && a.stance != Stance::Stand) set_stance(i, Stance::Stand);
    return true;
}
void World::order_attack(int i, int t) { if (fwd("attack", i, t)) return; Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || a.off || t < 0 || t == i || !may_act(a)) return; if (a.ord == Actor::ATTACK && a.target == t) return;
    if (tb.on && a.player) {                                       // turnos: atirar nao manda andar; o alvo fora de alcance ou escondido so avisa
        const Actor& e = actors[static_cast<std::size_t>(t)]; const WMode& m = mode(a);
        if (m.ranged || m.thrown) { if (dist(a.p, e.p) > (m.thrown ? throw_range(a, m) : m.range) * 0.92f) { log.push_back("Out of range."); return; } if (!sees(a, e.p, tall(e))) { log.push_back("No line of fire."); return; } }
        if (a.ap < static_cast<float>(attack_ap(a, m))) { log.push_back("Not enough action points."); return; }
    }
    a.ord = Actor::ATTACK; a.target = t; a.path.clear(); a.repath = 0; a.obj = -1; }
void World::order_attack_point(int i, V3 to) { if (fwd("point", i, 0, 0, 0, to)) return; Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || !may_act(a)) return; a.ord = Actor::ATTACK; a.target = -1; a.aim = to; a.path.clear(); a.obj = -1; }
void World::order_use(int i, int o) { if (fwd("use", i, o)) return; Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || o < 0 || !may_act(a)) return; a.ord = Actor::USE; a.obj = o; a.path.clear(); a.repath = 0; a.target = -1; }
void World::order_stop(int i) { if (fwd("stop", i)) return; Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead) return; a.ord = Actor::IDLE; a.path.clear(); a.target = a.obj = -1; if (!a.busy) idle(a); }
void World::set_stance(int i, Stance s) { if (fwd("stance", i, static_cast<int>(s))) return; Actor& a = actors[static_cast<std::size_t>(i)]; if (!a.dead && a.spr && may_act(a) && (s == Stance::Stand || a.spr->seq(stance_name(s))) && (a.npc || static_cast<int>(s) >= nav_->low_near(a.p))) a.want = s; }

void World::walk_dir(int i, float dx, float dz, bool run, float dt) { if (relay) { Actor& w = actors[static_cast<std::size_t>(i)]; const float n = len2(dx, dz); if (n > 0.01f) { dx /= n; dz /= n; } else if (w.walk_t <= 0) return; w.walk_t -= dt; if (std::fabs(dx - w.walk_x) + std::fabs(dz - w.walk_z) > 0.05f || run != w.walk_run || w.walk_t < 0.2f) { w.walk_x = dx; w.walk_z = dz; w.walk_run = run; w.walk_t = n > 0.01f ? 0.45f : 0; fwd("walk", i, 0, 0, 0, {dx, 0, dz}, run); } return; }
    Actor& a = actors[static_cast<std::size_t>(i)]; const float L = len2(dx, dz);
    if (a.dead || a.busy || a.fallen || tb.on) return;                          // nos turnos so se anda por ordem (custa AP)
    if (L < 0.01f) { if (a.ord == Actor::IDLE && a.path.empty() && has(a.seq_name, "Walk")) idle(a); else if (a.ord == Actor::IDLE && a.seq_name == "StandRun") idle(a); return; }
    a.ord = Actor::IDLE; a.path.clear(); a.target = a.obj = -1; a.run = run && a.stance == Stance::Stand; dx /= L; dz /= L;
    if (a.run) loud(a);
    const std::string c = cls_of(weapon(a)), st = stance_name(a.stance);
    const std::string nm = a.run && a.spr->seq("StandRun") ? "StandRun" : a.spr->seq(st + "Walk" + c) ? st + "Walk" + c : st + "Walk";
    anim(a, nm, true); a.dir = dir8(dx, dz);
    const float v = pace(a.seq) * kU * kFps * dt; float y;
    for (const V3& t : {V3{a.p.x + dx * v, a.p.y, a.p.z + dz * v}, V3{a.p.x + dx * v, a.p.y, a.p.z}, V3{a.p.x, a.p.y, a.p.z + dz * v}}) {   // desliza na parede
        if ((t.x == a.p.x && t.z == a.p.z) || !walkable(t, y, a.stance == Stance::Stand ? 8 : a.stance == Stance::Crouch ? 6 : 3) || std::fabs(y - a.p.y) > kStep) continue;
        bool hit = false; for (const Actor& o : actors) if (o.id != a.id && !o.dead && len2(o.p.x - t.x, o.p.z - t.z) < 2.4f && std::fabs(o.p.y - t.y) < 6 && len2(o.p.x - t.x, o.p.z - t.z) < len2(o.p.x - a.p.x, o.p.z - a.p.z)) hit = true;
        if (hit) continue;
        a.p = {t.x, y, t.z}; break;
    }
}
void load_ammo(Item& w, const Item& q) { w.body = q.ent; w.variant = q.variant; w.akind = q.akind; w.special = q.special; }
bool World::reload(int i) { if (fwd("reload", i)) return true;
    Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || a.busy || a.hand < 0 || !may_act(a)) return false;
    if (tb.on && a.ap < 2) return false;
    Item& h = a.inv[static_cast<std::size_t>(a.hand)]; if (!h.w || h.w->clip <= 0 || h.loaded >= h.w->clip) return false;
    int want = -1; if (!a.npc) { for (std::size_t k = 0; k < a.inv.size(); ++k) if (a.inv[k].kind == Item::AMMO && a.inv[k].ammo_type == h.w->ammo_type && (want < 0 || (!h.sprite.empty() && a.inv[k].ent == h.body))) want = static_cast<int>(k); if (want >= 0 && a.inv[static_cast<std::size_t>(want)].ent != h.body && h.loaded > 0 && !h.body.empty()) want = -2; }      // municao de outro tipo so entra com o pente vazio (ou escolhida na mochila)
    if (a.npc) h.loaded = h.w->clip;                                           // os NPCs tem municao de sobra (como no FT quando a missao nao da)
    else {
        int need = h.w->clip - h.loaded; const std::string at = h.w->ammo_type, ammo_ent = want >= 0 ? a.inv[static_cast<std::size_t>(want)].ent : "";
        for (std::size_t k = 0; k < a.inv.size() && need > 0;) { Item& q = a.inv[k]; if (q.kind == Item::AMMO && q.ammo_type == at && want >= 0 && q.ent == ammo_ent) { load_ammo(a.inv[static_cast<std::size_t>(a.hand)], q); const int n = std::min(need, q.count); q.count -= n; need -= n; a.inv[static_cast<std::size_t>(a.hand)].loaded += n; if (q.count <= 0) { a.inv.erase(a.inv.begin() + static_cast<std::ptrdiff_t>(k)); if (static_cast<int>(k) < a.hand) --a.hand; if (static_cast<int>(k) < a.armour) --a.armour; continue; } } ++k; }
        if (need == a.inv[static_cast<std::size_t>(a.hand)].w->clip - a.inv[static_cast<std::size_t>(a.hand)].loaded && a.inv[static_cast<std::size_t>(a.hand)].loaded == 0) { sound(weapon(a).sound + "outofammo", a.p); if (a.player) log.push_back("Out of ammo: " + at); return false; }
    }
    if (tb.on) a.ap -= 2;                                                      // BOS.exe: reload 2
    sound(weapon(a).sound + "reload", a.p); const std::string s = stance_name(a.stance);
    for (const std::string& n : {std::string("StandMagichigh"), s + "Magic", s + "Pickup"}) if ((a.stance == Stance::Stand || n[0] != 'S') && a.spr->seq(n)) { anim(a, n, false, true); a.busy = true; break; }
    return true;
}
void World::next_mode(int i) { if (fwd("mode", i)) return; Actor& a = actors[static_cast<std::size_t>(i)]; const int n = static_cast<int>(weapon(a).modes.size()); a.mode = (a.mode + 1) % std::max(1, n); if (a.player && !sounds.empty()) {} }
void World::next_weapon(int i, int dn) { if (fwd("weapon", i, dn)) return; Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || a.busy) return; const int n = static_cast<int>(a.inv.size()); int k = a.hand; for (int t = 0; t <= n; ++t) { k += dn; if (k >= n) k = -1; if (k < -1) k = n - 1; if (k == -1 || a.inv[static_cast<std::size_t>(k)].kind == Item::WEAPON) break; } a.hand = k; a.mode = 0; if (a.ord != Actor::MOVE) idle(a); }
bool World::equip(int i, int k) { if (fwd("equip", i, k)) return true;
    Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || k < 0 || k >= static_cast<int>(a.inv.size())) return false;
    Item& it = a.inv[static_cast<std::size_t>(k)];
    if (it.kind == Item::WEAPON) { a.hand = a.hand == k ? -1 : k; a.mode = 0; if (!a.busy) idle(a); return true; }
    if (it.kind == Item::ARMOUR) { a.armour = a.armour == k ? -1 : k; if (!a.busy && a.ord != Actor::MOVE) idle(a); return true; }
    if (it.kind == Item::AMMO) {                                   // v24.3: escolher a municao: tira a que esta no pente e poe esta
        const std::string ent = it.ent; if (a.hand < 0 || !a.inv[static_cast<std::size_t>(a.hand)].w || a.inv[static_cast<std::size_t>(a.hand)].w->ammo_type != it.ammo_type) { log.push_back(lg("wrongAmmo")); return false; }
        Item& h = a.inv[static_cast<std::size_t>(a.hand)]; if (h.body == ent && h.loaded >= h.w->clip) { log.push_back(lg("weaponFull")); return false; }
        if (h.body != ent && h.loaded > 0) { const int n = h.loaded; const std::string old = h.body; h.loaded = 0; bool back = false; for (Item& q : a.inv) if (q.kind == Item::AMMO && !old.empty() && q.ent == old) { q.count += n; back = true; break; } Item o; if (!back && !old.empty() && item_model(old, o)) { o.ent = old; o.count = n; a.inv.push_back(o); } else if (!back) for (Item& q : a.inv) if (q.kind == Item::AMMO && q.ent == ent) { q.count += n; break; } }
        a.inv[static_cast<std::size_t>(a.hand)].body = ent; return reload(i);
    }
    if (it.kind == Item::HEAL || it.kind == Item::CHEM || it.kind == Item::BOOK || it.kind == Item::TRAP || it.kind == Item::TRIGGER || it.kind == Item::GEIGER) return use_item(i, k);
    return false;
}
bool World::drop(int i, int k) { if (fwd("drop", i, k)) return true;
    Actor& a = actors[static_cast<std::size_t>(i)]; if (k < 0 || k >= static_cast<int>(a.inv.size())) return false;
    Object o; o.kind = Object::PICKUP; o.items.push_back(a.inv[static_cast<std::size_t>(k)]); o.key = o.items[0].key; o.title = o.items[0].title; o.sprite_name = o.items[0].sprite; o.spr = sprite(o.sprite_name);
    o.p = {a.p.x + rnd(-1.5f, 1.5f), a.p.y, a.p.z + rnd(-1.5f, 1.5f)}; if (o.spr) { o.seq = o.spr->seq("default"); }
    a.inv.erase(a.inv.begin() + k); for (int* q : {&a.hand, &a.armour}) { if (*q == k) *q = -1; else if (*q > k) --*q; }
    objs.push_back(std::move(o)); if (!a.busy) idle(a); return true;
}
// a tecla de curar: a droga de cura que menos desperdica; sem nenhuma, o kit
bool World::heal(int i) { if (fwd("heal", i)) return true;
    Actor& a = actors[static_cast<std::size_t>(i)]; if (a.dead || a.hp >= a.hp_max) return false; int best = -1, kit = -1; float bs = 1e9f; const float need = static_cast<float>(a.hp_max - a.hp);
    for (std::size_t k = 0; k < a.inv.size(); ++k) if (a.inv[k].kind == Item::HEAL) { if (!a.inv[k].chem) { kit = static_cast<int>(k); continue; } const float m = 0.5f * static_cast<float>(a.inv[k].heal_min + a.inv[k].heal_max), s = std::fabs(m - need) + (m > need ? (m - need) * 2 : 0) + (a.inv[k].chem->st[1].hp < 0 ? 20.f : 0.f); if (s < bs) { bs = s; best = static_cast<int>(k); } }
    if (best >= 0) return use_item(i, best); return kit >= 0 && heal_other(i, i);
}
bool World::take(int i, int oi, int k, int part) { if (fwd("take", i, oi, k, part)) return true;
    if (oi < 0 || oi >= static_cast<int>(objs.size())) return false;
    if (objs[static_cast<std::size_t>(oi)].steal >= 0) {           // v24.3: a janela de roubo: um teste por item
        const int ti = objs[static_cast<std::size_t>(oi)].steal; if (k < 0) k = 0; if (k >= static_cast<int>(objs[static_cast<std::size_t>(oi)].items.size())) return false;
        const Item it = objs[static_cast<std::size_t>(oi)].items[static_cast<std::size_t>(k)]; if (!steal_item(i, ti, it)) { log.push_back("@stealend"); return false; }
        std::vector<Item>& v = objs[static_cast<std::size_t>(oi)].items; v.erase(v.begin() + k); if (v.empty()) log.push_back("@stealend"); return true;
    }
    Actor& a = actors[static_cast<std::size_t>(i)]; Object& o = objs[static_cast<std::size_t>(oi)]; bool any = false;
    for (int j = static_cast<int>(o.items.size()) - 1; j >= 0; --j) { if (k >= 0 && j != k) continue; Item it = o.items[static_cast<std::size_t>(j)]; if (part > 0 && it.count > part) { o.items[static_cast<std::size_t>(j)].count -= part; it.count = part; } else o.items.erase(o.items.begin() + j); stack(a.inv, it); if (a.player) log.push_back("Taken: " + it.title + (it.count > 1 ? " x" + std::to_string(it.count) : "")); any = true; }
    if (o.kind == Object::PICKUP && o.items.empty()) o.gone = true;
    if (any) sound("rustle_leathrustle", a.p, 0.6f);
    return any;
}
void World::stack(std::vector<Item>& v, const Item& it) { if (it.kind != Item::WEAPON && it.kind != Item::ARMOUR) for (Item& q : v) if (q.key == it.key && q.kind == it.kind && q.tag == it.tag) { q.count += it.count; return; } v.push_back(it); }
bool World::put(int i, int oi, int k, int part) { if (fwd("put", i, oi, k, part)) return true;
    Actor& a = actors[static_cast<std::size_t>(i)]; if (oi < 0 || oi >= static_cast<int>(objs.size()) || k < 0 || k >= static_cast<int>(a.inv.size()) || objs[static_cast<std::size_t>(oi)].steal >= 0) return false; Item it = a.inv[static_cast<std::size_t>(k)];
    if (part > 0 && it.count > part) { a.inv[static_cast<std::size_t>(k)].count -= part; it.count = part; stack(objs[static_cast<std::size_t>(oi)].items, it); return true; }
    stack(objs[static_cast<std::size_t>(oi)].items, it); a.inv.erase(a.inv.begin() + k); for (int* q : {&a.hand, &a.armour}) { if (*q == k) *q = -1; else if (*q > k) --*q; } return true;
}

// ------------------------------------------------------------------------------------------------ combate
// Medido no jogo original (o numero ao lado do cursor): pericia da arma - AC do alvo (AC da armadura + agilidade, +2 agachado, +4 deitado), +5 atirando
// agachado, +15 deitado, curva da distancia pelo alcance da arma; no maximo 95%.
int Actor::armour_class() const {
    int ac = (dv.no_natural_ac ? 0 : special[AG_]) + (stance == Stance::Crouch ? 2 : stance == Stance::Prone ? 4 : 0) + dv.ac; const bool worn = armour >= 0 && armour < static_cast<int>(inv.size()); if (worn) ac += inv[static_cast<std::size_t>(armour)].ac;
    if (build.rank(PK_HTHEVADE) && hand < 0) ac += sk.v[SK_UNARMED] / 8;
    return ac;
}
void Actor::refresh() { int b[SK_COUNT]; derive(build, special, dv, b); for (int i = 0; i < SK_COUNT; ++i) sk.bonus[i] = b[i]; sk.compute(special); for (const auto& m : mods) { const int i = m.first, v = m.second; if (i == 19) dv.carry += v; else if (i == 20) dv.ap += v; else if (i == 21) dv.rad += v; else if (i == 22) dv.poison += v; else if (i == 23) dv.ac += v; else if (i == 24) dv.crit += v; else if (i >= 26 && i < 32) dv.dt[i - 26] += v; else if (i >= 32 && i < 38) dv.res[i - 32] += v; else if (i == 39) dv.heal += v; else if (i == 40) dv.melee += v; else if (i == 41) dv.dmg += v; else if (i >= 44 && i < 62) sk.v[i - 44] += v; }
    if (sheet) ap_max = static_cast<float>(std::max(1, base_ap(special) + dv.ap)); }
float World::hit_chance(const Actor& a, const Actor& t) const {
    const WMode& m = mode(a); const float d = dist(a.p, t.p); const bool melee_m = !m.ranged && !m.thrown;
    if (!melee_m && d > (m.thrown ? throw_range(a, m) : m.range)) return 0;
    float c = static_cast<float>(a.sk.v[std::clamp(m.skill, 0, SK_COUNT - 1)]);
    float ac = static_cast<float>(t.armour_class()); if (a.player || t.player) { const Actor& q = a.player ? a : t; bool near_m = false, lead = false; for (int i : squad) { const Actor& s = actors[static_cast<std::size_t>(i)]; if (s.id == q.id || s.dead) continue; const float r = 6.f + 3.f * static_cast<float>(s.special[CH_]); if (dist(s.p, q.p) < r) { near_m = true; lead |= s.build.rank(PK_LEADER) > 0; } } if (a.player && ((near_m && a.build.rank(PK_TEAM)) || (!near_m && a.build.rank(PK_LONER)))) c += 10; if (t.player && lead) ac += 5; }
    if (a.riding >= 0) { const Actor& v = actors[static_cast<std::size_t>(a.riding)]; const bool drv = !v.riders.empty() && v.riders[0] == a.id; if (v.vspeed > 2) c -= a.build.rank(PK_GUNNER) ? 0.f : 10.f; if (drv && v.vspeed > 2 && !a.build.rank(PK_ROADWARRIOR)) c -= 25; }      // de um veiculo em movimento: -10%, que o Gunner recupera; Road Warrior: dirigir nao atrapalha
    if (!melee_m && night && dist(a.p, t.p) > 12) { const float dk = darkness(t.p); if (dk > 0.05f) c -= dk * (a.build.rank(PK_NIGHTVISION) || a.build.rank(PK_DEATHSENSE) || goggles(a) ? 5.f : 20.f); }      // escuro: HIPOTESE, ate -20
    if (!melee_m) c += (a.stance == Stance::Crouch ? 5.f : a.stance == Stance::Prone ? 15.f : 0.f) + range_points(m.rclass, d / std::max(1.f, m.range), a.special[PE_] + 2 * a.build.rank(PK_SHARP));
    if (const int miss = need_strength(a)) c -= 20.f * static_cast<float>(miss);      // -20% por ponto de forca que falta (regra da serie; a forca pedida vem do .ent)
    if (t.fallen || t.sleeping || t.ko > 0) c += 20;                            // "alvo imovel" (manual, sem o numero)
    if (a.aimed && a.aimloc > 0) c -= static_cast<float>(loc_penalty(a.aimloc)); if (a.crip & 3) c -= (a.crip & 3) == 3 ? 40.f : 20.f; if (a.crip & 16) c -= 40;
    if (t.bx >= 6) c += 10;                                         // "alvo grande" (idem)
    if (a.npc) c = std::max(c, 25.f);                               // HIPOTESE: o nivel dos NPCs sobe a pericia; sem isso alguns bichos nunca acertam
    return std::clamp((c - ac) * 0.01f, 0.f, 0.95f);
}
void World::fire(Actor& a) {
    const WMode m = mode(a); const Weapon w = weapon(a); const V3 mz{a.p.x, a.p.y + eye(a), a.p.z};
    if (!m.ranged && !m.thrown) { melee(a); return; }
    Item* h = a.hand >= 0 && a.hand < static_cast<int>(a.inv.size()) ? &a.inv[static_cast<std::size_t>(a.hand)] : nullptr;
    if (m.thrown) {
        Shot s; s.p = mz; s.owner = a.id; s.dmg_min = w.dmin; s.dmg_max = w.dmax; if (w.blast <= 0) { s.dmg_min += melee_damage(a.special, a.dv) / 2; s.dmg_max += melee_damage(a.special, a.dv) / 2; } s.kind = w.kind; s.explode = w.kind == DmgKind::Explode || w.kind == DmgKind::Fire || w.kind == DmgKind::Plasma || w.kind == DmgKind::Electric; s.sprite = w.bolt.empty() ? w.sprite : w.bolt; s.impact = m.impact; s.boom = m.fx; s.special = w.special; s.blast = w.blast > 0 ? w.blast : 18; variant_mult(w.variant, s.dmul, s.amul); if (w.blast > 0) s.explode = true; else if (w.kind == DmgKind::Normal) s.explode = false;
        V3 to = a.aim; const float err = 1.2f + dist(a.p, to) * 0.05f; to.x += rnd(-err, err); to.z += rnd(-err, err); const float L = std::max(1.f, dist(mz, to)); s.speed = 60; s.left = L; s.d = {(to.x - mz.x) / L, (to.y - mz.y) / L, (to.z - mz.z) / L}; shots.push_back(s); sound("throw", a.p);
        if (h && !a.npc && --h->count <= 0) { a.inv.erase(a.inv.begin() + a.hand); if (a.armour > a.hand) --a.armour; a.hand = -1; }
        return;
    }
    int n = std::max(1, m.ammo); if (h && w.clip > 0) { n = std::min(n, h->loaded); h->loaded -= n; }
    if (n <= 0) return;
    if (!w.sound.empty()) { std::string s = w.sound + (n > 1 && m.burst ? "burst" : "single"); if (!sound_n_.count(low(s))) s = w.sound + "single"; if (!sound_n_.count(low(s))) s = w.sound + "burst"; sound(s, a.p); }
    else { const std::string v = voice(a) + "attack"; sound(sound_n_.count(v) ? v : "smglightsingle", a.p); }
    noise(a.p, 110, a.id);
    const int rays = m.cone && !m.projectile && w.kind == DmgKind::Normal ? 6 : m.burst ? std::min(n, 12) : 1;    // leque da espingarda / rajada
    for (int i = 0; i < rays; ++i) bullet(a, m, a.aim);
}
void World::bullet(Actor& a, const WMode& m, V3 to) {
    const Weapon& w = weapon(a); const V3 mz{a.p.x, a.p.y + eye(a), a.p.z}; Actor* T = a.target >= 0 ? &actors[static_cast<std::size_t>(a.target)] : nullptr;
    if (T && !T->dead && !T->off) to = aim_point(a, *T);          // o alvo andou enquanto a arma subia
    const float c = T ? hit_chance(a, *T) : 0.6f; const bool on = rnd(0, 1) < c;
    V3 d{to.x - mz.x, to.y - mz.y, to.z - mz.z}; float L = std::max(0.1f, std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z)); d = {d.x / L, d.y / L, d.z / L};
    float sp = on ? 0.f : rnd(0.035f, 0.11f) * (rnd(0, 1) < 0.5f ? -1.f : 1.f); if (m.cone) sp += rnd(-0.06f, 0.06f); else if (m.burst) sp += rnd(-0.015f, 0.015f);
    d = {d.x * std::cos(sp) - d.z * std::sin(sp), d.y + (on ? 0 : rnd(-0.03f, 0.04f)), d.x * std::sin(sp) + d.z * std::cos(sp)};
    if (m.projectile || !w.bolt.empty() || w.kind == DmgKind::Plasma || w.kind == DmgKind::Fire || w.kind == DmgKind::Energy) {                       // projetil visivel (sprites/impactfx/projectile *.spr)
        Shot s; s.p = mz; s.d = d; s.speed = w.kind == DmgKind::Fire ? 70.f : w.kind == DmgKind::Energy ? 400.f : 170.f; s.left = m.range; s.owner = a.id; s.dmg_min = w.dmin; s.dmg_max = w.dmax; s.kind = hit_kind(a); s.explode = w.blast > 0; s.blast = w.blast; s.impact = m.impact; s.boom = m.fx; s.special = hit_special(a); s.dmul = ammo_dmg(a) * m.mult; s.amul = ammo_arm(a); s.sure = on ? a.target : -1; if (has(w.bolt, "guass")) s.speed = 400;
        s.sprite = !w.bolt.empty() ? w.bolt : w.kind == DmgKind::Fire ? "sprites/impactfx/projectile flame.spr" : w.kind == DmgKind::Plasma ? "sprites/impactfx/projectile plasma.spr" : w.kind == DmgKind::Energy ? "sprites/impactfx/projectile laser.spr" : w.kind == DmgKind::Electric ? "sprites/impactfx/projectile electric.spr" : "sprites/impactfx/projectile rocket.spr";
        shots.push_back(s); return;
    }
    V3 e{mz.x + d.x * m.range, mz.y + d.y * m.range, mz.z + d.z * m.range}, h; bool wall = ray(mz, e, h); if (wall) e = h; const float R = dist(mz, e);
    Actor* v = nullptr; float vt = R; 
    for (Actor& o : actors) {
        if (o.id == a.id || o.dead || o.off || o.riding >= 0 || o.id == a.riding || (o.id != a.target && !enemies(a, o) && (a.npc || rnd(0, 1) > 0.25f))) continue;      // fogo amigo: 25%, o padrao do original
        const float t = (o.p.x - mz.x) * d.x + (o.p.z - mz.z) * d.z, hl = d.x * d.x + d.z * d.z; const float u = hl > 1e-4f ? t / hl : -1; if (u < 0.5f || u > vt) continue;
        const float px = mz.x + d.x * u - o.p.x, pz = mz.z + d.z * u - o.p.z, py = mz.y + d.y * u; if (len2(px, pz) < o.bx * 0.5f + 0.35f && py >= o.p.y - 0.5f && py <= o.p.y + tall(o) + 0.8f) { v = &o; vt = u; }
    }
    Object* ob = nullptr; for (Object& o : objs) if (o.kind == Object::BREAKABLE && !o.broken) { const float u = (o.p.x - mz.x) * d.x + (o.p.z - mz.z) * d.z; if (u > 0.5f && u < vt && len2(mz.x + d.x * u - o.p.x, mz.z + d.z * u - o.p.z) < o.bx * 0.6f && mz.y + d.y * u < o.p.y + o.by + 1) { ob = &o; vt = u; v = nullptr; } }
    const V3 hp{mz.x + d.x * vt, mz.y + d.y * vt, mz.z + d.z * vt};
    Shot tr; tr.p = mz; tr.d = {hp.x - mz.x, hp.y - mz.y, hp.z - mz.z}; tr.life = 0.07f; tr.speed = 0; shots.push_back(tr);          // risco do tiro (so visual)
    const int dmg = static_cast<int>(rnd(static_cast<float>(w.dmin), static_cast<float>(w.dmax) + 0.99f) * m.mult * ammo_dmg(a)); const DmgKind hk = hit_kind(a);
    if (v) {
        const bool crit = rnd(0, 100) < crit_chance(a) || (a.build.rank(PK_SNIPER) && rnd(0, 10) < static_cast<float>(a.special[LK_]));      // chance de critico = sorte (ficha do original); o dobro do dano e HIPOTESE
        hit_crit_ = crit; hit_loc_ = a.aimed ? a.aimloc : 0;
        if (crit || (a.aimed && a.aimloc > 1)) { const int lc = hit_place(a); if (crit || rnd(0, 1) < 0.35f) wound(*v, lc, a.id); if (lc == 3 || lc == 2) taunt_t_ = std::max(taunt_t_, time); }
        const int k100 = crit ? crit_effect(a, *v) : 100; hit_arm_ = ammo_arm(a); hit_sp_ = hit_special(a); const int vid = v->id, base = m.cone ? dmg / 3 : dmg; if (base <= 0 && !hit_sp_) { hit_crit_ = false; } hurt(vid, a.id, base * k100 / 100, hk, a.p, m.burst || m.cone);
    }
    else if (ob) { ob->hp -= dmg; if (ob->hp <= 0) break_object(*ob, a.id); sound("metal_bullet", hp, 0.6f); }
    else if (T && !T->dead && !on) { fumble(a); if (T->player != a.player) taunt(*T, "missed", 0.05f); } if (wall && !v && !ob && rnd(0, 1) < 0.6f) sound("ricochet", hp, 0.4f), sound("rico_", hp, 0.4f);
}
void World::melee(Actor& a) {
    const Weapon& w = weapon(a); const WMode& m = mode(a); Actor* t = a.target >= 0 ? &actors[static_cast<std::size_t>(a.target)] : nullptr;
    const std::string v = voice(a) + "attack"; sound(sound_n_.count(v) ? v : w.cls == "Knife" ? "knifestab" : w.cls == "Club" ? "club" : w.cls == "Spear" ? "spearstab" : "punchlight", a.p, 0.8f);
    if (!t) { for (Object& o : objs) if (o.kind == Object::BREAKABLE && !o.broken && dist(o.p, a.aim) < 5 && dist(o.p, a.p) < 9) { o.hp -= w.dmax; if (o.hp <= 0) break_object(o, a.id); break; } return; }
    if (t->dead || dist(a.p, t->p) > m.range + 3) return;
    if (rnd(0, 1) < std::max(0.05f, hit_chance(a, *t))) {
        const bool back = a.build.rank(PK_SILENTDEATH) && t->foe != a.id && t->alert <= 0, crit = a.build.rank(PK_SLAYER) || rnd(0, 100) < crit_chance(a); hit_crit_ = crit; hit_loc_ = a.aimed ? a.aimloc : 0;
        if (crit || (a.aimed && a.aimloc > 1)) wound(*t, hit_place(a), a.id);
        const int k100 = crit ? crit_effect(a, *t) : 100; hit_arm_ = ammo_arm(a); hit_sp_ = hit_special(a); hurt(t->id, a.id, (static_cast<int>(rnd(static_cast<float>(w.dmin), static_cast<float>(w.dmax) + 0.99f) * m.mult) + melee_damage(a.special, a.dv) + (a.build.rank(PK_ADRENALINE) && a.hp * 2 < a.hp_max ? 1 : 0)) * k100 / 100 * (back ? 2 : 1), hit_kind(a), a.p, false);
    }
    else { fumble(a); if (a.player || t->player) log.push_back("\x01" + fill("combatmisstarget", a, t, 0, 0)); if (!t->busy && !t->fallen) { taunt(*t, "missed", 0.12f); const std::string s = std::string(stance_name(t->stance)) + (rnd(0, 1) < 0.5f ? "DodgeOne" : "DodgeTwo"); if (t->spr->seq(s)) { anim(*t, s, false, true); t->busy = true; } } }
}
void World::hurt(int ti, int owner, int dmg, DmgKind k, V3 from, bool burst) {
    Actor& t = actors[static_cast<std::size_t>(ti)]; if (t.dead || t.off || (god && t.player)) { hit_arm_ = 1; hit_sp_ = 0; hit_pass_ = false; return; }
    const float arm = hit_arm_; const int hsp = hit_sp_, raw = dmg; const bool pass = hit_pass_; hit_arm_ = 1; hit_sp_ = 0; hit_pass_ = false;
    t.sleeping = false; if (t.vehicle) { char hn[40]; std::snprintf(hn, sizeof hn, "sound/game/vehhitmetal%d.wav", 1 + static_cast<int>(rnd(0, 3.99f))); sounds.push_back({hn, t.p, 0.8f, false}); if (!t.riders.empty() && t.rig != "tank" && t.rig != "apc" && k == DmgKind::Normal && owner >= 0 && rnd(0, 1) < 0.12f) { hurt(t.riders[static_cast<std::size_t>(rnd(0, static_cast<float>(t.riders.size()) - 0.01f))], owner, dmg / 2, k, from, false); if (actors[static_cast<std::size_t>(ti)].dead) return; } }      // carro aberto: 12% de pegar em quem vai nele (HIPOTESE)
    if (owner >= 0 && owner < static_cast<int>(actors.size())) {     // v24.2: tracos e habilidades de quem bate
        const Actor& o = actors[static_cast<std::size_t>(owner)]; const WMode& om = mode(o); const bool far_m = om.ranged || om.thrown; int pc = o.dv.dmg + (far_m ? o.dv.ranged_dmg : o.dv.melee_dmg);
        if (o.build.rank(PK_PYRO) && k == DmgKind::Fire) pc += 25; if (o.build.rank(PK_DEMOLITION) && k == DmgKind::Explode) pc += 25; dmg = dmg * std::max(10, 100 + pc) / 100; if (o.build.rank(PK_LIVINGANATOMY) && !has(low(t.sprite_name), "robot") && !t.vehicle) dmg += 5;
    }
    if (k == DmgKind::Explode && t.build.rank(PK_HITDECK)) dmg /= 2;
    if (k == DmgKind::Explode && t.build.rank(PK_STUNTMAN)) dmg = dmg * 3 / 4;
    { int dr = t.dv.dr; if (t.build.rank(PK_DIEHARD) && t.hp * 5 < t.hp_max) dr += 10; dmg = dmg * (100 - std::min(dr, 80)) / 100; }
    if (t.armour >= 0 && t.armour < static_cast<int>(t.inv.size())) { const Item& r = t.inv[static_cast<std::size_t>(t.armour)]; const int i = static_cast<int>(k), T0 = k == DmgKind::Gas ? r.gas_dt : r.dt[i], R0 = k == DmgKind::Gas ? r.gas_dr : r.dr[i]; if (!pass) { dmg = std::max(dmg / 5, dmg - static_cast<int>(static_cast<float>(T0) * arm)); dmg = dmg * (100 - std::clamp(static_cast<int>(static_cast<float>(R0) * arm), 0, 90)) / 100; } }
    { static const int col[7] = {0, 1, 2, 2, 5, 4, 3}; const int c = col[static_cast<int>(k)]; if (!pass) dmg -= t.dv.dt[c]; dmg = dmg * (100 - std::clamp(t.dv.res[c] + t.dv.res_all - (c == 2 ? t.dv.fire_less : 0), -100, 80)) / 100; }      // drogas e habilidades
    if (k == DmgKind::Electric && t.sheet) dmg = dmg * 9 / 10;      // medido: todo personagem tem 10% de resistencia eletrica
    { static const float in[4] = {0.75f, 1.f, 1.25f, 1.5f}, out[4] = {1.25f, 1.f, 0.9f, 0.8f}; const int d = std::clamp(rules.difficulty, 0, 3); if (d != 1) dmg = static_cast<int>(static_cast<float>(dmg) * (t.player ? in[d] : owner >= 0 && actors[static_cast<std::size_t>(owner)].player ? out[d] : 1.f)); }      // HIPOTESE: quanto cada dificuldade muda
    dmg = raw > 0 ? std::max(1, dmg) : 0; t.hp -= dmg; t.hurt_t = time; { const bool cr = hit_crit_; const int lc = hit_loc_; hit_crit_ = false; hit_loc_ = 0; if (owner >= 0 && (t.player || actors[static_cast<std::size_t>(owner)].player)) hit_log(actors[static_cast<std::size_t>(owner)], t, dmg, cr, lc); if (owner >= 0 && t.side >= 0 && t.side != me && !t.player) { const std::size_t n = log.size(); hit_log(actors[static_cast<std::size_t>(owner)], t, dmg, cr, lc); for (std::size_t k = n; k < log.size(); ++k) mail[t.side].push_back(log[k]); log.resize(n); } }
    texts.push_back({{t.p.x + rnd(-1, 1), t.p.y + tall(t), t.p.z}, std::to_string(dmg), t.player ? 0xFF5040u : 0xFFE060u, 0}); if (texts.size() > 64) texts.erase(texts.begin());
    const std::string s = low(t.sprite_name); const char* mat = has(s, "robot") || has(s, "metal") ? "metal" : has(s, "power") ? "pow" : has(s, "leather") || has(s, "raider") ? "leath" : "flesh";
    sound(std::string(mat) + (k == DmgKind::Energy ? "_laser" : k == DmgKind::Plasma ? "_plasma" : "_bullet"), t.p, 0.7f);
    blood(t, from, k, dmg, burst); if (hsp && t.hp > 0) special_hit(t, hsp, dmg, owner);
    if (match && !match->rules.friendly_fire && owner >= 0 && owner != ti && t.side >= 0 && actors[static_cast<std::size_t>(owner)].side >= 0 && !enemies(actors[static_cast<std::size_t>(owner)], t)) t.hp = std::min(t.hp_max, t.hp + dmg);      // sem fogo amigo
    if (owner >= 0 && owner != ti) {                                          // quem apanha reage; o grupo dele tambem
        Actor& o = actors[static_cast<std::size_t>(owner)];
        if (t.npc && !enemies(t, o)) {                             // bateu em quem era amigo ou neutro: o grupo dele vira inimigo
            if (o.player && !t.always_friend) { bool said = false; for (Actor& f : actors) if (f.npc && !f.always_friend && f.group == t.group) { if (!f.angry && !said) { said = true; log.push_back(t.title + " is now hostile!"); } f.angry = true; } refresh_sides(); }
        }
        if (t.npc && (enemies(t, o) || t.coward || t.neutral)) { t.foe = owner; t.alert = 12; t.last_seen = o.p; t.think = std::min(t.think, 0.1f); }
        if (t.npc) { const Group* G = t.group >= 0 && t.group < static_cast<int>(groups_.size()) ? &groups_[static_cast<std::size_t>(t.group)] : nullptr; const float r = 30.f + 30.f * static_cast<float>(G ? G->communicate : 3); for (Actor& f : actors) if (f.npc && !f.dead && !f.off && f.id != t.id && f.group == t.group && f.foe < 0 && enemies(f, o) && dist(f.p, t.p) < r) { f.sleeping = false; f.foe = owner; f.alert = 10; f.last_seen = o.p; } }
        if (human(t) && t.sentry >= 1 && t.ord == Actor::IDLE && !tb.on && enemies(t, o)) order_attack(ti, owner);
        if (tb.mode && !tb.on) start_combat();
    }
    if (t.hp <= 0) { t.killer = owner; if (owner >= 0) ++actors[static_cast<std::size_t>(owner)].kills; die(t, dmg, k, burst); if (t.dead && match) { tell_all(death_line(actors[static_cast<std::size_t>(ti)], death_kind_)); if (owner >= 0) { Actor& o = actors[static_cast<std::size_t>(owner)]; if (o.target == ti) { o.target = -1; if (o.ord == Actor::ATTACK && !o.busy) order_stop(owner); } } return; } if (!t.dead) { --actors[static_cast<std::size_t>(std::max(0, owner))].kills; return; } if (owner >= 0 && owner != ti) { Actor& o = actors[static_cast<std::size_t>(owner)]; if (o.player) { ++kills; log.push_back(death_line(t, death_kind_)); if (t.xp > 0) give_xp(t.xp); } else if (t.player) log.push_back(t.title + " was killed by " + o.title + "."); if (o.target == ti) { o.target = -1; if (o.ord == Actor::ATTACK && !o.busy) order_stop(owner); } } return; }
    taunt(t, "damage", t.player ? 0.1f : 0.18f);
    if (rnd(0, 1) < 0.5f) sound(voice(t) + "hit", t.p, 0.8f);
    if (t.fallen || t.turret || t.ko > 0) return;
    const std::string st = stance_name(t.stance); face(t, from);
    if (dmg * 3 > t.hp_max && t.spr->seq(st + "Fallback") && t.spr->seq(st + "Getupback")) { anim(t, st + "Fallback", false, true); t.busy = true; t.fallen = true; t.fire_pending = false; }
    else if (!t.busy && t.spr->seq(st + "Recoil") && rnd(0, 1) < 0.45f) { anim(t, st + "Recoil", false, true); t.busy = true; }
}
void World::die(Actor& t, int dmg, DmgKind k, bool burst) {
    const int vid = t.id; if (!t.vehicle && t.build.rank(PK_DIVINE) && rnd(0, 100) < 25 && t.killer >= 0) { t.hp = 1; texts.push_back({{t.p.x, t.p.y + tall(t) + 1, t.p.z}, title_of("divineFavour"), 0xFFE890, 0}); t.think = 0; return; }      // Divine Favor. HIPOTESE: o texto do jogo so diz que "um poder maior gosta de voce"
    t.hp = 0; t.dead = true; t.ko = t.stun = 0; t.poison = 0; t.busy = true; t.path.clear(); t.ord = Actor::IDLE; t.fire_pending = false;
    const char* kind = k == DmgKind::Explode ? "Explode" : k == DmgKind::Fire ? "Fire" : k == DmgKind::Plasma || k == DmgKind::Gas ? "Melt" : k == DmgKind::Electric ? "Electrify" : k == DmgKind::Energy ? "CutInHalf" : burst && dmg * 4 > t.hp_max ? "Riddled" : dmg * 2 > t.hp_max ? "BigHole" : "";
    if (rules.violence < 2) kind = "";      // v24.2: opcao VIOLENCE LEVEL (HIPOTESE: abaixo de Normal ninguem morre em pedacos; em Maximum Blood e com Bloody Mess, quase sempre)
    else if (k == DmgKind::Normal && (rules.violence == 3 || (t.hp <= 0 && [&] { for (int s : squad) if (actors[static_cast<std::size_t>(s)].build.has(TR_BLOODY)) return true; return false; }())) && rnd(0, 1) < 0.7f) kind = burst ? "Riddled" : "BigHole";
    if (!t.spr->seq(std::string("Death") + kind)) kind = "";
    death_kind_ = kind; if (!*kind && !t.spr->seq("Death")) { const Seq* q = pick_seq(t, {"StandFallback", "StandFallforward"}); if (q) anim(t, q->name, false, true); } else anim(t, std::string("Death") + kind, false, true);
    const std::string v = voice(t); sound(*kind && sound_n_.count(low(v + kind)) ? v + kind : v + "death", t.p);
    if (*kind) if (const Seq* q = t.spr->seq(std::string("Death") + kind + "Overlay")) { fx.push_back({t.p, t.spr, q, -1, 0, t.dir, 1.f, false, false, 0}); }
    if (!has(low(t.sprite_name), "robot") && k == DmgKind::Normal && rules.violence > 0) if (Sprite* b = sprite("sprites/impactfx/bloodpools.spr")) if (!b->seqs.empty()) fx.push_back({t.p, b, &b->seqs[static_cast<std::size_t>(rnd(0, static_cast<float>(b->seqs.size()) - 0.01f))], -1, 0, 0, 1.f, true, true, 0});
    Object c; c.kind = Object::CORPSE; c.tag = t.tag; c.key = t.key; c.title = t.title; c.p = t.p; c.slot = t.id; c.bx = 5; c.by = 2; c.bz = 5; c.items = t.inv; for (Item& i : c.items) if (i.w && i.w->clip > 0) i.loaded = static_cast<int>(rnd(0, static_cast<float>(i.w->clip))); 
    { t.inv.clear(); t.hand = t.armour = -1; objs.push_back(std::move(c)); }
    if (match) match->killed(vid, actors[static_cast<std::size_t>(vid)].killer);
    if (t.vehicle) wreck(actors[static_cast<std::size_t>(vid)]); { Actor& t = actors[static_cast<std::size_t>(vid)]; if (t.player && t.id == player && !t.vehicle) for (int i : squad) if (!actors[static_cast<std::size_t>(i)].dead) { player = i; break; } }   // o comando passa para outro do esquadrao
}
void World::explode(V3 p, float r, int dmin, int dmax, int owner, DmgKind kind, int sp, float dm, float am) {
    // v24.3: cada explosao com o sprite e o som dela (o arquivo da arma diz qual)
    std::string pic = boom_; boom_.clear(); if (pic.empty() || !files.has(pic)) pic = kind == DmgKind::Fire ? "sprites/impactfx/explosion flame.spr" : kind == DmgKind::Plasma ? "sprites/impactfx/explosion plasma.spr" : kind == DmgKind::Electric || kind == DmgKind::Energy ? "sprites/impactfx/explosion electric.spr" : r > 24 ? "sprites/impactfx/explosion big.spr" : r >= 19 ? "sprites/impactfx/explosion flak.spr" : "sprites/impactfx/explosion.spr";
    if (Sprite* s = sprite(pic)) if (!s->seqs.empty()) fx.push_back({p, s, &s->seqs[static_cast<std::size_t>(rnd(0, static_cast<float>(s->seqs.size()) - 0.01f))], -1, 0, 0, 1.f, false, false, 0});
    const char* sn = has(pic, "flame") ? "molotovexplode" : has(pic, "plasma") ? "plasmaexplode" : has(pic, "electric") ? "empexplode" : kind == DmgKind::Gas ? "chemicalexplode" : r > 24 || has(pic, "big") ? "bigexplode" : "grenadeexplode"; sound(sound_n_.count(sn) ? sn : "grenadeexplode", p, 1); noise(p, 160, owner);
    for (std::size_t i = 0; i < actors.size(); ++i) { if (actors[i].dead || actors[i].off || actors[i].riding >= 0 || (actors[i].vehicle && static_cast<int>(i) == owner)) continue; const float d = dist(actors[i].p, p); if (d > r) continue;      // quem esta dentro do veiculo: o veiculo e que apanha
        V3 h; if (d > 4 && ray({p.x, p.y + 3, p.z}, {actors[i].p.x, actors[i].p.y + 4, actors[i].p.z}, h)) continue; hit_arm_ = am; hit_sp_ = sp; hurt(static_cast<int>(i), owner, static_cast<int>(rnd(static_cast<float>(dmin), static_cast<float>(dmax)) * dm * (1.f - 0.6f * d / r)), kind, p, false); push_away(static_cast<int>(i), p, r, kind); }
    for (std::size_t i = 0; i < objs.size(); ++i) if (objs[i].kind == Object::TRAP && !objs[i].gone && objs[i].on && kind == DmgKind::Explode && dist(objs[i].p, p) < r * 0.5f && dist(objs[i].p, p) > 0.2f && objs[i].blast_max > 0 && !objs[i].alarm) blow(i);      // uma mina acende a outra
    if (kind != DmgKind::Gas) for (std::size_t i = 0; i < objs.size(); ++i) if (objs[i].kind == Object::BREAKABLE && !objs[i].broken && dist(objs[i].p, p) < r) { objs[i].hp -= dmax; if (objs[i].hp <= 0) break_object(objs[i], owner); }
}
void World::break_object(Object& o, int owner) {
    if (o.broken) return;
    o.broken = true; o.solid = false; block(o, false);
    const Seq* s = nullptr; for (const char* n : {"Broken", "Destroyed", "Break", "Death", "Breaking"}) if (o.spr && (s = o.spr->seq(n))) break;
    if (s) { o.seq = s; o.fi = -1; o.ft = 1; o.anim = true; } else o.gone = true;
    const V3 p = o.p; const float r = o.blast_r; const int a = o.blast_min, b = o.blast_max;
    if (r > 0 && b > 0) explode(p, std::max(r, 10.f), a, b, owner); else sound("metalexplosion", p, 0.7f);
}
void World::noise(V3 p, float r, int owner) { for (Actor& a : actors) if (a.npc && a.hostile && !a.dead && !a.off && a.foe < 0 && !a.sleeping && a.id != owner && owner >= 0 && !actors[static_cast<std::size_t>(owner)].hostile && dist(a.p, p) < r) { a.alert = std::max(a.alert, 6.f); a.last_seen = p; if (a.ord == Actor::IDLE && a.mobility > 1 && !a.turret && dist(a.p, p) < r * 0.7f) order_move(a.id, p, false); else face(a, p); } }

void World::tick_shots(float dt) {
    for (std::size_t i = 0; i < shots.size();) {
        Shot& s = shots[i]; bool end = false;
        if (s.speed <= 0) { s.life -= dt; end = s.life <= 0; }
        else {
            const float st = std::min(s.left, s.speed * dt); V3 q{s.p.x + s.d.x * st, s.p.y + s.d.y * st, s.p.z + s.d.z * st}, h; int hit = -1;
            const bool wall = ray(s.p, q, h); if (wall) q = h;
            for (Actor& a : actors) { if (a.id == s.owner || a.dead || a.off || a.riding >= 0 || (s.owner >= 0 && actors[static_cast<std::size_t>(s.owner)].riding == a.id) || s.sprite.find("grenade") != std::string::npos) continue; if (s.owner >= 0 && actors[static_cast<std::size_t>(s.owner)].npc && a.team == actors[static_cast<std::size_t>(s.owner)].team) continue; const float L2 = std::max(1e-4f, (q.x - s.p.x) * (q.x - s.p.x) + (q.z - s.p.z) * (q.z - s.p.z)); const float t = std::clamp(((a.p.x - s.p.x) * (q.x - s.p.x) + (a.p.z - s.p.z) * (q.z - s.p.z)) / L2, 0.f, 1.f); const float y = s.p.y + (q.y - s.p.y) * t; if (len2(s.p.x + (q.x - s.p.x) * t - a.p.x, s.p.z + (q.z - s.p.z) * t - a.p.z) < a.bx * 0.5f + 0.6f && y > a.p.y - 1 && y < a.p.y + tall(a) + 1) { hit = a.id; q = {s.p.x + (q.x - s.p.x) * t, y, s.p.z + (q.z - s.p.z) * t}; break; } }
            s.p = q; s.left -= st; s.life += dt;
            if (hit >= 0 || wall || s.left <= 0.01f) {
                end = true; const Shot c = s;                                 // copia: explode/hurt podem criar outros
                if (c.explode) { V3 p = c.p; float y; if (ground(p.x, p.z, p.y, y)) p.y = std::min(p.y, y + 2); boom_ = c.boom; explode(p, std::max(4.f, c.blast), c.dmg_min, c.dmg_max, c.owner, c.kind == DmgKind::Normal ? DmgKind::Explode : c.kind, c.special, c.dmul, c.amul); }
                else {
                    if (hit >= 0) { int k100 = 100; if (c.owner >= 0) { Actor& o = actors[static_cast<std::size_t>(c.owner)]; if (rnd(0, 100) < crit_chance(o)) { hit_crit_ = true; hit_loc_ = o.aimed ? o.aimloc : 0; wound(actors[static_cast<std::size_t>(hit)], hit_place(o), o.id); k100 = crit_effect(o, actors[static_cast<std::size_t>(hit)]); } } hit_arm_ = c.amul; hit_sp_ = c.special; hurt(hit, c.owner, static_cast<int>(rnd(static_cast<float>(c.dmg_min), static_cast<float>(c.dmg_max) + 0.99f) * c.dmul) * k100 / 100, c.kind, {c.p.x - c.d.x * 4, c.p.y, c.p.z - c.d.z * 4}, false); }
                    const char* n = !c.boom.empty() && files.has(c.boom) ? c.boom.c_str() : c.kind == DmgKind::Plasma ? "sprites/impactfx/impact plasma.spr" : c.kind == DmgKind::Energy ? "sprites/impactfx/impact laser.spr" : c.kind == DmgKind::Electric ? "sprites/impactfx/impact electric.spr" : c.kind == DmgKind::Fire ? "sprites/impactfx/explosion flame.spr" : nullptr;
                    if (n) if (Sprite* f = sprite(n)) if (!f->seqs.empty()) fx.push_back({c.p, f, hit < 0 && !wall && f->seq("floor") ? f->seq("floor") : f->seq("default") ? f->seq("default") : &f->seqs[0], -1, 0, hit < 0 && !wall ? 0 : dir8(-c.d.x, -c.d.z), 1.f, false, false, 0});
                }
            }
        }
        if (end) shots.erase(shots.begin() + static_cast<std::ptrdiff_t>(i)); else ++i;
    }
}

// ------------------------------------------------------------------------------------------------ cada quadro
void World::tick_order(Actor& a, float dt) {
    if (a.stance != a.want && !a.busy && !a.fallen && a.ap < static_cast<float>(stance_ap(a)) && !a.npc) { if (tb.on) a.want = a.stance; else return; }
    if (a.stance != a.want && !a.busy && !a.fallen) {
        a.ap = std::max(0.f, a.ap - static_cast<float>(stance_ap(a)));            // medido: 2 AP por passo                          // levantar/agachar/deitar com a animacao do jogo
        const Stance to = static_cast<int>(a.want) > static_cast<int>(a.stance) ? static_cast<Stance>(static_cast<int>(a.stance) + 1) : static_cast<Stance>(static_cast<int>(a.stance) - 1);
        const std::string n = std::string(stance_name(a.stance)) + stance_name(to); a.stance = to;
        if (a.spr->seq(n)) { anim(a, n, false, true); a.busy = true; } else idle(a);
        return;
    }
    if (a.busy) return;
    auto follow = [&]() -> bool {                                              // anda pelo caminho; true = chegou
        if (a.step >= a.path.size()) return true;
        const std::string c = cls_of(weapon(a)), st = stance_name(a.stance);
        anim(a, a.run && a.stance == Stance::Stand && a.spr->seq("StandRun") ? "StandRun" : a.spr->seq(st + "Walk" + c) ? st + "Walk" + c : a.spr->seq(st + "Walk") ? st + "Walk" : "StandWalk", true);
        if (a.sneak && a.run && a.stance == Stance::Stand) loud(a);
        float v = pace(a.seq) * kU * kFps * dt; if (a.stance == Stance::Prone && a.build.rank(PK_TUNNELRAT)) v *= 2.f;
        if (tb.on) { const float kApStep = 5.f * (1.f + 0.2f * static_cast<float>(a.build.rank(PK_MOVE))); const float can = a.ap * kApStep; if (can <= 0.05f) { a.path.clear(); a.step = 0; return true; } v = std::min(v, can); a.ap = std::max(0.f, a.ap - v / kApStep); }   // turnos: andar gasta AP
        while (v > 0 && a.step < a.path.size()) {
            const V3 t = a.path[a.step]; const float L = len2(t.x - a.p.x, t.z - a.p.z);
            if (!a.npc && !a.vehicle) { const int need = std::max(nav_->low_near(t), nav_->low_near(a.p)); if (static_cast<int>(a.stance) < need) { a.want = static_cast<Stance>(need); a.run = false; idle(a); return false; } }      // passagem baixa: agacha ou deita sozinho
            if (a.squeeze > 0) a.squeeze -= dt; else for (const Actor& o : actors) if (o.id != a.id && !o.dead && !o.off && len2(o.p.x - a.p.x, o.p.z - a.p.z) < 2.6f && ((o.p.x - a.p.x) * (t.x - a.p.x) + (o.p.z - a.p.z) * (t.z - a.p.z)) > 0 && std::fabs(o.p.y - a.p.y) < 6 && (o.id < a.id || o.ord != Actor::MOVE)) {      // alguem no caminho: espera e refaz
                if (a.step + 1 >= a.path.size() && L < 5) return true;                 // o lugar esta ocupado: parar do lado ja serve
                a.wait += dt; if (a.wait > 0.35f && !a.path.empty()) { a.wait = 0; if (++a.stuck >= 3) { a.stuck = 0; a.squeeze = 0.9f; }      // apertado entre gente parada: passa espremido em vez de ficar preso
                    std::vector<V3> p; if (find_path(a, a.path.back(), p, true)) { a.path = std::move(p); a.step = 0; } else return true; }
                if (L > 6 || a.wait < 0.2f) { return false; } }
            if (std::fabs(t.y - a.p.y) > kStep + 1 && !a.vehicle) {                  // v24.3: escada de mao: sobe ou desce com a animacao do jogo, e so no fim passa para o andar
                if (a.stance != Stance::Stand) { a.stance = a.want = Stance::Stand; }
                const bool up = t.y > a.p.y; const char* n = up ? "StandClimbup" : "StandClimbdown"; anim(a, a.spr->seq(n) ? n : "StandWalk", true); if (L > 0.3f && up) face(a, t); else if (L > 0.3f) face(a, {2 * a.p.x - t.x, t.y, 2 * a.p.z - t.z});
                const float dy = std::min(std::fabs(t.y - a.p.y), v * 0.8f); a.p.y += up ? dy : -dy; if (tb.on) a.ap = std::max(0.f, a.ap - dy / kApStep); if (std::fabs(t.y - a.p.y) < 0.2f) { a.p = t; ++a.step; } v = 0; break;
            }
            if (L <= v || L < 0.05f) { a.p = t; ++a.step; v -= std::max(L, 0.01f); if (a.step < a.path.size()) face(a, a.path[a.step]); }
            else { face(a, t); a.p.x += (t.x - a.p.x) / L * v; a.p.z += (t.z - a.p.z) / L * v; float y; if (std::fabs(t.y - a.p.y) <= kStep + 1) { if (ground(a.p.x, a.p.z, std::max(a.p.y, t.y), y) && std::fabs(y - a.p.y) <= kStep + 1) a.p.y = y; } else a.p.y += (t.y - a.p.y) * std::min(1.f, v / L); v = 0; }
        }
        return a.step >= a.path.size();
    };
    // portas destrancadas abrem quando alguem chega (as trancadas entram como parede no caminho)
    if (!a.path.empty()) for (std::size_t i = 0; i < objs.size(); ++i) { Object& o = objs[i]; if (o.kind == Object::DOOR && !o.open && !o.locked && !o.anim && o.spr && len2(o.p.x - a.p.x, o.p.z - a.p.z) < 7 && std::fabs(o.p.y - a.p.y) < 6) { o.open = true; o.anim = true; o.fi = -1; o.ft = 1; o.seq = o.spr->seq("OpeningIn") ? o.spr->seq("OpeningIn") : o.spr->seq("Opening"); o.after = o.spr->seq("OpenedIn") ? "OpenedIn" : "Opened"; sound("door" + o.sound + "open", o.p, 0.7f); o.open_t = 0; } }
    switch (a.ord) {
        case Actor::MOVE: if (follow()) { a.path.clear(); a.ord = Actor::IDLE; idle(a); } break;
        case Actor::ATTACK: {
            const WMode& m = mode(a); V3 to = a.aim; float d = dist(a.p, to); bool see = true;
            if (a.target >= 0) { const Actor& t = actors[static_cast<std::size_t>(a.target)]; if (t.dead) { order_stop(a.id); break; } to = aim_point(a, t); d = dist(a.p, t.p); see = sees(a, t.p, tall(t)); }
            const bool melee_m = !m.ranged && !m.thrown; const float reach = melee_m ? m.range : (m.thrown ? throw_range(a, m) : m.range) * 0.92f;
            if (d > reach || !see) {                                           // chega perto ate poder atacar
                if (a.turret || (a.target < 0 && !melee_m)) { if (a.target < 0 && see) { } else { order_stop(a.id); break; } if (a.turret) { idle(a); break; } }
                else {
                    a.repath -= dt; if (a.path.empty() || a.repath <= 0) { std::vector<V3> p; a.repath = 0.6f; if (!find_path(a, a.target >= 0 ? actors[static_cast<std::size_t>(a.target)].p : a.aim, p, true)) { if (a.player) log.push_back("Cannot reach the target."); order_stop(a.id); break; } a.path = std::move(p); a.step = 0; if (a.path.size() > 40) a.repath = 3; }
                    a.run = a.stance == Stance::Stand && !(a.sneak && !a.build.rank(PK_SILENTRUN)); if (follow()) a.path.clear();
                    break;
                }
            }
            a.path.clear(); face(a, to);
            Item* h = a.hand >= 0 ? &a.inv[static_cast<std::size_t>(a.hand)] : nullptr;
            if (h && h->w && h->w->clip > 0 && m.ammo > 0 && h->loaded <= 0) { if (!reload(a.id)) order_stop(a.id); break; }
            if (a.ap < static_cast<float>(attack_ap(a, m))) { if (!has(a.seq_name, "Breathe")) idle(a); if (tb.on) { a.ord = Actor::IDLE; a.target = -1; a.tb_done = a.npc; } break; }
            const std::string c = weapon(a).cls; std::string st = stance_name(a.stance); std::vector<std::string> n;
            if (m.thrown && c != "Spear" && c != "Knife") n = {st + "AttackThrow", "StandAttackThrow"};
            else { const std::string an = m.anim.empty() ? "Single" : m.anim; n = {st + "Attack" + c + an, st + "Attack" + c + "Single", st + "Attack" + c + (an == "Three" ? "Two" : "One"), "StandAttack" + c + an, "StandAttack" + c + "Single", "StandAttackUnarmedOne", "CrouchAttackUnarmedOne", "StandAttackUnarmedTwo", "Attack", "StandAttack"}; if (m.thrown) n.insert(n.begin() + 1, st + "AttackThrow"); }
            const Seq* s = pick_seq(a, n);
            a.ap -= static_cast<float>(attack_ap(a, m)); a.aim = to; a.shots = 1; taunt(a, "attack", a.player ? 0.06f : 0.1f);
            if (s) { a.fire_pending = false; anim(a, s->name, false, true); a.busy = true; } else fire(a);
            if (a.target < 0 || tb.on) a.ord = Actor::IDLE;                    // tiro no chao e turnos: um por ordem
            if (tb.mode && !tb.on && a.player) start_combat();
            break;
        }
        case Actor::USE: {
            if (a.obj < 0 || a.obj >= static_cast<int>(objs.size()) || objs[static_cast<std::size_t>(a.obj)].gone) { order_stop(a.id); break; }
            Object& o = objs[static_cast<std::size_t>(a.obj)]; const int oid = a.obj; (void)oid; const float d = std::max(0.f, len2(o.p.x - a.p.x, o.p.z - a.p.z) - std::max(o.bx, o.bz) / 2);
            if (d > 4.5f || std::fabs(o.p.y - a.p.y) > 9) { a.repath -= dt; if (a.path.empty()) { std::vector<V3> p; if (a.repath > 0 || !find_path(a, o.p, p, true)) { if (a.player) log.push_back("Cannot reach " + o.title + "."); order_stop(a.id); break; } a.path = std::move(p); a.step = 0; a.run = d > 25; a.repath = 0.5f; } if (follow()) a.path.clear(); break; }
            a.path.clear(); face(a, o.p); a.ord = Actor::IDLE;
            if (tb.on) a.ap = std::max(0.f, a.ap - (o.kind == Object::PICKUP ? 1.f : o.kind == Object::TRAP ? 4.f : 2.f));      // BOS.exe: activate 2, pickup 1, traps 4
            if (o.kind == Object::DOOR) {
                if (o.locked && !try_unlock(a.id, a.obj)) { sound("door" + o.sound + "locked", o.p); }
                else { const bool op = !o.open; o.open = op; o.anim = true; o.fi = -1; o.ft = 1; const char* q1 = op ? "OpeningIn" : "ClosingIn"; const char* q2 = op ? "Opening" : "Closing"; o.seq = o.spr->seq(q1) ? o.spr->seq(q1) : o.spr->seq(q2); o.after = op ? (o.spr->seq("OpenedIn") ? "OpenedIn" : "Opened") : "Closed"; sound("door" + o.sound + (op ? "open" : "close"), o.p); }
            } else if (o.kind == Object::CONTAINER && !o.open) { o.open = true; o.anim = true; o.fi = -1; o.ft = 1; o.seq = o.spr->seq("Opening"); o.after = "Opened"; sound("chestopen", o.p); }
            else if (o.kind == Object::PICKUP) { take(a.id, a.obj, -1); }
            else if (o.kind == Object::SWITCH) use_switch(a.id, a.obj);
            else if (o.kind == Object::TRAP) { if (rnd(0, 100) < static_cast<float>(a.sk.v[SK_TRAPS] + 20 - o.unlock)) { o.on = false; o.gone = true; for (const Item& t : o.items) a.inv.push_back(t); if (a.player) log.push_back("Disarmed: " + o.title); give_xp(25); } else { if (a.player) log.push_back("Failed to disarm."); if (rnd(0, 1) < 0.25f) { o.gone = true; o.gone = false; blow(static_cast<std::size_t>(oid)); break; } } }
            if (a.dead) break;
            const std::string pk = std::string(stance_name(a.stance)) + "Pickup"; if (a.spr->seq(pk) && o.kind != Object::DOOR) { anim(a, pk, false, true); a.busy = true; } else idle(a);
            break;
        }
        case Actor::HEAL: case Actor::BOARD: case Actor::PICK: {
            if (a.target < 0 || actors[static_cast<std::size_t>(a.target)].dead) { order_stop(a.id); break; }
            const Actor& t = actors[static_cast<std::size_t>(a.target)]; const float d = std::max(0.f, len2(t.p.x - a.p.x, t.p.z - a.p.z) - t.bx * 0.5f);
            if (d > 4.5f && t.id != a.id) { a.repath -= dt; if (a.path.empty() || a.repath <= 0) { std::vector<V3> p; a.repath = 0.7f; if (!find_path(a, t.p, p, true)) { log.push_back("Cannot reach " + t.title + "."); order_stop(a.id); break; } a.path = std::move(p); a.step = 0; a.run = d > 25; } if (follow()) { a.path.clear(); if (len2(t.p.x - a.p.x, t.p.z - a.p.z) - t.bx * 0.5f > 9.f) { log.push_back("Cannot reach " + t.title + "."); order_stop(a.id); } } if (a.ord != Actor::BOARD || len2(t.p.x - a.p.x, t.p.z - a.p.z) - t.bx * 0.5f > 6.f) break; }
            a.path.clear(); const int ti = a.target, ai = a.id; const bool board = a.ord == Actor::BOARD, chat = a.ord == Actor::PICK; a.ord = Actor::IDLE; a.target = -1; idle(a);
            if (board) { Actor& v = actors[static_cast<std::size_t>(ti)]; if (v.vspeed > 3) { log.push_back(lg("vehicleMoving")); break; } if (static_cast<int>(v.riders.size()) < v.seats) { if (v.riders.empty()) rig_sound(v, "on"); v.riders.push_back(ai); a.riding = ti; log.push_back(a.title + " is in the " + v.title + "."); if (player == ai || v.riders.size() == 1) { v.player = true; v.npc = false; } } else log.push_back(lg("vehicleFull")); break; }
            Actor& t2 = actors[static_cast<std::size_t>(ti)]; face(a, t2.p);
            if (chat) { if (t2.ord == Actor::MOVE) order_stop(ti); if (!t2.turret && !t2.sleeping) { face(t2, a.p); t2.wait = 5; } if (dir) dir->talk(ti); log.push_back("@npc:" + std::to_string(ti)); break; }
            { const int su = a.skill_use; a.skill_use = -1; if (su == SK_STEAL) steal(ai, ti); else if (su == SK_REPAIR) repair(ai, ti); else heal_other(ai, ti); } break;
        }
        default: break;
    }
}

void World::update(float dt) {
    dt = std::min(dt, 0.1f); if (puppet) { puppet_update(dt); tick_shows(dt); return; } time += dt; budget_ = 16000; if (match) match->update(dt);
    tick_story(dt); tick_turns(dt); tick_hazards(dt); tick_watch();
    for (std::size_t i = 0; i < actors.size(); ++i) {
        Actor& a = actors[i]; if (!a.spr || a.off || a.born_dead) continue;
        struct Guest { World& w; std::size_t i, n; bool on; Guest(World& q, std::size_t k) : w(q), i(k), n(q.log.size()), on(q.actors[k].side >= 0 && q.actors[k].side != q.me) { if (on) w.actors[i].player = true; } ~Guest() { if (!on) return; w.actors[i].player = false; auto& m = w.mail[w.actors[i].side]; for (std::size_t k = n; k < w.log.size(); ++k) m.push_back(w.log[k]); if (w.log.size() > n) w.log.resize(n); } } guest(*this, i);      // o que acontece com o personagem de outro jogador e dito a ele
        if (a.walk_t > 0 && !relay) { a.walk_t -= dt; walk_dir(static_cast<int>(i), a.walk_x, a.walk_z, a.walk_run, dt); if (a.walk_t <= 0) walk_dir(static_cast<int>(i), 0, 0, false, dt); }
        tick_anim(a, dt);
        if (a.fire_pending && !a.dead) { a.fire_pending = false; if (a.shots > 0) { a.shots = 0; fire(actors[i]); } }
        Actor& b = actors[i];
        if (b.busy && b.done && !b.dead) {
            if (b.shots > 0 && has(b.seq_name, "Attack")) { b.shots = 0; fire(b); }      // sequencia sem marca de disparo
            Actor& c = actors[i];
            if (c.fallen && c.ko > 0) { c.done = true; } else if (c.fallen) { const std::string st = stance_name(c.stance); if (has(c.seq_name, "Getup")) { c.fallen = false; idle(c); } else { anim(c, st + "Getupback", false, true); } }
            else idle(c);
        }
        Actor& c = actors[i]; if (c.dead) continue;
        if (c.say_left > 0) c.say_left -= dt;
        tick_body(actors[i], dt); if (actors[i].dead) continue;
        if (!tb.on) if (c.stun <= 0 && c.ko <= 0) c.ap = std::min(c.ap_max, c.ap + dt * c.ap_max / 7.f);     // medido no original: 8 AP voltam em 7 s; quem tem mais AP recupera mais rapido
        if (c.riding >= 0) { const Actor& v = actors[static_cast<std::size_t>(c.riding)]; if (v.dead) { leave_vehicle(c.riding); continue; } c.p = v.p; ride(actors[i], dt); continue; }
        if (c.vehicle) { tick_vehicle(actors[i], dt); continue; }
        if (!may_act(c) || c.ko > 0 || c.stun > 0) { if (tb.on && (c.ko > 0 || c.stun > 0) && may_act(c)) { c.tb_done = true; c.ko = c.stun = 0; } continue; }
        if (c.npc) tick_ai(c, dt); else tick_squad(c, dt);
        tick_order(actors[i], dt);
    }
    tick_shots(dt); tick_shows(dt);
}
void World::tick_shows(float dt) {                                 // efeitos, objetos animados e numeros que sobem
    for (std::size_t i = 0; i < fx.size();) {
        Fx& f = fx[i]; bool end = false; f.ft += dt * kFps; f.ttl += dt;
        while (f.ft >= 1 && !end) { f.ft -= 1; ++f.fi; while (f.fi < static_cast<int>(f.seq->frames.size()) && f.seq->frames[static_cast<std::size_t>(f.fi)] < 0) f.fi += f.seq->frames[static_cast<std::size_t>(f.fi)] == -3 ? 2 : 1; if (f.fi >= static_cast<int>(f.seq->frames.size())) { if (f.hold) f.fi = static_cast<int>(f.seq->frames.size()), f.ft = 0; else end = true; break; } f.frame = f.seq->frames[static_cast<std::size_t>(f.fi)]; }
        if (f.hold && f.ttl > 90) end = true;
        if (end) fx.erase(fx.begin() + static_cast<std::ptrdiff_t>(i)); else ++i;
    }
    for (Object& o : objs) if (o.seq && o.spr && (o.anim || (o.kind != Object::DOOR && o.kind != Object::CONTAINER && o.seq->frames.size() > 1))) {
        o.ft += dt * kFps;
        while (o.ft >= 1) { o.ft -= 1; ++o.fi; while (o.fi < static_cast<int>(o.seq->frames.size()) && o.seq->frames[static_cast<std::size_t>(std::max(0, o.fi))] < 0) o.fi += o.seq->frames[static_cast<std::size_t>(o.fi)] == -3 ? 2 : 1;
            if (o.fi >= static_cast<int>(o.seq->frames.size())) { if (o.anim) { o.anim = false; const Seq* s = o.after.empty() ? nullptr : o.spr->seq(o.after); o.after.clear(); if (s) { o.seq = s; for (int q : s->frames) if (q >= 0) { o.frame = q; break; } } o.fi = 0; o.ft = 0; break; } o.fi = -1; if (o.seq->frames.size() < 2) break; continue; }
            o.frame = o.seq->frames[static_cast<std::size_t>(o.fi)]; }
    }
    for (std::size_t i = 0; i < texts.size();) { texts[i].age += dt; if (texts[i].age > 1.2f) texts.erase(texts.begin() + static_cast<std::ptrdiff_t>(i)); else ++i; }
}

}  // namespace ft
