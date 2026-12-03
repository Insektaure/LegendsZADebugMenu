"""Dump the pane tree of a BFLYT (nn::ui2d layout): pane kind, name, translate, size, visibility, text / part
layout name. Usage: bflyt.py <file.bflyt> [...]"""
import struct
import sys

KINDS = {b'pan1': 'pane', b'pic1': 'pic', b'txt1': 'text', b'wnd1': 'window', b'bnd1': 'bound', b'prt1': 'part',
         b'scr1': 'scissor', b'ali1': 'align', b'cpt1': 'capture'}


def cstr(b):
    return b.split(b'\0', 1)[0].decode(errors='replace')


def dump(path):
    d = open(path, 'rb').read()
    assert d[:4] == b'FLYT', path
    hdr_len = struct.unpack_from('<H', d, 6)[0]
    nsec = struct.unpack_from('<H', d, 0x10)[0]
    p, depth, out = hdr_len, 0, []
    groups = []
    for _ in range(nsec):
        magic = d[p:p + 4]
        size = struct.unpack_from('<I', d, p + 4)[0]
        body = d[p + 8:p + size]
        if magic == b'lyt1':
            w, h = struct.unpack_from('<ff', body, 4)
            out.append(f'layout {w:g}x{h:g}')
        elif magic in KINDS:
            flags = body[0]
            name = cstr(body[4:0x1C])
            tx, ty, tz = struct.unpack_from('<fff', body, 0x24)
            sx, sy = struct.unpack_from('<ff', body, 0x3C)
            w, h = struct.unpack_from('<ff', body, 0x44)
            extra = ''
            if magic == b'prt1':
                # part: u32 property count, f32 scale x/y, properties (0x28 each), then the part layout name
                cnt = struct.unpack_from('<I', body, 0x4C)[0]
                extra = ' -> ' + cstr(body[0x58 + cnt * 0x28:])
            vis = '' if flags & 1 else ' [hidden]'
            out.append(f'{"  " * depth}{KINDS[magic]:7} {name:28} pos=({tx:g},{ty:g}) size=({w:g}x{h:g})'
                       + (f' scale=({sx:g},{sy:g})' if (sx, sy) != (1, 1) else '') + vis + extra)
        elif magic == b'pas1':
            depth += 1
        elif magic == b'pae1':
            depth -= 1
        elif magic == b'grp1':
            groups.append(cstr(body[:0x21]))
        p += size
    if groups:
        out.append('groups: ' + ', '.join(groups))
    return out


if __name__ == '__main__':
    for f in sys.argv[1:]:
        print(f'== {f}')
        print('\n'.join(dump(f)))
