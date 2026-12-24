#!/usr/bin/env python3
"""The self-test on every ForeverTAS that can install the module: one case that fails makes that app refuse the module.

Usage: python3 tests/selftest_hosts.py MODULE.wasm [CAPABILITIES.json...]
Always checked: capabilities/app-0.5.1.json, the published ForeverTAS (0.5.0 has the same capabilities and context). Give
the documents of the next ones too (ForeverTAS --export-capabilities FILE). Same rules as the app (voice_wasm_host.cpp),
but every failing case is listed. A case is left out only when its steps need a capability the app lacks. A context field
the app does not know leaves no case out, so an expectation must not depend on one unless "advertised_expect" covers it."""
import json, os, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
hosts = [os.path.join(here, "../capabilities/app-0.5.1.json"), *sys.argv[2:]]
IGNORED = {"say", "repaired", "debug", "id", "module", "interface", "context_revision"}
node = ["node", os.path.join(here, "../tools/run-module.js"), sys.argv[1]]
run = lambda *more, text="": subprocess.run([*node, *more], input=text, capture_output=True, text=True, check=True).stdout
used = lambda answer: {s["capability"] for steps in [answer.get("steps", [])] + [o.get("steps", []) for o in answer.get("options", [])]
                       for s in steps}


def check(host):
    names = {c["name"] for c in host["capabilities"]}
    with tempfile.NamedTemporaryFile("w", suffix=".json") as f:
        json.dump(host, f)
        f.flush()
        cases = json.loads(run("selftest", f.name))["cases"]
        lines = run(f.name, text="".join(json.dumps(c["request"]) + "\n" for c in cases)).splitlines()[1:]
    assert len(lines) == len(cases), (len(lines), len(cases))
    failed, ran = [], 0
    for c, line in zip(cases, lines):
        name, answer = c["request"]["id"], json.loads(line)
        if missing := used(c["expect"]) - names:
            if c.get("must"):
                failed.append(f"{name}: must run but needs {sorted(missing)}")
            continue
        ran += 1
        if wrong := [k for k, v in c["expect"].items() if k not in IGNORED and answer.get(k) != v]:
            failed.append(f"{name}: {wrong[0]} is {json.dumps(answer.get(wrong[0]))[:200]}, not {json.dumps(c['expect'][wrong[0]])[:200]}")
        elif used(answer) - names:
            failed.append(f"{name}: answers with {sorted(used(answer) - names)}")
    if ran * 10 < len(cases) * 9:
        failed.append(f"only {ran} of {len(cases)} cases can run (90% needed)")
    if missing := set(json.loads(run("info")).get("requires", [])) - names:
        failed.append(f"the module requires {sorted(missing)}")
    return ran, len(cases), failed


bad = 0
for name in hosts:
    with open(name) as f:
        ran, total, failed = check(json.load(f))
    bad += bool(failed)
    print(f"{'REJECTED' if failed else 'ok'} {os.path.basename(name)}: {ran} of {total} cases run, {len(failed)} problems")
    for f in failed:
        print("  ", f)
sys.exit(1 if bad else 0)
