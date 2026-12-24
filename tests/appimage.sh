#!/bin/sh
# CFG-18: checks a built AppImage the way a user would meet it, on this
# computer rather than the one it was built on:
#   - every library the program and its plugins load is found, inside the
#     AppImage or on the system, with no LD_LIBRARY_PATH;
#   - AppRun exports nothing, and qt.conf points Qt at the bundled plugins;
#   - it runs: --version, then a real start (offscreen, scratch home) that
#     stays up and writes the D-Bus service file starting the AppImage file
#     itself, not the folder it's unpacked in for the moment.
#
#   tests/appimage.sh dist/CargoHatch-<version>-x86_64.AppImage
# Skipped when no AppImage is given or found.
set -eu
IMAGE="${1:-}"
if [ -z "$IMAGE" ]; then
    ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
    IMAGE="$(ls -t "$ROOT"/dist/CargoHatch-*.AppImage 2>/dev/null | head -n 1 || true)"
fi
if [ -z "$IMAGE" ] || [ ! -f "$IMAGE" ]; then
    echo "SKIP appimage: none built (bin/build-appimage)"
    exit 0
fi
IMAGE="$(realpath "$IMAGE")"

DIR="$(mktemp -d)"
sweep() {
    for p in /proc/[0-9]*; do
        if { tr '\0' '\n' <"$p/environ"; } 2>/dev/null | grep -qx "HOME=$DIR/home"; then
            kill "${p#/proc/}" 2>/dev/null || true
        fi
    done
    sleep 0.5
    rm -rf "${DIR:?}"
}
trap sweep EXIT
fail() {
    echo "FAIL appimage: $*"
    exit 1
}

# What's inside.
(cd "$DIR" && "$IMAGE" --appimage-extract >/dev/null)
ROOT="$DIR/squashfs-root"
[ -x "$ROOT/usr/bin/cargohatch" ] || fail "no usr/bin/cargohatch"
grep -q "Plugins = plugins" "$ROOT/usr/bin/qt.conf" || fail "qt.conf doesn't name the plugins"
if grep -v "^#" "$ROOT/AppRun" | grep -Eq "export|LD_LIBRARY_PATH|QT_PLUGIN_PATH"; then
    fail "AppRun sets variables that programs CargoHatch opens would inherit"
fi
for need in platforms/libqwayland.so platforms/libqxcb.so imageformats/libqjpeg.so \
    multimedia/libffmpegmediaplugin.so tls/libqopensslbackend.so printsupport/libcupsprintersupport.so; do
    [ -f "$ROOT/usr/plugins/$need" ] || fail "no plugin $need"
done
for need in cargohatch/LICENSE qt6/LGPL-3 ffmpeg/LGPL-2.1 taglib/COPYING.LGPL; do
    [ -f "$ROOT/usr/share/licenses/$need" ] || fail "no licence $need"
done
[ -z "$(find "$ROOT/usr/lib" -name "libcups*")" ] || fail "CUPS is bundled; it should be the computer's own"

# Every library found, with nothing but the RUNPATHs to help.
missing="$(find "$ROOT/usr/bin/cargohatch" "$ROOT/usr/lib" "$ROOT/usr/plugins" -type f -name "*" |
    while read -r f; do
        file -b "$f" | grep -q "^ELF" || continue
        env -u LD_LIBRARY_PATH ldd "$f" 2>&1 | grep "not found" | sed "s|^|${f#"$ROOT"/}: |" || true
    done)"
[ -z "$missing" ] || fail "libraries not found:
$missing"
if strings -a "$ROOT/usr/bin/cargohatch" | grep -q "^/home/\|/build/cargohatch/"; then
    fail "the program names a build machine's path"
fi

# It runs.
version="$(QT_QPA_PLATFORM=offscreen "$IMAGE" --version 2>&1)" || fail "--version: $version"
echo "$version" | grep -Eq "^cargohatch [0-9]+\.[0-9]+\.[0-9]+" || fail "--version said: $version"

# A real start, choosing CargoHatch for folders already: the service file
# it writes must start the AppImage file.
mkdir -p "$DIR/home" "$DIR/config" "$DIR/data/applications" "$DIR/cache" "$DIR/state" "$DIR/runtime" "$DIR/folder"
chmod 700 "$DIR/runtime"
printf '[Default Applications]\ninode/directory=cargohatch.desktop\n' >"$DIR/config/mimeapps.list"
printf '[Desktop Entry]\nType=Application\nName=CargoHatch\nExec=cargohatch %%U\nMimeType=inode/directory;\n' \
    >"$DIR/data/applications/cargohatch.desktop"
# Without FUSE (a CI runner), the AppImage unpacks itself instead.
EXTRACT=""
[ -n "${APPIMAGE_EXTRACT_AND_RUN:-}" ] && EXTRACT="APPIMAGE_EXTRACT_AND_RUN=1"
BUS=""
command -v dbus-run-session >/dev/null && BUS=dbus-run-session
env -i PATH="/usr/bin:/bin" HOME="$DIR/home" XDG_CONFIG_HOME="$DIR/config" XDG_DATA_HOME="$DIR/data" \
    XDG_CACHE_HOME="$DIR/cache" XDG_STATE_HOME="$DIR/state" XDG_RUNTIME_DIR="$DIR/runtime" \
    XDG_DATA_DIRS="$DIR/none" QT_QPA_PLATFORM=offscreen $EXTRACT \
    $BUS "$IMAGE" "$DIR/folder" >"$DIR/out.log" 2>&1 &
sleep 4
if ! kill -0 $! 2>/dev/null; then
    fail "it ended at once: $(cat "$DIR/out.log")"
fi
if grep -Eiq "cannot load library|could not (find|load)|undefined symbol|not found" "$DIR/out.log"; then
    fail "it complained: $(cat "$DIR/out.log")"
fi
if [ -n "$BUS" ]; then
    service="$DIR/data/dbus-1/services/org.freedesktop.FileManager1.service"
    [ -f "$service" ] || fail "no service file written: $(cat "$DIR/out.log")"
    grep -qF "Exec=$IMAGE --service" "$service" || grep -qF "Exec=\"$IMAGE\" --service" "$service" ||
        fail "the service file doesn't start the AppImage: $(cat "$service")"
fi
echo "PASS appimage: $(basename "$IMAGE")"
