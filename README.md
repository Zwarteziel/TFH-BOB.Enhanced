<img width="2560" height="1440" alt="BOB-Enhanced 2026-12-03 20-33-58-38" src="https://github.com/user-attachments/assets/acca56c2-c97a-4a58-a55c-6cb543702bbd" />

# Their Finest Hour: The Battle of Britain Enhanced

Version 0.1.33

In 1989 Lucasfilm Games released **Their Finest Hour: The Battle of Britain**,
Lawrence Holland's sequel to Battlehawks 1942. You fly for the RAF or the
Luftwaffe in the summer of 1940, in fighters such as the Spitfire, Hurricane
and Bf 109, or in the bombers of the time, from single missions to a full
campaign.

TFH-BOB Enhanced lets you play the MS-DOS version of **Their Finest Hour** on a
modern Windows installation without the need to install DOSBox. You need your
own copy of the original game files. The original `BOB.EXE` runs unchanged
inside a small PC emulation layer, shared with Battlehawks 1942 Enhanced and a shared core I made for these games. SDL3 handles the window, scaling, sound and controllers.

## What's enhanced

_Graphics_
- **High-resolution 3D view**: An experimental mode draws the horizon, sea, land, fields, buildings, aircraft, smoke and explosions at up to four times the resolution. The aircraft are the game's own spritee, with smooth edges and smooth movement. Press Ctrl+F4 to switch. Off by default.
- **Sky bands**: The single-coloured sky gets bands of colour as in SWOTL, light at the horizon and deeper higher up. They follow the game's own horizon in every view and every roll. Three looks, or the original sky.
- **Ground dots**: An addition that is not in the original. Small dark points lie fixed on the ground, which grow and rush past as you get lower, to judge your height when flying low. Only avaiable with the high-resolution view; off by default (press Ctrl+D or set `ground_dots=1` in the .ini file to activate). `ground_dots_spacing` sets the distance between them. 
- **Time of day**: The game keeps a clock during a mission and has a sun that moves with it, but with only a few flat colours for the sky. The light can now follow that clock: dawn, day, dusk and night, a glow round the sun and haze in the distance. The ground dots become softer with it. Only with the high-resolution view; off by default (press Ctrl+T or set `time_of_day=1` in the .ini file to activate).
- **CRT shader**: By default the picture looks like a VGA monitor of the time, with the CRT shaders and colour emulation of DOSBox Staging 0.83. An EGA monitor can be chosen too.
- **Display**: Window or full screen, with the original 4:3 aspect ratio, and *sharp*, *nearest* or *linear* scaling.

_Sound_
- **AdLib music and sound effects** The game's AdLib sound is emulated with Nuked-OPL3.

_Gameplay_
- **Steady frame rate**: The flight view runs at a steady 30 frames per second, so the game no longer slows down when many planes and bullets are on screen.
- **Correct speed**: The game measures the speed of the PC at start and adjusts everything to it. That measurement is set to the frame rate, so turning, flying and the rate of fire are right at any frame rate.
- **All versions**: Works with version 1.0 (1989), the 1.1 update (1990) and the version in the LucasArts Air Combat Classics bundle (1993).

_Controls_
- **Gamepad and flight sticks**: Play with a modern controller or a traditional joystick, also through a USB gameport adapter. The game's joystick question and calibration are answered for you.
- **Keyboard flying**: The arrow keys drive a smooth virtual joystick while you fly. `keyboard_flight=classic` gives the game's own keyboard control.
- **Look around**: The right stick or the hat of a flight stick switches between the cockpit views.
- **Look up**: the game has no up view, only down. Pushing the hat or right stick up, or pressing keypad 0, now looks up with the game's own camera. The cockpit stays the one of the down view, though its panel says UP instead of DOWN. A gamepad or flight stick button can be given the up view (`KP0`) or the down view (`KP5`) in the ini file, like any other key. `look_up=0` in the ini file gives the old behaviour (hat up looks down).
- **Menus**: The stick moves the mouse pointer in the menus.

All these changes can be turned on or off in the ini file or with hotkeys.

## Installation

1. Copy `BOB-Enhanced.exe` into the folder that holds `BOB.EXE` and the `FLTS`,
   `PI` and `SCREENS` folders.
2. Start `BOB-Enhanced.exe`.

On first start the program writes `bob-enhanced.ini` next to the exe. All
settings are in that file, each with a short explanation.

## Keys added by BOB Enhanced

All keys of the original work (see the manual).

| Key | Action |
|---|---|
| Alt+Enter or F11 | Full screen on/off |
| F12 | Screenshot |
| Ctrl+F1 | EGA / VGA monitor (saved) |
| Keypad 0 | Look up (in flight; an addition, see above) |
| Ctrl+D | Ground dots on/off (saved; they show in the high-resolution 3D view) |
| Ctrl+T | Time of day on/off (saved; it shows in the high-resolution 3D view) |
| Ctrl+F4 | High-resolution 3D view on/off (experimental, saved) |
| Ctrl+F6 | CRT shader on/off (saved) |
| Ctrl+F7 / Ctrl+F8 | Make the stick response less / more curved (saved) |
| Ctrl+F9 | Show speed, frame rate and CPU speed in the picture |
| Ctrl+F10 | Release or capture the mouse |
| Ctrl+F11 / Ctrl+F12 | Lower / raise the frame rate in flight (saved) |

## Building from source

The Windows build is cross-compiled on Linux with mingw-w64 and a static SDL3
3.2 (see `build.sh`). The emulation layer is in `core/` (a git subtree of
[ZWZ.DOS.Enhanced.Core](https://github.com/Zwarteziel/ZWZ.DOS.Enhanced.Core), the core shared by the Enhanced projects).
`core/tools/headless.c` runs the game without a window from a script with key
presses, mouse clicks and screenshots, for tests.

## Licences

- BOB Enhanced source code, including the shared emulation layer:
  GPL-3.0-or-later, (c) 2026 Zwarteziel. See `LICENSE`.
- Nuked-OPL3 (`core/third_party/opl3.c`, `opl3.h`): LGPL-2.1-or-later,
  (c) Nuke.YKT.
- CRT shaders and image adjustments (`core/third_party/dosbox-staging-shaders`):
  MIT, (c) The DOSBox Staging Team, Hyllian, Tyrells and others.
- SDL3 (linked statically in the Windows build): zlib licence.
- 8x8 BIOS font: derived from font8x8 by Daniel Hepper (public domain).
- Icon: original artwork made for this project, GPL-3.0-or-later.
- Their Finest Hour: The Battle of Britain is (c) Lucasfilm Games / LucasArts.
  No game files are included.

##
