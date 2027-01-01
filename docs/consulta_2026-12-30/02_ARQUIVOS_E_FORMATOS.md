# Arquivos e formatos (30/12/2026, F3VB v24.2)

**[lê]** lê e usa · **[parcial]** lê uma parte ou não usa tudo · **[não usa]** conhecido, mas sem uso · **[falta]** não decifrado

Detalhe campo a campo: `docs/specs/*.md` e `docs/FORMATOS_TACTICS.md`.

---
# Parte A: Van Buren

## A1. Os contêineres
| Arquivo | O que é | F3VB |
|---|---|---|
| `resource.rht` | Catálogo: nome, tipo, pacote e posição de cada recurso | [lê] 7.044 de 7.044 |
| `data\*.grp` | Pacotes com os recursos | [lê] 0 falhas em 559,3 MB |
| `English.stf` | Tabela de textos (3.281 entradas) | [lê] |
| `Movies\*.mve` | Vídeos. Apesar do nome, são **Bink 1**, não Interplay MVE | [lê] 2 de 2 |
| `Fonts\*.ttf` | Fontes TrueType | [lê] leitor próprio |

## A2. Os 27 tipos de recurso (contagem medida)
| Tipo | Qtd. | O que é | F3VB |
|---|---|---|---|
| `G3D_Model` (`.b3d`) | 3.916 | Modelos e pedaços de cenário | [lê] |
| `TGA_Image` | 1.653 | Texturas e imagens (39 são BMP por dentro) | [lê] |
| `GR2_Animation` | 448 | Animações Granny 2, compactadas com Oodle0 | [lê] leitor próprio |
| `INI_Config` | 125 | Configurações, dados das animações, globais dos scripts | [parcial] usa os que o jogo precisa |
| `VEG_Vfx` | 119 | Efeitos visuais (347 efeitos dentro) | [parcial] desenha 310 de 347 |
| `WAV_Audio` | 113 | Sons e música | [lê] 113 de 113 |
| `CRT_ENT_Critter` | 108 | Fichas de pessoas e criaturas | [lê] 106 de 108 na última contagem guardada (v20) |
| `SKEL_Skeleton` | 99 | Esqueletos | [lê] |
| `AMX` | 83 | Scripts compilados (Pawn/Small) | [lê] |
| `WEA_ENT_Weapon` | 51 | Armas | [lê] |
| `CON_ENT` | 48 | Baús, prateleiras, caixas | [lê] |
| `TRE_Octree` (`.8tre`) | 39 | Geometria dos mapas, com luz pré-calculada | [lê] |
| `RLE` | 39 | Grade de ladrilhos do mapa | [lê] |
| `MAP_Map` | 38 | O que há em cada mapa: entidades, gatilhos, luzes, sons | [lê] 14 tipos de bloco |
| `SMA_Script` | 36 | Também são scripts compilados, quase todos de diálogo | [lê] |
| `INT_Interface` | 25 | Telas da interface | [parcial] lê as 25, usa 18 |
| `ARM_ENT_Armor` | 22 | Armaduras e capacetes | [lê] |
| `AMO_ENT_Ammo` | 20 | Munição | [lê] |
| `PSF` | 19 | Regras de som (variação, distância, volume) | [lê] |
| `USE_ENT_Use` | 18 | Objetos que se usam (gerador, computador) | [lê] |
| `DOR_ENT_Door` | 13 | Portas | [lê] |
| `ITM` | 5 | Kits e itens comuns | [lê] |
| `GSF` | 3 | Grupos de som | [lê] |
| `GLS`, `SCO`, `PCE` | 1 cada | Lista de sons, partitura e peça musical | [lê] |
| `TOK_Tokens` | 1 | Marcas de texto | [não usa] |

## A3. Scripts
- 119 de 119 carregam na máquina virtual própria. Magic `0xF1E0`, versão 6: o Pawn moderno não roda esses arquivos.
- 115 funções que os scripts chamam (*natives*): **115 de 115 tratadas** no jogo.
- 13.028 funções dos scripts rodadas uma a uma; 9 dão erro. O defeito está nos arquivos originais, e o jogo não chama essas 9.
- 40 de 40 diálogos percorridos, 2.675 falas.

## A4. Efeitos `.veg`
| Tipo | Qtd. | F3VB |
|---|---|---|
| Partículas, som, modelo, sprite, raio, luz, tinta | 150, 64, 42, 33, 11, 9, 1 | [lê] |
| Colisão | 21 | [falta] |
| Rastro solto | 10 | [falta]; os rastros **de partículas** já são desenhados |
| Chuva, neve, vento | 4, 1, 1 | [falta] |

## A5. Telas que o F3VB lê, mas não usa
`Debug`, `DebugTools`, `EditToken`, `AreaMap`, `AreaMapNote`, `AddNote` e `MiniMap`. As três primeiras parecem ferramentas dos
desenvolvedores. O mapa da área funciona pelo Pip-Boy, que foi onde ele apareceu no original.

## A6. O que falta decifrar
- O jogo salvo do original (`.sav`). O F3VB usa formato próprio.
- Gravar a ficha em `.CRT`, como o original faz em `Documentos\F3\Characters`. Ler, o F3VB já lê.
- O código de rede dentro do `F3.exe` (veja o documento 03, seção 1).

---
# Parte B: Fallout Tactics
| Tipo | Qtd. | O que é | F3VB |
|---|---|---|---|
| `.bos` | 40 | Pacotes: ZIP comum | [lê] |
| `.til` | 29.957 | Ladrilhos do mapa | [lê] |
| `.wav` | 2.051 | Efeitos de som | [lê] |
| `.ent` | 1.605 | Personagens, itens, armas, portas, veículos | [lê]; nem todo item tem efeito no jogo |
| `.spr` | 918 | Sprites animados | [lê] |
| `.zar` | 839 | Imagens da interface | [lê] |
| `.mp3` | 765 | Música e vozes | [lê] |
| `.txt` | 327 | Textos e tabelas de regras | [lê] |
| `.mis` | 128 | Missões: mapa, gatilhos, falas | [lê] |
| `.chr` | 39 | Personagens da partida em rede | [falta] entra no v24.3 |
| `.bik` | 20 | Vídeos Bink 1 | [lê] 20 de 20 |
| `.jpg`, `.png` | 28 | Telas inteiras e fontes em tira | [lê] |
| `.cam` | 1 | A campanha | [lê] |
| `.cfg` | 6 | Opções e teclas | [parcial] teclas só para consulta |
| `.pck` | 1 | PDFs do RPG de mesa | [não usa] |
| `.sav` | — | Jogo salvo do original | [falta] formato próprio |

O que ainda não se sabe: os pesos exatos da IA, os números de cada nível de violência e dificuldade, o `.sav` e o protocolo de rede original.
O protocolo não faz falta: a rede do v24.3 será entre dois F3VB.

---
# Parte C: formatos do próprio F3VB
| Arquivo | Para que serve |
|---|---|
| `F3VB.ini` | Opções, em inglês |
| `saves\*.f3vbsave` | Jogo salvo do Van Buren (texto `chave=valor`) |
| Jogo salvo do Tactics | Formato próprio, com 30 vagas, automático e rápido |
| `.f3v` | Vídeo convertido uma vez do Bink |
| Cache de texturas | BC1/BC3 no PC, ASTC 4×4 no Android |
| `.f3m`, `.f3map` | Modelos e mapas convertidos: só ferramentas de estudo |
