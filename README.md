# BOB Enhanced

Runs **Their Finest Hour: The Battle of Britain** (Lucasfilm Games, 1989; `BOB.EXE`, hence the name) on modern Windows with your original game files: no DOSBox needed, sharp or CRT-style scaling, gamepad and flight stick support, and AdLib music.

Early test version (0.1.x). It uses the shared core of [Lucasfilm WW2 Air Combat](https://github.com/Zwarteziel/Lucasfilm-WW2AirCombat.Core), which also runs Battlehawks 1942 and Secret Weapons of the Luftwaffe.

## Use

1. Put `BOB-Enhanced.exe` in the folder with the game: `BOB.EXE` and the `FLTS`, `PI` and `SCREENS` folders (installed with `INSTALL.BAT`, or copied from the original disks).
2. Start `BOB-Enhanced.exe`. The first start writes `bob-enhanced.ini` with all settings and an explanation for each. Until version 0.1.14 the program was called Their Finest Hour Enhanced (`TFH-Enhanced.exe`). Its settings file `tfh-enhanced.ini` can be renamed to `bob-enhanced.ini` to keep the settings.

Works with version 1.0 (October 1989) and the 1.1 update (July 1990). The program answers the game's joystick question and calibration for you.

## Sky

Their Finest Hour paints its whole sky in one colour. Bands of colour as in SWOTL are added in the flight view: light at the horizon, deeper blue higher up, turning with the horizon when you bank or roll. In the forward view the horizon follows from the plane's pitch and roll as the game holds them for the frame on the screen, so the bands stay right in a roll and when the horizon is out of the picture; in the side and rear views (keypad 1-7 and 9) it is found in the picture, where the sky meets sea or land. Only the picture is changed, not the game. Three looks: `sky_bands=3` (default) has subtle steps that end in the game's own sky colour, so the sky keeps its familiar blue with a light glow towards the horizon; `sky_bands=2` uses the ten shades SWOTL itself uses, from near white at the horizon to light cyan; `sky_bands=1` runs from light to deep blue in steps of 7 pixels. The subtle looks have SWOTL's band widths: narrow near the horizon, wider higher up. VGA only; `sky_bands=0` in the ini file gives the original sky.

## High resolution (experimental)

`hires=4` in the ini file (or Ctrl+F4 in flight) draws the 3D view at four times the resolution (`hires=2` and `3` also work): the horizon, the sky bands, sea, land, fields and other polygons get sharp edges, at their exact position instead of rounded to the game's pixels. The colours and dither patterns stay the game's own. Aircraft, bullets, lines and the cockpit are drawn as the game draws them, only enlarged. While the game draws a frame, the program notes what it draws where: the horizon follows from the camera, and each polygon's corners from the game's own projection, done again with fractions. VGA only; works with 1.0 and 1.1. Ctrl+F3 tints the redrawn parts (green: sky and ground, red: polygons) and shows anything the game draws with its line routine in cyan, for testing. Off by default (`hires=0`).

## Speed

These games run per frame: on a faster computer the whole game runs faster, not only more smoothly. The emulated CPU therefore starts at the speed of a fast 286 AT (`mips=3` in the ini file, about DOSBox's default of 3000 cycles). The title bar shows the current CPU speed.

Their Finest Hour corrects for the speed of the PC itself: at start it times a piece of its own code and from that estimates how many frames per second the PC will draw; everything then moves by its speed divided by that estimate per frame. On a real PC that keeps the game in real time. Here the estimate came from the emulated CPU speed at start-up (with `mips=10` it guessed about 83 frames per second), while the flight view runs at a different rate, so the game ran up to three times too slowly, which was noticeable as slow turning and shooting. The game also derives values such as the guns' rate of fire from this estimate when a mission starts. The program therefore has both of the game's speed measurements store the frame rate it actually holds (in memory; the game files are not changed), and keeps the estimate at that value in flight.

The flight view is held at a steady 30 frames per second (`frame_rate=30` in the ini file): in a light scene the emulated CPU waits after each frame is on the screen, in a busy one (many planes, bullets and explosions) it runs up to three times faster, so the game neither slows down nor stutters when the screen gets busy. Because the game's own estimate is set to match, a higher frame rate makes the flight smoother, not faster. Ctrl+F11 and Ctrl+F12 lower or raise the frame rate and save it. `frame_rate=0` gives the original behaviour, where the frame rate follows `mips` and the game uses its own estimate.


Graphics: `graphics=vga` (320x200; mostly the EGA artwork, with a few extra colours for sky, ground and cockpit) or `ega` (640x200, 16 colours). The CRT shader emulates a VGA monitor by default (`monitor=auto`; Ctrl+F1 switches between a VGA and an EGA monitor).

A gamepad or flight stick moves the mouse pointer in the menus (A and B click) and is the joystick in flight.

## Keys

| Key | |
|---|---|
| Alt+Enter, F11 | Full screen |
| Ctrl+F1 | EGA / VGA monitor (saved) |
| Ctrl+F4 | High-resolution 3D view on/off (experimental, saved) |
| Ctrl+F6 | CRT shader on/off (saved) |
| Ctrl+F7 / Ctrl+F8 | Stick response curve (saved) |
| Ctrl+F9 | Speed, frame rate and CPU speed in the picture |
| Ctrl+F10 | Release the mouse |
| Ctrl+F11 / Ctrl+F12 | Frame rate in flight lower / higher, or the CPU speed with `frame_rate=0` (saved) |
| F12 | Screenshot |

## Building

`./build.sh` cross-compiles the Windows program with mingw-w64 and a static SDL3 (`SDL=/path/to/sdl3`). The core is in `core/` (git subtree); see its README for how to bring in core changes.

## Licence

GPL-3.0-or-later, (c) Zwarteziel. See `core/README.md` for third-party parts. Their Finest Hour is (c) Lucasfilm Games and is not included.
