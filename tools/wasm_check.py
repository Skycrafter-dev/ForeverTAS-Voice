#!/usr/bin/env python3
"""wasm_check.py MODULE.wasm: zero imports, no start section, the interface 1 exports with exact signatures,
a memory with a maximum <= 512 pages. Prints what is wrong; exit 1 on any problem."""
import sys
b = open(sys.argv[1], "rb").read()
assert b[:8] == b"\0asm\1\0\0\0", "not a wasm 1 module"
def leb(i):
    r = s = 0
    while True:
        x = b[i]; i += 1; r |= (x & 0x7f) << s; s += 7
        if x < 0x80: return r, i
def name(i):
    n, i = leb(i); return b[i:i + n].decode(), i + n
i = 8; types = []; funcs = []; imports = 0; start = False; exports = {}; mem = None; nimp_funcs = 0
while i < len(b):
    sid = b[i]; size, i = leb(i + 1); end = i + size
    if sid == 1:
        n, j = leb(i)
        for _ in range(n):
            assert b[j] == 0x60; j += 1
            np, j = leb(j); ps = b[j:j + np]; j += np
            nr, j = leb(j); rs = b[j:j + nr]; j += nr
            types.append((bytes(ps), bytes(rs)))
    elif sid == 2:
        imports, j = leb(i)
        for _ in range(imports):
            mod, j = name(j); nm, j = name(j); kind = b[j]; j += 1
            print("IMPORT", mod, nm, kind)
            if kind == 0: t, j = leb(j); funcs.append(t); nimp_funcs += 1
            elif kind == 1: j += 1; fl = b[j]; j += 1; _, j = leb(j); j = leb(j)[1] if fl & 1 else j
            elif kind == 2: fl = b[j]; j += 1; _, j = leb(j); j = leb(j)[1] if fl & 1 else j
            elif kind == 3: j += 2
    elif sid == 3:
        n, j = leb(i)
        for _ in range(n): t, j = leb(j); funcs.append(t)
    elif sid == 5:
        n, j = leb(i); flag = b[j]; j += 1; mn, j = leb(j); mx = None
        if flag & 1: mx, j = leb(j)
        mem = (mn, mx)
    elif sid == 7:
        n, j = leb(i)
        for _ in range(n):
            nm, j = name(j); kind = b[j]; j += 1; idx, j = leb(j); exports[nm] = (kind, idx)
    elif sid == 8:
        start = True
    i = end
I32, I64 = 0x7f, 0x7e
want = {"fv_interface": ((), (I32,)), "fv_alloc": ((I32,), (I32,)), "fv_free": ((I32, I32), ()),
        "fv_init": ((I32, I32), (I64,)), "fv_understand": ((I32, I32), (I64,)), "fv_selftest": ((), (I64,)), "fv_info": ((), (I64,))}
bad = []
if imports: bad.append(f"{imports} imports (must be 0)")
if start: bad.append("start section present (use _initialize)")
if mem is None: bad.append("no memory defined")
elif mem[1] is None or mem[1] > 512: bad.append(f"memory maximum {mem[1]} (must be set, <= 512 pages)")
if exports.get("memory", (None,))[0] != 2: bad.append("memory not exported as 'memory'")
for nm, (ps, rs) in want.items():
    e = exports.get(nm)
    if not e or e[0] != 0: bad.append(f"export {nm} missing"); continue
    t = types[funcs[e[1]]]
    if t != (bytes(ps), bytes(rs)): bad.append(f"export {nm} has signature {t}, want {(bytes(ps), bytes(rs))}")
for m in bad: print("WASM:", m)
sys.exit(1 if bad else 0)
