# OpenRCT2 for the PlayStation Vita

Port of [OpenRCT2](https://openrct2.io) v0.5.8. The original RollerCoaster Tycoon 2
files are required and are not included.

## Installation

1. Install `OpenRCT2.vpk` with VitaShell. "Unsafe homebrew" has to be allowed in HENkaku's settings.
2. Copy the folders `Data`, `ObjData`, `Scenarios` and `Tracks` of RollerCoaster Tycoon 2
   to `ux0:data/OpenRCT2/RCT2/`.
3. Optional: the files of RollerCoaster Tycoon 1 to `ux0:data/OpenRCT2/RCT1/`.

Loading a park for the first time can take more than a minute, because the game collects the objects
of the park in `objdata.cache`. To avoid that, make this file on a PC with
`python vita/pack_objdata.py ObjData` and copy it to `ux0:data/OpenRCT2/`.

Configuration, saved games and logs are in `ux0:data/OpenRCT2/`.

## Controls

| Control | Function |
| --- | --- |
| Left stick | move the cursor |
| Right stick | scroll the map |
| Cross | left mouse button |
| Circle | right mouse button; hold and move to drag the map |
| Square | rotate the object to be built |
| Triangle | close the top window |
| D-pad up / down | mouse wheel: scroll lists, zoom on the map |
| D-pad left / right | rotate the view |
| L / R tapped | zoom out / in |
| L / R held | Ctrl / Shift, for example to choose the height while building |
| Start | pause |
| Select | map |
| Touch screen | tap: left click, double tap: right click, two fingers: zoom |

The options for the controls have two sliders for the sticks under "Gamepad": the sensitivity is the speed of the
cursor, 150 % by default, and the dead zone is the part around the centre that has no effect.

A stall can not be placed on a path by accident. The original game puts it right above the path in this case, where
it looks as if it was drawn in the wrong order. Hold R to choose the height if you want that.

The map does not scroll at the edge of the screen, but that can be turned on in the options.

Text is entered with the keyboard of the system, which opens by itself.

## Size of text and icons

"Window scale factor" in the options for the display has the values 1.00, 1.25 and 1.50, and 1.50 is the default. The
map is enlarged too, so zoom out for a better overview. While a window is open that would not fit on the screen, for
example the one for building paths, the game chooses a smaller size by itself.

"Show FPS" on the same page shows the pictures per second above the date. It is off by default.

## OpenGL

The game uses the GPU through [vitaGL](https://github.com/Rinnegatamante/vitaGL). In the options for the display,
the software renderer can be chosen instead. It draws exactly the same picture. The change needs a
restart of the game. If OpenGL can not start, the game goes back to the software renderer.

`vita/shaders` holds the compiled shaders, and the package contains them. Only after a change to their source
the game needs `libshacccg.suprx` to compile them again. That file belongs to Sony and is not included;
[ShaRKBR33D](https://github.com/Rinnegatamante/ShaRKBR33D) can put it into `ur0:data/`. The game stores the new
files in `ux0:data/OpenRCT2/shaders/`, from where they have to be copied to `vita/shaders`.

## Limits

- Original parks reach the 40 pictures per second of the game. With windows open in the largest ones, the
  software renderer shows about 30 and OpenGL 40. Huge community parks stay below that: one with 1900 guests
  runs at full game speed with about 14 to 20 pictures in software and 28 to 40 with OpenGL.
- Zoomed out as far as possible, both renderers show only 5 to 8 pictures per second in large parks.
- No multiplayer.
- Japanese, Korean, Chinese and Arabic need TrueType fonts that you put into
  `ux0:data/OpenRCT2/font/`, with the file names that OpenRCT2 uses on Windows
  (for example `msgothic.ttc`).

## Building

Needs [VitaSDK](https://vitasdk.org) with the packages `sdl2 libzip zstd freetype flac libogg
libvorbis speexdsp libpng zlib vitaGL vitaShaRK libmathneon SceShaccCgExt taihen`, the headers of
[nlohmann/json](https://github.com/nlohmann/json), CMake, make and Python with Pillow.

```
VITASDK=... JSON_DIR=... BUILD_DIR=build sh vita/build.sh
python vita/pack.py --data DATA --build build --out OpenRCT2.vpk
```

`DATA` is the `data` folder of an official OpenRCT2 release with the same version.

For tests, the game writes measurements to `stats.txt` every five seconds if `ux0:data/OpenRCT2/debug.txt`
exists. `ux0:data/OpenRCT2/args.txt` can hold command line arguments, one per line.

`tools` holds the scripts for tests on a real Vita, on which [vitacompanion](https://github.com/devnoname120/vitacompanion)
has to run: `rct.py` copies, starts and controls the game and takes screenshots, `bench.py` measures its
speed, `compare.py` draws the same moment with both renderers and counts the pixels that differ, and `upload.py`
copies folders. Set `VITA_HOST` to the address of the Vita.

## Debugging

Crashes, breakpoints and profiles are the job of [VitaDbg](https://github.com/nas-t/VitaDbg), version 0.2.0 or newer.
Install it as its README describes, and set `VITADBG` to its folder on the PC. Then these commands work:

| Command | |
| --- | --- |
| `python vita/tools/rct.py crash` | explains the newest crash file on the Vita |
| `python vita/tools/rct.py profile --seconds 10` | shows which functions take the time while the game runs |
| `python vita/tools/rct.py gdb --launch` | starts the game for GDB, see VitaDbg's [GDB guide](https://github.com/nas-t/VitaDbg/blob/main/docs/gdb.md) |

For VS Code, the title id is `ORCT00002` and the executable is `build/openrct2`. It has to be from the same build as
the installed game.

The normal build only has the names and lines of functions. To see variables as well, make a second build for debugging:

```
BUILD_DIR=build-debug sh vita/build.sh -DDEBUG_INFO=-g -DOPTIMISATION=-Og -DENABLE_LTO=OFF
```

With `BUILD=build-debug` the scripts use this build. It is slower: Six Flags Magic Mountain shows about 17 pictures per second.
