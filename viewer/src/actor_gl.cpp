// v20: desenho dos atores (ver actor_gl.h).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <GL/gl.h>

#include "actor_gl.h"
#include "gfx/gfx.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <unordered_map>
#include <cstring>
#include <cstdlib>

#include "map_render.h"
#include "meshlod.h"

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
#define GL_PRIMARY_COLOR 0x8577
#endif

namespace f3v {

namespace {

void upload_scene(const Scene& s, std::vector<unsigned>& out, float aniso) {
    out.clear();
    for (const Texture& t : s.textures) {
        Image im;
        im.w = t.w; im.h = t.h; im.rgba = t.rgba;
        out.push_back(t.w && t.h ? gl_upload_texture(im, false, aniso) : 0u);
    }
}

std::size_t g_actor_culled = 0;
bool g_actor_cull = true, g_gpu_skin = true, g_lod = true;
ActorGLStats g_stats;

// Niveis de detalhe de uma malha: 100%, ~50% e ~25% dos triangulos. O mesmo modelo aparece em muitos atores: guardado pelo conteudo.
const std::vector<std::uint32_t>* lods_of(const Mesh& m) {
    static std::unordered_map<std::uint64_t, std::array<std::vector<std::uint32_t>, 2>> cache;
    std::uint64_t h = 0xCBF29CE484222325ull; auto mix = [&](const void* p, std::size_t n) { const std::uint8_t* b = static_cast<const std::uint8_t*>(p); for (std::size_t i = 0; i + 4 <= n; i += 4) { std::uint32_t w; std::memcpy(&w, b + i, 4); h = (h ^ w) * 0x100000001B3ull; h ^= h >> 31; } };
    mix(m.pos.data(), m.pos.size() * 4); mix(m.idx.data(), m.idx.size() * 4);
    auto it = cache.find(h);
    if (it == cache.end()) {
        it = cache.emplace(h, std::array<std::vector<std::uint32_t>, 2>{}).first; const std::size_t nt = m.idx.size() / 3;
        if (nt >= 120) { it->second[0] = simplify_mesh(m.pos, m.idx, nt / 2); it->second[1] = simplify_mesh(m.pos, it->second[0], nt / 4); }
    }
    return it->second.data();
}
void build_gpu(const Scene& s, ActorGpuPart& g) {
    gfx::skin_mesh_destroy(g.mesh); g.m.assign(s.meshes.size(), {});
    std::vector<gfx::Vtx> vb; std::vector<std::uint32_t> ib; std::vector<float> pos, nrm;
    for (std::size_t i = 0; i < s.meshes.size(); ++i) {
        const Mesh& m = s.meshes[i]; ActorGpuMesh& o = g.m[i]; const std::uint32_t nv = m.nv(); if (!nv || m.idx.empty() || m.nrm.size() < static_cast<std::size_t>(nv) * 3) continue;
        const bool sk = m.has_skin && !s.joints.empty() && s.joint_skin.size() == s.joints.size();
        // os ossos que a malha usa; o ultimo lugar da tabela e "parado" (osso sem junta, vertice sem peso)
        int mx = -1; if (sk) for (std::uint32_t k = 0; k < nv * 4; ++k) if (m.weights[k] > 0) mx = std::max(mx, static_cast<int>(m.joints[k]));
        if (mx + 2 > gfx::kSkinBones) continue;                        // ossos demais: esta malha fica na CPU
        bool bad = false; for (std::uint32_t k : m.idx) bad |= k >= nv; if (bad) continue;
        o.bones = mx + 1; o.base = static_cast<std::uint32_t>(vb.size()); vb.resize(vb.size() + nv);
        const Material* mat = (m.material >= 0 && static_cast<std::size_t>(m.material) < s.materials.size()) ? &s.materials[static_cast<std::size_t>(m.material)] : nullptr;
        const bool valpha = mat && mat->shader.find("VERTEX_ALPHA") != std::string::npos && m.col.size() >= static_cast<std::size_t>(nv) * 4;
        for (std::uint32_t v = 0; v < nv; ++v) {
            gfx::Vtx& t = vb[o.base + v]; std::memset(&t, 0, sizeof t);
            for (std::uint32_t c = 0; c < 3; ++c) { t.pos[c] = m.pos[v * 3 + c]; t.nrm[c] = m.nrm[v * 3 + c]; }
            if (m.uv.size() >= static_cast<std::size_t>(nv) * 2) { t.uv0[0] = m.uv[v * 2]; t.uv0[1] = m.uv[v * 2 + 1]; }
            t.col[0] = t.col[1] = t.col[2] = 255; t.col[3] = static_cast<std::uint8_t>(valpha ? std::clamp(m.col[v * 4 + 3], 0.f, 1.f) * 255.f + 0.5f : 255.f);
            int bi[4] = {o.bones, o.bones, o.bones, o.bones}; float bw[4] = {1, 0, 0, 0};
            if (sk) { float real = 0; for (std::uint32_t k = 0; k < 4; ++k) { const float w = m.weights[v * 4 + k]; bw[k] = std::max(0.f, w); if (w > 0) { bi[k] = static_cast<int>(m.joints[v * 4 + k]); if (s.bone_to_joint(static_cast<int>(i), bi[k]) >= 0) real += w; } } if (real <= 1e-6f) { bw[0] = 1; bw[1] = bw[2] = bw[3] = 0; bi[0] = o.bones; } }
            gfx::pack_bones(t, bi, bw);
        }
        const std::vector<std::uint32_t>* low = lods_of(m);
        for (int l = 0; l < 3; ++l) { const std::vector<std::uint32_t>& x = l == 0 || low[l - 1].empty() ? m.idx : low[l - 1]; if (l && low[l - 1].empty()) { o.first[l] = o.first[0]; o.count[l] = o.count[0]; continue; } o.first[l] = static_cast<std::uint32_t>(ib.size()); o.count[l] = static_cast<std::uint32_t>(x.size()); ib.insert(ib.end(), x.begin(), x.end()); }
        o.ok = true;
        // o quanto a malha passa da caixa das juntas (para saber se aparece sem deformar na CPU)
        if (!s.joint_world.empty()) { s.skin(static_cast<int>(i), pos, nrm); float jb[6] = {1e30f, 1e30f, 1e30f, -1e30f, -1e30f, -1e30f}; for (const auto& w : s.joint_world) for (int c = 0; c < 3; ++c) { jb[c] = std::min(jb[c], w.m[12 + c]); jb[3 + c] = std::max(jb[3 + c], w.m[12 + c]); } for (std::size_t v = 0; v + 2 < pos.size(); v += 3) for (std::size_t c = 0; c < 3; ++c) o.reach = std::max({o.reach, jb[c] - pos[v + c], pos[v + c] - jb[3 + c]}); }
        else { for (std::size_t v = 0; v < m.pos.size(); ++v) o.reach = std::max(o.reach, std::fabs(m.pos[v] * s.mesh_scale)); }
    }
    if (!ib.empty()) g.mesh = gfx::skin_mesh_create(vb, ib);
    if (!g.mesh.vb) g.m.clear();
}
void fill_bones(const Scene& s, std::size_t mesh, int bones, gfx::SkinBlock& b) {
    const float ms = s.mesh_scale;
    for (int j = 0; j <= bones; ++j) {
        const int q = j < bones ? s.bone_to_joint(static_cast<int>(mesh), j) : -1; float (*r)[4] = &b.rows[j * 3];
        for (int c = 0; c < 3; ++c) for (int k = 0; k < 4; ++k) { const float v = q >= 0 ? s.joint_skin[static_cast<std::size_t>(q)].m[k * 4 + c] : (k == c ? 1.f : 0.f); r[c][k] = k < 3 ? v * ms : v; }
    }
}
void draw_part(const ActorPart& p, const std::vector<unsigned>& tex, const ActorGpuPart& G, const float model[16], const ActorLight& L, bool blend_pass) {
    const Scene& s = p.scene;
    // luz no espaco do modelo: inversa da rotacao (a matriz tem escala uniforme, entao a transposta da parte 3x3 normalizada)
    const float k = std::sqrt(model[0] * model[0] + model[1] * model[1] + model[2] * model[2]);
    float l[3] = {0, 0, 0};
    if (k > 1e-6f) for (int c = 0; c < 3; ++c) l[c] = -(model[c * 4 + 0] * L.dir[0] + model[c * 4 + 1] * L.dir[1] + model[c * 4 + 2] * L.dir[2]) / k;
    const float ll = std::sqrt(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
    if (ll > 1e-6f) for (float& x : l) x /= ll;
    // com o espelho do Z na matriz, o determinante e negativo: o sentido dos triangulos inverte
    const float det = model[0] * (model[5] * model[10] - model[9] * model[6]) - model[4] * (model[1] * model[10] - model[9] * model[2]) + model[8] * (model[1] * model[6] - model[5] * model[2]);
    (void)det;
    glPushMatrix();
    glMultMatrixf(model);
    std::vector<float> pos, nrm, col;
    static gfx::SkinBlock sb;
    float jb[6] = {1e30f, 1e30f, 1e30f, -1e30f, -1e30f, -1e30f};
    for (const auto& w : s.joint_world) for (int c = 0; c < 3; ++c) { jb[c] = std::min(jb[c], static_cast<float>(w.m[12 + c])); jb[3 + c] = std::max(jb[3 + c], static_cast<float>(w.m[12 + c])); }
    const bool joints = !s.joint_world.empty(); if (!joints) for (float& x : jb) x = 0;
    // v24.1: nivel de detalhe pelo tamanho do modelo na tela (em pixels): ate 160 = metade dos triangulos, ate 80 = um quarto
    int lod = 0;
    if (g_lod && joints) { const float c[3] = {(jb[0] + jb[3]) * 0.5f, (jb[1] + jb[4]) * 0.5f, (jb[2] + jb[5]) * 0.5f}; const float px = std::max({jb[3] - jb[0], jb[4] - jb[1], jb[5] - jb[2]}) * gfx::pixels_per_unit(c); lod = px < 80 ? 2 : px < 160 ? 1 : 0; }
    for (std::size_t i = 0; i < s.meshes.size(); ++i) {
        if (i < p.hidden.size() && p.hidden[i]) continue;
        const Mesh& m = s.meshes[i];
        const Material* mat = (m.material >= 0 && static_cast<std::size_t>(m.material) < s.materials.size()) ? &s.materials[static_cast<std::size_t>(m.material)] : nullptr;
        // tipo de sombreamento pelo id do material (o mesmo esquema dos mapas): *_2X = textura x luz x 2,
        // *VERTEX_ALPHA* = transparencia pela cor de vertice (misturado), *IMAGE_ALPHA* = recorte pelo alfa da textura
        const std::string sh = mat ? mat->shader : std::string();
        const bool x2 = sh.find("_2X") != std::string::npos;
        const bool valpha = sh.find("VERTEX_ALPHA") != std::string::npos;
        const bool blend = (mat && mat->alpha_mode != 0) || valpha;
        if (blend != blend_pass && L.mode == 0) continue;               // v23: nos modos de efeito desenha tudo numa passada
        // v24: fora da camera nao deforma nem envia. Antes de deformar, a caixa vem dos ossos + a maior distancia vista entre vertice e ossos
        // desta malha (medida na 1a vez, com folga); depois confere com os vertices de verdade.
        static std::unordered_map<const void*, float> reach;
        const auto rk = joints ? reach.find(&m) : reach.end();
        int vis = 3;
        if (g_actor_cull && rk != reach.end()) {
            const float e = rk->second * 1.4f + 0.5f; const float a[3] = {jb[0] - e, jb[1] - e, jb[2] - e}, z[3] = {jb[3] + e, jb[4] + e, jb[5] + e};
            vis = gfx::box_visible(a, z); if (!vis) { ++g_actor_culled; continue; }
        }
        // v24.1: na placa (os 2 tipos de luz e os efeitos); a CPU fica so para malha com ossos demais ou GpuSkinning=0
        const bool gpu = g_gpu_skin && i < G.m.size() && G.m[i].ok;
        if (gpu) {
            const float e = G.m[i].reach * 1.4f + 0.5f; const float a[3] = {jb[0] - e, jb[1] - e, jb[2] - e}, z[3] = {jb[3] + e, jb[4] + e, jb[5] + e};
            vis = g_actor_cull ? gfx::box_visible(a, z) : 3; if (!vis || (blend_pass && !(vis & 1))) { ++g_actor_culled; continue; }
            pos.clear(); nrm.clear(); ++g_stats.gpu;
        } else { s.skin(static_cast<int>(i), pos, nrm); ++g_stats.cpu; }
        if (g_actor_cull && !pos.empty()) {
            float vb[6] = {1e30f, 1e30f, 1e30f, -1e30f, -1e30f, -1e30f};
            for (std::size_t v = 0; v + 2 < pos.size(); v += 3) for (std::size_t c = 0; c < 3; ++c) { vb[c] = std::min(vb[c], pos[v + c]); vb[3 + c] = std::max(vb[3 + c], pos[v + c]); }
            if (joints) { float e = 0; for (int c = 0; c < 3; ++c) e = std::max({e, jb[c] - vb[c], vb[3 + c] - jb[3 + c]}); float& r = reach[&m]; r = std::max(r, e); }
            vis = gfx::box_visible(vb, vb + 3); if (!vis || (blend_pass && !(vis & 1))) { ++g_actor_culled; continue; }
        }
        gfx::set_shadow_only(!(vis & 1));
        const std::uint32_t nv = gpu ? 0 : m.nv();
        col.resize(static_cast<std::size_t>(nv) * 4);
        const float* mc = mat ? mat->color : nullptr;
        const bool rt = L.realtime && !L.override_color && L.mode == 0;   // v23.1: o shader faz a luz (sol, sombra, luzes pontuais)
        for (std::uint32_t v = 0; v < nv && rt; ++v) {
            for (int c = 0; c < 3; ++c) col[v * 4 + static_cast<std::uint32_t>(c)] = mc ? mc[c] : 1.f;
            float a = (mc && mat->alpha_mode != 0) ? mc[3] : 1.f;
            if (valpha && m.col.size() >= static_cast<std::size_t>(nv) * 4) a *= m.col[v * 4 + 3];
            col[v * 4 + 3] = a;
        }
        for (std::uint32_t v = 0; v < nv && !rt; ++v) {
            const float d = std::max(0.f, nrm[v * 3] * l[0] + nrm[v * 3 + 1] * l[1] + nrm[v * 3 + 2] * l[2]);
            for (int c = 0; c < 3; ++c) {
                // D3D: material ambiente 0,5 x luz ambiente + material difuso x luz x N.L (medido nos B3D: difusa 1, ambiente 0,5);
                // nos materiais *_2X o resultado ainda e multiplicado por 2 (RGB_SCALE 2 abaixo)
                const float md = mc ? mc[c] : 1.f;
                col[v * 4 + static_cast<std::uint32_t>(c)] = L.override_color ? L.color[c] : std::min(1.f, 0.5f * L.ambient[c] + md * L.diffuse[c] * d);
            }
            float a = (mc && mat->alpha_mode != 0) ? mc[3] : 1.f;
            if (valpha && m.col.size() >= static_cast<std::size_t>(nv) * 4) a *= m.col[v * 4 + 3];
            col[v * 4 + 3] = L.override_color ? a * L.color[3] : a;
        }
        if (gpu) {
            for (int c = 0; c < 3; ++c) {
                const float md = mc ? mc[c] : 1.f; sb.light[c] = l[c];
                sb.amb[c] = rt ? md : L.override_color ? L.color[c] : 0.5f * L.ambient[c]; sb.diff[c] = rt || L.override_color ? 0.f : md * L.diffuse[c];
            }
            sb.alpha[0] = ((mc && mat->alpha_mode != 0) ? mc[3] : 1.f) * (L.override_color ? L.color[3] : 1.f);
        }
        const unsigned t = (mat && mat->texture >= 0 && static_cast<std::size_t>(mat->texture) < tex.size()) ? tex[static_cast<std::size_t>(mat->texture)] : 0u;
        if (t) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, t);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
            // v23: modelo de efeito com a cor do .veg (UseColor): a textura so da a FORMA (alfa) e a cor vem do efeito. O anel da selecao
            // (Disc_select_*) tem RGB preto e o desenho no alfa: multiplicando, ele sumia (somando) ou ficava preto
            // (efeito somando: RGB = cor do efeito x ALFA da textura, e a soma usa GL_ONE: o formato do anel sai do alfa)
            const bool fx_shape = L.override_color && L.mode != 0;
            glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
            glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
            glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, fx_shape ? GL_SRC_ALPHA : GL_SRC_COLOR);
            glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR);
            glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
            // v23.5: so os materiais *IMAGE_ALPHA* recortam pelo alfa da textura (cabelo, barba). Os outros (BASE_2X etc.) IGNORAM o alfa,
            // como o D3D do original: a textura da porta do Vault (VL_Vault13_Door) tem alfa 0 e o corte em 0,5 apagava a folha inteira
            // (as portas pareciam sempre abertas; no original sao paineis cinza).
            const bool tex_alpha = sh.empty() || sh.find("IMAGE_ALPHA") != std::string::npos || L.mode != 0;
            glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, tex_alpha ? GL_MODULATE : GL_REPLACE);
            glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, tex_alpha ? GL_TEXTURE : GL_PRIMARY_COLOR);
            glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
            glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_ALPHA, GL_PRIMARY_COLOR);
            glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_ALPHA, GL_SRC_ALPHA);
            glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, (x2 && !rt) ? 2.f : 1.f);     // o x2 do original compensa a luz de 0..0,5 (no PBR nao)
        } else {
            glDisable(GL_TEXTURE_2D);
            if (gpu && !rt && x2) for (int c = 0; c < 3; ++c) { sb.amb[c] *= 2.f; sb.diff[c] *= 2.f; }
            if (!rt) for (std::uint32_t v = 0; v < nv; ++v) for (int c = 0; c < 3; ++c) col[v * 4 + static_cast<std::uint32_t>(c)] = std::min(1.f, col[v * 4 + static_cast<std::uint32_t>(c)] * (x2 ? 2.f : 1.f));
        }
        if (gpu) {
            const ActorGpuMesh& q = G.m[i]; const int lv = std::min(2, vis & 1 ? lod : lod + (g_lod ? 1 : 0));      // so a sombra aparece: um nivel a menos
            fill_bones(s, i, q.bones, sb); gfx::draw_skinned(G.mesh, q.first[lv], q.count[lv], q.base, sb); ++g_stats.lod[lv]; g_stats.tris += q.count[lv] / 3; continue;
        }
        ++g_stats.lod[0]; g_stats.tris += m.idx.size() / 3;
        if (rt) { glEnableClientState(GL_NORMAL_ARRAY); glNormalPointer(GL_FLOAT, 0, nrm.data()); }
        else glDisableClientState(GL_NORMAL_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, pos.data());
        glColorPointer(4, GL_FLOAT, 0, col.data());
        if (!m.uv.empty()) { glEnableClientState(GL_TEXTURE_COORD_ARRAY); glTexCoordPointer(2, GL_FLOAT, 0, m.uv.data()); }
        else glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(m.idx.size()), GL_UNSIGNED_INT, m.idx.data());
    }
    glPopMatrix();
}

}  // namespace

void actor_gl_upload(const Actor& a, ActorGL& g, float aniso) {
    actor_gl_release(g);
    g.part_tex.resize(a.parts.size());
    for (std::size_t i = 0; i < a.parts.size(); ++i) upload_scene(a.parts[i].scene, g.part_tex[i], aniso);
    if (a.has_weapon) upload_scene(a.weapon.scene, g.weapon_tex, aniso);
    const auto t0 = std::chrono::steady_clock::now();
    g.part_gpu.resize(a.parts.size()); for (std::size_t i = 0; i < a.parts.size(); ++i) build_gpu(a.parts[i].scene, g.part_gpu[i]);      // v24.1
    if (a.has_weapon) build_gpu(a.weapon.scene, g.weapon_gpu);
    g_stats.build_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    g.uploaded = true;
}

void actor_gl_release(ActorGL& g) {
    for (auto& v : g.part_tex) for (unsigned t : v) if (t) { GLuint id = t; glDeleteTextures(1, &id); }
    for (unsigned t : g.weapon_tex) if (t) { GLuint id = t; glDeleteTextures(1, &id); }
    for (ActorGpuPart& p : g.part_gpu) gfx::skin_mesh_destroy(p.mesh); gfx::skin_mesh_destroy(g.weapon_gpu.mesh); g.part_gpu.clear(); g.weapon_gpu.m.clear();
    g.part_tex.clear();
    g.weapon_tex.clear();
    g.uploaded = false;
}

void actor_gl_draw(const Actor& a, const ActorGL& g, const ActorLight& L, bool blend_pass) {
    if (!g.uploaded) return;
    const auto t0 = std::chrono::steady_clock::now();
    gl_single_texture_unit();
    // v21: matriz de textura identidade (defesa: nenhum estado de outro desenho pode deslocar as UVs dos personagens)
    glMatrixMode(GL_TEXTURE); glLoadIdentity(); glMatrixMode(GL_MODELVIEW);
    glDisable(GL_LIGHTING);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);                              // dupla face: cabelos/barbas sao folhas, e os espelhos (Z do modelo, X da projecao) se anulam
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    if (L.mode == 1) { glEnable(GL_BLEND); glBlendFunc(L.override_color ? GL_ONE : GL_SRC_ALPHA, GL_ONE); glDepthMask(GL_FALSE); glDisable(GL_ALPHA_TEST); }          // v23: efeito somando
    else if (L.mode == 2) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE); glDisable(GL_ALPHA_TEST); }
    else if (blend_pass) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE); glDisable(GL_ALPHA_TEST); }
    else { glDisable(GL_BLEND); glDepthMask(GL_TRUE); glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f); }
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    float m[16];
    if (L.matrix) std::memcpy(m, L.matrix, sizeof m); else a.model_matrix(m);
    for (std::size_t i = 0; i < a.parts.size() && i < g.part_tex.size(); ++i) draw_part(a.parts[i], g.part_tex[i], g.part_gpu[i], m, L, blend_pass);
    if (a.has_weapon) { float w[16]; a.weapon_matrix(w); draw_part(a.weapon, g.weapon_tex, g.weapon_gpu, w, L, blend_pass); }
    gfx::set_shadow_only(false);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 1.f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1, 1, 1, 1);
    g_stats.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void actor_gl_set_gpu(bool skinning, bool lod) { g_gpu_skin = skinning; g_lod = lod; }      // v24.1
ActorGLStats actor_gl_take_stats() { const ActorGLStats r = g_stats; g_stats = {}; return r; }
void actor_gl_set_culling(bool on) { g_actor_cull = on; }           // v24
std::size_t actor_gl_take_culled() { const std::size_t n = g_actor_culled; g_actor_culled = 0; return n; }

}  // namespace f3v
