"""Extract the ExeFS (PFS0, section 0) of a program NCA.

Usage: exefs.py <prod.keys> <ticket.tik> <program.nca> <out dir>
Keys are only used in-process and never printed.
"""
import os
import struct
import sys

from romfs_patch import Section, load_keys


def main():
    keys_p, tik, nca, out = sys.argv[1:]
    s = Section(load_keys(keys_p), tik, nca, section=0)
    # PFS0 superblock (hash data) at fs header +0x8: master hash, block size, layer count,
    # hash table (offset, size) @0x30, pfs0 @0x40 (offset, size)
    pfs_off, pfs_size = struct.unpack_from('<QQ', s.fs, 0x40)
    hdr = s.raw(pfs_off, 0x10)
    assert hdr[:4] == b'PFS0', f'no PFS0 at {pfs_off:#x}'
    n, strsz = struct.unpack_from('<II', hdr, 4)
    meta = s.raw(pfs_off, 0x10 + 0x18 * n + strsz)
    strtab = meta[0x10 + 0x18 * n:]
    data_base = pfs_off + 0x10 + 0x18 * n + strsz
    os.makedirs(out, exist_ok=True)
    for i in range(n):
        off, size, name_off = struct.unpack_from('<QQI', meta, 0x10 + 0x18 * i)
        name = strtab[name_off:strtab.index(b'\0', name_off)].decode()
        with open(os.path.join(out, name), 'wb') as f:
            f.write(s.raw(data_base + off, size))
        print(f'{size:>10}  {name}')


if __name__ == '__main__':
    main()
