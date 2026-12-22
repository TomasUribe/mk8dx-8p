#!/bin/bash
# Boot the game N times in strict mode (Eden stops at a bad memory access and logs a backtrace, as a console would crash) and report each boot.
#   emu/bootcheck.sh <config> [boots, default 4] [seconds per boot after the mod's log starts, default 9]
# Stops at the first bad boot; its logs are kept as $MK8P_EMU/bad-eden.txt and bad-mod.txt. ~14 s a boot.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EMU="${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}"; D="$EMU/xdg/data/eden"; E="$D/log/eden_log.txt"; L="$D/sdmc/mk8dx-8p/log.txt"
CFG="${1:?config}"; N="${2:-4}"; SECS="${3:-9}"; bad=0
"$ROOT/emu/eden.sh" strict || exit 1
for i in $(seq 1 "$N"); do
    "$ROOT/emu/eden.sh" stop >/dev/null 2>&1
    bash "$ROOT/emu/install-mod.sh" yuzu "$D" "$CFG" >/dev/null || { echo "install failed (read-only drive? see emu/mirror.sh)"; exit 1; }
    rm -f "$E" "$L" || exit 1   # never judge a boot by an old log
    ( source "$EMU/env.sh"; cd "$EMU"; nohup "$EMU"/run/Eden-Linux-*.AppImage "$EMU/games/mk8dx-base.nsp" >/dev/null 2>&1 & )
    for t in $(seq 1 30); do [ -s "$L" ] && break; sleep 0.5; done
    [ -s "$L" ] || { echo "boot $i: the mod never started"; exit 1; }
    for t in $(seq 1 $((SECS * 2))); do grep -q "Stopping execution\|Unmapped \(Read\|Write\)[0-9]" "$E" 2>/dev/null && break; sleep 0.5; done
    grep -q "code sites match v23" "$L" || { echo "boot $i: the mod is not active: $(grep -m2 "site \|inactive" "$L")"; exit 1; }
    n=$(grep -c "Stopping execution\|Unmapped \(Read\|Write\)[0-9]" "$E")
    echo "boot $i: $([ "$n" = 0 ] && echo ok || echo "BAD ($n)")"
    if [ "$n" != 0 ]; then bad=1; sleep 1; cp "$E" "$EMU/bad-eden.txt"; cp "$L" "$EMU/bad-mod.txt"; break; fi
done
"$ROOT/emu/eden.sh" stop >/dev/null 2>&1
exit $bad
