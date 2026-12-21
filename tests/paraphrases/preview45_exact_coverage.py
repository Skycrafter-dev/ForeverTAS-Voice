#!/usr/bin/env python3
"""Replay and pass aliases carry only effects the current host can verify."""
import copy,json,subprocess,sys
from pathlib import Path
w,c,out=sys.argv[1:4]
def intent(cap,argument="",integer=0,event=None):
 return {"action":cap,"argument":argument,"integer":integer,"opened_replay_seek":None,"option_value":"",
         "pass_window":None,"pickup_reference":0,"predicate":[2,1],"rate":0,"replay_choice":None,
         "replay_event":event,"replay_followup":0}
def step(cap,*args):
 return [dict(capability=cap,args=intent(cap,*args))]
def move(src,to):return step("passes.move",str(to),src)
def seek(index,offset=0):
 return step("viewer.seek",f"checkpoint {index}",0,dict(kind=6,number=index,offset_ms=offset))
def first():return step("viewer.seek","first checkpoint",0,dict(kind=4,number=0,offset_ms=0))
redo=step("app.redo_voice_edit")
r="Put back the edit I just undid."
a="Seek to two tenths after CP1’s first pickup."
b="Go to 200 milliseconds after the first pickup of checkpoint one."
p="Move pass 3 immediately before pass 1."
qs=[]
def q(t,expected,mode="speech",label=None):
 case=dict(interface=1,id="p45-"+(label or f"{len(qs)}-{mode}"),context_revision=45000+len(qs),transcript=t,
           mode=mode,final=True,context={})
 if mode=="speech":case.update(native_final=True,confidence=-1,stable=True)
 qs.append((case,expected))
for transcript,result in [
 (r,redo),("Put back the voice edit I just undid.",redo),("Restore the change that I just undid.",redo),
 ("Bring back what I just undid.",redo),("Redo the change I just undid.",redo),("Redo that.",redo),
 ("Put back what I just removed from the other tab.",None),
 ("Put back the last manual edit I just undid.",None),
 ("Put back the edit I just undid, then start the search.",None),
 ("What did I just undo?",None),
 ("Don't put back the edit I just undid.",None),
 (a,seek(1,200)),(b,seek(1,200)),
 ("Jump to the first pickup of CP2.",seek(2)),
 ("Go to the first pickup for checkpoint number two.",seek(2)),
 ("Go to a tenth before CP3's first pickup.",seek(3,-100)),
 ("Jump to half a second after checkpoint 12's first pickup time.",seek(12,500)),
 ("Seek to 400 ms after the first pick-up at CP7.",seek(7,400)),
 ("Go to CP2’s first pickup.",seek(2)),
 ("Go to the first checkpoint.",first()),
 ("Go to the second pickup of checkpoint one.",None),
 ("Seek to CP1's last pickup.",None),
 ("Go to 1 millisecond after CP1's first pickup.",None),
 ("What was the time of CP1's first pickup?",None),
 ("Play from two tenths of a second after CP1’s first pickup.",None),
 ("Seek to CP1's first pickup, then play from there.",None),
 ("Set pass windows from CP1's first pickup until the finish.",None),
 ("Seek to two tenths after the first pickup of the comparison run's CP1.",None),
 (p,move(3,1)),("Place pass 5 directly before pass 4.",move(5,4)),
 ("Put pass one immediately after pass four.",move(1,4)),
 ("Place pass four after pass one.",move(4,2)),
 ("Move the second pass after the first pass.",move(2,2)),
 ("Move input pass 2 to position 1.",move(2,1)),
 ("Move the fifth modifier pass right before the third pass.",move(5,3)),
 ("Move pass 1 before pass 3.",None),
 ("Move pass 1 before pass 2.",None),
 ("Put pass 3 after pass 3.",None),
 ("Swap the order so number two runs before number one.",None),
 ("Swap pass 4 with pass 1.",None),
 ("Move pass 3 just after the checkpoint.",None),
 ("Move this pass before the other one.",None),
 ("Move pass 3 before pass 1, but only for the next search.",None),
 ]:
 for mode in ("typed","speech"):q(transcript,result,mode)
def alt(label,a,b,expected,score=-2):
 q(a,expected,label=label)
 qs[-1][0].update(alternatives=[dict(text=a,logprob=-1),dict(text=b,logprob=score)])
alt("redo-same",r,"Restore the edit that I just undid.",redo)
alt("redo-scope",r,"Put back the last manual edit I just undid.","disagree")
alt("redo-counter",r,"Undo the change you just made.","disagree")
alt("seek-same",a,b,seek(1,200))
alt("seek-installed-alias",a,"Go to 200 milliseconds after checkpoint one.",seek(1,200))
alt("seek-other",a,"Seek to two tenths after CP2’s first pickup.","disagree")
alt("seek-other-offset",a,"Seek to three tenths after CP1’s first pickup.","disagree")
alt("seek-ordinal",a,"Seek to 200 milliseconds after the first checkpoint.","disagree")
alt("seek-last",a,"Seek to 200 milliseconds after CP1's last pickup.","disagree")
alt("seek-weak-other",a,"Seek to two tenths after CP2’s first pickup.",seek(1,200),-7)
alt("pass-same",p,"Move pass 3 to position 1.",move(3,1))
alt("pass-other",p,"Move pass 3 to position 2.","choice-or-disagree")
alt("pass-other-scope",p,"Move pass 3 immediately before pass 1, but only for the next search.","disagree")
alt("pass-unsupported-anchor",p,"Move pass 3 before pass 5.","disagree")
alt("pass-weak-qualifier",p,"Move pass 3 before pass 1 for the next run only.",move(3,1),-7)
alt("seek-missing-bind","Go to the first pickup of CP2.","Go to the first pickup of CP3.","disagree")

def run(reqs):
 p=subprocess.run(["node","tools/run-module.js",w,c],input="".join(json.dumps(q)+"\n" for q in reqs),
                  text=True,capture_output=True,check=True)
 res=[json.loads(l)for l in p.stdout.splitlines()]
 assert res.pop(0)["ok"] and len(res)==len(reqs)
 return res
requests=[copy.deepcopy(q) for q,_ in qs]
rows=run(requests)
for attempt in range(3):
 ids=[i for i,r in enumerate(rows)if r["kind"]=="bind"]
 if not ids:break
 for i in ids:
  q0=requests[i]
  for x in rows[i]["intents"]:
   # The live host resolves pass indices and replay identity before commit.
   bound=x if x["action"] in {"passes.move","viewer.seek"} else None
   if q0["id"]=="p45-seek-missing-bind" and x["argument"]=="checkpoint 3":bound=None
   q0.setdefault("bindings",[]).append(dict(intent=x,bound=bound))
 response=run([requests[i]for i in ids])
 for i,r in zip(ids,response):rows[i]=r
assert not any(r["kind"]=="bind"for r in rows)
report=[]
for q0,(_,want),r in zip(requests,qs,rows):
 k=r["kind"]; steps=r.get("steps",[])
 if isinstance(want,list):exact=k=="program" and steps==want
 elif want=="disagree":exact=k=="refuse" and r.get("status_hint")=="disagree" and not steps
 elif want=="choice-or-disagree":exact=k in {"clarify","refuse"} and r.get("status_hint") in {"choices","disagree"} and not steps
 else:exact=k not in {"program","apply","bind"} and not steps and r.get("status_hint")!="agree"
 report.append(dict(request=q0,expect=want,got=r,exact=exact))
 if not exact:
  print("MISMATCH",q0["id"],q0["transcript"],k,r.get("status_hint"),r.get("reason"),steps)
Path(out).write_text("".join(json.dumps(r,ensure_ascii=False)+"\n"for r in report))
n=sum(x["exact"]for x in report)
print(f"{n}/{len(report)} exact replay, pass-order and redo assertions")
sys.exit(n!=len(report))
