#!/usr/bin/env python3
"""Absolute window and optional condition are compared before committing speech."""
import json
import subprocess
import sys
from pathlib import Path

wasm,caps,dest=sys.argv[1:4]
simple="Set the input window from 0.5 seconds to 2 seconds."
phase="Limit my input window to half a second through 2 seconds."
scaled="Set the input window from 500 milliseconds to 2 seconds."
late="Set the input window from 0.6 seconds to 2 seconds."
longer="Set the input window from 0.5 seconds to 2.2 seconds."
horizon="Set search end to 2 seconds."
contextual="Set the pass window from 0.5 seconds to the next checkpoint."
condition=simple.rstrip(".")+" and require Y at least 82."
conditional_alias="Only change inputs from 0.5 to 2 seconds, add condition y >= 82."
higher=condition.replace("82","92")
lower=condition.replace("at least","below")
def window(a=500,b=2000):
    return [{"capability":"setup.input_window","args":{"from_ms":a,"to_ms":b}}]
def conditional(expr="car.position.y >= 82"):
    return window()+[{"capability":"setup.condition","args":{"expr":expr}}]
direct=[
    (simple,window()),(phase,window()),(scaled,window()),
    ("Only change inputs from 0.5 to 2 seconds.",window()),
    ("Set the input modification window between half a second and two seconds.",window()),
    (condition,conditional()),(conditional_alias,conditional()),(lower,conditional("car.position.y < 82")),
    ("Set the input window from 0.505 seconds to 2 seconds.",None),
    ("Set the input window from 2 seconds to 0.5 seconds.",None),
    ("Set the input window from 0.5 seconds to 2 seconds?",None),
    ("Should I set the input window from 0.5 seconds to 2 seconds?",None),
    ("Only change inputs from 0.5 to 2 seconds, no wait, do nothing.",None),
    ("Set the input window from 0.5 seconds to 2 seconds in a different app.",None),
]
probes=[]
for i,(t,w) in enumerate(direct):
    for mode in ("typed","speech"):
        q=dict(id=f"p32-window-{i}-{mode}",context_revision=32000+len(probes),interface=1,
               transcript=t,mode=mode,final=True,context={})
        if mode=="speech":q.update(native_final=True,confidence=-1,stable=True)
        probes.append((q,w))
def alt(label,primary,second,want,staged=False,rank=-2):
    q=dict(id=f"p32-{label}", context_revision=32000+len(probes),interface=1,transcript=primary,
           mode="speech",final=True,context={},native_final=True,confidence=-1,stable=True,
           preview_staged=staged,alternatives=[dict(text=primary,logprob=-1),dict(text=second,logprob=rank)])
    probes.append((q,want))
alt("unit-equivalence",simple,scaled,window())
alt("interval-equivalence",phase,simple,window())
alt("start-hearing",simple,late,"disagree")
alt("end-hearing",simple,longer,"disagree")
alt("start-low-probability",simple,late,window(),rank=-7)
alt("end-staged",simple,longer,"disagree",staged=True)
alt("horizon-vs-window",simple,horizon,"disagree")
alt("window-vs-horizon",horizon,simple,"disagree")
alt("named-event-vs-clock",simple,contextual,"disagree")
alt("clock-vs-named-event",contextual,simple,"disagree")
alt("where-are-times-question",simple,"Should I set that input window to 0.5 to 2 seconds?","disagree")
alt("condition-equiv",condition,conditional_alias,conditional())
alt("condition-number",condition,higher,"disagree")
alt("condition-direction",condition,lower,"disagree")
alt("condition-omission",condition,simple,"disagree")
alt("condition-extra",simple,condition,"disagree")
alt("condition-far-alt",condition,lower,conditional(),rank=-6)
alt("unparsable-range",simple,"Set the input window from 0.505 seconds to 2 seconds.","disagree")
alt("ambiguous-speech-gate",simple,"Set the input window from um 2 seconds.","disagree")
stress=dict(probes[len(direct)*2][0],id="p32-twelve-agree",context_revision=32080)
stress["alternatives"]=[dict(text=[simple,scaled,phase][i%3],logprob=-1-i/12) for i in range(12)]
probes.append((stress,window()))
bad=dict(probes[len(direct)*2][0],id="p32-bad-logprob",context_revision=32081)
bad["alternatives"]=[dict(text=simple,logprob=-1),dict(text=longer,logprob=None)]
probes.append((bad,"disagree"))

raw=subprocess.run(["node","tools/run-module.js",wasm,caps], check=True,text=True,capture_output=True,
             input="".join(json.dumps(q)+"\n" for q,_ in probes))
results=[json.loads(line) for line in raw.stdout.splitlines()]
assert results.pop(0).get("ok") and len(results)==len(probes)
report=[]
for (q,want),got in zip(probes,results):
    steps=got.get("steps",[])
    if want is None:
        exact=not steps and got["kind"] not in ("program","bind","apply") and not got.get("prefix")
    elif want=="disagree":
        exact=not steps and got.get("status_hint")=="disagree" and (not q.get("preview_staged") or got.get("restore_preview") is True)
    else:
        exact=got["kind"]=="program" and steps==want
    report.append(dict(request=q,expect=want,got=got,exact=exact))
Path(dest).write_text("".join(json.dumps(row)+"\n" for row in report))
failures=[row for row in report if not row["exact"]]
for row in failures:
    print("MISMATCH",row["request"]["id"],row["request"]["transcript"],row["got"].get("steps",row["got"].get("reason",row["got"]["kind"])))
print(f"{len(report)-len(failures)}/{len(report)} exact input-window agreement assertions")
sys.exit(bool(failures))
