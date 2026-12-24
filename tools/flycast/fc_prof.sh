#!/bin/bash
# fc_prof.sh SECONDS OUT : load the state in the timing emulator and profile
export DISPLAY=:99; pkill -f build/flycast; sleep 1; rm -f /tmp/prof.bin; cd /home/claude/flyinghead/fc_strict
LIBGL_ALWAYS_SOFTWARE=1 nohup ./build/flycast -config config:Dynarec.Enabled=no -config config:Dreamcast.AutoLoadState=yes /home/claude/fc_disc/test.cdi > /tmp/fs.log 2>&1 & P=$!
sleep ${3:-9}; kill -USR1 $P; sleep $1; kill -USR2 $P; sleep 1; import -window root -crop 640x480+80+60 +repage $2.png; mv /tmp/prof.bin $2.bin; kill -9 $P
