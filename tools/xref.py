#!/usr/bin/env python3
"""Quick cross-references in a decompressed `main` image (main.bin from nxextract.py, base 0).

usage:
  xref.py <main.bin> calls <hex offset>...     BL / B callers and pointer refs in data
  xref.py <main.bin> str <hex offset>...       ADRP+ADD references to an address (strings, tables)
  xref.py <main.bin> dis <hex offset> [count]  disassemble (needs capstone)
  xref.py <main.bin> stores <hex imm> [lo hi]  STR/STRB/STRH/STP with that immediate offset in [lo, hi)
"""
import sys

import numpy as np

TEXT_END = 0xB56000  # v23 main: text 0..0xB56000, ro from there, data from 0x11AD000


def load(path):
    img = open(path, 'rb').read()
    return img, np.frombuffer(img[:TEXT_END], dtype='<u4').astype(np.int64)


def calls(img, w, targets):
    idx = np.arange(len(w))
    isbl = (w & 0xFC000000) == 0x94000000
    isb = (w & 0xFC000000) == 0x14000000
    imm = w & 0x03FFFFFF
    imm = np.where(imm & 0x02000000, imm - 0x04000000, imm)
    tgt = idx * 4 + imm * 4
    n = (len(img) - TEXT_END) // 8 * 8
    d = np.frombuffer(img[TEXT_END:TEXT_END + n], dtype='<u8')
    for t in targets:
        print('%X: bl from %s | b from %s | data refs %s' % (
            t, ' '.join('%X' % (i * 4) for i in np.nonzero(isbl & (tgt == t))[0]),
            ' '.join('%X' % (i * 4) for i in np.nonzero(isb & (tgt == t))[0]),
            ' '.join('%X' % (TEXT_END + i * 8) for i in np.nonzero(d == t)[0])))


def strrefs(img, w, targets):
    idx = np.arange(len(w))
    isadrp = (w & 0x9F000000) == 0x90000000
    immlo = (w >> 29) & 3
    immhi = (w >> 5) & 0x7FFFF
    imm = (immhi << 2) | immlo
    imm = np.where(imm & (1 << 20), imm - (1 << 21), imm)
    page = ((idx * 4) & ~0xFFF) + (imm << 12)
    rd = w & 31
    isadd = (w & 0xFFC00000) == 0x91000000
    addimm = (w >> 10) & 0xFFF
    addrn = (w >> 5) & 31
    for t in targets:
        hits = []
        for i in np.nonzero(isadrp & (page == (t & ~0xFFF)))[0]:
            for j in range(i + 1, min(i + 8, len(w))):
                if isadd[j] and addrn[j] == rd[i] and addimm[j] == (t & 0xFFF):
                    hits.append(j * 4)
                    break
        print('%X <- %s' % (t, ' '.join('%X' % h for h in hits)))


def dis(img, a, count):
    from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM
    md = Cs(CS_ARCH_ARM64, CS_MODE_ARM)
    for x in md.disasm(img[a:a + 4 * count], a):
        print('%7X  %08X  %s %s' % (x.address, int.from_bytes(img[x.address:x.address + 4], 'little'),
                                   x.mnemonic, x.op_str))


def stores(img, w, off, lo, hi):
    from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM
    md = Cs(CS_ARCH_ARM64, CS_MODE_ARM)
    u12 = (w >> 10) & 0xFFF
    kinds = [((w & 0xFFC00000) == 0xF9000000, u12 * 8), ((w & 0xFFC00000) == 0xB9000000, u12 * 4),
             ((w & 0xFFC00000) == 0x79000000, u12 * 2), ((w & 0xFFC00000) == 0x39000000, u12)]
    imm7 = (w >> 15) & 0x7F
    imm7 = np.where(imm7 & 0x40, imm7 - 0x80, imm7)
    kinds += [((w & 0xFFC00000) == 0xA9000000, imm7 * 8), ((w & 0xFFC00000) == 0x29000000, imm7 * 4)]
    hits = set()
    for sel, imm in kinds:
        hits.update(int(i) * 4 for i in np.nonzero(sel & (imm == off))[0])
    for a in sorted(h for h in hits if lo <= h < hi):
        seg = list(md.disasm(img[a - 8:a + 8], a - 8))
        print('%X: %s' % (a, '; '.join('%s %s' % (x.mnemonic, x.op_str) for x in seg)))


def main():
    img, w = load(sys.argv[1])
    cmd, args = sys.argv[2], sys.argv[3:]
    if cmd == 'calls':
        calls(img, w, [int(x, 16) for x in args])
    elif cmd == 'str':
        strrefs(img, w, [int(x, 16) for x in args])
    elif cmd == 'dis':
        dis(img, int(args[0], 16), int(args[1]) if len(args) > 1 else 32)
    elif cmd == 'stores':
        lo = int(args[1], 16) if len(args) > 1 else 0
        hi = int(args[2], 16) if len(args) > 2 else TEXT_END
        stores(img, w, int(args[0], 16), lo, hi)
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
