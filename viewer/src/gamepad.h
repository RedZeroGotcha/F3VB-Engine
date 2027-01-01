// v23.1: controle (gamepad) em todas as plataformas, num estado unico no formato do controle do Xbox:
//   Windows: XInput (xinput1_4.dll / xinput1_3.dll / xinput9_1_0.dll abertas na hora; controles do Xbox e os que imitam o XInput)
//   Linux:   evdev (/dev/input/event*: os controles que o kernel conhece - xpad, hid-playstation, hid-nintendo, hid-generic...), com
//            troca a quente (procura de novo a cada 2 s); F3VB_PAD_DEVICE=<caminho> usa um dispositivo/arquivo de eventos fixo (teste)
//   Android: eventos de controle da NativeActivity (AINPUT_SOURCE_GAMEPAD / JOYSTICK), entregues por pad_android_*()
// O jogo (game_main.cpp) transforma o estado em acoes do proprio jogo: cursor, clique, andar, atalhos do F3.ini original (ver docs).
#pragma once
#include <cstdint>
#include <string>

namespace f3v {

enum PadButton : std::uint32_t {
    PAD_A = 1u << 0, PAD_B = 1u << 1, PAD_X = 1u << 2, PAD_Y = 1u << 3,
    PAD_LB = 1u << 4, PAD_RB = 1u << 5, PAD_BACK = 1u << 6, PAD_START = 1u << 7,
    PAD_L3 = 1u << 8, PAD_R3 = 1u << 9,
    PAD_UP = 1u << 10, PAD_DOWN = 1u << 11, PAD_LEFT = 1u << 12, PAD_RIGHT = 1u << 13,
    PAD_GUIDE = 1u << 14,
};
constexpr int kPadButtons = 15;
const char* pad_button_name(int bit);         // "A", "B", ... (o nome do Xbox)

struct PadState {
    bool connected = false;
    float lx = 0, ly = 0, rx = 0, ry = 0;      // -1..1, y para CIMA positivo (como no XInput)
    float lt = 0, rt = 0;                      // 0..1
    std::uint32_t buttons = 0;                 // PadButton
    std::string name;                          // nome do controle (log e aviso na tela)
};

// le o controle (o primeiro conectado). Chamar uma vez por quadro.
void pad_poll(PadState& out);
void pad_shutdown();
// teste/autoteste: enquanto ligado, pad_poll devolve este estado (e nao le o aparelho)
void pad_inject(bool on, const PadState& s = PadState());

// zona morta radial com reescala (o que o stick da abaixo de dz vira 0; o resto vai de 0 a 1 sem salto)
void pad_deadzone(float& x, float& y, float dz);

#if defined(__ANDROID__)
// platform_android.cpp entrega os eventos do Android aqui (codigos AKEYCODE_* / eixos AMOTION_EVENT_AXIS_*)
void pad_android_key(int keycode, bool down, const char* device_name);
void pad_android_axes(float lx, float ly, float rx, float ry, float lt, float rt, float hat_x, float hat_y, const char* device_name);
bool pad_android_is_pad_key(int keycode);
#endif

#if !defined(_WIN32) && !defined(__ANDROID__)
// Linux (exposto para o teste): aplica um evento do evdev (type/code/value) ao estado, com as faixas dos eixos ja conhecidas
struct EvdevAxis { int min = -32768, max = 32767; };
struct EvdevMap {
    EvdevAxis abs[64];
    bool ps_layout = false;                    // false = xpad (BTN_X = X); true = gamepad.rst (BTN_NORTH = cima = Y)
};
void pad_evdev_apply(const EvdevMap& m, int type, int code, int value, PadState& s);
#endif

}  // namespace f3v
