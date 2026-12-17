#!/usr/bin/env python3
"""qt-equality.py QT_BINARY MODULE.wasm CAPS REQUESTS.jsonl...: every request through the real-Qt native build and the
wasm module (tools/run-module.js); the answers must be equal (the "module" field aside). Prints per file and exits 1
on any difference."""
import json, subprocess, sys, os
qt, wasm, caps = sys.argv[1:4]
runner = os.path.join(os.path.dirname(os.path.abspath(__file__)), "run-module.js")
bad = 0
for f in sys.argv[4:]:
    inp = open(f, encoding="utf-8").read()
    n = sum(1 for l in inp.splitlines() if l.strip())
    q = subprocess.run([qt], input=inp, capture_output=True, text=True).stdout.splitlines()
    w = subprocess.run(["node", runner, wasm, caps], input=inp, capture_output=True, text=True).stdout.splitlines()[1:]
    norm = lambda l: json.dumps({k: v for k, v in json.loads(l).items() if k != "module"}, sort_keys=True)
    same = sum(norm(a) == norm(b) for a, b in zip(q, w))
    print(f"{os.path.basename(f):40} qt==wasm {same} of {n} (qt {len(q)}, wasm {len(w)})")
    bad += same != n or len(q) != n or len(w) != n
sys.exit(1 if bad else 0)
