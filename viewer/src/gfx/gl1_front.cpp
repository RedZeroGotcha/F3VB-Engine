// v23.1: a FRENTE grafica - o OpenGL de funcao fixa do jogo (gfx/include/GL/gl.h) gravado num quadro (gfx_internal.h) para o backend.
// Escrito para o F3VB (sem bibliotecas de fora). Substitui o gles/gl1_on_gles.cpp (v22.3), que fazia o mesmo so para o OpenGL ES.
//
// O que e emulado (tudo que o jogo usa): matrizes com pilha (modelview/projecao/textura), glBegin/glEnd, arrays do cliente (posicao,
// normal, cor, 2 coordenadas de textura), glDrawArrays/glDrawElements (quadrilateros, leques e tiras viram triangulos), 2 unidades de
// textura com MODULATE/REPLACE/COMBINE (fontes, operandos, escala x1/x2/x4), teste de alfa, neblina linear, glTexGen OBJECT_LINEAR,
// mistura (fatores e equacao), profundidade, faces, recorte, deslocamento de profundidade, glPushAttrib/glPopAttrib, texturas com
// mipmaps e filtros, glReadPixels. Os arrays marcados como fixos (f1_static_array: os blocos do mapa) viram buffers da placa.
#include <GL/gl.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include "gfx.h"

namespace gfx {
namespace {

struct Mat { float m[16]; };
Mat ident() { Mat r{}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.f; return r; }
Mat mul(const Mat& a, const Mat& b) {
    Mat r{};
    for (int c = 0; c < 4; ++c) for (int i = 0; i < 4; ++i) { float s = 0; for (int k = 0; k < 4; ++k) s += a.m[k * 4 + i] * b.m[c * 4 + k]; r.m[c * 4 + i] = s; }
    return r;
}
// inversa de uma matriz rigida+escala uniforme (camera): transposta do 3x3 dividida pela escala ao quadrado
Mat inverse_affine(const Mat& a) {
    Mat r = ident();
    const float sx = a.m[0] * a.m[0] + a.m[1] * a.m[1] + a.m[2] * a.m[2];
    const float k = sx > 1e-12f ? 1.f / sx : 1.f;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[j * 4 + i] = a.m[i * 4 + j] * k;
    for (int i = 0; i < 3; ++i) r.m[12 + i] = -(r.m[i] * a.m[12] + r.m[4 + i] * a.m[13] + r.m[8 + i] * a.m[14]);
    return r;
}

struct Arr { bool on = false; GLint size = 4; GLenum type = GL_FLOAT; GLsizei stride = 0; const void* p = nullptr; };
struct Unit {
    bool tex = false;
    std::uint32_t bound = 0;
    int env = 0;                                // 0 MODULATE, 1 REPLACE, 2 COMBINE, 3 ADD, 4 DECAL
    int crgb = FN_MODULATE, calpha = FN_MODULATE;
    int src_rgb[2] = {SRC_TEXTURE, SRC_PREVIOUS}, op_rgb[2] = {OP_COLOR, OP_COLOR};
    int src_a[2] = {SRC_TEXTURE, SRC_PREVIOUS}, op_a[2] = {OP_ALPHA, OP_ALPHA};
    float scale = 1.f;
};
struct State {
    std::vector<Mat> st[3] = {{ident()}, {ident()}, {ident()}};
    int mode = 0;
    float color[4] = {1, 1, 1, 1}, tc[2] = {0, 0}, nrm[3] = {0, 0, 1};
    Unit unit[2];
    int active = 0, client = 0;
    bool blend = false, depth = false, cull = false, scissor = false, alpha_test = false, fog = false, gen_s = false, gen_t = false, offset = false;
    int bsrc = BF_ONE, bdst = BF_ZERO, beq = 0;
    int dfunc = 0; bool dmask = true;
    int cull_face = 1; bool front_cw = false;
    int alpha_func = 0; float alpha_ref = 0;
    float fog_start = 0, fog_end = 1, fog_color[4] = {0, 0, 0, 1};
    float plane_s[4] = {1, 0, 0, 0}, plane_t[4] = {0, 1, 0, 0};
    int viewport[4] = {0, 0, 1, 1}, scissor_box[4] = {0, 0, 1, 1};
    float clear[4] = {0, 0, 0, 1};
    float line_width = 1.f, bias[2] = {0, 0};
    bool wire = false;
    int unpack = 4, pack = 4;
};
struct Saved { State s; GLbitfield mask; };

State S;
std::vector<Saved> attr_stack;
Arr va, na, ca, ta[2];
GLenum im_mode = 0;
std::vector<Vtx> im;

Backend* B = nullptr;
Api g_api = Api::Vulkan;
Frame F;
std::unordered_map<std::uint32_t, std::unique_ptr<Texture>> textures;
std::vector<std::uint32_t> free_ids;
std::uint32_t next_tex = 1;
std::vector<std::uint32_t> pending_delete;
std::unordered_set<std::uint32_t> used_in_frame;
int draw_kind = KIND_UI;
Mat view = ident(), inv_view = ident();
float eye[3] = {0, 0, 0};
float mat_rough = 0.8f, mat_metal = 0.f, mat_emis = 0.f;
LightRig rig;
Stats stats, last;
std::string info_vendor, info_renderer, info_version;

struct StaticReg { std::size_t bytes = 0; std::uint64_t idx_handle = 0; };
std::map<std::uintptr_t, StaticReg> statics;                 // inicio -> tamanho
struct StaticVB { std::uint64_t handle = 0; std::size_t verts = 0; };
std::map<std::vector<std::uintptr_t>, StaticVB> static_vbs;   // (inicio de cada array, layout) -> buffer intercalado

int blend_factor(GLenum f) {
    switch (f) {
        case GL_ZERO: return BF_ZERO; case GL_ONE: return BF_ONE;
        case GL_SRC_COLOR: return BF_SRC_COLOR; case GL_ONE_MINUS_SRC_COLOR: return BF_ONE_MINUS_SRC_COLOR;
        case GL_SRC_ALPHA: return BF_SRC_ALPHA; case GL_ONE_MINUS_SRC_ALPHA: return BF_ONE_MINUS_SRC_ALPHA;
        case GL_DST_COLOR: return BF_DST_COLOR; case GL_ONE_MINUS_DST_COLOR: return BF_ONE_MINUS_DST_COLOR;
        case GL_DST_ALPHA: return BF_DST_ALPHA; case GL_ONE_MINUS_DST_ALPHA: return BF_ONE_MINUS_DST_ALPHA;
        default: return BF_ONE;
    }
}
int cmp_func(GLenum f) {
    switch (f) {
        case GL_LESS: return 0; case GL_LEQUAL: return 1; case GL_EQUAL: return 2; case GL_GREATER: return 3;
        case GL_ALWAYS: return 4; case GL_GEQUAL: return 5; case GL_NEVER: return 6; case GL_NOTEQUAL: return 7;
        default: return 0;
    }
}
int alpha_code(GLenum f) {     // 0 sempre, 1 maior, 2 maior/igual, 3 menor, 4 menor/igual, 5 igual, 6 nunca
    switch (f) {
        case GL_GREATER: return 1; case GL_GEQUAL: return 2; case GL_LESS: return 3; case GL_LEQUAL: return 4;
        case GL_EQUAL: return 5; case GL_NEVER: return 6; default: return 0;
    }
}
int src_code(GLint v) { return v == GL_TEXTURE ? SRC_TEXTURE : v == GL_PRIMARY_COLOR ? SRC_PRIMARY : v == GL_CONSTANT ? SRC_CONSTANT : SRC_PREVIOUS; }
int op_code(GLint v) { return v == GL_SRC_ALPHA ? OP_ALPHA : v == GL_ONE_MINUS_SRC_ALPHA ? OP_ONE_MINUS_ALPHA : v == GL_ONE_MINUS_SRC_COLOR ? OP_ONE_MINUS_COLOR : OP_COLOR; }

Mat& top() { return S.st[S.mode].back(); }
Texture* bound_tex(int u) {
    const std::uint32_t id = S.unit[u].bound;
    auto it = textures.find(id);
    return it == textures.end() ? nullptr : it->second.get();
}

// ---------------------------------------------------------------------------------------------- execucao do quadro
bool g_shadow_only = false;                                   // v24
std::size_t g_culled = 0;
Mat g_light_vp = ident();
void fill_light(Frame& f) {
    FrameUniforms& L = f.light;
    std::memset(&L, 0, sizeof L);
    f.realtime = rig.realtime && B && B->supports_shadows();
    f.shadows = f.realtime && rig.shadows;
    f.shadow_size = std::clamp(rig.shadow_size, 512, 4096);
    float d[3] = {rig.sun_dir[0], rig.sun_dir[1], rig.sun_dir[2]};
    const float n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (n > 1e-6f) for (float& x : d) x /= n; else { d[0] = 0; d[1] = 1; d[2] = 0; }
    for (int k = 0; k < 3; ++k) {
        L.sun_dir[k] = d[k];
        L.sun_color[k] = rig.sun_color[k] * rig.sun_intensity;
        L.sky[k] = rig.sky[k];
        L.ground[k] = rig.ground[k];
        L.eye[k] = eye[k];
    }
    L.sun_dir[3] = 1.f;
    L.sun_color[3] = f.shadows ? 1.f : 0.f;
    // mapa de sombra: caixa ortografica de lado 2R em volta do foco, vista do sol, um texel por vez (sem tremer quando a camera anda)
    const float R = std::max(4.f, rig.shadow_radius);
    float c[3] = {rig.focus[0], rig.focus[1], rig.focus[2]};
    const float dist = R * 4.f;
    float up[3] = {0, 1, 0};
    if (std::fabs(d[1]) > 0.95f) { up[0] = 0; up[1] = 0; up[2] = 1; }
    // base da luz: z = -d (olhando para o foco), x = up x z, y = z x x
    float zf[3] = {d[0], d[1], d[2]};
    float xf[3] = {up[1] * zf[2] - up[2] * zf[1], up[2] * zf[0] - up[0] * zf[2], up[0] * zf[1] - up[1] * zf[0]};
    float xl = std::sqrt(xf[0] * xf[0] + xf[1] * xf[1] + xf[2] * xf[2]); for (float& x : xf) x /= xl;
    float yf[3] = {zf[1] * xf[2] - zf[2] * xf[1], zf[2] * xf[0] - zf[0] * xf[2], zf[0] * xf[1] - zf[1] * xf[0]};
    const float texel = 2.f * R / static_cast<float>(f.shadow_size);
    float cx = c[0] * xf[0] + c[1] * xf[1] + c[2] * xf[2], cy = c[0] * yf[0] + c[1] * yf[1] + c[2] * yf[2];
    const float sx = std::floor(cx / texel) * texel - cx, sy = std::floor(cy / texel) * texel - cy;
    for (int k = 0; k < 3; ++k) c[k] += sx * xf[k] + sy * yf[k];
    Mat lv = ident();
    for (int k = 0; k < 3; ++k) { lv.m[k * 4 + 0] = xf[k]; lv.m[k * 4 + 1] = yf[k]; lv.m[k * 4 + 2] = zf[k]; }
    const float ex[3] = {c[0] + d[0] * dist, c[1] + d[1] * dist, c[2] + d[2] * dist};
    lv.m[12] = -(xf[0] * ex[0] + xf[1] * ex[1] + xf[2] * ex[2]);
    lv.m[13] = -(yf[0] * ex[0] + yf[1] * ex[1] + yf[2] * ex[2]);
    lv.m[14] = -(zf[0] * ex[0] + zf[1] * ex[1] + zf[2] * ex[2]);
    // ortografica com z do olho de -0.1 a -(2*dist) -> profundidade 0..1 (Vulkan/D3D12; o GL converte no shader)
    Mat lp = ident();
    lp.m[0] = 1.f / R; lp.m[5] = 1.f / R;
    const float zn = 0.1f, zfar = dist * 2.f;
    lp.m[10] = -1.f / (zfar - zn); lp.m[14] = -zn / (zfar - zn);
    const Mat lvp = mul(lp, lv);
    std::memcpy(L.light_vp, lvp.m, 64);
    L.shadow[0] = 1.f / static_cast<float>(f.shadow_size);
    L.shadow[1] = 0.0015f;
    L.shadow[2] = 1.5f;
    L.shadow[3] = rig.exposure;
    // luzes pontuais: as mais perto do foco
    std::vector<PointLight> pts = rig.points;
    std::sort(pts.begin(), pts.end(), [&](const PointLight& a, const PointLight& b) {
        auto dd = [&](const PointLight& p) { float s = 0; for (int k = 0; k < 3; ++k) s += (p.pos[k] - rig.focus[k]) * (p.pos[k] - rig.focus[k]); return s; };
        return dd(a) < dd(b);
    });
    const int np = std::min<int>(kMaxPointLights, static_cast<int>(pts.size()));
    for (int i = 0; i < np; ++i) L.points[i] = pts[static_cast<std::size_t>(i)];
    L.counts[0] = np;
    L.counts[1] = f.realtime ? 1 : 0;
}

// v23.4: conferencia de cada desenho ANTES do backend (todos os backends). O OpenGL da NVIDIA fecha o jogo quando um desenho le
// indices ou vertices fora do buffer (a Mesa e o Vulkan toleram): aqui o desenho errado e descartado e o log diz qual foi (uma vez).
void (*g_log)(const char*) = nullptr;
std::size_t g_bad_draws = 0;
void bad_draw(const char* why, const Cmd& c, std::size_t a, std::size_t b) {
    ++g_bad_draws;
    if (g_bad_draws > 20 || !g_log) return;
    char t[256];
    std::snprintf(t, sizeof t, "gfx: desenho descartado (%s): primeiro %u, %u indices, base %d, estatico %llu/%llu, tipo %d | %zu > %zu",
                  why, c.first_index, c.index_count, c.base_vertex, static_cast<unsigned long long>(c.vbuf), static_cast<unsigned long long>(c.ibuf), c.kind, a, b);
    g_log(t);
}
std::uint64_t key_of(const Cmd& c) { return (c.ibuf * 1000003ull) ^ (static_cast<std::uint64_t>(c.first_index) << 20) ^ (static_cast<std::uint64_t>(c.index_count) << 1) ^ (c.vbuf << 40) ^ static_cast<std::uint64_t>(static_cast<std::uint32_t>(c.base_vertex)); }
std::unordered_map<std::uint64_t, bool> g_static_ok;
bool static_draw_ok(const Cmd& c) {
    const std::uint64_t k = key_of(c);
    if (auto it = g_static_ok.find(k); it != g_static_ok.end()) return it->second;
    bool ok = true;
    std::size_t nverts = 0; bool vfound = false;
    for (const auto& kv : static_vbs) if (kv.second.handle == c.vbuf) { nverts = kv.second.verts; vfound = true; break; }
    const std::uint32_t* idx = nullptr; std::size_t nidx = 0;
    for (const auto& kv : statics) if (kv.second.idx_handle == c.ibuf) { idx = reinterpret_cast<const std::uint32_t*>(kv.first); nidx = kv.second.bytes / 4; break; }
    if (!vfound || !idx) { bad_draw("buffer fixo que nao existe", c, 0, 0); ok = false; }
    else if (static_cast<std::size_t>(c.first_index) + c.index_count > nidx) { bad_draw("indices alem do buffer fixo", c, static_cast<std::size_t>(c.first_index) + c.index_count, nidx); ok = false; }
    else {
        std::uint32_t mx = 0;
        for (std::uint32_t i = 0; i < c.index_count; ++i) mx = std::max(mx, idx[c.first_index + i]);
        if (c.base_vertex < 0 || static_cast<std::size_t>(c.base_vertex) + mx >= nverts) { bad_draw("vertice alem do buffer fixo", c, static_cast<std::size_t>(c.base_vertex) + mx, nverts); ok = false; }
    }
    g_static_ok[k] = ok;
    return ok;
}
void validate_frame(Frame& f) {
    std::size_t w = 0;
    for (std::size_t i = 0; i < f.cmds.size(); ++i) {
        const Cmd& c = f.cmds[i];
        bool ok = true;
        if (c.type == CMD_DRAW) {
            if (c.uni >= f.draws.size()) { bad_draw("uniformes alem da lista", c, c.uni, f.draws.size()); ok = false; }
            else if (c.key.skin) ok = c.vbuf && c.ibuf && c.skin < f.skins.size();      // v24.1: conferido na criacao
            else if (c.vbuf || c.ibuf) ok = c.vbuf && c.ibuf && static_draw_ok(c);
            else if (static_cast<std::size_t>(c.first_index) + c.index_count > f.indices.size()) { bad_draw("indices alem do quadro", c, static_cast<std::size_t>(c.first_index) + c.index_count, f.indices.size()); ok = false; }
            else {
                std::uint32_t mx = 0;
                for (std::uint32_t k = 0; k < c.index_count; ++k) mx = std::max(mx, f.indices[c.first_index + k]);
                if (c.base_vertex < 0 || static_cast<std::size_t>(c.base_vertex) + mx >= f.verts.size()) { bad_draw("vertice alem do quadro", c, static_cast<std::size_t>(c.base_vertex) + mx, f.verts.size()); ok = false; }
            }
            if (ok && c.index_count == 0) ok = false;      // desenho vazio: nada a fazer
        }
        if (ok) { if (w != i) f.cmds[w] = f.cmds[i]; ++w; }
    }
    f.cmds.resize(w);
}

bool frame_first = true;                                      // v24
void flush(bool is_last = false) {
    if (!B) { F.clear(); return; }
    if (!F.cmds.empty() || !F.uploads.empty() || (is_last && !frame_first && B->render_scale() < 0.995f)) {
        fill_light(F);
        validate_frame(F);
        F.first = frame_first; F.last = is_last; frame_first = false;
        std::vector<Texture*> tex;
        tex.reserve(textures.size());
        for (auto& kv : textures) tex.push_back(kv.second.get());
        B->execute(F, tex);
        stats.draws += F.draws.size();
        stats.verts += F.verts.size();
        for (const Cmd& c : F.cmds) if (c.type == CMD_DRAW && c.main) stats.tris += c.index_count / 3;
        ++stats.executes;
        F.clear();
    }
    used_in_frame.clear();
    // texturas apagadas: saem depois da execucao (mesmo num quadro sem desenhos; o backend adia o que a placa ainda usa)
    for (std::uint32_t id : pending_delete) {
        auto it = textures.find(id);
        if (it == textures.end()) continue;
        if (it->second->alive) B->destroy_texture(*it->second);
        textures.erase(it);
        free_ids.push_back(id);
    }
    pending_delete.clear();
}

// ---------------------------------------------------------------------------------------------- leitura dos arrays
int type_size(GLenum t) { return t == GL_UNSIGNED_BYTE || t == GL_BYTE ? 1 : t == GL_SHORT || t == GL_UNSIGNED_SHORT ? 2 : 4; }
std::size_t stride_of(const Arr& a) { return a.stride ? static_cast<std::size_t>(a.stride) : static_cast<std::size_t>(a.size * type_size(a.type)); }
float comp(const Arr& a, std::size_t v, int c) {
    if (c >= a.size) return c == 3 ? 1.f : 0.f;
    const std::uint8_t* p = static_cast<const std::uint8_t*>(a.p) + v * stride_of(a);
    switch (a.type) {
        case GL_FLOAT: { float f; std::memcpy(&f, p + 4 * c, 4); return f; }
        case GL_UNSIGNED_BYTE: return static_cast<float>(p[c]) / 255.f;
        case GL_BYTE: return static_cast<float>(static_cast<std::int8_t>(p[c])) / 127.f;
        case GL_SHORT: { std::int16_t s; std::memcpy(&s, p + 2 * c, 2); return static_cast<float>(s); }
        case GL_UNSIGNED_SHORT: { std::uint16_t s; std::memcpy(&s, p + 2 * c, 2); return static_cast<float>(s); }
        case GL_INT: { std::int32_t s; std::memcpy(&s, p + 4 * c, 4); return static_cast<float>(s); }
        default: return 0.f;
    }
}
void read_vertex(std::size_t v, Vtx& o) {
    o.pos[0] = comp(va, v, 0); o.pos[1] = comp(va, v, 1); o.pos[2] = va.size > 2 ? comp(va, v, 2) : 0.f;
    if (na.on && na.p) { o.nrm[0] = comp(na, v, 0); o.nrm[1] = comp(na, v, 1); o.nrm[2] = comp(na, v, 2); }
    else { o.nrm[0] = S.nrm[0]; o.nrm[1] = S.nrm[1]; o.nrm[2] = S.nrm[2]; }
    if (ca.on && ca.p) {
        if (ca.type == GL_UNSIGNED_BYTE) {
            const std::uint8_t* p = static_cast<const std::uint8_t*>(ca.p) + v * stride_of(ca);
            o.col[0] = p[0]; o.col[1] = p[1]; o.col[2] = p[2]; o.col[3] = ca.size > 3 ? p[3] : 255;
        } else for (int c = 0; c < 4; ++c) o.col[c] = static_cast<std::uint8_t>(std::clamp(comp(ca, v, c), 0.f, 1.f) * 255.f + 0.5f);
    } else for (int c = 0; c < 4; ++c) o.col[c] = static_cast<std::uint8_t>(std::clamp(S.color[c], 0.f, 1.f) * 255.f + 0.5f);
    for (int u = 0; u < 2; ++u) {
        float* uv = u ? o.uv1 : o.uv0;
        if (ta[u].on && ta[u].p) { uv[0] = comp(ta[u], v, 0); uv[1] = comp(ta[u], v, 1); }
        else { uv[0] = u ? 0.f : S.tc[0]; uv[1] = u ? 0.f : S.tc[1]; }
    }
}
const StaticReg* find_static(const void* p, std::uintptr_t& start) {
    if (!p) return nullptr;
    const std::uintptr_t a = reinterpret_cast<std::uintptr_t>(p);
    auto it = statics.upper_bound(a);
    if (it == statics.begin()) return nullptr;
    --it;
    if (a >= it->first + it->second.bytes) return nullptr;
    start = it->first;
    return &it->second;
}

// primitiva -> lista de triangulos ou de linhas (indices locais 0..n-1)
void expand(GLenum mode, std::size_t n, const std::function<std::uint32_t(std::size_t)>& at, std::vector<std::uint32_t>& out, int& topo) {
    topo = 0;
    switch (mode) {
        case GL_TRIANGLES: for (std::size_t i = 0; i + 2 < n; i += 3) { out.push_back(at(i)); out.push_back(at(i + 1)); out.push_back(at(i + 2)); } break;
        case GL_QUADS: for (std::size_t i = 0; i + 3 < n; i += 4) { const std::uint32_t a = at(i), b = at(i + 1), c = at(i + 2), d = at(i + 3); out.insert(out.end(), {a, b, c, a, c, d}); } break;
        case GL_TRIANGLE_FAN: for (std::size_t i = 1; i + 1 < n; ++i) out.insert(out.end(), {at(0), at(i), at(i + 1)}); break;
        case GL_TRIANGLE_STRIP:
            for (std::size_t i = 0; i + 2 < n; ++i) {
                if (i & 1) out.insert(out.end(), {at(i + 1), at(i), at(i + 2)});
                else out.insert(out.end(), {at(i), at(i + 1), at(i + 2)});
            }
            break;
        case GL_LINES: topo = 1; for (std::size_t i = 0; i + 1 < n; i += 2) { out.push_back(at(i)); out.push_back(at(i + 1)); } break;
        case GL_LINE_STRIP: topo = 1; for (std::size_t i = 0; i + 1 < n; ++i) { out.push_back(at(i)); out.push_back(at(i + 1)); } break;
        case GL_LINE_LOOP: topo = 1; for (std::size_t i = 0; i < n && n > 1; ++i) { out.push_back(at(i)); out.push_back(at((i + 1) % n)); } break;
        default: break;   // GL_POINTS: o jogo nao usa
    }
}

void make_uniforms(DrawUniforms& U, bool has_normal) {
    std::memset(&U, 0, sizeof U);
    const Mat& mv = S.st[0].back();
    const Mat mvp = mul(S.st[1].back(), mv);
    std::memcpy(U.mvp, mvp.m, 64);
    std::memcpy(U.mv, mv.m, 64);
    const Mat w = mul(inv_view, mv);
    std::memcpy(U.world, w.m, 64);
    std::memcpy(U.texgen_s, S.plane_s, 16);
    std::memcpy(U.texgen_t, S.plane_t, 16);
    for (int u = 0; u < 2; ++u) {
        const Unit& un = S.unit[u];
        std::int32_t* a = u ? U.u1 : U.u0;
        std::int32_t* s = u ? U.u1s : U.u0s;
        std::int32_t* al = u ? U.u1a : U.u0a;
        Texture* t = bound_tex(u);
        const bool on = un.tex && t && t->alive;
        a[0] = on ? 1 : 0;
        int fr = FN_MODULATE, fa = FN_MODULATE;
        int sr[2] = {SRC_TEXTURE, SRC_PREVIOUS}, orr[2] = {OP_COLOR, OP_COLOR}, sa[2] = {SRC_TEXTURE, SRC_PREVIOUS}, oa[2] = {OP_ALPHA, OP_ALPHA};
        float scale = 1.f;
        switch (un.env) {
            case 1: fr = fa = FN_REPLACE; break;                        // REPLACE: a textura
            case 3: fr = FN_ADD; fa = FN_MODULATE; break;               // ADD
            case 4: fr = FN_REPLACE; fa = FN_REPLACE; sa[0] = SRC_PREVIOUS; break;   // DECAL (simplificado)
            case 2:                                                     // COMBINE
                fr = un.crgb; fa = un.calpha;
                for (int k = 0; k < 2; ++k) { sr[k] = un.src_rgb[k]; orr[k] = un.op_rgb[k]; sa[k] = un.src_a[k]; oa[k] = un.op_a[k]; }
                scale = un.scale;
                break;
            default: break;                                             // MODULATE
        }
        a[1] = fr; a[2] = fa; a[3] = static_cast<std::int32_t>(std::lround(scale * 100.f));
        s[0] = sr[0]; s[1] = orr[0]; s[2] = sr[1]; s[3] = orr[1];
        al[0] = sa[0]; al[1] = oa[0]; al[2] = sa[1]; al[3] = oa[1];
    }
    U.misc[0] = S.alpha_test ? alpha_code(static_cast<GLenum>(S.alpha_func)) : 0;
    U.misc[1] = (S.gen_s && S.gen_t) ? 1 : 0;
    U.misc[2] = draw_kind;
    U.misc[3] = has_normal ? 1 : 0;
    U.alpha_fog[0] = S.alpha_ref;
    U.alpha_fog[1] = S.fog ? 1.f : 0.f;
    U.alpha_fog[2] = S.fog_start;
    U.alpha_fog[3] = S.fog_end;
    std::memcpy(U.fog_color, S.fog_color, 16);
    const bool lit_kind = draw_kind == KIND_WORLD || draw_kind == KIND_ACTOR;
    U.material[0] = mat_rough;
    U.material[1] = mat_metal;
    U.material[2] = (rig.realtime && lit_kind) ? 1.f : 0.f;
    U.material[3] = mat_emis;
}

// v24: o shader mais simples que da o mesmo resultado (aparelhos fracos pagam por cada linha do completo)
void pick_shader(Cmd& c, const DrawUniforms& U) {
    c.key.atest = U.misc[0] != 0 ? 1 : 0;
    auto plain = [](const std::int32_t* a, const std::int32_t* s, const std::int32_t* l) { return a[1] == FN_MODULATE && a[2] == FN_MODULATE && a[3] == 100 && ((s[0] == SRC_TEXTURE && s[2] != SRC_TEXTURE) || (s[2] == SRC_TEXTURE && s[0] != SRC_TEXTURE)) && s[0] != SRC_CONSTANT && s[2] != SRC_CONSTANT && s[1] == OP_COLOR && s[3] == OP_COLOR && l[0] != l[2] && (l[0] == SRC_TEXTURE || l[2] == SRC_TEXTURE) && l[0] != SRC_CONSTANT && l[2] != SRC_CONSTANT && l[1] == OP_ALPHA && l[3] == OP_ALPHA; };
    if (U.material[2] > 0.5f) c.key.shader = 0;
    else if (U.u1[0] == 0 && U.alpha_fog[1] < 0.5f && U.misc[1] == 0 && (U.u0[0] == 0 || plain(U.u0, U.u0s, U.u0a))) c.key.shader = 2;
    else c.key.shader = 1;
    c.main = !g_shadow_only;
}

// o estado atual do "OpenGL" no comando
void begin_cmd(Cmd& c) {
    // texturas usadas: uma troca de conteudo depois disto no mesmo quadro executa antes (ordem certa)
    for (int u = 0; u < 2; ++u) if (S.unit[u].tex && S.unit[u].bound) used_in_frame.insert(S.unit[u].bound);
    c.type = CMD_DRAW;
    PipeKey& k = c.key;
    k.blend = S.blend ? 1 : 0; k.src = static_cast<std::uint8_t>(S.bsrc); k.dst = static_cast<std::uint8_t>(S.bdst); k.eq = static_cast<std::uint8_t>(S.beq);
    k.depth_test = S.depth ? 1 : 0; k.depth_write = S.dmask ? 1 : 0; k.depth_func = static_cast<std::uint8_t>(S.dfunc);
    k.cull = S.cull ? static_cast<std::uint8_t>(S.cull_face) : 0; k.front_cw = S.front_cw ? 1 : 0;
    k.wire = S.wire ? 1 : 0; k.offset = S.offset ? 1 : 0;
    std::memcpy(c.viewport, S.viewport, sizeof c.viewport);
    std::memcpy(c.scissor, S.scissor_box, sizeof c.scissor);
    c.scissor_on = S.scissor;
    c.line_width = S.line_width;
    c.depth_bias[0] = S.offset ? S.bias[0] : 0.f; c.depth_bias[1] = S.offset ? S.bias[1] : 0.f;
    c.kind = draw_kind;
    for (int u = 0; u < 2; ++u) { Texture* t = bound_tex(u); c.tex[u] = (S.unit[u].tex && t && t->alive) ? t->id : 0; }
}
void record(GLenum mode, std::size_t count, GLenum itype, const void* idx, std::size_t first, const Vtx* immediate) {
    if (count == 0 || !B) return;
    Cmd c; begin_cmd(c); PipeKey& k = c.key;

    auto idx_at = [&](std::size_t i) -> std::uint32_t {
        if (!idx) return static_cast<std::uint32_t>(first + i);
        if (itype == GL_UNSIGNED_INT) return static_cast<const std::uint32_t*>(idx)[i];
        if (itype == GL_UNSIGNED_SHORT) return static_cast<const std::uint16_t*>(idx)[i];
        return static_cast<const std::uint8_t*>(idx)[i];
    };
    bool has_normal = immediate ? false : (na.on && na.p);
    int topo = 0;

    // caminho fixo (blocos do mapa): todos os arrays ligados estao em regioes fixas -> buffer intercalado guardado na placa
    if (!immediate && (mode == GL_TRIANGLES) && va.on) {
        std::uintptr_t s_v = 0, s_n = 0, s_c = 0, s_t0 = 0, s_t1 = 0, s_i = 0;
        const StaticReg* rv = find_static(va.p, s_v);
        bool ok = rv != nullptr;
        const std::size_t sv = stride_of(va);
        std::size_t base = ok ? (reinterpret_cast<std::uintptr_t>(va.p) - s_v) / sv : 0;
        auto same_base = [&](const Arr& a, std::uintptr_t& s) {
            if (!a.on || !a.p) { s = 0; return true; }
            if (!find_static(a.p, s)) return false;
            return (reinterpret_cast<std::uintptr_t>(a.p) - s) / stride_of(a) == base;
        };
        ok = ok && same_base(na, s_n) && same_base(ca, s_c) && same_base(ta[0], s_t0) && same_base(ta[1], s_t1);
        const StaticReg* ri = ok && idx ? find_static(idx, s_i) : nullptr;
        if (ok && idx && ri && itype == GL_UNSIGNED_INT) {
            std::vector<std::uintptr_t> key = {s_v, sv, s_n, s_c, s_t0, s_t1, static_cast<std::uintptr_t>(va.size), static_cast<std::uintptr_t>(ca.type),
                                               static_cast<std::uintptr_t>(ca.size)};
            auto it = static_vbs.find(key);
            if (it == static_vbs.end()) {
                const std::size_t nverts = rv->bytes / sv;
                std::vector<Vtx> tmp(nverts);
                const Arr sva = va, sna = na, sca = ca, st0 = ta[0], st1 = ta[1];
                va.p = reinterpret_cast<const void*>(s_v);
                if (na.on && na.p) na.p = reinterpret_cast<const void*>(s_n);
                if (ca.on && ca.p) ca.p = reinterpret_cast<const void*>(s_c);
                if (ta[0].on && ta[0].p) ta[0].p = reinterpret_cast<const void*>(s_t0);
                if (ta[1].on && ta[1].p) ta[1].p = reinterpret_cast<const void*>(s_t1);
                for (std::size_t v = 0; v < nverts; ++v) { std::memset(&tmp[v], 0, sizeof(Vtx)); read_vertex(v, tmp[v]); }
                va = sva; na = sna; ca = sca; ta[0] = st0; ta[1] = st1;
                StaticVB sb;
                sb.handle = B->create_static(tmp.data(), tmp.size() * sizeof(Vtx), false);
                sb.verts = nverts;
                it = static_vbs.emplace(key, sb).first;
            }
            StaticReg& reg = statics[s_i];
            if (!reg.idx_handle) reg.idx_handle = B->create_static(reinterpret_cast<const void*>(s_i), reg.bytes, true);
            c.vbuf = it->second.handle;
            c.ibuf = reg.idx_handle;
            c.first_index = static_cast<std::uint32_t>((reinterpret_cast<std::uintptr_t>(idx) - s_i) / 4);
            c.index_count = static_cast<std::uint32_t>(count - count % 3);
            c.base_vertex = static_cast<std::int32_t>(base);
            k.topology = 0;
            c.uni = static_cast<std::uint32_t>(F.draws.size());
            F.draws.emplace_back();
            make_uniforms(F.draws.back(), has_normal); pick_shader(c, F.draws.back());
            c.casts_shadow = rig.realtime && rig.shadows && (draw_kind == KIND_WORLD || draw_kind == KIND_ACTOR) && !S.blend && S.dmask;
            F.cmds.push_back(c);
            return;
        }
    }

    // caminho do quadro: copia os vertices usados para a arena
    const std::size_t vbase = F.verts.size();
    const std::size_t ibase = F.indices.size();
    if (immediate) {
        F.verts.insert(F.verts.end(), immediate, immediate + count);
        expand(mode, count, [&](std::size_t i) { return static_cast<std::uint32_t>(i); }, F.indices, topo);
    } else {
        // vertices usados: de min a max indice
        std::size_t lo = SIZE_MAX, hi = 0;
        for (std::size_t i = 0; i < count; ++i) { const std::size_t v = idx_at(i); lo = std::min(lo, v); hi = std::max(hi, v); }
        if (lo > hi) return;
        F.verts.resize(vbase + (hi - lo + 1));
        for (std::size_t v = lo; v <= hi; ++v) { Vtx& o = F.verts[vbase + (v - lo)]; std::memset(&o, 0, sizeof o); read_vertex(v, o); }
        expand(mode, count, [&](std::size_t i) { return static_cast<std::uint32_t>(idx_at(i) - lo); }, F.indices, topo);
    }
    const std::size_t icount = F.indices.size() - ibase;
    if (icount == 0) { F.verts.resize(vbase); return; }
    k.topology = static_cast<std::uint8_t>(topo);
    c.first_index = static_cast<std::uint32_t>(ibase);
    c.index_count = static_cast<std::uint32_t>(icount);
    c.base_vertex = static_cast<std::int32_t>(vbase);
    c.uni = static_cast<std::uint32_t>(F.draws.size());
    F.draws.emplace_back();
    make_uniforms(F.draws.back(), has_normal); pick_shader(c, F.draws.back());
    c.casts_shadow = rig.realtime && rig.shadows && (draw_kind == KIND_WORLD || draw_kind == KIND_ACTOR) && !S.blend && S.dmask && topo == 0;
    // v24: mesmo estado, mesma textura e mesmos uniformes do desenho anterior: vira um desenho so (textos, retangulos, efeitos)
    if (!F.cmds.empty() && F.draws.size() >= 2) {
        Cmd& p = F.cmds.back(); const DrawUniforms &ua = F.draws[p.type == CMD_DRAW ? p.uni : 0], &ub = F.draws.back();
        if (p.type == CMD_DRAW && !p.vbuf && !p.ibuf && p.key.value() == c.key.value() && p.tex[0] == c.tex[0] && p.tex[1] == c.tex[1] && p.kind == c.kind && p.main == c.main && p.casts_shadow == c.casts_shadow &&
            p.scissor_on == c.scissor_on && std::memcmp(p.scissor, c.scissor, sizeof p.scissor) == 0 && std::memcmp(p.viewport, c.viewport, sizeof p.viewport) == 0 && p.depth_bias[0] == c.depth_bias[0] && p.depth_bias[1] == c.depth_bias[1] &&
            p.line_width == c.line_width && p.first_index + p.index_count == c.first_index && std::memcmp(&ua, &ub, sizeof ua) == 0) {
            const std::uint32_t d = static_cast<std::uint32_t>(c.base_vertex - p.base_vertex);
            for (std::size_t i = ibase; i < F.indices.size(); ++i) F.indices[i] += d;
            p.index_count += c.index_count; F.draws.pop_back(); ++stats.merged;
            return;
        }
    }
    F.cmds.push_back(c);
}

// ---------------------------------------------------------------------------------------------- texturas
void to_rgba(GLenum fmt, int w, int h, const void* px, int align, std::vector<std::uint8_t>& o) {
    o.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 255);
    if (!px) return;
    const int bpp = fmt == GL_RGBA || fmt == GL_BGRA_EXT ? 4 : fmt == GL_RGB || fmt == GL_BGR ? 3 : 1;
    const std::size_t row = (static_cast<std::size_t>(w) * bpp + static_cast<std::size_t>(align) - 1) / static_cast<std::size_t>(align) * static_cast<std::size_t>(align);
    const std::uint8_t* src = static_cast<const std::uint8_t*>(px);
    for (int y = 0; y < h; ++y) {
        const std::uint8_t* s = src + static_cast<std::size_t>(y) * row;
        std::uint8_t* d = o.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(w) * 4;
        for (int x = 0; x < w; ++x, d += 4) {
            switch (fmt) {
                case GL_RGBA: d[0] = s[x * 4]; d[1] = s[x * 4 + 1]; d[2] = s[x * 4 + 2]; d[3] = s[x * 4 + 3]; break;
                case GL_BGRA_EXT: d[0] = s[x * 4 + 2]; d[1] = s[x * 4 + 1]; d[2] = s[x * 4]; d[3] = s[x * 4 + 3]; break;
                case GL_RGB: d[0] = s[x * 3]; d[1] = s[x * 3 + 1]; d[2] = s[x * 3 + 2]; break;
                case GL_BGR: d[0] = s[x * 3 + 2]; d[1] = s[x * 3 + 1]; d[2] = s[x * 3]; break;
                case GL_ALPHA: d[0] = d[1] = d[2] = 255; d[3] = s[x]; break;
                case GL_LUMINANCE: d[0] = d[1] = d[2] = s[x]; break;
                default: break;
            }
        }
    }
}

}  // namespace

// ================================================================================================ API do jogo (gfx.h)
const char* api_key(Api a) { switch (a) { case Api::GL: return "gl46"; case Api::GLES: return "gles32"; case Api::Vulkan: return "vulkan"; case Api::D3D12: return "d3d12"; } return "vulkan"; }
bool api_from_key(const std::string& k0, Api& out) {
    std::string k = k0;
    for (char& ch : k) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (k == "gl46" || k == "gl" || k == "opengl") { out = Api::GL; return true; }
    if (k == "gles32" || k == "gles" || k == "gles3") { out = Api::GLES; return true; }
    if (k == "vulkan" || k == "vk") { out = Api::Vulkan; return true; }
    if (k == "d3d12" || k == "dx12" || k == "directx12") { out = Api::D3D12; return true; }
    return false;
}
bool api_available(Api a) {
    // v23.6 (pedido do autor): o OpenGL saiu das 3 plataformas (fechava o jogo na NVIDIA do autor). Windows: Vulkan e Direct3D 12;
    // Linux e Android: so Vulkan. Os valores GL/GLES continuam no enum so para ler um F3VB.ini antigo (viram Vulkan).
#if defined(_WIN32)
    return a == Api::Vulkan || a == Api::D3D12;
#else
    return a == Api::Vulkan;
#endif
}

bool init(Api api, const InitParams& p, std::string& err) {
    shutdown();
    Backend* b = nullptr;
    switch (api) {
        case Api::GL: case Api::GLES: break;   // v23.6: OpenGL removido
        case Api::Vulkan: b = make_backend_vulkan(); break;
        case Api::D3D12: b = make_backend_d3d12(); break;
    }
    if (!b) { err = std::string("a API ") + api_key(api) + " nao existe nesta versao para esta plataforma"; return false; }
    return init_with(b, api, p, err);
}
bool init_with(Backend* b, Api api, const InitParams& p, std::string& err) {
    if (B) shutdown();
    if (!b->init(p, err)) { delete b; return false; }
    B = b;
    g_api = api;
    S = State{};
    S.viewport[2] = p.width; S.viewport[3] = p.height;
    S.scissor_box[2] = p.width; S.scissor_box[3] = p.height;
    const std::string inf = B->info();
    const std::size_t a = inf.find(" | "), c = a == std::string::npos ? std::string::npos : inf.find(" | ", a + 3);
    info_vendor = inf.substr(0, a);
    info_renderer = a == std::string::npos ? std::string() : inf.substr(a + 3, c == std::string::npos ? std::string::npos : c - a - 3);
    info_version = c == std::string::npos ? std::string(B->name()) : inf.substr(c + 3);
    return true;
}
void shutdown() {
    if (!B) return;
    F.clear();
    for (auto& kv : textures) if (kv.second->alive) B->destroy_texture(*kv.second);
    textures.clear();
    for (auto& kv : static_vbs) B->destroy_static(kv.second.handle);
    static_vbs.clear();
    for (auto& kv : statics) if (kv.second.idx_handle) B->destroy_static(kv.second.idx_handle);
    statics.clear();
    B->shutdown();
    delete B;
    B = nullptr;
}
bool ready() { return B != nullptr; }
Api api() { return g_api; }
const char* backend_name() { return B ? B->name() : "nenhum"; }
bool supports_texture_format(int fmt) { return fmt == TF_RGBA8 || (B && B->supports_format(fmt)); }
std::string backend_info() { return B ? B->info() : std::string(); }
int msaa() { return B ? B->msaa() : 0; }
int max_msaa() { return B ? B->max_msaa() : 8; }
void set_render_scale(float s) { if (B) { flush(); B->set_render_scale(std::clamp(s, 0.4f, 1.f)); } }
float render_scale() { return B ? B->render_scale() : 1.f; }
std::string driver_version() { return B ? B->driver() : std::string(); }
void set_shadow_only(bool on) { g_shadow_only = on; }
SkinMesh skin_mesh_create(const std::vector<Vtx>& v, const std::vector<std::uint32_t>& idx) {
    SkinMesh m; if (!B || v.empty() || idx.empty()) return m;
    m.vb = B->create_static(v.data(), v.size() * sizeof(Vtx), false); m.ib = B->create_static(idx.data(), idx.size() * 4, true);
    m.verts = static_cast<std::uint32_t>(v.size()); m.indices = static_cast<std::uint32_t>(idx.size());
    if (!m.vb || !m.ib) skin_mesh_destroy(m);
    return m;
}
void skin_mesh_destroy(SkinMesh& m) {
    if (B && (m.vb || m.ib)) { flush(); if (m.vb) B->destroy_static(m.vb); if (m.ib) B->destroy_static(m.ib); }
    m = SkinMesh{};
}
void pack_bones(Vtx& v, const int idx[4], const float w[4]) {
    float s = 0; for (int k = 0; k < 4; ++k) s += std::max(0.f, w[k]);
    std::uint32_t bi = 0, bw = 0; int left = 255;
    int o[4] = {0, 1, 2, 3}; std::sort(o, o + 4, [&](int a, int b) { return w[a] > w[b]; });      // do maior para o menor: o 4o e o resto
    for (int k = 0; k < 4; ++k) bi |= static_cast<std::uint32_t>(idx[o[k]] & 63) << (6 * k);
    for (int k = 0; k < 3; ++k) { const int q = std::min(left, s > 1e-6f ? static_cast<int>(std::max(0.f, w[o[k]]) / s * 255.f + 0.5f) : (k == 0 ? 255 : 0)); bw |= static_cast<std::uint32_t>(q) << (8 * k); left -= q; }
    if (left > 0 && (w[o[3]] <= 0 || s <= 1e-6f)) bw += static_cast<std::uint32_t>(left);          // sem 4o osso: a sobra do arredondamento vai para o maior
    v.uv1[0] = static_cast<float>(bi); v.uv1[1] = static_cast<float>(bw);
}
void draw_skinned(const SkinMesh& m, std::uint32_t first, std::uint32_t count, std::uint32_t base, const SkinBlock& b) {
    if (!B || !m.vb || count == 0 || first + count > m.indices || base >= m.verts) return;
    Cmd c; begin_cmd(c); c.key.topology = 0; c.key.skin = 1;
    c.vbuf = m.vb; c.ibuf = m.ib; c.first_index = first; c.index_count = count - count % 3; c.base_vertex = static_cast<std::int32_t>(base);
    c.uni = static_cast<std::uint32_t>(F.draws.size()); F.draws.emplace_back(); make_uniforms(F.draws.back(), true); pick_shader(c, F.draws.back());
    c.skin = static_cast<std::uint32_t>(F.skins.size()); F.skins.push_back(b);
    c.casts_shadow = rig.realtime && rig.shadows && (draw_kind == KIND_WORLD || draw_kind == KIND_ACTOR) && !S.blend && S.dmask;
    F.cmds.push_back(c);
}
float pixels_per_unit(const float p[3]) {
    const Mat &P = S.st[1].back(), &M = S.st[0].back(); float e[4], w = 0;
    for (int r = 0; r < 4; ++r) e[r] = M.m[r] * p[0] + M.m[4 + r] * p[1] + M.m[8 + r] * p[2] + M.m[12 + r];
    for (int c = 0; c < 4; ++c) w += P.m[c * 4 + 3] * e[c];
    const float k = std::sqrt(M.m[4] * M.m[4] + M.m[5] * M.m[5] + M.m[6] * M.m[6]);
    return w > 1e-4f ? std::fabs(P.m[5]) * k / w * static_cast<float>(S.viewport[3]) * 0.5f * render_scale() : 1e9f;
}
int box_visible(const float mn[3], const float mx[3]) {
    const Mat mvp = mul(S.st[1].back(), S.st[0].back());
    // 8 cantos no espaco de recorte: fora se todos estao do mesmo lado de algum dos planos (esquerda, direita, cima, baixo, perto, longe)
    auto test = [&](const Mat& m, bool depth) {
        unsigned out = 63;
        for (int c = 0; c < 8 && out; ++c) {
            const float p[3] = {c & 1 ? mx[0] : mn[0], c & 2 ? mx[1] : mn[1], c & 4 ? mx[2] : mn[2]}; float q[4];
            for (int r = 0; r < 4; ++r) q[r] = m.m[r] * p[0] + m.m[4 + r] * p[1] + m.m[8 + r] * p[2] + m.m[12 + r];
            unsigned o = 0;
            if (q[0] < -q[3]) o |= 1; if (q[0] > q[3]) o |= 2; if (q[1] < -q[3]) o |= 4; if (q[1] > q[3]) o |= 8;
            if (depth) { if (q[2] < -q[3]) o |= 16; if (q[2] > q[3]) o |= 32; }
            out &= o;
        }
        return out == 0;
    };
    int r = test(mvp, true) ? 1 : 0;
    if (rig.realtime && rig.shadows) { if (test(mul(g_light_vp, mul(inv_view, S.st[0].back())), false)) r |= 2; }
    if (!r) ++stats.culled;
    return r;
}
void resize(int w, int h) { if (B && w > 0 && h > 0) B->resize(w, h); }
void present() {
    flush(true);
    if (B) B->present();
    frame_first = true;
    last = stats;
    last.textures = textures.size();
    stats = Stats{};
}
void set_vsync(bool on) { if (B) B->set_vsync(on); }
float max_anisotropy() { return B ? B->max_anisotropy() : 1.f; }
void set_draw_kind(int kind) { draw_kind = kind; }
void set_log(void (*fn)(const char*)) { g_log = fn; }                          // v23.4
void log_line(const char* t) { if (g_log && t) g_log(t); }                     // v23.4: para os backends (mensagens do driver)
std::size_t bad_draws() { return g_bad_draws; }
void set_camera(const float v[16], const float e[3]) {
    std::memcpy(view.m, v, 64);
    inv_view = inverse_affine(view);
    for (int k = 0; k < 3; ++k) eye[k] = e[k];
}
void set_material(float roughness, float metallic, float emissive) { mat_rough = roughness; mat_metal = metallic; mat_emis = emissive; }
void set_lights(const LightRig& r) { rig = r; if (rig.realtime) { Frame t; fill_light(t); std::memcpy(g_light_vp.m, t.light.light_vp, 64); } }
const LightRig& lights() { return rig; }
Stats last_stats() { return last; }
void note_pipelines(std::size_t n) { stats.pipelines = n; last.pipelines = n; }

}  // namespace gfx

using namespace gfx;

// ================================================================================================ as chamadas do jogo
void fx_glBegin(GLenum m) { im_mode = m; im.clear(); }
void fx_glTexCoord2f(GLfloat s, GLfloat t) { S.tc[0] = s; S.tc[1] = t; }
void fx_glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { S.color[0] = r; S.color[1] = g; S.color[2] = b; S.color[3] = a; }
void fx_glColor3f(GLfloat r, GLfloat g, GLfloat b) { fx_glColor4f(r, g, b, 1.f); }
void fx_glColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a) { fx_glColor4f(r / 255.f, g / 255.f, b / 255.f, a / 255.f); }
void fx_glVertex3f(GLfloat x, GLfloat y, GLfloat z) {
    Vtx v{};
    v.pos[0] = x; v.pos[1] = y; v.pos[2] = z;
    v.nrm[0] = S.nrm[0]; v.nrm[1] = S.nrm[1]; v.nrm[2] = S.nrm[2];
    v.uv0[0] = S.tc[0]; v.uv0[1] = S.tc[1];
    for (int c = 0; c < 4; ++c) v.col[c] = static_cast<std::uint8_t>(std::clamp(S.color[c], 0.f, 1.f) * 255.f + 0.5f);
    im.push_back(v);
}
void fx_glVertex2f(GLfloat x, GLfloat y) { fx_glVertex3f(x, y, 0.f); }
void fx_glEnd() { if (!im.empty()) record(im_mode, im.size(), 0, nullptr, 0, im.data()); im.clear(); }

void fx_glMatrixMode(GLenum m) { S.mode = m == GL_PROJECTION ? 1 : m == GL_TEXTURE ? 2 : 0; }
void fx_glLoadIdentity() { top() = ident(); }
void fx_glLoadMatrixf(const GLfloat* m) { std::memcpy(top().m, m, 64); }
void fx_glMultMatrixf(const GLfloat* m) { Mat b; std::memcpy(b.m, m, 64); top() = mul(top(), b); }
void fx_glPushMatrix() { S.st[S.mode].push_back(top()); }
void fx_glPopMatrix() { if (S.st[S.mode].size() > 1) S.st[S.mode].pop_back(); }
void fx_glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) {
    Mat o{};
    o.m[0] = static_cast<float>(2 / (r - l)); o.m[5] = static_cast<float>(2 / (t - b)); o.m[10] = static_cast<float>(-2 / (f - n));
    o.m[12] = static_cast<float>(-(r + l) / (r - l)); o.m[13] = static_cast<float>(-(t + b) / (t - b)); o.m[14] = static_cast<float>(-(f + n) / (f - n)); o.m[15] = 1;
    top() = mul(top(), o);
}
void fx_glTranslatef(GLfloat x, GLfloat y, GLfloat z) { Mat t = ident(); t.m[12] = x; t.m[13] = y; t.m[14] = z; top() = mul(top(), t); }
void fx_glScalef(GLfloat x, GLfloat y, GLfloat z) { Mat t = ident(); t.m[0] = x; t.m[5] = y; t.m[10] = z; top() = mul(top(), t); }

namespace {
void set_cap(GLenum c, bool on) {
    switch (c) {
        case GL_TEXTURE_2D: S.unit[S.active].tex = on; break;
        case GL_ALPHA_TEST: S.alpha_test = on; break;
        case GL_FOG: S.fog = on; break;
        case GL_TEXTURE_GEN_S: S.gen_s = on; break;
        case GL_TEXTURE_GEN_T: S.gen_t = on; break;
        case GL_BLEND: S.blend = on; break;
        case GL_DEPTH_TEST: S.depth = on; break;
        case GL_CULL_FACE: S.cull = on; break;
        case GL_SCISSOR_TEST: S.scissor = on; break;
        case GL_POLYGON_OFFSET_FILL: S.offset = on; break;
        default: break;   // GL_LIGHTING (a luz dos personagens vem pronta nas cores), GL_MULTISAMPLE (sempre ligado)
    }
}
}  // namespace
void fx_glEnable(GLenum c) { set_cap(c, true); }
void fx_glDisable(GLenum c) { set_cap(c, false); }
void fx_glEnableClientState(GLenum a) {
    if (a == GL_VERTEX_ARRAY) va.on = true; else if (a == GL_NORMAL_ARRAY) na.on = true; else if (a == GL_COLOR_ARRAY) ca.on = true;
    else if (a == GL_TEXTURE_COORD_ARRAY) ta[S.client].on = true;
}
void fx_glDisableClientState(GLenum a) {
    if (a == GL_VERTEX_ARRAY) va.on = false; else if (a == GL_NORMAL_ARRAY) na.on = false; else if (a == GL_COLOR_ARRAY) ca.on = false;
    else if (a == GL_TEXTURE_COORD_ARRAY) ta[S.client].on = false;
}
void fx_glVertexPointer(GLint size, GLenum type, GLsizei stride, const void* p) { va.size = size; va.type = type; va.stride = stride; va.p = p; }
void fx_glNormalPointer(GLenum type, GLsizei stride, const void* p) { na.size = 3; na.type = type; na.stride = stride; na.p = p; }
void fx_glColorPointer(GLint size, GLenum type, GLsizei stride, const void* p) { ca.size = size; ca.type = type; ca.stride = stride; ca.p = p; }
void fx_glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const void* p) { Arr& t = ta[S.client]; t.size = size; t.type = type; t.stride = stride; t.p = p; }
void fx_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* idx) { if (count > 0 && va.on) record(mode, static_cast<std::size_t>(count), type, idx, 0, nullptr); }
void fx_glDrawArrays(GLenum mode, GLint first, GLsizei count) { if (count > 0 && va.on) record(mode, static_cast<std::size_t>(count), 0, nullptr, static_cast<std::size_t>(first), nullptr); }

void fx_glTexEnvi(GLenum, GLenum p, GLint v) {
    Unit& u = S.unit[S.active];
    switch (p) {
        case GL_TEXTURE_ENV_MODE: u.env = v == GL_REPLACE ? 1 : v == GL_COMBINE ? 2 : v == GL_ADD ? 3 : v == GL_DECAL ? 4 : 0; break;
        case GL_COMBINE_RGB: u.crgb = v == GL_REPLACE ? FN_REPLACE : v == GL_ADD ? FN_ADD : FN_MODULATE; break;
        case GL_COMBINE_ALPHA: u.calpha = v == GL_REPLACE ? FN_REPLACE : v == GL_ADD ? FN_ADD : FN_MODULATE; break;
        case GL_SOURCE0_RGB: u.src_rgb[0] = src_code(v); break;
        case GL_SOURCE1_RGB: u.src_rgb[1] = src_code(v); break;
        case GL_SOURCE0_ALPHA: u.src_a[0] = src_code(v); break;
        case GL_SOURCE1_ALPHA: u.src_a[1] = src_code(v); break;
        case GL_OPERAND0_RGB: u.op_rgb[0] = op_code(v); break;
        case GL_OPERAND1_RGB: u.op_rgb[1] = op_code(v); break;
        case GL_OPERAND0_ALPHA: u.op_a[0] = op_code(v); break;
        case GL_OPERAND1_ALPHA: u.op_a[1] = op_code(v); break;
        case GL_RGB_SCALE: u.scale = static_cast<float>(v); break;
        default: break;
    }
}
void fx_glTexEnvf(GLenum t, GLenum p, GLfloat v) { if (p == GL_RGB_SCALE) S.unit[S.active].scale = v; else fx_glTexEnvi(t, p, static_cast<GLint>(v)); }
void fx_glAlphaFunc(GLenum f, GLclampf r) { S.alpha_func = static_cast<int>(f); S.alpha_ref = r; }
void fx_glFogi(GLenum, GLint) {}
void fx_glFogf(GLenum p, GLfloat v) { if (p == GL_FOG_START) S.fog_start = v; else if (p == GL_FOG_END) S.fog_end = v; }
void fx_glFogfv(GLenum p, const GLfloat* v) { if (p == GL_FOG_COLOR) std::memcpy(S.fog_color, v, 16); }
void fx_glTexGeni(GLenum, GLenum, GLint) {}
void fx_glTexGenfv(GLenum c, GLenum p, const GLfloat* v) { if (p == GL_OBJECT_PLANE) std::memcpy(c == GL_S ? S.plane_s : S.plane_t, v, 16); }
void fx_glPushAttrib(GLbitfield mask) { attr_stack.push_back(Saved{S, mask}); }
void fx_glPopAttrib() {
    if (attr_stack.empty()) return;
    const Saved s = attr_stack.back();
    attr_stack.pop_back();
    State keep = S;
    S = s.s;
    for (int i = 0; i < 3; ++i) S.st[i] = keep.st[i];          // as matrizes nao fazem parte dos atributos
    S.mode = keep.mode;
    S.color[0] = keep.color[0]; S.color[1] = keep.color[1]; S.color[2] = keep.color[2]; S.color[3] = keep.color[3];
    if (s.mask & GL_CURRENT_BIT) std::memcpy(S.color, s.s.color, 16);
    S.viewport[0] = keep.viewport[0]; S.viewport[1] = keep.viewport[1]; S.viewport[2] = keep.viewport[2]; S.viewport[3] = keep.viewport[3];
    if (!(s.mask & GL_TEXTURE_BIT)) for (int u = 0; u < 2; ++u) S.unit[u].bound = keep.unit[u].bound;
    S.clear[0] = keep.clear[0]; S.clear[1] = keep.clear[1]; S.clear[2] = keep.clear[2]; S.clear[3] = keep.clear[3];
}
void fx_glPolygonMode(GLenum, GLenum mode) { S.wire = mode == GL_LINE; }
void fx_glPolygonOffset(GLfloat f, GLfloat u) { S.bias[0] = f; S.bias[1] = u; }
void fx_glActiveTexture(GLenum u) { S.active = u == GL_TEXTURE1 ? 1 : 0; }
void fx_glClientActiveTexture(GLenum u) { S.client = u == GL_TEXTURE1 ? 1 : 0; }
void fx_glGetFloatv(GLenum p, GLfloat* v) {
    if (p == GL_MODELVIEW_MATRIX) std::memcpy(v, S.st[0].back().m, 64);
    else if (p == GL_PROJECTION_MATRIX) std::memcpy(v, S.st[1].back().m, 64);
    else if (p == GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT) *v = B ? B->max_anisotropy() : 1.f;
    else *v = 0.f;
}
void fx_glGetIntegerv(GLenum p, GLint* v) {
    switch (p) {
        case GL_MATRIX_MODE: *v = S.mode == 1 ? GL_PROJECTION : S.mode == 2 ? GL_TEXTURE : GL_MODELVIEW; break;
        case GL_PROJECTION_STACK_DEPTH: *v = static_cast<GLint>(S.st[1].size()); break;
        case GL_VIEWPORT: for (int i = 0; i < 4; ++i) v[i] = S.viewport[i]; break;
        case GL_DEPTH_BITS: *v = 24; break;
        default: *v = 0; break;
    }
}
const GLubyte* fx_glGetString(GLenum name) {
    static std::string ext = "GL_EXT_texture_filter_anisotropic GL_ARB_multitexture GL_ARB_texture_env_combine";
    switch (name) {
        case GL_VENDOR: return reinterpret_cast<const GLubyte*>(info_vendor.c_str());
        case GL_RENDERER: return reinterpret_cast<const GLubyte*>(info_renderer.c_str());
        case GL_VERSION: return reinterpret_cast<const GLubyte*>(info_version.c_str());
        case GL_EXTENSIONS: return reinterpret_cast<const GLubyte*>(ext.c_str());
        default: return reinterpret_cast<const GLubyte*>("");
    }
}
GLenum fx_glGetError() { return GL_NO_ERROR; }

void fx_glGenTextures(GLsizei n, GLuint* t) {
    for (GLsizei i = 0; i < n; ++i) {
        std::uint32_t id;
        if (!free_ids.empty()) { id = free_ids.back(); free_ids.pop_back(); } else id = next_tex++;
        auto tx = std::make_unique<Texture>();
        tx->id = id;
        textures[id] = std::move(tx);
        t[i] = id;
    }
}
void fx_glDeleteTextures(GLsizei n, const GLuint* t) {
    for (GLsizei i = 0; i < n; ++i) {
        if (!t[i] || !textures.count(t[i])) continue;
        for (int u = 0; u < 2; ++u) if (S.unit[u].bound == t[i]) S.unit[u].bound = 0;
        pending_delete.push_back(t[i]);                          // apagada depois do execute (algum desenho do quadro ainda pode usar)
    }
}
void fx_glBindTexture(GLenum, GLuint t) { S.unit[S.active].bound = t; }
void fx_glTexParameteri(GLenum, GLenum p, GLint v) {
    Texture* t = bound_tex(S.active);
    if (!t) return;
    switch (p) {
        case GL_TEXTURE_MIN_FILTER:
            t->min_filter = (v == GL_NEAREST || v == GL_NEAREST_MIPMAP_NEAREST || v == GL_NEAREST_MIPMAP_LINEAR) ? 0 : 1;
            t->mipmapped = v != GL_NEAREST && v != GL_LINEAR;
            t->mip_linear = v == GL_LINEAR_MIPMAP_LINEAR || v == GL_NEAREST_MIPMAP_LINEAR;
            break;
        case GL_TEXTURE_MAG_FILTER: t->mag_filter = v == GL_NEAREST ? 0 : 1; break;
        case GL_TEXTURE_WRAP_S: t->wrap_s = v == GL_REPEAT; break;
        case GL_TEXTURE_WRAP_T: t->wrap_t = v == GL_REPEAT; break;
        default: break;
    }
    t->params_dirty = true;
}
void fx_glTexParameterf(GLenum target, GLenum p, GLfloat v) {
    if (p == GL_TEXTURE_MAX_ANISOTROPY_EXT) { if (Texture* t = bound_tex(S.active)) { t->aniso = std::max(1.f, v); t->params_dirty = true; } return; }
    fx_glTexParameteri(target, p, static_cast<GLint>(v));
}
// v23.4: a textura vai ser recriada (outro tamanho ou formato): os envios ainda na fila eram da imagem antiga e nao podem cair
// na textura nova (um nivel RGBA8 e outro BC1 no mesmo objeto do OpenGL)
static void drop_pending_uploads(std::uint32_t id) {
    F.uploads.erase(std::remove_if(F.uploads.begin(), F.uploads.end(), [id](const TexUpload& u) { return u.tex == id; }), F.uploads.end());
}
void fx_glTexImage2D(GLenum, GLint level, GLint, GLsizei w, GLsizei h, GLint, GLenum fmt, GLenum, const void* px) {
    Texture* t = bound_tex(S.active);
    if (!t || !B || w <= 0 || h <= 0) return;
    if (used_in_frame.count(t->id)) flush();
    if (level == 0) {
        // nova imagem (ou outro tamanho): recria no backend
        if (t->alive && (t->w != w || t->h != h || t->format != TF_RGBA8)) { drop_pending_uploads(t->id); B->destroy_texture(*t); t->alive = false; }
        t->w = w; t->h = h; t->format = TF_RGBA8;
        int lv = 1, mw = w, mh = h;
        while (mw > 1 || mh > 1) { mw = std::max(1, mw / 2); mh = std::max(1, mh / 2); ++lv; }
        t->levels = lv;
        if (!t->alive) { B->create_texture(*t); t->alive = true; }
    }
    if (!t->alive) return;
    TexUpload u;
    u.tex = t->id; u.level = level; u.w = w; u.h = h; u.full = true;
    to_rgba(fmt, w, h, px, S.unpack, u.rgba);
    F.uploads.push_back(std::move(u));
}
namespace gfx {
// v23.3: um nivel ja comprimido (BC1/BC3/ASTC 4x4). Todos os niveis da textura usam o mesmo formato; o nivel 0 o define.
void tex_image_compressed(int level, int w, int h, int fmt, const void* data, std::size_t bytes) {
    Texture* t = bound_tex(S.active);
    if (!t || !B || w <= 0 || h <= 0 || !data || bytes < tex_format_bytes(fmt, w, h) || !supports_texture_format(fmt)) return;
    if (used_in_frame.count(t->id)) flush();
    if (level == 0) {
        if (t->alive && (t->w != w || t->h != h || t->format != fmt)) { drop_pending_uploads(t->id); B->destroy_texture(*t); t->alive = false; }
        t->w = w; t->h = h; t->format = fmt;
        int lv = 1, mw = w, mh = h;
        while (mw > 1 || mh > 1) { mw = std::max(1, mw / 2); mh = std::max(1, mh / 2); ++lv; }
        t->levels = lv;
        if (!t->alive) { B->create_texture(*t); t->alive = true; }
    }
    if (!t->alive || t->format != fmt) return;
    TexUpload u;
    u.tex = t->id; u.level = level; u.w = w; u.h = h; u.full = true; u.format = fmt;
    const std::uint8_t* p = static_cast<const std::uint8_t*>(data);
    u.rgba.assign(p, p + tex_format_bytes(fmt, w, h));
    F.uploads.push_back(std::move(u));
}
}  // namespace gfx
void fx_glTexSubImage2D(GLenum, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum, const void* px) {
    Texture* t = bound_tex(S.active);
    if (!t || !t->alive || w <= 0 || h <= 0 || t->format != TF_RGBA8) return;   // (comprimida: so imagem inteira)
    if (used_in_frame.count(t->id)) flush();
    TexUpload u;
    u.tex = t->id; u.level = level; u.x = x; u.y = y; u.w = w; u.h = h; u.full = false;
    to_rgba(fmt, w, h, px, S.unpack, u.rgba);
    F.uploads.push_back(std::move(u));
}
void fx_glPixelStorei(GLenum p, GLint v) { if (p == GL_UNPACK_ALIGNMENT) S.unpack = std::max(1, v); else if (p == GL_PACK_ALIGNMENT) S.pack = std::max(1, v); }
void fx_glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum, void* px) {
    flush();
    if (!B || w <= 0 || h <= 0) return;
    std::vector<std::uint8_t> tmp(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
    B->read_pixels(x, y, w, h, tmp.data());
    const int bpp = fmt == GL_RGBA || fmt == GL_BGRA_EXT ? 4 : 3;
    const std::size_t row = (static_cast<std::size_t>(w) * bpp + static_cast<std::size_t>(S.pack) - 1) / static_cast<std::size_t>(S.pack) * static_cast<std::size_t>(S.pack);
    std::uint8_t* o = static_cast<std::uint8_t*>(px);
    for (GLsizei r = 0; r < h; ++r) for (GLsizei c = 0; c < w; ++c) {
        const std::uint8_t* q = &tmp[(static_cast<std::size_t>(r) * static_cast<std::size_t>(w) + static_cast<std::size_t>(c)) * 4];
        std::uint8_t* d = o + static_cast<std::size_t>(r) * row + static_cast<std::size_t>(c) * static_cast<std::size_t>(bpp);
        const bool bgr = fmt == GL_BGR || fmt == GL_BGRA_EXT;
        d[0] = bgr ? q[2] : q[0]; d[1] = q[1]; d[2] = bgr ? q[0] : q[2];
        if (bpp == 4) d[3] = q[3];
    }
}
void fx_glReadBuffer(GLenum) {}
void fx_glLineWidth(GLfloat w) { S.line_width = w; }
void fx_glViewport(GLint x, GLint y, GLsizei w, GLsizei h) { S.viewport[0] = x; S.viewport[1] = y; S.viewport[2] = w; S.viewport[3] = h; }
void fx_glScissor(GLint x, GLint y, GLsizei w, GLsizei h) { S.scissor_box[0] = x; S.scissor_box[1] = y; S.scissor_box[2] = w; S.scissor_box[3] = h; }
void fx_glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { S.clear[0] = r; S.clear[1] = g; S.clear[2] = b; S.clear[3] = a; }
void fx_glClear(GLbitfield m) {
    if (!B) return;
    Cmd c;
    c.type = CMD_CLEAR;
    c.clear_color = (m & GL_COLOR_BUFFER_BIT) != 0;
    c.clear_depth = (m & GL_DEPTH_BUFFER_BIT) != 0;
    std::memcpy(c.clear_rgba, S.clear, 16);
    std::memcpy(c.viewport, S.viewport, sizeof c.viewport);
    std::memcpy(c.scissor, S.scissor_box, sizeof c.scissor);
    c.scissor_on = S.scissor;
    F.cmds.push_back(c);
}
void fx_glBlendFunc(GLenum s, GLenum d) { S.bsrc = blend_factor(s); S.bdst = blend_factor(d); }
void fx_glBlendEquation(GLenum m) { S.beq = m == GL_FUNC_REVERSE_SUBTRACT ? 1 : m == GL_FUNC_SUBTRACT ? 2 : 0; }
void fx_glDepthFunc(GLenum f) { S.dfunc = cmp_func(f); }
void fx_glDepthMask(GLboolean on) { S.dmask = on != 0; }
void fx_glCullFace(GLenum m) { S.cull_face = m == GL_FRONT ? 2 : 1; }
void fx_glFrontFace(GLenum m) { S.front_cw = m == GL_CW; }

void f1_static_array(const void* p, std::size_t bytes) {
    if (!p || !bytes) return;
    StaticReg r; r.bytes = bytes;
    statics[reinterpret_cast<std::uintptr_t>(p)] = r;
}
void f1_forget_static(const void* p) {
    const std::uintptr_t a = reinterpret_cast<std::uintptr_t>(p);
    auto it = statics.find(a);
    if (it == statics.end()) return;
    flush();
    g_static_ok.clear();
    if (it->second.idx_handle && B) B->destroy_static(it->second.idx_handle);
    statics.erase(it);
    for (auto v = static_vbs.begin(); v != static_vbs.end();) {
        bool uses = false;
        for (std::size_t i = 0; i < 6 && i < v->first.size(); ++i) if (i != 1 && v->first[i] == a) uses = true;
        if (uses) { if (B) B->destroy_static(v->second.handle); v = static_vbs.erase(v); } else ++v;
    }
}
