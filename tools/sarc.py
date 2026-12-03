"""List / extract a SARC archive. Usage: sarc.py <file.arc> [out dir]"""
import os, struct, sys

def sarc_files(d):
    assert d[:4] == b'SARC'
    hdr_len, bom = struct.unpack_from('<HH', d, 4)
    data_off = struct.unpack_from('<I', d, 0xC)[0]
    p = hdr_len
    assert d[p:p + 4] == b'SFAT'
    n = struct.unpack_from('<H', d, p + 6)[0]
    nodes = [struct.unpack_from('<IIII', d, p + 0xC + 0x10 * i) for i in range(n)]
    sfnt = p + 0xC + 0x10 * n
    names = sfnt + 8
    for h, attr, s, e in nodes:
        name = d[names + (attr & 0xFFFF) * 4:].split(b'\0', 1)[0].decode() if attr >> 24 else f'{h:08x}'
        yield name, d[data_off + s:data_off + e]

if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read()
    for name, blob in sarc_files(d):
        print(f'{len(blob):>9}  {name}')
        if len(sys.argv) > 2:
            o = os.path.join(sys.argv[2], name); os.makedirs(os.path.dirname(o), exist_ok=True)
            open(o, 'wb').write(blob)
