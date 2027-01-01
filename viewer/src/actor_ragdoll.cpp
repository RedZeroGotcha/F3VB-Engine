// v22: ragdoll na morte (ver actor_ragdoll.h).
#include "actor_ragdoll.h"

#include <cstring>

namespace f3v {
namespace {

using rd::V3;

bool invert(const Mat4& a, Mat4& out) {        // inversa 4x4 geral (cofatores)
    const float* m = a.m; float inv[16];
    inv[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    inv[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    inv[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
    inv[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
    float det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
    if (std::fabs(det) < 1e-12f) return false;
    det = 1.f / det;
    for (int i = 0; i < 16; ++i) out.m[i] = inv[i] * det;
    return true;
}

V3 xf(const Mat4& m, float x, float y, float z) {
    return V3(m.m[0]*x + m.m[4]*y + m.m[8]*z + m.m[12], m.m[1]*x + m.m[5]*y + m.m[9]*z + m.m[13], m.m[2]*x + m.m[6]*y + m.m[10]*z + m.m[14]);
}

// ossos-chave -> corpo do ragdoll (nomes do esqueleto humano da demo: HumMSkl/HumFSkl)
enum { B_PELVIS, B_TORSO, B_HEAD, B_UARM_L, B_FARM_L, B_UARM_R, B_FARM_R, B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R, B_FOOT_L, B_FOOT_R, B_COUNT };
const char* const kKey[B_COUNT] = {"Pelvis", "Spine_1", "Head", "L UpperArm", "L Forearm", "R UpperArm", "R Forearm",
                                   "L Thigh", "L Calf", "R Thigh", "R Calf", "L Foot", "R Foot"};

float signed_angle(const V3& a, const V3& b, const V3& ax) { return std::atan2(rd::Dot(rd::Cross(a, b), ax), rd::Dot(a, b)); }

}  // namespace

bool ragdoll_start(Actor& a, ActorRagdoll& R, const float push[3], float force) {
    R.active = false;
    if (a.parts.empty()) { R.why = "sem partes"; return false; }
    Scene& s = a.parts[0].scene;
    if (s.joint_world.size() != s.joints.size() || s.joints.empty()) { R.why = "sem pose"; return false; }
    int key[B_COUNT];
    for (int i = 0; i < B_COUNT; ++i) { key[i] = s.find_joint(kKey[i]); if (key[i] < 0) { R.why = std::string("osso ") + kKey[i] + " nao achado"; return false; } }
    const int neck = s.find_joint("Neck"), hand_l = s.find_joint("L Hand"), hand_r = s.find_joint("R Hand");

    a.model_matrix(R.M.m);
    if (!invert(R.M, R.Minv)) { R.why = "matriz do ator"; return false; }
    // escala mapa -> metros pela pose real (cabeca ate o tornozelo ~ 1,6 m num humano de 1,8 m); a.height vem da caixa da pose de bind
    {
        auto Y = [&](int j) { const Mat4& w = s.joint_world[static_cast<std::size_t>(j)]; return xf(R.M, w.m[12], w.m[13], w.m[14]).y; };
        const float hh = Y(key[B_HEAD]) - 0.5f * (Y(key[B_FOOT_L]) + Y(key[B_FOOT_R]));
        R.k = hh > 1.f ? 1.6f / hh : (a.height > 5.f ? 1.8f / a.height : 0.1f);
    }
    const float k = R.k;
    auto P = [&](int j) { const Mat4& w = s.joint_world[static_cast<std::size_t>(j)]; V3 p = xf(R.M, w.m[12], w.m[13], w.m[14]); return p * k; };

    V3 p[B_COUNT];
    for (int i = 0; i < B_COUNT; ++i) p[i] = P(key[i]);
    const V3 up(0, 1, 0);
    V3 right = rd::Norm(p[B_THIGH_R] - p[B_THIGH_L]);
    if (rd::Len(right) < 0.5f) right = V3(1, 0, 0);
    const V3 fwd = rd::Norm(rd::Cross(up, right));          // como no RPGGL: direita X, cima Y, frente -Z -> frente = cima x direita
    const V3 pneck = neck >= 0 ? P(neck) : (p[B_HEAD] - up * 0.08f);
    const V3 hdir = rd::Norm(p[B_HEAD] - pneck);
    auto end_of = [&](int b, int jhand, int jfrom) { if (jhand >= 0) return P(jhand); V3 d = p[b] - p[jfrom]; return p[b] + d; };
    const V3 hl = end_of(B_FARM_L, hand_l, B_UARM_L), hr = end_of(B_FARM_R, hand_r, B_UARM_R);

    rd::Ragdoll& r = R.r;
    r = rd::Ragdoll();
    r.type = rd::RAG_HUMAN; r.scale = 1.f; r.org = V3(); r.yawR = 0;
    int b[B_COUNT];
    b[B_PELVIS] = r.AddBody(p[B_THIGH_L], p[B_THIGH_R], 0.13f, 7.0f, rd::RP_PELVIS);
    b[B_TORSO] = r.AddBody(p[B_TORSO], pneck, 0.17f, 10.0f, rd::RP_TORSO);
    b[B_HEAD] = r.AddBody(p[B_HEAD], p[B_HEAD] + (rd::Len(hdir) > 0.5f ? hdir : up) * 0.20f, 0.12f, 4.5f, rd::RP_HEAD);
    b[B_UARM_L] = r.AddBody(p[B_UARM_L], p[B_FARM_L], 0.065f, 2.2f, rd::RP_UARM);
    b[B_FARM_L] = r.AddBody(p[B_FARM_L], hl, 0.06f, 1.6f, rd::RP_FARM);
    b[B_UARM_R] = r.AddBody(p[B_UARM_R], p[B_FARM_R], 0.065f, 2.2f, rd::RP_UARM);
    b[B_FARM_R] = r.AddBody(p[B_FARM_R], hr, 0.06f, 1.6f, rd::RP_FARM);
    b[B_THIGH_L] = r.AddBody(p[B_THIGH_L], p[B_SHIN_L], 0.10f, 6.0f, rd::RP_THIGH);
    b[B_SHIN_L] = r.AddBody(p[B_SHIN_L], p[B_FOOT_L], 0.08f, 4.0f, rd::RP_SHIN);
    b[B_THIGH_R] = r.AddBody(p[B_THIGH_R], p[B_SHIN_R], 0.10f, 6.0f, rd::RP_THIGH);
    b[B_SHIN_R] = r.AddBody(p[B_SHIN_R], p[B_FOOT_R], 0.08f, 4.0f, rd::RP_SHIN);
    b[B_FOOT_L] = r.AddBody(p[B_FOOT_L], p[B_FOOT_L] + fwd * 0.22f, 0.06f, 1.2f, rd::RP_FOOT);
    b[B_FOOT_R] = r.AddBody(p[B_FOOT_R], p[B_FOOT_R] + fwd * 0.22f, 0.06f, 1.2f, rd::RP_FOOT);
    const V3 back = fwd * -1.f;
    auto dir = [&](const V3& from, const V3& to) { V3 d = rd::Norm(to - from); return rd::Len(d) > 0.5f ? d : V3(0, -1, 0); };
    r.AddBall(b[B_PELVIS], b[B_TORSO], p[B_TORSO], dir(p[B_TORSO], pneck), fwd, 0.50f, 0.45f);
    r.AddBall(b[B_TORSO], b[B_HEAD], pneck, dir(pneck, p[B_HEAD]), fwd, 0.65f, 0.75f);
    // limites das dobradicas relativos a pose da morte (joelho/cotovelo podem ja estar dobrados)
    // v22.3: o eixo da dobradica sai do proprio membro quando ele ja esta dobrado (o Armstrong morre segurando a minigun com o cotovelo
    // para a frente): com o eixo fixo "direita do corpo" a junta brigava com a pose e injetava energia (corpo quicando, andando sozinho, voando)
    auto hinge = [&](int pa, int ch, const V3& at, const V3& d_par, const V3& d_ch, float lo, float hi) {
        V3 ax = rd::Cross(d_par, d_ch);
        if (rd::Len(ax) > 0.25f) { ax = rd::Norm(ax); if (rd::Dot(ax, right) < 0) ax = ax * -1.f; } else ax = right;
        const float cur = signed_angle(d_par, d_ch, ax);
        r.AddHinge(b[pa], b[ch], at, ax, d_ch, std::min(lo - cur, 0.f), std::max(hi - cur, 0.f));   // a pose da morte sempre cabe no limite
    };
    for (int sd = 0; sd < 2; ++sd) {
        const int U = sd ? B_UARM_R : B_UARM_L, F = sd ? B_FARM_R : B_FARM_L, T = sd ? B_THIGH_R : B_THIGH_L, S = sd ? B_SHIN_R : B_SHIN_L, Ft = sd ? B_FOOT_R : B_FOOT_L;
        const V3 hand = sd ? hr : hl;
        r.AddBall(b[B_TORSO], b[U], p[U], dir(p[U], p[F]), fwd, 1.75f, 1.0f);                                        // ombro
        hinge(U, F, p[F], dir(p[U], p[F]), dir(p[F], hand), 0.0f, 2.5f);                                              // cotovelo
        r.AddBall(b[B_PELVIS], b[T], p[T], dir(p[T], p[S]), fwd, 1.15f, 0.55f);                                       // quadril
        hinge(T, S, p[S], dir(p[T], p[S]), dir(p[S], p[Ft]), -2.4f, 0.0f);                                            // joelho
        r.AddBall(b[S], b[Ft], p[Ft], dir(p[S], p[Ft]), back, 0.60f, 0.35f);                                          // tornozelo
    }
    const V3 pv = rd::Norm(V3(push[0], 0, push[2]));
    for (int i = 0; i < r.nb; ++i) { R.x0[i] = r.b[i].x; R.q0[i] = r.b[i].q; }
    r.Impulse(p[B_TORSO] + up * 0.2f, pv, force);

    // cada junta de cada parte segue o corpo do ancestral-chave mais proximo (mesmos nomes de osso em todas as partes)
    R.body_of.assign(a.parts.size(), {});
    R.death_world.assign(a.parts.size(), {});
    for (std::size_t pi = 0; pi < a.parts.size(); ++pi) {
        Scene& ps = a.parts[pi].scene;
        if (ps.joint_world.size() != ps.joints.size()) continue;
        int pk[B_COUNT];
        for (int i = 0; i < B_COUNT; ++i) pk[i] = ps.find_joint(kKey[i]);
        std::vector<int>& bo = R.body_of[pi];
        bo.assign(ps.joints.size(), -1);
        for (std::size_t j = 0; j < ps.joints.size(); ++j) {
            int c = static_cast<int>(j), found = -1;
            for (int guard = 0; c >= 0 && guard < 256 && found < 0; ++guard) {
                for (int i = 0; i < B_COUNT; ++i) if (pk[i] == c) { found = i; break; }
                c = ps.joints[static_cast<std::size_t>(c)].parent;
            }
            bo[j] = found >= 0 ? found : B_PELVIS;      // raiz/Bip acima da pelve vai com a pelve
        }
        R.death_world[pi] = ps.joint_world;
    }
    R.active = true;
    R.last_t = -1;
    R.why.clear();
    return true;
}

void ragdoll_update(Actor& a, ActorRagdoll& R, double now, const std::function<float(float, float, float)>& ground_map) {
    if (!R.active) return;
    const float k = R.k;
    if (R.last_t >= 0) {
        float dt = static_cast<float>(now - R.last_t);
        if (dt > 0) R.r.Step(dt, [&](float x, float z, float yref) { return ground_map(x / k, z / k, yref / k) * k; });
    }
    R.last_t = now;
    if (!R.r.Finite()) { R.active = false; return; }   // nunca deixa NaN chegar no desenho: fica a ultima pose boa
    Mat4 D[B_COUNT];
    for (int i = 0; i < B_COUNT && i < R.r.nb; ++i) {
        const rd::Quat dq = rd::Normalize(R.r.b[i].q * rd::Conj(R.q0[i]));
        const V3 x0m = R.x0[i] * (1.f / k), rx = rd::Rotate(dq, x0m), xn = R.r.b[i].x * (1.f / k);
        const float t[3] = {xn.x - rx.x, xn.y - rx.y, xn.z - rx.z}, q[4] = {dq.x, dq.y, dq.z, dq.w}, sc[3] = {1, 1, 1};
        D[i] = mul(R.Minv, mul(compose_trs(t, q, sc), R.M));    // esqueleto -> esqueleto (move o osso junto do corpo)
    }
    for (std::size_t pi = 0; pi < a.parts.size() && pi < R.body_of.size(); ++pi) {
        Scene& ps = a.parts[pi].scene;
        const std::vector<int>& bo = R.body_of[pi];
        if (bo.size() != ps.joints.size() || R.death_world[pi].size() != ps.joints.size()) continue;
        ps.joint_world.resize(ps.joints.size()); ps.joint_skin.resize(ps.joints.size());
        for (std::size_t j = 0; j < ps.joints.size(); ++j) {
            ps.joint_world[j] = mul(D[bo[j]], R.death_world[pi][j]);
            Mat4 ibm; std::memcpy(ibm.m, ps.joints[j].ibm, sizeof ibm.m);
            ps.joint_skin[j] = mul(ps.joint_world[j], ibm);
        }
    }
}

}  // namespace f3v
