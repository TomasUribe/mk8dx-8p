#!/usr/bin/env python3
"""Minimal GDB remote client for Eden's GDB stub: where is every guest thread right now?

  tools/gdbdump.py <trigger file> [port] [main base hex]

Connects to the stub (Eden: use_gdbstub=true, port 6543), lets the game run ('c'), waits until <trigger file>
exists, then interrupts and prints per thread: pc, lr (x30) and the frame-pointer chain as main+offsets.
Detaches ('D') at the end so the game keeps running.
"""
import os
import socket
import struct
import sys
import time

trigger = sys.argv[1]
port = int(sys.argv[2]) if len(sys.argv) > 2 else 6543
base = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x8024F000


def checksum(data):
    return sum(data) & 0xFF


class Rsp:
    def __init__(self, port):
        for _ in range(int(os.environ.get("GDB_WAIT", "120"))):
            try:
                self.s = socket.create_connection(("127.0.0.1", port), timeout=5)
                break
            except OSError:
                time.sleep(1)
        else:
            raise SystemExit("no gdb stub")
        self.s.settimeout(30)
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


def off(a):
    return "main+%x" % (a - base) if base <= a < base + 0x2000000 else "%x" % a


r = Rsp(port)
r.s.sendall(b"+")
print("connected; stop reason:", r.cmd("?")[:40], flush=True)
r.send("c")
print("running; waiting for", trigger, flush=True)
while not os.path.exists(trigger):
    time.sleep(1)
r.s.sendall(b"\x03")
print("interrupted:", r.recv()[:60], flush=True)
cur = r.cmd("qC")
while cur.startswith("T") or cur.startswith("S"):   # Eden can send a second stop reply after the interrupt: skip it
    cur = r.recv()
print("current thread:", cur, flush=True)
threads = []
reply = r.cmd("qfThreadInfo")
while reply.startswith("m"):
    threads += reply[1:].split(",")
    reply = r.cmd("qsThreadInfo")
print("threads:", len(threads), flush=True)
if not threads and cur.startswith("QC"):
    threads = [cur[2:]]
for t in threads or [None]:
    if t is not None:
        r.cmd("Hg" + t)
    regs = r.cmd("g")
    if regs.startswith("E") or len(regs) < 34 * 16:
        print("  no 'g' registers:", regs[:20], flush=True)
        continue
    raw = bytes.fromhex(regs[:34 * 16])
    x = struct.unpack("<33Q", raw[:33 * 8])   # x0..x30, sp, pc
    pc, lr, fp, sp = x[32], x[30], x[29], x[31]
    chain = []
    for _ in range(12):   # frame records: [fp] = previous fp, [fp+8] = return address
        if fp == 0:
            break
        mem = r.cmd("m%x,10" % fp)
        if len(mem) < 32 or mem.startswith("E"):
            break
        nfp, ra = struct.unpack("<QQ", bytes.fromhex(mem[:32]))
        chain.append(off(ra))
        fp = nfp
    print("thread %s: pc %s lr %s sp %x fp %x | %s" % (t, off(pc), off(lr), sp, x[29], " < ".join(chain)), flush=True)
    print("  x0..x8:", " ".join("%x" % v for v in x[:9]), flush=True)
    stack = r.cmd("m%x,200" % sp)
    if not stack.startswith("E"):
        words = struct.unpack("<%dQ" % (len(stack) // 16), bytes.fromhex(stack[:len(stack) // 16 * 16]))
        print("  code addresses on the stack:", " ".join(off(w) for w in words if base <= w < base + 0xB56000), flush=True)
r.send("D")
print("detached", flush=True)
