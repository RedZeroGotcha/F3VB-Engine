#!/bin/sh
# v23.1: gera viewer/src/gfx/vk_spirv.h (o SPIR-V dos shaders do Vulkan) a partir de gfx/shaders_glsl.h.
# Precisa de um compilador C++ e do glslangValidator (Ubuntu: sudo apt install glslang-tools). O .h gerado vai no repositorio, entao
# compilar o jogo NAO precisa disto; so rode de novo quando mudar shaders_glsl.h.
set -e
cd "$(dirname "$0")"
T=$(mktemp -d)
${CXX:-g++} -std=c++17 -O1 -o "$T/dump" dump_glsl_vk.cpp
"$T/dump" "$T"
OUT=../src/gfx/vk_spirv.h
{
  echo "// GERADO por viewer/tools/gerar_spirv.sh a partir de gfx/shaders_glsl.h (glslangValidator -V). Nao edite a mao."
  echo "#pragma once"
  echo "#include <cstdint>"
  echo "namespace gfx {"
} > "$OUT.tmp"
for s in main.vert main.frag shadow.vert shadow.frag; do
  glslangValidator -V --target-env vulkan1.1 -o "$T/$s.spv" "$T/$s" > "$T/$s.log" || { cat "$T/$s.log"; exit 1; }
  n=$(echo "$s" | tr '.' '_')
  python3 - "$T/$s.spv" "$n" >> "$OUT.tmp" <<'PY'
import struct,sys
d=open(sys.argv[1],'rb').read(); w=struct.unpack('<%dI'%(len(d)//4),d)
print('inline constexpr std::uint32_t kSpv_%s[] = {'%sys.argv[2])
for i in range(0,len(w),10): print('    '+', '.join('0x%08x'%x for x in w[i:i+10])+',')
print('};')
PY
done
echo "}  // namespace gfx" >> "$OUT.tmp"
mv "$OUT.tmp" "$OUT"
rm -rf "$T"
echo "gerado: $OUT"
