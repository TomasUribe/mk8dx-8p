#!/usr/bin/env python3
"""Make Eden's emulated pads 2..N copy the keyboard bindings of pad 1 (and mark them connected).

  emu/mirror-pads.py <qt-config.ini> <N>

Close Eden first (it rewrites its config on exit). With every pad bound to the same keys one key press acts
for all of them, so the menus (4 pads each picking a character) can be clicked through from the keyboard;
the pads 5..8 stay unconnected, so vpad58 drives those players.
"""
import re
import sys

path, n = sys.argv[1], int(sys.argv[2])
lines = open(path).read().split("\n")
src = {}
for i, l in enumerate(lines):
    m = re.match(r"player_0_((?:button|lstick|rstick)\w*)(\\default)?=(.*)", l)
    if m:
        src.setdefault(m.group(1), {})["default" if m.group(2) else "value"] = m.group(3)
done = 0
for i, l in enumerate(lines):
    m = re.match(r"player_([1-7])_((?:button|lstick|rstick)\w*)(\\default)?=", l)
    if m and int(m.group(1)) < n and m.group(2) in src:
        key = "default" if m.group(3) else "value"
        lines[i] = l.split("=", 1)[0] + "=" + src[m.group(2)][key]
        done += 1
    m = re.match(r"player_([1-7])_connected=(.*)", l)
    if m:
        lines[i] = "player_%s_connected=%s" % (m.group(1), "true" if int(m.group(1)) < n else "false")
    m = re.match(r"player_([1-7])_connected\\default=(.*)", l)
    if m:
        lines[i] = "player_%s_connected\\default=%s" % (m.group(1), "false" if int(m.group(1)) < n else "true")
open(path, "w").write("\n".join(lines))
print("copied %d binding lines; pads 1..%d connected" % (done, n))
