#!/usr/bin/env bash
# Build the proxy DLL with MinGW-w64 (WinLibs).
set -e
cd "$(dirname "$0")"

if [ -z "$CC" ]; then
  CC=$(find /c/Users/"$USER"/AppData/Local/Microsoft/WinGet/Packages \
        -maxdepth 5 -name gcc.exe 2>/dev/null | head -1)
fi
if [ -z "$CC" ] || [ ! -x "$CC" ]; then
  CC=$(command -v x86_64-w64-mingw32-gcc || true)
fi
if [ -z "$CC" ] || [ ! -x "$CC" ]; then
  echo "gcc not found; set CC=/path/to/gcc.exe" >&2
  exit 1
fi

"$CC" -O2 -shared -static -o dinput8.dll \
  hook.c log.c config.c dsx.c pad.c effects.c scan.c lua.c rumble.c \
  -Wl,--enable-stdcall-fixup -luser32 -lshell32 -lsetupapi -lhid -lws2_32 -lpsapi
"$CC" -O2 -static -mwindows -o dsxhelper.exe dsxhelper.c -lws2_32
echo "built $(pwd)/dinput8.dll and $(pwd)/dsxhelper.exe"
