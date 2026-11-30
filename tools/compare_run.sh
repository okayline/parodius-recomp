#!/bin/sh
# Run a build headless on a fixed route and write one picture every EVERY
# frames, for comparing two builds or settings picture by picture.
# usage: tools/compare_run.sh BINARY OUTDIR [FRAMES] [EVERY] [INPUT]
#   extra environment (e.g. SNESRECOMP_LLE_INTERP_TARGET_FILE) passes through.
set -eu
BIN=$1; OUT=$2; FRAMES=${3:-2400}; EVERY=${4:-30}; INPUT=${5:-}
ROM=${ROM:-$HOME/roms/Jikkyou Oshaberi Parodius (Japan).sfc}
rm -rf "$OUT"; mkdir -p "$OUT"
set -- --no-launcher --rom "$ROM" --capture-out "$OUT" --capture-size 256x224 \
       --capture-every "$EVERY" --exit-at-frame "$FRAMES"
[ -n "$INPUT" ] && set -- "$@" --input-script "$INPUT"
cd "$(dirname "$BIN")"
SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy DISPLAY= nice "$BIN" "$@" > "$OUT/log" 2>&1
