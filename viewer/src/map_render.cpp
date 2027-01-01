#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <GL/gl.h>
#ifdef F3VB_GFX
#include "gfx/gfx.h"                // v23.1: tipo do desenho (o ceu nao recebe a luz de verdade)
#endif

#include "map_render.h"

#include <algorithm>
#include <cmath>

#include "f3tex.h"
#include "texcomp.h"
#include "texcache.h"
#include <chrono>
#include <cstdlib>

#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_TEXTURE1
#define GL_TEXTURE1 0x84C1
#endif
#ifndef GL_COMBINE
#define GL_COMBINE 0x8570
#define GL_COMBINE_RGB 0x8571
#define GL_COMBINE_ALPHA 0x8572
#define GL_SOURCE0_RGB 0x8580
#define GL_SOURCE1_RGB 0x8581
#define GL_SOURCE0_ALPHA 0x8588
#define GL_SOURCE1_ALPHA 0x8589
#define GL_OPERAND0_RGB 0x8590
#define GL_OPERAND1_RGB 0x8591
#define GL_OPERAND0_ALPHA 0x8598
#define GL_OPERAND1_ALPHA 0x8599
#define GL_RGB_SCALE 0x8573
#define GL_PREVIOUS 0x8578
#define GL_PRIMARY_COLOR 0x8577
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_LINEAR_MIPMAP_LINEAR
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#endif

namespace f3v {

namespace {

#ifdef F3VB_GFX
typedef void (*PFN_ActiveTex)(GLenum);      // v23.1: frente grafica: funcoes comuns
#else
typedef void(APIENTRY* PFN_ActiveTex)(GLenum);
#endif
PFN_ActiveTex p_active = nullptr, p_client_active = nullptr;
bool g_mtex_tried = false;

void unit(int u) { if (p_active) { p_active(u ? GL_TEXTURE1 : GL_TEXTURE0); p_client_active(u ? GL_TEXTURE1 : GL_TEXTURE0); } }

float g_aniso = 1.f;
int g_tex_mode = 0;                       // v23.3: 0 ligado (PC: BCn, Android: ASTC), 1 desligado (RGBA8)
TexCompressionStats g_tex_stats;

// v23.3: o formato desta textura na placa (texcomp.h):
//   - Android (OpenGL ES 3.2 ou Vulkan): ASTC 4x4, que todas as GPUs Android tem; BCn quase nenhuma tem.
//   - PC (Windows: OpenGL 4.6 / Vulkan / Direct3D 12; Linux: OpenGL 4.6 / OpenGL ES / Vulkan): BC1 (opaca) ou BC3 (com alfa).
//     ASTC NAO e usado no PC (o Direct3D 12 nem tem; no Windows/Linux as placas de PC nao tem ASTC na pratica).
//   - Sem o formato na placa: RGBA8 como antes. TextureCompression=off tambem.
// (F3VB_TEST_ASTC=1: o autoteste no Linux exercita o caminho do Android: Vulkan + ASTC no SwiftShader)
TexCodec pick_codec(const Image& img) {
#ifdef F3VB_GFX
    if (g_tex_mode == 1 || img.w < 4 || img.h < 4) return TexCodec::RGBA8;
    const bool alpha = image_has_alpha(img);
#if defined(__ANDROID__)
    (void)alpha;
    return gfx::supports_texture_format(gfx::TF_ASTC4x4) ? TexCodec::ASTC4x4 : TexCodec::RGBA8;
#else
    // v23.6: F3VB_TEST_ASTC=1 = a regra do Android no PC (ASTC 4x4 sempre; RGBA8 so se a placa nao tiver ASTC). No v23.3 dependia
    // do OpenGL ES, que saiu: o autoteste agora roda em Vulkan no SwiftShader (o lavapipe nao tem ASTC; o SwiftShader tem).
    static const bool test_astc = std::getenv("F3VB_TEST_ASTC") != nullptr;
    if (test_astc) return gfx::supports_texture_format(gfx::TF_ASTC4x4) ? TexCodec::ASTC4x4 : TexCodec::RGBA8;
    const bool bc_ok = gfx::supports_texture_format(alpha ? gfx::TF_BC3 : gfx::TF_BC1) && img.w % 4 == 0 && img.h % 4 == 0;   // (o D3D12 exige multiplo de 4)
    return bc_ok ? (alpha ? TexCodec::BC3 : TexCodec::BC1) : TexCodec::RGBA8;
#endif
#else
    (void)img;
    return TexCodec::RGBA8;
#endif
}

unsigned upload(const Image& img, bool clamp) {
    const TexCodec codec = pick_codec(img);
    // v24.1: os blocos prontos do disco (texcache.h); so quando faltam e que os mipmaps e a compressao sao feitos
    std::vector<TexLevel> ready; std::vector<Image> mips; const auto t0 = std::chrono::steady_clock::now();
    if (codec != TexCodec::RGBA8 && img.w && img.h) {
        const std::uint64_t key = texcache_key(img, static_cast<int>(codec));
        if (!texcache_get(key, static_cast<int>(codec), ready)) {
            mips = build_mips(img);
            for (const Image& m : mips) { TexLevel l; l.w = static_cast<int>(m.w); l.h = static_cast<int>(m.h); encode_texture(codec, m, l.data); ready.push_back(std::move(l)); }
            texcache_put(key, static_cast<int>(codec), ready);
        }
    } else mips = build_mips(img);
    if (mips.empty() && ready.empty()) return 0;
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (g_aniso > 1.f) glTexParameterf(GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, g_aniso);
    std::size_t raw = 0, sent = 0;
#ifdef F3VB_GFX
    if (codec != TexCodec::RGBA8) {
        const int fmt = codec == TexCodec::BC1 ? gfx::TF_BC1 : codec == TexCodec::BC3 ? gfx::TF_BC3 : gfx::TF_ASTC4x4;
        for (std::size_t l = 0; l < ready.size(); ++l) {
            gfx::tex_image_compressed(static_cast<int>(l), ready[l].w, ready[l].h, fmt, ready[l].data.data(), ready[l].data.size());
            sent += ready[l].data.size(); raw += static_cast<std::size_t>(ready[l].w) * static_cast<std::size_t>(ready[l].h) * 4;
        }
        g_tex_stats.encode_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        ++g_tex_stats.count[static_cast<int>(codec)];
        g_tex_stats.raw_bytes += raw; g_tex_stats.gpu_bytes += sent;
        return id;
    }
#endif
    for (const Image& m : mips) raw += m.rgba.size();
    for (std::size_t l = 0; l < mips.size(); ++l)
        glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(l), GL_RGBA, static_cast<GLsizei>(mips[l].w), static_cast<GLsizei>(mips[l].h), 0, GL_RGBA, GL_UNSIGNED_BYTE, mips[l].rgba.data());
    ++g_tex_stats.count[0];
    g_tex_stats.raw_bytes += raw; g_tex_stats.gpu_bytes += raw;
    return id;
}

// unidade ativa: COMBINE com fonte0 = a, fonte1 = b, modulando, com escala
void combine_modulate(GLenum src0, GLenum src1, int scale) {
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, static_cast<GLint>(src0));
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, static_cast<GLint>(src1));
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, static_cast<GLint>(src0));
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_ALPHA, static_cast<GLint>(src1));
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_ALPHA, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_RGB_SCALE, scale);
}

}  // namespace

unsigned gl_upload_texture(const Image& img, bool clamp, float aniso) { g_aniso = aniso; return upload(img, clamp); }
void set_texture_compression(int mode) { g_tex_mode = mode == 1 ? 1 : 0; }
const TexCompressionStats& texture_compression_stats() { return g_tex_stats; }
TexCodec texture_codec_for(const Image& img) { return pick_codec(img); }
void gl_single_texture_unit() {
    if (p_active) { unit(1); glDisable(GL_TEXTURE_2D); glDisableClientState(GL_TEXTURE_COORD_ARRAY); unit(0); }
}

bool gl_init_multitexture() {
    if (!g_mtex_tried) {
        g_mtex_tried = true;
#ifdef F3VB_GFX
        p_active = &fx_glActiveTexture;
        p_client_active = &fx_glClientActiveTexture;
#else
        p_active = reinterpret_cast<PFN_ActiveTex>(reinterpret_cast<void*>(wglGetProcAddress("glActiveTexture")));
        p_client_active = reinterpret_cast<PFN_ActiveTex>(reinterpret_cast<void*>(wglGetProcAddress("glClientActiveTexture")));
#endif
        if (!p_active || !p_client_active) p_active = p_client_active = nullptr;
    }
    return p_active != nullptr;
}

unsigned MapRenderer::get_texture(const std::string& name, bool clamp) {
    std::string key;
    for (char c : name) key.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
    const auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    std::string file;
    for (char c : name) file.push_back((c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' || c == '|' || c == '?' || c == '*') ? '_' : c);
    Image img;
    std::string err;
    unsigned id = 0;
    g_aniso = aniso_;
    if (tex_loader_) { if (tex_loader_(name, img)) id = upload(img, clamp); }
    else if (!tex_dir_.empty() && load_f3tex_file(tex_dir_ + "\\" + file + ".f3tex", img, err)) id = upload(img, clamp);
    cache_[key] = id;
    return id;
}

bool MapRenderer::load(const std::string& path, const std::string& tex_dir, Log* log, std::string& err) {
    release();
    if (!load_f3map_file(path, map_, err)) return false;
    path_ = path;
    tex_dir_ = tex_dir;
    tex_loader_ = nullptr;
    return finish_load(log);
}

bool MapRenderer::load_data(MapData&& data, TexLoader tex, Log* log, std::string& err) {
    release();
    hidden_buildings.clear(); building_alpha.clear();   // v23.1: mapa novo, telhados todos visiveis
    (void)err;
    map_ = std::move(data);
    path_ = "demo:" + map_.name;
    tex_dir_.clear();
    tex_loader_ = std::move(tex);
    return finish_load(log);
}

bool MapRenderer::finish_load(Log* log) {
    mtex_ = gl_init_multitexture();
    const Image white{1, 1, {255, 255, 255, 255}};
    white_ = upload(white, false);
    found_ = missing_ = 0;
    std::string miss;
    for (const std::string& n : map_.tga_names) { const unsigned id = get_texture(n, false); diffuse_.push_back(id); if (id) ++found_; else { ++missing_; if (missing_ <= 6) miss += " " + n; } }
    for (const std::string& n : map_.ctx_names) { const unsigned id = get_texture(n, true); lightmap_.push_back(id); if (id) ++found_; else { ++missing_; if (missing_ <= 6) miss += " " + n + "(lm)"; } }
    // v23.1: o nivel de luz do original (para a luz de verdade chegar ao mesmo brilho): media do lightmap x2 (como o jogo aplica) no ponto
    // de cada triangulo, pesada pela area; so os triangulos que tem lightmap (o espaco vazio do atlas nao conta)
    light_level_ = 0.f;
    if (tex_loader_ && !map_.ctx_names.empty()) {
        std::vector<Image> lm(map_.ctx_names.size());
        std::vector<char> ok(map_.ctx_names.size(), 0);
        for (std::size_t i = 0; i < lm.size(); ++i) ok[i] = tex_loader_(map_.ctx_names[i], lm[i]) && lm[i].w > 0 && lm[i].h > 0 && lm[i].rgba.size() >= static_cast<std::size_t>(lm[i].w) * static_cast<std::size_t>(lm[i].h) * 4;
        double sum = 0, area = 0;
        for (const MapTriList& tl : map_.tris) {
            if (tl.page < 1 || tl.page > lm.size() || !ok[tl.page - 1]) continue;
            const MapBlock& b = map_.blocks[tl.block];
            if (b.lmuv.empty()) continue;
            const Image& im = lm[tl.page - 1];
            for (std::size_t t = 0; t + 2 < tl.idx.size(); t += 3) {
                const std::uint32_t i0 = tl.idx[t], i1 = tl.idx[t + 1], i2 = tl.idx[t + 2];
                const float* p0 = &b.xyz[i0 * 3]; const float* p1 = &b.xyz[i1 * 3]; const float* p2 = &b.xyz[i2 * 3];
                const float ax = p1[0] - p0[0], ay = p1[1] - p0[1], az = p1[2] - p0[2], bx = p2[0] - p0[0], by = p2[1] - p0[1], bz = p2[2] - p0[2];
                const float cx = ay * bz - az * by, cy = az * bx - ax * bz, cz = ax * by - ay * bx;
                const double a = 0.5 * std::sqrt(static_cast<double>(cx) * cx + static_cast<double>(cy) * cy + static_cast<double>(cz) * cz);
                if (a <= 0) continue;
                const float u = (b.lmuv[i0 * 2] + b.lmuv[i1 * 2] + b.lmuv[i2 * 2]) / 3.f, v = (b.lmuv[i0 * 2 + 1] + b.lmuv[i1 * 2 + 1] + b.lmuv[i2 * 2 + 1]) / 3.f;
                const int iw = static_cast<int>(im.w), ih = static_cast<int>(im.h);
                const int x = std::clamp(static_cast<int>((u - std::floor(u)) * static_cast<float>(iw)), 0, iw - 1);
                const int y = std::clamp(static_cast<int>((v - std::floor(v)) * static_cast<float>(ih)), 0, ih - 1);
                const std::uint8_t* px = &im.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(im.w) + static_cast<std::size_t>(x)) * 4];
                const double lum = (0.2126 * px[0] + 0.7152 * px[1] + 0.0722 * px[2]) / 255.0;
                sum += a * lum * 2.0;
                area += a;
            }
        }
        if (area > 0) light_level_ = static_cast<float>(sum / area);
    }
    // v24: um lote do original junta todos os triangulos do mapa com a mesma textura, mesmo longe uns dos outros: a caixa dele cobre o mapa
    // inteiro e nunca sairia da camera. Aqui os lotes grandes sao divididos numa grade de 64 unidades (a ordem dos triangulos fica).
    if (cull) {
        std::vector<MapTriList> out; out.reserve(map_.tris.size() * 2);
        for (MapTriList& tl : map_.tris) {
            const MapMaterial* mat = tl.material < map_.materials.size() ? &map_.materials[tl.material] : nullptr;
            const bool keep = tl.block >= map_.blocks.size() || tl.idx.size() < 3 * 64 || (mat && mat->blend == "ALPHABLEND");   // misturados: a ordem entre triangulos importa
            if (keep) { out.push_back(std::move(tl)); continue; }
            const MapBlock& b = map_.blocks[tl.block]; std::map<std::pair<int, int>, std::vector<std::uint32_t>> g;
            {   // a parede de ceu do menu (plana e enorme, ver sky_tl_) fica inteira: e reconhecida pelo tamanho
                float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}; for (std::uint32_t i : tl.idx) for (std::size_t c = 0; c < 3; ++c) { lo[c] = std::min(lo[c], b.xyz[i * 3 + c]); hi[c] = std::max(hi[c], b.xyz[i * 3 + c]); }
                if (std::min(hi[0] - lo[0], hi[2] - lo[2]) < 1.f) { out.push_back(std::move(tl)); continue; }
            }
            for (std::size_t t = 0; t + 2 < tl.idx.size(); t += 3) {
                float x = 0, z = 0; for (int c = 0; c < 3; ++c) { x += b.xyz[tl.idx[t + static_cast<std::size_t>(c)] * 3]; z += b.xyz[tl.idx[t + static_cast<std::size_t>(c)] * 3 + 2]; }
                auto& v = g[{static_cast<int>(std::floor(x / 192.f)), static_cast<int>(std::floor(z / 192.f))}]; v.insert(v.end(), {tl.idx[t], tl.idx[t + 1], tl.idx[t + 2]});
            }
            if (g.size() < 2) { out.push_back(std::move(tl)); continue; }
            for (auto& [k, v] : g) { MapTriList n = tl; n.idx = std::move(v); out.push_back(std::move(n)); }
        }
        map_.tris = std::move(out);
    }
    sky_tl_.assign(map_.tris.size(), 0); tl_box_.assign(map_.tris.size(), Box{{-1e9f, -1e9f, -1e9f}, {1e9f, 1e9f, 1e9f}});
    for (std::size_t k = 0; k < map_.tris.size(); ++k) {                  // parede de ceu: plana e enorme
        const MapTriList& tl = map_.tris[k];
        if (tl.block >= map_.blocks.size() || tl.idx.empty()) continue;
        const MapBlock& b = map_.blocks[tl.block];
        float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
        for (std::uint32_t i : tl.idx)
            for (int c = 0; c < 3; ++c) { const float v = b.xyz[static_cast<std::size_t>(i) * 3 + static_cast<std::size_t>(c)]; mn[c] = std::min(mn[c], v); mx[c] = std::max(mx[c], v); }
        for (int c = 0; c < 3; ++c) { tl_box_[k].mn[c] = mn[c] - 0.05f; tl_box_[k].mx[c] = mx[c] + 0.05f; }   // v24
        const float ex = mx[0] - mn[0], ey = mx[1] - mn[1], ez = mx[2] - mn[2];
        const bool flat = std::min(ex, ez) < 1.f, huge = std::max(ex, ez) > 120.f && ey > 30.f;
        sky_tl_[k] = flat && huge && tl.tex != 0 ? 1 : 0;
    }
    loaded_ = true;
#ifdef F3VB_GFX
    // v22.3/v23.1: os vertices e indices do mapa nao mudam depois de carregar: vao para buffers da placa uma vez (gl1_on_gles)
    for (const MapBlock& b : map_.blocks) {
        f1_static_array(b.xyz.data(), b.xyz.size() * sizeof(float)); f1_static_array(b.rgba.data(), b.rgba.size());
        f1_static_array(b.uv.data(), b.uv.size() * sizeof(float)); f1_static_array(b.lmuv.data(), b.lmuv.size() * sizeof(float));
        if (b.nrm.size() == b.xyz.size()) f1_static_array(b.nrm.data(), b.nrm.size() * sizeof(float));   // v23.1: normais (luz de verdade)
    }
    for (const MapTriList& tl : map_.tris) f1_static_array(tl.idx.data(), tl.idx.size() * sizeof(std::uint32_t));
#endif
    if (log) { float bmn[3], bmx[3]; if (bounds(bmn, bmx)) log->linef("mapa '%s': caixa (%.1f, %.1f, %.1f) a (%.1f, %.1f, %.1f) | 1o vertice (%.2f, %.2f, %.2f)", map_.name.c_str(), bmn[0], bmn[1], bmn[2], bmx[0], bmx[1], bmx[2],
                                               map_.blocks.empty() || map_.blocks[0].xyz.size() < 3 ? 0.f : map_.blocks[0].xyz[0], map_.blocks.empty() || map_.blocks[0].xyz.size() < 3 ? 0.f : map_.blocks[0].xyz[1], map_.blocks.empty() || map_.blocks[0].xyz.size() < 3 ? 0.f : map_.blocks[0].xyz[2]); }
    if (log) {
        log->linef("mapa '%s': %zu blocos, %zu triangulos, %zu listas, %zu entidades | texturas %zu ok, %zu faltando%s | multitextura %s | UVs %s",
                   map_.name.c_str(), map_.blocks.size(), map_.triangle_count(), map_.tris.size(), map_.entities.size(), found_, missing_, miss.c_str(),
                   mtex_ ? "sim" : "nao", (!map_.blocks.empty() && !map_.blocks[0].uv.empty()) ? "sim (.f3map v3)" : "NAO (reconverta)");
        if (!tex_loader_) {
            std::size_t no_state = 0;
            for (const MapTriList& tl : map_.tris) if (tl.material == 0 && tl.page == 0 && tl.tex == 0) no_state += tl.idx.size() / 3;
            if (no_state) log->linef("aviso: %zu triangulos com material 0 sem pagina/textura (normal em alguns mapas de teste; em Mainmenu/Junktown indica .f3map de antes do v19)", no_state);
        }
    }
    return true;
}

void MapRenderer::release() {
#ifdef F3VB_GFX
    for (const MapBlock& b : map_.blocks) { f1_forget_static(b.xyz.data()); f1_forget_static(b.rgba.data()); f1_forget_static(b.uv.data()); f1_forget_static(b.lmuv.data()); f1_forget_static(b.nrm.data()); }
    for (const MapTriList& tl : map_.tris) f1_forget_static(tl.idx.data());
#endif
    for (auto& kv : cache_) if (kv.second) { GLuint id = kv.second; glDeleteTextures(1, &id); }
    if (white_) { GLuint id = white_; glDeleteTextures(1, &id); }
    cache_.clear(); diffuse_.clear(); lightmap_.clear();
    white_ = 0;
    loaded_ = false;
    map_ = MapData();
}

float MapRenderer::mean_ndl(const float l[3]) const {
    double s = 0, area = 0;
    for (const MapTriList& tl : map_.tris) {
        const MapBlock& b = map_.blocks[tl.block];
        for (std::size_t t = 0; t + 2 < tl.idx.size(); t += 3) {
            const float* p0 = &b.xyz[tl.idx[t] * 3]; const float* p1 = &b.xyz[tl.idx[t + 1] * 3]; const float* p2 = &b.xyz[tl.idx[t + 2] * 3];
            const float ax = p1[0] - p0[0], ay = p1[1] - p0[1], az = p1[2] - p0[2], bx = p2[0] - p0[0], by = p2[1] - p0[1], bz = p2[2] - p0[2];
            const double cx = ay * bz - az * by, cy = az * bx - ax * bz, cz = ax * by - ay * bx;
            const double len = std::sqrt(cx * cx + cy * cy + cz * cz);
            if (len <= 0) continue;
            // os triangulos podem estar nos dois sentidos: vale o lado que olha para a luz (o shader faz o mesmo com a camera)
            s += 0.5 * std::fabs(cx * l[0] + cy * l[1] + cz * l[2]);
            area += 0.5 * len;
        }
    }
    return area > 0 ? static_cast<float>(s / area) : 0.5f;
}

bool MapRenderer::bounds(float mn[3], float mx[3]) const {
    bool any = false;
    for (int k = 0; k < 3; ++k) { mn[k] = 1e30f; mx[k] = -1e30f; }
    for (const MapBlock& b : map_.blocks)
        for (std::size_t i = 0; i + 2 < b.xyz.size(); i += 3) {
            any = true;
            for (int k = 0; k < 3; ++k) { mn[k] = std::min(mn[k], b.xyz[i + k]); mx[k] = std::max(mx[k], b.xyz[i + k]); }
        }
    return any;
}

void MapRenderer::draw_geometry_only(bool blended) const {
    if (!loaded_ || map_.tris.empty()) return;
    glEnableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY); glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    std::size_t k = static_cast<std::size_t>(-1);
    for (const MapTriList& tl : map_.tris) {
        ++k;
        const MapMaterial* mat = tl.material < map_.materials.size() ? &map_.materials[tl.material] : nullptr;
        if ((mat && mat->blend == "ALPHABLEND") != blended) continue;      // v23.3: blended = so os translucidos (ceu/neblina da borda)
#ifdef F3VB_GFX
        if (cull && k < tl_box_.size() && !(gfx::box_visible(tl_box_[k].mn, tl_box_[k].mx) & 1)) continue;   // v24
#endif
        if (tl.building >= 0 && hidden_buildings.count(tl.building)) continue;
        if (tl.building >= 0) { auto f = building_alpha.find(tl.building); if (f != building_alpha.end() && f->second < 0.5f) continue; }
        const MapBlock& b = map_.blocks[tl.block];
        glVertexPointer(3, GL_FLOAT, 0, b.xyz.data());
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(tl.idx.size()), GL_UNSIGNED_INT, tl.idx.data());
    }
}

void MapRenderer::draw(bool lightmaps, bool wire) const {
    if (!loaded_ || map_.tris.empty() || map_.blocks.empty() || map_.blocks[0].uv.empty()) return;
    const bool lm = lightmaps && mtex_;
    glPolygonMode(GL_FRONT_AND_BACK, wire ? GL_LINE : GL_FILL);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    drawn_ = 0;
    for (int pass = 0; pass < 2; ++pass) {
        std::size_t k = static_cast<std::size_t>(-1);
        if (pass == 1) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE); }
        for (const MapTriList& tl : map_.tris) {
            ++k;
            if (tl.building >= 0 && hidden_buildings.count(tl.building)) continue;   // v22.3: telhado do predio onde o jogador esta
            const MapMaterial* mat = tl.material < map_.materials.size() ? &map_.materials[tl.material] : nullptr;
            float fade = 1.f;                                                       // v23.1: telhado esmaecendo vai para a passada transparente
            if (tl.building >= 0) { auto f = building_alpha.find(tl.building); if (f != building_alpha.end()) fade = f->second; }
            const bool blended = (mat && mat->blend == "ALPHABLEND") || fade < 0.999f;
            if (blended != (pass == 1)) continue;
#ifdef F3VB_GFX
            if (cull && k < tl_box_.size() && !(k < sky_tl_.size() && sky_tl_[k])) {     // v24: fora da camera (e da sombra que aparece) nao desenha
                const int vis = gfx::box_visible(tl_box_[k].mn, tl_box_[k].mx);
                if (!(vis & 1) && !((vis & 2) && !blended)) continue;
                gfx::set_shadow_only(!(vis & 1));
            } else gfx::set_shadow_only(false);
#endif
            ++drawn_;
            const MapBlock& b = map_.blocks[tl.block];
            if (b.uv.empty()) continue;
            const bool cutout = mat && mat->name.find("IMAGE_ALPHA") != std::string::npos;
            const unsigned dtex = tl.tex >= 1 && tl.tex <= diffuse_.size() ? diffuse_[tl.tex - 1] : 0;
            const unsigned ltex = lm && tl.page >= 1 && tl.page <= lightmap_.size() ? lightmap_[tl.page - 1] : 0;
            glVertexPointer(3, GL_FLOAT, 0, b.xyz.data());
            if (fade < 0.999f) {
                fade_rgba_.assign(b.rgba.begin(), b.rgba.end());
                for (std::uint32_t i : tl.idx) { std::uint8_t& a = fade_rgba_[static_cast<std::size_t>(i) * 4 + 3]; a = static_cast<std::uint8_t>(a * fade); }
                glColorPointer(4, GL_UNSIGNED_BYTE, 0, fade_rgba_.data());
            } else glColorPointer(4, GL_UNSIGNED_BYTE, 0, b.rgba.data());
            if (b.nrm.size() == b.xyz.size()) { glEnableClientState(GL_NORMAL_ARRAY); glNormalPointer(GL_FLOAT, 0, b.nrm.data()); }   // v23.1
            else glDisableClientState(GL_NORMAL_ARRAY);
            unit(0);
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, dtex ? dtex : white_);
            // v20: o "x2" so vale para os materiais com _2X no nome (BASE_2X, BASE_LM_2X, SK_BASE_LM_2X); NO_TEXTURE* usa a cor do
            // vertice como esta (medido no menu: as alavancas dos trilhos saiam 1,8x mais claras que no original)
            combine_modulate(0x1702 /* GL_TEXTURE */, GL_PRIMARY_COLOR, (mat && mat->name.find("_2X") == std::string::npos) ? 1 : 2);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            const bool sky = k < sky_tl_.size() && sky_tl_[k] && (sky_u_per_s != 0 || sky_v_per_s != 0);
            if (sky) {
                // v21: as nuvens andam mudando as UVs NA CPU (so os vertices da parede de ceu). O v20 usava a matriz de textura do OpenGL,
                // e na placa NVIDIA do autor ela "vazava" para os personagens (texturas deslocadas: mais escuros e "envelhecidos").
                const float du = std::fmod(sky_time * sky_u_per_s, 1.f), dv = std::fmod(sky_time * sky_v_per_s, 1.f);
                sky_uv_.assign(b.uv.begin(), b.uv.end());
                for (std::uint32_t i : tl.idx) { sky_uv_[static_cast<std::size_t>(i) * 2] = b.uv[static_cast<std::size_t>(i) * 2] + du; sky_uv_[static_cast<std::size_t>(i) * 2 + 1] = b.uv[static_cast<std::size_t>(i) * 2 + 1] + dv; }
                glTexCoordPointer(2, GL_FLOAT, 0, sky_uv_.data());
            } else glTexCoordPointer(2, GL_FLOAT, 0, b.uv.data());
#ifdef F3VB_GFX
            gfx::set_draw_kind(sky ? gfx::KIND_EFFECT : gfx::KIND_WORLD);    // v23.1: a parede do ceu fica como esta (sem sol nem sombra)
#endif
            if (mtex_) {
                unit(1);
                if (ltex && !b.lmuv.empty()) {
                    glEnable(GL_TEXTURE_2D);
                    glBindTexture(GL_TEXTURE_2D, ltex);
                    combine_modulate(GL_PREVIOUS, 0x1702, 2);
                    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
                    glTexCoordPointer(2, GL_FLOAT, 0, b.lmuv.data());
                } else { glDisable(GL_TEXTURE_2D); glDisableClientState(GL_TEXTURE_COORD_ARRAY); }
                unit(0);
            }
            if (cutout) { glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f); } else glDisable(GL_ALPHA_TEST);
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(tl.idx.size()), GL_UNSIGNED_INT, tl.idx.data());
        }
    }
#ifdef F3VB_GFX
    gfx::set_shadow_only(false);
#endif
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    if (mtex_) { unit(1); glTexEnvi(GL_TEXTURE_ENV, GL_RGB_SCALE, 1); glDisable(GL_TEXTURE_2D); glDisableClientState(GL_TEXTURE_COORD_ARRAY); }
    unit(0);
    glTexEnvi(GL_TEXTURE_ENV, GL_RGB_SCALE, 1);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_TEXTURE_2D);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

void MapRenderer::draw_entity_markers(int selected) const {
    if (!loaded_) return;
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glLineWidth(2.f);
    glBegin(GL_LINES);
    for (std::size_t i = 0; i < map_.entities.size(); ++i) {
        const MapEntity& e = map_.entities[i];
        const bool crit = e.kind.find("CRT") != std::string::npos || e.kind.find("Crit") != std::string::npos || e.prototype.find(".CRT") != std::string::npos ||
                          e.prototype.find(".crt") != std::string::npos;
        if (static_cast<int>(i) == selected) glColor3f(1.f, 1.f, 1.f);
        else if (crit) glColor3f(0.95f, 0.35f, 0.25f);
        else glColor3f(0.95f, 0.85f, 0.3f);
        const float h = crit ? 1.8f : 0.8f;
        glVertex3f(e.pos[0], e.pos[1], e.pos[2]);
        glVertex3f(e.pos[0], e.pos[1] + h, e.pos[2]);
    }
    glEnd();
    glLineWidth(1.f);
}

}  // namespace f3v
