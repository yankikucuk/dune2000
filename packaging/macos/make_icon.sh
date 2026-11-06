#!/bin/sh
# Rebuilds packaging/macos/Dune2000.icns from the game's title picture.
# Usage: packaging/macos/make_icon.sh <Data directory>
# Needs the Xcode command line tools (swift, sips, iconutil).
set -eu
data_dir=${1:?usage: make_icon.sh <Data directory>}
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
swift "$here/make_icon.swift" "$data_dir/UI_GFX/Title.tga" "$work/icon_1024.png"
iconset="$work/Dune2000.iconset"
mkdir "$iconset"
for size in 16 32 128 256 512; do
    sips -z "$size" "$size" "$work/icon_1024.png" --out "$iconset/icon_${size}x${size}.png" >/dev/null
    double=$((size * 2))
    sips -z "$double" "$double" "$work/icon_1024.png" --out "$iconset/icon_${size}x${size}@2x.png" >/dev/null
done
iconutil -c icns "$iconset" -o "$here/Dune2000.icns"
echo "wrote $here/Dune2000.icns"
