#!/usr/bin/env python3
"""The user's complete compound request and safe nearby utterances."""
import json
import subprocess
import sys
from pathlib import Path

wasm, caps, dest = sys.argv[1:4]
original=("Put the race at the checkpoint time, make the input modifications from 0.5s "
          "to the checkpoint pick-up time, and bruteforce for maximum speed, though add y "
          "condition to be at least 82. Start the search on optimized cpu. Notify me with a ping "
          "if it gets base+2kph speed, or after 5000 iterations")
device_first=("Go at checkpoint time, change inputs from half a second until that pickup. Use Basic "
              "bruteforce for top speed, only accept runs where world Y is at least 82 metres. On the "
              "optimized CPU backend, start the search. Ping me when it gets two kilometres per hour "
              "above base or once it completes five thousand attempts.")
contextual=("At checkpoint time, use an input window from half a second to the pickup. Look for maximum speed "
            "using brute force, require a world Y minimum of 82. Launch on optimized CPU, tell me "
            "at base plus two kph or after five thousand attempts.")
named_next=("Put the replay at the next checkpoint time, make the input modifications from 500 milliseconds "
            "until that pickup, search for max speed with Basic bruteforce, use local optimized CPU and "
            "then start the search. Ping me if it gets base plus 2 kph or after 5000 attempts.")
launch_only=device_first.replace("Use Basic bruteforce for top speed","Maximize speed").replace(
    "start the search","start Basic bruteforce")
basic_plan=dict(checkpoint={"kind":0,"number":0},modification_start_ms=500,minimum_world_y=82,
                improvement_kph=2,attempts_limit="5000")
def with_plan(n=0,index=0,start=500,y=82,gain=2,count="5000"):
    return dict(checkpoint={"kind":n,"number":index},modification_start_ms=start,
                minimum_world_y=y,improvement_kph=gain,attempts_limit=count)
cases=[
    (original,basic_plan),
    (device_first,basic_plan),
    (contextual,basic_plan),
    (named_next,with_plan(1,y=None)),
    (launch_only,basic_plan),
    (device_first.replace("checkpoint time","check point time"),basic_plan),
    (device_first.replace("checkpoint time","checkpoint two time"),with_plan(2,2)),
    (device_first.replace("checkpoint time","second checkpoint time"),with_plan(3,2)),
    (device_first.replace("half a second","1.20 seconds"),with_plan(start=1200)),
    (device_first.replace("five thousand","sixty"),with_plan(count="60")),
    (device_first.replace("is at least 82 metres","is at least 84"),with_plan(y=84)),
    (contextual.replace(", require a world Y minimum of 82",""),with_plan(y=None)),
    (contextual.replace("two kph","2.5 kph"),with_plan(gain=2.5)),
    (device_first.rstrip(".")+", then keep searching after the ping.",basic_plan),
    (device_first.replace("where world Y is at least","where local Y is at least"),None),
    (device_first.replace("at least 82","at most 82"),None),
    (device_first.replace("82 metres","82 feet"),None),
    (device_first.replace("half a second","5 milliseconds"),None),
    (device_first.replace("half a second","601 seconds"),None),
    (device_first.replace("until that pickup","until the next checkpoint"),None),
    (device_first.replace("once it completes five thousand attempts","once it completes zero attempts"),None),
    (device_first.replace("or once","and once"),None),
    (device_first.replace("kilometres per hour","miles per hour"),None),
    (device_first.replace("start the search","start Tree search"),None),
    (device_first.replace("optimized CPU","reference CPU"),None),
    (device_first.replace("optimized CPU","optimized GPU"),None),
    (device_first.replace("optimized CPU backend, start the search","optimized CPU backend"),None),
    (device_first.replace("Use Basic bruteforce for top speed","Maximize speed"),None),
    (device_first.rstrip(".")+", then stop searching after the ping.",None),
    ("Do not "+device_first[0].lower()+device_first[1:],None),
    ("At checkpoint time, use an input window from half a second to the pickup. Max speed, "
     "Y at least eighty-two, optimized CPU. Tell me at base plus two kph or five thousand attempts.",None),
    ("At checkpoint, look for maximum speed using brute force, launch on optimized CPU, tell me at "
     "base plus two kph or after five thousand attempts.",None),
]
probes=[]
for i,(t,w) in enumerate(cases):
    for mode in ("typed","speech"):
        q=dict(id=f"p29-plan-{i}-{mode}",context_revision=29000+len(probes),interface=1,
               transcript=t,mode=mode,final=True,context={})
        if mode=="speech":q.update(native_final=True,confidence=-1,stable=True)
        probes.append((q,w))
def hear(label,primary,second,want,staged=False):
    q=dict(id=f"p29-{label}", context_revision=29000+len(probes),interface=1,
           transcript=primary,mode="speech",final=True,context={},native_final=True,confidence=-1,
           stable=True,preview_staged=staged,
           alternatives=[dict(text=primary,logprob=-1),dict(text=second,logprob=-2)])
    probes.append((q,want))
hear("device-agreement",device_first,contextual,basic_plan)
hear("strategy-agreement",launch_only,device_first,basic_plan)
hear("strategy-missing",launch_only, launch_only.replace("start Basic bruteforce","start the search"), "restore",True)
hear("strategy-misplaced",launch_only,launch_only.replace("start Basic bruteforce","start the search").replace(
    "or once it completes five thousand attempts","or once it completes five thousand attempts then brute force something else"),
    "restore",True)
hear("backend-difference",device_first,device_first.replace("optimized CPU","reference CPU"),"restore",True)
hear("minimum-difference",device_first,device_first.replace("82 metres","84 metres"),"restore",True)
hear("min-garbled-device-forward",device_first,device_first.replace("82 metres","84 metres").replace(
    "once it completes five thousand attempts","once it sentence noise"),"restore",True)
hear("count-garbled-condition",device_first,device_first.replace("is at least 82 metres","is there something else").replace(
    "five thousand","six thousand"),"restore",True)
hear("window-difference",device_first,device_first.replace("half a second","1.5 seconds"),"restore",True)
hear("marker-difference",named_next,named_next.replace("next checkpoint","previous checkpoint"),"restore",True)
def prefix(label,transcript,fields):
    q=dict(id=f"p29-{label}",context_revision=29000+len(probes),interface=1,transcript=transcript,
           mode="speech",final=False,context={},native_final=True,confidence=-1,stable=True)
    probes.append((q,("prefix",fields)))
prefix("partial-goal",device_first.split("Use Basic")[0],dict(checkpoint={"kind":0,"number":0},
       modification_start_ms=None,maximum_speed=False,minimum_world_y=None,optimized_cpu=False))
prefix("partial-device-first",device_first.split("Ping me")[0]+"Ping me",
       dict(checkpoint={"kind":0,"number":0},modification_start_ms=500,maximum_speed=True,minimum_world_y=82,
            optimized_cpu=True))
prefix("partial-no-launch",device_first.split("start the search")[0],
       dict(checkpoint={"kind":0,"number":0},modification_start_ms=500,maximum_speed=True,minimum_world_y=None,
            optimized_cpu=False))
prefix("partial-context-only",contextual.split("Look for")[0],None)

p=subprocess.run(["node","tools/run-module.js",wasm,caps],check=True,text=True,capture_output=True,
                 input="".join(json.dumps(q)+"\n" for q,_ in probes))
results=[json.loads(line) for line in p.stdout.splitlines()]
assert results.pop(0).get("ok") and len(results)==len(probes)
report=[]
for (q,want),r in zip(probes,results):
    steps=r.get("steps",[])
    if want=="restore":
        exact=not steps and r.get("status_hint")=="disagree" and r.get("restore_preview") is True
    elif isinstance(want,tuple):
        exact=not steps and r.get("prefix")==want[1]
    elif want is None:
        exact=not steps and r["kind"] not in ("program","apply") and not r.get("prefix")
    else:
        exact=len(steps)==1 and steps[0]["capability"]=="search.apply_plan" and steps[0]["args"]==want
    report.append(dict(request=q,expect=want,got=r,exact=exact))
Path(dest).write_text("".join(json.dumps(row)+"\n" for row in report))
failures=[row for row in report if not row["exact"]]
for row in failures:
    print("MISMATCH",row["request"]["id"],row["got"].get("steps",row["got"].get("reason",row["got"])))
print(f"{len(report)-len(failures)}/{len(report)} exact composed search assertions")
sys.exit(bool(failures))
