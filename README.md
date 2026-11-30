# Jikkyou Oshaberi Parodius Recomp

A native recompilation of **Jikkyou Oshaberi Parodius** (JPN), built on
[snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp).

| | |
|---|---|
| ![Title screen](docs/screenshots/title.png) | ![Opening story with English subtitles](docs/screenshots/opening-subtitles.png) |
| ![Character select](docs/screenshots/character-select.png) | ![Stage 1](docs/screenshots/stage1.png) |

With the default Crisp picture filter; English subtitles on (Mods → Translation).

Konami's 1995 Parodius for the Super Famicom, with live ("jikkyou")
commentary, ported to run natively, with an English translation planned.

> **This project does not include any game assets. Please provide your own
> copy of the game.** No graphics, music, sound or other game data are
> distributed in this repository or in releases (apart from the few
> screenshots in this README); the game reads them from your copy when it
> runs.

## Status

Early, but **playable from start to the ending** (Nov 30, 2026): all eight
stages, every boss, the ending and credits, and the second loop, with no
crashes or freezes in testing, and the Windows build has been played with
perfect sound and no slowdown. Two-player mode works. Not yet tested:
continuing after a game over.

## Download

Windows builds are on the [Releases](https://github.com/okayline/parodius-recomp/releases)
page. Unzip, run `JikkyouOshaberiParodiusSNESRecomp.exe` and point it to
your copy of the game the first time. Windows may warn about an unknown
publisher (the build isn't signed): choose **More info → Run anyway**. What we have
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
| `snesrecomp/` | Framework submodule: our fork's `parodius` branch ([okayline/snesrecomp](https://github.com/okayline/snesrecomp)), upstream plus our fixes, which are offered back as pull requests |
| `tools/` | `regen.sh`, `dis.py` (disassembler), comparison and translation scripts |
| `translation/` | English translation script |
| `docs/NOTES.md` | How the game works, as we find out |

## Multiplayer

Two players, taking turns as in the original Super Famicom version: when one
player loses a life, the other plays. Set up both controllers in the
launcher (Player 1 / Player 2).

## Subtitle font

English subtitles use **DotGothic16** by Fontworks (SIL Open Font License,
`translation/font/LICENSE-OFL-DotGothic16.txt`), a pixel font made for
16-pixel game text, converted to `translation/font/subtitle-font.txt`.

## Smoothing shaders

Launcher → Settings → Shader offers optional shaders; the default is none
(sharp pixels). They are third-party files from the
[libretro GLSL shader collection](https://github.com/libretro/glsl-shaders):
**Smooth (xBR)** by Hyllian and **Gentle (OmniScale)** by Lior Halphon (MIT),
**Crisp (sharp bilinear)** by Themaister (public domain) and **Sharpen
(adaptive)** by bacondither (BSD 2-clause). Details in `assets/shaders/_passes/README.md`.

## License

This project's own source is under the license in `LICENSE`. The framework
carries its own terms: see `snesrecomp/LICENSE` and
`snesrecomp/THIRD_PARTY_ATTRIBUTION.md`. Neither covers the game itself,
which is not distributed here.
