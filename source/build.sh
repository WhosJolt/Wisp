#!/bin/sh
# builds wisp.exe with the mingw-w64 compiler (Linux: apt install mingw-w64. Windows: w64devkit or MSYS2, then run this file in its shell)
set -e
cd "$(dirname "$0")"
CC=${CC:-x86_64-w64-mingw32-gcc}; RES=${RES:-x86_64-w64-mingw32-windres}
command -v "$CC" >/dev/null 2>&1 || CC=gcc; command -v "$RES" >/dev/null 2>&1 || RES=windres
mkdir -p build
"$RES" -I res res/wisp.rc -O coff -o build/res.o
"$CC" -std=gnu11 -O2 -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables -fno-math-errno -Wall -Wno-misleading-indentation -Wno-unknown-pragmas $EXTRA \
  -municode -mwindows -static -static-libgcc -Wl,--gc-sections -s \
  src/main.c src/ui.c src/util.c src/settings.c src/gfx.c src/library.c src/scan.c src/audio.c src/lyrics.c src/overlay.c src/follow.c build/res.o \
  -o build/wisp.exe -luser32 -lgdi32 -lole32 -loleaut32 -lshell32 -ldwmapi -luuid -lwindowscodecs -lusp10
ls -l build/wisp.exe
