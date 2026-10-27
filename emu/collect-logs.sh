#!/bin/bash
# Copy the mod's log, previous log and config from an emulator's virtual SD card into hardware-runs/emu-<time>/.
#   emu/collect-logs.sh <ryujinx|yuzu> <emulator data dir>
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
KIND="${1:?ryujinx or yuzu}"; DATA="${2:?emulator data dir}"
case "$KIND" in ryujinx) SD="$DATA/sdcard" ;; yuzu) SD="$DATA/sdmc" ;; *) echo "unknown kind"; exit 1 ;; esac
D="$ROOT/hardware-runs/emu-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$D"
cp "$SD/mk8dx-8p/"{log.txt,log.prev.txt,config.txt} "$D/" 2>/dev/null || true
cp "$SD/mk8dx-8p/"{loadguard.txt,guardstage.txt,bisect-results.txt} "$D/" 2>/dev/null || true
echo "$D"; ls "$D"
echo "next: python3 -I tools/analyze_run.py $D"
