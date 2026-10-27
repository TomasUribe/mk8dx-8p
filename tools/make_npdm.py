#!/usr/bin/env python3
"""Derive the mod's main.npdm from the game's own main.npdm.

Everything (program id, thread priority/stack, memory pool, services, kernel
flags) is kept exactly as the game ships it. Only two things change, in both
ACID and ACI0:
  * every SVC 0x00-0x7F is allowed (exlaunch maps and reprotects code pages),
  * filesystem permissions are widened to all bits (SD-card log file).

usage: make_npdm.py <game main.npdm> <out main.npdm>
       make_npdm.py --dump <main.npdm>
"""
import struct
import sys

KAC_NAMES = {3: 'thread_info', 4: 'syscalls', 6: 'memory_map', 7: 'io_map', 10: 'mem_region',
             11: 'interrupt', 13: 'application_type', 14: 'kernel_version', 15: 'handle_table',
             16: 'debug_flags'}


def kac_kind(d):
    n = 0
    while d & 1:
        n += 1
        d >>= 1
    return n


def parse_kac(blob):
    return list(struct.unpack('<%dI' % (len(blob) // 4), blob))


def full_syscall_kac():
    # svc 0x00-0x7F, like exlaunch's own template: groups 0-4 full, group 5 = 0x78-0x7F only.
    return [(idx << 29) | ((0xFFFFFF if idx < 5 else 0xFF) << 5) | 0xF for idx in range(6)]


def rebuild_kac(desc):
    out = [d for d in desc if kac_kind(d) != 4]
    # keep thread_info first, as the kernel expects capabilities in any order but tools emit it first
    return out[:1] + full_syscall_kac() + out[1:]


def sections(npdm):
    aci_off, aci_size, acid_off, acid_size = struct.unpack_from('<IIII', npdm, 0x70)
    return aci_off, aci_size, acid_off, acid_size


def dump(npdm):
    assert npdm[:4] == b'META'
    flags, prio, cpu = npdm[0xC], npdm[0xE], npdm[0xF]
    sysres, ver, stack = struct.unpack_from('<III', npdm, 0x14)
    name = npdm[0x20:0x30].rstrip(b'\0').decode()
    print('META name=%s flags=%#x prio=%d cpu=%d sysres=%#x ver=%#x stack=%#x' % (name, flags, prio, cpu, sysres, ver, stack))
    aci_off, aci_size, acid_off, acid_size = sections(npdm)
    acid = npdm[acid_off:acid_off + acid_size]
    aci = npdm[aci_off:aci_off + aci_size]
    afl, pmin, pmax = struct.unpack_from('<IQQ', acid, 0x20C)
    print('ACID flags=%#x program_id=[%016X..%016X]' % (afl, pmin, pmax))
    for tag, blob, base in (('ACID', acid, 0x220), ('ACI0', aci, 0x20)):
        fo, fs, so, ss, ko, ks = struct.unpack_from('<IIIIII', blob, base)
        fsperm = struct.unpack_from('<Q', blob, fo + 4)[0]
        sac = blob[so:so + ss]
        svcs, i = [], 0
        while i < len(sac):
            c = sac[i]
            n = (c & 7) + 1
            svcs.append(('*' if c & 0x80 else '') + sac[i + 1:i + 1 + n].decode())
            i += 1 + n
        kac = parse_kac(blob[ko:ko + ks])
        print('%s fs=%#018x services(%d)=%s' % (tag, fsperm, len(svcs), ' '.join(svcs)))
        for d in kac:
            k = kac_kind(d)
            extra = ''
            if k == 4:
                idx, mask = d >> 29, (d >> 5) & 0xFFFFFF
                extra = ' svcs=' + ','.join('%02X' % (idx * 24 + b) for b in range(24) if mask >> b & 1)
            print('   KAC %08X %s%s' % (d, KAC_NAMES.get(k, 'kind%d' % k), extra))


def rebuild_block(blob, base, hdr_end):
    """Rebuild an ACID/ACI0 block with widened fs perms and a full syscall KAC."""
    fo, fs, so, ss, ko, ks = struct.unpack_from('<IIIIII', blob, base)
    fac = bytearray(blob[fo:fo + fs])
    struct.pack_into('<Q', fac, 4, 0xFFFFFFFFFFFFFFFF)
    sac = blob[so:so + ss]
    desc = rebuild_kac(parse_kac(blob[ko:ko + ks]))
    kac = struct.pack('<%dI' % len(desc), *desc)
    out = bytearray(blob[:hdr_end])
    parts = []
    for part in (bytes(fac), sac, kac):
        while len(out) % 0x10:
            out.append(0)
        parts.append((len(out), len(part)))
        out += part
    while len(out) % 0x10:
        out.append(0)
    (fo, fs), (so, ss), (ko, ks) = parts
    struct.pack_into('<IIIIII', out, base, fo, fs, so, ss, ko, ks)
    return bytes(out)


def build(npdm):
    aci_off, aci_size, acid_off, acid_size = sections(npdm)
    acid = npdm[acid_off:acid_off + acid_size]
    aci = npdm[aci_off:aci_off + aci_size]
    new_acid = bytearray(rebuild_block(acid, 0x220, 0x240))
    struct.pack_into('<I', new_acid, 0x204, len(new_acid) - 0x100)  # size field covers from public key
    new_aci = rebuild_block(aci, 0x20, 0x40)
    meta = bytearray(npdm[:0x80])
    out = bytearray(meta)
    # Keep the game's order (ACI0 then ACID or vice versa).
    order = sorted([('aci', aci_off, new_aci), ('acid', acid_off, bytes(new_acid))], key=lambda t: t[1])
    offs = {}
    for name, _, blob in order:
        while len(out) % 0x10:
            out.append(0)
        offs[name] = (len(out), len(blob))
        out += blob
    struct.pack_into('<IIII', out, 0x70, offs['aci'][0], offs['aci'][1], offs['acid'][0], offs['acid'][1])
    return bytes(out)


def main():
    if sys.argv[1] == '--dump':
        dump(open(sys.argv[2], 'rb').read())
        return
    src = open(sys.argv[1], 'rb').read()
    out = build(src)
    open(sys.argv[2], 'wb').write(out)
    dump(out)


if __name__ == '__main__':
    main()
