#!/bin/bash
# emu/test.sh <config> [players] [log regex] [shot.png]
# One emulator test run: stop any Eden, check free memory (Eden takes ~7.5 GB; an out-of-memory kill once took the desktop down),
# start with <config>, pick on the one-screen select (dual8 configs) for [players], then print the log lines matching [log regex],
# save a screenshot if asked, and stop Eden. KEEP=1 leaves Eden running.
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CFG="$1"; N="${2:-8}"; RE="${3:-}"; SHOT="${4:-}"
EMU="${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}"
LOG="$EMU/xdg/data/eden/sdmc/mk8dx-8p/log.txt"
"$ROOT/emu/eden.sh" stop >/dev/null 2>&1; sleep 2
A=$(awk '/MemAvailable/{print int($2/1048576)}' /proc/meminfo)
[ "$A" -ge "${MINFREE:-9}" ] || { echo "only ${A} GB free (Eden needs ~7.5 GB; MINFREE=${MINFREE:-9}): not starting"; exit 1; }
T0=$(date +%s)
"$ROOT/emu/eden.sh" start "$CFG" | tail -1
"$ROOT/emu/eden.sh" dualrace "$N" | tail -1
echo "run took $(( $(date +%s) - T0 )) s"
grep -qE "menu asked for $N players|HUD shown" "$LOG" 2>/dev/null || { echo "RACE DID NOT START (menus went wrong): results invalid"; [ "${KEEP:-0}" = 1 ] || "$ROOT/emu/eden.sh" stop >/dev/null 2>&1; exit 3; }
[ -n "$RE" ] && grep -E "$RE" "$LOG" | cut -c1-220
[ -n "$SHOT" ] && "$ROOT/emu/eden.sh" shot "$SHOT" >/dev/null
[ "${KEEP:-0}" = 1 ] || "$ROOT/emu/eden.sh" stop >/dev/null 2>&1
