// v24: ver ft_game.h
#include "ft_game.h"

#include <GL/gl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_set>

#include "../gui_gl.h"
#include "ft_ui.h"

namespace ft {
namespace {
// projecao medida nos ladrilhos e conferida com o BOS.exe no Wine (v24.1): x da tela = (x - z) * 6, y da tela = -(x + z) * 3 - y * 7,348
// (o v24.0 usava os sinais trocados: o mapa inteiro aparecia girado 180 graus)
constexpr float kPX = 6.f, kPZ = 3.f, kPY = 7.348f, kCell = 128.f, kPi = 3.14159265f;
void iso(float x, float y, float z, float& sx, float& sy) { sx = (x - z) * kPX; sy = -(x + z) * kPZ - y * kPY; }
double now_s() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::uint8_t u8(float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); }
std::string latin(const std::string& s) { std::string o; for (std::size_t i = 0; i < s.size(); ++i) { const unsigned char c = static_cast<unsigned char>(s[i]); if ((c == 0xC2 || c == 0xC3) && i + 1 < s.size() && (static_cast<unsigned char>(s[i + 1]) & 0xC0) == 0x80) { o += static_cast<char>(static_cast<unsigned char>(s[++i]) + (c == 0xC3 ? 64 : 0)); } else o += static_cast<char>(c); } return o; }

// quem fica atras: -1 = a atras de b, 1 = a na frente, 0 = nao se cobrem. A tela olha de (x-, y+, z-): x e z menores e y maior ficam na frente.
struct Box { float x0, y0, z0, x1, y1, z1; };
int behind(const Box& a, const Box& b) {
    const float back = std::max({a.x0 - b.x1, b.y0 - a.y1, a.z0 - b.z1}), front = std::max({b.x0 - a.x1, a.y0 - b.y1, b.z0 - a.z1});
    if (back >= -0.01f && front >= -0.01f) return 0;               // separadas em eixos opostos: as silhuetas nao se tocam
    if (std::fabs(back - front) < 0.001f) { const float s = (b.x0 + b.x1 + b.z0 + b.z1 + 2 * a.y0) - (a.x0 + a.x1 + a.z0 + a.z1 + 2 * b.y0); return s < 0 ? -1 : s > 0 ? 1 : 0; }
    return back > front ? -1 : 1;
}
}  // namespace

// ------------------------------------------------------------------------------------------------ folha de imagens
bool Atlas::begin(int max_size) { free_all(); size_ = std::clamp(max_size, 1024, 4096); return true; }
void Atlas::free_all() { for (Page& p : pages_) if (p.id) glDeleteTextures(1, &p.id); pages_.clear(); dyn_page_ = -1; dyn_full_ = false; }
std::size_t Atlas::bytes() const { std::size_t b = 0; for (const Page& p : pages_) b += static_cast<std::size_t>(p.w) * static_cast<std::size_t>(p.h) * 4; return b; }
Atlas::Slot Atlas::put(const std::uint8_t* rgba, int w, int h, bool dynamic) {
    if (w <= 0 || h <= 0 || w + 2 > size_ || h + 2 > size_) return {};
    if (!dynamic) {
        for (int tries = 0; tries < 2; ++tries) {
            if (pages_.empty() || tries) { Page p; p.w = size_; p.h = size_; p.px.assign(static_cast<std::size_t>(size_) * static_cast<std::size_t>(size_) * 4, 0); pages_.push_back(std::move(p)); }
            Page& p = pages_.back();
            if (p.x + w + 1 > p.w) { p.x = 1; p.y += p.row + 1; p.row = 0; }
            if (p.y + h + 1 > p.h) continue;
            for (int r = 0; r < h; ++r) std::memcpy(&p.px[(static_cast<std::size_t>(p.y + r) * static_cast<std::size_t>(p.w) + static_cast<std::size_t>(p.x)) * 4], rgba + static_cast<std::size_t>(r) * static_cast<std::size_t>(w) * 4, static_cast<std::size_t>(w) * 4);
            Slot s{static_cast<int>(pages_.size()) - 1, p.x, p.y, w, h}; p.x += w + 1; p.row = std::max(p.row, h); return s;
        }
        return {};
    }
    if (dyn_page_ < 0) return {};
    Page& p = pages_[static_cast<std::size_t>(dyn_page_)];
    if (p.x + w + 1 > p.w) { p.x = 1; p.y += p.row + 1; p.row = 0; }
    if (p.y + h + 1 > p.h) { dyn_full_ = true; return {}; }
    glBindTexture(GL_TEXTURE_2D, p.id);
    glTexSubImage2D(GL_TEXTURE_2D, 0, p.x, p.y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    Slot s{dyn_page_, p.x, p.y, w, h}; p.x += w + 1; p.row = std::max(p.row, h);
    return s;
}
void Atlas::seal() {
    const int need = std::min(1024, size_ / 2);                    // espaco dos quadros dos personagens
    if (pages_.empty()) { std::uint8_t px[4] = {0, 0, 0, 0}; put(px, 1, 1, false); }
    {   Page& p = pages_.back(); const int top = p.y + p.row + 1;
        if (top + need <= size_) { p.h = std::min(size_, (top + need + 255) / 256 * 256); dyn_page_ = static_cast<int>(pages_.size()) - 1; dyn_top_ = top; }
        else { p.h = std::min(size_, (top + 3) / 4 * 4); Page q; q.w = size_; q.h = need; q.px.assign(static_cast<std::size_t>(q.w) * static_cast<std::size_t>(q.h) * 4, 0); pages_.push_back(std::move(q)); dyn_page_ = static_cast<int>(pages_.size()) - 1; dyn_top_ = 1; } }
    for (Page& p : pages_) {
        glGenTextures(1, &p.id); glBindTexture(GL_TEXTURE_2D, p.id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, p.w, p.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p.px.data());
        std::vector<std::uint8_t>().swap(p.px);
    }
    reset_dynamic();
}
void Atlas::reset_dynamic() { if (dyn_page_ < 0) return; Page& p = pages_[static_cast<std::size_t>(dyn_page_)]; p.x = 1; p.y = dyn_top_; p.row = 0; dyn_full_ = false; }

// ------------------------------------------------------------------------------------------------ abrir e escolher a cena
Game::Game(Host h) : host_(std::move(h)) {}
Game::~Game() { atlas_.free_all(); for (auto& f : bfonts_) if (f.second.art.id) glDeleteTextures(1, &f.second.art.id); for (auto& a : art_) if (a.second.id) glDeleteTextures(1, &a.second.id); if (radar_.id) glDeleteTextures(1, &radar_.id); if (host_.music) host_.music("", false); if (host_.voice) host_.voice(""); }

bool Game::open(const std::string& folder, std::string& err) {
    if (!files_.open(folder, err)) return false;
    for (auto& s : scenes_) s.clear();
    auto add = [&](int tab, const std::string& t, const std::string& m, int n = 0, const char* k = "raiders") { if (files_.has(m)) scenes_[tab].push_back({t, m, k, n}); };
    const char* yard = "missions/skirmish/junkyard.mis"; const char* noon = "missions/skirmish/high noon.mis"; const char* vault = "missions/assault/lost vault.mis"; const char* town = "missions/assault/downtown.mis";
    add(0, L("Weapons and items (no enemies)", "Armas e itens (sem inimigos)"), yard, 0);
    add(0, L("Junkyard - raiders", "Ferro-velho - saqueadores"), yard, 8);
    add(0, L("High Noon - beastlords and beasts", "High Noon - senhores das feras"), noon, 8, "beastlords");
    add(0, L("Downtown - super mutants", "Downtown - super mutantes"), town, 6, "mutants");
    add(0, L("Lost Vault - ghouls", "Vault perdido - ghouls"), vault, 8, "ghouls");
    add(0, L("Lost Vault - robots", "Vault perdido - robos"), vault, 5, "robots");
    add(0, L("High Noon - reavers", "High Noon - reavers"), noon, 8, "reavers");
    add(0, L("Junkyard - critters", "Ferro-velho - bichos"), yard, 10, "critters");
    add(0, L("Downtown - everyone (hard)", "Downtown - todos (dificil)"), town, 14, "all");
    auto num = [](const std::string& f) { std::string d; for (char c : f) if (c >= '0' && c <= '9') d += c; return d; };
    for (const std::string& f : files_.list("campaigns/missions/core/", ".mis")) { const std::string b = f.substr(f.rfind('/') + 1); scenes_[1].push_back({(b.rfind("bunker", 0) == 0 ? "Bunker " : L("Mission ", "Missao ")) + num(b), f, "", 0}); }
    std::stable_sort(scenes_[1].begin(), scenes_[1].end(), [](const Scene& a, const Scene& b) { return (a.title[0] == 'B') < (b.title[0] == 'B'); });
    for (const std::string& f : files_.list("campaigns/missions/tutorials/", ".mis")) { const std::string b = f.substr(f.rfind('/') + 1); scenes_[2].push_back({"Tutorial " + b.substr(3, b.size() - 7), f, "", 0}); }
    for (const std::string& f : files_.list("campaigns/missions/special/", ".mis")) scenes_[2].push_back({L("Special encounter ", "Encontro especial ") + f.substr(f.rfind('/') + 8, 3), f, "", 0});
    for (const std::string& f : files_.list("campaigns/missions/random/", ".mis")) scenes_[3].push_back({L("Random encounter ", "Encontro ") + num(f), f, "", 0});
    // os dubladores: nome do arquivo com numero repetido
    if (host_.log) host_.log("tactics: " + files_.core() + ": " + std::to_string(files_.archives()) + " .bos, " + std::to_string(files_.files()) + " arquivos, " + std::to_string(scenes_[1].size()) + " missoes");
    exit_ = false;
    { std::string e; camp_ok_ = camp_.open(files_, e); if (host_.log) host_.log("tactics: campanha: " + std::to_string(camp_.places.size()) + " lugares, " + std::to_string(camp_.heroes.size()) + " personagens prontos" + (camp_ok_ ? "" : " (" + e + ")")); }
    return true;
}
void Game::show_scenes() { panel = SCENES; scroll_ = 0; }
void Game::start(const std::string& mission, int arena, const std::string& kind) {
    { const std::vector<World::Options::Foe> bd = opt_.band; const bool fr = opt_.band_friend; opt_ = World::Options{}; opt_.band = bd; opt_.band_friend = fr; } opt_.mission = mission; opt_.arena_enemies = arena; opt_.arena_kind = kind; opt_.player_sprite = player_sprite_; opt_.seed = static_cast<unsigned>(now_s() * 1000);
    if (!encounter_) { opt_.band.clear(); }
    if (!in_campaign_) { opt_.squad.clear(); encounter_ = false; } else { opt_.squad = camp_.squad; opt_.cars = camp_.cars; opt_.test_kit = false; }
    load_stage_ = 1; panel = NONE; load_err_.clear(); team_sel_.clear();
    if (host_.voice) host_.voice("");
}
void Game::toast(const std::string& s) { toast_ = s; toast_t_ = 3; }

void Game::finish_load() {
    const double t0 = now_s(); std::string e; hover_actor_ = hover_obj_ = loot_ = -1; sel_ = -1;
    img_.clear(); img_pos_.clear(); td_.clear(); vis_.clear(); dyn_.clear(); btns_.clear(); atlas_.free_all();
    world_.reset(); world_ = std::make_unique<World>(files_); world_->camp = in_campaign_ ? &camp_.st : nullptr; if (!ses_.on()) world_->set_turn_mode(host_.turn_mode);
    const bool back = !camp_.world_state.empty() && in_campaign_ && !encounter_; opt_.story = !back; apply_rules();
    bool good = world_->load(opt_, e); if (ses_.on()) { if (good) ses_.loaded(*world_); else { const std::string w = "Could not open the mission: " + e; net_quit(w); return; } } if (good && back) { std::string st; st.swap(camp_.world_state); good = world_->restore(st, camp_.party, e); camp_.party.clear(); if (good && host_.log) host_.log("tactics: estado da missao restaurado"); }
    if (!good) { world_.reset(); load_err_ = e; if (host_.log) host_.log("tactics: " + opt_.mission + ": " + e); panel = in_campaign_ ? WORLDMAP : SCENES; toast(e); return; }
    if (scenes_[0].size() && opt_.mission == scenes_[0][0].mission && opt_.arena_enemies == 0) {      // cena de armas: um exemplar de cada item do conjunto espalhado em volta
        World& W = *world_; const Actor& P = W.actors[static_cast<std::size_t>(W.player)]; int k = 0;
        for (const Item& it : P.inv) { const float q = static_cast<float>(k) * 0.42f, r = 10.f + static_cast<float>(k % 3) * 6.f; ++k; Object o; o.kind = Object::PICKUP; o.key = it.key; o.title = it.title; o.sprite_name = it.sprite; o.spr = W.sprite(it.sprite); V3 p{P.p.x + std::cos(q) * r, P.p.y, P.p.z + std::sin(q) * r}; float y; if (!o.spr || !W.walkable(p, y)) continue; p.y = y; o.p = p; o.items.push_back(it); o.seq = o.spr->seq("default"); W.objs.push_back(o); }
    }
    img_world_ = true; build_tiles(); build_edges(); build_radar(); select_all(); if (orig() && !back) team_sel_.assign(1, world_->player);      // medido: no original so o lider comeca selecionado
    dialogue_.clear(); skill_armed_ = -1; map_zoom_ = 1;
    if (!back && !encounter_) { const std::string b = world_->dir ? world_->dir->line("MISSION_BRIEF") : ""; if (b.size() > 20 && opt_.mission.find("/core/") != std::string::npos) { box_ = b; panel = BRIEF; scroll_ = 0; if (host_.voice) { std::string v = world_->script.speech_file; const std::size_t d = v.rfind('.'); if (d != std::string::npos) brief_voice_ = low(v.substr(0, d)) + "_brief.mp3", brief_wait_ = true; } } }
    const Actor& P = world_->actors[static_cast<std::size_t>(world_->player)]; cam = P.p; follow_ = true; roof_on_ = false; roof_y_ = 1e9f; roof_t_ = 0; death_t_ = win_t_ = 0; paused_ = false;
    seen_.assign(world_->actors.size(), 0.f); msgs_.clear();
    stats.load_s = static_cast<float>(now_s() - t0); stats.tex_mb = atlas_.bytes() >> 20;
    if (host_.log) {
        char b[400]; std::snprintf(b, sizeof b, "tactics: %s em %.2f s | %zu ladrilhos (%zu imagens), %zu nos de caminho, %zu atores (%d hostis), %zu objetos, %zu arestas de ordem, textura %zu MB em %zu folha(s), faltam %zu",
            opt_.mission.c_str(), stats.load_s, world_->mis.inst.size(), tile_slot_.size(), world_->nav_nodes(), world_->actors.size(), world_->enemies_left(), world_->objs.size(), ev_.size(), stats.tex_mb, atlas_.pages(), world_->missing.size()); host_.log(b);
        int n = 0; for (const std::string& m : world_->missing) if (n++ < 12) host_.log("tactics: falta " + m);
    }
}

// ------------------------------------------------------------------------------------------------ ladrilhos: imagens, luz fixa e ordem
void Game::light_at(V3 p, float o[3]) const {
    const World& W = *world_; const float* l = W.mis.light;
    // De dia o original mostra a arte crua (medido: razao 1,00 na missao 1, cujo arquivo guarda uma luz de noite). De noite: a cor da sombra +
    // a do sol do arquivo, com um minimo para dar para ler (HIPOTESE: nao medimos a noite do original).
    const float e = edge_at(p.x, p.z);
    if (!night_) { o[0] = o[1] = o[2] = e; return; }
    static const float kNight[6] = {0.10f, 0.11f, 0.18f, 0.21f, 0.22f, 0.36f}; if (l[0] + l[3] > 0.6f) l = kNight;     // missao diurna aberta de noite
    for (int k = 0; k < 3; ++k) o[k] = std::clamp((l[k] + l[3 + k]) * 1.25f, 0.f, 1.f);
    const float m = std::max({o[0], o[1], o[2], 0.01f}); { const float lo = 0.72f * night_eye_; if (m < lo) for (int k = 0; k < 3; ++k) o[k] = std::min(1.f, o[k] / m * lo); }      // Night Vision: "reduz a escuridao em 20%"
    for (const Object& b : W.objs) if (b.kind == Object::LIGHT && !b.gone && b.on && b.radius > 0) {
        const float dx = p.x - b.p.x, dy = (p.y - b.p.y) * 0.8f, dz = p.z - b.p.z, d2 = dx * dx + dy * dy + dz * dz, r = b.radius * 1.3f;
        if (d2 < r * r) { const float k = 1.f - std::sqrt(d2) / r; for (int c = 0; c < 3; ++c) o[c] = std::min(1.f, o[c] + b.rgb[c] * k * k * 0.9f); }
    }
    for (int k = 0; k < 3; ++k) o[k] *= e;
}
// borda do mapa: medida no original comparando a tela com a arte crua (missao 1): claro na area de jogo (lo/hi do .mis), preto 49,5 unidades (12 m) para fora
float Game::edge_at(float x, float z) const {
    const float m = std::min({x - ex0_, ex1_ - x, z - ez0_, ez1_ - z}); return std::clamp(m / 44.5f, 0.f, 1.f);
}
void Game::relight() {
    if (!world_) return; const World& W = *world_; night_ = host_.light_mode == 2 || (host_.light_mode == 0 && in_campaign_ && camp_.st.night()); world_->night = night_; float eye_ = 1; if (night_) for (int s : W.squad) { const Actor& q = W.actors[static_cast<std::size_t>(s)]; if (!q.dead && (q.build.rank(PK_NIGHTVISION) || W.goggles(q))) eye_ = 1.2f; } night_eye_ = eye_;
    std::unordered_map<std::uint64_t, std::uint32_t> lc;            // luz por bloco de 6 x 6 x 6
    for (std::size_t i = 0; i < td_.size(); ++i) {
        const TileInst& t = W.mis.inst[i]; TileDraw& d = td_[i]; const float m = std::min({static_cast<float>(t.x0) - ex0_, ex1_ - static_cast<float>(t.x1), static_cast<float>(t.z0) - ez0_, ez1_ - static_cast<float>(t.z1)});
        // na borda o escuro e continuo: cada canto da imagem recebe o seu valor. O claro da imagem aqui fica sem a borda.
        d.edge = m < 50 && ex1_ < 1e5f;
        const int gx = (t.x0 + t.x1) / 12, gy = (t.y0 + t.y1) / 12, gz = (t.z0 + t.z1) / 12; const std::uint64_t key = (static_cast<std::uint64_t>(gx & 0xFFFF) << 32) | (static_cast<std::uint64_t>(gy & 0xFFFF) << 16) | static_cast<std::uint64_t>(gz & 0xFFFF);
        auto it = lc.find(key);
        if (it == lc.end()) { float c[3]; const V3 p{static_cast<float>(gx) * 6, static_cast<float>(gy) * 6, static_cast<float>(gz) * 6}; light_at(p, c); if (const float e = edge_at(p.x, p.z); e > 0.02f) for (float& q : c) q = std::min(1.f, q / e); else c[0] = c[1] = c[2] = 1.f; it = lc.emplace(key, u8(c[0]) | (static_cast<std::uint32_t>(u8(c[1])) << 8) | (static_cast<std::uint32_t>(u8(c[2])) << 16)).first; }
        d.c[0] = it->second & 255; d.c[1] = (it->second >> 8) & 255; d.c[2] = (it->second >> 16) & 255; d.c[3] = 255;
    }
}
void Game::build_tiles() {
    World& W = *world_; atlas_.begin(host_.max_texture); tile_slot_.clear(); tile_first_.assign(W.tiles.size(), -1);
    { std::vector<std::uint8_t> w(16, 255); white_ = atlas_.put(w.data(), 2, 2, false); std::vector<std::uint8_t> g(64 * 64 * 4); for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) { const float d = std::hypot(static_cast<float>(x) - 31.5f, static_cast<float>(y) - 31.5f) / 32.f; std::uint8_t* p = &g[static_cast<std::size_t>(y * 64 + x) * 4]; p[0] = p[1] = p[2] = 255; p[3] = u8(d < 1 ? (1 - d) * (1 - d) : 0.f); } glow_ = atlas_.put(g.data(), 64, 64, false); }
    // so as imagens usadas; as mais altas primeiro (cabe mais na folha)
    std::vector<std::uint8_t> used(W.tiles.size(), 0); for (const TileInst& t : W.mis.inst) used[t.tile] = 1;
    std::vector<int> ord; for (std::size_t i = 0; i < used.size(); ++i) if (used[i] && !W.tiles[i].images.empty() && !(W.tiles[i].flags & TF_INVISIBLE)) ord.push_back(static_cast<int>(i));
    auto hh = [&](int i) { int m = 0; for (const Zar& z : W.tiles[static_cast<std::size_t>(i)].images) m = std::max(m, z.h); return m; };
    std::sort(ord.begin(), ord.end(), [&](int a, int b) { const int x = hh(a), y = hh(b); return x != y ? x > y : a < b; });
    std::vector<std::uint8_t> px;
    for (int i : ord) { tile_first_[static_cast<std::size_t>(i)] = static_cast<int>(tile_slot_.size()); for (Zar& z : W.tiles[static_cast<std::size_t>(i)].images) { px.assign(static_cast<std::size_t>(std::max(1, z.w)) * static_cast<std::size_t>(std::max(1, z.h)) * 4, 0); blend_zar(z, nullptr, px.data(), z.w, z.h, 0, 0); tile_slot_.push_back(atlas_.put(px.data(), z.w, z.h, false)); Bytes().swap(z.rle); } }
    atlas_.seal();
    td_.resize(W.mis.inst.size());
    ex0_ = static_cast<float>(W.mis.lo[0]) - 49.5f; ez0_ = static_cast<float>(W.mis.lo[2]) - 49.5f; ex1_ = static_cast<float>(W.mis.hi[0]) + 49.5f; ez1_ = static_cast<float>(W.mis.hi[2]) + 49.5f;      // a faixa preta comeca na area de jogo do .mis
    for (std::size_t i = 0; i < td_.size(); ++i) {
        const TileInst& t = W.mis.inst[i]; const Tile& T = W.tiles[t.tile]; TileDraw& d = td_[i];
        const int s = t.tile < tile_first_.size() ? tile_first_[t.tile] : -1;
        d.hide = s < 0 || ((T.flags | t.flags) & TF_INVISIBLE) || tile_slot_[static_cast<std::size_t>(std::max(0, s))].page < 0; d.slot = s;
        float sx, sy; iso(static_cast<float>(t.x0), static_cast<float>(t.y0), static_cast<float>(t.z0), sx, sy);     // a quina da frente, embaixo
        d.x = std::floor(sx - static_cast<float>(T.ox) + 0.5f); d.y = std::floor(sy - static_cast<float>(T.oy) + 0.5f);
        d.skirt = false;
        if (!d.hide) { d.w = static_cast<std::int16_t>(tile_slot_[static_cast<std::size_t>(s)].w); d.h = static_cast<std::int16_t>(tile_slot_[static_cast<std::size_t>(s)].h); } else d.w = d.h = 0;
    }
    relight();
    // beirada do terreno: a imagem do piso so tem a face de cima; num degrau de 1 unidade a face da frente (7 px) nao existe nos arquivos e
    // aparecia uma linha preta. Aqui o piso sem vizinho no mesmo nivel ganha uma "saia": a propria imagem 7 px abaixo, mais escura.
    {
        std::unordered_set<std::uint64_t> top; top.reserve(td_.size() * 4);
        auto key = [](int x, int z, int y) { return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x) & 0xFFFFF) << 40) | (static_cast<std::uint64_t>(static_cast<std::uint32_t>(z) & 0xFFFFF) << 16) | static_cast<std::uint64_t>(static_cast<std::uint32_t>(y) & 0xFFFF); };
        auto fl = [](int v) { return v >= 0 ? v / 2 : -((-v + 1) / 2); };
        for (std::size_t i = 0; i < td_.size(); ++i) { const TileInst& t = W.mis.inst[i]; if (td_[i].hide || W.tiles[t.tile].type != TILE_FLOOR || W.tiles[t.tile].oy <= W.tiles[t.tile].h) continue; for (int z = fl(t.z0); z < fl(t.z1 + 1); ++z) for (int x = fl(t.x0); x < fl(t.x1 + 1); ++x) top.insert(key(x, z, t.y1)); }
        for (std::size_t i = 0; i < td_.size(); ++i) { const TileInst& t = W.mis.inst[i]; const Tile& T = W.tiles[t.tile]; TileDraw& d = td_[i]; d.skirt = !d.hide && T.type == TILE_FLOOR && T.by == 1 && T.oy > T.h && !(T.flags & TF_ETHEREAL) && (!top.count(key(fl(t.x0 - 1), fl((t.z0 + t.z1) / 2), t.y1)) || !top.count(key(fl((t.x0 + t.x1) / 2), fl(t.z0 - 1), t.y1)) || !top.count(key(fl(t.x0 - 1), fl(t.z0 - 1), t.y1))); }
    }
    // grade da tela para achar rapido o que aparece
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (const TileDraw& d : td_) if (!d.hide) { x0 = std::min(x0, d.x); y0 = std::min(y0, d.y); x1 = std::max(x1, d.x + d.w); y1 = std::max(y1, d.y + d.h); }
    if (x1 < x0) { x0 = y0 = 0; x1 = y1 = 1; }
    cx0_ = x0; cy0_ = y0; cw_ = static_cast<int>((x1 - x0) / kCell) + 1; ch_ = static_cast<int>((y1 - y0) / kCell) + 1; cells_.assign(static_cast<std::size_t>(cw_) * static_cast<std::size_t>(ch_), {});
    for (std::size_t i = 0; i < td_.size(); ++i) { const TileDraw& d = td_[i]; if (d.hide) continue;
        for (int cy = static_cast<int>((d.y - y0) / kCell); cy <= static_cast<int>((d.y + d.h - y0) / kCell) && cy < ch_; ++cy) for (int cx = static_cast<int>((d.x - x0) / kCell); cx <= static_cast<int>((d.x + d.w - x0) / kCell) && cx < cw_; ++cx) cells_[static_cast<std::size_t>(cy) * static_cast<std::size_t>(cw_) + static_cast<std::size_t>(cx)].push_back(static_cast<int>(i)); }
    stamp_.assign(td_.size(), 0); stamp_n_ = 0; state_.assign(td_.size(), 0); roof_hide_.assign(td_.size(), 0); fade_.assign(td_.size(), 0); faded_.clear(); head_.assign(td_.size(), -1);
}
void Game::build_edges() {
    const World& W = *world_; const std::size_t n = td_.size(); es_.assign(n + 1, 0); ev_.clear();
    auto box = [&](std::size_t i) { const TileInst& t = W.mis.inst[i]; return Box{static_cast<float>(t.x0), static_cast<float>(t.y0), static_cast<float>(t.z0), static_cast<float>(t.x1), static_cast<float>(t.y1), static_cast<float>(t.z1)}; };
    std::vector<std::vector<int>> fine; constexpr float fc = 48.f;  // grade mais fina so para esta conta
    const int fw = static_cast<int>(static_cast<float>(cw_) * kCell / fc) + 2, fh = static_cast<int>(static_cast<float>(ch_) * kCell / fc) + 2; fine.assign(static_cast<std::size_t>(fw) * static_cast<std::size_t>(fh), {});
    auto span = [&](const TileDraw& d, auto&& f) { for (int cy = static_cast<int>((d.y - cy0_) / fc); cy <= static_cast<int>((d.y + d.h - cy0_) / fc); ++cy) for (int cx = static_cast<int>((d.x - cx0_) / fc); cx <= static_cast<int>((d.x + d.w - cx0_) / fc); ++cx) f(static_cast<std::size_t>(cy) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(cx)); };
    for (std::size_t i = 0; i < n; ++i) if (!td_[i].hide) span(td_[i], [&](std::size_t c) { fine[c].push_back(static_cast<int>(i)); });
    std::vector<int> st(n, -1);
    for (std::size_t i = 0; i < n; ++i) {
        es_[i] = static_cast<std::uint32_t>(ev_.size()); const TileDraw& a = td_[i]; if (a.hide) continue; const Box A = box(i);
        span(a, [&](std::size_t c) { for (int j : fine[c]) { const std::size_t k = static_cast<std::size_t>(j); if (st[k] == static_cast<int>(i) || k == i) continue; st[k] = static_cast<int>(i); const TileDraw& b = td_[k];
            if (b.x + b.w <= a.x || a.x + a.w <= b.x || b.y + b.h <= a.y || a.y + a.h <= b.y) continue;
            if (behind(box(k), A) < 0) ev_.push_back(static_cast<std::uint32_t>(j)); } });
    }
    es_[n] = static_cast<std::uint32_t>(ev_.size());
    // ordem basica (fundo -> frente) so para comecar a busca sempre do mesmo jeito
    rank_.resize(n); std::vector<int> o(n); for (std::size_t i = 0; i < n; ++i) o[i] = static_cast<int>(i);
    std::vector<int> key(n); for (std::size_t i = 0; i < n; ++i) { const TileInst& t = W.mis.inst[i]; key[i] = t.y0 - (t.x0 + t.x1 + t.z0 + t.z1); }
    std::sort(o.begin(), o.end(), [&](int a, int b) { return key[static_cast<std::size_t>(a)] != key[static_cast<std::size_t>(b)] ? key[static_cast<std::size_t>(a)] < key[static_cast<std::size_t>(b)] : a < b; });
    for (std::size_t i = 0; i < n; ++i) rank_[static_cast<std::size_t>(o[i])] = static_cast<int>(i);
}

// telhado: com o jogador coberto, esconde o pedaco de telhado/andar de cima ligado ao que cobre ele (o resto da cidade continua coberto)
void Game::roof_update() {
    // (os forros pretos das salas do Vault e dos bunkers sao ladrilhos "ethereal": contam aqui, mesmo sem colisao)
    const World& W = *world_; if (W.player < 0) return; const Actor& P = W.actors[static_cast<std::size_t>(W.player)]; int seed = -1; float ry = 1e9f;
    const float px = P.p.x, pz = P.p.z;
    for (std::size_t i = 0; i < td_.size(); ++i) { const TileInst& t = W.mis.inst[i]; const float y0 = static_cast<float>(t.y0); if (td_[i].hide || y0 < P.p.y + 5 || y0 >= ry || px < static_cast<float>(t.x0) || px >= static_cast<float>(t.x1) || pz < static_cast<float>(t.z0) || pz >= static_cast<float>(t.z1)) continue; ry = y0; seed = static_cast<int>(i); }
    if (seed < 0) { if (roof_on_) { std::fill(roof_hide_.begin(), roof_hide_.end(), 0); roof_on_ = false; roof_y_ = 1e9f; } return; }
    if (roof_on_ && roof_hide_[static_cast<std::size_t>(seed)] && std::fabs(ry - roof_y_) < 0.6f) return;
    const float cut = ry - 0.5f; roof_y_ = ry; std::fill(roof_hide_.begin(), roof_hide_.end(), 0);
    // vizinhos por colunas de 8 x 8
    std::unordered_map<std::uint32_t, std::vector<int>> col; auto kc = [](int x, int z) { return (static_cast<std::uint32_t>(x & 0xFFFF) << 16) | static_cast<std::uint32_t>(z & 0xFFFF); };
    auto fl = [](int v) { return v >= 0 ? v / 8 : -((-v + 7) / 8); };
    for (std::size_t i = 0; i < td_.size(); ++i) { const TileInst& t = W.mis.inst[i]; if (static_cast<float>(t.y0) < cut || td_[i].hide) continue; for (int z = fl(t.z0 - 1); z <= fl(t.z1); ++z) for (int x = fl(t.x0 - 1); x <= fl(t.x1); ++x) col[kc(x, z)].push_back(static_cast<int>(i)); }
    std::vector<int> q{seed}; roof_hide_[static_cast<std::size_t>(seed)] = 1; roof_on_ = true;
    for (std::size_t h = 0; h < q.size(); ++h) { const TileInst& a = W.mis.inst[static_cast<std::size_t>(q[h])]; for (int z = fl(a.z0 - 1); z <= fl(a.z1); ++z) for (int x = fl(a.x0 - 1); x <= fl(a.x1); ++x) for (int j : col[kc(x, z)]) { const std::size_t k = static_cast<std::size_t>(j); if (roof_hide_[k]) continue; const TileInst& b = W.mis.inst[k]; if (b.x0 > a.x1 + 1 || a.x0 > b.x1 + 1 || b.z0 > a.z1 + 1 || a.z0 > b.z1 + 1 || b.y0 > a.y1 + 2 || a.y0 > b.y1 + 2) continue; roof_hide_[k] = 1; q.push_back(j); } }
}

// ------------------------------------------------------------------------------------------------ quadros dos personagens
bool Game::image(Sprite* s, int an, int frame, int dir, const Actor* tint, Atlas::Slot& out, int& ox, int& oy) {
    if (!s || an < 0 || an >= static_cast<int>(s->anims.size())) return false;
    const Anim& A = s->anims[static_cast<std::size_t>(an)]; if (A.frames <= 0 || A.dirs <= 0) return false;
    frame = std::clamp(frame, 0, A.frames - 1); dir = A.dirs == 1 ? 0 : A.dirs == 32 ? dir % 32 : dir >= 8 && A.dirs == 4 ? dir / 8 % 4 : (dir % 8) * A.dirs / 8;
    char key[96]; std::snprintf(key, sizeof key, "%p/%d/%d/%d/%d", static_cast<const void*>(s), an, frame, dir, tint && (tint->has_skin || tint->has_hair || tint->has_tcol) ? tint->id + 1 : 0);
    const auto it = img_.find(key);
    if (it != img_.end()) { out = it->second.s; const ImgPos& p = img_pos_[key]; ox = p.ox; oy = p.oy; return out.page >= 0; }
    std::string e; const AnimData* d = s->open_anim(an, e); if (!d) { img_[key] = {}; img_pos_[key] = {0, 0}; return false; }
    const std::size_t ri = static_cast<std::size_t>(frame * A.dirs + dir); const FrameRect r = ri < A.rects.size() ? A.rects[ri] : FrameRect{};
    int w = r.x1 - r.x0, h = r.y1 - r.y0;
    for (int L = 0; L < 4; ++L) { const std::size_t k = static_cast<std::size_t>(L * A.frames * A.dirs + dir * A.frames + frame); if (k < d->img.size() && d->img[k].has) { w = std::max(w, d->img[k].x + d->img[k].z.w); h = std::max(h, d->img[k].y + d->img[k].z.h); } }
    Atlas::Slot sl; if (w > 0 && h > 0 && w <= 2048 && h <= 2048) {
        std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
        for (int L = 0; L < 4; ++L) {
            const std::size_t k = static_cast<std::size_t>(L * A.frames * A.dirs + dir * A.frames + frame); if (k >= d->img.size() || !d->img[k].has) continue;
            const float* col = !tint ? nullptr : L == 1 && tint->has_skin ? tint->skin : L == 2 && tint->has_hair ? tint->hair : L == 3 && tint->has_tcol ? tint->tcol : nullptr;
            const std::uint32_t* pal = d->pal[static_cast<std::size_t>(L)].data(); std::vector<std::uint32_t> tp;
            if (col) {                                             // HIPOTESE: rgb = cor, 4o = quanto troca, 5o = brilho (0,5 = neutro)
                tp = d->pal[static_cast<std::size_t>(L)]; const float a = std::clamp(col[3], 0.f, 1.f), g = std::clamp(col[4], 0.f, 1.f) * 2.f;
                for (std::uint32_t& c : tp) { const float R = static_cast<float>((c >> 16) & 255) / 255.f, G = static_cast<float>((c >> 8) & 255) / 255.f, B = static_cast<float>(c & 255) / 255.f, Y = (0.3f * R + 0.59f * G + 0.11f * B) * g * 1.3f; c = 0xFF000000u | (static_cast<std::uint32_t>(u8(R * (1 - a) + Y * col[0] * a)) << 16) | (static_cast<std::uint32_t>(u8(G * (1 - a) + Y * col[1] * a)) << 8) | u8(B * (1 - a) + Y * col[2] * a); }
                pal = tp.data();
            }
            blend_zar(d->img[k].z, pal, px.data(), w, h, d->img[k].x, d->img[k].y);
        }
        sl = atlas_.put(px.data(), w, h, true);
        if (sl.page < 0) return false;                             // folha cheia: limpa no proximo quadro
    }
    img_[key].s = sl; img_pos_[key] = {r.x0 - s->ox, r.y0 - s->oy}; ox = r.x0 - s->ox; oy = r.y0 - s->oy; out = sl;
    return sl.page >= 0;
}
bool Game::sprite_quads(Sprite* s, const Seq* q, int frame, int dir, V3 p, const Actor* tint, const float light[3], float alpha, std::vector<Quad>& out, float r[4]) {
    Atlas::Slot sl; int ox, oy; if (!s || !q || !image(s, q->anim, frame, dir, tint, sl, ox, oy)) return false;
    // (ox, oy) cai na quina da frente da caixa do sprite, e a posicao da entidade e o CENTRO dela: medido no BOS.exe (Hummer 21x21 = 63 px, caixote 4x4 = 12 px, gente 3x3 = 9 px)
    float sx, sy; iso(p.x - static_cast<float>(s->bx) * 0.5f, p.y, p.z - static_cast<float>(s->bz) * 0.5f, sx, sy); const float x = std::floor(sx + 0.5f) + static_cast<float>(ox), y = std::floor(sy + 0.5f) + static_cast<float>(oy); const float iw = atlas_.inv_w(sl.page), ih = atlas_.inv_h(sl.page);
    out.push_back({x, y, x + static_cast<float>(sl.w), y + static_cast<float>(sl.h), sl.page, static_cast<float>(sl.x) * iw, static_cast<float>(sl.y) * ih, static_cast<float>(sl.x + sl.w) * iw, static_cast<float>(sl.y + sl.h) * ih, {u8(light[0]), u8(light[1]), u8(light[2]), u8(alpha)}});
    r[0] = x; r[1] = y; r[2] = x + static_cast<float>(sl.w); r[3] = y + static_cast<float>(sl.h);
    return true;
}

// ------------------------------------------------------------------------------------------------ o quadro
void Game::project(V3 p, float& sx, float& sy) const { float cx, cy, x, y; iso(cam.x, cam.y, cam.z, cx, cy); iso(p.x, p.y, p.z, x, y); sx = (x - cx) * zoom + static_cast<float>(w_) * 0.5f; sy = (y - cy) * zoom + static_cast<float>(h_) * mid(); }
V3 Game::unproject(float px, float py, float y) const {
    float cx, cy; iso(cam.x, cam.y, cam.z, cx, cy); const float sx = (px - static_cast<float>(w_) * 0.5f) / zoom + cx, sy = (py - static_cast<float>(h_) * mid()) / zoom + cy;
    const float a = -sx / kPX, b = -(sy + y * kPY) / kPZ;           // z - x, x + z
    return {(b - a) * 0.5f, y, (b + a) * 0.5f};
}
bool Game::ground_at(float px, float py, V3& out) const {           // o piso mais alto que aparece neste ponto da tela
    const World& W = *world_; const Actor& P = W.actors[static_cast<std::size_t>(std::max(0, W.player))]; 
    const float top = std::min(static_cast<float>(W.mis.hi[1]) + 1.f, roof_on_ ? std::max(P.p.y + 5, roof_y_ - 1) : 1e9f), low = static_cast<float>(W.mis.lo[1]) - 1.f;
    bool any = false; V3 loose{};
    for (float y = std::min(top, 160.f); y >= std::max(low, -160.f); y -= 0.5f) { V3 p = unproject(px, py, y); float g; if (!W.ground(p.x, p.z, y - 2.55f, g) || std::fabs(g - y) > 0.3f) continue; p.y = g; if (W.walkable(p, g)) { out = p; return true; } if (!any) { any = true; loose = p; } }
    if (any) { for (int k = 0; k < 32; ++k) { const float q = static_cast<float>(k) * 2.4f, r = 1.f + static_cast<float>(k) * 0.18f; V3 t{loose.x + std::cos(q) * r, loose.y, loose.z + std::sin(q) * r}; float g; if (W.walkable(t, g)) { t.y = g; out = t; return true; } } }
    return false;
}

void Game::collect(int w, int h) {
    World& W = *world_; float cx, cy; iso(cam.x, cam.y, cam.z, cx, cy);
    const float vx0 = cx - static_cast<float>(w) * 0.5f / zoom - 2, vx1 = cx + static_cast<float>(w) * 0.5f / zoom + 2, vy0 = cy - static_cast<float>(h) * mid() / zoom - 2, vy1 = cy + static_cast<float>(h) * (1 - mid()) / zoom + 2;
    if (atlas_.dynamic_full()) { atlas_.reset_dynamic(); img_.clear(); img_pos_.clear(); }
    vis_.clear(); ++stamp_n_;
    const int c0 = std::max(0, static_cast<int>((vx0 - cx0_) / kCell)), c1 = std::min(cw_ - 1, static_cast<int>((vx1 - cx0_) / kCell)), r0 = std::max(0, static_cast<int>((vy0 - cy0_) / kCell)), r1 = std::min(ch_ - 1, static_cast<int>((vy1 - cy0_) / kCell));
    for (int r = r0; r <= r1; ++r) for (int c = c0; c <= c1; ++c) for (int i : cells_[static_cast<std::size_t>(r) * static_cast<std::size_t>(cw_) + static_cast<std::size_t>(c)]) {
        const std::size_t k = static_cast<std::size_t>(i); if (stamp_[k] == stamp_n_) continue; const TileDraw& d = td_[k];
        if (roof_hide_[k] || d.x >= vx1 || d.x + d.w <= vx0 || d.y >= vy1 || d.y + d.h <= vy0) continue;
        stamp_[k] = stamp_n_; state_[k] = 0; head_[k] = -1; vis_.push_back(i);
    }
    // os que se mexem: atores, objetos, tiros, efeitos
    dyn_.clear(); stats.sprites = 0; for (int i : faded_) fade_[static_cast<std::size_t>(i)] = 0; faded_.clear();
    const Actor* P = W.player >= 0 ? &W.actors[static_cast<std::size_t>(W.player)] : nullptr; const float ry = roof_y_; const bool roof = roof_on_;
    auto on = [&](const V3& p, float m) { float x, y; iso(p.x, p.y, p.z, x, y); return x > vx0 - m && x < vx1 + m && y > vy0 - m && y < vy1 + m * 1.6f; };
    auto cut = [&](const V3& p) { return roof && p.y >= ry - 0.5f; };
    auto add = [&](Dyn&& d) { if (!d.q.empty() && d.x1 > vx0 && d.x0 < vx1 && d.y1 > vy0 && d.y0 < vy1) { dyn_.push_back(std::move(d)); ++stats.sprites; } };
    auto grow = [](Dyn& d, const float r[4], bool first) { if (first) { d.x0 = r[0]; d.y0 = r[1]; d.x1 = r[2]; d.y1 = r[3]; } else { d.x0 = std::min(d.x0, r[0]); d.y0 = std::min(d.y0, r[1]); d.x1 = std::max(d.x1, r[2]); d.y1 = std::max(d.y1, r[3]); } };
    const float wu = (static_cast<float>(white_.x) + 1.f) * atlas_.inv_w(white_.page), wv = (static_cast<float>(white_.y) + 1.f) * atlas_.inv_h(white_.page);
    auto ring = [&](Dyn& d, const V3& p, float rad, std::uint32_t rgb, float al) {       // circulo no chao em volta dos pes
        float sx, sy; iso(p.x, p.y, p.z, sx, sy);
        for (int k = 0; k < 40; ++k) { const float q = static_cast<float>(k) * kPi / 20, x = sx + std::cos(q) * rad * 8.5f, y = sy + std::sin(q) * rad * 4.25f; d.q.push_back({x - 1.6f, y - 1.2f, x + 1.8f, y + 1.2f, white_.page, wu, wv, wu, wv, {static_cast<std::uint8_t>(rgb >> 16), static_cast<std::uint8_t>(rgb >> 8), static_cast<std::uint8_t>(rgb), u8(al)}}); }
    };
    if (seen_.size() < W.actors.size()) seen_.resize(W.actors.size(), 0.f);
    for (const Actor& a : W.actors) {
        if (!a.spr || !a.seq || a.off || a.riding >= 0 || !on(a.p, 260) || cut(a.p)) continue;
        const std::size_t ai = static_cast<std::size_t>(a.id); float al = 1;
        if (!a.player && !a.vehicle && !a.dead && !opt_.peaceful) { al = std::clamp((seen_[ai] - W.time) * 2.f, 0.f, 1.f); if (al <= 0.01f) continue; }   // quem o esquadrao nao ve nao aparece: inimigo ou neutro (conferido na missao 1 do original)
        Dyn d{}; float l[3], r[4]; light_at({a.p.x, a.p.y + 4, a.p.z}, l); bool first = true;
        if (!a.dead) { const std::uint32_t c = a.player ? 0x40E060 : a.hostile ? 0xE04030 : 0x60A0E0; const bool picked = a.player && std::find(team_sel_.begin(), team_sel_.end(), a.id) != team_sel_.end(); if (orig() && a.hostile) { ring(d, a.p, a.bx * 0.62f, 0xD81410, 0.95f); ring(d, a.p, a.bx * 0.52f, 0xA80C0A, 0.9f); } else if (picked || a.id == hover_actor_ || (P && P->target == a.id)) ring(d, a.p, a.bx * 0.62f, a.player ? 0xF0F0F0 : c, a.id == hover_actor_ || (P && a.id == P->id) ? 0.95f : 0.6f); }
        if (!sprite_quads(a.spr, a.seq, a.frame, a.dir, a.p, &a, l, al, d.q, r)) continue;
        if (a.vehicle && a.turret_spr && !a.dead) { const float dx = std::cos(a.tyaw), dz = std::sin(a.tyaw), sx = dx - dz, sy = -dx - dz; const int td = ((static_cast<int>(std::floor(std::atan2(sx, -sy) / (kPi / 16) + 0.5f)) % 32) + 36) % 32; const Seq* ts = a.turret_spr->seq("Parked"); float r2[4]; if (ts) { int tf = 0; for (int v : ts->frames) if (v >= 0) { tf = v; break; } if (sprite_quads(a.turret_spr, ts, tf, td, a.p, nullptr, l, al, d.q, r2)) { r[0] = std::min(r[0], r2[0]); r[1] = std::min(r[1], r2[1]); r[2] = std::max(r[2], r2[2]); r[3] = std::max(r[3], r2[3]); } } }      // a torre do tanque gira sozinha
        grow(d, r, first); const bool flat = a.dead || a.fallen; const float hx = a.bx * 0.5f - 0.25f, hz = a.bz * 0.5f - 0.25f, tall = flat ? 1.f : a.by * (a.stance == Stance::Stand ? 0.95f : a.stance == Stance::Crouch ? 0.6f : 0.25f);
        d.bx0 = a.p.x - hx; d.bx1 = a.p.x + hx; d.by0 = a.p.y; d.by1 = a.p.y + tall; d.bz0 = a.p.z - hz; d.bz1 = a.p.z + hz; add(std::move(d));
    }
    int oi = -1;
    for (const Object& o : W.objs) { ++oi;
        if (o.gone || o.hidden || !o.spr || !o.seq || o.kind == Object::LIGHT || !on(o.p, 260) || cut(o.p)) continue;
        Dyn d{}; float l[3], r[4]; light_at({o.p.x, o.p.y + 2, o.p.z}, l); if (oi == hover_obj_) for (float& c : l) c = std::min(1.f, c + 0.35f);
        if (oi == hover_obj_ && o.kind == Object::PICKUP) ring(d, o.p, 1.6f, 0xE8C860, 0.9f);
        if (!sprite_quads(o.spr, o.seq, o.frame, o.dir, o.p, nullptr, l, 1, d.q, r)) continue;
        grow(d, r, true); const float hx = o.bx * 0.5f - 0.1f, hz = o.bz * 0.5f - 0.1f; d.bx0 = o.p.x - hx; d.bx1 = o.p.x + hx; d.bz0 = o.p.z - hz; d.bz1 = o.p.z + hz; d.by0 = o.p.y; d.by1 = o.p.y + std::max(0.3f, o.by - 0.1f); add(std::move(d));
    }
    const float full[3] = {1, 1, 1};
    for (const Shot& s : W.shots) if (on(s.p, 100) && !cut(s.p)) { Dyn d{}; float r[4]; float sx, sy, ex, ey; iso(s.p.x, s.p.y, s.p.z, sx, sy); Sprite* sp = W.sprite(s.sprite); const float L = std::max(0.001f, std::hypot(s.d.x, s.d.z)); const float q = std::atan2((s.d.x - s.d.z), (s.d.x + s.d.z)); const int dir = ((static_cast<int>(std::floor(q / (kPi / 4) + 0.5f)) % 8) + 9) % 8; (void)L; const Seq* sq = sp ? (sp->seq("Default") ? sp->seq("Default") : sp->seqs.empty() ? nullptr : &sp->seqs[0]) : nullptr; int fr = 0; if (sq) { std::vector<int> f; for (int v : sq->frames) if (v >= 0) f.push_back(v); if (!f.empty()) fr = f[static_cast<std::size_t>(W.time * 15) % f.size()]; }
        if (!sprite_quads(sp, sq, fr, dir, s.p, nullptr, full, 1, d.q, r)) { iso(s.p.x - s.d.x * 0.04f, s.p.y - s.d.y * 0.04f, s.p.z - s.d.z * 0.04f, ex, ey); d.q.push_back({sx - 2, sy - 2, sx + 2, sy + 2, white_.page, wu, wv, wu, wv, {255, 210, 120, 255}}); r[0] = sx - 2; r[1] = sy - 2; r[2] = sx + 2; r[3] = sy + 2; }
        grow(d, r, true); d.bx0 = s.p.x - 0.5f; d.bx1 = s.p.x + 0.5f; d.by0 = s.p.y - 0.5f; d.by1 = s.p.y + 0.5f; d.bz0 = s.p.z - 0.5f; d.bz1 = s.p.z + 0.5f; add(std::move(d)); }
    for (const Fx& f : W.fx) if (f.spr && f.seq && on(f.p, 260) && !cut(f.p)) { Dyn d{}; float r[4], l[3]; if (f.flat) light_at(f.p, l); else std::copy(full, full + 3, l); if (!sprite_quads(f.spr, f.seq, f.frame, f.dir, f.p, nullptr, l, f.hold && f.ttl < 2 && f.ttl > 0 ? f.ttl / 2 : 1.f, d.q, r)) continue; grow(d, r, true); const float s = f.flat ? 1.5f : 1.f; d.bx0 = f.p.x - s; d.bx1 = f.p.x + s; d.bz0 = f.p.z - s; d.bz1 = f.p.z + s; d.by0 = f.p.y; d.by1 = f.p.y + (f.flat ? 0.1f : 6.f); if (!f.flat) { d.bx0 -= s * 2; d.bx1 -= s * 2; d.bz0 -= s * 2; d.bz1 -= s * 2; } add(std::move(d)); }
    if (mark_t_ > 0) { Dyn d{}; ring(d, mark_, 0.7f + 0.8f * mark_t_, 0xE8D060, mark_t_ * 1.4f); float sx, sy; iso(mark_.x, mark_.y, mark_.z, sx, sy); d.x0 = sx - 14; d.x1 = sx + 14; d.y0 = sy - 8; d.y1 = sy + 8; d.bx0 = mark_.x - 1; d.bx1 = mark_.x + 1; d.bz0 = mark_.z - 1; d.bz1 = mark_.z + 1; d.by0 = mark_.y; d.by1 = mark_.y + 0.1f; add(std::move(d)); }
}

void Game::flush(std::vector<Quad>& q) {
    if (q.empty()) return;
    std::size_t i = 0;
    while (i < q.size()) {
        const int tx = q[i].tex; glBindTexture(GL_TEXTURE_2D, atlas_.gl(tx)); glBegin(GL_QUADS); std::size_t n = 0;
        for (; i < q.size() && q[i].tex == tx && n < 12000; ++i, ++n) { const Quad& k = q[i]; auto col = [&](int i) { const int m = k.k[i]; glColor4ub(static_cast<GLubyte>(k.c[0] * m / 255), static_cast<GLubyte>(k.c[1] * m / 255), static_cast<GLubyte>(k.c[2] * m / 255), k.c[3]); };
            col(0); glTexCoord2f(k.u0, k.v0); glVertex2f(k.x0, k.y0); col(1); glTexCoord2f(k.u1, k.v0); glVertex2f(k.x1, k.y0); col(2); glTexCoord2f(k.u1, k.v1); glVertex2f(k.x1, k.y1); col(3); glTexCoord2f(k.u0, k.v1); glVertex2f(k.x0, k.y1); }
        glEnd(); ++stats.draws;
    }
    stats.quads += static_cast<int>(q.size()); q.clear();
}

void Game::draw_world(int w, int h) {
    World& W = *world_; const double t0 = now_s(); collect(w, h);
    // ---- ordem: cada sprite fica depois do que esta atras dele e antes do que esta na frente
    std::vector<std::pair<int, int>> front;                        // (proximo, sprite) encadeado por ladrilho
    const Actor* P = W.player >= 0 ? &W.actors[static_cast<std::size_t>(W.player)] : nullptr; float px = 0, py = 0; if (P) iso(P->p.x, P->p.y, P->p.z, px, py);
    for (std::size_t di = 0; di < dyn_.size(); ++di) {
        Dyn& d = dyn_[di]; const Box D{d.bx0, d.by0, d.bz0, d.bx1, d.by1, d.bz1}; const bool me = P && std::fabs((d.bx0 + d.bx1) * 0.5f - P->p.x) < 0.01f && std::fabs((d.bz0 + d.bz1) * 0.5f - P->p.z) < 0.01f;
        const int c0 = std::max(0, static_cast<int>((d.x0 - cx0_) / kCell)), c1 = std::min(cw_ - 1, static_cast<int>((d.x1 - cx0_) / kCell)), r0 = std::max(0, static_cast<int>((d.y0 - cy0_) / kCell)), r1 = std::min(ch_ - 1, static_cast<int>((d.y1 - cy0_) / kCell));
        for (int r = r0; r <= r1; ++r) for (int c = c0; c <= c1; ++c) for (int i : cells_[static_cast<std::size_t>(r) * static_cast<std::size_t>(cw_) + static_cast<std::size_t>(c)]) {
            const std::size_t k = static_cast<std::size_t>(i); if (stamp_[k] != stamp_n_) continue; const TileDraw& t = td_[k];
            if (t.x >= d.x1 || t.x + t.w <= d.x0 || t.y >= d.y1 || t.y + t.h <= d.y0) continue;
            if (static_cast<int>((std::max(t.x, d.x0) - cx0_) / kCell) != c && c != c0) continue;      // ja visto na celula anterior
            const TileInst& ti = W.mis.inst[k]; const Box B{static_cast<float>(ti.x0), static_cast<float>(ti.y0), static_cast<float>(ti.z0), static_cast<float>(ti.x1), static_cast<float>(ti.y1), static_cast<float>(ti.z1)};
            const int o = behind(B, D);
            if (o < 0) d.behind.push_back(i);
            else if (o > 0) {
                front.push_back({head_[k], static_cast<int>(di)}); head_[k] = static_cast<int>(front.size()) - 1;
                // parede/objeto alto na frente do jogador fica translucido
                if (me && (ti.y1 - ti.y0 >= 3 || static_cast<float>(ti.y0) > P->p.y + 4) && !fade_[k] && t.x < px + 14 && t.x + t.w > px - 14 && t.y < py - 4 && t.y + t.h > py - 58) { fade_[k] = 1; faded_.push_back(i); }
            }
        }
    }
    for (std::size_t a = 0; a < dyn_.size(); ++a) for (std::size_t b = a + 1; b < dyn_.size(); ++b) {
        Dyn &x = dyn_[a], &y = dyn_[b]; if (x.x0 >= y.x1 || y.x0 >= x.x1 || x.y0 >= y.y1 || y.y0 >= x.y1) continue;
        const int o = behind({x.bx0, x.by0, x.bz0, x.bx1, x.by1, x.bz1}, {y.bx0, y.by0, y.bz0, y.bx1, y.by1, y.bz1}); if (o < 0) y.behind.push_back(-1 - static_cast<int>(a)); else if (o > 0) x.behind.push_back(-1 - static_cast<int>(b));
    }
    std::sort(vis_.begin(), vis_.end(), [&](int a, int b) { return rank_[static_cast<std::size_t>(a)] < rank_[static_cast<std::size_t>(b)]; });
    std::vector<std::uint8_t> ds(dyn_.size(), 0); order_.clear(); order_.reserve(vis_.size() + dyn_.size());
    struct St { int n; std::uint32_t i; int f; }; std::vector<St> st; st.reserve(256);
    auto visit = [&](int root) {                                   // busca em profundidade: primeiro o que esta atras. Ladrilho = i, sprite = -1 - i
        auto enter = [&](int n) { std::uint8_t& s = n >= 0 ? state_[static_cast<std::size_t>(n)] : ds[static_cast<std::size_t>(-1 - n)]; if (s) return; s = 1; st.push_back({n, n >= 0 ? es_[static_cast<std::size_t>(n)] : 0u, n >= 0 ? head_[static_cast<std::size_t>(n)] : -1}); };
        enter(root);
        while (!st.empty()) {
            St& s = st.back(); int next = 0; bool got = false;
            if (s.n >= 0) {
                const std::uint32_t e = es_[static_cast<std::size_t>(s.n) + 1];
                while (s.i < e && !got) { const int j = static_cast<int>(ev_[s.i++]); if (stamp_[static_cast<std::size_t>(j)] == stamp_n_ && !state_[static_cast<std::size_t>(j)]) { next = j; got = true; } }
                while (!got && s.f >= 0) { const auto& f = front[static_cast<std::size_t>(s.f)]; s.f = f.first; if (!ds[static_cast<std::size_t>(f.second)]) { next = -1 - f.second; got = true; } }
            } else { const std::vector<int>& b = dyn_[static_cast<std::size_t>(-1 - s.n)].behind; while (s.i < b.size() && !got) { const int j = b[s.i++]; if (j >= 0 ? !state_[static_cast<std::size_t>(j)] : !ds[static_cast<std::size_t>(-1 - j)]) { next = j; got = true; } } }
            if (got) enter(next); else { order_.push_back(s.n); st.pop_back(); }
        }
    };
    for (int i : vis_) if (!state_[static_cast<std::size_t>(i)]) visit(i);
    for (std::size_t i = 0; i < dyn_.size(); ++i) if (!ds[i]) visit(-1 - static_cast<int>(i));
    stats.sort_ms = static_cast<float>((now_s() - t0) * 1000); stats.tiles = static_cast<int>(vis_.size()); stats.quads = stats.draws = 0;
    // ---- desenhar
    float cx, cy; iso(cam.x, cam.y, cam.z, cx, cy); cx = std::floor(cx * zoom + 0.5f) / zoom; cy = std::floor(cy * zoom + 0.5f) / zoom;
    const float hx = std::floor(static_cast<float>(w) * 0.5f), hy = std::floor(static_cast<float>(h) * mid());
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, w, h, 0, -1, 1); glMatrixMode(GL_MODELVIEW); glLoadIdentity(); glTranslatef(hx, hy, 0); glScalef(zoom, zoom, 1); glTranslatef(-cx, -cy, 0);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_ALPHA_TEST); glDisable(GL_FOG); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glEnable(GL_TEXTURE_2D); glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    const bool grow = std::fabs(zoom - std::round(zoom)) > 0.01f && zoom > 0.6f;
    quads_.clear(); quads_.reserve(order_.size() + 256);
    for (int n : order_) {
        if (n < 0) { for (const Quad& q : dyn_[static_cast<std::size_t>(-1 - n)].q) quads_.push_back(q); continue; }
        const std::size_t k = static_cast<std::size_t>(n); const TileDraw& d = td_[k]; const Tile& T = W.tiles[W.mis.inst[k].tile];
        const int nf = static_cast<int>(T.images.size()); const Atlas::Slot& s = tile_slot_[static_cast<std::size_t>(d.slot + (nf > 1 ? static_cast<int>(W.time * 8) % nf : 0))]; if (s.page < 0) continue;
        const float iw = atlas_.inv_w(s.page), ih = atlas_.inv_h(s.page);
        if (d.skirt) quads_.push_back({d.x, d.y + 7, d.x + static_cast<float>(s.w), d.y + 7 + static_cast<float>(s.h), s.page, static_cast<float>(s.x) * iw, static_cast<float>(s.y) * ih, static_cast<float>(s.x + s.w) * iw, static_cast<float>(s.y + s.h) * ih, {static_cast<std::uint8_t>(d.c[0] * 7 / 10), static_cast<std::uint8_t>(d.c[1] * 7 / 10), static_cast<std::uint8_t>(d.c[2] * 7 / 10), static_cast<std::uint8_t>(fade_[k] ? 0 : 255)}});
        const float e = grow && T.type == TILE_FLOOR ? 0.4f : 0.f;       // zoom quebrado: o piso cresce um tico para nao abrir frestas entre os losangos
        quads_.push_back({d.x - e, d.y - e, d.x + static_cast<float>(s.w) + e, d.y + static_cast<float>(s.h) + e, s.page, static_cast<float>(s.x) * iw, static_cast<float>(s.y) * ih, static_cast<float>(s.x + s.w) * iw, static_cast<float>(s.y + s.h) * ih, {d.c[0], d.c[1], d.c[2], static_cast<std::uint8_t>(fade_[k] ? 80 : 255)}});
        if (d.edge) {                                              // piso: o escuro acompanha o chao em cada canto; objeto em pe: um valor so, o do pe dele
            const TileInst& ti = W.mis.inst[k]; Quad& q = quads_.back(); const bool flat = T.type == TILE_FLOOR && ti.y1 - ti.y0 <= 2; const float y0 = static_cast<float>(ti.y0);
            const float base = flat ? 0.f : edge_at(static_cast<float>(ti.x0 + ti.x1) * 0.5f, static_cast<float>(ti.z0 + ti.z1) * 0.5f);
            auto at = [&](float x, float y) { if (!flat) return u8(base); const float a = -x / kPX, b = -(y + y0 * kPY) / kPZ; return u8(edge_at((b - a) * 0.5f, (b + a) * 0.5f)); };
            q.k[0] = at(q.x0, q.y0); q.k[1] = at(q.x1, q.y0); q.k[2] = at(q.x1, q.y1); q.k[3] = at(q.x0, q.y1); if (d.skirt && quads_.size() > 1) std::copy(q.k, q.k + 4, quads_[quads_.size() - 2].k);
        }
    }
    flush(quads_);
}

// ------------------------------------------------------------------------------------------------ interface
void Game::text(float x, float y, float px, const std::string& s, std::uint32_t rgb, int al, float a) {
    if (orig()) { const char* f = px < 19 ? "monitor" : px < 26 ? "medium" : "large"; if (const BmpFont* q = bfont(f)) { const float dy = std::max(0.f, (px * 1.15f - static_cast<float>(q->h)) * 0.5f); bmp(f, x + 1, y + dy + 1, s, 0, al, a * 0.85f); bmp(f, x, y + dy, s, rgb, al, a); return; } }
    const std::uint8_t c[4] = {static_cast<std::uint8_t>(rgb >> 16), static_cast<std::uint8_t>(rgb >> 8), static_cast<std::uint8_t>(rgb), u8(a)}, k[4] = {0, 0, 0, u8(a * 0.85f)}; const std::string t = latin(s);
    host_.ui->text("Gothic 821 Condensed BT", px, x + 1, y + 1, t, k, al); host_.ui->text("Gothic 821 Condensed BT", px, x, y, t, c, al);
}
void Game::frame_box(float x0, float y0, float x1, float y1, float a) { host_.ui->rect(x0 - 2, y0 - 2, x1 + 2, y1 + 2, 0.42f, 0.36f, 0.2f, a); host_.ui->rect(x0, y0, x1, y1, 0.07f, 0.075f, 0.06f, a); }
// icone do item (sequencia "guibig"/"guismall" do sprite) encaixado no retangulo da tela virtual
void Game::icon(Sprite* s, const char* sq, float x0, float y0, float x1, float y1) {
    const Seq* q = s ? s->seq(sq) : nullptr; if (!q && s) q = s->seq("guismall"); if (!q && s) q = s->seq("default"); if (!q) return;
    int fr = 0; for (int f : q->frames) if (f >= 0) { fr = f; break; }
    Atlas::Slot sl; int ox, oy; if (!image(s, q->anim, fr, 5, nullptr, sl, ox, oy)) return;
    const float k = std::min({(x1 - x0) / static_cast<float>(sl.w), (y1 - y0) / static_cast<float>(sl.h), 2.f}), w = static_cast<float>(sl.w) * k, h = static_cast<float>(sl.h) * k, x = (x0 + x1 - w) * 0.5f, y = (y0 + y1 - h) * 0.5f, iw = atlas_.inv_w(sl.page), ih = atlas_.inv_h(sl.page);
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, atlas_.gl(sl.page)); glBegin(GL_QUADS); glColor4ub(255, 255, 255, 255);
    const float u0 = static_cast<float>(sl.x) * iw, v0 = static_cast<float>(sl.y) * ih, u1 = static_cast<float>(sl.x + sl.w) * iw, v1 = static_cast<float>(sl.y + sl.h) * ih;
    glTexCoord2f(u0, v0); glVertex2f(x, y); glTexCoord2f(u1, v0); glVertex2f(x + w, y); glTexCoord2f(u1, v1); glVertex2f(x + w, y + h); glTexCoord2f(u0, v1); glVertex2f(x, y + h); glEnd();
}

void Game::hud_buttons(std::vector<Button>& b) const {
    const float bw = host_.touch ? 86.f : 74.f, bh = host_.touch ? 44.f : 26.f, g = 5.f; const Actor& P = world_->actors[static_cast<std::size_t>(world_->player)];
    const char* st = P.want == Stance::Stand ? L("STAND", "EM PE") : P.want == Stance::Crouch ? L("CROUCH", "AGACHADO") : L("PRONE", "DEITADO");
    struct B { const char* t; int a; bool on; };
    std::vector<B> v{{L("BAG", "MOCHILA"), A_BAG, panel == BAG}, {L("WEAPON", "ARMA"), A_WPN, false}, {L("MODE", "MODO"), A_MODE, false}, {L("RELOAD", "RECARR."), A_RELOAD, false}, {st, A_STANCE, false}, {run_ ? L("RUN", "CORRER") : L("WALK", "ANDAR"), A_RUN, run_}, {L("HEAL", "CURAR"), A_HEAL, false}, {L("MISSION", "MISSAO"), A_PIP, panel == PIP}, {"MENU", A_MENU, panel == PAUSE}};
    float x = 512.f - (static_cast<float>(v.size()) * (bw + g) - g) * 0.5f; const float y = gy1_ - 8.f - bh;
    for (const B& i : v) { b.push_back({x, y, x + bw, y + bh, i.t, i.a, 0, i.on, ""}); x += bw + g; }
    if (host_.touch) {                                             // botoes grandes para o dedao, na direita
        const float s = 96.f; float yy = gy1_ - 150.f - s;
        b.push_back({gx1_ - 14 - s, yy, gx1_ - 14, yy + s, L("ATTACK", "ATACAR"), A_ATTACK, 0, false, ""}); yy -= 76.f;
        b.push_back({gx1_ - 14 - s, yy, gx1_ - 14, yy + 66.f, L("USE", "USAR"), A_USE, 0, false, ""});
    }
}

void Game::draw_panel(std::vector<Button>& b) {
    World* W = world_.get(); const float X0 = 162, X1 = 862, Y0 = 96, Y1 = 628;
    auto btn = [&](float x0, float y0, float x1, float y1, const std::string& t, int a, int arg = 0, bool on = false) { b.push_back({x0, y0, x1, y1, t, a, arg, on, ""}); };
    auto head = [&](const std::string& t) { frame_box(X0, Y0, X1, Y1, 0.95f); text(X0 + 16, Y0 + 8, 26, t, 0xF0D070); btn(X1 - 96, Y0 + 10, X1 - 12, Y0 + 40, L("CLOSE", "FECHAR"), A_CLOSE); };
    auto label = [&](const Item& i) { std::string s = i.title; if (i.kind != Item::WEAPON ? i.count > 1 : i.count > 1) s += " x" + std::to_string(i.count); if (i.kind == Item::WEAPON && i.w && i.w->clip > 0) s += "  [" + std::to_string(i.loaded) + "/" + std::to_string(i.w->clip) + "]"; return s; };
    auto rows = [&](const std::vector<Item>& v, float x0, float x1, float y0, float y1, int& sc, int action, int up, int down, const Actor* own) {
        const float rh = 44; const int n = static_cast<int>((y1 - y0) / rh); sc = std::clamp(sc, 0, std::max(0, static_cast<int>(v.size()) - n));
        for (int k = 0; k < n && k + sc < static_cast<int>(v.size()); ++k) { const int i = k + sc; const Item& it = v[static_cast<std::size_t>(i)]; const float y = y0 + static_cast<float>(k) * rh; const bool eq = own && (own->hand == i || own->armour == i);
            host_.ui->rect(x0, y, x1, y + rh - 3, action == A_SEL && sel_ == i ? 0.32f : 0.15f, action == A_SEL && sel_ == i ? 0.27f : 0.15f, action == A_SEL && sel_ == i ? 0.1f : 0.12f, 1.f); icon(W->sprite(it.sprite), "guismall", x0 + 4, y + 2, x0 + 84, y + rh - 5);
            text(x0 + 92, y + 11, 18, label(it), eq ? 0x90E070 : 0xE8D9A0); if (eq) text(x1 - 8, y + 12, 15, L("equipped", "em uso"), 0x90E070, 2); Button q{x0, y, x1, y + rh - 3, "", action, i, false, ""}; b.push_back(q); }
        if (sc > 0) btn(x1 - 44, y1 + 2, x1, y1 + 28, "^", up); if (sc + n < static_cast<int>(v.size())) btn(x1 - 92, y1 + 2, x1 - 48, y1 + 28, "v", down);
    };
    if (panel == BAG && W) {
        Actor& P = W->actors[static_cast<std::size_t>(W->player)]; head(L("Inventory", "Mochila")); rows(P.inv, X0 + 14, X0 + 400, Y0 + 82, Y1 - 42, scroll_, A_SEL, A_UP, A_DOWN, &P);
        const float cx = X0 + 414; if (sel_ >= 0 && sel_ < static_cast<int>(P.inv.size())) {
            const Item& it = P.inv[static_cast<std::size_t>(sel_)]; host_.ui->rect(cx, Y0 + 52, X1 - 14, Y0 + 190, 0.12f, 0.12f, 0.1f, 1); icon(W->sprite(it.sprite), "guibig", cx + 6, Y0 + 56, X1 - 20, Y0 + 186); text(cx, Y0 + 198, 21, it.title, 0xF0D070);
            float y = Y0 + 226; auto ln = [&](const std::string& s, std::uint32_t c = 0xC8BC90) { if (y < Y1 - 110) text(cx, y, 16, s, c); y += 20; }; char t[160];
            if (it.w) { const Weapon& w = *it.w; std::snprintf(t, sizeof t, L("Damage %d-%d  Weight %.1f", "Dano %d-%d  Peso %.1f"), w.dmin, w.dmax, static_cast<double>(w.weight)); ln(t); ln(w.cls + (w.ammo_type.empty() ? "" : "  -  " + w.ammo_type)); for (const WMode& m : w.modes) { std::snprintf(t, sizeof t, L("%s: range %.0f, x%.2g damage, %d AP", "%s: alcance %.0f, dano x%.2g, %d AP"), m.name.c_str(), static_cast<double>(m.range / 4), static_cast<double>(m.mult), m.ap); ln(t, 0xA8A080); } }
            if (it.kind == Item::ARMOUR) { std::snprintf(t, sizeof t, "AC %d", it.ac); ln(t); std::snprintf(t, sizeof t, L("DT normal %d  energy %d  fire %d  explosion %d", "DT normal %d  energia %d  fogo %d  explosao %d"), it.dt[0], it.dt[1], it.dt[2], it.dt[5]); ln(t); std::snprintf(t, sizeof t, "DR %d%%  %d%%  %d%%  %d%%", it.dr[0], it.dr[1], it.dr[2], it.dr[5]); ln(t); }
            if (!it.w && it.kind != Item::ARMOUR) for (const std::string& q : item_notes(it)) ln(q);
            const auto d = W->text.find("desc_" + low(it.key)); if (d != W->text.end()) { std::string s = d->second, l; y += 4; std::size_t p = 0; while (p < s.size()) { const std::size_t e = s.find(' ', p); const std::string word = s.substr(p, e == std::string::npos ? std::string::npos : e - p); if (tw(16, l + " " + word) > X1 - 20 - cx) { ln(l, 0x989070); l = word; } else l += (l.empty() ? "" : " ") + word; if (e == std::string::npos) break; p = e + 1; } ln(l, 0x989070); }
            const bool can = it.kind == Item::WEAPON || it.kind == Item::ARMOUR; btn(cx, Y1 - 96, cx + 130, Y1 - 60, can ? ((P.hand == sel_ || P.armour == sel_) ? L("REMOVE", "TIRAR") : L("EQUIP", "EQUIPAR")) : it.kind != Item::MISC ? L("USE", "USAR") : "-", can ? A_EQUIP : it.kind != Item::MISC ? A_USEITEM : A_NONE, sel_); btn(cx + 140, Y1 - 96, cx + 270, Y1 - 60, L("DROP", "LARGAR"), A_DROP, sel_);
        }
        char t[200]; std::snprintf(t, sizeof t, "ST %d  PE %d  EN %d  CH %d  IN %d  AG %d  LK %d   HP %d/%d", P.special[0], P.special[1], P.special[2], P.special[3], P.special[4], P.special[5], P.special[6], P.hp, P.hp_max); text(X0 + 14, Y0 + 44, 17, t, 0xB0A880);
    } else if (panel == LOOT && W && loot_ >= 0 && loot_ < static_cast<int>(W->objs.size())) {
        Object& o = W->objs[static_cast<std::size_t>(loot_)]; const Actor& P = W->actors[static_cast<std::size_t>(W->player)]; head(o.title);
        text(X0 + 14, Y0 + 56, 18, L("Contents (tap to take)", "Conteudo (toque para pegar)"), 0xB0A880); text(X0 + 360, Y0 + 56, 18, L("You (tap to store)", "Voce (toque para guardar)"), 0xB0A880);
        rows(o.items, X0 + 14, X0 + 342, Y0 + 82, Y1 - 60, scroll_, A_TAKE, A_UP, A_DOWN, nullptr); rows(P.inv, X0 + 360, X1 - 14, Y0 + 82, Y1 - 60, scroll2_, A_PUT, A_UP2, A_DOWN2, &P); if (o.items.empty()) text(X0 + 178, Y0 + 180, 20, L("(empty)", "(vazio)"), 0x888060, 1);
        btn(X0 + 14, Y1 - 48, X0 + 184, Y1 - 12, L("TAKE ALL (T)", "PEGAR TUDO (T)"), A_TAKEALL);
    } else if (panel == SCENES) {
        head("Fallout Tactics  -  " + std::string(L("scene selection (experimental)", "escolha da cena (experimental)"))); const char* tabs[4] = {L("TEST SCENES", "CENAS DE TESTE"), L("CAMPAIGN", "CAMPANHA"), L("TUTORIAL / SPECIAL", "TUTORIAL / ESPECIAL"), L("ENCOUNTERS", "ENCONTROS")};
        for (int i = 0; i < 4; ++i) btn(X0 + 14 + static_cast<float>(i) * 169, Y0 + 50, X0 + 14 + static_cast<float>(i) * 169 + 162, Y0 + 82, tabs[i], A_TAB, i, scene_tab_ == i);
        const std::vector<Scene>& v = scenes_[scene_tab_]; const int cols = scene_tab_ == 0 ? 1 : 3, per = 12 * cols; scroll_ = std::clamp(scroll_, 0, std::max(0, (static_cast<int>(v.size()) - per + cols - 1) / cols)); const float cw = (X1 - X0 - 28) / static_cast<float>(cols);
        for (int k = 0; k < per && k + scroll_ * cols < static_cast<int>(v.size()); ++k) { const int i = k + scroll_ * cols; const float x = X0 + 14 + static_cast<float>(k % cols) * cw, y = Y0 + 96 + static_cast<float>(k / cols) * 33; btn(x, y, x + cw - 6, y + 29, v[static_cast<std::size_t>(i)].title, A_PLAY, i); }
        if (scroll_ > 0) btn(X1 - 110, Y1 - 36, X1 - 64, Y1 - 8, "^", A_UP); if ((scroll_ + 12) * cols < static_cast<int>(v.size())) btn(X1 - 58, Y1 - 36, X1 - 12, Y1 - 8, "v", A_DOWN);
        btn(X0 + 14, Y1 - 36, X0 + 214, Y1 - 8, L("BACK TO MAIN MENU", "VOLTAR AO MENU"), A_EXIT); text(X0 + 228, Y1 - 30, 14, L("Needs your own copy of Fallout Tactics. Rules are F3VB's own.", "Usa a sua copia do Fallout Tactics. As regras sao do F3VB."), 0x888060);
    } else if (panel == PAUSE || panel == HELP) {
        head(panel == HELP ? L("Controls", "Controles") : L("Paused", "Pausado"));
        if (panel == PAUSE) { float y = Y0 + 70; std::vector<std::pair<const char*, int>> v{{L("RESUME", "CONTINUAR"), A_RESUME}, {L("OPTIONS", "OPCOES"), A_OPTIONS}, {L("CONTROLS", "CONTROLES"), A_HELP}, {in_campaign_ ? L("RESTART MISSION", "RECOMECAR A MISSAO") : L("RESTART SCENE", "RECOMECAR A CENA"), in_campaign_ ? A_RETRY : A_RESTART}};
            if (in_campaign_) v.push_back({L("ABANDON MISSION (WORLD MAP)", "LARGAR A MISSAO (MAPA-MUNDI)"), A_WORLD}), v.push_back({skip_ask_ ? L("SURE? CLICK AGAIN TO SKIP", "TEM CERTEZA? CLIQUE DE NOVO") : L("SKIP MISSION (counts as won)", "PULAR A MISSAO (conta como vitoria)"), A_SKIP}); else v.push_back({L("SCENE SELECTION", "ESCOLHER OUTRA CENA"), A_SCENES}); v.push_back({L("BACK TO MAIN MENU", "VOLTAR AO MENU"), A_HOME}); for (const auto& i : v) { btn(342, y, 682, y + 44, i.first, i.second); y += 54; } }
        else { float y = Y0 + 52; const std::pair<const char*, const char*> k[] = {{L("Left click", "Clique esquerdo"), L("move / attack / use / talk", "andar / atacar / usar / falar")}, {L("Drag left", "Arrastar esquerdo"), L("select squad members with a box", "selecionar gente do esquadrao com a caixa")}, {L("Right click / drag", "Clique direito / arrastar"), L("stop / move the camera", "parar / mover a camera")}, {"1-6, F1-F6, Tab", L("pick a member (Shift adds), next member", "escolher quem (Shift soma), proximo")}, {"0, F12", L("whole squad", "esquadrao todo")}, {"W A S D, Shift", L("walk, walk/run", "andar, andar/correr")}, {L("Space / E", "Espaco / E"), L("attack nearest enemy / use nearest thing", "atacar o inimigo perto / usar o que esta perto")}, {"R / B / Q", L("reload / firing mode / next weapon", "recarregar / modo de tiro / proxima arma")}, {"C / Z / X", L("crouch / prone / stop", "agachar / deitar / parar")}, {", . /", L("sentry: off, return fire, fire at will", "sentinela: desligada, responde, atira")}, {"H / I / K / P", L("heal / inventory / character / Pip-Boy", "curar / mochila / ficha / Pip-Boy")}, {"Enter", L("start turn based combat / end turn", "comecar os turnos / terminar a vez")}, {L("Wheel, Home", "Roda, Home"), L("zoom, camera back to the squad", "zoom, camera volta ao esquadrao")}};
            for (const auto& i : k) { text(X0 + 20, y, 18, i.first, 0xF0D070); text(X0 + 210, y, 18, i.second); y += 29; } }
    }
}

void Game::draw_hud(int w, int h) {
    f3v::GuiGL& U = *host_.ui; if (!tried_ui_) open_ui(); U.set_zoom(orig() ? 1.28f : 1.f); U.begin(w, h); U.to_virtual(0, 0, gx0_, gy0_); U.to_virtual(w, h, gx1_, gy1_); btns_.clear();
    if (world_ && load_stage_ == 0) {
        World& W = *world_; const Actor& P = W.actors[static_cast<std::size_t>(W.player)]; const float vs = U.scale();
        if (!orig()) for (const FloatText& t : W.texts) {      // o original nao mostra numeros nem barras em cima das pessoas
            float sx, sy, vx, vy; project(t.p, sx, sy); U.to_virtual(static_cast<int>(sx), static_cast<int>(sy), vx, vy); text(vx, vy - 20 - t.age * 26, 18, t.t, t.rgb, 1, std::clamp(2.f - t.age * 1.4f, 0.f, 1.f)); }
        auto bar = [&](float x, float y, float ww, float hh, float k, float r, float g, float bb) { U.rect(x - 1, y - 1, x + ww + 1, y + hh + 1, 0, 0, 0, 0.8f); U.rect(x, y, x + ww * std::clamp(k, 0.f, 1.f), y + hh, r, g, bb, 0.95f); };
        auto over = [&](const Actor& a) { float sx, sy, vx, vy; project({a.p.x, a.p.y + a.by + 1.5f, a.p.z}, sx, sy); U.to_virtual(static_cast<int>(sx), static_cast<int>(sy), vx, vy); (void)vs; bar(vx - 22, vy, 44, 4, static_cast<float>(a.hp) / static_cast<float>(a.hp_max), a.hostile ? 0.85f : 0.3f, a.hostile ? 0.2f : 0.7f, 0.15f); };
        if (!orig()) for (const Actor& a : W.actors) if (!a.dead && !a.player && a.id != hover_actor_ && (a.id == P.target || W.time - a.hurt_t < 3) && visible(a)) over(a);
        if (panel == NONE && hover_actor_ >= 0 && orig()) {      // como no original: nome e estado embaixo do cursor, na fonte com contorno
            const Actor& a = W.actors[static_cast<std::size_t>(hover_actor_)]; if (!a.dead) { float vx, vy; U.to_virtual(mx_, my_, vx, vy); const float q = static_cast<float>(a.hp) / static_cast<float>(std::max(1, a.hp_max)); const std::uint32_t c = q > .75f ? 0x88B868 : 0x9CA850; const char* st = a.vehicle ? "" : q >= 1 ? "Unhurt" : q > .75f ? "Hurt" : q > .4f ? "Wounded" : q > .15f ? "Badly wounded" : "Almost dead"; float y = vy + 30; bmp("monitor_outline", vx + 4, y, a.title, c); y += 12; const bool aw = P.build.rank(PK_AWARE) > 0; if (*st) { bmp("monitor_outline", vx + 4, y, aw ? std::string(st) + " (" + std::to_string(a.hp) + "/" + std::to_string(a.hp_max) + ")  " + W.weapon(a).title : st, c); y += 12; } if (a.hostile) bmp("monitor_outline", vx + 12, vy + 20, std::to_string(static_cast<int>(W.hit_chance(P, a) * 100 + 0.5f)) + "%", 0xFFFFFF, 1); } }
        else if (panel == NONE && hover_actor_ >= 0) { const Actor& a = W.actors[static_cast<std::size_t>(hover_actor_)]; if (!a.dead) { over(a); float sx, sy, vx, vy; project({a.p.x, a.p.y + a.by + 1.5f, a.p.z}, sx, sy); U.to_virtual(static_cast<int>(sx), static_cast<int>(sy), vx, vy); char t[200]; if (a.hostile) std::snprintf(t, sizeof t, "%s  %d%%", a.title.c_str(), static_cast<int>(W.hit_chance(P, a) * 100 + 0.5f)); else std::snprintf(t, sizeof t, "%s%s", a.title.c_str(), a.hp < a.hp_max && !a.vehicle ? L("  (hurt)", "  (ferido)") : ""); text(vx, vy - 22, 18, t, a.hostile ? 0xFF9070 : 0xA0D0FF, 1); } }
        else if (panel == NONE && hover_obj_ >= 0 && hover_obj_ < static_cast<int>(W.objs.size())) { const Object& o = W.objs[static_cast<std::size_t>(hover_obj_)]; float vx, vy; U.to_virtual(mx_, my_, vx, vy); text(vx, vy - 26, 18, o.title + (o.locked ? L(" (locked)", " (trancado)") : ""), 0xF0E0A0, 1); }
        for (const Actor& a : W.actors) if (a.say_left > 0 && !a.dead && !a.off && visible(a)) { float sx, sy, vx, vy; project({a.p.x, a.p.y + a.by + 2.5f, a.p.z}, sx, sy); U.to_virtual(static_cast<int>(sx), static_cast<int>(sy), vx, vy); std::vector<std::string> l; wrap(a.saying, 260, 15, l); if (orig()) { float yy = vy - 13.f * static_cast<float>(l.size()); for (const std::string& q : l) { bmp("monitor_outline", vx, yy, q, 0xFFFFFF, 1, std::clamp(a.say_left * 2, 0.f, 1.f)); yy += 13; } continue; } float yy = vy - 18.f * static_cast<float>(l.size()); for (const std::string& q : l) { text(vx, yy, 15, q, 0x90F090, 1, std::clamp(a.say_left * 2, 0.f, 1.f)); yy += 17; } }
        const bool bar_first = orig() && host_.classic_hud && !host_.touch; if (!bar_first) draw_tabs(btns_);
        if (host_.classic_hud && !host_.touch) { draw_bar(btns_); if (bar_first) draw_tabs(btns_); goto after_hud; }
        {
        // vida, AP e arma
        const float by = gy1_ - (host_.touch ? 128.f : 84.f), lx = gx0_ + 12; frame_box(lx, by, lx + 196, gy1_ - 10, 0.8f); char t[200];
        std::snprintf(t, sizeof t, "HP %d/%d", P.hp, P.hp_max); text(lx + 8, by + 4, 18, t); bar(lx + 88, by + 9, 98, 9, static_cast<float>(P.hp) / static_cast<float>(P.hp_max), P.hp * 3 < P.hp_max ? 0.85f : 0.35f, P.hp * 3 < P.hp_max ? 0.2f : 0.75f, 0.2f);
        std::snprintf(t, sizeof t, "AP %.0f/%.0f", static_cast<double>(std::floor(P.ap)), static_cast<double>(P.ap_max)); text(lx + 8, by + 26, 18, t); bar(lx + 88, by + 31, 98, 9, P.ap / P.ap_max, 0.85f, 0.7f, 0.25f);
        std::snprintf(t, sizeof t, L("Enemies %d   Kills %d", "Inimigos %d   Mortes %d"), W.enemies_left(), W.kills); text(lx + 8, by + 48, 16, t, 0xB0A880);
        const float rx = gx1_ - 12; frame_box(rx - 236, by, rx, gy1_ - 10, 0.8f); const Item& hi = W.hand(P); const Weapon& wp = W.weapon(P); const WMode& m = W.mode(P);
        if (hi.w) icon(W.sprite(hi.sprite), "guibig", rx - 232, by + 3, rx - 122, gy1_ - 14);
        text(rx - 116, by + 4, 17, wp.title, 0xF0D070); text(rx - 116, by + 24, 16, m.name + "  " + std::to_string(m.ap) + " AP"); if (wp.clip > 0) { int res = 0; for (const Item& i : P.inv) if (i.kind == Item::AMMO && i.ammo_type == wp.ammo_type) res += i.count; std::snprintf(t, sizeof t, "%d/%d  (%d)", hi.loaded, wp.clip, res); text(rx - 116, by + 44, 18, t, hi.loaded == 0 ? 0xFF7050 : 0xE8D9A0); } else if (hi.count > 1) text(rx - 116, by + 44, 18, "x" + std::to_string(hi.count));
        }
        after_hud:
        { float y = gy0_ + 10; for (const auto& s : msgs_) { text(gx0_ + 14, y, 17, s.first, 0xD8E0A8, 0, std::clamp(s.second, 0.f, 1.f)); y += 20; } }
        net_hud(); if (P.dead && !in_campaign_ && panel == NONE && !net_live()) { text(512, 300, 44, L("YOU DIED", "VOCE MORREU"), 0xE04030, 1); btns_.push_back({412, 360, 612, 404, L("TRY AGAIN", "TENTAR DE NOVO"), A_RESTART, 0, false, ""}); }
        else if (win_t_ > 0 && win_t_ < 8) text(512, 150, 36, L("AREA CLEAR", "AREA LIMPA"), 0x90E070, 1, std::clamp(8 - win_t_, 0.f, 1.f));
        if (!host_.classic_hud || host_.touch) hud_buttons(btns_);
    } else if (orig() && load_stage_) draw_loading(); else { U.rect(-3000, -3000, 4000, 4000, 0.03f, 0.035f, 0.03f, 1); if (load_stage_) { text(512, 340, 34, "Fallout Tactics", 0xF0D070, 1); text(512, 390, 22, L("Loading...", "Carregando..."), 0xC8BC90, 1); } }
    if (panel != NONE && !load_stage_) {
        const bool keep = orig() && world_ && !host_.touch && host_.classic_hud && !full_page() && panel != TALK && panel != TEXTBOX;      // no original a barra continua embaixo das janelas
        std::vector<Button> bar; if (keep) for (Button& q : btns_) if (q.y0 > gy1_ - 130) bar.push_back(q); if (!orig()) U.rect(-3000, -3000, 4000, 4000, 0, 0, 0, 0.35f); btns_.swap(bar);
        const bool mine = (net_page() && draw_net(btns_)) || (orig() && !net_page() && draw_orig(btns_)); if (mine && net_page()) ask_box(btns_); if (!mine) { if (orig()) U.rect(-3000, -3000, 4000, 4000, 0, 0, 0, 0.35f); if (!draw_screen(btns_)) draw_panel(btns_); } else if (ask_ && !btns_.empty()) {}
    }
    float vx, vy; U.to_virtual(mx_, my_, vx, vy);
    for (const Button& b : btns_) { if (b.t.empty() && b.icon.empty()) continue; const bool hv = !host_.touch && vx >= b.x0 && vx < b.x1 && vy >= b.y0 && vy < b.y1; if (b.style) { draw_button(b, hv); continue; }
        if (!b.icon.empty()) { const Art& f = art(b.icon + (b.on ? "_dn.zar" : "_up.zar")); if (f.id) { draw_art(f, b.x0, b.y0, b.x1, b.y1, 0, 0, 1, 1, b.on && b.rgb ? b.rgb : hv && !b.on ? 0xFFFFFF : 0xE8E8E8); if (!b.t.empty()) { float px = std::min(16.f, (b.y1 - b.y0) * 0.72f); while (px > 9 && tw(px, latin(b.t)) > b.x1 - b.x0 - 8) px -= 1; text((b.x0 + b.x1) * 0.5f, (b.y0 + b.y1) * 0.5f - px * 0.6f, px, b.t, hv || b.on ? 0xFFF0B0 : 0xE0D8B8, 1); } continue; } } U.rect(b.x0 - 1, b.y0 - 1, b.x1 + 1, b.y1 + 1, 0.55f, 0.46f, 0.22f, 0.9f); U.rect(b.x0, b.y0, b.x1, b.y1, b.on ? 0.34f : hv ? 0.24f : 0.12f, b.on ? 0.27f : hv ? 0.21f : 0.12f, b.on ? 0.08f : 0.1f, 0.88f); float px = std::min(18.f, (b.y1 - b.y0) * 0.62f); while (px > 9 && tw(px, latin(b.t)) > b.x1 - b.x0 - 6) px -= 1; text((b.x0 + b.x1) * 0.5f, (b.y0 + b.y1) * 0.5f - px * 0.58f, px, b.t, hv || b.on ? 0xFFE8A0 : 0xD8C890, 1); }
    if (boxsel_) { float ax, ay; U.to_virtual(bx0_, by0_, ax, ay); const float lx = std::min(ax, vx), rx = std::max(ax, vx), ty = std::min(ay, vy), by = std::max(ay, vy); U.rect(lx, ty, rx, ty + 1.5f, 0.9f, 0.9f, 0.9f, 0.8f); U.rect(lx, by, rx, by + 1.5f, 0.9f, 0.9f, 0.9f, 0.8f); U.rect(lx, ty, lx + 1.5f, by, 0.9f, 0.9f, 0.9f, 0.8f); U.rect(rx, ty, rx + 1.5f, by, 0.9f, 0.9f, 0.9f, 0.8f); }
    if (toast_t_ > 0 && orig()) { if (panel != BRIEF && panel != DEBRIEF && panel != PIP && panel != TALK && panel != TEXTBOX) { const float w = bmp_w("monitor", toast_) * 0.5f + 8, y = full_page() ? gy1_ - 22.f : gy1_ - 156.f; U.rect(512 - w, y - 4, 512 + w, y + 14, 0.25f, 0.97f, 0.2f, 1); U.rect(513 - w, y - 3, 511 + w, y + 13, 0, 0.05f, 0, 1); bmp("monitor", 512, y, toast_, 0x3FF836, 1); } }
    else if (toast_t_ > 0) text(512, gy0_ + 70, 22, toast_, 0xFFE090, 1, std::clamp(toast_t_, 0.f, 1.f));
    draw_tip(); draw_cursor(); U.end(); U.set_zoom(orig() ? 1.28f : 1.f);
}

void Game::render(int w, int h) {
    w_ = std::max(1, w); h_ = std::max(1, h);
    if (load_stage_ >= 3) { finish_load(); load_stage_ = 0; }
    glViewport(0, 0, w, h); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (world_ && load_stage_ == 0) draw_world(w, h);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    draw_hud(w, h);
    if (load_stage_) ++load_stage_;
}

// ------------------------------------------------------------------------------------------------ atualizar
int Game::nearest_foe() const { const World& W = *world_; const Actor& P = W.actors[static_cast<std::size_t>(W.player)]; int b = -1; float bd = 1e9f; for (const Actor& a : W.actors) if (a.hostile && !a.dead && seen_[static_cast<std::size_t>(a.id)] > W.time) { const float d = std::hypot(a.p.x - P.p.x, a.p.z - P.p.z) + std::fabs(a.p.y - P.p.y) * 2; if (d < bd) { bd = d; b = a.id; } } return b; }
int Game::nearest_object() const { const World& W = *world_; const Actor& P = W.actors[static_cast<std::size_t>(W.player)]; int b = -1; float bd = 22; for (std::size_t i = 0; i < W.objs.size(); ++i) { const Object& o = W.objs[i]; if (o.gone || o.broken || o.kind == Object::LIGHT || o.kind == Object::SCENERY || o.hidden || o.kind == Object::BREAKABLE || std::fabs(o.p.y - P.p.y) > 8 || (o.kind == Object::CORPSE && o.items.empty())) continue; const float d = std::hypot(o.p.x - P.p.x, o.p.z - P.p.z); if (d < bd) { bd = d; b = static_cast<int>(i); } } return b; }
void Game::pick(int x, int y) {                                     // o que esta debaixo do cursor
    hover_actor_ = hover_obj_ = -1; if (!world_ || load_stage_ || panel != NONE) return; World& W = *world_;
    float cx, cy; iso(cam.x, cam.y, cam.z, cx, cy); const float sx = (static_cast<float>(x) - static_cast<float>(w_) * 0.5f) / zoom + cx, sy = (static_cast<float>(y) - static_cast<float>(h_) * mid()) / zoom + cy; const float m = host_.touch ? 10.f : 2.f; float best = 1e9f;
    for (const Actor& a : W.actors) { if (a.dead || a.off || a.riding >= 0 || a.id == W.player || !visible(a)) continue; float px, py; iso(a.p.x, a.p.y, a.p.z, px, py); const float hh = a.by * (a.stance == Stance::Stand && !a.fallen ? 1.f : a.stance == Stance::Crouch ? 0.65f : 0.35f) * kPY, hw = a.vehicle && a.spr ? static_cast<float>(a.spr->bx) * 4.f : std::max(10.f, a.bx * 4.2f), low = a.vehicle && a.spr ? static_cast<float>(a.spr->bx) * 2.2f : 6.f; if (sx > px - hw - m && sx < px + hw + m && sy < py + low + m && sy > py - hh - (a.vehicle ? low : 0.f) - m) { const float d = std::fabs(sx - px) + std::fabs(sy - (py - hh / 2)) * 0.4f; if (d < best) { best = d; hover_actor_ = a.id; } } }
    if (hover_actor_ >= 0) return;
    for (std::size_t i = 0; i < W.objs.size(); ++i) { const Object& o = W.objs[i]; if (o.gone || o.hidden || (!o.spr && o.kind != Object::CORPSE) || o.kind == Object::LIGHT || o.kind == Object::SCENERY || (o.kind == Object::CORPSE && o.items.empty())) continue; float px, py; iso(o.p.x, o.p.y, o.p.z, px, py); const float hh = std::max(2.f, o.by) * kPY, hw = std::max(9.f, (o.bx + o.bz) * 3.f); if (sx > px - hw - m && sx < px + hw + m && sy < py + (o.bx + o.bz) * 1.5f + 3 + m && sy > py - hh - 4 - m) { const float d = std::fabs(sx - px) + std::fabs(sy - (py - hh / 2)) * 0.6f + (o.kind == Object::PICKUP ? 0.f : 6.f); if (d < best) { best = d; hover_obj_ = static_cast<int>(i); } } }
}

void Game::update(float dt, const Input& in, int w, int h) {
    music_tick(dt);
    dt = std::min(dt, 0.1f); net_tick(dt); t_ += dt; w_ = std::max(1, w); h_ = std::max(1, h); toast_t_ = std::max(0.f, toast_t_ - dt); mark_t_ = std::max(0.f, mark_t_ - dt); mx_ = in.mx; my_ = in.my;
    if (panel == CREDITS) credits_y_ += dt * 40;
    if (panel == OVER && orig() && over_step_ == 1 && (over_t_ -= dt) <= 0) { orig_act(A_OVERNEXT, 1); return; }
    if (panel == WORLDMAP && orig() && !load_stage_) travel_tick(dt);
    if (panel == WORLDMAP && travel_ > 0) { travel_ -= dt; if (travel_ <= 0) { const std::string d = dest_; dest_.clear(); if (const Campaign::Place* p = camp_.place(d)) { camp_.st.hours += std::hypot(static_cast<float>(p->x - camp_.px), static_cast<float>(p->y - camp_.py)) / 60.f;      // HIPOTESE: ~12 h para atravessar 700 px do mapa
            camp_.px = p->x; camp_.py = p->y; camp_.fx = static_cast<float>(p->x); camp_.fy = static_cast<float>(p->y); camp_.look_around(camp_.fx, camp_.fy); camp_.mission = p->title; autosave(); start(p->file); } } }
    if (!world_ || load_stage_) return;
    story(); if (!world_) return;
    if (panel != BRIEF) brief_voice_.clear(); else if (!brief_voice_.empty()) { if (brief_wait_) brief_wait_ = false; else { if (host_.voice) host_.voice(brief_voice_); brief_voice_.clear(); } }      // depois do filme da missao
    World& W = *world_;
    if (world_->dir) world_->dir->gui = panel == LOOT ? "Loot" : panel == CHAR ? "Char" : panel == BAG ? "Inventory" : "";      // tutorial: "Gui Open"
    const bool live = net_live(); if (live && W.player >= 0 && W.actors[static_cast<std::size_t>(W.player)].dead) for (int i : W.squad) if (!W.actors[static_cast<std::size_t>(i)].dead && !W.actors[static_cast<std::size_t>(i)].off) { W.player = i; team_sel_.assign(1, i); break; }
    if ((panel == NONE || panel == LOOT || live) && !(live && ses_.waiting())) {
        Actor& P = W.actors[static_cast<std::size_t>(W.player)];
        const float wl = std::hypot(in.walk_x, in.walk_y);
        if (W.tb.on) { walked_ = false; cost_t_ -= dt; const Actor& C = W.actors[static_cast<std::size_t>(W.player)]; if (cost_t_ <= 0) { cost_t_ = 0.18f; cost_ = -2; V3 g; if (panel == NONE && !host_.touch && hover_actor_ < 0 && C.ord == Actor::IDLE && W.may_act(C) && ground_at(static_cast<float>(mx_), static_cast<float>(my_), g)) { cost_p_ = g; cost_ = W.move_cost(C, g); } } }
        else if (panel == NONE && wl > 0.15f && P.riding < 0) { const float sx = in.walk_x / wl, sy = -in.walk_y / wl; const float a = sx, b = sy * 2.f; W.walk_dir(W.player, a - b, -a - b, in.run || run_, dt); walked_ = true; follow_ = recentre_ = true; follow_t_ -= dt; if (follow_t_ <= 0 && team_sel_.size() > 1) { follow_t_ = 0.6f; int k = 0; for (int i : team_sel_) if (i != W.player) { ++k; const Actor& m = W.actors[static_cast<std::size_t>(i)]; if (command_ok(m) && std::hypot(m.p.x - P.p.x, m.p.z - P.p.z) > 12) W.order_move(i, {P.p.x + (k & 1 ? 5.f : -5.f), P.p.y, P.p.z + (k & 2 ? 5.f : -5.f)}, in.run || run_); } } }   // tela -> mapa (x = 2:1); os outros selecionados vem atras
        else if (walked_) { W.walk_dir(W.player, 0, 0, false, dt); walked_ = false; }
        const bool was = P.dead; const int foes = W.enemies_left(); const int obj = P.obj; const bool using_it = P.ord == Actor::USE;
        W.update(dt); if (live) ses_.after(W, dt); { bool lit = false; for (Object& o : W.objs) if (o.relight) { o.relight = false; lit = true; } if (lit && night_) relight(); }
        Actor& Q = W.actors[static_cast<std::size_t>(W.player)];
        if (Q.dead && !was && !live) { panel = NONE; death_t_ = 0.01f; }
        { bool alive = false, hero = !in_campaign_; for (int i : W.squad) { const Actor& a = W.actors[static_cast<std::size_t>(i)]; alive |= !a.dead; hero |= !a.dead && a.ent == (camp_.squad.empty() ? "" : camp_.squad[0].ent); } if (in_campaign_ && (!alive || !hero) && end_how_.empty()) { death_t_ += dt; if (death_t_ > 2.5f) finish_mission("Death Screen"); } team_sel_.erase(std::remove_if(team_sel_.begin(), team_sel_.end(), [&](int i) { return W.actors[static_cast<std::size_t>(i)].dead || !W.actors[static_cast<std::size_t>(i)].player; }), team_sel_.end()); if (team_sel_.empty() && !W.actors[static_cast<std::size_t>(W.player)].dead) team_sel_.push_back(W.player); }
        if (foes > 0 && W.enemies_left() == 0 && !in_campaign_ && !live) win_t_ = 0.01f;
        if (win_t_ > 0) win_t_ += dt;
        if (panel == NONE && using_it && Q.ord != Actor::USE && obj >= 0 && obj < static_cast<int>(W.objs.size())) { const Object& o = W.objs[static_cast<std::size_t>(obj)]; if ((o.kind == Object::CONTAINER && o.open && !o.locked) || (o.kind == Object::CORPSE && !o.gone)) if (std::hypot(o.p.x - Q.p.x, o.p.z - Q.p.z) < 12) { loot_ = obj; panel = LOOT; scroll_ = scroll2_ = 0; } }
        // quem o jogador ve (4 vezes por segundo, revezando)
        const int slice = static_cast<int>(t_ * 60) % 8;
        for (const Actor& a : W.actors) if (!a.dead && !a.off && !a.player && a.id % 8 == slice) for (int si : W.squad) { const Actor& S = W.actors[static_cast<std::size_t>(si)]; if (S.dead) continue; const float d = std::hypot(a.p.x - S.p.x, a.p.z - S.p.z); if (d < 170 && (d < 14 || W.sees(S, a.p, a.by))) { seen_[static_cast<std::size_t>(a.id)] = W.time + 1.4f; break; } }
        roof_t_ -= dt; if (roof_t_ <= 0) { roof_t_ = 0.15f; roof_update(); }
    }
    for (const std::string& s : W.log) { if (s.empty() || (orig() && s.find(" is now hostile!") != std::string::npos)) continue; if (!s.empty() && s[0] == '@') { if (s == "@exit") toast(L("Exit grids are open: take the whole squad to the green area", "A saida abriu: leve o esquadrao todo para a area verde")); else if (s.rfind("@steal:", 0) == 0) { loot_ = std::atoi(s.c_str() + 7); panel = LOOT; scroll_ = scroll2_ = 0; sel_ = -1; } else if (s == "@stealend") { if (panel == LOOT) { panel = NONE; loot_ = -1; } } else if (s.rfind("@npc:", 0) == 0) after_bunker_talk(std::atoi(s.c_str() + 5)); continue; } history_.push_back(s[0] == 1 ? s.substr(1) : s); if (history_.size() > 80) history_.erase(history_.begin()); if (s[0] == 1 || (orig() && flow_ == 0)) continue; msgs_.push_back({s, 7.f}); if (msgs_.size() > 7) msgs_.erase(msgs_.begin()); }
    W.log.clear(); for (auto& m : msgs_) m.second -= dt; while (!msgs_.empty() && msgs_.front().second <= 0) msgs_.erase(msgs_.begin());
    const Actor& P = W.actors[static_cast<std::size_t>(W.player)]; int np = 0;
    for (const SoundEv& s : W.sounds) { float vol = s.vol, pan = 0; if (!s.ui) { const float d = std::hypot(s.p.x - P.p.x, s.p.z - P.p.z); vol *= std::clamp(1.2f - d / 190.f, 0.f, 1.f); pan = std::clamp(((s.p.z - s.p.x) - (P.p.z - P.p.x)) * 0.008f, -0.8f, 0.8f); } if (vol > 0.02f && np++ < 10 && host_.play) host_.play(s.name, vol, pan); }
    W.sounds.clear();
    if (follow_ && orig()) {          // medido no original: a camera fica parada enquanto o lider esta na parte de dentro da tela e so entao volta a por ele no meio
        float sx, sy; project(P.p, sx, sy); const float W1 = static_cast<float>(w_), H1 = static_cast<float>(h_); if (sx < W1 * 0.05f || sx > W1 * 0.95f || sy < H1 * 0.09f || sy > H1 * 0.74f) recentre_ = true;
        if (std::fabs(P.p.x - cam.x) + std::fabs(P.p.z - cam.z) < 1.5f) recentre_ = false;
    }
    if (follow_ && !drag_ && (recentre_ || !orig())) { const float k = 1 - std::exp(-dt * 7); const V3 F = P.p; (void)F; cam.x += (P.p.x - cam.x) * k; cam.y += (P.p.y - cam.y) * k; cam.z += (P.p.z - cam.z) * k; }
    edge_ = -1;
    if (in.focus && !host_.touch && !drag_ && panel == NONE) {      // borda da tela move a camera, como no original
        float dx = 0, dy = 0; if (in.mx <= 2 && in.mx >= 0) dx = -1; if (in.mx >= w - 3) dx = 1; if (in.my <= 2 && in.my >= 0) dy = -1; if (in.my >= h - 3) dy = 1;
        if (dx != 0 || dy != 0) { edge_ = dy < 0 ? (dx < 0 ? 0 : dx > 0 ? 2 : 1) : dy > 0 ? (dx < 0 ? 6 : dx > 0 ? 4 : 5) : dx > 0 ? 3 : 7; follow_ = false; const float a = dx * 700 * dt / zoom / kPX, b = dy * 700 * dt / zoom / kPZ; cam.x += (a - b) * 0.5f; cam.z -= (b + a) * 0.5f; }
    }
    cam.x = std::clamp(cam.x, static_cast<float>(W.mis.lo[0]), static_cast<float>(W.mis.hi[0])); cam.z = std::clamp(cam.z, static_cast<float>(W.mis.lo[2]), static_cast<float>(W.mis.hi[2]));
    if (!drag_) pick(in.mx, in.my);
}

// ------------------------------------------------------------------------------------------------ comandos
void Game::act(int a, int arg) {
    if (a >= A_BAG && a != A_PLAY && a != A_NONE && world_ && host_.play) host_.play("sound/interface/generic/gen_button_small.wav", 0.5f, 0);
    if (screen_act(a, arg)) return;
    World* W = world_.get(); Actor* P = W && load_stage_ == 0 && W->player >= 0 ? &W->actors[static_cast<std::size_t>(W->player)] : nullptr;
    switch (a) {
        case A_BAG: panel = panel == BAG ? NONE : BAG; scroll_ = 0; if (P) sel_ = P->hand; break;
        case A_STANCE: cycle_stance(0); break;
        case A_MODE: if (P && orig() && !host_.touch && arg == 2) W->reload(W->player); else if (P) W->next_mode(W->player); break;
        case A_WPN: if (P) W->next_weapon(W->player, 1); break;
        case A_RELOAD: if (P) W->reload(W->player); break;
        case A_HEAL: if (P) { if (hover_actor_ >= 0 && !W->actors[static_cast<std::size_t>(hover_actor_)].hostile) W->order_heal(W->player, hover_actor_); else W->heal(W->player); } break;
        case A_RUN: run_ = !run_; break;
        case A_ATTACK: if (P) { const int f = hover_actor_ >= 0 && W->actors[static_cast<std::size_t>(hover_actor_)].hostile ? hover_actor_ : nearest_foe(); if (f >= 0) for_selected([&](int i) { W->order_attack(i, f); }); else toast(L("No enemy in sight", "Nenhum inimigo a vista")); } break;
        case A_USE: if (P) { const int o = nearest_object(); if (o >= 0) W->order_use(W->player, o); else toast(L("Nothing to use nearby", "Nada para usar por perto")); } break;
        case A_SCENES: panel = panel == SCENES && world_ ? NONE : SCENES; scroll_ = 0; break;
        case A_MENU: panel = panel == PAUSE ? NONE : PAUSE; break;
        case A_CLOSE: skip_ask_ = false; if (panel == HELP) panel = PAUSE; else if (panel == SCENES && !world_) panel = HOME; else panel = NONE; loot_ = -1; break;
        case A_RESUME: panel = NONE; break;
        case A_HELP: panel = HELP; break;
        case A_RESTART: start(opt_.mission, opt_.arena_enemies, opt_.arena_kind); break;
        case A_EXIT: exit_ = true; break;
        case A_SEL: sel_ = arg; break;
        case A_EQUIP: if (P && arg >= 0 && arg < static_cast<int>(P->inv.size())) W->equip(W->player, arg); break;
        case A_DROP: if (P) { W->drop(W->player, arg); sel_ = std::min(sel_, static_cast<int>(P->inv.size()) - 1); } break;
        case A_USEITEM: if (P) { W->use_item(W->player, arg); sel_ = -1; panel = NONE; } break;
        case A_TAKE: if (P && loot_ >= 0) W->take(W->player, loot_, arg, add_key_ ? 1 : 0); break;
        case A_TAKEALL: if (P && loot_ >= 0) { W->take(W->player, loot_, -1); panel = NONE; loot_ = -1; } break;
        case A_PUT: if (P && loot_ >= 0) W->put(W->player, loot_, arg, add_key_ ? 1 : 0); break;
        case A_TAB: scene_tab_ = arg; scroll_ = 0; break;
        case A_PLAY: { in_campaign_ = false; const Scene& s = scenes_[scene_tab_][static_cast<std::size_t>(arg)]; const Scene c = s; start(c.mission, c.arena, c.kind); break; }
        case A_UP: --scroll_; break; case A_DOWN: ++scroll_; break; case A_UP2: --scroll2_; break; case A_DOWN2: ++scroll2_; break;
        default: break;
    }
    scroll_ = std::max(0, scroll_); scroll2_ = std::max(0, scroll2_);
}
void Game::cycle_stance(int d) {
    if (!world_ || load_stage_) return; Actor& P = world_->actors[static_cast<std::size_t>(world_->player)]; const int c = static_cast<int>(P.want);
    const Stance t = static_cast<Stance>(d == 0 ? (c + 1) % 3 : std::clamp(c + d, 0, 2)); for_selected([&](int i) { world_->set_stance(i, t); });
}
bool Game::click_world(V3 p) { mark_ = p; mark_t_ = 0.6f; return world_->order_move(world_->player, p, run_); }
void Game::click(int x, int y) {
    float vx, vy; host_.ui->to_virtual(x, y, vx, vy);
    for (std::size_t i = btns_.size(); i-- > 0;) { const Button b = btns_[i]; if (vx >= b.x0 && vx < b.x1 && vy >= b.y0 && vy < b.y1) { act(b.act, b.arg); return; } }
    if (panel != NONE || !world_ || load_stage_) return;
    World& W = *world_; if (W.actors[static_cast<std::size_t>(W.player)].dead) return;
    if (host_.classic_hud && !host_.touch && vy > gy1_ - 126 && vx > 112 && vx < 912) return;      // a barra nao deixa o clique passar
    pick(x, y);
    if (skill_armed_ >= 0) { const int sk = skill_armed_; skill_armed_ = -1; if (hover_actor_ >= 0) W.order_skill(W.player, sk, hover_actor_, -1); else if (hover_obj_ >= 0) W.order_skill(W.player, sk, -1, hover_obj_); else if (sk == SK_FIRSTAID || sk == SK_DOCTOR) W.order_skill(W.player, sk, W.player, -1); return; }
    if (hover_actor_ >= 0) {
        const Actor& t = W.actors[static_cast<std::size_t>(hover_actor_)]; const int ti = hover_actor_; const Actor& P = W.actors[static_cast<std::size_t>(W.player)];
        if (t.hostile) { for_selected([&](int i) { W.order_attack(i, ti); }); return; }
        if (t.vehicle) { if (P.riding == ti) W.leave_vehicle(ti); else for_selected([&](int i) { W.order_board(i, ti); }); return; }
        if (t.player) { for (std::size_t k = 0; k < W.squad.size(); ++k) if (W.squad[k] == ti) select_member(static_cast<int>(k), add_key_); return; }
        if (t.hp < t.hp_max && t.say_click.empty()) W.order_heal(W.player, ti); else W.order_talk(W.player, ti);
        follow_ = true; return;
    }
    if (hover_obj_ >= 0) { const Object& o = W.objs[static_cast<std::size_t>(hover_obj_)]; if (o.kind == Object::BREAKABLE) { const V3 p{o.p.x, o.p.y + o.by * 0.4f, o.p.z}; for_selected([&](int i) { W.order_attack_point(i, p); }); } else W.order_use(W.player, hover_obj_); follow_ = true; return; }
    V3 p; if (ground_at(static_cast<float>(x), static_cast<float>(y), p)) { follow_ = true; order_ground(p); }
}
// no toque o clique vale ao SOLTAR (parado); arrastar um dedo move a camera, ou rola a lista de um painel
void Game::mouse_down(int b, int x, int y) {
    mx_ = x; my_ = y; drag_btn_ = b; dx0_ = x; dy0_ = y; dragged_ = false; touch_down_ = false;
    if (b != 0) drag_ = true;
    else if (host_.touch) { touch_down_ = true; touch_acc_ = 0; drag_ = panel == NONE; }
    else { boxsel_ = false; bx0_ = x; by0_ = y; box_down_ = panel == NONE && world_ && !load_stage_ && world_->squad.size() > 1; if (!box_down_) click(x, y); else { float vx, vy; host_.ui->to_virtual(x, y, vx, vy); for (const Button& q : btns_) if (vx >= q.x0 && vx < q.x1 && vy >= q.y0 && vy < q.y1) { box_down_ = false; click(x, y); break; } } }
}
void Game::mouse_up(int b, int x, int y) {
    if (b == drag_btn_) drag_ = false;
    if (b == 0 && box_down_) {                                     // com esquadrao: clique vale ao soltar; arrastar seleciona quem estiver no retangulo
        box_down_ = false; if (!boxsel_) { click(x, y); return; } boxsel_ = false; if (!world_) return;
        std::vector<int> v; const float l = static_cast<float>(std::min(bx0_, x)), r = static_cast<float>(std::max(bx0_, x)), t = static_cast<float>(std::min(by0_, y)), q = static_cast<float>(std::max(by0_, y));
        for (int i : world_->squad) { const Actor& a = world_->actors[static_cast<std::size_t>(i)]; float sx, sy; project({a.p.x, a.p.y + 3, a.p.z}, sx, sy); if (!a.dead && sx > l && sx < r && sy > t && sy < q) v.push_back(i); }
        if (!v.empty() && !world_->tb.on) { team_sel_ = v; world_->select(v[0]); } return;
    }
    if (b == 0 && touch_down_) { touch_down_ = false; if (!dragged_ && x >= 0 && y >= 0) click(x, y); return; }
    if (b == 1 && !dragged_ && orig() && world_ && !load_stage_ && panel == NONE) {      // como no original: na mao muda o modo, no alvo abre os lugares, no inimigo ataca
        float vx, vy; host_.ui->to_virtual(x, y, vx, vy); for (std::size_t i = btns_.size(); i-- > 0;) { const Button q = btns_[i]; if (vx >= q.x0 && vx < q.x1 && vy >= q.y0 && vy < q.y1) { if (q.act == A_TARGETMODE) { panel = TARGET; } else if (q.act == A_MODE) act(A_MODE, 0); return; } }
        pick(x, y); if (hover_actor_ >= 0 && !world_->actors[static_cast<std::size_t>(hover_actor_)].dead && (world_->actors[static_cast<std::size_t>(hover_actor_)].hostile || (add_key_ && !world_->actors[static_cast<std::size_t>(hover_actor_)].player))) {      // Ctrl ou Shift: ataca tambem quem e neutro
            const int ti = hover_actor_; for_selected([&](int i) { world_->order_attack(i, ti); }); return; }
    }
    if (b == 1 && !dragged_ && !host_.touch && world_ && !load_stage_ && panel == NONE) for_selected([&](int i) { world_->order_stop(i); });
}
void Game::mouse_move(int x, int y) {
    if ((x < 0 || y < 0) && host_.touch) return;
    if (box_down_ && std::abs(x - bx0_) + std::abs(y - by0_) > 12) boxsel_ = true;
    if (touch_down_ && std::abs(x - dx0_) + std::abs(y - dy0_) > h_ / 45) dragged_ = true;
    if (touch_down_ && panel != NONE) {
        if (dragged_) { touch_acc_ += static_cast<float>(y - my_) / host_.ui->scale(); while (touch_acc_ > 40) { wheel(1); touch_acc_ -= 40; } while (touch_acc_ < -40) { wheel(-1); touch_acc_ += 40; } }
        mx_ = x; my_ = y; return;
    }
    if (drag_ && panel == NONE && x >= 0 && y >= 0) { const float dx = static_cast<float>(x - mx_), dy = static_cast<float>(y - my_); if (!touch_down_ && std::abs(x - dx0_) + std::abs(y - dy0_) > 6) dragged_ = true; if (dragged_) { follow_ = false; const float a = -dx / zoom / kPX, b = -dy / zoom / kPZ; cam.x += (a - b) * 0.5f; cam.z -= (b + a) * 0.5f; } }
    mx_ = x; my_ = y;
}
void Game::wheel(float d) {
    if (panel != NONE) { float vx, vy; host_.ui->to_virtual(mx_, my_, vx, vy); int& s = panel == LOOT && vx > 512 ? scroll2_ : scroll_; s = std::max(0, s + (d > 0 ? -1 : 1)); return; }
    static const float z[] = {0.5f, 0.75f, 1, 1.5f, 2, 3, 4}; int k = 0; for (int i = 0; i < 7; ++i) if (std::fabs(z[i] - zoom) < std::fabs(z[k] - zoom)) k = i;
    zoom = z[std::clamp(k + (d > 0 ? 1 : -1), 0, 6)];
}
bool Game::key(int k) {
    if (load_stage_) return true;
    if (net_page() || (ask_ >= 10 && ask_ < 20)) { if (ask_) ask_key(k); else if (k == 0x1B || k == 0x0D) { if (panel == NETMENU && k == 0x1B) act(A_NET, 10); else if (panel == NETHOST) act(A_NET, k == 0x0D ? 15 : 16); else if (panel == NETOPT || panel == NETSQUAD || panel == NETMAPS) act(A_NET, 36); else if (panel == NETSCORE && world_ && world_->match && world_->match->over.empty()) panel = NONE; else if (panel == NETROOM && k == 0x0D) act(A_NET, 6); } return true; }
    if (net_live()) { if (k == 0x0D && panel == NONE) { ask(14, "CHAT", gt("gameSetupChatTitle"), ""); return true; } if (k == 0x09) { panel = panel == NETSCORE ? NONE : NETSCORE; return true; } }
    if (screen_key(k)) return true;
    if (k == 0x1B) { if (panel == NONE) { panel = world_ ? PAUSE : SCENES; } else act(A_CLOSE, 0); return true; }
    if (panel == SCENES && !world_ && k != 0x1B) return true;
    if (k == 'I') { act(A_BAG, 0); return true; }
    if (k == 'M' || k == 'P') { act(A_PIP, 0); return true; }
    if (panel == LOOT && k == 'T') { act(A_TAKEALL, 0); return true; }
    if (panel != NONE) return true;
    switch (k) {
        case 0x20: act(A_ATTACK, 0); return true; case 'E': case 'F': act(A_USE, 0); return true; case 'R': act(A_RELOAD, 0); return true; case 'B': case 'V': act(A_MODE, 0); return true;
        case 'Q': act(A_WPN, 0); return true; case 'H': act(A_HEAL, 0); return true;
        case 'C': cycle_stance(world_->actors[static_cast<std::size_t>(world_->player)].want == Stance::Crouch ? -1 : world_->actors[static_cast<std::size_t>(world_->player)].want == Stance::Prone ? -1 : 1); return true;
        case 'Z': { const Stance t = world_->actors[static_cast<std::size_t>(world_->player)].want == Stance::Prone ? Stance::Stand : Stance::Prone; for_selected([&](int i) { world_->set_stance(i, t); }); return true; }
        case 'X': for_selected([&](int i) { world_->order_stop(i); }); return true; case 0x10: run_ = !run_; toast(run_ ? L("Running", "Correndo") : L("Walking", "Andando")); return true;
        case 0x24: follow_ = recentre_ = true; return true; case 0x6B: case 0xBB: wheel(1); return true; case 0x6D: case 0xBD: wheel(-1); return true; default: return false;
    }
}

}  // namespace ft
