#!/bin/sh
# FrontschweinSchweine.dll, the pigs for a running test build (live.h): copy it into the game's folder. The file named
# by the first argument (default: here) is written. Needs gcc-mingw-w64-i686.
out=$(realpath "${1:-$(dirname "$0")/FrontschweinSchweine.dll}")
cd "$(dirname "$0")" && res=$(mktemp --suffix=.o) && i686-w64-mingw32-windres live.rc -O coff -o "$res" \
  && i686-w64-mingw32-gcc -Wall -Wextra -Wno-unused-parameter -O2 -fno-builtin -s -shared -nostdlib -Wl,-e,_DllMain@12 \
  -DFC_DLL -DFC_STAMP=$(date +%s)u -o "$out" modern.c crates.c water_depth.c music.c volume.c water_look.c live_dll.c "$res" -lkernel32 -luser32 -lwinmm -lgcc
status=$?; rm -f "$res"; exit $status
