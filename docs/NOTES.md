# How the game works: notes

What we learn about Jikkyou Oshaberi Parodius while porting it, newest
finding last. Addresses are SNES addresses (`bank:addr`); `tools/dis.py ADDR`
disassembles any of them.

## The cartridge (Nov 29, 2026)

- 3 MB (24 Mbit) ROM, 8 KB battery RAM, Japan, version 1.0, checksum good.
- **SA-1 chip**: a second 65816 CPU inside the cartridge, about 3× faster
  than the console's own CPU, with its own RAM and math/bitmap helpers. The
  console CPU (S-CPU) and the SA-1 run side by side and pass messages through
  registers at `$2200–$23FF`. Accurate SA-1 emulation is hard, which is the
  likely reason the game is known for crashing in emulators.

## Reset: the first 6 instructions (`00:FF70`)

```
00:FF70  CLC / XCE        leave 6502 emulation mode (native 65816)
00:FF72  SEI              interrupts off
00:FF75  $2220 = $80      Super MMC: bank C  -> ROM megabyte 0
00:FF7A  $2221 = $82      Super MMC: bank D  -> ROM megabyte 2
00:FF7F  $2222 = $80      Super MMC: bank E  -> ROM megabyte 0
00:FF84  $2223 = $81      Super MMC: bank F  -> ROM megabyte 1
00:FF89  JMP $80:8000     main code, now running from the "fast" banks
```

The SA-1's **Super MMC** decides which megabyte of ROM each address window
shows. The game changes it straight away, so after reset:

| CPU banks | shows ROM | (power-on default) |
|---|---|---|
| `$00–$1F`, `$C0–$CF` | MB 0 | MB 0 |
| `$20–$3F`, `$D0–$DF` | MB 2 | MB 1 |
| `$80–$9F`, `$E0–$EF` | MB 0 | MB 2 |
| `$A0–$BF`, `$F0–$FF` | MB 1 | MB 3 |

Bank `$80` is the same code as bank `$00`, but the CPU reads it at
FastROM speed. **Open problem:** snesrecomp's analyzer always assumes the
power-on mapping, so it would translate the wrong bytes for banks
`$20–$3F`, `$80–$BF` and `$D0–$FF`. Right now everything runs in the
interpreter (which uses the real mapping), so nothing is wrong yet; it must be
solved before translated (AOT) code can be used for most of the game.
`tools/dis.py` already uses the game's mapping.

The other vectors right after (`00:FF8D` on) jump to `$80:8204`,
`$80:814C` (NMI, vblank), `$80:849E`, `$80:847D`, `$80:8434`.

## The sound handshake (`80:F5C8`), the first black screen

```
80:F5CC  LDA #$BBAA
80:F5CF  CMP $2140        wait until the sound CPU says $BBAA
80:F5D2  BNE $F5CF
80:F5D4  ...              then send it the sound program, byte by byte
```

The sound chip (SPC700, its own CPU with 64 KB RAM) starts in a tiny boot
ROM that writes `$AA $BB` to its ports and waits for a program. Every SNES
game does this handshake at boot. On the framework's default APU pacing the
SPC700 was never clocked here (0 cycles, stuck at its reset address `$FFC0`),
so the game waited forever with the screen blanked. With the master-clock APU
timeline (`src/game_rtl.c`, `GameInitialize`) the SPC runs up to each port
read, the handshake completes, and the game boots: Konami logo, "PARODIUS
TEAM PRESENTS.", and the opening story with music. **Still open:** why the
default pacing never runs the SPC for this game.

## The opening story

A parody of the Gundam opening narration ("Universal Century 0079… half of
the total population died… they were terrified by their own deeds"), shown
over silly pictures, ending with "Hi, I'm Mr. Glory-of-the-Past". Text is
in `translation/script.tsv` (`intro.*`). The text is drawn with a kanji font
over the pictures; where it lives in the ROM is not known yet.
