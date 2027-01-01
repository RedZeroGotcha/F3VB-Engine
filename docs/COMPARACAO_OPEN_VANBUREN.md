# F3VB v22.3 × open-vanburen 0.1.0: "Play" e "Game logic"

Comparação feita lendo o README e os documentos do open-vanburen (OVB, MIT) e o código dele (`src/game/world.cpp`),
item por item da seção "Status" dele. **=** igual, **+** o F3VB tem mais, **−** o F3VB tem menos.

## Game logic
| Item do OVB | OVB | F3VB v22.3 | |
|---|---|---|---|
| Scripts das entidades e dos diálogos numa VM | 109 natives | VM própria (`src/amx`) + mundo (`world_rt`): todas as natives que os 83 `.amx` usam | = (v22.2 adaptou a tabela dele) |
| Diálogo | sim | sim, com retrato e cabeça 3D falando | + |
| Diário (journal) | sim | `OpenTask`/`AddEntry`/`CloseTask` → Pip-Boy TASKS | = |
| Portas | sim | `OnOpen`/`OnClose`, trancas, abrir sozinha para NPCs | = |
| Containers | janela Container.gui com arrastar | janela `Container.int` do original, clique/arrastar, TAKE ALL, o resto guardado (e no save) | = (v22.3) |
| Perícias (skills) | `GetUsableSkills`/`UseSkill`, mensagem 2 → 3 | igual (adaptado) | = |
| Gerador, suporte de vida, eye bot | testados | sequência inteira testada (`test_world`): tranca → Security, gerador → Mechanics, computador → suporte de vida | = (v22.3) |
| Percepção, times, esquadrões, filas de ações | sim | sim (mesmas regras, marcadas como hipóteses) | = |
| Jogo salvo | não citado | espaços QUICKSAVE + 10, foto, data, tempo, vida, globais, diário, **estado de cada script**, personagens, containers | + |

## Play
| Item do OVB | OVB | F3VB v22.3 | |
|---|---|---|---|
| Clicar para andar (A*) | sim | sim, com X no destino, caminho parcial e desvio quando trava | = |
| Falar, usar, saquear | sim | sim (saquear corpos também) | = |
| Inventário e equipamento | sim, arrastar itens | sim (clique; arrastar com o container), **resistências** do GIAR em faixa; **v22.4:** peso (`GENT [5]`), dano pela munição (`GIAM`), pente | = |
| Combate | **por turnos** com pontos de ação | **tempo real** (decisão do autor) com AP, chance pela perícia, danos dos prototipos | diferente (de propósito) |
| Morte | sim | animação ou **ragdoll** (opcional) | + |
| Criação de personagem | **removida** | a tela original inteira | + |
| Vídeos de abertura | não | Bink pela `binkw32.dll` da demo | + |

## World / outros
| Item do OVB | OVB | F3VB v22.3 | |
|---|---|---|---|
| 38 mapas, luz, névoa de guerra | sim | sim | = |
| Telhados somem ao entrar no prédio | sim (`EMTR` tipo 6 + `EBTR`) | sim (v22.3; some na hora, o OVB esmaece em 0,45 s) | = |
| Efeitos `.vfx` (fogo, fumaça, raios, partículas) | sim (partículas, sprites, modelos, raios, rastros) | partículas e sprites (fogo, fumaça, poeira, névoa) + natives dos scripts; raios/rastros/modelos ainda não | **−** (parcial) |
| Personagens animados (Granny2 + Oodle0) | sim | sim, código próprio | = |
| Som posicional, emissores do mapa, música | OpenAL | mixer próprio (waveOut), sem dependências | = |
| Navegadores de mapas e de objetos (3.916 modelos + animações) | sim | sim, no menu principal (v22.2) | = |
| Dependências | SDL2, GLEW, FreeType, OpenAL | **nenhuma** | + |
| Plataformas | Linux | **o mesmo jogo** no Windows, no Linux (GLX ou OpenGL ES 3) e no Android (ES 3, toque) | + |

## O que foi trazido do OVB no v22.2 (adaptado, MIT)
- A tabela de natives e as regras do mundo (percepção, OnAttacked, ações, portas automáticas, relógio) → `world_rt`.
- O layout exato do `EEOV` (variáveis e itens de cada entidade) → `map_build.cpp`.
- As palavras do `GCRE` (time `[13]`, raça, gênero) → `proto.cpp`.
- O fluxo de perícias (`GetUsableSkills`, mensagem 2 → 3) → `world_rt` + `use_security_on`.
- O formato da tela dos navegadores (lista à esquerda, cena à direita, animações) → `game_main.cpp`.

## O que foi trazido do OVB no v22.3 (adaptado, MIT)
- O leitor `.veg` (`src/assets/vfx.cpp`) e as regras do tempo de execução dos efeitos (`tools/common/vfxrt.h`) → `vfx.cpp`.
- A ideia dos telhados por prédio (gatilho de prédio + altura de corte) → `map_split_roofs` + `hidden_buildings`.

## Próximos a trazer (v23)
Raios, rastros, modelos e luzes dos efeitos `.veg`; som dos efeitos (`.psf`); o esmaecer do telhado (0,45 s).

## Atualização v22.4
O dano das armas de munição vem do `GIAM` da munição (o `GIWP [1]` é o tipo da munição). Achado no F3VB conferindo com o print do original
(Cattle Prod 12-20, pente 20). O que falta comparado com o ORIGINAL (não só com o OVB) está em `docs/FALTA_NO_JOGO.md`.

## Atualização v23.2 (20/11/2026): entidades e scripts
A comparação completa de **entidades e scripts** (o que o open-vanburen resolveu, o que foi trazido e o que o F3VB estudou do zero) está
em **`docs/ANALISE_V23_2.md`, seção 11**.

Em resumo:
- **Trazido dele:** `OnOpen`/`OnClose` dos containers e a regra "o motor revida pela criatura com script que virou inimiga".
- **Estendido:** a ideia dos cães fora da percepção agora vale para todos os `00_Animals_*`.
- **Achado novo do F3VB** (ele não tinha):
  - a tabela de animações do `A_PlayAnim` lida do `F3.exe` (ele chuta 5 números);
  - os modos de ataque do `GWAM`;
  - o `ClearActions` que apagava a fila do próprio quadro;
  - janelas e barris como alvos;
  - a Percepção 0;
  - coiotes e radescorpiões.
