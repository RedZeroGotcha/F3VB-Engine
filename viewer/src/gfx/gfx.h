// v23.1: a parte grafica do F3VB que o JOGO enxerga (alem do "GL/gl.h" de funcao fixa).
// - escolha da API (OpenGL 4.6, OpenGL ES 3, Vulkan, Direct3D 12) e a janela nativa: init / shutdown / present;
// - o que o OpenGL 1.x nao diz e a luz de verdade precisa: onde esta a camera (set_camera), o tipo do proximo desenho (set_draw_kind:
//   mapa, personagem, efeito, interface) e a montagem da luz do quadro (sol, ceu, luzes pontuais, sombras: set_lights);
// - o material (rugosidade/metalico) do proximo desenho, para o PBR.
#pragma once
#include <string>
#include <vector>

#include "gfx_internal.h"

namespace gfx {

enum class Api { GL = 0, GLES = 1, Vulkan = 2, D3D12 = 3 };
const char* api_key(Api a);                // "gl46", "gles32", "vulkan", "d3d12" (o valor do F3VB.ini)
bool api_from_key(const std::string& k, Api& out);
bool api_available(Api a);                 // compilado nesta plataforma (nao garante que a placa aceite)

bool init(Api api, const InitParams& p, std::string& err);
bool init_with(Backend* b, Api api, const InitParams& p, std::string& err);   // testes: um backend proprio (a frente fica dona dele)
void shutdown();
bool ready();
Api api();
const char* backend_name();
std::string backend_info();
int msaa();
int max_msaa();                            // v24
void set_render_scale(float s);            // v24: 0,4..1: so a cena 3D (Vulkan e, desde o v24.1, Direct3D 12)
float render_scale();
std::string driver_version();              // v24: "" no Direct3D 12
// v24: a caixa (no espaco do objeto) aparece? bit 1 = na camera, bit 2 = pode fazer sombra no que aparece. Usa as matrizes atuais.
int box_visible(const float mn[3], const float mx[3]);
// v24.1: personagens animados pela placa: vertices e indices fixos (create), e o desenho so manda os ossos
struct SkinMesh { std::uint64_t vb = 0, ib = 0; std::uint32_t verts = 0, indices = 0; };
SkinMesh skin_mesh_create(const std::vector<Vtx>& v, const std::vector<std::uint32_t>& idx);
void skin_mesh_destroy(SkinMesh& m);
void draw_skinned(const SkinMesh& m, std::uint32_t first_index, std::uint32_t count, std::uint32_t base_vertex, const SkinBlock& b);
void pack_bones(Vtx& v, const int idx[4], const float w[4]);     // idx 0..63; os pesos sao normalizados
float pixels_per_unit(const float p[3]);   // v24.1: quantos pixels da cena ocupa 1 unidade do objeto no ponto p (matrizes atuais)
void set_shadow_only(bool on);             // v24: os proximos desenhos so entram na passada de sombra
void resize(int w, int h);
void present();                            // o SwapBuffers do jogo
void set_vsync(bool on);
float max_anisotropy();
// v23.3: texturas comprimidas (blocos prontos do texcomp.h) na textura ligada com glBindTexture, como o glCompressedTexImage2D
bool supports_texture_format(int fmt);     // TexFormat (gfx_internal.h)
void tex_image_compressed(int level, int w, int h, int fmt, const void* data, std::size_t bytes);

// ---- para a luz de verdade e as sombras
void set_draw_kind(int kind);              // DrawKind (gfx_internal.h); vale ate a proxima chamada
void set_log(void (*fn)(const char*));     // v23.4: avisos da frente grafica (desenhos descartados) vao para o log do jogo
std::size_t bad_draws();                   // v23.4: quantos desenhos fora dos buffers foram descartados
void set_camera(const float view[16], const float eye[3]);   // a matriz de camera (mundo -> olho) do quadro
void set_material(float roughness, float metallic, float emissive = 0.f);
struct LightRig {
    bool realtime = false;                 // false = luz original (lightmap pre-renderizado), true = luz dinamica + PBR
    bool shadows = true;
    int shadow_size = 2048;
    float sun_dir[3] = {0.4f, 0.8f, 0.3f}; // direcao PARA o sol
    float sun_color[3] = {1, 0.95f, 0.85f};
    float sun_intensity = 2.2f;
    float sky[3] = {0.35f, 0.38f, 0.42f}, ground[3] = {0.18f, 0.16f, 0.14f};
    float focus[3] = {0, 0, 0};            // centro da area com sombra (o foco da camera)
    float shadow_radius = 60.f;            // meia largura da area com sombra (unidades do mapa)
    float exposure = 1.f;
    std::vector<PointLight> points;        // as mais perto do foco entram (ate kMaxPointLights)
};
void set_lights(const LightRig& rig);
const LightRig& lights();

struct Stats { std::size_t culled = 0, tris = 0, merged = 0; std::size_t draws = 0, verts = 0, shadow_draws = 0, executes = 0, textures = 0, pipelines = 0; };
Stats last_stats();
void note_pipelines(std::size_t n);        // os backends contam os objetos de pipeline

}  // namespace gfx
