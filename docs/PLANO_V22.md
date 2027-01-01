# Plano do v22: gameplay completo, sons, inventário, portas/viagem e ragdoll

Base: a sua mensagem de 05/11/2026 (20:10), os **8 prints** do v21 rodando no seu PC, o `build_v21` do MSVC e uma conferência que rodei
na sandbox, nos arquivos da demo, para este plano. Mesma regra de sempre: tudo é testado primeiro na sandbox (wine + `--autoteste` +
`F3VBCheck --tudo`), e cada zip sai com nome próprio (`f3vb-starter-v22.zip`, depois `-v22b`...).

## 0. O que o v21 já confirmou no seu PC
- **O MSVC compilou o v21 inteiro: 66/66**, mais o `F3VBVideo32.exe`. O título sai certo ("F3VB Engine v21 - Van Buren (demo técnica)") e o
  ícone aparece na barra.
- **O brilho dos personagens voltou.** Medido no seu print do menu: o macacão do jogador está em 98, contra 104 antes do bug e 60 com o bug.
- **O vagão chega e para**, como no original (print do menu).
- **A criação de personagem bate com um 4º print** (ST/PE/EN/AG/LK 6, CH/IN 5, marcadas Firearms/Mechanics/Security). Todas as 13 perícias e
  os 11 derivados conferem. Já entrou no `test_v21` (agora são 4 prints).
- **Gameplay e combate funcionando de verdade** (prints 1-3): você matou os dois insurgentes, o registro mostra as mortes, e o "Você morreu."
  e o HEALTH real aparecem.

## 1. Bugs e faltas vistos nos seus 8 prints
| # | Print | O que se vê | Correção no v22 |
|---|---|---|---|
| 1 | 1, 3 | **Corpos mortos com ossos tortos** (insurgente caído "dobrado", membros atravessando o chão) | Conferir o clipe `ProneB_Una_Death_01`: o movimento da raiz no fim e a pose final. Medir na sandbox a altura de cada osso contra o chão no último quadro. Opções: corrigir a raiz pela altura do chão, escolher `ProneF` ou `ProneB` pelo lado do golpe, ou usar o **ragdoll** (item 6) |
| 2 | 2 | **Nome cru da instância** sob o mouse ("Communist_Insurgent_F100_TM_000") | Usar o nome do protótipo/`.stf` (texto do `EEOV`/`GCHR`, como "Communist Insurgent"); o nome da instância só no log |
| 3 | 2 | **Duas barras de vida** no mesmo NPC (uma acima do nome, outra no nome) | Uma barra só, presa à cabeça, e o nome acima dela |
| 4 | 2 | **NPC hostil com lança-chamas atacando colado** (alcance de arma de fogo usado como corpo a corpo) | Ataques dos NPCs pela arma de verdade (item 3): atirar de longe, manter distância, e animação de tiro/rajada/chama com som e efeito |
| 5 | 1 | "**Você morreu.**" em português num jogo em inglês | Textos do jogo em inglês (do `.stf` quando existir; senão um texto em inglês nosso); português só no log/docs |
| 6 | 4 | **Inventário com os "88" de exemplo** do `.int` (Total Weight 88-88, ST 88, Head/Body/Hand 88-88), **"Unarmed" duas vezes**, **SORT aberto** por cima (TYPE/WEIGHT/NUMBER), **quadro do boneco vazio** | Preencher todos os campos com os valores reais (SPECIAL, 13 perícias com o rótulo certo, resistências, armas). A lista SORT só abre ao clicar. O boneco 3D vai no quadro, como na criação. Itens de verdade (item 4) |
| 7 | 5 | **Borda do mapa ainda aparece nos cantos de cima** com zoom aberto (névoa branca) | O limite da câmera também deve contar a névoa/horizonte; com o FOV máximo, reduzir a elevação mínima ou o zoom perto das bordas |
| 8 | 7 | **Dica cortada à direita** ("point of viev") no quadro de descrição da criação | Quebra de linha pela largura real do quadro (a fonte do Windows é mais larga que a Gothic do original) |
| 9 | 8 | O menu em tela larga agora corta em cima (o enquadramento 4:3 do v21) | Comparar com o print 4:3 do original. Se ficar diferente demais, usar um meio-termo: 4:3 + laterais completadas com o próprio cenário, sem passar da borda do mapa |
| 10 | 6 | **Traços escolhidos** (Bruiser, Chem Reliant marcados) **não mudam os números** | Ler o efeito de cada traço no `.stf` (as descrições dizem, por exemplo, "-10 to Evasion, +4 to Combat Sequence" no Kamikaze) e aplicar ao clicar em Done |

## 2. Sons do jogo (seu pedido: "vários sons in-game")
Levantei na sandbox os **113 sons** da demo. Os que ainda não tocam no jogo:
| Momento | Som da demo |
|---|---|
| Passos (por material do chão) | `FX_Foot_Hum_{Sand,Asphalt,Metal,Wood,Carpet}_Base_01..04` (+ `footsteps`) |
| Ataques | `AttackPunch`, `AttackSwing_1/2`, `AttackHeavySwing_1/2`, `AttackLowPistol`, `AttackHighPistol`, `AttackSubmachinegun`, `AttackMinigun`, `AttackFlamer`, `AttackLaser` |
| Dano/morte/voz | `HM*`/`HF*` (humano homem/mulher), `MAFEYE*` e as outras famílias. O sufixo de 2 letras diz a ação (a decifrar) |
| Combate | `CombatSequenceStart/End`, `CombatBoxOpen/Close` |
| Portas, inventário, nível | `SlidingDoorOpen/Close`, `DS_Mesa_VEntrance_Open`, `InventoryPickUp/PutDown`, `LevelUp`, `Toggle`, `MonitorBeep` |
| Ambiente do mapa | `AMB_WindBlowing`, `AMB_CoyoteHowl`, `AMB_ComputerBleeps_01..08`, `FX_FireOilBarrel_01`, `FX_ElecGenerator*`, `FX_AirVentMist_01`, `FX_GroundBlowingDust_*`, `FX_GlassShatterMedium_01`, `Explosion` |

- **Sons posicionais (3D):** volume e lado (pan) pela distância do ouvinte (câmera/jogador).
- A native **`AttachSound`** (77 chamadas nos scripts, hoje sem efeito) e `RemoveSound` vão ligar os sons de ambiente que cada script põe nas entidades.
- O **material do chão** para os passos vem do material do triângulo que o `Ground` acerta.
- Som dos vídeos: confirmar no seu PC com o `logs\video32_log.txt` (correção do v21).

## 3. NPCs hostis e combate (seu pedido: "ataques de NPCs hostis")
- **Times de verdade:** as natives `GetTeam`, `SetTeamAttitude`, `CreateTeam`, `AddToTeam`, `GetTeamAttitude`, `GetSquadID` (cerca de 1.000
  chamadas nos scripts) passam a ter efeito. Insurgentes começam hostis a você se o script disser; os aliados ajudam.
- **IA de combate:**
  - perceber o jogador pelo Perception Range;
  - perseguir pelo caminho;
  - manter distância com arma de fogo e procurar ficar com linha de visão (raio contra o chão e as paredes);
  - fugir com pouca vida (se o script pedir).
- **Números de verdade:**
  - dano, alcance e munição da arma vêm dos protótipos `.WEA` (51 na demo) e `.AMO` (20);
  - HP dos protótipos `.CRT` (`GetMaxHP`/`GetCurrentHP` são 228 + 156 chamadas nos scripts);
  - a tabela de hipóteses do v21 sai.
- **Pontos de ação (AP):** cada ataque gasta o custo da arma (o "AP3" do soco), e os pontos recuperam com o tempo. Combate em tempo real,
  como você pediu, mas com o AP limitando a cadência. A barra mostra os AP restantes.
- **Efeitos:** clarão de tiro, fogo do lança-chamas (os `.VEG` da demo, que são 119 efeitos) e números de dano.

## 4. Inventário, itens e armas
- Itens de cada personagem a partir do inventário do protótipo (`EEOV` "inventory", por exemplo `WeaponsCattleProd.WEA` do `Default_PC`) e
  dos `ITM`/`CON` dos mapas (contêineres: 9 no Chiefs, 3 no Vault).
- Tela `Inventory` com tudo preenchido (item 1.6):
  - arrastar e soltar entre a lista e HEAD/BODY/HAND1/HAND2;
  - peso total vindo dos protótipos;
  - ordenar por tipo, peso e número.
- Equipar uma arma troca o "PUNCH/AP3" da barra pelo modo e custo da arma, e o modelo na mão (o `WP_*`).
- Apanhar do chão e abrir contêineres. Pilhar corpos.

## 5. Portas e viagem entre mapas
Levantado na sandbox:
- **Junktown** tem 2 portas, 2 pontos de entrada e **1 gatilho de viagem para `00_04_Tutorial_Vault` (entrada 1)**.
- O **Vault** tem **11 portas** e **1 gatilho de volta para o Junktown (entrada 2)**.

O que muda:
- **Portas (`.DOR`):** clique abre/fecha com a animação do protótipo e o som (`SlidingDoorOpen/Close`, `DS_Mesa_VEntrance_Open`). Porta
  fechada bloqueia o caminho no `Ground`. `LockDoor`/`IsLocked` passam a valer (fechaduras = perícia Security).
- **Viagem:** entrar no gatilho do tipo 2 → tela "LOADING!" → outro mapa no ponto de entrada certo, levando o personagem, a vida e os itens.
- Gatilhos do tipo script (`OnEnter` dos scripts), por exemplo as falas do tutorial.

## 6. Ragdoll do RPGGL como opção de morte (seu pedido)
O RPGGL v0.2 já está no projeto (`engine_test/rpggl/src/ragdoll.*`, 277 linhas). Tem corpos rígidos com cápsulas, juntas de esfera (cone +
torção) e de dobradiça, e resolve por **XPBD** em 8 subpassos. Tem humano (13 corpos/12 juntas) e quadrúpede (12/11), `Impulse()` para o
golpe e "dormir" quando para. Ele não depende de Windows nem de OpenGL e já passa nos testes headless da suíte (desvio das juntas de 1,3 a
1,8 cm).

Plano:
1. Copiar o núcleo para `viewer/src/ragdoll.*` (namespace `f3v`), trocando o `TerrainH(x, z)` do RPGGL pelo **`Ground::height`** do F3VB, que
   já acerta os triângulos do mapa.
2. **Ligar os corpos aos ossos do esqueleto Granny:**
   - humano: `Pelvis`, `Spine*`, `Head`, `*UpperArm`, `*Forearm`, `*Thigh`, `*Calf`, `*Foot`;
   - cachorro e criaturas: modelo quadrúpede.

   Na morte, o ragdoll nasce da **pose atual** (posição e velocidade dos ossos), recebe o impulso do golpe na direção do ataque e, a cada
   quadro, devolve as rotações para o skin da malha.
3. **Opção nas configurações:** `DeathMode=anim` (padrão, a animação de morte da demo) ou `DeathMode=ragdoll` (opção secundária). Também
   numa caixa da aba de opções do jogo.
4. **Teste headless:** cair no chão do Junktown e do Vault sem atravessar o chão (medir cada osso), dormir em menos de 3 s, nenhum NaN. E
   prints no `--autoteste`.

## 7. Diálogos, scripts e o que ainda não foi depurado
- **As 9 funções com erro** (scripts "10 Krieger": `N20`, `N21`, `NTA1_N20`, `NTA1_N21`, `RL1_N19`, `RL3_N17`, `RL5_N17`, `RL6_N17`; "13 Ike":
  `NTA2_N3`). Elas dão "pilha abaixo do início" ou "instrução inválida" quando chamadas fora do diálogo.
  - Rodar com os argumentos certos e rastrear a VM (instrução a instrução).
  - Ver se é erro nosso (`SWITCH`, `CASETBL`, `RETN` com argumentos) ou função que nunca é chamada direto.
- **Natives sem efeito** (o `F3VBCheck --tudo` lista): `A_PlayAnim`, `A_MoveToPosition`, `A_Wait`, `A_FloatingSpeechText` (fala flutuante),
  `A_Kill`, `ActivateEntity`, `FindEntity`, `GetPosition`, `Distance`, `SetFacingTarget`, `Hour`, `SecondsPassed`, `SetValue` (1.280
  chamadas), entre outras. Implementar na ordem do número de chamadas.
- Scripts de comportamento rodando a cada quadro (`OnUpdate`, `OnCreate`, `OnLoad`, `SecondsPassed`): patrulhas, falas ao passar, portas
  do tutorial.
- **Console da Mesa** (`DS_Mesa_Console.b3d`): decifrar a variante de superfície de 64 bytes em 377 (o Python falha igual). **Vaca** (`Cow`,
  mapa de teste): achar o modelo certo do protótipo.
- **Menus que faltam ligar:**
  - Pip-Boy com dados reais;
  - aba de vídeo (sombras, luzes dinâmicas, detalhe de textura e efeitos mudam o desenho);
  - Load/Save com a lista de jogos salvos (vários espaços);
  - teclas (`Options_Hotkeys`) gravando no `F3VB.ini`.
- **O que ainda não foi depurado:**
  - `.VEG` (119 efeitos);
  - `.PSF`/`.GSF`/`.GLS`/`.SCO`/`.TOK`;
  - texturas animadas;
  - fumaça e fogo dos mapas;
  - o mapa `98_CanyonWater01` (água).

  Cada um entra no `F3VBCheck --tudo`, com "OK/FALHA + motivo".

## 8. Conferência (sempre na sandbox, contra os arquivos da demo)
- `F3VBCheck --tudo` ganha:
  - portas e gatilhos por mapa;
  - itens e inventários dos protótipos;
  - armas e munição (dano, alcance, AP);
  - os sons que cada ação vai tocar (o arquivo existe?);
  - todos os `.VEG`;
  - a lista de natives com 0 chamadas sem efeito como meta.
- `F3VB.exe --autoteste` ganha:
  - abrir uma porta e atravessar;
  - viajar Junktown → Vault → Junktown;
  - equipar uma arma e atirar;
  - um NPC hostil atacando sozinho;
  - morte por animação e por ragdoll (pés/ossos no chão);
  - pico do som em cada ação (passo, tiro, porta).
- `CONFERENCIA_V22.txt` com cada pedido desta mensagem e cada um dos 8 prints.

## 9. Ordem de trabalho
1. Correções rápidas dos prints: nome do NPC, barra única, textos em inglês, dica cortada, inventário preenchido, borda nos cantos.
2. Sons (passos, ataques, dano/morte, portas, ambiente, posicional) e `AttachSound`.
3. Armas e munição dos protótipos, AP e IA hostil com times. Morte com os ossos corrigidos.
4. Ragdoll do RPGGL (`DeathMode`).
5. Inventário e itens; portas; viagem entre mapas.
6. As 9 funções da VM, as natives de comportamento e a fala flutuante.
7. Console da Mesa e vaca; menus restantes; `.VEG`.
8. Docs, testes, `CONFERENCIA_V22.txt`, pacote `f3vb-starter-v22.zip` e backup em `M1\v22-trabalho\`.
