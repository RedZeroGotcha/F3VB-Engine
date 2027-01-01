// v23.1: o que a FRENTE grafica (gl1_front.cpp) entrega aos BACKENDS (backend_gl.cpp, backend_vk.cpp, backend_d3d12.cpp).
//
// A frente recebe as chamadas de OpenGL de funcao fixa do jogo, guarda o estado e GRAVA o quadro: cada desenho vira um Cmd com
// - o estado de pipeline (mistura, profundidade, face, primitiva) numa chave compacta (PipeKey);
// - os uniformes do desenho (matrizes, unidades de textura, teste de alfa, neblina, material) num bloco DrawUniforms;
// - os vertices num formato unico (Vtx) e indices de 32 bits, num "arena" do quadro ou num buffer fixo (blocos do mapa).
// O backend executa a lista (execute) quando o jogo troca o quadro (present) ou precisa ler a imagem (glReadPixels).
// Com a iluminacao em tempo real ligada, o backend faz antes a passada de SOMBRA (profundidade vista do sol) com os desenhos de
// mundo/personagem e depois a passada normal, em que o shader faz PBR + sol com sombra + luzes pontuais no lugar do lightmap.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gfx {
void log_line(const char* t);   // v23.4: linha no log do jogo (gl1_front.cpp)


// vertice unico de todos os desenhos (44 bytes)
struct Vtx {
    float pos[3];
    float nrm[3];          // (0,0,0) = sem normal (a frente marca has_normal no desenho)
    float uv0[2];
    float uv1[2];
    std::uint8_t col[4];   // RGBA 0..255
};
static_assert(sizeof(Vtx) == 44, "Vtx precisa ter 44 bytes");

// fontes/operandos/funcoes do COMBINE de cada unidade de textura (os mesmos codigos nos shaders)
enum CombSrc { SRC_TEXTURE = 0, SRC_PREVIOUS = 1, SRC_PRIMARY = 2, SRC_CONSTANT = 3 };
enum CombOp { OP_COLOR = 0, OP_ONE_MINUS_COLOR = 1, OP_ALPHA = 2, OP_ONE_MINUS_ALPHA = 3 };
enum CombFunc { FN_MODULATE = 0, FN_REPLACE = 1, FN_ADD = 2, FN_OFF = 3 };

// tipo do desenho, dito pelo jogo (gfx::set_draw_kind): decide quem faz sombra e quem recebe a luz de verdade
enum DrawKind { KIND_UI = 0, KIND_WORLD = 1, KIND_ACTOR = 2, KIND_EFFECT = 3, KIND_OVERLAY = 4 };

// uniformes de um desenho (std140: so vec4/mat4/ivec4). 400 bytes; o backend alinha cada copia a 512.
struct DrawUniforms {
    float mvp[16];
    float mv[16];
    float world[16];              // objeto -> mundo (inversa da camera * modelview), para luz e sombra
    float texgen_s[4], texgen_t[4];
    std::int32_t u0[4];           // unidade 0: ligada, funcao RGB, funcao alfa, escala RGB x100
    std::int32_t u0s[4];          // fonte0 RGB, operando0 RGB, fonte1 RGB, operando1 RGB
    std::int32_t u0a[4];          // fonte0 alfa, operando0 alfa, fonte1 alfa, operando1 alfa
    std::int32_t u1[4];
    std::int32_t u1s[4];
    std::int32_t u1a[4];
    std::int32_t misc[4];         // teste de alfa (0 sempre..6), texgen ligado, tipo (DrawKind), tem normal
    float alpha_fog[4];           // referencia do alfa, neblina ligada, inicio, fim
    float fog_color[4];
    float material[4];            // rugosidade, metalico, luz em tempo real neste desenho (0/1), emissivo
};
static_assert(sizeof(DrawUniforms) % 16 == 0, "DrawUniforms em blocos de 16 bytes");

// v24.1: animacao na placa. O vertice do personagem fica fixo na placa (pose de repouso) e o shader aplica os ossos. No Vtx, uv1 leva
// os ossos: uv1[0] = 4 indices de 6 bits, uv1[1] = 3 pesos de 8 bits (o 4o e o resto), como numeros inteiros exatos no float.
constexpr int kSkinBones = 64;
struct SkinBlock {
    float light[4] = {0, 0, 0, 0};            // direcao PARA a luz no espaco do modelo (iluminacao original, por vertice)
    float amb[4] = {1, 1, 1, 1}, diff[4] = {0, 0, 0, 0};   // cor = min(1, amb + diff * N.L)
    float alpha[4] = {1, 0, 0, 0};            // x: alfa do material
    float rows[kSkinBones * 3][4];            // 3 linhas de cada matriz de osso
};
static_assert(sizeof(SkinBlock) == 3136);
constexpr std::size_t kSkinStride = 3328;     // alinhado a 256
struct PointLight { float pos[3]; float radius; float color[3]; float intensity; };
constexpr int kMaxPointLights = 16;

// uniformes do quadro (luz e sombra), um por execucao
struct FrameUniforms {
    float light_vp[16];           // mundo -> espaco do mapa de sombra
    float sun_dir[4];             // direcao PARA o sol (normalizada), w = ligado
    float sun_color[4];           // cor x intensidade, w = sombras ligadas
    float sky[4], ground[4];      // ambiente hemisferico (ceu / chao)
    float eye[4];                 // posicao da camera no mundo
    float shadow[4];              // 1/tamanho do mapa, vies, raio do filtro, exposicao
    std::int32_t counts[4];       // luzes pontuais, tempo real ligado, depuracao, -
    PointLight points[kMaxPointLights];
};

// estado de pipeline: o que muda o objeto de pipeline no Vulkan/D3D12 (o resto vai nos uniformes)
struct PipeKey {
    std::uint8_t blend = 0, src = 0, dst = 0, eq = 0;          // src/dst: BlendFactor abaixo; eq: 0 soma, 1 subtrai invertido, 2 subtrai
    std::uint8_t depth_test = 0, depth_write = 1, depth_func = 0; // depth_func: 0 menor, 1 menor/igual, 2 igual, 3 maior, 4 sempre, 5 maior/igual
    std::uint8_t cull = 0, front_cw = 0;                         // cull: 0 nenhuma, 1 tras, 2 frente
    std::uint8_t topology = 0;                                   // 0 triangulos, 1 linhas
    std::uint8_t wire = 0, offset = 0;                           // aramado (so GL desktop), deslocamento de profundidade
    std::uint8_t color_write = 1;
    // v24 (so o Vulkan usa): qual shader basta para este desenho (0 completo com PBR, 1 funcao fixa, 2 interface) e se ha teste de alfa
    std::uint8_t shader = 0, atest = 1, skin = 0;     // skin (v24.1): 1 = o vertice passa pelos ossos
    std::uint64_t value() const {
        std::uint64_t v = 0;
        const std::uint8_t b[] = {blend, src, dst, eq, depth_test, depth_write, depth_func, cull, front_cw, topology, wire, offset, color_write, shader, atest, skin};
        for (std::uint8_t x : b) v = v * 16 + (x & 15);
        return v;
    }
};
enum BlendFactor { BF_ZERO = 0, BF_ONE, BF_SRC_COLOR, BF_ONE_MINUS_SRC_COLOR, BF_SRC_ALPHA, BF_ONE_MINUS_SRC_ALPHA, BF_DST_COLOR, BF_ONE_MINUS_DST_COLOR,
                   BF_DST_ALPHA, BF_ONE_MINUS_DST_ALPHA };

// v23.3: formato da textura na placa. RGBA8 = 4 bytes/pixel; os outros sao blocos 4x4 ja comprimidos pelo jogo (texcomp.h):
// BC1/BC3 (DXT1/DXT5) no PC e ASTC 4x4 no Android. O backend diz quais aceita (supports_format).
enum TexFormat : int { TF_RGBA8 = 0, TF_BC1 = 1, TF_BC3 = 2, TF_ASTC4x4 = 3 };
inline std::size_t tex_format_bytes(int f, int w, int h) {
    const std::size_t b = static_cast<std::size_t>((w + 3) / 4) * static_cast<std::size_t>((h + 3) / 4);
    return f == TF_BC1 ? b * 8 : (f == TF_BC3 || f == TF_ASTC4x4) ? b * 16 : static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4;
}

// textura (o id e o do glGenTextures do jogo)
struct Texture {
    std::uint32_t id = 0;
    int format = TF_RGBA8;                   // v23.3
    int w = 0, h = 0, levels = 0;
    int min_filter = 1, mag_filter = 1;      // 0 perto, 1 linear
    bool mip_linear = true, mipmapped = false;
    bool wrap_s = true, wrap_t = true;       // true = repetir, false = prender na borda
    float aniso = 1.f;
    bool alive = false, params_dirty = true;
    std::uint64_t handle = 0;                // do backend
    void* backend_data = nullptr;
};

// uma subida de textura pendente (feita antes dos desenhos do mesmo execute)
// v23.3: format != TF_RGBA8 = `rgba` traz os blocos comprimidos do nivel inteiro (tex_format_bytes)
struct TexUpload { std::uint32_t tex = 0; int level = 0, x = 0, y = 0, w = 0, h = 0; bool full = true; int format = TF_RGBA8; std::vector<std::uint8_t> rgba; };

enum CmdType { CMD_DRAW = 0, CMD_CLEAR = 1 };
struct Cmd {
    CmdType type = CMD_DRAW;
    PipeKey key;
    std::uint32_t uni = 0;                   // indice em Frame::draws
    std::uint32_t first_index = 0, index_count = 0;
    std::int32_t base_vertex = 0;
    std::uint64_t vbuf = 0, ibuf = 0;        // 0 = arena do quadro; senao buffer fixo do backend
    std::uint32_t tex[2] = {0, 0};           // 0 = sem textura (o shader nao amostra)
    int viewport[4] = {0, 0, 0, 0};
    int scissor[4] = {0, 0, 0, 0};
    bool scissor_on = false;
    float line_width = 1.f;
    float depth_bias[2] = {0, 0};            // fator, unidades
    int kind = KIND_UI;
    std::uint32_t skin = 0;                  // v24.1: com key.skin = 1, indice em Frame::skins
    bool casts_shadow = false;
    bool main = true;                        // v24: false = fora da camera; so entra na passada de sombra
    // limpar
    bool clear_color = false, clear_depth = false;
    float clear_rgba[4] = {0, 0, 0, 1};
};

struct Frame {
    std::vector<Vtx> verts;                  // arena
    std::vector<std::uint32_t> indices;
    std::vector<DrawUniforms> draws;
    std::vector<SkinBlock> skins;            // v24.1
    std::vector<Cmd> cmds;
    std::vector<TexUpload> uploads;
    FrameUniforms light{};
    bool realtime = false, shadows = false;
    int shadow_size = 2048;
    bool first = true, last = false;         // v24: primeira / ultima execucao deste quadro (o backend nao precisa recarregar nem guardar o que ninguem vai ler)
    void clear() { verts.clear(); indices.clear(); draws.clear(); skins.clear(); cmds.clear(); uploads.clear(); }
};

struct InitParams {
    int width = 1280, height = 800;
    int msaa = 0;                             // pedido
    bool vsync = true;
    bool validation = false;                  // camadas de validacao (Vulkan) / debug layer (D3D12)
    float render_scale = 1.f;                 // v24: resolucao da cena 3D (a interface continua na resolucao da tela)
    bool depth16 = false;                     // v24: profundidade de 16 bits (aparelhos fracos)
    int present_mode = 0;                     // v24: 0 automatico, 1 copia (blit), 2 desenho (triangulo de tela cheia)
    bool prerotate = false;                   // v24: Android: a propria imagem ja sai girada (tira a rotacao do compositor)
    // janela nativa (do platform_*)
    void* hwnd = nullptr; void* hinstance = nullptr;           // Windows
    void* x11_display = nullptr; unsigned long x11_window = 0; // Linux
    void* android_window = nullptr;                            // Android (ANativeWindow*)
    void* (*android_window_now)() = nullptr;                   // Android: a janela atual (o app vai para o fundo e volta com outra)
    unsigned (*android_window_gen)() = nullptr;                // Android: muda a cada troca de janela
};

class Backend {
public:
    virtual ~Backend() = default;
    virtual bool init(const InitParams& p, std::string& err) = 0;
    virtual void shutdown() = 0;
    virtual void resize(int w, int h) = 0;
    virtual void create_texture(Texture& t) = 0;               // depois de saber w/h/levels (primeiro glTexImage2D do nivel 0)
    virtual void destroy_texture(Texture& t) = 0;
    virtual std::uint64_t create_static(const void* data, std::size_t bytes, bool index) = 0;
    virtual void destroy_static(std::uint64_t h) = 0;
    // executa a lista (texturas pendentes, sombra, desenhos) no quadro atual; pode ser chamado varias vezes antes de present
    virtual void execute(Frame& f, std::vector<Texture*>& textures) = 0;
    // le a imagem ja executada (RGBA, linha de baixo primeiro como o glReadPixels)
    virtual bool read_pixels(int x, int y, int w, int h, std::uint8_t* rgba) = 0;
    virtual void present() = 0;
    virtual void set_vsync(bool on) = 0;
    virtual float max_anisotropy() const = 0;
    virtual int msaa() const = 0;
    virtual std::string info() const = 0;                     // fabricante | placa | versao
    virtual const char* name() const = 0;                     // "OpenGL 4.6", "Vulkan 1.3"...
    virtual bool supports_shadows() const = 0;
    virtual int max_msaa() const { return 8; }                // v24: o maior MSAA que a placa aceita
    virtual void set_render_scale(float) {}                   // v24
    virtual float render_scale() const { return 1.f; }
    virtual std::string driver() const { return {}; }         // v24: versao do driver, legivel ("" = a API nao diz)
    virtual bool supports_format(int fmt) const = 0;          // v23.3: TF_BC1 / TF_BC3 / TF_ASTC4x4 (TF_RGBA8 sempre)
};

Backend* make_backend_vulkan();
Backend* make_backend_d3d12();

}  // namespace gfx
