#!/bin/bash
# fc_state.sh ART STADIUM_IDX(1=beach 2=lava 3=castle 4=city) CHEATS : normal emulator to mid-match, save state on exit
export DISPLAY=:99; cd /home/claude/cdi && python3 -I $1/ds_cdi_patch.py full.cdi $1/1ST_READ.BIN /home/claude/fc_disc/test.cdi $1/disc | tail -1
pkill -f build/flycast; sleep 1; cd /home/claude/flyinghead/flycast
rm -f ~/.local/share/flycast/*.state
LIBGL_ALWAYS_SOFTWARE=1 nohup ./build/flycast -config config:Dreamcast.AutoSaveState=yes /home/claude/fc_disc/test.cdi > /tmp/fc_run.log 2>&1 & P=$!
sleep 13; xdotool windowfocus --sync $(xdotool search --name Flycast | head -1)
k(){ xdotool keydown $1; sleep 0.25; xdotool keyup $1; sleep $2; }
for c in $(seq 1 ${3:-0}); do xdotool keydown x; sleep 0.15; for q in Up Up Up Down; do xdotool keydown $q; sleep 0.1; xdotool keyup $q; sleep 0.12; done; xdotool keyup x; sleep 0.2; done
k Return 1.5; k d 1.5; k x 1.5; k x 2; k x 2; k x 2; for i in $(seq 1 $2); do k Right 0.8; done
k x 15; k x 3; k x 8; import -window root -crop 640x480+80+60 +repage /tmp/state.png; kill $P; sleep 4; ls -la ~/.local/share/flycast/*.state
