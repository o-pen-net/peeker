#!/usr/bin/env python3
"""Make include/font.h: two bitmap fonts for the round screen's status text.
   BIG   12 x 20, from DejaVu Sans Mono Bold (about 2.2 mm tall on the 0.71 inch screen)
   SMALL  8 x 16, GNU Unifont, which is a true bitmap font so every pixel is as drawn
Run with python3 tools/mkfont.py (needs Pillow; DejaVu Sans Mono and GNU Unifont installed)"""
from PIL import Image, ImageDraw, ImageFont
import numpy as np, os
OUT = os.path.join(os.path.dirname(__file__), "..", "include", "font.h")

def glyphs(path, px, w, h, dy, thr):
    f = ImageFont.truetype(path, px); rows = []
    for c in range(32, 127):
        im = Image.new("L", (w * 3, h * 3), 0); d = ImageDraw.Draw(im)
        adv = f.getlength(chr(c)); d.text((w + (w - adv) / 2, h + dy), chr(c), font=f, fill=255)
        a = np.array(im)[h:2 * h, w:2 * w] >= thr
        rows.append([int("".join("1" if v else "0" for v in r), 2) for r in a])
    return rows

big = glyphs("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 18, 12, 20, -1, 110)
small = glyphs("/usr/share/fonts/opentype/unifont/unifont.otf", 16, 8, 16, 0, 128)
with open(OUT, "w") as o:
    o.write("// Made by tools/mkfont.py, do not edit. ASCII 32..126, one value per row, highest used bit = left pixel.\n#pragma once\n#include <stdint.h>\n")
    o.write("static const uint16_t FONT_BIG[95][20] = {\n" + "".join("  {" + ",".join(f"0x{v:03X}" for v in g) + "},\n" for g in big) + "};\n")
    o.write("static const uint8_t FONT_SMALL[95][16] = {\n" + "".join("  {" + ",".join(f"0x{v:02X}" for v in g) + "},\n" for g in small) + "};\n")
print("wrote", os.path.abspath(OUT))
