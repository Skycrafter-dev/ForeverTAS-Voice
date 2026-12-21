#!/usr/bin/env python3
"""The seek marker and the input-window end name the same event."""
import json
import subprocess
import sys
from pathlib import Path

wasm, caps, dest = sys.argv[1:4]
tail = (". Use Basic brute force for maximum speed with Y at least 82. Start the search on optimized CPU. "
        "Ping me after 5000 attempts or if it gets base plus two kph.")
def phrase(head, end, start="half a second"):
    return f"Go to {head}, modify inputs from {start} until {end}"+tail
def plan(kind=2, number=2, ms=500):
    return dict(checkpoint=dict(kind=kind,number=number),modification_start_ms=ms,
                minimum_world_y=82,improvement_kph=2,attempts_limit="5000")
a = phrase("checkpoint two time","that pickup")
b = phrase("checkpoint two time","checkpoint two")
c = phrase("the second checkpoint time","the second checkpoint pickup time")
r = phrase("next checkpoint time","that same pickup")
direct = [
    (a,plan()), (b,plan()), (c,plan(3)), (r,plan(1,0)),
    (phrase("checkpoint 2 time","checkpoint number two"),plan()),
    (phrase("checkpoint number 2 time","CP2"),plan()),
    (phrase("checkpoint two time","CP 2"),plan()),
    (phrase("the first checkpoint time","the first pickup"),plan(3,1)),
    (phrase("the second checkpoint time","the second pickup time"),plan(3,2)),
    (phrase("the only checkpoint time","that pickup"),None),
    (phrase("checkpoint time","the same checkpoint"),plan(0,0)),
    (phrase("the third checkpoint time","that same checkpoint time","1.2 seconds"),plan(3,3,1200)),
    (phrase("checkpoint nine time","checkpoint nine pickup time","750 milliseconds"),plan(2,9,750)),
    (phrase("checkpoint 99 time","CP99"),plan(2,99)),
    (phrase("next checkpoint time","the next checkpoint"),None),
    (phrase("checkpoint time","checkpoint two"),None),
    (phrase("checkpoint two time","the second checkpoint"),None),
    (phrase("the second checkpoint time","checkpoint two"),None),
    (phrase("checkpoint two time","checkpoint three"),None),
    (phrase("checkpoint two time","the third pickup"),None),
    (phrase("checkpoint two time","the last checkpoint"),None),
    (phrase("checkpoint two time","the previous checkpoint"),None),
    (phrase("checkpoint two time","checkpoint 999"),None),
    (phrase("checkpoint two time","CP3"),None),
    (phrase("checkpoint two time","the finish"),None),
    (phrase("checkpoint two time","seven seconds"),None),
    (phrase("checkpoint two time","the checkpoint after that"),None),
    (phrase("checkpoint two time","checkpoint two time plus one tick"),None),
    (phrase("checkpoint two time","checkpoint two time or checkpoint three time"),None),
    (phrase("checkpoint two time","checkpoint two","505 milliseconds"),None),
    (phrase("checkpoint two time","checkpoint two").replace("Start the search","Set the search"),None),
    (phrase("checkpoint two time","checkpoint two").replace("optimized CPU","Reference CPU"),None),
]
qs=[]
def request(t,mode="speech",label=None):
    q=dict(interface=1,id=label or f"p42-cp-end-{len(qs)}-{mode}",
           context_revision=42000+len(qs),transcript=t,mode=mode,final=True,context={})
    if mode=="speech": q.update(native_final=True,confidence=-1,stable=True)
    return q
for t,want in direct:
    for mode in ("typed","speech"):
        qs.append((request(t,mode),want))
def alt(label,a,b,want,staged=False,rank=-2):
    q=request(a,label="p42-cp-end-"+label)
    q.update(alternatives=[dict(text=a,logprob=-1),dict(text=b,logprob=rank)],preview_staged=staged)
    qs.append((q,want))
alt("equivalent-number",a,b,plan())
alt("equivalent-number-cp",b,phrase("checkpoint two time","CP2"),plan())
alt("equivalent-ordinal",c,phrase("the second checkpoint time","the second pickup"),plan(3))
alt("weak-other-end",a,phrase("checkpoint two time","checkpoint three"),plan(),rank=-7)
alt("different-end",a,phrase("checkpoint two time","checkpoint three"),"disagree",True)
alt("ordinal-vs-number",a,phrase("checkpoint two time","the second checkpoint"),"disagree",True)
alt("different-end-cp",a,phrase("checkpoint two time","CP3"),"disagree",True)
alt("different-end-pickup",c,phrase("the second checkpoint time","the first pickup"),"disagree",True)
alt("later-relative-end",a,phrase("checkpoint two time","the next checkpoint"),"disagree",True)
alt("implicit-anchor-relative-end",phrase("checkpoint time","that pickup"),phrase("checkpoint time","the next checkpoint"),"disagree",True)
alt("earlier-relative-end",a,phrase("checkpoint two time","the previous checkpoint"),"disagree",True)
alt("last-end",a,phrase("checkpoint two time","the last checkpoint"),"disagree",True)
alt("finish-end",a,phrase("checkpoint two time","the finish"),"disagree",True)
alt("absolute-end",a,phrase("checkpoint two time","7 seconds"),"disagree",True)
alt("end-offset",a,phrase("checkpoint two time","checkpoint two time plus one tick"),"disagree",True)
alt("end-displacement",a,phrase("checkpoint two time","the checkpoint after that"),"disagree",True)
alt("start-disagreement",b,phrase("checkpoint two time","CP2","five seconds"),"disagree",True)
alt("end-disagreement-garbled-field",a,phrase("checkpoint two time","checkpoint three").replace(
        "with Y at least 82","with your microphone really garbled"),"disagree",True)
alt("same-end-garbled-field",a,b.replace("with Y at least 82","with your microphone really garbled"),plan())
for label,t,accepted in (("matching-prefix",b,True),("different-prefix",phrase("checkpoint two time","checkpoint three"),False)):
    q=request(t,label="p42-cp-end-"+label)
    q["final"]=False
    qs.append((q,("prefix",accepted)))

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
    elif isinstance(want,tuple):
        matching=want[1]
        f=r.get("prefix")
        exact=r["kind"]!="program" and not steps and f==dict(
            checkpoint=dict(kind=2,number=2),modification_start_ms=500 if matching else None,
            maximum_speed=matching,minimum_world_y=82 if matching else None,optimized_cpu=matching)
    else:
        exact=r["kind"] not in ("program","bind","apply") and not steps and not r.get("prefix")
    report.append(dict(request=q,expect=want,got=r,exact=exact))
    if not exact:
        print("MISMATCH",q["id"],r["kind"],r.get("status_hint"),r.get("reason"),r.get("steps",[]))
Path(dest).write_text("".join(json.dumps(r,ensure_ascii=False)+"\n" for r in report))
n=sum(x["exact"] for x in report)
print(f"{n}/{len(report)} exact checkpoint-endpoint assertions")
sys.exit(n!=len(report))
