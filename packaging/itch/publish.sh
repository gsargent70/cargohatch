#!/bin/sh
# Uploads a GitHub release of CargoHatch to its itch.io page with butler.
#
#   sh packaging/itch/publish.sh              # the version in src/main.cpp
#   sh packaging/itch/publish.sh 1.1.0        # a given release
#   sh packaging/itch/publish.sh --dry-run    # check, but upload nothing
#
# Downloads the release's AppImage and Arch package from GitHub and pushes
# each to its own channel (see packaging/itch/PAGE.md) with --userversion
# set to the release's version. A channel whose file hasn't changed is
# skipped (--if-changed), so running it again is harmless.
#
# Needs curl and butler (on PATH, or $BUTLER), logged in once with
# `butler login` or given $BUTLER_API_KEY. The page is gsargent/cargohatch
# unless $ITCH_TARGET names another.
set -eu
cd "$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)"

REPO=gsargent70/cargohatch
TARGET="${ITCH_TARGET:-gsargent/cargohatch}"
BUTLER="${BUTLER:-butler}"

dry_run=
version=
for arg in "$@"; do
    case "$arg" in
        --dry-run) dry_run=--dry-run ;;
        -h|--help) sed -n '2,16p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        -*) echo "error: unknown option '$arg'" >&2; exit 2 ;;
        *) version="${arg#v}" ;;
    esac
done
[ -n "$version" ] || version=$(sed -n 's/.*setApplicationVersion("\([^"]*\)").*/\1/p' src/main.cpp)
[ -n "$version" ] || { echo "error: no version given or found in src/main.cpp" >&2; exit 2; }

command -v curl >/dev/null 2>&1 || { echo "error: curl not found" >&2; exit 1; }
command -v "$BUTLER" >/dev/null 2>&1 || {
    echo "error: butler not found; install it from https://itchio.itch.io/butler or set \$BUTLER" >&2
    exit 1
}

work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT INT TERM
url="https://github.com/$REPO/releases/download/v$version"
appimage="CargoHatch-$version-x86_64.AppImage"
package="cargohatch-$version-1-x86_64.pkg.tar.zst"

echo "Downloading the v$version release from GitHub…"
mkdir "$work/linux-appimage" "$work/linux-arch"
for pair in "linux-appimage/$appimage" "linux-arch/$package"; do
    curl -fsSL -o "$work/$pair" "$url/${pair#*/}" || {
        echo "error: couldn't download $url/${pair#*/} (is v$version released, with both files?)" >&2
        exit 1
    }
done
chmod +x "$work/linux-appimage/$appimage"

for pair in "linux-appimage/$appimage" "linux-arch/$package"; do
    channel="${pair%%/*}"
    echo "Pushing $channel to $TARGET:$channel (v$version)…"
    "$BUTLER" push "$work/$pair" "$TARGET:$channel" --userversion "$version" --if-changed $dry_run
done
if [ -z "$dry_run" ]; then
    for channel in linux-appimage linux-arch; do
        "$BUTLER" status "$TARGET:$channel"
    done
fi
