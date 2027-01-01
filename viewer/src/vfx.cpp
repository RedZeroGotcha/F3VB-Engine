// v22.3: leitor .veg e simulacao de particulas/sprites. Ver vfx.h (formato, creditos ao open-vanburen - MIT).
#include "vfx.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace f3v {

namespace {
const std::string kEmpty;
std::size_t u16at(const std::uint8_t* d, std::size_t o) { return static_cast<std::size_t>(d[o] | (d[o + 1] << 8)); }
bool read_prop(const std::uint8_t* d, std::size_t n, std::size_t& p, std::string& name, std::vector<std::uint8_t>& val) {
    if (p + 2 > n) return false;
    const std::size_t nl = u16at(d, p);
    std::size_t q = p + 2;
    if (nl == 0 || nl > 80 || q + nl + 2 > n) return false;
    name.assign(reinterpret_cast<const char*>(d + q), nl);
    q += nl;
    const std::size_t tl = u16at(d, q);
    q += 2;
    if (tl == 0 || tl > 80 || q + tl + 8 > n) return false;
    q += tl;
    std::int32_t m;
    std::uint32_t sz;
    std::memcpy(&m, d + q, 4);
    std::memcpy(&sz, d + q + 4, 4);
    q += 8;
    if (m != -1 || q + sz > n) return false;
    val.assign(d + q, d + q + sz);
    p = q + sz;
    return true;
}
std::string str_of(const std::vector<std::uint8_t>& v) {
    if (v.size() < 2) return std::string();
    const std::size_t l = u16at(v.data(), 0);
    return 2 + l <= v.size() ? std::string(reinterpret_cast<const char*>(v.data() + 2), l) : std::string();
}
float lerp(float a, float b, float t) { return a + (b - a) * t; }
// forma de onda de um tempo normalizado (open-vanburen: LINEAR = x, SINE = 0,5 - 0,5 cos(2 pi x), SAW = fracao, SQUARE = liga/desliga)
float wave(const std::string& w, float x) {
    if (w == "VFXWAVE_SINE") return 0.5f - 0.5f * std::cos(x * 6.2831853f);
    if (w == "VFXWAVE_SAW") return x - std::floor(x);
    if (w == "VFXWAVE_SQUARE") return (x - std::floor(x)) < 0.5f ? 0.f : 1.f;
    return std::max(0.f, std::min(1.f, x));
}
int phase_of(const std::string& s) { return s == "RP_BLEND_ADD" ? VFX_ADD : s == "RP_OPAQUE" ? VFX_OPAQUE : s == "RP_BLEND_REVSUBTRACT" ? VFX_REVSUB : VFX_BLEND; }
std::string lower(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
}  // namespace

float VfxEffect::f(const std::string& k, float def) const {
    const auto it = props.find(k);
    if (it == props.end() || it->second.size() != 4) return def;
    float v;
    std::memcpy(&v, it->second.data(), 4);
    return std::isfinite(v) ? v : def;
}
int VfxEffect::i(const std::string& k, int def) const {
    const auto it = props.find(k);
    if (it == props.end()) return def;
    const auto& v = it->second;
    if (v.size() == 4) { std::int32_t x; std::memcpy(&x, v.data(), 4); return x; }
    if (v.size() == 1) return v[0];
    return def;
}
bool VfxEffect::b(const std::string& k, bool def) const { const auto it = props.find(k); return it == props.end() || it->second.empty() ? def : it->second[0] != 0; }
std::string VfxEffect::s(const std::string& k) const { const auto it = props.find(k); return it == props.end() ? kEmpty : str_of(it->second); }
std::array<float, 3> VfxEffect::v3(const std::string& k) const {
    std::array<float, 3> o = {0, 0, 0};
    const auto it = props.find(k);
    if (it != props.end() && it->second.size() >= 12) std::memcpy(o.data(), it->second.data(), 12);
    for (float& x : o) if (!std::isfinite(x)) x = 0;
    return o;
}
std::array<float, 3> VfxEffect::rgb(const std::string& k) const {
    std::array<float, 3> o = {1, 1, 1};
    const auto it = props.find(k);
    // bytes R G B (o Color1 "f1c630" do fogo e amarelo-alaranjado lido assim; igual ao open-vanburen)
    if (it != props.end() && it->second.size() >= 3) for (int c = 0; c < 3; ++c) o[static_cast<std::size_t>(c)] = it->second[static_cast<std::size_t>(c)] / 255.f;
    return o;
}
std::array<float, 4> VfxEffect::uv(const std::string& k) const {
    std::array<float, 4> o = {0, 0, 1, 1};
    const auto it = props.find(k);
    if (it != props.end() && it->second.size() >= 16) std::memcpy(o.data(), it->second.data(), 16);
    return o;
}
std::string VfxEffect::res(const std::string& k) const {
    const auto it = props.find(k);
    if (it == props.end()) return kEmpty;
    const auto& v = it->second;
    if (v.size() < 4) return kEmpty;
    const std::size_t l1 = u16at(v.data(), 0);
    if (2 + l1 + 2 > v.size()) return kEmpty;
    const std::size_t l2 = u16at(v.data(), 2 + l1);
    if (4 + l1 + l2 > v.size()) return kEmpty;
    return std::string(reinterpret_cast<const char*>(v.data() + 4 + l1), l2);
}

bool parse_veg(const std::uint8_t* d, std::size_t n, VfxFile& f, std::string& err) {
    f = VfxFile();
    if (n < 0x18 || std::memcmp(d, "VEG V1.1", 8) != 0) { err = "nao e VEG V1.1"; return false; }
    std::uint32_t cnt;
    std::memcpy(&cnt, d + 8, 4);
    if (cnt > 256) { err = "numero de efeitos absurdo"; return false; }
    std::size_t p = 0x18;
    std::string nm;
    std::vector<std::uint8_t> val;
    for (std::uint32_t e = 0; e < cnt; ++e) {
        if (p + 20 > n || std::memcmp(d + p, "VFX V1.0", 8) != 0) { err = "bloco de efeito esperado"; return false; }
        std::uint32_t k;
        std::memcpy(&k, d + p + 16, 4);
        p += 20;
        VfxEffect fx;
        for (std::uint32_t j = 0; j < k; ++j) {
            if (!read_prop(d, n, p, nm, val)) { err = "propriedade ruim"; return false; }
            fx.props[nm] = val;
        }
        std::string et = fx.s("EffectType");
        const std::string pre = "VFXEFFECTTYPE_";
        if (et.rfind(pre, 0) == 0) et = et.substr(pre.size());
        fx.type = lower(et);
        f.effects.push_back(std::move(fx));
    }
    std::uint32_t m = 0;
    if (p + 4 <= n) { std::memcpy(&m, d + p, 4); p += 4; }
    for (std::uint32_t j = 0; j < m && j < 64; ++j) {
        if (!read_prop(d, n, p, nm, val)) break;
        float v = 0;
        if (val.size() == 4) std::memcpy(&v, val.data(), 4);
        if (nm == "Loop") f.loop = !val.empty() && val[0];
        else if (nm == "MinStartTime") f.min_start = v;
        else if (nm == "MaxStartTime") f.max_start = v;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------

float VfxSystem::rnd() const { seed_ = seed_ * 1664525u + 1013904223u; return static_cast<float>((seed_ >> 8) & 0xFFFF) / 65535.f; }

const VfxFile* VfxSystem::file(const std::string& name_in) {
    std::string key = lower(name_in);
    const std::size_t dot = key.rfind('.');
    if (dot != std::string::npos) key = key.substr(0, dot);
    const auto it = files_.find(key);
    if (it != files_.end()) return it->second.get();
    std::unique_ptr<VfxFile> f;
    std::vector<std::uint8_t> bytes;
    if (loader_ && loader_(key, bytes)) {
        f.reset(new VfxFile());
        std::string err;
        if (!parse_veg(bytes.data(), bytes.size(), *f, err)) { last_error = key + ": " + err; f.reset(); }
        else f->name = key;
    } else last_error = key + ": nao existe na demo";
    return (files_[key] = std::move(f)).get();
}

int VfxSystem::start(const std::string& name, float x, float y, float z, float yaw, bool ambient, const std::string& tag) {
    const VfxFile* f = file(name);
    if (!f || f->effects.empty()) return 0;
    Group g;
    g.id = ++next_;
    g.f = f;
    g.pos = V3{x, y, z};
    g.yaw = yaw;
    g.ambient = ambient;
    g.tag = lower(tag);
    for (const VfxEffect& e : f->effects) { Inst in; in.e = &e; g.inst.push_back(std::move(in)); }
    groups_.push_back(std::move(g));
    return next_;
}
int VfxSystem::set_active(const std::string& tag, bool on) {
    int n = 0;
    const std::string t = lower(tag);
    for (Group& g : groups_) if (g.tag == t) { g.off = !on; ++n; }
    return n;
}
int VfxSystem::find(const std::string& tag) const {
    const std::string t = lower(tag);
    for (const Group& g : groups_) if (g.tag == t && !g.stopped) return g.id;
    return 0;
}
std::string VfxSystem::tag_of(int id) const { for (const Group& g : groups_) if (g.id == id) return g.tag; return std::string(); }
std::string VfxSystem::tags_with(const std::string& needle) const {
    std::string o;
    for (const Group& g : groups_) if (!g.stopped && !g.off && g.tag.find(needle) != std::string::npos) o += (o.empty() ? "" : ",") + g.tag;
    return o;
}
void VfxSystem::stop(int id) { for (Group& g : groups_) if (g.id == id) g.stopped = true; }
bool VfxSystem::has_effect_type(const std::string& name, const std::string& type) {
    const VfxFile* f = file(name);
    if (!f) return false;
    for (const VfxEffect& e : f->effects) if (e.type == type) return true;
    return false;
}
void VfxSystem::clear() { for (Group& g : groups_) stop_sounds(g); groups_.clear(); }
std::size_t VfxSystem::particles() const { std::size_t n = 0; for (const Group& g : groups_) for (const Inst& i : g.inst) n += i.ps.size(); return n; }

VfxSystem::V3 VfxSystem::rot(const Group& g, V3 v) const {
    if (g.has_basis) { const float* b = g.basis; return V3{b[0] * v.x + b[3] * v.y + b[6] * v.z, b[1] * v.x + b[4] * v.y + b[7] * v.z, b[2] * v.x + b[5] * v.y + b[8] * v.z}; }
    const float c = std::cos(g.yaw), s = std::sin(g.yaw);
    return V3{c * v.x + s * v.z, v.y, -s * v.x + c * v.z};
}
void VfxSystem::move(int id, float x, float y, float z, float yaw, const float* basis) {
    for (Group& g : groups_) if (g.id == id) {
        g.pos = V3{x, y, z}; g.yaw = yaw; g.has_basis = basis != nullptr;
        if (basis) std::memcpy(g.basis, basis, sizeof g.basis);
    }
}
// ponto do efeito: Offset no osso (SnapBone) se o jogo souber dele, senao no grupo
VfxSystem::V3 VfxSystem::point(const Group& g, const VfxEffect& e, const char* bone_key, const char* off_key) const {
    const auto off = e.v3(off_key);
    const std::string bone = e.s(bone_key);
    float bp[3], bb[9];
    if (!bone.empty() && bones_ && bones_(g.tag, bone, bp, bb)) {
        const V3 o{off[0] * kU, off[1] * kU, off[2] * kU};
        return V3{bp[0] + bb[0] * o.x + bb[3] * o.y + bb[6] * o.z, bp[1] + bb[1] * o.x + bb[4] * o.y + bb[7] * o.z, bp[2] + bb[2] * o.x + bb[5] * o.y + bb[8] * o.z};
    }
    const V3 o = rot(g, V3{off[0] * kU, off[1] * kU, off[2] * kU});
    return V3{g.pos.x + o.x, g.pos.y + o.y, g.pos.z + o.z};
}
VfxSystem::V3 VfxSystem::anchor(const Group& g, const VfxEffect& e) const {
    const auto off = e.v3("Offset");
    const V3 o = rot(g, V3{off[0] * kU, off[1] * kU, off[2] * kU});
    return V3{g.pos.x + o.x, g.pos.y + o.y, g.pos.z + o.z};
}

void VfxSystem::update(float dt, float cx, float cz, float far) {
    if (dt <= 0) return;
    dt = std::min(dt, 0.1f); cx_ = cx; cz_ = cz; if (float gy; ground_ && ground_(cx, cz, 1e6f, gy)) cy_ = gy; wind_next_ = V3{};
    for (Group& g : groups_) {
        const float dx = g.pos.x - cx, dz = g.pos.z - cz;
        g.active = !g.ambient || dx * dx + dz * dz < far * far;
        if (g.active) update_group(g, dt);
    }
    groups_.erase(std::remove_if(groups_.begin(), groups_.end(), [](const Group& g) { return g.dead; }), groups_.end()); wind_ = wind_next_;
}

void VfxSystem::update_group(Group& g, float dt) {
    g.t += dt;
    bool any = false;
    for (Inst& in : g.inst) {
        const VfxEffect& e = *in.e;
        const float dur = e.f("Duration", 0.f), start = e.f("Delay", 0.f);
        const bool within = g.t >= start && (dur < 0.f || g.t < start + dur) && !g.stopped && !g.off;
        if (within || g.off) any = true;
        if (!within && g.t < start && !g.stopped) any = true;
        if (e.type == "particlesystem") { update_particles(g, in, g.t - start, within, dt); if (!in.ps.empty()) any = true; }
        else if (e.type == "lightning") update_lightning(g, in, within, dt);
        else if (e.type == "sound") update_sound(g, in, within);
        else if (e.type == "rain" || e.type == "snow") { update_weather(g, in, within, dt); if (!in.ps.empty()) any = true; }      // v24.3
        else if (e.type == "wind") update_wind(g, in, within, dt);
        else if (e.type == "trail") {
            const float life = std::max(0.02f, e.f("SegmentLifetime", 0.2f)); if (within) { Slash s{point(g, e, "SnapBone", "Offset"), point(g, e, "EndPointSnapBone", "EndPointOffset"), g.t}; float bp[3], bb[9]; if (e.s("SnapBone").empty() && bones_ && bones_(g.tag, "#weapon", bp, bb)) { const auto w = [&](const char* k) { const auto o = e.v3(k); return V3{bp[0] + (bb[0] * o[0] + bb[3] * o[1] + bb[6] * o[2]) * kU, bp[1] + (bb[1] * o[0] + bb[4] * o[1] + bb[7] * o[2]) * kU, bp[2] + (bb[2] * o[0] + bb[5] * o[1] + bb[8] * o[2]) * kU}; }; s.a = w("Offset"); s.b = w("EndPointOffset"); } in.sl.push_back(s); }
            while (!in.sl.empty() && (g.t - in.sl.front().t > life || in.sl.size() > 64)) in.sl.erase(in.sl.begin()); if (!in.sl.empty()) any = true;
        }
    }
    if (!any) {
        if (g.f->loop && !g.stopped) { g.t = 0; for (Inst& in : g.inst) { in.ps.clear(); in.acc = 0; in.sound_fired = false; } }
        else { g.dead = true; stop_sounds(g); }
    }
}

// v24.3: chuva (RAIN) e neve (SNOW): um campo de gotas em volta do foco da camera. EmitterSize = lado do quadrado, EmitterYOffset acima e
// GroundYOffset abaixo do foco, tudo do arquivo; o teto Max* e a taxa *PerSecond tambem. HIPOTESE: a gota nao atravessa o chao do mapa.
void VfxSystem::update_weather(Group& g, Inst& in, bool within, float dt) {
    const VfxEffect& e = *in.e; const bool snow = e.type == "snow"; const float half = e.f("EmitterSize", 6.f) * kU * 0.5f, y0 = cy_ + e.f("GroundYOffset", -2.f) * kU, y1 = cy_ + e.f("EmitterYOffset", 2.f) * kU;
    const std::size_t lim = static_cast<std::size_t>(std::clamp(e.i(snow ? "MaxSnowFlakes" : "MaxRainDrops", 750), 0, 4000)); const auto v0 = e.v3("MinVelocity"), v1 = e.v3("MaxVelocity"); (void)g;
    const auto rr = [&](const char* a, const char* b, float d) { return lerp(e.f(a, d), e.f(b, d), rnd()); };
    if (within) { in.acc += e.f(snow ? "SnowFlakesPerSecond" : "RainDropsPerSecond", 500.f) * dt; const float vy = std::max(0.5f, std::fabs(v0[1] + v1[1]) * 0.5f * kU), fill = (y1 - y0) / vy; if (in.ps.empty() && in.acc > 0) in.acc += e.f(snow ? "SnowFlakesPerSecond" : "RainDropsPerSecond", 500.f) * std::min(fill, 20.f);      // ja comeca caindo no ceu todo
        const bool first = in.ps.empty(); while (in.acc >= 1.f) { in.acc -= 1.f; if (in.ps.size() >= lim) { in.acc = 0; break; } Particle p; p.p = V3{cx_ + (rnd() * 2 - 1) * half, first ? lerp(y0, y1, rnd()) : y1, cz_ + (rnd() * 2 - 1) * half}; p.v = V3{lerp(v0[0], v1[0], rnd()) * kU, lerp(v0[1], v1[1], rnd()) * kU, lerp(v0[2], v1[2], rnd()) * kU}; p.life = 60;
            if (snow) { p.size = std::max(0.26f, rr("MinSize", "MaxSize", 0.002f) * kU * 18.f); p.alpha = lerp(static_cast<float>(e.i("MinAlpha", 32)), static_cast<float>(e.i("MaxAlpha", 128)), rnd()); p.spin = rr("MinXSinFrequency", "MaxXSinFrequency", 0.1f) * 6.2831853f; p.rot = rr("MinXSinPhase", "MaxXSinPhase", 0); p.trail_acc = rr("MinXSinAmplitude", "MaxXSinAmplitude", 0.1f) * kU; }
            else { p.size = std::max(1.6f, std::fabs(p.v.y) * rr("MinLength", "MaxLength", 0.01f) * 5.f); p.alpha = lerp(static_cast<float>(e.i("MinBeginAlpha", 125)), static_cast<float>(e.i("MaxBeginAlpha", 255)), rnd()); } in.ps.push_back(std::move(p)); } }
    const float ws = e.b("AffectedByWind", true) ? e.f("WindScale", 1.f) : 0.f;
    for (std::size_t i = 0; i < in.ps.size();) { Particle& p = in.ps[i]; p.age += dt; const float w = snow ? std::cos(p.age * p.spin + p.rot) * p.trail_acc * p.spin : 0.f; p.p.x += (p.v.x + wind_.x * ws + w) * dt; p.p.y += p.v.y * dt; p.p.z += (p.v.z + wind_.z * ws + w * 0.7f) * dt;
        if (p.p.x < cx_ - half) p.p.x += 2 * half; else if (p.p.x > cx_ + half) p.p.x -= 2 * half; if (p.p.z < cz_ - half) p.p.z += 2 * half; else if (p.p.z > cz_ + half) p.p.z -= 2 * half;      // o campo anda com a camera
        float gy; if (p.p.y < y0 || std::fabs(p.p.x - cx_) > 2 * half || (((i + static_cast<std::size_t>(p.age * 60.f)) & 3u) == 0 && ground_ && ground_(p.p.x, p.p.z, p.p.y + 3.f, gy) && p.p.y < gy)) { in.ps[i] = std::move(in.ps.back()); in.ps.pop_back(); continue; } ++i; }
}
// v24.3: vento (WIND): direcao x velocidade, com rajadas (GUST: atraso, subida, duracao e descida sorteados entre Min e Max)
void VfxSystem::update_wind(Group&, Inst& in, bool within, float dt) {
    if (!within) return; const VfxEffect& e = *in.e; const auto d = e.v3("Direction"); const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (l < 1e-4f) return; float v = e.f("Velocity", 1.f);
    if (e.f("MaxGustVelocity", 0.f) > 0.f) { in.gust_t += dt; if (in.gust_t > in.gust_len) { in.gust_t = -lerp(e.f("MinGustDelay", 2.f), e.f("MaxGustDelay", 5.f), rnd()); in.gust_len = lerp(e.f("MinGustDuration", 0.5f), e.f("MaxGustDuration", 3.f), rnd()); in.gust = lerp(e.f("MinGustVelocity", 0.f), e.f("MaxGustVelocity", 0.f), rnd()); }
        if (in.gust_t > 0) { const float at = std::max(0.01f, e.f("MaxGustAttack", 0.2f)), dc = std::max(0.01f, e.f("MaxGustDecay", 0.5f)); v += in.gust * std::clamp(std::min(in.gust_t / at, (in.gust_len - in.gust_t) / dc), 0.f, 1.f); } }
    wind_next_.x += d[0] / l * v; wind_next_.y += d[1] / l * v; wind_next_.z += d[2] / l * v;
}
// v24.3: COLLISION do mesmo arquivo: REPEL afasta e ATTRACT puxa as particulas (PerformCollision) dentro da esfera ou da caixa.
// HIPOTESE: Power = aceleracao em unidades do arquivo por s2, x 0,3, caindo ate a borda; caixa (o chao das explosoes) empurra para cima.
void VfxSystem::push_apart(const Group& g, Particle& p, float dt) const {
    for (const Inst& in : g.inst) { const VfxEffect& e = *in.e; if (e.type != "collision") continue; const float dur = e.f("Duration", -1.f), st = e.f("Delay", 0.f); if (g.t < st || (dur >= 0.f && g.t > st + dur)) continue; const V3 c = point(g, e, "SnapBone", "Offset"); const float k = e.f("Power", 10.f) * kU * 0.3f * dt * (e.s("CollisionType") == "VFXCOLLISIONTYPE_ATTRACT" ? -1.f : 1.f); V3 d{p.p.x - c.x, p.p.y - c.y, p.p.z - c.z};
        if (e.s("CollisionShape") == "VFXCOLLISIONSHAPE_BOX") { const auto q = e.v3("Dimensions"); if (std::fabs(d.x) < q[0] * kU && std::fabs(d.y) < q[1] * kU && std::fabs(d.z) < q[2] * kU) p.v.y += k; continue; }
        const float r = std::max(0.1f, e.f("Radius", 0.1f) * kU), l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z); if (l >= r || l < 1e-3f) continue; const float f = k * (1.f - l / r) / l; p.v.x += d.x * f; p.v.y += d.y * f; p.v.z += d.z * f; }
}

// v23: som do efeito (VFXEFFECTTYPE_SOUND). Laco: comeca quando entra no tempo do efeito e para quando sai; sem laco: toca uma vez por volta.
void VfxSystem::update_sound(Group& g, Inst& in, bool within) {
    if (!sound_) return;
    const VfxEffect& e = *in.e;
    const bool looping = e.b("Looping");
    const V3 p = point(g, e, "SnapBone", "Offset");
    const float pos[3] = {p.x, p.y, p.z};
    if (within && !in.sound_fired) {
        in.sound_fired = true;
        const int id = sound_(0, 0, e, pos);
        if (looping) in.sound = id;
    } else if (in.sound) {
        if (!within) { sound_(1, in.sound, e, pos); in.sound = 0; }
        else sound_(2, in.sound, e, pos);
    }
    if (!within && looping) in.sound_fired = false;                   // desligado (MapEffectSetActive) e religado: toca de novo
}
void VfxSystem::stop_sounds(Group& g) {
    if (!sound_) return;
    const float pos[3] = {g.pos.x, g.pos.y, g.pos.z};
    for (Inst& in : g.inst) if (in.sound) { sound_(1, in.sound, *in.e, pos); in.sound = 0; }
}

// v23: raio (VFXEFFECTTYPE_LIGHTNING). Um raio vive MinLifetime..MaxLifetime e e refeito depois de MinRepeatDelay..MaxRepeatDelay
// (RepeatCount -1 = sempre). Do ponto Offset/SnapBone ao EndPointOffset/EndPointSnapBone, em segmentos com desvio lateral
// (Jaggedness, em graus: o desvio e dist*tan(jag)/segmentos) e galhos (BranchProbability %, MaxBranches, MaxBranchLevels).
// HIPOTESE de forma (o F3.exe so mostra os nomes): segmentos por pe = Min..MaxSegmentsPerFoot com 1 pe = 0,3 m = 1 unidade do mapa.
void VfxSystem::update_lightning(Group& g, Inst& in, bool within, float dt) {
    const VfxEffect& e = *in.e;
    in.bolt_age += dt;
    if (in.bolt_age < in.bolt_life) return;
    in.bolts.clear();
    if (!within) return;
    in.bolt_wait -= dt;
    if (in.bolt_wait > 0.f) return;
    const int rc = e.i("RepeatCount", -1);
    if (rc >= 0 && in.repeats > rc) return;
    ++in.repeats;
    in.bolt_age = 0;
    in.bolt_life = lerp(e.f("MinLifetime", 0.05f), e.f("MaxLifetime", 0.1f), rnd());
    in.bolt_wait = in.bolt_life + lerp(e.f("MinRepeatDelay", 0.f), e.f("MaxRepeatDelay", 0.f), rnd());
    V3 a = point(g, e, "SnapBone", "Offset");
    V3 b = e.has("EndPointOffset") || e.has("EndPointSnapBone") ? point(g, e, "EndPointSnapBone", "EndPointOffset") : V3{a.x, a.y + kU, a.z};
    // v23.4: TargetBodyPart (FX_HitElectrical_01 do Cattle Prod): cada raio nasce numa parte do corpo SORTEADA do alvo (junta "#random" no
    // jogo) e vai ate o EndPointOffset a partir dela (ou ate outra parte, com EndPointTargetBodyPart): o choque anda pelo corpo e segue a
    // animacao, em vez de ficar parado no ar onde o golpe pegou.
    float bp[3], bb[9];
    if (e.b("TargetBodyPart") && bones_ && bones_(g.tag, "#random", bp, bb)) {
        const auto off = e.v3("Offset");
        a = V3{bp[0] + off[0] * kU, bp[1] + off[1] * kU, bp[2] + off[2] * kU};
        if (e.b("EndPointTargetBodyPart") && bones_(g.tag, "#random", bp, bb)) b = V3{bp[0], bp[1], bp[2]};
        else {
            const auto eo = e.v3("EndPointOffset");
            const V3 o{eo[0] * kU, eo[1] * kU, eo[2] * kU};
            const float ang = rnd() * 6.2831853f;                         // direcao sorteada em volta da parte (o offset so da o tamanho)
            const float L = std::max(0.5f, std::sqrt(o.x * o.x + o.y * o.y + o.z * o.z));
            b = V3{a.x + std::cos(ang) * L * 0.7f, a.y + (rnd() - 0.5f) * L, a.z + std::sin(ang) * L * 0.7f};
        }
    }
    const float width = lerp(e.f("MinWidth", 0.01f), e.f("MaxWidth", 0.02f), rnd()) * kU;
    const float jag = std::min(80.f, std::fabs(lerp(e.f("MinJaggedness", 0.f), e.f("MaxJaggedness", 20.f), rnd()))) * 3.14159265f / 180.f;
    std::function<void(V3, V3, float, int)> make = [&](V3 p0, V3 p1, float w, int level) {
        const V3 d{p1.x - p0.x, p1.y - p0.y, p1.z - p0.z};
        const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (len < 1e-4f) return;
        const float spf = lerp(e.f("MinSegmentsPerFoot", 1.f), e.f("MaxSegmentsPerFoot", 3.f), rnd());
        const int nseg = std::clamp(std::min(static_cast<int>(len * spf) + e.i("MinAdditionalSegments", 1) + 1, static_cast<int>(len / 0.08f) + 3), 2, 32);   // raio curto (Cattle Prod) = poucos segmentos
        // dois eixos perpendiculares ao raio
        V3 u = std::fabs(d.y) < 0.9f * len ? V3{-d.z, 0, d.x} : V3{1, 0, 0};
        float ul = std::sqrt(u.x * u.x + u.y * u.y + u.z * u.z); u = V3{u.x / ul, u.y / ul, u.z / ul};
        V3 v{d.y * u.z - d.z * u.y, d.z * u.x - d.x * u.z, d.x * u.y - d.y * u.x};
        const float vl = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); v = V3{v.x / vl, v.y / vl, v.z / vl};
        const float amp = len / static_cast<float>(nseg) * std::tan(jag);
        Bolt bo; bo.width = w; bo.level = level;
        for (int k = 0; k <= nseg; ++k) {
            const float f = static_cast<float>(k) / static_cast<float>(nseg);
            const float du = (k == 0 || k == nseg) ? 0.f : (rnd() * 2.f - 1.f) * amp * 2.f, dv = (k == 0 || k == nseg) ? 0.f : (rnd() * 2.f - 1.f) * amp * 2.f;
            bo.pts.push_back(V3{p0.x + d.x * f + u.x * du + v.x * dv, p0.y + d.y * f + u.y * du + v.y * dv, p0.z + d.z * f + u.z * du + v.z * dv});
        }
        const std::vector<V3> pts = bo.pts;
        in.bolts.push_back(std::move(bo));
        if (level >= std::min(2, e.i("MaxBranchLevels", 1))) return;
        const int maxb = std::min(3, e.i("MaxBranches", 0));
        for (int k = 0; k < maxb; ++k) {
            if (rnd() * 100.f >= e.f("BranchProbability", 0.f)) continue;
            const V3 s0 = pts[static_cast<std::size_t>(1 + static_cast<int>(rnd() * static_cast<float>(pts.size() - 2)))];
            const float bl = len * 0.4f * lerp(e.f("MinBranchLengthScale", 0.5f), e.f("MaxBranchLengthScale", 1.f), rnd());
            const V3 dir{d.x / len + u.x * (rnd() - 0.5f) * 1.6f + v.x * (rnd() - 0.5f) * 1.6f, d.y / len + u.y * (rnd() - 0.5f) * 1.6f + v.y * (rnd() - 0.5f) * 1.6f,
                         d.z / len + u.z * (rnd() - 0.5f) * 1.6f + v.z * (rnd() - 0.5f) * 1.6f};
            make(s0, V3{s0.x + dir.x * bl, s0.y + dir.y * bl, s0.z + dir.z * bl}, w * 0.6f, level + 1);
        }
    };
    make(a, b, width, 0);
}

void VfxSystem::update_particles(Group& g, Inst& in, float local, bool within, float dt) {
    const VfxEffect& e = *in.e;
    const bool emitting = within && (!e.b("UseEmitterLifetime") || local < e.f("EmitterLifetime", 0.f));
    if (emitting && e.b("AutoAdd", true)) {
        in.acc += lerp(e.f("MinAddRate", 10.f), e.f("MaxAddRate", 10.f), rnd()) * dt;
        // v23.5: MaxParticles e o tamanho do "pool" do sistema SEMPRE (UseMaxParticles nao o desliga). Com teto 600 o fogo do carro
        // (FX_FireExtraLarge_01: 50-75 x 2 por segundo, vida 1-1,5 s) tinha ~150 particulas somando e virava uma bola branca-amarela;
        // no original (Wine, Junktown) o fogo e laranja e da para ver o carro atras: ~50 vivas.
        const int lim = e.i("MaxParticles", 0) > 0 ? e.i("MaxParticles", 50) : 600;
        while (in.acc >= 1.f) {
            in.acc -= 1.f;
            const int mn = e.i("MinParticlesPerAdd", 1), mx = e.i("MaxParticlesPerAdd", 1);
            const int k = mn + static_cast<int>(rnd() * static_cast<float>(std::max(0, mx - mn) + 0.999f));
            for (int c = 0; c < k; ++c) { if (static_cast<int>(in.ps.size()) >= lim) break; spawn(g, in); }
        }
    }
    const auto a1 = e.v3("Acceleration1"), a2 = e.v3("Acceleration2");
    V3 acc{(a1[0] + a2[0]) * kU, (a1[1] + a2[1]) * kU, (a1[2] + a2[2]) * kU};
    if (e.b("RotateAccel1WithTarget") || e.b("RotateAccel2WithTarget")) acc = rot(g, acc);
    const bool collide = e.b("PerformCollision"), windy = e.b("AffectedByWind") && (wind_.x != 0.f || wind_.z != 0.f);
    const bool trail = e.s("ParticleTrailType") == "VFXPARTICLETRAILTYPE_LINE";
    const float t_int = std::max(0.005f, e.f("TrailInterval", 0.02f)), t_life = std::max(0.f, e.f("TrailLifetime", 0.05f));
    for (std::size_t i = 0; i < in.ps.size();) {
        Particle& p = in.ps[i];
        p.age += dt;
        if (p.age >= p.life) { in.ps[i] = std::move(in.ps.back()); in.ps.pop_back(); continue; }
        if (trail) {                                                       // v23.1: guarda o caminho (antes de andar)
            p.trail_acc += dt;
            if (p.trail.empty() || p.trail_acc >= t_int) { p.trail.push_back(TrailPt{p.p, p.age}); p.trail_acc = 0; }
            while (!p.trail.empty() && p.age - p.trail.front().t > t_life) p.trail.erase(p.trail.begin());
            if (p.trail.size() > 16) p.trail.erase(p.trail.begin());
        }
        p.v.x += acc.x * dt; p.v.y += acc.y * dt; p.v.z += acc.z * dt; if (collide) push_apart(g, p, dt);      // v24.3
        if (windy) { p.p.x += wind_.x * dt; p.p.y += wind_.y * dt; p.p.z += wind_.z * dt; }
        p.p.x += p.v.x * dt; p.p.y += p.v.y * dt; p.p.z += p.v.z * dt;
        p.rot += p.spin * dt;
        float gy;
        if (collide && ground_ && ground_(p.p.x, p.p.z, p.p.y + 0.5f, gy) && p.p.y < gy + 0.03f && p.v.y < 0) { p.p.y = gy + 0.03f; p.v.y = -p.v.y * 0.3f; p.v.x *= 0.5f; p.v.z *= 0.5f; }
        ++i;
    }
}

void VfxSystem::spawn(Group& g, Inst& in) {
    const VfxEffect& e = *in.e;
    Particle p;
    const auto mn = e.v3("MinDimensions"), mx = e.v3("MaxDimensions");
    const V3 half{lerp(mn[0], mx[0], rnd()) * kU, lerp(mn[1], mx[1], rnd()) * kU, lerp(mn[2], mx[2], rnd()) * kU};
    V3 loc;
    if (e.s("EmitterShape") == "VFXEMITTERSHAPE_SPHERE") {
        for (int t = 0; t < 8; ++t) {
            const V3 q{rnd() * 2 - 1, rnd() * 2 - 1, rnd() * 2 - 1};
            if (q.x * q.x + q.y * q.y + q.z * q.z <= 1.f) { loc = V3{q.x * half.x, q.y * half.y, q.z * half.z}; break; }
        }
    } else loc = V3{(rnd() * 2 - 1) * half.x, (rnd() * 2 - 1) * half.y, (rnd() * 2 - 1) * half.z};
    const V3 a = anchor(g, e), l = rot(g, loc);
    p.p = V3{a.x + l.x, a.y + l.y, a.z + l.z};
    const auto v0 = e.v3("MinInitialVelocity"), v1 = e.v3("MaxInitialVelocity");
    const float sc = lerp(e.f("MinInitialVelocityScale", 1.f), e.f("MaxInitialVelocityScale", 1.f), rnd()) * kU;
    V3 vl{lerp(v0[0], v1[0], rnd()) * sc, lerp(v0[1], v1[1], rnd()) * sc, lerp(v0[2], v1[2], rnd()) * sc};
    p.v = e.b("RotateWithTarget", true) ? rot(g, vl) : vl;
    const float ex = lerp(e.f("MinExplosion", 0.f), e.f("MaxExplosion", 0.f), rnd()) * kU;
    if (ex != 0.f) {
        const V3 d{rnd() * 2 - 1, rnd() * 2 - 1, rnd() * 2 - 1};
        const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z) + 1e-4f;
        p.v.x += d.x * ex / len; p.v.y += d.y * ex / len; p.v.z += d.z * ex / len;
    }
    p.life = std::max(0.02f, lerp(e.f("MinParticleLifetime", 1.f), e.f("MaxParticleLifetime", 1.f), rnd()));
    p.size = lerp(e.f("MinParticleSize", 0.1f), e.f("MaxParticleSize", 0.1f), rnd()) * kU;
    p.alpha = lerp(static_cast<float>(e.i("MinParticleAlpha", 255)), static_cast<float>(e.i("MaxParticleAlpha", 255)), rnd());
    if (e.b("RotatableParticles")) {
        p.rot = lerp(e.v3("MinParticleRotation")[2], e.v3("MaxParticleRotation")[2], rnd()) * 3.14159265f / 180.f;
        p.spin = lerp(e.v3("MinParticleSpin")[2], e.v3("MaxParticleSpin")[2], rnd()) * 3.14159265f / 180.f * 0.25f;
    }
    in.ps.push_back(p);
}

namespace {
void push_v(std::vector<float>& o, float x, float y, float z, float u, float v, float r, float g, float b, float a) { o.insert(o.end(), {x, y, z, u, v, r, g, b, a}); }
// quad: centro c, semi-eixos ax/ay; uv[1] = linha de cima da imagem
void quad(std::vector<float>& o, const float c[3], const float ax[3], const float ay[3], float r, float g, float b, float a, const std::array<float, 4>& uv) {
    float p[4][3];
    const float sx[4] = {-1, 1, 1, -1}, sy[4] = {-1, -1, 1, 1};
    for (int k = 0; k < 4; ++k) for (int j = 0; j < 3; ++j) p[k][j] = c[j] + ax[j] * sx[k] + ay[j] * sy[k];
    const float tc[4][2] = {{uv[0], uv[3]}, {uv[2], uv[3]}, {uv[2], uv[1]}, {uv[0], uv[1]}};
    const int idx[6] = {0, 1, 2, 0, 2, 3};
    for (int k : idx) push_v(o, p[k][0], p[k][1], p[k][2], tc[k][0], tc[k][1], r, g, b, a);
}
}  // namespace

void VfxSystem::build(const float right[3], const float up[3], std::vector<VfxBatch>& out) const {
    out.clear();
    std::map<std::pair<std::string, int>, std::size_t> at;
    auto batch = [&](const std::string& tex, int ph) -> std::vector<float>& {
        const auto key = std::make_pair(lower(tex), ph);
        const auto it = at.find(key);
        if (it != at.end()) return out[it->second].v;
        at[key] = out.size();
        VfxBatch b;
        b.texture = key.first;
        b.phase = ph;
        out.push_back(std::move(b));
        return out.back().v;
    };
    for (const Group& g : groups_) {
        if (!g.active) continue;
        for (const Inst& in : g.inst) {
            const VfxEffect& e = *in.e;
            const float dur = e.f("Duration", 0.f), start = e.f("Delay", 0.f);
            const bool within = g.t >= start && (dur < 0.f || g.t < start + dur) && !g.stopped && !g.off;
            const std::array<float, 4> uv = e.uv("TextureUVs");
            const int phase = phase_of(e.s("RenderPhase"));
            const bool mod2 = e.b("Modulate2x");
            if (e.type == "particlesystem" && !in.ps.empty()) {
                std::vector<float>& o = batch(e.res("Texture"), phase);
                const int ncol = std::min(8, std::max(0, e.i("NumColorsUsed", 0)));
                float ct[8], cc[8][3];
                for (int k = 0; k < ncol; ++k) { ct[k] = e.f("ColorTime" + std::to_string(k + 1)); const auto c = e.rgb("Color" + std::to_string(k + 1)); cc[k][0] = c[0]; cc[k][1] = c[1]; cc[k][2] = c[2]; }
                const bool adjA = e.b("AdjustParticleAlpha"), adjS = e.b("AdjustParticleScale");
                const std::string wA = e.s("ParticleAlphaWaveform"), wS = e.s("ParticleScaleWaveform");
                const float fA = e.f("ParticleAlphaFreq", 1.f), pA = e.f("ParticleAlphaPhase", 0.f), fS = e.f("ParticleScaleFreq", 1.f), pS = e.f("ParticleScalePhase", 0.f);
                const float sa0 = static_cast<float>(e.i("StartParticleAlpha", 255)), sa1 = static_cast<float>(e.i("EndParticleAlpha", 0));
                const float ss0 = e.f("StartParticleScale", 1.f), ss1 = e.f("EndParticleScale", 1.f);
                const float su = dur > 0.f ? std::max(0.f, std::min(1.f, (g.t - start) / dur)) : 0.f;
                const float sysA = e.b("AdjustSystemAlpha") ? lerp(static_cast<float>(e.i("StartSystemAlpha", 255)), static_cast<float>(e.i("EndSystemAlpha", 255)),
                                                                   wave(e.s("SystemAlphaWaveform"), su * e.f("SystemAlphaFreq", 1.f) + e.f("SystemAlphaPhase", 0.f))) / 255.f : 1.f;
                const float sysS = e.b("AdjustSystemScale") ? lerp(e.f("StartSystemScale", 1.f), e.f("EndSystemScale", 1.f),
                                                                   wave(e.s("SystemScaleWaveform"), su * e.f("SystemScaleFreq", 1.f) + e.f("SystemScalePhase", 0.f))) : 1.f;
                for (const Particle& p : in.ps) {
                    const float t = p.age / p.life;
                    const float alpha = (adjA ? lerp(sa0, sa1, wave(wA, t * fA + pA)) : p.alpha) / 255.f * sysA;
                    const float size = p.size * (adjS ? lerp(ss0, ss1, wave(wS, t * fS + pS)) : 1.f) * sysS;
                    float r = 1, gg = 1, b = 1;
                    if (ncol > 0) {
                        int k = 0;
                        while (k + 1 < ncol && t >= ct[k + 1]) ++k;
                        if (k + 1 < ncol) {
                            const float fr = std::max(0.f, std::min(1.f, (t - ct[k]) / std::max(1e-4f, ct[k + 1] - ct[k])));
                            r = lerp(cc[k][0], cc[k + 1][0], fr); gg = lerp(cc[k][1], cc[k + 1][1], fr); b = lerp(cc[k][2], cc[k + 1][2], fr);
                        } else { r = cc[k][0]; gg = cc[k][1]; b = cc[k][2]; }
                    }
                    if (mod2) { r *= 2; gg *= 2; b *= 2; }
                    if (size <= 0.f || alpha <= 0.f) continue;
                    const float h = size * 0.5f, cs = std::cos(p.rot), sn = std::sin(p.rot);
                    float ax[3], ay[3];
                    for (int j = 0; j < 3; ++j) { ax[j] = (right[j] * cs + up[j] * sn) * h; ay[j] = (-right[j] * sn + up[j] * cs) * h; }
                    const float c[3] = {p.p.x, p.p.y, p.p.z};
                    quad(o, c, ax, ay, std::min(r, 2.f), std::min(gg, 2.f), std::min(b, 2.f), std::min(alpha, 1.f), uv);
                }
                // v23.1: rastros (VFXPARTICLETRAILTYPE_LINE): fita virada para a camera do ponto mais velho ate a particula; cor/alfa/escala
                // vao de BeginTrail* (na particula) a EndTrail* (na ponta velha), somando (TrailRenderPhase RP_BLEND_ADD)
                if (e.s("ParticleTrailType") == "VFXPARTICLETRAILTYPE_LINE") {
                    std::vector<float>& tr = batch(kGlowTexture, phase_of(e.s("TrailRenderPhase").empty() ? std::string("RP_BLEND_ADD") : e.s("TrailRenderPhase")));
                    const auto c0 = e.has("BeginTrailColor") ? e.rgb("BeginTrailColor") : std::array<float, 3>{1, 1, 1};
                    const auto c1 = e.has("EndTrailColor") ? e.rgb("EndTrailColor") : c0;
                    const float a0 = static_cast<float>(e.i("BeginTrailAlpha", 255)) / 255.f, a1 = static_cast<float>(e.i("EndTrailAlpha", 0)) / 255.f;
                    const float s0 = e.f("BeginTrailScale", 1.f), s1 = e.f("EndTrailScale", 1.f), tl = std::max(1e-3f, e.f("TrailLifetime", 0.05f));
                    const float m2 = e.b("TrailModulate2x") ? 2.f : 1.f;
                    const float fwd[3] = {right[1] * up[2] - right[2] * up[1], right[2] * up[0] - right[0] * up[2], right[0] * up[1] - right[1] * up[0]};
                    const std::array<float, 4> full = {0, 0, 1, 1};
                    for (const Particle& p : in.ps) {
                        if (p.trail.empty()) continue;
                        V3 prev = p.p; float fprev = 0.f;
                        for (std::size_t k = p.trail.size(); k-- > 0;) {
                            const V3 q = p.trail[k].p;
                            const float f = std::min(1.f, (p.age - p.trail[k].t) / tl);
                            const float dx = prev.x - q.x, dy = prev.y - q.y, dz = prev.z - q.z;
                            float sx = dy * fwd[2] - dz * fwd[1], sy = dz * fwd[0] - dx * fwd[2], sz = dx * fwd[1] - dy * fwd[0];
                            const float sl = std::sqrt(sx * sx + sy * sy + sz * sz);
                            if (sl > 1e-6f) {
                                const float fm = 0.5f * (f + fprev);
                                const float w = std::max(0.04f, p.size * 0.5f * lerp(s0, s1, fm));
                                sx = sx / sl * w; sy = sy / sl * w; sz = sz / sl * w;
                                const float cc[3] = {(prev.x + q.x) * 0.5f, (prev.y + q.y) * 0.5f, (prev.z + q.z) * 0.5f};
                                const float ax[3] = {dx * 0.5f, dy * 0.5f, dz * 0.5f}, ay[3] = {sx, sy, sz};
                                const float al = lerp(a0, a1, fm) * p.alpha / 255.f;
                                if (al > 0.003f) quad(tr, cc, ax, ay, std::min(2.f, lerp(c0[0], c1[0], fm) * m2), std::min(2.f, lerp(c0[1], c1[1], fm) * m2), std::min(2.f, lerp(c0[2], c1[2], fm) * m2), std::min(1.f, al), full);
                            }
                            prev = q; fprev = f;
                        }
                    }
                }
            } else if (e.type == "rain" && !in.ps.empty()) {                  // v24.3: risco na direcao da queda
                std::vector<float>& o = batch(kGlowTexture, phase); const auto c0 = e.has("Color") ? e.rgb("Color") : std::array<float, 3>{0.6f, 0.65f, 0.7f}; const float fwd[3] = {right[1] * up[2] - right[2] * up[1], right[2] * up[0] - right[0] * up[2], right[0] * up[1] - right[1] * up[0]}; const std::array<float, 4> full = {0, 0, 1, 1};
                for (const Particle& p : in.ps) { const float vx = p.v.x + wind_.x, vy = p.v.y, vz = p.v.z + wind_.z, vl = std::sqrt(vx * vx + vy * vy + vz * vz); if (vl < 1e-3f) continue; const float h = p.size * 0.5f / vl, ax[3] = {vx * h, vy * h, vz * h}; float s[3] = {vy * fwd[2] - vz * fwd[1], vz * fwd[0] - vx * fwd[2], vx * fwd[1] - vy * fwd[0]}; const float sl = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]); if (sl < 1e-5f) continue; for (float& q : s) q *= 0.09f / sl; const float c[3] = {p.p.x, p.p.y, p.p.z}; quad(o, c, ax, s, c0[0], c0[1], c0[2], p.alpha / 255.f, full); }
            } else if (e.type == "snow" && !in.ps.empty()) {
                std::vector<float>& o = batch(e.res("SnowTexture"), phase); const auto su = e.uv("SnowTextureUVs"); const auto c0 = e.has("Color") ? e.rgb("Color") : std::array<float, 3>{1, 1, 1}; for (const Particle& p : in.ps) { const float h = p.size * 0.5f; const float ax[3] = {right[0] * h, right[1] * h, right[2] * h}, ay[3] = {up[0] * h, up[1] * h, up[2] * h}, c[3] = {p.p.x, p.p.y, p.p.z}; quad(o, c, ax, ay, c0[0], c0[1], c0[2], p.alpha / 255.f, su); }
            } else if (e.type == "trail" && in.sl.size() > 1) {               // v24.3: o rastro da lamina: fita entre as linhas guardadas
                std::vector<float>& o = batch(e.res("Texture"), phase); const auto c1 = e.rgb("Color1"), c2 = e.rgb("Color2"); const float a1 = static_cast<float>(e.i("Alpha1", 100)) / 255.f, a2 = static_cast<float>(e.i("Alpha2", 0)) / 255.f, w1 = e.f("WidthScale1", 1.f), w2 = e.f("WidthScale2", 0.f), life = std::max(0.02f, e.f("SegmentLifetime", 0.2f)), k2 = mod2 ? 2.f : 1.f;
                const auto at_t = [&](const Slash& s, V3& a, V3& b, float& f) { f = std::clamp((g.t - s.t) / life, 0.f, 1.f); const float w = lerp(w1, w2, f) * 0.5f; const V3 m{(s.a.x + s.b.x) * 0.5f, (s.a.y + s.b.y) * 0.5f, (s.a.z + s.b.z) * 0.5f}; a = V3{m.x + (s.a.x - s.b.x) * w, m.y + (s.a.y - s.b.y) * w, m.z + (s.a.z - s.b.z) * w}; b = V3{m.x - (s.a.x - s.b.x) * w, m.y - (s.a.y - s.b.y) * w, m.z - (s.a.z - s.b.z) * w}; };
                for (std::size_t k = 1; k < in.sl.size(); ++k) { V3 a0, b0, a3, b3; float f0, f1; at_t(in.sl[k - 1], a0, b0, f0); at_t(in.sl[k], a3, b3, f1); const V3 q[6] = {a0, b0, b3, a0, b3, a3}; const float ff[6] = {f0, f0, f1, f0, f1, f1}, vv[6] = {1, 0, 0, 1, 0, 1}; for (int j = 0; j < 6; ++j) push_v(o, q[j].x, q[j].y, q[j].z, lerp(uv[0], uv[2], ff[j]), lerp(uv[1], uv[3], vv[j]), std::min(2.f, lerp(c1[0], c2[0], ff[j]) * k2), std::min(2.f, lerp(c1[1], c2[1], ff[j]) * k2), std::min(2.f, lerp(c1[2], c2[2], ff[j]) * k2), lerp(a1, a2, ff[j])); }
            } else if (e.type == "sprite" && within) {
                float w = e.f("Width", 0.1f) * kU, h = e.f("Height", 0.1f) * kU;
                const float u = 0.f;
                if (e.b("AdjustScale")) { const float fr = wave(e.s("ScaleWaveform"), u * e.f("ScaleFreq", 1.f) + e.f("ScalePhase", 0.f)); w *= lerp(e.f("InitialScaleX", 1.f), e.f("FinalScaleX", 1.f), fr); h *= lerp(e.f("InitialScaleY", 1.f), e.f("FinalScaleY", 1.f), fr); }
                const auto c0 = e.rgb("Color");
                float r = c0[0], gg = c0[1], b = c0[2];
                if (mod2) { r *= 2; gg *= 2; b *= 2; }
                const float a = static_cast<float>(e.i("Alpha", 255)) / 255.f;
                V3 c = anchor(g, e);
                std::vector<float>& o = batch(e.res("Texture"), phase);
                if (e.b("Rotatable")) {                       // decalque deitado no chao, girado com o grupo
                    float gy;
                    // v23.5: o chao sob o efeito (a partir da altura do efeito), nao a superficie mais alta: o decalque do fogo do carro
                    // (heat_mark/burn_mark) subia para o teto do carro e o anel brilhante ficava por cima dele; no original fica no chao,
                    // escondido pelo carro (conferido no Wine, Junktown)
                    if (ground_ && ground_(c.x, c.z, c.y + 1.0f, gy)) c.y = gy + 0.25f;
                    const V3 fx = rot(g, V3{1, 0, 0}), fz = rot(g, V3{0, 0, 1});
                    const float ax[3] = {fx.x * w * 0.5f, 0, fx.z * w * 0.5f}, ay[3] = {fz.x * h * 0.5f, 0, fz.z * h * 0.5f};
                    const float cc3[3] = {c.x, c.y, c.z};
                    quad(o, cc3, ax, ay, r, gg, b, a, uv);
                } else {
                    float ax[3], ay[3];
                    for (int j = 0; j < 3; ++j) { ax[j] = right[j] * w * 0.5f; ay[j] = up[j] * h * 0.5f; }
                    const float cc3[3] = {c.x, c.y, c.z};
                    quad(o, cc3, ax, ay, r, gg, b, a, uv);
                }
            } else if (e.type == "lightning" && !in.bolts.empty()) {        // v23: raio = fita virada para a camera em cada segmento
                const float u = in.bolt_life > 1e-4f ? std::min(1.f, in.bolt_age / in.bolt_life) : 0.f;
                auto col = [&](const char* k, const char* fk, const char* adj, const char* wv) {
                    const auto c0 = e.rgb(k); if (!e.b(adj) || !e.has(fk)) return c0;
                    const auto c1 = e.rgb(fk); const float w = wave(e.s(wv), u);
                    return std::array<float, 3>{lerp(c0[0], c1[0], w), lerp(c0[1], c1[1], w), lerp(c0[2], c1[2], w)};
                };
                const auto ci = col("InnerColor", "FinalInnerColor", "AdjustInnerColorOverLifetime", "InnerColorWaveform");
                const auto co = col("OuterColor", "FinalOuterColor", "AdjustOuterColorOverLifetime", "OuterColorWaveform");
                const float ai = static_cast<float>(e.i("InnerAlpha", 255)) / 255.f;
                // v23.4: com InnerGlow o brilho de fora e o degrade do miolo para a cor de fora (FX_HitElectrical_01: miolo branco 128,
                // fora azul com OuterAlpha 0 = so a borda some). Com OuterAlpha 0 a fita azul ficava invisivel e o choque nao aparecia.
                float ao = static_cast<float>(e.i("OuterAlpha", 255)) / 255.f;
                if (e.b("InnerGlow") && ao < ai) ao = std::max(ao, ai);
                std::vector<float>& o = batch(kGlowTexture, VFX_ADD);         // o brilho soma (como o InnerGlow do original)
                const float fwd[3] = {right[1] * up[2] - right[2] * up[1], right[2] * up[0] - right[0] * up[2], right[0] * up[1] - right[1] * up[0]};
                const std::array<float, 4> full = {0, 0, 1, 1};
                for (const Bolt& bo : in.bolts) for (std::size_t k = 0; k + 1 < bo.pts.size(); ++k) {
                    const V3 p0 = bo.pts[k], p1 = bo.pts[k + 1];
                    const float dx = p1.x - p0.x, dy = p1.y - p0.y, dz = p1.z - p0.z;
                    float sx = dy * fwd[2] - dz * fwd[1], sy = dz * fwd[0] - dx * fwd[2], sz = dx * fwd[1] - dy * fwd[0];
                    const float sl = std::sqrt(sx * sx + sy * sy + sz * sz); if (sl < 1e-6f) continue;
                    sx /= sl; sy /= sl; sz /= sl;
                    const float c3[3] = {(p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f, (p0.z + p1.z) * 0.5f};
                    const float ax[3] = {dx * 0.5f, dy * 0.5f, dz * 0.5f};
                    const float wo = bo.width * 2.5f, wi = bo.width * 0.8f;
                    const float ay_o[3] = {sx * wo, sy * wo, sz * wo}, ay_i[3] = {sx * wi, sy * wi, sz * wi};
                    quad(o, c3, ax, ay_o, co[0], co[1], co[2], ao, full);     // brilho de fora (azul no Cattle Prod)
                    quad(o, c3, ax, ay_i, ci[0], ci[1], ci[2], std::max(ai, 0.5f), full);   // miolo (branco)
                }
            }
        }
    }
    // ordem: opaco, decalque subtrativo, translucido (fumaca), aditivo (chamas por cima)
    std::stable_sort(out.begin(), out.end(), [](const VfxBatch& a, const VfxBatch& b) {
        auto rank = [](int p) { return p == VFX_OPAQUE ? 0 : p == VFX_REVSUB ? 1 : p == VFX_BLEND ? 2 : 3; };
        return rank(a.phase) < rank(b.phase);
    });
}


// v23: valor que muda com o tempo como o original (Adjust<X>OverLifetime + <X>Waveform/Freq/Phase): com Duration -1 (para sempre) o
// "tempo de vida" e o relogio do grupo em segundos, e a onda SINE fica pulsando (a selecao ciano pisca 1x por segundo assim)
static float life_u(const VfxEffect& e, float t) { const float dur = e.f("Duration", -1.f); return dur > 0.f ? std::min(1.f, std::max(0.f, (t - e.f("Delay", 0.f)) / dur)) : t; }
static float anim_w(const VfxEffect& e, const std::string& what, float t) {
    const std::string wf = e.s(what + "Waveform");
    const float x = life_u(e, t) * e.f(what + "Freq", 1.f) + e.f(what + "Phase", 0.f);
    // efeito para sempre (Duration -1): o "tempo de vida" recomeca a cada ciclo de 1/Freq s. Assim a onda LINEAR vira dente de serra
    // (o disco da selecao: ciano -> preto e de novo, um "pulso"), e a SINE segue pulsando. Sem isso a cor parava na final depois de 1 s.
    if (e.f("Duration", 0.f) < 0.f && (wf.empty() || wf == "VFXWAVE_LINEAR")) return x - std::floor(x);
    return wave(wf, x);
}

void VfxSystem::build_extras(std::vector<VfxModelDraw>& models, std::vector<VfxTint>& tints, std::vector<VfxLightOut>& lights) const {
    models.clear(); tints.clear(); lights.clear();
    for (const Group& g : groups_) {
        if (!g.active || g.off || g.stopped) continue;
        for (const Inst& in : g.inst) {
            const VfxEffect& e = *in.e;
            const float dur = e.f("Duration", 0.f), start = e.f("Delay", 0.f);
            if (!(g.t >= start && (dur < 0.f || g.t < start + dur))) continue;
            auto color = [&](const char* base, const char* fin, const char* adj, const char* what) {
                const auto c0 = e.rgb(base);
                if (!e.b(adj) || !e.has(fin)) return c0;
                const auto c1 = e.rgb(fin); const float w = anim_w(e, what, g.t);
                return std::array<float, 3>{lerp(c0[0], c1[0], w), lerp(c0[1], c1[1], w), lerp(c0[2], c1[2], w)};
            };
            auto alpha = [&]() {
                const float a0 = static_cast<float>(e.i("Alpha", 255));
                if (!e.b("AdjustAlphaOverLifetime") || !e.has("FinalAlpha")) return a0 / 255.f;
                return lerp(a0, static_cast<float>(e.i("FinalAlpha", 255)), anim_w(e, "Alpha", g.t)) / 255.f;
            };
            if (e.type == "model") {
                VfxModelDraw m;
                m.model = e.res("Model"); m.tag = g.tag;
                if (m.model.empty()) continue;
                const V3 p = point(g, e, "SnapBone", "Offset");
                m.pos[0] = p.x; m.pos[1] = p.y; m.pos[2] = p.z;
                const V3 bx = rot(g, V3{1, 0, 0}), by = rot(g, V3{0, 1, 0}), bz = rot(g, V3{0, 0, 1});
                const float bb[9] = {bx.x, bx.y, bx.z, by.x, by.y, by.z, bz.x, bz.y, bz.z};
                std::memcpy(m.basis, bb, sizeof bb);
                const float ws = e.b("AdjustScaleOverLifetime") ? anim_w(e, "Scale", g.t) : 0.f;
                const char* sk[3] = {"ScaleX", "ScaleY", "ScaleZ"}; const char* fk[3] = {"FinalScaleX", "FinalScaleY", "FinalScaleZ"};
                for (int k = 0; k < 3; ++k) {
                    const float s0 = e.has(sk[k]) ? e.f(sk[k], 1.f) : 1.f, s1 = e.has(fk[k]) ? e.f(fk[k], s0) : s0;
                    float v = lerp(s0, s1, ws);
                    if (k == 1 && v <= 1e-4f) v = 0.01f;                  // disco: ScaleY 0 no arquivo (achatado)
                    m.scale[k] = v * kU;
                }
                const auto c = color("Color", "FinalColor", "AdjustColorOverLifetime", "Color");
                m.rgba[0] = c[0]; m.rgba[1] = c[1]; m.rgba[2] = c[2];
                m.rgba[3] = e.b("UseAlpha") || e.has("FinalAlpha") ? alpha() : 1.f;
                m.use_color = e.b("UseColor", true);
                m.phase = e.b("UseRenderPhase", true) ? phase_of(e.s("RenderPhase")) : VFX_OPAQUE;
                models.push_back(m);
            } else if (e.type == "modeleffect") {
                VfxTint t; t.tag = g.tag;
                const auto c = color("Color", "FinalColor", "AdjustColorOverLifetime", "Color");
                t.rgb[0] = c[0]; t.rgb[1] = c[1]; t.rgb[2] = c[2];
                t.alpha = alpha(); t.ignore_lighting = e.b("IgnoreLighting");
                if (e.b("UseColor", true)) tints.push_back(t);
            } else if (e.type == "light") {
                VfxLightOut L; L.tag = g.tag;
                const V3 p = point(g, e, "SnapBone", "Offset");
                L.pos[0] = p.x; L.pos[1] = p.y; L.pos[2] = p.z;
                const auto c = color("Diffuse", "FinalDiffuse", "AdjustDiffuseOverLifetime", "Diffuse");
                L.rgb[0] = c[0]; L.rgb[1] = c[1]; L.rgb[2] = c[2];
                const float r0 = e.f("Range", 0.3f), r1 = e.has("FinalRange") ? e.f("FinalRange", r0) : r0;
                L.range = lerp(r0, r1, anim_w(e, "Range", g.t)) * kU;          // como os comprimentos (x 10): fogo grande 1,5 -> 15 unidades
                lights.push_back(L);
            }
        }
    }
}
}  // namespace f3v
