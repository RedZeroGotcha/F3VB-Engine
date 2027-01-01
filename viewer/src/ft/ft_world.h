// v24: mundo jogavel do Fallout Tactics (codigo NOSSO, tempo real). Sem janela e sem GL: o jogo, o autoteste e o test_ft_world usam o mesmo.
// Unidades = unidades do mapa do jogo (ladrilho de piso = 6 x 1 x 6; pessoa = 3 x 9 x 3; posicao da entidade x 4). y = altura.
// Do jogo (lido dos arquivos): mapa, entidades, HP, AP, S.P.E.C.I.A.L., armas (dano, pente, modos, alcance, multiplicador), municao,
// armaduras (DT/DR), pontos de patrulha, velocidade de andar/correr (deslocamento por quadro das animacoes), sons.
// v24.1: pericias, chance de acerto, AP e posturas medidos no jogo original rodando (docs/specs/fallout_tactics.md); times e IA vem dos arquivos.
// HIPOTESE (marcado no docs/TACTICS.md): campo de visao, curva fina da distancia, como as tabelas de IA se combinam.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "ft_data.h"
#include "ft_perks.h"
#include "ft_rules.h"
#include "ft_match.h"
#include "ft_script.h"

namespace ft {

struct V3 { float x = 0, y = 0, z = 0; };
enum class Stance { Stand = 0, Crouch = 1, Prone = 2 };
enum class DmgKind { Normal = 0, Energy, Fire, Plasma, Electric, Explode, Gas };
enum Special { SP_NONE = 0, SP_KNOCK, SP_STUN, SP_POISON, SP_RAD };      // "Damage Special Type" dos arquivos
int special_id(const std::string& n); DmgKind kind_id(const std::string& n); struct Item; void load_ammo(Item& w, const Item& ammo);
void variant_mult(const std::string& name, float& damage, float& armour);   // municao: tabela do BOS.exe (dano, armadura do alvo)
// ---- v24.3: drogas, bebidas e comida (ft_effects.cpp). Tudo sai do .ent: 3 fases + abstinencia, cada uma com atributos e um efeito na hora
using Attribs = std::vector<std::pair<int, int>>;                       // numero do atributo na ficha binaria (0-6 S.P.E.C.I.A.L., 18 vida, 20 AP, 21 radiacao, 22 veneno, 23 AC, 24 critico, 26-31 DT, 32-37 DR, 39 cura, 40 mao, 41 dano, 44+ pericias)
Attribs read_attribs(const Esh& e);
struct Chem {
    struct Stage { bool on = true, temp = true; float secs = 0; Attribs at; int hp = 0, rad = 0, poison = 0; } st[4];      // [3] = abstinencia
    int vmin = 0, vmax = 0, overdose = 0, addict = 0; bool to_poison = false, to_rad = false, food = false, booze = false; std::string key, ent;
};

struct WMode {
    std::string name, anim, impact, light, fx;                         // "single"/"burst"/..., "Burst"/"Slash"/..., som do impacto
    float range = 0, mult = 1; int ammo = 0, ap = 4, skill = SK_SMALL; std::string rclass;
    bool ranged = false, burst = false, thrown = false, projectile = false, cone = false;
};
struct Weapon {
    std::string key, title, cls, ammo_type, sound, sprite;         // cls = "Rifle", "SMG", "Pistol", "Unarmed"...
    int clip = 0, dmin = 1, dmax = 2, price = 0; float weight = 0;
    DmgKind kind = DmgKind::Normal; int special = SP_NONE, need_st = 0; std::string variant, bolt; float blast = 0;      // v24.3: efeito extra, forca pedida, tipo da municao de fabrica, raio da explosao
    std::vector<WMode> modes;
};
struct Item {
    enum Kind { WEAPON, AMMO, ARMOUR, HEAL, MISC, CHEM, BOOK, TRAP, TRIGGER, TOOL, GEIGER } kind = MISC;
    std::shared_ptr<const Chem> chem; int skill = -1, plus = 0;     // skill/plus: livro, gazua e kit (a pericia e o bonus)
    std::string variant; int akind = -1, special = 0;              // municao: tipo, dano e efeito; na arma, os da municao que esta no pente
    int trap = -1; float radius = 0; int dmin = 0, dmax = 0; DmgKind dkind = DmgKind::Explode;      // armadilha: 0 pressao, 1 tempo, 2 controle, 3 armadilha de item
    std::string body;                                              // armadura: "leather", "metal"... = o corpo que o personagem veste; arma: o .ent da municao que esta no pente
    std::string key, title, sprite, ammo_type, tag, ent;           // tag: nome usado pelos gatilhos e chaves; ent: o modelo (.ent), para salvar
    std::shared_ptr<const Weapon> w;
    int count = 1, loaded = 0;                                     // loaded: balas no pente (arma)
    int ac = 0, dt[6] = {0}, dr[6] = {0}, gas_dt = 0, gas_dr = 0, sneak = 0;      // armadura
    int heal_min = 0, heal_max = 0, price = 0; float weight = 0;
};

struct Nav;                                                        // colunas de colisao e nos do caminho (ft_world.cpp)

struct Actor {
    int id = 0, slot = 0, team = 0, group = -1;                    // group = Player Index do mapa (1 = a pessoa)
    bool recruiter = false, keeper = false;                        // recrutador e intendente dos bunkers
    std::string tag, say_random, say_click, nature, tactic, ent, saying; float say_t = 0, say_left = 0;
    bool born_dead = false, off = false, angry = false, always_friend = false, sleeping = false, use_cover = true, dirty = false;
    int kills = 0, killer = -1, level = 1, move_prio = 5, sentry = 0; float xp_total = 0; int points = 0;
    bool sheet = false;                                            // tem a ficha binaria: AP sai dos atributos
    Build build; Derived dv; int perks_due = 0, age = 25; bool female = false; void refresh();      // v24.2: tracos e habilidades; refresh() refaz pericias, AP e o resto da ficha
    int armour_class() const; bool sneak = false; int aimloc = 0; bool aimed = false; std::uint8_t crip = 0;
    // ---- v24.3: estado do corpo
    int rad = 0, poison = 0, overdose = 0, rad_level = 0, mod[7] = {0}, mod_hp = 0; Attribs mods; float poison_t = 0, body_t = 0, ko = 0, stun = 0, clock = -1;
    struct Dose { std::shared_ptr<const Chem> c; int stage = 0; float left = 0; }; std::vector<Dose> doses; struct Habit { std::shared_ptr<const Chem> c; float left = 0; bool on = false; }; std::vector<Habit> habits;
    bool overwatch = false; int base_stat(int i) const { return special[i] - mod[i]; }      // aimloc: tiro mirado (1 tronco .. 8 perna direita); crip: 1 braco dir., 2 braco esq., 4 perna esq., 8 perna dir., 16 cego
    std::string hand2, face;                      // v24.2: retrato escolhido na criacao (vazio = o do personagem)
    Skills sk; int skill_of(const std::string& n) const { return sk.by_name(n); }
    bool vehicle = false; int riding = -1; std::vector<int> riders; int seats = 0; float vmax = 0, vspeed = 0, vyaw = 0, vturn = 3;   // veiculo: quem vai dentro anda junto e nao aparece
    int side = -1; V3 net_p; bool net_new = true; float walk_x = 0, walk_z = 0, walk_t = 0; bool walk_run = false;      // v24.3 rede: de quem e (id do jogador), posicao que chegou, andar por direcao
    std::string rig; float vmax0 = 0, dust_t = 0, engine_t = 0, tyaw = 0; Sprite* turret_spr = nullptr; bool alive_at(float sp) const { return vspeed > sp; }      // v24.3: som do motor, poeira, torre do tanque
    float cover_t = 0; int tb_left = 0; bool tb_done = false;      // turnos
    std::string key, title, race, sprite_name;
    Sprite* spr = nullptr;
    float skin[5] = {0}, hair[5] = {0}, tcol[5] = {0}; bool has_skin = false, has_hair = false, has_tcol = false;
    V3 p; float yaw = 0; int dir = 5;
    float bx = 3, by = 9, bz = 3;
    int hp = 30, hp_max = 30; float ap = 8, ap_max = 8; int special[7] = {5, 5, 5, 5, 5, 5, 5}; int xp = 0;
    Stance stance = Stance::Stand, want = Stance::Stand;
    std::vector<Item> inv; int hand = -1, armour = -1, skill_use = -1; Item fists; int mode = 0;
    bool dead = false, turret = false, player = false, hostile = false, neutral = false, npc = true, fallen = false;
    // ordem atual
    enum Ord { IDLE, MOVE, ATTACK, PICK, USE, RELOAD, HEAL, BOARD } ord = IDLE;
    std::vector<V3> path; std::size_t step = 0; bool run = false; int target = -1; int obj = -1; float repath = 0, wait = 0, squeeze = 0; int stuck = 0;
    // animacao
    const Seq* seq = nullptr; int fi = 0; float ft = 0, speed = 1; std::uint8_t seq_n = 0; int frame = 0; bool loop = true, busy = false, done = false; std::string seq_name, body; 
    bool fire_pending = false; V3 aim; int shots = 0; float shot_t = 0;
    // IA
    float think = 0, alert = 0, see_t = 0; V3 home, last_seen; int foe = -1; std::vector<V3> patrol; std::size_t wp = 0; int aggression = 3, mobility = 3; bool coward = false;
    float hurt_t = -9, step_t = 0;
};
struct Object {                                                    // porta, bau, item no chao, barril, luz, cenario
    enum Kind { DOOR, CONTAINER, PICKUP, BREAKABLE, SCENERY, LIGHT, SWITCH, CORPSE, TRAP, SPAWNFX, RADZONE, DEATHTRAP, FLAG } kind = SCENERY;
    std::string tag; bool on = false, alarm = false, science = false, hidden = false, auto_close = false, sensor = false; int unlock = 0, group = -1; float open_t = 0, delay = 0; std::string fx_sprite, fx_wav;
    bool relight = false; void dirty_light() { relight = true; }
    int steal = -1;                                                  // janela de roubo: de quem sao estes itens
    bool state() const { return kind == DOOR ? open : kind == CONTAINER ? open : kind == BREAKABLE ? !broken && on : on; }   // "script state" dos gatilhos
    int slot = 0; std::string key, title, sprite_name, sound; Sprite* spr = nullptr;
    V3 p; int dir = 0; float bx = 1, by = 1, bz = 1;
    bool open = false, locked = false, broken = false, gone = false, solid = false; int hp = 0; std::string look;
    std::vector<Item> items;
    const Seq* seq = nullptr; int fi = 0, frame = 0; float ft = 0; bool anim = false; std::string after;
    float radius = 0; float rgb[3] = {1, 1, 1}; bool night = false;                  // luz
    int trap = 0, owner = -1; float fuse = -1; DmgKind dkind = DmgKind::Explode; int special = 0;      // mina: 0 pressao, 1 tempo, 2 controle, 3 armadilha de item
    float blast_r = 0; int blast_min = 0, blast_max = 0;                              // barril que explode
};
struct Shot { V3 p, d; float left = 0, speed = 0; int owner = -1; int dmg_min = 0, dmg_max = 0; DmgKind kind = DmgKind::Normal; std::string sprite, impact; bool explode = false; float life = 0; float dmul = 1, amul = 1, blast = 18; int special = 0; std::string boom; int sure = -1; bool sent = false; };
struct Fx { V3 p; Sprite* spr = nullptr; const Seq* seq = nullptr; int fi = 0, frame = 0, dir = 0; float ft = 0; bool flat = false, hold = false; float ttl = 0; bool sent = false; };
struct FloatText { V3 p; std::string t; std::uint32_t rgb = 0xFFFFFF; float age = 0; bool sent = false; };
struct SoundEv { std::string name; V3 p; float vol = 1; bool ui = false; };

class World {
public:
    explicit World(Files& f);
    ~World();
    // arena: mapa sem inimigos (multijogador) ganha inimigos de teste nos pontos de nascer
    struct Options { std::string mission; int arena_enemies = 0; std::string arena_kind = "raiders"; unsigned seed = 1; std::string player_sprite = "sprites/characters/LeatherMale.spr"; bool peaceful = false; struct Foe { std::string ent; int level = 1; }; std::vector<Foe> band; bool band_friend = false; struct Car { std::string ent, key; int hp = 0; }; std::vector<Car> cars;      // v24.2: encontro do mapa-mundi
        const MatchRules* match = nullptr; std::vector<Side> sides; int me = 0; bool authority = true;      // v24.3: partida em rede
        bool story = true; std::vector<Actor> squad; int leader = 0; bool test_kit = true; };   // squad: quem vem da campanha; test_kit: o arsenal das cenas de teste
    bool load(const Options& o, std::string& err, const std::function<void(const char*)>& step = nullptr);
    void update(float dt);

    // ordens do jogador (e da IA)
    bool order_move(int a, V3 to, bool run); bool can_reach(int a, V3 to) const { std::vector<V3> p; const Actor& A = actors[static_cast<std::size_t>(a)]; if (!find_path(A, to, p, false)) return std::fabs(A.p.x - to.x) + std::fabs(A.p.z - to.z) < 8; return p.empty() || std::fabs(p.back().x - to.x) + std::fabs(p.back().z - to.z) < 10; }      // o caminho vai ate o ponto MAIS PERTO: aqui so vale se chega mesmo
    void order_attack(int a, int target);
    void order_attack_point(int a, V3 to);
    void order_use(int a, int obj);
    void order_stop(int a);
    void walk_dir(int a, float dx, float dz, bool run, float dt);   // W A S D / controle / toque: anda direto, desliza nas paredes
    void set_stance(int a, Stance s);
    bool reload(int a);
    void next_mode(int a);
    void next_weapon(int a, int dirn);
    bool equip(int a, int item);
    bool drop(int a, int item);
    bool heal(int a);
    bool heal_other(int a, int target);                             // pericia First Aid + kit (o kit gasta um uso)
    // ---- v24.3 (ft_effects.cpp)
    bool use_item(int a, int item, int target = -1);                // droga, comida, livro, kit, armadilha, detonador, contador Geiger
    void add_poison(Actor& a, float n); void add_rad(Actor& a, float n); void add_overdose(Actor& a, int n); void rebuild(Actor& a);
    void tick_body(Actor& a, float dt); void pass_time(Actor& a, float secs); void body_end(Actor& a, const std::string& log_key);
    bool take_chem(Actor& a, const std::shared_ptr<const Chem>& c); std::string lg(const std::string& key, const std::string& user = "", const std::string& thing = "", int amount = 0) const;
    static std::string status(const Actor& a); void set_status(Actor& a, const std::string& s); std::vector<std::string> conditions(const Actor& a) const;
    bool lay_trap(int a, int item); void detonate(int a); void blow(std::size_t obj); void tick_hazards(float dt);
    void knock(Actor& t, float secs); void special_hit(Actor& t, int special, int dmg, int by); bool multiplayer = false;
    int need_strength(const Actor& a) const; float ammo_dmg(const Actor& a) const; float ammo_arm(const Actor& a) const; int hit_special(const Actor& a) const; DmgKind hit_kind(const Actor& a) const;
    int ap_cost(const Actor& a, int cost) const { return std::min(cost, std::max(1, static_cast<int>(a.ap_max))); }
    bool take(int a, int obj, int item, int n = 0);                            // do bau/corpo para o personagem; item -1 = tudo
    bool put(int a, int obj, int item, int n = 0);

    // consultas
    const Weapon& weapon(const Actor& a) const;
    const Item& hand(const Actor& a) const;
    const WMode& mode(const Actor& a) const;
    int attack_ap(const Actor& a, const WMode& m) const { return std::max(1, m.ap + (a.aimed && !m.burst ? 1 : 0) - (m.ranged || m.thrown ? a.dv.shot_ap : a.dv.melee_ap) - (m.burst && a.stance == Stance::Stand && a.build.rank(PK_STEADYARM) ? 1 : 0)); }   // com Fast Shot e as habilidades
    int attack_ap(const Actor& a) const { return attack_ap(a, mode(a)); }
    float hit_chance(const Actor& a, const Actor& t) const;         // 0..1
    bool ground(float x, float z, float near_y, float& y) const;    // altura do piso mais perto de near_y
    bool walkable(V3 p, float& y, int tall = 8) const;
    bool night = false; float darkness(V3 p) const; float throw_range(const Actor& a, const WMode& m) const; bool goggles(const Actor& a) const; void loud(Actor& a);      // v24.3: escuro (0..1) e alcance de arremesso
    bool sees(const Actor& a, V3 b, float bh) const; V3 aim_point(const Actor& a, const Actor& t) const;
    bool ray(V3 a, V3 b, V3& hit) const;                            // true = bateu em parede; hit = onde
    bool roof_over(V3 p, float& roof_y) const;                      // tem telhado/andar em cima?
    int enemies_left() const;
    // ---- v24.1: historia, esquadrao e turnos (ft_squad.cpp, ft_ai.cpp)
    std::vector<int> squad;                                         // quem a pessoa comanda, na ordem das fichas; player = o que esta selecionado
    Script script; std::unique_ptr<Director> dir; CampaignState own; CampaignState* camp = nullptr;
    int align(int a, int b) const { return a >= 0 && b >= 0 && a < static_cast<int>(script.align.size()) && b < static_cast<int>(script.align.size()) ? script.align[static_cast<std::size_t>(a)][static_cast<std::size_t>(b)] : 0; }
    bool enemies(const Actor& a, const Actor& b) const;
    void refresh_sides();
    float random(float a, float b) { return rnd(a, b); }
    bool has_tag(const std::string& t) const;
    bool at_exit(V3 p) const;
    void say(int a, const std::string& t);
    void give_xp(int n);                                            // dividido pelo esquadrao, como no manual
    void group_state(int g, const std::string& st, const std::string& arg);
    void join(int a, int g);                                        // muda de grupo; 1 = entra no esquadrao
    void object_state(const std::string& tag, bool on);
    void lock(int o, bool on);
    void kill(int a, const std::string& how);
    void kill_tag(const std::string& tag, const std::string& how);
    void hand_over(const std::string& unit, const std::string& item, bool to_human);
    void order_heal(int a, int target);                             // anda ate la e usa First Aid / Doctor com o kit
    void order_skill(int a, int skill, int target, int obj);         // v24.2: Skilldex: usar a pericia em alguem ou em algo
    void load_combat_text(); std::string clean_words(const std::string& s) const; std::string phys_of(const Actor& a) const; std::string death_line(const Actor& t, const std::string& kind) const; void taunt(Actor& a, const char* what, float chance); int hit_place(const Actor& a); void wound(Actor& t, int loc, int by); void hit_log(const Actor& o, const Actor& t, int dmg, bool crit, int loc); std::string fill(const std::string& key, const Actor& o, const Actor* t, int dmg, int loc) const; bool hit_crit_ = false; int hit_loc_ = 0; float limb_speed(const Actor& a) const;      // ft_combat.cpp
    bool steal(int a, int target); bool steal_item(int a, int target, const Item& it); static void stack(std::vector<Item>& v, const Item& it); bool repair(int a, int target);
    struct Rules { int difficulty = 1, violence = 2; bool fast_turns = true; bool tough = false, clean = false; } rules;   // opcoes do original (0 facil .. 3 insano)
    void order_talk(int a, int target);                             // chega perto e conversa (gatilhos); "@npc:id" no log = recrutador, intendente...
    void order_board(int a, int vehicle);
    void leave_vehicle(int vehicle);
    int vehicle_of(int a) const { return a >= 0 ? actors[static_cast<std::size_t>(a)].riding : -1; }
    void select(int a);                                             // quem recebe as ordens
    bool use_door(int o, bool open);
    bool try_unlock(int a, int o);
    void use_switch(int a, int o);
    struct Turns { int mode = 0; bool on = false; std::vector<int> order; std::size_t at = 0; int round = 0; float t = 0, quiet = 0; } tb;   // mode: 0 continuo, 1 individual, 2 por esquadrao
    void set_turn_mode(int m); bool set_overwatch(int a);
    void dress(Actor& a);                                          // corpo conforme a armadura vestida
    void starting_kit(Actor& a);                                   // o que o recruta novo recebe (tabela do BOS.exe, por pericia marcada)
    void start_combat();
    void end_combat();
    void end_turn();                                                // do personagem da vez (individual) ou do esquadrao
    bool may_act(const Actor& a) const;
    int move_cost(const Actor& a, V3 to) const;                     // AP para andar ate la (turnos); -1 = nao chega
    static int stance_cost() { return 2; } static int stance_ap(const Actor& a) { return a.build.rank(PK_FLEXIBLE) ? 1 : 2; }                          // medido no original
    // ---- v24.3: rede (ft_net.cpp). relay: no cliente, as ordens vao para quem hospeda em vez de agir aqui
    std::unique_ptr<Match> match; int me = 0; std::function<void(const std::string&)> relay; bool puppet = false; std::map<int, std::vector<std::string>> mail;
    int enlist_side(const Actor& a, V3 at, int side, int team, int reuse); void tell_all(const std::string& s); bool human(const Actor& a) const { return a.player || a.side >= 0; }
    bool fwd(const char* c, int a, int b = 0, int k = 0, int n = 0, V3 p = {}, bool f = false); bool command(int side, const std::string& c); void puppet_update(float dt);
    struct As { World& w; int side; std::vector<int> squad; int player; std::size_t log; std::vector<std::pair<int, bool>> was; As(World& w, int side); ~As(); };      // agir em nome de outro jogador
    void set_sneak(int a, bool on); void set_aim(int a, bool on, int loc); void set_sentry(int a, int v); void put_frame(std::vector<std::uint8_t>& out, bool all); bool get_frame(const std::vector<std::uint8_t>& in); void collect_events();
    int enlist(const Actor& a, V3 at);                              // poe um recruta no mapa (bunker)
    void discharge(int a);                                          // tira do esquadrao e do mapa
    void make_recruit(const std::string& ent, Actor& a, std::string& err);   // personagem de um .ent (criacao, recrutas)
    bool item_model(const std::string& ent, Item& it) const { Entity e; if (!model(ent, e) || !item_from(e, nullptr, it)) return false; if (it.ent.empty()) it.ent = low(ent); if (it.chem && it.chem->ent.empty()) { auto c = std::make_shared<Chem>(*it.chem); c->ent = it.ent; it.chem = c; } return true; }
    float squad_dist(V3 p) const;
    std::size_t nav_nodes() const; std::vector<std::uint8_t> flood(V3 from, bool doors) const; bool flooded(const std::vector<std::uint8_t>& m, V3 p, float r) const;      // analise das missoes: aonde da para chegar a pe
    std::string snapshot() const; bool restore(const std::string& s, const std::vector<Actor>& party, std::string& err);      // v24.2: salvar no meio da missao (ft_save.cpp)

    Files& files;
    Mission mis;
    std::vector<Tile> tiles;                                        // por indice da tabela do mapa
    std::vector<Actor> actors;
    std::vector<Object> objs;
    std::vector<Shot> shots;
    std::vector<Fx> fx;
    std::vector<FloatText> texts;
    std::vector<SoundEv> sounds;                                    // o jogo toca e limpa
    std::vector<std::string> log;                                   // o jogo mostra e limpa
    std::vector<std::string> teams;
    int player = -1, hero = -1;                                     // hero: o personagem principal
    float time = 0;
    int kills = 0;
    bool god = false;                                               // testes: o jogador nao perde vida
    std::unordered_map<std::string, std::string> text;              // locale/game/*.txt
    Sprite* sprite(const std::string& name);                        // carrega e guarda; nullptr = nao tem
    std::vector<std::string> missing;                               // o que o mapa pediu e a pasta nao tem

private:
    std::vector<std::uint64_t> net_a_, net_o_, net_i_; std::vector<std::uint8_t> ev_; std::unordered_map<std::string, Item> net_items_; void tick_shows(float dt);
    std::unordered_map<std::string, std::string> combat_, phys_; std::unordered_map<std::string, std::vector<std::string>> lines_; std::vector<std::pair<std::string, std::string>> bad_; float taunt_t_ = 0; std::string death_kind_;
    struct Impl; std::size_t base_actors_ = 0, base_objs_ = 0;
    std::string title_of(const std::string& key) const;
    bool item_from(const Entity& e, const Mission* m, Item& it) const;
    std::shared_ptr<const Weapon> weapon_from(const Entity& e) const;
    bool model(const std::string& ent, Entity& e) const;
    int add_actor(const Entity& e, V3 p);
    bool add_vehicle(const Entity& e, V3 p);
    void ride(Actor& a, float dt); void rig_sound(Actor& v, const char* what, float vol = 0.8f); void wreck(Actor& v); bool ai_extra(Actor& a, int foe, float d, bool see); bool ai_calm(Actor& a, int nature);
    void tick_vehicle(Actor& a, float dt); void unstick(Actor& a, float dt);
    bool fits_big(V3 p, float r, float& y) const;
    void spawn_player(V3 p, const Options& o);
    void anim(Actor& a, const std::string& name, bool loop, bool restart = false);
    const Seq* pick_seq(const Actor& a, const std::vector<std::string>& names) const;
    void idle(Actor& a);
    void tick_anim(Actor& a, float dt);
    void tick_order(Actor& a, float dt);
    void tick_ai(Actor& a, float dt);
    void tick_squad(Actor& a, float dt);                            // sentinela dos que nao receberam ordem
    void tick_turns(float dt);
    void tick_story(float dt);
    void next_turn();
    bool take_cover(Actor& a, V3 from);
    void alarm(int o, int by);
    void load_ai_tables();
    struct Way { V3 p; int index = 0; std::vector<int> next; float pause = 0; int dir = -1; std::string action; };
    std::unordered_map<std::string, std::vector<Way>> way_;
    struct Group { std::string state, arg; int follow = -1; int retreat_zone = -1; std::string retreat, work; bool never_leave = false; int communicate = 3; }; std::vector<Group> groups_;
    std::unordered_map<std::int64_t, std::uint8_t> exit_;
    float nature_[10][10] = {}, event_[9][10] = {}, start_[10] = {}; bool ai_ok_ = false;
    void tick_shots(float dt);
    void fire(Actor& a);
    void bullet(Actor& a, const WMode& m, V3 to);
    void melee(Actor& a);
    void hurt(int t, int owner, int dmg, DmgKind k, V3 from, bool burst);
    void die(Actor& t, int dmg, DmgKind k, bool burst);
    void explode(V3 p, float r, int dmin, int dmax, int owner, DmgKind k = DmgKind::Explode, int special = 0, float dm = 1, float am = 1); float hit_arm_ = 1; int hit_sp_ = 0; bool hit_pass_ = false; std::string boom_;
    float crit_chance(const Actor& a) const; int crit_effect(Actor& a, Actor& t); void fumble(Actor& a); void blood(Actor& t, V3 from, DmgKind k, int dmg, bool burst); void push_away(int i, V3 from, float r, DmgKind k); void tick_watch(); bool drop_weapon(Actor& a);
    void break_object(Object& o, int owner);
    void face(Actor& a, V3 to);
    void sound(const std::string& n, V3 p, float vol = 1);
    std::string sound_pick(const std::string& stem);
    void step_sound(Actor& a);
    void block(Object& o, bool on);
    bool find_path(const Actor& a, V3 to, std::vector<V3>& out, bool avoid) const;   // NPCs dividem um orcamento de busca por quadro
    mutable int budget_ = 0;
    void noise(V3 p, float r, int owner);
    float rnd(float a, float b);
    std::unique_ptr<Nav> nav_;
    std::unordered_map<std::string, std::unique_ptr<Sprite>> sprites_;
    std::unordered_map<std::string, int> sound_n_;                  // "smgheavysingle" -> quantas variacoes
    std::mt19937 rng_{1};
};

const char* stance_name(Stance s);
std::vector<std::string> item_notes(const Item& it);                  // o que o item faz, em poucas linhas (mochila)
const char* loc_key(int l); int loc_penalty(int l);
int dir8(float dx, float dz);                                      // direcao da tela (0..7) de um deslocamento no mapa

}  // namespace ft
