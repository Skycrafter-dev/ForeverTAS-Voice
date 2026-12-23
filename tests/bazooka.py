#!/usr/bin/env python3
"""The Bazooka target by voice (setup.bazooka_target_v1): what each request asks for, and that nothing else ever runs.

Usage: python3 tests/bazooka.py FV_NATIVE|MODULE.wasm CAPABILITIES.json
Asks on a host with the capability (CAPABILITIES.json, with it added when missing) and on one without it. Every request is
asked typed and as a spoken final. Nothing is executed."""
import json, os, subprocess, sys, tempfile

CAP, FIELD = "setup.bazooka_target_v1", "bazooka_target_v1"
IDLE, SET, BUSY = ({FIELD: dict(selected=s, kind=k, editable=e)} for s, k, e in ((False, "", True), (True, "backwards", True), (True, "backwards", False)))
A = lambda kind=None, m=None, kmh=None: {k: v for k, v in (("kind", kind), ("least_height_m", m), ("least_speed_kmh", kmh)) if v is not None}
ONLY, NOT_ONE, BLOCKED = "A bazooka has only a kind", "The target is not a bazooka", "The target can't be changed right now"
OWN, FIRST = "Give that setting as its own command", "Set the bazooka target first"
CHOOSE = [
    ("find a bazooka", A()), ("Find me a bazooka.", A()), ("look for a bazooka", A()), ("use a bazooka", A()), ("use the bazooka target", A()),
    ("set the target to bazooka", A()), ("please find a bazuka", A()), ("can you find me a bazooka", A()),
    ("find me a backwards bazooka", A("backwards")), ("set the target to a backwards bazooka", A("backwards")),
    ("set the search target to bazooka backwards", A("backwards")), ("search for a running bazooka", A("running")),
    ("make it a running bazooka", A("running")), ("select the forward bazooka", A("forwards")), ("find a bazooka going backwards", A("backwards")),
    ("Find a backwards bazooka, minimum height 2 metres.", A("backwards", 2)), ("find a bazooka at least two and a half metres high", A(None, 2.5)),
    ("find a bazooka at least 50 cm high", A(None, .5)), ("find a bazooka 3 metres off the ground", A(None, 3)),
    ("find a bazooka minimum height half a metre", A(None, .5)), ("find a bazooka with no minimum height", A(None, 0)),
    ("find a bazooka faster than 900", A(None, None, 900)), ("find a bazooka at least 250 metres per second", A(None, None, 900)),
    ("find a running bazooka with a minimum speed of nine hundred kilometers per hour and a minimum height of 1.5 meters", A("running", 1.5, 900)),
    ("find a bazooka between 3 and 5 seconds", ONLY), ("find a bazooka at most 2 metres high", ONLY), ("find a bazooka and start the search", ONLY),
    ("find a bazooka, start the search", ONLY), ("find a bazooka then start", ONLY), ("start the search and find a bazooka", OWN),
    ("go to 5 seconds and find a bazooka", OWN), ("start a bazooka search", FIRST), ("start searching for a backwards bazooka", FIRST),
    ("start the search for a bazooka", FIRST), ("run a bazooka search", FIRST),
    ("find a backwards running bazooka", "Choose one kind"), ("find a bazooka at least 2 metres high and at least 3 metres high", "Give one minimum height"),
    ("find a bazooka minimum height 2000 metres", "Use a bazooka height from 0 to 1000 metres"),
    ("find a bazooka minimum height -1 metres", "Use a bazooka height"), ("find a bazooka minimum height 900 km/h", "Give the bazooka's height in metres"),
    ("find a bazooka minimum speed 0", "Use a bazooka speed above 0"), ("find a bazooka at any speed", "Use a bazooka speed above 0"),
    ("find a bazooka minimum speed 1001", "Use a bazooka speed above 0"), ("is it a bazooka?", ""), ("can you find a bazooka?", "That sounds like a question"),
    ("don't find a bazooka", ""), ("what is a bazooka", ""), ("how do i find a bazooka", ""), ("require a bazooka", ""), ("bazooka", ""),
    ("use bazooka", ""), ("switch to bazooka", ""), ("find the bazooka script", ""),
]
OWN_SETTINGS = [  # only while the Bazooka is the target
    ("minimum height 2 metres", A(None, 2)), ("set the minimum height to 2 metres", A(None, 2)), ("minimum height at least 3 metres", A(None, 3)),
    ("minimum launch speed 900 kilometres per hour", A(None, None, 900)), ("raise the minimum speed to 950 km/h", A(None, None, 950)),
    ("minimum height 2 metres and minimum speed 900 km/h", A(None, 2, 900)), ("no minimum height", A(None, 0)),
    ("make it backwards", A("backwards")), ("make it a running one", A("running")), ("set the kind to forwards", A("forwards")),
    ("set the minimum height", "Say how much"), ("minimum height 2 metres and start the search", ONLY), ("minimum height 2 feet", ONLY),
]
NAMED_SETTINGS = [
    ("set the bazooka minimum height to 2 metres", A(None, 2)), ("the bazooka's minimum speed is 700", A(None, None, 700)),
    ("make the bazooka backwards", A("backwards")), ("bazooka minimum height 3 metres", A(None, 3)),
]
SAME = [  # another step, whatever the target is
    ("use the bazooka setup", "setups.use"), ("switch to the bazooka tab", "tabs.focus_name"), ("rename the tab to bazooka", "tabs.rename"),
    ("require speed above 900", "setup.condition"), ("speed at least 300", "setup.condition"), ("height above 20", "setup.condition"),
    ("set speed to 2", "viewer.speed"), ("set the target to maximum speed", "search.set_target"), ("require speed above 300 for the last 20 ticks", "setup.condition"),
]
DESCRIPTOR = dict(name=CAP, kind="setup", safety="undoable", undo="step", context=[FIELD], args=[
    dict(name="kind", type="enum", required=False, values=["forwards", "backwards", "running"]),
    *[dict(name=n, type="number", required=False, min=0, max=1000) for n in ("least_height_m", "least_speed_kmh")]])
CONTEXT = dict(name=FIELD, type="object", item=dict(selected="bool", kind="string", editable="bool"))

module, document = sys.argv[1], json.load(open(sys.argv[2]))
old = dict(document, capabilities=[c for c in document["capabilities"] if c["name"] != CAP], context=[c for c in document["context"] if c["name"] != FIELD])
new = document if len(old["capabilities"]) < len(document["capabilities"]) else dict(
    old, capabilities=old["capabilities"] + [DESCRIPTOR], context=old["context"] + [CONTEXT])


def request(text, speech, context, readings=None, **more):
    return dict(interface=1, id="bazooka", context_revision=52, mode="speech" if speech else "typed", transcript=text, final=True, native_final=speech,
                stable=speech, confidence=None, context=context,
                alternatives=[dict(text=t, logprob=-.5 - i / 10) for i, t in enumerate(readings or [text, text + "."])] if speech else []) | more


def ask(host, requests):
    with tempfile.NamedTemporaryFile("w", suffix=".json") as f:
        json.dump(host, f)
        f.flush()
        command = ([module, "--capabilities", f.name] if not module.endswith(".wasm") else
                   ["node", os.path.join(os.path.dirname(os.path.abspath(__file__)), "../tools/run-module.js"), module, f.name])
        lines = subprocess.run(command, input="".join(json.dumps(r) + "\n" for r in requests), capture_output=True, text=True, check=True).stdout.splitlines()
    assert len(lines) == len(requests) + 1, (len(lines), len(requests))
    return [json.loads(line) for line in lines[1:]]


# (host, context, text, what to expect: the arguments, another capability, or how the reason of a refusal starts)
checks = [("new", c, t, w) for c in (IDLE, SET) for t, w in CHOOSE]
checks += [("new", SET, t, w) for t, w in OWN_SETTINGS + NAMED_SETTINGS]
checks += [("new", IDLE, t, "") for t, _ in OWN_SETTINGS] + [("new", IDLE, t, NOT_ONE) for t, _ in NAMED_SETTINGS]
checks += [("new", BUSY, t, BLOCKED) for t, w in CHOOSE + OWN_SETTINGS + NAMED_SETTINGS if isinstance(w, dict)]
broken = [{}, {FIELD: True}, {FIELD: dict(selected=True, kind="")}, {FIELD: dict(selected=False, kind="", editable=1)}]
checks += [("new", c, t, "This ForeverTAS can't verify the Bazooka target") for c in broken for t, w in CHOOSE if isinstance(w, dict)]
checks += [("old", c, t, "The Bazooka target needs a newer ForeverTAS") for c in ({}, SET) for t, w in CHOOSE + NAMED_SETTINGS if isinstance(w, dict)]
checks += [("old", c, t, "") for c in ({}, SET) for t, w in CHOOSE + OWN_SETTINGS + NAMED_SETTINGS]
checks += [(h, c, t, (w,)) for h, c in (("old", {}), ("new", IDLE), ("new", SET), ("new", BUSY)) for t, w in SAME]
rows = [(h, w, request(t, speech, c)) for h, c, t, w in checks for speech in (False, True)]
two = lambda *t, **more: request(t[0], True, IDLE, t, **more)
rows += [("new", A("backwards"), two("find a backwards bazooka", "Find a backward bazooka.", "find me a backwards bazuka")),
         ("new", "The readings disagree", two("find a backwards bazooka", "find a bazooka")),
         ("new", "The readings disagree", two("find a bazooka", "start the search")), ("new", "", two("start the search", "find a bazooka")),
         ("new", "The readings disagree", two("find a bazooka", "find a bazooka and start the search")),
         ("new", "", two("find a bazooka", final=False)), ("new", "", request("find a bazooka", False, IDLE, pending={}))]
bad = 0
answers = {h: iter(ask(d, [r for host, _, r in rows if host == h])) for h, d in (("old", old), ("new", new))}
for host, want, asked in rows:
    answer = next(answers[host])
    steps = answer.get("steps", [])
    if isinstance(want, dict):
        ok = answer["kind"] == "program" and [(s["capability"], s["args"]) for s in steps] == [(CAP, want)]
    elif isinstance(want, tuple):
        intents = [i.get("action") for i in answer.get("intents", [])]
        ok = [s["capability"] for s in steps] == list(want) or (answer["kind"] == "bind" and set(intents) == set(want))
    else:
        # Nothing runs, and nothing offered would start a search.
        ok = answer["kind"] not in ("program", "bind") and not answer.get("options") and str(answer.get("reason", "")).startswith(want)
    if not ok:
        bad += 1
        print("WRONG", host, asked["mode"], asked["context"].get(FIELD), asked["transcript"], "\n  want", want, "\n  got ", json.dumps(answer)[:260])
print(f"{len(rows) - bad} of {len(rows)} right")
sys.exit(1 if bad else 0)
