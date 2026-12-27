set -x
sudo apt-get update -q >/dev/null; sudo apt-get install -y -q python3-evdev imagemagick pulseaudio pulseaudio-utils | tail -3
export XDG_RUNTIME_DIR=/run/user/$(id -u); pulseaudio --start --exit-idle-time=-1; pactl load-module module-null-sink; ls -l $XDG_RUNTIME_DIR/pulse
sudo modprobe uinput; ls -l /dev/uinput; sudo modprobe joydev
sudo snap install --dangerous dist/*.snap
snap connections amigaemu; snap version
cat /var/lib/snapd/desktop/applications/amigaemu_*.desktop
cat > /tmp/pad.py <<'P'
import time
import sys
sys.path.append("/usr/lib/python3/dist-packages")
from evdev import UInput, ecodes as e, AbsInfo
cap={e.EV_KEY:[e.BTN_A,e.BTN_B,e.BTN_X,e.BTN_Y,e.BTN_TL,e.BTN_TR,e.BTN_SELECT,e.BTN_START,e.BTN_MODE,e.BTN_THUMBL,e.BTN_THUMBR],
 e.EV_ABS:[(a,AbsInfo(0,-32768,32767,16,128,0)) for a in (e.ABS_X,e.ABS_Y,e.ABS_RX,e.ABS_RY)]+[(a,AbsInfo(0,0,255,0,0,0)) for a in (e.ABS_Z,e.ABS_RZ)]+[(a,AbsInfo(0,-1,1,0,0,0)) for a in (e.ABS_HAT0X,e.ABS_HAT0Y)]}
u=UInput(cap,name="Microsoft X-Box 360 pad",vendor=0x45e,product=0x28e,version=0x114,bustype=3)
print(u.device.path,flush=True); time.sleep(600)
P
sudo /usr/bin/python3 /tmp/pad.py > /tmp/pad.txt & sleep 4; cat /tmp/pad.txt; sudo chmod a+rw $(cat /tmp/pad.txt); ls -l /dev/input
udevadm info "$(cat /tmp/pad.txt)" | grep -i joystick
sudo mkdir -p /mnt/usb; echo x | sudo tee /mnt/usb/game.adf
W=$HOME/check; mkdir -p $W; python3 - $W/test.rom <<'P'
import struct,sys
open(sys.argv[1],'wb').write((struct.pack(">IIHIH",0x40000,0xFC0008,0x33FC,0,0)[:8]+struct.pack(">HHIH",0x33FC,0xF0,0xDFF180,0x60FE)).ljust(262144,b"\0"))
P
export DISPLAY=:99; Xvfb :99 -ac -screen 0 1280x800x24 2>/dev/null & sleep 2
try() {
  echo "=== $1"
  /snap/bin/amigaemu --rom $W/test.rom $2 > $W/log.txt 2>&1 & sleep 12
  P=$(pgrep -x AmigaEmu); echo pid $P; sudo ls -l /proc/$P/fd | grep -E "input|snd|inotify"
  sudo grep -oE "/[^ ]*(gnome-platform|gpu-2404)[^ ]*(libX11|libGL|libEGL|libpulse|_dri|libgallium)[^ ]*" /proc/$P/maps | sort -u
  import -window root -resize 50% -colors 32 $W/$1.png; echo "PNG $1 $(base64 -w0 $W/$1.png)"; pactl list short sink-inputs; [ -z "$HOTPLUG" ] || { sudo pkill -f pad.py; sleep 2; sudo ls -l /proc/$P/fd | grep input/; sudo /usr/bin/python3 /tmp/pad.py > /tmp/pad2.txt & sleep 5; sudo chmod a+rw $(cat /tmp/pad2.txt); sleep 4; echo "after replug :"; sudo ls -l /proc/$P/fd | grep input/; }; cat $W/log.txt; kill $P; sleep 2
  snap run --shell amigaemu -c 'echo HOME=$HOME REAL=$SNAP_REAL_HOME; ls /mnt/usb; ls /dev/input'
}
try before; sudo snap connect amigaemu:joystick; sudo snap connect amigaemu:removable-media; HOTPLUG=1 try after; SteamGameId=1 try steam
ls -la ~/snap/amigaemu/current/.local/share/AmigaEmu
sudo dmesg | grep -i 'DENIED.*amigaemu' | tail -30
exit 0
