#!/bin/bash
# emu/sweep.sh <players> <name:tokens>...   one emulator race per variant of the sharing parameters, flicker measured per variant
#   e.g. emu/sweep.sh 5 "b3h2:block=3 hide=2" "b4h2:block=4 hide=2"   (base config configs/run23.txt without steady58)
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EMU="${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}"
N="$1"; shift
for v in "$@"; do
    name="${v%%:*}"; toks="${v#*:}"
    cfg="$EMU/sweep-$name.txt"
    grep -v "^steady58$" "$ROOT/configs/run23.txt" > "$cfg"
    echo "steady58" >> "$cfg"; for t in $toks; do echo "$t" >> "$cfg"; done
    bash "$ROOT/emu/eden.sh" start "$cfg" >/dev/null 2>&1
    bash "$ROOT/emu/eden.sh" race "$N" >/dev/null 2>&1
    L="$EMU/xdg/data/eden/sdmc/mk8dx-8p/log.txt"
    for i in $(seq 1 90); do grep -q "added to the active" "$L" 2>/dev/null && break; sleep 2; done
    sleep 24
    W=$(python3 "$ROOT/emu/xtest.py" find "Mario Kart")
    python3 "$ROOT/emu/xtest.py" focus "$W" >/dev/null 2>&1
    python3 "$ROOT/emu/xtest.py" hold "$W" c 20 &
    sleep 3
    bash "$ROOT/emu/record.sh" 12 "/tmp/claude-1000/cap-$name" >/dev/null
    wait
    echo "== $name ($toks)"
    python3 "$ROOT/tools/flicker.py" "/tmp/claude-1000/cap-$name" "$N" | grep -E "SUMMARY|cell P1:.*updates|cell P5:.*updates"
done
bash "$ROOT/emu/eden.sh" stop
