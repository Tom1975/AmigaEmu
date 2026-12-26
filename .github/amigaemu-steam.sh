#!/bin/sh
# Adds AmigaEmu, or one disk image, to the Steam library as a non-Steam game (installed as "amigaemu-steam")
set -eu

usage() {
   cat <<'EOF'
Usage: amigaemu-steam [<disk.adf> [<name>]]

Adds AmigaEmu to the library of Steam, which must be running (desktop or gamescope).
  <disk.adf>  Started with this disk in df0. Without it : starts on the Kickstart.
  <name>      Name in the library (default : the one of the file)
EOF
}

# Started from the menu of the desktop : no terminal to write to
say() {
   echo "amigaemu-steam: $1" >&2
   if [ ! -t 2 ] && command -v notify-send > /dev/null; then notify-send -i amigaemu AmigaEmu "$1" || true; fi
}
fail() { say "$1"; exit 1; }

case ${1-} in -h|--help) usage; exit 0 ;; -*) usage >&2; exit 1 ;; esac
[ $# -le 2 ] || { usage >&2; exit 1; }
[ "$(id -u)" != 0 ] || fail "To be run by the user of Steam, not by root"

data=${XDG_DATA_HOME:-$HOME/.local/share}
name="AmigaEmu" id="amigaemu-steam" arguments="--fullscreen"
if [ $# -ge 1 ]; then
   disk=$(realpath -e -- "$1" 2> /dev/null) || fail "File not found : $1"
   [ -f "$disk" ] || fail "Not a file : $1"
   # Characters with a meaning in the Exec line of a .desktop file
   case $disk in *[\"\`\$\\%]*|*'
'*) fail "Rename the file or its folder, without \" \` \$ \\ % : $disk" ;; esac
   name=$(basename -- "$disk")
   name=${2:-${name%.[aA][dD][fF]}}
   id="amigaemu-steam-$(printf %s "$disk" | cksum | cut -d ' ' -f 1)"
   arguments="--fullscreen --df0 \"$disk\""
fi
case $name in *\\*|*'
'*) fail "Invalid name : $name" ;; esac

command -v steam > /dev/null || fail "Steam is not installed"
pgrep -u "$(id -u)" -x steam > /dev/null || fail "Start Steam first"
[ -f "$data/AmigaEmu/config.ini" ] ||
   say "Start AmigaEmu once on the desktop to choose the Kickstart ROM (General > Configuration...)"

# Steam takes the name, the icon and the command from this file. It is kept : Steam may start the game through it.
# Not shown in the menu of the desktop
launcher="$data/applications/$id.desktop"
mkdir -p "$data/applications"
cat > "$launcher" <<EOF
[Desktop Entry]
Type=Application
Name=$name
Comment=Amiga 500 emulator
Exec=/usr/bin/amigaemu $arguments
Icon=amigaemu
Terminal=false
NoDisplay=true
Categories=Game;Emulator;
EOF

# Same way as steamos-add-to-steam on SteamOS : Steam only accepts the address if this file has just been made
url=$(printf %s "$launcher" | od -An -v -tu1 | LC_ALL=C awk '{ for (i = 1; i <= NF; i++) {
   c = sprintf("%c", $i + 0); printf("%s", ($i < 128 && c ~ /[A-Za-z0-9._~-]/) ? c : sprintf("%%%02X", $i)) } }')
touch /tmp/addnonsteamgamefile
steam "steam://addnonsteamgame/$url" > /dev/null 2>&1 || fail "Steam refused the request"
say "\"$name\" sent to the Steam library"
