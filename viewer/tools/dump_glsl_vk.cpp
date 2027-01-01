// v23.1: imprime os shaders GLSL do alvo Vulkan (gfx/shaders_glsl.h) para o glslangValidator gerar o SPIR-V (tools/gerar_spirv.sh).
#include <cstdio>
#include <fstream>
#include <string>
#include "../src/gfx/shaders_glsl.h"
int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    const struct { const char* name; std::string src; } outs[] = {
        {"main.vert", gfx::glsl_vertex(gfx::GLSL_VK, false)}, {"main.frag", gfx::glsl_fragment(gfx::GLSL_VK, false)},
        {"shadow.vert", gfx::glsl_vertex(gfx::GLSL_VK, true)}, {"shadow.frag", gfx::glsl_fragment(gfx::GLSL_VK, true)}};
    for (const auto& o : outs) { std::ofstream f(dir + "/" + o.name); f << o.src; }
    std::printf("4 shaders em %s\n", dir.c_str());
    return 0;
}
