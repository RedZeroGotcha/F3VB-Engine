// v22.3: o OpenGL de funcao fixa do F3VB em cima do OpenGL ES 3 (ver gles/GL/gl.h). Um shader so, com uniformes para o que o jogo
// usa: 2 unidades de textura (MODULATE / REPLACE / COMBINE-modular com escala x1/x2 = lightmap), cor do vertice, teste de alfa,
// neblina linear pela distancia ao olho, glTexGen OBJECT_LINEAR (a neblina de guerra) e as matrizes MODELVIEW/PROJECTION com pilha.
// Vertices: glBegin/glEnd (imediato) ou arrays do cliente; os arrays que o mapa marca como fixos (f1_static_array) ficam em buffers
// da placa; o resto sobe num buffer de fluxo a cada desenho. Escrito para o F3VB (sem bibliotecas de fora).
#include <GLES3/gl3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#define GL_QUADS 0x0007
#define GL_MODELVIEW 0x1700
#define GL_PROJECTION 0x1701
#define GL_TEXTURE_MTX 0x1702
#define GL_MATRIX_MODE 0x0BA0
#define GL_MODELVIEW_MATRIX 0x0BA6
#define GL_PROJECTION_MATRIX 0x0BA7
#define GL_PROJECTION_STACK_DEPTH 0x0BA4
#define GL_ALPHA_TEST 0x0BC0
#define GL_FOG 0x0B60
#define GL_FOG_START 0x0B63
#define GL_FOG_END 0x0B64
#define GL_FOG_COLOR 0x0B66
#define GL_LIGHTING 0x0B50
#define GL_TEXTURE_ENV_MODE 0x2200
#define GL_MODULATE 0x2100
#define GL_REPLACE_ 0x1E01
#define GL_COMBINE 0x8570
#define GL_RGB_SCALE 0x8573
#define GL_VERTEX_ARRAY 0x8074
#define GL_COLOR_ARRAY 0x8076
#define GL_TEXTURE_COORD_ARRAY 0x8078
#define GL_S 0x2000
#define GL_TEXTURE_GEN_S 0x0C60
#define GL_TEXTURE_GEN_T 0x0C61
#define GL_OBJECT_PLANE 0x2501
#define GL_ENABLE_BIT 0x00002000
#define GL_CURRENT_BIT 0x00000001
#define GL_TEXTURE_BIT 0x00040000
#define GL_COLOR_BUFFER_BIT_ 0x00004000
#define GL_DEPTH_BUFFER_BIT_ 0x00000100
#define GL_MULTISAMPLE 0x809D
#define GL_BGR 0x80E0
#define GL_BGRA_EXT 0x80E1
#define GL_TEXTURE_2D_CAP 0x0DE1

namespace {
struct Mat { float m[16]; };
Mat ident() { Mat r{}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.f; return r; }
Mat mul(const Mat& a, const Mat& b) { Mat r{}; for (int c = 0; c < 4; ++c) for (int i = 0; i < 4; ++i) { float s = 0; for (int k = 0; k < 4; ++k) s += a.m[k * 4 + i] * b.m[c * 4 + k]; r.m[c * 4 + i] = s; } return r; }

struct Arr { bool on = false; GLint size = 4; GLenum type = GL_FLOAT; GLsizei stride = 0; const void* p = nullptr; };
struct State {
    std::vector<Mat> st[3] = {{ident()}, {ident()}, {ident()}};
    int mode = 0;
    float color[4] = {1, 1, 1, 1}, tc[2] = {0, 0};
    bool tex[2] = {false, false}, alpha_test = false, fog = false, gen_s = false, gen_t = false;
    int env[2] = {0, 0};            // 0 modular, 1 substituir
    float scale[2] = {1, 1};
    GLenum alpha_func = GL_ALWAYS; float alpha_ref = 0;
    float fog_start = 0, fog_end = 1, fog_color[4] = {0, 0, 0, 1};
    float plane_s[4] = {1, 0, 0, 0}, plane_t[4] = {0, 1, 0, 0};
    int active = 0, client = 0;
};
State S;
Arr va, ca, ta[2];
GLenum im_mode = 0;
std::vector<float> im;               // x y z r g b a u v
GLuint prog = 0, vbo_stream[4] = {0, 0, 0, 0}, ibo_stream = 0, vao = 0;
GLint u_mvp = -1, u_mv = -1, u_tex[2] = {-1, -1}, u_on[2] = {-1, -1}, u_env[2] = {-1, -1}, u_scale[2] = {-1, -1}, u_alpha = -1, u_fog = -1, u_fogc = -1, u_gen = -1, u_ps = -1, u_pt = -1;
struct Static { GLuint vbo = 0; std::size_t bytes = 0; };
std::map<std::uintptr_t, Static> statics;          // inicio -> buffer

struct Saved { State s; GLboolean blend, depth, cull, scissor; GLint bsrc, bdst, bsrca, bdsta, dfunc; GLboolean dmask; GLint tex_bind[2]; GLbitfield mask; };
std::vector<Saved> attr_stack;

const char* kVS = R"(#version 300 es
layout(location=0) in vec4 aPos; layout(location=1) in vec4 aCol; layout(location=2) in vec2 aUV0; layout(location=3) in vec2 aUV1;
uniform mat4 uMVP, uMV; uniform int uGen; uniform vec4 uPS, uPT;
out vec4 vCol; out vec2 vUV0; out vec2 vUV1; out float vEye;
void main(){ vCol = aCol; vUV0 = uGen != 0 ? vec2(dot(uPS, aPos), dot(uPT, aPos)) : aUV0; vUV1 = aUV1; vEye = -(uMV * aPos).z; gl_Position = uMVP * aPos; })";
const char* kFS = R"(#version 300 es
precision mediump float;
in vec4 vCol; in vec2 vUV0; in vec2 vUV1; in float vEye;
uniform sampler2D uT0, uT1; uniform int uOn0, uOn1, uEnv0, uEnv1; uniform float uSc0, uSc1;
uniform vec3 uAlpha;   // x = funcao (0 sempre, 1 maior, 2 maior/igual, 3 menor, 4 menor/igual, 5 igual), y = referencia
uniform vec3 uFog; uniform vec4 uFogC;   // x ligada, y inicio, z fim
out vec4 o;
void main(){
  vec4 c = vCol;
  if (uOn0 != 0) { vec4 t = texture(uT0, vUV0); if (uEnv0 == 1) c = t; else { c *= t; c.rgb *= uSc0; } }
  if (uOn1 != 0) { vec4 t = texture(uT1, vUV1); if (uEnv1 == 1) c = t; else { c *= t; c.rgb *= uSc1; } }
  c = clamp(c, 0.0, 1.0);
  int f = int(uAlpha.x + 0.5);
  if (f == 1 && !(c.a > uAlpha.y)) discard;
  if (f == 2 && !(c.a >= uAlpha.y)) discard;
  if (f == 3 && !(c.a < uAlpha.y)) discard;
  if (f == 4 && !(c.a <= uAlpha.y)) discard;
  if (f == 5 && !(abs(c.a - uAlpha.y) < 0.002)) discard;
  if (uFog.x > 0.5) { float k = clamp((uFog.z - vEye) / max(uFog.z - uFog.y, 0.0001), 0.0, 1.0); c.rgb = mix(uFogC.rgb, c.rgb, k); }
  o = c;
})";

GLuint compile(GLenum t, const char* src) {
    GLuint s = glCreateShader(t); glShaderSource(s, 1, &src, nullptr); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[1024]; glGetShaderInfoLog(s, sizeof log, nullptr, log); std::fprintf(stderr, "gl1_on_gles: shader: %s\n", log); }
    return s;
}
void ensure() {
    if (prog) return;
    prog = glCreateProgram();
    glAttachShader(prog, compile(GL_VERTEX_SHADER, kVS)); glAttachShader(prog, compile(GL_FRAGMENT_SHADER, kFS));
    glLinkProgram(prog);
    u_mvp = glGetUniformLocation(prog, "uMVP"); u_mv = glGetUniformLocation(prog, "uMV");
    u_tex[0] = glGetUniformLocation(prog, "uT0"); u_tex[1] = glGetUniformLocation(prog, "uT1");
    u_on[0] = glGetUniformLocation(prog, "uOn0"); u_on[1] = glGetUniformLocation(prog, "uOn1");
    u_env[0] = glGetUniformLocation(prog, "uEnv0"); u_env[1] = glGetUniformLocation(prog, "uEnv1");
    u_scale[0] = glGetUniformLocation(prog, "uSc0"); u_scale[1] = glGetUniformLocation(prog, "uSc1");
    u_alpha = glGetUniformLocation(prog, "uAlpha"); u_fog = glGetUniformLocation(prog, "uFog"); u_fogc = glGetUniformLocation(prog, "uFogC");
    u_gen = glGetUniformLocation(prog, "uGen"); u_ps = glGetUniformLocation(prog, "uPS"); u_pt = glGetUniformLocation(prog, "uPT");
    glGenBuffers(4, vbo_stream); glGenBuffers(1, &ibo_stream);
    glGenVertexArrays(1, &vao);
}
Mat& top() { return S.st[S.mode].back(); }
void apply_uniforms() {
    ensure();
    glUseProgram(prog);
    glBindVertexArray(vao);
    const Mat mvp = mul(S.st[1].back(), S.st[0].back());
    glUniformMatrix4fv(u_mvp, 1, GL_FALSE, mvp.m);
    glUniformMatrix4fv(u_mv, 1, GL_FALSE, S.st[0].back().m);
    for (int u = 0; u < 2; ++u) { glUniform1i(u_tex[u], u); glUniform1i(u_on[u], S.tex[u] ? 1 : 0); glUniform1i(u_env[u], S.env[u]); glUniform1f(u_scale[u], S.scale[u]); }
    int f = 0;
    if (S.alpha_test) f = S.alpha_func == GL_GREATER ? 1 : S.alpha_func == GL_GEQUAL ? 2 : S.alpha_func == GL_LESS ? 3 : S.alpha_func == GL_LEQUAL ? 4 : S.alpha_func == GL_EQUAL ? 5 : 0;
    glUniform3f(u_alpha, static_cast<float>(f), S.alpha_ref, 0.f);
    glUniform3f(u_fog, S.fog ? 1.f : 0.f, S.fog_start, S.fog_end);
    glUniform4fv(u_fogc, 1, S.fog_color);
    glUniform1i(u_gen, (S.gen_s && S.gen_t) ? 1 : 0);
    glUniform4fv(u_ps, 1, S.plane_s); glUniform4fv(u_pt, 1, S.plane_t);
}
int type_size(GLenum t) { return t == GL_UNSIGNED_BYTE || t == GL_BYTE ? 1 : t == GL_SHORT || t == GL_UNSIGNED_SHORT ? 2 : 4; }
const Static* find_static(const void* p, std::size_t need, std::size_t& off) {
    const std::uintptr_t a = reinterpret_cast<std::uintptr_t>(p);
    auto it = statics.upper_bound(a);
    if (it == statics.begin()) return nullptr;
    --it;
    if (a < it->first || a + need > it->first + it->second.bytes) return nullptr;
    off = a - it->first;
    return &it->second;
}
// liga um atributo a partir de um array do cliente (vertices 0..maxv)
void bind_attr(GLuint loc, const Arr& ar, std::size_t maxv, int slot, bool normalize_bytes) {
    if (!ar.on || !ar.p) { glDisableVertexAttribArray(loc); return; }
    const std::size_t stride = ar.stride ? static_cast<std::size_t>(ar.stride) : static_cast<std::size_t>(ar.size * type_size(ar.type));
    const std::size_t need = (maxv + 1) * stride;
    std::size_t off = 0;
    if (const Static* st = find_static(ar.p, need, off)) glBindBuffer(GL_ARRAY_BUFFER, st->vbo);
    else { glBindBuffer(GL_ARRAY_BUFFER, vbo_stream[slot]); glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(need), ar.p, GL_STREAM_DRAW); off = 0; }
    glEnableVertexAttribArray(loc);
    glVertexAttribPointer(loc, ar.size, ar.type, normalize_bytes && ar.type == GL_UNSIGNED_BYTE ? GL_TRUE : GL_FALSE, static_cast<GLsizei>(stride), reinterpret_cast<const void*>(off));
}
void draw_client(GLenum mode, GLsizei count, GLenum itype, const void* idx, GLint first) {
    if (count <= 0) return;
    apply_uniforms();
    std::size_t maxv = 0;
    if (idx) {
        if (itype == GL_UNSIGNED_INT) { const std::uint32_t* p = static_cast<const std::uint32_t*>(idx); for (GLsizei i = 0; i < count; ++i) maxv = std::max<std::size_t>(maxv, p[i]); }
        else if (itype == GL_UNSIGNED_SHORT) { const std::uint16_t* p = static_cast<const std::uint16_t*>(idx); for (GLsizei i = 0; i < count; ++i) maxv = std::max<std::size_t>(maxv, p[i]); }
        else { const std::uint8_t* p = static_cast<const std::uint8_t*>(idx); for (GLsizei i = 0; i < count; ++i) maxv = std::max<std::size_t>(maxv, p[i]); }
    } else maxv = static_cast<std::size_t>(first + count - 1);
    bind_attr(0, va, maxv, 0, false);
    if (ca.on) bind_attr(1, ca, maxv, 1, true); else { glDisableVertexAttribArray(1); glVertexAttrib4fv(1, S.color); }
    if (ta[0].on) bind_attr(2, ta[0], maxv, 2, false); else { glDisableVertexAttribArray(2); glVertexAttrib4f(2, S.tc[0], S.tc[1], 0, 1); }
    if (ta[1].on) bind_attr(3, ta[1], maxv, 3, false); else { glDisableVertexAttribArray(3); glVertexAttrib4f(3, 0, 0, 0, 1); }
    GLenum m = mode;
    std::vector<std::uint32_t> quads;
    if (mode == GL_QUADS) {                                   // quadrilateros -> 2 triangulos
        m = GL_TRIANGLES;
        for (GLsizei q = 0; q + 3 < count; q += 4) {
            std::uint32_t v[4];
            for (int k = 0; k < 4; ++k) v[k] = idx ? (itype == GL_UNSIGNED_INT ? static_cast<const std::uint32_t*>(idx)[q + k] : itype == GL_UNSIGNED_SHORT ? static_cast<const std::uint16_t*>(idx)[q + k] : static_cast<const std::uint8_t*>(idx)[q + k]) : static_cast<std::uint32_t>(first + q + k);
            quads.insert(quads.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
        }
        idx = quads.data(); itype = GL_UNSIGNED_INT; count = static_cast<GLsizei>(quads.size());
    }
    if (idx) {
        std::size_t off = 0;
        const std::size_t ib = static_cast<std::size_t>(count) * static_cast<std::size_t>(type_size(itype));
        if (const Static* st = find_static(idx, ib, off)) glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, st->vbo);
        else { glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_stream); glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(ib), idx, GL_STREAM_DRAW); off = 0; }
        glDrawElements(m, count, itype, reinterpret_cast<const void*>(off));
    } else glDrawArrays(m, first, count);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}
}  // namespace

// ---- imediato
void f1_glBegin(GLenum m) { im_mode = m; im.clear(); }
void f1_glTexCoord2f(GLfloat s, GLfloat t) { S.tc[0] = s; S.tc[1] = t; }
void f1_glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { S.color[0] = r; S.color[1] = g; S.color[2] = b; S.color[3] = a; }
void f1_glColor3f(GLfloat r, GLfloat g, GLfloat b) { f1_glColor4f(r, g, b, 1.f); }
void f1_glColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a) { f1_glColor4f(r / 255.f, g / 255.f, b / 255.f, a / 255.f); }
void f1_glVertex3f(GLfloat x, GLfloat y, GLfloat z) { im.insert(im.end(), {x, y, z, S.color[0], S.color[1], S.color[2], S.color[3], S.tc[0], S.tc[1]}); }
void f1_glVertex2f(GLfloat x, GLfloat y) { f1_glVertex3f(x, y, 0.f); }
void f1_glEnd() {
    const GLsizei n = static_cast<GLsizei>(im.size() / 9);
    if (n <= 0) return;
    const Arr sv = va, sc = ca, st0 = ta[0], st1 = ta[1];
    va = Arr{true, 3, GL_FLOAT, 36, im.data()}; ca = Arr{true, 4, GL_FLOAT, 36, im.data() + 3}; ta[0] = Arr{true, 2, GL_FLOAT, 36, im.data() + 7}; ta[1] = Arr{};
    draw_client(im_mode, n, 0, nullptr, 0);
    va = sv; ca = sc; ta[0] = st0; ta[1] = st1;
}

// ---- matrizes
void f1_glMatrixMode(GLenum m) { S.mode = m == GL_PROJECTION ? 1 : m == GL_TEXTURE_MTX ? 2 : 0; }
void f1_glLoadIdentity() { top() = ident(); }
void f1_glLoadMatrixf(const GLfloat* m) { std::memcpy(top().m, m, 64); }
void f1_glMultMatrixf(const GLfloat* m) { Mat b; std::memcpy(b.m, m, 64); top() = mul(top(), b); }
void f1_glPushMatrix() { S.st[S.mode].push_back(top()); }
void f1_glPopMatrix() { if (S.st[S.mode].size() > 1) S.st[S.mode].pop_back(); }
void f1_glOrtho(double l, double r, double b, double t, double n, double f) {
    Mat o{}; o.m[0] = static_cast<float>(2 / (r - l)); o.m[5] = static_cast<float>(2 / (t - b)); o.m[10] = static_cast<float>(-2 / (f - n));
    o.m[12] = static_cast<float>(-(r + l) / (r - l)); o.m[13] = static_cast<float>(-(t + b) / (t - b)); o.m[14] = static_cast<float>(-(f + n) / (f - n)); o.m[15] = 1;
    top() = mul(top(), o);
}
void f1_glTranslatef(GLfloat x, GLfloat y, GLfloat z) { Mat t = ident(); t.m[12] = x; t.m[13] = y; t.m[14] = z; top() = mul(top(), t); }
void f1_glScalef(GLfloat x, GLfloat y, GLfloat z) { Mat t = ident(); t.m[0] = x; t.m[5] = y; t.m[10] = z; top() = mul(top(), t); }

// ---- estados
void f1_glEnable(GLenum c) {
    switch (c) {
        case GL_TEXTURE_2D_CAP: S.tex[S.active] = true; return;
        case GL_ALPHA_TEST: S.alpha_test = true; return;
        case GL_FOG: S.fog = true; return;
        case GL_TEXTURE_GEN_S: S.gen_s = true; return;
        case GL_TEXTURE_GEN_T: S.gen_t = true; return;
        case GL_LIGHTING: case GL_MULTISAMPLE: return;
        default: glEnable(c);
    }
}
void f1_glDisable(GLenum c) {
    switch (c) {
        case GL_TEXTURE_2D_CAP: S.tex[S.active] = false; return;
        case GL_ALPHA_TEST: S.alpha_test = false; return;
        case GL_FOG: S.fog = false; return;
        case GL_TEXTURE_GEN_S: S.gen_s = false; return;
        case GL_TEXTURE_GEN_T: S.gen_t = false; return;
        case GL_LIGHTING: case GL_MULTISAMPLE: return;
        default: glDisable(c);
    }
}
void f1_glEnableClientState(GLenum a) { if (a == GL_VERTEX_ARRAY) va.on = true; else if (a == GL_COLOR_ARRAY) ca.on = true; else if (a == GL_TEXTURE_COORD_ARRAY) ta[S.client].on = true; }
void f1_glDisableClientState(GLenum a) { if (a == GL_VERTEX_ARRAY) va.on = false; else if (a == GL_COLOR_ARRAY) ca.on = false; else if (a == GL_TEXTURE_COORD_ARRAY) ta[S.client].on = false; }
void f1_glVertexPointer(GLint size, GLenum type, GLsizei stride, const void* p) { va.size = size; va.type = type; va.stride = stride; va.p = p; }
void f1_glColorPointer(GLint size, GLenum type, GLsizei stride, const void* p) { ca.size = size; ca.type = type; ca.stride = stride; ca.p = p; }
void f1_glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const void* p) { Arr& t = ta[S.client]; t.size = size; t.type = type; t.stride = stride; t.p = p; }
void f1_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* idx) { draw_client(mode, count, type, idx, 0); }
void f1_glDrawArrays(GLenum mode, GLint first, GLsizei count) { draw_client(mode, count, 0, nullptr, first); }
void f1_glTexEnvi(GLenum, GLenum p, GLint v) {
    if (p == GL_TEXTURE_ENV_MODE) S.env[S.active] = v == GL_REPLACE_ ? 1 : 0;        // MODULATE e COMBINE(modular) = 0
    else if (p == GL_RGB_SCALE) S.scale[S.active] = static_cast<float>(v);
}
void f1_glTexEnvf(GLenum t, GLenum p, GLfloat v) { if (p == GL_RGB_SCALE) S.scale[S.active] = v; else f1_glTexEnvi(t, p, static_cast<GLint>(v)); }
void f1_glAlphaFunc(GLenum f, GLclampf r) { S.alpha_func = f; S.alpha_ref = r; }
void f1_glFogi(GLenum, GLint) {}
void f1_glFogf(GLenum p, GLfloat v) { if (p == GL_FOG_START) S.fog_start = v; else if (p == GL_FOG_END) S.fog_end = v; }
void f1_glFogfv(GLenum p, const GLfloat* v) { if (p == GL_FOG_COLOR) std::memcpy(S.fog_color, v, 16); }
void f1_glTexGeni(GLenum, GLenum, GLint) {}
void f1_glTexGenfv(GLenum c, GLenum p, const GLfloat* v) { if (p == GL_OBJECT_PLANE) std::memcpy(c == GL_S ? S.plane_s : S.plane_t, v, 16); }
void f1_glPushAttrib(GLbitfield mask) {
    Saved s; s.s = S; s.mask = mask;
    s.blend = glIsEnabled(GL_BLEND); s.depth = glIsEnabled(GL_DEPTH_TEST); s.cull = glIsEnabled(GL_CULL_FACE); s.scissor = glIsEnabled(GL_SCISSOR_TEST);
    glGetIntegerv(GL_BLEND_SRC_RGB, &s.bsrc); glGetIntegerv(GL_BLEND_DST_RGB, &s.bdst); glGetIntegerv(GL_BLEND_SRC_ALPHA, &s.bsrca); glGetIntegerv(GL_BLEND_DST_ALPHA, &s.bdsta);
    glGetIntegerv(GL_DEPTH_FUNC, &s.dfunc); glGetBooleanv(GL_DEPTH_WRITEMASK, &s.dmask);
    for (int u = 0; u < 2; ++u) { glActiveTexture(GL_TEXTURE0 + u); glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.tex_bind[u]); }
    glActiveTexture(GL_TEXTURE0 + S.active);
    attr_stack.push_back(s);
}
void f1_glPopAttrib() {
    if (attr_stack.empty()) return;
    const Saved s = attr_stack.back(); attr_stack.pop_back();
    const auto keep_mats = S.st[0]; const auto keep_p = S.st[1]; const int keep_mode = S.mode;
    S = s.s; S.st[0] = keep_mats; S.st[1] = keep_p; S.mode = keep_mode;           // as matrizes nao fazem parte dos atributos
    auto en = [](GLenum c, GLboolean on) { if (on) glEnable(c); else glDisable(c); };
    en(GL_BLEND, s.blend); en(GL_DEPTH_TEST, s.depth); en(GL_CULL_FACE, s.cull); en(GL_SCISSOR_TEST, s.scissor);
    glBlendFuncSeparate(static_cast<GLenum>(s.bsrc), static_cast<GLenum>(s.bdst), static_cast<GLenum>(s.bsrca), static_cast<GLenum>(s.bdsta));
    glDepthFunc(static_cast<GLenum>(s.dfunc)); glDepthMask(s.dmask);
    if (s.mask & GL_TEXTURE_BIT) { for (int u = 0; u < 2; ++u) { glActiveTexture(GL_TEXTURE0 + u); glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(s.tex_bind[u])); } glActiveTexture(GL_TEXTURE0 + S.active); }
}
void f1_glPolygonMode(GLenum, GLenum) {}                    // aramado nao existe no ES (Ctrl+W fica sem efeito)
void f1_glActiveTexture(GLenum u) { S.active = u == GL_TEXTURE1 ? 1 : 0; glActiveTexture(u); }
void f1_glClientActiveTexture(GLenum u) { S.client = u == GL_TEXTURE1 ? 1 : 0; }
void f1_glGetFloatv(GLenum p, GLfloat* v) {
    if (p == GL_MODELVIEW_MATRIX) std::memcpy(v, S.st[0].back().m, 64);
    else if (p == GL_PROJECTION_MATRIX) std::memcpy(v, S.st[1].back().m, 64);
    else glGetFloatv(p, v);
}
void f1_glGetIntegerv(GLenum p, GLint* v) {
    if (p == GL_MATRIX_MODE) *v = S.mode == 1 ? GL_PROJECTION : GL_MODELVIEW;
    else if (p == GL_PROJECTION_STACK_DEPTH) *v = static_cast<GLint>(S.st[1].size());
    else glGetIntegerv(p, v);
}
void f1_glTexImage2D(GLenum t, GLint level, GLint, GLsizei w, GLsizei h, GLint border, GLenum fmt, GLenum type, const void* px) {
    if (!px || fmt == GL_RGBA) { glTexImage2D(t, level, GL_RGBA, w, h, border, GL_RGBA, type, px); return; }
    std::vector<std::uint8_t> o(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    const std::uint8_t* s = static_cast<const std::uint8_t*>(px);
    for (std::size_t i = 0; i < static_cast<std::size_t>(w) * static_cast<std::size_t>(h); ++i) {
        if (fmt == GL_ALPHA) { o[i * 4] = o[i * 4 + 1] = o[i * 4 + 2] = 255; o[i * 4 + 3] = s[i]; }
        else if (fmt == GL_BGRA_EXT) { o[i * 4] = s[i * 4 + 2]; o[i * 4 + 1] = s[i * 4 + 1]; o[i * 4 + 2] = s[i * 4]; o[i * 4 + 3] = s[i * 4 + 3]; }
        else if (fmt == GL_RGB) { o[i * 4] = s[i * 3]; o[i * 4 + 1] = s[i * 3 + 1]; o[i * 4 + 2] = s[i * 3 + 2]; o[i * 4 + 3] = 255; }
        else { o[i * 4] = s[i * 3 + 2]; o[i * 4 + 1] = s[i * 3 + 1]; o[i * 4 + 2] = s[i * 3]; o[i * 4 + 3] = 255; }
    }
    glTexImage2D(t, level, GL_RGBA, w, h, border, GL_RGBA, GL_UNSIGNED_BYTE, o.data());
}
void f1_glTexSubImage2D(GLenum t, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, const void* px) {
    if (fmt != GL_BGRA_EXT) { glTexSubImage2D(t, level, x, y, w, h, fmt, type, px); return; }
    std::vector<std::uint8_t> o(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    const std::uint8_t* s = static_cast<const std::uint8_t*>(px);
    for (std::size_t i = 0; i < o.size(); i += 4) { o[i] = s[i + 2]; o[i + 1] = s[i + 1]; o[i + 2] = s[i]; o[i + 3] = s[i + 3]; }
    glTexSubImage2D(t, level, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, o.data());
}
void f1_glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, void* px) {
    if (fmt == GL_RGBA) { glReadPixels(x, y, w, h, fmt, type, px); return; }
    std::vector<std::uint8_t> tmp(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    GLint pack = 4; glGetIntegerv(GL_PACK_ALIGNMENT, &pack);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, tmp.data());
    glPixelStorei(GL_PACK_ALIGNMENT, pack);
    const std::size_t row = (static_cast<std::size_t>(w) * 3 + static_cast<std::size_t>(pack) - 1) / static_cast<std::size_t>(pack) * static_cast<std::size_t>(pack);
    std::uint8_t* o = static_cast<std::uint8_t*>(px);
    for (GLsizei r = 0; r < h; ++r) for (GLsizei c = 0; c < w; ++c) {
        const std::uint8_t* q = &tmp[(static_cast<std::size_t>(r) * static_cast<std::size_t>(w) + static_cast<std::size_t>(c)) * 4];
        std::uint8_t* d = o + static_cast<std::size_t>(r) * row + static_cast<std::size_t>(c) * 3;
        if (fmt == GL_BGR) { d[0] = q[2]; d[1] = q[1]; d[2] = q[0]; } else { d[0] = q[0]; d[1] = q[1]; d[2] = q[2]; }
    }
}
void f1_glReadBuffer(GLenum) {}                              // ES: so o buffer de tras (a foto do menu sai do quadro atual)
void f1_glLineWidth(GLfloat w) { glLineWidth(w); }
static void APIENTRY_blend_eq(GLenum m) { glBlendEquation(m); }
void* f1_get_proc(const char* n) {
    if (!std::strcmp(n, "glActiveTexture")) return reinterpret_cast<void*>(&f1_glActiveTexture);
    if (!std::strcmp(n, "glClientActiveTexture")) return reinterpret_cast<void*>(&f1_glClientActiveTexture);
    if (!std::strcmp(n, "glBlendEquation")) return reinterpret_cast<void*>(&APIENTRY_blend_eq);
    return nullptr;
}
void f1_static_array(const void* p, std::size_t bytes) {
    if (!p || !bytes) return;
    ensure();
    Static s; s.bytes = bytes;
    glGenBuffers(1, &s.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, s.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(bytes), p, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    statics[reinterpret_cast<std::uintptr_t>(p)] = s;
}
void f1_forget_static(const void* p) { auto it = statics.find(reinterpret_cast<std::uintptr_t>(p)); if (it != statics.end()) { glDeleteBuffers(1, &it->second.vbo); statics.erase(it); } }
