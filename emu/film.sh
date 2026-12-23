#!/bin/bash
# emu/film.sh <out.mkv>   film the Eden window with its sound until stopped (kill -INT <pid>): H.264 + FLAC, 60 fps (bitrate = the cap, 2 Mbit/s unless given), light enough to run
# next to the emulator. The sound comes from a silent output of its own ("mk8rec", made here if missing), so the speakers stay as they are.
OUT="${1:?output .mkv}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
pactl list short sinks | grep -q mk8rec || pactl load-module module-null-sink sink_name=mk8rec sink_properties=device.description=mk8rec >/dev/null
W=$(python3 "$ROOT/emu/xtest.py" find "Mario Kart"); [ -n "$W" ] || W=$(python3 "$ROOT/emu/xtest.py" find "Eden")
[ -n "$W" ] || { echo "no Eden window"; exit 1; }
for i in $(pactl list sink-inputs | awk '/Sink Input/{sub("#","",$3); i=$3} /application.name = "Eden"/{print i}'); do pactl move-sink-input "$i" mk8rec; done
exec gst-launch-1.0 -e -q matroskamux name=m ! filesink location="$OUT" \
    ximagesrc xid=$((W)) use-damage=false show-pointer=false ! video/x-raw,framerate=60/1 ! queue max-size-time=3000000000 max-size-bytes=0 max-size-buffers=0 ! videoconvert n-threads=4 \
    ! video/x-raw,format=I420 ! x264enc speed-preset=ultrafast tune=zerolatency pass=qual quantizer=20 bitrate=24000 threads=6 key-int-max=120 ! queue ! m. \
    pulsesrc device=mk8rec.monitor ! audio/x-raw,rate=48000,channels=2 ! queue max-size-time=3000000000 ! audioconvert ! flacenc ! queue ! m.
