// v22.3: desenho dos lotes de efeitos (vfx.h) em OpenGL de funcao fixa.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "vfx.h"

#ifndef APIENTRY
#define APIENTRY
#endif

namespace f3v {
// tex: nome da textura (minusculo, ex.: "fo3_fx.tga") -> id OpenGL (0 = sem textura)
void vfx_gl_draw(const std::vector<VfxBatch>& batches, const std::function<unsigned(const std::string&)>& tex);
// opcional: entrega o glBlendEquation (Linux/Android); no Windows ele e buscado sozinho por wglGetProcAddress
void vfx_gl_set_blend_equation(void* fn);
}  // namespace f3v
