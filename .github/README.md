# OpenRCT2 for the PlayStation Vita

Port of [OpenRCT2](https://openrct2.io) v0.5.8. The original RollerCoaster Tycoon 2
files are required and are not included.

The first commit holds the unchanged source of OpenRCT2 v0.5.8 without its `.github` folder, everything
after it is the port. The description of the original project is in [readme.md](../readme.md).
OpenRCT2 is licensed under the [GNU General Public License version 3](../licence.txt), and so is the port.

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

The map does not scroll at the edge of the screen, but that can be turned on in the options.

Text is entered with the keyboard of the system, which opens by itself.

## Limits

- Original parks reach the 40 pictures per second of the game, with windows open in the largest ones about 30.
  Huge community parks stay below that: one with 1900 guests runs at full game speed with about 19.
- No multiplayer and no OpenGL renderer.
- Japanese, Korean, Chinese and Arabic need TrueType fonts that you put into
  `ux0:data/OpenRCT2/font/`, with the file names that OpenRCT2 uses on Windows
  (for example `msgothic.ttc`).

## Building

Needs [VitaSDK](https://vitasdk.org) with the packages `sdl2 libzip zstd freetype flac libogg
libvorbis speexdsp libpng zlib`, the headers of [nlohmann/json](https://github.com/nlohmann/json),
CMake, make and Python with Pillow.

```
VITASDK=... JSON_DIR=... BUILD_DIR=build sh vita/build.sh
python vita/pack.py --data DATA --build build --out OpenRCT2.vpk
```

`DATA` is the `data` folder of an official OpenRCT2 release with the same version.

For tests, the game writes measurements to `stats.txt` every five seconds if `ux0:data/OpenRCT2/debug.txt`
exists. `ux0:data/OpenRCT2/args.txt` can hold command line arguments, one per line.

`tools` holds the scripts for tests on a real Vita, on which [vitacompanion](https://github.com/devnoname120/vitacompanion)
has to run: `rct.py` copies, starts and controls the game and takes screenshots, `bench.py` measures its
speed, `upload.py` copies folders and `stacks.py` shows the stacks in a core dump. Set `VITA_HOST` to the
address of the Vita.
