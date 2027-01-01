// v24: o que o HUD mostra do aparelho: uso de CPU (sistema e jogo), memoria (sistema e jogo), temperatura e placa. Windows, Linux e Android.
// Cada numero so aparece se o sistema deixar ler (negativo = nao da). As bibliotecas (NVML, libandroid) sao as que ja estao no aparelho.
#pragma once
#include <string>

namespace f3v {
struct SysInfo {
    double cpu_sys = -1, cpu_app = -1;                             // 0..100 (o do jogo: 100 = todos os nucleos)
    double ram_used = -1, ram_total = -1, ram_app = -1;            // GB
    double temp_cpu = -1, temp_gpu = -1, temp_battery = -1;        // graus C
    double thermal = -1;                                           // Android 11+: 1,0 = o aparelho vai reduzir a velocidade
    double gpu_load = -1, vram_used = -1, vram_total = -1;         // NVIDIA (NVML)
    int cores = 0;
};
void sysinfo_poll(SysInfo& s);                                     // chamar ~1 vez por segundo (os usos sao a media desde a ultima chamada)
void sysinfo_set_battery_reader(double (*fn)());                   // Android: le a temperatura da bateria (platform_android.cpp)
}  // namespace f3v
