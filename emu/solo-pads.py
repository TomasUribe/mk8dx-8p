#!/usr/bin/env python3
"""Give each of Eden's eight pads a d-pad right key of its own (2-8; pad 1 keeps the arrows), pad 8 also up (9) and left (0), so every player can pick a different
character in the emulator. Everything else stays shared (mirror-pads.py). Close Eden first (it rewrites its settings on exit).

  emu/solo-pads.py on|off <qt-config.ini>
"""
import re
import sys

on, path = sys.argv[1] == "on", sys.argv[2]
s = open(path).read()


def bind(pad, button, own, shared):
    global s
    code = own if on else shared
    s = re.sub(r'(?m)^player_%d_%s=.*$' % (pad, button), 'player_%d_%s="engine:keyboard,code:%d,toggle:0"' % (pad, button, code), s)
    s = re.sub(r'(?m)^(player_%d_%s\\default)=.*$' % (pad, button), lambda m: m.group(1) + "=false", s)


for p in range(1, 8):   # pad 1 keeps the arrows (the menus)
    bind(p, "button_dright", ord("1") + p, 16777236 if p < 4 else ord("U"))
bind(7, "button_dup", ord("9"), ord("T"))
bind(7, "button_dleft", ord("0"), ord("Y"))
open(path, "w").write(s)
