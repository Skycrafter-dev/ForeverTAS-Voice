#!/usr/bin/env python3
"""The most expensive requests: none may come near the fuel limit of one call (sw-voicemod-11).

Usage: python3 tests/request_cost.py FV_NATIVE         the work of every request stays below the ceiling
       python3 tests/request_cost.py MODULE.wasm CAPABILITIES.json
           none of them crashes the module (its stack is 64 KiB), and no real request is refused for its work
       python3 tests/request_cost.py --write FILE      the requests, for the module itself:
           run them through the app's --check-voice-module (it counts the fuel), then
           python3 tools/check-dev-fuel.py FILE LOG --ceiling 45000000
       python3 tests/request_cost.py --cold FILE       the same, each on a new instance, as the app's first request is:
           for a module built with FV_FLAGS=-DFV_COLD_CHECK, checked in the same way
"""
import json, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIMIT = 290_000    # kMostWork, module/work.h
CEILING = 340_000  # with what still runs once the limit is reached
TOO_MUCH = "That is too much at once."
# the Bazooka is the target: its settings are then read without its name
CONTEXT = {"bazooka_target_v1": {"selected": True, "kind": "forwards", "editable": True}}
SEEDS = [
    "Go at checkpoint time, change inputs from half a second until that pickup. Use Basic bruteforce for top speed, only accept "
    "runs where world Y is at least 82 meters, start the search and ping me when speed improves by 5 kilometers per hour. ",
    "set the speed to 2 and then go to 3 seconds and ", "go forward three seconds, then ", "if the speed is over 300 and ",
    "at scoring, y is at least 82 and ", "change inputs from 2 to 3 seconds and ", "1 2 3 4 ", "and ", "the car is ",
    "please can you ", "is it a question? ", "a", "one hundred and twenty three point five seconds ",
    "delete the inputs between 1 and 2 seconds, ", "press 0.5 steer 1000 gas ",
    # every rest of these was parsed again inside every rest before it
    "what is a target and ", "how do i search then ", "what are the car's current numbers, then ", "explain eco mode and then ",
    "WHAT IS THE TARGET and then what are inputs and ", "help with tabs then what is a pass and how do i search and ",
    # every piece can be a rule over the latest ticks
    "require speed above 300 for the last 20 ticks and ", "require the average body pitch rate over the last 8 ticks above 5 ",
    "find a bazooka at least 2 metres high and ", "minimum height 2 metres and ",
    # spaces and separators, settings the grammar has several names for, letters outside ASCII
    " a,. ,", "set the target to stunt points, then ", "if y is at least 82 require roll below zero, then ", "é’– and ",
]


def request(name, texts, speech):
    q = dict(interface=1, id=name, context_revision=1, context=CONTEXT, final=True, transcript=texts[0], mode="speech" if speech else "typed")
    if speech:
        q.update(confidence=None, native_final=True, stable=True, preview_staged=False,
                 alternatives=[dict(text=t, logprob=-.5 - .1 * i) for i, t in enumerate(texts)])
    return q


def requests():
    for length in (100, 150, 256, 620):
        for i, seed in enumerate(SEEDS):
            text = (seed * (length // len(seed) + 1))[:length]
            yield request(f"typed-{length}-{i}", [text], False)
            # one letter differs in the middle; then four different run-on texts
            yield request(f"near-{length}-{i}", [text] + [text[:length // 2] + c + text[length // 2 + 1:] for c in "cde"], True)
            others = [SEEDS[(i + k) % len(SEEDS)] for k in (0, 5, 11, 17)]
            yield request(f"apart-{length}-{i}", [(s * (length // len(s) + 1))[:length] for s in others], True)


if sys.argv[1] in ("--write", "--cold"):
    new = json.dumps(request("NEW-INSTANCE", ["pause"], False)) + "\n" if sys.argv[1] == "--cold" else ""
    Path(sys.argv[2]).write_text("".join(new + json.dumps(r) + "\n" for r in requests()))
    sys.exit()

# The self-test's requests first: the tables they fill are then not part of any cost below. All of them are real requests:
# none may be refused for its work.
real = [json.loads(line)["request"] for line in (ROOT / "selftest/cases.jsonl").read_text().splitlines()
        if TOO_MUCH not in line]
worst = list(requests())
wasm = sys.argv[1].endswith(".wasm")
command = ["node", str(ROOT / "tools/run-module.js"), *sys.argv[1:3]] if wasm else [sys.argv[1], "--work"]
out = subprocess.run(command, input="".join(json.dumps(r) + "\n" for r in real + worst),
                     capture_output=True, text=True, check=True).stdout.splitlines()[wasm:]
assert len(out) == len(real) + len(worst), (len(out), len(real) + len(worst))
rows = []
for r, line in zip(real + worst, out):
    work, tab, answer = ("0", "\t", line) if wasm else line.partition("\t")
    assert tab and work.isdigit(), "this build does not count its work"
    rows.append((int(work), r["id"], json.loads(answer)))
bad = 0
for i, (work, name, answer) in enumerate(rows):
    refused = str(answer.get("reason", "")).startswith(TOO_MUCH)
    if work > CEILING or (i < len(real) and refused) or (work > LIMIT and answer["kind"] == "program"):
        bad += 1
        print("WRONG", name, work, json.dumps(answer)[:200])
if not wasm:
    print("most work: real", max(rows[:len(real)], key=lambda r: r[0])[:2], "worst cases", max(rows[len(real):], key=lambda r: r[0])[:2])
print(f"{len(rows) - bad} of {len(rows)} right")
sys.exit(1 if bad else 0)
