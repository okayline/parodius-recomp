# Jikkyou Oshaberi Parodius Recomp

A native recompilation of **Jikkyou Oshaberi Parodius** (JPN), built on
[snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp).

| | |
|---|---|
| ![Title screen](docs/screenshots/title.png) | ![Opening story with English subtitles](docs/screenshots/opening-subtitles.png) |
| ![Main menu with English subtitles](docs/screenshots/main-menu.png) | ![Mr. Glory with an English subtitle](docs/screenshots/mr-glory.png) |
| ![Character select](docs/screenshots/character-select.png) | ![Stage 1](docs/screenshots/stage1.png) |

With the default Crisp picture filter; English subtitles on (Mods → Translation).

Konami's 1995 Parodius for the Super Famicom, with live ("jikkyou")
commentary, ported to run natively, with English subtitles.

> **This project does not include any game assets. Please provide your own
> copy of the game.**

## Status

**Playable from start to the ending** (v2.0.0, Dec 3, 2026): all eight
stages, every boss, all 16 characters' endings, the credits and the second
loop, with no crashes or freezes in testing, and the Windows build has been
played with accurate sound. Two-player mode and continues work.

**No slowdown.** The original slows down when the screen gets busy (most of
all on stage 7) because the console's main processor runs out of time. This
port runs it at twice the real speed, so every frame finishes in time and
the game never slows down. To play with the original slowdown, switch on
launcher → Mods → CPU speed → **Original slowdown**. How we found it:
[docs/NOTES.md](docs/NOTES.md#slowdown-its-the-main-cpu-not-the-sa-1-dec-3).

**English subtitles** (launcher → Mods → Translation) cover the opening
story, the title screen, all menus, the continue screen, high-score name
entry, every ending and the announcer's voice lines (the ones translated so
far, in the bottom centre of the screen, more as they are done). The Mods
page also has cheats (stage select, infinite lives).

## Download

Windows builds are on the [Releases](https://github.com/parodius-project/parodius-recomp/releases)
page. Unzip, run `JikkyouOshaberiParodiusSNESRecomp.exe` and point it to
your copy of the game the first time. Windows may warn about an unknown
publisher (the build isn't signed): choose **More info → Run anyway**. What we have
learned: [docs/NOTES.md](docs/NOTES.md). English translation:
[translation/](translation/).

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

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

The launcher remembers your choice and its window size, and has display,
audio and input settings. During play, Select + click the left stick (or
Ctrl+L) opens it.

## Layout

| Path | What lives there |
|---|---|
| `recomp/` | Analysis input: `bank*.cfg`, `symbols.toml`, coverage recordings in `profiles/` |
| `src/` | Host code: `main.c`, `game_rtl.c`, `subtitles.c` (English subtitles), `voices.c` (which announcer clip is playing), `debug_cmds.c` |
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
16-pixel game text, converted to `translation/font/subtitle-font.txt` and to
13- and 10-pixel versions for the story and the small labels.

## Smoothing shaders

Launcher → Settings → Shader offers picture filters; the default is
**Crisp**, which keeps every pixel the same size on any screen (choose none
for plain sharp pixels). They are third-party files from the
[libretro GLSL shader collection](https://github.com/libretro/glsl-shaders):
**Smooth (xBR)** by Hyllian and **Gentle (OmniScale)** by Lior Halphon (MIT),
**Crisp (sharp bilinear)** by Themaister (public domain) and **Sharpen
(adaptive)** by bacondither (BSD 2-clause). Details in `assets/shaders/_passes/README.md`.

## Acknowledgements

**"Chatting Parodius Live!"**, the English translation patch for the
original cartridge game by **Reld** (original hacking), **Onoreto**
(original translation) and **advancedpillow** (production), released in
2023: [romhack.ing entry](https://www.romhack.ing/database/content/entry/yNNw5JQBNs8FWu0CCo2Y/jikkyou-oshaberi-parodius-english-translation).
Running their patch inside this port, and switching its changes off one at a
time, is how we learned where the game keeps its text: that the opening
story lines are pre-drawn pictures rather than text, and how the game's
script system works (see `docs/NOTES.md`). Their patch also makes the same
small code change that gets the stage select cheat working, which confirmed
ours. The subtitles here are our own translation, written fresh in our
sheet; nothing from their patch is included in this repository or the
downloads. If you want the whole game in English on original hardware or an
emulator, their patch is the place to go.

## License

This project's own source is under the license in `LICENSE`. The framework
carries its own terms: see `snesrecomp/LICENSE` and
`snesrecomp/THIRD_PARTY_ATTRIBUTION.md`. Neither covers the game itself,
which is not distributed here.
