#!/usr/bin/env python3
# v23.1: gera os icones do Linux e do Android a partir da logo do F3VB.exe (viewer/res/f3vb.ico, a mesma do .rc do Windows):
#   viewer/res/f3vb_256.png                       - AppImage (f3vb.png / .DirIcon) e pacotes do Linux
#   viewer/res/f3vb_icon.h                        - _NET_WM_ICON da janela X11 (ARGB 32x32 e 64x64, embutido no binario)
#   android/app/src/main/res/mipmap-*/ic_launcher.png  (48/72/96/144/192 px)
# Precisa do Pillow (pip install pillow). Rode da raiz do projeto: python tools/gerar_icones.py
import os, sys
from PIL import Image

root = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
ico = os.path.join(root, 'viewer', 'res', 'f3vb.ico')
im = Image.open(ico)
im.size = max(im.ico.sizes())            # o maior desenho do .ico (256x256)
im.load()
im = im.convert('RGBA')
out256 = os.path.join(root, 'viewer', 'res', 'f3vb_256.png')
im.save(out256)
print('gerado', out256)

for d, px in (('mdpi', 48), ('hdpi', 72), ('xhdpi', 96), ('xxhdpi', 144), ('xxxhdpi', 192)):
    p = os.path.join(root, 'android', 'app', 'src', 'main', 'res', 'mipmap-' + d)
    os.makedirs(p, exist_ok=True)
    im.resize((px, px), Image.LANCZOS).save(os.path.join(p, 'ic_launcher.png'))
    print('gerado', os.path.join(p, 'ic_launcher.png'))

hdr = os.path.join(root, 'viewer', 'res', 'f3vb_icon.h')
with open(hdr, 'w', newline='\n') as f:
    f.write('// GERADO por tools/gerar_icones.py a partir de viewer/res/f3vb.ico (a logo do F3VB.exe). Nao edite a mao.\n')
    f.write('// _NET_WM_ICON: largura, altura e os pixels ARGB (um por "long" no X11), 32x32 e 64x64.\n#pragma once\n#include <cstdint>\n')
    f.write('inline constexpr std::uint32_t kF3vbIcon[] = {\n')
    for s in (32, 64):
        r = im.resize((s, s), Image.LANCZOS)
        raw = r.tobytes()
        px = [tuple(raw[i:i + 4]) for i in range(0, len(raw), 4)]
        f.write('    %d, %d,\n' % (s, s))
        for i in range(0, len(px), 8):
            f.write('    ' + ', '.join('0x%02X%02X%02X%02Xu' % (a, rr, g, b) for (rr, g, b, a) in px[i:i + 8]) + ',\n')
    f.write('};\n')
print('gerado', hdr)
