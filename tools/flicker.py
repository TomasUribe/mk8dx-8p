#!/usr/bin/env python3
"""Measure flicker in a frame sequence of the emulator window (JPEG frames from emu/record.sh).

  tools/flicker.py <frame dir> [players]

Per grid cell: the mean absolute change from one frame to the next. A steady, correctly shared view changes little between
frames; a cell that briefly shows another player's picture (or a black / blank frame) makes a spike. Prints, per cell, the
median change, the number of spike frames (change > 4x median and > 12 grey levels) and the longest run of identical frames.
Also reports how often P_a's cell equals P_b's cell of the shared pair (cell p and cell p+4 hold the same picture = the shared
slot is drawing the wrong player into one of them).
"""
import sys
from pathlib import Path

import cv2
import numpy as np

d = Path(sys.argv[1])
players = int(sys.argv[2]) if len(sys.argv) > 2 else 5
files = sorted(d.glob("f*.jpg"))
if len(files) < 10:
    sys.exit("no frames")
im = cv2.imread(str(files[0]))
H, W = im.shape[:2]
# game area inside the Eden window: below the 22 px menu bar and above the 24 px status bar, 16:9 letterboxed
gy0, gy1 = 22, H - 24
gw = min(W, int((gy1 - gy0) * 16 / 9))
gh = int(gw * 9 / 16)
gy0 = gy0 + ((gy1 - gy0) - gh) // 2
gy1 = gy0 + gh
gx0 = (W - gw) // 2
cols = 3 if players <= 6 else 4
cw, ch = 1.0 / cols, 0.5
cells = []
for p in range(players):
    row, col = divmod(p, cols)
    indent = cw * 0.5 * (2 * cols - players) if row == 1 and players < 2 * cols else 0.0
    x0 = indent + cw * col
    cells.append((x0, row * 0.5, x0 + cw, row * 0.5 + 0.5))


def crop(g, c):
    x0, y0, x1, y1 = c
    mx, my = 0.12 * (x1 - x0), 0.12 * (y1 - y0)   # skip the borders and dividers
    return g[int(gh * (y0 + my)):int(gh * (y1 - my)), int(gw * (x0 + mx)):int(gw * (x1 - mx))]


prev = None
events = [[] for _ in cells]   # (frame, crop) at every update of a cell
diff = [[] for _ in cells]
same = []
for f in files:
    img = cv2.imread(str(f))
    g = cv2.cvtColor(cv2.resize(img[gy0:gy1, gx0:gx0 + gw], (gw // 4, gh // 4), interpolation=cv2.INTER_AREA), cv2.COLOR_BGR2GRAY).astype(np.int16)
    gh_, gw_ = g.shape
    crops = []
    for c in cells:
        x0, y0, x1, y1 = c
        mx, my = 0.12 * (x1 - x0), 0.12 * (y1 - y0)
        crops.append(g[int(gh_ * (y0 + my)):int(gh_ * (y1 - my)), int(gw_ * (x0 + mx)):int(gw_ * (x1 - mx))])
    if prev is not None:
        for i, (a, b) in enumerate(zip(crops, prev)):
            dv = float(np.abs(a - b).mean())
            diff[i].append(dv)
            if dv > 0.05:
                events[i].append(a)
    else:
        for i, a in enumerate(crops):
            events[i].append(a)
    prev = crops
print("%d frames, %d cells (%dx%d window)" % (len(files), len(cells), W, H))
for i, dd in enumerate(diff):
    a = np.array(dd)
    med = float(np.median(a))
    spikes = int(((a > 4 * max(med, 1.0)) & (a > 12)).sum())
    zero = 0
    run = best = 0
    for v in a:
        run = run + 1 if v < 0.05 else 0
        best = max(best, run)
    print("cell P%d: median change %.2f, spikes %d (%.1f/s), still frames %d%%, longest still run %d frames" % (
        i + 1, med, spikes, spikes * 60.0 / len(a), int(100 * (a < 0.05).mean()), best))
print("blips: a cell jumps to a very different picture for one update and comes back (another player's view flashing in)")
secs = len(files) / 60.0
for i, ev in enumerate(events):
    blips = 0
    for k in range(1, len(ev) - 1):
        d1 = float(np.abs(ev[k] - ev[k - 1]).mean())
        d2 = float(np.abs(ev[k + 1] - ev[k]).mean())
        d3 = float(np.abs(ev[k + 1] - ev[k - 1]).mean())
        if min(d1, d2) > 6 and d3 < 0.4 * min(d1, d2):
            blips += 1
    print("cell P%d: %.1f updates/s, %d blips (%.1f/s)" % (i + 1, len(ev) / secs, blips, blips / secs))
# one-line summary per shared pair (cell v and cell v+4 time-share slot v)
def big(ev):
    return sum(1 for k in range(1, len(ev)) if float(np.abs(ev[k] - ev[k - 1]).mean()) > 8)


def blips(ev):
    n = 0
    for k in range(1, len(ev) - 1):
        a, b, c = (float(np.abs(ev[k] - ev[k - 1]).mean()), float(np.abs(ev[k + 1] - ev[k]).mean()), float(np.abs(ev[k + 1] - ev[k - 1]).mean()))
        if min(a, b) > 6 and c < 0.4 * min(a, b):
            n += 1
    return n


parts = []
for v in range(max(players - 4, 0)):
    parts.append("P%d/P%d: wrong %.1f/%.1f per s, pictures %.1f/%.1f per s" % (
        v + 1, v + 5, blips(events[v]) / secs, blips(events[v + 4]) / secs, big(events[v]) / secs, big(events[v + 4]) / secs))
print("SUMMARY " + " | ".join(parts))
