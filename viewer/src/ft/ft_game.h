// v24: o Fallout Tactics jogavel dentro do F3VB (EXPERIMENTAL): desenho isometrico, HUD, mochila, saque, escolha de cena e controles.
// O mundo (regras, IA, colisao) fica em ft_world.*, os arquivos em ft_data.*. Codigo NOSSO (nada do FreeFT, que e GPL-3).
// Usa a mesma frente grafica do jogo (GL/gl.h -> Vulkan / Direct3D 12) e a mesma interface de texto (GuiGL).
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "ft_campaign.h"
#include "ft_net.h"
#include "ft_world.h"

namespace f3v { class GuiGL; }

namespace ft {

struct Quad { float x0, y0, x1, y1; int tex; float u0, v0, u1, v1; std::uint8_t c[4]; std::uint8_t k[4] = {255, 255, 255, 255}; };      // k: escurecimento de cada canto (borda do mapa)

// folha de imagens: os ladrilhos do mapa em cima, os quadros dos personagens (feitos na hora) embaixo; 1 textura = quase 1 desenho por quadro
class Atlas {
public:
    struct Slot { int page = -1; int x = 0, y = 0, w = 0, h = 0; };
    bool begin(int max_size);                                      // apaga tudo
    Slot put(const std::uint8_t* rgba, int w, int h, bool dynamic);
    void seal();                                                   // fim dos ladrilhos: manda para a placa e abre a area dos quadros
    bool dynamic_full() const { return dyn_full_; }
    void reset_dynamic();
    void free_all();
    unsigned gl(int page) const { return pages_[static_cast<std::size_t>(page)].id; }
    float inv_w(int page) const { return 1.f / static_cast<float>(pages_[static_cast<std::size_t>(page)].w); }
    float inv_h(int page) const { return 1.f / static_cast<float>(pages_[static_cast<std::size_t>(page)].h); }
    std::size_t bytes() const;
    std::size_t pages() const { return pages_.size(); }
private:
    struct Page { unsigned id = 0; int w = 0, h = 0, x = 1, y = 1, row = 0; std::vector<std::uint8_t> px; };
    std::vector<Page> pages_;
    int size_ = 4096, dyn_page_ = -1, dyn_top_ = 1; bool dyn_full_ = false;
};

class Game {
public:
    struct Host {
        f3v::GuiGL* ui = nullptr;
        std::function<void(const std::string& wav, float vol, float pan)> play;   // nome do arquivo dentro do jogo ("sound/game/x.wav")
        std::function<void(const std::string&)> log;
        std::function<int(const std::string& f, float vol)> loop; std::function<void(int id, float vol)> loop_vol;      // v24.3: som de fundo em laco; volume < 0 = parar
        std::function<void(const std::string& file, bool loop)> music;     // "" = parar; o som pede o arquivo de volta por sound_file()
        std::function<void(const std::string& file)> voice;                // uma fala de cada vez; "" = calar
        bool pt = false, touch = false; int max_texture = 4096;
        std::string save_dir;                                              // onde ficam os jogos salvos (tactics_slot1.sav...)
        int turn_mode = 0; bool classic_hud = true; int light_mode = 0; std::function<void(const char* key, int v)> set_option;
        bool orig_ui = true; std::function<void(const std::vector<std::string>&)> movie;      // v24.2: telas do jogo original; toca os .bik (nomes dentro do jogo) e volta
        std::function<float(int)> volume; std::function<void(int, float)> set_volume;      // 0 geral, 1 efeitos, 2 musica, 3 falas
        std::function<bool(const std::string& bmp)> photo;                                  // guarda o ultimo quadro (foto do jogo salvo)
        std::function<int(const char* key, int def)> option; std::function<std::string(const char* key, const std::string& def)> text; std::function<void(const char* key, const std::string&)> set_text;
    };
    void set_add_key(bool v) { add_key_ = v; }                     // Shift/Ctrl: soma na selecao
    struct Input { float walk_x = 0, walk_y = 0; bool run = false; int mx = 0, my = 0; bool focus = true; };   // walk: tela (x direita, y cima), -1..1
    explicit Game(Host h);
    ~Game();
    bool open(const std::string& folder, std::string& err);        // pasta do jogo; false = nao e o Tactics
    void start(const std::string& mission, int arena = 0, const std::string& kind = "raiders");
    void show_scenes();
    void update(float dt, const Input& in, int w, int h);
    void render(int w, int h);                                     // so o mundo e os icones; chama ui->begin/end para o HUD
    // eventos (em pixels da janela)
    void mouse_down(int button, int x, int y);                     // 0 esq, 1 dir, 2 meio
    void mouse_up(int button, int x, int y);
    void mouse_move(int x, int y);
    void wheel(float d);
    bool key(int vk);                                              // codigos do Windows; false = nao usou
    bool wants_exit() const { return exit_; }
    bool loading() const { return load_stage_ > 0; }
    bool playing() const { return world_ != nullptr && load_stage_ == 0; }
    World* world() { return world_.get(); }
    bool sound_file(const std::string& n, Bytes& wav);             // .wav do jogo, ou .mp3 (musicas e vozes) convertido para WAV; chamado pelo som
    bool aiming() const { return world_ && load_stage_ == 0 && panel == NONE && hover_actor_ >= 0 && world_->actors[static_cast<std::size_t>(hover_actor_)].hostile; }
    struct Stats { int tiles = 0, sprites = 0, quads = 0, draws = 0; float sort_ms = 0, load_s = 0; std::size_t tex_mb = 0; } stats;
    void sprite_choice(const std::string& s) { player_sprite_ = s; }
    // autoteste: acoes diretas
    bool click_world(V3 p);
    std::string test_campaign(int step); std::string test_page(int i);
    void project(V3 p, float& sx, float& sy) const;                // mundo -> pixel da janela
    V3 cam{}; float zoom = 1;
    enum Panel { NONE, BAG, LOOT, SCENES, PAUSE, HELP, HOME, CREATE, SLOTS, WORLDMAP, BRIEF, TALK, TEXTBOX, DEBRIEF, CHAR, RECRUITS, STOCK, PIP, OVER, OPTIONS, MODIFY, SKILLDEX, FILES, CREDITS, PERKS, TARGET, NETMENU, NETHOST, NETROOM, NETOPT, NETSQUAD, NETSCORE, NETMAPS } panel = NONE;
    void show_home(); void start_ui();                              // o menu, com os filmes de abertura na primeira vez
    Campaign& campaign() { return camp_; } Session& session() { return ses_; } void net_open(); std::string net_auto(const std::string& how); bool net_live() const { return ses_.on() && world_ && world_->match; }
    void new_campaign(int hero, int slot);
    bool load_campaign(int slot);
    void go(const std::string& place);                             // viaja ate o lugar e abre a missao
    void select_all(); void select_member(int k, bool add);
    std::string slot_path(int s) const;
    Files& files() { return files_; }
    bool orig() const { return host_.orig_ui && orig_ok_; }
    float mid() const { return orig() ? 0.385f : 0.52f; }            // altura da tela onde fica o centro da camera: no original e o meio da parte sem a barra (medido: pes do lider em y = 220..235 de 600)
    int windows_shown = 0;                                         // teste
private:
    // ---- v24.3: rede (ft_netui.cpp)
    struct TileDraw { float x, y; std::int16_t w, h; int slot; std::uint8_t c[4]; bool hide, skirt, edge; };
    struct SprImg { Atlas::Slot s; };
    struct Dyn { float x0, y0, x1, y1; float bx0, by0, bz0, bx1, by1, bz1; std::vector<Quad> q; std::vector<int> behind; int next = -1; };
    struct Button { float x0, y0, x1, y1; std::string t; int act; int arg; bool on = false; std::string icon; int style = 0; std::uint32_t rgb = 0; };      // style (v24.2): 1 grande, 2 medio, 3 pequeno, 4 linha de texto, 5 texto sublinhado, 6 placa cinza da barra
    Session ses_; std::vector<MatchMap> maps_; std::vector<std::string> roster_; std::map<std::string, Actor> chars_; std::string net_name_, net_ip_, net_pw_, net_srv_, net_why_; int net_max_ = 8, net_sel_ = -1, net_pick_ = -1; float net_t_ = 0;
    bool net_page() const; bool draw_net(std::vector<Button>& b); bool net_act(int arg); void net_option(int arg); bool net_text(int what, const std::string& s); void net_tick(float dt); void net_hud(); void net_quit(const std::string& why); const Actor& net_char(const std::string& f);
    void finish_load();
    void build_tiles();
    bool visible(const Actor& a) const { return a.player || a.vehicle || opt_.peaceful || (static_cast<std::size_t>(a.id) < seen_.size() && seen_[static_cast<std::size_t>(a.id)] > world_->time); }
    void skip_mission(); bool skip_ask_ = false;
    void relight();                                                // refaz a luz dos ladrilhos (gatilho, hora, opcao)
    float edge_at(float x, float z) const;                          // borda do mapa: 0 = preto, 1 = claro
    void build_edges();
    void collect(int w, int h);
    void draw_world(int w, int h);
    void draw_hud(int w, int h);
    void draw_panel(std::vector<Button>& b);
    struct Art { unsigned id = 0; int w = 0, h = 0; };
    // ---- v24.2: interface original (ft_orig.cpp). Coordenadas = as da tela 800 x 600 do jogo + (112, 84)
    struct BmpFont { Art art; int h = 0; int x[224] = {0}, w[224] = {0}; };
    const BmpFont* bfont(const std::string& name);
    void bmp(const char* font, float x, float y, const std::string& s, std::uint32_t rgb, int al = 0, float a = 1);
    float bmp_w(const char* font, const std::string& s);
    float tw(float px, const std::string& s);                      // largura do texto na fonte em uso (original ou F3VB)
    void draw_tip(); void draw_cursor(); int edge_ = -1; void wheel_text(const char* font, float x, float y, const std::string& s);      // rodinhas de numeros
    void wrap_bmp(const std::string& s, float w, std::vector<std::string>& out);
    void put(const std::string& zar, float x, float y, std::uint32_t rgb = 0xFFFFFF, float al = 1);
    void draw_button(const Button& b, bool hover);
    bool draw_orig(std::vector<Button>& b); bool full_page() const;
    void draw_loading();
    bool orig_act(int a, int arg); bool orig_key(int k);
    void page_modify(std::vector<Button>& b); void page_sheet(std::vector<Button>& b); void page_files(std::vector<Button>& b); void page_options(std::vector<Button>& b); void page_map(std::vector<Button>& b); void page_barter(std::vector<Button>& b); void page_bag(std::vector<Button>& b); void page_pip(std::vector<Button>& b); void page_recruits(std::vector<Button>& b);
    void sheet_numbers(const Actor& a, std::vector<Button>& b, bool edit); void body(const Actor& a, float x0, float y0, float x1, float y1, std::uint32_t rgb, int dir = 5); void item_grid(const std::vector<Item>& v, float x, float y, int rows, int& sc, int action, std::vector<Button>& b, int up, int dn); void item_info(const Item& it, const Actor* a, float x, float y);
    void paper(const std::string& title, const std::string& text, const std::string& pic); void inv_card(const Actor& a, float x, float y);
    std::string gt(const std::string& key) const { const auto i = gtext_.find(low(key)); return i == gtext_.end() ? key : i->second; }
    void edit_hero(bool blank); void edit_apply(); std::vector<std::string> faces(bool female); std::string face_of(const Actor& a) const { return low(a.face.empty() ? a.key : a.face); }
    Actor* sheet_actor(); void ask_box(std::vector<Button>& b); bool ask_key(int k); void ask(int what, const std::string& title, const std::string& label, const std::string& text);
    void movies(const std::vector<std::string>& v); void save_to(int slot, const std::string& name); bool load_from(int slot); void file_list(); void travel_to(float x, float y); void travel_tick(float dt); void arrive(); void encounter();
    std::string clock_text(float hours, bool wheel) const; void take_perk(Actor& a, int p); float barter_value(const std::vector<Item>& v, bool buy) const;
    bool orig_ok_ = false, tried_ui_ = false, intro_done_ = false, barter_ = false, encounter_ = false, minimap_text_ = false; int page_ = 0, ctab_ = 0, info_ = -1, opt_tab_ = 0, pip_tab_ = 0, ask_ = 0, perk_sel_ = -1, file_sel_ = -1, skill_armed_ = -1, files_from_ = 0, opt_from_ = 0, item_tab_ = 0, mark_sel_ = -1; float page_t_ = 0, map_zoom_ = 1; bool save_mode_ = false;
    std::unordered_map<std::string, std::string> gtext_; std::map<std::string, BmpFont> bfonts_; Actor edit_; int base_[7] = {5, 5, 5, 5, 5, 5, 5}, pts_ = 0, pal_[3] = {0, 0, 0}; bool tough_ = false; std::string ask_title_, ask_label_, ask_text_, credits_;
    struct FileRow { int slot = 0; std::string name, who, place, date; std::vector<std::string> faces; }; std::vector<FileRow> rows_; std::vector<Item> off_a_, off_b_; float wx_ = 0, wy_ = 0, wsx_ = 0, wsy_ = 0; bool wgo_ = false; float wenc_ = 0; std::string enc_kind_; std::vector<int> opt_old_; std::vector<std::string> dialogue_, history_; float credits_y_ = 0; std::string brief_voice_; bool brief_wait_ = true; bool formation_ = true, img_world_ = false; int run_mode_ = 1, flow_ = 2; bool recentre_ = false; std::map<std::string, std::string> tips_; float tip_t_ = 0; int tip_id_ = -1; float over_t_ = 0; int over_step_ = 0; int spent_[SK_COUNT] = {0}; void apply_rules(); bool open_ui();
    // ---- v24.1 (ft_screens.cpp)
    const Art& art(const std::string& zar);
    void portrait(const Art& f, float x0, float y0, float x1, float y1);
    void draw_art(const Art& a, float x0, float y0, float x1, float y1, float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1, std::uint32_t rgb = 0xFFFFFF, float al = 1);
    bool draw_screen(std::vector<Button>& b);                      // telas novas; false = nao e dela
    void draw_bar(std::vector<Button>& b);                         // a barra do jogo original (imagens da copia da pessoa)
    void draw_tabs(std::vector<Button>& b);
    bool screen_act(int a, int arg);
    void story();                                                  // o que os gatilhos mandaram mostrar
    void finish_mission(const std::string& how);
    void autosave();
    void wrap(const std::string& s, float width, float px, std::vector<std::string>& out);
    void text_block(const std::string& s, float x0, float y0, float x1, float y1, float px, std::uint32_t rgb, std::vector<Button>& b);
    void start_music(const std::string& file);
    void music_tick(float dt);
public: void music_again() { music_.clear(); music_want_.clear(); music_t_ = 0; } private:
    void build_radar();
    World& lab() { if (!lab_) lab_ = std::make_unique<World>(files_); return *lab_; }
    bool command_ok(const Actor& a) const { return !a.dead && a.riding < 0; }
    void for_selected(const std::function<void(int)>& f);
    void order_ground(V3 p);
    void after_bunker_talk(int actor);
    bool screen_key(int k);
    bool add_key_ = false, box_down_ = false;
    const Item* portrait_item(const Actor& a) const;
    Campaign camp_; bool camp_ok_ = false, in_campaign_ = false; std::unique_ptr<World> lab_;
    std::unordered_map<std::string, Art> art_; Art radar_; int rad_n_ = 512; float rad_s_ = 1, rad_x_ = 0, rad_y_ = 0;
    std::vector<int> team_sel_; UiEv cur_; std::string box_, box_title_; int hero_ = 0, slot_for_new_ = 0, pick_ = 0, slot_mode_ = 0; std::string end_how_;
    std::string dest_; float travel_ = 0, tx_ = 0, ty_ = 0; float wm_x_ = 0, wm_y_ = 0; bool boxsel_ = false; int bx0_ = 0, by0_ = 0;
    std::string music_, music_want_; std::shared_ptr<struct MusicJob> job_; float music_t_ = 0; bool battle_ = false; int turn_snd_ = -1; struct Amb { int id = 0; float vol = 0, wait = 0; bool in = false; }; std::vector<Amb> amb_; const void* amb_of_ = nullptr; void ambient_tick(float dt); void ambient_stop();
    int cost_ = -2; float cost_t_ = 0; V3 cost_p_{}; float follow_t_ = 0;
    bool sprite_quads(Sprite* s, const Seq* q, int frame, int dir, V3 p, const Actor* tint, const float light[3], float alpha, std::vector<Quad>& out, float r[4]);
    bool image(Sprite* s, int anim, int frame, int dir, const Actor* tint, Atlas::Slot& out, int& ox, int& oy);
    void light_at(V3 p, float out[3]) const;
    void pick(int x, int y);
    void click(int x, int y);
    void act(int a, int arg);
    void text(float x, float y, float px, const std::string& s, std::uint32_t rgb = 0xE8D9A0, int align = 0, float a = 1);
    void frame_box(float x0, float y0, float x1, float y1, float a = 0.86f);
    void icon(Sprite* s, const char* seq, float x0, float y0, float x1, float y1);
    void flush(std::vector<Quad>& q);
    void toast(const std::string& s);
    V3 unproject(float sx, float sy, float y) const;
    bool ground_at(float sx, float sy, V3& out) const;
    void roof_update();
    void cycle_stance(int d);
    int nearest_foe() const;
    int nearest_object() const;
    void hud_buttons(std::vector<Button>& b) const;
    const char* L(const char* en, const char* pt) const { return host_.pt ? pt : en; }

    Host host_;
    Files files_;
    std::unique_ptr<World> world_;
    World::Options opt_;
    Atlas atlas_;
    int load_stage_ = 0; bool exit_ = false; std::string load_err_;
    std::string player_sprite_ = "sprites/characters/LeatherMale.spr";
    int w_ = 1024, h_ = 768;
    float gx0_ = 0, gy0_ = 0, gx1_ = 1024, gy1_ = 768;             // cantos da janela na tela virtual da interface
    std::vector<TileDraw> td_;
    std::vector<std::uint32_t> es_, ev_;                           // quem fica atras de cada ladrilho (CSR)
    std::vector<int> rank_;
    std::vector<std::vector<int>> cells_; int cw_ = 0, ch_ = 0; float cx0_ = 0, cy0_ = 0; float ex0_ = -1e6f, ez0_ = -1e6f, ex1_ = 1e6f, ez1_ = 1e6f; bool night_ = false; float night_eye_ = 1;
    std::vector<int> stamp_; int stamp_n_ = 0;
    std::vector<std::uint8_t> state_, roof_hide_, fade_; bool roof_on_ = false; float roof_t_ = 0, roof_y_ = 1e9f; std::vector<int> faded_;
    std::vector<Atlas::Slot> tile_slot_;                           // [ladrilho*? + quadro]
    std::vector<int> tile_first_;
    std::unordered_map<std::string, SprImg> img_;
    struct ImgPos { int ox, oy; }; std::unordered_map<std::string, ImgPos> img_pos_;
    Atlas::Slot white_, glow_;
    std::vector<int> vis_, order_, head_; std::vector<Dyn> dyn_;
    std::vector<Quad> quads_;
    std::vector<float> seen_;                                      // por ator: ate quando aparece (inimigo visto)
    int hover_actor_ = -1, hover_obj_ = -1; V3 hover_p_{}; bool hover_ground_ = false;
    int mx_ = 0, my_ = 0; bool drag_ = false, dragged_ = false, touch_down_ = false; float touch_acc_ = 0; int drag_btn_ = 0, dx0_ = 0, dy0_ = 0; bool follow_ = true;
    std::vector<Button> btns_;
    int loot_ = -1, sel_ = -1, scroll_ = 0, scroll2_ = 0, scene_tab_ = 0;
    std::vector<std::pair<std::string, float>> msgs_; std::string toast_; float toast_t_ = 0; float mark_t_ = 0; V3 mark_{};
    float walk_t_ = 0; bool walked_ = false, run_ = true, paused_ = false; float death_t_ = 0, win_t_ = 0; float t_ = 0;
    struct Scene { std::string title, mission, kind; int arena; }; std::vector<Scene> scenes_[4];
    bool show_los_ = false;
};

}  // namespace ft
