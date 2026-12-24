#!/bin/bash
# prof_all.sh ART STADIUM OUT : state + profile + table
cd /home/claude/tools; cp $1/driving-strikers.elf /home/claude/perf/$3.elf
./fc_state.sh $1 $2 2 > /dev/null; ./fc_prof.sh 25 /tmp/$3; montage /tmp/state.png /tmp/$3.png -geometry +2+2 /tmp/s.png
sed -i "s/^print('frames'.*/print('frames',fr,'total ms\/frame %.2f'%(cc[-1]\/fr\/200e3))/" /home/claude/perf/prof.py
python3 /home/claude/perf/prof.py /tmp/$3 /home/claude/perf/$3.elf ${4:-60}
