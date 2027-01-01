# F3VB Engine Android. v22.4.1: libc++ explicita no link (ver o fim). v22.4: C++20 pelo CMAKE_CXX_STANDARD (sem -std nos flags). v22.3: o JOGO COMPLETO (o mesmo game_main.cpp do Windows e do Linux), com:
#   viewer/src/platform_android.cpp  - NativeActivity + toque/teclas -> mensagens do jogo (no lugar da janela do Windows/X11)
#   viewer/src/gfx/                  - v23.1: frente grafica: o OpenGL 1.x do jogo vira desenhos gravados e vai para o backend escolhido na
#                                      v23.6: so Vulkan (libvulkan.so aberta na hora; cabecalhos em third_party); o OpenGL ES saiu
#   viewer/src/posix/windows.h       - o pedaco da API do Win32 que o jogo usa fora da janela
#   audio.cpp (AAudio por dlopen), video_player.cpp (v23: os logos de abertura sao convertidos para .f3v na primeira vez e tocados pelo jogo)
cmake_minimum_required(VERSION 3.22.1)
project(f3vb CXX C)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# v22.4: o build_so.bat / Gradle mostram no log a versao do NDK e do compilador usados
message(STATUS "F3VB: NDK=${ANDROID_NDK} ABI=${ANDROID_ABI} plataforma=${ANDROID_PLATFORM} compilador=${CMAKE_CXX_COMPILER_VERSION}")
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../../../..)
set(S ${ROOT}/viewer/src)
add_library(native_app_glue STATIC ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
set(CORE ${S}/f3m.cpp ${S}/scene.cpp ${S}/analyze.cpp ${S}/log.cpp ${S}/f3map.cpp ${S}/f3tex.cpp ${S}/vfs.cpp ${S}/tre.cpp ${S}/map_build.cpp
         ${S}/gr2.cpp ${S}/b3d.cpp ${S}/model_build.cpp ${S}/proto.cpp ${S}/actor.cpp ${S}/image.cpp ${S}/ground.cpp ${S}/ragdoll.cpp ${S}/actor_ragdoll.cpp ${S}/vfx.cpp
         ${S}/bink/bink_decoder.cpp ${S}/video_f3v.cpp ${S}/sound_data.cpp ${S}/texcomp.cpp)   # v23.3: texcomp (BC1/BC3/ASTC 4x4 proprios); v23: decodificador Bink (porte do FFmpeg, LGPL 2.1+) + .f3v
set(SCRIPT ${S}/stf.cpp ${S}/script_world.cpp ${S}/world_rt.cpp ${ROOT}/src/amx/amx_vm.cpp ${ROOT}/src/host/game_host.cpp)
set(UI ${S}/gui_int.cpp ${S}/skin.cpp ${S}/ttf.cpp ${S}/gui.cpp ${S}/ui_assets.cpp ${S}/ui_raster.cpp ${S}/chargen.cpp ${S}/vb_rules.cpp ${S}/audio_mix.cpp)
set(GAME ${S}/ft/ft_bos.cpp ${S}/ft/ft_data.cpp ${S}/ft/ft_world.cpp ${S}/ft/ft_script.cpp ${S}/ft/ft_rules.cpp ${S}/ft/ft_perks.cpp ${S}/ft/ft_squad.cpp ${S}/ft/ft_ai.cpp ${S}/ft/ft_vehicle.cpp ${S}/ft/ft_campaign.cpp ${S}/ft/ft_save.cpp ${S}/ft/ft_combat.cpp ${S}/ft/ft_effects.cpp ${S}/ft/ft_match.cpp ${S}/ft/ft_sync.cpp ${S}/ft/ft_net.cpp ${S}/net.cpp ${S}/ft/ft_game.cpp ${S}/ft/ft_screens.cpp ${S}/ft/ft_orig.cpp ${S}/ft/ft_netui.cpp ${S}/ft/ft_image.cpp ${S}/sysinfo.cpp   # v24: Fallout Tactics (experimental)
         ${S}/game_main.cpp ${S}/vfx_gl.cpp ${S}/map_render.cpp ${S}/texcache.cpp ${S}/meshlod.cpp ${S}/gui_gl.cpp ${S}/audio.cpp ${S}/posix_platform.cpp ${S}/platform_android.cpp
         ${S}/actor_gl.cpp ${S}/video_player.cpp ${S}/sound_scape.cpp ${S}/gamepad.cpp
         ${S}/gfx/gl1_front.cpp ${S}/gfx/backend_vk.cpp ${S}/gfx/backend_d3d12.cpp)
add_library(f3vb SHARED ${GAME} ${UI} ${SCRIPT} ${CORE})
target_include_directories(f3vb BEFORE PRIVATE ${S}/gfx/include ${S}/gfx ${S}/posix ${S} ${ROOT}/src ${ROOT}/third_party/vulkan-headers/include
                           ${ANDROID_NDK}/sources/android/native_app_glue)
set_target_properties(f3vb PROPERTIES LINK_FLAGS "-u ANativeActivity_onCreate")
target_link_libraries(f3vb native_app_glue android log dl)   # v23.6: sem EGL/GLES; Vulkan por dlopen (libvulkan.so)
# v22.4.1: a biblioteca C++ (libc++) EXPLICITA no link. Motivo (log build_so_2026-11-13_22-45-26.txt do usuario): com o SDK numa pasta
# com espaco ("C:\Users\PC GAMER\..."), o CMake/ninja do Windows chama o linker pelo nome curto 8.3 "CLANG_~1.EXE". O clang decide se e
# C ou C++ pelo NOME do executavel ("clang++"); sem o "++" ele age como clang de C e IGNORA o -static-libstdc++ (o -Qunused-arguments do
# NDK esconde o aviso). Resultado: "undefined symbol: operator new / std::__ndk1::...". Conferido aqui com um clang renomeado.
# Com o nome certo (clang++), as duas bibliotecas estaticas repetidas nao mudam nada.
if(ANDROID_STL STREQUAL "c++_static" OR NOT ANDROID_STL)
  target_link_libraries(f3vb c++_static c++abi)
elseif(ANDROID_STL STREQUAL "c++_shared")
  target_link_libraries(f3vb c++_shared)
endif()
