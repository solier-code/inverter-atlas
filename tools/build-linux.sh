#!/bin/bash
# Build the Linux desktop app. The headless core always builds with cc; the
# GTK/WebKit graphical mode is added only when its libraries are present, so
# this script and `make linux-check` work on a server with no display.
set -eu
cd "$(dirname "$0")/.."
if [ "$(uname -s)" != Linux ]; then
  echo "This script targets Linux. Use tools/build-mac.sh on macOS." >&2
  exit 1
fi
: "${CC:=cc}"
mkdir -p dist/linux-build
bundle="dist/Inverter Atlas.linux"
rm -rf "$bundle"
mkdir -p "$bundle/resources"
# Keep vendor images out of the bundle: only the generated browser pages ship.
cp dist/index.html dist/equipment-room.html src/macos/study.html "$bundle/resources/"

common="src/app/study_cli.c src/macos/Study.c src/settings/settings.c src/linux/app.c"
cflags="-std=c99 -Wall -Wextra -Werror -O2"

if pkg-config --exists gtk+-3.0 webkit2gtk-4.1 2>/dev/null; then
  pkg="gtk+-3.0 webkit2gtk-4.1"
elif pkg-config --exists gtk+-3.0 webkit2gtk-4.0 2>/dev/null; then
  pkg="gtk+-3.0 webkit2gtk-4.0"
else
  pkg=""
fi

if [ -n "$pkg" ]; then
  # shellcheck disable=SC2086
  $CC $cflags -DATLAS_GUI $(pkg-config --cflags $pkg) $common \
    $(pkg-config --libs $pkg) -o "$bundle/InverterAtlas"
  echo "Built $bundle/InverterAtlas (GTK/WebKit GUI, using $pkg)"
else
  # shellcheck disable=SC2086
  $CC $cflags $common -o "$bundle/InverterAtlas"
  echo "Built $bundle/InverterAtlas (headless only: install GTK 3 and WebKit2GTK for the GUI)" >&2
fi
