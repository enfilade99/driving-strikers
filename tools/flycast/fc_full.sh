#!/bin/bash
# fc_full.sh ARTDIR CHEATS OUTPREFIX : boot, cheat, quick match on Blue Sky Beach, save kick-off frames + play frames
cd /home/claude/cdi && python3 -I $1/ds_cdi_patch.py full.cdi $1/1ST_READ.BIN /home/claude/fc_disc/test.cdi $1/disc | tail -1
/home/claude/tools/fc_run.sh 40
C=""; for i in $(seq 1 $2); do C="$C cheat"; done
/home/claude/tools/fc_do.sh /tmp/$3_nav.png Return 4 $C Return 2 x 2 x 2 x 2 x 1 x 2 ${STAD:-Left} 1 x 2 x
export DISPLAY=:99
for i in $(seq 10 45); do import -window root -crop 640x480+80+60 +repage /tmp/$3_$i.png; sleep 0.35; done
