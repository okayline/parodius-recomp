#!/usr/bin/env sh
# Regenerate Jikkyou Oshaberi Parodius using its verified project recipe.
# recomp/generate.toml selects rom_identity.txt and any title hooks.
set -eu
# The game sets the SA-1 Super MMC once at reset ($00:FF75: $2220-$2223 =
# 80 82 80 81) and runs with it; analysis must decode those bytes, not the
# power-on mapping (docs/NOTES.md, "Reset"). Needs our snesrecomp patch
# patches/snesrecomp-sa1-mmc-analysis.patch.
export SNESRECOMP_SA1_MMC="${SNESRECOMP_SA1_MMC:-80,82,80,81}"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
ENGINE=${SNESRECOMP_ROOT:-$ROOT/snesrecomp}
[ -f "$ENGINE/tools/regen_project.sh" ] || {
  echo "snesrecomp is not initialized; run git submodule update --init --recursive" >&2
  exit 1
}
exec sh "$ENGINE/tools/regen_project.sh" --project-root "$ROOT" "$@"
