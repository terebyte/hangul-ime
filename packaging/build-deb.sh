#!/bin/sh
# Build the .deb on the device (aarch64). Usage: packaging/build-deb.sh
set -eu
cd "$(dirname "$0")/.."
VERSION=$(cat VERSION)
OUT=build/hangul-ime_${VERSION}_arm64.deb
STAGE=build/stage

rm -rf build
make all
mkdir -p "$STAGE/DEBIAN"
sed "s/@VERSION@/$VERSION/" packaging/control > "$STAGE/DEBIAN/control"
install -D -m 0644 build/libhangul-ime.so "$STAGE/usr/lib/hangul-ime/libhangul-ime.so"
install -D -m 0755 app/app.py "$STAGE/usr/share/APPLaunch/apps/hangul-ime/app.py"
install -D -m 0644 packaging/hangul-ime.desktop "$STAGE/usr/share/APPLaunch/applications/hangul-ime.desktop"
install -D -m 0644 packaging/icon_100.png "$STAGE/usr/share/APPLaunch/share/images/hangul-ime.png"
install -D -m 0644 LICENSE "$STAGE/usr/share/doc/hangul-ime/copyright"
dpkg-deb --root-owner-group --build "$STAGE" "$OUT"
rm -rf "$STAGE"
echo "$OUT"
