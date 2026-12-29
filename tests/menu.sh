#!/bin/bash
# The new main menu and team choice in the stand-in for the game, worked with keys and mouse.
# Pictures: menu1.png main menu, menu2.png teams, menu3.png the original page behind "one player"/"options", menu4.png after the menu.
# The test battle "Sturmkeiler Gameplay Beta" needs the real game: its pages are not in the stand-in.
# menu.sh <folder with warhogs_.exe from fakegame.py and FrontschweinCore.asi>. Needs a display (Xvfb 1280x720), wine, xdotool, imagemagick.
cd "$1" || exit 1
rm -f events.txt stop.txt FrontschweinCore.log FrontschweinCore.ini menu?.png
FC_START="1280 720 0" FC_MENU=1 wine warhogs_.exe -menu >/dev/null 2>&1 &
for i in $(seq 60); do grep -q "Menue wird angezeigt" FrontschweinCore.log 2>/dev/null && break; sleep .5; done
# layout units of 1920 x 1080 on 1280 x 720
at() { xdotool mousemove $(($1 * 2 / 3)) $(($2 * 2 / 3)); sleep .4; }
# pressed and released at once: far shorter than a picture of the game, it must count all the same
click() { xdotool mousedown ${1-1}; sleep .02; xdotool mouseup ${1-1}; sleep .6; }
hold() { xdotool keydown $1; sleep .2; xdotool keyup $1; sleep .5; }
sleep 1; hold Down; at 400 390; import -window root menu1.png
at 400 255; click; import -window root menu5.png      # one player
click                                   # new game -> teams
at 1300 466; import -window root menu2.png
click; at 400 404; sleep 1; import -window root menu12.png   # third team -> name of the team
at 599 437; click; sleep .5; import -window root menu13.png   # type C
at 1550 653; click; at 400 404; sleep 1; import -window root menu8.png    # third team -> squad, pointer over a pig: only marked
click; sleep .5; import -window root menu9.png          # first click chooses
click; sleep .8; import -window root menu10.png         # second click: its dialog
at 1508 603; click; sleep .8; import -window root menu14.png   # promote a recruit -> the careers
click 3; at 1500 603; click; sleep .8; import -window root menu11.png   # start mission -> a question
click 3
click 3
at 400 525; click; import -window root menu6.png      # options
at 400 255; click; sleep .8; import -window root menu15.png   # audio
at 1550 315; click; sleep .5            # the right arrow of the second line: the game's right key
click 3
click 3
at 400 390; click; sleep .5             # multiplayer
at 960 250; sleep .5; import -window root menu16.png
at 1550 230; click; sleep .5
at 960 565; click; sleep .8; import -window root menu17.png    # done -> the levels
click 3
click 3
at 400 660; click; import -window root menu7.png      # quit -> the question
at 400 750; click                       # no (the stand-in shows an original page)
sleep 1.5; import -window root menu3.png
click 3; hold BackSpace
touch stop.txt; sleep 1; import -window root menu4.png; wait; rm -f stop.txt
cat events.txt; cat FrontschweinCore.log
