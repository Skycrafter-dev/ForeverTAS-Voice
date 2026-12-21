#!/usr/bin/env python3
"""The search keeps running; either threshold can be said first."""
import json
import subprocess
import sys
from pathlib import Path

wasm, caps, dest = sys.argv[1:4]
p = ("Go to checkpoint time, modify inputs from half a second until that pickup. Use Basic brute force for maximum "
     "speed with Y at least 82. Start the search on optimized CPU. ")
canonical = "Ping me when it gets base plus two kph or after five thousand attempts."
reverse = "Ping me after five thousand attempts or if it gets base plus two kph."
prefers_count = "Tell me once it completes 5,000 attempts or once it gets 2 km/h above base, whichever comes first."
ordinal = p.replace("checkpoint time","second checkpoint time")
def plan(cap=5000, gain=2, marker=0, number=0, window=500):
    return dict(checkpoint=dict(kind=marker,number=number),modification_start_ms=window,
                minimum_world_y=82,improvement_kph=gain,attempts_limit=str(cap))
direct = [
    (p+canonical,plan()),
    (p+reverse,plan()),
    (p+prefers_count,plan()),
    (p+"Notify me at five thousand iterations or at baseline plus two kph.",plan()),
    (p+"Alert me after 60 attempts or two kph above baseline, whichever happens first.",plan(cap=60)),
    (p+"Ping me after 5000 attempts or if it gets two point five kilometres per hour over the base.",plan(gain=2.5)),
    (p+"Ping me when it reaches 5100 attempts or when it reaches base plus 1.5 kph.",plan(cap=5100,gain=1.5)),
    (p+"Tell me after 80 iterations or at base plus two kph, whichever comes first, then keep searching after the ping.",plan(cap=80)),
    (p+"Notify me with a ping after sixty attempts or once it gets base plus two kph.",plan(cap=60)),
    (ordinal+"Ping me after five thousand attempts or twice the baseline speed.",None),
    (ordinal+prefers_count,plan(marker=3,number=2)),
    (p.replace("half a second","1200 milliseconds")+reverse,plan(window=1200)),
    (p+"Ping me at base plus 2 kph or after 5000 iterations, whichever comes first.",plan()),
    (p+"Ping me when it gets 2 kph above base or after five thousand attempts, whichever happens first, then keep searching after the ping.",plan()),
    (p+"Ping after 5000 attempts or if it gets baseline plus 2 km/h.",plan()),
]
controls = [
    "Ping me after five thousand attempts and if it gets base plus two kph.",
    "Ping me when it gets base plus two kph and at five thousand attempts.",
    "Ping me after 5000 attempts or when it gets base plus two kph, whichever comes last.",
    "Ping me after five thousand attempts when it gets base plus two kph.",
    "Ping me after five thousand attempts or only when it gets base plus two kph.",
    "Ping me after five thousand attempts or if it gets 2 miles per hour above base.",
    "Ping me after five thousand attempts or when it reaches a speed of 2 kph.",
    "Ping me after five thousand attempts or at 82 metres above base.",
    "Ping me before five thousand attempts or if it gets base plus two kph.",
    "Ping me after 0 attempts or if it gets base plus two kph.",
    "Ping me after 5.5 attempts or if it gets base plus two kph.",
    "Ping me after five thousand attempts or if it gets two kph below base.",
    "Ping me after five thousand attempts or if it gets base minus two kph.",
    "Ping me after 1000000001 attempts or if it gets base plus two kph.",
    "Ping me after five thousand attempts or if it gets base plus two kph, then stop searching.",
    "Ping me after 5000 attempts and then speed up the replay.",
    "Ping me after 5000 attempts or 6000 attempts.",
    "Ping me after 5000 attempts or by base plus two.",
    "Notify me if it gets faster or when it gets close enough.",
]
direct += [(p+t,None) for t in controls]
direct.extend([
    (p.replace("Use Basic brute force for maximum speed","Maximize speed")+reverse,None),
    (p.replace("Start the search on optimized CPU.","Set optimized CPU.")+reverse,None),
    (p.replace("optimized CPU","Reference CPU")+reverse,None),
])
qs=[]
def request(t,mode="speech",label=None):
    q=dict(interface=1,id=label or f"p41-watch-{len(qs)}-{mode}",
           context_revision=41000+len(qs),transcript=t,mode=mode,final=True,context={})
    if mode=="speech": q.update(native_final=True,confidence=-1,stable=True)
    return q
for t,want in direct:
    for mode in ("typed","speech"):
        qs.append((request(t,mode),want))
def alt(label,a,b,want,staged=False,rank=-2):
    q=request(a,label="p41-watch-"+label)
    q.update(alternatives=[dict(text=a,logprob=-1),dict(text=b,logprob=rank)],preview_staged=staged)
    qs.append((q,want))
alt("agreement-reverse",p+reverse,p+canonical,plan())
alt("agreement-equivalent-units",p+prefers_count,p+reverse,plan())
alt("wrong-and-forward",p+canonical,p+controls[1],"disagree",True)
alt("wrong-and-reversed",p+canonical,p+controls[0],"disagree",True)
alt("wrong-only-when",p+canonical,p+controls[4],"disagree",True)
alt("wrong-last",p+canonical,p+controls[2],"disagree",True)
alt("wrong-before",p+canonical,p+controls[8],"disagree",True)
alt("wrong-bare-and",p+canonical,p+"Ping me if it gets base plus 2 kph and 5000 attempts.","disagree",True)
alt("wrong-both",p+canonical,p+"Ping me once both base plus 2 kph and 5000 attempts are reached.","disagree",True)
alt("wrong-count",p+reverse,p+reverse.replace("five thousand","six thousand"),"disagree",True)
alt("wrong-base",p+reverse,p+reverse.replace("two kph","three kph"),"disagree",True)
alt("wrong-gain-garbled-field",p+canonical,
    p.replace("with Y at least 82","with your microphone really garbled")+
    "Ping me after five thousand attempts or three kph above base.","disagree",True)
alt("wrong-count-garbled-field",p+reverse,p.replace("with Y at least 82","with your microphone really garbled")+
    "Ping me after six thousand attempts or two kph above base.","disagree",True)
alt("weak-and",p+reverse,p+controls[0],plan(),rank=-7)
alt("compatible-garbled-other-field",p+canonical,
    p.replace("with Y at least 82","with the microphone broke up")+"Ping me after 5,000 attempts or two kph above base.",plan())
partial=request(p+reverse,label="p41-watch-streaming")
partial["final"]=False
qs.append((partial,"prefix"))

run=subprocess.run(["node","tools/run-module.js",wasm,caps],
                   input="".join(json.dumps(q)+"\n" for q,_ in qs),text=True,capture_output=True,check=True)
rows=[json.loads(l)for l in run.stdout.splitlines()]
assert rows.pop(0)["ok"] and len(rows)==len(qs)
report=[]
for (q,want),r in zip(qs,rows):
    steps=r.get("steps",[])
    if isinstance(want,dict):
        exact=r["kind"]=="program" and steps==[dict(capability="search.apply_plan",args=want)]
    elif want=="disagree":
        exact=r["kind"]=="refuse" and r.get("status_hint")=="disagree" and not steps and r.get("restore_preview") is True
    elif want=="prefix":
        exact=r["kind"]!="program" and not steps and r.get("prefix")==dict(
            checkpoint=dict(kind=0,number=0),modification_start_ms=500,maximum_speed=True,minimum_world_y=82,optimized_cpu=True)
    else:
        exact=r["kind"] not in ("program","bind","apply") and not steps and not r.get("prefix")
    report.append(dict(request=q,expect=want,got=r,exact=exact))
    if not exact:
        print("MISMATCH",q["id"],r["kind"],r.get("status_hint"),r.get("reason"),r.get("steps",[]))
Path(dest).write_text("".join(json.dumps(r,ensure_ascii=False)+"\n" for r in report))
n=sum(x["exact"] for x in report)
print(f"{n}/{len(report)} exact one-shot watch assertions")
sys.exit(n!=len(report))
