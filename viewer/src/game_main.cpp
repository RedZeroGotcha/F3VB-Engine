// F3VB (v20): o JOGO. Reimplementacao da demo tecnica do Van Buren (Fallout 3 cancelado da Black Isle) sobre a copia do proprio jogador.
// Win32 + OpenGL, 64 bits, sem bibliotecas externas (so o Windows: opengl32, gdi32, user32, winmm, shell32, ole32).
//
// v20: le a demo ORIGINAL direto (resource.rht + data\*.grp inteiros, sem extrair nada). Na primeira vez abre o seletor de pastas do Windows;
// a pasta escolhida fica gravada em F3VB.ini AO LADO do F3VB.exe (outro .exe, outra pasta = pergunta de novo). Detalhes: docs/JOGO.md.
//
// Fluxo (o da demo original):
//   Menu principal (Mainmenu.int sobre o mapa 3D "mainmenu.map", camera do sys.ini da demo) -> New Game -> Criacao de personagem
//   (CharacterGeneration.int; valores iniciais do Default_PC.CRT) -> Loading (Loading.int) -> mapa inicial do sys.ini ([Server] Start map)
//   com a barra de acao (Actionbar.int) e a camera tatica do sys.ini ([Camera]). ESC = menu de pausa. Teclas = as do F3.ini original.
#include "version.h"
#include "win_platform.h"
#include <GL/gl.h>
#include "gfx/gfx.h"
#include "gamepad.h"
#include <csignal>
#include <exception>
#ifndef _WIN32
#if !defined(__ANDROID__)
#include <execinfo.h>
#else
#include <dlfcn.h>
#include <unwind.h>                 // v24: pilha do travamento no Android
#endif
#include <sys/utsname.h>
#include <dirent.h>
#include <sys/stat.h>
#endif

#include <algorithm>
#include <array>
#include <random>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <tuple>
#include <typeinfo>
#include <mutex>
#include <thread>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <vector>

#include "actor.h"
#include "actor_gl.h"
#include "actor_ragdoll.h"
#include "ground.h"
#include "audio.h"
#include "chargen.h"
#include "vb_rules.h"
#include "gui.h"
#include "gui_gl.h"
#include "image.h"
#include "log.h"
#include "map_build.h"
#include "world_rt.h"
#include "map_render.h"
#include "texcache.h"
#include "texcomp.h"
#include "script_world.h"
#include "stf.h"
#include "ui_assets.h"
#include "vfs.h"
#include "sound_scape.h"
#include "video_f3v.h"
#include "bink/bink_decoder.h"
#include "video_player.h"
#include "vfx.h"
#include "vfx_gl.h"

#include "ft/ft_game.h"   // v24
#include "sysinfo.h"

using namespace f3v;

namespace {
gfx::Api default_api();                // v23.1 (setup_gl)
gfx::Api requested_api();
// v23.1: estado do controle (gamepad_tick)
struct PadRuntime {
    PadState s, prev;
    bool connected = false, rt_down = false, run = false;
    float walk_f = 0, walk_s = 0, walk_mag = 0;
    double zoom_t = 0, cursor_shown = 0;
    std::size_t moves = 0, clicks = 0, keys = 0;      // contadores (autoteste / log)
} g_pad;

constexpr const char* kVersion = "F3VB Engine " F3VB_VERSION;
constexpr float kPi = 3.14159265f;

enum class Mode { MainMenu, Options, CharGen, Game, Video, Browser, Tactics };   // v22.1: Browser = navegador de objetos e mapas
enum OptTab { TAB_LOAD = 0, TAB_HOTKEYS, TAB_MULTI, TAB_VIDEO, TAB_GAME, TAB_COUNT };
const char* kTabPic[TAB_COUNT] = {"picLoadTab", "picHotkeysTab", "picMultiplayerTab", "picVideoTab", "picGameTab"};
const char* kTabInt[TAB_COUNT] = {"Options_Load", "Options_Hotkeys", "Options_Multiplayer", "Options_Video", "Options_Game"};

// Camera orbital do jogo original (sys.ini): forward = (sin az . cos el, -sin el, cos az . cos el); olho = alvo - forward x distancia.
// Mundo do Direct3D (mao esquerda: +X para a DIREITA olhando para +Z); no OpenGL espelhamos o X na projecao.
struct OrbitCam { float tx = 0, ty = 0, tz = 0, az = 0, el = 50, dist = 350, fov = 10; };
struct CamLimits { float dist = 350, el_min = 38.5f, el_max = 89, fov_min = 6, fov_max = 15, az_speed = 360, el_speed = 360, fov_speed = 6.5f, scroll_border = 0.01f, scroll_speed = 96; };
struct M4 { float m[16]; };
// v21: estado de jogo de cada ator (vida, caminho, alvo, combate em tempo real)
struct LiveActor {
    Actor a; ActorGL g;
    std::string name;                    // nome para mostrar (protótipo / personagem)
    bool creature = false;               // personagem ou criatura animada (pisa no chão, anda, luta); objetos ficam de fora
    int hp = 0, max_hp = 0;
    bool dead = false, hostile = false;
    std::vector<float> path;             // pontos x,z ainda por andar
    float speed = 0;                     // unidades/s do passo atual
    int target = -1;                     // índice em game_actors do alvo (-1 nenhum)
    float cooldown = 0, repath = 0, hit_at = -1;
    int burst_left = 0, acc_mod = 0; bool targeted = false; int attack_anim = 0;
    bool breakable = false;              // v23.2: objeto com script que leva tiro (janelas 00_Shattering_Window, barris 00_Exploding_Barrels)   // v23.2: modo de ataque atual (rajada, mirado, animacao)
    int dmg_min = 1, dmg_max = 3, hit_chance = 60;
    float range = 3.f;                   // alcance do ataque (unidades do mapa)
    float step_t = 0;                    // v22: tempo ate o proximo som de passo
    bool step_left = false;              // v23.1: o proximo passo e do pe esquerdo (efeito FX_FootL/R)
    float dest_x = 0, dest_z = 0, stuck_t = 0; bool has_dest = false; int replans = 0;   // v22.2: destino e travamento do passo
    bool death_settled = false;          // v22.1: corpo morto (animacao) ja encostado no chao
    int team = 0;                        // v22.1: time do prototipo (GCRE): 3 = insurgentes (inimigos do jogador)
    float aggro = 0;                     // v22.1: distancia em que um inimigo percebe o jogador e ataca (40 + 3*PE, como a ficha)
    float attack_ap = 0;                 // v22.1: custo de AP do ataque (GWAM da arma)
    std::string weapon_name;             // v22.1: nome da arma (do .stf), para a barra e o log
    int resist[6] = {0, 0, 0, 0, 0, 0};  // v22.3: resistencias da armadura vestida (GIAR; Ball Bio Elec EMP Heat Norm)
    int dmg_type = 4;                    // v22.3: tipo de dano do ataque (GWAM [1]); 4 = corpo a corpo / socos
    std::unique_ptr<ActorRagdoll> rag;   // v22: Ragdoll=1 no F3VB.ini -> corpo cai com fisica (RPGGL) em vez da animacao de morte
    bool provoked = false;                   // v23.2: com script, levou golpe do jogador (o OnAttacked do script decide se vira inimigo: SetSquadAttitude 3)
    bool scripted = false, hidden = false;   // v22.2: criatura com script (o mundo decide o que ela faz) / escondida por DeactivateEntity
    int swings = 0, swing_mark = 0;          // v22.2: golpes dados (o A_Attack de script termina depois de um golpe)
    bool one_shot = false;                   // v22.4: modo de ataque do PC: um golpe por clique, sem andar ate o alvo
    bool combat_pose = false;                // v23: em postura de combate (Com_<c>_Idle) ou normal (Def_<c>_Idle)
    float trans_until = -1, next_fidget = -1;   // v23: fim da transicao Def<->Com / hora da proxima variacao parada
    float down_until = -1, getup_at = -1;       // v23.1: derrubado (Knock_ProneB -> deitado -> ProneB_to_Com): ate quando nao age
    float shock_until = -1, shock_fx_t = 0, shock_fall_at = -1;
    bool box_posed = false; int box_tries = 0;                                  // v23.5: caixa da porta refeita pela pose (door_posed_box)   // v23.4: choque eletrico (Cattle Prod): faiscas no corpo ate quando; morto: cai quando
    int remote = -1, net_anim = -1; float net_seq = 0, net_pos[3] = {0, 0, 0}, net_yaw = 0; bool net_has = false;      // v24.3 rede: jogador de outra maquina / o que veio de fora
    int special[7] = {5, 5, 5, 5, 5, 5, 5}; float ap = 0, fatigue = 0; int swing_tb = 0; double steal_tried = 0;      // v24.3: PE/AG/LK do prototipo, turnos, cansaco
    float last_hit_t = -1e9f;                   // v23.1: golpes seguidos (DmgFrMult)
    bool fell = false;                          // v23.1: a morte passou pela queda (Knock_ProneB)
    std::string idle_veg, atk_veg;              // v23: efeito sempre ligado na arma / efeito de cada ataque (do prototipo da arma)
};

struct App {
    HINSTANCE inst = nullptr; HWND hwnd = nullptr; HDC hdc = nullptr;
    int w = 1280, h = 960;
    bool fullscreen = false; RECT win_rect{}; LONG_PTR win_style = 0;
    Log log;
    std::string exe, config_path, demo_dir, assets_dir;     // UTF-8
    KeyValueFile cfg;                                          // F3VB.ini ao lado do .exe (pasta da demo + opcoes)
    Vfs vfs;
    std::map<std::string, std::string> sys;                    // sys.ini da demo: "secao.chave" (minusculo) -> valor
    UiAssets ui;
    std::unique_ptr<GuiGL> gl;
    Audio audio;
    Mode mode = Mode::MainMenu, options_back = Mode::MainMenu;
    std::map<std::string, std::unique_ptr<GuiScreen>> screens;     // nome do .int -> tela (so as que carregaram)
    int opt_tab = TAB_GAME;
    bool esc_open = false, msg_open = false, chargen_view = false, name_edit = false, name_sel = false;   // v23.6: name_edit = painel NOME/IDADE/SEXO (CharGen_NAS.int) aberto
    int panel = 0;                                                   // 0 nenhum, 1 inventario, 2 pip-boy
    std::function<void(int)> msg_cb;
    // mouse
    int mx = -1, my = -1; float vx = 0, vy = 0;   // v22.3: -1 = mouse ainda fora da janela (sem rolagem pela borda ate ele entrar)
    bool ldown = false, rdown = false, mdown = false;   // v22.2: direito = arrastar a camera (pan); meio = girar (volta ao soltar)
    bool cam_return = false; float cam_home_az = 0, cam_home_el = 50;
    float start_pos[2] = {0, 0}; bool start_pos_set = false, cam_on_player = false;   // v22.3: --pos x z
    bool fp = false; float fp_yaw = 0, fp_pitch = 0; float fp_step_t = 0;   // v22.3: camera em primeira pessoa (tecla F)
    GuiScreen* press_screen = nullptr; GuiWidget* press_widget = nullptr;
    std::string slider; GuiScreen* slider_screen = nullptr;
    // mapas
    MapRenderer menu_map, game_map;
    std::vector<std::unique_ptr<LiveActor>> menu_actors, game_actors;   // v20: personagens/objetos com modelo 3D
    ActorLight menu_light, game_light;
    // v20: videos (Bink da demo, pelo ajudante F3VBVideo32.exe)
    VideoPlayer video;
    std::vector<std::string> video_queue;
    std::function<void()> after_videos;
    std::string video_helper;
    // v23: som do mundo (instancias de som do mapa, efeitos SOUND dos .veg, AttachSound) e a musica pela peca .pce
    SoundScape sounds;
    float snd_right[3] = {1, 0, 0};                 // eixo X da tela no mundo (pan), atualizado no desenho
    std::string music_ending;                       // segmento final da peca tocando (MA1_END), tocado ao sair do menu
    // v23: videos no formato proprio .f3v (Linux, Android; Windows sem o ajudante ou com VideoNative=1). Na primeira vez uma thread
    // converte os .mve da demo (decodificador Bink portado do FFmpeg) para cache_videos/ na pasta de dados do jogo.
    bool video_native = false;
    std::string video_cache;
    std::thread video_conv;
    // v24.2: os .bik do Tactics ("ft:movie/intro.bik" na fila): uma thread abre o arquivo e decodifica o som; a imagem sai na hora
    std::thread bink_th; std::atomic<bool> bink_busy{false}; bool bink_wait = false, bink_cancel = false, bink_now = false; std::string bink_err; int bink_ch = 0; std::uint32_t bink_rate = 0;
    std::shared_ptr<std::vector<std::uint8_t>> bink_data; std::vector<std::int16_t> bink_pcm;
    std::atomic<bool> video_conv_busy{false};
    std::atomic<float> video_conv_progress{0.f};
    std::mutex video_conv_m;
    std::string video_conv_name, video_conv_log;
    bool menu_ok = false, game_ok = false;
    OrbitCam menu_cam, cam;
    CamLimits lim;
    float menu_znear = 1, menu_zfar = 10000;
    std::string game_map_name = "00_03_Tutorial_Junktown", start_map_override;
    std::string pending_map; int loading_frames = 0;
    int hover_ent = -1;
    bool lightmaps = true, wire = false, markers = false, fog = true, debug = false;
    float aniso = 1.f; int msaa = 0;
    float eye[3] = {0, 0, 0};                      // v23.1: posicao da camera no mundo (luz de verdade)
    std::string player_weapon_built;               // v23.1: com que arma o boneco do jogador foi montado (prototipo .WEA, "" = desarmado)
    std::string api_fallback;                      // v23.1: a API pedida que nao abriu (mostrado na pre-configuracao)
    M4 proj{}, view{};
    // personagem
    Character pc_template, pc;
    const GuiWidget* cg_tip = nullptr;                         // ultimo widget com dica sob o mouse na criacao de personagem
    int app_off[8] = {0, 0, 7, 0, 0, 3, 1, 0};                 // rolagem inicial das listas de aparencia (reproduz o print do original)
    // dialogo
    ScriptLibrary scripts;
    Stf stf;
    std::unique_ptr<ScriptInstance> dinst;
    std::unique_ptr<DialogSession> dsess;
    bool dlg_open = false; std::string dlg_npc; int dlg_hover = -1;
    // diversos
    std::string toast; double toast_until = 0;
    std::vector<std::string> log_lines;
    std::set<std::size_t> log_green;              // v23.3: linhas do registro em verde (acoes do jogador, como no original)
    std::set<std::size_t> log_red;                // v23.4: em vermelho (porta trancada, falta o kit, dano no jogador), como no original
    int start_entry = 0;                          // sys.ini [Server] Start map entry point
    int next_entry_id = -1;                       // v22: viagem: id do ponto de entrada do proximo mapa (MapTrigger::entry)
    bool travel_armed = false;                    // v22: so viaja depois que o jogador saiu de dentro de todos os gatilhos
    // v21: jogo de verdade
    Ground ground;                                // chão do mapa do jogo (altura, clique, caminho)
    VfxSystem vfx;                                // v22.3: efeitos .veg do mapa (fogo, fumaca, poeira)
    std::map<std::string, unsigned> vfx_tex;      // textura dos efeitos -> id OpenGL
    // v23: efeitos sobre modelos (docs/ANALISE_V23.md): selecao sob o mouse (FX_Selection_Critter_Medium_01), modelos dos efeitos
    // (discos, cone de luz), luzes dos efeitos nos personagens, efeitos das armas (idle preso ao osso Weapon_1 / ataque)
    int sel_actor = -1, sel_fx = 0, force_hover = -1;
    // v23: menu de contexto do clique direito (GameCSMenuInterface no F3.exe): Talk/Look/Inv/Skill/Cancel (English.stf 154-158),
    // Open/Close (990/991). v23.3: caixa preta com texto branco, como no original (antes: pele quickslot.ini).
    bool cm_open = false; float cm_x = 0, cm_y = 0; int cm_actor = -1, cm_ent = -1, cm_hover = -1;
    std::vector<std::pair<std::string, int>> cm_items;
    int r_x0 = 0, r_y0 = 0; bool r_moved = false;   // force_hover: autoteste (mira um ator sem mexer o mouse)
    std::map<std::string, std::unique_ptr<LiveActor>> fx_models;   // nome do .b3d -> modelo pronto
    std::vector<VfxModelDraw> fx_draw; std::vector<VfxTint> fx_tints; std::vector<VfxLightOut> fx_lights;
    std::map<int, int> wpn_fx;                    // ator -> grupo do efeito idle da arma
    bool vfx_on = true;
    int player = -1;                              // índice do jogador em game_actors
    bool attack_mode = false;                     // tecla A (AttackMode no F3.ini original) ou clique na arma da barra
    bool wasd_moving = false;
    std::set<int> at_keys;                        // v22.4: teclas seguradas pelo autoteste
    float at_p0[2] = {0, 0};                     // v22.4: andando pelo W A S D no modo de ataque
    int hover_actor = -1;
    struct WorldText { std::string text; float pos[3]; double t0; std::uint8_t rgba[4]; int actor = -1; float ttl = 1.6f; bool speech = false; };
    std::vector<WorldText> world_texts;           // números de dano, "Errou", falas
    double player_dead_at = -1;
    // v21: --autoteste (percorre o jogo sozinho e escreve logs\autoteste_<data>.txt)
    bool autotest = false; bool at_sampled = false; int at_eb = -1; int at_gen = -1; int at_vdoor = -1; bool at_door_mid = false; int at_lie_count = 0, at_script_sounds = 0; std::string at_eb_said; int at_brk_b = -1, at_brk_w = -1; std::string at_brk_wfx; double at_brk_t = -1; std::string at_gen_fx, at_gen_said; int at_step = 0; double at_t0 = 0; std::vector<std::string> at_lines; int at_fail = 0;
    std::vector<std::string> at_maps; std::size_t at_map = 0; float at_sig = 0, at_x = 0, at_z = 0; int at_target = -1, at_kill = -1;
    bool combat_sound_played = false;
    // v22.1: inventario de verdade (itens dos prototipos da demo) e pontos de acao
    struct Item { std::string file; Prototype P; std::string name, desc; };
    std::vector<Item> inv;
    int equip[4] = {-1, -1, -1, -1};                           // HEAD, BODY, HAND1, HAND2 (indice em inv; -1 = vazio)
    int inv_sel = -1, inv_scroll = 0; bool inv_sort_open = false; int inv_sort = 0;
    bool inv_started = false;
    std::size_t at_inv_before = 0;                             // v22.3: autoteste do container
    int pending_loot = -1;                                     // entidade .CON clicada (o jogador vai ate ela)
    float mark_pos[3] = {0, 0, 0}; double mark_t = -10;      // v22.2: X do destino do clique
    int pending_use = -1;                                      // entidade com script (console da Mesa, computador, gerador) clicada
    std::set<int> looted;                                      // entidades ja saqueadas neste mapa
    // v22.3: janela de container (Container.int, como no original e no open-vanburen): o que sobra em cada corpo/caixa, arrastar itens
    std::map<int, std::vector<std::string>> cont_store;        // entidade -> arquivos .WEA/.AMO/.ARM ainda dentro
    bool cont_open = false, cont_docked = false; int uitest_shelf = -1; float cont_dist0 = 0; int cont_ent = -1, cont_scroll = 0;   // v23.4: docked = presa no inventario
    // v23.3: itens largados no chao ("Drop to world", textos 147-148): cada monte tem o modelo do 1o item e abre na janela Container
    // (chave do cont_store = -2 - indice do monte)
    struct Pile { float pos[3] = {0, 0, 0}; int actor = -1; std::string file, name; float yaw = 0; };
    int pip_mode = 0, pip_area = -1, pip_task = -1, pip_map = -1, pip_zoom = 0;   // v23.3: Pip-Boy (0 logo, 1 alarm, 2 tasks, 3 maps, 4 downloads)
    std::vector<std::pair<float, float>> pip_explored;                            // v23.3: mapa automatico: por onde o jogador passou (neste mapa)
    std::vector<Pile> piles; int pending_pile = -1, pending_person = -1;
    // v24.3 (vb_play.inl): turnos, granadas no ar, descanso, Medic, roubo
    bool tb_on = false; std::vector<int> tb_order; int tb_at = 0, tb_round = 0, tb_quiet = 0, tb_asked = 0, tb_seen_swings = 0; double tb_t0 = 0; float tb_px = 0;
    struct Throw { std::string file, name; int owner = -1, target = -1, actor = -1, lo = 1, hi = 2, crit = 100; float from[3] = {0, 0, 0}, to[3] = {0, 0, 0}, t0 = 0, dur = 1; }; std::vector<Throw> throws; bool throw_refresh = false;
    bool language_filter = false; double rest_fade = -9, medic_next = 0; int pip_rest = -1, steal_from = -1; std::string net_test, net_shot; bool net_live = false, net_chargen = false; int net_actor = -1; std::string rdlg_text; std::vector<std::string> rdlg;
    struct Note { std::string map, text; float x = 0, z = 0; }; std::vector<Note> notes; int note_edit = -1, note_sel = -1; std::string note_text; float note_at[2] = {0, 0}; bool note_picked = false;      // notas do mapa: note_edit -1 fechada, -2 nova, -3 mensagem da rede float regen_t = 0;
    int drag_kind = 0, drag_idx = -1; bool drag_moved = false; float drag_x0 = 0, drag_y0 = 0;   // 1 = do container, 2 = da mochila
    std::map<std::string, Item> item_cache;                    // prototipo de item -> nome/icone (para desenhar o que esta no container)
    float ap = 0, ap_max = 25;                                 // pontos de acao (Action Points = 20 + AG)
    // v22.1: scripts das entidades do mapa (portas, console da Mesa, computador, gerador, containers): rodam OnOpen/OnClose
    // v22.2: mundo dos scripts (world_rt.h): entidades, mapa e zonas rodam OnCreate/OnUpdate/OnMessage...; trancas, globais e diario moram nele
    f3v::wrt::World world;
    std::vector<int> ent_actor;                                // entidade do mapa -> indice em game_actors (-1 = sem ator)
    // v22.1: navegador de objetos (prototipos .CRT/.WEA/.ARM/.USE/.DOR/.CON com o modelo 3D e cada animacao) e de mapas
    // v22.2: navegador de assets como o do open-vanburen: MAP BROWSER e OBJECT BROWSER (botoes no menu principal)
    int br_mode = 0;                                           // 0 objetos, 1 mapas
    int br_cat = 0;                                            // objetos: 0 modelos (.b3d), 1 CRT, 2 WEA, 3 ARM, 4 USE, 5 DOR, 6 CON
    std::vector<std::string> br_all[7];                        // nomes por categoria
    std::vector<std::string> br_list;                          // filtrados
    std::string br_filter;
    int br_sel = 0, br_scroll = 0;
    std::vector<std::string> br_anims; int br_anim = -1, br_anim_scroll = 0;
    std::unique_ptr<LiveActor> br_actor; std::string br_built, br_err; float br_yaw = 3.6f, br_pitch = 0.25f, br_zoom = 1.f; bool br_spin = false;
    bool br_drag = false, br_pan = false;
    int br_sb = 0; float br_sb_off = 0;
    bool touch = false, touch_eat = false, kbd_shown = false;   // v22.4: controles de toque na tela (Android; TouchControls=1 no F3VB.ini para testar no PC)
    int br_tdrag = 0; float br_tdrag_y = 0; int br_tdrag_sc = 0; bool br_tdrag_moved = false;   // v22.4: arrastar a lista com o dedo                        // v22.3: arrastando a barra de rolagem (1 = lista, 2 = animacoes)
    std::vector<std::string> br_maps; int br_map = 0;
    MapRenderer br_mapr; bool br_map_ok = false; std::string br_map_loaded; std::vector<std::unique_ptr<LiveActor>> br_map_actors; bool br_objects = true;
    OrbitCam br_cam;
    bool start_browser = false;
    int dlg_actor = -1;                                        // v22.1: ator que fala (SpeakerModel do Dialog.int)
    bool sneaking = false;                                     // v22.1: botao Sneak
    int weap_mode = 0; std::string weap_mode_file;             // v23.2: modo da arma da mao 1 (SINGLE / BURST / TARGETED / RELOAD / golpes), clique direito troca
    bool skill_mode = false;                                   // botao "Use Skill": o proximo clique usa Security numa porta
    int pending_door = -1, at_door = -1; float at_door_sig = 0; int at_door_sig2 = 0;                                     // v22: porta clicada (o jogador vai ate ela)
    bool pending_cam_set = false; OrbitCam pending_cam;   // v20: camera restaurada depois de carregar um jogo salvo
    // v22.2: tela LOAD/SAVE (Options_Load): espacos de jogo salvo, selecao, foto do jogo na hora de abrir as opcoes, estado a aplicar depois do mapa
    struct SaveSlot { bool used = false; std::string name, map, when; int minutes = 0, hp = 0, max_hp = 0; };
    std::vector<SaveSlot> slots; bool slots_scanned = false; int slot_sel = -1; bool slot_thumb = false;
    std::vector<std::uint8_t> snap; bool want_snap = false, quicksave_pending = false;
    std::unique_ptr<KeyValueFile> pending_save;
    std::unique_ptr<LiveActor> cg_actor;          // v20: boneco 3D da criacao de personagem (quadro escuro a direita das estatisticas)
    std::string cg_actor_proto;          // v20: registro de mensagens da barra (canto esquerdo), como "-Welcome to Fallout" no original
    std::unique_ptr<ft::Game> ft; bool want_tactics = false; std::string ft_start; int ft_test = 0; std::string ft_net; bool want_launcher = false, vb_loaded = false, core_loaded = false;   // v24: Fallout Tactics (experimental)
    double t = 0, fps = 0, fps_acc = 0, heartbeat = 0; int frames = 0; unsigned long long total_frames = 0;
    LARGE_INTEGER freq{}, last{};
} A;
inline LiveActor* player_actor() { return A.player >= 0 && static_cast<std::size_t>(A.player) < A.game_actors.size() ? A.game_actors[static_cast<std::size_t>(A.player)].get() : nullptr; }

// v21: jogo (definidos na secao "jogo de verdade", perto do mouse)
void init_gameplay();
void update_gameplay(float dt);
void draw_shadows();
void draw_world_texts();
void autotest_tick();
void diag_tick();

#define LOGF(...) A.log.linef(__VA_ARGS__)

// ------------------------------------------------------------------------------------------------ utilidades
// Textos fixos do F3VB estao em UTF-8 no codigo; a fonte TrueType usa cp1252 (como os .stf). Converte o que for latino.
std::string cp(const std::string& u8) {
    std::string o;
    for (std::size_t i = 0; i < u8.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(u8[i]);
        if (c < 0x80) o.push_back(static_cast<char>(c));
        else if ((c & 0xE0) == 0xC0 && i + 1 < u8.size()) { const unsigned v = ((c & 0x1F) << 6) | (static_cast<unsigned char>(u8[i + 1]) & 0x3F); o.push_back(v < 256 ? static_cast<char>(v) : '?'); ++i; }
        else { o.push_back('?'); while (i + 1 < u8.size() && (static_cast<unsigned char>(u8[i + 1]) & 0xC0) == 0x80) ++i; }
    }
    return o;
}

void load_tokens() {      // v24.3: tokens.TOK da demo: NOME=numero do texto; e as palavras que o Language Filter troca (HIPOTESE: as versoes leves)
    std::vector<std::uint8_t> b; std::map<std::string, std::string> m; if (A.vfs.read("tokens", RT_TOK, b)) { const std::string t(b.begin(), b.end()); for (std::size_t p = 0; p < t.size();) { std::size_t q = t.find_first_of("\r\n", p); if (q == std::string::npos) q = t.size(); const std::size_t e = t.find('=', p); if (e != std::string::npos && e < q) { std::int32_t col; m[t.substr(p, e - p)] = strip_color_codes(A.stf.text_cp1252(static_cast<std::uint32_t>(std::atoi(t.c_str() + e + 1))), col); } p = q + 1; } }
    const std::size_t n = m.size(); const bool f = A.language_filter; m["DAMN"] = f ? "darn" : "damn"; m["CDAMN"] = f ? "Darn" : "Damn"; m["FUCK"] = f ? "heck" : "fuck"; m["BITCH"] = f ? "witch" : "bitch"; f3v::set_text_tokens(m); LOGF("textos: tokens.TOK com %zu nomes", n);
}
std::string stf1(std::uint32_t id) {                     // texto 1-based do .stf, sem codigos de cor
    std::int32_t col;
    std::string t = strip_color_codes(A.stf.text_cp1252(id), col);
    if (A.language_filter) for (const char* w : {"fuck", "shit", "bastard", "bitch", "asshole", "dick", "cock", "ass "}) { const std::size_t n = std::strlen(w); for (std::size_t p = 0; p + n <= t.size(); ++p) { bool eq_ = true; for (std::size_t k = 0; k < n && eq_; ++k) eq_ = std::tolower(static_cast<unsigned char>(t[p + k])) == w[k]; if (eq_ && (p == 0 || !std::isalpha(static_cast<unsigned char>(t[p - 1])))) for (std::size_t k = 1; k < n; ++k) if (t[p + k] != ' ') t[p + k] = '*'; } }      // v24.3: Language Filter
    return t;
}


// ------------------------------------------------------------------------------------------------ idioma (v22)
// F3VB.ini: Language=en (padrao: o jogo e em ingles) ou Language=pt (portugues do Brasil).
//  - textos da DEMO (English.stf: menus, rotulos, pericias, dialogos): lang/pt-BR.txt (id <TAB> texto) por cima do .stf original;
//  - mensagens do proprio F3VB: escritas em portugues no codigo, e esta tabela da a versao inglesa.
// v23: sem cache (a tela de pre-configuracao pode trocar o idioma antes de carregar os textos)
bool lang_pt() { std::string l = A.cfg.get("Language"); for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return l.rfind("pt", 0) == 0; }
std::string tr(const std::string& pt) {
    if (lang_pt()) return pt;
    static const std::pair<const char*, const char*> kEn[] = {
        {"Você morreu.", "You have died."},
        {"F3VB: escolha a pasta do Fallout Tactics (a que tem a pasta core)", "F3VB: choose the Fallout Tactics folder (the one with the core folder)"},
        {"Esta pasta não é a do Fallout Tactics.", "This is not a Fallout Tactics folder."},
        {"O Fallout Tactics não abriu: ", "Fallout Tactics did not open: "},
        {"O modo multijogador não existe nesta demo técnica.", "Multiplayer does not exist in this tech demo."},
        {"Você pode escolher no máximo dois traços opcionais.", "You can choose at most two optional traits."},
        {"Gaste os pontos de atributo antes de tirar o Gifted.", "Unspend attribute points before removing Gifted."},
        {"Não carregou: ", "Could not load: "},
        {"Não consegui abrir o mapa ", "Could not open the map "},
        {"Não salvou: ", "Could not save: "},
        {"Jogo salvo.", "Game saved."},
        {"Jogo salvo (F5).", "Game saved (F5)."},
        {"Jogo salvo apagado.", "Saved game deleted."},
        {"Não há jogo salvo para apagar.", "There is no saved game to delete."},
        {"Modo de ataque: clique num alvo", "Attack mode: click a target"},
        {"Modo de ataque desligado", "Attack mode off"},
        {"Controle conectado: ", "Controller connected: "},        // v23.1
        {"Recarregou!", "Reload!"},                              // v23.2: os textos do F3.exe
        {"Sem munição para esta arma.", "Out of ammo for this weapon."},
        {"Você começa a se esgueirar.", "You begin to sneak."},
        {"Você para de se esgueirar.", "You stop sneaking."},
        {"Ataque dirigido a uma entidade.", "Targeted attack on entity."},
        {"Van Buren (demo técnica)", "Van Buren (tech demo)"},
        {"A pasta passada em --demo não é a demo do Van Buren:", "The folder given with --demo is not the Van Buren demo:"},
        {"A pasta da demo gravada não está mais disponível:", "The saved demo folder is no longer available:"},
        {"Escolha a pasta de novo.", "Choose the folder again."},
        {"Esta pasta não é a demo do Van Buren:", "This folder is not the Van Buren demo:"},
        {"Escolher outra pasta?", "Choose another folder?"},
        {"Não consegui abrir a parte gráfica (Vulkan/Direct3D 12) nesta placa de vídeo. Veja o log.", "Could not start the graphics (Vulkan/Direct3D 12) on this video card. See the log."},
        {"A tela do menu (Mainmenu.int) não carregou desta pasta:", "The menu screen (Mainmenu.int) did not load from this folder:"},
        {"Veja o log em", "See the log in"},
        {"Para escolher outra pasta, rode  F3VB.exe --escolher-pasta  (ou apague o F3VB.ini).", "To choose another folder, run  F3VB.exe --escolher-pasta  (or delete F3VB.ini)."},                                   // v23.6: titulo da janela (estava sempre em portugues)
        {"F3VB: escolha a pasta da demo do Van Buren (a que tem F3.exe, resource.rht e a pasta data)", "F3VB: choose the Van Buren demo folder (the one with F3.exe, resource.rht and the data folder)"},
        {"Ataque dirigido ao chão.", "Targeted attack on floor."},
        {"Você pensa em atacar a si mesmo, mas desiste.", "You start to attack yourself, but think better of it."},
        {"Você fala sozinho, mas ninguém responde.", "You talk to yourself, but recieve no answer."},
        {"Controle desconectado", "Controller disconnected"},
        {"Correr: ligado", "Run: on"},
        {"Correr: desligado", "Run: off"},
        {"Modo de ataque: W A S D andam, clique ataca (espaço ou Esc sai)", "Attack mode: W A S D move, click attacks (Space or Esc leaves)"},
        {"Fora de alcance.", "Out of range."},
        {"Nenhuma perícia serve aqui.", "No skill can be used here."},
        {"Preparando os vídeos de abertura (só na primeira vez)...", "Preparing the intro movies (first run only)..."},
        {"Não dá para chegar lá.", "You can't get there."},
        {"Esta entidade não tem script de diálogo.", "This has nothing to say."},
        {"Ainda sem itens/Pip-Boy funcionando (só a tela original).", "Items and the Pip-Boy are not working yet (screen only)."},
        {"Security: clique numa porta trancada", "Security: click a locked door"},
        {"Perícia cancelada", "Skill cancelled"},
        {"Nada acontece.", "Nothing happens."},
        {"Não está trancada.", "It isn't locked."},
        {"Você não conseguiu destrancar.", "You failed to unlock it."},
        {"Script de diálogo não abriu.", "The dialogue script did not open."},
        {"Script de diálogo não carregou: ", "The dialogue script did not load: "},
        {"O diálogo terminou logo ao começar (veja o log).", "The dialogue ended right away (see the log)."},
        {"Tela de criação de personagem não carregou.", "The character creation screen did not load."},
        {"Tela de opções (Options.int) não carregou.", "The options screen (Options.int) did not load."},
        {"Iluminação (lightmaps) ligada", "Lighting (lightmaps) on"},
        {"Iluminação (lightmaps) desligada", "Lighting (lightmaps) off"},
        {"Névoa do mapa ligada (F4)", "Map fog on (F4)"},
        {"Névoa desligada (F4)", "Fog off (F4)"},
        {"Som desligado (F8)", "Sound off (F8)"},
        {"Som ligado (F8)", "Sound on (F8)"},
        {"Errou", "Miss"},
        {"Este item não se equipa.", "This item can't be equipped."},
        {"Está vazio.", "It's empty."},
        {"No chão", "On the ground"},
        {"Você pegou: ", "You took: "},
        {"Sem pontos de ação.", "Not enough action points."},
        {" (morto)", " (dead)"},
        {"Não há nada no corpo.", "There is nothing on the body."},
        {"Não há jogos salvos.", "There are no saved games."},
        {"Espaço vazio", "Empty slot"},
        {"Apagar este jogo salvo?", "Delete this saved game?"},
        {"Sobrescrever este jogo salvo?", "Overwrite this saved game?"},
        {"Carregando...", "Loading..."},
        {"Primeira pessoa (F sai; botão do meio olha; W A S D anda)", "First person (F to leave; middle button looks; W A S D walks)"},
        {"Câmera isométrica", "Isometric camera"},
        {"Câmera de volta à vista isométrica", "Camera back to the isometric view"},
        {"Nenhuma tarefa ainda.", "No tasks yet."},
        {"Use Skill: clique numa porta, console ou máquina", "Use Skill: click a door, console or machine"},
        {"Você precisa de uma caixa de ferramentas para usar Mechanics.", "You need a tool kit to use the Mechanics skill."},
        {"só dá para salvar durante o jogo", "you can only save during the game"},
        {"não consegui gravar ", "could not write "},
        {"espaço vazio", "empty slot"},
        {"o mapa do jogo salvo não existe nesta demo: ", "the saved game's map does not exist in this demo: "},
    };
    for (const auto& kv : kEn) if (pt == kv.first) return kv.second;
    return pt;
}

static bool read_file_bytes(const std::string& u8path, std::vector<std::uint8_t>& out) {
    FILE* f = _wfopen(widen(u8path).c_str(), L"rb"); if (!f) return false;
    std::uint8_t buf[65536]; std::size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.insert(out.end(), buf, buf + n);
    std::fclose(f); return true;
}
// Traducao dos textos da demo: lang/pt-BR.txt ao lado do F3VB.exe (o build.bat copia viewer\lang). UTF-8 -> cp1252.
void load_language() {
    if (!lang_pt()) { LOGF("idioma: ingles (English.stf original)"); return; }
    const std::string path = path_join(path_join(A.exe, "lang"), "pt-BR.txt");
    std::vector<std::uint8_t> d;
    if (!read_file_bytes(path, d)) { LOGF("idioma: portugues pedido, mas %s nao existe (fica em ingles)", path.c_str()); return; }
    std::string all(d.begin(), d.end()), line;
    std::size_t n = 0, p = 0;
    while (p <= all.size()) {
        std::size_t q = all.find('\n', p); if (q == std::string::npos) q = all.size();
        line = all.substr(p, q - p); p = q + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') { if (q == all.size()) break; continue; }
        const std::size_t t = line.find('\t');
        if (t == std::string::npos) continue;
        const std::uint32_t id = static_cast<std::uint32_t>(std::strtoul(line.c_str(), nullptr, 10));
        const std::string txt = cp(line.substr(t + 1));
        if (!id) continue;
        A.stf.set_override(id, txt); A.ui.stf_mut().set_override(id, txt); ++n;
        if (q == all.size()) break;
    }
    LOGF("idioma: portugues do Brasil (%zu textos da demo traduzidos de %s; o resto fica em ingles)", n, path.c_str());
}

void log_line(const std::string& en_text);
void log_colored(const std::string& t, int color);
void net_tell(const std::string& t, int color); bool net_client();
void say(const std::string& u8_in, double secs = 3.0) { const std::string u8 = tr(u8_in); if (A.net_actor >= 0 && !net_client()) { net_tell(cp(u8), -1); return; } A.toast = cp(u8); A.toast_until = A.t + secs; LOGF("aviso: %s", u8.c_str()); }
int box(const std::string& u8, UINT flags) { return MessageBoxW(A.hwnd, widen(u8).c_str(), L"F3VB Engine", flags); }

GuiScreen* scr(const std::string& name) { const auto it = A.screens.find(lower_ascii(name)); return it == A.screens.end() ? nullptr : it->second.get(); }

float setting(const std::string& k, float def) { return A.cfg.getf(k, def); }
void set_setting(const std::string& k, float v) { char b[32]; std::snprintf(b, sizeof b, "%.3f", v); A.cfg.values[k] = b; }
// v22.2: o F3VB.ini e gravado em INGLES (o jogo e em ingles por padrao), com um comentario em cima de cada opcao conhecida
void save_settings() {
    static const std::pair<const char*, const char*> kHelp[] = {
        {"demo", "folder of the original Van Buren tech demo (chosen the first time)"},
        {"Language", "en = English (original) | pt = Brazilian Portuguese (lang\\pt-BR.txt)"},
        {"Ragdoll", "0 = original death animation | 1 = physics ragdoll when NPCs die"},
        {"Effects", "1 = map effects on (fire, smoke, dust, vapor) | 0 = off"},
        {"Weather", "none = as the demo | rain | storm | acid | snow (outdoor maps)"},
        {"FirstPersonFOV", "field of view of the first-person camera (key F), degrees"},
        {"TouchControls", "1 = on-screen touch buttons (menu, attack, camera, rotate, keyboard) | 0 = off (default on PC)"},
        {"RagdollForce", "push of the killing blow on the ragdoll"},
        {"MenuLogo", "F3 logo on the main menu: left (bottom left) | right (as the original)"},
#if defined(_WIN32)
        {"Renderer", "vulkan (default) | d3d12 (Direct3D 12)"},
#else
        {"Renderer", "vulkan (the only renderer on this platform)"},
#endif
        {"FogOfWar", "1 = fog of war around the player (as the demo) | 0 = off"},
        {"FogFloor", "brightness of what is outside the light circle (0..1)"},
        {"SpeechInFog", "1 = floating speech is shown even in the fog (as the demo) | 0 = hidden"},
        {"ColGrid", "1 = use the map's .col collision grid | 0 = off"},
        {"CameraFollow", "1 = the camera follows the player while walking | 0 = off, as the original (Home centers the camera on the player)"},
        {"Lighting", "realtime (default) = real-time lighting: PBR, sun shadows of everything, map and effect lights | original = the demo's pre-rendered lightmaps"},
        {"Shadows", "real-time shadow map size: 0 = off | 1024 | 2048 (default) | 4096"},
        {"TextureCompression", "auto (default) = compressed world textures: BC1/BC3 on PC | off = uncompressed RGBA8. Android: always ASTC 4x4"},
        {"TextureCache", "1 (default) = compressed textures are kept in cache_textures/ so maps open faster | 0 = compress every time"},
        {"LOD", "1 (default) = far characters are drawn with fewer triangles | 0 = always full detail"},
        {"GpuSkinning", "1 (default) = characters are animated on the graphics card | 0 = on the CPU (to compare)"},
        {"DamageLog", "1 (default) = red line in the message log when the player takes damage, as in the walkthrough video | 0 = off, as in the demo build tested in Wine"},
        {"FeedbackOriginal", "1 = in-game notices in the demo's Feedback window (white text, quickslot skin) | 0 = the F3VB green notice"},
        {"CameraStyle", "original (default) = the demo's camera: almost top-down, widest view | f3vb = closer, more tilted (v20-v23)"},
        {"Darkness", "darkness outside what the player sees: original (default, like the demo: almost black) | medium | light | off"},
        {"PerfHud", "0 = off | 1 = simple (graphics API, FPS, RAM, platform, GPU) | 2 = full (driver, 1% low, CPU, game memory, temperature, triangles)"},
        {"PerfHudPos", "tr (top right, default) | tl | br | bl"}, {"PerfHudLayout", "vertical (default) | horizontal"}, {"PerfHudSize", "percent, 70..200"}, {"PerfHudMargin", "pixels from the screen edge"},
        {"GraphicsProfile", "weak | mobile | pc | custom (changing any graphics option makes it custom)"},
        {"RenderScale", "resolution of the 3D scene, percent of the screen (40..100); the interface stays sharp"},
        {"Culling", "1 = what the camera can't see is not drawn | 0 = draw everything (to compare)"},
        {"Depth16", "1 = 16-bit depth buffer (weak devices) | 0 = 32-bit"},
        {"PresentMode", "how the picture reaches the screen: auto | blit (copy) | draw (full-screen triangle). Vulkan only"},
        {"PreRotation", "Android: 1 = the game rotates the picture itself (saves work on some phones) | 0 = the system does it"},
        {"VulkanValidation", "1 = turn on the Khronos validation layer if installed (messages go to the log) | 0 = off"},
        {"TacticsFolder", "folder of your own copy of Fallout Tactics (PLAY FALLOUT TACTICS in the launcher); empty = looked up automatically"},
        {"TacticsTurns", "Tactics combat: 0 = continuous (everyone at once), 1 = turn based by character, 2 = turn based by squad"},
        {"TacticsHud", "Tactics interface: 1 = the original bar (from your copy), 0 = simple"},
        {"LastGame", "game opened when the launcher is off: vanburen or tactics"},
        {"VirtualKeys", "touch: 0 = off | 1 = stick and main PC keys | 2 = full PC keyboard"}, {"VirtualKeysSize", "percent"}, {"VirtualKeysOpacity", "percent"}, {"VirtualKeysSwap", "1 = stick on the right side"},
        {"Gamepad", "1 = game controller on (XInput / evdev / Android; see docs/CONTROLE.md) | 0 = off"},
        {"GamepadCursorSpeed", "speed of the controller cursor (right stick), 0.3..3"},
        {"ShowLauncher", "1 = show the setup screen before the main menu (F3VB --setup always shows it) | 0 = go straight to the game"},
        {"Mods", "mods turned on, in load order (folders inside mods/; the last one wins), separated by ;"},
        {"VideoNative", "Windows: 0 = intro movies by the demo's binkw32.dll | 1 = F3VB's own player (.f3v, converted once)"},
        {"Sound", "1 = sound on | 0 = all sound off"},
        {"MasterVolume", "0..1"}, {"MusicVolume", "0..1"}, {"SfxVolume", "0..1"}, {"AmbientVolume", "0..1"},
    };
    FILE* f = _wfopen(widen(A.config_path).c_str(), L"wb");
    if (!f) { LOGF("AVISO: nao consegui gravar %s", A.config_path.c_str()); return; }
    std::fputs("; F3VB Engine - settings (next to F3VB.exe).\r\n"
               "; Delete this file (or run F3VB.exe --escolher-pasta) to choose another demo folder.\r\n", f);
    for (const auto& kv : A.cfg.values) {
        for (const auto& h : kHelp) if (kv.first == h.first) { std::fprintf(f, "\r\n; %s\r\n", h.second); break; }
        std::fprintf(f, "%s=%s\r\n", kv.first.c_str(), kv.second.c_str());
    }
    std::fclose(f);
}
void apply_volumes() {
    A.audio.set_volumes(setting("MasterVolume", 1.f), setting("MusicVolume", 0.6f), setting("SfxVolume", 1.f), setting("AmbientVolume", 0.7f));
}

// ------------------------------------------------------------------------------------------------ sys.ini da demo
void load_sys_ini() {
    std::vector<std::uint8_t> d;
    if (!A.vfs.read("sys", RT_INI, d)) { LOGF("AVISO: sys.ini nao achado na demo: uso os valores medidos na demo como padrao"); return; }
    std::string sec, text(d.begin(), d.end());
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
        if (line.empty() || line[0] == ';') continue;
        if (line[0] == '[') { sec = lower_ascii(line.substr(1, line.find(']') - 1)); continue; }
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        while (!k.empty() && k.back() == ' ') k.pop_back();
        while (!v.empty() && v.front() == ' ') v.erase(v.begin());
        A.sys[sec + "." + lower_ascii(k)] = v;
    }
    LOGF("sys.ini da demo: %zu valores", A.sys.size());
}
float sysf(const char* key, float def) { const auto it = A.sys.find(key); return it == A.sys.end() ? def : static_cast<float>(std::atof(it->second.c_str())); }
std::string syss(const char* key, const std::string& def) { const auto it = A.sys.find(key); return it == A.sys.end() ? def : it->second; }

// ------------------------------------------------------------------------------------------------ telas
bool load_screen(const char* name) {
    auto s = std::make_unique<GuiScreen>();
    std::vector<std::uint8_t> d;
    std::string err;
    const ResEntry* e = A.vfs.find(name, RT_INT);
    if (!e || !A.vfs.read(*e, d, err)) { LOGF("tela %s: NAO existe na demo", name); return false; }
    if (!s->load(d.data(), d.size(), err)) { LOGF("tela %s: NAO decodificou (%s)", name, err.c_str()); return false; }
    LOGF("tela %s: %zu objetos (GUI V1.%d, %s)", name, s->file().count(), s->file().version % 10, A.vfs.where(*e).c_str());
    A.screens[lower_ascii(name)] = std::move(s);
    return true;
}

void build_and_draw(GuiScreen* s) {
    if (!s) return;
    std::vector<GuiDraw> d;
    s->build(A.ui.resources(), d);
    A.gl->draw(d);
}

// Registro de mensagens no quadro escuro a esquerda da barra (tela virtual: x 18..286, y 618..750 com a barra em 604).
// Medido no print do original: texto claro, Arial pequena, ultima linha embaixo, encostada a esquerda.
void draw_message_log() {
    GuiScreen* ab = scr("Actionbar");
    if (!ab) return;
    if (A.log_lines.empty()) return;
    const float px = font_px(9), line = px + 3.f;
    const std::uint8_t col[4] = {255, 255, 255, 255};   // v23.3: branco puro (medido no Wine: 255,255,255)
    // v22.3: quebra cada mensagem na largura do quadro (x 20..282 da tela virtual, que acompanha o tamanho da interface): antes as falas
    // longas passavam por cima dos digitos de HEALTH/FATIGUE. Palavras maiores que a linha sao cortadas por letra.
    const float x0 = 20.f, maxw = 262.f;
    std::vector<std::string> rows;
    std::vector<int> green;   // 0 branco, 1 verde, 2 vermelho
    const int max_lines = 8;
    for (auto it = A.log_lines.rbegin(); it != A.log_lines.rend() && static_cast<int>(rows.size()) < max_lines; ++it) {
        const std::size_t li = static_cast<std::size_t>(A.log_lines.rend() - it - 1);
        const int g = A.log_red.count(li) ? 2 : A.log_green.count(li) ? 1 : 0;
        std::vector<std::string> w;
        std::string cur;
        const std::string& t = *it;
        std::size_t p = 0;
        while (p <= t.size()) {
            std::size_t q = t.find(' ', p); if (q == std::string::npos) q = t.size();
            std::string word = t.substr(p, q - p);
            std::string cand = cur.empty() ? word : cur + " " + word;
            if (!cur.empty() && A.gl->text_width("Arial", px, cand) > maxw) { w.push_back(cur); cur = "  " + word; }
            else cur = cand;
            while (A.gl->text_width("Arial", px, cur) > maxw && cur.size() > 4) {          // palavra enorme: corta
                std::size_t k = cur.size() - 1;
                while (k > 1 && A.gl->text_width("Arial", px, cur.substr(0, k)) > maxw) --k;
                w.push_back(cur.substr(0, k)); cur = "  " + cur.substr(k);
            }
            p = q + 1;
        }
        if (!cur.empty()) w.push_back(cur);
        for (auto r = w.rbegin(); r != w.rend() && static_cast<int>(rows.size()) < max_lines; ++r) { rows.push_back(*r); green.push_back(g); }
    }
    float y = ab->offset_y + 146.f - line;                   // ultima linha embaixo
    const std::uint8_t gcol[4] = {0, 255, 0, 255}, rcol[4] = {235, 20, 20, 255};   // v23.4: vermelho dos prints do original
    for (std::size_t i = 0; i < rows.size(); ++i) { A.gl->text("Arial", px, x0, y, rows[i], green[i] == 2 ? rcol : green[i] == 1 ? gcol : col, 0); y -= line; }
}

// ------------------------------------------------------------------------------------------------ v23.1 / v24: HUD de desempenho
// PerfHud: 0 desligado | 1 simples (API, FPS, memoria, sistema, placa) | 2 completo (+ driver, 1% pior, ms, CPU, memoria do jogo, temperatura,
// triangulos). PerfHudPos: tr, tl, br, bl. PerfHudLayout: vertical | horizontal. PerfHudSize: 70..200 (%). PerfHudMargin: pixels ate a borda.
const char* platform_name() {
#if defined(_WIN32)
    return "Windows";
#elif defined(__ANDROID__)
    return "Android";
#else
    return "Linux";
#endif
}
std::string gpu_name() {
    // backend_info(): "fabricante | placa | versao" (OpenGL: GL_VENDOR | GL_RENDERER | GL_VERSION; Vulkan: deviceName; D3D12: o adaptador do DXGI)
    const std::string i = gfx::backend_info();
    const std::size_t a = i.find(" | ");
    if (a == std::string::npos) return i;
    const std::size_t b = i.find(" | ", a + 3);
    std::string g = i.substr(a + 3, b == std::string::npos ? std::string::npos : b - a - 3);
    if (g.size() > 42) g = g.substr(0, 40) + "..";
    return g;
}
float g_hud_bottom = -1e9f;                       // v24: ate onde o HUD desce no canto superior direito (os botoes de toque comecam abaixo)
void draw_perf_hud() {
    const int mode = static_cast<int>(setting("PerfHud", 1.f));
    g_hud_bottom = -1e9f;
    if (mode < 1 || !gfx::ready()) return;
    static double next = 0; static std::string gpu, drv; static SysInfo si; static std::vector<float> ms; static float avg = 0, low = 0, worst = 0;
    static unsigned long long lf = 0; static double lt = 0;
    if (A.total_frames != lf) { if (lt > 0 && A.t > lt) { ms.push_back(static_cast<float>((A.t - lt) * 1000.0)); if (ms.size() > 600) ms.erase(ms.begin(), ms.begin() + 100); } lt = A.t; lf = A.total_frames; }
    if (A.t >= next) {
        next = A.t + 1.0; sysinfo_poll(si); gpu = gpu_name(); drv = gfx::driver_version();
        if (!ms.empty()) { std::vector<float> v = ms; std::sort(v.begin(), v.end()); double sum = 0; for (float x : v) sum += x; avg = static_cast<float>(1000.0 * static_cast<double>(v.size()) / sum); const std::size_t k = v.size() * 99 / 100; low = 1000.f / std::max(0.01f, v[std::min(k, v.size() - 1)]); worst = v.back(); }
    }
    char b[128]; std::vector<std::string> rows; auto put = [&](const char* f, auto... x) { std::snprintf(b, sizeof b, f, x...); rows.push_back(b); };
    const std::string api = std::string(gfx::backend_name()) + (mode > 1 && !drv.empty() ? "  driver " + drv : "");
    rows.push_back(api);
    if (mode == 1) {
        put("FPS: %d", static_cast<int>(A.fps + 0.5));
        if (si.ram_total > 0) put("%.1f/%.1fGB", si.ram_used, si.ram_total); else rows.push_back("RAM ?");
        rows.push_back(platform_name()); rows.push_back(gpu);
    } else {
        rows.push_back(gpu);
        put("FPS %d  (avg %.0f, 1%% low %.0f)  %.1f ms", static_cast<int>(A.fps + 0.5), static_cast<double>(avg), static_cast<double>(low), A.fps > 0.1 ? 1000.0 / A.fps : 0.0);
        if (si.cpu_sys >= 0 && si.cpu_app >= 0) put("CPU %.0f%%  (game %.0f%%)", si.cpu_sys, si.cpu_app); else if (si.cpu_app >= 0) put("CPU game %.0f%% of %d cores", si.cpu_app, si.cores);
        if (si.ram_total > 0) put("RAM %.1f/%.1f GB  (game %.2f GB)", si.ram_used, si.ram_total, std::max(0.0, si.ram_app));
        if (si.vram_total > 0) put("VRAM %.1f/%.1f GB  GPU %.0f%%", si.vram_used, si.vram_total, std::max(0.0, si.gpu_load));
        std::string t; auto deg = [&](const char* n, double v) { if (v > 0) { std::snprintf(b, sizeof b, "%s%s %.0f C", t.empty() ? "" : "  ", n, v); t += b; } }; deg("CPU", si.temp_cpu); deg("GPU", si.temp_gpu); deg("Battery", si.temp_battery);
        if (si.thermal > 0) { std::snprintf(b, sizeof b, "%sheat %.0f%%", t.empty() ? "" : "  ", si.thermal * 100.0); t += b; }
        if (!t.empty()) rows.push_back(t);
        const gfx::Stats g = gfx::last_stats();
        put("%s  %dx%d%s", platform_name(), A.w, A.h, gfx::render_scale() < 0.995f ? (" 3D " + std::to_string(static_cast<int>(gfx::render_scale() * 100.f + 0.5f)) + "%").c_str() : "");
        put("%zu draws  %zuk tris  %zu culled", g.draws, g.tris / 1000, g.culled);
        (void)worst;
    }
    if (lower_ascii(A.cfg.get("PerfHudLayout", "vertical")) == "horizontal") { std::string l; for (const std::string& r : rows) l += (l.empty() ? "" : "  |  ") + r; rows.assign(1, l); }
    // a interface e desenhada num espaco de 1024x768 escalado e centrado: o canto da JANELA em coordenadas da interface
#if defined(__ANDROID__)
    const float mdef = 28.f;                                       // cantos arredondados e o recorte da camera
#else
    const float mdef = 6.f;
#endif
    const int m = static_cast<int>(setting("PerfHudMargin", mdef)); float vx0, vy0, vx1, vy1; A.gl->to_virtual(m, m, vx0, vy0); A.gl->to_virtual(A.w - m, A.h - m, vx1, vy1);
    const float k = 1.f / std::max(0.5f, A.gl->scale());            // texto do mesmo tamanho na tela em qualquer resolucao
    float px = font_px(11) * std::max(1.f, A.gl->scale()) * k * std::clamp(setting("PerfHudSize", 100.f) / 100.f, 0.5f, 3.f); float wmax = 0;
    auto width = [&] { wmax = 0; for (const std::string& r : rows) wmax = std::max(wmax, A.gl->text_width("Arial", px, r)); };
    width(); if (wmax > vx1 - vx0 - 8 * k) { px *= (vx1 - vx0 - 8 * k) / wmax; width(); }
    const float line = px + 3.f * k, H = line * static_cast<float>(rows.size());
    const std::string pos = lower_ascii(A.cfg.get("PerfHudPos", "tr")); const bool left = pos.find('l') != std::string::npos, bottom = pos.find('b') != std::string::npos;
    const float x = left ? vx0 : vx1, y0 = bottom ? vy1 - H - 2.f * k : vy0;
    A.gl->rect(left ? x - 4.f * k : x - wmax - 10.f * k, y0 - 2.f * k, left ? x + wmax + 10.f * k : x + 4.f * k, y0 + H + 4.f * k, 0, 0, 0, 0.5f);
    if (!left && !bottom) g_hud_bottom = y0 + H + 6.f * k;
    static const std::uint8_t col[4] = {150, 235, 140, 255};
    for (std::size_t i = 0; i < rows.size(); ++i) A.gl->text("Arial", px, x, y0 + line * static_cast<float>(i), rows[i], col, left ? 0 : 2);
}

void center_screen(GuiScreen* s) {
    if (!s || s->file().roots.empty()) return;
    const IRect& r = s->file().roots[0]->rect;
    s->offset_x = std::floor((1024.f - static_cast<float>(r.w())) * 0.5f) - static_cast<float>(r.x0);
    s->offset_y = std::floor((768.f - static_cast<float>(r.h())) * 0.5f) - static_cast<float>(r.y0);
}

// ------------------------------------------------------------------------------------------------ MessageBox (MessageBox.int)
// botoes: 1 = so "DONE" (btn2); 2 = "YES" (btn1) e "NO" (btn3). O callback recebe 1 (YES), 2 (DONE) ou 3 (NO).
void message(const std::string& cp1252_text, int buttons, std::function<void(int)> cb = nullptr) {
    GuiScreen* m = scr("MessageBox");
    if (!m) { A.toast = cp1252_text; A.toast_until = A.t + 4; if (cb) cb(buttons == 1 ? 2 : 3); return; }
    m->set_text("lblMessage", cp1252_text);
    m->set_hidden("winButton1", buttons != 2);
    m->set_hidden("winButton3", buttons != 2);
    m->set_hidden("winButton2", buttons != 1);
    center_screen(m);
    A.msg_open = true;
    A.msg_cb = std::move(cb);
    A.audio.sfx("f3_messagebox_open");
    {   // v21: o log e todo UTF-8 (antes as mensagens saiam em cp1252 e os acentos viravam "n\xef\xbf\xbdo" no log)
        const int n = MultiByteToWideChar(1252, 0, cp1252_text.data(), static_cast<int>(cp1252_text.size()), nullptr, 0);
        std::wstring wtxt(static_cast<std::size_t>(std::max(0, n)), L'\0');
        if (n > 0) MultiByteToWideChar(1252, 0, cp1252_text.data(), static_cast<int>(cp1252_text.size()), wtxt.data(), n);
        LOGF("mensagem: %s", narrow(wtxt).c_str());
    }
}
void close_message(int which) {
    A.msg_open = false;
    A.audio.sfx("f3_messagebox_close");
    auto cb = std::move(A.msg_cb);
    A.msg_cb = nullptr;
    if (cb) cb(which);
}

// ------------------------------------------------------------------------------------------------ camera e matrizes
M4 perspective(float fovy_deg, float aspect, float n, float f) {
    M4 r{};
    const float t = 1.f / std::tan(fovy_deg * kPi / 360.f);
    r.m[0] = -t / aspect;                  // X espelhado: o mundo da demo e de mao esquerda (Direct3D)
    r.m[5] = t; r.m[10] = (f + n) / (n - f); r.m[11] = -1; r.m[14] = 2 * f * n / (n - f);
    return r;
}
M4 look_at(const float e[3], const float c[3]) {
    float F[3] = {c[0] - e[0], c[1] - e[1], c[2] - e[2]};
    float l = std::sqrt(F[0] * F[0] + F[1] * F[1] + F[2] * F[2]); if (l < 1e-6f) l = 1;
    for (float& v : F) v /= l;
    float S[3] = {F[1] * 0 - F[2] * 1, F[2] * 0 - F[0] * 0, F[0] * 1 - F[1] * 0};          // F x up(0,1,0)
    l = std::sqrt(S[0] * S[0] + S[1] * S[1] + S[2] * S[2]); if (l < 1e-6f) { S[0] = 1; S[1] = S[2] = 0; l = 1; }
    for (float& v : S) v /= l;
    const float U[3] = {S[1] * F[2] - S[2] * F[1], S[2] * F[0] - S[0] * F[2], S[0] * F[1] - S[1] * F[0]};
    M4 r{};
    r.m[0] = S[0]; r.m[4] = S[1]; r.m[8] = S[2];
    r.m[1] = U[0]; r.m[5] = U[1]; r.m[9] = U[2];
    r.m[2] = -F[0]; r.m[6] = -F[1]; r.m[10] = -F[2];
    r.m[12] = -(S[0] * e[0] + S[1] * e[1] + S[2] * e[2]);
    r.m[13] = -(U[0] * e[0] + U[1] * e[1] + U[2] * e[2]);
    r.m[14] = (F[0] * e[0] + F[1] * e[1] + F[2] * e[2]);
    r.m[15] = 1;
    return r;
}
bool project(const float p[3], float& sx, float& sy) {
    float v[4], c[4];
    for (int r = 0; r < 4; ++r) v[r] = A.view.m[r] * p[0] + A.view.m[4 + r] * p[1] + A.view.m[8 + r] * p[2] + A.view.m[12 + r];
    for (int r = 0; r < 4; ++r) c[r] = A.proj.m[r] * v[0] + A.proj.m[4 + r] * v[1] + A.proj.m[8 + r] * v[2] + A.proj.m[12 + r] * v[3];
    if (c[3] <= 0.01f) return false;
    sx = (c[0] / c[3] * 0.5f + 0.5f) * static_cast<float>(A.w);
    sy = (1.f - (c[1] / c[3] * 0.5f + 0.5f)) * static_cast<float>(A.h);
    return true;
}

void orbit_eye(const OrbitCam& c, float eye[3], float tgt[3]) {
    const float az = c.az * kPi / 180.f, el = c.el * kPi / 180.f;
    const float f[3] = {std::sin(az) * std::cos(el), -std::sin(el), std::cos(az) * std::cos(el)};
    tgt[0] = c.tx; tgt[1] = c.ty; tgt[2] = c.tz;
    const float d = c.dist > 0.001f ? c.dist : 0.f;
    if (d > 0) { for (int k = 0; k < 3; ++k) eye[k] = tgt[k] - f[k] * d; }
    else { for (int k = 0; k < 3; ++k) { eye[k] = tgt[k]; tgt[k] = eye[k] + f[k] * 10.f; } }     // distancia 0 (menu): a camera FICA no alvo e olha na direcao
}

void set_3d(const OrbitCam& c, float znear, float zfar, const MapData* env_map) {
    glViewport(0, 0, A.w, A.h);
    std::uint8_t bg[3] = {0, 0, 0};
    const bool use_fog = A.fog && env_map && env_map->has_env && env_map->env_f[1] > env_map->env_f[0] && env_map->env_f[0] > 0;
    // cor A do cabecalho do mapa = fundo (hipotese) no menu e no navegador. v23.3: no JOGO o original mostra preto alem da borda do mapa
    // (Wine, comeco do Junktown com a camera da demo), entao o fundo do mapa do jogo e preto.
    if (env_map && env_map->has_env && env_map != &A.game_map.map()) for (int k = 0; k < 3; ++k) bg[k] = env_map->env_a[k];
    glClearColor(bg[0] / 255.f, bg[1] / 255.f, bg[2] / 255.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    if (A.msaa) glEnable(0x809D /* GL_MULTISAMPLE */);
    float eye[3], tgt[3];
    orbit_eye(c, eye, tgt);
    bool fp_view = false;
    if (&c == &A.cam && A.fp && A.mode == Mode::Game) {                       // v22.3: primeira pessoa: olho na cabeca do jogador
        if (const LiveActor* P = player_actor()) {
            const float hh = std::max(3.f, P->a.height) * 0.92f;
            eye[0] = P->a.pos[0]; eye[1] = P->a.pos[1] + hh; eye[2] = P->a.pos[2];
            const float cp_ = std::cos(A.fp_pitch);
            tgt[0] = eye[0] + std::sin(A.fp_yaw) * cp_; tgt[1] = eye[1] + std::sin(A.fp_pitch); tgt[2] = eye[2] + std::cos(A.fp_yaw) * cp_;
            fp_view = true;
        }
    }
    // FOV vertical do jogo, largura cresce com a tela (widescreen "Hor+"): nada some dos lados em 16:9
    const float aspect = A.h > 0 ? static_cast<float>(A.w) / static_cast<float>(A.h) : 1.f;
    float vfov = c.fov;
    if (&c == &A.menu_cam && aspect > 4.f / 3.f) {
        // v21: o menu original e 4:3; em tela larga, mostrar mais dos lados revela o "limbo" sem mapa (print do autor). Mantem a abertura
        // HORIZONTAL do 4:3 e corta em cima/embaixo ("Vert-"): o enquadramento dos personagens e do vagao fica o do original.
        const float hx = std::tan(c.fov * 0.5f * kPi / 180.f) * (4.f / 3.f);
        vfov = 2.f * std::atan(hx / aspect) * 180.f / kPi;
    }
    if (fp_view) { vfov = setting("FirstPersonFOV", 70.f); znear = 0.3f; }
    A.proj = perspective(vfov, aspect, znear, zfar);
    A.view = look_at(eye, tgt);
    std::memcpy(A.eye, eye, sizeof A.eye);
    gfx::set_camera(A.view.m, A.eye);                                          // v23.1: a frente grafica precisa da camera para a luz
    {   // v22.3: diagnostico (uma vez por modo): onde a camera olha
        static int logged_mode = -1; static float logged_fov = -1, logged_dist = -1;
        if ((logged_mode != static_cast<int>(A.mode) || std::fabs(logged_fov - vfov) > 0.5f || std::fabs(logged_dist - c.dist) > 1.f) && &c == &A.cam) { logged_mode = static_cast<int>(A.mode); logged_fov = vfov; logged_dist = c.dist;
            GLfloat pm[16]; GLint vp[4]; glMatrixMode(GL_PROJECTION); glLoadMatrixf(A.proj.m); glGetFloatv(GL_PROJECTION_MATRIX, pm); glGetIntegerv(GL_VIEWPORT, vp);
            LOGF("camera 3D: olho (%.1f, %.1f, %.1f) alvo (%.1f, %.1f, %.1f) fov %.1f aspecto %.2f perto %.1f longe %.0f | janela %dx%d | GL proj %.3f %.3f viewport %d %d %d %d", eye[0], eye[1], eye[2], tgt[0], tgt[1], tgt[2], vfov, aspect, znear, zfar, A.w, A.h, pm[0], pm[5], vp[0], vp[1], vp[2], vp[3]); }
    }
    glMatrixMode(GL_PROJECTION); glLoadMatrixf(A.proj.m);
    glMatrixMode(GL_MODELVIEW); glLoadMatrixf(A.view.m);
    if (use_fog) {
        const GLfloat fc[4] = {bg[0] / 255.f, bg[1] / 255.f, bg[2] / 255.f, 1.f};
        glEnable(GL_FOG);
        glFogi(GL_FOG_MODE, GL_LINEAR);
        glFogfv(GL_FOG_COLOR, fc);
        // a neblina do mapa conta a partir do alvo da camera (a camera tatica fica 350 unidades longe)
        glFogf(GL_FOG_START, c.dist + env_map->env_f[0]);
        glFogf(GL_FOG_END, c.dist + env_map->env_f[1]);
    } else glDisable(GL_FOG);
}

void clamp_camera() {
    const MapData& m = A.game_map.map();
    float x0, x1, z0, z1;
    const bool default_cam = m.camera[0] == 0 && m.camera[1] == 1000 && m.camera[2] == 1000 && m.camera[3] == 0;
    if (m.has_camera && !default_cam) { x0 = m.camera[0]; z1 = m.camera[1]; x1 = m.camera[2]; z0 = m.camera[3]; }   // ECAM (xmin, zmax, xmax, zmin): hipotese
    else { float mn[3], mx[3]; if (!A.game_map.bounds(mn, mx)) return; x0 = mn[0]; x1 = mx[0]; z0 = mn[2]; z1 = mx[2]; }
    if (x0 > x1) std::swap(x0, x1);
    if (z0 > z1) std::swap(z0, z1);
    A.cam.tx = std::clamp(A.cam.tx, x0, x1);
    A.cam.tz = std::clamp(A.cam.tz, z0, z1);
    A.cam.el = std::clamp(A.cam.el, A.lim.el_min, A.lim.el_max);      // v22.1: limites ANTES da pegada (antes vinham depois e o
    A.cam.fov = std::clamp(A.cam.fov, A.lim.fov_min, A.lim.fov_max);  // zoom aberto mostrava os cantos sem mapa)
    // v21: alem do alvo, a AREA VISIVEL tambem fica dentro do mapa. Os 4 cantos da tela sao projetados no chao (plano do alvo) e o alvo
    // e empurrado para dentro ate o "pegada" caber na caixa da geometria. Antes, perto da borda aparecia o fundo sem mapa ("limbo").
    const bool original_style = lower_ascii(A.cfg.get("CameraStyle", "original")) == "original";
    if (!original_style && !A.ground.empty() && A.w > 0 && A.h > 0) {    // (v23.3: so no estilo f3vb; o original deixa ver o preto fora do mapa)
        float gx0, gz0, gx1, gz1;
        A.ground.bounds(gx0, gz0, gx1, gz1);
        for (int it = 0; it < 24; ++it) {
            float eye[3], tgt[3];
            orbit_eye(A.cam, eye, tgt);
            float f[3] = {tgt[0] - eye[0], tgt[1] - eye[1], tgt[2] - eye[2]};
            const float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
            if (fl < 1e-4f) break;
            for (float& v : f) v /= fl;
            float r[3] = {f[2], 0.f, -f[0]};
            const float rl = std::sqrt(r[0] * r[0] + r[2] * r[2]);
            if (rl < 1e-4f) break;
            r[0] /= rl; r[2] /= rl;
            const float u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
            const float th = std::tan(A.cam.fov * 0.5f * kPi / 180.f), asp = static_cast<float>(A.w) / static_cast<float>(A.h);
            float mnx = 1e30f, mxx = -1e30f, mnz = 1e30f, mxz = -1e30f;
            bool ok = true;
            for (int c = 0; c < 4; ++c) {
                const float sx = (c & 1) ? 1.f : -1.f, sy = (c & 2) ? 1.f : -1.f;
                float d[3];
                for (int k = 0; k < 3; ++k) d[k] = f[k] + u[k] * th * sy + r[k] * th * asp * sx;
                if (d[1] > -1e-3f) { ok = false; break; }                 // canto acima do horizonte: nao da para limitar
                const float t = (A.cam.ty - eye[1]) / d[1];
                const float px = eye[0] + d[0] * t, pz = eye[2] + d[2] * t;
                mnx = std::min(mnx, px); mxx = std::max(mxx, px); mnz = std::min(mnz, pz); mxz = std::max(mxz, pz);
            }
            if (!ok) break;
            // v22.1: a pegada (com o giro da camera) maior que o mapa: fecha o zoom ate caber, em vez de mostrar o limbo nos cantos
            if ((mxx - mnx > gx1 - gx0 || mxz - mnz > gz1 - gz0) && A.cam.fov > 1.5f) { A.cam.fov *= 0.95f; continue; }
            float dx = 0, dz = 0;
            if (mxx - mnx >= gx1 - gx0) dx = 0.5f * (gx0 + gx1) - 0.5f * (mnx + mxx);
            else if (mnx < gx0) dx = gx0 - mnx; else if (mxx > gx1) dx = gx1 - mxx;
            if (mxz - mnz >= gz1 - gz0) dz = 0.5f * (gz0 + gz1) - 0.5f * (mnz + mxz);
            else if (mnz < gz0) dz = gz0 - mnz; else if (mxz > gz1) dz = gz1 - mxz;
            if (std::fabs(dx) < 1e-3f && std::fabs(dz) < 1e-3f) break;
            A.cam.tx += dx; A.cam.tz += dz;
        }
    }
    A.cam.el = std::clamp(A.cam.el, A.lim.el_min, A.lim.el_max);
    A.cam.fov = std::clamp(A.cam.fov, A.lim.fov_min, A.lim.fov_max);
    while (A.cam.az < 0) A.cam.az += 360.f;
    while (A.cam.az >= 360.f) A.cam.az -= 360.f;
}

// ------------------------------------------------------------------------------------------------ menu principal
void setup_menu_camera() {
    // sys.ini [Mainmenu]: target (0, 5.5, 0), azimuth 0, elevation 0, distance 0, fov 68, znear 1, zfar 10000 (valores da demo)
    A.menu_cam.tx = sysf("mainmenu.target x", 0.f);
    A.menu_cam.ty = sysf("mainmenu.target y", 5.5f);
    A.menu_cam.tz = sysf("mainmenu.target z", 0.f);
    A.menu_cam.az = sysf("mainmenu.azimuth", 0.f);
    A.menu_cam.el = sysf("mainmenu.elevation", 0.f);
    A.menu_cam.dist = sysf("mainmenu.distance", 0.f);
    A.menu_cam.fov = sysf("mainmenu.fov", 68.f);
    A.menu_znear = std::max(0.05f, sysf("mainmenu.znear", 1.f));
    A.menu_zfar = std::max(A.menu_znear + 1.f, sysf("mainmenu.zfar", 10000.f));
    LOGF("camera do menu (sys.ini): alvo (%.1f, %.1f, %.1f) azimute %.1f elevacao %.1f distancia %.1f fov %.1f", A.menu_cam.tx, A.menu_cam.ty, A.menu_cam.tz,
         A.menu_cam.az, A.menu_cam.el, A.menu_cam.dist, A.menu_cam.fov);
}

void draw_actors(std::vector<std::unique_ptr<LiveActor>>& v);
void draw_fx_models();

// ------------------------------------------------------------------------------------------------ v23.1: luz de verdade
// Lighting=realtime (padrao): o lightmap pre-renderizado do mapa e as sombras redondas saem; o shader faz PBR com o sol do mapa (a luz
// mais longe do centro, a mesma que o v20 usa para os personagens), sombra de verdade de tudo (mapa e personagens) num mapa de sombra
// vista do sol, as outras luzes do mapa (LGTD) e as luzes dos efeitos (fogo, consoles) como luzes pontuais, e o ambiente do cabecalho.
// Lighting=original: o lightmap da demo, como antes. Shadows = tamanho do mapa de sombra (0 = sem sombra).
bool realtime_light() { return lower_ascii(A.cfg.get("Lighting", "realtime")) == "realtime" && gfx::ready(); }
// v23.3: TextureCompression = auto (PC: BC1/BC3, Android: ASTC 4x4) | off (RGBA8) (map_render.h); o log diz o que a placa aceita e o que vai ser usado
void apply_texture_compression() {
#if defined(__ANDROID__)
    const std::string v = "auto";                       // v23.6: no Android e sempre ASTC 4x4, em qualquer GPU (pedido do autor)
#else
    const std::string v = lower_ascii(A.cfg.get("TextureCompression", "auto"));
#endif
    const int mode = v == "off" ? 1 : 0;
    set_texture_compression(mode);
    if (!gfx::ready()) return;
    Image probe_o, probe_a; probe_o.w = probe_o.h = probe_a.w = probe_a.h = 64; probe_o.rgba.assign(64 * 64 * 4, 255); probe_a.rgba = probe_o.rgba; probe_a.rgba[3] = 0;
    static bool cache_open = false;
    if (!cache_open) { cache_open = true; texcache_open(setting("TextureCache", 1.f) > 0.5f ? path_join(A.exe, "cache_textures") : std::string()); const TexCacheStats c = texcache_stats(); LOGF("texturas: cache em disco %s: %zu texturas, %.1f MB", setting("TextureCache", 1.f) > 0.5f ? "ligado" : "desligado", c.entries, static_cast<double>(c.bytes) / 1048576.0); }   // v24.1
    LOGF("texturas: compressao %s | a placa aceita BC1 %s, BC3 %s, ASTC 4x4 %s | opacas -> %s, com alfa -> %s", v.c_str(),
         gfx::supports_texture_format(gfx::TF_BC1) ? "sim" : "nao", gfx::supports_texture_format(gfx::TF_BC3) ? "sim" : "nao",
         gfx::supports_texture_format(gfx::TF_ASTC4x4) ? "sim" : "nao", tex_codec_name(texture_codec_for(probe_o)), tex_codec_name(texture_codec_for(probe_a)));
}
void world_lighting(const MapRenderer& R, const OrbitCam& c) {
    const MapData& m = R.map();
    gfx::LightRig rig;
    rig.realtime = realtime_light();
    if (!rig.realtime) { gfx::set_lights(rig); return; }
    const int ss = static_cast<int>(setting("Shadows", 2048.f));
    rig.shadows = ss >= 256;
    rig.shadow_size = std::clamp(ss, 512, 4096);
    // cores das luzes: 0..1 ou 0..255 conforme o arquivo
    float cmax = 0;
    for (const MapLight& l : m.lights) cmax = std::max({cmax, l.color[0], l.color[1], l.color[2]});
    const float cs = cmax > 2.f ? 1.f / 255.f : 1.f;
    // centro do mapa (como light_for): pelas entidades
    float ctr[3] = {0, 0, 0}, mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    for (const MapEntity& e : m.entities) for (int k = 0; k < 3; ++k) { mn[k] = std::min(mn[k], e.pos[static_cast<std::size_t>(k)]); mx[k] = std::max(mx[k], e.pos[static_cast<std::size_t>(k)]); }
    if (!m.entities.empty()) for (int k = 0; k < 3; ++k) ctr[k] = (mn[k] + mx[k]) * 0.5f;
    const MapLight* sun = nullptr;
    float best = 0;
    for (const MapLight& l : m.lights) {
        float d = 0;
        for (int k = 0; k < 3; ++k) d += (l.pos[static_cast<std::size_t>(k)] - ctr[k]) * (l.pos[static_cast<std::size_t>(k)] - ctr[k]);
        if (d > best) { best = d; sun = &l; }
    }
    // o sol: a luz mais longe do centro, se estiver bem ACIMA do mapa (nas minas a mais longe e uma lampada no fim do tunel);
    // mapa sem luzes (os canions) = ao ar livre com o sol padrao do Junktown
    float sd[3] = {0, 1, 0};
    bool outdoor = false;
    if (sun && best > 100.f * 100.f) {
        float n = 0;
        for (int k = 0; k < 3; ++k) { sd[k] = sun->pos[static_cast<std::size_t>(k)] - ctr[k]; n += sd[k] * sd[k]; }
        n = std::sqrt(n);
        for (float& x : sd) x /= n;
        outdoor = sd[1] > 0.3f;
    }
    if (m.lights.empty()) { sun = nullptr; outdoor = true; sd[0] = 0.48f; sd[1] = 0.70f; sd[2] = 0.53f; }
    if (outdoor) {
        for (int k = 0; k < 3; ++k) {
            rig.sun_dir[k] = sd[k];
            rig.sun_color[k] = sun ? std::clamp(sun->color[static_cast<std::size_t>(k)] * cs, 0.05f, 1.5f) : (k == 0 ? 1.f : k == 1 ? 0.93f : 0.75f);
        }
        rig.sun_intensity = setting("SunIntensity", 2.6f);
    } else {                                                         // interior (Vault): luz de cima, fraca, so para as sombras de contato
        rig.sun_dir[0] = 0.25f; rig.sun_dir[1] = 1.f; rig.sun_dir[2] = 0.15f;
        rig.sun_color[0] = 0.85f; rig.sun_color[1] = 0.9f; rig.sun_color[2] = 1.f;
        rig.sun_intensity = setting("SunIntensity", 2.6f) * 0.35f;
    }
    float amb[3] = {0.45f, 0.45f, 0.5f};
    if (m.has_env) for (int k = 0; k < 3; ++k) amb[k] = std::clamp(m.env_a[k] * 1.25f / 255.f, 0.25f, 1.0f);
    const float ak = setting("AmbientLight", 0.55f) * (outdoor ? 1.f : 1.25f);
    for (int k = 0; k < 3; ++k) { rig.sky[k] = amb[k] * ak; rig.ground[k] = amb[k] * ak * 0.55f; }
    // luzes pontuais: as do mapa (menos o sol) e as dos efeitos
    for (const MapLight& l : m.lights) {
        if (outdoor && &l == sun) continue;
        {
            gfx::PointLight p;
            for (int k = 0; k < 3; ++k) { p.pos[k] = l.pos[static_cast<std::size_t>(k)]; p.color[k] = std::clamp(l.color[static_cast<std::size_t>(k)] * cs, 0.f, 2.f); }
            p.radius = setting("MapLightRadius", 28.f);
            p.intensity = setting("MapLightIntensity", 3.f);
            rig.points.push_back(p);
        }
    }
    if (A.vfx_on && &m == &A.game_map.map())
        for (const VfxLightOut& o : A.fx_lights) {
            if (o.range <= 0.f) continue;
            gfx::PointLight p;
            for (int k = 0; k < 3; ++k) { p.pos[k] = o.pos[k]; p.color[k] = o.rgb[k]; }
            p.radius = o.range * 1.2f;
            p.intensity = 4.f;
            rig.points.push_back(p);
        }
    // area com sombra: em volta do alvo da camera, do tamanho do que aparece na tela
    rig.focus[0] = c.tx; rig.focus[1] = c.ty; rig.focus[2] = c.tz;
    const float half_h = c.dist * std::tan(c.fov * 0.5f * kPi / 180.f);
    const float aspect = A.h > 0 ? static_cast<float>(A.w) / static_cast<float>(A.h) : 1.6f;
    rig.shadow_radius = std::clamp(half_h * aspect * 1.35f, 25.f, 160.f);
    if (A.fp && &c == &A.cam) { rig.focus[0] = A.eye[0]; rig.focus[1] = A.eye[1]; rig.focus[2] = A.eye[2]; rig.shadow_radius = 60.f; }
    // exposicao do mapa: o brilho medio do original (lightmap x2) dividido pela luz media que esta montagem da nos triangulos do mapa
    // (sol x |N.L| x 0,8 de "fora da sombra" + ambiente + um tanto das luzes pontuais). Fica guardada por mapa; Exposure ajusta a mao.
    static std::string cal_map;
    static float cal_exp = 1.f, cal_target = 0, cal_est = 0;
    if (cal_map != m.name) {
        cal_map = m.name;
        const float sun_lum = 0.2126f * rig.sun_color[0] + 0.7152f * rig.sun_color[1] + 0.0722f * rig.sun_color[2];
        const float ndl = R.mean_ndl(rig.sun_dir);
        const float amb = 0.5f * ((0.2126f * rig.sky[0] + 0.7152f * rig.sky[1] + 0.0722f * rig.sky[2]) + (0.2126f * rig.ground[0] + 0.7152f * rig.ground[1] + 0.0722f * rig.ground[2]));
        const float pts = std::min(0.6f, 0.02f * static_cast<float>(std::min<std::size_t>(rig.points.size(), 16)));
        cal_est = rig.sun_intensity * sun_lum * ndl * 0.8f + amb + pts;
        cal_target = R.light_level();
        cal_exp = cal_target > 0.f && cal_est > 1e-3f ? std::clamp(cal_target / cal_est * setting("ExposureBias", 1.75f), 0.35f, 3.f) : 1.f;
    }
    rig.exposure = cal_exp * setting("Exposure", 1.f);
    gfx::set_lights(rig);
    static std::string logged;
    if (logged != m.name) {
        logged = m.name;
        LOGF("luz de verdade em '%s': %s | sol dir (%.2f, %.2f, %.2f) cor (%.2f, %.2f, %.2f) x %.1f | %zu luzes pontuais (%zu do mapa) | ambiente (%.2f, %.2f, %.2f) | sombra %s"
             " | exposicao %.2f (original %.2f / estimado %.2f)",
             m.name.c_str(), outdoor ? "externo" : "interno", rig.sun_dir[0], rig.sun_dir[1], rig.sun_dir[2], rig.sun_color[0], rig.sun_color[1], rig.sun_color[2],
             rig.sun_intensity, rig.points.size(), m.lights.size(), rig.sky[0], rig.sky[1], rig.sky[2], rig.shadows ? std::to_string(rig.shadow_size).c_str() : "desligada",
             cal_exp, cal_target, cal_est);
    }
}

void render_menu_scene() {
    if (!A.menu_ok) {
        glViewport(0, 0, A.w, A.h);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        A.gl->begin(A.w, A.h);
        A.gl->image("f3_front_end.tga", 0, 0, 1024, 768);              // fundo 2D da demo, se o mapa 3D nao abrir
        A.gl->end();
        return;
    }
    set_3d(A.menu_cam, A.menu_znear, A.menu_zfar, &A.menu_map.map());
    A.menu_map.sky_time = static_cast<float>(A.t);
    A.menu_map.sky_u_per_s = setting("SkyScrollU", 0.0054f);     // nuvens: ~34 px em 7,5 s a 800x600 no original (docs/JOGO.md)
    A.menu_map.sky_v_per_s = setting("SkyScrollV", 0.f);
    world_lighting(A.menu_map, A.menu_cam);
    gfx::set_draw_kind(gfx::KIND_WORLD); gfx::set_material(0.85f, 0.f);
    A.menu_map.draw(A.lightmaps, false);
    gfx::set_draw_kind(gfx::KIND_ACTOR); gfx::set_material(0.6f, 0.05f);
    draw_actors(A.menu_actors);
    gfx::set_draw_kind(gfx::KIND_EFFECT);
    glDisable(GL_FOG);
}

// v23: toca uma peca de musica pelo .pce (segmentos "start" uma vez, depois o "loop"); guarda o final para music_finish()
void play_piece(const std::string& piece) {
    std::vector<std::uint8_t> d;
    Pce pc;
    std::string err;
    std::vector<std::string> intro;
    std::string loop;
    if (A.vfs.read(piece, RT_PCE, d) && parse_pce(std::string(d.begin(), d.end()), pc, err)) {
        pc.plan(intro, loop, A.music_ending);
        LOGF("musica: %s.pce (%zu segmento(s) e o laco %s; final %s)", piece.c_str(), intro.size(), loop.c_str(), A.music_ending.c_str());
    } else {
        LOGF("musica: %s.pce nao lido (%s): uso MA1_A1, MA1_A2 + laco MA1_A3", piece.c_str(), err.c_str());
        intro = {"MA1_A1", "MA1_A2"}; loop = "MA1_A3"; A.music_ending = "MA1_END";
    }
    A.audio.music(intro, loop);
}
// o final da peca (MA1_END) toca uma vez no lugar do laco, em vez de cortar a musica no meio
void music_finish() {
    if (A.music_ending.empty()) { A.audio.stop_music(); return; }
    A.audio.music({A.music_ending}, std::string());
    LOGF("musica: final %s", A.music_ending.c_str());
    A.music_ending.clear();
}

void apply_quality() {                                     // v24: o que vale na hora (sem janela nova)
    gfx::set_render_scale(setting("RenderScale", 100.f) / 100.f);
    actor_gl_set_culling(setting("Culling", 1.f) > 0.5f);
    actor_gl_set_gpu(setting("GpuSkinning", 1.f) > 0.5f, setting("LOD", 1.f) > 0.5f);      // v24.1
    A.game_map.cull = A.menu_map.cull = A.br_mapr.cull = setting("Culling", 1.f) > 0.5f;
}
// v24: perfis de grafico. "auto" escolhe pela placa na primeira vez (Android); no PC o padrao e PC. custom = o que a pessoa mudou.
struct Profile { const char* key; const char* v[7]; };
constexpr const char* kProfKeys[7] = {"RenderScale", "MSAA", "Lighting", "Shadows", "Anisotropy", "Effects", "Depth16"};
const Profile kProfiles[] = {{"weak", {"60", "0", "original", "0", "1", "1", "1"}}, {"mobile", {"75", "2", "realtime", "1024", "4", "1", "0"}}, {"pc", {"100", "8", "realtime", "2048", "16", "1", "0"}}};
bool set_profile(const std::string& name) {
    for (const Profile& p : kProfiles) if (name == p.key) { for (int i = 0; i < 7; ++i) A.cfg.values[kProfKeys[i]] = p.v[i]; A.cfg.values["GraphicsProfile"] = name; LOGF("perfil de grafico: %s", p.key); return true; }
    return false;
}
std::string guess_profile() {                                      // pelo nome da placa e a versao do Vulkan
    const std::string g = lower_ascii(gfx::backend_info());
    auto has = [&](const char* t) { return g.find(t) != std::string::npos; };
    if (has("powervr") || has("mali-t") || has("mali-g31") || has("mali-g51") || has("mali-g52") || has("mali-g57 mc1") || has("adreno (tm) 5") || has("adreno (tm) 61") || has("adreno (tm) 60") || has("videocore") || has("vulkan 1.0")) return "weak";
#if defined(__ANDROID__)
    return "mobile";
#else
    return "pc";
#endif
}
void net_leave();
void enter_mainmenu() {
    net_leave();                                                     // v24.3
    A.mode = Mode::MainMenu;
    A.esc_open = false; A.panel = 0; A.dlg_open = false;
    // musica: a peca MA1 da demo (Sounds\PCE\MA1_PS2.pce: start MA1_A1, MA1_A2, loop MA1_A3, final MA1_END). Que ela toca no menu e
    // hipotese (o PlayMusic dos scripts nao e implementado no F3.exe: "PlayMusic() unimplemented").
    A.audio.stop_ambient();
    A.sounds.clear();
    play_piece("MA1_PS2");
    LOGF("== menu principal ==");
    // v21: o vagao "FALLOUT 3" CHEGA da direita para a esquerda (clipe Walk de 9,33 s do IT_MainMenu_boxcar, chamado pelo script
    // 00_MainMenu_Train com A_PlayAnim) e para; depois fica parado. Medido: centro vai de (30.8, 8.0) a (6.4, 23.3) no mapa.
    for (auto& L : A.menu_actors) {
        std::string sc = L->a.script;
        for (char& c : sc) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (sc.find("train") != std::string::npos && L->a.clip_index[AN_WALK] >= 0) {
            L->a.play(AN_WALK, static_cast<float>(A.t), false);
            LOGF("menu: %s chegando (animacao %s, %.2f s, script %s)", L->a.model.c_str(), L->a.clip_names[AN_WALK].c_str(), L->a.anim_length(AN_WALK), L->a.script.c_str());
        }
    }
}

// ------------------------------------------------------------------------------------------------ videos (v20)
// Os .mve da demo sao Bink 1. No Windows quem decodifica e a binkw32.dll da PROPRIA demo, num ajudante de 32 bits (video_helper32.cpp).
// v23: no Linux e no Android (e no Windows sem o ajudante) toca o .f3v convertido na primeira vez (start_video_conversion).
std::string f3v_path(const std::string& mve) {
    std::string base = mve;
    const std::size_t dot = base.rfind('.');
    if (dot != std::string::npos) base.resize(dot);
    return path_join(A.video_cache, base + ".f3v");
}

// Converte, numa thread, os .mve que ainda nao tem .f3v atualizado. Chamado no inicio; os videos esperam por ela (tela de progresso).
void start_video_conversion() {
    if (!A.video_native || A.demo_dir.empty()) return;
    const std::string movies = path_join(A.demo_dir, "Movies");
    std::vector<std::string> todo;
    for (const char* mv : {"IPlogo.mve", "BISlogo.mve"}) {
        const std::string src = path_join(movies, mv);
        if (file_exists(src) && !f3v_up_to_date(f3v_path(mv), src)) todo.push_back(mv);
    }
    if (todo.empty()) { LOGF("videos: .f3v prontos em %s (conversao ja feita)", A.video_cache.c_str()); return; }
    CreateDirectoryW(widen(A.video_cache).c_str(), nullptr);
    LOGF("videos: primeira vez nesta plataforma: convertendo %zu video(s) Bink para .f3v em %s", todo.size(), A.video_cache.c_str());
    A.video_conv_busy = true;
    A.video_conv_progress = 0.f;
    A.video_conv = std::thread([todo, movies] {
        std::string log;
        for (std::size_t i = 0; i < todo.size(); ++i) {
            { std::lock_guard<std::mutex> l(A.video_conv_m); A.video_conv_name = todo[i]; }
            const auto t0 = std::chrono::steady_clock::now();
            std::string err;
            const bool ok = convert_bink_to_f3v(path_join(movies, todo[i]), f3v_path(todo[i]), err, [&](float p) {
                A.video_conv_progress = (static_cast<float>(i) + p) / static_cast<float>(todo.size());
            });
            const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            char b[512];
            std::snprintf(b, sizeof b, "videos: %s -> %s: %s (%.1f s)\n", todo[i].c_str(), f3v_path(todo[i]).c_str(), ok ? "convertido" : err.c_str(), secs);
            log += b;
        }
        { std::lock_guard<std::mutex> l(A.video_conv_m); A.video_conv_log = log; }
        A.video_conv_busy = false;
    });
}

void video_conversion_finish() {
    if (A.video_conv.joinable() && !A.video_conv_busy) {
        A.video_conv.join();
        std::lock_guard<std::mutex> l(A.video_conv_m);
        std::size_t p = 0;
        while (p < A.video_conv_log.size()) {
            const std::size_t e = A.video_conv_log.find('\n', p);
            LOGF("%s", A.video_conv_log.substr(p, e - p).c_str());
            p = e == std::string::npos ? A.video_conv_log.size() : e + 1;
        }
        A.video_conv_log.clear();
    }
}

// v24.2
void video_next();
void bink_prepare(const std::string& name) {
    A.bink_busy = true; A.bink_wait = true; A.bink_cancel = false; A.bink_err.clear(); A.bink_pcm.clear(); A.bink_ch = 0; A.bink_data = std::make_shared<std::vector<std::uint8_t>>();
    A.bink_th = std::thread([name] {
        std::string err; bink::File f; bink::Audio au;
        if (!A.ft || !A.ft->files().read(name, *A.bink_data, err) || !f.open(*A.bink_data, err)) A.bink_err = err.empty() ? "nao abriu" : err;
        else if (f.info().has_audio && au.init(f.info(), err)) {
            A.bink_ch = au.channels(); A.bink_rate = au.rate(); std::vector<float> o;
            for (std::uint32_t i = 0; i < f.info().frames && !A.bink_cancel; ++i) {
                const std::uint8_t *a = nullptr, *v = nullptr; std::size_t as = 0, vs = 0; o.clear();
                if (f.packet(i, a, as, v, vs) && as) au.decode(a, as, o, err);
                for (const float x : o) A.bink_pcm.push_back(static_cast<std::int16_t>(std::clamp(x, -1.f, 1.f) * 32767.f));
            }
        }
        A.bink_busy = false;
    });
}
void bink_begin() {                                                // a preparacao terminou: comeca (ou desiste, se a pessoa ja pulou)
    A.bink_th.join(); A.bink_wait = false; std::string err = A.bink_err;
    if (A.bink_cancel || !err.empty()) { if (!err.empty()) LOGF("video: %s", err.c_str()); video_next(); return; }
    if (!A.bink_pcm.empty() && !A.audio.muted()) A.audio.video_audio(A.bink_pcm, A.bink_ch, A.bink_rate);
    if (!A.video.start_bink(A.bink_data, err, [] { return A.audio.video_clock(); })) { LOGF("video: %s", err.c_str()); video_next(); return; }
    LOGF("video: %dx%d, %u quadros, %s", A.video.width(), A.video.height(), A.video.frames(), A.bink_pcm.empty() ? "sem som" : "com som"); A.bink_pcm.clear(); A.bink_pcm.shrink_to_fit();
}
void video_next() {
    if (A.bink_wait) return;
    if (A.video_native && A.video_conv_busy) return;          // ainda convertendo (a tela mostra o progresso)
    video_conversion_finish();
    A.audio.stop_video_audio();
    while (!A.video_queue.empty()) {
        const std::string mv = A.video_queue.front();
        A.video_queue.erase(A.video_queue.begin());
        A.bink_now = mv.rfind("ft:", 0) == 0;
        if (A.bink_now) { LOGF("video %s", mv.c_str()); A.video.stop(); bink_prepare(mv.substr(3)); return; }
        const std::string path = path_join(path_join(A.demo_dir, "Movies"), mv);
        if (!file_exists(path)) { LOGF("video %s: nao existe em %s", mv.c_str(), path.c_str()); continue; }
        std::string err;
        if (A.video_native) {
            const std::string fv = f3v_path(mv);
            F3vReader r;
            std::vector<std::int16_t> pcm;
            if (r.open(fv, err)) {
                if (r.header().audio_channels && !A.audio.muted() && r.read_audio(pcm)) A.audio.video_audio(pcm, static_cast<int>(r.header().audio_channels), r.header().audio_rate);
                r.close();
                if (A.video.start_native(fv, err, [] { return A.audio.video_clock(); })) {
                    LOGF("video %s: %dx%d, %u quadros (.f3v convertido do Bink, %s)", mv.c_str(), A.video.width(), A.video.height(), A.video.frames(), pcm.empty() ? "sem som" : "com som");
                    return;
                }
            }
            A.audio.stop_video_audio();
            LOGF("video %s: %s", mv.c_str(), err.c_str());
            continue;
        }
        if (A.video.start(A.video_helper, A.demo_dir, path, A.audio.muted(), err, A.hwnd, path_join(path_join(A.exe, "logs"), "video32_log.txt"),
                          setting("VideoWaveOut", 0.f) > 0.5f)) {
            LOGF("video %s: %dx%d, %u quadros (Bink da demo, pelo F3VBVideo32.exe)", mv.c_str(), A.video.width(), A.video.height(), A.video.frames());
            return;
        }
        LOGF("video %s: %s", mv.c_str(), err.c_str());
    }
    A.video.stop();
    A.video.release_gl();
    A.audio.stop_video_audio();
    auto cb = std::move(A.after_videos);
    A.after_videos = nullptr;
    if (cb) cb();
}

void play_videos(std::vector<std::string> list, std::function<void()> after) {
    if (!(!list.empty() && list[0].rfind("ft:", 0) == 0) && ((!A.video_native && A.video_helper.empty()) || A.demo_dir.empty())) {
        LOGF("videos: sem o ajudante F3VBVideo32.exe ao lado do F3VB.exe (ou sem a pasta da demo): pulados");
        if (after) after();
        return;
    }
    A.audio.stop_music();
    A.audio.stop_ambient();
    A.video_queue = std::move(list);
    A.after_videos = std::move(after);
    A.mode = Mode::Video;
    video_next();
}

void video_skip() {
    if (A.bink_wait) { A.bink_cancel = true; return; }
    if (A.video_native && A.video_conv_busy) return;          // a conversao da primeira vez nao pode ser pulada (leva poucos segundos)
    LOGF("video pulado");
    A.video.stop();
    A.audio.stop_video_audio();
    video_next();
}

// ------------------------------------------------------------------------------------------------ opcoes
constexpr int kSaveSlots = 10;
void scan_saves();
void select_slot(int i);
void open_options(int tab, Mode back) {
    if (!scr("Options")) { say("Tela de opções (Options.int) não carregou."); return; }
    A.options_back = back;
    A.opt_tab = std::clamp(tab, 0, TAB_COUNT - 1);
    if (back == Mode::Game) A.want_snap = true; else A.snap.clear();       // v22.2: foto do jogo para o quadro do LOAD/SAVE
    scan_saves();
    { int first = -1; for (int i = 0; i <= kSaveSlots && first < 0; ++i) if (A.slots[static_cast<std::size_t>(i)].used) first = i; select_slot(first >= 0 ? first : 1); }
    A.mode = Mode::Options; void refresh_dials(); refresh_dials();
    A.esc_open = false;
    LOGF("== opcoes (aba %s) ==", kTabInt[A.opt_tab]);
}
void close_options() { A.mode = A.options_back; LOGF("opcoes fechadas"); }

// sliders: pares "btnXRegion" (trilho) + "btnX" (cursor) nas paginas de opcoes
bool slider_names(GuiScreen* s, const std::string& name, std::string& base, GuiWidget*& region, GuiWidget*& thumb) {
    base = name;
    if (base.size() > 6 && lower_ascii(base.substr(base.size() - 6)) == "region") base = base.substr(0, base.size() - 6);
    region = s->find(base + "Region");
    thumb = s->find(base);
    return region && thumb && region != thumb;
}
void slider_set(GuiScreen* s, const std::string& base, float value) {
    GuiWidget* region = s->find(base + "Region");
    GuiWidget* thumb = s->find(base);
    if (!region || !thumb) return;
    value = std::clamp(value, 0.f, 1.f);
    const float range = static_cast<float>(region->rect.w() - thumb->rect.w());
    const float x = static_cast<float>(region->rect.x0) + value * std::max(0.f, range);
    s->set_offset(base, x - static_cast<float>(thumb->rect.x0), 0);
}
void slider_drag(float vx) {
    GuiScreen* s = A.slider_screen;
    if (!s) return;
    GuiWidget* region = s->find(A.slider + "Region");
    GuiWidget* thumb = s->find(A.slider);
    if (!region || !thumb) return;
    const float range = std::max(1.f, static_cast<float>(region->rect.w() - thumb->rect.w()));
    const float v = std::clamp((vx - s->offset_x - static_cast<float>(region->rect.x0) - thumb->rect.w() * 0.5f) / range, 0.f, 1.f);
    slider_set(s, A.slider, v);
    const std::string key = A.slider.size() > 3 ? A.slider.substr(3) : A.slider;      // "btnMusicVolume" -> "MusicVolume"
    set_setting(key, v);
    apply_volumes();
}
void apply_sliders() {
    for (int t = 0; t < TAB_COUNT; ++t) {
        GuiScreen* s = scr(kTabInt[t]);
        if (!s) continue;
        s->file().walk([&](GuiWidget& w, int) {
            if (w.kind != WidgetKind::Button) return;
            const std::string n = w.name;
            if (n.size() > 6 && lower_ascii(n.substr(n.size() - 6)) == "region") {
                const std::string base = n.substr(0, n.size() - 6);
                slider_set(s, base, setting(base.size() > 3 ? base.substr(3) : base, 0.6f));
            }
        });
    }
}

// ------------------------------------------------------------------------------------------------ criacao de personagem
// Listas de aparencia (7 colunas, 6 linhas visiveis, setas para rolar). Nomes = textos do .stf; conteudo = as pecas de modelo de homem da demo
// (Critters: HumM*_Hai*, Mus*, Bea*, Pon*...) e as peles Skin_HumM_*. A rolagem inicial reproduz o print do original. Trocar a aparencia
// de verdade depende dos modelos 3D (v21); aqui a lista so rola.
const std::vector<std::uint32_t>& appearance_list(int col) {
    static const std::vector<std::uint32_t> L[8] = {
        {},
        {197, 198, 199, 200},                                                              // Body Type: Normal, Heavy, Strong, Wiry
        {201, 202, 203, 204, 205, 206, 207, 208, 209, 210, 211, 212, 213, 214, 215, 216, 217, 218},   // Skin Color: Black 1 .. Yellow 3
        {219, 220, 223, 226, 229, 230, 231, 232, 233, 235, 236, 237},                      // Hairstyle: Afro, Bald, Bowl, Crown, Greaser, Long, Military...
        {7, 1458, 1459},                                                                   // Ponytail: None, Ponytail 1, Ponytail 2
        {241, 240, 242, 243, 244, 245, 247, 1843, 248},                                    // Mustache: Full, Fu Manchu, Goatee, Guvner, Handlebar, Hermit, Mutton, Small, Stubble
        {238, 241, 240, 242, 243, 245, 248},                                               // Beard: Amish, Full, Fu Manchu, Goatee, Guvner, Hermit, Stubble
        {252, 250, 251, 253, 254, 3077}};                                                  // Hair Color: Brown, Black, Blonde, Red, White, Grey Brown
    return L[col >= 1 && col <= 7 ? col : 0];
}

void refresh_appearance(GuiScreen* s) {
    for (int col = 1; col <= 7; ++col) {
        const auto& L = appearance_list(col);
        const int maxoff = std::max(0, static_cast<int>(L.size()) - 6);
        A.app_off[col] = std::clamp(A.app_off[col], 0, maxoff);
        for (int row = 1; row <= 6; ++row) {
            const std::size_t i = static_cast<std::size_t>(A.app_off[col] + row - 1);
            const std::string id = std::to_string(col) + std::to_string(row);
            s->set_text("lblAppearance" + id, i < L.size() ? stf1(L[i]) : std::string());
            s->set_checked("btnAppearance" + id, i < L.size() && A.pc.look[static_cast<std::size_t>(col)] == static_cast<int>(i));
            s->set_hidden("btnAppearance" + id, i >= L.size());
        }
    }
}

// v20: escolha da aparencia -> pecas de modelo da demo (Critters\G3D_Model\HumMNor_HaiAfro.b3d...). O nome da peca sai do texto do .stf
// ("Afro" -> HaiAfro, "Ponytail 1" -> PonPonytail1, "Mutton" -> MusMuttonChops), a pele de Skin_HumM_<Cor><NN>_LG.tga e a cor do
// cabelo das texturas <Peca>_<cor>_LG.tga. Medido nos nomes dos arquivos da demo; a ligacao lista->arquivo e a obvia (hipotese razoavel).
ActorLook look_of(const Character& c) {
    ActorLook L;
    L.set_sex = true; L.female = c.female;
    auto pick = [&](int col) -> std::string {
        const int i = c.look[static_cast<std::size_t>(col)];
        const auto& list = appearance_list(col);
        if (i < 0 || i >= static_cast<int>(list.size())) return std::string();
        std::string t = stf1(list[static_cast<std::size_t>(i)]), o;
        for (char ch : t) if (ch != ' ') o.push_back(ch);
        return o.empty() ? std::string("?") : o;
    };
    static const char* kBody[4] = {"Nor", "Fat", "Str", "Wir"};
    if (c.look[1] >= 0 && c.look[1] < 4) L.body = kBody[c.look[1]];
    if (std::string sk = pick(2); !sk.empty() && sk.size() >= 2 && std::isdigit(static_cast<unsigned char>(sk.back()))) {
        L.skin = sk.substr(0, sk.size() - 1) + "0" + sk.substr(sk.size() - 1);          // "Tan1" -> "Tan01"
    }
    const std::string model = std::string("Hum") + (c.female ? "F" : "M") + (L.body.empty() ? "Nor" : L.body);
    auto part = [&](const std::string& slot, std::string name) -> std::string {
        if (name.empty() || name == "None" || name == "?") return std::string();
        for (const std::string& cand : {slot + name, slot + name + "Chops"})
            if (A.vfs.find(model + "_" + cand, RT_MODEL) || A.vfs.find(model.substr(0, 4) + "Nor_" + cand, RT_MODEL)) return cand;
        return slot + name;
    };
    if (c.look[3] >= 0) L.slots["Hai"] = part("Hai", pick(3));
    if (c.look[4] >= 0) L.slots["Pon"] = part("Pon", pick(4));
    if (c.look[5] >= 0) L.slots["Mus"] = part("Mus", pick(5));
    if (c.look[6] >= 0) L.slots["Bea"] = part("Bea", pick(6));
    if (c.female) { L.slots["Mus"] = ""; L.slots["Bea"] = ""; }   // a demo nao tem bigode/barba para HumF*
    static const char* kHair[6] = {"brown", "black", "blonde", "red", "white", "brownGrey"};
    if (c.look[7] >= 0 && c.look[7] < 6) L.hair_color = kHair[c.look[7]];
    return L;
}

std::string look_key(const ActorLook& L) {
    std::string k = L.body + "|" + (L.female ? "F" : "M") + "|" + L.skin + "|" + L.hair_color;
    for (const auto& kv : L.slots) k += "|" + kv.first + "=" + kv.second;
    return k;
}

// dica (titulo, descricao e imagem) do widget sob o mouse: campos da dica do .int (titulo = id do .stf, descricao = outro id, imagem)
void set_chargen_tip(GuiScreen* s, const GuiWidget* w) {
    A.cg_tip = w;
    s->set_text("lblToolTipTitle", w && w->tip_text > 0 ? stf1(static_cast<std::uint32_t>(w->tip_text)) : std::string());
    s->set_text("lblToolTip", w && w->tip_a > 0 ? stf1(static_cast<std::uint32_t>(w->tip_a)) : std::string());
    if (w && !w->tip_texture.empty()) { s->set_hidden("picToolTip", false); s->set_image("picToolTip", w->tip_texture); }
    else s->set_hidden("picToolTip", true);
}

const GuiWidget* tip_widget_at(GuiScreen* s, float x, float y) {
    const GuiWidget* best = nullptr;
    s->file().walk([&](GuiWidget& w, int) {
        if (s->is_hidden(&w) || w.tip_text <= 0) return;
        if (x >= w.rect.x0 && x < w.rect.x1 && y >= w.rect.y0 && y < w.rect.y1) best = &w;   // o mais fundo (ultimo na ordem) ganha
    });
    return best;
}

void refresh_chargen() {
    GuiScreen* s = scr("CharacterGeneration");
    if (!s) return;
    Character& c = A.pc;
    for (int k = 0; k < SPECIAL_COUNT; ++k) {
        const std::string code = special_code(k);
        const int v = c.special[static_cast<std::size_t>(k)];
        s->set_image("win" + code + "10", "f3_digit_" + std::to_string(v / 10) + ".tga");
        s->set_image("win" + code + "1", "f3_digit_" + std::to_string(v % 10) + ".tga");
        s->set_text("lbl" + code, stf1(static_cast<std::uint32_t>(Character::descriptor_text_id(v))));
        s->set_disabled("btn" + code + "+", A.chargen_view || c.points <= 0 || v >= Character::kMaxStat);
        s->set_disabled("btn" + code + "-", A.chargen_view || v <= Character::kMinStat);
    }
    s->set_image("winCharPoints10", "f3_digit_" + std::to_string(c.points / 10) + ".tga");
    s->set_image("winCharPoints1", "f3_digit_" + std::to_string(c.points % 10) + ".tga");
    const int left = c.tags_needed() - static_cast<int>(c.tags.size());
    s->set_image("winTagSkills10", "f3_digit_" + std::to_string(left / 10) + ".tga");
    s->set_image("winTagSkills1", "f3_digit_" + std::to_string(left % 10) + ".tga");
    for (int k = 1; k <= Character::kSkills; ++k) {           // colunas "Base" e "Total" sem "%" (como no print do original)
        s->set_text("lblSkill" + std::to_string(k) + "b", std::to_string(c.skill_base(k)));
        s->set_text("lblSkill" + std::to_string(k) + "c", std::to_string(c.skill_total(k)));
        s->set_checked("btnSkill" + std::to_string(k), c.tags.count(k) > 0);
        // v23.3: pericia marcada em cinza-azulado, como no original (medido no Wine: (123,149,155); as outras no verde do .int)
        for (const char* suf : {"", "b", "c"}) {
            if (c.tags.count(k)) s->set_text_color("lblSkill" + std::to_string(k) + suf, 123, 149, 155);
            else s->set_text_color("lblSkill" + std::to_string(k) + suf, 0, 0, 0, 0);
        }
    }
    for (int k = 1; k <= 14; ++k) s->set_text("lblDerivedStat" + std::to_string(k) + "b", c.derived(k));
    for (int a = 1; a <= 2; ++a) for (int b = 1; b <= 8; ++b) { const int id = a * 10 + b; s->set_checked("btnTrait" + std::to_string(id), c.traits.count(id) > 0); }
    s->set_text("lblName", cp(c.name));
    // v23.6: painel NOME / IDADE / SEXO (CharGen_NAS.int), medido no Wine: abre com btnName, btnAge ou btnSex por cima de ST/PE;
    // nome no campo (todo selecionado ao abrir: digitar troca), idade 0..99 nas setas (para nas pontas) em digitos f3_digit_N,
    // homem/mulher em dois botoes com estado marcado, DONE (ou Enter) fecha.
    if (GuiScreen* n = scr("CharGen_NAS")) {
        n->set_text("editName", A.name_sel ? std::string() : cp(c.name) + (A.name_edit && std::fmod(A.t, 1.0) < 0.5 ? "|" : ""));
        n->set_image("winAge10", "f3_digit_" + std::to_string(std::clamp(c.age, 0, 99) / 10) + ".tga");
        n->set_image("winAge1", "f3_digit_" + std::to_string(std::clamp(c.age, 0, 99) % 10) + ".tga");
        n->set_checked("btnMale", !c.female); n->set_checked("btnFemale", c.female);
    }
    s->set_text("lblSex", stf1(c.female ? 26 : 25));
    s->set_text("lblAge", stf1(24) + " " + std::to_string(c.age));
    s->set_text("lblHP2", std::to_string(c.hit_points()) + "/" + std::to_string(c.hit_points()));
    refresh_appearance(s);
    if (!A.cg_tip) set_chargen_tip(s, nullptr);
}

void new_character() {
    A.pc = A.pc_template;
    A.pc.name = A.stf.loaded() ? stf1(7) : std::string("None");    // "None" (texto 7), como o original
    A.inv_started = false;                                         // v22.1: inventario novo (Default_PC) no proximo mapa
    A.world.globals.clear(); A.world.journal.clear(); A.world.time_ms = 0;   // v22.2: jogo novo: globais (globals.ini) e diario do zero
}

// v23.6: o cursor do campo pisca (o refresh_chargen inteiro e caro para cada quadro: so o campo)
void refresh_chargen_name() {
    if (GuiScreen* n = scr("CharGen_NAS")) n->set_text("editName", A.name_sel ? std::string() : cp(A.pc.name) + (std::fmod(A.t, 1.0) < 0.5 ? "|" : ""));
}
// v23.6: ao abrir, o nome aparece selecionado (fundo azul, letra branca), como no original
void draw_name_selection() {
    GuiScreen* n = scr("CharGen_NAS");
    const GuiWidget* e = n ? n->find("editName") : nullptr;
    if (!A.name_sel || !e) return;
    const std::string t = cp(A.pc.name);
    const float px = e->font_size ? static_cast<float>(e->font_size) : 12.f;
    const float w = A.gl->text_width(e->font, px, t);
    const float x = static_cast<float>(e->rect.x0) + 2.f, y = static_cast<float>(e->rect.y0) + 2.f;
    A.gl->rect(x, y, x + w + 1.f, static_cast<float>(e->rect.y1) - 2.f, 0.f, 0.f, 0.55f, 1.f);
    const std::uint8_t white[4] = {230, 230, 255, 255};
    A.gl->text(e->font, px, x, y, t, white, 0);
}

void enter_chargen(bool view) {
    if (!scr("CharacterGeneration")) { say("Tela de criação de personagem não carregou."); return; }
    A.chargen_view = view;
    A.name_edit = A.name_sel = false;
    A.cg_tip = nullptr;
    A.mode = Mode::CharGen;
    A.esc_open = false;
    refresh_chargen();
    LOGF("== criacao de personagem%s ==", view ? " (ficha, so leitura)" : "");
}

// ------------------------------------------------------------------------------------------------ salvar / carregar (v20)
// Um jogo salvo do F3VB (formato PROPRIO, texto chave=valor; o formato .sav do original nao foi decifrado): saves\quicksave.f3vbsave ao lado
// do F3VB.exe. Guarda o personagem inteiro (nome, sexo, idade, SPECIAL, pericias, marcadas, tracos, aparencia), o mapa e a camera.
// Ainda nao ha posicao do jogador (ele nao anda) nem inventario/estado dos scripts: tudo isso entra quando existir no jogo.
void start_loading(const std::string& map_name);
void update_pending_door();
void refresh_inventory();
namespace { void start_inventory(); bool add_item(const std::string& file); void update_digits(); } namespace { void at_shot(const std::string& name); }
bool inventory_click(float x, float y);
void apply_player_weapon();
void update_selection();
void context_menu_open();
void cycle_weapon_mode();
bool current_mode_is_reload();
bool reload_player_weapon(bool by_mode);
bool context_menu_click();
void draw_context_menu();
void loot_container(int ent);
void drop_to_world(const std::string& file, const std::string& name);
void open_pile(int k);
int pile_at_mouse();
void close_container();
float cont_anchor_dist();
std::string entity_name(int ent);
bool item_matches(const std::string& file, const std::string& want);
void refresh_container();
bool container_mouse_down(float x, float y);
bool container_mouse_up(float x, float y);
void container_mouse_move(float x, float y);
void draw_container();
void draw_ap_pips();
void draw_inventory_model();
void draw_inventory_selection();
void enter_browser();
void enter_tactics();                 // v24
std::string g_launcher_status;          // v24.1: aviso mostrado quando o launcher abre de novo
void gfx_mark_end();
void tactics_tick(float dt);
void (*tactics_test_shot)() = nullptr;
void enter_browser_mode(int mode);
void draw_menu_browser_buttons();
void pipboy_update();
void draw_pipboy_tasks();
bool pipboy_click(float x, float y); bool pip_notes_click(GuiScreen* s, float x, float y); void draw_notes(); void draw_note_window(); bool note_mouse(float x, float y); bool note_key(unsigned k); bool note_char(unsigned c); bool save_crt(const Character& c, std::string& path); void net_say(const std::string& t); void net_leave(); void net_map_change(); bool net_client(); bool net_use(int what, int ent); bool net_puppet(int i, float dt); int net_prey(const LiveActor& L); bool net_respawn(); void net_tick(float dt); void net_test_tick(); void net_draw(); bool net_travel(const std::string& map, int entry); bool mp_on(); void mp_draw(); bool mp_click(float x, float y); bool mp_key(unsigned k); bool mp_char_in(unsigned c);
void pipboy_track_explored();
void browser_char(unsigned c);
bool browser_mouse(int what, float vx, float vy, float dx, float dy, float wheel);
bool touch_press(float vx, float vy);
void browser_tick(float dt);
void browser_key(WPARAM k);
void render_browser();
void draw_browser_text();
void setup_world();
bool use_scripted_entity(int ent);
void use_security_on(int ent);
// ------------------------------------------------------------------------------------------------ jogos salvos (v22.2)
// Como no Fallout: a tela Options_Load do original (LOAD GAME / SAVE GAME) lista os espacos: QUICKSAVE (F5/F9) e SLOT 01..10.
// Cada espaco = saves\slotNN.f3vbsave (texto, formato do F3VB) + saves\slotNN.bmp (foto do jogo na hora de salvar, no quadro da tela).
// Guarda: ficha do personagem, mapa e posicao, vida, camera, inventario e o que esta equipado, data/hora real, tempo de jogo,
// globais dos scripts (so as diferentes do globals.ini) e o diario (Pip-Boy). v22.3: tambem o estado das maquinas dos scripts (as
// variaveis globais/static de cada .amx que mudaram, World::save_state), as marcas do mundo (ativo, trancado, time...), os efeitos
// do mapa ligados/desligados, os personagens (vida, morto, posicao) e o que sobrou em cada container.
template <class C> std::string join_ints(const C& c) { std::string o; for (int v : c) { if (!o.empty()) o += ","; o += std::to_string(v); } return o; }
std::vector<int> split_ints(const std::string& s) {
    std::vector<int> v; std::size_t p = 0;
    while (p < s.size()) { std::size_t q = s.find(',', p); if (q == std::string::npos) q = s.size(); if (q > p) v.push_back(std::atoi(s.substr(p, q - p).c_str())); p = q + 1; }
    return v;
}
std::string slot_stem(int slot) { char b[32]; if (slot <= 0) std::snprintf(b, sizeof b, "quicksave"); else std::snprintf(b, sizeof b, "slot%02d", slot); return b; }
std::string slot_path(int slot, const char* ext = ".f3vbsave") { return path_join(path_join(A.exe, "saves"), slot_stem(slot) + ext); }
std::string pretty_map_name(const std::string& map) {          // "00_03_Tutorial_Junktown" -> "Junktown" (como o jogador conhece o lugar)
    std::string m = map;
    std::size_t k = 0;
    while (k < m.size() && (std::isdigit(static_cast<unsigned char>(m[k])) || m[k] == '_')) ++k;
    m = m.substr(k);
    if (m.rfind("Tutorial_", 0) == 0) m = m.substr(9);
    for (char& c : m) if (c == '_') c = ' ';
    return m.empty() ? map : m;
}
void write_bmp24(const std::string& path, int w, int h, const std::vector<std::uint8_t>& rgb) {
    FILE* f = _wfopen(widen(path).c_str(), L"wb");
    if (!f) return;
    const int row = (w * 3 + 3) & ~3, size = 54 + row * h;
    std::uint8_t hd[54] = {'B', 'M'};
    auto put = [&](int at, std::uint32_t v) { hd[at] = v & 255; hd[at + 1] = (v >> 8) & 255; hd[at + 2] = (v >> 16) & 255; hd[at + 3] = (v >> 24) & 255; };
    put(2, static_cast<std::uint32_t>(size)); put(10, 54); put(14, 40); put(18, static_cast<std::uint32_t>(w)); put(22, static_cast<std::uint32_t>(h));
    hd[26] = 1; hd[28] = 24; put(34, static_cast<std::uint32_t>(row * h));
    std::fwrite(hd, 1, 54, f);
    std::vector<std::uint8_t> line(static_cast<std::size_t>(row), 0);
    for (int y = 0; y < h; ++y) {                                       // BMP: de baixo para cima, BGR (a foto ja vem de baixo para cima do glReadPixels)
        for (int x = 0; x < w; ++x) { const std::size_t i = (static_cast<std::size_t>(y) * w + x) * 3; line[x * 3] = rgb[i + 2]; line[x * 3 + 1] = rgb[i + 1]; line[x * 3 + 2] = rgb[i]; }
        std::fwrite(line.data(), 1, line.size(), f);
    }
    std::fclose(f);
}
// foto do jogo (so o 3D) para o quadro da tela de salvar: 296x176, tirada no quadro em que as opcoes abrem por cima do jogo
constexpr int kThumbW = 296, kThumbH = 176;
void capture_thumb() {
    const int W = A.w, H = A.h;
    if (W < 8 || H < 8) return;
    std::vector<std::uint8_t> px(static_cast<std::size_t>(W) * H * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    float cw = static_cast<float>(W), ch = cw * kThumbH / kThumbW;            // recorte do meio da tela com a proporcao do quadro
    if (ch > H) { ch = static_cast<float>(H); cw = ch * kThumbW / kThumbH; }
    const float x0 = (W - cw) * 0.5f, y0 = (H - ch) * 0.5f;
    A.snap.assign(static_cast<std::size_t>(kThumbW) * kThumbH * 3, 0);
    for (int y = 0; y < kThumbH; ++y) for (int x = 0; x < kThumbW; ++x) {
        int acc[3] = {0, 0, 0}, n = 0;
        for (int sy = 0; sy < 2; ++sy) for (int sx = 0; sx < 2; ++sx) {
            const int px_ = std::clamp(static_cast<int>(x0 + (x + 0.25f + 0.5f * sx) * cw / kThumbW), 0, W - 1);
            const int py_ = std::clamp(static_cast<int>(y0 + (y + 0.25f + 0.5f * sy) * ch / kThumbH), 0, H - 1);
            const std::uint8_t* q = &px[(static_cast<std::size_t>(py_) * W + px_) * 3];
            acc[0] += q[0]; acc[1] += q[1]; acc[2] += q[2]; ++n;
        }
        std::uint8_t* o = &A.snap[(static_cast<std::size_t>(y) * kThumbW + x) * 3];
        o[0] = static_cast<std::uint8_t>(acc[0] / n); o[1] = static_cast<std::uint8_t>(acc[1] / n); o[2] = static_cast<std::uint8_t>(acc[2] / n);
    }
}
void scan_saves() {
    A.slots.assign(kSaveSlots + 1, App::SaveSlot{});
    for (int i = 0; i <= kSaveSlots; ++i) {
        App::SaveSlot& sl = A.slots[static_cast<std::size_t>(i)];
        KeyValueFile f;
        if (!f.load(slot_path(i))) continue;
        sl.used = true;
        sl.name = f.get("nome"); sl.map = f.get("mapa"); sl.when = f.get("quando");
        sl.minutes = std::atoi(f.get("tempo_ms", "0").c_str()) / 60000;
        sl.hp = std::atoi(f.get("vida", "0").c_str()); sl.max_hp = std::atoi(f.get("vida_max", "0").c_str());
    }
    A.slots_scanned = true;
}
void select_slot(int i) {
    A.slot_sel = std::clamp(i, 0, kSaveSlots);
    // foto do espaco: textura "@savethumb" (BMP ao lado do .f3vbsave)
    Image im; std::string e;
    std::vector<std::uint8_t> d;
    A.slot_thumb = false;
    if (read_file_bytes(slot_path(A.slot_sel, ".bmp"), d) && decode_image(d.data(), d.size(), im, e)) { A.gl->set_image("@savethumb", im); A.slot_thumb = true; }
}
bool save_game_slot(int slot, std::string& err) {
    if (net_client()) { err = "only the host can save a network game"; return false; }
    if (A.mode != Mode::Game && !(A.mode == Mode::Options && A.options_back == Mode::Game)) { err = tr("só dá para salvar durante o jogo"); return false; }
    CreateDirectoryW(widen(path_join(A.exe, "saves")).c_str(), nullptr);
    KeyValueFile f;
    const Character& c = A.pc;
    f.values["versao"] = "2";
    f.values["mapa"] = A.game_map.map().name;
    f.values["nome"] = c.name;
    f.values["sexo"] = c.female ? "F" : "M";
    f.values["idade"] = std::to_string(c.age);
    f.values["special"] = join_ints(c.special);
    f.values["pontos"] = std::to_string(c.points);
    f.values["pericias"] = join_ints(c.skill_points);
    f.values["marcadas"] = join_ints(c.tags);
    f.values["tracos"] = join_ints(c.traits);
    f.values["aparencia"] = join_ints(c.look);
    char cam[160];
    std::snprintf(cam, sizeof cam, "%.3f,%.3f,%.3f,%.3f,%.3f,%.3f", A.cam.tx, A.cam.ty, A.cam.tz, A.cam.az, A.cam.el, A.cam.fov);
    f.values["camera"] = cam;
    SYSTEMTIME st; GetLocalTime(&st);
    char when[64]; std::snprintf(when, sizeof when, "%04d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    f.values["quando"] = when;
    f.values["tempo_ms"] = std::to_string(A.world.time_ms);
    if (const LiveActor* P = player_actor()) {
        char ps[96]; std::snprintf(ps, sizeof ps, "%.3f,%.3f,%.3f,%.4f", P->a.pos[0], P->a.pos[1], P->a.pos[2], P->a.yaw);
        f.values["posicao"] = ps; f.values["vida"] = std::to_string(P->hp); f.values["vida_max"] = std::to_string(P->max_hp);
    }
    std::string inv; for (const auto& it : A.inv) inv += (inv.empty() ? "" : "|") + it.file;
    f.values["inventario"] = inv;
    { std::string n; for (const auto& q : A.notes) { char b[64]; std::snprintf(b, sizeof b, ";%.2f;%.2f;", q.x, q.z); n += (n.empty() ? "" : "|") + q.map + b + q.text; } f.values["notas"] = n; }      // v24.3
    f.values["equipado"] = join_ints(A.equip);
    {   // globais diferentes do padrao do globals.ini
        std::map<std::string, std::int32_t> def;
        f3v::wrt::World tmp;
        std::vector<std::uint8_t> gi;
        if (A.vfs.read("globals", RT_INI, gi)) tmp.load_globals(std::string(gi.begin(), gi.end()));
        if (A.vfs.read("locals", RT_INI, gi)) tmp.load_globals(std::string(gi.begin(), gi.end()));
        std::string g;
        for (const auto& [k, v] : A.world.globals) { const auto it = tmp.globals.find(k); if (it == tmp.globals.end() || it->second != v) g += (g.empty() ? "" : "|") + k + "=" + std::to_string(v); }
        f.values["globais"] = g;
    }
    {   std::string j;
        for (const auto& t : A.world.journal) { j += (j.empty() ? "" : "|") + std::to_string(t.id) + ":" + std::to_string(t.state) + ":" + join_ints(t.entries); }
        f.values["diario"] = j;
    }
    { std::string lt; for (int e : A.looted) lt += (lt.empty() ? "" : ",") + std::to_string(e); f.values["saqueados"] = lt; }
    for (const auto& kv : A.cont_store) { std::string l; for (const std::string& it : kv.second) l += (l.empty() ? "" : "|") + it; f.values["conteudo_" + std::to_string(kv.first)] = l; }   // v22.3
    {   // v22.3: personagens do mapa (vida, morto, posicao) e o estado das maquinas dos scripts (variaveis do .amx que mudaram)
        std::string at;
        for (const auto& L : A.game_actors) {
            if (!L->creature || L->a.entity < 0) continue;
            char b[160]; std::snprintf(b, sizeof b, "%d:%d:%d:%.3f:%.3f:%.3f:%.4f", L->a.entity, L->hp, L->dead ? 1 : 0, L->a.pos[0], L->a.pos[1], L->a.pos[2], L->a.yaw);
            at += (at.empty() ? "" : "|") + std::string(b);
        }
        f.values["atores"] = at;
        A.world.save_state(f.values);
    }
    if (!f.save(slot_path(slot), "; F3VB Engine - saved game (F3VB format)\r\n")) { err = tr("não consegui gravar ") + slot_path(slot); return false; }
    if (!A.snap.empty()) write_bmp24(slot_path(slot, ".bmp"), kThumbW, kThumbH, A.snap);
    LOGF("jogo salvo em %s (mapa %s, %s, %s)", slot_path(slot).c_str(), f.values["mapa"].c_str(), c.name.c_str(), when);
    A.slots_scanned = false;
    return true;
}
bool save_game(std::string& err) { return save_game_slot(0, err); }
bool load_game_slot(int slot, std::string& err) {
    if (net_client()) { err = "only the host can load a network game"; return false; }
    KeyValueFile f;
    if (!f.load(slot_path(slot))) { err = tr("espaço vazio"); return false; }
    const std::string map = f.get("mapa");
    if (map.empty() || !A.vfs.find(map, RT_MAP)) { err = tr("o mapa do jogo salvo não existe nesta demo: ") + map; return false; }
    Character c = A.pc_template;
    c.name = f.get("nome", c.name);
    c.female = f.get("sexo") == "F";
    c.age = std::atoi(f.get("idade", "21").c_str());
    auto fill = [](auto& arr, const std::vector<int>& v) { for (std::size_t i = 0; i < arr.size() && i < v.size(); ++i) arr[i] = v[i]; };
    fill(c.special, split_ints(f.get("special")));
    fill(c.skill_points, split_ints(f.get("pericias")));
    fill(c.look, split_ints(f.get("aparencia")));
    c.points = std::atoi(f.get("pontos", "0").c_str());
    c.tags.clear(); for (int k : split_ints(f.get("marcadas"))) c.tags.insert(k);
    c.traits.clear(); for (int k : split_ints(f.get("tracos"))) c.traits.insert(k);
    A.pc = c;
    std::vector<float> cv;
    { const std::string cs = f.get("camera"); std::size_t p = 0; while (p < cs.size()) { std::size_t q = cs.find(',', p); if (q == std::string::npos) q = cs.size(); cv.push_back(static_cast<float>(std::atof(cs.substr(p, q - p).c_str()))); p = q + 1; } }
    A.pending_cam_set = cv.size() == 6;
    if (A.pending_cam_set) { A.pending_cam = OrbitCam{}; A.pending_cam.tx = cv[0]; A.pending_cam.ty = cv[1]; A.pending_cam.tz = cv[2]; A.pending_cam.az = cv[3]; A.pending_cam.el = cv[4]; A.pending_cam.fov = cv[5]; A.pending_cam.dist = A.lim.dist; }
    // mundo: globais (padrao do globals.ini + as salvas) e diario ANTES de carregar o mapa (os OnCreate ja enxergam)
    A.world.globals.clear(); A.world.journal.clear();
    {   std::vector<std::uint8_t> gi;
        if (A.vfs.read("globals", RT_INI, gi)) A.world.load_globals(std::string(gi.begin(), gi.end()));
        if (A.vfs.read("locals", RT_INI, gi)) A.world.load_globals(std::string(gi.begin(), gi.end()));
        const std::string g = f.get("globais"); std::size_t p = 0;
        while (p < g.size()) { std::size_t q = g.find('|', p); if (q == std::string::npos) q = g.size(); const std::string kv = g.substr(p, q - p); const std::size_t e = kv.find('='); if (e != std::string::npos) A.world.globals[kv.substr(0, e)] = std::atoi(kv.c_str() + e + 1); p = q + 1; }
    }
    {   const std::string j = f.get("diario"); std::size_t p = 0;
        while (p < j.size()) {
            std::size_t q = j.find('|', p); if (q == std::string::npos) q = j.size();
            const std::string t = j.substr(p, q - p); p = q + 1;
            const std::size_t a1 = t.find(':'), a2 = a1 == std::string::npos ? std::string::npos : t.find(':', a1 + 1);
            if (a2 == std::string::npos) continue;
            f3v::wrt::JournalTask jt; jt.id = std::atoi(t.c_str()); jt.state = std::atoi(t.c_str() + a1 + 1);
            for (int e : split_ints(t.substr(a2 + 1))) jt.entries.push_back(e);
            A.world.journal.push_back(jt);
        }
    }
    A.world.time_ms = std::atoi(f.get("tempo_ms", "0").c_str());
    A.pending_save = std::make_unique<KeyValueFile>(f);
    LOGF("carregando jogo salvo %s: %s (mapa %s, %s)", slot_stem(slot).c_str(), c.name.c_str(), map.c_str(), f.get("quando").c_str());
    if (A.mode == Mode::Options) close_options();
    start_loading(map);
    return true;
}
bool load_game(std::string& err) { return load_game_slot(0, err); }
// depois que o mapa carregou: posicao, vida, inventario e o que ja foi saqueado
void apply_pending_save() {
    if (!A.pending_save) return;
    const KeyValueFile& f = *A.pending_save;
    LiveActor* P = player_actor();
    std::vector<float> pv; { const std::string cs = f.get("posicao"); std::size_t p = 0; while (p < cs.size()) { std::size_t q = cs.find(',', p); if (q == std::string::npos) q = cs.size(); pv.push_back(static_cast<float>(std::atof(cs.substr(p, q - p).c_str()))); p = q + 1; } }
    if (P && pv.size() == 4) { P->a.pos[0] = pv[0]; P->a.pos[1] = pv[1]; P->a.pos[2] = pv[2]; P->a.yaw = pv[3]; P->path.clear(); }
    if (P) { const int hp = std::atoi(f.get("vida", "0").c_str()); if (hp > 0) P->hp = std::min(hp, P->max_hp); }
    const std::string inv = f.get("inventario");
    if (!inv.empty()) {
        A.inv.clear(); for (int& e : A.equip) e = -1;
        std::size_t p = 0;
        while (p < inv.size()) { std::size_t q = inv.find('|', p); if (q == std::string::npos) q = inv.size(); add_item(inv.substr(p, q - p)); p = q + 1; }
        const std::vector<int> eq = split_ints(f.get("equipado"));
        for (std::size_t i = 0; i < 4 && i < eq.size(); ++i) A.equip[i] = eq[i] < static_cast<int>(A.inv.size()) ? eq[i] : -1;
        A.inv_started = true;
        refresh_inventory(); apply_player_weapon();
    }
    for (int e : split_ints(f.get("saqueados"))) A.looted.insert(e);
    for (const auto& kv : f.values) if (kv.first.rfind("conteudo_", 0) == 0) {       // v22.3: o que sobrou em cada container
        std::vector<std::string> v; std::size_t p = 0; const std::string& t = kv.second;
        while (p < t.size()) { std::size_t q = t.find('|', p); if (q == std::string::npos) q = t.size(); if (q > p) v.push_back(t.substr(p, q - p)); p = q + 1; }
        A.cont_store[std::atoi(kv.first.c_str() + 9)] = v;
    }
    int restored_actors = 0, restored_vms = 0;
    {   // v22.3: personagens e scripts
        const std::string at = f.get("atores");
        std::size_t p = 0;
        while (p < at.size()) {
            std::size_t q = at.find('|', p); if (q == std::string::npos) q = at.size();
            int ent = -1, hp = 0, dead = 0; float x = 0, y = 0, z = 0, yaw = 0;
            if (std::sscanf(at.substr(p, q - p).c_str(), "%d:%d:%d:%f:%f:%f:%f", &ent, &hp, &dead, &x, &y, &z, &yaw) == 7 && ent >= 0 && ent < static_cast<int>(A.ent_actor.size())) {
                const int ai = A.ent_actor[static_cast<std::size_t>(ent)];
                if (LiveActor* L = ai >= 0 && ai < static_cast<int>(A.game_actors.size()) ? A.game_actors[static_cast<std::size_t>(ai)].get() : nullptr) {
                    L->a.pos[0] = x; L->a.pos[1] = y; L->a.pos[2] = z; L->a.yaw = yaw; L->path.clear(); L->target = -1;
                    if (dead && !L->dead) { L->hp = 0; L->dead = true; L->hostile = false; L->a.play(AN_DEATH, static_cast<float>(A.t) - 60.f, false); L->death_settled = false; }   // ja caido (fim da animacao)
                    else if (!dead) L->hp = std::max(1, std::min(hp, L->max_hp));
                    ++restored_actors;
                }
            }
            p = q + 1;
        }
        restored_vms = A.world.load_state(f.values);
    }
    update_digits();
    { A.notes.clear(); const std::string t = f.get("notas"); for (std::size_t p = 0; p < t.size();) { std::size_t q = t.find('|', p); if (q == std::string::npos) q = t.size(); const std::string r = t.substr(p, q - p); const std::size_t a = r.find(';'), b = a == std::string::npos ? a : r.find(';', a + 1), c = b == std::string::npos ? b : r.find(';', b + 1); if (c != std::string::npos) { App::Note n; n.map = r.substr(0, a); n.x = static_cast<float>(std::atof(r.substr(a + 1).c_str())); n.z = static_cast<float>(std::atof(r.substr(b + 1).c_str())); n.text = r.substr(c + 1); A.notes.push_back(n); } p = q + 1; } }      // v24.3
    A.pending_save.reset();
    LOGF("jogo salvo aplicado (posicao, vida %d, %zu itens, %d personagens, %d scripts com estado restaurado)", P ? P->hp : 0, A.inv.size(), restored_actors, restored_vms);
}

// ------------------------------------------------------------------------------------------------ jogo
#ifdef _WIN32
namespace { void rearm_crash_filter(const char* where); }   // (no anonimo de dentro, junto do filtro de travamento)
#endif
// v23.4: marcos do carregamento no log (o log fecha cada linha no disco): se o jogo fechar no meio, a ultima linha diz em que fase
void load_step(const char* what) { LOGF("carregando: %s", what); }
void net_map_change();
void start_loading(const std::string& map_name) {
#ifdef _WIN32
    rearm_crash_filter("inicio do carregamento");
#endif
    A.pending_map = map_name; net_map_change();
    A.loading_frames = 0;
    music_finish();                                            // v23: termina a musica do menu com o final da peca
    LOGF("carregando o mapa %s...", map_name.c_str());
}

// Ponto de entrada inicial: sys.ini [Server] "Start map entry point" (0-based na lista do .map). Fora da faixa: o primeiro.
const MapEntry* start_entry(const MapData& m) {
    if (m.entries.empty()) return nullptr;
    if (A.next_entry_id >= 0)                                 // v22: chegou por viagem: o ponto de entrada que o gatilho pediu
        for (const MapEntry& e : m.entries) if (e.id == A.next_entry_id && !e.pos.empty()) return &e;
    std::size_t k = static_cast<std::size_t>(std::max(0, A.start_entry));
    if (k >= m.entries.size() || m.entries[k].pos.empty()) k = 0;
    return m.entries[k].pos.empty() ? nullptr : &m.entries[k];
}

void place_camera_at_start() {
    const MapData& m = A.game_map.map();
    float mn[3], mx[3];
    A.game_map.bounds(mn, mx);
    A.cam = OrbitCam{};
    A.cam.tx = (mn[0] + mx[0]) * 0.5f; A.cam.tz = (mn[2] + mx[2]) * 0.5f; A.cam.ty = 0;
    const MapEntry* best = start_entry(m);
    if (best) { A.cam.tx = best->pos[0][0]; A.cam.ty = best->pos[0][1]; A.cam.tz = best->pos[0][2]; }
    else if (A.player >= 0 && static_cast<std::size_t>(A.player) < A.game_actors.size()) {   // v21: sem ponto de entrada: no jogador
        const Actor& p = A.game_actors[static_cast<std::size_t>(A.player)]->a;
        A.cam.tx = p.pos[0]; A.cam.ty = p.pos[1]; A.cam.tz = p.pos[2];
    }
    A.cam.dist = A.lim.dist;                                    // 350 (sys.ini: Distance Min = Max)
    // v20: a camera comeca olhando para onde o jogador esta virado (angulo do ponto de entrada). No Junktown o ponto 0 fica na borda
    // norte virado para a cidade (pi): com azimute 0 fixo (v19) a camera olhava para fora do mapa e mostrava o ceu.
    A.cam.az = best && !best->angles.empty() ? best->angles[0] * 180.f / kPi : 0.f;
    // v20: o print do original (gameplay) mostra camera bem inclinada, sem ceu: meio da faixa do sys.ini [Camera]
    // (Elevation 38,5..89 -> 63,75) e meio da faixa de FOV (6..15 -> 10,5). Nada de hipotese "50 graus" do v19.
    // v23.1: CameraStyle=original (padrao): a camera da demo no comeco do Junktown (print F3spawn do original): quase de cima (78 graus) e
    // perto (FOV 7); CameraStyle=f3vb: a do v20 (meio das faixas, mais perto e inclinada)
    if (lower_ascii(A.cfg.get("CameraStyle", "original")) == "original") {
        // medido no print do original (F3spawn): o circulo claro no chao aparece como elipse de 1,7:1 -> sen(elevacao) ~ 0,58, ou seja a
        // elevacao MINIMA do sys.ini (38,5: bem inclinada, os postes em pe na perspectiva, o fundo some no escuro); personagens ~6% da altura
        A.cam.el = A.lim.el_min;
        A.cam.fov = std::clamp(8.5f, A.lim.fov_min, A.lim.fov_max);
        // v23.3: medido no original (Wine, comeco do Junktown): a camera comeca com azimute 0 (o sys.ini nao tem azimute inicial do jogo),
        // olhando o jogador de frente: o meio-fio e a rua ficam ABAIXO dele e o semaforo a direita do poste. Com o angulo do ponto de entrada
        // (pi, v20) a vista ficava girada 180 graus. O alvo e o PROPRIO jogador, no meio da janela (o original nao empurra a camera para dentro
        // do mapa: o que fica fora aparece preto).
        A.cam.az = 0.f;
        if (const LiveActor* P = player_actor()) { A.cam.tx = P->a.pos[0]; A.cam.ty = P->a.pos[1]; A.cam.tz = P->a.pos[2]; }
    } else {
        A.cam.el = std::clamp(0.5f * (A.lim.el_min + A.lim.el_max), A.lim.el_min, A.lim.el_max);
        A.cam.fov = std::clamp(0.5f * (A.lim.fov_min + A.lim.fov_max), A.lim.fov_min, A.lim.fov_max);
    }
    clamp_camera();
    A.cam_home_az = A.cam.az; A.cam_home_el = A.cam.el;                     // v22.3: Home volta para esta vista
    if (A.cam_on_player) { if (const LiveActor* P = player_actor()) { A.cam.tx = P->a.pos[0]; A.cam.tz = P->a.pos[2]; } A.cam_on_player = false; }
    LOGF("camera no inicio: alvo (%.1f, %.1f, %.1f) az %.0f el %.0f fov %.0f%s", A.cam.tx, A.cam.ty, A.cam.tz, A.cam.az, A.cam.el, A.cam.fov,
         best ? " (ponto de entrada)" : " (centro do mapa)");
}

// v23: posicao/base de um osso no mundo para os efeitos (VfxSystem::BoneFn). Etiquetas: "act<i>..." (ator i), "ent<id>:..." (entidade
// do mapa -> o ator dela), "sel" (o alvo da selecao). Procura o osso primeiro na ARMA (Weapon_1, Muzzle...), depois no corpo.
int actor_of_id(std::int32_t id);
bool fx_bone(const std::string& tag, const std::string& bone, float pos[3], float basis[9]) {
    int ai = -1;
    if (tag.rfind("act", 0) == 0) ai = std::atoi(tag.c_str() + 3);
    else if (tag.rfind("ent", 0) == 0) ai = actor_of_id(std::atoi(tag.c_str() + 3));
    else if (tag == "sel") ai = A.sel_actor;
    LiveActor* L = ai >= 0 && static_cast<std::size_t>(ai) < A.game_actors.size() ? A.game_actors[static_cast<std::size_t>(ai)].get() : nullptr;
    if (!L || bone.empty() || lower_ascii(bone) == "bone_none") return false;
    if (bone == "#random") {                                                  // v23.4: parte do corpo sorteada (TargetBodyPart dos .veg)
        if (L->a.parts.empty() || L->a.parts[0].scene.joint_world.empty()) return false;
        const Scene& sc = L->a.parts[0].scene;
        float M[16]; L->a.model_matrix(M);
        // so juntas DENTRO do corpo (algumas juntas auxiliares do esqueleto ficam longe do corpo e o raio saia no ar)
        const float hgt = std::max(L->a.height, 3.f);
        bool found = false;
        for (int tries = 0; tries < 12 && !found; ++tries) {
            const Mat4 w = mul(*reinterpret_cast<const Mat4*>(M), sc.joint_world[static_cast<std::size_t>(std::rand()) % sc.joint_world.size()]);
            if (std::hypot(w.m[12] - L->a.pos[0], w.m[14] - L->a.pos[2]) > hgt * 0.35f || w.m[13] < L->a.pos[1] - 0.5f || w.m[13] > L->a.pos[1] + hgt + 0.5f) continue;
            pos[0] = w.m[12]; pos[1] = w.m[13]; pos[2] = w.m[14]; found = true;
        }
        if (!found) { pos[0] = L->a.pos[0]; pos[1] = L->a.pos[1] + hgt * 0.6f; pos[2] = L->a.pos[2]; }
        for (int k = 0; k < 9; ++k) basis[k] = (k % 4 == 0) ? 1.f : 0.f;
        return true;
    }
    auto from = [&](const Scene& sc, const float M[16]) {
        const bool wpn = bone == "#weapon"; const int j = wpn ? 0 : sc.find_joint(bone);      // v24.3: #weapon = a arma inteira (rastro da lamina)
        if (j < 0 || static_cast<std::size_t>(j) >= sc.joint_world.size()) return false;
        const Mat4 w = mul(*reinterpret_cast<const Mat4*>(M), sc.joint_world[static_cast<std::size_t>(j)]);
        pos[0] = w.m[12]; pos[1] = w.m[13]; pos[2] = w.m[14];
        for (int c = 0; c < 3; ++c) {                                         // colunas sem a escala (o efeito usa a propria unidade x10)
            const float l = std::sqrt(w.m[c * 4] * w.m[c * 4] + w.m[c * 4 + 1] * w.m[c * 4 + 1] + w.m[c * 4 + 2] * w.m[c * 4 + 2]);
            for (int r = 0; r < 3; ++r) basis[c * 3 + r] = l > 1e-6f ? w.m[c * 4 + r] / l : (c == r ? 1.f : 0.f);
        }
        return true;
    };
    float M[16];
    if (L->a.has_weapon) { L->a.weapon_matrix(M); if (from(L->a.weapon.scene, M)) return true; }
    if (!L->a.parts.empty()) { L->a.model_matrix(M); if (from(L->a.parts[0].scene, M)) return true; }
    return false;
}

// v23: o efeito de um golpe/tiro (o .veg do modo da arma: FX_WP_CattleProd_Thrust_01, FX_WP_223Minigun_Burst_01...) e o impacto no alvo
// devolve true se o .veg do ataque ja traz o som (WAVFile do efeito SOUND: AttackHighPistol, AttackMinigun, rajada de 11 tiros...)
bool weapon_attack_fx(LiveActor& L, int self) {
    if (!A.vfx_on || L.atk_veg.empty()) return false;
    const int id = A.vfx.start(L.atk_veg, L.a.pos[0], L.a.pos[1] + 3.f, L.a.pos[2], L.a.yaw, false, "act" + std::to_string(self) + ":atk");
    return id && A.vfx.has_effect_type(L.atk_veg, "sound");
}
int opt_int(const char* k, int d, int n);
void hit_fx(LiveActor& T, int dmg_type, bool melee) {
    if (!A.vfx_on) return;
    const int gore = opt_int("ViolenceLevel", 2, 4);                             // v24.3: None, Minimal, Maximum, Bloody Mess
    // HIPOTESE de escolha (os nomes vem da demo): eletrico -> FX_HitElectrical_01, calor/fogo -> FX_HitFire_01, bala -> HighVelocity,
    // corpo a corpo -> sangue normal
    const char* f = dmg_type == 2 ? "FX_HitElectrical_01.veg" : dmg_type == 5 ? "FX_HitFire_01.veg" : (!melee && dmg_type == 0) ? "FX_HitBloodHighVelocity_01.veg" : "FX_HitBloodStandard_01.veg";
    if (T.breakable || T.a.model.find("EyeBot") != std::string::npos || T.a.model.find("Eyebot") != std::string::npos)
        f = dmg_type == 2 ? "FX_HitElectrical_01.veg" : dmg_type == 5 ? "FX_HitFire_01.veg" : "FX_HitRicochetMetal_01.veg";   // v23.2: objetos e robos nao sangram
    if (gore == 0 && std::strstr(f, "Blood")) return; if (gore == 1 && std::strstr(f, "BloodHigh")) f = "FX_HitBloodStandard_01.veg";
    A.vfx.start(f, T.a.pos[0], T.a.pos[1] + std::max(T.a.height, 3.f) * 0.65f, T.a.pos[2], T.a.yaw, false, "hit");
    if (gore == 3 && std::strstr(f, "Blood")) for (int k = 0; k < 2; ++k) A.vfx.start("FX_HitBloodHighVelocity_01.veg", T.a.pos[0], T.a.pos[1] + std::max(T.a.height, 3.f) * (0.45f + 0.3f * static_cast<float>(k)), T.a.pos[2], T.a.yaw + 2.f * static_cast<float>(k + 1), false, "hit");
}

// v22.3: efeitos do mapa (blocos EMEF: fogo do carro, fogueiras, poeira ao vento, nevoa dos dutos...). Cada um toca o seu .veg em laco.
// v23.1: os efeitos presos as entidades (EEOV) nascem ANTES dos scripts, como no original: o OnCreate do Eyebot do Vault acha o
// FX_State_FloatingEyeBot_Broken_01 (GetVEGID), tira (RemoveVEG) e poe o seu (AttachVEG ..._Broken_snap_01 + A_PlayAnim)
void start_entity_effects() {
    const MapData& m = A.game_map.map();
    // v22.3: efeitos presos a entidades (lista EEOV da instancia: a fumaca do gerador do Vault, o estado "quebrado" do eyebot). O
    // script troca depois: GetVEGID + RemoveVEG tira a fumaca, AttachVEG poe o "gerador ligado".
    std::size_t ent_fx = 0;
    for (std::size_t i = 0; i < m.entities.size(); ++i)
        for (const std::string& it : m.entities[i].items) {
            if (!(it.size() > 4 && lower_ascii(it.substr(it.size() - 4)) == ".veg")) continue;
            const auto& e = m.entities[i];
            if (A.vfx.start(it, e.pos[0], e.pos[1], e.pos[2], e.yaw, true, "ent" + std::to_string(f3v::wrt::kEntBase + static_cast<int>(i)) + ":" + lower_ascii(it))) ++ent_fx;
        }
    if (ent_fx) LOGF("efeitos presos a entidades: %zu", ent_fx);
    // v23: ossos para os efeitos presos (SnapBone): "act<i>" = ator i (ossos do corpo; "Weapon_1"... na arma), "ent<id>:" = a entidade
    A.vfx.set_bones([](const std::string& tag, const std::string& bone, float pos[3], float basis[9]) { return fx_bone(tag, bone, pos, basis); });
}
void start_map_effects() {
    // v23.1: os efeitos e sons sao limpos ANTES de os scripts comecarem (load_game_map): limpar aqui apagava o que o OnCreate dos scripts
    // acabou de ligar (o FX_State_FloatingEyeBot_Broken do Eyebot do Vault, AttachSound de carga)
    // v23: efeitos SOUND dos .veg -> emissores do som do mundo (fogo do barril, gerador, poeira, armas, explosoes, passos)
    A.vfx.set_sound([](int ev, int id, const VfxEffect& e, const float pos[3]) -> int {
        if (ev == 1) { A.sounds.remove(id); return 0; }
        if (ev == 2) { A.sounds.move(id, pos); return id; }
        std::string n = e.res("PresetFile");
        if (n.empty()) n = e.res("WAVFile");
        if (n.empty()) return 0;
        const bool amb = lower_ascii(n).rfind("amb_", 0) == 0;
        return A.sounds.add(n, pos, e.b("Looping"), amb ? SoundScape::AMBIENT : SoundScape::SFX);
    });
    A.vfx.set_loader([](const std::string& name, std::vector<std::uint8_t>& d) {
        const ResEntry* e = A.vfs.find(name, RT_VEG);
        std::string err;
        return e && A.vfs.read(*e, d, err);
    });
    A.vfx.set_ground([](float x, float z, float ref, float& y) { return A.ground.height(x, z, ref, y); });
    A.vfx_on = setting("Effects", 1.f) > 0.5f;
    const MapData& m = A.game_map.map();
    {   // v24.3: clima opcional: os .veg de chuva, neve e vento vem na demo mas nenhum mapa dela os liga
        const std::string w = lower_ascii(A.cfg.get("Weather", "none")), mn = lower_ascii(m.name); const bool inside = mn.find("vault") != std::string::npos || mn.find("shelter") != std::string::npos || mn.find("mining") != std::string::npos || mn.find("furnace") != std::string::npos;
        const std::vector<const char*> f = w == "rain" ? std::vector<const char*>{"FX_WeatherRainNormal_01.veg"} : w == "acid" ? std::vector<const char*>{"FX_WeatherRainAcid_01.veg"} : w == "storm" ? std::vector<const char*>{"demo_rain.veg", "demo_wind.veg", "FX_WeatherRainNormal_01.veg"} : w == "snow" ? std::vector<const char*>{"demo_snow.veg", "demo_wind.veg"} : std::vector<const char*>{};
        if (!inside) for (const char* k : f) { const int id = A.vfx.start(k, 0, 0, 0, 0, false, "weather"); LOGF("clima: %s -> %d", k, id); }
    }
    std::size_t ok = 0, bad = 0;
    std::string miss;
    for (const MapEffect& e : m.effects) {
        if (A.vfx.start(e.effect, e.pos[0], e.pos[1], e.pos[2], e.yaw, true, e.name)) ++ok;
        else { ++bad; if (bad <= 4) miss += " " + e.effect; }
    }
    A.sel_actor = -1; A.sel_fx = 0; A.wpn_fx.clear();
    std::size_t wfx = 0;
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) {                 // v23: efeitos das armas (idle sempre ligado + o do ataque)
        LiveActor& L = *A.game_actors[i];
        L.idle_veg.clear(); if (static_cast<int>(i) != A.player) L.atk_veg.clear();
        for (const std::string& v : L.a.weapon_vegs) {
            if (lower_ascii(v).find("_idle_") != std::string::npos) { if (L.idle_veg.empty()) L.idle_veg = v; }
            else if (L.atk_veg.empty()) L.atk_veg = v;
        }
        if (static_cast<int>(i) != A.player && L.a.entity >= 0) {               // v23.2: NPC usa o .veg do 1o modo da arma (GWAM)
            Prototype EP, WP;
            if (read_prototype(A.vfs, A.game_map.map().entities[static_cast<std::size_t>(L.a.entity)].prototype, EP) && !EP.weapon.empty() &&
                read_prototype(A.vfs, EP.weapon, WP) && !WP.modes.empty() && !WP.modes[0].fx.empty()) L.atk_veg = WP.modes[0].fx;
        }
        if (!L.idle_veg.empty() && L.a.has_weapon && !L.dead) {
            const int id = A.vfx.start(L.idle_veg, L.a.pos[0], L.a.pos[1], L.a.pos[2], L.a.yaw, false, "act" + std::to_string(i) + ":wpn");
            if (id) { A.wpn_fx[static_cast<int>(i)] = id; ++wfx; }
        }
    }
    if (wfx) LOGF("efeitos: %zu efeito(s) de arma sempre ligado(s) (ex.: choque do Cattle Prod)", wfx);
    if (const char* sp = std::getenv("F3VB_SPAWNFX"))                           // depuracao: toca um .veg na frente do jogador (testes visuais)
        if (const LiveActor* P = A.player >= 0 && static_cast<std::size_t>(A.player) < A.game_actors.size() ? A.game_actors[static_cast<std::size_t>(A.player)].get() : nullptr) { const int id = A.vfx.start(sp, P->a.pos[0] + 6.f, P->a.pos[1] + 4.f, P->a.pos[2], 0.f, std::getenv("F3VB_SPAWNFX_LOOP") != nullptr, "debug"); LOGF("depuracao: efeito %s %s", sp, id ? "ligado" : A.vfx.last_error.c_str()); }
    for (const auto& kv : A.world.map_effects) A.vfx.set_active(kv.first, kv.second);     // o que os scripts ja ligaram/desligaram no OnStart
    {   // v23: instancias de som do mapa (EMSD): sempre em laco, no ponto marcado; o preset decide o intervalo (uivo de coiote de vez em quando)
        std::size_t ns = 0;
        std::map<std::string, int> per;
        for (const MapSound& ms : m.sounds) {
            const float p[3] = {ms.pos[0], ms.pos[1], ms.pos[2]};
            const bool amb = lower_ascii(ms.sound).rfind("amb_", 0) == 0;
            if (A.sounds.add(ms.sound, p, true, amb ? SoundScape::AMBIENT : SoundScape::SFX, ms.name)) { ++ns; ++per[ms.sound]; }
        }
        for (const auto& kv : A.world.map_sounds) A.sounds.set_active(kv.first, kv.second);
        std::string lst;
        for (const auto& kv : per) lst += " " + kv.first + " x" + std::to_string(kv.second);
        LOGF("sons do mapa: %zu de %zu instancias%s", ns, m.sounds.size(), lst.c_str());
    }
    LOGF("efeitos do mapa: %zu de %zu tocando (%zu arquivos .veg lidos)%s%s%s", ok, m.effects.size(), A.vfx.files_loaded(), bad ? " | faltando:" : "", miss.c_str(),
         A.vfx_on ? "" : " | DESLIGADOS (Effects=0 no .ini)");
}

unsigned vfx_texture(const std::string& name) {
    const auto it = A.vfx_tex.find(name);
    if (it != A.vfx_tex.end()) return it->second;
    unsigned id = 0;
    std::vector<std::uint8_t> d;
    std::string e;
    Image img;
    std::string stem = name;
    const std::size_t dot = stem.rfind('.');
    if (dot != std::string::npos) stem = stem.substr(0, dot);
    if (name == VfxSystem::kGlowTexture) {                                   // v23: brilho macio dos raios (gerado: branco com alfa gaussiano)
        img.w = img.h = 64; img.rgba.assign(64 * 64 * 4, 255);
        for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) {
            const float dx = (static_cast<float>(x) - 31.5f) / 31.5f, dy = (static_cast<float>(y) - 31.5f) / 31.5f;
            const float a = std::exp(-(dx * dx + dy * dy) * 3.2f) * std::max(0.f, 1.f - std::sqrt(dx * dx + dy * dy));
            img.rgba[static_cast<std::size_t>(y * 64 + x) * 4 + 3] = static_cast<std::uint8_t>(std::clamp(a * 255.f, 0.f, 255.f));
        }
        id = gl_upload_texture(img, true, 1.f);
        A.vfx_tex[name] = id;
        return id;
    }
    const ResEntry* re = A.vfs.find(stem, RT_TGA);
    if (re && A.vfs.read(*re, d, e) && decode_image(d.data(), d.size(), img, e)) id = gl_upload_texture(img, true, 1.f);
    LOGF("efeitos: textura %s %s", name.c_str(), id ? "carregada" : "NAO achada");
    A.vfx_tex[name] = id;
    return id;
}

void draw_effects() {
    if (A.vfx.groups() == 0) return;
    float mv[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, mv);
    const float right[3] = {mv[0], mv[4], mv[8]}, up[3] = {mv[1], mv[5], mv[9]};
    { const float l = std::sqrt(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]); if (l > 1e-4f) for (int k = 0; k < 3; ++k) A.snd_right[k] = right[k] / l; }   // v23: pan
    static std::vector<VfxBatch> batches;
    if (A.vfx_on) A.vfx.build(right, up, batches); else batches.clear();
    // v23: os discos da selecao (Disc_select_01/02.b3d) sao um circulo plano com a textura select_01/02.tga (anel no ALFA, RGB branco):
    // desenhados como um quadrado no chao com essa textura, somando, na cor do efeito (raio do modelo 0,64 x escala do .veg)
    for (const VfxModelDraw& d : A.fx_draw) {
        if (d.tag != "sel") continue;
        const std::string ml = lower_ascii(d.model);
        if (ml.rfind("disc_select_", 0) != 0) continue;
        const LiveActor* T = A.sel_actor >= 0 && static_cast<std::size_t>(A.sel_actor) < A.game_actors.size() ? A.game_actors[static_cast<std::size_t>(A.sel_actor)].get() : nullptr;
        if (!T || !T->creature) continue;
        VfxBatch b; b.texture = "select_" + ml.substr(12, 2) + ".tga"; b.phase = VFX_ADD;
        if (std::getenv("F3VB_FXDEBUG")) { static double tl = 0; if (A.t - tl > 0.5) { tl = A.t; LOGF("fxdebug disco %s: pos %.1f %.1f %.1f (ator %.1f %.1f %.1f) r %.2f cor %.2f %.2f %.2f %.2f", b.texture.c_str(), d.pos[0], d.pos[1], d.pos[2], T->a.pos[0], T->a.pos[1], T->a.pos[2], 0.64f * d.scale[0], d.rgba[0], d.rgba[1], d.rgba[2], d.rgba[3]); } }
        const float r = 0.64f * d.scale[0], rz = 0.64f * d.scale[2], y = d.pos[1] + 0.15f;
        const float px[4] = {-r, r, r, -r}, pz[4] = {-rz, -rz, rz, rz}, tu[4] = {0, 1, 1, 0}, tv[4] = {0, 0, 1, 1};
        for (int k : {0, 1, 2, 0, 2, 3}) {
            const float x = d.basis[0] * px[k] + d.basis[6] * pz[k], z = d.basis[2] * px[k] + d.basis[8] * pz[k];
            b.v.insert(b.v.end(), {d.pos[0] + x, y, d.pos[2] + z, tu[k], tv[k], d.rgba[0], d.rgba[1], d.rgba[2], d.rgba[3]});
        }
        batches.push_back(std::move(b));
    }
    vfx_gl_draw(batches, vfx_texture);
}

bool load_map_into(MapRenderer& r, const std::string& name, std::string& err) {
    MapData m;
    MapBuildStats st;
    const DWORD t0 = GetTickCount();
    load_step("lendo o mapa da demo (.8tre/.rle/.map)");
    if (!build_map(A.vfs, name, m, err, &st)) return false;
    const DWORD t1 = GetTickCount();
    LOGF("mapa %s montado da demo em %lu ms: %zu triangulos, %zu/%zu nos pela gramatica completa (%s, %s)", m.name.c_str(), static_cast<unsigned long>(t1 - t0),
         m.triangle_count(), st.nodes_full, st.nodes, st.tre_name.c_str(), st.rle_name.c_str());
    r.set_anisotropy(A.aniso);
    MapRenderer::TexLoader tex = [](const std::string& tname, Image& img) {
        std::vector<std::uint8_t> d;
        std::string e;
        const ResEntry* re = A.vfs.find(tname, RT_TGA);
        return re && A.vfs.read(*re, d, e) && decode_image(d.data(), d.size(), img, e);
    };
    const TexCompressionStats s0 = texture_compression_stats();
    load_step("enviando a geometria e as texturas para a placa");
    if (!r.load_data(std::move(m), tex, &A.log, err)) return false;
    const TexCompressionStats& s1 = texture_compression_stats();
    LOGF("texturas enviadas em %lu ms: RGBA8 %d, BC1 %d, BC3 %d, ASTC 4x4 %d | %.1f MB -> %.1f MB na placa | compressao %.0f ms", static_cast<unsigned long>(GetTickCount() - t1),
         s1.count[0] - s0.count[0], s1.count[1] - s0.count[1], s1.count[2] - s0.count[2], s1.count[3] - s0.count[3],
         static_cast<double>(s1.raw_bytes - s0.raw_bytes) / 1048576.0, static_cast<double>(s1.gpu_bytes - s0.gpu_bytes) / 1048576.0, s1.encode_ms - s0.encode_ms);
    return true;
}

// v20: entidades do mapa com modelo 3D (personagens, criaturas, o vagao do menu...), montadas da demo (actor.cpp)
void release_actors(std::vector<std::unique_ptr<LiveActor>>& v) { for (auto& a : v) actor_gl_release(a->g); v.clear(); }

// luz dos personagens: o "sol" do mapa (a luz mais distante do centro, no .8tre) e a cor A do cabecalho como ambiente (hipotese:
// no menu ela da 115,111,98, e com o material ambiente 0,5 da demo isso vira ~0,45 de luz de fundo, como no print original)
ActorLight light_for(const MapData& m) {
    ActorLight L;
    float c[3] = {0, 0, 0};
    float mn[3], mx[3];
    if (!m.tris.empty()) {
        bool first = true;
        for (const MapEntity& e : m.entities) {   // v23.4: o "first = false" ficava dentro do laco de k: y e z do 1o ponto ficavam sem valor (valgrind)
            for (int k = 0; k < 3; ++k) { const float v = e.pos[static_cast<std::size_t>(k)]; if (first) { mn[k] = mx[k] = v; } else { mn[k] = std::min(mn[k], v); mx[k] = std::max(mx[k], v); } }
            first = false;
        }
        if (!first) for (int k = 0; k < 3; ++k) c[k] = (mn[k] + mx[k]) * 0.5f;
    }
    const MapLight* sun = nullptr;
    float best = 0;
    for (const MapLight& l : m.lights) {
        float d = 0;
        for (int k = 0; k < 3; ++k) d += (l.pos[static_cast<std::size_t>(k)] - c[k]) * (l.pos[static_cast<std::size_t>(k)] - c[k]);
        if (d > best) { best = d; sun = &l; }
    }
    if (sun && best > 100.f * 100.f) {
        float dir[3], n = 0;
        for (int k = 0; k < 3; ++k) { dir[k] = c[k] - sun->pos[static_cast<std::size_t>(k)]; n += dir[k] * dir[k]; }
        n = std::sqrt(n);
        for (int k = 0; k < 3; ++k) { L.dir[k] = dir[k] / n; L.diffuse[k] = 0.47f * sun->color[static_cast<std::size_t>(k)]; }
    }
    if (m.has_env) for (int k = 0; k < 3; ++k) L.ambient[k] = std::clamp(m.env_a[k] * 1.25f / 255.f, 0.35f, 1.0f);   // calibrado no menu: macacao 78 e vagao 121 no original
    return L;
}

void build_actors(const MapData& m, std::vector<std::unique_ptr<LiveActor>>& out) {
    release_actors(out);
    const DWORD t0 = GetTickCount();
    int fails = 0;
    for (std::size_t i = 0; i < m.entities.size(); ++i) {
        auto la = std::make_unique<LiveActor>();
        std::string err;
        std::vector<std::string> notes;
        ActorBuildOptions opt;
        opt.log = &notes;
        if (!build_actor(A.vfs, m.entities[i], la->a, err, opt)) {
            if (++fails <= 12) LOGF("  entidade %zu (%s): sem modelo: %s", i, m.entities[i].prototype.c_str(), err.c_str());
            continue;
        }
        la->a.entity = static_cast<int>(i);
        for (const std::string& n : notes) LOGF("  entidade %zu (%s): %s", i, m.entities[i].prototype.c_str(), n.c_str());
        actor_gl_upload(la->a, la->g, A.aniso);
        out.push_back(std::move(la));
    }
    LOGF("modelos 3D das entidades (%s): %zu de %zu montados da demo em %lu ms%s", m.name.c_str(), out.size(), m.entities.size(),
         static_cast<unsigned long>(GetTickCount() - t0), fails ? "" : " (todos)");
    for (const auto& a : out) LOGF("  %s", a->a.description.c_str());
}

// v20: o jogador aparece no ponto de entrada inicial, com o prototipo Default_PC.CRT (o mesmo do menu: macacao da prisao).
// Fica no fim de game_actors com entity = -1.
void update_door_blockers();
void spawn_player(const MapData& m) {
    const MapEntry* e = start_entry(m);
    MapEntity pe;
    pe.kind = "CRT"; pe.prototype = "Default_PC.CRT"; pe.name = "Player";
    if (e) {
        pe.pos = e->pos[0];
        pe.yaw = e->angles.empty() ? 0.f : e->angles[0];
    } else {
        // v21: mapa sem ponto de entrada (ex.: 04_0202_Spelunking, que a demo so abre por viagem): o jogador nasce no chao mais alto do meio
        float x0, z0, x1, z1, gy = 0;
        A.ground.bounds(x0, z0, x1, z1);
        pe.pos = {0.5f * (x0 + x1), 0.f, 0.5f * (z0 + z1)};
        for (float r = 0; r < 60.f && !A.ground.top(pe.pos[0], pe.pos[2], gy); r += 2.f) pe.pos[0] = 0.5f * (x0 + x1) + r;
        // v22: (se a grade .col estiver ligada) procura em espiral a celula livre mais perto (o meio do mapa pode cair numa parede/objeto)
        if (A.ground.blocked(pe.pos[0], pe.pos[2]) || !A.ground.top(pe.pos[0], pe.pos[2], gy)) {
            const float cx = pe.pos[0], cz = pe.pos[2];
            bool found = false;
            for (float r = 0.5f; r < 120.f && !found; r += 0.5f)
                for (int k = 0; k < 32 && !found; ++k) {
                    const float a = static_cast<float>(k) / 32.f * 6.2831853f, x = cx + std::cos(a) * r, z = cz + std::sin(a) * r;
                    float y;
                    if (!A.ground.blocked(x, z) && A.ground.col_value(x, z) >= 0 && A.ground.top(x, z, y)) { pe.pos[0] = x; pe.pos[2] = z; gy = y; found = true; }
                }
        }
        pe.pos[1] = gy;
        LOGF("jogador: o mapa nao tem ponto de entrada; nasce no meio do mapa (%.1f, %.1f, %.1f)", pe.pos[0], pe.pos[1], pe.pos[2]);
    }
    if (A.start_pos_set) { pe.pos[0] = A.start_pos[0]; pe.pos[2] = A.start_pos[1]; float gy; if (A.ground.top(pe.pos[0], pe.pos[2], gy)) pe.pos[1] = gy; A.start_pos_set = false; A.cam_on_player = true; }   // v22.3: --pos x z (testes)
    auto la = std::make_unique<LiveActor>();
    std::string err;
    const ActorLook look = look_of(A.pc);                   // a aparencia escolhida na criacao de personagem
    ActorBuildOptions opt;
    opt.look = &look;
    if (!build_actor(A.vfs, pe, la->a, err, opt)) { LOGF("jogador: %s", err.c_str()); return; }
    la->a.entity = -1;
    { Prototype PP; A.player_weapon_built = read_prototype(A.vfs, pe.prototype, PP) ? PP.weapon : std::string(); }
    actor_gl_upload(la->a, la->g, A.aniso);
    LOGF("jogador: %s em (%.1f, %.1f, %.1f), angulo %.2f", la->a.description.c_str(), pe.pos[0], pe.pos[1], pe.pos[2], pe.yaw);
    A.game_actors.push_back(std::move(la));
}

// ------------------------------------------------------------------------------------------------ boneco da criacao de personagem (v20)
// Print do original (83004cb4, aba STATS): o personagem aparece inteiro, em pe, parado (Idle), sobre o fundo escuro do quadro a
// direita das "Derived Statistics" (800x600: x 612..783, y 30..305 -> tela virtual 783..1002 x 38..390), um pouco virado.
// Na aba THRESHOLDS o quadro mostra as resistencias e o boneco nao aparece. FOV 35 = sys.ini [CharGen] "Camera FOV".
void draw_chargen_actor() {
    GuiScreen* s = scr("CharacterGeneration");
    if (!s) return;
    if (const GuiWidget* th = s->find("winThresholds"); th && !s->is_hidden(th)) return;
    const std::string proto = "Default_PC.CRT";             // base: o prototipo do jogador; a aparencia escolhida troca corpo/partes/pele
    const ActorLook look = look_of(A.pc);
    const std::string key = proto + "#" + look_key(look);
    if (!A.cg_actor || A.cg_actor_proto != key) {
        if (A.cg_actor) actor_gl_release(A.cg_actor->g);
        A.cg_actor.reset();
        MapEntity pe;
        pe.kind = "CRT"; pe.prototype = proto;
        auto la = std::make_unique<LiveActor>();
        std::string err;
        A.cg_actor_proto = key;
        ActorBuildOptions opt;
        std::vector<std::string> notes;
        opt.look = &look; opt.log = &notes;
        const bool ok = build_actor(A.vfs, pe, la->a, err, opt);
        for (const std::string& nt : notes) LOGF("criacao de personagem: %s", nt.c_str());
        if (!ok) { LOGF("criacao de personagem: boneco 3D: %s", err.c_str()); return; }
        actor_gl_upload(la->a, la->g, A.aniso);
        LOGF("criacao de personagem: boneco 3D %s (altura %.1f)", la->a.description.c_str(), la->a.height);
        A.cg_actor = std::move(la);
    }
    Actor& a = A.cg_actor->a;
    a.yaw = setting("ChargenActorYaw", 200.f) * kPi / 180.f;
    a.animate(static_cast<float>(A.t));
    const float sc = std::min(static_cast<float>(A.w) / 1024.f, static_cast<float>(A.h) / 768.f);
    const float ox = (static_cast<float>(A.w) - 1024.f * sc) * 0.5f, oy = (static_cast<float>(A.h) - 768.f * sc) * 0.5f;
    const int vx = static_cast<int>(ox + 783.f * sc), vy = static_cast<int>(static_cast<float>(A.h) - (oy + 390.f * sc));
    const int vw = static_cast<int>(219.f * sc), vh = static_cast<int>(352.f * sc);
    glViewport(vx, vy, vw, vh);
    glEnable(GL_SCISSOR_TEST);
    glScissor(vx, vy, vw, vh);
    glClear(GL_DEPTH_BUFFER_BIT);
    const float h = a.height > 1.f ? a.height : 18.f;
    const float fov = sysf("chargen.camera fov", 35.f);
    // o boneco ocupa ~90% da altura do quadro (print: dos pes y 300 a cabeca y 58, de 275)
    const float dist = (h * 0.5f / 0.80f) / std::tan(fov * 0.5f * kPi / 180.f);
    const float eye[3] = {a.pos[0], a.pos[1] + h * 0.55f, a.pos[2] - dist};
    const float tgt[3] = {a.pos[0], a.pos[1] + h * 0.5f, a.pos[2]};
    const M4 P = perspective(fov, static_cast<float>(vw) / static_cast<float>(std::max(1, vh)), dist * 0.1f, dist * 4.f);
    const M4 V = look_at(eye, tgt);
    glMatrixMode(GL_PROJECTION); glLoadMatrixf(P.m);
    glMatrixMode(GL_MODELVIEW); glLoadMatrixf(V.m);
    glDisable(GL_FOG);
    actor_gl_draw(a, A.cg_actor->g, A.menu_light, false);
    actor_gl_draw(a, A.cg_actor->g, A.menu_light, true);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glViewport(0, 0, A.w, A.h);
}


// v22.1: NEVOA DE GUERRA (como a demo, segundo o open-vanburen, MIT): visibilidade = max(1 - smoothstep(27, 34, distancia ao jogador), piso).
// Na demo o mapa inteiro aparece mais escuro fora do disco de luz que acompanha o jogador, e as pessoas e objetos somem fora dele.
// Feito no OpenGL fixo: uma textura radial (disco claro, borda suave, fora = piso) projetada no plano x,z por texgen; a geometria e
// desenhada de novo multiplicando a cor da tela (glBlendFunc(ZERO, SRC_COLOR), profundidade EQUAL). FogOfWar=0 desliga; FogFloor = piso.
float fow_visibility(float x, float z) {
    LiveActor* P = player_actor();
    if (!P || setting("FogOfWar", 1.f) < 0.5f) return 1.f;
    const float d = std::hypot(x - P->a.pos[0], z - P->a.pos[2]);
    const float t = std::clamp((d - 27.f) / 7.f, 0.f, 1.f), sm = t * t * (3.f - 2.f * t);
    return std::max(1.f - sm, setting("FogFloor", 0.4f));
}
void draw_fog_of_war() {
    LiveActor* P = player_actor();
    if (!P || setting("FogOfWar", 1.f) < 0.5f || A.wire) return;
    static GLuint tex = 0;
    static float made_floor = -1;
    // v23.1: Darkness = o quanto fica escuro fora da area que o jogador ve: original (padrao, como a demo: quase preto), medium, light (o
    // do v22), off. FogFloor no F3VB.ini ainda manda, se existir.
    const std::string dk = lower_ascii(A.cfg.get("Darkness", "original"));
    if (dk == "off") return;
    const float floor_def = dk == "light" ? 0.4f : dk == "medium" ? 0.25f : 0.1f;
    // area clara: no print do original o circulo ocupa ~80% da largura da tela (raio ~32 unidades, borda de ~6)
    const float r_in = dk == "original" ? 32.f : 27.f, r_soft = dk == "original" ? 6.f : 7.f;
    const float floor_v = std::clamp(A.cfg.values.count("FogFloor") ? setting("FogFloor", floor_def) : floor_def, 0.f, 1.f);
    const int N = 128;
    const float R = 48.f;                                    // a textura cobre +-48 unidades em volta do jogador
    static float made_r = -1;
    if (!tex || made_floor != floor_v || made_r != r_in) {
        made_r = r_in;
        std::vector<std::uint8_t> px(static_cast<std::size_t>(N) * N * 4);
        for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
            const float dx = (static_cast<float>(x) + 0.5f) / N * 2.f - 1.f, dz = (static_cast<float>(y) + 0.5f) / N * 2.f - 1.f;
            const float d = std::sqrt(dx * dx + dz * dz) * R;
            const float t = std::clamp((d - r_in) / r_soft, 0.f, 1.f), sm = t * t * (3.f - 2.f * t);
            const std::uint8_t v = static_cast<std::uint8_t>(255.f * std::max(1.f - sm, floor_v) + 0.5f);
            std::uint8_t* q = &px[(static_cast<std::size_t>(y) * N + static_cast<std::size_t>(x)) * 4];
            q[0] = q[1] = q[2] = v; q[3] = 255;
        }
        if (!tex) glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, N, N, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /*CLAMP_TO_EDGE*/); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
        made_floor = floor_v;
    }
    // borda da textura = piso: fora dos 40 unidades o CLAMP repete a borda (o piso)
    const float sx[4] = {1.f / (2.f * R), 0.f, 0.f, 0.5f - P->a.pos[0] / (2.f * R)};
    const float tz[4] = {0.f, 0.f, 1.f / (2.f * R), 0.5f - P->a.pos[2] / (2.f * R)};
    gl_single_texture_unit();                                 // unidade 0 ativa, a 1 (lightmap) desligada
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR); glTexGenfv(GL_S, GL_OBJECT_PLANE, sx);
    glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR); glTexGenfv(GL_T, GL_OBJECT_PLANE, tz);
    glEnable(GL_TEXTURE_GEN_S); glEnable(GL_TEXTURE_GEN_T);
    glEnable(GL_BLEND); glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    glDepthFunc(GL_EQUAL); glDepthMask(GL_FALSE);
    glDisable(GL_FOG); glDisable(GL_ALPHA_TEST);
    glColor4f(1, 1, 1, 1);
    A.game_map.draw_geometry_only();
    // v23.3: no original o que esta fora da area do jogador fica PRETO ate a borda do mapa e alem (Wine, comeco do Junktown). Os translucidos
    // (ceu/neblina da borda) tambem escurecem: profundidade LEQUAL, porque eles nao gravam profundidade.
    glDepthFunc(GL_LEQUAL);
    A.game_map.draw_geometry_only(true);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_GEN_S); glDisable(GL_TEXTURE_GEN_T);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_TEXTURE_2D);
}

// v22.2: X no chao onde o clique mandou o jogador (some em 1,2 s ou quando ele chega)
void draw_click_mark() {
    const float age = static_cast<float>(A.t - A.mark_t);
    LiveActor* P = player_actor();
    if (age < 0 || age > 1.2f || !P || (P->path.empty() && age > 0.3f)) return;
    const float a = std::clamp(1.2f - age, 0.f, 1.f), r = 1.1f + 0.4f * (1.f - a);
    gl_single_texture_unit();
    glDisable(GL_TEXTURE_2D); glDisable(GL_LIGHTING); glDisable(GL_FOG); glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glLineWidth(3.f);
    const float x = A.mark_pos[0], y = A.mark_pos[1] + 0.15f, z = A.mark_pos[2];
    glBegin(GL_LINES);
    glColor4f(0.f, 0.f, 0.f, 0.6f * a);
    glVertex3f(x - r, y - 0.05f, z - r); glVertex3f(x + r, y - 0.05f, z + r); glVertex3f(x - r, y - 0.05f, z + r); glVertex3f(x + r, y - 0.05f, z - r);
    glColor4f(0.35f, 1.f, 0.35f, a);
    glVertex3f(x - r, y, z - r); glVertex3f(x + r, y, z + r); glVertex3f(x - r, y, z + r); glVertex3f(x + r, y, z - r);
    glEnd();
    glLineWidth(1.f);
    glDisable(GL_BLEND); glEnable(GL_DEPTH_TEST);
    glColor4f(1, 1, 1, 1);
}

void draw_actors(std::vector<std::unique_ptr<LiveActor>>& v) {
    ActorLight L = &v == &A.menu_actors ? A.menu_light : A.game_light;
    L.realtime = gfx::lights().realtime;                                       // v23.1: normais + cor do material (o shader ilumina)
    if (v.empty()) return;
    for (auto& a : v) {
        if (a->rag && a->rag->active) {
            const float y0 = a->a.pos[1];
                        // o chao e procurado sempre a partir do nivel onde o personagem estava (nao do ponto do corpo): perto de paredes o .8tre
            // tem triangulos inclinados e, com a referencia no proprio corpo, o ragdoll "escalava" a parede ate o teto do Vault
            ragdoll_update(a->a, *a->rag, A.t, [y0](float x, float z, float) { float y; return A.ground.height(x, z, y0 + 0.8f - Ground::kStepUp, y) ? y : y0; });
        } else {
            a->a.animate(static_cast<float>(A.t));
            // v22.1: morto pela animacao original: no fim do clipe, o osso mais baixo encosta no chao (antes o corpo "dobrado" afundava
            // os membros no chao ou ficava flutuando; medido no fim de ProneB_Una_Death_01)
            if (a->dead && !a->death_settled && a->a.cur_anim == AN_DEATH && a->a.anim_done(static_cast<float>(A.t)) && !a->a.parts.empty()) {
                float M[16]; a->a.model_matrix(M);
                float lo = 1e9f;
                for (const auto& w : a->a.parts[0].scene.joint_world) lo = std::min(lo, M[1] * w.m[12] + M[5] * w.m[13] + M[9] * w.m[14] + M[13]);
                float gy;
                if (lo < 1e8f && A.ground.height(a->a.pos[0], a->a.pos[2], a->a.pos[1] + 0.5f, gy)) {
                    const float dy = (gy + 0.15f) - lo;
                    if (std::fabs(dy) > 0.1f && std::fabs(dy) < 4.f) { a->a.pos[1] += dy; LOGF("morte: %s assentado no chao (%.2f unidades)", a->name.c_str(), dy); }
                }
                a->death_settled = true;
            }
        }
    }
    // v22.1: nevoa de guerra: pessoas e objetos fora do disco de luz do jogador nao aparecem (portas e o proprio jogador sempre)
    auto shown = [&](const std::unique_ptr<LiveActor>& a) {
        if (a->hidden) return false;                                         // v22.2: DeactivateEntity (a emboscada do Junktown)
        if (A.fp && &v == &A.game_actors && a.get() == player_actor()) return false;   // v22.3: primeira pessoa nao desenha o proprio corpo
        if (&v != &A.game_actors || a->a.door || a.get() == player_actor()) return true;
        if (!a->creature || a->breakable) return true;                     // v23.5: objetos (computador, gerador, prateleira) ficam no mapa, so mais escuros, como no original (Wine: o computador do Vault aparece fora do disco de luz)
        return fow_visibility(a->a.pos[0], a->a.pos[2]) > setting("FogFloor", 0.4f) + 0.05f || setting("FogOfWar", 1.f) < 0.5f;
    };
    if (&v != &A.game_actors) {
        for (auto& a : v) if (shown(a)) actor_gl_draw(a->a, a->g, L, false);
        for (auto& a : v) if (shown(a)) actor_gl_draw(a->a, a->g, L, true);
        return;
    }
    // v23: luzes e tintas dos efeitos em cada personagem, e os modelos dos efeitos (discos da selecao, cone do console)
    A.vfx.build_extras(A.fx_draw, A.fx_tints, A.fx_lights);
    if (std::getenv("F3VB_FXDEBUG")) { static double tl = 0; if (A.t - tl > 1.0) { tl = A.t; LOGF("fxdebug: sel %d fx %d | %zu modelos %zu tintas %zu luzes | grupos %zu", A.sel_actor, A.sel_fx, A.fx_draw.size(), A.fx_tints.size(), A.fx_lights.size(), A.vfx.groups()); } }
    auto light_for = [&](std::size_t i, const LiveActor& a) {
        ActorLight l = L;
        if (A.vfx_on) for (const VfxLightOut& o : A.fx_lights) {                // luz pontual do efeito clareia quem esta perto (fogo, console)
            const float dx = a.a.pos[0] - o.pos[0], dy = a.a.pos[1] + 3.f - o.pos[1], dz = a.a.pos[2] - o.pos[2];
            const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (d >= o.range || o.range <= 0.f) continue;
            const float k = (1.f - d / o.range) * 0.9f;
            for (int c = 0; c < 3; ++c) l.ambient[c] = std::min(1.6f, l.ambient[c] + o.rgb[c] * k);
        }
        for (const VfxTint& t : A.fx_tints)                                     // selecao: o modelo inteiro na cor do efeito
            if (t.tag == "sel" && static_cast<int>(i) == A.sel_actor) {
                l.override_color = true; l.color[0] = t.rgb[0]; l.color[1] = t.rgb[1]; l.color[2] = t.rgb[2]; l.color[3] = 1.f;
                if (!t.ignore_lighting) for (int c = 0; c < 3; ++c) l.color[c] = std::min(1.f, l.color[c] * 1.2f);
            }
        return l;
    };
    for (int pass = 0; pass < 2; ++pass)
        for (std::size_t i = 0; i < v.size(); ++i) if (shown(v[i])) actor_gl_draw(v[i]->a, v[i]->g, light_for(i, *v[i]), pass == 1);
    draw_fx_models();
}

// v23: modelos B3D dos efeitos (VFXEFFECTTYPE_MODEL). Montados uma vez (como o navegador de objetos monta um modelo sem prototipo) e
// desenhados com a base do efeito, a escala de cada eixo, a cor e a fase (somando = RP_BLEND_ADD).
void draw_fx_models() {
    gfx::set_draw_kind(gfx::KIND_EFFECT);
    for (const VfxModelDraw& d : A.fx_draw) {
        if (d.tag == "sel") continue;                                            // discos da selecao: em draw_effects (quadrado no chao)
        if (!A.vfx_on) continue;
        auto& slot = A.fx_models[lower_ascii(d.model)];
        if (!slot) {
            slot = std::make_unique<LiveActor>();
            MapEntity e; e.kind = "FX";
            ActorBuildOptions o; o.with_weapon = false; o.model_override = d.model.substr(0, d.model.rfind('.'));
            std::string err;
            if (build_actor(A.vfs, e, slot->a, err, o)) { actor_gl_upload(slot->a, slot->g, 1.f); slot->a.animate(0); LOGF("efeitos: modelo %s montado", d.model.c_str()); }
            else LOGF("efeitos: modelo %s nao montou: %s", d.model.c_str(), err.c_str());
        }
        if (!slot->g.uploaded) continue;
        // matriz = T(pos) * base * escala do efeito * (escala do esqueleto 10,24 com o espelho do Z do F3M, como o Actor::model_matrix)
        float M[16];
        const float k = slot->a.scale;
        for (int c = 0; c < 3; ++c) {
            const float sc = d.scale[c] * k * (c == 2 ? -1.f : 1.f);
            for (int r = 0; r < 3; ++r) M[c * 4 + r] = d.basis[c * 3 + r] * sc;
            M[c * 4 + 3] = 0;
        }
        M[12] = d.pos[0]; M[13] = d.pos[1] + (d.tag == "sel" ? 0.25f : 0.f); M[14] = d.pos[2]; M[15] = 1;   // discos: um pouco acima do chao (sem brigar com o piso)
        ActorLight l = A.game_light;
        l.matrix = M;
        l.override_color = d.use_color; std::memcpy(l.color, d.rgba, sizeof l.color);
        l.mode = d.tag == "sel" || d.phase == VFX_ADD ? 1 : d.phase == VFX_OPAQUE ? 0 : 2;     // discos da selecao: somando (brilho)
        if (const char* dbg = std::getenv("F3VB_FXDEBUG"); dbg && (dbg[0] == '2' || dbg[0] == '3' || dbg[0] == '4')) { l.mode = dbg[0] == '2' ? 0 : dbg[0] == '3' ? 1 : 2; l.color[0] = 1; l.color[1] = 0; l.color[2] = 1; l.color[3] = 1; }
        if (std::getenv("F3VB_FXDEBUG")) { static double tl = 0; if (A.t - tl > 1.0) { tl = A.t; LOGF("fxdebug modelo %s: pos %.1f %.1f %.1f escala %.2f %.2f %.2f (ator %.2f, %zu malhas, partes %zu) modo %d cor %.2f %.2f %.2f %.2f", d.model.c_str(), d.pos[0], d.pos[1], d.pos[2], d.scale[0], d.scale[1], d.scale[2], k, slot->a.parts.empty() ? 0 : slot->a.parts[0].scene.meshes.size(), slot->a.parts.size(), l.mode, l.color[0], l.color[1], l.color[2], l.color[3]); } }
        actor_gl_draw(slot->a, slot->g, l, false);
        if (l.mode == 0) actor_gl_draw(slot->a, slot->g, l, true);
    }
}

void finish_loading() {
    std::string err;
    const std::string name = A.pending_map;
    A.pending_map.clear();
    load_step("tela de carga desenhada; soltando o mapa anterior");
    release_actors(A.game_actors);
    A.game_map.release();
    A.game_ok = load_map_into(A.game_map, name, err);
    if (!A.game_ok) {
        LOGF("FALHA ao montar o mapa %s: %s", name.c_str(), err.c_str());
        enter_mainmenu();
        message(cp(tr("Não consegui abrir o mapa ") + name + ".\n" + err), 1);
        return;
    }
    load_step("modelos 3D das entidades");
    build_actors(A.game_map.map(), A.game_actors);
    load_step("colisao, jogador, efeitos e scripts");
    // v22: grade de colisao .col (objetos e paredes bloqueiam o caminho). So nos mapas com ponto de entrada (os jogaveis da demo):
    // medido na sandbox, nos mapas sem entrada (cavernas 04_*, 02_05 abrigo) a grade nao bate com o chao do .8tre (60-70% "bloqueado")
    A.ground.use_col = setting("ColGrid", 1.f) > 0.5f && !A.game_map.map().entries.empty();
    A.ground.build(A.game_map.map());
    LOGF("colisao: grade .col %s", A.ground.col_loaded() ? (A.ground.use_col ? "ligada (44 = objetos, 47 = bloqueado)" : "carregada mas desligada (ColGrid=0 ou mapa sem ponto de entrada)") : "ausente ou de outro tamanho (mapa de teste)");        // v21: o chao vem antes do jogador (sem ponto de entrada, ele nasce no chao do meio do mapa)
    spawn_player(A.game_map.map());
    A.next_entry_id = -1; A.travel_armed = false;              // v22: a entrada de viagem vale so uma vez; precisa sair do gatilho antes de viajar de novo
    A.vfx.clear();                                             // v23.1: antes dos scripts (ver start_map_effects)
    A.sounds.clear();
    start_entity_effects();
    init_gameplay();
    A.game_light = light_for(A.game_map.map());
    place_camera_at_start();
    start_map_effects();
    apply_pending_save();
    update_door_blockers();
    LOGF("colisao: %zu porta(s) fechada(s) bloqueando o caminho", A.ground.blockers());
    if (A.pending_cam_set) { A.cam = A.pending_cam; A.pending_cam_set = false; clamp_camera(); }
    A.mode = Mode::Game;
    A.esc_open = false; A.panel = 0; A.dlg_open = false;
    // v23: sem vento fixo: o vento, os coiotes e os bipes vem das instancias de som de cada mapa (start_map_effects)
    if (GuiScreen* ab = scr("Actionbar")) {
        ab->offset_y = 604.f;                                    // 604 + 164 = 768: as telas do jogo ficam acima da barra (medido nos .int)
        ab->set_text("lblName", cp(A.pc.name));
        ab->set_text("lblActionPointsValue", A.pc.derived(1));
        // v20, pelo print do jogo original (9db4e32a): so o 1o quadro do grupo aparece (nome do jogador), os outros 5 ficam escondidos.
        for (int k = 1; k <= 5; ++k) { char nm[16]; std::snprintf(nm, sizeof nm, "picPlayer%02d", k); ab->set_hidden(nm, true); }
        // Arma 1 desarmada: "PUNCH" (texto 888 do .stf) em cima, "AP3" embaixo. Arma 2 aparece apagada (desabilitada) com o mesmo texto.
        std::string punch = stf1(888);
        LOGF("barra de acoes: modo da arma 1 = \"%s\" (texto 888)", punch.c_str());
        if (punch.empty()) punch = "PUNCH";
        for (const char* w : {"01", "02"})
            for (const char* st : {"_up", "_down"}) {
                ab->set_text(std::string("lblWeapon") + w + "Mode" + st, punch);
                ab->set_text(std::string("lblWeapon") + w + "AP" + st, "AP3");
            }
        // v21: a arma 2 fica normal, SEM a camada cinza do v20 (pedido do autor; o cinza imitava o print do original)
        // Mostradores HEALTH/FATIGUE/EVASION: no print do original os tres marcam 000 (a demo nao liga esses contadores).
        // Desenhados com as imagens f3_digit_N.tga, um digito por janela (centena, dezena, unidade).
        auto digits = [&](const char* name, int v) {
            v = std::clamp(v, 0, 999);
            const int d[3] = {v / 100, (v / 10) % 10, v % 10};
            const char* suf[3] = {"100", "10", "1"};
            for (int i = 0; i < 3; ++i) ab->set_image(std::string("win") + name + "Digit" + suf[i], "f3_digit_" + std::to_string(d[i]) + ".tga");
        };
        digits("Health", A.pc.hit_points()); digits("Fatigue", 0); digits("Evasion", std::max(0, vb::evasion(A.pc)));   // v21: vida de verdade (muda no combate)
    }
    A.log_lines.clear(); A.log_green.clear(); A.log_red.clear();
    A.log_lines.push_back("-Welcome to Fallout");                // primeira linha do registro no print do original (nao esta no .stf)
    if (GuiScreen* inv = scr("Inventory")) {
        for (int k = 1; k <= 13; ++k) {                          // rotulos de pericia do inventario estao em ordem alfabetica: casa pelo id do texto
            char nm[32]; std::snprintf(nm, sizeof nm, "lblSkill%02d", k);
            if (GuiWidget* w = inv->find(nm)) {
                const int skill = static_cast<int>(w->text_id) - 82;
                if (skill >= 1 && skill <= 13) inv->set_text(std::string(nm) + "Value", std::to_string(A.pc.skill_total(skill)));
            }
        }
    }
    LOGF("== jogo: %s ==", A.game_map.map().name.c_str());
}

// ------------------------------------------------------------------------------------------------ dialogo (Dialog.int + VM)
std::string entity_text(const MapEntity& e) { return e.prototype + " " + e.instance + " " + e.name + " " + e.script; }
std::string clean_name(const MapEntity& e) {
    std::string n = e.name.empty() ? e.instance : e.name;
    std::size_t i = 0;
    while (i < n.size() && ((n[i] >= '0' && n[i] <= '9') || n[i] == ' ' || n[i] == '_')) ++i;     // "00 Corporal Armstrong" -> "Corporal Armstrong"
    return n.substr(i);
}

// v22.1/v23.3: nome para mostrar. 1) o nome do prototipo no .stf (GENT[0]); 2) nome da entidade no mapa ("00 Corporal Armstrong");
// 3) o nome do arquivo do prototipo arrumado ("Critters00_TMCommunist_Insurgent_F1.CRT" -> "Communist Insurgent"). Nunca o nome cru.
std::string pretty_proto_name(const std::string& proto) {
    std::string n = proto;
    const std::size_t dot = n.rfind('.'); if (dot != std::string::npos) n = n.substr(0, dot);
    for (const char* pre : {"Critters00_TM", "Critters", "Useable_Objects", "DS_Props", "Weapons", "Ammo", "Armor", "Clothing"})
        if (n.rfind(pre, 0) == 0) { n = n.substr(std::strlen(pre)); break; }
    std::vector<std::string> tok; std::string cur;
    auto flush = [&] { if (!cur.empty()) tok.push_back(cur); cur.clear(); };
    for (std::size_t i = 0; i < n.size(); ++i) {
        const char c = n[i];
        if (c == '_' || c == ' ') { flush(); continue; }
        if (std::isupper(static_cast<unsigned char>(c)) && !cur.empty() && std::islower(static_cast<unsigned char>(cur.back()))) flush();   // FloatingEyeBot
        cur += c;
    }
    flush();
    std::string out;
    for (std::string t : tok) {
        const bool code = t.size() <= 2 || std::any_of(t.begin(), t.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
        if (code || t == "Gun" || t == "Shiv" || t == "TM") continue;
        if (t == "Insugent") t = "Insurgent";          // erro de digitacao no nome do arquivo da demo
        out += (out.empty() ? "" : " ") + t;
    }
    if (out == "Dog Stray") out = "Stray Dog";
    return out.empty() ? proto : out;
}
// v22.4: nome so vale se tiver letra (o eyebot do Vault saia como ": \"UNABLE TO PATROL\"" no log: nome em branco)
bool has_letter(const std::string& s) { for (char c : s) if (std::isalpha(static_cast<unsigned char>(c))) return true; return false; }
std::string display_name(const MapEntity& e, const Prototype& P) {
    // v23.3: o nome do PROTOTIPO no .stf vem primeiro, como no jogo original (conferido no Wine: o mouse em cima do Cpl. Armstrong mostra
    // "GMC Soldier", o GENT[0] = texto 427 do .stf; "00 Corporal Armstrong" e so o nome da entidade no editor do mapa)
    if (P.name_id) { const std::string t = stf1(static_cast<int>(P.name_id)); if (has_letter(t)) return t; }
    if (!e.name.empty()) { const std::string c = clean_name(e); if (has_letter(c)) return c; }
    const std::string p = pretty_proto_name(e.prototype);
    return has_letter(p) ? p : std::string("?");
}

bool entity_has_dialogue(int i) {
    const MapData& m = A.game_map.map();
    if (i < 0 || i >= static_cast<int>(m.entities.size())) return false;
    return !A.scripts.match_dialogue(entity_text(m.entities[static_cast<std::size_t>(i)])).empty();
}

bool net_talk(int ent); void net_pick(std::size_t i); void net_talk_close();
std::vector<std::string> dialog_choices() { if (!A.dsess) return A.dlg_open ? A.rdlg : std::vector<std::string>(); std::vector<std::string> v; for (const auto& c : A.dsess->choices()) v.push_back(c.text); return v; }      // v24.3: as respostas (daqui ou de quem hospeda)
void close_dialog() { if (A.dlg_open && !A.dsess) net_talk_close(); A.rdlg.clear(); A.dlg_open = false; A.dsess.reset(); A.dinst.reset(); LOGF("dialogo fechado"); }

void update_dialog_screen() {
    GuiScreen* s = scr("Dialog");
    if (!s) return;
    std::string npc_text = A.rdlg_text;
    if (A.dsess) for (auto it = A.dsess->lines().rbegin(); it != A.dsess->lines().rend(); ++it) if (it->who != "Jogador") { npc_text = it->text; break; }
    s->set_text("SpeakerTextLbl", npc_text.empty() ? std::string("...") : npc_text);
    s->set_text("SpeakerNameLbl", A.dlg_npc);
    s->set_text("ListenerNameLbl", cp(A.pc.name));
    s->set_text("ListenerTextLbl", "");                              // as respostas sao desenhadas por cima, uma por linha (ver draw_dialog_replies)
}

void dialog_window(int ent);
void open_dialog(int ent) {
    const MapData& m = A.game_map.map();
    if (ent < 0 || ent >= static_cast<int>(m.entities.size())) return;
    const MapEntity& e = m.entities[static_cast<std::size_t>(ent)];
    const auto cands = A.scripts.match_dialogue(entity_text(e));
    if (cands.empty()) { say("Esta entidade não tem script de diálogo."); return; }
    if (net_talk(ent)) return;                                   // v24.3: na rede quem roda o dialogo e quem hospeda
    std::string err;
    std::vector<std::uint8_t> bytes;
    if (!A.scripts.read(cands[0].path, bytes)) { say("Script de diálogo não abriu."); return; }
    A.dinst = ScriptInstance::from_bytes(bytes, cands[0].name, 1000 + ent, 19, err);
    if (!A.dinst) { say(tr("Script de diálogo não carregou: ") + err); LOGF("dialogo: %s", err.c_str()); return; }
    A.world.bind_dialog(*A.dinst, f3v::wrt::kEntBase + ent);              // v22.2: GetGlobal/SetGlobal pelo nome, compartilhadas com o mundo
    A.dsess = std::make_unique<DialogSession>(*A.dinst, &A.stf);
    if (!A.dsess->start() || A.dsess->finished()) {
        LOGF("dialogo '%s' terminou ao iniciar: %s", cands[0].name.c_str(), A.dsess->error().c_str());
        say("O diálogo terminou logo ao começar (veja o log).");
        A.dsess.reset(); A.dinst.reset();
        return;
    }
    dialog_window(ent);
    update_dialog_screen();
    LOGF("dialogo com '%s' (script '%s'): %s", clean_name(e).c_str(), cands[0].name.c_str(), A.dsess->lines().empty() ? "" : A.dsess->lines().back().text.c_str());
}
// a janela, o nome e o retrato de quem fala
void dialog_window(int ent) {
    const MapData& m = A.game_map.map(); if (ent < 0 || ent >= static_cast<int>(m.entities.size())) return; const MapEntity& e = m.entities[static_cast<std::size_t>(ent)];
    Prototype P;
    read_prototype(A.vfs, e.prototype, P);
    A.dlg_npc = cp(display_name(e, P));                          // v22.1: o mesmo nome do mouse (nunca o nome cru da instancia)
    A.dlg_open = true;
    A.dlg_hover = -1;
    A.dlg_actor = -1;
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) if (A.game_actors[i]->a.entity == ent) A.dlg_actor = static_cast<int>(i);
    if (GuiScreen* s = scr("Dialog")) {                          // retrato: port_*.dds do prototipo (GCRE); senao pelo nome
        s->clear_image("SpeakerPic");
        if (!P.portrait.empty()) s->set_image("SpeakerPic", P.portrait);
        Prototype pc; if (read_prototype(A.vfs, "Default_PC.CRT", pc) && !pc.portrait.empty()) s->set_image("ListenerPic", pc.portrait);
        if (P.portrait.empty()) {
            const std::string low = lower_ascii(entity_text(e));
            for (const char* p : {"armstrong", "bobby", "commie", "testocles"})
                if (low.find(p) != std::string::npos || (std::strcmp(p, "commie") == 0 && low.find("communist") != std::string::npos)) {
                    s->set_image("SpeakerPic", std::string("port_") + p + ".tga"); break;
                }
        }
    }
}

void dialog_choose(std::size_t i) {
    if (!A.dsess && A.dlg_open) { if (i < A.rdlg.size()) { A.audio.sfx("f3_button_up_01"); net_pick(i); A.rdlg.clear(); } return; }
    if (!A.dsess || i >= A.dsess->choices().size()) return;
    LOGF("  [resposta %zu] %s", i + 1, A.dsess->choices()[i].text.c_str());
    A.audio.sfx("f3_button_up_01");
    A.dsess->choose(i);
    if (A.dsess->finished()) { LOGF("  dialogo terminou"); close_dialog(); return; }
    update_dialog_screen();
}

struct ReplyRow { float x0, y0, x1, y1; };
std::vector<ReplyRow> reply_rows() {
    std::vector<ReplyRow> rows;
    GuiScreen* s = scr("Dialog");
    const auto ch = dialog_choices(); if (!s || ch.empty()) return rows;
    GuiWidget* lw = s->find("ListenerWin");
    const float x0 = lw ? static_cast<float>(lw->rect.x0) + 8.f : 160.f, x1 = lw ? static_cast<float>(lw->rect.x1) - 8.f : 524.f;
    float y = lw ? static_cast<float>(lw->rect.y1) + 4.f : 330.f;
    for (std::size_t i = 0; i < ch.size(); ++i) { rows.push_back({x0, y, x1, y + 16.f}); y += 17.f; }
    return rows;
}

void draw_dialog_replies() {
    const auto ch = dialog_choices(); const auto rows = reply_rows();
    if (rows.empty()) return;
    // v23.3: como no original (conferido no Wine): opcoes em branco sobre a janela translucida, a do mouse em amarelo, sem caixa por
    // tras; os codigos de cor {c...} do .stf (azul nas falas do jogador, vermelho nas do NPC) NAO pintam o texto no jogo original
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const bool hot = static_cast<int>(i) == A.dlg_hover;
        std::uint8_t col[4] = {225, 225, 225, 255};
        if (hot) { col[0] = col[1] = 255; col[2] = 0; }
        A.gl->text("Gothic 821 Condensed BT", 14.f, rows[i].x0, rows[i].y0, std::to_string(i + 1) + ". " + ch[i], col, 0);
    }
}

// ------------------------------------------------------------------------------------------------ cliques
void on_click(GuiScreen* s, const std::string& name) {
    const std::string n = lower_ascii(name);
    LOGF("clique: %s / %s", s ? s->file().name.c_str() : "?", name.c_str());
    if (s == scr("MessageBox")) {
        if (n == "btn1") close_message(1); else if (n == "btn2") close_message(2); else if (n == "btn3") close_message(3);
        return;
    }
    if (s && s == scr("CharGen_NAS")) {                                                  // v23.6
        Character& c = A.pc;
        if (n == "btndone") { A.name_edit = A.name_sel = false; }
        else if (n == "btnage-") c.age = std::max(0, c.age - 1);
        else if (n == "btnage+") c.age = std::min(99, c.age + 1);
        else if (n == "btnmale") c.female = false;
        else if (n == "btnfemale") c.female = true;
        else if (n == "editname") A.name_sel = false;
        refresh_chargen();
        return;
    }
    if (s == scr("Mainmenu")) {
        if (n == "newgamebtn") { new_character(); enter_chargen(false); }
        else if (n == "loadgamebtn") open_options(TAB_LOAD, Mode::MainMenu);
        else if (n == "optionsbtn") open_options(TAB_GAME, Mode::MainMenu);
        else if (n == "multibtn") open_options(TAB_MULTI, Mode::MainMenu);      // v24.3: rede por IP (o original so mostra um aviso)
        else if (n == "cinematicsbtn") play_videos({"IPlogo.mve", "BISlogo.mve"}, [] { enter_mainmenu(); });
        else if (n == "quitbtn") PostQuitMessage(0);
        return;
    }
    if (s == scr("EscapeMenu")) {
        if (n == "continuebtn") A.esc_open = false;
        else if (n == "loadbtn") open_options(TAB_LOAD, Mode::Game);
        else if (n == "optionsbtn") open_options(TAB_GAME, Mode::Game);
        else if (n == "quitbtn") message(stf1(34), 2, [](int r) { if (r == 1) enter_mainmenu(); });      // "Do you really want to go back to the main menu?"
        return;
    }
    if (s == scr("CharacterGeneration")) {
        Character& c = A.pc;
        if (A.chargen_view && n != "btndone" && n != "btncancel" && n != "btnoptions" && n != "btnstats" && n != "btnthresholds") return;
        for (int k = 0; k < SPECIAL_COUNT; ++k) {
            const std::string code = lower_ascii(special_code(k));
            if (n == "btn" + code + "+") { c.inc(k); refresh_chargen(); return; }
            if (n == "btn" + code + "-") { c.dec(k); refresh_chargen(); return; }
        }
        if (n.rfind("btnskill", 0) == 0) {
            const int k = std::atoi(n.c_str() + 8);
            if (!c.toggle_tag(k)) message(stf1(99), 1);                                                    // "You already have the maximum of three tag skills!"
            refresh_chargen(); return;
        }
        if (n.rfind("btntrait", 0) == 0 && n.size() > 8 && n[8] >= '0' && n[8] <= '9') {
            if (!c.toggle_trait(std::atoi(n.c_str() + 8))) {
                if (c.traits.size() >= Character::kMaxTraits) message(stf1(175), 1);                 // "You already have the maximum of two traits!"
                else message(cp(tr("Gaste os pontos de atributo antes de tirar o Gifted.")), 1);
            }
            refresh_chargen(); return;
        }
        if (n.rfind("btnappearance", 0) == 0 && n.size() == 15 && std::isdigit(static_cast<unsigned char>(n[13])) && std::isdigit(static_cast<unsigned char>(n[14]))) {
            const int col = n[13] - '0', row = n[14] - '0';
            if (col >= 1 && col <= 7 && row >= 1 && row <= 6) {
                const int i = A.app_off[col] + row - 1;
                if (i < static_cast<int>(appearance_list(col).size())) c.look[static_cast<std::size_t>(col)] = i;
                refresh_chargen();
            }
            return;
        }
        if (n.rfind("btnappearanceup", 0) == 0 || n.rfind("btnappearancedown", 0) == 0) {
            const bool up = n[13] == 'u';
            const int col = std::atoi(n.c_str() + (up ? 15 : 17));
            if (col >= 1 && col <= 7) { A.app_off[col] += up ? -1 : 1; refresh_chargen(); }
            return;
        }
        // v23.6: os tres abrem o mesmo painel (CharGen_NAS), como no original; antes cada um trocava o valor direto
        if ((n == "btnsex" || n == "btnage" || n == "btnname") && scr("CharGen_NAS") && !A.chargen_view) { A.name_edit = true; A.name_sel = true; refresh_chargen(); return; }
        if (n == "btnsex" || n == "btnage" || n == "btnname") return;
        if (n == "btnstats" || n == "btnthresholds") {
            const bool th = n == "btnthresholds";
            s->set_hidden("winStats", th); s->set_hidden("winThresholds", !th);
            return;
        }
        if (n == "btnoptions") { open_options(TAB_GAME, Mode::CharGen); return; }
        if (n == "btncancel") { if (A.chargen_view) A.mode = Mode::Game; else { A.net_chargen = false; enter_mainmenu(); } return; }
        if (n == "btndone") {
            if (A.chargen_view) { A.mode = Mode::Game; return; }
            if (!c.ready()) { message(stf1(30), 1); return; }                                              // "You must spend all character points and tag skills..."
            LOGF("personagem: %s, %s, %d anos | ST %d PE %d EN %d CH %d IN %d AG %d LK %d | pericias marcadas %zu, tracos %zu", c.name.c_str(), c.female ? "mulher" : "homem", c.age,
                 c.special[0], c.special[1], c.special[2], c.special[3], c.special[4], c.special[5], c.special[6], c.tags.size(), c.traits.size());
            { std::string path; if (save_crt(c, path)) LOGF("ficha gravada: %s", path.c_str()); else LOGF("ficha: nao deu para gravar o .CRT"); }      // v24.3: como o original
            if (A.net_chargen) { A.net_chargen = false; open_options(TAB_MULTI, Mode::MainMenu); return; }
            A.notes.clear(); start_loading(A.game_map_name);
            return;
        }
        return;
    }
    if (s == scr("PipBoy")) {                                                      // v23.3: ALARM / TASKS / MAPS / DOWNLOADS
        const int m = n == "btnalarm" ? 1 : n == "btntasks" ? 2 : n == "btnmaps" ? 3 : n == "btndownloads" ? 4 : -1;
        if (m > 0) { A.pip_mode = m; A.pip_area = -1; A.pip_task = -1; A.pip_map = -1; pipboy_update(); return; }
    }
    if (s == scr("Actionbar")) {
        if (n == "btninventory") { A.panel = A.panel == 1 ? 0 : 1; if (A.panel == 1) refresh_inventory(); }
        else if (n == "btnpipboy") { A.panel = A.panel == 2 ? 0 : 2; A.pip_mode = 0; }
        else if (n == "btnoptions") open_options(TAB_GAME, Mode::Game);
        else if (n == "btncharacter") enter_chargen(true);
        else if (n == "btnsneak") {                                              // v22.1: furtividade (anda devagar; inimigos percebem mais perto)
            A.sneaking = !A.sneaking;
            log_line(A.sneaking ? tr("Você começa a se esgueirar.") : tr("Você para de se esgueirar."));   // v23.2: textos do F3.exe
            LOGF("furtividade: %s (Sneak %d)", A.sneaking ? "ligada" : "desligada", A.pc.skill_total(12));
        }
        else if (n == "btnuseskill") { A.skill_mode = !A.skill_mode; say(A.skill_mode ? tr("Use Skill: clique numa porta, console ou máquina") : tr("Perícia cancelada"), 2.0); }
        else if (n == "btnweapon01" && current_mode_is_reload()) { reload_player_weapon(true); }   // v23.2: modo RELOAD: clicar recarrega
        else if (n.rfind("btnweapon", 0) == 0) { A.attack_mode = !A.attack_mode; A.wasd_moving = false;
#ifdef __ANDROID__
            say(A.attack_mode ? "Modo de ataque: clique num alvo" : "Modo de ataque desligado", 1.5); }
#else
            say(A.attack_mode ? "Modo de ataque: W A S D andam, clique ataca (espaço ou Esc sai)" : "Modo de ataque desligado", 2.0); }
#endif
        return;
    }
    for (int t = 0; t < TAB_COUNT; ++t) {
        if (s != scr(kTabInt[t])) continue;
        if (n == "btndone" || n == "btncancel") { save_settings(); close_options(); return; }
        if (n == "btndefault") {
            for (const char* k : {"MasterVolume", "MusicVolume", "SfxVolume", "AmbientVolume"}) A.cfg.values.erase(k);
            apply_sliders(); apply_volumes(); save_settings(); return;
        }
        // v22.2: LOAD/SAVE com espacos (QUICKSAVE e SLOT 01..10), como no Fallout
        if (n == "btnsave") {
            std::string e;
            const int sl = A.slot_sel < 0 ? 1 : A.slot_sel;
            if (save_game_slot(sl, e)) { scan_saves(); select_slot(sl); message(cp(tr("Jogo salvo.")), 1); }
            else message(cp(tr("Não salvou: ") + e), 1);
            return;
        }
        if (n == "btnload") {
            std::string e;
            if (A.slot_sel < 0 || !load_game_slot(A.slot_sel, e)) message(cp(tr("Não carregou: ") + (e.empty() ? tr("espaço vazio") : e)), 1);
            return;
        }
        if (n == "btndelete") {
            const int sl = A.slot_sel;
            const bool had = sl >= 0 && DeleteFileW(widen(slot_path(sl)).c_str()) != 0;
            if (had) DeleteFileW(widen(slot_path(sl, ".bmp")).c_str());
            scan_saves(); select_slot(sl);
            message(cp(tr(had ? "Jogo salvo apagado." : "Não há jogo salvo para apagar.")), 1); return;
        }
        return;
    }
    if (s == scr("Inventory")) return;                                                    // v22.1: tratado em inventory_click
}

// v23.6: o ponto cai na moldura do painel NOME/IDADE/SEXO (aberto)? Entao nao passa para os botoes de ST/PE embaixo.
bool nas_covers(GuiScreen* s, float x, float y) {
    if (!A.name_edit || !s || s != scr("CharGen_NAS")) return false;
    const GuiWidget* w = s->find("winNAS");
    return w && x >= w->rect.x0 && x < w->rect.x1 && y >= w->rect.y0 && y < w->rect.y1;
}

// telas que recebem o mouse agora, da de cima para a de baixo
std::vector<GuiScreen*> input_screens() {
    std::vector<GuiScreen*> v;
    if (A.msg_open) { if (GuiScreen* m = scr("MessageBox")) v.push_back(m); return v; }
    switch (A.mode) {
        case Mode::MainMenu: if (GuiScreen* s = scr("Mainmenu")) v.push_back(s); break;
        case Mode::Options: if (GuiScreen* s = scr(kTabInt[A.opt_tab])) v.push_back(s); break;
        case Mode::CharGen:
            if (A.name_edit) if (GuiScreen* n = scr("CharGen_NAS")) v.push_back(n);   // v23.6: o painel por cima
            if (GuiScreen* s = scr("CharacterGeneration")) v.push_back(s);
            break;
        case Mode::Video: case Mode::Browser: case Mode::Tactics: break;
        case Mode::Game:
            if (A.esc_open) { if (GuiScreen* s = scr("EscapeMenu")) v.push_back(s); return v; }
            if (A.panel == 1) { if (GuiScreen* s = scr("Inventory")) v.push_back(s); }
            if (A.panel == 2) { if (GuiScreen* s = scr("PipBoy")) v.push_back(s); }
            if (GuiScreen* s = scr("Actionbar")) v.push_back(s);
            break;
    }
    return v;
}

int options_tab_at(float x, float y) {
    GuiScreen* o = scr("Options");
    if (!o) return -1;
    for (int t = 0; t < TAB_COUNT; ++t)
        if (GuiWidget* w = o->find(kTabPic[t])) if (x >= w->rect.x0 && x < w->rect.x1 && y >= w->rect.y0 && y < w->rect.y1) return t;
    return -1;
}

bool cursor_on_body(const float pos[3], float height, float& dist2);
bool cursor_on_model_box(const LiveActor& L, float& dist2);
int entity_at_mouse() {
    if (A.mode != Mode::Game || !A.game_ok) return -1;
    const MapData& m = A.game_map.map();
    int best = -1; float bd = 1e30f;
    for (std::size_t i = 0; i < m.entities.size(); ++i) {
        const MapEntity& e = m.entities[i];
        if (!A.world.active(f3v::wrt::kEntBase + static_cast<int>(i))) continue;   // v22.2: escondida/destruida por script
        float h = 4.f;                                                  // v22.2: altura do modelo, se houver ator; senao ~4 unidades
        const LiveActor* M = nullptr;
        for (const auto& L : A.game_actors) if (L->a.entity == static_cast<int>(i)) { h = std::clamp(L->a.height, 1.5f, 12.f); M = L.get(); break; }
        float d;
        const bool box = M && !M->creature && (e.kind == "DOR" || e.kind == "USE" || e.kind == "CON") && cursor_on_model_box(*M, d);   // v23.5
        if ((box || cursor_on_body(e.pos.data(), h, d)) && d < bd) { bd = d; best = static_cast<int>(i); }
    }
    return best;
}


// ================================================================================================ jogo de verdade (v21)
// Tudo aqui e do F3VB (a logica do F3.exe nao foi decifrada): numeros marcados como HIPOTESE estao em docs/JOGO.md.
//  - chao: Ground (ground.cpp), altura por raio contra os triangulos do .8tre;
//  - andar: clique no chao -> caminho A* -> animacao de andar/correr do .gr2 da demo, sempre colado no chao;
//  - combate em TEMPO REAL: tecla A (AttackMode do F3.ini) ou clique na arma da barra -> clicar num personagem ataca; o atacado revida.
namespace {
std::mt19937 g_rng(12345);
int rnd(int a, int b) { return a >= b ? a : std::uniform_int_distribution<int>(a, b)(g_rng); }

bool mat_inverse(const float m[16], float inv[16]) {
    float t[16];
    t[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    t[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    t[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    t[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    t[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    t[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    t[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    t[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    t[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    t[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    t[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    t[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
    t[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    t[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    t[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    t[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
    float det = m[0]*t[0] + m[1]*t[4] + m[2]*t[8] + m[3]*t[12];
    if (std::fabs(det) < 1e-20f) return false;
    det = 1.f / det;
    for (int i = 0; i < 16; ++i) inv[i] = t[i] * det;
    return true;
}

// raio da camera pelo pixel do mouse (mundo)
bool mouse_ray(float o[3], float d[3]) {
    float pv[16];
    for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) {
        float v = 0;
        for (int k = 0; k < 4; ++k) v += A.proj.m[k * 4 + r] * A.view.m[c * 4 + k];
        pv[c * 4 + r] = v;
    }
    float inv[16];
    if (!mat_inverse(pv, inv)) return false;
    const float nx = 2.f * static_cast<float>(A.mx) / static_cast<float>(std::max(1, A.w)) - 1.f, ny = 1.f - 2.f * static_cast<float>(A.my) / static_cast<float>(std::max(1, A.h));
    float p[2][3];
    for (int z = 0; z < 2; ++z) {
        const float in[4] = {nx, ny, z ? 1.f : -1.f, 1.f};
        float out[4];
        for (int r = 0; r < 4; ++r) out[r] = inv[r] * in[0] + inv[4 + r] * in[1] + inv[8 + r] * in[2] + inv[12 + r] * in[3];
        if (std::fabs(out[3]) < 1e-12f) return false;
        for (int k = 0; k < 3; ++k) p[z][k] = out[k] / out[3];
    }
    for (int k = 0; k < 3; ++k) { o[k] = p[0][k]; d[k] = p[1][k] - p[0][k]; }
    return true;
}

LiveActor* actor(int i) { return i >= 0 && static_cast<std::size_t>(i) < A.game_actors.size() ? A.game_actors[static_cast<std::size_t>(i)].get() : nullptr; }
float dist2d(const LiveActor& a, const LiveActor& b) { return std::hypot(a.a.pos[0] - b.a.pos[0], a.a.pos[2] - b.a.pos[2]); }

void world_text(const std::string& t, const float p[3], std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    App::WorldText w;
    w.text = t; w.pos[0] = p[0]; w.pos[1] = p[1]; w.pos[2] = p[2]; w.t0 = A.t;
    w.rgba[0] = r; w.rgba[1] = g; w.rgba[2] = b; w.rgba[3] = 255;
    A.world_texts.push_back(w);
}
// v22.2: fala flutuante dos scripts (FloatingSpeechText / A_FloatingSpeechText): em cima da cabeca, segue a pessoa, na cor do script
// (o Armstrong usa 128,128,128), dura o tempo pedido (0 = 3 s + 0,05 s por letra, como no open-vanburen). Uma fala nova da mesma pessoa troca a anterior.
void speech_text(int ai, const std::string& t, float secs, std::uint32_t rgb) {
    const LiveActor* L = actor(ai);
    if (!L || t.empty()) return;
    A.world_texts.erase(std::remove_if(A.world_texts.begin(), A.world_texts.end(), [ai](const App::WorldText& w) { return w.speech && w.actor == ai; }), A.world_texts.end());
    App::WorldText w;
    w.text = t; w.actor = ai; w.speech = true; w.t0 = A.t;
    w.ttl = secs > 0.f ? secs : 3.f + 0.05f * static_cast<float>(t.size());
    w.pos[0] = L->a.pos[0]; w.pos[1] = L->a.pos[1]; w.pos[2] = L->a.pos[2];
    w.rgba[0] = static_cast<std::uint8_t>(rgb >> 16); w.rgba[1] = static_cast<std::uint8_t>(rgb >> 8); w.rgba[2] = static_cast<std::uint8_t>(rgb); w.rgba[3] = 255;
    if (w.rgba[0] + w.rgba[1] + w.rgba[2] < 60) { w.rgba[0] = w.rgba[1] = w.rgba[2] = 230; }
    A.world_texts.push_back(w);
    // v23.3: a fala fica so acima da cabeca: no original ela NAO vai para o registro (conferido no Wine: "'Area clear, citizen.
    // Let's proceed.'" do Armstrong nao aparece no quadro de mensagens)
    LOGF("fala: %s: %s", L->name.c_str(), t.c_str());
}

// HIPOTESE: dano/alcance/chance pelo tipo de arma na mao (a demo nao expoe essa tabela de forma que eu tenha decifrado)
void set_weapon_stats(LiveActor& L) {
    const std::string w = L.a.weapon_class;
    const bool dog = L.a.model.rfind("CR_", 0) == 0;
    if (dog) { L.dmg_min = 3; L.dmg_max = 6; L.range = 3.5f; L.hit_chance = 65; }
    else if (w == "2HH") { L.dmg_min = 8; L.dmg_max = 15; L.range = 40.f; L.hit_chance = 55; }
    else if (w == "1H" && !L.a.melee) { L.dmg_min = 5; L.dmg_max = 10; L.range = 35.f; L.hit_chance = 60; }
    else if (w == "1H") { L.dmg_min = 4; L.dmg_max = 8; L.range = 3.5f; L.hit_chance = 65; }
    else { L.dmg_min = 1; L.dmg_max = 4; L.range = 3.f; L.hit_chance = 60; }
}

void update_digits() {
    GuiScreen* ab = scr("Actionbar");
    LiveActor* P = actor(A.player);
    if (!ab || !P) return;
    const auto put = [&](const char* name, int v) { v = std::clamp(v, 0, 999); const int d[3] = {v / 100, (v / 10) % 10, v % 10}; const char* suf[3] = {"100", "10", "1"}; for (int i = 0; i < 3; ++i) ab->set_image(std::string("win") + name + "Digit" + suf[i], "f3_digit_" + std::to_string(d[i]) + ".tga"); };
    put("Health", P->hp); put("Fatigue", static_cast<int>(P->fatigue)); put("Evasion", std::max(0, vb::evasion(A.pc)));      // v24.3: os tres mostradores (cansaco e evasao eram sempre 000)
}
}  // namespace

void init_gameplay() {
    A.hover_actor = -1; A.hover_ent = -1;
    A.player = -1; A.attack_mode = false; A.world_texts.clear(); A.player_dead_at = -1; A.pending_door = -1; A.combat_sound_played = false;
    int grounded = 0; float worst = 0; std::string worst_name;
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) {
        LiveActor& L = *A.game_actors[i];
        const bool crt = L.a.description.rfind("CRT", 0) == 0;
        L.creature = crt && L.a.anim_length(AN_IDLE) > 0.1f && L.a.clip_index[AN_WALK] >= 0;
        if (L.a.entity < 0) { A.player = static_cast<int>(i); L.creature = true; }
        // v23.2: CRT sem animacao de andar mas com script e vida (o GENT): as janelas e os barris do Junktown. No original eles levam tiro
        // (OnDamage: o vidro quebra / o barril explode); antes o F3VB nem deixava mirar neles.
        if (!L.creature && crt && L.a.entity >= 0) {
            const MapEntity& me = A.game_map.map().entities[static_cast<std::size_t>(L.a.entity)];
            Prototype BP;
            if (!me.script.empty() && read_prototype(A.vfs, me.prototype, BP) && BP.max_hp > 1) {
                L.breakable = true; L.max_hp = BP.max_hp; L.hp = BP.hp > 0 ? BP.hp : BP.max_hp; L.hostile = false;
                if (L.name.empty()) L.name = BP.name_id ? stf1(static_cast<int>(BP.name_id)) : pretty_proto_name(me.prototype);
                LOGF("objeto que quebra: %s (%s, vida %d)", me.instance.c_str(), me.script.c_str(), L.hp);
            }
        }
        if (!L.creature) continue;
        Prototype P;
        if (L.a.entity >= 0) {
            const MapEntity& e = A.game_map.map().entities[static_cast<std::size_t>(L.a.entity)];
            read_prototype(A.vfs, e.prototype, P);
            L.name = display_name(e, P);
        } else { read_prototype(A.vfs, "Default_PC.CRT", P); L.name = A.pc.name; }
        // v22.1: vida e time do prototipo (GENT[6]/[7], GCRE); antes era um palpite (25/50)
        L.max_hp = L.hp = L.a.entity < 0 ? A.pc.hit_points() : (P.max_hp > 0 ? P.max_hp : (L.a.model.rfind("CR_", 0) == 0 ? 25 : 50));
        if (L.a.entity >= 0 && P.hp > 0 && P.hp < L.max_hp) L.hp = P.hp;          // o eyebot quebrado da demo comeca com 1 de 10
        L.team = L.a.entity < 0 ? 1 : P.team;
        for (int k = 0; k < 7; ++k) L.special[k] = L.a.entity < 0 ? A.pc.special[static_cast<std::size_t>(k)] : P.has_stats && P.special[k] > 0 ? P.special[k] : 5;
        L.aggro = 40.f + 3.f * static_cast<float>(P.has_stats ? P.special[1] : 5);
        set_weapon_stats(L);
        Prototype W;
        if (!P.weapon.empty() && read_prototype(A.vfs, P.weapon, W) && (W.dmg_max > 0 || !W.modes.empty())) {   // v22.1: dano/alcance/AP de verdade (GIWP/GWAM)
            L.dmg_min = std::max(1, W.dmg_min); L.dmg_max = std::max(L.dmg_min, W.dmg_max);
            if (!W.modes.empty()) {
                const int rng = W.modes[0].range;
                L.range = rng > 5 ? static_cast<float>(rng) : std::max(L.range, 3.f);     // lanca-chamas 30, 9mm 20, minigun 50
                L.attack_ap = W.modes[0].ap;
                if (rng > 5) L.a.melee = false;                                           // arma de fogo mesmo sem o modelo na mao
            }
            L.weapon_name = W.name_id ? stf1(static_cast<int>(W.name_id)) : pretty_proto_name(P.weapon);
            L.dmg_type = W.damage_type;
        }
        { Prototype R; if (!P.armor.empty() && read_prototype(A.vfs, P.armor, R) && R.has_resist) for (int k = 0; k < 6; ++k) L.resist[k] = R.resist[k]; }   // v22.3
        if (L.a.entity >= 0 && L.team == 3) L.hostile = true;                            // insurgentes: inimigos desde o inicio (mapa: time 2/3 x time 1)
        float gy;
        if (A.ground.height(L.a.pos[0], L.a.pos[2], L.a.pos[1] + 0.5f, gy)) {
            const float dif = L.a.pos[1] - gy;
            if (std::fabs(dif) > std::fabs(worst)) { worst = dif; worst_name = L.name; }
            L.a.pos[1] = gy; ++grounded;
        } else LOGF("  chao: %s em (%.1f, %.1f, %.1f) SEM chao embaixo", L.name.c_str(), L.a.pos[0], L.a.pos[1], L.a.pos[2]);
    }
    LOGF("chao: %zu triangulos | %d personagens colados no chao (maior diferenca corrigida: %.2f em %s) | jogador = ator %d",
         A.ground.triangles(), grounded, worst, worst_name.c_str(), A.player);
    for (const auto& L : A.game_actors) if (L->creature) {
        std::string an;
        for (int r = 0; r < AN_COUNT; ++r) { if (r == AN_OPEN) continue; an += std::string(" ") + actor_anim_name(r) + (L->a.clip_index[r] >= 0 ? "=ok" : "=FALTA"); }
        LOGF("  ator %s: vida %d/%d, time %d%s, arma %s, dano %d-%d, alcance %.0f, percebe a %.0f |%s", L->name.c_str(), L->hp, L->max_hp, L->team, L->hostile ? " (hostil)" : "",
             L->weapon_name.empty() ? "-" : L->weapon_name.c_str(), L->dmg_min, L->dmg_max, L->range, L->aggro, an.c_str());
    }
    { int doors = 0; for (const auto& L : A.game_actors) if (L->a.door) ++doors; LOGF("portas: %d com animacao de abrir (clique para abrir/fechar)", doors); }
    if (!A.inv_started) start_inventory();
    apply_player_weapon();
    A.ap_max = static_cast<float>(std::atoi(A.pc.derived(1).c_str())); A.ap = A.ap_max;   // v22.1: Action Points = 20 + AG
    A.looted.clear(); A.pending_loot = -1; A.pending_use = -1;
    A.tb_on = false; A.tb_order.clear(); A.tb_asked = 0; A.throws.clear(); A.pip_rest = -1; A.steal_from = -1;
    A.cont_store.clear(); A.cont_open = false; A.cont_ent = -1; A.drag_kind = 0; A.piles.clear(); A.pending_pile = -1; A.pip_explored.clear(); A.pip_map = -1;
    setup_world();
    // v23.2: o vidro do barraco (DS_PropsJunktown1Shack02_meta_glass.CRT) tem vida 1/1 mas o mesmo script das janelas: quem tem OnDamage
    // no script (e vida) tambem quebra. Eram 13 das 14 janelas do Junktown.
    for (auto& Lp : A.game_actors) {
        LiveActor& L = *Lp;
        if (L.creature || L.breakable || L.a.entity < 0 || L.a.description.rfind("CRT", 0) != 0) continue;
        const MapEntity& me = A.game_map.map().entities[static_cast<std::size_t>(L.a.entity)];
        Prototype BP;
        if (me.script.empty() || !A.world.has_public(f3v::wrt::kEntBase + L.a.entity, "OnDamage") || !read_prototype(A.vfs, me.prototype, BP) || BP.max_hp < 1) continue;
        L.breakable = true; L.max_hp = BP.max_hp; L.hp = BP.hp > 0 ? BP.hp : BP.max_hp; L.hostile = false;
        if (L.name.empty()) L.name = BP.name_id ? stf1(static_cast<int>(BP.name_id)) : pretty_proto_name(me.prototype);
        LOGF("objeto que quebra: %s (%s, vida %d, OnDamage no script)", me.instance.c_str(), me.script.c_str(), L.hp);
    }
    update_digits();
}

// passo do caminho; true = chegou ao fim
void go_to(LiveActor& L, float x, float z, bool force_run = false);
// v22.2: passo mais robusto. Antes, qualquer bloqueio (outro personagem no caminho, uma borda do chao quebrado) parava o jogador
// de vez. Agora: 1) desvia de lado de quem esta na frente; 2) escorrega pela borda (so x ou so z); 3) se ainda travar, recalcula o
// caminho ate o destino (ate 3 vezes); 4) so entao para.
bool walk_step(LiveActor& L, float dt, int self) {
    if (L.path.size() < 2) return true;
    const float tx = L.path[0], tz = L.path[1];
    const float dx = tx - L.a.pos[0], dz = tz - L.a.pos[2], d = std::hypot(dx, dz);
    const float step = L.speed * dt;
    if (d > 1e-4f) L.a.yaw = std::atan2(dx, dz);
    float nx = L.a.pos[0], nz = L.a.pos[2];
    bool reached = false;
    if (d <= step) { nx = tx; nz = tz; reached = true; }
    else { nx += dx / d * step; nz += dz / d * step; }
    auto blocked_by_actor = [&](float x, float z) {
        for (std::size_t j = 0; j < A.game_actors.size(); ++j) {
            const LiveActor& o = *A.game_actors[j];
            if (static_cast<int>(j) == self || !o.creature || o.dead) continue;
            const float od = std::hypot(x - o.a.pos[0], z - o.a.pos[2]);
            if (od < 1.6f && od < std::hypot(L.a.pos[0] - o.a.pos[0], L.a.pos[2] - o.a.pos[2])) return true;
        }
        return false;
    };
    float ny;
    auto try_move = [&](float x, float z) { return !blocked_by_actor(x, z) && A.ground.walkable(L.a.pos[0], L.a.pos[2], L.a.pos[1], x, z, &ny); };
    bool moved = try_move(nx, nz);
    if (!moved && d > 1e-4f) {                                                   // desvio de lado (90 graus, dos dois lados)
        const float px = -dz / d * step, pz = dx / d * step;
        const float cand[4][2] = {{L.a.pos[0] + px, L.a.pos[2] + pz}, {L.a.pos[0] - px, L.a.pos[2] - pz},
                                  {L.a.pos[0] + (dx > 0 ? step : -step), L.a.pos[2]}, {L.a.pos[0], L.a.pos[2] + (dz > 0 ? step : -step)}};
        for (const auto& c : cand) if (try_move(c[0], c[1])) { nx = c[0]; nz = c[1]; moved = true; reached = false; break; }
        if (moved) L.a.yaw = std::atan2(nx - L.a.pos[0], nz - L.a.pos[2]);       // v22.3: olha para onde anda (desviando nao fica "rodando")
    }
    if (!moved && d < 1.5f && L.path.size() > 2) {                               // v22.3: preso ao lado de um ponto do caminho (asfalto quebrado): pula o ponto
        L.path.erase(L.path.begin(), L.path.begin() + 2);
        return false;
    }
    if (!moved) {
        L.stuck_t += dt;
        if (L.stuck_t > 0.35f && L.has_dest && L.replans < 3) {                 // recalcula o caminho ate o destino
            ++L.replans; L.stuck_t = 0;
            const int keep = L.replans;
            go_to(L, L.dest_x, L.dest_z);
            L.replans = keep;
            return L.path.empty();
        }
        if (L.stuck_t > 1.2f) { L.path.clear(); L.has_dest = false; return true; }
        return false;
    }
    L.stuck_t = 0;
    if (reached) L.path.erase(L.path.begin(), L.path.begin() + 2);
    L.a.pos[0] = nx; L.a.pos[2] = nz; L.a.pos[1] = ny;
    if (L.path.empty()) L.has_dest = false;
    return L.path.empty();
}

void go_to(LiveActor& L, float x, float z, bool force_run) {
    L.dest_x = x; L.dest_z = z; L.has_dest = true; L.replans = 0; L.stuck_t = 0;
    if (!A.ground.path(L.a.pos[0], L.a.pos[2], L.a.pos[1], x, z, L.path, 30000)) { L.path.clear(); L.has_dest = false; return; }
    float len = 0, px = L.a.pos[0], pz = L.a.pos[2];
    for (std::size_t i = 0; i + 1 < L.path.size(); i += 2) { len += std::hypot(L.path[i] - px, L.path[i + 1] - pz); px = L.path[i]; pz = L.path[i + 1]; }
    // HIPOTESE de escala: humano ~6 unidades = 1,8 m -> andar 1,4 m/s ~ 5 un/s; correr ~12 un/s (o clipe de corrida tem 0,5 s)
    const bool run = len > 25.f || L.hostile || force_run || (opt_int("AlwaysRun", 0, 2) == 1 && &L == player_actor());      // v24.3: opcao Running: Always
    const bool sneak = A.sneaking && &L == player_actor();
    // v23: com pouca vida (menos de 1/3) anda mancando (Com_Una_Limp_01), como o original; sem corrida
    const bool limp = L.max_hp > 0 && L.hp * 3 < L.max_hp && L.a.has(AN_LIMP) && !sneak;
    L.speed = sneak ? 3.f : limp ? 3.5f : (run && L.a.clip_index[AN_RUN] >= 0 ? 12.f : 5.f);
    if (!((L.a.cur_anim == AN_WALK_HIT || L.a.cur_anim == AN_RUN_HIT) && !L.a.anim_done(static_cast<float>(A.t))))   // v23.1: o dano andando termina
        L.a.play(limp ? AN_LIMP : !sneak && run && L.a.clip_index[AN_RUN] >= 0 ? AN_RUN : AN_WALK, static_cast<float>(A.t), true);
}

// v23: parado. O original tem duas posturas (RootAnimState "Default" e "Combat" no F3.exe): fora de combate Def_<classe>_Idle com
// variacoes de vez em quando (Fidget); em combate Com_<classe>_Idle. A troca passa pelos clipes de transicao (Def_<c>_to_Com /
// Com_<c>_to_Def). Em combate = tem alvo, ou e o jogador no modo de ataque. HIPOTESE: intervalo das variacoes 12-25 s.
void play_idle(LiveActor& L, int self, float now) {
    const bool want_com = !L.dead && (L.target >= 0 || (self == A.player && A.attack_mode));
    if (want_com != L.combat_pose) {
        L.combat_pose = want_com;
        const int tr_anim = want_com ? AN_TO_COM : AN_TO_DEF;
        if (L.a.has(tr_anim) && L.a.has(AN_IDLE_COM)) {
            L.a.play(tr_anim, now, false);
            L.trans_until = now + L.a.anim_length(tr_anim);
            return;
        }
    }
    if (now < L.trans_until) return;                                        // a transicao ainda esta tocando
    if (L.combat_pose && L.a.has(AN_IDLE_COM)) { L.a.play(AN_IDLE_COM, now, true); return; }
    // v23.1: quem fica deitado/quebrado (parado = ProneB_..._Idle, como o Eyebot do Vault) tem espasmos (ProneB_Una_Twitch) no lugar da
    // variacao parada, de 1,5 a 4 s: o "eletronico pifando" da demo (junto do FX_State_FloatingEyeBot_Broken do script)
    if (L.a.malfunction && L.a.lying()) { L.a.play(AN_TWITCH, now, true); return; }   // v23.1: em pane (script)
    const bool lying = L.a.has(AN_TWITCH) && L.a.lying();
    const int fid = lying ? AN_TWITCH : AN_FIDGET;
    if (L.a.cur_anim == fid && !L.a.anim_done(now)) return;
    if (L.next_fidget < 0) L.next_fidget = now + (lying ? 1.f : 6.f) + static_cast<float>(rnd(0, lying ? 300 : 1500)) / 100.f;
    if (L.a.has(fid) && now >= L.next_fidget && L.a.cur_anim == AN_IDLE) {
        L.a.play(fid, now, false);
        L.next_fidget = now + L.a.anim_length(fid) + (lying ? 1.5f + static_cast<float>(rnd(0, 250)) / 100.f : 12.f + static_cast<float>(rnd(0, 1300)) / 100.f);
        return;
    }
    L.a.play(AN_IDLE, now, true);
}

// ------------------------------------------------------------------------------------------------ sons do jogo (v22)
// Nomes dos .wav da demo (F3VBCheck --listar wav): passos FX_Foot_Hum_<Piso>_Base_01..04, ataques Attack*, vozes HM/HF XXXX + sufixo
// no estilo do Fallout 1/2: AO/AP = dor (golpe pela frente/por tras), BA/BB/BD/BF/BG = morte (queda para tras/frente, etc.).
// v23: pelo som do mundo (raios do preset; .wav solto = 40/60 como o grupo Sfx01) com pan; nome com .psf = preset (sorteio, pitch)
void sound_at(const std::string& name, const float p[3], float vol = 1.f) {
    A.sounds.one_shot(name, p, SoundScape::SFX, vol);
}
std::string floor_material() {
    std::string m = lower_ascii(A.game_map.map().name);
    if (m.find("vault") != std::string::npos || m.find("shelter") != std::string::npos) return "Metal";
    if (m.find("junktown") != std::string::npos) return "Sand";
    if (m.find("furnace") != std::string::npos || m.find("mining") != std::string::npos) return "Wood";
    return "Sand";
}
std::string attack_sound(const LiveActor& L) {
    const std::string w = lower_ascii(L.a.model + " " + L.a.weapon_class);
    if (!L.a.has_weapon || L.a.weapon_class == "Una") return L.creature && L.a.model.rfind("Hum", 0) != 0 ? "AttackSwing_1" : "AttackPunch";
    if (L.a.melee) return rnd(0, 1) ? "AttackHeavySwing_1" : "AttackHeavySwing_2";
    if (w.find("minigun") != std::string::npos || L.a.weapon_class == "2HH") return "AttackMinigun";
    if (w.find("smg") != std::string::npos || w.find("submach") != std::string::npos) return "AttackSubmachinegun";
    if (w.find("laser") != std::string::npos) return "AttackLaser";
    if (w.find("flam") != std::string::npos) return "AttackFlamer";
    return L.a.weapon_class == "1H" ? "AttackLowPistol" : "AttackHighPistol";
}
std::string voice_prefix(const LiveActor& L) {
    const std::string m = L.a.model;
    if (m.rfind("HumF", 0) == 0) return "HFXXXX";
    if (m.rfind("Hum", 0) == 0) return "HMXXXX";
    if (lower_ascii(m).find("eye") != std::string::npos) return "MAFEYE";
    return "";
}

std::int32_t id_of_actor(int ai);
// v22.2: morte (golpe, AddHP de script, A_Kill): animacao/ragdoll, voz, log e o OnDeath do script
void toggle_door(LiveActor& D);
// v23.2: a tabela id -> animacao do A_PlayAnim. ACHADO (nao estava no open-vanburen, que deixou 431/262/278/423/490 sem tocar): o F3.exe
// guarda os sufixos das animacoes ("_Open_In", "_ProneB_Una_Idle", ...) em sequencia, e o id do script = 514 - (posicao) contando a partir
// de "_Open_In". Conferido com tudo o que se sabia: 514 = _Open_In (a porta do Vault: A_PlayAnim(porta, 514)), 487 = _ProneB_Una_Idle,
// 488 = _ProneB_Una_to_Com (o cachorro deita/levanta), 490 = _ProneB_Una_Twitch (o Eyebot em pane), 271 = _Com_Una_Laydown_ProneB.
// A tabela e lida do F3.exe da propria pasta da demo (nada copiado para o projeto).
const std::vector<std::string>& script_anim_table() {
    static std::vector<std::string> t; static bool tried = false;
    if (tried) return t;
    tried = true;
    std::vector<std::uint8_t> exe;
    if (!read_file_bytes(path_join(A.demo_dir, "F3.exe"), exe)) { LOGF("animacoes do script: F3.exe nao achado na pasta da demo"); return t; }
    std::vector<std::string> runs; std::string cur;
    for (std::uint8_t c : exe) { if (c >= 32 && c < 127) cur.push_back(static_cast<char>(c)); else { if (cur.size() >= 4) runs.push_back(cur); cur.clear(); } }
    std::size_t i0 = 0; bool found = false;
    for (std::size_t i = 0; i < runs.size(); ++i) if (runs[i] == "_Open_Out" && i + 1 < runs.size() && runs[i + 1] == "_Open_In") { i0 = i; found = true; break; }
    if (!found) { LOGF("animacoes do script: lista de sufixos nao achada no F3.exe"); return t; }
    std::vector<std::string> names;
    for (std::size_t i = i0; i < runs.size() && runs[i].size() > 1 && runs[i][0] == '_'; ++i) names.push_back(runs[i]);
    const int c0 = 514 + 1;                                               // "_Open_In" (posicao 1) = 514
    t.assign(static_cast<std::size_t>(c0) + 1, std::string());
    for (std::size_t k = 0; k < names.size(); ++k) { const int id = c0 - static_cast<int>(k); if (id >= 0 && id < static_cast<int>(t.size())) t[static_cast<std::size_t>(id)] = names[k]; }
    LOGF("animacoes do script: %zu sufixos lidos do F3.exe (514 = %s, 487 = %s, 490 = %s)", names.size(), t[514].c_str(), t[487].c_str(), t[490].c_str());
    return t;
}
std::string script_anim_name(int id) { const auto& t = script_anim_table(); return id >= 0 && id < static_cast<int>(t.size()) ? t[static_cast<std::size_t>(id)] : std::string(); }

float script_play_anim(std::int32_t id, std::int32_t anim, std::int32_t dir) {
    LiveActor* L = actor(actor_of_id(id));
    if (!L) return 1.5f;
    const float now = static_cast<float>(A.t);
    const std::string suf = script_anim_name(anim);
    if (L->a.door) {                                                      // 514 = _Open_In: porta (5o argumento: 0 abrir, 1 fechar)
        const bool want_open = dir != 1;
        if (L->a.door_open != want_open) toggle_door(*L);
        LOGF("script: A_PlayAnim(%d %s, sentido %d) %s a porta %s", anim, suf.c_str(), dir, want_open ? "abriu" : "fechou", L->a.model.c_str());
        return std::max(0.5f, L->a.anim_length(AN_OPEN));
    }
    std::string l = lower_ascii(suf);
    // deitado em pane (o Eyebot do Vault: A_PlayAnim(490 = _ProneB_Una_Twitch)): espasmo em laco
    if (l.find("pronebuna_twitch") != std::string::npos || l == "_proneb_una_twitch") {
        if (L->a.lying() && L->a.has(AN_TWITCH)) { L->a.malfunction = true; L->a.play(AN_TWITCH, now, true); LOGF("script: A_PlayAnim(%d %s): %s em pane (%s em laco)", anim, suf.c_str(), L->name.c_str(), L->a.clip_names[AN_TWITCH].c_str()); return 1.5f; }
    }
    if (l.find("_laydown_prone") != std::string::npos || (l.find("_prone") == 0 && l.find("_idle") != std::string::npos)) {   // deitar / ficar deitado
        if (L->a.lying()) return 1.5f;
        if (L->a.lie_down(now)) { ++A.at_lie_count; LOGF("script: A_PlayAnim(%d %s): %s deita (%s -> %s)", anim, suf.c_str(), L->name.c_str(), L->a.clip_names[AN_LAYDOWN].c_str(), L->a.clip_names[AN_IDLE].c_str()); return std::max(0.5f, L->a.anim_length(AN_LAYDOWN)); }
    }
    if (l.find("_prone") == 0 && l.find("_to_com") != std::string::npos && L->a.lying()) {                                    // levantar
        L->a.malfunction = false;
        if (L->a.load_script_clip(A.vfs, suf)) { L->a.clip_index[AN_GETUP] = L->a.clip_index[AN_SCRIPT]; L->a.clip_names[AN_GETUP] = L->a.clip_names[AN_SCRIPT]; }
        if (L->a.stand_up(now)) { LOGF("script: A_PlayAnim(%d %s): %s levanta (%s)", anim, suf.c_str(), L->name.c_str(), L->a.clip_names[AN_GETUP].c_str()); return std::max(0.5f, L->a.anim_length(AN_GETUP)); }
    }
    if (!suf.empty() && L->a.load_script_clip(A.vfs, suf)) {             // o resto: toca o clipe uma vez e volta ao parado (laco se for _Idle)
        const bool loop = l.size() > 5 && l.compare(l.size() - 5, 5, "_idle") == 0;
        if (loop) L->a.play(AN_SCRIPT, now, true); else L->a.play_then(AN_SCRIPT, AN_IDLE, now, true);
        static int nlog = 0; if (nlog++ < 60) LOGF("script: A_PlayAnim(%d %s): %s toca %s", anim, suf.c_str(), L->name.c_str(), L->a.clip_names[AN_SCRIPT].c_str());
        return std::max(0.3f, L->a.anim_length(AN_SCRIPT));
    }
    { static int nlog = 0; if (nlog++ < 30) LOGF("script: A_PlayAnim(%d %s) em %s: a demo nao tem esse clipe para %s", anim, suf.empty() ? "?" : suf.c_str(), L->name.c_str(), L->a.model.c_str()); }
    return 1.5f;
}

// v23.4: choque eletrico (Cattle Prod, dano eletrico): o FX_HitElectrical_01 (raio azul + faiscas) sai em juntas sorteadas do esqueleto do
// alvo a cada 0,1 s enquanto ele treme (Com_<c>_Stunned), entao as faiscas andam pelo corpo e acompanham a animacao. Quem morreu de choque
// cai no fim do tremor (Knock_ProneB -> ProneB_Una_Death, ou o ragdoll).
void shock_tick(float now) {
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) {
        LiveActor& L = *A.game_actors[i];
        if (L.shock_until < 0) continue;
        if (L.shock_fall_at >= 0 && now >= L.shock_fall_at) {
            L.shock_fall_at = -1;
            L.a.play_then(AN_KNOCK, AN_DEATH, now, false); L.fell = L.a.has(AN_KNOCK);
            if (setting("Ragdoll", 0.f) > 0.5f) {
                auto rg = std::make_unique<ActorRagdoll>();
                const float push[3] = {std::sin(L.a.yaw) * -1.f, 0.f, std::cos(L.a.yaw) * -1.f};
                if (ragdoll_start(L.a, *rg, push, setting("RagdollForce", 3.5f) * 0.5f)) L.rag = std::move(rg);
            }
            LOGF("combate: %s caiu depois do choque (%s -> %s)", L.name.c_str(), L.a.clip_names[AN_KNOCK].c_str(), L.a.clip_names[AN_DEATH].c_str());
        }
        if (now >= L.shock_until) { L.shock_until = -1; continue; }
        if (!A.vfx_on || now < L.shock_fx_t) continue;
        L.shock_fx_t = now + 0.2f;                     // o .veg dura 1 s (Delay 0,2): um novo a cada 0,2 s enquanto treme (varios raios juntos)
        A.vfx.start("FX_HitElectrical_01.veg", L.a.pos[0], L.a.pos[1] + std::max(L.a.height, 3.f) * 0.6f, L.a.pos[2], L.a.yaw, false, "act" + std::to_string(i));
    }
}
void damage_actor(LiveActor& T0, int ti, LiveActor* att, int ai, int dmg, int dtype, bool melee, bool force_knock); bool player_throws(); void throw_item(LiveActor& L, int ti, bool on, const vb::Critical& cr); void add_fatigue(LiveActor& T, int n); int world_hour(); vb::Options vb_opt(); int opt_int(const char* k, int d, int n); vb::Attack player_attack(); bool net_forward_hit(int ai, int ti); bool net_damage(LiveActor& T, int ti, const LiveActor* att, int ai, int dmg, int dtype, bool melee, bool knock); bool net_owns(const LiveActor& T); int net_evasion(int ti); bool net_heal(LiveActor& T, int n); void net_fx(const std::string& veg, const float p[3], float yaw); bool tb_may(int i); void tb_spend(int i, float n); void tb_tick(); void throws_tick(); void draw_turns(); bool turns_click(float x, float y); void tb_end_turn(); void rest_now(int k); int rest_minutes(int k); void draw_rest_fade(); void refresh_dials(); bool dials_click(float x, float y); bool use_medic(LiveActor& T, bool self); void use_steal(LiveActor& T, int ent); bool kit_in_hand(const char* key); int skill_now(int skill); int world_minutes();      // v24.3
void kill_actor_ex(LiveActor& T, int ti, const LiveActor* att, bool electric) {
    if (T.dead) return;
    T.hp = 0; T.dead = true; T.path.clear(); T.target = -1;
    // v23.4: morte por choque (Cattle Prod): o corpo treme em pe com as faiscas (Com_<c>_Stunned) e SO DEPOIS cai (Knock_ProneB -> Death),
    // tudo junto como no original; antes a faisca saia solta no ar e o corpo caia na hora.
    if (electric && !T.breakable && T.a.has(AN_STUN) && T.a.cur_anim != AN_PRONE_IDLE && T.a.cur_anim != AN_KNOCK) {
        const float now = static_cast<float>(A.t);
        T.a.play(AN_STUN, now, true);
        T.shock_fall_at = now + std::clamp(T.a.anim_length(AN_STUN), 0.7f, 1.4f);
        T.shock_until = T.shock_fall_at + 0.6f;
        T.down_until = T.getup_at = -1;
        LOGF("combate: %s morreu eletrocutado (%s, cai em %.1f s)", T.name.c_str(), T.a.clip_names[AN_STUN].c_str(), T.shock_fall_at - now);
        if (!T.breakable) { const std::string vp = voice_prefix(T); if (!vp.empty()) { static const char* kD[] = {"BA", "BB", "BD", "BF", "BG"}; sound_at(vp + (vp == "MAFEYE" ? std::string(rnd(0, 1) ? "BE" : "BF") : std::string(kD[rnd(0, 4)])), T.a.pos, 1.f); } }
        if (ti == A.player) { A.player_dead_at = A.t; A.log_lines.push_back(lang_pt() ? "-Voc\xea morreu." : "-You have died."); }
        A.world.notify_death(id_of_actor(ti));
        return;
    }
    // v23.1: a queda (Com_<c>_Knock_ProneB, 1,2 s) e depois a morte no chao (ProneB_Una_Death ja comeca deitado: so ela "teleportava"
    // o corpo para o chao). Quem ja estava derrubado so faz a morte.
    if (T.breakable) { /* janela / barril: o script troca o modelo (SetModel) ou some (DestroyEntity) */ }
    else if (T.a.cur_anim == AN_KNOCK && !T.a.anim_done(static_cast<float>(A.t))) { T.a.queued = AN_DEATH; T.a.queued_loop = false; T.fell = true; }      // v24.3: morreu enquanto caia (critico, cansaco): termina a queda e ai morre
    else if (T.a.cur_anim == AN_PRONE_IDLE || T.a.cur_anim == AN_KNOCK) { T.a.play(AN_DEATH, static_cast<float>(A.t), false); T.fell = true; }
    else { T.a.play_then(AN_KNOCK, AN_DEATH, static_cast<float>(A.t), false); T.fell = T.a.has(AN_KNOCK); }
    T.down_until = T.getup_at = -1;
    LOGF("combate: %s morreu", T.name.c_str());
    if (!T.breakable) { const std::string vp = voice_prefix(T); if (!vp.empty()) { static const char* kD[] = {"BA", "BB", "BD", "BF", "BG"}; sound_at(vp + (vp == "MAFEYE" ? std::string(rnd(0, 1) ? "BE" : "BF") : std::string(kD[rnd(0, 4)])), T.a.pos); } }
    if (setting("Ragdoll", 0.f) > 0.5f) {                                    // v22: morte com ragdoll (opcional)
        auto rg = std::make_unique<ActorRagdoll>();
        const float push[3] = {att ? T.a.pos[0] - att->a.pos[0] : 0.f, 0.f, att ? T.a.pos[2] - att->a.pos[2] : 0.f};
        if (ragdoll_start(T.a, *rg, push, setting("RagdollForce", 3.5f))) { T.rag = std::move(rg); LOGF("ragdoll: %s caiu com fisica (%d corpos, %d juntas, 1 unidade = %.3f m)", T.name.c_str(), T.rag->r.nb, T.rag->r.nj, T.rag->k); }
        else LOGF("ragdoll: %s sem ragdoll (%s): fica a animacao de morte", T.name.c_str(), rg->why.c_str());
    }
    if (ti == A.player) { A.player_dead_at = A.t; A.log_lines.push_back(lang_pt() ? "-Voc\xea morreu." : "-You have died."); }
    // v23.3: "X died." saiu: era inventado (no original a morte de um NPC nao escreve nada no registro, conferido no Wine)
    A.world.notify_death(id_of_actor(ti));
}
void kill_actor(LiveActor& T, int ti, const LiveActor* att) { kill_actor_ex(T, ti, att, false); }

// v24.3: tira a vida e reage (golpe, tiro, explosao, granada): era a segunda metade do hit()
void damage_actor(LiveActor& T0, int ti, LiveActor* att, int ai, int dmg, int dtype, bool melee, bool force_knock) {
    LiveActor* T = &T0; if (T->dead) return; const std::int32_t aid = id_of_actor(ai), tid = id_of_actor(ti); const float head[3] = {T->a.pos[0], T->a.pos[1] + std::max(T->a.height, 3.f) + 0.5f, T->a.pos[2]};
    if (net_damage(T0, ti, att, ai, dmg, dtype, melee, force_knock)) return;      // v24.3 rede: o dono do alvo e quem tira a vida
    const int foe = att && att->remote >= 0 ? ai : A.player;
    dmg = vb::incoming(dmg, vb_opt().combat_difficulty, ti == A.player);
    A.world.notify_damage(tid, aid, dmg);                                        // OnDamage ve a vida de antes (voz "e morre")
    T->hp -= dmg;
    world_text(std::to_string(dmg), head, 255, 70, 50);
    if (ti == A.player && setting("DamageLog", 1.f) > 0.5f && opt_int("CombatMessages", 0, 2) == 0)                     // v23.4: linha vermelha no registro (print do original: "... that did 16 damage"); v23.5: DamageLog=0 desliga (a build da demo no Wine nao escreve)
        log_colored(lang_pt() ? std::string("Voc\xea levou um ") + (dtype == 5 ? "fogo" : dtype == 2 ? "choque" : "golpe") + " de " + std::to_string(dmg) + " de dano"
                              : std::string("You were ") + (dtype == 5 ? "burned" : dtype == 2 ? "shocked" : "hit") + " that did " + std::to_string(dmg) + " damage", 2);
    const bool electric = dtype == 2 && T->creature && !T->breakable;    // v23.4: choque (Cattle Prod): faiscas presas ao corpo
    if (electric) { T->shock_until = static_cast<float>(A.t) + std::clamp(T->a.has(AN_STUN) ? T->a.anim_length(AN_STUN) : 0.8f, 0.6f, 1.4f); T->shock_fx_t = 0; }   // (o raio nasce no shock_tick, preso ao corpo)
    else hit_fx(*T, dtype, melee);                                  // v23: sangue / faisca / fogo no alvo
    if (T->hp <= 0) kill_actor_ex(*T, ti, att, electric);
    else {
        // v23.1: reacao ao golpe pela situacao (clipes da demo): golpe forte (>= 40% da vida maxima) derruba (queda, deitado, levanta);
        // andando/correndo = Walk_DmgFr / Run_DmgFr sem parar; golpes seguidos (< 0,6 s) = DmgFrMult; senao o DmgFr de sempre.
        // HIPOTESE do F3VB: a demo nao traz a regra do derrubar (o Fallout 1/2 derruba nos criticos); 40% fica no meio do caminho.
        const float now = static_cast<float>(A.t);
        const bool down = now < T->down_until;
        const bool heavy = !down && T->max_hp > 0 && (force_knock || dmg * 100 >= 40 * T->max_hp) && T->a.has(AN_KNOCK) && T->a.has(AN_PRONE_IDLE) && T->a.has(AN_GETUP);
        const bool moving = !T->path.empty();
        const bool again = now - T->last_hit_t < 0.6f;
        T->last_hit_t = now;
        if (down) { if (T->a.has(AN_TWITCH) && T->a.cur_anim == AN_PRONE_IDLE) T->a.play_then(AN_TWITCH, AN_PRONE_IDLE, now, true); }
        else if (heavy) {
            T->path.clear(); T->hit_at = -1; T->one_shot = false;
            T->a.play_then(AN_KNOCK, AN_PRONE_IDLE, now, true);
            T->getup_at = now + T->a.anim_length(AN_KNOCK) + 1.4f;
            T->down_until = T->getup_at + T->a.anim_length(AN_GETUP);
            LOGF("combate: %s derrubado (%d de %d de vida)", T->name.c_str(), dmg, T->max_hp);
        }
        else if (electric && T->a.has(AN_STUN)) { T->path.clear(); T->a.play(AN_STUN, now, false); }   // v23.4: treme com o choque (Stunned)
        else if (moving && T->speed > 8.f && T->a.has(AN_RUN_HIT)) T->a.play(AN_RUN_HIT, now, false);
        else if (moving && T->a.has(AN_WALK_HIT)) T->a.play(AN_WALK_HIT, now, false);
        else if (again && T->a.has(AN_HIT_MULT)) T->a.play(AN_HIT_MULT, now, false);
        else T->a.play(AN_HIT, now, false);
        { const std::string vp = voice_prefix(*T); if (!vp.empty() && opt_int("CombatTaunts", 1, 2)) sound_at(vp + (rnd(0, 1) ? "AO" : "AP"), T->a.pos, 0.8f); }
        if (ti != A.player && !T->hostile && !T->scripted) {                      // sem script: o atacado revida, e quem esta perto do mesmo tipo tambem
            A.audio.sfx("CombatSequenceStart", 0.7f);
            T->hostile = true; T->target = foe;
            for (std::size_t j = 0; j < A.game_actors.size(); ++j) {
                LiveActor& o = *A.game_actors[j];
                if (!o.creature || o.dead || o.scripted || static_cast<int>(j) == A.player || o.hostile) continue;
                if (o.a.model == T->a.model && dist2d(o, *T) < 40.f) { o.hostile = true; o.target = foe; }
            }
        }
        A.world.notify_attack(aid, tid, true, dmg);
    }
    if (ti == A.player) update_digits();
}

void hit(LiveActor& att, int ti) {
    LiveActor* T = actor(ti);
    if (!T || T->dead) return;
    int ai = -1;
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) if (A.game_actors[i].get() == &att) { ai = static_cast<int>(i); break; }
    const std::int32_t aid = id_of_actor(ai), tid = id_of_actor(ti);
    float head[3] = {T->a.pos[0], T->a.pos[1] + std::max(T->a.height, 3.f) + 0.5f, T->a.pos[2]};
    if (ai == A.player && T->scripted) T->provoked = true;
    const bool mine = ai == A.player && ai >= 0; const vb::Attack pa = mine ? player_attack() : vb::Attack{}; const int target_ev = ti == A.player ? vb::evasion(A.pc) : net_evasion(ti);
    const int chance = mine ? vb::hit_chance(A.pc, world_hour(), pa, target_ev) : std::clamp(att.hit_chance + att.acc_mod - target_ev, 5, 95);      // v24.3: ficha, tracos, hora do dia e evasao
    const bool million = mine && A.pc.has(Character::T_ONE_IN_MILLION); const int luck = att.special[6]; const auto roll = [](int a, int b) { return rnd(a, b); };
    if (rnd(1, 100) > chance) {
        world_text(tr("Errou"), head, 200, 200, 200);
        if (mine && player_throws()) { throw_item(att, ti, false, {}); A.world.notify_attack(aid, tid, false, 0); return; }
        if (!T->breakable && T->path.empty() && T->a.has(AN_DODGE) && T->a.cur_anim == AN_IDLE_COM && rnd(0, 2) == 0) T->a.play_then(AN_DODGE, AN_IDLE_COM, static_cast<float>(A.t), true);      // esquiva (clipe da demo)
        if (const vb::Fumble f = vb::fumble(luck, million, roll); f.on) {         // falha critica
            const float h2[3] = {att.a.pos[0], att.a.pos[1] + 7, att.a.pos[2]}; world_text(lang_pt() ? cp("Falha cr\u00edtica!") : "Critical miss!", h2, 255, 160, 60); att.cooldown += 1.5f; if (mine) A.ap = std::max(0.f, A.ap - A.ap_max * 0.5f); else att.ap = 0; att.burst_left = 0; if (f.hurt_self && !att.dead) damage_actor(att, ai, nullptr, -1, rnd(1, 4), 4, true, false);
        }
        A.world.notify_attack(aid, tid, false, 0);                               // v22.2: quem esta perto ouve (OnAttacked): o alvo revida, aliados ajudam
        return;
    }
    const vb::Critical cr = T->breakable ? vb::Critical{} : vb::critical(mine ? vb::critical_chance(A.pc) : luck, million, roll);
    if (mine && player_throws()) { throw_item(att, ti, true, cr); return; }
    int dmg = rnd(att.dmg_min, att.dmg_max);
    if (mine) dmg = std::max(1, static_cast<int>(static_cast<float>(dmg) * (att.a.melee ? A.pc.melee_damage_mult() : A.pc.ranged_damage_mult()) + 0.5f));   // v22.1: tracos
    if (mine && att.a.melee) dmg += std::atoi(A.pc.derived(7).c_str() + 1) / 2;   // Melee Damage (+ST). v24.3: tambem com arma de mao, nao so no soco
    if (att.targeted) dmg *= 2;                                                  // v23.2: TARGETED (HIPOTESE: tiro na cabeca, dano x2)
    if (cr.on) { dmg = dmg * cr.damage / 100; const float h3[3] = {head[0], head[1] + 1.4f, head[2]}; world_text(lang_pt() ? cp("Cr\u00edtico!") : "Critical!", h3, 255, 220, 60); if (cr.stun) T->cooldown += 1.5f; }
    {   // v22.3: armadura do alvo reduz o dano em % pelo tipo de dano da arma (HIPOTESE: 0 balistico, 1 bio, 2 eletrico, 3 EMP, 4 normal, 5 calor)
        static const int idx[8] = {0, 1, 2, 3, 5, 4, 5, 5};
        const int r = cr.pierce ? T->resist[idx[std::clamp(att.dmg_type, 0, 7)]] / 2 : T->resist[idx[std::clamp(att.dmg_type, 0, 7)]];
        if (r > 0) dmg = std::max(1, static_cast<int>(static_cast<float>(dmg) * static_cast<float>(100 - r) / 100.f + 0.5f));
    }
    if (!T->breakable && (att.a.weapon_class == "Una" || att.dmg_type == 2)) add_fatigue(*T, dmg);
    damage_actor(*T, ti, &att, ai, dmg, att.dmg_type, att.a.melee, cr.knock);
}

enum { EQ_HEAD = 0, EQ_BODY, EQ_HAND1, EQ_HAND2 };      // encaixes do inventario (A.equip)
// v23.1: municao do jogador. A arma da mao 1 com pente (GIWP [7] > 0) gasta uma bala por ataque; pente vazio = recarrega com uma
// caixa de municao do mesmo tipo do inventario (GIAM [0] == GIWP [1] ou [3]) tocando Com_<c>_Maintenance; sem caixa = "sem municao".
// HIPOTESE do F3VB: o prototipo da municao nao tem quantidade, entao cada item de municao enche um pente. Os outros personagens nao gastam.
const App::Item* eq(int slot) { const int i = A.equip[slot]; return i >= 0 && i < static_cast<int>(A.inv.size()) ? &A.inv[static_cast<std::size_t>(i)] : nullptr; }
void apply_player_weapon();
// v23.2: modos de ataque da arma da mao 1, como no original: os do GWAM (SINGLE, BURST, THRUST, SLASH, BUTT SMASH; texto e AP do
// arquivo), TARGETED (tiro mirado: texto 885, o icone CalledShot da barra) para cada modo de tiro unico, e RELOAD (texto 389) para
// armas com pente. Desarmado: PUNCH (888), 3 AP. A mao mostra "<MODO>" e "AP<n>" (o print do original: "BURST" / "AP18").
struct ModeView { std::string caption; float ap = 0; int kind = -1, rounds = 1, acc = 0, gwam = -1; bool reload = false, targeted = false; };
std::vector<ModeView> player_modes() {
    std::vector<ModeView> v;
    const App::Item* w = eq(EQ_HAND1);
    if (!w || w->P.kind != "WEA" || w->P.modes.empty()) { ModeView m; m.caption = stf1(888); if (m.caption.empty()) m.caption = "PUNCH"; m.ap = 3; v.push_back(m); return v; }
    for (std::size_t i = 0; i < w->P.modes.size(); ++i) {
        const Prototype::AttackMode& g = w->P.modes[i];
        ModeView m; m.gwam = static_cast<int>(i); m.kind = g.kind; m.rounds = std::max(1, g.rounds); m.acc = g.acc; m.ap = g.ap > 0 ? g.ap : 4.f;
        m.caption = g.caption > 0 ? stf1(g.caption) : std::string();
        if (m.caption.empty()) m.caption = stf1(g.kind == 1 ? 349 : g.range > 5 ? 330 : 350);    // BURST / SINGLE / MELEE
        v.push_back(m);
        if (g.kind == 2 && g.range > 5 && vb::blast_of(w->file).radius <= 0 && vb::may_target(A.pc, [&] { vb::Attack q; q.thrown = vb::is_thrown(w->file); q.firearm = !q.thrown; return q; }())) {                                       // tiro unico a distancia -> versao mirada
            ModeView t = m; t.targeted = true; t.caption = stf1(885); if (t.caption.empty()) t.caption = "TARGETED";
            t.acc = m.acc - 20;                                                 // HIPOTESE (a demo nao tem a janela de mira): -20% de acerto, dano x2 (cabeca)
            v.push_back(t);
        }
    }
    if (w->P.ammo_capacity > 0) { ModeView r; r.reload = true; r.caption = stf1(389); if (r.caption.empty()) r.caption = "RELOAD"; r.ap = static_cast<float>(w->P.reload_ap > 0 ? w->P.reload_ap : 10); v.push_back(r); }
    return v;
}
const ModeView* current_mode() {
    static std::vector<ModeView> ring[8]; static std::size_t at = 0; std::vector<ModeView>& cache = ring[at = (at + 1) % 8]; cache = player_modes();      // v24.3: chamadas aninhadas (o custo do ataque pergunta o modo) nao invalidam o ponteiro da de fora
    if (cache.empty()) return nullptr;
    A.weap_mode = std::clamp(A.weap_mode, 0, static_cast<int>(cache.size()) - 1);
    return &cache[static_cast<std::size_t>(A.weap_mode)];
}
bool current_mode_is_reload() { const ModeView* m = current_mode(); return m && m->reload; }
void cycle_weapon_mode() {
    const std::size_t n = player_modes().size();
    if (n <= 1) return;
    A.weap_mode = (A.weap_mode + 1) % static_cast<int>(n);
    apply_player_weapon();
    if (const ModeView* m = current_mode()) LOGF("arma: modo %s (%.0f AP, %d bala(s))", m->caption.c_str(), m->ap, m->rounds);
}
bool reload_player_weapon(bool by_mode);

// v23.2: textos do registro como no F3.exe (escritos no executavel, nao no .stf): "Reload!" ao recarregar, "Out of ammo for this weapon."
// sem municao. Vao para o registro (a caixa de mensagens da barra), como no print do original.
// v23.3: as mensagens das ACOES do jogador (textos do F3.exe: ataque mirado, Sneak, Reload!...) saem em VERDE (0,255,0) no registro do
// original (conferido no Wine); "-Welcome to Fallout" e as mensagens dos scripts em branco.
void log_line(const std::string& en_text) { A.log_lines.push_back("-" + en_text); A.log_green.insert(A.log_lines.size() - 1); LOGF("registro: %s", en_text.c_str()); }
// v23.4: cor de cada linha como nos prints do original (video do walkthrough): vermelho = "The door is locked." (670/1299), falta o kit
// (845 Tool Kit, 846 Security Kit, 847 First Aid Kit; 671 do nosso caminho sem script) e o dano no jogador; branco = "You unlocked the
// door." (848, 672) e "Welcome to Fallout"; verde = acoes do jogador e as mensagens de sucesso dos scripts ("You successfully repair...").
void log_colored(const std::string& t, int color) {
    A.log_lines.push_back("-" + t);
    if (color == 1) A.log_green.insert(A.log_lines.size() - 1);
    if (color == 2) A.log_red.insert(A.log_lines.size() - 1);
    LOGF("registro (%s): %s", color == 2 ? "vermelho" : color == 1 ? "verde" : "branco", t.c_str());
}
int script_message_color(const std::string& t) {
    for (int id : {670, 1299, 845, 846, 847, 671}) if (t == stf1(id)) return 2;
    for (int id : {848, 672}) if (t == stf1(id)) return 0;
    return 1;
}

// recarrega a arma da mao 1 com a caixa de municao certa da mochila (o modo RELOAD ou o pente vazio na hora do tiro)
bool reload_player_weapon(bool by_mode) {
    LiveActor* L = actor(A.player);
    App::Item* w = A.equip[EQ_HAND1] >= 0 && A.equip[EQ_HAND1] < static_cast<int>(A.inv.size()) ? &A.inv[static_cast<std::size_t>(A.equip[EQ_HAND1])] : nullptr;
    if (!L || !w || w->P.kind != "WEA" || w->P.ammo_capacity <= 0) return false;
    const float now = static_cast<float>(A.t);
    if (by_mode && w->P.ammo_loaded >= w->P.ammo_capacity) return false;            // pente cheio: nada a fazer
    for (std::size_t i = 0; i < A.inv.size(); ++i) {
        const App::Item& it = A.inv[i];
        if (it.P.kind != "AMO" || it.P.ammo_id < 0 || (it.P.ammo_id != w->P.ammo_type && it.P.ammo_id != w->P.ammo_type2)) continue;
        const int ii = static_cast<int>(i);
        const std::string ammo_name = it.name;
        w->P.ammo_loaded = w->P.ammo_capacity;
        A.inv.erase(A.inv.begin() + ii);
        for (int& e : A.equip) { if (e == ii) e = -1; else if (e > ii) --e; }
        A.inv_sel = -1;
        if (L->a.has(AN_RELOAD)) L->a.play(AN_RELOAD, now, false);
        L->cooldown = std::max(0.6f, L->a.anim_length(AN_RELOAD));
        log_line(tr("Recarregou!"));
        LOGF("municao: recarregou %s com %s (%d/%d, %s)", L->weapon_name.c_str(), ammo_name.c_str(), w->P.ammo_loaded, w->P.ammo_capacity, L->a.clip_names[AN_RELOAD].c_str());
        refresh_inventory(); apply_player_weapon();
        return true;
    }
    log_line(tr("Sem munição para esta arma."));
    L->cooldown = 0.8f;
    return false;
}

// tem bala para este ataque? gasta as balas do modo (rajada: ate GWAM [2]); pente vazio = recarrega (e este ataque nao sai)
bool player_has_round(LiveActor& L, float now) {
    (void)now;
    App::Item* w = A.equip[EQ_HAND1] >= 0 && A.equip[EQ_HAND1] < static_cast<int>(A.inv.size()) ? &A.inv[static_cast<std::size_t>(A.equip[EQ_HAND1])] : nullptr;
    if (!w || w->P.kind != "WEA" || w->P.ammo_capacity <= 0 || L.a.melee) return true;
    const ModeView* md = current_mode();
    if (md && md->reload) { reload_player_weapon(true); if (L.one_shot) { L.one_shot = false; L.target = -1; } return false; }
    if (w->P.ammo_loaded > 0) {
        const int want = md ? std::max(1, md->rounds) : 1, got = std::min(want, w->P.ammo_loaded);
        w->P.ammo_loaded -= got;
        L.burst_left = got - 1;                                                  // a rajada: os outros tiros saem em seguida
        refresh_inventory(); apply_player_weapon();
        return true;
    }
    reload_player_weapon(false);
    if (L.one_shot && w->P.ammo_loaded <= 0) { L.one_shot = false; L.target = -1; }
    return false;
}

void door_posed_box(LiveActor& L);
void update_door_blockers();
void update_gameplay(float dt) {
    { const bool f = opt_int("LanguageFilter", 0, 2) == 1; static bool first = true; if (first || f != A.language_filter) { first = false; A.language_filter = f; load_tokens(); } }
    set_text_charname(A.pc.name);                                 // v22.3: <CHARNAME> dos dialogos
    update_selection();                                                         // v23
    A.vfx.update(dt, A.cam.tx, A.cam.tz);                                       // v23: sempre (a selecao e os efeitos de arma); Effects=0 so nao desenha o mapa
    {   // v23: som do mundo: o ouvido fica no foco da camera (o que a pessoa esta vendo), o pan pelo eixo X da tela
        const float lis[3] = {A.cam.tx, A.cam.ty, A.cam.tz};
        A.sounds.update(dt, lis, A.snd_right);
    }
    {   // v23.5: as portas so tem o tamanho de verdade depois do 1o quadro da animacao (a escala vem do clipe de abrir): refaz a caixa
        bool changed = false;
        for (auto& L : A.game_actors) if (L->a.door && !L->box_posed && L->box_tries < 3 && !L->a.door_open) { ++L->box_tries; door_posed_box(*L); changed |= L->box_posed; }
        if (changed) update_door_blockers();
    }
    if (A.cont_open && A.panel == 1) A.cont_docked = true;      // v23.4: com o inventario aberto a janela fica presa nele (arrastar itens)
    if (A.cont_open && A.cont_docked && A.panel != 1) close_container();   // v22.3: fechou o inventario (I, Esc, botao) = fecha o container
    if (A.cont_open && !A.cont_docked && cont_anchor_dist() > std::max(12.f, A.cont_dist0 + 4.f)) close_container();   // v23.4: andou para longe do corpo/container
    if (A.player < 0) return;
    const float now = static_cast<float>(A.t);
    {   // v22.3: telhados (open-vanburen): o jogador dentro do contorno de um predio (gatilho kind 3) e abaixo do corte esconde o telhado/andar de cima
        std::set<int> hide;
        if (const LiveActor* P = player_actor()) for (const MapTrigger& t : A.game_map.map().triggers) {
            if (t.kind != 3 || t.pts.size() < 3 || P->a.pos[1] >= t.pts[0][1]) continue;
            bool in = false; const std::size_t n = t.pts.size();
            for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
                const float xi = t.pts[i][0], zi = t.pts[i][2], xj = t.pts[j][0], zj = t.pts[j][2];
                if (((zi > P->a.pos[2]) != (zj > P->a.pos[2])) && (P->a.pos[0] < (xj - xi) * (P->a.pos[2] - zi) / (zj - zi + 1e-9f) + xi)) in = !in;
            }
            if (in) hide.insert(t.entry);
        }
        // v23.1: o telhado esmaece em 0,45 s (some e volta), como no open-vanburen / original, em vez de sumir na hora
        auto& al = A.game_map.building_alpha;
        for (int b : hide) if (!al.count(b) && !A.game_map.hidden_buildings.count(b)) { al[b] = 1.f; LOGF("predio %d: telhado esmaecendo", b); }
        for (int b : A.game_map.hidden_buildings) if (!hide.count(b) && !al.count(b)) al[b] = 0.f;
        std::set<int> hidden;
        for (auto it = al.begin(); it != al.end();) {
            const bool out = hide.count(it->first) > 0;
            it->second += (out ? -dt : dt) / 0.45f;
            if (out && it->second <= 0.f) { const int b = it->first; hidden.insert(b); it = al.erase(it); LOGF("predio %d: telhado escondido", b); continue; }
            if (!out && it->second >= 1.f) { it = al.erase(it); continue; }
            ++it;
        }
        for (int b : A.game_map.hidden_buildings) if (hide.count(b) && !al.count(b)) hidden.insert(b);
        A.game_map.hidden_buildings = hidden;
    }
    // v22.2: os scripts da demo rodam (OnUpdate a cada 0,1 s, mensagens, percepcao, zonas, filas de acoes); parados durante o dialogo
    if (!A.dlg_open || A.net_live) {
        A.world.update(dt);
        static float hostile_t = 0;
        if ((hostile_t -= dt) <= 0) {                                                // cor do nome / cursor de ataque: atitude 3 (inimigo) do mundo
            hostile_t = 0.5f;
            for (std::size_t i = 0; i < A.game_actors.size(); ++i) { LiveActor& L = *A.game_actors[i]; if (L.scripted && !L.dead && !net_client()) L.hostile = A.world.enemies(id_of_actor(static_cast<int>(i)), f3v::wrt::kPlayerId); }
        }
    }
    shock_tick(now);                                                              // v23.4: choque eletrico no corpo (vivos e mortos)
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) {
        LiveActor& L = *A.game_actors[i];
        if (net_puppet(static_cast<int>(i), dt)) continue;                         // v24.3: outra maquina comanda este ator
        if (!L.creature || L.dead || L.hidden) continue;
        const int self = static_cast<int>(i);
        L.cooldown -= dt; L.repath -= dt; if (L.fatigue > 0) L.fatigue = std::max(0.f, L.fatigue - dt * 0.4f);
        // golpe sai no meio da animacao de ataque
        if (L.hit_at >= 0 && now >= L.hit_at) {
            L.hit_at = -1; hit(L, L.target); if (A.throw_refresh) { A.throw_refresh = false; apply_player_weapon(); }
            if (L.burst_left > 0 && L.target >= 0) { --L.burst_left; L.hit_at = now + 0.09f; }   // v23.2: rajada, um tiro a cada 0,09 s (HIPOTESE de ritmo)
            else if (L.one_shot) { L.one_shot = false; L.target = -1; }
        }
        if (now < L.down_until) {                                                 // v23.1: derrubado: deitado e depois levanta (ProneB_<c>_to_Com)
            L.path.clear();
            if (L.getup_at >= 0 && now >= L.getup_at) { L.a.play(AN_GETUP, now, false); L.getup_at = -1; }
            continue;
        }
        const bool busy = (L.a.cur_anim == AN_ATTACK || L.a.cur_anim == AN_HIT || L.a.cur_anim == AN_HIT_MULT || L.a.cur_anim == AN_GETUP || L.a.cur_anim == AN_STUN ||
                           L.a.cur_anim == AN_RELOAD || L.a.cur_anim == AN_EQUIP || L.a.cur_anim == AN_UNEQUIP) && !L.a.anim_done(now);
        // v22.1: inimigo (time hostil) sem alvo percebe o jogador por perto e vem atacar (alcance de percepcao 40 + 3*PE)
        // (com script, quem decide e o script: CanDetect/UpdateEntityLists). v23.2: menos quando o jogador bateu nele e o OnAttacked do
        // proprio script o fez inimigo (SetSquadAttitude(esquadrao do jogador, o dele, 3)): o motor revida, como o combate do motor original
        // (o radescorpiao: o UpdateEntityLists do script so olha a atitude dos TIMES, que continua neutra, e ele voltava a passear apanhando)
        if (L.hostile && L.target < 0 && self != A.player && (!L.scripted || L.provoked || net_prey(L) != A.player)) {
            const int prey = net_prey(L); LiveActor* Pl = actor(prey);
            const float sneak_k = A.sneaking && prey == A.player ? std::max(0.3f, 1.f - static_cast<float>(skill_now(12)) / 150.f) : 1.f;
            if (Pl && !Pl->dead && dist2d(L, *Pl) < L.aggro * sneak_k) {
                L.target = prey;
                LOGF("combate: %s viu o jogador (%.0f unidades) e ataca", L.name.c_str(), dist2d(L, *Pl));
                if (!A.combat_sound_played) { A.audio.sfx("CombatSequenceStart", 0.7f); A.combat_sound_played = true; }
            }
        }
        if (!tb_may(self) && L.hit_at < 0) { if (!busy && (L.a.anim_done(now) || L.a.cur_anim == AN_WALK || L.a.cur_anim == AN_RUN || L.a.cur_anim == AN_LIMP)) play_idle(L, self, now); continue; }      // v24.3: turnos: espera a vez
        LiveActor* T = actor(L.target);
        if (T && (T->dead || T->hidden)) { L.target = -1; T = nullptr; if (self != A.player && !L.scripted) L.hostile = false; }
        if (T && !busy) {
            const float d = dist2d(L, *T);
            if (d > L.range && L.one_shot) {                                       // v22.4: modo de ataque (PC): nao anda ate o alvo, so avisa
                L.one_shot = false; L.target = -1;
                L.a.yaw = std::atan2(T->a.pos[0] - L.a.pos[0], T->a.pos[2] - L.a.pos[2]);
                say(tr("Fora de alcance."), 1.2);
            } else if (d > L.range) {
                if (L.repath <= 0 || L.path.empty()) { go_to(L, T->a.pos[0], T->a.pos[2], true); L.repath = 0.6f; }   // v22.2: quem persegue corre (o alvo pode estar andando)
            } else {
                L.path.clear();
                L.a.yaw = std::atan2(T->a.pos[0] - L.a.pos[0], T->a.pos[2] - L.a.pos[2]);
                const bool is_pc = self == A.player;
                if (L.cooldown <= 0 && is_pc && A.ap < L.attack_ap) {                   // v22.1: pontos de acao do jogador
                    if (L.a.anim_done(now) || (L.a.cur_anim != AN_IDLE && L.a.cur_anim != AN_IDLE_COM)) play_idle(L, self, now);
                } else if (L.cooldown <= 0 && is_pc && !player_has_round(L, now)) {
                    // v23.1: sem bala no pente: recarregou (animacao Maintenance) ou nao tem municao (player_has_round cuidou)
                } else if (L.cooldown <= 0 && A.tb_on && !is_pc && L.ap < std::max(1.f, L.attack_ap)) {
                    if (L.a.anim_done(now)) play_idle(L, self, now);      // v24.3: sem pontos de acao neste turno
                } else if (L.cooldown <= 0) {
                    if (is_pc) A.ap -= L.attack_ap; else tb_spend(self, std::max(1.f, L.attack_ap)); if (is_pc && A.tb_on) { L.one_shot = true; }
                    ++L.swings;
                    L.a.play(L.attack_anim > 0 && L.a.has(L.attack_anim) ? L.attack_anim : AN_ATTACK, now, false);
                    if (!weapon_attack_fx(L, self)) sound_at(attack_sound(L), L.a.pos, 0.9f);   // v23: o .veg da arma traz o som; senao o nosso
                    const float len = std::max(0.4f, L.a.anim_length(AN_ATTACK));
                    L.hit_at = now + len * 0.5f;
                    L.cooldown = len + 0.35f;
                } else if (L.a.anim_done(now) || (L.a.cur_anim != AN_IDLE && L.a.cur_anim != AN_IDLE_COM)) play_idle(L, self, now);
            }
        }
        if (!busy && !L.path.empty()) {
            if (L.a.model.rfind("Hum", 0) == 0) {                                   // passos: um por meio ciclo do andar
                L.step_t -= dt;
                if (L.step_t <= 0) {
                    L.step_t = L.speed > 8.f ? 0.30f : 0.48f; sound_at("FX_Foot_Hum_" + floor_material() + "_Base.psf", L.a.pos, self == A.player ? 0.55f : 0.35f);   // v23: o preset sorteia 01..04
                    // v23.1: o efeito do passo (FX_FootL/R_Hum_<chao>_Base_01: pegada + poeirinha), pe esquerdo e direito alternados
                    if (A.vfx_on && setting("Effects", 1.f) > 0.5f) {
                        L.step_left = !L.step_left;
                        const float side = L.step_left ? -0.45f : 0.45f, c = std::cos(L.a.yaw), sn = std::sin(L.a.yaw);
                        A.vfx.start(std::string("FX_Foot") + (L.step_left ? "L" : "R") + "_Hum_" + floor_material() + "_Base_01.veg",
                                    L.a.pos[0] + c * side, L.a.pos[1], L.a.pos[2] - sn * side, L.a.yaw, false, "step");
                    }
                }
            }
            const float wx = L.a.pos[0], wz = L.a.pos[2]; if (A.tb_on && (self == A.player ? A.ap : L.ap) < 0.5f) { L.path.clear(); play_idle(L, self, now); continue; }
            if (walk_step(L, dt, self) && !T) play_idle(L, self, now);
            tb_spend(self, std::hypot(L.a.pos[0] - wx, L.a.pos[2] - wz) * 0.5f);
        } else if (!busy && L.path.empty() && (L.a.cur_anim == AN_WALK || L.a.cur_anim == AN_RUN || L.a.cur_anim == AN_LIMP || L.a.anim_done(now) ||
                                                L.a.cur_anim == AN_IDLE || L.a.cur_anim == AN_IDLE_COM)) play_idle(L, self, now);   // v23: postura, transicoes e variacoes
    }
    if (A.pending_door >= 0) update_pending_door();
    pipboy_track_explored();                                                     // v23.3: mapa automatico do Pip-Boy
    // v22.1: pontos de acao voltam com o tempo (combate em tempo real: a barra enche em 4 s; HIPOTESE de ritmo)
    if (!A.tb_on) A.ap = std::min(A.ap_max, A.ap + A.ap_max * 0.25f * dt);
    throws_tick(); tb_tick(); { static int fd = -1; if (const LiveActor* Pf = player_actor()) { const int f = static_cast<int>(Pf->fatigue); if (f != fd) { fd = f; update_digits(); } } }
    if (A.pending_use >= 0) {
        LiveActor* Pl = actor(A.player);
        const MapData& m = A.game_map.map();
        if (Pl && A.pending_use < static_cast<int>(m.entities.size())) {
            const auto& e = m.entities[static_cast<std::size_t>(A.pending_use)];
            if (std::hypot(Pl->a.pos[0] - e.pos[0], Pl->a.pos[2] - e.pos[2]) < 10.f) { Pl->path.clear(); const int u = A.pending_use; A.pending_use = -1; if (A.skill_mode) { A.skill_mode = false; use_security_on(u); } else use_scripted_entity(u); }
            else if (Pl->path.empty()) A.pending_use = -1;
        } else A.pending_use = -1;
    }
    if (A.pending_person >= 0) { LiveActor* Pl = actor(A.player); LiveActor* Tp = actor(A.pending_person); if (!Pl || !Tp || Tp->dead) A.pending_person = -1; else if (dist2d(*Pl, *Tp) < 9.f) { const int pn = A.pending_person; A.pending_person = -1; Pl->path.clear(); if (kit_in_hand("First_Aid_Kit")) use_medic(*Tp, false); else if (actor(pn)->a.entity >= 0) use_steal(*Tp, Tp->a.entity); } else if (Pl->path.empty()) A.pending_person = -1; }
    if (A.pending_pile >= 0) {                                                       // v23.3: monte no chao: chegou perto, abre
        LiveActor* Pl = actor(A.player);
        if (Pl && A.pending_pile < static_cast<int>(A.piles.size())) {
            const App::Pile& pl = A.piles[static_cast<std::size_t>(A.pending_pile)];
            if (std::hypot(Pl->a.pos[0] - pl.pos[0], Pl->a.pos[2] - pl.pos[2]) < 4.f) { Pl->path.clear(); open_pile(A.pending_pile); A.pending_pile = -1; }
            else if (Pl->path.empty()) A.pending_pile = -1;
        } else A.pending_pile = -1;
    }
    if (A.pending_loot >= 0) {                                                       // container clicado: chegou perto, pega tudo
        LiveActor* Pl = actor(A.player);
        const MapData& m = A.game_map.map();
        if (Pl && A.pending_loot < static_cast<int>(m.entities.size())) {
            const auto& e = m.entities[static_cast<std::size_t>(A.pending_loot)];
            float ex = e.pos[0], ez = e.pos[2];                                     // corpo: onde o ator caiu (nao onde o mapa o pos)
            if (const LiveActor* C = actor(static_cast<std::size_t>(A.pending_loot) < A.ent_actor.size() ? A.ent_actor[static_cast<std::size_t>(A.pending_loot)] : -1); C && C->creature) { ex = C->a.pos[0]; ez = C->a.pos[2]; }
            if (std::hypot(Pl->a.pos[0] - ex, Pl->a.pos[2] - ez) < 10.f) { Pl->path.clear(); loot_container(A.pending_loot); A.pending_loot = -1; }
            else if (Pl->path.empty()) A.pending_loot = -1;
        } else A.pending_loot = -1;
    }
    // v22: viagem entre mapas (gatilhos tipo 2 do .map: Junktown -> Vault entrada 1, Vault -> Junktown entrada 2)
    if (LiveActor* Pl = actor(A.player); Pl && !Pl->dead && A.pending_map.empty()) {
        const MapTrigger* hit_t = nullptr;
        for (const MapTrigger& t : A.game_map.map().triggers) {
            if (t.kind != 2 || t.target.empty() || t.pts.size() < 3) continue;
            bool in = false;                                                     // ponto no poligono (x,z)
            for (std::size_t i = 0, j = t.pts.size() - 1; i < t.pts.size(); j = i++) {
                const float xi = t.pts[i][0], zi = t.pts[i][2], xj = t.pts[j][0], zj = t.pts[j][2];
                if (((zi > Pl->a.pos[2]) != (zj > Pl->a.pos[2])) && (Pl->a.pos[0] < (xj - xi) * (Pl->a.pos[2] - zi) / (zj - zi + 1e-9f) + xi)) in = !in;
            }
            if (in) { hit_t = &t; break; }
        }
        if (!hit_t) A.travel_armed = true;
        else if (A.travel_armed && A.vfs.find(hit_t->target, RT_MAP)) {
            LOGF("viagem: %s -> %s (entrada %d)", A.game_map.map().name.c_str(), hit_t->target.c_str(), hit_t->entry);
            A.travel_armed = false; if (net_travel(hit_t->target, hit_t->entry)) say("Waiting for the host..."); else { A.next_entry_id = hit_t->entry; start_loading(hit_t->target); }
        }
    }
    // camera acompanha o jogador enquanto ele anda
    LiveActor* P = actor(A.player);
    if (P && !P->path.empty() && setting("CameraFollow", 1.f) > 0.5f) {
        const float k = std::min(1.f, dt * 3.f);
        A.cam.tx += (P->a.pos[0] - A.cam.tx) * k; A.cam.tz += (P->a.pos[2] - A.cam.tz) * k; A.cam.ty = P->a.pos[1];
        clamp_camera();
    }
    if (A.player_dead_at >= 0 && A.t - A.player_dead_at > 4.0) { A.player_dead_at = -1; if (!net_respawn()) message(cp(tr("Você morreu.")), 1, [](int) { enter_mainmenu(); }); }
    A.world_texts.erase(std::remove_if(A.world_texts.begin(), A.world_texts.end(), [](const App::WorldText& w) { return A.t - w.t0 > w.ttl; }), A.world_texts.end());
}

// v22.2: o mouse esta EM CIMA do corpo? Retangulo projetado do pe ate a cabeca (largura ~40% da altura na tela, minimo 8 px).
// Antes era "a 30 px do meio do corpo": clicar no chao perto de alguem abria dialogo/atacava em vez de andar.
bool cursor_on_body(const float pos[3], float height, float& dist2) {
    const float foot[3] = {pos[0], pos[1], pos[2]}, head[3] = {pos[0], pos[1] + std::max(1.5f, height), pos[2]};
    float fx, fy, hx, hy;
    if (!project(foot, fx, fy) || !project(head, hx, hy)) return false;
    const float hpx = std::fabs(fy - hy), half_w = std::max(8.f, hpx * 0.22f);
    const float x0 = std::min(fx, hx) - half_w, x1 = std::max(fx, hx) + half_w, y0 = std::min(fy, hy) - 2.f, y1 = std::max(fy, hy) + 3.f;
    const float mx = static_cast<float>(A.mx), my = static_cast<float>(A.my);
    if (mx < x0 || mx > x1 || my < y0 || my > y1) return false;
    const float cx = (fx + hx) * 0.5f, cy = (fy + hy) * 0.5f;
    dist2 = (mx - cx) * (mx - cx) + (my - cy) * (my - cy);
    return true;
}
// v23.5: clique em porta/objeto pela CAIXA do modelo (a da pose de bind, girada e escalada como no desenho e nas colisoes das portas),
// projetada na tela. Antes era uma coluna estreita em volta da origem do modelo: a porta do Vault (larga, origem num canto) so
// pegava o clique perto da borda, e o resto da porta fazia o jogador andar.
bool cursor_on_model_box(const LiveActor& L, float& dist2) {
    const Actor& a = L.a;
    if (a.bmax[0] - a.bmin[0] <= 0.f || a.bmax[2] - a.bmin[2] <= 0.f || a.bmax[1] - a.bmin[1] <= 0.f) return false;
    const float c = std::cos(a.yaw), sn = std::sin(a.yaw), k = a.scale > 0.f ? a.scale : 1.f;
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f; int n = 0;
    for (int i = 0; i < 8; ++i) {
        const float lx = i & 1 ? a.bmax[0] : a.bmin[0], ly = i & 2 ? a.bmax[1] : a.bmin[1], lz = i & 4 ? a.bmax[2] : a.bmin[2];
        const float w[3] = {a.pos[0] + k * (c * lx - sn * lz), a.pos[1] + k * ly, a.pos[2] + k * (-sn * lx - c * lz)};
        float sx, sy;
        if (!project(w, sx, sy)) continue;
        x0 = std::min(x0, sx); x1 = std::max(x1, sx); y0 = std::min(y0, sy); y1 = std::max(y1, sy); ++n;
    }
    if (n < 8) return false;
    const float mx = static_cast<float>(A.mx), my = static_cast<float>(A.my);
    if (mx < x0 || mx > x1 || my < y0 || my > y1) return false;
    const float cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
    dist2 = (mx - cx) * (mx - cx) + (my - cy) * (my - cy);
    return true;
}
int actor_at_mouse() {
    int best = -1; float bd = 1e30f;
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) {
        const LiveActor& L = *A.game_actors[i];
        if ((!L.creature && !(L.breakable && !L.dead)) || L.hidden || static_cast<int>(i) == A.player) continue;
        float d;
        if (cursor_on_body(L.a.pos, L.dead ? 1.5f : (L.a.height > 1.f ? L.a.height * 0.8f : 5.f), d) && d < bd) { bd = d; best = static_cast<int>(i); }
    }
    return best;
}


// ================================================================================================ inventario (v22.1)
// Itens = prototipos da demo (.WEA/.ARM/.AMO/.ITM/.CON): nome e descricao do .stf (GENT[0]/[1]), icone *_INV, dano/alcance/AP (GIWP/GWAM).
// O jogador comeca com o inventario e o equipamento do Default_PC.CRT. Containers (.CON) do mapa: clique -> o jogador vai ate ele e
// pega tudo (InventoryPickUp). Na tela: clique num item = seleciona (descricao); clique de novo = equipa (arma na Hand1, armadura no
// corpo, capacete na cabeca); clique num slot equipado = devolve para a mochila; o icone da lixeira larga o item selecionado.
namespace {
bool is_helmet(const App::Item& it) { std::string l = lower_ascii(it.file); return it.P.kind == "ARM" && (l.find("helmet") != std::string::npos || l.find("cap") != std::string::npos); }
bool add_item(const std::string& file) {
    App::Item it;
    it.file = file;
    if (!read_prototype(A.vfs, file, it.P)) { LOGF("inventario: prototipo %s nao achado", file.c_str()); return false; }
    it.name = it.P.name_id ? stf1(it.P.name_id) : pretty_proto_name(file);
    it.desc = it.P.desc_id ? stf1(it.P.desc_id) : std::string();
    A.inv.push_back(std::move(it));
    return true;
}
void start_inventory() {
    A.inv.clear(); for (int& e : A.equip) e = -1; A.inv_sel = -1; A.inv_scroll = 0; A.inv_started = true;
    Prototype P;
    if (!read_prototype(A.vfs, "Default_PC.CRT", P)) return;
    for (const std::string& f : P.inventory) add_item(f);
    // v23.4: no original o jogador COMECA DESARMADO (print do autor e Wine: "Hand1: Unarmed", barra PUNCH/PUNCH) com o Cattle Prod na
    // mochila; antes o F3VB ja punha o Cattle Prod na mao. (StartArmed=1 no F3VB.ini volta ao jeito antigo.)
    if (!P.weapon.empty() && add_item(P.weapon) && setting("StartArmed", 0.f) > 0.5f) A.equip[EQ_HAND1] = static_cast<int>(A.inv.size()) - 1;
    if (!P.armor.empty() && add_item(P.armor)) A.equip[EQ_BODY] = static_cast<int>(A.inv.size()) - 1;
    LOGF("inventario: %zu itens do Default_PC (mao 1: %s)", A.inv.size(), A.equip[EQ_HAND1] >= 0 ? A.inv[static_cast<std::size_t>(A.equip[EQ_HAND1])].name.c_str() : "-");
}
bool equipped(int i) { for (int e : A.equip) if (e == i) return true; return false; }
std::vector<int> backpack() {          // itens nao equipados, na ordem escolhida
    std::vector<int> v;
    for (int i = 0; i < static_cast<int>(A.inv.size()); ++i) if (!equipped(i)) v.push_back(i);
    // v23.2: WEIGHT ordena pelo peso (GENT [5], o mais pesado primeiro; antes ordenava pelo nome); TYPE pelo tipo; NUMBER = ordem em que pegou
    if (A.inv_sort == 1) std::stable_sort(v.begin(), v.end(), [](int a, int b) { const auto& x = A.inv[static_cast<std::size_t>(a)]; const auto& y = A.inv[static_cast<std::size_t>(b)]; return x.P.weight != y.P.weight ? x.P.weight > y.P.weight : x.name < y.name; });
    if (A.inv_sort == 2) std::stable_sort(v.begin(), v.end(), [](int a, int b) { return A.inv[static_cast<std::size_t>(a)].P.kind < A.inv[static_cast<std::size_t>(b)].P.kind; });
    return v;
}
std::string icon_of(const App::Item& it) { return it.P.icon_inv.empty() ? std::string() : it.P.icon_inv; }
// v22.4: como o original ("Damage 12-20 Elec"): dano + tipo do dano (GWAM [1]: 0 Ball 1 Bio 2 Elec 3 EMP 4 Norm 5 Heat; HIPOTESE de 0/4/5)
std::string dmg_text(const App::Item* it) {
    if (!it || it->P.dmg_max <= 0) return "-";
    static const char* tn[6] = {"Ball", "Bio", "Elec", "EMP", "Norm", "Heat"};
    std::string t = std::to_string(it->P.dmg_min) + "-" + std::to_string(it->P.dmg_max);
    if (it->P.damage_type >= 0 && it->P.damage_type < 6) t += std::string(" ") + tn[it->P.damage_type];
    return t;
}
int item_weight_total();
int item_weight_total() { int t = 0; for (const App::Item& it : A.inv) t += it.P.weight; return t; }   // v22.4 (um item por entrada da mochila)
}  // namespace

// arma da mao 1 -> numeros do jogador no combate (sem arma: socos, 1-4 + ST)

void apply_player_weapon() {
    LiveActor* P = actor(A.player);
    if (!P) return;
    const App::Item* w = eq(EQ_HAND1);
    const std::string old_weapon = P->weapon_name;
    { const std::string wf = w ? w->file : std::string(); if (wf != A.weap_mode_file) { A.weap_mode = 0; A.weap_mode_file = wf; } }   // v23.2: arma nova comeca no 1o modo
    if (w && w->P.kind == "WEA" && (w->P.dmg_max > 0 || !w->P.modes.empty())) {
        P->dmg_min = std::max(1, w->P.dmg_min); P->dmg_max = std::max(P->dmg_min, w->P.dmg_max);
        const int rng = w->P.modes.empty() ? 0 : w->P.modes[0].range;
        P->range = rng > 5 ? static_cast<float>(rng) : 3.5f;
        P->a.melee = rng <= 5;
        P->attack_ap = w->P.modes.empty() ? 4.f : w->P.modes[0].ap;
        P->weapon_name = w->name;
        P->dmg_type = w->P.damage_type;
        P->atk_veg.clear();
        for (const std::string& v : w->P.vegs) if (lower_ascii(v).find("_idle_") == std::string::npos) { P->atk_veg = v; break; }   // v23
        if (const ModeView* m0 = current_mode(); m0 && m0->gwam >= 0 && !w->P.modes[static_cast<std::size_t>(m0->gwam)].fx.empty())
            P->atk_veg = w->P.modes[static_cast<std::size_t>(m0->gwam)].fx;                                   // v23.2: o .veg do modo (Single / Burst)
    } else { P->atk_veg.clear(); P->dmg_min = 1; P->dmg_max = 2; P->range = 3.f; P->a.melee = true;   // v22.4: "Unarmed 1-2" como no inventario do original
              P->attack_ap = 3.f; P->weapon_name = stf1(332); P->dmg_type = 4; }
    for (int k = 0; k < 6; ++k) { int r = 0; for (int sl : {EQ_HEAD, EQ_BODY}) if (const App::Item* a = eq(sl)) if (a->P.has_resist) r += a->P.resist[k]; P->resist[k] = std::min(r, 90); }   // v22.3: capacete + corpo
    // v23.1: a arma da mao 1 muda o boneco do jogador como no original: o modelo da arma na mao e as animacoes da classe dela
    // (desarmado = Una, pistolas/rifles = 1H, minigun/lanca-chamas = 2HH). O ator e remontado com a arma nova (posicao e estado ficam).
    {
        const std::string want = (w && w->P.kind == "WEA") ? w->file : std::string();
        if (want != A.player_weapon_built && !P->dead) {                  // (tambem ao carregar um jogo salvo)
            MapEntity pe;
            pe.kind = "CRT"; pe.prototype = "Default_PC.CRT"; pe.name = "Player";
            pe.pos = {P->a.pos[0], P->a.pos[1], P->a.pos[2]}; pe.yaw = P->a.yaw;
            const ActorLook look = look_of(A.pc);
            ActorBuildOptions opt;
            opt.look = &look; opt.use_weapon_override = true; opt.weapon_override = want;
            Actor na; std::string err;
            if (build_actor(A.vfs, pe, na, err, opt)) {
                actor_gl_release(P->g);
                const float yaw = P->a.yaw, ph = P->a.phase;
                P->a = std::move(na);
                P->a.entity = -1; P->a.yaw = yaw; P->a.phase = ph;
                actor_gl_upload(P->a, P->g, A.aniso);
                LOGF("jogador: arma na mao %s (classe %s, %s)", want.empty() ? "nenhuma" : want.c_str(), P->a.weapon_class.c_str(), P->a.has_weapon ? P->a.weapon.name.c_str() : "sem modelo");
            } else LOGF("jogador: nao remontei com a arma %s: %s", want.c_str(), err.c_str());
            A.player_weapon_built = want;
        }
    }
    // v23.1: trocou a arma da mao 1 no jogo: saca (Com_<c>_Equip) ou guarda (Unequip), como na demo
    if (!old_weapon.empty() && old_weapon != P->weapon_name && A.mode == Mode::Game && !P->dead) {
        const int an = w ? AN_EQUIP : AN_UNEQUIP;
        if (P->a.has(an)) { P->a.play(an, static_cast<float>(A.t), false); LOGF("arma: %s (%s)", w ? "sacou" : "guardou", P->a.clip_names[an].c_str()); }
    }
    if (P->attack_ap <= 0) P->attack_ap = 4.f;
    const ModeView* md = current_mode();
    P->acc_mod = 0; P->targeted = false; P->attack_anim = AN_ATTACK;
    if (md && !md->reload) {                                     // v23.2: o modo escolhido decide AP, balas, acerto e animacao
        P->attack_ap = md->ap; P->acc_mod = md->acc; P->targeted = md->targeted;
        if (md->kind == 1 && P->a.has(AN_BURST)) P->attack_anim = AN_BURST;
        else if (md->kind == 9 && P->a.has(AN_BUTT)) P->attack_anim = AN_BUTT;
        if (md->kind == 9 || md->kind == 6 || md->kind == 8) { P->a.melee = true; P->range = 3.5f;
            if (w && md->gwam >= 0) { const auto& g = w->P.modes[static_cast<std::size_t>(md->gwam)]; if (g.dmg_max > 0) { P->dmg_min = std::max(1, g.dmg_min); P->dmg_max = std::max(P->dmg_min, g.dmg_max); } } }
    }
    {   // v24.3: tracos no custo (Bruiser, Fast Shot); granadas e facas: alcance de arremesso da ficha e a animacao Throw da demo
        const vb::Attack pa = player_attack(); if (pa.thrown) { P->a.melee = false; P->range = std::min(P->range > 5 ? P->range : 15.f, vb::throw_range(A.pc)); if (P->a.has(AN_THROW)) P->attack_anim = AN_THROW; } if (!(md && md->reload)) P->attack_ap = vb::attack_ap(A.pc, P->attack_ap, pa);
    }
    if (GuiScreen* ab = scr("Actionbar")) {                    // botao da arma 1: o modo e o custo, como no original ("BURST" / "AP18")
        const std::string mode = md ? md->caption : stf1(332);
        char ap[32]; std::snprintf(ap, sizeof ap, "AP%d", static_cast<int>((md && md->reload ? md->ap : P->attack_ap) + 0.5f));
        for (const char* st : {"_up", "_down"}) {
            ab->set_text(std::string("lblWeapon01Mode") + st, mode); ab->set_text(std::string("lblWeapon01AP") + st, ap);
            if (w && !icon_of(*w).empty()) ab->set_image(std::string("picWeapon01Icon") + st, icon_of(*w));
            ab->set_hidden(std::string("picWeapon01Icon") + st, !w || icon_of(*w).empty());   // v23.2: guardou a arma (soco): o desenho dela saia no botao
            ab->set_hidden(std::string("picWeapon01CalledShot") + st, !(md && md->targeted));
            ab->set_hidden(std::string("picReloadIcon01") + st, !(w && w->P.ammo_capacity > 0 && w->P.ammo_loaded > 0));
        }
    }
}

// v23.4: descricao do item como no original (print do autor): o item ESCOLHIDO, ou o que esta sob o mouse (mochila ou mao/cabeca/corpo);
// nome, linha em branco e o texto (antes: so o escolhido, sem a linha em branco)
void inventory_hover_description() {
    GuiScreen* s = scr("Inventory");
    if (!s) return;
    auto in_rect = [](const GuiWidget* w, float x, float y) { return w && x >= w->rect.x0 && x < w->rect.x1 && y >= w->rect.y0 && y < w->rect.y1; };
    const App::Item* it = A.inv_sel >= 0 && A.inv_sel < static_cast<int>(A.inv.size()) ? &A.inv[static_cast<std::size_t>(A.inv_sel)] : nullptr;
    if (!it) {
        const std::vector<int> bp = backpack();
        for (int r = 0; r < 6 && !it; ++r) for (int col = 0; col < 3 && !it; ++col) {
            char nm[32]; std::snprintf(nm, sizeof nm, "picSlot%02d%02dHighlight", r, col);
            const std::size_t k = static_cast<std::size_t>((r + A.inv_scroll) * 3 + col);
            if (k < bp.size() && in_rect(s->find(nm), A.vx, A.vy)) it = &A.inv[static_cast<std::size_t>(bp[k])];
        }
        const char* slot_hl[4] = {"picHeadSlotHighlight", "picBodySlotHighlight", "picHand1SlotHighlight", "picHand2SlotHighlight"};
        for (int k = 0; k < 4 && !it; ++k) if (A.equip[k] >= 0 && A.equip[k] < static_cast<int>(A.inv.size()) && in_rect(s->find(slot_hl[k]), A.vx, A.vy)) it = &A.inv[static_cast<std::size_t>(A.equip[k])];
    }
    s->set_text("lblDescriptionText", A.cont_open ? std::string() : (it ? it->name + "\n\n" + it->desc : std::string()));   // v22.3: o container ocupa a area da descricao
}
void refresh_inventory() {
    GuiScreen* s = scr("Inventory");
    if (!s) return;
    if (!A.inv_started) start_inventory();
    const Character& c = A.pc;
    s->set_text("lblCharName", c.name);
    for (int k = 0; k < SPECIAL_COUNT; ++k) s->set_text(std::string("lbl") + special_code(k) + "Value", std::to_string(c.special[static_cast<std::size_t>(k)]));
    s->set_hidden("lblSkill14", true); s->set_hidden("lblSkill14Value", true);          // o .int repete "Unarmed" na 14a linha (sao 13 pericias)
    s->set_hidden("picSortPulldown", !A.inv_sort_open);
    const App::Item* slot_items[4] = {eq(EQ_HEAD), eq(EQ_BODY), eq(EQ_HAND1), eq(EQ_HAND2)};
    const char* slot_pic[4] = {"picHeadSlot", "picBodySlot", "picHand1Slot", "picHand2Slot"};
    for (int k = 0; k < 4; ++k) {
        const App::Item* it = slot_items[k];
        if (it && !icon_of(*it).empty()) { s->set_hidden(slot_pic[k], false); s->set_image(slot_pic[k], icon_of(*it)); } else s->set_hidden(slot_pic[k], true);
        s->set_hidden(std::string(slot_pic[k]) + "Highlight", false);       // o icone e filho do "Highlight": esconder o pai sumia com o icone
    }
    // v23.3: textos do original (conferido no Wine): "Head: None", "Hand2: Unarmed", "Range: -/-", "Ammo: -/-"
    s->set_text("lblHeadName", slot_items[0] ? slot_items[0]->name : stf1(7));          // .stf 7 = "None"
    s->set_text("lblBodyName", slot_items[1] ? slot_items[1]->name : stf1(7));
    for (int k = 0; k < 2; ++k) {                                                           // v22.3: resistencias do GIAR (proto.h)
        const char* part = k == 0 ? "Head" : "Body";
        const char* rn[6] = {"Ball", "Bio", "Elec", "EMP", "Heat", "Norm"};
        const App::Item* it = slot_items[k];
        for (int r = 0; r < 6; ++r) {                                                       // v22.4: faixa "metade-maximo" como no original (Ball 16-32)
            const int v = it && it->P.has_resist ? it->P.resist[r] : 0;
            s->set_text(std::string("lbl") + part + rn[r] + "Value", std::to_string(v / 2) + "-" + std::to_string(v));
        }
    }
    for (int h = 0; h < 2; ++h) {
        const App::Item* it = slot_items[2 + h];
        const std::string pre = h == 0 ? "lblHand1" : "lblHand2";
        s->set_text(pre + "Name", it ? it->name : stf1(326));                               // .stf 326 = "Unarmed" (o 332 e "UNARMED")
        s->set_text(pre + "DamageValue", it ? dmg_text(it) : "1-2");                       // v22.4: mao vazia "Unarmed 1-2" (print do original)
        s->set_text(pre + "RangeValue", it && !it->P.modes.empty() ? std::to_string(it->P.modes[0].range) : "-/-");
        s->set_text(pre + "AmmoValue", it && it->P.ammo_capacity > 0 ? std::to_string(it->P.ammo_loaded) + "/" + std::to_string(it->P.ammo_capacity) : "-/-");   // v22.4: GIWP [6]/[7]
    }
    s->set_text("lblWeightValue", std::to_string(item_weight_total()) + " / " + c.derived(2));   // v22.4: GENT [5] (peso) / carga maxima
    const std::vector<int> bp = backpack();
    for (int r = 0; r < 6; ++r) for (int col = 0; col < 3; ++col) {
        char nm[32]; std::snprintf(nm, sizeof nm, "picSlot%02d%02d", r, col);
        const std::size_t k = static_cast<std::size_t>((r + A.inv_scroll) * 3 + col);
        const bool has = k < bp.size();
        const std::string icon = has ? icon_of(A.inv[static_cast<std::size_t>(bp[k])]) : std::string();
        s->set_hidden(nm, icon.empty());
        if (!icon.empty()) s->set_image(nm, icon);
        s->set_hidden(std::string(nm) + "Highlight", false);
    }
    inventory_hover_description();
    for (int k = 1; k <= 13; ++k) {
        char nm[32]; std::snprintf(nm, sizeof nm, "lblSkill%02d", k);
        if (GuiWidget* w = s->find(nm)) {
            int skill = static_cast<int>(w->text_id) - 82;
            if (w->text_id == 108) skill = 9;                                  // "Outdoors" (texto curto 108) = Outdoorsman
            if (skill >= 1 && skill <= 13) s->set_text(std::string(nm) + "Value", std::to_string(c.skill_total(skill)));
        }
    }
}

bool in_rect(const GuiWidget* w, float x, float y) { return w && x >= w->rect.x0 && x < w->rect.x1 && y >= w->rect.y0 && y < w->rect.y1; }

// true = o clique foi do inventario
bool is_kit(const App::Item& it) { const std::string f = lower_ascii(it.file); return f.find("tool_kit") != std::string::npos || f.find("security_kit") != std::string::npos || f.find("first_aid_kit") != std::string::npos; }
bool inventory_click(float x, float y) {
    GuiScreen* s = scr("Inventory");
    if (!s) return false;
    auto done = [&] { refresh_inventory(); apply_player_weapon(); return true; };
    if (A.inv_sort_open) {                                                                 // lista de ordenar aberta
        const char* opt[3] = {"lblSortNumber", "lblSortType", "lblSortWeight"};
        const int val[3] = {0, 2, 1};
        for (int k = 0; k < 3; ++k) if (in_rect(s->find(opt[k]), x, y)) { A.inv_sort = val[k]; A.inv_sort_open = false; A.audio.sfx("f3_button_down_01"); return done(); }
        A.inv_sort_open = false; refresh_inventory();
    }
    if (in_rect(s->find("lblSortName"), x, y)) { A.inv_sort_open = true; A.audio.sfx("f3_button_down_01"); return done(); }
    const std::vector<int> bp = backpack();
    for (int r = 0; r < 6; ++r) for (int col = 0; col < 3; ++col) {
        char nm[32]; std::snprintf(nm, sizeof nm, "picSlot%02d%02dHighlight", r, col);
        if (!in_rect(s->find(nm), x, y)) continue;
        const std::size_t k = static_cast<std::size_t>((r + A.inv_scroll) * 3 + col);
        if (k >= bp.size()) return true;
        const int i = bp[k];
        if (A.inv_sel != i) { A.inv_sel = i; A.audio.sfx("Toggle"); return done(); }
        const App::Item& it = A.inv[static_cast<std::size_t>(i)];            // segundo clique: equipa
        int slot = -1;
        if (it.P.kind == "WEA") slot = A.equip[EQ_HAND1] < 0 ? EQ_HAND1 : (A.equip[EQ_HAND2] < 0 ? EQ_HAND2 : EQ_HAND1);
        else if (it.P.kind == "ARM") slot = is_helmet(it) ? EQ_HEAD : EQ_BODY;
        // v23.5: os kits (Tool Kit, Security Kit, First Aid Kit) vao para a MAO: o Player.amx do original so deixa usar a pericia com o kit
        // equipado ("You must have a Tool Kit equipped."). A mao 2 primeiro (a 1 fica com a arma).
        else if (is_kit(it)) slot = A.equip[EQ_HAND2] < 0 ? EQ_HAND2 : (A.equip[EQ_HAND1] < 0 ? EQ_HAND1 : EQ_HAND2);
        if (slot < 0) { say(tr("Este item não se equipa.")); return true; }
        A.equip[slot] = i; A.inv_sel = -1;
        A.audio.sfx("InventoryPutDown");
        LOGF("inventario: equipou %s", it.name.c_str());
        return done();
    }
    const char* slot_hl[4] = {"picHeadSlotHighlight", "picBodySlotHighlight", "picHand1SlotHighlight", "picHand2SlotHighlight"};
    for (int k = 0; k < 4; ++k) if (in_rect(s->find(slot_hl[k]), x, y)) {
        if (A.equip[k] >= 0) { LOGF("inventario: tirou %s", A.inv[static_cast<std::size_t>(A.equip[k])].name.c_str()); A.inv_sel = A.equip[k]; A.equip[k] = -1; A.audio.sfx("InventoryPickUp"); }
        return done();
    }
    if (in_rect(s->find("picDropToWorld"), x, y)) {
        if (A.inv_sel >= 0 && A.inv_sel < static_cast<int>(A.inv.size())) {
            LOGF("inventario: largou %s no chao", A.inv[static_cast<std::size_t>(A.inv_sel)].name.c_str());
            drop_to_world(A.inv[static_cast<std::size_t>(A.inv_sel)].file, A.inv[static_cast<std::size_t>(A.inv_sel)].name);
            A.inv.erase(A.inv.begin() + A.inv_sel);
            for (int& e : A.equip) { if (e == A.inv_sel) e = -1; else if (e > A.inv_sel) --e; }
            A.inv_sel = -1; A.audio.sfx("InventoryPutDown");
        }
        return done();
    }
    if (in_rect(s->find("btnBackpackUp"), x, y)) { A.inv_scroll = std::max(0, A.inv_scroll - 1); return done(); }
    if (in_rect(s->find("btnBackpackDown"), x, y)) { const int rows = static_cast<int>((bp.size() + 2) / 3); A.inv_scroll = std::min(std::max(0, rows - 6), A.inv_scroll + 1); return done(); }
    return in_rect(s->find("picBackground"), x, y) && false;      // o resto vai para os botoes normais da tela
}

// v22.3: container (.CON) ou corpo (.CRT): abre a janela Container.int ao lado da mochila. O conteudo:
//   - o inventario do prototipo junto com o que o mapa lista NESTA instancia (EEOV), item por item pela maior contagem das duas
//     listas (antes as duas eram somadas: o Armstrong, cuja lista do mapa repete a do prototipo, aparecia com a municao em dobro);
//   - num CORPO, tambem a arma e a armadura que ele usava (o prototipo as tem em "weapon"/"armor", fora do inventario: por isso o
//     v22.2 dizia "There is nothing on the body" ao clicar num insurgente morto).
std::vector<std::string> container_items_of(int ent) {
    const MapData& m = A.game_map.map();
    std::vector<std::string> items;
    if (ent < 0 || ent >= static_cast<int>(m.entities.size())) return items;
    Prototype P;
    read_prototype(A.vfs, m.entities[static_cast<std::size_t>(ent)].prototype, P);
    items = P.inventory;
    {   // v23.5: a lista DA INSTANCIA no mapa (EEOV) manda, como no original: a prateleira do Vault tem 11 itens no prototipo e 3 no
        // mapa (Power Helmet, Security Kit, Tool Kit), e o original mostra os 3 (conferido no Wine). Sem lista no mapa: a do prototipo.
        std::vector<std::string> inst;
        for (const std::string& it : m.entities[static_cast<std::size_t>(ent)].items) if (!(it.size() > 4 && lower_ascii(it.substr(it.size() - 4)) == ".veg")) inst.push_back(it);
        static int nlog = 0;
        if (nlog++ < 40) LOGF("container: %s: %zu item(s) no prototipo, %zu na instancia do mapa%s", m.entities[static_cast<std::size_t>(ent)].prototype.c_str(), P.inventory.size(), inst.size(), inst.empty() ? "" : " (usa a do mapa)");
        if (!inst.empty()) return [&] { if (m.entities[static_cast<std::size_t>(ent)].kind == "CRT") { if (!P.weapon.empty() && std::find(inst.begin(), inst.end(), P.weapon) == inst.end()) inst.push_back(P.weapon); if (!P.armor.empty() && std::find(inst.begin(), inst.end(), P.armor) == inst.end()) inst.push_back(P.armor); } return inst; }();
    }
    if (const f3v::wrt::Ent* we = A.world.by_map(ent)) {          // contagem = a maior das duas listas, item por item (prateleira: soma; Armstrong: a mesma lista)
        std::map<std::string, int> have, want;
        for (const std::string& f : items) ++have[f];
        for (const std::string& f : we->cargo) ++want[f];
        for (const std::string& f : we->cargo) if (have[f] < want[f]) { items.push_back(f); ++have[f]; }
    }
    if (m.entities[static_cast<std::size_t>(ent)].kind == "CRT") {
        if (!P.weapon.empty()) items.push_back(P.weapon);
        if (!P.armor.empty()) items.push_back(P.armor);
    }
    return items;
}
const App::Item* item_info(const std::string& file) {
    auto it = A.item_cache.find(file);
    if (it == A.item_cache.end()) {
        App::Item x; x.file = file;
        if (read_prototype(A.vfs, file, x.P)) { x.name = x.P.name_id ? stf1(x.P.name_id) : pretty_proto_name(file); x.desc = x.P.desc_id ? stf1(x.P.desc_id) : std::string(); }
        else x.name = pretty_proto_name(file);
        it = A.item_cache.emplace(file, std::move(x)).first;
    }
    return &it->second;
}
std::vector<std::string>& cont_items() { return A.cont_store[A.cont_ent]; }
void close_container() { if (A.cont_open) { if (A.cont_ent >= 0 && A.world.has_public(f3v::wrt::kEntBase + A.cont_ent, "OnClose") && !net_use(5, A.cont_ent)) { std::int32_t r = 0; A.world.call(f3v::wrt::kEntBase + A.cont_ent, "OnClose", {f3v::wrt::kPlayerId}, r); } A.cont_open = false; A.cont_ent = -1; A.drag_kind = 0; A.audio.sfx("InventoryPutDown"); refresh_inventory(); } }
// v23.4: a janela de saque como no original (prints do autor, video do walkthrough): SOLTA no mundo, em cima do corpo ou do container,
// sem abrir o inventario (titulo = nome, os icones, Done / Take All). Com o inventario aberto ela vai para a area da descricao, como
// antes (para arrastar itens entre os dois).
bool cont_anchor(float p[3]) {
    const MapData& m = A.game_map.map();
    if (A.cont_ent >= 0 && A.cont_ent < static_cast<int>(m.entities.size())) {
        if (const LiveActor* L = actor(static_cast<std::size_t>(A.cont_ent) < A.ent_actor.size() ? A.ent_actor[static_cast<std::size_t>(A.cont_ent)] : -1)) {
            p[0] = L->a.pos[0]; p[1] = L->a.pos[1] + std::min(std::max(L->a.height, 1.f), 3.f); p[2] = L->a.pos[2]; return true;
        }
        const auto& e = m.entities[static_cast<std::size_t>(A.cont_ent)];
        p[0] = e.pos[0]; p[1] = e.pos[1] + 2.f; p[2] = e.pos[2]; return true;
    }
    const int k = -2 - A.cont_ent;
    if (A.cont_ent <= -2 && k < static_cast<int>(A.piles.size())) { const auto& pl = A.piles[static_cast<std::size_t>(k)]; p[0] = pl.pos[0]; p[1] = pl.pos[1] + 1.f; p[2] = pl.pos[2]; return true; }
    return false;
}
float cont_anchor_dist() {
    float p[3];
    const LiveActor* P = player_actor();
    if (!P || !cont_anchor(p)) return 0.f;
    return std::hypot(p[0] - P->a.pos[0], p[2] - P->a.pos[2]);
}
void place_container_window(GuiScreen* c) {
    if (A.panel == 1 || A.cont_docked) { c->offset_x = 600.f; c->offset_y = 396.f; return; }   // na area da descricao do Inventory.int (460,400-928,572)
    float p[3], sx, sy, vx, vy;
    if (!cont_anchor(p) || !project(p, sx, sy)) return;
    A.gl->to_virtual(static_cast<int>(sx), static_cast<int>(sy), vx, vy);
    const float w = 256.f, h = 176.f;                                  // tamanho da janela do Container.int
    c->offset_x = std::clamp(vx - w * 0.5f, 4.f, 1024.f - w - 4.f);
    c->offset_y = std::clamp(vy - h - 12.f, 4.f, 604.f - h - 4.f);     // acima do corpo; nunca por cima da barra de acoes (y 604)
}
void refresh_container() {
    GuiScreen* c = scr("Container");
    if (!c || !A.cont_open) return;
    const MapData& m = A.game_map.map();
    place_container_window(c);
    std::string title;
    if (A.cont_ent >= 0 && A.cont_ent < static_cast<int>(m.entities.size())) {
        const auto& e = m.entities[static_cast<std::size_t>(A.cont_ent)];
        if (const LiveActor* L = actor(static_cast<std::size_t>(A.cont_ent) < A.ent_actor.size() ? A.ent_actor[static_cast<std::size_t>(A.cont_ent)] : -1)) title = L->name;
        if (title.empty() || A.game_map.map().entities[static_cast<std::size_t>(A.cont_ent)].kind != "CRT") { const std::string n = entity_name(A.cont_ent); if (!n.empty()) title = n; }   // v23.5: "Storage Shelf" (nome do .stf), como o original
        if (title.empty()) title = pretty_proto_name(e.prototype);
    }
    if (A.cont_ent <= -2) title = tr("No chão");
    c->set_text("Name", title);
    const auto& v = cont_items();
    const int rows = static_cast<int>((v.size() + 4) / 5);
    A.cont_scroll = std::clamp(A.cont_scroll, 0, std::max(0, rows - 2));
    for (int k = 0; k < 10; ++k) {
        const std::string nm = "Slot" + std::to_string(k);
        const std::size_t i = static_cast<std::size_t>(A.cont_scroll * 5 + k);
        const bool dragging = A.drag_kind == 1 && A.drag_moved && A.drag_idx == static_cast<int>(i);
        std::string icon;
        if (i < v.size() && !dragging) icon = icon_of(*item_info(v[i]));
        if (icon.empty()) c->clear_image(nm); else c->set_image(nm, icon);
    }
}
// v23.3: largar no chao. Junta no monte a menos de 3 unidades do jogador, ou cria um monte novo aos pes dele (um passo a frente), com o
// modelo do proprio item (o prototipo .WEA/.ARM/.AMO/.ITM). Sem modelo, o monte existe do mesmo jeito (clique no chao perto dele).
bool net_drop(const std::string& file, const std::string& name, const float p[3], float yaw);
int make_pile(const std::string& file, const std::string& name, const float p[3], float yaw) {      // o monte com o modelo do item
    App::Pile pl; pl.file = file; pl.name = name; pl.yaw = yaw; for (int k = 0; k < 3; ++k) pl.pos[k] = p[k]; float gy; if (A.ground.top(pl.pos[0], pl.pos[2], gy) && std::fabs(gy - p[1]) < 6.f) pl.pos[1] = gy;
    MapEntity pe; pe.prototype = file; pe.kind = "ITM"; pe.name = "Pile"; if (const std::size_t dot = file.find_last_of('.'); dot != std::string::npos) { pe.kind = file.substr(dot + 1); for (char& c : pe.kind) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); }
    pe.pos = {pl.pos[0], pl.pos[1], pl.pos[2]}; pe.yaw = yaw; auto la = std::make_unique<LiveActor>(); std::string err;
    if (build_actor(A.vfs, pe, la->a, err)) { actor_gl_upload(la->a, la->g, A.aniso); la->name = name; pl.actor = static_cast<int>(A.game_actors.size()); A.game_actors.push_back(std::move(la)); } else LOGF("chao: %s sem modelo (%s): monte sem desenho", file.c_str(), err.c_str());
    A.piles.push_back(pl); return static_cast<int>(A.piles.size()) - 1;
}
void drop_at(const std::string& file, const std::string& name, const float p[3], float yaw) {
    int k = -1; for (std::size_t i = 0; i < A.piles.size(); ++i) if (std::hypot(A.piles[i].pos[0] - p[0], A.piles[i].pos[2] - p[2]) < 3.f) k = static_cast<int>(i);
    if (k < 0) { const float q[3] = {p[0] + std::sin(yaw) * 1.5f, p[1], p[2] + std::cos(yaw) * 1.5f}; k = make_pile(file, name, q, yaw); }
    A.cont_store[-2 - k].push_back(file); if (LiveActor* L = actor(A.piles[static_cast<std::size_t>(k)].actor)) L->hidden = false;
    LOGF("chao: %s no monte %d em (%.1f, %.1f) (%zu item(s))", file.c_str(), k, A.piles[static_cast<std::size_t>(k)].pos[0], A.piles[static_cast<std::size_t>(k)].pos[2], A.cont_store[-2 - k].size());
}
void drop_to_world(const std::string& file, const std::string& name) {
    const LiveActor* P = player_actor(); if (!P) return; A.audio.sfx("InventoryPutDown"); if (net_drop(file, name, P->a.pos, P->a.yaw)) return;      // v24.3 rede: quem hospeda cria o monte
    drop_at(file, name, P->a.pos, P->a.yaw);
}
int pile_at_mouse() {
    int best = -1; float bd = 1e30f;
    for (std::size_t i = 0; i < A.piles.size(); ++i) {
        if (A.cont_store[-2 - static_cast<int>(i)].empty()) continue;
        float d;
        if (cursor_on_body(A.piles[i].pos, 1.5f, d) && d < bd) { bd = d; best = static_cast<int>(i); }
    }
    return best;
}
void open_pile(int k) {
    const int key = -2 - k;
    if (k < 0 || k >= static_cast<int>(A.piles.size()) || A.cont_store[key].empty()) return;
    if (LiveActor* Pl = player_actor(); Pl && Pl->a.has(AN_PICKUP)) Pl->a.play(AN_PICKUP, static_cast<float>(A.t), false);
    A.cont_open = true; A.cont_ent = key; A.cont_scroll = 0; A.drag_kind = 0; A.cont_docked = A.panel == 1; A.cont_dist0 = cont_anchor_dist();   // v23.4: janela solta no mundo
    A.inv_sel = -1;
    refresh_inventory(); refresh_container();
    A.audio.sfx("InventoryPickUp");
    LOGF("chao: abriu o monte %d (%zu itens)", k, A.cont_store[key].size());
}
void open_container(int ent) {
    if (LiveActor* Pl = player_actor(); Pl && Pl->a.has(AN_PICKUP)) Pl->a.play(AN_PICKUP, static_cast<float>(A.t), false);   // v23: abaixa para pegar
    if (!A.cont_store.count(ent)) A.cont_store[ent] = A.looted.count(ent) ? std::vector<std::string>() : container_items_of(ent);
    A.looted.insert(ent);
    const MapData& m = A.game_map.map();
    // v23.2: container com script (a prateleira 00_Tutorial_Junktown_Container): o OnOpen dele roda ao abrir (sons, destranca), como numa porta
    if (A.world.has_public(f3v::wrt::kEntBase + ent, "OnOpen") && !net_use(4, ent)) { std::int32_t r = 0; A.world.call(f3v::wrt::kEntBase + ent, "OnOpen", {f3v::wrt::kPlayerId}, r); LOGF("container: OnOpen do script de %s -> %d", m.entities[static_cast<std::size_t>(ent)].instance.c_str(), r); }
    if (A.cont_store[ent].empty()) { say(m.entities[static_cast<std::size_t>(ent)].kind == "CRT" ? tr("Não há nada no corpo.") : tr("Está vazio.")); return; }
    A.cont_open = true; A.cont_ent = ent; A.cont_scroll = 0; A.drag_kind = 0; A.cont_docked = A.panel == 1; A.cont_dist0 = cont_anchor_dist();   // v23.4: janela solta no mundo
    A.inv_sel = -1;
    refresh_inventory(); refresh_container();
    A.audio.sfx("InventoryPickUp");
    std::string list; for (const std::string& f : A.cont_store[ent]) list += " " + f;
    LOGF("container: abriu %s (%zu itens:%s)", m.entities[static_cast<std::size_t>(ent)].prototype.c_str(), A.cont_store[ent].size(), list.c_str());
}
void loot_container(int ent) { open_container(ent); }
bool take_from_container(std::size_t i) {
    auto& v = cont_items();
    if (i >= v.size()) return false;
    const std::string f = v[i];
    if (!add_item(f)) return false;
    v.erase(v.begin() + static_cast<long>(i));
    if (A.cont_ent <= -2 && v.empty()) { const int k = -2 - A.cont_ent; if (k < static_cast<int>(A.piles.size())) if (LiveActor* L = actor(A.piles[static_cast<std::size_t>(k)].actor)) L->hidden = true; }
    say(tr("Você pegou: ") + A.inv.back().name, 3.0);
    LOGF("container: pegou %s (sobram %zu)", f.c_str(), v.size());
    A.audio.sfx("InventoryPickUp");
    refresh_inventory(); apply_player_weapon(); refresh_container();
    if (v.empty()) close_container();
    return true;
}
void put_in_container(int inv_index) {
    if (inv_index < 0 || inv_index >= static_cast<int>(A.inv.size())) return;
    cont_items().push_back(A.inv[static_cast<std::size_t>(inv_index)].file);
    LOGF("container: guardou %s", A.inv[static_cast<std::size_t>(inv_index)].file.c_str());
    A.inv.erase(A.inv.begin() + inv_index);
    for (int& e : A.equip) { if (e == inv_index) e = -1; else if (e > inv_index) --e; }
    A.inv_sel = -1;
    A.audio.sfx("InventoryPutDown");
    refresh_inventory(); apply_player_weapon(); refresh_container();
}
bool in_cont_rect(const GuiWidget* w, float x, float y) {
    const GuiScreen* c = scr("Container");
    return w && c && x >= w->rect.x0 + c->offset_x && x < w->rect.x1 + c->offset_x && y >= w->rect.y0 + c->offset_y && y < w->rect.y1 + c->offset_y;
}
int cont_slot_at(float x, float y) {
    GuiScreen* c = scr("Container");
    if (!c) return -1;
    for (int k = 0; k < 10; ++k) if (in_cont_rect(c->find("Slot" + std::to_string(k)), x, y)) return k;
    return -1;
}
int backpack_slot_at(float x, float y) {          // indice em A.inv do item da mochila embaixo do mouse (-1 = nenhum)
    GuiScreen* s = scr("Inventory");
    if (!s) return -1;
    const std::vector<int> bp = backpack();
    for (int r = 0; r < 6; ++r) for (int col = 0; col < 3; ++col) {
        char nm[32]; std::snprintf(nm, sizeof nm, "picSlot%02d%02dHighlight", r, col);
        if (!in_rect(s->find(nm), x, y)) continue;
        const std::size_t k = static_cast<std::size_t>((r + A.inv_scroll) * 3 + col);
        return k < bp.size() ? bp[k] : -1;
    }
    return -1;
}
// true = o clique foi da janela de container (ou comecou um arrasto da mochila para ela)
bool container_mouse_down(float x, float y) {
    if (!A.cont_open) return false;
    GuiScreen* c = scr("Container");
    if (!c) return false;
    const int k = cont_slot_at(x, y);
    if (k >= 0) {
        const std::size_t i = static_cast<std::size_t>(A.cont_scroll * 5 + k);
        if (i < cont_items().size()) { A.drag_kind = 1; A.drag_idx = static_cast<int>(i); A.drag_moved = false; A.drag_x0 = x; A.drag_y0 = y; }
        return true;
    }
    if (in_cont_rect(c->find("TakeAll"), x, y)) {
        A.audio.sfx("f3_button_down_01");
        int n = 0; std::string got;
        auto& v = cont_items();
        while (!v.empty() && add_item(v.front())) { if (n++ < 4) got += (got.empty() ? "" : ", ") + A.inv.back().name; v.erase(v.begin()); }
        if (n) say(tr("Você pegou: ") + got + (n > 4 ? " (+" + std::to_string(n - 4) + ")" : ""), 4.0);
        LOGF("container: pegou tudo (%d itens)", n);
        A.audio.sfx("InventoryPickUp");
        refresh_inventory(); apply_player_weapon();
        close_container();
        return true;
    }
    if (in_cont_rect(c->find("Done"), x, y)) { A.audio.sfx("f3_button_down_01"); close_container(); return true; }
    if (in_cont_rect(c->find("Main"), x, y)) return true;
    const int bi = A.panel == 1 ? backpack_slot_at(x, y) : -1;   // da mochila: pode arrastar para o container
    if (bi >= 0) { A.drag_kind = 2; A.drag_idx = bi; A.drag_moved = false; A.drag_x0 = x; A.drag_y0 = y; return false; }   // o clique normal da mochila continua
    return false;
}
void container_mouse_move(float x, float y) {
    if (A.drag_kind && !A.drag_moved && std::hypot(x - A.drag_x0, y - A.drag_y0) > 6.f) { A.drag_moved = true; refresh_container(); }
}
bool container_mouse_up(float x, float y) {
    if (!A.drag_kind) return false;
    const int kind = A.drag_kind, idx = A.drag_idx;
    const bool moved = A.drag_moved;
    A.drag_kind = 0; A.drag_idx = -1; A.drag_moved = false;
    GuiScreen* c = scr("Container");
    const bool over_cont = c && in_cont_rect(c->find("Main"), x, y);
    if (kind == 1) {                                      // do container: clique = pegar; arrastar para fora da janela = pegar
        if (!moved || !over_cont) take_from_container(static_cast<std::size_t>(idx));
        else refresh_container();
        return true;
    }
    if (kind == 2 && moved && over_cont && A.cont_open) { put_in_container(idx); return true; }
    return false;
}
void draw_container() {
    if (!A.cont_open) return;
    GuiScreen* c = scr("Container");
    if (!c) return;
    place_container_window(c);                             // v23.4: segue o corpo quando a camera anda
    build_and_draw(c);
    const auto& v = cont_items();
    const int rows = static_cast<int>((v.size() + 4) / 5);
    if (rows > 2) {                                       // mais de 10 itens: indicador de pagina (a roda do mouse rola)
        const std::uint8_t col[4] = {200, 220, 160, 255};
        char b[32]; std::snprintf(b, sizeof b, "%d/%d", A.cont_scroll + 1, rows - 1);
        A.gl->text("Arial", font_px(9), c->offset_x + 250.f, c->offset_y + 30.f, b, col, 2);
    }
    if (A.drag_kind && A.drag_moved) {                    // o icone segue o mouse durante o arrasto
        std::string icon;
        if (A.drag_kind == 1 && A.drag_idx >= 0 && A.drag_idx < static_cast<int>(v.size())) icon = icon_of(*item_info(v[static_cast<std::size_t>(A.drag_idx)]));
        if (A.drag_kind == 2 && A.drag_idx >= 0 && A.drag_idx < static_cast<int>(A.inv.size())) icon = icon_of(A.inv[static_cast<std::size_t>(A.drag_idx)]);
        if (!icon.empty()) { const std::uint8_t col[4] = {255, 255, 255, 210}; A.gl->image(icon, A.vx - 24.f, A.vy - 24.f, A.vx + 24.f, A.vy + 24.f, col); }
    }
}

// ================================================================================================ mundo dos scripts (v22.2)
// Os comportamentos da demo moram nos scripts (.amx): o Armstrong segue e defende, os insurgentes patrulham/percebem/atacam, portas e
// consoles decidem se abrem, o mapa esconde a emboscada, as zonas avisam quem entra. world_rt.h roda tudo isso; aqui o jogo responde
// pelos callbacks (posicoes, caminho, vida, combate em tempo real, falas, portas, sons). Ids: entidade i -> 10000 + i, jogador -> 20000.
namespace {
using f3v::wrt::kEntBase;
using f3v::wrt::kPlayerId;
std::string strip_sound_ext(std::string n) { const std::size_t d = n.rfind('.'); if (d != std::string::npos) n = n.substr(0, d); return n; }
}  // namespace
int actor_of_id(std::int32_t id) {
    if (id == kPlayerId) return A.net_actor >= 0 ? A.net_actor : A.player;      // v24.3 rede: o jogador que esta agindo
    const int ent = id - kEntBase;
    return ent >= 0 && ent < static_cast<int>(A.ent_actor.size()) ? A.ent_actor[static_cast<std::size_t>(ent)] : -1;
}
std::int32_t id_of_actor(int ai) {
    if (ai == A.player) return kPlayerId;
    const LiveActor* L = actor(ai); if (L && L->remote >= 0) return kPlayerId;
    return L && L->a.entity >= 0 ? kEntBase + L->a.entity : 0;
}
void toggle_door(LiveActor& D);
void kill_actor(LiveActor& T, int ti, const LiveActor* att);
float script_play_anim(std::int32_t id, std::int32_t anim, std::int32_t dir); const Character* net_acting(); bool net_has_item(const std::string& want, bool equipped); void net_wrap_world(); void net_missed(std::int32_t aid, std::int32_t tid);
void setup_world() {
    namespace W = f3v::wrt;
    const MapData& m = A.game_map.map();
    A.ent_actor.assign(m.entities.size(), -1);
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) { const int e = A.game_actors[i]->a.entity; if (e >= 0 && e < static_cast<int>(m.entities.size())) A.ent_actor[static_cast<std::size_t>(e)] = static_cast<int>(i); }
    std::vector<W::World::Proto> protos(m.entities.size());
    for (std::size_t i = 0; i < m.entities.size(); ++i) {
        const MapEntity& e = m.entities[i];
        Prototype P; read_prototype(A.vfs, e.prototype, P);
        W::World::Proto& q = protos[i];
        q.team = P.team; q.race = P.race; q.gender = P.gender;
        for (int k = 0; k < 7; ++k) q.special[k] = P.has_stats ? P.special[k] : 5;
        q.kind = e.kind == "CRT" ? W::Kind::Critter : e.kind == "DOR" ? W::Kind::Door : e.kind == "CON" ? W::Kind::Container : e.kind == "USE" ? W::Kind::Usable : W::Kind::Item;
        q.locked = e.kind == "DOR" && (P.door_flags & 0x100);
    }
    W::WorldHost& h = A.world.host;
    h = W::WorldHost();
    h.get = [](std::int32_t id, float p[3], float& yaw) {
        const LiveActor* L = actor(actor_of_id(id));
        if (!L) return false;
        p[0] = L->a.pos[0]; p[1] = L->a.pos[1]; p[2] = L->a.pos[2]; yaw = L->a.yaw; return true;
    };
    h.set_yaw = [](std::int32_t id, float y) { if (LiveActor* L = actor(actor_of_id(id)); L && !L->dead) L->a.yaw = y; };
    h.move = [](std::int32_t id, float x, float z, bool run) {
        LiveActor* L = actor(actor_of_id(id));
        if (!L || L->dead || !L->creature) return false;
        if (std::hypot(x - L->a.pos[0], z - L->a.pos[2]) < 0.8f) { L->path.clear(); return true; }
        go_to(*L, x, z, run);
        return !L->path.empty();
    };
    h.moving = [](std::int32_t id) { const LiveActor* L = actor(actor_of_id(id)); return L && !L->path.empty(); };
    h.stop = [](std::int32_t id) { if (LiveActor* L = actor(actor_of_id(id))) { L->path.clear(); L->has_dest = false; } };
    // v23.1: objetos (gerador, computadores, portas) nao tem vida no F3VB: ficam inteiros (vida = maxima). Antes devolviam 0 de max >= 1 e a
    // include generica dos scripts (GetCurrentHP/GetMaxHP < 1,0 = "danificado") oferecia "Medic - Heal Wounds" no gerador.
    h.hp = [](std::int32_t id) { const LiveActor* L = actor(actor_of_id(id)); return L ? (L->creature ? L->hp : std::max(1, L->max_hp)) : 1; };
    h.max_hp = [](std::int32_t id) { const LiveActor* L = actor(actor_of_id(id)); return L ? std::max(1, L->max_hp) : 1; };
    h.dead = [](std::int32_t id) { const LiveActor* L = actor(actor_of_id(id)); return L && L->dead; };
    h.add_hp = [](std::int32_t id, int d, std::int32_t src) {
        const int ai = actor_of_id(id);
        LiveActor* L = actor(ai);
        if (!L || L->dead) return;
        L->hp = std::min(L->max_hp, L->hp + d);
        if (L->hp <= 0) kill_actor(*L, ai, actor(actor_of_id(src)));
        if (ai == A.player) update_digits();
    };
    h.los = [](float x0, float z0, float x1, float z1) {
        const int n = std::max(1, static_cast<int>(std::hypot(x1 - x0, z1 - z0) / 2.f));
        for (int i = 1; i < n; ++i) if (A.ground.col_value(x0 + (x1 - x0) * i / n, z0 + (z1 - z0) * i / n) == 47) return false;
        return true;
    };
    h.walkable = [](float x, float z) { float y; return !A.ground.blocked(x, z) && A.ground.top(x, z, y); };
    h.attack = [](std::int32_t id, std::int32_t t, bool may_move, bool first) {
        const int ai = actor_of_id(id); LiveActor* L = actor(ai); const int ti = t == kPlayerId && L ? net_prey(*L) : actor_of_id(t); LiveActor* T = actor(ti);
        if (!L || !T || L->dead || T->dead || T->hidden || ai == ti) return -1;
        if (first) { L->swing_mark = L->swings; if (!may_move && dist2d(*L, *T) > L->range + 0.5f) return -1; }
        L->target = ti; L->hostile = true;
        if (!may_move && dist2d(*L, *T) > L->range + 0.5f) return -1;
        return L->swings > L->swing_mark && L->hit_at < 0 ? 1 : 0;               // um golpe dado (a animacao de ataque ja soltou o dano)
    };
    h.attack_end = [](std::int32_t id) { if (LiveActor* L = actor(actor_of_id(id)); L && actor_of_id(id) != A.player) L->target = -1; };
    h.text = [](std::int32_t id) { return id > 0 ? stf1(static_cast<std::uint32_t>(id)) : std::string(); };
    h.speech = [](std::int32_t id, const std::string& t, float secs, std::uint32_t rgb) { speech_text(actor_of_id(id), t, secs, rgb); };
    h.float_text = [](std::int32_t id, const std::string& t, std::uint32_t rgb) {
        const LiveActor* L = actor(actor_of_id(id)); if (!L) return;
        const float head[3] = {L->a.pos[0], L->a.pos[1] + std::max(L->a.height, 3.f) + 0.5f, L->a.pos[2]};
        world_text(t, head, static_cast<std::uint8_t>(rgb >> 16), static_cast<std::uint8_t>(rgb >> 8), static_cast<std::uint8_t>(rgb));
    };
    h.message = [](const std::string& t) { say(t, 3.5); log_colored(t, script_message_color(t)); };
    h.play_anim = [](std::int32_t id, std::int32_t anim, std::int32_t dir) {
        return script_play_anim(id, anim, dir);
    };
    h.door = [](std::int32_t id, bool open) { if (LiveActor* L = actor(actor_of_id(id)); L && L->a.door && L->a.door_open != open) toggle_door(*L); };
    h.door_open = [](std::int32_t id) { const LiveActor* L = actor(actor_of_id(id)); return L && L->a.door && L->a.door_open; };
    h.start_dialogue = [](std::int32_t npc) { if (!A.dlg_open && npc >= kEntBase && npc < kPlayerId) open_dialog(npc - kEntBase); };
    h.in_dialogue = []() { return A.dlg_open; };
    h.sound = [](std::int32_t id, const std::string& file) -> int {      // v23: preset .psf ou .wav, no ponto de quem recebe; laco se for preset
        if (file.empty()) return 0;
        const bool psf = lower_ascii(file).find(".psf") != std::string::npos;
        float p[3];
        const float* pp = nullptr;
        if (const LiveActor* L = actor(actor_of_id(id))) { p[0] = L->a.pos[0]; p[1] = L->a.pos[1]; p[2] = L->a.pos[2]; pp = p; }
        const int sid = A.sounds.add(psf ? file : strip_sound_ext(file), pp, psf, SoundScape::SFX, "script");
        ++A.at_script_sounds;
        LOGF("script: AttachSound(%d, %s) -> %d", id, file.c_str(), sid);
        return sid;
    };
    h.remove_sound = [](std::int32_t sid) { A.sounds.remove(sid); LOGF("script: RemoveSound(%d)", sid); };
    h.map_sound = [](const std::string& name, bool on) { const int n = A.sounds.set_active(name, on); LOGF("script: som do mapa %s %s%s", name.c_str(), on ? "ligado" : "desligado", n ? "" : " (NAO achado)"); };
    h.map_effect = [](const std::string& name, bool on) { const int n = A.vfx.set_active(name, on); LOGF("script: efeito do mapa %s %s%s", name.c_str(), on ? "ligado" : "desligado", n ? "" : " (NAO achado)"); };
    h.attach_veg = [](std::int32_t id, const std::string& veg) {
        float p[3] = {A.cam.tx, A.cam.ty, A.cam.tz}, yaw = 0;
        if (const LiveActor* L = actor(actor_of_id(id))) { p[0] = L->a.pos[0]; p[1] = L->a.pos[1]; p[2] = L->a.pos[2]; yaw = L->a.yaw; }
        const int fx = A.vfx.start(veg, p[0], p[1], p[2], yaw, true, "ent" + std::to_string(id) + ":" + lower_ascii(veg));
        LOGF("script: AttachVEG(%d, %s) -> %d%s", id, veg.c_str(), fx, fx ? "" : " (a demo nao tem este efeito)");
        return fx;
    };
    h.remove_veg = [](std::int32_t fx) {
        const std::string tag = A.vfx.tag_of(fx);
        A.vfx.stop(fx);
        LOGF("script: RemoveVEG(%d) %s", fx, tag.c_str());
        // v23.2: o conserto do Eyebot: o proprio script tira o efeito e depois pede A_PlayAnim(475 = _ProneB_1H_to_Com) para levantar
        // (antes o F3VB levantava ele aqui, por adivinhacao; agora vem do script, pela tabela de ids do F3.exe)
        if (tag.rfind("ent", 0) == 0 && tag.find("broken") != std::string::npos)
            if (LiveActor* L = actor(actor_of_id(std::atoi(tag.c_str() + 3))); L && L->a.malfunction) { L->a.malfunction = false; L->a.play(AN_IDLE, static_cast<float>(A.t), true); }
    };
    h.veg_id = [](std::int32_t id, const std::string& veg) { return A.vfx.find("ent" + std::to_string(id) + ":" + lower_ascii(veg)); };
    h.set_model = [](std::int32_t id, const std::string& model) {          // v23.2: SetModel (o barril vira DS_Street_Props{34}Busted_Barrel)
        const int ai = actor_of_id(id);
        LiveActor* L = actor(ai);
        if (!L || L->a.entity < 0) return;
        const MapEntity& me = A.game_map.map().entities[static_cast<std::size_t>(L->a.entity)];
        ActorBuildOptions o; o.model_override = model;
        Actor na; std::string err;
        if (!build_actor(A.vfs, me, na, err, o)) { LOGF("script: SetModel(%d, %s) falhou: %s", id, model.c_str(), err.c_str()); return; }
        actor_gl_release(L->g);
        const float pos[3] = {L->a.pos[0], L->a.pos[1], L->a.pos[2]}, yaw = L->a.yaw;
        const int ent = L->a.entity; L->a = std::move(na); L->a.entity = ent;
        std::memcpy(L->a.pos, pos, sizeof pos); L->a.yaw = yaw;
        actor_gl_upload(L->a, L->g, A.aniso);
        L->a.animate(static_cast<float>(A.t));
        LOGF("script: SetModel(%d, %s): modelo trocado", id, model.c_str());
    };
    h.active_changed = [](std::int32_t id, bool on) {
        if (LiveActor* L = actor(actor_of_id(id))) { L->hidden = !on; if (!on) { L->path.clear(); L->target = -1; } LOGF("script: %s %s", L->name.c_str(), on ? "aparece" : "some (DeactivateEntity)"); }
    };
    h.skill = [](std::int32_t id, int sk) { if (id == kPlayerId && sk >= 0 && sk < 18) if (const Character* nc = net_acting()) return vb::skill_check(*nc, sk, world_hour(), vb_opt()); return id == kPlayerId && sk >= 0 && sk < 18 ? skill_now(sk) : 50; };      // v24.3: Night Person e a dificuldade valem nos testes dos scripts
    h.under_fog = [](float x, float z) { return setting("FogOfWar", 1.f) > 0.5f && fow_visibility(x, z) <= setting("FogFloor", 0.4f) + 0.05f; };
    h.log = [](const std::string& l) { LOGF("%s", l.c_str()); };
    h.has_item = [](std::int32_t id, const std::string& item) {
        if (id != kPlayerId || item.empty()) return false; if (A.net_actor >= 0) return net_has_item(item, false);
        const std::string w = lower_ascii(item);
        for (const auto& it : A.inv) if (lower_ascii(it.file).find(w) != std::string::npos || lower_ascii(it.name).find(w) != std::string::npos || item_matches(it.file, item)) return true;
        return false;
    };
    h.item_equipped = [](std::int32_t id, const std::string& item) {   // v23.5: IsItemEquipped do Player.amx: maos, cabeca e corpo
        if (id != kPlayerId || item.empty()) return false; if (A.net_actor >= 0) return net_has_item(item, true);
        bool ok = false;
        for (int k = 0; k < 4; ++k) if (A.equip[k] >= 0 && A.equip[k] < static_cast<int>(A.inv.size()) && item_matches(A.inv[static_cast<std::size_t>(A.equip[k])].file, item)) ok = true;
        if (std::getenv("F3VB_VAULTTEST")) LOGF("script: IsItemEquipped(%s) = %d (maos: %s / %s)", item.c_str(), ok ? 1 : 0, A.equip[EQ_HAND1] >= 0 ? A.inv[static_cast<std::size_t>(A.equip[EQ_HAND1])].file.c_str() : "-", A.equip[EQ_HAND2] >= 0 ? A.inv[static_cast<std::size_t>(A.equip[EQ_HAND2])].file.c_str() : "-");
        return ok;
    };
    if (A.world.globals.empty()) {                                                  // jogo novo: padroes do Scripts/globals.ini (as globais passam de um mapa a outro)
        std::vector<std::uint8_t> gi;
        if (A.vfs.read("globals", RT_INI, gi)) A.world.load_globals(std::string(gi.begin(), gi.end()));
        if (A.vfs.read("locals", RT_INI, gi)) A.world.load_globals(std::string(gi.begin(), gi.end()));
    }
    A.world.load(m, m.name, protos, [](const std::string& stem, std::vector<std::uint8_t>& out) { return A.vfs.read(stem, RT_AMX, out); });
    if (W::Ent* pc = A.world.find(kPlayerId)) for (int k = 0; k < 7; ++k) pc->special[k] = A.pc.special[static_cast<std::size_t>(k)];
    int nscr = 0, ncrt = 0;
    for (auto& L : A.game_actors) {
        if (L->a.entity < 0) continue;
        const W::Ent* e = A.world.by_map(L->a.entity);
        L->scripted = e && e->si && L->creature;
        if (L->scripted) ++ncrt;
    }
    for (const auto& e : A.world.ents()) if (e->si) ++nscr;
    A.world.frozen = false; A.world.start(); net_wrap_world(); h.missed = [](std::int32_t a, std::int32_t t) { net_missed(a, t); };
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) { LiveActor& L = *A.game_actors[i]; if (L.creature && L.a.entity >= 0) L.hostile = A.world.enemies(id_of_actor(static_cast<int>(i)), kPlayerId); }
    int lk = 0; for (const auto& e : A.world.ents()) if (e->locked) ++lk;
    LOGF("mundo dos scripts: %d scripts (mapa, %d criaturas, portas, consoles, zonas) | %zu globais | %d portas trancadas | OnCreate: %d erros da VM", nscr, ncrt, A.world.globals.size(), lk, A.world.vm_errors);
}
// "usar" uma entidade com script que nao e porta animada (console da Mesa, computador, gerador): roda o OnOpen dela
bool use_scripted_entity(int ent) {
    if (LiveActor* Pl = player_actor(); Pl && A.net_actor < 0 && Pl->a.has(AN_USE)) Pl->a.play(AN_USE, static_cast<float>(A.t), false); if (net_use(1, ent)) return true;   // v23: mexe no objeto (Def_Una_Use_01)
    const std::int32_t id = kEntBase + ent;
    if (!A.world.has_public(id, "OnOpen")) return false;
    std::int32_t r = 0;
    A.world.call(id, "OnOpen", {kPlayerId}, r);
    LOGF("usar: OnOpen da entidade %d -> %d", ent, r);
    return true;
}
// Security numa porta trancada (botao Use Skill): precisa do Security Kit no inventario (texto 671), rola a pericia (texto 672 = abriu)
void use_security_on(int ent) {
    if (net_use(2, ent)) return;                                 // v24.3 rede
    // v22.2: entidades com GetUsableSkills (portas, gerador, computadores...): o proprio script diz as pericias e faz o teste (como o open-vanburen)
    {
        const std::int32_t id = kEntBase + ent;
        const auto opts = A.world.usable_skills(id);
        if (!opts.empty()) {
            auto has_kit = [](const char* key) { if (A.net_actor >= 0) return net_has_item(key, false); for (const auto& it : A.inv) if (it.file.find(key) != std::string::npos) return true; return false; };
            // v23.1: so as entradas "Pericia - Acao" sao pericias (o Eyebot devolve tambem um texto solto, "Single Player"); Security com o kit
            // primeiro, depois a primeira de verdade. A demo nao tem caixa de ferramentas: Mechanics nao pede item (era hipotese nossa e
            // impedia consertar o Eyebot e o gerador).
            const auto* pick = &opts[0];
            for (const auto& o : opts) if (o.label.find(" - ") != std::string::npos) { pick = &o; break; }
            for (const auto& o : opts) if (o.label.rfind("Security", 0) == 0 && has_kit("Security_Kit")) { pick = &o; break; }
            const std::string sk = pick->label.substr(0, pick->label.find(" - "));
            { std::string all; for (const auto& o2 : opts) all += (all.empty() ? "" : ", ") + o2.label + " [" + std::to_string(o2.skill) + "/" + std::to_string(o2.strref) + "]";
              LOGF("pericia: entidade %d, %zu opcoes no script (%s); usando '%s'", ent, opts.size(), all.c_str(), pick->label.c_str()); }
            // v23.5: com o Player.amx ligado, quem confere o kit (na MAO) e o script do jogador, como no original; sem ele, o teste antigo
            if (!A.world.player_has_script() && sk == "Security" && !has_kit("Security_Kit")) { const std::string t = stf1(671); say(t, 3.5); log_colored(t, 2); return; }
            A.world.use_skill(id, pick->skill);
            return;
        }
    }
    bool kit = A.net_actor >= 0 && net_has_item("Security_Kit", false);
    if (A.net_actor < 0) for (const auto& it : A.inv) if (it.file.find("Security_Kit") != std::string::npos) kit = true;
    if (!A.world.locked(kEntBase + ent)) { say(tr("Não está trancada.")); return; }
    if (!kit) { const std::string t = stf1(671); say(t, 3.5); log_colored(t, 2); return; }
    const int chance = std::clamp(skill_now(11) + 30, 5, 95);   // HIPOTESE: Security 15 + 30
    if (rnd(1, 100) <= chance) { A.world.set_locked(kEntBase + ent, false); const std::string t = stf1(672); say(t, 3.5); log_colored(t, 0); A.audio.sfx("Toggle"); LOGF("pericia Security: destrancou a entidade %d (chance %d%%)", ent, chance); }
    else { say(tr("Você não conseguiu destrancar."), 2.5); LOGF("pericia Security: falhou (chance %d%%)", chance); }
}

// v22: portas (.DOR com clipe de abrir). Clique na porta: o jogador vai ate ela e ela abre/fecha (som SlidingDoorOpen/Close da demo).
// HIPOTESE: o original trava algumas portas por script (open-vanburen: "door usability by script"); aqui todas abrem.
int door_at_mouse() {
    int best = -1; float bd = 1e30f;
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) {
        const LiveActor& L = *A.game_actors[i];
        if (!L.a.door || L.hidden) continue;
        // v22.1: portas com script se usam pelo script. v23.5: as SEM script tambem abrem no clique, se tiverem o clipe de abrir
        // (conferido no original no Wine: a porta do elevador do Vault, sem .amx, abre). A grande do Junktown abre pelo console: ela
        // tem script (o OnOpen recusa).
        const bool scripted = A.world.by_map(L.a.entity) && A.world.by_map(L.a.entity)->si;
        if (!scripted && !L.a.has(AN_OPEN)) continue;
        float d;
        if ((cursor_on_model_box(L, d) || cursor_on_body(L.a.pos, std::clamp(L.a.height, 3.f, 14.f), d)) && d < bd) { bd = d; best = static_cast<int>(i); }   // v23.5: caixa da porta
    }
    return best;
}
// v23.3 (sobra do v23.2): porta FECHADA bloqueia o caminho. A grade .col do mapa nao tem as portas (elas mudam no jogo); cada porta
// fechada vira um retangulo do proprio modelo (caixa da pose de bind, girada e escalada como no desenho) no Ground (walkable/A*).
// Aberta, libera. Quem ja esta dentro do retangulo consegue sair (regra do walkable).
// v23.5: a caixa da porta pela POSE (malha com pele, no quadro atual). As portas Door01 do Vault tem a malha na pose de bind quase
// num ponto (caixa ~0): a porta fechada nao bloqueava e o clique so pegava a coluna da origem. Feito uma vez, com a porta fechada.
void door_posed_box(LiveActor& L) {
    if (L.box_posed || L.a.parts.empty()) return;
    Actor& a = L.a;
    const Scene& sc = a.parts[0].scene;
    float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    std::vector<float> pos, nrm;
    for (std::size_t i = 0; i < sc.meshes.size(); ++i) {
        sc.skin(static_cast<int>(i), pos, nrm);
        for (std::size_t v = 0; v + 2 < pos.size(); v += 3) for (int c = 0; c < 3; ++c) { mn[c] = std::min(mn[c], pos[v + static_cast<std::size_t>(c)]); mx[c] = std::max(mx[c], pos[v + static_cast<std::size_t>(c)]); }
    }
    if (mn[0] > mx[0]) return;
    { static int nj = 0; if (std::getenv("F3VB_DOORDEBUG") && nj++ < 1) {
        for (std::size_t j = 0; j < sc.joints.size(); ++j) { const auto& J = sc.joints[j]; const auto& W = sc.joint_world[j]; LOGF("porta junta %zu %s pai %d t %.3f %.3f %.3f s %.3f %.3f %.3f | mundo diag %.3f %.3f %.3f t %.3f %.3f %.3f | ibm diag %.3f %.3f %.3f t %.3f %.3f %.3f", j, J.name.c_str(), J.parent, J.t[0], J.t[1], J.t[2], J.s[0], J.s[1], J.s[2], W.m[0], W.m[5], W.m[10], W.m[12], W.m[13], W.m[14], J.ibm[0], J.ibm[5], J.ibm[10], J.ibm[12], J.ibm[13], J.ibm[14]); }
        for (const auto& me : sc.meshes) { const Material* mt = me.material >= 0 && static_cast<std::size_t>(me.material) < sc.materials.size() ? &sc.materials[static_cast<std::size_t>(me.material)] : nullptr;
            LOGF("porta malha %s skin %d nv %u idx %zu ossos %zu | material %s shader '%s' alfa %d cor %.2f %.2f %.2f %.2f tex %d (%zu texturas)", me.name.c_str(), me.has_skin ? 1 : 0, me.nv(), me.idx.size(), me.bones.size(),
                 mt ? mt->name.c_str() : "-", mt ? mt->shader.c_str() : "", mt ? mt->alpha_mode : -1, mt ? mt->color[0] : 0.f, mt ? mt->color[1] : 0.f, mt ? mt->color[2] : 0.f, mt ? mt->color[3] : 0.f, mt ? mt->texture : -1, sc.textures.size()); }
    } }
    { static int nd = 0; if (std::getenv("F3VB_DOORDEBUG") && nd++ < 3) LOGF("porta %s: pose %.3f..%.3f x %.3f..%.3f x %.3f..%.3f | %zu juntas, %zu skin, %zu malhas", a.model.c_str(), mn[0], mx[0], mn[1], mx[1], mn[2], mx[2], sc.joints.size(), sc.joint_skin.size(), sc.meshes.size()); }
    const float old = (a.bmax[0] - a.bmin[0]) * (a.bmax[1] - a.bmin[1]) + (a.bmax[2] - a.bmin[2]) * (a.bmax[1] - a.bmin[1]);
    const float neu = (mx[0] - mn[0]) * (mx[1] - mn[1]) + (mx[2] - mn[2]) * (mx[1] - mn[1]);
    if (neu > old * 1.5f) {
        LOGF("porta %s: caixa pela pose %.2f..%.2f x %.2f..%.2f x %.2f..%.2f (a do bind era %.2f..%.2f x %.2f..%.2f)", a.model.c_str(), mn[0], mx[0], mn[1], mx[1], mn[2], mx[2], a.bmin[0], a.bmax[0], a.bmin[1], a.bmax[1]);
        for (int c = 0; c < 3; ++c) { a.bmin[c] = mn[c]; a.bmax[c] = mx[c]; }
        L.box_posed = true;
    }
}
void update_door_blockers() {
    for (auto& L : A.game_actors) if (L->a.door && !L->a.door_open) door_posed_box(*L);
    std::vector<Ground::Blocker> v;
    for (const auto& L : A.game_actors) {
        if (!L->a.door || L->a.door_open || L->hidden) continue;
        const Actor& a = L->a;
        if (a.bmax[0] - a.bmin[0] <= 0.f || a.bmax[2] - a.bmin[2] <= 0.f) continue;
        Ground::Blocker b{a.pos[0], a.pos[2], std::cos(a.yaw), std::sin(a.yaw), a.scale, a.bmin[0], a.bmax[0], a.bmin[2], a.bmax[2]};
        v.push_back(b);
    }
    A.ground.set_blockers(std::move(v));
}
void toggle_door(LiveActor& D) {
    const float now = static_cast<float>(A.t);
    const bool open = !D.a.door_open;
    const float len = D.a.anim_length(AN_OPEN);
    float el = now - D.a.anim_start; if (el > len || el < 0) el = len;   // no meio do movimento: inverte de onde esta
    D.a.play(AN_OPEN, now - (len - el), false);
    D.a.anim_reverse = D.a.door_closed_at_end ? open : !open;       // v23.2: a porta da mesa abre tocando o clipe ao contrario
    D.a.door_open = open;
    update_door_blockers();
    // v23: porta com preset proprio (<modelo>_Open.psf: DS_Mesa_VEntrance_Open, a porta grande do Vault na mesa) toca ele;
    // HIPOTESE pelo nome (nenhum prototipo cita o preset; deve vir de uma marca da animacao). As outras: o som de porta deslizante.
    const std::string own = D.a.model + (open ? "_Open" : "_Close");
    if (A.sounds.preset(own)) sound_at(own + ".psf", D.a.pos);
    else sound_at(open ? "SlidingDoorOpen" : "SlidingDoorClose", D.a.pos);
    LOGF("porta: %s %s (%s)", D.a.model.c_str(), open ? "abrindo" : "fechando", D.a.clip_names[AN_OPEN].c_str());
}
void door_act(LiveActor& D0);
void update_pending_door() {
    LiveActor* P = actor(A.player);
    LiveActor* D = actor(A.pending_door);
    if (!P || !D) { A.pending_door = -1; return; }
    if (std::hypot(P->a.pos[0] - D->a.pos[0], P->a.pos[2] - D->a.pos[2]) < 14.f) {
        P->path.clear(); A.pending_door = -1;
        const int ent = D->a.entity;
        if (A.skill_mode) { A.skill_mode = false; use_security_on(ent); return; }
        if (net_use(3, ent)) return;
        door_act(*D);
    }
    else if (P->path.empty()) A.pending_door = -1;   // nao chegou
}
void door_act(LiveActor& D0) {
    LiveActor* D = &D0; const int ent = D->a.entity;
    {
        // v22.1: a porta abre pelo script dela (OnOpen/OnClose). O OnOpen da porta trancada mostra "The door is locked." (texto 670)
        // v22.2: OnOpen/OnClose devolvem 1 = pode, 0 = recusa (a porta trancada mostra "The door is locked." pelo proprio script)
        const char* fn = D->a.door_open ? "OnClose" : "OnOpen";
        const std::int32_t id = f3v::wrt::kEntBase + ent;
        std::int32_t r = 1;
        const bool has = A.world.has_public(id, fn);
        if (has) A.world.call(id, fn, {f3v::wrt::kPlayerId}, r);
        if (A.world.locked(id) && !D->a.door_open) { if (!has) { const std::string t = stf1(670); say(t, 3.0); log_colored(t, 2); } return; }
        if (has && r == 0) return;
        toggle_door(*D);
    }
}

// v22.4: modo de ataque na camera isometrica do PC: W A S D movem o jogador e o clique so ataca. No Android (toque) e na primeira
// pessoa o modo de ataque continua como antes (tocar no chao anda).
bool iso_combat() {
#ifdef __ANDROID__
    return false;
#else
    return A.attack_mode && !A.fp && A.mode == Mode::Game;
#endif
}

// ------------------------------------------------------------------------------------------------ v23: menu de contexto
// O original abre uma caixinha no clique direito com as acoes possiveis no alvo (prints: porta = Look/Open/Close/Skill/Cancel; corpo =
// Look/Inv/Skill/Cancel). Textos do English.stf: 154 Talk, 155 Look, 156 Inv, 157 Skill, 158 Cancel, 990 Open, 991 Close.
enum { CM_TALK = 1, CM_LOOK, CM_INV, CM_SKILL, CM_CANCEL, CM_OPEN, CM_CLOSE, CM_USE };
std::string entity_description(int ent);
std::string entity_name(int ent);
void context_menu_open() {
    A.cm_open = false; A.cm_items.clear();
    if (A.esc_open || A.msg_open || A.dlg_open || A.cont_open || A.panel != 0) return;
    if (const LiveActor* P = actor(A.player); !P || P->dead) return;
    const int ai = A.force_hover >= 0 ? A.force_hover : actor_at_mouse();
    int ent = -1;
    LiveActor* T = actor(ai);
    if (T) ent = T->a.entity;
    else {
        const int di = door_at_mouse();
        if (LiveActor* D = actor(di)) { T = D; ent = D->a.entity; }
        else ent = entity_at_mouse();
    }
    if (!T && ent < 0) return;
    auto add = [&](int stf, int id) { A.cm_items.push_back({stf1(stf), id}); };
    const std::string kind = ent >= 0 ? A.game_map.map().entities[static_cast<std::size_t>(ent)].kind : std::string();
    if (T && T->creature && !T->dead) {
        if (ent >= 0 && entity_has_dialogue(ent) && !T->hostile) add(154, CM_TALK);
        add(155, CM_LOOK); add(157, CM_SKILL);
    } else if (T && T->creature && T->dead) { add(155, CM_LOOK); add(156, CM_INV); add(157, CM_SKILL); }
    else if ((T && T->a.door) || kind == "DOR") {
        add(155, CM_LOOK);
        if (T && T->a.door) add(T->a.door_open ? 991 : 990, T->a.door_open ? CM_CLOSE : CM_OPEN);
        add(157, CM_SKILL);
    } else if (kind == "CON") { add(155, CM_LOOK); add(990, CM_OPEN); add(157, CM_SKILL); }
    else { add(155, CM_LOOK); if (ent >= 0 && !A.game_map.map().entities[static_cast<std::size_t>(ent)].script.empty()) A.cm_items.push_back({"Use", CM_USE}); add(157, CM_SKILL); }
    add(158, CM_CANCEL);
    A.cm_actor = T ? static_cast<int>(T - actor(0)) : -1;
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) if (A.game_actors[i].get() == T) A.cm_actor = static_cast<int>(i);
    A.cm_ent = ent;
    A.gl->to_virtual(A.mx, A.my, A.cm_x, A.cm_y);
    if (A.force_hover >= 0) { A.cm_x = 600; A.cm_y = 300; }
    A.cm_open = true; A.cm_hover = -1;
    A.audio.sfx("f3_button_down_01");
    LOGF("menu de contexto: %s (%zu acoes)", T ? T->name.c_str() : (ent >= 0 ? A.game_map.map().entities[static_cast<std::size_t>(ent)].prototype.c_str() : "?"), A.cm_items.size());
}
struct CmGeom { float x0, y0, x1, y1, row, pad; };
CmGeom cm_geom() {
    CmGeom g; g.row = 20.f; g.pad = 8.f;
    float w = 70.f;
    for (const auto& it : A.cm_items) w = std::max(w, A.gl->text_width("Gothic 821 Condensed BT", font_px(14), it.first) + 2.f * g.pad + 10.f);
    g.x0 = A.cm_x + 6.f; g.y0 = A.cm_y + 4.f;
    g.x1 = g.x0 + w; g.y1 = g.y0 + g.pad * 2.f + g.row * static_cast<float>(A.cm_items.size());
    if (g.y1 > 760.f) { const float d = g.y1 - 760.f; g.y0 -= d; g.y1 -= d; }
    return g;
}
int cm_row_at(float vx, float vy) {
    const CmGeom g = cm_geom();
    if (vx < g.x0 || vx >= g.x1 || vy < g.y0 + g.pad || vy >= g.y1 - g.pad) return -1;
    const int r = static_cast<int>((vy - g.y0 - g.pad) / g.row);
    return r >= 0 && r < static_cast<int>(A.cm_items.size()) ? r : -1;
}
void draw_context_menu() {
    if (!A.cm_open) return;
    const CmGeom g = cm_geom();
    A.cm_hover = cm_row_at(A.vx, A.vy);
    // v23.3: como no original (conferido no Wine, clique direito no Cpl. Armstrong): caixa PRETA com borda cinza fina e texto branco;
    // ate o v23.2 era a pele quickslot.ini (moldura de 9 pedacos) com texto amarelo, que o original nao usa aqui
    A.gl->rect(g.x0, g.y0, g.x1, g.y1, 0.f, 0.f, 0.f, 0.92f);
    const float bw = 1.5f;
    A.gl->rect(g.x0, g.y0, g.x1, g.y0 + bw, 0.42f, 0.40f, 0.34f, 1.f); A.gl->rect(g.x0, g.y1 - bw, g.x1, g.y1, 0.42f, 0.40f, 0.34f, 1.f);
    A.gl->rect(g.x0, g.y0, g.x0 + bw, g.y1, 0.42f, 0.40f, 0.34f, 1.f); A.gl->rect(g.x1 - bw, g.y0, g.x1, g.y1, 0.42f, 0.40f, 0.34f, 1.f);
    for (std::size_t i = 0; i < A.cm_items.size(); ++i) {
        const float y = g.y0 + g.pad + g.row * static_cast<float>(i);
        const bool hot = static_cast<int>(i) == A.cm_hover;
        const std::uint8_t col[4] = {static_cast<std::uint8_t>(hot ? 255 : 235), static_cast<std::uint8_t>(hot ? 255 : 235), static_cast<std::uint8_t>(hot ? 0 : 235), 255};
        A.gl->text("Gothic 821 Condensed BT", font_px(14), g.x0 + g.pad + 4.f, y + 3.f, A.cm_items[i].first, col, 0);
    }
}
// devolve true se o clique foi do menu (aberto: qualquer clique fecha; numa linha: faz a acao)
bool context_menu_click() {
    if (!A.cm_open) return false;
    const int r = cm_row_at(A.vx, A.vy);
    A.cm_open = false;
    if (r < 0) return true;
    const int act = A.cm_items[static_cast<std::size_t>(r)].second;
    LiveActor* P = actor(A.player);
    LiveActor* T = actor(A.cm_actor);
    const int ent = A.cm_ent;
    A.audio.sfx("f3_button_down_01");
    LOGF("menu de contexto: %s", A.cm_items[static_cast<std::size_t>(r)].first.c_str());
    switch (act) {
        case CM_TALK: if (ent >= 0) open_dialog(ent); break;
        case CM_LOOK: {
            const std::string d0 = entity_description(ent);
            const std::string d = d0.empty() ? (lang_pt() ? "Voce nao ve nada de especial." : "You see nothing special.") : d0;
            // v23.4: como no original (print do autor, computador do Vault): a descricao aparece numa tarja escura EM CIMA do objeto
            // ("These multi-monitor computer stations are useful for..."), nao no registro. Sem modelo 3D: no registro, como antes.
            if (A.cm_actor >= 0 && T) speech_text(A.cm_actor, d, std::clamp(2.5f + static_cast<float>(d.size()) * 0.05f, 4.f, 10.f), 0xffffff);
            else log_colored(d, 0);
            LOGF("olhar: %s", d.c_str());
            if (P && T && T != P) P->a.yaw = std::atan2(T->a.pos[0] - P->a.pos[0], T->a.pos[2] - P->a.pos[2]);
            break;
        }
        case CM_INV: if (P && ent >= 0) { P->target = -1; A.pending_loot = ent; if (T && dist2d(*P, *T) >= 6.f) go_to(*P, T->a.pos[0], T->a.pos[2]); } break;
        case CM_OPEN: case CM_CLOSE:
            if (T && T->a.door && P) { P->target = -1; A.pending_door = A.cm_actor; if (std::hypot(P->a.pos[0] - T->a.pos[0], P->a.pos[2] - T->a.pos[2]) >= 14.f) go_to(*P, T->a.pos[0], T->a.pos[2]); update_pending_door(); }
            else if (P && ent >= 0) { const auto& e = A.game_map.map().entities[static_cast<std::size_t>(ent)]; P->target = -1; A.pending_loot = ent; if (std::hypot(P->a.pos[0] - e.pos[0], P->a.pos[2] - e.pos[2]) >= 10.f) go_to(*P, e.pos[0], e.pos[2]); }
            break;
        case CM_USE: if (P && ent >= 0) { const auto& e = A.game_map.map().entities[static_cast<std::size_t>(ent)]; P->target = -1; A.pending_use = ent; if (std::hypot(P->a.pos[0] - e.pos[0], P->a.pos[2] - e.pos[2]) >= 10.f) go_to(*P, e.pos[0], e.pos[2]); } break;
        case CM_SKILL:
            if (P && ent >= 0) {
                const auto& e = A.game_map.map().entities[static_cast<std::size_t>(ent)];
                if (e.kind == "DOR" || e.kind == "USE" || e.kind == "CON") {
                    A.skill_mode = true; P->target = -1; A.pending_use = ent;
                    if (std::hypot(P->a.pos[0] - e.pos[0], P->a.pos[2] - e.pos[2]) >= 10.f) go_to(*P, e.pos[0], e.pos[2]);
                } else if (T && T->creature && !T->dead) {      // v24.3: Medic (com o kit na mao) ou Steal; robo e quem tem GetUsableSkills passam pelo script
                    if (!A.world.usable_skills(kEntBase + ent).empty()) { A.skill_mode = true; P->target = -1; A.pending_use = ent; if (dist2d(*P, *T) >= 10.f) go_to(*P, T->a.pos[0], T->a.pos[2]); }
                    else if (dist2d(*P, *T) > 9.f) { P->target = -1; go_to(*P, T->a.pos[0], T->a.pos[2]); A.pending_person = A.cm_actor; } else if (kit_in_hand("First_Aid_Kit")) use_medic(*T, false); else use_steal(*T, ent);
                } else say(tr("Nenhuma perícia serve aqui."), 2.0);
            }
            break;
        default: break;
    }
    return true;
}
// v23.4: nome do prototipo (texto do .stf), guardado por entidade (o desenho pede todo quadro)
// v23.5: nome de item dos scripts ("KitsTool_Kit.ITM": pasta + arquivo colados) x o arquivo do item no inventario: compara so letras e
// numeros, sem a extensao, e aceita quando um termina com o outro
bool item_matches(const std::string& file, const std::string& want) {
    auto norm = [](std::string x) {
        x = lower_ascii(x);
        const std::size_t d = x.rfind('.'); if (d != std::string::npos && x.size() - d <= 4) x.resize(d);
        const std::size_t sl = x.find_last_of("/\\"); if (sl != std::string::npos) x = x.substr(sl + 1);
        std::string o; for (char c : x) if (std::isalnum(static_cast<unsigned char>(c))) o += c; return o;
    };
    const std::string a = norm(file), b = norm(want);
    if (a.empty() || b.empty()) return false;
    auto ends = [](const std::string& s, const std::string& t) { return s.size() >= t.size() && s.compare(s.size() - t.size(), t.size(), t) == 0; };
    return ends(a, b) || ends(b, a);
}
std::string entity_name(int ent) {
    static std::map<std::string, std::string> cache;
    if (ent < 0 || ent >= static_cast<int>(A.game_map.map().entities.size())) return {};
    const MapEntity& e = A.game_map.map().entities[static_cast<std::size_t>(ent)];
    auto it = cache.find(e.prototype);
    if (it != cache.end()) return it->second;
    Prototype P;
    std::string n;
    if (read_prototype(A.vfs, e.prototype, P) && P.name_id) n = stf1(P.name_id);
    if (!has_letter(n)) n.clear();
    cache[e.prototype] = n;
    return n;
}
std::string entity_description(int ent) {
    if (ent < 0) return {};
    const MapEntity& e = A.game_map.map().entities[static_cast<std::size_t>(ent)];
    Prototype P;
    if (!read_prototype(A.vfs, e.prototype, P)) return {};
    if (P.desc_id) { std::string d = stf1(P.desc_id); if (has_letter(d)) return d; }
    return P.name_id ? stf1(P.name_id) : std::string();
}

void gameplay_click() {
    LiveActor* P = actor(A.player);
    if (!P || P->dead) return;
    if (A.world.player_scripted()) return;                                         // v22.2: um script esta movendo o jogador (console do Vault)
    const int ai = actor_at_mouse();
    LiveActor* T = actor(ai);
    if (T && T->dead && T->a.entity >= 0) {                                       // v22.2: corpo: vai ate ele e pega o que ele carregava (EEOV)
        P->target = -1; A.pending_loot = T->a.entity;
        if (dist2d(*P, *T) >= 6.f) go_to(*P, T->a.pos[0], T->a.pos[2]);
        LOGF("corpo: %s", T->name.c_str());
        return;
    }
    if (ai == A.player && T) {                                                    // v23.2: clicou em si mesmo (textos do F3.exe)
        log_line(A.attack_mode ? tr("Você pensa em atacar a si mesmo, mas desiste.") : tr("Você fala sozinho, mas ninguém responde."));
        return;
    }
    if (T && !T->dead && (A.attack_mode || T->hostile)) {                       // atacar
        log_line(tr("Ataque dirigido a uma entidade."));                         // v23.2: "Targeted attack on entity." (o print do original)
        P->target = ai; P->path.clear(); P->repath = 0;
        P->one_shot = iso_combat();                                                // v22.4: no modo de ataque do PC o clique so ataca (W A S D andam)
        LOGF("combate: jogador ataca %s", T->name.c_str());
        return;
    }
    if (T && T->a.entity >= 0 && entity_has_dialogue(T->a.entity) && !T->dead) { open_dialog(T->a.entity); return; }
    if (!T || T->dead) {                                                          // v23.3: monte de itens largados no chao
        if (const int pk = pile_at_mouse(); pk >= 0) {
            const App::Pile& pl = A.piles[static_cast<std::size_t>(pk)];
            P->target = -1; A.pending_pile = pk;
            if (std::hypot(P->a.pos[0] - pl.pos[0], P->a.pos[2] - pl.pos[2]) >= 4.f) go_to(*P, pl.pos[0], pl.pos[2]);
            return;
        }
    }
    if (!T || T->dead) {                                                          // v22.1: container (.CON) sob o mouse
        const int ei = entity_at_mouse();
        const MapData& m = A.game_map.map();
        const bool scripted_use = ei >= 0 && !m.entities[static_cast<std::size_t>(ei)].script.empty() &&
                                  (m.entities[static_cast<std::size_t>(ei)].kind == "USE" || (m.entities[static_cast<std::size_t>(ei)].kind == "DOR" && door_at_mouse() < 0 &&
                                   m.entities[static_cast<std::size_t>(ei)].prototype.find("Console") != std::string::npos));
        if (scripted_use) {                                                        // v22.1: console da Mesa, computador, gerador
            const auto& e = m.entities[static_cast<std::size_t>(ei)];
            P->target = -1; A.pending_use = ei;
            if (std::hypot(P->a.pos[0] - e.pos[0], P->a.pos[2] - e.pos[2]) >= 10.f) go_to(*P, e.pos[0], e.pos[2]);
            LOGF("usar: %s (%s, script %s)", e.prototype.c_str(), e.instance.c_str(), e.script.c_str());
            return;
        }
        if (ei >= 0 && m.entities[static_cast<std::size_t>(ei)].kind == "CON") {
            const auto& e = m.entities[static_cast<std::size_t>(ei)];
            P->target = -1; A.pending_loot = ei;
            if (std::hypot(P->a.pos[0] - e.pos[0], P->a.pos[2] - e.pos[2]) >= 10.f) go_to(*P, e.pos[0], e.pos[2]);
            LOGF("container: %s (%s)", e.prototype.c_str(), e.instance.c_str());
            return;
        }
    }
    if (!T || T->dead) {
        const int di = door_at_mouse();
        if (LiveActor* D = actor(di)) {
            P->target = -1;
            A.pending_door = di;
            if (std::hypot(P->a.pos[0] - D->a.pos[0], P->a.pos[2] - D->a.pos[2]) >= 14.f) go_to(*P, D->a.pos[0], D->a.pos[2]);
            update_pending_door();
            return;
        }
    }
    float o[3], d[3], hitp[3];
    if (!mouse_ray(o, d)) return;
    if (!A.ground.pick(o, d, hitp)) {                                              // v22.2: raio nao achou triangulo (buraco/borda): plano na altura do jogador
        if (std::fabs(d[1]) < 1e-4f) return;
        const float t = (P->a.pos[1] - o[1]) / d[1];
        if (t <= 0) return;
        hitp[0] = o[0] + d[0] * t; hitp[1] = P->a.pos[1]; hitp[2] = o[2] + d[2] * t;
    }
    if (iso_combat()) {                                                            // v22.4: modo de ataque: clique no chao nao anda; ataca quem estiver perto do ponto
        int best = -1; float bd = 4.f;
        for (std::size_t i = 0; i < A.game_actors.size(); ++i) {
            const LiveActor& L = *A.game_actors[i];
            if (static_cast<int>(i) == A.player || (!L.creature && !L.breakable) || L.dead || L.hidden) continue;
            const float dd = std::hypot(L.a.pos[0] - hitp[0], L.a.pos[2] - hitp[2]);
            if (dd < bd) { bd = dd; best = static_cast<int>(i); }
        }
        if (best >= 0) { log_line(tr("Ataque dirigido a uma entidade.")); P->target = best; P->path.clear(); P->one_shot = true; LOGF("combate: jogador ataca %s (clique perto)", A.game_actors[static_cast<std::size_t>(best)]->name.c_str()); }
        else { log_line(tr("Ataque dirigido ao chão.")); P->a.yaw = std::atan2(hitp[0] - P->a.pos[0], hitp[2] - P->a.pos[2]); }   // "Targeted attack on floor." e vira para onde clicou
        return;
    }
    P->target = -1; A.pending_door = -1; A.pending_loot = -1; A.pending_use = -1;
    go_to(*P, hitp[0], hitp[2]);
    if (P->path.empty()) { say("Não dá para chegar lá.", 1.5); LOGF("andar: sem caminho ate (%.1f, %.1f, %.1f)", hitp[0], hitp[1], hitp[2]); return; }
    A.mark_pos[0] = P->path[P->path.size() - 2]; A.mark_pos[2] = P->path.back(); A.mark_pos[1] = hitp[1];   // v22.2: X no chao onde o jogador vai parar
    { float gy; if (A.ground.height(A.mark_pos[0], A.mark_pos[2], hitp[1] + 2.f, gy)) A.mark_pos[1] = gy; }
    A.mark_t = A.t;
}

// sombra redonda sob cada personagem (o original tem sombra nos personagens; a demo pinta a do cenario no lightmap)
void draw_shadows() {
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-2.f, -2.f);
    glDisableClientState(GL_COLOR_ARRAY); glDisableClientState(GL_VERTEX_ARRAY); glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    for (const auto& Lp : A.game_actors) {
        const LiveActor& L = *Lp;
        if (!L.creature) continue;
        const float r = std::max(1.2f, L.a.height * 0.28f);
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(0, 0, 0, 0.45f);
        glVertex3f(L.a.pos[0], L.a.pos[1] + 0.05f, L.a.pos[2]);
        glColor4f(0, 0, 0, 0.f);
        for (int k = 0; k <= 20; ++k) {
            const float an = static_cast<float>(k) / 20.f * 2.f * kPi;
            float gx = L.a.pos[0] + std::cos(an) * r, gz = L.a.pos[2] + std::sin(an) * r, gy = L.a.pos[1];
            float hy; if (A.ground.height(gx, gz, L.a.pos[1] + 0.5f, hy)) gy = hy;
            glVertex3f(gx, gy + 0.05f, gz);
        }
        glEnd();
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glColor4f(1, 1, 1, 1);
}


// v22.1: pips de pontos de acao na barra (picAPIcon do Actionbar.int em 412,44: verde = disponivel, cinza = gasto)
void draw_ap_pips() {
    GuiScreen* ab = scr("Actionbar");
    GuiWidget* w = ab ? ab->find("picAPIcon") : nullptr;
    if (!w) return;
    ab->set_hidden("picAPIcon", true);
    const int n = std::clamp(static_cast<int>(A.ap_max + 0.5f), 1, 40), have = static_cast<int>(A.ap + 0.001f);
    const float x0 = static_cast<float>(w->rect.x0) + static_cast<float>(ab->offset_x), y0 = static_cast<float>(w->rect.y0) + static_cast<float>(ab->offset_y);
    const float pw = static_cast<float>(w->rect.x1 - w->rect.x0), ph = static_cast<float>(w->rect.y1 - w->rect.y0);
    for (int i = 0; i < n; ++i) {
        const float x = x0 + static_cast<float>(i) * (pw + 1.f);
        if (i < have) A.gl->rect(x, y0, x + pw, y0 + ph, 0.25f, 0.85f, 0.25f, 0.95f);
        else A.gl->rect(x, y0, x + pw, y0 + ph, 0.35f, 0.35f, 0.33f, 0.9f);
    }
}

// v22.1: o boneco do jogador no quadro winModel do inventario (o quadro ficava vazio)
void draw_inventory_selection() {      // moldura no item selecionado da mochila
    GuiScreen* s = scr("Inventory");
    if (!s || A.inv_sel < 0) return;
    const std::vector<int> bp = backpack();
    for (std::size_t k = 0; k < bp.size(); ++k) if (bp[k] == A.inv_sel) {
        const int r = static_cast<int>(k / 3) - A.inv_scroll, col = static_cast<int>(k % 3);
        if (r < 0 || r >= 6) return;
        char nm[32]; std::snprintf(nm, sizeof nm, "picSlot%02d%02dHighlight", r, col);
        if (GuiWidget* w = s->find(nm)) {
            const float x0 = static_cast<float>(w->rect.x0) + s->offset_x, y0 = static_cast<float>(w->rect.y0) + s->offset_y, x1 = static_cast<float>(w->rect.x1) + s->offset_x, y1 = static_cast<float>(w->rect.y1) + s->offset_y;
            A.gl->rect(x0, y0, x1, y0 + 2, 0.3f, 1.f, 0.3f, 1); A.gl->rect(x0, y1 - 2, x1, y1, 0.3f, 1.f, 0.3f, 1);
            A.gl->rect(x0, y0, x0 + 2, y1, 0.3f, 1.f, 0.3f, 1); A.gl->rect(x1 - 2, y0, x1, y1, 0.3f, 1.f, 0.3f, 1);
        }
    }
}

void draw_actor_in_widget(LiveActor* P, GuiScreen* s, const char* widget, bool head);
void draw_inventory_model() { draw_actor_in_widget(actor(A.player), scr("Inventory"), "winModel", false); }
// v22.1: boneco 3D de um ator dentro de um quadro da interface (inventario: corpo inteiro; dialogo: SpeakerModel, so a cabeca)
void draw_actor_in_widget(LiveActor* P, GuiScreen* s, const char* widget, bool head) {
    GuiWidget* w = s ? s->find(widget) : nullptr;
    if (!w || !P) return;
    const float sc = std::min(static_cast<float>(A.w) / 1024.f, static_cast<float>(A.h) / 768.f);
    const float ox = (static_cast<float>(A.w) - 1024.f * sc) * 0.5f, oy = (static_cast<float>(A.h) - 768.f * sc) * 0.5f;
    const float wx0 = static_cast<float>(w->rect.x0) + static_cast<float>(s->offset_x), wy0 = static_cast<float>(w->rect.y0) + static_cast<float>(s->offset_y);
    const int vx = static_cast<int>(ox + wx0 * sc), vh = static_cast<int>(static_cast<float>(w->rect.y1 - w->rect.y0) * sc);
    const int vy = static_cast<int>(static_cast<float>(A.h) - (oy + wy0 * sc)) - vh, vw = static_cast<int>(static_cast<float>(w->rect.x1 - w->rect.x0) * sc);
    Actor& a = P->a;
    glViewport(vx, vy, vw, vh);
    glEnable(GL_SCISSOR_TEST); glScissor(vx, vy, vw, vh);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    const float h = a.height > 1.f ? a.height : 6.f, fov = 35.f;
    const float frame_h = head ? h * 0.22f : h;                 // cabeca: o quarto de cima do corpo
    const float cy = head ? h * 0.80f : h * 0.5f;
    const float dist = (frame_h * 0.5f / 0.80f) / std::tan(fov * 0.5f * kPi / 180.f);
    // v22.4: no inventario o boneco do jogador gira devagar, como no original (a camera da a volta nele; a cabeca do dialogo fica parada)
    const float view_yaw = head ? a.yaw : a.yaw + static_cast<float>(std::fmod(A.t * 0.5, 2.0 * kPi));
    const float fx = std::sin(view_yaw), fz = std::cos(view_yaw);
    const float eye[3] = {a.pos[0] + fx * dist, a.pos[1] + cy + frame_h * 0.05f, a.pos[2] + fz * dist};
    const float tgt[3] = {a.pos[0], a.pos[1] + cy, a.pos[2]};
    const M4 Pm = perspective(fov, static_cast<float>(vw) / static_cast<float>(std::max(1, vh)), dist * 0.1f, dist * 4.f);
    const M4 V = look_at(eye, tgt);
    glMatrixMode(GL_PROJECTION); glLoadMatrixf(Pm.m);
    glMatrixMode(GL_MODELVIEW); glLoadMatrixf(V.m);
    glDisable(GL_FOG);
    actor_gl_draw(a, P->g, A.menu_light, false);
    actor_gl_draw(a, P->g, A.menu_light, true);
    glDisable(GL_SCISSOR_TEST); glDisable(GL_DEPTH_TEST);
    glViewport(0, 0, A.w, A.h);
}

// textos no mundo (2D, depois da interface): numeros de dano, nome sob o mouse, barra de vida dos feridos
void draw_world_texts() {
    auto at = [](const float p[3], float& vx, float& vy) {
        float sx, sy;
        if (!project(p, sx, sy)) return false;
        A.gl->to_virtual(static_cast<int>(sx), static_cast<int>(sy), vx, vy);
        return true;
    };
    for (const App::WorldText& w : A.world_texts) {
        const float age = static_cast<float>(A.t - w.t0);
        if (w.speech && opt_int("Subtitles", 1, 2) == 0) continue;
        if (w.speech) {                                                       // fala: acima da cabeca, quebrada em linhas de ~38 letras
            const LiveActor* L = actor(w.actor);
            if (!L || L->hidden) continue;
            const float p[3] = {L->a.pos[0], L->a.pos[1] + std::max(L->a.height, 3.f) + 2.5f, L->a.pos[2]};
            float vx, vy;
            if (!at(p, vx, vy)) continue;
            if (setting("FogOfWar", 1.f) > 0.5f && w.actor != A.player && fow_visibility(L->a.pos[0], L->a.pos[2]) <= setting("FogFloor", 0.4f) + 0.05f && setting("SpeechInFog", 1.f) < 0.5f) continue;
            std::vector<std::string> lines; std::string cur;
            std::size_t p0 = 0;
            const std::string txt = w.text;                                  // ja vem em cp1252 (stf1)
            while (p0 < txt.size()) { std::size_t q = txt.find(' ', p0); if (q == std::string::npos) q = txt.size(); const std::string word = txt.substr(p0, q - p0); if (!cur.empty() && cur.size() + 1 + word.size() > 38) { lines.push_back(cur); cur.clear(); } cur += (cur.empty() ? "" : " ") + word; p0 = q + 1; }
            if (!cur.empty()) lines.push_back(cur);
            const float fade = std::clamp((w.ttl - age) * 2.f, 0.f, 1.f);
            // v23.3: como no original (conferido no Wine, fala do Armstrong): texto branco alinhado a esquerda numa tarja cinza escura
            // translucida acima da cabeca (ate o v23.2: texto colorido com sombra, sem tarja)
            const std::uint8_t c[4] = {235, 235, 235, static_cast<std::uint8_t>(255.f * fade)};
            float bw = 0.f; for (const auto& ln : lines) bw = std::max(bw, A.gl->text_width("Arial", 15, ln));
            const float lh = 18.f, bx0 = vx - bw * 0.5f - 6.f, by0 = vy - lh * static_cast<float>(lines.size()) - 4.f;
            A.gl->rect(bx0, by0, bx0 + bw + 12.f, vy + 2.f, 0.24f, 0.22f, 0.18f, 0.78f * fade);
            for (std::size_t k = 0; k < lines.size(); ++k) A.gl->text("Arial", 15, bx0 + 6.f, by0 + 2.f + lh * static_cast<float>(k), lines[k], c, 0);
            continue;
        }
        const float p[3] = {w.pos[0], w.pos[1] + age * 2.5f, w.pos[2]};
        float vx, vy;
        if (!at(p, vx, vy)) continue;
        std::uint8_t c[4] = {w.rgba[0], w.rgba[1], w.rgba[2], static_cast<std::uint8_t>(255.f * std::clamp(1.6f - age, 0.f, 1.f))};
        A.gl->text("Arial", 18, vx, vy, w.text, c, 1);
    }
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) {
        const LiveActor& L = *A.game_actors[i];
        if (!L.creature || (static_cast<int>(i) != A.hover_actor && !(L.hp < L.max_hp && !L.dead))) continue;
        const float p[3] = {L.a.pos[0], L.a.pos[1] + std::max(L.a.height, 3.f) + 1.2f, L.a.pos[2]};
        float vx, vy;
        if (!at(p, vx, vy)) continue;
        if (static_cast<int>(i) == A.hover_actor) {
            // v23.3: como no original (conferido no Wine): o nome fica AO LADO DO CURSOR, em branco, numa tarja cinza escura
            // translucida (ate o v23.2: verde/vermelho acima da cabeca)
            const std::string nm = cp(L.name + (L.dead ? tr(" (morto)") : ""));
            const float tw = A.gl->text_width("Arial", 14, nm), bx = A.vx + 12.f, by = A.vy - 22.f;
            A.gl->rect(bx, by, bx + tw + 10.f, by + 18.f, 0.24f, 0.22f, 0.18f, 0.78f);
            const std::uint8_t c[4] = {235, 235, 235, 255};
            A.gl->text("Arial", 14, bx + 5.f, by + 1.f, nm, c, 0);
        }
        if (!L.dead && L.max_hp > 0 && L.hp < L.max_hp) {
            const float w = 40.f, f = static_cast<float>(L.hp) / static_cast<float>(L.max_hp);
            A.gl->rect(vx - w * 0.5f, vy, vx + w * 0.5f, vy + 4.f, 0, 0, 0, 0.7f);
            A.gl->rect(vx - w * 0.5f, vy, vx - w * 0.5f + w * f, vy + 4.f, 0.9f, 0.15f, 0.1f, 0.9f);
        }
    }
    // v23.4: objetos usaveis (computador, gerador, porta, prateleira) com o mouse em cima: o NOME do prototipo ao lado do cursor, na
    // mesma tarja (print do autor: "Multi-Monitor Computer" no computador ciano do Vault). Antes so personagens tinham o nome.
    if (const LiveActor* S = actor(A.sel_actor); S && !S->creature && S->a.entity >= 0) {
        const std::string nm = cp(entity_name(S->a.entity));
        if (!nm.empty()) {
            const float tw = A.gl->text_width("Arial", 14, nm), bx = A.vx + 12.f, by = A.vy - 22.f;
            A.gl->rect(bx, by, bx + tw + 10.f, by + 18.f, 0.24f, 0.22f, 0.18f, 0.78f);
            const std::uint8_t c[4] = {235, 235, 235, 255};
            A.gl->text("Arial", 14, bx + 5.f, by + 1.f, nm, c, 0);
        }
    }
}


// ================================================================================================ autoteste (v21)
// F3VB.exe --autoteste: sem ninguem mexer, passa por videos -> menu -> criacao de personagem -> cada mapa de verdade da demo, mede
// (animacao mexendo? som com pico? personagens no chao? andar? combate?), tira prints (logs\autoteste_*.bmp) e escreve o relatorio.
namespace {
float pose_sig(const Actor& a) {
    float s = 0;
    for (const ActorPart& p : a.parts) for (const auto& j : p.scene.joint_world) for (int k = 0; k < 16; ++k) s += std::fabs(j.m[k]) * static_cast<float>(k + 1);
    return s;
}
void at(bool ok, const std::string& what) {
    A.at_lines.push_back(std::string(ok ? "[OK]    " : "[FALHA] ") + what);
    if (!ok) ++A.at_fail;
    LOGF("autoteste: %s %s", ok ? "OK" : "FALHA", what.c_str());
}
// v23.1: print de conferencia de um alvo: leva o jogador para perto (a escuridao do original so clareia em volta dele), centra a camera,
// aproxima e sobe o angulo (as paredes do Vault tapavam o alvo no angulo baixo do original). So no autoteste.
static float g_at_back[4] = {0, 0, 0, 0}; static bool g_at_moved = false; static std::string g_at_map;
void at_focus_back() {                                                     // devolve o jogador para onde estava antes do print (so no mesmo mapa)
    if (LiveActor* P = actor(A.player); P && g_at_moved && g_at_map == A.game_map.map().name) { P->a.pos[0] = g_at_back[0]; P->a.pos[1] = g_at_back[1]; P->a.pos[2] = g_at_back[2]; P->a.yaw = g_at_back[3]; P->path.clear(); }
    g_at_moved = false;
}
void at_focus(const LiveActor& T, float near_dist, float elev = 70.f) {
    LiveActor* P = actor(A.player);
    if (g_at_moved && g_at_map != A.game_map.map().name) g_at_moved = false;
    g_at_map = A.game_map.map().name;
    if (P && !g_at_moved) { g_at_back[0] = P->a.pos[0]; g_at_back[1] = P->a.pos[1]; g_at_back[2] = P->a.pos[2]; g_at_back[3] = P->a.yaw; }
    if (P && near_dist > 0.f && std::hypot(P->a.pos[0] - T.a.pos[0], P->a.pos[2] - T.a.pos[2]) > near_dist + 1.f) {
        for (int k = 0; k < 16; ++k) {
            const float a = static_cast<float>(k) / 16.f * 6.2831853f, x = T.a.pos[0] + std::cos(a) * near_dist, z = T.a.pos[2] + std::sin(a) * near_dist;
            float y;
            if (!A.ground.blocked(x, z) && A.ground.top(x, z, y)) { P->a.pos[0] = x; P->a.pos[1] = y; P->a.pos[2] = z; P->path.clear(); g_at_moved = true; break; }
        }
    }
    A.cam.tx = T.a.pos[0]; A.cam.ty = T.a.pos[1]; A.cam.tz = T.a.pos[2];
    A.cam.fov = A.lim.fov_min; A.cam.el = std::max(A.lim.el_min, std::min(A.lim.el_max, elev)); A.cam_return = false;
}

void at_shot(const std::string& name) {
    std::vector<std::uint8_t> px(static_cast<std::size_t>(A.w) * static_cast<std::size_t>(A.h) * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, A.w, A.h, 0x80E0 /*GL_BGR*/, GL_UNSIGNED_BYTE, px.data());
    const int row = (A.w * 3 + 3) & ~3;
    std::vector<std::uint8_t> f(54 + static_cast<std::size_t>(row) * static_cast<std::size_t>(A.h), 0);
    auto w32 = [&](std::size_t o, std::uint32_t v) { for (int i = 0; i < 4; ++i) f[o + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (8 * i)); };
    f[0] = 'B'; f[1] = 'M'; w32(2, static_cast<std::uint32_t>(f.size())); w32(10, 54); w32(14, 40); w32(18, static_cast<std::uint32_t>(A.w)); w32(22, static_cast<std::uint32_t>(A.h));
    f[26] = 1; f[28] = 24;
    for (int y = 0; y < A.h; ++y) std::memcpy(&f[54 + static_cast<std::size_t>(y) * static_cast<std::size_t>(row)], &px[static_cast<std::size_t>(y) * static_cast<std::size_t>(A.w) * 3], static_cast<std::size_t>(A.w) * 3);
    const std::string path = path_join(path_join(A.exe, "logs"), "autoteste_" + name + ".bmp");
    if (FILE* fp = _wfopen(widen(path).c_str(), L"wb")) { std::fwrite(f.data(), 1, f.size(), fp); std::fclose(fp); }
}
// v22: mede as cores do menu para comparar placas de video (o menu ficou mais escuro numa NVIDIA e nao no wine/original).
// Regioes em fracao da tela, com o vagao ja parado: placa "FALLOUT 3" (tinta vermelha), ceu, chao e a imagem inteira.
}  // namespace
std::string at_colors() {
    std::vector<std::uint8_t> px(static_cast<std::size_t>(A.w) * static_cast<std::size_t>(A.h) * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, A.w, A.h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    auto avg = [&](float x0, float y0, float x1, float y1) {   // y de cima para baixo
        double r = 0, g = 0, b = 0; long n = 0;
        for (int y = static_cast<int>(y0 * A.h); y < static_cast<int>(y1 * A.h); ++y)
            for (int x = static_cast<int>(x0 * A.w); x < static_cast<int>(x1 * A.w); ++x) {
                const std::uint8_t* q = &px[(static_cast<std::size_t>(A.h - 1 - y) * static_cast<std::size_t>(A.w) + static_cast<std::size_t>(x)) * 3];
                r += q[0]; g += q[1]; b += q[2]; ++n;
            }
        char t[48]; if (!n) n = 1; std::snprintf(t, sizeof t, "(%d,%d,%d)", int(r / n + .5), int(g / n + .5), int(b / n + .5)); return std::string(t);
    };
    const char* ven = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const char* ren = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    return "cores do menu: tela " + avg(0, 0, 1, 1) + " | placa do vagao " + avg(0.70f, 0.42f, 0.90f, 0.46f) + " | ceu " + avg(0.05f, 0.62f, 0.15f, 0.66f) +
           " | chao " + avg(0.30f, 0.88f, 0.45f, 0.95f) + " | GL: " + (ven ? ven : "?") + " / " + (ren ? ren : "?") +
           "  (referencia no wine/llvmpipe 1600x840: ver docs/CORES_MENU.md)";
}

// (desenvolvimento) F3VB_SHOCKTEST=1: no mapa do jogo, o jogador pega o Cattle Prod, fica ao lado do personagem mais perto e bate ate matar;
// fotos a cada 0,15 s em logs/shock_NN.bmp para conferir o choque no corpo e a queda
void shock_test_tick() {
    static const bool on = std::getenv("F3VB_SHOCKTEST") != nullptr;
    if (!on || A.mode != Mode::Game || !A.pending_map.empty()) return;
    static double t0 = -1; static int shots = 0; static int victim = -1; static double last_shot = 0;
    LiveActor* P = actor(A.player);
    if (!P) return;
    if (t0 < 0) t0 = A.t;
    if (A.t - t0 > 2.0 && victim < 0) {
        for (std::size_t i = 0; i < A.inv.size(); ++i) if (A.inv[i].name.find("Cattle") != std::string::npos) { A.equip[EQ_HAND1] = static_cast<int>(i); break; }
        apply_player_weapon();
        float best = 1e9f;
        for (std::size_t i = 0; i < A.game_actors.size(); ++i) {
            const LiveActor& L = *A.game_actors[i];
            if (static_cast<int>(i) == A.player || !L.creature || L.dead || L.hidden || L.breakable) continue;
            const float d = std::hypot(L.a.pos[0] - P->a.pos[0], L.a.pos[2] - P->a.pos[2]);
            if (d < best) { best = d; victim = static_cast<int>(i); }
        }
        if (victim < 0) return;
        LiveActor& V = *A.game_actors[static_cast<std::size_t>(victim)];
        V.hp = std::min(V.hp, 14);
        P->a.pos[0] = V.a.pos[0] + 2.5f; P->a.pos[2] = V.a.pos[2] + 2.5f; P->a.pos[1] = V.a.pos[1];
        A.cam.tx = V.a.pos[0]; A.cam.ty = V.a.pos[1]; A.cam.tz = V.a.pos[2]; A.cam.dist = std::min(A.cam.dist, 120.f);
        P->target = victim; P->path.clear();
        LOGF("shocktest: alvo %s (vida %d)", V.name.c_str(), V.hp);
    }
    if (victim >= 0 && shots < 40 && A.t - last_shot > 0.15) {
        LiveActor& V = *A.game_actors[static_cast<std::size_t>(victim)];
        A.cam.tx = V.a.pos[0]; A.cam.tz = V.a.pos[2];
        last_shot = A.t;
        char nm[32]; std::snprintf(nm, sizeof nm, "shock_%02d", shots++);
        at_shot(nm);
        LOGF("shocktest %s: %s vida %d anim %s choque %.2f", nm, V.name.c_str(), V.hp, V.a.cur_anim >= 0 ? V.a.clip_names[V.a.cur_anim].c_str() : "-", V.shock_until);
        if (!V.dead) P->target = victim;
    }
}
// (desenvolvimento) F3VB_UITEST=1 com --map 00_04_Tutorial_Vault: confere a interface do v23.4 nos prints do original: computador com o
// mouse em cima (ciano + nome ao lado do cursor), Look (descricao em cima dele), janela de saque solta na prateleira, linhas vermelhas
// no registro (porta trancada, dano). Fotos em logs/autoteste_ui_*.bmp.
void ui_test_tick() {
    static const bool on = std::getenv("F3VB_UITEST") != nullptr;
    if (!on || A.mode != Mode::Game || !A.pending_map.empty()) return;
    static double t0 = -1; static int step = 0; static int comp = -1;
    LiveActor* P = actor(A.player);
    if (!P) return;
    if (t0 < 0) t0 = A.t;
    const double el = A.t - t0;
    const MapData& m = A.game_map.map();
    auto put_player_near = [&](float x, float y, float z) {
        P->a.pos[0] = x + 4.f; P->a.pos[2] = z + 4.f; P->a.pos[1] = y; P->path.clear();
        A.cam.tx = x; A.cam.ty = y; A.cam.tz = z;
    };
    if (step == 0 && el > 2.0 && m.name.find("Junktown") != std::string::npos) {   // Junktown: foto de cada fogo do mapa (carros)
        static std::size_t fi = 0; static double tf = -1; static int nshot = 0;
        if (tf < 0 || A.t - tf > 2.5) {
            if (tf >= 0) { char nm[48]; std::snprintf(nm, sizeof nm, "ui_fogo_%02d", nshot++); at_shot(nm); }
            while (fi < m.effects.size() && lower_ascii(m.effects[fi].effect).find("fire") == std::string::npos) ++fi;
            if (fi >= m.effects.size() || nshot >= 6) { step = 99; LOGF("uitest: fim dos fogos"); return; }
            const MapEffect& e = m.effects[fi++];
            put_player_near(e.pos[0], e.pos[1], e.pos[2]); P->a.pos[0] = e.pos[0] + 12.f; P->a.pos[2] = e.pos[2] + 12.f;
            LOGF("uitest: fogo %d = %s %s em %.1f %.1f %.1f", nshot, e.name.c_str(), e.effect.c_str(), e.pos[0], e.pos[1], e.pos[2]);
            tf = A.t;
        }
        return;
    }
    if (step == 0 && el > 2.0) {
        for (std::size_t i = 0; i < A.game_actors.size(); ++i) if (A.game_actors[i]->a.entity >= 0 && m.entities[static_cast<std::size_t>(A.game_actors[i]->a.entity)].prototype.find("Computer07c") != std::string::npos) { comp = static_cast<int>(i); break; }
        if (comp < 0) { LOGF("uitest: sem Computer07c neste mapa"); step = 99; return; }
        LiveActor& C = *A.game_actors[static_cast<std::size_t>(comp)];
        put_player_near(C.a.pos[0], C.a.pos[1], C.a.pos[2]);
        P->a.pos[0] = C.a.pos[0] + std::sin(C.a.yaw) * 4.f; P->a.pos[2] = C.a.pos[2] + std::cos(C.a.yaw) * 4.f;   // na frente dele (dentro da sala)
        A.force_hover = comp;
        float sx, sy; const float pc[3] = {C.a.pos[0], C.a.pos[1] + 3.f, C.a.pos[2]};
        if (project(pc, sx, sy)) { A.mx = static_cast<int>(sx); A.my = static_cast<int>(sy); }
        step = 1;
    } else if (step == 1 && el > 4.5) {
        LiveActor& C = *A.game_actors[static_cast<std::size_t>(comp)];
        float sx, sy; const float pc[3] = {C.a.pos[0], C.a.pos[1] + 3.f, C.a.pos[2]};
        if (project(pc, sx, sy)) { A.mx = static_cast<int>(sx); A.my = static_cast<int>(sy); }
        at_shot("ui_1_computador_mouse");
        LOGF("uitest: computador %s nome '%s' selecionado %d | pos %.1f %.1f %.1f altura %.1f escondido %d tela %d,%d | camera %.1f %.1f %.1f", C.name.c_str(), entity_name(C.a.entity).c_str(), A.sel_actor == comp,
             C.a.pos[0], C.a.pos[1], C.a.pos[2], C.a.height, C.hidden ? 1 : 0, A.mx, A.my, A.cam.tx, A.cam.ty, A.cam.tz);
        context_menu_open();
        step = 2;
    } else if (step == 2 && el > 5.2) {
        at_shot("ui_2_menu_contexto");
        for (std::size_t r = 0; r < A.cm_items.size(); ++r) if (A.cm_items[r].second == CM_LOOK) { const float x = A.cm_x + 20.f; (void)x; }
        // escolhe Look direto (mesmo caminho do clique)
        if (A.cm_open) {
            int row = -1; for (std::size_t r = 0; r < A.cm_items.size(); ++r) if (A.cm_items[r].second == CM_LOOK) row = static_cast<int>(r);
            if (row >= 0) { A.cm_items.erase(A.cm_items.begin(), A.cm_items.begin() + row); A.vx = A.cm_x + 30.f; A.vy = A.cm_y + 12.f; context_menu_click(); }
        }
        step = 3;
    } else if (step == 3 && el > 6.0) {
        at_shot("ui_3_look_computador");
        A.force_hover = -1;
        if (std::getenv("F3VB_MOVECOMP")) {   // depuracao: o computador ao lado do jogador (o modelo aparece?)
            LiveActor& C = *A.game_actors[static_cast<std::size_t>(comp)];
            C.a.pos[0] = P->a.pos[0] + 5.f; C.a.pos[2] = P->a.pos[2]; C.a.pos[1] = P->a.pos[1];
            A.cam.tx = P->a.pos[0]; A.cam.tz = P->a.pos[2];
            step = 30; return;
        }
        for (std::size_t i = 0; i < m.entities.size(); ++i) if (m.entities[i].kind == "CON" && m.entities[i].prototype.find("StorageShelf") != std::string::npos) {
            put_player_near(m.entities[i].pos[0], m.entities[i].pos[1], m.entities[i].pos[2]); A.pending_cam_set = false;
            step = 4; t0 = A.t - 6.0; A.uitest_shelf = static_cast<int>(i); break;
        }
        if (step != 4) step = 99;
    } else if (step == 30 && el > 8.0) {
        at_shot("ui_3b_computador_ao_lado"); step = 99; return;
    } else if (step == 4 && el > 7.0) {
        open_container(A.uitest_shelf);
        A.world_texts.clear();
        A.mx = A.my = -1;
        { const std::string t = stf1(670); log_colored(t, script_message_color(t)); }   // mesmo caminho das mensagens dos scripts (h.message)
        { const std::string t = stf1(848); log_colored(t, script_message_color(t)); }
        { const std::string t = stf1(846); log_colored(t, script_message_color(t)); }
        { LiveActor fogo; fogo.dmg_min = fogo.dmg_max = 16; fogo.dmg_type = 5; fogo.hit_chance = 100; const int hp0 = P->hp; hit(fogo, A.player); P->hp = hp0; update_digits(); }
        step = 5;
    } else if (step == 5 && el > 8.5) {
        at_shot("ui_4_saque_solto");
        LOGF("uitest: janela de saque aberta %d (presa %d) em %.0f,%.0f", A.cont_open, A.cont_docked, scr("Container") ? scr("Container")->offset_x : -1.f, scr("Container") ? scr("Container")->offset_y : -1.f);
        A.panel = 1; refresh_inventory();
        step = 6;
    } else if (step == 6 && el > 9.5) {
        at_shot("ui_5_saque_no_inventario");
        A.inv_sel = -1;
        step = 99; LOGF("uitest: fim");
    }
}
// (desenvolvimento, v23.5) F3VB_VAULTTEST=1 com --map 00_04_Tutorial_Vault: lista TODAS as portas e objetos usaveis do mapa e tenta
// cada um pelo caminho do jogador (porta: o clique -> update_pending_door; usavel: o OnUse/GetUsableSkills do script). Foto de cada um.
void gameplay_click();
int door_at_mouse();
bool container_mouse_down(float x, float y);
void vault_test_tick() {
    static const bool on = std::getenv("F3VB_VAULTTEST") != nullptr;
    if (!on || A.mode != Mode::Game || !A.pending_map.empty()) return;
    static double t0 = -1, tl = 0; static std::size_t k = 0; static int phase = 0; static std::vector<int> list; static bool open0 = false;
    LiveActor* P = actor(A.player);
    if (!P) return;
    const MapData& m = A.game_map.map();
    if (t0 < 0) {
        t0 = A.t;
        for (std::size_t i = 0; i < m.entities.size(); ++i) {
            const MapEntity& e = m.entities[i];
            if (e.kind != "DOR" && e.kind != "USE" && e.kind != "CON") continue;
            const int ai = i < A.ent_actor.size() ? A.ent_actor[i] : -1;
            const LiveActor* L = actor(ai);
            const auto* si = A.world.by_map(static_cast<int>(i));
            const std::int32_t id = f3v::wrt::kEntBase + static_cast<int>(i);
            std::string pubs; for (const char* f : {"OnOpen", "OnClose", "OnUse", "OnUseSkill", "GetUsableSkills", "OnStart"}) if (A.world.has_public(id, f)) pubs += std::string(" ") + f;
            LOGF("vaulttest: %3zu %s %-40s script '%s'%s | modelo %s porta %d anim_abrir %d trancada %d | (%.1f %.1f %.1f) nome '%s'", i, e.kind.c_str(), e.prototype.c_str(), e.script.c_str(), pubs.c_str(),
                 L ? L->a.model.c_str() : "-", L && L->a.door ? 1 : 0, L && L->a.has(AN_OPEN) ? 1 : 0, A.world.locked(id) ? 1 : 0, e.pos[0], e.pos[1], e.pos[2], entity_name(static_cast<int>(i)).c_str());
            if (L) LOGF("vaulttest:      caixa x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f | yaw %.1f graus | escala %.2f", L->a.bmin[0], L->a.bmax[0], L->a.bmin[1], L->a.bmax[1], L->a.bmin[2], L->a.bmax[2], L->a.yaw * 57.2958f, L->a.scale);
            (void)si;
            if (L && e.prototype.find("Elevator") == std::string::npos) list.push_back(static_cast<int>(i));   // (o elevador leva para outro mapa: fica de fora)
        }
        return;
    }
    if (k >= list.size()) {
        // 2a parte: o caminho do jogador no original (conferido no Wine): pegar os 3 itens da prateleira, Tool Kit na mao -> consertar o
        // gerador -> computador liga o suporte de vida; Security Kit na mao -> destrancar a porta do gerador; por fim a porta do elevador.
        static int st = 0; static double ts = 0;
        if (A.t - ts < 2.0) return;
        ts = A.t;
        if (A.dlg_open) close_dialog();
        auto find_ent = [&](const char* key) { for (std::size_t i = 0; i < m.entities.size(); ++i) if (m.entities[i].prototype.find(key) != std::string::npos) return static_cast<int>(i); return -1; };
        auto go = [&](int en) { const auto& q = m.entities[static_cast<std::size_t>(en)]; P->a.pos[0] = q.pos[0] + 6.f; P->a.pos[2] = q.pos[2] + 6.f; P->a.pos[1] = q.pos[1]; P->path.clear(); A.cam.tx = q.pos[0]; A.cam.ty = q.pos[1]; A.cam.tz = q.pos[2]; };
        auto hold = [&](const char* key) { for (std::size_t i = 0; i < A.inv.size(); ++i) if (lower_ascii(A.inv[i].file).find(key) != std::string::npos) { A.equip[EQ_HAND2] = static_cast<int>(i); apply_player_weapon(); LOGF("vaulttest: na mao 2: %s (%s)", A.inv[i].name.c_str(), A.inv[i].file.c_str()); return true; } return false; };
        const int shelf = find_ent("StorageShelf"), gen = find_ent("TechGenerator"), comp = find_ent("Computer07c"), gdoor = find_ent("Door02"), elev = find_ent("Elevator"), over = find_ent("Overseer_Door");
        switch (st++) {
        case 0: go(shelf); open_container(shelf); LOGF("vaulttest: prateleira com %zu itens", cont_items().size()); at(cont_items().size() == 3, "Vault: prateleira com os 3 itens do mapa (Power Helmet, Security Kit, Tool Kit), como no original"); break;
        case 1: { const std::size_t n0 = A.inv.size(); if (GuiScreen* c = scr("Container")) if (GuiWidget* w = c->find("TakeAll")) container_mouse_down((w->rect.x0 + w->rect.x1) * 0.5f + c->offset_x, (w->rect.y0 + w->rect.y1) * 0.5f + c->offset_y); LOGF("vaulttest: Take All: +%zu itens no inventario", A.inv.size() - n0); at_shot("vault_fluxo_1_take_all"); break; }
        case 2: go(gen); A.equip[EQ_HAND2] = -1; use_security_on(gen); LOGF("vaulttest: gerador SEM kit: '%s'", A.log_lines.back().c_str()); at(A.log_lines.back() == "-" + stf1(845) && A.log_red.count(A.log_lines.size() - 1), "Vault: gerador sem o Tool Kit na mao -> \"" + stf1(845) + "\" em vermelho (Player.amx)"); break;
        case 3: hold("tool_kit"); use_security_on(gen); LOGF("vaulttest: gerador COM Tool Kit: '%s'", A.log_lines.back().c_str()); break;
        case 4: { static int waits = 0; bool fixed = false; for (const auto& l : A.log_lines) if (l.find("successfully repair the malfunctioning generator") != std::string::npos) fixed = true;
                  if (!fixed && ++waits < 10) { --st; break; } LOGF("vaulttest: gerador consertado: %d (%d esperas de 2 s)", fixed, waits); at(fixed, "Vault: gerador consertado com o Tool Kit na mao (\"You successfully repair the malfunctioning generator.\")"); }
                at_shot("vault_fluxo_2_gerador"); go(comp); use_security_on(comp); LOGF("vaulttest: computador: '%s'", A.log_lines.back().c_str()); break;
        case 5: { static int waits = 0; if (++waits < 5) { --st; break; } use_security_on(comp); LOGF("vaulttest: computador de novo, com o gerador ligado: '%s'", A.log_lines.back().c_str()); at(A.log_lines.back().find("life support") != std::string::npos && A.log_lines.back().find("successfully") != std::string::npos, "Vault: computador liga o suporte de vida depois do gerador"); }
                at_shot("vault_fluxo_3_computador"); go(gdoor); A.equip[EQ_HAND2] = -1; use_security_on(gdoor); LOGF("vaulttest: porta do gerador SEM kit: '%s'", A.log_lines.back().c_str()); at(A.log_lines.back() == "-" + stf1(846), "Vault: porta do gerador sem o Security Kit na mao -> \"" + stf1(846) + "\""); break;
        case 6: case 7: case 8: case 9: hold("security_kit"); if (A.world.locked(kEntBase + gdoor)) { use_security_on(gdoor); LOGF("vaulttest: porta do gerador COM Security Kit: '%s' trancada %d", A.log_lines.back().c_str(), A.world.locked(kEntBase + gdoor)); } break;
        case 10: { LiveActor* D = actor(A.ent_actor[static_cast<std::size_t>(gdoor)]); A.pending_door = A.ent_actor[static_cast<std::size_t>(gdoor)]; update_pending_door(); LOGF("vaulttest: porta do gerador depois: aberta %d", D ? D->a.door_open : -1); at(!A.world.locked(kEntBase + gdoor) && D && D->a.door_open, "Vault: porta do gerador destrancada com o Security Kit e aberta"); break; }
        case 11: at_shot("vault_fluxo_4_porta_gerador"); if (over >= 0) { go(over); LOGF("vaulttest: porta do Supervisor: sem script e sem clipe de abrir (como no original nao abre)"); } break;
        case 12: if (elev >= 0) { go(elev); A.pending_door = A.ent_actor[static_cast<std::size_t>(elev)]; update_pending_door(); LOGF("vaulttest: elevador: porta clicada"); at(!A.pending_map.empty() || A.game_map.map().name.find("Junktown") != std::string::npos || (actor(A.ent_actor[static_cast<std::size_t>(elev)]) && actor(A.ent_actor[static_cast<std::size_t>(elev)])->a.door_open), "Vault: porta do elevador (sem script) abre no clique, como no original"); } break;
        case 13: {
            at_shot("vault_fluxo_5_elevador"); LOGF("vaulttest: fim do fluxo");
            const std::string path = path_join(path_join(A.exe, "logs"), "autoteste_vault.txt");
            if (FILE* fp = std::fopen(path.c_str(), "wb")) {
                std::fprintf(fp, "%s - teste do Vault (portas e objetos usaveis, caminho do jogador)\r\n\r\n", kVersion);
                for (const std::string& l : A.at_lines) std::fprintf(fp, "%s\r\n", l.c_str());
                std::fprintf(fp, "\r\nRESULTADO: %s (%d falha(s))\r\n", A.at_fail ? "HA FALHAS" : "TUDO OK", A.at_fail);
                std::fclose(fp);
            }
            if (std::getenv("F3VB_VAULTTEST_QUIT")) PostMessageW(A.hwnd, WM_CLOSE, 0, 0);
            break; }
        default: break;
        }
        return;
    }
    if (A.t - tl < 1.6) return;
    tl = A.t;
    const int ent = list[k];
    const MapEntity& e = m.entities[static_cast<std::size_t>(ent)];
    const int ai = A.ent_actor[static_cast<std::size_t>(ent)];
    LiveActor* L = actor(ai);
    if (A.dlg_open) close_dialog();
    if (A.msg_open) close_message(2);
    if (phase == 0) {                                     // posiciona: jogador a 8 unidades, camera no objeto
        P->a.pos[0] = e.pos[0] + 8.f; P->a.pos[2] = e.pos[2] + 8.f; P->a.pos[1] = e.pos[1]; P->path.clear(); P->target = -1;
        A.cam.tx = e.pos[0]; A.cam.ty = e.pos[1]; A.cam.tz = e.pos[2];
        open0 = L && L->a.door_open;
        A.toast.clear();
        phase = 1; return;
    }
    if (phase == 1 && std::getenv("F3VB_DOORUP") && L && L->a.door && ent == 6 && L->a.pos[1] < e.pos[1] + 1.f) { L->a.pos[1] += 12.f; tl = A.t - 1.0; return; }   // depuracao: a folha 12 unidades acima
    if (phase == 1) {                                     // clique de verdade: o mouse no meio da caixa do modelo (ou a 25%% da largura)
        float c[3] = {e.pos[0], e.pos[1] + 3.f, e.pos[2]};
        if (L && L->a.bmax[0] > L->a.bmin[0]) {
            const Actor& a = L->a; const float cs = std::cos(a.yaw), sn = std::sin(a.yaw), kk = a.scale > 0.f ? a.scale : 1.f;
            const float lx = a.bmin[0] + (a.bmax[0] - a.bmin[0]) * (k % 2 ? 0.25f : 0.5f), lz = (a.bmin[2] + a.bmax[2]) * 0.5f, ly = (a.bmin[1] + a.bmax[1]) * 0.5f;
            c[0] = a.pos[0] + kk * (cs * lx - sn * lz); c[1] = a.pos[1] + kk * ly; c[2] = a.pos[2] + kk * (-sn * lx - cs * lz);
        }
        float sx, sy;
        if (project(c, sx, sy)) { A.mx = static_cast<int>(sx); A.my = static_cast<int>(sy); }
        A.hover_ent = entity_at_mouse(); A.hover_actor = actor_at_mouse();
        const int di = door_at_mouse();
        LOGF("vaulttest: %d %s clique em %d,%d -> porta sob o mouse %d (esperado %d), entidade sob o mouse %d", ent, e.prototype.c_str(), A.mx, A.my, di, L && L->a.door ? ai : -1, A.hover_ent);
        if (L && L->a.door && L->a.has(AN_OPEN)) at(di == ai, "Vault: clique na porta " + std::to_string(ent) + " (" + e.prototype + ") pega a porta");
        else at(A.hover_ent == ent, "Vault: mouse em cima de " + e.prototype + " seleciona o objeto ('" + entity_name(ent) + "')");
        if (L && L->a.door && (ent == 6 || ent == 10)) { char nm[48]; std::snprintf(nm, sizeof nm, "vault_%03d_antes", ent); at_shot(nm);
            LOGF("vaulttest: porta %d antes: aberta %d anim %d reverso %d inicio %.1f t %.3f, %zu partes, juntas mundo0 t %.2f %.2f %.2f | partes tex %zu", ent, L->a.door_open, L->a.cur_anim, L->a.anim_reverse, L->a.anim_start, A.t, L->a.parts.size(),
                 L->a.parts.empty() || L->a.parts[0].scene.joint_world.size() < 2 ? 0.f : L->a.parts[0].scene.joint_world[1].m[12], L->a.parts.empty() || L->a.parts[0].scene.joint_world.size() < 2 ? 0.f : L->a.parts[0].scene.joint_world[1].m[13], L->a.parts.empty() || L->a.parts[0].scene.joint_world.size() < 2 ? 0.f : L->a.parts[0].scene.joint_world[1].m[14], L->g.part_tex.empty() ? 0 : L->g.part_tex[0].size()); }
        if (L && L->a.door) gameplay_click();
        else if (e.kind == "CON") open_container(ent);
        else use_security_on(ent);   // usavel: o script diz as pericias (GetUsableSkills) e faz o teste
        phase = 2; return;
    } else {
        char nm[48]; std::snprintf(nm, sizeof nm, "vault_%03d_%s", ent, e.kind.c_str());
        at_shot(nm);
        LOGF("vaulttest: %d %s depois: porta %s | aviso '%s' | registro '%s'", ent, e.prototype.c_str(), L && L->a.door ? (L->a.door_open != open0 ? "MUDOU" : "nao mudou") : "-", A.toast.c_str(), A.log_lines.empty() ? "" : A.log_lines.back().c_str());
        if (A.cont_open) close_container();
        phase = 0; ++k;
    }
}
void autotest_tick() {
    shock_test_tick();
    vault_test_tick();
    ui_test_tick();
    if (!A.autotest) return;
    const double el = A.t - A.at_t0;
    {   // v22.2: dialogo aberto por script (Frank no Vault, Armstrong) pausa o jogo: o autoteste registra e fecha depois de 2 s
        static double dlg_since = -1;
        if (A.dlg_open && A.at_step >= 5) { if (dlg_since < 0) dlg_since = A.t; else if (A.t - dlg_since > 2.0) { at(true, "dialogo aberto por script: " + A.dlg_npc); close_dialog(); dlg_since = -1; } }
        else dlg_since = -1;
    }
    auto next = [](int s) { A.at_step = s; A.at_t0 = A.t; A.at_sampled = false; };
    static bool at_conv_logged = false;
    auto at_someone_hurt = [] {
        if (A.at_target < 0 || A.player < 0) return false;
        const LiveActor& T = *A.game_actors[static_cast<std::size_t>(A.at_target)];
        const LiveActor& P = *A.game_actors[static_cast<std::size_t>(A.player)];
        return T.hp < T.max_hp || P.hp < P.max_hp;
    };
    switch (A.at_step) {
        case 0:   // videos (os dois: com o ajudante e a binkw32.dll da demo, ou o .f3v)
            // v23: a conversao da primeira vez (.f3v) nao conta: os 4 s comecam quando o primeiro video comeca a tocar
            if (A.mode == Mode::Video && (A.video_conv_busy || !A.video.running())) { if (!at_conv_logged && A.video_conv_busy) { at_conv_logged = true; A.at_lines.push_back("        videos: convertendo para .f3v (primeira vez nesta pasta)"); } A.at_t0 = A.t; break; }
            if (A.mode == Mode::Video && el > 4.0) {
                at(A.video.shown() > 20, "video " + std::string("IPlogo.mve") + ": " + std::to_string(A.video.shown()) + " quadros mostrados em 4 s (" +
                   (A.video_native ? std::string(".f3v convertido do Bink pelo decodificador do F3VB)") : std::string("ajudante de 32 bits + binkw32.dll da demo)")));
                at_shot("1_video"); video_skip(); next(1);
            } else if (A.mode == Mode::MainMenu && el > 1.0) { at(false, "videos: nao tocaram (ajudante, DLL ou StartupMovies=0; ver log)"); next(2); }
            break;
        case 1: if (A.mode == Mode::Video && el > 2.0) { video_skip(); } if (A.mode == Mode::MainMenu) next(2); break;
        case 2:   // menu
            if (el < 0.6) { A.audio.take_peak(); if (!A.menu_actors.empty()) A.at_sig = pose_sig(A.menu_actors[0]->a); }
            else if (el > 3.0) {                                             // v23.1: sem janela estreita (a 4 quadros/s ela era pulada)
                at(A.menu_ok, "menu: mapa Mainmenu montado");
                at(A.menu_actors.size() >= 3, "menu: " + std::to_string(A.menu_actors.size()) + " modelos 3D (jogador, Armstrong, vagao)");
                if (!A.menu_actors.empty()) at(std::fabs(pose_sig(A.menu_actors[0]->a) - A.at_sig) > 1e-3f, "menu: personagens animando (pose mudou em 2,4 s)");
                bool train = false;
                for (auto& L : A.menu_actors) if (L->a.cur_anim == AN_WALK && !L->a.anim_done(static_cast<float>(A.t))) train = true;
                at(train, "menu: vagao chegando (clipe Walk do script 00_MainMenu_Train tocando)");
                at(A.menu_map.sky_lists() > 0, "menu: nuvens andando (" + std::to_string(A.menu_map.sky_lists()) + " parede de ceu)");
                const int pk = A.audio.take_peak();
                at(pk > 200 || A.audio.muted(), "som: musica do menu saindo do mixer (pico " + std::to_string(pk) + " de 32767)");
                at_shot("2_menu");
                next(5);
            }
            break;
        case 5: if (el > 8.0) { at_shot("3_menu_vagao_parado"); { const std::string c = at_colors(); A.at_lines.push_back("[INFO]  " + c); LOGF("autoteste: %s", c.c_str()); } new_character(); enter_chargen(false); next(3); } break;
        case 3:   // criacao de personagem
            if (el > 0.5 && !A.at_sampled && A.cg_actor) { A.at_sig = pose_sig(A.cg_actor->a); A.at_sampled = true; }
            else if (el > 2.5 && A.at_sampled) {
                at(A.cg_actor != nullptr, "criacao: boneco 3D montado (" + (A.cg_actor ? A.cg_actor->a.description : std::string("-")) + ")");
                if (A.cg_actor) at(std::fabs(pose_sig(A.cg_actor->a) - A.at_sig) > 1e-3f, "criacao: boneco animando");
                at(A.pc.skill_total(1) == 130 && A.pc.derived(1) == "25", "criacao: Firearms 130 e AP 25 com tudo em 5 (como o print do original)");
                at_shot("4_criacao");
                A.at_maps.clear();
                for (const ResEntry* e : A.vfs.list(RT_MAP)) if (e->name.rfind("zz_", 0) != 0 && e->name != "Mainmenu" && e->name != "Default_StartMap") A.at_maps.push_back(e->name);
                std::sort(A.at_maps.begin(), A.at_maps.end());
                A.at_map = 0;
                start_loading(A.at_maps.empty() ? A.game_map_name : A.at_maps[0]);
                if (const char* j = std::getenv("F3VB_AT_JUMP")) { A.at_kill = 0; next(std::atoi(j)); } else   // (depuracao: pula para uma etapa do autoteste)
                next(4);
            }
            break;
        case 4:   // cada mapa
            if (A.mode != Mode::Game) { if (el > 60) { at(false, "mapa " + A.pending_map + ": nao carregou em 60 s"); next(9); } break; }
            if (el < 1.5) break;
            if (A.at_target == -1) {
                const std::string mn = A.game_map.map().name;
                int crit = 0, grounded = 0;
                for (auto& L : A.game_actors) if (L->creature) {
                    ++crit;
                    float gy;
                    if (A.ground.height(L->a.pos[0], L->a.pos[2], L->a.pos[1] + 0.1f, gy) && std::fabs(gy - L->a.pos[1]) < 0.05f) ++grounded;
                }
                at(A.game_actors.size() > 0, "mapa " + mn + ": " + std::to_string(A.game_actors.size()) + " modelos 3D, " + std::to_string(crit) + " personagens/criaturas, fps " + std::to_string(static_cast<int>(A.fps)));
                at(grounded == crit, "mapa " + mn + ": " + std::to_string(grounded) + " de " + std::to_string(crit) + " personagens com os pes no chao (diferenca < 0,05)");
                if (LiveActor* P = player_actor(); P && P->a.has(AN_IDLE_COM)) {        // v23: mistura de animacoes (pose no meio da troca)
                    Actor a = P->a;
                    a.cur_anim = AN_IDLE; a.prev_anim = -1; a.animate(50.f);
                    const float s0 = pose_sig(a);
                    a.play(AN_IDLE_COM, 50.f, true);
                    a.animate(50.f + a.blend_len * 0.5f); const float sm = pose_sig(a);
                    a.animate(50.f + a.blend_len * 3.f);  const float s1 = pose_sig(a);
                    at(std::fabs(sm - s0) > 1e-3f && std::fabs(sm - s1) > 1e-3f && std::fabs(s1 - s0) > 1e-3f,
                       "animacao: mistura Def_Idle -> Com_Idle em " + std::to_string(static_cast<int>(a.blend_len * 1000)) + " ms (pose do meio diferente das duas pontas)");
                    int roles = 0; for (int r = 0; r < AN_COUNT; ++r) if (P->a.has(r)) ++roles;
                    at(roles >= 14, "animacao: jogador com " + std::to_string(roles) + " de " + std::to_string(AN_COUNT) + " papeis (combate, variacao, transicoes, pegar, usar, mancar...)");
                }
                const int pk = A.audio.take_peak();
                A.at_lines.push_back("        som no mapa: pico " + std::to_string(pk) + " de 32767");
                {   // v23: som do mundo: cada instancia EMSD do .map vira um emissor (mesmo sem placa de som: os emissores existem)
                    const std::size_t want = A.game_map.map().sounds.size();
                    at(A.sounds.emitters() >= want, "som do mundo: " + std::to_string(A.sounds.emitters()) + " emissor(es) para " + std::to_string(want) +
                       " instancia(s) de som do mapa, " + std::to_string(A.sounds.playing()) + " tocando, " + std::to_string(A.sounds.presets_loaded()) + " preset(s) .psf lido(s)");
                }
                if (lower_ascii(A.cfg.get("CameraStyle", "original")) == "original") {   // v23.3: camera do comeco como o original (Wine)
                    const LiveActor* P0 = player_actor();
                    const float d = P0 ? std::hypot(A.cam.tx - P0->a.pos[0], A.cam.tz - P0->a.pos[2]) : 99.f;
                    at(std::fabs(A.cam.az) < 0.5f && d < 15.f, "camera do comeco como o original: azimute " + std::to_string(static_cast<int>(A.cam.az)) +
                       " (o original comeca em 0), alvo a " + std::to_string(static_cast<int>(d)) + " unidade(s) do jogador");
                }
                {   // v23.3: compressao das texturas: no PC nunca ASTC (so o autoteste do caminho do Android com F3VB_TEST_ASTC=1)
                    const TexCompressionStats& ts = texture_compression_stats();
                    // v23.6: no caminho do Android (o proprio Android, ou F3VB_TEST_ASTC=1 no PC) nenhuma BC e, se a placa tem ASTC, ASTC usado
#if defined(__ANDROID__)
                    const bool android_path = true;
#else
                    const bool android_path = std::getenv("F3VB_TEST_ASTC") != nullptr;
#endif
                    const int bc = ts.count[static_cast<int>(TexCodec::BC1)] + ts.count[static_cast<int>(TexCodec::BC3)], astc = ts.count[static_cast<int>(TexCodec::ASTC4x4)];
                    const bool ok = android_path ? bc == 0 && (astc > 0 || !gfx::supports_texture_format(gfx::TF_ASTC4x4)) : astc == 0;
                    at(ok, "texturas: RGBA8 " + std::to_string(ts.count[0]) + ", BC1 " + std::to_string(ts.count[1]) + ", BC3 " + std::to_string(ts.count[2]) +
                       ", ASTC " + std::to_string(ts.count[3]) + " (PC: BC1/BC3; Android: ASTC 4x4)");
                }
                {   // v23.3: registro como o original: acoes do jogador em verde (0,255,0), "-Welcome to Fallout" branco; fala NAO vai para o registro
                    bool welcome_white = false;
                    for (std::size_t i = 0; i < A.log_lines.size(); ++i) if (A.log_lines[i].find("Welcome") != std::string::npos && !A.log_green.count(i)) welcome_white = true;
                    at(welcome_white, "registro: \"-Welcome to Fallout\" em branco (as acoes do jogador ficam em verde, como o original)");
                }
                at_shot("5_mapa_" + mn);
                A.at_target = -2;
                LiveActor* P = A.player >= 0 ? A.game_actors[static_cast<std::size_t>(A.player)].get() : nullptr;
                if (P) {   // andar: 12 unidades para a frente do jogador
                    A.at_x = P->a.pos[0]; A.at_z = P->a.pos[2];
                    go_to(*P, P->a.pos[0] + std::sin(P->a.yaw) * 12.f, P->a.pos[2] + std::cos(P->a.yaw) * 12.f);
                    for (int k = 1; k < 16 && P->path.empty(); ++k) {           // v22: com a grade .col a frente pode estar bloqueada: tenta 16 direcoes
                        const float a = P->a.yaw + static_cast<float>(k) * 0.3927f, r = k < 8 ? 12.f : 7.f;
                        go_to(*P, P->a.pos[0] + std::sin(a) * r, P->a.pos[2] + std::cos(a) * r);
                    }
                    if (P->path.empty()) LOGF("autoteste: jogador em (%.1f, %.1f) sem caminho em 16 direcoes (celula .col %d)", P->a.pos[0], P->a.pos[2], A.ground.col_value(P->a.pos[0], P->a.pos[2]));
                }
                A.at_t0 = A.t;
            } else if (A.at_target == -2 && el > 4.0) {
                LiveActor* P = A.player >= 0 ? A.game_actors[static_cast<std::size_t>(A.player)].get() : nullptr;
                if (P) {
                    const float moved = std::hypot(P->a.pos[0] - A.at_x, P->a.pos[2] - A.at_z);
                    float gy; const bool on = A.ground.height(P->a.pos[0], P->a.pos[2], P->a.pos[1] + 0.1f, gy) && std::fabs(gy - P->a.pos[1]) < 0.05f;
                    A.at_door = -1;                                                   // v22: abre a primeira porta e confere depois
                    for (std::size_t i = 0; i < A.game_actors.size() && A.at_door < 0; ++i) if (A.game_actors[i]->a.door) {
                        A.at_door = static_cast<int>(i); A.at_door_sig = pose_sig(A.game_actors[i]->a); toggle_door(*A.game_actors[i]);
                    }
                    at(moved > 5.f && on, "mapa " + A.game_map.map().name + ": jogador andou " + std::to_string(static_cast<int>(moved)) + " unidades com animacao de andar, sempre no chao");
                    // combate: o personagem vivo mais perto
                    int best = -1; float bd = 1e9f;
                    std::vector<float> tmp;
                    for (std::size_t i = 0; i < A.game_actors.size(); ++i) {
                        LiveActor& L = *A.game_actors[i];
                        if (!L.creature || L.dead || static_cast<int>(i) == A.player) continue;
                        const float d = std::hypot(L.a.pos[0] - P->a.pos[0], L.a.pos[2] - P->a.pos[2]);
                        // so alvos que da para alcancar a pe (numa caverna o mais perto pode estar do outro lado da parede)
                        // v22.2: o A* agora devolve caminho PARCIAL: so vale se termina perto do alvo
                        if (d < bd && A.ground.path(P->a.pos[0], P->a.pos[2], P->a.pos[1], L.a.pos[0], L.a.pos[2], tmp, 20000) && tmp.size() >= 2 &&
                            std::hypot(tmp[tmp.size() - 2] - L.a.pos[0], tmp.back() - L.a.pos[2]) < 4.f) { bd = d; best = static_cast<int>(i); }
                    }
                    if (best >= 0 && bd < 80.f) {
                        P->target = best; A.at_target = best; A.at_t0 = A.t;
                        // o alvo fica parado durante o teste (o script dele pode estar passeando: A_Wander) e o dialogo de script fecha
                        if (f3v::wrt::Ent* we = A.world.find(id_of_actor(best))) { we->queue.clear(); we->has_cur = false; we->next_update = 1e9; }
                        A.game_actors[static_cast<std::size_t>(best)]->path.clear();
                        break;
                    }
                }
                A.at_target = -3;
            } else if (A.at_target >= 0 && el <= 15.0 && !(el > 3.0 && at_someone_hurt())) {   // v23: acaba assim que alguem se fere (ate 15 s)
                if (A.dlg_open) close_dialog();
            } else if (A.at_target >= 0) {
                LiveActor& T = *A.game_actors[static_cast<std::size_t>(A.at_target)];
                LiveActor* P = A.game_actors[static_cast<std::size_t>(A.player)].get();
                at(T.hp < T.max_hp || P->hp < P->max_hp, "mapa " + A.game_map.map().name + ": combate em tempo real com " + T.name + " (vida dele " + std::to_string(T.hp) + "/" + std::to_string(T.max_hp) +
                                                           ", jogador " + std::to_string(P->hp) + "/" + std::to_string(P->max_hp) + ")");
                at_shot("6_combate_" + A.game_map.map().name);
                if (LiveActor* D = actor(A.at_door)) at(std::fabs(pose_sig(D->a) - A.at_door_sig) > 1e-3f, "mapa " + A.game_map.map().name + ": porta " + D->a.model + " abriu (" + D->a.clip_names[AN_OPEN] + ")");
                // v22: morte (animacao ou ragdoll, conforme Ragdoll= no F3VB.ini): derruba o alvo e confere os ossos depois de 4 s
                A.at_kill = A.at_target; A.at_target = -4; A.at_t0 = A.t;
                for (int k = 0; k < 40 && !T.dead; ++k) { if (T.hp > 1) T.hp = 1; hit(*P, A.at_kill); }
                P->target = -1;
                if (!T.dead) { at(false, "morte: alvo nao morreu"); A.at_target = -3; }
            } else if (A.at_target == -4 && el > 3.0 && el <= 4.0) {     // camera no corpo, perto, para o print
                LiveActor& T = *A.game_actors[static_cast<std::size_t>(A.at_kill)];
                A.cam.tx = T.a.pos[0]; A.cam.ty = T.a.pos[1]; A.cam.tz = T.a.pos[2]; A.cam.fov = A.lim.fov_min; A.cam.el = A.lim.el_min;
            } else if (A.at_target == -4 && el > 4.0 && [&] {                 // v23.1: espera a queda + a morte terminarem (e o corpo assentar)
                           const LiveActor& T = *A.game_actors[static_cast<std::size_t>(A.at_kill)];
                           return (T.rag && T.rag->active) || el > 10.0 || (T.a.cur_anim == AN_DEATH && T.a.anim_done(static_cast<float>(A.t)) && T.death_settled);
                       }()) {
                LiveActor& T = *A.game_actors[static_cast<std::size_t>(A.at_kill)];
                float lo = 1e9f, hi = -1e9f, gy = T.a.pos[1]; bool fin = true;
                A.ground.height(T.a.pos[0], T.a.pos[2], T.a.pos[1] + 1.f, gy);
                float M[16]; T.a.model_matrix(M);
                for (const auto& w : T.a.parts[0].scene.joint_world) {
                    const float y = M[1] * w.m[12] + M[5] * w.m[13] + M[9] * w.m[14] + M[13];
                    if (!std::isfinite(y)) fin = false; else { lo = std::min(lo, y - gy); hi = std::max(hi, y - gy); }
                }
                const bool rag = T.rag && T.rag->active;
                char b[200]; std::snprintf(b, sizeof b, "%s: ossos de %.1f a %.1f unidades acima do chao (altura do modelo %.1f)%s", rag ? "ragdoll" : "animacao de morte", lo, hi, T.a.height, rag && T.rag->r.asleep ? ", corpo parado" : "");
                if (rag) LOGF("ragdoll debug: pelve (%.1f, %.1f, %.1f) ator (%.1f, %.1f, %.1f) chao %.1f idade %.2f", T.rag->r.b[0].x.x / T.rag->k, T.rag->r.b[0].x.y / T.rag->k, T.rag->r.b[0].x.z / T.rag->k, T.a.pos[0], T.a.pos[1], T.a.pos[2], gy, T.rag->r.age);
                at(fin && lo > -2.5f && hi - std::max(0.f, lo) < T.a.height * 0.6f, "mapa " + A.game_map.map().name + ": " + T.name + " morto - " + b);
                if (!rag) at(T.fell || !T.a.has(AN_KNOCK), "mapa " + A.game_map.map().name + ": " + T.name + " caiu antes de morrer (" + T.a.clip_names[AN_KNOCK] + " -> " + T.a.clip_names[AN_DEATH] + ")");
                at_shot("7_morte_" + A.game_map.map().name);
                if (T.a.entity >= 0) {                                       // v22.3: o corpo tem a arma/armadura que usava (janela Container)
                    Prototype CP; read_prototype(A.vfs, A.game_map.map().entities[static_cast<std::size_t>(T.a.entity)].prototype, CP);
                    open_container(T.a.entity);
                    const std::size_t n = A.cont_open ? cont_items().size() : 0;
                    const bool want = !CP.weapon.empty() || !CP.armor.empty() || !CP.inventory.empty();
                    at(!want || n > 0, "saque do corpo de " + T.name + ": " + std::to_string(n) + " itens na janela Container" + (CP.weapon.empty() ? "" : " (arma " + CP.weapon + ")"));
                    close_container(); A.panel = 0;
                }
                A.at_target = -3;
            }
            if (A.at_target == -3) {
                A.at_target = -1;
                if (++A.at_map < A.at_maps.size()) { start_loading(A.at_maps[A.at_map]); A.at_t0 = A.t; } else { A.world.globals.clear(); start_loading("00_03_Tutorial_Junktown"); next(6); }   // v23.2: globais de jogo novo (o passeio passou pelo Vault, que liga a CleanupJunktown: no original o Junktown fica vazio quando se volta)
            }
            break;
        case 6:   // v22: viagem Junktown -> Vault pelo gatilho do mapa (o jogador anda ate o gatilho)
            if (A.pending_map.empty() && A.mode == Mode::Game && A.game_map.map().name == "00_03_Tutorial_Junktown" && el > 2.0 && A.at_kill != -11) {   // v23.1: uma vez (-11)
                if (A.at_kill != -9 && A.at_kill != -10 && A.at_kill != -12 && A.at_kill != -13 && A.at_kill != -14) {                        // v22.1: dialogo com retrato e boneco do NPC
                    A.at_kill = -9;
                    const MapData& m = A.game_map.map();
                    for (std::size_t i = 0; i < m.entities.size(); ++i) if (m.entities[i].instance.find("Armstrong") != std::string::npos) { open_dialog(static_cast<int>(i)); break; }
                    at(A.dlg_open, "dialogo: Corporal Armstrong abriu (" + std::string(A.dlg_open ? "ok" : "nao") + ")");
                    A.at_t0 = A.t - 1.0;   // volta ao inicio do passo: o print sai no proximo quadro
                    break;
                }
                if (A.at_kill == -9) { at_shot("9_dialogo"); close_dialog(); A.at_kill = -14; A.at_t0 = A.t; A.at_brk_b = A.at_brk_w = -1;
                    // v23.2: um barril (00_Exploding_Barrels) e uma janela (00_Shattering_Window) levam tiro, como no original
                    LiveActor* P = actor(A.player);
                    float bw = 1e9f, bb = 1e9f;
                    for (std::size_t i = 0; P && i < A.game_actors.size(); ++i) {
                        const LiveActor& L = *A.game_actors[i];
                        if (!L.breakable || L.dead) continue;
                        const std::string sc = A.game_map.map().entities[static_cast<std::size_t>(L.a.entity)].script;
                        const float d = std::hypot(L.a.pos[0] - 78.f, L.a.pos[2] - 227.f);
                        if (sc.find("Barrel") != std::string::npos && d < bb) { bb = d; A.at_brk_b = static_cast<int>(i); }
                        if (sc.find("Window") != std::string::npos && d < bw) { bw = d; A.at_brk_w = static_cast<int>(i); }
                    }
                    {   // v23.6: a arma na mao de cada NPC armado tem tamanho plausivel (no v23.5 a faca do insurgente ficou 10x maior: prints de 27/11)
                        int n = 0, bad = 0; std::string worst;
                        for (const auto& Lp : A.game_actors) {
                            const LiveActor& L = *Lp;
                            if (!L.a.has_weapon || L.a.weapon.scene.meshes.empty()) continue;
                            float mn[3], mx[3];
                            if (!L.a.weapon.scene.bounds(mn, mx)) continue;
                            const float k = L.a.scale > 0.f ? L.a.scale : 1.f;
                            const float len = k * std::max({mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]});
                            ++n;
                            if (len > 0.9f * std::max(L.a.height, 1.f) || len < 0.05f) { ++bad; worst += " " + L.weapon_name + "=" + std::to_string(len) + "/" + std::to_string(L.a.height); }
                        }
                        at(n > 0 && bad == 0, "armas na mao dos NPCs: " + std::to_string(n) + " com tamanho plausivel (menor que a altura do personagem)" + (bad ? " | FORA:" + worst : ""));
                    }
                    {   // v23.2: o insurgente do lanca-chamas usa o efeito do modo da arma (GWAM do Flamethrower: FX_FlamerConeLarge_01, jato de fogo + fumaca)
                        int fl = -1; for (std::size_t i = 0; i < A.game_actors.size(); ++i) if (A.game_actors[i]->weapon_name == "Flamethrower") fl = static_cast<int>(i);
                        bool started = false; std::string veg;
                        if (fl >= 0) { LiveActor& F = *A.game_actors[static_cast<std::size_t>(fl)]; veg = F.atk_veg; weapon_attack_fx(F, fl); started = A.vfx.tags_with("act" + std::to_string(fl) + ":atk").size() > 0; }
                        at(fl >= 0 && veg.find("Flame") != std::string::npos && started, "lanca-chamas do insurgente: efeito do modo da arma (GWAM) " + veg + (started ? " ligado" : " NAO ligou"));
                    }
                    {   // v23.2: a prateleira com script (00_Tutorial_Junktown_Container): abrir roda o OnOpen do script (som), fechar o OnClose
                        const MapData& mm = A.game_map.map(); int sh = -1;
                        for (std::size_t i = 0; i < mm.entities.size(); ++i) if (mm.entities[i].script.find("Junktown_Container") != std::string::npos) sh = static_cast<int>(i);
                        const std::size_t j0 = A.world.journal.size();
                        if (sh >= 0) { const int pn = A.panel; open_container(sh); close_container(); A.panel = pn; refresh_inventory(); }
                        bool closed = false; for (const auto& t : A.world.journal) if (t.state != 0) closed = true;
                        at(sh >= 0 && A.world.journal.size() > j0 && closed, "prateleira com script do Junktown: abrir rodou o OnOpen do script (AddEntry + CloseTask: tarefa do Pip-Boy anotada e concluida)");
                    }
                    int nb = 0; for (const auto& L : A.game_actors) if (L->breakable) ++nb;
                    { int dogs = 0, lying = 0; for (const auto& L : A.game_actors) if (lower_ascii(L->a.model) == "cr_dog") { ++dogs; if (L->a.lying()) ++lying; }
                      at(dogs == 4 && A.at_lie_count > 0, "cachorros do Junktown: " + std::to_string(dogs) + ", o script deitou " + std::to_string(A.at_lie_count) + " vez(es) (A_PlayAnim 487, " + std::to_string(lying) + " deitado(s) agora)"); }
                    at(A.at_brk_b >= 0 && A.at_brk_w >= 0 && nb == 20, "objetos que quebram no Junktown: " + std::to_string(nb) + " de 20 (14 janelas e 6 barris com script e vida)");
                    if (A.at_brk_b >= 0) at_focus(*A.game_actors[static_cast<std::size_t>(A.at_brk_b)], 22.f, 0.f);
                    break;
                }
                if (A.at_kill == -14) {
                    LiveActor* P = actor(A.player);
                    if (el > 2.0 && P && A.at_brk_b >= 0 && !A.game_actors[static_cast<std::size_t>(A.at_brk_b)]->dead && A.at_brk_w >= 0) {
                        { const LiveActor& B0 = *A.game_actors[static_cast<std::size_t>(A.at_brk_b)];
                          LOGF("autoteste: barril em (%.1f, %.1f, %.1f) altura %.1f, visibilidade %.2f, escondido %d, camera (%.1f, %.1f)", B0.a.pos[0], B0.a.pos[1], B0.a.pos[2], B0.a.height, fow_visibility(B0.a.pos[0], B0.a.pos[2]), (int)B0.hidden, A.cam.tx, A.cam.tz); }
                        at_shot("7_barril_antes");
                        if (std::getenv("F3VB_TRACE_BREAK")) A.world.trace = id_of_actor(A.at_brk_w);
                        P->acc_mod = 200;                                           // os tiros do teste acertam
                        for (int ti : {A.at_brk_b, A.at_brk_w}) { const int hp0 = A.game_actors[static_cast<std::size_t>(ti)]->hp; for (int k = 0; k < 10 && A.game_actors[static_cast<std::size_t>(ti)]->hp == hp0; ++k) hit(*P, ti);   /* 95% no maximo: repete o errado */ LOGF("autoteste: tiro em %s (vida %d -> %d)", A.game_actors[static_cast<std::size_t>(ti)]->name.c_str(), hp0, A.game_actors[static_cast<std::size_t>(ti)]->hp); }
                        P->acc_mod = 0;
                        A.at_brk_wfx = A.vfx.tags_with("ent" + std::to_string(id_of_actor(A.at_brk_w)) + ":");
                        A.at_brk_t = A.t;
                        if (std::getenv("F3VB_AT_FLAMER")) { const LiveActor& B0 = *A.game_actors[static_cast<std::size_t>(A.at_brk_b)]; A.vfx.start("FX_WP_Flamethrower_Sweep_01.veg", B0.a.pos[0] - 10.f, B0.a.pos[1] + 3.f, B0.a.pos[2], 0.f, false, "teste"); }
                    }
                    if (A.at_brk_t > 0 && A.t - A.at_brk_t > 0.7) { at_shot("7_barril_explodiu"); A.at_brk_t = -1; }
                    if (el < 6.0) break;
                    const LiveActor& B = *A.game_actors[static_cast<std::size_t>(A.at_brk_b)];
                    const LiveActor& W = *A.game_actors[static_cast<std::size_t>(A.at_brk_w)];
                    const std::string bt = A.vfx.tags_with("ent" + std::to_string(id_of_actor(A.at_brk_b)) + ":"), wt = A.vfx.tags_with("ent" + std::to_string(id_of_actor(A.at_brk_w)) + ":");
                    at_shot("7_barril_depois");
                    at(B.dead && lower_ascii(B.a.model).find("busted_barrel") != std::string::npos && lower_ascii(bt).find("explosion") != std::string::npos,
                       "barril: levou tiro, explodiu (" + bt + ") e virou " + B.a.model + " (SetModel + A_Kill do script)");
                    at(W.hidden && lower_ascii(wt + A.at_brk_wfx).find("glassshatter") != std::string::npos,
                       "janela: levou tiro, o vidro quebrou (FX_GlassShatterMedium_01) e a janela sumiu (DestroyEntity do script)");
                    at_focus_back();
                    A.at_kill = -12; A.at_t0 = A.t; A.at_vdoor = -1; A.at_door_mid = false;
                    for (std::size_t i = 0; i < A.game_actors.size(); ++i) if (lower_ascii(A.game_actors[i]->a.model).find("mesa_ventrance") != std::string::npos) A.at_vdoor = static_cast<int>(i);
                    for (std::size_t i = 0; i < A.game_actors.size(); ++i) if (lower_ascii(A.game_actors[i]->a.model).find("mesa_ventrance") != std::string::npos) A.at_vdoor = static_cast<int>(i);
                    at(A.at_vdoor >= 0, "porta do Vault (DS_Mesa_VEntrance) montada no Junktown");
                    if (A.at_vdoor >= 0) { at_focus(*A.game_actors[static_cast<std::size_t>(A.at_vdoor)], 16.f, 0.f); A.cam.fov = 8.5f; }   // angulo e zoom do original (o da camera padrao), como nos prints do video
                    break;
                }
                // v23.2: a porta grande do Vault na mesa conferida NA TELA: fechada, abrindo e aberta (prints), aberta pelo terminal (DS_Mesa_Console)
                if (A.at_kill == -12) {
                    int con = -1;
                    for (std::size_t i = 0; i < A.game_actors.size(); ++i) if (lower_ascii(A.game_actors[i]->a.model).find("mesa_console") != std::string::npos) con = static_cast<int>(i);
                    A.force_hover = con;                                            // mouse em cima do terminal (no video ele fica ciano)
                    if (el < 4.0 || A.sel_actor != con) { if (el < 10.0) break; }
                    at_shot("6_porta_vault_fechada");
                    {
                        bool tint = false; for (const VfxTint& t : A.fx_tints) if (t.tag == "sel") tint = true;
                        at(con >= 0 && A.sel_actor == con && tint, "terminal da porta do Vault (DS_Mesa_Console): com o mouse em cima fica ciano (selecao), como no video");
                        A.force_hover = -1;
                    }
                    const MapData& m = A.game_map.map();
                    for (std::size_t i = 0; i < m.entities.size(); ++i) if (m.entities[i].prototype.find("MesaConsole") != std::string::npos) {
                        use_scripted_entity(static_cast<int>(i));
                        for (int k = 0; k < 3; ++k) A.world.update(0.05f);          // v22.2: o A_PlayAnim entra na fila da porta e roda no mundo
                        bool opened = false;
                        for (const auto& L : A.game_actors) if (L->a.door && L->a.door_open) opened = true;
                        at(opened, "console da Mesa: o script abriu a porta do Vault (A_PlayAnim + som DS_Mesa_VEntrance_Open)");
                    }
                    A.at_kill = -13; A.at_t0 = A.t; break;
                }
                if (A.at_kill == -13) {
                    if (A.at_vdoor >= 0) { const LiveActor& D = *A.game_actors[static_cast<std::size_t>(A.at_vdoor)]; A.cam.tx = D.a.pos[0]; A.cam.tz = D.a.pos[2]; A.cam_return = false; }
                    if (std::getenv("F3VB_AT_DOOR_SEQ")) {                           // depuracao: um print a cada 1,5 s do movimento
                        static int k = 0; if (el > 1.5 * k) { at_shot("6_porta_seq_" + std::to_string(k)); ++k; }
                    }
                    if (el < 4.5) break;
                    if (!A.at_door_mid) { at_shot("6_porta_vault_abrindo"); A.at_door_mid = true; }
                    if (el < 11.8) break;                                            // abre em 11,67 s; o script leva o jogador para dentro depois de 9,5 s
                    at_shot("6_porta_vault_aberta");
                    at_focus_back();
                    A.at_kill = -10;
                }
                for (const MapTrigger& t : A.game_map.map().triggers) if (t.kind == 2 && !t.pts.empty()) {
                    float cx = 0, cz = 0; for (const auto& q : t.pts) { cx += q[0]; cz += q[2]; }
                    cx /= static_cast<float>(t.pts.size()); cz /= static_cast<float>(t.pts.size());
                    if (LiveActor* P = actor(A.player)) {
                        for (const MapEntry& e : A.game_map.map().entries) if (e.id == 2 && !e.pos.empty()) { P->a.pos[0] = e.pos[0][0]; P->a.pos[1] = e.pos[0][1]; P->a.pos[2] = e.pos[0][2]; }  // perto da porta do Vault
                        go_to(*P, cx, cz); LOGF("autoteste: andando ate o gatilho de viagem (%.0f, %.0f), %zu pontos de caminho", cx, cz, P->path.size() / 2); }
                    break;
                }
                A.at_kill = -11;
            } else if (A.pending_map.empty() && A.mode == Mode::Game && A.game_map.map().name == "00_04_Tutorial_Vault" && el > 2.5) {
                at(true, "viagem: Junktown -> Vault pelo gatilho do mapa (o jogador entrou no Vault pela entrada 1)");
                {   // v22.1: porta da sala do gerador trancada (GDOR 256): o OnOpen do script mostra "The door is locked."
                    const MapData& m = A.game_map.map();
                    for (std::size_t i = 0; i < m.entities.size(); ++i) if (m.entities[i].instance == "Door02Vault13_000") {
                        std::int32_t r = -1; A.world.call(f3v::wrt::kEntBase + static_cast<int>(i), "OnOpen", {f3v::wrt::kPlayerId}, r);
                        at(A.world.locked(f3v::wrt::kEntBase + static_cast<int>(i)) && A.toast == cp(stf1(670)), "porta trancada: Door02Vault13 (" + std::to_string(r) + ") -> \"" + stf1(670) + "\"");
                    }
                }
                A.at_eb = -1;                                                    // v23.1: o Eyebot e conferido no passo 12 (depois que o script o pos em pane)
                for (std::size_t i = 0; i < A.game_actors.size(); ++i)
                    if (lower_ascii(A.game_actors[i]->a.model).find("floatingeyebot") != std::string::npos && A.game_actors[i]->a.entity >= 0) A.at_eb = static_cast<int>(i);
                if (A.at_eb >= 0) { A.at_kill = 0; next(12); break; }
                next(7);
            } else if (el > 60.0) { at(false, "viagem: o jogador nao chegou ao Vault em 60 s"); next(9); }
            break;
        case 12: {  // v23.1: o Eyebot quebrado do Vault (como na demo: deitado em pane com raio azul, faiscas e som; Mechanics - Repair conserta)
            LiveActor& E = *A.game_actors[static_cast<std::size_t>(A.at_eb)];
            const std::int32_t id = f3v::wrt::kEntBase + E.a.entity;
            if (A.at_kill == 0 && (E.a.malfunction || el > 6.0)) {
                at_focus(E, 6.f);
                A.force_hover = A.at_eb;                                          // mouse sobre ele: a tinta ciano da selecao no corpo (como no original)
                A.at_kill = -51; A.at_t0 = A.t;
            } else if (A.at_kill == -51 && el > 1.5) {
                const bool fx = A.vfx.find("ent" + std::to_string(id) + ":fx_state_floatingeyebot_broken_01.veg") > 0;
                at_shot("9_eyebot_pane");
                {
                    bool tint = false; for (const VfxTint& t : A.fx_tints) if (t.tag == "sel") tint = true;
                    at(A.sel_actor == A.at_eb && tint, "Eyebot quebrado com o mouse em cima: tinta ciano da selecao no corpo");
                    A.force_hover = -1;
                }
                at(E.a.lying() && E.a.malfunction && E.a.cur_anim == AN_TWITCH && fx,
                   "Eyebot quebrado: deitado em pane (" + E.a.clip_names[AN_TWITCH] + " em laco, pelo A_PlayAnim do script), efeito FX_State_FloatingEyeBot_Broken_01 " +
                   (fx ? "ligado (raio azul + faiscas + som)" : "DESLIGADO"));
                const auto opts = A.world.usable_skills(id);
                std::string labels; for (const auto& o2 : opts) labels += (labels.empty() ? "" : ", ") + o2.label;
                std::string said;
                {   // v23.5: como no original (Player.amx), Mechanics so com o Tool Kit NA MAO: sem ele o script recusa (845 em vermelho);
                    // depois o teste poe o kit da prateleira na mao 2 (o caminho do jogador no Vault)
                    A.toast.clear(); use_security_on(E.a.entity);
                    at(A.toast == stf1(845), "Eyebot: Mechanics sem o Tool Kit na mao -> \"" + A.toast + "\" (Player.amx da demo)");
                    int tk = -1; for (std::size_t i = 0; i < A.inv.size(); ++i) if (lower_ascii(A.inv[i].file).find("tool_kit") != std::string::npos) tk = static_cast<int>(i);
                    if (tk < 0 && add_item("KitsTool_Kit.ITM")) tk = static_cast<int>(A.inv.size()) - 1;
                    A.equip[EQ_HAND2] = tk; apply_player_weapon();
                }
                for (int k = 0; k < 12 && A.vfx.find("ent" + std::to_string(id) + ":fx_state_floatingeyebot_broken_01.veg") != 0; ++k) { A.toast.clear(); use_security_on(E.a.entity); if (!A.toast.empty()) said = A.toast; }
                A.at_eb_said = "[" + labels + "]" + (said.empty() ? "" : " - \"" + said + "\"");
                A.at_kill = -52; A.at_t0 = A.t;
            } else if (A.at_kill == -52 && el > 4.0 && (!E.a.lying() || el > 12.0)) {
                // v23.2: quem levanta o Eyebot e o script (A_PlayAnim 475 = _ProneB_1H_to_Com), uns 2 s depois do conserto
                // (v23.3: espera ate 12 s: com a maquina carregada o script chegou a levantar 4,01 s depois e o teste reprovava por 8 ms)
                at(!E.a.lying(), "Eyebot: pericias do script " + A.at_eb_said + "; Mechanics - Repair " + (E.a.lying() ? "NAO levantou" : "consertou e o script o levantou (" + E.a.clip_names[AN_GETUP] + " -> " + E.a.clip_names[AN_IDLE] + ")"));
                at_shot("9_eyebot_consertado");
                at(A.vfx.find("ent" + std::to_string(id) + ":fx_state_floatingeyebot_broken_01.veg") == 0, "Eyebot consertado: o efeito de pane saiu (RemoveVEG do script)");
                // v23.1: o outro conserto do Vault: o gerador (Mechanics - Repair): o script tira a fumaca, liga o efeito do gerador e
                // avisa os computadores (que passam a ligar o suporte de vida)
                int gen = -1;
                const auto& ents = A.game_map.map().entities;
                for (std::size_t i = 0; i < ents.size(); ++i) if (ents[i].instance.rfind("GeneratorDS_Tech", 0) == 0) { gen = static_cast<int>(i); break; }
                A.at_gen = gen;
                if (gen >= 0) {
                    A.at_gen_fx = A.vfx.tags_with("ent" + std::to_string(f3v::wrt::kEntBase + gen) + ":");
                    const auto opts = A.world.usable_skills(f3v::wrt::kEntBase + gen);
                    std::string labels; for (const auto& o2 : opts) labels += (labels.empty() ? "" : ", ") + o2.label;
                    at(opts.size() == 1 && opts[0].skill == 101, "gerador do Vault: pericias do script [" + labels + "] (so Mechanics - Repair, como no original: o gerador nao esta \"ferido\")");
                    A.toast.clear(); use_security_on(gen); A.at_gen_said = A.toast;
                    A.at_kill = -53; A.at_t0 = A.t;
                } else { at(false, "gerador do Vault: entidade nao achada"); at_focus_back(); A.at_kill = 0; next(7); }
            } else if (A.at_kill == -53 && (el > 20.0 || A.vfx.tags_with("ent" + std::to_string(f3v::wrt::kEntBase + A.at_gen) + ":").find("generatoractive") != std::string::npos)) {
                // o script troca os efeitos pela maquina de estados do OnUpdate (alguns segundos)
                const std::string after = A.vfx.tags_with("ent" + std::to_string(f3v::wrt::kEntBase + A.at_gen) + ":");
                at(after.find("generatoractive") != std::string::npos && after.find("smoking") == std::string::npos,
                   "gerador do Vault: Mechanics - Repair consertou; efeitos [" + A.at_gen_fx + "] -> [" + after + "]" + (A.at_gen_said.empty() ? "" : " - \"" + A.at_gen_said + "\""));
                A.at_kill = -54; A.at_t0 = A.t;
            } else if (A.at_kill == -54 && el > 12.0) {
                // depois do gerador (o script avisa os computadores com a mensagem 20, alguns segundos depois), o computador liga o
                // suporte de vida (Science) - antes dizia que faltava energia
                const auto& ents = A.game_map.map().entities;
                int comp = -1;
                for (std::size_t i = 0; i < ents.size(); ++i) if (ents[i].instance.rfind("Computer07cDS_Tech", 0) == 0) { comp = static_cast<int>(i); break; }
                if (comp >= 0) {
                    const std::size_t n0 = A.log_lines.size();
                    use_security_on(comp);
                    std::string got; for (std::size_t k = n0; k < A.log_lines.size(); ++k) got += A.log_lines[k];
                    if (got.empty()) got = A.toast;
                    at(got.find("life support") != std::string::npos && got.find("not have enough power") == std::string::npos,
                       "computador do Vault depois do gerador: \"" + got + "\"");
                }
                at_focus_back();
                A.at_kill = -60; A.at_t0 = A.t; A.at_door = 0;
            } else if (A.at_kill <= -60 && A.at_kill >= -62) {
                // v23.2: as portas do Vault SEM script: a do Supervisor (DS_VaultOverseer_Door01) e a do elevador (Elevator_door01).
                // Os .DOR sao iguais aos das portas com script (so falta o nome do .amx): sem OnOpen o motor deixa abrir (como os containers sem script)
                static const char* kDoors[2] = {"Overseer_Door01VaultOverseer_000", "Elevator_door01Vault13_000"};
                static const char* kShot[2] = {"6_porta_supervisor", "6_porta_elevador"};
                const int k = A.at_door;
                int di = -1;
                for (std::size_t i = 0; i < A.game_actors.size(); ++i) { const int e = A.game_actors[i]->a.entity; if (e >= 0 && A.game_map.map().entities[static_cast<std::size_t>(e)].instance == kDoors[k]) di = static_cast<int>(i); }
                LiveActor* D = actor(di);
                if (!D) {
                    std::string got; for (const auto& L : A.game_actors) if (L->a.entity >= 0 && lower_ascii(L->a.model).find("door") != std::string::npos) got += " " + A.game_map.map().entities[static_cast<std::size_t>(L->a.entity)].instance;
                    at(false, std::string("Vault: porta ") + kDoors[k] + " nao achada (portas:" + got + ")"); A.at_kill = -63; }
                else if (!D->a.door) {   // a do Supervisor: a demo nao tem o clipe DS_VaultOverseer_Door01_Open_In (nem script): no original ela nao abre
                    if (A.at_kill == -60) { at_focus(*D, 0.f, 50.f); A.at_kill = -61; A.at_t0 = A.t; }
                    else if (el > 1.2) {
                        at_shot(std::string(kShot[k]) + "_fechada");
                        at(!A.world.has_public(f3v::wrt::kEntBase + D->a.entity, "OnOpen") && !D->a.has(AN_OPEN), std::string("Vault: porta ") + kDoors[k] + " (" + D->a.model + ") montada e fechada: sem script e sem clipe de abrir nos dados da demo (no original tambem nao abre)");
                        if (++A.at_door < 2) { A.at_kill = -60; A.at_t0 = A.t; } else A.at_kill = -63;
                    }
                }
                else if (A.at_kill == -60) {
                    at_focus(*D, 0.f, 50.f); A.at_door_sig = pose_sig(D->a);   // so a camera: perto das portas ha gatilho de viagem (o jogador saia do Vault)
                    A.at_kill = -61; A.at_t0 = A.t;
                } else if (A.at_kill == -61 && el > 1.2) {
                    at_shot(std::string(kShot[k]) + "_fechada");
                    at(!D->a.door_open && !A.world.has_public(f3v::wrt::kEntBase + D->a.entity, "OnOpen"), std::string("Vault: porta ") + kDoors[k] + " fechada, sem script (.DOR sem .amx, como no original)");
                    A.at_door_sig2 = A.ground.blocked_dynamic(D->a.pos[0], D->a.pos[2]) ? 1 : 0;   // v23.3: fechada bloqueia o caminho
                    if (LiveActor* P = actor(A.player)) {                      // o clique na porta: o jogador ao lado dela so neste quadro (sem passar pelos gatilhos)
                        const float b[3] = {P->a.pos[0], P->a.pos[1], P->a.pos[2]};
                        P->a.pos[0] = D->a.pos[0] + 3.f; P->a.pos[2] = D->a.pos[2];
                        A.pending_door = di; update_pending_door();
                        P->a.pos[0] = b[0]; P->a.pos[1] = b[1]; P->a.pos[2] = b[2]; P->path.clear();
                    }
                    A.at_kill = -62; A.at_t0 = A.t;
                } else if (A.at_kill == -62 && el > std::max(1.5f, D->a.anim_length(AN_OPEN) + 0.4f)) {
                    at_shot(std::string(kShot[k]) + "_aberta");
                    at(D->a.door_open && std::fabs(pose_sig(D->a) - A.at_door_sig) > 1e-3f, std::string("Vault: porta ") + kDoors[k] + " abriu com o clique (" + D->a.clip_names[AN_OPEN] + ")");
                    at(A.at_door_sig2 == 1 && !A.ground.blocked_dynamic(D->a.pos[0], D->a.pos[2]), std::string("Vault: porta ") + kDoors[k] +
                       ": fechada bloqueia o caminho, aberta libera (" + std::to_string(A.ground.blockers()) + " porta(s) fechada(s) no mapa)");
                    toggle_door(*D);                                          // fecha de novo (o resto do teste passa por ai)
                    if (++A.at_door < 2) { A.at_kill = -60; A.at_t0 = A.t; } else A.at_kill = -63;
                }
            } else if (A.at_kill == -63 && el > 1.5) {
                at_focus_back(); A.at_door = -1;
                A.at_kill = 0; next(7);
            }
            break;
        }
        case 7:   // v22.1: inventario: pega a prateleira do Vault, equipa uma arma e abre a tela. v22.3: pela janela Container
            if (el > 1.0 && A.at_kill != -7 && A.at_kill != -8) {
                A.at_kill = -7;
                const MapData& m = A.game_map.map();
                A.at_inv_before = A.inv.size();
                for (std::size_t i = 0; i < m.entities.size(); ++i) if (m.entities[i].kind == "CON" && m.entities[i].prototype.find("StorageShelf") != std::string::npos) { open_container(static_cast<int>(i)); break; }
                at(A.cont_open && cont_items().size() == 3, "container: janela da prateleira do Vault abriu com os 3 itens do mapa, como no original (" + std::to_string(A.cont_open ? cont_items().size() : 0) + " itens)");
            } else if (el > 1.8 && A.at_kill == -7) {
                A.at_kill = -8;
                at_shot("8a_container");
                const std::size_t n0 = A.cont_open ? cont_items().size() : 0;
                if (GuiScreen* c = scr("Container")) {                       // arrasta o 1o item para a mochila (mouse de verdade: down / move / up)
                    if (GuiWidget* w = c->find("Slot0")) {
                        const float cx = (w->rect.x0 + w->rect.x1) * 0.5f + c->offset_x, cy = (w->rect.y0 + w->rect.y1) * 0.5f + c->offset_y;
                        container_mouse_down(cx, cy); container_mouse_move(cx - 300.f, cy - 200.f); container_mouse_up(cx - 300.f, cy - 200.f);
                    }
                    at(A.inv.size() == A.at_inv_before + 1 && (!A.cont_open || cont_items().size() + 1 == n0), "container: item arrastado para a mochila");
                    if (A.cont_open) if (GuiWidget* w = c->find("TakeAll")) container_mouse_down((w->rect.x0 + w->rect.x1) * 0.5f + c->offset_x, (w->rect.y0 + w->rect.y1) * 0.5f + c->offset_y);
                }
                at(!A.cont_open && A.inv.size() == A.at_inv_before + 3, "inventario: prateleira do Vault saqueada com TAKE ALL (" + std::to_string(A.inv.size() - A.at_inv_before) + " itens)");
                A.panel = 1; refresh_inventory();
                if (GuiScreen* pb = scr("PipBoy")) {                        // v23.3: Pip-Boy como o original: TASKS e MAPS (mapa automatico)
                    const int pn = A.panel; A.panel = 2; A.pip_mode = 0; pipboy_update();
                    const bool logos = !pb->is_hidden(pb->find("picLilPip1")) && !pb->is_hidden(pb->find("picLilPip2"));
                    auto row = [&](const std::string& nm) { if (const GuiWidget* w = pb->find(nm)) pipboy_click((w->rect.x0 + w->rect.x1) * 0.5f, (w->rect.y0 + w->rect.y1) * 0.5f); };
                    on_click(pb, "btntasks"); row("lblTask12"); { std::string js; for (const auto& t : A.world.journal) js += " " + std::to_string(t.id) + "=" + std::to_string(t.state) + "(" + std::to_string(t.entries.size()) + ")"; LOGF("autoteste: diario (tarefa=estado, 0 aberta):%s", js.c_str()); }
                    row("lblTask22"); if (A.pip_task < 0) for (char q : {'3', '4', '5', '6', '7'}) if (A.pip_task < 0) row(std::string("lblTask2") + q);      // v24.3: a tarefa pode ja estar na lista das concluidas, mais abaixo
                    const bool task = A.pip_task >= 0 && pb->text_of("lblTask21") == stf1(422);
                    on_click(pb, "btnmaps"); row("lblMaps12"); row("lblMaps28");
                    const bool map = A.pip_map == 0 && pb->is_hidden(pb->find("picLilPip2")) && !A.pip_explored.empty();
                    at(logos && task && map, "Pip-Boy como o original: abre com os logos; TASKS > Area 0 > \"" + pb->text_of("lblTask22") + "\"; MAPS > Area 0 > " +
                       pb->text_of("lblMaps28") + " (mapa automatico, " + std::to_string(A.pip_explored.size()) + " ponto(s) explorado(s))");
                    A.panel = pn; A.pip_mode = 0;
                }
                if (GuiScreen* iv = scr("Inventory")) {                     // v23.3: largar no chao (lixeira = picDropToWorld) e pegar de volta
                    int pick = -1;
                    for (int i = static_cast<int>(A.inv.size()) - 1; i >= 0 && pick < 0; --i) if (!equipped(i) && A.inv[static_cast<std::size_t>(i)].P.kind != "WEA") pick = i;
                    const std::size_t n_inv = A.inv.size();
                    const std::string fname = pick >= 0 ? A.inv[static_cast<std::size_t>(pick)].file : std::string();
                    A.inv_sel = pick;
                    if (const GuiWidget* w = iv->find("picDropToWorld"); w && pick >= 0) inventory_click((w->rect.x0 + w->rect.x1) * 0.5f, (w->rect.y0 + w->rect.y1) * 0.5f);
                    const bool on_ground = A.piles.size() == 1 && A.cont_store[-2].size() == 1 && A.cont_store[-2][0] == fname && A.inv.size() + 1 == n_inv;
                    const bool model = !A.piles.empty() && A.piles[0].actor >= 0;
                    open_pile(0);
                    const bool opened = A.cont_open && A.cont_ent == -2;
                    if (opened) take_from_container(0);
                    at(on_ground && opened && A.inv.size() == n_inv && A.cont_store[-2].empty(), "inventario: largou " + fname + " no chao (monte " +
                       (model ? "com o modelo do item" : "sem modelo") + "), abriu o monte e pegou de volta");
                    A.panel = 1; A.cont_open = false; A.cont_ent = -1;
                }
                A.panel = 1; refresh_inventory();
                // v23.5: a prateleira do Vault da so 3 itens (como no original); a arma de municao do teste vem do teste
                { bool has = false; for (const auto& it : A.inv) if (it.file.find("223_Autoloader.WEA") != std::string::npos) has = true;
                  if (!has) { add_item("Weapons223_Autoloader.WEA"); bool ok = false; for (const auto& it : A.inv) if (it.file.find("223_Autoloader.WEA") != std::string::npos) ok = true; LOGF("autoteste: .223 Autoloader dado pelo teste: %d", ok); } }
                A.panel = 1; refresh_inventory();
                for (int i = 0; i < static_cast<int>(A.inv.size()); ++i) if (A.inv[static_cast<std::size_t>(i)].file.find("223_Autoloader.WEA") != std::string::npos) { A.inv_sel = i; break; }
                // dois cliques no slot do item selecionado = equipar
                const std::vector<int> bp = backpack();
                for (std::size_t k = 0; k < bp.size() && k < 18; ++k) if (bp[k] == A.inv_sel) {
                    char nm[32]; std::snprintf(nm, sizeof nm, "picSlot%02zu%02zuHighlight", k / 3, k % 3);
                    if (GuiWidget* w = scr("Inventory")->find(nm)) { const float cx = (w->rect.x0 + w->rect.x1) * 0.5f, cy = (w->rect.y0 + w->rect.y1) * 0.5f; inventory_click(cx, cy); }
                }
                LiveActor* P = actor(A.player);
                if (GuiScreen* iv = scr("Inventory")) {                                  // v22.4: dano da municao, pente e peso como no original
                    const App::Item* w = eq(EQ_HAND1);
                    const std::string dv = iv->text_of("lblHand1DamageValue"), av = iv->text_of("lblHand1AmmoValue"), wv = iv->text_of("lblWeightValue");
                    at(w && w->P.ammo_type >= 0 && w->P.dmg_max > 0 && av.find('/') != std::string::npos,
                       "inventario: arma de municao com dano da municao e pente (Damage " + dv + ", Ammo " + av + ")");
                    at(wv.find(" / ") != std::string::npos && std::isdigit(static_cast<unsigned char>(wv[0])), "inventario: peso total (Total Weight " + wv + ")");
                }
                at(P && A.equip[2] >= 0 && P->range > 5.f, "inventario: arma equipada na mao 1 (" + (P ? P->weapon_name : std::string("-")) + ", alcance " + (P ? std::to_string(static_cast<int>(P->range)) : std::string("0")) + ")");
                if (P && A.equip[2] >= 0) {                                      // v23.1: municao: tiro gasta o pente; vazio recarrega (Maintenance) ou avisa
                    App::Item& w = A.inv[static_cast<std::size_t>(A.equip[2])];
                    if (w.P.ammo_capacity > 0) {
                        int boxes = 0; for (const auto& it : A.inv) if (it.P.kind == "AMO" && (it.P.ammo_id == w.P.ammo_type || it.P.ammo_id == w.P.ammo_type2)) ++boxes;
                        const int before = w.P.ammo_loaded; const std::size_t inv_before = A.inv.size();
                        A.toast.clear(); P->cooldown = 0;
                        const bool shot = player_has_round(*P, static_cast<float>(A.t));
                        App::Item& w2 = A.inv[static_cast<std::size_t>(A.equip[2])];
                        const bool ok = before > 0 ? (shot && w2.P.ammo_loaded == before - 1)
                                      : boxes > 0 ? (!shot && w2.P.ammo_loaded == w2.P.ammo_capacity && A.inv.size() == inv_before - 1 && P->a.cur_anim == AN_RELOAD)
                                                  : (!shot && !A.log_lines.empty() && A.log_lines.back() == "-" + tr("Sem munição para esta arma."));
                        at(ok, "municao: " + std::string(before > 0 ? "o tiro gastou uma bala" : boxes > 0 ? "pente vazio: recarregou com uma caixa (" + P->a.clip_names[AN_RELOAD] + ")" : "sem municao: avisou") +
                               " (" + std::to_string(w2.P.ammo_loaded) + "/" + std::to_string(w2.P.ammo_capacity) + ", " + std::to_string(boxes) + " caixa(s) de municao)");
                        if (boxes == 0) {                                        // e a recarga: uma caixa da municao certa (prototipo .AMO da demo)
                            std::string amo;
                            for (const ResEntry* e : A.vfs.list(RT_AMO)) {
                                Prototype AP;
                                if (read_prototype(A.vfs, e->name + ".AMO", AP) && (AP.ammo_id == w2.P.ammo_type || AP.ammo_id == w2.P.ammo_type2)) { amo = e->name + ".AMO"; break; }
                            }
                            const int cap = w2.P.ammo_capacity;
                            if (!amo.empty() && add_item(amo)) {
                                P->cooldown = 0;
                                const bool shot2 = player_has_round(*P, static_cast<float>(A.t));
                                App::Item& w3 = A.inv[static_cast<std::size_t>(A.equip[2])];
                                at(!shot2 && w3.P.ammo_loaded == cap && P->a.cur_anim == AN_RELOAD,
                                   "municao: com uma caixa (" + amo + ") recarregou (" + std::to_string(w3.P.ammo_loaded) + "/" + std::to_string(cap) + ", " + P->a.clip_names[AN_RELOAD] + ")");
                                P->cooldown = 0;
                                const bool shot3 = player_has_round(*P, static_cast<float>(A.t));
                                at(shot3 && A.inv[static_cast<std::size_t>(A.equip[2])].P.ammo_loaded == cap - 1, "municao: o tiro seguinte gastou uma bala (" + std::to_string(cap - 1) + "/" + std::to_string(cap) + ")");
                            } else at(false, "municao: nenhuma municao da demo serve nesta arma");
                        }
                    }
                }
                // v23.2: modos de ataque como no original (o print: "BURST" / "AP18" na 9mm Machine Pistol) e os textos do registro do F3.exe
                if (P && add_item("Weapons9mmMachinePistol.WEA") && add_item("Ammo9mm.AMO")) {
                    const int saved = A.equip[EQ_HAND1];
                    for (int i = static_cast<int>(A.inv.size()) - 1; i >= 0; --i) if (A.inv[static_cast<std::size_t>(i)].file == "Weapons9mmMachinePistol.WEA") { A.equip[EQ_HAND1] = i; break; }
                    refresh_inventory(); apply_player_weapon();
                    std::string list; for (const ModeView& m : player_modes()) list += (list.empty() ? "" : ", ") + m.caption + " " + std::to_string(static_cast<int>(m.ap + 0.5f)) + "AP";
                    at(list.find("SINGLE") != std::string::npos && list.find("BURST") != std::string::npos && list.find("TARGETED") != std::string::npos && list.find("RELOAD") != std::string::npos,
                       "modos da 9mm Machine Pistol: " + list);
                    for (int k = 0; k < 6 && current_mode() && current_mode()->kind != 1; ++k) cycle_weapon_mode();
                    GuiScreen* ab = scr("Actionbar");
                    const std::string mt = ab ? ab->text_of("lblWeapon01Mode_up") : "", apt = ab ? ab->text_of("lblWeapon01AP_up") : "";
                    at(mt == "BURST" && apt == "AP18", "barra de acoes: modo \"" + mt + "\" e \"" + apt + "\" na mao (o print do original: BURST / AP18)");
                    App::Item& mp = A.inv[static_cast<std::size_t>(A.equip[EQ_HAND1])];
                    const int b0 = mp.P.ammo_loaded;
                    P->cooldown = 0;
                    const bool fired = player_has_round(*P, static_cast<float>(A.t));
                    const int used = b0 - A.inv[static_cast<std::size_t>(A.equip[EQ_HAND1])].P.ammo_loaded;
                    at(fired && used == std::min(b0, 6) && P->burst_left == used - 1 && P->attack_anim == AN_BURST && P->a.has(AN_BURST),
                       "rajada: gastou " + std::to_string(used) + " bala(s) de uma vez (GWAM [2] = 6), animacao " + P->a.clip_names[AN_BURST]);
                    P->burst_left = 0;
                    for (int k = 0; k < 6 && current_mode() && !current_mode()->reload; ++k) cycle_weapon_mode();
                    const std::size_t nl = A.log_lines.size();
                    P->cooldown = 0;
                    const bool rl = reload_player_weapon(true);
                    at(rl && A.log_lines.size() > nl && A.log_lines.back() == "-Reload!", "modo RELOAD: recarregou e o registro mostra \"" + (A.log_lines.empty() ? std::string() : A.log_lines.back()) + "\" (como no print)");
                    A.sneaking = false; on_click(scr("Actionbar"), "btnSneak");
                    const std::string sn = A.log_lines.empty() ? std::string() : A.log_lines.back();
                    on_click(scr("Actionbar"), "btnSneak");
                    at(sn == "-You begin to sneak." && A.log_lines.back() == "-You stop sneaking.", "Sneak: \"" + sn + "\" / \"" + A.log_lines.back() + "\" (textos do F3.exe)");
                    A.equip[EQ_HAND1] = saved; A.weap_mode = 0; refresh_inventory(); apply_player_weapon();
                }
                {   // v22.3: veste uma armadura achada e confere as resistencias (GIAR) na tela
                    for (int i = 0; i < static_cast<int>(A.inv.size()); ++i) if (A.inv[static_cast<std::size_t>(i)].P.kind == "ARM" && A.inv[static_cast<std::size_t>(i)].P.has_resist && !equipped(i) && !is_helmet(A.inv[static_cast<std::size_t>(i)])) { A.equip[EQ_BODY] = i; break; }
                    refresh_inventory(); apply_player_weapon();
                    const App::Item* b = eq(EQ_BODY);
                    const App::Item* hd = eq(EQ_HEAD);
                    if (GuiScreen* iv = scr("Inventory"); iv && b && b->P.has_resist)          // v22.4: faixa "metade-maximo" (Ball 16-32 no original)
                        at(iv->text_of("lblBodyBallValue") == std::to_string(b->P.resist[0] / 2) + "-" + std::to_string(b->P.resist[0]), "inventario: resistencia em faixa como no original (Ball " + iv->text_of("lblBodyBallValue") + ")");
                    at(!b || (actor(A.player) && actor(A.player)->resist[5] == std::min(90, b->P.resist[5] + (hd && hd->P.has_resist ? hd->P.resist[5] : 0))), std::string("inventario: resistencias da armadura vestida (") + (b ? b->name + ": Norm " + std::to_string(b->P.resist[5]) + "%, Ball " + std::to_string(b->P.resist[0]) + "%" : std::string("nenhuma armadura com GIAR")) + ")");
                }
            } else if (el > 3.2 && A.at_kill == -8) { at_shot("8_inventario"); A.panel = 0; A.at_kill = 0; next(8); }
            break;

        case 8:   // v22.4: modo de ataque na camera isometrica: W segurado anda; o clique no chao nao anda
            if (el > 0.5 && A.at_kill == 0) {
                A.at_kill = -11; A.attack_mode = true; A.fp = false;
                if (LiveActor* P = actor(A.player)) {
                    P->path.clear(); P->target = -1; A.at_p0[0] = P->a.pos[0]; A.at_p0[1] = P->a.pos[2];
                    // v23.3: com as portas fechadas bloqueando (e a camera em azimute 0) a frente pode ser uma porta: gira a camera para um lado livre
                    for (int k = 0; k < 8; ++k) {
                        const float az = A.cam.az + 45.f * static_cast<float>(k), r = az * kPi / 180.f;
                        if (A.ground.walkable(P->a.pos[0], P->a.pos[2], P->a.pos[1], P->a.pos[0] + std::sin(r) * 6.f, P->a.pos[2] + std::cos(r) * 6.f)) { A.cam.az = az; break; }
                    }
                }
                A.at_keys.insert('W');
            } else if (el > 2.0 && A.at_kill == -11) {
                A.at_keys.clear(); A.at_kill = -12;
                LiveActor* P = actor(A.player);
                const float moved = P ? std::hypot(P->a.pos[0] - A.at_p0[0], P->a.pos[2] - A.at_p0[1]) : 0.f;
                at(moved > 2.f, "modo de ataque: W segurado andou " + std::to_string(static_cast<int>(moved * 10) / 10.0).substr(0, 4) + " unidades (W A S D na camera isometrica)");
            } else if (el > 2.6 && A.at_kill == -12) {
                LiveActor* P = actor(A.player);
                at(P && P->path.empty(), "modo de ataque: soltou o W e o jogador parou");
                A.attack_mode = false; A.at_kill = 0; next(10);
            }
            break;

        case 10:  // v23: selecao sob o mouse (tinta ciano + discos) e efeitos das armas
            if (el > 0.3 && A.at_kill == 0) {
                if (A.dlg_open) close_dialog();                                  // a selecao nao aparece com o dialogo aberto (como no original)
                int best = -1; float bd = 1e30f;
                const LiveActor* P = actor(A.player);
                for (std::size_t i = 0; i < A.game_actors.size(); ++i) {
                    const LiveActor& L = *A.game_actors[i];
                    if (static_cast<int>(i) == A.player || !L.creature || L.dead || L.hidden || !P) continue;
                    const float d = std::hypot(L.a.pos[0] - P->a.pos[0], L.a.pos[2] - P->a.pos[2]);
                    if (d < bd) { bd = d; best = static_cast<int>(i); }
                }
                A.force_hover = best; A.at_kill = -21;
                if (const LiveActor* T = actor(best)) at_focus(*T, 7.f);   // perto: o original so mostra quem esta na luz em volta do jogador
            } else if (A.at_kill == -21 && el > 1.4 && (el > 4.0 || [] { int n = 0; for (const VfxModelDraw& d : A.fx_draw) if (d.tag == "sel") ++n; return n >= 2; }())) {
                // v23.1: espera os discos aparecerem (a 4 quadros/s o efeito ainda nao tinha nascido em 1,4 s)
                int discs = 0; bool tint = false;
                for (const VfxModelDraw& d : A.fx_draw) if (d.tag == "sel") ++discs;
                for (const VfxTint& t : A.fx_tints) if (t.tag == "sel") tint = true;
                const LiveActor* T = actor(A.force_hover);
                at(A.sel_actor == A.force_hover && A.sel_fx != 0 && tint && discs >= 2,
                   "selecao: " + std::string(T ? T->name : "?") + " com a tinta ciano e " + std::to_string(discs) + " discos (FX_Selection_Critter_Medium_01)");
                at_shot("8_selecao");
                if (A.dlg_open) close_dialog();                                  // v23.1: o script do Frank puxa conversa sozinho quando o jogador chega perto
                context_menu_open();                                              // v23: menu de contexto no mesmo alvo
                std::string labels; for (const auto& it : A.cm_items) labels += (labels.empty() ? "" : "/") + it.first;
                at(A.cm_open && A.cm_items.size() >= 3 && A.cm_items.back().first == stf1(158), "menu de contexto: " + labels);
                A.at_kill = -22;
            } else if (el > 2.0 && A.at_kill == -22) {
                at_shot("9_menu_contexto");
                int look = -1; for (std::size_t i = 0; i < A.cm_items.size(); ++i) if (A.cm_items[i].second == CM_LOOK) look = static_cast<int>(i);
                const std::size_t n0 = A.log_lines.size(), w0 = A.world_texts.size();
                if (look >= 0) { const CmGeom g = cm_geom(); A.vx = g.x0 + 10.f; A.vy = g.y0 + g.pad + g.row * (static_cast<float>(look) + 0.5f); context_menu_click(); }
                {   // v23.4: Look mostra a descricao em cima do alvo (como o original); sem modelo, no registro
                    const bool sp = A.world_texts.size() > w0 || std::any_of(A.world_texts.begin(), A.world_texts.end(), [](const App::WorldText& w) { return w.speech; });
                    at(sp || A.log_lines.size() > n0, std::string("menu de contexto: Look mostrou a descricao ") + (sp ? "em cima do alvo: " + A.world_texts.back().text : "no registro: " + (A.log_lines.empty() ? std::string("-") : A.log_lines.back())));
                }
                std::size_t models = 0; for (const auto& kv : A.fx_models) if (kv.second && kv.second->g.uploaded) ++models;
                A.at_lines.push_back("[INFO]  efeitos: " + std::to_string(A.wpn_fx.size()) + " de arma sempre ligados, " + std::to_string(models) + " modelos de efeito montados, " +
                                     std::to_string(A.fx_lights.size()) + " luzes de efeito");
                A.force_hover = -1; A.at_kill = 0; at_focus_back(); next(11);
            }
            break;

        case 11: {  // v23.1: controle (gamepad) injetado: o jogo faz o mesmo que com o mouse e o teclado
            static PadState ps;
            static float mx0 = 0, fov0 = 0, p0[2] = {0, 0};
            auto send = [&](std::uint32_t buttons, float lx = 0, float ly = 0, float rx = 0, float ry = 0, float rt = 0) {
                ps.connected = true; ps.name = "autoteste"; ps.buttons = buttons; ps.lx = lx; ps.ly = ly; ps.rx = rx; ps.ry = ry; ps.rt = rt;
                pad_inject(true, ps);
            };
            if (A.dlg_open) close_dialog();
            if (A.at_kill == 0) { A.panel = 0; A.attack_mode = false; send(0); A.at_kill = -31; }
            else if (A.at_kill == -31 && el > 0.3) {
                at(g_pad.connected, "controle: conectado (" + ps.name + ")");
                A.mx = A.w / 2; A.my = A.h / 2; mx0 = static_cast<float>(A.mx);
                send(0, 0, 0, 1.f, 0); A.at_kill = -32;                                  // stick direito para a direita
            } else if (A.at_kill == -32 && el > 0.8) {
                at(static_cast<float>(A.mx) > mx0 + 40.f, "controle: stick direito moveu o cursor " + std::to_string(static_cast<int>(static_cast<float>(A.mx) - mx0)) + " px");
                send(PAD_Y); A.at_kill = -33;                                             // Y = inventario
            } else if (A.at_kill == -33 && el > 1.0) {
                at(A.panel == 1, "controle: Y abriu o inventario");
                send(0); A.at_kill = -34;
            } else if (A.at_kill == -34 && el > 1.2) {
                send(PAD_B); A.at_kill = -35;                                             // B = Esc (fecha)
            } else if (A.at_kill == -35 && el > 1.4) {
                at(A.panel == 0, "controle: B fechou o inventario");
                send(0); fov0 = A.cam.fov; A.at_kill = -36;
            } else if (A.at_kill == -36 && el > 1.6) {
                send(PAD_LB); A.at_kill = -37;                                            // LB = zoom (roda para tras)
            } else if (A.at_kill == -37 && el > 1.9) {
                at(std::fabs(A.cam.fov - fov0) > 0.5f, "controle: LB mudou o zoom (fov " + std::to_string(fov0).substr(0, 4) + " -> " + std::to_string(A.cam.fov).substr(0, 4) + ")");
                send(0); A.at_kill = -38;
            } else if (A.at_kill == -38 && el > 2.1) {
                if (const LiveActor* P = actor(A.player)) {
                    p0[0] = P->a.pos[0]; p0[1] = P->a.pos[2];
                    for (int k = 0; k < 8; ++k) {                                         // v23.3: camera virada para um lado livre (portas fechadas bloqueiam)
                        const float az = A.cam.az + 45.f * static_cast<float>(k), r = az * kPi / 180.f;
                        if (A.ground.walkable(P->a.pos[0], P->a.pos[2], P->a.pos[1], P->a.pos[0] + std::sin(r) * 6.f, P->a.pos[2] + std::cos(r) * 6.f)) { A.cam.az = az; break; }
                    }
                }
                send(0, 0, 1.f); A.at_kill = -39;                                         // stick esquerdo para cima: anda (fora do modo de ataque)
            } else if (A.at_kill == -39 && el > 3.4) {
                const LiveActor* P = actor(A.player);
                const float moved = P ? std::hypot(P->a.pos[0] - p0[0], P->a.pos[2] - p0[1]) : 0.f;
                at(moved > 1.5f && !A.attack_mode, "controle: stick esquerdo andou " + std::to_string(static_cast<int>(moved * 10) / 10.0).substr(0, 4) + " unidades (sem modo de ataque)");
                send(0); A.at_kill = -40;
            } else if (A.at_kill == -40 && el > 3.8) {
                const LiveActor* P = actor(A.player);
                at(P && P->path.empty(), "controle: soltou o stick e o jogador parou");
                send(0, 0, 0, 0, 0, 1.f); A.at_kill = -41;                                // RT = modo de ataque
            } else if (A.at_kill == -41 && el > 4.0) {
                at(A.attack_mode, "controle: RT ligou o modo de ataque");
                send(0); A.at_kill = -42;
            } else if (A.at_kill == -42 && el > 4.2) {
                send(0, 0, 0, 0, 0, 1.f); A.at_kill = -43;
            } else if (A.at_kill == -43 && el > 4.4) {
                at(!A.attack_mode, "controle: RT de novo desligou");
                send(0); A.at_kill = -44;
            } else if (A.at_kill == -44 && el > 4.6) {
                pad_inject(false);
                A.at_kill = 0; next(13);
            }
            break;
        }

        case 13: {  // v23.2: 04_0202_Spelunking (21 coiotes e 16 radescorpioes com script) e a morte do jogador
            static std::vector<std::array<float, 3>> p0;
            static int victim = -1;
            auto kind_of = [](const LiveActor& L) -> int {
                if (L.a.entity < 0) return 0;
                const std::string& sc = A.game_map.map().entities[static_cast<std::size_t>(L.a.entity)].script;
                return sc.find("Coyote") != std::string::npos ? 1 : sc.find("Radscorpion") != std::string::npos ? 2 : 0;
            };
            if (A.dlg_open) close_dialog();
            if (A.msg_open && A.at_kill != -55 && A.at_kill != -56) close_message(2);
            if (A.at_kill == 0) { A.world.globals.clear(); start_loading("04_0202_Spelunking"); A.at_kill = -50; A.at_t0 = A.t; break; }
            if (A.at_kill == -50) {
                if (A.mode != Mode::Game || A.game_map.map().name != "04_0202_Spelunking") { if (el > 60) { at(false, "Spelunking: nao carregou em 60 s"); next(9); } break; }
                if (el < 2.0) break;
                int nc = 0, nr = 0, sc = 0;
                p0.assign(A.game_actors.size(), {0, 0, 0});
                for (std::size_t i = 0; i < A.game_actors.size(); ++i) {
                    const LiveActor& L = *A.game_actors[i]; p0[i] = {L.a.pos[0], L.a.pos[1], L.a.pos[2]};
                    const int k = kind_of(L); if (k == 1) ++nc; if (k == 2) ++nr; if (k && L.scripted) ++sc;
                }
                at(nc == 21 && nr == 16 && sc == 37, "Spelunking: " + std::to_string(nc) + " coiotes (00_Animals_Coyote) e " + std::to_string(nr) + " radescorpioes (00_Radscorpion_Small), " + std::to_string(sc) + " com o script rodando");
                A.at_kill = -51; A.at_t0 = A.t; break;
            }
            // o jogador vai para a FRENTE do bicho (o script so ve quem esta no cone de visao: GetFacing x GetDirectionToEntity) e bate nele
            auto provoke = [&](int k) -> int {
                LiveActor* P = actor(A.player); int best = -1; float bd = 1e9f;
                for (std::size_t i = 0; P && i < A.game_actors.size(); ++i) {
                    const LiveActor& L = *A.game_actors[i]; if (kind_of(L) != k || L.dead) continue;
                    const float d = std::hypot(L.a.pos[0] - P->a.pos[0], L.a.pos[2] - P->a.pos[2]); if (d < bd) { bd = d; best = static_cast<int>(i); }
                }
                if (!P || best < 0) return -1;
                const LiveActor& V = *A.game_actors[static_cast<std::size_t>(best)];
                at_focus(V, 0.f, 55.f);
                for (int j = 0; j < 16; ++j) {
                    const float a = V.a.yaw + (j % 2 ? 1.f : -1.f) * static_cast<float>((j + 1) / 2) * 0.2f, r = 6.f;
                    const float x = V.a.pos[0] + std::sin(a) * r, z = V.a.pos[2] + std::cos(a) * r; float y;
                    if (!A.ground.blocked(x, z) && A.ground.top(x, z, y)) { P->a.pos[0] = x; P->a.pos[1] = y; P->a.pos[2] = z; P->path.clear(); P->a.yaw = std::atan2(V.a.pos[0] - x, V.a.pos[2] - z); break; }
                }
                if (std::getenv("F3VB_TRACE_SPEL")) A.world.trace = id_of_actor(best);
                P->hp = P->max_hp; P->target = best; A.at_x = static_cast<float>(P->hp);
                return best;
            };
            if (A.at_kill == -51 && el > 15.0) {    // os scripts fazem os bichos passear (A_Wander / A_MoveToPosition)
                int moved[3] = {0, 0, 0}, walk = 0, ground = 0, tot = 0;
                for (std::size_t i = 0; i < A.game_actors.size() && i < p0.size(); ++i) {
                    const LiveActor& L = *A.game_actors[i]; const int k = kind_of(L); if (!k) continue;
                    ++tot;
                    if (std::hypot(L.a.pos[0] - p0[i][0], L.a.pos[2] - p0[i][2]) > 0.5f) ++moved[k];
                    if (L.a.cur_anim == AN_WALK || L.a.cur_anim == AN_RUN) ++walk;
                    float gy; if (A.ground.height(L.a.pos[0], L.a.pos[2], L.a.pos[1] + 0.1f, gy) && std::fabs(gy - L.a.pos[1]) < 0.05f) ++ground;
                }
                at(moved[1] >= 15 && moved[2] >= 10, "Spelunking: em 15 s o script fez " + std::to_string(moved[1]) + " coiote(s) e " + std::to_string(moved[2]) + " radescorpiao(oes) passearem (A_Wander), " + std::to_string(walk) + " andando agora");
                at(ground == tot, "Spelunking: " + std::to_string(ground) + " de " + std::to_string(tot) + " bichos com os pes no chao depois de passear");
                bool idle = true; for (const auto& L : A.game_actors) if (kind_of(*L) && (L->hostile || L->target == A.player)) idle = false;
                at(idle, "Spelunking: ninguem ataca sozinho (coiotes WARY com o time 1: SetTeamAttitude(time, 1, 2) no OnCreate; radescorpioes neutros)");
                // os coiotes sao WARY e os radescorpioes neutros: so revidam. Primeiro um radescorpiao, depois um coiote
                A.equip[EQ_HAND1] = -1; apply_player_weapon();          // de mao vazia (soco): o bicho nao morre no primeiro golpe
                victim = provoke(2);
                A.at_kill = victim >= 0 ? -58 : -59; A.at_t0 = A.t; break;
            }
            if (A.at_kill == -58 || A.at_kill == -52) {
                LiveActor* P = actor(A.player);
                if (!P || victim < 0) { A.at_kill = -53; A.at_t0 = A.t; break; }
                {   // v23.3: o bicho passeando (A_Wander) pode parar num lugar sem caminho (Wine a 4 quadros/s: "distancia 12, caminho 0");
                    // uma vez so, o jogador vai de novo para a frente dele (o mesmo que o provoke faz no comeco)
                    static double reprov_t0 = -1.0;
                    if (reprov_t0 != A.at_t0) {
                        const LiveActor& V0 = *A.game_actors[static_cast<std::size_t>(victim)];
                        if (el > 8.0 && P->target == victim && P->path.empty() && V0.hp == V0.max_hp &&
                            std::hypot(P->a.pos[0] - V0.a.pos[0], P->a.pos[2] - V0.a.pos[2]) > P->range + 2.f) {
                            reprov_t0 = A.at_t0;
                            LOGF("autoteste: Spelunking: sem caminho ate o bicho (%.0f unidades): o jogador vai para a frente dele de novo", std::hypot(P->a.pos[0] - V0.a.pos[0], P->a.pos[2] - V0.a.pos[2]));
                            victim = provoke(A.at_kill == -58 ? 2 : 1);
                            if (victim < 0) { A.at_kill = -53; A.at_t0 = A.t; break; }
                        }
                    }
                }
                const LiveActor& V = *A.game_actors[static_cast<std::size_t>(victim)];
                A.cam.tx = V.a.pos[0]; A.cam.ty = V.a.pos[1]; A.cam.tz = V.a.pos[2];
                if (V.hp < V.max_hp && P->target == victim) P->target = -1;   // um golpe so (o bicho nao morre antes de revidar)
                if ((V.target == A.player && P->hp < static_cast<int>(A.at_x)) || el > 90.0) {      // v24.3: era 30 s de relogio: a 4 quadros por segundo isso da poucos segundos de jogo
                    const bool rad = A.at_kill == -58;
                    at(V.target == A.player && P->hp < static_cast<int>(A.at_x), std::string("Spelunking: o jogador bateu ") + (rad ? "num radescorpiao (modelo HumFWir do .CRT da demo) e ele revidou (State_Com_Stupid" : "num coiote e ele revidou (OnAttacked") +
                       " -> A_Attack; vida do jogador " + std::to_string(static_cast<int>(A.at_x)) + " -> " + std::to_string(P->hp) + ", dele " + std::to_string(V.hp) + "/" + std::to_string(V.max_hp) + ") em " + std::to_string(static_cast<int>(el)) + " s" +
                       (V.target == A.player ? std::string() : " [alvo do jogador " + std::to_string(P->target) + ", distancia " + std::to_string(static_cast<int>(std::hypot(P->a.pos[0] - V.a.pos[0], P->a.pos[2] - V.a.pos[2]))) + ", caminho " + std::to_string(P->path.size()) + "]"));
                    at_shot(rad ? "8_spelunking_radescorpiao" : "8_spelunking_coiote");
                    if (rad) { LiveActor& R = *A.game_actors[static_cast<std::size_t>(victim)]; if (!R.dead) { R.hp = 1; kill_actor(R, victim, P); } P->target = -1; victim = provoke(1); A.at_kill = victim >= 0 ? -52 : -53; }
                    else { P->target = -1; A.at_kill = -53; }            // o jogador para de bater: o coiote termina o servico
                    A.at_t0 = A.t;
                }
                break;
            }
            if (A.at_kill == -59) { A.at_kill = -53; A.at_t0 = A.t; break; }
            if (A.at_kill == -53) {   // morte do jogador: os bichos terminam o servico (vida baixa); se nao, um golpe final
                LiveActor* P = actor(A.player);
                if (!P) { next(9); break; }
                if (P->hp > 2 && !P->dead) { P->hp = 2; A.attack_mode = true; go_to(*P, P->a.pos[0] + 6.f, P->a.pos[2]); }   // morre andando e em modo de ataque (o caso do "You have died" em pe)
                if (!P->dead && el > 20.0) { int ai = -1; for (std::size_t i = 0; i < A.game_actors.size(); ++i) if (kind_of(*A.game_actors[i]) && !A.game_actors[i]->dead) { ai = static_cast<int>(i); break; } if (ai >= 0) { P->hp = 1; kill_actor(*P, A.player, A.game_actors[static_cast<std::size_t>(ai)].get()); } }
                if (P->dead) {
                    at(el <= 20.0, "morte do jogador: os bichos mataram o jogador (vida 2 -> 0) em " + std::to_string(static_cast<int>(el)) + " s");
                    bool logged = false; for (const auto& l : A.log_lines) if (l == "-You have died.") logged = true;
                    at(logged, "morte do jogador: \"-You have died.\" no log (texto do original)");
                    A.at_kill = -54; A.at_t0 = A.t;
                }
                break;
            }
            if (A.at_kill == -54) {
                LiveActor* P = actor(A.player);
                if (P) { A.cam.tx = P->a.pos[0]; A.cam.ty = P->a.pos[1]; A.cam.tz = P->a.pos[2]; A.cam.fov = A.lim.fov_min; A.cam.el = 55.f; }
                if (P && el > 3.0) {   // o corpo caiu (antes ficava em pe com "You have died")
                    float lo = 1e9f, hi = -1e9f, gy = P->a.pos[1];
                    A.ground.height(P->a.pos[0], P->a.pos[2], P->a.pos[1] + 1.f, gy);
                    float M[16]; P->a.model_matrix(M);
                    for (const auto& w : P->a.parts[0].scene.joint_world) { const float y = M[1] * w.m[12] + M[5] * w.m[13] + M[9] * w.m[14] + M[13]; lo = std::min(lo, y - gy); hi = std::max(hi, y - gy); }
                    char b[160]; std::snprintf(b, sizeof b, "ossos de %.1f a %.1f acima do chao (altura %.1f), animacao %s", lo, hi, P->a.height, P->a.clip_names[P->a.cur_anim].c_str());
                    at(hi - std::max(0.f, lo) < P->a.height * 0.6f && (P->a.cur_anim == AN_DEATH || P->a.cur_anim == AN_KNOCK), std::string("morte do jogador: o corpo caiu no chao - ") + b);
                    int still = 0; for (const auto& L : A.game_actors) if (kind_of(*L) && L->target == A.player) ++still;
                    at(still == 0, "morte do jogador: os bichos pararam de atacar o corpo (" + std::to_string(still) + " ainda mirando)");
                    at_shot("8_morte_jogador");
                    A.at_kill = -55; A.at_t0 = A.t;
                }
                break;
            }
            if (A.at_kill == -55) {
                if (A.msg_open) {
                    at(true, "morte do jogador: caixa \"You have died.\" depois de 4 s (DONE volta ao menu)");
                    at_shot("8_morte_caixa"); A.at_kill = -56; A.at_t0 = A.t;
                } else if (el > 8.0) { at(false, "morte do jogador: a caixa de mensagem nao abriu"); A.at_kill = 0; next(9); }
                break;
            }
            if (A.at_kill == -56 && el > 1.0) {
                close_message(2);
                A.at_kill = -57; A.at_t0 = A.t; break;
            }
            if (A.at_kill == -57 && el > 1.5) {
                at(A.mode == Mode::MainMenu, "morte do jogador: DONE voltou ao menu principal");
                A.at_kill = 0; next(9);
            }
            break;
        }

        case 9: {
            SYSTEMTIME st; GetLocalTime(&st);
            char stamp[64]; std::snprintf(stamp, sizeof stamp, "%02d-%02d-%02d_%02d-%02d-%02d", st.wMonth, st.wDay, st.wYear % 100, st.wHour, st.wMinute, st.wSecond);
            const std::string path = path_join(path_join(A.exe, "logs"), std::string("autoteste_") + stamp + ".txt");
            if (FILE* fp = _wfopen(widen(path).c_str(), L"wb")) {
                std::fprintf(fp, "%s - teste de desenvolvimento (%s)\r\n\r\n", kVersion, A.demo_dir.c_str());
                for (const std::string& l : A.at_lines) std::fprintf(fp, "%s\r\n", l.c_str());
                {   // v23.1: natives que os scripts chamaram e nenhum codigo tratou (o que ainda falta dos scripts da demo)
                    std::string un;
                    for (const auto& kv : A.world.unknown_natives) un += " " + kv.first + " x" + std::to_string(kv.second);
                    std::fprintf(fp, "\r\nnatives sem efeito chamadas pelos scripts:%s\r\n", un.empty() ? " nenhuma" : un.c_str());
                }
                std::fprintf(fp, "\r\nRESULTADO: %s (%d falha(s))\r\n", A.at_fail ? "HA FALHAS" : "TUDO OK", A.at_fail);
                std::fclose(fp);
            }
            LOGF("autoteste terminado: %d falha(s) -> %s", A.at_fail, path.c_str());
            A.autotest = false;
            PostMessageW(A.hwnd, WM_CLOSE, 0, 0);
            break;
        }
        default: break;
    }
}

// v22.2: tela LOAD GAME / SAVE GAME (Options_Load do original): lista de espacos na caixa preta da esquerda (a partir do rotulo
// lblGameSlot), foto do jogo no quadro de cima, as tres linhas de informacao (nome e lugar, data e hora, tempo de jogo e vida)
struct SaveListGeo { float x0 = 0, y0 = 0, x1 = 0, row = 16; float tx0 = 0, ty0 = 0, tx1 = 0, ty1 = 0; bool ok = false; };
SaveListGeo save_geo() {
    SaveListGeo g;
    GuiScreen* s = scr("Options_Load");
    if (!s) return g;
    const GuiWidget* lb = s->find("lblGameSlot");
    const GuiWidget* bg = s->find("picBackground");
    if (!lb || !bg) return g;
    g.x0 = static_cast<float>(lb->rect.x0) - 6.f; g.x1 = static_cast<float>(bg->rect.x0) + 372.f; g.y0 = static_cast<float>(lb->rect.y0) - 2.f;
    g.tx0 = static_cast<float>(bg->rect.x0) + 468.f; g.ty0 = static_cast<float>(bg->rect.y0) + 70.f; g.tx1 = g.tx0 + 294.f; g.ty1 = g.ty0 + 174.f;
    g.ok = true;
    return g;
}
int save_row_at(float vx, float vy) {
    const SaveListGeo g = save_geo();
    if (!g.ok || vx < g.x0 || vx > g.x1 || vy < g.y0) return -1;
    const int r = static_cast<int>((vy - g.y0) / g.row);
    return r >= 0 && r <= kSaveSlots ? r : -1;
}
void draw_save_screen() {
    GuiScreen* s = scr("Options_Load");
    const SaveListGeo g = save_geo();
    if (!s || !g.ok) return;
    if (!A.slots_scanned) scan_saves();
    s->set_text("lblGameSlot", "");
    const std::uint8_t green[4] = {0, 230, 60, 255}, dim[4] = {0, 140, 40, 255}, hi[4] = {255, 255, 120, 255};
    for (int i = 0; i <= kSaveSlots; ++i) {
        const App::SaveSlot& sl = A.slots[static_cast<std::size_t>(i)];
        const float y = g.y0 + g.row * static_cast<float>(i);
        if (i == A.slot_sel) A.gl->rect(g.x0, y, g.x1, y + g.row - 1.f, 0.f, 0.35f, 0.08f, 0.55f);
        char head[32]; if (i == 0) std::snprintf(head, sizeof head, "QUICKSAVE"); else std::snprintf(head, sizeof head, "SLOT %02d", i);
        std::string line = std::string(head) + ":  " + (sl.used ? sl.name + " - " + pretty_map_name(sl.map) : tr("Espaço vazio"));
        A.gl->text("Arial", 12, g.x0 + 8.f, y + 1.f, cp(line), i == A.slot_sel ? hi : (sl.used ? green : dim), 0);
    }
    // foto e informacoes do espaco escolhido
    const App::SaveSlot* sel = A.slot_sel >= 0 ? &A.slots[static_cast<std::size_t>(A.slot_sel)] : nullptr;
    if (sel && sel->used && A.slot_thumb) A.gl->image("@savethumb", g.tx0, g.ty0, g.tx1, g.ty1);
    else if (sel && !sel->used && !A.snap.empty()) {                              // espaco vazio durante o jogo: mostra a foto do jogo agora
        Image im; im.w = kThumbW; im.h = kThumbH; im.rgba.resize(static_cast<std::size_t>(kThumbW) * kThumbH * 4);
        for (int y = 0; y < kThumbH; ++y) for (int x = 0; x < kThumbW; ++x) {
            const std::uint8_t* q = &A.snap[(static_cast<std::size_t>(kThumbH - 1 - y) * kThumbW + x) * 3];
            std::uint8_t* o = &im.rgba[(static_cast<std::size_t>(y) * kThumbW + x) * 4];
            o[0] = q[0]; o[1] = q[1]; o[2] = q[2]; o[3] = 255;
        }
        static const void* made = nullptr;
        if (made != A.snap.data()) { A.gl->set_image("@nowthumb", im); made = A.snap.data(); }
        A.gl->image("@nowthumb", g.tx0, g.ty0, g.tx1, g.ty1);
    } else if (sel && !sel->used) A.gl->rect(g.tx0, g.ty0, g.tx1, g.ty1, 0, 0, 0, 1);
    std::string l1, l2, l3;
    if (sel && sel->used) {
        l1 = sel->name + " - " + pretty_map_name(sel->map);
        l2 = sel->when;
        char b[96]; std::snprintf(b, sizeof b, "%s %d:%02d  |  HP %d/%d", lang_pt() ? "Tempo de jogo" : "Game time", sel->minutes / 60, sel->minutes % 60, sel->hp, sel->max_hp);
        l3 = b;
    } else l1 = tr("Espaço vazio");
    s->set_text("lblSaveGameInfo01", cp(l1)); s->set_text("lblSaveGameInfo02", cp(l2)); s->set_text("lblSaveGameInfo03", cp(l3));
}

// v22.2: MAP BROWSER e OBJECT BROWSER no menu principal (como no open-vanburen), logo abaixo do QUIT, com a mesma imagem de botao
bool menu_browser_rect(int i, float& x0, float& y0, float& x1, float& y1) {
    GuiScreen* mm = scr("Mainmenu");
    const GuiWidget* q = mm ? mm->find("QuitBtn") : nullptr;
    if (!q) return false;
    x0 = static_cast<float>(q->rect.x0) + mm->offset_x; x1 = static_cast<float>(q->rect.x1) + mm->offset_x;
    y0 = static_cast<float>(q->rect.y1) + 18.f + 38.f * static_cast<float>(i); y1 = y0 + static_cast<float>(q->rect.y1 - q->rect.y0);
    return true;
}
int menu_browser_button_at(float vx, float vy) {
    for (int i = 0; i < 2; ++i) { float x0, y0, x1, y1; if (menu_browser_rect(i, x0, y0, x1, y1) && vx >= x0 && vx < x1 && vy >= y0 && vy < y1) return i; }
    return -1;
}
void draw_menu_browser_buttons() {
    float vx, vy; A.gl->to_virtual(A.mx, A.my, vx, vy);
    const int hov = A.msg_open ? -1 : menu_browser_button_at(vx, vy);
    for (int i = 0; i < 2; ++i) {
        float x0, y0, x1, y1;
        if (!menu_browser_rect(i, x0, y0, x1, y1)) return;
        const std::uint8_t tint[4] = {static_cast<std::uint8_t>(hov == i ? 255 : 235), static_cast<std::uint8_t>(hov == i ? 255 : 235), static_cast<std::uint8_t>(hov == i ? 255 : 235), 255};
        // a placa de latao do proprio f3_front_end_buttons.tga (botao EXIT GAME: x 3..187, y 246..274 na imagem): pontas com os rebites
        // e o meio esticado de uma faixa sem letras, para o texto novo ficar igual ao dos botoes do original
        const float bu0 = 3.f, bu1 = 187.f, bv0 = 246.f, bv1 = 274.f, cap = 22.f;
        A.gl->image_part("f3_front_end_buttons.tga", x0, y0, x0 + cap, y1, bu0, bv0, bu0 + cap, bv1, tint);
        A.gl->image_part("f3_front_end_buttons.tga", x0 + cap, y0, x1 - cap, y1, bu0 + cap, bv0, bu0 + cap + 10.f, bv1, tint);
        A.gl->image_part("f3_front_end_buttons.tga", x1 - cap, y0, x1, y1, bu1 - cap, bv0, bu1, bv1, tint);
        const std::uint8_t sh[4] = {40, 34, 10, 200}, c[4] = {static_cast<std::uint8_t>(hov == i ? 255 : 196), static_cast<std::uint8_t>(hov == i ? 222 : 166), static_cast<std::uint8_t>(hov == i ? 90 : 44), 255};   // amarelo das letras do original (medido: 178,151,41)
        const char* t = i == 0 ? "MAP BROWSER" : "OBJECT BROWSER";
        float px = 18.f;                                                   // v22.3: o texto cabe na placa (antes "OBJECT BROWSER" passava das pontas)
        while (px > 9.f && A.gl->text_width("Arial Black", px, t) > (x1 - x0) - 2.f * cap + 8.f) px -= 0.5f;
        const float ty = y0 + ((y1 - y0) - px * 1.15f) * 0.5f;
        A.gl->text("Arial Black", px, (x0 + x1) * 0.5f + 1.f, ty + 1.f, t, sh, 1);
        A.gl->text("Arial Black", px, (x0 + x1) * 0.5f, ty, t, c, 1);
    }
}

// v23.3: Pip-Boy como no original (Wine, 23/11; prints em docs/ANALISE_V23_3.md sec. 11). Ao abrir: as duas telas com o logo Lil-Pip
// 3000 (picLilPip2 em cima, picLilPip1 embaixo). Botoes ALARM / TASKS / MAPS / DOWNLOADS (textos 383-386): a tela de baixo mostra o titulo
// (lblMaps1) e duas colunas de 14 linhas (lblMaps11..1e e lblMaps21..2e); o escolhido fica azul com "*" a esquerda; desabilitado, cinza.
//   ALARM: "ALARM CLOCK", "Health: %d/%d" e as 14 opcoes de descanso (392-405). (Descansar ainda nao passa o tempo.)
//   TASKS: "AREA:" / "Area 0" (todo o diario da demo esta na area 0); escolhida a area: "OPEN TASKS:" e "CLOSED TASKS:" (422/423);
//          escolhida a tarefa: as entradas dela na tela de cima.
//   MAPS:  "AREA:" / "Area 0"; ADD/EDIT/DELETE NOTE, ZOOM IN/OUT (409-413, cinza ate escolher o mapa); "MAP:" / "<unnamed map 1>";
//          escolhido o mapa: o mapa automatico na tela de cima ("FULL MAP MODE", 416): fundo verde-escuro da tela, o que o jogador ja
//          viu em PRETO (a nevoa de guerra do mapa automatico), o trapezio vermelho = o que a camera mostra, o quadrado "1" = o jogador.
//          Nao ha imagem do terreno no original. Pontos verdes = personagens a vista (HIPOTESE: o print tem um ponto verde perto).
//   DOWNLOADS: "HOLODISCS:" / "Holodisc 1..5".
// Data e hora: digitos f3_digit_N.tga e mes f3_monthNN.tga nas janelas winDate/winMonth/winYear/winHour/winMinute; a demo mostra
// 18 OCT 2253 e comeca as 13:13 (o relogio do mundo dos scripts).
namespace {
// nome do rotulo da linha k (0..13) da coluna side (0 esquerda, 1 direita) no modo atual: cada modo tem a sua janela no .int
// (winTasks1: lblTask11..; winMaps1a: lblMaps11..; winDownloads1: lblDownloads11..). O ALARM tem rotulos proprios (winAlarm).
std::string pip_label(int side, int k) {
    const char* pre = A.pip_mode == 2 ? "lblTask" : A.pip_mode == 3 ? "lblMaps" : A.pip_mode == 4 ? "lblDownloads" : "";
    if (!*pre) return std::string();
    const char d = static_cast<char>(k < 9 ? '1' + k : 'a' + (k - 9));
    return std::string(pre) + static_cast<char>('1' + side) + d;
}
const std::uint8_t kPipGreen[3] = {0, 250, 0}, kPipBlue[3] = {0, 0, 250}, kPipGray[3] = {90, 96, 84};
// o que cada linha mostra (e o que o clique nela faz)
struct PipRow { std::string text; int kind = 0; int arg = 0; bool selected = false, disabled = false; };   // kind: 0 so texto, 1 area, 2 tarefa, 3 mapa, 4 nota/zoom
void pip_rows(std::vector<PipRow>& L, std::vector<PipRow>& R, std::string& title) {
    L.assign(14, PipRow{}); R.assign(14, PipRow{}); title.clear();
    char b[64];
    switch (A.pip_mode) {
        case 1: {
            title = stf1(390);
            for (int k = 0; k < 8; ++k) L[static_cast<std::size_t>(2 + k)] = PipRow{stf1(static_cast<std::uint32_t>(392 + k)), 5, k, A.pip_rest == k};
            for (int k = 0; k < 6; ++k) R[static_cast<std::size_t>(2 + k)] = PipRow{stf1(static_cast<std::uint32_t>(400 + k)), 5, 8 + k, A.pip_rest == 8 + k};
            break;
        }
        case 2: {
            title = stf1(384);
            L[0].text = stf1(408);
            std::snprintf(b, sizeof b, "Area %d", 0); L[1] = PipRow{b, 1, 0, A.pip_area == 0};
            if (A.pip_area == 0) {
                std::size_t r = 0;
                R[r++].text = stf1(422);
                for (std::size_t i = 0; i < A.world.journal.size() && r < 14; ++i) if (A.world.journal[i].state == 0)
                    R[r++] = PipRow{stf1(static_cast<std::uint32_t>(A.world.journal[i].id)), 2, static_cast<int>(i), A.pip_task == static_cast<int>(i)};
                bool any_closed = false; for (const auto& t : A.world.journal) if (t.state != 0) any_closed = true;
                if (any_closed && r + 1 < 14) {
                    ++r; R[r++].text = stf1(423);
                    for (std::size_t i = 0; i < A.world.journal.size() && r < 14; ++i) if (A.world.journal[i].state != 0)
                        R[r++] = PipRow{stf1(static_cast<std::uint32_t>(A.world.journal[i].id)), 2, static_cast<int>(i), A.pip_task == static_cast<int>(i)};
                }
            }
            break;
        }
        case 3: {
            title = stf1(385);
            L[0].text = stf1(408);
            std::snprintf(b, sizeof b, "Area %d", 0); L[1] = PipRow{b, 1, 0, A.pip_area == 0};
            for (int k = 0; k < 5; ++k) { R[static_cast<std::size_t>(k)] = PipRow{stf1(static_cast<std::uint32_t>(409 + k)), 4, k}; R[static_cast<std::size_t>(k)].disabled = A.pip_map < 0 || ((k == 1 || k == 2) && A.note_sel < 0); }
            if (A.pip_area == 0) {
                R[6].text = stf1(414);
                std::snprintf(b, sizeof b, "<unnamed map %d>", 1); R[7] = PipRow{b, 3, 0, A.pip_map == 0};
            }
            break;
        }
        case 4: {
            title = stf1(386);
            L[0].text = stf1(417);
            for (int k = 0; k < 5; ++k) { std::snprintf(b, sizeof b, "Holodisc %d", k + 1); L[static_cast<std::size_t>(1 + k)].text = b; }
            break;
        }
        default: break;
    }
}
void pip_digit(GuiScreen* s, const char* win, int d) { s->set_image(win, "f3_digit_" + std::to_string(std::clamp(d, 0, 9)) + ".tga"); }
}  // namespace

void pipboy_update() {
    GuiScreen* s = scr("PipBoy");
    if (!s) return;
    const int sec = 13 * 3600 + 13 * 60 + 13 + A.world.time_ms / 1000;
    const int hh = sec / 3600 % 24, mm = sec / 60 % 60;
    pip_digit(s, "winHour10", hh / 10); pip_digit(s, "winHour1", hh % 10); pip_digit(s, "winMinute10", mm / 10); pip_digit(s, "winMinute1", mm % 10);
    pip_digit(s, "winDate10", 1); pip_digit(s, "winDate1", 8); s->set_image("winMonth", "f3_month10.tga");
    pip_digit(s, "winYear1000", 2); pip_digit(s, "winYear100", 2); pip_digit(s, "winYear10", 5); pip_digit(s, "winYear1", 3);
    // a janela de cada modo; as outras somem (como no original: ao abrir, so os logos)
    s->set_hidden("winAlarm", A.pip_mode != 1);
    s->set_hidden("winTasks1", A.pip_mode != 2); s->set_hidden("winTasks2", true);
    s->set_hidden("winMaps1a", A.pip_mode != 3); s->set_hidden("winMaps1b", true); s->set_hidden("winMaps2", A.pip_mode != 3);
    s->set_hidden("winDownloads1", A.pip_mode != 4); s->set_hidden("winDownloads2", true);
    if (A.pip_mode == 1) {
        const LiveActor* P0 = player_actor();
        char b[64]; std::snprintf(b, sizeof b, stf1(391).c_str(), P0 ? P0->hp : 0, P0 ? P0->max_hp : 0);
        s->set_text("lblHealth", b);
        // v24.3: escolhido o descanso: fica azul, e aparecem "REST FOR SELECTED TIME" (clicavel) e "(Until HH:MM)"
        s->set_hidden("lblRest", A.pip_rest < 0); s->set_hidden("lblUntil", A.pip_rest < 0);
        if (A.pip_rest >= 0) { const int t = (world_minutes() + rest_minutes(A.pip_rest)) % 1440; char u[64]; std::snprintf(u, sizeof u, stf1(407).c_str(), t / 60, t % 60); s->set_text("lblUntil", A.pip_rest == 12 ? stf1(420) : A.pip_rest == 13 ? stf1(421) : u); }
        { static const char* nm[14] = {"lbl10min", "lbl30min", "lbl1hr", "lbl2hrs", "lbl3hrs", "lbl4hrs", "lbl5hrs", "lbl6hrs", "lblMorning", "lblNoon", "lblEvening", "lblMidnight", "lblHealed", "lblPartyHealed"}; for (int k = 0; k < 14; ++k) { const std::uint8_t* c = A.pip_rest == k ? kPipBlue : kPipGreen; s->set_text_color(nm[k], c[0], c[1], c[2]); } }
    }
    {   // o original desenha as linhas das listas ~24 pontos para dentro (o "*" do escolhido fica nesse recuo); os titulos ficam no meio
        {
            for (const char* pre : {"lblTask", "lblMaps", "lblDownloads"})
                for (int side = 1; side <= 2; ++side) for (int k = 0; k < 14; ++k) {
                    const char d = static_cast<char>(k < 9 ? '1' + k : 'a' + (k - 9));
                    s->set_offset(std::string(pre) + static_cast<char>('0' + side) + d, 24.f, 0.f);
                }
            for (const char* nm : {"lbl10min", "lbl30min", "lbl1hr", "lbl2hrs", "lbl3hrs", "lbl4hrs", "lbl5hrs", "lbl6hrs", "lblMorning", "lblNoon", "lblEvening",
                                   "lblMidnight", "lblHealed", "lblPartyHealed"}) s->set_offset(nm, 24.f, 0.f);
        }
    }
    std::vector<PipRow> L, R; std::string title;
    pip_rows(L, R, title);
    if (A.pip_mode >= 2) {
        const char* hdr = A.pip_mode == 2 ? "lblTasks1" : A.pip_mode == 3 ? "lblMaps1" : "lblDownloads1";
        s->set_text(hdr, title);
        for (int side = 0; side < 2; ++side)
            for (int k = 0; k < 14; ++k) {
                const PipRow& r = (side ? R : L)[static_cast<std::size_t>(k)];
                const std::string nm = pip_label(side, k);
                s->set_text(nm, r.text);
                const std::uint8_t* c = r.selected ? kPipBlue : r.disabled ? kPipGray : kPipGreen;
                s->set_text_color(nm, c[0], c[1], c[2]);
            }
    }
    const bool lower = A.pip_mode != 0, upper = (A.pip_mode == 2 && A.pip_task >= 0) || (A.pip_mode == 3 && A.pip_map >= 0);
    s->set_hidden("picLilPip1", lower);
    s->set_hidden("picLilPip2", upper);
}

// explorado no mapa automatico: pontos onde o jogador ja esteve (a cada 6 unidades), cada um revela um disco do raio da nevoa de guerra
void pipboy_track_explored() {
    const LiveActor* P = player_actor();
    if (!P) return;
    for (const auto& e : A.pip_explored) if (std::hypot(e.first - P->a.pos[0], e.second - P->a.pos[2]) < 6.f) return;
    A.pip_explored.emplace_back(P->a.pos[0], P->a.pos[2]);
}

void draw_pipboy_tasks() {
    GuiScreen* s = scr("PipBoy");
    if (!s) return;
    std::vector<PipRow> L, R; std::string title;
    pip_rows(L, R, title);
    const std::uint8_t blue[4] = {kPipBlue[0], kPipBlue[1], kPipBlue[2], 255}, green[4] = {kPipGreen[0], kPipGreen[1], kPipGreen[2], 255};
    for (int side = 0; side < 2; ++side)                                           // "*" a esquerda do escolhido
        for (int k = 0; k < 14; ++k) if ((side ? R : L)[static_cast<std::size_t>(k)].selected)
            if (const GuiWidget* w = s->find(pip_label(side, k))) A.gl->text("fallouty", 13, static_cast<float>(w->rect.x0) + 8.f, static_cast<float>(w->rect.y0), "*", blue, 0);
    const GuiWidget* top = s->find("winMap2");
    if (!top) return;
    const float x0 = static_cast<float>(top->rect.x0), y0 = static_cast<float>(top->rect.y0), x1 = static_cast<float>(top->rect.x1), y1 = static_cast<float>(top->rect.y1);
    if (A.pip_mode == 2 && A.pip_task >= 0 && A.pip_task < static_cast<int>(A.world.journal.size())) {   // entradas da tarefa, quebradas na largura da tela
        float y = y0 - 6.f;
        for (std::int32_t e : A.world.journal[static_cast<std::size_t>(A.pip_task)].entries) {
            const std::string line = stf1(static_cast<std::uint32_t>(e));
            std::string cur; std::size_t p = 0;
            while (p <= line.size() && y < y1 - 14.f) {
                std::size_t q = line.find(' ', p); if (q == std::string::npos) q = line.size();
                const std::string w = line.substr(p, q - p);
                const std::string t = cur.empty() ? w : cur + " " + w;
                if (!cur.empty() && A.gl->text_width("fallouty", 13, t) > (x1 - x0) - 4.f) { A.gl->text("fallouty", 13, x0 + 1.f, y, cur, green, 0); y += 18.f; cur = w; }
                else cur = t;
                p = q + 1;
            }
            if (!cur.empty()) { A.gl->text("fallouty", 13, x0 + 1.f, y, cur, green, 0); y += 18.f; }
        }
    }
    if (A.pip_mode == 3) {
        const LiveActor* P = player_actor();
        if (A.pip_map >= 0 && P) {
            const float sc = A.gl->scale();
            int ww = 0, wh = 0; ww = A.w; wh = A.h;
            const float ox = (static_cast<float>(ww) - 1024.f * sc) * 0.5f, oy = (static_cast<float>(wh) - 768.f * sc) * 0.5f;
            glEnable(GL_SCISSOR_TEST);
            glScissor(static_cast<int>(ox + x0 * sc), static_cast<int>(static_cast<float>(wh) - (oy + y1 * sc)), static_cast<int>((x1 - x0) * sc), static_cast<int>((y1 - y0) * sc));
            const float k = 2.3f * (A.pip_zoom > 0 ? 1.85f : 1.f);                   // pixels (tela 1024) por unidade do mapa: medido nos prints
            const float cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
            auto map_xy = [&](float wx, float wz, float& sx, float& sy) { sx = cx - (wx - P->a.pos[0]) * k; sy = cy - (wz - P->a.pos[2]) * k; };   // como a camera em azimute 0
            glDisable(GL_TEXTURE_2D);
            glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            const float rr = 34.f * k, soft = 8.f * k;
            for (const auto& e : A.pip_explored) {                                    // o explorado: disco preto de borda suave
                float sx, sy; map_xy(e.first, e.second, sx, sy);
                glBegin(GL_TRIANGLE_FAN);
                glColor4f(0, 0, 0, 1); glVertex2f(sx, sy);
                for (int a = 0; a <= 32; ++a) { const float t = static_cast<float>(a) / 32.f * 6.2831853f; glVertex2f(sx + std::cos(t) * rr, sy + std::sin(t) * rr); }
                glEnd();
                glBegin(GL_TRIANGLE_STRIP);
                for (int a = 0; a <= 32; ++a) {
                    const float t = static_cast<float>(a) / 32.f * 6.2831853f;
                    glColor4f(0, 0, 0, 1); glVertex2f(sx + std::cos(t) * rr, sy + std::sin(t) * rr);
                    glColor4f(0, 0, 0, 0); glVertex2f(sx + std::cos(t) * (rr + soft), sy + std::sin(t) * (rr + soft));
                }
                glEnd();
            }
            {   // trapezio vermelho: os 4 cantos da tela do jogo projetados no chao
                float eye[3], tgt[3]; orbit_eye(A.cam, eye, tgt);
                float f[3] = {tgt[0] - eye[0], tgt[1] - eye[1], tgt[2] - eye[2]};
                const float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
                for (float& v : f) v /= std::max(1e-4f, fl);
                float r[3] = {-f[2], 0.f, f[0]};
                const float rl = std::max(1e-4f, std::hypot(r[0], r[2])); r[0] /= rl; r[2] /= rl;
                const float u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
                const float th = std::tan(A.cam.fov * 0.5f * kPi / 180.f), asp = static_cast<float>(A.w) / static_cast<float>(std::max(1, A.h));
                float q[4][2]; bool ok = true;
                const float sxs[4] = {-1, 1, 1, -1}, sys[4] = {1, 1, -1, -1};
                for (int c = 0; c < 4 && ok; ++c) {
                    float d[3]; for (int j = 0; j < 3; ++j) d[j] = f[j] + u[j] * th * sys[c] + r[j] * th * asp * sxs[c];
                    if (d[1] > -1e-3f) { ok = false; break; }
                    const float t = (A.cam.ty - eye[1]) / d[1];
                    map_xy(eye[0] + d[0] * t, eye[2] + d[2] * t, q[c][0], q[c][1]);
                }
                if (ok) {
                    glLineWidth(1.f); glColor4f(0.85f, 0.f, 0.f, 1.f);
                    glBegin(GL_LINE_LOOP); for (int c = 0; c < 4; ++c) glVertex2f(q[c][0], q[c][1]); glEnd();
                }
            }
            for (std::size_t i = 0; i < A.game_actors.size(); ++i) {                    // personagens a vista (HIPOTESE)
                const LiveActor& L2 = *A.game_actors[i];
                if (static_cast<int>(i) == A.player || !L2.creature || L2.dead || L2.hidden || fow_visibility(L2.a.pos[0], L2.a.pos[2]) < 0.5f) continue;
                float sx, sy; map_xy(L2.a.pos[0], L2.a.pos[2], sx, sy);
                glColor4f(0.f, 0.75f, 0.f, 1.f);
                glBegin(GL_QUADS); glVertex2f(sx - 1.5f, sy - 1.f); glVertex2f(sx + 1.5f, sy - 1.f); glVertex2f(sx + 1.5f, sy + 1.f); glVertex2f(sx - 1.5f, sy + 1.f); glEnd();
            }
            glEnable(GL_TEXTURE_2D);
            glDisable(GL_SCISSOR_TEST);
            float px, py; map_xy(P->a.pos[0], P->a.pos[2], px, py);                   // o jogador: quadrado com "1"
            const std::uint8_t white[4] = {200, 200, 200, 255};
            glDisable(GL_TEXTURE_2D); glColor4f(0.78f, 0.78f, 0.78f, 1.f);
            glBegin(GL_LINE_LOOP); glVertex2f(px - 8.f, py - 8.f); glVertex2f(px + 8.f, py - 8.f); glVertex2f(px + 8.f, py + 8.f); glVertex2f(px - 8.f, py + 8.f); glEnd();
            glEnable(GL_TEXTURE_2D);
            A.gl->text("Arial", 11, px, py - 7.f, "1", white, 1);
            glColor4f(1, 1, 1, 1);
        }
    }
}

// clique no Pip-Boy (tela virtual): as linhas das duas colunas (os botoes ALARM/TASKS/MAPS/DOWNLOADS vem pelo on_click)
bool pipboy_click(float x, float y) {
    GuiScreen* s = scr("PipBoy");
    if (!s || A.pip_mode == 0) return false;
    if (A.pip_mode == 1) {                                                       // v24.3: descansar
        static const char* nm[14] = {"lbl10min", "lbl30min", "lbl1hr", "lbl2hrs", "lbl3hrs", "lbl4hrs", "lbl5hrs", "lbl6hrs", "lblMorning", "lblNoon", "lblEvening", "lblMidnight", "lblHealed", "lblPartyHealed"};
        for (int k = 0; k < 14; ++k) if (in_rect(s->find(nm[k]), x, y)) { A.audio.sfx("f3_button_down_01"); A.pip_rest = k; pipboy_update(); return true; }
        if (A.pip_rest >= 0 && in_rect(s->find("lblRest"), x, y)) { A.audio.sfx("f3_button_down_01"); rest_now(A.pip_rest); return true; }
        return false;
    }
    if (pip_notes_click(s, x, y)) return true;
    std::vector<PipRow> L, R; std::string title;
    pip_rows(L, R, title);
    for (int side = 0; side < 2; ++side)
        for (int k = 0; k < 14; ++k) {
            const PipRow& r = (side ? R : L)[static_cast<std::size_t>(k)];
            if (r.kind == 0 || r.disabled || !in_rect(s->find(pip_label(side, k)), x, y)) continue;
            A.audio.sfx("f3_button_down_01");
            if (r.kind == 1) { A.pip_area = r.arg; A.pip_task = -1; A.pip_map = -1; }
            else if (r.kind == 2) A.pip_task = r.arg;
            else if (r.kind == 3) A.pip_map = r.arg;
            else if (r.kind == 4 && r.arg == 3) A.pip_zoom = 1;
            else if (r.kind == 4 && r.arg == 4) A.pip_zoom = 0;
            pipboy_update();
            return true;
        }
    return false;
}

#include "vb_play.inl"   // v24.3: turnos, arremesso, descanso, Medic, Steal, botoes da aba Game
#include "vb_notes.inl"  // v24.3: notas do mapa, ficha .CRT
#include "vb_net.inl"    // v24.3: rede por IP do Van Buren

void mouse_down() {
    if (A.mode == Mode::Tactics && !A.msg_open) { if (A.ft) A.ft->mouse_down(0, A.mx, A.my); return; }   // v24
    if (A.mode == Mode::Video) { video_skip(); return; }
    A.gl->to_virtual(A.mx, A.my, A.vx, A.vy);
    A.touch_eat = false;
    if (A.touch && touch_press(A.vx, A.vy)) { A.touch_eat = true; return; }   // v22.4: botoes de toque na tela
    if (A.mode == Mode::Browser) { A.br_drag = !browser_mouse(0, A.vx, A.vy, 0, 0, 0); return; }   // fora do painel = arrastar a cena
    if (A.mode == Mode::Game && !A.msg_open && note_mouse(A.vx, A.vy)) { A.touch_eat = true; return; }
    if (A.mode == Mode::Game && !A.msg_open && !A.esc_open && !A.dlg_open && turns_click(A.vx, A.vy)) { A.touch_eat = true; return; }      // v24.3: fim do turno
    if (!A.msg_open && mp_click(A.vx, A.vy)) return;
    if (A.mode == Mode::Options && !A.msg_open && dials_click(A.vx, A.vy)) return;      // v24.3: botoes giratorios da aba Game
    if (A.mode == Mode::Game && context_menu_click()) { A.touch_eat = true; return; }   // v23: menu de contexto aberto: o clique e dele
    if (A.mode == Mode::MainMenu && !A.msg_open) {                                          // v22.2: botoes MAP BROWSER / OBJECT BROWSER
        const int b = menu_browser_button_at(A.vx, A.vy);
        if (b >= 0) { A.audio.sfx("f3_button_down_01"); enter_browser_mode(b == 0 ? 1 : 0); return; }
    }
    if (A.mode == Mode::Game && A.dlg_open && !A.msg_open && !A.esc_open) {
        const auto rows = reply_rows();
        for (std::size_t i = 0; i < rows.size(); ++i) if (A.vx >= rows[i].x0 && A.vx < rows[i].x1 && A.vy >= rows[i].y0 && A.vy < rows[i].y1) { dialog_choose(i); return; }
    }
    if (A.mode == Mode::Game && (A.panel == 1 || A.panel == 0) && A.cont_open && !A.msg_open && !A.esc_open && container_mouse_down(A.vx, A.vy)) return;   // v22.3 (v23.4: tambem solta)
    if (A.mode == Mode::Game && A.panel == 1 && !A.msg_open && !A.esc_open && inventory_click(A.vx, A.vy)) return;   // v22.1
    if (A.mode == Mode::Game && A.panel == 2 && !A.msg_open && !A.esc_open && pipboy_click(A.vx, A.vy)) return;    // v23.3
    if (A.mode == Mode::Options && A.opt_tab == TAB_LOAD && !A.msg_open) {               // v22.2: clique num espaco de jogo salvo
        const int r = save_row_at(A.vx, A.vy);
        if (r >= 0) {
            static double last_t = -1; static int last_r = -1;
            const bool dbl = r == last_r && A.t - last_t < 0.4; last_t = A.t; last_r = r;
            select_slot(r); A.audio.sfx("f3_button_down_01");
            if (dbl && A.slots[static_cast<std::size_t>(r)].used) { std::string e; if (!load_game_slot(r, e)) message(cp(tr("Não carregou: ") + e), 1); }
            return;
        }
    }
    for (GuiScreen* s : input_screens()) {
        GuiWidget* w = s->hit(A.vx, A.vy);
        if (!w && nas_covers(s, A.vx, A.vy)) return;                                     // v23.6: fundo do painel NOME/IDADE/SEXO
        if (!w) continue;
        std::string base; GuiWidget* region = nullptr; GuiWidget* thumb = nullptr;
        if (A.mode == Mode::Options && slider_names(s, w->name, base, region, thumb)) {     // slider: arrasta
            A.slider = base; A.slider_screen = s;
            slider_drag(A.vx);
            return;
        }
        A.press_screen = s; A.press_widget = w;
        s->set_pressed(w); s->set_hover(w);
        A.audio.sfx(w->sounds[0].empty() ? std::string("f3_button_down_01") : w->sounds[0]);
        return;
    }
    if (A.mode == Mode::Options && !A.msg_open) {
        const int t = options_tab_at(A.vx, A.vy);
        if (t >= 0) { A.opt_tab = t; A.audio.sfx("f3_button_down_01"); LOGF("aba de opcoes: %s", kTabInt[t]); }
        return;
    }
    if (A.mode == Mode::Game && !A.msg_open && !A.esc_open) {
        gameplay_click();
    }
}

void mouse_up() {
    A.gl->to_virtual(A.mx, A.my, A.vx, A.vy);
    if (A.touch_eat) { A.touch_eat = false; return; }
    if (A.mode == Mode::Browser && A.br_tdrag) {                         // v22.4: tocou na lista sem arrastar = escolheu a linha
        const int which = A.br_tdrag; A.br_tdrag = 0;
        if (!A.br_tdrag_moved) browser_mouse(4, A.vx, A.br_tdrag_y, static_cast<float>(which), 0, 0);
        return;
    }
    if (A.mode == Mode::Game && container_mouse_up(A.vx, A.vy)) return;   // v22.3: soltou um item arrastado
    if (!A.slider.empty()) { A.slider.clear(); A.slider_screen = nullptr; save_settings(); return; }
    GuiScreen* s = A.press_screen;
    GuiWidget* w = A.press_widget;
    A.press_screen = nullptr; A.press_widget = nullptr;
    if (!s || !w) return;
    s->set_pressed(nullptr);
    if (s->hit(A.vx, A.vy) == w) {
        A.audio.sfx(w->sounds[1].empty() ? std::string("f3_button_up_01") : w->sounds[1]);
        const std::string name = w->name;
        on_click(s, name);
    }
}

// v23: selecao sob o mouse como no original (FX_Selection_Critter_Medium_01.veg, citado no F3.exe): o modelo do alvo fica ciano
// (modeleffect "highlight": cor 70,255,251 <-> 0,193,188 pulsando, sem luz) e dois discos somando no chao (Disc_select_01/02, ciano).
// Vale para personagens vivos ou mortos e para portas/objetos usaveis com modelo (o brilho ciano da porta). Os discos so nos personagens.
void update_selection() {
    int want = -1;
    if (A.mode == Mode::Game && !A.esc_open && !A.msg_open && !A.dlg_open && !A.cont_open && A.panel == 0 && setting("Selection", 1.f) > 0.5f) {
        const int th = opt_int("TargetHighlight", 1, 3);                          // v24.3: Off / On / Targeting Only da aba Game
        if (A.hover_actor >= 0) { if (th == 1 || (th == 2 && A.attack_mode)) want = A.hover_actor; }
        else if (A.hover_ent >= 0 && opt_int("ItemHighlight", 1, 2) == 1) {
            const auto& e = A.game_map.map().entities[static_cast<std::size_t>(A.hover_ent)];
            if (e.kind == "DOR" || e.kind == "USE" || e.kind == "CON")
                for (std::size_t i = 0; i < A.game_actors.size(); ++i) if (A.game_actors[i]->a.entity == A.hover_ent && !A.game_actors[i]->hidden) { want = static_cast<int>(i); break; }
        }
    }
    if (want != A.sel_actor) {
        if (A.sel_fx) A.vfx.stop(A.sel_fx);
        A.sel_fx = 0; A.sel_actor = want;
        if (LiveActor* T = actor(want)) {
            A.sel_fx = A.vfx.start("FX_Selection_Critter_Medium_01.veg", T->a.pos[0], T->a.pos[1], T->a.pos[2], T->a.yaw, false, "sel");
            static int nlog = 0;
            if (nlog++ < 20) LOGF("selecao: %s (efeito %s)", T->name.c_str(), A.sel_fx ? "ok" : A.vfx.last_error.c_str());
        }
    }
    if (LiveActor* T = actor(A.sel_actor); T && A.sel_fx) A.vfx.move(A.sel_fx, T->a.pos[0], T->a.pos[1], T->a.pos[2], T->a.yaw);
    for (auto it = A.wpn_fx.begin(); it != A.wpn_fx.end();) {                  // efeitos de arma: seguem o ator; param se ele morrer/sumir
        LiveActor* L = actor(it->first);
        if (!L || L->dead || L->hidden) { A.vfx.stop(it->second); it = A.wpn_fx.erase(it); continue; }
        A.vfx.move(it->second, L->a.pos[0], L->a.pos[1], L->a.pos[2], L->a.yaw);
        ++it;
    }
}

void update_hover() {
    A.gl->to_virtual(A.mx, A.my, A.vx, A.vy);
    for (auto& kv : A.screens) kv.second->set_hover(nullptr);
    for (GuiScreen* s : input_screens()) { if (GuiWidget* w = s->hit(A.vx, A.vy)) { s->set_hover(w); break; } if (nas_covers(s, A.vx, A.vy)) break; }
    A.dlg_hover = -1;
    if (A.dlg_open) { const auto rows = reply_rows(); for (std::size_t i = 0; i < rows.size(); ++i) if (A.vx >= rows[i].x0 && A.vx < rows[i].x1 && A.vy >= rows[i].y0 && A.vy < rows[i].y1) A.dlg_hover = static_cast<int>(i); }
    A.hover_ent = (A.mode == Mode::Game && !A.esc_open && !A.msg_open && !A.dlg_open) ? entity_at_mouse() : -1;
    A.hover_actor = (A.mode == Mode::Game && !A.esc_open && !A.msg_open && !A.dlg_open) ? actor_at_mouse() : -1;
    if (A.force_hover >= 0) A.hover_actor = A.force_hover;
    if (const char* fh = std::getenv("F3VB_HOVER"); fh && A.mode == Mode::Game)   // depuracao: mira o ator com esse nome (testes visuais)
        for (std::size_t i = 0; i < A.game_actors.size(); ++i) if (A.game_actors[i]->name == fh) { A.hover_actor = static_cast<int>(i); break; }
    if (A.mode == Mode::CharGen && !A.msg_open) {
        if (GuiScreen* s = scr("CharacterGeneration")) {
            const GuiWidget* w = tip_widget_at(s, A.vx, A.vy);
            if (w && w != A.cg_tip) set_chargen_tip(s, w);          // a dica fica ate passar por outro item (como no print: "Science")
        }
    }
}


// ------------------------------------------------------------------------------------------------ v22.4: controles de toque
// No Android o jogo e todo por toque (platform_android.cpp: 1 dedo = clique/arrastar, segurar = botao direito, 2 dedos = girar,
// pinca = zoom). O que nao tem gesto vira um botao na tela, no canto de cima a direita: MENU (Esc / voltar), ATAQUE, CAMERA
// (vista isometrica de novo), GIRAR 45 graus, e no navegador CATEGORIA, GIRAR o modelo, JOGAR o mapa, OBJETOS e TECLADO (filtro).
// No PC fica desligado (TouchControls=0); TouchControls=1 liga para testar com o mouse.
void key_down(WPARAM k);
void browser_key(WPARAM k);
LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
#include "vpad.inl"   // v24: alavanca e teclas de PC virtuais
struct TouchBtn { int id; const char* label; float x0, y0, x1, y1; bool on; };
enum { TB_MENU = 1, TB_ATK, TB_HOME, TB_ROT, TB_KBD, TB_CAT, TB_SPIN, TB_PLAY, TB_OBJ, TB_INV };
std::vector<TouchBtn> touch_buttons() {
    std::vector<TouchBtn> b;
    if (!A.touch || A.msg_open) return b;
    float rx = 1024.f, ty = 0.f, lx = 0.f, by = 768.f;
    A.gl->to_virtual(A.w, 0, rx, ty); A.gl->to_virtual(0, A.h, lx, by);
    ty = std::max(ty, 0.f);
    std::vector<std::pair<int, const char*>> ids;
    auto add = [&](int id, const char* l) { ids.push_back({id, l}); };
    switch (A.mode) {
        case Mode::Game:
            if (vpad_play() && vpad_mode()) { if (!A.dlg_open && !A.esc_open && A.panel == 0) add(TB_ROT, "ROTATE"); break; }   // v24: o resto esta nas teclas virtuais
            add(TB_MENU, "MENU");
            if (!A.dlg_open && !A.esc_open && A.panel == 0) { add(TB_ATK, "ATTACK"); add(TB_HOME, "CAMERA"); add(TB_ROT, "ROTATE"); }
            break;
        case Mode::Browser:
            add(TB_MENU, "BACK");
            if (A.br_mode == 0) { add(TB_CAT, "CATEGORY"); add(TB_SPIN, "SPIN"); } else { add(TB_PLAY, "PLAY"); add(TB_OBJ, "OBJECTS"); }
#if defined(__ANDROID__)
            add(TB_KBD, "KEYBOARD");
#endif
            break;
        case Mode::CharGen:
#if defined(__ANDROID__)
            add(TB_KBD, "KEYBOARD");
#endif
            break;
        default: break;
    }
    const float w = 92.f, h = 40.f, gap = 8.f;
    float y = std::max(ty + 8.f, g_hud_bottom);
    if (vpad_mode() && vpad_play() && !b.size() && ids.size() == 1 && ids[0].first == TB_ROT) { float x0, y0; A.gl->to_virtual(0, 0, x0, y0); const float x = x0 + 16.f + 62.f * vpad_k(); b.push_back({TB_ROT, "ROTATE", x, y0 + 8, x + 74.f * vpad_k(), y0 + 8 + 34.f * vpad_k(), false}); return b; }   // v24: ao lado do KEYS
    for (const auto& [id, l] : ids) {
        bool on = (id == TB_ATK && A.attack_mode) || (id == TB_SPIN && A.br_spin) || (id == TB_OBJ && A.br_objects) || (id == TB_KBD && A.kbd_shown);
        b.push_back({id, l, rx - 8.f - w, y, rx - 8.f, y + h, on});
        y += h + gap;
    }
    return b;
}
void draw_touch_buttons() {
    for (const TouchBtn& t : touch_buttons()) {
        A.gl->rect(t.x0 - 2, t.y0 - 2, t.x1 + 2, t.y1 + 2, 0.55f, 0.45f, 0.2f, 0.85f);
        if (t.on) A.gl->rect(t.x0, t.y0, t.x1, t.y1, 0.35f, 0.25f, 0.05f, 0.85f);
        else A.gl->rect(t.x0, t.y0, t.x1, t.y1, 0.08f, 0.08f, 0.07f, 0.75f);
        const std::uint8_t col[4] = {255, 220, 120, 255};
        A.gl->text("Fallouty", 14, (t.x0 + t.x1) * 0.5f, t.y0 + 11.f, t.label, col, 1);
    }
}
bool touch_press(float vx, float vy) {
    for (const TouchBtn& t : touch_buttons()) {
        if (vx < t.x0 || vx >= t.x1 || vy < t.y0 || vy >= t.y1) continue;
        A.audio.sfx("f3_button_down_01");
        switch (t.id) {
            case TB_MENU: key_down(VK_ESCAPE); break;
            case TB_ATK: key_down(VK_SPACE); break;
            case TB_HOME: key_down(VK_HOME); break;
            case TB_ROT: A.cam.az += 45.f; A.cam_return = false; break;
            case TB_CAT: browser_key(VK_TAB); break;
            case TB_SPIN: browser_key(VK_SPACE); break;
            case TB_PLAY: browser_key(VK_RETURN); break;
            case TB_OBJ: browser_key('O'); break;
            case TB_KBD: A.kbd_shown = !A.kbd_shown;
#if defined(__ANDROID__)
                ::f3v_posix::show_keyboard(A.kbd_shown);   // posix/windows.h -> platform_android.cpp
#endif
                break;
            default: break;
        }
        LOGF("toque: botao %s", t.label);
        return true;
    }
    return false;
}
// ------------------------------------------------------------------------------------------------ desenho
void draw_cursor() {
    if (A.mode == Mode::Tactics && A.ft) return;       // v24.2: o Tactics desenha o cursor dele (ft_orig.cpp)
    std::string cur = "GUI_DefaultCursor.tga";
    float size = 32;
    if (A.mode == Mode::Tactics && A.ft && A.ft->aiming()) { cur = "AttackCursor.tga"; size = 40; }   // v24
    if (A.mode == Mode::Game && actor(A.hover_actor) && (A.attack_mode || actor(A.hover_actor)->hostile)) { cur = "AttackCursor.tga"; size = 40; }   // v22.2: actor() confere o indice (trocar de mapa deixava um indice velho)
    else if (A.mode == Mode::Game && A.hover_ent >= 0 && entity_has_dialogue(A.hover_ent)) { cur = "TalkCursor.tga"; size = 40; }
    else if (A.mode == Mode::Game && A.attack_mode) { cur = "TargetCursor.tga"; size = 40; }
    // v23.5: como no original (Wine, prateleira do Vault): mao sobre objetos usaveis (porta, computador, gerador, container) e a de pegar
    // sobre itens no chao (UseCursor / PickupCursor do Interface.grp)
    else if (A.mode == Mode::Game && !A.panel && !A.cm_open && actor(A.sel_actor) && !actor(A.sel_actor)->creature) { cur = "UseCursor.tga"; size = 40; }
    else if (A.mode == Mode::Game && !A.panel && !A.cm_open && pile_at_mouse() >= 0) { cur = "PickupCursor.tga"; size = 40; }
    if (!A.ui.has_image(cur)) cur = "GUI_DefaultCursor.tga";
    if (!A.ui.has_image(cur)) return;
    A.gl->image(cur, A.vx, A.vy, A.vx + size, A.vy + size);
}

void draw_toast() {
    if (A.toast.empty() || A.t > A.toast_until) return;
    // v23.1: no jogo o aviso usa a tela do original, Feedback.int (FeedbackWin com a pele quickslot + FeedbackLine, Fallouty 9, branco),
    // centrada na largura e na altura do .int. O verde proprio fica so no menu (o original nao mostra Feedback fora do jogo).
    if (A.mode == Mode::Game && setting("FeedbackOriginal", 1.f) > 0.5f) {
        if (GuiScreen* f = scr("Feedback"); f && !f->file().roots.empty()) {
            const IRect& r = f->file().roots[0]->rect;
            f->offset_x = std::floor((1024.f - static_cast<float>(r.w())) * 0.5f) - static_cast<float>(r.x0);
            f->offset_y = 0;
            f->set_text("FeedbackLine", A.toast);
            build_and_draw(f);
            return;
        }
    }
    const std::uint8_t col[4] = {120, 255, 120, 255};
    const float w = A.gl->text_width("Fallouty", 16, A.toast) + 24;
    const float x = (1024.f - w) * 0.5f, y = A.mode == Mode::Game ? 560.f : 700.f;
    A.gl->rect(x, y, x + w, y + 26, 0, 0, 0, 0.7f);
    A.gl->text("Fallouty", 16, 512, y + 4, A.toast, col, 1);
}

void draw_debug() {
    if (!A.debug) return;
    char b[512];
    std::snprintf(b, sizeof b, "%s | %.0f fps | %dx%d MSAA %dx aniso %.0fx | modo %d | %s | %s", kVersion, A.fps, A.w, A.h, A.msaa, A.aniso, static_cast<int>(A.mode),
                  A.mode == Mode::Game ? A.game_map.map().name.c_str() : "menu", A.vfs.demo_mode() ? "demo original (.grp)" : "copia extraida");
    const std::uint8_t col[4] = {255, 255, 120, 255};
    A.gl->rect(0, 0, 1024, 18, 0, 0, 0, 0.6f);
    A.gl->text("Gothic 821 Condensed BT", 13, 6, 2, b, col, 0);
    if (A.mode == Mode::Game) {
        std::snprintf(b, sizeof b, "camera alvo (%.1f, %.1f) az %.0f el %.1f fov %.1f dist %.0f | entidade sob o mouse: %d", A.cam.tx, A.cam.tz, A.cam.az, A.cam.el, A.cam.fov, A.cam.dist, A.hover_ent);
        A.gl->rect(0, 18, 1024, 36, 0, 0, 0, 0.6f);
        A.gl->text("Gothic 821 Condensed BT", 13, 6, 20, b, col, 0);
    }
}

// v23: tela da primeira vez no Linux/Android: "Preparing videos" + barra (a conversao Bink -> .f3v roda numa thread)
void draw_video_conversion() {
    A.gl->begin(A.w, A.h);
    std::string name;
    { std::lock_guard<std::mutex> l(A.video_conv_m); name = A.video_conv_name; }
    const float p = std::clamp(A.video_conv_progress.load(), 0.f, 1.f);
    const std::uint8_t col[4] = {230, 200, 120, 255}, dim[4] = {170, 150, 100, 255};
    A.gl->text("Fallouty", 22, 512, 330, cp(tr("Preparando os vídeos de abertura (só na primeira vez)...")), col, 1);
    A.gl->rect(312, 370, 712, 392, 0.15f, 0.12f, 0.08f, 1.f);
    A.gl->rect(314, 372, 314 + 396 * p, 390, 0.75f, 0.6f, 0.3f, 1.f);
    char b[128];
    std::snprintf(b, sizeof b, "%s  %d%%", name.c_str(), static_cast<int>(p * 100.f + 0.5f));
    A.gl->text("Gothic 821 Condensed BT", 14, 512, 400, b, dim, 1);
    A.gl->end();
}

void render() {
    if (A.mode == Mode::Tactics && A.ft) {                    // v24: Fallout Tactics (2D isometrico proprio, ft/ft_game.cpp)
        if (A.msaa) glDisable(0x809D);
        gfx::set_draw_kind(gfx::KIND_UI);
        A.ft->render(A.w, A.h);
        A.gl->begin(A.w, A.h);
        if (A.msg_open) { A.gl->rect(-2000, -2000, 3000, 3000, 0, 0, 0, 0.35f); build_and_draw(scr("MessageBox")); }
        if (vpad_mode()) vpad_draw();
        draw_toast(); draw_debug(); draw_perf_hud();
        if (!A.touch) draw_cursor();
        A.gl->end();
        if (tactics_test_shot) tactics_test_shot();
        gfx::present();
        return;
    }
    if (A.mode == Mode::Video) {
        glViewport(0, 0, A.w, A.h);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        if (A.bink_now) { if (!A.bink_wait) A.video.draw(A.w, A.h, 800, 600); }
        else if (A.video_native && A.video_conv_busy) draw_video_conversion();
        else A.video.draw(A.w, A.h);
        gfx::present();
        return;
    }
    if (!A.pending_map.empty()) {
        glViewport(0, 0, A.w, A.h);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else if (A.mode == Mode::Game || (A.mode == Mode::Options && A.options_back == Mode::Game) || (A.mode == Mode::CharGen && A.chargen_view)) {
        if (A.game_ok) {
            set_3d(A.cam, 50.f, A.cam.dist + 2000.f, &A.game_map.map());
            if (std::getenv("F3VB_GLDEBUG")) { static int n = 0; if (n++ < 3) { GLfloat pm[16], mv[16]; GLint mm = 0, d = 0; glGetFloatv(GL_PROJECTION_MATRIX, pm); glGetFloatv(GL_MODELVIEW_MATRIX, mv); glGetIntegerv(GL_MATRIX_MODE, &mm); glGetIntegerv(GL_PROJECTION_STACK_DEPTH, &d);
                LOGF("gl antes do mapa: proj %.3f %.3f %.3f %.3f | mv %.3f %.3f %.3f %.3f | modo 0x%x pilha %d", pm[0], pm[5], pm[10], pm[14], mv[0], mv[5], mv[12], mv[14], mm, d); } }
            world_lighting(A.game_map, A.cam);
            gfx::set_draw_kind(gfx::KIND_WORLD); gfx::set_material(0.85f, 0.f);
            A.game_map.draw(A.lightmaps, A.wire);
            gfx::set_draw_kind(gfx::KIND_EFFECT);
            draw_fog_of_war();
            if (!realtime_light()) draw_shadows();                        // v23.1: com a luz de verdade a sombra e a do mapa de sombra
            gfx::set_draw_kind(gfx::KIND_ACTOR); gfx::set_material(0.6f, 0.05f);
            draw_actors(A.game_actors);
            gfx::set_draw_kind(gfx::KIND_EFFECT);
            draw_effects();
            glDisable(GL_FOG);
            draw_click_mark();
            if (A.want_snap) { capture_thumb(); A.want_snap = false; if (A.quicksave_pending) { A.quicksave_pending = false; std::string e; say(save_game(e) ? tr("Jogo salvo (F5).") : tr("Não salvou: ") + e); } }
            if (A.markers) A.game_map.draw_entity_markers(A.hover_ent);
        }
    } else if (A.mode == Mode::Browser) render_browser();
    else render_menu_scene();
    if (A.msaa) glDisable(0x809D);
    gfx::set_draw_kind(gfx::KIND_UI);                                         // v23.1: a interface nunca recebe a luz de verdade
    A.gl->begin(A.w, A.h);
    if (!A.pending_map.empty()) {
        // tela de carregamento como a do original: so a moldura com a imagem "LOADING!", centrada, fundo preto
        if (GuiScreen* l = scr("Loading")) { center_screen(l); l->set_image("Picture", "main-loading.bmp"); build_and_draw(l); }
    } else {
        switch (A.mode) {
            case Mode::MainMenu:
                if (GuiScreen* mm = scr("Mainmenu")) {
                    // v22: botoes presos a CENA. Em tela larga o 3D do menu mostra a mesma faixa horizontal do 4:3 original (Vert-), mas a
                    // interface ficava no 4:3 do meio: os botoes saiam da coluna de metal do portico. Agora o x de projeto 26 (borda dos
                    // botoes no original) cai onde a cena tem esse ponto; o y fica no topo visivel. MenuButtonsOffsetX (unidades 1024)
                    // ajusta a mao. Realce do mouse: claro, sem o azul da imagem Selected (MenuHoverOriginal=1 volta o do .int).
                    mm->hover_brighten = setting("MenuHoverOriginal", 0.f) < 0.5f;
                    const float sc = std::min(static_cast<float>(A.w) / 1024.f, static_cast<float>(A.h) / 768.f);
                    const float gui_ox = (static_cast<float>(A.w) - 1024.f * sc) * 0.5f;
                    const float scene_px = 26.f * static_cast<float>(A.w) / 1024.f;
                    const bool wide = static_cast<float>(A.w) > static_cast<float>(A.h) * 4.f / 3.f + 1.f;
                    mm->offset_x = (wide ? (scene_px - gui_ox - 26.f * sc) / sc : 0.f) + setting("MenuButtonsOffsetX", 0.f);
                    // v22.1: o logo "F3" ia junto com os botoes e parava perto do meio. Agora ele tem posicao propria, presa a cena:
                    // MenuLogo=left (padrao, pedido do autor: canto inferior esquerdo, abaixo dos botoes) | right (como o original: 824,570
                    // do 1024x768, no canto inferior direito). MenuLogoOffsetX/Y ajustam (unidades 1024x768).
                    if (GuiWidget* lg = mm->find("Logo")) {
                        static const IRect orig = lg->rect;
                        const int lw = orig.x1 - orig.x0, lh = orig.y1 - orig.y0;
                        const bool right = lower_ascii(A.cfg.get("MenuLogo", "left")) == "right";
                        float vx0;
                        if (right) vx0 = (static_cast<float>(A.w) - (1024.f - static_cast<float>(orig.x1)) * static_cast<float>(A.w) / 1024.f - gui_ox) / sc - static_cast<float>(lw);
                        else vx0 = (scene_px - gui_ox) / sc;
                        if (!wide) vx0 = right ? static_cast<float>(orig.x0) : 26.f;
                        vx0 += setting("MenuLogoOffsetX", 0.f) - mm->offset_x;
                        const float vy0 = static_cast<float>(orig.y0) + setting("MenuLogoOffsetY", 0.f) + (right ? 0.f : 6.f);
                        lg->rect = {static_cast<int>(vx0), static_cast<int>(vy0), static_cast<int>(vx0) + lw, static_cast<int>(vy0) + lh};
                    }
                }
                build_and_draw(scr("Mainmenu"));
                draw_menu_browser_buttons();
                break;
            case Mode::Video: break;
            case Mode::Options:
                if (A.options_back == Mode::Game) build_and_draw(scr("Actionbar"));   // como no print do original: opcoes sobre o jogo, barra embaixo
                build_and_draw(scr(kTabInt[A.opt_tab]));
                if (A.opt_tab == TAB_LOAD) draw_save_screen();
                if (A.opt_tab == TAB_MULTI) mp_draw();
                build_and_draw(scr("Options"));
                break;
            case Mode::CharGen:
                // v21: telas 2D cheias (4:3): faixas pretas nas laterais em vez do menu 3D aparecendo atras
                A.gl->rect(-4000.f, -4000.f, 0.f, 4768.f, 0, 0, 0, 1); A.gl->rect(1024.f, -4000.f, 5024.f, 4768.f, 0, 0, 0, 1);
                A.gl->rect(-4000.f, -4000.f, 5024.f, 0.f, 0, 0, 0, 1); A.gl->rect(-4000.f, 768.f, 5024.f, 4768.f, 0, 0, 0, 1);
                build_and_draw(scr("CharacterGeneration"));
                if (A.name_edit && scr("CharGen_NAS")) { refresh_chargen_name(); build_and_draw(scr("CharGen_NAS")); draw_name_selection(); }   // v23.6
                A.gl->end();
                draw_chargen_actor();
                A.gl->begin(A.w, A.h);
                break;
            case Mode::Browser: draw_browser_text(); break;
            case Mode::Tactics: break;
            case Mode::Game:
                draw_world_texts(); draw_turns(); net_draw();
                build_and_draw(scr("Actionbar"));
                draw_ap_pips();
                draw_message_log();
                if (A.panel == 1) { inventory_hover_description(); build_and_draw(scr("Inventory")); draw_inventory_selection(); A.gl->end(); draw_inventory_model(); A.gl->begin(A.w, A.h); draw_container(); }
                if (A.panel != 1 && A.cont_open) draw_container();     // v23.4: janela de saque solta no mundo
                if (A.panel == 2) { pipboy_update(); build_and_draw(scr("PipBoy")); draw_pipboy_tasks(); draw_notes(); }
                if (A.dlg_open) { build_and_draw(scr("Dialog")); draw_dialog_replies(); A.gl->end(); draw_actor_in_widget(actor(A.dlg_actor), scr("Dialog"), "SpeakerModel", true); A.gl->begin(A.w, A.h); }
                draw_rest_fade(); draw_note_window();
                if (A.esc_open) build_and_draw(scr("EscapeMenu"));
                break;
        }
    }
    if (A.msg_open) { A.gl->rect(-2000, -2000, 3000, 3000, 0, 0, 0, 0.35f); build_and_draw(scr("MessageBox")); }
    draw_context_menu();                               // v23
    draw_touch_buttons();                              // v22.4
    if (vpad_mode()) vpad_draw();                      // v24
    draw_toast();
    draw_debug();
    draw_perf_hud();                                   // v23.1
    if (!A.touch) draw_cursor();                       // v22.4: no toque nao ha cursor
    A.gl->end();
    if (!A.net_shot.empty()) { at_shot(A.net_shot); A.net_shot.clear(); }      // v24.3
    gfx::present();
}

// ------------------------------------------------------------------------------------------------ v23.1: controle (gamepad)
// O controle faz o que o mouse e o teclado ja fazem (mesmas mensagens, mesmos atalhos do F3.ini original), entao vale em todas as telas:
//   stick esquerdo  = andar (relativo a tela, como W A S D; empurrado ate o fim corre)    stick direito = cursor (com LT segurado: gira a camera)
//   A = clique (escolher, andar, atacar, usar; segurar = arrastar)    X = clique direito (menu Talk/Look/Skill)    B = voltar/fechar (Esc)
//   Y = inventario (I)    Back/View = ficha do personagem (C)    Start = menu (Esc)    RT = modo de ataque (A/espaco)
//   LB/RB = zoom (roda do mouse)    L3 = alterna correr    R3 = camera de volta a vista isometrica (Home)
//   D-pad: cima = Pip-Boy (P), baixo = primeira pessoa (F), esquerda = salvamento rapido (F5), direita = carregar (F9)
LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void pad_key(int vk) { ++g_pad.keys; key_down(static_cast<WPARAM>(vk)); wnd_proc(A.hwnd, WM_KEYUP, static_cast<WPARAM>(vk), 0); }
void pad_mouse(UINT msg, WPARAM wp = 0) { wnd_proc(A.hwnd, msg, wp, MAKELPARAM(A.mx, A.my)); }
void gamepad_tick(float dt) {
    g_pad.walk_f = g_pad.walk_s = g_pad.walk_mag = 0;
    if (setting("Gamepad", 1.f) < 0.5f) return;
    PadState s;
    pad_poll(s);
    if (s.connected != g_pad.connected) {
        g_pad.connected = s.connected;
        if (s.connected) { LOGF("controle conectado: %s", s.name.c_str()); say(tr("Controle conectado: ") + s.name, 3.0); }
        else { LOGF("controle desconectado"); say(tr("Controle desconectado"), 2.0); g_pad.prev = PadState(); }
    }
    if (!s.connected) { g_pad.prev = PadState(); return; }
    pad_deadzone(s.lx, s.ly, 0.24f);
    pad_deadzone(s.rx, s.ry, 0.20f);
    const std::uint32_t pressed = s.buttons & ~g_pad.prev.buttons, released = ~s.buttons & g_pad.prev.buttons;
    const bool game = A.mode == Mode::Game && !A.esc_open && !A.msg_open;
    // ---- stick direito: cursor (ou camera com LT segurado / na primeira pessoa)
    const bool rotate = game && !A.dlg_open && (s.lt > 0.5f || A.fp);
    if (rotate && (s.rx != 0 || s.ry != 0)) {
        if (A.fp) { A.fp_yaw += s.rx * 2.2f * dt; A.fp_pitch = std::clamp(A.fp_pitch + s.ry * 1.6f * dt, -1.3f, 1.2f); }
        else { A.cam_return = false; A.cam.az -= s.rx * 120.f * dt; A.cam.el = std::clamp(A.cam.el - s.ry * 60.f * dt, A.lim.el_min, A.lim.el_max); }
    } else if (s.rx != 0 || s.ry != 0) {
        const float m = std::sqrt(s.rx * s.rx + s.ry * s.ry);
        const float speed = 1100.f * std::clamp(setting("GamepadCursorSpeed", 1.f), 0.3f, 3.f) * (static_cast<float>(A.h) / 800.f) * m;   // curva: devagar perto do centro
        const int nx = std::clamp(A.mx + static_cast<int>(std::lround(s.rx * speed * dt)), 0, A.w - 1);
        const int ny = std::clamp(A.my - static_cast<int>(std::lround(s.ry * speed * dt)), 0, A.h - 1);
        if (nx != A.mx || ny != A.my) { wnd_proc(A.hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(nx, ny)); ++g_pad.moves; }
    }
    // ---- stick esquerdo: andar (lido em update(), no mesmo lugar do W A S D)
    if (game && !A.dlg_open && A.panel == 0) {
        g_pad.walk_f = s.ly; g_pad.walk_s = s.lx;
        g_pad.walk_mag = std::sqrt(s.lx * s.lx + s.ly * s.ly);
    }
    if (A.mode == Mode::Tactics && A.ft) {                    // v24
        g_pad.walk_s = s.lx; g_pad.walk_f = s.ly; g_pad.walk_mag = std::sqrt(s.lx * s.lx + s.ly * s.ly);
        static const std::pair<std::uint32_t, int> k[] = {{PAD_X, 'R'}, {PAD_Y, 'I'}, {PAD_B, VK_ESCAPE}, {PAD_START, VK_ESCAPE}, {PAD_BACK, 'M'}, {PAD_LB, 'Q'}, {PAD_RB, 0x09}, {PAD_L3, VK_SHIFT},
                                                          {PAD_R3, VK_HOME}, {PAD_UP, 'E'}, {PAD_DOWN, 'C'}, {PAD_LEFT, 'B'}, {PAD_RIGHT, 'H'}};
        for (const auto& [b, vk] : k) if (pressed & b) { ++g_pad.keys; A.ft->key(vk); }
        const bool rt = s.rt > 0.5f;
        if (rt && !g_pad.rt_down) { ++g_pad.keys; A.ft->key(VK_SPACE); }
        g_pad.rt_down = rt;
        if (pressed & PAD_A) { pad_mouse(WM_LBUTTONDOWN); ++g_pad.clicks; }
        if (released & PAD_A) pad_mouse(WM_LBUTTONUP);
        g_pad.prev = s;
        return;
    }
    if (pressed & PAD_L3) { g_pad.run = !g_pad.run; say(g_pad.run ? tr("Correr: ligado") : tr("Correr: desligado"), 1.2); }
    // ---- botoes
    if (A.mode == Mode::Video) {
        if (pressed & (PAD_A | PAD_B | PAD_START)) pad_key(VK_ESCAPE);
        g_pad.prev = s;
        return;
    }
    if (pressed & PAD_A) { pad_mouse(WM_LBUTTONDOWN); ++g_pad.clicks; }
    if (released & PAD_A) pad_mouse(WM_LBUTTONUP);
    if (pressed & PAD_X) pad_mouse(WM_RBUTTONDOWN);
    if (released & PAD_X) pad_mouse(WM_RBUTTONUP);
    if (pressed & (PAD_B | PAD_START)) pad_key(VK_ESCAPE);
    if (A.mode == Mode::Game) {
        if (pressed & PAD_Y) pad_key('I');
        if (pressed & PAD_BACK) pad_key('C');
        if (pressed & PAD_UP) pad_key('P');
        if (pressed & PAD_DOWN) pad_key('F');
        if (pressed & PAD_LEFT) pad_key(VK_F5);
        if (pressed & PAD_RIGHT) pad_key(VK_F9);
        if (pressed & PAD_R3) pad_key(VK_HOME);
        const bool rt = s.rt > 0.5f;
        if (rt && !g_pad.rt_down) pad_key(VK_SPACE);
        g_pad.rt_down = rt;
    } else if (A.mode == Mode::MainMenu && (pressed & PAD_BACK)) pad_key(VK_F9);         // menu: Back = navegador de mapas/objetos
    // ---- LB/RB: zoom (a roda do mouse), repetindo enquanto segura
    if (s.buttons & (PAD_LB | PAD_RB)) {
        g_pad.zoom_t -= dt;
        if ((pressed & (PAD_LB | PAD_RB)) || g_pad.zoom_t <= 0) {
            g_pad.zoom_t = (pressed & (PAD_LB | PAD_RB)) ? 0.35 : 0.08;
            POINT pt{A.mx, A.my};
            (void)pt;
            const short d = (s.buttons & PAD_RB) ? 120 : -120;
            pad_mouse(WM_MOUSEWHEEL, static_cast<WPARAM>(static_cast<std::uint32_t>(static_cast<std::uint16_t>(d)) << 16));
        }
    }
    g_pad.prev = s;
}

// ------------------------------------------------------------------------------------------------ atualizacao
void update(double dt) {
    autotest_tick();                                   // ferramenta de desenvolvimento (--autoteste), nao e o modo normal
    gamepad_tick(static_cast<float>(dt));              // v23.1: controle
    if (g_vpad.stick >= 0) { g_pad.walk_s = g_vpad.x; g_pad.walk_f = g_vpad.y; g_pad.walk_mag = std::hypot(g_vpad.x, g_vpad.y); }   // v24: alavanca virtual = analogico
    diag_tick();                                       // v22.1: diagnostico automatico sempre ligado
    if (A.mode == Mode::Video) {
        // v23: no modo .f3v o primeiro video so comeca quando a conversao da primeira vez termina
        if (A.bink_wait) { if (!A.bink_busy) bink_begin(); return; }
        if (A.video.finished() || (!A.bink_now && A.video_native && !A.video.running() && !A.video_conv_busy)) video_next();
        return;
    }
    net_tick(static_cast<float>(dt)); net_test_tick();     // v24.3
    if (!A.pending_map.empty()) {                      // mostra a tela de loading por 2 quadros e entao carrega (bloqueante)
        if (++A.loading_frames >= 3) finish_loading();
        return;
    }
    if (A.want_tactics) { A.want_tactics = false; enter_tactics(); return; }             // v24: aqui (fora do tratador de eventos) porque pode abrir o seletor de pasta
    if (A.mode == Mode::Tactics) { tactics_tick(static_cast<float>(dt)); return; }
    if (A.mode == Mode::Browser) { if (GetForegroundWindow() == A.hwnd) browser_tick(static_cast<float>(dt)); return; }
    if (A.net_live && (A.mode == Mode::Game || A.mode == Mode::Options || A.mode == Mode::CharGen) && A.game_ok) { update_gameplay(static_cast<float>(dt)); if (!A.pending_map.empty()) return; }      // v24.3: na rede o mundo nao para (menu, dialogo, janela sem foco)
    if (A.mode != Mode::Game || A.esc_open || A.msg_open || (GetForegroundWindow() != A.hwnd && !A.autotest && A.net_test.empty())) return;
    if (!A.net_live && !A.dlg_open && A.panel == 0) update_gameplay(static_cast<float>(dt));
    const float f = static_cast<float>(dt);
    auto key = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0 || A.at_keys.count(vk) != 0; };   // v22.4: o autoteste segura teclas
    if (key(VK_CONTROL) || A.dlg_open) return;
    // teclas do F3.ini original: setas esquerda/direita = azimute; cima/baixo = elevacao (CameraTop/CameraDown); Page Up/Down = zoom (FOV);
    // teclado numerico 8/2/4/6 = rolar. Extras do F3VB: W A S D tambem rolam, roda do mouse = zoom, botao direito/meio (ou X) arrastando = girar.
    // Velocidades do sys.ini [Camera] x 0,25 (360 graus/s e rapido demais segurando a tecla; ajuste do F3VB).
    float fwd = 0, side = 0;
    if (key(VK_NUMPAD8)) fwd += 1;
    if (key(VK_NUMPAD2)) fwd -= 1;
    if (key(VK_NUMPAD4)) side -= 1;
    if (key(VK_NUMPAD6)) side += 1;
    const float border = A.lim.scroll_border * static_cast<float>(std::min(A.w, A.h));
    if (A.fullscreen || GetCapture() == nullptr) {
        if (A.mx >= 0 && A.mx <= border) side -= 1;
        if (A.mx >= A.w - 1 - border && A.mx < A.w) side += 1;
        if (A.my >= 0 && A.my <= border) fwd += 1;
        if (A.my >= A.h - 1 - border && A.my < A.h) fwd -= 1;
    }
    if (key(VK_LEFT)) A.cam.az += A.lim.az_speed * 0.25f * f;
    if (key(VK_RIGHT)) A.cam.az -= A.lim.az_speed * 0.25f * f;
    if (key(VK_UP)) A.cam.el += A.lim.el_speed * 0.25f * f;
    if (key(VK_DOWN)) A.cam.el -= A.lim.el_speed * 0.25f * f;
    if (key(VK_PRIOR)) A.cam.fov -= A.lim.fov_speed * f;
    if (key(VK_NEXT)) A.cam.fov += A.lim.fov_speed * f;
    if (A.fp) {                                                                         // v22.3: primeira pessoa: W A S D anda com o jogador
        LiveActor* P = player_actor();
        float mf = 0, ms = 0;
        if (key('W')) mf += 1; if (key('S')) mf -= 1; if (key('A')) ms -= 1; if (key('D')) ms += 1;
        mf += g_pad.walk_f; ms += g_pad.walk_s;                                          // v23.1: stick esquerdo
        if (key(VK_LEFT)) A.fp_yaw -= 2.f * f; if (key(VK_RIGHT)) A.fp_yaw += 2.f * f;
        if (key(VK_UP)) A.fp_pitch = std::min(1.2f, A.fp_pitch + 1.5f * f); if (key(VK_DOWN)) A.fp_pitch = std::max(-1.3f, A.fp_pitch - 1.5f * f);
        if (P && !P->dead && (mf != 0 || ms != 0) && (A.fp_step_t -= f) <= 0) {
            A.fp_step_t = 0.15f;
            const float fx = std::sin(A.fp_yaw), fz = std::cos(A.fp_yaw), rx = -std::cos(A.fp_yaw), rz = std::sin(A.fp_yaw);
            P->target = -1;
            go_to(*P, P->a.pos[0] + (fx * mf + rx * ms) * 4.f, P->a.pos[2] + (fz * mf + rz * ms) * 4.f);
        }
        A.cam.tx = P ? P->a.pos[0] : A.cam.tx; A.cam.tz = P ? P->a.pos[2] : A.cam.tz;
        return;
    }
    // v22.4: modo de ataque: W A S D andam (relativo a tela). v23.1: o stick esquerdo do controle anda sempre (nao tem o conflito com a tecla A)
    const bool pad_walk = g_pad.walk_mag > 0;
    if ((iso_combat() || pad_walk || (A.wasd_moving && g_pad.connected)) && !A.dlg_open && A.panel == 0) {
        LiveActor* P = player_actor();
        float mf = 0, ms = 0;
        if (iso_combat()) { if (key('W')) mf += 1; if (key('S')) mf -= 1; if (key('A')) ms -= 1; if (key('D')) ms += 1; }
        mf += g_pad.walk_f; ms += g_pad.walk_s;
        if (P && !P->dead) {
            if (mf != 0 || ms != 0) {
                if ((A.fp_step_t -= f) <= 0) {
                    A.fp_step_t = 0.12f;
                    const float az = A.cam.az * kPi / 180.f;
                    const float fx = std::sin(az), fz = std::cos(az), rx = std::cos(az), rz = -std::sin(az);
                    float mx = fx * mf + rx * ms, mz = fz * mf + rz * ms;
                    const float l = std::max(1e-3f, std::hypot(mx, mz)); mx /= l; mz /= l;
                    const bool run = key(VK_SHIFT) || (pad_walk && (g_pad.run || g_pad.walk_mag > 0.92f));
                    if (P->target >= 0 && !P->one_shot) P->target = -1;                  // andar cancela a perseguicao
                    A.pending_door = A.pending_loot = A.pending_use = -1;
                    go_to(*P, P->a.pos[0] + mx * 4.f, P->a.pos[2] + mz * 4.f, run);
                    A.wasd_moving = true;
                }
            } else if (A.wasd_moving) { A.wasd_moving = false; A.fp_step_t = 0; P->path.clear(); }   // soltou: para na hora
        }
        if (iso_combat() && A.ldown && P && P->target < 0 && P->cooldown <= 0 && !A.msg_open && !A.esc_open) {   // segurando o botao: ataca de novo
            const int ai = actor_at_mouse();
            if (LiveActor* T = actor(ai); T && !T->dead && ai != A.player) { P->target = ai; P->one_shot = true; }
        }
    }
    // rolar no plano, relativo ao azimute (escala com o zoom: o mesmo passo na tela)
    const float speed = A.lim.scroll_speed * (A.cam.fov / 10.f) * f;
    const float az = A.cam.az * kPi / 180.f;
    const float fx = std::sin(az), fz = std::cos(az);      // "frente" na tela = direcao do olhar no chao
    const float rx = std::cos(az), rz = -std::sin(az);     // "direita" na tela (mundo de mao esquerda)
    A.cam.tx += (fx * fwd + rx * side) * speed;
    A.cam.tz += (fz * fwd + rz * side) * speed;
    if (A.cam_return) {                                                                  // v22.2: volta suave (0,25 s) a vista de antes do giro do botao do meio
        float daz = A.cam_home_az - A.cam.az; while (daz > 180.f) daz -= 360.f; while (daz < -180.f) daz += 360.f;
        const float k = std::min(1.f, f * 10.f);
        A.cam.az += daz * k; A.cam.el += (A.cam_home_el - A.cam.el) * k;
        if (std::fabs(daz) < 0.2f && std::fabs(A.cam_home_el - A.cam.el) < 0.2f) { A.cam.az = A.cam_home_az; A.cam.el = A.cam_home_el; A.cam_return = false; }
    }
    clamp_camera();
}

// ------------------------------------------------------------------------------------------------ janela
void toggle_fullscreen() {
#ifdef _WIN32
    if (!A.fullscreen) {
        A.win_style = GetWindowLongPtrW(A.hwnd, GWL_STYLE);
        GetWindowRect(A.hwnd, &A.win_rect);
        MONITORINFO mi{}; mi.cbSize = sizeof mi;
        GetMonitorInfoW(MonitorFromWindow(A.hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongPtrW(A.hwnd, GWL_STYLE, static_cast<LONG_PTR>(WS_POPUP | WS_VISIBLE));
        SetWindowPos(A.hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
        A.fullscreen = true;
    } else {
        SetWindowLongPtrW(A.hwnd, GWL_STYLE, A.win_style);
        SetWindowPos(A.hwnd, nullptr, A.win_rect.left, A.win_rect.top, A.win_rect.right - A.win_rect.left, A.win_rect.bottom - A.win_rect.top, SWP_FRAMECHANGED | SWP_NOZORDER);
        A.fullscreen = false;
    }
#else
    A.fullscreen = !A.fullscreen;                                   // v22.3: Linux: _NET_WM_STATE_FULLSCREEN (platform_x11.cpp)
    f3v_posix::set_fullscreen(A.fullscreen);
#endif
    set_setting("Fullscreen", A.fullscreen ? 1.f : 0.f);
    save_settings();
    LOGF("tela cheia: %s", A.fullscreen ? "sim" : "nao");
}

void key_down(WPARAM k) {
    if (A.mode == Mode::Video) { if (k == VK_ESCAPE || k == VK_SPACE || k == VK_RETURN) video_skip(); return; }
    if (A.cm_open && k == VK_ESCAPE) { A.cm_open = false; return; }             // v23: Esc fecha o menu de contexto
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (A.mode == Mode::CharGen && A.name_edit) {                                       // v23.6: Enter fecha o painel (medido no Wine)
        if (k == VK_RETURN || k == VK_ESCAPE) { A.name_edit = A.name_sel = false; refresh_chargen(); }
        else if (k == VK_BACK) { if (A.name_sel) A.pc.name.clear(); else if (!A.pc.name.empty()) A.pc.name.pop_back(); A.name_sel = false; refresh_chargen(); }
        return;
    }
    if (A.msg_open) {
        if (k == VK_RETURN) close_message(scr("MessageBox") && !scr("MessageBox")->is_hidden(scr("MessageBox")->find("winButton1")) ? 1 : 2);
        else if (k == VK_ESCAPE) close_message(scr("MessageBox") && !scr("MessageBox")->is_hidden(scr("MessageBox")->find("winButton3")) ? 3 : 2);
        return;
    }
    if (A.mode == Mode::Tactics && A.ft && k >= VK_F1 && k <= VK_F6) { A.ft->key(static_cast<int>(k)); return; }   // v24.1: F1..F6 = esquadrao, como no original
    if (k == VK_F1 || k == VK_F3) { A.debug = !A.debug; return; }                       // F1 = ToggleStatistics no original
    if (k == VK_F8) { A.audio.set_muted(!A.audio.muted()); say(A.audio.muted() ? "Som desligado (F8)" : "Som ligado (F8)", 2); return; }
    if (ctrl && k == 'F') { toggle_fullscreen(); return; }                              // Ctrl+F = ToggleFullscreen no original
    if (A.mode == Mode::Browser) { browser_key(k); return; }
    if (A.mode == Mode::Tactics) { if (A.ft) A.ft->key(static_cast<int>(k)); return; }   // v24
    if (A.mode == Mode::Game && !A.msg_open && note_key(static_cast<unsigned>(k))) return;      // v24.3
    if (!A.msg_open && mp_key(static_cast<unsigned>(k))) return;
    if (A.mode == Mode::MainMenu && k == VK_F9) { enter_browser(); return; }          // v22.1: navegador de objetos e mapas
    switch (A.mode) {
        case Mode::Video: case Mode::Browser: case Mode::Tactics: break;
        case Mode::MainMenu:
            if (k == VK_RETURN && scr("CharacterGeneration")) { new_character(); enter_chargen(false); }
            break;
        case Mode::Options:
            if (k == VK_ESCAPE) { save_settings(); close_options(); }
            break;
        case Mode::CharGen:
            if (k == VK_ESCAPE) { if (A.chargen_view) A.mode = Mode::Game; else enter_mainmenu(); }
            break;
        case Mode::Game:
            if (A.dlg_open) {
                if (k == VK_ESCAPE) close_dialog();
                else if (k >= '1' && k <= '9') dialog_choose(static_cast<std::size_t>(k - '1'));
                else if (k >= VK_NUMPAD1 && k <= VK_NUMPAD9) dialog_choose(static_cast<std::size_t>(k - VK_NUMPAD1));
                return;
            }
            if (k == VK_ESCAPE && A.attack_mode && !A.panel && !A.esc_open) { A.attack_mode = false; A.wasd_moving = false; say(tr("Modo de ataque desligado"), 1.5); return; }   // v22.4
            if (k == VK_ESCAPE && A.cont_open && !A.panel) { close_container(); return; }   // v23.4: Esc fecha a janela de saque solta
            if (k == VK_ESCAPE) { if (A.panel) A.panel = 0; else A.esc_open = !A.esc_open; if (A.esc_open) A.audio.sfx("f3_messagebox_open"); return; }
            if (A.esc_open) break;
            if (ctrl) {                                                                  // Ctrl+... do F3.ini original
                if (k == 'L') { A.lightmaps = !A.lightmaps; say(A.lightmaps ? "Iluminação (lightmaps) ligada" : "Iluminação (lightmaps) desligada", 2); }
                else if (k == 'W') A.wire = !A.wire;
                else if (k == 'N') { new_character(); enter_chargen(false); }              // RequestNewGame
                break;
            }
            if (A.attack_mode && !A.fp && (k == 'W' || k == 'A' || k == 'S' || k == 'D')) break;   // v22.4: no modo de ataque W A S D andam
            if (A.tb_on && k == VK_RETURN) { tb_end_turn(); return; }      // v24.3
            if (A.net_live && k == VK_RETURN) { A.note_edit = -3; A.note_text.clear(); return; }      // conversa da rede
            if (k == 'A' || k == VK_SPACE) {                                             // AttackMode (A no F3.ini original; v22.4: espaco tambem, e sai com espaco/Esc)
                A.attack_mode = !A.attack_mode;
                say(A.attack_mode ? tr("Modo de ataque: W A S D andam, clique ataca (espaço ou Esc sai)") : tr("Modo de ataque desligado"), 2.0);
                if (!A.attack_mode) A.wasd_moving = false;
            }
            else if (k == 'I') { A.panel = A.panel == 1 ? 0 : 1; if (A.panel == 1) refresh_inventory(); }   // InventoryWindow
            else if (k == 'P') { A.panel = A.panel == 2 ? 0 : 2; A.pip_mode = 0; }                           // PipBoy
            else if (k == 'C') enter_chargen(true);                                      // CharacterRecordWindow
            else if (k == 'G') open_options(TAB_GAME, Mode::Game);                       // GameOptions
            else if (k == 'V') open_options(TAB_VIDEO, Mode::Game);                      // VideoOptions
            else if (k == 'F') {                                                           // v22.3: camera em primeira pessoa (entra/sai)
                A.fp = !A.fp;
                if (const LiveActor* P = player_actor(); P && A.fp) { A.fp_yaw = P->a.yaw; A.fp_pitch = -0.1f; }
                say(A.fp ? tr("Primeira pessoa (F sai; botão do meio olha; W A S D anda)") : tr("Câmera isométrica"), 2.0);
            }
            else if (k == VK_HOME) { A.cam.az = A.cam_home_az; A.cam.el = A.cam_home_el; A.cam_return = false;
                if (const LiveActor* P = player_actor()) { A.cam.tx = P->a.pos[0]; A.cam.ty = P->a.pos[1]; A.cam.tz = P->a.pos[2]; clamp_camera(); }   // v23.3: como o CameraReset do original (Home centra no jogador)
                say(tr("Câmera de volta à vista isométrica"), 1.5); }
            else if (k == 'L') open_options(TAB_LOAD, Mode::Game);                       // LoadGameOptions
            else if (k == 'H') open_options(TAB_HOTKEYS, Mode::Game);                    // HotKeyOptions
            else if (k == 'M') open_options(TAB_MULTI, Mode::Game);                      // MultiplayerOptions
            else if (k == VK_HOME) place_camera_at_start();                              // CameraReset
            else if (k == VK_F5) { A.want_snap = true; A.quicksave_pending = true; }      // v20: atalhos extras do F3VB (v22.2: salva no proximo quadro, com a foto)
            else if (k == VK_F9) { std::string e; if (net_client()) say("Only the host can load a game."); else if (!load_game(e)) say(tr("Não carregou: ") + e); }
            else if (k == VK_F2) A.markers = !A.markers;                                 // extra do F3VB: marcadores das entidades
            else if (k == VK_F4) { A.fog = !A.fog; say(A.fog ? "Névoa do mapa ligada (F4)" : "Névoa desligada (F4)", 2); }
            break;
    }
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE: A.w = std::max(1, static_cast<int>(LOWORD(lp))); A.h = std::max(1, static_cast<int>(HIWORD(lp))); gfx::resize(A.w, A.h); return 0;
        case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) { SetCursor(nullptr); return TRUE; } break;          // o cursor e desenhado pelo jogo (GUI_DefaultCursor.tga)
        case WM_MOUSEMOVE: {
            if (A.rdown && (std::abs(static_cast<short>(LOWORD(lp)) - A.r_x0) > 6 || std::abs(static_cast<short>(HIWORD(lp)) - A.r_y0) > 6)) A.r_moved = true;   // v23
            const int x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
            const int dx = x - A.mx, dy = y - A.my;
#if !defined(__ANDROID__)
            if (A.touch && !A.ldown && vpad_touch(0, 1, static_cast<float>(x), static_cast<float>(y))) { A.mx = x; A.my = y; return 0; }   // v24
#endif
            A.mx = x; A.my = y;
            if (A.mode == Mode::Tactics && A.ft) { A.ft->mouse_move(x, y); return 0; }   // v24
            if (!A.slider.empty() && A.ldown) { A.gl->to_virtual(x, y, A.vx, A.vy); slider_drag(A.vx); }
            if (A.drag_kind && A.ldown) { A.gl->to_virtual(x, y, A.vx, A.vy); container_mouse_move(A.vx, A.vy); }
            if (A.mode == Mode::Browser && A.ldown && A.br_sb) { float vx, vy; A.gl->to_virtual(x, y, vx, vy); browser_mouse(3, vx, vy, 0, 0, 0); return 0; }
            if (A.mode == Mode::Browser && A.ldown && A.br_tdrag) { float vx, vy; A.gl->to_virtual(x, y, vx, vy); browser_mouse(5, vx, vy, 0, 0, 0); return 0; }   // v22.4
            if (A.mode == Mode::Browser && (A.ldown || A.rdown || A.mdown) && A.br_drag) { A.br_pan = (A.rdown || A.mdown) && !A.ldown; /* v22.4: meio (2 dedos) tambem anda */ browser_mouse(2, 0, 0, static_cast<float>(dx), static_cast<float>(dy), 0); return 0; }
            const bool rotate = A.mdown || ((GetKeyState('X') & 0x8000) != 0);           // X = CameraMouseRotate no original
            if (rotate && A.mode == Mode::Game && !A.dlg_open && A.fp) { A.fp_yaw += dx * 0.006f; A.fp_pitch = std::clamp(A.fp_pitch - dy * 0.005f, -1.3f, 1.2f); }
            else if (rotate && A.mode == Mode::Game && !A.dlg_open) { A.cam_return = false; A.cam.az -= dx * 0.4f; A.cam.el = std::clamp(A.cam.el + dy * 0.3f, A.lim.el_min, A.lim.el_max); }
            if (A.rdown && !A.mdown && A.mode == Mode::Game && !A.dlg_open) {           // v22.2: botao direito segurado = arrasta o chao (pan horizontal)
                const float upp = 2.f * A.cam.dist * std::tan(A.cam.fov * 0.5f * kPi / 180.f) / static_cast<float>(std::max(1, A.h));   // unidades por pixel
                const float az = A.cam.az * kPi / 180.f, sel = std::max(0.3f, std::sin(A.cam.el * kPi / 180.f));
                const float fx = std::sin(az), fz = std::cos(az), rx = std::cos(az), rz = -std::sin(az);
                A.cam.tx += (-rx * dx + fx * dy / sel) * upp;
                A.cam.tz += (-rz * dx + fz * dy / sel) * upp;
                clamp_camera();
            }
            return 0;
        }
        case WM_LBUTTONDOWN:
#if !defined(__ANDROID__)
            if (A.touch && vpad_touch(0, 0, static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)))) { SetCapture(hwnd); return 0; }   // v24
#endif
            A.ldown = true; A.mx = static_cast<short>(LOWORD(lp)); A.my = static_cast<short>(HIWORD(lp)); SetCapture(hwnd); mouse_down(); return 0;
        case WM_LBUTTONUP:
#if !defined(__ANDROID__)
            if (A.touch && !A.ldown && vpad_touch(0, 2, static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)))) { ReleaseCapture(); return 0; }   // v24
#endif
            A.ldown = false; A.br_sb = 0; ReleaseCapture();
            if (A.mode == Mode::Tactics && A.ft && !A.msg_open) { A.ft->mouse_up(0, static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))); return 0; }   // v24
            mouse_up(); return 0;
        case WM_RBUTTONDOWN: A.rdown = true; if (A.mode == Mode::Browser) A.br_drag = true; A.mx = static_cast<short>(LOWORD(lp)); A.my = static_cast<short>(HIWORD(lp));
            A.r_x0 = A.mx; A.r_y0 = A.my; A.r_moved = false; SetCapture(hwnd); if (A.mode == Mode::Tactics && A.ft) A.ft->mouse_down(1, A.mx, A.my); return 0;
        case WM_RBUTTONUP: A.rdown = false; if (!A.mdown) ReleaseCapture();
            if (A.mode == Mode::Tactics && A.ft) { A.ft->mouse_up(1, A.mx, A.my); return 0; }   // v24
            if (!A.r_moved && A.mode == Mode::Game) {
                const GuiScreen* ab = scr("Actionbar");
                const GuiWidget* hw = ab ? ab->hit(A.vx, A.vy) : nullptr;
                if (hw && hw->name == "btnWeapon01") { cycle_weapon_mode(); A.audio.sfx("f3_button_down_01"); }   // v23.2: clique direito na arma = proximo modo
                else context_menu_open();                                        // v23: clique direito sem arrastar = menu de contexto
            }
            return 0;
        case WM_MBUTTONDOWN:                                                             // v22.2: meio = girar; ao soltar volta a vista isometrica de antes
            A.mdown = true; if (A.mode == Mode::Browser) A.br_drag = true; A.mx = static_cast<short>(LOWORD(lp)); A.my = static_cast<short>(HIWORD(lp));
            A.cam_return = false; SetCapture(hwnd); if (A.mode == Mode::Tactics && A.ft) A.ft->mouse_down(2, A.mx, A.my); return 0;
        case WM_MBUTTONUP: A.mdown = false; if (!A.rdown) ReleaseCapture(); if (A.mode == Mode::Tactics && A.ft) A.ft->mouse_up(2, A.mx, A.my); return 0;   // v22.3: a camera FICA no angulo escolhido (Home volta a vista isometrica)
        case WM_MOUSEWHEEL:
            if (A.mode == Mode::Tactics) { if (A.ft) A.ft->wheel(static_cast<float>(static_cast<short>(HIWORD(wp))) / 120.f); return 0; }   // v24
            if (A.mode == Mode::Browser) {
                POINT pt{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))}; ScreenToClient(hwnd, &pt);
                float vx, vy; A.gl->to_virtual(pt.x, pt.y, vx, vy);
                browser_mouse(1, vx, vy, 0, 0, static_cast<float>(static_cast<short>(HIWORD(wp))) / 120.f); return 0;
            }
            if (A.mode == Mode::Game && A.cont_open && A.panel == 1) { const float d = static_cast<float>(static_cast<short>(HIWORD(wp))) / 120.f; A.cont_scroll += d > 0 ? -1 : 1; refresh_container(); return 0; }   // v22.3
            if (A.mode == Mode::Game) { const float d = static_cast<float>(static_cast<short>(HIWORD(wp))) / 120.f; A.cam.fov -= d * 1.f; clamp_camera(); } return 0;
        case WM_CHAR:
            if (A.mode == Mode::Browser) { browser_char(static_cast<unsigned>(wp)); return 0; }
            if (A.mode == Mode::Game && note_char(static_cast<unsigned>(wp))) return 0;
            if (!A.msg_open && mp_char_in(static_cast<unsigned>(wp))) return 0;
            if (A.mode == Mode::CharGen && A.name_edit && wp >= 32 && wp < 256 && wp != 127) {
                if (A.name_sel) { A.pc.name.clear(); A.name_sel = false; }                      // v23.6: o nome vem todo selecionado: digitar troca
                if (A.pc.name.size() < 16) A.pc.name.push_back(static_cast<char>(wp));
                refresh_chargen();
            }
            return 0;
        case WM_SYSKEYDOWN: if (wp == VK_RETURN) { toggle_fullscreen(); return 0; } break;
        case WM_KEYDOWN: key_down(wp); return 0;
        case WM_DESTROY: LOGF("janela fechada (%.1f s, %llu quadros)", A.t, A.total_frames); PostQuitMessage(0); return 0;
        default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ------------------------------------------------------------------------------------------------ escolha da pasta da demo
// Ordem: --demo <pasta> > --assets <original_assets> (copia extraida, para depuracao) > pasta gravada no F3VB.ini > F3VB_DEMO_DIR >
// seletor de pastas do Windows. A pasta escolhida no seletor (ou por --demo) e gravada no F3VB.ini ao lado do .exe.
bool open_source(const std::vector<std::string>& args, bool allow_pick = true) {
    std::string arg_demo, arg_assets;
    bool repick = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if ((args[i] == "--demo" || args[i] == "--pasta") && i + 1 < args.size()) arg_demo = args[++i];
        else if (args[i] == "--assets" && i + 1 < args.size()) arg_assets = args[++i];
        else if (args[i] == "--escolher-pasta" || args[i] == "--reset") repick = true;
    }
    if (arg_assets.empty() && arg_demo.empty()) arg_assets = env_utf8("F3VB_ASSETS_DIR");
    std::string err;
    if (!arg_demo.empty()) {
        if (A.vfs.open_demo(arg_demo, err)) { A.demo_dir = arg_demo; A.cfg.values["demo"] = arg_demo; save_settings(); return true; }
        LOGF("--demo \"%s\" recusada: %s", arg_demo.c_str(), err.c_str());
        box(tr("A pasta passada em --demo não é a demo do Van Buren:") + "\n" + arg_demo + "\n\n" + err, MB_OK | MB_ICONWARNING);
    } else if (!arg_assets.empty()) {
        if (A.vfs.open_extracted(arg_assets, err)) { A.assets_dir = arg_assets; return true; }
        LOGF("copia extraida \"%s\" recusada: %s", arg_assets.c_str(), err.c_str());
    }
    if (!repick) {
        const std::string saved = A.cfg.get("demo");
        if (!saved.empty()) {
            if (A.vfs.open_demo(saved, err)) { A.demo_dir = saved; LOGF("pasta da demo (F3VB.ini): %s", saved.c_str()); return true; }
            LOGF("pasta gravada no F3VB.ini nao serve mais (%s): %s", saved.c_str(), err.c_str());
            box(tr("A pasta da demo gravada não está mais disponível:") + "\n" + saved + "\n\n" + err + "\n\n" + tr("Escolha a pasta de novo."), MB_OK | MB_ICONINFORMATION);
        }
        const std::string envd = env_utf8("F3VB_DEMO_DIR");
        if (!envd.empty() && A.vfs.open_demo(envd, err)) { A.demo_dir = envd; A.cfg.values["demo"] = envd; save_settings(); return true; }
    }
    if (!allow_pick) return false;                                       // v22.4.1: Linux/Android: o seletor e a tela do jogo (run_folder_picker)
    std::string start = A.cfg.get("demo");
    for (;;) {
        const std::string pick = pick_folder(A.hwnd, widen(tr("F3VB: escolha a pasta da demo do Van Buren (a que tem F3.exe, resource.rht e a pasta data)")).c_str(), start);
        if (pick.empty()) { LOGF("seletor de pasta cancelado"); return false; }
        if (A.vfs.open_demo(pick, err)) {
            A.demo_dir = pick;
            A.cfg.values["demo"] = pick;
            save_settings();
            LOGF("pasta da demo escolhida e gravada em %s: %s", A.config_path.c_str(), pick.c_str());
            return true;
        }
        LOGF("pasta escolhida recusada (%s): %s", pick.c_str(), err.c_str());
        if (box(tr("Esta pasta não é a demo do Van Buren:") + "\n" + pick + "\n\n" + err + "\n\n" + tr("Escolher outra pasta?"), MB_YESNO | MB_ICONWARNING) != IDYES) return false;
        start = pick;
    }
}


#if !defined(_WIN32)
// ------------------------------------------------------------------------------------------------ v22.4.1: seletor de pasta na tela
// Linux e Android nao tem o seletor de pastas do Windows. Quando a demo nao e achada (--demo, F3VB.ini, F3VB_DEMO_DIR, pastas fixas do
// Android), o jogo abre esta tela: lista as pastas, marca [DEMO] onde ha resource.rht, sobe/entra com toque ou clique, e "USE THIS
// FOLDER" grava a pasta no F3VB.ini. No Android tambem pede o acesso aos arquivos do aparelho (Android 11+: "acesso a todos os
// arquivos"; 6..10: permissao de leitura/escrita). Em ingles, como o resto do jogo.
namespace picker {
struct Input { bool down = false, held = false, up = false, quit = false; int x = -1, y = -1, x0 = 0, y0 = 0; float wheel = 0; int key = 0; bool dragged = false; };
Input g_in;
LRESULT CALLBACK proc(HWND, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE: A.w = std::max(1, static_cast<int>(LOWORD(lp))); A.h = std::max(1, static_cast<int>(HIWORD(lp))); gfx::resize(A.w, A.h); return 0;
        case WM_MOUSEMOVE: {                                            // o Android manda (-1,-1) quando o dedo sai: ignora
            const int x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
            if (x >= 0 && y >= 0) { g_in.x = x; g_in.y = y; }
            return 0;
        }
        case WM_LBUTTONDOWN: g_in.x = g_in.x0 = static_cast<short>(LOWORD(lp)); g_in.y = g_in.y0 = static_cast<short>(HIWORD(lp));
            g_in.down = true; g_in.held = true; g_in.dragged = false; return 0;
        case WM_LBUTTONUP: case WM_RBUTTONUP: {                         // v22.4.2: a posicao do SOLTAR vem na propria mensagem
            const int x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
            if (msg == WM_LBUTTONUP && (x < 0 || y < 0)) return 0;         // Android: segurar 0,5 s vira botao direito (o esquerdo sai em -1,-1)
            g_in.x = x; g_in.y = y;
            if (g_in.held) g_in.up = true;
            g_in.held = false; return 0;
        }
        case WM_MOUSEWHEEL: g_in.wheel += static_cast<float>(static_cast<short>(HIWORD(wp))) / 120.f; return 0;
        case WM_KEYDOWN: g_in.key = static_cast<int>(wp); return 0;
        case WM_DESTROY: g_in.quit = true; return 0;
        default: return 0;
    }
}
struct Entry { std::string name; bool demo = false; };
bool g_tactics = false;                 // v24: o mesmo seletor escolhe a pasta do Fallout Tactics
bool has_rht(const std::string& dir) {
    if (g_tactics) return !ft::Files::find_core(dir).empty();
    DIR* d = opendir(dir.c_str());
    if (!d) return false;
    bool found = false;
    while (dirent* e = readdir(d)) if (lower_ascii(e->d_name) == "resource.rht") { found = true; break; }
    closedir(d);
    return found;
}
bool is_dir(const std::string& p) { struct stat st{}; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
std::string parent(const std::string& p) {
    if (p.size() <= 1) return "/";
    std::string q = p; while (q.size() > 1 && q.back() == '/') q.pop_back();
    const std::size_t s = q.rfind('/');
    return s == 0 || s == std::string::npos ? std::string("/") : q.substr(0, s);
}
std::string join(const std::string& a, const std::string& b) { return a == "/" ? "/" + b : a + "/" + b; }
bool list(const std::string& dir, std::vector<Entry>& out) {
    out.clear();
    DIR* d = opendir(dir.c_str());
    if (!d) return false;
    while (dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (n == "." || n == ".." || n.empty() || n[0] == '.') continue;
        const std::string full = join(dir, n);
        if (!is_dir(full)) continue;
        out.push_back({n, false});
    }
    closedir(d);
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return lower_ascii(a.name) < lower_ascii(b.name); });
    if (out.size() <= 400) for (Entry& e : out) e.demo = has_rht(join(dir, e.name));
    return true;
}
}  // namespace picker

// Devolve true com a demo aberta (A.vfs) e gravada no F3VB.ini; false = a pessoa saiu (QUIT / voltar no topo / fechar a janela).
// v22.4.2: o desenho usa a tela INTEIRA (nao so o 4:3 do meio), o tamanho real da superficie a cada quadro (o Android entrega a janela
// com 2640x1280 depois do primeiro tamanho), e no toque as linhas/botoes/letras sao maiores (dedo, nao mouse).
bool run_folder_picker() {
    using namespace picker;
    {   // fontes do sistema para os textos (a demo, com as fontes dela, ainda nao foi aberta)
        std::size_t ns = 0;
        for (const char* d : {"fonts", "/usr/share/fonts/truetype/msttcorefonts", "/usr/share/fonts/TTF", "/usr/share/fonts/truetype/liberation",
                              "/usr/share/fonts/truetype/liberation2", "/usr/share/fonts/liberation", "/usr/share/fonts/truetype/dejavu", "/system/fonts"})
            ns += A.ui.add_system_fonts(d[0] == '/' ? std::string(d) : path_join(A.exe, d));
        LOGF("seletor de pasta: %zu fontes do sistema", ns);
    }
#if defined(__ANDROID__)
    const std::string home_root = "/storage/emulated/0";
    const float k = 1.7f;                                               // escala do toque
#else
    const std::string home_root = env_utf8("HOME").empty() ? std::string("/") : env_utf8("HOME");
    const float k = A.touch ? 1.5f : 1.f;
#endif
    std::string cur = A.cfg.get(g_tactics ? "TacticsFolder" : "demo");
    while (!cur.empty() && !is_dir(cur)) cur = cur == "/" ? std::string() : parent(cur);
    if (cur.empty()) cur = is_dir(home_root) ? home_root : "/";
    std::vector<Entry> items;
    bool readable = list(cur, items), cur_demo = has_rht(cur);
    float scroll = 0, scroll0 = 0;                                      // em linhas
    std::string status;
    bool access = f3v_posix::storage_access();
    double t_access = 0;
    g_in = Input{};
    LOGF("seletor de pasta aberto em %s (acesso aos arquivos: %s)", cur.c_str(), access ? "sim" : "NAO");
    auto go = [&](const std::string& p) {
        std::vector<Entry> tmp;
        if (!list(p, tmp)) { status = "Cannot open this folder (no permission?): " + p; LOGF("seletor: nao abriu %s", p.c_str()); return; }
        cur = p; items.swap(tmp); scroll = 0; cur_demo = has_rht(cur); readable = true; status.clear();
        LOGF("seletor: %s (%zu pastas%s)", cur.c_str(), items.size(), cur_demo ? ", DEMO" : "");
    };
    struct Btn { std::string label; float x0, y0, x1, y1; int id; };
    const std::uint8_t white[4] = {235, 235, 235, 255}, grey[4] = {165, 165, 165, 255}, gold[4] = {255, 210, 110, 255}, green[4] = {140, 255, 140, 255}, red[4] = {255, 150, 130, 255};
    LARGE_INTEGER fq, last; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&last);
    for (;;) {
        g_in.down = g_in.up = false; g_in.wheel = 0; g_in.key = 0;
        if (!f3v_posix::pump_events(proc) || g_in.quit) { LOGF("seletor de pasta: janela fechada"); return false; }
        { int w = 0, h = 0; f3v_posix::client_size(w, h); if (w > 0 && h > 0) { A.w = w; A.h = h; } }   // tamanho real da superficie
        LARGE_INTEGER now; QueryPerformanceCounter(&now);
        const double dt = static_cast<double>(now.QuadPart - last.QuadPart) / static_cast<double>(fq.QuadPart); last = now;
        t_access += dt;
        if (t_access > 1.0) {                                           // a pessoa pode ter ligado o acesso nas configuracoes do Android
            t_access = 0;
            const bool a2 = f3v_posix::storage_access();
            if (a2 != access) { access = a2; LOGF("seletor: acesso aos arquivos agora %s", access ? "sim" : "NAO"); go(cur); }
        }
        A.gl->begin(A.w, A.h);
        float L = 0, T = 0, R = 1024, B = 768;                          // a parte da tela virtual que aparece (a tela toda, nao so o 4:3)
        A.gl->to_virtual(0, 0, L, T); A.gl->to_virtual(A.w, A.h, R, B);
        const float m = 16.f * k, W = R - L - 2.f * m;
        const float f_title = 24.f * k, f_text = 15.f * k, f_btn = 15.f * k, f_row = 18.f * k;
        const float btn_h = 30.f * k, row_h = 34.f * k;
        float y = T + m * 0.6f;
        const float y_title = y; y += f_title + 6.f * k;
        const float y_help = y; y += f_text + 4.f * k;
        const float y_path = y; y += f_text + 4.f * k;
        const float y_status = y; y += f_text + 8.f * k;
        // botoes: na largura da tela, quebrando em mais de uma linha se precisar
        std::vector<std::pair<std::string, int>> bl = {{"UP", 1}, {"USE THIS FOLDER", 2}};
#if defined(__ANDROID__)
        bl.push_back({"STORAGE", 3}); bl.push_back({"DOWNLOAD", 4}); bl.push_back({"APP FOLDER", 5});
        if (!access) bl.push_back({"ALLOW FILE ACCESS", 6});
#else
        bl.push_back({"HOME", 3}); bl.push_back({"/", 7});
#endif
        bl.push_back({"QUIT", 9});
        std::vector<Btn> btn;
        float bx = L + m;
        for (const auto& [l, id] : bl) {
            const float w = A.gl->text_width("Arial", f_btn, l) + 28.f * k;
            if (bx + w > R - m && bx > L + m) { bx = L + m; y += btn_h + 8.f * k; }
            btn.push_back({l, bx, y, bx + w, y + btn_h, id});
            bx += w + 8.f * k;
        }
        y += btn_h + 10.f * k;
        const float list_y0 = y, list_y1 = B - m * 0.6f;
        const int vis_rows = std::max(1, static_cast<int>((list_y1 - list_y0) / row_h));
        // entrada (o arrasto conta a partir de 3% da altura da tela: o dedo mexe um pouco ao tocar)
        float vx = -1, vy = -1;
        if (g_in.x >= 0) A.gl->to_virtual(g_in.x, g_in.y, vx, vy);
        float vx0 = 0, vy0 = 0; A.gl->to_virtual(g_in.x0, g_in.y0, vx0, vy0);
        const float slop = (B - T) * 0.03f;
        if (g_in.down) scroll0 = scroll;
        if (g_in.held && std::fabs(vy - vy0) > slop && vy0 >= list_y0) { g_in.dragged = true; scroll = scroll0 - (vy - vy0) / row_h; }
        int action = 0; std::string enter;
        if (g_in.up && !g_in.dragged && std::fabs(vy - vy0) <= slop && std::fabs(vx - vx0) <= slop * 2.f) {
            for (const Btn& b : btn) if (vx0 >= b.x0 && vx0 < b.x1 && vy0 >= b.y0 && vy0 < b.y1) action = b.id;
            if (!action && vy0 >= list_y0 && vy0 < list_y1 && vx0 >= L + m && vx0 < R - m) {
                const int i = static_cast<int>(scroll) + static_cast<int>((vy0 - list_y0) / row_h);
                if (i >= 0 && i < static_cast<int>(items.size())) enter = join(cur, items[static_cast<std::size_t>(i)].name);
            }
        }
        scroll -= g_in.wheel * 3.f;
        if (g_in.key == VK_ESCAPE || g_in.key == VK_BACK) action = cur == "/" || cur == home_root ? 9 : 1;   // voltar do Android = subir
        if (g_in.key == VK_DOWN) scroll += 1; if (g_in.key == VK_UP) scroll -= 1;
        if (g_in.key == VK_NEXT) scroll += static_cast<float>(vis_rows); if (g_in.key == VK_PRIOR) scroll -= static_cast<float>(vis_rows);
        if (g_in.key == VK_RETURN) action = 2;
        scroll = std::clamp(scroll, 0.f, std::max(0.f, static_cast<float>(items.size()) - static_cast<float>(vis_rows)));
        if (!enter.empty()) go(enter);
        switch (action) {
            case 1: go(parent(cur)); break;
            case 2: {
                std::string err;
                if (g_tactics) {                                       // v24
                    if (cur_demo) { A.cfg.values["TacticsFolder"] = cur; save_settings(); LOGF("seletor de pasta: Tactics em %s", cur.c_str()); A.gl->end(); return true; }
                    status = "This is not a Fallout Tactics folder (core/tiles_0.bos is missing)."; break;
                }
                if (A.vfs.open_demo(cur, err)) {
                    A.demo_dir = cur; A.cfg.values["demo"] = cur; save_settings();
                    LOGF("seletor de pasta: demo escolhida e gravada em %s: %s", A.config_path.c_str(), cur.c_str());
                    return true;
                }
                status = "This is not the Van Buren demo folder: " + err;
                LOGF("seletor: pasta recusada %s: %s", cur.c_str(), err.c_str());
                break;
            }
            case 3: go(home_root); break;
            case 4: go(home_root + "/Download"); break;
            case 5: { const std::string f = f3v_posix::app_files_dir(); if (!f.empty()) { mkdir(f.c_str(), 0775); mkdir((f + "/demo").c_str(), 0775); go(f); } break; }
            case 6: LOGF("seletor: pedindo acesso aos arquivos"); f3v_posix::request_storage_access();
                    status = "Turn on \"Allow access to manage all files\" for F3VB Engine, then come back here."; break;
            case 7: go("/"); break;
            case 9: LOGF("seletor de pasta: QUIT"); A.gl->end(); return false;
            default: break;
        }
        // desenho
        glViewport(0, 0, A.w, A.h);
        glClearColor(0.05f, 0.05f, 0.06f, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        A.gl->text("Arial", f_title, L + m, y_title, g_tactics ? "F3VB Engine - choose the Fallout Tactics folder" : "F3VB Engine - choose the Van Buren demo folder", gold, 0);
        A.gl->text("Arial", f_text, L + m, y_help, g_tactics ? "Open the game folder (the one with core, marked [GAME]) and tap USE THIS FOLDER. QUIT goes back." : "Open the demo folder (it has resource.rht and data, marked [DEMO]) and tap USE THIS FOLDER.", grey, 0);
        A.gl->text("Arial", f_text, L + m, y_path, std::string(cur_demo ? (g_tactics ? "[GAME] " : "[DEMO] ") : "") + cur, cur_demo ? green : white, 0);
        if (!status.empty()) A.gl->text("Arial", f_text, L + m, y_status, status, red, 0);
        else if (!access) A.gl->text("Arial", f_text, L + m, y_status, "No access to your files yet: tap ALLOW FILE ACCESS (or copy the demo to APP FOLDER/demo).", red, 0);
        else if (!readable) A.gl->text("Arial", f_text, L + m, y_status, "This folder cannot be read.", red, 0);
        for (const Btn& b : btn) {
            const bool hot = (b.id == 2 && cur_demo) || b.id == 6;
            A.gl->rect(b.x0 - 2, b.y0 - 2, b.x1 + 2, b.y1 + 2, 0.55f, 0.45f, 0.2f, 1.f);
            A.gl->rect(b.x0, b.y0, b.x1, b.y1, hot ? 0.30f : 0.10f, hot ? 0.24f : 0.10f, hot ? 0.06f : 0.09f, 1.f);
            A.gl->text("Arial", f_btn, (b.x0 + b.x1) * 0.5f, b.y0 + (btn_h - f_btn) * 0.45f, b.label, hot ? gold : white, 1);
        }
        A.gl->rect(L + m - 4, list_y0 - 4, R - m + 4, list_y1 + 4, 0.09f, 0.09f, 0.10f, 1.f);
        const int first = static_cast<int>(scroll);
        for (int r = 0; r < vis_rows; ++r) {
            const int i = first + r;
            if (i >= static_cast<int>(items.size())) break;
            const Entry& e = items[static_cast<std::size_t>(i)];
            const float ry = list_y0 + static_cast<float>(r) * row_h;
            if (r % 2) A.gl->rect(L + m, ry, R - m - 12.f * k, ry + row_h, 0.12f, 0.12f, 0.13f, 1.f);
            A.gl->text("Arial", f_row, L + m + 12.f * k, ry + (row_h - f_row) * 0.45f, std::string(e.demo ? (g_tactics ? "[GAME]  " : "[DEMO]  ") : "") + e.name + "/", e.demo ? green : white, 0);
        }
        if (items.empty()) A.gl->text("Arial", f_row, L + m + 12.f * k, list_y0 + 8.f, readable ? "(no folders here)" : "(cannot read this folder)", grey, 0);
        if (static_cast<int>(items.size()) > vis_rows) {               // barra de rolagem
            const float h = list_y1 - list_y0, t0 = list_y0 + h * scroll / static_cast<float>(items.size()), t1 = t0 + h * static_cast<float>(vis_rows) / static_cast<float>(items.size());
            A.gl->rect(R - m - 8.f * k, list_y0, R - m, list_y1, 0.15f, 0.15f, 0.16f, 1.f);
            A.gl->rect(R - m - 8.f * k, t0, R - m, t1, 0.6f, 0.5f, 0.25f, 1.f);
        }
        A.gl->end();
        gfx::present();
    }
}
#endif

bool pick_tactics_folder(std::string& err);   // v24 (ft/ft_glue.inl)

// ================================================================================================ v23: tela de pre-configuracao
// Abre ANTES do menu principal (Windows, Linux e Android), sem depender de nada da demo: pasta do jogo, idioma, videos de abertura,
// graficos (tela cheia, tamanho da janela, API, MSAA, VSync, anisotropico, efeitos...), som e MODS. Cada mudanca e gravada na hora
// pela propria tela (no F3VB.ini, que a pessoa nao precisa mais abrir). Gravar DENTRO do executavel nao da: o .exe aberto fica
// travado pelo Windows, o AppImage e somente leitura e o APK e assinado (mudar um byte invalida a assinatura) - por isso o arquivo.
// O que so vale com a janela nova (MSAA, tamanho, API) reinicia o jogo sozinho ao apertar START (Android: vale na proxima abertura).
// F3VB.ini: ShowLauncher=0 pula a tela; a tela tambem abre com  --setup  (ou --configurar), e e pulada com --no-launcher, --autoteste,
// --check, --skip-menu, --map e --navegador.
// v23.4: seta do sistema na tela Setup (o jogo esconde a do sistema e desenha a da demo)
void f3v_posix_cursor(bool on) {
#ifdef _WIN32
    (void)on;                                                  // no Windows: WM_SETCURSOR do proc da tela Setup
#else
    f3v_posix::show_system_cursor(on);
#endif
}
namespace launcher {
struct Input { bool down = false, held = false, up = false, quit = false; int x = -1, y = -1, x0 = 0, y0 = 0; float wheel = 0; int key = 0; bool dragged = false; };
Input g_in;
#ifdef _WIN32
WNDPROC g_old = nullptr;
#endif
LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE: A.w = std::max(1, static_cast<int>(LOWORD(lp))); A.h = std::max(1, static_cast<int>(HIWORD(lp))); gfx::resize(A.w, A.h); return 0;
        case WM_MOUSEMOVE: {
            const int x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
            if (x >= 0 && y >= 0) { g_in.x = x; g_in.y = y; }
            return 0;
        }
        case WM_LBUTTONDOWN: g_in.x = g_in.x0 = static_cast<short>(LOWORD(lp)); g_in.y = g_in.y0 = static_cast<short>(HIWORD(lp));
            g_in.down = true; g_in.held = true; g_in.dragged = false; return 0;
        case WM_LBUTTONUP: case WM_RBUTTONUP: {
            const int x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
            if (msg == WM_LBUTTONUP && (x < 0 || y < 0)) return 0;
            g_in.x = x; g_in.y = y;
            if (g_in.held) g_in.up = true;
            g_in.held = false; return 0;
        }
        case WM_MOUSEWHEEL: g_in.wheel += static_cast<float>(static_cast<short>(HIWORD(wp))) / 120.f; return 0;
        case WM_KEYDOWN: g_in.key = static_cast<int>(wp); return 0;
        case WM_CLOSE: case WM_DESTROY: g_in.quit = true; return 0;
#ifdef _WIN32
        // v23.4: o jogo esconde a seta do sistema (desenha o cursor da demo); na tela Setup a seta do sistema aparece (antes sumia no Windows)
        case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) { SetCursor(LoadCursorA(nullptr, MAKEINTRESOURCEA(32512))); return TRUE; } break;
#endif
        default: break;
    }
#ifdef _WIN32
    return CallWindowProcW(g_old, hwnd, msg, wp, lp);
#else
    (void)hwnd;
    return 0;
#endif
}

enum Kind { CHOICE = 0, FOLDER, MOD, INFO };
struct Opt {
    Kind kind = CHOICE;
    std::string key, en, pt;                          // chave do F3VB.ini e o rotulo nos dois idiomas
    std::vector<std::pair<std::string, std::string>> vals;   // valor gravado -> texto mostrado
    std::string def;                                  // valor padrao (o mesmo que o jogo usa sem a chave)
    bool restart = false;                             // so vale com a janela nova
};

bool pt() { std::string l = lower_ascii(A.cfg.get("Language", "en")); return l.rfind("pt", 0) == 0; }
std::string L(const char* en, const char* ptxt) { return pt() ? cp(ptxt) : std::string(en); }

std::string current(const Opt& o) {
    const auto it = A.cfg.values.find(o.key);
    return it == A.cfg.values.end() ? o.def : it->second;
}
int index_of(const Opt& o) {
    const std::string c = current(o);
    for (std::size_t i = 0; i < o.vals.size(); ++i) if (lower_ascii(o.vals[i].first) == lower_ascii(c)) return static_cast<int>(i);
    // numeros gravados com casas ("8.000"): o mais proximo
    char* e = nullptr;
    const double v = std::strtod(c.c_str(), &e);
    if (e && e != c.c_str()) {
        int best = 0; double bd = 1e30;
        for (std::size_t i = 0; i < o.vals.size(); ++i) {
            const double d = std::fabs(std::atof(o.vals[i].first.c_str()) - v);
            if (d < bd) { bd = d; best = static_cast<int>(i); }
        }
        return best;
    }
    return 0;
}

std::string self_path() {
#ifdef _WIN32
    wchar_t b[MAX_PATH * 2] = {0};
    GetModuleFileNameW(nullptr, b, MAX_PATH * 2);
    return narrow(b);
#else
    char b[4096] = {0};
    const ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
    return n > 0 ? std::string(b, static_cast<std::size_t>(n)) : std::string();
#endif
}
[[maybe_unused]] std::string sibling(const std::string& name) {
    const std::string s = self_path();
    const std::size_t p = s.find_last_of("/\\");
    return p == std::string::npos ? name : s.substr(0, p + 1) + name;
}
#if !defined(_WIN32) && !defined(__ANDROID__)
#endif

std::vector<std::string> mod_folders() {
    std::vector<std::string> out;
    const std::string root = path_join(A.exe, "mods");
    CreateDirectoryW(widen(root).c_str(), nullptr);              // a pasta aparece para a pessoa saber onde por os mods
    std::error_code ec;
    for (const auto& de : std::filesystem::directory_iterator(std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(root.data()), root.size())), ec)) {
        if (!de.is_directory(ec)) continue;
        const std::u8string u = de.path().filename().u8string();
        out.emplace_back(reinterpret_cast<const char*>(u.data()), u.size());
    }
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return lower_ascii(a) < lower_ascii(b); });
    return out;
}
std::vector<std::string> enabled_mods() {
    std::vector<std::string> v;
    const std::string s = A.cfg.get("Mods");
    std::size_t p = 0;
    while (p <= s.size()) {
        const std::size_t e = s.find(';', p);
        const std::string n = s.substr(p, e == std::string::npos ? std::string::npos : e - p);
        if (!n.empty()) v.push_back(n);
        if (e == std::string::npos) break;
        p = e + 1;
    }
    return v;
}
void set_mod(const std::string& name, bool on) {
    std::vector<std::string> v = enabled_mods();
    v.erase(std::remove(v.begin(), v.end(), name), v.end());
    if (on) v.push_back(name);
    std::string s;
    for (const std::string& n : v) s += (s.empty() ? "" : ";") + n;
    A.cfg.values["Mods"] = s;
}

std::vector<Opt> page(int tab) {
    std::vector<Opt> o;
    auto onoff = [](const char* key, const char* en, const char* ptx, const char* def) {
        Opt x; x.key = key; x.en = en; x.pt = ptx; x.def = def;
        x.vals = {{"1", L("On", "Ligado")}, {"0", L("Off", "Desligado")}};
        return x;
    };
    if (tab == 0) {
        Opt f; f.kind = FOLDER; f.key = "demo"; f.en = "Van Buren demo folder"; f.pt = "Pasta da demo do Van Buren"; o.push_back(f);
        Opt ftf; ftf.kind = FOLDER; ftf.key = "TacticsFolder"; ftf.en = "Fallout Tactics folder"; ftf.pt = "Pasta do Fallout Tactics"; o.push_back(ftf);   // v24
        Opt l; l.key = "Language"; l.en = "Language"; l.pt = "Idioma"; l.def = "en"; l.vals = {{"en", "English"}, {"pt", cp("Português (Brasil)")}}; o.push_back(l);
        o.push_back(onoff("StartupMovies", "Intro movies (Interplay, Black Isle)", "Vídeos de abertura (Interplay, Black Isle)", "1"));
#ifdef _WIN32
        Opt v; v.key = "VideoNative"; v.en = "Movie player"; v.pt = "Tocador dos vídeos"; v.def = "0";
        v.vals = {{"0", L("Bink (the demo's binkw32.dll)", "Bink (binkw32.dll da demo)")}, {"1", L("F3VB (.f3v, converted once)", "F3VB (.f3v, convertido uma vez)")}};
        o.push_back(v);
#endif
        o.push_back(onoff("CameraFollow", "Camera follows the player", "Câmera segue o jogador", "1"));
        o.push_back(onoff("Gamepad", "Game controller (gamepad)", "Controle (gamepad)", "1"));      // v23.1
        {   // v24: HUD completo, com lugar, sentido e tamanho
            Opt h; h.key = "PerfHud"; h.en = "Performance HUD"; h.pt = "HUD de desempenho"; h.def = "1"; h.vals = {{"0", L("Off", "Desligado")}, {"1", L("Simple", "Simples")}, {"2", L("Full (driver, CPU, RAM, heat...)", "Completo (driver, CPU, RAM, calor...)")}}; o.push_back(h);
            Opt q; q.key = "PerfHudPos"; q.en = "HUD position"; q.pt = "Lugar do HUD"; q.def = "tr"; q.vals = {{"tr", L("Top right", "Em cima, direita")}, {"tl", L("Top left", "Em cima, esquerda")}, {"br", L("Bottom right", "Embaixo, direita")}, {"bl", L("Bottom left", "Embaixo, esquerda")}}; o.push_back(q);
            Opt u; u.key = "PerfHudLayout"; u.en = "HUD layout"; u.pt = "Sentido do HUD"; u.def = "vertical"; u.vals = {{"vertical", L("Vertical (lines)", "Vertical (linhas)")}, {"horizontal", L("Horizontal (one line)", "Horizontal (uma linha)")}}; o.push_back(u);
            Opt z; z.key = "PerfHudSize"; z.en = "HUD size"; z.pt = "Tamanho do HUD"; z.def = "100"; for (const char* t : {"70", "85", "100", "125", "150", "200"}) z.vals.push_back({t, std::string(t) + "%"}); o.push_back(z);
        }
        {
            Opt cs; cs.key = "GamepadCursorSpeed"; cs.en = "Controller cursor speed"; cs.pt = "Velocidade do cursor no controle"; cs.def = "1";
            cs.vals = {{"0.5", L("Slow", "Lento")}, {"1", L("Normal", "Normal")}, {"1.5", L("Fast", "Rápido")}, {"2", L("Very fast", "Muito rápido")}};
            o.push_back(cs);
        }
        o.push_back(onoff("TouchControls", "On-screen touch buttons", "Botões de toque na tela",
#ifdef __ANDROID__
                          "1"
#else
                          "0"
#endif
                          ));
        {   // v24: alavanca e teclas de PC desenhadas na tela
            Opt vk; vk.key = "VirtualKeys"; vk.en = "Virtual stick and PC keys (touch)"; vk.pt = "Alavanca e teclas de PC virtuais (toque)"; vk.def = "1"; vk.vals = {{"0", L("Off", "Desligadas")}, {"1", L("Stick + main keys", "Alavanca + teclas principais")}, {"2", L("Full keyboard", "Teclado inteiro")}}; o.push_back(vk);
            Opt vz; vz.key = "VirtualKeysSize"; vz.en = "Virtual keys size"; vz.pt = "Tamanho das teclas virtuais"; vz.def = "100"; for (const char* t : {"75", "90", "100", "115", "130", "150"}) vz.vals.push_back({t, std::string(t) + "%"}); o.push_back(vz);
            Opt vo; vo.key = "VirtualKeysOpacity"; vo.en = "Virtual keys opacity"; vo.pt = "Opacidade das teclas virtuais"; vo.def = "55"; for (const char* t : {"25", "40", "55", "70", "85", "100"}) vo.vals.push_back({t, std::string(t) + "%"}); o.push_back(vo);
            Opt vs; vs.key = "VirtualKeysSwap"; vs.en = "Virtual stick side"; vs.pt = "Lado da alavanca"; vs.def = "0"; vs.vals = {{"0", L("Left", "Esquerda")}, {"1", L("Right", "Direita")}}; o.push_back(vs);
        }
    } else if (tab == 1) {
#ifndef __ANDROID__
        Opt fs; fs.key = "Fullscreen"; fs.en = "Display"; fs.pt = "Tela"; fs.def = "0"; fs.vals = {{"0", L("Window", "Janela")}, {"1", L("Fullscreen", "Tela cheia")}}; o.push_back(fs);
        Opt ws; ws.key = "WindowSize"; ws.en = "Window size"; ws.pt = "Tamanho da janela"; ws.restart = true;
        for (const char* s : {"1280x800", "1366x768", "1440x900", "1600x900", "1680x1050", "1920x1080", "2560x1440"}) ws.vals.push_back({s, s});
        o.push_back(ws);
#endif
        Opt api; api.key = "Renderer"; api.en = "Graphics API"; api.pt = "API gráfica"; api.restart = true;
        // v23.1: uma API por vez, escolhida aqui (um binario so). v23.6: sem OpenGL. Windows: Vulkan (padrao) ou Direct3D 12; Linux e
        // Android: so Vulkan. Se a placa nao abrir a escolhida no Windows, o jogo tenta a outra (e diz no log).
        api.def = gfx::api_key(default_api());
#if defined(_WIN32)
        api.vals = {{"vulkan", "Vulkan"}, {"d3d12", "Direct3D 12"}};
#else
        api.vals = {{"vulkan", "Vulkan"}};
#endif
        o.push_back(api);
        {   // v24: perfis e resolucao da cena
            Opt gp; gp.key = "GraphicsProfile"; gp.en = "Graphics profile"; gp.pt = "Perfil de gráfico"; gp.def = guess_profile(); gp.vals = {{"weak", L("Weak device (fastest)", "Aparelho fraco (mais rápido)")}, {"mobile", L("Phone", "Celular")}, {"pc", "PC"}, {"custom", L("Custom", "Personalizado")}}; o.push_back(gp);
            Opt rs; rs.key = "RenderScale"; rs.en = "3D resolution"; rs.pt = "Resolução do 3D"; rs.def = "100";
            for (int v : {50, 60, 67, 75, 85, 100}) { char t[64]; std::snprintf(t, sizeof t, "%d%%  (%dx%d)", v, A.w * v / 100, A.h * v / 100); rs.vals.push_back({std::to_string(v), t}); }
            o.push_back(rs);
            o.push_back(onoff("Culling", "Skip what the camera can't see", "Pular o que a câmera não vê", "1"));
            o.push_back(onoff("LOD", "Less detail on small, far characters", "Menos detalhe nos personagens pequenos e longe", "1"));      // v24.1
            o.push_back(onoff("GpuSkinning", "Animate characters on the graphics card", "Animar os personagens na placa de vídeo", "1"));
            o.push_back(onoff("TextureCache", "Keep compressed textures on disk (faster loading)", "Guardar as texturas comprimidas no disco (abre mais rápido)", "1"));
        }
        Opt ms; ms.key = "MSAA"; ms.en = "Anti-aliasing (MSAA)"; ms.pt = "Antisserrilhado (MSAA)"; ms.def = "8"; ms.restart = true;
        ms.vals = {{"0", L("Off", "Desligado")}};
        for (int v = 2; v <= std::max(2, gfx::max_msaa()); v *= 2) ms.vals.push_back({std::to_string(v), std::to_string(v) + "x"});   // v24: so o que a placa aceita
        o.push_back(ms);
        o.push_back(onoff("VSync", "Vertical sync (VSync)", "Sincronia vertical (VSync)", "1"));
        Opt an; an.key = "Anisotropy"; an.en = "Anisotropic filtering"; an.pt = "Filtro anisotrópico"; an.def = "16";
        an.vals = {{"1", L("Off", "Desligado")}, {"2", "2x"}, {"4", "4x"}, {"8", "8x"}, {"16", "16x"}};
        o.push_back(an);
        {   // v23.3: compressao das texturas do mundo (PC: BCn; Android: ASTC 4x4). Vale no proximo mapa carregado.
            Opt tc; tc.key = "TextureCompression"; tc.en = "Texture compression"; tc.pt = "Compressão de texturas"; tc.def = "auto";
#if defined(__ANDROID__)
            tc.vals = {{"auto", L("ASTC 4x4 (always on Android)", "ASTC 4x4 (sempre no Android)")}};   // v23.6: pedido do autor: ASTC em todas as GPUs, sem trocar
#else
            tc.vals = {{"auto", L("On (BC1/BC3)", "Ligada (BC1/BC3)")}, {"off", L("Off (RGBA8)", "Desligada (RGBA8)")}};
#endif
            o.push_back(tc);
        }
        {   // v23.1: luz de verdade (PBR + sombras em tempo real) ou o lightmap original
            Opt li; li.key = "Lighting"; li.en = "Lighting"; li.pt = "Iluminação"; li.def = "realtime";
            li.vals = {{"realtime", L("Real-time (PBR + shadows)", "Tempo real (PBR + sombras)")}, {"original", L("Original (pre-rendered)", "Original (pré-renderizada)")}};
            o.push_back(li);
            Opt cs; cs.key = "CameraStyle"; cs.en = "Camera"; cs.pt = "Câmera"; cs.def = "original";
            cs.vals = {{"original", L("Original (demo)", "Original (da demo)")}, {"f3vb", L("F3VB (closer)", "F3VB (mais perto)")}};
            o.push_back(cs);
            Opt dk; dk.key = "Darkness"; dk.en = "Darkness"; dk.pt = "Escuridão"; dk.def = "original";
            dk.vals = {{"original", L("Original (dark)", "Original (escura)")}, {"medium", L("Medium", "Média")}, {"light", L("Light", "Clara")}, {"off", L("Off", "Desligada")}};
            o.push_back(dk);
            Opt sh; sh.key = "Shadows"; sh.en = "Shadow quality"; sh.pt = "Qualidade das sombras"; sh.def = "2048";
            sh.vals = {{"0", L("Off", "Desligadas")}, {"1024", L("Low", "Baixa")}, {"2048", L("Medium", "Média")}, {"4096", L("High", "Alta")}};
            o.push_back(sh);
        }
        o.push_back(onoff("Effects", "Map effects (fire, smoke, sparks)", "Efeitos do mapa (fogo, fumaça, faíscas)", "1"));
        { Opt w; w.key = "Weather"; w.en = "Weather (demo effects that no map uses)"; w.pt = "Clima (efeitos da demo que nenhum mapa usa)"; w.def = "none"; w.vals = {{"none", L("None (as the demo)", "Nenhum (como a demo)")}, {"rain", L("Rain", "Chuva")}, {"storm", L("Heavy rain and wind", "Temporal com vento")}, {"acid", L("Acid rain", "Chuva \u00e1cida")}, {"snow", L("Snow", "Neve")}}; o.push_back(w); }      // v24.3
        o.push_back(onoff("Selection", "Selection highlight (cyan glow + rings)", "Destaque da seleção (brilho ciano + anéis)", "1"));
        o.push_back(onoff("FogOfWar", "Fog of war", "Névoa de guerra", "1"));
        o.push_back(onoff("VulkanValidation", "Vulkan validation layer (for bug reports)", "Camada de validação do Vulkan (para relatar erros)", "0"));   // v24
        Opt rg; rg.key = "Ragdoll"; rg.en = "Deaths"; rg.pt = "Mortes"; rg.def = "0";
        rg.vals = {{"0", L("Original animation", "Animação original")}, {"1", L("Physics ragdoll", "Boneco de física (ragdoll)")}};
        o.push_back(rg);
    } else if (tab == 2) {
        for (const auto& [k, en, ptx, def] : {std::tuple<const char*, const char*, const char*, const char*>{"MasterVolume", "Master volume", "Volume geral", "1"},
                                               {"MusicVolume", "Music", "Música", "0.6"}, {"SfxVolume", "Sound effects", "Efeitos sonoros", "1"},
                                               {"AmbientVolume", "Ambience", "Ambiente", "0.7"}}) {
            Opt v; v.key = k; v.en = en; v.pt = ptx; v.def = def;
            for (int i = 0; i <= 10; ++i) { char b[8]; std::snprintf(b, sizeof b, "%.1f", i / 10.0); v.vals.push_back({b, std::to_string(i * 10) + "%"}); }
            o.push_back(v);
        }
        o.push_back(onoff("Sound", "Sound", "Som", "1"));
    } else {
        for (const std::string& m : mod_folders()) { Opt x; x.kind = MOD; x.key = m; x.en = m; x.pt = m; o.push_back(x); }
    }
    return o;
}

void set_value(const Opt& o, const std::string& v) {
    if (o.key == "WindowSize") {
        const std::size_t x = v.find('x');
        if (x != std::string::npos) { A.cfg.values["WindowWidth"] = v.substr(0, x); A.cfg.values["WindowHeight"] = v.substr(x + 1); }
        A.cfg.values["WindowSize"] = v;
    } else if (o.key == "GraphicsProfile") { if (!set_profile(v)) A.cfg.values["GraphicsProfile"] = "custom"; apply_quality(); }   // v24
    else {
        A.cfg.values[o.key] = v;
        for (const char* k : kProfKeys) if (o.key == k) A.cfg.values["GraphicsProfile"] = "custom";
        if (o.key == "RenderScale" || o.key == "Culling" || o.key == "LOD" || o.key == "GpuSkinning") apply_quality();
    }
    LOGF("pre-configuracao: %s = %s", o.key.c_str(), v.c_str());
}

void save_shot(const std::string& path) {
    std::vector<std::uint8_t> px(static_cast<std::size_t>(A.w) * A.h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, A.w, A.h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    write_bmp24(path, A.w, A.h, px);
}
}  // namespace launcher

#include "ft/ft_glue.inl"   // v24: Fallout Tactics

// So aplica os mods ligados (F3VB.ini Mods=a;b, na ordem: o ultimo ganha) por cima da demo ja aberta.
void apply_mods() {
    for (const std::string& m : launcher::enabled_mods()) {
        const std::string dir = path_join(path_join(A.exe, "mods"), m);
        if (!dir_exists(dir)) { LOGF("mod %s: pasta %s nao existe (desligado)", m.c_str(), dir.c_str()); continue; }
        const std::size_t n = A.vfs.add_mod(dir, m);
        LOGF("mod %s: %zu arquivo(s) por cima da demo (%s)", m.c_str(), n, dir.c_str());
    }
}

// Tamanho guardado em WindowWidth/WindowHeight -> valor da opcao "WindowSize"
void sync_window_size_key() {
    const int w = static_cast<int>(setting("WindowWidth", 1280.f)), h = static_cast<int>(setting("WindowHeight", 800.f));
    A.cfg.values["WindowSize"] = std::to_string(w) + "x" + std::to_string(h);
}

// Devolve 1 = START (seguir), 0 = QUIT, 2 = reiniciar (mudou o que precisa de janela nova).
int run_launcher() {
    using namespace launcher;
    {   // fontes do sistema (a demo pode nem estar escolhida ainda)
        std::size_t ns = 0;
#ifdef _WIN32
        const std::string win = env_utf8("WINDIR").empty() ? std::string("C:\\Windows") : env_utf8("WINDIR");
        ns += A.ui.add_system_fonts(path_join(win, "Fonts"));
#else
        for (const char* d : {"/usr/share/fonts/truetype/msttcorefonts", "/usr/share/fonts/TTF", "/usr/share/fonts/truetype/liberation",
                              "/usr/share/fonts/truetype/liberation2", "/usr/share/fonts/liberation", "/usr/share/fonts/truetype/dejavu", "/system/fonts"})
            ns += A.ui.add_system_fonts(d);
#endif
        ns += A.ui.add_system_fonts(path_join(A.exe, "fonts"));
        // sem nenhuma fonte do sistema (ex.: wine sem fontes) as da propria demo servem (sem fonte nenhuma a tela nao desenharia)
        if (!ns && !A.demo_dir.empty()) ns += A.ui.add_font_dir(path_join(A.demo_dir, "Fonts"));
        LOGF("pre-configuracao: aberta (%zu fontes)", ns);
    }
    sync_window_size_key();
    // para saber se precisa reiniciar: o valor EFETIVO (com o padrao do jogo quando a chave nao existe)
    auto effective = [](const std::string& k) -> std::string {
        if (k == "MSAA") return std::to_string(static_cast<int>(setting("MSAA", 8.f)));
        if (k == "Renderer") return std::string(gfx::api_key(requested_api()));
        const auto it = A.cfg.values.find(k);
        return it == A.cfg.values.end() ? std::string() : std::to_string(static_cast<int>(std::atof(it->second.c_str())));
    };
    std::map<std::string, std::string> start_vals;
    for (const char* k : {"MSAA", "WindowWidth", "WindowHeight", "Renderer", "VulkanValidation", "Depth16"}) start_vals[k] = effective(k);
#ifdef _WIN32
    g_old = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(A.hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(proc)));
#endif
    g_in = Input{};
#if defined(__ANDROID__)
    const float k = 1.7f;
#else
    const float k = A.touch ? 1.5f : 1.f;
#endif
    int tab = 0, sel = 0, result = -1, opts_tab = -1;
    // v23.4: foco do teclado/controle: 0 = abas, 1 = linhas, 2 = botoes de baixo (fbtn: 0 START, 1 DEFAULTS, 2 Show at startup, 3 QUIT).
    // Antes, Esc saia do jogo, Enter jogava e Direita/Espaco na 1a linha (pasta da demo) abria o seletor de pasta sem querer.
    int fa = 1, fbtn = 0;
    PadState pad_prev;
#ifndef __ANDROID__
    f3v_posix_cursor(true);
#endif
    bool opts_dirty = true;
    std::vector<Opt> opts;
    float scroll = 0, scroll0 = 0;
    std::string status = g_launcher_status; g_launcher_status.clear();
    const std::string shot = env_utf8("F3VB_LAUNCHER_SHOT");     // teste: grava a tela de cada aba e segue (START)
    int shot_frame = 0;
    const std::uint8_t white[4] = {235, 235, 235, 255}, grey[4] = {160, 160, 160, 255}, gold[4] = {255, 210, 110, 255}, green[4] = {140, 230, 140, 255},
                       red[4] = {255, 150, 130, 255}, dark[4] = {30, 24, 12, 255};
    LARGE_INTEGER fq, last; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&last);
    struct Btn { std::string label; float x0, y0, x1, y1; int id; bool hot; };
    while (result < 0) {
        g_in.down = g_in.up = false; g_in.wheel = 0; g_in.key = 0;
#ifdef _WIN32
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) g_in.quit = true;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        { RECT cr; GetClientRect(A.hwnd, &cr); if (cr.right > 0 && cr.bottom > 0) { A.w = cr.right; A.h = cr.bottom; } }
#else
        if (!f3v_posix::pump_events(proc)) g_in.quit = true;
        { int w = 0, h = 0; f3v_posix::client_size(w, h); if (w > 0 && h > 0) { A.w = w; A.h = h; } }
#endif
        if (g_in.quit) { result = 0; break; }
        if (opts_dirty || opts_tab != tab) { opts = page(tab); opts_tab = tab; opts_dirty = false; }   // a lista de mods le o disco: so quando muda
        A.gl->begin(A.w, A.h);
        float Lx = 0, T = 0, R = 1024, B = 768;
        A.gl->to_virtual(0, 0, Lx, T); A.gl->to_virtual(A.w, A.h, R, B);
        const float m = 18.f * k, cw = std::min(R - Lx - 2.f * m, 900.f * k);
        const float x0 = Lx + (R - Lx - cw) * 0.5f, x1 = x0 + cw;
        const float f_title = 26.f * k, f_text = 14.f * k, f_row = 16.f * k, f_btn = 16.f * k;
        const float row_h = 32.f * k, btn_h = 32.f * k;
        float y = T + m * 0.6f;
        const float y_title = y; y += f_title + 4.f * k;
        const float y_help = y; y += f_text + 10.f * k;
        // abas
        const char* tabs_en[4] = {"GAME", "GRAPHICS", "AUDIO", "MODS"};
        const char* tabs_pt[4] = {"JOGO", "GRÁFICOS", "SOM", "MODS"};
        std::vector<Btn> btn;
        {
            const float tw = (cw - 3.f * 6.f * k) / 4.f;
            for (int i = 0; i < 4; ++i) btn.push_back({L(tabs_en[i], tabs_pt[i]), x0 + static_cast<float>(i) * (tw + 6.f * k), y, x0 + static_cast<float>(i) * (tw + 6.f * k) + tw, y + btn_h, 100 + i, i == tab});
            y += btn_h + 10.f * k;
        }
        // rodape (de baixo para cima)
        const float y_foot = B - m * 0.6f - btn_h;
        {
            const std::string l_ft = L("PLAY FALLOUT TACTICS", "JOGAR FALLOUT TACTICS"), l_start = L("PLAY VAN BUREN", "JOGAR VAN BUREN"), l_quit = L("QUIT", "SAIR"), l_def = L("DEFAULTS", "PADRÃO");
            const std::string l_show = std::string(setting("ShowLauncher", 1.f) > 0.5f ? "[x] " : "[  ] ") + L("Show at startup", "Mostrar ao abrir");
            float bx = x0;
            for (const auto& [lab, id] : {std::pair<std::string, int>{l_ft, 5}, {l_start, 1}, {l_def, 3}, {l_show, 4}, {l_quit, 2}}) {
                const float w = A.gl->text_width("Arial", f_btn, lab) + 30.f * k;
                if (id == 2) { btn.push_back({lab, x1 - w, y_foot, x1, y_foot + btn_h, id, false}); continue; }
                btn.push_back({lab, bx, y_foot, bx + w, y_foot + btn_h, id, id == 1 || id == 5});
                bx += w + 8.f * k;
            }
        }
        const float y_note = y_foot - f_text - 8.f * k;
        const float list_y0 = y, list_y1 = y_note - 6.f * k;
        const int vis = std::max(1, static_cast<int>((list_y1 - list_y0) / row_h));
        const int n = static_cast<int>(opts.size());
        // entrada
        float vx = -1, vy = -1;
        if (g_in.x >= 0) A.gl->to_virtual(g_in.x, g_in.y, vx, vy);
        float vx0 = 0, vy0 = 0; A.gl->to_virtual(g_in.x0, g_in.y0, vx0, vy0);
        const float slop = (B - T) * 0.03f;
        if (g_in.down) scroll0 = scroll;
        if (g_in.held && std::fabs(vy - vy0) > slop && vy0 >= list_y0 && vy0 < list_y1) { g_in.dragged = true; scroll = scroll0 - (vy - vy0) / row_h; }
        int action = 0, click_row = -1, dir = 0;
        const float val_x0 = x0 + cw * 0.52f;
        if (g_in.up && !g_in.dragged && std::fabs(vy - vy0) <= slop && std::fabs(vx - vx0) <= slop * 2.f) {
            for (const Btn& b : btn) if (vx0 >= b.x0 && vx0 < b.x1 && vy0 >= b.y0 && vy0 < b.y1) action = b.id;
            if (!action && vy0 >= list_y0 && vy0 < list_y1 && vx0 >= x0 && vx0 < x1) {
                const int i = static_cast<int>(scroll) + static_cast<int>((vy0 - list_y0) / row_h);
                if (i >= 0 && i < n) { click_row = i; sel = i; dir = vx0 < val_x0 + (x1 - val_x0) * 0.3f && vx0 >= val_x0 ? -1 : 1; }
            }
        }
        scroll -= g_in.wheel * 2.f;
        {   // controle: direcional/stick = setas, A = Enter, B = Esc, LB/RB = abas
            PadState ps; pad_poll(ps);
            if (ps.connected && !g_in.key) {
                const std::uint32_t nw = ps.buttons & ~pad_prev.buttons;
                const bool sy = ps.ly > 0.6f && pad_prev.ly <= 0.6f, sdn = ps.ly < -0.6f && pad_prev.ly >= -0.6f;
                const bool sl = ps.lx < -0.6f && pad_prev.lx >= -0.6f, sr = ps.lx > 0.6f && pad_prev.lx <= 0.6f;
                if ((nw & PAD_UP) || sy) g_in.key = VK_UP; else if ((nw & PAD_DOWN) || sdn) g_in.key = VK_DOWN;
                else if ((nw & PAD_LEFT) || sl) g_in.key = VK_LEFT; else if ((nw & PAD_RIGHT) || sr) g_in.key = VK_RIGHT;
                else if (nw & PAD_A) g_in.key = VK_RETURN; else if (nw & PAD_B) g_in.key = VK_ESCAPE;
                else if (nw & PAD_START) { fa = 2; fbtn = 0; g_in.key = VK_RETURN; }
                else if (nw & PAD_RB) g_in.key = VK_TAB; else if (nw & PAD_LB) g_in.key = 0x7001;   // aba anterior
            }
            pad_prev = ps;
        }
        if (g_in.down) fa = 1;                                           // mexeu no mouse: o foco volta para as linhas
        static const int kFootIds[5] = {5, 1, 3, 4, 2};
        const bool can_change = sel >= 0 && sel < n && (opts[static_cast<std::size_t>(sel)].kind == CHOICE || opts[static_cast<std::size_t>(sel)].kind == MOD);
        switch (g_in.key) {
            case VK_ESCAPE: if (fa == 2 && fbtn == 4) action = 2; else { fa = 2; fbtn = 4; } break;   // 1a vez: foco no QUIT; 2a: sai
            case VK_TAB: action = 100 + (tab + 1) % 4; break;
            case 0x7001: action = 100 + (tab + 3) % 4; break;
            case VK_UP:
                if (fa == 1) { if (sel <= 0) fa = 0; else --sel; }
                else if (fa == 2) { if (n > 0) { fa = 1; sel = std::min(sel, n - 1); } else fa = 0; }
                break;
            case VK_DOWN:
                if (fa == 0) { if (n > 0) { fa = 1; sel = 0; } else fa = 2; }
                else if (fa == 1) { if (sel >= n - 1) fa = 2; else ++sel; }
                break;
            case VK_LEFT: case VK_RIGHT: {
                const int d = g_in.key == VK_LEFT ? -1 : 1;
                if (fa == 0) action = 100 + (tab + 4 + d) % 4;
                else if (fa == 2) fbtn = std::clamp(fbtn + d, 0, 4);
                else if (can_change) { click_row = sel; dir = d; }          // a pasta da demo so abre com Enter
                break;
            }
            case VK_RETURN: case VK_SPACE:
                if (fa == 0) { if (n > 0) { fa = 1; sel = 0; } }
                else if (fa == 2) action = kFootIds[fbtn];
                else if (sel >= 0 && sel < n) { click_row = sel; dir = 1; }
                break;
            default: break;
        }
        if (sel >= 0 && n > 0) {                                     // a linha escolhida pelo teclado fica visivel
            if (sel < static_cast<int>(scroll)) scroll = static_cast<float>(sel);
            if (sel >= static_cast<int>(scroll) + vis) scroll = static_cast<float>(sel - vis + 1);
        }
        scroll = std::clamp(scroll, 0.f, std::max(0.f, static_cast<float>(n - vis)));
        if (click_row >= 0 && click_row < n) {
            opts_dirty = true;                                       // idioma muda os rotulos
            const Opt o = opts[static_cast<std::size_t>(click_row)];
            if (o.kind == CHOICE && !o.vals.empty()) {
                const int cnt = static_cast<int>(o.vals.size());
                const int i = (index_of(o) + dir + cnt) % cnt;
                set_value(o, o.vals[static_cast<std::size_t>(i)].first);
                if (o.key == "Sound") A.audio.set_muted(o.vals[static_cast<std::size_t>(i)].first == "0");
                save_settings();
                status.clear();
            } else if (o.kind == MOD) {
                const auto en = enabled_mods();
                const bool on = std::find(en.begin(), en.end(), o.key) != en.end();
                set_mod(o.key, !on);
                save_settings();
                LOGF("pre-configuracao: mod %s %s", o.key.c_str(), on ? "desligado" : "ligado");
            } else if (o.kind == FOLDER && o.key == "TacticsFolder") {           // v24
                A.gl->end();
                std::string e;
                if (!pick_tactics_folder(e) && !e.empty()) status = cp(e); else status.clear();
                g_in = Input{};
                continue;
            } else if (o.kind == FOLDER) {
#ifdef _WIN32
                const std::string pick = pick_folder(A.hwnd, widen(tr("F3VB: escolha a pasta da demo do Van Buren (a que tem F3.exe, resource.rht e a pasta data)")).c_str(), A.cfg.get("demo"));
                if (!pick.empty()) {
                    std::string err;
                    if (A.vfs.open_demo(pick, err)) { A.demo_dir = pick; A.cfg.values["demo"] = pick; save_settings(); status.clear(); LOGF("pre-configuracao: demo = %s", pick.c_str()); }
                    else status = L("This is not the Van Buren demo folder: ", "Esta pasta não é a demo do Van Buren: ") + err;
                }
#else
                A.gl->end();
                if (run_folder_picker()) status.clear();
                g_in = Input{};
                continue;
#endif
            }
        }
        switch (action) {
            case 1:
                if (!A.vfs.is_open()) { status = L("Choose the Van Buren demo folder first (GAME tab).", "Escolha antes a pasta da demo do Van Buren (aba JOGO)."); tab = 0; break; }
                result = 1;
                break;
            case 5: result = 3; break;                               // v24.1: Fallout Tactics (nao precisa da demo)
            case 2: result = 0; break;
            case 3:
                opts_dirty = true;
                for (const char* key : {"Language", "StartupMovies", "VideoNative", "CameraFollow", "TouchControls", "Fullscreen", "WindowWidth", "WindowHeight", "WindowSize",
                                        "Renderer", "MSAA", "VSync", "Anisotropy", "TextureCompression", "Effects", "Selection", "FogOfWar", "Ragdoll", "MasterVolume", "MusicVolume",
                                        "SfxVolume", "AmbientVolume", "Sound", "RenderScale", "Lighting", "Shadows", "Culling", "LOD", "GpuSkinning", "TextureCache", "Depth16", "GraphicsProfile", "PresentMode", "PreRotation", "VulkanValidation", "PerfHud", "PerfHudPos", "PerfHudLayout", "PerfHudSize",
                                        "PerfHudMargin", "VirtualKeys", "VirtualKeysSize", "VirtualKeysOpacity", "VirtualKeysSwap"}) A.cfg.values.erase(key);
#ifdef __ANDROID__
                set_profile(guess_profile());                       // v24
#endif
#ifdef __ANDROID__
                A.cfg.values["TouchControls"] = "1";                // no Android os botoes de toque sao o padrao
#endif
                sync_window_size_key();
                save_settings();
                status = L("Default settings restored.", "Configurações padrão de volta.");
                LOGF("pre-configuracao: padroes");
                break;
            case 4: A.cfg.values["ShowLauncher"] = setting("ShowLauncher", 1.f) > 0.5f ? "0" : "1"; save_settings(); break;
            case 100: case 101: case 102: case 103: tab = action - 100; sel = 0; scroll = 0; break;
            default: break;
        }
        if (result >= 0) { A.gl->end(); break; }
        // desenho
        glViewport(0, 0, A.w, A.h);
        glClearColor(0.045f, 0.04f, 0.035f, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        A.gl->text("Arial", f_title, x0, y_title, std::string(kVersion) + L(" - Setup", " - Configuração"), gold, 0);
        A.gl->text("Arial", f_text, x0, y_help, L("Settings are saved automatically. Click a value, or use the arrows (Up/Down move, Left/Right change, Enter select, Tab next page, Esc quit).",
                                                    "As configurações são gravadas na hora. Clique num valor, ou use as setas (Cima/Baixo mudam de linha, Esquerda/Direita mudam o valor, Enter escolhe, Tab troca a aba, Esc sai)."), grey, 0);
        A.gl->rect(x0 - 4, list_y0 - 4, x1 + 4, list_y1 + 4, 0.08f, 0.075f, 0.065f, 1.f);
        bool any_restart = false;
        const int first = static_cast<int>(scroll);
        for (int r = 0; r < vis; ++r) {
            const int i = first + r;
            if (i >= n) break;
            const Opt& o = opts[static_cast<std::size_t>(i)];
            const float ry = list_y0 + static_cast<float>(r) * row_h, ty = ry + (row_h - f_row) * 0.45f;
            if (i == sel && fa == 1) { A.gl->rect(x0 - 3, ry - 1, x1 + 3, ry + row_h + 1, 0.85f, 0.70f, 0.35f, 1.f); A.gl->rect(x0, ry + 1, x1, ry + row_h - 1, 0.26f, 0.20f, 0.09f, 1.f); }
            else if (i == sel) A.gl->rect(x0, ry, x1, ry + row_h, 0.20f, 0.16f, 0.08f, 1.f);
            else if (r % 2) A.gl->rect(x0, ry, x1, ry + row_h, 0.11f, 0.10f, 0.09f, 1.f);
            std::string label = pt() ? cp(o.pt) : o.en;
            if (o.restart) {
                const bool ws = o.key == "WindowSize";
                const std::string now = effective(ws ? "WindowWidth" : o.key) + (ws ? "x" + effective("WindowHeight") : "");
                const std::string was = start_vals[ws ? "WindowWidth" : o.key] + (ws ? "x" + start_vals["WindowHeight"] : "");
                if (now != was) { label += " *"; any_restart = true; }
            }
            A.gl->text("Arial", f_row, x0 + 12.f * k, ty, label, white, 0);
            std::string val;
            const std::uint8_t* vc = gold;
            if (o.kind == FOLDER) {
                val = A.vfs.is_open() && !A.demo_dir.empty() ? A.demo_dir : L("(not chosen)", "(não escolhida)");
                vc = A.vfs.is_open() ? green : red;
                if (o.key == "TacticsFolder") {                          // v24: vazia = procura sozinho ao abrir
                    static std::string last_v; static bool last_ok = false;
                    const std::string c = A.cfg.get("TacticsFolder");
                    if (c != last_v) { last_v = c; last_ok = !ft::Files::find_core(c).empty(); }
                    val = c.empty() ? L("(automatic)", "(automática)") : c; vc = c.empty() ? grey : last_ok ? green : red;
                }
                const float maxw = x1 - val_x0 - 120.f * k;
                while (val.size() > 8 && A.gl->text_width("Arial", f_row, val) > maxw) val = "..." + val.substr(4);
                A.gl->text("Arial", f_row, val_x0, ty, val, vc, 0);
                const std::string ch = L("CHANGE", "MUDAR");
                const float bw = A.gl->text_width("Arial", f_row, ch) + 20.f * k;
                A.gl->rect(x1 - bw - 6.f * k, ry + 3.f * k, x1 - 6.f * k, ry + row_h - 3.f * k, 0.35f, 0.28f, 0.12f, 1.f);
                A.gl->text("Arial", f_row, x1 - 6.f * k - bw * 0.5f, ty, ch, white, 1);
                continue;
            }
            if (o.kind == MOD) {
                const auto en = enabled_mods();
                const bool on = std::find(en.begin(), en.end(), o.key) != en.end();
                val = on ? L("On", "Ligado") : L("Off", "Desligado");
                vc = on ? green : grey;
            } else if (!o.vals.empty()) val = o.vals[static_cast<std::size_t>(index_of(o))].second;
            const float vmid = (val_x0 + x1) * 0.5f;
            if (o.kind != INFO) {
                A.gl->text("Arial", f_row, val_x0 + 8.f * k, ty, "<", grey, 0);
                A.gl->text("Arial", f_row, x1 - 16.f * k, ty, ">", grey, 0);
            } else vc = grey;
            A.gl->text("Arial", f_row, vmid, ty, val, vc, 1);
        }
        if (n == 0 && tab == 3) {
            A.gl->text("Arial", f_row, x0 + 12.f * k, list_y0 + 10.f * k, L("No mods installed.", "Nenhum mod instalado."), grey, 0);
            A.gl->text("Arial", f_text, x0 + 12.f * k, list_y0 + 14.f * k + f_row, L("Put each mod in its own folder inside:", "Ponha cada mod numa pasta dentro de:"), grey, 0);
            A.gl->text("Arial", f_text, x0 + 12.f * k, list_y0 + 18.f * k + f_row + f_text, path_join(A.exe, "mods"), gold, 0);
            A.gl->text("Arial", f_text, x0 + 12.f * k, list_y0 + 22.f * k + f_row + 2.f * f_text,
                       L("Loose files named like the demo's resources (f3_logo.tga, Mainmenu.int, MA1_A1.wav...) replace them.",
                         "Arquivos soltos com o nome dos recursos da demo (f3_logo.tga, Mainmenu.int, MA1_A1.wav...) substituem os originais."), grey, 0);
        } else if (tab == 3) {
            A.gl->text("Arial", f_text, x0, y_note - f_text - 4.f * k, L("Mods folder: ", "Pasta dos mods: ") + path_join(A.exe, "mods") +
                       L("  (the last one turned on wins)", "  (o último ligado ganha)"), grey, 0);
        }
        if (n > vis) {
            const float h = list_y1 - list_y0, t0 = list_y0 + h * scroll / static_cast<float>(n), t1 = t0 + h * static_cast<float>(vis) / static_cast<float>(n);
            A.gl->rect(x1 + 6.f, list_y0, x1 + 6.f + 6.f * k, list_y1, 0.15f, 0.15f, 0.16f, 1.f);
            A.gl->rect(x1 + 6.f, t0, x1 + 6.f + 6.f * k, t1, 0.6f, 0.5f, 0.25f, 1.f);
        }
        if (!status.empty()) A.gl->text("Arial", f_text, x0, y_note, status, red, 0);
        else if (any_restart) A.gl->text("Arial", f_text, x0, y_note,
#ifdef __ANDROID__
                                         L("* applies the next time the app is opened", "* vale na próxima vez que o app abrir"),
#else
                                         L("* applies with a quick automatic restart when you press PLAY", "* vale com um reinício automático rápido ao apertar JOGAR"),
#endif
                                         gold, 0);
        for (const Btn& b : btn) {
            // v23.4: o que tem o foco do teclado/controle ganha uma borda clara grossa
            const bool focus = (fa == 0 && b.id == 100 + tab) || (fa == 2 && b.id == kFootIds[fbtn]);
            if (focus) A.gl->rect(b.x0 - 5, b.y0 - 5, b.x1 + 5, b.y1 + 5, 1.f, 0.86f, 0.45f, 1.f);
            A.gl->rect(b.x0 - 2, b.y0 - 2, b.x1 + 2, b.y1 + 2, 0.55f, 0.45f, 0.2f, 1.f);
            A.gl->rect(b.x0, b.y0, b.x1, b.y1, b.hot ? 0.62f : 0.10f, b.hot ? 0.48f : 0.09f, b.hot ? 0.18f : 0.08f, 1.f);
            A.gl->text("Arial", f_btn, (b.x0 + b.x1) * 0.5f, b.y0 + (btn_h - f_btn) * 0.45f, b.label, b.hot ? dark : white, 1);
        }
        A.gl->end();
        if (!shot.empty() && ++shot_frame >= 3) {                     // teste: uma foto por aba
            save_shot(shot + "_" + std::to_string(tab) + ".bmp");
            shot_frame = 0;
            if (tab < 3) ++tab; else result = 1;
        }
        gfx::present();
        gfx_mark_end();
    }
#ifdef _WIN32
    SetWindowLongPtrW(A.hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_old));
#endif
#ifndef __ANDROID__
    f3v_posix_cursor(false);
#endif
    A.cfg.values.erase("WindowSize");
    save_settings();
    if (result != 1 && result != 3) { LOGF("pre-configuracao: SAIR"); return 0; }
    A.want_tactics = result == 3; A.cfg.values["LastGame"] = result == 3 ? "tactics" : "vanburen"; save_settings();
    bool restart = false;
    for (const auto& [k, v] : start_vals) if (effective(k) != v) { restart = true; LOGF("pre-configuracao: %s mudou (%s -> %s): precisa da janela nova", k.c_str(), v.c_str(), effective(k).c_str()); }
#ifdef __ANDROID__
    restart = false;                                               // Android: nao da para reabrir o app sozinho; vale na proxima vez
#endif
    // o que vale na hora
    gfx::set_vsync(setting("VSync", 1.f) > 0.5f);
    A.aniso = std::max(1.f, std::min(gfx::max_anisotropy(), setting("Anisotropy", 16.f)));
    apply_texture_compression();
    apply_quality();                                               // v24
    A.touch = setting("TouchControls", 0.f) > 0.5f;
    LOGF("pre-configuracao: JOGAR %s%s", A.want_tactics ? "Fallout Tactics" : "Van Buren", restart ? " (reiniciando para a janela nova)" : "");
    return restart ? 2 : 1;
}

void load_everything();
void load_core();
void apply_mods();
void load_van_buren() {                                            // v24.1: a demo so e carregada quando ela e o jogo escolhido
    if (A.vb_loaded) { enter_mainmenu(); return; }
    A.vb_loaded = true;
    apply_mods();
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); gfx::present();
    const DWORD t0 = GetTickCount();
    load_everything(); A.core_loaded = true;
    LOGF("tudo carregado em %lu ms", static_cast<unsigned long>(GetTickCount() - t0));
    if (!scr("Mainmenu")) {
        box(tr("A tela do menu (Mainmenu.int) não carregou desta pasta:") + "\n" + A.vfs.root() + "\n\n" + tr("Veja o log em") + " " + path_join(A.exe, "logs") +
            ".\n" + tr("Para escolher outra pasta, rode  F3VB.exe --escolher-pasta  (ou apague o F3VB.ini)."), MB_OK | MB_ICONWARNING);
    }
    enter_mainmenu();
}
bool restart_game(const std::vector<std::string>& args);
// saiu do Tactics: o launcher abre de novo na mesma janela (nas 3 plataformas, sem reiniciar o programa). false = a pessoa saiu
bool back_to_launcher(const std::vector<std::string>& args) {
    A.want_launcher = false; A.want_tactics = false; A.ft_start.clear();
    const int lr = run_launcher();
    if (lr == 0) return false;
    if (lr == 2 && restart_game(args)) return false;
    QueryPerformanceCounter(&A.last);
    if (A.want_tactics) { A.audio.set_muted(setting("Sound", 1.f) < 0.5f); apply_volumes(); A.mode = Mode::Tactics; } else load_van_buren();
    return true;
}

// Reabre o jogo (mesmo programa, ou o outro binario quando a API mudou no Linux) sem a tela de pre-configuracao.
bool restart_game(const std::vector<std::string>& args) {
    std::vector<std::string> a;
    for (const std::string& s : args) if (s != "--setup" && s != "--configurar") a.push_back(s);
    a.push_back("--no-launcher"); if (A.want_tactics && std::find(a.begin(), a.end(), "--tactics") == a.end()) a.push_back("--tactics");
#ifdef _WIN32
    std::wstring cmd = L"\"" + widen(launcher::self_path()) + L"\"";
    for (const std::string& s : a) cmd += L" \"" + widen(s) + L"\"";
    STARTUPINFOW si; std::memset(&si, 0, sizeof si); si.cb = sizeof si;
    PROCESS_INFORMATION pi; std::memset(&pi, 0, sizeof pi);
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { LOGF("reinicio falhou (CreateProcess %lu)", GetLastError()); return false; }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    LOGF("reiniciando: %s", narrow(cmd).c_str());
    return true;
#elif defined(__ANDROID__)
    (void)a;
    return false;
#else
    std::string bin = launcher::self_path();
    LOGF("reiniciando: %s", bin.c_str());
    std::vector<std::string> full = {bin};
    full.insert(full.end(), a.begin(), a.end());
    std::vector<char*> av;
    for (std::string& s : full) av.push_back(s.data());
    av.push_back(nullptr);
    f3v_posix::destroy_window();
    execv(bin.c_str(), av.data());
    LOGF("reinicio falhou (execv %s)", bin.c_str());
    return false;
#endif
}

void load_fonts_and_texts() {
    std::size_t nf = 0;
    std::vector<std::string> font_dirs, stf_files;
    if (!A.demo_dir.empty()) { font_dirs.push_back(path_join(A.demo_dir, "Fonts")); stf_files.push_back(path_join(A.demo_dir, "English.stf")); }
    if (!A.assets_dir.empty()) {
        font_dirs.push_back(path_join(path_join(A.assets_dir, "RETAIL"), "Fonts"));
        stf_files.push_back(path_join(path_join(A.assets_dir, "RETAIL"), "English.stf"));
        stf_files.push_back(path_join(path_join(path_join(A.assets_dir, "CONVERTED"), "scripts"), "English.stf"));
        const std::string d = env_utf8("F3VB_DEMO_DIR");
        if (!d.empty()) { font_dirs.push_back(path_join(d, "Fonts")); stf_files.push_back(path_join(d, "English.stf")); }
    }
    const std::string envstf = env_utf8("F3VB_STF");
    if (!envstf.empty()) stf_files.insert(stf_files.begin(), envstf);
    for (const std::string& d : font_dirs) nf += A.ui.add_font_dir(d);
    {   // v20: fontes do Windows (Arial etc.): o jogo original, sem as fontes da demo instaladas, desenha os textos em Arial (prints)
#ifdef _WIN32
        wchar_t wd[MAX_PATH] = {0};
        if (GetWindowsDirectoryW(wd, MAX_PATH)) {
            const std::size_t ns = A.ui.add_system_fonts(path_join(narrow(wd), "Fonts"));
            LOGF("fontes do Windows: %zu (Arial, Arial Black, Times New Roman, Lucida Console)", ns);
        }
#else
        {   // v22.3: Linux: as fontes "core" da Microsoft (pacote ttf-mscorefonts) ou as compativeis por metrica (Liberation); a pasta
            // fonts ao lado do executavel vem primeiro (o pacote do F3VB pode trazer as Liberation, licenca OFL)
            std::size_t ns = 0;
            for (const char* d : {"fonts", "/usr/share/fonts/truetype/msttcorefonts", "/usr/share/fonts/TTF", "/usr/share/fonts/truetype/liberation",
                                  "/usr/share/fonts/truetype/liberation2", "/usr/share/fonts/liberation", "/usr/share/fonts/truetype/dejavu", "/system/fonts"})
                ns += A.ui.add_system_fonts(d[0] == '/' ? std::string(d) : path_join(A.exe, d));
            LOGF("fontes do sistema (Linux): %zu (Arial/Liberation Sans, Arial Black, Times/Liberation Serif, Lucida Console/DejaVu Mono)", ns);
        }
#endif
        A.ui.set_faithful_fonts(setting("DemoFonts", 0.f) < 0.5f);
        LOGF("modo de fontes: %s (F3VB.ini: DemoFonts=1 usa as fontes da pasta Fonts da demo)", A.ui.faithful_fonts() ? "fiel ao original (Arial no lugar das fontes nao instaladas)" : "fontes da demo");
    }
    std::string fonts;
    for (const std::string& f : A.ui.font_names()) fonts += " [" + f + "]";
    LOGF("fontes TrueType: %zu%s%s", A.ui.font_count(), fonts.c_str(), A.ui.font_count() ? "" : " (NENHUMA: a pasta Fonts da demo esta faltando)");
    LOGF("fontes do .int -> TrueType: Fallouty=%s | Gothic 821 Condensed BT=%s | Arial=%s | Lucida Console=%s", A.ui.resolve_font("Fallouty").c_str(),
         A.ui.resolve_font("Gothic 821 Condensed BT").c_str(), A.ui.resolve_font("Arial").c_str(), A.ui.resolve_font("Lucida Console").c_str());
    (void)nf;
    for (const std::string& s : stf_files) {
        std::vector<std::uint8_t> d;
        std::string err;
        if (!read_whole_file(s, d)) continue;
        if (A.stf.load(d.data(), d.size(), err)) { std::string e2; A.ui.load_stf(s, e2); LOGF("textos: %s (%zu entradas; ids 1-based)", s.c_str(), A.stf.count()); load_language(); break; }
    }
    if (!A.stf.loaded()) LOGF("AVISO: English.stf nao encontrado: rotulos e dialogos ficam sem texto");
}

// v24.1: o que os dois jogos usam (o Tactics abre sem a demo do Van Buren): fontes do sistema e o som
void load_core() {
    if (A.core_loaded) return;
    A.core_loaded = true;
    if (!A.vb_loaded) {
#ifdef _WIN32
        wchar_t wd[MAX_PATH] = {0}; if (GetWindowsDirectoryW(wd, MAX_PATH)) A.ui.add_system_fonts(path_join(narrow(wd), "Fonts"));
#else
        for (const char* d : {"fonts", "/usr/share/fonts/truetype/msttcorefonts", "/usr/share/fonts/TTF", "/usr/share/fonts/truetype/liberation", "/usr/share/fonts/truetype/liberation2", "/usr/share/fonts/liberation", "/usr/share/fonts/truetype/dejavu", "/system/fonts"})
            A.ui.add_system_fonts(d[0] == '/' ? std::string(d) : path_join(A.exe, d));
#endif
        load_language();
    }
    if (!A.audio.ok()) A.audio.init([](const std::string& name, std::vector<std::uint8_t>& out) {
        if (name.rfind("ft:", 0) == 0) return A.ft && A.ft->sound_file(name.substr(3), out);
        return A.vfs.is_open() && A.vfs.read(name, RT_WAV, out); }, &A.log);
    apply_volumes(); A.audio.set_muted(setting("Sound", 1.f) < 0.5f);
}

void load_everything() {
    A.ui.set_vfs(&A.vfs);
    load_sys_ini();
    load_fonts_and_texts();
    for (const char* n : {"Mainmenu", "Options", "Options_Game", "Options_Video", "Options_Hotkeys", "Options_Load", "Options_Multiplayer", "AddNote", "CharacterGeneration",
                          "Loading", "Actionbar", "EscapeMenu", "MessageBox", "Dialog", "Inventory", "PipBoy", "Container", "Feedback", "CharGen_NAS"})
        load_screen(n);
    if (GuiScreen* s = scr("CharacterGeneration")) {
        s->set_hidden("winThresholds", true);
        // v23.3: no original (Wine, criacao de personagem) a caixa dos tracos NAO tem a moldura cinza de cima: o titulo "OPTIONAL TRAITS"
        // (winTraitsHeading, filho do winTraits) aparece inteiro sobre a aba marrom do fundo, e o fundo escuro da caixa comeca abaixo dele.
        // Aqui a faixa de cima da moldura (fragmentos 0-2) cobria o titulo: some, e o meio (fragmento 4) comeca embaixo da faixa.
        if (GuiWidget* w = s->file().find("winTraits")) {
            for (int k = 0; k < 3; ++k) w->frag[static_cast<std::size_t>(k)].rgba[3] = 0;
            w->frag[4].rect.y0 = w->frag[1].rect.y1;
        }
        // os 16 tracos cabem na caixa: o original nao mostra as setas de rolar (btnTraitsUp/Down)
        s->set_hidden("btnTraitsUp", true); s->set_hidden("btnTraitsDown", true);
    }
    // camera do jogo e mapa inicial (sys.ini)
    A.lim.dist = sysf("camera.distance max", 350.f);
    A.lim.el_min = sysf("camera.elevation min", 38.5f);
    A.lim.el_max = sysf("camera.elevation max", 89.f);
    A.lim.fov_min = sysf("camera.fov min", 6.f);
    A.lim.fov_max = sysf("camera.fov max", 15.f);
    A.lim.az_speed = sysf("camera.azimuth speed", 360.f);
    A.lim.el_speed = sysf("camera.elevation speed", 360.f);
    A.lim.fov_speed = sysf("camera.fov speed", 6.5f);
    A.lim.scroll_border = sysf("camera.scroll border", 0.01f);
    A.lim.scroll_speed = sysf("camera.scroll speed", 96.f);
    {
        std::string sm = syss("server.start map", "00_03_Tutorial_Junktown.map");
        const std::size_t dot = sm.find_last_of('.');
        if (dot != std::string::npos) sm = sm.substr(0, dot);
        A.game_map_name = A.start_map_override.empty() ? sm : A.start_map_override;
        A.start_entry = static_cast<int>(sysf("server.start map entry point", 0.f));
        LOGF("camera do jogo (sys.ini): distancia %.0f, elevacao %.1f a %.1f, FOV %.1f a %.1f | mapa inicial: %s", A.lim.dist, A.lim.el_min, A.lim.el_max, A.lim.fov_min,
             A.lim.fov_max, A.game_map_name.c_str());
    }
    // personagem inicial: Default_PC.CRT da demo (pericias 80/80/80/75/75, idade 21)
    {
        std::vector<std::uint8_t> d;
        if (A.vfs.read("Default_PC", RT_CRT, d) && A.pc_template.load_crt(d.data(), d.size(), false))
            LOGF("personagem padrao (Default_PC.CRT): idade %d, pericias base %d/%d/%d/%d/%d/%d/%d/%d...", A.pc_template.age, A.pc_template.skill_points[0], A.pc_template.skill_points[1],
                 A.pc_template.skill_points[2], A.pc_template.skill_points[3], A.pc_template.skill_points[4], A.pc_template.skill_points[5], A.pc_template.skill_points[6], A.pc_template.skill_points[7]);
        else LOGF("AVISO: Default_PC.CRT nao lido: uso os valores medidos na demo");
    }
    // som (direto do Sounds.grp)
    A.audio.init([](const std::string& name, std::vector<std::uint8_t>& out) {
        if (name.rfind("ft:", 0) == 0) return A.ft && A.ft->sound_file(name.substr(3), out);   // v24: arquivo do Fallout Tactics
        return A.vfs.read(name, RT_WAV, out); }, &A.log);
    apply_volumes();
    A.audio.set_muted(setting("Sound", 1.f) < 0.5f);          // v23: "Sound" da pre-configuracao
    // v23: som do mundo: grupos do FO3.gls (Sfx01/Dialog/Music) e os presets .psf sob demanda, direto dos .grp
    A.sounds.init(&A.audio, [](const std::string& file, std::string& text) {
        // pelo TIPO exato (psf/gsf/gls): "AttackPunch.psf" nao pode cair no .wav de mesmo nome
        const std::size_t dot = file.find_last_of('.');
        const std::uint32_t t = dot == std::string::npos ? 0 : res_type_for_ext(file.substr(dot + 1));
        std::vector<std::uint8_t> d;
        if (!t || !A.vfs.read(file.substr(0, dot), t, d)) return false;
        text.assign(d.begin(), d.end());
        return true;
    }, &A.log);
    apply_sliders();
    // mapa do menu (montado direto da demo)
    std::string merr;
    setup_menu_camera();
    A.menu_ok = load_map_into(A.menu_map, "Mainmenu", merr);
    if (A.menu_ok) LOGF("menu: %zu lote(s) de triangulos reconhecidos como parede de ceu (nuvens andando)", A.menu_map.sky_lists());
    if (!A.menu_ok) LOGF("mapa do menu nao abriu: %s (uso o fundo 2D f3_front_end.tga)", merr.c_str());
    else { build_actors(A.menu_map.map(), A.menu_actors); A.menu_light = light_for(A.menu_map.map()); }
    // scripts (direto do Scripts.grp): biblioteca por nome, lida pela Vfs
    A.scripts.clear();
    A.scripts.reader = [](const std::string& path, std::vector<std::uint8_t>& out) { return A.vfs.read(path, RT_AMX, out); };
    for (const ResEntry* e : A.vfs.list(RT_AMX)) A.scripts.add(e->name, e->name);
    for (const ResEntry* e : A.vfs.list(RT_SMA)) A.scripts.add(e->name, e->name);
    LOGF("scripts: %zu na demo | %zu com dialogo", A.scripts.size(), A.scripts.dialogue_scripts().size());
    // videos de abertura (Movies\IPlogo.mve e BISlogo.mve): sao Bink 1 (assinatura BIKi). Toca com a binkw32.dll da propria demo,
    // pelo ajudante de 32 bits F3VBVideo32.exe (que o build.bat compila ao lado do F3VB.exe)
    {
        // v22: o build deixa so o F3VB.exe na raiz da pasta build; ferramentas, testes e o ajudante ficam na subpasta "ferramentas"
        std::string h = path_join(path_join(A.exe, "ferramentas"), "F3VBVideo32.exe");
        if (!file_exists(h)) h = path_join(A.exe, "F3VBVideo32.exe");
        A.video_helper = file_exists(h) ? h : std::string();
        const bool dll = !A.demo_dir.empty() && file_exists(path_join(A.demo_dir, "binkw32.dll"));
        if (!dll) A.video_helper.clear();
#ifdef _WIN32
        // Windows: o ajudante com a binkw32.dll da demo (o som sai pelo proprio Bink). Sem ele, ou com VideoNative=1, usa o .f3v.
        A.video_native = A.video_helper.empty() || setting("VideoNative", 0.f) > 0.5f;
        LOGF("videos: ajudante %s | binkw32.dll da demo %s%s", h.empty() || !file_exists(h) ? "NAO ACHADO" : "ok", dll ? "ok" : "NAO ACHADA",
             A.video_native ? " -> uso o formato proprio .f3v (decodificador Bink do F3VB)" : "");
#else
        // v23: Linux e Android nao tem binkw32.dll: os .mve viram .f3v na primeira vez (cache_videos/) e o jogo toca o .f3v
        A.video_native = true;
        A.video_helper.clear();
        LOGF("videos: formato proprio .f3v (os .mve Bink sao convertidos na primeira vez)");
#endif
        A.video_cache = path_join(A.exe, "cache_videos");
        if (setting("StartupMovies", 1.f) > 0.5f || A.autotest) start_video_conversion();
    }
    for (const std::string& p : A.ui.problems()) LOGF("problema: %s", p.c_str());
}

// --check: confere tudo sem abrir o jogo e mostra um resumo (o log tem os detalhes)
int run_check() {
    std::string report;
    int bad = 0;
    report += std::string("Origem: ") + (A.vfs.demo_mode() ? "demo original (.grp)\n" : "cópia extraída\n") + "Pasta: " + A.vfs.root() + "\n";
    report += "Recursos no índice: " + std::to_string(A.vfs.size()) + " em " + std::to_string(A.vfs.packs().size()) + " .grp\n";
    std::vector<std::uint8_t> d;
    std::string err;
    std::size_t read_fail = 0;
    for (const ResEntry& e : A.vfs.entries()) if (!A.vfs.read(e, d, err)) ++read_fail;
    report += "Leitura de todos os recursos: " + std::to_string(read_fail) + " falhas\n";
    bad += read_fail ? 1 : 0;
    load_sys_ini();
    load_fonts_and_texts();
    report += "Fontes TrueType: " + std::to_string(A.ui.font_count()) + " (esperado 3)\n";
    report += std::string("Textos (English.stf): ") + (A.stf.loaded() ? std::to_string(A.stf.count()) + " entradas" : "NÃO ACHADO") + "\n";
    bad += (A.ui.font_count() == 0 || !A.stf.loaded()) ? 1 : 0;
    int screens = 0;
    for (const char* n : {"Mainmenu", "Options", "Options_Game", "Options_Video", "Options_Hotkeys", "Options_Load", "Options_Multiplayer", "AddNote", "CharacterGeneration",
                          "Loading", "Actionbar", "EscapeMenu", "MessageBox", "Dialog", "Inventory", "PipBoy", "Container", "Feedback", "CharGen_NAS"})
        screens += load_screen(n) ? 1 : 0;
    report += "Telas .int: " + std::to_string(screens) + " de 18\n";
    bad += screens < 15 ? 1 : 0;
    for (const char* m : {"Mainmenu", "00_03_Tutorial_Junktown"}) {
        MapData md;
        MapBuildStats st;
        if (build_map(A.vfs, m, md, err, &st)) report += std::string("Mapa ") + m + ": " + std::to_string(md.triangle_count()) + " triângulos, " + std::to_string(st.nodes_full) + "/" + std::to_string(st.nodes) + " nós\n";
        else { report += std::string("Mapa ") + m + ": FALHOU (" + err + ")\n"; ++bad; }
    }
    std::size_t wavs = A.vfs.list(RT_WAV).size();
    report += "Sons (.wav): " + std::to_string(wavs) + "\n";
    report += bad ? "\nRESULTADO: HÁ PROBLEMAS (veja o log)" : "\nRESULTADO: TUDO CERTO";
    LOGF("--check:\n%s", report.c_str());
    box(report, MB_OK | (bad ? MB_ICONWARNING : MB_ICONINFORMATION));
    return bad ? 1 : 0;
}

void open_log() {
    const std::string dir = path_join(A.exe, "logs");
    CreateDirectoryW(widen(dir).c_str(), nullptr);
    if (!A.log.open(dir, "f3vb_log") && !A.log.open(A.exe, "f3vb_log")) { char tmp[MAX_PATH] = {0}; GetTempPathA(MAX_PATH, tmp); A.log.open(tmp, "f3vb_log"); }
}

// v23.1: a parte grafica vem da frente grafica (gfx/): o jogo escreve chamadas no estilo OpenGL 1.x (gfx/include/GL/gl.h), que viram
// desenhos gravados por quadro e vao para o backend escolhido na pre-configuracao. v23.6 (pedido do autor): sem OpenGL de verdade em
// nenhuma plataforma. Windows: Vulkan (padrao) ou Direct3D 12; Linux e Android: Vulkan.
gfx::Api default_api() { return gfx::Api::Vulkan; }
gfx::Api requested_api() {
    gfx::Api a = default_api();
    std::string r = A.cfg.get("Renderer", gfx::api_key(a));
    if (const char* ev = std::getenv("F3VB_RENDERER"); ev && *ev) r = ev;     // v23.1: forca a API sem mexer no F3VB.ini
    gfx::Api x;
    if (gfx::api_from_key(r, x) && gfx::api_available(x)) a = x;
    else if (!r.empty() && r != gfx::api_key(a)) {
        LOGF("renderer: '%s' nao existe mais nesta plataforma (o OpenGL saiu no v23.6): uso %s", r.c_str(), gfx::api_key(a));
        // v23.6: um F3VB.ini antigo (gl46/gles32, GLDebug) e regravado uma vez com o valor novo e os comentarios novos
        const char* ev = std::getenv("F3VB_RENDERER");
        if (!(ev && *ev) && !A.cfg.get("Renderer").empty()) { A.cfg.values["Renderer"] = gfx::api_key(a); A.cfg.values.erase("GLDebug"); save_settings(); }
    }
    return a;
}
bool open_graphics(gfx::Api api, HINSTANCE inst, std::string& err) {
    const int want = static_cast<int>(setting("MSAA", 8.f));
    gfx::InitParams p;
    p.width = A.w; p.height = A.h;
    p.vsync = setting("VSync", 1.f) > 0.5f;
    p.validation = !env_utf8("F3VB_GFX_VALIDATION").empty() || setting("VulkanValidation", 0.f) > 0.5f;
    // v24: a cena 3D menor que a tela (a interface continua nitida), profundidade de 16 bits e o jeito de levar a imagem para a tela
    p.render_scale = std::clamp(setting("RenderScale", 100.f) / 100.f, 0.4f, 1.f);
    p.depth16 = setting("Depth16", 0.f) > 0.5f;
    { const std::string pm = lower_ascii(A.cfg.get("PresentMode", "auto")); p.present_mode = pm == "blit" ? 1 : pm == "draw" ? 2 : 0; }
    p.prerotate = setting("PreRotation", 0.f) > 0.5f;
    p.msaa = want >= 2 ? want : 0;
#ifdef _WIN32
    p.hwnd = A.hwnd; p.hinstance = inst;
    (void)api;
#else
    (void)inst;
    // Linux: a janela X11 nasce com a API (o visual do GLX/EGL e diferente); Android: EGL ou so a ANativeWindow (Vulkan)
    f3v_posix::destroy_window();
    (void)api;
    if (!f3v_posix::create_window(A.w, A.h, std::string(kVersion) + " - " + tr("Van Buren (demo técnica)"), want >= 2 ? want : 0, A.msaa,
                                  setting("WindowMaximized", 0.f) > 0.5f, err)) return false;
    A.hwnd = reinterpret_cast<HWND>(1);
    { int cw = 0, ch = 0; f3v_posix::client_size(cw, ch); if (cw > 0 && ch > 0) { A.w = cw; A.h = ch; p.width = cw; p.height = ch; } }
    p.x11_display = f3v_posix::x11_display(); p.x11_window = f3v_posix::x11_window();
    p.android_window = f3v_posix::android_window();
    p.android_window_now = &f3v_posix::android_window; p.android_window_gen = &f3v_posix::android_window_generation;
#endif
    gfx::set_log([](const char* t) { LOGF("%s", t); });
    if (!gfx::init(api, p, err)) {
#ifndef _WIN32
        f3v_posix::destroy_window();
#endif
        return false;
    }
    A.msaa = gfx::msaa();
#ifdef _WIN32
    rearm_crash_filter("depois de abrir o renderer");          // v23.4
#endif
    return true;
}
// v24: um arquivo existe da abertura da parte grafica ate o 5o quadro. Se ele ja estava la, a ultima abertura MORREU nesse trecho (driver):
// esta usa o modo seguro (perfil fraco, sem MSAA, o outro jeito de levar a imagem para a tela) e o log diz.
std::string gfx_mark() { return path_join(A.exe, "graphics_starting.txt"); }
void gfx_mark_begin() {
    if (A.autotest) return;
    if (FILE* f = _wfopen(widen(gfx_mark()).c_str(), L"rb")) {
        std::fclose(f); const bool draw = lower_ascii(A.cfg.get("PresentMode", "auto")) == "draw";
        LOGF("AVISO: a ultima abertura fechou durante os primeiros quadros (no Android: modo seguro = perfil fraco, PresentMode=%s)", draw ? "blit" : "draw");
#if defined(__ANDROID__)
        set_profile("weak"); A.cfg.values["PresentMode"] = draw ? "blit" : "draw"; save_settings();
#else
        (void)draw;                                                 // no PC so avisa (a pessoa pode ter fechado o programa na abertura)
#endif
    }
    if (FILE* f = _wfopen(widen(gfx_mark()).c_str(), L"wb")) { std::fputs("F3VB: the graphics are starting. This file is removed after the first frames.\r\n", f); std::fclose(f); }
}
void gfx_mark_end() { static int n = 0; if (n >= 0 && ++n > 5) { n = -1; std::remove(gfx_mark().c_str()); } }
bool setup_gl(HINSTANCE inst) {
    gfx_mark_begin();
    const gfx::Api want = requested_api();
    std::string err;
    bool ok = open_graphics(want, inst, err);
    if (!ok) {
        LOGF("renderer: %s nao abriu: %s", gfx::api_key(want), err.c_str());
        // v23.6: a outra API da plataforma (Windows: Vulkan <-> Direct3D 12; Linux/Android so tem Vulkan)
        const gfx::Api alt = want == gfx::Api::Vulkan ? gfx::Api::D3D12 : gfx::Api::Vulkan;
        if (alt != want && gfx::api_available(alt)) {
            std::string e2;
            ok = open_graphics(alt, inst, e2);
            if (ok) { LOGF("renderer: voltei para %s", gfx::api_key(alt)); A.api_fallback = std::string(gfx::api_key(want)) + ": " + err; }
            else LOGF("renderer: %s tambem nao abriu: %s", gfx::api_key(alt), e2.c_str());
        }
    }
    if (!ok) return false;
#if defined(__ANDROID__)
    // v24: a primeira vez no aparelho: o perfil sai do nome da placa; se o MSAA muda, a janela grafica e refeita ja com ele
    if (A.cfg.get("GraphicsProfile").empty()) {
        const int ms0 = static_cast<int>(setting("MSAA", 8.f)); set_profile(guess_profile()); save_settings(); std::string e2;
        if (static_cast<int>(setting("MSAA", 8.f)) != ms0 || setting("Depth16", 0.f) > 0.5f) { gfx::shutdown(); if (!open_graphics(gfx::api(), inst, e2)) { LOGF("renderer: nao reabriu com o perfil novo: %s", e2.c_str()); return false; } }
    }
#endif
    gfx::set_vsync(setting("VSync", 1.f) > 0.5f);
    A.aniso = std::min(gfx::max_anisotropy(), setting("Anisotropy", 16.f));
    if (A.aniso < 1.f) A.aniso = 1.f;
    apply_texture_compression();
    apply_quality();                                               // v24
    LOGF("renderer: %s (%s) | %s | MSAA %dx | anisotropico %.0fx | vsync %s", gfx::api_key(gfx::api()), gfx::backend_name(), gfx::backend_info().c_str(),
         A.msaa, A.aniso, setting("VSync", 1.f) > 0.5f ? "sim" : "nao");
    gl_init_multitexture();
    return true;
}




// ================================================================================================ navegador de assets (v22.2)
// Como o do open-vanburen (prints que o autor mandou): MAP BROWSER e OBJECT BROWSER, botoes no menu principal (e F3VB.exe --navegador, F9).
// Painel a esquerda com a lista; a direita o mapa (camera livre) ou o objeto (orbita). Tudo direto da demo, com o mesmo montador do jogo.
//   OBJECT BROWSER: [Tab] categoria (todos os MODELOS .b3d, ou os prototipos CRT/WEA/ARM/USE/DOR/CON), digitar = filtro, [Backspace] apaga,
//     [cima/baixo] (ou clique / roda na lista) objeto, [esq/dir] (ou clique na lista ANIMATIONS) animacao, arrastar = orbitar, roda = zoom, [Espaco] gira.
//   MAP BROWSER: [cima/baixo] (ou clique) mapa, WASD/arrastar com o direito = andar, Q/E/arrastar com o esquerdo = girar, roda = zoom,
//     [O] objetos ligados/desligados, [Enter] joga o mapa.   [Esc]: menu.
namespace {
const char* kBrCat[7] = {"MODELS", "CRT", "WEA", "ARM", "USE", "DOR", "CON"};
const std::uint32_t kBrTypes[7] = {RT_MODEL, RT_CRT, RT_WEA, RT_ARM, RT_USE, RT_DOR, RT_CON};
constexpr float kBrPanelW = 330.f;                                   // largura do painel (tela virtual 1024x768)
constexpr int kBrRows = 24, kBrAnimRows = 8;   // v22.4: 8 (com 9 a ultima animacao ficava embaixo da ajuda)
// v22.3: barra de rolagem visivel (trilho + puxador proporcional) nas listas do navegador; arrastar o puxador ou clicar no trilho rola
constexpr float kBrSbW = 9.f;
bool br_sb_geom(int total, int visible, int scroll, float y0, float h, float& t0, float& t1) {
    if (total <= visible || total <= 0) { t0 = y0; t1 = y0 + h; return false; }
    const float th = std::max(18.f, h * static_cast<float>(visible) / static_cast<float>(total));
    const float f = static_cast<float>(scroll) / static_cast<float>(total - visible);
    t0 = y0 + (h - th) * f; t1 = t0 + th; return true;
}
// v22.4: nome maior que a lista: corta e poe "..." (antes o texto passava por cima da barra e da cena)
std::string br_fit(const std::string& t, float px, float maxw) {
    if (A.gl->text_width("Arial", px, t) <= maxw) return t;
    std::string s = t;
    while (s.size() > 3 && A.gl->text_width("Arial", px, s + "...") > maxw) s.pop_back();
    return s + "...";
}
int br_sb_scroll_at(int total, int visible, float y0, float h, float thumb_top) {
    const float th = std::max(18.f, h * static_cast<float>(visible) / static_cast<float>(total));
    const float f = std::clamp((thumb_top - y0) / std::max(1.f, h - th), 0.f, 1.f);
    return static_cast<int>(f * static_cast<float>(total - visible) + 0.5f);
}
float br_left() { const float sc = std::min(static_cast<float>(A.w) / 1024.f, static_cast<float>(A.h) / 768.f); return -(static_cast<float>(A.w) - 1024.f * sc) * 0.5f / sc; }
void br_refilter() {
    const std::string f = lower_ascii(A.br_filter);
    A.br_list.clear();
    if (A.br_mode == 1) { for (const auto& m : A.br_maps) if (f.empty() || lower_ascii(m).find(f) != std::string::npos) A.br_list.push_back(m); }
    else for (const auto& m : A.br_all[A.br_cat]) if (f.empty() || lower_ascii(m).find(f) != std::string::npos) A.br_list.push_back(m);
    A.br_sel = std::clamp(A.br_sel, 0, std::max(0, static_cast<int>(A.br_list.size()) - 1));
}
void br_release_object() { if (A.br_actor) actor_gl_release(A.br_actor->g); A.br_actor.reset(); A.br_built.clear(); }
void br_release_map() { release_actors(A.br_map_actors); A.br_mapr.release(); A.br_map_ok = false; A.br_map_loaded.clear(); }
void br_build_object() {
    if (A.br_list.empty()) { br_release_object(); A.br_anims.clear(); return; }
    const std::string name = A.br_list[static_cast<std::size_t>(A.br_sel)];
    if (A.br_cat == 0 && A.br_built.substr(0, A.br_built.find('|')) != name) {          // modelo novo: lista os clipes e comeca no "parado"
        A.br_anims = list_model_clips(A.vfs, name); A.br_anim = -1; A.br_anim_scroll = 0;
        for (const char* want : {"_Def_Una_Idle_01", "_Com_Una_Idle_01", "Idle"})
            for (std::size_t i = 0; i < A.br_anims.size() && A.br_anim < 0; ++i) if (A.br_anims[i].find(want) != std::string::npos) A.br_anim = static_cast<int>(i);
        if (A.br_anim < 0 && !A.br_anims.empty()) A.br_anim = 0;
        if (A.br_anim >= kBrAnimRows) A.br_anim_scroll = A.br_anim;
    }
    const std::string clip = A.br_anim >= 0 && A.br_anim < static_cast<int>(A.br_anims.size()) ? A.br_anims[static_cast<std::size_t>(A.br_anim)] : std::string();
    const std::string key = name + "|" + clip;
    if (A.br_built == key) return;
    const bool new_obj = A.br_built.substr(0, A.br_built.find('|')) != name;
    br_release_object(); A.br_built = key; A.br_err.clear();
    MapEntity e; e.name = "navegador";
    ActorBuildOptions opt; opt.force_clip = clip;
    if (A.br_cat == 0) { e.kind = "USE"; opt.model_override = name; }
    else { e.kind = kBrCat[A.br_cat]; e.prototype = name + "." + kBrCat[A.br_cat]; }
    auto la = std::make_unique<LiveActor>();
    std::string err;
    if (!build_actor(A.vfs, e, la->a, err, opt)) { A.br_err = err; LOGF("navegador: %s: %s", name.c_str(), err.c_str()); if (new_obj) A.br_anims.clear(); return; }
    actor_gl_upload(la->a, la->g, A.aniso);
    la->a.pos[0] = la->a.pos[1] = la->a.pos[2] = 0;
    if (!la->a.door) la->a.play(AN_IDLE, static_cast<float>(A.t), true);
    if (new_obj && A.br_cat != 0) { A.br_anims = list_model_clips(A.vfs, la->a.model); A.br_anim = -1; A.br_anim_scroll = 0; }
    A.br_actor = std::move(la);
    LOGF("navegador: %s %s (%s)%s%s", kBrCat[A.br_cat], name.c_str(), A.br_actor->a.description.c_str(), clip.empty() ? "" : " | animacao ", clip.c_str());
}
void br_build_map() {
    if (A.br_list.empty()) return;
    const std::string name = A.br_list[static_cast<std::size_t>(A.br_sel)];
    if (A.br_map_loaded == name) return;
    br_release_map();
    std::string err;
    A.br_map_loaded = name;
    A.br_map_ok = load_map_into(A.br_mapr, name, err);
    if (!A.br_map_ok) { A.br_err = err; LOGF("navegador de mapas: %s: %s", name.c_str(), err.c_str()); return; }
    build_actors(A.br_mapr.map(), A.br_map_actors);
    A.game_light = light_for(A.br_mapr.map());
    // camera: no meio do mapa, olhando de cima como a do jogo
    float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    for (const auto& L : A.br_map_actors) for (int k = 0; k < 3; ++k) { mn[k] = std::min(mn[k], L->a.pos[k]); mx[k] = std::max(mx[k], L->a.pos[k]); }
    const MapData& m = A.br_mapr.map();
    if (!m.entries.empty() && !m.entries[0].pos.empty()) { A.br_cam.tx = m.entries[0].pos[0][0]; A.br_cam.tz = m.entries[0].pos[0][2]; }
    else if (mx[0] > mn[0]) { A.br_cam.tx = (mn[0] + mx[0]) * 0.5f; A.br_cam.tz = (mn[2] + mx[2]) * 0.5f; }
    else { A.br_cam.tx = 0; A.br_cam.tz = 0; }
    A.br_cam.ty = 0; A.br_cam.az = 180.f; A.br_cam.el = 55.f; A.br_cam.fov = 30.f; A.br_cam.dist = 300.f;
    LOGF("navegador de mapas: %s (%zu entidades, %zu atores)", name.c_str(), m.entities.size(), A.br_map_actors.size());
}
void br_select(int i) {
    if (A.br_list.empty()) return;
    A.br_sel = std::clamp(i, 0, static_cast<int>(A.br_list.size()) - 1);
    if (A.br_sel < A.br_scroll) A.br_scroll = A.br_sel;
    if (A.br_sel >= A.br_scroll + kBrRows) A.br_scroll = A.br_sel - kBrRows + 1;
    if (A.br_cat != 0) A.br_anim = -1;
    if (A.br_mode == 1) br_build_map(); else br_build_object();
}
}  // namespace
void enter_browser_mode(int mode) {
    if (A.br_all[0].empty()) {
        for (int k = 0; k < 7; ++k) {
            for (const ResEntry* e : A.vfs.list(kBrTypes[k])) {
                if (k > 0) { Prototype P; if (!read_prototype(A.vfs, e->name + "." + kBrCat[k], P)) continue; }   // nomes de pasta (Critters04_BF) nao sao prototipos
                A.br_all[k].push_back(e->name);
            }
            std::sort(A.br_all[k].begin(), A.br_all[k].end());
            A.br_all[k].erase(std::unique(A.br_all[k].begin(), A.br_all[k].end()), A.br_all[k].end());
        }
        for (const ResEntry* e : A.vfs.list(RT_MAP)) A.br_maps.push_back(e->name);
        std::sort(A.br_maps.begin(), A.br_maps.end());
        LOGF("navegador: %zu modelos, %zu criaturas, %zu armas, %zu armaduras, %zu usaveis, %zu portas, %zu containers, %zu mapas", A.br_all[0].size(), A.br_all[1].size(),
             A.br_all[2].size(), A.br_all[3].size(), A.br_all[4].size(), A.br_all[5].size(), A.br_all[6].size(), A.br_maps.size());
    }
    A.mode = Mode::Browser; A.br_mode = mode; A.br_filter.clear(); A.br_sel = 0; A.br_scroll = 0; A.br_err.clear();
    A.audio.stop_music();
    br_refilter();
    br_select(0);
}
void enter_browser() { enter_browser_mode(0); }
void leave_browser() { br_release_object(); br_release_map(); enter_mainmenu(); }
void browser_char(unsigned c) {
    if (c == 8) { if (!A.br_filter.empty()) A.br_filter.pop_back(); }
    else if (c >= 32 && c < 127 && A.br_mode == 0 && c != ' ') A.br_filter.push_back(static_cast<char>(c));
    else return;
    br_refilter(); A.br_scroll = 0; br_select(0);
}
void browser_key(WPARAM k) {
    if (k == VK_ESCAPE) { leave_browser(); return; }
    if (k == VK_UP) { br_select(A.br_sel - 1); return; }
    if (k == VK_DOWN) { br_select(A.br_sel + 1); return; }
    if (k == VK_PRIOR) { br_select(A.br_sel - kBrRows); return; }
    if (k == VK_NEXT) { br_select(A.br_sel + kBrRows); return; }
    if (A.br_mode == 0) {
        if (k == VK_TAB) { A.br_cat = (A.br_cat + 1) % 7; A.br_sel = 0; A.br_scroll = 0; br_refilter(); br_select(0); return; }
        if ((k == VK_LEFT || k == VK_RIGHT) && !A.br_anims.empty()) {
            const int n = static_cast<int>(A.br_anims.size());
            A.br_anim = k == VK_RIGHT ? (A.br_anim + 1) % n : (A.br_anim <= 0 ? n - 1 : A.br_anim - 1);
            if (A.br_anim < A.br_anim_scroll) A.br_anim_scroll = A.br_anim;
            if (A.br_anim >= A.br_anim_scroll + kBrAnimRows) A.br_anim_scroll = A.br_anim - kBrAnimRows + 1;
            br_build_object(); return;
        }
        if (k == VK_SPACE) A.br_spin = !A.br_spin;
        return;
    }
    if (k == 'O') A.br_objects = !A.br_objects;
    else if (k == VK_RETURN && !A.br_list.empty()) {
        const std::string mp = A.br_list[static_cast<std::size_t>(A.br_sel)];
        br_release_object(); br_release_map();
        new_character(); A.game_map_name = mp;
        LOGF("navegador de mapas: jogando %s", mp.c_str());
        start_loading(mp); A.mode = Mode::Game;
    }
}
// mouse do navegador (coordenadas virtuais); devolve true se tratou
bool browser_mouse(int what, float vx, float vy, float dx, float dy, float wheel) {
    const float L = br_left(), x0 = L + 10.f, x1 = L + kBrPanelW;
    const bool in_panel = vx >= x0 && vx <= x1;
    const float list_y0 = 112.f, row = 18.f;
    const float anim_y0 = list_y0 + kBrRows * row + 30.f;
    if (what == 0 && in_panel) {                                             // clique
        for (int which = 1; which <= 2; ++which) {                          // v22.3: barra de rolagem
            if (which == 2 && A.br_mode != 0) break;
            const float y0 = which == 1 ? list_y0 : anim_y0, h = (which == 1 ? kBrRows : kBrAnimRows) * row;
            const int total = which == 1 ? static_cast<int>(A.br_list.size()) : static_cast<int>(A.br_anims.size()), vis = which == 1 ? kBrRows : kBrAnimRows;
            int& sc = which == 1 ? A.br_scroll : A.br_anim_scroll;
            float t0, t1;
            if (vx >= x1 - kBrSbW - 2.f && vy >= y0 && vy < y0 + h && br_sb_geom(total, vis, sc, y0, h, t0, t1)) {
                if (vy >= t0 && vy < t1) { A.br_sb = which; A.br_sb_off = vy - t0; }
                else { sc = std::clamp(sc + (vy < t0 ? -vis : vis), 0, total - vis); }
                return true;
            }
        }
        if (A.touch) {                                                       // v22.4: no toque a lista rola arrastando; a escolha vem ao soltar
            const int which = vy >= list_y0 && vy < list_y0 + kBrRows * row ? 1 : (A.br_mode == 0 && vy >= anim_y0 && vy < anim_y0 + kBrAnimRows * row ? 2 : 0);
            if (which) { A.br_tdrag = which; A.br_tdrag_y = vy; A.br_tdrag_sc = which == 1 ? A.br_scroll : A.br_anim_scroll; A.br_tdrag_moved = false; return true; }
        }
        if (vy >= list_y0 && vy < list_y0 + kBrRows * row) { br_select(A.br_scroll + static_cast<int>((vy - list_y0) / row)); return true; }
        if (A.br_mode == 0 && vy >= anim_y0 && vy < anim_y0 + kBrAnimRows * row) {
            const int i = A.br_anim_scroll + static_cast<int>((vy - anim_y0) / row);
            if (i < static_cast<int>(A.br_anims.size())) { A.br_anim = i; br_build_object(); }
            return true;
        }
        return true;
    }
    if (what == 4) {                                                         // v22.4: escolha de linha pelo toque (dx = qual lista)
        if (dx < 1.5f) { if (vy >= list_y0 && vy < list_y0 + kBrRows * row) br_select(A.br_scroll + static_cast<int>((vy - list_y0) / row)); }
        else if (vy >= anim_y0 && vy < anim_y0 + kBrAnimRows * row) {
            const int i = A.br_anim_scroll + static_cast<int>((vy - anim_y0) / row);
            if (i < static_cast<int>(A.br_anims.size())) { A.br_anim = i; br_build_object(); }
        }
        return true;
    }
    if (what == 5 && A.br_tdrag) {                                           // v22.4: dedo arrastando a lista
        if (std::fabs(vy - A.br_tdrag_y) > 8.f) A.br_tdrag_moved = true;
        if (!A.br_tdrag_moved) return true;
        const int total = A.br_tdrag == 1 ? static_cast<int>(A.br_list.size()) : static_cast<int>(A.br_anims.size()), vis = A.br_tdrag == 1 ? kBrRows : kBrAnimRows;
        const int sc = std::clamp(A.br_tdrag_sc - static_cast<int>(std::lround((vy - A.br_tdrag_y) / row)), 0, std::max(0, total - vis));
        (A.br_tdrag == 1 ? A.br_scroll : A.br_anim_scroll) = sc;
        return true;
    }
    if (what == 3 && A.br_sb) {                                              // v22.3: arrastando o puxador
        const int which = A.br_sb;
        const float y0 = which == 1 ? list_y0 : anim_y0, h = (which == 1 ? kBrRows : kBrAnimRows) * row;
        const int total = which == 1 ? static_cast<int>(A.br_list.size()) : static_cast<int>(A.br_anims.size()), vis = which == 1 ? kBrRows : kBrAnimRows;
        if (total > vis) (which == 1 ? A.br_scroll : A.br_anim_scroll) = br_sb_scroll_at(total, vis, y0, h, vy - A.br_sb_off);
        return true;
    }
    if (what == 1) {                                                         // roda
        if (in_panel) {
            if (A.br_mode == 0 && vy >= anim_y0) A.br_anim_scroll = std::clamp(A.br_anim_scroll - static_cast<int>(wheel * 3.f), 0, std::max(0, static_cast<int>(A.br_anims.size()) - kBrAnimRows));
            else A.br_scroll = std::clamp(A.br_scroll - static_cast<int>(wheel * 3.f), 0, std::max(0, static_cast<int>(A.br_list.size()) - kBrRows));
        } else if (A.br_mode == 0) A.br_zoom = std::clamp(A.br_zoom * (wheel > 0 ? 0.88f : 1.f / 0.88f), 0.2f, 5.f);
        else A.br_cam.dist = std::clamp(A.br_cam.dist * (wheel > 0 ? 0.88f : 1.f / 0.88f), 30.f, 3000.f);
        return true;
    }
    if (what == 2) {                                                         // arrastar (esquerdo = girar, direito = andar no mapa)
        if (A.br_mode == 0) { A.br_yaw += dx * 0.012f; A.br_pitch = std::clamp(A.br_pitch + dy * 0.008f, -1.2f, 1.2f); }
        else if (A.br_pan) {
            const float az = A.br_cam.az * kPi / 180.f, k = A.br_cam.dist / 600.f;
            A.br_cam.tx += (-std::cos(az) * dx + std::sin(az) * dy) * k;
            A.br_cam.tz += (std::sin(az) * dx + std::cos(az) * dy) * k;
        } else { A.br_cam.az -= dx * 0.4f; A.br_cam.el = std::clamp(A.br_cam.el + dy * 0.3f, 10.f, 89.f); }
        return true;
    }
    return false;
}
void browser_tick(float dt) {
    if (A.br_mode == 0) { if (A.br_spin) A.br_yaw += dt * 0.8f; return; }
    const float sp = A.br_cam.dist * 0.8f * dt;
    const float az = A.br_cam.az * kPi / 180.f, fx = std::sin(az), fz = std::cos(az);
    auto down = [](int vk) { return (GetKeyState(vk) & 0x8000) != 0; };
    float f = 0, sd = 0;
    if (down('W')) f -= 1; if (down('S')) f += 1; if (down('A')) sd += 1; if (down('D')) sd -= 1;
    A.br_cam.tx += (fx * f + std::cos(az) * sd) * sp; A.br_cam.tz += (fz * f - std::sin(az) * sd) * sp;
    if (down('Q')) A.br_cam.az += 70.f * dt; if (down('E')) A.br_cam.az -= 70.f * dt;
}
void render_browser() {
    glViewport(0, 0, A.w, A.h);
    glClearColor(0.07f, 0.07f, 0.08f, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const float sc = std::min(static_cast<float>(A.w) / 1024.f, static_cast<float>(A.h) / 768.f);
    const int px = std::clamp(static_cast<int>((br_left() + kBrPanelW + 10.f) * sc + (static_cast<float>(A.w) - 1024.f * sc) * 0.5f), 0, A.w - 16);
    glViewport(px, 0, A.w - px, A.h);                                      // a cena fica a direita do painel
    const float aspect = static_cast<float>(A.w - px) / static_cast<float>(std::max(1, A.h));
    if (A.br_mode == 1) {
        if (!A.br_map_ok) { glViewport(0, 0, A.w, A.h); return; }
        OrbitCam c = A.br_cam;
        const int w0 = A.w; A.w = A.w - px;                                 // set_3d usa a proporcao da janela
        set_3d(c, 2.f, c.dist + 4000.f, &A.br_mapr.map());
        A.w = w0;
        glViewport(px, 0, A.w - px, A.h);                                   // set_3d volta a janela inteira
        A.br_mapr.draw(true, false);
        if (A.br_objects) { for (auto& L : A.br_map_actors) L->a.animate(static_cast<float>(A.t)); draw_actors(A.br_map_actors); }
        glDisable(GL_FOG);
        glViewport(0, 0, A.w, A.h);
        return;
    }
    if (!A.br_actor) { glViewport(0, 0, A.w, A.h); return; }
    Actor& a = A.br_actor->a;
    a.yaw = A.br_yaw;
    a.animate(static_cast<float>(A.t));
    // enquadra pela caixa da malha (centro e maior lado), nao pela altura: modelos de criatura e objetos tem a origem fora do meio
    float mn[3] = {0, 0, 0}, mx[3] = {0, 6, 0};
    bool have = false;
    for (const auto& pt : a.parts) { float a0[3], a1[3]; if (pt.scene.bounds(a0, a1)) { for (int k = 0; k < 3; ++k) { mn[k] = have ? std::min(mn[k], a0[k]) : a0[k]; mx[k] = have ? std::max(mx[k], a1[k]) : a1[k]; } have = true; } }
    const float sk = a.scale > 0 ? a.scale : 1.f;
    const float cx = (mn[0] + mx[0]) * 0.5f * sk, cy = (mn[1] + mx[1]) * 0.5f * sk, cz = (mn[2] + mx[2]) * 0.5f * sk;
    const float h = std::max(0.5f, std::max({mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]}) * sk);
    const float cyaw = std::cos(a.yaw), syaw = std::sin(a.yaw);
    a.pos[0] = -(cx * cyaw + cz * syaw); a.pos[1] = 0.f; a.pos[2] = -(-cx * syaw + cz * cyaw);   // gira em volta do meio da caixa
    const float fov = 35.f, dist = (h * 0.75f) / std::tan(fov * 0.5f * kPi / 180.f) * A.br_zoom;
    const float eye[3] = {0.f, cy + dist * std::sin(A.br_pitch), -dist * std::cos(A.br_pitch)}, tgt[3] = {0.f, cy, 0.f};
    const M4 P = perspective(fov, aspect, dist * 0.02f, dist * 8.f);
    const M4 V = look_at(eye, tgt);
    glMatrixMode(GL_PROJECTION); glLoadMatrixf(P.m); glMatrixMode(GL_MODELVIEW); glLoadMatrixf(V.m);
    glEnable(GL_DEPTH_TEST); glDisable(GL_FOG);
    actor_gl_draw(a, A.br_actor->g, A.menu_light, false);
    actor_gl_draw(a, A.br_actor->g, A.menu_light, true);
    glDisable(GL_DEPTH_TEST);
    glViewport(0, 0, A.w, A.h);
}
void draw_browser_text() {
    const std::uint8_t title[4] = {235, 200, 90, 255}, white[4] = {225, 225, 215, 255}, sel[4] = {255, 255, 140, 255}, grey[4] = {150, 150, 140, 255}, green[4] = {120, 230, 120, 255};
    const float L = br_left(), x0 = L + 10.f, x1 = L + kBrPanelW;
    A.gl->rect(x0 - 10.f, -4000.f, x1, 4768.f, 0.02f, 0.02f, 0.025f, 0.86f);
    A.gl->rect(x1, -4000.f, x1 + 2.f, 4768.f, 0.45f, 0.38f, 0.2f, 1.f);
    A.gl->text("Arial", 22, x0 + 4.f, 18.f, A.br_mode == 1 ? "MAP BROWSER" : "OBJECT BROWSER", title, 0);
    char b[256];
    if (A.br_mode == 0) {
        std::snprintf(b, sizeof b, "[Tab] %s  (%zu)", kBrCat[A.br_cat], A.br_all[A.br_cat].size());
        A.gl->text("Arial", 13, x0 + 4.f, 50.f, b, green, 0);
        A.gl->rect(x0, 72.f, x1 - 8.f, 94.f, 0.12f, 0.12f, 0.13f, 1.f);
        A.gl->text("Arial", 13, x0 + 6.f, 75.f, "Filter: " + A.br_filter + (std::fmod(A.t, 1.0) < 0.5 ? "_" : ""), white, 0);
    } else {
        std::snprintf(b, sizeof b, "%zu maps", A.br_list.size());
        A.gl->text("Arial", 13, x0 + 4.f, 50.f, b, green, 0);
    }
    std::snprintf(b, sizeof b, "%d / %zu", A.br_list.empty() ? 0 : A.br_sel + 1, A.br_list.size());
    A.gl->text("Arial", 12, x1 - 12.f, 97.f, b, grey, 2);
    const float list_y0 = 112.f, row = 18.f;
    for (int i = 0; i < kBrRows; ++i) {
        const int k = A.br_scroll + i;
        if (k >= static_cast<int>(A.br_list.size())) break;
        const float y = list_y0 + row * static_cast<float>(i);
        if (k == A.br_sel) A.gl->rect(x0, y, x1 - kBrSbW - 4.f, y + row - 1.f, 0.25f, 0.2f, 0.05f, 0.9f);
        A.gl->text("Arial", 13, x0 + 6.f, y + 1.f, br_fit(A.br_list[static_cast<std::size_t>(k)], 13.f, x1 - kBrSbW - 10.f - (x0 + 6.f)), k == A.br_sel ? sel : white, 0);
    }
    auto scrollbar = [&](int total, int vis, int sc, float y0, float h, bool active) {
        float t0, t1;
        if (!br_sb_geom(total, vis, sc, y0, h, t0, t1)) return;
        const float sx0 = x1 - kBrSbW - 2.f, sx1 = x1 - 2.f;
        A.gl->rect(sx0, y0, sx1, y0 + h, 0.10f, 0.09f, 0.07f, 1.f);                              // trilho
        A.gl->rect(sx0 + 1.f, t0, sx1 - 1.f, t1, active ? 0.85f : 0.62f, active ? 0.70f : 0.52f, active ? 0.30f : 0.22f, 1.f);   // puxador (latao)
        A.gl->rect(sx0 + 3.f, (t0 + t1) * 0.5f - 1.f, sx1 - 3.f, (t0 + t1) * 0.5f + 1.f, 0.25f, 0.2f, 0.08f, 1.f);
    };
    scrollbar(static_cast<int>(A.br_list.size()), kBrRows, A.br_scroll, list_y0, kBrRows * row, A.br_sb == 1);
    float y = list_y0 + kBrRows * row + 8.f;
    if (A.br_mode == 0) {
        std::snprintf(b, sizeof b, "ANIMATIONS (%zu)  [<-/->]", A.br_anims.size());
        A.gl->text("Arial", 14, x0 + 4.f, y, b, title, 0);
        y += 22.f;
        for (int i = 0; i < kBrAnimRows; ++i) {
            const int k = A.br_anim_scroll + i;
            if (k >= static_cast<int>(A.br_anims.size())) break;
            const float yy = y + row * static_cast<float>(i);
            if (k == A.br_anim) A.gl->rect(x0, yy, x1 - kBrSbW - 4.f, yy + row - 1.f, 0.25f, 0.2f, 0.05f, 0.9f);
            A.gl->text("Arial", 12, x0 + 6.f, yy + 1.f, br_fit(A.br_anims[static_cast<std::size_t>(k)], 12.f, x1 - kBrSbW - 10.f - (x0 + 6.f)), k == A.br_anim ? sel : grey, 0);
        }
        scrollbar(static_cast<int>(A.br_anims.size()), kBrAnimRows, A.br_anim_scroll, y, kBrAnimRows * row, A.br_sb == 2);
        if (A.br_anims.empty()) A.gl->text("Arial", 12, x0 + 6.f, y, "(static model)", grey, 0);
        const char* help = A.touch ? "Tap: choose  Drag a list: scroll  KEYBOARD: filter\nDrag: orbit  Pinch: zoom  SPIN / CATEGORY / BACK: buttons"   // v22.4
                                   : "Up/Down object  Left/Right animation  type = filter\nDrag: orbit  Wheel: zoom  Space: spin  Esc: menu";
        A.gl->text("Arial", 11, x0 + 4.f, 728.f, std::string(help).substr(0, std::string(help).find('\n')), grey, 0);
        A.gl->text("Arial", 11, x0 + 4.f, 744.f, std::string(help).substr(std::string(help).find('\n') + 1), grey, 0);
        // informacao do objeto, em cima da cena
        if (A.br_actor) {
            const Actor& a = A.br_actor->a;
            A.gl->text("Arial", 14, x1 + 16.f, 18.f, a.model + "  |  " + a.description, white, 0);
            if (!a.clip_name.empty()) A.gl->text("Arial", 12, x1 + 16.f, 38.f, a.clip_name, grey, 0);
        } else if (!A.br_err.empty()) A.gl->text("Arial", 14, x1 + 16.f, 18.f, "no drawable model: " + A.br_err, grey, 0);
    } else {
        if (A.touch) {                                                       // v22.4: ajuda do toque
            A.gl->text("Arial", 11, x0 + 4.f, 712.f, "Tap: choose map  Drag a list: scroll", grey, 0);
            A.gl->text("Arial", 11, x0 + 4.f, 728.f, std::string("Drag: turn  Two fingers: move  Pinch: zoom   objects ") + (A.br_objects ? "ON" : "OFF"), grey, 0);
            A.gl->text("Arial", 11, x0 + 4.f, 744.f, "PLAY: play this map   BACK: menu", grey, 0);
        } else {
            A.gl->text("Arial", 11, x0 + 4.f, 712.f, "Up/Down map  WASD / right-drag: move  Q/E / left-drag: turn", grey, 0);
            A.gl->text("Arial", 11, x0 + 4.f, 728.f, std::string("Wheel: zoom   O: objects ") + (A.br_objects ? "ON" : "OFF") + "   Enter: play this map", grey, 0);
            A.gl->text("Arial", 11, x0 + 4.f, 744.f, "Esc: menu", grey, 0);
        }
        if (A.br_map_ok) { std::snprintf(b, sizeof b, "%s  |  %zu entities  |  %zu triangles", A.br_map_loaded.c_str(), A.br_mapr.map().entities.size(), A.br_mapr.map().triangle_count()); A.gl->text("Arial", 14, x1 + 16.f, 18.f, b, white, 0); }
        else if (!A.br_err.empty()) A.gl->text("Arial", 14, x1 + 16.f, 18.f, A.br_err, grey, 0);
    }
}

// ================================================================================================ diagnostico automatico (v22.1)
// Sempre ligado (sem modo especial): o log logs\f3vb_log_<data>.txt registra sozinho
//   - sistema: Windows, processador, memoria, monitor; placa de video (GL_VENDOR/RENDERER/VERSION), MSAA, anisotropico;
//   - cores do menu medidas na tela (uma vez, com o vagao parado) para comparar placas de video (docs/CORES_MENU.md);
//   - por mapa: entidades, chao, colisao, atores, animacoes, armas e times; fps a cada 30 s; erros do OpenGL;
//   - fisica: cada ragdoll (corpos, escala) e qualquer NaN; mortes, ataques, portas, viagens, inventario;
//   - TRAVAMENTO (crash): o tipo da excecao, o endereco, o modulo e o estado do jogo vao para o log e para logs\crash_<data>.txt,
//     junto com um minidump (logs\crash_<data>.dmp, pelo dbghelp.dll do proprio Windows), para eu achar a linha.
namespace {
#ifdef _WIN32
std::string g_crash_dir;
// v23.1: a pilha no momento do travamento (x64: tabelas de desenrolar do proprio .exe/.dll), como "modulo+deslocamento" de cada
// chamada: com o F3VB.map da compilacao da para achar a funcao. A pilha ainda esta inteira aqui (o filtro roda antes de desenrolar).
std::string crash_stack(const CONTEXT* c0) {
    std::string out;
#if defined(__x86_64__) || defined(_M_X64)
    if (!c0) return out;
    CONTEXT c = *c0;
    for (int i = 0; i < 40 && c.Rip; ++i) {
        HMODULE m = nullptr; wchar_t mn[MAX_PATH] = L"?";
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(c.Rip), &m))
            GetModuleFileNameW(m, mn, MAX_PATH);
        std::string name = narrow(mn);
        const std::size_t sl = name.find_last_of("\\/");
        if (sl != std::string::npos) name = name.substr(sl + 1);
        char b[200];
        std::snprintf(b, sizeof b, " %s+0x%llX", name.c_str(), static_cast<unsigned long long>(c.Rip - reinterpret_cast<DWORD64>(m)));
        out += b;
        DWORD64 base = 0;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
        if (!f) {                                                     // funcao folha: o endereco de volta esta no topo da pilha
            if (!c.Rsp) break;
            c.Rip = *reinterpret_cast<const DWORD64*>(c.Rsp);
            c.Rsp += 8;
            continue;
        }
        void* handler_data = nullptr;
        DWORD64 frame = 0;
        RtlVirtualUnwind(0 /*UNW_FLAG_NHANDLER*/, base, c.Rip, f, &c, &handler_data, &frame, nullptr);
    }
#else
    (void)c0;
#endif
    return out;
}
// v23.1: excecao do C++ na primeira chance (antes de alguem pegar): registra a pilha DO LANCAMENTO das 4 primeiras (o filtro de
// travamento so veria a pilha do relancamento). So escreve no log; nao muda nada.
LONG WINAPI first_chance(EXCEPTION_POINTERS* ep) {
    static int n = 0;
    if (ep && ep->ExceptionRecord && ep->ExceptionRecord->ExceptionCode == 0x20474343 && n < 4) {
        ++n;
        LOGF("excecao do C++ lancada (primeira chance %d): pilha:%s", n, crash_stack(ep->ContextRecord).c_str());
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
LONG WINAPI crash_filter(EXCEPTION_POINTERS* ep) {
    SYSTEMTIME st; GetLocalTime(&st);
    char stamp[40]; std::snprintf(stamp, sizeof stamp, "%02d-%02d-%02d_%02d-%02d-%02d", st.wMonth, st.wDay, st.wYear % 100, st.wHour, st.wMinute, st.wSecond);
    const DWORD code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
    void* addr = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : nullptr;
    HMODULE mod = nullptr; wchar_t modname[MAX_PATH] = L"?";
    if (addr && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(addr), &mod)) GetModuleFileNameW(mod, modname, MAX_PATH);
    const unsigned long long off = mod ? static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(addr) - reinterpret_cast<std::uintptr_t>(mod)) : 0;
    const char* what = code == EXCEPTION_ACCESS_VIOLATION ? "acesso invalido a memoria" : code == EXCEPTION_STACK_OVERFLOW ? "estouro de pilha" :
                       code == EXCEPTION_INT_DIVIDE_BY_ZERO ? "divisao por zero" : code == 0xE06D7363 ? "excecao C++ nao tratada" : "excecao";
    LOGF("CRASH: %s (codigo 0x%08lX) em %s+0x%llX | modo %d | mapa %s | atores %zu | ultimo aviso: %s", what, code, narrow(modname).c_str(), off,
         static_cast<int>(A.mode), A.game_ok ? A.game_map.map().name.c_str() : "-", A.game_actors.size(), A.toast.c_str());
    const std::string stack = crash_stack(ep ? ep->ContextRecord : nullptr);
    LOGF("CRASH: pilha:%s", stack.c_str());
    const std::string base = path_join(g_crash_dir, std::string("crash_") + stamp);
    if (FILE* f = _wfopen(widen(base + ".txt").c_str(), L"wb")) {
        std::fprintf(f, "F3VB Engine - travamento\r\n%s (0x%08lX)\r\nmodulo: %s +0x%llX\r\nmodo %d, mapa %s\r\npilha:%s\r\nmande este arquivo, o .dmp e o f3vb_log junto.\r\n",
                     what, code, narrow(modname).c_str(), off, static_cast<int>(A.mode), A.game_ok ? A.game_map.map().name.c_str() : "-", stack.c_str());
        std::fclose(f);
    }
    if (HMODULE dbg = LoadLibraryW(L"dbghelp.dll")) {            // minidump: DLL do proprio Windows (nada de fora)
        using Fn = BOOL(WINAPI*)(HANDLE, DWORD, HANDLE, int, void*, void*, void*);
        if (auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(dbg, "MiniDumpWriteDump")))) {
            HANDLE h = CreateFileW(widen(base + ".dmp").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                struct { DWORD tid; EXCEPTION_POINTERS* ep; BOOL client; } info{GetCurrentThreadId(), ep, FALSE};
                fn(GetCurrentProcess(), GetCurrentProcessId(), h, 0 /*MiniDumpNormal*/, &info, nullptr, nullptr);
                CloseHandle(h);
                LOGF("CRASH: minidump gravado em %s.dmp", base.c_str());
            }
        }
    }
    if (!A.autotest)                                            // v23.1: no autoteste a caixa prenderia o processo
        MessageBoxW(nullptr, widen("O F3VB Engine travou (" + std::string(what) + ").\nO log e o arquivo de travamento estao na pasta logs.").c_str(), L"F3VB Engine", MB_OK | MB_ICONERROR);
    return EXCEPTION_EXECUTE_HANDLER;
}
// v23.4: o OpenGL travava no PC do autor sem deixar crash_*.txt. Saidas que o filtro acima NAO ve: abort(), std::terminate
// (excecao fora de try / noexcept), chamada de funcao virtual pura e parametro invalido do CRT. Todas viram um registro igual.
// E alguns drivers trocam o filtro de travamento do processo quando o contexto e criado: rearm_crash_filter() o poe de volta
// depois do gfx::init e no comeco de cada carregamento de mapa.
[[noreturn]] void fatal_exit(const char* what) {
    LOGF("CRASH: %s | modo %d | carregando %s", what, static_cast<int>(A.mode), A.pending_map.empty() ? "-" : A.pending_map.c_str());
    EXCEPTION_RECORD er{}; er.ExceptionCode = 0xE0F3B000u;   // (codigo proprio: saida fatal sem excecao)
    CONTEXT c{}; RtlCaptureContext(&c);
    EXCEPTION_POINTERS ep{&er, &c};
    crash_filter(&ep);
    TerminateProcess(GetCurrentProcess(), 3);
    for (;;) {}
}
void on_abort_signal(int) { fatal_exit("abort() (sinal SIGABRT)"); }
void install_fatal_handlers() {
    std::set_terminate([] { fatal_exit("std::terminate (excecao do C++ sem tratamento)"); });
    std::signal(SIGABRT, on_abort_signal);
    _set_purecall_handler([] { fatal_exit("chamada de funcao virtual pura"); });
    _set_invalid_parameter_handler([](const wchar_t*, const wchar_t*, const wchar_t*, unsigned, std::uintptr_t) { fatal_exit("parametro invalido no CRT"); });
}
void rearm_crash_filter(const char* where) {
    LPTOP_LEVEL_EXCEPTION_FILTER prev = SetUnhandledExceptionFilter(crash_filter);
    if (prev && prev != crash_filter) LOGF("travamento: o filtro do jogo tinha sido trocado (%s); posto de volta", where);
}
void log_system_info() {
    OSVERSIONINFOEXW ov{}; ov.dwOSVersionInfoSize = sizeof ov;
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOEXW*);
    if (HMODULE nt = GetModuleHandleW(L"ntdll.dll")) if (auto fn = reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void*>(GetProcAddress(nt, "RtlGetVersion")))) fn(&ov);
    SYSTEM_INFO si{}; GetNativeSystemInfo(&si);
    MEMORYSTATUSEX ms{}; ms.dwLength = sizeof ms; GlobalMemoryStatusEx(&ms);
    const bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
    LOGF("sistema: Windows %lu.%lu build %lu%s | %lu nucleos (%s) | memoria %.1f GB (livre %.1f GB) | monitor %dx%d",
         ov.dwMajorVersion, ov.dwMinorVersion, ov.dwBuildNumber, wine ? " (wine)" : "", si.dwNumberOfProcessors,
         si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ? "x64" : si.wProcessorArchitecture == 12 ? "ARM64" : "outro",
         static_cast<double>(ms.ullTotalPhys) / 1073741824.0, static_cast<double>(ms.ullAvailPhys) / 1073741824.0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
}
#else
std::string g_crash_dir;
// v22.3: Linux: o mesmo registro de travamento por sinal (SIGSEGV, SIGFPE, SIGILL, SIGBUS, SIGABRT): log + logs/crash_<data>.txt com a
// pilha (backtrace da glibc, so com o que o sistema ja tem)
void crash_signal(int sig) {
    SYSTEMTIME st; GetLocalTime(&st);
    char stamp[40]; std::snprintf(stamp, sizeof stamp, "%02d-%02d-%02d_%02d-%02d-%02d", st.wMonth, st.wDay, st.wYear % 100, st.wHour, st.wMinute, st.wSecond);
    const char* what = sig == SIGSEGV ? "acesso invalido a memoria" : sig == SIGFPE ? "erro de ponto flutuante / divisao por zero" : sig == SIGILL ? "instrucao invalida" :
                       sig == SIGBUS ? "erro de barramento" : sig == SIGABRT ? "abort (excecao C++ nao tratada?)" : "sinal";
    LOGF("CRASH: %s (sinal %d) | modo %d | mapa %s | atores %zu | ultimo aviso: %s", what, sig, static_cast<int>(A.mode), A.game_ok ? A.game_map.map().name.c_str() : "-",
         A.game_actors.size(), A.toast.c_str());
    const std::string base = path_join(g_crash_dir, std::string("crash_") + stamp);
    if (FILE* f = std::fopen((base + ".txt").c_str(), "wb")) {
        std::fprintf(f, "F3VB Engine - travamento\n%s (sinal %d)\nmodo %d, mapa %s\npilha:\n", what, sig, static_cast<int>(A.mode), A.game_ok ? A.game_map.map().name.c_str() : "-");
#if defined(__ANDROID__)
        {   // v24: a pilha no Android (modulo + endereco dentro dele): da para achar a linha com o llvm-symbolizer e a .so com simbolos
            struct St { FILE* f; int n; } st{f, 0};
            _Unwind_Backtrace([](_Unwind_Context* c, void* p) -> _Unwind_Reason_Code {
                St& s = *static_cast<St*>(p); const std::uintptr_t pc = _Unwind_GetIP(c); Dl_info i{};
                if (pc && dladdr(reinterpret_cast<void*>(pc), &i) && i.dli_fname) std::fprintf(s.f, "#%02d %s + 0x%zx %s\n", s.n, i.dli_fname, static_cast<std::size_t>(pc - reinterpret_cast<std::uintptr_t>(i.dli_fbase)), i.dli_sname ? i.dli_sname : "");
                else std::fprintf(s.f, "#%02d 0x%zx\n", s.n, static_cast<std::size_t>(pc));
                return ++s.n < 48 ? _URC_NO_REASON : _URC_END_OF_STACK;
            }, &st);
            LOGF("CRASH: pilha gravada em %s.txt (%d niveis)", base.c_str(), st.n);
        }
#endif
#if !defined(__ANDROID__)
        void* fr[64]; const int n = backtrace(fr, 64);
        std::fflush(f); backtrace_symbols_fd(fr, n, fileno(f));
#endif
        std::fclose(f);
    }
    std::fprintf(stderr, "O F3VB Engine travou (%s). O log e o arquivo de travamento estao na pasta logs.\n", what);
    std::signal(sig, SIG_DFL); std::raise(sig);
}
void log_system_info() {
    utsname u{}; uname(&u);
    long total = 0, avail = 0;
    if (FILE* f = std::fopen("/proc/meminfo", "rb")) { char ln[256]; while (std::fgets(ln, sizeof ln, f)) { std::sscanf(ln, "MemTotal: %ld kB", &total); std::sscanf(ln, "MemAvailable: %ld kB", &avail); } std::fclose(f); }
    std::string distro = "?";
    if (FILE* f = std::fopen("/etc/os-release", "rb")) { char ln[256]; while (std::fgets(ln, sizeof ln, f)) if (!std::strncmp(ln, "PRETTY_NAME=", 12)) { distro = ln + 12; while (!distro.empty() && (distro.back() == '\n' || distro.back() == '"')) distro.pop_back(); if (!distro.empty() && distro[0] == '"') distro.erase(0, 1); } std::fclose(f); }
#ifdef __ANDROID__
    distro = "Android";
#endif
#ifdef __ANDROID__
    const char* sess = "Android (NativeActivity)";
#else
    const char* sess = std::getenv("WAYLAND_DISPLAY") ? "Wayland (XWayland)" : "X11";
#endif
    LOGF("sistema: Linux %s %s (%s) | %ld nucleos | memoria %.1f GB (livre %.1f GB) | sessao %s", u.release, u.machine, distro.c_str(), sysconf(_SC_NPROCESSORS_ONLN),
         static_cast<double>(total) / 1048576.0, static_cast<double>(avail) / 1048576.0,  sess);
}
#endif
}  // namespace
void diag_tick() {
    static bool colors_done = false; static double menu_since = -1;
    if (A.mode == Mode::MainMenu) { if (menu_since < 0) menu_since = A.t; }
    else menu_since = -1;
    if (!colors_done && menu_since >= 0 && A.t - menu_since > 10.0) {      // vagao ja parado (9,33 s de chegada)
        colors_done = true;
        LOGF("diagnostico: %s | janela %dx%d", at_colors().c_str(), A.w, A.h);
        {   // v22.3: foto do menu em logs\menu_<data>.bmp (comparar a 1a e a 2a abertura: "personagens mais escuros/envelhecidos")
            std::vector<std::uint8_t> px(static_cast<std::size_t>(A.w) * A.h * 3);
            glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadBuffer(GL_FRONT);
            glReadPixels(0, 0, A.w, A.h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
            glReadBuffer(GL_BACK);
            SYSTEMTIME st; GetLocalTime(&st);
            char nm[64]; std::snprintf(nm, sizeof nm, "menu_%02d-%02d-%02d_%02d-%02d-%02d.bmp", st.wMonth, st.wDay, st.wYear % 100, st.wHour, st.wMinute, st.wSecond);
            write_bmp24(path_join(path_join(A.exe, "logs"), nm), A.w, A.h, px);
            LOGF("diagnostico: foto do menu em logs\\%s (luz dos personagens do menu: ambiente %.2f %.2f %.2f, sol %.2f %.2f %.2f)", nm,
                 A.menu_light.ambient[0], A.menu_light.ambient[1], A.menu_light.ambient[2], A.menu_light.diffuse[0], A.menu_light.diffuse[1], A.menu_light.diffuse[2]);
        }
    }
    static bool nan_logged = false;
    for (const auto& L : A.game_actors) if (L->rag && !L->rag->active && !nan_logged && L->dead) {
        if (!L->rag->r.Finite()) { LOGF("diagnostico: ragdoll de %s saiu do finito (NaN): ficou a ultima pose boa", L->name.c_str()); nan_logged = true; }
    }
}

}  // namespace (fim do anonimo grande)

// v22.3: um so "main" para os dois sistemas. O que e do Windows (classe de janela, WGL, laco PeekMessage) e o que e do Linux
// (X11/GLX em platform_x11.cpp) ficam nos #ifdef; o jogo inteiro (wnd_proc, update, render) e o mesmo.
#ifdef _WIN32
int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int show) {
#else
int main(int argc, char** argv) {
    set_command_line(argc, argv);
    HINSTANCE inst = nullptr;
#endif
    A.inst = inst;
    A.exe = exe_dir_utf8();
    A.config_path = path_join(A.exe, "F3VB.ini");
    open_log();
    g_crash_dir = path_join(A.exe, "logs");
#ifdef _WIN32
    SetUnhandledExceptionFilter(crash_filter);
    AddVectoredExceptionHandler(1, first_chance);              // v23.1                 // v22.1: travamento vai para o log + crash_<data>.txt/.dmp
    install_fatal_handlers();                                  // v23.4: abort / std::terminate / chamada pura / parametro invalido
#else
    for (int sg : {SIGSEGV, SIGFPE, SIGILL, SIGBUS, SIGABRT}) std::signal(sg, crash_signal);
#endif
    log_system_info();
    const std::vector<std::string> args = command_line_args();
    std::string argline;
    for (const std::string& a : args) argline += " \"" + a + "\"";
    LOGF("%s | exe em %s | argumentos:%s", kVersion, A.exe.c_str(), argline.empty() ? " (nenhum)" : argline.c_str());
    A.cfg.load(A.config_path);
    {   // v22: opcoes novas aparecem no F3VB.ini com o valor padrao, para a pessoa so trocar o numero/texto
        bool add = false;
        auto def = [&](const char* k, const char* v) { if (A.cfg.values.find(k) == A.cfg.values.end()) { A.cfg.values[k] = v; add = true; } };
        def("Language", "en");      // en = ingles (original) | pt = portugues do Brasil (lang\pt-BR.txt)
        def("Ragdoll", "0");        // 0 = morte com a animacao original | 1 = ragdoll (fisica do RPGGL) na morte dos NPCs
        def("MenuLogo", "left");    // v22.1: logo F3 do menu: left (canto inferior esquerdo) | right (como o original)
        def("Renderer", "vulkan");  // v23.6: vulkan (padrao) | d3d12 (so Windows); o OpenGL saiu
        def("FogOfWar", "1"); def("SpeechInFog", "1");
        def("Effects", "1"); def("Weather", "none"); def("FirstPersonFOV", "70");   // v22.3
#if defined(__ANDROID__)
        def("TouchControls", "1");  // v22.4: botoes de toque na tela
#else
        def("TouchControls", "0");
#endif
        {   // v22.2: arquivos antigos tinham o cabecalho em portugues: regrava em ingles uma vez
            std::vector<std::uint8_t> raw;
            if (read_file_bytes(A.config_path, raw) && std::string(raw.begin(), raw.end()).find("configuracao") != std::string::npos) add = true;
        }
        if (add) save_settings();
    }
    A.touch = setting("TouchControls", 0.f) > 0.5f;   // v22.4
    LOGF("renderer pedido: %s", gfx::api_key(requested_api()));     // v23.1: um binario so; a API abre em setup_gl
    bool check = false, skip_menu = false, open_chargen = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--check") check = true;
        else if (args[i] == "--skip-menu") skip_menu = true;
        else if (args[i] == "--chargen") open_chargen = true;
        else if (args[i] == "--navegador") A.start_browser = true;
        else if (args[i] == "--tactics") { A.want_tactics = true; if (i + 1 < args.size() && args[i + 1].find(".mis") != std::string::npos) A.ft_start = args[++i]; }   // v24: abre direto (e o mapa)
        else if (args[i] == "--tactics-teste") { A.want_tactics = true; A.ft_test = 1; }
        else if (args[i] == "--tactics-telas") { A.want_tactics = true; A.ft_test = 3; }   // v24.2: uma foto de cada tela da interface original
        else if (args[i] == "--tactics-rede" && i + 1 < args.size()) { A.want_tactics = true; A.ft_test = 4; A.ft_net = args[++i]; }   // v24.3: teste da rede com dois programas
        else if (args[i] == "--vb-rede" && i + 1 < args.size()) A.net_test = args[++i];      // v24.3: teste da rede com dois programas
        else if (args[i] == "--tactics-dir" && i + 1 < args.size()) A.cfg.values["TacticsFolder"] = args[++i];
        else if (args[i] == "--teste-crash") { LOGF("teste do registro de travamento: forcando um acesso invalido"); volatile int* z = nullptr; *z = 1; }
        else if (args[i] == "--autoteste") { A.autotest = true; LOGF("modo autoteste"); }              // teste: abre direto a criacao de personagem
        else if (args[i] == "--map" && i + 1 < args.size()) A.start_map_override = args[++i];
        else if (args[i] == "--pos" && i + 2 < args.size()) { A.start_pos[0] = static_cast<float>(std::atof(args[i + 1].c_str())); A.start_pos[1] = static_cast<float>(std::atof(args[i + 2].c_str())); A.start_pos_set = true; i += 2; }
    }
#ifdef _WIN32
    // v24.2: a demo so e pedida logo de cara quando o jogo vai direto para o Van Buren. Com o launcher ou o Tactics, ela pode faltar (antes, no
    // Windows, quem so tinha o Tactics nao passava do seletor de pasta)
    bool need_demo = check || setting("ShowLauncher", 1.f) < 0.5f; bool setup = false;
    for (const std::string& a : args) { if (a == "--setup" || a == "--configurar") setup = true; if (a == "--no-launcher" || a == "--vb-rede" || a == "--autoteste" || a == "--skip-menu" || a == "--map" || a == "--navegador" || a == "--chargen") need_demo = true; }
    if (setup || A.want_tactics || (need_demo && args.empty() && A.cfg.get("LastGame") == "tactics")) need_demo = check;
    if (!open_source(args, need_demo)) {
        if (need_demo) { LOGF("nenhuma demo escolhida: encerrando"); return 1; }
        LOGF("sem a demo do Van Buren: o launcher e o Tactics funcionam assim mesmo");
    }
#else
    // v22.4.1: no Linux/Android a escolha da pasta e uma tela do jogo (run_folder_picker), aberta depois da janela
    const bool have_demo = open_source(args, false);
    if (!have_demo) LOGF("demo nao encontrada (--demo, F3VB.ini, F3VB_DEMO_DIR): o seletor de pasta vai abrir na tela");
    if (!have_demo && check) { LOGF("--check sem a demo: use --demo <pasta>"); return 1; }
#endif
    if (A.vfs.is_open()) LOGF("lendo de: %s (%s) | %zu recursos em %zu .grp", A.vfs.root().c_str(), A.vfs.demo_mode() ? "demo original, .grp inteiros" : "copia extraida", A.vfs.size(), A.vfs.packs().size());
    if (check) return run_check();

#ifdef _WIN32
    // janela: 80% do monitor, qualquer proporcao (3D ocupa tudo; a interface 4:3 fica centrada)
    WNDCLASSW wc;
    std::memset(&wc, 0, sizeof wc);
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    wc.lpszClassName = L"F3VBGameWnd";
    wc.hIcon = LoadIconW(wc.hInstance ? wc.hInstance : GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));   // v21: logo do F3VB Engine (res/f3vb.rc)
    if (!RegisterClassW(&wc)) return 1;
    // v20: a janela cabe SEMPRE na area de trabalho do monitor (sem a barra de tarefas) e abre centralizada.
    // No v19/v20-teste a janela salva podia ser maior que a area util e a barra de acoes ficava cortada embaixo.
    RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    RECT frame = {0, 0, 0, 0};
    AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);                 // bordas + titulo (valores negativos/positivos)
    const int work_w = static_cast<int>(work.right - work.left), work_h = static_cast<int>(work.bottom - work.top);
    const int max_cw = work_w - static_cast<int>(frame.right - frame.left);
    const int max_ch = work_h - static_cast<int>(frame.bottom - frame.top);
    A.w = static_cast<int>(setting("WindowWidth", work_w * 0.8f));
    A.h = static_cast<int>(setting("WindowHeight", work_h * 0.8f));
    A.w = std::max(800, std::min(A.w, max_cw));
    A.h = std::max(600, std::min(A.h, max_ch));
    // v22.3: janela "esticada" ao abrir (o tamanho salvo da ultima vez podia ser uma faixa, ex.: 1904x600): proporcao fora de 1,25..2,4 volta ao padrao
    if (static_cast<float>(A.w) / static_cast<float>(A.h) > 2.4f || static_cast<float>(A.w) / static_cast<float>(A.h) < 1.25f) {
        LOGF("janela: tamanho salvo %dx%d fora de proporcao; voltando ao padrao", A.w, A.h);
        A.w = std::min(max_cw, static_cast<int>(work_w * 0.8f)); A.h = std::min(max_ch, static_cast<int>(work_h * 0.8f));
    }
    RECT r = {0, 0, A.w, A.h};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    const int ww = static_cast<int>(r.right - r.left), wh = static_cast<int>(r.bottom - r.top);
    const int wx = static_cast<int>(work.left) + std::max(0, (work_w - ww) / 2);
    const int wy = static_cast<int>(work.top) + std::max(0, (work_h - wh) / 2);
    A.hwnd = CreateWindowExW(0, wc.lpszClassName, widen(std::string(kVersion) + " - " + tr("Van Buren (demo técnica)")).c_str(), WS_OVERLAPPEDWINDOW, wx, wy, ww, wh,
                             nullptr, nullptr, inst, nullptr);
    if (!A.hwnd) return 1;
#else
    // v22.3: Linux: janela X11 (tamanho do F3VB.ini, proporcao 1,25..2,4 como no Windows) + contexto GLX de compatibilidade
    A.w = std::max(800, static_cast<int>(setting("WindowWidth", 1280.f)));
    A.h = std::max(600, static_cast<int>(setting("WindowHeight", 800.f)));
    if (static_cast<float>(A.w) / static_cast<float>(A.h) > 2.4f || static_cast<float>(A.w) / static_cast<float>(A.h) < 1.25f) { A.w = 1280; A.h = 800; }
    // v23.1: a janela nasce em setup_gl (open_graphics), com a API escolhida
#endif
    if (!setup_gl(inst)) { box(tr("Não consegui abrir a parte gráfica (Vulkan/Direct3D 12) nesta placa de vídeo. Veja o log."), MB_OK | MB_ICONERROR); return 1; }
#ifndef _WIN32
    LOGF("janela %dx%d | MSAA %dx", A.w, A.h, A.msaa);
#endif
    A.gl = std::make_unique<GuiGL>(A.ui);
#if defined(__ANDROID__)
    f3v_posix::set_touch_hook([](int id, int ph, float x, float y) { return vpad_touch(id, ph, x, y); });   // v24
#endif
#ifdef _WIN32
    ShowWindow(A.hwnd, (!A.fullscreen && setting("WindowMaximized", 0.f) > 0.5f) ? SW_SHOWMAXIMIZED : show);   // v22.3: volta maximizada se fechou maximizada
    UpdateWindow(A.hwnd);
    { RECT cr; GetClientRect(A.hwnd, &cr); if (cr.right > 0 && cr.bottom > 0) { A.w = cr.right; A.h = cr.bottom; } }   // tamanho real ja no 1o quadro
#else
    f3v_posix::pump_events(wnd_proc);
#endif
    // v23: tela de pre-configuracao (antes do menu). Pulada nos modos de teste/ferramenta e com ShowLauncher=0; --setup forca.
    bool show_launcher = setting("ShowLauncher", 1.f) > 0.5f;
    for (const std::string& a : args) {
        if (a == "--setup" || a == "--configurar") { show_launcher = true; break; }
        if (a == "--no-launcher" || a == "--vb-rede" || a == "--autoteste" || a == "--skip-menu" || a == "--map" || a == "--navegador" || a == "--chargen" || a.rfind("--tactics", 0) == 0) show_launcher = false;
    }
    // v24.1: sem launcher vale o ultimo jogo escolhido (LastGame); --tactics e --map mandam mais
    if (!show_launcher && !A.want_tactics && A.cfg.get("LastGame") == "tactics" && !skip_menu && !A.autotest && !A.start_browser && !open_chargen) { bool plain = true; for (const std::string& a : args) plain &= a != "--no-launcher"; A.want_tactics = plain; }
#ifndef _WIN32
    if (!have_demo && !show_launcher && !A.want_tactics) {
        if (!run_folder_picker()) { LOGF("nenhuma demo escolhida: encerrando"); f3v_posix::destroy_window(); return 1; }
        LOGF("lendo de: %s | %zu recursos em %zu .grp", A.vfs.root().c_str(), A.vfs.size(), A.vfs.packs().size());
    }
#endif
    if (show_launcher) {
        const bool asked = A.want_tactics;                          // --setup --tactics
        const int lr = run_launcher();
        (void)asked;
        if (lr == 0) {
            LOGF("pre-configuracao: saiu sem jogar");
#ifndef _WIN32
            f3v_posix::destroy_window();
#endif
            return 0;
        }
        if (lr == 2 && restart_game(args)) return 0;                // Windows: o processo novo ja abriu; Linux: execv nao volta
        if (A.vfs.is_open()) LOGF("lendo de: %s | %zu recursos em %zu .grp", A.vfs.root().c_str(), A.vfs.size(), A.vfs.packs().size());
    }
    if (setting("Fullscreen", 0.f) > 0.5f) toggle_fullscreen();
    if (A.want_tactics) load_core();
    else {
        load_van_buren();
        // abertura como no original: logo da Interplay e da Black Isle (F3VB.ini: StartupMovies=0 desliga; o F3.ini da demo tem
        // "enable startup movies = 1")
        if (A.start_browser) enter_browser();                    // v22.1: F3VB.exe --navegador
        else if (open_chargen) { skip_menu = false; enter_mainmenu(); new_character(); enter_chargen(false); }
        else if (!skip_menu && (A.autotest || setting("StartupMovies", 1.f) > 0.5f)) play_videos({"IPlogo.mve", "BISlogo.mve"}, [] { enter_mainmenu(); });
        if (skip_menu) { new_character(); start_loading(A.game_map_name); }
    }
    QueryPerformanceFrequency(&A.freq);
    QueryPerformanceCounter(&A.last);
    bool run = true;
    while (run) {
#ifdef _WIN32
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { run = false; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
#else
        run = f3v_posix::pump_events(wnd_proc);
#endif
        if (!run) break;
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        double dt = static_cast<double>(now.QuadPart - A.last.QuadPart) / static_cast<double>(A.freq.QuadPart);
        A.last = now;
        if (dt > 0.25) dt = 0.25;
        A.t += dt; ++A.total_frames; A.heartbeat += dt; A.fps_acc += dt; ++A.frames;
        if (A.fps_acc >= 0.5) { A.fps = A.frames / A.fps_acc; A.fps_acc = 0; A.frames = 0; }
        if (A.heartbeat >= 30.0) {
            // v21: estado completo a cada 30 s: fps, pico do som que saiu, personagens animando/vivos, erros do OpenGL
            A.heartbeat = 0;
            int anim = 0, alive = 0;
            for (const auto& L : (A.mode == Mode::Game ? A.game_actors : A.menu_actors)) { if (L->a.clip_index[AN_IDLE] >= 0) ++anim; if (L->creature && !L->dead) ++alive; }
            const GLenum ge = glGetError();
            LOGF("estado | modo %d | fps %.0f | %s | som: pico %d | atores animados %d, vivos %d | erro grafico %s", static_cast<int>(A.mode), A.fps,
                 A.mode == Mode::Game ? A.game_map.map().name.c_str() : "-", A.audio.take_peak(), anim, alive, ge == GL_NO_ERROR ? "sem erro" : "ERRO");
            const gfx::Stats gs = gfx::last_stats();                 // v24
            LOGF("grafico | %zu desenhos, %zu mil triangulos, %zu fora da camera, %zu passadas de envio, %zu pipelines | escala %.0f%% | lotes do mapa %zu/%zu", gs.draws, gs.tris / 1000, gs.culled, gs.executes, gs.pipelines,
                 static_cast<double>(gfx::render_scale() * 100.f), A.game_map.lists_drawn(), A.game_map.lists_total());
            const ActorGLStats as = actor_gl_take_stats(); static unsigned long long fr0 = 0; const double nf = static_cast<double>(std::max<unsigned long long>(1, A.total_frames - fr0)); fr0 = A.total_frames;      // v24.1
            LOGF("personagens | por quadro: %.1f malhas animadas pela placa, %.1f pela CPU, %.1f mil triangulos, %.2f ms de CPU | niveis de detalhe %zu/%zu/%zu | montagem %.0f ms", static_cast<double>(as.gpu) / nf, static_cast<double>(as.cpu) / nf,
                 static_cast<double>(as.tris) / nf / 1000.0, as.ms / nf, as.lod[0], as.lod[1], as.lod[2], as.build_ms);
        }
        try {
            update_hover();
            update(dt);
            render();
            gfx_mark_end();                                            // v24: em qualquer tela (videos, menu, Tactics)
            if (A.want_launcher && !back_to_launcher(args)) break;
        } catch (const std::exception& e) {
            // v23.1: uma excecao do C++ escapando do quadro: o registro de travamento so ve o codigo (0x20474343); aqui fica o tipo e o texto
            LOGF("CRASH: excecao do C++ no quadro: %s (%s) | modo %d", e.what(), typeid(e).name(), static_cast<int>(A.mode));
            throw;
        }
        if (setting("VSync", 1.f) < 0.5f) Sleep(0);
    }
    if (!A.fullscreen) {   // v22.3: maximizada/minimizada nao grava o tamanho (grava so "WindowMaximized"); faixas finas nao sao gravadas
#ifdef _WIN32
        const bool maxed = IsZoomed(A.hwnd) != 0, mini = IsIconic(A.hwnd) != 0;
        RECT wr; GetClientRect(A.hwnd, &wr);
#else
        const bool maxed = f3v_posix::maximized(), mini = false;
        RECT wr{0, 0, A.w, A.h};
#endif
        if (!mini) set_setting("WindowMaximized", maxed ? 1.f : 0.f);
        if (!maxed && !mini && wr.right > 200 && wr.bottom > 150 && static_cast<float>(wr.right) / static_cast<float>(wr.bottom) <= 2.4f && static_cast<float>(wr.right) / static_cast<float>(wr.bottom) >= 1.25f) {
            set_setting("WindowWidth", static_cast<float>(wr.right)); set_setting("WindowHeight", static_cast<float>(wr.bottom));
        }
    }
    save_settings();
    A.audio.shutdown();
    A.ft.reset();
    A.gl->release();
    A.bink_cancel = true; if (A.bink_th.joinable()) A.bink_th.join();
    if (A.video_conv.joinable()) A.video_conv.join();      // v23: conversao dos videos em andamento
    A.video.stop();
    A.video.release_gl();
    release_actors(A.menu_actors);
    release_actors(A.game_actors);
    A.menu_map.release();
    A.game_map.release();
    LOGF("sessao encerrada normalmente");
#ifdef _WIN32
    if (A.hdc) ReleaseDC(A.hwnd, A.hdc);
#else
    f3v_posix::destroy_window();
#endif
    return 0;
}
