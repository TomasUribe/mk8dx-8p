#!/bin/bash
# Copy the built mod to a mounted SD card (e.g. hekate UMS).
#   scripts/deploy-sd.sh [/media/$USER/SWITCH SD]
# Installs atmosphere/contents/0100152000022000/exefs/{subsdk9,main.npdm}.
# Remove that exefs folder (or run with --uninstall) to go back to the unmodded game.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SD="${1:-/media/$USER/SWITCH SD}"
[ "${1:-}" = "--uninstall" ] && SD="${2:-/media/$USER/SWITCH SD}"
DST="$SD/atmosphere/contents/0100152000022000/exefs"
[ -d "$SD/atmosphere" ] || { echo "no atmosphere/ folder at $SD"; exit 1; }
if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$DST/subsdk9" "$DST/main.npdm"
    rmdir "$DST" 2>/dev/null || true
    echo "removed mk8dx-8p from $SD"
    exit 0
fi
mkdir -p "$DST" "$SD/mk8dx-8p"
cp "$ROOT/mod/deploy/subsdk9" "$ROOT/mod/deploy/main.npdm" "$DST/"
sync
echo "installed to $DST:"; ls -la "$DST"
