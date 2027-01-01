// v24.1: ver texcache.h
#include "texcache.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <unordered_map>

namespace f3v {
namespace {
constexpr std::uint32_t kVersion = 1;                    // muda se os codificadores mudarem
constexpr std::size_t kMaxBytes = std::size_t{768} << 20;
struct Head { char magic[4]; std::uint32_t version; std::uint64_t key; std::uint32_t codec, levels; std::uint64_t sum; };
static_assert(sizeof(Head) == 32);
struct Entry { long long at = 0; std::uint32_t codec = 0, levels = 0; std::uint64_t sum = 0; };
std::filesystem::path g_file;
std::unordered_map<std::uint64_t, Entry> g_index;
TexCacheStats g_st;
bool g_on = false;

std::uint64_t mix(std::uint64_t h, const void* p, std::size_t n) {    // FNV-1a em palavras de 8 bytes (rapido para imagens grandes)
    const std::uint8_t* b = static_cast<const std::uint8_t*>(p);
    for (; n >= 8; n -= 8, b += 8) { std::uint64_t w; std::memcpy(&w, b, 8); h = (h ^ w) * 0x100000001B3ull; h ^= h >> 29; }
    for (; n; --n, ++b) h = (h ^ *b) * 0x100000001B3ull;
    return h;
}
std::FILE* open_file(const char* mode) {
#ifdef _WIN32
    const std::wstring m(mode, mode + std::strlen(mode)); return _wfopen(g_file.c_str(), m.c_str());
#else
    return std::fopen(g_file.c_str(), mode);
#endif
}
bool seek(std::FILE* f, long long at) {
#ifdef _WIN32
    return _fseeki64(f, at, SEEK_SET) == 0;
#else
    return fseeko(f, static_cast<off_t>(at), SEEK_SET) == 0;
#endif
}
}  // namespace

void texcache_open(const std::string& dir) {
    g_on = false; g_index.clear(); g_st = {};
    if (dir.empty()) return;
    std::error_code ec; const std::filesystem::path d(std::u8string(reinterpret_cast<const char8_t*>(dir.data()), dir.size()));
    std::filesystem::create_directories(d, ec); g_file = d / "textures.f3tc"; g_on = true;
    const auto size = std::filesystem::file_size(g_file, ec); if (ec) return;
    if (size > kMaxBytes) { std::filesystem::remove(g_file, ec); return; }      // passou do limite: recomeca
    long long at = 0; bool cut = false;
    if (std::FILE* f = open_file("rb")) {
        while (at + static_cast<long long>(sizeof(Head)) <= static_cast<long long>(size)) {
            Head h; std::uint32_t lv[3 * 16];
            if (!seek(f, at) || std::fread(&h, sizeof h, 1, f) != 1 || std::memcmp(h.magic, "F3TC", 4) != 0 || h.version != kVersion || h.levels == 0 || h.levels > 16 || std::fread(lv, 12, h.levels, f) != h.levels) { cut = true; break; }
            long long end = at + static_cast<long long>(sizeof h) + 12ll * h.levels; for (std::uint32_t i = 0; i < h.levels; ++i) end += lv[i * 3 + 2];
            if (end > static_cast<long long>(size)) { cut = true; break; }
            g_index[h.key] = {at, h.codec, h.levels, h.sum}; at = end;
        }
        std::fclose(f);
    }
    if (cut || at != static_cast<long long>(size)) std::filesystem::resize_file(g_file, static_cast<std::uintmax_t>(at), ec);      // tira a ponta estragada
    g_st.entries = g_index.size(); g_st.bytes = static_cast<std::size_t>(at);
}
std::uint64_t texcache_key(const Image& img, int codec) {
    std::uint64_t h = 0xCBF29CE484222325ull; const std::uint32_t k[4] = {static_cast<std::uint32_t>(img.w), static_cast<std::uint32_t>(img.h), static_cast<std::uint32_t>(codec), kVersion};
    return mix(mix(h, k, sizeof k), img.rgba.data(), img.rgba.size());
}
bool texcache_get(std::uint64_t key, int codec, std::vector<TexLevel>& out) {
    if (!g_on) return false;
    const auto it = g_index.find(key);
    if (it == g_index.end() || it->second.codec != static_cast<std::uint32_t>(codec)) { ++g_st.misses; return false; }
    bool ok = false; out.clear();
    if (std::FILE* f = open_file("rb")) {
        std::uint32_t lv[3 * 16]; const Entry& e = it->second;
        ok = seek(f, e.at + static_cast<long long>(sizeof(Head))) && std::fread(lv, 12, e.levels, f) == e.levels; std::uint64_t sum = 0xCBF29CE484222325ull;
        for (std::uint32_t i = 0; ok && i < e.levels; ++i) {
            TexLevel l; l.w = static_cast<int>(lv[i * 3]); l.h = static_cast<int>(lv[i * 3 + 1]); ok = lv[i * 3 + 2] < (1u << 28); if (!ok) break;
            l.data.resize(lv[i * 3 + 2]); ok = std::fread(l.data.data(), 1, l.data.size(), f) == l.data.size(); sum = mix(sum, l.data.data(), l.data.size()); out.push_back(std::move(l));
        }
        ok = ok && sum == e.sum; std::fclose(f);
    }
    if (!ok) { ++g_st.bad; g_index.erase(it); out.clear(); return false; }
    ++g_st.hits; return true;
}
void texcache_put(std::uint64_t key, int codec, const std::vector<TexLevel>& levels) {
    if (!g_on || levels.empty() || levels.size() > 16 || g_st.bytes > kMaxBytes) return;
    std::vector<std::uint8_t> b(sizeof(Head) + 12 * levels.size()); Head h{{'F', '3', 'T', 'C'}, kVersion, key, static_cast<std::uint32_t>(codec), static_cast<std::uint32_t>(levels.size()), 0xCBF29CE484222325ull};
    for (std::size_t i = 0; i < levels.size(); ++i) {
        const TexLevel& l = levels[i]; const std::uint32_t v[3] = {static_cast<std::uint32_t>(l.w), static_cast<std::uint32_t>(l.h), static_cast<std::uint32_t>(l.data.size())};
        std::memcpy(b.data() + sizeof(Head) + 12 * i, v, 12); h.sum = mix(h.sum, l.data.data(), l.data.size()); b.insert(b.end(), l.data.begin(), l.data.end());
    }
    std::memcpy(b.data(), &h, sizeof h);
    std::FILE* f = open_file("ab"); if (!f) { g_on = false; return; }           // pasta so de leitura: segue sem cache
    std::error_code ec; const auto at = std::filesystem::file_size(g_file, ec);
    const bool ok = std::fwrite(b.data(), 1, b.size(), f) == b.size(); const bool closed = std::fclose(f) == 0;
    if (!ok || !closed || ec) { g_on = false; return; }                          // disco cheio: a ponta cortada sai na proxima abertura
    g_index[key] = {static_cast<long long>(at), h.codec, h.levels, h.sum}; g_st.entries = g_index.size(); g_st.bytes = static_cast<std::size_t>(at) + b.size();
}
TexCacheStats texcache_stats() { return g_st; }
}  // namespace f3v
