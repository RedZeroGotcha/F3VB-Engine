# Licenças, direitos autorais e o que usamos de terceiros

> Registro vivo. **Toda vez que o projeto passar a usar algo de terceiros (código, biblioteca, ferramenta, fonte, imagem, som),
> anote aqui ANTES de commitar.** Isto não é parecer jurídico: é o controle para ninguém ser pego de surpresa.

## 1. Conteúdo do jogo (o que NUNCA entra no projeto)
| O quê | Dono | Regra no F3VB |
|---|---|---|
| Arquivos da demo técnica do Van Buren (`.grp`, `.rht`, `F3.exe`, modelos, texturas, animações, scripts, sons, vídeos) | Detentores dos direitos do jogo (a marca Fallout e o conteúdo são de propriedade da Bethesda Softworks; a Black Isle/Interplay criou a demo) | **Não vão para o repositório, para o `.zip` do projeto, nem para releases.** Cada pessoa extrai a PRÓPRIA cópia para `original_assets/` (ver `docs/ORIGINAL_ASSETS.md`) |
| Arquivos convertidos a partir deles (`.f3m`, `.glb`, `.png`) | Os mesmos (são obras derivadas) | Ficam em `original_assets/CONVERTED/`, também fora do projeto |
| Logs do visualizador (`logs/f3viewer_log_*.txt`) | Nosso, mas listam nomes de arquivos do jogo | Fora do git (`.gitignore`); pode enviar para análise, não publicar em massa |
| Logos, ícones, fontes, sons e imagens do jogo | Idem | Nunca usar na interface, no README nem no site do projeto. O visualizador pede a fonte "Consolas" ao Windows (instalada no sistema, não incluída no projeto) só para o HUD |
| Nome "Fallout" | Bethesda | Usamos "F3VB" e "Van Buren" só para **descrever** a que se refere; não sugerir produto oficial ou afiliação |

**Trava automática:** `py -3 scripts\verificar_sem_assets.py` varre o projeto e falha se achar extensão de dado do jogo, qualquer coisa
em `original_assets/` ou `private/`, ou arquivo grande. `py -3 scripts\empacotar.py v16` roda essa trava antes de gerar o `.zip`.
`original_assets/` também tem um `.gitignore` com `*` dentro dela. Os testes (`test_v12.py`) cobrem a trava.

**Cuidado ao compartilhar a sua cópia extraída** (por exemplo numa pasta do Google Drive): link aberto a "qualquer pessoa" equivale a distribuir
conteúdo protegido. Prefira acesso só para pessoas específicas e remova o compartilhamento quando terminar de usar. Isso vale para qualquer
nuvem, repositório ou chat que guarde esses arquivos.

Status legal da própria demo (material proprietário e vazado): o uso aqui é para estudo, interoperabilidade e preservação, **sem distribuir
nada do jogo**. Quem usa o projeto deve ter obtido a cópia de forma que as leis do seu país permitam. Não é parecer jurídico.

## 2. Código e ferramentas de terceiros que o projeto usa
| Item | Licença | Como entra | Onde está | Observação |
|---|---|---|---|---|
| **blendergranny** (parser de GR2 em Python puro), de Rasetsuu/"ciupix and contributors" | MIT | **Copiado (vendorizado)**: só `io_scene_gr2/gr2/` | `third_party/blendergranny/` (com `LICENSE` e `UPSTREAM.md`) | Manter o aviso de copyright e a licença. Nunca copiar `research_native.py`, as sondas contra `granny2.dll` nem o addon do Blender |
| **Logo do F3VB Engine** (v21) | Do autor do projeto | Arte enviada pelo autor para ser a logo do projeto e o ícone do `.exe` | `docs/img/f3vb_engine_logo.png`, `viewer/res/f3vb.ico` | Não é arquivo da demo; o ícone é a mesma imagem em vários tamanhos |
| **blendergranny, porte C++** (v20) | MIT | **Obra derivada**: `viewer/src/gr2.cpp` traduz para C++ o descompressor Oodle0, as correções de ponteiro, os tipos, o esqueleto e as curvas do código acima | `viewer/src/gr2.h`, `viewer/src/gr2.cpp` (o cabeçalho cita a origem) | O aviso MIT vai junto com o código-fonte (`third_party/blendergranny/LICENSE`); quem distribuir **o executável** deve incluir também esse aviso (ex.: na pasta, ao lado do `.exe`) |
| **binkw32.dll** (RAD Game Tools), a da **demo do jogador** | Proprietária | **Não vem com o projeto.** Opcional: o `F3VBVideo32.exe` carrega a DLL **da pasta da demo** com `LoadLibrary`, em tempo de execução | só na demo de quem joga | Nunca copiar a DLL para o kit nem para o pacote. **Desde o v23** os vídeos também tocam sem ela, pelo decodificador Bink portado do FFmpeg (LGPL, código dentro do projeto em `viewer/src/bink/`; ver seção v23) |
| **Pawn / Small 4.1** (CompuPhase) | Apache-2.0 com cláusula de exceção | **Só referência de semântica**; nenhum código copiado | `NOTICE-PAWN.md` | A VM de `src/amx/` é código próprio. Pawn é marca da CompuPhase |
| **OpenJE/patterns** (padrões do ImHex), `vb-pat.md`, `vb-table.md` | **Sem LICENSE** (todos os direitos reservados por padrão) | **Só leitura**: fatos (nomes de campos, tamanhos) reescritos com palavras próprias | `docs/SOURCES.md`, `docs/specs/` | **Não copiar texto nem código.** `vb-table.md` cita lógica de origem não declarada (possível GPL-3.0): confirmar a origem antes de qualquer reaproveitamento |
| Repos `openje`, `openvb`, `openje-re` | Sem LICENSE | Só leitura | `docs/DECISAO_ABORDAGEM.md` | Pseudocódigo decompilado serve para entender, nunca para colar |
| **VanBurenTools** | GPL-3.0 | **Não usado** | | Só poderia entrar se o F3VB inteiro fosse GPL |
| Windows SDK (Win32, `opengl32`, `user32`, `gdi32`, `comdlg32`, `shell32`), runtime do MSVC | Licença da Microsoft para o SDK/compilador | Usados para compilar; o runtime vai **estático (`/MT`)**, sem redistribuir DLLs | `viewer/CMakeLists.txt` | Não redistribuímos headers nem libs do SDK |
| Python 3, tkinter, CMake, Ninja, g++/MSVC, Ghidra, ImHex | Licenças próprias de cada ferramenta | Só como **ferramentas** de desenvolvimento; nenhum código delas no projeto | `tools/ghidra/`, `tools/imhex/` | O script do Ghidra e o README do ImHex são escritos para o projeto; as exportações do Ghidra ficam em `private/`. Se algum dia entrar um padrão do ImHex que não seja nosso, conferir a licença dele antes |
| **open-vanburen** 0.1.0 (sulkytroll e "Open Van Buren contributors") (v22) | **MIT** | Fatos dos documentos (formato `.col`, 44/47, opcodes AMX, natives, luzes, névoa...) e, **no v22.2, código ADAPTADO** de `src/game/world.cpp` (tabela de natives do mundo dos scripts, regras de percepção/ações/portas/relógio, fluxo das perícias) e de `src/assets/map.cpp` (layout do `EEOV`), reescrito em `viewer/src/world_rt.*` e `map_build.cpp` com os créditos no topo dos arquivos. Nada de SDL2/GLEW/FreeType/OpenAL | `third_party/open-vanburen/` (`LICENSE` e `UPSTREAM.md`), `docs/OPEN_VANBUREN.md` | Manter o aviso MIT. Crédito no README e no CHANGELOG |
| **Ragdoll do RPGGL** (v22) | Do autor do F3VB (RPGGL, "zero licença") | **Portado**: `engine_test/rpggl/src/ragdoll.*` → `viewer/src/ragdoll.*` (namespace `f3v::rd`, chão por função) | `viewer/src/ragdoll.*`, `viewer/src/actor_ragdoll.*` | Código do próprio autor |
| X11 / Android NDK (`android_native_app_glue`) (v22; o EGL e o OpenGL ES saíram no v23.6) | Bibliotecas do sistema (X.Org MIT, Apache-2.0 do AOSP) | Só **chamadas** às bibliotecas do sistema; nada copiado. O `android_native_app_glue.c` vem do NDK instalado no PC na hora de compilar | `mobile/`, `android/` | Nenhum binário de terceiros vai no projeto |
| Formatos públicos: TGA, BMP, glTF 2.0, PNG/zlib | Especificações abertas | Implementação própria | `tools/py/f3vb/` | glTF/PNG: só escrevemos o formato; sem biblioteca externa |

**Granny (RAD Game Tools):** nunca usamos `granny2.dll`, o SDK ou código vazado. O GR2 é lido pelo parser MIT acima (Python) e pelo porte C++ dele (v20), e os testes de
fumaça com dados reais foram feitos só nas cópias dos jogadores.

## 3. Código próprio
Todo o resto (`tools/py/f3vb/`, `viewer/`, `src/`, `tests_cpp/`, `scripts/`, `docs/`) é escrito para este projeto. **Licença do projeto: a definir pelo autor**
(até lá, tratar como "todos os direitos reservados"). Se for publicar, escolha a licença olhando a tabela acima: nada do que está vendorizado
obriga o projeto a ser GPL; o blendergranny (MIT) exige manter o aviso dele.

## 4. Checklist antes de adicionar QUALQUER coisa de terceiros
1. Qual é a licença? Está no repositório de origem (arquivo `LICENSE`)? **Sem licença = não copiar** (só ler e reescrever).
2. A licença permite o nosso uso (inclusive modificar e redistribuir)? GPL/AGPL contaminam o projeto inteiro: evitar.
3. Copiar com `LICENSE`/`NOTICE` junto, num `third_party/<nome>/` com `UPSTREAM.md` (origem, data, commit, o que foi copiado e o que foi omitido de propósito).
4. Anotar a linha na tabela da seção 2 **no mesmo commit**.
5. O pacote contém dados do jogo? Rodar `scripts\verificar_sem_assets.py`.

## 5. A "segunda engine" de teste do v13 (física + OpenGL, trazida pelo autor)
> **Pendência do autor:** adicionar um `LICENSE` a `engine_test/rpggl/` (e decidir a licença do F3VB). Sem isso, vale "todos os direitos reservados". Código gerado com apoio de IA: a proteção por direito autoral varia por país (não é parecer jurídico).
Antes de misturar qualquer código dela no F3VB, preencher esta tabela com: nome, autor, **licença**, de onde veio, o que será reaproveitado
(código? só ideias?), e se há bibliotecas dentro dela (física, matemática, janela, imagem, áudio) com licenças próprias.
Se for código do próprio autor, registrar isso aqui também. Se tiver partes de terceiros sem licença clara, **ficam de fora** ou são reescritas.

| Engine/biblioteca | Autor | Licença | Origem | O que usamos | Registrado em |
|---|---|---|---|---|---|
| **RPGGL v0.2** (mini-RPG em C++/OpenGL 1.x) | O autor do F3VB, com apoio de IA | **Nenhuma declarada** (o autor confirmou: "zero licença"); sem terceiros dentro (varredura automática em `test_engine_test.py`) | `RPGGL_v0_2_src.zip` enviado pelo autor (2026-10-13) | Código inteiro como referência em `engine_test/rpggl/` (inalterado). Plano de reaproveitamento em `docs/RPGGL_ANALISE.md` | `engine_test/README.md`, `docs/RPGGL_ANALISE.md` |

## v16: nada novo de terceiros
O v16 (lotes de índices do `.8tre`, `.f3map` v2, modos de cor, `tre-check`) é **código próprio** baseado só em observação dos arquivos do autor (`docs/SOURCES.md`). Nenhuma biblioteca, código, fonte ou imagem de terceiros entrou. O OpenJE/OpenVB continua como "só leitura de fatos" (e nesta etapa não ajudou: nada sobre o formato do 8TRE). O `.f3map` v2 contém nomes de materiais e texturas do jogo: é derivado do conteúdo do jogo e fica em `original_assets/CONVERTED/maps`, fora do projeto.

## v17: nada novo de terceiros
A VM e a camada de natives já existiam (referência de semântica: Pawn, Apache-2.0, `NOTICE-PAWN.md`). O leitor de `.stf` segue o layout do `stf.pat` do OpenJE/patterns (só o *fato* do formato; nenhum código copiado) e **não foi verificado em arquivo real**. Os `.amx` e o `.stf` do jogo ficam em `original_assets` (fora do projeto); os testes usam scripts sintéticos montados em código.

## v18: nada novo de terceiros
Texturas (`.f3tex`), UVs no `.f3map`, correção da VM e `ui-info` são **código próprio**, baseado em observação dos arquivos do autor. As texturas/imagens da UI convertidas ficam em `original_assets/CONVERTED` (fora do projeto e do repositório). Nenhuma biblioteca de imagem de terceiros foi adicionada (decodificadores TGA/BMP já eram próprios).

## v22: open-vanburen (MIT) como referência e ragdoll do RPGGL
- **open-vanburen** (https://github.com/sulkytroll/open-vanburen, MIT, "Open Van Buren contributors"): usamos só os fatos dos documentos
  dele, reescritos em código próprio. O aviso MIT está em `third_party/open-vanburen/LICENSE`. Detalhes em `third_party/open-vanburen/UPSTREAM.md`.
- **Ragdoll do RPGGL:** código do próprio autor, portado para o F3VB.
- **Android/Linux:** só as bibliotecas do sistema (Vulkan, X11, NDK). Sem SDL, sem GLEW.
- `lang/pt-BR.txt`: tradução nossa dos textos da interface (os ids são do `English.stf`; o texto em inglês da demo não vai no arquivo).

## v22.3: open-vanburen (MIT) nos efeitos e nos telhados
- `viewer/src/vfx.cpp`: o leitor do formato VEG V1.1 (`parse_veg`) foi **adaptado** de `src/assets/vfx.cpp` do open-vanburen 0.1.0
  (licença MIT, © os autores do open-vanburen; a licença está em `third_party/open-vanburen/`). As regras da simulação (unidade ×10,
  `Size` = largura inteira, ondas, ordem de desenho) seguem `tools/common/vfxrt.h` e `docs/VFX_FORMAT_FINDINGS.md` dele. Código reescrito
  para o F3VB (sem as dependências dele: SDL, GLEW...). Nenhum dado do jogo entra no pacote: os `.veg` são lidos da demo de cada pessoa.
- Telhados que somem: a ideia (gatilho de prédio + altura de corte) é a do open-vanburen; o código é do F3VB (`map_split_roofs`).
- Linux/Android: nada de terceiros. ALSA/AAudio/X11/Vulkan são bibliotecas do sistema, carregadas pelo próprio sistema.


## v22.4: Gradle Wrapper (Apache-2.0)
- `android/gradlew`, `android/gradlew.bat` e `android/gradle/wrapper/gradle-wrapper.jar` + `.properties` são o **Gradle Wrapper**
  (© Gradle Inc., licença Apache-2.0), gerados pelo próprio Gradle 8.14.3 (`gradle wrapper --gradle-version 8.11.1`). É o arquivo padrão
  que todo projeto Android leva; ele só baixa o Gradle 8.11.1 de `services.gradle.org` na primeira vez. Nada dele vai para o jogo.
- Nenhum outro código de terceiros. Os números novos (peso `GENT [5]`, munição `GIAM`, pente `GIWP [6]/[7]`) foram medidos nos arquivos
  da própria demo e conferidos nos prints do original.

## v23: decodificador Bink portado do FFmpeg (LGPL 2.1 ou posterior)
- `viewer/src/bink/bink_decoder.*` e `bink_data.h` são um **porte** de `libavformat/bink.c`, `libavcodec/bink.c`, `binkdsp.c`, `binkdata.h`
  e `binkaudio.c` do **FFmpeg n6.1.1** (© Peter Ross, Daniel Verkamp, Konstantin Shishkov), licença **GNU LGPL 2.1 ou posterior**.
  - Texto da licença: `third_party/ffmpeg-bink/COPYING.LGPLv2.1`. De onde veio cada parte e o que mudou: `third_party/ffmpeg-bink/UPSTREAM.md`.
  - O código-fonte do porte vai junto do pacote. O resto do F3VB não fica sob a LGPL: o decodificador é um módulo separado, com uma
    interface pequena (`bink_decoder.h`), que pode ser trocado ou recompilado à parte (o que a LGPL pede).
  - Serve só para os vídeos da demo de cada pessoa (Linux/Android, ou Windows sem o ajudante). Nenhum vídeo vai no pacote: o `.f3v` é
    gerado na máquina de quem joga, a partir dos `.mve` da demo dele.
- O resto do v23 é código próprio: leitor dos `.psf/.gsf/.gls/.pce/.sco` (formato texto, lido nos arquivos da demo), som do mundo,
  mixer com tom/pan, formato `.f3v`, tela de pré-configuração, mods. PulseAudio e AAudio são bibliotecas do sistema, abertas por `dlopen`.

## v23.1: cabeçalhos do Vulkan (Apache-2.0) e as APIs gráficas
- `third_party/vulkan-headers/include/` (Khronos Group, **Apache-2.0**, `third_party/vulkan-headers/LICENSE.md`): só os cabeçalhos
  `vulkan_core.h` e afins, para compilar o backend Vulkan sem o SDK. A biblioteca (`vulkan-1.dll` / `libvulkan.so.1`) é a do sistema,
  carregada na hora. A licença vai junto no AppImage (`usr/share/licenses/f3vb/VULKAN_HEADERS_LICENSE.md`).
- Direct3D 12 (`d3d12.dll`, `dxgi.dll`, `d3dcompiler_47.dll`), XInput, evdev, NVML (`nvml.dll`/`libnvidia-ml.so.1`, do driver da NVIDIA; v24, só para o HUD): só **chamadas** às bibliotecas do sistema,
  carregadas na hora; nenhum código ou binário de terceiros no projeto. Os shaders (GLSL, HLSL e o SPIR-V gerado deles) são código próprio.
- `glslangValidator` (BSD-3/Apache) só é usado na máquina de desenvolvimento por `viewer/tools/gerar_spirv.sh`; o resultado
  (`vk_spirv.h`) é gerado dos nossos shaders.

## v23.2: o que precisa para compilar — nada é baixado da Internet
Todo o código que o jogo usa está dentro do ZIP do projeto (`f3vb-starter-*.zip`). O projeto não tem FetchContent, ExternalProject,
download nem submódulo git.

**Código de terceiros dentro do ZIP, com licença e origem:**

| O quê | Onde está o código | Licença (texto completo) | Origem / mudanças |
|---|---|---|---|
| Decodificador Bink (vídeos de abertura) | `viewer/src/bink/` | LGPL 2.1+: `third_party/ffmpeg-bink/COPYING.LGPLv2.1` | `third_party/ffmpeg-bink/UPSTREAM.md` |
| Cabeçalhos do Vulkan | `third_party/vulkan-headers/include/` | Apache-2.0: `third_party/vulkan-headers/LICENSE-Apache-2.0.txt` (novo no v23.2) | `third_party/vulkan-headers/LICENSE.md` |
| Parser GR2 (animações), porte C++ | `viewer/src/gr2.*` (o Python original em `third_party/blendergranny/`) | MIT: `third_party/blendergranny/LICENSE` | `third_party/blendergranny/UPSTREAM.md` |
| Regras do mundo dos scripts adaptadas do open-vanburen | `viewer/src/world_rt.*`, `map_build.cpp` | MIT: `third_party/open-vanburen/LICENSE` | `third_party/open-vanburen/UPSTREAM.md` |

Os shaders do Vulkan já vão compilados no código (`viewer/src/gfx/vk_spirv.h`). O `tools/gerar_spirv.sh` só é preciso se você mudar
um shader.

**O que precisa estar instalado no PC (ferramentas, não bibliotecas do jogo):**
- **Windows:** o Visual Studio 2022/2026 com "Desenvolvimento para desktop com C++". Ele já traz:
  - o compilador MSVC de 64 e 32 bits (o `F3VBVideo32.exe` é de 32 bits);
  - o CMake e o Ninja;
  - o Windows SDK, que tem os cabeçalhos e as libs do Win32, OpenGL, Direct3D 12, DXGI, d3dcompiler e XInput.
  - O runtime do MSVC vai estático (`/MT`). O `F3VB.exe` não precisa de nenhuma DLL além das do próprio Windows, e o Vulkan/D3D12 é
    carregado na hora, se existir.
- **Linux:** g++ ou clang, CMake e os pacotes de desenvolvimento do X11 do sistema. O Vulkan é carregado na hora (`libvulkan.so.1`).
- **Android:** o Android Studio (SDK + NDK). Esta é a única exceção à regra de não baixar nada: o Gradle Wrapper baixa o próprio
  Gradle (`android/gradle/wrapper/gradle-wrapper.properties`) na primeira compilação, e o Android Studio baixa o SDK/NDK. São
  ferramentas de compilação; nenhum código delas entra no jogo.

**O que vai junto com os executáveis distribuídos:** a pasta `licencas/` do `f3vb-*-exe-teste.zip` (e `usr/share/licenses/f3vb/` no
AppImage) leva:
- a LGPL e a origem do Bink;
- a Apache-2.0 dos cabeçalhos do Vulkan;
- o MIT do blendergranny e o MIT do open-vanburen (novos no v23.2; antes faltavam no pacote do `.exe`).

O código-fonte de tudo, que a LGPL pede, está no `f3vb-starter-*.zip`.

## v23.3: nada novo de terceiros no código
- **Compressão de texturas** (`viewer/src/texcomp.cpp`, BC1/BC3/ASTC 4×4): código **próprio**, escrito a partir das especificações
  públicas dos formatos (BCn: especificação do Direct3D/S3TC; ASTC: especificação do Khronos). Nenhum codificador de terceiros
  (astc-encoder, bc7enc, etc.) foi copiado ou incluído.
- **`texture2ddecoder`** (pacote pip, MIT): usado **só aqui, na máquina de testes**, para conferir que as texturas codificadas
  decodificam igual num decodificador independente. **Não** vai no projeto, nem nos pacotes, nem é preciso para compilar.
- **Wine**: usado só para rodar o jogo original aqui e comparar; não entra no projeto.
- `tools/wincross/sim/windows.h`: arquivo próprio que só imita as macros `min`/`max` do SDK para pegar o erro do MSVC no teste.

## v24: Fallout Tactics
- O código em `viewer/src/ft/` é **próprio**. O FreeFT é GPL-3.0: serviu só como referência de quais recursos existem; nenhum trecho foi copiado.
- *Fallout Tactics* e os dados dele pertencem aos donos. O F3VB só **lê** a cópia da própria pessoa; não grava nela e não distribui nada dela.
- `scripts/verificar_sem_assets.py` barra também `.bos`, `.spr`, `.til`, `.mis`, `.zar`, `.ent` e `.mp3`.

## v24.1: minimp3
`viewer/third_party/minimp3/minimp3.h` (lieff/minimp3), domínio público pela **CC0 1.0**. Texto em `viewer/third_party/minimp3/LICENSE`, origem em
`ORIGEM.txt`. Usado só para tocar os `.mp3` da cópia do jogador. O BOS.exe foi rodado e medido no Wine, sem copiar código.

## Licença do próprio F3VB
O código próprio do F3VB Engine é **MIT** (arquivo `LICENSE`), confirmado pelo autor em 31/12/2026. Documentos mais antigos que dizem "ainda não escolhida" ficaram desatualizados.
