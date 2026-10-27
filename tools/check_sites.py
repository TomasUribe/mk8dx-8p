#!/usr/bin/env python3
"""PC-side check of mod/source/program/game.hpp against a decompressed main (from nxextract.py).

Verifies every Site's expected instruction word and shows what each patch writes.
usage: check_sites.py <game.hpp> <main.bin>
"""
import re
import struct
import sys

from capstone import CS_ARCH_ARM64, CS_MODE_ARM, Cs

md = Cs(CS_ARCH_ARM64, CS_MODE_ARM)


def dis(word, addr):
    for i in md.disasm(struct.pack('<I', word), addr):
        return '%s %s' % (i.mnemonic, i.op_str)
    return '<invalid>'


def main():
    src = open(sys.argv[1]).read()
    img = open(sys.argv[2], 'rb').read()
    sites = {}
    for m in re.finditer(r'constexpr Site (\w+)\s*\{\s*"([^"]+)",\s*(0x[0-9A-Fa-f]+),\s*(0x[0-9A-Fa-f]+)\s*\}', src):
        sites[m.group(1)] = (m.group(2), int(m.group(3), 16), int(m.group(4), 16))
    consts = {m.group(1): int(m.group(2), 16) for m in re.finditer(r'constexpr uintptr_t (\w+)\s*=\s*(0x[0-9A-Fa-f]+)', src)}
    bad = 0
    for key, (name, off, exp) in sites.items():
        found = struct.unpack_from('<I', img, off)[0]
        ok = found == exp
        bad += not ok
        print('%-4s %-22s main+%06X %08X  %s' % ('ok' if ok else 'BAD', key, off, found, dis(found, off)))
    print()
    # patches the mod writes (mirror of main.cpp)
    g = sites['Switch2GateBranch']
    b = 0x14000000 | (((consts['Switch2GateNormalPath'] - g[1]) >> 2) & 0x03FFFFFF)
    print('unlock: main+%06X <- %08X  %s' % (g[1], b, dis(b, g[1])))
    s = sites['SplitSetupBranch']
    print('split4: main+%06X <- %08X  %s' % (s[1], 0xD503201F, dis(0xD503201F, s[1])))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
