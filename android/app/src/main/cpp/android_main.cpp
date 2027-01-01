// v22: hospedeiro Android do F3VB mobile (NativeActivity + android_native_app_glue do NDK). EGL + OpenGL ES 3.2, toque multi-dedo.
// A demo original fica em <armazenamento>/Android/data/com.f3vb.engine/files/demo (o app NAO traz arquivos do jogo).
#include <EGL/egl.h>
#include <GLES3/gl32.h>
#include <android/log.h>
#include <android_native_app_glue.h>

#include <csignal>
#include <cstdio>
#include <ctime>
#include <sys/stat.h>
#include <string>

#include "f3vb_mobile.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "F3VB", __VA_ARGS__)

namespace {
// v22.1: log automatico em Download/F3VB/logs/f3vb_log_<data>.txt (o mesmo nome do PC). Travamento (SIGSEGV etc.) tambem vai para la.
std::FILE* g_logf = nullptr;
void log_to_file(const char* line) {
    __android_log_print(ANDROID_LOG_INFO, "F3VB", "%s", line);
    if (!g_logf) return;
    timespec t; clock_gettime(CLOCK_REALTIME, &t); tm lt; localtime_r(&t.tv_sec, &lt);
    std::fprintf(g_logf, "[%02d:%02d:%02d.%03ld] %s\n", lt.tm_hour, lt.tm_min, lt.tm_sec, t.tv_nsec / 1000000, line);
    std::fflush(g_logf);
}
void open_download_log() {
    const char* bases[2] = {"/storage/emulated/0/Download", "/sdcard/Download"};
    for (const char* b : bases) {
        std::string d = std::string(b) + "/F3VB"; mkdir(d.c_str(), 0775); d += "/logs"; mkdir(d.c_str(), 0775);
        time_t now = time(nullptr); tm lt; localtime_r(&now, &lt);
        char name[64]; std::snprintf(name, sizeof name, "/f3vb_log_%02d-%02d-%02d_%02d-%02d-%02d.txt", lt.tm_mon + 1, lt.tm_mday, lt.tm_year % 100, lt.tm_hour, lt.tm_min, lt.tm_sec);
        g_logf = std::fopen((d + name).c_str(), "wb");
        if (g_logf) { f3vb_mobile::set_log(log_to_file); f3vb_mobile::log_line("F3VB Engine v22.1 Android | log em %s%s", d.c_str(), name); return; }
    }
    f3vb_mobile::set_log(log_to_file);
    f3vb_mobile::log_line("AVISO: nao consegui criar o log em Download/F3VB/logs (so no logcat)");
}
void on_crash(int sig) {
    f3vb_mobile::log_line("CRASH: sinal %d (%s) | %s", sig, sig == SIGSEGV ? "acesso invalido" : sig == SIGABRT ? "abort" : sig == SIGFPE ? "aritmetica" : "outro", f3vb_mobile::status().c_str());
    if (g_logf) std::fclose(g_logf);
    std::signal(sig, SIG_DFL); std::raise(sig);
}

struct Host {
    android_app* app = nullptr;
    EGLDisplay dpy = EGL_NO_DISPLAY;
    EGLSurface surf = EGL_NO_SURFACE;
    EGLContext ctx = EGL_NO_CONTEXT;
    int w = 0, h = 0;
    bool ready = false;
    std::string error;
};

double now_s() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec) * 1e-9; }

bool egl_up(Host& H) {
    H.dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(H.dpy, nullptr, nullptr);
    const EGLint cfg_attr[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                               EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig cfg; EGLint n = 0;
    if (!eglChooseConfig(H.dpy, cfg_attr, &cfg, 1, &n) || n < 1) { H.error = "sem EGL para GLES 3"; return false; }
    const EGLint ctx_attr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2, EGL_NONE};
    H.ctx = eglCreateContext(H.dpy, cfg, EGL_NO_CONTEXT, ctx_attr);
    if (H.ctx == EGL_NO_CONTEXT) { H.error = "o aparelho nao tem OpenGL ES 3.2"; return false; }
    H.surf = eglCreateWindowSurface(H.dpy, cfg, H.app->window, nullptr);
    if (!eglMakeCurrent(H.dpy, H.surf, H.surf, H.ctx)) { H.error = "eglMakeCurrent falhou"; return false; }
    eglQuerySurface(H.dpy, H.surf, EGL_WIDTH, &H.w);
    eglQuerySurface(H.dpy, H.surf, EGL_HEIGHT, &H.h);
    LOGI("GL %s | %s | %dx%d", glGetString(GL_VERSION), glGetString(GL_RENDERER), H.w, H.h);
    return true;
}

void egl_down(Host& H) {
    if (H.dpy == EGL_NO_DISPLAY) return;
    f3vb_mobile::shutdown();
    eglMakeCurrent(H.dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (H.surf != EGL_NO_SURFACE) eglDestroySurface(H.dpy, H.surf);
    if (H.ctx != EGL_NO_CONTEXT) eglDestroyContext(H.dpy, H.ctx);
    eglTerminate(H.dpy);
    H.dpy = EGL_NO_DISPLAY; H.surf = EGL_NO_SURFACE; H.ctx = EGL_NO_CONTEXT; H.ready = false;
}

void on_cmd(android_app* app, int32_t cmd) {
    Host& H = *static_cast<Host*>(app->userData);
    if (cmd == APP_CMD_INIT_WINDOW && app->window) {
        if (!egl_up(H)) { LOGI("%s", H.error.c_str()); return; }
        const std::string demo = std::string(app->activity->externalDataPath ? app->activity->externalDataPath : "") + "/demo";
        std::string err;
        H.ready = f3vb_mobile::init(demo, H.w, H.h, err);
        LOGI("%s", H.ready ? f3vb_mobile::status().c_str() : ("ERRO: " + err + " (copie a demo para " + demo + ")").c_str());
        f3vb_mobile::log_line("%s", H.ready ? "pronto" : ("ERRO: " + err + " (copie a demo para " + demo + ")").c_str());
    } else if (cmd == APP_CMD_TERM_WINDOW) egl_down(H);
}

int32_t on_input(android_app* app, AInputEvent* ev) {
    Host& H = *static_cast<Host*>(app->userData);
    if (!H.ready || AInputEvent_getType(ev) != AINPUT_EVENT_TYPE_MOTION) return 0;
    const int32_t a = AMotionEvent_getAction(ev), act = a & AMOTION_EVENT_ACTION_MASK;
    const size_t idx = static_cast<size_t>((a & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    auto send = [&](size_t i, int kind) { f3vb_mobile::touch(AMotionEvent_getPointerId(ev, i), AMotionEvent_getX(ev, i), AMotionEvent_getY(ev, i), kind); };
    switch (act) {
        case AMOTION_EVENT_ACTION_DOWN: case AMOTION_EVENT_ACTION_POINTER_DOWN: send(idx, 0); break;
        case AMOTION_EVENT_ACTION_MOVE: for (size_t i = 0; i < AMotionEvent_getPointerCount(ev); ++i) send(i, 1); break;
        case AMOTION_EVENT_ACTION_UP: case AMOTION_EVENT_ACTION_POINTER_UP: case AMOTION_EVENT_ACTION_CANCEL: send(idx, 2); break;
        default: break;
    }
    return 1;
}

}  // namespace

void android_main(android_app* app) {
    open_download_log();
    for (int sg : {SIGSEGV, SIGABRT, SIGFPE, SIGILL, SIGBUS}) std::signal(sg, on_crash);
    Host H; H.app = app;
    app->userData = &H;
    app->onAppCmd = on_cmd;
    app->onInputEvent = on_input;
    while (true) {
        int events = 0; android_poll_source* src = nullptr;
        while (ALooper_pollAll(H.ready ? 0 : -1, nullptr, &events, reinterpret_cast<void**>(&src)) >= 0) {
            if (src) src->process(app, src);
            if (app->destroyRequested) { egl_down(H); return; }
        }
        if (H.ready) {
            EGLint w = 0, h = 0;
            eglQuerySurface(H.dpy, H.surf, EGL_WIDTH, &w); eglQuerySurface(H.dpy, H.surf, EGL_HEIGHT, &h);
            if (w != H.w || h != H.h) { H.w = w; H.h = h; f3vb_mobile::resize(w, h); }
            f3vb_mobile::frame(now_s());
            eglSwapBuffers(H.dpy, H.surf);
        }
    }
}
