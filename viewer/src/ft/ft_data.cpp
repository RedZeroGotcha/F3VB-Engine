// v24: ver ft_data.h. Formatos descritos em docs/specs/fallout_tactics.md (medidos nos arquivos do jogo).
#include "ft_data.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;
namespace ft {
namespace {

fs::path u8p(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string p8(const fs::path& p) { const std::u8string s = p.generic_u8string(); return std::string(s.begin(), s.end()); }

// leitor com limite: qualquer passada do fim marca erro e devolve zero (arquivo quebrado nunca derruba o jogo)
struct R {
    const std::uint8_t* d; std::size_t n, o; bool bad = false;
    bool need(std::size_t k) { if (bad || k > n - std::min(o, n)) { bad = true; return false; } return true; }
    std::uint8_t u8() { if (!need(1)) return 0; return d[o++]; }
    std::uint16_t u16() { if (!need(2)) return 0; const std::uint16_t v = static_cast<std::uint16_t>(d[o] | (d[o + 1] << 8)); o += 2; return v; }
    std::uint32_t u32() { if (!need(4)) return 0; std::uint32_t v = d[o] | (static_cast<std::uint32_t>(d[o + 1]) << 8) | (static_cast<std::uint32_t>(d[o + 2]) << 16) | (static_cast<std::uint32_t>(d[o + 3]) << 24); o += 4; return v; }
    std::int32_t i32() { return static_cast<std::int32_t>(u32()); }
    float f32() { const std::uint32_t v = u32(); float f; std::memcpy(&f, &v, 4); return f; }
    std::string str() {
        std::uint32_t k = u32();
        if (k & 0x80000000u) {                                                // arquivos do patch: texto em UTF-16 (o bit mais alto do tamanho avisa)
            k &= 0x7FFFFFFFu; if (k > n || !need(static_cast<std::size_t>(k) * 2)) { bad = true; return {}; }
            std::string s; for (std::uint32_t i = 0; i < k; ++i) { const std::uint16_t c = u16(); s += c < 256 ? static_cast<char>(c) : '?'; }
            return s;
        }
        if (!need(k)) return {};
        std::string s(reinterpret_cast<const char*>(d + o), k); o += k; return s;
    }
    void skip(std::size_t k) { if (need(k)) o += k; }
    bool tag(const char* t) { const std::size_t k = std::strlen(t) + 1; if (!need(k) || std::memcmp(d + o, t, k) != 0) { bad = true; return false; } o += k; return true; }
    bool peek(const char* t) const { const std::size_t k = std::strlen(t) + 1; return !bad && o <= n && k <= n - o && std::memcmp(d + o, t, k) == 0; }
    std::string version() { std::string s; while (need(1) && d[o]) { s += static_cast<char>(d[o++]); if (s.size() > 8) { bad = true; break; } } if (!bad) ++o; return s; }
};

std::vector<std::uint32_t> palette(R& r, std::uint32_t n) {       // B, G, R, (sem uso)
    std::vector<std::uint32_t> p;
    if (n > 256 || !r.need(static_cast<std::size_t>(n) * 4)) { r.bad = true; return p; }
    p.resize(256, 0xFF000000u);
    for (std::uint32_t i = 0; i < n; ++i, r.o += 4) p[i] = 0xFF000000u | (static_cast<std::uint32_t>(r.d[r.o + 2]) << 16) | (static_cast<std::uint32_t>(r.d[r.o + 1]) << 8) | r.d[r.o];
    return p;
}
bool zar(R& r, Zar& z) {
    if (!r.tag("<zar>")) return false;
    const std::string v = r.version();
    z.w = r.i32(); z.h = r.i32();
    if (z.w < 0 || z.h < 0 || z.w > 8192 || z.h > 8192) r.bad = true;
    const bool has = r.u8() != 0;
    if (has) { z.pal = palette(r, r.u32()); if (v != "3") z.def = r.u8(); }
    const std::uint32_t k = r.u32();
    if (!r.need(k)) return false;
    z.rle.assign(r.d + r.o, r.d + r.o + k); r.o += k;
    return !r.bad;
}
bool esh(R& r, Esh& e) {
    if (!r.tag("<esh>")) return false;
    r.version();
    const std::uint32_t n = r.u32();
    if (n > 4096) r.bad = true;
    for (std::uint32_t i = 0; i < n && !r.bad; ++i) {
        Prop p; p.key = r.str(); p.type = r.u32();
        const std::uint32_t k = r.u32();
        if (!r.need(k)) break;
        p.v.assign(r.d + r.o, r.d + r.o + k); r.o += k;
        e.props.push_back(std::move(p));
    }
    return !r.bad;
}
bool fail(std::string& err, const char* t) { err = t; return false; }

}  // namespace

std::string low(std::string s) {
    for (char& c : s) { if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32); else if (c == '\\') c = '/'; }
    return s;
}

bool inflate_zlib(const std::uint8_t* in, std::size_t n, Bytes& out, std::size_t expected, std::string& err) {
    if (n < 2 || (in[0] & 15) != 8 || ((in[0] << 8) | in[1]) % 31 != 0 || (in[1] & 32)) return fail(err, "cabecalho zlib invalido");
    return inflate_raw(in + 2, n - 2, out, expected, err);
}

// ------------------------------------------------------------------------------------------------ pasta do jogo
std::string Files::find_core(const std::string& any) {
    if (any.empty()) return "";
    std::error_code ec;
    auto good = [&](const fs::path& p) { std::error_code e; return fs::exists(p / "tiles_0.bos", e) && fs::exists(p / "entities_0.bos", e); };
    const fs::path b = u8p(any);
    if (good(b)) return p8(b);
    if (good(b / "core")) return p8(b / "core");
    if (good(b / "Fallout Tactics English" / "core")) return p8(b / "Fallout Tactics English" / "core");
    for (fs::directory_iterator it(b, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory(ec) && good(it->path() / "core")) return p8(it->path() / "core");
    return "";
}

bool Files::open(const std::string& any, std::string& err) {
    arcs_.clear(); index_.clear();
    core_ = find_core(any);
    if (core_.empty()) return fail(err, "a pasta nao tem o Fallout Tactics (core/tiles_0.bos e core/entities_0.bos)");
    std::error_code ec;
    std::vector<fs::path> bos;
    const fs::path base = u8p(core_);
    for (fs::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) if (low(p8(it->path().extension())) == ".bos") bos.push_back(it->path());
    std::sort(bos.begin(), bos.end());
    for (const fs::path& p : bos) {
        auto a = std::make_unique<BosArchive>();
        std::string e;
        if (!a->open(p8(p), e)) { err = p8(p.filename()) + ": " + e; continue; }           // um .bos ruim nao impede os outros
        const int k = static_cast<int>(arcs_.size());
        for (std::size_t i = 0; i < a->entries().size(); ++i) {
            const std::string& nm = a->entries()[i].name;
            if (!nm.empty() && nm.back() != '/') index_[low(nm)] = Where{k, i, {}};
        }
        arcs_.push_back(std::move(a));
    }
    // arquivos soltos (patch 1.27 e o que o jogador trocou): valem por cima dos .bos, como no jogo
    static const char* kDirs[] = {"campaigns", "entities", "gui", "locale", "missions", "sprites", "tiles", "sound", "music", "tables", "movie"};
    for (const char* d : kDirs)
        for (fs::recursive_directory_iterator it(base / d, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec)) index_[low(p8(fs::relative(it->path(), base, ec)))] = Where{-1, 0, p8(it->path())};
    return !arcs_.empty() || fail(err, "nenhum .bos abriu");
}

bool Files::read(const std::string& name, Bytes& out, std::string& err) const {
    const auto i = index_.find(low(name));
    if (i == index_.end()) { err = "nao existe: " + name; return false; }
    const Where& w = i->second;
    if (w.arc >= 0) { const BosArchive& a = *arcs_[static_cast<std::size_t>(w.arc)]; return a.read(a.entries()[w.entry], out, err); }
    std::error_code ec;
    const auto n = fs::file_size(u8p(w.path), ec);
#if defined(_WIN32)
    std::FILE* f = ec ? nullptr : _wfopen(u8p(w.path).c_str(), L"rb");
#else
    std::FILE* f = ec ? nullptr : std::fopen(w.path.c_str(), "rb");
#endif
    if (!f) { err = "nao abriu: " + w.path; return false; }
    out.resize(static_cast<std::size_t>(n));
    const bool ok = out.empty() || std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    if (!ok) err = "leitura curta: " + w.path;
    return ok;
}

std::vector<std::string> Files::list(const std::string& prefix, const std::string& ext) const {
    std::vector<std::string> v;
    const std::string p = low(prefix), e = low(ext);
    for (const auto& i : index_) if (i.first.rfind(p, 0) == 0 && i.first.size() >= e.size() && i.first.compare(i.first.size() - e.size(), e.size(), e) == 0) v.push_back(i.first);
    std::sort(v.begin(), v.end());
    return v;
}

// ------------------------------------------------------------------------------------------------ imagens
bool read_zar(const std::uint8_t* d, std::size_t n, std::size_t& o, Zar& z, std::string& err) {
    R r{d, n, o};
    if (!zar(r, z)) return fail(err, "imagem .zar quebrada");
    o = r.o;
    return true;
}

// RLE: byte = (quantidade << 2) | tipo. 0 = pula (transparente); 1 = cor; 2 = cor + alfa; 3 = so alfa (cor = def, usado nas sombras)
bool blend_zar(const Zar& z, const std::uint32_t* pal, std::uint8_t* rgba, int w, int h, int ox, int oy) {
    if (!pal) { if (z.pal.empty()) return false; pal = z.pal.data(); }
    const long long total = static_cast<long long>(z.w) * z.h;
    long long p = 0;
    std::size_t i = 0;
    const std::size_t n = z.rle.size();
    const std::uint8_t* s = z.rle.data();
    auto put = [&](std::uint32_t c, unsigned a) {
        const int x = static_cast<int>(p % z.w) + ox, y = static_cast<int>(p / z.w) + oy;
        ++p;
        if (x < 0 || y < 0 || x >= w || y >= h || !a) return;
        std::uint8_t* q = rgba + (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4;
        const unsigned r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255, da = q[3];
        if (a == 255 || !da) { q[0] = static_cast<std::uint8_t>(r); q[1] = static_cast<std::uint8_t>(g); q[2] = static_cast<std::uint8_t>(b); q[3] = static_cast<std::uint8_t>(a); return; }
        const unsigned oa = a + da * (255 - a) / 255;
        if (!oa) return;
        q[0] = static_cast<std::uint8_t>((r * a + q[0] * da * (255 - a) / 255) / oa);
        q[1] = static_cast<std::uint8_t>((g * a + q[1] * da * (255 - a) / 255) / oa);
        q[2] = static_cast<std::uint8_t>((b * a + q[2] * da * (255 - a) / 255) / oa);
        q[3] = static_cast<std::uint8_t>(oa);
    };
    while (i < n) {
        const unsigned c = s[i++], k = c >> 2;
        if (p + k > total) return false;
        switch (c & 3) {
            case 0: p += k; break;
            case 1: if (i + k > n) return false; for (unsigned j = 0; j < k; ++j) put(pal[s[i++]], 255); break;
            case 2: if (i + 2u * k > n) return false; for (unsigned j = 0; j < k; ++j, i += 2) put(pal[s[i]], s[i + 1]); break;
            default: if (i + k > n) return false; for (unsigned j = 0; j < k; ++j) put(pal[z.def], s[i++]); break;
        }
    }
    return p == total;
}

bool read_tile(const Bytes& d, Tile& t, std::string& err) {
    R r{d.data(), d.size(), 0};
    if (!r.tag("<tile>")) return fail(err, "nao e um .til");
    r.version();
    t.bx = r.u8(); t.by = r.u8(); t.bz = r.u8();
    t.ox = r.i32(); t.oy = r.i32(); t.w = r.i32(); t.h = r.i32();
    t.type = r.u8(); t.material = r.u8(); t.flags = 0;
    // entre o material e <tiledata> vao 1 a 4 bytes conforme a versao (6..10); os sinalizadores so existem a partir da 9
    std::size_t q = r.o;
    while (q + 11 <= d.size() && std::memcmp(d.data() + q, "<tiledata>", 11) != 0 && q < r.o + 8) ++q;
    if (q + 11 > d.size() || std::memcmp(d.data() + q, "<tiledata>", 11) != 0) return fail(err, ".til sem <tiledata>");
    if (d[7] == '9' || (d[7] == '1' && d[8] == '0')) t.flags = d[r.o];
    r.o = q; r.tag("<tiledata>"); r.version();
    t.frames = r.i32();
    if (t.frames < 1 || t.frames > 256) return fail(err, ".til com quantidade de quadros invalida");
    for (int i = 0; i < t.frames; ++i) { Zar z; if (!r.peek("<zar>")) break; if (!zar(r, z)) return fail(err, ".til com imagem quebrada"); t.images.push_back(std::move(z)); }
    if (t.images.empty()) return fail(err, ".til sem imagem");
    t.frames = static_cast<int>(t.images.size());
    return !r.bad || fail(err, ".til truncado");
}

// ------------------------------------------------------------------------------------------------ sprites
bool Sprite::parse(Bytes&& d, std::string& err) {
    d_ = std::move(d); seqs.clear(); anims.clear(); by_name_.clear(); data_.clear();
    R r{d_.data(), d_.size(), 0};
    if (!r.tag("<sprite>")) return fail(err, "nao e um .spr");
    r.version();
    bx = r.u8(); by = r.u8(); bz = r.u8(); ox = r.i32(); oy = r.i32(); r.skip(3);
    const std::uint32_t ns = r.u32();
    if (ns > 4096) return fail(err, ".spr com sequencias demais");
    for (std::uint32_t i = 0; i < ns && !r.bad; ++i) {
        Seq s; const std::uint32_t k = r.u32();
        if (k > 4096 || !r.need(static_cast<std::size_t>(k) * 6)) { r.bad = true; break; }
        for (std::uint32_t j = 0; j < k; ++j) s.frames.push_back(static_cast<std::int16_t>(r.u16()));
        for (std::uint32_t j = 0; j < k; ++j) s.move.push_back(r.f32());
        s.name = r.str(); s.anim = r.u16();
        by_name_.emplace(low(s.name), static_cast<int>(seqs.size()));
        seqs.push_back(std::move(s));
    }
    const std::uint32_t na = r.u32();
    if (na > 4096) return fail(err, ".spr com animacoes demais");
    for (std::uint32_t i = 0; i < na && !r.bad; ++i) {
        Anim a; if (!r.tag("<spranim>")) break;
        r.version(); a.pos = r.u32(); a.name = r.str(); a.frames = r.i32(); a.dirs = r.i32();
        if (a.frames < 0 || a.dirs < 0 || a.frames > 1024 || a.dirs > 64 || !r.need(static_cast<std::size_t>(a.frames) * static_cast<std::size_t>(a.dirs) * 16)) { r.bad = true; break; }
        a.rects.resize(static_cast<std::size_t>(a.frames) * static_cast<std::size_t>(a.dirs));
        for (FrameRect& q : a.rects) { q.x0 = r.i32(); q.y0 = r.i32(); q.x1 = r.i32(); q.y1 = r.i32(); }
        anims.push_back(std::move(a));
    }
    base_ = r.o;
    return !r.bad || fail(err, ".spr truncado");
}
const Seq* Sprite::seq(const std::string& n) const { const auto i = by_name_.find(low(n)); return i == by_name_.end() ? nullptr : &seqs[static_cast<std::size_t>(i->second)]; }

const AnimData* Sprite::open_anim(int a, std::string& err) {
    if (a < 0 || a >= static_cast<int>(anims.size())) { err = "animacao fora da lista"; return nullptr; }
    const auto it = data_.find(a);
    if (it != data_.end()) return it->second.get();
    auto& slot = data_[a];                                                    // falhou uma vez = fica nullptr (nao tenta todo quadro)
    const Anim& an = anims[static_cast<std::size_t>(a)];
    R r{d_.data(), d_.size(), an.pos};
    if (!r.peek("<spranim_img>")) r.o = an.pos + base_;
    if (!r.tag("<spranim_img>")) { err = "imagens da animacao nao encontradas"; return nullptr; }
    const std::string kind = r.version();
    Bytes un;
    R q = r;
    if (kind == "2") {                                                        // 1 = cru, 2 = zlib
        const std::uint32_t size = r.u32();
        if (r.bad || size > (256u << 20) || !inflate_zlib(d_.data() + r.o, d_.size() - r.o, un, size, err)) { if (err.empty()) err = "zlib da animacao"; return nullptr; }
        q = R{un.data(), un.size(), 0};
    }
    auto o = std::make_unique<AnimData>();
    for (auto& p : o->pal) p = palette(q, q.u32());
    o->img.resize(4u * static_cast<std::size_t>(an.frames) * static_cast<std::size_t>(an.dirs));
    for (AnimData::Layer& L : o->img) {
        L.has = q.u8() != 0;
        if (!L.has) continue;
        L.x = q.i32(); L.y = q.i32();
        if (!zar(q, L.z)) break;
    }
    if (q.bad) { err = "imagens da animacao truncadas"; return nullptr; }
    // v24: ha DUAS ordens nos arquivos: [camada][direcao][quadro] (personagens, bichos, veiculos) e [quadro][direcao][camada] (itens, portas,
    // efeitos). O arquivo nao diz qual; o retangulo de cada quadro diz: a ordem certa e a que preenche os retangulos (medido em 144 .spr).
    const std::size_t F = static_cast<std::size_t>(an.frames), D = static_cast<std::size_t>(an.dirs);
    if (F * D > 1 && an.rects.size() >= F * D) {
        int score[2] = {0, 0};
        for (std::size_t f = 0; f < F; f += std::max<std::size_t>(1, F / 4)) for (std::size_t k = 0; k < D; ++k) for (int m = 0; m < 2; ++m) {
            int w = 0, h = 0;
            for (std::size_t L = 0; L < 4; ++L) { const AnimData::Layer& i = o->img[m ? (f * D + k) * 4 + L : (L * D + k) * F + f]; if (i.has) { w = std::max(w, i.x + i.z.w); h = std::max(h, i.y + i.z.h); } }
            const FrameRect& t = an.rects[f * D + k]; score[m] += w == t.x1 - t.x0 && h == t.y1 - t.y0;
        }
        if (score[1] > score[0]) {
            std::vector<AnimData::Layer> v(o->img.size());
            for (std::size_t f = 0; f < F; ++f) for (std::size_t k = 0; k < D; ++k) for (std::size_t L = 0; L < 4; ++L) v[(L * D + k) * F + f] = std::move(o->img[(f * D + k) * 4 + L]);
            o->img = std::move(v);
        }
    }
    slot = std::move(o);
    return slot.get();
}

// ------------------------------------------------------------------------------------------------ entidades
bool Esh::parse(const std::uint8_t* d, std::size_t n, std::size_t& o, std::string& err) {
    R r{d, n, o};
    props.clear();
    if (!esh(r, *this)) return fail(err, "<esh> quebrado");
    o = r.o;
    return true;
}
const Prop* Esh::find(const char* k) const { for (const Prop& p : props) if (p.key == k) return &p; return nullptr; }
std::string Esh::str(const char* k, const std::string& def) const {
    const Prop* p = find(k);
    if (!p || p->v.size() < 4) return def;
    R r{p->v.data(), p->v.size(), 0};
    const std::string s = r.str();
    return r.bad ? def : s;
}
float Esh::real(const char* k, float def) const {
    const Prop* p = find(k);
    if (!p) return def;
    R r{p->v.data(), p->v.size(), 0};
    if (p->type == 1) return r.u8() ? 1.f : 0.f;
    if (p->type == 2) { const float f = r.f32(); return r.bad || !(f == f) ? def : f; }
    if (p->type == 3) { const int i = r.i32(); return r.bad ? def : static_cast<float>(i); }
    return def;
}
int Esh::num(const char* k, int def) const { return static_cast<int>(real(k, static_cast<float>(def))); }
bool Esh::pos(const char* k, float out[3]) const {
    const Prop* p = find(k);
    if (!p || p->v.size() < 48) return false;
    R r{p->v.data(), p->v.size(), 36};
    for (int i = 0; i < 3; ++i) out[i] = r.f32();
    return true;
}
bool Esh::frame(const char* k, float out[12]) const { const Prop* p = find(k); if (!p || p->v.size() < 48) return false; R r{p->v.data(), p->v.size(), 0}; for (int i = 0; i < 12; ++i) out[i] = r.f32(); return true; }
int Esh::handle(const char* k) const { const Prop* p = find(k); if (!p || p->v.size() < 4) return 0; return p->v[0] | (p->v[1] << 8); }
bool Esh::sub(const char* k, Esh& out) const { const Prop* p = find(k); std::string e; std::size_t o = 4; return p && p->v.size() > 8 && out.parse(p->v.data(), p->v.size(), o, e); }
bool Esh::color(const char* k, float out[5]) const { const Prop* p = find(k); if (!p || p->v.size() < 20) return false; R r{p->v.data(), p->v.size(), 0}; for (int i = 0; i < 5; ++i) out[i] = r.f32(); return true; }

bool read_entity_file(const Bytes& d, Entity& e, std::string& err) {
    R r{d.data(), d.size(), 0};
    if (r.tag("<character>")) { r.version(); if (r.need(1) && r.d[r.o] == 0) ++r.o; } else r.bad = false;                          // .chr (personagem exportado e os do multijogador): o mesmo .ent com um cabecalho na frente
    if (!r.tag("<entity>")) return fail(err, "nao e um .ent");
    r.version(); e.type = r.str();
    if (!esh(r, e.p)) return fail(err, ".ent quebrado");
    return true;
}

// ------------------------------------------------------------------------------------------------ missao
bool read_mission(const Bytes& f, Mission& m, std::string& err) {
    R h{f.data(), f.size(), 0};
    if (!h.tag("<world>")) return fail(err, "nao e um .mis");
    m.version = h.version();
    h.u32(); const std::uint32_t size = h.u32();
    if (h.bad || size > (512u << 20)) return fail(err, ".mis com tamanho invalido");
    Bytes d;
    if (!inflate_zlib(f.data() + h.o, f.size() - h.o, d, size, err)) return false;
    auto seek = [&](const char* tag, std::size_t from) -> std::size_t {
        const std::size_t k = std::strlen(tag) + 1;
        const auto it = std::search(d.begin() + static_cast<std::ptrdiff_t>(from), d.end(), tag, tag + k);
        return it == d.end() ? std::string::npos : static_cast<std::size_t>(it - d.begin());
    };
    const std::size_t mm = seek("<mapManager>", 0);
    if (mm == std::string::npos) return fail(err, ".mis sem <mapManager>");
    R r{d.data(), d.size(), mm};
    r.tag("<mapManager>"); r.version();
    for (float& x : m.light) x = r.f32();
    for (int& x : m.lo) x = r.i32();
    for (int& x : m.hi) x = r.i32();
    const std::uint32_t nt = r.u32();
    if (nt > 65535) return fail(err, ".mis com ladrilhos demais");
    m.tiles.clear(); for (std::uint32_t i = 0; i < nt && !r.bad; ++i) m.tiles.push_back(r.str());
    std::size_t reg = r.bad ? std::string::npos : seek("<region>", r.o);
    if (reg == std::string::npos) return fail(err, ".mis sem <region>");
    r.o = reg; m.inst.clear();
    while (r.peek("<region>")) {
        r.tag("<region>"); r.version();
        const std::uint32_t c = r.u32();
        if (!r.need(static_cast<std::size_t>(c) * 56)) return fail(err, "<region> truncada");
        for (std::uint32_t i = 0; i < c; ++i) {
            TileInst t; t.tile = r.u16(); t.flags = r.u8(); t.kind = r.u8();
            t.x0 = r.i32(); t.y0 = r.i32(); t.z0 = r.i32(); t.x1 = r.i32(); t.y1 = r.i32(); t.z1 = r.i32();
            r.skip(16); r.u16(); t.group = r.u16(); r.skip(8);
            if (t.tile && t.tile < m.tiles.size()) m.inst.push_back(t);
        }
    }
    const std::size_t ef = seek("<entity_file>", r.o);
    m.ents.clear(); m.by_slot.clear();
    if (ef == std::string::npos) return true;                               // mapa sem entidades: vale
    r.o = ef; r.tag("<entity_file>"); r.version();
    const std::uint32_t nk = r.u32();
    if (nk > 512) return fail(err, "<entity_file> com tipos demais");
    std::vector<std::string> kinds; for (std::uint32_t i = 0; i < nk; ++i) kinds.push_back(r.str());
    r.u16(); const int count = r.u16(); r.u16();                            // capacidade, usadas, primeira livre
    int slot = 0;
    while (static_cast<int>(m.ents.size()) < count && !r.bad) {             // por vaga: proxima livre, numero de serie, tipo (0xFFFF = vazia)
        ++slot; r.u16(); const int serial = r.u16(); const int kind = r.u16();
        if (kind == 0xFFFF) continue;
        Entity e; e.slot = slot; e.serial = serial;
        if (kind >= static_cast<int>(kinds.size()) || !esh(r, e.p)) { err = "entidade " + std::to_string(slot) + " quebrada"; return false; }
        e.type = kinds[static_cast<std::size_t>(kind)];
        m.by_slot[slot] = static_cast<int>(m.ents.size());
        m.ents.push_back(std::move(e));
    }
    return !r.bad || fail(err, "<entity_file> truncado");
}

void read_locale(const Bytes& d, std::unordered_map<std::string, std::string>& out) {
    std::size_t i = 0; const std::size_t n = d.size();
    while (i < n) {
        std::size_t e = i; while (e < n && d[e] != '\n') ++e;
        std::string l(reinterpret_cast<const char*>(d.data() + i), e - i);
        const std::size_t c = l.find("//"), q = l.find('='), b = l.find('{');
        if (q != std::string::npos && b != std::string::npos && q < b && (c == std::string::npos || c > q)) {
            std::string k = l.substr(0, q);
            while (!k.empty() && static_cast<unsigned char>(k.back()) <= 32) k.pop_back();
            while (!k.empty() && static_cast<unsigned char>(k.front()) <= 32) k.erase(0, 1);
            std::size_t z = i + b + 1; std::string v;                       // o texto pode ter varias linhas
            while (z < n && d[z] != '}') { if (d[z] != '\r') v += d[z] == '\n' || d[z] == '\t' ? ' ' : static_cast<char>(d[z]); ++z; }
            if (!k.empty()) out[low(k)] = v;
            while (z < n && d[z] != '\n') ++z;
            e = z;
        }
        i = e + 1;
    }
}

}  // namespace ft
