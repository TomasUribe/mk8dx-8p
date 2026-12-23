#!/bin/bash
# The automatic console test as a zip to unpack onto the SD card (no PC script needed): the built mod, its config and the start mark.
#   scripts/pack-hwtest.sh [out.zip]      (run scripts/build.sh first)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$(realpath -m "${1:-$ROOT/mk8dx-8p-console-test.zip}")"
T="$(mktemp -d)"
trap 'rm -r "$T"' EXIT
X="$T/atmosphere/contents/0100152000022000/exefs"
mkdir -p "$X" "$T/mk8dx-8p"
cp "$ROOT/mod/deploy/subsdk9" "$ROOT/mod/deploy/main.npdm" "$X/"
cp "$ROOT/configs/hwtest.txt" "$T/mk8dx-8p/config.txt"
echo new > "$T/mk8dx-8p/hwtest-state.txt"
cat > "$T/mk8dx-8p/README-TEST.txt" <<'EOT'
Mario Kart 8 Deluxe, 8 players: automatic test. One controller is enough; the mod plays by itself.

1. Back up your MK8DX save. Use emuMMC and stay offline. Dock or charger connected.
2. Unpack this zip into the root of the SD card and overwrite. (If you already have your own mk8dx-8p/config.txt there, keep a copy: this
   one replaces it.)
3. Start the game (pick your user if asked), then put the controller down. Eight tests, about 25 minutes.
4. If the game crashes, or the picture stands still for more than 3 minutes: close the game and start it again.
   The test goes on by itself.
5. It is over when the main menu stays still for a minute and your own controller works.

Stop: hold + and - for 2 seconds. Run it again: start the game anew and hold + and - in the main menu.

Bring back every file in the mk8dx-8p folder that ends in .txt, and the newest files in atmosphere/crash_reports if it crashed.
The result is in hwtest-report.txt.

Take the mod off again: delete atmosphere/contents/0100152000022000/exefs/subsdk9 and main.npdm.
EOT
rm -f "$OUT"
(cd "$T" && python3 -I -m zipfile -c "$OUT" atmosphere mk8dx-8p)
python3 -I -m zipfile -l "$OUT"
