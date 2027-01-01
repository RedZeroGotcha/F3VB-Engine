// v23.1: os shaders da frente grafica em GLSL (um texto so, montado para cada alvo):
//   GLSL_GL   = OpenGL 3.3 core ou mais (o backend pede 4.6)    GLSL_ES = OpenGL ES 3.0    GLSL_VK = Vulkan (SPIR-V gerado fora: tools/gerar_spirv.sh)
// Passada normal: o combine de funcao fixa das 2 unidades, teste de alfa, neblina e texgen; com a luz em tempo real (material.z = 1):
// PBR (difuso de Lambert + especular GGX/Smith/Schlick), sol com sombra (mapa de profundidade, filtro PCF 3x3), ate 16 luzes pontuais,
// ambiente hemisferico, exposicao e mapeamento de tons ACES. Passada de sombra: so a profundidade vista do sol (com teste de alfa).
// O D3D12 usa a mesma logica em HLSL (shaders_hlsl.h).
#pragma once
#include <string>

namespace gfx {

enum GlslTarget { GLSL_GL = 0, GLSL_ES = 1, GLSL_VK = 2 };

inline std::string glsl_header(GlslTarget t) {
    if (t == GLSL_ES) return "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2DShadow;\n";
    if (t == GLSL_VK) return "#version 450\n#define VK 1\nlayout(constant_id = 0) const int kAT = 1;\n";   // v24: kAT = 0: sem teste de alfa (sem discard: a GPU de celular corta antes o que esta tapado)
    return "#version 330 core\n";
}

// blocos de uniformes (std140; os mesmos campos de DrawUniforms/FrameUniforms em gfx_internal.h)
inline std::string glsl_blocks(GlslTarget t) {
    const std::string d = t == GLSL_VK ? "layout(std140, set = 0, binding = 0) uniform Draw {\n" : "layout(std140) uniform Draw {\n";
    const std::string f = t == GLSL_VK ? "layout(std140, set = 0, binding = 1) uniform Frame {\n" : "layout(std140) uniform Frame {\n";
    return d +
           "  mat4 uMVP; mat4 uMV; mat4 uWorld; vec4 uGenS; vec4 uGenT;\n"
           "  ivec4 uU0; ivec4 uU0s; ivec4 uU0a; ivec4 uU1; ivec4 uU1s; ivec4 uU1a; ivec4 uMisc;\n"
           "  vec4 uAlphaFog; vec4 uFogColor; vec4 uMaterial;\n"
           "};\n" + f +
           "  mat4 uLightVP; vec4 uSunDir; vec4 uSunColor; vec4 uSky; vec4 uGround; vec4 uEye; vec4 uShadow; ivec4 uCounts;\n"
           "  vec4 uPoints[32];\n"            // por luz: pos.xyz + raio, cor.rgb + intensidade
           "};\n";
}

inline std::string glsl_vertex(GlslTarget t, bool shadow, bool skin = false) {      // skin (v24.1): so no Vulkan
    std::string s = glsl_header(t) + glsl_blocks(t);
    if (skin) s += "layout(std140, set = 0, binding = 3) uniform Skin { vec4 uSkLight; vec4 uSkAmb; vec4 uSkDiff; vec4 uSkAlpha; vec4 uBones[192]; };\n";
    if (t == GLSL_VK)
        s += "layout(location=0) in vec3 aPos; layout(location=1) in vec3 aNrm; layout(location=2) in vec2 aUV0; layout(location=3) in vec2 aUV1; layout(location=4) in vec4 aCol;\n"
             "layout(location=0) out vec4 vCol; layout(location=1) out vec2 vUV0; layout(location=2) out vec2 vUV1; layout(location=3) out float vEye;\n"
             "layout(location=4) out vec3 vWorld; layout(location=5) out vec3 vNrm;\n";
    else
        s += "layout(location=0) in vec3 aPos; layout(location=1) in vec3 aNrm; layout(location=2) in vec2 aUV0; layout(location=3) in vec2 aUV1; layout(location=4) in vec4 aCol;\n"
             "out vec4 vCol; out vec2 vUV0; out vec2 vUV1; out float vEye; out vec3 vWorld; out vec3 vNrm;\n";
    s += "void main(){\n";
    if (skin) {
        s += "  int bi = int(aUV1.x + 0.5), bw = int(aUV1.y + 0.5);\n"
             "  vec4 w = vec4(float(bw & 255), float((bw >> 8) & 255), float((bw >> 16) & 255), 0.0) / 255.0; w.w = max(0.0, 1.0 - w.x - w.y - w.z);\n"
             "  int b0 = (bi & 63) * 3, b1 = ((bi >> 6) & 63) * 3, b2 = ((bi >> 12) & 63) * 3, b3 = ((bi >> 18) & 63) * 3;\n"
             "  vec4 r0 = uBones[b0] * w.x + uBones[b1] * w.y + uBones[b2] * w.z + uBones[b3] * w.w;\n"
             "  vec4 r1 = uBones[b0 + 1] * w.x + uBones[b1 + 1] * w.y + uBones[b2 + 1] * w.z + uBones[b3 + 1] * w.w;\n"
             "  vec4 r2 = uBones[b0 + 2] * w.x + uBones[b1 + 2] * w.y + uBones[b2 + 2] * w.z + uBones[b3 + 2] * w.w;\n"
             "  vec4 p0 = vec4(aPos, 1.0); vec4 p = vec4(dot(r0, p0), dot(r1, p0), dot(r2, p0), 1.0);\n"
             "  vec3 n = vec3(dot(r0.xyz, aNrm), dot(r1.xyz, aNrm), dot(r2.xyz, aNrm)); n = n / max(length(n), 1e-9);\n"
             "  vCol = vec4(min(vec3(1.0), uSkAmb.rgb + uSkDiff.rgb * max(0.0, dot(n, uSkLight.xyz))), aCol.a * uSkAlpha.x);\n";
    } else s += "  vec4 p = vec4(aPos, 1.0); vec3 n = aNrm;\n  vCol = aCol;\n";
    s += "  vUV0 = uMisc.y != 0 ? vec2(dot(uGenS, p), dot(uGenT, p)) : aUV0;\n"
         "  vUV1 = " + std::string(skin ? "vec2(0.0)" : "aUV1") + ";\n"
         "  vEye = -(uMV * p).z;\n"
         "  vec4 wp = uWorld * p; vWorld = wp.xyz; vNrm = mat3(uWorld) * n;\n";
    if (shadow) {
        s += "  gl_Position = uLightVP * wp;\n";
        if (t != GLSL_VK) s += "  gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;\n";   // GL: -1..1
    } else {
        s += "  gl_Position = uMVP * p;\n";
        if (t == GLSL_VK) s += "  gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;\n";  // Vulkan: 0..1
    }
    s += "}\n";
    return s;
}

// v24: variante: 0 = completo (PBR + sombra), 1 = funcao fixa (as 2 unidades, neblina), 2 = interface/2D (textura x cor)
inline std::string glsl_fragment(GlslTarget t, bool shadow, int variant = 0) {
    std::string s = glsl_header(t) + glsl_blocks(t);
    if (t == GLSL_VK)
        s += "layout(set = 1, binding = 0) uniform sampler2D uT0;\n"
             "layout(set = 2, binding = 0) uniform sampler2D uT1;\n"
             "layout(set = 0, binding = 2) uniform sampler2DShadow uShadowMap;\n"
             "layout(location=0) in vec4 vCol; layout(location=1) in vec2 vUV0; layout(location=2) in vec2 vUV1; layout(location=3) in float vEye;\n"
             "layout(location=4) in vec3 vWorld; layout(location=5) in vec3 vNrm;\n"
             "layout(location=0) out vec4 oColor;\n";
    else
        s += "uniform sampler2D uT0; uniform sampler2D uT1; uniform sampler2DShadow uShadowMap;\n"
             "in vec4 vCol; in vec2 vUV0; in vec2 vUV1; in float vEye; in vec3 vWorld; in vec3 vNrm;\n"
             "out vec4 oColor;\n";
    s += t == GLSL_VK ? "#define KAT_OK (kAT != 0)\n" : "#define KAT_OK true\n";
    s += R"(
bool alpha_ok(float a) {
  int f = uMisc.x; float r = uAlphaFog.x;
  if (f == 1) return a > r;
  if (f == 2) return a >= r;
  if (f == 3) return a < r;
  if (f == 4) return a <= r;
  if (f == 5) return abs(a - r) < 0.002;
  if (f == 6) return false;
  return true;
}
)";
    if (shadow) {
        s += "void main(){\n"
             "  float a = vCol.a;\n"
             "  if (uU0.x != 0) a *= texture(uT0, vUV0).a;\n"
             "  if (KAT_OK && !alpha_ok(a)) discard;\n"
             "  oColor = vec4(1.0);\n"
             "}\n";
        return s;
    }
    if (variant == 2) {
        s += "void main(){\n"
             "  mediump vec4 c = vCol;\n"
             "  if (uU0.x != 0) c *= texture(uT0, vUV0);\n"
             "  if (KAT_OK && !alpha_ok(c.a)) discard;\n"
             "  oColor = c;\n"
             "}\n";
        return s;
    }
    s += R"(
vec4 arg_of(int src, vec4 tex, vec4 prev, vec4 prim) { return src == 0 ? tex : src == 1 ? prev : src == 2 ? prim : vec4(1.0); }
vec3 rgb_op(vec4 a, int op) { return op == 0 ? a.rgb : op == 1 ? vec3(1.0) - a.rgb : op == 2 ? vec3(a.a) : vec3(1.0 - a.a); }
float a_op(vec4 a, int op) { return (op == 1 || op == 3) ? 1.0 - a.a : a.a; }
vec4 stage(ivec4 u, ivec4 us, ivec4 ua, vec4 tex, vec4 prev, vec4 prim) {
  vec3 r0 = rgb_op(arg_of(us.x, tex, prev, prim), us.y), r1 = rgb_op(arg_of(us.z, tex, prev, prim), us.w);
  float a0 = a_op(arg_of(ua.x, tex, prev, prim), ua.y), a1 = a_op(arg_of(ua.z, tex, prev, prim), ua.w);
  vec3 rgb = u.y == 1 ? r0 : u.y == 2 ? r0 + r1 : r0 * r1;
  float al = u.z == 1 ? a0 : u.z == 2 ? a0 + a1 : a0 * a1;
  return clamp(vec4(rgb * (float(u.w) / 100.0), al), 0.0, 1.0);
}
)";
    if (variant == 1) {
        s += R"(
void main(){
  vec4 prim = vCol;
  vec4 c = prim;
  if (uU0.x != 0) c = stage(uU0, uU0s, uU0a, texture(uT0, vUV0), c, prim);
  if (uU1.x != 0) c = stage(uU1, uU1s, uU1a, texture(uT1, vUV1), c, prim);
  if (KAT_OK && !alpha_ok(c.a)) discard;
  if (uAlphaFog.y > 0.5) { float k = clamp((uAlphaFog.w - vEye) / max(uAlphaFog.w - uAlphaFog.z, 0.0001), 0.0, 1.0); c.rgb = mix(uFogColor.rgb, c.rgb, k); }
  oColor = c;
}
)";
        return s;
    }
    s += R"(
const float PI = 3.14159265;
float shadow_at(vec3 wp, vec3 n, vec3 l) {
  if (uSunColor.w < 0.5) return 1.0;
  vec4 lp = uLightVP * vec4(wp + n * 0.06, 1.0);
  vec3 c = lp.xyz / lp.w;
  vec2 uv = c.xy * 0.5 + 0.5;
)";
    // v23.3: SEM inverter o uv.y no Vulkan. Ali o NDC y=-1 cai na linha 0 da imagem (em cima) e o v=0 da textura tambem e a linha 0,
    // como no OpenGL (os dois embaixo). A inversao (copiada do Direct3D 12, onde o NDC y=+1 e que fica em cima) espelhava as sombras.
    s += R"(
  if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || c.z > 1.0) return 1.0;
  float bias = uShadow.y * (1.0 + 2.0 * (1.0 - max(dot(n, l), 0.0)));
  float ref = c.z - bias;
  float sum = 0.0;
  for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x)
    sum += texture(uShadowMap, vec3(uv + vec2(float(x), float(y)) * uShadow.x * uShadow.z, ref));
  return sum / 9.0;
}
float ggx(float nh, float r) { float a = r * r; float a2 = a * a; float d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (PI * d * d + 1e-5); }
float smith(float nv, float nl, float r) { float k = (r + 1.0) * (r + 1.0) / 8.0; return (nv / (nv * (1.0 - k) + k)) * (nl / (nl * (1.0 - k) + k)); }
vec3 fresnel(float vh, vec3 f0) { return f0 + (vec3(1.0) - f0) * pow(1.0 - vh, 5.0); }
vec3 brdf(vec3 n, vec3 v, vec3 l, vec3 albedo, float rough, float metal, vec3 radiance) {
  vec3 h = normalize(v + l);
  float nl = max(dot(n, l), 0.0), nv = max(dot(n, v), 0.001), nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0);
  if (nl <= 0.0) return vec3(0.0);
  vec3 f0 = mix(vec3(0.04), albedo, metal);
  vec3 F = fresnel(vh, f0);
  vec3 spec = ggx(nh, rough) * smith(nv, nl, rough) * F / (4.0 * nv * nl + 1e-4);
  vec3 kd = (vec3(1.0) - F) * (1.0 - metal);
  return (kd * albedo / PI + spec) * radiance * nl;
}
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
void main(){
  vec4 prim = vCol;
  vec4 c = prim;
  bool realtime = uMaterial.z > 0.5 && uCounts.y != 0;
  if (uU0.x != 0) c = stage(uU0, uU0s, uU0a, texture(uT0, vUV0), c, prim);
  // luz em tempo real: o lightmap (unidade 1 do mapa) sai; a luz vem do sol, das luzes pontuais e do ceu
  if (uU1.x != 0 && !(realtime && uMisc.z == 1)) c = stage(uU1, uU1s, uU1a, texture(uT1, vUV1), c, prim);
  if (KAT_OK && !alpha_ok(c.a)) discard;
  if (realtime) {
    vec3 albedo = c.rgb;
    vec3 n = uMisc.w != 0 && dot(vNrm, vNrm) > 1e-8 ? normalize(vNrm) : normalize(cross(dFdx(vWorld), dFdy(vWorld)));
    vec3 v = normalize(uEye.xyz - vWorld);
    if (dot(n, v) < 0.0) n = -n;
    float rough = clamp(uMaterial.x, 0.05, 1.0), metal = clamp(uMaterial.y, 0.0, 1.0);
    vec3 l = normalize(uSunDir.xyz);
    vec3 col = brdf(n, v, l, albedo, rough, metal, uSunColor.rgb) * shadow_at(vWorld, n, l);
    for (int i = 0; i < 16; ++i) {
      if (i >= uCounts.x) break;
      vec4 pp = uPoints[i * 2], pc = uPoints[i * 2 + 1];
      vec3 d = pp.xyz - vWorld; float dist = length(d);
      if (dist >= pp.w) continue;
      float k = dist / pp.w; float att = (1.0 - k * k); att = att * att / (1.0 + dist * dist * 0.02);
      col += brdf(n, v, d / max(dist, 1e-4), albedo, rough, metal, pc.rgb * pc.w * att);
    }
    vec3 amb = mix(uGround.rgb, uSky.rgb, n.y * 0.5 + 0.5);
    col += amb * albedo * (1.0 - 0.5 * metal) + albedo * uMaterial.w;
    c.rgb = aces(col * uShadow.w);
  }
  if (uAlphaFog.y > 0.5) { float k = clamp((uAlphaFog.w - vEye) / max(uAlphaFog.w - uAlphaFog.z, 0.0001), 0.0, 1.0); c.rgb = mix(uFogColor.rgb, c.rgb, k); }
  oColor = c;
}
)";
    return s;
}

// v24: levar a imagem pronta para a tela com um triangulo (quando a placa nao copia para a tela, ou para girar no celular)
inline std::string glsl_present_vertex() {
    return "#version 450\nlayout(push_constant) uniform P { vec4 rot; } p;\nlayout(location=0) out vec2 vUV;\n"
           "void main(){ vec2 q = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2)); vUV = q; vec2 c = q * 2.0 - 1.0; gl_Position = vec4(p.rot.x * c.x + p.rot.z * c.y, p.rot.y * c.x + p.rot.w * c.y, 0.0, 1.0); }\n";
}
inline std::string glsl_present_fragment() {
    return "#version 450\nlayout(set = 0, binding = 0) uniform sampler2D uT;\nlayout(location=0) in vec2 vUV;\nlayout(location=0) out vec4 oColor;\nvoid main(){ oColor = vec4(texture(uT, vUV).rgb, 1.0); }\n";
}

}  // namespace gfx
