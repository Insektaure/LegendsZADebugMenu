"""Dump vtable slots (resolved through R_AARCH64_RELATIVE relocations). Usage: vtable.py <main NSO> <hex vtable> [count]"""
import struct, sys
import numpy as np
from nso import load_nso
img, info = load_nso(sys.argv[1])
mod0 = struct.unpack_from('<I', img, 4)[0]
dyn = mod0 + struct.unpack_from('<i', img, mod0 + 4)[0]
tags = {}; p = dyn
while True:
    t, v = struct.unpack_from('<QQ', img, p); p += 16
    if t == 0: break
    tags[t] = v
rela = np.frombuffer(img[tags[7]:tags[7] + tags[8]], dtype=[('off', '<u8'), ('info', '<u8'), ('add', '<i8')])
rel = {int(o): int(a) for o, i, a in rela if (i & 0xFFFFFFFF) == 1027}
vt = int(sys.argv[2], 16); n = int(sys.argv[3]) if len(sys.argv) > 3 else 40
for i in range(n):
    a = rel.get(vt + 8 * i)
    print(f'[{i:2}] +{8*i:#05x}  ' + (f'{a:#x}' if a is not None else f'(no reloc, raw {struct.unpack_from("<Q", img, vt + 8*i)[0]:#x})'))
