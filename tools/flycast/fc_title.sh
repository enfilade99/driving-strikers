#!/bin/bash
# get back to the title screen, then enter the cheat $1 times
export DISPLAY=:99; xdotool windowfocus --sync $(xdotool search --name Flycast | head -1)
k(){ xdotool keydown $1; sleep 0.2; xdotool keyup $1; sleep ${2:-1}; }
for i in $(seq 1 60); do import -window root -crop 640x480+80+60 +repage -resize 8x6! rgb:/tmp/t.rgb; m=$(python3 -c "
d=open('/tmp/t.rgb','rb').read();r=open('/tmp/title.rgb','rb').read() if __import__('os').path.exists('/tmp/title.rgb') else d
print(sum(abs(a-b) for a,b in zip(d,r))//len(d))"); [ $m -lt 14 ] && break; k Return 4; done; echo title-match $m
for c in $(seq 1 $1); do xdotool keydown x; sleep 0.4; for q in Up Up Up Down; do xdotool keydown $q; sleep 0.25; xdotool keyup $q; sleep 0.35; done; xdotool keyup x; sleep 0.6; done
