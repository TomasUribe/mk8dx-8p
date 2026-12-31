#!/bin/bash
# The mod and its on/off app as a zip to unpack onto the SD card, ready to play with 5-8 players (configs/play-dual8.txt).
#   scripts/pack-release.sh [out.zip]      (run scripts/build.sh and scripts/build-app.sh first)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
V="$(sed -n 's/^#define MK8P_VERSION "\(.*\)"/\1/p' "$ROOT/mod/source/program/main.cpp")"
OUT="$(realpath -m "${1:-$ROOT/mk8dx-8p-$V.zip}")"
T="$(mktemp -d)"
trap 'rm -r "$T"' EXIT
X="$T/atmosphere/contents/0100152000022000/exefs"
mkdir -p "$X" "$T/mk8dx-8p" "$T/switch"
cp "$ROOT/mod/deploy/subsdk9" "$ROOT/mod/deploy/main.npdm" "$X/"
cp "$ROOT/app/mk8dx-8p.nro" "$T/switch/"
cp "$ROOT/configs/play-dual8.txt" "$T/mk8dx-8p/config.txt"
cp "$ROOT/configs/play-dual8.txt" "$T/mk8dx-8p/config.default.txt"   # the app's updater compares with it: what did the player change?
cp "$ROOT/LICENSE" "$T/mk8dx-8p/LICENSE.txt"
cat > "$T/mk8dx-8p/README.txt" <<EOT
mk8dx-8p $V: 5-8 player split screen for Mario Kart 8 Deluxe on the original Nintendo Switch.

You need: a Switch with Atmosphere, your own copy of the game, and its v23 update (v1507328). With any other version the mod does nothing.

1. Back up your save. Use emuMMC and stay offline: modified game code online is a ban risk.
2. Unpack this zip into the root of the SD card. (It replaces an existing mk8dx-8p/config.txt.)
3. Start the game: Multiplayer, 5 to 8 players.

On and off: the app "MK8DX 8 Players" in the homebrew menu. With the mod off the game starts unmodified.
Updates: press X in the app. It goes online only then, and keeps your settings.
Remove it: delete subsdk9 and main.npdm (or subsdk9.off and main.npdm.off) from atmosphere/contents/0100152000022000/exefs,
and switch/mk8dx-8p.nro.
Problems: mk8dx-8p/log.txt says what the mod did.

Source, settings and known limits: https://github.com/TomasUribe/mk8dx-8p
Licence: GPL-2.0. Unofficial fan project, not affiliated with Nintendo.
EOT
rm -f "$OUT"
(cd "$T" && python3 -I -m zipfile -c "$OUT" atmosphere mk8dx-8p switch)
python3 -I -m zipfile -l "$OUT"
