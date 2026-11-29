# Lucasfilm WW2 Air Combat — Core

The shared core of three projects that run Lawrence Holland's World War II flight simulators from Lucasfilm Games on modern Windows, using the original game files:

| Game | Project |
|---|---|
| Battlehawks 1942 (1988) | [BH1942.Enhanced](https://github.com/Zwarteziel/BH1942.Enhanced) |
| Their Finest Hour: The Battle of Britain (1989) | [TFH-BOB.Enhanced](https://github.com/Zwarteziel/TFH-BOB.Enhanced) |
| Secret Weapons of the Luftwaffe (1991) | [SWOTL.Enhanced](https://github.com/Zwarteziel/SWOTL.Enhanced) |

This repository is not a program by itself. Each game repository contains a copy of it in its `core/` folder (as a git subtree), plus a small game profile.

## What is in the core

- `src/cpu.c`: 8086/80186/80286 real-mode interpreter.
- `src/machine.c`: the emulated PC: timing per instruction, PIC, PIT, keyboard with typematic repeat, CGA/EGA/VGA (planar and mode 13h), OPL2 (Nuked-OPL3), joystick port, mouse.
- `src/hle.c`: BIOS and DOS services implemented on the host.
- `src/frontend.c`: SDL3 frontend: window and full screen, scaling, gamepad and flight stick, keyboard as a virtual stick, ini file, diagnostic recording.
- `src/crt_gl.c`: OpenGL presentation with the CRT shaders of DOSBox Staging 0.83, for a VGA monitor (double scan) and an EGA monitor (single scan, EGA colours).
- `src/recorder.c`: diagnostic AVI recording.
- `tools/headless.c`: test runner without a window (scripted input, screenshots).
- `tools/unexepack.py`, `tools/unlzexe.py`: unpack EXEPACK and LZEXE programs for analysis.
- `tests/`: CPU tests against the SingleStepTests suite.

## The game profile

A game repository defines one `GameInfo` called `GAME` (see `src/game.h`): the name, the game's program, its command line, the game-specific lines of the ini file, keys typed at start-up (for example the answer to a graphics menu), whether the game looks best on an EGA or a VGA monitor, and optional hooks into the machine: recognising the 3D view, reading the throttle, and a high-resolution 3D view. A game repository also has `src/version.h` (`APP_VERSION`, `APP_VERSION_NUM`).

## Working on the core

Changes to the core are made here first. A game repository then brings them in with:

```
git subtree pull --prefix=core https://github.com/Zwarteziel/Lucasfilm-WW2AirCombat.Core main --squash
```

## Licence

GPL-3.0-or-later, (c) Zwarteziel. Third-party parts: Nuked-OPL3 (LGPL-2.1-or-later, `third_party/`), shaders from DOSBox Staging 0.83 (MIT, `third_party/dosbox-staging-shaders/`).

The games themselves are (c) Lucasfilm Games and are not included.
