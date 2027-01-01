// Saida de som: Windows = waveOut (winmm); v22.3: Linux = ALSA carregado em tempo de execucao (dlopen de libasound.so.2: nada a instalar
// para compilar; sem a biblioteca o jogo roda mudo e avisa no log). O mixer (audio_mix) e o mesmo nos dois.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#else
#include <dlfcn.h>
#if defined(__ANDROID__)
#include <windows.h>            // v23: posix/windows.h (f3v_posix::app_paused: o som para com o app no fundo)
#endif
#endif

#include "audio.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace f3v {

namespace {
constexpr int kBuffers = 4;
constexpr int kFrames = 1024;        // ~23 ms por buffer: clique responde rapido, sem falhas
std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a'); return s; }
std::string strip_ext(const std::string& s) { const std::size_t d = s.find_last_of('.'); return (d != std::string::npos && lower(s.substr(d)) == ".wav") ? s.substr(0, d) : s; }
}  // namespace

#ifdef _WIN32
bool Audio::init(Loader loader, Log* log) {
    shutdown();
    loader_ = std::move(loader);
    log_ = log;
    WAVEFORMATEX wf;
    std::memset(&wf, 0, sizeof wf);
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = kMixRate;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4;
    wf.nAvgBytesPerSec = kMixRate * 4;
    HANDLE ev = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    HWAVEOUT dev = nullptr;
    const MMRESULT r = waveOutOpen(&dev, WAVE_MAPPER, &wf, reinterpret_cast<DWORD_PTR>(ev), 0, CALLBACK_EVENT);
    if (r != MMSYSERR_NOERROR) {
        CloseHandle(ev);
        if (log_) log_->linef("som: waveOutOpen falhou (codigo %u): jogo sem som", static_cast<unsigned>(r));
        return false;
    }
    dev_ = dev;
    event_ = ev;
    stop_ = false;
    running_ = true;
    th_ = std::thread([this]() { run(); });
    if (log_) log_->line("som: mixer proprio 44100 Hz estereo (waveOut, 4 x 23 ms)");
    return true;
}

void Audio::run() {
    HWAVEOUT dev = static_cast<HWAVEOUT>(dev_);
    std::vector<std::int16_t> mem(static_cast<std::size_t>(kBuffers) * kFrames * 2, 0);
    WAVEHDR hdr[kBuffers];
    for (int i = 0; i < kBuffers; ++i) {
        std::memset(&hdr[i], 0, sizeof(WAVEHDR));
        hdr[i].lpData = reinterpret_cast<LPSTR>(mem.data() + static_cast<std::size_t>(i) * kFrames * 2);
        hdr[i].dwBufferLength = kFrames * 4;
        waveOutPrepareHeader(dev, &hdr[i], sizeof(WAVEHDR));
        mixer_.mix(reinterpret_cast<std::int16_t*>(hdr[i].lpData), kFrames);
        waveOutWrite(dev, &hdr[i], sizeof(WAVEHDR));
    }
    while (!stop_) {
        WaitForSingleObject(static_cast<HANDLE>(event_), 50);
        for (int i = 0; i < kBuffers; ++i) {
            if (!(hdr[i].dwFlags & WHDR_DONE) || stop_) continue;
            mixer_.mix(reinterpret_cast<std::int16_t*>(hdr[i].lpData), kFrames);
            waveOutWrite(dev, &hdr[i], sizeof(WAVEHDR));
        }
    }
    waveOutReset(dev);
    for (int i = 0; i < kBuffers; ++i) waveOutUnprepareHeader(dev, &hdr[i], sizeof(WAVEHDR));
}

void Audio::shutdown() {
    if (!running_) return;
    stop_ = true;
    if (event_) SetEvent(static_cast<HANDLE>(event_));
    if (th_.joinable()) th_.join();
    waveOutClose(static_cast<HWAVEOUT>(dev_));
    CloseHandle(static_cast<HANDLE>(event_));
    dev_ = event_ = nullptr;
    running_ = false;
}

#elif defined(__ANDROID__)
// ---- v22.3: Android: AAudio por dlopen (libaaudio.so, Android 8+); sem ela (Android 7) o jogo roda mudo e avisa no log
namespace {
struct AAud {
    void* lib = nullptr;
    int (*create_builder)(void**) = nullptr;
    void (*set_format)(void*, int) = nullptr;
    void (*set_channels)(void*, int) = nullptr;
    void (*set_rate)(void*, int) = nullptr;
    void (*set_perf)(void*, int) = nullptr;
    int (*open)(void*, void**) = nullptr;
    int (*del_builder)(void*) = nullptr;
    int (*start)(void*) = nullptr;
    int (*stop)(void*) = nullptr;
    int (*close)(void*) = nullptr;
    long (*write)(void*, const void*, int, long long) = nullptr;
    bool load() {
        if (lib) return true;
        lib = dlopen("libaaudio.so", RTLD_NOW);
        if (!lib) return false;
        create_builder = reinterpret_cast<decltype(create_builder)>(dlsym(lib, "AAudio_createStreamBuilder"));
        set_format = reinterpret_cast<decltype(set_format)>(dlsym(lib, "AAudioStreamBuilder_setFormat"));
        set_channels = reinterpret_cast<decltype(set_channels)>(dlsym(lib, "AAudioStreamBuilder_setChannelCount"));
        set_rate = reinterpret_cast<decltype(set_rate)>(dlsym(lib, "AAudioStreamBuilder_setSampleRate"));
        set_perf = reinterpret_cast<decltype(set_perf)>(dlsym(lib, "AAudioStreamBuilder_setPerformanceMode"));
        open = reinterpret_cast<decltype(open)>(dlsym(lib, "AAudioStreamBuilder_openStream"));
        del_builder = reinterpret_cast<decltype(del_builder)>(dlsym(lib, "AAudioStreamBuilder_delete"));
        start = reinterpret_cast<decltype(start)>(dlsym(lib, "AAudioStream_requestStart"));
        stop = reinterpret_cast<decltype(stop)>(dlsym(lib, "AAudioStream_requestStop"));
        close = reinterpret_cast<decltype(close)>(dlsym(lib, "AAudioStream_close"));
        write = reinterpret_cast<decltype(write)>(dlsym(lib, "AAudioStream_write"));
        return create_builder && set_format && set_channels && set_rate && open && start && close && write;
    }
} g_aa;
}  // namespace

// abre o fluxo de saida (44100 Hz estereo int16, baixa latencia); nullptr se falhar
void* open_aaudio(Log* log) {
    void* b = nullptr;
    if (g_aa.create_builder(&b) != 0 || !b) { if (log) log->line("som: AAudio_createStreamBuilder falhou"); return nullptr; }
    g_aa.set_format(b, 1 /*AAUDIO_FORMAT_PCM_I16*/); g_aa.set_channels(b, 2); g_aa.set_rate(b, kMixRate);
    if (g_aa.set_perf) g_aa.set_perf(b, 12 /*AAUDIO_PERFORMANCE_MODE_LOW_LATENCY*/);
    void* st = nullptr;
    const int r = g_aa.open(b, &st);
    if (g_aa.del_builder) g_aa.del_builder(b);
    if (r != 0 || !st) { if (log) log->linef("som: AAudioStreamBuilder_openStream falhou (%d)", r); return nullptr; }
    g_aa.start(st);
    return st;
}

bool Audio::init(Loader loader, Log* log) {
    shutdown();
    loader_ = std::move(loader);
    log_ = log;
    if (!g_aa.load()) { if (log_) log_->line("som: AAudio (libaaudio.so) nao existe neste Android: jogo sem som"); return false; }
    void* st = open_aaudio(log_);
    if (!st) { if (log_) log_->line("som: jogo sem som"); return false; }
    dev_ = st;
    stop_ = false;
    running_ = true;
    th_ = std::thread([this]() { run(); });
    if (log_) log_->line("som: mixer proprio 44100 Hz estereo (AAudio)");
    return true;
}
// v23: (1) app no fundo (onPause): para o fluxo e nao mistura; volta no onResume. (2) fluxo desconectado (fone ligado/desligado,
// Bluetooth: AAUDIO_ERROR_DISCONNECTED) ou qualquer erro de escrita: fecha e abre de novo, em vez de ficar mudo para sempre.
void Audio::run() {
    std::vector<std::int16_t> buf(static_cast<std::size_t>(kFrames) * 2, 0);
    bool paused = false;
    int fails = 0;
    while (!stop_) {
        if (f3v_posix::app_paused()) {
            if (!paused) { paused = true; if (dev_ && g_aa.stop) g_aa.stop(dev_); if (log_) log_->line("som: app no fundo, som parado"); }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
        if (paused) { paused = false; if (dev_) g_aa.start(dev_); if (log_) log_->line("som: app de volta, som religado"); }
        if (!dev_) {
            dev_ = open_aaudio(log_);
            if (!dev_) { std::this_thread::sleep_for(std::chrono::milliseconds(500)); continue; }
            if (log_) log_->line("som: fluxo AAudio reaberto");
        }
        mixer_.mix(buf.data(), kFrames);
        const long w = g_aa.write(dev_, buf.data(), kFrames, 200000000ll);
        if (w < 0) {
            if (log_ && fails == 0) log_->linef("som: AAudioStream_write falhou (%ld%s): reabrindo o fluxo", w, w == -899 ? ", desconectado" : "");
            ++fails;
            if (g_aa.stop) g_aa.stop(dev_);
            g_aa.close(dev_);
            dev_ = nullptr;
            std::this_thread::sleep_for(std::chrono::milliseconds(fails > 5 ? 500 : 50));
        } else fails = 0;
    }
}
void Audio::shutdown() {
    if (!running_) return;
    stop_ = true;
    if (th_.joinable()) th_.join();
    if (dev_) { if (g_aa.stop) g_aa.stop(dev_); g_aa.close(dev_); }
    dev_ = nullptr;
    running_ = false;
}
#else
// ---- Linux: ALSA por dlopen (so as 8 funcoes usadas; assinaturas da API publica da alsa-lib)
namespace {
struct Alsa {
    void* lib = nullptr;
    int (*open)(void**, const char*, int, int) = nullptr;
    int (*set_params)(void*, int, int, unsigned, unsigned, int, unsigned) = nullptr;
    long (*writei)(void*, const void*, unsigned long) = nullptr;
    int (*recover)(void*, int, int) = nullptr;
    int (*drain)(void*) = nullptr;
    int (*close)(void*) = nullptr;
    const char* (*strerror)(int) = nullptr;
    bool load() {
        if (lib) return true;
        lib = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
        if (!lib) return false;
        open = reinterpret_cast<decltype(open)>(dlsym(lib, "snd_pcm_open"));
        set_params = reinterpret_cast<decltype(set_params)>(dlsym(lib, "snd_pcm_set_params"));
        writei = reinterpret_cast<decltype(writei)>(dlsym(lib, "snd_pcm_writei"));
        recover = reinterpret_cast<decltype(recover)>(dlsym(lib, "snd_pcm_recover"));
        drain = reinterpret_cast<decltype(drain)>(dlsym(lib, "snd_pcm_drop"));
        close = reinterpret_cast<decltype(close)>(dlsym(lib, "snd_pcm_close"));
        strerror = reinterpret_cast<decltype(strerror)>(dlsym(lib, "snd_strerror"));
        return open && set_params && writei && recover && close;
    }
} g_alsa;
// v23: se o ALSA nao abrir (sistema so com PulseAudio/PipeWire sem o plugin do ALSA), a API "simple" do PulseAudio, tambem por dlopen
struct PaSpec { int format; std::uint32_t rate; std::uint8_t channels; };
struct Pulse {
    void* lib = nullptr;
    void* (*s_new)(const char*, const char*, int, const char*, const char*, const PaSpec*, const void*, const void*, int*) = nullptr;
    int (*s_write)(void*, const void*, std::size_t, int*) = nullptr;
    void (*s_free)(void*) = nullptr;
    const char* (*s_err)(int) = nullptr;
    bool load() {
        if (lib) return true;
        lib = dlopen("libpulse-simple.so.0", RTLD_NOW | RTLD_LOCAL);
        if (!lib) return false;
        s_new = reinterpret_cast<decltype(s_new)>(dlsym(lib, "pa_simple_new"));
        s_write = reinterpret_cast<decltype(s_write)>(dlsym(lib, "pa_simple_write"));
        s_free = reinterpret_cast<decltype(s_free)>(dlsym(lib, "pa_simple_free"));
        void* pl = dlopen("libpulse.so.0", RTLD_NOW | RTLD_LOCAL);
        if (pl) s_err = reinterpret_cast<decltype(s_err)>(dlsym(pl, "pa_strerror"));
        return s_new && s_write && s_free;
    }
} g_pulse;
bool g_use_pulse = false;
// v23: F3VB_AUDIO_WAV=<arquivo>: grava o que o mixer toca num .wav, no ritmo do relogio (para ouvir/analisar o som sem placa).
// Limite de 10 minutos (50 MB) para nunca encher o disco.
std::FILE* g_wav = nullptr;
std::uint32_t g_wav_bytes = 0;
void wav_header(std::FILE* f, std::uint32_t data) {
    auto u32 = [f](std::uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [f](std::uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fseek(f, 0, SEEK_SET);
    std::fwrite("RIFF", 1, 4, f); u32(36 + data); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2); u32(kMixRate); u32(kMixRate * 4); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(data);
}
}  // namespace

bool Audio::init(Loader loader, Log* log) {
    shutdown();
    loader_ = std::move(loader);
    log_ = log;
    if (const char* ns = std::getenv("F3VB_NOSOUND")) if (*ns == '1') { if (log_) log_->line("som: desligado (F3VB_NOSOUND=1)"); return false; }
    g_use_pulse = false;
    if (const char* wf = std::getenv("F3VB_AUDIO_WAV")) if (*wf) {
        g_wav = std::fopen(wf, "wb");
        if (g_wav) {
            wav_header(g_wav, 0);
            g_wav_bytes = 0;
            dev_ = g_wav;
            stop_ = false;
            running_ = true;
            th_ = std::thread([this]() { run(); });
            if (log_) log_->linef("som: mixer proprio 44100 Hz estereo -> gravando em %s (F3VB_AUDIO_WAV)", wf);
            return true;
        }
    }
    std::string why;
    void* pcm = nullptr;
    if (!g_alsa.load()) why = "libasound.so.2 (ALSA) nao encontrada";
    else {
        int r = g_alsa.open(&pcm, "default", 0 /*SND_PCM_STREAM_PLAYBACK*/, 0);
        if (r < 0 || !pcm) { why = std::string("snd_pcm_open falhou (") + (g_alsa.strerror ? g_alsa.strerror(r) : "?") + ")"; pcm = nullptr; }
        // SND_PCM_FORMAT_S16_LE = 2, SND_PCM_ACCESS_RW_INTERLEAVED = 3, 2 canais, 44100 Hz, reamostrar, ~70 ms de latencia
        else if ((r = g_alsa.set_params(pcm, 2, 3, 2, kMixRate, 1, 70000)) < 0) {
            why = std::string("snd_pcm_set_params falhou (") + (g_alsa.strerror ? g_alsa.strerror(r) : "?") + ")";
            g_alsa.close(pcm); pcm = nullptr;
        }
    }
    if (!pcm) {                                                     // v23: tenta o PulseAudio (tambem atende no PipeWire)
        if (g_pulse.load()) {
            const PaSpec ss{3 /*PA_SAMPLE_S16LE*/, static_cast<std::uint32_t>(kMixRate), 2};
            int e = 0;
            pcm = g_pulse.s_new(nullptr, "F3VB Engine", 1 /*PA_STREAM_PLAYBACK*/, nullptr, "game", &ss, nullptr, nullptr, &e);
            if (pcm) { g_use_pulse = true; if (log_) log_->linef("som: ALSA nao serviu (%s): uso o PulseAudio", why.c_str()); }
            else why += std::string("; PulseAudio: ") + (g_pulse.s_err ? g_pulse.s_err(e) : "pa_simple_new falhou");
        } else why += "; libpulse-simple.so.0 nao encontrada";
    }
    if (!pcm) { if (log_) log_->linef("som: %s: jogo sem som", why.c_str()); return false; }
    dev_ = pcm;
    stop_ = false;
    running_ = true;
    th_ = std::thread([this]() { run(); });
    if (log_) log_->line(g_use_pulse ? "som: mixer proprio 44100 Hz estereo (PulseAudio)" : "som: mixer proprio 44100 Hz estereo (ALSA, blocos de 23 ms)");
    return true;
}

void Audio::run() {
    std::vector<std::int16_t> buf(static_cast<std::size_t>(kFrames) * 2, 0);
    while (!stop_) {
        if (g_wav) {                                                // gravacao: no ritmo do relogio
            static auto t0 = std::chrono::steady_clock::now();
            static std::uint64_t frames = 0;
            const auto due = t0 + std::chrono::microseconds(frames * 1000000ull / kMixRate);
            std::this_thread::sleep_until(due);
            mixer_.mix(buf.data(), kFrames);
            frames += kFrames;
            if (g_wav_bytes < 50u * 1024u * 1024u) { std::fwrite(buf.data(), 2, buf.size(), g_wav); g_wav_bytes += static_cast<std::uint32_t>(buf.size() * 2); }
            continue;
        }
        mixer_.mix(buf.data(), kFrames);
        if (g_use_pulse) {                                          // bloqueia ate caber (o ritmo vem do servidor)
            int e = 0;
            if (g_pulse.s_write(dev_, buf.data(), buf.size() * sizeof(std::int16_t), &e) < 0) std::this_thread::sleep_for(std::chrono::milliseconds(20));
            continue;
        }
        long left = kFrames; const std::int16_t* p = buf.data();
        while (left > 0 && !stop_) {
            const long w = g_alsa.writei(dev_, p, static_cast<unsigned long>(left));
            if (w < 0) { if (g_alsa.recover(dev_, static_cast<int>(w), 1) < 0) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); break; } continue; }
            left -= w; p += w * 2;
        }
    }
}

void Audio::shutdown() {
    if (!running_) return;
    stop_ = true;
    if (th_.joinable()) th_.join();
    if (g_wav) { wav_header(g_wav, g_wav_bytes); std::fclose(g_wav); g_wav = nullptr; }
    else if (g_use_pulse) g_pulse.s_free(dev_);
    else { if (g_alsa.drain) g_alsa.drain(dev_); g_alsa.close(dev_); }
    dev_ = nullptr;
    running_ = false;
}
#endif

std::shared_ptr<const Sound> Audio::get(const std::string& name_in) {
    const std::string name = strip_ext(name_in);
    if (name.empty()) return nullptr;                       // v23.4: musica sem laco (final da peca) pedia o som "" e o log dizia "som : nao existe na demo"
    const std::string key = lower(name);
    const auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    std::shared_ptr<const Sound> s;
    std::vector<std::uint8_t> data;
    if (loader_ && loader_(name, data)) {
        auto snd = std::make_shared<Sound>();
        std::string err;
        if (decode_wav(data.data(), data.size(), *snd, err)) s = snd;
        else if (log_) log_->linef("som %s: %s", name.c_str(), err.c_str());
    } else if (log_) log_->linef("som %s: nao existe na demo", name.c_str());
    cache_[key] = s;
    return s;
}

void Audio::sfx(const std::string& name, float volume) { if (running_) if (auto s = get(name)) mixer_.play(s, volume); }

void Audio::music(const std::vector<std::string>& intro, const std::string& loop) {
    if (!running_) return;
    std::vector<std::shared_ptr<const Sound>> seq;
    for (const std::string& n : intro) seq.push_back(get(n));
    mixer_.set_music(std::move(seq), get(loop));
}

void Audio::ambient(const std::string& name) { if (running_) mixer_.set_ambient(get(name)); }

}  // namespace f3v
