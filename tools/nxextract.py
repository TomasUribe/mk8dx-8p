#!/usr/bin/env python3
"""Minimal NSP/NSZ -> exefs extractor (program NCA section 0 only) + NSO decompressor.

usage: nxextract.py <prod.keys> <container.nsp|nsz> <outdir>
Writes every exefs file to <outdir>/ and an uncompressed '<name>.bin' (memory image) per NSO.
"""
import os
import struct
import sys

import zstandard
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes


def load_keys(path):
    keys = {}
    for line in open(path):
        if '=' in line:
            k, v = line.split('=', 1)
            keys[k.strip()] = bytes.fromhex(v.strip())
    return keys


def aes_ecb_dec(key, data):
    d = Cipher(algorithms.AES(key), modes.ECB()).decryptor()
    return d.update(data) + d.finalize()


def aes_ctr(key, ctr, data):
    d = Cipher(algorithms.AES(key), modes.CTR(ctr)).decryptor()
    return d.update(data) + d.finalize()


def xts_dec_nintendo(key32, data, sector_size=0x200, first_sector=0):
    out = bytearray()
    for i in range(0, len(data), sector_size):
        tweak = (first_sector + i // sector_size).to_bytes(16, 'big')
        d = Cipher(algorithms.AES(key32), modes.XTS(tweak)).decryptor()
        out += d.update(data[i:i + sector_size]) + d.finalize()
    return bytes(out)


def read_pfs0(f, base=0):
    f.seek(base)
    hdr = f.read(0x10)
    assert hdr[:4] == b'PFS0', hdr[:4]
    n, strsz = struct.unpack_from('<II', hdr, 4)
    ents = f.read(0x18 * n)
    strtab = f.read(strsz)
    data_base = base + 0x10 + 0x18 * n + strsz
    files = {}
    for i in range(n):
        off, size, noff = struct.unpack_from('<QQI', ents, 0x18 * i)
        name = strtab[noff:strtab.index(b'\0', noff)].decode()
        files[name] = (data_base + off, size)
    return files


class NczReader:
    """Random-ish access to the plaintext NCA body (from 0x4000) of an .ncz."""

    def __init__(self, f, off, size):
        self.f, self.off = f, off
        f.seek(off + 0x4000)
        assert f.read(8) == b'NCZSECTN'
        (cnt,) = struct.unpack('<Q', f.read(8))
        f.read(0x40 * cnt)
        pos = f.tell()
        if f.read(8) == b'NCZBLOCK':
            ver, typ, _, exp, nblocks, dsize = struct.unpack('<BBBBIQ', f.read(16))
            self.block = 1 << exp
            self.sizes = struct.unpack('<%dI' % nblocks, f.read(4 * nblocks))
            self.data = f.tell()
            self.dsize = dsize
        else:
            self.block = None
            self.data = pos
        self.cache = b''

    def read(self, nca_off, size):
        assert nca_off >= 0x4000
        rel = nca_off - 0x4000
        if self.block is None:
            need = rel + size
            if len(self.cache) < need:
                self.f.seek(self.data)
                r = zstandard.ZstdDecompressor().stream_reader(self.f)
                buf = bytearray()
                while len(buf) < need:
                    chunk = r.read(1 << 20)
                    if not chunk:
                        break
                    buf += chunk
                self.cache = bytes(buf)
            return self.cache[rel:rel + size]
        out = bytearray()
        b0, b1 = rel // self.block, (rel + size - 1) // self.block
        coff = self.data + sum(self.sizes[:b0])
        for b in range(b0, b1 + 1):
            self.f.seek(coff)
            raw = self.f.read(self.sizes[b])
            coff += self.sizes[b]
            full = min(self.block, self.dsize - b * self.block)
            out += raw if len(raw) >= full else zstandard.ZstdDecompressor().decompress(raw, max_output_size=full)
        s = rel - b0 * self.block
        return bytes(out[s:s + size])


def lz4_block_decompress(src, dsize):
    dst = bytearray()
    i, n = 0, len(src)
    while i < n:
        tok = src[i]; i += 1
        lit = tok >> 4
        if lit == 15:
            while True:
                b = src[i]; i += 1
                lit += b
                if b != 255:
                    break
        dst += src[i:i + lit]; i += lit
        if i >= n:
            break
        moff = src[i] | (src[i + 1] << 8); i += 2
        ml = tok & 15
        if ml == 15:
            while True:
                b = src[i]; i += 1
                ml += b
                if b != 255:
                    break
        ml += 4
        start = len(dst) - moff
        if moff >= ml:
            dst += dst[start:start + ml]
        else:
            for k in range(ml):
                dst.append(dst[start + k])
    assert len(dst) == dsize, (len(dst), dsize)
    return bytes(dst)


def nso_to_image(nso):
    assert nso[:4] == b'NSO0'
    flags = struct.unpack_from('<I', nso, 0xC)[0]
    segs = [struct.unpack_from('<III', nso, o) for o in (0x10, 0x20, 0x30)]
    csz = struct.unpack_from('<III', nso, 0x60)
    bss = struct.unpack_from('<I', nso, 0x3C)[0]
    end = segs[2][1] + segs[2][2]
    img = bytearray(end)
    for k, (foff, moff, sz) in enumerate(segs):
        raw = nso[foff:foff + csz[k]]
        data = lz4_block_decompress(raw, sz) if flags & (1 << k) else raw[:sz]
        img[moff:moff + sz] = data
    info = {
        'build_id': nso[0x40:0x60].hex().upper(),
        'text': segs[0][1:], 'ro': segs[1][1:], 'data': segs[2][1:], 'bss': bss,
    }
    return bytes(img), info


def main():
    keys = load_keys(sys.argv[1])
    cont, outdir = sys.argv[2], sys.argv[3]
    os.makedirs(outdir, exist_ok=True)
    f = open(cont, 'rb')
    files = read_pfs0(f)
    tkeys = {}
    for name, (off, size) in files.items():
        if name.endswith('.tik'):
            f.seek(off)
            t = f.read(size)
            rid = t[0x2A0:0x2B0]
            tkeys[rid] = t[0x180:0x190]
    for name, (off, size) in files.items():
        if not (name.endswith('.nca') or name.endswith('.ncz')):
            continue
        f.seek(off)
        hdr = xts_dec_nintendo(keys['header_key'], f.read(0xC00))
        assert hdr[0x200:0x204] == b'NCA3', name
        ctype = hdr[0x205]
        tid = struct.unpack_from('<Q', hdr, 0x210)[0]
        rev = max(hdr[0x206], hdr[0x220])
        rev = rev - 1 if rev else 0
        rid = hdr[0x230:0x240]
        print('%s type=%d tid=%016X keyrev=%d rights=%s' % (name, ctype, tid, rev, rid.hex()))
        if ctype != 0:
            continue
        start, end = struct.unpack_from('<II', hdr, 0x240)
        fsh = hdr[0x400:0x600]
        assert fsh[2] == 1, 'section 0 is not PFS0'
        sec_off = start * 0x200
        pfs_off, pfs_size = struct.unpack_from('<QQ', fsh, 0x8 + 0x28 + 0x10)
        if name.endswith('.ncz'):
            rd = NczReader(f, off, size)
            read = lambda o, s: rd.read(sec_off + o, s)
        else:
            if any(rid):
                key = aes_ecb_dec(keys['titlekek_%02x' % rev], tkeys[rid])
            else:
                ka = aes_ecb_dec(keys['key_area_key_application_%02x' % rev], hdr[0x300:0x340])
                key = ka[0x20:0x30]
            ctr_hi = fsh[0x140:0x148][::-1]

            def read(o, s, key=key, ctr_hi=ctr_hi):
                a = sec_off + o
                al = a & ~0xF
                f.seek(off + al)
                enc = f.read(s + (a - al))
                ctr = ctr_hi + (al >> 4).to_bytes(8, 'big')
                return aes_ctr(key, ctr, enc)[a - al:]
        blob = read(pfs_off, pfs_size)
        assert blob[:4] == b'PFS0', blob[:16]
        n, strsz = struct.unpack_from('<II', blob, 4)
        dbase = 0x10 + 0x18 * n + strsz
        for i in range(n):
            foff, fsz, noff = struct.unpack_from('<QQI', blob, 0x10 + 0x18 * i)
            st = 0x10 + 0x18 * n
            fname = blob[st + noff:blob.index(b'\0', st + noff)].decode()
            data = blob[dbase + foff:dbase + foff + fsz]
            open(os.path.join(outdir, fname), 'wb').write(data)
            line = '  exefs/%s %d bytes' % (fname, fsz)
            if data[:4] == b'NSO0':
                img, info = nso_to_image(data)
                open(os.path.join(outdir, fname + '.bin'), 'wb').write(img)
                line += ' build_id=%s text=%s ro=%s data=%s' % (info['build_id'], info['text'], info['ro'], info['data'])
            print(line)


if __name__ == '__main__':
    main()
