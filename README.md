# Jikkyou Oshaberi Parodius Recomp

A native recompilation of **Jikkyou Oshaberi Parodius** (JPN), built on
[snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp).

Konami's 1995 Parodius for the Super Famicom, with live ("jikkyou")
commentary, ported to run natively, with an English translation planned.

> **This project does not include any game assets. Please provide your own
> copy of the game.** Nothing from the game is distributed here, in the
> repository or in any release; the recompiled code is generated locally from
> your copy and is never committed.

## Status

Early, but **playable from start to the ending** (Nov 30, 2026): all eight
stages, every boss, the ending and credits, and the second loop, with no
crashes or freezes in testing. Not yet tested: continues, 2 players, every
character. What we have
learned: [docs/NOTES.md](docs/NOTES.md). English translation:
[translation/](translation/).

## Supported version

| | |
|---|---|
| Title | Jikkyou Oshaberi Parodius |
| Region | Japan |
| Cartridge chip | SA-1 |
| CRC32 | `177937ab` |
| SHA-256 | `6a2f280ed1ef5166d95e3b0eb1a6665564f7ddcfd3feaf53344a1268b54b85c6` |

Your copy is checked against these before anything is generated or run;
any other version is refused.

## Build

```sh
git submodule update --init --recursive
bash tools/regen.sh --rom /path/to/your/copy
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Keep your copy of the game outside the repository; `.gitignore` keeps game
files from ever being committed. `tools/regen.sh` checks your copy,
generates `src/gen/*.c` and re-syncs `recomp/funcs.h`. Run it again whenever
anything under `recomp/` changes.

## Run

```sh
./build/JikkyouOshaberiParodiusSNESRecomp                     # the launcher asks for your copy
./build/JikkyouOshaberiParodiusSNESRecomp /path/to/your/copy  # or skip the launcher
```

The launcher remembers your choice and has display, audio and input
settings.

## Layout

| Path | What lives there |
|---|---|
| `recomp/` | Analysis input: `bank*.cfg`, `symbols.toml`, coverage recordings in `profiles/` |
| `src/` | Host code: `main.c`, `game_rtl.c`, `debug_cmds.c` |
| `src/gen/` | Generated C. Never committed; generated locally |
| `snesrecomp/` | Framework submodule |
| `patches/` | Our changes to the framework, applied to the submodule |
| `tools/` | `regen.sh`, `dis.py` (disassembler), comparison and translation scripts |
| `translation/` | English translation script |
| `docs/NOTES.md` | How the game works, as we find out |

## Multiplayer

Single player for now (the game supports two players).

## License

This project's own source is under the license in `LICENSE`. The framework
carries its own terms: see `snesrecomp/LICENSE` and
`snesrecomp/THIRD_PARTY_ATTRIBUTION.md`. Neither covers the game itself,
which is not distributed here.
