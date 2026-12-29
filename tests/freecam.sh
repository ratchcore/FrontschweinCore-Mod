#!/bin/bash
# The free camera (FC_FREECAM=1) in the stand-in for the game. freecam.sh <folder as for controls.sh>
# The pig starts with heading 0 and no weapon; "mask" bit 1 is "forward", "camera" is the place the game is given.
cd "$1" || exit 1
rm -f events.txt stop.txt FrontschweinCore.log
FC_FREECAM=1 FC_MOUSE_SIMPLE=$FC_MOUSE_SIMPLE FC_START="1280 720 0" FC_MOUSE=100 FC_INVENTORY=1 FC_PAUSE=1 wine warhogs_.exe -mouse >/dev/null 2>&1 &
for i in $(seq 60); do grep -q "Tastatur und Maus aktiv\|bleibt wie im Original" FrontschweinCore.log 2>/dev/null && [ -s events.txt ] && break; sleep .5; done
[ -s events.txt ] || { echo "Ersatzspiel startet nicht"; exit 1; }
sleep 1.5
step() { echo "== $1"; before=$(wc -l < events.txt); shift; "$@"; sleep .4; tail -n +$((before + 1)) events.txt | tail -${LINES_SHOWN-3}; }
hold() { xdotool keydown "$1"; sleep .4; xdotool keyup "$1"; }
rel() { for i in 1 2 3 4; do xdotool mousemove_relative -- "$1" "$2"; sleep .03; done; }
step "Maus rechts: nur die Kamera dreht" rel 128 0
step "W: Schwein dreht in Blickrichtung, laeuft" hold w
step "S: kommt auf die Kamera zu" hold s
step "D: nach rechts" hold d
step "A: nach links" hold a
step "Maus runter: Kamera hoeher" rel 0 40
step "Mausrad zurueck: weiter weg" xdotool click 5
step "Mausrad vor, zweimal: naeher" bash -c "xdotool click 4; xdotool click 4"
# seen steeply and from far away the camera once shook: its place must not change while nothing is done
rel 0 400; for i in 1 2 3; do xdotool click 5; done; sleep .5
before=$(wc -l < events.txt); sleep 2; echo "== steil und weit, 2 s nichts tun: $(($(wc -l < events.txt) - before)) Aenderungen (soll 0 sein)"; tail -1 events.txt
for i in 1 2 3; do xdotool click 4; done; rel 0 -360
step "Tab" hold Tab
step "Waffe auf Feld 3 waehlen" bash -c "for i in 1 2 3 4 5; do xdotool mousemove_relative -- 60 0; sleep .03; done; sleep .2; xdotool click 1"
step "mit Waffe: Maus dreht das Schwein" rel 64 0
step "mit Waffe: W wie bisher" hold w
touch stop.txt; wait; rm -f stop.txt; grep -i 'steuer\|ausnahme\|absturz' FrontschweinCore.log
