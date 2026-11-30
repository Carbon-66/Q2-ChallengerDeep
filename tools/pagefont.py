#!/usr/bin/env python3
"""Bakes the type for the game's notice pages (no .ipg, the wrong .ipg, low memory) into
src/pagefont.h. Those pages show before, or without, the .ipg the game takes its own fonts from,
so they carry their own: Crimson Text (SIL Open Font License 1.1, tools/fonts/CrimsonText-OFL.txt),
Bold for titles and paths and SemiBold for the text, as 4-bit greys, printable ASCII only.

Usage: tools/pagefont.py (needs Pillow)"""
import pathlib
from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
FONTS = [  # name, file, px
    ('pf_title', 'CrimsonText-Bold.ttf', 30),
    ('pf_body', 'CrimsonText-SemiBold.ttf', 19),
    ('pf_bold', 'CrimsonText-Bold.ttf', 17),
    ('pf_small', 'CrimsonText-SemiBold.ttf', 16),
]

out = ['/* Made by tools/pagefont.py from Crimson Text (SIL Open Font License 1.1). Do not edit. */',
       '#include <stdint.h>', '']
for name, file, px in FONTS:
    font = ImageFont.truetype(str(ROOT / 'tools' / 'fonts' / file), px)
    ascent, descent = font.getmetrics()
    bits, glyphs = bytearray(), []
    for code in range(32, 127):
        ch = chr(code)
        adv = font.getlength(ch)
        x0, y0, x1, y1 = font.getbbox(ch, anchor='ls')
        w, h = max(0, x1 - x0), max(0, y1 - y0)
        off = len(bits)
        if w and h:
            im = Image.new('L', (w, h), 0)
            ImageDraw.Draw(im).text((-x0, -y0), ch, font=font, fill=255, anchor='ls')
            px_ = im.load()
            for y in range(h):
                row = [(px_[x, y] + 8) * 15 // 255 for x in range(w)]
                row += [0] * (len(row) & 1)
                for i in range(0, len(row), 2):
                    bits.append(row[i] | row[i + 1] << 4)
        glyphs.append(f'{{{round(adv * 16)}, {x0}, {y0}, {w}, {h}, {off}}}')
    out.append(f'static const uint8_t {name}_bits[{len(bits)}] = {{')
    for i in range(0, len(bits), 24):
        out.append('    ' + ', '.join(str(b) for b in bits[i:i + 24]) + ',')
    out.append('};')
    out.append(f'static const PGlyph {name}_glyphs[95] = {{')
    for i in range(0, len(glyphs), 6):
        out.append('    ' + ', '.join(glyphs[i:i + 6]) + ',')
    out.append('};')
    out.append(f'static const PFont {name} = {{ {ascent}, {descent}, {name}_glyphs, {name}_bits }};')
    out.append('')
(ROOT / 'src' / 'pagefont.h').write_text('\n'.join(out))
print('src/pagefont.h:', sum(1 for _ in out), 'lines')
