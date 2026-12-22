#!/usr/bin/env python3
"""emu/padtypes.py <qt-config.ini> <type of pad 1> ... <type of pad 8>: 0 Pro Controller, 1 Joy-Con pair, 2 left / 3 right Joy-Con held sideways.
Run it while Eden is closed; all 0 puts everything back. The keys of A, B, Plus, L and R also press what stands for them on a sideways Joy-Con
(left: Down, Left, Minus, SL, SR; right: X, A, Plus, SL, SR), so emu/menu.sh works with any mix (keep pad 1 at 0: it moves the cursors)."""
import os
import re
import sys

path, types = sys.argv[1], [int(t) for t in sys.argv[2:10]]
assert len(types) == 8 and all(0 <= t <= 3 for t in types)
lines = open(path).read().split("\n")
at = {m.group(1): i for i, l in enumerate(lines) if (m := re.match(r"(player_[0-7]_\w+)=", l))}
saved = dict(l.split("=", 1) for l in open(path + ".pads").read().split("\n")) if os.path.exists(path + ".pads") else {}


def get(p, b):
    return saved.get(f"player_{p}_{b}", lines[at[f"player_{p}_{b}"]].split("=", 1)[1])


out = {}
for p, t in enumerate(types):
    for b in ("ddown", "dleft", "minus", "slleft", "srleft", "x", "a", "slright", "srright"):
        out[f"player_{p}_button_{b}"] = get(p, "button_" + b)
    turned = {2: {"ddown": "a", "dleft": "b", "minus": "plus", "slleft": "l", "srleft": "r"}, 3: {"x": "a", "a": "b", "slright": "l", "srright": "r"}}
    for b, of in turned.get(t, {}).items():
        out[f"player_{p}_button_{b}"] = get(p, "button_" + of)
    lines[at[f"player_{p}_type"]] = f"player_{p}_type={t}"
    if f"player_{p}_type\\default=true" in lines:
        lines[lines.index(f"player_{p}_type\\default=true")] = f"player_{p}_type\\default={'true' if t == 0 else 'false'}"
    elif f"player_{p}_type\\default=false" in lines and t == 0:
        lines[lines.index(f"player_{p}_type\\default=false")] = f"player_{p}_type\\default=true"
keep = {k: saved.get(k, lines[at[k]].split("=", 1)[1]) for k in out}
for k, v in out.items():
    lines[at[k]] = f"{k}={v}"
open(path + ".pads", "w").write("\n".join(f"{k}={v}" for k, v in keep.items()))
open(path, "w").write("\n".join(lines))
