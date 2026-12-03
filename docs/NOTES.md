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

## Getting in game (Nov 29, 2026)

Start at the title (about frame 7100 after power-on) leads to: the main menu
(ひとりであそぶ = 1 player, ふたりであそぶ = 2 players, つづきからあそぶ =
continue, …), character select (Vic Viper first), the button layout screen,
"Vic Viper, here I go!!", and stage 1. Stage 1 plays: shooting, enemies,
scoring, power-ups, dying and coming back all work (checked headless with
held buttons up to frame 12000, all in the interpreter).

**Pausing looks exactly like a freeze.** Start during play pauses with no
"PAUSE" text, so the picture just stops. A test script that pressed Start
once too often looked like the famous crash for a while.

## How the two CPUs share the work

Both CPUs spend their spare time in **idle loops**, and everything real
happens in interrupts:

- Main CPU idle loop `80:813C–814A`: while `$42` is 0, add `$38` to `$7C`
  forever (a random-number stir).
- SA-1 idle loop `80:84E5`: `INC $602E` forever. The SA-1 starts at
  `80:849E` (its reset vector, set by the main CPU through `$2203`).
- Main CPU **NMI** (vblank, `80:814C`): the frame. `$3A` is a "frame still
  running" flag: if the previous frame's work hasn't finished, it takes the
  short lag path at `80:8166` instead of starting a new frame.
- Main CPU **IRQ** (`80:8204` → `80:F6EF`): only the PPU's H/V timer
  (`$4211`), used for screen splits (two a frame on stage 1).

**Calling the SA-1** is a small remote procedure call. Each bank has a stub
at `xx:8000`:

```
$6020-$6022 = address of the routine to run (e.g. $84:8493)
$6024 = 0                   "not done"
$2200 = $80                 interrupt the SA-1
wait until $6024 != 0
```

The SA-1's IRQ handler (`80:847D`) reads `$2301` to check that the main CPU
asked, acknowledges it (`$220B = $F0`), runs the routine (`JSL $80:8537`
calls the address in `$6020`), and writes `$11` to `$6024`. Shared variables
live in BW-RAM at `$6000–$60FF`, which both CPUs can see.

## Tools added

- `game sa1` and `game sa1_iram OFF LEN` debug-server commands (debug build,
  `src/debug_cmds.c`): the SA-1's registers, interrupt flags, MMC banks,
  instruction count. They use `sa1_debug_view`, on the `parodius`
  branch of our snesrecomp fork.

## Why it hangs in some emulators (experiment, Nov 29, 2026)

kura: the new ZSNES "would get to the first stage background and music and
hang there", with every character; older emulators played the stage but very
slowly.

The first time the game calls the SA-1 at all is at the start of stage 1:
the intro, menus and character select run on the main CPU alone (the SA-1
sits in its idle loop with `$2200` bit 7 never set until then). So an
emulator whose SA-1 support is weak looks fine up to stage 1 and then waits
forever in the call stub (`xx:8000`) for `$6024`.

Experiment: making `$2301` bit 7 ("the main CPU interrupted you") always
read 0 in our copy (temporary, reverted) makes the SA-1's IRQ handler return
without doing the work. Result: exactly kura's ZSNES picture: stage 1
background and HUD drawn, no ship, music playing, nothing moves. This shows
one way to get that hang, not which bug ZSNES has: anything that breaks the
SA-1 call (the IRQ not delivered, `$2301`, the `$220B` acknowledge, BW-RAM
sharing at `$6024`) ends the same way.

Slowness in other emulators fits the same picture: the game puts its heavy
work on the SA-1 (about 10.7 MHz, 3× the main CPU), so an emulator that runs
the SA-1 slower than real hardware makes every frame late, and the game's
lag path (`$3A`) skips frames.

## Does our port lag? (Nov 29, 2026)

The vblank handler shows whether the game kept up: it writes `$3A` at
`80:8198` when it starts a new frame of game logic and at `80:8169` when the
previous frame isn't finished yet (a "late" frame, which is what slowdown is
on the SNES); `80:81F8` clears it when a frame's work is done. Logging every
write to `$3A` (debug server `set_wram_watch 7e 3a 1`, then
`wram_watch_log_get 3a FROM TO 256`) over 2700 frames of stage 1, fire held
and moving up and down:

- 2378 frames started on time, 241 late.
- **All late frames are in two identical bursts** (frames 9677–9974 and
  10822–11119): the ship dying, the fade to "VIC VIPER いきまーす!!", and the
  stage restarting. That is loading work, not gameplay. Between them,
  gameplay ran with **no late frames at all**.
- Frames where nothing touched `$3A` are the screen-off moments of those
  transitions (vblank work turned off while loading).

Only checked on the first ~45 s of stage 1 with few enemies; busier parts
(bosses, later stages) still to measure.

## Translating code to C: first attempt (Nov 29, 2026)

**Bank mapping fixed in the analyzer.** Our snesrecomp fork lets both the
Rust analyzer and the Python emitter use the game's Super MMC setting
instead of the power-on one: `sa1_mmc = [0x80, 0x82, 0x80, 0x81]` in
`recomp/generate.toml` (first done with an environment variable set by
`tools/regen.sh`). Without it the analyzer would read bank `$80` from the
third megabyte; the runtime's per-instruction guard
(`cpu_aot_rom_mapping_matches`) would then reject every translated
instruction there and fall back to the interpreter, so it was safe, just
useless.

**Coverage recording as seeds.** `recomp/profiles/2026-11-29-boot-to-stage1.*`
is an interpreter coverage recording (`SNESRECOMP_TIER2_CAPTURE=1`) of boot,
intro, menus and about 45 s of stage 1 (fire held, moving). It is listed in
`recomp/generate.toml`, so every regen uses it. Analysis went from 4 roots to
444 roots, 452 translated (AOT) function variants and 102 interpreter-only.

**What it bought:** little, yet. Over the same 12000-frame route:

| | before | after |
|---|---|---|
| SA-1 idle loop (`80:84E5`) | 252.6 M instr. | 250.4 M |
| SA-1 real work | 3.1 M | 3.1 M (SA-1 code always runs in the interpreter) |
| main CPU idle loop (`80:813C`) | 97.4 M | 97.0 M |
| main CPU real work | 57.4 M | 50.6 M (−12%) |

98% of the SA-1's instructions, and most of the main CPU's, are idle loops.
The whole game already runs about 190 frames/s headless in the
interpreter (3× real time), so speed is not a problem for playing it.

**Not identical yet.** The translated build is deterministic and plays the
same route (same scenes, stage 1 reached, same inputs, same outcome), but its
timing drifts by about an animation step: 17 of 40 compared pictures differ,
from 16 pixels (stage 1) to most of the screen during the intro (a palette
cycle one step off). The interpreter-only build gives identical pictures run
after run. Likely cause: translated code charges cycles slightly differently,
so a vblank lands on a different instruction. Until that is understood, the
interpreter-only build is the faithful one.

**Ideas for later:** take the idle loops out of the picture (the framework
has an idle-poll mechanism, `docs/IDLE_POLL.md`, which would make both CPUs
cheap while waiting), find the timing drift, record more coverage (later
stages, bosses).

## Where is the text? First look (Nov 29, 2026)

Not stored as Shift-JIS or EUC-JP (none of the menu, intro or title words
found), and a relative search for the all-hiragana menu lines (a 1-byte code
in kana order) finds nothing either. So the text is likely in a custom table
with dakuten (゛) as separate codes, compressed, or (the big rounded menu
font) stored as ready-made tilemaps. Next: watch the game draw a known line
(VRAM writes and the DMA source of the glyph tiles) to find the font and the
code that reads the string.

## The timing drift: found and fixed (Nov 29, 2026)

**Finding it.** `tools/compare_run.sh` runs a build headless on a fixed route
and saves a picture every N frames; `tools/compare_frames.sh` compares two
such runs. The interpreter-only build is identical run after run, so any
difference is real. The translated build first differed at frame 151.
- With `SNESRECOMP_LLE_BOUNCE=0` (the interpreter never enters translated
  code) the same binary was identical: the translated functions cause it.
- Bisecting with `SNESRECOMP_LLE_INTERP_TARGET_FILE` (a list of functions
  forced back to the interpreter; 9 rounds over 442 functions) found one
  function that causes it alone: **`80:F6A0`**, the sound upload loop:

```
80:F6A0  STA $2140      send a byte to the sound CPU
80:F6A3  CMP $2140      has it echoed it back?
80:F6A6  BNE $F6A0      not yet: send again
```

**Why.** With the master-clock APU timeline (see "The sound handshake"),
the sound CPU sees each port access at "instruction start + lead". The
interpreter knows each access's exact place in its instruction (master
clocks of the bus cycles before it, + 2: 20 for `STA $2140` from FastROM).
Default translated code adds the whole instruction's cycles first and then
does the access with the fallback lead (0), so the sound CPU saw the access
at the end of the instruction instead: a few clocks late. That changes how
many times this loop goes round, and everything after it shifts by about an
animation step. (In this framework checkout no title turns on the
master-clock APU, so there was no existing example of the combination;
ports kept in their own repositories were not checked.)

**Fix.** The framework's own region-paced emission (`recomp/generate.toml`:
`instruction_blocks = true`, `region_paced = true`; snesrecomp
docs/REGION_PACED_TIMING.md): fetches are charged as they happen, and
instructions that touch hardware registers fall back to the interpreter.

**Result:** identical to the interpreter-only build on the whole
boot-to-stage-1 route (40 of 40 pictures, and 80 of 80 in the first 2400
frames). The translated code still takes about 9% of the main CPU's real
work (57.4 M → 52.0 M interpreted instructions); the SA-1 is unchanged (its
code always runs in the interpreter).

A second, independent drift showed up during bisection (around frame 691,
from a different half of the functions); with region pacing it is gone too,
but it was not pinned to one function.

## Speed (Nov 29, 2026)

Measured with `perf` (sudo; `linux-perf`) on the boot-to-stage-1 route
(12000 frames, headless, as fast as possible). Before: 193 frames/s.

Where the time went: about 30% SA-1 (`sa1_sync`, `sa1_bus_read/write`,
`sa1_cpu_memory_ptr`, its interpreter), about 20% main-CPU interpreter, 10%
sound chip (`dsp_clock`, `apu_*`, `spc_*`), 6% drawing the picture, and
**7.4% `crc32_compute`**: the rewind feature saves a 1.25 MB snapshot every
6 frames and seals each with a CRC-32.

Two framework build options, both "same results, faster" by design, set in
`CMakeLists.txt`:

| change | frames/s | pictures vs interpreter reference |
|---|---|---|
| before | 193 | identical |
| `SNESRECOMP_SA1_TIMER_IMPL=NATIVE` (SA-1 timer computed, not stepped one master clock at a time) | 201–203 | identical |
| + `SNESRECOMP_CRC32_IMPL=SLICE8` (same CRC-32, 8 bytes at a time) | **213** | identical |

Rewind itself costs about 9% (`SNESRECOMP_REWIND=0`: 211 vs 193 before the
CRC change); kept on, it's a feature.

**Tried and dropped: fast-forwarding the SA-1's idle loop.** The SA-1
spends 98% of its instructions in `80:84E5 INC $602E / BRA`. A version of
`sa1_sync` that applies whole measured laps at once (exactly, with the
counter, flags, clock and timer) was written and gave identical pictures,
but never fired: the main CPU syncs the SA-1 about 11,500 times a frame
(34.6 M times in 3000 frames), on average every 20 master clocks, which is
shorter than one lap. That fine lockstep is how the framework models the two
CPUs fighting over the ROM bus (`cpu_bus_owns_rom`), so making the syncs
coarser would change timing. Removed again.

What's left would need deeper framework work: a cheaper SA-1 lockstep (e.g.
syncing only when the main CPU touches something the SA-1 can see, while
still accounting for ROM contention exactly), or more of the main CPU in
translated code. For playing it doesn't matter: at 60 frames/s the game
uses about 28% of one core.

## Text: what the English patch revealed (Nov 29, 2026)

An existing English fan patch (IPS, not in this repository) changes 93 areas
of the game. Loaded through the runtime translation layer
(`PARODIUS_XLATE_TABLE`, `tools/ips_to_xlate.py`) it works in this port, and
leaving out one area at a time shows what each holds. For the intro:

- `0077D0` (new code at `80:F7D0`): the translator's variable-width font
  renderer. It draws into `7E:2000` and builds the tilemap at `7E:3600` (the
  buffers uploaded at frame 920), reads glyphs from `$97:942F` and widths
  from `$97:A22F` (area `0B942F`, the English font).
- Its hook is at `80:E8E4`: originally `JMP $EF03`, now `JMP $F7D0`.

The original text system:

- **Script interpreter at `80:E8C1`**: sets the data bank to `$83` and reads
  command bytes from `$83:xxxx` (ROM `$18000` on): 0 = end, negative =
  `80:EE12`, 1 = `80:E9AC`, ... Area `018013` of the patch rewrites part of
  this script. The script holds 24-bit pointers to strings (e.g. `$8C:8FAB`).
- **Character decoder at `80:EF4B`** reads the string through `[$0A],y` and
  sorts each byte: below `$80` → `80:EF93`, `$80–$9F` → `80:EFB0`,
  `$A0–$BF` → `80:EFBA`, `$C0–$DF` → `80:EF82`, `$E0–$FE` → a control
  (low 5 bits + 2 into `$28`), `$FF` → the next byte + 2 into `$28`.
- The kanji font is compressed somewhere; glyphs are drawn into `7E:2000`.

**The intro text is pictures, not text (checked Nov 29, 2026).** The
script interpreter (`80:E8C1`) runs 5 times in the first 1300 frames
and never reaches the character decoder (`80:EF4B`). At frame 920 it reads
`$83:84DB`, which in the original is a list of compressed pictures to
unpack into VRAM:

```
00 54 2E 9F A7   picture at $A7:9F2E -> VRAM $5400
00 58 4B E9 9C   picture at $9C:E94B -> VRAM $5800
00 50 D1 87 9B   picture at $9B:87D1 -> VRAM $5000   (ROM $0D87D1)
00               end
```

So each intro line is a pre-drawn, compressed image of the Japanese text
(which is why no font or string search found it). The English patch
replaces these entries with a new command `03` + a pointer to English text
(e.g. `$98:F2D0`) drawn by its own renderer at `80:F7D0`; in the original,
command `03` just returns (`80:EF03`). The big rounded menu words are most
likely pictures too. 

**Correction: `80:EF0C` is the graphics decompressor, not a text decoder.**
(The instruction is at `80:EF4C`, `LDA [$0A],y`; `80:EF4B` was mid-way into
it.) It runs all through the game (about 100,000 times on the boot-to-stage-1
route, pointers into graphics banks `$91`, `$8C`, `$96`, ...) and its byte
codes are an LZSS variant with a 1 KB window: below `$80` = copy from the
window (length from the top bits + 2, position = 10 bits − `$3DF`, the
classic 1024 − 33 start), `$80–$9F` = literal bytes, `$A0–$BF` / `$C0–$DF` =
runs, `$E0–$FF` = zero fills. It writes its output in 1 KB pieces, one per
frame (the `7E:2000` uploads), keeping its state in between.

So no character-coded Japanese text has been found anywhere: the intro, the
menus and (as far as seen) everything else shows text as pictures.

## Lives and the hidden stage select (Nov 30, 2026)

- **Lives** ("REST"): `$7E:00AC` (main CPU) and BW-RAM `$1706` (SA-1 side),
  2 → 1 → 0 at the two deaths of the test route.
- **Stage select** (The Cutting Room Floor: Pro Action Replay `80CDC940`,
  then Select, Select, Up, Up, Select, Select, R, L, R, L on character
  select). In the code: `80:CDA7` → `JSL $82:CAFB` with `Y = $C9D3` compares
  the recent-button history at `$7E:B760` with the table at `$81:C9D3`
  (Select, Select, Up, Up, Select, Select, R, L, R, L, then 0); a match plays
  sound `$38` once (`$0860`). Then `80:CDC6`: if `$24 & $0020` →
  `JSL $82:CA86`. The code makes it `& $0040`. The English patch makes the same
  change. `PARODIUS_TEST_STAGE_SELECT=1` applies it in memory, but scripted
  input (code on character select, then X) has not opened it yet: still to
  find when `80:CDA0` runs and what `$24` is.

**Stage select works (Nov 30):** with `PARODIUS_TEST_STAGE_SELECT=1`, enter
the code on character select, then start normally: the game opens PLAYER
SELECT and **STAGE SELECT MODE** (VER 6.0). In the original, L clears the
button history (`$82:CA86`) and the code contains L, so it can never be
completed; the Action Replay change moves "clear" to X. Stages: 01 SOUL,
02 SCHOOL, 03 NOHARA, 04 EDOO, 05 CANDY, 06 HIWAY, 07 BOSS, 08 MATURI,
09 OMAKE (plays the intro), 10 TEST (a green test map).

## Testing deeper (Nov 30)

- `PARODIUS_TEST_INFINITE_LIVES=1` keeps both lives counters at 2.
  `PARODIUS_TEST_TRACE=1` prints frame, lives and BG scroll every second.
- Dying sends you back to the start of the stage (BG1 scroll back to 0), so
  infinite lives alone never gets far with scripted play.
- **Invincibility:** pause (Start), A, Y, A, Y, A, R, L, R, L, R, X, B, X,
  B, X, unpause (community code, works). Stage 1 then scrolls through all
  its scenery (starfield, golden hall, disco, arches) to the mirror-ball
  boss; everything rendered correctly. All 10 debug stages run without
  crashes or freezes (50 s each). Stages start in a starfield, which is why
  short runs of stages 2-8 looked empty.
- **All stages with invincibility (Nov 30, 3.5 min each, stage select +
  pause code):** 01 SOUL to the mirror-ball boss; 02 SCHOOL (school, classroom,
  pencils, library); 03 NOHARA (sky, waterfall cave, sunset blimp boss);
  04 EDOO (Mt Fuji, castle interior); 05 CANDY (candy cave); 06 HIWAY (highway,
  beach; the kabuki head is really EDOO's boss, see below); 08 MATURI (night festival, shrine). All render cleanly,
  no crashes or freezes. 07 BOSS and 10 TEST ended on the continue screen (the
  pause code probably didn't take there). 09 OMAKE plays the attract mode.
- Test harness note: several copies started at once in the same build folder
  can race on the mod state file ("cannot publish mod state"); give each its
  own folder or start them a moment apart.
- Not tested yet (at that point): beating a boss and the move to the next
  stage, continue, 2 players, the ending, other characters, sound.

## The whole game, start to ending (Nov 30)

No boss-health hack was needed: with invincibility on, the simple autopilot
(hold fire, drift up and down, nudge left and right) wears every boss down
by itself. Two long headless runs (stage select → stage 1 for 100,000
frames, then stage 4 for 160,000 frames; about 8 and 13 minutes on Rumi)
played the game in its real order, with every stage change done by the game
itself:

| Stage | Boss(es) beaten |
|---|---|
| 1 SOUL | mirror ball, which opens into the singing panda |
| 2 SCHOOL | the giant schoolgirl (Hikaru Akane statue) |
| 3 NOHARA | the pink blimp, then the pig-faced ship |
| 4 EDOO | the kabuki head |
| 5 CANDY | the UFO in the candy cave |
| 6 HIWAY | the geisha with the falling face-block puzzle |
| 7 BOSS | a boss rush: space core, ghost lady, winged pig and more |
| 8 MATURI | the festival dancer, then the giant octopus (final boss) |

After the octopus: the ending (penguin over the clouds), the staff credits,
"KONAMI ©1995 ... WE LOVE SHOOTING GAMES !", and then the game starts the
second, harder loop by itself at stage 1; that run beat the panda again and
went on into SCHOOL. Each stage begins with a short starfield stretch; that
is the stage intro, not a missing background.

No crashes, freezes or broken graphics anywhere in about 4.5 hours of game
time. Lives went up from extends along the way (infinite lives only kept
them from going below 2).

New test switch for later digging: `PARODIUS_TEST_RAMDUMP=<dir>` (with
`_FROM`, `_EVERY`, `_TO` frame numbers) writes WRAM, BW-RAM and SA-1 I-RAM
snapshots, for finding where the game keeps a value by comparing them.

Still not tested: continue after game over, 2 players, the other
characters' weapons, sound in every stage, the normal start (without the
stage select).

## First real playtest, on Windows (Nov 30)

A Windows build now cross-compiles on Linux with MinGW-w64 (`mingw-w64` and
`libz-mingw-w64-dev` packages, a standard MinGW CMake toolchain file, SDL3
built from source by the framework). The `.exe` only needs DLLs that ship
with Windows. It was checked under Wine first (intro, menus, stage 1,
continue screen), then kura played stage 1 on a real Windows PC:

- **Sound:** perfect, music and voices.
- **Speed:** smooth, no slowdown at all.
- Nothing strange noticed in graphics or controls.

This is the first check of the sound by ear: every earlier run was silent
and headless.

kura then tried the other characters: everyone works so far, no problems.

## Our framework fixes go upstream (Nov 30)

snesrecomp's contributing guide asks for reusable mechanisms to go into the
framework and game-specific behavior to stay in the game's repository. Our
framework changes were patch files applied by hand on one machine; now they
live in our fork, [okayline/snesrecomp](https://github.com/okayline/snesrecomp),
and the `snesrecomp` submodule follows its `parodius` branch: upstream `main`
plus our changes. Each change is also its own branch, ready to offer as a
pull request:

| Branch | What it does |
|---|---|
| `fix/sa1-header-probe-20261130` | The new-project probe read SA-1 (and S-DD1) headers at `$FFC0`; they are at `$7FC0` like LoROM |
| `feat/sa1-super-mmc-analysis-20261130` | A generation recipe can declare a title's fixed SA-1 Super MMC mapping (`sa1_mmc`), so analysis decodes the bytes the CPU really fetches |
| `feat/game-caption-overlay-20261130` | `snes_osd_set_caption`: a picture the game draws over the field (our subtitles), included in captures and the HD presenter |
| `feat/launcher-guide-gesture-20261130` | The in-game launcher can open on the controller's Home/Guide button |

Each comes with tests that fail without the change. Opened Nov 30 as
RetroPortingToolKit/snesrecomp #345 (probe), #346 (Super MMC), #347
(caption) and #348 (Guide button). The SA-1 debug view
stays on our branch only: nothing upstream would use it yet.

Moving the Super MMC setting from the environment variable into the recipe
was checked by regenerating: every generated C file came out byte-for-byte
the same; only the build digest, which records the recipe, changed.

## Subtitles for the whole opening story (Nov 30)

The English is drawn as subtitles over the picture (`src/subtitles.c`), and
the game itself is untouched. All 20 opening lines are now recognised. They
turned out to use three different tricks:

- **Text layer (BG3), 17 lines.** Each line is drawn into BG3 in one go;
  a fingerprint of what BG3 shows says which line it is. Four screens also
  keep invisible leftover tiles on BG3 (black palette), which is why the
  brightness check looks at every palette in use, not just the first tile's.
- **Sprites, the Mr. Glory scene (intro.11, intro.12).** BG3 is switched off,
  and video memory and palette don't change at all between the two lines:
  both lines' letters are loaded in advance as sprite graphics, and the game
  only changes which sprites are placed in the bottom band ($90-$DF). A
  second fingerprint covers those sprites.
- **Sprites again, the scribble (intro.20).** In the last line a red ✗ is
  drawn over 人 ("people") and タコ ("octopus") is written above it, stroke by
  stroke, with up to 5 sprites (about frames 6920-6960). The English does
  the same joke: the bracketed part of intro.19 (`Will [man]kind ...`) gets a
  red strike when the ✗ appears, and intro.20's English is written above it
  in yellow when タコ appears. kura's idea: strike only "man", so it reads
  "octopus-kind".

**Fading.** Lines fade in and out through their palette as well as the
screen brightness, so the subtitle follows the brightest colour of the
Japanese text's own palette times the screen brightness.

**Placement.** At the bottom by default; lines whose Japanese sits at the
bottom ("Ow!", the Mr. Glory lines) go to the top, into the black border.

## The continue screen (Nov 30)

After a game over: CREDITS 08 (already English, on BG3), the question
つづけてやるかい？ ("wanna keep going?") and the choices やるよ～ん / やだも～ん, all
on BG1 as pictures in the menu style; the nervous penguin and the "1" of
"P1" are sprites. The selection is not drawn by changing tiles: BG1 uses
palette 2 for the first choice and palette 4 for the second, and the game
swaps those two palettes' colours between pink (chosen) and grey.

Being a menu, it gets English beside the Japanese rather than a subtitle
box: the question's English in the empty strip under it, each choice's
English to its right, pink or grey like the choice it belongs to
(`ContinueScreen` in `src/subtitles.c`, recognised by a fingerprint of BG1
tile rows 4-5). Sheet rows: continue.question, continue.yes, continue.no.
The subtitle loader now keeps every sheet line, so further screens only need
a recogniser and a layout.

## Smoothing shaders (Nov 30)

The SNES draws 256×224 pixels; a screen enlarges that about 5×. The
framework's OpenGL presenter can run libretro-style GLSL shaders on the way
(the loader is borrowed from the Super Mario World port), and the launcher
lists every `.glslp` preset in `assets/shaders` (folders starting with `_`
are hidden). The game opts in with `shader_supported`.

Compared on real screens (character select, title logo, intro art):
linear filtering only blurs; xBR rounds stair-steps into curves with crisp
outlines; xBRZ is similar and rounder; Super-xBR looks painted (kura: weird);
OmniScale is gentle; ScaleFX renders garbage in our presenter. Shipped:
**Smooth (xBR)** and **Gentle (OmniScale)**, both MIT; default none. xBRZ
was left out because the shader carries Zenju's GPL-3.0 xBRZ code. Headless
captures go through the shader, so comparisons can be made without a
window: set `Shader =` in the build's config.ini for the run.

## The subtitle font: DotGothic16 (Nov 30)

The first subtitle font was M PLUS Rounded squeezed into 13 pixels; every
variation of it (bolder, outlined, bigger) looked much the same and read
poorly. Fonts *drawn for pixels* are a different thing: one line in five
free pixel fonts made the difference obvious at once, and kura picked
**DotGothic16** (Fontworks, OFL), designed for 16-pixel Japanese game text.
`tools/font/make_subtitle_glyphs.py` renders it without antialiasing into
`translation/font/subtitle-font.txt` (16 rows, dark outline), which the
subtitles now load. Lesson: compare typefaces before tuning one.

**Fading like the original (Nov 30).** Traced the Japanese text's brightness
frame by frame: on the black screens a line fades in over ~57 frames and out
over ~30; over pictures, in and out over ~30. The subtitle's opacity is now
that brightness on every frame, so it fades exactly with the original. Two
sentences are split in the Japanese (intro.04 → 05, intro.06 → 07: the game
swaps the first half for the second in one frame); for those the first half
stays on the top line and the second fades in underneath, with the box
sized for the whole sentence from the start so nothing moves.

**Crisp by default (Nov 30).** On most screens the SNES picture does not fit
a whole number of times (1080 lines / 224 = 4.82), so with plain nearest
scaling some pixel columns are 4 screen pixels wide and some 5, which reads
as fuzzy or wobbly; on kura's 4K screen it looked blurry. The sharp-bilinear
shader gives every pixel the same size with a hair-thin soft edge, and kura
found it a big improvement, so it is the default for new installs: the game
supplies its own first-start config.ini (`default_config_ini` in
`src/main.c`, the framework's text plus the Shader line).

## The announcer's voice clips (Nov 30)

No fan script of the commentary exists online (Japanese wikis quote a few
lines; their pages refuse automated readers), so the lines come from the game
itself. Voices are BRR sound data in the ROM's upper half (from about
`$18:0000` file offset 0x1A0000 up to the end, 46 of the 32 KB banks, mixed
with music and sound-driver data in some banks). Each clip: a 16-bit length
equal to its BRR block count × 3, then the 9-byte blocks, the last with the
END flag; clips never cross a bank. Following that chain from every hit of a
rough BRR scan gives **229 clips, 4.3 minutes**, 0.2-2.1 s each.

Playback speed from the running game: the sound chip memory held clip 97 at
`$D700`, and DSP channel 5 played sample 67 (directory entry → `$D700`) at
pitch 1071 = 32000 × 1071 / 4096 ≈ **8,367 Hz**. A whole clip is copied into
the sound chip before it plays (not streamed).

The clips are decoded to WAV (kept private, beside the builds) and listed in
the sheet as voice.001-voice.229 for kura to transcribe; tools in
`tools/voices/`. Next: find which clip plays when (the game's call that
uploads a clip), so subtitles can show the line.

**Which clip plays when.** `src/voices.c` checks the voice buffer at sound
RAM `$D700` each frame against the start of every clip (ROM offsets in
`src/voice_clips.h`); `PARODIUS_VOICE_TRACE=1` logs `[voice] f=… clip=…`.
One run through the intro, menus and stage 1 heard 46 different clips: the
announcer narrates the whole opening story (about two clips per story line),
calls the title (030, 199), comments on character select (021) and the
setup menus (077, 169, 222), and in stage 1 repeats a handful (161, 164,
085, 061, 185, ...) as the player dies and respawns. The sheet's notes now
say where each was heard.

## Menu subtitles (Nov 30)

Menus get English beside or under the Japanese, never over it, drawn from a
list of labels per screen (`ShowMenu` in `src/subtitles.c`). Most menus keep
their text on BG1 over a wallpaper on BG2, so a fingerprint of BG1 tile rows
1-2 (the title) identifies the screen; a character's report card shows the
character in its title row and is recognised by its first stats line
instead. Selection state, where shown: the main menu's cursor is the little
penguin sprite (tile $010) left of the choices, 24 lines per choice; the
play-setup power-up mode is WRAM $0792 (0 auto, 1 manual); the continue
screen swaps palettes 2 and 4. The stage-start screen (いきまーす!!) is all
sprites and is recognised by two of them. Titles use a tiny 10-pixel cut of
DotGothic16 in the thin strip under the Japanese (kura's request); the
setup's mode choice, the main menu's choice and the report card lines use
the small or tiny cut. Screens done: main menu, character select, play
setup, stage start, continue, rankings menu and table, report card list
and page.

**Options screens (Nov 30).** OPTIONS-1 and OPTIONS-2 are already in English.
The one Japanese word, OSHABERI (the announcer switch), comes from a text
table in the ROM (screen position, letter codes A = $1A ..., Y = $03, '.' =
$0A, end $FF; "OSHABERI.." at file offsets $4F752 and $4F75F, one per
player). While the translation is on, those 10 codes become "ANNOUNCER." in
the loaded ROM image, so the game itself draws it, highlight included; they
are put back when it is off. (COMMENTARY was tried first: the value is
drawn right after the 10 codes, so it read "COMMENTARYOFF".)

## Two players (Nov 30)

Tested with the autopilot driving both pads (input-script lines like
`9000 2:START`): main menu ふたりであそぶ, then both players through
character select and setup. The Super Famicom version's 2-player mode takes
turns: one ship on screen, and when a player loses a life the other plays.
The HUD keeps a 1P and a 2P score and the power-up gauge shows the current
player's (Vic Viper's MISSILE/DOUBLE/F.FIELD, then Lord British's
T.H.WIND/RIPPLE/M.SHIELD). It ran through to the continue screen with no
problems. The framework always routes two pads into the game; the game's
`num_players` only decides what the launcher shows, so it is now 2 (Player 1
/ Player 2 tabs).

## Continues (Nov 30)

Choosing やるよ～ん on the continue screen uses a credit (CREDITS 08 → 07)
and goes back to character select (you can switch characters), the setup
screen and いきまーす!!; the stage starts over from its beginning with the
score reset and the high score kept. Losing all lives again brings the
continue screen back. Choosing やだも～ん ends the game and, with a high
score, opens name entry (なまえをとーろくしてね!!, らんきんぐ：N and a letter grid):
two new sheet rows, name.title and name.rank.

## Subtitle box only over the picture

The story subtitles' translucent box is now drawn pixel by pixel: where the
game's picture under it is black (every channel <= 12 in the PPU's render
buffer), the box is left out, since over black it was only a darker patch
(kura). Where a line overlaps a picture, the box stays there for
readability. The picture can change under a line that stays, so each frame
a fingerprint of the black/not-black pixels under the box is compared and
the caption redrawn when it changes.

## The endings (Nov 30)

One headless run per character (stage select to 08 MATURI, invincibility,
the autopilot; about 8 minutes each, 6 at a time). The character grid on
character select: Right moves along a row of 6, Down changes row (3 rows);
two grid spots repeat a character, so 16 characters in all.

Every character gets the same short scene before the staff credits: the
character opens a sliding door, looking for the **phantom takoyaki**
(幻のタコヤキ), and finds Mr. Glory (the black bomb from the opening) with
the empty box. He says …… ごちそうさま ("thanks for the meal") and
それじゃあ ("well, see ya"), and leaves. Only the character's own lines
change: an opening line (radio talk for Vic Viper and Lord British, baby
talk for Rupa and Upa, cat sounds for Ran and Mike, "Daddy!" for
Takohiko, a made-up script for Doitsu and Soitsu), then usually あっ！？
and えっ！？. All of them are in the sheet as ending.* rows. The credits
and the closing "WE LOVE SHOOTING GAMES !" are already in English.

**Ending subtitles (Dec 1):** every ending line is BG3 text, shown alone
between black gaps, so the opening's BG3 fingerprints work as they are
(16 traced runs, `PARODIUS_TEXT_TRACE=1`). Shared lines have the same
fingerprint in every run. Lines that two characters share have one
fingerprint: Vic Viper's second line is Lord British's, Upa's lines are
Rupa's 3 and 2 (in that order), Mike's are Ran's 3 and 2. The English goes
at the top, above the picture.

## Megaphone words (paused, Dec 1)

One bell power-up gives a megaphone that pushes Japanese words out of the
front of the ship. Not translated yet. What is known:
- 8 autopilot runs (one per stage) never picked it up, so it needs a save
  state taken while it is active (Shift+F1 writes
  `saves/jikkyouoshaberiparodius_save1.sav`), or the bell logic found.
- The announcer's "Megaphone assault!" is clip 226. The game's voice
  pointer table is in ROM around file offset `$1A0E7`: 3-byte pointers to
  each clip's length word (banks `$20-3F` = file `$200000+`, banks
  `$A0-BF` = file `$100000+`); clip 226 is the entry at `$1A31B`.
- The "Chatting Parodius Live!" patch translated the megaphone phrases, so
  its changed areas should hold the English word graphics. Its big changed
  areas are compressed (LZSS, see above). A first Python decoder from the
  `80:EF0C` disassembly is in `~/decomp/megaphone/lz.py` (on Rumi, not in
  the repo): it runs but its output does not look like tiles yet (check the
  window start and the `$A0-$BF` pair order against the real decompressor).
- Plan: redraw the word sprites in English in the same tile space (the
  hit box is separate from the picture, so gameplay does not change).

## Slowdown: it's the main CPU, not the SA-1 (Dec 3)

On the Super Famicom this game slows down when the screen gets busy, most
of all on stage 7. Slowdown here means *late frames*: the vblank handler
finds the previous frame's work unfinished (`$3A` still set, see "Does our
port lag?") and skips a frame of game logic. A test switch,
`PARODIUS_TEST_LATE=1`, counts them and prints the count every 1200 frames.

**First guess: the SA-1.** The game puts its heavy work on the SA-1, so
the first test ran the SA-1 faster (test switch `PARODIUS_SA1_SPEED`, 100
to 400%: each SA-1 instruction costs fewer master clocks). Stage 7 barely
changed: about 110-226 late frames per 1200 at every speed from 100% to
400%. Stage 5 got somewhat better but still lagged. So the SA-1 has time to
spare; something else runs out.

**The main CPU.** The same idea applied to the 65816 in the console itself
(3.58 MHz): every instruction's cost in master clocks is scaled down, in
both the translated code (`cpu_add_aot_master_cycles`) and the interpreter
(per-opcode charge in `interp_bridge.c`), with the remainder carried over
so small 6- and 8-clock charges still add up exactly. The beam (picture
timing), the sound chip and the SA-1 keep real time, so the game does not
run faster: frames simply finish in time. Late frames per 1200 in gameplay:

| Stage | 100% | 150% | 200% |
|---|---|---|---|
| 7 | 112-226 | 77 | **0** |
| 5 | up to 252 | | **0** |
| 8 | up to 33 | | **0** |
| 2, 3, 4, 6 | a few | | **0** |

kura played stage 7 and the slow part of stage 1 at 200%: no slowdown at
all, sound fine.

**In the port.** 200% is the default. The launcher's Mods page has a
**CPU speed** package (`parodius.speed`) with one switch, **Original
slowdown**, which puts the main CPU back at 100% (stage 7 then lags exactly
as before: 134 and 202 late frames in the same test windows). The test
switch `PARODIUS_CPU_SPEED=<100..400>` overrides both.

Cost on the PC: a headless run on Rumi goes from about 212 fps to about
139 fps at 200%, still more than twice real time.

**Testing faster.** Test runs had been paced to 60 fps, so a run to frame
24000 took almost 7 minutes. A `--script` file with the line `turbo on`
next to the `--input-script` lets them run flat out (~210 fps).
