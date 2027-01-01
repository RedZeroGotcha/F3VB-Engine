#!/bin/sh
# F3VB Engine v22.4 - compila a engine Android (libf3vb.so) com o NDK direto, para app/src/main/jniLibs/<abi>/
#   depois: ./gradlew assembleDebug -PprebuiltSo
# Acha o NDK sozinho (ANDROID_NDK_HOME, senao $ANDROID_HOME/ndk/27.3.13750724, senao o mais novo) e o CMake/ninja do SDK.
# Tudo vai para logs/build_so_<data>.txt; se falhar, mostra as ultimas 60 linhas.
# uso: ./build_so.sh [abi ...]
HERE="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$HERE/logs"
LOG="$HERE/logs/build_so_$(date +%Y-%m-%d_%H-%M-%S).txt"
ABIS="${*:-arm64-v8a x86_64}"
SDK="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}}"
[ -d "$SDK" ] || SDK="$HOME/Library/Android/sdk"
NDK="${ANDROID_NDK_HOME:-$ANDROID_NDK_ROOT}"
if [ -z "$NDK" ]; then
  if [ -f "$SDK/ndk/27.3.13750724/build/cmake/android.toolchain.cmake" ]; then NDK="$SDK/ndk/27.3.13750724"
  else NDK="$(ls -d "$SDK"/ndk/*/ 2>/dev/null | sort -V | tail -1)"; NDK="${NDK%/}"; fi
fi
{ echo "F3VB Engine v22.4 - build da libf3vb.so"; date; uname -a; echo "SDK: $SDK"; echo "NDK: $NDK"; cat "$NDK/source.properties" 2>/dev/null; } > "$LOG"
falhou() { echo "FALHOU" >> "$LOG"; echo; echo "===== FALHOU - ultimas linhas do log ====="; tail -n 60 "$LOG"; echo; echo "log completo: $LOG"; exit 1; }
[ -f "$NDK/build/cmake/android.toolchain.cmake" ] || { echo "ERRO: NDK nao encontrado (defina ANDROID_NDK_HOME)" | tee -a "$LOG"; exit 1; }
CMK="$(ls -d "$SDK"/cmake/*/bin 2>/dev/null | sort -V | tail -1)"
[ -x "$SDK/cmake/3.22.1/bin/cmake" ] && CMK="$SDK/cmake/3.22.1/bin"
[ -n "$CMK" ] && PATH="$CMK:$PATH"
command -v cmake >/dev/null || { echo "ERRO: cmake nao encontrado" | tee -a "$LOG"; exit 1; }
command -v ninja >/dev/null || { echo "ERRO: ninja nao encontrado" | tee -a "$LOG"; exit 1; }
{ echo "cmake: $(command -v cmake)"; cmake --version; echo "ninja: $(command -v ninja) $(ninja --version)"; } >> "$LOG" 2>&1
echo "NDK: $NDK"; echo "log: $LOG"
for ABI in $ABIS; do
  B="$HERE/_so/$ABI"; echo "=== $ABI ==="
  echo "===================== $ABI : configurar =====================" >> "$LOG"
  rm -f "$B/CMakeCache.txt"
  cmake -S "$HERE/app/src/main/cpp" -B "$B" -G Ninja -DCMAKE_MAKE_PROGRAM="$(command -v ninja)" \
        -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI=$ABI -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=Release >> "$LOG" 2>&1 || falhou
  echo "===================== $ABI : compilar =====================" >> "$LOG"
  cmake --build "$B" --target f3vb -- -k 0 >> "$LOG" 2>&1 || falhou
  mkdir -p "$HERE/app/src/main/jniLibs/$ABI"
  cp "$B/libf3vb.so" "$HERE/app/src/main/jniLibs/$ABI/" || falhou
  echo "ok: app/src/main/jniLibs/$ABI/libf3vb.so ($(wc -c < "$B/libf3vb.so") bytes)" | tee -a "$LOG"
done
echo "TUDO OK" | tee -a "$LOG"; echo "log: $LOG"
