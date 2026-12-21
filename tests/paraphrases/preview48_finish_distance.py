#!/usr/bin/env python3
"""Bare affirmative brute-force wording starts; setters, caution and conflicting readings never do."""
import json,subprocess,sys
from pathlib import Path
w,ref,new,old,oldest,out=sys.argv[1:7]
cap_distance="setup.distance_to_finish_v1"
cap_configure="setup.distance_to_finish_configure_v1"
startargs=dict(action="search.start",argument="",integer=0,opened_replay_seek=None,option_value="",
               pass_window=None,pickup_reference=0,predicate=[2,1],rate=0,replay_choice=None,
               replay_event=None,replay_followup=0)
start=dict(capability="search.start",args=startargs)
def launch(t):return [dict(capability=cap_distance,args={"at_ms":t}),start]
def configure(t,basic=True):return [dict(capability=cap_configure,args={"at_ms":t,"basic":basic})]
bare="Brute force distance to the finish at eight seconds."
explicit="Run Basic brute force for distance to the finish at 8000 ms."
no_start="Brute force distance to the finish at 8 s, don't start yet."
no_compound="Prepare basic bruteforce for distance to the finish at eight seconds."
planned="Set the objective to distance to finish at 8 seconds."
tests=[]
def q(text,want,older="same",mode="speech",**extra):
 i=len(tests)
 req=dict(interface=1,id=f"p48-distance-{i}",context_revision=48100+i,context={},mode=mode,final=True,transcript=text)
 if mode=="speech":req.update(native_final=True,confidence=-1,stable=False)
 req.update(extra)
 tests.append((req,want,want if older=="same" else older))
def modes(text,want,older="same"):
 for m in ("typed","speech"):q(text,want,older,m)
for t,ms in [
 (bare,8000),("Bruteforce distance to finish at 8 seconds",8000),("Brute force distance to finish at 8.",8000),
 ("Basic brute force distance to finish at 8050 milliseconds.",8050),
 ("Bruteforce distance left to the finish as measured at 6.05 s.",6050),
 ("Brute-force the smallest remaining distance to finish at half a second.",500),
 ("Brute force minimum distance left to finish at eight seconds.",8000),
 ("Brute force the distance to the finish measured at 8120 milliseconds.",8120),
 ("Please brute force distance to the finish at eight seconds.",8000),
 (explicit,8000),("Launch a Basic brute-force search to minimize distance remaining to the finish at 8120 ms.",8120),
 ("Start a finish-distance search using Basic brute force at eight seconds.",8000),
 ]:modes(t,launch(ms))
for t,ms,basic in [
 (no_start,8000,True),("Brute force distance to finish at 8 seconds without starting.",8000,True),
 ("Brute force distance to finish at 8 seconds, do not launch the search.",8000,True),
 ("Brute force distance to finish at 8 seconds, keep the search stopped.",8000,True),
 (no_compound,8000,True),("Prepare distance left to finish at 8050 milliseconds.",8050,False),
 (planned,8000,False),("Set the search to brute force to minimize distance remaining to the finish at eight seconds.",8000,True),
 ("Set up distance to finish at half a second, don't start yet.",500,False),
 ("Configure basic brute force for distance to finish at eight seconds, without starting it.",8000,True),
 ("Use brute force and aim for the smallest distance left to the finish at 8 s.",8000,True),
 ]:modes(t,configure(ms,basic),"no-search")
for t in [
 "Brute force distance to finish at 8.001 seconds.","Brute force distance to finish at 0 s.",
 "Brute force distance to finish at 36000.010 seconds.",
 ]:modes(t,"invalid")
for t in [
 "Do not brute force distance to finish at eight seconds.",
 "What if we brute force distance to finish at eight seconds?",
 "Brute force distance to finish at eight seconds?",
 "Brute force distance to finish at eight seconds?!",
 "Basic brute force the distance to finish at 8 s?.",
 "Start basic brute force for distance to the finish at eight seconds!?",
 "Brute force distance to finish at 8 seconds on the GPU.",
 "Brute force distance to finish at 8 seconds, then stop.",
 "Brute force distance traveled at 8 seconds.",
 "He said to brute force distance to finish at 8 seconds.",
 "Brute force distance to checkpoint 1 at 8 seconds.",
 "Brute force distance to the finish at about 8 seconds.",
 "Allow brute force distance to finish at 8 seconds someday.",
 "Prepare distance to finish at 8 seconds?",
 ]:modes(t,"no-search")
def beam(a,b,want,older="same",rank=-1.5,**kwargs):
 q(a,want,older,alternatives=[dict(text=a,logprob=-1),dict(text=b,logprob=rank)],**kwargs)
beam(explicit,bare,launch(8000))
beam(bare,explicit,launch(8000))
beam(bare,"Bruteforce distance to finish at 8000 ms.",launch(8000))
beam(bare,"Bruteforce distance to finish at 8010 ms.","disagree")
beam(bare,no_start,"disagree")
beam(bare,no_compound,"disagree")
beam(bare,planned,"disagree")
beam(no_start,bare,"disagree","no-search")
beam(no_compound,bare,"disagree","no-search")
beam(explicit,bare[:-1]+"?!","disagree")
beam(bare,explicit[:-1]+"?","disagree")
beam(bare,"He said to brute force distance to finish at 8 seconds.","disagree")
beam(bare,"Do not brute force distance to finish at 8 seconds.","disagree")
beam(bare,no_start,launch(8000),rank=-6)
beam(bare,explicit,launch(8000),rank=-6)
beam(no_start,bare,configure(8000),"no-search",rank=-6)
beam(bare,no_start,"disagree",preview_staged=True)
q(bare,"proposal",native_final=False,confidence=.5)
q(bare,launch(8000),native_final=False,confidence=.95)
q(bare,"no-search",final=False)
q(bare,"blocked",preview_staged=True)
q(bare,"no-search",mode="readings",alternatives=[dict(text=bare,logprob=-1)])
q(bare,"disagree",alternatives=[dict(text=bare,logprob=None)])
q(bare,"disagree",alternatives=[dict(text=bare,logprob=-1),dict(text="",logprob=-1.1)])
q(bare,launch(8000),alternatives=[dict(text=bare,logprob=-1)]+[
   dict(text=t,logprob=-1.1-i/12) for i,t in enumerate([
     "Bruteforce distance to finish at 8000 ms.",
     "Brute force minimum distance left to finish at eight seconds.",
     "Basic brute force distance to finish at 8 s.",
     "Start a finish-distance search using Basic brute force at eight seconds.",
     "Launch a Basic brute-force search to minimize distance remaining to the finish at eight seconds.",
     "Run basic brute force distance to finish at 8000 milliseconds.",
     "Brute force the distance to the finish measured at 8 s.",
     "Brute-force the smallest remaining distance to finish at 8 seconds.",
     "Bruteforce distance left to the finish as measured at 8 s.",
     "Brute force distance to finish at 8.",
     "Start basic brute force for distance to the finish at 8 seconds.",
   ])])
qs=[x[0]for x in tests]
def ask(path,cap):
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
 if want=="unsupported":return kind=="none" and not steps and r.get("reason")=="This ForeverTAS cannot do that yet."
 if want=="no-search":
  denied={cap_configure,cap_distance,"setup.gpu_basic_v1","setup.basic_start_v1","search.start","search.stop",
          "search.set_strategy","search.set_backend","search.set_target","search.evaluate_base",
          "search.apply_checkpoint_plan"}
  return not any(x["capability"]in denied for x in steps) and not any(
     x["capability"]in denied for o in r.get("options",[])for x in o.get("steps",[])) and not r.get("prefix") and hint not in {"agree","navigate"}
 return hint==want and not steps and (not q.get("preview_staged") or r.get("restore_preview") is True)
rows=[]
for host,a,b,i in [("new",ask(ref,new),ask(w,new),1),("rc4",ask(ref,old),ask(w,old),2),
                   ("0.5.1",ask(ref,oldest),ask(w,oldest),2)]:
 for case,stock,candidate in zip(tests,a,b):
  req=case[0]; want=case[i]
  if host=="0.5.1" and isinstance(want,list):
   assert want[0]["capability"]==cap_distance,want
   want="unsupported"
  ok=exact(req,want,candidate)
  if not ok:print("FAIL",host,req["id"],repr(req["transcript"]),repr(want),candidate.get("kind"),candidate.get("status_hint"),
                  candidate.get("steps"),candidate.get("reason"))
  rows.append(dict(host=host,request=req,expected=want,stock=stock,actual=candidate,exact=ok,stock_exact=exact(req,want,stock)))
Path(out).write_text("".join(json.dumps(r,ensure_ascii=False)+"\n" for r in rows))
n=sum(x["exact"]for x in rows)
for host in ("new","rc4","0.5.1"):
 r=[x for x in rows if x["host"]==host]
 print(f"{host}: {sum(x['exact']for x in r)}/{len(r)} exact; initial private .48 {sum(x['stock_exact']for x in r)}/{len(r)}")
sys.exit(n!=len(rows))
