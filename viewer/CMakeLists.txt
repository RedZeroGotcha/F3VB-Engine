cmake_minimum_required(VERSION 3.15)
project(F3VBViewer CXX)
if(WIN32)
  enable_language(RC)   # v21: icone e versao do F3VB.exe (res/f3vb.rc)
endif()

# v22: pasta de saida organizada. Na raiz de build\ fica SO o F3VB.exe (+ lang\, e o F3VB.ini/logs\/saves\ que o jogo cria);
# visualizadores, conferencia, testes e o ajudante de video ficam em build\ferramentas\. O build.bat gera os arquivos do CMake
# em build\_cmake\ e passa -DF3VB_OUT=build. O "$<1:>" impede o Visual Studio de criar a subpasta Release\.
if(NOT F3VB_OUT)
  set(F3VB_OUT "${CMAKE_BINARY_DIR}")
endif()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${F3VB_OUT}/ferramentas/$<1:>")

set(CMAKE_CXX_STANDARD 20)      # v17: a VM AMX (../src/amx) usa std::span
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Mesmo estilo do Futebol3D: C++20 desde o v17 (era C++14), Win32 + OpenGL 1.x, sem bibliotecas externas, runtime estatico (/MT)
if(MSVC)
  add_compile_options(/W3 /EHsc /O2)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)   # fopen/localtime etc. sao usados de forma segura aqui
  # v23.3: NOMINMAX em TODOS os alvos: o windows.h do MSVC define as macros min/max, que quebram std::min/std::max (C2589 no test_v23_1)
  add_compile_definitions(NOMINMAX)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Nucleo portavel (leitor F3M, cena, animacao, skinning, analise e log): sem Windows nem OpenGL
# v20: + leitura DIRETA da demo original (vfs: resource.rht + .grp) e montagem de mapas em memoria (tre + map_build: .8tre, .map, .rle)
# v20 (modelos 3D direto da demo): gr2 (Granny 2, porte C++ do blendergranny, MIT), b3d, model_build (.b3d+.gr2 -> cena), proto (.CRT/.ARM/.USE...),
# actor (personagem montado: corpo + partes + arma + animacao parada)
# v21: os fontes sao UTF-8; sem /utf-8 o MSVC le como cp1252 e textos com acento saem quebrados (titulo "tÃ©cnica" no v20)
if(MSVC)
  add_compile_options(/utf-8)
endif()

add_library(f3v_core STATIC src/f3m.cpp src/scene.cpp src/analyze.cpp src/log.cpp src/f3map.cpp src/f3tex.cpp src/vfs.cpp src/tre.cpp src/map_build.cpp
            src/gr2.cpp src/b3d.cpp src/model_build.cpp src/proto.cpp src/actor.cpp src/chargen.cpp src/vb_rules.cpp src/image.cpp src/ground.cpp src/ragdoll.cpp src/actor_ragdoll.cpp src/vfx.cpp
            src/bink/bink_decoder.cpp src/video_f3v.cpp src/sound_data.cpp src/texcomp.cpp)   # v23.3: texcomp (BC1/BC3/ASTC proprios); image: TGA/BMP/DDS; v23: Bink (porte do FFmpeg, LGPL), .f3v, arquivos de som
target_include_directories(f3v_core PUBLIC src)

# v17: VM AMX (Pawn/Small classico), camada de natives, .stf e sessao de dialogo (mesmas fontes do projeto principal, em ../src)
add_library(f3v_script STATIC src/stf.cpp src/script_world.cpp src/world_rt.cpp ../src/amx/amx_vm.cpp ../src/host/game_host.cpp)
target_include_directories(f3v_script PUBLIC src)
target_link_libraries(f3v_script PUBLIC f3v_core)

# v19: interface do jogo original, parte PORTAVEL (sem Windows nem OpenGL): leitor .int, skins .ini, TGA/BMP, TrueType proprio, layout,
# recursos, backend de CPU (PNG) e as regras da criacao de personagem. Testavel no Linux com g++ (tools/py/tests e tests/test_ui.cpp).
add_library(f3v_ui STATIC src/gui_int.cpp src/skin.cpp src/ttf.cpp src/gui.cpp src/ui_assets.cpp src/ui_raster.cpp src/audio_mix.cpp)
target_include_directories(f3v_ui PUBLIC src)
target_link_libraries(f3v_ui PUBLIC f3v_script f3v_core)

# v19: desenha qualquer tela .int em PNG sem janela:  F3VBUiPreview Mainmenu [--hover NewGameBtn]  |  F3VBUiPreview --all --out pasta
add_executable(F3VBUiPreview src/uipreview_main.cpp)
target_link_libraries(F3VBUiPreview PRIVATE f3v_ui)

# v19: testes do nucleo da interface (dados sinteticos: TGA/BMP, .int, skin, fonte TrueType minima, layout, criacao de personagem)
add_executable(test_ui tests/test_ui.cpp)
target_link_libraries(test_ui PRIVATE f3v_ui)

# v20: confere a leitura direta da demo (todos os recursos; comparacao byte a byte com a copia extraida) e monta todos os mapas em C++
#   F3VBCheck --demo "<pasta da demo>" [--assets "<original_assets>"] [--maps [--f3map "<original_assets>\CONVERTED\maps"]]
add_executable(F3VBCheck src/check_main.cpp src/ft/ft_bos.cpp)   # v23.4: --ft (Fallout Tactics)
target_link_libraries(F3VBCheck PRIVATE f3v_script f3v_core)   # v21: --tudo roda os scripts e dialogos na VM
# v20: testes sinteticos da Vfs (.rht/.grp falsos), do montador de mapas e do mixer de som
# v24: Fallout Tactics em codigo proprio (sem os dados do jogo so rodam as partes sinteticas)
# v24.3: o mundo do Fallout Tactics (arquivos, regras, IA, gatilhos, rede) e a rede por IP numa biblioteca so
add_library(f3v_ft STATIC src/ft/ft_bos.cpp src/ft/ft_data.cpp src/ft/ft_world.cpp src/ft/ft_script.cpp src/ft/ft_rules.cpp src/ft/ft_perks.cpp src/ft/ft_squad.cpp src/ft/ft_ai.cpp src/ft/ft_vehicle.cpp src/ft/ft_campaign.cpp src/ft/ft_save.cpp src/ft/ft_combat.cpp src/ft/ft_effects.cpp src/ft/ft_match.cpp src/ft/ft_sync.cpp src/ft/ft_net.cpp src/net.cpp)
find_package(Threads REQUIRED)
target_link_libraries(f3v_ft PUBLIC Threads::Threads)
if(WIN32)
  target_link_libraries(f3v_ft PUBLIC ws2_32)
endif()
add_executable(test_ft tests/test_ft.cpp)
target_link_libraries(test_ft PRIVATE f3v_ft)
add_executable(test_ft_world tests/test_ft_world.cpp)
target_link_libraries(test_ft_world PRIVATE f3v_ft)
add_executable(test_engine_v241 tests/test_engine_v241.cpp src/meshlod.cpp src/texcache.cpp src/texcomp.cpp)
add_executable(test_ft_story tests/test_ft_story.cpp)
target_link_libraries(test_ft_story PRIVATE f3v_ft)
add_executable(test_ft_plan tests/test_ft_plan.cpp)
target_link_libraries(test_ft_plan PRIVATE f3v_ft)
add_executable(test_ft_save tests/test_ft_save.cpp)
target_link_libraries(test_ft_save PRIVATE f3v_ft)
foreach(t test_ft_items test_ft_field test_ft_reach test_ft_net test_net test_ft_ambient)      # v24.3
  add_executable(${t} tests/${t}.cpp)
  target_link_libraries(${t} PRIVATE f3v_ft)
endforeach()
add_executable(test_vb_rules tests/test_vb_rules.cpp)      # v24.3
target_link_libraries(test_vb_rules PRIVATE f3v_core)
add_executable(test_v20 tests/test_v20.cpp)
target_link_libraries(test_v20 PRIVATE f3v_ui)
# v21: criacao de personagem contra os 3 prints do original
add_executable(test_v21 tests/test_v21.cpp)
target_link_libraries(test_v21 PRIVATE f3v_ui)
# v22.2: mundo dos scripts com o mapa e os scripts de verdade da demo:  test_world <pasta da demo> [--v]
add_executable(test_vfx tests/test_vfx.cpp)
target_link_libraries(test_vfx f3v_core)
add_executable(test_walk tests/test_walk.cpp)
target_link_libraries(test_walk PRIVATE f3v_core)
add_executable(test_ragdoll tests/test_ragdoll.cpp)
target_link_libraries(test_ragdoll PRIVATE f3v_core)
# v23: som (.psf/.gsf/.gls/.pce), vozes do mixer (pitch/pan/laco) e mods da Vfs:  test_v23
add_executable(test_v23 tests/test_v23.cpp)
target_link_libraries(test_v23 PRIVATE f3v_ui)
# v23: Bink -> .f3v contra o FFmpeg:  test_bink <arq.mve> [referencia.bgra do ffmpeg]
add_executable(test_bink tests/test_bink.cpp)
target_link_libraries(test_bink PRIVATE f3v_core)
# v23.3: compressao de texturas (BC1/BC3/ASTC 4x4) com as texturas da demo:  test_texcomp <pasta da demo> [pasta para conferir]
add_executable(test_texcomp tests/test_texcomp.cpp)
target_link_libraries(test_texcomp PRIVATE f3v_core)
find_package(Threads)
if(Threads_FOUND)
  target_link_libraries(f3v_core PUBLIC Threads::Threads)   # v23.3: o texcomp divide as texturas grandes entre os nucleos
endif()
# v23.1: frente grafica (OpenGL 1.x -> desenhos gravados, com um backend de mentira) e controle (evdev por FIFO):  test_v23_1
add_executable(test_v23_1 tests/test_v23_1.cpp src/gfx/gl1_front.cpp src/gfx/backend_vk.cpp src/gfx/backend_d3d12.cpp src/gamepad.cpp)
target_include_directories(test_v23_1 BEFORE PRIVATE src/gfx/include src/gfx src ../third_party/vulkan-headers/include)
target_link_libraries(test_v23_1 PRIVATE ${CMAKE_DL_LIBS})
add_executable(test_world tests/test_world.cpp)
target_link_libraries(test_world PRIVATE f3v_script f3v_core)

# v17: roda um script .amx sem janela e imprime o dialogo / levantamento (depuracao):  F3VBScript ARQ.amx [--stf T.stf] [--choices 1,2] [--survey]
add_executable(F3VBScript src/script_main.cpp)
target_link_libraries(F3VBScript PRIVATE f3v_script)

if(WIN32)
  # v23.6: F3VBViewer e F3VBMapViewer (ferramentas so de OpenGL) sairam com o OpenGL; o OBJECT BROWSER e o MAP BROWSER do jogo
  # (botoes do menu principal, v22.2) fazem o mesmo em Vulkan/Direct3D 12.
  # O JOGO (v19; v20: le a demo original direto, seletor de pasta, mixer de som, camera do sys.ini, MSAA/anisotropico)
  # shell32/ole32/uuid: seletor de pastas do Windows (IFileOpenDialog); winmm: som (waveOut). Tudo parte do Windows.
  # v20: + actor_gl (desenho dos personagens) e video_player (videos de abertura, decodificados pelo F3VBVideo32.exe)
  # v21: + res/f3vb.rc (icone com a logo do F3VB Engine e informacoes de versao)
  # v23.1: + src/gfx (frente grafica: OpenGL 4.6, Vulkan e Direct3D 12 escolhidos na pre-configuracao; d3d12/dxgi/d3dcompiler_47/
  # vulkan-1 abertas na hora) + gamepad (XInput aberto na hora). O "GL/gl.h" do jogo e o de src/gfx/include (antes do SDK do Windows).
  add_executable(F3VB WIN32 src/game_main.cpp src/ft/ft_game.cpp src/ft/ft_screens.cpp src/ft/ft_orig.cpp src/ft/ft_netui.cpp src/ft/ft_image.cpp src/sysinfo.cpp src/vfx_gl.cpp src/map_render.cpp src/texcache.cpp src/meshlod.cpp src/gui_gl.cpp src/audio.cpp src/win_platform.cpp src/actor_gl.cpp src/video_player.cpp src/sound_scape.cpp
                 src/gamepad.cpp src/gfx/gl1_front.cpp src/gfx/backend_vk.cpp src/gfx/backend_d3d12.cpp res/f3vb.rc)
  target_include_directories(F3VB BEFORE PRIVATE src/gfx/include src/gfx ../third_party/vulkan-headers/include)
  target_link_libraries(F3VB PRIVATE f3v_ft f3v_ui f3v_script f3v_core user32 gdi32 winmm shell32 ole32 uuid)   # v23.6: sem opengl32
  set_target_properties(F3VB PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${F3VB_OUT}/$<1:>")
  # v22: traducoes (Language=pt no F3VB.ini) ao lado do F3VB.exe
  add_custom_command(TARGET F3VB POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/lang" "$<TARGET_FILE_DIR:F3VB>/lang")
  # v20: o ajudante de video (src/video_helper32.cpp) e de 32 BITS (a binkw32.dll da demo e de 32 bits): o build.bat compila ele a parte,
  # com o compilador x86 (vcvarsall x86). Aqui nao entra, porque esta configuracao e de 64 bits.
endif()

# Teste do nucleo (roda em qualquer sistema). Precisa do fixture gerado por tests/make_fixture.py:
#   python tests/make_fixture.py build/fixture && build/test_core build/fixture
add_executable(test_core tests/test_core.cpp)
target_link_libraries(test_core PRIVATE f3v_core)

# v12: log, analise de modelo, escala malha x esqueleto, mesh_scale (aceita a pasta do fixture para o teste de mutacoes)
add_executable(test_v12 tests/test_v12.cpp)
target_link_libraries(test_v12 PRIVATE f3v_core)

# Ferramenta de linha de comando: gera o MESMO relatorio do log do visualizador, sem abrir janela
#   f3v_analyze modelo.f3m [animacoes.f3m ...] [--scale=X] [--out=relatorio.txt]
add_executable(f3v_analyze src/analyze_main.cpp)
target_link_libraries(f3v_analyze PRIVATE f3v_core)

# v15: leitor do .f3map (fixture: python tests/make_map_fixture.py build/mapfx && build/test_f3map build/mapfx)
add_executable(test_f3map tests/test_f3map.cpp)
target_link_libraries(test_f3map PRIVATE f3v_core)

# v17: scripts + dialogo (sem dados do jogo: o proprio teste monta scripts AMX sinteticos)   build/test_script
add_executable(test_script tests/test_script.cpp)
target_link_libraries(test_script PRIVATE f3v_script)

# v23.6: o F3VBMobileLinux (prototipo em OpenGL ES/EGL) saiu: o jogo completo roda no Linux e no Android em Vulkan.
if(UNIX AND NOT APPLE AND NOT ANDROID)
  find_library(F3VB_X11 X11)
  # v22.3/v23.1: O JOGO COMPLETO no Linux (o mesmo game_main.cpp do F3VB.exe), UM binario para todas as APIs graficas:
  #   src/gfx/             - frente grafica: as chamadas estilo OpenGL 1.x do jogo (gfx/include/GL/gl.h) viram desenhos gravados por
  #                          quadro e vao para o backend Vulkan (v23.6: sem OpenGL/GLX/EGL)
  #   src/posix/windows.h  - o pedaco da API do Win32 que o jogo usa fora da janela (tipos, teclas, relogio, texto)
  #   src/platform_x11.cpp - janela X11 (superficie do Vulkan) + eventos -> o mesmo wnd_proc do Windows
  #   src/posix_platform.cpp - caminhos, argumentos, F3VB.ini; audio.cpp: ALSA/Pulse por dlopen; video_player.cpp
  # libvulkan e aberta na hora (dlopen): o binario so liga com libX11. Compilar precisa de libx11-dev; os cabecalhos do Vulkan estao
  # em third_party/vulkan-headers.
  set(F3VB_GFX_SOURCES src/gfx/gl1_front.cpp src/gfx/backend_vk.cpp src/gfx/backend_d3d12.cpp)
  if(F3VB_X11)
    add_executable(F3VB src/game_main.cpp src/ft/ft_game.cpp src/ft/ft_screens.cpp src/ft/ft_orig.cpp src/ft/ft_netui.cpp src/ft/ft_image.cpp src/sysinfo.cpp src/vfx_gl.cpp src/map_render.cpp src/texcache.cpp src/meshlod.cpp src/gui_gl.cpp src/audio.cpp src/posix_platform.cpp src/platform_x11.cpp src/actor_gl.cpp src/video_player.cpp src/sound_scape.cpp src/gamepad.cpp ${F3VB_GFX_SOURCES})
    target_include_directories(F3VB BEFORE PRIVATE src/gfx/include src/gfx src/posix ../third_party/vulkan-headers/include)
    target_link_libraries(F3VB PRIVATE f3v_ft f3v_ui f3v_script f3v_core ${F3VB_X11} ${CMAKE_DL_LIBS} pthread)
    set_target_properties(F3VB PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${F3VB_OUT}/$<1:>")
    add_custom_command(TARGET F3VB POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/lang" "$<TARGET_FILE_DIR:F3VB>/lang")
  endif()
endif()

