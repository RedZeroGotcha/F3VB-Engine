// v23: som do mundo, como o CSoundSystem/MapSound do F3.exe: "emissores" (instancias) que tocam um preset .psf (ou um .wav direto)
// num ponto do mapa, com volume pela distancia (FullSoundRadius/NoSoundRadius), pan pela direcao na tela, sorteio do .wav,
// volume/pitch aleatorios, intervalo entre repeticoes (Offset), limite de sons por grupo (.gsf MaxSounds) e ducking entre
// grupos (matriz do FO3.gls). Fontes dos emissores:
//   - instancias de som do mapa (EMSD -> AMB_WindBlowing.psf, AMB_CoyoteHowl.psf, AMB_ComputerBleeps.psf...), sempre em laco;
//     MapSoundSetActive dos scripts liga/desliga pelo nome
//   - efeitos .veg do tipo SOUND (PresetFile ou WAVFile; Looping): fogo, gerador, poeira, passos, armas, explosoes
//   - AttachSound / RemoveSound dos scripts
//   - sons soltos do jogo (passos, golpes) com one_shot
// Portavel: so usa Audio (mixer) e um leitor de texto.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "audio.h"
#include "sound_data.h"

namespace f3v {

class SoundScape {
public:
    // le um arquivo de texto da demo pelo nome com extensao ("AMB_WindBlowing.psf", "Sfx01.gsf", "FO3.gls")
    using TextLoader = std::function<bool(const std::string& file, std::string& text)>;
    enum Cat { SFX = 0, AMBIENT = 1, VOICE = 2 };

    void init(Audio* audio, TextLoader loader, Log* log);
    // nome: "X.psf" (preset) ou "X.wav" / "X" (um .wav sem preset: raios padrao 40/60). pos = nullptr: sem posicao (2D, volume cheio).
    int add(const std::string& name, const float* pos, bool loop, int cat, const std::string& tag = std::string(), float volume = 1.f);
    int one_shot(const std::string& name, const float* pos, int cat = SFX, float volume = 1.f) { return add(name, pos, false, cat, std::string(), volume); }
    void move(int id, const float pos[3]);
    void remove(int id);
    int set_active(const std::string& tag, bool on);        // MapSoundSetActive (pela etiqueta = nome da instancia); devolve quantos
    void clear();                                           // troca de mapa
    // listener = ouvido (foco da camera); right = eixo X da tela no mundo (para o pan)
    void update(float dt, const float listener[3], const float right[3]);

    const Psf* preset(const std::string& name);             // carregado e guardado (nullptr se nao existe)
    std::size_t emitters() const { return em_.size(); }
    std::size_t playing() const;
    std::size_t presets_loaded() const { return psf_.size(); }
    const Gls& groups() const { return gls_; }
    std::string describe(int id) const;                     // para o log/autoteste

private:
    struct Emitter {
        int id = 0;
        std::string tag, name;
        const Psf* psf = nullptr;
        bool has_pos = false, loop = false, active = true, started = false, dead = false, mixer_loop = false;
        float pos[3] = {0, 0, 0};
        int cat = SFX, voice = 0, seq = -1, group = -1;
        float wait = 0, volume = 1, pick_volume = 1, gain = 0;
    };
    void start_voice(Emitter& e, float gain, float pan);
    Audio* audio_ = nullptr;
    TextLoader loader_;
    Log* log_ = nullptr;
    std::map<std::string, std::unique_ptr<Psf>> psf_;       // nome minusculo sem extensao -> preset (nullptr = nao existe)
    std::vector<Gsf> gsf_;
    Gls gls_;
    std::vector<float> duck_;                               // ganho atual de cada grupo (ducking)
    std::vector<Emitter> em_;
    int next_ = 0;
    std::mt19937 rng_{20021113u};
    float rnd01() { return std::uniform_real_distribution<float>(0.f, 1.f)(rng_); }
};

}  // namespace f3v
