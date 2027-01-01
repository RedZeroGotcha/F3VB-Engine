> **v22.3:** o Linux e o Android rodam agora o **jogo completo** (o mesmo `game_main.cpp` do Windows). O guia atual é `docs/PLATAFORMAS.md`;
> este arquivo descreve o visualizador `mobile/` do v22, que continua no projeto como teste de OpenGL ES.

# F3VB Engine mobile: Android (teste) e Linux, OpenGL ES 3.2 (v22)

Uma versão simples, de teste, que roda no **Android** e no **Linux** com o mesmo código: `mobile/f3vb_mobile.cpp`.
- **OpenGL ES 3.2** (GLSL ES 3.20).
- **Sem SDL, sem GLEW, sem nada de fora:** só EGL, GLES, X11 e o NDK, que são do sistema.
- Lê a **demo original** direto (o mesmo `Vfs` do jogo: `resource.rht` + `data/*.grp`).
- Mostra os mapas em 3D com as texturas e os lightmaps da demo, desenhados como no `F3VB.exe`:
  - textura × cor do vértice (×2 nos materiais `_2X`) × lightmap ×2;
  - opacos, depois transparentes;
  - recorte nos `IMAGE_ALPHA`.
- **Controles na tela:**
  - direcional (canto inferior esquerdo): move a câmera pelo mapa;
  - arrastar o dedo no resto da tela: gira e inclina;
  - botões à direita: **+** e **−** (zoom), **<** e **>** (girar), **[−]** (próximo mapa da demo).

![F3VB mobile no Linux, GLES 3.2](img/v22_mobile_gles32_linux.png)

*(print real da sandbox: Junktown pelo GLES 3.2 do Mesa, com o direcional empurrado para a direita durante o teste)*

Ainda **não** tem: personagens, interface do jogo, som, combate. É um teste do caminho gráfico (GLES 3.2), do toque e da leitura da demo
num celular, para crescer depois.

## Android
1. Instale o **Android Studio** com o **NDK 26** e o **CMake 3.22** (SDK Manager → SDK Tools).
2. *File → Open* → a pasta `android/` do kit. Ela é um app só de código nativo (`NativeActivity`, sem Java/Kotlin).
3. *Build → Build APK(s)*. Ou, no terminal: `gradlew assembleDebug`, se você gerar o wrapper com `gradle wrapper`.
4. No celular (Android 7.0+, com GLES 3.2), copie a pasta da demo **inteira** (`resource.rht`, `data\`, `English.stf`...) para
   `Android/data/com.f3vb.engine/files/demo/`. Use o cabo USB ou o gerenciador de arquivos. **A demo não vai dentro do APK.**
5. Abra o app. O log sai no `adb logcat -s F3VB`.

**Atenção (honesto):** a sandbox não tem o NDK, então o **APK não foi compilado aqui**.
- O que foi testado é o núcleo `f3vb_mobile.cpp`: o mesmo arquivo, com o mesmo GLES 3.2, rodando no Linux pela EGL.
- O `android_main.cpp` (EGL, ciclo de vida da janela, toque multi-dedo) segue o exemplo padrão do NDK e pode precisar de um ajuste na
  primeira compilação. Se der erro, mande a mensagem.

## Logs automáticos (v22.1)
- **Android:** `Download/F3VB/logs/f3vb_log_<data>.txt`, o mesmo nome do PC. Ficam lá a placa de vídeo, a demo, os mapas abertos, o estado
  a cada 30 s e qualquer travamento (sinal SIGSEGV/SIGABRT...). No Android 10 ou mais novo não pede permissão.
- **Linux (AppImage):** `~/F3VB/logs/f3vb_log_<data>.txt`.

## Linux em AppImage (v22.1)
`F3VB_Engine-v22.1-x86_64.AppImage`. Gerado na sandbox com o `appimagetool`, que é só a ferramenta de empacotar e não vai junto.
Usa X11, EGL e GLES 3.2 **do sistema** (nada embutido de fora).
```bash
chmod +x F3VB_Engine-v22.1-x86_64.AppImage
./F3VB_Engine-v22.1-x86_64.AppImage "/caminho/da/demo"     # ou F3VB_DEMO=... ou ~/F3VB/demo
./F3VB_Engine-v22.1-x86_64.AppImage --check "/caminho/da/demo"   # conferência completa (F3VBCheck --tudo)
```
Testado na sandbox: o `--check` deu OK e a janela GLES 3.2 abriu no Junktown. O jogo completo ainda é só no Windows; a AppImage traz o
F3VB mobile (mapas em 3D, controles) e a conferência.

## Linux (compilar)
```bash
sudo apt install build-essential cmake libx11-dev libegl-dev libgles-dev
cmake -S viewer -B build/_cmake -DF3VB_OUT=$PWD/build && cmake --build build/_cmake -j
./build/F3VBMobileLinux --demo "/caminho/da/demo"
```
Teste automático (roda N quadros, salva um print e sai):
`./build/F3VBMobileLinux --demo DEMO --quadros 90 --print saida.ppm`.

No Linux também compilam:
- as ferramentas e todos os testes (`build/ferramentas/`);
- o `F3VBCheck` (`--demo DEMO --tudo`, e o novo `--listar wav|amx|map|...`).

O jogo completo (`F3VB.exe`) ainda é só Windows. Ele usa Win32 + OpenGL de compatibilidade, e a parte portável já está separada.

## `Renderer=` no `F3VB.ini`
- `gl46` (padrão): o `F3VB.exe` do Windows usa o contexto OpenGL do driver.
- `gles32`: é o caminho do F3VB mobile (Android e `F3VBMobileLinux`). No `F3VB.exe` do Windows o pedido é registrado no log e ele continua em
  `gl46`. Para ter GLES no Windows seria preciso o ANGLE ou a EGL do driver, que são bibliotecas de fora.


## v22.2: a `.so` da engine pelo NDK e `jniLibs`
- `android/build_so.bat` (Windows) ou `android/build_so.sh` (Linux/macOS), com `ANDROID_NDK_HOME` apontando para o NDK r26+,
  compilam a `libf3vb.so` (arm64-v8a e x86_64) com o CMake do NDK e copiam para `android/app/src/main/jniLibs/<abi>/`.
- `gradlew assembleDebug -PprebuiltSo` monta o APK **com essas `.so`** (sem o Gradle compilar C++). Sem `-PprebuiltSo` o Gradle
  compila sozinho pelo `externalNativeBuild`, como antes. Nos dois casos o `NativeActivity` abre a `libf3vb.so`
  (`android.app.lib_name = f3vb`).
- **Não testado na sandbox:** o NDK não pode ser baixado aqui (o servidor do Google recusa). O mesmo código móvel é compilado e
  testado no Linux (`F3VBMobileLinux`, EGL + X11).

## O que o Android e o Linux têm (honesto)
O `F3VB.exe` (o jogo completo: menu, criação, diálogos, inventário, scripts, combate, Save/Load) é Win32 + OpenGL de
compatibilidade. O Android e o AppImage rodam o **núcleo portátil** (leitor da demo, mapas, texturas) com o renderizador GLES 3.2
e os controles na tela: abrem e andam nos mapas, mas **ainda não são o jogo inteiro**. Para ficarem iguais ao Windows falta separar
o jogo da janela do Windows (uma camada de plataforma: janela, teclado/mouse/toque, arquivos, som) e trocar o desenho de modo imediato
(`glBegin`) por buffers (GLES). Esse é o trabalho grande do v23 (`docs/PLANO_V23.md`).
