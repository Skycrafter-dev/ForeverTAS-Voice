#!/usr/bin/env python3
"""The five contracts must use an actually advertised host, not request-side flags."""
import copy,json,subprocess,sys
from pathlib import Path
w,new,old,out=sys.argv[1:5]
cap_g="setup.gpu_basic_v1"
cap_b="setup.basic_start_v1"
cap_d="setup.distance_to_finish_configure_v1"
def intent(cap,argument=""):
 return dict(action=cap,argument=argument,integer=0,opened_replay_seek=None,option_value="",
             pass_window=None,pickup_reference=0,predicate=[2,1],rate=0,replay_choice=None,
             replay_event=None,replay_followup=0)
def step(cap,**args):return dict(capability=cap,args=args)
def cmd(cap,arg=""):return dict(capability=cap,args=intent(cap,arg))
def gpu(s):return [step(cap_g,backend=s)]
start=[step(cap_b),cmd("search.start")]
def distance(t,basic=False):return [step(cap_d,at_ms=t,basic=basic)]
def context(available,selected=None,editable=True):
 return dict(local_gpu_setter_v1=dict(available=available,selected=selected,editable=editable))
cuda=context(["cuda"])
hip=context(["hip"])
both=context(["cuda","hip"],"hip")
neither=context([])
ambiguous=context(["cuda","hip"])
tests=[]
def q(text,want,ct=None,mode="speech",**extra):
 i=len(tests)
 req=dict(interface=1,id=f"p46-{i}",context_revision=46000+i,context=ct or {},mode=mode,final=True,transcript=text)
 if mode=="speech":req.update(native_final=True,confidence=-1,stable=False)
 req.update(extra)
 tests.append((req,want))
def modes(text,want,ct=None):
 for m in ("typed","speech"):q(text,want,ct,m)
for t,expected,ct in [
 ("Use GPU brute force.",gpu("cuda"),cuda),
 ("Enable GPU bruteforce.",gpu("hip"),hip),
 ("Use the graphics card for basic brute force.",gpu("hip"),both),
 ("Set up Basic Bruteforce on the graphics card.",gpu("cuda"),cuda),
 ("Set the search strategy to basic brute force, and set the search backend to AMD.",gpu("hip"),both),
 ("Choose CUDA with basic bruteforce.",gpu("cuda"),both),
 ("Select HIP for brute force.",gpu("hip"),both),
 ("Use Nvidia graphics card for Basic brute force.",gpu("cuda"),both),
 ("Use GPU brute force.", "clarify",ambiguous),
 ("Use GPU brute force.", "blocked",neither),
 ("Use GPU brute force.", "blocked",context(["hip"],"hip",False)),
 ("Use CUDA for brute force.", "blocked",hip),
 ("Use the GPU for the search.",[cmd("search.set_backend","cuda")],cuda),
 ("Enable GPU search.",[cmd("search.set_backend","hip")],dict(local_gpu_choices_v1=["hip"])),
 ("Enable the GPU for the search.",[cmd("search.set_backend","hip")],both),
 ("Switch the search to GPU.",[cmd("search.set_backend","cuda")],cuda),
 ("Use NVIDIA search.",[cmd("search.set_backend","cuda")],both),
 ("My searches should run on the GPU.",[cmd("search.set_backend","hip")],both),
 ("Switch the search to GPU.", "blocked",context([],"cuda")),
 ("Enable CUDA search.", "blocked",hip),
 ("My searches should run on the GPU.", "clarify",ambiguous),
 ("Start basic brute force.",start,None),
 ("Run a basic bruteforce search now.",start,None),
 ("Launch my search using basic brute force.",start,None),
 ("Set the strategy to basic brute force, and then start the search.",start,None),
 ("Use basic bruteforce and start it.",start,None),
 ("Brute-force this now.",start,None),
 ("Brute-force this.", "no-launch",None),
 ("Set my target to distance to the finish at 8 seconds.",distance(8000),None),
 ("Optimize for remaining distance to finish at 6.05 s.",distance(6050),None),
 ("Score by the distance left to the finish measured at 6050 milliseconds.",distance(6050),None),
 ("Use brute force and aim for the smallest distance left to the finish at 8 s.",distance(8000,True),None),
 ("Configure basic brute force for the distance to the finish at 6050 ms, without starting.",distance(6050,True),None),
 ("Set up distance to finish at half a second, don't start yet.",distance(500),None),
 ("Set the objective to distance to finish at 6.051 seconds.", "invalid",None),
 ("Set the target to remaining distance to finish at 0 s.", "invalid",None),
 ("Set the target to distance to finish at 36000.01 seconds.", "invalid",None),
 ("Start basic brute force for distance to the finish at 8 seconds.",
  [step("setup.distance_to_finish_v1",at_ms=8000),cmd("search.start")],None),
 ("Start basic brute force on the GPU.", "no-new",cuda),
 ("Use GPU brute force and start it.", "no-new",cuda),
 ("Do not use GPU brute force.", "no-new",cuda),
 ("Do we use GPU brute force?", "no-new",cuda),
 ("My teammate said to use graphics card for basic brute force.", "no-new",cuda),
 ("Start basic brute force tomorrow.", "no-launch",None),
 ("Don't start a basic brute force search.", "no-launch",None),
 ("Use basic brute force.", "no-launch",None),
 ("Set the target to distance to the finish at around 8 seconds.", "no-new",None),
 ("Set distance to finish at 8 seconds, then start the search.", "no-new",None),
 ]:modes(t,expected,ct)
def beam(a,b,want,ct=None,s=-1.4,**extra):
 q(a,want,ct,alternatives=[dict(text=a,logprob=-1),dict(text=b,logprob=s)],**extra)
beam("Use GPU bruteforce.","Use the graphics card for basic brute force.",gpu("cuda"),cuda)
beam("Use GPU bruteforce.","Use HIP with basic brute force.","disagree",cuda)
beam("Use GPU bruteforce.","Enable GPU search.","disagree",cuda)
beam("Use GPU bruteforce.","Start Basic brute force.","disagree",cuda)
beam("Use GPU bruteforce.","Start Basic brute force.",gpu("cuda"),cuda,-5)
beam("Use GPU bruteforce.","Use CUDA with Basic brute force.","disagree",hip)
beam("Enable GPU search.","Use CUDA search.",[cmd("search.set_backend","cuda")],cuda)
beam("Enable GPU search.","Enable HIP search.","disagree",cuda)
beam("Start Basic brute force.","Launch a basic brute force search.",start)
beam("Start Basic brute force.","Cancel the search.","disagree")
beam("Start Basic brute force.","Use Basic brute force.","disagree")
beam("Start Basic brute force.","Use Basic brute force.",start,s=-4.1)
beam("Set the target to distance to finish at eight seconds.",
     "Set the target to distance to finish at 8000 ms.",distance(8000))
beam("Set the target to distance to finish at eight seconds.",
     "Set the target to distance to finish at 8010 ms.","disagree")
beam("Set the target to distance to finish at eight seconds.",
     "Start basic brute force for distance to the finish at 8 seconds.","disagree")
beam("Set the target to distance to finish at eight seconds.",
     "Use brute force and aim for the smallest distance left to the finish at 8 s.","disagree")
q("Start Basic brute force.","proposal",native_final=False,confidence=.5)
q("Start Basic brute force.",start,native_final=False,confidence=.95)
q("Start Basic brute force.","blocked",preview_staged=True)
q("Set the target to distance to finish at 8 s","blocked",preview_staged=True)
q("Use GPU bruteforce.","disagree",cuda,alternatives=[dict(text="Use GPU bruteforce.",logprob=None)])
q("Use GPU bruteforce.","no-new",cuda,final=False)
q("Start Basic brute force.","no-new",mode="readings",alternatives=[dict(text="Start Basic brute force.",logprob=-1)])
opts=[dict(label="Pause",numbers=[],steps=[cmd("viewer.pause")]),
      dict(label="Play",numbers=[],steps=[cmd("viewer.play")])]
for word,other,want,s,can_default in [
 ("first","second","unrelated",-1.1,True),("first","the first one",0,-1.1,True),
 ("first","second",0,-4.1,True),("yes","cancel","unrelated",-1.1,True),
 ("cancel","no","cancelled",-1.1,True),("cancel","second","unrelated",-1.1,True),
 ("yes","yes","unrelated",-1.1,False),("second","option two",1,-1.1,False),
 ("choice 1","option one",0,-1.1,False),("option two","choice one","unrelated",-1.1,False),
 ("option 3","option two","unrelated",-1.1,True),
 ]:
 beam(word,other,want,dict(choice_reply_readings_v1=True),s,
      pending=dict(question_id="test-card",options=opts,allow_default=can_default))
def ask(wasm,cap,qs):
 p=subprocess.run(["node","tools/run-module.js",wasm,cap],input="".join(json.dumps(q)+"\n" for q in qs),
                  text=True,capture_output=True,check=True)
 a=[json.loads(l)for l in p.stdout.splitlines()]
 assert a.pop(0)["ok"] and len(a)==len(qs)
 return a
def exact(q,want,r):
 steps=r.get("steps",[])
 kind=r["kind"]
 hint=r.get("status_hint")
 if isinstance(want,list):return kind=="program" and steps==want
 if isinstance(want,int):return kind=="program" and hint=="choice" and r["choice"]==want and steps==opts[want]["steps"]
 if want=="clarify":return kind=="clarify" and not steps and r.get("question_id")==f"q-{q['id']}"
 if want in {"no-new","no-launch"}:
  denied={cap_g,cap_b,cap_d,"search.start"} if want=="no-new" else {"search.start",cap_b}
  return not any(x["capability"] in denied for x in steps) and not any(
     x["capability"] in denied for o in r.get("options",[])for x in o.get("steps",[]))
 return hint==want and not steps
reqs=[q for q,_ in tests]
answers=ask(w,new,reqs)
dest=Path(out)
rows=[]
for (req,want),r in zip(tests,answers):
 ok=exact(req,want,r)
 rows.append(dict(request=req,expect=want,response=r,exact=ok))
 if not ok: print("FAIL",req["id"],req["transcript"],repr(want),r)
dest.write_text("".join(json.dumps(r,ensure_ascii=False)+"\n" for r in rows))
# Requests cannot turn on a capability by forging context or the private bit.
adv=[copy.deepcopy(q) for q in reqs]
for q in adv:
 q["_fv_advertised_post052"]={f:True for f in (cap_b,cap_d,cap_g,"local_gpu_setter_v1","choice_reply_readings_v1")}
oldAns=ask(w,old,adv)
declared={cap_g,cap_b,cap_d}
assert not any(x["capability"] in declared for r in oldAns for x in r.get("steps",[]))
assert not any(x["capability"] in declared for r in oldAns for o in r.get("options",[])for x in o.get("steps",[]))
n=sum(x["exact"] for x in rows)
print(f"{n}/{len(rows)} exact with new host; no new capability in {len(oldAns)} old-host forged requests")
sys.exit(n!=len(rows))
