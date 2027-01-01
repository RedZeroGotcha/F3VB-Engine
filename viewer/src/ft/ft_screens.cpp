// v24.1: telas do Fallout Tactics: menu proprio, criacao, mapa-mundi, briefing, falas, ficha, recrutas, intendente, Pip-Boy, barra do jogo,
// musica e vozes. Codigo NOSSO; as imagens, retratos, musicas e vozes sao lidos da copia do jogo da pessoa (nada vem no F3VB).
#include <GL/gl.h>

#include <algorithm>
#include <random>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#include "../gui_gl.h"
#include "ft_game.h"
#include "ft_image.h"
#include "ft_ui.h"

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_STDIO
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#endif
#include "../../third_party/minimp3/minimp3.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace ft {
namespace {
constexpr const char* kFont = "Gothic 821 Condensed BT";
constexpr std::uint32_t kGreen = 0x50F050, kDim = 0x38A838, kGold = 0xE8C860, kPaper = 0xC8BC90;
bool ends(const std::string& s, const char* e) { const std::size_t n = std::strlen(e); return s.size() >= n && s.compare(s.size() - n, n, e) == 0; }

// .mp3 -> WAV 16 bits (minimp3, CC0). half = metade da taxa (celular: metade da memoria)
bool mp3_to_wav(const Bytes& in, Bytes& out, bool half) {
    mp3dec_t dec; mp3dec_init(&dec); std::size_t o = 0; int ch = 0, hz = 0; std::vector<std::int16_t> pcm; mp3d_sample_t buf[MINIMP3_MAX_SAMPLES_PER_FRAME];
    while (o < in.size()) {
        mp3dec_frame_info_t fi; const int n = mp3dec_decode_frame(&dec, in.data() + o, static_cast<int>(std::min<std::size_t>(in.size() - o, 1u << 30)), buf, &fi);
        if (fi.frame_bytes <= 0) break;
        o += static_cast<std::size_t>(fi.frame_bytes); if (n <= 0) continue;
        if (!ch) { ch = fi.channels; hz = fi.hz; } if (fi.channels != ch || fi.hz != hz) continue;
        for (int i = 0; i < n; i += half ? 2 : 1) for (int c = 0; c < ch; ++c) pcm.push_back(half && i + 1 < n ? static_cast<std::int16_t>((buf[i * ch + c] + buf[(i + 1) * ch + c]) / 2) : buf[i * ch + c]);
        if (pcm.size() > 60u * 1000 * 1000) break;
    }
    if (pcm.empty()) return false;
    const std::uint32_t rate = static_cast<std::uint32_t>(half ? hz / 2 : hz), bytes = static_cast<std::uint32_t>(pcm.size() * 2);
    out.resize(44 + bytes); auto w32 = [&](std::size_t p, std::uint32_t v) { for (int i = 0; i < 4; ++i) out[p + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (8 * i)); }; auto w16 = [&](std::size_t p, int v) { out[p] = static_cast<std::uint8_t>(v); out[p + 1] = static_cast<std::uint8_t>(v >> 8); };
    std::memcpy(&out[0], "RIFF", 4); w32(4, 36 + bytes); std::memcpy(&out[8], "WAVEfmt ", 8); w32(16, 16); w16(20, 1); w16(22, ch); w32(24, rate); w32(28, rate * static_cast<std::uint32_t>(ch) * 2); w16(32, ch * 2); w16(34, 16); std::memcpy(&out[36], "data", 4); w32(40, bytes); std::memcpy(&out[44], pcm.data(), bytes);
    return true;
}
}  // namespace

// a musica e aberta numa thread (3 minutos de .mp3 travariam o quadro no celular)
struct MusicJob { std::string name; Bytes wav; std::atomic<bool> ready{false}; std::thread th; ~MusicJob() { if (th.joinable()) th.join(); } };

bool Game::sound_file(const std::string& n, Bytes& wav) {
    if (job_ && job_->ready && job_->name == n) { wav = job_->wav; return !wav.empty(); }
    std::string e;
    if (ends(n, ".mp3")) { Bytes d; return files_.read(n, d, e) && mp3_to_wav(d, wav, host_.touch); }
    return files_.read(n, wav, e) || files_.read(n + ".wav", wav, e);
}
void Game::start_music(const std::string& f) {
    if (f == music_want_) return;
    music_want_ = f; if (!host_.music) return;
    if (f.empty() || !files_.has(f)) { host_.music("", false); job_.reset(); return; }
    job_ = std::make_shared<MusicJob>(); job_->name = f; MusicJob* j = job_.get(); const bool half = host_.touch;
    j->th = std::thread([this, j, half]() { Bytes d; std::string e; if (files_.read(j->name, d, e)) mp3_to_wav(d, j->wav, half); j->ready = true; });
}
namespace { float rnd01() { static std::minstd_rand g(7); return std::uniform_real_distribution<float>(0.f, 1.f)(g); } }
void Game::ambient_stop() { if (host_.loop_vol) for (Amb& a : amb_) if (a.id) host_.loop_vol(a.id, -1); amb_.clear(); amb_of_ = nullptr; }
// v24.3: <ambientSound> da missao: laco (vento, cidade, gerador) ou som solto de tempo em tempo (corvo, metal, grilo), na zona dele, de dia ou de noite
void Game::ambient_tick(float dt) {
    if (!world_ || world_->script.ambient.empty() || !host_.play || world_->actors.empty()) { if (!amb_.empty()) ambient_stop(); return; }
    World& W = *world_; const Script& S = W.script; if (amb_of_ != &S || amb_.size() != S.ambient.size()) { ambient_stop(); amb_of_ = &S; amb_.resize(S.ambient.size()); for (Amb& a : amb_) a.wait = 2.f + 8.f * rnd01(); }
    const V3 p = W.actors[static_cast<std::size_t>(W.player)].p; const auto in = [&](const std::string& z) { const Zone* q = S.zone(z); return q && q->has(p.x, p.y, p.z); };
    for (std::size_t i = 0; i < amb_.size(); ++i) {
        Amb& a = amb_[i]; const Ambient& s = S.ambient[i]; if (s.files.empty()) continue; float v = static_cast<float>(std::clamp(s.volume, 0, 100)) / 100.f * 0.6f; if (s.timed && s.day == night_) v = 0;
        if (s.placed) { const float d = std::hypot(s.p[0] - p.x, s.p[2] - p.z) / 4.f, lo = static_cast<float>(s.near_m), hi = std::max(lo + 1.f, static_cast<float>(s.far_m) * 2.f); v *= std::clamp((hi - d) / (hi - lo), 0.f, 1.f); }      // HIPOTESE: some no dobro da distancia maxima
        else if (v > 0 && !s.zone.empty()) { bool ok = in(s.zone); for (const std::string& z : s.except) if (ok && in(z)) ok = false; if (!ok) v = 0; }
        if (s.loop) { a.vol += std::clamp(v - a.vol, -dt * 0.7f, dt * 0.7f); if (host_.loop && host_.loop_vol) { if (a.vol > 0.01f && !a.id) a.id = host_.loop(low(s.files[0]), a.vol); else if (a.id && a.vol <= 0.01f) { host_.loop_vol(a.id, -1); a.id = 0; } else if (a.id) host_.loop_vol(a.id, a.vol); } }
        else if ((a.wait -= dt) <= 0) { a.wait = static_cast<float>(s.wait_lo) + static_cast<float>(std::max(0, s.wait_hi - s.wait_lo)) * rnd01(); if (v > 0.01f) { v *= 1.f - s.var_vol * rnd01(); host_.play(low(s.files[static_cast<std::size_t>(rnd01() * static_cast<float>(s.files.size())) % s.files.size()]), v, s.placed ? std::clamp(((s.p[2] - s.p[0]) - (p.z - p.x)) * 0.008f, -0.8f, 0.8f) : rnd01() - 0.5f); } }
    }
}
void Game::music_tick(float dt) {
    ambient_tick(dt);
    if (job_ && job_->ready && music_ != music_want_) { music_ = music_want_; if (!job_->wav.empty()) host_.music(music_, true); }
    music_t_ -= dt; if (music_t_ > 0) return;
    music_t_ = 1.f;
    if (!world_) { start_music(panel == WORLDMAP ? "music/gui/mx_menu_worldmap1.mp3" : "music/gui/mx_env_menu_main1.mp3"); return; }
    // briga perto = musica da raca; senao a do lugar. HIPOTESE: o arquivo da missao nao diz a musica
    std::string b; int foes = 0; for (const Actor& a : world_->actors) if (!a.dead && !a.off && a.hostile && a.foe >= 0 && world_->squad_dist(a.p) < 160) { ++foes; if (b.empty()) { const std::string s = low(a.sprite_name) + low(a.race); b = s.find("mutant") != std::string::npos ? "mut" : s.find("ghoul") != std::string::npos ? "gho" : s.find("reaver") != std::string::npos ? "rea" : s.find("robot") != std::string::npos ? "rob" : s.find("raider") != std::string::npos ? "rai" : s.find("tribal") != std::string::npos || s.find("beast") != std::string::npos ? "tri" : "gen"; } }
    if (foes) battle_ = true; else if (battle_) { battle_ = false; music_t_ = 6; return; }
    if (battle_) { start_music("music/battle/mx_ba_" + b + ".mp3"); return; }
    if (const Script& S = world_->script; !S.music.empty()) {      // v24.3: a musica que a propria missao pede; de 3 em 3 minutos troca (1, peca curta, 2, peca curta). HIPOTESE: o ritmo da troca
        std::vector<std::string> l; const auto add = [&](const std::string& n) { const std::string f = "music/mission/" + low(n) + ".mp3"; if (files_.has(f)) l.push_back(f); }; add(S.music + "1"); if (!S.stings.empty()) add(S.stings[0]); add(S.music + "2"); for (std::size_t k = 1; k < S.stings.size(); ++k) add(S.stings[k]);
        if (!l.empty()) { start_music(l[static_cast<std::size_t>(world_->time / 180.f) % l.size()]); return; } }
    const std::string m = opt_.mission; const char* e = m.find("bunker") != std::string::npos ? "bos1" : "des1"; int n = 0; for (char c : m.substr(m.rfind('/') + 1)) if (c >= '0' && c <= '9') n = n * 10 + c - '0';
    if (m.find("mission") != std::string::npos && m.find("/core/") != std::string::npos) e = n >= 21 ? "fac1" : n == 4 || n == 5 || n == 11 || n == 12 ? "urb1" : n == 24 || n == 7 ? "mnt1" : n >= 25 ? "cal1" : n % 2 ? "des1" : "des2"; else if (m.find("assault") != std::string::npos) e = "urb2";
    start_music(std::string("music/mission/mx_env_") + e + ".mp3");
}

// ------------------------------------------------------------------------------------------------ imagens da interface do jogo
const Game::Art& Game::art(const std::string& n) {
    const auto i = art_.find(n); if (i != art_.end()) return i->second;
    Art& a = art_[n]; std::vector<std::uint8_t> px; int w = 0, h = 0;
    if (n == "@world") { if (!camp_.map_image(px, w, h)) return a; }
    else if (ends(n, ".jpg")) { Bytes d; std::string e; if (!files_.read(n, d, e) || !read_jpeg(d.data(), d.size(), px, w, h, e)) return a; }
    else { Bytes d; std::string e; std::size_t o = 0; Zar z; if (!files_.read(n, d, e) || !read_zar(d.data(), d.size(), o, z, e) || z.w <= 0 || z.h <= 0 || z.w > 2048 || z.h > 2048) return a; w = z.w; h = z.h; px.assign(static_cast<std::size_t>(w * h) * 4, 0); blend_zar(z, nullptr, px.data(), w, h, 0, 0); }
    glGenTextures(1, &a.id); glBindTexture(GL_TEXTURE_2D, a.id); for (const GLenum q : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, q, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); a.w = w; a.h = h; return a;
}
void Game::draw_art(const Art& a, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, std::uint32_t c, float al) {
    if (!a.id) return;
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, a.id); glBegin(GL_QUADS); glColor4ub(static_cast<GLubyte>(c >> 16), static_cast<GLubyte>(c >> 8), static_cast<GLubyte>(c), static_cast<GLubyte>(std::clamp(al, 0.f, 1.f) * 255));
    glTexCoord2f(u0, v0); glVertex2f(x0, y0); glTexCoord2f(u1, v0); glVertex2f(x1, y0); glTexCoord2f(u1, v1); glVertex2f(x1, y1); glTexCoord2f(u0, v1); glVertex2f(x0, y1); glEnd();
}
void Game::portrait(const Art& f, float x0, float y0, float x1, float y1) {     // monitor verde com linhas, como o original mostra os retratos
    draw_art(f, x0, y0, x1, y1, 0, 0, 1, 1, 0x48D848);
    for (float y = std::floor(y0); y < y1; y += 2) host_.ui->rect(x0, y, x1, y + 0.9f, 0, 0.05f, 0, 0.35f);
}
void Game::build_radar() {                                         // paredes do mapa em verde, como a tela do canto do original
    if (radar_.id) { glDeleteTextures(1, &radar_.id); radar_ = Art{}; }
    if (!world_ || cw_ <= 0) return;
    const float W = static_cast<float>(cw_) * 128.f, H = static_cast<float>(ch_) * 128.f; rad_n_ = orig() ? (host_.touch ? 1024 : 2048) : 512; rad_s_ = std::min(orig() ? 0.13f : 1.f, static_cast<float>(rad_n_) / std::max(W, H)); rad_x_ = cx0_; rad_y_ = cy0_; std::vector<std::uint8_t> px(static_cast<std::size_t>(rad_n_ * rad_n_) * 4, 0);
    std::set<std::array<int, 3>> top; if (orig()) for (std::size_t i = 0; i < td_.size(); ++i) { const TileInst& t = world_->mis.inst[i]; if (world_->tiles[t.tile].type == TILE_WALL) top.insert({t.x0, t.z0, t.y1}); }      // parede em cima de parede: so a de baixo aparece
    for (std::size_t i = 0; i < td_.size(); ++i) { const TileInst& t = world_->mis.inst[i]; const Tile& T = world_->tiles[t.tile]; if (orig() && T.type == TILE_WALL && top.count({t.x0, t.z0, t.y0})) continue; if (td_[i].hide || (T.type != TILE_WALL && T.type != TILE_OBJECT) || t.y1 - t.y0 < 3) continue; const bool wall = T.type == TILE_WALL; if (wall && std::min(t.x1 - t.x0, t.z1 - t.z0) > 4) continue;      // penhascos sao paredes grossas: o original nao pinta
        const int st = orig() ? 1 : 2; for (int z = t.z0; z < t.z1; z += st) for (int x = t.x0; x < t.x1; x += st) { const int u = static_cast<int>((static_cast<float>(x - z) * 6.f - rad_x_) * rad_s_), v = static_cast<int>((static_cast<float>(-x - z) * 3.f - static_cast<float>(t.y0) * 7.348f - rad_y_) * rad_s_); if (u < 0 || v < 0 || u >= rad_n_ || v >= rad_n_) continue; std::uint8_t* p = &px[static_cast<std::size_t>(v * rad_n_ + u) * 4]; p[0] = 30; p[1] = static_cast<std::uint8_t>(std::max<int>(p[1], wall ? 220 : 110)); p[2] = 30; p[3] = 255; } }
    glGenTextures(1, &radar_.id); glBindTexture(GL_TEXTURE_2D, radar_.id); for (const GLenum q : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, q, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, rad_n_, rad_n_, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); radar_.w = radar_.h = rad_n_;
}

void Game::wrap(const std::string& s, float w, float px, std::vector<std::string>& out) {
    std::string l; std::size_t p = 0; auto flush = [&]() { out.push_back(l); l.clear(); };
    while (p < s.size()) {
        if (s[p] == '\\' && p + 1 < s.size() && s[p + 1] == 'n') { flush(); p += 2; continue; }
        if (s[p] == '\n') { flush(); ++p; continue; }
        if (s[p] == ' ') { ++p; continue; }
        std::size_t e = p; while (e < s.size() && s[e] != ' ' && s[e] != '\n' && !(s[e] == '\\' && e + 1 < s.size() && s[e + 1] == 'n')) ++e;
        const std::string word = s.substr(p, e - p); if (!l.empty() && tw(px, l + " " + word) > w) flush(); l += (l.empty() ? "" : " ") + word; p = e;
    }
    if (!l.empty()) flush(); while (!out.empty() && out.back().empty()) out.pop_back();
}
void Game::text_block(const std::string& s, float x0, float y0, float x1, float y1, float px, std::uint32_t rgb, std::vector<Button>& b) {
    std::vector<std::string> l; wrap(s, x1 - x0 - 8, px, l); const float lh = px * 1.22f; const int n = std::max(1, static_cast<int>((y1 - y0) / lh)); scroll_ = std::clamp(scroll_, 0, std::max(0, static_cast<int>(l.size()) - n));
    for (int i = 0; i < n && i + scroll_ < static_cast<int>(l.size()); ++i) text(x0, y0 + static_cast<float>(i) * lh, px, l[static_cast<std::size_t>(i + scroll_)], rgb);
    if (scroll_ > 0) b.push_back({x1 + 4, y0, x1 + 34, y0 + 30, "^", A_UP, 0, false, ""}); if (scroll_ + n < static_cast<int>(l.size())) b.push_back({x1 + 4, y1 - 30, x1 + 34, y1, "v", A_DOWN, 0, false, ""});
}

// ------------------------------------------------------------------------------------------------ esquadrao
void Game::for_selected(const std::function<void(int)>& f) {
    if (!world_) return; World& W = *world_;
    if (W.tb.on || team_sel_.empty()) { f(W.player); return; }
    const std::vector<int> v = team_sel_; for (int i : v) if (command_ok(W.actors[static_cast<std::size_t>(i)])) f(i);
    if (W.actors[static_cast<std::size_t>(W.player)].riding >= 0) f(W.player);
}
void Game::order_ground(V3 p) {
    World& W = *world_; mark_ = p; mark_t_ = 0.6f; const bool run = run_ && !W.tb.on;
    if (W.tb.on || team_sel_.size() < 2 || W.actors[static_cast<std::size_t>(W.player)].riding >= 0) { if (!W.order_move(W.player, p, run)) toast(L("Can't reach that", "Nao da para chegar la")); return; }
    // formacao: o que esta na frente vai no ponto, os outros em volta, virados para onde se anda
    const Actor& P = W.actors[static_cast<std::size_t>(W.player)]; const float dx = p.x - P.p.x, dz = p.z - P.p.z, l = std::max(0.1f, std::hypot(dx, dz)), ux = dx / l, uz = dz / l; static const float off[6][2] = {{0, 0}, {-5, 5}, {-5, -5}, {-10, 0}, {-10, 9}, {-10, -9}};
    int k = 1, ok = W.order_move(W.player, p, run);
    for (int i : team_sel_) { if (i == W.player || !command_ok(W.actors[static_cast<std::size_t>(i)])) continue; const float* o = off[k++ % 6]; const V3 q = formation_ ? V3{p.x + ux * o[0] - uz * o[1], p.y, p.z + uz * o[0] + ux * o[1]} : V3{p.x + std::cos(static_cast<float>(k)) * 4, p.y, p.z + std::sin(static_cast<float>(k)) * 4}; ok |= W.order_move(i, q, run) || W.order_move(i, p, run); }
    if (!ok) toast(L("Can't reach that", "Nao da para chegar la"));
}
void Game::select_all() { team_sel_.clear(); if (world_) for (int i : world_->squad) if (!world_->actors[static_cast<std::size_t>(i)].dead) team_sel_.push_back(i); }
void Game::select_member(int k, bool add) {
    if (!world_ || k < 0 || k >= static_cast<int>(world_->squad.size())) return; World& W = *world_; const int i = W.squad[static_cast<std::size_t>(k)]; if (W.actors[static_cast<std::size_t>(i)].dead) return;
    if (W.tb.on) { if (W.tb.mode == 2) { W.select(i); follow_ = true; } return; }
    if (!add) team_sel_.assign(1, i); else { const auto f = std::find(team_sel_.begin(), team_sel_.end(), i); if (f == team_sel_.end()) team_sel_.push_back(i); else if (team_sel_.size() > 1) team_sel_.erase(f); }
    W.select(std::find(team_sel_.begin(), team_sel_.end(), i) != team_sel_.end() ? i : team_sel_[0]); follow_ = true;
}
void Game::after_bunker_talk(int i) { const Actor& a = world_->actors[static_cast<std::size_t>(i)]; if (in_campaign_ && a.recruiter) end_how_ = "@recruits"; else if (in_campaign_ && a.keeper) end_how_ = "@stock"; }

// ------------------------------------------------------------------------------------------------ historia
void Game::story() {
    World& W = *world_; Director& D = *W.dir;
    if (panel == NONE && end_how_[0] == '@') { panel = end_how_ == "@recruits" ? RECRUITS : STOCK; end_how_.clear(); scroll_ = scroll2_ = 0; camp_.update_pools(lab()); return; }
    while (!D.ui.empty() && (panel == NONE || !D.ui.front().blocking || (panel == BRIEF && D.ui.front().kind == UiEv::MOVIE))) {
        const UiEv e = D.ui.front(); D.ui.pop_front(); std::string dir = W.script.speech_file; { const std::size_t p = dir.rfind('/'); dir = p == std::string::npos ? "" : low(dir.substr(0, p + 1)); }
        switch (e.kind) {
            case UiEv::FLOAT: break;
            case UiEv::OBJECTIVE: toast(std::string(L("New objective: ", "Novo objetivo: ")) + e.text); msgs_.push_back({std::string(L("Objective: ", "Objetivo: ")) + e.text, 9.f}); break;
            case UiEv::OBJECTIVE_DONE: toast(std::string(L("Objective complete: ", "Objetivo cumprido: ")) + e.text); msgs_.push_back({std::string(L("Complete: ", "Cumprido: ")) + e.text, 9.f}); break;
            case UiEv::CENTER: cam = {e.x, e.y, e.z}; follow_ = false; break;
            case UiEv::SOUND: break;
            case UiEv::MOVIE: { std::vector<std::string> v; std::string q; for (const char c : e.arg + ";") if (c == ';') { if (!q.empty()) v.push_back(low(q)); q.clear(); } else q += c; movies(v); D.close(e.id); break; }
            case UiEv::END: finish_mission(e.key); return;
            case UiEv::TALK: case UiEv::TEXT: case UiEv::DEBRIEF:
                if (!e.text.empty()) { dialogue_.push_back((e.unit >= 0 ? W.actors[static_cast<std::size_t>(e.unit)].title + ": " : std::string()) + e.text); if (dialogue_.size() > 60) dialogue_.erase(dialogue_.begin()); }
                cur_ = e; box_ = e.text; scroll_ = 0; ++windows_shown; panel = e.kind == UiEv::TALK ? TALK : e.kind == UiEv::DEBRIEF ? DEBRIEF : TEXTBOX; box_title_ = e.unit >= 0 ? W.actors[static_cast<std::size_t>(e.unit)].title : "";
                if (host_.voice) host_.voice(e.kind == UiEv::DEBRIEF ? (D.debrief.empty() ? "" : dir + low(D.debrief[0]) + ".mp3") : dir + low(e.key) + ".mp3");
                if (e.unit >= 0) { cam = W.actors[static_cast<std::size_t>(e.unit)].p; follow_ = false; }
                return;
        }
    }
}
void Game::skip_mission() {
    if (!world_ || !in_campaign_ || !world_->dir) return;
    if (host_.log) host_.log("tactics: missao pulada: " + opt_.mission);
    world_->dir->skip(); for (const Campaign::Place& p : camp_.places) if (p.file == low(opt_.mission) && !p.bunker) camp_.st.missions[p.name] = "Done";
    finish_mission("World Map");
}
// F3VB --tactics-teste: a campanha inteira por dentro (vaga 9, apagada no fim). Devolve "" ou o que deu errado
std::string Game::test_campaign(int step) {
    static int round = 0; World* W = world_.get();
    switch (step) {
        case 0: new_campaign(0, 8); return in_campaign_ ? "" : "a campanha nao comecou";
        case 1: if (panel == BRIEF) screen_act(A_OK, 0); return !W ? "missao 1 nao abriu" : W->squad.size() != 3 ? "esquadrao diferente de 3" : W->actors[static_cast<std::size_t>(W->player)].armour < 0 ? "Mick sem armadura" : "";
        case 2: if (!W) return "sem mundo"; W->set_turn_mode(2); W->start_combat(); round = W->tb.round; if (!W->tb.on) return "os turnos nao comecaram"; W->end_turn(); return "";
        case 3: { if (!W) return "sem mundo"; const bool back = !W->tb.on || W->tb.round > round; W->end_combat(); W->set_turn_mode(host_.turn_mode); return back ? "" : "a vez do jogador nao voltou"; }
        case 4: skip_mission(); { int open = 0; for (const Campaign::Place& p : camp_.places) if (!camp_.state(p).empty()) ++open; return panel != WORLDMAP ? "nao voltou ao mapa-mundi" : open < 2 ? "nenhum lugar novo abriu" : camp_.squad.size() != 3 ? "o esquadrao nao voltou inteiro" : ""; }
        case 5: { const std::size_t n = camp_.squad.size(), r = camp_.reserve.size(), k = camp_.stock.size(); if (!load_campaign(8)) return "nao leu o jogo salvo"; return camp_.squad.size() == n && camp_.reserve.size() == r && camp_.stock.size() == k ? "" : "o jogo salvo voltou diferente"; }
        case 6: go("mission_name_b01"); return "";
        case 7: return !W ? "a base nao abriu" : W->squad.size() != 3 ? "esquadrao incompleto na base" : "";
        default: { const std::string p = slot_path(8); std::remove(p.c_str()); std::remove((p + ".bak").c_str()); show_home(); return ""; }
    }
}
void Game::finish_mission(const std::string& how) {
    end_how_ = how; if (!world_) return; if (host_.log) host_.log("tactics: fim da missao " + opt_.mission + ": " + how);
    const bool good = how == "World Map" || how == "Win Screen"; const std::string next = world_->dir ? world_->dir->next_mission : "";
    if (!good) { std::string t = world_->dir ? world_->dir->line(world_->dir->death_text) : ""; if (how == "Fail Screen" && cur_.kind == UiEv::TEXT && !box_.empty()) t = box_; box_ = t.empty() ? L("Rest in peace, Warrior.", "Descanse em paz, guerreiro.") : t; panel = OVER; scroll_ = 0; if (host_.voice) host_.voice("music/battle/mx_end_dth.mp3"); over_step_ = 0; return; }
    if (!in_campaign_) { panel = OVER; box_ = L("Mission complete.", "Missao cumprida."); return; }
    encounter_ = false; opt_.band.clear(); camp_.take_from(*world_); world_.reset(); camp_.update_pools(lab()); team_sel_.clear(); autosave(); end_how_.clear(); music_t_ = 0;
    if (how == "Win Screen") { panel = OVER; end_how_ = how; box_ = L("The campaign is over. Well done, Warrior.", "A campanha terminou. Muito bem, guerreiro."); return; }
    panel = WORLDMAP; pick_ = 0; toast(L("Campaign saved", "Campanha salva"));
    if (!next.empty()) go(next);
}
std::string Game::slot_path(int s) const { return host_.save_dir + (host_.save_dir.empty() || host_.save_dir.back() == '/' || host_.save_dir.back() == '\\' ? "" : "/") + "tactics_slot" + std::to_string(s + 1) + ".sav"; }
void Game::autosave() { std::string e; if (!camp_.save(slot_path(camp_.slot), e)) { toast(e); if (host_.log) host_.log("tactics: salvar: " + e); } else if (host_.log) host_.log("tactics: campanha salva em " + slot_path(camp_.slot)); }
void Game::new_campaign(int h, int slot) {
    if (h < 0 || h >= static_cast<int>(camp_.heroes.size())) return;
    Actor a; std::string e; lab().make_recruit(camp_.heroes[static_cast<std::size_t>(h)], a, e); if (!e.empty()) { toast(e); return; }
    lab().starting_kit(a);
    in_campaign_ = true; camp_.begin(a, slot); if (host_.log) host_.log("tactics: campanha nova: " + a.title); go("mission_name_01");
}
bool Game::load_campaign(int slot) { std::string e; if (!camp_.load(slot_path(slot), lab(), e)) { toast(e); return false; } camp_.slot = slot; in_campaign_ = true; world_.reset(); panel = WORLDMAP; pick_ = 0; dest_.clear(); travel_ = 0; if (host_.log) host_.log("tactics: campanha lida: " + slot_path(slot)); return true; }
void Game::go(const std::string& n) { const Campaign::Place* p = camp_.place(n); if (!p) return; dest_ = p->name; panel = WORLDMAP; const float d = std::hypot(static_cast<float>(p->x - camp_.px), static_cast<float>(p->y - camp_.py)); travel_ = std::clamp(d / 500.f, 0.4f, 3.f); tx_ = travel_; }
void Game::show_home() { ses_.leave(); panel = HOME; page_ = 0; encounter_ = false; wgo_ = false; ask_ = 0; world_.reset(); in_campaign_ = false; end_how_.clear(); scroll_ = 0; music_t_ = 0; }

// ------------------------------------------------------------------------------------------------ barra do jogo (medidas da tela 800 x 600 do original + 112)
void Game::draw_tabs(std::vector<Button>& b) {
    World& W = *world_; if (W.squad.empty()) return; const bool bar = host_.classic_hud && !host_.touch; const bool og = bar && orig(); const float w = og ? 80.f : bar ? 78.f : host_.touch ? 104.f : 84.f, h = og ? 30.f : bar ? 20.f : host_.touch ? 40.f : 22.f; float x = og ? 347.f : bar ? 352.f : 512.f - static_cast<float>(W.squad.size()) * (w + 4) * 0.5f; const float y = og ? gy1_ - 129.f : bar ? gy1_ - 128.f + 1.f : gy0_ + 6.f;
    for (std::size_t k = 0; k < W.squad.size() && k < 6; ++k) {
        const Actor& a = W.actors[static_cast<std::size_t>(W.squad[k])]; const bool on = std::find(team_sel_.begin(), team_sel_.end(), a.id) != team_sel_.end() || a.id == W.player; const float q = a.dead ? 0.f : static_cast<float>(a.hp) / static_cast<float>(std::max(1, a.hp_max));
        if (og) { draw_art(art(on ? "gui/btn/squad_up.zar" : "gui/btn/squad_dn.zar"), x, y, x + 80, y + 30); if (!a.dead && a.hurt_t > 0 && W.time - a.hurt_t < 0.35f) host_.ui->rect(x + 3, y + 2, x + 77, y + 26, 0.85f, 0.05f, 0.03f, 0.6f); bmp("lite", x + 40, y + 4, (a.points > 0 ? "+" : "") + a.title.substr(0, 10), a.dead ? 0x906050 : 0xE6C84B, 1); host_.ui->rect(x + 6, y + 20, x + 74, y + 22, 0, 0, 0, 1); host_.ui->rect(x + 6, y + 20, x + 6 + 68 * q, y + 22, q > 0.5f ? 0.f : 0.9f, q > 0.25f ? 0.7f : 0.1f, 0, 1); b.push_back({x, y, x + w, y + h - 4, "", A_MEMBER, static_cast<int>(k), on, ""}); x += 81; continue; }
        host_.ui->rect(x, y + h, x + w, y + h + 4, 0, 0, 0, 0.9f); host_.ui->rect(x + 1, y + h + 1, x + 1 + (w - 2) * q, y + h + 3, q > 0.5f ? 0.2f : 0.9f, q > 0.25f ? 0.85f : 0.2f, 0.15f, 1);
        std::string t = a.title.substr(0, 10); if (a.points > 0) t += " +"; b.push_back({x, y, x + w, y + h, a.dead ? "x " + t : t, A_MEMBER, static_cast<int>(k), on, bar ? "gui/btn/squad" : ""}); x += w + 4;
    }
    if (host_.touch && W.squad.size() > 1) b.push_back({x, y, x + 60, y + h, L("ALL", "TODOS"), A_ALL, 0, team_sel_.size() == W.squad.size(), ""});
    if (!W.tb.on) turn_snd_ = -1;
    if (W.tb.on) { const Actor& c = W.actors[static_cast<std::size_t>(W.tb.order.empty() ? 0 : W.tb.order[std::min(W.tb.at, W.tb.order.size() - 1)])]; const float X = gx1_ - 268, Y = bar ? gy1_ - 190.f : gy0_ + 60.f;
        if (const int now = c.player ? 1 : 0; now != turn_snd_) { if (host_.play && (turn_snd_ >= 0 || now)) host_.play(now ? "sound/game/yourturn.wav" : "sound/game/endturn.wav", 0.7f, 0); turn_snd_ = now; }      // v24.3: os avisos do original
        if (const Art& pn = art(c.player ? "gui/back/end_turn.zar" : "gui/back/other_turn.zar"); og && bar && pn.id) {      // v24.3: o painel do original, em cima da barra
            const float x0 = gx1_ - static_cast<float>(pn.w) - 6, y0 = gy1_ - 128 - static_cast<float>(pn.h); draw_art(pn, x0, y0, gx1_ - 6, gy1_ - 128); char n[12]; std::snprintf(n, sizeof n, "%d", W.tb.round); text(x0 + 21, y0 + 26, 13, n, 0x90F070, 1);
            if (c.player) { text(x0 + 60, y0 + 2, 14, gt("misc_yourturn"), 0xF0E070, 1); const Art& e = art("gui/btn/endtrn_up.zar"); const float ew = std::min(33.f, static_cast<float>(e.w)), eh = std::min(23.f, static_cast<float>(e.h)); b.push_back({x0 + 56 - ew * 0.5f, y0 + 33 - eh * 0.5f, x0 + 56 + ew * 0.5f, y0 + 33 + eh * 0.5f, L("END", "FIM"), A_ENDTURN, 0, false, "gui/btn/endtrn"}); b.push_back({x0 + 78, y0 + 22, x0 + 111, y0 + 44, L("EXIT", "SAIR"), A_ENDCOMBAT, 0, false, ""}); }
            else { text(x0 + 60, y0 + 2, 14, gt("misc_otherturn"), 0xF0E070, 1); text(x0 + 77, y0 + 25, 12, c.hostile && seen_[static_cast<std::size_t>(c.id)] <= W.time ? L("Enemy", "Inimigo") : c.title.substr(0, 11), 0xFF9070, 1); }
        } else { frame_box(X, Y, X + 256, Y + 56, 0.85f); text(X + 128, Y + 4, 17, c.player ? std::string(L("Your turn: ", "Sua vez: ")) + W.actors[static_cast<std::size_t>(W.player)].title : c.hostile && seen_[static_cast<std::size_t>(c.id)] <= W.time ? L("Enemy turn", "Vez do inimigo") : c.title, c.player ? 0x90F070 : 0xFF9070, 1); if (c.player) { b.push_back({X + 6, Y + 27, X + 126, Y + 52, L("END TURN", "FIM DA VEZ"), A_ENDTURN, 0, false, ""}); b.push_back({X + 130, Y + 27, X + 250, Y + 52, L("END COMBAT", "SAIR DA LUTA"), A_ENDCOMBAT, 0, false, ""}); } }
        if (cost_ != -2 && panel == NONE) { float vx, vy; host_.ui->to_virtual(mx_, my_, vx, vy); const Actor& P = W.actors[static_cast<std::size_t>(W.player)]; text(vx, vy + 16, 17, cost_ < 0 || static_cast<float>(cost_) > P.ap ? "X" : std::to_string(cost_), cost_ < 0 || static_cast<float>(cost_) > P.ap ? 0xFF4030 : 0xFFFFFF, 1); } }
    if (W.dir) for (const auto& t : W.dir->timers) if (t.second.show && t.second.t > 0) { char s[32]; std::snprintf(s, sizeof s, "%d:%02d", static_cast<int>(t.second.t) / 60, static_cast<int>(t.second.t) % 60); text(512, gy0_ + 34, 30, s, 0xFF6040, 1); }
}
void Game::draw_bar(std::vector<Button>& b) {
    World& W = *world_; const Actor& P = W.actors[static_cast<std::size_t>(W.player)]; const float Y = gy1_ - 128.f; const Art& bg = art("gui/back/game_bar_long.zar");
    if (bg.id) draw_art(bg, 0, Y, 1024, Y + 128); else frame_box(0, Y, 1024, gy1_, 0.95f);
    auto hot = [&](float x0, float y0, float x1, float y1, int a, int arg = 0) { b.push_back({x0, y0, x1, y1, "", a, arg, false, ""}); };
    const bool og = orig(); if (og && !minimap_text_) host_.ui->rect(118, Y + 10, 342, Y + 118, 0, 0, 0, 1);
    // mini mapa: a tela verde (120..342 x 12..116)
    const float mx0 = 123, my0 = Y + 13, mx1 = 339, my1 = Y + 115;
    if (og && !minimap_text_ && W.dir && !W.dir->minimap_ok) { char nn[48]; std::snprintf(nn, sizeof nn, "gui/misc/minimap_noise%04d.zar", static_cast<int>(t_ * 12) % 5); draw_art(art(nn), mx0, my0, mx1, my1); }      // sem radar nesta missao: chuvisco
    if (radar_.id && !(og && minimap_text_) && (!W.dir || W.dir->minimap_ok)) {
        float sx = (cam.x - cam.z) * 6.f, sy = -(cam.x + cam.z) * 3.f - cam.y * 7.348f; const float cu = (sx - rad_x_) * rad_s_ / static_cast<float>(rad_n_), cv = (sy - rad_y_) * rad_s_ / static_cast<float>(rad_n_), zoomk = orig() ? 7.69f / map_zoom_ : 9.f, uw = (mx1 - mx0) * zoomk * rad_s_ / static_cast<float>(rad_n_) * 0.5f, vh = (my1 - my0) * zoomk * rad_s_ / static_cast<float>(rad_n_) * 0.5f;
        const float u0 = std::max(0.f, cu - uw), u1 = std::min(1.f, cu + uw), v0 = std::max(0.f, cv - vh), v1 = std::min(1.f, cv + vh); auto X = [&](float u) { return mx0 + (u - (cu - uw)) / (2 * uw) * (mx1 - mx0); }; auto V = [&](float v) { return my0 + (v - (cv - vh)) / (2 * vh) * (my1 - my0); };
        if (u1 > u0 && v1 > v0) draw_art(radar_, X(u0), V(v0), X(u1), V(v1), u0, v0, u1, v1);
        const float hw = static_cast<float>(w_) * 0.5f / zoom * rad_s_ / static_cast<float>(rad_n_), hh = (static_cast<float>(h_) - (og ? 128.f * host_.ui->scale() : 0.f)) * 0.5f / zoom * rad_s_ / static_cast<float>(rad_n_), ax = std::max(mx0, X(cu - hw)), bx = std::min(mx1, X(cu + hw)), ay = std::max(my0, V(cv - hh)), by = std::min(my1, V(cv + hh)); for (const auto& r : {std::array<float, 4>{ax, ay, bx, ay + 1}, {ax, by - 1, bx, by}, {ax, ay, ax + 1, by}, {bx - 1, ay, bx, by}}) host_.ui->rect(r[0], r[1], r[2], r[3], 0.15f, 0.2f, 0.9f, 1);
        for (const Actor& a : W.actors) { if (a.dead || a.off || a.riding >= 0 || !visible(a)) continue; const float u = ((a.p.x - a.p.z) * 6.f - rad_x_) * rad_s_ / static_cast<float>(rad_n_), v = (-(a.p.x + a.p.z) * 3.f - a.p.y * 7.348f - rad_y_) * rad_s_ / static_cast<float>(rad_n_), x = X(u), y = V(v); if (x < mx0 + 2 || x > mx1 - 2 || y < my0 + 2 || y > my1 - 2) continue; if (og) { const Art& c = art("gui/misc/mmap/circle1.zar"); draw_art(c, x - 3.5f, y - 3.5f, x + 3.5f, y + 3.5f, 0, 0, 1, 1, a.hostile ? 0xFF2010 : a.player ? 0xFFFFFF : 0x909090); continue; } const float r = a.player ? 2.6f : 2.f; host_.ui->rect(x - r, y - r, x + r, y + r, a.hostile || a.player ? 1.f : 0.6f, a.hostile ? 0.15f : a.player ? 1.f : 0.6f, a.hostile ? 0.1f : a.player ? 1.f : 0.6f, 1); }
    }
    if (og && panel == OVER) return;                                           // medido: sem ninguem para comandar, a barra fica vazia
    // AP: uma luz por ponto
    const int ap = static_cast<int>(P.ap + 0.01f), am = static_cast<int>(P.ap_max); for (int i = 0; i < am && i < 28; ++i) { if (og) { const float x = 479 + 9.f * static_cast<float>(i); draw_art(art("gui/misc/ap_dot_back.zar"), x, Y + 32, x + 8, Y + 40); if (i < ap) draw_art(art("gui/misc/ap_dot_front.zar"), x, Y + 32, x + 8, Y + 40, 0, 0, 1, 1, 0x00F000); continue; } const float x = 483 + 9.f * static_cast<float>(i), y = Y + 39; host_.ui->rect(x, y - 3, x + 6, y + 3, 0.05f, 0.05f, 0.04f, 1); host_.ui->rect(x + 1, y - 2, x + 5, y + 2, i < ap ? 0.1f : 0.25f, i < ap ? 0.9f : 0.25f, i < ap ? 0.1f : 0.22f, 1); }
    // retrato (o do .ent; sem ele, o corpo inteiro do personagem)
    const float px0 = og ? 382.f : 385.f, px1 = og ? 446.f : 449.f; host_.ui->rect(px0, Y + 46, px1, Y + 121, 0.02f, 0.05f, 0.02f, 1); { const Art& f = art("gui/char/" + face_of(P) + ".zar"); if (f.id) portrait(f, px0, Y + 46, px1, Y + 121); else if (const Seq* q = P.spr ? P.spr->seq("Stand") ? P.spr->seq("Stand") : P.seq : nullptr) { int fr = 0; for (int v : q->frames) if (v >= 0) { fr = v; break; } Atlas::Slot sl; int ox, oy; if (image(P.spr, q->anim, fr, 5, &P, sl, ox, oy)) { const float k = std::min(60.f / static_cast<float>(sl.w), 72.f / static_cast<float>(sl.h)), ww = static_cast<float>(sl.w) * k, hh = static_cast<float>(sl.h) * k; Art t; t.id = atlas_.gl(sl.page); draw_art(t, 417 - ww / 2, Y + 84 - hh / 2, 417 + ww / 2, Y + 84 + hh / 2, static_cast<float>(sl.x) * atlas_.inv_w(sl.page), static_cast<float>(sl.y) * atlas_.inv_h(sl.page), static_cast<float>(sl.x + sl.w) * atlas_.inv_w(sl.page), static_cast<float>(sl.y + sl.h) * atlas_.inv_h(sl.page), 0x70FF70); } } }
    char t[96]; std::snprintf(t, sizeof t, "%dHP", P.hp); if (og) { bmp("lite", 384, Y + 98, t, P.hp * 3 < P.hp_max ? 0xFF5040 : 0xE6C84B); bmp("lite", 384, Y + 108, std::to_string(P.armour_class()) + "AC", 0xE6C84B); } else text(388, Y + 92, 14, t, P.hp * 3 < P.hp_max ? 0xFF5040 : kGreen); { const int ac = P.armour_class(); std::snprintf(t, sizeof t, "%dAC", ac); if (!og) text(388, Y + 105, 14, t, kGreen); } hot(385, Y + 46, 449, Y + 121, A_CHAR);
    // mao esquerda = a arma em uso; direita = a proxima arma da mochila (clique troca)
    auto slot = [&](float x0, float x1, const Item& it, const WMode& m, bool dim) { { const Art& pl = art(dim ? "gui/btn/rhand_up.zar" : "gui/btn/lhand_up.zar"); if (pl.id) draw_art(pl, x0, Y + 50, x1, Y + 121); else host_.ui->rect(x0, Y + 52, x1, Y + 118, 0.13f, 0.13f, 0.12f, 1); } if (it.w) icon(W.sprite(it.sprite), "guibig", x0 + 6, Y + 58, x1 - 6, Y + 116); if (dim) host_.ui->rect(x0, Y + 51, x1, Y + 120, 0.05f, 0.05f, 0.04f, 0.5f); if (og) { std::string q = m.name; for (char& c : q) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32); const std::uint32_t c = dim ? 0x8A7A30 : 0xE6C84B; bmp("medium", x1 - 17, Y + 54, q, c, 2); bmp("medium", x0 + 7, Y + 100, std::to_string(W.attack_ap(P, m)) + "AP", c); return; } std::string n = m.name; for (char& c : n) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32); float np = 18; while (np > 9 && tw(np, n) > x1 - x0 - 40) np -= 1; text(x1 - 6, Y + 54, np, n, dim ? 0x807040 : kGold, 2); text(x0 + 6, Y + 98, 18, std::to_string(W.attack_ap(P, m)) + "AP", dim ? 0x807040 : kGold); };
    const Item& hi = W.hand(P); const Weapon& wp = W.weapon(P); slot(og ? 457.f : 461.f, og ? 599.f : 602.f, hi, W.mode(P), false); if (hi.count > 1 && og) bmp("medium", 465, Y + 54, "x" + std::to_string(hi.count), 0xE6C84B); else if (hi.count > 1) text(467, Y + 54, 18, "x" + std::to_string(hi.count), kGold); if (wp.clip > 0) { const float q = static_cast<float>(hi.loaded) / static_cast<float>(wp.clip); host_.ui->rect(594, Y + 58, 599, Y + 112, 0, 0, 0, 1); host_.ui->rect(595, Y + 111 - 52 * q, 598, Y + 111, 0.2f, 0.85f, 0.2f, 1); int res = 0; for (const Item& i : P.inv) if (i.kind == Item::AMMO && i.ammo_type == wp.ammo_type) res += i.count; std::snprintf(t, sizeof t, "%d/%d", hi.loaded, res); if (og) bmp("lite", 576, Y + 106, t, hi.loaded ? 0xE6C84B : 0xFF5040, 2); else text(588, Y + 100, 15, t, hi.loaded ? kGold : 0xFF5040, 2); }
    int nx = -1; if (og) for (std::size_t k = 0; k < P.inv.size(); ++k) if (static_cast<int>(k) != P.hand && static_cast<int>(k) != P.armour && P.inv[k].key == P.hand2) nx = static_cast<int>(k); if (og && P.hand2.empty()) for (std::size_t k = 0; k < P.inv.size() && nx < 0; ++k) if (P.inv[k].kind == Item::HEAL) nx = static_cast<int>(k);
    for (int k = 1; k <= static_cast<int>(P.inv.size()) && nx < 0; ++k) { const int i = (std::max(0, P.hand) + k) % static_cast<int>(P.inv.size()); if (i != P.hand && P.inv[static_cast<std::size_t>(i)].w) nx = i; } if (nx >= 0 && og && !P.inv[static_cast<std::size_t>(nx)].w) { const Item& it = P.inv[static_cast<std::size_t>(nx)]; draw_art(art("gui/btn/rhand_up.zar"), 610, Y + 50, 752, Y + 121); icon(W.sprite(it.sprite), "guibig", 616, Y + 58, 746, Y + 116); host_.ui->rect(610, Y + 51, 752, Y + 120, 0.05f, 0.05f, 0.04f, 0.4f); bmp("medium", 735, Y + 54, "USE ON", 0x8A7A30, 2); if (it.count > 1) bmp("medium", 618, Y + 54, "x" + std::to_string(it.count), 0x8A7A30); }
    else if (nx >= 0) slot(og ? 610.f : 613.f, og ? 752.f : 754.f, P.inv[static_cast<std::size_t>(nx)], P.inv[static_cast<std::size_t>(nx)].w->modes[0], true); else host_.ui->rect(613, Y + 52, 754, Y + 118, 0.1f, 0.1f, 0.09f, 1);
    hot(461, Y + 52, 602, Y + 118, A_MODE, 2); hot(613, Y + 52, 754, Y + 118, A_WPN); if (og) { const Art& c = art(P.aimed ? "gui/btn/lhand_upt1.zar" : "gui/btn/lhand_upt0.zar"); draw_art(c, 576, Y + 98, 597, Y + 117); hot(574, Y + 96, 599, Y + 119, A_TARGETMODE); }
    // sentinela (3) e postura (3)
    static const char* sn[3] = {"gui/btn/sentry1", "gui/btn/sentry2", "gui/btn/sentry3"}; for (int i = 0; i < 3; ++i) { const float y = Y + (og ? 46.f : 48.f) + 25.f * static_cast<float>(i), x = og ? 762.f : 764.f; b.push_back({x, y, x + 29, y + 22, "", A_SENTRY, i, P.sentry == i, sn[i], 0, og ? 0xC87300u : 0u}); } static const char* st[3] = {"gui/btn/stand", "gui/btn/crouch", "gui/btn/prone"}; for (int i = 0; i < 3; ++i) { const float y = Y + (og ? 47.f : 48.f) + (og ? 24.5f : 25.f) * static_cast<float>(i), x = og ? 800.f : 802.f; b.push_back({x, y, x + 30, y + 24, "", A_SETSTANCE, i, static_cast<int>(P.want) == i, st[i]}); }
    static const std::pair<const char*, int> bt1[5] = {{"SKL", A_SKILLDEX}, {"INV", A_BAG}, {"CHR", A_CHAR}, {"PIP", A_PIP}, {"MNU", A_MENU}}, bt0[5] = {{"R", A_RELOAD}, {"INV", A_BAG}, {"CHR", A_CHAR}, {"PIP", A_PIP}, {"MNU", A_MENU}}; const auto* bt = orig() ? bt1 : bt0; for (int i = 0; i < 5; ++i) { const float y = Y + (og ? 6.f : 7.f) + (og ? 23.f : 23.2f) * static_cast<float>(i); b.push_back({857, y, 906, y + 22, bt[i].first, bt[i].second, 0, false, "gui/btn/gbar_std", orig() ? 6 : 0}); }
    if (orig()) { b.push_back({344, Y + 48, 372, Y + 78, "", A_MODE2, 0, !minimap_text_, "gui/btn/map"}); b.push_back({344, Y + 78, 372, Y + 108, "", A_MODE2, 1, minimap_text_, "gui/btn/text"}); if (!minimap_text_) { bmp("monitor", 327, Y + 14, "+", 0xE6C84B); bmp("monitor", 327, Y + 104, "-", 0xE6C84B); } hot(mx0, my0, mx1, my1, A_CENTER); hot(322, Y + 10, 340, Y + 28, A_ZIN); hot(322, Y + 98, 340, Y + 116, A_ZOUT); if (minimap_text_) {      // registro de texto: enche de cima para baixo e so entao rola, como no original
            std::vector<std::string> all; for (std::size_t k = history_.size() > 40 ? history_.size() - 40 : 0; k < history_.size(); ++k) { std::vector<std::string> l; wrap("\x7f" + history_[k], mx1 - mx0 - 16, 10, l); all.insert(all.end(), l.begin(), l.end()); }
            const std::size_t n0 = all.size() > 9 ? all.size() - 9 : 0; float yy = my0 + 4; for (std::size_t k = n0; k < all.size(); ++k) { bmp("monitor", mx0 + 5, yy, all[k], 0x3FF836); yy += 11; } } }
    if (P.points > 0 && !og) text(720, Y + 28, 16, L("LEVEL UP: open CHR", "SUBIU DE NIVEL: abra CHR"), 0x90FF70, 1);
}

// ------------------------------------------------------------------------------------------------ telas
bool Game::draw_screen(std::vector<Button>& b) {
    f3v::GuiGL& U = *host_.ui; World* W = world_.get(); auto btn = [&](float x0, float y0, float x1, float y1, const std::string& t, int a, int arg = 0, bool on = false) { b.push_back({x0, y0, x1, y1, t, a, arg, on, ""}); };
    auto pip = [&](const std::string& title) { const Art& p = art("gui/back/pipboy.zar"); if (p.id) draw_art(p, 112, 120, 912, 592); else frame_box(112, 120, 912, 592, 0.96f); U.rect(346, 156, 884, 566, 0.f, 0.02f, 0.f, 1); if (!title.empty()) text(362, 160, 24, title, kGreen); };
    auto face = [&](const std::string& key, float x0, float y0, float x1, float y1) { for (const std::string& n : {"gui/char/big/" + low(key) + ".zar", "gui/char/" + low(key) + ".zar"}) if (files_.has(n)) { const Art& f = art(n); if (f.id) { const float k = std::min((x1 - x0) / static_cast<float>(f.w), (y1 - y0) / static_cast<float>(f.h)), w = static_cast<float>(f.w) * k, h = static_cast<float>(f.h) * k; portrait(f, (x0 + x1 - w) / 2, (y0 + y1 - h) / 2, (x0 + x1 + w) / 2, (y0 + y1 + h) / 2); return true; } } return false; };
    auto stats = [&](const Actor& a, float x, float y) { static const char* n[7] = {"Strength", "Perception", "Endurance", "Charisma", "Intelligence", "Agility", "Luck"}; char t[128]; for (int i = 0; i < 7; ++i) { text(x + 100, y, 17, n[i], kGreen, 2); std::snprintf(t, sizeof t, "%02d", a.special[i]); text(x + 112, y, 17, t, kGreen); y += 19; } y += 10; std::snprintf(t, sizeof t, "Hit Points %d/%d", a.hp, a.hp_max); text(x, y, 17, t, kGreen); y += 19; std::snprintf(t, sizeof t, "Action Points %d", static_cast<int>(a.ap_max)); text(x, y, 17, t, kGreen); y += 28; for (int i = 0; i < SK_SHOWN; ++i) if (a.sk.tag[i]) { std::snprintf(t, sizeof t, "%s %d%%", skill_title(i), a.sk.v[i]); text(x, y, 17, t, kGreen); y += 19; } };
    auto item_name = [&](const Item& i) { std::string s = i.title; if (i.count > 1) s += " x" + std::to_string(i.count); return s; };
    switch (panel) {
        case HOME: {
            U.rect(-3000, -3000, 4000, 4000, 0.05f, 0.045f, 0.035f, 1); const Art& m = art("gui/back/menu.zar"); if (m.id) draw_art(m, 322, 120, 702, 640); else frame_box(322, 120, 702, 640, 0.95f);
            text(512, 134, 34, "Fallout Tactics", kGold, 1); float y = 196; bool any = false; for (int s = 0; s < 3; ++s) any |= !Campaign::summary(slot_path(s)).empty();
            for (const auto& i : {std::pair<const char*, int>{L("NEW CAMPAIGN", "CAMPANHA NOVA"), A_NEW}, {L("LOAD CAMPAIGN", "CONTINUAR CAMPANHA"), any ? A_LOAD : A_NONE}, {L("SINGLE MISSIONS / TEST SCENES", "MISSOES AVULSAS / CENAS DE TESTE"), A_SCENES}, {L("OPTIONS", "OPCOES"), A_OPTIONS}, {L("CONTROLS", "CONTROLES"), A_HELP}, {L("BACK TO LAUNCHER", "VOLTAR AO LAUNCHER"), A_EXIT}}) { btn(352, y, 672, y + 46, i.first, i.second); y += 62; }
            text(512, 590, 15, L("Experimental. Uses your own copy of the game.", "Experimental. Usa a sua copia do jogo."), kPaper, 1); return true;
        }
        case OPTIONS: {
            U.rect(-3000, -3000, 4000, 4000, 0.05f, 0.045f, 0.035f, world_ ? 0.6f : 1.f); frame_box(232, 180, 792, 560, 0.96f); text(512, 192, 28, L("Options", "Opcoes"), kGold, 1); const char* tm[3] = {L("Continuous (CTB)", "Continuo (CTB)"), L("Turn based: individual", "Turnos: individual"), L("Turn based: squad", "Turnos: esquadrao")};
            btn(302, 250, 722, 296, std::string(L("Combat: ", "Combate: ")) + tm[std::clamp(host_.turn_mode, 0, 2)], A_TURNMODE); btn(302, 312, 722, 358, std::string(L("Interface: ", "Interface: ")) + (host_.classic_hud ? L("original bar", "barra do original") : L("simple", "simples")), A_HUD);
            { const char* tl[3] = {L("campaign clock", "relogio da campanha"), L("always day", "sempre dia"), L("always night", "sempre noite")}; btn(302, 370, 722, 416, std::string(L("Light: ", "Luz: ")) + tl[std::clamp(host_.light_mode, 0, 2)], A_LIGHT); }
            text(512, 432, 16, L("Continuous: everyone acts at once and AP refill over time.", "Continuo: todos agem juntos e o AP volta com o tempo."), kPaper, 1); text(512, 454, 16, L("Turn based: combat starts when someone attacks. Enter ends the turn.", "Turnos: a luta comeca quando alguem ataca. Enter termina a vez."), kPaper, 1); btn(432, 496, 592, 540, "OK", A_CLOSE); return true;
        }
        case CREATE: {
            U.rect(-3000, -3000, 4000, 4000, 0, 0, 0, 1); const Art& bg = art("gui/back/sel_char.zar"); if (bg.id) draw_art(bg, 112, 84, 912, 684); else frame_box(112, 84, 912, 684, 0.96f);
            static int cached = -1; static Actor hero; static std::string desc; if (cached != hero_) { cached = hero_; std::string e; hero = Actor{}; lab().make_recruit(camp_.heroes[static_cast<std::size_t>(hero_)], hero, e); const auto d = lab().text.find("desc_" + low(hero.key)); desc = d == lab().text.end() ? "" : d->second; }
            face(hero.key, 170, 126, 450, 420); text(480, 128, 26, hero.title, kGreen); stats(hero, 480, 166); std::vector<std::string> l; wrap(desc, 200, 16, l); float y = 166; for (const std::string& s : l) { text(660, y, 16, s, kGreen); y += 18; if (y > 410) break; }
            btn(214, 478, 392, 512, L("TAKE", "ESCOLHER"), A_TAKEHERO); btn(466, 482, 508, 516, "<", A_HERO, -1); btn(516, 482, 558, 516, ">", A_HERO, 1); btn(632, 478, 810, 512, L("BACK", "VOLTAR"), A_HOME); text(512, 542, 24, L("CHARACTER SELECTION", "ESCOLHA O PERSONAGEM"), kGold, 1); return true;
        }
        case SLOTS: {
            U.rect(-3000, -3000, 4000, 4000, 0.05f, 0.045f, 0.035f, 1); frame_box(232, 200, 792, 560, 0.96f); text(512, 212, 28, slot_mode_ ? L("Load campaign", "Continuar campanha") : L("New campaign: choose a slot", "Campanha nova: escolha a vaga"), kGold, 1);
            for (int s = 0; s < 3; ++s) { const std::string q = Campaign::summary(slot_path(s)); const float y = 270 + 66.f * static_cast<float>(s); btn(262, y, 762, y + 50, std::to_string(s + 1) + ".  " + (q.empty() ? L("(empty)", "(vazia)") : q + (slot_mode_ ? "" : L("   (will be replaced)", "   (sera trocada)"))), slot_mode_ && q.empty() ? A_NONE : A_SLOT, s); } btn(432, 496, 592, 540, L("BACK", "VOLTAR"), A_HOME); return true;
        }
        case WORLDMAP: {
            U.rect(-3000, -3000, 4000, 4000, 0, 0, 0, 1); const float X0 = 138, Y0 = 105, X1 = 741, Y1 = 665; const Art& f = art("gui/back/worldmap.zar"); if (f.id) draw_art(f, 112, 84, 912, 684); const Art& m = art("@world"); const float sc = 0.4f * 0.62f, vw = (X1 - X0) / sc, vh = (Y1 - Y0) / sc, MW = static_cast<float>(camp_.map_w()), MH = static_cast<float>(camp_.map_h());
            float px = static_cast<float>(camp_.px), py = static_cast<float>(camp_.py); if (travel_ > 0) if (const Campaign::Place* d = camp_.place(dest_)) { const float t = 1 - travel_ / std::max(0.01f, tx_); px += (static_cast<float>(d->x) - px) * t; py += (static_cast<float>(d->y) - py) * t; }
            wm_x_ = std::clamp(px - vw / 2, 0.f, std::max(0.f, MW - vw)); wm_y_ = std::clamp(py - vh / 2, 0.f, std::max(0.f, MH - vh)); if (vh > MH) wm_y_ = 0; if (m.id) draw_art(m, X0, Y0, X1, std::min(Y1, Y0 + MH * sc), wm_x_ / MW, wm_y_ / MH, (wm_x_ + vw) / MW, std::min(1.f, (wm_y_ + vh) / MH)); else U.rect(X0, Y0, X1, Y1, 0.1f, 0.12f, 0.08f, 1);
            { const struct { const char* n; float x, y; } c[] = {{"tl", 136, 97}, {"tr", 699, 97}, {"bl", 136, 623}, {"br", 699, 623}}; for (const auto& i : c) { const Art& q = art(std::string("gui/back/wm_") + i.n + ".zar"); if (q.id) draw_art(q, i.x, i.y, i.x + static_cast<float>(q.w), i.y + static_cast<float>(q.h)); } }      // cantos da moldura por cima do mapa
            int k = -1; std::vector<int> open;
            for (const Campaign::Place& p : camp_.places) { ++k; const std::string s = camp_.state(p); if (s.empty() || (!p.x && !p.y)) continue; open.push_back(k); const float x = X0 + (static_cast<float>(p.x) - wm_x_) * sc, y = Y0 + (static_cast<float>(p.y) - wm_y_) * sc; if (x < X0 + 8 || x > X1 - 8 || y < Y0 + 8 || y > Y1 - 8) continue; const bool sel = k == pick_ && !dest_.size(); const float r = p.bunker ? 7.f : 9.f; const bool done = s == "Done" && !p.bunker; U.rect(x - r - 1, y - r - 1, x + r + 1, y + r + 1, 0, 0, 0, 0.8f); U.rect(x - r, y - r, x + r, y + r, done ? 0.35f : p.bunker ? 0.2f : 0.95f, done ? 0.45f : p.bunker ? 0.75f : 0.75f, done ? 0.35f : p.bunker ? 1.f : 0.15f, sel ? 1.f : 0.8f); text(x, y + r + 2, 16, p.title, sel ? 0xFFFFFF : kGold, 1); b.push_back({x - 20, y - 16, x + 20, y + 26, "", A_PLACE, k, false, ""}); }
            { const float x = X0 + (px - wm_x_) * sc, y = Y0 + (py - wm_y_) * sc; U.rect(x - 1.5f, y - 13, x + 1.5f, y + 13, 1, 1, 1, 0.95f); U.rect(x - 13, y - 1.5f, x + 13, y + 1.5f, 1, 1, 1, 0.95f); }
            // lista dos lugares abertos na telinha da direita (serve tambem para o toque e o controle)
            float y = 238; const int first = std::max(0, static_cast<int>(open.size()) - 8); for (std::size_t i = static_cast<std::size_t>(first); i < open.size(); ++i) { const Campaign::Place& p = camp_.places[static_cast<std::size_t>(open[i])]; const bool done = camp_.state(p) == "Done" && !p.bunker; btn(766, y, 894, y + 23, (done ? "* " : "") + p.title, A_PLACE, open[i], open[i] == pick_); y += 26; }
            if (pick_ >= 0 && pick_ < static_cast<int>(camp_.places.size()) && !travel_) {}
            if (travel_ <= 0) btn(766, 498, 894, 526, L("TRAVEL", "VIAJAR"), A_ENTER); btn(766, 534, 894, 562, L("SQUAD", "ESQUADRAO"), A_CHAR); btn(766, 570, 894, 598, L("SAVE", "SALVAR"), A_OK, 77); btn(766, 606, 894, 634, "MENU", A_HOME);
            { char q[64]; const int hh = static_cast<int>(camp_.st.hours); std::snprintf(q, sizeof q, L("Day %d, %02d:%02d", "Dia %d, %02d:%02d"), hh / 24 + 1, hh % 24, static_cast<int>((camp_.st.hours - static_cast<float>(hh)) * 60)); text(830, 212, 17, q, kGreen, 1); if (travel_ <= 0) btn(766, 462, 894, 490, L("WAIT 6 H", "ESPERAR 6 H"), A_OK, 78); }
            text(440, 640, 16, std::string(L("Squad: ", "Esquadrao: ")) + [&]() { std::string s; for (const Actor& a : camp_.squad) s += (s.empty() ? "" : ", ") + a.title; return s; }(), kPaper, 1); return true;
        }
        case BRIEF: { pip(L("Mission briefing", "Instrucoes da missao")); text_block(box_, 362, 194, 840, 520, 18, kGreen, b); btn(520, 530, 710, 560, L("START MISSION", "COMECAR"), A_OK); return true; }
        case DEBRIEF: { pip(L("Debriefing", "Relatorio da missao")); text_block(box_, 362, 194, 840, 520, 18, kGreen, b); btn(520, 530, 710, 560, L("CONTINUE", "CONTINUAR"), A_OK); return true; }
        case TALK: case TEXTBOX: {
            const Art& bg = art("gui/back/speech.zar"); const float Y = gy1_ - 190; std::string key = cur_.unit >= 0 && W ? W->actors[static_cast<std::size_t>(cur_.unit)].key : ""; frame_box(112, Y, 912, Y + 182, 0.96f); (void)bg; U.rect(236, Y + 34, 850, Y + 140, 0.f, 0.02f, 0.f, 1); U.rect(124, Y + 10, 224, Y + 140, 0.f, 0.02f, 0.f, 1); if (!face(key, 124, Y + 10, 224, Y + 140)) if (panel == TEXTBOX) { if (!face("core_genbarnaky", 124, Y + 10, 224, Y + 140)) {} }
            text(240, Y + 6, 22, box_title_.empty() ? L("Message", "Mensagem") : box_title_, kGold); text_block(box_, 244, Y + 38, 846, Y + 138, 17, kGreen, b); btn(432, Y + 146, 592, Y + 176, L("CONTINUE", "CONTINUAR"), A_OK); return true;
        }
        case OVER: { U.rect(-3000, -3000, 4000, 4000, 0, 0, 0, 0.75f); const bool good = end_how_ == "World Map" || end_how_ == "Win Screen"; text(512, 190, 48, good ? L("MISSION COMPLETE", "MISSAO CUMPRIDA") : L("MISSION FAILED", "MISSAO FRACASSADA"), good ? 0x90E070 : 0xE04030, 1); text_block(box_, 292, 270, 732, 460, 19, kPaper, b); if (!good || !in_campaign_) btn(312, 490, 502, 536, L("TRY AGAIN", "TENTAR DE NOVO"), A_RETRY); btn(522, 490, 712, 536, in_campaign_ && !good ? L("WORLD MAP", "MAPA-MUNDI") : "MENU", in_campaign_ && !good ? A_WORLD : A_HOME); return true; }
        case PIP: {
            pip(L("Mission", "Missao")); if (!W || !W->dir) return true; float y = 200; text(362, y, 18, L("OBJECTIVES", "OBJETIVOS"), kGreen); y += 26;
            if (W->dir->objectives.empty()) { text(362, y, 17, L("None yet.", "Nenhum por enquanto."), kDim); y += 22; }
            for (const auto& o : W->dir->objectives) { std::vector<std::string> l; wrap((o.done ? "[X] " : "[  ] ") + W->dir->line(o.key), 480, 17, l); for (const std::string& s : l) { text(362, y, 17, s, o.done ? kDim : kGreen); y += 20; } y += 4; }
            // mapa da missao (imagem do proprio .mis) com os marcadores e onde o esquadrao esta
            const Zar& z = W->script.minimap; if (z.w > 0 && z.h > 0) { const std::string n = "@mini:" + opt_.mission; if (!art_.count(n)) { Art a; std::vector<std::uint8_t> q(static_cast<std::size_t>(z.w * z.h) * 4, 0); blend_zar(z, nullptr, q.data(), z.w, z.h, 0, 0); glGenTextures(1, &a.id); glBindTexture(GL_TEXTURE_2D, a.id); for (const GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, p, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, z.w, z.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, q.data()); a.w = z.w; a.h = z.h; art_[n] = a; }
                const Art& a = art_[n]; const float top = std::max(y + 6, 330.f), k = std::min(500.f / static_cast<float>(a.w), (522.f - top) / static_cast<float>(a.h)), w = static_cast<float>(a.w) * k, x0 = 615 - w / 2; draw_art(a, x0, top, x0 + w, top + static_cast<float>(a.h) * k); float vx, vy; U.to_virtual(mx_, my_, vx, vy); for (const MapMark& q : W->script.marks) { const float x = x0 + static_cast<float>(q.x) * k, yy = top + static_cast<float>(q.y) * k; U.rect(x - 4, yy - 4, x + 4, yy + 4, q.kind == 0 ? 1.f : 0.3f, q.kind == 0 ? 0.3f : 0.9f, 0.2f, 0.95f); if (std::hypot(vx - x, vy - yy) < 12) text(615, 524, 16, W->dir->line(q.key), 0xF0F090, 1); } }
            btn(780, 536, 880, 562, L("CLOSE", "FECHAR"), A_CLOSE); btn(362, 536, 520, 562, L("BRIEFING", "INSTRUCOES"), A_OK, 5); return true;
        }
        case CHAR: {
            const bool map = !W; std::vector<Actor*> v; if (map) for (Actor& a : camp_.squad) v.push_back(&a); else for (int i : W->squad) v.push_back(&W->actors[static_cast<std::size_t>(i)]); if (v.empty()) { panel = map ? WORLDMAP : NONE; return true; } if (!map) for (std::size_t i = 0; i < v.size(); ++i) if (v[i]->id == W->player) pick_ = static_cast<int>(i); pick_ = std::clamp(pick_, 0, static_cast<int>(v.size()) - 1); Actor& a = *v[static_cast<std::size_t>(pick_)];
            if (map) U.rect(-3000, -3000, 4000, 4000, 0, 0, 0, 1); frame_box(142, 90, 882, 640, 0.96f); text(160, 98, 26, a.title, kGold); char t[160]; std::snprintf(t, sizeof t, L("Level %d   XP %d   Next level: %d", "Nivel %d   XP %d   Proximo nivel: %d"), a.level, static_cast<int>(a.xp_total), std::max(0, xp_for(a.level + 1) - static_cast<int>(a.xp_total))); text(160, 130, 17, t, kPaper); static const char* n[7] = {"ST", "PE", "EN", "CH", "IN", "AG", "LK"}; float y = 164;
            for (int i = 0; i < 7; ++i) { text(170, y, 20, n[i], kGold); std::snprintf(t, sizeof t, "%02d", a.special[i]); text(206, y, 20, t, 0xFFFFFF); y += 27; } y += 8; const int ac = a.armour_class();
            const int lines[][1] = {{0}}; (void)lines; for (const auto& q : {std::pair<const char*, int>{L("Hit points", "Vida"), a.hp_max}, {"Action points", static_cast<int>(a.ap_max)}, {"Armor class", ac}, {L("Melee damage", "Dano corpo a corpo"), std::max(1, a.special[ST_] - 5)}, {L("Critical chance", "Chance de critico"), a.special[LK_]}, {"Sequence", a.special[PE_] * 2}, {L("Kills", "Mortes"), a.kills}}) { std::snprintf(t, sizeof t, "%s: %d", q.first, q.second); text(160, y, 17, t); y += 22; }
            std::snprintf(t, sizeof t, L("SKILLS      points: %d", "PERICIAS      pontos: %d"), a.points); text(400, 130, 19, t, a.points ? 0x90FF70 : kGold); for (int i = 0; i < SK_SHOWN; ++i) { const float yy = 158 + 24.f * static_cast<float>(i); std::snprintf(t, sizeof t, "%d%%", a.sk.v[i]); text(400, yy, 18, skill_title(i), a.sk.tag[i] ? 0xFFFFFF : 0xE8D9A0); text(620, yy, 18, t, a.sk.tag[i] ? 0xFFFFFF : 0xE8D9A0, 2); if (a.points > 0 && a.sk.v[i] < 200) btn(632, yy - 1, 662, yy + 21, "+", A_SKILL, i); }
            for (std::size_t i = 0; i < v.size(); ++i) btn(700, 130 + 40.f * static_cast<float>(i), 866, 130 + 40.f * static_cast<float>(i) + 34, v[i]->title, A_MEMBER, static_cast<int>(i), static_cast<int>(i) == pick_); btn(700, 590, 866, 628, L("CLOSE", "FECHAR"), map ? A_WORLD : A_CLOSE); return true;
        }
        case RECRUITS: {
            frame_box(142, 96, 882, 640, 0.96f); text(160, 104, 26, L("Recruits", "Recrutas"), kGold); text(160, 140, 18, L("Available (tap to add)", "Disponiveis (toque para levar)"), kPaper); text(540, 140, 18, L("Your squad (max 6, tap to leave)", "Seu esquadrao (6, toque para deixar)"), kPaper); auto row = [&](const Actor& a, float x, float y, int act_id, int i) { char t[160]; int best = 0; for (int k = 0; k < 6; ++k) if (a.sk.v[k] > a.sk.v[best]) best = k; std::snprintf(t, sizeof t, "%s  Lv %d  HP %d  %s %d%%", a.title.c_str(), a.level, a.hp_max, skill_title(best), a.sk.v[best]); btn(x, y, x + 340, y + 34, t, act_id, i); };
            const int n = 11; scroll_ = std::clamp(scroll_, 0, std::max(0, static_cast<int>(camp_.reserve.size()) - n)); for (int i = 0; i < n && i + scroll_ < static_cast<int>(camp_.reserve.size()); ++i) row(camp_.reserve[static_cast<std::size_t>(i + scroll_)], 160, 168 + 38.f * static_cast<float>(i), A_RECRUIT, i + scroll_); if (scroll_ > 0) btn(160, 592, 210, 624, "^", A_UP); if (scroll_ + n < static_cast<int>(camp_.reserve.size())) btn(216, 592, 266, 624, "v", A_DOWN);
            if (W) { float y = 168; for (std::size_t i = 0; i < W->squad.size(); ++i) { row(W->actors[static_cast<std::size_t>(W->squad[i])], 530, y, i ? A_DISMISS : A_NONE, static_cast<int>(i)); y += 38; } } btn(700, 592, 866, 628, L("DONE", "PRONTO"), A_CLOSE); return true;
        }
        case STOCK: {
            if (!W) return true; const Actor& P = W->actors[static_cast<std::size_t>(W->player)]; frame_box(142, 96, 882, 640, 0.96f); text(160, 104, 26, L("Quartermaster", "Intendente"), kGold); text(160, 140, 18, L("Stock (tap to take)", "Estoque (toque para pegar)"), kPaper); text(540, 140, 18, P.title + L(" (tap to return)", " (toque para devolver)"), kPaper);
            auto list = [&](const std::vector<Item>& v, float x, int& sc, int act_id, int up, int down) { const int n = 11; sc = std::clamp(sc, 0, std::max(0, static_cast<int>(v.size()) - n)); for (int i = 0; i < n && i + sc < static_cast<int>(v.size()); ++i) { const Item& it = v[static_cast<std::size_t>(i + sc)]; const float y = 168 + 38.f * static_cast<float>(i); btn(x, y, x + 340, y + 34, item_name(it), act_id, i + sc); } if (sc > 0) btn(x, 592, x + 50, 624, "^", up); if (sc + n < static_cast<int>(v.size())) btn(x + 56, 592, x + 106, 624, "v", down); };
            list(camp_.stock, 160, scroll_, A_BUY, A_UP, A_DOWN); list(P.inv, 530, scroll2_, A_GIVE, A_UP2, A_DOWN2); btn(700, 592, 866, 628, L("DONE", "PRONTO"), A_CLOSE); return true;
        }
        default: return false;
    }
}

bool Game::screen_act(int a, int arg) {
    if (orig() && orig_act(a, arg)) return true;
    World* W = world_.get();
    switch (a) {
        case A_PIP: panel = panel == PIP ? NONE : PIP; scroll_ = 0; return true;
        case A_CHAR: if (panel == CHAR) panel = W ? NONE : WORLDMAP; else { panel = CHAR; if (!W) pick_ = 0; } return true;
        case A_MEMBER: if (panel == CHAR && !W) pick_ = arg; else select_member(arg, add_key_ && panel == NONE); return true;
        case A_ALL: if (W && team_sel_.size() == W->squad.size()) team_sel_.assign(1, W->player); else select_all(); return true;
        case A_SENTRY: for_selected([&](int i) { W->set_sentry(i, arg); }); toast(arg == 0 ? L("Sentry: off", "Sentinela: desligada") : arg == 1 ? L("Sentry: return fire", "Sentinela: responde ao fogo") : L("Sentry: fire at will", "Sentinela: atira em quem vir")); return true;
        case A_SETSTANCE: for_selected([&](int i) { W->set_stance(i, static_cast<Stance>(arg)); }); return true;
        case A_ENDTURN: if (W) W->end_turn(); return true;
        case A_ENDCOMBAT: if (W) { bool foe = false; for (const Actor& x : W->actors) foe |= !x.dead && !x.off && x.hostile && x.foe >= 0 && seen_[static_cast<std::size_t>(x.id)] > W->time; if (foe) toast(L("Enemies are still in sight", "Ainda ha inimigos a vista")); else W->end_combat(); } return true;
        case A_TURNMODE: host_.turn_mode = (host_.turn_mode + 1) % 3; if (W) W->set_turn_mode(host_.turn_mode); if (host_.set_option) host_.set_option("TacticsTurns", host_.turn_mode); return true;
        case A_SKIP: if (!W || !in_campaign_) return true; if (!skip_ask_) { skip_ask_ = true; return true; } skip_ask_ = false; skip_mission(); return true;
        case A_LIGHT: host_.light_mode = (host_.light_mode + 1) % 3; if (host_.set_option) host_.set_option("TacticsLight", host_.light_mode); relight(); return true;
        case A_HUD: host_.classic_hud = !host_.classic_hud; if (host_.set_option) host_.set_option("TacticsHud", host_.classic_hud ? 1 : 0); return true;
        case A_OPTIONS: panel = OPTIONS; return true;
        case A_HOME: if (in_campaign_ && !world_ && panel == WORLDMAP) autosave(); show_home(); return true;
        case A_NEW: if (!camp_ok_) { toast(L("Campaign files not found", "Arquivos da campanha nao encontrados")); return true; } slot_mode_ = 0; panel = SLOTS; return true;
        case A_LOAD: slot_mode_ = 1; panel = SLOTS; return true;
        case A_SLOT: if (slot_mode_) load_campaign(arg); else { slot_for_new_ = arg; hero_ = 0; panel = CREATE; } return true;
        case A_HERO: { const int n = std::max(1, static_cast<int>(camp_.heroes.size())); hero_ = (hero_ + arg + n) % n; return true; }
        case A_TAKEHERO: new_campaign(hero_, slot_for_new_); return true;
        case A_PLACE: if (travel_ > 0) return true; if (pick_ == arg) go(camp_.places[static_cast<std::size_t>(arg)].name); pick_ = arg; return true;
        case A_ENTER: if (travel_ <= 0 && pick_ >= 0 && pick_ < static_cast<int>(camp_.places.size()) && !camp_.state(camp_.places[static_cast<std::size_t>(pick_)]).empty()) go(camp_.places[static_cast<std::size_t>(pick_)].name); return true;
        case A_OK:
            if (arg == 78) { camp_.st.hours += 6; toast(camp_.st.night() ? L("It is night", "E noite") : L("It is day", "E dia")); return true; }
            if (arg == 77) { autosave(); toast(L("Campaign saved", "Campanha salva")); return true; }
            if (arg == 5) { box_ = W && W->dir ? W->dir->line("MISSION_BRIEF") : ""; panel = box_.empty() ? PIP : BRIEF; scroll_ = 0; return true; }
            if (host_.voice) host_.voice(""); if (panel != BRIEF && W && W->dir) W->dir->close(cur_.id); panel = NONE; follow_ = true; return true;
        case A_RETRY: if (in_campaign_) { if (load_campaign(camp_.slot)) if (const Campaign::Place* p = [&]() -> const Campaign::Place* { for (const Campaign::Place& q : camp_.places) if (q.file == low(opt_.mission)) return &q; return nullptr; }()) { end_how_.clear(); go(p->name); } } else { end_how_.clear(); start(opt_.mission, opt_.arena_enemies, opt_.arena_kind); } return true;
        case A_WORLD: end_how_.clear(); if (world_ && in_campaign_) load_campaign(camp_.slot); panel = WORLDMAP; pick_ = 0; return true;
        case A_SKILL: { Actor* q = W ? &W->actors[static_cast<std::size_t>(W->player)] : pick_ < static_cast<int>(camp_.squad.size()) ? &camp_.squad[static_cast<std::size_t>(pick_)] : nullptr; if (q && q->points > 0) { --q->points; q->sk.extra[arg] += q->sk.tag[arg] ? 2 : 1; q->refresh(); } return true; }
        case A_RECRUIT: case A_DISMISS: {                          // troca de gente: guarda o esquadrao e reabre o bunker com o novo
            if (!W || !in_campaign_) return true; const int n = static_cast<int>(W->squad.size()); if (a == A_RECRUIT && n >= 6) { toast(L("The squad is full", "O esquadrao esta cheio")); return true; }
            if (a == A_RECRUIT) { if (arg >= static_cast<int>(camp_.reserve.size())) return true; Actor q = camp_.reserve[static_cast<std::size_t>(arg)]; camp_.reserve.erase(camp_.reserve.begin() + arg); const Actor& P = W->actors[static_cast<std::size_t>(W->player)]; V3 at = P.p; float y; for (int t = 0; t < 40; ++t) { const float g = static_cast<float>(t) * 0.8f, r = 3.5f + 0.3f * static_cast<float>(t); const V3 c{P.p.x + std::cos(g) * r, P.p.y + 1, P.p.z + std::sin(g) * r}; bool free_at = W->walkable(c, y); for (const Actor& z : W->actors) free_at &= z.dead || std::hypot(z.p.x - c.x, z.p.z - c.z) > 3; if (free_at) { at = {c.x, y, c.z}; break; } } W->enlist(q, at); select_all(); }
            else { const int i = W->squad[static_cast<std::size_t>(arg)]; Actor q = W->actors[static_cast<std::size_t>(i)]; q.spr = nullptr; q.seq = nullptr; q.path.clear(); q.hp = q.hp_max; camp_.reserve.push_back(q); W->discharge(i); select_all(); }
            seen_.resize(W->actors.size(), 0.f); return true;
        }
        case A_BUY: if (W && arg < static_cast<int>(camp_.stock.size())) { Actor& P = W->actors[static_cast<std::size_t>(W->player)]; const Item it = camp_.stock[static_cast<std::size_t>(arg)]; camp_.stock.erase(camp_.stock.begin() + arg); bool m = false; if (it.kind != Item::WEAPON && it.kind != Item::ARMOUR) for (Item& q : P.inv) if (q.ent == it.ent) { q.count += it.count; m = true; break; } if (!m) P.inv.push_back(it); } return true;
        case A_GIVE: if (W) { Actor& P = W->actors[static_cast<std::size_t>(W->player)]; if (arg < static_cast<int>(P.inv.size()) && arg != P.hand && arg != P.armour) { camp_.stock.push_back(P.inv[static_cast<std::size_t>(arg)]); P.inv.erase(P.inv.begin() + arg); for (int* q : {&P.hand, &P.armour}) if (*q > arg) --*q; } else toast(L("Unequip it first", "Tire do uso primeiro")); } return true;
        case A_CLOSE: if (panel == OPTIONS || panel == HELP) { panel = W ? PAUSE : HOME; return true; } if (panel == SCENES && !W) { panel = HOME; return true; } return false;
        case A_EXIT: if (W && in_campaign_ && opt_.mission.find("bunker") == std::string::npos) toast(L("Mission progress is not saved", "O progresso da missao nao e salvo")); if (W) { show_home(); return true; } return false;
        default: return false;
    }
}
bool Game::screen_key(int k) {
    if (orig() && orig_key(k)) return true;
    const bool enter = k == 0x0D || k == 0x20;
    if (panel == TALK || panel == TEXTBOX || panel == DEBRIEF || panel == BRIEF) { if (enter || k == 0x1B || k == 'E') screen_act(A_OK, 0); else if (k == 0x26) --scroll_; else if (k == 0x28) ++scroll_; scroll_ = std::max(0, scroll_); return true; }
    if (panel == HOME) { if (k == 0x1B) exit_ = true; return true; }
    if (panel == CREATE) { if (k == 0x25) screen_act(A_HERO, -1); else if (k == 0x27) screen_act(A_HERO, 1); else if (enter) screen_act(A_TAKEHERO, 0); else if (k == 0x1B) panel = SLOTS; return true; }
    if (panel == SLOTS) { if (k == 0x1B) panel = HOME; return true; }
    if (panel == WORLDMAP) { if (enter) screen_act(A_ENTER, 0); else if (k == 0x1B) screen_act(A_HOME, 0); return true; }
    if (panel == OVER) { if (enter) screen_act(A_RETRY, 0); else if (k == 0x1B) screen_act(in_campaign_ ? A_WORLD : A_HOME, 0); return true; }
    if (panel == CHAR && !world_) { if (k == 0x1B) panel = WORLDMAP; return true; }
    if (!world_) return false;
    if (panel == NONE || panel == CHAR || panel == BAG) { if (k >= '1' && k <= '6') { select_member(k - '1', add_key_); return true; } if (k >= 0x70 && k <= 0x75) { select_member(k - 0x70, add_key_); return true; } }
    if (k == 'K') { screen_act(A_CHAR, 0); return true; }
    if (panel != NONE) return false;
    World& W = *world_;
    switch (k) {
        case 0x09: { const int n = static_cast<int>(W.squad.size()); if (n < 2) return true; int p = static_cast<int>(std::find(W.squad.begin(), W.squad.end(), W.player) - W.squad.begin()); for (int t = 0; t < n; ++t) { p = (p + 1) % n; if (!W.actors[static_cast<std::size_t>(W.squad[static_cast<std::size_t>(p)])].dead) { select_member(p, false); break; } } return true; }      // Tab: proximo do esquadrao
        case '0': case 0x7B: screen_act(A_ALL, 0); return true;
        case 0xBC: screen_act(A_SENTRY, 0); return true; case 0xBE: screen_act(A_SENTRY, 1); return true; case 0xBF: case 0xC1: screen_act(A_SENTRY, 2); return true;      // , . / como no original
        case 0x0D: if (W.tb.on) W.end_turn(); else if (W.tb.mode) W.start_combat(); else toast(L("Turn based combat is off (Options)", "Combate por turnos desligado (Opcoes)")); return true;
        case 0x20: if (W.tb.on && W.tb.mode == 2) { const auto i = std::find(W.squad.begin(), W.squad.end(), W.player); std::size_t p = static_cast<std::size_t>(i - W.squad.begin()); for (std::size_t n = 0; n < W.squad.size(); ++n) { p = (p + 1) % W.squad.size(); if (!W.actors[static_cast<std::size_t>(W.squad[p])].dead) { W.select(W.squad[p]); follow_ = true; break; } } return true; } return false;
        default: return false;
    }
}

}  // namespace ft
