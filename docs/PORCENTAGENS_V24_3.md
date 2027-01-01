# Porcentagens do v24.3 (31/12/2026)

**"Medido"** saiu de teste ou contagem. **"Estimado"** é avaliação minha, e pode errar.
HIPÓTESE = número que o jogo original não mostra e que eu escolhi. Marcas no código: cerca de 40 no Van Buren e 40 no Tactics.

## Van Buren (a demo técnica)
| Área | v24.2 | v24.3 | Base | O que falta |
|---|---|---|---|---|
| Vídeos | 100% | **100%** | medido: 2 de 2 | — |
| Leitura dos arquivos | 99% | **99%** | medido: 7.044 de 7.044 abrem; `tokens.TOK` agora é usado | `.sav` do original |
| Scripts | 99% | **99%** | medido: 119 de 119 | Regras da engine que são HIPÓTESE |
| Diálogos | 98% | **98%** | medido: 40 de 40 | Loja com pessoa viva |
| Modelos 3D | 98% | **98%** | medido | — |
| Mapas e cenário | 97% | **97%** | medido: 38 abrem | — |
| Tutorial | 97% | **97%** | medido por teste, 4 de 5 tarefas | Partida inteira por uma pessoa |
| Sons e música | 95% | **95%** | medido: 113 de 113 abrem | Ouvir contra o original |
| Salvar e carregar | 92% | **97%** | estimado; ficha `.CRT` gravada | Gravar no formato exato do original |
| Interface | 90% | **94%** | estimado; notas e rede entraram | Mapa de área do original |
| Efeitos visuais | 89% | **95%** | medido: 347 de 347 tocam | Tamanho de gota e força da colisão são HIPÓTESE |
| Criação do personagem | 85% | **96%** | medido: 14 de 16 traços agem | Os outros 2 são sobre drogas, e a demo não tem nenhuma |
| Pip-Boy | 85% | **95%** | estimado | — |
| Animações | 85% | **96%** | medido: 32 de 33 papéis do jogador com arma na mão (1 deles carregado na hora); "deitar" só existe nos bichos | — |
| Itens | 80% | **93%** | medido: 51 de 51 armas com modo de ataque | Valores das armas sem dado no arquivo são HIPÓTESE |
| IA e comportamento | 88% | **89%** | estimado | Percepção é HIPÓTESE |
| Combate | 70% | **88%** | estimado | Medir as contas no `F3.exe` |
| Perícias em jogo | 60% | **85%** | estimado | Barter, Outdoorsman e Traps quase não têm uso na demo |
| Regras e números | 65% | **80%** | estimado | As marcas de HIPÓTESE continuam |
| Partida em rede | 0% | **85%** | medido: 14 de 14 passos com dois programas | Dois computadores de verdade, internet |

**Geral: 84% → 94%** (média simples das linhas). **15 de 20 áreas em 90% ou mais.** Abaixo: IA e comportamento (89%), Combate (88%), Perícias em jogo (85%), Regras e números (80%), Partida em rede (85%).

## Fallout Tactics
| Área | v24.2 | v24.3 | Base | O que falta |
|---|---|---|---|---|
| Fontes | 98% | **98%** | estimado | Acentos (v25) |
| Leitura dos arquivos | 97% | **98%** | medido; `.chr` e sons de ambiente entraram | `.sav` do original |
| Roteiros | 96% | **98%** | medido | — |
| Vídeos | 95% | **95%** | medido: 20 de 20 | — |
| Itens | 60% | **97%** | medido: 45 consumíveis, 22 armadilhas e 8 livros agem | — |
| Menus | 90% | **96%** | estimado; Multiplayer entrou | — |
| Efeitos visuais | 46% | **96%** | medido: 25 de 26; o que sobra não é citado em nenhum arquivo do jogo | — |
| Interface | 93% | **95%** | estimado; 49 telas | — |
| Salvar e carregar | 92% | **95%** | medido: 27 de 27 | — |
| Áudio | 85% | **94%** | medido: 652 sons de ambiente e música por missão | Ouvir contra o original |
| Mapa e sprites | 92% | **94%** | estimado; escadas e escuro entraram | Luz da noite medida |
| Animações | 85% | **92%** | estimado | Algumas transições |
| Modos de jogo | 65% | **90%** | estimado; 4 modos de rede | — |
| Campanha | 85% | **90%** | medido por análise: 58 de 58 finais, 34 de 35 objetivos (o outro o original nunca completa) | Alguém jogar do começo ao fim |
| Combate | 78% | **86%** | estimado | Medir crítico e feridas |
| Física e veículos | 70% | **85%** | estimado | Direção igual à do original |
| Partida em rede | 0% | **85%** | medido: partida inteira com dois programas | Dois computadores de verdade, internet |
| Valores e fórmulas | 80% | **82%** | estimado | As marcas de HIPÓTESE continuam |
| IA | 60% | **78%** | estimado | Pesos e tática de grupo do original |

**Geral: 77% → 92%** (média simples das linhas). **14 de 19 áreas em 90% ou mais.** Abaixo: Combate (86%), Física e veículos (85%), Partida em rede (85%), Valores e fórmulas (82%), IA (78%).

## Por que nem tudo passou de 90%
O que ficou abaixo é conta e comportamento que só dá para acertar **medindo no jogo original rodando**, ou jogando em aparelhos de verdade. Os dados não dizem.

## O que ninguém conferiu ainda
- Uma pessoa jogar a campanha do Tactics inteira. A análise mostra que todas as missões têm fim alcançável, mas não mede a dificuldade.
- Rede entre dois computadores.
- Android em aparelho: só a sintaxe do código foi checada.
- Som ouvido por alguém: a sandbox não tem alto-falante.
