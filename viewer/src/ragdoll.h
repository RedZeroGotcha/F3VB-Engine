// v22: ragdoll de corpos rigidos (XPBD) vindo do RPGGL (engine_test/rpggl/src/ragdoll.*, do proprio autor do F3VB Engine).
// Porte: namespace f3v::rd, matematica propria (V3), e o chao vem de uma funcao (no F3VB: Ground::height do mapa, em metros).
// Sem as paredes/colisores do mundo do RPGGL (so chao). Unidades: metros, Y para cima, gravidade 14 m/s2 (como no RPGGL).
#pragma once
#include <cmath>
#include <functional>

namespace f3v { namespace rd {

struct V3 {
    float x, y, z;
    V3() : x(0), y(0), z(0) {}
    V3(float X, float Y, float Z) : x(X), y(Y), z(Z) {}
    V3 operator+(const V3& o) const { return V3(x + o.x, y + o.y, z + o.z); }
    V3 operator-(const V3& o) const { return V3(x - o.x, y - o.y, z - o.z); }
    V3 operator*(float s) const { return V3(x * s, y * s, z * s); }
    V3& operator+=(const V3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    V3& operator-=(const V3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
};
inline float Dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(const V3& a, const V3& b) { return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
inline float Len(const V3& a) { return std::sqrt(Dot(a, a)); }
inline V3 Norm(const V3& a) { float l = Len(a); return l > 1e-8f ? a * (1.0f / l) : V3(0, 0, 0); }
inline float Clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float Maxf(float a, float b) { return a > b ? a : b; }
inline float Minf(float a, float b) { return a < b ? a : b; }
inline int Maxi(int a, int b) { return a > b ? a : b; }
using GroundFn = std::function<float(float x, float z, float y_ref)>;   // altura do chao (metros) sob x,z perto de y_ref


struct Quat {
    float w, x, y, z;
    Quat() : w(1), x(0), y(0), z(0) {}
    Quat(float W, float X, float Y, float Z) : w(W), x(X), y(Y), z(Z) {}
};
Quat  operator*(const Quat& a, const Quat& b);
Quat  Conj(const Quat& q);
Quat  Normalize(const Quat& q);
V3  Rotate(const Quat& q, const V3& v);
Quat  FromTo(const V3& a, const V3& b);

enum RagType { RAG_HUMAN, RAG_QUAD };
enum RagPart { RP_PELVIS, RP_TORSO, RP_HEAD, RP_UARM, RP_FARM, RP_THIGH, RP_SHIN, RP_FOOT, RP_TAIL, RP_LEG };
static const int RAG_MAXB = 14, RAG_MAXJ = 14;

struct RBody {
    V3 x, xp, v, w; Quat q, qp;          // posicao do centro de massa, velocidade linear/angular, orientacao
    float invM; V3 invI;                 // inverso da massa; inverso da inercia (diagonal, no referencial local)
    float r, hl;                           // capsula: raio e meio-comprimento do segmento (eixo local Y)
    float sx, sz; int part; bool contact;  // sx,sz: achatamento so da malha de render
};
struct RJoint {
    short a, b; unsigned char type;        // 0 = esfera (cone+torcao), 1 = dobradica
    V3 la, lb;                           // ancoras (locais a cada corpo)
    V3 axA, axB, refA, refB;             // eixo de torcao/dobradica e vetor de referencia (locais)
    float swing, twist, lo, hi, compliance;
};

struct Ragdoll {
    int type, nb, nj; float scale, age, calmT, lastSpeed; bool asleep;
    RBody b[RAG_MAXB]; RJoint j[RAG_MAXJ];
    Ragdoll();
    void BuildHuman(const V3& feetPos, float yaw, float scale, const V3& vel);
    void BuildQuad(const V3& feetPos, float yaw, float scale, const V3& vel);
    void Impulse(const V3& at, const V3& dir, float force);     // empurrao linear + giro (braco de alavanca)
    void Step(float dt, const GroundFn& ground);
    V3 Pelvis() const;
    bool Finite() const;
    float MaxJointError() const;                                   // maior separacao (m) entre as duas ancoras de uma junta
    // construcao
    int  AddBody(const V3& A, const V3& B, float r, float mass, int part, float sx = 1, float sz = 1);   // A,B = extremos do osso (repouso)
    void AddBall(int a, int bb, const V3& anchor, const V3& twistDir, const V3& refDir, float swing, float twist, float compliance = 1e-6f);
    void AddHinge(int a, int bb, const V3& anchor, const V3& axis, const V3& refDir, float lo, float hi, float compliance = 1e-6f);
    V3 Tw(const V3& l) const;          // ponto local de repouso -> mundo
    V3 Dw(const V3& l) const;          // direcao local de repouso -> mundo
    V3 org; float yawR;
};

}}  // namespace f3v::rd
