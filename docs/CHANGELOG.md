# Histórico de versões do kit

## v24.3 (2026-12-31): rede por IP nos dois jogos, o que faltava do Tactics e do Van Buren
Conferência: `docs/CONFERENCIA_V24_3.txt`. Porcentagens: **`docs/PORCENTAGENS_V24_3.md`**. Rede: **`docs/REDE.md`**.

- **Rede por IP:** Van Buren com Van Buren, Tactics com Tactics (Skirmish, Assault, Capture the Flag, Scavenger).
- **Tactics:** consumíveis, livros, armadilhas, kits, veneno, radiação e vício; escadas e dutos; veículos com canhão, dano e poeira; IA que se
  cura, joga granada e troca de arma; escuro; sons de ambiente e música que a própria missão pede; painel de turno original.
- **Van Buren:** traços, crítico, falha, evasão, cansaço, dificuldade; turnos opcionais; granadas; Medic e Steal; descanso e notas do Pip-Boy; ficha
  `.CRT`; `tokens.TOK`; chuva, neve, vento, rastro e colisão dos efeitos; opção `Weather`.
- **Consertos:** morte no meio da queda; veículo consertado que quebrava ao carregar; botão Multiplayer.
- **Versão:** 24.3 (Android `versionCode 35`, `0.24.3`).

## v24.2 (2026-12-30): o Fallout Tactics com a interface, os vídeos e a campanha do original
Conferência: `docs/CONFERENCIA_V24_2.txt`. Diferenças para o original: **`docs/DIFERENCAS_TACTICS_V24_2.md`**. Arquivos:
**`docs/FORMATOS_TACTICS.md`**. Análise: `docs/ANALISE_V24_2.md`.

- **Tactics, telas:** menu, criação, carregar, opções, créditos, barra, mochila, troca, ficha, perks, Pip-Boy, mapa-múndi, recrutas, morte e
  vitória com a arte, as fontes e as posições originais. Cursores, dicas e registro de texto do jogo.
- **Tactics, vídeos:** todos os que o original toca, na hora certa e com som.
- **Tactics, regras:** salvar no meio da missão, perks, traços, encontros no caminho, troca por valor, tiro mirado, feridas, frases de
  combate, veículo que segue o esquadrão, dificuldade, violência e filtro de palavrões.
- **Consertos:** tiros que batiam no muro com o alvo à vista; falas perdidas depois de um evento; `Goto Mission`; saída fechada em mapas
  sem gatilho; cursor invisível sem a demo; no Windows, quem só tinha o Tactics ficava preso no pedido da pasta da demo; recrutas que o original não mostra.
- **Robôs:** missões por atalho, campanha de verdade e um que joga os dois jogos pela tela.
- **Versão:** 24.2 (Android `versionCode 34`, `0.24.2`).

## v24.1 (2026-12-30): Tactics separado no launcher, com campanha, turnos e esquadrão; animação na placa, LOD e cache de texturas
Conferência item por item: `docs/CONFERENCIA_V24_1.txt`. Análise: **`docs/ANALISE_V24_1.md`**. Próxima: `docs/PLANO_V24_2.md`.

- **Launcher:** PLAY FALLOUT TACTICS antes de PLAY VAN BUREN; cada um abre sem o outro.
- **Tactics, conferido com o original no Wine:** mapa na orientação certa (estava girado 180°), luz do dia, borda, retratos, barra, mochila
  inicial, corpo pela armadura, fórmulas.
- **Tactics, novo:** campanha, mapa-múndi, bunkers, recrutas, esquadrão, turnos, objetivos, falas, gatilhos, IA por tabela, perícias, níveis,
  veículos, música e vozes. SKIP MISSION na pausa.
- **Veículos:** entrar, dirigir e chegar à saída nas missões 4, 8, 9 e 10.
- **Consertos:** pessoas, objetos e veículos desenhados altos demais; raiders corriam parados; gente presa entre outras; armadura de couro sem AC.
- **Motor:** animação dos personagens na placa, LOD dos personagens, `RenderScale` no Direct3D 12, cache das texturas comprimidas.
- **Terceiros:** minimp3 (CC0) para as vozes e músicas `.mp3`.
- **Versão:** 24.1 (Android `versionCode 33`, `0.24.1`).

## v24 (2026-12-29): Fallout Tactics experimental em código próprio, otimização da engine, HUD completo e teclas virtuais
Conferência item por item: `docs/CONFERENCIA_V24.txt`. Análise: **`docs/ANALISE_V24.md`**. Tactics: **`docs/TACTICS.md`**.

- **Tactics (experimental):** opção no menu principal; 9 cenas de teste, 22 missões, 5 bunkers, tutoriais e encontros; andar, 3 posturas,
  armas com modos, 8 mortes, IA com patrulha, portas, baús, saque, mochila, cura. Código próprio, sem nada do FreeFT (GPL).
- **Vulkan:** resolução do 3D separada da interface (`RenderScale`), passadas sem carregar/guardar à toa, 3 níveis de shader, triângulo de tela
  cheia quando a placa não copia, descritores sob demanda, `PreRotation` (desligado por padrão).
- **Culling** do mapa, dos personagens e da sombra. Desenhos iguais seguidos viram um.
- **Perfis de gráfico:** fraco, celular, PC. No Android o perfil sai do nome da placa na primeira vez. MSAA só oferece o que a placa aceita.
- **HUD completo:** driver, 1% pior, CPU, memória do jogo, temperatura, triângulos; 4 cantos, vertical ou horizontal, tamanho.
- **Controles virtuais:** alavanca e teclas de PC na tela, teclado inteiro, vários dedos ao mesmo tempo, tamanho, opacidade e lado.
- **Android:** tela cheia de verdade e recorte da câmera, marcos dos primeiros quadros, pilha do travamento, modo seguro.
- **Versão:** 24.0 (Android `versionCode 32`, `0.24.0`).

## v23.6 (2026-11-27): só Vulkan e Direct3D 12, faca gigante, painel NOME/IDADE/SEXO da criação, textos em inglês
Conferência item por item: `docs/CONFERENCIA_V23_6.txt`. Análise: **`docs/ANALISE_V23_6.md`**. Plano: `docs/PLANO_V23_6.md`.

- **O OpenGL saiu do Windows, do Linux e do Android:** Windows Vulkan (padrão) + Direct3D 12; Linux e Android só Vulkan. Saíram o
  `backend_gl.cpp`, os contextos WGL/GLX/EGL, o `GLDebug`, o `opengl32` e as ferramentas só de OpenGL (`F3VBViewer`,
  `F3VBMapViewer`, `F3VBMobileLinux`). Um `.ini` antigo com `gl46`/`gles32` vira `vulkan`. Nenhum binário importa GL/EGL.
- **Android:** manifesto exige Vulkan; ASTC 4×4 sempre, em qualquer GPU (mesmo com BC disponível); RGBA8 só sem ASTC.
- **Linux:** superfície XCB quando o driver não tem a Xlib (SwiftShader); `F3VB_TEST_ASTC=1` testa a regra do Android em Vulkan.
- **Faca gigante:** a escala crua do v23.5 (esqueleto parado) agora vale só para cenário (DOR/USE/CON); armas na mão voltam ao
  normal. Autoteste novo: tamanho das armas na mão dos NPCs.
- **Criação de personagem:** o painel `CharGen_NAS.int` do original (nome selecionado ao abrir, idade 0–99 em dígitos, homem/
  mulher, DONE/Enter), medido no Wine. Idade padrão 21.
- **"Targeted attack on entity.":** medido no Wine: uma linha por ordem de ataque, sem juntar repetidas — o F3VB já faz igual.
- **Inglês:** título da janela "Van Buren (tech demo)", caixas de erro e seletor de pasta traduzidos.
- **Versão:** 23.6 (Android `versionCode 31`, `0.23.6`).

## v23.5 (2026-11-27): o Vault inteiro como o original (portas, kits na mão, gerador, computador, prateleira) e o que faltou do v23.4
Conferência item por item: `docs/CONFERENCIA_V23_5.txt`. Análise: **`docs/ANALISE_V23_5.md`**.

- **Portas do Vault:** a folha da porta agora aparece. Eram duas causas: a escala da malha com esqueleto parado e o alfa da
  textura (só `*IMAGE_ALPHA*` recorta, como no D3D do original). A caixa de clique e o bloqueio da porta fechada passaram a ter
  o tamanho certo.
- **Clique pela caixa do modelo:** vale para portas e objetos. A porta do elevador, sem script, abre no clique, como no original.
- **Player.amx da demo ligado ao jogador:** os kits são conferidos NA MÃO, com 845/846/847 em vermelho, e os kits vão para a mão.
- **Gerador e computador:** o gerador exige o Tool Kit na mão; o computador liga o suporte de vida depois do conserto.
- **Prateleira:** mostra os 3 itens da instância do mapa e o título "Storage Shelf", como no original.
- **Objetos fora do disco de luz:** continuam desenhados; só personagens somem no escuro.
- **Cursores:** mão (`UseCursor`) e pegar (`PickupCursor`), como no original.
- **Fogo dos carros:** `MaxParticles` é o limite do sistema sempre, e os decalques ficam no chão sob o efeito. Conferido no Wine.
- **`DamageLog=0`:** desliga a linha vermelha de dano.
- **Teste novo `F3VB_VAULTTEST=1`:** 22 verificações do Vault (`logs/autoteste_vault.txt`).

## v23.4 (2026-11-26): bugs do v23.3 (OpenGL, tela Setup, Cattle Prod), interface do mundo como no original, base do Fallout Tactics
Conferência item por item: `docs/CONFERENCIA_V23_4.txt`. Análise: **`docs/ANALISE_V23_4.md`**.

**OpenGL (o jogo fechava no PC do autor ao carregar o mapa; NVIDIA)**
- Conferência de cada desenho antes do backend (índices/vértices fora do buffer = descartado + linha no log), em todas as APIs.
- Envios de textura antigos descartados quando a textura é recriada (nível RGBA8 + nível BC1 no mesmo objeto).
- Registro de travamento também para abort, std::terminate, chamada pura e parâmetro inválido; o filtro é recolocado depois de
  abrir o renderer e a cada carregamento (o driver pode trocá-lo).
- Marcos do carregamento no log; `GLDebug=1` no `.ini` manda as mensagens do driver OpenGL para o log.
- GL ES só no Android; no PC: OpenGL 4.6, Vulkan (+ Direct3D 12 no Windows).
- Valgrind: valor sem inicializar em `light_for` corrigido.

**Tela Setup:** seta do mouse visível no Windows e no Linux; navegação por setas/Enter/Tab/Esc e pelo controle.

**Cattle Prod:** raios presos às juntas do corpo durante o tremor (Stunned) e depois a queda, como o `FX_HitElectrical_01` do
original; o jogador começa desarmado (PUNCH), como o original (`StartArmed=1` volta ao antigo).

**Interface do mundo (prints do walkthrough)**
- Nome do objeto usável ao lado do cursor ("Multi-Monitor Computer"); Look em tarja em cima do objeto.
- Janela de saque solta sobre o corpo/container (Done / Take All), sem abrir o inventário.
- Registro em vermelho (porta trancada, falta o kit, dano no jogador), branco ("You unlocked the door.") e verde.
- Inventário: nome + linha em branco + descrição, também do item sob o mouse.
- Som "" pedido no final da música (log "som : nao existe na demo") corrigido.

**Fallout Tactics (base do v24):** leitor `.bos` (ZIP) + inflate próprios; `F3VBCheck --ft <pasta>` leu 4.007 arquivos de 5 `.bos`
do autor sem erro de CRC.

**Desenvolvimento:** `F3VB_UITEST=1` (computador, Look, saque, registro, fogos) e `F3VB_SHOCKTEST=1` (choque quadro a quadro).

## v23.3 (2026-11-23): o original rodando no Wine (perícias, câmera, interface, fogo), compressão de texturas BCn/ASTC, erro do MSVC
Conferência item por item: `docs/CONFERENCIA_V23_3.txt`. Método e medições no original: **`docs/ANALISE_V23_3.md`**.

**Erro de compilação no MSVC (C2589 em `test_v23_1`)**
- `NOMINMAX` antes de todo `#include <windows.h>` + `add_compile_definitions(NOMINMAX)` no CMake do MSVC.
- `tools/wincross/checar_windows.sh` compila os 99 alvos para Windows com um `windows.h` que imita o do SDK (as macros `min`/`max`),
  para pegar esse tipo de erro antes de chegar no PC. Teste `test_windows_headers.py`.

**Compressão das texturas do mundo** (novo, codificadores próprios em `texcomp.cpp`, nada baixado na compilação)
- Android (OpenGL ES 3.2 e Vulkan): ASTC 4×4. PC (OpenGL 4.6, Vulkan, Direct3D 12; Linux também OpenGL ES): BC1/BC3. Sem ASTC no PC.
- 240,9 MB de texturas na placa viram ~34 MB (BCn) ou ~60 MB (ASTC). Sem o formato na placa: RGBA8 como antes.
- Opção "Texture compression" no menu e `TextureCompression=auto|off` no `F3VB.ini`.
- Teste `test_texcomp` (PSNR e conferência com um decodificador independente) e item no autoteste.

**Perícias da criação de personagem medidas no original** (um atributo por vez, no Wine)
- Firearms/Melee +50 fixo (era 10×AG: dava 200 em vez de 150 com AG 10); Unarmed 2ST+EN; Barter/Persuasion 3CH; Deception 2CH+IN;
  Mechanics/Medic 2IN+PE; Outdoorsman 2PE+EN; Science 3IN; Security/Sneak 2PE+AG; Steal PE+2AG; LK não entra; marcar +20.
- Derivados conferidos (AP 20+AG, carga 25+25ST, sequência 2PE, crítico LK%, ...); resistências "-0%"; idade 21.

**Câmera como no original**
- Começa com azimute 0, centrada no jogador (estava girada 180°). Fora do mapa é preto.
- `Home` centra no jogador, como o CameraReset do original.

**Interface como no original**
- Nome ao passar o mouse e fala no mundo em caixa escura translúcida com texto branco; a fala não vai mais para o registro.
- Registro: ações do jogador em verde, textos do jogo em branco; a morte de NPC não escreve nada.
- Menu de contexto: caixa preta, borda cinza, texto branco. Diálogo: opções brancas, amarelas com o mouse.
- Inventário: "None", "Unarmed", "-/-" como o original. Perícias marcadas na cor do original.
- Criação de personagem: o título "OPTIONAL TRAITS" aparece inteiro (a moldura cinza cobria) e sem as setas de rolar.

**Sobras do v23.2**
- Porta fechada bloqueia o caminho (andar e A*); aberta, libera.
- "Drop to world": a lixeira do inventário larga o item num monte no chão; clicar no monte abre "On the ground" para pegar de volta.
- Pip-Boy refeito como o original: abre com os logos; ALARM, TASKS (área → tarefa → entradas na tela de cima), MAPS (mapa automático:
  o explorado em preto, o trapézio vermelho da câmera, o "1" do jogador), DOWNLOADS; data 18 OCT 2253 e hora nos dígitos.
- Linha vermelha do registro: não apareceu no original em nenhuma sessão.

**Sombras no Vulkan** (PC e Android) ficavam espelhadas em relação ao OpenGL: o shader invertia o `uv.y` da imagem de sombra como no
Direct3D 12. Corrigido; os prints do OpenGL e do Vulkan ficam iguais.

**Fogo**: o fogo médio do tambor foi comparado com o original no mesmo lugar: o tamanho bate (±30%). A hipótese "partículas ×10
grandes demais" estava errada. O carro e a tocha não puderam ser vistos no original (o jogo travou/fechou no Wine; ver a análise).

**Versão**: v23.3 (Android versionCode 28 / 0.23.3).

## v23.2 (2026-11-20): entidades e scripts como no original, modos de ataque, textos do F3.exe, porta do Vault na mesa, morte do jogador
Conferência item por item: `docs/CONFERENCIA_V23_2.txt`. Estudo do original e comparação com o open-vanburen: **`docs/ANALISE_V23_2.md`**.

**Porta do Vault na mesa (Junktown) e o terminal**
- A engrenagem aparece e rola para a esquerda ao abrir; o terminal `DS_Mesa_Console` aparece e fica ciano com o mouse em cima.
- O script do console abre a porta: `A_PlayAnim(porta, 514)`, com o som `DS_Mesa_VEntrance_Open`.
- Causa do erro: modelos v3 sem esqueleto já vêm na escala do mundo.

**Tabela de animações dos scripts lida do `F3.exe`** (id = 514 − posição do sufixo a partir de `_Open_In`): 515 animações.
- Os cães deitam e levantam.
- O Eyebot treme em pane e é o script que o levanta depois do conserto.
- As portas abrem e fecham pelo 5º argumento.
- Qualquer clipe pedido é carregado na hora.

**Modos de ataque do original** (`GWAM` da arma): SINGLE / BURST / TARGETED / SLASH / THRUST / BUTT SMASH / RELOAD.
- A barra mostra o modo e o AP ("BURST" / "AP18"), o ícone do tiro mirado e o da recarga.
- Clique direito no botão da arma troca o modo.
- A rajada dispara as N balas. O tiro mirado dá dano x2 e acerto −20.
- O efeito do disparo vem do próprio modo (o lança-chamas usa `FX_FlamerConeLarge_01`).

**Textos do registro do `F3.exe`**: `Reload!`, `Out of ammo for this weapon.`, `You begin to sneak.` / `You stop sneaking.`,
`Targeted attack on entity.` / `on floor.`, `You start to attack yourself...`, `You talk to yourself...`, `You have died.`
(os inventados saíram).

**Junktown**
- 14 janelas (o vidro quebra com tiro e some) e 6 barris (explodem e viram o barril estourado) são alvos de verdade.
- 4 cães deitam e levantam pelo script.
- O lança-chamas do insurgente solta a chama.
- A prateleira com script roda `OnOpen`/`OnClose`.

**Spelunking**
- 21 coiotes e 16 radescorpiões passeiam pelo script. Não atacam sozinhos: os coiotes são WARY e os radescorpiões, neutros.
- Quando apanham, revidam.
- Os radescorpiões da demo usam o modelo humano `HumFWir` (não há modelo de radescorpião na demo).

**Vault**
- A porta do elevador (sem script) abre no clique.
- A do Supervisor não tem clipe de abrir na demo e fica fechada, como no original.

**Morte do jogador**
- O corpo cai, o registro mostra `-You have died.` e o mundo para.
- Depois de 4 s abre a caixa `You have died.`; DONE volta ao menu.

**Correções do mundo dos scripts**
- `ClearActions` não apaga mais o que o script acabou de enfileirar no mesmo quadro.
- Os animais (`00_Animals_*`) e quem tem Percepção 0 (janelas, barris) não recebem a mensagem de percepção.
- O jogador está no esquadrão 1 (**hipótese**; o `OnAttacked` dos bichos usa o esquadrão do atacante).
- A criatura com script que virou inimiga por ter apanhado revida pelo combate do motor.
- Depuração: rastreio de `CALL` do script (`F3VB_TRACE_SPEL`, `F3VB_TRACE_BREAK`) e `F3VB_AT_JUMP`.

**Interface**
- Guardar a arma tira o desenho dela do botão.
- SORT WEIGHT ordena pelo peso.

**Autoteste**: 132 itens (eram 104), com prints antes/depois de cada evento com script.

## v23.1 (2026-11-19): renderizador com 4 APIs, luz e sombras de verdade, controle, animações e consertos do Vault
Conferência item por item (v23 + v23.1): `docs/CONFERENCIA_V23_1.txt`. Análise e achados: `docs/ANALISE_V23_1.md`. Controle: `docs/CONTROLE.md`.

**Renderizador (`viewer/src/gfx/`)**
- O jogo continua escrevendo OpenGL 1.x; o `gfx/include/GL/gl.h` desvia as chamadas para `fx_*` (`gl1_front.cpp`), que grava o quadro
  (vértices, uniforms std140, chave de pipeline) e entrega a um **backend**: **OpenGL 4.6** (cai até 3.3) / **OpenGL ES 3.2**
  (`backend_gl.cpp`), **Vulkan** (`backend_vk.cpp`, SPIR-V gerado por `tools/gerar_spirv.sh`) e **Direct3D 12** (`backend_d3d12.cpp`,
  HLSL compilado na hora pelo `d3dcompiler_47`). Todas as bibliotecas são carregadas na hora (sem dependência no link).
- Windows: OpenGL 4.6, Vulkan, DX12. Linux: OpenGL 4.6 (GLX), OpenGL ES 3.2 (EGL), Vulkan — **um binário só** (o `F3VB_GLES` acabou).
  Android: OpenGL ES 3.2 ou Vulkan. Se a API escolhida não abre, o jogo volta para a padrão e escreve no log.
- Vulkan conferido com `VK_LAYER_KHRONOS_validation`: 0 mensagens no autoteste inteiro.

**Luz e sombras de verdade (PBR simples)**
- Sol (a luz mais distante do mapa, se vem de cima) ou sol padrão nos mapas abertos sem luzes; as outras luzes do mapa e as dos efeitos
  viram luzes pontuais; ambiente do `env_a`. Sombra em tempo real (mapa de 2048, ajustável) no lugar das sombras redondas.
- Exposição por mapa calibrada pelo lightmap do original (o mapa fica com o mesmo brilho médio). `Lighting=realtime|original`, `Shadows`.

**Controle (gamepad)** nas 3 plataformas (XInput, evdev, Android), mapeado como o teclado/mouse do jogo (ver `docs/CONTROLE.md`).
**Teclado físico e mouse no Android** (teclado numérico, Delete, botões e roda do mouse).

**Câmera e escuridão do original**: `CameraStyle=original` (quase de cima, campo largo, como a demo) ou `f3vb`; `Darkness=original|medium|
light|off` (o original só clareia em volta do jogador). Opções no launcher.

**HUD de desempenho** (canto superior direito, 3 plataformas): API, FPS, RAM usada/total, plataforma, nome da GPU. `PerfHud=1/0`.

**Animações**: 13 papéis novos: derrubado, no chão, levantar, andar/correr ferido, golpe múltiplo, recarregar, sacar, guardar, arremessar,
atordoado, tremendo (pane), em pé. Morte com queda antes; reação ao golpe (derrubado com ≥ 40% da vida). **A arma na mão troca o boneco
do jogador** (modelo da arma e animações da classe Una / 1H / 2HH). **Munição gasta, recarga** (consome a caixa certa) e "Out of ammo.".

**Vault: Eyebot quebrado e consertos** como na demo: o script põe o Eyebot em pane (tremendo no chão, raio + faíscas + som) e
**Mechanics - Repair** conserta (ele levanta). O **gerador** também: o script troca a fumaça pelo efeito ligado e, depois, o computador liga
o suporte de vida. Correções: os efeitos presos pelos scripts eram apagados logo depois; a lista de perícias do script crescia a cada
chamada (heap da VM não zerado); objetos sem vida apareciam "feridos" (o gerador oferecia Medic).

**Efeitos**: **rastros** das partículas (`VFXPARTICLETRAILTYPE_LINE`: faíscas, traçantes, cápsulas, explosões); **pegada + poeira** a cada
passo (`FX_FootL/R_Hum_<chão>_Base_01`); **telhado esmaecendo** em 0,45 s.
**Interface**: avisos do jogo na tela do original **`Feedback.int`** (`FeedbackOriginal=1`).
**Ícone** do `.exe` também na janela do Linux (`_NET_WM_ICON`), no AppImage e no APK.

## v23 (2026-11-17): efeitos, animações e interface do original; som completo; vídeos no Linux/Android; pré-configuração e mods
Análise completa (prints + dados da demo + textos do `F3.exe`): **`docs/ANALISE_V23.md`**. Conferência item por item: `docs/CONFERENCIA_V23.txt`.

**Animações**
- Mistura de 0,25 s entre clipes (`evaluate_blend`: posição/escala lineares, rotação por slerp, smoothstep), como o `EaseControlIn/Out`
  do Granny que o `F3.exe` importa. Portas não misturam.
- 16 papéis (eram 7): parado em combate, variação parada (fidget), entrar/sair do combate, pegar, usar, mancar, esquiva, pânico. O humano
  acha 15 dos 16. Postura Def/Com, variação a cada 12–25 s, mancando com menos de 1/3 da vida.

**Efeitos (`.veg`)**
- **Seleção** como o original: `FX_Selection_Critter_Medium_01` (citado no `F3.exe`): tinta ciano pulsando + discos no chão; vale para
  personagens, portas, objetos usáveis e containers. Correção da onda LINEAR com `Duration -1` (dente de serra).
- **Raios** (`LIGHTNING`): choque do Cattle Prod sempre ligado no osso da arma; limite de segmentos (6.240 → ~540 vértices).
- Modelos, tinta no modelo e luzes dos efeitos; efeito de **ataque** de cada arma; **impacto** pelo tipo de dano.

**Interface**
- **Menu de contexto** no clique direito: Talk / Look / Inv / Skill / Open / Close / Use / Cancel (textos 154–158, 990–991 do `.stf`).
- **Tela de pré-configuração** antes do menu (Windows, Linux, Android): pasta da demo, idioma, vídeos, tela, tamanho, API, MSAA, VSync,
  anisotrópico, efeitos, seleção, névoa, morte, volumes, som, **mods**. Grava sozinha; reinicia sozinha quando precisa de janela nova
  (no Linux troca entre `F3VB` e `F3VB_GLES`). `ShowLauncher=0` pula, `--setup` abre. Gravar dentro do executável não é possível
  (explicado em `ANALISE_V23.md`, seção 7).
- **Mods:** pastas em `mods\` com arquivos soltos que substituem/acrescentam recursos da demo pelo nome (`Vfs::add_mod`).
- **Letras quebradas no Android** (MAP BROWSER / OBJECT BROWSER no POCO F7): o `GuiGL` guardava a textura da fonte pelo endereço do atlas,
  e um atlas novo podia nascer no mesmo endereço depois de acrescentar fontes. Agora há uma "geração" dos atlas.

**Som**
- Leitura dos `.psf`, `.gsf`, `FO3.gls`, `.pce`, `.sco` (`sound_data.cpp`) e som do mundo (`sound_scape.cpp`): distância
  (`FullSoundRadius`/`NoSoundRadius`), pan, sorteio do `.wav`, volume/tom aleatórios, intervalo entre repetições, limite por grupo, ducking.
- Instâncias de som de cada mapa (vento ×10, coiote ×5 e fogo no Junktown; bipes ×6 no Vault) — antes o vento tocava em todo mapa.
- Efeito `SOUND` de cada `.veg` (fogo, gerador, poeira, armas, explosões, passos); `AttachSound`/`RemoveSound`/`MapSoundSetActive`
  dos scripts (também no jogo salvo); passos pelo preset; porta grande do Vault com o próprio preset.
- Música do menu pela peça `MA1_PS2.pce`, com o final `MA1_END` ao começar o jogo.
- Mixer: vozes com id, tom, pan de potência constante, laço sem emenda, atraso, rampa de volume (sem estalo), categoria efeitos/ambiente.
- Linux: PulseAudio quando o ALSA não abre. Android: para o som com o app no fundo; reabre o fluxo se ele cair (fone/Bluetooth).
- `F3VB_AUDIO_WAV=arquivo.wav` grava o som do jogo (no ritmo do relógio, até 10 min).

**Vídeo**
- Decodificador **Bink 1 portado do FFmpeg 6.1.1** (LGPL 2.1+, `third_party/ffmpeg-bink/`): vídeo idêntico byte a byte ao do FFmpeg nos
  dois vídeos da demo; áudio com ~135 dB de relação sinal/erro.
- Formato próprio **`.f3v`** (diferença do quadro anterior + PCM). No Linux e no Android os `.mve` são convertidos **na primeira vez**
  (~1 s por vídeo, tela com barra) para `cache_videos/`; depois o jogo toca o `.f3v` com o som pelo mixer, sincronizado pelo áudio.
  No Windows continua a `binkw32.dll` da demo; `VideoNative=1` usa o `.f3v`.

**Testes:** `test_v23` (formatos de som, sorteio, vozes do mixer), `test_bink` (contra o FFmpeg), mods no `test_v20`, autoteste com
vídeo `.f3v`, som do mundo, seleção, menu de contexto. Windows sem nenhum aviso de compilação.

## v22.4.2 (2026-11-13): correções do Android pelos logs do aparelho (Adreno 825, Android 15, tela 2640x1280)
- **Tela pequena no canto:** o jogo usava 1280x800 (o tamanho padrão do `F3VB.ini`), mas a superfície era 2640x1280. A mensagem de
  tamanho chegava antes do jogo estar ouvindo. Agora:
  - o tamanho real é lido logo depois de criar a janela e a cada quadro do seletor;
  - o seletor usa a tela inteira, com letras, botões e linhas 1,7× maiores no toque;
  - os botões quebram em mais de uma linha se não couberem.
- **Toque que não pegava:** o Android manda o dedo para (-1,-1) ao soltar, e o seletor lia essa posição; o toque que demorava 0,5 s
  virava botão direito e se perdia. Agora a posição vem do próprio "soltar", o toque longo também conta, e o arrasto só começa depois
  de 3% da altura da tela.
- **App que fechava sozinho e parava de responder:** o Android reaproveitava o processo na próxima abertura, com o estado velho
  ("sair" ainda marcado). Agora o processo termina junto com o jogo, e a Activity aguenta as trocas de tela da volta das configurações.
- **`F3VB.ini` não gravava** em Download sem o acesso aos arquivos, e a pasta escolhida se perdia. Agora:
  - o jogo testa gravando de verdade;
  - sem acesso, usa a pasta do app;
  - com acesso, leva o `F3VB.ini` para `Download/F3VB`.

## v22.4.1 (2026-11-13): seletor de pasta na tela (Android e Linux), acesso aos arquivos do Android, link do Android
- **Seletor de pasta dentro do jogo** (`run_folder_picker`, Linux e Android). Ele abre quando a demo não é achada (`--demo`, `F3VB.ini`,
  `F3VB_DEMO_DIR`, pastas fixas do Android). Antes, no Android, o jogo fechava sem mostrar nada, e no Linux pedia no terminal.
  - lista as pastas e marca **[DEMO]** onde há `resource.rht`;
  - tocar entra na pasta; arrastar rola a lista;
  - botões UP, USE THIS FOLDER e QUIT;
  - atalhos: no Android STORAGE, DOWNLOAD e APP FOLDER; no Linux HOME e /;
  - a pasta escolhida fica gravada no `F3VB.ini`.
  - Testado no Linux ES 3: abriu, entrou em `demo/`, USE → menu do jogo.
- **Android: acesso aos arquivos.** O botão **ALLOW FILE ACCESS** pede o acesso por JNI, sem código Java:
  - Android 11+: abre a tela do sistema "acesso a todos os arquivos" (`MANAGE_EXTERNAL_STORAGE`);
  - Android 6..10: pede as permissões de leitura e escrita.
  O seletor confere o acesso a cada segundo e atualiza a lista quando você volta das configurações.
- Android: a Activity fecha de verdade quando o jogo termina (antes ficava uma tela preta).
- Android: fontes do sistema (Roboto/Noto/Droid) para os textos antes da demo abrir.
- **Link da `libf3vb.so`:** a libc++ agora entra explícita no link. Com o SDK numa pasta com espaço, o linker era chamado pelo nome curto
  `CLANG_~1.EXE`, agia como clang de C e não juntava a biblioteca C++.

## v22.4 (2026-11-13): build do Android/Windows com log, combate W A S D, toque na tela, inventário como o original, o que falta
- **Build com log:**
  - `android\build_so.bat` / `build_so.sh`:
    - acham o NDK sozinhos (prefere o 27.3.13750724 do SDK do Android Studio, senão o mais novo);
    - usam o CMake e o ninja do SDK (3.22.1);
    - gravam tudo em `android\logs\build_so_<data>.txt` (versões, comandos, todos os erros com `-k 0`);
    - se falhar, mostram as últimas 60 linhas.
  - `android\build_apk.bat`: APK pelo Gradle com log.
  - `viewer\build.bat`: log em `viewer\logs\build_<data>.txt`.
  - Projeto Android com **gradlew** (Gradle 8.11.1, plugin 8.7.3, `ndkVersion 27.3.13750724`).
- **Android:**
  - o motivo do erro no NDK r27 era o `ALooper_pollAll`, que foi removido; agora usa o `ALooper_pollOnce`;
  - o log do jogo também vai para o logcat (`adb logcat -s F3VB`);
  - sem a demo, o jogo grava `LEIA_ERRO.txt` dizendo onde copiar;
  - C++20 pelo `CMAKE_CXX_STANDARD`;
  - teclas `- _ . /` e apagar no teclado do Android.
- **Combate na câmera isométrica (PC):**
  - no modo de ataque (`A`/`Espaço`), **W A S D** andam (relativo à tela, `Shift` corre) e o **clique só ataca**;
  - fora de alcance aparece "Out of range."; segurar o botão repete o golpe; `Espaço`/`Esc` saem;
  - fora do modo de ataque, o mouse anda.
  - Autoteste passo 8: W andou 7,1 unidades e parou ao soltar.
- **Controles de toque na tela** (`TouchControls=1`, padrão no Android):
  - no mapa: MENU, ATTACK, CAMERA, ROTATE;
  - no navegador: BACK, CATEGORY, SPIN, PLAY, OBJECTS, KEYBOARD (teclado do Android);
  - listas do navegador rolam com o dedo; 2 dedos andam no mapa do navegador.
  - Conferido no Linux ES 3 com o mouse.
- **Inventário como o print do original:**
  - "Total Weight X / Y" (peso `GENT [5]`; na demo só a Minigun pesa: 70);
  - resistências em faixa "16-32";
  - "Damage 12-24 Ball" (dano da **munição**, `GIAM`);
  - "Ammo 0/8" (pente `GIWP [6]/[7]`);
  - mão vazia "Unarmed 1-2";
  - o boneco do jogador gira.
- **Dano das armas corrigido:** o `GIWP [1]/[2]` era lido como dano, mas é o tipo da munição. Agora o dano vem do `GIAM` da munição.
  Exemplos: Minigun 12-24, 9mm 5-12, lança-chamas 45-90, Cattle Prod 12-20 (igual ao original).
- **Navegador:** 8 linhas de animação (a 9ª ficava embaixo da ajuda), ajuda própria no toque, botão do meio anda no mapa.
- **`docs/FALTA_NO_JOGO.md`:** levantamento de tudo que falta comparado com a demo original, lendo os 7.044 recursos e o `English.stf`:
  - interface: menu de contexto Talk/Look/Inv/Skill/Open/Close/Cancel; mapa da área; Feedback;
  - efeitos: 119 `.veg`, incluindo o choque do Cattle Prod (`FX_WP_CattleProd_Idle_01`), a tocha (`FX_FireTorch_01`) e o anel de seleção (`FX_Selection_Critter_Medium_01`);
  - animações: 93 clipes por humano contra 7 papéis, e o blend entre clipes;
  - áudio: `.psf`/`.gsf`/`.sco`/`.pce`;
  - scripts e mundo.
- Lista de tarefas do projeto: passos 4 a 24 marcados como concluídos.

## v22.3 (2026-11-13): o mesmo jogo no Windows, no Linux e no Android (OpenGL ES); efeitos .veg, janela de Container, estado dos scripts no save
- **Multiplataforma de verdade, com o jogo separado da janela** (`docs/PLATAFORMAS.md`): o `game_main.cpp` é UM só para todos os sistemas.
  - `src/posix/windows.h`: o pedaço da API do Win32 que o jogo usa fora da janela (tipos, teclas `VK_*`, mensagens `WM_*`, relógio, texto).
  - `platform_x11.cpp`: janela X11 + GLX (ou EGL/OpenGL ES 3), eventos do X11 entregues ao **mesmo** `wnd_proc` do Windows; tela cheia EWMH.
  - `platform_android.cpp`: NativeActivity + EGL; toque adaptado (tocar = clicar, segurar = arrastar o chão, 2 dedos = girar, pinça = zoom,
    voltar = Esc, teclado físico = teclas do PC); superfície refeita ao voltar do segundo plano.
  - `gles/` (`GL/gl.h` + `gl1_on_gles.cpp`): o OpenGL de função fixa do jogo em cima do **OpenGL ES 3** (um shader: 2 texturas com
    lightmap ×2, cor do vértice, teste de alfa, neblina, `glTexGen` da névoa de guerra, pilha de matrizes; blocos do mapa em buffers fixos).
  - Som: ALSA (Linux) e AAudio (Android) por `dlopen` — nada a instalar para compilar; vídeos Bink no Linux pelo wine (opcional).
  - Testado aqui: `F3VB` (Linux, GLX) e `F3VB_GLES` (Linux, EGL + ES 3.2, o caminho do Android) rodam o autoteste inteiro (49 itens OK;
    só vídeo/som não, por não haver placa de som nem o ajudante de vídeo na caixa de teste) com imagens iguais às do Windows.
  - Android: `android/app/src/main/cpp/CMakeLists.txt` agora compila o JOGO COMPLETO na `libf3vb.so` (não mais o visualizador).
- **Efeitos visuais `.veg`** (`vfx.h/.cpp`, `vfx_gl.cpp`, `docs/EFEITOS_VFX.md`): leitor do formato VEG V1.1 (adaptado do open-vanburen, MIT)
  e partículas/sprites: o **carro queimando** do Junktown (`FX_FireExtraLarge_01`, como no print do original), fogueiras, poeira ao vento,
  névoa dos dutos e a fumaça do gerador do Vault. Os scripts ligam/desligam pelo nome (`MapEffectSetActive`), `AttachVEG`/`GetVEGID`/`RemoveVEG`
  (o gerador consertado troca a fumaça pelo efeito "ligado"). `Effects=0` no `F3VB.ini` desliga. `test_vfx`: os 119 `.veg` da demo lidos.
- **Telhados que somem** ao entrar num prédio (gatilhos de prédio do mapa, ideia do open-vanburen): `map_split_roofs` separa o telhado.
- **Janela de Container** (`Container.int` do original): corpos e caixas abrem a janela ao lado da mochila; clique ou **arraste** um item
  para pegar, arraste da mochila para guardar, TAKE ALL, DONE, roda do mouse para mais de 10 itens. O que sobra fica guardado (e no save).
- **Saquear corpos:** o corpo tem a **arma e a armadura** que usava (antes: "There is nothing on the body"); municão do Armstrong não duplica.
- **Resistências no inventário** (`GIAR`: Ball/Bio/Elec/EMP/Heat/Norm) e no combate (o dano cai pela armadura do alvo, pelo tipo de dano da arma).
  Peso: **não existe** nos itens da demo (o `GITM` dos 6 itens comparados é igual byte a byte, fora o nome do modelo) — fica "-".
- **Estado dos scripts no jogo salvo:** as variáveis de cada `.amx` que mudaram, as marcas do mundo (ativo, trancado, time...), os efeitos
  do mapa, os personagens (vida, mortos, posição) e o que sobrou nos containers. `test_world`: salvar/carregar/salvar = o mesmo estado.
- **Sequência do Vault testada** (`test_world`): porta da sala do gerador trancada → Security destranca; computador sem energia avisa;
  Mechanics no gerador → fumaça sai, gerador liga; computador ativa o suporte de vida.
- **Bugs:** ragdolls voando/rastejando (`test_ragdoll`, 21/21); insurgentes que não atacavam (a mulher da arma, os de cabelo branco:
  agora viram para quem veem); presos/girando no asfalto quebrado (`test_walk`: 8/300, eram 188); câmera do botão do meio fica onde você
  deixa (Home volta) + **primeira pessoa** (F); janela esticada ao abrir; log do HUD quebra as linhas no quadro; barra de rolagem visível
  no navegador; texto dos botões MAP/OBJECT BROWSER cabe na placa; `<CHARNAME>` dos diálogos vira o nome do jogador; etiqueta
  `<GV_Jake>` esquecida no `.stf` some; rolagem pela borda não dispara antes do mouse entrar na janela.
- **Logs:** câmera 3D, efeitos, containers, telhados, scripts de efeito, estado restaurado do save, foto do menu (`logs\menu_<data>.bmp`).

## v22.2 (2026-11-10): os scripts da demo rodam de verdade (Armstrong segue e defende), navegadores como o open-vanburen, Save/Load com espaços
- **Mundo dos scripts** (`viewer/src/world_rt.*`, `docs/MUNDO_DOS_SCRIPTS.md`): os `.amx` de entidades, do mapa e das zonas rodam
  `OnCreate`/`OnUpdate`/`OnMessage`/`OnAttacked`/`OnDamage`/`OnDeath`/`OnEnter`/`OnLeave`, com fila de ações por entidade, times,
  esquadrões, atitudes, percepção, `FindObjects`, globais pelo nome (`globals.ini`), diário e todas as natives que a demo usa.
  Estudado na desmontagem **anotada** dos próprios scripts (`tools/py/f3vb/amxnames.py`: os `.amx` trazem nomes e linhas) e conferido
  com o open-vanburen (MIT, tabela de natives e regras adaptadas).
  - **Armstrong segue o jogador** (`FollowInFormation`, 7 unidades a 120°) e **defende** (OnAttacked de aliado → combate);
    fala a introdução da demo por cima da cabeça e abre a tarefa "Reach the Vault Entrance".
  - **Insurgentes inimigos e perseguindo** pelo próprio script (`SetTeamAttitudeReciprocal`, `CanDetect`, `A_Attack`).
  - Emboscada escondida pelo script do mapa (`DeactivateEntity`), zonas de gatilho, portas automáticas para NPCs, console da Mesa.
  - Perícias pelo script da entidade (`GetUsableSkills`/`UseSkill`, como no open-vanburen).
  - `test_world <demo>`: confere sem janela que o Armstrong segue e defende e que os insurgentes atacam.
- **Protótipos:** o time é a palavra `[13]` do `GCRE` (raça `[10]`, idade `[11]`, gênero `[12]`); o `[7]` lido até o v22.1 estava errado.
- **Mapa:** `EEOV` decodificado por inteiro (variáveis e itens de cada entidade); corpos e containers dão os itens do mapa também.
- **Mouse:** clique no chão não é mais ignorado (plano do jogador quando o raio não acha triângulo), **X verde** no destino,
  A* com caminho parcial, desvio e replanejamento quando o personagem trava, seleção de NPC pelo corpo inteiro.
- **Câmera:** botão **direito** segurado arrasta o chão (pan); botão do **meio** gira e **volta** à vista isométrica ao soltar.
- **Saquear corpos:** clique num morto.
- **Save/Load como no Fallout:** tela LOAD/SAVE do original com QUICKSAVE e SLOT 01..10, foto do jogo, nome, lugar, data/hora,
  tempo de jogo e vida; guarda posição, vida, inventário, equipamento, globais, diário e o que já foi saqueado. Duplo clique carrega.
- **Navegadores (MAP BROWSER e OBJECT BROWSER) como o open-vanburen**, com botões de latão no menu principal: lista à esquerda,
  filtro, os 3.916 modelos (ou os protótipos), lista ANIMATIONS de cada modelo, órbita/zoom/giro; mapas com câmera livre e objetos.
  Nomes de pasta (`Critters04_BF`) não aparecem mais como protótipos.
- **Pip-Boy:** página TASKS com o diário dos scripts e o relógio do mundo.
- **Inglês por padrão de verdade:** "Jogo salvo.", "Jogo salvo apagado." e as outras mensagens passam pela tradução; o `F3VB.ini`
  é gravado em inglês, com um comentário em cada opção (o antigo em português é regravado uma vez).
- **Correções:** crash ao trocar de mapa com o mouse sobre um NPC (índice velho do cursor); quem persegue corre.
- **Android:** `build_so.bat`/`build_so.sh` compilam a `libf3vb.so` com o NDK para `app/src/main/jniLibs/<abi>/` e
  `gradlew assembleDebug -PprebuiltSo` empacota essas `.so` (o NativeActivity abre a `libf3vb.so`).
- **Docs:** `MUNDO_DOS_SCRIPTS.md`, `COMPARACAO_OPEN_VANBUREN.md`, `CONFERENCIA_V22_2.txt`.

## v22.1 (2026-11-07): o v22 completo (bugs do v21, inventário, AP, portas trancadas, névoa de guerra, navegador, logs automáticos)
- **Bugs do v21 (todos conferidos):**
  - **mortos com os ossos tortos:** no fim da animação de morte o osso mais baixo encosta no chão (medido: 0,29 unidades); com
    `Ragdoll=1`, o ragdoll não "escala" mais paredes;
  - **nome cru sob o mouse:** agora sai o nome do `.stf` pelo `GENT` do protótipo (ex.: "Dog") ou o nome do arquivo arrumado
    ("Communist Insurgent"), nunca "Communist_Insurgent_F100_TM_000". O mesmo nome vai para o diálogo;
  - **duas barras de vida:** não consegui reproduzir. O código desenha uma barra por NPC. O que mudou é que a vida agora vem do protótipo
    (antes era um palpite de 50). Se ainda aparecerem duas, mande o print;
  - **lança-chamas colado:** dano, alcance e AP vêm da arma de verdade (`GIWP`/`GWAM`: lança-chamas alcance 30, 9mm 20, minigun 50,
    faca 6-10 corpo a corpo);
  - **"Você morreu." em português:** inglês por padrão (`Language=en`);
  - **inventário com "88", "Unarmed" duas vezes, lista de ordenar aberta e o quadro do boneco vazio:** inventário de verdade (abaixo);
  - **borda do mapa nos cantos com o zoom aberto:** os limites do zoom valem antes da pegada da câmera, e o zoom fecha até a pegada
    caber no mapa;
  - **dica cortada ("viev"):** a letra diminui até o texto caber na caixa;
  - **traços sem efeito:** os 16 traços fazem o que o texto do próprio `English.stf` diz (Bruiser, Finesse, Gifted +7 pontos, Skilled
    +1 perícia marcada, Good Natured, Kamikaze, Small Frame...), na ficha e no combate.
- **Inimigos hostis:** os insurgentes (time 3 do `GCRE`) atacam sozinhos quando o jogador entra na percepção deles (40 + 3×PE),
  com o som `CombatSequenceStart`. Vida dos NPCs do protótipo (Armstrong 80, insurgentes 20-35, cães 15).
- **Inventário de verdade:**
  - itens dos protótipos da demo, com nome, descrição e ícone `*_INV`;
  - equipar com dois cliques, tirar clicando no slot, largar na lixeira, ordenar;
  - SPECIAL, perícias e armas preenchidos;
  - o boneco 3D aparece no quadro;
  - **containers** (`.CON`): clique e o jogador pega tudo (a prateleira do Vault tem 11 itens).
- **Pontos de ação:** AP = 20 + AG, em pips verdes na barra. O ataque gasta o AP da arma, e a barra enche em 4 s.
- **Portas por script:**
  - só portas com script se usam (como no original);
  - a porta da sala do gerador começa trancada (`GDOR` 256): "The door is locked.";
  - **Use Skill** + Security Kit: tenta destrancar;
  - o **console da Mesa** agora monta, e o script dele abre a porta grande do Junktown (`A_PlayAnim` + som).
  - Natives novos: `LockDoor`, `UnlockDoor`, `IsLocked`, `FindEntity`, `A_PlayAnim`, `AttachSound`, `DisplayStringRef`, `Protagonist`,
    `GetCurrentHP`, `GetMaxHP`.
- **Furtividade** (botão Sneak): o jogador anda devagar, e os inimigos percebem mais perto, conforme o Sneak.
- **Névoa de guerra** (open-vanburen): um disco de luz em volta do jogador, o resto do mapa mais escuro, e as pessoas somem fora do disco.
  `FogOfWar` e `FogFloor` no `.ini`.
- **Diálogo:** retrato do NPC e do jogador (`port_*.dds` do protótipo) e o **boneco 3D da cabeça** do NPC no quadro `SpeakerModel`.
- **Navegador de objetos e mapas** (`F3VB.exe --navegador`, ou **F9** no menu):
  - todas as criaturas, armas, armaduras, usáveis, portas e containers, com **cada animação** (parado, andar, correr, ataque, dano, morte, abrir);
  - todos os mapas: Enter abre o mapa no jogo.
- **Modelos:**
  - B3D com o leitor geral do open-vanburen: **3911 de 3916** arquivos (antes 3901);
  - todos os 157 modelos das entidades montam, inclusive a **vaca** e o **console da Mesa** (eram as 2 falhas).
- **Logo F3** do menu no canto inferior esquerdo, preso à cena (`MenuLogo=left|right`).
- **Logs automáticos, sem modo especial:**
  - sistema, placa de vídeo e cores do menu;
  - por mapa: atores, armas, times, colisão e scripts;
  - física e NaN;
  - **travamento:** `logs\crash_<data>.txt` + `.dmp`, pelo `dbghelp` do Windows.
  - No Android o log vai para **Download/F3VB/logs/** com o mesmo nome do PC.
- **Linux em AppImage:** `F3VB_Engine-v22.1-x86_64.AppImage` (GLES 3.2 + `F3VBCheck`), testado na sandbox.

## v22 (2026-11-07): idiomas, ragdoll, portas, viagem, sons, colisão, Android/Linux GLES 3.2
- **Menu principal:**
  - o botão sob o mouse não fica mais azulado: ele fica mais claro (`MenuHoverOriginal=1` volta a pele original);
  - em tela larga os botões ficam presos à cena, em cima da estrutura de metal dos trilhos, e não mais centralizados no 4:3
    (`MenuButtonsOffsetX` ajusta).
- **Inglês e português** (`Language=en|pt` no `F3VB.ini`, inglês por padrão):
  - `lang/pt-BR.txt` traz 247 textos da interface por cima do `English.stf` (sem mexer no arquivo da demo);
  - as mensagens do próprio F3VB saem em inglês ou em português ("You have died." / "Você morreu.");
  - os diálogos usam o mesmo mecanismo (ids do `.stf`).
- **Ragdoll opcional** (`Ragdoll=0` por padrão): o ragdoll do RPGGL portado e ligado aos ossos Granny da pose da morte. Medido na
  sandbox: ossos no chão no Junktown e no Vault. `docs/RAGDOLL.md`.
- **Portas:** as `.DOR` da demo abrem e fecham com o clique (clipe `_Open_In_01` e som). 10 no Vault, 1 no Junktown.
- **Viagem entre mapas** pelos gatilhos do `.map`: Junktown → Vault (entrada 1) e Vault → Junktown (entrada 2). Testado no autoteste.
- **Sons do jogo:** passos por piso, ataques por arma, voz de dor e de morte, início de combate. Volume pela distância.
- **Colisão `.col`** (formato do **open-vanburen**, MIT):
  - o leitor da grade perdia a linha 0 e foi corrigido;
  - objetos (44) e paredes (47) agora bloqueiam o caminho e o passo, nos mapas com ponto de entrada (`ColGrid`).
- **Pasta `build` organizada:** na raiz só o `F3VB.exe` (+ `lang\` e o que o jogo cria). Ferramentas, testes e o `F3VBVideo32.exe` vão para
  `build\ferramentas\`, e o CMake para `build\_cmake\`.
- **F3VB mobile, OpenGL ES 3.2:** o mesmo núcleo roda no **Linux** (`F3VBMobileLinux`, EGL + X11, testado na sandbox) e no **Android**
  (projeto `android/`, NativeActivity, controles na tela). Sem SDL/GLEW. `Renderer=gl46|gles32` no `.ini`. `docs/ANDROID_E_LINUX.md`.
- **As 9 funções com erro** (10 Krieger, 13 Ike) foram rastreadas instrução a instrução, com o novo `Machine::set_trace`:
  - o próprio bytecode da demo desequilibra a pilha (ex.: empurra 4 células e o `STACK` limpa 5);
  - não é erro da VM;
  - o `F3VBCheck` agora marca essas 9 como "conhecidas".
- **`F3VBCheck`:**
  - `--listar <tipo>` (ex.: `--listar wav`);
  - o mapa de teste sem chão não conta mais como problema;
  - o papel "abrir" não é cobrado dos personagens.
  - Resultado: **OK**.
- **Autoteste** (`--autoteste`), agora também com:
  - medição das **cores do menu** e da placa de vídeo, para achar o escurecimento na NVIDIA (`docs/CORES_MENU.md`);
  - porta abrindo;
  - morte (animação ou ragdoll) com a altura dos ossos;
  - viagem Junktown → Vault.
  - Na sandbox: **0 falhas**.
- **Crédito:** open-vanburen (https://github.com/sulkytroll/open-vanburen, MIT). Só os fatos dos documentos, nenhum código copiado.
  Detalhes em `docs/OPEN_VANBUREN.md` e `third_party/open-vanburen/`.

## v21 (2026-11-05): F3VB Engine
- **Nome e logo:** o executável agora é o **F3VB Engine**.
  - Título da janela "F3VB Engine v21".
  - Versão do arquivo e nome do produto no `F3VB.exe` (`res/f3vb.rc`).
  - **Ícone com a logo do projeto** (arte do autor, `res/f3vb.ico`, `docs/img/f3vb_engine_logo.png`).
- **Gameplay de verdade (combate em tempo real):**
  - Clique no chão: o jogador anda pelo caminho (A* no chão do mapa) com a animação de andar ou correr da demo. A câmera acompanha.
  - Tecla **A** (AttackMode do `F3.ini` original) ou clique na arma da barra liga o modo de ataque; clicar num personagem ataca. O jogador
    vai até ele, ataca no ritmo da animação, e o acerto sai pela perícia da ficha. O atacado revida, e os do mesmo tipo por perto também.
  - Números de dano e "Errou" flutuando, barra de vida dos feridos, nome sob o mouse (verde neutro, vermelho hostil).
  - Animações de dano e de morte; HEALTH de verdade na barra.
  - Quando o jogador morre: "Você morreu." e volta ao menu.
  - Os NPCs perseguem com caminho e respeitam o alcance da arma: os de minigun e pistola atiram de longe, o cachorro e a faca chegam perto.
- **Animações por papel** para todo personagem e criatura (parado, andar, correr, ataque, dano, morte), dos `.gr2` da demo, com cache:
  - todos os personagens de todos os mapas têm as 6 animações (Junktown 10/10, Spelunking 37/37, Vault 4/4, menu 2/2);
  - a parada repete; ataque, dano e morte param no último quadro.
- **Personagens no chão:** chão do mapa por raio contra os triângulos do `.8tre` (`ground.cpp`).
  - Medido: no Junktown os personagens estavam 1 unidade (~30 cm) acima do chão.
  - Agora todos ficam colados no chão, ao carregar e a cada passo, com **sombra redonda** sob cada um.
  - Passo bloqueado em degrau acima de 2 unidades.
- **Menu principal igual ao original:**
  - o vagão "FALLOUT 3" **chega da direita para a esquerda** e para (clipe Walk de 9,33 s, script `00_MainMenu_Train`);
  - personagens animando e nuvens andando;
  - em tela larga o enquadramento fica o do 4:3, **sem o "limbo" cinza** da esquerda.
- **Cor "escura e envelhecida" dos personagens corrigida.** As nuvens do v20 andavam pela matriz de textura do OpenGL, e na placa NVIDIA
  isso deslocava as texturas dos personagens: medido no seu print, 0,55× mais escuros, com o chão e o céu iguais. Agora as UVs do céu
  andam na CPU, e os personagens sempre desenham com a matriz identidade.
- **Câmera do jogo limitada pela área visível:** os 4 cantos da tela ficam dentro do mapa, sem o limbo nas bordas.
- **Arma 2 sem a camada cinza** (pedido do autor).
- **Telas 2D** (criação de personagem) com faixas pretas nas laterais em tela larga.
- **Som dos vídeos de abertura:** o DirectSound do Bink agora é criado com a **janela do jogo**. No v20 ele ficava preso a uma janela
  inexistente do ajudante, e o Windows silenciava o som. Se falhar, ele cai para o waveOut do Bink; `VideoWaveOut=1` no `F3VB.ini` força
  o waveOut. O ajudante grava o próprio log (`logs\video32_log.txt`).
- **Jogador em mapas sem ponto de entrada** (Spelunking, Furnace): nasce no chão do meio do mapa.
- **Logs e conferência:**
  - `F3VB.exe --autoteste` percorre vídeos → menu → criação → **todos os mapas reais**. Ele mede animação, vagão, nuvens, pico do som,
    pés no chão, andar e combate. Salva prints (`logs\autoteste_*.bmp`), escreve `logs\autoteste_<data>.txt` e sai.
  - `F3VBCheck --tudo` roda sem janela:
    - os 119 scripts (`.amx` + `.sma`) na VM, com 13.028 publics;
    - os **40 diálogos** percorridos, com 2.675 falas;
    - as animações e o chão de cada personagem de cada mapa;
    - os 113 sons;
    - e lista as natives que ainda não têm efeito.
  - A cada 30 s o log mostra fps, pico do som, atores animados e vivos, e erros do OpenGL.
  - O log é todo UTF-8 (acabou o "n�o").
- **Build:** `/utf-8` no MSVC (título "tÃ©cnica" corrigido), recurso `.rc`, `ground.cpp` no núcleo, `test_v21` (criação contra os **3 prints
  do original**, incluindo o novo com AG/LK 6: AP 26 = 20+AG, Crítico 6% = LK, Security/Sneak/Steal). Mensagens do `build.bat` atualizadas.
- **Pacote com nome próprio**, `f3vb-starter-v21.zip`. Nenhum pacote entregue é sobrescrito; a próxima correção será `-v21b`.

## v20 (2026-11-03)
- **O `F3VB.exe` lê a demo ORIGINAL direto**: o `resource.rht` e os `.grp` inteiros, sem extrair e sem `original_assets` (`vfs.cpp`).
  - Na 1ª vez abre o **seletor de pastas do Windows**, e a escolha fica no `F3VB.ini` ao lado do `.exe`. Ela vale até apagar o `.ini`,
    copiar o `.exe` para outro lugar (outra pessoa, outro PC) ou abrir com `--escolher-pasta`. Não há caminho fixo.
  - Mapas montados em memória a partir de `.map`, `.8tre` e `.rle` (`tre.cpp`, `map_build.cpp`).
  - `F3VBCheck --demo <pasta> [--assets ...] [--maps] [--models]` confere tudo.
- **Personagens e objetos 3D direto dos `.grp`** (`gr2`, `b3d`, `model_build`, `proto`, `actor`, `actor_gl`):
  - Leitor Granny 2 em C++ (porte do parser MIT do blendergranny), idêntico ao Python em 183 GR2. Malha + esqueleto saem byte a byte iguais
    ao conversor Python em 184/184 modelos.
  - Personagens humanos compostos de corpo + partes, com armadura, pele, arma na mão e animação parada.
  - Junktown com 34 de 35 entidades em 3D e o **jogador no ponto de entrada**. Menu principal com o jogador, o Cpl. Armstrong e o vagão,
    como no original.
  - Achados que causavam os personagens escuros e "vistos por dentro":
    - o atlas de textura de 512 que o motor compõe (UVs refeitas por malha);
    - os materiais `_2X`, `VERTEX_ALPHA` e `IMAGE_ALPHA`;
    - a variante antiga de `.b3d` com pesos (vagão, escala 1,0).
  - Brilho calibrado contra o print do menu original.
- **Vídeos de abertura com som** (`IPlogo.mve`, `BISlogo.mve`; também no botão Cinematics):
  - Os `.mve` são **Bink 1**, decodificados pela `binkw32.dll` da própria demo num ajudante de 32 bits (`F3VBVideo32.exe`,
    `video_helper32.cpp`).
  - O som vai pelo DirectSound do Bink; no teste, o waveOut ficava mudo.
  - Nenhum decodificador de terceiros.
- **Suposições do v19 trocadas por medições** (prints do original, `sys.ini` e `F3.ini` da demo):
  - Câmera do jogo pelo `[Camera]` (elevação 38,5-89, FOV 6-15, distância 350), começando no meio das faixas (63,75° / 10,5).
  - **Azimute inicial = para onde o jogador olha no ponto de entrada.** Corrige o céu aparecendo no seu print.
  - Câmera do menu pelo `[Mainmenu]`.
  - Mapa e ponto de entrada iniciais pelo `[Server]`.
  - Teclas do `[HotKeys]` do `F3.ini`.
  - Fórmulas dos atributos derivados e das perícias tiradas dos dois prints da criação de personagem (tabela em `docs/JOGO.md`); HP 100 fixo.
  - Cor dos textos = D3DCOLOR ×2.
  - ×2 do mapa só em materiais `_2X`.
- **Barra de ações igual ao print do original**: só o quadro do jogador, "PUNCH"/"AP3", arma 2 em cinza, mostradores `000`, registro de
  mensagens "-Welcome to Fallout". A **janela nunca passa da área útil do monitor**, o que corrige a barra cortada embaixo no seu print.
- **Criação de personagem**:
  - Boneco 3D no quadro da direita, como no print.
  - **A aparência muda o modelo de verdade**: corpo, sexo, pele, cabelo, rabo de cavalo, bigode, barba e cor do cabelo, e o jogador entra
    no mapa com ela.
  - "None / AGE 21 / MALE" agora aparece: na ordem do arquivo, o texto ficava debaixo da imagem do botão.
- **Menu que se mexe, como no original** (medido com o original rodando no wine):
  - os personagens repetem a animação parada. A versão anterior deste pacote congelava na última pose depois de 6,67 s;
  - **as nuvens andam para a esquerda**: 34,7 px contra 34 px do original em 7,5 s.
  - O vagão e a câmera ficam parados, como lá.
- **Salvar e carregar** (um jogo, formato próprio `saves\quicksave.f3vbsave`): Save/Load/Delete em `Options_Load`, `F5`/`F9`.
- **Gráficos modernos:** MSAA, filtro anisotrópico, vsync, qualquer resolução/proporção ("Hor+") e tela cheia `Ctrl+F`. **Som** com mixer
  próprio (música, efeitos, ambiente, volumes).
- **Build:** `CMakeLists.txt` com os fontes novos; `image.cpp` passou para o núcleo (os modelos precisam). O `build.bat` agora também
  compila o `F3VBVideo32.exe` com o compilador x86 (`vcvarsall x86`). Checado com `zig c++` (MinGW, 64 e 32 bits) e rodado no wine;
  **ainda não compilado no MSVC**.
- **Falhas conhecidas:**
  - `DS_Mesa_Console.b3d` (variante de `.b3d` que nem o Python lê) e `Cow` (mapa de teste) não montam.
  - O jogador ainda não anda.
  - Inventário/Pip-Boy sem itens.
  - Sem combate.

## v19 (2026-10-29)
- **Primeiro executável jogável: `F3VB.exe`** (`viewer/src/game_main.cpp`; guia completo em `docs/JOGO.md`). Abre com a **interface original** da demo e segue o fluxo real: menu principal (fundo 3D do mapa `Mainmenu`, música e sons de botão) → **criação de personagem** funcional (SPECIAL, perícias marcadas, traços, sexo, idade, nome, atributos derivados, validação) → tela de loading → **Junktown** (`00_03_Tutorial_Junktown`) com câmera livre, barra de ações, menu de pausa, inventário/Pip-Boy (só as telas), opções com sliders gravados e **diálogo com NPCs por clique** (retrato, fala, respostas 1-9). `jogar.bat` abre com as suas pastas; o log fica em `viewer\build\logs\f3vb_log_*.txt`.
- **Formato `.int` decifrado** (25 de 25 arquivos, 1.596 widgets; spec em `docs/specs/int.md`): árvore de widgets (janela, botão, imagem, rótulo, campo), retângulos absolutos em 1024×768, 9 fatias por widget, diferenças entre as versões 1.1/1.2/1.3, sons dos botões, dicas e o sufixo de texto dos rótulos (id do `.stf`, fonte, tamanho, cor, alinhamento). Python: `intfile.py` (leitor e escritor) e o comando **`int-info NOME`**; C++: `gui_int.*`.
- **Sistema de interface em C++ puro** (`viewer/src`, sem bibliotecas): decodificador **TGA** (cru/RLE, paleta, 15-32 bits) e **BMP** (`image.*`); skins `.ini` com estados de botão (`skin.*`); **leitor e rasterizador TrueType próprio** (`ttf.*`: cmap 0/4/6, glifos simples e compostos, `kern`, antialiasing analítico) com atlas; montagem da tela (`gui.*`: nine-slice, estados, filhos por nome, clique, deslocamentos, quebra de linha); desenho OpenGL com tela virtual 4:3 (`gui_gl.*`); som com `winmm` (`audio.*`).
- **Ferramenta `F3VBUiPreview`** (linha de comando, Windows e Linux): desenha qualquer tela `.int` num PNG sem abrir o jogo (`--all`, `--hover`, `--down`, `--bg`). Bom para comparar com prints da demo.
- **Manchas brancas do mapa: causa achada e corrigida.** Os 12 bytes iniciais do `IDXS` de cada nó do `.8tre` são o **cabeçalho do primeiro lote** (`[0x8000|mat][A][0x4000|página][B][k][C]`); o v16-v18 os tratava à parte e o "lote inicial" ficava sem material. Agora o parser lê a **gramática completa desde o byte 0**: nos 2 mapas medidos, 100% dos nós fecham, os triângulos são os mesmos (24.168 e 157.602) e **0 ficam sem estado**. `tre-check` ganhou as colunas `gramatica_completa` e `sem_estado`. Spec atualizada em `docs/specs/tre.md`.
- **Fórmula de cor do mapa refeita** (no jogo e no `F3VBMapViewer`): a luz da demo é toda pré-calculada; `(textura ou branco) × cor de vértice × 2`, depois `× lightmap × 2`; sem luz do OpenGL; `ALPHABLEND` numa segunda passada. O viewer liga em "difusa + lightmap" e sem o piso quando acha texturas.
- **`.f3map`: chunks `CAMR` (do `ECAM`) e `ENVI` (cores e floats do `EMAP`)**, usados como limite da câmera e névoa (hipóteses; `N` liga/desliga). `CONVERTER_VERSION = 19`: **rode `convert-retail --maps` de novo**.
- **Diálogos corrigidos** (medido no `00 Corporal Armstrong`): ids do `.stf` são **1-based**; `RegisterReply(id, texto, ação, destino)`: a condição é testada pelo script antes, então **todas** as respostas registradas aparecem (no v18 sumiam); `RegisterNodeText` = fala do NPC; códigos de cor `{cNNN}` viram cor. Detalhes em `docs/VM_E_DIALOGOS.md`.
- **Comando `import-loose`**: copia `Fonts\*.ttf` e `English.stf` (soltos na pasta da demo, fora dos `.grp`) para `original_assets\RETAIL` (e o `.stf` também para `CONVERTED\scripts`). O `extract-all` agora faz isso sozinho.
- **Build:** novos alvos `F3VB` (WIN32; `opengl32`, `user32`, `gdi32`, `winmm`), `F3VBUiPreview`, `test_ui` e a biblioteca `f3v_ui`. Checado compilando de verdade para Windows 64 bits com os headers do MinGW (via `zig c++`): `F3VB.exe`, `F3VBMapViewer.exe` e `F3VBUiPreview.exe` sem avisos. **Ainda não compilado no MSVC** (é o seu `build.bat`).
- Testes: **137** em Python (novos: `.int` leitor/escritor, cabeçalho do 1º lote do `.8tre`, `import-loose`, o `test_ui` C++ compilado e rodado, sintaxe do jogo com stubs) + **`test_ui.cpp`** (imagens, `.int` das 3 versões com truncamento, skin, fonte TrueType gerada no teste, montagem/clique/estados/deslocamentos, criação de personagem), limpo com ASan/UBSan. `testar_nucleo.bat` roda o `test_ui`.
- **Não verificado no Windows:** a aparência real no seu PC (escala, fontes, destaque aditivo dos botões), névoa/`ECAM`, as fórmulas de perícias e atributos derivados (provisórias, estilo Fallout 2).

## v18 (2026-10-29)
- **Bug da VM corrigido (causa dos "instrução inválida" no v17):** scripts compilados com símbolos de depuração têm `FILE`/`SYMBOL` (tamanho variável) no meio do código e a VM executava o nome dos símbolos como instruções; agora pula o payload. Também: natives importadas duas vezes são registradas nas duas entradas; o levantamento passa 8 argumentos zero (evita falsos "acesso inválido"). Teste de regressão sintético que falha sem a correção. Detalhes em `docs/VM_E_DIALOGOS.md`.
- **Texturas no F3VBMapViewer:** `.f3map` **versão 3** (UVs por vértice: difusa e lightmap), `py -3 -m f3vb export-textures` (e `convert-retail --maps`) gravam `CONVERTED/textures/<nome>.f3tex` (RGBA cru; difusas e lightmaps citados pelos mapas), o viewer carrega com mipmaps. Tecla **`X`**: sem textura / **difusa** / **difusa + lightmap** (multitextura, lightmap ×2 como `_LM_2X`). Mistura por alfa nos materiais `ALPHABLEND` e corte de alfa nos `*IMAGE_ALPHA*` são **suposições**. Liga sozinho em modo difusa quando acha texturas.
- **Diálogos:** `V` usa o script da entidade e, se ele não tem `OnStartDialogue` (o de comportamento não tem), procura **por nome** um script de diálogo; **`K`** passa para o próximo script de diálogo da biblioteca em qualquer entidade. O painel mostra o script em uso.
- **Levantamento (`B`, `F3VBScript --survey`):** agora lista todas as natives chamadas e até 2 exemplos de argumentos (com textos) das que faltam implementar: é o mapa do que a UI/menus precisam.
- **Base para a interface do jogo:** `py -3 -m f3vb ui-info` (inventário do pack Interface, sonda dos 25 `.int` com enquadramento de chunks e strings, imagens TGA/BMP da UI em `CONVERTED/ui/*.f3tex`). Ainda **não decifra** o `.int`.
- **.stf verificado** no seu `English.stf` (3.281 textos). `tre-check` reconferido por você: 5925 nós, 0 não fechados, 0 fora da caixa, 1.928.117 triângulos (igual ao esperado), então o modo estrito de enchimento do v16 está validado.
- **Build:** corrigido o aviso C4244 do `draw_dialog`; stubs e CMake atualizados (`f3tex.cpp` no núcleo).
- Testes: **123** (novos: regressão do `FILE`/`SYMBOL`, duplicatas, casamento de diálogo por nome, `.f3map` v3, `.f3tex`/mipmaps com fuzz, `export-textures`, `ui-info`).
- **Não verificado em dado real:** a aparência com texturas/lightmaps (nunca rodou no Windows), o nome do `.tga` dos lightmaps (`.ctx` -> TGA_Image pelo nome; se faltar, `textures_summary.txt` lista), o elo entidade -> script de diálogo.

## v17 (2026-10-26)
- **VM ligada ao mapa:** no `F3VBMapViewer`, `Tab` seleciona uma entidade e **`V` roda o diálogo do script dela** (VM AMX própria + camada de natives), com painel de falas/respostas na tela e **`1`-`9`** para responder; **`B`** roda todas as publics de cada script do mapa e escreve um **levantamento** no log (erros da VM e natives que faltam). Detalhes e suposições: `docs/VM_E_DIALOGOS.md`.
- **Novo executável `F3VBScript`** (linha de comando, sem janela): `F3VBScript ARQ.amx [--stf T.stf] [--choices 1,2] [--survey] [--log X.txt]` mostra falas, respostas, passos da VM e chamadas de natives; é o jeito mais simples de depurar um script e me mandar a saída.
- **`convert-retail --maps` agora também grava os scripts** em `CONVERTED\scripts\<nome>.amx` (tipos AMX e SMA_Script; nomes repetidos ganham sufixo). Comando novo **`export-scripts`** (só os scripts, em segundos, sem refazer mapas).
- **Tabela de strings (`.stf`) em C++** (`stf.*`): layout hipotético do OpenJE, **não verificado**; sem ela as falas aparecem como `[texto #id]`. Coloque o `.stf` do jogo em `CONVERTED\scripts` ou use `F3VB_STF`.
- **GameHost:** guarda as falas (`FloatingSpeechText`, `PCSpeaker` com 1º argumento = id do texto, suposição) e permite reconstruir os nós do diálogo; API nova `speeches()`, `nodes_rw()`, `reset_dialog()`.
- **Build:** o projeto do viewer passa para **C++20** (a VM usa `std::span`); nova biblioteca `f3v_script`, alvos `F3VBScript` e `test_script`; `testar_nucleo.bat` roda o `test_script`.
- **Ainda sem texturas na tela:** fica para o **v18** (TGA, difusas, lightmaps).
- Testes: **120** no total (novos: scripts/diálogo/STF/levantamento/fuzz em C++ com scripts sintéticos; `export-scripts` e scripts no `convert-retail`; o `F3VBScript` de ponta a ponta). Rodei os testes C++ novos também com ASan/UBSan: limpos.
- **Não verificado em dado real:** formato do `.stf`, nome do script citado pela entidade, e a semântica do fluxo de diálogo (é a deduzida de `docs/DIALOGOS.md`).

## v16 (2026-10-26)
- **Lotes de índices do `.8tre` (`tre.py`):** o fluxo de índices de cada nó tem **cabeçalhos de lote** no meio (`0x8000|material`, `0x4000|página de lightmap`, sublotes `[k][C]` com textura difusa). O v15 lia essas palavras como índices de vértice: daí os **espinhos** longos no Mainmenu. Agora cada triângulo sabe **material, página de lightmap e textura difusa**. Medido nos 38 arquivos reais (no chat anterior): 5.925 nós, 0 que não fecham, 1.928.117 triângulos, 0 índices fora da caixa da folha. Gramática e evidências: `docs/specs/tre.md`.
- **Modo estrito de enchimento (novo, só testado com dados sintéticos):** o leitor tenta primeiro exigir que os `u16` de enchimento sejam 0 (elimina um fechamento falso que os testes sintéticos revelaram) e cai no modo frouxo se nada fechar. **Reconfira nos arquivos reais:** `py -3 -m f3vb tre-check PASTA_DOS_8TRE` (esperado: nos=5925, nao_fechados=0, fora_bbox=0, triangulos=1928117).
- **`.f3map` versão 2** (`mapexport.py`, `f3map.h/.cpp`): listas de triângulos por (bloco, material, página, textura) + chunks `MATL` (materiais) e `TEXN` (nomes das texturas). O leitor lê **v1 e v2**; `build_f3map(..., version=1)` ainda grava o formato antigo. **Reconverta os mapas** (`convert-retail --maps`) para ter a v2.
- **F3VBMapViewer v16:** tecla **`M`** alterna a cor da geometria entre cor de vértice, **material**, **página de lightmap** e **textura difusa**, com **legenda** no HUD (cor, nome, nº de triângulos). O log ao abrir o mapa e o `F2` trazem as tabelas de materiais/páginas/texturas e a linha **"espinhos"** (triângulos com aresta maior que 20% da diagonal do mapa; use-a para comparar com o v15).
- **Novos comandos:** `tre-check PASTA` (confere o parser de lotes em todos os `.8tre`); `tre-info` e `map-info` agora mostram os lotes e a tabela de materiais com triângulos por material.
- **Correções de teste:** o teste de sintaxe do `mapviewer_main.cpp` agora exige só código de saída 0 (o MinGW emitia ~45 KB de avisos por causa dos stubs; era a única falha no seu Windows); arquivo fechado em `test_extractor.py`.
- **Ainda sem texturas na tela:** desenhar com `TXUV`/`LMUV` e carregar os `.tga` fica para o **v17** (os dados necessários já estão no `.f3map` v2).
- Testes: **118** (11 novos em `test_tre.py`: gramática completa, enchimento, bits altos em blocos grandes, nó que não fecha, ponta a ponta, `.f3map` v1/v2, `tre-check`; C++: v1, v2, lotes e fuzz em 3 arquivos).

## v15 (2026-10-19)
- **`F3VBMapViewer.exe` (novo, ao lado do `F3VBViewer.exe`):** escolher um mapa (dialogo ou `PgDn`/`PgUp`) e abri-lo em 3D: geometria do `.8tre`, planta do `.rle`, entidades, navegação, gatilhos, caminhos, sons, marcadores, efeitos, entradas e água; seleção de entidade; log `f3mapviewer_log_*.txt`. **Só compilado contra stubs; execução no Windows aguarda o seu teste.** Ver `docs/MAPVIEWER.md`.
- **`.8tre` decodificado (38/38 até o último byte):** `tre.py`; 1.946.527 triângulos; 99,06% dos índices dentro da caixa da folha. Spec: `docs/specs/tre.md`. Comando `tre-info`.
- **Formato `.f3map`** (`mapexport.py` + `f3map.h/.cpp`): mapa decodificado num arquivo só; `convert-retail --maps` grava um por mapa. Leitor C++ com checagem de limites, fuzz e validação nos 34 mapas reais.
- **Correção do v14:** a regra mundo → célula é única (`(pos − origem) / 0,5`, origem no canto mínimo do `.8tre`); o "fator por mapa" do v14 era um artefato. Corrigido nos docs e no relatório.
- Log com prefixo configurável (`f3mapviewer_log`); `map-info --tre/--f3map`.
- Imagens `_AM` (automap) e páginas de lightmap `.ctx` → `<nome>.tga` identificadas (555 TGA decodificam).
- Testes: **107** no total (`test_tre.py` com 9 novos, 2 do C++ `f3map` e a sintaxe do `mapviewer_main.cpp` na suíte).

## v14 (2026-10-14)
- **`.rle` (grade de tiles) decodificado e validado:** `tools/py/f3vb/rle.py` (leitor + escritor; re-codificação byte a byte nos 38 arquivos reais), imagem PNG da grade. Spec: `docs/specs/rle.md`.
- **`.map` (descrição do mapa) decodificado:** `mapfile.py` lê os 14 tipos de chunk (entidades com inventário/script/pele, efeitos, pontos de entrada, grafo de navegação, gatilhos e viagens, caminhos, sons, marcadores, água), todos com o payload inteiro explicado (0 byte sobrando nos 37 mapas); os números ainda sem nome do `EEOV` ficam preservados em hex. Spec: `docs/specs/map.md`.
- **Relatório, JSON e imagem de visão superior por mapa** (`mapreport.py`): grade + entidades por tipo + navegação + gatilhos + caminhos + entradas + sons + água.
- **Comandos novos:** `map-info`, `rle-info`; opção `--maps` em `extract-all` e `convert-retail` (grava `CONVERTED\maps\<mapa>.txt/.json/.png` e `maps_summary.txt`; `convert-retail` sem flags agora inclui mapas).
- Testes: **107** no total (13 novos em `tests/test_maps.py`) + correção do teste da RPGGL no Windows (agora é ignorado lá: usa POSIX).
- Documentação: especificações dos formatos, achados dos mapas, comparação com o OpenJE (`docs/COMPARACAO_OPENJE.md`).

## v13 (2026-10-13)
- **Humanos e "esqueleto 3D" (HumFSkl):** ossos do B3D casados com as juntas do GR2 por sufixo (`L Clavicle` ↔ `L Clavicle_1`) no **conversor** e no **visualizador** (`Scene::find_joint`); osso realmente ausente deixa o peso no bind em vez de colapsar a malha para a origem. Causa dos braços "em lâmina", medida no log do usuário.
- **Animações de humanos por família:** `HumM_*`/`HumF_*` (antes: `NomeDoModelo_*`, que não existe para humanos, por isso `animacoes=0`). O F3M de esqueleto leva todas as animações da família.
- **Conversor v13** (`CONVERTER_VERSION = 13`): refaça `CONVERTED` com `py -3 -m f3vb convert-retail --png --f3m` (os de v12 abrem, mas sem estes consertos).
- **Falhas da extração legíveis:** o relatório traz o resumo por causa e por pack e a lista completa em `FALHAS_COMPLETO.txt`.
- **Ferramentas novas:** `b3dmat NOME` (materiais, texturas, UVs e ossos de um modelo) e `pack-sample NOME...` (zip de amostra b3d + esqueleto + texturas + animações para enviar para análise).
- **Segunda engine:** RPGGL v0.2 em `engine_test/rpggl/` (inalterado), teste headless dentro da suíte (68 verificações, 8 s), análise e plano em `docs/RPGGL_ANALISE.md`, licença registrada (pendente do autor).
- Achados: escala 1/10,24 confirmada em 7 modelos (cão, Eyebot e 5 humanos, todos dentro de ±5%). Ver `docs/ACHADOS_DEMO.md`.
- Visualizador v13 (mesmas teclas do v12). Testes: 96 (Python, inclui C++ e o RPGGL) + `test_v12` com os testes novos de apelido de osso e osso ausente.

## v12 (2026-10-12)
- **Pasta `original_assets/` com `RETAIL/` (originais) e `CONVERTED/` (convertidos)**; `convert-retail` refaz CONVERTED sem os `.grp`; versão do conversor registrada; trava anti-asset (`scripts/verificar_sem_assets.py`, `scripts/empacotar.py`, `.gitignore`). Ver `docs/ORIGINAL_ASSETS.md`.
- **Causa provável das animações quebradas corrigida no conversor:** a geometria do B3D está ~10,24× maior que o esqueleto do GR2 (`DEFAULT_MESH_SCALE = 100/1024`, medido em CR_Dog e CR_FloatingEyeBot). Pose de bind parecia certa, animação não.
- **Posicionamento inicial do GR2:** o Eyebot tem `mundo × InverseWorld` = translação constante (0,0117; 0; 0,0087) em todas as juntas; o conversor compensa nas raízes (o "deslocamento de ~0,012" que estava sem explicação). Pose de bind skinada = malha (erro ~1e-7).
- **Visualizador v12:** log automático `logs\f3viewer_log_MM-DD-YY_hh-mm-ss.txt` (teclas, comandos, carregamentos, análise completa de malha/textura/ossos/animação); `P` agora liga/desliga a pose de bind; `K` lista os ossos no log; `F2` análise completa; `N`/`M`/`,`/`.` escala extra da malha; `f3v_analyze` gera o mesmo relatório sem janela. Ver `docs/VISUALIZADOR.md`.
- Documentação reescrita (README, COMO_TUDO_FUNCIONA, VISUALIZADOR, PARA_ONDE_VAMOS) e inventário de licenças (`docs/LICENCAS_E_DIREITOS.md`).
- Testes: 73 de Python (inclui compilar e rodar o núcleo C++) + `test_v12` (log, análise, escala, fuzz da análise).

## v11.1 (2026-10-11)
- `build.bat` corrigido para o Visual Studio 2026 (Ninja sem `-A x64`; fallback para o gerador do VS); `.bat` em CRLF; `testar_nucleo.bat` acha o `test_core.exe` nos dois layouts. Confirmado pelo usuário: compila, abre o Eyebot, 60 FPS.

## v11
- Extrator com interface (tkinter), formato F3M (`docs/VISUALIZADOR.md`), visualizador 3D em C++/OpenGL, exportador GLB com esqueleto e animação.

## v8 a v10 (resumo)
- v8: relatórios e catálogo `rht` x `grp`. v9: terreno de 64 bytes decodificado nas amostras. v10: leitor completo de B3D, exportador GLB com esqueleto/animação, natives de diálogo.
