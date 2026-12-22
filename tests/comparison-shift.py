#!/usr/bin/env python3
"""Exercise the gated delta and the absolute-offset/ambiguity boundaries."""
import argparse
import json
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("wasm", type=Path)
parser.add_argument("catalog", nargs="+", help="legacy=path, absolute=path, or relative=path")
parser.add_argument("--save", type=Path)
parser.add_argument("--red", action="store_true", help="require every proposed relative change to fail on the old module")
args = parser.parse_args()
tool = Path(__file__).resolve().parents[1] / "tools/run-module.js"
shift = "setup.comparison_shift_v1"
offset = "setup.comparison_offset_v1"
relative = [
    ("Delay the comparison car by 150 milliseconds", 150),
    ("Advance the comparison replay by one and a half seconds", -1500),
    ("Shift the comparison ghost by 200 ms earlier", -200),
    ("Move comparison 200ms later than it is now", 200),
    ("Move comparison 70 ms earlier than right now", -70),
    ("Shift the comparison replay by plus 180 milliseconds", 180),
    ("Move the comparison ghost by minus twenty milliseconds", -20),
    ("Delay comparison by ten seconds from its current timing", 10000),
    ("Shift the comparison car by 0 seconds later", 0),
    ("Advance the comparison replay by 0.001 seconds", -1),
    ("Advance the comparison replay by 36000 seconds", -36000000),
    ("Move the comparison car 75 ms earlier from its current timing", -75),
]
absolute = [
    ("Advance the comparison replay by 200 ms relative to the original replay", -200),
    ("Delay the comparison car by 100 ms relative to its unshifted timing", 100),
    ("Move comparison 200ms later than its original timing", 200),
    ("Set comparison offset to plus 180 milliseconds", 180),
    ("Reset the comparison time offset", 0),
]
nonwrites = [
    "Shift the comparison car by 150 ms",
    "Put the comparison car 150 ms ahead",
    "Move the comparison replay 200 ms later",
    "Delay the comparison car by minus 150 ms",
    "Advance the comparison replay by 0.5 ms",
    "Shift the comparison by 36001 seconds later",
    "Delay the comparison car by 150 milliseconds?!",
    "Delay the comparison car by 150 milliseconds ? !",
    "Can you delay the comparison car by 150 milliseconds?",
    "How do I advance the comparison replay by 150 ms?",
    "I delayed the comparison by 150 milliseconds",
    "Delay the comparison car by 150 ms then start the search",
    "Start the search, then delay the comparison car by 150 ms",
    "Start the search and shift the comparison by 150 ms earlier",
    "Shift the comparison by 150 ms earlier and start the search",
    "Advance comparison by 1 second unless its offset is already negative",
    "If I load a comparison replay, delay it by 250 ms",
    "Advance the replay by 250 ms",
    "Set timeline to 4 seconds after advancing the comparison replay by 250 ms",
]
tests = []
def add(text, capability=None, value=None, mode="typed", **overrides):
    i = len(tests)
    q = dict(interface=1, id=f"p59-shift-{i}", context_revision=59000+i, mode=mode,
             transcript=text, final=True, native_final=mode=="speech", stable=mode=="speech",
             confidence=-1 if mode=="speech" else None, alternatives=[],
             context={"orientation_condition_convention_v1":"forevertas"})
    q.update(overrides)
    tests.append((q, capability, value))

for mode in ("typed", "speech"):
    for text, value in relative:
        add(text, shift, value, mode)
    for text, value in absolute:
        add(text, offset, value, mode)
    for text in nonwrites:
        add(text, mode=mode)
    for kw in [dict(final=False), dict(pending={"token":"unrelated"}), dict(rank_only=True, mode="readings")]:
        add(relative[0][0], **({"mode":mode} | kw))
    add(relative[0][0], mode=mode, preview_staged=True, final=False)
for text, proposed in [
        ("Move the comparison replay 150 ms later than it is now", 150),
        ("Shift the comparison replay by plus 150 milliseconds", 150),
        ("Advance the comparison by 150 ms", None),
        ("Delay the comparison car by 250 milliseconds", None),
        ("Set comparison offset to 150 ms", None),
        ("Delay the comparison car by 150 ms relative to the original timing", None),
        ("Shift the comparison by 150 ms", None),
        ("Delay the comparison car by 150 milliseconds?", None),
        ("Delay the comparison car by 150 milliseconds then start the search", None),
]:
    add(relative[0][0], shift if proposed is not None else None, proposed, mode="speech",
        alternatives=[{"text":relative[0][0],"logprob":-1},{"text":text,"logprob":-2}])
add(relative[0][0], mode="speech", native_final=False, stable=False, confidence=None)
add(relative[0][0], shift, 150, mode="speech", native_final=False, stable=False, confidence=.99)
add(relative[0][0], shift, 150, mode="speech",
    alternatives=[{"text":relative[0][0],"logprob":-1},{"text":"Advance comparison by 150 ms","logprob":-5}])

requests = "".join(json.dumps(q)+"\n" for q,_,_ in tests)
if args.save:
    args.save.mkdir(exist_ok=True, parents=True)
    (args.save/"requests.jsonl").write_text(requests)
    (args.save/"expect.jsonl").write_text("".join(json.dumps(dict(id=q["id"], cap=cap, value=value))+"\n"
                                              for q,cap,value in tests))
bad = 0
for position, spec in enumerate(args.catalog):
    host, name = spec.split("=", 1)
    assert host in {"legacy", "absolute", "relative"}
    raw = subprocess.check_output(["node", str(tool), str(args.wasm), name], text=True, input=requests)
    init, *replies = list(map(json.loads, raw.splitlines()))
    assert init == {"ok":True} and len(replies) == len(tests), (host, init, len(replies))
    miss = []
    for (q, cap, val), r in zip(tests,replies,strict=True):
        assert (r.get("interface"),r.get("id"),r.get("context_revision")) == (1,q["id"],q["context_revision"])
        acts = cap == shift and host == "relative" or cap == offset and host != "legacy"
        expected = [{"capability":cap,"args":{"delta_ms" if cap==shift else "offset_ms":val}}]
        if acts and not (args.red and cap==shift):
            ok = r.get("kind") == "program" and r.get("steps") == expected
        else:
            ok = r.get("kind") != "program" and not any(r.get(k) for k in ("steps","options","intents","allow_default","chosen_text"))
        # Red must fail every relative write without running an absolute one.
        if args.red and host=="relative" and cap==shift and acts:
            assert r.get("kind") != "program", (q,r)
        if not ok: miss.append((q["id"],q["transcript"],cap,val,r))
    bad += len(miss)
    print(f"{position} {host}: {len(tests)-len(miss)}/{len(tests)} exact ({len(miss)} mismatches)")
    for r in miss[:15]:
        print(json.dumps(r))
    if args.save:
        (args.save/f"{position}-{host}.jsonl").write_text(raw)
        (args.save/f"{position}-{host}-failures.json").write_text(json.dumps(miss,indent=2)+"\n")
assert bad == 0
