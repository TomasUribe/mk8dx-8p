#!/bin/bash
# Host-compile picks.cpp against stub headers and run the parser tests.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
cp "$ROOT/mod/source/program/picks.cpp" "$ROOT/mod/source/program/picks.hpp" "$ROOT/tests/picks_test.cpp" "$T/"
cat > "$T/common.hpp" <<'H'
#pragma once
#include <cstddef>
#include <cstdint>
using s32 = int32_t; using u32 = uint32_t; using u64 = uint64_t; using u16 = uint16_t; using u8 = uint8_t; using f32 = float;
H
printf '#pragma once\n#include <cstdio>\n#define LOG(...) (std::printf(__VA_ARGS__), std::printf("\\n"))\n' > "$T/sd_log.hpp"
printf '#pragma once\n' > "$T/lib.hpp"
g++ -std=c++20 -Wall -Wextra -I"$T" -o "$T/picks_test" "$T/picks.cpp" "$T/picks_test.cpp"
"$T/picks_test"
