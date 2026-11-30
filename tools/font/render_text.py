#!/usr/bin/env python3
"""Draw text with our menu font in the original menu style.

The style (measured from the Japanese menu): 2-px dark pink stroke
#FF006B, lighter pink #FF84B5 on the stroke's top and left edge, a 1-px
yellow #FFFF42 outline, by default only on the 4 straight sides (thinner
than also filling the diagonal corners). Letters sit 1 px apart.

As a module: render(text) -> (width, height, pixels as {(x,y): (r,g,b)}).
As a script: render_text.py "TEXT" OUT.png [--scale N] [--bg R,G,B]
                                    [--outline corners|thin|none]
"""
import os, sys
FONTDIR = os.path.join(os.path.dirname(__file__), '..', '..', 'translation', 'font')
FONT = os.path.join(FONTDIR, 'menu-font.txt')
INTRO_FONT = os.path.join(FONTDIR, 'intro-font.txt')
# Intro style (measured from the Japanese intro): white letters, dark grey
# #313131 shadow one pixel right and down, on black.
WHITE, SHADOW = (0xFF, 0xFF, 0xFF), (0x31, 0x31, 0x31)
STROKE, LIGHT, OUTLINE = (0xFF, 0x00, 0x6B), (0xFF, 0x84, 0xB5), (0xFF, 0xFF, 0x42)

def load(path=FONT):
    glyphs, cur = {}, None
    for line in open(path, encoding='utf-8'):
        line = line.rstrip('\n')
        if line.startswith('#') and cur is None: continue
        if line.startswith('char: '):
            name = line[6:]; cur = ' ' if name == 'space' else name; glyphs[cur] = []
        elif line.strip() == '':
            cur = None
        elif cur is not None:
            glyphs[cur].append(line)
    return glyphs

def render(text, glyphs=None, spacing=1, outline='thin'):
    """outline: 'thin' (default: only the 4 straight neighbours, kura's pick), 'corners' (all
    8 neighbours, bolder), or 'none'."""
    glyphs = glyphs or load()
    ink, x = set(), 1
    for ch in text:
        g = glyphs.get(ch) or glyphs.get('?')
        for y, row in enumerate(g):
            for i, c in enumerate(row):
                if c == '#': ink.add((x + i, y + 1))
        x += len(g[0]) + spacing
    w, h = x + 1, len(next(iter(glyphs.values()))) + 2
    px = {}
    for (a, b) in ink:
        edge = (a, b - 1) not in ink or (a - 1, b) not in ink
        px[(a, b)] = LIGHT if edge else STROKE
    steps = {'corners': [(dx, dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)],
             'thin': [(-1, 0), (1, 0), (0, -1), (0, 1)], 'none': []}[outline]
    for (a, b) in ink:
        for dx, dy in steps:
            q = (a + dx, b + dy)
            if q not in ink: px[q] = OUTLINE
    return w, h, px

def render_intro(text, glyphs=None, spacing=1):
    """The intro style: (width, height, {(x, y): colour})."""
    glyphs = glyphs or load(INTRO_FONT)
    ink, x = set(), 0
    for ch in text:
        g = glyphs.get(ch) or glyphs.get('?')
        for y, row in enumerate(g):
            for i, c in enumerate(row):
                if c == '#': ink.add((x + i, y))
        x += len(g[0]) + spacing
    px = {}
    for (a, b) in ink:
        if (a + 1, b + 1) not in ink: px[(a + 1, b + 1)] = SHADOW
    for q in ink: px[q] = WHITE
    return x + 1, len(next(iter(glyphs.values()))) + 1, px

if __name__ == '__main__':
    from PIL import Image
    text, out = sys.argv[1], sys.argv[2]
    scale = int(sys.argv[sys.argv.index('--scale') + 1]) if '--scale' in sys.argv else 1
    bg = tuple(int(v) for v in sys.argv[sys.argv.index('--bg') + 1].split(',')) if '--bg' in sys.argv else (0xBD, 0x94, 0x94)
    style = sys.argv[sys.argv.index('--outline') + 1] if '--outline' in sys.argv else 'thin'
    w, h, px = render(text, outline=style)
    img = Image.new('RGB', (w, h), bg)
    for (x, y), c in px.items():
        if 0 <= x < w and 0 <= y < h: img.putpixel((x, y), c)
    img.resize((w * scale, h * scale), Image.NEAREST).save(out)
    print(out, w, 'x', h)
