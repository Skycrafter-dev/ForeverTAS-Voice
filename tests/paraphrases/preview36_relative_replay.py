#!/usr/bin/env python3
"""A complete playhead-relative request is not an absolute clock number."""
import json
import subprocess
import sys
from pathlib import Path

wasm,caps,dest=sys.argv[1:4]
def intent(action,arg="",n=0):
    return dict(action=action,argument=arg,integer=n,opened_replay_seek=None,option_value="",pass_window=None,
                pickup_reference=0,predicate=[2,1],rate=0,replay_choice=None,replay_event=None,replay_followup=0)
def rewind(n): return intent("viewer.rewind",n=n)
def seek(s): return intent("viewer.seek",s)
a="I want to have it half a second earlier than now."
b="Put me half a second earlier than now."
c="Move the playhead half a second later than right now."
d="The playhead should be two seconds later than the current time."
e="I want the playback half a second earlier than its current time."
f="I need the replay to be half a second later than now."
g="Go to +500ms."
raw="Rewind 0.5 seconds."
raw2="Rewind 0.6 seconds."
direct=[
    (a,rewind(500)),(b,rewind(500)),(c,seek("+500ms")),(d,seek("+2000ms")),(e,rewind(500)),
    (f,seek("+500ms")),(g,seek("+500ms")),(raw,rewind(500)),
    ("Put me 500 milliseconds earlier than now.",rewind(500)),
    ("The replay time should be one and a half seconds earlier than the current playhead.",rewind(1500)),
    ("I want the current replay half a minute earlier than now.",rewind(30000)),
    ("Move my race clock two seconds later than where it is.",seek("+2000ms")),
    ("Move the replay 10 milliseconds earlier than now.",rewind(10)),
    ("Put the replay 10 milliseconds later than now.",seek("+10ms")),
    ("Put the replay 505 milliseconds later than now.",None),
    ("I want the replay to be half a millisecond earlier than now.",None),
    ("Put the replay 0 seconds later than now.",None),
    ("I want the replay 15 seconds later than now.",seek("+15000ms")),
    ("Put the replay 11 minutes earlier than now.",None),
    ("I want to have it half a second earlier than the finish.",None),
    ("Put the replay 2 seconds later than the first checkpoint and start the search.",None),
    ("Put the replay 500 milliseconds earlier than now and turn off the search.",None),
    ("Would the replay be half a second earlier than now?",None),
    ("Don't move the playhead 2 seconds earlier than now.",None),
    ("Put me half a second earlier than now on the other tab.",None),
    ("The search end should be 500 milliseconds earlier than now.",None),
    ("How much earlier is the playhead now?",None),
    ("Go back in time.",intent("viewer.back")),
    ("Go to 0.5 seconds.",seek("0.5")),
]
qs=[]
def make(text,mode="speech",label=None):
    q=dict(interface=1,id=label or f"p36-relative-{len(qs)}-{mode}",context_revision=36000+len(qs),
           transcript=text,mode=mode,final=True,context={})
    if mode=="speech": q.update(native_final=True,confidence=-1,stable=True)
    return q
for t,w in direct:
    for mode in ("typed","speech"): qs.append((make(t,mode),w))
def alt(label,x,y,w,rank=-2,staged=False):
    q=make(x,label="p36-relative-"+label)
    q.update(alternatives=[dict(text=x,logprob=-1),dict(text=y,logprob=rank)],preview_staged=staged)
    q["bindings"]=[dict(intent=z,bound=None)for z in (rewind(500),rewind(600),seek("+500ms"),seek("0.5"),seek("-0.5"),seek("checkpoint 1"))]
    qs.append((q,w))
alt("different-elapsed-time",raw,raw2,"disagree")
alt("different-spoken-elapsed-time",a,"Put me 600 milliseconds earlier than now.","disagree")
alt("different-direction",a,c,"disagree")
alt("relative-is-not-absolute",c,"Go to 0.5 seconds.","disagree")
alt("rewind-is-not-paused-seek",raw,"Go to -0.5 seconds.","disagree")
alt("not-jump-back",raw,"Go back in time.","disagree")
alt("rewind-equivalence",a,raw,rewind(500))
alt("rewind-equivalence-in-ms",b,"Put me 500 milliseconds earlier than now.",rewind(500))
alt("forward-equivalence",c,g,seek("+500ms"))
alt("direction-question",b,"Would the replay be half a second earlier than now?","disagree")
alt("different-event-anchor",a,"Go to checkpoint 1.","disagree")
alt("weak-other-direction",a,c,rewind(500),rank=-6)
alt("restore-staged-different-value",a,raw2,"disagree",staged=True)
bad=make(a,label="p36-relative-invalid-score")
bad["alternatives"]=[dict(text=a,logprob=-1),dict(text=raw2,logprob=None)]
bad["bindings"]=[dict(intent=x,bound=None)for x in (rewind(500),rewind(600))]
qs.append((bad,"disagree"))
stress=make(a,label="p36-relative-twelve-compatible")
stress["alternatives"]=[dict(text=[a,b,raw][i%3],logprob=-1-i/12) for i in range(12)]
stress["bindings"]=[dict(intent=rewind(500),bound=None)]
qs.append((stress,rewind(500)))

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
print(f"{n}/{len(report)} exact replay-relative assertions")
sys.exit(n!=len(report))
