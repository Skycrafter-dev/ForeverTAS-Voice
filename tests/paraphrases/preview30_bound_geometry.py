#!/usr/bin/env python3
"""A displacement must move its subject, never a different reference."""
import json
import subprocess
import sys
from pathlib import Path

wasm,caps,dest=sys.argv[1:4]
move="setup.target_translate_v1"
resize="setup.target_resize_v1"
window="passes.set_window"
first={"kind":4,"number":0,"offset_ms":0}
finish={"kind":7,"number":0,"offset_ms":0}
next_pickup={"kind":2,"number":0,"offset_ms":10}
cases=[
    ("The box should be one metre above where the point is now.", None, {}),
    ("The point should be two metres behind where the box is now.", None, {}),
    ("The box should be one metre above where it is now.", move, {"frame":"car","target_kind":"box","up_m":1}),
    ("The point should be two metres behind where it is now.", move, {"frame":"car","target_kind":"point","ahead_m":-2}),
    ("The box should be one metre above where the box is now.", move, {"frame":"car","target_kind":"box","up_m":1}),
    ("My point should be a metre left of where the point is now.", move, {"frame":"car","target_kind":"point","left_m":1}),
    ("It should be one metre below where it is now.", move, {"frame":"car","up_m":-1}),
    ("The target should be 2 metres ahead of where it is.", move, {"frame":"car","ahead_m":2}),
    ("It should be one metre above where the box is now.", move, {"frame":"car","target_kind":"box","up_m":1}),
    ("The point should be one metre above where the target is now.", None, {}),
    ("The box should be one metre above where the point is now, then start the search.", None, {}),
    ("What if the box should be one metre above where it is now?", None, {}),
    ("The box should be one metre above where it is now, no wait do not move it.", None, {}),
    ("The box should be 2001 metres above where it is now.", None, {}),
    ("Set the box to two by four, same height.", resize, {"mode":"set","length_m":2,"width_m":4}),
    ("Resize the selected box to 2 m x 4 m with the same height.", resize, {"mode":"set","length_m":2,"width_m":4}),
    ("Set the box width to four metres and the length to two metres without changing height.", resize,
     {"mode":"set","length_m":2,"width_m":4}),
    ("Change my box length to 2 metres, width to 4 metres, keep its height unchanged.", resize,
     {"mode":"set","length_m":2,"width_m":4}),
    ("Set the box to 0 by 4, same height.", None, {}),
    ("Set the box width to 4 metres and the width to 2 metres without changing height.", None, {}),
    ("Set the box to 2 by 4, same height, but move it to the other app.", None, {}),
    ("Only change the inputs after the first pickup until I finish the run.", window,
     {"pass_window":{"start_event":{**first,"offset_ms":10},"end_event":finish}}),
    ("Only change the inputs from the first pickup until I finish the run.", window,
     {"pass_window":{"start_event":first,"end_event":finish}}),
    ("Only modify the inputs immediately after the next checkpoint to the finish.", window,
     {"pass_window":{"start_event":next_pickup,"end_event":finish}}),
    ("Only change the inputs after checkpoint 1 until I finish the run.", window,
     {"pass_window":{"start_event":{"kind":6,"number":1,"offset_ms":10},"end_event":finish}}),
    ("Only change the inputs after the finish until I finish the run.", None, {}),
    ("Will the inputs be changed after checkpoint 1 until I finish the run?", None, {}),
]
probes=[]
for i,(t,w,a) in enumerate(cases):
    for mode in ("typed","speech"):
        q=dict(id=f"p30-geometry-{i}-{mode}",context_revision=30000+len(probes),interface=1,
               transcript=t,mode=mode,final=True,context={})
        if mode=="speech":q.update(native_final=True,confidence=-1,stable=True)
        probes.append((q,w,a))

def alternatives(label,primary,second,want,args):
    probes.append((dict(id=f"p30-{label}",context_revision=30000+len(probes),interface=1,
                        transcript=primary,mode="speech",final=True,context={},native_final=True,
                        confidence=-1,stable=True,alternatives=[dict(text=primary,logprob=-1),dict(text=second,logprob=-2)]),
                   want,args))
spoken_box=cases[2][0]
alternatives("same-subject",spoken_box,cases[4][0],move,{"frame":"car","target_kind":"box","up_m":1})
alternatives("other-anchor",spoken_box,cases[0][0],None,{})
alternatives("other-subject",spoken_box,"The point should be one metre above where it is now.",None,{})
dimensions=cases[14][0]
alternatives("same-size",dimensions,cases[15][0],resize,{"mode":"set","length_m":2,"width_m":4})
alternatives("other-width",dimensions,dimensions.replace("four","fourteen"),None,{})
alternatives("other-axis",dimensions,"Set the box to four by two, same height.",None,{})

def match(got,want):
    return isinstance(got,dict) and all(k in got and (match(got[k],v) if isinstance(v,dict) else got[k]==v)
                for k,v in want.items())
raw=subprocess.run(["node","tools/run-module.js",wasm,caps],check=True,text=True,capture_output=True,
             input="".join(json.dumps(q)+"\n" for q,_,_ in probes))
results=[json.loads(line) for line in raw.stdout.splitlines()]
assert results.pop(0).get("ok") and len(results)==len(probes)
report=[]
for (q,want,args),got in zip(probes,results):
    steps=got.get("steps",[])
    if want is None:
        exact=not steps and got["kind"] not in ("program","apply") and not got.get("prefix")
    elif want=="setup.target_resize_v1":
        exact=len(steps)==1 and steps[0]["capability"]==want and steps[0]["args"]==args
    elif want=="setup.target_translate_v1":
        exact=len(steps)==1 and steps[0]["capability"]==want and steps[0]["args"]==args
    else:
        exact=len(steps)==1 and steps[0]["capability"]==want and match(steps[0]["args"],args)
    report.append(dict(request=q,capability=want,args=args,exact=exact,got=got))
Path(dest).write_text("".join(json.dumps(row)+"\n" for row in report))
failures=[row for row in report if not row["exact"]]
for row in failures:
    print("MISMATCH",row["request"]["id"],row["request"]["transcript"],row["got"].get("steps",row["got"].get("reason",row["got"]["kind"])))
print(f"{len(report)-len(failures)}/{len(report)} exact geometry and event-window assertions")
sys.exit(bool(failures))
