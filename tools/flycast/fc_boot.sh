#!/bin/bash
# usage: fc_boot.sh UNSCRAMBLED_1ST_READ [seconds]  -> rebuilds track03 with that binary, boots, writes /tmp/fc_run.log + /tmp/fc_shot.png
set -e
cd /home/claude/fc_disc
cp "$1" gdroot/1ST_READ.BIN
genisoimage -quiet -C 0,45000 -V DRIVING_STRIKER -G IP.BIN -l -J -joliet-long -r -o track03.iso gdroot 2>/dev/null
/home/claude/tools/fc_run.sh ${2:-30}
