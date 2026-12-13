#!/usr/bin/env python3
"""Wait for a guest crash in Eden and dump it: tools/gdbcrash.py [port] [regs to dump memory at, e.g. "19,0,1,2"]

Connects to Eden's GDB stub (use_gdbstub=true AND use_gdbstub\\default=false; GDB_WAIT seconds to keep trying), lets the game
run and waits for the next stop the stub reports by itself (an exception, e.g. dynarmic's "Cannot execute instruction at unmapped
address"). Prints the stopped thread's registers, its frame-pointer chain and 0x100 bytes of memory at each listed register (and
at that register - 0x40), then detaches. Addresses are absolute (subtract main's base from the mod log's "main loaded at").
"""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gdbwatch_rsp import Rsp  # noqa: E402

port = int(sys.argv[1]) if len(sys.argv) > 1 else 6543
regs_at = [int(x) for x in (sys.argv[2] if len(sys.argv) > 2 else "19,0,1,2,20,21").split(",")]

r = Rsp(port)
r.s.sendall(b"+")
print("connected; stop reason:", r.cmd("?")[:40], flush=True)
r.send("c")
print("running; waiting for a crash", flush=True)
stop = r.recv()
print("stop:", stop[:120], flush=True)
m = re.search(r"thread:([0-9a-fA-F]+);", stop)
if m:
    r.cmd("Hg" + m.group(1))
g = r.cmd("g")
x = struct.unpack("<33Q", bytes.fromhex(g[:33 * 16]))
for i in range(0, 31, 4):
    print("  " + "  ".join("x%-2d %016x" % (j, x[j]) for j in range(i, min(i + 4, 31))), flush=True)
print("  sp %016x pc %016x" % (x[31], x[32]), flush=True)
fp = x[29]
chain = []
for _ in range(16):
    if fp == 0:
        break
    mem = r.cmd("m%x,10" % fp)
    if len(mem) < 32 or mem.startswith("E"):
        break
    nfp, ra = struct.unpack("<QQ", bytes.fromhex(mem[:32]))
    chain.append("%x" % ra)
    fp = nfp
print("frames:", " < ".join(chain), flush=True)
for reg in regs_at:
    a = x[reg]
    for base in (a - 0x40, a):
        mem = r.cmd("m%x,100" % base)
        if mem.startswith("E") or not mem:
            print("x%d-%s %x: unreadable" % (reg, "40" if base != a else "0", base), flush=True)
            continue
        words = struct.unpack("<%dQ" % (len(mem) // 16), bytes.fromhex(mem[:len(mem) // 16 * 16]))
        print("x%d%s %x:" % (reg, "-40" if base != a else "", base), " ".join("%x" % w for w in words), flush=True)
r.send("D")
print("detached", flush=True)
