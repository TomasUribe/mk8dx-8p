#!/bin/bash
# Build the mod in devkitPro's Docker image. Output: mod/deploy/{subsdk9,main.npdm}
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
docker run --rm -u "$(id -u):$(id -g)" -v "$ROOT/mod:/src" -w /src devkitpro/devkita64:latest \
    bash -o pipefail -c 'make -j8 2>&1 | { grep -vE "^(Failed to get|cache.s|svc.s|inline_asm.s|crt0.s|header.s)" || true; }'   # fails when make does
ls -la "$ROOT/mod/deploy"
