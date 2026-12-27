#!/bin/sh
# Makes the Debian package (Debian, Ubuntu, Mint...) : menu entry, icon, "amigaemu" and "amigaemu-steam" commands
# package-deb.sh <folder with AmigaEmu and libopenal> <version> <output folder> [<build number>]
set -eu
umask 022
bin=$1 out=$3
root=$(cd "$(dirname "$0")/.." && pwd)
name="AmigaEmu-$(printf %s "$2" | tr -c 'A-Za-z0-9_.-' '_')-linux-x64"

# v1.2.0 -> 1.2.0, v1.2.0-rc1 -> 1.2.0~rc1 (older than 1.2.0).
# Not a release (branch) : last release + build number, 1.2.0+34.develop. Each build is newer than the previous one,
# or the installer of Ubuntu refuses it as already installed, and older than the next release
version=$(printf %s "$2" | sed 's/^v//; s/-/~/g; s/[^A-Za-z0-9.+~]/./g')
if ! printf %s "$2" | grep -Eq '^v?[0-9]+\.[0-9]'; then
   last=$(git -C "$root" tag -l | sed -nE 's/^v?([0-9]+(\.[0-9]+)+)$/\1/p' | sort -V | tail -n 1)
   version="${last:-0}+${4:-0}.$version"
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
pkg="$work/pkg" lib="$work/pkg/usr/lib/amigaemu" doc="$work/pkg/usr/share/doc/amigaemu"
mkdir -p "$pkg/DEBIAN" "$pkg/usr/bin" "$lib" "$doc" "$work/debian"

install -s -m 755 "$bin/AmigaEmu" "$lib/AmigaEmu"
install -s -m 644 "$bin"/libopenal.so.1 "$lib/"
# The configuration goes to the folder of the user (Application.cpp)
echo "Installed by the package : the configuration is in ~/.local/share/AmigaEmu" > "$lib/installed.txt"
ln -s ../lib/amigaemu/AmigaEmu "$pkg/usr/bin/amigaemu"
install -m 755 "$root/.github/amigaemu-steam.sh" "$pkg/usr/bin/amigaemu-steam"
install -D -m 644 "$root/.github/amigaemu.desktop" "$pkg/usr/share/applications/amigaemu.desktop"
install -D -m 644 "$root/resource/AmigaEmu.svg" "$pkg/usr/share/icons/hicolor/scalable/apps/amigaemu.svg"

install -m 644 "$root/README.md" "$doc/"
{
   printf 'AmigaEmu (https://github.com/Tom1975/AmigaEmu)\n\n'; cat "$root/LICENSE"
   for part in openal-soft/COPYING SDL/LICENSE.txt imgui/LICENSE.txt; do
      printf '\n\n---- %s ----\n\n' "${part%%/*}"; cat "$root/$part"
   done
} > "$doc/copyright"

# Linked libraries : found by dpkg-shlibdeps, with the version of the glibc really needed
printf 'Source: amigaemu\n\nPackage: amigaemu\nArchitecture: amd64\n' > "$work/debian/control"
depends=$(cd "$work" && dpkg-shlibdeps -O -l"$lib" -e"$lib/AmigaEmu" -e"$lib/libopenal.so.1" | sed -n 's/^shlibs:Depends=//p')
[ -n "$depends" ]

# Libraries loaded at run time by SDL and OpenAL : not seen by dpkg-shlibdeps
cat > "$pkg/DEBIAN/control" <<EOF
Package: amigaemu
Version: $version
Architecture: amd64
Maintainer: Tom1975 <Tom1975@users.noreply.github.com>
Section: otherosfs
Priority: optional
Homepage: https://github.com/Tom1975/AmigaEmu
Installed-Size: $(du -sk "$pkg/usr" | cut -f1)
Depends: $depends, libx11-6, libxext6
Recommends: libpulse0, libasound2t64 | libasound2, libgl1, libegl1, libgles2, libxcursor1, libxfixes3, libxi6, libxrandr2, libxss1, libxkbcommon0, libwayland-client0, libwayland-cursor0, libwayland-egl1, libdecor-0-0, libdbus-1-3, libudev1, procps
Suggests: steam-installer | steam-launcher, gamescope, libnotify-bin
Description: Amiga 500 emulator
 Emulates an Amiga 500 (68000, OCS chips, PAL) with sound, disk images (ADF),
 snapshots and debug tools.
 .
 A Kickstart ROM is needed, it is not provided.
EOF

mkdir -p "$out"
dpkg-deb --root-owner-group -Zxz --build "$pkg" "$out/$name.deb" >&2
echo "$out/$name.deb"
