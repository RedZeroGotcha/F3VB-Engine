// v24.3: a campanha analisada SEM jogar: em cada mapa, tudo que os gatilhos pedem (gente para falar ou matar, itens, interruptores, zonas, saida)
// tem de ser alcancavel a pe a partir de onde o esquadrao nasce. Portas trancadas contam como passagem (e sao listadas).
//   test_ft_reach <pasta do Tactics> [nome] [-v]
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include "../src/ft/ft_world.h"
using namespace ft;
int main(int c, char** v) {
    if (c < 2) return 2; Files f; std::string e; if (!f.open(v[1], e)) { std::puts(e.c_str()); return 1; } std::string only; bool verb = false; for (int i = 2; i < c; ++i) if (!std::strcmp(v[i], "-v")) verb = true; else only = v[i];
    int maps = 0, need = 0, miss = 0, far_exit = 0;
    for (const char* d : {"campaigns/missions/core/", "campaigns/missions/tutorials/", "campaigns/missions/special/", "campaigns/missions/random/"}) for (const std::string& m : f.list(d, ".mis")) {
        if (!only.empty() && m.find(only) == std::string::npos) continue; CampaignState cs; World W(f); W.camp = &cs; World::Options o; o.mission = m; if (!W.load(o, e)) { std::printf("%s: %s\n", m.c_str(), e.c_str()); ++miss; continue; } ++maps;
        const V3 s = W.actors[static_cast<std::size_t>(W.player)].p; const auto shut = W.flood(s, false), open = W.flood(s, true); std::set<std::string> want; std::set<std::string> zones;
        for (const Trigger& t : W.script.triggers) { for (const Trigger::Step& q : t.conds) for (const Prop& p : q.p.props) { const std::string x = low(q.p.str(p.key.c_str())); if (x.empty()) continue; if (p.key == "at" || p.key == "Location") zones.insert(x); else want.insert(x); } }
        int k = 0, lost = 0, locked = 0; std::string bad;
        const auto test = [&](V3 p, float r, const std::string& n) { ++k; if (W.flooded(shut, p, r)) return; if (W.flooded(open, p, r)) { ++locked; return; } ++lost; bad += " " + n; };
        for (const Actor& a : W.actors) if (!a.player && !a.born_dead && !a.vehicle && !a.turret && want.count(low(a.tag)) && !a.tag.empty()) test(a.p, 14, "pessoa:" + a.tag);
        for (const Object& b : W.objs) { if (b.kind == Object::CORPSE && b.slot >= 0) {} if (!b.tag.empty() && want.count(low(b.tag)) && (b.kind == Object::SWITCH || b.kind == Object::PICKUP || b.kind == Object::CONTAINER)) test(b.p, 10, "objeto:" + b.tag); for (const Item& i : b.items) if (!i.tag.empty() && want.count(low(i.tag))) test(b.p, 10, "item:" + i.tag); }
        for (const std::string& z : zones) if (const Zone* q = W.script.zone(z)) { ++k; bool a = false, b = false; for (float x = q->lo[0] + 1; x <= q->hi[0]; x += 4) for (float y = q->lo[2] + 1; y <= q->hi[2]; y += 4) for (float h = q->lo[1]; h <= q->hi[1] + 1; h += 8) { if (!a) a = W.flooded(shut, {x, h, y}, 2); if (!b) b = W.flooded(open, {x, h, y}, 2); } if (!a && b) ++locked; if (!b) { ++lost; bad += " zona:" + z; } }
        int ex = 0, exr = 0; for (const TileInst& t : W.mis.inst) if (t.kind & 1) { ++ex; if (W.flooded(open, {(t.x0 + t.x1) * 0.5f, static_cast<float>(t.y1), (t.z0 + t.z1) * 0.5f}, 3)) ++exr; }
        if (ex && !exr) { ++far_exit; bad += " SAIDA"; } need += k; miss += lost;
        if (verb || lost || (ex && !exr)) std::printf("%-26s %3d alvos, %2d atras de porta trancada, saida %d/%d%s%s\n", m.substr(m.rfind('/') + 1).c_str(), k, locked, exr, ex, bad.empty() ? "" : " | SEM CAMINHO:", bad.c_str());
    }
    std::printf("%d mapas, %d alvos dos gatilhos, %d sem caminho, %d mapas sem saida alcancavel\n", maps, need, miss, far_exit); return 0;
}
