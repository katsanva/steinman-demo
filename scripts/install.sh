#!/bin/sh
# Copies the plugin, and the BioShock: Legacy Edition plugin loader if given, into a game folder.
# Usage: scripts/install.sh <folder with BioshockHD.exe> [<the loader's dxgi.dll>]
# The loader (https://github.com/SnowTempest/BioShock-Legacy-Edition-Plugins) loads every .dll in BioPlugins\.
set -e
here="$(cd "$(dirname "$0")/.." && pwd)"
game="${1:?usage: $0 <folder with BioshockHD.exe> [<loader dxgi.dll>]}"
[ -f "$game/BioshockHD.exe" ] || { echo "no BioshockHD.exe in $game" >&2; exit 1; }
[ -f "$here/build/SteinmanDemo.dll" ] || { echo "build first: ./build.sh" >&2; exit 1; }
if pgrep -f 'BioshockHD.exe' >/dev/null; then echo "the game is running: close it first" >&2; exit 1; fi
[ -z "$2" ] || cp "$2" "$game/dxgi.dll"
[ -f "$game/dxgi.dll" ] || echo "note: no dxgi.dll (the loader) in $game yet: pass it as the second argument" >&2
mkdir -p "$game/BioPlugins"
cp "$here/build/SteinmanDemo.dll" "$game/BioPlugins/"
echo "installed: $game/BioPlugins/SteinmanDemo.dll"
