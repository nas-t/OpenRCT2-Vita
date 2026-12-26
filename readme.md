<h1 align="center">OpenRCT2 for the PlayStation Vita</h1>

<p align="center">
  A playable port of <a href="https://openrct2.io">OpenRCT2</a> v0.5.8, the open-source re-implementation of RollerCoaster Tycoon 2.<br>
  You need the files of the original game. They are not included.
</p>

<p align="center"><img src="vita/images/coasters.jpg" width="820" alt="Goliath, a tall orange and blue roller coaster in Six Flags Magic Mountain"></p>

| | |
| --- | --- |
| ![The title screen](vita/images/title.jpg) | ![A roller coaster close up, with its train and guests](vita/images/close.jpg) |
| ![The window of a ride](vita/images/ride.jpg) | ![Choosing the design of a new roller coaster](vita/images/design.jpg) |

<p align="center"><sub>All pictures were taken on a real Vita.</sub></p>

## Install

**You need**

- a PS Vita that runs homebrew, with [VitaShell](https://github.com/TheOfficialFloW/VitaShell). The port was tested on a PS Vita with
  firmware 3.60; other firmware versions and the PlayStation TV are untested. [vita.hacks.guide](https://vita.hacks.guide) shows how to set up homebrew.
- RollerCoaster Tycoon 2, for example from
  [GOG](https://www.gog.com/game/rollercoaster_tycoon_2) or [Steam](https://store.steampowered.com/app/285330/RollerCoaster_Tycoon_2_Triple_Thrill_Pack/),
  installed on a PC. The files of RollerCoaster Tycoon Classic are untested.
- about 1 GB of free space on the memory card.

**1. Install the app**

1. Download `OpenRCT2.vpk` from the [releases](https://github.com/nas-t/OpenRCT2-Vita/releases/latest).
2. Start VitaShell and connect the Vita to the PC: press Select for USB or FTP. Start → *Select button* chooses which one.
3. Copy `OpenRCT2.vpk` to the memory card, for example to `ux0:data/`.
4. In VitaShell, move to the file, press Cross and confirm the installation. After that the VPK can be deleted.

VitaShell up to 2.02 warns here that the package requests extended permissions. That is a false alarm, it can not read packages
of the current VitaSDK. The game does not use these permissions and does not need *Enable Unsafe Homebrew*.

Do not start the game yet.

**2. Copy the original game**

1. On the PC, open the folder where RollerCoaster Tycoon 2 is installed. In Steam: right-click the game, *Manage → Browse local files*.
2. On the memory card, make the folder `data/OpenRCT2/RCT2`.
3. Copy the folders `Data`, `ObjData`, `Scenarios` and `Tracks` into it, about 700 MB. USB is a lot faster than FTP.

It has to look like this:

```
ux0:data/OpenRCT2/RCT2/
    Data/          with g1.dat
    ObjData/
    Scenarios/
    Tracks/
```

**3. Play**

Start OpenRCT2. The first start takes a minute or two, because the game makes lists of all objects. Later it takes about half a minute.
Parks can also load slowly the first time.

The game uses the language of the Vita. To change it, choose *Options* at the top right of the title screen.

### Controls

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

### Size of text and icons

"Window scale factor" in the options for the display has the values 1.00, 1.25 and 1.50, and 1.50 is the default. The
map is enlarged too, so zoom out for a better overview. While a window is open that would not fit on the screen, for
example the one for building paths, the game chooses a smaller size by itself.

"Show FPS" on the same page shows the pictures per second above the date. It is off by default.

### If something does not work

| Problem | Help |
| --- | --- |
| The game says that it needs the files of RollerCoaster Tycoon 2 | The folders are in the wrong place. `ux0:data/OpenRCT2/RCT2/Data/g1.dat` has to exist. |
| VitaShell can not install the VPK | Check that the download is complete, and that enough space is free. |
| Text is too large or too small | *Options*, first tab: *Window scale factor*, 1.00 to 1.50. |
| The picture is wrong or missing | Choose the software renderer in the options, or set `drawing_engine = SOFTWARE_HWD` in `ux0:data/OpenRCT2/config.ini`. |
| Something else | [Open an issue](https://github.com/nas-t/OpenRCT2-Vita/issues) and add `ux0:data/OpenRCT2/log.txt` and `log-errors.txt`. |

**Update:** install the new VPK over the old one. Parks and settings are in `ux0:data/OpenRCT2/` and stay.

### Limits

- Original parks reach the 40 pictures per second of the game. Huge community parks stay below that when zoomed out: one with 1900
  guests runs at full game speed with about 20 to 34 pictures in software and 25 to 40 with OpenGL.
- Zoomed out as far as possible, both renderers show only 5 to 8 pictures per second in large parks.
- No multiplayer.
- Japanese, Korean, Chinese and Arabic need TrueType fonts that you put into
  `ux0:data/OpenRCT2/font/`, with the file names that OpenRCT2 uses on Windows
  (for example `msgothic.ttc`).

### OpenGL

The game uses the GPU through [vitaGL](https://github.com/Rinnegatamante/vitaGL). In the options for the display,
the software renderer can be chosen instead. It draws exactly the same picture. The change needs a
restart of the game. If OpenGL can not start, the game goes back to the software renderer.

### More about the files

The files of RollerCoaster Tycoon 1 can be copied to `ux0:data/OpenRCT2/RCT1/`.

Loading a park for the first time can take more than a minute, because the game collects the objects
of the park in `objdata.cache`. To avoid that, make this file on a PC with
`python vita/pack_objdata.py ObjData` and copy it to `ux0:data/OpenRCT2/`.

Configuration, saved games and logs are in `ux0:data/OpenRCT2/`.

## Building the Vita version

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

`vita/tools` holds the scripts for tests on a real Vita, on which [vitacompanion](https://github.com/devnoname120/vitacompanion)
has to run: `rct.py` copies, starts and controls the game and takes screenshots, `bench.py` measures its
speed, `compare.py` draws the same moment with both renderers and counts the pixels that differ, and `upload.py`
copies folders. Set `VITA_HOST` to the address of the Vita.

### Shaders

`vita/shaders` holds the compiled shaders, and the package contains them. Only after a change to their source
the game needs `libshacccg.suprx` to compile them again, a build with `-DCOMPILE_SHADERS=ON`, and
"Enable Unsafe Homebrew" in HENkaku's settings. That file belongs to Sony and is not included;
[ShaRKBR33D](https://github.com/Rinnegatamante/ShaRKBR33D) can put it into `ur0:data/`. The game stores the new
files in `ux0:data/OpenRCT2/shaders/`, from where they have to be copied to `vita/shaders`.

### Debugging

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

## About this port

The first commit holds the unchanged source of OpenRCT2 v0.5.8 without its `.github` folder, everything after it is the port.
OpenRCT2 is licensed under the [GNU General Public License version 3](licence.txt), and so is the port.

This is an unofficial port. Please do not report its problems to the OpenRCT2 team.

---

The rest of this page is the readme of OpenRCT2.

<p align="center">
  <a href="https://openrct2.io">
    <img src="https://raw.githubusercontent.com/OpenRCT2/OpenRCT2/develop/resources/logo/icon_x128.png" style="width: 128px;" alt="OpenRCT2 logo"/>
  </a>
</p>

<h1 align="center">OpenRCT2</h1>

<h3 align="center">An open-source re-implementation of RollerCoaster Tycoon 2, a construction and management simulation video game that simulates amusement park management.</h3>

---

![Still from the v0.5.0 title sequence](https://github.com/user-attachments/assets/fa893cc8-1484-4751-94be-4ead00a6c8f9)


---

### Download
| Latest release                                                                                                       | Latest development build |
|----------------------------------------------------------------------------------------------------------------------|--------------------------|
| [![OpenRCT2.io](https://img.shields.io/github/v/release/OpenRCT2/OpenRCT2.svg?color=green)](https://openrct2.io/download/release/latest) | [![OpenRCT2.io](https://img.shields.io/github/last-commit/OpenRCT2/OpenRCT2/develop?color=green)](https://openrct2.io/download/develop/latest) |

---

### Chat
Chat takes place on Discord. You will need to create a Discord account if you don't yet have one.

If you want to help *make* the game, join the developer channel.

If you need help, want to talk to the developers, or just want to stay up to date then join the non-developer channel for your language.

If you want to help translate the game to your language, please stop by the Localisation channel.

| Language | Non Developer | Developer | Localisation | Asset Replacement |
| -------- | ------------- | --------- | ------------ | ----------------- |
| English | [![Discord](https://img.shields.io/badge/discord-%23openrct2--talk-blue.svg)](https://discord.gg/ZXZd8D8) </br> [![Discord](https://img.shields.io/badge/discord-%23help-blue.svg)](https://discord.gg/vJABqGGTEt) | [![Discord](https://img.shields.io/badge/discord-%23development-yellowgreen.svg)](https://discord.gg/fsEwSWs) | [![Discord](https://img.shields.io/badge/discord-%23localisation-green.svg)](https://discord.gg/sxnrvX9) | [![Discord](https://img.shields.io/badge/discord-%23open--graphics-b00b69.svg)](https://discord.gg/aM2Pchscnp) </br> [![Discord](https://img.shields.io/badge/discord-%23open--sound--and--music-b00b69.svg)](https://discord.gg/tuz3QBBWJf)
| Nederlands | [![Discord](https://img.shields.io/badge/discord-%23nederlands-orange.svg)](https://discord.gg/cQYSXzW) | | |

---

# Contents
- 1 - [Introduction](#1-introduction)
- 2 - [Downloading the game (pre-built)](#2-downloading-the-game-pre-built)
- 3 - [Building the game](#3-building-the-game)
- 4 - [Contributing](#4-contributing)
  - 4.1 - [Bug fixes](#41-bug-fixes)
  - 4.2 - [New features](#42-new-features)
  - 4.3 - [Translation](#43-translation)
  - 4.4 - [Graphics](#44-graphics)
  - 4.5 - [Audio](#45-audio)
  - 4.6 - [Scenarios](#46-scenarios)
- 5 - [Policies](#5-policies)
  - 5.1 - [Code of conduct](#51-code-of-conduct)
  - 5.2 - [Code signing policy](#52-code-signing-policy)
  - 5.3 - [Privacy policy](#53-privacy-policy)
- 6 - [Licence](#6-licence)
- 7 - [More information](#7-more-information)
- 8 - [Sponsors](#8-sponsors)

---

# 1. Introduction

**OpenRCT2** is an open-source re-implementation of RollerCoaster Tycoon 2 (RCT2). The gameplay revolves around building and maintaining an amusement park containing attractions, shops and facilities. The player must try to make a profit and maintain a good park reputation whilst keeping the guests happy. OpenRCT2 allows for both scenario and sandbox play. Scenarios require the player to complete a certain objective in a set time limit whilst sandbox allows the player to build a more flexible park with optionally no restrictions or finance.

RollerCoaster Tycoon 2 was originally written by Chris Sawyer in x86 assembly and is the sequel to RollerCoaster Tycoon. The engine was based on Transport Tycoon, an older game which also has an equivalent open-source project, [OpenTTD](https://openttd.org). OpenRCT2 attempts to provide everything from RCT2 as well as many improvements and additional features, some of these include support for modern platforms, an improved interface, improved guest and staff AI, more editing tools, increased limits, and cooperative multiplayer. It also re-introduces mechanics from RollerCoaster Tycoon that were not present in RollerCoaster Tycoon 2. Some of those include; mountain tool in-game, the *"have fun"* objective, launched coasters (not passing-through the station) and several buttons on the toolbar.

---

# 2. Downloading the game (pre-built)

OpenRCT2 requires original files of RollerCoaster Tycoon 2 to play. It can be bought at either [Steam](https://store.steampowered.com/app/285330/RollerCoaster_Tycoon_2_Triple_Thrill_Pack/) or [GOG.com](https://www.gog.com/game/rollercoaster_tycoon_2). If you have the original RollerCoaster Tycoon and its expansion packs, you can [point OpenRCT2 to these](https://github.com/OpenRCT2/OpenRCT2/wiki/Loading-RCT1-scenarios-and-data) in order to play the original scenarios.

[Our website](https://openrct2.io/download) offers portable builds and installers with the latest versions of the `master` and `develop` branches. There is also a [launcher](https://openrct2.io/download/launcher) available for Windows, macOS and Linux that will automatically update your build of the game so that you always have the latest version.

Alternatively to using the launcher, for most Linux distributions, we recommend the [latest Flatpak release](https://flathub.org/apps/details/io.openrct2.OpenRCT2). When downloading from Flathub, you will always receive the latest updates regardless of which Linux distribution you use.

Some Linux distributions offer native packages:
* Arch Linux: [openrct2](https://archlinux.org/packages/extra/x86_64/openrct2/) latest release (`extra` repository) and, alternatively, [openrct2-git](https://aur.archlinux.org/packages/openrct2-git) (AUR)
* Gentoo (main portage tree): [games-simulation/openrct2](https://packages.gentoo.org/packages/games-simulation/openrct2)
* NixOS: [openrct2](https://github.com/NixOS/nixpkgs/blob/master/pkgs/by-name/op/openrct2/package.nix)
* openSUSE OBS: [games/openrct2](https://software.opensuse.org/download.html?project=games&package=openrct2)
* Ubuntu PPA (nightly builds): [`develop` branch](https://launchpad.net/~openrct2/+archive/ubuntu/nightly)

Some \*BSD operating systems offer native packages:
* FreeBSD: [games/openrct2](https://www.freshports.org/games/openrct2)

---

# 3. Building the game
- [Building OpenRCT2 on Linux](https://github.com/OpenRCT2/OpenRCT2/wiki/Building-OpenRCT2-on-Linux)
- [Building OpenRCT2 on macOS using CMake](https://github.com/OpenRCT2/OpenRCT2/wiki/Building-OpenRCT2-on-macOS-using-CMake)
- [Building OpenRCT2 on Windows](https://github.com/OpenRCT2/OpenRCT2/wiki/Building-OpenRCT2-on-Windows)
- [Building OpenRCT2 on Windows Subsystem for Linux](https://github.com/OpenRCT2/OpenRCT2/wiki/Building-OpenRCT2-on-Windows-Subsystem-for-Linux)
- [Building OpenRCT2 on MSYS2 MinGW](https://github.com/OpenRCT2/OpenRCT2/wiki/Building-OpenRCT2-on-MSYS2-MinGW)

---

# 4. Contributing
OpenRCT2 uses the [gitflow workflow](https://www.atlassian.com/git/tutorials/comparing-workflows#gitflow-workflow). If you are implementing a new feature or fixing a bug, please branch off and perform pull requests to ```develop```. ```master``` only contains tagged releases, you should never branch off this.

Please read our [contributing guidelines](https://github.com/OpenRCT2/OpenRCT2/blob/develop/CONTRIBUTING.md) for information.

## 4.1 Bug fixes
A list of bugs can be found on the [issue tracker](https://github.com/OpenRCT2/OpenRCT2/issues). Feel free to work on any bug and submit a pull request to the develop branch with the fix. Mentioning that you intend to fix a bug on the issue will prevent other people from trying as well.

## 4.2 New features
Please talk to the OpenRCT2 team first before starting to develop a new feature. We may already have plans for or reasons against something that you'd like to work on. Therefore contacting us will allow us to help you or prevent you from wasting any time. You can talk to us via Discord, see links at the top of this page.

## 4.3 Translation
You can translate the game into other languages by editing the language files in ```data/language``` directory. Please join discussions in the [#localisation channel on Discord](https://discordapp.com/invite/sxnrvX9) and submit pull requests to [OpenRCT2/Localisation](https://github.com/OpenRCT2/Localisation).

## 4.4 Graphics
You can help create new graphics for the game by visiting the [OpenGraphics project](https://github.com/OpenRCT2/OpenGraphics). 3D modellers needed!

## 4.5 Audio
You can help create the music and sound effects for the game. Check out the [OpenMusic](https://github.com/OpenRCT2/OpenMusic) repository and drop by our [#open-sound-and-music channel on Discord](https://discord.gg/9y8WbcX) to find out more.

## 4.6 Scenarios
We would also like to distribute additional scenarios with the game, when the time comes. For that, we need talented scenario makers! Check out the [OpenScenarios repository](https://github.com/PFCKrutonium/OpenRCT2-OpenScenarios).

---

# 5. Policies

## 5.1 Code of Conduct

We have a [Code of Conduct](CODE_OF_CONDUCT.md) that applies to all OpenRCT2 projects. Please read it.

## 5.2 Code signing policy

We sign our releases with a digital certificate provided by SignPath Foundation.

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).

Signed releases can only be done by members of the [development team](https://github.com/OpenRCT2/OpenRCT2/blob/develop/contributors.md#development-team).

## 5.3 Privacy policy

See [PRIVACY.md](PRIVACY.md) for more information.

---

# 6. Licence
**OpenRCT2** is licensed under the GNU General Public License version 3 or (at your option) any later version. See the [`licence.txt`](licence.txt) file for more details.

---

# 7. More information
- [GitHub](https://github.com/OpenRCT2/OpenRCT2)
- [OpenRCT2.io](https://openrct2.io)
- [Facebook](https://www.facebook.com/OpenRCT2)
- [RCT subreddit](https://www.reddit.com/r/rct/)
- [OpenRCT2 subreddit](https://www.reddit.com/r/openrct2/)
- OpenRCT2 plug-ins
    - [Plug-in directory (unofficial)](https://openrct2plugins.org)
    - [Plug-in development documentation](https://github.com/OpenRCT2/OpenRCT2/blob/develop/distribution/scripting/scripting.md)

## Similar Projects

| [OpenLoco](https://github.com/OpenLoco/OpenLoco) | [OpenTTD](https://github.com/OpenTTD/OpenTTD) | [openage](https://github.com/SFTtech/openage) | [OpenRA](https://github.com/OpenRA/OpenRA) |
|:------------------------------------------------:|:----------------------------------------------------------------------------------------------------------:|:-------------------------------------------------------------------------------------------------------:|:-------------------------------------------------------------------------------------------------------------:|
| [![icon_x128](https://user-images.githubusercontent.com/604665/53047651-2c533c00-3493-11e9-911a-1a3540fc1156.png)](https://github.com/OpenLoco/OpenLoco) | [![](https://github.com/OpenTTD/OpenTTD/raw/850d05d24d4768c81d97765204ef2a487dd4972c/media/openttd.128.png)](https://github.com/OpenTTD/OpenTTD) | [![](https://user-images.githubusercontent.com/550290/36507534-4693f354-175a-11e8-93a7-faa0481474fb.png)](https://github.com/SFTtech/openage) | [![](https://raw.githubusercontent.com/OpenRA/OpenRA/bleed/packaging/artwork/ra_128x128.png)](https://github.com/OpenRA/OpenRA) |
| Chris Sawyer's Locomotion | Transport Tycoon Deluxe | Age of Empires 2 | Red Alert |

# 8. Sponsors

Companies that kindly allow us to use their stuff:

| [JetBrains](https://www.jetbrains.com/)                                                                                                        | [Backtrace](https://backtrace.io/)                                                                                                        | [SignPath](https://signpath.org/)                                                                                  |
|------------------------------------------------------------------------------------------------------------------------------------------------|-------------------------------------------------------------------------------------------------------------------------------------------|--------------------------------------------------------------------------------------------------------------------|
| [![jetbrains](https://github.com/user-attachments/assets/0d1cf25e-706d-4e3a-96ee-157fbf2cf0c0)](https://www.jetbrains.com/) | [![backtrace](https://user-images.githubusercontent.com/550290/47113259-d0647680-d258-11e8-97c3-1a2c6bde6d11.png)](https://backtrace.io/) | [![Image](https://github.com/user-attachments/assets/2b5679e0-76a4-4ae7-bb37-a6a507a53466)](https://signpath.org/) |
| CLion and other products                                                                                                                       | Minidump uploads and inspection                                                                                                           | Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).                                                                                                       |
