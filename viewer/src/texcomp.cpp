// v23.3: codificadores BC1/BC3/ASTC 4x4 proprios (ver texcomp.h).
#include "texcomp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <thread>

namespace f3v {

namespace {

using Px = std::array<int, 4>;

// os 16 pixels do bloco (bx, by); fora da imagem repete a borda
void fetch_block(const Image& img, int bx, int by, Px (&p)[16]) {
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) {
        const int sx = std::min(bx * 4 + x, static_cast<int>(img.w) - 1), sy = std::min(by * 4 + y, static_cast<int>(img.h) - 1);
        const std::uint8_t* s = &img.rgba[(static_cast<std::size_t>(sy) * static_cast<std::size_t>(img.w) + static_cast<std::size_t>(sx)) * 4];
        p[y * 4 + x] = {s[0], s[1], s[2], s[3]};
    }
}

int clamp255(double v) { return static_cast<int>(std::clamp(std::lround(v), 0L, 255L)); }

// eixo principal (n = 3 ou 4 canais) e as pontas da projecao: e0 = minimo, e1 = maximo
void principal_endpoints(const Px (&p)[16], int n, Px& e0, Px& e1) {
    double m[4] = {0, 0, 0, 0};
    for (const Px& q : p) for (int c = 0; c < n; ++c) m[c] += q[c];
    for (int c = 0; c < n; ++c) m[c] /= 16.0;
    double cov[4][4] = {};
    for (const Px& q : p) for (int a = 0; a < n; ++a) for (int b = 0; b < n; ++b) cov[a][b] += (q[a] - m[a]) * (q[b] - m[b]);
    // comeca pela diagonal da caixa (estavel quando a covariancia e quase nula)
    double ax[4] = {0, 0, 0, 0};
    for (int c = 0; c < n; ++c) {
        int lo = 255, hi = 0;
        for (const Px& q : p) { lo = std::min(lo, q[c]); hi = std::max(hi, q[c]); }
        ax[c] = hi - lo;
    }
    if (ax[0] + ax[1] + ax[2] + (n > 3 ? ax[3] : 0) == 0) { for (int c = 0; c < 4; ++c) e0[c] = e1[c] = clamp255(m[c] * (c < n ? 1 : 0)); if (n == 3) e0[3] = e1[3] = 255; return; }
    for (int it = 0; it < 8; ++it) {
        double nx[4] = {0, 0, 0, 0}, len = 0;
        for (int a = 0; a < n; ++a) for (int b = 0; b < n; ++b) nx[a] += cov[a][b] * ax[b];
        for (int a = 0; a < n; ++a) len += nx[a] * nx[a];
        if (len < 1e-12) break;
        len = std::sqrt(len);
        for (int a = 0; a < n; ++a) ax[a] = nx[a] / len;
    }
    double l2 = 0; for (int a = 0; a < n; ++a) l2 += ax[a] * ax[a];
    if (l2 < 1e-12) { ax[0] = ax[1] = ax[2] = 1; l2 = 3; }
    const double il = 1.0 / std::sqrt(l2);
    for (int a = 0; a < n; ++a) ax[a] *= il;
    double tmin = 1e9, tmax = -1e9;
    for (const Px& q : p) {
        double t = 0; for (int a = 0; a < n; ++a) t += (q[a] - m[a]) * ax[a];
        tmin = std::min(tmin, t); tmax = std::max(tmax, t);
    }
    for (int a = 0; a < n; ++a) { e0[a] = clamp255(m[a] + ax[a] * tmin); e1[a] = clamp255(m[a] + ax[a] * tmax); }
    if (n == 3) e0[3] = e1[3] = 255;
}

// minimos quadrados das duas pontas dados os pesos f_i (fracao de e1 em cada pixel), canal a canal
bool refine_endpoints(const Px (&p)[16], const double (&f)[16], int n, Px& e0, Px& e1) {
    double aa = 0, ab = 0, bb = 0;
    for (int i = 0; i < 16; ++i) { const double a = 1.0 - f[i], b = f[i]; aa += a * a; ab += a * b; bb += b * b; }
    const double det = aa * bb - ab * ab;
    if (std::fabs(det) < 1e-9) return false;
    for (int c = 0; c < n; ++c) {
        double ax = 0, bx = 0;
        for (int i = 0; i < 16; ++i) { ax += (1.0 - f[i]) * p[i][c]; bx += f[i] * p[i][c]; }
        e0[c] = clamp255((ax * bb - bx * ab) / det);
        e1[c] = clamp255((bx * aa - ax * ab) / det);
    }
    return true;
}

// ---------------------------------------------------------------- BC1 / BC3
int to565(const Px& c) {
    const int r = (c[0] * 31 + 127) / 255, g = (c[1] * 63 + 127) / 255, b = (c[2] * 31 + 127) / 255;
    return (r << 11) | (g << 5) | b;
}
Px from565(int v) {
    const int r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
    return {(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2), 255};
}
int dist3(const Px& a, const Px& b) { const int r = a[0] - b[0], g = a[1] - b[1], bl = a[2] - b[2]; return r * r + g * g + bl * bl; }

// bloco de cor do BC1 (8 bytes), sempre no modo de 4 cores (c0 > c1); devolve o erro
long bc1_color_block(const Px (&p)[16], std::uint8_t* o) {
    Px e0{}, e1{};
    principal_endpoints(p, 3, e0, e1);
    long best_err = -1;
    std::uint8_t best[8] = {};
    for (int pass = 0; pass < 2; ++pass) {
        int c0 = to565(e1), c1 = to565(e0);
        if (c0 < c1) std::swap(c0, c1);
        Px pal[4];
        pal[0] = from565(c0); pal[1] = from565(c1);
        for (int c = 0; c < 3; ++c) { pal[2][c] = (2 * pal[0][c] + pal[1][c]) / 3; pal[3][c] = (pal[0][c] + 2 * pal[1][c]) / 3; }
        std::uint32_t idx = 0; long err = 0; double f[16];
        static const double kFrac[4] = {1.0, 0.0, 2.0 / 3.0, 1.0 / 3.0};   // fracao de pal[0]
        for (int i = 0; i < 16; ++i) {
            int bi = 0, bd = dist3(p[i], pal[0]);
            for (int k = 1; k < 4; ++k) { const int d = dist3(p[i], pal[k]); if (d < bd) { bd = d; bi = k; } }
            if (c0 == c1) bi = 0;
            idx |= static_cast<std::uint32_t>(bi) << (2 * i);
            err += bd; f[i] = kFrac[bi];
        }
        if (best_err < 0 || err < best_err) {
            best_err = err;
            best[0] = static_cast<std::uint8_t>(c0); best[1] = static_cast<std::uint8_t>(c0 >> 8);
            best[2] = static_cast<std::uint8_t>(c1); best[3] = static_cast<std::uint8_t>(c1 >> 8);
            for (int k = 0; k < 4; ++k) best[4 + k] = static_cast<std::uint8_t>(idx >> (8 * k));
        }
        // segunda passada: pontas refeitas por minimos quadrados (f = fracao de pal[0], que vira e1 aqui)
        Px n0 = e0, n1 = e1;
        double g[16]; for (int i = 0; i < 16; ++i) g[i] = f[i];
        if (!refine_endpoints(p, g, 3, n0, n1)) break;
        e0 = n0; e1 = n1;
    }
    std::memcpy(o, best, 8);
    return best_err;
}

void bc3_alpha_block(const Px (&p)[16], std::uint8_t* o) {
    int a0 = 0, a1 = 255;
    for (const Px& q : p) { a0 = std::max(a0, q[3]); a1 = std::min(a1, q[3]); }
    o[0] = static_cast<std::uint8_t>(a0); o[1] = static_cast<std::uint8_t>(a1);
    std::uint64_t bits = 0;
    if (a0 != a1) {
        int v[8] = {a0, a1, 0, 0, 0, 0, 0, 0};
        for (int k = 2; k < 8; ++k) v[k] = ((8 - k) * a0 + (k - 1) * a1) / 7;
        for (int i = 0; i < 16; ++i) {
            int bi = 0, bd = 1 << 20;
            for (int k = 0; k < 8; ++k) { const int d = std::abs(p[i][3] - v[k]); if (d < bd) { bd = d; bi = k; } }
            bits |= static_cast<std::uint64_t>(bi) << (3 * i);
        }
    }
    for (int k = 0; k < 6; ++k) o[2 + k] = static_cast<std::uint8_t>(bits >> (8 * k));
}

// ---------------------------------------------------------------- ASTC 4x4
const int kW4[4] = {0, 21, 43, 64};                       // pesos de 2 bits desquantizados (0..64)
const int kW8[8] = {0, 9, 18, 27, 37, 46, 55, 64};       // pesos de 3 bits
constexpr int kModeOpaque = 0x053, kModeAlpha = 0x042;

int astc_lerp(int c0, int c1, int w) { return (((c0 * 257) * (64 - w) + (c1 * 257) * w + 32) >> 6) >> 8; }

struct Bits128 {
    std::uint8_t b[16] = {};
    void put(int pos, int nbits, std::uint32_t v) { for (int i = 0; i < nbits; ++i) if ((v >> i) & 1u) b[(pos + i) >> 3] |= static_cast<std::uint8_t>(1u << ((pos + i) & 7)); }
    std::uint32_t get(int pos, int nbits) const { std::uint32_t v = 0; for (int i = 0; i < nbits; ++i) if ((b[(pos + i) >> 3] >> ((pos + i) & 7)) & 1u) v |= 1u << i; return v; }
};

void astc_block(const Px (&p)[16], std::uint8_t* out) {
    bool alpha = false;
    for (const Px& q : p) if (q[3] != 255) alpha = true;
    const int n = alpha ? 4 : 3, levels = alpha ? 4 : 8;
    const int* W = alpha ? kW4 : kW8;
    Px e0{}, e1{};
    principal_endpoints(p, n, e0, e1);
    int best_w[16] = {}; Px be0{}, be1{}; long best_err = -1;
    for (int pass = 0; pass < 3; ++pass) {
        // o decodificador troca as pontas pela "contracao de azul" se a soma RGB de e1 for menor: garante soma(e1) >= soma(e0)
        if (e1[0] + e1[1] + e1[2] < e0[0] + e0[1] + e0[2]) std::swap(e0, e1);
        int wi[16]; long err = 0; double f[16];
        double dl = 0; for (int c = 0; c < n; ++c) dl += static_cast<double>(e1[c] - e0[c]) * (e1[c] - e0[c]);
        for (int i = 0; i < 16; ++i) {
            // projecao na reta e0->e1 da o nivel mais provavel; confere so ele e os vizinhos (3x mais rapido que todos)
            double t = 0; for (int c = 0; c < n; ++c) t += static_cast<double>(p[i][c] - e0[c]) * (e1[c] - e0[c]);
            t = dl > 0 ? std::clamp(t / dl, 0.0, 1.0) : 0.0;
            const int guess = static_cast<int>(std::lround(t * (levels - 1)));
            int bi = 0; long bd = -1;
            for (int k = std::max(0, guess - 1); k <= std::min(levels - 1, guess + 1); ++k) {
                long d = 0;
                for (int c = 0; c < n; ++c) { const int v = astc_lerp(e0[c], e1[c], W[k]) - p[i][c]; d += static_cast<long>(v) * v; }
                if (bd < 0 || d < bd) { bd = d; bi = k; }
            }
            wi[i] = bi; err += bd; f[i] = W[bi] / 64.0;
        }
        if (best_err < 0 || err < best_err) { best_err = err; std::memcpy(best_w, wi, sizeof wi); be0 = e0; be1 = e1; }
        Px n0 = e0, n1 = e1;
        if (!refine_endpoints(p, f, n, n0, n1)) break;
        if (n0 == e0 && n1 == e1) break;
        e0 = n0; e1 = n1;
    }
    Bits128 B;
    B.put(0, 11, static_cast<std::uint32_t>(alpha ? kModeAlpha : kModeOpaque));
    B.put(11, 2, 0);                                     // 1 particao
    B.put(13, 4, alpha ? 12u : 8u);                      // CEM 12 = RGBA direto, CEM 8 = RGB direto
    const int vals[8] = {be0[0], be1[0], be0[1], be1[1], be0[2], be1[2], be0[3], be1[3]};
    for (int k = 0; k < 2 * n; ++k) B.put(17 + 8 * k, 8, static_cast<std::uint32_t>(vals[k]));
    const int wb = alpha ? 2 : 3;                        // pesos: do bit 127 para baixo, com os bits invertidos
    for (int i = 0; i < 16; ++i) for (int k = 0; k < wb; ++k) if ((best_w[i] >> k) & 1) { const int pos = 127 - (wb * i + k); B.b[pos >> 3] |= static_cast<std::uint8_t>(1u << (pos & 7)); }
    std::memcpy(out, B.b, 16);
}

template <typename F>
void each_block(const Image& img, std::size_t bytes_per_block, std::vector<std::uint8_t>& out, F fn) {
    const int bw = (static_cast<int>(img.w) + 3) / 4, bh = (static_cast<int>(img.h) + 3) / 4;
    out.assign(static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh) * bytes_per_block, 0);
    auto rows = [&](int y0, int y1) {
        Px p[16];
        for (int by = y0; by < y1; ++by) for (int bx = 0; bx < bw; ++bx) {
            fetch_block(img, bx, by, p);
            fn(p, &out[(static_cast<std::size_t>(by) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(bx)) * bytes_per_block]);
        }
    };
    // texturas grandes: as linhas de blocos divididas entre os nucleos (cada bloco e independente)
    const unsigned hc = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
    if (hc < 2 || static_cast<long>(bw) * bh < 4096) { rows(0, bh); return; }
    std::vector<std::thread> th;
    const int step = (bh + static_cast<int>(hc) - 1) / static_cast<int>(hc);
    for (int y = 0; y < bh; y += step) th.emplace_back(rows, y, std::min(bh, y + step));
    for (auto& t : th) t.join();
}

void put_px(Image& out, int x, int y, const int* c) {
    if (x >= static_cast<int>(out.w) || y >= static_cast<int>(out.h)) return;
    std::uint8_t* d = &out.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.w) + static_cast<std::size_t>(x)) * 4];
    for (int k = 0; k < 4; ++k) d[k] = static_cast<std::uint8_t>(c[k]);
}

void decode_bc1_color(const std::uint8_t* b, bool four_always, int (&pal)[4][4]) {
    const int c0 = b[0] | (b[1] << 8), c1 = b[2] | (b[3] << 8);
    const Px a = from565(c0), d = from565(c1);
    for (int k = 0; k < 3; ++k) { pal[0][k] = a[k]; pal[1][k] = d[k]; }
    pal[0][3] = pal[1][3] = pal[2][3] = pal[3][3] = 255;
    if (c0 > c1 || four_always) {
        for (int k = 0; k < 3; ++k) { pal[2][k] = (2 * a[k] + d[k]) / 3; pal[3][k] = (a[k] + 2 * d[k]) / 3; }
    } else {
        for (int k = 0; k < 3; ++k) { pal[2][k] = (a[k] + d[k]) / 2; pal[3][k] = 0; }
        pal[3][3] = 0;
    }
}

}  // namespace

const char* tex_codec_name(TexCodec c) {
    switch (c) {
        case TexCodec::BC1: return "BC1";
        case TexCodec::BC3: return "BC3";
        case TexCodec::ASTC4x4: return "ASTC 4x4";
        default: return "RGBA8";
    }
}

bool image_has_alpha(const Image& img) {
    for (std::size_t i = 3; i < img.rgba.size(); i += 4) if (img.rgba[i] != 255) return true;
    return false;
}

std::size_t tex_codec_bytes(TexCodec c, int w, int h) {
    const std::size_t blocks = static_cast<std::size_t>((w + 3) / 4) * static_cast<std::size_t>((h + 3) / 4);
    switch (c) {
        case TexCodec::BC1: return blocks * 8;
        case TexCodec::BC3: case TexCodec::ASTC4x4: return blocks * 16;
        default: return static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4;
    }
}

void encode_bc1(const Image& img, std::vector<std::uint8_t>& out) {
    each_block(img, 8, out, [](const Px (&p)[16], std::uint8_t* o) { bc1_color_block(p, o); });
}
void encode_bc3(const Image& img, std::vector<std::uint8_t>& out) {
    each_block(img, 16, out, [](const Px (&p)[16], std::uint8_t* o) { bc3_alpha_block(p, o); bc1_color_block(p, o + 8); });
}
void encode_astc4x4(const Image& img, std::vector<std::uint8_t>& out) {
    each_block(img, 16, out, [](const Px (&p)[16], std::uint8_t* o) { astc_block(p, o); });
}
bool encode_texture(TexCodec c, const Image& img, std::vector<std::uint8_t>& out) {
    if (img.w <= 0 || img.h <= 0 || img.rgba.size() < static_cast<std::size_t>(img.w) * static_cast<std::size_t>(img.h) * 4) return false;
    switch (c) {
        case TexCodec::BC1: encode_bc1(img, out); return true;
        case TexCodec::BC3: encode_bc3(img, out); return true;
        case TexCodec::ASTC4x4: encode_astc4x4(img, out); return true;
        default: out = img.rgba; return true;
    }
}

bool decode_bc1(const std::uint8_t* data, int w, int h, Image& out) {
    out.w = static_cast<std::uint32_t>(w); out.h = static_cast<std::uint32_t>(h); out.rgba.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
    const int bw = (w + 3) / 4, bh = (h + 3) / 4;
    for (int by = 0; by < bh; ++by) for (int bx = 0; bx < bw; ++bx) {
        const std::uint8_t* b = data + (static_cast<std::size_t>(by) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(bx)) * 8;
        int pal[4][4]; decode_bc1_color(b, false, pal);
        const std::uint32_t idx = b[4] | (b[5] << 8) | (b[6] << 16) | (static_cast<std::uint32_t>(b[7]) << 24);
        for (int i = 0; i < 16; ++i) put_px(out, bx * 4 + i % 4, by * 4 + i / 4, pal[(idx >> (2 * i)) & 3]);
    }
    return true;
}
bool decode_bc3(const std::uint8_t* data, int w, int h, Image& out) {
    out.w = static_cast<std::uint32_t>(w); out.h = static_cast<std::uint32_t>(h); out.rgba.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
    const int bw = (w + 3) / 4, bh = (h + 3) / 4;
    for (int by = 0; by < bh; ++by) for (int bx = 0; bx < bw; ++bx) {
        const std::uint8_t* b = data + (static_cast<std::size_t>(by) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(bx)) * 16;
        const int a0 = b[0], a1 = b[1];
        int av[8] = {a0, a1, 0, 0, 0, 0, 0, 0};
        if (a0 > a1) { for (int k = 2; k < 8; ++k) av[k] = ((8 - k) * a0 + (k - 1) * a1) / 7; }
        else { for (int k = 2; k < 6; ++k) av[k] = ((6 - k) * a0 + (k - 1) * a1) / 5; av[6] = 0; av[7] = 255; }
        std::uint64_t ab = 0; for (int k = 0; k < 6; ++k) ab |= static_cast<std::uint64_t>(b[2 + k]) << (8 * k);
        int pal[4][4]; decode_bc1_color(b + 8, true, pal);
        const std::uint32_t idx = b[12] | (b[13] << 8) | (b[14] << 16) | (static_cast<std::uint32_t>(b[15]) << 24);
        for (int i = 0; i < 16; ++i) {
            int c[4]; std::memcpy(c, pal[(idx >> (2 * i)) & 3], sizeof c);
            c[3] = av[(ab >> (3 * i)) & 7];
            put_px(out, bx * 4 + i % 4, by * 4 + i / 4, c);
        }
    }
    return true;
}
bool decode_astc4x4(const std::uint8_t* data, int w, int h, Image& out) {
    out.w = static_cast<std::uint32_t>(w); out.h = static_cast<std::uint32_t>(h); out.rgba.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
    const int bw = (w + 3) / 4, bh = (h + 3) / 4;
    for (int by = 0; by < bh; ++by) for (int bx = 0; bx < bw; ++bx) {
        Bits128 B; std::memcpy(B.b, data + (static_cast<std::size_t>(by) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(bx)) * 16, 16);
        const std::uint32_t mode = B.get(0, 11), parts = B.get(11, 2), cem = B.get(13, 4);
        const bool alpha = mode == static_cast<std::uint32_t>(kModeAlpha);
        if ((mode != static_cast<std::uint32_t>(kModeAlpha) && mode != static_cast<std::uint32_t>(kModeOpaque)) || parts != 0 || cem != (alpha ? 12u : 8u)) return false;
        const int n = alpha ? 4 : 3, wb = alpha ? 2 : 3;
        int v[8] = {0, 0, 0, 0, 0, 0, 255, 255};
        for (int k = 0; k < 2 * n; ++k) v[k] = static_cast<int>(B.get(17 + 8 * k, 8));
        int e0[4] = {v[0], v[2], v[4], v[6]}, e1[4] = {v[1], v[3], v[5], v[7]};
        if (e1[0] + e1[1] + e1[2] < e0[0] + e0[1] + e0[2]) return false;   // contracao de azul: nao produzida aqui
        for (int i = 0; i < 16; ++i) {
            int q = 0;
            for (int k = 0; k < wb; ++k) { const int pos = 127 - (wb * i + k); if ((B.b[pos >> 3] >> (pos & 7)) & 1) q |= 1 << k; }
            const int wt = alpha ? kW4[q] : kW8[q];
            int c[4];
            for (int k = 0; k < 4; ++k) c[k] = astc_lerp(e0[k], e1[k], wt);
            put_px(out, bx * 4 + i % 4, by * 4 + i / 4, c);
        }
    }
    return true;
}
bool decode_texture(TexCodec c, const std::uint8_t* data, int w, int h, Image& out) {
    switch (c) {
        case TexCodec::BC1: return decode_bc1(data, w, h, out);
        case TexCodec::BC3: return decode_bc3(data, w, h, out);
        case TexCodec::ASTC4x4: return decode_astc4x4(data, w, h, out);
        default: out.w = static_cast<std::uint32_t>(w); out.h = static_cast<std::uint32_t>(h); out.rgba.assign(data, data + static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4); return true;
    }
}

}  // namespace f3v
