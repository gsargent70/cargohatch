#!/bin/sh
# CFG-18: runs inside the packaging/appimage container (bin/build-appimage
# starts it) in /build/cargohatch, a copy of the tree at the git commit
# asked for. Builds CargoHatch against Qt's own binaries, gathers Qt and the
# libraries it needs into an AppDir, and makes the AppImage in /out.
set -eu
cd /build/cargohatch

version=$(sed -n 's/.*setApplicationVersion("\([^"]*\)").*/\1/p' src/main.cpp)
arch=$(uname -m)
name="CargoHatch-$version-$arch.AppImage"

# The program, built here against Qt's own binaries.
mkdir -p build/appimage
# One job per 2.5 GB of free memory, 1 to 8, as bin/build does.
jobs=$(( $(awk '/MemAvailable/ {print $2}' /proc/meminfo) / 2621440 ))
[ "$jobs" -lt 1 ] && jobs=1
[ "$jobs" -gt 8 ] && jobs=8
(cd build/appimage && qmake "../../cargohatch.pro" && make -j"$jobs")

appdir=/tmp/CargoHatch.AppDir
rm -rf "$appdir"
install -Dm755 build/appimage/cargohatch "$appdir/usr/bin/cargohatch"
install -Dm644 pkgbuild/cargohatch.desktop "$appdir/usr/share/applications/cargohatch.desktop"
for size in 16 32 48 64 128 256 512; do
    install -Dm644 "assets/icons/hicolor/${size}x${size}/apps/cargohatch.png" \
        "$appdir/usr/share/icons/hicolor/${size}x${size}/apps/cargohatch.png"
done
install -Dm644 LICENSE "$appdir/usr/share/licenses/cargohatch/LICENSE"
# Of the libraries that don't come from Ubuntu's packages, whose licences
# linuxdeploy brings along: Qt, the FFmpeg in it, and TagLib.
install -Dm644 -t "$appdir/usr/share/licenses/taglib" /usr/share/licenses/taglib/*
install -Dm644 -t "$appdir/usr/share/licenses/qt6" /usr/share/common-licenses/LGPL-3 /usr/share/common-licenses/GPL-3
install -Dm644 -t "$appdir/usr/share/licenses/ffmpeg" /usr/share/common-licenses/LGPL-2.1

# Qt's libraries and plugins, and the libraries they need that a desktop
# may not have, with RUNPATHs pointing at them; no LD_LIBRARY_PATH, which
# programs CargoHatch starts would inherit. Wayland and X11 both (and
# offscreen, for checks without a screen), and the pictures and sound
# CargoHatch reads.
export QMAKE="$QT_DIR/bin/qmake"
export EXTRA_PLATFORM_PLUGINS="libqwayland.so;libqoffscreen.so"
export EXTRA_QT_PLUGINS="waylandcompositor;wayland-decoration-client;wayland-graphics-integration-client;wayland-shell-integration;imageformats;multimedia"
# Printing uses the computer's own CUPS, which has to fit its print server;
# where there's none, printing to a PDF is left. So Qt's plugin for it is
# kept from linuxdeploy, which would bundle CUPS, and put in afterwards.
cups="$QT_DIR/plugins/printsupport/libcupsprintersupport.so"
mv "$cups" /tmp/
linuxdeploy --appdir "$appdir" \
    --executable "$appdir/usr/bin/cargohatch" \
    --desktop-file "$appdir/usr/share/applications/cargohatch.desktop" \
    --icon-file assets/icons/hicolor/256x256/apps/cargohatch.png \
    --plugin qt

install -Dm755 /tmp/libcupsprintersupport.so "$appdir/usr/plugins/printsupport/libcupsprintersupport.so"
patchelf --set-rpath '$ORIGIN/../../lib' "$appdir/usr/plugins/printsupport/libcupsprintersupport.so"

# Our own AppRun: it starts the program and nothing else, so no variable
# is set that programs CargoHatch opens would inherit. Qt finds its plugins
# through the qt.conf linuxdeploy writes beside the program.
rm -f "$appdir/AppRun" "$appdir/AppRun.wrapped"
rm -rf "$appdir/apprun-hooks"
install -m755 packaging/appimage/AppRun "$appdir/AppRun"
test -f "$appdir/usr/bin/qt.conf"

# What the AppImage holds, for the checks in tests/appimage.sh.
(cd "$appdir" && find . -type f -o -type l | sort) >"/out/$name.contents"

ARCH="$arch" appimagetool --no-appstream "$appdir" "/out/$name"
echo "build-in-container: /out/$name"
