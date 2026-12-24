#!/bin/bash
# load the saved state, pause, cycle the camera distances, then play on
export DISPLAY=:99
k(){ xdotool keydown $1; sleep 0.25; xdotool keyup $1; sleep $2; }
sh(){ import -window root -crop 640x480+80+60 +repage $1; }
rm -f /tmp/z[0-9].png
cd /home/claude/flyinghead/flycast
LIBGL_ALWAYS_SOFTWARE=1 nohup ./build/flycast -config config:Dreamcast.AutoLoadState=yes /home/claude/fc_disc/test.cdi > /tmp/fc_run.log 2>&1 & P=$!
sleep 6; xdotool windowfocus --sync $(xdotool search --name Flycast | head -1)
k Return 1.5; sh /tmp/z1.png; k s 1.5; sh /tmp/z2.png; k s 1.5; sh /tmp/z3.png; k s 1.5; k Return 1
for i in 4 5 6 7 8; do sleep 6; sh /tmp/z$i.png; done; kill -9 $P
montage /tmp/z[1-8].png -tile 4x -geometry 400x300+2+2 /tmp/z.png
