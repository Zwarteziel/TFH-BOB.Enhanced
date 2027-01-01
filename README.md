<img width="2560" height="1440" alt="bob-ju88-escort" src="https://github.com/user-attachments/assets/f9227da9-ee68-44ed-95a1-d2f18b837858" />


# Their Finest Hour: The Battle of Britain Enhanced

Version 0.1.35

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
- **High-resolution 3D view**: An experimental mode draws the horizon, sea, land, fields, buildings, aircraft, smoke and explosions at up to four times the resolution. The aircraft have smooth edges. (Off by default. Press Ctrl+F4 to switch)

- **Sky bands**: The single-coloured sky of the original has an option tho gets bands of colour.

- **Ground dots**: Small dots on the ground grow and rush past as you get lower, to help judge your height. Only avaiable with the high-resolution view. (Off by default. Press Ctrl+D or set `ground_dots=1` in the .ini) 

- **Time of day**: Additional light effects that reflect the time of the mission clock. (Off by default. Press Ctrl+T or set `time_of_day=1` in the .ini).

- **CRT shader**: By default the picture looks like a VGA monitor of the time, with the CRT shaders and colour emulation of DOSBox Staging 0.83. An EGA monitor can be chosen too.

- **Display**: Window or full screen, with the original 4:3 aspect ratio, and *sharp*, *nearest* or *linear* scaling.

  
<br />

_Sound_
- **AdLib music and sound effects** The game's AdLib sound is emulated with Nuked-OPL3.

  
<br /> 

_Settings menu_
- **Settings while you play**: Ctrl+M opens a menu in the style of a DOS text screen with nearly all settings, each with a short explanation. The game waits while it is open. The tab Input has a page for the gamepad and one for a flight stick, with up to 32 buttons. Its colours are ice blue; amber, green, white or your own colours are there too.

  
<br />

_Gameplay_
- **Steady frame rate**: The flight view runs at a steady 30 frames per second, so the game no longer slows down when many planes and bullets are on screen. With `frame_pacing=on` (the default) every frame stays on the screen equally long.

- **Correct speed**: The game measures the speed of the PC at start and adjusts everything to it. That measurement is set to the frame rate, so turning, flying and the rate of fire are right at any frame rate.

- **Campaign hours**: The game starts every campaign mission between 10:00 and 17:00. With `campaign_hours=1` in the .ini file that becomes 5:00 to 20:00, so you also fly at first light and at dusk. Off by default.

- **All versions**: Works with version 1.0 (1989), the 1.1 update (1990) and the version in the LucasArts Air Combat Classics bundle (1993).

  
<br />

_Controls_
- **Gamepad and flight sticks**: Play with a modern controller or a traditional joystick, also through a USB gameport adapter. The game's joystick question and calibration are answered for you.

- **Keyboard flying**: The arrow keys drive a smooth virtual joystick while you fly. `keyboard_flight=classic` restores original controls.

- **Look around**: The right stick or the hat of a flight stick switches between the cockpit views.

- **Look up**: By default, the game has no "up" view. Pushing the hat or right stick up or pressing keypad 0 now looks up. You can assign the up or down view to the buttons (`KP0`) or (`KP5`) in the ini file. `look_up=0` restores the old behaviour.

- **Menus**: The stick moves the mouse pointer in the menus.

<br /> 

All these changes can be turned on or off in the settings menu (Ctrl+M), in the ini file or with hotkeys.

<br />

## Installation

1. Copy `BOB-Enhanced.exe` into the folder that holds `BOB.EXE` and the `FLTS`,
   `PI` and `SCREENS` folders.
2. Start `BOB-Enhanced.exe`.

On first start the program writes `bob-enhanced.ini` next to the exe. All
settings are in that file, each with a short explanation. Most of them are also
in the settings menu (Ctrl+M).

<br />

## Keys added by BOB Enhanced

All keys of the original work (see the manual).

| Key | Action |
|---|---|
| Alt+Enter or F11 | Full screen on/off |
| Ctrl+M | Settings menu; the game waits (gamepad: press both sticks in) |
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

<br />

## Building from source

The Windows build is cross-compiled on Linux with mingw-w64 and a static SDL3
3.4 (see `build.sh`). The emulation layer is in `core/` (a git subtree of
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
- Characters of the settings menu and the DOS text screen (`core/pc/text_fonts.inc`): from the Ultimate Oldschool PC Font Pack
  by VileR (https://int10h.org/oldschool-pc-fonts/), CC BY-SA 4.0, changed from outlines to bits.
  See `core/third_party/LICENSE.oldschool-pc-fonts`.
- 8x8 BIOS font: derived from font8x8 by Daniel Hepper (public domain).
- Icon: original artwork made for this project, GPL-3.0-or-later.
- Their Finest Hour: The Battle of Britain is (c) Lucasfilm Games / LucasArts.
  No game files are included.

##
