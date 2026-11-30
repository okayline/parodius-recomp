#!/usr/bin/env python3
"""Scan a ROM for long runs of plausible BRR (SNES sound) data that end with
an END block. Prints candidate clips: offset, blocks, seconds at 16 kHz."""
import sys
rom = open(sys.argv[1], 'rb').read()
MIN_BLOCKS = int(sys.argv[2]) if len(sys.argv) > 2 else 150
def decode_ok(block, prev):
    return True
found = []
i = 0
n = len(rom)
# A block header: shift (bits 4-7) <= 12, loop bit (1) clear for one-shot
# voices; END (bit 0) only on the last block.
pos = 0
while pos < n - 9:
    start = pos; blocks = 0; ok = False
    p = pos
    while p < n - 9:
        h = rom[p]
        if (h >> 4) > 12 or (h & 2):
            break
        blocks += 1
        if h & 1:
            ok = True
            p += 9
            break
        p += 9
    if ok and blocks >= MIN_BLOCKS:
        found.append((start, blocks))
        pos = p
    else:
        pos += 1
for s, b in found:
    print(f"{s:06x} {b:6d} blocks {b*16/16000:6.2f}s")
print(len(found), "candidates,", sum(b for _, b in found) * 9, "bytes", file=sys.stderr)
