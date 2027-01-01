# Tipos de arquivo do Fallout Tactics (levantamento do v24.2)

**Como foi feito:** lendo os arquivos da cópia do autor (inglês, patch 1.27), medindo o que o `BOS.exe` mostra na tela pelo Wine e olhando os
textos dentro do executável. Nada foi copiado do FreeFT (GPL). Detalhe campo a campo dos formatos do v24.1: `docs/specs/fallout_tactics.md`.

- **[lê]** o F3VB lê e usa · **[parcial]** lê uma parte · **[não usa]** entendido, mas o jogo não precisa · **[HIPÓTESE]** falta confirmar

## 1. Todos os tipos encontrados
| Tipo | Dentro dos `.bos` | Soltos | O que é | F3VB |
|---|---|---|---|---|
| `.bos` | 0 | 40 | Pacote: um ZIP comum | [lê] |
| `.til` | 29.957 | 0 | Ladrilho do mapa (imagem + caixa de colisão + material) | [lê] |
| `.wav` | 2.044 | 7 | Efeitos de som | [lê] |
| `.ent` | 1.498 | 107 | Modelo de personagem, item, arma, porta, veículo | [lê] |
| `.spr` | 918 | 0 | Sprite animado | [lê] |
| `.zar` | 839 | 0 | Imagem da interface | [lê] |
| `.mp3` | 711 | 54 | Música e vozes | [lê] (minimp3, CC0) |
| `.txt` | 314 | 13 | Textos do idioma e tabelas de regras | [lê] |
| `.mis` | 103 | 25 | Missão: mapa, entidades, gatilhos, falas | [lê] |
| `.chr` | 39 | 39 | Personagem da partida em rede: `<character>` + um `.ent` inteiro | v24.3: lido e usado na partida em rede |
| `.bik` | 0 | 20 | Vídeo Bink | [lê] (FFmpeg, LGPL) |
| `.jpg` | 18 | 0 | Telas inteiras (menu, morte, derrota, vitória, carregamento) | [lê] |
| `.png` | 9 | 1 | Fontes em tira e as "roletas" de números | [lê] |
| `.cam` | 1 | 0 | A campanha (`bos.cam`, 20 MB) | [lê] |
| `.cfg` | 3 | 3 | Opções (`bos.cfg`), teclas (`keys.cfg`), qual CD | [parcial] teclas só para consulta |
| `.pck` | 0 | 1 | `game.pck`: o RPG de mesa em PDF (seção 9) | [não usa] |
| `.bak .old .del .sprold .txt~` | 16 | 0 | Sobras da produção, esquecidas no jogo | [não usa] |

## 2. `.cam`: a campanha
- `<campaign>` com **65 × 34 quadrados** de 75 pixels, em ordem de **coluna**. O mapa inteiro tem 4.875 × 2.550.
- Cada `<campaign_tile>` versão "2" tem: 109 pesos de força inimiga, 30 pesos de encontro especial, 42 pesos de terreno, 1 byte e a imagem `<zar>`.
- Depois os **lugares**: um `<esh>` com `Name`, `Loc x/y`, `Radius`, `MissionFile`, `State`, `Is Bunker`, `Should Morph`.
- Depois `<random_force>` versão "2": nome, lado, mínimo, máximo, ligada, modelos, níveis, chances e código do CD.
- `tables/campaign.txt` completa: forças, terrenos, intendente, recrutas e heróis.

## 3. `.ent`: a ficha binária (`esbin`)
Bloco de 804 bytes em `Attributes`. Inteiros de 4 bytes a partir do byte 16:

| Inteiro | Valor |
|---|---|
| 0 a 6 | S.P.E.C.I.A.L. **sem** os traços |
| 7 | Experiência total |
| 14 | Idade |
| 16, 17 | Sexo, raça |
| 18 | Vida ganha nos níveis |
| 44 em diante | Pontos extras por perícia |

A partir do byte 62 × 4: 18 bytes de perícia marcada, 27 bytes de traço (os 16 humanos na ordem de `trait.txt`), 6 bytes de raça. A partir do
byte 62 × 4 + 56: um inteiro por habilidade (perk), na ordem de `perk.txt`.

- **Vida por nível:** 3 + Endurance ÷ 2. Conferido em 60 recrutas.
- **Experiência total por nível:** 0, 1.000, 2.000, 4.000, 7.000, 10.000, 15.000, 20.000, 30.000, 45.000, 60.000, 80.000, 100.000, 130.000,
  170.000, 210.000 [HIPÓTESE], 260.000, 330.000, 410.000, 510.000, 640.000, 810.000.

## 4. Armadura
Duas formas no mesmo tipo de arquivo:
- **Bloco `<attribs>`:** inteiro 23 = Armor Class; a partir do 26, limiar de dano; a partir do 32, resistência. Ordem: normal, energia, fogo,
  gás, explosão, elétrico.
- **Por nome:** `Effect/DerivedStats` (`normalThresh`, `normalResist`, `fireResist`...) e `Effect/Skills` (a armadura de metal tira 25 de Sneak).
- Todo personagem tem 10% de resistência elétrica de nascença.

## 5. `.mis`: o que foi descoberto no v24.2
- **`<speech_node>` versão "3":** 1 byte de janela, nome, 6 pares (chave, texto) e um **evento em texto**. O v24.1 lia o evento como número e
  perdia **todas as falas depois da primeira que tivesse evento**.
- **`<mnob>` (marcas do mapa):** 4º campo = tamanho (0, 1, 2); 5º = tipo (0 aviso cinza, 1 objetivo vermelho numerado, 2 início verde).
- **Gatilhos:** `Set Timer` já liga o relógio. `Goto Mission` termina a missão. Variável que nunca foi escrita vale `False`. Mapa sem
  `Toggle Exit Grids` nasce com a saída aberta.
- **Filmes** (`Play Movie`): `ss01` a `ss05` no fim dos bunkers 1 a 5; `secondary` antes do briefing da missão 1; `nuked_brahmin` na 24;
  `end_movie` e `end_a` a `end_d` na 26; `tut2a` a `tut2c` nos tutoriais. O executável só chama direto `intro` e `ss00`.

## 6. Textos e tabelas (`.txt`)
- `chave = {texto}`, com `//` para comentário. Marcas dentro do texto: `<Cr>` vermelho, `<b+>` destaque, `~X` tecla, `\n` linha nova.
- **A mesma chave pode se repetir** em `taunts.txt`: cada linha é uma frase sorteável.
- `locale/game/combat.txt`: mensagens de combate, **nome dos 8 lugares do corpo por raça** e como cada um morre.
- `locale/game/badwords.txt`: pares para o filtro de palavrões. `locale/gui/help_text.txt`: dicas dos botões.
- `tables/races.txt`: raça → tipo físico → traços, com os limites de S.P.E.C.I.A.L. `tables/aitable.txt`: IA.

## 7. Interface
- **Fontes `gui/font/fnt_*.png`:** uma tira só, colunas magenta (255, 0, 255) separam as letras, do código 32 ao 255. O código 127 é a bolinha do
  registro de texto. A fonte Lite não tem espaço entre letras; as outras têm 1 pixel.
- **Roletas:** `spin_small` e `spin_large` têm 14 quadros (0 a 9, 3 meias-voltas e "−"); `spin_text` tem 41.
- **`gui/target/*.zar`** (28 arquivos): a silhueta do tiro mirado de cada tipo de corpo, já com as linhas para os 8 lugares.
- **`gui/btn/<nome>_up`, `_dn`:** botão solto e apertado. `hand_upt0`/`upt1`: o alvo da mão apagado e aceso.
- **`gui/misc/minimap_noise0000` a `0004`:** o chuvisco do radar quando a missão não tem mapa.

## 8. Vídeo `.bik`
Bink 1, com áudio RDFT. Todos os 20 arquivos abrem. O decodificador é o do FFmpeg que já estava no projeto (LGPL).

## 9. `game.pck`
Sequência simples até o fim do arquivo: `"nome entre aspas"` + `u32` tamanho + os bytes. São 12 arquivos: 11 PDFs do **RPG de mesa oficial do
Tactics** (feras, Irmandade, mutantes, robôs, veículos...), modelos de ficha e um `readme.txt`. O jogo não usa.

## 10. O que ainda não se sabe
- O significado de cada enum da cobertura e o peso de cada alvo na IA.
- Os 3 níveis de `Violence` e a multiplicação exata de cada dificuldade.
- O formato do jogo salvo original (`.sav`): o F3VB usa o próprio.
- O protocolo da partida em rede (v25).


---
# Achado do v24.3: `<ambientSound>` e a música da missão (`.mis`)
Até o v24.2 estava escrito que o arquivo da missão não dizia a música. **Estava errado.** Depois das entidades vem, para cada som de fundo:

| Campo | Tipo | Exemplo |
|---|---|---|
| nome | texto | `outdoornight`, `wind`, `Vultures` |
| id | u32 | 5000, 5001... |
| ? | u8 | sempre 1 |
| arquivos | u32 + textos | `sound/ambient/Am_Wind1.mp3`... (um é sorteado) |
| tem lugar | u8 | 1 = toca num ponto |
| ponto | 3 × f32 | mesma escala das zonas (× 4) |
| perto, longe | 2 × u32 | 5, 25 |
| volume | u32 | 0 a 100 |
| variação de volume e de tom | 2 × f32 | 0,1 e 0,05 |
| laço | u8 | 1 = contínuo |
| espera mínima e máxima | 2 × u32 | 40 a 60 segundos |
| marcas | u32 | 4 = depende da hora |
| ? | 17 bytes | zeros |
| dia | u8 | 1 = de dia, 0 = de noite (só com a marca 4) |
| zona, zonas excluídas | texto, u32 + textos | `outdoors`, menos `b01`... |

Logo depois: nome da música (`MX_ENV_DES`), quantidade e nomes das peças curtas (`MX_ENV_DES_SS1`...).
Medido em 103 missões: 652 sons. 24 arquivos citados não existem no jogo original.
**HIPÓTESE:** a distância em que o som some e o ritmo da troca de música.
