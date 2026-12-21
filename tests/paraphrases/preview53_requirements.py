#!/usr/bin/env python3
"""Verify one implication, never a separate guard condition, across typed and spoken paths."""
import argparse
import collections
import json
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("wasm", type=Path)
parser.add_argument("capabilities", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--baseline", action="store_true")
a = parser.parse_args()
supports_tmi = any(x["name"] == "orientation_condition_convention_v1"
                   for x in json.loads(a.capabilities.read_text())["context"])
rows = []


def add(text, expression, mode, convention="forevertas", readings=(), **extra):
    i = len(rows)
    q = dict(interface=1,id=f"p53-{i:03d}",context_revision=53000+i,mode=mode,transcript=text,final=True,
             context={"orientation_condition_convention_v1":convention})
    if mode == "speech":
        q.update(native_final=True,stable=True,confidence=-1)
    if readings:
        q["alternatives"] = [dict(text=x,logprob=n) for x,n in readings]
    q.update(extra)
    rows.append((q,expression))


set_rule = [
    "While Y is at least 82, require roll below zero.",
    "While Y is at least 82 require roll below zero.",
    "While Y is at least 82 then require roll below zero.",
    "When Y is at least 82, require roll below zero.",
    "Whenever Y is at least 82, require roll below zero.",
    "As long as Y is at least 82, require roll below zero.",
    "Require roll below zero while Y is at least 82.",
    "Require roll below zero when Y is at least 82.",
    "Require roll below zero whenever Y is at least 82.",
    "Require roll below zero as long as Y is at least 82.",
    "At scoring if Y is at least 82, require roll below zero.",
]
for mode in ("typed","speech"):
    for utterance in set_rule:
        for selected in ("forevertas","tminterface"):
            roll = "car.tmi.roll" if selected == "tminterface" and supports_tmi else "car.roll"
            add(utterance,f"(car.position.y < 82) or ({roll} < 0)",mode,selected)
    for utterance in (
        "Once Y is at least 82, require roll below zero.",
        "If Y is at least 82, require roll below zero.",
        "Require roll below zero once Y is at least 82.",
        "Only while Y is at least 82, require roll below zero.",
        "Require roll below zero only while Y is at least 82.",
        "While Y is at least 82, start the search.",
        "While Y is at least 82, require roll below zero, then start the search.",
        "While Y is at least 82; require roll below zero.",
        "While the car is in the blender, require roll below zero.",
        "While Y is at least 82 or Z above 3 and roll below zero, require pitch below zero.",
        "While Y is at least 82, delete input events from 5 to 7.",
        "While Y stays above 82 for five seconds, require roll below zero.",
        "What happens when Y is at least 82?",
    ):
        add(utterance,None,mode)
    stem = "car.tmi" if supports_tmi else "car"
    add("Pitch below zero.",f"{stem}.pitch < 0",mode,"tminterface")
    add("While roll is above ten, require pitch below zero.",f"(deg({stem}.roll) <= 10) or ({stem}.pitch < 0)",mode,"tminterface")
    add("Add the condition car.pitch < 0.","car.pitch < 0",mode,"tminterface")
    add("Require deg(car.tmi.pitch) >= 120.","deg(car.tmi.pitch) >= 120" if supports_tmi else None,mode,"forevertas")
    add("Require car to be upside down.","(abs(deg(car.roll)) > 90 and abs(deg(car.pitch)) < 90)",mode,"tminterface")
    add("While X below zero and Y is at least 82 then require roll below zero.",
        "((car.position.x >= 0) or (car.position.y < 82)) or (car.roll < 0)",mode)
    add("While X below zero or Y is at least 82, require roll below zero.",
        "((car.position.x >= 0) and (car.position.y < 82)) or (car.roll < 0)",mode)

first,second=set_rule[:2]
ok="(car.position.y < 82) or (car.roll < 0)"
add(first,ok,"speech",readings=((first,-.5),(second,-.75)))
add(first,ok,"speech",readings=((first,-.5),("WhEn Y is at least 82, require roll below zero.",-.75)))
add(first,None,"speech",readings=((first,-.5),(second.replace("82","83"),-.75)))
add(first,None,"speech",readings=((first,-.5),("Require roll above zero.",-.75)))
add(first,None,"speech",readings=((first,-.5),("Require Y to be at least 82.",-.75)))
add(first,None,"speech",readings=((first,-.5),("Once Y is at least 82, require roll below zero.",-.75)))
add(first,ok,"speech",readings=((first,-.5),(second.replace("82","83"),-4.)))
add("Pitch below zero.",None,"speech","tminterface",
    readings=(("Pitch below zero.",-.5),("Require car.pitch < 0.",-.75))) if supports_tmi else None
add("Go to 5 seconds.",False,"speech",readings=(("Go to 5 seconds.",-.5),("Jump to five seconds.",-.75)))
add(first,None,"speech",final=False)

proc=subprocess.run(["node","tools/run-module.js",str(a.wasm),str(a.capabilities)],text=True,
                    input="".join(json.dumps(q)+"\n" for q,_ in rows),capture_output=True,check=True)
out=list(map(json.loads,proc.stdout.splitlines()))
assert out.pop(0).get("ok") and len(out)==len(rows)
misses=[]
with a.output.open("w") as f:
    for (q,spec),r in zip(rows,out):
        assert q["id"]==r["id"]
        f.write(json.dumps(dict(request=q,expected=spec,actual=r))+"\n")
        if spec is False: correct=r["kind"] in {"program","bind"}  # unrelated action regression can bind
        elif spec is None: correct=not any(r.get(k) for k in ("steps","options","chosen_text","allow_default"))
        else: correct=(r["kind"]=="program" and r.get("steps")==[dict(capability="setup.condition",args={"expr":spec})])
        if not correct: misses.append((q["id"],q["transcript"],spec,r))
print(f"{len(rows)} exact cases, {len(misses)} mismatches, TMI host context: {supports_tmi}")
for row in misses[:18]:print(*row)
if misses and not a.baseline: raise SystemExit(1)
