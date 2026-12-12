#!/bin/bash
# usage: fc_key.sh key [key ...]   (e.g. Return x Down)  - presses each key with a pause
export DISPLAY=:99
W=$(xdotool search --name 'Flycast' | head -1)
xdotool windowfocus --sync $W 2>/dev/null || true
for k in "$@"; do xdotool keydown $k; sleep 0.15; xdotool keyup $k; sleep ${KEYGAP:-1.2}; done
