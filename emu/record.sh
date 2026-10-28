#!/bin/bash
# emu/record.sh <seconds> <out dir>   record the Eden window as numbered JPEG frames (about 60 a second) for tools/flicker.py
EMU="${MK8P_EMU:-/media/tomas/Crucial/dev/mk8dx-work/emu}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
W=$(python3 "$ROOT/emu/xtest.py" find "Mario Kart")
mkdir -p "$2"; rm -f "$2"/f*.jpg
timeout "$1" gst-launch-1.0 -q ximagesrc xid=$((W)) use-damage=false show-pointer=false ! video/x-raw,framerate=60/1 ! videoconvert ! jpegenc quality=85 ! multifilesink location="$2/f%05d.jpg" >/dev/null 2>&1
ls "$2" | wc -l
