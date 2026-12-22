#!/bin/bash
# emu/podtest.sh <config> <tag> [changes]: podium test on the 8-player character screen: open it, change players 5-8's pick
# [changes] times (Eden key u = d-pad right on pads 5-8), screenshot after each step into $MK8P_EMU/shots/<tag>_N.png,
# a montage <tag>.png, and print Eden's crash count and the mod log's podium lines. Run from the checkout whose build to test.
set -u
CFG="$1"; TAG="$2"; N="${3:-3}"
EMU="${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}"
D="$EMU/shots"; mkdir -p "$D"
E="$EMU/xdg/data/eden/log/eden_log.txt"
RUN="$(mktemp)"; trap 'rm -f "$RUN"' EXIT
{ cat "$CFG"; echo; echo "selprobe probe"; } > "$RUN"   # the menu script waits for selprobe's log lines
STRICT=1 emu/eden.sh start "$RUN" | tail -1
UP="$(emu/eden.sh menu 8 | tail -1)"; echo "$UP"
case "$UP" in "character screen"*) ;; *) echo "podium test not run: the character screen was never reached"; emu/eden.sh stop >/dev/null 2>&1; exit 1 ;; esac
sleep 10
rm -f "$D/${TAG}"_*.png
emu/eden.sh shot "$D/${TAG}_0.png"
for i in $(seq 1 $N); do emu/eden.sh keys 1 u >/dev/null; sleep ${STEP:-14}; emu/eden.sh shot "$D/${TAG}_$i.png"; done
echo "crashes: $(grep -c "ExceptionRaised\|Stopping execution" "$E") unmapped: $(grep -c Unmapped "$E")"
montage "$D/${TAG}"_*.png -tile 4x -geometry 683x323+2+2 "$D/${TAG}.png"
emu/eden.sh stop >/dev/null 2>&1
