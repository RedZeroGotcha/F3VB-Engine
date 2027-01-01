// v24: controles virtuais na tela (Android; no PC com TouchControls=1 e o mouse): alavanca + TECLAS DO PC desenhadas com o mesmo nome e o
// mesmo codigo das teclas de verdade. Cada dedo segura um controle (andar e atirar ao mesmo tempo); o que nao cai num controle continua sendo o
// toque normal do jogo (clicar, arrastar, pinca).
//   VirtualKeys: 0 desligado | 1 alavanca + teclas principais | 2 teclado inteiro. O botao KEYS na tela troca na hora.
//   VirtualKeysSize 60..160 (%), VirtualKeysOpacity 20..100 (%), VirtualKeysSwap=1 troca os lados (alavanca na direita).
struct VKey { float x0, y0, x1, y1; int vk; std::string t, sub; bool hold; };
struct VPad {
    std::map<int, int> key;                                        // dedo -> tecla segurada
    int stick = -1; float sx = 0, sy = 0, x = 0, y = 0;            // dedo na alavanca, centro e desvio (-1..1, y para cima)
    bool open = false;                                             // teclado inteiro aberto pelo botao KEYS
} g_vpad;
constexpr int kVkKeys = 0x7F01;                                    // o proprio botao KEYS
int vpad_mode() { return A.touch ? static_cast<int>(setting("VirtualKeys", 1.f)) : 0; }
bool vpad_play() { return (A.mode == Mode::Game && !A.dlg_open && !A.esc_open && A.panel == 0 && !A.msg_open && !A.cont_open) || (A.mode == Mode::Tactics && A.ft && A.ft->playing() && A.ft->panel == ft::Game::NONE); }
float vpad_k() { return std::clamp(setting("VirtualKeysSize", 100.f) / 100.f, 0.5f, 1.8f); }
bool vpad_stick(float& cx, float& cy, float& r) {
    if (!vpad_mode() || !vpad_play() || g_vpad.open || (vpad_mode() == 2 && A.mode != Mode::Tactics)) return false;
    float x0, y0, x1, y1; A.gl->to_virtual(0, 0, x0, y0); A.gl->to_virtual(A.w, A.h, x1, y1);
    r = 78.f * vpad_k(); const bool swap = setting("VirtualKeysSwap", 0.f) > 0.5f;
    cx = swap ? x1 - r - 40.f : x0 + r + 40.f; cy = y1 - r - (A.mode == Mode::Tactics ? 150.f : 200.f);
    return true;
}
std::vector<VKey> vpad_keys() {
    std::vector<VKey> v; const int m = vpad_mode(); if (!m || A.mode == Mode::Video || !A.pending_map.empty()) return v;
    float x0, y0, x1, y1; A.gl->to_virtual(0, 0, x0, y0); A.gl->to_virtual(A.w, A.h, x1, y1); const float k = vpad_k(), g = 5.f * k;
    auto add = [&](float x, float y, float w, float h, int vk, const char* t, const char* sub, bool hold = false) { v.push_back({x, y, x + w, y + h, vk, t, sub, hold}); };
    const bool full = g_vpad.open || (m == 2 && vpad_play());
    if (vpad_play() || g_vpad.open) add(x0 + 8, y0 + 8, 62 * k, 34 * k, kVkKeys, "KEYS", "");
    if (full) {                                                    // teclado do PC
        static const char* rows[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
        const float w = std::min(58.f * k, (x1 - x0 - 24.f) / 14.f - g), h = 44.f * k; float y = y1 - 6 * (h + g) - 6;
        float x = x0 + 12; add(x, y, w * 1.2f, h, VK_ESCAPE, "Esc", ""); x += w * 1.2f + g;
        for (int i = 0; i < 9; ++i) { char t[4]; std::snprintf(t, sizeof t, "F%d", i + 1); add(x, y, w, h, VK_F1 + i, t, ""); x += w + g; }
        add(x, y, w * 1.3f, h, VK_BACK, "Bksp", ""); y += h + g;
        for (int r = 0; r < 4; ++r) { x = x0 + 12 + static_cast<float>(r) * 14 * k; for (const char* c = rows[r]; *c; ++c) { const char t[2] = {*c, 0}; add(x, y, w, h, *c, t, "", *c == 'W' || *c == 'A' || *c == 'S' || *c == 'D'); x += w + g; } if (r == 1) add(x, y, w * 1.4f, h, VK_TAB, "Tab", ""); if (r == 2) add(x, y, w * 1.6f, h, VK_RETURN, "Enter", ""); if (r == 3) { add(x, y, w * 1.4f, h, VK_SHIFT, "Shift", "", true); add(x + w * 1.4f + g, y, w * 1.3f, h, VK_CONTROL, "Ctrl", "", true); } y += h + g; }
        x = x0 + 12; add(x, y, w * 4.5f, h, VK_SPACE, "Space", ""); x += w * 4.5f + g; add(x, y, w * 1.3f, h, VK_HOME, "Home", ""); x += w * 1.3f + g;
        for (const auto& [vk, t] : {std::pair<int, const char*>{VK_LEFT, "<"}, {VK_UP, "^"}, {VK_DOWN, "v"}, {VK_RIGHT, ">"}}) { add(x, y, w, h, vk, t, "", true); x += w + g; }
        return v;
    }
    if (A.mode != Mode::Game || !vpad_play()) return v;
    // teclas principais do Van Buren, do lado do dedao (as mesmas do teclado)
    const bool swap = setting("VirtualKeysSwap", 0.f) > 0.5f; const float s = 58.f * k; const float ox = swap ? x0 + 14 : x1 - 14 - 3 * (s + g) + g, oy = y1 - 200.f - 4 * (s + g) + 30.f;
    static const struct { int c, r, vk; const char* t; const char* sub; bool hold; } K[] = {
        {0, 0, VK_ESCAPE, "Esc", "menu", false}, {1, 0, 'I', "I", "items", false}, {2, 0, 'P', "P", "pip-boy", false}, {0, 1, 'C', "C", "sheet", false}, {1, 1, 'F', "F", "1st person", false}, {2, 1, VK_HOME, "Home", "camera", false},
        {0, 2, VK_F5, "F5", "save", false}, {1, 2, VK_F9, "F9", "load", false}, {2, 2, VK_SHIFT, "Shift", "run", true}};
    for (const auto& q : K) add(ox + static_cast<float>(q.c) * (s + g), oy + static_cast<float>(q.r) * (s + g), s, s, q.vk, q.t, q.sub, q.hold);
    add(ox, oy + 3 * (s + g), 3 * (s + g) - g, s * 1.1f, VK_SPACE, "Space", A.attack_mode ? "attack: ON" : "attack");
    return v;
}
void vpad_hold(int vk, bool on) {                                  // a tecla fica "apertada" para quem pergunta o estado (andar, correr)
    if (on) A.at_keys.insert(vk); else A.at_keys.erase(vk);
#if !defined(_WIN32)
    f3v_posix::g_keys[vk & 255] = on ? 1 : 0;
#endif
}
void vpad_release_all() { for (const auto& [id, vk] : g_vpad.key) if (vk != kVkKeys) vpad_hold(vk, false); g_vpad.key.clear(); g_vpad.stick = -1; g_vpad.x = g_vpad.y = 0; }
// fase: 0 encostou, 1 mexeu, 2 soltou. true = o dedo e do controle virtual (o jogo nao ve)
bool vpad_touch(int id, int phase, float px, float py) {
    if (!A.gl || !vpad_mode()) return false;
    float vx, vy; A.gl->to_virtual(static_cast<int>(px), static_cast<int>(py), vx, vy); float cx, cy, r;
    if (phase == 0) {
        for (const VKey& k : vpad_keys()) if (vx >= k.x0 && vx < k.x1 && vy >= k.y0 && vy < k.y1) {
            g_vpad.key[id] = k.vk;
            if (k.vk == kVkKeys) { g_vpad.open = !g_vpad.open; A.audio.sfx("f3_button_down_01"); return true; }
            vpad_hold(k.vk, true); if (!k.hold || A.mode == Mode::Tactics) key_down(static_cast<WPARAM>(k.vk));
            if (k.vk >= '0' && k.vk <= 'Z' && (A.mode == Mode::CharGen || A.mode == Mode::Browser)) wnd_proc(A.hwnd, WM_CHAR, static_cast<WPARAM>(k.vk), 0);
            return true;
        }
        if (vpad_stick(cx, cy, r) && std::hypot(vx - cx, vy - cy) < r * 1.35f) { g_vpad.stick = id; g_vpad.sx = cx; g_vpad.sy = cy; phase = 1; }
        else return false;
    }
    if (id == g_vpad.stick) {
        if (phase == 2 || !vpad_stick(cx, cy, r)) { g_vpad.stick = -1; g_vpad.x = g_vpad.y = 0; return true; }
        float dx = (vx - cx) / r, dy = -(vy - cy) / r; const float l = std::hypot(dx, dy); if (l > 1) { dx /= l; dy /= l; } g_vpad.x = dx; g_vpad.y = dy; return true;
    }
    const auto it = g_vpad.key.find(id); if (it == g_vpad.key.end()) return false;
    if (phase == 2) { if (it->second != kVkKeys) vpad_hold(it->second, false); g_vpad.key.erase(it); }
    return true;
}
void vpad_draw() {
    const float a = std::clamp(setting("VirtualKeysOpacity", 55.f) / 100.f, 0.1f, 1.f); float cx, cy, r;
    if (vpad_stick(cx, cy, r)) {
        auto disc = [](float x, float y, float rr, float R, float G, float B, float al) { glDisable(GL_TEXTURE_2D); glColor4f(R, G, B, al); glBegin(GL_TRIANGLE_FAN); glVertex2f(x, y); for (int i = 0; i <= 40; ++i) { const float q = static_cast<float>(i) * kPi / 20.f; glVertex2f(x + std::cos(q) * rr, y + std::sin(q) * rr); } glEnd(); glEnable(GL_TEXTURE_2D); };
        disc(cx, cy, r + 2, 0.55f, 0.45f, 0.2f, a * 0.5f); disc(cx, cy, r, 0.07f, 0.07f, 0.06f, a * 0.7f); disc(cx + g_vpad.x * r * 0.62f, cy - g_vpad.y * r * 0.62f, r * 0.42f, 0.62f, 0.5f, 0.24f, a);
    } else if (g_vpad.stick >= 0) { g_vpad.stick = -1; g_vpad.x = g_vpad.y = 0; }
    const std::uint8_t c[4] = {255, 225, 140, static_cast<std::uint8_t>(std::min(1.f, a + 0.35f) * 255)}, d[4] = {215, 200, 160, static_cast<std::uint8_t>(std::min(1.f, a + 0.2f) * 255)};
    for (const VKey& k : vpad_keys()) {
        bool on = false; for (const auto& [id, vk] : g_vpad.key) on |= vk == k.vk; if (k.vk == kVkKeys) on = g_vpad.open; if (k.vk == VK_SPACE && A.mode == Mode::Game && A.attack_mode) on = true;
        A.gl->rect(k.x0 - 1.5f, k.y0 - 1.5f, k.x1 + 1.5f, k.y1 + 1.5f, 0.55f, 0.45f, 0.2f, a); A.gl->rect(k.x0, k.y0, k.x1, k.y1, on ? 0.42f : 0.08f, on ? 0.32f : 0.08f, 0.07f, a);
        const float h = k.y1 - k.y0; float px = std::min(18.f, h * 0.42f); while (px > 8 && A.gl->text_width("Arial", px, k.t) > k.x1 - k.x0 - 4) px -= 1;
        A.gl->text("Arial", px, (k.x0 + k.x1) * 0.5f, k.sub.empty() ? k.y0 + (h - px) * 0.42f : k.y0 + h * 0.16f, k.t, c, 1);
        if (!k.sub.empty()) { float q = std::min(12.f, h * 0.24f); while (q > 7 && A.gl->text_width("Arial", q, k.sub) > k.x1 - k.x0 - 2) q -= 0.5f; A.gl->text("Arial", q, (k.x0 + k.x1) * 0.5f, k.y0 + h * 0.62f, k.sub, d, 1); }
    }
}
