#!/bin/bash
# After a console test: copy the mod logs and any new crash reports off the SD card
# into hardware-runs/<timestamp>/ (keep them before the next boot rotates log.txt).
#   scripts/collect-run.sh [/media/$USER/SWITCH SD]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SD="${1:-/media/$USER/SWITCH SD}"
OUT="$ROOT/hardware-runs/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$OUT"
cp -v "$SD"/mk8dx-8p/*.txt "$OUT/" 2>/dev/null || echo "no mk8dx-8p logs on the card"
# MK8DX crash reports end in _0100152000022000.log
for f in "$SD"/atmosphere/crash_reports/*_0100152000022000.log; do
    [ -e "$f" ] && cp -v "$f" "$OUT/"
done
echo "saved to $OUT"
