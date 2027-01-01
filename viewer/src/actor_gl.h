// v20: desenho dos atores (actor.h) com OpenGL 1.x: skinning na CPU (Scene::skin), luz difusa simples por vertice
// (a demo ilumina personagens com uma luz direcional + ambiente; os mapas ja vem com a luz pronta nos lightmaps),
// textura modulada pela luz, corte de alfa (cabelos, barba) e mistura nos materiais ALPHABLEND.
#pragma once
#include <vector>

#include "actor.h"
#include "gfx/gfx.h"

namespace f3v {

// v24.1: a geometria de uma parte na placa (vertices em repouso + ossos) e os 3 niveis de detalhe de cada malha
struct ActorGpuMesh { bool ok = false; std::uint32_t base = 0, first[3] = {0, 0, 0}, count[3] = {0, 0, 0}; int bones = 0; float reach = 0; };
struct ActorGpuPart { gfx::SkinMesh mesh; std::vector<ActorGpuMesh> m; };
struct ActorGL {
    std::vector<ActorGpuPart> part_gpu; ActorGpuPart weapon_gpu;
    std::vector<std::vector<unsigned>> part_tex;      // por parte: textura do OpenGL de cada textura da cena
    std::vector<unsigned> weapon_tex;
    bool uploaded = false;
};

struct ActorLight {
    float dir[3] = {-0.45f, -0.8f, 0.4f};             // direcao da luz (para onde ela vai), no mundo
    float ambient[3] = {0.9f, 0.9f, 0.95f};            // luz ambiente (o material ambiente da demo e 0,5)
    float diffuse[3] = {0.75f, 0.72f, 0.65f};
    // v23: efeitos (VEG) sobre o modelo
    bool override_color = false;                       // a cor do efeito no lugar da luz (modeleffect "highlight" com IgnoreLighting/UseColor)
    float color[4] = {1, 1, 1, 1};
    int mode = 0;                                      // 0 normal | 1 = todas as malhas somando (RP_BLEND_ADD) | 2 = todas misturadas (alfa)
    const float* matrix = nullptr;                     // matriz pronta (modelo de efeito: base + escala por eixo); nullptr = a do ator
    bool realtime = false;                             // v23.1: luz de verdade: manda as normais e a cor do material (o shader ilumina)
};

void actor_gl_upload(const Actor& a, ActorGL& g, float aniso);
void actor_gl_release(ActorGL& g);
// desenha com a camera ja montada (matriz MODELVIEW = camera)
void actor_gl_draw(const Actor& a, const ActorGL& g, const ActorLight& light, bool blend_pass);

void actor_gl_set_gpu(bool skinning, bool lod);                    // v24.1: GpuSkinning, LOD
struct ActorGLStats { std::size_t gpu = 0, cpu = 0, lod[3] = {0, 0, 0}, tris = 0; double ms = 0, build_ms = 0; };
ActorGLStats actor_gl_take_stats();                                // malhas desenhadas desde a ultima leitura
void actor_gl_set_culling(bool on);                                // v24: Culling=0 desenha tudo (comparar)
std::size_t actor_gl_take_culled();                                // malhas puladas desde a ultima leitura

}  // namespace f3v
