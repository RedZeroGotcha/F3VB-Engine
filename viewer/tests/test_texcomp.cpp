// v23.3: teste da compressao de texturas (texcomp.*): BC1, BC3 e ASTC 4x4 com as texturas DE VERDADE da demo.
//   test_texcomp <pasta da demo> [pasta de saida]
// Para cada textura: codifica, decodifica com o decodificador daqui e mede o PSNR (qualidade) e o tempo. Com a pasta de saida,
// grava os blocos (.bc1/.bc3/.astc) e a imagem original (.rgba) para conferir com um decodificador independente
// (tools/py/conferir_texcomp.py usa o texture2ddecoder, so na conferencia; nada disso entra no jogo).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>

#include "image.h"
#include "texcomp.h"
#include "vfs.h"

using namespace f3v;

static int g_fail = 0;
static void check(bool ok, const std::string& what) { std::printf("[%s] %s\n", ok ? "OK" : "FALHA", what.c_str()); if (!ok) ++g_fail; }

static double psnr(const Image& a, const Image& b, bool alpha) {
    double se = 0; std::size_t n = 0;
    for (std::size_t i = 0; i < a.rgba.size(); ++i) {
        if (!alpha && i % 4 == 3) continue;
        const double d = static_cast<double>(a.rgba[i]) - b.rgba[i]; se += d * d; ++n;
    }
    if (se == 0) return 99.0;
    return 10.0 * std::log10(255.0 * 255.0 / (se / static_cast<double>(n)));
}

static void save(const std::string& p, const std::vector<std::uint8_t>& d) { std::ofstream f(p, std::ios::binary); f.write(reinterpret_cast<const char*>(d.data()), static_cast<std::streamsize>(d.size())); }

int main(int argc, char** argv) {
    // 1. imagens sinteticas: constante, gradiente, alfa recortado, tamanhos que nao sao multiplos de 4
    {
        Image g; g.w = 13; g.h = 7; g.rgba.resize(13 * 7 * 4);
        for (int y = 0; y < 7; ++y) for (int x = 0; x < 13; ++x) { std::uint8_t* p = &g.rgba[static_cast<std::size_t>(y * 13 + x) * 4]; p[0] = static_cast<std::uint8_t>(x * 19); p[1] = static_cast<std::uint8_t>(255 - x * 15); p[2] = static_cast<std::uint8_t>(40 + y * 3); p[3] = 255; }
        for (TexCodec c : {TexCodec::BC1, TexCodec::BC3, TexCodec::ASTC4x4}) {
            std::vector<std::uint8_t> enc; Image dec;
            const bool ok = encode_texture(c, g, enc) && enc.size() == tex_codec_bytes(c, 13, 7) && decode_texture(c, enc.data(), 13, 7, dec);
            const double q = ok ? psnr(g, dec, false) : 0;
            char b[160]; std::snprintf(b, sizeof b, "%s degrade 13x7 (nao multiplo de 4): %zu bytes, PSNR %.1f dB", tex_codec_name(c), enc.size(), q);
            check(ok && q > 33.0, b);
        }
        Image k; k.w = k.h = 8; k.rgba.assign(8 * 8 * 4, 0);
        for (std::size_t i = 0; i < k.rgba.size(); i += 4) { k.rgba[i] = 200; k.rgba[i + 1] = 100; k.rgba[i + 2] = 50; k.rgba[i + 3] = (i / 4) % 3 ? 255 : 0; }
        for (TexCodec c : {TexCodec::BC3, TexCodec::ASTC4x4}) {
            std::vector<std::uint8_t> enc; Image dec; encode_texture(c, k, enc); decode_texture(c, enc.data(), 8, 8, dec);
            int bad = 0; for (std::size_t i = 3; i < k.rgba.size(); i += 4) if (std::abs(static_cast<int>(dec.rgba[i]) - k.rgba[i]) > 2) ++bad;
            check(bad == 0, std::string(tex_codec_name(c)) + ": alfa recortado (0/255) preservado nos 64 pixels");
        }
        Image u; u.w = u.h = 4; u.rgba.assign(64, 0); for (std::size_t i = 0; i < 64; i += 4) { u.rgba[i] = 10; u.rgba[i + 1] = 220; u.rgba[i + 2] = 30; u.rgba[i + 3] = 255; }
        std::vector<std::uint8_t> enc; Image dec; encode_astc4x4(u, enc); decode_astc4x4(enc.data(), 4, 4, dec);
        check(psnr(u, dec, true) > 45.0, "ASTC: bloco de cor unica sai igual");
    }
    if (argc < 2) { std::printf("(sem a pasta da demo: so os testes sinteticos)\n%s\n", g_fail ? "RESULTADO: FALHA" : "RESULTADO: OK"); return g_fail ? 1 : 0; }

    // 2. as texturas da demo
    Vfs vfs; std::string err;
    if (!vfs.open_demo(argv[1], err)) { std::printf("demo: %s\n", err.c_str()); return 2; }
    const std::string out = argc > 2 ? argv[2] : "";
    int n = 0, nalpha = 0; double worst[4] = {99, 99, 99, 99}, sum[4] = {0, 0, 0, 0}; double ms[4] = {0, 0, 0, 0};
    std::size_t bytes_rgba = 0, bytes_bc = 0, bytes_astc = 0; std::size_t pixels = 0;
    std::string worst_name[4];
    for (const ResEntry* e : vfs.list(RT_TGA)) {
        std::vector<std::uint8_t> d; Image img;
        if (!vfs.read(*e, d, err) || !decode_image(d.data(), d.size(), img, err) || img.w < 4 || img.h < 4) continue;
        const bool alpha = image_has_alpha(img);
        ++n; if (alpha) ++nalpha; pixels += static_cast<std::size_t>(img.w) * static_cast<std::size_t>(img.h);
        bytes_rgba += img.rgba.size();
        const TexCodec bc = alpha ? TexCodec::BC3 : TexCodec::BC1;
        for (TexCodec c : {bc, TexCodec::ASTC4x4}) {
            const auto t0 = std::chrono::steady_clock::now();
            std::vector<std::uint8_t> enc; encode_texture(c, img, enc);
            ms[static_cast<int>(c)] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            Image dec; decode_texture(c, enc.data(), static_cast<int>(img.w), static_cast<int>(img.h), dec);
            const double q = psnr(img, dec, alpha);
            const int k = static_cast<int>(c);
            sum[k] += q; if (q < worst[k]) { worst[k] = q; worst_name[k] = e->name; }
            (c == TexCodec::ASTC4x4 ? bytes_astc : bytes_bc) += enc.size();
            if (!out.empty() && n <= 40) {
                save(out + "/" + std::to_string(n) + "_" + std::to_string(img.w) + "x" + std::to_string(img.h) + (c == TexCodec::ASTC4x4 ? ".astc" : c == TexCodec::BC1 ? ".bc1" : ".bc3"), enc);
                save(out + "/" + std::to_string(n) + "_" + std::to_string(img.w) + "x" + std::to_string(img.h) + ".rgba", img.rgba);
                save(out + "/" + std::to_string(n) + "_" + std::to_string(img.w) + "x" + std::to_string(img.h) + (c == TexCodec::ASTC4x4 ? ".astc" : c == TexCodec::BC1 ? ".bc1" : ".bc3") + ".dec", dec.rgba);
            }
        }
    }
    std::printf("texturas da demo: %d (%d com alfa), %.1f milhoes de pixels\n", n, nalpha, static_cast<double>(pixels) / 1e6);
    const int nb = n - nalpha;
    char b[256];
    std::snprintf(b, sizeof b, "BC1 (opacas): PSNR medio %.1f dB, pior %.1f dB (%s), %.0f ms no total", nb ? sum[1] / nb : 0, worst[1], worst_name[1].c_str(), ms[1]);
    check(nb > 0 && sum[1] / nb > 35.0, b);
    std::snprintf(b, sizeof b, "BC3 (com alfa): PSNR medio %.1f dB, pior %.1f dB (%s), %.0f ms no total", nalpha ? sum[2] / nalpha : 0, worst[2], worst_name[2].c_str(), ms[2]);
    check(nalpha == 0 || sum[2] / nalpha > 30.0, b);
    std::snprintf(b, sizeof b, "ASTC 4x4: PSNR medio %.1f dB, pior %.1f dB (%s), %.0f ms no total", n ? sum[3] / n : 0, worst[3], worst_name[3].c_str(), ms[3]);
    check(n > 0 && sum[3] / n > 38.0, b);
    std::snprintf(b, sizeof b, "memoria das texturas: RGBA8 %.1f MB -> BCn %.1f MB, ASTC %.1f MB", static_cast<double>(bytes_rgba) / 1048576.0, static_cast<double>(bytes_bc) / 1048576.0, static_cast<double>(bytes_astc) / 1048576.0);
    check(static_cast<double>(bytes_astc) <= static_cast<double>(bytes_rgba) / 4.0 * 1.05 && bytes_bc < bytes_astc, b);
    std::printf("%s\n", g_fail ? "RESULTADO: FALHA" : "RESULTADO: OK");
    return g_fail ? 1 : 0;
}
