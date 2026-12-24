#!/bin/bash
# Build the homebrew app that switches the mod on and off, in devkitPro's Docker image. Output: app/mk8dx-8p.nro (needs app/icon.jpg)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
V="$(sed -n 's/^#define MK8P_VERSION "\(.*\)"/\1/p' "$ROOT/mod/source/program/main.cpp")"
docker run --rm -u "$(id -u):$(id -g)" -e APP_VERSION="$V" -v "$ROOT/app:/src" -w /src devkitpro/devkita64:latest bash -lc 'make clean >/dev/null; make -j8'
ls -la "$ROOT/app/mk8dx-8p.nro"
