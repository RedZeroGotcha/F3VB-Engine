// v24.1: a campanha do Fallout Tactics: mapa-mundi (campaigns/bos.cam), missoes e bunkers, esquadrao que passa de missao, recrutas, intendente
// (tables/campaign.txt) e o jogo salvo (formato nosso, texto, fora da pasta do Tactics). Codigo NOSSO.
#pragma once
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "ft_world.h"

namespace ft {

class Campaign {
public:
    struct Place { std::string name, title, file; int x = 0, y = 0, radius = 30; bool bunker = false, special = false, open0 = false; };
    struct Entry { std::string tag, op, ent; int count = 1; };
    // v24.2: encontros. As forcas vem de tables/campaign.txt; os pesos por quadrado do mapa vem do proprio bos.cam (<campaign_tile>: 109 forcas,
    // 30 encontros especiais e 42 terrenos por quadrado). HIPOTESE: a chance por quadrado = soma dos pesos em %.
    struct Force { std::string name, title, align; int lo = 1, hi = 1; bool on = true; struct Unit { std::string ent; int level = 1, weight = 10; }; std::vector<Unit> units; };
    std::vector<Force> forces; std::vector<std::string> lands;
    struct Roll { int force = -1, special = -1; std::string land; std::vector<Force::Unit> band; };
    bool roll(float x, float y, const std::function<float()>& rnd01, Roll& r);     // um sorteio por quadrado atravessado
    bool weights(int cx, int cy, std::vector<int>& force, std::vector<int>& special, std::vector<int>& land) const;
    bool open(Files& f, std::string& err);                          // tabelas e lugares (rapido)
    bool map_image(std::vector<std::uint8_t>& rgba, int& w, int& h);     // o mapa-mundi reduzido (monta os 2.210 pedacos)
    bool cell_image(int cx, int cy, std::vector<std::uint8_t>& rgba, int& w, int& h) const;   // v24.2: um quadrado do mapa-mundi (75 x 75), inteiro
    std::set<int> cells;                                            // quadrados ja vistos (y * 65 + x)
    void look_around(float x, float y); int has_perk(int p) const;      // Scout: ve um quadrado a mais no mapa; Scout e Explorer: mais encontros especiais                             // abre os 3 x 3 em volta, como no original
    std::vector<World::Options::Car> cars; std::string world_state, label; std::vector<Actor> party;                                 // jogo salvo no meio da missao: o estado do mapa (World::snapshot) e o nome que a pessoa deu
    int map_w() const { return 65 * 75; }
    int map_h() const { return 34 * 75; }
    std::vector<Place> places;
    const Place* place(const std::string& name) const;
    std::string state(const Place& p) const;                        // "" fechado, "Open", "Visited", "Done"
    std::vector<std::string> heroes;                                // os 5 personagens prontos (.ent)

    // o jogo em andamento
    CampaignState st; std::vector<Actor> squad, reserve; std::vector<Item> stock; bool active = false; int px = 0, py = 0; int slot = 0; float fx = 0, fy = 0; std::string mission;      // mission: a ultima missao aberta
    void begin(const Actor& hero, int slot);
    void take_from(World& w);                                       // fim da missao: guarda o esquadrao (os mortos ficam)
    void update_pools(World& lab);                                  // recrutas e itens novos que as missoes liberaram
    bool save(const std::string& path, std::string& err) const;
    bool load(const std::string& path, World& lab, std::string& err);
    static std::string summary(const std::string& path);            // "Mick, nivel 3 - Brahmin Wood" para a tela de carregar
private:
    mutable std::vector<std::size_t> cell_at_, tile_at_; std::unordered_map<std::string, std::string> enc_text_;
    Files* f_ = nullptr; Bytes cam_; std::vector<Entry> recruits_, stock_; std::set<std::string> done_r_, done_s_;
};

}  // namespace ft
