// v22.3: win_platform.h para Linux/POSIX: caminhos UTF-8 direto, pasta do executavel por /proc/self/exe, argumentos do main, arquivo
// chave=valor (igual ao do Windows), vsync/anisotropico pelo GLX. Escolher a pasta da demo: sem dialogo nativo (nada de GTK/Qt):
// o F3VB pergunta no terminal se houver um, senao usa F3VB_DEMO_DIR / --demo / a pasta gravada no F3VB.ini.
#include "win_platform.h"

#include <GL/gl.h>                  // v23.1: o da frente grafica (gfx/include) no jogo
#include <climits>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <unistd.h>

namespace f3v {
namespace { std::vector<std::string> g_args; }

std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
    return w;
}
std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}
std::string exe_dir_utf8() {
    char b[PATH_MAX] = {0};
    const ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
    std::string s = n > 0 ? std::string(b, static_cast<std::size_t>(n)) : std::string(".");
    if (const char* ai = std::getenv("F3VB_HOME")) if (*ai) return ai;          // AppImage: pasta gravavel escolhida pelo AppRun
    const std::size_t p = s.find_last_of('/');
    return p == std::string::npos ? std::string(".") : s.substr(0, p);
}
void set_command_line(int argc, char** argv) { g_args.clear(); for (int i = 1; i < argc; ++i) g_args.push_back(argv[i]); }
std::vector<std::string> command_line_args() { return g_args; }
std::string env_utf8(const char* name) { const char* v = std::getenv(name); return v ? std::string(v) : std::string(); }

std::string pick_folder(HWND, const std::wstring& title, const std::string& start) {
    if (!isatty(0)) { std::fprintf(stderr, "F3VB: %s\n(rode com --demo <pasta> ou defina F3VB_DEMO_DIR)\n", narrow(title).c_str()); return std::string(); }
    std::printf("%s\n[%s] > ", narrow(title).c_str(), start.c_str());
    std::fflush(stdout);
    std::string line;
    if (!std::getline(std::cin, line)) return std::string();
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    return line.empty() ? start : line;
}

bool KeyValueFile::load(const std::string& path) {
    values.clear();
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::string text;
    char buf[4096];
    std::size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    std::fclose(f);
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) text.erase(0, 3);
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        while (!k.empty() && k.back() == ' ') k.pop_back();
        while (!v.empty() && v.front() == ' ') v.erase(v.begin());
        values[k] = v;
    }
    return true;
}
bool KeyValueFile::save(const std::string& path, const std::string& header) const {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fputs(header.c_str(), f);
    for (const auto& kv : values) std::fprintf(f, "%s=%s\r\n", kv.first.c_str(), kv.second.c_str());
    std::fclose(f);
    return true;
}
float KeyValueFile::getf(const std::string& k, float def) const {
    const auto it = values.find(k);
    if (it == values.end() || it->second.empty()) return def;
    return static_cast<float>(std::atof(it->second.c_str()));
}

}  // namespace f3v
