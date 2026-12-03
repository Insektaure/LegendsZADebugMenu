"""Read files from an update NCA's RomFS, merging it with the base NCA and handling the
compressed patch layer (BKTR compression table) introduced with newer SDKs.

Layering of the update's RomFS section (as in Atmosphere's NCA driver):
  raw update section --AesCtrEx--> patch storage
  indirect table: virtual offset -> base section (decrypted AesCtr) | patch storage
  IVFC level 5 (data) of the virtual storage = compressed storage body + compression table at its end
  compressed storage (LZ4 per entry) = the RomFS image

Usage:
  romfs_patch.py <prod.keys> <base.tik> <base.nca> <upd.tik> <upd.nca> ls [dir]
  romfs_patch.py <prod.keys> <base.tik> <base.nca> <upd.tik> <upd.nca> get <romfs path> <out file>
Keys are only used in-process and never printed.
"""
import bisect
import struct
import sys

import lz4.block
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

NODE = 0x4000


def load_keys(path):
    keys = {}
    for line in open(path):
        if '=' in line:
            k, v = (x.strip() for x in line.split('=', 1))
            keys[k] = bytes.fromhex(v)
    return keys


def ecb_dec(key, data):
    d = Cipher(algorithms.AES(key), modes.ECB()).decryptor()
    return d.update(data) + d.finalize()


def xts_dec(key, data, sector_size=0x200):
    out = bytearray()
    for i in range(0, len(data), sector_size):
        tweak = (i // sector_size).to_bytes(16, 'big')
        d = Cipher(algorithms.AES(key), modes.XTS(tweak)).decryptor()
        out += d.update(data[i:i + sector_size]) + d.finalize()
    return bytes(out)


def bucket(tbl, esize, parse):
    """Parse a BKTR bucket tree (single L1 node). Returns (offsets, entries, end_offset)."""
    _, count, end = struct.unpack_from('<IIQ', tbl, 0)
    entries = []
    for s in range(count):
        so = NODE * (1 + s)
        _, n, _ = struct.unpack_from('<IIQ', tbl, so)
        entries += [parse(tbl, so + 0x10 + esize * i) for i in range(n)]
    return [e[0] for e in entries], entries, end


class Section:
    """One NCA section, AES-CTR(-Ex) decrypted on the fly."""

    def __init__(self, keys, tik, path, section=1):
        self.f = open(path, 'rb')
        hdr = xts_dec(keys['header_key'], self.f.read(0xC00))
        assert hdr[0x200:0x204] == b'NCA3', 'bad NCA header'
        keygen = max(hdr[0x206], hdr[0x220])
        rev = keygen - 1 if keygen else 0
        self.key = ecb_dec(keys[f'titlekek_{rev:02x}'], open(tik, 'rb').read()[0x180:0x190])
        start, _ = struct.unpack_from('<II', hdr, 0x240 + 0x10 * section)
        self.base = start * 0x200
        self.fs = fs = hdr[0x400 + 0x200 * section:0x600 + 0x200 * section]
        self.upper = fs[0x140:0x148][::-1]
        self.levels = [struct.unpack_from('<QQ', fs, 0x18 + 0x18 * i) for i in range(6)]
        self.ind = struct.unpack_from('<QQ', fs, 0x100)
        self.ctr = struct.unpack_from('<QQ', fs, 0x120)
        self.comp = struct.unpack_from('<QQ', fs, 0x178)
        self.ctr_offs = None

    def raw(self, off, size, generation=None):
        a = off & ~0xF
        pad = off - a
        n = (pad + size + 0xF) & ~0xF
        self.f.seek(self.base + a)
        data = self.f.read(n)
        upper = bytearray(self.upper)
        if generation is not None:
            upper[4:8] = generation.to_bytes(4, 'big')
        ctr = bytes(upper) + ((self.base + a) >> 4).to_bytes(8, 'big')
        d = Cipher(algorithms.AES(self.key), modes.CTR(ctr)).decryptor()
        return (d.update(data) + d.finalize())[pad:pad + size]

    def patch(self, off, size):
        """AesCtrEx read: honours per-range generation / plaintext flags."""
        if self.ctr_offs is None:
            self.ctr_offs, self.ctr_entries, self.ctr_end = bucket(
                self.raw(*self.ctr), 0x10,
                lambda b, o: (struct.unpack_from('<Q', b, o)[0], b[o + 8], struct.unpack_from('<i', b, o + 12)[0]))
        out = bytearray()
        while size:
            i = bisect.bisect_right(self.ctr_offs, off) - 1
            nxt = self.ctr_offs[i + 1] if i + 1 < len(self.ctr_offs) else self.ctr_end
            n = min(size, nxt - off)
            if n <= 0:
                raise ValueError(f'patch read {off:#x} past AesCtrEx end {self.ctr_end:#x}')
            _, plain, gen = self.ctr_entries[i]
            if plain == 1:
                self.f.seek(self.base + off)
                out += self.f.read(n)
            else:
                out += self.raw(off, n, gen)
            off += n
            size -= n
        return bytes(out)


class PatchedRomFs:
    def __init__(self, keys, base_tik, base_nca, upd_tik, upd_nca):
        self.b = Section(keys, base_tik, base_nca)
        self.u = u = Section(keys, upd_tik, upd_nca)
        self.ind_offs, self.ind_entries, self.ind_end = bucket(
            u.raw(*u.ind), 0x14, lambda b, o: struct.unpack_from('<QQi', b, o))
        self.data_off, self.data_size = u.levels[5]
        coff, csize = u.comp
        if csize:
            tbl = self.vread(self.data_off + coff, csize)
            self.c_offs, self.c_entries, self.c_end = bucket(
                tbl, 0x18, lambda b, o: struct.unpack_from('<QQBbxxI', b, o))
        else:
            self.c_offs = None
        self.cache = {}
        self._parse_romfs()

    def vread(self, voff, size):
        """Read the virtual (base + patch) section storage."""
        out = bytearray()
        while size:
            i = bisect.bisect_right(self.ind_offs, voff) - 1
            v, p, storage = self.ind_entries[i]
            nxt = self.ind_offs[i + 1] if i + 1 < len(self.ind_offs) else self.ind_end
            n = min(size, nxt - voff)
            if n <= 0:
                raise ValueError(f'virtual read {voff:#x} past indirect end {self.ind_end:#x}')
            src = p + (voff - v)
            out += self.u.patch(src, n) if storage == 1 else self.b.raw(src, n)
            voff += n
            size -= n
        return bytes(out)

    def _block(self, i):
        if i in self.cache:
            return self.cache[i]
        virt, phys, ctype, _, psize = self.c_entries[i]
        nxt = self.c_offs[i + 1] if i + 1 < len(self.c_offs) else self.c_end
        vsize = nxt - virt
        if ctype == 0:
            data = self.vread(self.data_off + phys, vsize)
        elif ctype == 1:
            data = bytes(vsize)
        elif ctype == 3:
            data = lz4.block.decompress(self.vread(self.data_off + phys, psize), uncompressed_size=vsize)
        else:
            raise ValueError(f'unsupported compression type {ctype}')
        if len(self.cache) > 64:
            self.cache.clear()
        self.cache[i] = data
        return data

    def read(self, off, size):
        """Read the RomFS image (after decompression)."""
        if self.c_offs is None:
            return self.vread(self.data_off + off, size)
        out = bytearray()
        while size:
            i = bisect.bisect_right(self.c_offs, off) - 1
            blk = self._block(i)
            rel = off - self.c_offs[i]
            n = min(size, len(blk) - rel)
            out += blk[rel:rel + n]
            off += n
            size -= n
        return bytes(out)

    def _parse_romfs(self):
        h = struct.unpack_from('<10Q', self.read(0, 0x50))
        assert h[0] == 0x50, f'bad RomFS header size {h[0]:#x}'
        self.dmeta = self.read(h[3], h[4])
        self.fmeta = self.read(h[7], h[8])
        self.fdata = h[9]

    def _dir(self, path):
        cur = 0
        for name in [p for p in path.split('/') if p]:
            child = struct.unpack_from('<I', self.dmeta, cur + 8)[0]
            while child != 0xFFFFFFFF:
                nl = struct.unpack_from('<I', self.dmeta, child + 0x14)[0]
                if self.dmeta[child + 0x18:child + 0x18 + nl].decode() == name:
                    break
                child = struct.unpack_from('<I', self.dmeta, child + 4)[0]
            else:
                raise FileNotFoundError(name)
            cur = child
        return cur

    def ls(self, path=''):
        cur = self._dir(path)
        d = struct.unpack_from('<I', self.dmeta, cur + 8)[0]
        while d != 0xFFFFFFFF:
            nl = struct.unpack_from('<I', self.dmeta, d + 0x14)[0]
            yield self.dmeta[d + 0x18:d + 0x18 + nl].decode() + '/', 0
            d = struct.unpack_from('<I', self.dmeta, d + 4)[0]
        f = struct.unpack_from('<I', self.dmeta, cur + 0xC)[0]
        while f != 0xFFFFFFFF:
            _, sib, doff, size, _, nl = struct.unpack_from('<IIQQII', self.fmeta, f)
            yield self.fmeta[f + 0x20:f + 0x20 + nl].decode(), size
            f = sib

    def find(self, path):
        parts = [p for p in path.split('/') if p]
        cur = self._dir('/'.join(parts[:-1]))
        f = struct.unpack_from('<I', self.dmeta, cur + 0xC)[0]
        while f != 0xFFFFFFFF:
            _, sib, doff, size, _, nl = struct.unpack_from('<IIQQII', self.fmeta, f)
            if self.fmeta[f + 0x20:f + 0x20 + nl].decode() == parts[-1]:
                return self.fdata + doff, size
            f = sib
        raise FileNotFoundError(parts[-1])


if __name__ == '__main__':
    keys_p, btik, bnca, utik, unca, cmd, *rest = sys.argv[1:]
    fs = PatchedRomFs(load_keys(keys_p), btik, bnca, utik, unca)
    if cmd == 'ls':
        for name, size in fs.ls(rest[0] if rest else ''):
            print(f'{size:>12}  {name}')
    elif cmd == 'get':
        off, size = fs.find(rest[0])
        with open(rest[1], 'wb') as o:
            for p in range(0, size, 1 << 24):
                o.write(fs.read(off + p, min(1 << 24, size - p)))
        print(f'{rest[0]}: {size} bytes -> {rest[1]}')
