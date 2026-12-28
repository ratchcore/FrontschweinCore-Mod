#!/bin/bash
# Plays the stand-in for the game with xdotool and prints what reached it.
# controls.sh <folder with warhogs_.exe from fakegame.py and FrontschweinCore.asi>. Needs a display (Xvfb), wine, xdotool.
cd "$1" || exit 1
rm -f events.txt stop.txt FrontschweinCore.log
FC_MOUSE_SIMPLE=$FC_MOUSE_SIMPLE FC_START="1280 720 0" FC_MOUSE=${FC_MOUSE-100} FC_INVENTORY=${FC_INVENTORY-1} FC_PAUSE=${FC_PAUSE-1} wine warhogs_.exe -mouse >/dev/null 2>&1 &
for i in $(seq 60); do grep -q "Tastatur und Maus aktiv\|bleibt wie im Original" FrontschweinCore.log 2>/dev/null && [ -s events.txt ] && break; sleep .5; done
[ -s events.txt ] || { echo "Ersatzspiel startet nicht"; exit 1; }
sleep 1.5
step() { echo "== $1"; before=$(wc -l < events.txt); shift; "$@"; sleep .4; tail -n +$((before + 1)) events.txt; }
hold() { xdotool keydown "$1"; sleep .25; xdotool keyup "$1"; }
press() { xdotool mousedown "$1"; sleep "${2-.2}"; xdotool mouseup "$1"; }
rel() { for i in 1 2 3 4; do xdotool mousemove_relative -- "$1" "$2"; sleep .03; done; }
rel_held() { xdotool mousedown 3; sleep .15; rel 100 0; sleep .2; xdotool mouseup 3; }
both() { xdotool keydown space; sleep .15; xdotool keyup space; }
step "H tritt" hold h; step "G denkt, solange die Taste unten ist" hold g
step "W" hold w; step "A" hold a; step "S" hold s; step "D" hold d; step "Leertaste springt" hold space
step "Maus rechts" rel 60 0; step "Maus links" rel -60 0
step "rechte Maustaste ohne Waffe: Kamera um das Schwein" rel_held
step "Maus runter ohne Waffe: Kamera hoeher" rel 0 60
step "Tab lange: Inventar bleibt offen" hold Tab
import -window root open.png
eval "$(xdotool getmouselocation --shell)"; echo "Zeiger bei $X,$Y"
step "Maus auf Feld 3" bash -c "for i in 1 2 3 4 5; do xdotool mousemove_relative -- ${CELL-60} 0; sleep .03; done"
import -window root hover.png
step "Klick waehlt, lange gehalten" press 1 .3
step "Maus hoch: Zielhoehe" rel 0 -40
step "linke Maustaste laedt auf" press 1 .3
step "kurzer Klick" xdotool click 1
step "rechte Maustaste mit Waffe zielt" press 3
step "Tab" hold Tab; step "Tab schliesst" hold Tab
step "Tab" hold Tab; step "Leertaste waehlt, springt nicht" both
step "Pause" hold Escape; step "Klick in der Pause: nichts" press 1; step "Pause aus" hold Escape
# the new pause menu: positions of plugin/pause.c, the window is centred in 1280 x 720
at() { xdotool mousemove $((640 - SIZE_W / 2 + $1 * SIZE_W / 1100)) $((360 - SIZE_H / 2 + $2 * SIZE_H / 998)); sleep .2; }
SIZE_H=345; SIZE_W=$((SIZE_H * 1100 / 998))
step "Pause" hold Escape
import -window root pause.png
step "Zeiger auf Effekte" at 550 540
step "Klick auf den Balken: 25 %" bash -c "xdotool mousemove $((640 - SIZE_W / 2 + 280 * SIZE_W / 1100)) $((360 - SIZE_H / 2 + 615 * SIZE_H / 998)) click 1"
step "gedrueckt ziehen bis 100 %" bash -c "xdotool mousemove $((640 - SIZE_W / 2 + 200 * SIZE_W / 1100)) $((360 - SIZE_H / 2 + 440 * SIZE_H / 998)) mousedown 1; sleep .2; xdotool mousemove $((640 + SIZE_W)) 300; sleep .2; xdotool mouseup 1"
step "Sprache anklicken" bash -c "xdotool mousemove 640 $((360 - SIZE_H / 2 + 737 * SIZE_H / 998)); sleep .2; xdotool click 1"
step "W geht nach oben" hold w
step "Abbrechen anklicken" bash -c "xdotool mousemove 640 $((360 - SIZE_H / 2 + 871 * SIZE_H / 998)); sleep .2; xdotool click 1"
import -window root ask.png
step "Nein anklicken" bash -c "xdotool mousemove $((640 + 200 * SIZE_W / 1100)) $((360 - SIZE_H / 2 + 635 * SIZE_H / 998)); sleep .2; xdotool click 1"
step "Weiter anklicken" bash -c "xdotool mousemove 640 $((360 - SIZE_H / 2 + 256 * SIZE_H / 998)); sleep .2; xdotool click 1"
touch stop.txt; wait; rm -f stop.txt; tail -1 events.txt; cat FrontschweinCore.log
