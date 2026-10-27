#!/bin/bash
# Copy the built mod to a mounted SD card (e.g. hekate UMS).
#   scripts/deploy-sd.sh [--config configs/<file>.txt] [/media/$USER/SWITCH SD]
#   scripts/deploy-sd.sh --uninstall [/media/$USER/SWITCH SD]
# Installs atmosphere/contents/0100152000022000/exefs/{subsdk9,main.npdm}, and with --config
# also replaces sd:/mk8dx-8p/config.txt (the feature flags) with the given file.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
MODE=install CONFIG=""
while [ $# -gt 0 ]; do
    case "$1" in
        --uninstall) MODE=uninstall; shift ;;
        --config) CONFIG="$2"; shift 2 ;;
        *) break ;;
    esac
done
SD="${1:-/media/$USER/SWITCH SD}"
DST="$SD/atmosphere/contents/0100152000022000/exefs"
[ -d "$SD/atmosphere" ] || { echo "no atmosphere/ folder at $SD (is the card mounted?)"; exit 1; }
if [ "$MODE" = uninstall ]; then
    rm -f "$DST/subsdk9" "$DST/main.npdm"
    rmdir "$DST" 2>/dev/null || true
    echo "removed mk8dx-8p from $SD"
    exit 0
fi
mkdir -p "$DST" "$SD/mk8dx-8p"
cp "$ROOT/mod/deploy/subsdk9" "$ROOT/mod/deploy/main.npdm" "$DST/"
if [ -n "$CONFIG" ]; then
    cp "$CONFIG" "$SD/mk8dx-8p/config.txt"
    echo "config: $(grep -v '^#' "$CONFIG" | tr '\n' ' ')"
fi
sync
echo "installed to $DST:"; ls -la "$DST"
