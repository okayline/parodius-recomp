#!/usr/bin/env python3
"""Turn an IPS patch into a snesrecomp runtime-translation table, for local
testing: the game file stays unchanged, the bytes are swapped in memory and
only where the original bytes match (snesrecomp docs/RUNTIME_LOCALIZATION.md).

usage: tools/ips_to_xlate.py PATCH.ips OUT.toml [--only A-B[,A-B...]] [--list]
  --only   keep only records that overlap these file-offset ranges (hex)
  --list   print the patch's areas (records closer than 64 bytes merged)

Tables made from someone else's patch are their work: keep them out of the
repository (translation/local/ is git-ignored).
"""
import argparse, os, sys
ap = argparse.ArgumentParser()
ap.add_argument('patch'); ap.add_argument('out', nargs='?')
ap.add_argument('--only'); ap.add_argument('--list', action='store_true')
ap.add_argument('--rom', default=os.path.expanduser('~/roms/Jikkyou Oshaberi Parodius (Japan).sfc'))
a = ap.parse_args()
d = open(a.patch, 'rb').read()
if d[:5] != b'PATCH': sys.exit('not an IPS patch')
i, recs = 5, []
while d[i:i+3] != b'EOF':
    off = int.from_bytes(d[i:i+3], 'big'); sz = int.from_bytes(d[i+3:i+5], 'big'); i += 5
    if sz == 0:
        n = int.from_bytes(d[i:i+2], 'big'); recs.append((off, bytes([d[i+2]]) * n)); i += 3
    else:
        recs.append((off, d[i:i+sz])); i += sz
recs.sort()
if a.list:
    areas = []
    for off, b in recs:
        if areas and off - areas[-1][1] < 64: areas[-1][1] = max(areas[-1][1], off + len(b)); areas[-1][2] += len(b)
        else: areas.append([off, off + len(b), len(b)])
    for n, (s, e, c) in enumerate(areas): print('%2d  %06X-%06X  %6d bytes' % (n, s, e, c))
    sys.exit()
keep = None
if a.only:
    keep = [tuple(int(x, 16) for x in r.split('-')) for r in a.only.split(',')]
rom = open(a.rom, 'rb').read()
out = ['schema = 1', 'default_lang = "ja"', 'fallback_en = "ja"', '']
n = 0
for off, b in recs:
    if keep and not any(off < e and off + len(b) > s for s, e in keep): continue
    if off + len(b) > len(rom): continue   # beyond the original image: not supported
    out += ['[[rom_patch]]', 'address = 0x%06X' % off,
            'source_hex = "%s"' % rom[off:off+len(b)].hex(), 'en_hex = "%s"' % b.hex(), '']
    n += 1
open(a.out, 'w').write('\n'.join(out))
print('wrote %d patches to %s' % (n, a.out))
