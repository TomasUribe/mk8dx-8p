#!/bin/bash
# Run the game in the Eden emulator with the mod and drive it from the keyboard (X11 / XTest, see xtest.py).
#   emu/eden.sh start [config]   install the mod + config, start Eden with the game, wait for its window
#   emu/eden.sh race [players]   from the title demo: through the menus to a Grand Prix race with N players (2-8, default 5)
#   emu/eden.sh shot <out.png>   screenshot of the Eden window only
#   emu/eden.sh log              the mod's log (virtual SD card)
#   emu/eden.sh stop             close Eden
# Input goes to the Eden window only (xtest.py refuses to send keys while another window is active), so don't click
# elsewhere while `race` runs. All heavy files live on the work drive: override MK8P_EMU to move it.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EMU="${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}"
DATA="$EMU/xdg/data/eden"
LOG="$DATA/sdmc/mk8dx-8p/log.txt"
APP="$EMU/run/Eden-Linux-de7e6e01d4-amd64-gcc-standard.AppImage"
X="python3 $ROOT/emu/xtest.py"

win() { $X find "Mario Kart" 2>/dev/null || true; }
key() { $X key "$W" "$@"; }
applet_ok() {   # click OK in the game's controller applet if it is open (OK sits at the bottom right)
    local A g
    A=$(xwininfo -root -tree | grep '"Controller Applet"' | grep -o '0x[0-9a-f]*' | head -1 || true)
    [ -n "$A" ] || return 1
    g=$(xwininfo -id "$A" | awk '/Width/{w=$2} /Height/{h=$2} END{print w-56, h-28}')
    $X click "$A" $g
    sleep 2; $X focus "$W" >/dev/null
}

case "${1:-}" in
start)
    CFG="${2:-$ROOT/configs/run22.txt}"
    "$0" stop || true
    bash "$ROOT/emu/install-mod.sh" yuzu "$DATA" "$CFG" >/dev/null
    rm -f "$LOG"
    ( source "$EMU/env.sh"; cd "$EMU"; nohup "$APP" "$EMU/games/mk8dx-base.nsp" > "$EMU/xdg/eden-stdout.log" 2>&1 & )
    for i in $(seq 1 60); do sleep 2; [ -n "$(win)" ] && break; done
    sleep 40   # the game needs this long to reach the title demo
    echo "Eden is up: window $(win), log $LOG"
    ;;
stop)
    P=$(ps -eo pid,comm | awk '$2=="eden"{print $1}')
    [ -n "$P" ] || { echo "Eden is not running"; exit 0; }
    kill -TERM $P
    sleep 3
    D=$(xwininfo -root -tree | grep -E '^\s+0x[0-9a-f]+ "Eden"' | grep -o '0x[0-9a-f]*' | head -1 || true)
    if [ -n "$D" ]; then $X focus "$D" >/dev/null; $X click "$D" 245 50; fi   # "Are you sure you want to close Eden?" -> Yes
    sleep 6
    ;;
race)
    N="${2:-5}"
    W=$(win); [ -n "$W" ] || { echo "Eden is not running"; exit 1; }
    $X focus "$W" >/dev/null
    key q e; sleep 4                                  # title: press L+R
    key Right; sleep 1; key c; sleep 4                # Mii: second one
    key Down; sleep 1                                 # Multiplayer
    for i in $(seq 3 "$N"); do key Right; sleep 0.6; done   # 2p .. 8p
    key c; sleep 4                                    # confirm the count
    key Down; sleep 1; key c; sleep 5                 # VS Race
    applet_ok || true
    for i in $(seq 1 14); do                          # characters, parts, rules, course: A on all four mirrored pads
        key c; sleep 4
        applet_ok || true
        if grep -q "menu asked for $N players" "$LOG" 2>/dev/null; then break; fi
    done
    echo "race requested; give it ~90 s to load (grep 'menu asked for' $LOG)"
    ;;
shot)
    W=$(win); [ -n "$W" ] || { echo "Eden is not running"; exit 1; }
    $X shot "$W" "${2:?output .png}"
    ;;
log)
    cat "$LOG"
    ;;
*)
    sed -n '2,12p' "$0"; exit 1
    ;;
esac
