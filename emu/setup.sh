#!/bin/bash
# Rebuild the Eden emulator setup from the user's own files (run once; safe to rerun, it skips what exists).
#   emu/setup.sh            everything on the work drive: $MK8P_EMU (default /media/tomas/Crucial/dev/mk8dx-work/emu)
# Steps: env.sh, Eden nightly AppImage (verified SHA-256), keys + firmware copies, nsz, NSZ -> NSP conversion.
# The update still has to be installed into Eden's NAND once (File > Install Files to NAND, see emu/README.md).
set -euo pipefail
EMU="${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}"
SRC="${MK8P_DUMP:-/media/tomas/Crucial/Games/ROMS/Switch/Mario Kart 8 Deluxe [NSZ]}"
KEYS="${MK8P_KEYS:-$HOME/Desktop}"
FW="${MK8P_FW:-$HOME/switch-update-23/off-card/firmware/22.5.0}"
URL=https://nightly.eden-emu.dev/v1792353251.de7e6e01d4/Eden-Linux-de7e6e01d4-amd64-gcc-standard.AppImage
SHA=7571b45e38b812e7f9b3e2e6a3f8302300583995c024cf194fd8aabbcfbd147f
APP="$EMU/run/Eden-Linux-de7e6e01d4-amd64-gcc-standard.AppImage"
mkdir -p "$EMU"/{run,games,nszwork,xdg/cache} "$EMU/xdg/data/eden/keys" "$EMU/xdg/config"

cat > "$EMU/env.sh" <<EOT
# source this before running Eden: everything it writes stays on the work drive
export XDG_DATA_HOME=$EMU/xdg/data
export XDG_CONFIG_HOME=$EMU/xdg/config
export XDG_CACHE_HOME=$EMU/xdg/cache
export DISABLE_AUTO_UPDATES=1
EOT

if [ ! -x "$APP" ] || [ "$(sha256sum "$APP" | cut -d' ' -f1)" != "$SHA" ]; then
    curl -sSL -o "$APP" "$URL"; chmod +x "$APP"
    [ "$(sha256sum "$APP" | cut -d' ' -f1)" = "$SHA" ] || { echo "AppImage hash mismatch"; exit 1; }
fi
cp -n "$KEYS/prod.keys" "$KEYS/title.keys" "$EMU/xdg/data/eden/keys/"
cp -n "$KEYS/prod.keys" "$KEYS/title.keys" "$EMU/nszwork/"
REG="$EMU/xdg/data/eden/nand/system/Contents/registered"
mkdir -p "$REG"; cp -n "$FW"/*.nca "$REG/"
echo "firmware NCAs: $(ls "$REG" | wc -l)"

[ -d "$EMU/run/pylib/nsz" ] || python3 -m pip install --quiet --target "$EMU/run/pylib" nsz
cd "$EMU/nszwork"
for f in "$SRC"/*.nsz; do
    case "$f" in *'[0100152000022000]'*) out=mk8dx-base.nsp ;; *'[0100152000022800]'*) out=mk8dx-update-v23.nsp ;; *) continue ;; esac
    [ -f "$EMU/games/$out" ] && continue
    rm -rf tmp; mkdir tmp
    PYTHONPATH="$EMU/run/pylib" python3 "$EMU/run/pylib/bin/nsz" -D "$f" -o tmp
    mv tmp/*.nsp "$EMU/games/$out"; rm -rf tmp
done
for f in "$EMU"/games/*.nsp; do PYTHONPATH="$EMU/run/pylib" python3 "$EMU/run/pylib/bin/nsz" -V "$f" 2>&1 | grep -E "VERIFIED|NSP SHA" | tail -2; done
ls -la "$EMU/games"
