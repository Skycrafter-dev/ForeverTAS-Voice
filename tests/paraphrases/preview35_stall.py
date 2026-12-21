#!/usr/bin/env python3
"""A complete timed stall rule configures the search, not an immediate start."""
import json
import subprocess
import sys
from pathlib import Path

wasm,caps,dest=sys.argv[1:4]
def make_intent(action,n):
    return dict(action=action,argument="",integer=n,opened_replay_seek=None,option_value="",pass_window=None,
                pickup_reference=0,predicate=[2,1],rate=0,replay_choice=None,replay_event=None,replay_followup=0)
def stall(n): return make_intent("search.restart_on_stall",n)
def periodic(n): return make_intent("search.restart_every",n)
def count(n): return make_intent("search.restart_after_attempts",n)
a="Restart the search after 2 minutes without improvement."
b="Restart the search after 3 minutes without improvement."
c="Restart the search every 2 minutes."
d="Give it 120 seconds without a gain, then start over."
e="Give the search two and a half minutes without a new best, then restart."
f="If the search hasn't improved in two minutes, restart it."
g="Set the stall restart to 120 seconds."
h="Restart the search after 120 attempts."
direct=[
    (a,stall(120)),(b,stall(180)),(c,periodic(120)),(d,stall(120)),(e,stall(150)),(f,stall(120)),(g,stall(120)),(h,count(120)),
    ("Give the search 120 seconds without a gain, then start over.",stall(120)),
    ("Let the search run for 90 seconds without making progress, then restart.",stall(90)),
    ("Let it go half a minute without improvement, then start over.",stall(30)),
    ("Give it twenty minutes with no improvement then restart.",stall(1200)),
    ("If the search goes 120 seconds without progress then restart the search.",stall(120)),
    ("Let the search run for 1.5 hours without an improvement then start a new search cycle.",stall(5400)),
    ("Give the search ten seconds without a gain and then restart it.",stall(10)),
    ("Give it five hours with no progress then restart.",stall(18000)),
    ("Give it 99 hours without an improvement, then start over.",stall(356400)),
    ("Give it 9 seconds without a gain, then start over.",None),
    ("Give it 10.5 seconds without a gain, then start over.",None),
    ("Give it 100 hours without a gain, then start over.",None),
    ("Give it 120 seconds, then start over.",None),
    ("Give it 120 attempts without a gain, then start over.",None),
    ("Don't give it 120 seconds without a gain, then start over.",None),
    ("Give it 120 seconds without a gain and then stop the search.",None),
    ("Give it 120 seconds without a gain, restart it, then report back.",None),
    ("Give the replay 2 minutes without a gain then start over.",None),
    ("What if we give it 2 minutes without a gain and then restart?",None),
    ("Would it restart after 2 minutes without improvement?",None),
    ("Give it 120 seconds without a gain, then start over on Discord.",None),
    ("Restart the search after 2 minutes.",None),
    ("Restart every search attempt on CPU after 2 minutes.",None),
]
qs=[]
def make(text,mode="speech",label=None):
    q=dict(interface=1,id=label or f"p35-stall-{len(qs)}-{mode}",context_revision=35000+len(qs),
           transcript=text,mode=mode,final=True,context={})
    if mode=="speech": q.update(native_final=True,confidence=-1,stable=True)
    return q
for t,w in direct:
    for mode in ("typed","speech"): qs.append((make(t,mode),w))
def alt(label,x,y,w,rank=-2,staged=False):
    q=make(x,label="p35-stall-"+label)
    q.update(alternatives=[dict(text=x,logprob=-1),dict(text=y,logprob=rank)],preview_staged=staged)
    q["bindings"]=[dict(intent=z,bound=None)for z in (stall(120),stall(180),stall(150),periodic(120),count(120))]
    qs.append((q,w))
alt("different-time",a,b,"disagree")
alt("different-policy",a,c,"disagree")
alt("different-dimensional-unit",a,h,"disagree")
alt("same-time-words",d,a,stall(120))
alt("same-time-other-clause",d,f,stall(120))
alt("same-time-setting",g,d,stall(120))
alt("ambiguous-time-omission",a,"Give it 120 seconds, then start over.","disagree")
alt("no-now-start",d,"Start the search now.","disagree")
alt("question-is-not-setting",d,"What happens if I give it 120 seconds without a gain?","disagree")
alt("different-rule-staged",d,c,"disagree",staged=True)
alt("weak-other-rule",d,c,stall(120),rank=-6)
bad=make(a,label="p35-stall-invalid-score")
bad["alternatives"]=[dict(text=a,logprob=-1),dict(text=b,logprob=None)]
bad["bindings"]=[dict(intent=x,bound=None)for x in (stall(120),stall(180))]
qs.append((bad,"disagree"))
stress=make(d,label="p35-stall-twelve-compatible")
stress["alternatives"]=[dict(text=[a,d,f][i%3],logprob=-1-i/12) for i in range(12)]
stress["bindings"]=[dict(intent=stall(120),bound=None)]
qs.append((stress,stall(120)))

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
    else:
        exact=k not in ("program","bind","apply") and not steps and not r.get("prefix")
    report.append(dict(request=q,expect=want,got=r,exact=exact))
    if not exact:
        print("MISMATCH",q["id"],q["transcript"],json.dumps(r,ensure_ascii=False))
Path(dest).write_text("".join(json.dumps(r,ensure_ascii=False)+"\n" for r in report))
n=sum(r["exact"] for r in report)
print(f"{n}/{len(report)} exact restart-rule assertions")
sys.exit(n!=len(report))
