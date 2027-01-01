# Fallout Tactics no F3VB (v24.2)

No launcher: **PLAY FALLOUT TACTICS**, antes do Van Buren. É um jogo separado: não precisa da demo. Precisa da **sua cópia** do jogo; nada
dele vem no F3VB.

## Pasta do jogo
- Procurada sozinha: Epic, GOG, Steam, o instalador antigo, `tactics/` ao lado do F3VB e, no Android, Download/`fallouttactics`.
- Se não achar, abre o seletor. Também dá para escolher no launcher > GAME > "Fallout Tactics folder" (`TacticsFolder` no `.ini`).
- Vale a pasta do jogo, a de um idioma ou a `core`.

## O que dá para jogar
- **SINGLE PLAYER > NEW:** 5 heróis ou um personagem seu, com a tela de criação original. Vídeos, missões, bunkers, recrutas, intendente,
  encontros no caminho e os 4 finais.
- **Salvar:** 30 vagas, salvamento automático, F7 rápido e F9 para carregar, também no meio da missão.
- **TUTORIALS e CUSTOM MISSION:** mapas soltos.
- **SKIP MISSION** (Esc > QUICK KEYS, na campanha): conta como vitória.
- **Interface:** a original é a padrão. A do v24.1 continua em `TacticsUI=0`.

## Combate (Opções)
Contínuo, turno por pessoa ou turno por esquadrão. Nos turnos: Enter termina a vez; fora de alcance ou sem linha de tiro, o jogo avisa e
não gasta AP.

## Controles
| Ação | Teclado e mouse |
|---|---|
| Andar, atacar, usar, falar | clique |
| Selecionar | 1–6 ou F1–F6 (Shift soma), 0 ou F12 todos, Tab o próximo, arrastar a caixa |
| Andar com o teclado | W A S D, Shift anda/corre |
| Atacar o mais perto / usar | Espaço / E |
| Recarregar, modo de tiro, trocar arma | R, B, Q |
| Agachar, deitar, parar | C, Z, X |
| Sentinela: desligada, responde, atira | , . / |
| Curar, mochila, ficha, Pip-Boy, Skilldex | H, I, K, P, J |
| Tiro mirado | T liga; botão direito no alvo da mão escolhe o lugar |
| Atacar quem é neutro | Ctrl ou Shift + botão direito |
| Salvar e carregar rápido | F7, F9 |
| Começar os turnos, terminar a vez | Enter |
| Veículo | clique nele para entrar, clique no chão para dirigir, clique nele de novo para sair |
| Câmera | arrastar com o direito, roda, Home |

## Diferenças para o original
Lista completa, item por item: **`docs/DIFERENCAS_TACTICS_V24_2.md`**. Tipos de arquivo: **`docs/FORMATOS_TACTICS.md`**.

## Opções no `F3VB.ini`
`TacticsUI`, `TacticsIntroSeen`, `TacticsDifficulty`, `TacticsMessages`, `TacticsLangFilter`, `TacticsViolence`, `TacticsRunMode`,
`TacticsFormations`, `TacticsFastTurns`, `TacticsTurns`, `SpeechVolume`.

## Testes
- `test_ft_plan <pasta>`: robô de missões por atalho; prova que gatilhos, objetivos e finais funcionam.
- `test_ft_plan <pasta> --luta`: joga a campanha de verdade: anda, atira, abre portas, se cura, salva e carrega.
- `test_ft`, `test_ft_world`, `test_ft_story <pasta>`: leitores, mundo e gatilhos das 115 missões.
- `F3VB --tactics-teste`: joga 8 cenas e um trecho da campanha. `F3VB --tactics-telas`: uma foto de cada tela original.
- `scripts/robos/*.py`: jogam o original (Wine) e o F3VB pela tela, com o mesmo código.
