#!/usr/bin/env python3
"""A pass group is held to its channel, access, polarity and ordinal domain."""
import json
import subprocess
import sys
from pathlib import Path

wasm,caps,dest=sys.argv[1:4]
def intent(channel,access,on=False,scope=0):
    return dict(action="passes.enable" if on else "passes.disable",argument=channel,integer=scope,
                opened_replay_seek=None,option_value="",pass_window=None,pickup_reference=0,
                predicate=[{"steering":0,"acceleration":1,"brake":2,"gas":3}[channel],int(access=="write")],
                rate=0,replay_choice=None,replay_event=None,replay_followup=0)

writer=intent("brake","write")
reader=intent("brake","read")
steer=intent("steering","write")
gas=intent("gas","write",True)
accel=intent("acceleration","write",True)
choose_first=intent("brake","write",scope=1)
matching=intent("brake","write",scope=2)
setup=intent("brake","write",scope=3)
brake="Disable all passes that modify brake inputs."
brakeNatural="I want everything writing on my brake input to be off."
brakeAlternate="All the brake-writing passes should be off."
brakeReaders="Disable all passes that read brake inputs."
steerWriters="Disable all passes that modify steering inputs."
gasWriters="Anything that edits the gas input, turn it on."
accelWriters="Enable all passes that modify acceleration inputs."
exceptMatching="Disable brake writing passes except the first matching one."
exceptSetup="Disable all passes that modify brake inputs except the first in the setup list."
exceptFirst="Disable all passes that modify brake inputs except the first."
more=[
    (brake,writer), (brakeNatural,writer),(brakeAlternate,writer),
    ("I need every pass that writes to the brake input turned off.",writer),
    ("Everything that modifies steering input, turn it off.",steer),
    ("All modifier passes that write steering inputs must be disabled.",steer),
    ("Anything that reads the brake input, switch it off.",reader),
    ("All passes that read the brake input should be enabled.",intent("brake","read",True)),
    ("All of my passes reading the steering input should be on.",intent("steering","read",True)),
    ("All of the passes editing the acceleration input, turn them on.",accel),
    ("I want every modifier pass editing gas input enabled.",gas),
    ("All the steering-reading passes should be enabled.",intent("steering","read",True)),
    (gasWriters,gas),(accelWriters,accel),
    (exceptMatching,matching),(exceptSetup,setup),(exceptFirst,choose_first),
    ("Disable brake writing passes except the 1st matching 1.",matching),
    ("Leave acceleration alone; switch off the brake-changing passes.",None),
    ("Disable brake writing passes except the first enabled one.",None),
    ("Disable brake writing passes except the first tomorrow.",None),
    ("Anything that edits the gas input should be off only for the next run.",None),
    ("Try to see what would happen if all passes editing the brake input were disabled.",None),
    ("I want everything writing on my brake input to stay off.",None),
    ("What passes are modifying the brake input?",'read-only'),
    ("Should I disable all passes that modify brake inputs?",None),
    ("Don't disable all passes that modify brake inputs.",None),
    ("All passes that only write brake should be disabled.",None),
]

qs=[]
def request(t,mode="speech",label=None):
    q=dict(interface=1,id=label or f"p33-pass-{len(qs)}-{mode}",context_revision=33000+len(qs),
           transcript=t,mode=mode,final=True,context={})
    if mode=="speech": q.update(native_final=True,confidence=-1,stable=True)
    return q
for t,want in more:
    for mode in ("typed","speech"):
        qs.append((request(t,mode),want))

def alt(label,a,b,bind_a,bind_b,want,*,state="unavailable",rank=-2,staged=False):
    q=request(a,label="p33-pass-"+label)
    q.update(alternatives=[dict(text=a,logprob=-1),dict(text=b,logprob=rank)],preview_staged=staged)
    reads=list({json.dumps(x,sort_keys=True):x for x in (bind_a,bind_b) if x}.values())
    if state is not None:
        q["bindings"]=[dict(intent=x,bound=x if state=="available" or (state=="primary" and x==bind_a) else None)
                       for x in reads]
    qs.append((q,want))

alt("different-channel-unavailable",brake,steerWriters,writer,steer,"disagree")
alt("different-access-unavailable",brake,brakeReaders,writer,reader,"disagree")
alt("different-access-primary-only",brake,brakeReaders,writer,reader,"disagree")
alt("different-polarity",brake,"Enable all passes that modify brake inputs.",writer,intent("brake","write",True),"disagree")
alt("gas-is-not-acceleration",gasWriters,accelWriters,gas,accel,"disagree")
alt("omitted-exception",brake,exceptMatching,writer,matching,"disagree")
alt("matching-vs-setup-anchor",exceptMatching,exceptSetup,matching,setup,"disagree")
alt("unspecified-vs-setup-anchor",exceptFirst,exceptSetup,choose_first,setup,"disagree")
alt("withdrawal",brake,"Don't disable any brake pass.",writer,None,"disagree")
alt("questions-are-not-commands",brake,"Should I disable all passes that modify brake inputs?",writer,None,"disagree")
alt("different-channel-restores-stage",brake,steerWriters,writer,steer,"disagree",staged=True)
alt("different-channel-both-available",brake,steerWriters,writer,steer,"card",state="available")
alt("different-channel-binder-request",brake,steerWriters,writer,steer,"bind",state=None)
alt("agreement-bound",brake,brakeNatural,writer,writer,writer,state="available")
alt("agreement-unavailable",brake,brakeAlternate,writer,writer,writer)
alt("far-wrong-channel",brake,steerWriters,writer,steer,writer,state="available",rank=-6)
alt("matching-vs-spelled-agree",exceptMatching,"Disable all passes that modify brake inputs except the first matching pass.",matching,matching,matching,state="available")
bad=request(brake,label="p33-pass-bad-score")
bad["alternatives"]=[dict(text=brake,logprob=-1),dict(text=steerWriters,logprob=None)]
bad["bindings"]=[dict(intent=writer,bound=None),dict(intent=steer,bound=None)]
qs.append((bad,"disagree"))
stress=request(brake,label="p33-pass-twelve-readings")
stress["alternatives"]=[dict(text=[brake,brakeNatural,brakeAlternate][i%3],logprob=-1-i/12) for i in range(12)]
stress["bindings"]=[dict(intent=writer,bound=writer)]
qs.append((stress,writer))
p=subprocess.run(["node","tools/run-module.js",wasm,caps],input="".join(json.dumps(q)+"\n" for q,_ in qs),
                 check=True,text=True,capture_output=True)
rows=[json.loads(l)for l in p.stdout.splitlines()]
assert rows.pop(0)["ok"] and len(rows)==len(qs)
report=[]
for (q,want),r in zip(qs,rows):
    steps=r.get("steps",[])
    k=r["kind"]
    if isinstance(want,dict):
        exact=k=="program" and steps==[dict(capability=want["action"],args=want)]
    elif want=="disagree":
        exact=k=="refuse" and not steps and r.get("status_hint")=="disagree" and (not q.get("preview_staged") or r.get("restore_preview") is True)
    elif want=="card":
        exact=k=="clarify" and r.get("status_hint")=="choices" and len(r.get("options",[]))==2
    elif want=="bind":
        exact=k=="bind" and len(r.get("intents",[]))==2
    elif want=="read-only":
        exact=k!="program" or all(s["capability"] in ("passes.list","app.explain","app.examples") for s in steps)
    else:
        exact=k not in ("program","bind","apply") and not steps and not r.get("prefix")
    report.append(dict(request=q,expect=want,got=r,exact=exact))
    if not exact:
        print("MISMATCH",q["id"],q["transcript"],json.dumps(r,ensure_ascii=False))
Path(dest).write_text("".join(json.dumps(r,ensure_ascii=False)+"\n" for r in report))
n=sum(r["exact"] for r in report)
print(f"{n}/{len(report)} exact pass scope assertions")
sys.exit(n!=len(report))
