#!/bin/bash
# The start screen over the stand-in's title loop. Pictures: title1.png fading in, title2.png and title3.png with the pulsing
# line, title4.png after the loop ended (the game's white picture again).
# title.sh <folder with warhogs_.exe from fakegame.py and FrontschweinCore.asi>. Needs a display (Xvfb 1280x720), wine, imagemagick.
cd "$1" || exit 1
rm -f title.txt FrontschweinCore.log title?.png
FC_START="1280 720 0" FC_MENU=1 wine warhogs_.exe -title >/dev/null 2>&1 &
for i in $(seq 60); do grep -q "Startbildschirm wird angezeigt" FrontschweinCore.log 2>/dev/null && break; sleep .2; done
sleep .2; import -window root title1.png; sleep 1.8; import -window root title2.png; sleep .8; import -window root title3.png
sleep 5; import -window root title4.png; wait
cat title.txt; grep -a "Startbild" FrontschweinCore.log
