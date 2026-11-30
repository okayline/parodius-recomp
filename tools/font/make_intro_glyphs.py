#!/usr/bin/env python3
"""Make the starting shapes of our thin intro font as editable text art.

Renders M PLUS Rounded 1c Regular (SIL Open Font License) at 13 px, one bit
per pixel, into translation/font/intro-font.txt. After that the text file is
the font: edit letters there by hand; this refuses to overwrite without
--force. (The first try, Not Jam UI 12, was bolder than the original's thin
lettering; it is in git history.)

usage: tools/font/make_intro_glyphs.py PATH/MPLUSRounded1c-Regular.ttf [--force]
"""
import os, sys
from PIL import Image, ImageDraw, ImageFont
CHARS = ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
         "!?.,'\"-:;~&()/+*%#…")
TOP, ROWS = 4, 13             # render rows 4-16: caps on rows 1-10, tails 11-13
INK = int(os.environ.get('INK', '60'))   # 0-255: how dark a pixel must be to count
out = os.path.join(os.path.dirname(__file__), '..', '..', 'translation', 'font', 'intro-font.txt')
if os.path.exists(out) and '--force' not in sys.argv:
    sys.exit(f'{out} exists (hand edits?); use --force to overwrite')
font = ImageFont.truetype(sys.argv[1], 13)
lines = ['# Parodius recomp intro font: our own thin letters, started from M PLUS',
         '# Rounded 1c Regular (SIL Open Font License 1.1) at 13 px, then edited by hand.',
         '# One block per character: "char: X", then 13 rows ("#" = pixel). Row 10 is',
         '# the baseline row; rows 11-13 are for descenders. Width = row length.',
         '# The intro style (white, dark grey shadow) is added by render_text.py.', '']
n = 0
for ch in CHARS:
    img = Image.new('L', (24, 18), 0)
    ImageDraw.Draw(img).text((4, 0), ch, font=font, fill=255)
    rows = [[img.getpixel((x, y)) > INK for x in range(24)] for y in range(TOP, TOP + ROWS)]
    cols = [x for x in range(24) if any(r[x] for r in rows)]
    if not cols: continue
    a, b = cols[0], cols[-1] + 1
    lines.append(f'char: {ch}'); lines += [''.join('#' if r[x] else '.' for x in range(a, b)) for r in rows]; lines.append('')
    n += 1
lines += ['char: space', *(['...'] * ROWS), '']
open(out, 'w').write('\n'.join(lines))
print('wrote', n + 1, 'glyphs to', out)
