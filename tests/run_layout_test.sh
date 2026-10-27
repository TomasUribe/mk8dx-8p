#!/bin/bash
# Host-compile layout.hpp's tests.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
g++ -std=c++20 -Wall -Wextra -I"$ROOT/mod/source/program" -o "$T/layout_test" "$ROOT/tests/layout_test.cpp"
"$T/layout_test"
