"""Fast string/address cross-references in an AArch64 NSO image (ADRP + ADD/LDR within the next 8 instructions).

Usage:
  xref.py <main NSO> str <substring>...     find strings containing <substring> and the code referencing them
  xref.py <main NSO> addr <hex offset>...   code referencing an exact address (offset in main)
Offsets printed are relative to main's start (add 0x7100000000 for the Ghidra project).
"""
import re
import sys

import numpy as np

from nso import load_nso

WINDOW = int(__import__("os").environ.get("XREF_WINDOW", "8"))


def build_refs(img, text_size):
    w = np.frombuffer(img[:text_size & ~3], dtype='<u4').astype(np.uint64)
    pc = np.arange(len(w), dtype=np.uint64) * 4
    is_adrp = (w & 0x9F000000) == 0x90000000
    rd = (w & 0x1F)
    immlo = (w >> 29) & 3
    immhi = (w >> 5) & 0x7FFFF
    imm = ((immhi << 2) | immlo).astype(np.int64)
    imm = np.where(imm & (1 << 20), imm - (1 << 21), imm)
    page = ((pc.astype(np.int64) & ~0xFFF) + (imm << 12))
    refs = {}
    # ADR Xd, label (pc-relative, +-1MB)
    is_adr = (w & 0x9F000000) == 0x10000000
    adr_t = pc.astype(np.int64) + imm
    for a, t in zip((np.nonzero(is_adr)[0] * 4).tolist(), adr_t[is_adr].tolist()):
        refs.setdefault(t, []).append(a)
    idx = np.nonzero(is_adrp)[0]
    for k in range(1, WINDOW + 1):
        j = idx + k
        j = j[j < len(w)]
        i = j - k
        nxt = w[j]
        rn = (nxt >> 5) & 0x1F
        same = rn == rd[i]
        # ADD Xd, Xn, #imm12 (64-bit, no shift)
        add = ((nxt & 0xFFC00000) == 0x91000000) & same
        # LDR/STR (unsigned offset) 64/32-bit and LDRB/STRB: scale by size
        ldst = ((nxt & 0x3B000000) == 0x39000000) & same
        size = (nxt >> 30) & 3
        off_add = (nxt >> 10) & 0xFFF
        off_ld = ((nxt >> 10) & 0xFFF) << size
        for mask, off in ((add, off_add), (ldst, off_ld)):
            sel = np.nonzero(mask)[0]
            tgt = page[i[sel]] + off[sel].astype(np.int64)
            for a, t in zip((j[sel] * 4).tolist(), tgt.tolist()):
                refs.setdefault(t, []).append(a)
    return refs


def main():
    path, cmd, *args = sys.argv[1:]
    img, info = load_nso(path)
    refs = build_refs(img, info['text'][1])
    if cmd == 'str':
        ro0, ros = info['ro']
        ro = img[ro0:ro0 + ros]
        for needle in args:
            for m in re.finditer(re.escape(needle.encode()), ro):
                s = m.start()
                while s > 0 and ro[s - 1] != 0:
                    s -= 1
                e = ro.index(b'\0', m.end())
                addr = ro0 + s
                text = ro[s:e].decode(errors='replace')
                hits = refs.get(addr, [])
                print(f'{addr:#x} {text!r}: ' + (' '.join(f'{a:#x}' for a in hits) if hits else '(no direct ref)'))
    elif cmd == 'addr':
        for a in args:
            t = int(a, 16)
            print(f'{t:#x}: ' + ' '.join(f'{x:#x}' for x in refs.get(t, [])))


if __name__ == '__main__':
    main()
