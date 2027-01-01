# O quão jogável é cada jogo (30/12/2026, F3VB v24.2)

---
# 1. Van Buren (demo técnica)

**Dá para zerar?** A demo não tem final, créditos nem chefe. O que ela tem é um tutorial de 2 mapas com **5 tarefas no Pip-Boy**. Fazer as 5 é
"zerar" a demo, e o F3VB tem tudo o que elas precisam.

## As 5 tarefas
| Tarefa | Onde | Quem abre | Como foi conferido no F3VB |
|---|---|---|---|
| Chegar à entrada do Vault | Junktown | Armstrong | Porta, console e viagem no autoteste. A linha que fecha a tarefa foi lida no script, **sem teste só dela** |
| Saquear o prédio de tijolos | Junktown | Armstrong | [OK] Autoteste: abrir a prateleira fecha a tarefa |
| Consertar o gerador | Vault | Frank | [OK] Teste novo de hoje: o script fecha a tarefa |
| Ligar o suporte de vida | Vault | Frank | [OK] Teste novo de hoje |
| Consertar o Eyebot | Vault | Frank | [OK] Teste novo de hoje |

O teste chama os scripts originais direto. Uma partida do começo ao fim, feita por uma pessoa, continua sendo a prova final.

## O caminho
Menu → criação do personagem → Junktown (Armstrong, primeiro combate, prédio, console da porta) → Vault (Frank, sala trancada, gerador,
computador, Eyebot) → elevador de volta a Junktown.

## Os mapas
| Grupo | Qtd. | No F3VB |
|---|---|---|
| Junktown e Vault | 2 | Jogo completo, ligados um ao outro |
| Spelunking | 1 | 37 criaturas vivas (21 coiotes, 16 radescorpiões), sem história |
| Fallout Shelter, Furnace Storage, Canyon Water, 2 cânions | 5 | Dá para andar. Quase vazios já nos arquivos |
| Menu | 1 | O cenário 3D do menu |
| Testes dos desenvolvedores e mapa padrão | 29 | Abrem. São rascunhos |

São 38 mapas. Só Junktown e Vault se ligam no jogo. Os outros abrem pelo **MAP BROWSER** do menu: Enter joga o mapa escolhido.

## Modos
| Modo | Estado |
|---|---|
| Um jogador, tempo real | Funciona |
| Combate por turnos | Não tem |
| **Multijogador** | Não tem no F3VB. **Achado de hoje:** o menu original tem o botão, há uma tela de opções, e o `F3.exe` traz código de servidor e cliente ("Client %d joined the game"). Não testei se funciona no original. O aviso do F3VB, "não existe nesta demo", está errado e precisa mudar |

## O que sobrou do jogo cancelado
Há diálogos e scripts de gente que não aparece nos mapas jogáveis: Blackfoot Village, os ghouls (Hex, Nemonik...), mórmons, o xerife. Os 40
diálogos rodam no teste, mas não têm mapa próprio na demo.

---
# 2. Fallout Tactics

**Dá para zerar?** Por atalho, sim: um teste que cumpre os objetivos à força passou nos 61 mapas e nos 58 finais bons de missão. **Lutando de
verdade, só a missão 1 foi vencida por um robô.** Da 5 em diante, ninguém jogou inteira ainda.

## Campanha
| Parte | Estado |
|---|---|
| 27 mapas principais | Abrem, têm gatilhos, salvam e carregam (27 de 27) |
| Objetivos | 33 de 35 cumpridos pelo teste de atalho |
| Missão 1 | Vencida em combate pelo robô |
| Missões 2 e 4 | Objetivos cumpridos; o robô morreu ou o tempo acabou antes da saída |
| Missão 3 | O robô perdeu |
| Missões 5 a 26 | Só por atalho |
| Bunkers, recrutas, intendente, patentes, mapa-múndi, encontros | Funcionam |
| Final | `end_movie` (97 s) e um de 4 livros ilustrados: A 205 s, B 223 s, C 262 s, D 232 s. Os arquivos abrem inteiros; a sequência na tela falta conferir |

## Modos
| Modo | Mapas | Estado |
|---|---|---|
| Campanha | 27 e os especiais | Jogável |
| Tutoriais | 4 | Abrem e jogam; conferir um a um |
| Missões avulsas | 12: Assault 4, CTF 3, Scavenger 1, Skirmish 4 | Abrem; regras de pontos por conferir |
| Encontros | 30 especiais e 42 aleatórios | Entram pelo mapa-múndi |
| Combate contínuo, turno por pessoa, turno por esquadrão | — | Funcionam |
| Rede | — | 0%. É do v24.3, por IP entre dois F3VB |

## O que uma pessoa vai notar hoje
- Buffout, Mentats, Psycho, RadAway, Rad-X, comida e bebida não fazem nada.
- Armadilhas da mochila não podem ser colocadas, e livros não ensinam.
- Não há veneno, radiação nem vício.
- Inimigos menos espertos, e menos sangue, poeira e faísca que no original.
