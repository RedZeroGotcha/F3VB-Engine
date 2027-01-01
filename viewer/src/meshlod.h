// v24.1: versao com menos triangulos de uma malha, usando os MESMOS vertices (so a lista de indices muda, entao os ossos, as UVs e as
// normais continuam certos). Colapso de arestas pela metrica de erro quadrico (Garland e Heckbert, 1997), sempre para um dos vertices que ja
// existem. Borda aberta nunca se mexe; numa costura de UV/normal (varios vertices na mesma posicao) os dois lados andam juntos ou nada anda:
// a silhueta e a textura nao rasgam.
#pragma once
#include <cstdint>
#include <vector>
namespace f3v {
// pos: xyz por vertice. target: quantos triangulos deixar. O resultado pode ficar maior que isso (travas) mas nunca vazio nem invertido.
std::vector<std::uint32_t> simplify_mesh(const std::vector<float>& pos, const std::vector<std::uint32_t>& idx, std::size_t target);
}  // namespace f3v
