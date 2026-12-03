"""Disassemble main at an offset. Usage: dis.py <main NSO> <hex offset> [count]"""
import sys, capstone
from nso import load_nso
img, info = load_nso(sys.argv[1])
off = int(sys.argv[2], 16); n = int(sys.argv[3]) if len(sys.argv) > 3 else 40
md = capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)
for i in md.disasm(img[off:off + 4 * n], off):
    print(f'{i.address:#9x}  {i.bytes.hex()}  {i.mnemonic:8} {i.op_str}')
