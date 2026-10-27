#!/bin/bash
# Decompile main offsets from an analyzed project into a C file.
#   tools/ghidra/decompile.sh <ghidra dir> <jdk dir> <project dir> <project name> <out.c> <hex offset>...
set -eu
G=$1; JDK=$2; PD=$3; PN=$4; OUT=$5; shift 5
HERE="$(cd "$(dirname "$0")" && pwd)"
export JAVA_HOME="$JDK" PATH="$JDK/bin:$PATH" GHIDRA_HEADLESS_MAXMEM="${GHIDRA_HEADLESS_MAXMEM:-2G}"
"$G/support/analyzeHeadless" "$PD" "$PN" -process -noanalysis -readOnly \
    -scriptPath "$HERE" -postScript MK8Decompile.java "$OUT" "$@" > "$PD/decompile.out" 2>&1
