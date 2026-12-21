#!/usr/bin/env python3
"""Check composed replay actions and scoped search/pass/condition requests."""
import json
import subprocess
import sys
from pathlib import Path

wasm, caps, dest = sys.argv[1:4]
gpu={"local_gpu_choices_v1":["cuda","hip"],"selected_local_gpu_v1":"hip"}
none={}
start={"kind":4,"number":0,"offset_ms":0}
finish={"kind":7,"number":0,"offset_ms":0}
next_checkpoint={"kind":2,"number":0,"offset_ms":0}
cases=[
    ("Where’s the next checkpoint? Put me there, then play from there.", "viewer.seek",
     {"replay_event":next_checkpoint,"replay_followup":1}, none),
    ("Where is the first pickup? Put me there.", None, {}, none),
    ("Where’s the next checkpoint? Put me there, then start the search.", None, {}, none),
    ("Where’s the next checkpoint? Put me there, then don't play from there.", None, {}, none),
    ("Where’s the next checkpoint? Put me there, then play from there?", None, {}, none),
    ("Do not go to the next checkpoint then play from there.", None, {}, none),
    ("Set the pass window from the first checkpoint to the finish, then go to the window end.", "passes.set_window",
     {"pass_window":{"start_event":start,"end_event":finish,"navigation":2}}, none),
    ("From the first checkpoint to the finish, that is where the passes may edit.", "passes.set_window",
     {"pass_window":{"start_event":start,"end_event":finish}}, none),
    ("From checkpoint 1 to the finish, that’s where the passes may edit.", "passes.set_window",
     {"pass_window":{"start_event":{"kind":6,"number":1,"offset_ms":0},"end_event":finish}}, none),
    ("From checkpoint 1 to the finish, if the passes may edit, maybe do it.", None, {}, none),
    ("Make the autorestart timer five minutes.", "search.restart_every", {"integer":300}, none),
    ("Set my periodic auto restart interval to eighty seconds.", "search.restart_every", {"integer":80}, none),
    ("Make the autorestart timer 2 seconds.", None, {}, none),
    ("Give the search 120 seconds without a gain, then start over.", "search.restart_on_stall", {"integer":120}, none),
    ("If the search goes nine minutes without an improvement then restart.", "search.restart_on_stall", {"integer":540}, none),
    ("What if the search goes nine minutes without a gain and then restarts?", None, {}, none),
    ("Restart every 5 minutes while paused.", None, {}, none),
    ("Keep the GPU out of this one, CPU only.", "search.use_cpu", {}, none),
    ("Keep the GPU out of this one, CPU only for the next run.", None, {}, none),
    ("Use the GPU backend for this search.", "search.set_backend", {"argument":"hip"}, gpu),
    ("Use the graphics processor for searches.", "search.set_backend", {"argument":"hip"}, gpu),
    ("My searches should run on the GPU.", "search.set_backend", {"argument":"hip"}, gpu),
    ("Switch the search to GPU.", "search.set_backend", {"argument":"cuda"}, {"local_gpu_choices_v1":["cuda"]}),
    ("Use the GPU backend for this search.", None, {}, {"local_gpu_choices_v1":["cuda","hip"]}),
    ("Use the graphics processor for searches.", None, {}, {"local_gpu_choices_v1":[]}),
    ("Use GPU bruteforce.", None, {}, gpu),
    ("Use the graphics processor for basic brute force.", None, {}, gpu),
    ("Is the GPU backend active for this search?", None, {}, gpu),
    ("My search should ping me after it did five thousand tries.", "notifications.existing_job", {"integer":5000}, none),
    ("This search should ping me after it completes 600 attempts.", "notifications.existing_job", {"integer":600}, none),
    ("My search should ping me after it did 500 more tries.", None, {}, none),
    ("My search should ping me after 9999999999 attempts.", None, {}, none),
    ("My search should ping me after 500 attempts or another improvement.", None, {}, none),
    ("Ping whenever the search finds a better run.", "settings.improvement_sound", {"argument":"every"}, none),
    ("Ping me every 500 attempts.", None, {}, none),
    ("Turn my passes that modify brake inputs back off.", "passes.disable", {"argument":"brake","predicate":[2,1]}, none),
    ("Put my brake-modifying passes back to off.", "passes.disable", {"argument":"brake","predicate":[2,1]}, none),
    ("Put back on any of my passes that change the steer.", "passes.enable", {"argument":"steering","predicate":[0,1]}, none),
    ("Reenable all passes that edit the gas inputs.", "passes.enable", {"argument":"gas","predicate":[3,1]}, none),
    ("Leave acceleration alone; switch off the brake-changing passes.", None, {}, none),
    ("Put the brake-modifying passes back to off until the next search.", None, {}, none),
    ("Require a negative roll angle.", "setup.condition", {"expr":"car.roll < 0"}, none),
    ("Require a positive pitch angle.", "setup.condition", {"expr":"car.pitch > 0"}, none),
    ("I want the roll to be below zero.", "setup.condition", {"expr":"car.roll < 0"}, none),
    ("I need the yaw to be above 10 degrees.", "setup.condition", {"expr":"deg(car.yaw) > 10"}, none),
    ("The roll of the car should be below zero?", None, {}, none),
    ("I want the roll to be below zero or above 90 degrees.", None, {}, none),
    ("Is a negative roll needed?", None, {}, none),
]
probes=[]
for i,(t,w,a,c) in enumerate(cases):
    for mode in ("typed","speech"):
        q=dict(id=f"p28-comp-{i}-{mode}",context_revision=28000+len(probes),interface=1,
               transcript=t,mode=mode,final=True,context=c)
        if mode=="speech":q.update(native_final=True,confidence=-1,stable=True)
        probes.append((q,w,a))

def roll_hearing(label,second,want,args):
    t="Require a negative roll angle."
    probes.append((dict(id=label,context_revision=28000+len(probes),interface=1,
                        transcript=t,mode="speech",final=True,context={},native_final=True,
                        confidence=-1,stable=True,alternatives=[dict(text=t,logprob=-1),dict(text=second,logprob=-2)]),
                   want,args))
roll_hearing("p28-roll-agree","Require a negative roll.","setup.condition",{"expr":"car.roll < 0"})
roll_hearing("p28-roll-opposite","Require a positive roll angle.",None,{})
roll_hearing("p28-roll-pitch","Require a negative pitch angle.",None,{})
roll_hearing("p28-roll-question","Is negative roll required?",None,{})

def match(got,want):
    return isinstance(got,dict) and all(k in got and (match(got[k],v) if isinstance(v,dict) else got[k]==v)
                for k,v in want.items())
raw=subprocess.run(["node","tools/run-module.js",wasm,caps],check=True,text=True,capture_output=True,
             input="".join(json.dumps(q)+"\n" for q,_,_ in probes))
results=[json.loads(line) for line in raw.stdout.splitlines()]
assert results.pop(0).get("ok") and len(results)==len(probes)
report=[]
for (q,want,args),got in zip(probes,results):
    steps=got.get("steps",[])
    if want is None:
        exact=not steps and got["kind"] not in ("program","apply") and not got.get("prefix")
    else:
        exact=len(steps)==1 and steps[0]["capability"]==want and match(steps[0]["args"],args)
    report.append(dict(request=q,capability=want,args=args,exact=exact,got=got))
Path(dest).write_text("".join(json.dumps(row)+"\n" for row in report))
failures=[row for row in report if not row["exact"]]
for row in failures:
    print("MISMATCH",row["request"]["id"],row["request"]["transcript"],row["got"].get("steps",row["got"]["kind"]))
print(f"{len(report)-len(failures)}/{len(report)} exact composition assertions")
sys.exit(bool(failures))
