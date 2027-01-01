// v23: leitura dos .psf/.gsf/.gls/.pce/.sco (ver sound_data.h).
#include "sound_data.h"

#include <cctype>
#include <cstdlib>
#include <sstream>

namespace f3v {

namespace {
std::string lower(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
std::string strip_ext(const std::string& s) { const std::size_t d = s.find_last_of('.'); return d == std::string::npos ? s : s.substr(0, d); }

// linhas sem comentarios (//) e sem espacos nas pontas
std::vector<std::string> lines_of(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    std::string l;
    while (std::getline(in, l)) {
        const std::size_t c = l.find("//");
        if (c != std::string::npos) l.resize(c);
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ' || l.back() == '\t')) l.pop_back();
        std::size_t b = 0;
        while (b < l.size() && (l[b] == ' ' || l[b] == '\t')) ++b;
        l = l.substr(b);
        if (!l.empty()) out.push_back(l);
    }
    return out;
}
// "Chave   valor" -> chave, valor
bool kv(const std::string& l, std::string& k, std::string& v) {
    std::size_t i = 0;
    while (i < l.size() && l[i] != ' ' && l[i] != '\t') ++i;
    k = l.substr(0, i);
    while (i < l.size() && (l[i] == ' ' || l[i] == '\t')) ++i;
    v = l.substr(i);
    return !k.empty();
}
std::vector<std::string> words(const std::string& l) {
    std::vector<std::string> w;
    std::istringstream in(l);
    std::string x;
    while (in >> x) w.push_back(x);
    return w;
}
}  // namespace

bool parse_psf(const std::string& text, Psf& out, std::string& err) {
    out = Psf{};
    const std::vector<std::string> L = lines_of(text);
    PsfSample* cur = nullptr;
    bool in_block = false;
    for (const std::string& l : L) {
        if (l == "{") { if (!cur) { err = "{ sem .wav antes"; return false; } in_block = true; continue; }
        if (l == "}") { in_block = false; cur = nullptr; continue; }
        std::string k, v;
        kv(l, k, v);
        const std::string lk = lower(k);
        if (in_block && cur) {
            const int n = std::atoi(v.c_str());
            if (lk == "basevolume") cur->base_volume = n;
            else if (lk == "randomvolume") cur->random_volume = n;
            else if (lk == "basepitch") cur->base_pitch = n;
            else if (lk == "randompitch") cur->random_pitch = n;
            else if (lk == "baseoffset") cur->base_offset = n;
            else if (lk == "randomoffset") cur->random_offset = n;
            continue;
        }
        if (lk == "playsequencing") out.sequencing = std::atoi(v.c_str());
        else if (lk == "fullsoundradius") out.full_radius = static_cast<float>(std::atof(v.c_str()));
        else if (lk == "nosoundradius") out.no_radius = static_cast<float>(std::atof(v.c_str()));
        else if (lk.size() > 4 && lk.compare(lk.size() - 4, 4, ".wav") == 0) { out.samples.push_back(PsfSample{}); cur = &out.samples.back(); cur->wav = k; }
    }
    if (out.samples.empty()) { err = "preset sem nenhum .wav"; return false; }
    return true;
}

bool parse_gsf(const std::string& text, Gsf& out, std::string& err) {
    out = Gsf{};
    bool in_presets = false, seen = false;
    for (const std::string& l : lines_of(text)) {
        if (l == "{") continue;
        if (l == "}") { in_presets = false; continue; }
        std::string k, v;
        kv(l, k, v);
        const std::string lk = lower(k);
        if (in_presets) { out.presets.push_back(lower(strip_ext(k))); continue; }
        const int n = std::atoi(v.c_str());
        seen = true;
        if (lk == "maxsounds") out.max_sounds = n;
        else if (lk == "duckintime") out.duck_in_ms = n;
        else if (lk == "duckouttime") out.duck_out_ms = n;
        else if (lk == "volumeadjust") out.volume_adjust = n;
        else if (lk == "pitchadjust") out.pitch_adjust = n;
        else if (lk == "fullsoundradius") out.full_radius = static_cast<float>(n);
        else if (lk == "nosoundradius") out.no_radius = static_cast<float>(n);
        else if (lk == "maxducking") out.max_ducking = n;
        else if (lk == "presets") in_presets = true;
        else seen = seen && true;
    }
    if (!seen) { err = "grupo vazio"; return false; }
    return true;
}

bool parse_gls(const std::string& text, Gls& out, std::string& err) {
    out = Gls{};
    const std::vector<std::string> L = lines_of(text);
    if (L.empty()) { err = "lista vazia"; return false; }
    const int n = std::atoi(L[0].c_str());
    if (n <= 0 || static_cast<std::size_t>(n) + 1 > L.size()) { err = "numero de grupos invalido"; return false; }
    for (int i = 0; i < n; ++i) out.groups.push_back(strip_ext(L[static_cast<std::size_t>(1 + i)]));
    out.duck.assign(static_cast<std::size_t>(n), std::vector<int>(static_cast<std::size_t>(n), 0));
    // depois: uma linha de cabecalho (Grp1 Grp2 ...) e n linhas "GrpX v v v"
    std::size_t row = 0;
    for (std::size_t i = static_cast<std::size_t>(n) + 1; i < L.size() && row < static_cast<std::size_t>(n); ++i) {
        const std::vector<std::string> w = words(L[i]);
        if (w.size() != static_cast<std::size_t>(n) + 1) continue;   // cabecalho tem n palavras
        for (int c = 0; c < n; ++c) out.duck[row][static_cast<std::size_t>(c)] = std::atoi(w[static_cast<std::size_t>(c + 1)].c_str());
        ++row;
    }
    return true;
}

bool parse_pce(const std::string& text, Pce& out, std::string& err) {
    out = Pce{};
    const std::vector<std::string> L = lines_of(text);
    if (L.empty()) { err = "peca vazia"; return false; }
    out.name = L[0];
    bool in_song = false;
    for (std::size_t i = 1; i < L.size(); ++i) {
        const std::string& l = L[i];
        if (lower(l) == "song") { in_song = true; continue; }
        if (!in_song) continue;
        if (l == "{") continue;
        if (l == "}") break;
        std::vector<std::string> w = words(l);
        PceSegment s;
        if (!w.empty() && (lower(w[0]) == "start" || lower(w[0]) == "loop")) { s.start = lower(w[0]) == "start"; s.loop = lower(w[0]) == "loop"; w.erase(w.begin()); }
        if (w.empty()) continue;
        s.name = w[0];
        if (w.size() > 1) s.ending = w[1];
        out.segments.push_back(s);
    }
    if (out.segments.empty()) { err = "peca sem segmentos (Song { })"; return false; }
    return true;
}

void Pce::plan(std::vector<std::string>& intro, std::string& loop, std::string& ending) const {
    intro.clear(); loop.clear(); ending.clear();
    for (const PceSegment& s : segments) {
        if (s.loop) { loop = s.name; ending = s.ending; break; }
        intro.push_back(s.name);
        ending = s.ending;
    }
    if (loop.empty() && !intro.empty()) { loop = intro.back(); intro.pop_back(); }   // sem "loop": o ultimo repete
}

bool parse_sco(const std::string& text, std::vector<std::string>& pieces, std::string& err) {
    pieces.clear();
    for (const std::string& l : lines_of(text)) {
        const std::string ll = lower(l);
        if (ll.size() > 4 && ll.compare(ll.size() - 4, 4, ".pce") == 0) pieces.push_back(strip_ext(l));
    }
    if (pieces.empty()) { err = "nenhuma peca .pce"; return false; }
    return true;
}

}  // namespace f3v
