#!/usr/bin/env python3
"""The built-in Custom target "Entry time + speed" and the Conditions panel by voice.

Usage: python3 tests/blend_target.py FV_NATIVE|MODULE.wasm CAPABILITIES.json
On a host without setup.trigger_weight_v1 every request for the target must run nothing."""
import json, os, subprocess, sys

module, caps = sys.argv[1:3]
command = ([module, "--capabilities", caps] if not module.endswith(".wasm") else
           ["node", os.path.join(os.path.dirname(os.path.abspath(__file__)), "../tools/run-module.js"), module, caps])
STEP = "setup.trigger_weight_v1"
HAS = any(c["name"] == STEP for c in json.load(open(caps))["capabilities"])
W = lambda n: (STEP, {"speed_percent": n})
CASES = [
    ("set the target to entry time and speed, 40 percent speed", W(40)),
    ("set the target to entry time + speed, 40% speed", W(40)),
    ("set the target to entry time plus speed with a speed weight of 25 percent", W(25)),
    ("use the entry time and speed target at 70 percent", W(70)),
    ("choose entry time and speed with 0 percent speed", W(0)),
    ("switch the target to entry time and entry speed, 100 percent speed", W(100)),
    ("set the trigger speed weight to 40 percent", W(40)),
    ("score the trigger using 25% time and 75% speed", W(75)),
    # no weight, or one that can't be: nothing runs
    ("set the target to entry time and speed", None), ("use the entry time and speed target", None),
    ("set the target to entry time and speed, 140 percent speed", None),
    ("don't use the entry time and speed target at 70 percent", None),
    ("should i use the entry time and speed target at 70 percent?", None),
]
PANEL = [("show the conditions panel", "app.show_panel"), ("open the conditions panel", "app.show_panel"),
         ("close the conditions panel", "app.hide_panel")]
rows = [(mode, text, want if HAS else None) for mode in ("typed", "speech") for text, want in CASES]
rows += [(mode, text, (cap, "conditions")) for mode in ("typed", "speech") for text, cap in PANEL]
requests = [{"interface": 1, "id": str(i), "context_revision": 1, "mode": mode, "transcript": text, "native_final": True,
             "confidence": .99, "context": {"viewer": {"loaded": True}}, "alternatives": []} for i, (mode, text, _) in enumerate(rows)]
out = subprocess.run(command, input="".join(json.dumps(r) + "\n" for r in requests), text=True, capture_output=True, check=True)
answers = {a["id"]: a for a in map(json.loads, filter(lambda l: l.startswith("{"), out.stdout.splitlines())) if "id" in a}
bad = 0
for i, (mode, text, want) in enumerate(rows):
    a = answers[str(i)]
    steps = a.get("steps", []) if a["kind"] == "program" else []
    if want is None:
        ok = not steps and a["kind"] in ("refuse", "clarify", "none")
    elif isinstance(want[1], str):
        ok = len(steps) == 1 and steps[0]["capability"] == want[0] and steps[0]["args"]["argument"] == want[1]
    else:
        ok = [(s["capability"], s["args"]) for s in steps] == [want]
    if not ok:
        bad += 1
        print("WRONG", mode, text, "\n  want", want, "\n  got ", json.dumps(a)[:300])
print(f"{len(rows) - bad} of {len(rows)} right")
sys.exit(bool(bad))
