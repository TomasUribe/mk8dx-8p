#!/bin/bash
# Install the built mod (and a config) into an emulator's data folder; no game files are touched or copied.
#   emu/install-mod.sh <ryujinx|yuzu> <emulator data dir> [config file]
#     ryujinx: Ryujinx / Ryubing, data dir usually ~/.config/Ryujinx   (mods/contents/<title id>/<mod>/exefs, sdcard/)
#     yuzu:    yuzu / Eden / Citron..., data dir usually ~/.local/share/eden (load/<title id>/<mod>/exefs, sdmc/)
# The mod's files (subsdk9, main.npdm) are the same for every target. Run scripts/build.sh first.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
KIND="${1:?ryujinx or yuzu}"; DATA="${2:?emulator data dir}"; CONFIG="${3:-$ROOT/configs/run22.txt}"
TID=0100152000022000
case "$KIND" in
    ryujinx) MODDIR="$DATA/mods/contents/$TID/mk8dx-8p/exefs"; SD="$DATA/sdcard" ;;
    yuzu)    MODDIR="$DATA/load/$TID/mk8dx-8p/exefs";          SD="$DATA/sdmc" ;;
    *) echo "unknown emulator kind $KIND"; exit 1 ;;
esac
[ -f "$ROOT/mod/deploy/subsdk9" ] || { echo "no mod/deploy/subsdk9: run scripts/build.sh first"; exit 1; }
mkdir -p "$MODDIR" "$SD/mk8dx-8p"
cp "$ROOT/mod/deploy/subsdk9" "$ROOT/mod/deploy/main.npdm" "$MODDIR/"
cp "$CONFIG" "$SD/mk8dx-8p/config.txt"
[ "${KEEPGUARD:-0}" = 1 ] || rm -f "$SD/mk8dx-8p/loadguard.txt" "$SD/mk8dx-8p/guardstage.txt" "$SD/mk8dx-8p/podiumguard.txt" "$SD/mk8dx-8p/podiumoff.txt" "$SD/mk8dx-8p/bootguard.txt" "$SD/mk8dx-8p/bootoff.txt" "$SD/mk8dx-8p/bisect.txt" "$SD/mk8dx-8p/bisect-next.txt"   # KEEPGUARD=1: guard tests
echo "mod installed to $MODDIR"; ls -la "$MODDIR"
echo "config: $(grep -v '^#' "$CONFIG" | tr '\n' ' ')"
echo "log will be $SD/mk8dx-8p/log.txt (collect with emu/collect-logs.sh)"
