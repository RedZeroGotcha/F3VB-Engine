// v23: som do mundo (ver sound_scape.h).
#include "sound_scape.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace f3v {

namespace {
std::string lower(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
std::string base_of(const std::string& s) {
    std::string b = s;
    const std::size_t sl = b.find_last_of("/\\");
    if (sl != std::string::npos) b = b.substr(sl + 1);
    const std::size_t d = b.find_last_of('.');
    if (d != std::string::npos) b.resize(d);
    return b;
}
bool ends_with(const std::string& s, const char* e) { const std::size_t n = std::char_traits<char>::length(e); return s.size() >= n && lower(s.substr(s.size() - n)) == e; }
}  // namespace

void SoundScape::init(Audio* audio, TextLoader loader, Log* log) {
    audio_ = audio;
    loader_ = std::move(loader);
    log_ = log;
    psf_.clear(); gsf_.clear(); gls_ = Gls{}; duck_.clear(); em_.clear();
    std::string text, err;
    if (loader_ && loader_("FO3.gls", text) && parse_gls(text, gls_, err)) {
        for (const std::string& g : gls_.groups) {
            Gsf s;
            std::string t;
            if (loader_(g + ".gsf", t) && parse_gsf(t, s, err)) { s.name = g; gsf_.push_back(std::move(s)); }
            else { Gsf empty; empty.name = g; gsf_.push_back(std::move(empty)); }
        }
        duck_.assign(gsf_.size(), 1.f);
        if (log_) {
            std::string d;
            for (const Gsf& g : gsf_) d += " " + g.name + "(max " + std::to_string(g.max_sounds) + ", " + std::to_string(g.presets.size()) + " presets)";
            int nonzero = 0;
            for (const auto& r : gls_.duck) for (int v : r) nonzero += v != 0;
            log_->linef("som: FO3.gls com %zu grupos:%s | ducking: %d par(es) ligado(s)", gsf_.size(), d.c_str(), nonzero);
        }
    } else if (log_) log_->linef("som: FO3.gls nao lido (%s): sem grupos", err.c_str());
}

const Psf* SoundScape::preset(const std::string& name) {
    const std::string key = lower(base_of(name));
    auto it = psf_.find(key);
    if (it != psf_.end()) return it->second.get();
    std::unique_ptr<Psf> p;
    std::string text, err;
    if (loader_ && loader_(base_of(name) + ".psf", text)) {
        p = std::make_unique<Psf>();
        if (!parse_psf(text, *p, err)) { if (log_) log_->linef("som: %s.psf invalido: %s", base_of(name).c_str(), err.c_str()); p.reset(); }
        else p->name = base_of(name);
    }
    const Psf* r = p.get();
    psf_[key] = std::move(p);
    return r;
}

int SoundScape::add(const std::string& name, const float* pos, bool loop, int cat, const std::string& tag, float volume) {
    if (name.empty()) return 0;
    Emitter e;
    e.name = base_of(name);
    if (ends_with(name, ".wav") || !preset(name)) {
        // .wav direto (ex.: WAVFile do .veg "AttackHighPistol.wav"): um preset de um so som, raios padrao do grupo Sfx01 (40/60)
        const std::string key = "wav:" + lower(e.name);
        auto it = psf_.find(key);
        if (it == psf_.end()) {
            auto p = std::make_unique<Psf>();
            p->name = e.name;
            PsfSample s; s.wav = e.name + ".wav";
            p->samples.push_back(s);
            it = psf_.emplace(key, std::move(p)).first;
        }
        e.psf = it->second.get();
    } else e.psf = preset(name);
    if (!e.psf) return 0;
    e.id = ++next_;
    e.tag = lower(tag);
    e.loop = loop;
    e.cat = cat;
    e.volume = volume;
    e.has_pos = pos != nullptr;
    if (pos) { e.pos[0] = pos[0]; e.pos[1] = pos[1]; e.pos[2] = pos[2]; }
    const std::string key = lower(e.psf->name);
    for (std::size_t g = 0; g < gsf_.size(); ++g)
        if (std::find(gsf_[g].presets.begin(), gsf_[g].presets.end(), key) != gsf_[g].presets.end()) { e.group = static_cast<int>(g); break; }
    // laco de um som so, sem intervalo: o mixer faz o laco sem emenda (vento, fogo, gerador); comeca num ponto sorteado do som
    e.mixer_loop = loop && e.psf->samples.size() == 1 && e.psf->samples[0].base_offset == 0 && e.psf->samples[0].random_offset == 0;
    em_.push_back(e);
    return e.id;
}

void SoundScape::move(int id, const float pos[3]) {
    for (Emitter& e : em_) if (e.id == id) { e.pos[0] = pos[0]; e.pos[1] = pos[1]; e.pos[2] = pos[2]; e.has_pos = true; }
}

void SoundScape::remove(int id) {
    for (Emitter& e : em_) if (e.id == id) { if (e.voice && audio_) audio_->stop_voice(e.voice); e.voice = 0; e.dead = true; }
}

int SoundScape::set_active(const std::string& tag, bool on) {
    int n = 0;
    const std::string t = lower(tag);
    for (Emitter& e : em_) if (e.tag == t) {
        e.active = on;
        if (!on && e.voice && audio_) { audio_->stop_voice(e.voice); e.voice = 0; }
        ++n;
    }
    return n;
}

void SoundScape::clear() {
    if (audio_) for (Emitter& e : em_) if (e.voice) audio_->stop_voice(e.voice);
    em_.clear();
    std::fill(duck_.begin(), duck_.end(), 1.f);
}

std::size_t SoundScape::playing() const {
    std::size_t n = 0;
    for (const Emitter& e : em_) if (e.voice) ++n;
    return n;
}

std::string SoundScape::describe(int id) const {
    for (const Emitter& e : em_) if (e.id == id) {
        char b[256];
        std::snprintf(b, sizeof b, "%s%s ganho %.2f%s%s", e.name.c_str(), e.loop ? " (laco)" : "", e.gain, e.voice ? " tocando" : "", e.active ? "" : " desligado");
        return b;
    }
    return "?";
}

void SoundScape::start_voice(Emitter& e, float gain, float pan) {
    if (!audio_ || !audio_->ok()) { e.started = true; if (!e.loop) e.dead = true; return; }
    const PsfPick pk = psf_pick(*e.psf, e.seq, [this] { return rnd01(); });
    Mixer::VoiceParams p;
    e.pick_volume = pk.volume;
    float gvol = 1.f, gpitch = 1.f;
    if (e.group >= 0) { gvol = static_cast<float>(gsf_[static_cast<std::size_t>(e.group)].volume_adjust) / 100.f; gpitch = static_cast<float>(gsf_[static_cast<std::size_t>(e.group)].pitch_adjust) / 100.f; }
    p.volume = pk.volume * e.volume * gain * gvol * (e.group >= 0 ? duck_[static_cast<std::size_t>(e.group)] : 1.f);
    p.pitch = pk.pitch * gpitch;
    p.pan = pan;
    p.cat = e.cat;
    p.loop = e.mixer_loop;
    p.delay = e.mixer_loop ? 0.f : (e.started || e.loop ? pk.delay_s : 0.f);   // a primeira tocada de um som avulso nao espera
    p.start = e.mixer_loop ? rnd01() : 0.f;                 // varias fontes do mesmo laco nao ficam em fase
    e.voice = audio_->voice(pk.wav, p);
    e.started = true;
    if (!e.voice && !e.loop) e.dead = true;                  // .wav que falta: some (e nao tenta de novo)
    if (!e.voice && e.loop) e.wait = 2.f;
}

void SoundScape::update(float dt, const float L[3], const float R[3]) {
    // ducking (matriz do .gls): grupo a tocando -> grupo b abaixa ate MaxDucking% de a, na velocidade DuckIn/DuckOut
    if (!duck_.empty()) {
        std::vector<int> active(gsf_.size(), 0);
        for (const Emitter& e : em_) if (e.voice && e.group >= 0) active[static_cast<std::size_t>(e.group)] = 1;
        for (std::size_t b = 0; b < gsf_.size(); ++b) {
            float target = 1.f;
            int ms = gsf_[b].duck_out_ms;
            for (std::size_t a = 0; a < gsf_.size(); ++a)
                if (a != b && active[a] && a < gls_.duck.size() && b < gls_.duck[a].size() && gls_.duck[a][b]) {
                    target = std::min(target, 1.f - static_cast<float>(gsf_[a].max_ducking) / 100.f);
                    ms = gsf_[b].duck_in_ms;
                }
            const float step = ms > 0 ? dt * 1000.f / static_cast<float>(ms) : 1.f;
            duck_[b] += std::clamp(target - duck_[b], -step, step);
        }
    }
    std::vector<int> group_count(gsf_.size(), 0);
    for (const Emitter& e : em_) if (e.voice && e.group >= 0) ++group_count[static_cast<std::size_t>(e.group)];
    for (Emitter& e : em_) {
        if (e.dead) continue;
        float gain = 1.f, pan = 0.f;
        if (e.has_pos) {
            const float dx = e.pos[0] - L[0], dy = e.pos[1] - L[1], dz = e.pos[2] - L[2];
            const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
            float fr = e.psf->full_radius, nr = e.psf->no_radius;
            gain = psf_gain(d, fr, nr);
            pan = std::clamp((dx * R[0] + dy * R[1] + dz * R[2]) / std::max(nr, 1.f), -1.f, 1.f) * 0.75f;
        }
        e.gain = gain;
        const float gduck = e.group >= 0 ? duck_[static_cast<std::size_t>(e.group)] : 1.f;
        float gvol = 1.f;
        if (e.group >= 0) gvol = static_cast<float>(gsf_[static_cast<std::size_t>(e.group)].volume_adjust) / 100.f;
        if (e.voice) {
            if (audio_ && audio_->set_voice(e.voice, e.pick_volume * e.volume * gain * gvol * gduck, pan)) {
                // laco longe demais: para (economiza o mixer) e volta quando chegar perto
                if (e.loop && e.has_pos && gain <= 0.f) { audio_->stop_voice(e.voice); e.voice = 0; e.wait = 0.3f; }
                continue;
            }
            e.voice = 0;                                       // acabou de tocar
            if (!e.loop) { e.dead = true; continue; }
        }
        if (!e.active) continue;
        if (e.wait > 0.f) { e.wait -= dt; continue; }
        if (e.started && !e.loop) { e.dead = true; continue; }
        if (e.has_pos && gain <= 0.f) {
            if (!e.loop) { e.dead = true; continue; }          // som avulso fora do alcance: nem toca
            e.wait = 0.3f;
            continue;
        }
        if (e.group >= 0) {
            const Gsf& g = gsf_[static_cast<std::size_t>(e.group)];
            if (g.max_sounds > 0 && group_count[static_cast<std::size_t>(e.group)] >= g.max_sounds) {
                if (!e.loop) { e.dead = true; continue; }
                e.wait = 0.25f;
                continue;
            }
        }
        start_voice(e, gain, pan);
        if (e.voice && e.group >= 0) ++group_count[static_cast<std::size_t>(e.group)];
    }
    em_.erase(std::remove_if(em_.begin(), em_.end(), [](const Emitter& e) { return e.dead; }), em_.end());
}

}  // namespace f3v
