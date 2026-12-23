#!/usr/bin/env python3
"""A comma between digits is part of one number (w2-locale-3): "at 2,5 seconds" is never from 2 to 5 seconds.

Usage: python3 tests/decimal_comma.py FV_NATIVE        (tools/build-native-qtlite.sh)
       python3 tests/decimal_comma.py MODULE.wasm CAPABILITIES.json
Every request is asked typed and as a spoken final. Nothing is executed."""
import json, os, subprocess, sys

# (request, the same request written another way: the same answer; None: nothing may run)
CASES = [
    ("delete the inputs at 2,5 seconds", "delete the inputs at 2.5 seconds"),
    ("show the inputs at 2,5 seconds", None),
    ("delete all inputs after 12,25 seconds", "delete all inputs after 12.25 seconds"),
    ("delete inputs between 2,5 and 6,25 seconds", "delete inputs between 2.5 and 6.25 seconds"),
    ("show inputs from 2,5 to 3,5 seconds", "show inputs from 2.5 to 3.5 seconds"),
    ("shift inputs after 2,5 seconds by 0,250 seconds", "shift inputs after 2.5 seconds by 0.25 seconds"),
    ("rewind by 0,5 seconds", "rewind by 0.5 seconds"),
    # twelve and a half, or twelve thousand five hundred: not said
    ("delete all inputs after 12,500 seconds", None),
    ("delete the inputs at 12,500 seconds", None),
    ("delete the inputs at 2,5", None),
    # still what they were
    ("restart the search after 10,000 attempts", "restart the search after 10000 attempts"),
    ("restart the search after 1,000,000 attempts", "restart the search after 1000000 attempts"),
    ("delete inputs between 2 and 5 seconds", "delete inputs between two and five seconds"),
    ("disable passes 2, 3", "disable passes 2 3"),
    ("disable passes 2,3", "disable passes 2 3"),
]
requests = []
for case in CASES:
    for speech in (False, True):
        for text in case:
            requests.append(dict(interface=1, id=f"comma-{len(requests)}", context_revision=52, mode="speech" if speech else "typed",
                                 transcript=text or "", final=True, native_final=speech, stable=speech, confidence=None,
                                 context={}, alternatives=[]))
module = sys.argv[1]
command = ([module] if not module.endswith(".wasm") else
           ["node", os.path.join(os.path.dirname(os.path.abspath(__file__)), "../tools/run-module.js"), module, sys.argv[2]])
out = subprocess.run(command, input="".join(json.dumps(r) + "\n" for r in requests), capture_output=True, text=True, check=True).stdout.splitlines()
answers = [json.loads(line) for line in out[1 if module.endswith(".wasm") else 0:]]
assert len(answers) == len(requests), (len(answers), len(requests))
bad = 0
for i in range(0, len(requests), 2):
    text, same = CASES[i // 4]
    got, want = answers[i], answers[i + 1]
    if same is None:
        ok = got["kind"] != "program" and not got.get("options")
    else:
        ok = want["kind"] == "program" and got["kind"] == "program" and got["steps"] == want["steps"]
    if not ok:
        bad += 1
        print("WRONG", requests[i]["mode"], text, "\n  as  ", same, json.dumps(want)[:260], "\n  got ", json.dumps(got)[:300])
print(f"{len(requests) // 2 - bad} of {len(requests) // 2} right")
sys.exit(1 if bad else 0)
