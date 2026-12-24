#!/bin/bash
# wait for the latest build and unpack it to /tmp/$1
sleep 15; R=$(gh api repos/enfilade99/driving-strikers/actions/workflows/dreamcast.yml/runs --jq '.workflow_runs[0].id')
for i in $(seq 1 25); do s=$(gh api repos/enfilade99/driving-strikers/actions/runs/$R --jq '"\(.status) \(.conclusion)"'); [[ $s == completed* ]] && break; sleep 20; done
echo $R $s
if [[ $s == *success ]]; then rm -rf /tmp/$1 && mkdir /tmp/$1 && cd /tmp/$1 && A=$(gh api repos/enfilade99/driving-strikers/actions/runs/$R/artifacts --jq '.artifacts[0].id') && gh api repos/enfilade99/driving-strikers/actions/artifacts/$A/zip > a.zip && unzip -q a.zip && cp funcs.txt driving-strikers.elf /home/claude/perf/ && echo unpacked
else J=$(gh api repos/enfilade99/driving-strikers/actions/runs/$R/jobs --jq '.jobs[0].id'); gh api repos/enfilade99/driving-strikers/actions/jobs/$J/logs | grep -E 'error:|undefined ref|Error:|Assertion' | head -20 | cut -c30-330; fi
