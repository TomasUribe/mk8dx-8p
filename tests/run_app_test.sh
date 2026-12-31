#!/bin/bash
# The on/off app's file switching on the PC, with the built mod (scripts/build.sh first).
#   tests/run_app_test.sh                  the checks
#   tests/run_app_test.sh shots <outdir>   also draws its screens there as .png (FONT=<ttf>)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
T="$(mktemp -d)"; trap 'rm -r "$T"' EXIT
# FreeType's headers come from devkitPro's image, the library is the PC's own
docker run --rm devkitpro/devkita64:latest tar -C /opt/devkitpro/portlibs/switch/include -c freetype2 | tar -C "$T" -x
build() { gcc -std=gnu11 -Wall -Wextra -Wno-missing-field-initializers "$@" -I"$T/freetype2" "$ROOT"/tests/app_test.c "$ROOT"/app/source/{files,draw,ui}.c -lm -l:libfreetype.so.6; }
build -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -o "$T/test"
mkdir "$T/sd"
"$T/test" files "$ROOT/mod/deploy/subsdk9" "$ROOT/mod/deploy/main.npdm" "$T/sd/" "$ROOT/configs/play-dual8.txt"
if [ "${1:-}" = shots ]; then
    build -O3 -o "$T/shot"; mkdir -p "$2"
    F="${FONT:-/usr/share/fonts/truetype/lato/Lato-Medium.ttf}"
    ASAN_OPTIONS=detect_leaks=0 "$T/test" shot "$F" "$T" >"$T/log" || { cat "$T/log"; exit 1; }; "$T/shot" shot "$F" "$T"
    python3 -I - "$T" "$2" <<'P'
import sys, glob, os
from PIL import Image
for f in glob.glob(sys.argv[1] + "/*.rgba"):
    d = open(f, "rb").read(); h = 720 if len(d) == 1280 * 720 * 4 else 1080
    Image.frombytes("RGBA", (h * 16 // 9, h), d).convert("RGB").save(os.path.join(sys.argv[2], os.path.basename(f)[:-5] + ".png"))
P
fi
