#!/bin/sh
# Draws the itch.io cover (630 x 500) from the logo and a screenshot:
#
#   sh packaging/itch/make-cover.sh [OUT.png]
#
# Run bin/itch-screenshots first. Needs rsvg-convert, magick and the Noto
# Sans fonts. itch.io wants an opaque, plain 8-bit RGB PNG.
set -eu
cd "$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)"
OUT="${1:-packaging/itch/cargohatch-itchio-cover.png}"
FONT=/usr/share/fonts/noto/NotoSans-Black.ttf
SMALL=/usr/share/fonts/noto/NotoSans-Bold.ttf
# The colours can be changed from outside; the light version is
# TOP=#fdf3df EDGE=#efd6a6 INK=#1f6f6b SOFT=#7a5a1e.
TOP="${TOP:-#17404a}" EDGE="${EDGE:-#08171d}" INK="${INK:-#ffc145}" SOFT="${SOFT:-#d9efe9}"
work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT

rsvg-convert -w 1160 assets/logo/cargohatch.svg -o "$work/logo.png"
# The middle of the two-sided window, running off the bottom of the cover.
magick packaging/itch/screenshots/1-two-sides.png -resize 1120x "$work/shot.png"
magick "$work/shot.png" -bordercolor "#3d8f89" -border 5 \
    \( +clone -background "#3a2a08" -shadow 45x14+0+8 \) +swap -background none -layers merge +repage "$work/framed.png"

# Drawn at twice the size, then halved.
magick -size 1260x1000 radial-gradient:"$TOP"-"$EDGE" \
    "$work/logo.png" -gravity north -geometry +0+36 -composite \
    -font "$FONT" -pointsize 84 -fill "$INK" -gravity north -annotate +0+372 "Stow it. Sort it. Ship it." \
    -font "$SMALL" -pointsize 42 -fill "$SOFT" -annotate +0+494 "The two-sided file manager for Linux" \
    "$work/framed.png" -gravity north -geometry +0+570 -composite \
    -crop 1260x1000+0+0 +repage -resize 630x500 -alpha off -depth 8 -interlace none -strip \
    -define png:color-type=2 "$OUT"
magick identify -format '%f %wx%h %[channels] %z-bit, interlace %[interlace]\n' "$OUT"
