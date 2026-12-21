#!/usr/bin/env python3
"""Numeric scoring-time logic is a point implication, not a delayed action."""
import json,subprocess,sys
w,c,out=sys.argv[1:]
Y = "(car.position.y < 82) or (car.roll < 0)"
YP = "(car.position.y > 82) or (car.roll < 0)"
S = "(kmh(car.speed) <= 120) or (car.yaw < 0)"
A = "((car.position.y < 82) or (kmh(car.speed) <= 120)) or (car.roll < 0)"
O = "((car.position.y < 82) and (kmh(car.speed) <= 120)) or (car.roll < 0)"
T = "((car.position.y < 82) or (kmh(car.speed) <= 120) or (car.position.x >= 0)) or (car.roll < 0)"
X = "(car.position.x >= -0.5) or (deg(car.pitch) >= 10)"
V = "(car.velocity.y >= -1) or (car.roll < 0)"
E = "(car.roll != 0) or (car.position.y > 82)"
a="If the car's Y position is at least 82 at scoring, require roll below zero."
b="At scoring, if world Y is at least eighty-two metres, require roll below zero."
c2="When speed is above 120 kph at evaluation time, require yaw below zero."
d="At scoring time if Y is at least 82 and speed is over 120 km/h, require roll below zero."
e="When scoring, if Y is at least 82 or speed is over 120 kph then require roll below zero."
tests=[
 (a,Y),(b,Y),(c2,S),(d,A),(e,O),
 ("If X is below minus 0.5 metres at scoring, require pitch at least 10 degrees.",X),
 ("At evaluation time if Y velocity is below minus 1 m/s, require roll below zero.",V),
 ("If roll is exactly 0 at scoring, require Y over 82.",E),
 (a.replace("at least","at most"),YP),
 (d.replace("over 120 km/h","over 120 km/h and X is below zero"),T),
 (a.replace("at least 82","82 or more"),Y),
 (a.replace("at least 82","greater than or equal to 82"),Y),
 ("At scoring, if X is below minus 0.5 metres, require pitch at least 10 degrees.",X),
]
bad=[
 a.rstrip(".")+"?",a.replace("at scoring, ",", "),
 a.replace("If","While"),a.replace("require roll below zero","start the search"),
 a.replace("require roll below zero","show the History panel"),
 a.replace("82 at scoring","82 feet at scoring"),a.replace("82 at scoring","99999999 at scoring"),
 a.replace("at scoring","when the car feels right"),
 a.replace("require roll below zero","require roll below zero (unless it slides)"),
 a.replace("require roll below zero","require roll below zero, then start the search"),
 d.replace("over 120 km/h","over 120 km/h or X is below zero"),
 d.replace("over 120 km/h","over 120 km/h and X is below zero and pitch is above 0"),
 d.replace("Y is at least 82","(Y is at least 82)"),
 d.replace("and speed","or else speed"),
 "If the car is past checkpoint 1 at scoring, require yaw at least ten degrees.",
 "At scoring, if car Y is at least 82 and "+("still uncertain "*25)+"require roll below zero.",
 "If needed, tell me the current search status.",
 "If Y is at least 82, start the search.",
]
rows=[]
def q(text,want,mode="typed",**extra):
    req=dict(interface=1,id=f"p51-{len(rows)}",context_revision=51000+len(rows),mode=mode,final=True,transcript=text)
    if mode=="speech":req.update(native_final=True,confidence=-1,stable=False)
    req.update(extra)
    rows.append((req,want))
def alt(*ss,scores=None):
    if scores is None:scores=[-1-i*.5 for i in range(len(ss))]
    return [dict(text=t,logprob=n)for t,n in zip(ss,scores)]
for m in ("typed","speech"):
    for text,v in tests:q(text,v,m)
    for text in bad:q(text,None,m)
q(a,Y,"speech",alternatives=alt(a,b))
q(a,Y,"speech",alternatives=alt(a,a.replace("82","92"),scores=[-1,-5]))
q(d,A,"speech",alternatives=alt(d,d.replace("At scoring time if","If").replace("km/h,","km/h at scoring,")))
for t in (a.replace("82","92"),a.replace("at least","above"),a.replace("at scoring","while driving"),
          a.replace("roll","pitch"),a.replace("require roll below zero","start Basic brute force"),
          a.rstrip(".")+"?",d):
    q(a,"disagree","speech",alternatives=alt(a,t))
q(a,"disagree","speech",alternatives=[dict(text=a,logprob=-1),dict(text=b,nonfinite=True)])
q(a,"disagree","speech",preview_staged=True,alternatives=alt(a,b.replace("eighty-two","ninety-two")))
q(a,None,"typed",final=False)
q(a,None,"readings")
r=subprocess.run(["node","tools/run-module.js",w,c],input="".join(json.dumps(q)+"\n"for q,_ in rows),
                 check=True,text=True,capture_output=True)
got=list(map(json.loads,r.stdout.splitlines()))
assert got.pop(0).get("ok") and len(got)==len(rows)
wrong=[]
with open(out,"w") as f:
 for (q,want),a1 in zip(rows,got):
    assert q["id"]==a1["id"]
    if want=="disagree":
        exact=a1.get("status_hint")=="disagree" and not a1.get("steps") and               (not q.get("preview_staged") or a1.get("restore_preview") is True)
    elif want is None:
        exact=a1["kind"]!="program" and not a1.get("steps")
    else:
        exact=a1["kind"]=="program" and a1.get("steps")==[dict(capability="setup.condition",args=dict(expr=want))]
    f.write(json.dumps(dict(request=q,expect=want,actual=a1,exact=exact))+"\n")
    if not exact:wrong.append((q["id"],q["transcript"],want,a1["kind"],a1.get("steps") or a1.get("reason")))
for x in wrong:print("MISMATCH",x)
assert not wrong,(len(wrong),len(rows))
print(len(rows),"exact scoring-time program and refusal assertions")
