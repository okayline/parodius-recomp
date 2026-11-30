#!/usr/bin/env python3
"""Make translation/font/intro-font.txt from Not Jam UI 12 (CC0) at its native
12 px, one font pixel per screen pixel. After that the text file is the font:
edit letters there by hand; this refuses to overwrite without --force.

usage: tools/font/make_intro_glyphs.py "PATH/Not Jam UI 12.ttf" [--force]
"""
import os, sys
from PIL import Image, ImageDraw, ImageFont
CHARS = ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
         "!?.,'\"-:;~&()/+*%#…")
ROWS = 12                     # caps on rows 1-9, descenders to row 12
out = os.path.join(os.path.dirname(__file__), '..', '..', 'translation', 'font', 'intro-font.txt')
if os.path.exists(out) and '--force' not in sys.argv:
    sys.exit(f'{out} exists (hand edits?); use --force to overwrite')
font = ImageFont.truetype(sys.argv[1], 12)
lines = ['# Parodius recomp intro font: Not Jam UI 12 by Not Jam (CC0 1.0, public',
         '# domain), converted at its native 12 px, then free to edit by hand.',
         '# One block per character: "char: X", then 12 rows ("#" = pixel). Row 9 is',
         '# the baseline row; rows 10-12 are for descenders. Width = row length.',
         '# The intro style (white, dark grey shadow) is added by render_text.py.', '']
n = 0
for ch in CHARS:
    img = Image.new('L', (24, 16), 0)
    ImageDraw.Draw(img).text((4, 0), ch, font=font, fill=255)
    rows = [[img.getpixel((x, y)) > 127 for x in range(24)] for y in range(ROWS)]
    cols = [x for x in range(24) if any(r[x] for r in rows)]
    if not cols: continue
    a, b = cols[0], cols[-1] + 1
    lines.append(f'char: {ch}'); lines += [''.join('#' if r[x] else '.' for x in range(a, b)) for r in rows]; lines.append('')
    n += 1
lines += ['char: space', *(['...'] * ROWS), '']
open(out, 'w').write('\n'.join(lines))
print('wrote', n + 1, 'glyphs to', out)
