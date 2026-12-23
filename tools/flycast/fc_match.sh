#!/bin/bash
# fc_match.sh ARTDIR BIN CHEATS SHOTPREFIX : patch, boot, enter cheat N times, start a quick match, take shots
cd /home/claude/cdi && python3 -I $1/ds_cdi_patch.py full.cdi $2 /home/claude/fc_disc/test.cdi $1/disc | tail -1
/home/claude/tools/fc_run.sh ${BOOT:-45}
export DISPLAY=:99
W=$(xdotool search --name 'Flycast' | head -1); xdotool windowfocus --sync $W 2>/dev/null
shot(){ import -window root /tmp/$1.png; }
shot $4_title
for c in $(seq 1 $3); do xdotool keydown x; sleep 0.4; for k in Up Up Up Down; do xdotool keydown $k; sleep 0.25; xdotool keyup $k; sleep 0.35; done; xdotool keyup x; sleep 0.6; done
shot $4_cheat
