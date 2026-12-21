#!/usr/bin/env python3
"""Check exact plans and no-launch alternatives on old and versioned host surfaces."""
import json,subprocess,sys
from pathlib import Path
w,older,newer,out=sys.argv[1:]
cap="search.apply_plan_if_basic_v1"
legacy="search.apply_plan"
setup="setup.distance_to_finish_configure_v1"
expected=dict(checkpoint=dict(kind=0,number=0),modification_start_ms=500,minimum_world_y=82,
              improvement_kph=2,attempts_limit="5000")
a=("Go to checkpoint time, modify inputs from half a second to checkpoint pickup, maximize speed "
   "with Y at least 82, start on optimized CPU, and ping me if it gets two kph above base or after 5000 attempts.")
b=("Put me at the checkpoint. Change inputs from 0.5 seconds to that pickup, search for max speed "
   "with Y at least 82 on optimized CPU, and ping me at base plus two kph or five thousand attempts.")
c=a.replace("maximize speed","brute force for maximum speed")
d=a.replace("Go to checkpoint time","Go to checkpoint two").replace("checkpoint pickup","that checkpoint")
ellipsis=("At checkpoint time, use an input window from half a second to the pickup. Max speed, "
          "Y at least eighty-two, optimized CPU. Tell me at base plus two kph or five thousand attempts.")
finish="Set brute force to minimize distance remaining to the finish, measured at 8 seconds."
rows=[]
def q(text,before,after,mode="typed",**extra):
    req=dict(interface=1,id=f"p49-{len(rows)}",context_revision=49000+len(rows),mode=mode,final=True,transcript=text)
    if mode=="speech":req.update(native_final=True,confidence=-1,stable=True)
    req.update(extra)
    rows.append((req,before,after))
def step(name,args):
    return [{"capability":name,"args":args}]
for m in ("typed","speech"):
    for text in (a,b):
        q(text,"basic-question",step(cap,expected),m)
    q(c,step(legacy,expected),step(legacy,expected),m)
    q(d,"basic-question",step(cap,dict(expected,checkpoint=dict(kind=2,number=2))),m)
    q(finish,"idle",step(setup,dict(at_ms=8000,basic=True)),m)
    for t in (ellipsis,a[:-1]+"?",a[:-1]+"?!",a.replace("optimized CPU","GPU"),
              b.replace("optimized CPU","reference CPU"),a.replace("maximize speed","use Tree search for maximum speed"),
              a.replace("start on","don't start on"),b.replace("that pickup","the finish"),
              b.replace("that pickup","checkpoint 3"),b.replace("or five thousand","and five thousand"),
              b.replace("search for max speed","max speed"),"yes","Use Basic, or keep the current setup",
              finish.replace("8 seconds","8,1 seconds"),finish+" Maybe start it later."):
        q(t,"idle","idle",m)
    q(a,"basic-question",step(cap,expected),m,
      _fv_advertised_post052={cap:True},context={cap:True,"strategy":"tree"})
for label,other in (("matching",b),("clock",a.replace("half a second","one second")),
                    ("device",a.replace("optimized CPU","CUDA")),("strategy",c),
                    ("height",a.replace("at least 82","at least 87")),
                    ("goal",a.replace("two kph","ten kph")),
                    ("count",a.replace("5000","500")),("question",a[:-1]+"?")):
    alts=[dict(text=a,logprob=-1),dict(text=other,logprob=-2)]
    q(a,"basic-question",step(cap,expected) if label=="matching" else "disagree","speech",alternatives=alts)
q(a,"basic-question","idle","speech",stable=False)
q(a,"restore","idle","speech",preview_staged=True,stable=False)
q(a,"basic-question",step(cap,expected),"speech",alternatives=[
  dict(text=a,logprob=0.),dict(text=c,logprob=-3.1)])
q(a,"idle","idle","typed",final=False)
q(a,"idle","idle","readings")
with open(out,"w") as evidence:
    for host,path,col in (("old",older,1),("new",newer,2)):
        caps={c["name"] for c in json.load(open(path))["capabilities"]}
        assert (cap in caps)==(host=="new")
        runner=subprocess.run(["node","tools/run-module.js",w,path],capture_output=True,check=True,text=True,
                              input="".join(json.dumps(r[0])+"\n" for r in rows))
        replies=list(map(json.loads,runner.stdout.splitlines()))
        assert replies.pop(0).get("ok") and len(replies)==len(rows)
        for r,got in zip(rows,replies):
            req,want=r[0],r[col]
            kind=got.get("kind")
            assert got["id"]==req["id"]
            if isinstance(want,list):
                okay=kind=="program" and got.get("steps")==want
            elif want=="basic-question":
                okay=kind=="clarify" and not got.get("options") and "Use Basic" in got.get("question","")
            elif want=="restore":
                okay=kind=="refuse" and got.get("restore_preview") is True
            elif want=="disagree":
                okay=kind=="refuse" and got.get("status_hint")=="disagree"
            else:
                okay=kind!="program" and not got.get("steps")
            assert okay,(host,req,want,got)
            evidence.write(json.dumps(dict(host=host,request=req,actual=got))+"\n")
        print(host,len(rows),"exact checkpoint strategy and refusal requirements")
