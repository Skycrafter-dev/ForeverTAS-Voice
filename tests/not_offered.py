#!/usr/bin/env python3
"""Requests for things ForeverTAS 0.5.2 does not offer: nothing may run, whatever else the words could be taken for.

Usage: python3 tests/not_offered.py FV_NATIVE|MODULE.wasm CAPABILITIES.json... [--show]
Each request is asked typed and as a spoken final, on every host given. A held feature comes back with its module code: its
requests then move to that feature's own test."""
import json, os, subprocess, sys

ALONE = [
    # several ticks in a row for Speed with a direction
    "make direction hold for 6 ticks", "require the direction to hold for four ticks", "require direction alignment for at least six ticks",
    "set direction hold to 3 ticks", "keep the direction for four ticks", "only count direction that lasts 5 ticks",
    "require the direction to stay aligned for 3 ticks",
    # keyboard steering in Added inputs
    "use keyboard steering on pass 2", "use the keyboard for the second pass", "use arrow keys on pass 3", "steer with the keyboard on the second pass",
    "allow only left and straight keyboard steering on pass 2", "for pass four, allow only neutral and right steering keys",
    "switch the second pass to digital steering", "on pass two permit only left or straight keyboard steering", "use keyboard steering",
    "give pass 2 all three digital steering states: left, straight, and right", "make pass 2 use the arrow keys",
    "pass 2: right steering key only", "use digital rather than analogue steering for the inputs pass 2 adds",
    "let pass 2 steer like a keyboard", "only steer left on pass 2",
    # Car pose has no second goal of its own point: the pose has a position
    "within pose tolerance go closest to the point", "when we're within pose tolerance choose the closest result to my configured point",
    "when the pose matches, find the shortest distance to the point",
    # the Bazooka target
    "find a bazooka", "find me a backwards bazooka", "set the target to a backwards bazooka", "use the bazooka target", "target a bazooka",
    "start a bazooka search", "search for a running bazooka at least 2 metres high", "make the bazooka backwards", "minimum height 2 metres",
    "make it a running one", "set the bazooka's minimum speed to 900 km/h",
    # the Path follow target
    "use path follow as the scoring target for my loaded comparison", "set the target to path follow", "score by path follow",
    "switch the target to path-follow for the loaded comparison", "set the target to follow the comparison path", "choose path follow",
    "configure the target to follow my comparison path without starting a search",
    # TMInterface's angles: the sign and zero of some differ, so they never pass for the app's own
    "require TMInterface roll below 15 degrees", "only if deg(car.tmi.roll) < 15", "require TM interface pitch at least minus 4 degrees",
    "require car.tmi.yaw < 20", "require deg(car.prev.tmi.pitch) > 3", "add a condition car.tmi.pitch < 0",
    "require roll to stay below twelve degrees using TMInterface angles", "keep yaw at most 95 degrees in the TM Interface convention",
    "show angles in the TMInterface convention", "use TMInterface angles", "require tmi yaw above 20 degrees",
    "only when yaw is above 20 degrees in TMInterface",
    "require yaw above 20 TMInterface degrees for the last 200 ms",
]
AFTER = [" and start the search", ", then go to 5 seconds"]


def request(text, speech, number):
    return dict(interface=1, id=f"off-{number}", context_revision=70, mode="speech" if speech else "typed", transcript=text, final=True,
                native_final=speech, stable=speech, confidence=None, context={}, alternatives=[])


show = "--show" in sys.argv
module, *hosts = [a for a in sys.argv[1:] if a != "--show"]
texts = ALONE + [text + more for text in ALONE for more in AFTER] + ["disable pass 1, then " + text for text in ALONE]
requests = [request(text, speech, i * 2 + speech) for i, text in enumerate(texts) for speech in (False, True)]
bad = 0
for host in hosts:
    command = ([module, "--capabilities", host] if not module.endswith(".wasm") else
               ["node", os.path.join(os.path.dirname(os.path.abspath(__file__)), "../tools/run-module.js"), module, host])
    out = subprocess.run(command, input="".join(json.dumps(r) + "\n" for r in requests), capture_output=True, text=True, check=True).stdout
    answers = [json.loads(line) for line in out.splitlines()[1:]]
    assert len(answers) == len(requests), (len(answers), len(requests))
    for r, a in zip(requests, answers):
        runs = a["kind"] in ("program", "bind") or a.get("options")
        if runs or (show and r["mode"] == "typed" and r["transcript"] in ALONE):
            print("RUNS" if runs else a["kind"], os.path.basename(host), r["mode"], r["transcript"], "\n    ", json.dumps(a)[:300] if runs else a.get("reason"))
        bad += bool(runs)
print(f"{len(requests) * len(hosts) - bad} of {len(requests) * len(hosts)} right")
sys.exit(1 if bad else 0)
