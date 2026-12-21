#!/usr/bin/env python3
"""Read the actual first pickup; only corroborated speech can recover Basic+Start."""
import json,subprocess,sys
w,old,new,dst=sys.argv[1:]
cap_start="setup.basic_start_v1"
cap_read="history.compare_first_pickup"
def intent(name,pickup=0):
    return dict(action=name,argument="",integer=0,opened_replay_seek=None,option_value="",
                pass_window=None,pickup_reference=pickup,predicate=[2,1],rate=0,
                replay_choice=None,replay_event=None,replay_followup=0)
start=[dict(capability=cap_start,args={}),dict(capability="search.start",args=intent("search.start"))]
compare=[dict(capability=cap_read,args=intent(cap_read,1))]
rows=[]
def q(text,before,after,mode="typed",**extra):
    req=dict(interface=1,id=f"p50-{len(rows)}",context_revision=50000+len(rows),mode=mode,final=True,transcript=text)
    if mode=="speech":req.update(native_final=True,confidence=-1,stable=True)
    req.update(extra)
    rows.append((req,before,after))
a="At CP1, compare this History result with the comparison car."
b="Compare the selected History run against the loaded Comparison car at checkpoint one."
c="Compare the selected History result at its first checkpoint with the Comparison car."
heard="Start the bruteful."
clear="Start Basic brute force."
other="Start Tree search."
def av(*s,scores=None):
    if scores is None:scores=[-.5-i*.25 for i in range(len(s))]
    return [dict(text=t,logprob=n)for t,n in zip(s,scores)]
for m in ("typed","speech"):
    for t in (a,b,c,a.replace("CP1","CP 1"),a.replace("CP1","CP one"),a.replace("CP1","C P one")):
        q(t,compare,compare,m)
    for t in (a.replace("CP1","CP2"),a.replace("CP1","CP11"),a.replace("CP1","CP1 on lap two"),
              a.replace("this History result","the fastest race"),a.replace("comparison car","base run"),
              a.replace("this History result","the previous History row"),a+" Then start the search.",
              "Don't compare. "+a):
        q(t,"no-read","no-read",m)
    for t in (heard,"Start the brute fools.","Run the brute-full search."):
        q(t,"blocked","clarify",m)
    q(clear,"idle",start,m)
    q(heard+" Wait, don't start.","idle","idle",m)
    q(heard.rstrip(".")+"?","idle","idle",m)
    q("Tell Robin to "+heard,"idle","idle",m)
    q("yes","idle","idle",m)
q(a,compare,compare,"speech",alternatives=av(a,b))
for conflicting in (c,a.replace("CP1","CP2"),a.replace("comparison car","base run"),
                    a.replace("this History result","the previous History row")):
    q(a,"disagree","disagree","speech",alternatives=av(a,conflicting))
q(c,"disagree","disagree","speech",alternatives=av(c,a))
for t in (heard,"Start the brute fools.","Run the brute-full search."):
    q(t,"blocked","repeat","speech",alternatives=av(t,clear))
    q(t,"blocked","clarify","speech",alternatives=av(t,t))
    q(t,"blocked","clarify","speech",alternatives=av(t,clear,scores=[0,-4]))
    q(t,"blocked","disagree","speech",alternatives=av(t,clear,other))
    q(t,"blocked","disagree","speech",alternatives=av(t,"Start"))
    q(t,"blocked","disagree","speech",alternatives=av(t,clear,"Start Basic brute force on CUDA."))
    q(t,"blocked","clarify","speech",native_final=False,stable=False,confidence=.5,alternatives=av(t,clear))
    q(t,"blocked","disagree","speech",alternatives=[dict(text=t,logprob=-1),dict(text=clear,nonfinite=True)])
q(heard,"idle","idle","typed",final=False,alternatives=av(heard,clear))
q(heard,"idle","idle","readings",alternatives=av(heard,clear))
q(heard,"restore","restore","speech",preview_staged=True,alternatives=av(heard,clear))
q(heard,"blocked","repeat","speech",alternatives=av(heard,clear),_fv_advertised_post052={cap_start:True})
with open(dst,"w") as out:
    for host,path,col in (("old",old,1),("new",new,2)):
        caps={c["name"]for c in json.load(open(path))["capabilities"]}
        assert (cap_start in caps)==(host=="new")
        run=subprocess.run(["node","tools/run-module.js",w,path],capture_output=True,check=True,text=True,
                           input="".join(json.dumps(r[0])+"\n"for r in rows))
        answers=list(map(json.loads,run.stdout.splitlines()))
        assert answers.pop(0).get("ok") and len(answers)==len(rows)
        for row,got in zip(rows,answers):
            q,want=row[0],row[col]; steps=got.get("steps",[])
            assert q["id"]==got["id"]
            if isinstance(want,list):
                expected=want if all(s["capability"]in caps for s in want) else []
                correct=steps==expected and (not expected or got["kind"]=="program")
            elif want=="no-read":
                correct=not any(s.get("capability") in {cap_start,cap_read,"search.start"} for s in steps)
            elif want=="restore":
                correct=got.get("kind")=="refuse" and got.get("restore_preview") is True
            elif want=="idle":
                correct=not steps
            elif want=="repeat":
                correct=(not steps and got.get("kind")=="clarify" and not got.get("options")
                         and "Say the full command again" in got.get("question",""))
            elif want=="clarify":
                correct=not steps and got.get("kind")=="clarify" and "Start Basic" in got.get("question","")
            else:
                correct=not steps and got.get("kind")=="refuse" and got.get("status_hint")==want
            assert correct,(host,q,want,got)
            out.write(json.dumps(dict(host=host,request=q,actual=got))+"\n")
        print(host,len(rows),"exact routing/refusal cases")
