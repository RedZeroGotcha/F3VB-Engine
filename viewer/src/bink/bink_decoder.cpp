/*
 * F3VB Engine v23 - decodificador Bink 1. PORTE do FFmpeg 6.1.1 (LGPL 2.1+): libavformat/bink.c (Peter Ross, Daniel Verkamp),
 * libavcodec/bink.c (Konstantin Shishkov, Peter Ross), libavcodec/binkdsp.c (Konstantin Shishkov), libavcodec/binkaudio.c (Peter Ross, Daniel Verkamp).
 *
 * This file is free software; you can redistribute it and/or modify it under the terms of the GNU Lesser General Public License as
 * published by the Free Software Foundation; either version 2.1 of the License, or (at your option) any later version.
 * It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for more details.
 *
 * Ver bink_decoder.h. A logica de cada bloco segue o original linha a linha (nomes iguais: read_tree, read_bundle, read_colors,
 * read_dcs, read_dct_coeffs, read_residue, bink_decode_plane, decode_block...). Conferido contra o proprio FFmpeg nos dois videos
 * da demo (tests/test_bink.cpp: quadros e audio iguais).
 */
#include "bink_decoder.h"
#include "bink_data.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace f3v { namespace bink {

// ------------------------------------------------------------------------------------------------ leitor de bits (little-endian)
class BitReader {
public:
    BitReader(const std::uint8_t* d, std::size_t n) : n_bits_(n * 8) { buf_.assign(d, d + n); buf_.resize(n + 16, 0); }
    std::uint32_t get(int n) {                         // n <= 25
        if (n == 0) return 0;
        const std::size_t byte = pos_ >> 3;
        std::uint64_t v = 0;
        std::memcpy(&v, buf_.data() + byte, 8);
        const std::uint32_t r = static_cast<std::uint32_t>((v >> (pos_ & 7)) & ((1ull << n) - 1));
        pos_ += static_cast<std::size_t>(n);
        return r;
    }
    std::uint32_t get_long(int n) { if (n <= 25) return get(n); const std::uint32_t lo = get(16); return lo | (get(n - 16) << 16); }
    std::uint32_t peek(int n) const { std::uint64_t v = 0; std::memcpy(&v, buf_.data() + (pos_ >> 3), 8); return static_cast<std::uint32_t>((v >> (pos_ & 7)) & ((1ull << n) - 1)); }
    int bit() { return static_cast<int>(get(1)); }
    void skip(std::size_t n) { pos_ += n; }
    std::size_t count() const { return pos_; }
    long left() const { return static_cast<long>(n_bits_) - static_cast<long>(pos_); }
private:
    std::vector<std::uint8_t> buf_;
    std::size_t pos_ = 0, n_bits_ = 0;
};

namespace {
std::uint32_t rl32(const std::uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24); }
std::uint16_t rl16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
int av_log2(unsigned v) { int n = 0; while (v >>= 1) ++n; return n; }

// ------------------------------------------------------------------------------------------------ as 16 arvores de Huffman de 4 bits
// (bink_trees do FFmpeg com VLC_INIT_LE: o primeiro bit lido e o bit mais baixo do codigo)
struct HuffTable { int maxbits = 0; std::vector<std::uint8_t> sym, len; };
const HuffTable* trees() {
    static HuffTable t[16];
    static bool ready = false;
    if (ready) return t;
    for (int i = 0; i < 16; ++i) {
        const int maxbits = bink_tree_lens[i][15];
        t[i].maxbits = maxbits;
        t[i].sym.assign(static_cast<std::size_t>(1) << maxbits, 0);
        t[i].len.assign(static_cast<std::size_t>(1) << maxbits, 0);
        for (int s = 0; s < 16; ++s) {
            const int l = bink_tree_lens[i][s], code = bink_tree_bits[i][s];
            for (int x = 0; x < (1 << maxbits); ++x)
                if ((x & ((1 << l) - 1)) == code) { t[i].sym[static_cast<std::size_t>(x)] = static_cast<std::uint8_t>(s); t[i].len[static_cast<std::size_t>(x)] = static_cast<std::uint8_t>(l); }
        }
    }
    ready = true;
    return t;
}

struct Tree { int vlc_num = 0; std::uint8_t syms[16] = {}; };
int get_huff(BitReader& gb, const Tree& tr) {
    const HuffTable& h = trees()[tr.vlc_num];
    const std::uint32_t x = gb.peek(h.maxbits);
    gb.skip(h.len[x]);
    return tr.syms[h.sym[x]];
}

enum Sources { SRC_BLOCK_TYPES = 0, SRC_SUB_BLOCK_TYPES, SRC_COLORS, SRC_PATTERN, SRC_X_OFF, SRC_Y_OFF, SRC_INTRA_DC, SRC_INTER_DC, SRC_RUN, NB_SRC };
enum BlockTypes { SKIP_BLOCK = 0, SCALED_BLOCK, MOTION_BLOCK, RUN_BLOCK, RESIDUE_BLOCK, INTRA_BLOCK, FILL_BLOCK, INTER_BLOCK, PATTERN_BLOCK, RAW_BLOCK };

struct Bundle {
    int len = 0;
    Tree tree;
    std::uint8_t* data = nullptr;
    std::uint8_t* data_end = nullptr;
    std::uint8_t* cur_dec = nullptr;
    std::uint8_t* cur_ptr = nullptr;
};

struct Ctx {
    Bundle bundle[NB_SRC];
    Tree col_high[16];
    int col_lastval = 0;
    char version = 'i';
};

void merge(BitReader& gb, std::uint8_t* dst, std::uint8_t* src, int size) {
    std::uint8_t* src2 = src + size;
    int size2 = size;
    do {
        if (!gb.bit()) { *dst++ = *src++; --size; }
        else { *dst++ = *src2++; --size2; }
    } while (size && size2);
    while (size--) *dst++ = *src++;
    while (size2--) *dst++ = *src2++;
}

bool read_tree(BitReader& gb, Tree& tree) {
    std::uint8_t tmp1[16] = {0}, tmp2[16], *in = tmp1, *out = tmp2;
    if (gb.left() < 4) return false;
    tree.vlc_num = static_cast<int>(gb.get(4));
    if (!tree.vlc_num) { for (int i = 0; i < 16; ++i) tree.syms[i] = static_cast<std::uint8_t>(i); return true; }
    if (gb.bit()) {
        int len = static_cast<int>(gb.get(3));
        for (int i = 0; i <= len; ++i) { tree.syms[i] = static_cast<std::uint8_t>(gb.get(4)); tmp1[tree.syms[i]] = 1; }
        for (int i = 0; i < 16 && len < 16 - 1; ++i) if (!tmp1[i]) tree.syms[++len] = static_cast<std::uint8_t>(i);
    } else {
        const int len = static_cast<int>(gb.get(2));
        for (int i = 0; i < 16; ++i) in[i] = static_cast<std::uint8_t>(i);
        for (int i = 0; i <= len; ++i) {
            const int size = 1 << i;
            for (int t = 0; t < 16; t += size << 1) merge(gb, out + t, in + t, size);
            std::swap(in, out);
        }
        std::memcpy(tree.syms, in, 16);
    }
    return true;
}

bool read_bundle(BitReader& gb, Ctx& c, int n) {
    if (n == SRC_COLORS) {
        for (int i = 0; i < 16; ++i) if (!read_tree(gb, c.col_high[i])) return false;
        c.col_lastval = 0;
    }
    if (n != SRC_INTRA_DC && n != SRC_INTER_DC) if (!read_tree(gb, c.bundle[n].tree)) return false;
    c.bundle[n].cur_dec = c.bundle[n].cur_ptr = c.bundle[n].data;
    return true;
}

// CHECK_READ_VAL do original: 0 = nada a ler agora (segue), 1 = leu t
int check_read(BitReader& gb, Bundle& b, int& t) {
    if (!b.cur_dec || b.cur_dec > b.cur_ptr) return 0;
    t = static_cast<int>(gb.get(b.len));
    if (!t) { b.cur_dec = nullptr; return 0; }
    return 1;
}

bool read_runs(BitReader& gb, Bundle& b) {
    int t;
    if (!check_read(gb, b, t)) return true;
    std::uint8_t* dec_end = b.cur_dec + t;
    if (dec_end > b.data_end || gb.left() < 1) return false;
    if (gb.bit()) { const int v = static_cast<int>(gb.get(4)); std::memset(b.cur_dec, v, static_cast<std::size_t>(t)); b.cur_dec += t; }
    else while (b.cur_dec < dec_end) *b.cur_dec++ = static_cast<std::uint8_t>(get_huff(gb, b.tree));
    return true;
}

bool read_motion_values(BitReader& gb, Bundle& b) {
    int t;
    if (!check_read(gb, b, t)) return true;
    std::uint8_t* dec_end = b.cur_dec + t;
    if (dec_end > b.data_end || gb.left() < 1) return false;
    if (gb.bit()) {
        int v = static_cast<int>(gb.get(4));
        if (v) { const int sign = -gb.bit(); v = (v ^ sign) - sign; }
        std::memset(b.cur_dec, v, static_cast<std::size_t>(t)); b.cur_dec += t;
    } else {
        while (b.cur_dec < dec_end) {
            int v = get_huff(gb, b.tree);
            if (v) { const int sign = -gb.bit(); v = (v ^ sign) - sign; }
            *b.cur_dec++ = static_cast<std::uint8_t>(v);
        }
    }
    return true;
}

const std::uint8_t bink_rlelens[4] = {4, 8, 12, 32};

bool read_block_types(BitReader& gb, Bundle& b, char version) {
    int t, last = 0;
    if (!check_read(gb, b, t)) return true;
    if (version == 'k') { t ^= 0xBB; if (t == 0) { b.cur_dec = nullptr; return true; } }
    std::uint8_t* dec_end = b.cur_dec + t;
    if (dec_end > b.data_end || gb.left() < 1) return false;
    if (gb.bit()) { const int v = static_cast<int>(gb.get(4)); std::memset(b.cur_dec, v, static_cast<std::size_t>(t)); b.cur_dec += t; }
    else {
        while (b.cur_dec < dec_end) {
            const int v = get_huff(gb, b.tree);
            if (v < 12) { last = v; *b.cur_dec++ = static_cast<std::uint8_t>(v); }
            else {
                const int run = bink_rlelens[v - 12];
                if (dec_end - b.cur_dec < run) return false;
                std::memset(b.cur_dec, last, static_cast<std::size_t>(run)); b.cur_dec += run;
            }
        }
    }
    return true;
}

bool read_patterns(BitReader& gb, Bundle& b) {
    int t;
    if (!check_read(gb, b, t)) return true;
    std::uint8_t* dec_end = b.cur_dec + t;
    if (dec_end > b.data_end) return false;
    while (b.cur_dec < dec_end) {
        if (gb.left() < 2) return false;
        int v = get_huff(gb, b.tree);
        v |= get_huff(gb, b.tree) << 4;
        *b.cur_dec++ = static_cast<std::uint8_t>(v);
    }
    return true;
}

bool read_colors(BitReader& gb, Bundle& b, Ctx& c) {
    int t;
    if (!check_read(gb, b, t)) return true;
    std::uint8_t* dec_end = b.cur_dec + t;
    if (dec_end > b.data_end || gb.left() < 1) return false;
    auto one = [&]() {
        c.col_lastval = get_huff(gb, c.col_high[c.col_lastval]);
        int v = get_huff(gb, b.tree);
        v = (c.col_lastval << 4) | v;
        if (c.version < 'i') { const int sign = static_cast<std::int8_t>(v) >> 7; v = ((v & 0x7F) ^ sign) - sign; v += 0x80; }
        return v;
    };
    if (gb.bit()) { const int v = one(); std::memset(b.cur_dec, v, static_cast<std::size_t>(t)); b.cur_dec += t; }
    else while (b.cur_dec < dec_end) { if (gb.left() < 2) return false; *b.cur_dec++ = static_cast<std::uint8_t>(one()); }
    return true;
}

constexpr int DC_START_BITS = 11;
bool read_dcs(BitReader& gb, Bundle& b, int start_bits, int has_sign) {
    std::int16_t* dst = reinterpret_cast<std::int16_t*>(b.cur_dec);
    std::int16_t* dst_end = reinterpret_cast<std::int16_t*>(b.data_end);
    int len;
    if (!check_read(gb, b, len)) return true;
    if (gb.left() < start_bits - has_sign) return false;
    int v = static_cast<int>(gb.get(start_bits - has_sign));
    if (v && has_sign) { const int sign = -gb.bit(); v = (v ^ sign) - sign; }
    if (dst_end - dst < 1) return false;
    *dst++ = static_cast<std::int16_t>(v);
    --len;
    for (int i = 0; i < len; i += 8) {
        const int len2 = std::min(len - i, 8);
        if (dst_end - dst < len2) return false;
        const int bsize = static_cast<int>(gb.get(4));
        if (bsize) {
            for (int j = 0; j < len2; ++j) {
                int v2 = static_cast<int>(gb.get(bsize));
                if (v2) { const int sign = -gb.bit(); v2 = (v2 ^ sign) - sign; }
                v += v2;
                *dst++ = static_cast<std::int16_t>(v);
                if (v < -32768 || v > 32767) return false;
            }
        } else for (int j = 0; j < len2; ++j) *dst++ = static_cast<std::int16_t>(v);
    }
    b.cur_dec = reinterpret_cast<std::uint8_t*>(dst);
    return true;
}

int get_value(Ctx& c, int bundle) {
    if (bundle < SRC_X_OFF || bundle == SRC_RUN) return *c.bundle[bundle].cur_ptr++;
    if (bundle == SRC_X_OFF || bundle == SRC_Y_OFF) return static_cast<std::int8_t>(*c.bundle[bundle].cur_ptr++);
    std::int16_t r; std::memcpy(&r, c.bundle[bundle].cur_ptr, 2);
    c.bundle[bundle].cur_ptr += 2;
    return r;
}

int read_dct_coeffs(BitReader& gb, std::int32_t block[64], const std::uint8_t* scan, int& coef_count_, int coef_idx[64], int q) {
    int coef_list[128], mode_list[128];
    int list_start = 64, list_end = 64, list_pos, coef_count = 0;
    if (gb.left() < 4) return -1;
    coef_list[list_end] = 4;  mode_list[list_end++] = 0;
    coef_list[list_end] = 24; mode_list[list_end++] = 0;
    coef_list[list_end] = 44; mode_list[list_end++] = 0;
    coef_list[list_end] = 1;  mode_list[list_end++] = 3;
    coef_list[list_end] = 2;  mode_list[list_end++] = 3;
    coef_list[list_end] = 3;  mode_list[list_end++] = 3;
    for (int bits = static_cast<int>(gb.get(4)) - 1; bits >= 0; --bits) {
        list_pos = list_start;
        while (list_pos < list_end) {
            if (!(mode_list[list_pos] | coef_list[list_pos]) || !gb.bit()) { ++list_pos; continue; }
            int ccoef = coef_list[list_pos];
            const int mode = mode_list[list_pos];
            switch (mode) {
                case 0:
                    coef_list[list_pos] = ccoef + 4;
                    mode_list[list_pos] = 1;
                    [[fallthrough]];
                case 2:
                    if (mode == 2) { coef_list[list_pos] = 0; mode_list[list_pos++] = 0; }
                    for (int i = 0; i < 4; ++i, ++ccoef) {
                        if (gb.bit()) { coef_list[--list_start] = ccoef; mode_list[list_start] = 3; }
                        else {
                            int t;
                            if (!bits) t = 1 - (gb.bit() << 1);
                            else { t = static_cast<int>(gb.get(bits)) | 1 << bits; const int sign = -gb.bit(); t = (t ^ sign) - sign; }
                            block[scan[ccoef]] = t;
                            coef_idx[coef_count++] = ccoef;
                        }
                    }
                    break;
                case 1:
                    mode_list[list_pos] = 2;
                    for (int i = 0; i < 3; ++i) { ccoef += 4; coef_list[list_end] = ccoef; mode_list[list_end++] = 2; }
                    break;
                case 3: {
                    int t;
                    if (!bits) t = 1 - (gb.bit() << 1);
                    else { t = static_cast<int>(gb.get(bits)) | 1 << bits; const int sign = -gb.bit(); t = (t ^ sign) - sign; }
                    block[scan[ccoef]] = t;
                    coef_idx[coef_count++] = ccoef;
                    coef_list[list_pos] = 0; mode_list[list_pos++] = 0;
                    break;
                }
                default: break;
            }
        }
    }
    const int quant_idx = q == -1 ? static_cast<int>(gb.get(4)) : q;
    if (quant_idx < 0 || quant_idx > 15) return -1;
    coef_count_ = coef_count;
    return quant_idx;
}

void unquantize_dct_coeffs(std::int32_t block[64], const std::int32_t quant[64], int coef_count, const int coef_idx[64], const std::uint8_t* scan) {
    block[0] = static_cast<int>(block[0] * static_cast<std::uint32_t>(quant[0])) >> 11;
    for (int i = 0; i < coef_count; ++i) {
        const int idx = coef_idx[i];
        block[scan[idx]] = static_cast<int>(block[scan[idx]] * static_cast<std::uint32_t>(quant[idx])) >> 11;
    }
}

void read_residue(BitReader& gb, std::int16_t block[64], int masks_count) {
    int coef_list[128], mode_list[128], nz_coeff[64];
    int list_start = 64, list_end = 64, list_pos, nz_coeff_count = 0;
    coef_list[list_end] = 4;  mode_list[list_end++] = 0;
    coef_list[list_end] = 24; mode_list[list_end++] = 0;
    coef_list[list_end] = 44; mode_list[list_end++] = 0;
    coef_list[list_end] = 0;  mode_list[list_end++] = 2;
    for (int mask = 1 << gb.get(3); mask; mask >>= 1) {
        for (int i = 0; i < nz_coeff_count; ++i) {
            if (!gb.bit()) continue;
            if (block[nz_coeff[i]] < 0) block[nz_coeff[i]] = static_cast<std::int16_t>(block[nz_coeff[i]] - mask);
            else block[nz_coeff[i]] = static_cast<std::int16_t>(block[nz_coeff[i]] + mask);
            if (--masks_count < 0) return;
        }
        list_pos = list_start;
        while (list_pos < list_end) {
            if (!(coef_list[list_pos] | mode_list[list_pos]) || !gb.bit()) { ++list_pos; continue; }
            int ccoef = coef_list[list_pos];
            const int mode = mode_list[list_pos];
            switch (mode) {
                case 0:
                    coef_list[list_pos] = ccoef + 4;
                    mode_list[list_pos] = 1;
                    [[fallthrough]];
                case 2:
                    if (mode == 2) { coef_list[list_pos] = 0; mode_list[list_pos++] = 0; }
                    for (int i = 0; i < 4; ++i, ++ccoef) {
                        if (gb.bit()) { coef_list[--list_start] = ccoef; mode_list[list_start] = 3; }
                        else {
                            nz_coeff[nz_coeff_count++] = bink_scan[ccoef];
                            const int sign = -gb.bit();
                            block[bink_scan[ccoef]] = static_cast<std::int16_t>((mask ^ sign) - sign);
                            if (--masks_count < 0) return;
                        }
                    }
                    break;
                case 1:
                    mode_list[list_pos] = 2;
                    for (int i = 0; i < 3; ++i) { ccoef += 4; coef_list[list_end] = ccoef; mode_list[list_end++] = 2; }
                    break;
                case 3: {
                    nz_coeff[nz_coeff_count++] = bink_scan[ccoef];
                    const int sign = -gb.bit();
                    block[bink_scan[ccoef]] = static_cast<std::int16_t>((mask ^ sign) - sign);
                    coef_list[list_pos] = 0; mode_list[list_pos++] = 0;
                    if (--masks_count < 0) return;
                    break;
                }
                default: break;
            }
        }
    }
}

// ------------------------------------------------------------------------------------------------ binkdsp
constexpr int A1 = 2896, A2 = 2217, A3 = 3784, A4 = -5352;
inline int MUL(int x, int y) { return static_cast<int>(static_cast<unsigned>(x) * static_cast<unsigned>(y)) >> 11; }
template <class D, class S, class F>
inline void idct_transform(D dest, const int s[8], const int d[8], F munge, S src) {
    const int a0 = src[s[0]] + src[s[4]], a1 = src[s[0]] - src[s[4]], a2 = src[s[2]] + src[s[6]], a3 = MUL(A1, src[s[2]] - src[s[6]]);
    const int a4 = src[s[5]] + src[s[3]], a5 = src[s[5]] - src[s[3]], a6 = src[s[1]] + src[s[7]], a7 = src[s[1]] - src[s[7]];
    const int b0 = a4 + a6, b1 = MUL(A3, a5 + a7), b2 = MUL(A4, a5) - b0 + b1, b3 = MUL(A1, a6 - a4) - b2, b4 = MUL(A2, a7) + b3 - b1;
    dest[d[0]] = munge(a0 + a2 + b0); dest[d[1]] = munge(a1 + a3 - a2 + b2); dest[d[2]] = munge(a1 - a3 + a2 + b3); dest[d[3]] = munge(a0 - a2 - b4);
    dest[d[4]] = munge(a0 - a2 + b4); dest[d[5]] = munge(a1 - a3 + a2 - b3); dest[d[6]] = munge(a1 + a3 - a2 - b2); dest[d[7]] = munge(a0 + a2 - b0);
}
const int kCol[8] = {0, 8, 16, 24, 32, 40, 48, 56}, kRow[8] = {0, 1, 2, 3, 4, 5, 6, 7};
inline int munge_none(int x) { return x; }
inline int munge_row(int x) { return (x + 0x7F) >> 8; }
void idct_col(int* dest, const std::int32_t* src) {
    if ((src[8] | src[16] | src[24] | src[32] | src[40] | src[48] | src[56]) == 0) { for (int k = 0; k < 8; ++k) dest[k * 8] = src[0]; }
    else idct_transform(dest, kCol, kCol, munge_none, src);
}
void idct_put(std::uint8_t* dest, int linesize, std::int32_t* block) {
    int temp[64];
    for (int i = 0; i < 8; ++i) idct_col(&temp[i], &block[i]);
    for (int i = 0; i < 8; ++i) {
        std::uint8_t* row = dest + i * linesize;
        idct_transform(row, kRow, kRow, [](int x) { return static_cast<std::uint8_t>(munge_row(x)); }, &temp[8 * i]);
    }
}
void idct_add(std::uint8_t* dest, int linesize, std::int32_t* block) {
    int temp[64];
    for (int i = 0; i < 8; ++i) idct_col(&temp[i], &block[i]);
    for (int i = 0; i < 8; ++i) idct_transform(&block[8 * i], kRow, kRow, munge_row, &temp[8 * i]);
    for (int i = 0; i < 8; ++i, dest += linesize, block += 8) for (int j = 0; j < 8; ++j) dest[j] = static_cast<std::uint8_t>(dest[j] + block[j]);
}
void scale_block(const std::uint8_t src[64], std::uint8_t* dst, int linesize) {
    for (int j = 0; j < 8; ++j, src += 8, dst += 2 * linesize)
        for (int i = 0; i < 8; ++i) { dst[2 * i] = dst[2 * i + 1] = dst[linesize + 2 * i] = dst[linesize + 2 * i + 1] = src[i]; }
}
void add_pixels8(std::uint8_t* p, const std::int16_t* block, int ls) {
    for (int i = 0; i < 8; ++i, p += ls, block += 8) for (int j = 0; j < 8; ++j) p[j] = static_cast<std::uint8_t>(p[j] + block[j]);
}
void put_pixels8(std::uint8_t* dst, const std::uint8_t* src, int ls) { for (int i = 0; i < 8; ++i) std::memcpy(dst + i * ls, src + i * ls, 8); }
void fill_block(std::uint8_t* dst, int v, int ls, int h, int w) { for (int i = 0; i < h; ++i) std::memset(dst + i * ls, v, static_cast<std::size_t>(w)); }
}  // namespace

// ================================================================================================ arquivo (demuxer)
bool File::open(const std::vector<std::uint8_t>& d, std::string& err) {
    data_ = &d;
    if (d.size() < 48 || d[0] != 'B' || d[1] != 'I' || d[2] != 'K') { err = "nao e um arquivo Bink 1 (BIK)"; return false; }
    info_.revision = static_cast<char>(d[3]);
    if (info_.revision <= 'b') { err = "Bink versao 'b' (antiga) nao suportada"; return false; }
    const std::uint32_t file_size = rl32(&d[4]) + 8;
    info_.frames = rl32(&d[8]);
    info_.width = rl32(&d[20]); info_.height = rl32(&d[24]);
    info_.fps_num = rl32(&d[28]); info_.fps_den = rl32(&d[32]);
    info_.flags = rl32(&d[36]);
    num_tracks_ = rl32(&d[40]);
    if (!info_.frames || info_.frames > 1000000 || !info_.width || info_.width > 7680 || !info_.height || info_.height > 4800 || !info_.fps_num || !info_.fps_den || num_tracks_ > 256) {
        err = "cabecalho Bink invalido"; return false;
    }
    std::size_t p = 44;
    if (info_.revision == 'k') p += 4;
    if (num_tracks_) {
        p += 4 * num_tracks_;                                          // tamanho maximo decodificado
        for (std::uint32_t i = 0; i < num_tracks_; ++i) {
            if (p + 4 > d.size()) { err = "cabecalho Bink cortado"; return false; }
            const std::uint16_t rate = rl16(&d[p]), fl = rl16(&d[p + 2]);
            if (i == 0) { info_.has_audio = true; info_.sample_rate = rate; info_.channels = (fl & 0x2000) ? 2 : 1; info_.audio_dct = (fl & 0x1000) != 0; }
            p += 4;
        }
        p += 4 * num_tracks_;                                          // ids
    }
    pos_.resize(info_.frames + 1);
    if (p + 4 * static_cast<std::size_t>(info_.frames) > d.size()) { err = "indice de quadros cortado"; return false; }
    for (std::uint32_t i = 0; i < info_.frames; ++i) pos_[i] = rl32(&d[p + 4 * i]) & ~1u;
    pos_[info_.frames] = std::min<std::uint32_t>(file_size, static_cast<std::uint32_t>(d.size()));
    for (std::uint32_t i = 0; i < info_.frames; ++i) if (pos_[i + 1] <= pos_[i] || pos_[i + 1] > d.size()) { err = "indice de quadros invalido"; return false; }
    return true;
}

bool File::packet(std::uint32_t i, const std::uint8_t*& audio, std::size_t& asz, const std::uint8_t*& video, std::size_t& vsz) const {
    audio = nullptr; asz = 0; video = nullptr; vsz = 0;
    if (i >= info_.frames) return false;
    const std::uint8_t* d = data_->data();
    std::size_t p = pos_[i];
    std::size_t remain = pos_[i + 1] - pos_[i];
    for (std::uint32_t t = 0; t < num_tracks_; ++t) {
        if (remain < 4) return false;
        const std::uint32_t a = rl32(d + p);
        if (a > remain - 4) return false;
        if (t == 0 && a >= 4) { audio = d + p + 4; asz = a; }
        p += 4 + a; remain -= 4 + a;
    }
    video = d + p; vsz = remain;
    return true;
}

// ================================================================================================ video
bool Video::init(const Info& in, std::string& err) {
    if (in.flags & 0x00100000) { err = "Bink com alfa nao suportado"; return false; }
    width_ = in.width; height_ = in.height;
    version_ = in.revision;
    swap_planes_ = version_ >= 'h';
    const std::uint32_t bw = (width_ + 7) >> 3, bh = (height_ + 7) >> 3;
    const std::uint32_t cbw = (width_ + 15) >> 4, cbh = (height_ + 15) >> 4;
    // folga de um bloco 16x16 na direita e embaixo (os blocos "escalados" escrevem 16 pixels)
    w_[0] = (bw + 2) * 8; h_[0] = (bh + 2) * 8;
    w_[1] = (cbw + 2) * 8; h_[1] = (cbh + 2) * 8;
    for (int p = 0; p < 3; ++p) {
        const std::size_t n = static_cast<std::size_t>(w_[p ? 1 : 0]) * h_[p ? 1 : 0];
        cur_[p].assign(n, p ? 128 : 0); last_[p].assign(n, p ? 128 : 0);
    }
    bundle_mem_.assign(static_cast<std::size_t>(bw) * bh * 64 * NB_SRC + 64, 0);
    first_ = true;
    return true;
}

bool Video::decode_plane(BitReader& gb, int plane_idx, bool chroma, std::string& err) {
    Ctx c; c.version = version_;
    const std::uint32_t bw_all = (width_ + 7) >> 3, bh_all = (height_ + 7) >> 3;
    const std::size_t blocks = static_cast<std::size_t>(bw_all) * bh_all;
    for (int i = 0; i < NB_SRC; ++i) { c.bundle[i].data = bundle_mem_.data() + blocks * 64 * static_cast<std::size_t>(i); c.bundle[i].data_end = c.bundle[i].data + blocks * 64; }
    const int stride = static_cast<int>(w_[chroma ? 1 : 0]);
    const int bw = chroma ? static_cast<int>((width_ + 15) >> 4) : static_cast<int>(bw_all);
    const int bh = chroma ? static_cast<int>((height_ + 15) >> 4) : static_cast<int>(bh_all);
    const int width = static_cast<int>(width_) >> (chroma ? 1 : 0), height = static_cast<int>(height_) >> (chroma ? 1 : 0);
    std::uint8_t* frame = cur_[plane_idx].data();
    std::uint8_t* lastp = last_[plane_idx].data();
    if (version_ == 'k' && gb.bit()) {
        const int fill = static_cast<int>(gb.get(8));
        for (int i = 0; i < height; ++i) std::memset(frame + i * stride, fill, static_cast<std::size_t>(width));
    } else {
        // init_lengths
        const int w8 = ((std::max(width, 8) + 7) / 8) * 8;
        c.bundle[SRC_BLOCK_TYPES].len = av_log2(static_cast<unsigned>((w8 >> 3) + 511)) + 1;
        c.bundle[SRC_SUB_BLOCK_TYPES].len = av_log2(static_cast<unsigned>((w8 >> 4) + 511)) + 1;
        c.bundle[SRC_COLORS].len = av_log2(static_cast<unsigned>(bw * 64 + 511)) + 1;
        c.bundle[SRC_INTRA_DC].len = c.bundle[SRC_INTER_DC].len = c.bundle[SRC_X_OFF].len = c.bundle[SRC_Y_OFF].len = av_log2(static_cast<unsigned>((w8 >> 3) + 511)) + 1;
        c.bundle[SRC_PATTERN].len = av_log2(static_cast<unsigned>((bw << 3) + 511)) + 1;
        c.bundle[SRC_RUN].len = av_log2(static_cast<unsigned>(bw * 48 + 511)) + 1;
        for (int i = 0; i < NB_SRC; ++i) if (!read_bundle(gb, c, i)) { err = "arvore invalida"; return false; }
        const std::uint8_t* ref_start = lastp;
        const std::uint8_t* ref_end = ref_start + (bw - 1 + stride * (bh - 1)) * 8;
        int coordmap[64];
        for (int i = 0; i < 64; ++i) coordmap[i] = (i & 7) + (i >> 3) * stride;
        alignas(16) std::int16_t block[64];
        alignas(16) std::uint8_t ublock[64];
        alignas(16) std::int32_t dctblock[64];
        int coef_idx[64], coef_count = 0;
        for (int by = 0; by < bh; ++by) {
            if (!read_block_types(gb, c.bundle[SRC_BLOCK_TYPES], version_) || !read_block_types(gb, c.bundle[SRC_SUB_BLOCK_TYPES], version_) ||
                !read_colors(gb, c.bundle[SRC_COLORS], c) || !read_patterns(gb, c.bundle[SRC_PATTERN]) ||
                !read_motion_values(gb, c.bundle[SRC_X_OFF]) || !read_motion_values(gb, c.bundle[SRC_Y_OFF]) ||
                !read_dcs(gb, c.bundle[SRC_INTRA_DC], DC_START_BITS, 0) || !read_dcs(gb, c.bundle[SRC_INTER_DC], DC_START_BITS, 1) ||
                !read_runs(gb, c.bundle[SRC_RUN])) { err = "dados da linha de blocos invalidos"; return false; }
            std::uint8_t* dst = frame + 8 * by * stride;
            const std::uint8_t* prev = lastp + 8 * by * stride;
            auto put_ref = [&](std::uint8_t* d8, const std::uint8_t* p8) {
                const int xoff = get_value(c, SRC_X_OFF), yoff = get_value(c, SRC_Y_OFF);
                const std::uint8_t* ref = p8 + xoff + yoff * stride;
                if (ref < ref_start || ref > ref_end) return false;
                put_pixels8(d8, ref, stride);
                return true;
            };
            for (int bx = 0; bx < bw; ++bx, dst += 8, prev += 8) {
                int blk = get_value(c, SRC_BLOCK_TYPES);
                if (((by & 1) || (bx & 1)) && blk == SCALED_BLOCK) { ++bx; dst += 8; prev += 8; continue; }
                switch (blk) {
                    case SKIP_BLOCK: put_pixels8(dst, prev, stride); break;
                    case SCALED_BLOCK: {
                        blk = get_value(c, SRC_SUB_BLOCK_TYPES);
                        switch (blk) {
                            case RUN_BLOCK: {
                                if (gb.left() < 4) { err = "fim dos dados"; return false; }
                                const std::uint8_t* scan = bink_patterns[gb.get(4)];
                                int i = 0;
                                do {
                                    const int run = get_value(c, SRC_RUN) + 1;
                                    i += run;
                                    if (i > 64) { err = "sequencia fora do bloco"; return false; }
                                    if (gb.bit()) { const int v = get_value(c, SRC_COLORS); for (int j = 0; j < run; ++j) ublock[*scan++] = static_cast<std::uint8_t>(v); }
                                    else for (int j = 0; j < run; ++j) ublock[*scan++] = static_cast<std::uint8_t>(get_value(c, SRC_COLORS));
                                } while (i < 63);
                                if (i == 63) ublock[*scan++] = static_cast<std::uint8_t>(get_value(c, SRC_COLORS));
                                break;
                            }
                            case INTRA_BLOCK: {
                                std::memset(dctblock, 0, sizeof dctblock);
                                dctblock[0] = get_value(c, SRC_INTRA_DC);
                                const int q = read_dct_coeffs(gb, dctblock, bink_scan, coef_count, coef_idx, -1);
                                if (q < 0) { err = "coeficientes invalidos"; return false; }
                                unquantize_dct_coeffs(dctblock, bink_intra_quant[q], coef_count, coef_idx, bink_scan);
                                idct_put(ublock, 8, dctblock);
                                break;
                            }
                            case FILL_BLOCK: fill_block(dst, get_value(c, SRC_COLORS), stride, 16, 16); break;
                            case PATTERN_BLOCK: {
                                int col[2];
                                for (int i = 0; i < 2; ++i) col[i] = get_value(c, SRC_COLORS);
                                for (int j = 0; j < 8; ++j) { int v = get_value(c, SRC_PATTERN); for (int i = 0; i < 8; ++i, v >>= 1) ublock[i + j * 8] = static_cast<std::uint8_t>(col[v & 1]); }
                                break;
                            }
                            case RAW_BLOCK: for (int j = 0; j < 8; ++j) for (int i = 0; i < 8; ++i) ublock[i + j * 8] = static_cast<std::uint8_t>(get_value(c, SRC_COLORS)); break;
                            default: err = "tipo de bloco 16x16 invalido " + std::to_string(blk); return false;
                        }
                        if (blk != FILL_BLOCK) scale_block(ublock, dst, stride);
                        ++bx; dst += 8; prev += 8;
                        break;
                    }
                    case MOTION_BLOCK: if (!put_ref(dst, prev)) { err = "copia fora da imagem"; return false; } break;
                    case RUN_BLOCK: {
                        const std::uint8_t* scan = bink_patterns[gb.get(4)];
                        int i = 0;
                        do {
                            const int run = get_value(c, SRC_RUN) + 1;
                            i += run;
                            if (i > 64) { err = "sequencia fora do bloco"; return false; }
                            if (gb.bit()) { const int v = get_value(c, SRC_COLORS); for (int j = 0; j < run; ++j) dst[coordmap[*scan++]] = static_cast<std::uint8_t>(v); }
                            else for (int j = 0; j < run; ++j) dst[coordmap[*scan++]] = static_cast<std::uint8_t>(get_value(c, SRC_COLORS));
                        } while (i < 63);
                        if (i == 63) dst[coordmap[*scan++]] = static_cast<std::uint8_t>(get_value(c, SRC_COLORS));
                        break;
                    }
                    case RESIDUE_BLOCK: {
                        if (!put_ref(dst, prev)) { err = "copia fora da imagem"; return false; }
                        std::memset(block, 0, sizeof block);
                        const int v = static_cast<int>(gb.get(7));
                        read_residue(gb, block, v);
                        add_pixels8(dst, block, stride);
                        break;
                    }
                    case INTRA_BLOCK: {
                        std::memset(dctblock, 0, sizeof dctblock);
                        dctblock[0] = get_value(c, SRC_INTRA_DC);
                        const int q = read_dct_coeffs(gb, dctblock, bink_scan, coef_count, coef_idx, -1);
                        if (q < 0) { err = "coeficientes invalidos"; return false; }
                        unquantize_dct_coeffs(dctblock, bink_intra_quant[q], coef_count, coef_idx, bink_scan);
                        idct_put(dst, stride, dctblock);
                        break;
                    }
                    case FILL_BLOCK: fill_block(dst, get_value(c, SRC_COLORS), stride, 8, 8); break;
                    case INTER_BLOCK: {
                        if (!put_ref(dst, prev)) { err = "copia fora da imagem"; return false; }
                        std::memset(dctblock, 0, sizeof dctblock);
                        dctblock[0] = get_value(c, SRC_INTER_DC);
                        const int q = read_dct_coeffs(gb, dctblock, bink_scan, coef_count, coef_idx, -1);
                        if (q < 0) { err = "coeficientes invalidos"; return false; }
                        unquantize_dct_coeffs(dctblock, bink_inter_quant[q], coef_count, coef_idx, bink_scan);
                        idct_add(dst, stride, dctblock);
                        break;
                    }
                    case PATTERN_BLOCK: {
                        int col[2];
                        for (int i = 0; i < 2; ++i) col[i] = get_value(c, SRC_COLORS);
                        for (int i = 0; i < 8; ++i) { int v = get_value(c, SRC_PATTERN); for (int j = 0; j < 8; ++j, v >>= 1) dst[i * stride + j] = static_cast<std::uint8_t>(col[v & 1]); }
                        break;
                    }
                    case RAW_BLOCK:
                        for (int i = 0; i < 8; ++i) std::memcpy(dst + i * stride, c.bundle[SRC_COLORS].cur_ptr + i * 8, 8);
                        c.bundle[SRC_COLORS].cur_ptr += 64;
                        break;
                    default: err = "tipo de bloco invalido " + std::to_string(blk); return false;
                }
            }
        }
    }
    if (gb.count() & 0x1F) gb.skip(32 - (gb.count() & 0x1F));        // a proxima planilha comeca em 32 bits
    return true;
}

bool Video::decode(const std::uint8_t* pkt, std::size_t size, std::string& err) {
    BitReader gb(pkt, size);
    const long bits_count = static_cast<long>(size * 8);
    if (version_ >= 'i') gb.skip(32);
    for (int plane = 0; plane < 3; ++plane) {
        const int plane_idx = (!plane || !swap_planes_) ? plane : (plane ^ 3);
        if (!decode_plane(gb, plane_idx, plane != 0, err)) return false;
        if (static_cast<long>(gb.count()) >= bits_count) break;
    }
    for (int p = 0; p < 3; ++p) last_[p] = cur_[p];
    first_ = false;
    return true;
}

void Video::to_rgba(std::vector<std::uint8_t>& out) const {
    out.resize(static_cast<std::size_t>(width_) * height_ * 4);
    for (std::uint32_t y = 0; y < height_; ++y) {
        const std::uint8_t* Y = cur_[0].data() + y * w_[0];
        const std::uint8_t* U = cur_[1].data() + (y >> 1) * w_[1];
        const std::uint8_t* V = cur_[2].data() + (y >> 1) * w_[1];
        std::uint8_t* o = out.data() + static_cast<std::size_t>(y) * width_ * 4;
        for (std::uint32_t x = 0; x < width_; ++x, o += 4) {
            const int c = (static_cast<int>(Y[x]) - 16) * 298, d = static_cast<int>(U[x >> 1]) - 128, e = static_cast<int>(V[x >> 1]) - 128;
            o[0] = static_cast<std::uint8_t>(std::clamp((c + 409 * e + 128) >> 8, 0, 255));
            o[1] = static_cast<std::uint8_t>(std::clamp((c - 100 * d - 208 * e + 128) >> 8, 0, 255));
            o[2] = static_cast<std::uint8_t>(std::clamp((c + 516 * d + 128) >> 8, 0, 255));
            o[3] = 255;
        }
    }
}

// ================================================================================================ audio (Bink DCT)
namespace {
const std::uint16_t kCriticalFreqs[25] = {100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500, 24500};
const std::uint8_t rle_length_tab[16] = {2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 32, 64};
float get_float(BitReader& gb) {
    const int power = static_cast<int>(gb.get(5));
    float f = std::ldexp(static_cast<float>(gb.get(23)), power - 23);
    if (gb.bit()) f = -f;
    return f;
}
}  // namespace

bool Audio::init(const Info& in, std::string& err) {
    if (!in.has_audio) { err = "sem audio"; return false; }
    channels_ = in.channels; rate_ = in.sample_rate; dct_ = in.audio_dct;
    if (channels_ < 1 || channels_ > 2) { err = "canais de audio invalidos"; return false; }
    // v24.2: RDFT (os .bik do Fallout Tactics): os canais vem intercalados num sinal so, com o dobro da taxa
    chn_ = dct_ ? channels_ : 1;
    const std::uint32_t rate = dct_ ? rate_ : rate_ * static_cast<std::uint32_t>(channels_);
    const int frame_len_bits = (rate_ < 22050 ? 9 : rate_ < 44100 ? 10 : 11) + (!dct_ && channels_ == 2 ? 1 : 0);
    frame_len_ = 1 << frame_len_bits;
    overlap_len_ = frame_len_ / 16;
    const int sample_rate_half = static_cast<int>((rate + 1) / 2);
    root_ = static_cast<float>((dct_ ? static_cast<double>(frame_len_) : 2.0) / (std::sqrt(static_cast<double>(frame_len_)) * 32768.0));
    for (int i = 0; i < 96; ++i) quant_table_[i] = std::exp(static_cast<float>(i) * 0.15289164787221953823f) * root_;
    for (num_bands_ = 1; num_bands_ < 25; ++num_bands_) if (sample_rate_half <= kCriticalFreqs[num_bands_ - 1]) break;
    bands_[0] = 2;
    for (int i = 1; i < num_bands_; ++i) bands_[i] = (static_cast<unsigned>(kCriticalFreqs[i - 1]) * static_cast<unsigned>(frame_len_) / static_cast<unsigned>(sample_rate_half)) & ~1u;
    bands_[num_bands_] = static_cast<unsigned>(frame_len_);
    for (auto& p : previous_) p.assign(static_cast<std::size_t>(overlap_len_), 0.f);
    // DCT-III de tamanho frame_len (como o ff_dct_calc DCT_III do FFmpeg antigo; o av_tx novo da o mesmo resultado):
    //   x[n] = c0/2 + soma_{k=1..N-1} c[k] cos(pi*k*(2n+1)/(2N)), com a escala 1/N do decodificador ja no root
    if (!dct_) { cos_.resize(static_cast<std::size_t>(frame_len_)); for (int k = 0; k < frame_len_ / 2; ++k) { const double w = 2 * 3.14159265358979323846 * k / frame_len_; cos_[static_cast<std::size_t>(k) * 2] = static_cast<float>(std::cos(w)); cos_[static_cast<std::size_t>(k) * 2 + 1] = static_cast<float>(std::sin(w)); } first_ = true; return true; }
    cos_.resize(static_cast<std::size_t>(frame_len_) * frame_len_);
    for (int n = 0; n < frame_len_; ++n)
        for (int k = 0; k < frame_len_; ++k)
            cos_[static_cast<std::size_t>(n) * frame_len_ + k] = static_cast<float>(std::cos(3.14159265358979323846 * k * (2.0 * n + 1.0) / (2.0 * frame_len_)));
    first_ = true;
    return true;
}

// RDFT inversa (escrita aqui): c[0] = X(0), c[1] = X(N/2), c[2k], c[2k+1] = parte real e imaginaria de X(k). FFT complexa de N pontos, base 2
static void inverse_rdft(const float* c, float* out, int N, const float* tw) {
    static thread_local std::vector<float> z; z.assign(static_cast<std::size_t>(N) * 2, 0.f); int bits = 0; while ((1 << bits) < N) ++bits;
    auto put = [&](int k, float re, float im) { unsigned r = 0; for (int b = 0; b < bits; ++b) if (k >> b & 1) r |= 1u << (bits - 1 - b); z[r * 2] = re; z[r * 2 + 1] = im; };
    put(0, c[0], 0); put(N / 2, c[1], 0); for (int k = 1; k < N / 2; ++k) { put(k, c[2 * k], -c[2 * k + 1]); put(N - k, c[2 * k], c[2 * k + 1]); }
    for (int L = 2; L <= N; L <<= 1) { const int h = L / 2, st = N / L; for (int i = 0; i < N; i += L) for (int j = 0; j < h; ++j) { const float wr = tw[j * st * 2], wi = tw[j * st * 2 + 1]; float* a = &z[static_cast<std::size_t>(i + j) * 2]; float* b = a + 2 * h; const float xr = b[0] * wr - b[1] * wi, xi = b[0] * wi + b[1] * wr; b[0] = a[0] - xr; b[1] = a[1] - xi; a[0] += xr; a[1] += xi; } }
    for (int i = 0; i < N; ++i) out[i] = z[static_cast<std::size_t>(i) * 2] * 0.5f;
}

bool Audio::decode_block(BitReader& gb, std::vector<float>& out) {
    std::vector<float> coeffs(static_cast<std::size_t>(frame_len_) + 2, 0.f);
    std::vector<float> ch_out[2];
    float quant[25];
    if (dct_) gb.skip(2);                                             // so o DCT tem esses 2 bits
    for (int ch = 0; ch < chn_; ++ch) {
        if (gb.left() < 58) return false;
        coeffs[0] = get_float(gb) * root_;
        coeffs[1] = get_float(gb) * root_;
        if (gb.left() < num_bands_ * 8) return false;
        for (int i = 0; i < num_bands_; ++i) { const int value = static_cast<int>(gb.get(8)); quant[i] = quant_table_[std::min(value, 95)]; }
        int k = 0;
        float q = quant[0];
        int i = 2;
        while (i < frame_len_) {
            int j;
            if (gb.bit()) { const int v = static_cast<int>(gb.get(4)); j = i + rle_length_tab[v] * 8; }
            else j = i + 8;
            j = std::min(j, frame_len_);
            const int width = static_cast<int>(gb.get(4));
            if (width == 0) {
                std::fill(coeffs.begin() + i, coeffs.begin() + j, 0.f);
                i = j;
                while (bands_[k] < static_cast<unsigned>(i)) q = quant[k++];
            } else {
                while (i < j) {
                    if (bands_[k] == static_cast<unsigned>(i)) q = quant[k++];
                    const int coeff = static_cast<int>(gb.get(width));
                    if (coeff) coeffs[static_cast<std::size_t>(i)] = gb.bit() ? -q * static_cast<float>(coeff) : q * static_cast<float>(coeff);
                    else coeffs[static_cast<std::size_t>(i)] = 0.f;
                    ++i;
                }
            }
        }
        if (!dct_) { ch_out[ch].resize(static_cast<std::size_t>(frame_len_)); inverse_rdft(coeffs.data(), ch_out[ch].data(), frame_len_, cos_.data()); continue; }
        coeffs[0] /= 0.5f;
        // DCT-III (escala 1/frame_len como o av_tx do FFmpeg com scale = 1/(1<<frame_len_bits))
        ch_out[ch].assign(static_cast<std::size_t>(frame_len_), 0.f);
        const float inv = 1.f / static_cast<float>(frame_len_);
        for (int n = 0; n < frame_len_; ++n) {
            const float* cr = &cos_[static_cast<std::size_t>(n) * frame_len_];
            double acc = coeffs[0] * 0.5;
            for (int kk = 1; kk < frame_len_; ++kk) acc += static_cast<double>(coeffs[static_cast<std::size_t>(kk)]) * cr[kk];
            ch_out[ch][static_cast<std::size_t>(n)] = static_cast<float>(acc) * inv * 2.f;
        }
    }
    for (int ch = 0; ch < chn_; ++ch) {
        const int count = overlap_len_ * chn_;
        if (!first_) {
            int j = ch;
            for (int i = 0; i < overlap_len_; ++i, j += chn_)
                ch_out[ch][static_cast<std::size_t>(i)] = (previous_[ch][static_cast<std::size_t>(i)] * static_cast<float>(count - j) + ch_out[ch][static_cast<std::size_t>(i)] * static_cast<float>(j)) / static_cast<float>(count);
        }
        std::copy(ch_out[ch].end() - overlap_len_, ch_out[ch].end(), previous_[ch].begin());
    }
    first_ = false;
    const int n = frame_len_ - overlap_len_;
    for (int i = 0; i < n; ++i) for (int ch = 0; ch < chn_; ++ch) out.push_back(ch_out[ch][static_cast<std::size_t>(i)]);
    return true;
}

bool Audio::decode(const std::uint8_t* pkt, std::size_t size, std::vector<float>& out, std::string& err) {
    if (size < 4) { err = "pacote de audio pequeno"; return false; }
    BitReader gb(pkt, size);
    gb.skip(32);                                                      // tamanho decodificado (informativo)
    while (gb.left() > 0) {
        if (!decode_block(gb, out)) { err = "bloco de audio incompleto"; return false; }
        if (gb.count() & 31) gb.skip(32 - (gb.count() & 31));
    }
    return true;
}

}}  // namespace f3v::bink
