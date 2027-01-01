# Análise do v23.2: como as entidades, os scripts e as animações da demo funcionam de fato (20/11/2026)

Este documento junta o que foi estudado **no original** antes de mexer em cada coisa do v23.2:
- dados da demo (`resource.rht` + `.grp`, lidos pelo `Vfs`);
- os 83 scripts `.amx`, desmontados;
- os textos do `F3.exe`;
- o código do open-vanburen 0.1.0 (MIT).

Cada achado tem: onde está no dado original, como foi conferido e onde ficou no código. **HIPÓTESE** marca o que não dá para provar
só com os dados.

---------------------------------------------------------------------------------------------------------------------------------------
## 1. Tabela de animações do `A_PlayAnim` (achado novo; o open-vanburen não tinha)
Os scripts pedem animações por **número**: `A_PlayAnim(entidade, 514, 0)` na porta do Vault, `A_PlayAnim(cão, 487)`, `A_PlayAnim(eyebot, 490)`.
O open-vanburen adivinhou 5 números pela ordem de uso (271/487/488 do cão, 490 e 7 do Eyebot) e deixa os outros parados.

**O que achei:** o `F3.exe` guarda os sufixos das animações em sequência, começando em `"_Open_Out", "_Open_In", ...`.
- O número do script é `514 − posição`, contando a partir de `"_Open_In"`.
- São 515 sufixos.
- A tabela é lida **na hora** do `F3.exe` da pasta da demo; nada foi copiado para o projeto.

| id | sufixo | quem usa | conferido |
|---|---|---|---|
| 514 | `_Open_In` | portas (o 5º argumento: 0 = abrir, 1 = fechar) | porta do Vault na mesa, print |
| 487 | `_ProneB_Una_Idle` | cães deitados | autoteste: "o script deitou N vezes" |
| 488 | `_ProneB_Una_to_Com` | cão levantando | print |
| 490 | `_ProneB_Una_Twitch` | Eyebot em pane | print |
| 271 | `_Com_Una_Laydown_ProneB` | cão deitando | print |
| 475 | `_ProneB_1H_to_Com` | Eyebot levanta depois do conserto | autoteste |
| 7 | `_Com_1H_Attack1` | Eyebot (o open-vanburen chutou "manutenção") | só a tabela |
| 26 / 23 / 60 | `_Com_1H_Idle` / `_Com_1H_Equip` / `_Com_1H_Unequip` | NPCs | tabela |
| 262 / 278 | `_Com_Una_Kick_Roundhouse` / `_Com_Una_Punch_Jab` | NPCs | tabela |
| 423 / 431 | `_Def_Una_to_Com` / `_Def_Una_Use` | NPCs | tabela |

Código: `script_anim_table()` / `script_play_anim()` em `game_main.cpp`. Qualquer clipe que o modelo tenha é tocado: o de nome
`<prefixo do modelo><sufixo>_01` é carregado na hora (`Actor::load_script_clip`). Quando o modelo não tem o clipe, o log diz qual faltou.

## 2. Modos de ataque (`GWAM` do protótipo da arma)
Cada modo da arma é um bloco `GWAM`:
- `[0]` tipo: 2 SINGLE, 1 BURST, 6 SLASH, 8 THRUST, 9 BUTT SMASH;
- `[2]` balas;
- `[5]` modificador de acerto;
- `[6]` alcance;
- `[9]`/`[10]` dano corpo a corpo;
- `[12]` AP, em ponto fixo 16.16;
- `[15]` texto do botão (id no `.stf`, base 1);
- depois disso, um `u16` com o tamanho e o **nome do efeito `.veg` do modo**.

Isso confirma o print do original ("BURST AP18" na 9mm Machine Pistol). O efeito do disparo vem do próprio modo: o lança-chamas usa
`FX_FlamerConeLarge_01`, não um nome chutado.
- Clique direito no botão da arma troca o modo.
- O último "modo" é RELOAD (`GIWP[2]` = AP da recarga, **HIPÓTESE**).
- A rajada dispara as N balas, uma a cada 0,09 s (**HIPÓTESE de ritmo**).
- O tiro mirado mostra o ícone `picWeapon01CalledShot` do original.

## 3. Textos do registro: os do `F3.exe`, não inventados
Os textos são os do `F3.exe`:
- `Reload!`
- `Out of ammo for this weapon.`
- `You begin to sneak.` / `You stop sneaking.`
- `Targeted attack on entity.` / `Targeted attack on floor.`
- `You start to attack yourself, but think better of it.`
- `You talk to yourself, but recieve no answer.` (com o erro de grafia do original)
- `You have died.`

Os textos inventados do v23.1 ("Reloaded:", "Out of ammo.", "Sneaking") saíram. Com o jogo em português, a tradução vem do
`lang/pt-BR.txt`.

## 4. Fila de ações: o `ClearActions` (erro do F3VB que escondia janelas e barris)
O `ClearActions` apagava **tudo** da fila. Era o que acontecia com a janela e o barril:
1. O `OnDamage` do script põe `A_Wait` + `A_SendMessage` na fila.
2. No mesmo quadro, o `OnAttacked` chama `ClearActions` e apaga a sequência inteira.
3. O vidro nunca sumia e o barril nunca explodia.

**Regra nova:** o `ClearActions` apaga só o que foi enfileirado **antes do quadro atual**. Cada ação ganhou um número de sequência, e o
mundo anota o número do começo do quadro. Conferido nos dois scripts (`00_Shattering_Window`, `00_Exploding_Barrels`).

## 5. Janelas e barris (`00_Shattering_Window`, `00_Exploding_Barrels`)
São `CRT` com script e vida (100). Viraram alvos: dá para mirar e atirar neles.
- **Janela.** O `OnDamage` liga `FX_GlassShatterMedium_01`, espera 1,5 s e se destrói (`DestroyEntity`).
- **Barril.** O `OnDamage` liga `fx_explosionnormallarge_01`. Depois o barril troca de modelo (`SetModel` → `DS_Street_Props{34}Busted_Barrel`)
  e morre (`A_Kill`).
- Nos dois casos o golpe solta faíscas (ricochete), não sangue, e não há animação nem voz de morte.

**Global `CleanupJunktown`.** Quando o jogador passa pelo Vault, o `OnUpdate` genérico de todas as entidades do Junktown chama
`DestroyEntity` em si mesmo. É fiel ao original: voltando do Vault, o Junktown fica vazio. O autoteste zera os globais antes de testar o
Junktown de novo.

**Percepção 0 não percebe ninguém** (v23.2): a janela e o barril têm `GetPrimaryAttribute(e, 1) = 0`, por isso não recebem a mensagem
de percepção. Sem isso, a janela atacada virava "inimiga" e o tratador limpava a fila que a faz sumir.

## 6. Modelos v3 sem esqueleto (o terminal da Mesa sumia)
Os B3D de versão 3 (bytes 8-9 = `03 00`) sem esqueleto (menos de 2 ossos) já vêm na escala do mundo. Por isso a escala da malha é 1,0,
não `kMeshScale`. Antes, o `DS_Mesa_Console` ficava minúsculo (invisível) e a engrenagem da porta do Vault não aparecia.

Conferido nos prints do autoteste:
- porta fechada / abrindo (engrenagem rolando para a esquerda) / aberta;
- terminal em ciano com o mouse em cima.

## 7. Spelunking: 21 coiotes e 16 radescorpiões (estudo novo)
**Rastreio do script.** A VM ganhou um rastreio de depuração: cada `CALL` do script com o endereço. Ele é ligado só quando há uma entidade
sendo rastreada. Com o rastreio e com as strings de depuração do próprio `.amx`, achei:
- **Coiote** (`00_Animals_Coyote`): o `OnCreate` cria um time para cada coiote (`CreateTeam`, porque o `.CRT` vem com time 0) e faz
  `SetTeamAttitude(time, 1, 2)` = **WARY** com o time 1 (o do jogador). Não ataca sozinho.
- **A mensagem de percepção** (mensagem 1, hipótese do open-vanburen) leva o coiote ao "Need to investigate" → **estado 5**, cujo
  tratador é uma **função vazia** (endereço 11119: `PROC / ZERO.pri / RETN`). Resultado: o coiote ficava parado para sempre (1 de 21 não
  andava). É o mesmo problema que o open-vanburen achou nos cães de rua. Agora todos os `00_Animals_*` ficam fora da percepção, e os 21
  coiotes passeiam (`A_Wander`).
- **Radescorpião** (`00_Radscorpion_Small`): não chama `SetTeamAttitude` (fica neutro). O `.CRT` da demo usa o modelo **HumFWir**, uma
  mulher humana. **Não existe modelo de radescorpião na demo** (procurei em todos os recursos). Na demo eles aparecem como humanas, e
  no F3VB também.
- **Revidar.** Quando o jogador bate, o `OnAttacked` do script cria um esquadrão e faz `SetSquadAttitude(esquadrão do atacante, o dele, 3)`.
  - **HIPÓTESE:** o jogador está no esquadrão 1, o "grupo dele". Com 0, a atitude nunca valia: o radescorpião voltava a passear apanhando.
  - O `UpdateEntityLists` do radescorpião só olha a atitude dos **times** (continua neutra). Quem revida é o combate do motor, como o
    open-vanburen faz (`combatAi`): a criatura com script que levou golpe do jogador e virou inimiga pelo próprio script ataca de volta.
- **Cone de visão.** O script só "vê" quem está a ±20° da frente (`GetFacing` × `GetDirectionToEntity`, 4 chamadas por objeto).

## 8. Morte do jogador
- **Antes:** no print do v23.1 (o jogador nascendo no meio do tiroteio com `--pos`), "You have died" apareceu com o boneco em pé.
  Nenhum teste matava o jogador.
- **Agora** o autoteste mata o jogador **de verdade**: os bichos do Spelunking o matam enquanto ele anda em modo de ataque, o pior caso
  para a animação.
  - O corpo cai (`Knock` → `ProneB_Una_Death`; ossos a −0,1..1,0 do chão).
  - O registro mostra `-You have died.`, os bichos param e o mundo dos scripts para.
  - Depois de 4 s abre a caixa `You have died.`; DONE volta ao menu principal.
- O caso exato do print antigo (nascer no meio do tiroteio) não se repetiu aqui. Se aparecer de novo, o log mostra a animação do corpo.

## 9. Portas do Vault sem script
- **`Overseer_Door01VaultOverseer_000`** (`DS_VaultOverseer_Door01`): o `.DOR` é igual ao das portas com script, só não tem o `.amx`.
  **A demo não tem o clipe `_Open_In` deste modelo**, então no original ela também não abre. Fica montada e fechada.
- **`Elevator_door01Vault13_000`**: sem script, mas com o clipe `DS_Vault13_Doors{3}Elevator_door01_Open_In_01`. Sem `OnOpen`, o motor
  deixa abrir, como um container sem script. O clique abre e fecha.
- **Diferença de leitura:** o open-vanburen trata porta sem script como "não usável". O F3VB segue a regra dos containers (sem `OnOpen` =
  permitido).

## 10. Containers com script
O `00_Tutorial_Junktown_Container` tem `OnOpen`/`OnClose`. O F3VB agora chama esses dois ao abrir e ao fechar a janela Container.
- O `OnOpen` anota e conclui uma tarefa do Pip-Boy (`AddEntry` + `CloseTask`).
- Conferido no autoteste.

## 11. O open-vanburen (pedido OBRIGATÓRIO do v23.2): o que ele resolveu de entidades e scripts, e o que foi trazido
Procurei no `world.cpp` do open-vanburen 0.1.0 cada entidade e cada script da demo.

| Assunto | open-vanburen | F3VB v23.2 |
|---|---|---|
| Natives, filas, mensagens, percepção, times/esquadrões | tem (trazido no v22.2) | igual + correções abaixo |
| `A_PlayAnim` | 5 ids chutados (271/487/488/490/7), o resto "idle" | **tabela inteira do `F3.exe`** (515 ids); qualquer clipe |
| Cães de rua fora da percepção | sim (achado dele) | sim, e agora **todos os `00_Animals_*`** (coiotes também) |
| Janelas / barris | só `DestroyEntity`/`SetModel` (não atira em objetos) | alvos de verdade: vidro quebra, barril explode e troca de modelo |
| `ClearActions` | apaga tudo (mesmo erro) | apaga só o que é de antes do quadro |
| Morte do jogador | o mundo para | o mundo para (já era assim) + corpo cai + caixa do original, testado morrendo de verdade |
| Porta sem script | não usável | abre se tiver clipe (o elevador); a do Supervisor não tem clipe |
| Eyebot levantando | o motor levanta quando a vida enche | quem levanta é o **script** (`A_PlayAnim 475`), como no original |
| Esquadrão do jogador | 0 | 1 (HIPÓTESE, ver seção 7) |
| Containers com script (`OnOpen`) | sim | sim (trazido no v23.2) |
| Coiotes / radescorpiões | não citados | estudados e testados (seção 7) |

Trazido do open-vanburen neste v23.2 (MIT, adaptado):
- o `OnOpen`/`OnClose` dos containers;
- a regra "o motor revida pela criatura com script quando ela virou inimiga".

O resto, que ele não tinha, é estudo novo: a tabela de animações, o `GWAM`, o `ClearActions`, a percepção 0, o rastreio de `CALL` e os
modelos v3. O F3VB não tem nenhum código copiado do open-vanburen; só regras e fatos, com crédito em `third_party/`.

## 12. Ferramentas de estudo usadas (fora do projeto, em `/tmp/ents`)
Todas são pequenos programas C++ que usam os leitores do F3VB:

| Ferramenta | O que faz |
|---|---|
| `ents` | lista todas as entidades de todos os mapas, com protótipo, modelo, script e posição |
| `lsres` | procura recursos pelo nome (foi assim que vi que não há modelo de radescorpião) |
| `dor` | mostra os bytes de um protótipo (`.DOR`) |
| `gwam` / `gwfx` | decodificam os modos das armas |
| `door2` / `door3` | ossos e canais de animação das portas |
| `rawlist`, `mat`, `vegtex`, `fxsim` | modelos v3, materiais, texturas e simulação dos efeitos |

No jogo, para depurar:
- `F3VB_TRACE_SPEL=1` e `F3VB_TRACE_BREAK=1` mostram as natives, os retornos e os `CALL` do script da entidade testada;
- `F3VB_AT_JUMP=<etapa>` pula o autoteste para uma etapa.
