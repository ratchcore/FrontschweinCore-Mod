#!/bin/bash
# Shows weapon, power and time in the stand-in for the game and takes a picture of each scene, gauges1.png to gauges6.png.
# gauges.sh <folder with warhogs_.exe from fakegame.py and FrontschweinCore.asi> [sum of 1 weapon, 2 power, 4 time]
cd "$1" || exit 1
rm -f gauges.txt FrontschweinCore.log gauges?.png
FC_START="1280 720 0" FC_SCALE=${FC_SCALE-100} FC_INVENTORY=1 FC_GAUGES=${2-7} wine warhogs_.exe -gauges >/dev/null 2>&1 &
for i in $(seq 100); do [ -e gauges.txt ] && break; sleep .1; done
sleep 1.4; for i in 1 2 3 4 5 6; do import -window root gauges$i.png & sleep 2; done
wait; cat gauges.txt FrontschweinCore.log
