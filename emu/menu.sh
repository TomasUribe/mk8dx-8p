#!/bin/bash
# emu/menu.sh <players> [go|round2]   from a freshly started game (emu/eden.sh start <config>, needs selprobe in the config) to the race
#   L+R, Multiplayer, <players>p, VS Race (or MODE=gp / battle), the default character (Mario: cursor moves wrap onto DLC slots that aren't installed) and
#   kart, then   go: A through the rules and course screens into the race;   round2 (sel58): the second round (player 5 with
#   its own keys H / U ..., see mirror-pads.py alt), then into the race. Every wait is on a line of the mod's log, not a sleep.
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EMU="${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}"
L="$EMU/xdg/data/eden/sdmc/mk8dx-8p/log.txt"
E="bash $ROOT/emu/eden.sh"
N="${1:-5}"
G="${GAP:-0.7}"
seen() { local i; for i in $(seq 1 "${2:-120}"); do grep -a -q "$1" "$L" 2>/dev/null && return 0; sleep 0.5; done; return 1; }   # seen <regex> [half-seconds]
count() { grep -a -c "$1" "$L" 2>/dev/null || echo 0; }
key() { $E keys "$G" "$@"; }
# dual8: players 5-8 pick on the same screens, with their own A (Eden key h)
D=""; grep -a -q " dual8=1" "$L" 2>/dev/null && D=h
# L+R until the main menu (page 33, TitleTop: shown once L+R is accepted) is up: the title ignores input for a long while after boot, so keep pressing (up to ~8 minutes)
for i in $(seq 1 240); do
    grep -a -q "show page 33 " "$L" 2>/dev/null && break
    key q+e
    seen "show page 33 " 2 && break
    # Eden keeps the file's last write in its own buffer until the next one (2026-12-31): with the menu's lines all in one write, both sides waited
    # for good. Moving the cursor writes a line
    [ $((i % 3)) = 0 ] && key Down Up
done
grep -a -q "show page 33 " "$L" || { echo "never reached the main menu"; exit 1; }
sleep 2                                            # the menu ignores input while it fades in
key Down
for i in $(seq 3 "$N"); do key Right; done
key c
seen "show page 36 " 40; sleep 1
case "${MODE:-vs}" in                              # MODE=gp: Grand Prix, 50cc; MODE=battle: Balloon Battle
    gp) key c; sleep 3; key c ;;
    battle) key Down; key Down; sleep 1; key c; sleep 3; key c ;;
    *) key Down c ;;                               # VS Race
esac
seen "show page 46 " 60 || seen "show page 45 " 4
[ -n "${PICKS:-}" ] && { sleep "${PICKWAIT:-3}"; key $PICKS; sleep 3; }   # PICKS="2 3 3 ...": cursor moves on the character screen first (emu/solo-pads.py: a key per player)
key c c $D                                         # character (the default), confirmed by all four pads
[ -z "${BACK:-}" ] || for i in 1 2 3 4 5; do seen "show page 49 " 6 && break; key c $D; done
seen "show page 49 " 60; sleep 1
for w in ${BACK:-}; do                             # BACK="0 2": from the parts screen back to the characters with B and in again, after 0 s, then after 2 s
    n=$(count "show page 49 " | head -1); sleep "$w"; key x; sleep 3; $E shot "$EMU/shots/back${w}a.png" >/dev/null
    for i in 1 2 3 4 5 6; do key c $D; sleep 1; [ "$(count "show page 49 " | head -1)" -gt "$n" ] && break; done; sleep 1.5; $E shot "$EMU/shots/back${w}b.png" >/dev/null
done
# kart parts: A confirms one column (body, tire, glider) at a time: three presses (PARTS_MOVE="Down" changes the choice first)
for i in 1 2 3; do [ -n "${PARTS_MOVE:-}" ] && key $PARTS_MOVE; $E keys 1.5 c $D; done
for i in 1 2 3 4 5; do grep -a -q "show page 5[02] " "$L" && break; $E keys 1.5 c $D; done   # until the rules page (or round 2) is up
if [ -n "${RULES:-}" ]; then   # RULES="Up Up Left ...": keys on the rules page before going on (pictures before / after in $MK8P_EMU/shots/rules*.png)
    seen "show page 5[02] " 20; sleep 2; $E shot "$EMU/shots/rules0.png"
    key $RULES; sleep 1; $E shot "$EMU/shots/rules1.png"
fi
if [ "${2:-}" = "round2" ]; then
    seen "now drive the menu panels" 240
    sleep 1; [ -n "${R2_MOVE:-}" ] && key $R2_MOVE
    key h c                                        # player 5 (H = A, B = down, U = right ...) and the other pads confirm the character
    if [ -n "${R2_PARTS:-}" ]; then                # R2_PARTS="b|b b|b": body one down, tire two down, glider one down
        seen "show page 49 " 60; sleep 1
        IFS='|' read -ra PG <<< "$R2_PARTS"
        for g in "${PG[@]}"; do [ -n "$g" ] && key $g; key h c; done
    fi
    for i in 1 2 3 4 5 6; do tail -40 "$L" | grep -a -q "round 2 ended" && break; key h c; done
fi
if [ -n "${CUP:-}${COURSE:-}" ]; then              # CUP="Right Right": moves on the cup screen, COURSE="Right": inside the cup (VS race; default Mario Kart Stadium)
    for i in 1 2 3 4 5; do grep -a -q "show page 54 " "$L" && break; $E keys 2 c; done; sleep 2   # rules, items, then the cups
    [ -n "${CUP:-}" ] && key $CUP; key c; sleep 1.5; [ -n "${COURSE:-}" ] && key $COURSE
fi
for i in $(seq 1 16); do                           # rules, course, "Start Race?"
    key c; grep -a -q "menu asked for $N players\|race setup: mode .* $N players picked" "$L" && break
done
seen "menu asked for $N players\|race setup: mode .* $N players picked" 240
