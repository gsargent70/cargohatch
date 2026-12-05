#!/bin/sh
# Builds testpointer into OUT (default: beside this script, in build/).
set -eu
HERE="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
OUT="${1:-$HERE/build}"
mkdir -p "$OUT"
wayland-scanner client-header "$HERE/wlr-virtual-pointer-unstable-v1.xml" "$OUT/wlr-virtual-pointer-unstable-v1-client-protocol.h"
wayland-scanner private-code "$HERE/wlr-virtual-pointer-unstable-v1.xml" "$OUT/wlr-virtual-pointer-unstable-v1-protocol.c"
gcc -O2 -Wall -o "$OUT/testpointer" -I"$OUT" "$HERE/testpointer.c" "$OUT/wlr-virtual-pointer-unstable-v1-protocol.c" $(pkg-config --cflags --libs wayland-client)
echo "$OUT/testpointer"
