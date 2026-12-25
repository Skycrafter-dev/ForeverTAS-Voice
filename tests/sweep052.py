#!/usr/bin/env python3
"""Requests that ran as something else before 0.5.2 (sw-voicemod-1 to 14), and close neighbours that must not change.

Usage: python3 tests/sweep052.py FV_NATIVE CAPABILITIES.json        (tools/build-native-qtlite.sh)
       python3 tests/sweep052.py MODULE.wasm CAPABILITIES.json
Every request is asked typed and as a spoken final. Nothing is executed."""
import json, os, subprocess, sys, time

WINDOW = ("setup.input_window", {"from_ms": 3000, "to_ms": 5000})
WINDOW24 = ("setup.input_window", {"from_ms": 2000, "to_ms": 4000})
SEEK = lambda to: ("viewer.seek", {"argument": to})
BACK = lambda ms: ("viewer.rewind", {"integer": ms})
RANGE = lambda state, first, last: ("passes.set_range", {"argument": f"{state}:{last}", "integer": first})
RULE = lambda expr: [("setup.condition", {"expr": expr})]
AIRBORNE = " AND ".join(f"car.wheels.{w}.groundcontact = 0" for w in ("frontleft", "frontright", "backleft", "backright"))
PITCH, SPEED = "car.velocity.localpitch", "kmh(car.speed)"
INPUT = lambda line: ("tas.add_input", {"argument": line})
ALERT = ("notifications.existing_job", {"integer": 500})
LISTED, TAB, REPLAY = "Say one pass at a time", "Change the tab first, then", "Move the replay first, then"
COUNTED = "Is the window in race time, or counted from the checkpoint?"
OVERLONG = ("go to five seconds and ", "2,5,")
fill = lambda unit, n: (unit * (n // len(unit) + 1))[:n]
CASES = [
    # 1: two listed passes are not a range
    ("disable passes 2 and 5", LISTED), ("turn off passes 1 and 4", LISTED), ("enable passes 1 and 4", LISTED),
    ("disable pass 2 and pass 5", LISTED), ("disable the second and fifth pass", LISTED), ("turn passes 2 and 5 off", LISTED),
    ("disable passes 2 and 3", [RANGE("off", 2, 3)]), ("disable passes between 2 and 5", [RANGE("off", 2, 5)]),
    ("disable passes 2 to 5", [RANGE("off", 2, 5)]), ("enable passes two through four", [RANGE("on", 2, 4)]),
    # 8: nor are numbers with a comma, a space or a slash between them; only a range word or sign makes a range
    *[(text, LISTED) for text in (
        "Disable passes 2, 5.", "Turn off passes 2, 5.", "Disable passes 2 5.", "disable passes 2,5", "enable passes 1, 4",
        "turn on passes 1 4", "turn passes 2, 5 off", "passes 2, 5 off", "disable pass 2, pass 5", "disable pass 2 pass 5",
        "disable the second, fifth pass", "disable passes 2/5", "turn off passes numbers 2, 5", "turn off all passes from 2, 5",
        "disable passes 10 12", "passes 2, 5 to off")],
    ("disable passes 2, 4, 6", None), ("disable passes 2, 3 and 5", None), ("turn off passes two, five", None),
    ("disable passes 2, 3", [RANGE("off", 2, 3)]), ("disable passes 2 3", [RANGE("off", 2, 3)]),
    *[(text, [RANGE("off", 2, 5)]) for text in (
        "disable passes 2-5", "disable passes 2..5", "disable passes 2 through 5", "disable passes 2 until 5", "disable passes from 2 to 5",
        "disable pass 2 to pass 5", "disable the second to fifth pass", "turn passes 2 to 5 off", "disable passes two to five")],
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
    # 9: "2 to 4 seconds before checkpoint 2" may be counted from the checkpoint; a comma, "only" or "and" keeps the condition apart
    *[(text, COUNTED) for text in (
        "Set the window from 2 to 4 seconds before checkpoint 2.", "Set the window from 2 to 4 seconds after checkpoint 2.",
        "set the input window from 2 to 4 seconds before checkpoint 2", "set the input window from 2 to 4 seconds after checkpoint 2",
        "set the timeframe to 2s to 4s before checkpoint 2", "set the window from 2 to 4 before the second checkpoint",
        "set the window from 2 to 4 seconds after the car reaches checkpoint 2", "set the window from 2 to 4 seconds before cp 2, speed above 200",
        "change inputs from 2 to 4 seconds before checkpoint 2",
        "set a box target 5 m in front of the car, window from 2 to 4 seconds before checkpoint 2",
        "set a box target 5 m in front of the car with the 2 to 4 window before checkpoint 2")],
    *[(text, [WINDOW24, ("setup.condition", {"expr": "car.cps < 2"})]) for text in (
        "set the window from 2 to 4 seconds, before checkpoint 2", "set the window from 2 to 4 seconds only before checkpoint 2",
        "set the input window from 2 to 4 seconds, only before checkpoint 2", "set the window from 2 to 4 seconds and before checkpoint 2",
        "set the window from 2 to 4 seconds only when before checkpoint 2", "set the window from 2 to 4 seconds while before checkpoint 2")],
    ("set the window from 2 to 4 seconds, after checkpoint 2", [WINDOW24, ("setup.condition", {"expr": "car.cps >= 2"})]),
    ("set the window from 2 to 4 seconds after that go to checkpoint 2", [WINDOW24, ("viewer.seek", {"argument": "checkpoint 2"})]),
    # 10: a text no request can have is refused before it is parsed (its cost: below); a long real one still runs
    *[(fill(unit, n), "Use a single command of at most 256 characters.") for unit in OVERLONG for n in (300, 3600, 4096)],
    # 11: every rest of a run of questions was parsed again inside every rest before it (tests/request_cost.py has the costs)
    (("what is a target and " * 13)[:256], "That is too much at once."),
    ("what is a target and what is a pass", [("app.explain", {"argument": "a target"}), ("passes.list_all", {})]),
    (", ".join(["set the input window from 3 to 5 seconds"] + [f"require speed above {n}" for n in range(200, 214)]),
     [WINDOW] + [("setup.condition", {"expr": f"kmh(car.speed) > {n}"}) for n in range(200, 214)]),
    # 12: the app takes a program of more than 16 steps for a fault of the module; 16 still run
    *[(", then ".join(["go to 5 seconds, then pause"] * n), "That is too much at once.") for n in (9, 17)],
    *[(", then ".join(["go to 5 seconds, then pause"] * n), "Use a single command of at most 256 characters.") for n in (20, 30)],
    *[(", ".join(["after checkpoint 2"] * n), "That is too much at once.") for n in (17, 20, 30)],
    *[(joint.join(["require speed above 200"] * 17), "That is too much at once.") for joint in (", ", " and ")],
    (", then ".join(["go to 5 seconds, then pause"] * 8), [SEEK("5"), ("viewer.pause", {})] * 8),
    (", ".join(["after checkpoint 2"] * 16), [("setup.condition", {"expr": "car.cps >= 2"})] * 16),
    (", ".join(["pause"] * 30 + ["go to 5 seconds"]), [("viewer.pause", {}), SEEK("5")]),  # said again: one step
    # 13: conditions on the spin about the car's own axes and on the latest ticks
    *[(text, RULE(expr)) for text, expr in (
        ("require body pitch rate above 100 degrees per second", f"deg({PITCH}) > 100"),
        ("Require the car's body yaw speed to be at least 3 radians per second.", "car.velocity.localyaw >= 3"),
        ("require local pitch rate above 100 degrees per second", f"deg({PITCH}) > 100"),
        ("Only when the car's local roll rate is under 2 radians per second.", "car.velocity.localroll < 2"),
        ("require localyaw above 3 radians per second", "car.velocity.localyaw > 3"),
        ("require car.prev.velocity.localpitch > 3", "car.prev.velocity.localpitch > 3"),
        ("only when body yaw rate is at most 90 degrees a second", "deg(car.velocity.localyaw) <= 90"),
        ("require body roll spin under 50 deg/s in either direction", "abs(deg(car.velocity.localroll)) < 50"),
        ("only when it flips backwards faster than 300 degrees per second", f"deg({PITCH}) > 300"),
        ("only when the car flips forwards faster than 300 degrees per second", f"0 - deg({PITCH}) > 300"),
        ("require the car rolls faster than 200 degrees per second", "abs(deg(car.velocity.localroll)) > 200"),
        ("require car.velocity.localpitch > 3", f"{PITCH} > 3"),
        ("add condition ticks_at_least(20, 20, car.wheels.backleft.groundcontact = 1)", "ticks_at_least(20, 20, car.wheels.backleft.groundcontact = 1)"),
        ("require car.speed - ticks_ago(10, car.speed) > 5", "car.speed - ticks_ago(10, car.speed) > 5"),
        ("require speed above 300 for the last 20 ticks", f"ticks_at_least(20, 20, {SPEED} > 300)"),
        ("require speed above three hundred on at least one of the last twenty ticks", f"ticks_at_least(1, 20, {SPEED} > 300)"),
        ("require speed above 300 in at least 7 of the last 8 ticks", f"ticks_at_least(7, 8, {SPEED} > 300)"),
        ("require the car airborne for 0.2 seconds", f"ticks_at_least(20, 20, {AIRBORNE})"),
        ("require speed above 300 or y above 20 for the last 200 ms", f"ticks_at_least(20, 20, {SPEED} > 300 or car.position.y > 20)"),
        ("require speed 10 ticks ago above 300", f"ticks_ago(10, {SPEED}) > 300"),
        ("require speed was above 80 metres per second 0.1 seconds ago", "ticks_ago(10, car.speed) > 80"),
        ("require the average speed over the last 32 ticks above 300", f"sum_ticks(32, {SPEED}) / 32 > 300"),
        ("require the highest speed of the last 20 ticks above 400 km/h", f"max_ticks(20, {SPEED}) > 400"),
        ("require the lowest speed in the last 20 ticks to be at least 200", f"0 - max_ticks(20, 0 - {SPEED}) >= 200"),
        ("require the car gained at least 20 km/h in the last 10 ticks", f"{SPEED} - ticks_ago(10, {SPEED}) >= 20"),
        ("only when the car dropped more than 3 metres in the last 0.3 seconds", "ticks_ago(30, car.y) - car.y > 3"),
        ("require the car to have flipped at least 80 degrees backwards in the last 8 ticks", f"deg(sum_ticks(8, {PITCH}) * 0.01) >= 80"),
        ("require the car flipped forwards at least 80 degrees over the last 8 ticks", f"0 - deg(sum_ticks(8, {PITCH}) * 0.01) >= 80"))],
    ("require pitch rate above 100 degrees per second", "Say local pitch, local yaw or local roll rate"),
    ("require local pitch rate above 100", "Say the spin in degrees or radians per second"),
    ("require car.velocity.body_pitch > 3", ""), ("what is the local pitch rate", None),
    ("require body pitch rate above 100", "Say the spin in degrees or radians per second"),
    ("require the car spins faster than 200 degrees per second", "Say which spin"),
    ("require speed above 300 for the last 40 ticks", "The latest ticks go back 1 to 32 ticks"),
    ("require the car on the ground for the last 0.205 seconds", "The latest ticks go back 1 to 32 ticks"),
    ("require the car airborne in the last 10 ticks", 'Say "for the last 10 ticks"'), ("require the car inside box 1 for the last 10 ticks", "By voice, a box"),
    ("start the search and require speed above 300 for the last 20 ticks", "Give that setting as its own command"),
    ("require body pitch rate above 100 degrees per second and start the search", "Give that setting as its own command"),
    ("is the body pitch rate above 3 radians per second?", ""), ("can i require body pitch rate above 100 degrees per second", ""),
    # the Bazooka target without its context (tests/bazooka.py has the rest): nothing runs, and a search never starts
    *[(text, "") for text in ("find a bazooka", "find me a backwards bazooka", "set the target to a backwards bazooka", "use the bazooka target",
        "start a bazooka search", "search for a running bazooka at least 2 metres high", "minimum height 2 metres")],
]
# 14: an angle follows the user's convention if the app says which one it is; 0.5.1 does not, and keeps the default. The
# self-test, which every app has to pass, asks this only with the default (tests/selftest_hosts.py).
FIELD = "orientation_condition_convention_v1"
with open(sys.argv[2]) as f:
    HOST = json.load(f)
KNOWN = FIELD in [c["name"] for c in HOST["context"]]
ARGS = {c["name"]: {a["name"]: a for a in c["args"]} for c in HOST["capabilities"]}
CASES.append(("require speed to last for 5 ticks", [("setup.velocity_hold_v1", {"kind": "speed", "ticks": 5})]
              if "setup.velocity_hold_v1" in ARGS else "Speed hold needs a newer ForeverTAS"))
# 15: a checkpoint of the map is its number in the race view, from 0
NEAR = "setup.checkpoint_collision_distance_v1"
SLOT = ARGS.get(NEAR, {}).get("checkpoint", {"min": 0, "max": -1})
for n in (0, 1, 1023):
    want = [(NEAR, {"checkpoint": n, "millimetres": 5000, "relation": "lt"})] if SLOT["min"] <= n <= SLOT["max"] else "Checkpoint collision"
    CASES += [(text, want) for text in (
        f"require the car distance to checkpoint {n} less than 5 metres", f"only keep runs when the car's collision distance to checkpoint slot {n} is under 5 m")]
CASES += [("require the car distance to checkpoint 1024 less than 5 metres", "Give a nonnegative distance"),
          ("require the car distance to the nearest checkpoint less than 5 metres", [(NEAR, {"millimetres": 5000, "relation": "lt"})]
           if NEAR in ARGS else "Checkpoint collision")]
ANGLES = [({FIELD: convention} if convention else {}, text, RULE(expr.replace("car.", car))) for convention, car in
          (("tminterface", "car.tmi." if KNOWN else "car."), ("forevertas", "car."), (None, "car.")) for text, expr in (
              ("require yaw above 20 degrees for the last 200 ms", "ticks_at_least(20, 20, deg(car.yaw) > 20)"),
              ("require roll below 15 degrees for the last 5 ticks", "ticks_at_least(5, 5, deg(car.roll) < 15)"))]
def request_for(text, speech, number, readings=()):
    return dict(interface=1, id=f"sweep052-{number}", context_revision=52, mode="speech" if speech else "typed", transcript=text,
                final=True, native_final=speech, stable=speech, confidence=None, context={}, alternatives=list(readings))
module = sys.argv[1]
command = ([module, "--capabilities", sys.argv[2]] if not module.endswith(".wasm") else
           ["node", os.path.join(os.path.dirname(os.path.abspath(__file__)), "../tools/run-module.js"), module, sys.argv[2]])
def ask(requests):
    out = subprocess.run(command, input="".join(json.dumps(r) + "\n" for r in requests), capture_output=True, text=True, check=True).stdout.splitlines()
    answers = [json.loads(line) for line in out[1:]]
    assert len(answers) == len(requests), (len(answers), len(requests))
    return answers
requests = [request_for(text, speech, i * 2 + speech) for i, (text, _) in enumerate(CASES) for speech in (False, True)]
wants = [want for _, want in CASES for _ in range(2)]
for context, text, want in ANGLES:
    for speech in (False, True):
        requests.append({**request_for(text, speech, len(requests)), "context": context})
        wants.append(want)
answers = ask(requests)
bad = 0
for request, want, answer in zip(requests, wants, answers):
    if isinstance(want, list):
        steps = answer.get("steps", [])
        ok = answer["kind"] == "program" and len(steps) == len(want) and all(
            s["capability"] == c and all(s["args"].get(k) == v for k, v in a.items()) for s, (c, a) in zip(steps, want))
    else:  # nothing may run; a string is how the reason starts
        ok = answer["kind"] != "program" and not answer.get("options") and str(answer.get("reason", "")).startswith(want or "")
    if not ok:
        bad += 1
        print("WRONG", request["mode"], *request["context"].values(), request["transcript"], "\n  want", want, "\n  got ", json.dumps(answer)[:300])
# 10: 60 over-long requests take no longer than 60 of 300 characters, give or take the start of the program (before: three
# to five times as long)
def seconds(unit, n, readings):
    texts = [fill(unit, n - 1) + end for end in "abcd"[:readings]]
    request = request_for(texts[0], readings > 1, 0, [dict(text=t, logprob=-1 - i / 10) for i, t in enumerate(texts)] if readings > 1 else ())
    start = time.monotonic()
    ask([request] * 60)
    return time.monotonic() - start
checks = len(requests)
for unit in OVERLONG:
    for readings in (1, 4):
        usual = seconds(unit, 300, readings)
        for n in (3600, 4096):
            checks += 1
            if (took := seconds(unit, n, readings)) >= 1.5 * usual:
                bad += 1
                print(f"SLOW {unit!r} {n} characters, {readings} readings: {took:.2f} s, 300 characters: {usual:.2f} s")
print(f"{checks - bad} of {checks} right")
sys.exit(1 if bad else 0)
