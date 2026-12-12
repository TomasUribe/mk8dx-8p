#!/usr/bin/env python3
"""Who writes this word? A GDB write watchpoint through Eden's GDB stub.

  tools/gdbwatch.py <trigger file> [port] [hits]

Connects to the stub (Eden: use_gdbstub=true AND use_gdbstub\\default=false, port 6543; GDB_WAIT seconds to keep trying), lets the
game run, waits until <trigger file> exists and holds a hex address (e.g. from the mod's log), then sets a 4-byte write watchpoint
(Z2) there and continues. Each time it fires it prints the stopped thread's pc, lr, x0..x8 and frame-pointer chain (absolute
addresses: subtract main's base from the log's "main loaded at"), up to [hits] times, then removes the watchpoint and detaches.
"""
import os
import re
import socket
import struct
import sys
import time

trigger = sys.argv[1]
port = int(sys.argv[2]) if len(sys.argv) > 2 else 6543
hits = int(sys.argv[3]) if len(sys.argv) > 3 else 3


def checksum(data):
    return sum(data) & 0xFF


class Rsp:
    def __init__(self, port):
        for _ in range(int(os.environ.get("GDB_WAIT", "600"))):
            try:
                self.s = socket.create_connection(("127.0.0.1", port), timeout=5)
                break
            except OSError:
                time.sleep(1)
        else:
            raise SystemExit("no gdb stub")
        self.s.settimeout(None)
        self.buf = b""

    def send(self, pkt):
        data = pkt.encode()
        self.s.sendall(b"$" + data + b"#" + b"%02x" % checksum(data))

    def recv(self):
        while True:
            i = self.buf.find(b"$")
            if i >= 0:
                j = self.buf.find(b"#", i)
                if j >= 0 and len(self.buf) >= j + 3:
                    pkt = self.buf[i + 1:j]
                    self.buf = self.buf[j + 3:]
                    self.s.sendall(b"+")
                    return pkt.decode(errors="replace")
            chunk = self.s.recv(65536)
            if not chunk:
                raise SystemExit("stub closed")
            self.buf += chunk

    def cmd(self, pkt):
        self.send(pkt)
        return self.recv()


def dump(r, stop):
    m = re.search(r"thread:([0-9a-fA-F]+);", stop)
    if m:
        r.cmd("Hg" + m.group(1))
    regs = r.cmd("g")
    if regs.startswith("E") or len(regs) < 34 * 16:
        print("  no registers:", regs[:40], flush=True)
        return
    x = struct.unpack("<33Q", bytes.fromhex(regs[:33 * 16]))
    pc, lr, fp = x[32], x[30], x[29]
    chain = []
    for _ in range(12):
        if fp == 0:
            break
        mem = r.cmd("m%x,10" % fp)
        if len(mem) < 32 or mem.startswith("E"):
            break
        nfp, ra = struct.unpack("<QQ", bytes.fromhex(mem[:32]))
        chain.append("%x" % ra)
        fp = nfp
    print("hit: pc %x lr %x | %s" % (pc, lr, " < ".join(chain)), flush=True)
    print("  x0..x8:", " ".join("%x" % v for v in x[:9]), flush=True)


r = Rsp(port)
r.s.sendall(b"+")
print("connected; stop reason:", r.cmd("?")[:40], flush=True)
r.send("c")
print("running; waiting for", trigger, flush=True)
addr = None
while addr is None:
    if os.path.exists(trigger):
        txt = open(trigger, errors="replace").read()
        rx = os.environ.get("WATCH_REGEX")   # trigger = a log; the last match's group 1 (hex) + WATCH_OFF is the address
        if rx:
            found = re.findall(rx, txt)
            if found:
                addr = int(found[-1], 16) + int(os.environ.get("WATCH_OFF", "0"), 16)
        elif txt.strip():
            addr = int(txt.strip(), 16)
    time.sleep(1)
r.s.sendall(b"\x03")
print("interrupted:", r.recv()[:60], flush=True)
length = int(os.environ.get("WATCH_LEN", "8"))
kind = os.environ.get("WATCH_KIND", "2")   # 2 write, 3 read, 4 access
addr &= ~(length - 1)   # Eden's stub refused a 4-byte watch at an address that is not 8-aligned (E01)
reply = r.cmd("Z%s,%x,%x" % (kind, addr, length))
print("watch %x len %d:" % (addr, length), reply, flush=True)
if reply.startswith("E"):   # refused (wrong / unmapped address): let the game run on
    r.send("D")
    print("detached", flush=True)
    sys.exit(1)
for n in range(hits):
    r.send("c")
    stop = r.recv()
    print("stop %d: %s" % (n, stop[:80]), flush=True)
    dump(r, stop)
    # step past the store: without this the stub reports the same stop again
    r.cmd("z%s,%x,%x" % (kind, addr, length))
    m = re.search(r"thread:([0-9a-fA-F]+);", stop)
    if m:
        r.cmd("Hc" + m.group(1))
    r.send("s")
    r.recv()
    r.cmd("Z%s,%x,%x" % (kind, addr, length))
print("unwatch:", r.cmd("z%s,%x,%x" % (kind, addr, length)), flush=True)
r.send("D")
print("detached", flush=True)
