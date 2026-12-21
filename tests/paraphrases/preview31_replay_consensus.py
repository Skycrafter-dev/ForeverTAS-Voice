#!/usr/bin/env python3
"""A complete replay effect must agree across plausible heard readings."""
import json
import subprocess
import sys
from pathlib import Path

wasm,caps,dest=sys.argv[1:4]
seek="viewer.seek"
window="passes.set_window"
def marker(kind, number=0, offset=0, play=0):
    return {"replay_event":{"kind":kind,"number":number,"offset_ms":offset},"replay_followup":play}
plain2="Go to checkpoint 2."
plain3="Go to checkpoint 3."
play2="Go to checkpoint 2, then play from there."
play3="Go to checkpoint 3, then play from there."
wp="Set the pass window from 0.5 seconds to the next checkpoint."
wp2="Set the pass window from 1 second to the next checkpoint."
wargs={"pass_window":{"start_ms":500,"end_event":{"kind":2,"number":0,"offset_ms":0}}}
cases=[
    (play2,seek,marker(6,2,play=1)),
    ("Play from checkpoint 2.",seek,marker(6,2,play=1)),
    ("Play the replay from the first checkpoint.",seek,marker(4,play=1)),
    ("Resume playback from two tenths of a second before the finish.",seek,marker(7,offset=-200,play=1)),
    ("Go to two tenths of a second after the first checkpoint.",seek,marker(4,offset=200)),
    ("Go to two tenths of a second after the first checkpoint, then play from there.",seek,marker(4,offset=200,play=1)),
    ("Seek to three hundredths of one second after checkpoint 2.",seek,marker(6,2,30)),
    ("Play from one quarter of a second after the next checkpoint.",seek,marker(2,offset=250,play=1)),
    ("Play from two tenths of a second after CP1’s first pickup.",None,{}),
    ("Play from two tenths of a second after the first checkpoint, then start the search.",None,{}),
    ("Can I play from the next checkpoint?",None,{}),
    ("Where is the next checkpoint? Put me there, then play from there.",seek,marker(2,play=1)),
    ("Play from the next checkpoint unless I'm already moving.",None,{}),
    ("Go to the next checkpoint, then don’t play from there.",None,{}),
    (wp,window,wargs),
]
probes=[]
for i,(t,w,a) in enumerate(cases):
    for mode in ("typed","speech"):
        q=dict(id=f"p31-replay-{i}-{mode}",context_revision=31000+len(probes),interface=1,
               transcript=t,mode=mode,final=True,context={})
        if mode=="speech":q.update(native_final=True,confidence=-1,stable=True)
        probes.append((q,w,a))
def alt(label,primary,second,want,args=None,staged=False,rank=-2):
    q=dict(id=f"p31-{label}",context_revision=31000+len(probes),interface=1,transcript=primary,
           mode="speech",final=True,context={},native_final=True,confidence=-1,stable=True,
           preview_staged=staged,alternatives=[dict(text=primary,logprob=-1),dict(text=second,logprob=rank)])
    probes.append((q,want,args or {}))
alt("ordered-agree",play2,"Play from checkpoint 2.",seek,marker(6,2,play=1))
alt("ordered-mark-conflict",play2,play3,"disagree",staged=True)
alt("ordered-effect-conflict",play2,plain2,"disagree")
alt("ordered-partial-heard",plain2,play2,"disagree")
alt("ordered-low-rank",play2,play3,seek,marker(6,2,play=1),rank=-7)
alt("both-offset-agree","Play from two tenths of a second after checkpoint 2.",
    "Go to 200 milliseconds after checkpoint 2, then play from there.",seek,marker(6,2,200,1))
alt("offset-conflict","Play from two tenths of a second after checkpoint 2.",
    "Go to 300 milliseconds after checkpoint 2, then play from there.","disagree")
alt("window-agree",wp,"Set the pass window from half a second until the next checkpoint.",window,wargs)
alt("window-amount-conflict",wp,wp2,"disagree",staged=True)
alt("window-end-conflict",wp,wp.replace("next checkpoint","previous checkpoint"),"disagree")
alt("window-vs-seek",wp,plain2,"disagree")
stress=dict(probes[30][0], id="p31-stress12", context_revision=31050)
stress["alternatives"]=[dict(text=play2 if i%2==0 else "Play from checkpoint 2.",logprob=-1-i/12) for i in range(12)]
probes.append((stress,seek,marker(6,2,play=1)))
bad_score=dict(probes[30][0],id="p31-bad-rank",context_revision=31051)
bad_score["alternatives"]=[dict(text=play2,logprob=-1),dict(text=play3,logprob=None)]
probes.append((bad_score,"disagree",{}))
alt("plain-navigation-bind",plain2,plain3,"bind")

def match(got,want):
    return isinstance(got,dict) and all(k in got and (match(got[k],v) if isinstance(v,dict) else got[k]==v)
                for k,v in want.items())
def run(reqs):
    raw=subprocess.run(["node","tools/run-module.js",wasm,caps],check=True,text=True,capture_output=True,
             input="".join(json.dumps(q)+"\n" for q in reqs))
    out=[json.loads(line) for line in raw.stdout.splitlines()]
    assert out.pop(0).get("ok") and len(out)==len(reqs)
    return out
report=[]
def checked(q,want,args,got):
    steps=got.get("steps",[])
    if want is None:
        exact=not steps and got["kind"] not in ("program","bind","apply") and not got.get("prefix")
    elif want=="bind":
        exact=got["kind"]=="bind" and not steps and len(got.get("intents",[]))==2
    elif want=="disagree":
        exact=not steps and got.get("status_hint")=="disagree" and (not q.get("preview_staged") or got.get("restore_preview") is True)
    else:
        exact=len(steps)==1 and steps[0]["capability"]==want and match(steps[0]["args"],args)
    return dict(request=q,capability=want,args=args,exact=exact,got=got)
for (q,want,args),got in zip(probes,run([q for q,_,_ in probes])):
    report.append(checked(q,want,args,got))
last=report[-1]
# The ordinary app can bind a pure seek, unlike seek + playback.
binding=dict(last["request"],id="p31-plain-bound",bindings=[
    dict(intent=x,bound=x) for x in last["got"].get("intents",[])])
report.append(checked(binding,seek,marker(6,2),run([binding])[0]))
Path(dest).write_text("".join(json.dumps(row)+"\n" for row in report))
failures=[row for row in report if not row["exact"]]
for row in failures:
    print("MISMATCH",row["request"]["id"],row["request"]["transcript"],row["got"].get("steps",row["got"].get("reason",row["got"]["kind"])))
print(f"{len(report)-len(failures)}/{len(report)} exact replay and hearing assertions")
sys.exit(bool(failures))
