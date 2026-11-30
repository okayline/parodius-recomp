#!/usr/bin/env python3
"""Make the subtitle font file from DotGothic16 (a pixel font made for
16-pixel Japanese game text; SIL Open Font License, by Fontworks).

Renders each character at 16 px without antialiasing, one bit per pixel,
into translation/font/subtitle-font.txt (kura's pick, Nov 30, 2026). After
that the text file is the font: letters can be edited there by hand; this
refuses to overwrite without --force.

usage: tools/font/make_subtitle_glyphs.py PATH/DotGothic16-Regular.ttf [--force]
       [--size N --out NAME]   (e.g. --size 13 --out subtitle-font-small.txt,
                                the smaller labels such as the continue question)
"""
import os, sys
from PIL import Image, ImageDraw, ImageFont
CHARS = ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
         "!?.,'\"-:;~&()/+*%#…☆")
SIZE = int(sys.argv[sys.argv.index('--size') + 1]) if '--size' in sys.argv else 16
name = sys.argv[sys.argv.index('--out') + 1] if '--out' in sys.argv else 'subtitle-font.txt'
out = os.path.join(os.path.dirname(__file__), '..', '..', 'translation', 'font', name)
if os.path.exists(out) and '--force' not in sys.argv:
    sys.exit(f'{out} exists (hand edits?); use --force to overwrite')
font = ImageFont.truetype(sys.argv[1], SIZE)

def bitmap(ch):
    im = Image.new('1', (SIZE * 2, SIZE * 2), 0)
    d = ImageDraw.Draw(im); d.fontmode = '1'
    d.text((2, 0), ch, font=font, fill=1)
    return im

# One shared row window for every glyph, so all letters keep one baseline.
ys = [y for ch in CHARS for y in range(SIZE * 2)
      if any(bitmap(ch).getpixel((x, y)) for x in range(SIZE * 2))]
top, bottom = min(ys), max(ys) + 1
lines = ['# Parodius recomp subtitle font: DotGothic16 by Fontworks (SIL Open Font',
         f'# License 1.1, LICENSE-OFL-DotGothic16.txt), {SIZE} px, no antialiasing.',
         '# One block per character: "char: X", then one row per line ("#" = pixel).',
         '# Width = row length. Letters can be edited by hand.',
         '# style: outline', '']
for ch in CHARS + ' ':
    im = bitmap(ch)
    rows = [''.join('#' if im.getpixel((x, y)) else '.' for x in range(im.width)) for y in range(top, bottom)]
    cols = [x for x in range(im.width) if any(r[x] == '#' for r in rows)]
    if ch == ' ':
        rows = ['.' * 5] * len(rows)
    elif cols:
        rows = [r[cols[0]:cols[-1] + 1] for r in rows]
    lines.append('char: ' + ('space' if ch == ' ' else ch))
    lines += rows
    lines.append('')
open(out, 'w', encoding='utf-8').write('\n'.join(lines))
print(out, len(CHARS) + 1, 'glyphs,', bottom - top, 'rows')
