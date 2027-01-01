/*
 * F3VB Engine v23 - decodificador Bink 1 (os videos .mve da demo do Van Buren sao Bink "BIKi", 640x320, 15 qps, audio Bink DCT).
 *
 * PORTE para C++ do decodificador do FFmpeg 6.1.1 (libavformat/bink.c, libavcodec/bink.c, binkdsp.c, binkaudio.c):
 *   Bink demuxer   Copyright (c) 2008-2010 Peter Ross, (c) 2009 Daniel Verkamp
 *   Bink video     Copyright (c) 2009 Konstantin Shishkov, (C) 2011 Peter Ross
 *   Bink audio     Copyright (c) 2007-2011 Peter Ross, (c) 2009 Daniel Verkamp
 * Licenca: GNU LGPL 2.1 ou posterior (a mesma do FFmpeg). O texto da licenca esta em third_party/ffmpeg-bink/COPYING.LGPLv2.1 e o codigo-fonte
 * vai junto do projeto. Mudancas do F3VB: sem as estruturas do FFmpeg (AVFrame, VLC, av_tx); leitor de bits, Huffman de 4 bits e a
 * DCT-III do audio escritos aqui; so as versoes de Bink depois da 'b' (a demo e 'i'); sem alfa (a demo nao tem).
 *
 * Para que serve: no Linux e no Android nao ha binkw32.dll; na primeira vez o jogo converte os videos para o formato proprio .f3v
 * (video_convert.cpp) usando este decodificador, e depois toca o .f3v.
 */
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace f3v { namespace bink {

struct Info {
    std::uint32_t width = 0, height = 0, frames = 0, fps_num = 0, fps_den = 1;
    char revision = 0;                     // 'i' na demo
    std::uint32_t flags = 0;
    bool has_audio = false;
    std::uint32_t sample_rate = 0;
    int channels = 0;
    bool audio_dct = false;
};

// Um arquivo Bink inteiro na memoria: cabecalho, indice de quadros e, por quadro, o pacote de audio (faixa 0) e o de video.
class File {
public:
    bool open(const std::vector<std::uint8_t>& data, std::string& err);
    const Info& info() const { return info_; }
    // pacote do quadro i: audio (pode faltar) e video
    bool packet(std::uint32_t i, const std::uint8_t*& audio, std::size_t& audio_size, const std::uint8_t*& video, std::size_t& video_size) const;
private:
    const std::vector<std::uint8_t>* data_ = nullptr;
    Info info_;
    std::vector<std::uint32_t> pos_;       // inicio de cada quadro (+1 = fim)
    std::uint32_t num_tracks_ = 0;
};

// Video: quadros YUV 4:2:0 (Y w x h, U e V w/2 x h/2), cada um a partir do anterior.
class Video {
public:
    bool init(const Info& in, std::string& err);
    bool decode(const std::uint8_t* pkt, std::size_t size, std::string& err);
    const std::uint8_t* plane(int p) const { return cur_[p].data(); }
    int stride(int p) const { return p == 0 ? static_cast<int>(w_[0]) : static_cast<int>(w_[1]); }
    std::uint32_t width() const { return width_; }
    std::uint32_t height() const { return height_; }
    // converte o quadro atual para RGBA (BT.601, faixa de TV como o FFmpeg marca a demo)
    void to_rgba(std::vector<std::uint8_t>& out) const;
private:
    struct Impl;
    std::uint32_t width_ = 0, height_ = 0;
    std::uint32_t w_[2] = {0, 0}, h_[2] = {0, 0};     // tamanho alinhado a 8 (luma) e 16/2 (croma) das planilhas
    std::vector<std::uint8_t> cur_[3], last_[3];
    char version_ = 0;
    bool swap_planes_ = false;
    bool first_ = true;
    std::vector<std::uint8_t> bundle_mem_;
    bool decode_plane(class BitReader& gb, int plane_idx, bool chroma, std::string& err);
};

// Audio Bink DCT (o da demo do Van Buren) e RDFT (v24.2, os .bik do Fallout Tactics): devolve amostras float intercaladas (L, R).
class Audio {
public:
    bool init(const Info& in, std::string& err);
    // um pacote pode ter varios blocos; cada bloco da (frame_len - overlap) amostras por canal
    bool decode(const std::uint8_t* pkt, std::size_t size, std::vector<float>& out_interleaved, std::string& err);
    int channels() const { return channels_; }
    std::uint32_t rate() const { return rate_; }
private:
    bool decode_block(class BitReader& gb, std::vector<float>& out);
    int channels_ = 0, chn_ = 0;           // chn_: canais do transformador (RDFT = 1, intercalado)
    std::uint32_t rate_ = 0;
    int frame_len_ = 0, overlap_len_ = 0, num_bands_ = 0;
    bool dct_ = true, first_ = true;
    float root_ = 0;
    unsigned bands_[26] = {};
    float quant_table_[96] = {};
    std::vector<float> previous_[2];
    std::vector<float> cos_;               // tabela da DCT-III
};

}}  // namespace f3v::bink
