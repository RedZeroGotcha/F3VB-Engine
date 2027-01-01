// v22.3: F3VB no Android = o MESMO jogo do Windows/Linux (game_main.cpp), com esta camada do sistema no lugar do X11:
//   - NativeActivity (android_native_app_glue do NDK) + Vulkan (v23.6: so Vulkan; o OpenGL ES/EGL saiu): a frente grafica cria a
//     VkSurfaceKHR em cima da ANativeWindow;
//   - toque -> mouse do Win32, adaptado ao celular: 1 dedo = botao esquerdo (tocar = clicar, arrastar = arrastar itens/sliders),
//     segurar 0,5 s parado = botao direito (arrastar o chao), 2 dedos arrastando = botao do meio (girar a camera), pinca = roda (zoom),
//     voltar = Esc, teclado fisico/bluetooth = as mesmas teclas do PC;
//   - pausa/volta do app: a janela nova e entregue ao backend Vulkan (android_window_generation), as texturas ficam;
//   - pastas: a demo em Android/data/com.f3vb.engine/files/demo (ou Download/F3VB/demo); F3VB.ini, saves e logs em Download/F3VB.
// O jogo entra pelo main() de game_main.cpp, chamado aqui pelo android_main com os argumentos certos.
#include <algorithm>
#include <atomic>
#ifndef NOMINMAX
#define NOMINMAX             // v23.3: (no Windows) sem as macros min/max do windows.h
#endif
#include <windows.h>          // src/posix/windows.h

#include <dlfcn.h>
#include <android/log.h>
#include <android/native_window.h>   // v23.1: ANativeWindow_getWidth/Height (Vulkan)
#include <android_native_app_glue.h>
#include "gamepad.h"
#include "sysinfo.h"
#include <jni.h>
#include <sys/system_properties.h>

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <set>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char** argv);        // game_main.cpp

namespace f3v_posix {
unsigned char g_keys[256] = {0};
namespace {
android_app* g_app = nullptr;
int g_w = 0, g_h = 0;
bool g_quit = false, g_close = false, g_focus = true;
WndProc g_proc = nullptr;
// toque
int g_fingers = 0, g_button = 0;        // 0 nenhum, 1 esquerdo, 2 direito, 3 meio
float g_x0 = 0, g_y0 = 0, g_lx = 0, g_ly = 0, g_pinch0 = 0;
double g_down_t = 0;
bool g_moved = false;
// v24: cada dedo passa primeiro pelos controles virtuais (vpad.inl); os que eles pegam nao viram mouse
bool (*g_touch_hook)(int, int, float, float) = nullptr;
std::set<int32_t> g_captured;

double now_s() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec) * 1e-9; }
HWND hw() { return reinterpret_cast<HWND>(1); }
void send(UINT m, WPARAM w, int x, int y) { if (g_proc) g_proc(hw(), m, w, MAKELPARAM(x, y)); }

// v23.6: so Vulkan (o backend cria a VkSurfaceKHR em cima da ANativeWindow)
ANativeWindow* g_vk_window = nullptr;
unsigned g_window_gen = 0;
bool has_surface() { return g_vk_window != nullptr; }
bool make_surface() {
    if (!g_app || !g_app->window) return false;
    if (g_vk_window == g_app->window) return true;
    g_vk_window = g_app->window;
    ++g_window_gen;
    g_w = ANativeWindow_getWidth(g_vk_window); g_h = ANativeWindow_getHeight(g_vk_window);
    if (g_proc) g_proc(hw(), WM_SIZE, 0, MAKELPARAM(g_w, g_h));
    return true;
}
void drop_surface() { if (g_vk_window) { g_vk_window = nullptr; ++g_window_gen; } }
std::atomic<bool> g_paused{false};
void on_cmd(android_app* app, int32_t cmd) {
    (void)app;
    switch (cmd) {
        case APP_CMD_INIT_WINDOW: make_surface(); break;
        case APP_CMD_TERM_WINDOW: drop_surface(); break;
        case APP_CMD_GAINED_FOCUS: g_focus = true; break;
        case APP_CMD_LOST_FOCUS: g_focus = false; std::memset(g_keys, 0, sizeof g_keys); for (int32_t id : g_captured) if (g_touch_hook) g_touch_hook(id, 2, 0, 0); g_captured.clear(); break;
        case APP_CMD_DESTROY: g_close = true; break;
        case APP_CMD_PAUSE: g_paused = true; break;                         // v23: o som para quando o app sai da tela
        case APP_CMD_RESUME: g_paused = false; break;
        default: break;
    }
}
int vk_of_key(int32_t k) {
    if (k >= AKEYCODE_A && k <= AKEYCODE_Z) return 'A' + (k - AKEYCODE_A);
    if (k >= AKEYCODE_0 && k <= AKEYCODE_9) return '0' + (k - AKEYCODE_0);
    if (k >= AKEYCODE_F1 && k <= AKEYCODE_F12) return VK_F1 + (k - AKEYCODE_F1);
    if (k >= AKEYCODE_NUMPAD_0 && k <= AKEYCODE_NUMPAD_9) return VK_NUMPAD0 + (k - AKEYCODE_NUMPAD_0);   // v23.1: camera no teclado numerico
    switch (k) {
        case AKEYCODE_BACK: case AKEYCODE_ESCAPE: return VK_ESCAPE;
        case AKEYCODE_ENTER: case AKEYCODE_NUMPAD_ENTER: return VK_RETURN;
        case AKEYCODE_DEL: return VK_BACK;
        case AKEYCODE_TAB: return VK_TAB;
        case AKEYCODE_SPACE: return VK_SPACE;
        case AKEYCODE_DPAD_LEFT: return VK_LEFT;
        case AKEYCODE_DPAD_RIGHT: return VK_RIGHT;
        case AKEYCODE_DPAD_UP: return VK_UP;
        case AKEYCODE_DPAD_DOWN: return VK_DOWN;
        case AKEYCODE_PAGE_UP: return VK_PRIOR;
        case AKEYCODE_PAGE_DOWN: return VK_NEXT;
        case AKEYCODE_MOVE_HOME: return VK_HOME;
        case AKEYCODE_FORWARD_DEL: return VK_BACK;
        case AKEYCODE_CTRL_LEFT: case AKEYCODE_CTRL_RIGHT: return VK_CONTROL;
        case AKEYCODE_SHIFT_LEFT: case AKEYCODE_SHIFT_RIGHT: return VK_SHIFT;
        default: return 0;
    }
}
void release_button(int x, int y) {
    if (g_button == 1) send(WM_LBUTTONUP, 0, x, y);
    else if (g_button == 2) send(WM_RBUTTONUP, 0, x, y);
    else if (g_button == 3) send(WM_MBUTTONUP, 0, x, y);
    g_button = 0;
}
int32_t on_input(android_app*, AInputEvent* e) {
    const int32_t type = AInputEvent_getType(e);
    // v23.1: controle (gamepad): botoes e eixos vao para gamepad.cpp; o jogo le no gamepad_tick como no PC
    const int32_t src = AInputEvent_getSource(e);
    const bool pad_src = (src & AINPUT_SOURCE_GAMEPAD) == AINPUT_SOURCE_GAMEPAD || (src & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK;
    if (pad_src) {
        char name[48];
        std::snprintf(name, sizeof name, "Android gamepad %d", static_cast<int>(AInputEvent_getDeviceId(e)));
        if (type == AINPUT_EVENT_TYPE_KEY && f3v::pad_android_is_pad_key(AKeyEvent_getKeyCode(e))) {
            const int32_t act = AKeyEvent_getAction(e);
            if (act == AKEY_EVENT_ACTION_DOWN || act == AKEY_EVENT_ACTION_UP) f3v::pad_android_key(AKeyEvent_getKeyCode(e), act == AKEY_EVENT_ACTION_DOWN, name);
            return 1;
        }
        if (type == AINPUT_EVENT_TYPE_MOTION && (src & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK) {
            auto ax = [&](int32_t a) { return AMotionEvent_getAxisValue(e, a, 0); };
            // stick direito: Z/RZ na maioria dos controles no Android (RX/RY em alguns); gatilhos: LTRIGGER/RTRIGGER ou BRAKE/GAS
            float rx = ax(AMOTION_EVENT_AXIS_Z), ry = ax(AMOTION_EVENT_AXIS_RZ);
            if (rx == 0.f && ry == 0.f) { rx = ax(AMOTION_EVENT_AXIS_RX); ry = ax(AMOTION_EVENT_AXIS_RY); }
            const float lt = std::max(ax(AMOTION_EVENT_AXIS_LTRIGGER), ax(AMOTION_EVENT_AXIS_BRAKE));
            const float rt = std::max(ax(AMOTION_EVENT_AXIS_RTRIGGER), ax(AMOTION_EVENT_AXIS_GAS));
            f3v::pad_android_axes(ax(AMOTION_EVENT_AXIS_X), ax(AMOTION_EVENT_AXIS_Y), rx, ry, lt, rt, ax(AMOTION_EVENT_AXIS_HAT_X), ax(AMOTION_EVENT_AXIS_HAT_Y), name);
            return 1;
        }
    }
    if (type == AINPUT_EVENT_TYPE_KEY) {
        const int32_t k = AKeyEvent_getKeyCode(e), act = AKeyEvent_getAction(e);
        if (k == AKEYCODE_VOLUME_UP || k == AKEYCODE_VOLUME_DOWN) return 0;            // o sistema cuida do volume
        const int vk = vk_of_key(k);
        if (act == AKEY_EVENT_ACTION_DOWN) {
            if (vk) { g_keys[vk & 255] = 1; if (g_proc) g_proc(hw(), WM_KEYDOWN, static_cast<WPARAM>(vk), 0); }
            const int32_t meta = AKeyEvent_getMetaState(e);
            int ch = 0;
            if (k >= AKEYCODE_A && k <= AKEYCODE_Z) ch = ((meta & AMETA_SHIFT_ON) ? 'A' : 'a') + (k - AKEYCODE_A);
            else if (k >= AKEYCODE_0 && k <= AKEYCODE_9) ch = '0' + (k - AKEYCODE_0);
            else if (k == AKEYCODE_SPACE) ch = ' ';
            else if (k == AKEYCODE_MINUS) ch = (meta & AMETA_SHIFT_ON) ? '_' : '-';     // v22.4: nomes de mapas/objetos usam _ - .
            else if (k == AKEYCODE_PERIOD) ch = '.';
            else if (k == AKEYCODE_DEL) ch = 8;                                          // apagar no filtro do navegador (WM_CHAR 8, como no Windows)
            else if (k == AKEYCODE_SLASH) ch = '/';
            if (ch && g_proc) g_proc(hw(), WM_CHAR, static_cast<WPARAM>(ch), 0);
        } else if (act == AKEY_EVENT_ACTION_UP && vk) { g_keys[vk & 255] = 0; if (g_proc) g_proc(hw(), WM_KEYUP, static_cast<WPARAM>(vk), 0); }
        return vk ? 1 : 0;
    }
    if (type != AINPUT_EVENT_TYPE_MOTION) return 0;
    // v23.1: mouse de verdade (USB/Bluetooth, junto do teclado): passar por cima (hover), botao esquerdo/direito/meio e roda, como no PC.
    // Sem isto o mouse virava "dedo" (sem hover, sem menu do botao direito, sem zoom pela roda).
    if ((src & AINPUT_SOURCE_MOUSE) == AINPUT_SOURCE_MOUSE) {
        const int32_t ma = AMotionEvent_getAction(e) & AMOTION_EVENT_ACTION_MASK;
        const int mx = static_cast<int>(AMotionEvent_getX(e, 0)), my = static_cast<int>(AMotionEvent_getY(e, 0));
        static int32_t buttons = 0;
        const int32_t now_b = AMotionEvent_getButtonState(e);
        if (ma == AMOTION_EVENT_ACTION_SCROLL) {
            const float v = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_VSCROLL, 0);
            if (v != 0.f) send(WM_MOUSEWHEEL, static_cast<WPARAM>(static_cast<std::uint32_t>(static_cast<std::uint16_t>(static_cast<short>(v > 0 ? 120 : -120))) << 16), mx, my);
            return 1;
        }
        send(WM_MOUSEMOVE, 0, mx, my);
        const struct { int32_t bit; UINT down, up; } bt[3] = {{AMOTION_EVENT_BUTTON_PRIMARY, WM_LBUTTONDOWN, WM_LBUTTONUP},
                                                              {AMOTION_EVENT_BUTTON_SECONDARY, WM_RBUTTONDOWN, WM_RBUTTONUP},
                                                              {AMOTION_EVENT_BUTTON_TERTIARY, WM_MBUTTONDOWN, WM_MBUTTONUP}};
        for (const auto& b : bt) {
            const bool was = (buttons & b.bit) != 0, is = (now_b & b.bit) != 0;
            if (is && !was) send(b.down, 0, mx, my);
            if (!is && was) send(b.up, 0, mx, my);
        }
        buttons = now_b;
        return 1;
    }
    int32_t a = AMotionEvent_getAction(e) & AMOTION_EVENT_ACTION_MASK;
    // ---- v24: controles virtuais. u = os dedos que sobraram para o jogo (o toque normal de antes so ve estes)
    std::vector<std::size_t> u;
    {
        const std::size_t all = AMotionEvent_getPointerCount(e), ai = static_cast<std::size_t>((AMotionEvent_getAction(e) & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
        const bool down = a == AMOTION_EVENT_ACTION_DOWN || a == AMOTION_EVENT_ACTION_POINTER_DOWN, up = a == AMOTION_EVENT_ACTION_UP || a == AMOTION_EVENT_ACTION_POINTER_UP;
        if (a == AMOTION_EVENT_ACTION_CANCEL) { for (int32_t id : g_captured) if (g_touch_hook) g_touch_hook(id, 2, 0, 0); g_captured.clear(); }
        const std::size_t k = std::min(ai, all - 1); const int32_t id = AMotionEvent_getPointerId(e, k);
        if (down && g_touch_hook && g_touch_hook(id, 0, AMotionEvent_getX(e, k), AMotionEvent_getY(e, k))) { g_captured.insert(id); return 1; }
        if (up && g_captured.count(id)) { if (g_touch_hook) g_touch_hook(id, 2, AMotionEvent_getX(e, k), AMotionEvent_getY(e, k)); g_captured.erase(id); return 1; }
        for (std::size_t i = 0; i < all; ++i) { const int32_t p = AMotionEvent_getPointerId(e, i); if (!g_captured.count(p)) u.push_back(i); else if (a == AMOTION_EVENT_ACTION_MOVE && g_touch_hook) g_touch_hook(p, 1, AMotionEvent_getX(e, i), AMotionEvent_getY(e, i)); }
        if (u.empty()) return 1;
        if (!g_captured.empty()) {                                   // o evento visto so pelos dedos livres
            if (down) a = u.size() == 1 ? AMOTION_EVENT_ACTION_DOWN : AMOTION_EVENT_ACTION_POINTER_DOWN;
            else if (up) a = u.size() == 1 ? AMOTION_EVENT_ACTION_UP : AMOTION_EVENT_ACTION_POINTER_UP;
        }
        if (down && u.size() > 1 && u[0] == k) std::swap(u[0], u[1]);
    }
    const std::size_t n = u.size();
    const std::size_t i0 = u[0], i1 = n > 1 ? u[1] : u[0];
    const float x = AMotionEvent_getX(e, i0), y = AMotionEvent_getY(e, i0);
    const int ix = static_cast<int>(x), iy = static_cast<int>(y);
    if (a == AMOTION_EVENT_ACTION_DOWN) {
        g_fingers = 1; g_x0 = g_lx = x; g_y0 = g_ly = y; g_down_t = now_s(); g_moved = false;
        send(WM_MOUSEMOVE, 0, ix, iy);
        g_button = 1; send(WM_LBUTTONDOWN, 0, ix, iy);
    } else if (a == AMOTION_EVENT_ACTION_POINTER_DOWN && n >= 2) {
        // segundo dedo: cancela o clique esquerdo fora da tela e passa a girar (meio) / zoom (pinca)
        if (g_button == 1) { send(WM_MOUSEMOVE, 0, -1, -1); send(WM_LBUTTONUP, 0, -1, -1); g_button = 0; }
        g_fingers = 2;
        const float mx = (AMotionEvent_getX(e, i0) + AMotionEvent_getX(e, i1)) * 0.5f, my = (AMotionEvent_getY(e, i0) + AMotionEvent_getY(e, i1)) * 0.5f;
        g_lx = mx; g_ly = my;
        g_pinch0 = std::hypot(AMotionEvent_getX(e, i0) - AMotionEvent_getX(e, i1), AMotionEvent_getY(e, i0) - AMotionEvent_getY(e, i1));
        send(WM_MOUSEMOVE, 0, static_cast<int>(mx), static_cast<int>(my));
        g_button = 3; send(WM_MBUTTONDOWN, 0, static_cast<int>(mx), static_cast<int>(my));
    } else if (a == AMOTION_EVENT_ACTION_MOVE) {
        if (g_fingers >= 2 && n >= 2) {
            const float mx = (AMotionEvent_getX(e, i0) + AMotionEvent_getX(e, i1)) * 0.5f, my = (AMotionEvent_getY(e, i0) + AMotionEvent_getY(e, i1)) * 0.5f;
            const float d = std::hypot(AMotionEvent_getX(e, i0) - AMotionEvent_getX(e, i1), AMotionEvent_getY(e, i0) - AMotionEvent_getY(e, i1));
            if (g_pinch0 > 1.f && std::fabs(d - g_pinch0) > 40.f) {                    // pinca: um "degrau" da roda a cada 40 px
                const int step = d > g_pinch0 ? 120 : -120;
                if (g_proc) g_proc(hw(), WM_MOUSEWHEEL, static_cast<WPARAM>(static_cast<std::uint32_t>(static_cast<std::uint16_t>(step)) << 16), MAKELPARAM(static_cast<int>(mx), static_cast<int>(my)));
                g_pinch0 = d;
            }
            send(WM_MOUSEMOVE, 0, static_cast<int>(mx), static_cast<int>(my));
            g_lx = mx; g_ly = my;
        } else {
            if (std::hypot(x - g_x0, y - g_y0) > 12.f) g_moved = true;
            send(WM_MOUSEMOVE, 0, ix, iy);
            g_lx = x; g_ly = y;
        }
    } else if (a == AMOTION_EVENT_ACTION_UP || a == AMOTION_EVENT_ACTION_CANCEL) {
        release_button(ix, iy);
        g_fingers = 0;
        send(WM_MOUSEMOVE, 0, -1, -1);                     // dedo fora: o "mouse" sai da tela (sem rolagem pela borda)
    } else if (a == AMOTION_EVENT_ACTION_POINTER_UP) {
        if (g_button == 3) release_button(static_cast<int>(g_lx), static_cast<int>(g_ly));
        g_fingers = 1;
    }
    return 1;
}
}  // namespace

void post_close() { g_close = true; }
void post_quit() { g_quit = true; }
void swap_buffers() {}                                     // v23.6: quem apresenta o quadro e o Vulkan
void* x11_display() { return nullptr; }
unsigned long x11_window() { return 0; }
void* android_window() { return g_vk_window; }
unsigned android_window_generation() { return g_window_gen; }
bool focused() { return g_focus; }
bool maximized() { return true; }
void set_fullscreen(bool) {}
void client_size(int& w, int& h) { w = g_w; h = g_h; }
int message_box(const std::string& text, const std::string& title, unsigned flags) {
    __android_log_print(ANDROID_LOG_WARN, "F3VB", "[%s] %s", title.c_str(), text.c_str());
    return (flags & MB_YESNO) ? IDNO : IDOK;
}

bool create_window(int, int, const std::string&, int want_msaa, int& got_msaa, bool, std::string& err) {
    // espera a janela do Android existir (o app pode abrir com a tela ainda se montando)
    while (g_app && !g_app->window && !g_app->destroyRequested) {
        int ev; android_poll_source* src;
        if (ALooper_pollOnce(100, nullptr, &ev, reinterpret_cast<void**>(&src)) >= 0 && src) src->process(g_app, src);   // v22.4: NDK r27 tirou o ALooper_pollAll
    }
    if (!g_app || !g_app->window) { err = "o Android nao entregou a janela"; return false; }
    got_msaa = want_msaa > 4 ? 4 : want_msaa;              // o MSAA e do backend Vulkan (ate 4x no celular)
    return make_surface();
}

void show_system_cursor(bool) {}       // v23.4: o Android nao tem cursor (toque)
bool pump_events(WndProc proc) {
    g_proc = proc;
    if (!g_app) return false;
    for (;;) {
        int ev; android_poll_source* src;
        // sem superficie (app em segundo plano): espera sem gastar bateria
        const int r = ALooper_pollOnce(!has_surface() && !g_app->destroyRequested ? 250 : 0, nullptr, &ev, reinterpret_cast<void**>(&src));
        if (r >= 0 && src) src->process(g_app, src);
        if (g_app->destroyRequested) g_close = true;
        if (r < 0 && has_surface()) break;
        if (g_close) break;
    }
    if (g_button == 1 && !g_moved && g_fingers == 1 && now_s() - g_down_t > 0.5) {   // segurou parado: vira botao direito (arrastar o chao)
        send(WM_LBUTTONUP, 0, -1, -1);                       // o esquerdo e solto FORA da tela (nao conta como clique)
        g_button = 2; send(WM_RBUTTONDOWN, 0, static_cast<int>(g_lx), static_cast<int>(g_ly));
    }
    if (g_close) { g_close = false; proc(hw(), WM_DESTROY, 0, 0); }
    return !g_quit;
}

void destroy_window() { g_vk_window = nullptr; }
// v22.4.1: acesso aos arquivos do aparelho (a demo fica onde a pessoa copiou: Download, cartao SD...). Sem codigo Java: chamadas JNI
// na propria NativeActivity.
//   Android 11+ (API 30): "Acesso a todos os arquivos" (MANAGE_EXTERNAL_STORAGE) -> Environment.isExternalStorageManager(); para pedir,
//                         abre a tela do sistema Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION do app.
//   Android 6..10 (API 23-29): permissoes READ/WRITE_EXTERNAL_STORAGE -> Activity.requestPermissions().
namespace {
int sdk_level() {
    char v[PROP_VALUE_MAX] = {0};
    return __system_property_get("ro.build.version.sdk", v) > 0 ? std::atoi(v) : 24;
}
template <class R, class C, class P1, class P2> P1 first_param(R (C::*)(P1, P2));
JNIEnv* jenv() {
    if (!g_app || !g_app->activity || !g_app->activity->vm) return nullptr;
    JNIEnv* env = nullptr;
    if (g_app->activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK) return env;
    // o jni.h do NDK pede JNIEnv**, o do JDK pede void**: pega o tipo do proprio parametro (compila com os dois)
    using EnvPP = decltype(first_param(&JavaVM::AttachCurrentThread));
    if (g_app->activity->vm->AttachCurrentThread(reinterpret_cast<EnvPP>(&env), nullptr) != JNI_OK) return nullptr;   // a thread do android_main fica presa a VM
    return env;
}
bool jni_ok(JNIEnv* env, const char* what) {
    if (!env->ExceptionCheck()) return true;
    env->ExceptionDescribe(); env->ExceptionClear();
    __android_log_print(ANDROID_LOG_WARN, "F3VB", "JNI: excecao em %s", what);
    return false;
}
}  // namespace

bool storage_access() {
    JNIEnv* env = jenv();
    if (!env) return false;
    if (sdk_level() >= 30) {
        jclass envc = env->FindClass("android/os/Environment");
        if (!jni_ok(env, "Environment") || !envc) return false;
        jmethodID m = env->GetStaticMethodID(envc, "isExternalStorageManager", "()Z");
        if (!jni_ok(env, "isExternalStorageManager") || !m) return false;
        const jboolean r = env->CallStaticBooleanMethod(envc, m);
        env->DeleteLocalRef(envc);
        return jni_ok(env, "isExternalStorageManager()") && r;
    }
    jobject act = g_app->activity->clazz;
    jclass ac = env->GetObjectClass(act);
    jmethodID m = env->GetMethodID(ac, "checkSelfPermission", "(Ljava/lang/String;)I");
    if (!jni_ok(env, "checkSelfPermission") || !m) return true;              // API < 23: permissao dada na instalacao
    jstring perm = env->NewStringUTF("android.permission.READ_EXTERNAL_STORAGE");
    const jint r = env->CallIntMethod(act, m, perm);
    env->DeleteLocalRef(perm); env->DeleteLocalRef(ac);
    return jni_ok(env, "checkSelfPermission()") && r == 0;
}

void request_storage_access() {
    JNIEnv* env = jenv();
    if (!env) return;
    jobject act = g_app->activity->clazz;
    jclass ac = env->GetObjectClass(act);
    if (sdk_level() >= 30) {
        // Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + getPackageName()))
        jmethodID gpn = env->GetMethodID(ac, "getPackageName", "()Ljava/lang/String;");
        jstring pkg = static_cast<jstring>(env->CallObjectMethod(act, gpn));
        const char* pk = env->GetStringUTFChars(pkg, nullptr);
        const std::string uri_s = std::string("package:") + pk;
        env->ReleaseStringUTFChars(pkg, pk);
        jclass uric = env->FindClass("android/net/Uri");
        jmethodID parse = env->GetStaticMethodID(uric, "parse", "(Ljava/lang/String;)Landroid/net/Uri;");
        jstring us = env->NewStringUTF(uri_s.c_str());
        jobject uri = env->CallStaticObjectMethod(uric, parse, us);
        jclass ic = env->FindClass("android/content/Intent");
        jmethodID ictor = env->GetMethodID(ic, "<init>", "(Ljava/lang/String;Landroid/net/Uri;)V");
        jmethodID ictor0 = env->GetMethodID(ic, "<init>", "(Ljava/lang/String;)V");
        jmethodID start = env->GetMethodID(ac, "startActivity", "(Landroid/content/Intent;)V");
        if (!jni_ok(env, "Intent/Uri")) return;
        jstring a1 = env->NewStringUTF("android.settings.MANAGE_APP_ALL_FILES_ACCESS_PERMISSION");
        jobject it = env->NewObject(ic, ictor, a1, uri);
        env->CallVoidMethod(act, start, it);
        if (!jni_ok(env, "startActivity(MANAGE_APP_ALL_FILES_ACCESS_PERMISSION)")) {   // alguns aparelhos so tem a lista geral
            jstring a2 = env->NewStringUTF("android.settings.MANAGE_ALL_FILES_ACCESS_PERMISSION");
            jobject it2 = env->NewObject(ic, ictor0, a2);
            env->CallVoidMethod(act, start, it2);
            jni_ok(env, "startActivity(MANAGE_ALL_FILES_ACCESS_PERMISSION)");
        }
        __android_log_print(ANDROID_LOG_INFO, "F3VB", "pedido o acesso a todos os arquivos (Android %d)", sdk_level());
        return;
    }
    // Activity.requestPermissions(new String[]{READ, WRITE}, 1)
    jmethodID rp = env->GetMethodID(ac, "requestPermissions", "([Ljava/lang/String;I)V");
    if (!jni_ok(env, "requestPermissions") || !rp) return;
    jclass sc = env->FindClass("java/lang/String");
    jobjectArray arr = env->NewObjectArray(2, sc, nullptr);
    env->SetObjectArrayElement(arr, 0, env->NewStringUTF("android.permission.READ_EXTERNAL_STORAGE"));
    env->SetObjectArrayElement(arr, 1, env->NewStringUTF("android.permission.WRITE_EXTERNAL_STORAGE"));
    env->CallVoidMethod(act, rp, arr, 1);
    jni_ok(env, "requestPermissions()");
    __android_log_print(ANDROID_LOG_INFO, "F3VB", "pedidas as permissoes de leitura/escrita (Android %d)", sdk_level());
}

std::string app_files_dir() { return g_app && g_app->activity && g_app->activity->externalDataPath ? g_app->activity->externalDataPath : std::string(); }
bool app_paused() { return g_paused.load(); }                 // v23

// v22.4: teclado virtual do Android (botao KEYBOARD na tela): as teclas chegam como AKEY_EVENT (on_input)
void show_keyboard(bool on) {
    if (!g_app || !g_app->activity) return;
    if (on) ANativeActivity_showSoftInput(g_app->activity, ANATIVEACTIVITY_SHOW_SOFT_INPUT_FORCED);
    else ANativeActivity_hideSoftInput(g_app->activity, 0);
}
void set_touch_hook(bool (*fn)(int, int, float, float)) { g_touch_hook = fn; }   // v24

// v24: tela cheia de verdade (sem a barra de status por cima do titulo e sem a barra de navegacao; volta com um gesto na borda). As vistas so
// aceitam ordens da thread principal do app: por isso roda dentro dos avisos da NativeActivity, que chegam nela.
namespace {
void (*g_old_focus)(ANativeActivity*, int) = nullptr;
void immersive(ANativeActivity* act) {
    JNIEnv* env = act->env; if (!env) return;
    jclass ac = env->GetObjectClass(act->clazz);
    const jmethodID gw = env->GetMethodID(ac, "getWindow", "()Landroid/view/Window;"); jobject win = gw ? env->CallObjectMethod(act->clazz, gw) : nullptr;
    if (win) {
        jclass wc = env->GetObjectClass(win); const jmethodID gd = env->GetMethodID(wc, "getDecorView", "()Landroid/view/View;"); jobject dv = gd ? env->CallObjectMethod(win, gd) : nullptr;
        if (dv) { jclass vc = env->GetObjectClass(dv); if (const jmethodID st = env->GetMethodID(vc, "setSystemUiVisibility", "(I)V")) env->CallVoidMethod(dv, st, 0x1000 | 0x4 | 0x2 | 0x400 | 0x200 | 0x100); }   // IMMERSIVE_STICKY, FULLSCREEN, HIDE_NAVIGATION, LAYOUT_*
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
}
void on_focus_ui(ANativeActivity* act, int has) { if (g_old_focus) g_old_focus(act, has); if (has) immersive(act); }
// temperatura da bateria: Intent ACTION_BATTERY_CHANGED (fica guardado no sistema; nao precisa de permissao)
double battery_temp() {
    JNIEnv* env = jenv(); if (!env || !g_app) return -1; double r = -1; if (env->PushLocalFrame(16) != 0) return -1;
    jclass ac = env->GetObjectClass(g_app->activity->clazz), fc = env->FindClass("android/content/IntentFilter"), ic = env->FindClass("android/content/Intent");
    if (ac && fc && ic) {
        jobject f = env->NewObject(fc, env->GetMethodID(fc, "<init>", "(Ljava/lang/String;)V"), env->NewStringUTF("android.intent.action.BATTERY_CHANGED"));
        const jmethodID rr = env->GetMethodID(ac, "registerReceiver", "(Landroid/content/BroadcastReceiver;Landroid/content/IntentFilter;)Landroid/content/Intent;");
        jobject it = rr && f ? env->CallObjectMethod(g_app->activity->clazz, rr, static_cast<jobject>(nullptr), f) : nullptr;
        if (it && !env->ExceptionCheck()) { const jint t = env->CallIntMethod(it, env->GetMethodID(ic, "getIntExtra", "(Ljava/lang/String;I)I"), env->NewStringUTF("temperature"), static_cast<jint>(-1)); if (t > 0) r = t / 10.0; }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->PopLocalFrame(nullptr);
    return r;
}
}  // namespace
void set_app(android_app* a) {
    g_app = a; a->onAppCmd = on_cmd; a->onInputEvent = on_input;
    if (a->activity && a->activity->callbacks) { g_old_focus = a->activity->callbacks->onWindowFocusChanged; a->activity->callbacks->onWindowFocusChanged = on_focus_ui; }   // v24
    f3v::sysinfo_set_battery_reader(battery_temp);
}
}  // namespace f3v_posix

// ---- entrada do Android: acha a pasta da demo e a pasta gravavel, e chama o main() do jogo
namespace {
bool can_write(const std::string& dir) {                               // v22.4.2: testa de verdade (no Android 11+ o access(W_OK) mente)
    const std::string t = dir + "/.f3vb_write_test";
    FILE* f = std::fopen(t.c_str(), "wb");
    if (!f) return false;
    std::fclose(f); std::remove(t.c_str());
    return true;
}
bool copy_file(const std::string& from, const std::string& to) {
    FILE* a = std::fopen(from.c_str(), "rb"); if (!a) return false;
    FILE* b = std::fopen(to.c_str(), "wb"); if (!b) { std::fclose(a); return false; }
    char buf[8192]; std::size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, a)) > 0) std::fwrite(buf, 1, n, b);
    std::fclose(a); std::fclose(b); return true;
}
}  // namespace

void android_main(android_app* app) {
    f3v_posix::set_app(app);
    std::string files = app->activity && app->activity->externalDataPath ? app->activity->externalDataPath : "/sdcard/Android/data/com.f3vb.engine/files";
    mkdir(files.c_str(), 0775);
    // F3VB.ini, saves e logs: Download/F3VB (facil de achar) quando da para GRAVAR la (com o acesso aos arquivos); senao a pasta do app.
    // v22.4.2: se o F3VB.ini so existe na pasta do app (de antes do acesso), ele vem junto, para a pasta da demo escolhida nao se perder.
    std::string home = "/storage/emulated/0/Download/F3VB";
    mkdir("/storage/emulated/0/Download", 0775); mkdir(home.c_str(), 0775);
    struct stat st{};
    if (!can_write(home)) home = files;
    else if (stat((home + "/F3VB.ini").c_str(), &st) != 0 && stat((files + "/F3VB.ini").c_str(), &st) == 0) copy_file(files + "/F3VB.ini", home + "/F3VB.ini");
    setenv("F3VB_HOME", home.c_str(), 1);                              // posix_platform.cpp: exe_dir_utf8
    std::string demo = files + "/demo";
    if (stat((demo + "/resource.rht").c_str(), &st) != 0 && stat((home + "/demo/resource.rht").c_str(), &st) == 0) demo = home + "/demo";
    __android_log_print(ANDROID_LOG_INFO, "F3VB", "F3VB Android: demo fixa %s (%s) | dados em %s", demo.c_str(),
                        stat((demo + "/resource.rht").c_str(), &st) == 0 ? "achada" : "nao achada: o seletor de pasta abre", home.c_str());
    // --demo so quando a demo esta numa das pastas fixas; senao o jogo usa a pasta gravada no F3VB.ini ou abre o SELETOR DE PASTA na tela
    // (game_main.cpp, run_folder_picker), com o pedido de acesso aos arquivos do aparelho.
    std::string a0 = "f3vb", a1 = "--demo", a2 = demo;
    char* argv[] = {a0.data(), a1.data(), a2.data(), nullptr};
    const int rc = stat((demo + "/resource.rht").c_str(), &st) == 0 ? main(3, argv) : main(1, argv);
    // o jogo terminou: fecha a Activity e ENCERRA o processo. v22.4.2: sem isso o Android reaproveitava o processo na proxima abertura,
    // com o estado velho do jogo (o pedido de "sair" ainda marcado): o app abria e fechava sozinho / parava de responder.
    __android_log_print(ANDROID_LOG_INFO, "F3VB", "F3VB Android: fim (%d)", rc);
    if (app->activity) ANativeActivity_finish(app->activity);
    for (int i = 0; i < 40 && !app->destroyRequested; ++i) {
        int ev; android_poll_source* src;
        if (ALooper_pollOnce(50, nullptr, &ev, reinterpret_cast<void**>(&src)) >= 0 && src) src->process(app, src);
    }
    std::exit(0);
}
