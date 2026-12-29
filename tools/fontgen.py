#!/usr/bin/env python3
"""Erzeugt core/ui/fonts_data.cpp (2 Bit pro Pixel) aus Barlow Semi Condensed.

Aufruf aus dem Projektordner:  python3 tools/fontgen.py
"""
from PIL import Image, ImageDraw, ImageFont

WEIGHTS = {500: "Medium", 600: "SemiBold", 700: "Bold"}
FONTS = [(500, 24), (500, 26), (500, 28), (500, 30), (500, 32), (600, 28), (600, 30), (600, 32), (600, 34),
         (600, 36), (600, 40), (600, 42), (600, 44), (600, 50), (600, 52), (600, 58), (600, 60),
         (600, 64), (600, 68), (600, 72), (600, 76), (600, 80), (600, 84), (600, 88), (600, 96),
         (700, 20), (700, 27), (700, 28), (700, 30), (700, 32), (700, 36), (700, 40), (700, 44), (700, 64),
         (600, 150)]
CHARS = "".join(chr(c) for c in range(32, 127)) + "°·ÄÖÜßäöü–—…−"
# Die große Uhrzeit braucht nur Ziffern (spart Flash).
ONLY = {150: "0123456789:-"}

out = ['// Erzeugt von tools/fontgen.py. Nicht von Hand ändern.',
       '// Barlow Semi Condensed, SIL Open Font License 1.1 (assets/fonts/OFL.txt).',
       '#include "font.h"', '', 'namespace {']
table = []
for weight, size in FONTS:
    font = ImageFont.truetype(
        f"assets/fonts/BarlowSemiCondensed-{WEIGHTS[weight]}.ttf", size)
    data, glyphs = bytearray(), []
    for ch in sorted(ONLY.get(size, CHARS), key=ord):
        x0, y0, x1, y1 = font.getbbox(ch, anchor="ls")
        w, h = max(0, x1 - x0), max(0, y1 - y0)
        offset = len(data)
        if ch != " " and w and h:
            img = Image.new("L", (w, h), 0)
            ImageDraw.Draw(img).text((-x0, -y0), ch, font=font, fill=255, anchor="ls")
            bits = bytearray((w * h + 3) // 4)
            for i, v in enumerate(img.getdata()):
                bits[i // 4] |= ((v * 3 + 127) // 255) << (6 - 2 * (i % 4))
            data += bits
        else:
            w = h = 0
        glyphs.append((ord(ch), round(font.getlength(ch) * 16), x0, y0, w, h, offset))
    name = f"f{weight}_{size}"
    out.append(f"const uint8_t {name}_bits[] = {{")
    for i in range(0, len(data), 24):
        out.append("    " + "".join(f"{b}," for b in data[i:i + 24]))
    out.append("};")
    out.append(f"const Glyph {name}_glyphs[] = {{")
    for g in glyphs:
        out.append("    {%d, %d, %d, %d, %d, %d, %d}," % g)
    out.append("};")
    table.append(f"    {{{weight}, {size}, {name}_glyphs, {len(glyphs)}, {name}_bits}},")
out += ['}  // namespace', '', 'const Font kFonts[] = {', *table, '};',
        f'const unsigned kFontCount = {len(table)};', '']
open("core/ui/fonts_data.cpp", "w").write("\n".join(out))
