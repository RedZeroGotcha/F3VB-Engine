// v22.3: janela do F3VB no Linux - X11, sem bibliotecas de fora (libX11 ja vem com o sistema grafico). v23.6: sem GLX/EGL (o OpenGL
// saiu): a janela e so a superficie do Vulkan.
// O jogo e o MESMO do Windows (game_main.cpp): aqui so nasce a janela e a traducao dos eventos
// do X11 para as mensagens do Win32 (WM_KEYDOWN com as teclas VK_*, WM_CHAR, WM_MOUSEMOVE, botoes, roda, WM_SIZE, WM_DESTROY), que
// vao para o wnd_proc do jogo. Tela cheia pelo _NET_WM_STATE_FULLSCREEN (gerenciadores de janela EWMH: GNOME, KDE, XFCE...).
#ifndef NOMINMAX
#define NOMINMAX             // v23.3: (no Windows) sem as macros min/max do windows.h
#endif
#include <windows.h>          // src/posix/windows.h

#include "../res/f3vb_icon.h"         // v23.1: a logo do F3VB.exe na janela (_NET_WM_ICON)
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <iterator>
#include <vector>

namespace f3v_posix {
unsigned char g_keys[256] = {0};
namespace {
Display* g_dpy = nullptr;
Window g_win = 0;
Atom g_wm_delete = 0;
bool g_quit = false, g_close = false, g_focus = true;
int g_w = 0, g_h = 0;
XIC g_xic = nullptr;
XIM g_xim = nullptr;

int vk_of(KeySym k) {
    if (k >= XK_a && k <= XK_z) return static_cast<int>('A' + (k - XK_a));
    if (k >= XK_A && k <= XK_Z) return static_cast<int>('A' + (k - XK_A));
    if (k >= XK_0 && k <= XK_9) return static_cast<int>('0' + (k - XK_0));
    if (k >= XK_F1 && k <= XK_F12) return static_cast<int>(VK_F1 + (k - XK_F1));
    if (k >= XK_KP_0 && k <= XK_KP_9) return static_cast<int>(VK_NUMPAD0 + (k - XK_KP_0));
    switch (k) {
        case XK_BackSpace: return VK_BACK;
        case XK_Tab: return VK_TAB;
        case XK_Return: case XK_KP_Enter: return VK_RETURN;
        case XK_Shift_L: case XK_Shift_R: return VK_SHIFT;
        case XK_Control_L: case XK_Control_R: return VK_CONTROL;
        case XK_Alt_L: case XK_Alt_R: return VK_MENU;
        case XK_Escape: return VK_ESCAPE;
        case XK_space: return VK_SPACE;
        case XK_Prior: case XK_KP_Prior: return VK_PRIOR;
        case XK_Next: case XK_KP_Next: return VK_NEXT;
        case XK_End: case XK_KP_End: return VK_END;
        case XK_Home: case XK_KP_Home: return VK_HOME;
        case XK_Left: case XK_KP_Left: return VK_LEFT;
        case XK_Up: case XK_KP_Up: return VK_UP;
        case XK_Right: case XK_KP_Right: return VK_RIGHT;
        case XK_Down: case XK_KP_Down: return VK_DOWN;
        case XK_Delete: case XK_KP_Delete: return VK_DELETE;
        case XK_plus: case XK_KP_Add: case XK_equal: return 0xBB;   // VK_OEM_PLUS
        case XK_minus: case XK_KP_Subtract: return 0xBD;             // VK_OEM_MINUS
        default: return 0;
    }
}
}  // namespace

void post_close() { g_close = true; }
void post_quit() { g_quit = true; }
void swap_buffers() {}                                     // v23.6: quem apresenta o quadro e o Vulkan
void* x11_display() { return g_dpy; }
unsigned long x11_window() { return g_win; }
void* android_window() { return nullptr; }
unsigned android_window_generation() { return 0; }
bool focused() { return g_focus; }
void client_size(int& w, int& h) { w = g_w; h = g_h; }

int message_box(const std::string& text, const std::string& title, unsigned flags) {
    std::fprintf(stderr, "\n[%s] %s\n", title.empty() ? "F3VB Engine" : title.c_str(), text.c_str());
    return (flags & MB_YESNO) ? IDNO : IDOK;                        // sem dialogo grafico (sem GTK/Qt): o texto vai para o terminal e o log
}

bool create_window(int w, int h, const std::string& title, int want_msaa, int& got_msaa, bool maximized_start, std::string& err) {
    got_msaa = 0;                                  // v23.6: o MSAA e do Vulkan (backend), nao da janela
    (void)want_msaa;
    XInitThreads();
    g_dpy = XOpenDisplay(nullptr);
    if (!g_dpy) { err = "nao consegui abrir o display X11 (DISPLAY=" + std::string(std::getenv("DISPLAY") ? std::getenv("DISPLAY") : "") + ")"; return false; }
    const int scr = DefaultScreen(g_dpy);
    XVisualInfo* vi = nullptr;
    {                                              // o visual padrao da tela (superficie do Vulkan)
        XVisualInfo t2{}; t2.screen = scr; t2.visualid = XVisualIDFromVisual(DefaultVisual(g_dpy, scr)); int nvi = 0;
        vi = XGetVisualInfo(g_dpy, VisualIDMask | VisualScreenMask, &t2, &nvi);
        if (!vi) { err = "sem visual X11"; return false; }
    }
    XSetWindowAttributes swa{};
    swa.colormap = XCreateColormap(g_dpy, RootWindow(g_dpy, vi->screen), vi->visual, AllocNone);
    swa.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask | FocusChangeMask | EnterWindowMask | LeaveWindowMask;
    g_win = XCreateWindow(g_dpy, RootWindow(g_dpy, vi->screen), 0, 0, static_cast<unsigned>(w), static_cast<unsigned>(h), 0, vi->depth, InputOutput, vi->visual,
                          CWColormap | CWEventMask, &swa);
    if (!g_win) { err = "XCreateWindow falhou"; return false; }
    XStoreName(g_dpy, g_win, title.c_str());
    {   // titulo UTF-8 (acentos) pelo _NET_WM_NAME
        const Atom net_name = XInternAtom(g_dpy, "_NET_WM_NAME", False), utf8 = XInternAtom(g_dpy, "UTF8_STRING", False);
        XChangeProperty(g_dpy, g_win, net_name, utf8, 8, PropModeReplace, reinterpret_cast<const unsigned char*>(title.c_str()), static_cast<int>(title.size()));
        XClassHint ch; char rn[] = "f3vb"; char cn[] = "F3VB"; ch.res_name = rn; ch.res_class = cn; XSetClassHint(g_dpy, g_win, &ch);
    }
    g_wm_delete = XInternAtom(g_dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(g_dpy, g_win, &g_wm_delete, 1);
    show_system_cursor(false);    // o cursor do sistema some: o jogo desenha o GUI_DefaultCursor.tga (igual ao Windows)
    g_xim = XOpenIM(g_dpy, nullptr, nullptr, nullptr);
    if (g_xim) g_xic = XCreateIC(g_xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, g_win, XNFocusWindow, g_win, nullptr);
    {   // v23.1: icone da janela = a logo do F3VB.exe (barra de tarefas / Alt+Tab)
        std::vector<long> icon(std::size(kF3vbIcon));
        for (std::size_t i = 0; i < icon.size(); ++i) icon[i] = static_cast<long>(kF3vbIcon[i]);
        XChangeProperty(g_dpy, g_win, XInternAtom(g_dpy, "_NET_WM_ICON", False), XA_CARDINAL, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(icon.data()), static_cast<int>(icon.size()));
    }
    XMapWindow(g_dpy, g_win);
    if (maximized_start) {
        const Atom st = XInternAtom(g_dpy, "_NET_WM_STATE", False), mh = XInternAtom(g_dpy, "_NET_WM_STATE_MAXIMIZED_HORZ", False), mv = XInternAtom(g_dpy, "_NET_WM_STATE_MAXIMIZED_VERT", False);
        XEvent e{}; e.xclient.type = ClientMessage; e.xclient.window = g_win; e.xclient.message_type = st; e.xclient.format = 32;
        e.xclient.data.l[0] = 1; e.xclient.data.l[1] = static_cast<long>(mh); e.xclient.data.l[2] = static_cast<long>(mv);
        XSendEvent(g_dpy, DefaultRootWindow(g_dpy), False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
    }
    XFlush(g_dpy);
    g_w = w; g_h = h;
    XFree(vi);
    return true;
}

void show_system_cursor(bool on) {
    if (!g_dpy || !g_win) return;
    if (on) { XUndefineCursor(g_dpy, g_win); XFlush(g_dpy); return; }   // seta padrao do sistema
    static char nodata[8] = {0};
    XColor black{}; Pixmap bm = XCreateBitmapFromData(g_dpy, g_win, nodata, 8, 8);
    Cursor c = XCreatePixmapCursor(g_dpy, bm, bm, &black, &black, 0, 0);
    XDefineCursor(g_dpy, g_win, c); XFreePixmap(g_dpy, bm); XFlush(g_dpy);
}
bool pump_events(WndProc proc) {
    if (!g_dpy) return false;
    HWND hw = reinterpret_cast<HWND>(1);
    while (XPending(g_dpy)) {
        XEvent e;
        XNextEvent(g_dpy, &e);
        if (XFilterEvent(&e, None)) continue;
        switch (e.type) {
            case ConfigureNotify:
                if (e.xconfigure.width != g_w || e.xconfigure.height != g_h) {
                    g_w = e.xconfigure.width; g_h = e.xconfigure.height;
                    proc(hw, WM_SIZE, 0, MAKELPARAM(g_w, g_h));
                }
                break;
            case LeaveNotify:                                                          // mouse saiu: sem rolagem pela borda (como o mouse parado fora no Windows)
                if (!(e.xcrossing.state & (Button1Mask | Button2Mask | Button3Mask))) proc(hw, WM_MOUSEMOVE, 0, MAKELPARAM(-1, -1));
                break;
            case FocusIn: g_focus = true; break;
            case FocusOut: g_focus = false; std::memset(g_keys, 0, sizeof g_keys); break;
            case ClientMessage:
                if (static_cast<Atom>(e.xclient.data.l[0]) == g_wm_delete) g_close = true;
                break;
            case MotionNotify: proc(hw, WM_MOUSEMOVE, 0, MAKELPARAM(e.xmotion.x, e.xmotion.y)); break;
            case ButtonPress: case ButtonRelease: {
                const bool dn = e.type == ButtonPress;
                const LPARAM xy = MAKELPARAM(e.xbutton.x, e.xbutton.y);
                if (e.xbutton.button == Button1) proc(hw, dn ? WM_LBUTTONDOWN : WM_LBUTTONUP, 0, xy);
                else if (e.xbutton.button == Button2) proc(hw, dn ? WM_MBUTTONDOWN : WM_MBUTTONUP, 0, xy);
                else if (e.xbutton.button == Button3) proc(hw, dn ? WM_RBUTTONDOWN : WM_RBUTTONUP, 0, xy);
                else if (dn && (e.xbutton.button == Button4 || e.xbutton.button == Button5))       // roda: 120 por degrau, como no Windows
                    proc(hw, WM_MOUSEWHEEL, static_cast<WPARAM>(static_cast<std::uint32_t>(static_cast<std::uint16_t>(e.xbutton.button == Button4 ? 120 : -120)) << 16), xy);
                break;
            }
            case KeyPress: case KeyRelease: {
                if (e.type == KeyRelease && XEventsQueued(g_dpy, QueuedAfterReading)) {        // repeticao automatica do X: so mantem a tecla
                    XEvent nx; XPeekEvent(g_dpy, &nx);
                    if (nx.type == KeyPress && nx.xkey.time == e.xkey.time && nx.xkey.keycode == e.xkey.keycode) break;
                }
                char txt[32] = {0}; KeySym ks = 0;
                int n = 0;
                if (e.type == KeyPress && g_xic) { Status st; n = Xutf8LookupString(g_xic, &e.xkey, txt, sizeof txt - 1, &ks, &st); if (st != XLookupKeySym && st != XLookupBoth) ks = XLookupKeysym(&e.xkey, 0); if (st == XLookupKeySym) n = 0; }
                else n = XLookupString(&e.xkey, txt, sizeof txt - 1, &ks, nullptr);
                KeySym base = XLookupKeysym(&e.xkey, 0);
                const int vk = vk_of(base ? base : ks);
                if (e.type == KeyPress) {
                    if (vk) {
                        const bool alt = (e.xkey.state & Mod1Mask) != 0;
                        if (vk > 0 && vk < 256) g_keys[vk] = 1;
                        if ((e.xkey.state & ControlMask)) g_keys[VK_CONTROL] = 1;
                        proc(hw, alt ? WM_SYSKEYDOWN : WM_KEYDOWN, static_cast<WPARAM>(vk), 0);
                    }
                    if (n > 0 && !(e.xkey.state & ControlMask)) {                               // texto: UTF-8 -> 1 caractere cp1252 por letra
                        wchar_t wc[8] = {0};
                        const int k = MultiByteToWideChar(CP_UTF8, 0, txt, n, wc, 8);
                        for (int i = 0; i < k; ++i) {
                            unsigned c = static_cast<unsigned>(wc[i]);
                            if (c == 13 || c == 27 || c == 9 || c == 8) continue;                   // ja vieram como WM_KEYDOWN
                            if (c < 256) proc(hw, WM_CHAR, static_cast<WPARAM>(c), 0);
                        }
                    }
                } else {
                    if (vk > 0 && vk < 256) g_keys[vk] = 0;
                    if (vk == VK_CONTROL) g_keys[VK_CONTROL] = 0;
                    proc(hw, WM_KEYUP, static_cast<WPARAM>(vk), 0);
                }
                break;
            }
            default: break;
        }
    }
    if (g_close) { g_close = false; proc(hw, WM_DESTROY, 0, 0); }
    return !g_quit;
}

void show_keyboard(bool) {}                // v22.4: so o Android tem teclado na tela
bool storage_access() { return true; }     // v22.4.1
void request_storage_access() {}
std::string app_files_dir() { return std::string(); }
bool app_paused() { return false; }                          // v23 (so o Android pausa)
void set_fullscreen(bool on) {
    if (!g_dpy || !g_win) return;
    const Atom st = XInternAtom(g_dpy, "_NET_WM_STATE", False), fs = XInternAtom(g_dpy, "_NET_WM_STATE_FULLSCREEN", False);
    XEvent e{}; e.xclient.type = ClientMessage; e.xclient.window = g_win; e.xclient.message_type = st; e.xclient.format = 32;
    e.xclient.data.l[0] = on ? 1 : 0; e.xclient.data.l[1] = static_cast<long>(fs); e.xclient.data.l[3] = 1;
    XSendEvent(g_dpy, DefaultRootWindow(g_dpy), False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
    XFlush(g_dpy);
}

bool maximized() {
    if (!g_dpy || !g_win) return false;
    const Atom st = XInternAtom(g_dpy, "_NET_WM_STATE", False), mv = XInternAtom(g_dpy, "_NET_WM_STATE_MAXIMIZED_VERT", False);
    Atom type; int fmt; unsigned long n = 0, after = 0; unsigned char* data = nullptr;
    bool r = false;
    if (XGetWindowProperty(g_dpy, g_win, st, 0, 64, False, XA_ATOM, &type, &fmt, &n, &after, &data) == Success && data) {
        const Atom* a = reinterpret_cast<const Atom*>(data);
        for (unsigned long i = 0; i < n; ++i) if (a[i] == mv) r = true;
        XFree(data);
    }
    return r;
}

void destroy_window() {
    if (!g_dpy) return;
    if (g_xic) XDestroyIC(g_xic);
    if (g_xim) XCloseIM(g_xim);
    if (g_win) XDestroyWindow(g_dpy, g_win);
    XCloseDisplay(g_dpy);
    g_dpy = nullptr; g_win = 0;
}
}  // namespace f3v_posix
