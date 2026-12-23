#!/usr/bin/env python3
"""Requests that ran as something else before 0.5.2 (sw-voicemod-1 to 7), and close neighbours that must not change.

Usage: python3 tests/sweep052.py FV_NATIVE        (tools/build-native-qtlite.sh)
       python3 tests/sweep052.py MODULE.wasm CAPABILITIES.json
Every request is asked typed and as a spoken final. Nothing is executed."""
import json, os, subprocess, sys

WINDOW = ("setup.input_window", {"from_ms": 3000, "to_ms": 5000})
SEEK = lambda to: ("viewer.seek", {"argument": to})
BACK = lambda ms: ("viewer.rewind", {"integer": ms})
RANGE = lambda state, first, last: ("passes.set_range", {"argument": f"{state}:{last}", "integer": first})
INPUT = lambda line: ("tas.add_input", {"argument": line})
ALERT = ("notifications.existing_job", {"integer": 500})
LISTED, TAB, REPLAY = "Say one pass at a time", "Change the tab first, then", "Move the replay first, then"
CASES = [
    # 1: two listed passes are not a range
    ("disable passes 2 and 5", LISTED), ("turn off passes 1 and 4", LISTED), ("enable passes 1 and 4", LISTED),
    ("disable pass 2 and pass 5", LISTED), ("disable the second and fifth pass", LISTED), ("turn passes 2 and 5 off", LISTED),
    ("disable passes 2 and 3", [RANGE("off", 2, 3)]), ("disable passes between 2 and 5", [RANGE("off", 2, 5)]),
    ("disable passes 2 to 5", [RANGE("off", 2, 5)]), ("enable passes two through four", [RANGE("on", 2, 4)]),
    # 2 and 7: a spoken order the program would not keep
    ("go to 5 seconds, then put a box 5 metres in front of the car", REPLAY),
    ("go to checkpoint 2 and put a box 5 metres in front of the car", REPLAY),
    ("go to 5 seconds and set a box target", REPLAY), ("go to 5 seconds and branch a new tas here", REPLAY),
    ("go to the next tab and set the input window from 3 to 5 seconds", TAB),
    ("go to the next tab and start the search", TAB), ("duplicate this tab and set the input window from 3 to 5 seconds", TAB),
    ("clear the conditions and require speed above 200", "Clear the conditions first, then"),
    ("reset pass 1, then set the input window from 3 to 5 seconds", "Change the passes first, then"),
    ("enable pass 2 and set the input window from 3 to 5 seconds", "Change the passes first, then"),
    ("load the setup called drift, then set the input window from 3 to 5 seconds", "Say that change first, then"),
    ("go to 5 seconds and set the input window from 3 to 5 seconds", [WINDOW, SEEK("5")]),
    ("set the input window from 3 to 5 seconds, then go to the next tab", [WINDOW, ("tabs.next", {})]),
    ("go to 5 seconds and start the search", [SEEK("5"), ("search.start", {})]),
    ("go to the next tab, show telemetry", [("tabs.next", {}), ("viewer.telemetry", {})]),
    # 3: a whole number is milliseconds in an input line
    ("add input 1200 press up", [INPUT("1.20 press up")]), ("append input 78130 steer 65536", [INPUT("78.13 steer 65536")]),
    ("add input 1.2 press up", [INPUT("1.20 press up")]), ("press up at 3", [INPUT("3.00 press up")]),
    # 4: an amount goes forward, a place needs "to"
    ("skip 5 seconds", [SEEK("+5")]), ("jump 5 seconds", [SEEK("+5")]), ("skip by 10 seconds", [SEEK("+10")]),
    ("move the replay by 5 seconds", [SEEK("+5")]), ("move the playhead 5 seconds", [SEEK("+5")]),
    ("skip to 5 seconds", [SEEK("5")]), ("move the playhead to 5 seconds", [SEEK("5")]), ("skip back 5 seconds", [BACK(5000)]),
    ("rewind by 5 seconds", [BACK(5000)]), ("move the playhead back 5 seconds", [BACK(5000)]), ("move 5 seconds back", [BACK(5000)]),
    # 5: an alert that starts with "once"
    ("Once it reaches 500 attempts, ping me", [ALERT]), ("Once 500 attempts, ping me", [ALERT]), ("ping me once it reaches 500 attempts", [ALERT]),
    ("Once it reaches 500 attempts, stop the search", None), ("always restart after 500 attempts", None),
    ("Always 1-2 attempts > 5", "Name one Always or Once window"),
    # 6: a checkpoint condition in a setup without a box
    ("Set the input window from 3 to 5 seconds, only when after checkpoint 2", [WINDOW, ("setup.condition", {"expr": "car.cps >= 2"})]),
    ("At checkpoint time, use an input window from half a second to the pickup. Max speed, Y at least eighty-two, optimized CPU. "
     "Tell me at base plus two kph or five thousand attempts.", ""),
]
requests = []
for text, _ in CASES:
    for speech in (False, True):
        requests.append(dict(interface=1, id=f"sweep052-{len(requests)}", context_revision=52, mode="speech" if speech else "typed",
                             transcript=text, final=True, native_final=speech, stable=speech, confidence=None, context={}, alternatives=[]))
module = sys.argv[1]
command = ([module] if not module.endswith(".wasm") else
           ["node", os.path.join(os.path.dirname(os.path.abspath(__file__)), "../tools/run-module.js"), module, sys.argv[2]])
out = subprocess.run(command, input="".join(json.dumps(r) + "\n" for r in requests), capture_output=True, text=True, check=True).stdout.splitlines()
answers = [json.loads(line) for line in out[1 if module.endswith(".wasm") else 0:]]
assert len(answers) == len(requests), (len(answers), len(requests))
bad = 0
for i, (request, answer) in enumerate(zip(requests, answers)):
    text, want = CASES[i // 2]
    if isinstance(want, list):
        steps = answer.get("steps", [])
        ok = answer["kind"] == "program" and len(steps) == len(want) and all(
            s["capability"] == c and all(s["args"].get(k) == v for k, v in a.items()) for s, (c, a) in zip(steps, want))
    else:  # nothing may run; a string is how the reason starts
        ok = answer["kind"] != "program" and not answer.get("options") and str(answer.get("reason", "")).startswith(want or "")
    if not ok:
        bad += 1
        print("WRONG", request["mode"], text, "\n  want", want, "\n  got ", json.dumps(answer)[:300])
print(f"{len(requests) - bad} of {len(requests)} right")
sys.exit(1 if bad else 0)
