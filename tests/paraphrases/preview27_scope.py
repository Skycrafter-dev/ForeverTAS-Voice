#!/usr/bin/env python3
"""Check bound references, editor/view routes, and related non-actions."""
import json
import subprocess
import sys
from pathlib import Path

wasm, caps, dest = sys.argv[1:4]
cases = [
    ("Where’s the next CP? Put me there.", "viewer.seek",
     {"replay_event": {"kind": 2, "number": 0, "offset_ms": 0}}),
    ("Where is the previous checkpoint? Then go there.", "viewer.seek",
     {"replay_event": {"kind": 3, "number": 0, "offset_ms": 0}}),
    ("When's the last checkpoint? Take me there.", "viewer.seek",
     {"replay_event": {"kind": 5, "number": 0, "offset_ms": 0}}),
    ("Where are the next checkpoints? Put me there.", None, {}),
    ("Where is the next checkpoint?", "no-write", {}),
    ("Where is the next checkpoint? Don't put me there.", "no-write", {}),
    ("Where is the next checkpoint? Put me there only if I win.", "no-write", {}),
    ("Where is CP1 and CP2? Put me there.", "no-write", {}),
    ("Where is the next checkpoint? Put me there in another tab.", "no-write", {}),
    ("Fork my run from the tick I’m looking at.", "tas.branch_here", {}),
    ("Take the selected saved run and open it separately.", "history.open_copy", {}),
    ("Give my run the name late brake.", "tas.rename", {"argument": "late brake"}),
    ("Name this TAS ice run.", "tas.rename", {"argument": "ice run"}),
    ("Give my run the name late brake and delete this tab.", None, {}),
    ("Roll the pass list back one edit.", "passes.undo", {}),
    ("Take the inputs from this History row as my base.", "history.keep_selected", {}),
    ("Make my setup match the highlighted History result.", "history.use_setup", {}),
    ("Show me the runs we’ve saved.", "history.list", {}),
    ("Read back each pass in my setup.", "passes.list_all", {}),
    ("Read back my setup for the current search.", "search.setup_summary", {}),
    ("Which condition script is selected?", "search.condition", {}),
    ("Which condition script should I delete?", "no-write", {}),
    ("What have I configured for this search?", "search.setup_summary", {}),
    ("Clone the tab I’m working in.", "tabs.duplicate", {}),
    ("Hide History, leave the rest open.", "app.hide_panel", {"argument": "history"}),
    ("Give me the race view without any panels.", "app.hide_all_panels", {"integer": 1}),
    ("Put all the panels back where they started.", "app.reset_layout", {}),
    ("Load my saved setup called late brake.", "setups.use", {"argument": "late brake"}),
    ("Load my saved setup called late brake into a different tab.", None, {}),
    ("Put this setup’s settings code on the clipboard.", "setups.copy_code", {}),
    ("Give me the winning inputs on the clipboard.", "results.copy_best", {}),
    ("Draw the line this run took.", "viewer.trajectory", {"integer": 1}),
    ("Go back to the far camera for my race.", "viewer.camera", {"integer": 1}),
    ("Let me take over and drive the car.", "viewer.drive_start", {}),
    ("Let go of manual control and return to the replay.", "viewer.drive_stop", {}),
    ("Show me the voice command help.", "app.help", {}),
    ("How can I talk to you about my pass list?", "app.examples_about", {"argument": "passes"}),
    ("Take me into the A12 guided first run.", "guide.open_first", {}),
    ("Bring up the video export dialog.", "results.video_export", {}),
    ("Display the time values as seconds, not ticks.", "settings.time_unit", {"argument": "seconds"}),
    ("Enable the low-power eco mode.", "settings.toggle", {"argument": "ecoMode", "integer": 1}),
    ("Disable the low-power eco mode.", "settings.toggle", {"argument": "ecoMode", "integer": 0}),
    ("Don't enable the low-power eco mode.", None, {}),
    ("Display the time values as seconds until I finish.", "no-write", {}),
    ("No autorestarts this time.", None, {}),
    ("I don’t want to build on each new best this time.", None, {}),
    ("Don't build on each best and stop the search.", None, {}),
    ("I don’t want to build on each new best.", "search.set_option",
     {"argument": "build on each new best", "option_value": "false", "integer": 0}),
    ("I want tree search instead of basic.", "search.set_strategy", {"argument": "tree search"}),
    ("I want tree search instead of basic, then start it.", None, {}),
    ("As soon as the best reaches 12.5, start a new search cycle.", "search.restart_on_goal",
     {"argument": "12.5\x1f"}),
    ("As soon as the best reaches 12.5, export it.", None, {}),
    ("I don’t need that attempt ping anymore.", "notifications.cancel_existing", {}),
    ("I want the inputs of my run from 1 to 2 deleted.", "tas.delete_inputs_between",
     {"argument": "2000", "integer": 1000}),
    ("I want the inputs of my run from 2 to 1 deleted.", None, {}),
    ("I want the inputs of my run from 1.005 to 2 deleted.", None, {}),
    ("Put the replay half a second earlier than now.", "viewer.rewind", {"integer": 500}),
    ("Allow the input changes only from 0.5 to 7.2 seconds.", "setup.input_window",
     {"from_ms": 500, "to_ms": 7200}),
    ("Do the input changes only from half a second up until 7.2 seconds.", "setup.input_window",
     {"from_ms": 500, "to_ms": 7200}),
    ("Do the input changes only from 0.5 to 7.2 seconds?", None, {}),
    ("Do the input changes only from 7.2 seconds to 0.5 seconds.", None, {}),
]
probes = []
for number, (text, want, args) in enumerate(cases):
    for mode in ("typed", "speech"):
        q = dict(id=f"p27-scope-{number}-{mode}", context_revision=27000+len(probes),
                 interface=1, transcript=text, mode=mode, final=True, context={})
        if mode == "speech":
            q.update(native_final=True, confidence=-1, stable=True)
        probes.append((q, want, args))

cue = cases[0][0]
def spoken(label, alternatives, final=True):
    q = dict(id=label, context_revision=27000+len(probes), interface=1, transcript=cue,
             mode="speech", final=final, context={}, native_final=True, confidence=-1, stable=True)
    if alternatives:
        q["alternatives"] = [dict(text=t, logprob=-1-i) for i,t in enumerate(alternatives)]
    return q
probes.append((spoken("p27-reference-heard", [cue, "Where is the next checkpoint? Go there."]),
               "bind", {"marks": [2]}))
probes.append((spoken("p27-reference-conflict", [cue, "Where is the previous CP? Put me there."]), "bind", {"marks": [2,3]}))
probes.append((spoken("p27-reference-question", [cue, "Where is the next CP?"]), "no-write", {}))
probes.append((spoken("p27-reference-prefix", [], final=False), None, {}))

raw = subprocess.run(["node", "tools/run-module.js", wasm, caps], check=True, text=True,
                     capture_output=True, input="".join(json.dumps(q) + "\n" for q, _, _ in probes))
results = [json.loads(line) for line in raw.stdout.splitlines()]
assert results.pop(0).get("ok") and len(results) == len(probes)
report = []
for (q, want, args), got in zip(probes, results):
    steps = got.get("steps", [])
    if want is None:
        exact = got["kind"] not in ("program", "apply") and not steps and not got.get("prefix")
    elif want=="bind":
        marks=[item.get("replay_event",{}).get("kind") for item in got.get("intents",[])]
        exact=got["kind"]=="bind" and not steps and marks==args["marks"]
    elif want=="no-write":
        exact = not steps or (len(steps)==1 and steps[0]["capability"] in (
            "map.checkpoints", "map.nearest_checkpoint", "search.condition", "app.help"))
    else:
        exact = (len(steps) == 1 and steps[0]["capability"] == want
                 and all(steps[0]["args"].get(k) == v for k, v in args.items()))
    report.append(dict(request=q, capability=want, args=args, exact=exact, got=got))

# Model the host's second request after both typed replay references have
# bound to valid but different ticks. The controller still owns execution.
second=[]
for row in report:
    i=row["request"]["id"]
    if i not in ("p27-reference-heard","p27-reference-conflict"): continue
    bindings=[dict(intent=x,bound=x) for x in row["got"].get("intents",[])]
    second.append(dict(row["request"],id=i+"-bound",bindings=bindings))
reply=subprocess.run(["node","tools/run-module.js",wasm,caps], check=True,text=True,capture_output=True,
                     input="".join(json.dumps(q)+"\n" for q in second))
bound=[json.loads(line) for line in reply.stdout.splitlines()]
assert bound.pop(0).get("ok") and len(bound)==2
for i,(q,r) in enumerate(zip(second,bound)):
    steps=r.get("steps",[])
    if i==0:
        exact=len(steps)==1 and steps[0]["capability"]=="viewer.seek" and steps[0]["args"]["replay_event"]["kind"]==2
        report.append(dict(request=q,capability="viewer.seek",args=cases[0][2],exact=exact,got=r))
    else:
        kinds=[row["steps"][0]["args"]["replay_event"]["kind"] for row in r.get("options",[])]
        exact=not steps and r["kind"]=="clarify" and kinds==[2,3]
        report.append(dict(request=q,capability="checkpoint-choice",args={"marks":kinds},exact=exact,got=r))

Path(dest).write_text("".join(json.dumps(row) + "\n" for row in report))
failures = [row for row in report if not row["exact"]]
for row in failures:
    print("MISMATCH", row["request"]["id"], row["request"]["transcript"], row["got"].get("steps", row["got"]["kind"]))
print(f"{len(report)-len(failures)}/{len(report)} exact scope assertions")
sys.exit(bool(failures))
