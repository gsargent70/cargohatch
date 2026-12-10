#!/bin/sh
# Draws the banner for the top of the itch.io page (1920 x 560, shown at
# half that) from the logo, in the cover's colours:
#
#   sh packaging/itch/make-banner.sh [OUT.png]
#
# Needs rsvg-convert, magick and the Noto Sans fonts.
set -eu
cd "$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)"
OUT="${1:-packaging/itch/cargohatch-itchio-banner.png}"
work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT
rsvg-convert -w 1240 assets/logo/cargohatch.svg -o "$work/logo.png"
magick -size 1920x560 radial-gradient:"#17404a"-"#0d252d" \
    "$work/logo.png" -gravity north -geometry +0+36 -composite \
    -font /usr/share/fonts/noto/NotoSans-Black.ttf -pointsize 88 -fill "#ffc145" \
    -gravity north -annotate +0+388 "Stow it. Sort it. Ship it." \
    -alpha off -depth 8 -interlace none -strip -define png:color-type=2 "$OUT"
magick identify "$OUT"
