#!/usr/bin/env bash
# Copy the mod DLL into the game folder.  Pass the bin folder if it is not the
# default one.
set -e
cd "$(dirname "$0")"

GAME_BIN="${1:-/d/Juegos/Watch Dogs Legion/bin}"

if [ ! -f dinput8.dll ]; then
  echo "dinput8.dll not built; run ./build.sh first" >&2
  exit 1
fi
if [ ! -f "$GAME_BIN/WatchDogsLegion.exe" ]; then
  echo "WatchDogsLegion.exe not found in $GAME_BIN" >&2
  exit 1
fi

cp -f dinput8.dll "$GAME_BIN/dinput8.dll"
cp -f dsxhelper.exe "$GAME_BIN/dsxhelper.exe"
# Keep the user's settings: only write the ini when it is not there yet.
if [ -f "$GAME_BIN/wdlegion.ini" ]; then
  echo "kept $GAME_BIN/wdlegion.ini"
else
  cp -f wdlegion.ini "$GAME_BIN/wdlegion.ini"
fi
echo "installed into $GAME_BIN"
echo "to remove it: rm \"$GAME_BIN/dinput8.dll\" \"$GAME_BIN/dsxhelper.exe\""
