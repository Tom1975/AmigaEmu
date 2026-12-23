
# AmigaEmu

This is an Amiga 500 emulator.

It's main goal is to be a *hobby* project : If you are looking for a precise / complete Amiga emulator, it's not the right place to be !

Also, I plan to write everything from scratch : No use of existing emulator or code. This is to be sure to understand how everything is working. 

What's currently included : 
- All 68000 instructions, with their timings
- Sound : the 4 voices of Paula, analog filters of the A500, WAV record
- Emulation speed : same as a real Amiga, or from 25 % to the maximum
- Blitter functions (except filling operation)
- Copper
- Disk support (only ADF files)
- Bitplanes
- CIA8520
- DMA (disk, bitplanes, blitter)
- Hack to display some sprites
- Some debug tools (stop/step, memory display, bitmaps, disk status..)

What's missing
- 68000 : address error, bus error, trace
- Complete Sprite display 
- Mouse and keyboard
- IPF, DMS, HFE, and other disk formats
- Enhanced debug tools
- ... and lots of other stuff !

# How to build 

*To be completed.*

Use CMake to make it build.
I use Visual Studio 2022 & 2017. The user interface uses SDL3 and Dear ImGui : both are built from
git submodules, nothing to install.

## Linux (tested on Ubuntu 24.04 / WSL2)

```
sudo apt install build-essential cmake libx11-dev libxext-dev
git submodule update --init googletest openal-soft SDL imgui
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j8
./build/Tests/Tests
```

OpenAL is built from the submodule. Without `libpulse-dev` / `libasound2-dev`
installed it only gets the OSS/WaveFile/Null backends (no audible sound).

SDL3 is built static from its submodule. It needs the X11 headers (`libx11-dev`, `libxext-dev`)
for a window under X11/WSLg ; add `libwayland-dev libxkbcommon-dev` for native Wayland.

# How to run

Launch it. Open "Debug" menu, start "run" on the CPU window.

The debug windows (CPU, memory, copper, exec, bitplanes, disk drives) are refreshed when the emulation
stops, when they are opened, or with their "Refresh" button. Their layout is kept in `config/imgui.ini`.

Command line options :

| Option | Meaning |
|---|---|
| `--rom <file>` | Kickstart image (default : `Kickstart 1.2.rom` in the current directory) |
| `--df0 <file>` | ADF to insert in df0 |
| `--run` | Start emulation at once, without the debugger |
| `--hide` | No window at all (no display server needed). Implies `--run` |
| `--frames <n>` | Quit after `n` emulated frames |
| `--screenshot <file.png>` | Save frame `n` (needs `--frames`) |
| `--speed <percent>` | Emulation speed, 25 to 1000 % of a real Amiga, or `max` (no sound). Default : last one used, 100 with `--hide` |
| `--wav <file>` | Record the sound (44.1 kHz, 16 bits, stereo). One emulated second is one second in the file, at any speed |
| `--slow-ram <kb>` | Slow RAM at `$C00000` : 0, 256 or 512 KB (default 512, an A500 with the A501 trapdoor expansion). Many demos and games expect it |

Example (unattended run, 6 s of emulated time) :

```
CuteAmiga --hide --rom kick12.rom --df0 disk.adf --frames 300 --screenshot out.png
```

Drag'n'drop a disk image on the window to insert it in df0.

The speed is set in the "Speed" menu, and the status bar shows the speed really reached. The pitch of the
sound follows the speed, like a tape.

# Screenshots of current version

![Kickstart is finally up !](resource/kickstart.png)
![Workbench just wait for a mouse](resource/workbench.png)
![Red Sector Megademo](resource/rsi_megademo.png)

