// v23.1: os shaders da frente grafica em HLSL (Direct3D 12), a MESMA logica de shaders_glsl.h (combine das 2 unidades, teste de alfa,
// neblina, texgen; luz em tempo real com PBR, sol com sombra PCF 3x3, luzes pontuais, ambiente hemisferico, ACES).
// Compilados na hora pelo D3DCompile (d3dcompiler_47.dll, que vem com o Windows 10/11), alvo vs_5_0 / ps_5_0.
// Convencoes: matrizes em column_major (o mesmo arranjo de memoria do OpenGL: mul(M, v) == M * v); profundidade 0..1 como no Vulkan;
// a imagem de sombra tem a linha 0 em cima (uv.y invertido).
// Registradores: b0 = Draw, b1 = Frame, t0/s0 = unidade 0, t1/s1 = unidade 1, t2/s2 = mapa de sombra (amostrador de comparacao).
#pragma once
#include <string>

namespace gfx {

inline std::string hlsl_common() {
    return R"(
cbuffer Draw : register(b0) {
  column_major float4x4 uMVP; column_major float4x4 uMV; column_major float4x4 uWorld; float4 uGenS; float4 uGenT;
  int4 uU0; int4 uU0s; int4 uU0a; int4 uU1; int4 uU1s; int4 uU1a; int4 uMisc;
  float4 uAlphaFog; float4 uFogColor; float4 uMaterial;
};
cbuffer Frame : register(b1) {
  column_major float4x4 uLightVP; float4 uSunDir; float4 uSunColor; float4 uSky; float4 uGround; float4 uEye; float4 uShadow; int4 uCounts;
  float4 uPoints[32];
};
Texture2D uT0 : register(t0); SamplerState sT0 : register(s0);
Texture2D uT1 : register(t1); SamplerState sT1 : register(s1);
Texture2D<float> uShadowMap : register(t2); SamplerComparisonState sShadow : register(s2);
struct VIn { float3 pos : POSITION; float3 nrm : NORMAL; float2 uv0 : TEXCOORD0; float2 uv1 : TEXCOORD1; float4 col : COLOR; };
struct VOut { float4 pos : SV_Position; float4 col : COLOR; float2 uv0 : TEXCOORD0; float2 uv1 : TEXCOORD1; float eye : TEXCOORD2;
              float3 world : TEXCOORD3; float3 nrm : TEXCOORD4; };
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
}

inline std::string hlsl_vertex(bool shadow, bool skin = false) {
    std::string s = hlsl_common();
    if (skin) s += "cbuffer Skin : register(b2) { float4 uSkLight; float4 uSkAmb; float4 uSkDiff; float4 uSkAlpha; float4 uBones[192]; };\n";      // v24.1
    s += R"(
VOut main(VIn i) {
  VOut o;
)";
    if (skin) s += R"(
  int bi = (int)(i.uv1.x + 0.5), bw = (int)(i.uv1.y + 0.5);
  float4 w = float4(bw & 255, (bw >> 8) & 255, (bw >> 16) & 255, 0) / 255.0; w.w = max(0.0, 1.0 - w.x - w.y - w.z);
  int b0 = (bi & 63) * 3, b1 = ((bi >> 6) & 63) * 3, b2 = ((bi >> 12) & 63) * 3, b3 = ((bi >> 18) & 63) * 3;
  float4 r0 = uBones[b0] * w.x + uBones[b1] * w.y + uBones[b2] * w.z + uBones[b3] * w.w;
  float4 r1 = uBones[b0 + 1] * w.x + uBones[b1 + 1] * w.y + uBones[b2 + 1] * w.z + uBones[b3 + 1] * w.w;
  float4 r2 = uBones[b0 + 2] * w.x + uBones[b1 + 2] * w.y + uBones[b2 + 2] * w.z + uBones[b3 + 2] * w.w;
  float4 p0 = float4(i.pos, 1.0); float4 p = float4(dot(r0, p0), dot(r1, p0), dot(r2, p0), 1.0);
  float3 n = float3(dot(r0.xyz, i.nrm), dot(r1.xyz, i.nrm), dot(r2.xyz, i.nrm)); n = n / max(length(n), 1e-9);
  o.col = float4(min(float3(1, 1, 1), uSkAmb.rgb + uSkDiff.rgb * max(0.0, dot(n, uSkLight.xyz))), i.col.a * uSkAlpha.x);
  i.uv1 = float2(0, 0);
)";
    else s += "  float4 p = float4(i.pos, 1.0); float3 n = i.nrm;\n  o.col = i.col;\n";
    s += R"(
  o.uv0 = uMisc.y != 0 ? float2(dot(uGenS, p), dot(uGenT, p)) : i.uv0;
  o.uv1 = i.uv1;
  o.eye = -mul(uMV, p).z;
  float4 wp = mul(uWorld, p); o.world = wp.xyz; o.nrm = mul((float3x3)uWorld, n);
)";
    if (shadow) s += "  o.pos = mul(uLightVP, wp);\n";
    else s += "  o.pos = mul(uMVP, p);\n  o.pos.z = (o.pos.z + o.pos.w) * 0.5;\n";
    s += "  return o;\n}\n";
    return s;
}

inline std::string hlsl_pixel(bool shadow) {
    std::string s = hlsl_common();
    if (shadow) {
        s += R"(
float4 main(VOut i) : SV_Target {
  float a = i.col.a;
  if (uU0.x != 0) a *= uT0.Sample(sT0, i.uv0).a;
  if (!alpha_ok(a)) discard;
  return float4(1, 1, 1, 1);
}
)";
        return s;
    }
    s += R"(
float4 arg_of(int src, float4 tex, float4 prev, float4 prim) { return src == 0 ? tex : (src == 1 ? prev : (src == 2 ? prim : float4(1, 1, 1, 1))); }
float3 rgb_op(float4 a, int op) { return op == 0 ? a.rgb : (op == 1 ? float3(1, 1, 1) - a.rgb : (op == 2 ? a.aaa : (1.0 - a.aaa))); }
float a_op(float4 a, int op) { return (op == 1 || op == 3) ? 1.0 - a.a : a.a; }
float4 stage(int4 u, int4 us, int4 ua, float4 tex, float4 prev, float4 prim) {
  float3 r0 = rgb_op(arg_of(us.x, tex, prev, prim), us.y);
  float3 r1 = rgb_op(arg_of(us.z, tex, prev, prim), us.w);
  float a0 = a_op(arg_of(ua.x, tex, prev, prim), ua.y);
  float a1 = a_op(arg_of(ua.z, tex, prev, prim), ua.w);
  float3 rgb = u.y == 1 ? r0 : (u.y == 2 ? r0 + r1 : r0 * r1);
  float al = u.z == 1 ? a0 : (u.z == 2 ? a0 + a1 : a0 * a1);
  return saturate(float4(rgb * ((float)u.w / 100.0), al));
}
static const float PI = 3.14159265;
float shadow_at(float3 wp, float3 n, float3 l) {
  if (uSunColor.w < 0.5) return 1.0;
  float4 lp = mul(uLightVP, float4(wp + n * 0.06, 1.0));
  float3 c = lp.xyz / lp.w;
  float2 uv = c.xy * 0.5 + 0.5;
  uv.y = 1.0 - uv.y;
  if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || c.z > 1.0) return 1.0;
  float bias = uShadow.y * (1.0 + 2.0 * (1.0 - max(dot(n, l), 0.0)));
  float ref = c.z - bias;
  float sum = 0.0;
  [unroll] for (int y = -1; y <= 1; ++y) [unroll] for (int x = -1; x <= 1; ++x)
    sum += uShadowMap.SampleCmpLevelZero(sShadow, uv + float2((float)x, (float)y) * uShadow.x * uShadow.z, ref);
  return sum / 9.0;
}
float ggx(float nh, float r) { float a = r * r; float a2 = a * a; float d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (PI * d * d + 1e-5); }
float smith(float nv, float nl, float r) { float k = (r + 1.0) * (r + 1.0) / 8.0; return (nv / (nv * (1.0 - k) + k)) * (nl / (nl * (1.0 - k) + k)); }
float3 fresnel(float vh, float3 f0) { return f0 + (float3(1, 1, 1) - f0) * pow(1.0 - vh, 5.0); }
float3 brdf(float3 n, float3 v, float3 l, float3 albedo, float rough, float metal, float3 radiance) {
  float3 h = normalize(v + l);
  float nl = max(dot(n, l), 0.0), nv = max(dot(n, v), 0.001), nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0);
  if (nl <= 0.0) return float3(0, 0, 0);
  float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metal);
  float3 F = fresnel(vh, f0);
  float3 spec = ggx(nh, rough) * smith(nv, nl, rough) * F / (4.0 * nv * nl + 1e-4);
  float3 kd = (float3(1, 1, 1) - F) * (1.0 - metal);
  return (kd * albedo / PI + spec) * radiance * nl;
}
float3 aces(float3 x) { return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14)); }
float4 main(VOut i) : SV_Target {
  float4 prim = i.col;
  float4 c = prim;
  bool realtime = uMaterial.z > 0.5 && uCounts.y != 0;
  if (uU0.x != 0) c = stage(uU0, uU0s, uU0a, uT0.Sample(sT0, i.uv0), c, prim);
  if (uU1.x != 0 && !(realtime && uMisc.z == 1)) c = stage(uU1, uU1s, uU1a, uT1.Sample(sT1, i.uv1), c, prim);
  if (!alpha_ok(c.a)) discard;
  if (realtime) {
    float3 albedo = c.rgb;
    float3 n = (uMisc.w != 0 && dot(i.nrm, i.nrm) > 1e-8) ? normalize(i.nrm) : normalize(cross(ddx(i.world), ddy(i.world)));
    float3 v = normalize(uEye.xyz - i.world);
    if (dot(n, v) < 0.0) n = -n;
    float rough = clamp(uMaterial.x, 0.05, 1.0), metal = saturate(uMaterial.y);
    float3 l = normalize(uSunDir.xyz);
    float3 col = brdf(n, v, l, albedo, rough, metal, uSunColor.rgb) * shadow_at(i.world, n, l);
    [loop] for (int k = 0; k < 16; ++k) {
      if (k >= uCounts.x) break;
      float4 pp = uPoints[k * 2], pc = uPoints[k * 2 + 1];
      float3 d = pp.xyz - i.world; float dist = length(d);
      if (dist < pp.w) {
        float q = dist / pp.w; float att = (1.0 - q * q); att = att * att / (1.0 + dist * dist * 0.02);
        col += brdf(n, v, d / max(dist, 1e-4), albedo, rough, metal, pc.rgb * pc.w * att);
      }
    }
    float3 amb = lerp(uGround.rgb, uSky.rgb, n.y * 0.5 + 0.5);
    col += amb * albedo * (1.0 - 0.5 * metal) + albedo * uMaterial.w;
    c.rgb = aces(col * uShadow.w);
  }
  if (uAlphaFog.y > 0.5) { float k = saturate((uAlphaFog.w - i.eye) / max(uAlphaFog.w - uAlphaFog.z, 0.0001)); c.rgb = lerp(uFogColor.rgb, c.rgb, k); }
  return c;
}
)";
    return s;
}

}  // namespace gfx
