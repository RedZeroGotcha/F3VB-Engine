// v24.3: rede por IP do F3VB (TCP + busca de partidas na rede local por UDP). Codigo NOSSO, sem biblioteca: sockets do sistema (Windows, Linux, Android).
// Protocolo NOSSO: so conversa com outro F3VB da MESMA versao e do MESMO jogo (Van Buren com Van Buren, Tactics com Tactics). Nao e o protocolo dos
// jogos originais e nao passa por servidor nenhum: um jogador hospeda, os outros entram pelo IP dele.
//   mensagem = u32 tamanho (do tipo em diante) + u8 tipo + dados. Tudo little-endian. Tipos 0..15 sao da propria camada; o jogo usa de 16 em diante.
// Dados que chegam nunca sao confiaveis: tamanho limitado, leitura com verificacao de fim (NetIn), nada e executado.
#pragma once
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace f3v {

enum NetGame : std::uint8_t { NET_VANBUREN = 1, NET_TACTICS = 2 };
constexpr int kNetPort = 28197;                                        // TCP e UDP
constexpr std::uint16_t kNetProto = 1;

struct NetOut {
    std::vector<std::uint8_t> d;
    void raw(const void* p, std::size_t n) { const auto* b = static_cast<const std::uint8_t*>(p); d.insert(d.end(), b, b + n); }
    NetOut& u8(int v) { d.push_back(static_cast<std::uint8_t>(v)); return *this; }
    NetOut& u16(int v) { const std::uint16_t x = static_cast<std::uint16_t>(v); raw(&x, 2); return *this; }
    NetOut& i32(int v) { const std::int32_t x = v; raw(&x, 4); return *this; }
    NetOut& f32(float v) { raw(&v, 4); return *this; }
    NetOut& str(const std::string& s) { const std::size_t n = s.size() > 60000 ? 60000 : s.size(); u16(static_cast<int>(n)); raw(s.data(), n); return *this; }
};
struct NetIn {
    const std::uint8_t* p = nullptr; std::size_t n = 0, o = 0; bool bad = false;
    NetIn(const std::vector<std::uint8_t>& v) : p(v.data()), n(v.size()) {}
    NetIn(const std::uint8_t* q, std::size_t k) : p(q), n(k) {}
    bool need(std::size_t k) { if (bad || n - o < k) { bad = true; return false; } return true; }
    int u8() { return need(1) ? p[o++] : 0; }
    int u16() { std::uint16_t x = 0; if (need(2)) { std::memcpy(&x, p + o, 2); o += 2; } return x; }
    int i32() { std::int32_t x = 0; if (need(4)) { std::memcpy(&x, p + o, 4); o += 4; } return x; }
    float f32();                                                       // so numeros finitos: o resto vira 0
    std::string str() { const std::size_t k = static_cast<std::size_t>(u16()); if (!need(k)) return ""; std::string s(reinterpret_cast<const char*>(p + o), k); o += k; return s; }
    bool end() const { return bad || o >= n; }
};

struct NetMsg { int from = 0; int type = 0; std::vector<std::uint8_t> d; };
struct NetServer { std::string ip, name, info; int port = kNetPort, players = 0, max = 0; bool password = false; };      // achado na rede local

class Net {
public:
    enum State { OFF, HOST, JOINING, CLIENT, FAILED };
    struct Peer { int id = 0; std::string name, ip; float ping = 0; bool alive = false; };
    Net(); ~Net();
    bool host(int port, NetGame game, const std::string& version, const std::string& name, const std::string& server, int max, const std::string& password, std::string& err);
    bool join(const std::string& address, NetGame game, const std::string& version, const std::string& name, const std::string& password, std::string& err);      // "ip", "ip:porta" ou nome; nao trava: ver state()
    void close();
    void update();                                                     // uma vez por quadro
    bool next(NetMsg& m);                                              // as mensagens do jogo, na ordem
    void send(int to, int type, const NetOut& o);                      // to: id do jogador (0 = quem hospeda); -1 = todos os outros
    void kick(int id, const std::string& why);
    void lock(bool on);                                                // partida comecou: ninguem mais entra
    void info(const std::string& s, int players);                      // o que aparece na lista da rede local
    State state() const { return state_; } bool on() const { return state_ == HOST || state_ == CLIENT; }
    int me() const { return me_; }                                     // 0 = quem hospeda
    const std::string& error() const { return err_; }                  // em ingles, para a tela
    const std::vector<Peer>& peers() const { return peers_; }          // os outros (no cliente: todos que quem hospeda contou)
    std::vector<int> joined, left;                                     // ids desde a ultima olhada (o jogo le e limpa)
    // busca na rede local: search() manda o pedido; found() devolve quem ja respondeu
    void search(NetGame game); const std::vector<NetServer>& found() const { return found_; }
    static std::vector<std::string> my_ips();
private:
    struct Conn; struct Impl;
    std::unique_ptr<Impl> p_; State state_ = OFF; int me_ = 0; std::string err_; std::vector<Peer> peers_; std::vector<NetServer> found_;
    void fail(const std::string& why); void drop(std::size_t i, const std::string& why); void roster();
};

}  // namespace f3v
