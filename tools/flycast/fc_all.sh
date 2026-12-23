#!/bin/bash
# all stadiums: paused new/old comparison -> /tmp/st_K_{n,o}.png
export DISPLAY=:99
foc(){ xdotool windowfocus --sync $(xdotool search --name Flycast | head -1); }
k(){ xdotool keydown $1; sleep 0.2; xdotool keyup $1; sleep ${2:-1.5}; }
sh(){ import -window root -crop 640x480+80+60 +repage /tmp/$1.png; }
foc
for s in $1; do
 k x 2.5; k x 2; k x 2.5
 for i in $(seq 1 $s); do k Right 1.2; done
 sh st_${s}_sel; k x 2.5; k x 16; sh st_${s}_p; k Return 2.5; sh st_${s}_n; k d 2.5; sh st_${s}_o; k d 1; k Down 1; k x 6
done
