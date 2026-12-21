#!/usr/bin/env python3
"""A complete Basic distance launch is one exact host transaction, not a generic Start."""
import json
import subprocess
import sys
from pathlib import Path

wasm, caps, dest = sys.argv[1:4]
dest = Path(dest)
ready = json.loads(Path(caps).read_text())
if not any(x["name"] == "setup.distance_to_finish_v1" for x in ready["capabilities"]):
    ready["capabilities"].append(dict(name="setup.distance_to_finish_v1", safety="undoable", kind="setup"))
versioned = dest.with_suffix(".caps.json")
versioned.write_text(json.dumps(ready))
queries = []
canonical = "Run basic brute force distance to the finish at 8 seconds."
a = "Launch a Basic brute-force search to minimize distance remaining to the finish at eight seconds."
b = "Start basic bruteforce, minimizing the remaining distance to the finish as measured at 8000 ms."
c = "Run basic brute force for the smallest distance left to the finish at 8 s."
d = "Start a finish-distance search using Basic brute force at eight seconds."
Launch = [
    (canonical, 8000), (a, 8000), (b, 8000), (c, 8000), (d, 8000),
    ("Run Basic brute-force to get as close to the finish as possible at 5.5 seconds.", 5500),
    ("Launch basic brute force for distance to the finish as measured at five seconds and a half.", 5500),
    ("Start the search with Basic brute force to minimize the remaining distance to the finish at 8.01 seconds.", 8010),
    ("Start Basic brute-force at the smallest distance to the finish at 8 seconds.", None),
    ("Run a basic bruteforce search to minimize distance left to the finish at 8100 milliseconds.", 8100),
    ("Start a finish-distance search with basic bruteforce measured at a tenth of a second.", 100),
    ("Bruteforce distance to finish at 8 seconds", 8000),
    ("Run basic brute force distance to the finish at five seconds and a half.", 5500),
]
controls = [
    "Vootfalls distance to finish at eight seconds.",
    "Set brute force to minimize distance remaining to the finish, measured at 8 seconds.",
    "Use brute force and aim for the smallest distance left to the finish at 8 s.",
    "Set the search to brute force. Evaluate how close the car is to finishing at eight seconds.",
    "Configure basic brute force to minimize distance remaining to the finish at eight seconds.",
    "Start basic brute force for the time to finish at 8 seconds.",
    "Start basic brute force for distance travelled at 8 seconds.",
    "Start basic brute force for distance to checkpoint 1 at 8 seconds.",
    "Launch a tree search to minimize distance remaining to the finish at 8 seconds.",
    "Start a finish-distance search at 8 seconds.",
    "Don't run Basic brute force for distance to the finish at 8 seconds.",
    "Do not bruteforce distance to finish at 8 seconds.",
    "What if I bruteforce distance to finish at 8 seconds?",
    "Bruteforce distance to finish at 8 seconds?",
    "Run Basic brute force to minimize distance remaining at the finish without starting.",
    "Run Basic brute force to minimize distance remaining to the finish at 8.001 seconds.",
    "Run Basic brute force to minimize distance remaining to the finish at 0 seconds.",
    "Run Basic brute force to minimize distance remaining to the finish at 8001 ms.",
    "Run Basic brute force to minimize distance remaining to the finish at 8,001 seconds.",
    "Run Basic brute force to minimize distance remaining to the finish between 8 and 9 seconds.",
    "Run Basic brute force to minimize distance remaining to the finish after 8 seconds.",
    "Run Basic brute force to minimize distance remaining to the finish at 8 seconds on GPU.",
    "Run Basic brute force to minimize distance remaining to the finish at 8 seconds, then switch to Tree Search.",
    "Run basic brute force distance to the finish at 8 seconds, no wait.",
]
def request(t, mode, label=None, final=True):
    r = dict(interface=1, id=label or f"p40-distance-{len(queries)}-{mode}",
             context_revision=40000+len(queries), transcript=t, mode=mode, final=final, context={})
    if mode == "speech":
        r.update(native_final=True, confidence=-1, stable=True)
    return r
for t, expected in Launch+[(t, None) for t in controls]:
    for mode in ("typed", "speech"):
        queries.append((request(t, mode), expected))
def alternatives(label, primary, variants, expected, staged=False):
    r = request(primary, "speech", "p40-distance-"+label)
    r.update(alternatives=[dict(text=primary, logprob=-1)]+
             [dict(text=t, logprob=lp) for t,lp in variants],
             preview_staged=staged)
    queries.append((r,expected))

alternatives("old-disagree-time", canonical, [(canonical.replace("8 seconds","9 seconds"), -2)], "disagree")
alternatives("old-disagree-cancel", canonical, [("Do not "+canonical.lower(), -2)], "disagree")
alternatives("old-agree-time", canonical, [(canonical.replace("8 seconds","eight seconds"), -2)], 8000)
alternatives("weak-mismatch", canonical, [(canonical.replace("8 seconds","80 seconds"), -8)], 8000)
alternatives("launch-and-setup-only", a, [(controls[1], -1.7)], "disagree", staged=True)
alternatives("launch-and-unknown-suffix", a, [(a[:-1]+" on GPU.", -2)], "disagree")
alternatives("equivalent-milliseconds", a, [(b, -2),(c, -2.7),(d, -3.2)], 8000)
alternatives("unavailable-time-unit", a, [(a.replace("eight seconds","eight minutes"), -2)], "disagree")
alternatives("invalid-score", canonical, [(a, None)], "disagree")
alternatives("bounded-multi", a, [([b,c,d][i%3], -1.1-i/12) for i in range(11)], 8000)
alternatives("too-many", a, [(b, -1.1)]*12, "disagree")
prefix = request(a, "speech", "p40-distance-no-streaming-launch", final=False)
queries.append((prefix, None))

def run(capabilities):
    p = subprocess.run(["node", "tools/run-module.js", wasm, str(capabilities)],
                       input="".join(json.dumps(q)+"\n" for q,_ in queries), text=True, capture_output=True, check=True)
    rows = [json.loads(l) for l in p.stdout.splitlines()]
    assert rows.pop(0)["ok"] and len(rows)==len(queries)
    return rows

reports = []
for unsupported,(q, want),r in zip(run(caps), queries, run(versioned)):
    steps = r.get("steps",[])
    s = r.get("status_hint")
    kind = r["kind"]
    if isinstance(want,int):
        exact = kind=="program" and [x["capability"] for x in steps]==["setup.distance_to_finish_v1","search.start"]
        exact = exact and steps[0]["args"]==dict(at_ms=want) and steps[1]["args"]==dict(
            action="search.start", argument="", integer=0, opened_replay_seek=None, option_value="",
            pass_window=None, pickup_reference=0, predicate=[2,1], rate=0, replay_choice=None,
            replay_event=None, replay_followup=0)
        exact = exact and unsupported["kind"] != "program" and not unsupported.get("steps")
    elif want=="disagree":
        exact = kind=="refuse" and s=="disagree" and not steps
        if q.get("preview_staged"):
            exact = exact and r.get("restore_preview") is True
    else:
        exact = kind not in {"program","apply","bind"} and not steps and not r.get("prefix")
    reports.append(dict(request=q,expect=want,got=r,unsupported=unsupported,exact=exact))
    if not exact:
        print("MISMATCH", q["id"], q["transcript"], kind, s, steps)
dest.write_text("".join(json.dumps(r,ensure_ascii=False)+"\n" for r in reports))
n=sum(x["exact"] for x in reports)
print(f"{n}/{len(reports)} exact finish-distance assertions")
sys.exit(n!=len(reports))
