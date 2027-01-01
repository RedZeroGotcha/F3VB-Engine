// v23: .f3v (ver video_f3v.h).
#include "video_f3v.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

#include "bink/bink_decoder.h"

namespace f3v {

namespace {
void put32(std::vector<std::uint8_t>& o, std::uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back(static_cast<std::uint8_t>(v >> (8 * i))); }
void put64(std::vector<std::uint8_t>& o, std::uint64_t v) { for (int i = 0; i < 8; ++i) o.push_back(static_cast<std::uint8_t>(v >> (8 * i))); }
std::uint32_t get32(const std::uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24); }
std::uint64_t get64(const std::uint8_t* p) { return get32(p) | (static_cast<std::uint64_t>(get32(p + 4)) << 32); }

std::uint64_t file_size(const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return 0;
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fclose(f);
    return n > 0 ? static_cast<std::uint64_t>(n) : 0;
}

// diferenca contra o quadro anterior: pulos (iguais) e trechos novos
void encode_plane(const std::uint8_t* cur, const std::uint8_t* prev, std::size_t n, std::vector<std::uint8_t>& o) {
    std::size_t i = 0;
    while (i < n) {
        std::size_t same = 0;
        while (i + same < n && same < 128 && cur[i + same] == prev[i + same]) ++same;
        if (same >= 2 || (same == 1 && i + 1 == n)) { o.push_back(static_cast<std::uint8_t>(same - 1)); i += same; continue; }
        // trecho novo: vai ate achar 2 iguais seguidos (ou 128 bytes)
        std::size_t len = 0;
        while (i + len < n && len < 128) {
            if (i + len + 1 < n && cur[i + len] == prev[i + len] && cur[i + len + 1] == prev[i + len + 1]) break;
            ++len;
        }
        if (len == 0) len = 1;
        o.push_back(static_cast<std::uint8_t>(0x7F + len));
        o.insert(o.end(), cur + i, cur + i + len);
        i += len;
    }
}

bool decode_plane(const std::uint8_t*& p, const std::uint8_t* end, std::uint8_t* dst, std::size_t n) {
    std::size_t i = 0;
    while (i < n) {
        if (p >= end) return false;
        const std::uint8_t op = *p++;
        if (op < 0x80) { i += static_cast<std::size_t>(op) + 1; }
        else {
            const std::size_t len = static_cast<std::size_t>(op) - 0x7F;
            if (i + len > n || p + len > end) return false;
            std::memcpy(dst + i, p, len);
            p += len; i += len;
        }
    }
    return i == n;
}
}  // namespace

void yuv420_to_bgra(const std::uint8_t* Y, int ys, const std::uint8_t* U, const std::uint8_t* V, int cs, int w, int h, std::uint8_t* out) {
    for (int y = 0; y < h; ++y) {
        const std::uint8_t* yr = Y + y * ys;
        const std::uint8_t* ur = U + (y >> 1) * cs;
        const std::uint8_t* vr = V + (y >> 1) * cs;
        std::uint8_t* o = out + static_cast<std::size_t>(y) * static_cast<std::size_t>(w) * 4;
        for (int x = 0; x < w; ++x, o += 4) {
            const int c = (static_cast<int>(yr[x]) - 16) * 298, d = static_cast<int>(ur[x >> 1]) - 128, e = static_cast<int>(vr[x >> 1]) - 128;
            o[2] = static_cast<std::uint8_t>(std::clamp((c + 409 * e + 128) >> 8, 0, 255));
            o[1] = static_cast<std::uint8_t>(std::clamp((c - 100 * d - 208 * e + 128) >> 8, 0, 255));
            o[0] = static_cast<std::uint8_t>(std::clamp((c + 516 * d + 128) >> 8, 0, 255));
            o[3] = 255;
        }
    }
}

bool convert_bink_to_f3v(const std::string& mve, const std::string& out, std::string& err, const std::function<void(float)>& progress) {
    std::vector<std::uint8_t> data;
    {
        std::ifstream f(mve, std::ios::binary);
        if (!f) { err = "nao abriu " + mve; return false; }
        data.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    bink::File file;
    if (!file.open(data, err)) return false;
    const bink::Info& in = file.info();
    bink::Video vid;
    if (!vid.init(in, err)) return false;
    bink::Audio aud;
    std::string aerr;
    const bool has_audio = in.has_audio && aud.init(in, aerr);

    const std::string tmp = out + ".tmp";
    std::FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) { err = "nao consegui gravar " + tmp; return false; }
    std::vector<std::uint8_t> head;
    head.insert(head.end(), {'F', '3', 'V', 'B', 'M', 'O', 'V', '1'});
    for (int i = 0; i < 14; ++i) put32(head, 0);        // preenchido no fim
    head.resize(8 + 10 * 4 + 3 * 8);
    std::fwrite(head.data(), 1, head.size(), f);
    std::uint64_t pos = head.size();

    const int w = static_cast<int>(in.width), h = static_cast<int>(in.height), cw = w / 2, ch = h / 2;
    std::vector<std::uint8_t> prev[3], cur[3];
    prev[0].assign(static_cast<std::size_t>(w) * h, 16);
    prev[1].assign(static_cast<std::size_t>(cw) * ch, 128);
    prev[2].assign(static_cast<std::size_t>(cw) * ch, 128);
    for (int p = 0; p < 3; ++p) cur[p].resize(prev[p].size());
    std::vector<std::uint64_t> index;
    std::vector<float> pcmf;
    std::vector<std::uint8_t> enc;
    bool ok = true;
    for (std::uint32_t i = 0; i < in.frames && ok; ++i) {
        const std::uint8_t *a = nullptr, *v = nullptr;
        std::size_t as = 0, vs = 0;
        if (!file.packet(i, a, as, v, vs)) { err = "pacote " + std::to_string(i) + " invalido"; ok = false; break; }
        if (has_audio && a && !aud.decode(a, as, pcmf, aerr)) { /* audio ruim: segue sem esse pedaco */ }
        if (!vid.decode(v, vs, err)) { err = "quadro " + std::to_string(i) + ": " + err; ok = false; break; }
        enc.clear();
        for (int p = 0; p < 3; ++p) {
            const int pw = p ? cw : w, ph = p ? ch : h;
            for (int y = 0; y < ph; ++y) std::memcpy(cur[p].data() + static_cast<std::size_t>(y) * pw, vid.plane(p) + static_cast<std::size_t>(y) * vid.stride(p), static_cast<std::size_t>(pw));
            encode_plane(cur[p].data(), prev[p].data(), cur[p].size(), enc);
            prev[p].swap(cur[p]);
        }
        index.push_back(pos);
        if (std::fwrite(enc.data(), 1, enc.size(), f) != enc.size()) { err = "disco cheio?"; ok = false; }
        pos += enc.size();
        if (progress) progress(static_cast<float>(i + 1) / static_cast<float>(in.frames));
    }
    index.push_back(pos);
    const std::uint64_t audio_pos = pos;
    std::vector<std::int16_t> pcm(pcmf.size());
    for (std::size_t i = 0; i < pcmf.size(); ++i) pcm[i] = static_cast<std::int16_t>(std::clamp(static_cast<int>(std::lround(pcmf[i] * 32767.f)), -32768, 32767));
    if (ok && !pcm.empty() && std::fwrite(pcm.data(), 2, pcm.size(), f) != pcm.size()) { err = "disco cheio?"; ok = false; }
    pos += pcm.size() * 2;
    const std::uint64_t index_pos = pos;
    std::vector<std::uint8_t> ib;
    for (std::uint64_t x : index) put64(ib, x);
    if (ok && std::fwrite(ib.data(), 1, ib.size(), f) != ib.size()) { err = "disco cheio?"; ok = false; }
    // cabecalho de verdade
    head.clear();
    head.insert(head.end(), {'F', '3', 'V', 'B', 'M', 'O', 'V', '1'});
    put32(head, 1); put32(head, in.width); put32(head, in.height); put32(head, in.frames); put32(head, in.fps_num); put32(head, in.fps_den);
    put32(head, has_audio ? in.sample_rate : 0); put32(head, has_audio ? static_cast<std::uint32_t>(in.channels) : 0);
    put32(head, has_audio ? static_cast<std::uint32_t>(pcm.size() / static_cast<std::size_t>(in.channels)) : 0); put32(head, 0);
    put64(head, static_cast<std::uint64_t>(data.size())); put64(head, audio_pos); put64(head, index_pos);
    std::fseek(f, 0, SEEK_SET);
    if (ok && std::fwrite(head.data(), 1, head.size(), f) != head.size()) { err = "disco cheio?"; ok = false; }
    if (std::fclose(f) != 0) ok = false;
    if (!ok) { std::remove(tmp.c_str()); if (err.empty()) err = "falha ao gravar"; return false; }
    std::remove(out.c_str());
    if (std::rename(tmp.c_str(), out.c_str()) != 0) { std::remove(tmp.c_str()); err = "nao consegui renomear " + tmp; return false; }
    return true;
}

bool f3v_up_to_date(const std::string& f3v, const std::string& mve) {
    std::FILE* f = std::fopen(f3v.c_str(), "rb");
    if (!f) return false;
    std::uint8_t h[8 + 40 + 24];
    const bool rd = std::fread(h, 1, sizeof h, f) == sizeof h;
    std::fclose(f);
    if (!rd || std::memcmp(h, "F3VBMOV1", 8) != 0 || get32(h + 8) != 1) return false;
    return get64(h + 48) == file_size(mve);
}

bool F3vReader::open(const std::string& path, std::string& err) {
    close();
    f_ = std::fopen(path.c_str(), "rb");
    if (!f_) { err = "nao abriu " + path; return false; }
    std::uint8_t h[8 + 40 + 24];
    if (std::fread(h, 1, sizeof h, f_) != sizeof h || std::memcmp(h, "F3VBMOV1", 8) != 0 || get32(h + 8) != 1) { err = "nao e um .f3v (versao 1)"; close(); return false; }
    h_.width = get32(h + 12); h_.height = get32(h + 16); h_.frames = get32(h + 20); h_.fps_num = get32(h + 24); h_.fps_den = get32(h + 28);
    h_.audio_rate = get32(h + 32); h_.audio_channels = get32(h + 36); h_.audio_frames = get32(h + 40);
    h_.src_size = get64(h + 48); h_.audio_pos = get64(h + 56); h_.index_pos = get64(h + 64);
    if (!h_.width || !h_.height || h_.width > 7680 || h_.height > 4800 || !h_.frames || !h_.fps_num || !h_.fps_den) { err = ".f3v com cabecalho invalido"; close(); return false; }
    std::vector<std::uint8_t> ib(static_cast<std::size_t>(h_.frames + 1) * 8);
    if (std::fseek(f_, static_cast<long>(h_.index_pos), SEEK_SET) != 0 || std::fread(ib.data(), 1, ib.size(), f_) != ib.size()) { err = ".f3v sem indice"; close(); return false; }
    index_.resize(h_.frames + 1);
    for (std::size_t i = 0; i <= h_.frames; ++i) index_[i] = get64(ib.data() + i * 8);
    plane_[0].assign(static_cast<std::size_t>(h_.width) * h_.height, 16);
    plane_[1].assign(static_cast<std::size_t>(h_.width / 2) * (h_.height / 2), 128);
    plane_[2] = plane_[1];
    next_ = 0;
    return true;
}

void F3vReader::close() {
    if (f_) std::fclose(f_);
    f_ = nullptr;
    index_.clear();
}

bool F3vReader::next_bgra(std::vector<std::uint8_t>& out) {
    if (!f_ || next_ >= h_.frames) return false;
    const std::uint64_t a = index_[next_], b = index_[next_ + 1];
    if (b < a || b - a > (64u << 20)) return false;
    buf_.resize(static_cast<std::size_t>(b - a));
    if (std::fseek(f_, static_cast<long>(a), SEEK_SET) != 0 || std::fread(buf_.data(), 1, buf_.size(), f_) != buf_.size()) return false;
    const std::uint8_t* p = buf_.data();
    const std::uint8_t* end = p + buf_.size();
    for (int i = 0; i < 3; ++i) if (!decode_plane(p, end, plane_[i].data(), plane_[i].size())) return false;
    out.resize(static_cast<std::size_t>(h_.width) * h_.height * 4);
    yuv420_to_bgra(plane_[0].data(), static_cast<int>(h_.width), plane_[1].data(), plane_[2].data(), static_cast<int>(h_.width / 2),
                   static_cast<int>(h_.width), static_cast<int>(h_.height), out.data());
    ++next_;
    return true;
}

bool F3vReader::read_audio(std::vector<std::int16_t>& out) {
    out.clear();
    if (!f_ || !h_.audio_channels || !h_.audio_frames) return false;
    out.resize(static_cast<std::size_t>(h_.audio_frames) * h_.audio_channels);
    if (std::fseek(f_, static_cast<long>(h_.audio_pos), SEEK_SET) != 0 || std::fread(out.data(), 2, out.size(), f_) != out.size()) { out.clear(); return false; }
    return true;
}

}  // namespace f3v
