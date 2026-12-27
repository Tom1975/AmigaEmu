#!/bin/sh
# Makes the snap (Ubuntu, and other systems with snapd) : menu entry, icon, "amigaemu" command. Needs snapcraft
# package-snap.sh <folder with AmigaEmu and libopenal> <version> <output folder> [<build number>]
# The Snap Store is not involved : to install the file, snap install --dangerous
set -eu
umask 022
bin=$1
root=$(cd "$(dirname "$0")/.." && pwd)
name="AmigaEmu-$(printf %s "$2" | tr -c 'A-Za-z0-9_.-' '_')-linux-x64"

# At most 32 characters, the last one is not a punctuation mark
version=$(sh "$root/.github/package-version.sh" "$2" "${4:-0}" | cut -c 1-32 | sed 's/[^A-Za-z0-9]*$//')

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
gui="$work/snap/gui" lib="$work/files/lib/amigaemu" doc="$work/files/share/doc/amigaemu"
mkdir -p "$gui" "$lib" "$doc"

sed "s/@VERSION@/$version/" "$root/.github/snapcraft.yaml" > "$work/snap/snapcraft.yaml"
install -m 644 "$root/resource/AmigaEmu.svg" "$gui/amigaemu.svg"
# Without "Add to Steam" : a snap can neither run Steam nor write the file it checks in /tmp
sed '/^Actions=/d; /^\[Desktop Action/,$d; s|^Icon=.*|Icon=${SNAP}/meta/gui/amigaemu.svg|' \
   "$root/.github/amigaemu.desktop" > "$gui/amigaemu.desktop"

install -s -m 755 "$bin/AmigaEmu" "$lib/AmigaEmu"
install -s -m 644 "$bin"/libopenal.so.1 "$lib/"
# The configuration goes to the folder of the user (Application.cpp), here the one of the snap
echo "Installed by the package : the configuration is in ~/snap/amigaemu/current/.local/share/AmigaEmu" > "$lib/installed.txt"
install -m 644 "$root/README.md" "$root/LICENSE" "$bin"/licenses/*.txt "$doc/"

mkdir -p "$3"
# snapcraft only writes in its own project folder
(cd "$work" && snapcraft pack --output package.snap) >&2
mv "$work/package.snap" "$3/$name.snap"
echo "$3/$name.snap"
