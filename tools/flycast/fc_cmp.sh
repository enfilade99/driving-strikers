#!/bin/bash
# fc_cmp.sh : during a match, pause and compare new/old drawing in the same frozen frame, N times
export DISPLAY=:99; xdotool windowfocus --sync $(xdotool search --name Flycast | head -1); k(){ xdotool keydown $1; sleep 0.2; xdotool keyup $1; }
for n in $(seq 1 ${1:-3}); do sleep ${2:-6}; k Return; sleep 3; import -window root -crop 640x480+80+60 +repage /tmp/cn$n.png; k d; sleep 3; import -window root -crop 640x480+80+60 +repage /tmp/co$n.png; k d; sleep 1; k Return; done
