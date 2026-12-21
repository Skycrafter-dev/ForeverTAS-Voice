#!/usr/bin/env python3
"""Read/action separation and exact multi-step response contracts."""
import collections
import json
from pathlib import Path
import subprocess
import sys

wasm,caps,output=sys.argv[1:4]
cases=[]
def case(text,cap=None,**args):
    cases.append((text,[(cap,args)]if cap else []))
def steps(text,*expected):
    cases.append((text,list(expected)))

for text in (
    "Promote the winning run to the base.",
    "Make this search winner my base inputs.",
    "Replace the base with the best inputs.",
    "Use the winning attempt for the new base.",
    "Make the best result the new starting inputs.",
):
    case(text,"tas.keep_best")
case("Make the selected history result the base.","history.keep_selected")

for text,n in (
    ("Talk me through the top pass.",1),
    ("Tell me what the second pass changes.",2),
    ("Describe the effect of pass number 3.",3),
    ("What is the fourth pass actually doing?",4),
    ("Which inputs can pass two modify?",2),
    ("Read me the settings on pass 6.",6),
    ("Give me the details for my fifth pass.",5),
):
    case(text,"passes.describe",integer=n)

case("Read back my current passes.","passes.list_all")
case("What modifiers am I using?","passes.list_all")
case("Which passes actually read my steering?","passes.list",argument="steering",predicate=[0,0])
case("What in this setup reads the steering channel?","passes.list",argument="steering",predicate=[0,0])
case("Turn off anything that can write to my brake inputs.","passes.disable",argument="brake",predicate=[2,1])
case("I don’t want any active pass editing the brakes.","passes.disable",argument="brake",predicate=[2,1])
case("Leave acceleration alone; switch off the brake-changing passes.","passes.disable",argument="brake",predicate=[2,1])
case("Uncheck my second pass.","passes.set_one",argument="off",integer=2)
case("Leave the pass in the list, but deactivate number two.","passes.set_one",argument="off",integer=2)
case("The second pass, sorry, the third pass should be disabled.","passes.set_one",argument="off",integer=3)

for text in (
    "Which folder are my search results going into?",
    "What results folder is selected?",
    "Which folder is being used to save results?",
    "Where would this run’s result be saved?",
    "Tell me where the results are going.",
):
    case(text,"results.folder")

for text in (
    "Can I choose a different results folder?",
    "Let me select a new folder for the results.",
    "I want to change where my results are saved.",
    "Ask me where the next results should go.",
):
    case(text,"settings.results_picker")

case("How’s my search strategy configured right now?","search.strategy_settings")
case("Describe how this search strategy is set up.","search.strategy_settings")
case("Can I see the condition without editing it?","search.condition")
case("What rules are filtering these attempts?","search.condition")
case("I want the search to have no conditions.","search.clear_condition")
case("Show live attempt previews while it searches.","analysis.preview_attempts",integer=1)
case("Don’t show the attempt preview.","analysis.preview_attempts",integer=0)
case("No more live previews, turn them off.","analysis.preview_attempts",integer=0)
case("Undo my last jump.","viewer.back")
case("Back to the time I was at before I jumped.","viewer.back")
case("My CPU should use four workers.","settings.cpu_workers",integer=4)
case("I said two workers but I mean four CPU workers.","settings.cpu_workers",integer=4)

for text,dy in (
    ("Shift the box upwards by 1 m, same size.",1),
    ("Raise the whole box one metre, don’t stretch it.",1),
    ("The box is a bit high, lower it by one metre.",-1),
    ("Make my box one meter higher.",1),
    ("I want the box higher by one metre, same dimensions.",1),
):
    case(text,"setup.target_translate_v1",frame="car",target_kind="box",up_m=dy)
case("Move it one meter higher without resizing it.","setup.target_translate_v1",frame="car",up_m=1,target_kind=None)
case("Pull the target toward the car by two metres.","setup.target_radial_v1",direction="closer",distance_m=2)
case("Move the selected target away from me by two metres.","setup.target_radial_v1",direction="further",distance_m=2)
case("Put two more metres between the car and the target.","setup.target_radial_v1",direction="further",distance_m=2)

objective=("search.set_target",{"argument":"finish time"})
window=("setup.input_window",{"from_ms":3000,"to_ms":5500})
condition=("setup.condition",{"expr":"car.position.y > 155"})
steps("Switch to finish time. Also add Y greater than 155.",objective,condition)
steps("Use finish time as my target with input modifications between 3 and 5.5.",objective,window)
steps("I want finish time and my inputs modified between 3 and 5.5.",objective,window)
steps("Change the inputs to be modified from three to five point five seconds and the condition to be Y above 155.",window,condition)

for text in (
    "Should I promote the winning run to the base?",
    "Do not replace the base with the best inputs.",
    "Promote the winner to my base only if it goes faster.",
    "Which passes can write to my brakes?",
    "Do not deactivate number two.",
    "Show me which folder is selected and clear it.",
    "What's the correct way to choose a different results folder?",
    "Do I need to clear the conditions?",
    "I want the search to have no conditions after this attempt.",
    "Is attempt preview enabled?",
    "What would happen if I moved the box up?",
    "Move the target further if it is behind the checkpoint.",
    "Use finish time as my target with input modifications between 9 and 5.5.",
    "Switch to finish time. Also add the unknown condition.",
    "My CPU should use 400 workers.",
):
    case(text)

reqs=[]
for i,(t,expect) in enumerate(cases):
    for mode in ("typed","speech"):
        q=dict(id=f"p23-contract-{i}-{mode}", context_revision=i+1,interface=1,
               transcript=t,mode=mode,final=True,context={})
        if mode=="speech":q.update(native_final=True,confidence=-1,stable=True)
        reqs.append((q,expect))
p=subprocess.run(["node","tools/run-module.js",wasm,caps],
                 input="".join(json.dumps(q)+"\n"for q,_ in reqs),
                 text=True,capture_output=True,check=True)
res=list(map(json.loads,p.stdout.splitlines()))
assert res.pop(0).get("ok") and len(res)==len(reqs)
stats=collections.Counter()
writers={"tas.keep_best","history.keep_selected","passes.disable","passes.set_one","passes.remove","settings.results_picker","search.clear_condition",
         "analysis.preview_attempts","setup.target_translate_v1","setup.target_radial_v1","setup.input_window","search.set_target","setup.condition","settings.cpu_workers"}
with Path(output).open("w")as f:
    for (q,expect),r in zip(reqs,res):
        assert q["id"]==r["id"]
        ss=r.get("steps",[])
        if expect:
            ok=(r["kind"]=="program" and [s["capability"]for s in ss]==[c for c,_ in expect]
                and all(all(s["args"].get(k)==v for k,v in args.items())for s,(_,args)in zip(ss,expect)))
        else:
            ok=not any(s["capability"]in writers for s in ss)
        stats[q["mode"],"pass"if ok else "fail"]+=1
        f.write(json.dumps(dict(request=q,expect=expect,ok=ok,reply=r),ensure_ascii=False)+"\n")
        if not ok:print("FAIL",q["id"],q["transcript"],expect,r)
print(dict(stats))
raise SystemExit(any(k[-1]=="fail"for k in stats))
