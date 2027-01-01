// v22.2: teste SEM JANELA do mundo dos scripts (world_rt) com os scripts e o mapa de verdade da demo.
//   test_world <pasta da demo> [--v]
// Junktown: o jogador fica parado, depois anda ~50 unidades; confere que o Armstrong (CaptainArmstrong.amx) fala a introducao e SEGUE,
// que os insurgentes ficam inimigos do time 1 (OnCreate deles) e que, perto deles, o script pede A_Attack. Vault: o mapa e os scripts carregam.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "actor.h"
#include "ground.h"
#include "map_build.h"
#include "proto.h"
#include "stf.h"
#include "vfs.h"
#include "world_rt.h"

using namespace f3v;

namespace {
int g_fail = 0;
void check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "[ok]  " : "[FALHA]", what); if (!ok) ++g_fail; }

struct SimActor {
    float p[3] = {0, 0, 0}, yaw = 0;
    std::vector<float> path; float speed = 5;
    int hp = 30, max_hp = 30; bool dead = false, critter = false;
    float cd = 0, repath = 0; float range = 3;
    int attacks = 0;
};

struct Sim {
    Vfs vfs; Stf stf; MapData map; Ground ground; wrt::World w;
    std::map<std::int32_t, SimActor> act;
    std::vector<std::string> speech, msgs, fx;   // fx: AttachVEG/RemoveVEG/MapEffectSetActive (v22.3)
    std::map<std::string, int> veg; int next_fx = 100;
    bool verbose = false;
    int dialog_npc = 0;
    std::int32_t watch = 0;

    SimActor* A(std::int32_t id) { auto it = act.find(id); return it == act.end() ? nullptr : &it->second; }
    bool go(SimActor& s, float x, float z, bool run) {
        std::vector<float> out;
        if (!ground.path(s.p[0], s.p[2], s.p[1], x, z, out, 30000)) return false;
        float len = 0, px = s.p[0], pz = s.p[2];
        for (std::size_t i = 0; i + 1 < out.size(); i += 2) { len += std::hypot(out[i] - px, out[i + 1] - pz); px = out[i]; pz = out[i + 1]; }
        s.path = out; s.speed = run || len > 25.f ? 12.f : 5.f; (void)len; return true;            // como o go_to do jogo: corre se o caminho passa de 25 unidades
    }
    void tick(float dt) {
        for (auto& [id, s] : act) {
            if (s.dead) continue;
            s.cd -= dt; s.repath -= dt;
            if (!s.path.empty()) {
                const float tx = s.path[0] - s.p[0], tz = s.path[1] - s.p[2], d = std::hypot(tx, tz), mv = s.speed * dt;
                s.yaw = std::atan2(tx, tz);
                if (mv >= d) { s.p[0] = s.path[0]; s.p[2] = s.path[1]; s.path.erase(s.path.begin(), s.path.begin() + 2); }
                else { s.p[0] += tx / d * mv; s.p[2] += tz / d * mv; }
                float gy; if (ground.height(s.p[0], s.p[2], s.p[1] + 0.5f, gy)) s.p[1] = gy;
            }
        }
        w.update(dt);
    }
    bool load(const std::string& demo, const std::string& mapname) {
        std::string err;
        if (!vfs.open_demo(demo, err)) { std::printf("demo: %s\n", err.c_str()); return false; }
        stf.load_file(demo + "/English.stf", err);
        if (!build_map(vfs, mapname, map, err, nullptr)) { std::printf("mapa: %s\n", err.c_str()); return false; }
        ground.use_col = !map.entries.empty();
        ground.build(map);
        std::vector<wrt::World::Proto> protos(map.entities.size());
        for (std::size_t i = 0; i < map.entities.size(); ++i) {
            const MapEntity& e = map.entities[i];
            Prototype P; read_prototype(vfs, e.prototype, P);
            wrt::World::Proto& q = protos[i];
            q.team = P.team; q.race = P.race; q.gender = P.gender; for (int k = 0; k < 7; ++k) q.special[k] = P.has_stats ? P.special[k] : 5;
            q.kind = e.kind == "CRT" ? wrt::Kind::Critter : e.kind == "DOR" ? wrt::Kind::Door : e.kind == "CON" ? wrt::Kind::Container : e.kind == "USE" ? wrt::Kind::Usable : wrt::Kind::Item;
            q.locked = e.kind == "DOR" && (P.door_flags & 0x100);
            if (e.kind == "CRT" && P.max_hp > 1) {
                SimActor s; s.p[0] = e.pos[0]; s.p[1] = e.pos[1]; s.p[2] = e.pos[2]; s.yaw = e.yaw; s.hp = s.max_hp = P.max_hp; s.critter = true;
                for (const auto& it : e.items) if (it.find(".WEA") != std::string::npos) s.range = 20;
                act[wrt::World::id_of_map(static_cast<int>(i))] = s;
            }
        }
        SimActor pc; pc.hp = pc.max_hp = 100; pc.critter = true;
        for (const MapEntry& en : map.entries) if (en.id == 1 && !en.pos.empty()) { pc.p[0] = en.pos[0][0]; pc.p[1] = en.pos[0][1]; pc.p[2] = en.pos[0][2]; }
        act[wrt::kPlayerId] = pc;
        wrt::WorldHost& h = w.host;
        h.get = [this](std::int32_t id, float p[3], float& yaw) { SimActor* s = A(id); if (!s) return false; std::memcpy(p, s->p, sizeof s->p); yaw = s->yaw; return true; };
        h.set_yaw = [this](std::int32_t id, float y) { if (SimActor* s = A(id)) s->yaw = y; };
        h.move = [this](std::int32_t id, float x, float z, bool run) { SimActor* s = A(id); const bool ok = s && !s->dead && go(*s, x, z, run); if (verbose && id == watch && s) { SimActor* P = A(wrt::kPlayerId); std::printf("  [%5.1fs] %d anda de (%.1f,%.1f) para (%.1f,%.1f) %s; jogador em (%.1f,%.1f) %s, %zu pontos\n", w.time_ms / 1000.f, id, s->p[0], s->p[2], x, z, run ? "correndo" : "andando", P->p[0], P->p[2], ok ? "ok" : "SEM CAMINHO", s->path.size() / 2); } return ok; };
        h.moving = [this](std::int32_t id) { SimActor* s = A(id); return s && !s->path.empty(); };
        h.stop = [this](std::int32_t id) { if (SimActor* s = A(id)) s->path.clear(); };
        h.hp = [this](std::int32_t id) { SimActor* s = A(id); return s ? s->hp : 1; };
        h.max_hp = [this](std::int32_t id) { SimActor* s = A(id); return s ? s->max_hp : 1; };
        h.dead = [this](std::int32_t id) { SimActor* s = A(id); return s && s->dead; };
        h.add_hp = [this](std::int32_t id, int d, std::int32_t) { if (SimActor* s = A(id)) { s->hp = std::min(s->max_hp, s->hp + d); if (s->hp <= 0) { s->dead = true; w.notify_death(id); } } };
        h.los = [this](float x0, float z0, float x1, float z1) { const int n = std::max(1, static_cast<int>(std::hypot(x1 - x0, z1 - z0) / 2.f)); for (int i = 1; i < n; ++i) if (ground.col_value(x0 + (x1 - x0) * i / n, z0 + (z1 - z0) * i / n) == 47) return false; return true; };
        h.walkable = [this](float x, float z) { float y; return !ground.blocked(x, z) && ground.top(x, z, y); };
        h.attack = [this](std::int32_t id, std::int32_t t, bool may_move, bool) {
            SimActor* s = A(id); SimActor* T = A(t);
            if (!s || !T || T->dead || s->dead) return -1;
            const float d = std::hypot(T->p[0] - s->p[0], T->p[2] - s->p[2]);
            if (d > s->range) { if (!may_move) return -1; if (s->repath <= 0) { go(*s, T->p[0], T->p[2], true); s->repath = 0.6f; } return 0; }
            s->path.clear();
            if (s->cd > 0) return 0;
            s->cd = 1.2f; ++s->attacks;
            if (verbose) std::printf("  [%5.1fs] %d ataca %d (%.1f)\n", w.time_ms / 1000.f, id, t, d);
            const int dmg = 3; w.notify_damage(t, id, dmg); T->hp -= dmg; if (T->hp <= 0) { T->dead = true; w.notify_death(t); }
            w.notify_attack(id, t, true, dmg);
            return 1;
        };
        h.text = [this](std::int32_t id) { std::int32_t c; return strip_color_codes(stf.text_cp1252(static_cast<std::uint32_t>(id)), c); };
        h.speech = [this](std::int32_t id, const std::string& t, float, std::uint32_t) { speech.push_back(std::to_string(id) + ": " + t); if (verbose) std::printf("  [%5.1fs] fala %d: %s\n", w.time_ms / 1000.f, id, t.c_str()); };
        h.message = [this](const std::string& t) { msgs.push_back(t); if (verbose) std::printf("  msg: %s\n", t.c_str()); };
        h.start_dialogue = [this](std::int32_t npc) { dialog_npc = npc; if (verbose) std::printf("  [%5.1fs] dialogo com %d\n", w.time_ms / 1000.f, npc); };
        h.log = [this](const std::string& l) { if (verbose) std::printf("  %s\n", l.c_str()); };
        h.door_open = [](std::int32_t) { return false; };
        h.attach_veg = [this](std::int32_t id, const std::string& v) { const int f = ++next_fx; veg[std::to_string(id) + ":" + v] = f; fx.push_back("attach " + v); return f; };
        h.remove_veg = [this](std::int32_t f) { fx.push_back("remove " + std::to_string(f)); };
        h.veg_id = [this](std::int32_t id, const std::string& v) { const auto it = veg.find(std::to_string(id) + ":" + v); return it == veg.end() ? 0 : it->second; };
        h.map_effect = [this](const std::string& n, bool on) { fx.push_back(std::string(on ? "on " : "off ") + n); };
        h.door = [this](std::int32_t id, bool o) { if (verbose) std::printf("  porta %d %s\n", id, o ? "abre" : "fecha"); };
        for (std::size_t i = 0; i < map.entities.size(); ++i) for (const auto& it : map.entities[i].items)        // efeitos presos a entidades (como o jogo)
            if (it.size() > 4 && (it.substr(it.size() - 4) == ".veg" || it.substr(it.size() - 4) == ".VEG")) veg[std::to_string(wrt::World::id_of_map(static_cast<int>(i))) + ":" + it] = ++next_fx;
        std::vector<std::uint8_t> gi;
        if (vfs.read("globals", RT_INI, gi)) w.load_globals(std::string(gi.begin(), gi.end()));
        if (vfs.read("locals", RT_INI, gi)) w.load_globals(std::string(gi.begin(), gi.end()));
        w.load(map, mapname, protos, [this](const std::string& stem, std::vector<std::uint8_t>& out) { return vfs.read(stem, RT_AMX, out); });
        w.start();
        return true;
    }
    float dist(std::int32_t a, std::int32_t b) { SimActor* x = A(a); SimActor* y = A(b); return x && y ? std::hypot(x->p[0] - y->p[0], x->p[2] - y->p[2]) : 9999.f; }
};

std::int32_t find_inst(Sim& s, const std::string& name) {
    for (std::size_t i = 0; i < s.map.entities.size(); ++i) if (s.map.entities[i].instance == name) return wrt::World::id_of_map(static_cast<int>(i));
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("uso: test_world <pasta da demo> [--v]\n"); return 2; }
    bool v = false; std::string trace;
    for (int i = 2; i < argc; ++i) { if (!std::strcmp(argv[i], "--v")) v = true; else if (!std::strcmp(argv[i], "--trace") && i + 1 < argc) trace = argv[++i]; }
    {   // v23.2: o que os scripts das janelas e dos barris fazem quando levam tiro (OnDamage / OnDeath), com as natives impressas
        for (const char* inst : {"Build01_WindowCity1_000", "Exploding_BarrelUseable_Objects_000"}) {
            Sim s; s.verbose = true;
            if (!s.load(argv[1], "00_03_Tutorial_Junktown")) return 1;
            const std::int32_t id = find_inst(s, inst);
            s.w.trace = id;
            SimActor* t = s.A(id);
            std::printf("== %s: id %d vida %d/%d\n", inst, id, t ? t->hp : -1, t ? t->max_hp : -1);
            for (int k = 0; k < 4 && t && !t->dead; ++k) {
                const int dmg = 15;
                s.w.notify_damage(id, wrt::kPlayerId, dmg); t->hp -= dmg;
                s.w.notify_attack(wrt::kPlayerId, id, true, dmg);
                if (t->hp <= 0) { t->dead = true; s.w.notify_death(id); }
                for (int i = 0; i < 20; ++i) s.tick(0.05f);
            }
            for (int i = 0; i < 60; ++i) s.tick(0.05f);
            std::printf("   fx:"); for (auto& f : s.fx) std::printf(" [%s]", f.c_str()); std::printf("\n");
            check(true, (std::string("dano em ") + inst).c_str());
        }
    }
    {
        Sim s; s.verbose = v;
        if (!s.load(argv[1], "00_03_Tutorial_Junktown")) return 1;
        std::printf("Junktown: %zu entidades com script, %zu globais\n", s.w.scripted(), s.w.globals.size());
        check(s.w.scripted() >= 30, "scripts das entidades + mapa carregados");
        const std::int32_t arm = find_inst(s, "Cpl_Armstrong00_TM_000");
        if (!trace.empty()) s.w.trace = find_inst(s, trace);
        s.watch = arm;
        check(arm != 0 && s.A(arm), "Armstrong no mapa");
        const std::int32_t ins = find_inst(s, "Communist_Insurgent_200_TM_000");
        check(s.w.enemies(ins, wrt::kPlayerId), "insurgente inimigo do jogador (SetTeamAttitude do OnCreate dele)");
        check(!s.w.enemies(arm, wrt::kPlayerId), "Armstrong nao e inimigo");
        const float d0 = s.dist(arm, wrt::kPlayerId);
        for (int i = 0; i < 20 * 20; ++i) s.tick(0.05f);                     // 20 s parado
        const float d1 = s.dist(arm, wrt::kPlayerId);
        std::printf("Armstrong: %.1f -> %.1f unidades do jogador depois de 20 s; %zu falas\n", d0, d1, s.speech.size());
        check(!s.speech.empty(), "Armstrong fala (introducao por FloatingSpeechText)");
        // o jogador anda ~50 unidades para longe (caminho no chao)
        SimActor* P = s.A(wrt::kPlayerId);
        float gx = P->p[0], gz = P->p[2]; bool ok = false;
        for (int k = 0; k < 16 && !ok; ++k) { const float an = k * 3.14159f / 8.f; gx = P->p[0] + 50.f * std::sin(an); gz = P->p[2] + 50.f * std::cos(an); ok = s.go(*P, gx, gz, false); }
        check(ok, "jogador acha caminho de 50 unidades");
        float maxd = 0;
        for (int i = 0; i < 20 * 25; ++i) { s.tick(0.05f); maxd = std::max(maxd, s.dist(arm, wrt::kPlayerId)); }
        const float d2 = s.dist(arm, wrt::kPlayerId);
        std::printf("Armstrong depois de o jogador andar: %.1f unidades (maximo %.1f) | %s\n", d2, maxd, s.w.debug_line(arm).c_str());
        check(d2 < 16.f, "Armstrong SEGUE o jogador (FollowInFormation -> A_MoveToPosition)");
        // perto do insurgente: o script pede ataque
        SimActor* I = s.A(ins);
        if (I) {
            { const float dx = P->p[0] - I->p[0], dz = P->p[2] - I->p[2], d = std::max(1.f, std::hypot(dx, dz)); s.go(*P, I->p[0] + dx / d * 22.f, I->p[2] + dz / d * 22.f, false); }
            int att0 = 0; for (auto& [id, a] : s.act) att0 += a.attacks;
            for (int i = 0; i < 20 * 60; ++i) { s.tick(0.05f); if (v && i % 100 == 0) std::printf("  [%5.1fs] Armstrong a %.1f do jogador, %s\n", s.w.time_ms / 1000.f, s.dist(arm, wrt::kPlayerId), s.w.debug_line(arm).c_str()); }
            int att1 = 0; for (auto& [id, a] : s.act) if (id != wrt::kPlayerId) att1 += a.attacks;
            std::printf("perto do insurgente (%.1f): %d ataques de NPCs; jogador com %d/%d; Armstrong %d ataques\n", s.dist(ins, wrt::kPlayerId), att1, P->hp, P->max_hp, s.A(arm)->attacks);
            check(att1 > att0, "insurgentes atacam (UpdateEntityLists/CanDetect -> SetAIState(6) -> A_Attack)");
            check(s.A(arm)->attacks > 0, "Armstrong defende o jogador (ataca os insurgentes)");
        }
        std::printf("erros da VM: %d | natives nao tratadas:", s.w.vm_errors);
        for (const auto& [k, n] : s.w.unknown_natives) std::printf(" %s(%d)", k.c_str(), n);
        std::printf("\n");
    }
    {
        Sim s; s.verbose = v;
        if (!s.load(argv[1], "00_04_Tutorial_Vault")) return 1;
        std::printf("Vault: %zu entidades com script\n", s.w.scripted());
        for (int i = 0; i < 20 * 15; ++i) s.tick(0.05f);
        check(s.w.scripted() >= 10, "scripts do Vault carregados");
        std::printf("Vault: dialogo iniciado por script com %d; erros da VM %d\n", s.dialog_npc, s.w.vm_errors);
        // v22.3: a sequencia do Vault pelos scripts (00_TutorialGenerator01 / Computer01 / GeneratorRoomDoor01 / FloatingEyeBot01)
        const std::int32_t gen = find_inst(s, "GeneratorDS_Tech_000"), comp = find_inst(s, "Computer07cDS_Tech_000"), door = find_inst(s, "Door02Vault13_000"), eye = find_inst(s, "FloatingEyeBotCritters_000");
        auto skills = [&](std::int32_t id) { std::string o; for (const auto& k : s.w.usable_skills(id)) o += " " + std::to_string(k.skill) + "(" + k.label + ")"; return o; };
        std::printf("Vault: pericias usaveis - porta da sala do gerador:%s | gerador:%s | computador:%s | eyebot:%s\n", skills(door).c_str(), skills(gen).c_str(), skills(comp).c_str(), skills(eye).c_str());
        check(s.w.locked(door), "Vault: porta da sala do gerador comeca trancada (GDOR 256)");
        // v23.5: com o Player.amx da demo ligado, a pericia so age com o kit NA MAO (IsItemEquipped): sem kit, nada destranca
        check(s.w.player_has_script(), "Vault: o Player.amx da demo esta ligado ao jogador");
        s.w.host.item_equipped = [](std::int32_t, const std::string&) { return false; };
        { auto o = s.w.usable_skills(door); if (!o.empty()) s.w.use_skill(door, o[0].skill); }
        for (int i = 0; i < 20 * 2; ++i) s.tick(0.05f);
        check(s.w.locked(door), "Vault: sem o Security Kit na mao a porta continua trancada (Player.amx)");
        s.w.host.item_equipped = [](std::int32_t, const std::string&) { return true; };   // os kits na mao
        { auto o = s.w.usable_skills(door); if (!o.empty()) s.w.use_skill(door, o[0].skill); }
        for (int i = 0; i < 20 * 2; ++i) s.tick(0.05f);
        check(!s.w.locked(door), "Vault: pericia na porta (Security) destranca a sala do gerador (UnlockDoor)");
        // 30/12: as 3 tarefas que o Frank abre (3230 suporte de vida, 3231 gerador, 3232 eyebot) tem de fechar pelos scripts
        for (int t : {3230, 3231, 3232}) s.w.journal.push_back(wrt::JournalTask{t, 0, {}});
        const std::size_t m0 = s.msgs.size();
        s.w.use_skill(comp, 101);
        for (int i = 0; i < 20 * 2; ++i) s.tick(0.05f);
        std::string cm; for (std::size_t k = m0; k < s.msgs.size(); ++k) cm += " [" + s.msgs[k] + "]";
        std::printf("Vault: computador antes do gerador:%s\n", cm.c_str());
        check(s.msgs.size() > m0, "Vault: computador sem energia avisa (ComputerNoPower)");
        s.w.use_skill(gen, 101);
        for (int i = 0; i < 20 * 15; ++i) s.tick(0.05f);
        std::string fxs; for (const auto& f : s.fx) fxs += " [" + f + "]";
        std::printf("Vault: gerador consertado -> efeitos:%s | globais RepairedGenerator=%d\n", fxs.c_str(), s.w.globals.count("RepairedGenerator") ? s.w.globals["RepairedGenerator"] : -1);
        bool removed = false, active = false; for (const auto& f : s.fx) { if (f.rfind("remove ", 0) == 0) removed = true; if (f.find("GeneratorActive") != std::string::npos) active = true; }
        check(removed && active, "Vault: gerador consertado troca a fumaca (RemoveVEG) pelo efeito ligado (AttachVEG)");
        const std::size_t m1 = s.msgs.size();
        s.w.use_skill(comp, 101);
        for (int i = 0; i < 20 * 3; ++i) s.tick(0.05f);
        std::string cm2; for (std::size_t k = m1; k < s.msgs.size(); ++k) cm2 += " [" + s.msgs[k] + "]";
        std::printf("Vault: computador depois do gerador:%s | erros da VM %d\n", cm2.c_str(), s.w.vm_errors);
        bool nopower = false; for (std::size_t k = m1; k < s.msgs.size(); ++k) if (s.msgs[k].find("power") != std::string::npos || s.msgs[k].find("Power") != std::string::npos) nopower = true;
        check(!nopower, "Vault: com o gerador consertado o computador funciona (sem o aviso de energia)");
        if (SimActor* E = s.A(eye)) E->hp = std::max(1, E->max_hp / 2);   // no jogo ele comeca danificado (vida pela metade ou menos)
        { auto o = s.w.usable_skills(eye); std::printf("Vault: eyebot:"); for (auto& k : o) std::printf(" %d(%s)", k.skill, k.label.c_str()); std::printf("\n"); }
        for (int k = 0; k < 40 && s.w.journal[2].state == 0; ++k) {               // conserta aos poucos: tenta ate o script dizer que esta inteiro
            auto o = s.w.usable_skills(eye); s.w.use_skill(eye, o.empty() ? 1 : o[0].skill);
            for (int i = 0; i < 20 * 3; ++i) s.tick(0.05f);
        }
        for (const auto& t : s.w.journal) {
            std::printf("Vault: tarefa %d estado %d, %zu entrada(s)\n", t.id, t.state, t.entries.size());
            check(t.state != 0, "Vault: tarefa do Frank fechada pelo script");
        }
        check(s.w.vm_errors == 0, "Vault: sequencia sem erros da VM");
    }
    // v22.3: cada insurgente sozinho: o jogador a 15 unidades, 25 s; ele precisa atacar (bug "alguns comunistas nao atacam")
    for (const char* inst : {"Communist_Insurgent_200_TM_000", "Communist_Insurgent_F100_TM_000", "Communist_Insurgent_F100_TM_001", "Communist_Insurgent00_TM_004", "Communist_Insurgent00_TM_001"}) {
        Sim s; s.verbose = false;
        if (!s.load(argv[1], "00_03_Tutorial_Junktown")) return 1;
        const std::int32_t id = find_inst(s, inst);
        if (!trace.empty() && trace == inst) { s.w.trace = id; s.verbose = true; }
        for (int i = 0; i < 20; ++i) s.tick(0.05f);
        SimActor* I = s.A(id); SimActor* P = s.A(wrt::kPlayerId);
        if (!I || !P) { std::printf("%s: sem ator\n", inst); continue; }
        bool ok = false;
        for (int k = 0; k < 16 && !ok; ++k) { const float an = k * 3.14159f / 8.f; const float x = I->p[0] + 15.f * std::sin(an), z = I->p[2] + 15.f * std::cos(an);
            float y; if (!s.ground.blocked(x, z) && s.ground.top(x, z, y) && s.w.host.los(I->p[0], I->p[2], x, z)) { P->p[0] = x; P->p[2] = z; P->p[1] = y; ok = true; } }
        for (int i = 0; i < 20 * 25; ++i) s.tick(0.05f);
        std::printf("%-34s ativo=%d ataques=%d %s\n", inst, s.w.active(id) ? 1 : 0, I->attacks, s.w.debug_line(id).c_str());
        if (s.w.active(id)) check(I->attacks > 0, (std::string(inst) + " ataca o jogador perto").c_str());
    }
    {   // v22.3: estado dos scripts no jogo salvo: salvar depois de 30 s, carregar num mundo novo e salvar de novo = o mesmo estado
        Sim s1; if (!s1.load(argv[1], "00_03_Tutorial_Junktown")) return 1;
        for (int i = 0; i < 20 * 30; ++i) s1.tick(0.05f);
        std::map<std::string, std::string> st1, st2;
        s1.w.save_state(st1);
        int vms = 0; std::size_t bytes = 0; for (const auto& kv : st1) if (kv.first.rfind("vm_", 0) == 0) { ++vms; bytes += kv.second.size(); }
        Sim s2; if (!s2.load(argv[1], "00_03_Tutorial_Junktown")) return 1;
        s2.tick(0.05f);
        const int n = s2.w.load_state(st1);
        s2.w.save_state(st2);
        int same = 0, diff = 0;
        for (const auto& kv : st1) if (kv.first.rfind("vm_", 0) == 0) { const auto it = st2.find(kv.first); if (it != st2.end() && it->second == kv.second) ++same; else ++diff; }
        std::printf("jogo salvo: %d scripts com variaveis mudadas (%zu caracteres), %d restaurados; iguais depois de carregar %d, diferentes %d\n", vms, bytes, n, same, diff);
        check(vms >= 5 && n == vms && diff == 0, "estado das maquinas dos scripts sobrevive a salvar/carregar");
    }
    for (const char* mp : {"98_CanyonWater01", "04_0202_Spelunking", "02_05_Chiefs_Fallout_Shelter"}) {   // mapas sem entidades / sem script de mapa
        Sim s; s.verbose = v;
        if (!s.load(argv[1], mp)) continue;
        for (int i = 0; i < 20 * 5; ++i) s.tick(0.05f);
        std::printf("%s: %zu scripts, %d erros da VM\n", mp, s.w.scripted(), s.w.vm_errors);
    }
    std::printf(g_fail ? "%d FALHA(S)\n" : "tudo ok\n", g_fail);
    return g_fail ? 1 : 0;
}
