// v24: leitores do Fallout Tactics (codigo NOSSO). Os formatos foram medidos nos arquivos do jogo do autor (docs/specs/fallout_tactics.md);
// o FreeFT (GPL-3) NAO foi copiado. Aqui so se LE a pasta do jogo: nada e gravado nela e nada do jogo entra no projeto.
//   Files    pasta do jogo: arquivos soltos (o patch oficial) por cima dos core/*.bos (ZIP)
//   Zar      imagem com paleta e RLE (gui/*.zar e dentro de .til/.spr)
//   Tile     ladrilho .til (caixa 3D + tipo + material + imagem)
//   Sprite   .spr: sequencias (quadros + eventos + deslocamento), animacoes, 4 camadas com paleta propria, 8 direcoes
//   Mission  .mis: ladrilhos colocados + TODAS as entidades com as propriedades (<esh>)
// Portavel: sem janela e sem GL (o F3VBCheck --ft e o test_ft usam os mesmos arquivos).
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "ft_bos.h"

namespace ft {

using Bytes = std::vector<std::uint8_t>;
std::string low(std::string s);                                    // minusculas ASCII e '\\' -> '/'
bool inflate_zlib(const std::uint8_t* in, std::size_t n, Bytes& out, std::size_t expected, std::string& err);   // RFC 1950 (cabecalho + deflate)

class Files {
public:
    // aceita a pasta do jogo, a pasta de um idioma ("Fallout Tactics English") ou a propria core/
    static std::string find_core(const std::string& any);          // "" se nao for o Tactics
    bool open(const std::string& any, std::string& err);
    bool ok() const { return !arcs_.empty(); }
    const std::string& core() const { return core_; }
    bool has(const std::string& name) const { return index_.count(low(name)) != 0; }
    bool read(const std::string& name, Bytes& out, std::string& err) const;
    std::vector<std::string> list(const std::string& prefix, const std::string& ext) const;   // nomes (minusculos), em ordem
    std::size_t archives() const { return arcs_.size(); }
    std::size_t files() const { return index_.size(); }
private:
    struct Where { int arc = -1; std::size_t entry = 0; std::string path; };
    std::string core_;
    std::vector<std::unique_ptr<BosArchive>> arcs_;
    std::unordered_map<std::string, Where> index_;
};

struct Zar {
    int w = 0, h = 0;
    std::vector<std::uint32_t> pal;                                // 0xAARRGGBB (alfa 255); vazio = usa a de fora (.spr)
    std::uint8_t def = 0;                                          // cor dos trechos "so alfa" (sombras)
    Bytes rle;
};
bool read_zar(const std::uint8_t* d, std::size_t n, std::size_t& o, Zar& z, std::string& err);
// desenha por cima (alfa) numa imagem RGBA8; pal != nullptr troca a paleta. false = RLE quebrado
bool blend_zar(const Zar& z, const std::uint32_t* pal, std::uint8_t* rgba, int w, int h, int ox, int oy);

enum TileType { TILE_WALL = 0, TILE_FLOOR = 1, TILE_OBJECT = 2, TILE_STAIRS = 3, TILE_ROOF = 4, TILE_OTHER = 5 };
enum TileFlag { TF_ETHEREAL = 1, TF_COVER = 4, TF_WINDOW = 8, TF_CLIMBABLE = 16, TF_INVISIBLE = 128 };   // "tiles/Flag Meanings.txt" do jogo; bits medidos nos nomes (escadas = 16, grades = 8, blocos rosa = 161)
struct Tile {
    std::string name;
    int bx = 0, by = 0, bz = 0;                                    // caixa em unidades do mapa
    int ox = 0, oy = 0, w = 0, h = 0;                              // imagem e o ponto dela que cai na quina da frente, embaixo
    int type = 0, material = 0, flags = 0, frames = 1;
    std::vector<Zar> images;                                       // 1 por quadro (agua, gosma: ate 15)
};
bool read_tile(const Bytes& d, Tile& t, std::string& err);

// ---- sprites
enum SeqEvent { EV_LOOP = -4, EV_REVERSE = -6, EV_STEP_L = -40, EV_STEP_R = -41, EV_RELEASE = -42, EV_FIRE = -43, EV_SOUND = -44, EV_PICKUP = -45 };
struct Seq { std::string name; std::vector<std::int16_t> frames; std::vector<float> move; int anim = 0; };
struct FrameRect { int x0 = 0, y0 = 0, x1 = 0, y1 = 0; };
struct Anim { std::string name; int frames = 0, dirs = 0; std::vector<FrameRect> rects; std::size_t pos = 0; };
struct AnimData {                                                  // uma animacao aberta: 4 paletas + 4 camadas x direcoes x quadros
    std::array<std::vector<std::uint32_t>, 4> pal;
    struct Layer { bool has = false; int x = 0, y = 0; Zar z; };
    std::vector<Layer> img;                                        // [camada*frames*dirs + dir*frames + quadro]
};
class Sprite {
public:
    std::string name;
    int bx = 0, by = 0, bz = 0, ox = 0, oy = 0;
    std::vector<Seq> seqs;
    std::vector<Anim> anims;
    bool parse(Bytes&& d, std::string& err);
    const Seq* seq(const std::string& name) const;                 // sem diferenca de maiusculas; nullptr = nao tem
    const AnimData* open_anim(int a, std::string& err);            // descomprime na 1a vez e guarda
    void close_anims() { data_.clear(); }
    std::size_t raw_size() const { return d_.size(); }
private:
    Bytes d_;
    std::size_t base_ = 0;
    std::unordered_map<std::string, int> by_name_;
    std::unordered_map<int, std::unique_ptr<AnimData>> data_;
};

// ---- entidades (<esh>: nome, tipo, tamanho, valor)
struct Prop { std::string key; std::uint32_t type = 0; Bytes v; };
class Esh {
public:
    std::vector<Prop> props;
    bool parse(const std::uint8_t* d, std::size_t n, std::size_t& o, std::string& err);
    const Prop* find(const char* key) const;
    std::string str(const char* key, const std::string& def = "") const;
    int num(const char* key, int def = 0) const;                   // int, bool ou float
    float real(const char* key, float def = 0) const;
    bool frame(const char* key, float out[12]) const;             // matriz 3x3 + posicao
    bool pos(const char* key, float out[3]) const;                 // as 3 ultimas de uma matriz 3x3 + posicao
    int handle(const char* key) const;                             // indice da entidade (1..), 0 = nenhuma
    bool sub(const char* key, Esh& out) const;                     // <esh> dentro de um campo binario (Mode[0], Attributes...)
    bool color(const char* key, float out[5]) const;
};
struct Entity { std::string type; int slot = 0, serial = 0; Esh p; };

struct TileInst { std::uint16_t tile = 0; std::uint8_t flags = 0, kind = 0; int x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0; std::uint16_t group = 0; };
struct Mission {
    std::string name, version;
    float light[9] = {0};                                          // cor da sombra, cor do sol, direcao
    int lo[3] = {0}, hi[3] = {0};
    std::vector<std::string> tiles;                                // [0] = nenhum
    std::vector<TileInst> inst;
    std::vector<Entity> ents;
    std::unordered_map<int, int> by_slot;                          // indice da entidade -> posicao em ents
    const Entity* at(int handle) const { auto i = by_slot.find(handle); return i == by_slot.end() ? nullptr : &ents[static_cast<std::size_t>(i->second)]; }
};
bool read_mission(const Bytes& file, Mission& m, std::string& err);
bool read_entity_file(const Bytes& file, Entity& e, std::string& err);    // .ent (modelo de arma, item, personagem)

// textos  chave = {valor}  (locale/game/*.txt)
void read_locale(const Bytes& d, std::unordered_map<std::string, std::string>& out);

}  // namespace ft
