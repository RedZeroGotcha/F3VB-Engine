// v23.1: controle (gamepad): XInput (Windows), evdev (Linux), eventos da NativeActivity (Android). Ver gamepad.h.
#include "gamepad.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX   // v23.3: sem isso o windows.h do MSVC define as macros min/max e quebra std::min/std::max (erro C2589)
#endif
#include <windows.h>
#elif !defined(__ANDROID__)
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <cerrno>
#endif

namespace f3v {

const char* pad_button_name(int bit) {
    static const char* n[kPadButtons] = {"A", "B", "X", "Y", "LB", "RB", "Back", "Start", "L3", "R3", "Up", "Down", "Left", "Right", "Guide"};
    return bit >= 0 && bit < kPadButtons ? n[bit] : "?";
}

void pad_deadzone(float& x, float& y, float dz) {
    const float m = std::sqrt(x * x + y * y);
    if (m <= dz || m <= 1e-6f) { x = y = 0; return; }
    const float k = std::min(1.f, (m - dz) / (1.f - dz)) / m;
    x *= k; y *= k;
}

namespace {
bool g_inject = false;
PadState g_injected;
}
void pad_inject(bool on, const PadState& s) { g_inject = on; g_injected = s; }

// ================================================================================================ Windows: XInput
#if defined(_WIN32)
namespace {
struct XGamepad { WORD wButtons; BYTE bLeftTrigger, bRightTrigger; SHORT sThumbLX, sThumbLY, sThumbRX, sThumbRY; };
struct XState { DWORD dwPacketNumber; XGamepad Gamepad; };
typedef DWORD(WINAPI* PFN_XInputGetState)(DWORD, XState*);
HMODULE g_xi = nullptr;
PFN_XInputGetState g_get = nullptr;
bool g_tried = false;
int g_port = -1;                  // porta conectada (0..3) ou -1
DWORD g_next_scan = 0;
const char* g_dll = "";
float axis(SHORT v) { return std::max(-1.f, static_cast<float>(v) / 32767.f); }
}  // namespace

void pad_poll(PadState& s) {
    if (g_inject) { s = g_injected; return; }
    s = PadState();
    if (!g_tried) {
        g_tried = true;
        for (const char* n : {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"}) {
            if ((g_xi = LoadLibraryA(n)) != nullptr) { g_dll = n; break; }
        }
        if (g_xi) g_get = reinterpret_cast<PFN_XInputGetState>(reinterpret_cast<void*>(GetProcAddress(g_xi, "XInputGetState")));
    }
    if (!g_get) return;
    XState st;
    if (g_port >= 0) {
        std::memset(&st, 0, sizeof st);
        if (g_get(static_cast<DWORD>(g_port), &st) != ERROR_SUCCESS) { g_port = -1; g_next_scan = GetTickCount() + 500; }
    }
    if (g_port < 0) {
        // procurar porta desconectada no XInput e lento: so a cada 2 s
        if (GetTickCount() < g_next_scan) return;
        g_next_scan = GetTickCount() + 2000;
        for (DWORD p = 0; p < 4; ++p) {
            std::memset(&st, 0, sizeof st);
            if (g_get(p, &st) == ERROR_SUCCESS) { g_port = static_cast<int>(p); break; }
        }
        if (g_port < 0) return;
    }
    const XGamepad& g = st.Gamepad;
    s.connected = true;
    s.name = std::string("XInput ") + std::to_string(g_port + 1) + " (" + g_dll + ")";
    s.lx = axis(g.sThumbLX); s.ly = axis(g.sThumbLY); s.rx = axis(g.sThumbRX); s.ry = axis(g.sThumbRY);
    s.lt = static_cast<float>(g.bLeftTrigger) / 255.f; s.rt = static_cast<float>(g.bRightTrigger) / 255.f;
    const WORD b = g.wButtons;
    const struct { WORD x; std::uint32_t p; } map[] = {{0x1000, PAD_A}, {0x2000, PAD_B}, {0x4000, PAD_X}, {0x8000, PAD_Y}, {0x0100, PAD_LB}, {0x0200, PAD_RB},
                                                       {0x0020, PAD_BACK}, {0x0010, PAD_START}, {0x0040, PAD_L3}, {0x0080, PAD_R3}, {0x0001, PAD_UP},
                                                       {0x0002, PAD_DOWN}, {0x0004, PAD_LEFT}, {0x0008, PAD_RIGHT}};
    for (const auto& m : map) if (b & m.x) s.buttons |= m.p;
}
void pad_shutdown() { if (g_xi) FreeLibrary(g_xi); g_xi = nullptr; g_get = nullptr; g_tried = false; g_port = -1; }

// ================================================================================================ Android
#elif defined(__ANDROID__)
namespace {
std::mutex g_m;
PadState g_s;
std::uint32_t g_keys = 0, g_hat = 0;
double g_last = 0;
double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec) * 1e-9; }
std::uint32_t bit_of(int k) {
    switch (k) {
        case 96: return PAD_A; case 97: return PAD_B; case 99: return PAD_X; case 100: return PAD_Y;
        case 102: return PAD_LB; case 103: return PAD_RB; case 106: return PAD_L3; case 107: return PAD_R3;
        case 108: return PAD_START; case 109: return PAD_BACK; case 110: return PAD_GUIDE;
        case 19: return PAD_UP; case 20: return PAD_DOWN; case 21: return PAD_LEFT; case 22: return PAD_RIGHT;
        default: return 0;
    }
}
}  // namespace
bool pad_android_is_pad_key(int k) { return bit_of(k) != 0 || k == 104 || k == 105; }
void pad_android_key(int k, bool down, const char* name) {
    std::lock_guard<std::mutex> l(g_m);
    g_s.connected = true; g_last = now();
    if (name && *name) g_s.name = name;
    if (k == 104) { g_s.lt = down ? 1.f : 0.f; return; }            // L2/R2 digitais
    if (k == 105) { g_s.rt = down ? 1.f : 0.f; return; }
    const std::uint32_t b = bit_of(k);
    if (down) g_keys |= b; else g_keys &= ~b;
}
void pad_android_axes(float lx, float ly, float rx, float ry, float lt, float rt, float hx, float hy, const char* name) {
    std::lock_guard<std::mutex> l(g_m);
    g_s.connected = true; g_last = now();
    if (name && *name) g_s.name = name;
    g_s.lx = lx; g_s.ly = -ly; g_s.rx = rx; g_s.ry = -ry;            // Android: y para baixo positivo
    g_s.lt = lt; g_s.rt = rt;
    g_hat = 0;
    if (hx < -0.5f) g_hat |= PAD_LEFT; if (hx > 0.5f) g_hat |= PAD_RIGHT;
    if (hy < -0.5f) g_hat |= PAD_UP; if (hy > 0.5f) g_hat |= PAD_DOWN;
}
void pad_poll(PadState& s) {
    if (g_inject) { s = g_injected; return; }
    std::lock_guard<std::mutex> l(g_m);
    s = g_s;
    s.buttons = g_keys | g_hat;
    if (s.connected && now() - g_last > 600.0 && !s.buttons) s.connected = false;   // 10 min sem nada: deixa de mostrar como conectado
}
void pad_shutdown() {}

// ================================================================================================ Linux: evdev
#else
void pad_evdev_apply(const EvdevMap& m, int type, int code, int value, PadState& s) {
    auto norm = [&](int c) {
        const EvdevAxis& a = m.abs[c & 63];
        const float mid = 0.5f * static_cast<float>(a.min + a.max), half = 0.5f * static_cast<float>(a.max - a.min);
        return half > 0 ? std::clamp((static_cast<float>(value) - mid) / half, -1.f, 1.f) : 0.f;
    };
    auto unit = [&](int c) {
        const EvdevAxis& a = m.abs[c & 63];
        return a.max > a.min ? std::clamp(static_cast<float>(value - a.min) / static_cast<float>(a.max - a.min), 0.f, 1.f) : 0.f;
    };
    if (type == EV_ABS) {
        switch (code) {
            case ABS_X: s.lx = norm(code); break;
            case ABS_Y: s.ly = -norm(code); break;                    // evdev: y para baixo positivo
            case ABS_RX: s.rx = norm(code); break;
            case ABS_RY: s.ry = -norm(code); break;
            case ABS_Z: case ABS_BRAKE: s.lt = unit(code); break;
            case ABS_RZ: case ABS_GAS: s.rt = unit(code); break;
            case ABS_HAT0X: s.buttons &= ~(PAD_LEFT | PAD_RIGHT); if (value < 0) s.buttons |= PAD_LEFT; else if (value > 0) s.buttons |= PAD_RIGHT; break;
            case ABS_HAT0Y: s.buttons &= ~(PAD_UP | PAD_DOWN); if (value < 0) s.buttons |= PAD_UP; else if (value > 0) s.buttons |= PAD_DOWN; break;
            default: break;
        }
        return;
    }
    if (type != EV_KEY) return;
    std::uint32_t b = 0;
    switch (code) {
        case BTN_SOUTH: b = PAD_A; break;
        case BTN_EAST: b = PAD_B; break;
        case BTN_NORTH: b = m.ps_layout ? PAD_Y : PAD_X; break;       // xpad: BTN_X(0x133) = X; gamepad.rst: BTN_NORTH = o de cima
        case BTN_WEST: b = m.ps_layout ? PAD_X : PAD_Y; break;
        case BTN_TL: b = PAD_LB; break;
        case BTN_TR: b = PAD_RB; break;
        case BTN_SELECT: b = PAD_BACK; break;
        case BTN_START: b = PAD_START; break;
        case BTN_MODE: b = PAD_GUIDE; break;
        case BTN_THUMBL: b = PAD_L3; break;
        case BTN_THUMBR: b = PAD_R3; break;
        case BTN_DPAD_UP: b = PAD_UP; break;
        case BTN_DPAD_DOWN: b = PAD_DOWN; break;
        case BTN_DPAD_LEFT: b = PAD_LEFT; break;
        case BTN_DPAD_RIGHT: b = PAD_RIGHT; break;
        case BTN_TL2: s.lt = value ? 1.f : 0.f; return;               // gatilhos digitais (controles sem eixo)
        case BTN_TR2: s.rt = value ? 1.f : 0.f; return;
        default: return;
    }
    if (value) s.buttons |= b; else s.buttons &= ~b;
}

namespace {
int g_fd = -1;
EvdevMap g_map;
PadState g_state;
std::string g_path;
double g_next_scan = 0;
double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec) * 1e-9; }
bool test_bit(const unsigned long* bits, int n) { return (bits[n / (8 * sizeof(long))] >> (n % (8 * sizeof(long)))) & 1ul; }

bool open_device(const std::string& path, bool forced) {
    const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    EvdevMap m;
    for (EvdevAxis& a : m.abs) { a.min = -32768; a.max = 32767; }
    m.abs[ABS_Z].min = m.abs[ABS_RZ].min = 0; m.abs[ABS_Z].max = m.abs[ABS_RZ].max = 1023;            // xpad
    m.abs[ABS_HAT0X].min = m.abs[ABS_HAT0Y].min = -1; m.abs[ABS_HAT0X].max = m.abs[ABS_HAT0Y].max = 1;
    unsigned long keys[(KEY_MAX + 1) / (8 * sizeof(long)) + 1] = {0}, abs[(ABS_MAX + 1) / (8 * sizeof(long)) + 1] = {0};
    const bool caps = ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) >= 0;
    if (caps) {
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs);
        // um controle: tem o botao de baixo (BTN_SOUTH / BTN_GAMEPAD) e o stick esquerdo
        if (!test_bit(keys, BTN_SOUTH) || !test_bit(abs, ABS_X)) { close(fd); return false; }
        for (int c = 0; c < 64; ++c) {
            if (!test_bit(abs, c)) continue;
            input_absinfo ai{};
            if (ioctl(fd, EVIOCGABS(c), &ai) >= 0 && ai.maximum > ai.minimum) { m.abs[c].min = ai.minimum; m.abs[c].max = ai.maximum; }
        }
    } else if (!forced) { close(fd); return false; }
    char name[128] = {0};
    if (ioctl(fd, EVIOCGNAME(sizeof name - 1), name) < 0) std::snprintf(name, sizeof name, "%s", path.c_str());
    input_id id{};
    ioctl(fd, EVIOCGID, &id);
    // controles que seguem o gamepad.rst do kernel (posicao): Sony e Nintendo; xpad e os genericos do Xbox usam BTN_X = X
    m.ps_layout = id.vendor == 0x054c || id.vendor == 0x057e;
    g_fd = fd; g_map = m; g_path = path;
    g_state = PadState();
    g_state.connected = true;
    g_state.name = name;
    return true;
}
void scan() {
    if (const char* forced = std::getenv("F3VB_PAD_DEVICE"); forced && *forced) { open_device(forced, true); return; }
    DIR* d = opendir("/dev/input");
    if (!d) return;
    while (dirent* e = readdir(d)) {
        if (std::strncmp(e->d_name, "event", 5) != 0) continue;
        if (open_device(std::string("/dev/input/") + e->d_name, false)) break;
    }
    closedir(d);
}
}  // namespace

void pad_poll(PadState& s) {
    if (g_inject) { s = g_injected; return; }
    if (g_fd < 0) {
        if (now() >= g_next_scan) { g_next_scan = now() + 2.0; scan(); }
        if (g_fd < 0) { s = PadState(); return; }
    }
    input_event ev[64];
    for (;;) {
        const ssize_t n = read(g_fd, ev, sizeof ev);
        if (n <= 0) {
            if (n < 0 && (errno == EAGAIN || errno == EINTR)) break;
            if (n == 0) {                                                // FIFO de teste sem escritor: espera mais
                struct stat st{};
                if (fstat(g_fd, &st) == 0 && S_ISFIFO(st.st_mode)) break;
            }
            close(g_fd); g_fd = -1; g_state = PadState(); g_next_scan = now() + 1.0;   // desconectou
            break;
        }
        const std::size_t k = static_cast<std::size_t>(n) / sizeof(input_event);
        for (std::size_t i = 0; i < k; ++i) pad_evdev_apply(g_map, ev[i].type, ev[i].code, ev[i].value, g_state);
    }
    s = g_state;
}
void pad_shutdown() { if (g_fd >= 0) close(g_fd); g_fd = -1; }
#endif

}  // namespace f3v
