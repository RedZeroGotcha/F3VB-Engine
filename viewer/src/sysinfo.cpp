// v24: ver sysinfo.h
#include "sysinfo.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <thread>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dirent.h>
#include <dlfcn.h>
#include <time.h>
#include <unistd.h>
#endif

namespace f3v {
namespace {
double (*g_battery)() = nullptr;
// ---- NVIDIA: nvml.dll / libnvidia-ml.so.1 vem com o driver; so as funcoes usadas, abertas na hora
struct Nvml {
    void* dev = nullptr; bool tried = false;
    int (*temp)(void*, int, unsigned*) = nullptr; int (*util)(void*, void*) = nullptr; int (*mem)(void*, void*) = nullptr;
    void* sym(void* l, const char* n) {
#if defined(_WIN32)
        return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(l), n));
#else
        return dlsym(l, n);
#endif
    }
    void open() {
        if (tried) return;
        tried = true;
#if defined(__ANDROID__)
        return;
#elif defined(_WIN32)
        void* l = LoadLibraryA("nvml.dll");
#else
        void* l = dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL);
#endif
#if !defined(__ANDROID__)
        if (!l) return;
        const auto init = reinterpret_cast<int (*)()>(sym(l, "nvmlInit_v2")); const auto get = reinterpret_cast<int (*)(unsigned, void**)>(sym(l, "nvmlDeviceGetHandleByIndex_v2"));
        temp = reinterpret_cast<int (*)(void*, int, unsigned*)>(sym(l, "nvmlDeviceGetTemperature")); util = reinterpret_cast<int (*)(void*, void*)>(sym(l, "nvmlDeviceGetUtilizationRates")); mem = reinterpret_cast<int (*)(void*, void*)>(sym(l, "nvmlDeviceGetMemoryInfo"));
        if (!init || !get || init() != 0 || get(0, &dev) != 0) dev = nullptr;
#endif
    }
    void poll(SysInfo& s) {
        open(); if (!dev) return;
        unsigned t = 0; if (temp && temp(dev, 0, &t) == 0) s.temp_gpu = t;
        struct { unsigned gpu, mem; } u{}; if (util && util(dev, &u) == 0) s.gpu_load = u.gpu;
        struct { unsigned long long total, free, used; } m{}; if (mem && mem(dev, &m) == 0) { s.vram_total = static_cast<double>(m.total) / 1073741824.0; s.vram_used = static_cast<double>(m.used) / 1073741824.0; }
    }
} g_nvml;
#if !defined(_WIN32)
bool read_line(const char* p, char* b, std::size_t n) { std::FILE* f = std::fopen(p, "r"); if (!f) return false; const bool ok = std::fgets(b, static_cast<int>(n), f) != nullptr; std::fclose(f); return ok; }
[[maybe_unused]] double hottest() {                                // graus: hwmon (coretemp, k10temp...) e, sem ele, as zonas termicas
    static std::string best; static bool tried = false; char b[256];
    if (!tried) {
        tried = true;
        for (int i = 0; i < 16 && best.empty(); ++i) { char p[128]; std::snprintf(p, sizeof p, "/sys/class/hwmon/hwmon%d/name", i); if (read_line(p, b, sizeof b) && (std::strstr(b, "coretemp") || std::strstr(b, "k10temp") || std::strstr(b, "zenpower") || std::strstr(b, "cpu"))) { std::snprintf(p, sizeof p, "/sys/class/hwmon/hwmon%d/temp1_input", i); best = p; } }
        for (int i = 0; i < 60 && best.empty(); ++i) { char p[128]; std::snprintf(p, sizeof p, "/sys/class/thermal/thermal_zone%d/type", i); if (read_line(p, b, sizeof b) && (std::strstr(b, "cpu") || std::strstr(b, "x86_pkg") || std::strstr(b, "soc") || std::strstr(b, "tsens"))) { std::snprintf(p, sizeof p, "/sys/class/thermal/thermal_zone%d/temp", i); if (read_line(p, b, sizeof b)) best = p; } }
    }
    double v = 0; if (best.empty() || !read_line(best.c_str(), b, sizeof b) || std::sscanf(b, "%lf", &v) != 1) return -1;
    return v > 1000 ? v / 1000 : v;
}
#endif
}  // namespace

void sysinfo_set_battery_reader(double (*fn)()) { g_battery = fn; }

void sysinfo_poll(SysInfo& s) {
    s.cores = std::max(1u, std::thread::hardware_concurrency());
#if defined(_WIN32)
    MEMORYSTATUSEX ms; ms.dwLength = sizeof ms;
    if (GlobalMemoryStatusEx(&ms)) { s.ram_total = static_cast<double>(ms.ullTotalPhys) / 1073741824.0; s.ram_used = static_cast<double>(ms.ullTotalPhys - ms.ullAvailPhys) / 1073741824.0; }
    struct Pmc { DWORD cb, faults; SIZE_T peak, ws, a, b, c, d, page, peak_page; } pm{}; pm.cb = sizeof pm;     // PROCESS_MEMORY_COUNTERS
    using Fn = BOOL(WINAPI*)(HANDLE, void*, DWORD);
    static const Fn fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32GetProcessMemoryInfo")));
    if (fn && fn(GetCurrentProcess(), &pm, sizeof pm)) s.ram_app = static_cast<double>(pm.ws) / 1073741824.0;
    auto u = [](const FILETIME& f) { return (static_cast<unsigned long long>(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
    FILETIME i, k, us, c, e, pk, pu; static unsigned long long i0 = 0, t0 = 0, p0 = 0;
    if (GetSystemTimes(&i, &k, &us) && GetProcessTimes(GetCurrentProcess(), &c, &e, &pk, &pu)) {
        const unsigned long long idle = u(i), tot = u(k) + u(us), pr = u(pk) + u(pu);
        if (t0 && tot > t0) { const double d = static_cast<double>(tot - t0); s.cpu_sys = 100.0 * (1.0 - static_cast<double>(idle - i0) / d); s.cpu_app = std::min(100.0, 100.0 * static_cast<double>(pr - p0) / d); }
        i0 = idle; t0 = tot; p0 = pr;
    }
#else
    char b[512]; long long tot = -1, av = -1;
    if (std::FILE* f = std::fopen("/proc/meminfo", "r")) { while (std::fgets(b, sizeof b, f)) { long long v = 0; if (std::sscanf(b, "MemTotal: %lld kB", &v) == 1) tot = v; else if (std::sscanf(b, "MemAvailable: %lld kB", &v) == 1) av = v; } std::fclose(f); }
    if (tot > 0 && av >= 0) { s.ram_total = static_cast<double>(tot) / 1048576.0; s.ram_used = static_cast<double>(tot - av) / 1048576.0; }
    long long sz = 0, rss = 0; if (read_line("/proc/self/statm", b, sizeof b) && std::sscanf(b, "%lld %lld", &sz, &rss) == 2) s.ram_app = static_cast<double>(rss) * static_cast<double>(sysconf(_SC_PAGESIZE)) / 1073741824.0;
    static double w0 = 0, c0 = 0; timespec a{}, p{}; clock_gettime(CLOCK_MONOTONIC, &a); clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &p);
    const double w = static_cast<double>(a.tv_sec) + static_cast<double>(a.tv_nsec) * 1e-9, c = static_cast<double>(p.tv_sec) + static_cast<double>(p.tv_nsec) * 1e-9;
    if (w0 > 0 && w > w0) s.cpu_app = std::min(100.0, 100.0 * (c - c0) / (w - w0) / s.cores);
    w0 = w; c0 = c;
    // uso do sistema: o Android 8+ nao deixa o app ler /proc/stat (fica so o do jogo)
    static unsigned long long i0 = 0, t0 = 0; unsigned long long v[8] = {0};
    if (read_line("/proc/stat", b, sizeof b) && std::sscanf(b, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7) >= 5) { unsigned long long t = 0; for (unsigned long long x : v) t += x; const unsigned long long idle = v[3] + v[4]; if (t0 && t > t0) s.cpu_sys = 100.0 * (1.0 - static_cast<double>(idle - i0) / static_cast<double>(t - t0)); i0 = idle; t0 = t; }
#if defined(__ANDROID__)
    // margem termica (API 30/31): AThermal_* da libandroid, se existir neste Android
    static void* mgr = nullptr; static float (*head)(void*, int) = nullptr; static bool tried = false; static int n = 0;
    if (!tried) { tried = true; if (void* l = dlopen("libandroid.so", RTLD_NOW)) { const auto acq = reinterpret_cast<void* (*)()>(dlsym(l, "AThermal_acquireManager")); head = reinterpret_cast<float (*)(void*, int)>(dlsym(l, "AThermal_getThermalHeadroom")); if (acq && head) mgr = acq(); } }
    if (mgr && n % 10 == 0) { const float h = head(mgr, 0); if (h == h && h > 0) s.thermal = h; }      // (o sistema so aceita uma leitura a cada poucos segundos)
    if (g_battery && n % 10 == 0) s.temp_battery = g_battery();
    ++n;
#endif
    { const double t = hottest(); if (t > 0) s.temp_cpu = t; }
#endif
    g_nvml.poll(s);
}
}  // namespace f3v
