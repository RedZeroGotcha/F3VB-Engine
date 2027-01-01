# F3VB v23.1: um jogo, três sistemas (Windows, Linux, Android)

Até o v22.2 só o Windows tinha o jogo inteiro; o Linux e o Android tinham um visualizador de mapas à parte (`mobile/`).
No v22.3 o **jogo foi separado da janela**: o `viewer/src/game_main.cpp` é o mesmo nos três sistemas, e só a camada do sistema muda.

```
                    game_main.cpp (menu, criação, mapas, scripts, combate, inventário, containers, efeitos, saves, navegadores)
                    map_render.cpp  actor_gl.cpp  gui_gl.cpp  vfx_gl.cpp  video_player.cpp  audio.cpp   (OpenGL 1.x de função fixa)
                                         |                                       |
            +----------------------------+-------------------+                   |
            |                            |                   |                   |
   Windows (F3VB.exe)            Linux (F3VB)        Linux ES (F3VB_GLES)   Android (libf3vb.so)
   WinMain + wnd_proc            platform_x11.cpp    platform_x11.cpp        platform_android.cpp
   WGL (opengl32)                GLX (libGL)         EGL + OpenGL ES 3       EGL + OpenGL ES 3
   win_platform.cpp              posix_platform.cpp  + gles/gl1_on_gles.cpp  + gles/gl1_on_gles.cpp + posix_platform.cpp
   waveOut                       ALSA ou PulseAudio  ALSA ou PulseAudio      AAudio (dlopen)
   videos: binkw32.dll da demo   videos: .f3v        videos: .f3v            videos: .f3v
   (ou .f3v com VideoNative=1)   (convertido 1 vez)  (convertido 1 vez)      (convertido 1 vez)
```

## v23.6: só Vulkan e Direct3D 12 (o OpenGL saiu das três plataformas)
Decisão do autor depois do v23.5: o OpenGL fechava o jogo na NVIDIA. A partir do v23.6:

| API | Windows | Linux | Android |
|---|---|---|---|
| Vulkan (`vulkan`) | sim (padrão) — `vulkan-1.dll` | sim (único) — `libvulkan.so.1`; superfície Xlib ou, se o driver não tiver, XCB (`libX11-xcb.so.1`) | sim (único) — `libvulkan.so`; o manifesto exige Vulkan |
| Direct3D 12 (`d3d12`) | sim — `d3d12.dll` + `d3dcompiler_47.dll` | — | — |
| Texturas | BC1/BC3 | BC1/BC3 | **ASTC 4×4 sempre**, em qualquer GPU (mesmo nas que também têm BC, como a Xclipse 920); RGBA8 só se o aparelho não tiver ASTC no Vulkan |

- Saíram: `gfx/backend_gl.cpp`; a criação de contexto WGL (`win_platform.cpp`), GLX/EGL (`platform_x11.cpp`) e EGL
  (`platform_android.cpp`); o `GLDebug` do `.ini`; os visualizadores `F3VBViewer`, `F3VBMapViewer` e o protótipo `F3VBMobileLinux`
  (o MAP BROWSER / OBJECT BROWSER do jogo fazem o papel deles).
- `Renderer=gl46` ou `gles32` num `.ini` antigo vira `vulkan`, e o log avisa.
- Ficam o `gfx/gl1_front.cpp` (a frente no estilo GL1 que só grava o quadro: não é OpenGL) e o `shaders_glsl.h` (fonte do SPIR-V).
- Conferido: o `F3VB.exe` não importa `opengl32.dll`; o `F3VB` do Linux só carrega `libX11` e `libvulkan`; o `libf3vb.so` do Android
  liga sem nenhum símbolo GL/EGL.
- Teste do caminho do Android no PC: `F3VB_TEST_ASTC=1` (a regra do Android) no **SwiftShader** (Vulkan por software, que tem ASTC;
  o lavapipe não tem). O SwiftShader só tem superfície XCB, por isso a superfície XCB entrou.

## v23.1: o renderizador com backends (histórico: o OpenGL saiu no v23.6, veja acima) (substitui o desenho acima a partir do v23.1)
O jogo continua chamando OpenGL 1.x, mas essas chamadas não vão mais direto ao driver: `viewer/src/gfx/include/GL/gl.h` as desvia para
`gfx/gl1_front.cpp`, que grava o quadro (vértices de 44 bytes, uniforms std140, a chave do pipeline) e entrega a um backend.

```
            game_main.cpp / map_render / actor_gl / gui_gl / vfx_gl / video_player   (chamadas OpenGL 1.x, como antes)
                                         |
                              gfx/gl1_front.cpp (grava o quadro)
                 +-----------------+-----+-----------+------------------+
                 |                 |                 |                  |
          backend_gl.cpp    backend_gl.cpp     backend_vk.cpp     backend_d3d12.cpp
          OpenGL 4.6 core   OpenGL ES 3.2      Vulkan 1.x         Direct3D 12
          (cai ate 3.3)     (EGL)              (SPIR-V proprio)   (HLSL compilado na hora)
```

| API | Windows | Linux | Android |
|---|---|---|---|
| OpenGL 4.6 (`gl46`) | sim (padrão) — WGL `CreateContextAttribs` | sim (padrão) — GLX `CreateContextAttribs`, tenta 4.6 → 3.3 | — |
| OpenGL ES 3.2 (`gles32`) | — | sim — EGL | sim (padrão) |
| Vulkan (`vulkan`) | sim — `vulkan-1.dll` | sim — `libvulkan.so.1` | sim — `libvulkan.so` |
| Direct3D 12 (`d3d12`) | sim — `d3d12.dll` + `d3dcompiler_47.dll` | — | — |
| Metal | depois (macOS/iOS não estão no projeto ainda) | — | — |

- Tudo carregado na hora (`LoadLibrary`/`dlopen`): o executável abre mesmo sem a API; se a escolhida falhar, volta para a padrão e
  escreve o motivo no log. `Renderer=` no `F3VB.ini` ou na tela de pré-configuração; no AppImage, `--gl`, `--gles`, `--vulkan` forçam só
  naquela vez (`F3VB_RENDERER`).
- **Linux: um binário só** (`F3VB`): o `F3VB_GLES` do v23 acabou.
- Luz em tempo real e sombras (mapa de sombra) nos 4 backends; o HUD do canto superior direito mostra a API e a GPU em uso.
- Controle (gamepad) nas 3 plataformas: `docs/CONTROLE.md`. Android: também teclado físico e mouse.

## v23: som, vídeo e pré-configuração em cada sistema
| | Windows | Linux (GLX e ES) | Android |
|---|---|---|---|
| **Saída de som** | `waveOut` (winmm) | ALSA (`libasound.so.2`); se não abrir, **PulseAudio** (`libpulse-simple.so.0`, também atende no PipeWire). As duas por `dlopen`: sem nenhuma, o jogo roda sem som. | AAudio (`libaaudio.so`, Android 8+). **v23:** para o som quando o app vai para o fundo e religa na volta; se o fluxo cair (fone ligado/desligado, Bluetooth), reabre sozinho. |
| **Mixer** | o mesmo nos três (`audio_mix.cpp`): 44100 Hz estéreo, vozes com tom, pan, laço, atraso e rampa de volume | igual | igual |
| **Som do mundo** | o mesmo nos três (`sound_scape.cpp`): presets `.psf`, grupos `.gsf`, ducking do `.gls`, música pelo `.pce` | igual | igual |
| **Vídeos de abertura** | `F3VBVideo32.exe` + `binkw32.dll` da demo (o som sai pelo próprio Bink). Sem o ajudante, ou com `VideoNative=1` na tela de pré-configuração: o `.f3v`. | Na **primeira vez**, os `.mve` (Bink 1) viram `.f3v` em `cache_videos/` (~1 s por vídeo, com barra de progresso); depois toca o `.f3v` com o som pelo mixer. | Igual ao Linux (pasta de dados do app). |
| **Pré-configuração** | tela antes do menu (pasta, idioma, vídeos, tela, janela, MSAA, VSync, anisotrópico, efeitos, som, mods). Mudou MSAA/tamanho: reinicia sozinho. | Igual, e a **API** (OpenGL GLX ou OpenGL ES 3): troca de binário (`F3VB` ↔ `F3VB_GLES`) sozinho. | Igual (sem tela cheia/tamanho/API, que são do aparelho); o que precisa de janela nova vale na próxima abertura. |
| **Gravar o som num .wav** | — | `F3VB_AUDIO_WAV=arquivo.wav` (no ritmo do relógio, até 10 min): para ouvir/analisar o som sem placa | — |


## Como a separação funciona
- `src/posix/windows.h` (só no Linux/Android): o pedaço pequeno do Win32 que o jogo usa **fora** da janela — tipos (`HWND`, `WPARAM`...),
  as mensagens `WM_*` e as teclas `VK_*` com os mesmos números, `GetTickCount`, `GetLocalTime`, `QueryPerformanceCounter`,
  `GetKeyState`, conversão cp1252/UTF-8, `_wfopen`, `CreateDirectoryW`, `MessageBoxW` (vai para o terminal/log).
- A camada do sistema cria a janela e o contexto OpenGL e **entrega os eventos ao mesmo `wnd_proc` do Windows** como mensagens:
  teclado → `WM_KEYDOWN`/`WM_CHAR`, mouse → `WM_MOUSEMOVE`/botões/`WM_MOUSEWHEEL`, redimensionar → `WM_SIZE`, fechar → `WM_DESTROY`.
  Assim nenhuma regra do jogo precisou ser duplicada.
- `main()` de `game_main.cpp` tem `#ifdef _WIN32` só onde o sistema importa (classe de janela/WGL/laço `PeekMessage` no Windows;
  `f3v_posix::create_window`/`pump_events` no resto). Travamentos: `SetUnhandledExceptionFilter` + minidump no Windows, sinais + pilha
  (`backtrace`) no Linux; os dois gravam `logs/crash_<data>.txt`.
- **OpenGL ES** (`viewer/src/gles/`): o jogo desenha com OpenGL 1.x (glBegin, matrizes, `glTexEnv`, neblina, teste de alfa, `glTexGen`).
  O `gles/GL/gl.h` troca essas chamadas por funções `f1_*` (`gl1_on_gles.cpp`) que guardam o estado e desenham com um shader:
  2 unidades de textura (MODULATE / REPLACE / COMBINE com escala ×1/×2 = lightmap), cor do vértice, teste de alfa, neblina linear,
  geração de coordenadas OBJECT_LINEAR (névoa de guerra), pilha MODELVIEW/PROJECTION, `glPushAttrib`, quads → triângulos,
  `GL_ALPHA`/`GL_BGRA` → RGBA, `glReadPixels` em RGB/BGR. Os vértices e índices dos blocos do mapa vão para buffers fixos da placa
  uma vez (`f1_static_array`); personagens e interface sobem num buffer de fluxo a cada desenho.
  **Limite conhecido:** o aramado (Ctrl+W) não existe no ES.

## Compilar e rodar
### Windows
Como sempre: `viewer\build.bat` (ou CMake).
- **v22.4: log do build.** Tudo que o CMake e o compilador escrevem vai para `viewer\logs\build_<data>_<hora>.txt`.
- Se falhar, as últimas 60 linhas aparecem na janela e o arquivo fica salvo para enviar.

### Linux (jogo completo, GLX)
```sh
sudo apt install build-essential cmake libx11-dev libgl-dev     # libEGL/libGLES so para o F3VB_GLES
cmake -S viewer -B _b -DCMAKE_BUILD_TYPE=Release && cmake --build _b -j
./_b/F3VB --demo /caminho/da/demo            # ou F3VB_DEMO_DIR=/caminho ./F3VB ; a pasta fica gravada no F3VB.ini
```
- Fontes: o jogo procura `fonts/` ao lado do executável, depois as do sistema (`ttf-mscorefonts`; senão Liberation/DejaVu, com métrica igual).
- Som: ALSA (`libasound.so.2`), carregada só ao rodar. `F3VB_NOSOUND=1` desliga.
- Vídeos de abertura: o decodificador é a `binkw32.dll` (32 bits) da demo; com o **wine** instalado, o `F3VBVideo32.exe` roda por ele.
  Sem wine, os logos são pulados (o log avisa).
- AppImage: `F3VB_Engine-v22.4-x86_64.AppImage` (o mesmo binário; `F3VB_HOME` aponta para a pasta gravável).

### Linux (OpenGL ES 3, o caminho do Android)
`./_b/F3VB_GLES --demo /caminho/da/demo` (precisa de libEGL e libGLESv2). Serve para conferir no PC o que o Android desenha.

### Android (v22.4: build com log, NDK achado sozinho, gradlew)
Feito para o Android Studio **Narwhal 2025.1.1** com:
- **NDK 27.3.13750724**: qualquer NDK de r25 em diante serve; o r27 tirou o `ALooper_pollAll`, e o v22.4 já usa o `ALooper_pollOnce`.
- **CMake 3.22.1** do SDK.

**Jeito 1: só a `.so`, com o NDK direto.**
```bat
android\build_so.bat              rem arm64-v8a e x86_64
android\build_so.bat arm64-v8a    rem só uma
```
- Não precisa configurar nada:
  - o NDK vem de `ANDROID_NDK_HOME` ou de `%LOCALAPPDATA%\Android\Sdk\ndk\` (prefere 27.3.13750724, senão o mais novo);
  - o CMake e o ninja vêm de `Sdk\cmake\3.22.1\bin`.
- **O log inteiro vai para `android\logs\build_so_<data>_<hora>.txt`.** Ele traz:
  - versões do NDK, do CMake e do ninja;
  - todos os comandos;
  - todos os erros do compilador (`-k 0`: ele continua e lista todos os erros, não só o primeiro).
- Se falhar, as últimas 60 linhas aparecem na janela.
- A `.so` sai em `app\src\main\jniLibs\<abi>\libf3vb.so`.
- `build_so.sh` faz o mesmo no Linux/macOS.

**Jeito 2: o APK.**
```bat
android\build_apk.bat             rem o Gradle compila a .so e monta o APK
android\build_apk.bat pronto      rem usa as .so do build_so.bat
```
- O log vai para `android\logs\build_apk_<data>_<hora>.txt`.
- O projeto agora tem o **gradlew** (Gradle 8.11.1, plugin do Android 8.7.3, `ndkVersion 27.3.13750724`). Outro NDK: `gradlew ... -PndkVer=26.3.11579264`.
- O Java usado é o do Android Studio (`jbr`) se não houver `JAVA_HOME`.
- Na primeira vez o Gradle baixa a si mesmo e o plugin.
- Abrir a pasta `android` no Android Studio também funciona. Os logs do CMake do Gradle ficam em `app\.cxx\...`.

**No aparelho (v22.4.1):**
- Na primeira vez abre o **seletor de pasta**.
- Toque em **ALLOW FILE ACCESS** e ligue "Permitir acesso para gerenciar todos os arquivos" para o F3VB Engine. Depois volte ao jogo.
- Ache a pasta da demo (ela aparece como **[DEMO]**), entre nela e toque em **USE THIS FOLDER**.
- A pasta fica gravada no `F3VB.ini`.
- Sem dar o acesso, copie a demo para a pasta do app (botão **APP FOLDER**, subpasta `demo`).
- No Linux o mesmo seletor aparece quando não há `--demo` nem pasta gravada.

- A demo vai em `Android/data/com.f3vb.engine/files/demo/` (ou `Download/F3VB/demo/`).
- `F3VB.ini`, saves e logs ficam em `Download/F3VB/`.
- **v22.4:** cada linha do log do jogo também vai para o **logcat** (`adb logcat -s F3VB`).
- Sem a demo, o jogo grava `Download/F3VB/LEIA_ERRO.txt` dizendo onde copiar.

**Controles de toque:**
- **Tocar** = clicar (andar, falar, usar, atacar, botões).
- **Arrastar** com 1 dedo = arrastar itens e sliders.
- **Segurar 0,5 s** parado e arrastar = mover o chão (botão direito).
- **2 dedos** = girar a câmera (botão do meio). No navegador de mapas, andar pelo mapa.
- **Pinça** = zoom.
- **Voltar** = Esc.
- Teclado físico ou bluetooth = as teclas do PC.

**v22.4: botões na tela** (canto de cima à direita; `TouchControls=1`, padrão no Android):
- no mapa: **MENU** (Esc), **ATTACK** (modo de ataque: toque no inimigo), **CAMERA** (volta à vista isométrica), **ROTATE** (gira 45°);
- no navegador de objetos: **BACK**, **CATEGORY** (Tab), **SPIN** (girar o modelo) e **KEYBOARD** (teclado do Android para o filtro);
- no navegador de mapas: **BACK**, **PLAY** (jogar o mapa), **OBJECTS** e **KEYBOARD**;
- nas listas do navegador, arrastar o dedo **rola** e tocar sem arrastar **escolhe** a linha;
- na criação de personagem: **KEYBOARD** para o nome.

No PC, `TouchControls=1` no `F3VB.ini` liga os mesmos botões para testar com o mouse. Foi assim que foram conferidos aqui, no `F3VB_GLES`.

Esta máquina não tem NDK, e o download dele é bloqueado. O código Android foi conferido assim:
- todos os 44 fontes compilados com o clang + libc++ e cabeçalhos de teste;
- `--no-undefined` no link.

O primeiro APK de verdade é o seu.

## O que cada sistema tem
| | Windows | Linux (GLX) | Linux (ES 3) | Android |
|---|---|---|---|---|
| Jogo inteiro (menu, criação, mapas, scripts, combate, inventário, containers, saves, navegadores) | sim | sim | sim | sim (mesmo código) |
| Efeitos `.veg`, telhados, névoa de guerra, sombras, lightmaps | sim | sim | sim | sim |
| Som | waveOut | ALSA | ALSA | AAudio (Android 8+) |
| Vídeos de abertura | sim | com wine | com wine | não (pulados) |
| Aramado (Ctrl+W) | sim | sim | não | não |
| Seletor de pasta | janela do Windows | terminal / `--demo` | terminal / `--demo` | pasta fixa |
