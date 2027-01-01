// v24.2: PNG e JPEG (ver ft_image.h)
#include "ft_image.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "ft_bos.h"

namespace ft {
namespace {
bool fail(std::string& e, const char* s) { e = s; return false; }
std::uint32_t be32(const std::uint8_t* p) { return static_cast<std::uint32_t>(p[0]) << 24 | static_cast<std::uint32_t>(p[1]) << 16 | static_cast<std::uint32_t>(p[2]) << 8 | p[3]; }

// ---------------------------------------------------------------- JPEG
constexpr std::uint8_t kZig[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
struct Huff { int maxc[18]{}, valp[17]{}, minc[17]{}; std::uint8_t val[256]{}; bool ok = false; };
struct Comp { int id = 0, h = 1, v = 1, q = 0, bw = 0, bh = 0, pw = 0, ph = 0, dc = 0, ac = 0, pred = 0; std::vector<std::int16_t> co; std::vector<std::uint8_t> px; };
struct Jpeg {
    const std::uint8_t* d = nullptr; std::size_t n = 0, o = 0; std::uint32_t acc = 0; int bits = 0; bool end = false;
    std::uint16_t qt[4][64]{}; Huff hd[4], ha[4]; std::vector<Comp> c; int w = 0, h = 0, hm = 1, vm = 1, restart = 0, eob = 0; bool prog = false;
    int bit() {
        if (!bits) { unsigned b = 0; if (o < n && !end) { b = d[o]; if (b == 0xFF) { if (o + 1 < n && d[o + 1] == 0) o += 2; else { end = true; b = 0; } } else ++o; } acc = b; bits = 8; }
        return acc >> --bits & 1;
    }
    int get(int k) { int v = 0; while (k--) v = v << 1 | bit(); return v; }
    int ext(int k) { if (!k) return 0; const int v = get(k); return v < (1 << (k - 1)) ? v - (1 << k) + 1 : v; }
    int sym(const Huff& t) { int code = 0; for (int l = 1; l <= 16; ++l) { code = code << 1 | bit(); if (t.maxc[l] >= 0 && code <= t.maxc[l]) return t.val[(t.valp[l] + code - t.minc[l]) & 255]; } return 0; }
    void block(Comp& k, std::int16_t* b, int ss, int se, int ah, int al) {
        if (!prog) {
            const int t = sym(hd[k.dc]); k.pred += ext(t & 15); b[0] = static_cast<std::int16_t>(k.pred);
            for (int i = 1; i < 64;) { const int rs = sym(ha[k.ac]), r = rs >> 4, s = rs & 15; if (!s) { if (r != 15) break; i += 16; continue; } i += r; if (i > 63) break; b[kZig[i++]] = static_cast<std::int16_t>(ext(s)); }
            return;
        }
        if (ss == 0) { if (!ah) { k.pred += ext(sym(hd[k.dc]) & 15); b[0] = static_cast<std::int16_t>(k.pred * (1 << al)); } else if (bit()) b[0] = static_cast<std::int16_t>(b[0] | (1 << al)); return; }
        if (!ah) {
            if (eob > 0) { --eob; return; }
            for (int i = ss; i <= se;) { const int rs = sym(ha[k.ac]), r = rs >> 4, s = rs & 15; if (!s) { if (r < 15) { eob = (1 << r) - 1 + (r ? get(r) : 0); break; } i += 16; continue; } i += r; if (i > 63) break; b[kZig[i++]] = static_cast<std::int16_t>(ext(s) * (1 << al)); }
            return;
        }
        const int p1 = 1 << al, m1 = -(1 << al); int i = ss;
        auto refine = [&](std::int16_t& v) { if (bit() && !(v & p1)) v = static_cast<std::int16_t>(v + (v >= 0 ? p1 : m1)); };
        if (!eob) for (; i <= se; ++i) {
            const int rs = sym(ha[k.ac]); int r = rs >> 4, s = rs & 15, v = 0;
            if (s) v = bit() ? p1 : m1; else if (r < 15) { eob = (1 << r) + (r ? get(r) : 0); break; }
            for (; i <= se; ++i) { std::int16_t& x = b[kZig[i]]; if (x) refine(x); else { if (!r) { if (v) x = static_cast<std::int16_t>(v); break; } --r; } }
            if (end) break;
        }
        if (eob > 0) { for (; i <= se; ++i) { std::int16_t& x = b[kZig[i]]; if (x) refine(x); } --eob; }
    }
    void scan(const std::vector<int>& who, int ss, int se, int ah, int al) {
        bits = 0; end = false; eob = 0; for (Comp& k : c) k.pred = 0;
        const int mw = (w + 8 * hm - 1) / (8 * hm), mh = (h + 8 * vm - 1) / (8 * vm); int left = restart;
        auto mark = [&]() { if (restart && --left == 0) { bits = 0; end = false; while (o + 1 < n && !(d[o] == 0xFF && d[o + 1] >= 0xD0 && d[o + 1] <= 0xD7)) { if (d[o] == 0xFF && d[o + 1] && d[o + 1] != 0xFF) return; ++o; } if (o + 1 < n) o += 2; for (Comp& k : c) k.pred = 0; eob = 0; left = restart; } };
        if (who.size() == 1) { Comp& k = c[static_cast<std::size_t>(who[0])]; const int bw = (w * k.h + 8 * hm - 1) / (8 * hm), bh = (h * k.v + 8 * vm - 1) / (8 * vm); for (int y = 0; y < bh; ++y) for (int x = 0; x < bw; ++x) { block(k, &k.co[static_cast<std::size_t>(y * k.bw + x) * 64], ss, se, ah, al); mark(); } }
        else for (int m = 0; m < mw * mh; ++m) { for (const int i : who) { Comp& k = c[static_cast<std::size_t>(i)]; for (int v = 0; v < k.v; ++v) for (int u = 0; u < k.h; ++u) block(k, &k.co[static_cast<std::size_t>((m / mw * k.v + v) * k.bw + m % mw * k.h + u) * 64], ss, se, ah, al); } mark(); }
    }
    void idct(Comp& k) const {
        static float t[8][8]; static const bool once = [] { for (int x = 0; x < 8; ++x) for (int u = 0; u < 8; ++u) t[x][u] = static_cast<float>((u ? 0.5 : 0.35355339059327) * std::cos((2 * x + 1) * u * 3.14159265358979 / 16)); return true; }(); (void)once;
        k.px.assign(static_cast<std::size_t>(k.pw) * static_cast<std::size_t>(k.ph), 128); const std::uint16_t* q = qt[k.q];
        for (int by = 0; by < k.bh; ++by) for (int bx = 0; bx < k.bw; ++bx) {
            const std::int16_t* b = &k.co[static_cast<std::size_t>(by * k.bw + bx) * 64]; float a[64], r[64];
            for (int i = 0; i < 64; ++i) a[i] = static_cast<float>(b[i] * q[i]);
            for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) { float s = 0; for (int u = 0; u < 8; ++u) s += a[y * 8 + u] * t[x][u]; r[y * 8 + x] = s; }
            for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) { float s = 0; for (int v = 0; v < 8; ++v) s += r[v * 8 + x] * t[y][v]; k.px[static_cast<std::size_t>((by * 8 + y) * k.pw + bx * 8 + x)] = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(s)) + 128, 0, 255)); }
        }
    }
    bool run(std::string& err) {
        if (n < 4 || d[0] != 0xFF || d[1] != 0xD8) return fail(err, "nao e JPEG");
        o = 2;
        while (o + 4 <= n) {
            if (d[o] != 0xFF) { ++o; continue; }
            const int m = d[o + 1]; if (m == 0xFF || m == 0 || (m >= 0xD0 && m <= 0xD8)) { o += m == 0xFF ? 1 : 2; continue; }
            if (m == 0xD9) break;
            const std::size_t L = static_cast<std::size_t>(d[o + 2]) << 8 | d[o + 3], p = o + 4, e = o + 2 + L; if (L < 2 || e > n) return fail(err, "JPEG cortado");
            if (m == 0xDB) { for (std::size_t i = p; i < e;) { const int pq = d[i] >> 4, tq = d[i] & 15; ++i; if (tq > 3 || i + (pq ? 128u : 64u) > e) return fail(err, "tabela JPEG invalida"); for (int j = 0; j < 64; ++j) { qt[tq][kZig[j]] = pq ? static_cast<std::uint16_t>(d[i] << 8 | d[i + 1]) : d[i]; i += pq ? 2 : 1; } } }
            else if (m == 0xC4) { for (std::size_t i = p; i + 17 <= e;) { const int tc = d[i] >> 4, th = d[i] & 15; if (tc > 1 || th > 3) return fail(err, "Huffman JPEG invalido"); Huff& t = tc ? ha[th] : hd[th]; t = Huff{}; const std::uint8_t* cnt = &d[i + 1]; i += 17; int tot = 0, code = 0; for (int l = 1; l <= 16; ++l) { t.valp[l] = tot; t.minc[l] = code; code += cnt[l - 1]; tot += cnt[l - 1]; t.maxc[l] = cnt[l - 1] ? code - 1 : -1; code <<= 1; } if (tot > 256 || i + static_cast<std::size_t>(tot) > e) return fail(err, "Huffman JPEG invalido"); std::memcpy(t.val, &d[i], static_cast<std::size_t>(tot)); t.ok = true; i += static_cast<std::size_t>(tot); } }
            else if (m == 0xC0 || m == 0xC1 || m == 0xC2) {
                if (!c.empty() || e - p < 6 || d[p] != 8) return fail(err, "JPEG de tipo desconhecido");
                prog = m == 0xC2; h = d[p + 1] << 8 | d[p + 2]; w = d[p + 3] << 8 | d[p + 4]; const int nc = d[p + 5]; if (w <= 0 || h <= 0 || w > 8192 || h > 8192 || (nc != 1 && nc != 3) || e - p < 6u + 3u * static_cast<unsigned>(nc)) return fail(err, "tamanho JPEG invalido");
                for (int i = 0; i < nc; ++i) { const std::uint8_t* q = &d[p + 6 + static_cast<std::size_t>(i) * 3]; Comp k; k.id = q[0]; k.h = q[1] >> 4; k.v = q[1] & 15; k.q = q[2] & 3; if (k.h < 1 || k.h > 4 || k.v < 1 || k.v > 4) return fail(err, "JPEG invalido"); hm = std::max(hm, k.h); vm = std::max(vm, k.v); c.push_back(k); }
                for (Comp& k : c) { k.bw = (w + 8 * hm - 1) / (8 * hm) * k.h; k.bh = (h + 8 * vm - 1) / (8 * vm) * k.v; k.pw = k.bw * 8; k.ph = k.bh * 8; k.co.assign(static_cast<std::size_t>(k.bw) * static_cast<std::size_t>(k.bh) * 64, 0); }
            }
            else if (m == 0xDD && L >= 4) restart = d[p] << 8 | d[p + 1];
            else if (m == 0xDA) {
                const std::size_t ns = d[p]; if (c.empty() || ns < 1 || ns > c.size() || e - p < 4 + 2 * ns) return fail(err, "varredura JPEG invalida"); std::vector<int> who;
                for (std::size_t i = 0; i < ns; ++i) for (std::size_t k = 0; k < c.size(); ++k) if (c[k].id == d[p + 1 + i * 2]) { c[k].dc = d[p + 2 + i * 2] >> 4 & 3; c[k].ac = d[p + 2 + i * 2] & 3; who.push_back(static_cast<int>(k)); }
                if (who.empty()) return fail(err, "varredura JPEG invalida"); const int ss = std::min<int>(d[e - 3], 63), se = std::min<int>(d[e - 2], 63); o = e; scan(who, ss, se, d[e - 1] >> 4, d[e - 1] & 15);
                while (o + 1 < n && !(d[o] == 0xFF && d[o + 1] && !(d[o + 1] >= 0xD0 && d[o + 1] <= 0xD7))) ++o;
                continue;
            }
            o = e;
        }
        if (c.empty()) return fail(err, "JPEG sem imagem");
        for (Comp& k : c) idct(k);
        return true;
    }
};
}  // namespace

bool read_jpeg(const std::uint8_t* d, std::size_t n, std::vector<std::uint8_t>& out, int& w, int& h, std::string& err) {
    Jpeg j; j.d = d; j.n = n; if (!j.run(err)) return false;
    w = j.w; h = j.h; out.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    auto at = [&](const Comp& k, int x, int y) -> float {          // amplia a cor de forma suave, com o centro no lugar certo
        if (k.h == j.hm && k.v == j.vm) return k.px[static_cast<std::size_t>(y * k.pw + x)];
        const float fx = std::max(0.f, (static_cast<float>(x) + 0.5f) * static_cast<float>(k.h) / static_cast<float>(j.hm) - 0.5f), fy = std::max(0.f, (static_cast<float>(y) + 0.5f) * static_cast<float>(k.v) / static_cast<float>(j.vm) - 0.5f);
        const int x0 = static_cast<int>(fx), y0 = static_cast<int>(fy), x1 = std::min(x0 + 1, k.pw - 1), y1 = std::min(y0 + 1, k.ph - 1); const float a = fx - static_cast<float>(x0), b = fy - static_cast<float>(y0);
        auto P = [&](int u, int v) { return static_cast<float>(k.px[static_cast<std::size_t>(v * k.pw + u)]); }; return (P(x0, y0) * (1 - a) + P(x1, y0) * a) * (1 - b) + (P(x0, y1) * (1 - a) + P(x1, y1) * a) * b;
    };
    auto u8 = [](float v) { return static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(v)), 0, 255)); };
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        std::uint8_t* q = &out[static_cast<std::size_t>(y * w + x) * 4]; const float Y = at(j.c[0], x, y); q[3] = 255;
        if (j.c.size() < 3) { q[0] = q[1] = q[2] = u8(Y); continue; }
        const float cb = at(j.c[1], x, y) - 128, cr = at(j.c[2], x, y) - 128; q[0] = u8(Y + 1.402f * cr); q[1] = u8(Y - 0.344136f * cb - 0.714136f * cr); q[2] = u8(Y + 1.772f * cb);
    }
    return true;
}

bool read_png(const std::uint8_t* d, std::size_t n, std::vector<std::uint8_t>& out, int& w, int& h, std::string& err) {
    static const std::uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10}; if (n < 33 || std::memcmp(d, sig, 8) != 0) return fail(err, "nao e PNG");
    std::vector<std::uint8_t> z, pal, tr; int type = -1; std::size_t o = 8; w = h = 0;
    while (o + 12 <= n) {
        const std::size_t L = be32(d + o); const std::uint8_t* t = d + o + 4; const std::uint8_t* p = d + o + 8; if (L > n || o + 12 + L > n) return fail(err, "PNG cortado");
        if (!std::memcmp(t, "IHDR", 4) && L >= 13) { w = static_cast<int>(be32(p)); h = static_cast<int>(be32(p + 4)); type = p[9]; if (w <= 0 || h <= 0 || w > 8192 || h > 8192 || p[8] != 8 || p[12] || (type != 0 && type != 2 && type != 3 && type != 4 && type != 6)) return fail(err, "PNG de tipo nao suportado"); }
        else if (!std::memcmp(t, "PLTE", 4)) pal.assign(p, p + L); else if (!std::memcmp(t, "tRNS", 4)) tr.assign(p, p + L); else if (!std::memcmp(t, "IDAT", 4)) z.insert(z.end(), p, p + L); else if (!std::memcmp(t, "IEND", 4)) break;
        o += 12 + L;
    }
    if (type < 0 || z.size() < 6) return fail(err, "PNG sem imagem");
    const int bpp = type == 6 ? 4 : type == 2 ? 3 : type == 4 ? 2 : 1; const std::size_t row = static_cast<std::size_t>(w) * static_cast<std::size_t>(bpp), need = (row + 1) * static_cast<std::size_t>(h); std::vector<std::uint8_t> r;
    if (!inflate_raw(z.data() + 2, z.size() - 2, r, need, err)) return false; if (r.size() < need) return fail(err, "PNG curto");
    out.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4); std::vector<std::uint8_t> prev(row, 0);
    for (int y = 0; y < h; ++y) {
        std::uint8_t* s = &r[static_cast<std::size_t>(y) * (row + 1)]; const int f = *s++; const std::size_t B = static_cast<std::size_t>(bpp);
        for (std::size_t i = 0; i < row; ++i) { const int a = i >= B ? s[i - B] : 0, b = prev[i], c = i >= B ? prev[i - B] : 0; int v = 0; if (f == 1) v = a; else if (f == 2) v = b; else if (f == 3) v = (a + b) / 2; else if (f == 4) { const int q = a + b - c, pa = std::abs(q - a), pb = std::abs(q - b), pc = std::abs(q - c); v = pa <= pb && pa <= pc ? a : pb <= pc ? b : c; } s[i] = static_cast<std::uint8_t>(s[i] + v); }
        std::memcpy(prev.data(), s, row);
        for (int x = 0; x < w; ++x) { const std::uint8_t* p = s + static_cast<std::size_t>(x) * B; std::uint8_t* q = &out[static_cast<std::size_t>(y * w + x) * 4]; if (type == 3) { const std::size_t k = p[0]; for (std::size_t c = 0; c < 3; ++c) q[c] = k * 3 + c < pal.size() ? pal[k * 3 + c] : 0; q[3] = k < tr.size() ? tr[k] : 255; } else if (type == 0 || type == 4) { q[0] = q[1] = q[2] = p[0]; q[3] = type == 4 ? p[1] : 255; } else { q[0] = p[0]; q[1] = p[1]; q[2] = p[2]; q[3] = type == 6 ? p[3] : 255; } }
    }
    return true;
}
}  // namespace ft
