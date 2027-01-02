#!/bin/sh
# Builds FrontschweinCore.asi and puts it where the launcher embeds it. Needs gcc-mingw-w64-i686.
# FC_LIVE=1 sh build.sh: a test build that takes over FrontschweinSchweine.dll (build-live.sh) while the game runs.
live=; [ -n "$FC_LIVE" ] && live="-DFC_LIVE -DFC_STAMP=$(date +%s)u live.c"
cd "$(dirname "$0")" && res=$(mktemp --suffix=.o) && i686-w64-mingw32-windres hud.rc -O coff -o "$res" \
  && i686-w64-mingw32-gcc -Wall -Wextra -Wno-unused-parameter -O2 -fno-builtin -s -shared -nostdlib -Wl,-e,_DllMain@12 \
  -Wl,--enable-stdcall-fixup -Wl,--no-insert-timestamp -Wl,--exclude-all-symbols -o ../src/assets/FrontschweinCore.asi \
  $live \
  frontschweincore.c hud.c inventory.c pause.c gauges.c controls.c settings.c map.c teambar.c tags.c scope.c sprint.c music.c volume.c debug.c menu.c title.c newclass.c skin.c recolour.c model.c water.c water_depth.c water_surface.c water_look.c modern.c crates.c sheet.c terrain.c remake.c remake_paint.c campaign.c "$res" -lkernel32 -luser32 -lgdi32 -lgdiplus -lole32 -lwinmm -lgcc
status=$?; rm -f "$res"; exit $status
