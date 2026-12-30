#!/bin/bash
# Run the game in the Eden emulator with the mod and drive it from the keyboard (X11 / XTest, see xtest.py).
#   emu/eden.sh start [config]   install the mod + config, start Eden with the game, wait for its window
#   emu/eden.sh race [players]   from the title demo: through the menus to a Grand Prix race with N players (2-8, default 5)
#   emu/eden.sh shot <out.png>   screenshot of the Eden window only
#   emu/eden.sh applet [secs]    wait for the Controller Applet window and click OK
#   emu/eden.sh log              the mod's log (virtual SD card)
#   emu/eden.sh stop             close Eden
#   emu/eden.sh setup            one-time, after emu/setup.sh: mirrored pads + install the update into the virtual NAND
# Input goes to the Eden window only (xtest.py refuses to send keys while another window is active), so don't click
# elsewhere while `race` runs. All heavy files live on the work drive: override MK8P_EMU to move it.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EMU="${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}"
[ -w "$EMU/xdg" ] || { echo "$EMU is not writable: eval \"\$(emu/mirror.sh)\" first"; exit 1; }
DATA="$EMU/xdg/data/eden"
LOG="$DATA/sdmc/mk8dx-8p/log.txt"
APP="$EMU/run/Eden-Linux-de7e6e01d4-amd64-gcc-standard.AppImage"
X="python3 $ROOT/emu/xtest.py"

# Strict mode (the default; STRICT=0 = Eden's own default): a bad memory access (null pointer ...) stops the game with a backtrace in Eden's log
# ("Stopping execution due to unmapped memory access"), as a console would crash. Eden's default only logs "Unmapped Read..." and goes on.
aborts() {    # aborts <true|false>: Eden's "ignore memory aborts". false = strict: its fast memory path goes off with it (settings that only count
              # with CPU accuracy "Debugging", 4): with it on, the same null read stopped one run and passed silently in the next
    local acc=4 fast=false def=false; [ "$1" = true ] && { acc=0; fast=true; def=true; }
    local k v
    for kv in "cpuopt_ignore_memory_aborts=$1" "cpu_accuracy=$acc" "cpuopt_fastmem=$fast" "cpuopt_fastmem_exclusives=$fast"; do
        k="${kv%%=*}"; v="${kv#*=}"
        sed -i "s/^$k\\\\default=.*/$k\\\\default=$def/; s/^$k=.*/$k=$v/" "$EMU/xdg/config/eden/qt-config.ini"
    done
}

waitlog() {   # waitlog <regex> <seconds>: wait for a new matching line in the mod log
    local n; n=$(grep -c "$1" "$LOG" 2>/dev/null || true)
    for i in $(seq 1 "$2"); do [ "$(grep -c "$1" "$LOG" 2>/dev/null || true)" -gt "$n" ] && return 0; sleep 1; done
    return 1
}
seen() {      # seen <regex> <seconds>: wait until the log has a matching line at all
    for i in $(seq 1 "$2"); do grep -q "$1" "$LOG" 2>/dev/null && return 0; sleep 1; done
    return 1
}
win() { $X find "Mario Kart" 2>/dev/null || true; }
# the emulator processes (and their AppImage wrappers) that were started with this folder's game
ours() { pgrep -f "^[^ ]*(/bin/eden|Eden-Linux[^ ]*\.AppImage) $EMU/games/" || true; }
# which main-menu row is highlighted (yellow): prints single / multi / none, from a screenshot of the Eden window
menu_row() {
    local f; f=$(mktemp --suffix=.png); $X shot "$W" "$f" >/dev/null 2>&1
    python3 -I - "$f" <<'PY'
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert("RGB"); W, h = im.size
# the game image may have black bars at the sides (window wider than 16:9): measure inside it
mid = int(h * .5)
xs = [x for x in range(0, W, 2) if sum(im.getpixel((x, mid))) > 30]
x0, x1 = (xs[0], xs[-1]) if xs else (0, W)
w = x1 - x0
def yellow(y):   # fraction of yellow pixels on the row at height y (fractions of the window height)
    n = t = 0
    for x in range(x0 + int(w * .06), x0 + int(w * .30), 3):
        for dy in range(-6, 7, 3):
            r, g, b = im.getpixel((x, int(h * y) + dy)); t += 1; n += (r > 200 and g > 160 and b < 110)
    return n / t
s, m = yellow(.222), yellow(.362)
print("multi" if m > .25 and m > s else "single" if s > .25 else "none")
PY
    rm -f "$f"
}
key() { for t in 1 2 3 4 5 6 7 8; do applet_ok >/dev/null 2>&1 || true; $X focus "$W" >/dev/null 2>&1; $X key "$W" "$@" 2>/dev/null && return 0; sleep 1; done; echo "could not send $* (Eden never became the active window)"; return 1; }   # the guard refuses keys while another window is active: refocus and retry
applet_ok() {   # click OK in the game's controller applet if it is open (OK sits at the bottom right)
    local A g
    A=$(xwininfo -root -tree | grep '"Controller Applet"' | grep -o '0x[0-9a-f]*' | head -1 || true)
    [ -n "$A" ] || return 1
    if [ -n "${APPLETSHOT:-}" ]; then sleep 1.5; $X shot "$A" "$APPLETSHOT" || true; fi   # APPLETSHOT=<png>: a picture of it first
    g=$(xwininfo -id "$A" | awk '/Width/{w=$2} /Height/{h=$2} END{print w-56, h-28}')
    $X click "$A" $g
    sleep 2; $X focus "$W" >/dev/null
}

case "${1:-}" in
strict)   # Eden must not be running (it rewrites its settings on exit)
    "$0" stop >/dev/null || true
    aborts "${2:-false}"; grep "^cpuopt_ignore_memory_aborts=" "$EMU/xdg/config/eden/qt-config.ini"
    ;;
start)
    CFG="${2:-$ROOT/configs/run22.txt}"
    "$0" stop || true
    while [ -e "$EMU/hold" ]; do sleep 1; done   # `touch $MK8P_EMU/hold`: someone else needs the emulator, wait before the next run
    # Eden needs ~4 GB; started next to a big compile it was killed for lack of memory. Wait (up to 10 minutes) until that much is free
    for i in $(seq 1 120); do
        [ "$(awk '/^MemAvailable/{print int($2 / 1024)}' /proc/meminfo)" -ge "${MINMEM:-6000}" ] && break
        [ "$i" = 1 ] && echo "waiting for ${MINMEM:-6000} MB of free memory"; [ "$i" = 120 ] && { echo "not enough free memory for Eden"; exit 1; }
        sleep 5
    done
    bash "$ROOT/emu/install-mod.sh" yuzu "$DATA" "$CFG" >/dev/null
    [ "${KEEPLOG:-0}" = 1 ] || rm -f "$LOG"   # KEEPLOG=1: the mod keeps it as log.prev.txt, as on a console
    # the test save (no pending coin unlocks / presents, whose popups block the menu script); KEEPSAVE=1 keeps the current one
    SAVEB="${SAVE_BACKUP:-$EMU/save-backup-2026-12-12}"
    if [ "${KEEPSAVE:-0}" != 1 ] && [ -d "$SAVEB/09CED1BF76C155CCCF5A1F97E6AC7CDC" ]; then
        cp -r "$SAVEB/09CED1BF76C155CCCF5A1F97E6AC7CDC/." "$DATA/nand/user/save/0000000000000000/09CED1BF76C155CCCF5A1F97E6AC7CDC/"
    fi
    # Eden's frame limiter: off = boot, menus and loading run as fast as the machine allows (REALTIME=1 keeps 60 fps for recordings;
    # `emu/eden.sh limit` toggles it live with Eden's own hotkey)
    if [ "${REALTIME:-1}" = 1 ]; then V=true; else V=false; fi   # real time by default: unlimited speed made menu key presses land erratically
    sed -i "s/^use_speed_limit\\\\default=.*/use_speed_limit\\\\default=$V/; s/^use_speed_limit=.*/use_speed_limit=$V/" "$EMU/xdg/config/eden/qt-config.ini"
    [ "${STRICT:-1}" = 1 ] && aborts false || aborts true
    ( source "$EMU/env.sh"; cd "$EMU"; nohup "$APP" "$EMU/games/mk8dx-base.nsp" > "$EMU/xdg/eden-stdout.log" 2>&1 & )
    for i in $(seq 1 60); do sleep 2; [ -n "$(win)" ] && break; done
    $X size "$(win)" "${WINW:-1280}" "${WINH:-800}" >/dev/null 2>&1 || true   # menu_row and the screenshot tools assume this size
    # wait for the "Press L+R" title (DebugViewer hides), not the title demo race (~90 s more); WAITDEMO=1 waits for the demo as before
    if [ "${WAITDEMO:-0}" = 1 ]; then
        for i in $(seq 1 90); do sleep 2; grep -q "race: KartDirector" "$LOG" 2>/dev/null && break; done
    else
        for i in $(seq 1 90); do sleep 2; grep -q 'hide page 3 ' "$LOG" 2>/dev/null && break; done
        sleep "${TITLEWAIT:-25}"   # the title ignores L+R while it animates in (0 s: the menus never opened)
    fi
    sleep 2
    echo "Eden is up: window $(win), log $LOG"
    ;;
setup)   # one-time after emu/setup.sh: first launch, mirrored pads for players 1-4, update v23 into the virtual NAND
    "$0" stop || true
    ( source "$EMU/env.sh"; cd "$EMU"; nohup "$APP" > "$EMU/xdg/eden-stdout.log" 2>&1 & )
    for i in $(seq 1 40); do sleep 2; [ -n "$($X find 'Eden' 2>/dev/null)" ] && break; done
    sleep 10
    "$0" stop
    python3 "$ROOT/emu/mirror-pads.py" "$EMU/xdg/config/eden/qt-config.ini" 4
    ( source "$EMU/env.sh"; cd "$EMU"; nohup "$APP" > "$EMU/xdg/eden-stdout.log" 2>&1 & )
    for i in $(seq 1 40); do sleep 2; W=$($X find "Eden Nightly" 2>/dev/null || true); [ -n "$W" ] && break; done
    sleep 8
    key() { for t in 1 2 3 4 5; do [ "$($X focus "$W" 2>/dev/null)" = "active: $W" ] && break; sleep 1; done; $X key "$W" "$@"; }
    $X focus "$W" >/dev/null; $X click "$W" 21 10; sleep 1; $X click "$W" 108 34; sleep 3   # File > Install Files to NAND
    D=$(xprop -root _NET_ACTIVE_WINDOW | grep -o '0x[0-9a-f]*')
    $X key "$D" ctrl+l; $X type "$D" "$EMU/games/mk8dx-update-v23.nsp"; sleep 1; $X key "$D" Return; sleep 25
    C=$(xprop -root _NET_ACTIVE_WINDOW | grep -o '0x[0-9a-f]*'); $X click "$C" 446 267   # Install
    for i in $(seq 1 90); do sleep 5; xwininfo -root -tree | grep -q '"Install Results"' && break; done
    R=$(xwininfo -root -tree | grep '"Install Results"' | grep -o '0x[0-9a-f]*' | head -1); $X focus "$R" >/dev/null; $X key "$R" Return
    echo "update installed; NAND user dir: $(du -sh "$DATA/nand/user" | cut -f1)"
    "$0" stop
    ;;
stop)
    # only the emulator that runs this folder's game: other projects on this computer start Eden, too
    P=$(ours)
    [ -n "$P" ] || { echo "Eden is not running"; exit 0; }
    kill -TERM $P 2>/dev/null || true
    for i in $(seq 1 40); do   # "Are you sure you want to close Eden?" -> Yes, as soon as the dialog takes it (again until Eden is gone)
        [ -n "$(ours)" ] || break
        # another Eden's dialog has the same title: answer it only while every emulator is ours
        if ! ps -eo pid=,comm= | awk '$2=="eden"{print $1}' | grep -qvxF "$(ours)"; then
            D=$(xwininfo -root -tree | grep -E '^\s+0x[0-9a-f]+ "Eden"' | grep -o '0x[0-9a-f]*' | head -1 || true)
            if [ -n "$D" ]; then $X focus "$D" >/dev/null 2>&1 && $X click "$D" 245 50 >/dev/null 2>&1 || true; sleep 1; fi
        fi
        sleep 0.25
    done
    P=$(ours); [ -z "$P" ] || kill -KILL $P 2>/dev/null || true   # it never closed
    sleep 1
    ;;
race)
    N="${2:-5}"
    W=$(win); [ -n "$W" ] || { echo "Eden is not running"; exit 1; }
    grep -q "selprobe=1" "$LOG" || { echo "the config needs the selprobe flag (menu progress is read from its ui: lines)"; exit 1; }
    # Keys (Eden defaults): q+e = L+R, c = A, x = B. The menu path, with the waits it needs:
    #   title "Press L+R" -> q e                      (wait for ui: hide page 3, +3 s)
    #   first boot only: "Select a Mii" (ui page 33) -> Right c
    #   main menu: Down (Multiplayer), Right x (N-2) (2p..8p), c
    #   mode list: Down (VS Race), c
    #   then c every ~4 s: characters, parts, course, "Start Race?" (all four mirrored pads confirm together)
    seen 'hide page 3 ' ${TITLE_WAIT:-150} || { echo "no title screen"; exit 1; }   # DebugViewer hides when the "Press L+R" title is up
    for i in $(seq 1 12); do                                            # L+R until the main menu (ui page 35 Record) is up
        key q e
        seen 'show page 35 ' 5 && break
        if seen 'show page 33 ' 1; then key Right; sleep 1; key c; fi   # first boot only: "Select a Mii" (ui page 33)
        [ "$i" = 12 ] && { echo "no main menu"; exit 1; }
    done
    sleep 12                                                            # the menu ignores input while it fades in
    for i in 1 2 3 4 5 6; do                                           # Down until the Multiplayer row is highlighted (checked on screen)
        key Down
        for j in 1 2 3; do sleep 2; [ "$(menu_row)" = multi ] && break 2; done   # the menu can take a while to react: look before pressing again
        [ "$i" = 6 ] && { echo "the main menu cursor never reached Multiplayer: stopping before any A press"; exit 1; }
    done
    for i in $(seq 3 "$N"); do key Right; sleep 0.5; done   # 2p .. 8p
    key c
    # never press on blindly: the mode list (page 36) must come up, else the cursor was not on Multiplayer (a stray A once started a
    # single-player screen and pressed through DLC-only characters)
    waitlog 'show page 36 ' 15 || { echo "mode list (ui page 36) never opened: stopping, check the screen"; exit 1; }
    sleep 3
    key Down; sleep 1; key c; sleep 4
    applet_ok || true
    for i in $(seq 1 30); do
        key c; sleep 4
        applet_ok || true
        if grep -q "menu asked for $N players" "$LOG" 2>/dev/null; then break; fi
    done
    echo "race requested; give it ~60 s to load (grep 'menu asked for' $LOG)"
    ;;
menu)   # emu/eden.sh menu [players]   title -> Multiplayer N players -> VS Race (MODE=gp: Grand Prix, 50cc; MODE=battle: Balloon Battle) -> character screen (applet closed). Stops before any A press that isn't safe.
    N="${2:-8}"
    W=$(win); [ -n "$W" ] || { echo "Eden is not running"; exit 1; }
    seen 'hide page 3 ' ${TITLE_WAIT:-150} || { echo "no title screen"; exit 1; }
    # the main menu is page 33 (TitleTop, mn_TopMenuNX) in this version; 35 kept for older logs (waiting for 35 alone cost ~60 s)
    for i in $(seq 1 12); do key q e; sleep 2; seen 'show page 33 (TitleTop)\|show page 35 ' 3 && break; [ "$i" = 12 ] && { echo "no main menu"; exit 1; }; done
    sleep 14
    key Down; sleep 3
    [ "$(menu_row)" = multi ] || { echo "Multiplayer is not highlighted: stopping"; exit 1; }
    for i in $(seq 3 "$N"); do key Right; sleep 0.8; done
    sleep 2
    key c; waitlog 'show page 36 ' 15 || { echo "mode list never opened: stopping"; exit 1; }
    sleep 4
    if [ "${MODE:-vs}" = gp ]; then   # MODE=gp: Grand Prix (first row), then the engine class screen (A: the first, 50cc)
        key c; sleep 5; key c
    elif [ "${MODE:-vs}" = battle ]; then   # MODE=battle: Battle (third row), then the battle type (A: the first, Balloon Battle)
        key Down; sleep 2; key Down; sleep 3; key c; sleep 5; key c
    else
        key Down; sleep 3; key c
    fi
    sleep 5
    "$0" applet 40
    sleep 6
    echo "character screen should be up"
    ;;
pick)   # emu/eden.sh pick [players]   from the character screen (after `menu`): round 1 with A (pads 1-4), round 2 (sel58) with H (pads 5-8), on to the race
    N="${2:-8}"
    W=$(win); [ -n "$W" ] || { echo "Eden is not running"; exit 1; }
    for i in $(seq 1 40); do
        grep -q 'round 2 for players' "$LOG" 2>/dev/null && break
        key c; sleep 4; "$0" applet 1 >/dev/null 2>&1 || true
    done
    grep -q 'round 2 for players' "$LOG" 2>/dev/null || { echo "round 2 never started"; exit 1; }
    sleep 8
    for i in $(seq 1 40); do
        grep -q 'round 2 ended' "$LOG" 2>/dev/null && break
        key h; sleep 4
    done
    grep -q 'round 2 ended' "$LOG" 2>/dev/null || { echo "round 2 never ended"; exit 1; }
    for i in $(seq 1 20); do
        grep -q "menu asked for $N players" "$LOG" 2>/dev/null && break
        key c; sleep 4; "$0" applet 1 >/dev/null 2>&1 || true
    done
    echo "race requested"
    ;;
dualrace)   # emu/eden.sh dualrace [players]   (dual8 configs) menu -> everyone picks on one screen -> first course -> race loaded
    N="${2:-8}"
    "$0" menu "$N" || exit 1
    W=$(win)
    sleep 3; key u; sleep 1.5; key h; sleep 2
    for i in 1 2 3; do key c; sleep 2.5; done
    sleep 5; for i in 1 2 3; do key h; sleep 1.5; done; sleep 2
    for i in $(seq 1 10); do
        grep -q "menu asked for $N players" "$LOG" 2>/dev/null && break
        key c; sleep 3
    done
    # the race loads in ~20 s; a load that hangs never shows the HUD, so give up after 45 s (HUDWAIT=<s> to change)
    for i in $(seq 1 $(( ${HUDWAIT:-45} / 3 ))); do grep -q "HUD shown" "$LOG" 2>/dev/null && break; sleep 3; done
    grep -q "HUD shown" "$LOG" 2>/dev/null && { sleep 8; echo "race should be running"; } || echo "no HUD after ${HUDWAIT:-45} s (race load hung?)"
    ;;
applet)   # emu/eden.sh applet [seconds]   wait for the game's Controller Applet window and click OK (the game waits on it, e.g. after VS Race)
    W=$(win); [ -n "$W" ] || { echo "Eden is not running"; exit 1; }
    for i in $(seq 1 "${2:-30}"); do
        if applet_ok; then echo "applet closed"; exit 0; fi
        sleep 1
    done
    echo "no Controller Applet window appeared"
    ;;
keys)   # emu/eden.sh keys <seconds between> <key>...   press keys one after another (c = A, m = Plus, q / e = L / R)
    W=$(win); [ -n "$W" ] || { echo "Eden is not running"; exit 1; }
    GAP="$2"; shift 2
    for k in "$@"; do key $k; sleep "$GAP"; done
    ;;
limit)   # toggle Eden's frame limiter (Ctrl+Z): real-time 60 fps for a recording, unlimited for navigation
    W=$(win); [ -n "$W" ] || { echo "Eden is not running"; exit 1; }
    $X focus "$W" >/dev/null; $X key "$W" ctrl+z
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
