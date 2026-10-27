"""Function-level diff of two NSO images: prints functions in B whose normalized body is not in A.

usage: fdiff.py <old.bin> <old nso> <new.bin> <new nso>   (files from nxextract.py)
"""
import sys, hashlib, collections
import numpy as np
sys.path.insert(0, __import__('os').path.dirname(__file__))
from nxre import Image

def func_starts(im):
    w = im.words
    starts = set()
    isbl = (w & 0xFC000000) == 0x94000000
    idx = np.nonzero(isbl)[0]
    imm = (w[idx] & 0x3FFFFFF).astype(np.int64)
    imm = np.where(imm & (1 << 25), imm - (1 << 26), imm)
    starts.update((idx.astype(np.int64) + imm).tolist())
    # pointers into text from ro/data (vtables, fn ptrs)
    d = np.frombuffer(bytes(im.img[im.ro[0]:(im.data[0] + im.data[1]) & ~7]), dtype='<u8')
    t = d[(d > 0) & (d < im.text_end) & ((d & 3) == 0)]
    starts.update((t // 4).astype(np.int64).tolist())
    return sorted(s for s in starts if 0 <= s < len(w))

def norm(x):
    if (x & 0x7C000000) == 0x14000000: return x & 0xFC000000          # b / bl
    if (x & 0x9F000000) == 0x90000000: return x & 0x9F00001F          # adrp
    if (x & 0x9F000000) == 0x10000000: return x & 0x9F00001F          # adr
    if (x & 0xFF000010) == 0x54000000: return x & 0xFF00001F          # b.cond
    if (x & 0x7E000000) == 0x34000000: return x & 0xFF00001F          # cbz/cbnz
    if (x & 0x7E000000) == 0x36000000: return x & 0xFFF8001F          # tbz/tbnz
    if (x & 0x3B000000) == 0x18000000: return x & 0xFF00001F          # ldr literal
    if (x & 0xFF800000) == 0x91000000: return x & 0xFFC003FF          # add imm 64 (page offsets)
    if (x & 0x3B000000) == 0x39000000: return x & 0xFFC003FF          # ldr/str uimm (page offsets)
    return x

def funcs(im):
    st = func_starts(im)
    w = im.words
    out = []
    for i, s in enumerate(st):
        e = st[i + 1] if i + 1 < len(st) else len(w)
        if e - s > 20000: e = s + 20000
        body = w[s:e]
        h = hashlib.md5(np.array([norm(int(x)) for x in body], dtype='<u4').tobytes()).hexdigest()
        out.append((s * 4, (e - s) * 4, h))
    return out

a = Image(sys.argv[1], sys.argv[2])
b = Image(sys.argv[3], sys.argv[4])
fa, fb = funcs(a), funcs(b)
ha = collections.Counter(h for _, _, h in fa)
new = [(s, n) for s, n, h in fb if h not in ha]
print('funcs v21=%d v23=%d changed/new in v23=%d (%d bytes)' % (len(fa), len(fb), len(new), sum(n for _, n in new)))
for s, n in new:
    print('%08X %6d %s' % (s, n, b.syms.get(s, '')))
