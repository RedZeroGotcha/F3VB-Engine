# Fallout Tactics: original × F3VB, diferença por diferença (v24.2)

**Como foi medido:** o `BOS.exe` rodando no Wine e o F3VB rodando ao lado, os dois em 800 × 600, na mesma missão, com o mesmo herói (Mick).
Os robôs `scripts/robos/*.py` jogam os dois pela tela: leem o radar, a vida e o texto, e usam mouse e teclado. Sem agentes.

- **[igual]** visto igual nos dois · **[corrigido]** era diferente e foi arrumado no v24.2 · **[diferente]** ainda é diferente
- **[escolha]** diferente de propósito · **[HIPÓTESE]** o original não mostra o número; usamos uma estimativa

## 1. Abertura, menus e telas
| O quê | Original | F3VB v24.2 | |
|---|---|---|---|
| Vídeos | `intro` na primeira vez e `ss00` sempre | Os mesmos, com som | [corrigido] |
| Vídeos dentro da campanha | 14 pedidos pelos gatilhos das missões | Os mesmos | [corrigido] |
| `death.bik`, `failed_*.bik` | Estão na pasta, mas o jogo não toca | Também não toca | [igual] |
| Menu, novo jogo, criação, carregar, opções, créditos | Arte própria, fontes em tira | A mesma arte, posição e fonte | [corrigido] |
| Recrutas | Grade de retratos, descrição, setas e VIEW | O mesmo; VIEW mostra os números | [corrigido] |
| Mochila, saque, troca, ficha, habilidades, Pip-Boy, mapa-múndi | Idem | Idem | [corrigido] |
| Morte | Caixa "Failure" com texto, DONE, imagem inteira por 4 s, menu | O mesmo | [corrigido] |
| Tela larga | Só 4:3 (precisa de patch) | 4:3 centralizado; o mapa ocupa a tela toda | [escolha] |
| Interface do F3VB antigo | Não existe | Continua em Options (`TacticsUI`) | [escolha] |

## 2. Barra e câmera
| O quê | Original | F3VB v24.2 | |
|---|---|---|---|
| Início da missão | Só o líder selecionado, sentinela desligada | O mesmo | [corrigido] |
| Mão direita | Começa com o estimulante, "USE ON" | O mesmo | [corrigido] |
| Alvo na mão | Aceso com tiro mirado ligado; botão direito escolhe o lugar | O mesmo; no toque, ligar já abre os lugares | [corrigido] |
| Dicas dos botões | Aparecem ao parar o mouse | Os mesmos textos, com as teclas do F3VB | [corrigido] |
| Registro de texto | Troca com o radar, mensagens do `combat.txt` | O mesmo | [corrigido] |
| Aba de quem apanha | Pisca em vermelho | O mesmo | [corrigido] |
| Ninguém para comandar | Barra vazia | O mesmo | [corrigido] |
| Câmera | Parada até o líder chegar na borda; aí ele volta ao meio | O mesmo. A margem exata é [HIPÓTESE] | [corrigido] |
| Câmera com W A S D, controle ou toque | Não existe | Segue o líder | [escolha] |
| Anel do inimigo | Vermelho no chão, sempre | O mesmo | [corrigido] |
| Números e barra de vida sobre as pessoas | Não tem | Removidos na interface original; continuam na outra | [corrigido] |
| Nome e estado sob o cursor | "Tribal / Wounded" e "95%" | O mesmo | [corrigido] |
| Cursor | 28 desenhos próprios, um por situação | Os mesmos. **No v24.1, sem a demo do Van Buren, não aparecia cursor nenhum** | [corrigido] |

## 3. Movimento e combate
| O quê | Original | F3VB v24.2 | |
|---|---|---|---|
| Velocidade | Corre ~210 e anda ~75 pixels por segundo | ~210 e ~75 | [igual] |
| Tiro mirado: penalidade | Cabeça 20, olhos 30, braços e virilha 15, pernas 10, tronco 0 | Os mesmos (o v24.1 não tinha) | [corrigido] |
| Tiro mirado: custo | +1 AP | +1 AP | [corrigido] |
| Dano da lança e do soco | Soma o dano corpo a corpo no mínimo **e** no máximo | O mesmo | [corrigido] |
| Inimigo atrás de muro baixo | Acerta a parte visível | O v24.1 atirava sempre no meio do corpo e **todos os tiros batiam no muro** | [corrigido] |
| Frases de quem luta | Brancas com contorno, por tipo de gente | As mesmas, do `taunts.txt` | [corrigido] |
| Bater em neutro | Ctrl + botão direito | Ctrl ou Shift + botão direito | [corrigido] |
| Ancião da vila atacado | Os outros tribais lutam junto | O ancião foge | [diferente] |
| Feridas (braço, perna, cego) | Existem na ficha | Existem; a chance e o efeito são [HIPÓTESE] | [HIPÓTESE] |
| Crítico | Existe | Chance pela ficha; dano dobrado é [HIPÓTESE] | [HIPÓTESE] |
| Dificuldade e violência | 4 níveis cada | 4 níveis; quanto muda é [HIPÓTESE] | [HIPÓTESE] |

## 4. Campanha
| O quê | Original | F3VB v24.2 | |
|---|---|---|---|
| Relógio | 1º de janeiro de 2197, 06:30 | O mesmo | [corrigido] |
| Viagem | 0,4256 hora por pixel | A mesma | [corrigido] |
| Encontros no caminho | Pesos por quadrado do mapa | Os mesmos pesos do `bos.cam`; a chance por quadrado é [HIPÓTESE] | [corrigido] |
| Salvar no meio da missão | Sim | Sim, F7 e F9; não vale em combate por turno nem em encontro | [corrigido] |
| Formato do jogo salvo | `.sav` do original | Formato próprio; um não abre o do outro | [diferente] |
| Falas dos bunkers | 9 a 12 janelas cada | Voltaram: o v24.1 perdia as que vinham depois de um evento | [corrigido] |
| Recrutas | Chegam só com a armadura de couro, sem arma: o equipamento vem do intendente | O mesmo. O grupo `mission00` não aparece mais na lista | [corrigido] |
| Intendente | Troca por valor | Troca por valor; o quanto Barter ajuda é [HIPÓTESE] | [corrigido] |
| Veículo | Segue com o esquadrão | Segue se alguém sair da missão dentro dele | [corrigido] |
| Vida ao voltar da missão | Não medido | Todos voltam curados | [HIPÓTESE] |
| Habilidades (perks) | Uma a cada 3 níveis | As mesmas, com os requisitos do `perk.txt` | [corrigido] |
| Teclas | As do `keys.cfg` | As do F3VB; o autor pediu para não mexer nisso agora | [escolha] |
| Partida em rede | Existe | Não tem | v25 |
| SKIP MISSION | Não existe | Opção na pausa | [escolha] |

## 5. Só na sandbox
O original, no Wine, embaralha o chão quando a câmera anda. É defeito do Wine com esse jogo, não do F3VB.
