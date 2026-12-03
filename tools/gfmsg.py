"""Decode Game Freak message files (.dat, XOR-obfuscated UTF-16) with their label table (.tbl, AHTB).
Usage: gfmsg.py <file.dat> [file.tbl]"""
import struct, sys

def labels(tbl):
    assert tbl[:4] == b'AHTB'
    n = struct.unpack_from('<I', tbl, 4)[0]; p = 8; out = []
    for _ in range(n):
        h, ln = struct.unpack_from('<QH', tbl, p); p += 10
        out.append(tbl[p:p + ln].split(b'\0')[0].decode()); p += ln
    return out

def lines(d):
    nsec, nlines, total, key0, sec_off = struct.unpack_from('<HHIII', d, 0)
    base = sec_off
    out = []
    key = 0x7C89
    for i in range(nlines):
        off, ln = struct.unpack_from('<IH', d, base + 4 + 8 * i)
        k = key; chars = []
        for j in range(ln):
            c = struct.unpack_from('<H', d, base + off + 2 * j)[0] ^ k
            k = ((k << 3) | (k >> 13)) & 0xFFFF
            chars.append(c)
        key = (key + 0x2983) & 0xFFFF
        s = ''
        j = 0
        while j < len(chars):
            c = chars[j]
            if c == 0: break
            if c == 0x10:  # variable / control block
                cnt = chars[j + 1]; s += '[VAR %04X]' % chars[j + 2]; j += 2 + cnt; continue
            s += '\n' if c == 0xE07F or c == 0x000A else chr(c) if c < 0xE000 else '[%04X]' % c
            j += 1
        out.append(s)
    return out

if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read()
    ls = lines(d)
    lb = labels(open(sys.argv[2], 'rb').read()) if len(sys.argv) > 2 else [''] * len(ls)
    for l, s in zip(lb, ls): print(f'{l:24} {s!r}')
