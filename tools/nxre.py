"""Tiny RE harness for a decompressed NSO image (from nxextract.py).

Loads the image, applies R_AARCH64_RELATIVE relocs, parses dynsym, and offers
string search, ADRP-based xrefs, data-pointer xrefs, and capstone disassembly.
"""
import struct

import numpy as np
from capstone import CS_ARCH_ARM64, CS_MODE_ARM, Cs

R_AARCH64_ABS64, R_AARCH64_GLOB_DAT, R_AARCH64_JUMP_SLOT, R_AARCH64_RELATIVE = 257, 1025, 1026, 1027


class Image:
    def __init__(self, path, nso_path):
        self.img = bytearray(open(path, 'rb').read())
        nso = open(nso_path, 'rb').read()
        self.text = struct.unpack_from('<II', nso, 0x14)
        self.ro = struct.unpack_from('<II', nso, 0x24)
        self.data = struct.unpack_from('<II', nso, 0x34)
        self.text_end = self.text[0] + self.text[1]
        self.build_id = nso[0x40:0x60].hex().upper()
        self.syms = {}      # addr -> name (defined)
        self.imports = {}   # got/plt slot addr -> name
        self._parse_dynamic()
        self.md = Cs(CS_ARCH_ARM64, CS_MODE_ARM)
        self.md.detail = False
        self.words = np.frombuffer(bytes(self.img[:self.text_end]), dtype='<u4')
        self._name_plt()

    def _name_plt(self):
        """PLT stubs: adrp x16; ldr x17,[x16,#o]; add x16,x16,#o; br x17 -> import name."""
        w = self.words
        idx = np.nonzero(((w & 0x9F00001F) == 0x90000010))[0]
        for i in idx:
            i = int(i)
            if i + 3 >= len(w) or int(w[i + 3]) != 0xD61F0220:
                continue
            x = int(w[i])
            imm = (((x >> 5) & 0x7FFFF) << 2) | ((x >> 29) & 3)
            if imm & (1 << 20):
                imm -= 1 << 21
            page = ((i * 4) & ~0xFFF) + (imm << 12)
            ldr = int(w[i + 1])
            got = page + (((ldr >> 10) & 0xFFF) << 3)
            if got in self.imports:
                self.syms[i * 4] = self.imports[got]

    def u32(self, a):
        return struct.unpack_from('<I', self.img, a)[0]

    def u64(self, a):
        return struct.unpack_from('<Q', self.img, a)[0]

    def cstr(self, a):
        e = self.img.index(0, a)
        return self.img[a:e].decode('latin1')

    def _parse_dynamic(self):
        mod0 = self.u32(4)
        dyn = mod0 + struct.unpack_from('<i', self.img, mod0 + 4)[0]
        d = {}
        multi = {}
        a = dyn
        while True:
            tag, val = struct.unpack_from('<qQ', self.img, a)
            a += 16
            if tag == 0:
                break
            d[tag] = val
        self.dyn = d
        strtab, symtab = d.get(5), d.get(6)
        rela, relasz = d.get(7, 0), d.get(8, 0)
        jmprel, pltrelsz = d.get(23, 0), d.get(2, 0)
        nsyms = (strtab - symtab) // 24 if strtab > symtab else 0
        symnames = []
        for i in range(nsyms):
            name, info, other, shndx, value, size = struct.unpack_from('<IBBHQQ', self.img, symtab + 24 * i)
            nm = self.cstr(strtab + name) if name else ''
            symnames.append(nm)
            if shndx and value:
                self.syms[value] = nm
        for base, sz in ((rela, relasz), (jmprel, pltrelsz)):
            for o in range(base, base + sz, 24):
                off, info, addend = struct.unpack_from('<QQq', self.img, o)
                typ, sym = info & 0xffffffff, info >> 32
                if typ == R_AARCH64_RELATIVE:
                    struct.pack_into('<Q', self.img, off, addend & (2**64 - 1))
                elif typ in (R_AARCH64_GLOB_DAT, R_AARCH64_JUMP_SLOT, R_AARCH64_ABS64):
                    self.imports[off] = symnames[sym]

    def find_bytes(self, needle, start=0, end=None):
        out, i = [], start
        end = end or len(self.img)
        while True:
            i = self.img.find(needle, i, end)
            if i < 0:
                return out
            out.append(i)
            i += 1

    def find_cstr(self, s):
        """Addresses of NUL-terminated exact string s (preceded by NUL)."""
        b = s.encode() + b'\0'
        return [a for a in self.find_bytes(b, self.ro[0], self.ro[0] + self.ro[1]) if self.img[a - 1] == 0]

    def adrp_xrefs(self, target, window=8):
        """Code addresses that build `target` via ADRP + ADD/LDR/STR imm."""
        w = self.words
        is_adrp = (w & 0x9F000000) == 0x90000000
        idx = np.nonzero(is_adrp)[0]
        ins = w[idx].astype(np.int64)
        immlo = (ins >> 29) & 3
        immhi = (ins >> 5) & 0x7FFFF
        imm = (immhi << 2) | immlo
        imm = np.where(imm & (1 << 20), imm - (1 << 21), imm)
        pc = idx.astype(np.int64) * 4
        page = (pc & ~0xFFF) + (imm << 12)
        cand = idx[page == (target & ~0xFFF)]
        res = []
        for i in cand:
            rd = int(w[i]) & 31
            for j in range(i + 1, min(i + 1 + window, len(w))):
                x = int(w[j])
                if (x & 0xFF800000) == 0x91000000 and ((x >> 5) & 31) == rd:  # ADD imm (64-bit)
                    sh = (x >> 22) & 1
                    off = ((x >> 10) & 0xFFF) << (12 * sh)
                    if (target & ~0xFFF) + off == target:
                        res.append(j * 4)
                    break
                if (x & 0x3B000000) == 0x39000000 and ((x >> 5) & 31) == rd:  # LDR/STR (unsigned imm)
                    size = x >> 30
                    if (x >> 26) & 1:  # SIMD&FP
                        size = size | (((x >> 23) & 1) << 2)
                    off = ((x >> 10) & 0xFFF) << size
                    if (target & ~0xFFF) + off == target:
                        res.append(j * 4)
                    break
        return res

    def ptr_xrefs(self, target):
        """Data addresses holding a 64-bit pointer to target (after relocs)."""
        return self.find_bytes(struct.pack('<Q', target), self.ro[0])

    def bl_xrefs(self, target):
        w = self.words
        is_bl = (w & 0xFC000000) == 0x94000000
        is_b = (w & 0xFC000000) == 0x14000000
        idx = np.nonzero(is_bl | is_b)[0]
        imm = (w[idx] & 0x3FFFFFF).astype(np.int64)
        imm = np.where(imm & (1 << 25), imm - (1 << 26), imm)
        tgt = idx.astype(np.int64) * 4 + imm * 4
        return [int(i) * 4 for i in idx[tgt == target]]

    def func_start(self, addr, limit=0x4000):
        """Heuristic: walk back to a likely prologue (after a RET/B or a STP x29,x30 / SUB sp)."""
        a = addr
        while a > addr - limit and a > 0:
            a -= 4
            x = self.u32(a)
            if x == 0xD65F03C0 or (x & 0xFC000000) == 0x14000000:  # RET / B
                return a + 4
        return None

    def dis(self, start, count=40, mark=None):
        out = []
        code = bytes(self.img[start:start + 4 * count])
        for insn in self.md.disasm(code, start):
            extra = ''
            if insn.mnemonic in ('bl', 'b') and insn.op_str.startswith('#'):
                t = int(insn.op_str[1:], 16)
                if t in self.syms:
                    extra = '  ; ' + self.syms[t]
            pre = '>>' if mark is not None and insn.address == mark else '  '
            out.append('%s %08X: %-8s %s%s' % (pre, insn.address, insn.mnemonic, insn.op_str, extra))
        return '\n'.join(out)


def summarize(im, start, end):
    """List string refs and calls (in order) for a code range."""
    out = []
    w = im.words
    regs = {}
    for a in range(start, end, 4):
        x = int(w[a // 4])
        if (x & 0x9F000000) == 0x90000000:
            imm = (((x >> 5) & 0x7FFFF) << 2) | ((x >> 29) & 3)
            if imm & (1 << 20):
                imm -= 1 << 21
            regs[x & 31] = (a & ~0xFFF) + (imm << 12)
        elif (x & 0xFF800000) == 0x91000000 and ((x >> 5) & 31) in regs:
            sh = (x >> 22) & 1
            t = regs[(x >> 5) & 31] + (((x >> 10) & 0xFFF) << (12 * sh))
            if im.ro[0] <= t < im.ro[0] + im.ro[1]:
                try:
                    s = im.cstr(t)
                    if 3 <= len(s) < 80 and all(32 <= ord(c) < 127 for c in s):
                        out.append('%08X str %r' % (a, s))
                except ValueError:
                    pass
        elif (x & 0xFC000000) == 0x94000000:
            imm = x & 0x3FFFFFF
            if imm & (1 << 25):
                imm -= 1 << 26
            t = a + imm * 4
            out.append('%08X bl  %X %s' % (a, t, im.syms.get(t, '')))
    return '\n'.join(out)
