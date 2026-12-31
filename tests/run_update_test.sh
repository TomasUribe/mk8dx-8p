#!/bin/bash
# The app's updater on the PC, with a release zip (scripts/pack-release.sh).
#   tests/run_update_test.sh <release.zip>     the checks; NET=<installed version>: also asks GitHub and downloads
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; ZIP="$(realpath "$1")"
T="$(mktemp -d)"; trap 'rm -r "$T"' EXIT
mkdir -p "$T/inc" "$T/new" "$T/old" "$T/sd"
docker run --rm devkitpro/devkita64:latest tar -C /opt/devkitpro/portlibs/switch/include -c curl jansson.h jansson_config.h | tar -C "$T/inc" -x
python3 -I -m zipfile -e "$ZIP" "$T/new"
E="$T/new/atmosphere/contents/0100152000022000/exefs"
V="$(unzip -p "$ZIP" mk8dx-8p/README.txt | sed -n '1s/^mk8dx-8p \([^:]*\):.*/\1/p')"
cp "$E"/* "$T/old/"; echo older >> "$T/old/subsdk9"; echo older >> "$T/old/main.npdm"
gcc -std=gnu11 -Wall -Wextra -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -DAPP_VERSION='"test"' -Wl,--wrap=rename,--wrap=remove -I"$T/inc" -o "$T/test" \
    "$ROOT"/tests/update_test.c "$ROOT"/app/source/{update,files,net}.c -lz -l:libjansson.so.4 -l:libcurl.so.4
"$T/test" "$ZIP" "$V" "$T/sd/"
if [ -n "${NET:-}" ]; then "$T/test" net "$NET"; fi
