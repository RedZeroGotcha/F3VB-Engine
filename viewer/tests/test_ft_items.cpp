// v24.3: TODOS os itens do Fallout Tactics, um por um: consumiveis, livros, armadilhas, municao, kits; veneno, radiacao, overdose, vicio, salvar.
//   test_ft_items <pasta do Tactics> [--lista]
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>

#include "../src/ft/ft_world.h"
using namespace ft;
static int bad = 0;
static void ok(bool b, const std::string& s) { std::printf("%s %s\n", b ? "[ok]  " : "[FALHA]", s.c_str()); bad += !b; }
int main(int c, char** v) {
    if (c < 2) return 2; Files f; std::string e; if (!f.open(v[1], e)) { std::puts(e.c_str()); return 1; } const bool list = c > 2 && !std::strcmp(v[2], "--lista");
    World W(f); World::Options o; o.mission = "missions/multiplayer/junkyard.mis"; if (!f.has(o.mission)) o.mission = f.list("missions/", ".mis").front(); o.story = false; if (!W.load(o, e)) { std::printf("mapa: %s\n", e.c_str()); return 1; }
    const int p = W.player; const auto A = [&]() -> Actor& { return W.actors[static_cast<std::size_t>(p)]; }; const Actor clean = [&] { Actor a = A(); a.inv.clear(); a.hand = a.armour = -1; a.stance = a.want = Stance::Stand; return a; }();
    const auto reset = [&] { A() = clean; A().ap = A().ap_max = 10; W.log.clear(); }; const auto wait = [&](float s) { for (float t = 0; t < s; t += 0.1f) { W.update(0.1f); A().ap = A().ap_max; } };
    int n = 0, works = 0, books = 0, traps = 0, ammo = 0; std::set<std::string> none;
    for (const char* d : {"entities/items/", "entities/special/", "entities/weapons/"}) for (const std::string& x : f.list(d, ".ent")) {
        Item it; if (!W.item_model(x, it)) continue; if (it.ent.empty()) it.ent = x;
        if (it.chem) {
            ++n; reset(); A().hp = std::max(1, A().hp_max / 4); A().rad = 300; A().rad_level = 2; W.rebuild(A()); A().poison = 60; A().poison_t = 99; const Actor b = A(); A().inv.push_back(it); const bool u = W.use_item(p, 0); const Actor& a = A();
            const bool ch = a.hp != b.hp || a.rad != b.rad || a.poison != b.poison || std::memcmp(a.special, b.special, sizeof a.special) || a.dv.rad != b.dv.rad || a.dv.res[0] != b.dv.res[0] || a.ap_max != b.ap_max || !a.habits.empty(); const bool nothing = !it.chem->vmax && it.chem->st[0].at.empty() && !it.chem->st[0].hp && !it.chem->st[0].rad && !it.chem->st[0].poison;
            if (u && (ch || nothing)) ++works; else ok(false, "sem efeito: " + x); if (nothing) none.insert(it.title);
            if (list) { std::printf("  %-52s", x.c_str() + 9); for (const std::string& q : item_notes(it)) std::printf(" [%s]", q.c_str()); std::puts(""); }
        } else if (it.kind == Item::BOOK) { ++books; reset(); const int was = A().sk.v[it.skill]; A().sk.extra[it.skill] = 0; A().refresh(); const int lo = A().sk.v[it.skill]; A().inv.push_back(it); if (!W.use_item(p, 0) || (A().sk.v[it.skill] <= lo && lo < 100)) ok(false, "livro " + x); (void)was; }
        else if (it.kind == Item::TRAP) { ++traps; bool done = false; for (int t = 0; t < 40 && !done; ++t) { reset(); A().sk.v[SK_TRAPS] = 120; const std::size_t k = W.objs.size(); A().inv.push_back(it); W.use_item(p, 0); done = W.objs.size() > k && !W.objs.back().gone; } if (!done) ok(false, "armadilha " + x); }
        else if (it.kind == Item::AMMO) { ++ammo; float a, b; variant_mult(it.variant, a, b); if (it.ammo_type.empty() && it.variant.empty()) ok(false, "municao " + x); }
    }
    ok(n >= 45 && works == n, "consumiveis: " + std::to_string(works) + " de " + std::to_string(n) + " agem como o arquivo manda (" + std::to_string(none.size()) + " nao tem efeito nem no original)"); for (const std::string& s : none) std::printf("       sem efeito no arquivo: %s\n", s.c_str());
    ok(books >= 5, "livros: " + std::to_string(books)); ok(traps >= 13, "armadilhas e minas colocadas: " + std::to_string(traps)); ok(ammo >= 31, "municoes: " + std::to_string(ammo));
    Item it; const auto give = [&](const char* s) { Item q; const bool r = W.item_model(s, q); q.ent = low(s); A().inv.push_back(q); return r; };
    { reset(); const int st = A().special[ST_], en = A().special[EN_], ag = A().special[AG_]; give("entities/items/drugs/buffoutChem.ent"); W.use_item(p, 0); ok(A().special[ST_] == st + 2 && A().special[EN_] == en + 3 && A().special[AG_] == std::min(10, ag + 2), "Buffout: ST +2, EN +3, AG +2");
      W.pass_time(A(), 6 * 1200 + 1); ok(A().special[ST_] == st - 2 && A().special[EN_] == en - 1, "Buffout: depois de 6 horas vira ST -2, EN -1, AG -2"); W.pass_time(A(), 18 * 1200 + 1); ok(A().special[ST_] == st || !A().habits.empty(), "Buffout: depois de 18 horas acaba (ou vira abstinencia)"); A().habits.clear(); W.rebuild(A()); ok(A().special[ST_] == st && A().special[AG_] == ag, "a ficha volta igual"); }
    { reset(); A().hp = 10; give("entities/items/drugs/superStimpack.ent"); W.use_item(p, 0); ok(A().hp == std::min(A().hp_max, 85), "Super Stimpack: +75"); const int h = A().hp; W.pass_time(A(), 601); ok(A().hp == h - 3, "Super Stimpack: -3 depois de 10 minutos"); W.pass_time(A(), 601); ok(A().hp == h - 9, "Super Stimpack: -6 no fim"); }
    { reset(); W.add_rad(A(), 500); ok(A().rad_level >= 2 && A().mod[ST_] < 0, "radiacao: 500 rads baixam a ficha (nivel " + std::to_string(A().rad_level) + ")"); give("entities/items/drugs/radawayChem.ent"); const int r = A().rad; W.use_item(p, 0); ok(A().rad == r - 35, "RadAway: -35"); W.pass_time(A(), 6 * 1200 + 5); ok(A().rad == r - 160, "RadAway: -50 e -75 nas fases seguintes"); }
    { reset(); A().build.traits = 0; W.add_poison(A(), 100); const int q = A().poison, h = A().hp; ok(q == 100 - 100 * (5 * A().special[EN_]) / 100, "veneno: a resistencia (5 x EN) corta"); wait(50); ok(A().hp < h && A().poison < q, "veneno: tira vida e vai passando"); give("entities/items/drugs/poisonAntidote.ent"); const int z = A().poison; W.use_item(p, 0); ok(A().poison <= std::max(0, z - 30), "antidoto: -30"); }
    { reset(); int k = 0; while (!A().dead && k < 30) { give("entities/items/drugs/psychoChem.ent"); A().ap = 10; W.use_item(p, static_cast<int>(A().inv.size()) - 1); ++k; } ok(A().dead && k <= 5, "overdose: " + std::to_string(k) + " Psycho seguidos matam (limite 20 x (EN + 5))"); reset(); }
    { reset(); give("entities/items/drugs/mentatsChem.ent"); give("entities/items/drugs/radxChem.ent"); W.use_item(p, 0); W.use_item(p, 0); W.add_rad(A(), 200); const Actor b = A(); const std::string s = World::status(A()); Actor c2 = clean; W.set_status(c2, s); bool same = c2.rad == b.rad && c2.doses.size() == b.doses.size() && c2.dv.rad == b.dv.rad; for (int i = 0; i < 7; ++i) same &= c2.special[i] == b.special[i]; ok(same, "o estado do corpo salva e volta igual"); }
    { reset(); give("entities/weapons/Pistols/berettaPistol.ent"); W.equip(p, 0); const std::string t = A().inv[0].w->ammo_type; int first = -1; for (const std::string& x : f.list("entities/items/ammo/", ".ent")) { Item q; if (W.item_model(x, q) && q.ammo_type == t) { q.ent = x; q.count = 50; A().inv.push_back(q); if (first < 0) first = static_cast<int>(A().inv.size()) - 1; } }
      const int last = static_cast<int>(A().inv.size()) - 1; ok(last > first, "duas municoes para a mesma arma"); A().inv[0].loaded = 0; W.equip(p, last); ok(A().inv[0].body == A().inv[static_cast<std::size_t>(last)].ent && A().inv[0].loaded > 0, "escolher a municao na mochila poe ela no pente (" + A().inv[0].variant + ")"); const int have = A().inv[static_cast<std::size_t>(last)].count; A().busy = false; W.equip(p, first); ok(A().inv[0].body == A().inv[static_cast<std::size_t>(first)].ent && A().inv[static_cast<std::size_t>(last)].count > have, "trocar devolve a de antes para a mochila"); }
    { for (int t = 0; t < 30; ++t) { reset(); A().sk.v[SK_TRAPS] = 200; give("entities/weapons/traps/remoteTrap.ent"); give("entities/weapons/traps/detonator.ent"); const std::size_t k = W.objs.size(); W.use_item(p, 0); if (W.objs.size() > k && !W.objs.back().gone) break; } const std::size_t k = W.objs.size() - 1; A().busy = false; A().p.x += 40; W.god = true; W.use_item(p, 0); ok(W.objs[k].gone, "detonador explode a mina de controle remoto"); W.god = false; }
    { reset(); int ch = 0; std::vector<int> pc = perk_choices(Build{}, A().special, A().sk, 30, "Human"); ch = static_cast<int>(pc.size()); bool only = true; for (int q : pc) only &= !*perk_def(q).only_race; ok(ch > 20 && only, "habilidades: " + std::to_string(ch) + " possiveis para um humano de nivel 30, nenhuma de outra raca"); }
    std::printf("%s\n", bad ? (std::to_string(bad) + " FALHA(S)").c_str() : "tudo ok"); return bad ? 1 : 0;
}
