#!/usr/bin/env python3
"""Independent contracts for geometry, event windows, and composed search."""
import collections
import json
from pathlib import Path
import subprocess
import sys

wasm, caps, output = sys.argv[1:4]
cases = []

def case(text, cap="", args=None, **kw):
    cases.append((text, cap, args or {}, kw))

def size(text, mode, **fields):
    case(text, "setup.target_resize_v1", {"mode": mode, **fields})

def point(text, distance):
    case(text, "setup.point_place_v1", {"frame": "car", "ahead_m": distance})

size("Add two metres to the width of the box.", "add", width_m=2)
size("Subtract half a meter from the length of the selected box.", "add", length_m=-.5)
size("Raise the box’s height by 1 m without moving it.", "add", height_m=1)
size("Lower my box height by a metre without moving it.", "add", height_m=-1)
size("Give the box an extra meter of height.", "add", height_m=1)
size("Widen the selected box by 2 m.", "add", width_m=2)
size("Give the box a two-by-four-metre footprint.", "set", length_m=2, width_m=4)
size("I want the box four wide and two long.", "set", length_m=2, width_m=4)
size("I want my box to be three by five, same height as before.", "set", length_m=3, width_m=5)
size("Give my box 3 more metres on the width.", "add", width_m=3)
point("Drop a target point three metres down the car’s heading.", 3)
point("Put the point target in front of the car by six meters.", 6)
point("Change to point, and put that point three metres in front of the car.", 3)

def ref(kind, number=0, offset_ms=0):
    return dict(kind=kind, number=number, offset_ms=offset_ms)

def window(text, start_ms=0, start=None, end=None):
    spec=dict(capability=None, preserve_first_match=False, start_ms=start_ms,
              start_event=start, end_event=end, end_at_start_event=False, navigation=0)
    case(text, "passes.set_window", {"pass_window": spec})

window("Only change my inputs from 0.5 seconds up to the next pickup.", 500, end=ref(2))
window("Have the input passes work from half a second to checkpoint time.", 500, end=ref(0))
window("From half a second to the next checkpoint, allow the passes to change inputs.", 500, end=ref(2))
window("Start the passes at 0.5 and let them run up to the next CP.", 500, end=ref(2))
window("Set my modification window from 510 ms to the next pickup.", 510, end=ref(2))
window("Only modify inputs between 0.65 seconds and the next checkpoint hit.", 650, end=ref(2))
window("Pass window: first checkpoint through finish time.", start=ref(4), end=ref(7))
window("Pass window: checkpoint 2 through finish time.", start=ref(6,2), end=ref(7))

case("Only accept car Y values of at least 77.", "setup.condition", {"expr": "car.position.y >= 77"})
case("Set the car height condition to above Y 77.", "setup.condition", {"expr": "car.position.y > 77"})
case("The Y coordinate must be at least 82, including 82.", "setup.condition", {"expr": "car.position.y >= 82"})
case("I need Y over 77, strictly over.", "setup.condition", {"expr": "car.position.y > 77"})
case("Change my condition to be that the car is above 155 on Y.", "setup.condition", {"expr": "car.position.y > 155"})
case("The condition should be Y above a hundred and fifty five, not equal.", "setup.condition", {"expr": "car.position.y > 155"})
case("Can we score by finish time now?", "search.set_target", {"argument": "finish time"})
case("Put my target on velocity instead.", "search.set_target", {"argument": "velocity"})

lead="Put the race at the checkpoint time, let my passes change inputs from half a second until that checkpoint, and brute force for maximum speed, with car Y at least 82. "
run="Run the search on the optimized CPU backend. "
watch="Ping me at base plus two kph or at five thousand attempts."
plan=lead+run+watch
assert len(plan)>256
args=dict(checkpoint={"kind":0,"number":0}, modification_start_ms=500,
          minimum_world_y=82, improvement_kph=2, attempts_limit="5000")
case(plan, "search.apply_plan", args, stable=True)
case(lead+run+"Ping me if it gets two kph above base or after five thousand attempts.",
     "search.apply_plan", args, stable=True)
case("Put the race at the next checkpoint time, let my passes change inputs from 0.45s until that checkpoint, and brute force for maximum speed, with world Y at least eighty-two. Start on optimized CPU. Ping me at baseline plus two kph or after five thousand attempts.",
     "search.apply_plan", {**args,"checkpoint":{"kind":1,"number":0},"modification_start_ms":450}, stable=True)
case(plan, "search.apply_plan", args, stable=True, only_speech=True,
     alternatives=[dict(text=plan,logprob=-1),dict(text=lead+run+"Ping me if it gets two kph above base or after 5000 attempts.",logprob=-2)])
case(plan, stable=True, only_speech=True, alternatives=[dict(text=plan,logprob=-1),
     dict(text=plan.replace("at least 82","at least 83"),logprob=-2)], disagree=True)
case(plan, stable=True, only_speech=True, alternatives=[dict(text=plan,logprob=-1),
     dict(text=plan.replace("CPU backend","GPU backend"),logprob=-2)], disagree=True)
case(plan, stable=True, only_speech=True, alternatives=[dict(text=plan,logprob=-1),
     dict(text=plan.replace("base plus two kph","base plus ten kph"),logprob=-2)], disagree=True)
case(plan, stable=True, only_speech=True, alternatives=[dict(text=plan,logprob=-1),
     dict(text=plan.replace("at five thousand","at four thousand"),logprob=-2)], disagree=True)
case(plan, "search.apply_plan", args, stable=True, only_speech=True,
     alternatives=[dict(text=plan,logprob=-1),dict(text=plan.replace("at least 82","at least 83"),logprob=-6)])
case(plan, only_speech=True, stable=False, stage=True)
case(lead+run+"Ping me", only_speech=True, final=False,
     prefix=dict(checkpoint={"kind":0,"number":0},modification_start_ms=500,maximum_speed=True,minimum_world_y=82,optimized_cpu=True))
case(lead+run.replace("CPU","GPU")+"Ping me", only_speech=True, final=False, prefix=None)
for text in [
    "What is the width of my box?",
    "Can I widen the box by 2 metres?",
    "Do not give my box an extra meter of height.",
    "Give the box an extra meter of height if the car reaches the goal.",
    "Only change my inputs from 0.503 seconds to the next pickup.",
    "Should I change my pass window from 500 ms to the next pickup?",
    "What is the next pickup?",
    "The Y coordinate must be over 82, including 82.",
    "The Y coordinate must be at least 82, including 81.",
    "Does finish time have a different target?",
    plan.replace("optimized CPU","reference CPU"),
    plan.replace("brute force","tree search"),
    plan.replace("or at five","and at five"),
    plan.replace("Ping me","Do not start. Ping me"),
    plan.replace("that checkpoint","checkpoint 3"),
]:
    case(text, stable=True)

reqs=[]
for i,(text,cap,args,opts) in enumerate(cases):
    for mode in (["speech"] if opts.get("only_speech") else ["typed","speech"]):
        q=dict(id=f"p22-contract-{i}-{mode}",context_revision=i+1,interface=1,
               transcript=text,mode=mode,final=opts.get("final",True),context={})
        if mode=="speech":q.update(native_final=True,confidence=-1,stable=opts.get("stable",False))
        if "alternatives" in opts:q.update(alternatives=opts["alternatives"])
        if opts.get("stage"):q.update(preview_staged=True)
        reqs.append((q,cap,args,opts))
proc=subprocess.run(["node","tools/run-module.js",wasm,caps],
                    input="".join(json.dumps(q)+"\n" for q,*_ in reqs),
                    text=True,capture_output=True,check=True)
res=list(map(json.loads,proc.stdout.splitlines()))
assert res.pop(0).get("ok") and len(res)==len(reqs)
stats=collections.Counter()
with Path(output).open("w") as f:
    for (q,cap,args,opts),r in zip(reqs,res):
        assert q["id"]==r["id"]
        ss=r.get("steps",[])
        if cap:
            ok=(r["kind"]=="program" and [s["capability"] for s in ss]==[cap]
                and ss[0]["args"]==args) if cap in ("setup.target_resize_v1","setup.point_place_v1","search.apply_plan") else (
                r["kind"]=="program" and [s["capability"]for s in ss]==[cap] and
                all(ss[0]["args"].get(k)==v for k,v in args.items()))
        else:
            dangerous={"setup.target_resize_v1","setup.point_place_v1","setup.condition","passes.set_window",
                       "search.set_target","search.set_backend","search.start","search.apply_plan"}
            ok=not any(s["capability"]in dangerous for s in ss)
            if opts.get("disagree"):ok &= r.get("status_hint")=="disagree" and r.get("restore_preview") is True
            if opts.get("stage"):ok &= r.get("restore_preview") is True
            if "prefix" in opts:ok &= r.get("prefix")==opts["prefix"] and not ss
        stats[q["mode"],"pass" if ok else "fail"]+=1
        f.write(json.dumps(dict(request=q,expect_cap=cap,expect_args=args,ok=ok,reply=r),ensure_ascii=False)+"\n")
        if not ok: print("FAIL",q["id"],q["transcript"],cap,args,r)
print(dict(stats))
raise SystemExit(any(k[1]=="fail"for k in stats))
