#!/bin/sh
# Prints the version of the Linux packages (.deb, .snap), in the format of Debian
# package-version.sh <version> [<build number>]
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)

# v1.2.0 -> 1.2.0, v1.2.0-rc1 -> 1.2.0~rc1 (older than 1.2.0).
# Not a release (branch) : last release + build number, 1.2.0+34.develop. Each build is newer than the previous one,
# or the installer of Ubuntu refuses it as already installed, and older than the next release
version=$(printf %s "$1" | sed 's/^v//; s/-/~/g; s/[^A-Za-z0-9.+~]/./g')
if ! printf %s "$1" | grep -Eq '^v?[0-9]+\.[0-9]'; then
   last=$(git -C "$root" tag -l | sed -nE 's/^v?([0-9]+(\.[0-9]+)+)$/\1/p' | sort -V | tail -n 1)
   version="${last:-0}+${2:-0}.$version"
fi
echo "$version"
