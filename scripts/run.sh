#!/bin/sh
# Starts BioShock Remastered with the plugin in a CrossOver bottle on macOS (on Windows, start the game as usual).
# Usage: BOTTLE=<bottle> EXE='<Windows path of BioshockHD.exe>' scripts/run.sh [game args]
#   e.g. scripts/run.sh -nointro -loadsave=MySave     (a map name, if any, goes first: the engine takes it as the map)
# Log: BioPlugins\SteinmanDemo.log beside the exe.
#
# dxgi=n,b: the game folder's dxgi.dll (the loader) first; it loads the system one itself. Without it CrossOver uses
# its own dxgi and the plugin never loads.
# xinput1_3=b: Wine's own XInput. A bottle with the DirectX June 2010 redist has Microsoft's xinput1_3.dll in
# syswow64, and a bottle that prefers native xinput1_3 then loads it: the game drops from ~45 fps to ~3.
# Wine takes --dll once, so both go in one list.
# -changevideo skips the engine's single-instance check; it goes last, since a first argument is taken as the map.
CX="${CX:-$HOME/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine}"
BOTTLE="${BOTTLE:?set BOTTLE to the CrossOver bottle}"
EXE="${EXE:?set EXE to the Windows path of BioshockHD.exe, e.g. C:\\Games\\BioShock\\Build\\Final\\BioshockHD.exe}"
if ! pgrep -f 'Steam\\steam.exe' >/dev/null; then
    echo "starting Steam in $BOTTLE (sign in if it asks, then run this again)"
    nohup "$CX" --bottle "$BOTTLE" --cx-app 'C:\Program Files (x86)\Steam\steam.exe' -silent >/dev/null 2>&1 &
    exit 0
fi
nohup "$CX" --bottle "$BOTTLE" --dll 'dxgi=n,b;xinput1_3=b' --cx-app "$EXE" "$@" -changevideo >/dev/null 2>&1 &
echo "started"
