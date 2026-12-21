#!/usr/bin/env python3
"""A distance setup, a search launch, and a view request are distinct effects."""
import copy,json,subprocess,sys
from pathlib import Path
w,ref,new,old,out=sys.argv[1:6]
cap_d="setup.distance_to_finish_configure_v1"
cap_start="setup.distance_to_finish_v1"
def intent(cap,argument=""):
 return dict(action=cap,argument=argument,integer=0,opened_replay_seek=None,option_value="",
             pass_window=None,pickup_reference=0,predicate=[2,1],rate=0,replay_choice=None,
             replay_event=None,replay_followup=0)
def step(cap,**args):return dict(capability=cap,args=args)
def cmd(cap,arg=""):return dict(capability=cap,args=intent(cap,arg))
def configure(t):return [step(cap_d,at_ms=t,basic=True)]
def launched(t):return [step(cap_start,at_ms=t),cmd("search.start")]
base=[cmd("tas.inputs")]
tests=[]
def q(text,want,mode="speech",**extra):
 i=len(tests)
 req=dict(interface=1,id=f"p47-{i}",context_revision=47000+i,context={},mode=mode,final=True,transcript=text)
 if mode=="speech":req.update(native_final=True,confidence=-1,stable=False)
 req.update(extra)
 tests.append((req,want))
def modes(text,want):
 for m in ("typed","speech"):q(text,want,m)
bare="Brute force distance to the finish at eight seconds."
start="Start basic brute force for distance to the finish at 8 seconds."
for t,want in [
 (bare,configure(8000)),
 ("Bruteforce distance to finish at 8 seconds",configure(8000)),
 ("Brute force distance to finish at 8.",configure(8000)),
 ("Basic brute force distance to finish at 8050 milliseconds.",configure(8050)),
 ("Bruteforce distance left to the finish as measured at 6.05 s.",configure(6050)),
 ("Brute-force the smallest remaining distance to finish at half a second.",configure(500)),
 ("Set brute force to minimize distance remaining to the finish, measured at 8 seconds.",configure(8000)),
 ("Set the search to brute force to minimize the distance remaining to the finish at eight seconds.",configure(8000)),
 ("Set my strategy to basic bruteforce for distance to the finish at 8120 ms.",configure(8120)),
 ("Change the search strategy to basic brute force to minimize distance left to the finish at 8.06 s.",configure(8060)),
 ("Configure basic brute force for distance to finish at eight seconds, without starting it.",configure(8000)),
 ("Use brute force and aim for the smallest distance left to the finish at 8 s.",configure(8000)),
 (start,launched(8000)),
 ("Run basic brute force distance to finish at 8 seconds.",launched(8000)),
 ("Launch a Basic brute-force search to minimize distance remaining to the finish at 8120 ms.",launched(8120)),
 ("Brute force distance to finish at 8.001 seconds.","invalid"),
 ("Brute force distance to finish at 0 s.","invalid"),
 ("Do not brute force distance to finish at eight seconds.","no-search"),
 ("What if we brute force distance to finish at eight seconds?","no-search"),
 ("Brute force distance to finish at eight seconds?","no-search"),
 ("Brute force distance to finish at eight seconds?!","no-search"),
 ("Start basic brute force?","no-search"),
 ("Set the target to distance to finish at 8 s?","no-search"),
 ("Use the graphics card for basic brute force?","no-search"),
 ("Brute force distance to finish at 8 seconds on the GPU.","no-search"),
 ("Brute force distance to finish after 8 seconds.","no-search"),
 ("Brute force distance to checkpoint 1 at 8 seconds.","no-search"),
 ("Brute force distance to finish at 8 seconds then stop.","no-search"),
 ("Open sharing for the highlighted History result.","no-clipboard"),
 ("Open the selected History run because I want its sharing options.","no-clipboard"),
 ("Let me see the inputs for the base run.",base),
 ("Show me the inputs from this tab's base.",base),
 ("Display the inputs of my base run.",base),
 ("Show this tab's base run inputs.",base),
 ("Let me see the inputs for this run.","no-base"),
 ("Let me see the inputs for the selected history run.","no-base"),
 ("Show and export the inputs for the base run.","no-base"),
 ]:modes(t,want)
def beam(a,b,want,rank=-1.5,**kwargs):
 q(a,want,alternatives=[dict(text=a,logprob=-1),dict(text=b,logprob=rank)],**kwargs)
beam(start,bare,"disagree")
beam(start,"Start basic brute force for distance to the finish at 8 seconds?","disagree")
beam(bare,start,"disagree")
beam(start,bare,launched(8000),rank=-6)
beam(bare,start,configure(8000),rank=-6)
beam(start,bare,"disagree",preview_staged=True)
beam(bare,"Bruteforce distance to finish at 8000 ms.",configure(8000))
beam(bare,"Bruteforce distance to finish at 8040 ms.","disagree")
beam(bare,"Set brute force to minimize distance remaining to the finish, measured at 8 seconds.",configure(8000))
beam(start,"Run basic brute force distance to finish at 8000 milliseconds.",launched(8000))
beam(start,"Please stop the current search.","disagree")
q(bare,"proposal",native_final=False,confidence=.5)
q(bare,configure(8000),native_final=False,confidence=.96)
q(bare,"no-search",final=False)
q(bare,"blocked",preview_staged=True)
q(bare,configure(8000),alternatives=[dict(text=bare,logprob=-1)]+[
   dict(text=t,logprob=-1.1-i/12) for i,t in enumerate([
     "Bruteforce distance to finish at 8000 ms.",
     "Brute force minimum distance left to finish at eight seconds.",
     "Basic brute force distance to finish at 8 s.",
     "Configure basic bruteforce for distance to the finish at 8 seconds.",
     "Set brute force to minimize distance remaining to the finish, measured at 8 seconds.",
     "Set the search strategy to basic bruteforce to minimize the distance remaining to the finish at 8000 milliseconds.",
     "Use brute force and aim for the smallest distance left to the finish at 8 s.",
     "Brute force distance to finish at 8 s, don't start yet.",
     "Select Basic brute force for the distance to the finish at 8000 milliseconds.",
     "Set up Basic brute force minimizing remaining distance to finish at 8 s.",
     "Brute force the distance to the finish measured at 8 s.",
   ])])
q(start,launched(8000),alternatives=[dict(text=start,logprob=-1)]+[
   dict(text=t,logprob=-1.1-i/12) for i,t in enumerate([
     "Start a finish-distance search using Basic brute force at eight seconds.",
     "Launch a Basic brute-force search to minimize distance remaining to the finish at eight seconds.",
     "Run basic brute force distance to finish at 8000 milliseconds.",
   ]*4)][:11])
def ask(path,cap,qs):
 p=subprocess.run(["node","tools/run-module.js",path,cap],input="".join(json.dumps(q)+"\n" for q in qs),
                  text=True,capture_output=True,check=True)
 a=[json.loads(l)for l in p.stdout.splitlines()]
 assert a.pop(0)["ok"] and len(a)==len(qs)
 return a
def exact(q,want,r):
 steps=r.get("steps",[])
 kind=r["kind"]
 hint=r.get("status_hint")
 if isinstance(want,list):return kind=="program" and steps==want
 if want in {"no-search","no-base","no-clipboard"}:
  denied={"no-search":{cap_d,cap_start,"setup.gpu_basic_v1","setup.basic_start_v1","search.start","search.stop",
                        "search.set_strategy","search.set_backend","search.set_target","search.evaluate_base"},
          "no-base":{"tas.inputs","tas.inputs_between","results.export"},
          "no-clipboard":{"history.share_run","history.copy_inputs"}}[want]
  return not any(x["capability"] in denied for x in steps) and not any(
     x["capability"] in denied for o in r.get("options",[])for x in o.get("steps",[]))
 return hint==want and not steps and (not q.get("preview_staged") or r.get("restore_preview") is True)
qs=[q for q,_ in tests]
a,b=ask(ref,new,qs),ask(w,new,qs)
old_ref,old_next=ask(ref,old,qs),ask(w,old,qs)
report=[]
for (req,want),r,r0,o,o0 in zip(tests,b,a,old_next,old_ref):
 ok=exact(req,want,r)
 if not ok:print("FAIL",req["id"],repr(req["transcript"]),repr(want),r.get("kind"),r.get("status_hint"),r.get("steps"),r.get("reason"))
 report.append(dict(request=req,expected=want,stock=r0,actual=r,older_stock=o0,older_actual=o,exact=ok,
                    stock_exact=exact(req,want,r0)))
Path(out).write_text("".join(json.dumps(row,ensure_ascii=False)+"\n" for row in report))
n=sum(x["exact"]for x in report)
print(f"{n}/{len(report)} exact; stock {sum(x['stock_exact']for x in report)}/{len(report)}")
# Legacy runtimes retain their two explicit and capability-supported distance launch shapes.
assert old_ref[0]["steps"]==old_next[0]["steps"]==launched(8000)
assert not any(z["capability"]==cap_d for r in old_next for z in r.get("steps",[]))
sys.exit(n!=len(report))
