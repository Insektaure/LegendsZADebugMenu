"""Find BL/B callers of a function and pointers to it in data (vtables). Usage: callers.py <main NSO> <hex offset>..."""
import sys, numpy as np
from nso import load_nso
img, info = load_nso(sys.argv[1])
ts = info['text'][1] & ~3
w = np.frombuffer(img[:ts], dtype='<u4').astype(np.int64)
pc = np.arange(len(w), dtype=np.int64) * 4
isb = ((w & 0x7C000000) == 0x14000000)
imm = w & 0x3FFFFFF
imm = np.where(imm & (1 << 25), imm - (1 << 26), imm)
tgt = pc + imm * 4
import struct
# pointers in data are R_AARCH64_RELATIVE relocations: slot <- base + addend (the slot itself holds 0)
mod0 = struct.unpack_from('<I', img, 4)[0]
dyn = mod0 + struct.unpack_from('<i', img, mod0 + 4)[0]
tags = {}
p = dyn
while True:
    t, v = struct.unpack_from('<QQ', img, p); p += 16
    if t == 0: break
    tags[t] = v
rela = np.frombuffer(img[tags[7]:tags[7] + tags[8]], dtype=[('off', '<u8'), ('info', '<u8'), ('add', '<i8')])
rel = rela[(rela['info'] & 0xFFFFFFFF) == 1027]
d0 = info['ro'][0]
raw = np.frombuffer(img[d0:d0 + ((len(img) - d0) & ~7)], dtype='<u8')
for a in sys.argv[2:]:
    t = int(a, 16)
    hits = np.nonzero(isb & (tgt == t))[0]
    calls = [f"{'bl' if w[i] & 0x80000000 else 'b'} {i*4:#x}" for i in hits]
    ptrs = [f'{int(o):#x}' for o in rel['off'][rel['add'] == t]]
    # RELR (DT_RELR) relocations keep the target offset in the slot itself
    ptrs += [f'{d0 + 8 * int(i):#x}' for i in np.nonzero(raw == t)[0]]
    print(f'{a}: calls: {" ".join(calls) or "-"} | data ptrs: {" ".join(ptrs) or "-"}')
