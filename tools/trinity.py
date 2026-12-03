"""Read files from Pokémon Legends Z-A's Trinity archive (arc/data.trpfd + arc/data.trpfs) inside the
patched RomFS (base + update).

  data.trpfd  FlatBuffer: [0] file hashes u64[], [1] pack names string[], [2] file info {pack index},
              [3] pack info {size, file count}
  data.trpfs  "ONEPACK" header, u64 offset of a FlatBuffer {[0] pack-name hashes u64[], [1] pack offsets u64[]}
  *.trpak     FlatBuffer {[0] file hashes u64[], [1] files {enc i8 @1, level @2, size u64 @3, data u8[] @4}}
Paths are hashed with FNV-1a 64. Compressed entries (enc 3) are Oodle (decoded with ooz's libooz.so).

Usage:
  trinity.py <prod.keys> <base.tik> <base.nca> <upd.tik> <upd.nca> has <path>...
  trinity.py <prod.keys> <base.tik> <base.nca> <upd.tik> <upd.nca> get <path> <out file>
  trinity.py <prod.keys> <base.tik> <base.nca> <upd.tik> <upd.nca> gethash <hex hash> <out file>
Keys are only used in-process and never printed.
"""
import bisect
import ctypes
import os
import struct
import sys

from romfs_patch import PatchedRomFs, load_keys

OOZ = os.path.join(os.path.dirname(__file__), '..', '.tools', 'ooz', 'libooz.so')


def fnv1a64(s):
    h = 0xCBF29CE484222645
    for b in s.encode() if isinstance(s, str) else s:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


class FB:
    """Minimal FlatBuffer table reader."""

    def __init__(self, d, pos=None):
        self.d = d
        self.pos = struct.unpack_from('<I', d, 0)[0] if pos is None else pos
        vt = self.pos - struct.unpack_from('<i', d, self.pos)[0]
        vl = struct.unpack_from('<H', d, vt)[0]
        self.fields = [struct.unpack_from('<H', d, vt + 4 + 2 * i)[0] for i in range((vl - 4) // 2)]

    def _off(self, i):
        return self.pos + self.fields[i] if i < len(self.fields) and self.fields[i] else None

    def scalar(self, i, fmt, default=0):
        o = self._off(i)
        return default if o is None else struct.unpack_from('<' + fmt, self.d, o)[0]

    def _vec(self, i):
        o = self._off(i)
        if o is None:
            return None, 0
        v = o + struct.unpack_from('<I', self.d, o)[0]
        return v + 4, struct.unpack_from('<I', self.d, v)[0]

    def vec_scalar(self, i, fmt):
        p, n = self._vec(i)
        return list(struct.unpack_from(f'<{n}{fmt}', self.d, p)) if n else []

    def vec_bytes(self, i):
        p, n = self._vec(i)
        return self.d[p:p + n] if n else b''

    def vec_tables(self, i):
        p, n = self._vec(i)
        return [FB(self.d, p + 4 * k + struct.unpack_from('<I', self.d, p + 4 * k)[0]) for k in range(n)]

    def vec_strings(self, i):
        p, n = self._vec(i)
        out = []
        for k in range(n):
            s = p + 4 * k + struct.unpack_from('<I', self.d, p + 4 * k)[0]
            ln = struct.unpack_from('<I', self.d, s)[0]
            out.append(self.d[s + 4:s + 4 + ln].decode())
        return out


class Trinity:
    def __init__(self, romfs):
        self.fs = romfs
        off, size = romfs.find('arc/data.trpfd')
        fd = FB(romfs.read(off, size))
        self.hashes = fd.vec_scalar(0, 'Q')
        self.packs = fd.vec_strings(1)
        self.file_pack = [t.scalar(0, 'Q') for t in fd.vec_tables(2)]
        self.pack_size = [t.scalar(0, 'Q') for t in fd.vec_tables(3)]
        self.index = {h: i for i, h in enumerate(self.hashes)}
        self.pfs_off, _ = romfs.find('arc/data.trpfs')
        hdr = romfs.read(self.pfs_off, 0x10)
        assert hdr[:7] == b'ONEPACK', hdr
        tbl_off = struct.unpack_from('<Q', hdr, 8)[0]
        # the table is at the end of the file; read generously
        _, pfs_size = romfs.find('arc/data.trpfs')
        tbl = FB(romfs.read(self.pfs_off + tbl_off, pfs_size - tbl_off))
        names = tbl.vec_scalar(0, 'Q')
        offs = tbl.vec_scalar(1, 'Q')
        self.pack_off = dict(zip(names, offs))
        self._ooz = None

    def has(self, path):
        return fnv1a64(path) in self.index

    def pack_of(self, h):
        return self.packs[self.file_pack[self.index[h]]]

    def read_pack(self, name):
        i = self.packs.index(name)
        off = self.pack_off[fnv1a64(name)]
        return FB(self.fs.read(self.pfs_off + off, self.pack_size[i]))

    def get_hash(self, h):
        pack = self.read_pack(self.pack_of(h))
        hs = pack.vec_scalar(0, 'Q')
        f = pack.vec_tables(1)[hs.index(h)]
        enc = f.scalar(1, 'b', -1)
        size = f.scalar(3, 'Q')
        data = f.vec_bytes(4)
        if enc == -1:
            return data
        if enc == 3:
            return self.oodle(data, size)
        raise ValueError(f'unknown encryption type {enc}')

    def get(self, path):
        return self.get_hash(fnv1a64(path))

    def oodle(self, src, size):
        if self._ooz is None:
            self._ooz = ctypes.CDLL(os.path.abspath(OOZ))
            self._ooz.Ooz_Decompress.restype = ctypes.c_int
        dst = ctypes.create_string_buffer(size + 64)
        n = self._ooz.Ooz_Decompress(src, ctypes.c_int(len(src)), dst, ctypes.c_size_t(size))
        if n != size:
            raise ValueError(f'oodle: got {n}, want {size}')
        return dst.raw[:size]


def open_trinity(argv):
    keys_p, btik, bnca, utik, unca = argv[:5]
    return Trinity(PatchedRomFs(load_keys(keys_p), btik, bnca, utik, unca))


if __name__ == '__main__':
    t = open_trinity(sys.argv[1:6])
    cmd, *rest = sys.argv[6:]
    if cmd == 'has':
        for p in rest:
            h = fnv1a64(p)
            print(f'{h:016x}  {"yes" if h in t.index else "no ":3}  {p}' + (f'  [{t.pack_of(h)}]' if h in t.index else ''))
    elif cmd in ('get', 'gethash'):
        h = fnv1a64(rest[0]) if cmd == 'get' else int(rest[0], 16)
        data = t.get_hash(h)
        open(rest[1], 'wb').write(data)
        print(f'{rest[0]}: {len(data)} bytes -> {rest[1]}')
