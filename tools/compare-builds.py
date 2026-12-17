#!/usr/bin/env python3
"""compare-builds.py REFERENCE CANDIDATE TEXTS.jsonl...: run both fv-native builds on every text (the "text" key
of each JSONL row, or each line of a .txt file) and require byte-identical response lines.
Prints the count and the first differences; exit 1 when any line differs or a build fails."""
import json, subprocess, sys, os
ref, cand = sys.argv[1:3]
texts = []
for f in sys.argv[3:]:
    for l in open(f, encoding="utf-8"):
        l = l.rstrip("\n")
        if not l.strip(): continue
        texts.append(json.loads(l)["text"] if f.endswith(".jsonl") else l)
texts = sorted(set(texts))
inp = "".join(json.dumps({"id": str(i), "context_revision": i, "transcript": t}) + "\n" for i, t in enumerate(texts))
def run(b):
    p = subprocess.run([b], input=inp, capture_output=True, text=True, env=dict(os.environ, LD_LIBRARY_PATH=os.environ.get("QT_LIB", "")), timeout=600)
    if p.returncode != 0: print(f"{b}: exit {p.returncode}\n{p.stderr[-2000:]}"); sys.exit(1)
    return p.stdout.splitlines()
a, b = run(ref), run(cand)
diff = [i for i in range(len(texts)) if i >= len(a) or i >= len(b) or a[i] != b[i]]
for i in diff[:10]:
    print("TEXT", texts[i]); print("  ref ", a[i] if i < len(a) else "<missing>"); print("  cand", b[i] if i < len(b) else "<missing>")
print(f"texts {len(texts)} identical {len(texts) - len(diff)} different {len(diff)}")
sys.exit(1 if diff or len(a) != len(b) else 0)
