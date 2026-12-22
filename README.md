
# AmigaEmu

This is an Amiga 500 emulator.

It's main goal is to be a *hobby* project : If you are looking for a precise / complete Amiga emulator, it's not the right place to be !

Also, I plan to write everything from scratch : No use of existing emulator or code. This is to be sure to understand how everything is working. 

What's currently included : 
- Most 68000 insctructions, more or less precise, more or less complete.
- Blitter functions (except filling operation)
- Copper
- Disk support (only ADF files)
- Bitplanes
- CIA8520
- DMA (disk, bitplanes, blitter)
- Hack to display some sprites
- Some debug tools (stop/step, memory display, bitmaps, disk status..)

What's missing
- Some 68000 instructions. Timings
- Complete Sprite display 
- Sound
- Mouse and keyboard
- IPF, DMS, HFE, and other disk formats
- Enhanced debug tools
- ... and lots of other stuff !

# How to build 

*To be completed.*

Use CMake to make it build.
I use Visual Studio 2022 & 2017. Need Qt (in version 5.11 at least, I suppose). 

## Linux (tested on Ubuntu 24.04 / WSL2)

```
sudo apt install build-essential cmake qtbase5-dev
git submodule update --init googletest openal-soft
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j8
./build/Tests/Tests
```

OpenAL is built from the submodule. Without `libpulse-dev` / `libasound2-dev`
installed it only gets the OSS/WaveFile/Null backends (no audible sound).

# How to run

Launch it. Open "Debug" menu, start "run" on the debug window.

Command line options :

| Option | Meaning |
|---|---|
| `--rom <file>` | Kickstart image (default : `Kickstart 1.2.rom` in the current directory) |
| `--df0 <file>` | ADF to insert in df0 |
| `--run` | Start emulation at once, without the debugger |
| `--hide` | No window at all (Qt `offscreen` platform, no display server needed). Implies `--run` |
| `--frames <n>` | Quit after `n` emulated frames |
| `--screenshot <file.png>` | Save frame `n` (needs `--frames`) |
| `--slow-ram <kb>` | Slow RAM at `$C00000` : 0, 256 or 512 KB (default 512, an A500 with the A501 trapdoor expansion). Many demos and games expect it |

Example (unattended run, 6 s of emulated time) :

```
CuteAmiga --hide --rom kick12.rom --df0 disk.adf --frames 300 --screenshot out.png
```

Drag'n'drop files.
Beware, lots of stuff is not working (like the reset). It's actually better to stop and restart the emulator at the moment.

# Screenshots of current version

![Kickstart is finally up !](resource/kickstart.png)
![Workbench just wait for a mouse](resource/workbench.png)
![Red Sector Megademo](resource/rsi_megademo.png)

