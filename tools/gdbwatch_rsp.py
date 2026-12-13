"""The minimal GDB remote-protocol client shared by gdbwatch.py and gdbcrash.py."""
import os
import socket
import time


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
