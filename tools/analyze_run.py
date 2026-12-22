#!/usr/bin/env python3
"""Summarise a hardware run in one command.

  tools/analyze_run.py hardware-runs/<run dir> [capture.mp4 [players]]

Reads <run dir>/log.txt (and config.txt, bisect-results.txt if present): version, flags, how far each race
got (loading hang or racing), hud58 / grid58 / load guard / bisect lines, button presses. With a capture
(needs opencv-python) it also measures, per grid cell, how often the picture changes, and flags frozen
stretches, using the same cell maths as mod/source/program/layout.hpp for the player count in the log.
Not a verdict, just the facts to read first.
"""
import re
import sys
from pathlib import Path


def cells(players):
    """Cell rects (x0, y0, x1, y1) as fractions of the screen, y down, for players 1..N (layout.hpp, y flipped)."""
    if players <= 4:   # the stock 2 x 2 split (also 1-3 players use its cells)
        return [((p % 2) * 0.5, (p // 2) * 0.5, (p % 2) * 0.5 + 0.5, (p // 2) * 0.5 + 0.5) for p in range(max(players, 1))]
    cols = 3 if players <= 6 else 4
    cw = 1.0 / cols
    out = []
    for p in range(players):
        row, col = divmod(p, cols)
        indent = cw * 0.5 * (2 * cols - players) if row == 1 and players < 2 * cols else 0.0
        x0 = indent + cw * col
        out.append((x0, row * 0.5, x0 + cw, row * 0.5 + 0.5))
    return out


def read(path):
    p = Path(path)
    return p.read_text(errors="replace").splitlines() if p.exists() else []


def summarise_log(run):
    log = read(run / "log.txt")
    print("== log (%d lines)" % len(log))
    if not log:
        print("   no log.txt")
        return None
    text = "\n".join(log)
    m = re.search(r"mk8dx-8p (\S+) loaded", text)
    print("   version:", m.group(1) if m else "?")
    # one or more lines (the mod splits a long list)
    words = " ".join(re.findall(r"config (?:read|missing[^:]*): ?(.*)", text)).split()
    if words:
        print("   flags on:", " ".join(w.split("=")[0] for w in words if w.endswith("=1")))
    for pat in ("loadguard:", "bisect", "grid58:", "hud58:", "picks: random", "drive58: player . has no controller"):
        hits = [l for l in log if re.search(pat, l)]
        if hits:
            print("   %s %d line(s), first: %s" % (pat, len(hits), hits[0][:150]))
            if len(hits) > 1:
                print("      last: %s" % hits[-1][:150])
    races = [(i, l) for i, l in enumerate(log) if "race: KartDirector" in l]
    players = 0
    for i, l in races:
        m = re.search(r"(\d+) karts \(menu asked for (\d+) players\)", l)
        if m:
            players = max(players, int(m.group(2)))
    print("   races started: %d (largest menu player count %d)" % (len(races), players))
    # a 5+ player load that never reached a race: the last hud58 'page' line is not followed by a race line
    last_hud = max((i for i, l in enumerate(log) if "hud58: player" in l and "HUD page" in l), default=-1)
    last_race = max((i for i, l in races if re.search(r"menu asked for [5-8]", l)), default=-1)
    if last_hud > last_race:
        print("   !! the last 5-8 player load stopped after hud58 opened its page (no race line after it): a load hang")
        print("      last lines:")
        for l in log[-4:]:
            print("        " + l[:140])
    presses = [l for l in log if "pressed" in l]
    if presses:
        print("   Plus/Minus presses: %d" % len(presses))
    for name in ("bisect-results.txt", "config.txt"):
        extra = read(run / name)
        if extra:
            print("== %s" % name)
            shown = [l for l in extra if not l.startswith("#")] if name == "config.txt" else extra
            print("   " + (" ".join(shown) if name == "config.txt" else "\n   ".join(l[:200] for l in shown[:20])))
    return players


def summarise_video(video, players):
    try:
        import cv2
        import numpy as np
    except ImportError:
        print("== video: needs opencv-python and numpy")
        return
    cap = cv2.VideoCapture(str(video), cv2.CAP_FFMPEG)   # the GStreamer backend chokes on spaces in the path
    if not cap.isOpened():
        cap = cv2.VideoCapture(str(video))
    fps = cap.get(cv2.CAP_PROP_FPS) or 60.0
    w = int(cap.get(cv2.CAP_PROP_FRAME_WIDTH))
    h = int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))
    if len(sys.argv) > 3:
        players = int(sys.argv[3])   # tools/analyze_run.py <run> <capture> <players>: e.g. 4 for a stock 4-player race
    players = players if 1 <= players <= 8 else 5
    rects = cells(players)
    print("== video %s: %dx%d at %.1f fps, assuming %d players (%d cells)" % (Path(video).name, w, h, fps, players, len(rects)))
    prev = None
    changed = []
    n = 0
    while True:
        ok, f = cap.read()
        if not ok:
            break
        g = cv2.cvtColor(cv2.resize(f, (w // 4, h // 4), interpolation=cv2.INTER_AREA), cv2.COLOR_BGR2GRAY).astype("int16")
        gh, gw = g.shape
        crops = []
        for (x0, y0, x1, y1) in rects:
            cx0, cx1 = int(gw * (x0 + 0.1 * (x1 - x0))), int(gw * (x1 - 0.1 * (x1 - x0)))
            cy0, cy1 = int(gh * (y0 + 0.15 * (y1 - y0))), int(gh * (y1 - 0.15 * (y1 - y0)))
            crops.append(g[cy0:cy1, cx0:cx1])
        if prev is not None:
            changed.append([float(np.abs(a - b).mean()) > 0.05 for a, b in zip(crops, prev)])
        prev = crops
        n += 1
    cap.release()
    if not changed:
        print("   no frames")
        return
    arr = np.array(changed)
    per_sec = int(round(fps))
    secs = len(arr) // per_sec
    print("   per second, frames with a new picture per cell (P1..P%d, ~%d frames a second); '.' = frozen" % (players, per_sec))
    frozen_runs = [[] for _ in range(players)]
    cur = [None] * players
    for s in range(secs):
        seg = arr[s * per_sec:(s + 1) * per_sec].sum(axis=0)
        row = ["%2d" % v if v else " ." for v in seg]
        print("   %3ds %s" % (s, " ".join(row)))
        for p in range(players):
            if seg[p] == 0 and arr[:, p].any():
                if cur[p] is None:
                    cur[p] = s
            else:
                if cur[p] is not None and s - cur[p] >= 3:
                    frozen_runs[p].append((cur[p], s))
                cur[p] = None
    for p in range(players):
        if cur[p] is not None and secs - cur[p] >= 3:
            frozen_runs[p].append((cur[p], secs))
        if frozen_runs[p]:
            print("   P%d frozen for >=3 s at: %s" % (p + 1, ", ".join("%d-%ds" % r for r in frozen_runs[p])))


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    run = Path(sys.argv[1])
    players = summarise_log(run) or 0
    if len(sys.argv) > 2:
        summarise_video(sys.argv[2], players)
    return 0


if __name__ == "__main__":
    sys.exit(main())
