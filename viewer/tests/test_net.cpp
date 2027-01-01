// v24.3: a camada de rede, tudo em 127.0.0.1: entrar, recusar (jogo, versao, senha), mensagem grande, lixo na porta, queda. Sem dados de jogo.
#include <chrono>
#include <cstdio>
#include <functional>
#include <thread>
#ifndef _WIN32
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include "../src/net.h"
using namespace f3v;
static int bad = 0; static void ok(bool c, const char* t) { std::printf("%s %s\n", c ? "ok  " : "FALHA", t); if (!c) ++bad; }
static bool pump(std::vector<Net*> v, const std::function<bool()>& done, int ms = 4000) { for (int i = 0; i < ms / 5; ++i) { for (Net* n : v) n->update(); if (done()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return false; }
int main() {
    const int port = 39417; std::string e; Net h; ok(h.host(port, NET_TACTICS, "v1", "Host", "Room", 3, "abc", e), "hospedar"); { Net x; ok(!x.host(port, NET_TACTICS, "v1", "a", "b", 3, "", e), "porta ocupada recusa"); }
    const std::string at = "127.0.0.1:" + std::to_string(port);
    const auto refused = [&](NetGame g, const char* ver, const char* pw, const char* t) { Net c; c.join(at, g, ver, "Zed", pw, e); pump({&h, &c}, [&] { return c.state() == Net::FAILED || c.state() == Net::CLIENT; }); std::printf("     \"%s\"\n", c.error().c_str()); ok(c.state() == Net::FAILED, t); };
    refused(NET_VANBUREN, "v1", "abc", "Van Buren nao entra no Tactics"); refused(NET_TACTICS, "v2", "abc", "versao diferente nao entra"); refused(NET_TACTICS, "v1", "", "senha errada nao entra");
    Net a, b, c; a.join(at, NET_TACTICS, "v1", "Ana", "abc", e); ok(pump({&h, &a}, [&] { return a.state() == Net::CLIENT && h.peers().size() == 1; }), "entrar"); b.join(at, NET_TACTICS, "v1", "Ana", "abc", e); ok(pump({&h, &a, &b}, [&] { return b.state() == Net::CLIENT && a.peers().size() == 2; }), "segundo jogador; todos sabem de todos"); ok(h.peers().size() == 2 && h.peers()[0].name != h.peers()[1].name, "nomes repetidos ganham numero");
    c.join(at, NET_TACTICS, "v1", "Caio", "abc", e); pump({&h, &a, &b, &c}, [&] { return c.state() == Net::FAILED; }); ok(c.state() == Net::FAILED, "sala cheia recusa");
    NetOut o; for (int i = 0; i < 700000; ++i) o.i32(i); h.send(-1, 20, o); NetMsg m, n; bool ga = false, gb = false; ok(pump({&h, &a, &b}, [&] { ga = ga || a.next(m); gb = gb || b.next(n); return ga && gb; }), "2,8 MB para os dois"); bool same = m.d == o.d && n.d == o.d; ok(same && m.type == 20 && m.from == 0, "chegou igual");
    NetOut p; p.str("oi").f32(1.5f).u16(77); b.send(0, 21, p); ok(pump({&h, &a, &b}, [&] { return h.next(m); }), "cliente para quem hospeda"); NetIn in(m.d); ok(m.from == b.me() && in.str() == "oi" && in.f32() == 1.5f && in.u16() == 77 && in.end() && !in.bad, "conteudo"); in.i32(); ok(in.bad, "ler alem do fim nao le");
#ifndef _WIN32
    { const int s = ::socket(AF_INET, SOCK_STREAM, 0); sockaddr_in z{}; z.sin_family = AF_INET; z.sin_port = htons(port); inet_pton(AF_INET, "127.0.0.1", &z.sin_addr); ::connect(s, reinterpret_cast<sockaddr*>(&z), sizeof z); std::string junk(5000, '\xff'); (void)!::write(s, junk.data(), junk.size()); pump({&h, &a, &b}, [] { return false; }, 300); ok(h.peers().size() == 2 && a.on(), "lixo na porta nao derruba ninguem"); ::close(s); }
#endif
    h.lock(true); a.close(); ok(pump({&h, &b}, [&] { return h.peers().size() == 1 && b.peers().size() == 1; }), "quem sai some da lista"); refused(NET_TACTICS, "v1", "abc", "partida em andamento nao aceita"); h.close(); ok(pump({&b}, [&] { return b.state() == Net::FAILED; }), "queda de quem hospeda avisa"); std::printf("     \"%s\"\n", b.error().c_str());
    Net z; z.join("127.0.0.1:39418", NET_TACTICS, "v1", "x", "", e); ok(pump({&z}, [&] { return z.state() == Net::FAILED; }, 6000), "ninguem na porta: erro, sem travar"); for (const auto& s : Net::my_ips()) std::printf("     meu ip %s\n", s.c_str());
    std::printf(bad ? "%d FALHAS\n" : "tudo ok\n", bad); return bad != 0;
}
