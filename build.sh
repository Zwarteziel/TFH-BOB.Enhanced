#!/bin/sh
# Cross-compile BOB Enhanced (Their Finest Hour) for Windows (x86-64) with mingw-w64 + SDL3.
set -e
CC=${CC:-x86_64-w64-mingw32-gcc}
RC=${RC:-x86_64-w64-mingw32-windres}
SDL=${SDL:-/opt/sdl3-win}
C=core
mkdir -p build/win
$RC -I src src/game.rc -O coff -o build/win/res.o
$CC -O2 -std=c11 -Wall -Wno-unused-function -Wno-misleading-indentation -Wno-format-truncation \
  -I$SDL/include -I$C/src -Isrc -o build/win/BOB-Enhanced.exe \
  $C/src/frontend.c $C/src/crt_gl.c $C/src/recorder.c $C/src/machine.c $C/src/hle.c $C/src/cpu.c \
  $C/third_party/opl3.c src/game.c src/hires.c build/win/res.o \
  $SDL/lib/libSDL3.a -lm -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 \
  -lversion -luuid -ladvapi32 -lsetupapi -lshell32 -ldinput8 -mwindows -static
echo "built build/win/BOB-Enhanced.exe"
# test runner without a window (Linux): build/headless <gamedir> <ms> <script>
cc -O2 -w -I$C/src -Isrc -o build/headless $C/tools/headless.c src/game.c src/hires.c $C/src/machine.c $C/src/hle.c $C/src/cpu.c $C/third_party/opl3.c -lm 2>/dev/null && echo "built build/headless" || true
