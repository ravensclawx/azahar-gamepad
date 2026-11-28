#!/usr/bin/env python3
"""Azahar's GamePad app's pictures, from Azahar's own logo (dist/azahar.png): the logo 192 x 192 over black, in RGB565
-> azahar_logo.h (the waiting screen), and the 64 x 64 icon on white -> icon.png (the Homebrew Menu). Run it again if
the logo changes."""
import os
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
S = 192
src = Image.open(os.path.join(HERE, "..", "dist", "azahar.png")).convert("RGBA")
logo = src.resize((S, S), Image.LANCZOS)
bg = Image.new("RGBA", (S, S), (0, 0, 0, 255)); bg.alpha_composite(logo)
px = []
for r, g, b, a in bg.getdata(): px.append((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3))
out = ["/* Azahar's logo (dist/azahar.png), %d x %d over black, RGB565: mkassets.py made it */" % (S, S),
       "#define AZAHAR_LOGO_SIZE %d" % S, "static const unsigned short azahar_logo[] = {"]
for i in range(0, len(px), 16): out.append("    " + ", ".join("0x%04x" % v for v in px[i:i + 16]) + ",")
out.append("};")
open(os.path.join(HERE, "azahar_logo.h"), "w").write("\n".join(out) + "\n")
icon = Image.new("RGBA", (64, 64), (255, 255, 255, 255)); icon.alpha_composite(src.resize((56, 56), Image.LANCZOS), (4, 4))
icon.convert("RGB").save(os.path.join(HERE, "icon.png"))
print("azahar_logo.h: %d x %d, icon.png: 64 x 64" % (S, S))
