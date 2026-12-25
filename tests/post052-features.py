#!/usr/bin/env python3
"""Exercise real published 0.5.1 and #15 descriptors and explicit no-write gates.

Usage: python3 tests/post052-features.py WASM CAPS_051 CAPS_RC15 [--red] [--save DIR]
No app or scenario is started and no capability is executed.
"""
import argparse
import copy
import json
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("wasm", type=Path)
parser.add_argument("legacy", type=Path)
parser.add_argument("rc15", type=Path)
parser.add_argument("--red", action="store_true")
parser.add_argument("--save", type=Path)
args = parser.parse_args()
tool = Path(__file__).resolve().parents[1] / "tools/run-module.js"
missing = [
    "Make speed hold for 3 ticks",
    "Require speed to hold for four ticks",
    "Reject 1-tick ubers",
    "Set steering hold on pass 2 from 30 to 50 ms",
    "Hold steering on pass 2 for at least 30 ms",
    "Set trigger speed weight to 35 percent",
    "Add an anti-trigger for box 2 from 1.5 to 2.5 seconds",
    "Within pose tolerance maximize speed",
    "Within pose tolerance find the earliest time",
    "Require car height above the last improvement's height",
    "Only if car.y > last_improvement.y",
    "Show the last two seconds of trajectory",
    "Set trajectory trail length to 2.5 seconds",
    "Set comparison offset to minus 120 milliseconds",
]
invalid = [
    "Make speed hold for 0 ticks",
    "Set steering hold on pass 2 from 55 to 30 ms",
    "Set steering hold on pass 2 from 31 to 60 ms",
    "Set trigger speed weight to 125 percent",
    "Add an anti-trigger for box 2 from 2.5 to 1.5 seconds",
]
compound = [
    "Start the search and set trajectory trail length to 2 seconds",
    "Set comparison offset to minus 100 milliseconds; start the search",
    "Start the search, then hold steering on pass 2 for at most 50 ms",
    "Set trajectory trail length to 2 seconds and start the search",
    "Disable pass 1 then require car height above the last improvement's height",
]
tests = []
def add(text, want, expected=None, mode="typed", **change):
    req = dict(interface=1,id=f"post052-{len(tests)+1}",context_revision=55,final=True,mode=mode,
               transcript=text,confidence=None,native_final=mode=="speech",stable=mode=="speech",
               context={},alternatives=[])
    req.update(change)
    tests.append((req,want,expected))

for mode in ("typed","speech"):
    for text in missing:
        add(text,"newer",mode=mode,preview_staged=True)
    for text in invalid:
        add(text,"invalid",mode=mode,preview_staged=True)
    for text in compound:
        add(text,"separate",mode=mode,preview_staged=True)
    add("Require roll below 15 degrees","condition","deg(car.roll) < 15",mode=mode)
    add("Disable pass 2","control",mode=mode)
    add("Set target to velocity","control",mode=mode)

a=missing[0]
bad=a.replace("3","5")
ordinary="Require roll below 15 degrees"
for alts in ([{"logprob":-3,"text":a},{"logprob":-5,"text":bad}],
             [{"logprob":0,"text":a},{"logprob":-2,"text":ordinary}],
             [{"logprob":-1,"text":a},{"logprob":-2,"text":"Start the search"}],
             [{"logprob":0,"text":a},{"nonfinite":True,"text":bad}],
             [{"logprob":0,"text":a}]*13):
    add(a,"disagree",mode="speech",alternatives=alts,preview_staged=True)
add(ordinary,"disagree",mode="speech",alternatives=[{"logprob":0,"text":ordinary},{"logprob":-1,"text":a}])
add(a,"newer",mode="speech",alternatives=[{"logprob":0,"text":a},{"logprob":-1,"text":"Hold the speed for three ticks"}])
add(a,"newer",mode="speech",alternatives=[{"logprob":0,"text":a},{"logprob":-4,"text":bad}])
add(a,"newer",mode="speech",native_final=False,confidence=.97)
add(a,"none",mode="speech",final=False)
add(a,"none",mode="speech",pending={"token":"unrelated"})
add(a,"newer",mode="readings",rank_only=True,alternatives=[{"logprob":0,"text":a}])

serialized="".join(json.dumps(s[0])+"\n" for s in tests)
if args.save:
    args.save.mkdir(exist_ok=True,parents=True)
    (args.save/"requests.jsonl").write_text(serialized)
def replies(caps):
    entries=subprocess.check_output(["node",str(tool),str(args.wasm),str(caps)],text=True,input=serialized)
    init,*out=list(map(json.loads,entries.splitlines()))
    assert init=={"ok":True},init
    assert len(out)==len(tests),(caps,len(out))
    return out

bad_fields=("options","chosen_text","allow_default","steps","intents")
def why(req,out,want,expr):
    if (out.get("interface"),out.get("id"),out.get("context_revision"))!=(1,req["id"],55):
        return "incorrect envelope"
    if want=="condition":
        if out.get("kind")!="program" or out.get("steps") != [{"capability":"setup.condition","args":{"expr":expr}}]:
            return f"expected exact condition: {expr}"
        return
    if want=="control":
        if out.get("kind")!="program" or len(out.get("steps",[]))!=1:
            return "existing standalone action lost"
        return
    if any(out.get(k) for k in bad_fields):
        return "a non-action yielded action fields"
    if want=="none":
        if out.get("kind")!="none":
            return "expected strict no action"
        return
    if out.get("kind")!="refuse":
        return "expected refusal"
    if req.get("preview_staged") and out.get("restore_preview") is not True:
        return "preview must restore"
    if want=="disagree" and out.get("status_hint")!="disagree":
        return "expected interpretation conflict"
    if want=="invalid" and out.get("status_hint")!="invalid":
        return "expected numeric/scope error"
    if want=="newer" and "needs a newer ForeverTAS" not in out.get("reason",""):
        return "missing feature-specific host explanation"
    if want=="separate" and "its own command" not in out.get("reason",""):
        return "missing no-partial-application explanation"

total_failures=0
for name,caps in [("legacy",args.legacy),("rc15",args.rc15)]:
    outputs=replies(caps)
    failures=[]
    for (req,want,expr),out in zip(tests,outputs,strict=True):
        if error:=why(req,out,want,expr):
            failures.append((req["transcript"],req["mode"],error,out))
    total_failures+=len(failures)
    if args.save:
        (args.save/f"{name}.jsonl").write_text("".join(json.dumps(o)+"\n" for o in outputs))
        (args.save/f"{name}-failures.json").write_text(json.dumps(failures,indent=2)+"\n")
    print(f"{name}: {len(tests)-len(failures)}/{len(tests)} exact. {len(failures)} mismatches.")
    for failure in failures[:6]:
        print(*failure,sep=" | ")
assert bool(total_failures)==args.red, total_failures
