// v24.1: cache em disco das texturas ja comprimidas (ASTC 4x4 no Android, BC1/BC3 no PC). Comprimir e o que mais demora ao abrir um mapa
// num celular; da segunda vez em diante os blocos prontos vem do disco (e nem os mipmaps precisam ser refeitos).
// Um arquivo so (<pasta>/textures.f3tc), que so cresce por acrescimo. Cada registro:
//   "F3TC" | versao u32 | chave u64 | codec u32 | niveis u32 | soma u64 dos dados | por nivel: w u32, h u32, bytes u32 | dados
// Registro cortado (o jogo fechou no meio da gravacao) ou com a soma errada = ignorado e refeito. A chave sai do CONTEUDO da imagem:
// trocar uma textura por um mod gera outra chave.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "f3tex.h"

namespace f3v {
struct TexLevel { int w = 0, h = 0; std::vector<std::uint8_t> data; };
void texcache_open(const std::string& dir);              // "" = desligado
std::uint64_t texcache_key(const Image& img, int codec);
bool texcache_get(std::uint64_t key, int codec, std::vector<TexLevel>& out);
void texcache_put(std::uint64_t key, int codec, const std::vector<TexLevel>& levels);
struct TexCacheStats { std::size_t entries = 0, bytes = 0, hits = 0, misses = 0, bad = 0; };
TexCacheStats texcache_stats();
}  // namespace f3v
