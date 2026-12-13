#!/bin/bash
# emu/podtest.sh <config> <tag> [changes]: podium test on the 8-player character screen: open it, change players 5-8's pick
# [changes] times (Eden key u = d-pad right on pads 5-8), screenshot after each step into the work drive's scratch/end/<tag>_N.png,
# a montage <tag>.png, and print Eden's crash count and the mod log's podium lines. Run from the checkout whose build to test.
set -u
CFG="$1"; TAG="$2"; N="${3:-3}"
D=/media/tomas/Crucial/dev/mk8dx-work/scratch/end
E=/media/tomas/Crucial/dev/mk8dx-work/emu/xdg/data/eden/log/eden_log.txt
L=/media/tomas/Crucial/dev/mk8dx-work/emu/xdg/data/eden/sdmc/mk8dx-8p/log.txt
emu/eden.sh start "$CFG" | tail -1
emu/eden.sh menu 8 | tail -1
sleep 10
rm -f $D/${TAG}_*.png
emu/eden.sh shot $D/${TAG}_0.png
for i in $(seq 1 $N); do emu/eden.sh keys 1 u >/dev/null; sleep ${STEP:-14}; emu/eden.sh shot $D/${TAG}_$i.png; done
echo "crashes: $(grep -c ExceptionRaised $E) unmapped: $(grep -c Unmapped $E)"
montage $D/${TAG}_*.png -tile 4x -geometry 683x323+2+2 $D/${TAG}.png
emu/eden.sh stop >/dev/null 2>&1
