// v23: formato de video proprio do F3VB (.f3v) e o conversor Bink -> .f3v.
//
// Por que existe: os videos da demo (Movies\IPlogo.mve e BISlogo.mve) sao Bink 1. No Windows quem toca e a binkw32.dll da propria
// demo (pelo ajudante de 32 bits). No Linux e no Android nao ha essa DLL, entao na PRIMEIRA vez que o jogo abre ele decodifica cada
// .mve com o porte do decodificador do FFmpeg (bink/bink_decoder.*) e grava um .f3v na pasta de dados do jogo (cache_videos/).
// Nas outras vezes toca direto o .f3v, sem decodificar Bink de novo. Se o .mve mudar (tamanho diferente), converte de novo.
//
// Layout do .f3v (little-endian):
//   "F3VBMOV1"                          8 bytes
//   u32 versao (1), largura, altura, quadros, fps_num, fps_den, taxa_audio, canais_audio, amostras_audio (por canal), reservado
//   u64 tamanho do .mve de origem, u64 posicao do audio, u64 posicao do indice
//   quadros: para cada um, as 3 planilhas YUV 4:2:0 (Y LxA, U e V L/2 x A/2) codificadas como diferenca do quadro anterior:
//            byte op < 0x80 -> pula op+1 bytes (iguais ao quadro anterior); op >= 0x80 -> seguem op-0x7F bytes novos
//            (o primeiro quadro e comparado com uma imagem preta: Y=16, U=V=128)
//   audio:   PCM int16 intercalado (L, R), na taxa original do video
//   indice:  u64 inicio de cada quadro + u64 fim do ultimo
#pragma once
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace f3v {

struct F3vHeader {
    std::uint32_t width = 0, height = 0, frames = 0, fps_num = 0, fps_den = 1;
    std::uint32_t audio_rate = 0, audio_channels = 0, audio_frames = 0;
    std::uint64_t src_size = 0, audio_pos = 0, index_pos = 0;
};

// Converte um .mve (Bink 1) para .f3v. progress(0..1) e chamado a cada quadro (pode ser vazio). Grava num .tmp e renomeia no fim.
bool convert_bink_to_f3v(const std::string& mve, const std::string& out, std::string& err,
                         const std::function<void(float)>& progress = nullptr);

// O .f3v existe e foi feito a partir deste .mve (mesmo tamanho)?
bool f3v_up_to_date(const std::string& f3v, const std::string& mve);

class F3vReader {
public:
    ~F3vReader() { close(); }
    bool open(const std::string& path, std::string& err);
    void close();
    const F3vHeader& header() const { return h_; }
    // decodifica o proximo quadro em BGRA (linha de cima primeiro). false no fim ou erro.
    bool next_bgra(std::vector<std::uint8_t>& out);
    std::uint32_t position() const { return next_; }
    // le o audio inteiro (int16 intercalado)
    bool read_audio(std::vector<std::int16_t>& out);
private:
    std::FILE* f_ = nullptr;
    F3vHeader h_;
    std::vector<std::uint64_t> index_;
    std::vector<std::uint8_t> plane_[3], buf_;
    std::uint32_t next_ = 0;
};

// YUV 4:2:0 (faixa de TV, BT.601, como o FFmpeg marca o Bink) -> BGRA
void yuv420_to_bgra(const std::uint8_t* y, int ys, const std::uint8_t* u, const std::uint8_t* v, int cs, int w, int h, std::uint8_t* out);

}  // namespace f3v
