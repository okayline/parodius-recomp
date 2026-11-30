#!/usr/bin/env python3
import os, json
rom = open(os.path.expanduser('~/roms/Jikkyou Oshaberi Parodius (Japan).sfc'), 'rb').read()
def valid(p):
    """Clip whose 16-bit header (blocks*3) is at p: returns blocks or 0."""
    if p + 2 > len(rom): return 0
    h = rom[p] | rom[p + 1] << 8
    if h == 0 or h % 3: return 0
    blocks = h // 3
    end = p + 2 + blocks * 9
    if end > (p & ~0x7FFF) + 0x8000: return 0
    hd = rom[p + 2:end:9]
    if len(hd) != blocks or not (hd[-1] & 1) or any(x & 1 for x in hd[:-1]): return 0
    if sum((x >> 4) > 12 for x in hd) > blocks // 20: return 0
    return blocks
seeds = [int(l.split()[0], 16) for l in open('cand.txt') if l.strip() and not l.startswith(' ')]
seeds += list(range(0, len(rom), 0x8000))
clips = {}
for s in seeds:
    for p in (s - 2, s):
        q = p
        while True:
            b = valid(q)
            if not b: break
            clips[q + 2] = b
            q += 2 + b * 9
# also walk backwards? keep simple
out = [{'off': o, 'blocks': b} for o, b in sorted(clips.items())]
json.dump(out, open('clips.json', 'w'))
print(len(out), 'clips,', sum(c['blocks'] for c in out) * 16, 'samples,', len({c['off'] >> 15 for c in out}), 'banks')
