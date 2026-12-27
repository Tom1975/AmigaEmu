
# AmigaEmu

[![CI](https://github.com/Tom1975/AmigaEmu/actions/workflows/ci.yml/badge.svg?branch=develop)](https://github.com/Tom1975/AmigaEmu/actions/workflows/ci.yml)

This is an Amiga 500 emulator.

It's main goal is to be a *hobby* project : If you are looking for a precise / complete Amiga emulator, it's not the right place to be !

Also, I plan to write everything from scratch : No use of existing emulator or code. This is to be sure to understand how everything is working. 

What's currently included : 
- All 68000 instructions, with their timings, and the address error exception
- Copper
- Blitter : copy, area fill and line modes
- Bitplanes : low and high resolution, HAM, extra half-brite, dual playfield, fine scrolling
- Sprites, with attached sprites, priorities and collisions
- Sound : the 4 voices of Paula, analog filters of the A500, WAV record
- CIA8520 : timers, time of day clock, ports, serial line of the keyboard
- Keyboard, mouse and joysticks (keys of the PC, or a game controller)
- Disk : read and write in df0 and df1 (external drive), ADF files only. The ADF file is not changed by itself : "Disk drive > Df0: > Save disk
  as..." writes the disk to a file
- Noises of the disk drive (motor, head, disk inserted / ejected), from recordings of real drives
- 512 KB of chip RAM, up to 1.5 MB of slow RAM
- Snapshots of the whole machine
- Emulation speed : same as a real Amiga, or from 25 % to the maximum
- Some debug tools (stop/step, breakpoints, memory display, copper, bitplanes, disk status..)

What's missing
- 68000 : bus error, trace
- Drives df2 and df3
- IPF, DMS, HFE, and other disk formats
- Fast RAM
- Serial and parallel ports
- Analog inputs of the controller ports (paddles)
- Enhanced debug tools
- ... and lots of other stuff !

# How to build 

Use CMake (3.16 or later) to make it build. The user interface uses SDL3 and Dear ImGui : both are built from
git submodules, nothing to install.

Every push on `develop` or `master` and every pull request is built and tested by GitHub Actions
(`.github/workflows/ci.yml`) : Windows, Linux, and the tests under AddressSanitizer / UBSan. The packages
can be downloaded from the page of each run. macOS has its own workflow (`macos.yml`), only run on `master`, for the
releases, or by hand (Actions > macOS > Run workflow) : GitHub often has no machine available for it.

A tag pushed on `master` runs the same checks, then publishes a
[release](https://github.com/Tom1975/AmigaEmu/releases) with the Windows (installer, zip) and Linux (`.deb`, `.tar.gz`) packages, and the macOS one if it could be built
(`.github/workflows/release.yml`) :

```
git fetch Origin
git tag v0.1.0 Origin/master
git push Origin v0.1.0
```

## Windows (Visual Studio 2022)

```
git submodule update --init googletest openal-soft SDL imgui
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

## Linux (tested on Ubuntu 24.04 / WSL2)

```
sudo apt install build-essential cmake libx11-dev libxext-dev libxcursor-dev libxfixes-dev \
  libxi-dev libxrandr-dev libxss-dev libxtst-dev
git submodule update --init googletest openal-soft SDL imgui
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j8
ctest --test-dir build --output-on-failure
```

For everything the released package has (sound, Wayland, OpenGL, file dialogs, game controllers), also install :

```
sudo apt install libpulse-dev libasound2-dev libwayland-dev libxkbcommon-dev libdecor-0-dev libegl1-mesa-dev \
  libgl1-mesa-dev libgles2-mesa-dev libdbus-1-dev libudev-dev
```

OpenAL is built from the submodule. Without `libpulse-dev` / `libasound2-dev`
installed it only gets the OSS/WaveFile/Null backends (no audible sound).

SDL3 is built static from its submodule. It needs the headers of X11 and its extensions (the `libx*-dev`
packages above, its configuration fails if one is missing) for a window under X11/WSLg.

## macOS (Xcode command line tools and CMake)

```
git submodule update --init googletest openal-soft SDL imgui
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j8
ctest --test-dir build --output-on-failure
```

# How to run

Packages of the [releases](https://github.com/Tom1975/AmigaEmu/releases). A Kickstart ROM is needed (not provided).

To install it, with a menu entry :

* Windows : `AmigaEmu-<version>-windows-x64-setup.exe`, for the current user (no administrator rights) or for everybody.
  It is not signed : if SmartScreen blocks it, "More info", then "Run anyway".
* Debian 12, Ubuntu 22.04 or later : `sudo apt install ./AmigaEmu-<version>-linux-x64.deb`, then `amigaemu`.

The snap is not published yet : see [below](#snap).

Without installation (`.zip`, `.tar.gz`) : extract, then run `AmigaEmu` from its folder.

* Windows : 64 bits, Windows 10 or later.
* Linux : x86-64, glibc 2.35 or later (Ubuntu 22.04, Debian 12, Fedora 36...).
* macOS : Apple Silicon, macOS 11 or later. The executable is not notarized : if macOS blocks it, run
  `xattr -dr com.apple.quarantine .` in its folder.

Launch it. Open "Debug" menu, start "run" on the CPU window.

The debug windows (CPU, memory, copper, exec, bitplanes, disk drives) are refreshed when the emulation
stops, when they are opened, or with their "Refresh" button. Their layout is kept in `config/imgui.ini`.

## Steam, gamescope (Debian package)

The Debian package can add the emulator to the Steam library, for a PC under the TV with Steam in gamescope :

1. Start AmigaEmu once on the desktop, and choose the Kickstart in "General > Configuration...".
2. With Steam running, add the emulator, or each game with its own disk :

```
amigaemu-steam
amigaemu-steam "/games/Turrican.adf" "Turrican"
```

"Add to Steam" in the menu of the AmigaEmu icon does the same as the first one. To remove a game : from its page in
Steam. No Steam file is modified by hand, Steam is asked to add it as on SteamOS.

Games started this way use `--fullscreen` : only the screen of the Amiga, without menus, whatever
the way they were added to Steam (`--window` prevents it). The picture is 4:3, as on a monitor : black on the sides of a
wide screen. Alt+Enter goes back to the window.

## Snap

Each run of the CI also makes a snap (`AmigaEmu-linux-x64-snap`). It is neither on the Snap Store nor in the releases yet.
On a PC with Ubuntu, the Debian package is simpler : a snap is isolated from the system, so some accesses have to be
allowed by hand.

```
sudo snap install --dangerous ./AmigaEmu-<version>-linux-x64.snap
sudo snap connect amigaemu:joystick           # Game controllers
sudo snap connect amigaemu:removable-media    # Disks and Kickstart on a USB drive or a SD card (/media, /run/media, /mnt)
```

* `--dangerous` : the file is not signed by the Snap Store. The emulator is isolated all the same.
* Start the emulator again after `snap connect`.
* The files of your folder can be opened, except the hidden ones (name starting with a dot).
* The configuration is in `~/snap/amigaemu/current/.local/share/AmigaEmu`, not shared with the Debian package.
* Steam : no `amigaemu-steam` command, a snap cannot reach Steam. Use "Add a Non-Steam Game" in Steam, and choose AmigaEmu.

To make it, from a build or an extracted `.tar.gz` : `sh .github/package-snap.sh <folder> <version> <output folder>`, with
[snapcraft](https://snapcraft.io/snapcraft) installed.

## SteamOS, handheld consoles

SteamOS cannot install the Debian package : use the `.tar.gz`. In desktop mode, extract it in your folder, put the
Kickstart next to `AmigaEmu` as `Kickstart 1.2.rom` (or choose it later with the controller), then in Steam
"Add a Non-Steam Game" and browse to `AmigaEmu`. It starts in fullscreen.

## Game controller

Everything can be done with an Xbox controller, or any other one : the names are the ones of the buttons at the same place.
It works without configuration, in fullscreen and in the window. When several are connected, the last one used counts.

| Button | On the Amiga |
|---|---|
| D-pad, left stick | Joystick in port 2 |
| A, B | Fire, fire 2 |
| X | Space |
| Y | Joystick up (jump) |
| Right stick | Mouse in port 1 |
| RT, LT | Left and right mouse buttons |
| LB, RB | Esc, Return |
| ☰ (Menu) | Menu. The Amiga is stopped meanwhile |
| ⧉ (View) | Amiga keyboard on the screen |

* **Menu** (also with the Pause key in fullscreen) : disks, snapshot, speed, configuration, reset, quit. A selects, B goes
  back, LB and RB change the tab of the configuration.
* **Amiga keyboard** : A presses the key as long as it is held, B closes the keyboard. Shift, Ctrl, Alt and Amiga stay down
  until the next key. Shortcuts : X = Backspace, Y = Space, ☰ = Return, LT = Shift, LB and RB = cursor left and right.
  Right stick click moves it to the top or the bottom. It also works with a touch screen or the mouse.
* Each button can be given another key, joystick direction or mouse button in
  "Configuration > Game controller", with the speed of the mouse.

## Configuration

"General > Configuration..." : saved in `config/config.ini` (in the current directory).

When the emulator is installed, all the files of `config/` are in `%APPDATA%\AmigaEmu` (Windows) or
`~/.local/share/AmigaEmu` (Linux) instead. They are kept when it is uninstalled.

* **Machine** : model (Amiga 500, OCS, PAL : the only one emulated for now), Kickstart ROM (its version and
  checksum are shown ; 256 or 512 KB, not the encrypted Amiga Forever images), slow RAM at `$C00000` (none,
  512 KB, 1 MB or 1.5 MB). Chip RAM is 512 KB. Changing the machine switches the Amiga off and on.
* **Disk drives** : df1, an external drive (not connected by default : it takes some memory, and a few old games do not
  like it). Changing it switches the Amiga off and on.
* **Controller ports** : port 1 and port 2 take the mouse, nothing, or a joystick driven by the keyboard
  (key sets A and B) or by the game controller (see above).
  Default : mouse in port 1, joystick with keys A (cursor keys, Right Ctrl = fire, Right Alt = fire 2) in port 2.
  Key set B : numeric keypad 8 / 2 / 4 / 6, 0 = fire, `.` = fire 2. Every key can be changed ; while a port
  uses a set, its keys no longer reach the Amiga keyboard.

* **Sound** : volume of the disk drive noises (default 50 %, 0 = off). They are not in the WAV records.

`--rom` and `--slow-ram` change the machine for this run only. With `--hide`, the configuration is not used
(unattended runs give the same result everywhere).

## Snapshots

"General > Snapshot", or Shift+F12 (save) and F12 (load) for the quick one, `config/quick.uss`. The whole machine is
saved, with the disk and what was written on it : it then goes on exactly as it would have. The same Kickstart must be
running to load it.

The files use the container of the UAE state files (`.uss`), with an additional part for the exact state of the chips.
There is no exchange with other emulators yet : their snapshots have no such part and are refused, and these ones only
have the CPU and the memory in the standard parts, not the chips.

Command line options :

| Option | Meaning |
|---|---|
| `--rom <file>` | Kickstart image (default : the configuration, `Kickstart 1.2.rom` in the current directory) |
| `--df0 <file>` | ADF to insert in df0 |
| `--df1 <file>` | ADF to insert in df1, connected for this run |
| `--run` | Start emulation at once, without the debugger |
| `--fullscreen` | Only the screen of the Amiga, for Steam or a game controller (see above). Implies `--run`. Default when started by Steam or in gamescope |
| `--window` | In a window, even when started by Steam |
| `--hide` | No window at all (no display server needed). Implies `--run` |
| `--frames <n>` | Quit after `n` emulated frames |
| `--screenshot <file.png>` | Save frame `n` (needs `--frames`), 738 x 570 : what a monitor shows |
| `--speed <percent>` | Emulation speed, 25 to 1000 % of a real Amiga, or `max` (no sound). Default : last one used, 100 with `--hide` |
| `--wav <file>` | Record the sound (44.1 kHz, 16 bits, stereo). One emulated second is one second in the file, at any speed |
| `--slow-ram <kb>` | Slow RAM at `$C00000` : 0, 256, 512, 1024 or 1536 KB (default : the configuration, 512 = an A500 with the A501 trapdoor expansion). Many demos and games expect it |
| `--keys <script>` | Press keys at given frames, e.g. `200:F1,400:ESC,500:LSHIFT+A`. Joystick : `J2LEFT+J2FIRE` (port, then UP, DOWN, LEFT, RIGHT, FIRE, FIRE2) |
| `--shots <n,...>` | Also save frames `n,...` as `<screenshot>_<n>.png` |
| `--snapshot <file>` | Load a snapshot at start |
| `--save-snapshot <file>` | Save a snapshot when the frame limit is reached |
| `--save-df0 <file>`, `--save-df1 <file>` | Save the disk of df0 or df1 (ADF), with what was written on it, when the frame limit is reached |
| `--dump` | Print the CPU state at the frame limit |

Example (unattended run, 6 s of emulated time) :

```
AmigaEmu --hide --rom kick12.rom --df0 disk.adf --frames 300 --screenshot out.png
```

Drag'n'drop a disk image on the window to insert it in df0.

On Linux and in fullscreen, files are chosen in a window of the emulator itself : it needs nothing from the system, and
works with a game controller. It opens in the folder of the last disk used.

The speed is set in the "Speed" menu, and the status bar shows the speed really reached. The pitch of the
sound follows the speed, like a tape.

# Credits

The noises of the disk drive are made (`tools/make_drive_samples.py`) from recordings in the public domain (CC0) :

- [Amiga 600 floppy drive sounds](https://opengameart.org/content/amiga-600-floppy-drive-sounds), by asie
- [Floppy disk (3.5"), reading](https://bigsoundbank.com/s1396.html), by Joseph Sardin - BigSoundBank.com

# Screenshots of current version

![Kickstart is finally up !](resource/kickstart.png)
![Workbench just wait for a mouse](resource/workbench.png)
![Red Sector Megademo](resource/rsi_megademo.png)

