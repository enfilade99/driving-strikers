#!/bin/bash
# fc_do.sh OUT step... ; step = key name, "cheat", or a number (sleep). Makes contact sheet of a shot after each step.
export DISPLAY=:99; O=$1; shift; W=$(xdotool search --name 'Flycast' | head -1); xdotool windowfocus --sync $W 2>/dev/null; i=0; rm -f /tmp/do_*.png
for s in "$@"; do
 if [[ $s =~ ^[0-9.]+$ ]]; then sleep $s; elif [[ $s == cheat ]]; then xdotool keydown x; sleep 0.4; for k in Up Up Up Down; do xdotool keydown $k; sleep 0.25; xdotool keyup $k; sleep 0.35; done; xdotool keyup x; sleep 0.5
 else xdotool keydown $s; sleep 0.2; xdotool keyup $s; sleep 1.3; fi
 import -window root -crop 640x480+80+60 +repage /tmp/do_$(printf %02d $i).png; i=$((i+1)); done
montage /tmp/do_*.png -tile 4x -geometry 400x300+2+2 $O 2>/dev/null
