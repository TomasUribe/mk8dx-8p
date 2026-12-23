#!/bin/bash
# Copy the built mod to a mounted SD card (e.g. hekate UMS).
#   scripts/deploy-sd.sh [--config configs/<file>.txt] [/media/$USER/SWITCH SD]
#   scripts/deploy-sd.sh --bisect configs/<list>.txt [/media/$USER/SWITCH SD]
#   scripts/deploy-sd.sh --uninstall [/media/$USER/SWITCH SD]
# Installs atmosphere/contents/0100152000022000/exefs/{subsdk9,main.npdm}, and with --config
# also replaces sd:/mk8dx-8p/config.txt (the feature flags) with the given file.
# --bisect installs a list of configs (one per line) that the mod takes in turn, one per game
# boot, starting at the first, with notes in sd:/mk8dx-8p/bisect-results.txt; any deploy without
# --bisect removes the list again.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
MODE=install CONFIG="" BISECT=""
while [ $# -gt 0 ]; do
    case "$1" in
        --uninstall) MODE=uninstall; shift ;;
        --config) CONFIG="$2"; shift 2 ;;
        --bisect) BISECT="$2"; shift 2 ;;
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
rm -f "$SD/mk8dx-8p/bisect.txt" "$SD/mk8dx-8p/bisect-next.txt" "$SD/mk8dx-8p/loadguard.txt" "$SD/mk8dx-8p/guardstage.txt" "$SD/mk8dx-8p/podiumguard.txt" "$SD/mk8dx-8p/podiumoff.txt" "$SD/mk8dx-8p/bootguard.txt" "$SD/mk8dx-8p/bootoff.txt"
if [ -n "$BISECT" ]; then
    cp "$BISECT" "$SD/mk8dx-8p/bisect.txt"
    rm -f "$SD/mk8dx-8p/bisect-results.txt"
    echo "bisect: $(grep -c -v '^#' "$BISECT") configs, one per game boot"
fi
# the automatic test (hwtest flag): a last run's report and logs go to hardware-runs/ first, then the test starts from its first part
if [ -n "$CONFIG" ] && grep -qx hwtest "$CONFIG"; then
    if ls "$SD"/mk8dx-8p/hwtest-*.txt >/dev/null 2>&1; then
        "$ROOT/scripts/collect-run.sh" "$SD"
        rm -f "$SD"/mk8dx-8p/hwtest-*.txt
    fi
    echo new > "$SD/mk8dx-8p/hwtest-state.txt"
    echo "automatic test: starts by itself with the game, see docs/TESTING.md"
fi
if [ -n "$CONFIG" ]; then
    cp "$CONFIG" "$SD/mk8dx-8p/config.txt"
    echo "config: $(grep -v '^#' "$CONFIG" | tr '\n' ' ')"
fi
sync
echo "installed to $DST:"; ls -la "$DST"
