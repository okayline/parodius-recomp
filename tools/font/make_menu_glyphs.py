#!/usr/bin/env python3
"""Make the starting shapes of our menu font as editable text art.

Renders M PLUS Rounded 1c ExtraBold (SIL Open Font License) at 13 px, one
bit per pixel, into translation/font/menu-font.txt. After that the text file
is the font: edit any letter there by hand ('#' = stroke, '.' = empty) and
never run this again over hand edits (it refuses to overwrite).

usage: tools/font/make_menu_glyphs.py PATH/MPLUSRounded1c-ExtraBold.ttf [--force]
"""
import os, sys
from PIL import Image, ImageDraw, ImageFont
CHARS = ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
         "!?.,'\"-:;~&()/+*%#☆♪…")
TOP, ROWS = 4, 13          # rows 4..16 of the 20-row render: caps 10 high, 3 below
out = os.path.join(os.path.dirname(__file__), '..', '..', 'translation', 'font', 'menu-font.txt')
if os.path.exists(out) and '--force' not in sys.argv:
    sys.exit(f'{out} exists (hand edits?); use --force to overwrite')
font = ImageFont.truetype(sys.argv[1], 13)
lines = ['# Parodius recomp menu font: our own letters, started from M PLUS Rounded 1c',
         '# ExtraBold (SIL Open Font License 1.1) at 13 px, then edited by hand.',
         '# One block per character: "char: X", then 13 rows ("#" = stroke). Row 10',
         '# (the 10th) is the baseline row; rows 11-13 are for descenders.',
         '# Width = row length. The menu style (pink shading, yellow outline) is',
         '# added by tools/font/render_text.py, not drawn here.', '']
for ch in CHARS:
    img = Image.new('L', (24, 20), 0)
    ImageDraw.Draw(img).text((4, 0), ch, font=font, fill=255)
    rows = [[img.getpixel((x, y)) > 110 for x in range(24)] for y in range(TOP, TOP + ROWS)]
    cols = [x for x in range(24) if any(r[x] for r in rows)]
    if not cols: continue
    a, b = cols[0], cols[-1] + 1
    lines.append(f'char: {ch}')
    lines += [''.join('#' if r[x] else '.' for x in range(a, b)) for r in rows]
    lines.append('')
lines += ['char: space', *(['....'] * ROWS), '']
open(out, 'w').write('\n'.join(lines))
print('wrote', len(CHARS) + 1, 'glyphs to', out)
