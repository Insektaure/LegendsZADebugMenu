"""Find code that materializes 64-bit constants (MOVZ/MOVK sequences), e.g. FNV-1a64 name hashes.
Usage: hashfind.py <main NSO> <name or 0xHASH>..."""
import sys, numpy as np
from nso import load_nso
from trinity import fnv1a64
img, info = load_nso(sys.argv[1])
w = np.frombuffer(img[:info['text'][1] & ~3], dtype='<u4').astype(np.int64)
ismov = ((w & 0x7F800000) == 0x52800000) | ((w & 0x7F800000) == 0x72800000)  # movz / movk (32/64)
hw = (w >> 21) & 3; imm = (w >> 5) & 0xFFFF; rd = w & 0x1F
for arg in sys.argv[2:]:
    h = int(arg, 16) if arg.startswith('0x') else fnv1a64(arg)
    chunks = [(h >> (16 * k)) & 0xFFFF for k in range(4)]
    # candidates: instruction writing the top chunk (hw=3)
    top = np.nonzero(ismov & (hw == 3) & (imm == chunks[3]))[0]
    hits = []
    for i in top:
        r = rd[i]; found = {3}
        for j in range(max(0, i - 8), min(len(w), i + 8)):
            if ismov[j] and rd[j] == r and imm[j] == chunks[hw[j]]: found.add(int(hw[j]))
        if len(found) == 4: hits.append(int(i) * 4)
    print(f'{arg} {h:#018x}: ' + ' '.join(f'{x:#x}' for x in hits[:12]))
