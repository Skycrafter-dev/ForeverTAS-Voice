#!/usr/bin/env python3
"""selftest-expect.py REFERENCE_BINARY CASES.jsonl: rewrite every self-test expectation from a reference build of the
same sources (the real-Qt native build: tools/build-native-qt.sh), so the bundled self-test checks the qtlite/wasm
module against Qt. expect = the answer without the keys the host ignores; "must" = not a program and no options."""
import json, subprocess, sys, os
ref, path = sys.argv[1:3]
cases = [json.loads(l) for l in open(path, encoding="utf-8") if l.strip()]
out = subprocess.run([ref], input="".join(json.dumps(c["request"], ensure_ascii=False) + "\n" for c in cases),
                     capture_output=True, text=True, check=True).stdout.splitlines()
assert len(out) == len(cases), (len(out), len(cases))
IGN = {"say", "repaired", "debug", "id", "module", "interface", "context_revision"}
changed = 0
for c, line in zip(cases, out):
    e = {k: v for k, v in json.loads(line).items() if k not in IGN}
    changed += e != c["expect"]
    c["expect"] = e; c["must"] = e.get("kind") != "program" and not e.get("options")
open(path, "w", encoding="utf-8").write("".join(json.dumps(c, ensure_ascii=False, sort_keys=True) + "\n" for c in cases))
print(len(cases), "cases,", changed, "expectations changed")
