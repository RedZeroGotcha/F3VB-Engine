# O que falta e as porcentagens, antes do v24.3 (30/12/2026)

---
# 1. Van Buren
O alvo é a **demo técnica inteira**. O jogo cancelado não entra na conta, porque não existe em arquivo.

| Área | Pronto | Base | O que falta |
|---|---|---|---|
| Vídeos | 100% | medido: 2 de 2 | — |
| Leitura dos arquivos | 99% | medido: 7.044 de 7.044 | `.sav` do original |
| Scripts | 99% | medido: 119 de 119, 115 de 115 funções | Regras da engine que são HIPÓTESE |
| Diálogos | 98% | medido: 40 de 40 | Loja com pessoa viva |
| Modelos 3D | 98% | medido: 157 de 175 montados, 0 falhas; os outros 18 não têm modelo desenhável | — |
| Mapas e cenário | 97% | medido: 38 abrem | Luz do mapa em tempo real |
| Tutorial (as 5 tarefas) | 97% | medido por teste, 4 de 5 | Partida inteira por uma pessoa |
| Sons e música | 95% | medido: 113 de 113 arquivos válidos | Ouvir contra o original |
| Salvar e carregar | 92% | estimado | Gravar a ficha `.CRT` |
| Interface | 90% | 18 de 25 telas usadas; das 7 restantes, 3 parecem de desenvolvedor | Notas do mapa |
| Efeitos visuais | 89% | medido: 310 de 347 | Colisão, rastro solto, chuva, neve, vento |
| IA e comportamento | 88% | estimado | Percepção e portas automáticas são HIPÓTESE |
| Criação do personagem | 85% | estimado | Traços, veja abaixo |
| Pip-Boy | 85% | estimado | Descansar não passa o tempo; notas |
| Animações | 85% | medido: 28 de 33 papéis do jogador | Os outros 5 papéis |
| Itens | 80% | estimado | Granadas e dinamite não foram conferidas uma a uma |
| Combate | 70% | estimado | Crítico, evasão, fadiga, turnos |
| Regras e números | 65% | estimado; cerca de 30 marcas de HIPÓTESE no código | Medir no `F3.exe` |
| Perícias em jogo | 60% | estimado | Várias só aparecem na ficha |
| Partida em rede | 0% | medido | Tudo; ver se o original funciona |

**Geral para um jogador: ~88%. Contando a rede: ~84%.** (média simples das linhas)

**O tutorial está quase todo. O que puxa a nota para baixo são as regras por baixo do combate.**

## O que falta no Van Buren, em ordem de importância
1. **Traços que não fazem nada em jogo (6 de 16):** Chem Reliant, Clean Living, Fast Shot, Night Person, One Hander e One in a Million. Em
   outros 5, uma parte só muda o número na ficha: Feral Kid, Finesse (crítico), Increased Metabolism, Kamikaze e Small Frame.
2. **Regras de combate:** a ficha mostra Critical Chance, Evasion, Combat Sequence, Healing Rate e Throwing Range, mas o combate não usa.
3. **Números que são HIPÓTESE:** chance de acerto, dano ×2 do tiro mirado, ritmo da rajada (0,09 s), AP para recarregar, 40% de derrubar,
   velocidade de recuperar AP, percepção.
4. **Pip-Boy:** descansar, notas no mapa.
5. **Efeitos:** os 37 que faltam (colisão, rastro solto, chuva, neve e vento).
6. **Combate por turnos**, opcional.
7. **Ficha `.CRT`** gravada como no original.
8. **Aviso do botão Multiplayer:** corrigir o texto; depois, estudar a rede do `F3.exe`.
9. Descobrir qual mensagem sai em vermelho no registro. Nunca apareceu no Wine.

---
# 2. Fallout Tactics
| Área | Pronto | Base | O que falta |
|---|---|---|---|
| Fontes | 98% | estimado | Acentos (v25) |
| Leitura dos arquivos | 97% | medido | `.chr`, `.sav` |
| Roteiros | 96% | medido: 14 de 15 condições, todas as ações da campanha | `Main Actor Alive` |
| Vídeos | 95% | medido: 20 de 20 abrem | Sequência dos finais na tela |
| Interface | 93% | estimado, 41 telas | Janela de roubo, quantidade ao mover, aviso de turno |
| Mapa e sprites | 92% | estimado | Luz da noite medida |
| Salvar e carregar | 92% | medido: 27 de 27 | Durante turnos e encontros |
| Menus | 90% | estimado | Multiplayer |
| Animações | 85% | medido: 162 sequências | Escadas, transições |
| Áudio | 85% | estimado | Música por lugar |
| Campanha | 85% | medido por atalho | Combate real da missão 2 em diante |
| Valores e fórmulas | 80% | medido: 29 marcas de HIPÓTESE | Trocar por medida |
| Combate | 78% | estimado | Crítico, feridas, supressão, overwatch |
| Física e veículos | 70% | estimado | Direção, arma do veículo, empurrão da explosão |
| Modos de jogo | 65% | estimado | Rede, 12 mapas avulsos |
| Itens | 60% | medido, abaixo | Consumíveis, armadilhas, livros |
| IA | 60% | estimado | Pesos, grupo, fuga, uso de itens |
| Efeitos visuais | 46% | medido: 12 de 26 | Sangue, poeira, faísca, gauss, plasma, elétrico |
| Partida em rede | 0% | medido | Tudo |

**Geral para um jogador: ~82%. Contando a rede: ~75%.** (estimado)

## Itens do Tactics
| Grupo | Funcionam |
|---|---|
| Armas, munições, armaduras | 189 de 189, 31 de 31, 19 de 19 |
| Consumíveis | **5 de 45** |
| Armadilhas e minas da mochila | **0 de 22** (as do mapa funcionam) |
| Livros | **0 de 8** |
| Lockpick e kits | Sem bônus de perícia |
| Veneno, radiação, vício | Não existem |

Os `.ent` trazem efeito, duração, segunda fase, chance de vício e abstinência. Dá para portar sem inventar número.

A ordem do trabalho está em `docs/PLANO_V24_3.md`.

---
# 3. Engine
| O quê | Quando |
|---|---|
| Rede por IP entre dois F3VB | v24.3, primeiro no Tactics |
| RTX pela NVRHI, Windows e Linux | v25 |
| Outras versões e idiomas do Tactics | v25 |
| Encaixar o motor do Brotherhood of Steel | Quando o autor entregar |
| Android: FPS, calor e toque em aparelho de verdade | Depende do autor testar |
| Remapear teclas; macOS e iOS | Sem data |
