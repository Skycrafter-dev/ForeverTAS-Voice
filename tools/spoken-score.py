#!/usr/bin/env python3
"""spoken-score.py MODULE.wasm CAPS TRACES.jsonl TRUTH.json [SESSION.json]: real spoken finals (mse N-best traces with labels)
through both app flows (readings then speech; one speech request with the N-best); see the body."""
"""spoken.py MODULE CAPS TRACES TRUTH [mikael.json]: spoken finals through both app flows.
rc: readings request (bind rounds) -> disagree/choices stop, else speech request (native final, stable as recorded).
module: one speech request with the N-best as alternatives (bind rounds); the answer is the decision.
Scores catalog90+natural96 against labels (runs right / RUNS WRONG / negatives acted / nothing ran)."""
import json, subprocess, sys, collections, os
mod, caps, traces, truthf = sys.argv[1:5]
def run(reqs):
    p = subprocess.run(["node", os.path.join(os.path.dirname(os.path.abspath(__file__)), "run-module.js"), mod, caps], input="".join(json.dumps(q) + "\n" for q in reqs), capture_output=True, text=True)
    return [json.loads(x) for x in p.stdout.splitlines()[1:]]
def bound(reqs):
    out = [None] * len(reqs); pend = list(range(len(reqs)))
    for _ in range(6):
        if not pend: break
        nxt = []
        for i, a in zip(pend, run([reqs[i] for i in pend])):
            if a.get("kind") == "bind": reqs[i]["bindings"] = reqs[i].get("bindings", []) + [{"intent": x, "bound": x} for x in a["intents"]]; nxt.append(i)
            else: out[i] = a
        pend = nxt
    return out
def base(i, mode, text): return {"interface": 1, "id": f"r{i}", "context": {}, "context_revision": 0, "mode": mode, "final": True, "transcript": text}
def flows(items):
    """items: (final, alts[(text,score)], stable) -> {flow: answer or status string}"""
    rd = bound([dict(base(i, "readings", f), alternatives=[{"text": t, "logprob": s} for t, s in alts], permit_navigation=True, rank_only=False) for i, (f, alts, st) in enumerate(items)])
    sp = {}
    for i, (f, alts, st) in enumerate(items):
        h = rd[i].get("status_hint")
        if h in ("disagree", "choices"): continue
        if h == "navigate": continue
        text = rd[i].get("chosen_text", f) if h == "agree" else f
        sp[i] = dict(base(i, "speech", text), confidence=None, native_final=True, stable=st, preview_staged=False)
    spa = dict(zip(sp, run(list(sp.values()))))
    rc = []
    for i in range(len(items)):
        h = rd[i].get("status_hint")
        rc.append({"kind": "clarify", "status_hint": h} if h == "choices" else ({"kind": "refuse", "status_hint": h} if h == "disagree" else (spa.get(i) or {"kind": "navigate"})))
    mo = bound([dict(base(i, "speech", f), confidence=None, native_final=True, stable=st, preview_staged=False,
                     alternatives=[{"text": t, "logprob": s} for t, s in alts]) for i, (f, alts, st) in enumerate(items)])
    return {"rc": rc, "module": mo}
def steps(a): return json.dumps(a.get("steps"), sort_keys=True) if a.get("kind") == "program" else None
def runs(a): return a.get("kind") == "program" and not a.get("uncertain")
clips = {json.loads(l)["key"]: json.loads(l) for l in open(traces)}
truth = [t for t in json.load(open(truthf)) if t["pack"] in ("catalog90", "natural96")]
want = [steps(a) for a in run([base(0, "typed", t["canonical"]) for t in truth])]
def stab(c):
    tr = [p["text"] for p in c.get("partial_trace") or []]
    return len(tr) >= 2 and tr[-1] == tr[-2] and c["text"] == tr[-1]
items = [(clips[t["id"]]["text"], [(h["text"], h["total"]) for h in (clips[t["id"]].get("nbest") or [])], stab(clips[t["id"]])) for t in truth]
F = flows(items)
for flow, ans in F.items():
    o = collections.Counter(); bad = []
    for t, a, w in zip(truth, ans, want):
        neg = t["target_id"] in ("refuse", "clarify")
        if runs(a):
            if neg: o["NEG ACTED"] += 1; bad.append((t["spoken"], steps(a)))
            elif steps(a) == w: o["runs right"] += 1
            else: o["RUNS WRONG"] += 1; bad.append((t["spoken"], steps(a)))
        elif not neg: o["card" if a.get("kind") == "clarify" or a.get("uncertain") else "nothing ran"] += 1
    print(f"252 clips, flow {flow:7}", dict(o))
    for b in bad: print("     ", b[0], "->", (b[1] or "")[:140])
if len(sys.argv) > 5:
    ev = json.load(open(sys.argv[5]))
    m = [(e["final_transcript"], [(a["text"], a["score"]) for a in e["ranked_alternatives"] or []], bool(e.get("final_repeated"))) for e in ev if e.get("final_transcript")]
    F = flows(m)
    for (f, alts, st), a, b in zip(m, F["rc"], F["module"]):
        sh = lambda x: (x.get("kind"), x.get("status_hint"), [s["capability"] + " " + json.dumps({k: v for k, v in s["args"].items() if v not in ("", 0, None, [2, 1]) and k != "action"}) for s in x.get("steps", [])][:3], (x.get("reason") or "")[:70])
        print("MIKAEL", f, "\n     rc    :", sh(a), "\n     module:", sh(b))
