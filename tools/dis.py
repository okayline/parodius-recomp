#!/usr/bin/env python3
"""Linear 65816 disassembly of the Parodius ROM, for reading code by hand.

usage: tools/dis.py ADDR [COUNT] [--m 0|1] [--x 0|1] [--rom PATH]
  ADDR   SNES address, e.g. 80F5C0 or 00:F5C0 (SA-1 LoROM mapping).
  COUNT  instructions (default 40). REP/SEP update m/x as it goes; a branch
         target or an indirect jump can still leave them wrong, so treat the
         output after one as a guess.
"""
import argparse, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'snesrecomp', 'recompiler'))
import snes65816 as s

ap = argparse.ArgumentParser()
ap.add_argument('addr'); ap.add_argument('count', nargs='?', type=int, default=40)
ap.add_argument('--m', type=int, default=1); ap.add_argument('--x', type=int, default=1)
ap.add_argument('--rom', default=os.path.expanduser('~/roms/Jikkyou Oshaberi Parodius (Japan).sfc'))
a = ap.parse_args()
rom = s.load_rom(a.rom)
s.set_rom_mapping('sa1')
# The game's own Super MMC setup, written by the reset code at $00:FF75:
# $2220 CXB=$80, $2221 DXB=$82, $2222 EXB=$80, $2223 FXB=$81 (bit 7 set: the
# LoROM windows follow the register too). Block (1 MB) shown in each window:
MMC = {'C': 0, 'D': 2, 'E': 0, 'F': 1}
def rom_offset(bank, addr):
    bank &= 0xFF
    if bank >= 0xC0:
        return (MMC['CDEF'[(bank - 0xC0) >> 4]] << 20) | ((bank & 0x0F) << 16) | addr
    assert bank & 0x7F < 0x40 and addr >= 0x8000, 'not a SA-1 ROM window'
    block = MMC['CDEF'[((bank >> 7) << 1) | ((bank >> 5) & 1)]]
    return (block << 20) | ((bank & 0x1F) << 15) | (addr & 0x7FFF)
v = int(a.addr.replace(':', '').replace('$', ''), 16)
bank, pc, m, x = v >> 16, v & 0xFFFF, a.m, a.x
FMT = {s.IMM: '#${v}', s.ABS: '${v}', s.ABS_X: '${v},x', s.ABS_Y: '${v},y', s.DP: '${v}', s.DP_X: '${v},x',
       s.DP_Y: '${v},y', s.LONG: '${v}', s.LONG_X: '${v},x', s.INDIR: '(${v})', s.INDIR_X: '(${v},x)',
       s.INDIR_Y: '(${v}),y', s.INDIR_L: '[${v}]', s.INDIR_LY: '[${v}],y', s.INDIR_DPX: '(${v},x)',
       s.DP_INDIR: '(${v})', s.STK: '${v},s', s.STK_IY: '(${v},s),y', s.REL: '${v}', s.REL16: '${v}'}
for _ in range(a.count):
    off = rom_offset(bank, pc)
    i = s.decode_insn(rom, off, pc, bank, m, x)
    raw = rom[off:off + (i.length if i else 1)].hex(' ')
    if not i:
        print('%02X:%04X  %-12s  db $%02X' % (bank, pc, raw, rom[off])); pc += 1; continue
    width = {1: 2, 2: 2, 3: 4, 4: 6}[i.length] if i.mode not in (s.REL, s.REL16) else 4
    fmt = FMT.get(i.mode)
    ops = fmt.replace('{v}', '%0*X' % (width, i.operand)) if fmt else ''
    if i.mode == s.IMM: ops = '#$%0*X' % (2 if i.length == 2 else 4, i.operand)
    print('%02X:%04X  %-12s  %s %s' % (bank, pc, raw, i.mnem, ops))
    if i.mnem.lower() == 'rep': m &= 0 if i.operand & 0x20 else 1; x &= 0 if i.operand & 0x10 else 1
    if i.mnem.lower() == 'sep': m |= 1 if i.operand & 0x20 else 0; x |= 1 if i.operand & 0x10 else 0
    pc = (pc + i.length) & 0xFFFF
