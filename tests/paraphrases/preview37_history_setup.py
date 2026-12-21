#!/usr/bin/env python3
"""The selected result's settings have distinct scope from its run and inputs."""
import json
import subprocess
import sys
from pathlib import Path

wasm,caps,dest=sys.argv[1:4]
def intent(action,arg="",n=0):
    return dict(action=action,argument=arg,integer=n,opened_replay_seek=None,option_value="",pass_window=None,
                pickup_reference=0,predicate=[2,1],rate=0,replay_choice=None,replay_event=None,replay_followup=0)
a="Use the setup of the selected history result."
b="Make the selected history result the base."
c="Open the selected history result in a new tab."
d="Copy the inputs of the selected history result."
e="Use my selected result’s settings again."
f="Make my setup match the highlighted search result."
g="Restore settings from the highlighted saved run."
h="Set the selected result’s settings as my setup and leave the base inputs unchanged."
j="Use the settings of my current best attempt."
k="Tell me what setup the selected History result used."
l="Use the selected History result’s settings but retain our input passes."
u=intent("history.use_setup")
base=intent("history.keep_selected")
copy=intent("history.open_copy")
inputs=intent("history.copy_inputs")
share=intent("history.share_run")
direct=[
    (a,u),(b,base),(c,copy),(d,inputs),(e,u),(f,u),(g,u),(h,u),
    ("Bring back the setup from the highlighted saved run.",u),
    ("Reapply my selected search result's setup.",u),
    ("Make this search setup like the highlighted History row.",u),
    ("Align this setup with the selected History run.",u),
    ("Reuse the highlighted search result’s settings as my current setup.",u),
    ("Apply the setup from my selected History result without replacing my base input script.",u),
    ("Load the settings from the selected result.",u),
    ("Apply the setup from the current best attempt.",None),
    (j,None),(k,None),(l,None),
    ("What would happen if I used the setup of the selected History result?",None),
    ("Should I use the setup of the selected History result?",None),
    ("Don't use the setup of the selected History result.",None),
    ("Use the selected result's setup in another tab.",None),
    ("Use the named result's settings.",None),
    ("Use the settings of the selected History result but don't change the target.",None),
    ("Bring up sharing options for the selected saved run.",None),
    ("Copy the selected history run code.",share),
]
qs=[]
def make(text,mode="speech",label=None):
    q=dict(interface=1,id=label or f"p37-history-{len(qs)}-{mode}",context_revision=37000+len(qs),
           transcript=text,mode=mode,final=True,context={})
    if mode=="speech": q.update(native_final=True,confidence=-1,stable=True)
    return q
for t,w in direct:
    for mode in ("typed","speech"): qs.append((make(t,mode),w))
def alt(label,x,y,w,rank=-2,staged=False):
    q=make(x,label="p37-history-"+label)
    q.update(alternatives=[dict(text=x,logprob=-1),dict(text=y,logprob=rank)],preview_staged=staged)
    q["bindings"]=[dict(intent=z,bound=None)for z in (u,base,copy,inputs,share)]
    qs.append((q,w))
alt("different-result-source",a,j,"disagree")
alt("different-type-of-copy",a,b,"disagree")
alt("different-destination",a,c,"disagree")
alt("clipboard-is-not-setup",a,d,"disagree")
alt("share-code-is-not-setup",a,"Copy the selected history run code.","disagree")
alt("readback-is-not-mutation",a,k,"disagree")
alt("keep-passes-not-same-as-keep-base",h,l,"disagree")
alt("same-setup-wording",a,e,u)
alt("same-setup-selection",f,e,u)
alt("same-effect-base-preserved",a,h,u)
alt("weak-other-source",e,j,u,rank=-6)
alt("staged-other-source",a,j,"disagree",staged=True)
bad=make(a,label="p37-history-invalid-score")
bad["alternatives"]=[dict(text=a,logprob=-1),dict(text=j,logprob=None)]
bad["bindings"]=[dict(intent=u,bound=None)]
qs.append((bad,"disagree"))
stress=make(e,label="p37-history-twelve-compatible")
stress["alternatives"]=[dict(text=[a,e,f][i%3],logprob=-1-i/12) for i in range(12)]
stress["bindings"]=[dict(intent=u,bound=None)]
qs.append((stress,u))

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
print(f"{n}/{len(report)} exact History setup assertions")
sys.exit(n!=len(report))
