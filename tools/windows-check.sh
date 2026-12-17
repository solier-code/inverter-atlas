#!/bin/bash
# Headless check of the Windows build's shared core. On Windows/CI this runs
# under MSVC via tools/build-windows.ps1; on Linux it cross-compiles just the
# headless core with MinGW when available (no WebView2), and runs it under
# Wine if present. When neither tool is installed it reports a clean skip so
# the portable suite is not blocked.
set -eu
cd "$(dirname "$0")/.."
CXX=x86_64-w64-mingw32-g++
CC=x86_64-w64-mingw32-gcc
if ! command -v "$CXX" >/dev/null || ! command -v "$CC" >/dev/null; then
  echo "Skipping Windows check: MinGW cross-compiler not installed." \
       "Build on Windows with tools/build-windows.ps1 (see docs/windows.md)." >&2
  exit 0
fi
mkdir -p dist/win-build
out=dist/win-build/InverterAtlas-headless.exe
"$CC"  -std=c99   -Wall -Wextra -Werror -O2 -c src/app/study_cli.c -o dist/win-build/study_cli.o
"$CC"  -std=c99   -Wall -Wextra -Werror -O2 -c src/macos/Study.c   -o dist/win-build/study.o
"$CC"  -std=c99   -Wall -Wextra -Werror -O2 -c src/settings/settings.c -o dist/win-build/settings.o
"$CXX" -std=c++17 -Wall -Wextra -Werror -O2 src/windows/app.cpp \
  dist/win-build/study_cli.o dist/win-build/study.o dist/win-build/settings.o -o "$out"
echo "Compiled the Windows headless core ($out)."
if command -v wine >/dev/null; then
  bundle="dist/Inverter Atlas.win"; mkdir -p "$bundle/resources"
  cp dist/index.html dist/equipment-room.html src/macos/study.html "$bundle/resources/"
  cp "$out" "$bundle/InverterAtlas.exe"
  wine "$bundle/InverterAtlas.exe" --self-test
else
  echo "Wine not installed: compiled only, did not run the .exe." >&2
fi
