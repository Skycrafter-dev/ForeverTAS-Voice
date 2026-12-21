#!/usr/bin/env python3
"""Check lower-ASR recovery through the versioned binding protocol; no actions are dispatched."""
import argparse
import collections
import json
from pathlib import Path
import subprocess

FAMILIES = [
    ("search.start", "Start the search.", "Begin the search.", "Stop the search.", {}),
    ("search.stop", "Stop the search.", "Stop searching.", "Start the search.", {}),
    ("search.set_strategy", "Use tree search.", "Switch to Tree search.", "Use basic brute force.", {"argument": "tree search"}),
    ("tas.delete_inputs_between", "Delete inputs between 5 and 7 seconds.", "Remove inputs from 5 to 7 seconds.",
     "Remove inputs from 5 to 8 seconds.", {"argument": "7000", "integer": 5000}),
    ("viewer.seek", "Go to five seconds.", "Jump to 5 seconds.", "Go to eight seconds.", {"argument": "5"}),
]
TOPS = ["Start the flibber.", "Stark the starch.", "Mm, the search.", "Blarp the racer.", "Durn the muddle."]
REPEAT = "I couldn't tell what you said. Say the full command again."


def steps(name, fields=None):
    if name == "setup.basic_start_v1":
        return [{"capability": name, "args": {}}] + steps("search.start")
    intent = dict(action=name, argument="", integer=0, opened_replay_seek=None, option_value="",
                  pass_window=None, pickup_reference=0, predicate=[2, 1], rate=0, replay_choice=None,
                  replay_event=None, replay_followup=0)
    intent.update(fields or {})
    return [{"capability": name, "args": intent}]


def run(wasm, caps, requests):
    p = subprocess.run(["node", "tools/run-module.js", str(wasm), str(caps)], text=True,
                       input="".join(json.dumps(q) + "\n" for q in requests), capture_output=True, check=True)
    records = list(map(json.loads, p.stdout.splitlines()))
    assert records.pop(0).get("ok") and len(records) == len(requests), p.stderr
    return records


def collect(wasm, caps, requests):
    pending = list(enumerate(requests))
    finished = {}
    for _ in range(5):  # initial ask and the actual host's four binding rounds
        if not pending:
            break
        next_pending = []
        for (i, request), a in zip(pending, run(wasm, caps, [q for _, q in pending])):
            if a["kind"] == "bind":
                bindings = request.get("bindings", [])
                known = {json.dumps(b["intent"], sort_keys=True) for b in bindings}
                pairs = [dict(intent=s, bound=s) for s in a["intents"] if json.dumps(s, sort_keys=True) not in known]
                assert pairs, (request, a)
                next_pending.append((i, dict(request, bindings=bindings + pairs)))
            else:
                finished[i] = (request, a)
        pending = next_pending
    assert not pending, pending
    return [finished[i] for i in range(len(requests))]


def cases(new_surface):
    out = []

    def add(name, transcript, beam, expected, mode="speech", **extras):
        i = len(out) + 1
        q = dict(interface=1, id=f"p52-{i:03d}-{name}", context_revision=52000 + i, transcript=transcript,
                 mode=mode, final=True, native_final=True, confidence=None, stable=True,
                 alternatives=[dict(text=t, logprob=s) for t, s in beam])
        q.update(extras)
        out.append((q, expected))

    for action, clear, second, other, args in FAMILIES:
        win = steps(action, args)
        top = TOPS[0]
        for x in TOPS:
            add("lone", x, [(x, -.5), (clear, -.75)], "repeat")
        add("duplicates", top, [(top, -.5), (clear, -.75), (clear.lower().rstrip(".") + "!", -1.0)], "repeat")
        add("outside", top, [(top, -.5), (clear, -.75), (second, -3.51)], "repeat")
        add("agree", top, [(top, -.5), (clear, -.75), (second, -1.0)], win)
        add("boundary", top, [(top, -.5), (clear, -.75), (second, -3.5)], win)
        add("reordered", top, [(clear, -.75), (second, -1.0), (top, -.5)], win)
        add("conflict", top, [(top, -.5), (clear, -.75), (second, -1.0), (other, -1.1)], "repeat")
        add("outside-conflict", top, [(top, -.5), (clear, -.75), (second, -1.0), (other, -4.0)], win)
        add("independent", second, [(top, -.5), (clear, -.75)], win)
        add("same-independent", clear, [(top, -.5), (clear, -.75)], "repeat")
        add("outside-independent", second, [(top, -.5), (clear, -.75), (second, -4.0)], "repeat")
        add("known", clear, [(clear, -.5), (second, -.75)], win)
        add("readings-lone", top, [(top, -.5), (clear, -.75)], "legacy-repeat", mode="readings", rank_only=True)
        add("readings-agree", top, [(top, -.5), (clear, -.75), (second, -1.0)], action, mode="readings", rank_only=True)

    top = TOPS[-1]
    add("keep-read", top, [(top, -.5), ("List checkpoints.", -.75)], steps("map.checkpoints"))
    add("possible-nav", top, [(top, -.5), ("Go to 5 seconds.", -.75), ("Go to 8 seconds.", -1.0)], "legacy-repeat",
        mode="readings", permit_navigation=True)
    add("cannot-cancel-correction", top, [(top, -.5), ("Go to 5 seconds.", -.75), ("Jump to 5 seconds.", -1.0),
                                          ("No wait, don't go to five.", -1.1)], "repeat")
    qualified = "Start the search on GPU."
    add("keep-unresolved-top", qualified, [(qualified, -.5), ("Start the search.", -.75),
                                             ("Begin the search.", -1.0)], "repeat")
    add("unparsed-qualifier-conflict", top, [(top, -.5), ("Start the search.", -.75),
                                            ("Begin the search.", -1.0), (qualified, -1.1)], "repeat")
    add("unparsed-strategy-conflict", top, [(top, -.5), ("Start the search.", -.75),
                                           ("Begin the search.", -1.0), ("Start Tree search.", -1.1)], "repeat")
    add("unbounded-recovery", top, [(top, -.5), ("Go to 5 seconds.", -.75),
                                    ("Jump to 5 seconds.", -1.0), ("Durn another muddle.", -1.1),
                                    ("Blarp another racer.", -1.2)], "repeat")
    add("over-budget-recovery", "wharble " * 35, [(top, -.5), ("Go to 5 seconds.", -.75),
                                                ("Jump to 5 seconds.", -1.0), ("glorp " * 38, -1.1)], "repeat")
    add("staged", top, [(top, -.5), ("Start the search.", -.75)], "restore", preview_staged=True)
    add("typed-unchanged", "Go to 5 seconds.", [(top, -.5), ("Stop the search.", -.75)], steps("viewer.seek", {"argument":"5"}), mode="typed")
    add("partial-unchanged", top, [(top, -.5), ("Stop the search.", -.75)], "idle", final=False)
    add("malformed", top, [(top, -.5)], "idle", alternatives=[dict(text=top, nonfinite=True), dict(text="Stop the search.", logprob=-.75)])
    add("duplicate-numbers", top, [(top, -.5), ("Go to five seconds.", -.75), ("Go to 5 seconds.", -1.0)], "repeat")
    if new_surface:
        for t in ("Start the bruteful.", "Start the brute fools.", "Run the brute-full search."):
            a, b = "Start Basic brute force.", "Run Basic brute force."
            add("scoped-lone", t, [(t, -.5), (a, -.75)], "repeat")
            add("scoped-duplicate", t, [(t, -.5), (a, -.75), (a.upper(), -1.)], "repeat")
            add("scoped-agree", t, [(t, -.5), (a, -.75), (b, -1.)], steps("setup.basic_start_v1"))
            add("scoped-conflict", t, [(t, -.5), (a, -.75), (b, -1.), ("Start Tree search.", -1.25)], "repeat")
    else:
        add("legacy-never-grant", "Start the bruteful.", [("Start the bruteful.", -.5), ("Start Basic brute force.", -.75)],
            "idle", _fv_advertised_post052={"setup.basic_start_v1": True})
    return out


def check(q, a, expected):
    assert q["id"] == a["id"] and a["context_revision"] == q["context_revision"]
    if isinstance(expected, list):
        assert a.get("kind") == "program" and not a.get("uncertain") and a.get("steps") == expected, (q,a,expected)
    elif expected == "repeat":
        assert a.get("kind") in {"clarify", "refuse"} and (a.get("question") == REPEAT or a.get("reason") == REPEAT or
                a.get("status_hint") == "disagree"), (q, a)
        assert not any(a.get(f) for f in ("allow_default", "options", "steps", "chosen_text")), (q,a)
    elif expected == "legacy-repeat":
        assert a.get("kind") == "refuse" and a.get("status_hint") == "disagree" and a.get("reason") == REPEAT, (q,a)
    elif expected == "restore":
        assert a.get("kind") == "refuse" and a.get("restore_preview") is True and not a.get("steps"), (q,a)
    elif expected == "idle":
        assert not any(a.get(f) for f in ("options", "allow_default", "steps", "chosen_text")), (q,a)
    else:
        assert a.get("kind") == "none" and a.get("status_hint") == "agree" and a.get("command") == expected, (q,a,expected)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("wasm", type=Path)
    p.add_argument("caps", type=Path)
    p.add_argument("evidence", type=Path)
    p.add_argument("--baseline", action="store_true", help="collect red results without requiring the fix")
    p.add_argument("--complete", action="store_true")
    args = p.parse_args()
    new = "setup.basic_start_v1" in {r["name"] for r in json.loads(args.caps.read_text())["capabilities"]}
    requests = cases(new)
    actual = collect(args.wasm, args.caps, [q for q, _ in requests])
    args.evidence.mkdir(exist_ok=True, parents=True)
    issues, tally = [], collections.Counter()
    with (args.evidence / "requests.jsonl").open("w") as qout, (args.evidence / "results.jsonl").open("w") as out:
        for (request, answer), (_, expected) in zip(actual, requests):
            qout.write(json.dumps(request) + "\n")
            out.write(json.dumps(dict(request=request, actual=answer, expected=expected)) + "\n")
            if expected in ("repeat", "legacy-repeat"):
                tally["unsafe_fallback"] += bool(answer.get("steps") or answer.get("options") or answer.get("chosen_text"))
            try:
                check(request, answer, expected)
                tally["passed"] += 1
            except AssertionError as e:
                issues.append(e)
    print(f"{len(requests)} checks; {tally['passed']} passed; {tally['unsafe_fallback']} unsafe fallbacks")
    for e in issues if args.complete else issues[:10]:
        print(*(e.args))
    if issues and not args.baseline:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
