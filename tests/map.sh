#!/bin/bash
# Shows the new map in the stand-in for the game, then changes the sizes in the pause menu with the mouse.
# Pictures: map1.png in battle, map2.png paused, map3.png after the clicks, map4.png with the map switched off.
# map.sh <folder with warhogs_.exe from fakegame.py and FrontschweinCore.asi>. Needs a display (Xvfb), wine, xdotool.
cd "$1" || exit 1
rm -f events.txt stop.txt FrontschweinCore.log FrontschweinCore.ini map?.png
FC_START="1280 720 0" FC_MOUSE=100 FC_INVENTORY=1 FC_PAUSE=1 FC_MAP=1 FC_OVERLAY=test wine warhogs_.exe -mouse -map >/dev/null 2>&1 &
for i in $(seq 60); do grep -q "Karte wird angezeigt" FrontschweinCore.log 2>/dev/null && [ -s events.txt ] && break; sleep .5; done
sleep 1.5; import -window root map1.png
# the panel of plugin/pause.c: 560 x 804 units, 55 % of the height, at the right edge
H=396; W=$((H * 560 / 804)); LEFT=$((1280 - W - 8)); TOP=$(((720 - H) / 2))
click() { xdotool mousemove $((LEFT + $1 * W / 560)) $((TOP + $2 * H / 804)); sleep .2; xdotool mousedown 1; sleep .15; xdotool mouseup 1; sleep .4; }
xdotool keydown Escape; sleep .25; xdotool keyup Escape; sleep 1; import -window root map2.png
for i in 1 2 3 4 5 6; do click 489 $((108 + 164 + 105)); done    # map: + six times
click 73 $((108 + 105))                                             # HUD: -
click $((118 + 14 + 302 / 4)) $((108 + 328 + 105))                  # FPS: the bar at 75 %
sleep .5; import -window root map3.png; grep -a Groesse FrontschweinCore.ini
click 458 $((108 + 164 + 39)); sleep .5; import -window root map4.png; grep -a NeueKarte FrontschweinCore.ini
touch stop.txt; wait; rm -f stop.txt; grep -a drawn events.txt; cat FrontschweinCore.log
