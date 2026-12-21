#!/usr/bin/env python3
"""Read the actual first-pickup timing gap without changing either replay."""
import json
import subprocess
import sys
from pathlib import Path

wasm,caps,dest=sys.argv[1:4]
def intent(ref=1):
    return dict(action="history.compare_first_pickup",argument="",integer=0,opened_replay_seek=None,option_value="",
                pass_window=None,pickup_reference=ref,predicate=[2,1],rate=0,replay_choice=None,
                replay_event=None,replay_followup=0)

a="Compare the selected history run with the comparison car at the first checkpoint."
b="What was the time gap between the selected History result and the comparison car at the first checkpoint?"
c="At CP1, compare this History result with the comparison car."
d="Compare the selected history run with the comparison car at the second checkpoint."
e="Compare the selected History result with the base car at the first checkpoint."
f="At the first pickup, how far ahead was the selected History result versus the comparison car?"
g="Which was ahead at the first checkpoint, the selected History result or the Comparison car?"
h="Compare the selected history run at the first checkpoint."
direct=[
    (a,intent()),(b,intent()),(c,intent()),(d,None),(e,None),(f,intent()),(g,intent()),(h,intent(0)),
    ("At the first split, compare the highlighted History run with the loaded comparison car.",intent()),
    ("How much time was there between the comparison car and the selected History result at its first split?",intent()),
    ("Which one was faster at the first pickup, the comparison car or the selected History result?",intent()),
    ("How many seconds ahead was the selected History result compared with the comparison car at their first checkpoint?",intent()),
    ("Tell me the gap between the selected History run and comparison car at the first pickup.",intent()),
    ("Show me the timing gap between the comparison car and this History preview at the first split.",intent()),
    ("At the first checkpoint, compare this History result with the comparison car.",intent()),
    ("At the first checkpoint, compare the selected History result and the current best.",None),
    ("Compare the selected History run with the comparison car at checkpoint number one.",None),
    ("At the first checkpoint, what pit did the comparison car land on?",None),
    ("What was the time gap between the comparison car and our latest History result at the first checkpoint?",None),
    ("What was the gap between the selected History result and the comparison car at the finish?",None),
    ("What was the time gap between the selected History result and the comparison car at the first checkpoint of A12?",None),
    ("At the first checkpoint, compare the selected History result with the comparison car, and launch the search.",None),
    ("Don't compare the selected History result with the comparison car at the first checkpoint.",None),
    ("What if we compare the selected History result with the comparison car at first pickup?",None),
    ("Compare with the comparison car.",None),
    ("Who was ahead at the first checkpoint, the selected History run or the loaded comparison car?",intent()),
]
qs=[]
def make(text,mode="speech",label=None):
    q=dict(interface=1,id=label or f"p38-pickup-{len(qs)}-{mode}",context_revision=38000+len(qs),
           transcript=text,mode=mode,final=True,context={})
    if mode=="speech": q.update(native_final=True,confidence=-1,stable=True)
    return q
for t,w in direct:
    for mode in ("typed","speech"): qs.append((make(t,mode),w))
def alt(label,x,y,w,rank=-2,staged=False):
    q=make(x,label="p38-pickup-"+label)
    q.update(alternatives=[dict(text=x,logprob=-1),dict(text=y,logprob=rank)],preview_staged=staged)
    q["bindings"]=[dict(intent=z,bound=None)for z in (intent(),intent(0),intent(2))]
    qs.append((q,w))
alt("different-pickup",a,d,"disagree")
alt("number-is-not-ordinal",a,c,"disagree")
alt("different-car",a,e,"disagree")
alt("unresolved-reference-not-equivalent",a,h,"disagree")
alt("readback-agrees",a,b,intent())
alt("first-time-difference-paired",b,f,intent())
alt("different-history-source",b,"What was the time gap between the previous History result and the comparison car at the first checkpoint?","disagree")
alt("different-followup-action",b,"Start the search.","disagree")
alt("missing-selection",a,"Compare the current replay with the comparison car at the first checkpoint.","disagree")
alt("weak-other-car",a,e,intent(),rank=-6)
alt("restore-staged-other-car",a,e,"disagree",staged=True)
bad=make(a,label="p38-pickup-invalid-score")
bad["alternatives"]=[dict(text=a,logprob=-1),dict(text=d,logprob=None)]
bad["bindings"]=[dict(intent=intent(),bound=None)]
qs.append((bad,"disagree"))
stress=make(a,label="p38-pickup-twelve-compatible")
stress["alternatives"]=[dict(text=[a,b,f][i%3],logprob=-1-i/12) for i in range(12)]
stress["bindings"]=[dict(intent=intent(),bound=None)]
qs.append((stress,intent()))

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
print(f"{n}/{len(report)} exact History first-pickup assertions")
sys.exit(n!=len(report))
