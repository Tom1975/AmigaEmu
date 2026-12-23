#!/bin/sh
# Makes the Linux or macOS archive : executable, OpenAL, licenses
# package-unix.sh <folder with AmigaEmu and libopenal> <version> <platform> <output folder>
set -eu
bin=$1 version=$(printf %s "$2" | tr -c 'A-Za-z0-9_.-' '_') platform=$3 out=$4
root=$(cd "$(dirname "$0")/.." && pwd)

name="AmigaEmu-$version-$platform"
stage="$out/$name"
mkdir -p "$stage/licenses"
cp "$bin/AmigaEmu" "$bin"/libopenal.* "$root/README.md" "$root/LICENSE" "$stage"
cp "$root/openal-soft/COPYING" "$stage/licenses/openal-soft.txt"
cp "$root/SDL/LICENSE.txt" "$stage/licenses/SDL.txt"
cp "$root/imgui/LICENSE.txt" "$stage/licenses/imgui.txt"

tar -C "$out" -czf "$out/$name.tar.gz" "$name"
echo "$out/$name.tar.gz"
