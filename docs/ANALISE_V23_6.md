# Análise do v23.6: só Vulkan e Direct3D 12, faca gigante, painel NOME/IDADE/SEXO, auditoria

Pedidos do autor de 27/11 15:42 (5 prints do v23.5 no Windows, Vulkan, RTX 3050) e de 27/11 18:10 ("Comece o v23.6 agora!").
O v23.6 é **só de correções**: o Tactics de verdade e a RTX (só Windows, testada na RTX 3050) ficam para o v24 (`PLANO_V24.md` §7).
Plano: `PLANO_V23_6.md`. Conferência item por item: `CONFERENCIA_V23_6.txt`.

Como nas versões anteriores, tudo foi conferido primeiro na **demo original rodando no Wine** (cópia na sandbox; nada no PC do
autor) e depois testado de verdade no F3VB.

---

## 1. O OpenGL saiu das três plataformas

### Por quê
O OpenGL continuava fechando o jogo na NVIDIA do autor (print do Setup, 15:29:53). Decisão do autor: tirar o OpenGL do Windows, do
Linux e do Android. Ficam o Vulkan nas três e o Direct3D 12 no Windows.

| plataforma | antes (v23.5) | v23.6 | texturas |
|---|---|---|---|
| Windows | OpenGL 4.6, Vulkan, D3D12 | **Vulkan** (padrão), **Direct3D 12** | BC1/BC3 |
| Linux | OpenGL 4.6 (GLX), OpenGL ES 3.2 (EGL), Vulkan | **Vulkan** | BC1/BC3 |
| Android | OpenGL ES 3.2 (EGL), Vulkan | **Vulkan** (o manifesto exige) | **ASTC 4×4 sempre** |

### O que saiu do código
- `viewer/src/gfx/backend_gl.cpp`, o backend OpenGL 4.6 / GL ES 3.2.
- **Windows** (`win_platform.cpp`): formato de pixel com MSAA, contexto WGL, `SwapInterval`, extensões e anisotrópico pelo GL. O
  `opengl32` saiu da ligação do `F3VB.exe`.
- **Linux** (`platform_x11.cpp`): GLX e EGL inteiros (carregamento, escolha do visual, contexto, troca de quadro). A janela X11
  fica, sem contexto: o Vulkan só precisa dela.
- **Android** (`platform_android.cpp`): EGL inteiro. O manifesto troca `glEsVersion` por `android.hardware.vulkan.version`
  (1.0, obrigatório) e `android.hardware.vulkan.level`.
- `GLDebug` do `.ini` e `gfx::set_gl_debug`; as opções "OpenGL 4.6" / "OpenGL ES 3.2" do Setup e do `Renderer=`.
- As ferramentas que só existiam em OpenGL: `F3VBViewer`, `F3VBMapViewer` e o protótipo `F3VBMobileLinux` (pasta `mobile/`).
  O **OBJECT BROWSER** e o **MAP BROWSER** do próprio jogo (Vulkan/D3D12) fazem o papel delas. Os testes de sintaxe delas no Python
  saíram junto.

### O que ficou
- `gfx/gl1_front.cpp`: a "frente" no estilo GL1 que o jogo chama. Não é OpenGL: só grava o quadro e entrega ao Vulkan ou ao D3D12.
- `gfx/shaders_glsl.h`: continua sendo a fonte do SPIR-V do Vulkan (`vk_spirv.h`).
- O `enum Api` ainda tem `GL`/`GLES`, só para ler um `.ini` antigo: `Renderer=gl46` ou `gles32` vira `vulkan` e o log diz
  "renderer: 'gl46' nao existe mais nesta plataforma (o OpenGL saiu no v23.6): uso vulkan".
- Se o Vulkan não abrir no Windows, o jogo tenta o D3D12 (e vice-versa); no Linux e no Android não há alternativa e a mensagem
  (agora em inglês) diz para ver o log.

### Conferência das dependências (feita nos binários)
| binário | resultado |
|---|---|
| `F3VB.exe` (Windows) | importa `KERNEL32`, `USER32`, `SHELL32`, `WINMM`, `ole32`, `d3d12`, `dxgi`, `d3dcompiler_47`, `vulkan-1`, `xinput*`, `binkw32` e a CRT. **Nenhum `opengl32.dll`.** |
| `F3VB` (Linux) | só `libX11`, `libvulkan` (dlopen), `libasound`/`libpulse` (dlopen) e a libc/libstdc++. **Nenhum `libGL`, `libEGL`, `libGLESv*`.** |
| `libf3vb.so` (Android) | `andchk.sh`: 52 fontes compilam e o `.so` liga com `--no-undefined`; **nenhum símbolo `gl*`/`egl*`**. |
| CMake inteiro no Windows (cruzado) | `checar_windows.sh`: todos os alvos compilam, **0 avisos**. |

### Superfície XCB (novo)
O teste do caminho do Android no PC precisa de um Vulkan com ASTC. O lavapipe (Mesa) não tem ASTC; o **SwiftShader** tem
(`textureCompressionASTC_LDR = true`, Vulkan 1.3), mas só oferece a superfície **XCB**, não a Xlib. Por isso o backend Vulkan do Linux
agora usa a Xlib quando o driver tem e, se não tiver, a XCB sobre a mesma janela X11 (`XGetXCBConnection` do `libX11-xcb.so.1`,
aberto na hora). A estrutura `VkXcbSurfaceCreateInfoKHR` é declarada no próprio código para não depender do `libxcb-dev`. Isso
também ajuda qualquer driver Linux que só tenha XCB.

### ASTC no Android
- O Android **sempre** usa ASTC 4×4 nas texturas do mundo, em qualquer GPU, mesmo nas que também têm BC (a Xclipse 920, por exemplo,
  é RDNA 2). O `TextureCompression` do `.ini` é ignorado no Android ("auto"), e a tela Setup mostra "ASTC 4x4 (always on Android)".
- Se o aparelho não tiver ASTC no Vulkan (raríssimo), as texturas vão em RGBA8 e o log diz isso. Não há troca para BC.
- `F3VB_TEST_ASTC=1` no PC aplica exatamente essa regra. No v23.3 ela dependia do OpenGL ES; agora funciona em qualquer API.
- O autoteste confere: no caminho do Android, **nenhuma** textura BC e, se a placa tem ASTC, ASTC usado. Teste feito no SwiftShader
  (que tem BC **e** ASTC, como a Xclipse): o log mostra "opacas -> ASTC 4x4, com alfa -> ASTC 4x4".

---

## 2. A faca gigante na mão do insurgente (prints 15:34:57 e 15:33:26)

**Causa (regressão do v23.5).** Para as portas do Vault aparecerem, o v23.5 mudou `guess_mesh_scale`: com esqueleto "parado" (todas
as juntas na origem) e malha pequena, usar a escala crua 1,0 em vez de 100/1024. A faca presa na mão do insurgente tem exatamente
esse tipo de esqueleto e caiu na regra: ficou ~10 vezes maior (do tamanho de uma pessoa).

**Correção.** A regra nova vale só para **cenário** (DOR, USE e CON), que foi o que o v23.5 provou no Wine. Armas presas no osso da
mão e partes de personagem voltam à regra antiga (`guess_mesh_scale(model, joints, static_scenery = false)`).

**Quem usa a escala crua agora** (todas as entidades dos 8 mapas do autoteste, pelo log):

| modelo | tipo | quantas |
|---|---|---|
| `DS_Vault13_Doors{1}Door01` | DOR | 18 |
| `DS_Vault13_Doors{3}Elevator_door01` | DOR | 2 |
| `DS_Mesa_VEntrance` | DOR | 2 |
| `DS_Mesa_Console` | DOR | 2 |
| `IT_MainMenu_boxcar` | USE | 1 |

Nenhum personagem e nenhuma arma.

**Teste novo no autoteste:** "armas na mao dos NPCs: N com tamanho plausivel". A caixa da arma × a escala tem de ser menor que 0,9 ×
a altura do personagem. Resultado: 5 NPCs armados, todos OK. As fotos de combate e morte em Junktown mostram o insurgente morto
sem a lâmina gigante.

---

## 3. Criação de personagem: o painel NOME / IDADE / SEXO (print 15:32:24)

### O que o original faz (medido no Wine)
O `.int` que faltava é o **`CharGen_NAS.int`** (NAS = Name, Age, Sex). O `FALTA_NO_JOGO.md` o chamava de "variante da criação de
personagem"; não é: é o painel que abre por cima da tela.

- Clicar em **`btnName`, `btnAge` ou `btnSex`** (a faixa "None / AGE 21 / MALE" de cima) abre o **mesmo** painel (`winNAS`, em 8,36,
  531×92), por cima das linhas ST e PE.
- **Nome:** campo `editName` (fonte Fallouty 12, verde). Ao abrir, o nome vem **todo selecionado** (fundo azul): a primeira letra
  digitada troca o nome inteiro. A faixa de cima acompanha a digitação.
- **Idade:** setas `btnAge-` / `btnAge+` e dois dígitos (`winAge10`, `winAge1`, imagens `f3_digit_N`). Começa em **21**
  (`Default_PC.CRT`). Limites medidos: **0 a 99**, parando nas pontas (90 cliques em + param em 99; 110 cliques em − param em 00).
- **Sexo:** dois botões com imagem, `btnMale` e `btnFemale`, com estado marcado. "Female" troca o boneco (corpo `HumF`), troca a
  lista de penteados (Afro, Bald, Beehive, Betty, Bob, Bun...) e esconde Mustache e Beard.
- **DONE** (`btnDone`) ou **Enter** fecham o painel. O nome digitado fica.
- A dica do painel de baixo mostra o título do botão sob o mouse (ex.: "Age").

### O que o F3VB fazia
Cada botão trocava o valor direto: idade +1 (de 16 a 45, voltando ao começo), sexo alternando e o nome editado na própria faixa.
Não havia o painel.

### O que o F3VB faz agora
O `CharGen_NAS.int` original é carregado (18 telas `.int`) e funciona como no Wine: os três botões abrem o painel, há seleção
azul no nome, o cursor do campo pisca, a idade vai de 0 a 99 nos dígitos e os botões homem/mulher ficam marcados. DONE e Enter
fecham. Um clique na moldura do painel não passa para os botões +/− de ST/PE que estão embaixo. A ficha `.CRT` aceita idade de 0
a 99 (antes, 16 a 99).

Testado com cliques de verdade (xdotool) no F3VB em Vulkan: abrir pela idade, 3 × "+" (21 → 24), Female (o boneco vira `HumFNor`),
digitar "Max" (troca o "None"), DONE fecha.

### Achado novo (fica para o v24)
No DONE, o original grava a ficha em `Documentos\F3\Characters\<nome>.CRT` e, se já existe, pergunta "...already exists. Do you want
to overwrite it?" (YES/NO). O F3VB guarda o personagem no save do jogo. Entrou no `FALTA_NO_JOGO.md`.

---

## 4. "Targeted attack on entity." (prints 15:34:57 e 15:33:26)

Medido no Wine, em Junktown, com o GMC Soldier ao lado do jogador:
- Escolher a arma (PUNCH) e clicar no personagem: **uma** linha verde "-Targeted attack on entity". O modo de ataque **desliga**
  depois da ordem: os cliques seguintes sem escolher a arma não escrevem nada.
- Repetir arma + clique 3 vezes: **4 linhas iguais** no registro. O original **não** junta linhas repetidas.

O F3VB escreve uma linha por ordem de ataque, como o original. As 8 linhas do print são 8 cliques de ataque; o comportamento fica
como está. O que difere (no F3VB o modo de ataque fica ligado até desligar) é uma escolha do F3VB, que permite o combate com W A S D.

**Mira:** no modo de ataque, o original troca o cursor pela mira vermelha (`AttackCursor.tga`, círculo com cruz e uma setinha)
sobre o alvo em ciano. O F3VB já usa o mesmo `AttackCursor.tga`.

---

## 5. Textos em português com o jogo em inglês
O título da janela era sempre "F3VB Engine v23.5 - Van Buren (demo técnica)" (aparece em todos os prints). Agora:
- com o jogo em inglês: "**F3VB Engine v23.6 - Van Buren (tech demo)**";
- também traduzidos: as caixas de erro (pasta da demo inválida, gráfico que não abre, menu que não carregou) e o título do seletor
  de pasta do Windows.

Conferido por script: todos os textos passados a `say()`/`tr()` têm a versão em inglês.

---

## 6. Tela Setup (print 15:29:53)
- **Graphics API:** Windows "Vulkan" / "Direct3D 12"; Linux e Android só "Vulkan".
- **Texture compression:** "On (BC1/BC3)" no PC; no Android, "ASTC 4x4 (always on Android)".
- Os textos de ajuda do `F3VB.ini` (em inglês) foram atualizados: `Renderer` = "vulkan (default) | d3d12 (Direct3D 12)" no Windows e
  "vulkan (the only renderer on this platform)" no Linux/Android. O `GLDebug` saiu.

---

## 7. Testes do v23.6
Veja os resultados no `CONFERENCIA_V23_6.txt` (seção C).
