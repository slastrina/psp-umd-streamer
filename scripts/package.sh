#!/bin/bash
# Build everything and pack the release zips:
#   build/umdusb-<version>-eboot.zip   run from the Memory Stick (no flash changes)
#   build/umdusb-<version>-flash0.zip  boot straight in (flash0 plugin)
set -euo pipefail
VERSION="${1:?usage: package.sh <version>}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
STAGE="build/release"
EB="$STAGE/umdusb-$VERSION-eboot"
FL="$STAGE/umdusb-$VERSION-flash0"
rm -rf "$STAGE" build/umdusb-"$VERSION"-*.zip
mkdir -p "$EB/PSP/GAME/UMDUSB" "$FL/flash0/kd" "$FL/headless"

# Headless module first (the normal build below overwrites umdusb.prx).
make clean >/dev/null
make VERSION="$VERSION" HEADLESS=1 >/dev/null
cp umdusb/umdusb.prx "$FL/headless/umdusb.prx"

make clean >/dev/null
make VERSION="$VERSION" >/dev/null
cp dist/PSP/GAME/UMDUSB/EBOOT.PBP dist/PSP/GAME/UMDUSB/umdusb.prx "$EB/PSP/GAME/UMDUSB/"
cp umdusb/umdusb.prx "$FL/flash0/kd/umdusb.prx"
printf 'vsh, flash0:/kd/umdusb.prx, on\r\n' > "$FL/flash0/PLUGINS.TXT"

sed "s/@VERSION@/$VERSION/" docs/release-eboot.txt  > "$EB/README.txt"
sed "s/@VERSION@/$VERSION/" docs/release-flash0.txt > "$FL/INSTALL.txt"
cp LICENSE "$EB/LICENSE.txt"
cp LICENSE "$FL/LICENSE.txt"

(cd "$STAGE" && zip -qr "../umdusb-$VERSION-eboot.zip"  "umdusb-$VERSION-eboot" \
             && zip -qr "../umdusb-$VERSION-flash0.zip" "umdusb-$VERSION-flash0")
ls build/umdusb-"$VERSION"-*.zip
