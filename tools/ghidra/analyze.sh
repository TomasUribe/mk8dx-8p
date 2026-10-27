#!/bin/bash
# Import + analyze an ELF from nso2elf.py into a headless Ghidra project, with a memory watchdog.
#   tools/ghidra/analyze.sh <ghidra dir> <jdk dir> <project dir> <project name> <elf>
set -u
G=$1; JDK=$2; PD=$3; PN=$4; ELF=$5
HERE="$(cd "$(dirname "$0")" && pwd)"
export JAVA_HOME="$JDK" PATH="$JDK/bin:$PATH" GHIDRA_HEADLESS_MAXMEM="${GHIDRA_HEADLESS_MAXMEM:-2G}"
mkdir -p "$PD"
"$G/support/analyzeHeadless" "$PD" "$PN" -import "$ELF" -overwrite \
    -scriptPath "$HERE" -preScript MK8PreAnalysis.java -analysisTimeoutPerFile 10800 \
    -log "$PD/analyze.log" > "$PD/analyze.out" 2>&1 &
PID=$!
# watchdog: stop Ghidra if the machine runs low on memory (protects the desktop session)
while kill -0 $PID 2>/dev/null; do
    avail=$(awk '/MemAvailable/ {print int($2/1024)}' /proc/meminfo)
    if [ "$avail" -lt 350 ]; then
        echo "watchdog: MemAvailable ${avail} MB, stopping Ghidra" | tee -a "$PD/analyze.out"
        pkill -TERM -P $PID; kill -TERM $PID
        sleep 5; pkill -KILL -f "Ghidra-Headless" 2>/dev/null
        exit 2
    fi
    sleep 5
done
wait $PID
echo "analyzeHeadless exit $?" | tee -a "$PD/analyze.out"
