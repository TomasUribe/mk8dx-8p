#!/bin/bash
# Host-compile npad_layout.hpp's tests.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
g++ -std=c++20 -Wall -Wextra -I"$ROOT/mod/source/program" -o "$T/npad_test" "$ROOT/tests/npad_test.cpp"
"$T/npad_test"
