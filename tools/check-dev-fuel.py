#!/usr/bin/env python3
"""Check an unscaled app --check-voice-module log against the evaluated DEV requests.

An ordinary refusal is an answer; a fault or missing row is not. Critical rows
can require a program well below the 60M-instruction shipped per-call cap.
"""
import argparse
import json
import re
from pathlib import Path

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("requests", type=Path)
p.add_argument("log", type=Path)
p.add_argument("--focus", action="append", default=[], metavar="REQUEST_ID")
p.add_argument("--focus-fuel", type=int, default=30_000_000)
p.add_argument("--ceiling", type=int, default=60_000_000, help="the most fuel any row may use")
p.add_argument("--reference", type=Path, help="optionally report content changes from another host log (ignoring version)")
args = p.parse_args()
limit = 60_000_000
if not 0 < args.focus_fuel < limit:
    p.error("--focus-fuel must be a positive number below the unchanged 60M cap")
if not 0 < args.ceiling <= limit:
    p.error("--ceiling must be a positive number up to the unchanged 60M cap")
requests = [json.loads(line) for line in args.requests.read_text().splitlines() if line.strip()]


def entries(path):
    for line in path.read_text().splitlines():
        # A fault has no JSON or ID; keep its position so later rows cannot
        # be mistaken for it. Skip self-test/initialization budget lines.
        m = re.search(r"\tfuel (\d+)(?:\t|$)", line)
        if not m or not line.startswith(("{", "FAULT")):
            continue
        response = json.loads(line.split("\t", 1)[0]) if line.startswith("{") else None
        yield response, int(m.group(1))


rows = list(entries(args.log))
errors = []
if len(rows) != len(requests):
    errors.append(f"{len(rows)} responses for {len(requests)} requests")
top = []
focused = {}
for request, (response, fuel) in zip(requests, rows):
    request_id = str(request["id"])
    if request_id == "NEW-INSTANCE" and response is None:
        continue  # meant to fault (tests/request_cost.py --cold)
    top.append((fuel, request_id))
    if response is None or fuel >= limit:
        errors.append(f"{request_id}: fault or exhausted cap ({fuel})")
    elif fuel > args.ceiling:
        errors.append(f"{request_id}: {fuel:,} fuel, over the ceiling of {args.ceiling:,}")
    elif str(response.get("id")) != request_id:
        errors.append(f"{request_id}: mismatched reply ID")
    if request_id in args.focus:
        focused[request_id] = fuel
        if response is None or response.get("kind") != "program" or fuel > args.focus_fuel:
            errors.append(f"{request_id}: expected a program at or below {args.focus_fuel:,} fuel")

for request_id in args.focus:
    if request_id not in focused:
        errors.append(f"missing focus row {request_id}")
top.sort()
print(json.dumps({
    "requests": len(requests), "rows": len(rows),
    "fuel": {f"p{q}": top[(len(top)-1) * q // 100][0] for q in (50, 95, 99, 100)} if top else {},
    "top": top[-8:][::-1], "focus": focused, "errors": len(errors),
}))
if args.reference:
    def normalized(response):
        if response is None:
            return response
        return {key: value for key, value in response.items() if key != "module"}

    old = list(entries(args.reference))
    if len(old) != len(rows):
        errors.append(f"reference has {len(old)} rows for {len(rows)} candidate rows")
    else:
        changes = [
            (str(request["id"]), (before or {}).get("kind"), (after or {}).get("kind"))
            for request, (before, _), (after, _) in zip(requests, old, rows)
            if normalized(before) != normalized(after)
        ]
        print(json.dumps({"reference_changes": len(changes), "changed_ids_and_kinds": changes[:80]}))
for error in errors[:20]:
    print(error)
raise SystemExit(bool(errors))
