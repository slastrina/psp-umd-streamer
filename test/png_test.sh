#!/bin/bash
# png_mini vs macOS's decoder (sips) and generated images. Uses the real
# ICON0/PIC1 from a disc folder if given, otherwise only generated images.
#   test/png_test.sh [disc_dir]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
cc -std=c99 -Wall -Wextra -O2 -o "$WORK/host_png" "$HERE/host_png.c" "$HERE/../umdusb/png_mini.c" -lz
PNGS=()
if [ -n "${1:-}" ]; then
    for f in ICON0.PNG PIC1.PNG; do [ -f "$1/PSP_GAME/$f" ] && PNGS+=("$1/PSP_GAME/$f"); done
fi
python3 -I "$HERE/png_check.py" "$WORK/host_png" "$WORK" "${PNGS[@]+"${PNGS[@]}"}"
