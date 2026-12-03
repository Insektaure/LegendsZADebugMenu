"""Convert an NSO to a minimal ELF64 (ET_DYN, no section headers) so Ghidra's ELF loader picks up the
dynamic table (imports, relocations) found through the MOD0 header.

Usage: nso2elf.py <main NSO> <out.elf>
"""
import struct
import sys

from nso import load_nso

PAGE = 0x1000


def main():
    src, out = sys.argv[1:]
    img, info = load_nso(src)
    mod0 = struct.unpack_from('<I', img, 4)[0]
    assert img[mod0:mod0 + 4] == b'MOD0', 'no MOD0'
    dyn = mod0 + struct.unpack_from('<i', img, mod0 + 4)[0]
    bss_end = mod0 + struct.unpack_from('<i', img, mod0 + 12)[0]
    eh_start = mod0 + struct.unpack_from('<i', img, mod0 + 16)[0]
    eh_end = mod0 + struct.unpack_from('<i', img, mod0 + 20)[0]

    tx, txs = info['text']
    ro, ros = info['ro']
    da, das = info['data']
    mem_end = max(bss_end, info['bss'][0] + info['bss'][1])

    # dynamic section size: count entries up to DT_NULL
    n = 0
    while struct.unpack_from('<Q', img, dyn + 16 * n)[0] != 0:
        n += 1
    dyn_size = 16 * (n + 1)

    phdrs = [
        # type, flags, offset, vaddr, filesz, memsz
        (1, 5, tx, tx, txs, txs),                       # PT_LOAD R-X
        (1, 4, ro, ro, ros, ros),                       # PT_LOAD R--
        (1, 6, da, da, das, mem_end - da),              # PT_LOAD RW- (+bss)
        (2, 6, dyn, dyn, dyn_size, dyn_size),           # PT_DYNAMIC
        (0x6474E550, 4, eh_start, eh_start, eh_end - eh_start, eh_end - eh_start),  # PT_GNU_EH_FRAME
    ]
    ehsize, phsize = 0x40, 0x38
    hdr_len = ehsize + phsize * len(phdrs)
    base = (hdr_len + PAGE - 1) & ~(PAGE - 1)  # file offset where the image starts

    eh = bytearray(ehsize)
    eh[:16] = b'\x7fELF\x02\x01\x01' + bytes(9)
    struct.pack_into('<HHIQQQIHHHHHH', eh, 16, 3, 183, 1, 0, ehsize, 0, 0, ehsize, phsize, len(phdrs), 0x40, 0, 0)
    ph = b''.join(struct.pack('<IIQQQQQQ', t, f, base + o, v, v, fs, ms, PAGE if t == 1 else 8)
                  for t, f, o, v, fs, ms in phdrs)
    with open(out, 'wb') as f:
        f.write(eh + ph)
        f.write(bytes(base - hdr_len))
        f.write(img)
    print(f'{out}: build id {info["build_id"][:16]}, dynamic @{dyn:#x} ({n} entries), mem end {mem_end:#x}')


if __name__ == '__main__':
    main()
