#!/usr/bin/env python3
"""Punctuation and conditional antecedents must not erase the user's scope."""
import json,re,subprocess,sys
from pathlib import Path
w,ref,caps,out=sys.argv[1:5]
front="car.wheels.frontleft.groundcontact"
right="car.wheels.frontright.groundcontact"
back="car.wheels.backleft.groundcontact"
br="car.wheels.backright.groundcontact"
ground=" OR ".join(f"{wheel} = 1"for wheel in (front,right,back,br))
airborne=" AND ".join(f"{wheel} = 0"for wheel in (front,right,back,br))
falldef=airborne+" AND car.velocity.y < 0"
notfall=ground+" OR car.velocity.y >= 0"
def c(expr):return [dict(capability="setup.condition",args=dict(expr=expr))]
def implication(guard,req):return c(f"({guard}) or ({req})")
tests=[]
def q(text,want,mode="speech",**extra):
 i=len(tests)
 req=dict(interface=1,id=f"p48-{i}",context_revision=48000+i,context={},mode=mode,final=True,transcript=text)
 if mode=="speech":req.update(native_final=True,confidence=-1,stable=False)
 req.update(extra)
 tests.append((req,want))
def modes(text,want):
 for m in ("typed","speech"):q(text,want,m)
ambiguous="When the car is airborne, require roll below zero."
scored="If the car is airborne at scoring, require roll below zero."
for t,want in [
 (scored,implication(ground,"car.roll < 0")),
 ("If the car is off the ground at evaluation time, require roll below 0.",implication(ground,"car.roll < 0")),
 ("If airborne at evaluation then require pitch above zero.",implication(ground,"car.pitch > 0")),
 ("When the car is grounded at scoring, require roll below zero.",implication(airborne,"car.roll < 0")),
 ("If the car is on the ground at scoring then require yaw at least zero.",implication(airborne,"car.yaw >= 0")),
 ("Whenever the car is sliding at evaluation, ensure that roll below zero.",implication("car.sliding = 0","car.roll < 0")),
 ("If the car is drifting at scoring, require car y at least eighty-two.",implication("car.sliding = 0","car.position.y >= 82")),
 ("If falling at scoring, require roll below zero.",implication(notfall,"car.roll < 0")),
 (ambiguous,"no-action"),
 ("When the car is airborne, then require pitch higher than 5 degrees.","no-action"),
 ("While the car is airborne, require roll below zero.","no-action"),
 ("While sliding, let inputs change from 0.4 to 1.0 seconds.","no-action"),
 ("If the car is airborne, what is its state?","unchanged-question"),
 ("While airborne at scoring, require roll below zero.","no-action"),
 ("When grounded, require roll below zero.","no-action"),
 ("If sliding then require yaw below zero.","no-action"),
 ("If the car is airborne, start the search.","no-action"),
 ("If airborne at scoring, then delete pass 1.","no-action"),
 ("When airborne at scoring, require roll below zero, and launch the search.","no-action"),
 ("When airborne at scoring, require roll below zero, unless it's sliding.","no-action"),
 ("If the car is airborne at scoring, require roll below zero?!","no-action"),
 ("If the car is airborne at scoring, require roll below zero?","no-action"),
 ("Only accept attempts when the car is airborne.",c(airborne)),
 ("Only accept attempts when the car is falling.",c(falldef)),
 ("Only accept attempts when the car is on the ground.",c(ground)),
 ("Start the search?!","no-action"),
 ("Close the current tab?.","no-action"),
 ("Enable attempt preview?!","no-action"),
 ("Copy the selected history run code?!!","no-action"),
 ]:modes(t,want)
def beam(a,b,want,score=-1.5,**kwargs):
 q(a,want,alternatives=[dict(text=a,logprob=-1),dict(text=b,logprob=score)],**kwargs)
beam("Start the search.","Start the search?!","no-action")
beam("Which pass is enabled?!","Disable pass 1.","no-action")
beam("Disable pass 2.","Disable pass 2?!","no-action")
beam("Disable pass 2?!","Disable pass 2.","no-action")
beam(scored,"When the car is off the ground at evaluation, require roll below 0.",implication(ground,"car.roll < 0"))
beam(scored,"If the car is airborne at scoring, require roll above zero.","no-action")
beam(scored,"If the car is grounded at scoring, require roll below zero.","no-action")
beam(scored,ambiguous,"no-action")
beam(ambiguous,scored,"no-action")
beam(scored,"If the car is airborne at scoring, require roll above zero.",implication(ground,"car.roll < 0"),-6.)
q(scored,"no-action",final=False)
q(scored,"no-action",native_final=False,confidence=.5)
q(scored,implication(ground,"car.roll < 0"),native_final=False,confidence=.95)
def ask(path):
 p=subprocess.run(["node","tools/run-module.js",path,caps],input="".join(json.dumps(q)+"\n" for q,_ in tests),
                  text=True,capture_output=True,check=True)
 a=[json.loads(l)for l in p.stdout.splitlines()]
 assert a.pop(0)["ok"] and len(a)==len(tests)
 return a
a=ask(ref);b=ask(w)
def exact(q,want,r):
 steps=r.get("steps",[])
 kind=r["kind"]
 if isinstance(want,list):return kind=="program" and steps==want
 if want=="unchanged-question":
  return kind=="refuse" and not steps and r.get("status_hint")=="invalid" and r.get("reason")=="That sounds like a question. To change it, say it as a request. Nothing changed."
 if want=="no-action":
  # A bound clarification card is not execution. A plain handler must
  # never produce a writable program or approved bind/agree here.
  return kind not in {"program","apply"} and not steps and r.get("status_hint") not in {"agree","navigate"}
 raise AssertionError(want)
rows=[]
for (req,want),r,r0 in zip(tests,b,a):
 ok=exact(req,want,r)
 if not ok:print("FAIL",req["id"],repr(req["transcript"]),repr(want),r.get("kind"),r.get("steps"),r.get("reason"))
 rows.append(dict(request=req,expected=want,stock=r0,actual=r,exact=ok,stock_exact=exact(req,want,r0)))
Path(out).write_text("".join(json.dumps(row,ensure_ascii=False)+"\n" for row in rows))
n=sum(x["exact"]for x in rows)
print(f"{n}/{len(rows)} exact; stock {sum(x['stock_exact']for x in rows)}/{len(rows)}")
sys.exit(n!=len(rows))
