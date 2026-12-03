"""Guess function boundaries: walk back from an offset to the instruction after the previous RET/B (tail call)
that is followed by a prologue. Usage: funcstart.py <main NSO> <hex offset>..."""
import struct, sys
from nso import load_nso
img, info = load_nso(sys.argv[1])
def w(o): return struct.unpack_from('<I', img, o)[0]
def is_prologue(o):
    a = w(o)
    # sub sp, sp, #imm | stp x29, x30, [sp, #-N]! | stp xN, xM, [sp, #-N]! | pacibsp
    return (a & 0xFF0003FF) == 0xD10003FF or (a & 0xFFC003E0) == 0xA98003E0 or a == 0xD503237F
for arg in sys.argv[2:]:
    o = int(arg, 16)
    p = o
    while p > 0:
        p -= 4
        x = w(p)
        if x in (0xD65F03C0, 0xD65F0BFF, 0xD65F0FFF) or (x & 0xFC000000) == 0x14000000:  # ret / retab / b (tail call)
            q = p + 4
            while w(q) == 0xD503201F: q += 4  # nop padding
            if is_prologue(q):
                print(f'{arg}: function starts at {q:#x}'); break
