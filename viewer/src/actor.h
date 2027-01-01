// v20: "atores": entidades do mapa com modelo 3D (personagens, criaturas, o vagao do menu, itens no chao), montados DIRETO da
// demo (prototipo .CRT/.USE/... -> B3D + esqueleto GR2 + animacao GR2), animados e com skinning na CPU. Portavel (sem OpenGL):
// o desenho fica em actor_gl.cpp. Regras medidas na demo (docs/JOGO.md, secao "Personagens"):
//   - Humano = corpo base (HumMNor, HumMStr...; regioes Chest/Waist/UpperArms/ForeArms/Hands/Legs/Shins/Feet/Head) + partes
//     "<base>_<Parte>" (HaiBald, BodPrisonSuit, BodPowerArmor...). A armadura equipada (.ARM) traz as proprias partes e substitui
//     as do mesmo encaixe (Bod, Fee, Han...). Regioes do corpo cobertas pelas partes ficam escondidas.
//   - Pele: as texturas "Skin_Hum*" do corpo e das partes viram a pele do prototipo (ex.: Skin_HumM_Black01_LG).
//   - Arma equipada (.WEA): modelo "na mao" (WP_*) preso ao osso "R Handle_1".
//   - Animacao parada: HumM_/HumF_ + Def_<classe>_Idle_01 (classe: Una sem arma, 1H, 2HH para armas pesadas), ou
//     <modelo>_Com_Una_Idle_01 para criaturas e objetos.
#pragma once
#include <memory>
#include <map>
#include <string>
#include <vector>

#include "f3map.h"
#include "scene.h"
#include "proto.h"

namespace f3v {

class Vfs;

struct ActorPart {
    std::string name;                 // nome do modelo (ex.: HumMStr_BodPowerArmor)
    Scene scene;
    std::vector<char> hidden;         // por malha: 1 = nao desenhar (regiao do corpo coberta por roupa)
};

// v21: animacoes por papel. Os nomes vem dos .gr2 da demo (HumM_Com_Una_Walk_01, HumM_Com_Una_Punch_Jab_01, CR_Dog_Com_Una_Attack1_01...).
enum ActorAnim { AN_IDLE = 0, AN_WALK, AN_RUN, AN_ATTACK, AN_HIT, AN_DEATH, AN_OPEN,   // v22: AN_OPEN = porta abrindo (DS_..._Open_In_01)
                 // v23 (os clipes que a demo tem e o F3VB nao usava; docs/ANALISE_V23.md): parado em combate (Com_<classe>_Idle), variacao
                 // parada (Def_<classe>_Fidget), entrar/sair do combate (Def_<c>_to_Com / Com_<c>_to_Def), pegar (Pickup), usar (Use),
                 // mancar (Com_Una_Limp, pouca vida), esquiva (Dodge), correr com medo (PanicRun)
                 AN_IDLE_COM, AN_FIDGET, AN_TO_COM, AN_TO_DEF, AN_PICKUP, AN_USE, AN_LIMP, AN_DODGE, AN_PANIC,
                 // v23.1 (auditoria das animacoes): derrubado (Com_<c>_Knock_ProneB, a queda de 1,2 s antes de ProneB_Una_Death, que ja comeca
                 // deitado), deitado (ProneB_Una_Idle), levantando (ProneB_<c>_to_Com), dano andando/correndo (Walk_DmgFr / Run_DmgFr), varios
                 // golpes seguidos (DmgFrMult), recarregar (Maintenance), sacar/guardar a arma (Equip/Unequip), arremessar (Throw), atordoado
                 // (Stunned), espasmo deitado (ProneB_Una_Twitch)
                 AN_KNOCK, AN_PRONE_IDLE, AN_GETUP, AN_WALK_HIT, AN_RUN_HIT, AN_HIT_MULT, AN_RELOAD, AN_EQUIP, AN_UNEQUIP, AN_THROW, AN_STUN, AN_TWITCH,
                 AN_BURST, AN_BUTT, AN_LAYDOWN,   // v23.2 (deitar: Com_Una_Laydown_ProneB, o cachorro)
                 AN_SCRIPT,  // v23.2: a animacao pedida por A_PlayAnim(id) (tabela de ids do F3.exe), carregada na hora: rajada (Com_<c>_Gun_Burst) e coronhada (Com_<c>_Gun_Butt), pelos modos GWAM
                 AN_STAND,   // v23.1: parado EM PE de quem comeca deitado/quebrado (o Eyebot do Vault depois do conserto: Def_1H_Idle)
                 AN_COUNT };
const char* actor_anim_name(int a);

struct Actor {
    std::string prototype, model, clip_name, description;
    int clip_index[AN_COUNT];         // indice do clipe de cada papel (-1 = nao achado na demo)
    Actor() { for (int& c : clip_index) c = -1; }
    std::string clip_names[AN_COUNT];
    int cur_anim = AN_IDLE;
    float anim_start = 0;             // relogio em que a animacao atual comecou
    bool anim_loop = true;
    bool anim_reverse = false;        // v22: toca o clipe de tras para frente (porta fechando)
    // v23: MISTURA entre clipes (o F3.exe usa GrannyEaseControlIn/Out: o clipe novo entra enquanto o velho sai). Ao trocar de papel, o
    // anterior continua andando e o peso passa de 0 a 1 em blend_len segundos.
    int prev_anim = -1; float prev_start = 0; bool prev_loop = true, prev_reverse = false;
    float blend_start = -1e9f, blend_len = 0.25f;
    bool blend = true;                // false = troca seca (portas)
    bool has(int anim) const { return anim >= 0 && anim < AN_COUNT && clip_index[anim] >= 0; }
    bool door = false, door_open = false;   // v22: porta (.DOR) com o clipe de abrir
    // v23.2: conferido com uma sequencia de prints: TODAS as portas da demo vao de fechada (quadro 0) a aberta (ultimo quadro). Na da mesa
    // (DS_Mesa_VEntrance): quadro 0 = engrenagem encaixada no buraco; o pistao sai da direita, prende, puxa a engrenagem e ela rola para a
    // direita (11,67 s). Fica o campo para uma porta que precise do contrario.
    bool door_closed_at_end = false;
    std::string weapon_class = "Una"; // Una, 1H, 2HH
    std::string script;               // script do prototipo (ex.: 00_MainMenu_Train no vagao do menu)
    bool melee = true;                // ataque corpo a corpo (soco, faca) ou arma de fogo
    void play(int anim, float now, bool loop);       // troca a animacao (nao reinicia se ja for a mesma em laco)
    // v23.1: toca 'first' e, quando acabar, 'then' (com a mesma mistura): queda -> morte, queda -> deitado
    void play_then(int first, int then, float now, bool then_loop);
    int queued = -1; bool queued_loop = false;
    // v23.1: quem estava deitado (parado = ProneB_..._Idle) levanta (ProneB_<c>_to_Com) e passa a ficar em pe (AN_STAND vira o parado)
    bool stand_up(float now);
    bool lie_down(float now);          // v23.2: deita (Laydown_ProneB) e fica deitado (ProneB_Una_Idle vira o parado); stand_up levanta
    bool lying() const;
    // v23.2: clipe por sufixo (ex.: "_Com_1H_Idle" -> <prefixo>Com_1H_Idle_01), carregado na hora em todas as partes; vira o papel AN_SCRIPT.
    // false se a demo nao tem esse clipe para este modelo.
    bool load_script_clip(const class Vfs& vfs, const std::string& suffix);
    std::string anim_prefix;                         // "HumM_", "CR_Dog_", "CR_FloatingEyeBot_"...
    std::shared_ptr<std::vector<struct RawJoint>> raw_joints;   // o esqueleto usado na montagem (para os clipes pedidos depois)
    std::map<std::string, int> script_clips;         // sufixo -> indice do clipe nas cenas (-1 = nao existe)
    bool malfunction = false;          // v23.1: deitado em pane (A_PlayAnim do script): o espasmo em laco no lugar do parado
    float anim_length(int anim) const;               // duracao do clipe (0 se nao houver)
    bool anim_done(float now) const;                 // animacao sem laco chegou ao fim
    std::vector<ActorPart> parts;     // [0] = corpo/modelo base
    bool has_weapon = false;
    ActorPart weapon;
    std::vector<std::string> weapon_vegs; // v23: .veg do prototipo da arma (FX_WP_<arma>_Idle/_Thrust/_Single/_Burst...)
    int hand_joint = -1;              // junta da mao no corpo
    float pos[3] = {0, 0, 0}, yaw = 0;
    float scale = 10.24f;             // esqueleto -> unidades do mapa
    float phase = 0;                  // deslocamento da animacao (cada um num ponto diferente)
    int entity = -1;                  // indice em MapData::entities
    float height = 0;                 // altura aproximada (para a fala flutuante / clique), em unidades do mapa
    float bmin[3] = {0, 0, 0}, bmax[3] = {0, 0, 0};   // v23.3: caixa do modelo na pose de bind (coordenadas do modelo, sem escala)

    void animate(float t);            // avalia a pose da animacao atual no tempo t (Idle: com fase propria; laco ou para no ultimo quadro)
    // matriz do ator (esqueleto -> mapa), coluna-major como o OpenGL: T(pos) * Ry(yaw) * S(scale) * espelho Z
    void model_matrix(float out[16]) const;
    // matriz da arma (esqueleto da arma -> mapa)
    void weapon_matrix(float out[16]) const;
};

// v20: aparencia escolhida na criacao de personagem (so humanos). Vazio = como esta no prototipo.
struct ActorLook {
    std::string body;                               // "Nor", "Fat", "Str", "Wir" (troca HumMNor -> HumM<body>)
    bool female = false, set_sex = false;           // set_sex: troca HumM <-> HumF
    std::map<std::string, std::string> slots;       // encaixe ("Hai", "Pon", "Mus", "Bea") -> parte ("HaiAfro"); "" = tirar a parte do encaixe
    std::string skin;                               // "Tan01" -> Skin_HumM_Tan01_LG
    std::string hair_color;                         // "brown", "black", "blonde", "red", "white", "brownGrey": <Parte>_<cor>_LG.tga
    bool empty() const { return body.empty() && !set_sex && slots.empty() && skin.empty() && hair_color.empty(); }
};
struct ActorBuildOptions {
    bool with_weapon = true; std::vector<std::string>* log = nullptr; const ActorLook* look = nullptr;
    // v22.2 (navegador de objetos, como o do open-vanburen): monta direto um MODELO da demo (sem prototipo) e/ou toca um clipe escolhido
    // pelo nome no papel "parado" (AN_IDLE). Os clipes do modelo: list_model_clips().
    std::string model_override, force_clip;
    // v23.1: a arma na mao em vez da do prototipo (o jogador equipando pelo inventario): troca o modelo da arma E a classe das animacoes
    // (Una / 1H / 2HH: Com_1H_Gun_Shoot, Com_1H_Maintenance...). "" = desarmado.
    bool use_weapon_override = false; std::string weapon_override;
};
// v22.2: clipes de animacao de um modelo (humanos: os da familia HumM_/HumF_, que dividem o esqueleto; os outros: <modelo>_*), em ordem
std::vector<std::string> list_model_clips(const Vfs& vfs, const std::string& model);

// v22.1: le um prototipo (.CRT/.WEA/.ARM/.USE/.AMO/.CON/.DOR) da demo
bool read_prototype(const Vfs& vfs, const std::string& file, Prototype& p);

// Monta o ator da entidade. false (com err) quando o prototipo nao tem modelo desenhavel.
bool build_actor(const Vfs& vfs, const MapEntity& e, Actor& out, std::string& err, const ActorBuildOptions& opt = {});

}  // namespace f3v
