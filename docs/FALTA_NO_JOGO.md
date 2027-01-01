# O que falta no F3VB para ficar igual à demo original (levantamento do v22.4, atualizado no v23)

Este documento compara o F3VB v22.4 com a demo técnica original do Van Buren. As fontes são:
- os prints do vídeo da demo original que você mandou;
- os próprios dados da demo: 7.044 recursos no `resource.rht`, lidos pelo `Vfs`;
- os textos do `English.stf`.

O objetivo é deixar a jogabilidade e o visual ~99% iguais ao original. O que é extra do F3VB (ragdoll, primeira pessoa, saves melhores,
Linux/Android) continua como **opção**, sem mudar o jogo original.

Legenda: **[feito v23.6]** entrou no v23.6 · **[feito v23]** entrou no v23 · **[feito v22.4]** entrou no v22.4 · **[dados]** o dado está na demo e já sabemos ler · **[hipótese]** falta confirmar
· **[decodificar]** o formato ainda não foi lido.

---

## 1. Interface (telas `.int`)
A demo tem 25 telas `.int`. O F3VB usa 15:
- `Mainmenu`, `Options` e as 5 abas;
- `CharacterGeneration`;
- `Inventory`, `Container`, `Actionbar`, `Dialog`, `PipBoy`, `Loading`, `EscapeMenu`, `MessageBox`.

| Falta | O que é no original | Situação |
|---|---|---|
| **Menu de contexto no clique direito** | Caixinha com **Talk / Look / Inv / Skill / Cancel** (textos 154–158 do `English.stf`) e **Open / Close** (990–991). No corpo: Look / Inv / Skill / Cancel. Não há `.int` para ele: é desenhado pelo código, com a pele `quickslot.ini`. | [feito v23] clique direito sem arrastar abre a caixinha com a pele do `quickslot` e a fonte Fallouty; Talk, Look (descrição no log), Inv, Skill (modo de perícia), Open/Close da porta, Use e Cancel; Esc fecha. |
| `MiniMap.int` / `AreaMap.int` / `AreaMapNote.int` / `AddNote.int` | Mapa da área com notas (`winAreaMap`, `winAreaMapInfo`, `lblNoteText`, `lblAreaMapName`). | [dados] telas existem; falta a imagem do mapa (provavelmente gerada do `.map`) e as notas. |
| `Feedback.int` | Linhas de aviso flutuantes (`FeedbackWin` / `FeedbackLine`, fonte Fallouty). Hoje o F3VB usa um aviso verde próprio. | [dados] trocar o aviso próprio por esta tela. |
| `CharGen_NAS.int` | **Não é variante:** é o painel NOME / IDADE / SEXO da criação de personagem (medido no Wine no v23.6). Abre por cima de ST/PE quando se clica no nome, na idade ou no sexo: campo do nome (vem todo selecionado), setas da idade com dois dígitos (0 a 99, para nas pontas), botões homem/mulher e DONE. | [feito v23.6] igual ao original: os três botões abrem o painel; digitar troca o nome; Enter ou DONE fecham; mulher troca o boneco e as listas de aparência (sem bigode/barba). Antes o F3VB trocava sexo e idade direto no clique (16–45). |
| **Ficha salva ao terminar a criação** (achado no Wine no v23.6) | No DONE, o original grava o personagem em `Documentos\F3\Characters\<nome>.CRT` e, se já existe, pergunta numa MessageBox "...<nome>.CRT already exists. Do you want to overwrite it?" (YES / NO). | Falta (v24): o F3VB não grava a ficha `.CRT` separada (o personagem vai no save do jogo). |
| `EditToken.int`, `Debug.int`, `DebugTools.int` | Ferramentas internas da Black Isle (tokens do `tokens` = nomes como `DEVILDOG=1986`). | Não é jogo; fica fora (no máximo no modo debug). |
| **Painel de atributos/perícias** no inventário | No print do original, o quadro do meio mostra ST..LK + perícias. | [feito v22.4] já preenchido (era do v22.1); conferido no print. |
| **Total Weight X / Y** | "Total Weight 70 / 275". | [feito v22.4] peso = `GENT [5]`. Na demo só a .223 Minigun tem peso (70), o que bate com o print. A carga máxima vem dos atributos derivados (25 + 25×ST). |
| **Resistências em faixa** | "Ball 16-32, Bio 12-24, Elec 6-12, EMP 0-0, Heat 6-12, Norm 18-36" (Power Armor). | [feito v22.4] mostra "metade–máximo" do `GIAR`. A Power Armor tem GIAR 32 24 12 0 36 12, igual ao print. |
| **Mão 1 / Mão 2** | "Cattle Prod — Damage 12-20 Elec — Range 6 — Ammo 7/20"; mão vazia "Unarmed 1-2". | [feito v22.4] dano da **munição** (`GIAM`), tipo do dano, alcance (`GWAM [6]`), pente `GIWP [6]/[7]`; mão vazia 1-2. |
| **Boneco girando no inventário** | O avatar do jogador gira devagar no canto direito. | [feito v22.4] meia volta a cada ~6 s. A velocidade exata do original é [hipótese]. |
| Arrastar itens do inventário para o chão | "Drop to world" (textos 148–149). | [feito v23.3] a lixeira larga o item num monte no chão; clicar no monte abre "On the ground" para pegar de volta. |
| Ordenar (SORT: TYPE / WEIGHT / NUMBER) | Textos 150–153. | Menu existe; a ordenação por peso agora tem dado. |
| Inventário de NPCs vivos (troca) e containers com perícia | Containers trancados pedem Lockpick/Security; NPC com Inv no menu de contexto. | Containers abertos e corpos já funcionam (v22.3); falta a perícia em container trancado e o Inv de NPC vivo. |

## 2. Efeitos visuais (`.veg`, 119 na demo)
Hoje o F3VB desenha partículas e sprites dos efeitos do **mapa** (`EMEF`) e das **entidades** (`EEOV`): fogo, fumaça, poeira, névoa e
gerador. Os efeitos do original que ainda faltam:

| Efeito no print | Recurso na demo | Situação |
|---|---|---|
| **Choque elétrico na arma** da insurgente (Cattle Prod) | `FX_WP_CattleProd_Idle_01` (sempre ligado na arma) e `FX_WP_CattleProd_Thrust_01` (golpe). O protótipo da arma cita o `.veg` no `EEOV`. | [feito v23] o idle fica sempre ligado no osso `Weapon_1` da arma (raios do VEG desenhados como faixas que somam luz) e o de ataque toca a cada golpe. |
| **Tocha pequena na entrada do Vault** | `FX_FireTorch_01` | [feito v23.3, pelo dado] partículas de 0,3–0,5 unidade e luz de alcance 0,4 com as regras do VEG conferidas no fogo do tambor (`ANALISE_V23_3.md` §5). Não deu para ver a tocha no original (o jogo travou/fechou no Wine no caminho). |
| **Fogo do carro: chamas pequenas, não bola grande** | `FX_FireExtraLarge_01` (carro), `FX_FireMedium_01` (tambor) | [conferido v23.3] o fogo do tambor visto no original (Wine) e no F3VB no mesmo lugar tem o mesmo tamanho (±30%): a hipótese "×10 grande demais" estava errada. O carro usa as mesmas regras com partículas 2× maiores; ele não pôde ser visto no original (o jogo travou/fechou no Wine). |
| **Anel ciano de seleção + nome** no GMC Soldier | `FX_Selection_Critter_Medium_01` | [feito v23] o mesmo `.veg` do F3.exe: tinta ciano pulsando no modelo (`highlight`, SINE 70,255,251 ↔ 0,193,188) + os dois discos `Disc_select_01/02` no chão, em laco. Falta: a cabeça do personagem não recebe a tinta (detalhe). |
| **Brilho ciano na porta** ao abrir/passar o mouse | Destaque `.vfx` (o open-vanburen chama de highlight) | [feito v23] o mesmo efeito de seleção vale para portas, objetos usáveis e containers sob o mouse. |
| **Luzes vermelhas sobre as portas do Vault** | `FX_ComputerBlinkRed_01` e/ou luzes do mapa (`LGTD`) | [hipótese] conferir qual entidade do Vault aponta para o efeito. |
| Clarão do tiro, fumaça, cápsulas, traçantes | `FX_MuzzleFlash*`, `FX_MuzzleSmoke_01`, `FX_BrassEject*`, `FX_Tracers*`, `FX_WP_<arma>_<modo>_01` | [feito v23] o `.veg` de ataque citado no protótipo da arma (`FX_WP_<arma>_<modo>_01`) toca a cada golpe, com o som dele (`WAVFile`). |
| Impactos | `FX_HitBloodStandard_01`, `FX_HitBloodHighVelocity_01`, `FX_HitElectrical_01`, `FX_HitFire_01`, `FX_HitLaser_01`, `FX_HitRicochetMetal_01` | [feito v23] elétrico → `FX_HitElectrical_01`, fogo → `FX_HitFire_01`, bala → `HighVelocity`, corpo a corpo → `Standard` ([hipótese] da escolha). |
| Lança-chamas, laser | `FX_FlamerConeLarge_01`, `FX_LaserBeam_01`, `FX_WP_Flamethrower_*`, `FX_WP_LaserPistol_*` | Falta (precisa de raios/rastros). |
| Passos | `FX_FootL_/FootR_Hum_<chão>_Base_01`, `FX_FootF/H_FloatingEyeBot_*` | O som já toca; falta o efeito visual (poeirinha) em cada passo pelo material do chão. |
| Explosões, vidro, faíscas, chuva | `FX_Explosion*`, `FX_GlassShatter*`, `FX_SparkShower*`, `FX_WeatherRain*`, `demo_rain/snow/wind` | Falta (sem uso nos mapas da demo, exceto pelos scripts). |
| Partes dos `.veg` ainda não desenhadas | **raios** (lightning), **rastros** (trails), **modelos** e **luzes** | [feito v23] raios, modelos (discos da seleção), tinta no modelo, luzes (iluminam os personagens) e **som**. Faltam os rastros (trails). |

## 3. Animações (por que no original parecem "mais lisas" e em maior número)
Os humanos têm **93 clipes** cada (`HumM_*`, igual para `HumF_*`). O F3VB usa **7 papéis**: parado, andar, correr, ataque, dano, morte e
abrir. Faltam:

1. **Transição entre clipes (blend).** [feito v23] mistura de 0,25 s (smoothstep, posição/escala lineares e rotação por slerp), como o
   `EaseControlIn/Out` do Granny que o F3.exe importa. Portas não misturam.
2. **Clipes de transição:**
   - `Def_Una_to_Com` / `Com_Una_To_Def`: entrar e sair do modo de combate;
   - `ProneB/ProneF_*_to_Com`: levantar do chão;
   - `Com_*_Laydown_*`: deitar.
3. **Variação parada (fidgets):** `Def_Una_Fidget_MedSkill_01/02`, `Def_1H_Fidget_01`, `Def_2HH_Fidget_01`.
4. **Equipar e guardar:**
   - `Com_*_Equip_01`, `Com_*_Unequip_01`, `Com_1H_Switch_Weapons_01`;
   - `Com_Una_Armor_Equip_01`, `Com_Una_Helmet_Equip_01`;
   - `Com_*_Maintenance_01`.
5. **Reações:**
   - esquiva: `Com_*_Dodge_01`;
   - atordoado: `Com_*_Stunned_01`;
   - derrubado: `Com_*_Knock_ProneB/ProneF_01`;
   - dano várias vezes: `*_DmgFrMult_01`;
   - dano andando ou correndo: `Com_Una_Walk_DmgFr_01`, `Run_DmgFr`.
6. **Estados:**
   - mancando: `Com_Una_Limp_01` (com pouca vida);
   - correndo com medo: `Com_Una_PanicRun_01`;
   - no chão: `ProneB/ProneF_Una_Idle_01` e `_Twitch_01`.
7. **Variação de ataque:**
   - socos e chutes: `Punch_Jab_01/02`, `Kick_Roundhouse`, `Kick_Snap`;
   - armas: `Gun_Butt`, `Gun_Burst`, `Gun_Sweep`, `Gun_NoRecoil`;
   - armas de lado: `Side_Gun_*`;
   - corpo a corpo: `Melee_Slash` / `Melee_Thrust`, `2HC_Melee_Slash`;
   - arremesso: `Throw`.
8. **Usar e pegar:** `Def_Una_Use_01`, `Def_Una_Pickup_01`, `Com_Una_Pickup_01`.

[feito v23] 16 papéis (eram 7): parado, andar, correr, ataque, dano, morte, abrir, parado em combate, variação (fidget a cada 12–25 s),
entrar e sair do combate, pegar, usar, mancar (vida abaixo de 1/3), esquiva e pânico. O humano acha 15 dos 16 na demo. Ainda faltam:
equipar/guardar, derrubado/no chão, variações de ataque por modo.

## 4. Áudio
| Falta | Na demo | Situação |
|---|---|---|
| Presets de som `.psf` (19) | Raio de som cheio e de silêncio (`FullSoundRadius` / `NoSoundRadius`), volume e tom aleatórios, sequência. | [feito v23] `sound_data.cpp` + `sound_scape.cpp`: distância, pan, sorteio, volume/tom, intervalo entre repetições. |
| Grupos `.gsf` + ducking (`FO3.gls`) | `Sfx01`, `Dialog`, `Music` (máximo de sons simultâneos, abaixar a música na fala). | [feito v23] limite por grupo e ducking pela matriz do `.gls` (na demo a matriz é toda 0 e só o `footstep01.psf` está num grupo). |
| Música interativa `.sco` / `.pce` | `F3.sco` + peças `MA1_PS2.pce`... (segmentos, finais, saltos — sistema "Giants"). | [feito v23] a peça do menu sai do `.pce` (start A1, A2, laço A3) e termina com o final `MA1_END`. No jogo o original não toca música ("PlayMusic() unimplemented" no F3.exe). |
| Instâncias de som do mapa | `AMB_WindBlowing.psf` ×10, `AMB_CoyoteHowl.psf` ×5, `FX_FireExtraLarge.psf` (Junktown); `AMB_ComputerBleeps.psf` ×6 (Vault). | [feito v23] cada uma é um emissor em laço no ponto do mapa. Antes o vento tocava fixo em todo mapa, até no Vault. |
| Som dos efeitos | `FX_ElecGeneratorActive`, `FX_FireOilBarrel`, `FX_GroundBlowingDust`, armas, explosões... | [feito v23] efeito `SOUND` de cada `.veg` (`PresetFile` ou `WAVFile`, `Looping`). |
| Passos | `footsteps.psf`, `FX_Foot_Hum_<chão>_Base.psf` | [feito v23] pelo preset (sorteia 01..04, volume/tom, raio 10/45). |

## 5. Mundo, portas e scripts
| Falta | Situação |
|---|---|
| **Porta abrindo com animação** e brilho | A porta abre (script e clique) e toca o som; falta conferir a animação `A_PlayAnim` em todas as portas e o brilho (seção 2). |
| Containers trancados (perícia) | O fluxo de perícia existe para portas; ligar a containers. |
| Luzes do mapa (`LGTD`/`LVLD`) por ponto | O mapa usa os lightmaps; as luzes dinâmicas (lâmpadas vermelhas, tocha) faltam. |
| Telhado esmaecendo (0,45 s) | Some na hora. |
| Combate por turnos | O original alterna entre tempo real e turnos; o F3VB é tempo real (de propósito). Turnos fica como opção futura. |
| Navmesh | O F3VB usa A* na grade do chão do mapa. Falta conferir se o original tem uma malha própria nos `.map`; nenhum recurso separado de navmesh foi achado. |

## 6. Combate e números
- [feito v22.4] **dano das armas de fogo e energia** vem da munição (`GIAM [1]/[2]`). Até o v22.3 o `GIWP [1]/[2]` era lido como dano,
  mas é **tipo de munição** e outro número. Exemplos:

  | Arma | Antes | Agora |
  |---|---|---|
  | Minigun | 2-20 | 12-24 |
  | 9mm | 12-15 | 5-12 |
  | Lança-chamas | 15-20 | 45-90 |
  | Cattle Prod | 19-15 | 12-20 (igual ao print) |

- Munição gasta e recarga (pente `7/20` no print): o F3VB mostra o pente cheio do protótipo, mas ainda não gasta munição.
- Soco desarmado 1-2 (print). Falta o bônus de dano corpo a corpo, que vem dos atributos.

## 7. O que o v23 fez desta lista e o que sobra (ordem sugerida para o v24)
Feito no v23: itens 1 a 4 da ordem anterior (menu de contexto, seleção, brilho de porta; blend e 16 papéis; efeitos de arma, raios,
impactos; áudio completo com `.psf`/`.gsf`/`.gls`/`.pce`), além de vídeos no Linux/Android, tela de pré-configuração e mods.
Sobra, em ordem:
1. Mapa da área (`AreaMap`/`MiniMap`) + `Feedback.int`.
2. Munição gasta, recarga, containers com perícia, NPC vivo com inventário (troca).
3. Tamanho do fogo do carro e da tocha (comparar com o print), rastros (trails) do VEG, luzes dinâmicas do mapa (`LGTD`).
4. Animações que faltam: equipar/guardar, derrubado/no chão, variações de ataque por modo; tinta da seleção também na cabeça.
5. Telhado esmaecendo (0,45 s) e combate por turnos opcional.

## 8. O que o v23.1 fez desta lista (19/11) e o que sobra
Feito no v23.1 (detalhes em `docs/ANALISE_V23_1.md`):
- `Feedback.int` no lugar do aviso verde (no jogo).
- Munição gasta, recarga (caixa `.AMO` do mesmo tipo), "Out of ammo."; arma na mão troca o modelo e as animações do jogador.
- Rastros (trails) dos `.veg`; pegada + poeira a cada passo; luzes do mapa iluminam em tempo real (sol, luzes pontuais, sombras).
- Animações: sacar/guardar, recarregar, derrubado/no chão/levantar, ferido andando/correndo, pane (tremendo), atordoado, arremessar.
- Tinta da seleção conferida no corpo inteiro, cabeça incluída (prints `autoteste_8_selecao.bmp` e `autoteste_9_eyebot_pane.bmp`).
- Telhado esmaecendo em 0,45 s.
- Eyebot em pane + conserto; gerador + computador do suporte de vida (sequência inteira do Vault no jogo).
- Containers trancados: a demo não tem nenhum (não há texto de tranca para container no `.stf`) — nada a portar.
Sobra:
1. Mapa da área (`AreaMap`/`MiniMap`): falta gerar a imagem do mapa.
2. Tamanho do fogo do carro/tocha conferido com um print do original.
3. Troca com NPC vivo (nenhum script da demo chama `StartStore`), soltar item no chão, ordenar o inventário.
4. Combate por turnos opcional.

## 9. O que o v23.2 fez desta lista (20/11) e o que sobra
Feito no v23.2 (detalhes em `docs/ANALISE_V23_2.md` e `docs/CONFERENCIA_V23_2.txt`):
- **Porta do Vault na mesa**: a engrenagem rola ao abrir. O terminal `DS_Mesa_Console` aparece, fica ciano e abre a porta pelo script.
- **`A_PlayAnim` com a tabela inteira do `F3.exe`** (515 animações): todas as portas, os cães e o Eyebot. Isso fecha a linha "Porta
  abrindo com animação" da seção 5.
- **Modos de ataque do original** (`GWAM`): BURST / TARGETED / RELOAD, com AP e efeito por modo. Textos do registro do `F3.exe`.
- **Entidades com script de todos os mapas conferidas no jogo** e no autoteste, com print antes/depois:
  - Junktown: 14 janelas, 6 barris, 4 cães, lança-chamas e prateleira;
  - Vault: portas, Eyebot, gerador e computador;
  - Spelunking: 21 coiotes e 16 radescorpiões.
- **Morte do jogador** completa (corpo, registro, mundo parado, caixa do original).
- Ordenar o inventário por peso.

Sobra (ordem sugerida para o v24) — atualizado no v23.3:
1. ~~Colisão das portas~~ **feito v23.3** (porta fechada bloqueia o andar e o A*; `ANALISE_V23_3.md` §12).
2. **Linha vermelha no registro**: em nenhuma sessão do original no Wine (criação, conversa, combate, morte) apareceu linha vermelha;
   continua sem descobrir qual mensagem é.
3. ~~Soltar item no chão~~ **feito v23.3** (monte no chão com o modelo do item; clica para pegar de volta).
4. ~~Mapa da área~~ **feito v23.3**: na demo é o mapa automático do Pip-Boy, sem imagem do terreno (`ANALISE_V23_3.md` §11).
5. Tamanho do fogo: **conferido v23.3** no fogo do tambor (bate); o carro e a tocha não puderam ser vistos no original (o jogo travou no Wine).
6. **Combate por turnos** opcional; Metal (macOS/iOS).
7. **Hipóteses a confirmar** com o jogo original rodando:
   - o esquadrão 1 do jogador;
   - o ritmo da rajada (0,09 s);
   - o dano x2 do tiro mirado;
   - o AP da recarga (`GIWP[2]`).
