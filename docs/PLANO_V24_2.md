# Plano do v24.2: Fallout Tactics original dentro do F3VB

**Feito.** Resultado: `docs/CONFERENCIA_V24_2.txt`.

Pedido do autor (30/12/2026): o Tactics o mais original e intacto possível: menu, vídeos, interface 2D, fontes, áudio, gameplay, roteiros,
IA, campanha e efeitos. E um robô nosso, sem agentes, jogando o original no Wine e o F3VB para achar diferenças.

## 1. Vídeos (existem na instalação do autor, em `core/movie`)
| Arquivo | Quando |
|---|---|
| `ss00` a `ss05`, `intro` | abertura |
| `secondary` | a descobrir no original |
| `death`, `failed_male`, `failed_female`, `nuked_brahmin` | derrota (o momento exato a medir) |
| `End_a` a `End_d`, `end_movie` | os 4 finais e o encerramento |
| `tut2a` a `tut2c` | tutorial 2 |

Tocar com o decodificador Bink que já está no projeto (FFmpeg, LGPL), direto da pasta do jogador.

## 2. Interface original
- Fontes `gui/font/fnt_*.PNG` no lugar das fontes TrueType.
- Menu principal, novo jogo, carregar, opções, créditos, criação de personagem, mochila, ficha, Pip-Boy, troca, mapa-múndi e carregamento:
  medir no Wine e refazer posição por posição. A interface atual do F3VB continua como opção.
- Cursores, sons de botão e textos do jogo.

## 3. Regras que faltam
Perks, troca com NPC, encontros no caminho, salvar no meio da missão, campo de visão medido, efeitos.

## 4. Robô
- O original abre qualquer missão da campanha direto por SINGLE PLAYER > CUSTOM MISSION, com uma cópia do `.mis` em `core/missions`
  (só na sandbox). Isso permite comparar missão por missão sem jogar a campanha inteira.
- Um roteiro só, em dois motores: BOS.exe (teclas e mouse no Wine) e F3VB (comandos internos).
- Compara telas e números (HP, AP, chance, posição) e grava cada diferença em um relatório.
- Meta: as 22 missões terminadas de verdade, começando pelas 10 não confirmadas (03, 07, 08, 09, 15, 19, 22, 24, 25, 26).

## Fica para o v25
RTX (Windows, testado na RTX 3050) e partida em rede.
