#!/bin/bash
# usage: fc_run.sh SECONDS  -> boots ${FC_IMAGE:-/home/claude/fc_disc/test.cdi}, leaves it running
pkill -f build/flycast 2>/dev/null; pgrep Xvfb >/dev/null || (Xvfb :99 -screen 0 800x600x24 >/dev/null 2>&1 &); sleep 1
cd /home/claude/flyinghead/flycast
DISPLAY=:99 LIBGL_ALWAYS_SOFTWARE=1 nohup ./build/flycast ${FC_IMAGE:-/home/claude/fc_disc/test.cdi} > /tmp/fc_run.log 2>&1 &
sleep ${1:-30}
DISPLAY=:99 import -window root -resize 50% /tmp/fc_shot.png 2>/dev/null
