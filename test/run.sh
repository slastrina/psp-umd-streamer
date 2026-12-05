#!/bin/bash
# Host test: build the virtual FAT volume from an ISO, fsck it, mount it, and
# check every file matches the disc byte for byte.
#
#   test/run.sh [disc.iso]     (no argument: generates a fake UMD)
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="${TMPDIR:-/tmp}/umdusb-test.$$"
mkdir -p "$WORK"
cleanup() {
    [ -n "${DEV:-}" ] && hdiutil detach -quiet "$DEV" 2>/dev/null || true
    rm -rf "$WORK"
}
trap cleanup EXIT

SEVENZ="$(command -v 7z || command -v 7zz || true)"
[ -n "$SEVENZ" ] || { echo "need 7z or 7zz (brew install sevenzip)"; exit 1; }

cc -std=c99 -Wall -Wextra -O2 -o "$WORK/host_vfat" "$HERE/host_vfat.c" "$HERE/../umdusb/vfat_core.c"

ISO="${1:-}"
if [ -z "$ISO" ]; then
    python3 -I "$HERE/make_fake_umd.py" "$WORK/disc"
    hdiutil makehybrid -quiet -iso -default-volume-name "PSP GAME" -o "$WORK/disc.iso" "$WORK/disc"
    ISO="$WORK/disc.iso"
fi

"$WORK/host_vfat" "$ISO" "$WORK/vol.img" > "$WORK/metadata.json"
python3 -I -m json.tool "$WORK/metadata.json" > /dev/null && echo "metadata.json: valid JSON"

echo "--- fsck_msdos"
fsck_msdos -n "$WORK/vol.img"

echo "--- mount"
DEV=$(hdiutil attach -readonly -noverify -imagekey diskimage-class=CRawDiskImage "$WORK/vol.img" | awk '/\/Volumes\//{print $1; exit}')
MNT=$(hdiutil info | awk -v d="$DEV" '$1==d && /\/Volumes\// {sub(/^.*\t/,""); print; exit}')
echo "mounted $DEV at $MNT"
ls -la "$MNT" "$MNT/EXTRAS"

echo "--- compare"
fail=0
cmp "$ISO" "$MNT/UMD9660.ISO" && echo "OK  UMD9660.ISO" || fail=1
cmp "$WORK/metadata.json" "$MNT/EXTRAS/metadata.json" && echo "OK  EXTRAS/metadata.json" || fail=1
for f in "$MNT"/EXTRAS/*; do
    name=$(basename "$f")
    [ "$name" = metadata.json ] && continue
    "$SEVENZ" e -so "$ISO" "PSP_GAME/$name" 2>/dev/null > "$WORK/ref" || "$SEVENZ" e -so "$ISO" "UMD_VIDEO/$name" > "$WORK/ref" 2>/dev/null
    cmp "$WORK/ref" "$f" && echo "OK  EXTRAS/$name" || fail=1
done

echo "--- volume icon"
if [ -f "$MNT/EXTRAS/ICON0.PNG" ]; then
    tail -c +17 "$MNT/.VolumeIcon.icns" | cmp - "$MNT/EXTRAS/ICON0.PNG" && echo "OK  .VolumeIcon.icns wraps ICON0.PNG" || fail=1
    tail -c +23 "$MNT/GAME.ICO" | cmp - "$MNT/EXTRAS/ICON0.PNG" && echo "OK  GAME.ICO wraps ICON0.PNG" || fail=1
    GetFileInfo -a "$MNT" | grep -q C && echo "OK  root has custom-icon flag" || { echo "FAIL custom-icon flag"; fail=1; }
    for h in GAME.ICO AUTORUN.INF; do
        ls -lO "$MNT/$h" | grep -q hidden && echo "OK  $h hidden" || { echo "FAIL $h not hidden"; fail=1; }
    done
    echo "autorun.inf:"; iconv -f UTF-16 -t UTF-8 "$MNT/AUTORUN.INF"
fi

echo "--- metadata.json"
cat "$MNT/EXTRAS/metadata.json"
[ $fail = 0 ] && echo "ALL PASSED" || { echo "FAILURES"; exit 1; }
