// v24.1: a historia do Fallout Tactics sem janela: le e roda os gatilhos de todas as missoes e "joga" cada uma por atalho (fala com todos, mata os
// hostis, pega os itens marcados, usa os interruptores e leva o esquadrao para a saida). Confere: nenhum tipo de gatilho desconhecido, missao que
// termina, objetivos marcados, turnos que nao travam. Uso: test_ft_story <pasta do Tactics> [parte do nome da missao] [-v]
#include <cstdio>
#include <cstring>
#include <set>

#include "../src/ft/ft_world.h"
using namespace ft;

static int ok = 0, bad = 0;
static void check(bool c, const std::string& s) { if (c) ++ok; else { ++bad; std::printf("[FALHOU] %s\n", s.c_str()); } }

int main(int c, char** v) {
    if (c < 2) { std::printf("uso: test_ft_story <pasta do Fallout Tactics>\n"); return 2; }
    Files f; std::string e; if (!f.open(v[1], e)) { std::printf("%s\n", e.c_str()); return 2; }
    std::string only; bool verb = false, why = false; for (int i = 2; i < c; ++i) if (!std::strcmp(v[i], "-v")) verb = true; else if (!std::strcmp(v[i], "-p")) why = true; else only = v[i];
    // formulas conferidas nas fichas do original
    { const int mick[7] = {8, 5, 7, 3, 5, 8, 4}, far_[7] = {5, 8, 5, 5, 6, 7, 4}, st[7] = {6, 4, 5, 5, 9, 6, 5}; Skills k; k.tag[SK_SMALL] = k.tag[SK_MELEE] = k.tag[SK_SNEAK] = true; k.compute(far_);
      check(base_hp(mick) == 37 && base_ap(mick) == 9 && base_hp(far_) == 30 && base_ap(far_) == 8, "HP e AP do original");
      check(k.v[SK_SMALL] == 53 && k.v[SK_BIG] == 14 && k.v[SK_UNARMED] == 54 && k.v[SK_MELEE] == 64 && k.v[SK_THROW] == 28 && k.v[SK_FIRSTAID] == 58 && k.v[SK_DOCTOR] == 14 && k.v[SK_SNEAK] == 41 && k.v[SK_LOCK] == 25 && k.v[SK_STEAL] == 21 && k.v[SK_TRAPS] == 25 && k.v[SK_SCIENCE] == 24 && k.v[SK_REPAIR] == 18 && k.v[SK_PILOT] == 30 && k.v[SK_BARTER] == 20 && k.v[SK_OUTDOOR] == 22, "pericias da Farsight");
      Skills s; s.tag[SK_FIRSTAID] = s.tag[SK_DOCTOR] = s.tag[SK_SMALL] = true; s.extra[SK_DOCTOR] = 46; s.compute(st); check(s.v[SK_SMALL] == 49 && s.v[SK_FIRSTAID] == 76 && s.v[SK_DOCTOR] == 79, "pericias do Stitch"); }
    std::set<std::string> unknown; int ended = 0, total = 0;
    std::vector<std::string> list; for (const char* d : {"campaigns/missions/core/", "campaigns/missions/tutorials/", "campaigns/missions/special/", "campaigns/missions/random/", "missions/"}) for (const std::string& m : f.list(d, ".mis")) list.push_back(m);
    for (const std::string& m : list) {
        if (!only.empty() && m.find(only) == std::string::npos) continue;
        const bool core = m.find("/core/") != std::string::npos; CampaignState cs; World W(f); W.camp = &cs; W.god = true; World::Options o; o.mission = m; o.seed = 7;
        if (!W.load(o, e)) { std::printf("%-44s nao abriu: %s\n", m.c_str(), e.c_str()); check(!core, m + " abre"); continue; }
        ++total; Director& D = *W.dir; std::set<std::string> talked; int windows = 0, movies = 0;
        auto run = [&](float s) { for (float t = 0; t < s && D.ended.empty(); t += 1 / 20.f) { W.update(1 / 20.f); for (; !D.ui.empty(); D.ui.pop_front()) { UiEv& u = D.ui.front(); windows += u.kind == UiEv::TALK || u.kind == UiEv::TEXT || u.kind == UiEv::DEBRIEF; movies += u.kind == UiEv::MOVIE; if (verb) std::printf("    [%d] %s: %s\n", u.kind, u.key.c_str(), u.text.substr(0, 90).c_str()); if (u.blocking) D.close(u.id); } W.sounds.clear(); } };
        run(3);
        if (core) for (auto& x : W.missing) std::printf("      falta: %s\n", x.c_str());
        const int hostile0 = W.enemies_left(), squad0 = static_cast<int>(W.squad.size()); const std::string early = D.ended;
        if (core) {
            check(early.empty(), m + ": nao termina sozinha no comeco (" + early + ")");
            auto talk_all = [&]() { for (int k = 0; k < 3; ++k) { for (std::size_t i = 0; i < W.actors.size(); ++i) { Actor& a = W.actors[i]; if (!a.dead && !a.off && !a.player && !a.hostile && !a.say_click.empty() && talked.insert(std::to_string(i) + a.say_click).second) D.talk(static_cast<int>(i)); } run(1); } };
            talk_all();
            for (Object& b : W.objs) for (std::size_t i = 0; i < b.items.size(); ++i) if (!b.items[i].tag.empty()) W.actors[static_cast<std::size_t>(W.player)].inv.push_back(b.items[i]);
            for (std::size_t i = 0; i < W.objs.size(); ++i) if (W.objs[i].kind == Object::SWITCH && !W.objs[i].alarm && !W.objs[i].on) { W.actors[static_cast<std::size_t>(W.player)].sk.v[SK_SCIENCE] = 300; W.use_switch(W.player, static_cast<int>(i)); }
            run(2);
            for (int pass = 0; pass < 3; ++pass) { for (std::size_t i = 0; i < W.actors.size(); ++i) if (W.actors[i].hostile && !W.actors[i].dead) { const bool off = W.actors[i].off; W.actors[i].off = false; W.kill(static_cast<int>(i), pass ? "" : off ? "" : "riddled"); W.actors[i].killer = W.player; } for (Object& b : W.objs) if (b.kind == Object::CORPSE) for (const Item& it : b.items) if (!it.tag.empty()) W.actors[static_cast<std::size_t>(W.player)].inv.push_back(it); run(4); }
            talk_all(); run(20); if (D.ended.empty()) talk_all();
            // escolta: cada zona do mapa recebe o esquadrao, os veiculos e os aliados marcados; feridos sao curados
            for (Actor& a : W.actors) if (!a.hostile && !a.dead) a.hp = a.hp_max;
            for (int pass = 0; pass < 2 && D.ended.empty(); ++pass) for (const Zone& z : W.script.zones) {
                const V3 mid{(z.lo[0] + z.hi[0]) / 2, z.lo[1], (z.lo[2] + z.hi[2]) / 2}; std::vector<std::pair<int, V3>> back;
                for (Actor& a : W.actors) if (!a.dead && !a.off && (a.player || a.vehicle || (!a.hostile && !a.tag.empty()))) { if (!a.player) back.push_back({a.id, a.p}); a.p = mid; }
                run(1.2f); for (auto& b : back) W.actors[static_cast<std::size_t>(b.first)].p = b.second; if (!D.ended.empty()) break;
            }
            for (std::size_t i = 0; i < W.objs.size(); ++i) if (W.objs[i].kind == Object::BREAKABLE && !W.objs[i].broken && !W.objs[i].tag.empty()) W.kill_tag(W.objs[i].tag, "");
            for (std::size_t i = 0; i < W.objs.size(); ++i) if (W.objs[i].kind == Object::SWITCH && !W.objs[i].alarm && !W.objs[i].on) W.use_switch(W.player, static_cast<int>(i));
            talk_all(); run(8);
            V3 ex{}; bool have = false; for (const TileInst& t : W.mis.inst) if (t.kind & 1) { V3 p{(t.x0 + t.x1) * 0.5f, static_cast<float>(t.y1), (t.z0 + t.z1) * 0.5f}; float y; if (W.walkable(p, y)) { p.y = y; ex = p; have = true; } }
            if (have) { for (int s : W.squad) W.actors[static_cast<std::size_t>(s)].p = ex; run(25); }
            int obj = 0; for (auto& q : D.objectives) obj += q.done; ended += D.ended == "World Map" || D.ended == "Win Screen";
            std::printf("%-22s esquadrao %d hostis %3d | gatilhos %3d de %3zu | janelas %2d filmes %d | objetivos %d/%zu | saidas %s | fim: %s\n", m.substr(m.rfind('/') + 1).c_str(), squad0, hostile0, D.fired, W.script.triggers.size(), windows, movies, obj, D.objectives.size(), D.exits_on ? "abertas" : "fechadas", D.ended.empty() ? "-" : D.ended.c_str());
            if (why && D.ended != "World Map") for (const Trigger& t : W.script.triggers) {      // o que falta para cada gatilho importante
                bool key = false; for (auto& a : t.actions) key |= a.kind == "Toggle Exit Grids" || a.kind == "Complete Objective" || a.kind == "End Mission"; if (!key) continue;
                bool fired = false; for (auto& n : D.trace) fired |= n == t.name; if (fired) continue;
                std::printf("      ? %s:", t.name.c_str()); for (auto& q : t.conds) if (!D.holds(q)) { std::string d; for (const char* k : {"Unit", "Variable", "is Value", "at", "type", "Speech Event was", "Timer"}) if (q.p.find(k)) d += " " + q.p.str(k); std::printf(" FALTA[%s%s]", q.kind.c_str(), d.c_str()); } std::printf("\n"); }
            if (verb) for (auto& s : D.trace) std::printf("      > %s\n", s.c_str());
        }
        for (auto& s : D.unknown) unknown.insert(s);
        bool nan = false; for (auto& a : W.actors) nan |= !(a.p.x == a.p.x); check(!nan, m + ": estado coerente");
    }
    // v24.1: o carro de cada missao vai ate a saida com UMA ordem (antes seguia caminho de pedestre e travava)
    struct Ride { const char* m; float x, z, max; }; for (const Ride& r : {Ride{"mission04", 254, 396, 180}, {"mission08", 1286, 1599, 60}, {"mission09", 758, 962, 60}, {"mission10", 1500, 1382, 90}}) {
        World W(f); World::Options o; o.mission = std::string("campaigns/missions/core/") + r.m + ".mis"; std::string e; if (!W.load(o, e)) continue;
        int v = -1; for (Actor& a : W.actors) { if (a.vehicle) v = a.id; if (a.hostile) a.off = true; } if (v < 0) { check(false, std::string(r.m) + ": tem veiculo"); continue; }
        Actor& P = W.actors[static_cast<std::size_t>(W.player)]; P.p = W.actors[static_cast<std::size_t>(v)].p; P.p.x += 14; W.order_board(W.player, v);
        for (int i = 0; i < 900 && P.riding < 0; ++i) W.update(1 / 30.f);
        const Actor& V = W.actors[static_cast<std::size_t>(v)]; const bool go = P.riding == v && W.order_move(v, {r.x, V.p.y, r.z}, true); float T = 0;
        while (go && V.ord == Actor::MOVE && T < r.max) { W.update(1 / 30.f); T += 1 / 30.f; }
        const float left = std::hypot(V.p.x - r.x, V.p.z - r.z); std::printf("%s: %s chegou a %.0f da saida em %.0f s\n", r.m, V.title.c_str(), left, T); check(go && left < 25, std::string(r.m) + ": o veiculo chega na saida");
    }
    for (auto& s : unknown) std::printf("tipo desconhecido: %s\n", s.c_str());
    check(unknown.empty(), "todos os tipos de condicao e acao conhecidos");
    std::printf("missoes do jogo terminadas por atalho: %d; mapas %d; test_ft_story: %d ok, %d falha(s)\n", ended, total, ok, bad);
    return bad ? 1 : 0;
}
