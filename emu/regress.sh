#!/bin/bash
# emu/regress.sh <players> [secs of race=60] [extra config words]: the everyday config (configs/play-dual8.txt) in strict mode (a bad memory
# access stops the game, as on a console), from the title through the character, parts, rules and course screens into a race where every kart
# drives itself. Screenshots in $MK8P_EMU/shots/r<players>_*.png; exit 1 when the game stopped or the race never ran. About 2-3 minutes.
main() {   # a function: bash reads it whole, so the file may be edited while a run goes on
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; cd "$ROOT"
N="${1:-8}"; SECS="${2:-60}"; EXTRA="${3:-}"   # MODE=gp / battle and RULES="keys" go to emu/menu.sh; RACEKEYS: below
EMU="${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}"
E="$EMU/xdg/data/eden/log/eden_log.txt"; L="$EMU/xdg/data/eden/sdmc/mk8dx-8p/log.txt"; S="$EMU/shots"; mkdir -p "$S"; rm -f "$S/r${N}"_*.png
CFG="$(mktemp)"; trap 'rm -f "$CFG"; kill $SHOT 2>/dev/null' EXIT; SHOT=
{ cat configs/play-dual8.txt; echo; echo "selprobe probe autodrive58 $EXTRA"; } > "$CFG"
alive() { pgrep -f "/bin/eden ${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}/games/" >/dev/null; }
bad() { grep -a "Stopping execution" "$E" | head -1 | grep -o "unmapped memory access at .*"; }
STRICT=1 emu/eden.sh start "$CFG" | tail -1
grep -a -q "code sites match v23" "$L" || { echo "r$N: the mod is not active"; exit 1; }
# a picture every 6 s while the menus run
( i=0; while sleep 6 && alive; do emu/eden.sh shot "$S/r${N}_menu$(printf %02d $i).png" >/dev/null 2>&1; i=$((i + 1)); done ) & SHOT=$!
timeout "${MENUTIME:-300}" bash emu/menu.sh "$N" go | tail -3 & MENU=$!
while kill -0 $MENU 2>/dev/null; do   # don't wait on a game that has stopped
    if ! alive || [ -n "$(bad)" ]; then pkill -f "emu/menu.sh $N go"; break; fi
    sleep 1
done
kill $SHOT 2>/dev/null; SHOT=
n=0
for t in ${RACEKEYS:-}; do   # RACEKEYS="30 k p Down h": a number waits, anything else is a key; a picture after each key (r<players>_key*.png)
    alive && [ -z "$(bad)" ] || break
    case "$t" in *[!0-9]*) emu/eden.sh keys 1 "$t" >/dev/null; sleep 2; emu/eden.sh shot "$S/r${N}_key$(printf %02d $n)_$t.png" >/dev/null 2>&1; n=$((n + 1)) ;; *) sleep "$t" ;; esac
done
STEP="${STEP:-10}"   # seconds between the race's pictures
for i in $(seq 1 "$((SECS / STEP))"); do
    sleep "$STEP"; alive || break; [ -n "$(bad)" ] && break
    emu/eden.sh shot "$S/r${N}_race$(printf %02d "$i").png" >/dev/null 2>&1
done
cp "$L" "$EMU/r$N-mod.txt"; cp "$E" "$EMU/r$N-eden.txt"
B="$(bad)"; R=$(grep -a -c "added to the active pages" "$L"); U=$(grep -a -c "Unmapped \(Read\|Write\)[0-9]" "$E")
alive || B="${B:-Eden itself died (out of memory?)}"
emu/eden.sh stop >/dev/null 2>&1
D=0; for p in $(seq 5 "$N"); do grep -a -q "player $p drives kart\[$((p - 1))\]" "$L" && D=$((D + 1)); done   # players 5-8 have their karts
echo "r$N: stopped: ${B:-no}, bad accesses logged $U, extra HUD pages $R and karts $D (want $((N - 4))), log lines $(wc -l < "$L")"
[ -z "$B" ] && [ "$U" = 0 ] && [ "$R" -ge "$((N - 4))" ] && [ "$D" = "$((N - 4))" ]
}
main "$@"; exit
