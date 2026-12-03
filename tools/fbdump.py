"""Heuristic FlatBuffer explorer: find tables that reference a given string and dump their fields.
Usage: fbdump.py <file> <string>..."""
import struct, sys
d = open(sys.argv[1], 'rb').read()

def string_at(p):
    if p + 4 > len(d): return None
    n = struct.unpack_from('<I', d, p)[0]
    if 0 < n < 200 and p + 4 + n < len(d) and d[p + 4 + n] == 0:
        s = d[p + 4:p + 4 + n]
        if all(32 <= c < 127 for c in s): return s.decode()
    return None

def table(pos):
    vt = pos - struct.unpack_from('<i', d, pos)[0]
    if not (0 <= vt < len(d) - 4): return None
    vl, ol = struct.unpack_from('<HH', d, vt)
    if vl < 4 or vl > 200 or vl % 2: return None
    return [struct.unpack_from('<H', d, vt + 4 + 2 * i)[0] for i in range((vl - 4) // 2)], ol

def describe(pos, depth=0, maxdepth=2):
    t = table(pos)
    if not t: return
    fields, ol = t
    ind = '  ' * depth
    for i, fo in enumerate(fields):
        if not fo: continue
        a = pos + fo
        u = struct.unpack_from('<I', d, a)[0] if a + 4 <= len(d) else None
        tgt = a + u if u is not None else None
        s = string_at(tgt) if tgt and tgt < len(d) else None
        extra = ''
        if s is not None: extra = f' -> "{s}"'
        print(f'{ind}[{i}] +{fo:#x}: u32={u:#x} i32={struct.unpack_from("<i", d, a)[0]} f32={struct.unpack_from("<f", d, a)[0]:.4g}{extra}')
        if s is None and tgt and tgt < len(d) and depth < maxdepth:
            n = struct.unpack_from('<I', d, tgt)[0]
            if table(tgt):
                print(f'{ind}  (table)'); describe(tgt, depth + 2, maxdepth)
            elif 0 < n < 64:
                # vector of offsets?
                for k in range(min(n, 8)):
                    e = tgt + 4 + 4 * k + struct.unpack_from('<I', d, tgt + 4 + 4 * k)[0]
                    if e < len(d) and table(e):
                        print(f'{ind}  (vec[{k}] table)'); describe(e, depth + 2, maxdepth)

for name in sys.argv[2:]:
    enc = struct.pack('<I', len(name)) + name.encode() + b'\0'
    sp = d.find(enc)
    if sp < 0: print('not found', name); continue
    # tables whose field points at this string
    for p in range(0, len(d) - 4, 4):
        if p + struct.unpack_from('<I', d, p)[0] == sp:
            for start in range(p - 4, max(p - 64, 0), -4):
                t = table(start)
                if t and any(start + fo == p for fo in t[0]):
                    print(f'== {name}: table @{start:#x}'); describe(start, 0); break
