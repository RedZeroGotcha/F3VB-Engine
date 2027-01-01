// v23.1: testes da frente grafica (OpenGL 1.x do jogo -> desenhos gravados -> backend) e do controle (gamepad).
// A frente e testada com um backend de mentira que guarda o que recebeu; o controle do Linux e testado com eventos de verdade do evdev
// (struct input_event) escritos num FIFO apontado por F3VB_PAD_DEVICE.
#include <GL/gl.h>      // o da frente grafica (gfx/include)

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "gamepad.h"
#include "gfx.h"

#if !defined(_WIN32)
#include <fcntl.h>
#include <linux/input.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static int g_fail = 0, g_ok = 0;
#define CHECK(c, msg) do { if (c) { ++g_ok; } else { ++g_fail; std::printf("FALHA: %s (linha %d)\n", msg, __LINE__); } } while (0)

// ------------------------------------------------------------------------------------------------ backend de mentira
struct Mock : gfx::Backend {
    struct Exec { std::vector<gfx::Vtx> verts; std::vector<std::uint32_t> idx; std::vector<gfx::Cmd> cmds; std::vector<gfx::DrawUniforms> draws; std::vector<gfx::TexUpload> ups; };
    std::vector<Exec> execs;
    int created = 0, destroyed = 0, statics = 0, presents = 0;
    std::vector<std::vector<std::uint8_t>> static_data;
    bool init(const gfx::InitParams&, std::string&) override { return true; }
    void shutdown() override {}
    void resize(int, int) override {}
    void create_texture(gfx::Texture& t) override { ++created; t.backend_data = &created; }
    void destroy_texture(gfx::Texture& t) override { ++destroyed; t.backend_data = nullptr; }
    std::uint64_t create_static(const void* d, std::size_t n, bool) override {
        static_data.emplace_back(static_cast<const std::uint8_t*>(d), static_cast<const std::uint8_t*>(d) + n);
        return static_cast<std::uint64_t>(++statics);
    }
    void destroy_static(std::uint64_t) override {}
    void execute(gfx::Frame& f, std::vector<gfx::Texture*>&) override { execs.push_back({f.verts, f.indices, f.cmds, f.draws, f.uploads}); }
    bool read_pixels(int, int, int w, int h, std::uint8_t* rgba) override {     // linha r (de baixo para cima) pintada com o valor r
        for (int r = 0; r < h; ++r) std::memset(rgba + static_cast<std::size_t>(r) * static_cast<std::size_t>(w) * 4, r + 1, static_cast<std::size_t>(w) * 4);
        return true;
    }
    void present() override { ++presents; }
    void set_vsync(bool) override {}
    float max_anisotropy() const override { return 8.f; }
    int msaa() const override { return 0; }
    std::string info() const override { return "Teste | Mock | 1.0"; }
    const char* name() const override { return "mock"; }
    bool supports_shadows() const override { return true; }
    bool supports_format(int f) const override { return f != gfx::TF_BC3; }   // v23.3: o teste finge uma placa com BC1 e ASTC, sem BC3
};

static void test_front() {
    Mock* m = new Mock;
    gfx::InitParams p; p.width = 640; p.height = 480;
    std::string err;
    CHECK(gfx::init_with(m, gfx::Api::GL, p, err), "init_with");
    CHECK(std::string(reinterpret_cast<const char*>(glGetString(GL_RENDERER))) == "Mock", "glGetString(GL_RENDERER) vem do backend");
    GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
    CHECK(vp[2] == 640 && vp[3] == 480, "viewport inicial = janela");

    // 1) modo imediato: um GL_QUADS vira 2 triangulos; cor e coordenadas guardadas
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, 640, 480, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glColor4f(1, 0, 0, 0.5f);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(10, 10); glTexCoord2f(1, 0); glVertex2f(20, 10); glTexCoord2f(1, 1); glVertex2f(20, 20); glTexCoord2f(0, 1); glVertex2f(10, 20);
    glEnd();
    gfx::present();
    CHECK(m->presents == 1 && m->execs.size() == 1, "present executa e troca");
    const Mock::Exec& e1 = m->execs.back();
    CHECK(e1.cmds.size() == 1 && e1.cmds[0].index_count == 6, "GL_QUADS -> 6 indices");
    CHECK(e1.verts.size() == 4 && e1.verts[0].col[0] == 255 && e1.verts[0].col[3] == 128, "cor do vertice (255, ..., 128)");
    CHECK(e1.verts[2].uv0[0] == 1.f && e1.verts[2].uv0[1] == 1.f, "coordenada de textura");
    // a matriz MVP: (10,10) do glOrtho vira (-1+20/640, 1-20/480)
    {
        const float* M = e1.draws[0].mvp;
        const float x = M[0] * 10 + M[4] * 10 + M[12], y = M[1] * 10 + M[5] * 10 + M[13];
        CHECK(std::fabs(x - (-1.f + 20.f / 640.f)) < 1e-4f && std::fabs(y - (1.f - 20.f / 480.f)) < 1e-4f, "glOrtho na MVP");
    }

    // 2) estado: mistura, profundidade, teste de alfa, polygon offset, face
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
    glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.25f);
    glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-2.f, -3.f);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
    glBegin(GL_TRIANGLES); glVertex2f(0, 0); glVertex2f(1, 0); glVertex2f(0, 1); glEnd();
    gfx::present();
    {
        const gfx::Cmd& c = m->execs.back().cmds[0];
        const gfx::DrawUniforms& u = m->execs.back().draws[0];
        CHECK(c.key.blend == 1 && c.key.src == gfx::BF_SRC_ALPHA && c.key.dst == gfx::BF_ONE_MINUS_SRC_ALPHA, "glBlendFunc na chave");
        CHECK(c.key.depth_test == 1 && c.key.depth_func == 1 && c.key.depth_write == 0, "profundidade LEQUAL sem gravar");
        CHECK(u.misc[0] == 1 && std::fabs(u.alpha_fog[0] - 0.25f) < 1e-6f, "teste de alfa GREATER 0,25");
        CHECK(c.key.offset == 1 && c.depth_bias[0] == -2.f && c.depth_bias[1] == -3.f, "glPolygonOffset");
        CHECK(c.key.cull == 1, "glCullFace(GL_BACK)");
    }
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_ALPHA_TEST); glDisable(GL_POLYGON_OFFSET_FILL); glDisable(GL_CULL_FACE);

    // 3) textura: RGB 3x2 com alinhamento 4 (linhas de 12 bytes: 9 + 3 de enchimento) vira RGBA certo
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    const unsigned char rgb[24] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 0, 0, 10, 11, 12, 13, 14, 15, 16, 17, 18, 0, 0, 0};
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 3, 2, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    CHECK(m->created == 1, "textura criada no backend no primeiro glTexImage2D");
    glEnable(GL_TEXTURE_2D);
    glBegin(GL_TRIANGLES); glVertex2f(0, 0); glVertex2f(1, 0); glVertex2f(0, 1); glEnd();
    // trocar o conteudo depois de usar no mesmo quadro: executa antes (o desenho anterior ve a imagem antiga)
    const std::size_t before = m->execs.size();
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGB, GL_UNSIGNED_BYTE, rgb + 12);
    CHECK(m->execs.size() == before + 1, "subida depois do uso no quadro executa antes");
    {
        const Mock::Exec& e = m->execs.back();
        CHECK(e.ups.size() == 1 && e.ups[0].w == 3 && e.ups[0].h == 2, "subida 3x2");
        const std::vector<std::uint8_t>& px = e.ups[0].rgba;
        CHECK(px.size() == 24 && px[0] == 1 && px[3] == 255 && px[8] == 7 && px[12] == 10 && px[20] == 16, "RGB com alinhamento 4 -> RGBA");
        CHECK(e.cmds.size() == 1 && e.cmds[0].tex[0] == t, "o desenho usa a textura");
    }
    gfx::present();
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &t);
    gfx::present();
    CHECK(m->destroyed == 1, "glDeleteTextures destroi depois do quadro");

    // 4) arrays fixos (blocos do mapa): vao uma vez para um buffer do backend; os indices tambem
    std::vector<float> xyz = {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0};
    std::vector<std::uint8_t> rgba(16, 200);
    std::vector<std::uint32_t> idx = {0, 1, 2, 2, 1, 3};
    f1_static_array(xyz.data(), xyz.size() * sizeof(float));
    f1_static_array(rgba.data(), rgba.size());
    f1_static_array(idx.data(), idx.size() * sizeof(std::uint32_t));
    glEnableClientState(GL_VERTEX_ARRAY); glVertexPointer(3, GL_FLOAT, 0, xyz.data());
    glEnableClientState(GL_COLOR_ARRAY); glColorPointer(4, GL_UNSIGNED_BYTE, 0, rgba.data());
    for (int r = 0; r < 3; ++r) glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, idx.data());
    gfx::present();
    {
        const Mock::Exec& e = m->execs.back();
        CHECK(e.cmds.size() == 3 && e.cmds[0].vbuf != 0 && e.cmds[0].ibuf != 0 && e.verts.empty(), "arrays fixos: buffer do backend, nada na arena");
        CHECK(m->statics == 2, "um buffer de vertices + um de indices (reusados nos 3 desenhos)");
        CHECK(m->static_data.size() == 2 && m->static_data[0].size() == 4 * sizeof(gfx::Vtx), "4 vertices intercalados");
        gfx::Vtx v3; std::memcpy(&v3, m->static_data[0].data() + 3 * sizeof(gfx::Vtx), sizeof v3);
        CHECK(v3.pos[0] == 1 && v3.pos[1] == 1 && v3.col[0] == 200, "vertice 3 intercalado certo");
    }
    // sem registro: vai pela arena (com os vertices usados)
    std::vector<float> xyz2 = xyz;
    glVertexPointer(3, GL_FLOAT, 0, xyz2.data());
    glDisableClientState(GL_COLOR_ARRAY);
    const std::uint16_t i16[3] = {1, 2, 3};
    glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, i16);
    gfx::present();
    {
        const Mock::Exec& e = m->execs.back();
        CHECK(e.cmds.size() == 1 && e.cmds[0].vbuf == 0 && e.verts.size() == 3 && e.idx.size() == 3 && e.idx[0] == 0 && e.idx[2] == 2, "indices de 16 bits pela arena (so os vertices usados)");
    }
    glDisableClientState(GL_VERTEX_ARRAY);
    f1_forget_static(xyz.data()); f1_forget_static(rgba.data()); f1_forget_static(idx.data());

    // 5) glClear vira comando (com a cor do glClearColor); glReadPixels passa a imagem do backend (linha de baixo primeiro)
    glClearColor(0.f, 0.5f, 1.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    std::vector<std::uint8_t> out(4 * 3 * 4);
    glReadPixels(0, 0, 4, 3, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
    {
        const Mock::Exec& e = m->execs.back();
        CHECK(e.cmds.size() == 1 && e.cmds[0].type == gfx::CMD_CLEAR && e.cmds[0].clear_color && e.cmds[0].clear_depth && std::fabs(e.cmds[0].clear_rgba[1] - 0.5f) < 1e-6f,
              "glClear gravado com a cor");
        CHECK(out[0] == 1 && out[4 * 4 * 2] == 3, "glReadPixels: linha 0 = a de baixo");
    }
    std::vector<std::uint8_t> out3(3 * 2 * 2 + 8);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, 2, 2, GL_RGB, GL_UNSIGNED_BYTE, out3.data());
    CHECK(out3[0] == 1 && out3[8] == 2, "glReadPixels RGB com alinhamento 4 (linhas de 8 bytes)");

    // 6) luz em tempo real: quem faz sombra e o material
    gfx::LightRig rig; rig.realtime = true; rig.shadows = true; rig.points.resize(20);
    for (int i = 0; i < 20; ++i) { rig.points[static_cast<std::size_t>(i)].pos[0] = static_cast<float>(i); rig.points[static_cast<std::size_t>(i)].radius = 5; }
    gfx::set_lights(rig);
    const float view[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, eye[3] = {0, 10, 0};
    gfx::set_camera(view, eye);
    gfx::set_draw_kind(gfx::KIND_WORLD);
    gfx::set_material(0.7f, 0.1f);
    glBegin(GL_TRIANGLES); glVertex3f(0, 0, 0); glVertex3f(1, 0, 0); glVertex3f(0, 0, 1); glEnd();
    gfx::set_draw_kind(gfx::KIND_UI);
    glBegin(GL_TRIANGLES); glVertex3f(0, 0, 0); glVertex3f(1, 0, 0); glVertex3f(0, 0, 1); glEnd();
    gfx::present();
    {
        const Mock::Exec& e = m->execs.back();
        CHECK(e.cmds.size() == 2 && e.cmds[0].casts_shadow && !e.cmds[1].casts_shadow, "mundo faz sombra, interface nao");
        CHECK(e.draws[0].material[2] == 1.f && e.draws[1].material[2] == 0.f && std::fabs(e.draws[0].material[0] - 0.7f) < 1e-6f, "PBR so no mundo (material)");
    }
    // 7) v23.3: textura comprimida (blocos prontos) e volta para RGBA no mesmo nome
    {
        CHECK(gfx::supports_texture_format(gfx::TF_BC1) && gfx::supports_texture_format(gfx::TF_ASTC4x4) && !gfx::supports_texture_format(gfx::TF_BC3), "supports_texture_format pergunta ao backend");
        GLuint ct = 0; glGenTextures(1, &ct); glBindTexture(GL_TEXTURE_2D, ct);
        const int c0 = m->created;
        std::vector<std::uint8_t> blocks(gfx::tex_format_bytes(gfx::TF_ASTC4x4, 8, 8), 7), small(gfx::tex_format_bytes(gfx::TF_ASTC4x4, 4, 4), 9);
        gfx::tex_image_compressed(0, 8, 8, gfx::TF_ASTC4x4, blocks.data(), blocks.size());
        gfx::tex_image_compressed(1, 4, 4, gfx::TF_ASTC4x4, small.data(), small.size());
        gfx::tex_image_compressed(0, 8, 8, gfx::TF_BC3, blocks.data(), blocks.size());   // formato que a placa nao tem: ignorado
        gfx::present();
        const Mock::Exec& e = m->execs.back();
        int nc = 0; for (const auto& u : e.ups) if (u.format == gfx::TF_ASTC4x4) { ++nc; CHECK(u.rgba.size() == gfx::tex_format_bytes(u.format, u.w, u.h), "tamanho dos blocos ASTC"); }
        CHECK(nc == 2 && m->created == c0 + 1, "ASTC 4x4: 2 niveis subidos com o formato, 1 textura criada (o BC3 sem suporte nao entrou)");
        std::vector<std::uint8_t> px(8 * 8 * 4, 200);
        const int d0 = m->destroyed;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        gfx::present();
        CHECK(m->destroyed == d0 + 1 && m->execs.back().ups.size() == 1 && m->execs.back().ups[0].format == gfx::TF_RGBA8, "glTexImage2D depois do ASTC: recria como RGBA8");
        CHECK(gfx::tex_format_bytes(gfx::TF_BC1, 13, 7) == 4 * 2 * 8 && gfx::tex_format_bytes(gfx::TF_ASTC4x4, 1, 1) == 16, "tamanho em blocos 4x4 (BC1 8 bytes, ASTC 16)");
    }
    gfx::set_lights(gfx::LightRig());
    gfx::shutdown();
    CHECK(!gfx::ready(), "shutdown");
}

// ------------------------------------------------------------------------------------------------ controle
static void test_pad() {
    float x = 0.1f, y = 0.1f;
    f3v::pad_deadzone(x, y, 0.2f);
    CHECK(x == 0 && y == 0, "zona morta: dentro vira 0");
    x = 1.f; y = 0.f;
    f3v::pad_deadzone(x, y, 0.2f);
    CHECK(std::fabs(x - 1.f) < 1e-6f, "zona morta: no fim continua 1");
    x = 0.6f; y = 0.f;
    f3v::pad_deadzone(x, y, 0.2f);
    CHECK(std::fabs(x - 0.5f) < 1e-5f, "zona morta reescala sem salto (0,6 -> 0,5)");
#if !defined(_WIN32) && !defined(__ANDROID__)
    f3v::EvdevMap xp;
    for (auto& a : xp.abs) { a.min = -32768; a.max = 32767; }
    xp.abs[ABS_Z].min = xp.abs[ABS_RZ].min = 0; xp.abs[ABS_Z].max = xp.abs[ABS_RZ].max = 1023;
    xp.abs[ABS_HAT0X].min = xp.abs[ABS_HAT0Y].min = -1; xp.abs[ABS_HAT0X].max = xp.abs[ABS_HAT0Y].max = 1;
    f3v::PadState s;
    f3v::pad_evdev_apply(xp, EV_ABS, ABS_Y, -32768, s);
    CHECK(std::fabs(s.ly - 1.f) < 1e-3f, "evdev: Y para cima -> ly = +1");
    f3v::pad_evdev_apply(xp, EV_ABS, ABS_RZ, 1023, s);
    CHECK(std::fabs(s.rt - 1.f) < 1e-6f, "evdev: gatilho direito");
    f3v::pad_evdev_apply(xp, EV_KEY, BTN_NORTH, 1, s);
    CHECK(s.buttons & f3v::PAD_X, "xpad: BTN_X (0x133) = X");
    f3v::pad_evdev_apply(xp, EV_ABS, ABS_HAT0Y, -1, s);
    CHECK((s.buttons & f3v::PAD_UP) && !(s.buttons & f3v::PAD_DOWN), "D-pad pelo HAT");
    f3v::pad_evdev_apply(xp, EV_ABS, ABS_HAT0Y, 0, s);
    CHECK(!(s.buttons & (f3v::PAD_UP | f3v::PAD_DOWN)), "D-pad solto");
    f3v::EvdevMap ps = xp; ps.ps_layout = true;
    f3v::PadState s2;
    f3v::pad_evdev_apply(ps, EV_KEY, BTN_NORTH, 1, s2);
    CHECK((s2.buttons & f3v::PAD_Y) && !(s2.buttons & f3v::PAD_X), "Sony/Nintendo: BTN_NORTH = o de cima (Y)");

    // FIFO com eventos de verdade
    const std::string fifo = "/tmp/f3vb_pad_test.fifo";
    unlink(fifo.c_str());
    if (mkfifo(fifo.c_str(), 0600) == 0) {
        setenv("F3VB_PAD_DEVICE", fifo.c_str(), 1);
        f3v::PadState st;
        f3v::pad_poll(st);                                        // abre o FIFO (leitura, sem bloquear)
        CHECK(st.connected, "FIFO aberto como controle");
        const int w = open(fifo.c_str(), O_WRONLY | O_NONBLOCK);
        CHECK(w >= 0, "escritor do FIFO");
        auto ev = [&](int type, int code, int value) { input_event e{}; e.type = static_cast<unsigned short>(type); e.code = static_cast<unsigned short>(code); e.value = value;
                                                         if (write(w, &e, sizeof e) != sizeof e) std::printf("write falhou\n"); };
        ev(EV_ABS, ABS_X, 32767); ev(EV_KEY, BTN_SOUTH, 1); ev(EV_KEY, BTN_START, 1); ev(EV_SYN, 0, 0);
        f3v::pad_poll(st);
        CHECK(st.lx > 0.99f && (st.buttons & f3v::PAD_A) && (st.buttons & f3v::PAD_START), "eventos lidos do FIFO (stick, A, Start)");
        ev(EV_KEY, BTN_SOUTH, 0); ev(EV_SYN, 0, 0);
        f3v::pad_poll(st);
        CHECK(!(st.buttons & f3v::PAD_A) && (st.buttons & f3v::PAD_START), "A solto, Start segurado");
        close(w);
        f3v::pad_poll(st);
        CHECK(st.connected, "FIFO sem escritor continua (espera o proximo)");
        f3v::pad_shutdown();
        unsetenv("F3VB_PAD_DEVICE");
        unlink(fifo.c_str());
    } else CHECK(false, "mkfifo");
#endif
    f3v::PadState inj; inj.connected = true; inj.buttons = f3v::PAD_Y; inj.name = "injetado";
    f3v::pad_inject(true, inj);
    f3v::PadState got; f3v::pad_poll(got);
    CHECK(got.connected && got.buttons == f3v::PAD_Y && got.name == "injetado", "pad_inject");
    f3v::pad_inject(false);
}

int main() {
    test_front();
    test_pad();
    std::printf("test_v23_1: %d ok, %d falha(s)\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
