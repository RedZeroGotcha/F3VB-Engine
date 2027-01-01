#!/usr/bin/env python3
"""v24: gera viewer/src/gfx/vk_spirv.h a partir de viewer/src/gfx/shaders_glsl.h (precisa de g++ e glslangValidator; opcional: spirv-opt).
Uso: python3 tools/gerar_spirv.py"""
import os, shutil, struct, subprocess, tempfile
raiz = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
G = os.path.join(raiz, "viewer", "src", "gfx")
L = [("main_vert", "vert", "glsl_vertex(GLSL_VK, false)"), ("main_frag", "frag", "glsl_fragment(GLSL_VK, false, 0)"), ("fixed_frag", "frag", "glsl_fragment(GLSL_VK, false, 1)"),
     ("ui_frag", "frag", "glsl_fragment(GLSL_VK, false, 2)"), ("shadow_vert", "vert", "glsl_vertex(GLSL_VK, true)"), ("skin_vert", "vert", "glsl_vertex(GLSL_VK, false, true)"), ("skin_shadow_vert", "vert", "glsl_vertex(GLSL_VK, true, true)"), ("shadow_frag", "frag", "glsl_fragment(GLSL_VK, true)"),
     ("present_vert", "vert", "glsl_present_vertex()"), ("present_frag", "frag", "glsl_present_fragment()")]
with tempfile.TemporaryDirectory() as d:
    src = '#include "%s"\n#include <cstdio>\nusing namespace gfx;\nstatic void w(const char* n, const std::string& s) { FILE* f = std::fopen(n, "wb"); std::fwrite(s.data(), 1, s.size(), f); std::fclose(f); }\nint main() {\n' % os.path.join(G, "shaders_glsl.h").replace("\\", "/")
    for n, st, e in L: src += '  w("%s/%s.%s", %s);\n' % (d, n, st, e)
    open(d + "/g.cpp", "w").write(src + "}\n")
    subprocess.check_call(["g++", "-std=c++20", d + "/g.cpp", "-o", d + "/g"]); subprocess.check_call([d + "/g"])
    o = "// GERADO por tools/gerar_spirv.py a partir de shaders_glsl.h (glslangValidator -V, Vulkan 1.0). Nao editar.\n#pragma once\n#include <cstdint>\nnamespace gfx {\n"
    for n, st, e in L:
        spv = "%s/%s.spv" % (d, n)
        subprocess.check_call(["glslangValidator", "-V", "--target-env", "vulkan1.0", "-g0", "%s/%s.%s" % (d, n, st), "-o", spv], stdout=subprocess.DEVNULL)
        if shutil.which("spirv-opt"): subprocess.check_call(["spirv-opt", "-O", spv, "-o", spv])
        b = open(spv, "rb").read(); v = struct.unpack("<%dI" % (len(b) // 4), b)
        o += "inline constexpr std::uint32_t kSpv_%s[] = {   // %d bytes\n" % (n, len(b))
        for i in range(0, len(v), 16): o += "    " + ",".join("0x%x" % x for x in v[i:i + 16]) + ",\n"
        o += "};\n"; print(n, len(b))
    open(os.path.join(G, "vk_spirv.h"), "w").write(o + "}  // namespace gfx\n")
