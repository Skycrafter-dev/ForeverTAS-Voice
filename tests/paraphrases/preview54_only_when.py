#!/usr/bin/env python3
"""Plain score restrictions stay independent; temporal consequents cannot leak into setup."""
import argparse
import json
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("wasm", type=Path)
parser.add_argument("capabilities", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--baseline", action="store_true")
a = parser.parse_args()
rows = []
constraint = {
    "Only when speed above 150 km/h.": ("kmh(car.speed) > 150",),
    "Only when car X less than -13.": ("car.position.x < -13",),
    "Only when car Z at most 250.": ("car.position.z <= 250",),
    "Only when car Y greater than 12.5.": ("car.position.y > 12.5",),
    "Please only when speed above 150 km/h, and only when speed below 200 km/h.":
        ("kmh(car.speed) > 150", "kmh(car.speed) < 200"),
    "When Y is at least 82, require roll below zero.":
        ("(car.position.y < 82) or (car.roll < 0)",),
    "While Y is at least 82, require roll below zero.":
        ("(car.position.y < 82) or (car.roll < 0)",),
    "Only when Y is at least 82, require roll below zero.": None,
    "Only when Y is at least 82, start the search.": None,
    "Only when Y is at least 82, then delete input events from 5 to 7.": None,
    "Only when Y is at least 82, go to 5 seconds.": None,
    "Only when somebody talks.": None,
    "Could you tell me what happens only when speed is above 150 km/h?": None,
}
for mode in ("typed", "speech"):
    for text, expressions in constraint.items():
        i = len(rows)
        query = dict(interface=1, id=f"p54-{i:03d}", context_revision=54100+i,
                     mode=mode, transcript=text, final=True)
        if mode == "speech":
            query.update(native_final=True, stable=True, confidence=-1)
        rows.append((query, expressions))

proc = subprocess.run(["node", "tools/run-module.js", str(a.wasm), str(a.capabilities)],
                      text=True, input="".join(json.dumps(q) + "\n" for q, _ in rows),
                      capture_output=True, check=True)
out = list(map(json.loads, proc.stdout.splitlines()))
assert out.pop(0).get("ok") and len(out) == len(rows)
misses = []
with a.output.open("w") as f:
    for (q, expected), r in zip(rows, out):
        assert q["id"] == r["id"]
        f.write(json.dumps(dict(request=q, expected=expected, actual=r)) + "\n")
        if expected is None:
            ok = not any(r.get(k) for k in ("steps", "options", "chosen_text", "allow_default"))
        else:
            ok = r["kind"] == "program" and r.get("steps") == [
                dict(capability="setup.condition", args=dict(expr=expr)) for expr in expected]
        if not ok:
            misses.append((q["id"], q["transcript"], expected, r))
print(f"{len(rows)} exact plain/scoped decisions; {len(misses)} mismatches")
for row in misses:
    print(*row)
if misses and not a.baseline:
    raise SystemExit(1)
