// v22.3: "windows.h" do F3VB para Linux (e qualquer POSIX). NAO e o Windows: e so o pedaco pequeno da API do Win32 que o jogo usa
// fora da janela (tipos, constantes de mensagens/teclas, relogio, conversao de texto, caminhos largos). A janela de verdade, o OpenGL,
// o teclado e o mouse ficam em game_platform_x11.inc (X11 + GLX), que entrega os eventos ao MESMO wnd_proc do Windows como mensagens
// WM_*. Assim o jogo (game_main.cpp) e um so para os dois sistemas: a camada do sistema fica separada do jogo.
// So entra no build Linux (CMake: include_directories(src/posix) quando NOT WIN32). Sem bibliotecas de fora.
#pragma once
#ifndef _WIN32
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include <cwchar>

#define WINAPI
#define CALLBACK
#ifndef APIENTRY
#define APIENTRY
#endif
#define WINGDIAPI
#define MAX_PATH 4096
#define TRUE 1
#define FALSE 0

typedef int BOOL;
typedef unsigned int UINT;
typedef std::uint32_t DWORD;
typedef unsigned short WORD;
typedef long LONG;
typedef std::uintptr_t WPARAM;
typedef std::intptr_t LPARAM;
typedef std::intptr_t LRESULT;
typedef std::intptr_t LONG_PTR;
typedef void* HWND;
typedef void* HDC;
typedef void* HGLRC;
typedef void* HINSTANCE;
typedef void* HANDLE;
typedef void* HMODULE;
typedef const wchar_t* LPCWSTR;
typedef char* LPSTR;
struct POINT { LONG x, y; };
struct RECT { LONG left, top, right, bottom; };
struct SYSTEMTIME { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; };
union LARGE_INTEGER { long long QuadPart; };

#define LOWORD(l) (static_cast<WORD>(static_cast<std::uintptr_t>(l) & 0xffff))
#define HIWORD(l) (static_cast<WORD>((static_cast<std::uintptr_t>(l) >> 16) & 0xffff))
#define MAKELPARAM(lo, hi) (static_cast<LPARAM>(static_cast<std::uint32_t>((static_cast<std::uint32_t>(lo) & 0xffff) | ((static_cast<std::uint32_t>(hi) & 0xffff) << 16))))

// mensagens (os mesmos numeros do Win32)
#define WM_DESTROY 0x0002
#define WM_SIZE 0x0005
#define WM_CLOSE 0x0010
#define WM_QUIT 0x0012
#define WM_SETCURSOR 0x0020
#define WM_KEYDOWN 0x0100
#define WM_KEYUP 0x0101
#define WM_CHAR 0x0102
#define WM_SYSKEYDOWN 0x0104
#define WM_MOUSEMOVE 0x0200
#define WM_LBUTTONDOWN 0x0201
#define WM_LBUTTONUP 0x0202
#define WM_RBUTTONDOWN 0x0204
#define WM_RBUTTONUP 0x0205
#define WM_MBUTTONDOWN 0x0207
#define WM_MBUTTONUP 0x0208
#define WM_MOUSEWHEEL 0x020A
#define HTCLIENT 1

// teclas virtuais (Win32)
#define VK_BACK 0x08
#define VK_TAB 0x09
#define VK_RETURN 0x0D
#define VK_SHIFT 0x10
#define VK_CONTROL 0x11
#define VK_MENU 0x12
#define VK_ESCAPE 0x1B
#define VK_SPACE 0x20
#define VK_PRIOR 0x21
#define VK_NEXT 0x22
#define VK_END 0x23
#define VK_HOME 0x24
#define VK_LEFT 0x25
#define VK_UP 0x26
#define VK_RIGHT 0x27
#define VK_DOWN 0x28
#define VK_DELETE 0x2E
#define VK_NUMPAD0 0x60
#define VK_NUMPAD1 0x61
#define VK_NUMPAD2 0x62
#define VK_NUMPAD3 0x63
#define VK_NUMPAD4 0x64
#define VK_NUMPAD5 0x65
#define VK_NUMPAD6 0x66
#define VK_NUMPAD7 0x67
#define VK_NUMPAD8 0x68
#define VK_NUMPAD9 0x69
#define VK_F1 0x70
#define VK_F2 0x71
#define VK_F3 0x72
#define VK_F4 0x73
#define VK_F5 0x74
#define VK_F6 0x75
#define VK_F7 0x76
#define VK_F8 0x77
#define VK_F9 0x78
#define VK_F10 0x79
#define VK_F11 0x7A
#define VK_F12 0x7B

// caixas de mensagem
#define MB_OK 0x0
#define MB_YESNO 0x4
#define MB_ICONERROR 0x10
#define MB_ICONWARNING 0x30
#define MB_ICONINFORMATION 0x40
#define IDOK 1
#define IDYES 6
#define IDNO 7
#define SW_SHOWMAXIMIZED 3
#define CP_UTF8 65001

namespace f3v_posix {
// estado do teclado (preenchido pela camada X11): 0x8000 = apertada
extern unsigned char g_keys[256];
// a camada X11 trata o fechar (PostMessageW(WM_CLOSE)) e o fim do laco (PostQuitMessage)
void post_close();
void post_quit();
void swap_buffers();
int message_box(const std::string& utf8_text, const std::string& utf8_title, unsigned flags);
// v22.3: janela do jogo no Linux (platform_x11.cpp, X11) e no Android (platform_android.cpp, ANativeWindow).
// v23.6: sem OpenGL: a janela e so a superficie do Vulkan (sem GLX/EGL).
using WndProc = LRESULT (*)(HWND, UINT, WPARAM, LPARAM);
bool create_window(int w, int h, const std::string& utf8_title, int want_msaa, int& got_msaa, bool maximized, std::string& err);
void* x11_display();                       // v23.1: Display* e Window da janela (superficie do Vulkan)
unsigned long x11_window();
void* android_window();                    // v23.1: ANativeWindow* atual (Vulkan; null com o app no fundo)
unsigned android_window_generation();      // v23.1: muda quando a janela do Android e trocada (refazer a swapchain)
void show_system_cursor(bool on);         // v23.4: a seta do sistema (tela Setup) ou o cursor do jogo (invisivel no sistema)
bool pump_events(WndProc proc);            // entrega os eventos do X11 ao wnd_proc como mensagens WM_*; false = fechar
void set_fullscreen(bool on);
bool maximized();
bool focused();
void client_size(int& w, int& h);
void destroy_window();
void show_keyboard(bool on);               // v22.4: teclado virtual (Android); no X11 nao faz nada
bool storage_access();                     // v22.4.1: o app pode ler/gravar os arquivos do aparelho? (Android; X11: sempre)
void request_storage_access();             // v22.4.1: pede o acesso (Android 11+: tela "acesso a todos os arquivos"; 6..10: permissoes)
void set_touch_hook(bool (*fn)(int id, int phase, float x, float y));   // v24 (so no Android): controles virtuais
std::string app_files_dir();               // v22.4.1: pasta do app sempre acessivel (Android: externalDataPath; X11: "")
bool app_paused();                         // v23: Android: o app foi para o fundo (onPause) -> o som para; X11: sempre false
}  // namespace f3v_posix
inline HWND GetForegroundWindow() { return f3v_posix::focused() ? reinterpret_cast<HWND>(1) : nullptr; }

inline DWORD GetTickCount() { timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return static_cast<DWORD>(static_cast<unsigned long long>(ts.tv_sec) * 1000ull + static_cast<unsigned long long>(ts.tv_nsec / 1000000)); }
inline void Sleep(DWORD ms) { usleep(static_cast<useconds_t>(ms) * 1000u); }
inline void GetLocalTime(SYSTEMTIME* st) {
    timeval tv; gettimeofday(&tv, nullptr);
    const std::time_t t = tv.tv_sec; std::tm lt{}; localtime_r(&t, &lt);
    st->wYear = static_cast<WORD>(lt.tm_year + 1900); st->wMonth = static_cast<WORD>(lt.tm_mon + 1); st->wDayOfWeek = static_cast<WORD>(lt.tm_wday);
    st->wDay = static_cast<WORD>(lt.tm_mday); st->wHour = static_cast<WORD>(lt.tm_hour); st->wMinute = static_cast<WORD>(lt.tm_min); st->wSecond = static_cast<WORD>(lt.tm_sec);
    st->wMilliseconds = static_cast<WORD>(tv.tv_usec / 1000);
}
inline BOOL QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 1000000000ll; return TRUE; }
inline BOOL QueryPerformanceCounter(LARGE_INTEGER* c) { timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); c->QuadPart = static_cast<long long>(ts.tv_sec) * 1000000000ll + ts.tv_nsec; return TRUE; }
inline short GetKeyState(int vk) { return (vk >= 0 && vk < 256 && f3v_posix::g_keys[vk]) ? static_cast<short>(0x8000) : 0; }
inline short GetAsyncKeyState(int vk) { return GetKeyState(vk); }
inline HWND SetCapture(HWND h) { return h; }
inline HWND GetCapture() { return nullptr; }
inline BOOL ReleaseCapture() { return TRUE; }
inline void* SetCursor(void*) { return nullptr; }
inline void PostQuitMessage(int) { f3v_posix::post_quit(); }
inline BOOL PostMessageW(HWND, UINT msg, WPARAM, LPARAM) { if (msg == WM_CLOSE) f3v_posix::post_close(); return TRUE; }
inline LRESULT DefWindowProcW(HWND, UINT, WPARAM, LPARAM) { return 0; }
inline BOOL SwapBuffers(HDC) { f3v_posix::swap_buffers(); return TRUE; }
inline BOOL ScreenToClient(HWND, POINT*) { return TRUE; }
inline void* wglGetProcAddress(const char*) { return nullptr; }   // v23.6: sem contexto OpenGL (as funcoes vem da frente grafica)

// texto: cp1252 <-> UTF-16/32 (wchar_t de 4 bytes no Linux) e UTF-8
inline int MultiByteToWideChar(UINT cp, DWORD, const char* s, int n, wchar_t* out, int cap) {
    if (n < 0) n = static_cast<int>(std::strlen(s)) + 1;
    static const unsigned short k1252[32] = {0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D, 0x017D, 0x8F,
                                             0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178};
    int k = 0;
    for (int i = 0; i < n;) {
        unsigned c = static_cast<unsigned char>(s[i]);
        unsigned w = c;
        if (cp == CP_UTF8) {
            if (c < 0x80) { ++i; }
            else if ((c >> 5) == 6 && i + 1 < n) { w = ((c & 31u) << 6) | (static_cast<unsigned char>(s[i + 1]) & 63u); i += 2; }
            else if ((c >> 4) == 14 && i + 2 < n) { w = ((c & 15u) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 63u) << 6) | (static_cast<unsigned char>(s[i + 2]) & 63u); i += 3; }
            else if ((c >> 3) == 30 && i + 3 < n) { w = ((c & 7u) << 18) | ((static_cast<unsigned char>(s[i + 1]) & 63u) << 12) | ((static_cast<unsigned char>(s[i + 2]) & 63u) << 6) | (static_cast<unsigned char>(s[i + 3]) & 63u); i += 4; }
            else { w = 0xFFFD; ++i; }
        } else { if (c >= 0x80 && c < 0xA0) w = k1252[c - 0x80]; ++i; }
        if (out && k < cap) out[k] = static_cast<wchar_t>(w);
        ++k;
    }
    return k;
}
inline int WideCharToMultiByte(UINT cp, DWORD, const wchar_t* w, int n, char* out, int cap, const char*, BOOL*) {
    if (n < 0) n = static_cast<int>(std::wcslen(w)) + 1;
    int k = 0;
    auto put = [&](unsigned char b) { if (out && k < cap) out[k] = static_cast<char>(b); ++k; };
    for (int i = 0; i < n; ++i) {
        const unsigned c = static_cast<unsigned>(w[i]);
        if (cp == CP_UTF8) {
            if (c < 0x80) put(static_cast<unsigned char>(c));
            else if (c < 0x800) { put(static_cast<unsigned char>(0xC0 | (c >> 6))); put(static_cast<unsigned char>(0x80 | (c & 63))); }
            else if (c < 0x10000) { put(static_cast<unsigned char>(0xE0 | (c >> 12))); put(static_cast<unsigned char>(0x80 | ((c >> 6) & 63))); put(static_cast<unsigned char>(0x80 | (c & 63))); }
            else { put(static_cast<unsigned char>(0xF0 | (c >> 18))); put(static_cast<unsigned char>(0x80 | ((c >> 12) & 63))); put(static_cast<unsigned char>(0x80 | ((c >> 6) & 63))); put(static_cast<unsigned char>(0x80 | (c & 63))); }
        } else put(static_cast<unsigned char>(c < 256 ? c : '?'));
    }
    return k;
}
// caminhos "largos" do Windows -> UTF-8 no Linux
inline std::string f3v_posix_narrow(const wchar_t* w) { std::string s; const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr); s.resize(static_cast<std::size_t>(n)); WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr); if (!s.empty() && s.back() == 0) s.pop_back(); return s; }
inline FILE* _wfopen(const wchar_t* path, const wchar_t* mode) { return std::fopen(f3v_posix_narrow(path).c_str(), f3v_posix_narrow(mode).c_str()); }
inline BOOL CreateDirectoryW(const wchar_t* path, void*) { return mkdir(f3v_posix_narrow(path).c_str(), 0755) == 0 || errno == EEXIST; }
inline BOOL DeleteFileW(const wchar_t* path) { return std::remove(f3v_posix_narrow(path).c_str()) == 0; }
inline DWORD GetTempPathA(DWORD n, char* out) { const char* t = std::getenv("TMPDIR"); std::snprintf(out, n, "%s/", t && *t ? t : "/tmp"); return static_cast<DWORD>(std::strlen(out)); }
inline int MessageBoxW(HWND, const wchar_t* text, const wchar_t* title, UINT flags) { return f3v_posix::message_box(f3v_posix_narrow(text), f3v_posix_narrow(title ? title : L""), flags); }
#endif
