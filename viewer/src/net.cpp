// v24.3: ver net.h
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using sock_t = SOCKET;
static constexpr sock_t kNo = INVALID_SOCKET;
static void sock_close(sock_t s) { closesocket(s); }
static bool would_block() { const int e = WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEALREADY; }
static void nonblock(sock_t s) { u_long k = 1; ioctlsocket(s, FIONBIO, &k); }
using opt_t = const char*;
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using sock_t = int;
static constexpr sock_t kNo = -1;
static void sock_close(sock_t s) { ::close(s); }
static bool would_block() { return errno == EWOULDBLOCK || errno == EAGAIN || errno == EINPROGRESS || errno == EINTR; }
static void nonblock(sock_t s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
using opt_t = const void*;
#endif

#include "net.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <thread>

namespace f3v {
namespace {
constexpr std::uint32_t kMagic = 0x4E563346;                           // "F3VN"
constexpr std::size_t kMaxMsg = 8u << 20, kMaxQueue = 48u << 20;       // uma mensagem; o que pode ficar esperando para sair
enum { M_HELLO = 1, M_WELCOME, M_REFUSE, M_PING, M_PONG, M_ROSTER, M_BYE };
double now() { using namespace std::chrono; return duration<double>(steady_clock::now().time_since_epoch()).count(); }
#ifdef _WIN32
struct Wsa { Wsa() { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); } ~Wsa() { WSACleanup(); } };
void net_init() { static Wsa w; }
#else
void net_init() {}
#endif
std::string clean(std::string s, std::size_t n) { std::string o; for (const char c : s) if (static_cast<unsigned char>(c) >= 32 && c != '|' && o.size() < n) o += c; return o; }
int send_flags() {
#if defined(MSG_NOSIGNAL)
    return MSG_NOSIGNAL;
#else
    return 0;
#endif
}
}  // namespace

float NetIn::f32() { float x = 0; if (need(4)) { std::memcpy(&x, p + o, 4); o += 4; } return std::isfinite(x) ? x : 0.f; }

struct Net::Conn { sock_t s = kNo; int id = -1; std::string ip, name; std::vector<std::uint8_t> in, out; std::size_t out_at = 0; bool hello = false, dead = false; double last = 0, asked = 0, born = 0; float ping = 0; std::string why; };
struct Net::Impl {
    sock_t listen = kNo, udp = kNo; std::vector<std::unique_ptr<Conn>> c; std::deque<NetMsg> q; NetGame game = NET_VANBUREN; std::string version, name, server, password, info; int max = 8, port = kNetPort, next_id = 1, players = 1; bool locked = false; double t0 = 0, asked = 0;
    // resolver o endereco pode demorar: uma thread so para isso
    struct Find { std::atomic<bool> done{false}; std::string host; int port = 0; bool ok = false; sockaddr_storage a{}; socklen_t n = 0; int family = 0; }; std::shared_ptr<Find> find; bool connecting = false;
    static void put(Conn& k, int type, const std::uint8_t* d, std::size_t n) { if (k.dead) return; if (k.out.size() - k.out_at > kMaxQueue) { k.dead = true; k.why = "too slow"; return; } const std::uint32_t z = static_cast<std::uint32_t>(n + 1); const auto* b = reinterpret_cast<const std::uint8_t*>(&z); k.out.insert(k.out.end(), b, b + 4); k.out.push_back(static_cast<std::uint8_t>(type)); k.out.insert(k.out.end(), d, d + n); }
    static void put(Conn& k, int type, const NetOut& o) { put(k, type, o.d.data(), o.d.size()); }
    static void flush(Conn& k) {
        while (!k.dead && k.out_at < k.out.size()) { const auto n = ::send(k.s, reinterpret_cast<const char*>(k.out.data() + k.out_at), static_cast<int>(std::min<std::size_t>(k.out.size() - k.out_at, 1u << 18)), send_flags()); if (n > 0) { k.out_at += static_cast<std::size_t>(n); continue; } if (n < 0 && would_block()) break; k.dead = true; }
        if (k.out_at == k.out.size()) { k.out.clear(); k.out_at = 0; } else if (k.out_at > (1u << 20)) { k.out.erase(k.out.begin(), k.out.begin() + static_cast<std::ptrdiff_t>(k.out_at)); k.out_at = 0; }
    }
    static void read(Conn& k) {
        std::uint8_t b[65536]; for (int t = 0; t < 64 && !k.dead; ++t) { const auto n = ::recv(k.s, reinterpret_cast<char*>(b), sizeof b, 0); if (n > 0) { k.in.insert(k.in.end(), b, b + n); k.last = now(); if (k.in.size() > kMaxMsg * 2) { k.dead = true; k.why = "bad data"; } continue; } if (n == 0) { k.dead = true; break; } if (would_block()) break; k.dead = true; }
    }
    // uma mensagem inteira do que chegou
    static bool take(Conn& k, std::size_t& at, NetMsg& m) { if (k.in.size() - at < 5) return false; std::uint32_t z; std::memcpy(&z, &k.in[at], 4); if (z < 1 || z > kMaxMsg) { k.dead = true; k.why = "bad data"; return false; } if (k.in.size() - at < 4u + z) return false; m.type = k.in[at + 4]; m.d.assign(k.in.begin() + static_cast<std::ptrdiff_t>(at + 5), k.in.begin() + static_cast<std::ptrdiff_t>(at + 4 + z)); at += 4u + z; return true; }
    static void tune(sock_t s) { int one = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<opt_t>(&one), sizeof one); nonblock(s); }
    bool open_udp(int p) { if (udp != kNo) return true; udp = ::socket(AF_INET, SOCK_DGRAM, 0); if (udp == kNo) return false; int one = 1; setsockopt(udp, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<opt_t>(&one), sizeof one); setsockopt(udp, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<opt_t>(&one), sizeof one); nonblock(udp); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(static_cast<std::uint16_t>(p)); if (::bind(udp, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 && p) { sock_close(udp); udp = kNo; return false; } return true; }
};

Net::Net() : p_(std::make_unique<Impl>()) { net_init(); }
Net::~Net() { close(); }
void Net::close() {
    for (auto& k : p_->c) { if (k->s != kNo) { if (!k->dead) { Impl::put(*k, M_BYE, NetOut{}); Impl::flush(*k); } sock_close(k->s); } }
    if (p_->listen != kNo) sock_close(p_->listen); if (p_->udp != kNo) sock_close(p_->udp);
    p_ = std::make_unique<Impl>(); state_ = OFF; me_ = 0; peers_.clear(); joined.clear(); left.clear();
}
void Net::fail(const std::string& why) { const std::string w = why; close(); state_ = FAILED; err_ = w; }

bool Net::host(int port, NetGame game, const std::string& version, const std::string& name, const std::string& server, int max, const std::string& password, std::string& err) {
    close(); err_.clear(); Impl& q = *p_; q.game = game; q.version = version; q.name = clean(name, 24); q.server = clean(server, 40); q.password = password; q.max = std::clamp(max, 2, 32); q.port = port;
    q.listen = ::socket(AF_INET, SOCK_STREAM, 0); if (q.listen == kNo) { err = "Network is not available."; return false; }
    int one = 1;
#ifndef _WIN32
    setsockopt(q.listen, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<opt_t>(&one), sizeof one);
#else
    setsockopt(q.listen, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<opt_t>(&one), sizeof one);
#endif
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_ANY); a.sin_port = htons(static_cast<std::uint16_t>(port));
    if (::bind(q.listen, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ::listen(q.listen, 16) != 0) { close(); err = "Port " + std::to_string(port) + " is in use."; return false; }
    nonblock(q.listen); q.open_udp(port); state_ = HOST; me_ = 0; return true;      // sem o UDP a partida funciona, so nao aparece na lista
}
bool Net::join(const std::string& address, NetGame game, const std::string& version, const std::string& name, const std::string& password, std::string& err) {
    close(); err_.clear(); std::string h = address; while (!h.empty() && h.back() == ' ') h.pop_back(); while (!h.empty() && h.front() == ' ') h.erase(h.begin()); if (h.empty()) { err = "Type the IP address of the host."; return false; }
    Impl& q = *p_; q.game = game; q.version = version; q.name = clean(name, 24); q.password = password; q.port = kNetPort; const std::size_t c = h.rfind(':'); if (c != std::string::npos && h.find(':') == c) { q.port = std::atoi(h.c_str() + c + 1); h = h.substr(0, c); if (q.port < 1 || q.port > 65535) { err = "Bad port."; return false; } }
    auto f = std::make_shared<Impl::Find>(); f->host = h; f->port = q.port; q.find = f; q.t0 = now(); state_ = JOINING;
    std::thread([f] { addrinfo hint{}, *r = nullptr; hint.ai_family = AF_INET; hint.ai_socktype = SOCK_STREAM; if (getaddrinfo(f->host.c_str(), std::to_string(f->port).c_str(), &hint, &r) == 0 && r) { std::memcpy(&f->a, r->ai_addr, r->ai_addrlen); f->n = static_cast<socklen_t>(r->ai_addrlen); f->family = r->ai_family; f->ok = true; } if (r) freeaddrinfo(r); f->done = true; }).detach();
    return true;
}
void Net::send(int to, int type, const NetOut& o) { for (auto& k : p_->c) if (k->hello && !k->dead && (to < 0 || k->id == to)) { Impl::put(*k, type, o); if (to >= 0) break; } }
void Net::lock(bool on) { p_->locked = on; }
void Net::info(const std::string& s, int n) { p_->info = clean(s, 60); p_->players = n; }
void Net::kick(int id, const std::string& why) { for (std::size_t i = 0; i < p_->c.size(); ++i) if (p_->c[i]->id == id) { NetOut o; o.str(why); Impl::put(*p_->c[i], M_REFUSE, o); Impl::flush(*p_->c[i]); drop(i, why); return; } }
bool Net::next(NetMsg& m) { if (p_->q.empty()) return false; m = std::move(p_->q.front()); p_->q.pop_front(); return true; }
void Net::drop(std::size_t i, const std::string&) {
    Conn& k = *p_->c[i]; const int id = k.id; const bool in = k.hello; if (k.s != kNo) sock_close(k.s); p_->c.erase(p_->c.begin() + static_cast<std::ptrdiff_t>(i));
    if (in) { left.push_back(id); peers_.erase(std::remove_if(peers_.begin(), peers_.end(), [&](const Peer& p) { return p.id == id; }), peers_.end()); roster(); }
}
void Net::roster() { if (state_ != HOST) return; NetOut o; o.u8(static_cast<int>(peers_.size()) + 1).u8(0).str(p_->name).f32(0); for (const Peer& p : peers_) o.u8(p.id).str(p.name).f32(p.ping); send(-1, M_ROSTER, o); }

void Net::update() {
    Impl& q = *p_; const double t = now();
    if (q.udp != kNo) for (int g = 0; g < 16; ++g) {                     // lista da rede local
        char b[512]; sockaddr_in a{}; socklen_t n = sizeof a; const auto r = ::recvfrom(q.udp, b, sizeof b, 0, reinterpret_cast<sockaddr*>(&a), &n); if (r < 8) { if (r < 0) break; continue; }
        NetIn in(reinterpret_cast<const std::uint8_t*>(b), static_cast<std::size_t>(r)); if (static_cast<std::uint32_t>(in.i32()) != kMagic) continue; const int what = in.u8(), proto = in.u16(), game = in.u8();
        if (what == 1 && state_ == HOST && proto == kNetProto && game == q.game && !q.locked) { NetOut o; o.i32(static_cast<int>(kMagic)).u8(2).u16(kNetProto).u8(q.game).str(q.version).str(q.server).str(q.info).u16(q.port).u8(q.players).u8(q.max).u8(!q.password.empty()); ::sendto(q.udp, reinterpret_cast<const char*>(o.d.data()), static_cast<int>(o.d.size()), 0, reinterpret_cast<sockaddr*>(&a), n); }
        else if (what == 2 && proto == kNetProto) { char ip[64] = {0}; inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip); NetServer s; s.ip = ip; const std::string ver = in.str(); s.name = clean(in.str(), 40); s.info = clean(in.str(), 60); s.port = in.u16(); s.players = in.u8(); s.max = in.u8(); s.password = in.u8() != 0; if (in.bad || game != q.game) continue; bool have = false; for (NetServer& z : found_) if (z.ip == s.ip && z.port == s.port) { z = s; have = true; } if (!have && found_.size() < 64) found_.push_back(s); }
    }
    if (state_ == JOINING && !q.connecting && q.find && q.find->done) {
        if (!q.find->ok) { fail("Could not find the address."); return; } auto k = std::make_unique<Conn>(); k->s = ::socket(q.find->family, SOCK_STREAM, 0); if (k->s == kNo) { fail("Network is not available."); return; } Impl::tune(k->s); k->born = k->last = t;
        if (::connect(k->s, reinterpret_cast<sockaddr*>(&q.find->a), q.find->n) != 0 && !would_block()) { sock_close(k->s); fail("Could not connect to the host."); return; }
        NetOut o; o.i32(static_cast<int>(kMagic)).u16(kNetProto).u8(q.game).str(q.version).str(q.name).str(q.password); Impl::put(*k, M_HELLO, o); k->id = 0; q.c.push_back(std::move(k)); q.connecting = true;
    }
    if (state_ == JOINING && q.connecting && !q.c.empty() && !q.c[0]->hello) {     // a conexao abriu?
        Conn& k = *q.c[0]; fd_set w, e; FD_ZERO(&w); FD_ZERO(&e); FD_SET(k.s, &w); FD_SET(k.s, &e); timeval z{0, 0}; const int r = ::select(static_cast<int>(k.s) + 1, nullptr, &w, &e, &z); int er = 0; socklen_t n = sizeof er; if (r > 0) getsockopt(k.s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&er), &n);
        if ((r > 0 && FD_ISSET(k.s, &e)) || er) { fail("Could not connect to the host. Check the IP, the port (" + std::to_string(q.port) + ", TCP) and the firewall."); return; } if (r <= 0) { if (t - q.t0 > 12) fail("The host did not answer. Check the IP, the port (" + std::to_string(q.port) + ", TCP) and the firewall."); return; }
    }
    if (state_ == JOINING && t - q.t0 > 20) { fail("The host did not answer."); return; }
    if (state_ == HOST) for (int g = 0; g < 8; ++g) { sockaddr_in a{}; socklen_t n = sizeof a; const sock_t s = ::accept(q.listen, reinterpret_cast<sockaddr*>(&a), &n); if (s == kNo) break; if (q.c.size() > 40) { sock_close(s); continue; } Impl::tune(s); auto k = std::make_unique<Conn>(); char ip[64] = {0}; inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip); k->ip = ip; k->s = s; k->last = k->born = t; q.c.push_back(std::move(k)); }
    for (std::size_t i = 0; i < q.c.size();) {
        Conn& k = *q.c[i]; Impl::flush(k); Impl::read(k); std::size_t at = 0; NetMsg m; bool gone = false;
        while (Impl::take(k, at, m)) {
            NetIn in(m.d);
            if (state_ == HOST && !k.hello) {
                std::string why; if (m.type != M_HELLO || static_cast<std::uint32_t>(in.i32()) != kMagic) { gone = true; break; }
                const int proto = in.u16(), game = in.u8(); const std::string ver = in.str(), nm = clean(in.str(), 24), pw = in.str(); int n = 1; for (auto& z : q.c) n += z->hello;
                if (in.bad) why = "Bad request."; else if (game != q.game) why = q.game == NET_TACTICS ? "This is a Fallout Tactics game. Join it from Fallout Tactics." : "This is a Van Buren game. Join it from Van Buren."; else if (proto != kNetProto || ver != q.version) why = "Different F3VB versions: the host has " + q.version + ", you have " + ver + "."; else if (!q.password.empty() && pw != q.password) why = "Wrong password."; else if (q.locked) why = "Game already in progress. Please wait until it finishes."; else if (n >= q.max) why = "The game is full.";
                if (!why.empty()) { NetOut o; o.str(why); Impl::put(k, M_REFUSE, o); Impl::flush(k); gone = true; break; }
                k.hello = true; k.id = q.next_id++; k.name = nm.empty() ? "Player " + std::to_string(k.id) : nm; for (const auto& z : q.c) if (z.get() != &k && z->hello && z->name == k.name) { k.name += " (" + std::to_string(k.id) + ")"; break; }
                NetOut o; o.u8(k.id).str(k.name); Impl::put(k, M_WELCOME, o); peers_.push_back({k.id, k.name, k.ip, 0, true}); joined.push_back(k.id); roster(); continue;
            }
            switch (m.type) {
                case M_WELCOME: if (state_ == JOINING) { me_ = in.u8(); q.name = in.str(); k.hello = true; state_ = CLIENT; joined.push_back(0); } break;
                case M_REFUSE: fail(clean(in.str(), 200)); return;
                case M_PING: { NetOut o; o.f32(in.f32()); Impl::put(k, M_PONG, o); break; }
                case M_PONG: { k.ping = static_cast<float>((t - k.asked) * 1000); for (Peer& p : peers_) if (p.id == k.id) p.ping = k.ping; break; }
                case M_ROSTER: { if (state_ != CLIENT) break; const int n = in.u8(); std::vector<Peer> v; for (int j = 0; j < n && !in.bad; ++j) { Peer p; p.id = in.u8(); p.name = clean(in.str(), 32); p.ping = in.f32(); p.alive = true; if (p.id != me_) v.push_back(p); } if (!in.bad) { for (const Peer& a : v) { bool had = false; for (const Peer& b : peers_) had |= b.id == a.id; if (!had && a.id) joined.push_back(a.id); } for (const Peer& b : peers_) { bool has = false; for (const Peer& a : v) has |= a.id == b.id; if (!has) left.push_back(b.id); } peers_ = std::move(v); } break; }
                case M_BYE: gone = true; break;
                default: if (m.type >= 16 && k.hello) { m.from = k.id; q.q.push_back(std::move(m)); m = NetMsg{}; if (q.q.size() > 20000) { k.dead = true; } } break;
            }
            if (gone) break;
        }
        if (at) k.in.erase(k.in.begin(), k.in.begin() + static_cast<std::ptrdiff_t>(std::min(at, k.in.size())));
        if (k.hello && t - k.asked > 2) { k.asked = t; NetOut o; o.f32(0); Impl::put(k, M_PING, o); }
        if (!k.hello && state_ == HOST && t - k.born > 8) gone = true; if (k.hello && t - k.last > 25) gone = true;
        if (gone || k.dead) { if (state_ == HOST) { drop(i, k.why); continue; } if (state_ == JOINING) fail("Could not connect to the host."); else fail("Connection to server was lost"); return; }
        Impl::flush(k); ++i;
    }
}
void Net::search(NetGame game) {
    Impl& q = *p_; if (state_ == HOST || state_ == CLIENT) return; q.game = game; if (!q.open_udp(0)) return; found_.clear(); NetOut o; o.i32(static_cast<int>(kMagic)).u8(1).u16(kNetProto).u8(game);
    for (const char* ip : {"255.255.255.255", "127.0.0.1"}) { sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(static_cast<std::uint16_t>(kNetPort)); inet_pton(AF_INET, ip, &a.sin_addr); ::sendto(q.udp, reinterpret_cast<const char*>(o.d.data()), static_cast<int>(o.d.size()), 0, reinterpret_cast<sockaddr*>(&a), sizeof a); }
}
std::vector<std::string> Net::my_ips() {
    net_init(); std::vector<std::string> v; const sock_t s = ::socket(AF_INET, SOCK_DGRAM, 0); if (s == kNo) return v; sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(9); inet_pton(AF_INET, "192.0.2.1", &a.sin_addr);      // endereco reservado para documentacao: nada e enviado, so pergunta a rota
    if (::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0) { sockaddr_in b{}; socklen_t n = sizeof b; char ip[64] = {0}; if (::getsockname(s, reinterpret_cast<sockaddr*>(&b), &n) == 0 && inet_ntop(AF_INET, &b.sin_addr, ip, sizeof ip)) v.push_back(ip); } sock_close(s); return v;
}
}  // namespace f3v
