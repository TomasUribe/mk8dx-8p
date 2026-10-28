#!/bin/bash
# emu/menu.sh <players> [round1 picks]   replay the menu path up to the character screen's round 1 and confirm round 1
#   Starts from a freshly started game (emu/eden.sh start <config>): L+R, Multiplayer, <players>p, VS Race, then A on the
#   character screen with the second character (Luigi) and a different kart, A through the parts screen. Needs selprobe.
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EMU="${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}"
L="$EMU/xdg/data/eden/sdmc/mk8dx-8p/log.txt"
E="bash $ROOT/emu/eden.sh"
N="${1:-5}"
for i in $(seq 1 100); do grep -q "show page 33 " "$L" && break; sleep 2; done
sleep 4; $E keys 3 q+e; sleep 5
$E keys 2 Down
for i in $(seq 3 "$N"); do $E keys 1 Right; done
$E keys 5 c; $E keys 2 Down; $E keys 6 c
$E keys 3 Right; $E keys 4 c c
for i in 1 2 3 4 5; do grep -q "show page 49 " "$L" && break; $E keys 4 c; done
sleep 3; $E keys 2 Right Right; $E keys 4 c
# round 2 (sel58): wait for the pad remap, player 5 moves two characters right with its own keys (u = right, h = A), then A on all pads
if [ "${2:-}" = "round2" ]; then
    for i in $(seq 1 120); do grep -q "now drive the menu panels" "$L" && break; sleep 2; done
    sleep 3; $E keys 2 u u
    for i in 1 2 3 4 5 6; do $E keys 3 h c; tail -40 "$L" | grep -q "round 2 ended" && break; done
    for i in $(seq 1 14); do $E keys 4 c; grep -q "menu asked for $N players" "$L" && break; done
fi
