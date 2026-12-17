#!/usr/bin/env python3
"""selftest-from-golden.py CASES.jsonl GOLDEN.jsonl[.gz]: rewrite each self-test case's "expect" from the golden answer
to the same request (compared without id and context_revision), so the bundled self-test follows the app's names after
a golden update. expect = the golden answer without the keys the host ignores; a clarify's question_id is the module's
own "q-<request id>"; "must" = the answer is not a program and offers no options. Fails if a case has no golden row."""
import json, sys, gzip
cases_path, gold = sys.argv[1], sys.argv[2]
op = gzip.open if gold.endswith(".gz") else open
key = lambda r: json.dumps({k: v for k, v in r.items() if k not in ("id", "context_revision")}, sort_keys=True, ensure_ascii=False)
answers = {}
for line in op(gold, "rt", encoding="utf-8"):
    if line.strip():
        row = json.loads(line); answers.setdefault(key(row["request"]), row["answer"])
IGN = {"say", "repaired", "debug", "id", "module", "interface", "context_revision"}
out, missing, changed = [], 0, 0
for line in open(cases_path, encoding="utf-8"):
    case = json.loads(line)
    ans = answers.get(key(case["request"]))
    if ans is None: missing += 1; print("no golden row:", case["request"]["transcript"]); continue
    exp = {k: v for k, v in ans.items() if k not in IGN}
    if "question_id" in exp: exp["question_id"] = "q-" + case["request"]["id"]
    changed += exp != case["expect"]
    case["expect"] = exp; case["must"] = exp.get("kind") != "program" and not exp.get("options")
    out.append(case)
if missing: sys.exit(f"{missing} cases without a golden row")
open(cases_path, "w", encoding="utf-8").write("".join(json.dumps(c, ensure_ascii=False, sort_keys=True) + "\n" for c in out))
print(f"{len(out)} cases, {changed} expectations changed")
