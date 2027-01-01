# Mundo dos scripts (v22.2)

Na demo, quase todo comportamento está nos **scripts compilados** (`.amx`, Pawn/"Small") e não no `F3.exe`.
O v22.2 roda esses scripts de verdade: `viewer/src/world_rt.h/.cpp` (o "mundo") e o jogo (`game_main.cpp`) responde
pelos callbacks de `WorldHost`: posição, caminho A*, vida, combate em tempo real, falas, portas e sons.

## Como foi estudado (e como repetir)
1. Os `.amx` da demo vêm **com informação de depuração**: instruções `FILE`, `LINE` e `SYMBOL` (nome de cada função,
   variável e array). `tools/py/f3vb/amxnames.py` faz a desmontagem **anotada** com esses nomes:
   ```
   python -m f3vb.amxnames CaptainArmstrong.amx > armstrong.txt
   ```
   A saída é derivada do jogo: serve para estudo e **não entra no pacote**.
2. Conferido com o open-vanburen (MIT): `docs/GAME_DATA_FINDINGS.md` ("Script runtime") e `src/game/world.cpp`.
   A tabela de natives e as regras de ações/mensagens/percepção foram **adaptadas** ao F3VB (créditos em
   `docs/LICENCAS_E_DIREITOS.md`).
3. `test_world <demo>` (sem janela) carrega Junktown e Vault com os scripts de verdade e **confere os comportamentos**
   (ver abaixo). `test_world <demo> --v --trace <instância>` mostra cada native que uma entidade chama.

## O que os scripts fazem (lido no código deles)
| Comportamento | Onde mora | Como funciona |
|---|---|---|
| Armstrong fala a introdução | `CaptainArmstrong.amx`, `StateTalk` | `A_FloatingSpeechText` 877, 878, 879, 885... ("Greetings, citizen."...); abre a tarefa 3226 ("Reach the Vault Entrance") com `OpenTask`/`AddEntry` |
| **Armstrong segue o jogador** | `StateDefault` → `FollowInFormation(Protagonist, 120, 7.0)` | Ponto desejado = posição do jogador + 7 unidades a 120° da direção dele; se está a mais de 4 do ponto e a mais de 5 do jogador, `FindObjects` vê se o ponto está livre e chama `A_MoveToPosition(eu, ponto, 0, -1)` |
| **Armstrong defende** | `OnAttacked` + `StateCombat` | Quando um aliado (time 1) é atacado, entra no esquadrão, põe o atacante na lista e muda para o estado 6 (combate). Em combate: se o jogador está a mais de 30, volta a seguir; senão equipa a arma (3 s), `A_JustAttack` se o alvo está a menos de 29, ou `A_MoveToEntity(alvo, 20, 2)` |
| **Insurgentes inimigos** | `00_TutorialDefault_Communist_Insurgent.amx`, `OnCreate` | `SetTeamAttitudeReciprocal(meu time, 1, 3)`: o time deles fica inimigo (3) do time 1 (jogador e Armstrong) |
| **Insurgentes percebem e atacam** | `UpdateEntityLists`, `CanDetect`, `State_Com_Stupid` | `FindObjects` 30 unidades; `CanDetect`: alcance 40 + 3 × Percepção, linha de visão, ângulo de visão 20° (foco = 2), 120° (vista) ou 240° (som) = 1; foco num inimigo → `SetAIState(6)` → `A_Attack` quando parado |
| Emboscada escondida | script do mapa `00_03_Tutorial_Junktown` | `DeactivateEntity` nos insurgentes da emboscada até o gatilho `00_Tutorial_Trigger_First_Combat` |
| Portas | `OnOpen`/`OnClose` das portas | devolvem 1 = pode, 0 = recusa (a trancada mostra "The door is locked."); `LockDoor`/`UnlockDoor`/`IsLocked` |
| Console da Mesa | `00_Tutorial_Vault_Door_Console` | `A_PlayAnim` na porta do Vault (abre) |
| Perícias | `GetUsableSkills(&lista)` / `UseSkill` | até 13 pares (texto do menu, perícia); `UseSkill` manda a si a mensagem 2, que a engine entrega como 3 (`Callback_UseSkill`: teste, `UnlockDoor`, texto) |

## Unidades e ids
- Ângulos em graus inteiros (0 = +Z, cresce para +X); distâncias em unidades do mapa; posições = 3 floats escritos por referência.
- Ids: entidade `i` do mapa → `10000 + i`; jogador (`Protagonist`) → `20000`; script do mapa → `30000`; zonas tipo 1 → `30001 + k`.
- Times (prototipo `GCRE`, conferido): `[10]` raça, `[11]` idade, `[12]` gênero, `[13]` **time** (Armstrong 1, insurgentes 2,
  Frank 3, cachorro 0). Até o v22.1 o F3VB lia o `[7]` como time — estava errado.
- Globais: `GetGlobal`/`SetGlobal` pelo **nome**, compartilhadas por todos os scripts e diálogos; padrões de
  `Scripts/globals.ini` e `locals.ini` (596 no total); passam de um mapa para outro e vão no jogo salvo.

## Regras da engine que NÃO estão nos scripts (hipóteses, marcadas no código)
- Percepção (mensagem 1): inimigos do jogador recebem a cada 0,5 s a até 60 unidades; os outros só quando o jogador entra
  na distância (rearma a mais de 70). Aliados e cachorros de rua não recebem. (open-vanburen)
- `OnAttacked` vai para o alvo **e** para quem tem script a até 40 unidades (é assim que o Armstrong sabe que atacaram o jogador).
- `A_MoveToPosition(..., -1)`: corre quando o destino está a mais de 12 unidades (senão o Armstrong fica para trás).
- `A_MoveToEntity(e, alvo, d, modo)`: `d` = distância de parada (o Armstrong usa 20 em combate), `modo` > 0 = correr.
- `A_Attack` termina depois de **um golpe** (o script pede outro quando fica parado); `A_JustAttack` não anda.
- Portas com script abrem sozinhas para NPCs andando a menos de 5,5 e fecham 2,5 s depois (open-vanburen).
- Relógio: começa 13:13:13 (open-vanburen); `Hour()` escolhe o `StateDefaultHH` de cada NPC.
- `A_PlayAnim(e, id)`: a tabela id → animação não foi achada; nas portas abre, nos outros espera 1,5 s.

## Natives
O mundo trata **todas** as natives que os 83 `.amx` da demo usam (o relatório `unknown_natives` do `test_world` sai vazio):
identidade/tempo/sorte/globais, propriedades, posição e geometria (`GetPosition`, `FindObjects`, `GetLOS`...), times e
esquadrões, mensagens (`SendMessage` com argumentos por referência), a fila de ações (`A_*`, `ClearActions`, `IsIdle`),
falas e textos, diário, som/efeitos, itens e diálogo. As de `float*` continuam no `GameHost`.

## O que ainda falta
- O estado interno das máquinas de estado dos scripts não vai no jogo salvo (ao carregar, cada script começa de novo no mapa;
  globais e diário voltam).
- Efeitos `.veg`/`.vfx` (`AttachVEG`, `MapEffectSetActive`) só são registrados, não desenhados.
- `SetModel`, lojas (`StartStore`) e o mapa do Pip-Boy.

## v22.3
- **Efeitos:** `MapEffectSetActive` liga/desliga o efeito do mapa pelo nome do `EMEF`; `AttachVEG`/`GetVEGID`/`RemoveVEG` prendem efeitos a
  entidades (os `.veg` da lista EEOV também começam presos). Ver `docs/EFEITOS_VFX.md`.
- **Jogo salvo:** `World::save_state` grava, por entidade, os bytes da região de dados do `.amx` que mudaram (`vm_<id>` = `deslocamento:hex;...`)
  e as marcas do mundo (`ent_<id>` = ativo, destruído, trancado, time, dentro, percebe, valores); `load_state` devolve tudo depois que os
  scripts rodaram o `OnCreate` do mapa. `test_world`: 34 scripts com variáveis mudadas depois de 30 s, iguais depois de carregar.
- **Sequência do Vault** (conferida em `test_world`): `Door02Vault13` trancada (GDOR 256) → Security (`UseSkill` 3 → `UnlockDoor`);
  `Computer07c` antes do gerador: "The computer does not have enough power..."; `Generator` + Mechanics (101) → `bRepaired`, a máquina
  de estados do `OnUpdate` faz `RemoveVEG` da fumaça, `AttachVEG` do efeito ligado e manda a mensagem 20 aos computadores; depois disso o
  computador responde "You successfully activate the vault's life support system."
- **Perseguição:** quem percebe um inimigo (mensagem 1 da percepção) vira para ele (os insurgentes ficavam parados de costas).
- Textos: `<CHARNAME>` vira o nome do jogador (o único token que o F3.exe troca); `<GV_...>` (etiqueta esquecida no `.stf`) some.


## Mudanças do v23.2 (detalhes em `docs/ANALISE_V23_2.md`)
- **`ClearActions`** apaga só as ações enfileiradas **antes do quadro atual**. Cada ação tem um número de sequência, e `call_seq0_` marca
  o começo do quadro. Sem isso, o `OnAttacked` apagava o `A_Wait`/`A_SendMessage` que o `OnDamage` tinha acabado de pôr.
- **`A_PlayAnim(e, id, sentido)`**: `id` é o índice da tabela de sufixos do `F3.exe` (514 = `_Open_In`). O host recebe o 5º argumento
  (0 abre, 1 fecha a porta). `SetModel` chama `host.set_model`.
- **Percepção** (mensagem 1, hipótese do open-vanburen). Não recebem:
  - os `00_Animals_*` (cães e coiotes: o "Need to investigate" os deixa no estado 5, que não tem tratador);
  - quem tem Percepção 0 (janelas e barris).
- **Esquadrão do jogador = 1** (HIPÓTESE). O `OnAttacked` dos bichos faz `SetSquadAttitude(esquadrão do atacante, o seu, 3)`; com 0,
  ninguém virava inimigo.
- **Depuração**: `World::trace = <id>` imprime as natives com o retorno, e cada `CALL` do script com o endereço em células, como no `.dis`.
  O endereço vem do gancho `Machine::on_call` da VM.
