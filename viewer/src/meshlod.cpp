// v24.1: ver meshlod.h
#include "meshlod.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <queue>
#include <unordered_map>

namespace f3v {
namespace {
struct Quadric {                                          // matriz simetrica 4x4
    double q[10] = {};
    void add(double a, double b, double c, double d, double w) { const double v[10] = {a * a, a * b, a * c, a * d, b * b, b * c, b * d, c * c, c * d, d * d}; for (int i = 0; i < 10; ++i) q[i] += w * v[i]; }
    void add(const Quadric& o) { for (int i = 0; i < 10; ++i) q[i] += o.q[i]; }
    double at(const double* p) const {
        const double x = p[0], y = p[1], z = p[2];
        return q[0] * x * x + 2 * q[1] * x * y + 2 * q[2] * x * z + 2 * q[3] * x + q[4] * y * y + 2 * q[5] * y * z + 2 * q[6] * y + q[7] * z * z + 2 * q[8] * z + q[9];
    }
};
struct Edge { double cost; std::uint32_t from, to, stamp; bool operator<(const Edge& o) const { return cost > o.cost; } };
}  // namespace

std::vector<std::uint32_t> simplify_mesh(const std::vector<float>& pos, const std::vector<std::uint32_t>& idx, std::size_t target) {
    const std::size_t nv = pos.size() / 3, nt = idx.size() / 3;
    if (nt <= target || nt < 8 || nv == 0) return idx;
    for (std::uint32_t i : idx) if (i >= nv) return idx;
    // "ponto" = posicao unica; varios vertices (cunhas) podem dividir um ponto, com UV ou normal diferentes
    std::vector<std::uint32_t> pt(nv); std::vector<std::uint32_t> rep;
    { std::map<std::array<float, 3>, std::uint32_t> seen; for (std::uint32_t v = 0; v < nv; ++v) { const auto [it, novo] = seen.emplace(std::array<float, 3>{pos[v * 3], pos[v * 3 + 1], pos[v * 3 + 2]}, static_cast<std::uint32_t>(rep.size())); if (novo) rep.push_back(v); pt[v] = it->second; } }
    const std::size_t np = rep.size();
    std::vector<std::array<std::uint32_t, 3>> tri(nt); std::vector<char> dead(nt, 0), lock(np, 0); std::vector<std::vector<std::uint32_t>> of(np); std::size_t live = nt;
    for (std::size_t t = 0; t < nt; ++t) {
        for (std::size_t k = 0; k < 3; ++k) tri[t][k] = idx[t * 3 + k];
        const std::uint32_t a = pt[tri[t][0]], b = pt[tri[t][1]], c = pt[tri[t][2]];
        if (a == b || b == c || a == c) { dead[t] = 1; --live; continue; }                 // ja nasceu sem area
        of[a].push_back(static_cast<std::uint32_t>(t)); of[b].push_back(static_cast<std::uint32_t>(t)); of[c].push_back(static_cast<std::uint32_t>(t));
    }
    auto P = [&](std::uint32_t p, double* o) { for (std::size_t k = 0; k < 3; ++k) o[k] = static_cast<double>(pos[rep[p] * 3 + k]); };
    // travas: borda aberta (aresta com um triangulo so, ou com mais de dois)
    { std::unordered_map<std::uint64_t, int> n; auto key = [](std::uint32_t a, std::uint32_t b) { if (a > b) std::swap(a, b); return (static_cast<std::uint64_t>(a) << 32) | b; };
      for (std::size_t t = 0; t < nt; ++t) if (!dead[t]) for (std::size_t k = 0; k < 3; ++k) ++n[key(pt[tri[t][k]], pt[tri[t][(k + 1) % 3]])];
      for (const auto& [k, c] : n) if (c != 2) lock[k >> 32] = lock[k & 0xFFFFFFFFu] = 1; }
    auto normal = [&](std::uint32_t p0, std::uint32_t p1, std::uint32_t p2, double* n) {
        double a[3], b[3], c[3]; P(p0, a); P(p1, b); P(p2, c); double u[3], w[3]; for (int k = 0; k < 3; ++k) { u[k] = b[k] - a[k]; w[k] = c[k] - a[k]; }
        n[0] = u[1] * w[2] - u[2] * w[1]; n[1] = u[2] * w[0] - u[0] * w[2]; n[2] = u[0] * w[1] - u[1] * w[0]; return std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    };
    std::vector<Quadric> Q(np);
    for (std::size_t t = 0; t < nt; ++t) { if (dead[t]) continue; double n[3], a[3]; const std::uint32_t p[3] = {pt[tri[t][0]], pt[tri[t][1]], pt[tri[t][2]]}; const double l = normal(p[0], p[1], p[2], n); if (l < 1e-18) continue; P(p[0], a); for (double& x : n) x /= l; const double d = -(n[0] * a[0] + n[1] * a[1] + n[2] * a[2]); for (std::uint32_t v : p) Q[v].add(n[0], n[1], n[2], d, l); }
    std::vector<std::uint32_t> stamp(np, 0); std::priority_queue<Edge> pq;
    auto push = [&](std::uint32_t from, std::uint32_t to) { if (lock[from]) return; Quadric q = Q[from]; q.add(Q[to]); double p[3], f[3]; P(to, p); P(from, f); const double len = (p[0] - f[0]) * (p[0] - f[0]) + (p[1] - f[1]) * (p[1] - f[1]) + (p[2] - f[2]) * (p[2] - f[2]); pq.push({q.at(p) + len * 1e-9, from, to, stamp[from] + stamp[to]}); };
    for (std::size_t t = 0; t < nt; ++t) if (!dead[t]) for (std::size_t k = 0; k < 3; ++k) { const std::uint32_t a = pt[tri[t][k]], b = pt[tri[t][(k + 1) % 3]]; push(a, b); push(b, a); }
    std::vector<std::pair<std::uint32_t, std::uint32_t>> to_wedge;      // cunha do ponto que sai -> cunha do ponto que fica
    while (live > target && !pq.empty()) {
        const Edge e = pq.top(); pq.pop();
        if (of[e.from].empty() || of[e.to].empty() || e.stamp != stamp[e.from] + stamp[e.to]) continue;
        // os triangulos que somem dizem para qual cunha cada cunha vai. Cunha sem par = a costura rasgaria: nao colapsa
        to_wedge.clear(); int dying = 0;
        for (std::uint32_t t : of[e.from]) {
            if (dead[t]) continue; int kf = -1, kt = -1; for (int k = 0; k < 3; ++k) { if (pt[tri[t][static_cast<std::size_t>(k)]] == e.from) kf = k; if (pt[tri[t][static_cast<std::size_t>(k)]] == e.to) kt = k; }
            if (kt >= 0) { ++dying; to_wedge.push_back({tri[t][static_cast<std::size_t>(kf)], tri[t][static_cast<std::size_t>(kt)]}); }
        }
        if (dying != 2) continue;
        auto wedge = [&](std::uint32_t v) { for (const auto& [a, b] : to_wedge) if (a == v) return static_cast<long long>(b); return -1ll; };
        bool ok = to_wedge[0].first != to_wedge[1].first || to_wedge[0].second == to_wedge[1].second;      // uma cunha nao pode ir para duas
        for (std::uint32_t t : of[e.from]) {
            if (dead[t]) continue; std::uint32_t p[3] = {pt[tri[t][0]], pt[tri[t][1]], pt[tri[t][2]]}; if (p[0] == e.to || p[1] == e.to || p[2] == e.to) continue;
            double a[3], b[3]; const double la = normal(p[0], p[1], p[2], a); for (std::size_t k = 0; k < 3; ++k) if (p[k] == e.from) { p[k] = e.to; if (wedge(tri[t][k]) < 0) ok = false; }
            const double lb = normal(p[0], p[1], p[2], b); if (!ok || lb < 1e-14 || a[0] * b[0] + a[1] * b[1] + a[2] * b[2] < 0.3 * la * lb) { ok = false; break; }      // viraria do avesso ou perderia a area
        }
        if (!ok) continue;
        for (std::uint32_t t : of[e.from]) {
            if (dead[t]) continue; bool dies = false; for (std::uint32_t v : tri[t]) dies |= pt[v] == e.to;
            if (dies) { dead[t] = 1; --live; continue; }
            for (std::uint32_t& v : tri[t]) if (pt[v] == e.from) v = static_cast<std::uint32_t>(wedge(v)); of[e.to].push_back(t);
        }
        of[e.from].clear(); Q[e.to].add(Q[e.from]); ++stamp[e.to]; ++stamp[e.from];
        std::erase_if(of[e.to], [&](std::uint32_t t) { return dead[t] != 0; });
        for (std::uint32_t t : of[e.to]) for (std::uint32_t v : tri[t]) if (pt[v] != e.to) { push(e.to, pt[v]); push(pt[v], e.to); }
    }
    std::vector<std::uint32_t> out; out.reserve(live * 3);
    for (std::size_t t = 0; t < nt; ++t) if (!dead[t]) out.insert(out.end(), tri[t].begin(), tri[t].end());
    return out.empty() ? idx : out;
}
}  // namespace f3v
