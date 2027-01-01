// v22.3: desenho dos efeitos (vfx.h) em OpenGL de funcao fixa (o mesmo caminho do mapa e dos personagens).
#ifndef NOMINMAX
#define NOMINMAX             // v23.3: (no Windows) sem as macros min/max do windows.h
#endif
#include <windows.h>          // Windows: o de verdade; Linux: src/posix/windows.h (wglGetProcAddress -> glXGetProcAddressARB)
#include <GL/gl.h>
#include "vfx_gl.h"

#ifndef GL_FUNC_ADD
#define GL_FUNC_ADD 0x8006
#endif
#ifndef GL_FUNC_REVERSE_SUBTRACT
#define GL_FUNC_REVERSE_SUBTRACT 0x800B
#endif

namespace f3v {

namespace {
#ifdef F3VB_GFX
typedef void (*PFN_BlendEq)(GLenum);
#else
typedef void(APIENTRY* PFN_BlendEq)(GLenum);
#endif
PFN_BlendEq g_blend_eq = nullptr;
bool g_blend_eq_tried = false;
}  // namespace

void vfx_gl_set_blend_equation(void* fn) { g_blend_eq = reinterpret_cast<PFN_BlendEq>(fn); g_blend_eq_tried = true; }

void vfx_gl_draw(const std::vector<VfxBatch>& batches, const std::function<unsigned(const std::string&)>& tex) {
    if (batches.empty()) return;
    if (!g_blend_eq_tried) { g_blend_eq_tried = true; 
#ifdef F3VB_GFX
        g_blend_eq = &fx_glBlendEquation;
#else
        g_blend_eq = reinterpret_cast<PFN_BlendEq>(wglGetProcAddress("glBlendEquation"));
#endif
    }
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.003f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    for (const VfxBatch& b : batches) {
        if (b.v.empty()) continue;
        const unsigned id = tex ? tex(b.texture) : 0;
        if (id) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, id); } else glDisable(GL_TEXTURE_2D);
        if (b.phase == VFX_REVSUB) {
            if (!g_blend_eq) continue;                 // sem glBlendEquation nao ha como subtrair: a marca de queimado fica de fora
            g_blend_eq(GL_FUNC_REVERSE_SUBTRACT);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        } else {
            if (g_blend_eq) g_blend_eq(GL_FUNC_ADD);
            if (b.phase == VFX_ADD) glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            else if (b.phase == VFX_OPAQUE) glBlendFunc(GL_ONE, GL_ZERO);
            else glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        glBegin(GL_TRIANGLES);
        for (std::size_t i = 0; i + 9 <= b.v.size(); i += 9) {
            const float* v = &b.v[i];
            glColor4f(v[5] > 1.f ? 1.f : v[5], v[6] > 1.f ? 1.f : v[6], v[7] > 1.f ? 1.f : v[7], v[8]);
            glTexCoord2f(v[3], v[4]);
            glVertex3f(v[0], v[1], v[2]);
        }
        glEnd();
    }
    if (g_blend_eq) g_blend_eq(GL_FUNC_ADD);
    glDepthMask(GL_TRUE);
    glPopAttrib();
}

}  // namespace f3v
