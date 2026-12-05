#!/bin/bash
# Render the status screen's states to PNGs on the host, using the PSP's own
# debug font (extracted from the installed PSPSDK) and a disc folder holding
# PSP_GAME/ICON0.PNG and PIC1.PNG (defaults to the fake test disc).
#
#   test/ui_preview.sh [disc_dir] [out_dir]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
PSPDEV="${PSPDEV:-$HOME/pspdev}"
OUT="${2:-$HERE/../preview}"
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
mkdir -p "$OUT"

(cd "$WORK" && "$PSPDEV/bin/psp-ar" x "$PSPDEV/psp/sdk/lib/libpspdebug.a" font.o &&
    "$PSPDEV/bin/psp-objcopy" -O binary --only-section=.data font.o font.bin)

DISC="${1:-}"
if [ -z "$DISC" ]; then
    python3 -I "$HERE/make_fake_umd.py" "$WORK/disc"
    DISC="$WORK/disc"
fi

cc -std=gnu99 -O1 -Wall -Wno-unused-function -DUMDUSB_VERSION="\"${VERSION:-dev}\"" -o "$WORK/ui_preview" "$HERE/ui_preview.c" -lz
"$WORK/ui_preview" "$WORK/font.bin" "$DISC" "$WORK/" > /dev/null
for f in "$WORK"/*.ppm; do
    sips -s format png "$f" --out "$OUT/$(basename "${f%.ppm}").png" > /dev/null
done
ls "$OUT"/*.png
