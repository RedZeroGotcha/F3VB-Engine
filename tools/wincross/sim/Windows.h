/* F3VB v23.3: simula o windows.h do SDK da Microsoft no build cruzado (zig/mingw): o do SDK define as macros min/max
   quando NOMINMAX nao foi definido; o do mingw nao, e por isso o erro C2589 do MSVC passava despercebido aqui. */
#include_next <windows.h>
#ifndef NOMINMAX
#ifndef max
#define max(a,b) (((a) > (b)) ? (a) : (b))
#endif
#ifndef min
#define min(a,b) (((a) < (b)) ? (a) : (b))
#endif
#endif
