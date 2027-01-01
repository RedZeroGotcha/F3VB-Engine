// v22.2: MUNDO DOS SCRIPTS (runtime dos .amx das entidades, do mapa e das zonas de gatilho), sem OpenGL nem Windows.
//
// Por que existe: na demo quase todo comportamento mora nos scripts compilados (Pawn/Small) e NAO no F3.exe:
//   - o Armstrong segue o jogador: CaptainArmstrong.amx, StateDefault -> FollowInFormation(Protagonist, 120 graus, 7.0) -> A_MoveToPosition;
//   - os insurgentes atacam: OnCreate poe o time deles em atitude 3 (inimigo) com o time 1; UpdateEntityLists (FindObjects 30 unidades,
//     CanDetect = distancia/linha de visao/angulo de visao/percepcao x Sneak) -> SetAIState(6) -> State_Com_Stupid -> A_Attack;
//   - as portas: OnOpen/OnClose devolvem 1 = pode, 0 = trancada; o console da Mesa toca A_PlayAnim na porta do Vault.
// Isso foi LIDO nos proprios .amx com a informacao de depuracao que eles trazem (nomes de funcoes/variaveis, linhas do fonte:
// tools/py/f3vb/amxnames.py) e conferido com o open-vanburen (MIT, docs/GAME_DATA_FINDINGS.md "Script runtime", src/game/world.cpp),
// cuja tabela de natives e regras de acoes/mensagens/percepcao foram ADAPTADAS aqui (creditos em docs/LICENCAS_E_DIREITOS.md).
//
// Divisao de trabalho: o mundo guarda o estado dos scripts (times, esquadroes, atitudes, valores, filas de acoes, mensagens,
// globais, diario, listas do FindObjects) e roda as publics; o JOGO (host) e dono das posicoes, da vida, do caminho (A*),
// das animacoes e do combate em tempo real, e responde pelos callbacks de WorldHost.
//
// Ids que os scripts enxergam: entidade do mapa i -> 10000 + i; jogador (Protagonist) -> 20000; script do mapa -> 30000;
// zonas de gatilho (tipo 1) -> 30001 + k.  Angulos em graus inteiros (0 = +Z, cresce para +X), distancias em unidades do mapa.
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "f3map.h"
#include "script_world.h"

namespace f3v::wrt {

constexpr std::int32_t kEntBase = 10000, kPlayerId = 20000, kMapScriptId = 30000, kZoneBase = 30001;

enum class Kind { Player, Critter, Door, Container, Usable, Item, Prop, Zone, MapScript };

struct Action {
    enum Type { Wait, MoveToPos, MoveToEnt, Wander, PlayAnim, Attack, JustAttack, Speech, Kill, Send } type = Wait;
    float x = 0, z = 0, x2 = 0, z2 = 0;
    std::int32_t target = 0, run = 0, a = 0, b = 0;
    float seconds = 0;
    std::uint32_t seq = 0;                 // v23.2: ordem de criacao (ClearActions nao apaga as da mesma chamada de script)
};

struct JournalTask { std::int32_t id = 0, state = 0; std::vector<std::int32_t> entries; };

struct Ent {
    std::int32_t id = 0;
    Kind kind = Kind::Prop;
    int map_idx = -1;
    std::string instance, display, script_name, prototype;
    std::unique_ptr<ScriptInstance> si;
    int team = 0, squad = 0, team_rank = 0, squad_rank = 0, race = 0, gender = 0;
    int special[7] = {5, 5, 5, 5, 5, 5, 5};
    std::unordered_map<std::int32_t, std::int32_t> values;
    std::deque<Action> queue; Action cur; bool has_cur = false; float action_t = 0, move_t = 0;
    bool started = false;                 // a acao atual ja comecou no host (andar/atacar)
    bool active = true, destroyed = false, perceives = false, locked = false, auto_opened = false;
    float auto_close_t = 0;
    double next_update = 0;
    float fallback_pos[3] = {0, 0, 0}; float fallback_yaw = 0;   // entidades sem ator (zonas, objetos parados)
    std::vector<float> zone;              // poligono x,z
    bool inside = false;
    std::vector<std::string> cargo;       // itens do container / da criatura (EEOV), sem os .veg
};

// Servicos do jogo. Todo callback e opcional (sem ele vale um padrao razoavel).
struct WorldHost {
    std::function<bool(std::int32_t id, float pos[3], float& yaw)> get;        // posicao e direcao (radianos, 0 = +Z) de quem tem ator
    std::function<void(std::int32_t id, float yaw)> set_yaw;
    std::function<bool(std::int32_t id, float x, float z, bool run)> move;     // comeca a andar ate (x,z); false = sem caminho
    std::function<bool(std::int32_t id)> moving;
    std::function<void(std::int32_t id)> stop;
    std::function<int(std::int32_t id)> hp, max_hp;
    std::function<bool(std::int32_t id)> dead;
    std::function<void(std::int32_t id, int delta, std::int32_t source)> add_hp;
    std::function<bool(float x0, float z0, float x1, float z1)> los;          // linha de visao livre?
    std::function<bool(float x, float z)> walkable;
    // ataque pedido por script: devolve 0 = em andamento, 1 = terminou (um golpe dado), -1 = nao da (alvo morto, longe sem poder andar)
    std::function<int(std::int32_t id, std::int32_t target, bool may_move, bool first)> attack;
    std::function<void(std::int32_t id)> attack_end;
    std::function<std::string(std::int32_t strref)> text;                       // texto do .stf (id 1-based) sem codigos de cor
    std::function<void(std::int32_t id, const std::string& text, float seconds, std::uint32_t rgb)> speech;   // fala flutuante
    std::function<void(std::int32_t id, const std::string& text, std::uint32_t rgb)> float_text;              // numero de dano / +HP
    std::function<void(const std::string& text)> message;                                                     // tela de mensagens
    std::function<float(std::int32_t id, std::int32_t anim, std::int32_t dir)> play_anim;
    std::function<void(std::int32_t id, const std::string& model)> set_model;   // v23.2: SetModel (barril estourado)   // devolve a duracao (s); portas: dir 0/-1 = abrir, 1 = fechar
    std::function<void(std::int32_t id, bool open)> door;
    std::function<bool(std::int32_t id)> door_open;
    std::function<void(std::int32_t npc)> start_dialogue;
    std::function<bool()> in_dialogue;
    std::function<int(std::int32_t id, const std::string& wav)> sound;          // v23: AttachSound(entidade, "x.psf"/"x.wav") -> id do som
    std::function<void(std::int32_t sound_id)> remove_sound;                    // v23: RemoveSound(id)
    std::function<void(const std::string& name, bool active)> map_sound;        // v23: MapSoundSetActive(mapa, "<instancia EMSD>", 0/1)
    std::function<void(const std::string& name, bool active)> map_effect;        // v22.3: MapEffectSetActive (efeito EMEF pelo nome)
    std::function<int(std::int32_t id, const std::string& veg)> attach_veg;     // v22.3: AttachVEG(entidade, "arquivo.veg") -> id do efeito
    std::function<void(std::int32_t fx)> remove_veg;
    std::function<int(std::int32_t id, const std::string& veg)> veg_id;         // v22.3: GetVEGID(entidade, "arquivo.veg")
    std::function<void(std::int32_t id, bool active)> active_changed;          // DeactivateEntity/DestroyEntity: esconder
    std::function<int(std::int32_t id, int skill)> skill;
    std::function<void(std::vector<std::array<float, 2>>& xz)> others;      // v24.3 rede: onde estao os outros jogadores (as zonas valem para o grupo)
    std::function<void(std::int32_t attacker, std::int32_t target)> missed; // v24.3 rede: golpe errado de quem nao roda o mundo
    std::function<bool(float x, float z)> under_fog;
    std::function<void(const std::string& line)> log;
    std::function<bool(std::int32_t id, const std::string& item)> has_item;
    std::function<bool(std::int32_t id, const std::string& item)> item_equipped;   // v23.5: IsItemEquipped (Player.amx: o kit na MAO)
};

class World {
public:
    WorldHost host;
    std::map<std::string, std::int32_t> globals;          // GetGlobal/SetGlobal pelo NOME (padroes do Scripts/globals.ini)
    std::vector<JournalTask> journal;
    std::map<std::string, bool> map_sounds;                // v23: MapSoundSetActive: instancia de som do mapa -> ligada (vai no jogo salvo)
    std::map<std::string, bool> map_effects;               // MapEffectSetActive: grupo de efeitos do mapa -> ligado (poeira do Junktown...)                      // OpenTask/AddEntry/CloseTask (Pip-Boy)
    int time_ms = 0;
    int vm_errors = 0;
    bool frozen = false;                                   // v24.3 rede: cliente: quem hospeda roda os scripts; aqui nada reage
    std::uint32_t action_seq_ = 1, call_seq0_ = 0; int call_depth_ = 0;   // v23.2: ver ClearActions
    std::int32_t trace = 0;                                // depuracao: imprime (host.log) as natives que esta entidade chama
    std::map<std::string, int> unknown_natives;            // natives que nenhum codigo tratou (relatorio)
    std::map<std::string, int> native_calls;               // contagem por native (relatorio)

    // Monta as entidades do mapa (prototipos ja lidos pelo jogo: time/raca/genero/SPECIAL por entidade) e carrega os scripts.
    struct Proto { int team = 0, race = 0, gender = 0; int special[7] = {5, 5, 5, 5, 5, 5, 5}; bool critter = false; Kind kind = Kind::Prop; bool locked = false; };
    using ScriptReader = std::function<bool(const std::string& stem, std::vector<std::uint8_t>& out)>;
    void load(const MapData& map, const std::string& map_stem, const std::vector<Proto>& protos, const ScriptReader& read);
    void start();                                           // OnCreate de todos (depois do host pronto)
    void load_globals(const std::string& ini_text);         // Scripts/globals.ini e locals.ini: "nome=valor ;comentario" 
    void update(float dt);
    void clear();

    Ent* find(std::int32_t id);
    Ent* by_map(int idx) { return idx >= 0 && idx < static_cast<int>(by_map_.size()) ? by_map_[static_cast<std::size_t>(idx)] : nullptr; }
    static std::int32_t id_of_map(int idx) { return kEntBase + idx; }
    std::size_t scripted() const;
    const std::vector<std::unique_ptr<Ent>>& ents() const { return ents_; }
    // v22.3: estado dos scripts no jogo salvo. Para cada entidade com script: as variaveis globais/static do .amx que MUDARAM desde o
    // inicio ("vm_<id>" = "deslocamento:hex;..."), e as marcas do mundo ("ent_<id>" = ativo,destruido,trancado,time,dentro,valores).
    void save_state(std::map<std::string, std::string>& out) const;
    int load_state(const std::map<std::string, std::string>& in);          // devolve quantas entidades restaurou

    // chama uma public; false se nao ha script/public ou deu erro
    bool call(std::int32_t id, const std::string& fn, const std::vector<std::int32_t>& args, std::int32_t& ret);
    bool has_public(std::int32_t id, const std::string& fn);
    // o jogo avisa: ataque (para OnAttacked de quem esta perto), dano antes de tirar a vida (OnDamage), morte (OnDeath)
    void notify_attack(std::int32_t attacker, std::int32_t target, bool hit, int dmg);
    void notify_damage(std::int32_t target, std::int32_t source, int amount);
    void notify_death(std::int32_t id);
    void send(std::int32_t to, std::int32_t from, std::int32_t msg, const std::vector<std::int32_t>& args = {});

    int attitude(int team_a, int team_b) const;             // 0 neutro, 1 aliado, 2 desconfiado, 3 inimigo
    bool enemies(std::int32_t a, std::int32_t b);
    bool player_scripted();                                 // um script move o jogador (console do Vault)
    bool locked(std::int32_t id) { Ent* e = find(id); return e && e->locked; }
    void set_locked(std::int32_t id, bool v) { if (Ent* e = find(id)) e->locked = v; }
    bool active(std::int32_t id) { Ent* e = find(id); return !e || (e->active && !e->destroyed); }
    // pericias pelo script da entidade (como no open-vanburen): GetUsableSkills(&lista) enche ate 13 pares (texto do menu, pericia);
    // UseSkill(entidade, pericia) manda a si mesmo a mensagem 2, que a engine entrega como 3 ("Callback_UseSkill": teste, UnlockDoor, texto)
    struct SkillOption { std::int32_t skill = 0, strref = 0; std::string label; };
    std::vector<SkillOption> usable_skills(std::int32_t id);
    bool use_skill(std::int32_t id, std::int32_t skill);
    bool player_has_script() const;                         // v23.5: o Player.amx da demo esta ligado ao jogador (so OnMessage)
    int ai_state(std::int32_t id);                          // variavel myState do HFSM (para o log), -1 se nao ha
    void bind_dialog(ScriptInstance& si, std::int32_t npc); // globais e natives do mundo no script de dialogo (.sma)
    std::string debug_line(std::int32_t id);

private:
    std::vector<std::unique_ptr<Ent>> ents_;
    std::vector<Ent*> by_map_;
    std::unordered_map<std::int32_t, Ent*> by_id_;
    const MapData* map_ = nullptr;
    std::string map_stem_;
    struct Msg { std::int32_t to, from, id; std::vector<std::int32_t> args; };
    std::deque<Msg> msgs_;
    std::vector<std::int32_t> cur_args_;
    std::map<std::pair<int, int>, int> team_att_, squad_att_;
    std::map<std::int32_t, std::vector<std::int32_t>> lists_;
    int next_team_ = 100, next_squad_ = 100, next_list_ = 1, next_sound_ = 1;
    float percept_t_ = 0;
    std::uint32_t rng_ = 12345u;
    std::int32_t rnd(std::int32_t lo, std::int32_t hi);

    bool native(Ent* self, const std::string& n, const std::vector<std::int32_t>& a, f3vb::amx::Machine& m, std::int32_t& ret);
    void attach(Ent& e, const std::string& stem, const ScriptReader& read);
    bool pos(const Ent& e, float p[3], float& yaw);
    bool pos(std::int32_t id, float p[3]) { float y; Ent* e = find(id); return e && pos(*e, p, y); }
    void step(Ent& e, float dt);
    void begin(Ent& e);
    void finish(Ent& e);
    void deliver();
    void zones();
    void doors(float dt);
};

}  // namespace f3v::wrt
