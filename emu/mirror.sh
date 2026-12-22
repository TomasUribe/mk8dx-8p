#!/bin/bash
# The work drive is mounted read-only (an NTFS volume Windows left hibernated or dirty): make a writable emulator folder next to it.
#   eval "$(emu/mirror.sh [source emu dir] [new dir])"   prints `export MK8P_EMU=...`, which every emu/ script honours
# Settings, saves, keys and the shader cache are copies, the AppImage is extracted (~610 MB in all), games and NAND contents are links to the
# drive. run/<AppImage name> is a wrapper that starts Eden with emu/rofallback.c preloaded (Eden opens NAND files read-write). Nothing is
# written to the drive. An existing mirror is kept (REFRESH=1 makes it again).
set -euo pipefail
SRC="${1:-/media/tomas/Crucial/dev/mk8dx-work/emu}"
DST="${2:-$HOME/.cache/mk8dx-emu}"
[ -d "$SRC/games" ] || { echo "no emulator folder at $SRC" >&2; exit 1; }
if [ "${REFRESH:-0}" = 1 ] && [ -f "$DST/.mk8dx-mirror" ]; then rm -rf "$DST"; fi
if [ ! -f "$DST/.mk8dx-mirror" ]; then
    mkdir -p "$DST/xdg/data/eden"
    for d in games save-backup-2026-12-12 nvidia-595.99; do [ ! -e "$SRC/$d" ] || ln -sfn "$SRC/$d" "$DST/$d"; done
    cp -r "$SRC/xdg/config" "$SRC/xdg/cache" "$DST/xdg/"
    cp -r "$SRC/xdg/data/eden/keys" "$SRC/xdg/data/eden/load" "$DST/xdg/data/eden/"
    mkdir -p "$DST/xdg/data/eden/sdmc" "$DST/xdg/data/eden/log"
    for s in user/save system/save; do   # real saves (the game writes them)
        mkdir -p "$DST/xdg/data/eden/nand/$s"
        [ ! -d "$SRC/xdg/data/eden/nand/$s" ] || cp -r "$SRC/xdg/data/eden/nand/$s/." "$DST/xdg/data/eden/nand/$s/"
    done
    for s in user system; do ln -sfn "$SRC/xdg/data/eden/nand/$s/Contents" "$DST/xdg/data/eden/nand/$s/Contents"; done
    mkdir -p "$DST/run"
    IMG=$(ls "$SRC"/run/*.AppImage | head -1)
    ( cd "$DST/run" && "$IMG" --appimage-extract >/dev/null 2>&1 )
    X="$DST/run/AppDir/"
    gcc -shared -fPIC -O2 -o "${X}lib/rofallback.so" "$(dirname "$0")/rofallback.c" -ldl
    echo rofallback.so > "${X}.preload"   # the bundle's launcher (sharun) drops LD_PRELOAD but loads what this file names
    cat > "$DST/run/$(basename "$IMG")" <<W
#!/bin/bash
exec "${X}AppRun" "\$@"
W
    chmod +x "$DST/run/$(basename "$IMG")"
    chmod -R u+w "$DST/xdg/config" "$DST/xdg/cache" "$DST/xdg/data/eden/keys" "$DST/xdg/data/eden/load" "$DST"/xdg/data/eden/nand/*/save
    grep -rl "$SRC" "$DST/xdg/config" 2>/dev/null | while read -r f; do sed -i "s|$SRC|$DST|g" "$f"; done
    sed "s|$SRC|$DST|g" "$SRC/env.sh" > "$DST/env.sh"
    touch "$DST/.mk8dx-mirror"
fi
echo "export MK8P_EMU=$DST"
