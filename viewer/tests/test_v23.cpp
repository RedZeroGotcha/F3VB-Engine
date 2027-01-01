// v23: testes do som (leitura dos .psf/.gsf/.gls/.pce/.sco, sorteio dos presets, ganho pela distancia) e das vozes novas do mixer
// (pitch, pan, laco, atraso, parar). Textos sinteticos no MESMO formato dos arquivos da demo (regra CLEANROOM: nenhum arquivo do jogo).
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "audio_mix.h"
#include "sound_data.h"

using namespace f3v;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static const char* kPsf =
    "//////////\r\n// FO3 Sound File\r\n//////////\r\n\r\n// Preset Settings\r\nPlaySequencing      2\r\nFullSoundRadius     12\r\nNoSoundRadius       25\r\n\r\n"
    "// List of all samples in this preset\r\nA_01.wav\r\n{\r\n    // Preset Info\r\n    BaseVolume      100\r\n    RandomVolume    10\r\n    BasePitch       95\r\n"
    "    RandomPitch     10\r\n    BaseOffset      300\r\n    RandomOffset    10000\r\n}\r\nA_02.wav\r\n{\r\n    BaseVolume      80\r\n    RandomVolume    0\r\n"
    "    BasePitch       100\r\n    RandomPitch     0\r\n    BaseOffset      0\r\n    RandomOffset    0\r\n}\r\nA_03.wav\r\n{\r\n    BaseVolume 50\r\n}\r\n";
static const char* kGsf = "// Group Settings\r\nMaxSounds          5\r\nDuckInTime         100\r\nDuckOutTime        200\r\nVolumeAdjust       90\r\nPitchAdjust        100\r\n"
                          "FullSoundRadius    40\r\nNoSoundRadius      60\r\nMaxDucking         20\r\n\r\n// List of all presets in this group\r\nPresets\r\n{\r\n    footstep01.psf\r\n}\r\n";
static const char* kGls = "3\r\nSfx01.gsf\r\nDialog.gsf\r\nMusic.gsf\r\n\tGrp1\tGrp2\tGrp3\r\nGrp1\t0\t0\t0\r\nGrp2\t1\t0\t0\r\nGrp3\t0\t0\t0\r\n";
static const char* kPce = "MA1\r\n3\r\nEndings\r\n{\r\n\t1\r\n}\r\nStingers\r\n{\r\n\t0\r\n}\r\nJumps\r\n{\r\n\t// Number of jumps.\r\n\t0\r\n}\r\n\t\r\nSong\r\n{\r\n"
                          "\t//Segment\t//Endings\r\nstart\tMA1_A1\t\tMA1_END\r\n\tMA1_A2\t\tMA1_END\r\nloop\tMA1_A3\t\tMA1_END\r\n\t\r\n}\r\n";

static void test_parsers() {
    std::string err;
    Psf p;
    CHECK(parse_psf(kPsf, p, err));
    CHECK(p.sequencing == 2 && p.full_radius == 12.f && p.no_radius == 25.f && p.samples.size() == 3);
    CHECK(p.samples[0].wav == "A_01.wav" && p.samples[0].base_volume == 100 && p.samples[0].random_volume == 10 && p.samples[0].base_pitch == 95);
    CHECK(p.samples[0].base_offset == 300 && p.samples[0].random_offset == 10000 && p.samples[1].base_volume == 80);
    CHECK(p.samples[2].base_volume == 50 && p.samples[2].base_pitch == 100);          // campos que faltam: padrao
    Psf bad;
    CHECK(!parse_psf("PlaySequencing 0\r\n", bad, err) && !err.empty());
    Gsf g;
    CHECK(parse_gsf(kGsf, g, err));
    CHECK(g.max_sounds == 5 && g.duck_in_ms == 100 && g.duck_out_ms == 200 && g.volume_adjust == 90 && g.max_ducking == 20);
    CHECK(g.presets.size() == 1 && g.presets[0] == "footstep01");
    Gls l;
    CHECK(parse_gls(kGls, l, err));
    CHECK(l.groups.size() == 3 && l.groups[1] == "Dialog" && l.duck.size() == 3 && l.duck[1][0] == 1 && l.duck[0][1] == 0);
    Pce m;
    CHECK(parse_pce(kPce, m, err));
    CHECK(m.name == "MA1" && m.segments.size() == 3 && m.segments[0].start && m.segments[2].loop && m.segments[2].ending == "MA1_END");
    std::vector<std::string> intro; std::string loop, ending;
    m.plan(intro, loop, ending);
    CHECK(intro.size() == 2 && intro[0] == "MA1_A1" && intro[1] == "MA1_A2" && loop == "MA1_A3" && ending == "MA1_END");
    std::vector<std::string> pieces;
    CHECK(parse_sco("Giants\r\nsegments.h\r\nMA1_PS2.pce\r\nMA2_PS2.pce\r\n", pieces, err) && pieces.size() == 2 && pieces[1] == "MA2_PS2");
}

static void test_pick() {
    std::string err;
    Psf p;
    parse_psf(kPsf, p, err);
    unsigned st = 1;
    auto rnd = [&st] { st = st * 1103515245u + 12345u; return static_cast<float>((st >> 8) & 0xFFFF) / 65536.f; };
    int seq = -1, last = -1, same = 0, counts[3] = {0, 0, 0};
    for (int i = 0; i < 3000; ++i) {
        const PsfPick k = psf_pick(p, seq, rnd);
        if (seq == last) ++same;
        last = seq;
        ++counts[seq];
        if (seq == 0) {
            CHECK(k.volume >= 0.9f - 1e-4f && k.volume <= 1.f + 1e-4f);              // 100 +- 10, limitado a 100
            CHECK(k.pitch >= 0.85f - 1e-4f && k.pitch <= 1.05f + 1e-4f);
            CHECK(k.delay_s >= 0.3f - 1e-4f && k.delay_s <= 10.3f + 1e-4f);
        } else if (seq == 1) CHECK(std::fabs(k.volume - 0.8f) < 1e-4f && std::fabs(k.pitch - 1.f) < 1e-4f && k.delay_s == 0.f);
    }
    CHECK(same == 0);                                                                  // sorteio (2) nunca repete o ultimo
    CHECK(counts[0] > 800 && counts[1] > 800 && counts[2] > 800);
    p.sequencing = 0;                                                                  // em ordem
    seq = -1;
    CHECK(psf_pick(p, seq, rnd).wav == "A_01.wav" && psf_pick(p, seq, rnd).wav == "A_02.wav" && psf_pick(p, seq, rnd).wav == "A_03.wav" && psf_pick(p, seq, rnd).wav == "A_01.wav");
    CHECK(psf_gain(5, 12, 25) == 1.f && psf_gain(25, 12, 25) == 0.f && std::fabs(psf_gain(18.5f, 12, 25) - 0.5f) < 1e-5f && psf_gain(100, 12, 25) == 0.f);
}

static void test_voices() {
    auto s = std::make_shared<Sound>();
    s->pcm.assign(2 * 1000, 0);
    for (int i = 0; i < 1000; ++i) { s->pcm[2 * i] = 10000; s->pcm[2 * i + 1] = 10000; }   // 1000 quadros constantes
    Mixer m;
    m.set_volumes(1, 1, 1, 1);
    std::vector<std::int16_t> out(2 * 512);
    // pan todo a direita: esquerda ~0
    Mixer::VoiceParams p; p.pan = 1.f; p.volume = 0.5f;
    const int id = m.play_voice(s, p);
    CHECK(id > 0 && m.voice_alive(id));
    m.mix(out.data(), 512);
    CHECK(std::abs(out[200]) < 50 && out[201] > 6000);
    // pitch 2: 1000 quadros acabam em ~500
    m.stop_voice(id);
    CHECK(!m.voice_alive(id));
    p = Mixer::VoiceParams{}; p.pitch = 2.f;
    const int id2 = m.play_voice(s, p);
    m.mix(out.data(), 512);
    CHECK(out[2 * 400] > 9000 && out[2 * 505] == 0);
    m.mix(out.data(), 512);
    CHECK(!m.voice_alive(id2));
    // laco: continua depois do fim
    p = Mixer::VoiceParams{}; p.loop = true;
    const int id3 = m.play_voice(s, p);
    for (int k = 0; k < 6; ++k) m.mix(out.data(), 512);
    CHECK(m.voice_alive(id3) && out[600] > 9000);
    // volume novo com rampa (sem degrau): o primeiro quadro do bloco ainda perto do antigo
    CHECK(m.set_voice(id3, 0.f, 0.f));
    m.mix(out.data(), 512);
    CHECK(out[0] > 9000 && std::abs(out[2 * 511]) < 100);
    m.stop_voice(id3);
    // atraso: silencio antes
    p = Mixer::VoiceParams{}; p.delay = 300.f / kMixRate;
    m.play_voice(s, p);
    m.mix(out.data(), 512);
    CHECK(out[2 * 100] == 0 && out[2 * 400] > 9000);
    // categoria ambiente segue o volume de ambiente
    m.stop_all();
    m.set_volumes(1, 1, 1, 0);
    p = Mixer::VoiceParams{}; p.cat = 1;
    m.play_voice(s, p);
    m.mix(out.data(), 512);
    CHECK(out[200] == 0);
}

int main() {
    test_parsers();
    test_pick();
    test_voices();
    if (fails == 0) std::puts("v23 tests OK");
    return fails ? 1 : 0;
}
