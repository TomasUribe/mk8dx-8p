#!/usr/bin/env python3
"""Per race frame: gsys flag word (X), renderer 0 / 1 flags (Y / Z), slot 0 layer state (V), the pairing clock and
shown-frame count, from frametrace windows in a log (0.9.10+):  tools/frametrace_flags.py <log.txt> [window]

Looks for a flag bit that alternates every frame (the game's every-other-frame rhythm) and prints which bits
change and how often, so a CPU-visible signal for the capture frame can be found.
"""
import re
import sys

lines = open(sys.argv[1], errors="replace").read().splitlines()
want = int(sys.argv[2]) if len(sys.argv) > 2 else None
wins = {}
for l in lines:
    m = re.search(r"\] +ft(\d+) (.*)", l)
    if not m:
        continue
    for tok in m.group(2).split():
        t = re.match(r"(\d+)([A-Za-z])(\d+):(-?\d+)/(-?\d+)/(\d+)", tok)
        if t:
            us, ev, th, f, d, v = t.groups()
            wins.setdefault(int(m.group(1)), []).append((ev, int(f), int(d), int(v)))
if not wins:
    print("no frametrace windows in the log")
    sys.exit(1)
for w, evs in sorted(wins.items()):
    if want is not None and w != want:
        continue
    frames, cur = [], None
    for ev, f, d, v in evs:
        if ev == "R":
            if cur:
                frames.append(cur)
            cur = {"clock": f, "shown": d}
        elif cur is not None and ev in "XYZV" and ev not in cur:
            cur[ev] = v
    if cur:
        frames.append(cur)
    print("window %d: %d frames" % (w, len(frames)))
    for key, name in (("X", "sys+0x1B8"), ("Y", "renderer0+0xCB0"), ("Z", "renderer1+0xCB0"), ("V", "slot0 layer")):
        vals = [fr[key] for fr in frames if key in fr]
        if len(vals) < 4:
            continue
        flips = {}
        for bit in range(16):
            ch = sum(1 for a, b in zip(vals, vals[1:]) if (a >> bit) & 1 != (b >> bit) & 1)
            if ch:
                flips[bit] = ch
        every_other = [b for b, c in flips.items() if c >= len(vals) - 2]
        print("  %-16s %s%s" % (name, " ".join("%04x" % v for v in vals[:16]) + (" ..." if len(vals) > 16 else ""),
              "   bits changing: " + ",".join("0x%x(%d)" % (1 << b, c) for b, c in flips.items()) if flips else "   (constant)"))
        if every_other:
            print("    -> bit(s) %s change on (nearly) every frame: candidate for the every-other-frame rhythm" %
                  ", ".join("0x%x" % (1 << b) for b in every_other))
