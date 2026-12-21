#!/usr/bin/env python3
"""The car's up vector, roof orientation, and compound condition consensus."""
import json
import subprocess
import sys
from pathlib import Path

wasm,caps,dest=sys.argv[1:4]
down="(abs(deg(car.roll)) > 90 and abs(deg(car.pitch)) < 90)"
up="(abs(deg(car.roll)) < 90 and abs(deg(car.pitch)) < 90)"
not_down="(abs(deg(car.roll)) <= 90 or abs(deg(car.pitch)) >= 90)"
not_up="(abs(deg(car.roll)) >= 90 or abs(deg(car.pitch)) >= 90)"
y82="car.position.y >= 82"
y92="car.position.y >= 92"
flat="The car should be upside down."
roof="Only accept attempts when the car has flipped onto its roof."
axis="The car's up direction should point down."
axispos="The car's up axis should point up."
axisnonneg="The car's up axis must not point down."
upright="The car should be upright."
multiple="Require the car to be upside down and Y at least 82."
window="Require the car to be upside down and limit the input changes to half a second through 2 seconds."
def program(*expressions):
    return [dict(capability="setup.condition",args=dict(expr=x))for x in expressions]
downed=program(down)
and_height=program(down,y82)
or_height=program(down+" or "+y82)
windowed=[dict(capability="setup.input_window",args=dict(from_ms=500,to_ms=2000))]+downed

phrases=[
 (roof,downed),(axis,downed),(flat,downed),
 ("Only accept an attempt if the car’s local up vector points below horizontal.",downed),
 ("Only take attempts where the car has rolled onto its roof.",downed),
 ("Only accept attempts if the car has flipped onto its roof and Y is at least 82.",and_height),
 ("Only accept attempts if the car has flipped onto its roof or Y is at least 82.",or_height),
 ("Require the car not to be upside down.",program(not_down)),
 ("Require the car's up vector to point below horizontal.",downed),
 (axispos,program(up)),(axisnonneg,program(not_down)),
 ("The car's local up vector must not point up.",program(not_up)),
 ("The car should stay right side up.",program(not_down)),
 ("The car should be inverted.",downed),
 (multiple,and_height),(window,windowed),
 ("Only accept attempts if the car touches its roof.",None),
 ("Only accept attempts when the car's roof contacts the track.",None),
 ("Only accept attempts when the car has landed on its roof.",None),
 ("Only accept attempts if the car has flipped onto its roof twice.",None),
 ("Do not make the car upside down.",None),
 ("Is the car upside down?",None),
 ("What if the car flips onto its roof?",None),
 ("Require car roof contact or erase all inputs.",None),
 ("The up direction should point down on the map camera.",None),
 ("Require pitch below zero.",program("car.pitch < 0")),
]
qs=[]
def make(text,mode="speech",label=None):
    q=dict(interface=1,id=label or f"p34-pose-{len(qs)}-{mode}",context_revision=34000+len(qs),
           transcript=text,mode=mode,final=True,context={})
    if mode=="speech": q.update(native_final=True,confidence=-1,stable=True)
    return q
for t,w in phrases:
    for mode in ("typed","speech"): qs.append((make(t,mode),w))
def alt(label,a,b,w,rank=-2,staged=False):
    q=make(a,label="p34-pose-"+label)
    q.update(alternatives=[dict(text=a,logprob=-1),dict(text=b,logprob=rank)],preview_staged=staged)
    qs.append((q,w))
alt("opposite-posture",flat,upright,"disagree")
alt("opposite-axis",axis,axispos,"disagree")
alt("strict-vs-inclusive",axispos,upright,"disagree")
alt("different-condition-threshold",multiple,multiple.replace("82","92"),"disagree")
alt("missing-second-condition",multiple,flat,"disagree")
alt("changed-logical-operator",multiple,multiple.replace(" and "," or "),"disagree")
alt("one-moved-condition",multiple,"Require Y at least 82 and the car to be upside down.",and_height)
alt("direction-equivalence",roof,axis,downed)
alt("angle-not-pose",flat,"Require roll below zero.","disagree")
alt("orientation-is-not-collision",roof,"Only accept attempts when the roof contacts the track.","disagree")
alt("question-not-orientation",axis,"Is the car's up direction pointing down?","disagree")
alt("different-backend-action",roof,"Start the search.","disagree")
alt("missing-posture-primary","Set the search end to 2 seconds.",roof,"disagree")
alt("weak-variant",roof,upright,downed,rank=-6)
alt("staged-opposite-posture",roof,upright,"disagree",staged=True)
alt("posture-plus-input",window,window.replace("2 seconds","3 seconds"),"disagree")
bad=make(flat,label="p34-pose-invalid-score")
bad["alternatives"]=[dict(text=flat,logprob=-1),dict(text=upright,logprob=None)]
qs.append((bad,"disagree"))
stress=make(flat,label="p34-pose-twelve-compatible")
stress["alternatives"]=[dict(text=[flat,roof,axis][i%3],logprob=-1-i/12) for i in range(12)]
qs.append((stress,downed))

p=subprocess.run(["node","tools/run-module.js",wasm,caps],input="".join(json.dumps(q)+"\n" for q,_ in qs),
                 check=True,text=True,capture_output=True)
rows=[json.loads(l)for l in p.stdout.splitlines()]
assert rows.pop(0)["ok"] and len(rows)==len(qs)
report=[]
for (q,want),r in zip(qs,rows):
    steps=r.get("steps",[])
    k=r["kind"]
    if isinstance(want,list):
        exact=k=="program" and steps==want
    elif want=="disagree":
        exact=k=="refuse" and not steps and r.get("status_hint")=="disagree" and (not q.get("preview_staged") or r.get("restore_preview") is True)
    else:
        exact=k not in ("program","bind","apply") and not steps and not r.get("prefix")
    report.append(dict(request=q,expect=want,got=r,exact=exact))
    if not exact:
        print("MISMATCH",q["id"],q["transcript"],json.dumps(r,ensure_ascii=False))
Path(dest).write_text("".join(json.dumps(r,ensure_ascii=False)+"\n" for r in report))
n=sum(r["exact"] for r in report)
print(f"{n}/{len(report)} exact posture/condition assertions")
sys.exit(n!=len(report))
