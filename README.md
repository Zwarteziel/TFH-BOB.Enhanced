# Their Finest Hour Enhanced

Runs **Their Finest Hour: The Battle of Britain** (Lucasfilm Games, 1989) on modern Windows with your original game files: no DOSBox needed, sharp or CRT-style scaling, gamepad and flight stick support, and AdLib music.

Early test version (0.1.x). It uses the shared core of [Lucasfilm WW2 Air Combat](https://github.com/Zwarteziel/Lucasfilm-WW2AirCombat.Core), which also runs Battlehawks 1942 and Secret Weapons of the Luftwaffe.

## Use

1. Put `TFH-Enhanced.exe` in the folder with the game: `BOB.EXE` and the `FLTS`, `PI` and `SCREENS` folders (installed with `INSTALL.BAT`, or copied from the original disks).
2. Start `TFH-Enhanced.exe`. The first start writes `tfh-enhanced.ini` with all settings and an explanation for each.

Works with version 1.0 (October 1989) and the 1.1 update (July 1990). The program answers the game's joystick question and calibration for you.

## Speed

These games run per frame: on a faster computer the whole game runs faster, not only more smoothly. The emulated CPU therefore starts at the speed of a fast 286 AT (`mips=3` in the ini file, about DOSBox's default of 3000 cycles). Ctrl+F11 and Ctrl+F12 make it slower or faster and save the setting; the title bar shows the current speed.


Graphics: `graphics=vga` (320x200; mostly the EGA artwork, with a few extra colours for sky, ground and cockpit) or `ega` (640x200, 16 colours). The CRT shader emulates a VGA monitor by default (`monitor=auto`; Ctrl+F1 switches between a VGA and an EGA monitor).

A gamepad or flight stick moves the mouse pointer in the menus (A and B click) and is the joystick in flight.

## Keys

| Key | |
|---|---|
| Alt+Enter, F11 | Full screen |
| Ctrl+F1 | EGA / VGA monitor (saved) |
| Ctrl+F6 | CRT shader on/off (saved) |
| Ctrl+F7 / Ctrl+F8 | Stick response curve (saved) |
| Ctrl+F9 | Speed, frame rate and CPU speed in the picture |
| Ctrl+F10 | Release the mouse |
| Ctrl+F11 / Ctrl+F12 | Emulated CPU slower / faster (saved) |
| F12 | Screenshot |

## Building

`./build.sh` cross-compiles the Windows program with mingw-w64 and a static SDL3 (`SDL=/path/to/sdl3`). The core is in `core/` (git subtree); see its README for how to bring in core changes.

## Licence

GPL-3.0-or-later, (c) Zwarteziel. See `core/README.md` for third-party parts. Their Finest Hour is (c) Lucasfilm Games and is not included.
