import os, json, struct, wave
rom = open(os.path.expanduser('~/roms/Jikkyou Oshaberi Parodius (Japan).sfc'), 'rb').read()
def decode(off, blocks):
    out = []; p1 = p2 = 0
    for b in range(blocks):
        h = rom[off + b * 9]; shift = h >> 4; filt = (h >> 2) & 3
        for i in range(16):
            byte = rom[off + b * 9 + 1 + i // 2]
            n = (byte >> 4) if i % 2 == 0 else (byte & 15)
            if n >= 8: n -= 16
            s = (n << shift) >> 1 if shift <= 12 else (-2048 if n < 0 else 0)
            if filt == 1: s += p1 + ((-p1) >> 4)
            elif filt == 2: s += (p1 << 1) + ((-((p1 << 1) + p1)) >> 5) - p2 + (p2 >> 4)
            elif filt == 3: s += (p1 << 1) + ((-(p1 + (p1 << 2) + (p1 << 3))) >> 6) - p2 + (((p2 << 1) + p2) >> 4)
            s = max(-32768, min(32767, s))
            s = ((s << 1) & 0xFFFF); s = s - 0x10000 if s >= 0x8000 else s; s >>= 1
            p2, p1 = p1, s
            out.append(s * 2)
    return out
