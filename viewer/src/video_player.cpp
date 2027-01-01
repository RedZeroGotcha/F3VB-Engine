// v20: tocador dos videos Bink (ver video_player.h).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <GL/gl.h>

#include "video_player.h"
#include "bink/bink_decoder.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>

#include "video_f3v.h"
#include "win_platform.h"
#ifndef _WIN32
#include <csignal>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifndef GL_BGRA_EXT
#define GL_BGRA_EXT 0x80E1
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

namespace f3v {

#ifdef _WIN32
namespace {
bool read_all(HANDLE h, void* p, DWORD n) {
    std::uint8_t* b = static_cast<std::uint8_t*>(p);
    while (n) {
        DWORD r = 0;
        if (!ReadFile(h, b, n, &r, nullptr) || r == 0) return false;
        b += r; n -= r;
    }
    return true;
}
int pow2(int v) { int p = 1; while (p < v) p <<= 1; return p; }
}  // namespace

bool VideoPlayer::start(const std::string& helper, const std::string& demo, const std::string& movie, bool mute, std::string& err, void* hwnd, const std::string& log, bool waveout) {
    stop();
    finished_ = false;
    fresh_ = false;
    w_ = h_ = 0; nframes_ = 0; cur_ = 0; shown_ = 0;
    SECURITY_ATTRIBUTES sa;
    std::memset(&sa, 0, sizeof sa);
    sa.nLength = sizeof sa;
    sa.bInheritHandle = TRUE;
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 4 << 20)) { err = "CreatePipe falhou"; return false; }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si;
    std::memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi;
    std::memset(&pi, 0, sizeof pi);
    std::wstring cmd = L"\"" + widen(helper) + L"\" \"" + widen(demo) + L"\" \"" + widen(movie) + L"\"" + (mute ? L" --mudo" : L"");
    if (hwnd) cmd += L" --hwnd " + std::to_wstring(reinterpret_cast<std::uintptr_t>(hwnd));
    if (waveout) cmd += L" --waveout";
    if (!log.empty()) cmd += L" --log \"" + widen(log) + L"\"";
    std::vector<wchar_t> cbuf(cmd.begin(), cmd.end());
    cbuf.push_back(0);
    const BOOL ok = CreateProcessW(nullptr, cbuf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(wr);
    if (!ok) { CloseHandle(rd); err = "nao consegui abrir " + helper; return false; }
    CloseHandle(pi.hThread);
    proc_ = pi.hProcess;
    pipe_ = rd;
    // cabecalho (bloqueia pouco: o ajudante escreve logo depois de abrir o video)
    char magic[8];
    std::uint32_t head[5];
    if (!read_all(rd, magic, 8) || std::memcmp(magic, "F3VBVID1", 8) != 0 || !read_all(rd, head, sizeof head)) {
        DWORD code = 0;
        WaitForSingleObject(pi.hProcess, 2000);
        GetExitCodeProcess(pi.hProcess, &code);
        err = "o ajudante de video nao abriu " + movie + " (codigo " + std::to_string(code) + (code == 3 ? ": binkw32.dll nao esta na pasta da demo" : code == 5 ? ": BinkOpen falhou" : "") + ")";
        stop();
        return false;
    }
    w_ = static_cast<int>(head[0]); h_ = static_cast<int>(head[1]); nframes_ = head[2];
    latest_.assign(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_) * 4, 0);
    tmp_ = latest_;
    running_ = true;
    th_ = std::thread([this] { reader(); });
    return true;
}

void VideoPlayer::reader() {
    HANDLE rd = static_cast<HANDLE>(pipe_);
    std::uint32_t idx = 0;
    while (running_) {
        if (!read_all(rd, &idx, 4) || !read_all(rd, tmp_.data(), static_cast<DWORD>(tmp_.size()))) break;
        {
            std::lock_guard<std::mutex> l(m_);
            latest_.swap(tmp_);
            fresh_ = true;
        }
        ++shown_;                                   // v21: quadros que chegaram do ajudante
        cur_ = idx;
        if (nframes_ && idx + 1 >= nframes_) break;
    }
    finished_ = true;
}

void VideoPlayer::stop_helper() {
    running_ = false;
    if (proc_) { TerminateProcess(static_cast<HANDLE>(proc_), 0); }
    if (pipe_) { CloseHandle(static_cast<HANDLE>(pipe_)); pipe_ = nullptr; }      // desbloqueia o ReadFile da thread
    if (th_.joinable()) th_.join();
    if (proc_) { WaitForSingleObject(static_cast<HANDLE>(proc_), 2000); CloseHandle(static_cast<HANDLE>(proc_)); proc_ = nullptr; }
    finished_ = true;
}

#else
namespace {
// v22.3: Linux. Os videos sao Bink (.mve) e so a binkw32.dll da demo (32 bits, Windows) os decodifica: o ajudante F3VBVideo32.exe
// roda pelo wine, se o wine estiver instalado (opcional; sem ele os logos de abertura sao pulados e o log avisa).
bool read_all(int fd, void* p, std::size_t n) {
    std::uint8_t* b = static_cast<std::uint8_t*>(p);
    while (n) { const ssize_t r = ::read(fd, b, n); if (r <= 0) return false; b += r; n -= static_cast<std::size_t>(r); }
    return true;
}
int pow2(int v) { int p = 1; while (p < v) p <<= 1; return p; }
std::string find_wine() {
    if (const char* w = std::getenv("F3VB_WINE")) if (*w) return w;
    const char* path = std::getenv("PATH");
    std::string ps = path ? path : "/usr/bin:/bin";
    std::size_t a = 0;
    while (a <= ps.size()) { std::size_t b = ps.find(':', a); if (b == std::string::npos) b = ps.size(); const std::string c = ps.substr(a, b - a) + "/wine"; if (access(c.c_str(), X_OK) == 0) return c; a = b + 1; }
    return std::string();
}
}  // namespace

bool VideoPlayer::start(const std::string& helper, const std::string& demo, const std::string& movie, bool mute, std::string& err, void*, const std::string& log, bool waveout) {
    stop();
    finished_ = false; fresh_ = false;
    w_ = h_ = 0; nframes_ = 0; cur_ = 0; shown_ = 0;
    const std::string wine = find_wine();
    if (wine.empty()) { err = "videos Bink no Linux precisam do wine (o decodificador e a binkw32.dll de 32 bits da demo): sem wine, abertura pulada"; return false; }
    int fds[2];
    if (pipe(fds) != 0) { err = "pipe falhou"; return false; }
    const pid_t pid = fork();
    if (pid < 0) { ::close(fds[0]); ::close(fds[1]); err = "fork falhou"; return false; }
    if (pid == 0) {
        dup2(fds[1], 1); ::close(fds[0]); ::close(fds[1]);
        std::vector<std::string> a = {wine, helper, demo, movie};
        if (mute) a.push_back("--mudo");
        if (waveout) a.push_back("--waveout");
        if (!log.empty()) { a.push_back("--log"); a.push_back(log); }
        std::vector<char*> av; for (auto& x : a) av.push_back(x.data()); av.push_back(nullptr);
        setenv("WINEDEBUG", "-all", 0);
        execv(wine.c_str(), av.data());
        _exit(127);
    }
    ::close(fds[1]);
    proc_ = reinterpret_cast<void*>(static_cast<std::intptr_t>(pid));
    pipe_ = reinterpret_cast<void*>(static_cast<std::intptr_t>(fds[0] + 1));
    char magic[8];
    std::uint32_t head[5];
    if (!read_all(fds[0], magic, 8) || std::memcmp(magic, "F3VBVID1", 8) != 0 || !read_all(fds[0], head, sizeof head)) {
        err = "o ajudante de video (pelo wine) nao abriu " + movie;
        stop();
        return false;
    }
    w_ = static_cast<int>(head[0]); h_ = static_cast<int>(head[1]); nframes_ = head[2];
    latest_.assign(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_) * 4, 0);
    tmp_ = latest_;
    running_ = true;
    th_ = std::thread([this] { reader(); });
    return true;
}

void VideoPlayer::reader() {
    const int fd = static_cast<int>(reinterpret_cast<std::intptr_t>(pipe_)) - 1;
    std::uint32_t idx = 0;
    while (running_) {
        if (!read_all(fd, &idx, 4) || !read_all(fd, tmp_.data(), tmp_.size())) break;
        { std::lock_guard<std::mutex> l(m_); latest_.swap(tmp_); fresh_ = true; }
        ++shown_;
        cur_ = idx;
        if (nframes_ && idx + 1 >= nframes_) break;
    }
    finished_ = true;
}

void VideoPlayer::stop_helper() {
    running_ = false;
    const pid_t pid = static_cast<pid_t>(reinterpret_cast<std::intptr_t>(proc_));
    if (pid > 0) kill(pid, SIGTERM);
    if (pipe_) { ::close(static_cast<int>(reinterpret_cast<std::intptr_t>(pipe_)) - 1); pipe_ = nullptr; }
    if (th_.joinable()) th_.join();
    if (pid > 0) { int st = 0; waitpid(pid, &st, 0); proc_ = nullptr; }
    finished_ = true;
}

#endif

// ------------------------------------------------------------------------------------------------ v23: .f3v (todas as plataformas)
bool VideoPlayer::start_native(const std::string& f3v, std::string& err, std::function<double()> clock) {
    stop();
    finished_ = false; fresh_ = false;
    w_ = h_ = 0; nframes_ = 0; cur_ = 0; shown_ = 0;
    F3vReader probe;
    if (!probe.open(f3v, err)) return false;
    w_ = static_cast<int>(probe.header().width); h_ = static_cast<int>(probe.header().height); nframes_ = probe.header().frames;
    probe.close();
    latest_.assign(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_) * 4, 0);
    native_ = true;
    running_ = true;
    th_ = std::thread([this, f3v, clock] { native_loop(f3v, clock); });
    return true;
}

// v24.2: Bink direto da memoria. O arquivo ja foi conferido em start_bink
bool VideoPlayer::start_bink(std::shared_ptr<const std::vector<std::uint8_t>> data, std::string& err, std::function<double()> clock) {
    stop();
    finished_ = false; fresh_ = false;
    w_ = h_ = 0; nframes_ = 0; cur_ = 0; shown_ = 0;
    bink::File f; bink::Video v;
    if (!data || !f.open(*data, err) || !v.init(f.info(), err)) return false;
    w_ = static_cast<int>(f.info().width); h_ = static_cast<int>(f.info().height); nframes_ = f.info().frames;
    latest_.assign(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_) * 4, 0);
    release_gl();                                                  // o proximo video pode ter outro tamanho
    native_ = true; running_ = true;
    th_ = std::thread([this, data, clock] { bink_loop(data, clock); });
    return true;
}
void VideoPlayer::bink_loop(std::shared_ptr<const std::vector<std::uint8_t>> data, std::function<double()> clock) {
    bink::File f; bink::Video v; std::string err;
    if (!f.open(*data, err) || !v.init(f.info(), err)) { std::lock_guard<std::mutex> l(m_); err_ = err; finished_ = true; return; }
    const double fps = static_cast<double>(f.info().fps_num) / static_cast<double>(std::max<std::uint32_t>(1, f.info().fps_den));
    const auto t0 = std::chrono::steady_clock::now(); std::uint32_t next = 0; std::vector<std::uint8_t> frame;
    while (running_) {
        const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), au = clock ? clock() : -1.0;
        const double now = au >= 0 ? std::clamp(au, wall - 0.5, wall + 0.25) : wall;
        const std::uint32_t want = static_cast<std::uint32_t>(std::min<double>(now * fps, static_cast<double>(nframes_)));
        bool got = false;
        while (next < nframes_ && next <= want && running_) {      // atrasado: decodifica os do meio sem mostrar (cada um depende do anterior)
            const std::uint8_t *a = nullptr, *p = nullptr; std::size_t as = 0, ps = 0;
            if (f.packet(next, a, as, p, ps) && v.decode(p, ps, err)) got = true;      // quadro ruim: fica o anterior
            ++next;
        }
        if (got) {
            frame.resize(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_) * 4);
            yuv420_to_bgra(v.plane(0), v.stride(0), v.plane(1), v.plane(2), v.stride(1), w_, h_, frame.data());
            { std::lock_guard<std::mutex> l(m_); latest_.swap(frame); fresh_ = true; }
            ++shown_; cur_ = next - 1;
        }
        if (next >= nframes_ && now * fps >= static_cast<double>(nframes_)) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    finished_ = true;
}

// Mostra o quadro i quando o relogio passa de i / fps. O relogio e o audio do video (fica sincronizado com o som), limitado ao relogio
// do sistema (no maximo 0,5 s atras ou 0,25 s na frente): se o som atrasar, acabar antes ou correr demais, o video segue o tempo real. Atrasado? decodifica os quadros do meio sem mostrar (o .f3v
// e diferenca do anterior, entao precisa de todos), e mostra so o ultimo.
void VideoPlayer::native_loop(std::string path, std::function<double()> clock) {
    F3vReader r;
    std::string err;
    if (!r.open(path, err)) { std::lock_guard<std::mutex> l(m_); err_ = err; finished_ = true; return; }
    const double fps = static_cast<double>(r.header().fps_num) / static_cast<double>(r.header().fps_den);
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<std::uint8_t> frame;
    while (running_) {
        const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const double au = clock ? clock() : -1.0;
        // o audio manda (sincronia labial), mas preso a +-0,25..0,5 s do relogio: uma saida de som sem relogio de verdade (dispositivo
        // nulo, wine sem placa) mistura mais rapido que o tempo real e nao pode acelerar o video
        const double now = au >= 0 ? std::clamp(au, wall - 0.5, wall + 0.25) : wall;
        const std::uint32_t want = static_cast<std::uint32_t>(std::min<double>(now * fps, static_cast<double>(nframes_)));
        bool got = false;
        while (r.position() < nframes_ && r.position() <= want && running_) {
            if (!r.next_bgra(frame)) { std::lock_guard<std::mutex> l(m_); err_ = "quadro " + std::to_string(r.position()) + " do .f3v invalido"; running_ = false; break; }
            got = true;
        }
        if (got) {
            { std::lock_guard<std::mutex> l(m_); latest_.swap(frame); fresh_ = true; }
            ++shown_;
            cur_ = r.position() - 1;
        }
        if (r.position() >= nframes_ && now * fps >= static_cast<double>(nframes_)) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    finished_ = true;
}

void VideoPlayer::stop() {
    if (native_) {
        running_ = false;
        if (th_.joinable()) th_.join();
        native_ = false;
        finished_ = true;
        return;
    }
    stop_helper();
}

bool VideoPlayer::take_frame(std::vector<std::uint8_t>& out) {
    std::lock_guard<std::mutex> l(m_);
    if (!fresh_) return false;
    out = latest_;
    fresh_ = false;
    return true;
}

void VideoPlayer::draw(int win_w, int win_h, int ref_w, int ref_h) {
    if (w_ <= 0 || h_ <= 0) return;
    if (!tex_) {
        tex_w_ = pow2(w_); tex_h_ = pow2(h_);
        GLuint id = 0;
        glGenTextures(1, &id);
        tex_ = id;
        glBindTexture(GL_TEXTURE_2D, tex_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        std::vector<std::uint8_t> zero(static_cast<std::size_t>(tex_w_) * static_cast<std::size_t>(tex_h_) * 4, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex_w_, tex_h_, 0, GL_BGRA_EXT, GL_UNSIGNED_BYTE, zero.data());
    }
    glBindTexture(GL_TEXTURE_2D, tex_);
    {
        std::lock_guard<std::mutex> l(m_);
        if (fresh_) {
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w_, h_, GL_BGRA_EXT, GL_UNSIGNED_BYTE, latest_.data());
            fresh_ = false;
        }
    }
    // tela inteira, proporcao do video mantida (faixas pretas)
    const float sx = static_cast<float>(win_w) / static_cast<float>(std::max(w_, ref_w)), sy = static_cast<float>(win_h) / static_cast<float>(std::max(h_, ref_h));
    const float s = std::min(sx, sy);
    const float dw = static_cast<float>(w_) * s, dh = static_cast<float>(h_) * s;
    const float x0 = (static_cast<float>(win_w) - dw) * 0.5f, y0 = (static_cast<float>(win_h) - dh) * 0.5f;
    const float u1 = static_cast<float>(w_) / static_cast<float>(tex_w_), v1 = static_cast<float>(h_) / static_cast<float>(tex_h_);
    glViewport(0, 0, win_w, win_h);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, win_w, win_h, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisable(GL_DEPTH_TEST); glDisable(GL_LIGHTING); glDisable(GL_BLEND); glDisable(GL_FOG); glDisable(GL_ALPHA_TEST);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glColor4f(1, 1, 1, 1);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(x0, y0);
    glTexCoord2f(u1, 0); glVertex2f(x0 + dw, y0);
    glTexCoord2f(u1, v1); glVertex2f(x0 + dw, y0 + dh);
    glTexCoord2f(0, v1); glVertex2f(x0, y0 + dh);
    glEnd();
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_TEXTURE_2D);
}

void VideoPlayer::release_gl() {
    if (tex_) { GLuint id = tex_; glDeleteTextures(1, &id); tex_ = 0; }
}

}  // namespace f3v
