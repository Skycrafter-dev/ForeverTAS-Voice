#!/usr/bin/env python3
"""Contracts for whole timeline requests, typed and speech-final."""
from pathlib import Path
import collections
import json
import subprocess
import sys

wasm, caps, output = sys.argv[1:4]
cases = []

def case(text, cap="", **args):
    cases.append((text, cap, args))

def marker(text, kind, offset=0, number=0):
    case(text, "viewer.seek", replay_event={"kind": kind, "number": number, "offset_ms": offset})

for text, seconds in [
    ("At 5.2 seconds, please.", 5.2),
    ("Can I see it at 5.20 on the race clock?", 5.2),
    ("Jump to seven seconds on the race clock.", 7),
    ("Change my replay time to be four point six.", 4.6),
    ("I want the playback time to be at 5.6 again.", 5.6),
    ("The replay should be at 3.4 seconds.", 3.4),
    ("Take me to 6.50 on the race clock.", 6.5),
]:
    case(text, "viewer.seek", seconds=seconds)

marker("Put me at the pickup for checkpoint number one.", 6, number=1)
marker("Seek to the moment we cross checkpoint 3.", 6, number=3)
marker("Seek to the last checkpoint I passed before now.", 3)
marker("Jump to the last checkpoint we passed before now.", 3)
marker("Go to the next pickup minus 0.5 seconds.", 2, -500)
marker("Seek to the previous checkpoint, plus 120 milliseconds.", 3, 120)
marker("Stop the replay one tick before the final pickup.", 5, -10)
marker("Pause playback 130 ms before the last checkpoint.", 5, -130)
marker("Take me a fifth of a second past the first checkpoint.", 4, 200)
marker("Take me a quarter of a second before the next checkpoint.", 2, -250)
marker("I need my race to be at the previous checkpoint time.", 3)

for text, n in [
    ("Another second back.", 1000),
    ("One more second earlier, please.", 1000),
    ("Can you put my replay one more second earlier?", 1000),
    ("Go back in my run one more second.", 1000),
    ("Put the replay back by another 0.5 seconds.", 500),
    ("One more half second backwards please.", 500),
    ("Go back for another 300 milliseconds.", 300),
]:
    case(text, "viewer.rewind", integer=n)

for text, n in [
    ("Move to the next event in the input script.", 1),
    ("Jump me straight to the final input.", 2),
    ("Back one input event.", -1),
    ("Seek to the last input before the playhead.", -1),
    ("Can I see the last input on the timeline?", 2),
    ("Can I see the previous input event on the timeline?", -1),
    ("Put the time cursor on the last input.", 2),
    ("I want to go to the last input overall, not the one before me.", 2),
]:
    case(text, "viewer.input_jump", integer=n)

for text in [
    "Can you evaluate the unchanged input script?",
    "Can you rescore the base?",
    "Test my base against the current target.",
    "Run a base evaluation before we search.",
]:
    case(text, "search.evaluate_base")

for text in [
    "Switch the sim backend to optimized CPU.",
    "Use the fast CPU engine rather than reference CPU.",
    "Put my search back on optimized CPU, not reference.",
    "My backend should be optimised CPU again.",
]:
    case(text, "search.set_backend", argument="optimized-cpu")

for text in [
    "Can I see whether the search is running on optimized CPU?",
    "My backend should be optimized CPU unless a GPU is detected.",
    "Do not switch the sim backend to optimized CPU.",
    "I was thinking about switching the sim backend to optimized CPU.",
    "Do not move to the next event in the input script.",
    "Pause the replay before the last checkpoint or the finish.",
    "Go to the next pickup minus 0.001 seconds.",
    "Where's the next checkpoint?",
    "What if I change my replay time to 5.2?",
    "At minus 5.2 seconds, please.",
    "Seek to the last input in the other replay.",
    "Can I see the last input on the timeline and delete it?",
    "What would happen if I evaluated the unchanged input script?",
    "Go to the next pickup then disable an unnamed pass.",
]:
    # The program may answer a query. It must not move, change or start.
    case(text)

reqs = []
for k, (t, cap, args) in enumerate(cases):
    for mode in ("typed", "speech"):
        base = dict(id=f"p21-contract-{k}-{mode}", context_revision=k + 1,
                    interface=1, transcript=t, mode=mode, final=True, context={})
        if mode == "speech":
            base.update(native_final=True, confidence=-1)
        reqs.append((base, cap, args))

proc = subprocess.run(["node", "tools/run-module.js", wasm, caps],
                      input="".join(json.dumps(q) + "\n" for q, _, _ in reqs),
                      capture_output=True, check=True, text=True)
rows = list(map(json.loads, proc.stdout.splitlines()))
assert rows.pop(0).get("ok") and len(rows) == len(reqs)
stats = collections.Counter()
failures = []
with Path(output).open("w") as f:
    for (q, cap, args), r in zip(reqs, rows):
        assert r["id"] == q["id"]
        ss = r.get("steps", [])
        if not cap:
            ok = not any(z["capability"] in (
                "viewer.seek", "viewer.rewind", "viewer.input_jump", "viewer.pause",
                "search.set_backend", "search.start", "search.evaluate_base",
                "tas.delete_inputs_at", "passes.disable",
            ) for z in ss)
        else:
            ok = r["kind"] == "program" and [z["capability"] for z in ss] == [cap]
            if ok:
                got = ss[0]["args"]
                ok = all(got.get(k) == v if k != "seconds"
                         else float(got.get("argument", "inf")) == v for k, v in args.items())
        row = dict(request=q, capability=cap, args=args, ok=ok, reply=r)
        f.write(json.dumps(row, ensure_ascii=False) + "\n")
        stats[q["mode"], "pass" if ok else "fail"] += 1
        if not ok: failures.append(row)
print(dict(stats))
for f in failures:
    print(f["request"]["transcript"], f["capability"], f["args"], f["reply"])
raise SystemExit(bool(failures))
