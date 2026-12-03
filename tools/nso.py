import struct, sys, lz4.block

def load_nso(path):
    d = open(path, 'rb').read()
    assert d[:4] == b'NSO0'
    flags = struct.unpack_from('<I', d, 0xC)[0]
    segs = []
    for i, off in enumerate((0x10, 0x20, 0x30)):
        foff, moff, size = struct.unpack_from('<III', d, off)
        csize = struct.unpack_from('<I', d, 0x60 + 4 * i)[0]
        segs.append((foff, moff, size, csize, flags >> i & 1))
    bss = struct.unpack_from('<I', d, 0x3C)[0]
    build_id = d[0x40:0x60]
    end = segs[2][1] + segs[2][2]
    img = bytearray(end)
    for foff, moff, size, csize, comp in segs:
        raw = d[foff:foff + csize]
        data = lz4.block.decompress(raw, uncompressed_size=size) if comp else raw[:size]
        img[moff:moff + size] = data
    info = {
        'build_id': build_id.hex().upper(),
        'text': (segs[0][1], segs[0][2]),
        'ro': (segs[1][1], segs[1][2]),
        'data': (segs[2][1], segs[2][2]),
        'bss': (end, bss),
    }
    return bytes(img), info

if __name__ == '__main__':
    for p in sys.argv[1:]:
        img, info = load_nso(p)
        open(p + '.bin', 'wb').write(img)
        print(p, 'BID', info['build_id'][:16], {k: (hex(v[0]), hex(v[1])) for k, v in info.items() if k != 'build_id'})
