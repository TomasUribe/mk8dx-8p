#!/bin/bash
# Decompile all functions in a main-offset range into one C file.
#   tools/ghidra/decompile-range.sh <ghidra dir> <jdk dir> <project dir> <project name> <out.c> <hex start> <hex end>
set -eu
G=$1; JDK=$2; PD=$3; PN=$4; OUT=$5; START=$6; END=$7
HERE="$(cd "$(dirname "$0")" && pwd)"
export JAVA_HOME="$JDK" PATH="$JDK/bin:$PATH" GHIDRA_HEADLESS_MAXMEM="${GHIDRA_HEADLESS_MAXMEM:-2G}"
"$G/support/analyzeHeadless" "$PD" "$PN" -process -noanalysis -readOnly \
    -scriptPath "$HERE" -postScript MK8DecompileRange.java "$OUT" "$START" "$END" > "$PD/decompile-range.out" 2>&1
grep -o "decompiled [0-9]* functions" "$PD/decompile-range.out" || tail -5 "$PD/decompile-range.out"
