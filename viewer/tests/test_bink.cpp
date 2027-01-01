// v23: teste do decodificador Bink (porte do FFmpeg) e do formato .f3v.
//   test_bink <arquivo.mve> [referencia.bgra] [referencia.s16]
// 1) converte o .mve para .f3v (pasta temporaria); 2) le o .f3v de volta e confere cabecalho, quadros e audio;
// 3) se der as referencias (geradas pelo proprio FFmpeg:  ffmpeg -i X.mve -sws_flags neighbor+accurate_rnd+full_chroma_int -f rawvideo -pix_fmt bgra ref.bgra -f s16le -ac 2 ref.s16),
//    compara quadro a quadro (diferenca media por canal; com neighbor o FFmpeg usa o mesmo croma sem filtro que o F3VB) e o audio.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <iterator>
#include <fstream>
#include <string>
#include <vector>

#include "video_f3v.h"

using namespace f3v;

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("uso: test_bink <arq.mve> [ref.bgra] [ref.s16]\n"); return 2; }
    const std::string mve = argv[1];
    const std::string out = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp") + "/test_bink.f3v";
    int bad = 0;
    auto t0 = std::chrono::steady_clock::now();
    std::string err;
    if (!convert_bink_to_f3v(mve, out, err)) { std::printf("FALHA conversao: %s\n", err.c_str()); return 1; }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("conversao: %.2f s\n", secs);
    if (!f3v_up_to_date(out, mve)) { std::printf("FALHA: f3v_up_to_date\n"); ++bad; }
    F3vReader r;
    if (!r.open(out, err)) { std::printf("FALHA abrir: %s\n", err.c_str()); return 1; }
    const F3vHeader& h = r.header();
    std::printf(".f3v: %ux%u, %u quadros, %.3f qps, audio %u Hz x %u, %u amostras\n", h.width, h.height, h.frames,
                static_cast<double>(h.fps_num) / h.fps_den, h.audio_rate, h.audio_channels, h.audio_frames);
    std::FILE* ref = argc > 2 ? std::fopen(argv[2], "rb") : nullptr;
    std::vector<std::uint8_t> fr, rf(static_cast<std::size_t>(h.width) * h.height * 4);
    double worst = 0;
    std::uint32_t n = 0;
    while (r.next_bgra(fr)) {
        ++n;
        if (ref) {
            if (std::fread(rf.data(), 1, rf.size(), ref) != rf.size()) { std::printf("FALHA: referencia acabou no quadro %u\n", n); ++bad; break; }
            double sum = 0;
            for (std::size_t i = 0; i < fr.size(); ++i) if ((i & 3) != 3) sum += std::abs(static_cast<int>(fr[i]) - static_cast<int>(rf[i]));
            const double mean = sum / (fr.size() / 4 * 3);
            if (mean > worst) worst = mean;
        }
    }
    if (n != h.frames) { std::printf("FALHA: %u de %u quadros lidos\n", n, h.frames); ++bad; }
    if (ref) {
        std::fclose(ref);
        std::printf("video vs FFmpeg: pior diferenca media %.3f (de 255) por canal\n", worst);
        if (worst > 1.0) { std::printf("FALHA: video diferente do FFmpeg\n"); ++bad; }
    }
    std::vector<std::int16_t> pcm;
    if (h.audio_channels && !r.read_audio(pcm)) { std::printf("FALHA: audio\n"); ++bad; }
    if (argc > 3) {
        std::ifstream f(argv[3], std::ios::binary);
        std::vector<char> raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        const std::size_t m = raw.size() / 2;
        int maxd = 0;
        for (std::size_t i = 0; i < std::min(m, pcm.size()); ++i) {
            std::int16_t v; std::memcpy(&v, &raw[i * 2], 2);
            maxd = std::max(maxd, std::abs(v - pcm[i]));
        }
        std::printf("audio vs FFmpeg: %zu x %zu amostras, maior diferenca %d\n", pcm.size(), m, maxd);
        if (m != pcm.size() || maxd > 2) { std::printf("FALHA: audio diferente do FFmpeg\n"); ++bad; }
    }
    std::remove(out.c_str());
    std::printf(bad ? "RESULTADO: %d falha(s)\n" : "RESULTADO: OK\n", bad);
    return bad ? 1 : 0;
}
