// v23.3: compressao de texturas feita pelo proprio F3VB (sem biblioteca de fora), na hora de subir a textura para a placa.
//
// A demo guarda as texturas em TGA SEM compressao (os nomes citam .dds, mas o conteudo e TGA_Image: vfs.cpp). Ate o v23.2 tudo subia
// como RGBA8 (4 bytes por pixel). Agora, conforme a placa:
//   - PC (OpenGL 4.6 / Vulkan / Direct3D 12): BCn  -> BC1 (DXT1, 0,5 byte/pixel) nas opacas e BC3 (DXT5, 1 byte/pixel) nas com alfa;
//   - Android (OpenGL ES 3.2 / Vulkan): ASTC 4x4 (1 byte/pixel), o formato que TODAS as GPUs Android tem (Adreno, Mali, PowerVR,
//     Xclipse, Immortalis: o ASTC LDR e obrigatorio no OpenGL ES 3.2 e o BCn quase nunca existe nelas).
//   - Sem suporte (ou TextureCompression=Off no F3VB.ini): RGBA8 como antes.
// Os codificadores sao simples e rapidos (eixo principal do bloco + minimos quadrados), feitos para rodar no carregamento do mapa.
//
// ASTC 4x4 aqui usa so dois modos de bloco, os dois sem trits/quints (ISE so de bits), particao unica, plano unico:
//   - opaco:   CEM 8  (RGB direto, 6 valores de 8 bits)  + grade 4x4 de pesos de 3 bits (8 niveis)  = modo 0x053
//   - com alfa: CEM 12 (RGBA direto, 8 valores de 8 bits) + grade 4x4 de pesos de 2 bits (4 niveis) = modo 0x042
// (a especificacao: Khronos Data Format Specification 1.3, cap. "ASTC Compressed Texture Image Formats").
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "f3tex.h"

namespace f3v {

enum class TexCodec { RGBA8 = 0, BC1 = 1, BC3 = 2, ASTC4x4 = 3 };

const char* tex_codec_name(TexCodec c);
bool image_has_alpha(const Image& img);                  // algum pixel com alfa < 255
std::size_t tex_codec_bytes(TexCodec c, int w, int h);  // tamanho de um nivel (blocos 4x4 de 8 ou 16 bytes)

// codifica a imagem inteira (RGBA8, linhas de cima para baixo como o Image); w/h quaisquer (o ultimo bloco repete a borda)
void encode_bc1(const Image& img, std::vector<std::uint8_t>& out);
void encode_bc3(const Image& img, std::vector<std::uint8_t>& out);
void encode_astc4x4(const Image& img, std::vector<std::uint8_t>& out);
bool encode_texture(TexCodec c, const Image& img, std::vector<std::uint8_t>& out);

// decodificadores (para os testes e para conferir: so os modos que os codificadores acima produzem, no caso do ASTC)
bool decode_bc1(const std::uint8_t* data, int w, int h, Image& out);
bool decode_bc3(const std::uint8_t* data, int w, int h, Image& out);
bool decode_astc4x4(const std::uint8_t* data, int w, int h, Image& out);   // so os 2 modos daqui; outro modo = false
bool decode_texture(TexCodec c, const std::uint8_t* data, int w, int h, Image& out);

}  // namespace f3v
