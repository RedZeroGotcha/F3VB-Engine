# Relatório do v23.6: o que faltou, Android/Vulkan, controles e comunidade

Data: 27/11/2026. Base: F3VB v23.6 (entregue em `M1\f3vb_23_6_zip`).

## O que foi analisado

**Prints do autor (27/11):**
- Windows, RTX 3050:
  - Junktown em Direct3D 12 (20:39:37);
  - Vault em Vulkan (20:37:37).
- Android, Adreno 825:
  - Junktown em combate (21:29:41);
  - menu principal (21:29:36);
  - tela Setup, abas GAME (21:29:23) e GRAPHICS (21:29:16).

**Logs (`log_v23_6_f3vb.zip`):**

| arquivo | aparelho | o que tem |
|---|---|---|
| `f3vb_log_..._20-57-14.txt` | Adreno 825 | 1ª vez: seletor de pasta, menu, 28,5 s |
| `f3vb_log_..._20-59-16.txt` | Adreno 825 | sessão de 346 s: criação, Junktown, combate, save/load |
| `f3vb_log_..._21-20-35.txt` | **Galaxy A12** (PowerVR GE8320) | 8 linhas: para logo depois de abrir a tela Setup |

**Código do v23.6:** backend Vulkan, desenho do mapa e dos personagens, HUD, toque, controle e teclado.

Nada foi executado no PC do autor. Este documento só **propõe**. As correções entram nas próximas versões (ver
`PLANO_V24.md`).

---------------------------------------------------------------------------------------------------------------------------------
## 1. O que faltou no v23.6 e outras coisas da demo

### 1.1 Achados novos (nos logs e prints de hoje)
| # | Onde | O que acontece | Causa provável / proposta |
|---|---|---|---|
| 1 | Android, Setup (print 21:29:23) | O título "F3VB Engine v23.6 - Setup" fica **embaixo do relógio e dos ícones** da barra de status. No jogo, os ícones aparecem por cima do HUD de desempenho, e há uma faixa preta à esquerda (câmera/recorte da tela). | O app não entra em **tela cheia imersiva** nem respeita o recorte (display cutout). Ligar o modo imersivo (esconder as barras) e usar as margens seguras do recorte para a interface. |
| 2 | Android, GRAPHICS (21:29:16) | A opção mostra **MSAA 8x**, mas o log diz **"MSAA 4x"**. | O Setup oferece valores que a placa não tem. Listar só o que o aparelho aceita e mostrar o valor real usado. |
| 3 | Android, 1ª vez (log 20:57) | "AVISO: nao consegui gravar .../F3VB.ini" logo ao abrir. | O app tenta gravar antes de ter a permissão de arquivos. Gravar o `.ini` na pasta privada do app até ter a permissão, ou esperar a permissão. |
| 4 | Android, todos os logs | O log diz "sessão **X11**" no Android. | Texto errado no log (o Android não tem X11). |
| 5 | Android, HUD (fotos) vs log | O HUD mostra 34–39 FPS nas fotos; o log, a cada 30 s, diz **13 a 17 FPS** no Junktown. A média da sessão é 5750 quadros / 346 s = **16,6 FPS**. | O HUD mostra a média de meio segundo (pode pegar um instante bom). Mostrar também a **média**, o **1% low** e o **tempo do quadro**, como o programa de monitoramento do autor. Ver 2.6. |
| 6 | Log 21:06:11 | "selecao:  (efeito ok)": algo selecionado **sem nome**. | Entidade sem nome no `.stf` ou nome vazio do mapa: conferir no Wine o que o original mostra e não mostrar a tarja vazia. |
| 7 | Log 21:03:21 | O script liga/desliga `Ground_Blowing_DustEffects_012/017/020` duas vezes seguidas. | Inofensivo (nomes repetidos no mapa); conferir que não há dois efeitos iguais no mesmo lugar. |
| 8 | Print Vulkan, Vault (20:37:37) | Texto grande "UNABLE TO PATROL" no meio da sala. | Conferir no Wine se o original mostra essa fala (robô/script) e com que fonte/tamanho; se não mostrar, é aviso de script que o F3VB não deveria desenhar. |
| 9 | Android, combate (21:29:41) | O registro fica cheio de "You were hit that did N damage" em vermelho. | É a linha de dano do v23.5 (`DamageLog=0` desliga). No celular ocupa o registro inteiro: proposta de juntar golpes seguidos ou de deixá-la desligada por padrão no Android. |
| 10 | Android, carregamento (log) | "compressao 890 ms" no Junktown e 574 ms ao recarregar: as texturas são **comprimidas em ASTC no próprio celular a cada carga**. | Guardar as texturas ASTC já comprimidas num cache (como o `cache_videos`): a 2ª carga fica bem mais rápida. |
| 11 | PC e Android | O nome padrão do personagem é "None" (registro e barra). | É o do original (`Default_PC.CRT`), não é erro. Fica. |

### 1.2 O que ainda falta da demo (resumo do `FALTA_NO_JOGO.md`)
| Área | Falta | Situação |
|---|---|---|
| Interface | **Mapa da área** com notas (`MiniMap/AreaMap/AreaMapNote/AddNote.int`) | telas lidas; falta a imagem do mapa |
| Interface | `Feedback.int` (avisos flutuantes do original) no lugar do aviso verde próprio | dado conhecido |
| Interface | Ficha `<nome>.CRT` salva no DONE + pergunta de sobrescrever (achado no v23.6) | falta |
| Interface | `EditToken.int`, `Debug.int`, `DebugTools.int` | telas de ferramenta do original |
| Efeitos | Lança-chamas, laser, explosões, vidro, faíscas, chuva (`FX_*`) | faltam rastros/raios desses efeitos |
| Animações | Transições (ficar de pé → andar, virar no lugar), variações paradas, mistura entre animações | parcial |
| Áudio | Passos por material, ducking, sons por animação | parcial |
| Mundo | Navmesh do original (o F3VB usa A* na grade) | pesquisa |
| Combate | Rajada, tiro mirado (×2), AP da recarga, bônus de dano corpo a corpo pelos atributos | medir no Wine |
| Mundo | Carro e tocha em chamas | conferir no Wine |

### 1.3 Documentos que ficaram velhos com o v23.6
- `LICENCAS_E_DIREITOS.md`, linha "EGL / OpenGL ES 3.2": o OpenGL saiu; atualizar para "Vulkan/X11/NDK".
- `MAPVIEWER.md` e outros que citam o `F3VBMapViewer.exe`: marcar como histórico.

---------------------------------------------------------------------------------------------------------------------------------
## 2. Android e Vulkan: ASTC, FPS, resolução, HUD, aparelhos fracos

### 2.1 O que os logs mostram
| | Adreno 825 | Galaxy A12 |
|---|---|---|
| Chip | Snapdragon 8s Gen 4 (o Adreno 825 é dele) | MediaTek Helio P35 |
| GPU | Adreno 825 | PowerVR GE8320 (Rogue, Series8XE) |
| Força da GPU | topo de linha 2025 | ~43,5 GFLOPS (4 pipelines, 680 MHz) |
| Vulkan informado | 1.3.284 | **1.1.131** (o aparelho diz 1.1, não 1.0) |
| BC / ASTC | BC sim, ASTC sim → usa **ASTC** (correto) | BC não, ASTC sim → ASTC |
| Anisotrópico | 16x | 1x (sem o recurso) |
| Janela | **2640×1280** (3,4 milhões de pixels) | 1555×720 (1,1 milhão) |
| MSAA usado | 4x | 4x |
| RAM | 11 GB (4,2 livres) | 3,7 GB (1,2 livres) |
| Resultado | Junktown a **13–17 FPS** | **fecha** no primeiro quadro da tela Setup |

**ASTC funcionou como o autor pediu:** no Adreno, que tem BC **e** ASTC, o jogo escolheu ASTC 4×4 para tudo (45 texturas no
Junktown, 16 MB → 4 MB na placa).

### 2.2 Por que o Adreno 825 fica em ~16 FPS (e não 60)
A GPU é forte (o mesmo chip roda Genshin Impact a ~59 FPS no ultra). O problema é **a engine**. Em ordem de peso:

| # | Causa (confirmada no código ou no log) | Peso | Solução |
|---|---|---|---|
| 1 | **Resolução cheia da tela**: 2640×1280 com MSAA 4x, sem opção de baixar | muito alto | **Escala de resolução** (renderizar a 50–100% e esticar). O backend Vulkan já desenha numa imagem própria e copia (blit) para a tela, então a escala é barata de fazer. Opção no Setup + `RenderScale` no `.ini`. |
| 2 | **Nenhum descarte por visão (frustum culling)**: o Junktown inteiro (157.602 triângulos, 272 listas) é desenhado em todo quadro, **duas vezes** (cena + mapa de sombra) | alto | Caixa por bloco/lista e por entidade; só desenhar o que a câmera (e a luz da sombra) vê. A câmera isométrica vê uma parte pequena do mapa. |
| 3 | **Luz em tempo real (PBR) + sombra 2048 + 10 luzes pontuais** por pixel | alto | Perfil "Celular": luz Original (lightmaps da demo), sombra 1024 ou desligada, no máximo 4 luzes por objeto. |
| 4 | **Pele (skinning) na CPU**: cada personagem (11 vivos) é deformado no processador a cada quadro | médio | Skinning na GPU (ossos num buffer). |
| 5 | **Índices e vértices reenviados todo quadro** pela frente "estilo GL1" (só os vértices do mapa ficam fixos) | médio | Buffers fixos de índices por lista e menos chamadas de desenho. |
| 6 | **Sem pré-rotação**: o jogo é deitado num celular "de pé"; a swapchain usa IDENTITY e o Android gira a imagem no compositor | médio | Usar o `currentTransform` da superfície e girar a projeção (o Google mostra que isso tira a preempção do SurfaceFlinger e baixa a frequência da GPU). |
| 7 | MSAA 4x numa tela de 3,4 MP | médio | Em GPUs de ladrilho (Adreno, Mali, PowerVR) o MSAA é barato, mas não de graça: perfil "Celular" com 2x ou desligado e escala de resolução. |
| 8 | VSync e ritmo de quadros | baixo | Ritmo de quadros fixo (30/60) para não oscilar e esquentar menos. |

**Meta:** com 1 + 2 + 3 o Adreno 825 deve passar de 60 FPS no Junktown. É o primeiro teste a fazer (ver o plano).

### 2.3 Galaxy A12 (PowerVR GE8320): por que fecha
**O que se sabe:**
- O Vulkan abriu: dispositivo, swapchain, MSAA 4x e ASTC.
- A tela Setup foi montada ("pre-configuracao: aberta (2 fontes)").
- Depois disso, **nada**: o primeiro quadro desenhado fecha o app. O log não pega o erro, porque é um fechamento por sinal do
  driver.

**O que o backend Vulkan pede hoje** (lido no código):
- Vulkan **1.0** e `VK_KHR_swapchain`;
- `VK_KHR_maintenance1` só se o aparelho for 1.0 (viewport invertida);
- os recursos (anisotrópico, BC, ASTC) são todos **opcionais**.

Ou seja, a falta de extensões não é o problema: o GE8320 tem o que o F3VB pede.

**Suspeitas, da mais provável para a menos provável:**
1. **Cópia (blit) para a swapchain sem conferir o formato.** O código confere `TRANSFER_DST` da swapchain, mas **não** confere
   `BLIT_SRC` do `R8G8B8A8` nem `BLIT_DST` do formato da swapchain (nem o filtro linear da cópia). Em PowerVR isso é uma causa
   conhecida de travamento. Saída: conferir os formatos e, se faltar, copiar com um triângulo de tela cheia (desenho, não blit).
2. **Pool de descritores muito grande:** 16.384 conjuntos com 16.384 amostradores, criado de uma vez. Num driver com 3,7 GB e pouca
   memória livre pode falhar ou estourar. Saída: pools menores, criados sob demanda.
3. **Shader pesado demais para o compilador do driver:** o mesmo shader com PBR + 16 luzes + sombra é usado até na interface.
   Saída: shaders separados e simples (interface, "Lite" sem PBR).
4. **MSAA 4x + profundidade D32** numa GPU tão pequena. Saída: no perfil "Fraco", sem MSAA e profundidade de 16/24 bits.
5. **Bug do driver** com algo que o Mesa e o SwiftShader aceitam. Só a camada de validação no aparelho mostra.

**Como descobrir de verdade (antes de corrigir no escuro):**
- Log gravado **na hora** (flush a cada linha) e marcos dentro do primeiro quadro: "criando pipeline X", "blit", "present".
- Capturar o **sinal** (SIGSEGV/SIGABRT) no Android e gravar a pilha no log, como o Windows já faz.
- APK de teste com a **camada de validação do Vulkan** junto (`libVkLayer_khronos_validation.so`, Apache-2.0) e
  `F3VB_GFX_VALIDATION=1` pelo Setup: os erros vão para o log.
- Simular aparelho fraco no PC: a **camada de perfis da Khronos** (`VK_LAYER_KHRONOS_profiles`) faz o SwiftShader/lavapipe fingir os
  limites do perfil "Android Baseline" (1.0/1.1, poucas extensões). Entra no autoteste.
- O autor roda o APK de teste no A12 e manda o log.

### 2.4 60 FPS no Galaxy A12 é possível?
É uma GPU de ~43,5 GFLOPS, cerca de 1/50 do Adreno 825. O jogo original (2003) rodava em placas desse porte, então **dá**, mas só
com um perfil próprio:
- resolução interna de 50–60% (~900×420, esticada para 1555×720);
- sem MSAA;
- luz Original (lightmaps da demo), **sem sombra em tempo real** e sem luzes pontuais por pixel;
- shader "Lite" (uma textura × lightmap × cor);
- anisotrópico desligado; ASTC (já é);
- frustum culling, buffers fixos e skinning na GPU (itens 2, 4 e 5 da tabela 2.2, que valem para todos);
- partículas com limite menor; distância de desenho menor.

Meta honesta: **30 FPS estáveis primeiro, depois 60** no menu e no Junktown. Os resultados vão medidos no `CONFERENCIA`.

### 2.5 Perfis de gráfico (proposta)
| Perfil | Para quem | Resolução | MSAA | Luz | Sombra | Shader |
|---|---|---|---|---|---|---|
| **Fraco** | PowerVR GE8320, Mali-G52, Adreno 6xx baixo | 50–60% | não | Original (lightmaps) | não | Lite |
| **Celular** | Adreno 7xx/8xx, Xclipse, Mali-G7xx | 75% | 2x | Real-time | 1024 | completo, ≤4 luzes |
| **PC** | RTX 3050 etc. | 100% | 4–8x | Real-time | 2048 | completo |
| **Personalizado** | — | qualquer | | | | |

O perfil vem escolhido na **primeira abertura** pela GPU detectada (nome + versão do Vulkan + limites) e fica mudável no Setup.

### 2.6 Resolução, HUD e tela no Android
- **Resolução:** nova opção "Render resolution" (50/60/75/85/100%) no Setup e no menu de vídeo do jogo, nas 3 plataformas.
- **Escala da interface:** a barra de ações e o registro ficam pequenos num celular de 6,7" a 2640×1280 ("não dá pra ver nada
  direito"). Opção "UI scale" (100–200%) só para a interface, independente da resolução 3D.
- **Tela cheia imersiva + recorte:** itens 1.1 #1.
- **HUD de desempenho**, com opções de **posição** (4 cantos), **tamanho** (pequeno/médio/grande), **orientação** (em pé ou
  deitado, ou seja, linhas ou colunas) e **opacidade**. Conteúdo pedido pelo autor, nas 3 plataformas:

| Linha | Windows | Linux | Android |
|---|---|---|---|
| API + **versão do driver Vulkan** | sim (Vulkan); **não** com Direct3D 12 (pedido do autor) | sim | sim |
| FPS, média, 1% low, tempo do quadro (ms) | sim | sim | sim |
| Uso de **CPU** (do sistema e do jogo) | sim (`GetSystemTimes`/`GetProcessTimes`) | `/proc/stat`, `/proc/self/stat` | do jogo: `/proc/self/stat`; do sistema: limitado no Android 8+ |
| **RAM** do sistema (usada/total) | sim | sim | sim |
| **Memória do app** (o F3VB) | `GetProcessMemoryInfo` | `/proc/self/status` (VmRSS) | `/proc/self/status` (VmRSS) |
| Memória da GPU | DXGI (`QueryVideoMemoryInfo`) | Vulkan `VK_EXT_memory_budget` se houver | idem, se houver |
| **Temperatura** | CPU/GPU só com API do fabricante (NVAPI); senão "?" | `/sys/class/hwmon`, `/sys/class/thermal` | bateria (sempre disponível) + "margem térmica" do Android 11+ (`AThermal_getThermalHeadroom`); a temperatura exata da CPU/GPU é bloqueada em muitos aparelhos |
| Placa, plataforma | sim | sim | sim |

---------------------------------------------------------------------------------------------------------------------------------
## 3. Controles e gameplay

### 3.1 Como está hoje (lido no código)
| Ação | Teclado/mouse (F3.ini do original + extras) | Controle | Toque (Android) |
|---|---|---|---|
| Andar | clique; W A S D | stick esquerdo | toque no chão |
| Cursor | mouse | stick direito | dedo |
| Clique / clique direito | botões do mouse | A / X | toque / segurar 0,5 s |
| Modo de ataque | **A** ou Espaço | RT | botão ATTACK |
| Inventário / Pip-Boy / Ficha | I / P / C | Y / D-pad cima / Back | — |
| Opções: jogo, vídeo, carregar, atalhos, multi | G / V / L / H / M | — | — |
| Primeira pessoa | F | D-pad baixo | — |
| Salvar / carregar rápido | F5 / F9 | D-pad esquerda / direita | — |
| Câmera: girar / altura / zoom | setas / PgUp PgDn / roda | LT + stick direito / LB RB | 2 dedos arrastando, ROTATE (45°) / pinça |
| Câmera de volta | Home | R3 | CAMERA |
| Correr | segurar Shift (com W A S D) | L3 (ou stick até o fim) | — |
| Sneak / Use Skill / trocar modo da arma | botões da barra | — | — |
| Escolha no diálogo | 1–9 | clique (A) | toque |
| Menu / voltar | Esc | B / Start | MENU |
| Extras do F3VB | F1/F3 estatísticas, F2 marcadores, F4 névoa, Ctrl+F tela cheia, F9 navegador (no menu) | — | — |
| Teclado virtual | — | — | só na criação e no navegador |

### 3.2 Problemas
1. **O controle não faz tudo o que o teclado faz:** faltam G/V/L/H/M, Sneak, Use Skill, trocar o modo da arma (PUNCH/…), trocar a
   arma da mão, F2/F4 e o diálogo direto por número.
2. **Conflitos no teclado:** **A** é "modo de ataque" (F3.ini original) e também "andar para a esquerda" (W A S D do F3VB). O
   código resolve com exceções (no modo de ataque o A anda), o que confunde. No modo de depuração, **L** e **W** também têm dois
   significados.
3. **"Comandos trocados" no Android:** o controle aparece como "Android gamepad 14". O Android entrega códigos `BUTTON_A/B/X/Y`
   que alguns controles (layout Nintendo, controles genéricos) mandam trocados. Não há tabela por modelo nem tela para remapear.
4. **O toque tem só 4 botões** (MENU, ATTACK, CAMERA, ROTATE) e os gestos (segurar = clique direito, 2 dedos = girar, pinça =
   zoom). Inventário, Pip-Boy, F5/F9, correr, primeira pessoa etc. só pelos botões da barra do original ou não existem no toque.
5. **Não existe tela de controles** para ver ou trocar as teclas nas 3 plataformas (só o `Options_Hotkeys.int` do original).

### 3.3 Proposta: um só mapa de ações, igual nos 3 dispositivos
Como os Fallout 3D atuais fazem: o jogo conhece **ações** ("Inventário", "Atacar", "Sneak"…), e cada ação tem uma tecla, um botão
do controle e um botão de toque. Tudo passa pelo mesmo lugar, então o que funciona no teclado funciona igual no controle e no
toque.

- **Tabela de ações** (~40): todas as teclas do `F3.ini` original + extras do F3VB, cada uma com nome em inglês e português.
- **`[Controls]` no `F3VB.ini`:** `Inventory=I | Pad:Y | Touch:INV`. A tela "CONTROLS" no Setup e no menu de opções permite trocar.
- **Conflito do A:** perfil padrão "Clássico" (A = ataque, como o original; andar pelas setas ou clique) ou "Moderno" (W A S D anda;
  ataque em Espaço/R). O jogador escolhe; nada de exceção escondida.
- **Controle:**
  - camada com LB segurado (LB + Y = Pip-Boy, LB + X = Sneak…) para caber tudo;
  - roda de ações (radial) no D-pad;
  - base de controles do SDL (`gamecontrollerdb.txt`, licença zlib, só os dados) para acertar A/B/X/Y por modelo;
  - tela "aperte o botão…" para remapear.
- **Toque = teclas de PC desenhadas na tela** (pedido do autor):
  - teclas virtuais com o **mesmo rótulo e a mesma função** das teclas do PC: `W A S D`, `I`, `P`, `C`, `A`, `F`, `F5`, `F9`,
    `Esc`, `Espaço`, `Shift`, `Home`, setas, `PgUp/PgDn`;
  - cada tecla manda **o mesmo código** da tecla real;
  - posição, tamanho e transparência editáveis (modo "editar layout"), com 2 layouts prontos ("PC completo" e "Mínimo");
  - joystick virtual para W A S D;
  - os gestos que já existem continuam (pinça = zoom, 2 dedos = girar, segurar = clique direito);
  - teclado virtual completo em qualquer tela de texto.
- **Teste:** o autoteste confere que **toda ação** pode ser feita pelo teclado, pelo controle e pelo toque.

### 3.4 Gameplay (o que melhorar além dos controles)
- Combate: rajada, tiro mirado, AP da recarga e bônus corpo a corpo (medir no Wine), registro de dano mais curto (1.1 #9).
- Sneak e perícias pelo controle/toque (3.2 #1).
- Mapa da área, Feedback.int e ficha `.CRT` (1.2).
- Animações de transição (1.2), que deixam o movimento "liso" como no original.

---------------------------------------------------------------------------------------------------------------------------------
## 4. Fidelidade, comunidade, licenças, como ajudar e compilar

### 4.1 Fidelidade ao original (como o projeto trabalha)
- **Referência é a demo rodando** (Wine na sandbox; VM se precisar), não suposição: cada sistema é medido e anotado nas
  `ANALISE_*.md`.
- **Dois modos sempre separados:** "Original (demo)" (padrão: câmera, escuridão, luz, regras como o original) e as melhorias do
  F3VB (luz em tempo real, RTX no v24, W A S D…) como **opção**.
- Cada versão tem o `CONFERENCIA_V*.txt` com cada pedido e cada print.
- O que não dá para medir fica marcado como **[hipótese]** no `FALTA_NO_JOGO.md`.

### 4.2 Licenças (estado e pendências)
| Item | Licença | Situação |
|---|---|---|
| **Código do F3VB** | **ainda não escolhida** ("todos os direitos reservados" por padrão) | **Decisão do autor**, necessária antes de abrir para a comunidade. Opções: MIT ou Apache-2.0 (qualquer um pode usar, inclusive em projeto fechado; compatível com tudo o que já usamos) ou GPL-3.0 (quem distribuir tem de dar o código; permitiria usar código do FreeFT). A opção A do FreeFT (24/11) **não** obriga a GPL. |
| blendergranny (parser GR2 + porte C++) | MIT | aviso junto (`third_party/`, pacote do `.exe`) |
| open-vanburen (fatos + código adaptado do mundo dos scripts) | MIT | aviso junto |
| Decodificador Bink (portado do FFmpeg) | LGPL-2.1+ | código dentro do projeto, aviso junto |
| Vulkan-Headers | Apache-2.0 / MIT | aviso junto |
| Gradle Wrapper | Apache-2.0 | no `android/` |
| FreeFT (Fallout Tactics) | GPL-3.0 | **só como documentação** (opção A); nada copiado |
| Proposta nova: camada de validação Vulkan (APK de teste) | Apache-2.0 | só no APK de teste |
| Proposta nova: `gamecontrollerdb.txt` (SDL) | zlib | só os dados |
| **Dados do jogo** (demo, Fallout Tactics) | Interplay/Bethesda | **nunca** entram no projeto nem nos pacotes (`verificar_sem_assets.py`) |

### 4.3 Comunidade: como abrir o projeto (proposta)
- **Repositório público** com README em **inglês**, mais o português (a comunidade do Van Buren é internacional: open-vanburen,
  NMA, fóruns do Fallout).
- `CONTRIBUTING.md` com:
  - as regras do `CLEANROOM.md` (nada de dados do jogo, nada de código vazado ou sem licença);
  - estilo do código;
  - como testar.
- **Modelo de relato de erro** (issue) pedindo:
  - aparelho/GPU, sistema, versão do F3VB;
  - o **log** (`logs/` ao lado do `.exe`; `Download/F3VB/logs` no Android);
  - print e passos.
- **Lista de aparelhos testados** (`docs/APARELHOS.md`): GPU, driver, Vulkan, FPS, o que funciona. Hoje já há 3 linhas: RTX 3050
  (Windows), Adreno 825 e PowerVR GE8320.
- Créditos no README: open-vanburen, blendergranny, FFmpeg, FreeFT (documentação), testadores.
- Divulgação (quando o autor quiser): NMA, r/Fallout, Discord do open-vanburen, com vídeo e o link do repositório.

### 4.4 Como ajudar
1. **Testar** em aparelhos diferentes (principalmente GPUs fracas e PowerVR/Mali) e mandar o log.
2. **Comparar com o original:** prints/vídeos da demo de verdade (o mesmo lugar no original e no F3VB).
3. **Traduzir** (`lang/*.txt`).
4. **Documentar formatos** (`docs/specs/`), sempre com palavras próprias.
5. **Código:** pegar um item do `FALTA_NO_JOGO.md` ou do plano.

### 4.5 Como compilar (resumo do `README.md`/`PLATAFORMAS.md`)

| Plataforma | Precisa | Comando |
|---|---|---|
| **Windows** | Visual Studio 2022 (C++) + CMake | `viewer\build.bat` no Developer Command Prompt (log em `viewer\build\`) → `F3VB.exe` |
| **Linux** | g++/clang, CMake, `libx11-dev` | `cmake -S viewer -B build && cmake --build build -j` → `F3VB`; AppImage pelo script de pacote |
| **Android** | Android Studio/SDK + NDK, JDK | `android\build_so.bat` (biblioteca) e `android\build_apk.bat` (APK); Linux: `android/build_so.sh` |
| **Conferências** | Python 3.10+ | `python -m pytest tools/py/tests`; `tools/wincross/checar_windows.sh` (Windows cruzado); `scripts/empacotar.py` (pacote sem dados do jogo) |

**Para jogar:**
- **PC:** a pasta da **demo original do Van Buren** (com `F3.exe`, `resource.rht` e `data/`), escolhida na primeira abertura.
- **Android:** a demo copiada para o aparelho (ex.: `Download/F3 VB/Van Buren Demo 2003`).

---------------------------------------------------------------------------------------------------------------------------------
## 5. Resumo das prioridades (o que eu faria primeiro)
1. **Android jogável:**
   - escala de resolução;
   - frustum culling;
   - perfil "Celular";
   - pré-rotação;
   - tela cheia imersiva;
   - cache ASTC.
   Medir o Adreno 825 (meta ≥ 60 FPS).
2. **Diagnóstico do PowerVR:**
   - log com flush e captura de sinal;
   - camada de validação;
   - blit conferido;
   - pools menores;
   - shader Lite + perfil "Fraco".
   Medir o A12 (meta 30 → 60 FPS).
3. **Controles unificados:** tabela de ações, teclas virtuais de PC, remapeamento.
4. **HUD novo:** driver, CPU, RAM do app, temperatura, posição e tamanho.
5. **Licença do projeto** (decisão do autor) e a parte da comunidade.

Tudo isso está distribuído por versão no `PLANO_V24.md`.

---------------------------------------------------------------------------------------------------------------------------------
## Fontes
- Logs do autor: `log_v23_6_f3vb.zip` (3 arquivos), prints de 27/11.
- PowerVR GE8320 / Helio P35:
  - https://nanoreview.net/en/soc-compare/mediatek-helio-p35-vs-mediatek-helio-g50 (43,5 GFLOPS, Vulkan 1.1, 680 MHz);
  - https://www.notebookcheck.net/PowerVR-GE8320-Graphics-Card-Benchmarks-and-Specs.372646.0.html.
- Adreno 825 / Snapdragon 8s Gen 4:
  - https://www.notebookcheck.net/Adreno-825-vs-Adreno-829_13111_13407.247598.0.html (Genshin ~59 FPS ultra);
  - https://www.gsmarena.com/qualcomm_snapdragon_8s_gen_4_announced_with_kryo_cpu_adreno_825_gpu-news-67213.php.
- Pré-rotação no Android:
  - https://developer.android.com/games/optimize/vulkan-prerotation;
  - https://docs.vulkan.org/samples/latest/samples/performance/surface_rotation/README.html.
