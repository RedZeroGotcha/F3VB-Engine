// v22: ragdoll na morte dos personagens (opcao Ragdoll=1 no F3VB.ini; padrao 0 = animacao de morte original da demo).
// O ragdoll do RPGGL (ragdoll.h) e montado a partir da POSE ATUAL dos ossos do esqueleto Granny no momento da morte
// (Pelvis, Spine_1, Head, L/R UpperArm, Forearm, Hand, Thigh, Calf, Foot), recebe o empurrao do golpe e, a cada quadro, move os ossos:
// cada osso segue o corpo rigido do seu ancestral mais proximo que tem corpo (dedos seguem o antebraco, clavicula o tronco...).
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "actor.h"
#include "ragdoll.h"
#include "vmath.h"

namespace f3v {

struct ActorRagdoll {
    rd::Ragdoll r;
    bool active = false;
    double last_t = 0;
    float k = 0.1f;                                   // unidades do mapa -> metros (o humano da demo tem ~18 unidades = 1,8 m)
    rd::V3 x0[rd::RAG_MAXB]; rd::Quat q0[rd::RAG_MAXB];    // pose de cada corpo no momento da morte
    std::vector<std::vector<int>> body_of;            // por parte, por junta: corpo que move a junta (-1 = parado)
    std::vector<std::vector<Mat4>> death_world;       // por parte: joint_world na morte (espaco do esqueleto)
    Mat4 M, Minv;                                     // ator (esqueleto -> mapa) e inversa
    std::string why;                                  // por que nao montou (log)
};

// Monta o ragdoll a partir da pose atual. push = direcao do golpe (mapa), forca em m/s. false se o esqueleto nao for humano.
bool ragdoll_start(Actor& a, ActorRagdoll& R, const float push[3], float force);
// Avanca a fisica e escreve a pose nos ossos (joint_world/joint_skin de cada parte). ground(x,z,yref) em unidades do MAPA.
void ragdoll_update(Actor& a, ActorRagdoll& R, double now, const std::function<float(float, float, float)>& ground_map);

}  // namespace f3v
