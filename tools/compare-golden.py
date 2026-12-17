#!/usr/bin/env python3
"""compare-golden.py CANDIDATE GOLDEN.jsonl[.gz] [LIMIT]: run every golden request through CANDIDATE (fv-native or
tools/fv-wasm: requests on stdin, answers on stdout) and require each answer to equal the golden answer byte for byte
as compact JSON with sorted keys, ignoring "module", "say", "repaired" and "debug". Prints per-mode counts."""
import json, subprocess, sys, gzip, collections
cand, gold = sys.argv[1], sys.argv[2]
limit = int(sys.argv[3]) if len(sys.argv) > 3 else None
op = gzip.open if gold.endswith(".gz") else open
rows = [json.loads(l) for l in op(gold, "rt", encoding="utf-8") if l.strip()]
if limit: rows = rows[:limit]
inp = "".join(json.dumps(r["request"], ensure_ascii=False) + "\n" for r in rows)
out = subprocess.run([cand], input=inp, capture_output=True, text=True, timeout=7200).stdout.splitlines()
IGN = {"module", "say", "repaired", "debug"}
canon = lambda o: json.dumps({k: v for k, v in o.items() if k not in IGN}, sort_keys=True, ensure_ascii=False, separators=(",", ":"))
stats = collections.defaultdict(collections.Counter); shown = 0
for r, line in zip(rows, out + [""] * (len(rows) - len(out))):
    try: got = json.loads(line)
    except Exception: got = {"error": "no answer"}
    ok = canon(got) == canon(r["answer"])
    stats[r["mode"]]["same" if ok else "different"] += 1
    if not ok and shown < 8:
        shown += 1
        print("DIFF", r["mode"], json.dumps(r["request"].get("transcript"))[:100])
        print("  golden", canon(r["answer"])[:300]); print("  module", canon(got)[:300])
for m, c in sorted(stats.items()): print(f"{m:24} {dict(c)}")
tot = sum(sum(c.values()) for c in stats.values()); diff = sum(c["different"] for c in stats.values())
print(f"rows {tot} same {tot - diff} different {diff}")
sys.exit(1 if diff else 0)
