#!/usr/bin/env python3
"""Turn a decompressed NSO image (from nxextract.py) into an ELF that Ghidra/IDA load directly.

- loads at BASE (0x7100000000, the usual Switch RE convention: address = BASE + main offset)
- R_AARCH64_RELATIVE relocations applied for that base
- symbols: the module's own dynamic exports, every PLT stub named after its import,
  and optional extra labels (name offset) from game.hpp / a text file

usage: nso2elf.py <main.bin> <main nso> <out.elf> [game.hpp] [labels.txt]
"""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from nxre import Image  # noqa: E402

BASE = 0x7100000000


def labels_from_game_hpp(path):
    out = {}
    src = open(path).read()
    for m in re.finditer(r'constexpr Site (\w+)\s*\{\s*"([^"]+)",\s*(0x[0-9A-Fa-f]+)', src):
        # sites named "gate: ...", "split: ...", "store ..." are single instructions inside a function
        mid = re.match(r'(gate|split|store)\b', m.group(2)) is not None
        out[int(m.group(3), 16)] = ('mk8p_' if not mid else 'mk8p_at_') + m.group(1)
    return out


def main():
    binp, nsop, outp = sys.argv[1:4]
    im = Image(binp, nsop)
    img = bytearray(open(binp, 'rb').read())
    # re-apply relocations against BASE (nxre applied them for base 0)
    mod0 = struct.unpack_from('<I', img, 4)[0]
    dyn = mod0 + struct.unpack_from('<i', img, mod0 + 4)[0]
    d, a = {}, dyn
    while True:
        tag, val = struct.unpack_from('<qQ', img, a)
        a += 16
        if tag == 0:
            break
        d[tag] = val
    for base, size in ((d.get(7, 0), d.get(8, 0)), (d.get(23, 0), d.get(2, 0))):
        for o in range(base, base + size, 24):
            off, info, addend = struct.unpack_from('<QQq', img, o)
            if info & 0xffffffff == 1027:  # R_AARCH64_RELATIVE
                struct.pack_into('<Q', img, off, (BASE + addend) & (2**64 - 1))

    labels = {}
    for addr, name in im.syms.items():
        if name:
            labels[addr] = name
    if len(sys.argv) > 4:
        labels.update(labels_from_game_hpp(sys.argv[4]))
    if len(sys.argv) > 5:
        for line in open(sys.argv[5]):
            parts = line.split()
            if len(parts) == 2 and not line.startswith('#'):
                labels[int(parts[1], 16)] = parts[0]

    text_off, text_sz = im.text
    ro_off, ro_sz = im.ro
    data_off, data_sz = im.data
    nso = open(nsop, 'rb').read()
    bss = struct.unpack_from('<I', nso, 0x3C)[0]

    # string tables
    shstr = b'\0.text\0.rodata\0.data\0.bss\0.symtab\0.strtab\0.shstrtab\0'
    def shname(n):
        return shstr.index(n.encode() + b'\0')
    strtab = bytearray(b'\0')
    syms = bytearray(b'\0' * 24)  # null symbol
    for addr, name in sorted(labels.items()):
        sec = 1 if addr < text_off + text_sz else (2 if addr < ro_off + ro_sz else 3)
        typ = (0 if name.startswith('mk8p_at_') else 2) if sec == 1 else 1  # STT_NOTYPE / STT_FUNC / STT_OBJECT
        noff = len(strtab)
        strtab += name.encode() + b'\0'
        syms += struct.pack('<IBBHQQ', noff, (1 << 4) | typ, 0, sec, BASE + addr, 0)

    # layout: ehdr | phdrs | segments (file offset == vaddr offset + DATA0) | symtab | strtab | shstrtab | shdrs
    ehsize, phentsize, shentsize = 64, 56, 64
    phnum = 3
    data0 = 0x1000
    body = bytes(img[:data_off + data_sz])
    pos = data0 + len(body)
    pos = (pos + 7) & ~7
    symtab_off = pos
    pos += len(syms)
    strtab_off = pos
    pos += len(strtab)
    shstr_off = pos
    pos += len(shstr)
    pos = (pos + 7) & ~7
    shoff = pos
    shnum = 8

    out = bytearray(b'\0' * shoff)
    struct.pack_into('<16sHHIQQQIHHHHHH', out, 0,
                     b'\x7fELF\x02\x01\x01' + b'\0' * 9, 2, 183, 1, BASE, ehsize, shoff, 0,
                     ehsize, phentsize, phnum, shentsize, shnum, 7)
    segs = [(text_off, text_sz, text_sz, 5), (ro_off, ro_sz, ro_sz, 4), (data_off, data_sz, data_sz + bss, 6)]
    for i, (off, fsz, msz, flags) in enumerate(segs):
        struct.pack_into('<IIQQQQQQ', out, ehsize + i * phentsize, 1, flags, data0 + off, BASE + off,
                         BASE + off, fsz, msz, 0x1000)
    out[data0:data0 + len(body)] = body
    out[symtab_off:symtab_off + len(syms)] = syms
    out[strtab_off:strtab_off + len(strtab)] = strtab
    out[shstr_off:shstr_off + len(shstr)] = shstr
    shdrs = [
        (0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
        (shname('.text'), 1, 6, BASE + text_off, data0 + text_off, text_sz, 0, 0, 16, 0),
        (shname('.rodata'), 1, 2, BASE + ro_off, data0 + ro_off, ro_sz, 0, 0, 16, 0),
        (shname('.data'), 1, 3, BASE + data_off, data0 + data_off, data_sz, 0, 0, 16, 0),
        (shname('.bss'), 8, 3, BASE + data_off + data_sz, 0, bss, 0, 0, 16, 0),
        (shname('.symtab'), 2, 0, 0, symtab_off, len(syms), 6, 1, 8, 24),
        (shname('.strtab'), 3, 0, 0, strtab_off, len(strtab), 0, 0, 1, 0),
        (shname('.shstrtab'), 3, 0, 0, shstr_off, len(shstr), 0, 0, 1, 0),
    ]
    for i, sh in enumerate(shdrs):
        out += struct.pack('<IIQQQQIIQQ', *sh)
    open(outp, 'wb').write(out)
    print('%s: %d bytes, %d symbols, base %#x' % (outp, len(out), len(labels), BASE))


if __name__ == '__main__':
    main()
