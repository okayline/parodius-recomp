#!/bin/sh
# Make the Windows release zip from a MinGW build (build-win by default):
#   dist/JikkyouOshaberiParodiusRecomp-v<VERSION>-Windows-x64.zip
# The name carries the system and processor so RecompLauncher picks it, and
# recomplauncher.json sits at the top next to the program (docs/DEVELOPERS.md
# of elripalda/RecompLauncher). No game files: the player brings their copy.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build=${1:-"$root/build-win"}
version=$(cat "$root/VERSION")
name=JikkyouOshaberiParodiusRecomp-v$version-Windows-x64
stage="$root/dist/$name"
rm -rf "$stage" "$root/dist/$name.zip"
mkdir -p "$stage"
cp "$build/JikkyouOshaberiParodiusSNESRecomp.exe" "$stage/"
cp -r "$build/assets" "$build/translation" "$build/mods" "$stage/"
# Written at run time, never shipped: launcher state, and local-only box art.
rm -f "$stage/mods/preloaded/state.toml" "$stage/assets/img/boxart.png"
cp "$root/recomplauncher.json" "$stage/"
sed "s/@VERSION@/$version/" "$root/packaging/README-windows.txt" > "$stage/README.txt"
(cd "$root/dist" && zip -qr "$name.zip" "$name")
echo "$root/dist/$name.zip"
