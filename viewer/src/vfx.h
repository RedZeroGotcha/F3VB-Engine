// v22.3: efeitos visuais do jogo (Effects\*.veg, "VEG V1.1"): fogo, fumaca, poeira, faiscas, marcas de queimado.
//
// Formato (verificado nos 119 .veg da demo; o mesmo que o open-vanburen documenta em docs/VFX_FORMAT_FINDINGS.md):
//   "VEG V1.1", u32 numero de efeitos no deslocamento 8; efeitos a partir de 0x18. Cada efeito: "VFX V1.0", u32 n em +16, depois n
//   propriedades { u16 tam + nome, u16 tam + tipo, i32 -1, u32 tam, valor }. No fim: u32 m + m propriedades do grupo (Loop,
//   MinStartTime, MaxStartTime). O tipo do efeito vem de "EffectType" = "VFXEFFECTTYPE_<TIPO>".
//   O leitor (parse_veg) foi ADAPTADO do src/assets/vfx.cpp do open-vanburen (licenca MIT, (c) os autores do open-vanburen; ver LICENCAS).
//
// Tempo de execucao (VfxSystem): sistemas de particulas e sprites (billboard ou decalque no chao); v23: modelo, tinta de modelo, luz e
// raio (lightning); v24.3: chuva, neve, vento, rastro de lamina e colisao (todos os tipos dos 119 arquivos). As regras de simulacao seguem o
// tools/common/vfxrt.h do open-vanburen (MIT): comprimentos x 10, Size = largura inteira do quad, ordem de desenho
// decalque (subtrativo) -> translucido (fumaca) -> aditivo (chamas). Este arquivo nao depende de OpenGL (testavel no Linux);
// o desenho fica em vfx_gl.cpp.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace f3v {

struct VfxEffect {
    std::string type;                                   // "particlesystem" "sprite" "light" "sound" "model" "lightning" "trail" "collision" ...
    std::map<std::string, std::vector<std::uint8_t>> props;
    bool has(const std::string& k) const { return props.count(k) != 0; }
    float f(const std::string& k, float def = 0.f) const;
    int i(const std::string& k, int def = 0) const;     // int (4 bytes) ou byte (1)
    bool b(const std::string& k, bool def = false) const;
    std::string s(const std::string& k) const;          // texto / enum (inteiro, com prefixo)
    std::array<float, 3> v3(const std::string& k) const;
    std::array<float, 3> rgb(const std::string& k) const;   // 0..1
    std::array<float, 4> uv(const std::string& k) const;    // u0 v0 u1 v1
    std::string res(const std::string& k) const;            // recurso: "tga:FO3_FX.tga" -> "FO3_FX.tga"
    std::string name() const { return s("Name"); }
};

struct VfxFile { std::string name; std::vector<VfxEffect> effects; bool loop = false; float min_start = 0, max_start = 0; };

bool parse_veg(const std::uint8_t* d, std::size_t n, VfxFile& out, std::string& err);

// Uma fase de desenho (RenderPhase do arquivo)
enum VfxPhase { VFX_ADD = 0, VFX_BLEND = 1, VFX_OPAQUE = 2, VFX_REVSUB = 3 };

// Lote de vertices para desenhar: triangulos com x y z u v r g b a (9 floats por vertice)
struct VfxBatch { std::string texture; int phase = VFX_BLEND; std::vector<float> v; };

// v23: o que o jogo desenha/aplica fora dos lotes de quads (docs/ANALISE_V23.md, "Efeitos")
//   modelo B3D do efeito (VFXEFFECTTYPE_MODEL: discos da selecao, cone de luz do console do Vault)
struct VfxModelDraw { std::string model, tag; float pos[3] = {0, 0, 0}; float basis[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; float scale[3] = {1, 1, 1}; float rgba[4] = {1, 1, 1, 1}; int phase = VFX_ADD; bool use_color = true; };
//   tinta no modelo do dono do efeito (VFXEFFECTTYPE_MODELEFFECT: o "highlight" ciano da selecao)
struct VfxTint { std::string tag; float rgb[3] = {1, 1, 1}; float alpha = 1; bool ignore_lighting = false; };
//   luz pontual (VFXEFFECTTYPE_LIGHT: fogo, tocha, console) -> ilumina os personagens por perto
struct VfxLightOut { std::string tag; float pos[3] = {0, 0, 0}; float rgb[3] = {1, 1, 1}; float range = 1; };

class VfxSystem {
public:
    // Carregador do arquivo pelo nome (ex.: "FX_FireMedium_01.veg"); devolve false se nao existe.
    using Loader = std::function<bool(const std::string& name, std::vector<std::uint8_t>& bytes)>;
    using GroundY = std::function<bool(float x, float z, float ref_y, float& y)>;   // v23.5: chao ABAIXO de ref_y (nao o teto do carro)
    static constexpr float kU = 10.f;                   // unidade do arquivo de efeito -> unidades do mapa (como os ossos)

    void set_loader(Loader l) { loader_ = std::move(l); }
    void set_ground(GroundY g) { ground_ = std::move(g); }
    // Comeca um grupo de efeitos num ponto. Devolve o id (>0) ou 0 se o arquivo nao existe / esta vazio.
    int start(const std::string& file, float x, float y, float z, float yaw, bool ambient, const std::string& tag = std::string());
    // v22.3: MapEffectSetActive(MapID, "<nome do EMEF>", 0/1) dos scripts liga/desliga um efeito do mapa pelo nome. Devolve quantos achou.
    int set_active(const std::string& tag, bool on);
    int find(const std::string& tag) const;             // id do grupo com esta etiqueta (0 = nenhum)
    void stop(int id);
    void clear();
    // Avanca a simulacao. cam_x/cam_z = foco da camera; grupos de mapa mais longe que far nao simulam (economia).
    void update(float dt, float cam_x, float cam_z, float far = 260.f);
    // v24.3: vento agora (unidades do mapa por segundo), somado de todos os efeitos WIND ligados; empurra chuva, neve e particulas AffectedByWind
    std::array<float, 3> wind() const { return {wind_.x, wind_.y, wind_.z}; }
    // Monta os lotes de desenho para a camera (right/up = eixos da tela em coordenadas do mundo).
    void build(const float right[3], const float up[3], std::vector<VfxBatch>& out) const;
    // v23: modelos, tintas e luzes ativos agora
    void build_extras(std::vector<VfxModelDraw>& models, std::vector<VfxTint>& tints, std::vector<VfxLightOut>& lights) const;
    // v23: grupo preso a algo que se mexe (personagem, arma): nova posicao e, se basis != nullptr, orientacao completa 3x3 (colunas X Y Z)
    void move(int id, float x, float y, float z, float yaw, const float* basis = nullptr);
    // v23: ossos (SnapBone / EndPointSnapBone): o jogo devolve a posicao do osso no mundo e a base 3x3 dele para o grupo com a etiqueta
    using BoneFn = std::function<bool(const std::string& tag, const std::string& bone, float pos[3], float basis[9])>;
    void set_bones(BoneFn b) { bones_ = std::move(b); }
    static constexpr const char* kGlowTexture = "__glow__";   // textura macia gerada pelo jogo (raios)
    // v23: efeitos SOUND (PresetFile "X.psf" ou WAVFile "X.wav"; Looping). O jogo toca e devolve um id; event: 0 = comecou (devolva o id),
    // 1 = parou (efeito em laco que acabou, grupo parado/morto), 2 = mudou de lugar (grupo preso a um personagem). Sons sem laco
    // tocam ate o fim sozinhos (nao recebem 1) e tocam de novo a cada volta de um grupo em laco (poeira soprando).
    using SoundFn = std::function<int(int event, int id, const VfxEffect& e, const float pos[3])>;
    void set_sound(SoundFn f) { sound_ = std::move(f); }

    bool has_effect_type(const std::string& file_name, const std::string& type);   // v23: o .veg tem um efeito deste tipo ("sound"...)?
    std::size_t groups() const { return groups_.size(); }
    std::size_t particles() const;
    std::size_t files_loaded() const { return files_.size(); }
    std::string last_error;

    std::string tag_of(int id) const;
    std::string tags_with(const std::string& needle) const;  // v23.1: etiquetas (ligadas) que contem o texto, separadas por virgula (autoteste)                     // v23.1: a etiqueta de um grupo ("ent10000:fx_...veg"), "" se nao existe
private:
    struct V3 { float x = 0, y = 0, z = 0; };
    struct TrailPt { V3 p; float t = 0; };
    // v23.1: rastro (ParticleTrailType LINE: faiscas, tracantes, capsulas): um ponto a cada TrailInterval s, cada um vive TrailLifetime s
    struct Particle { V3 p, v; float age = 0, life = 1, size = 1, rot = 0, spin = 0, alpha = 255; std::vector<TrailPt> trail; float trail_acc = 0; };
    struct Bolt { std::vector<V3> pts; float width = 0.1f; int level = 0; };
    struct Slash { V3 a, b; float t = 0; };                    // v24.3: TRAIL: a linha da arma (Offset -> EndPointOffset) em cada instante
    struct Inst { const VfxEffect* e = nullptr; std::vector<Particle> ps; float acc = 0; std::vector<Slash> sl; float gust = 0, gust_t = 0, gust_len = 0;
                  std::vector<Bolt> bolts; float bolt_age = 0, bolt_life = 0, bolt_wait = 0; int repeats = 0;   // v23: raio
                  int sound = 0; bool sound_fired = false; };                                                  // v23: som
    struct Group { std::string tag; bool off = false; int id = 0; const VfxFile* f = nullptr; V3 pos; float yaw = 0, t = 0; bool ambient = true, stopped = false, dead = false, active = true;
                   bool has_basis = false; float basis[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; std::vector<Inst> inst; };
    void update_lightning(Group& g, Inst& in, bool within, float dt);
    V3 point(const Group& g, const VfxEffect& e, const char* bone_key, const char* off_key) const;
    BoneFn bones_;
    SoundFn sound_;
    void update_sound(Group& g, Inst& in, bool within);
    void stop_sounds(Group& g);
    const VfxFile* file(const std::string& name);
    void update_group(Group& g, float dt);
    void update_particles(Group& g, Inst& in, float local, bool within, float dt);
    void spawn(Group& g, Inst& in); void update_weather(Group& g, Inst& in, bool within, float dt); void update_wind(Group& g, Inst& in, bool within, float dt); void push_apart(const Group& g, Particle& p, float dt) const;
    V3 wind_, wind_next_; float cx_ = 0, cy_ = 0, cz_ = 0;
    V3 anchor(const Group& g, const VfxEffect& e) const;
    V3 rot(const Group& g, V3 v) const;
    float rnd() const;
    Loader loader_;
    GroundY ground_;
    std::map<std::string, std::unique_ptr<VfxFile>> files_;
    std::vector<Group> groups_;
    int next_ = 0;
    mutable std::uint32_t seed_ = 12345u;
};

}  // namespace f3v
