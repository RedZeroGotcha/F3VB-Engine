// v23.4: leitor .bos (ZIP) + inflate (RFC 1951), escrito do zero para o F3VB. Ver ft_bos.h.
#include "ft_bos.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace ft {
namespace {

std::uint32_t rd16(const std::uint8_t* p) { return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8); }
std::uint32_t rd32(const std::uint8_t* p) { return rd16(p) | (rd16(p + 2) << 16); }
std::string norm(std::string s) {
    for (char& c : s) { if (c == '\\') c = '/'; c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
    return s;
}
bool read_at(FILE* f, long long off, void* buf, std::size_t n) {
#ifdef _WIN32
    if (_fseeki64(f, off, SEEK_SET) != 0) return false;
#else
    if (fseeko(f, static_cast<off_t>(off), SEEK_SET) != 0) return false;
#endif
    return std::fread(buf, 1, n, f) == n;
}
FILE* open_read(const std::string& path) {
#ifdef _WIN32
    std::wstring w;   // caminho UTF-8 -> UTF-16 (pastas com acento)
    for (std::size_t i = 0; i < path.size();) {
        unsigned c = static_cast<unsigned char>(path[i]);
        unsigned cp = c, len = 1;
        if (c >= 0xF0) { cp = c & 7; len = 4; } else if (c >= 0xE0) { cp = c & 15; len = 3; } else if (c >= 0xC0) { cp = c & 31; len = 2; }
        for (unsigned k = 1; k < len && i + k < path.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(path[i + k]) & 63);
        i += len;
        if (cp >= 0x10000) { cp -= 0x10000; w += static_cast<wchar_t>(0xD800 + (cp >> 10)); w += static_cast<wchar_t>(0xDC00 + (cp & 1023)); }
        else w += static_cast<wchar_t>(cp);
    }
    return _wfopen(w.c_str(), L"rb");
#else
    return std::fopen(path.c_str(), "rb");
#endif
}

// ---- inflate: leitor de bits LSB primeiro + Huffman canonico por contagem (como descrito na RFC 1951 3.2.2)
struct Bits {
    const std::uint8_t* p; std::size_t n, pos = 0; std::uint32_t buf = 0; int cnt = 0; bool bad = false;
    int need(int k) {
        while (cnt < k) { if (pos >= n) { bad = true; return 0; } buf |= static_cast<std::uint32_t>(p[pos++]) << cnt; cnt += 8; }
        const int v = static_cast<int>(buf & ((1u << k) - 1)); buf >>= k; cnt -= k; return v;
    }
};
struct Huff { std::uint16_t count[16]{}; std::uint16_t sym[320]{}; };
bool build(Huff& h, const std::uint8_t* len, int n) {
    std::memset(h.count, 0, sizeof h.count);
    for (int i = 0; i < n; ++i) ++h.count[len[i]];
    h.count[0] = 0;
    int left = 1;
    for (int l = 1; l < 16; ++l) { left <<= 1; left -= h.count[l]; if (left < 0) return false; }   // excesso de codigos
    std::uint16_t offs[16]; offs[1] = 0;
    for (int l = 1; l < 15; ++l) offs[l + 1] = static_cast<std::uint16_t>(offs[l] + h.count[l]);
    for (int i = 0; i < n; ++i) if (len[i]) h.sym[offs[len[i]]++] = static_cast<std::uint16_t>(i);
    return true;
}
int decode(Bits& b, const Huff& h) {
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; ++l) {
        code |= b.need(1);
        if (b.bad) return -1;
        const int c = h.count[l];
        if (code - c < first) return h.sym[index + (code - first)];
        index += c; first += c; first <<= 1; code <<= 1;
    }
    return -1;
}
const std::uint16_t kLBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const std::uint8_t kLExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const std::uint16_t kDBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const std::uint8_t kDExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

bool codes(Bits& b, std::vector<std::uint8_t>& out, const Huff& lit, const Huff& dist, std::string& err) {
    for (;;) {
        int s = decode(b, lit);
        if (s < 0) { err = "codigo invalido"; return false; }
        if (s < 256) { out.push_back(static_cast<std::uint8_t>(s)); continue; }
        if (s == 256) return true;
        s -= 257;
        if (s >= 29) { err = "comprimento invalido"; return false; }
        const int len = kLBase[s] + b.need(kLExtra[s]);
        const int ds = decode(b, dist);
        if (ds < 0 || ds >= 30) { err = "distancia invalida"; return false; }
        const std::size_t d = static_cast<std::size_t>(kDBase[ds] + b.need(kDExtra[ds]));
        if (b.bad) { err = "fim antes da hora"; return false; }
        if (d > out.size()) { err = "distancia antes do inicio"; return false; }
        const std::size_t from = out.size() - d;
        for (int k = 0; k < len; ++k) out.push_back(out[from + static_cast<std::size_t>(k)]);
    }
}

}  // namespace

std::uint32_t crc32(const std::uint8_t* d, std::size_t n) {
    static std::uint32_t t[256]; static bool init = false;
    if (!init) { for (std::uint32_t i = 0; i < 256; ++i) { std::uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[i] = c; } init = true; }
    std::uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i) c = t[(c ^ d[i]) & 255] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

bool inflate_raw(const std::uint8_t* in, std::size_t n, std::vector<std::uint8_t>& out, std::size_t expected, std::string& err) {
    Bits b{in, n};
    out.clear(); out.reserve(expected);
    int last = 0;
    do {
        last = b.need(1);
        const int type = b.need(2);
        if (b.bad) { err = "fim antes da hora"; return false; }
        if (type == 0) {                                   // guardado
            b.buf = 0; b.cnt = 0;                         // alinha no byte
            if (b.pos + 4 > n) { err = "bloco guardado cortado"; return false; }
            const std::uint32_t len = rd16(in + b.pos), nlen = rd16(in + b.pos + 2); b.pos += 4;
            if ((len ^ 0xFFFF) != nlen || b.pos + len > n) { err = "bloco guardado invalido"; return false; }
            out.insert(out.end(), in + b.pos, in + b.pos + len); b.pos += len;
        } else if (type == 1) {                            // Huffman fixo
            static Huff lit, dist; static bool done = false;
            if (!done) {
                std::uint8_t l[288]; int i = 0;
                for (; i < 144; ++i) l[i] = 8;
                for (; i < 256; ++i) l[i] = 9;
                for (; i < 280; ++i) l[i] = 7;
                for (; i < 288; ++i) l[i] = 8;
                build(lit, l, 288);
                std::uint8_t d[30]; for (auto& x : d) x = 5; build(dist, d, 30);
                done = true;
            }
            if (!codes(b, out, lit, dist, err)) return false;
        } else if (type == 2) {                            // Huffman dinamico
            const int nlen = b.need(5) + 257, ndist = b.need(5) + 1, ncode = b.need(4) + 4;
            if (nlen > 286 || ndist > 30) { err = "cabecalho dinamico invalido"; return false; }
            static const std::uint8_t ord[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            std::uint8_t lens[320] = {};
            for (int i = 0; i < ncode; ++i) lens[ord[i]] = static_cast<std::uint8_t>(b.need(3));
            Huff lc; if (!build(lc, lens, 19)) { err = "tabela de comprimentos invalida"; return false; }
            int i = 0;
            std::memset(lens, 0, sizeof lens);
            while (i < nlen + ndist) {
                const int s = decode(b, lc);
                if (s < 0) { err = "comprimento invalido"; return false; }
                if (s < 16) { lens[i++] = static_cast<std::uint8_t>(s); continue; }
                int rep = 0; std::uint8_t v = 0;
                if (s == 16) { if (i == 0) { err = "repeticao sem anterior"; return false; } v = lens[i - 1]; rep = 3 + b.need(2); }
                else if (s == 17) rep = 3 + b.need(3);
                else rep = 11 + b.need(7);
                if (i + rep > nlen + ndist) { err = "repeticao demais"; return false; }
                while (rep--) lens[i++] = v;
            }
            Huff lit, dist;
            if (!build(lit, lens, nlen) || !build(dist, lens + nlen, ndist)) { err = "tabela invalida"; return false; }
            if (!codes(b, out, lit, dist, err)) return false;
        } else { err = "tipo de bloco 3"; return false; }
    } while (!last);
    return true;
}

bool BosArchive::open(const std::string& path, std::string& err) {
    path_ = path; entries_.clear();
    FILE* f = open_read(path);
    if (!f) { err = "nao abriu " + path; return false; }
#ifdef _WIN32
    _fseeki64(f, 0, SEEK_END); const long long size = _ftelli64(f);
#else
    fseeko(f, 0, SEEK_END); const long long size = static_cast<long long>(ftello(f));
#endif
    // fim do diretorio central ("PK\5\6"): nos ultimos 64 KB + 22
    const long long tail = std::min<long long>(size, 65557);
    std::vector<std::uint8_t> t(static_cast<std::size_t>(tail));
    if (!read_at(f, size - tail, t.data(), t.size())) { std::fclose(f); err = "nao leu o fim"; return false; }
    long long eocd = -1;
    for (long long i = tail - 22; i >= 0; --i) if (rd32(&t[static_cast<std::size_t>(i)]) == 0x06054b50u) { eocd = i; break; }
    if (eocd < 0) { std::fclose(f); err = "nao e um .bos/ZIP (sem fim de diretorio)"; return false; }
    const std::uint8_t* e = &t[static_cast<std::size_t>(eocd)];
    const std::uint32_t count = rd16(e + 10), cd_size = rd32(e + 12), cd_off = rd32(e + 16);
    std::vector<std::uint8_t> cd(cd_size);
    if (!read_at(f, cd_off, cd.data(), cd.size())) { std::fclose(f); err = "nao leu o diretorio central"; return false; }
    std::fclose(f);
    std::size_t p = 0;
    for (std::uint32_t k = 0; k < count; ++k) {
        if (p + 46 > cd.size() || rd32(&cd[p]) != 0x02014b50u) { err = "diretorio central quebrado na entrada " + std::to_string(k); return false; }
        BosEntry b;
        b.method = rd16(&cd[p + 10]); b.crc = rd32(&cd[p + 16]); b.csize = rd32(&cd[p + 20]); b.usize = rd32(&cd[p + 24]);
        const std::uint32_t nl = rd16(&cd[p + 28]), xl = rd16(&cd[p + 30]), cl = rd16(&cd[p + 32]);
        b.local_offset = rd32(&cd[p + 42]);
        if (p + 46 + nl > cd.size()) { err = "nome cortado"; return false; }
        b.name.assign(reinterpret_cast<const char*>(&cd[p + 46]), nl);
        for (char& c : b.name) if (c == '\\') c = '/';
        p += 46 + nl + xl + cl;
        if (!b.name.empty() && b.name.back() != '/') entries_.push_back(std::move(b));
    }
    return true;
}

const BosEntry* BosArchive::find(const std::string& name) const {
    const std::string n = norm(name);
    for (const BosEntry& e : entries_) if (norm(e.name) == n) return &e;
    return nullptr;
}

bool BosArchive::read(const BosEntry& e, std::vector<std::uint8_t>& out, std::string& err) const {
    FILE* f = open_read(path_);
    if (!f) { err = "nao abriu " + path_; return false; }
    std::uint8_t lh[30];
    if (!read_at(f, e.local_offset, lh, 30) || rd32(lh) != 0x04034b50u) { std::fclose(f); err = "cabecalho local invalido"; return false; }
    const long long data = static_cast<long long>(e.local_offset) + 30 + rd16(lh + 26) + rd16(lh + 28);
    std::vector<std::uint8_t> c(e.csize);
    if (!read_at(f, data, c.data(), c.size())) { std::fclose(f); err = "dados cortados"; return false; }
    std::fclose(f);
    if (e.method == 0) out = std::move(c);
    else if (e.method == 8) { if (!inflate_raw(c.data(), c.size(), out, e.usize, err)) return false; }
    else { err = "metodo " + std::to_string(e.method) + " nao suportado"; return false; }
    if (out.size() != e.usize) { err = "tamanho diferente do diretorio"; return false; }
    if (crc32(out.data(), out.size()) != e.crc) { err = "CRC diferente"; return false; }
    return true;
}

}  // namespace ft
