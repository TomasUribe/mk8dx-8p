#!/usr/bin/env python3
"""Motion controllers for Eden: a cemuhook (DSU) server with four pads held like a steering wheel.

  emu/motion-server.py bind <qt-config.ini>   players 5-8's motion = pads 0-3, player 1's = pad 0 (Eden must be closed)
  emu/motion-server.py unbind <qt-config.ini> the keyboard shake again
  emu/motion-server.py run <deg> [<deg> <deg> <deg>] [seconds=60]   hold pads 0-3 tilted by that many degrees (+ = right)

For testing players 5-8's motion steering (pause menu, Y) without real sensors.
"""
import math
import re
import socket
import struct
import sys
import time
import zlib

PORT = 26760
GUID = "0000000000000000000000007f000001"


def bind(path, on):
    s = open(path).read()
    for player, pad in ((0, 0), (4, 0), (5, 1), (6, 2), (7, 3)):
        for side, key in (("left", 55), ("right", 56)):
            v = "engine:cemuhookudp,guid:%s,motion:0,pad:%d,port:%d" % (GUID, pad, PORT) if on else "engine:keyboard,code:%d,toggle:0" % key
            s = re.sub(r"(?m)^player_%d_motion%s\\default=.*$" % (player, side), lambda m: "player_%d_motion%s\\default=false" % (player, side), s)
            s = re.sub(r"(?m)^player_%d_motion%s=.*$" % (player, side), lambda m: 'player_%d_motion%s="%s"' % (player, side, v), s)
    s = re.sub(r"(?m)^enable_udp_controller\\default=.*$", lambda m: "enable_udp_controller\\default=" + ("false" if on else "true"), s)
    s = re.sub(r"(?m)^enable_udp_controller=.*$", "enable_udp_controller=" + ("true" if on else "false"), s)
    open(path, "w").write(s)


def packet(kind, body):
    p = bytearray(b"DSUS" + struct.pack("<HHII", 1001, len(body) + 4, 0, 1234) + struct.pack("<I", kind) + body)
    struct.pack_into("<I", p, 8, zlib.crc32(bytes(p)) & 0xFFFFFFFF)
    return bytes(p)


def port_info(pad):
    return struct.pack("<BBBB6sB", pad, 2, 2, 1, bytes([0, 0, 0, 0, 0, pad + 1]), 5)


def run(deg, seconds):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", PORT))
    s.settimeout(0.005)
    clients, n, end, last = {}, 0, time.time() + seconds, 0.0
    while time.time() < end:
        try:
            data, addr = s.recvfrom(256)
            kind = struct.unpack_from("<I", data, 16)[0]
            if kind == 0x100001:
                for i in range(struct.unpack_from("<i", data, 20)[0]):
                    s.sendto(packet(kind, port_info(data[24 + i]) + b"\0"), addr)
            elif kind == 0x100002:
                clients[addr] = time.time()
        except (socket.timeout, ConnectionError):
            pass
        now = time.time()
        if now - last < 0.008:
            continue
        last = now
        n += 1
        for addr in [a for a, t in clients.items() if now - t < 10]:
            for pad in range(4):
                r = math.radians(deg[pad])
                body = port_info(pad) + struct.pack("<BI", 1, n) + bytes(20) + bytes(12)
                body += struct.pack("<Q6f", int(now * 1e6), math.sin(r), -math.cos(r), 0.0, 0.0, 0.0, 0.0)
                s.sendto(packet(0x100002, body), addr)
    print("%d packets, clients %s" % (n, len(clients)))


if sys.argv[1] in ("bind", "unbind"):
    bind(sys.argv[2], sys.argv[1] == "bind")
else:
    v = [float(x) for x in sys.argv[2:]]
    secs = v.pop() if len(v) in (2, 5) else 60
    run(v * 4 if len(v) == 1 else v, secs)
