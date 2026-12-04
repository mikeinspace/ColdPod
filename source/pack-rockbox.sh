#!/bin/sh
set -eu
if [ "$#" -ne 3 ]; then
    echo 'Usage: pack-rockbox.sh ROCKBOX_TREE IPOD_BUILD_DIR OUTPUT_DIR' >&2
    exit 2
fi
rockbox=$(CDPATH= cd -- "$1" && pwd)
build=$(CDPATH= cd -- "$2" && pwd)
out=$(CDPATH= cd -- "$3" && pwd)
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
mkdir -p "$temp/full" "$temp/update/.rockbox/rocks/apps" "$temp/update/.rockbox/fonts"
unzip -q "$build/rockbox.zip" -d "$temp/full"
apps="$temp/full/.rockbox/rocks/apps"
mv "$apps/ipod_signer.rock" "$apps/Bitcoin Signer.rock"
cp "$apps/Bitcoin Signer.rock" "$temp/update/.rockbox/rocks/apps/"
fonts="$temp/full/.rockbox/fonts"
for name in 18-Adobe-Helvetica-Bold 27-Adobe-Helvetica-Bold; do
    "$rockbox/tools/convbdf" -f -o "$fonts/$name.fnt" "$rockbox/fonts/$name.bdf"
done
for name in 15-Adobe-Helvetica 18-Adobe-Helvetica-Bold 27-Adobe-Helvetica-Bold; do
    cp "$fonts/$name.fnt" "$temp/update/.rockbox/fonts/"
done
(cd "$temp/full" && zip -qr "$temp/iPod-Video-Rockbox.zip" .rockbox)
(cd "$temp/update" && zip -qr "$temp/Bitcoin-Signer-Update.zip" .rockbox)
mv "$temp/iPod-Video-Rockbox.zip" "$temp/Bitcoin-Signer-Update.zip" "$out/"
