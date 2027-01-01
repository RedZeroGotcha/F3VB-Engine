#!/bin/sh
# F3VB v23.3: compila o projeto CMake INTEIRO (os 99 passos: jogo, ferramentas e todos os test_*) para Windows x64 a partir do Linux,
# com o zig (pip install ziglang) como compilador cruzado. sim/windows.h imita o windows.h do SDK da Microsoft (macros min/max sem
# NOMINMAX), que foi o que quebrou o build.bat do v23.2 (erro C2589 no test_v23_1). So uma conferencia: o build de verdade e o build.bat.
#   sh tools/wincross/checar_windows.sh [pasta_de_saida]
set -e
AQUI=$(cd "$(dirname "$0")" && pwd); RAIZ=$(cd "$AQUI/../.." && pwd); B=${1:-/tmp/f3vb_wincross}
mkdir -p "$B/bin"
printf '#!/bin/sh\nexec python3 -m ziglang cc -target x86_64-windows-gnu "$@"\n' > "$B/bin/cc"
printf '#!/bin/sh\nexec python3 -m ziglang c++ -target x86_64-windows-gnu -I%s/sim -Wno-date-time "$@"\n' "$AQUI" > "$B/bin/c++"
for t in rc ar ranlib; do printf '#!/bin/sh\nexec python3 -m ziglang %s "$@"\n' $t > "$B/bin/$t"; done
chmod +x "$B/bin/"*
cat > "$B/tc.cmake" <<T
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER $B/bin/cc)
set(CMAKE_CXX_COMPILER $B/bin/c++)
set(CMAKE_RC_COMPILER $B/bin/rc)
set(CMAKE_AR $B/bin/ar)
set(CMAKE_RANLIB $B/bin/ranlib)
T
cmake -S "$RAIZ/viewer" -B "$B/build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$B/tc.cmake" -DCMAKE_BUILD_TYPE=Release > "$B/config.txt"
cmake --build "$B/build" -j8 -- -k 0 > "$B/build.txt" 2>&1 && echo "Windows (cruzado): todos os alvos compilaram" || { grep -E "error|FAILED" "$B/build.txt" | head -40; exit 1; }
# o ajudante de video de 32 bits (o build.bat compila com o cl x86)
python3 -m ziglang c++ -target x86-windows-gnu -I"$AQUI/sim" -std=c++20 -Wall -Wextra -O2 "$RAIZ/viewer/src/video_helper32.cpp" -luser32 -o "$B/F3VBVideo32.exe"
echo "F3VBVideo32.exe (32 bits): ok"
