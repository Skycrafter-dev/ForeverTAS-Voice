import json,subprocess,sys
from pathlib import Path
w,c,out=sys.argv[1:4]
p=("Go to checkpoint time, modify inputs from half a second until that pickup. Use Basic brute force for maximum "
   "speed with Y at least 82. Start the search on optimized CPU. Ping me after five thousand attempts or if it gets base plus two kph.")
s="Start the search."
dist="Run Basic brute force distance to the finish at 8 seconds."
window="Modify inputs from 0.5 seconds to 8 seconds, then start the search."
box="Set a box target five metres ahead, then start the search."
def I(action):
 return dict(action=action,argument="",integer=0,opened_replay_seek=None,option_value="",pass_window=None,pickup_reference=0,predicate=[2,1],rate=0,replay_choice=None,replay_event=None,replay_followup=0)
start=I("search.start")
stop=I("search.stop")
B=[dict(intent=x,bound=x) for x in (start,stop)]
qs=[]
def q(label,a,b=None,mode="speech",staged=False):
 d=dict(interface=1,id="p43-"+label,context_revision=43000+len(qs),transcript=a,mode=mode,final=True,context={})
 if mode=="speech": d.update(native_final=True,confidence=-1,stable=True,preview_staged=staged)
 if b is not None:d.update(alternatives=[dict(text=a,logprob=-1),dict(text=b,logprob=-2)],bindings=B)
 qs.append(d)
q("simple-control",s)
q("simple-agree",s,"Run search.")
q("simple-gpu",s,"Start the search on GPU.")
q("simple-delay",s,"Start the search in five seconds.")
q("simple-future-checkpoint",s,"Start the search after the next checkpoint.")
q("simple-strategy",s,"Start the search with tree search.")
q("simple-blank",s,"")
q("simple-stop",s,"Stop the search.")
q("simple-irrelevant",s,"What is the timeline?")
q("simple-primary-qualified","Start the search on GPU.",s)
q("simple-pending",s,"Stop the search.")
qs[-1].update(transcript="yes",context=dict(pending_choice=True),pending=dict(question_id="test",allow_default=True,options=[
 dict(label=s,steps=[dict(capability="search.start",args=start)],numbers=[]),
 dict(label="Stop the search.",steps=[dict(capability="search.stop",args=stop)],numbers=[])]),
 alternatives=[dict(text="yes",logprob=-1),dict(text="no",logprob=-2)])
q("simple-rank-gpu",s,"Start the search on GPU.",mode="readings")
q("simple-rank-agree",s,"Run search.",mode="readings")
q("distance-control",dist)
q("distance-different-at",dist,dist.replace("8","9"))
q("distance-different-target",dist,dist.replace("distance to the finish","distance traveled"))
q("distance-different-scope",dist,dist+" Only use brake inputs.")
q("window-control",window)
q("window-mismatch",window,window.replace("8 seconds","9 seconds"))
q("window-start-omitted",window,window.split(",")[0])
q("box-control",box)
q("box-position",box,box.replace("five metres","six metres"))
q("box-kind",box,box.replace("a box target","a point target"))
q("plan-control",p)
def alt(label,x,y):
 q("plan-"+label,p,p.replace(x,y),staged=True)
alt("direction-previous","checkpoint time","the previous checkpoint time")
alt("direction-last","checkpoint time","the last checkpoint time")
alt("direction-before","checkpoint time","checkpoint time minus a tick")
alt("direction-after","checkpoint time","one tick after the checkpoint time")
alt("direction-rewind","Go to checkpoint time","Rewind to checkpoint time")
alt("direction-finish","checkpoint time","the finish time")
alt("direction-ordinal","checkpoint time","the first checkpoint time")
alt("direction-numeric","checkpoint time","checkpoint two time")
alt("device-reference","optimized CPU","Reference CPU")
alt("device-gpu","optimized CPU","optimized GPU")
alt("device-unsupported","optimized CPU","the slow CPU")
alt("device-extra","optimized CPU.","optimized CPU and the graphics processor.")
alt("device-extra-remote","optimized CPU.","optimized CPU and the network machines.")
alt("strategy-tree","Basic brute force","tree search")
alt("strategy-evolution","Basic brute force","evolutionary search")
alt("strategy-stochastic","Basic brute force","the random search strategy")
alt("target-distance","maximum speed","distance to the finish")
alt("target-horizontal","maximum speed","maximum horizontal speed")
alt("target-min","maximum speed","minimum speed")
alt("target-accel","maximum speed","maximum acceleration")
alt("target-box","maximum speed","a box target")
alt("passes-brake","modify inputs","modify only brake inputs")
alt("passes-steer","modify inputs","modify only the steering inputs")
alt("passes-selected","modify inputs","change inputs for the selected pass")
alt("passes-first","modify inputs","change inputs on the first enabled pass")
alt("passes-all","modify inputs","change inputs on all passes, including disabled ones")
alt("passes-except","modify inputs","modify inputs except acceleration")
alt("pass-window-time","half a second","1.5 seconds")
alt("limit-upper","Y at least 82","Y at most 82")
alt("limit-lower","Y at least 82","Y at least 83")
alt("limit-local","Y at least 82","local Y at least 82")
alt("limit-strict","Y at least 82","Y above 82")
alt("limit-swapped","Y at least 82","X at least 82")
alt("limit-other-condition","Y at least 82","Y at least 82 and X under 90")
alt("gain-int","two kph","three kph")
alt("gain-faster-lexical","gets base plus two kph","is three kph faster than base")
alt("gain-percent","two kph","two percent")
alt("gain-mph","two kph","two miles per hour")
alt("attempts","five thousand","six thousand")
alt("watch-and","or if","and if")
alt("attempt-kind","five thousand attempts","five thousand seconds")
q("plan-garbled-control",p,p.replace("with Y at least 82","with your microphone really garbled"),staged=True)
q("simple-weak-gpu",s,"Start the search on GPU.")
qs[-1]["alternatives"][1]["logprob"]=-7
q("simple-invalid-score",s,"Run search.")
qs[-1]["alternatives"][1]["logprob"]=None
q("simple-rank-weak-gpu",s,"Start the search on GPU.",mode="readings")
qs[-1]["alternatives"][1]["logprob"]=-7
q("simple-direct-typed",s,mode="typed")
q("simple-no-engine",s)
qs[-1].update(native_final=False,confidence=.5,stable=False)
q("window-equivalent",window,window.replace("0.5 seconds","500 milliseconds"))
q("box-equivalent",box,box.replace("five metres","5 metres"))
q("pending-primary-control",s)
base_pending=next(r for r in qs if r["id"]=="p43-simple-pending")
qs[-1].update(transcript="yes",context=base_pending["context"],pending=base_pending["pending"])
q("pending-equivalent",s)
qs[-1].update(transcript="yes",context=base_pending["context"],pending=base_pending["pending"],
              alternatives=[dict(text="yes",logprob=-1),dict(text="first",logprob=-2)])
q("pending-wrong-option",s)
qs[-1].update(transcript="yes",context=base_pending["context"],pending=base_pending["pending"],
              alternatives=[dict(text="yes",logprob=-1),dict(text="second",logprob=-2)])
q("plan-qualified-witness","Please, "+p,p.replace("maximum speed","maximum horizontal speed"),staged=True)
alt("gain-absolute","gets base plus two kph","reaches four hundred kph")
alt("gain-same-faster","gets base plus two kph","is two kph faster than base")
alt("limit-not-supplied","with Y at least 82","with your microphone really garbled")
q("plan-audience-witness","Hey chat, "+p,p.replace("maximum speed","maximum horizontal speed"),staged=True)
q("simple-contradictory-score",s,"Run search.")
qs[-1]["alternatives"][1]["nonfinite"]=True
q("distance-contradictory-score",dist,dist.replace("8","eight"))
qs[-1]["alternatives"][1]["nonfinite"]=True
q("plan-contradictory-score",p,p.replace("five thousand","5000"),staged=True)
qs[-1]["alternatives"][1]["nonfinite"]=True
alt("limit-symbolic-upper","Y at least 82","Y <= 82")
alt("limit-symbolic-strict","Y at least 82","Y > 82")
alt("limit-symbolic-equal","Y at least 82","Y == 82")
alt("limit-symbolic-not-equal","Y at least 82","Y != 82")
q("simple-many-equivalent",s)
qs[-1].update(alternatives=[dict(text=t,logprob=-1-i/12) for i,t in enumerate(
    [s,"Run search.","Begin the search.","Start a search.","Start search.","All set, start looking for improvements"])],
    bindings=B)



def step(cap,args): return dict(capability=cap,args=args)
S=step("search.start",start)
planargs=dict(attempts_limit="5000",checkpoint=dict(kind=0,number=0),improvement_kph=2,
              minimum_world_y=82,modification_start_ms=500)
P=[step("search.apply_plan",planargs)]
W=[step("setup.input_window",dict(from_ms=500,to_ms=8000)),S]
X=[step("setup.box_target",{}),step("setup.box_place",dict(ahead_m=5,left_m=0,up_m=0)),S]
D=[step("setup.distance_to_finish_v1",dict(at_ms=8000)),S]
run=lambda schema: subprocess.run(["node","tools/run-module.js",w,schema],text=True,capture_output=True,check=True,
                                  input="".join(json.dumps(q)+"\n" for q in qs))
def rows(schema):
 res=[json.loads(l)for l in run(schema).stdout.splitlines()]
 assert res.pop(0)["ok"] and len(res)==len(qs)
 return res
oldcap=json.loads(Path(c).read_text())
nativecap=json.loads(Path(c).read_text())
oldcap["capabilities"]=[x for x in oldcap["capabilities"] if x["name"]!="setup.distance_to_finish_v1"]
if not any(x["name"]=="setup.distance_to_finish_v1"for x in nativecap["capabilities"]):
 nativecap["capabilities"].append(dict(name="setup.distance_to_finish_v1",safety="undoable",kind="setup"))
a,b=Path(out).with_suffix(".051.caps.json"),Path(out).with_suffix(".rc52.caps.json")
a.write_text(json.dumps(oldcap));b.write_text(json.dumps(nativecap))
new,compat=rows(str(b)),rows(str(a))
report=[]
for q,x,y in zip(qs,new,compat,strict=True):
 tag=q["id"][4:]
 if tag in {"simple-control","simple-agree","simple-direct-typed","simple-weak-gpu","simple-many-equivalent","pending-primary-control","pending-equivalent"}: want=[S]
 elif tag in {"simple-rank-agree","simple-rank-weak-gpu"}:want="rank"
 elif tag in {"window-control","window-equivalent"}:want=W
 elif tag in {"box-control","box-equivalent"}:want=X
 elif tag=="distance-control":want=D
 elif tag in {"plan-control","plan-garbled-control","plan-gain-same-faster","plan-limit-not-supplied"}:want=P
 elif tag in {"simple-stop","simple-irrelevant","simple-no-engine","window-start-omitted"}:want="no-action"
 else:want="disagree"
 k=x["kind"]; steps=x.get("steps",[])
 if isinstance(want,list):
  exact=k=="program" and steps==want
  if tag in {"pending-primary-control","pending-equivalent"}:
   exact=exact and x.get("status_hint")=="choice" and x.get("choice")==0
  if tag=="distance-control":exact=exact and y["kind"]=="none" and not y.get("steps")
 elif want=="rank":
  exact=k=="none" and x.get("status_hint")=="agree" and x.get("command")=="search.start" and not steps
 elif want=="disagree":
  exact=k=="refuse" and x.get("status_hint")=="disagree" and not steps and bool(x.get("restore_preview"))==bool(q.get("preview_staged"))
 else:exact=k not in {"program","apply","bind"} and not steps and x.get("status_hint")!="agree"
 if tag!="distance-control":exact=exact and x==y
 report.append(dict(request=q,expect=want,got=x,unsupported=y,exact=exact))
 if not exact:
  print("MISMATCH",q["id"],k,x.get("status_hint"),x.get("reason"),steps)
Path(out).write_text("".join(json.dumps(r)+"\n"for r in report))
n=sum(x["exact"]for x in report)
print(f"{n}/{len(report)} exact launch-agreement assertions")
sys.exit(n!=len(report))
