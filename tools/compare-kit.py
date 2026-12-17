#!/usr/bin/env python3
"""compare-kit.py FV_NATIVE KIT_PROBE KIT_PROGRAM_PROBE TEXTS...: the module's answers vs the in-app grammar's
(kit probes) on every text of the given JSONL files; prints the counts and the first differences."""
import json, subprocess, sys, os
fv, probe, pprobe = sys.argv[1:4]
texts = []
for f in sys.argv[4:]:
    for l in open(f):
        if l.strip(): texts.append(json.loads(l)["text"])
texts = sorted(set(texts))
env = dict(os.environ, LD_LIBRARY_PATH=os.environ.get("QT_LIB", ""))
inp = "".join(json.dumps({"transcript": t}) + "\n" for t in texts)
run = lambda b, s: subprocess.run([b], input=s, capture_output=True, text=True, env=env, check=True).stdout.splitlines()
mod = [json.loads(x) for x in run(fv, "".join(json.dumps({"id": str(i), "transcript": t}) + "\n" for i, t in enumerate(texts)))]
prog = [json.loads(x) for x in run(pprobe, inp)]
single = [json.loads(x) for x in run(probe, inp)]
DEFAULT = {"arg": "", "compare_ref": 0, "followup": 0, "integer": 0, "option_value": "", "predicate": [2, 1], "rate": 0}
def kit_steps(p):
    out = []
    for s in p.get("program", []):
        if s.get("step") == "command":
            a = {k: v for k, v in s.items() if k not in ("step", "route", "effect") and DEFAULT.get(k, object()) != v}
            out.append({"capability": s["route"], "args": a})
        else:
            f = {k: v for k, v in s.items() if k != "step"}
            k = s["step"]
            if k == "target": out.append({"capability": "setup.box_target", "args": {}})
            elif k == "window": out.append({"capability": "setup.input_window", "args": {"from_ms": round(f["from_s"] * 1000), "to_ms": round(f["to_s"] * 1000)}})
            elif k == "box_size":
                a = {"length_m": f["length_m"], "width_m": f["width_m"]}
                if f.get("height_m") is not None: a["height_m"] = f["height_m"]
                out.append({"capability": "setup.box_size", "args": a})
            else: out.append({"capability": "setup." + k, "args": f})
    return out
same = diff = 0; shown = 0
for t, m, p, one in zip(texts, mod, prog, single):
    a = m.get("steps", []) if m.get("kind") == "program" else []
    b = kit_steps(p)
    if not b and one.get("route"):
        b = [{"capability": one["route"], "args": {k: v for k, v in one.items() if k not in ("route", "effect") and DEFAULT.get(k, object()) != v}}]
    if a == b: same += 1
    else:
        diff += 1
        if shown < 8: shown += 1; print("DIFF", t, "\n  module", json.dumps(a)[:200], "\n  kit   ", json.dumps(b)[:200])
print(f"texts {len(texts)} same {same} different {diff}")
