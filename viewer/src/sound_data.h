// v23: arquivos de som da demo (todos texto, "FO3 Sound File v. 1.0.1", Black Isle 2002), lidos do Sounds.grp/Tiles.grp:
//   .psf  preset de som: PlaySequencing, FullSoundRadius, NoSoundRadius e a lista de .wav, cada um com
//         BaseVolume/RandomVolume, BasePitch/RandomPitch e BaseOffset/RandomOffset
//   .gsf  grupo de sons: MaxSounds, DuckInTime, DuckOutTime, VolumeAdjust, PitchAdjust, raios, MaxDucking e Presets { *.psf }
//   .gls  lista de grupos (Sfx01, Dialog, Music) + matriz de "ducking" grupo x grupo (na demo, toda 0)
//   .pce  peca de musica (DirectMusic do PS2 virou .wav): segmentos "start"/"loop" e o final de cada um (ex.: MA1_A1/A2 + loop A3, fim MA1_END)
//   .sco  lista das pecas (F3.sco: MA1_PS2.pce ... MWB_PS2.pce)
// Quem usa: mapa (instancias de som EMSD -> .psf, como AMB_WindBlowing.psf), efeitos .veg do tipo SOUND (PresetFile ou WAVFile)
// e os scripts (AttachSound / MapSoundSetActive). O F3.exe tem as classes CSoundPresetInfo, CSoundGroup, CSoundSystem, CMusic, MapSound.
//
// O que cada campo faz (deduzido dos valores da demo; ver docs/ANALISE_V23.md, "Som"):
//   volume = BaseVolume +- RandomVolume (%, 0..100)          pitch = (BasePitch +- RandomPitch) / 100 (velocidade de reproducao)
//   antes de cada repeticao espera BaseOffset + 0..RandomOffset ms (AMB_CoyoteHowl: 300..10300 ms = uivos de vez em quando;
//   AMB_ComputerBleeps: 0..100 ms = bipes seguidos; vento/fogo: 0 = continuo)
//   PlaySequencing: 2 = sorteia o proximo .wav (sem repetir o ultimo); 0 e 1 = na ordem da lista
//   distancia: volume cheio ate FullSoundRadius, cai em linha reta ate 0 no NoSoundRadius (unidades do mapa)
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace f3v {

struct PsfSample {
    std::string wav;                  // nome do .wav (sem caminho)
    int base_volume = 100, random_volume = 0;
    int base_pitch = 100, random_pitch = 0;
    int base_offset = 0, random_offset = 0;
};

struct Psf {
    std::string name;
    int sequencing = 0;
    float full_radius = 40.f, no_radius = 60.f;
    std::vector<PsfSample> samples;
};

struct Gsf {
    std::string name;
    int max_sounds = 0;               // 0 = sem limite
    int duck_in_ms = 0, duck_out_ms = 0;
    int volume_adjust = 100, pitch_adjust = 100;
    float full_radius = 40.f, no_radius = 60.f;
    int max_ducking = 0;              // % maximo que este grupo abaixa os outros
    std::vector<std::string> presets; // nomes dos .psf (minusculo, sem extensao)
};

struct Gls {
    std::vector<std::string> groups;  // nomes dos .gsf (sem extensao)
    std::vector<std::vector<int>> duck;   // duck[a][b] != 0: quando a toca, b abaixa
};

struct PceSegment { std::string name, ending; bool start = false, loop = false; };
struct Pce {
    std::string name;
    std::vector<PceSegment> segments;
    // o que tocar: segmentos ate o "loop" (exclusive) uma vez, depois o "loop" para sempre
    void plan(std::vector<std::string>& intro, std::string& loop, std::string& ending) const;
};

bool parse_psf(const std::string& text, Psf& out, std::string& err);
bool parse_gsf(const std::string& text, Gsf& out, std::string& err);
bool parse_gls(const std::string& text, Gls& out, std::string& err);
bool parse_pce(const std::string& text, Pce& out, std::string& err);
bool parse_sco(const std::string& text, std::vector<std::string>& pieces, std::string& err);

// Sorteio de uma tocada do preset. seq = estado da sequencia (indice do ultimo; comece com -1). rnd01 = gerador 0..1.
struct PsfPick { std::string wav; float volume = 1.f, pitch = 1.f, delay_s = 0.f; };
template <class R> PsfPick psf_pick(const Psf& p, int& seq, R&& rnd01);

// Ganho pela distancia (0..1)
inline float psf_gain(float dist, float full_r, float no_r) {
    if (dist <= full_r) return 1.f;
    if (dist >= no_r || no_r <= full_r) return 0.f;
    return 1.f - (dist - full_r) / (no_r - full_r);
}

// --------------------------------------------------------------------------------------------- implementacao do sorteio
template <class R> PsfPick psf_pick(const Psf& p, int& seq, R&& rnd01) {
    PsfPick out;
    if (p.samples.empty()) return out;
    const int n = static_cast<int>(p.samples.size());
    int i;
    if (p.sequencing == 2 && n > 1) {
        i = static_cast<int>(rnd01() * static_cast<float>(n - 1));
        if (i >= n - 1) i = n - 2;
        if (seq >= 0 && i >= seq) ++i;           // nunca o mesmo duas vezes seguidas
    } else i = (seq + 1) % n;
    seq = i;
    const PsfSample& s = p.samples[static_cast<std::size_t>(i)];
    auto spread = [&](int base, int r) { return static_cast<float>(base) + (rnd01() * 2.f - 1.f) * static_cast<float>(r); };
    float v = spread(s.base_volume, s.random_volume);
    v = v < 0.f ? 0.f : v > 100.f ? 100.f : v;
    float pt = spread(s.base_pitch, s.random_pitch);
    pt = pt < 10.f ? 10.f : pt > 400.f ? 400.f : pt;
    out.wav = s.wav;
    out.volume = v / 100.f;
    out.pitch = pt / 100.f;
    out.delay_s = (static_cast<float>(s.base_offset) + rnd01() * static_cast<float>(s.random_offset)) / 1000.f;
    return out;
}

}  // namespace f3v
