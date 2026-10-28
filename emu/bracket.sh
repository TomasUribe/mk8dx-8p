#!/bin/bash
# emu/bracket.sh <config> <n>...   one emulator race per player count; reports whether the game crashed (Eden backtrace) or got to a live race
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EMU="${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}"
CFG="$1"; shift
for n in "$@"; do
    bash "$ROOT/emu/eden.sh" start "$CFG" >/dev/null 2>&1
    bash "$ROOT/emu/eden.sh" race "$n" >/dev/null 2>&1
    L="$EMU/xdg/data/eden/sdmc/mk8dx-8p/log.txt"
    for i in $(seq 1 90); do grep -q "menu asked for $n players" "$L" 2>/dev/null && break; sleep 2; done
    sleep 40
    if grep -q "Backtrace" "$EMU/xdg/data/eden/log/eden_log.txt"; then r=CRASH; else r=ok; fi
    echo "$n players: $r ($(grep -c 'added to the active' "$L") hud pages, $(grep -o 'frame steps: calcFrame [0-9]*' "$L" | tail -1))"
    cp "$L" "$EMU/xdg/data/eden/sdmc/mk8dx-8p/log-$n.txt"
done
bash "$ROOT/emu/eden.sh" stop
