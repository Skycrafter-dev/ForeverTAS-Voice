import copy,json,subprocess,sys
from pathlib import Path
w,c,out=sys.argv[1:4]
cases=[]
def case(tag,a,b=None,mode="speech",cap=None):
 q=dict(id="p44-"+tag,transcript=a,mode=mode,final=True,interface=1,
        context_revision=44000+len(cases),context={})
 if mode=="speech":q.update(native_final=True,confidence=-1,stable=True)
 if b is not None:q["alternatives"]=[dict(text=a,logprob=-1),dict(text=b,logprob=-2)]
 cases.append(q)
def family(k,a,alternatives):
 case(k+"-control",a)
 for name,b in alternatives:case(k+"-"+name,a,b)
family("strategy","Set strategy to tree search.",[
 ("wrong","Set strategy to Basic brute force."),("scoped","Set strategy to tree search for only the next search."),
 ("conditional","Set strategy to tree search when the other worker stops."),("same","Use tree search as the strategy.")])
family("target","Set target to velocity.",[
 ("wrong","Set target to distance."),("kind","Set target to velocity but only the horizontal component."),
 ("same","Set the search target to speed.")])
family("horizon","Set search end to 12.5 seconds.",[
 ("wrong","Set search end to 13.5 seconds."),("anchor","Set search end to 12.5 seconds after checkpoint."),
 ("same","Set search end to twelve point five seconds.")])
family("backend","Use the optimized CPU simulation.",[
 ("wrong","Use Reference CPU."),("scope","Use optimized CPU for the current attempt only."),
 ("secondary","Use optimized CPU, but keep the GPU running."),("same","Use the optimized CPU simulation, please.")])
family("pass-one","Disable pass 2.",[
 ("wrong","Disable pass 3."),("scope","Disable pass 2 for the next search only."),
 ("linked","Disable pass 2 if it writes steering."),("same","Disable pass two.")])
family("pass-group","Disable all passes that modify brake inputs.",[
 ("wrong","Disable all passes that modify steering inputs."),("scope","Disable all passes that modify brake inputs only for this attempt."),
 ("same","Disable all passes that write brake inputs.")])
family("pass-move","Move pass 2 to position 1.",[
 ("wrong","Move pass 2 to position 3."),("scope","Move pass 2 to position 1, but only when this search stops."),
 ("same","Move pass two to position one.")])
family("setup-use","Use the Speed setup.",[
 ("wrong","Use the Slow setup."),("scope","Use the Speed setup without replacing the input passes."),
 ("same","Use the Speed setup, please.")])
family("setup-save","Save this setup as speed test.",[
 ("wrong","Save this setup as speed trial."),("scope","Save this setup as speed test without the conditions.")])
family("place-point","Put the target point 5 metres ahead of the car.",[
 ("wrong","Put the target point 6 metres ahead of the car."),
 ("kind","Put the target box 5 metres ahead of the car."),
 ("basis","Put the target point 5 metres ahead of the finish."),
 ("same","Put the target point five meters in front of the car.")])
family("place-box","Put a box 5 metres in front of the car.",[
 ("wrong","Put a box 6 metres in front of the car."),
 ("basis","Put a box 5 metres in front of the finish.")])
family("translate","Move the box one metre up.",[
 ("wrong","Move the box one metre down."),("kind","Move the point one metre up."),
 ("basis","Move the box one metre up in world coordinates."),
 ("same","Move the box up 1 m.")])
family("resize","Set the box to two by four, same height.",[
 ("wrong","Set the box to four by two, same height."),
 ("scope","Set the box to two by four, double its height."),
 ("same","Resize the selected box to 2 m x 4 m with the same height.")])
family("condition","Require Y to be at least 82.",[
 ("wrong","Require Y to be at least 83."),("axis","Require X to be at least 82."),
 ("comparison","Require Y to be below 82."),
 ("scope","Require Y to be at least 82 in the first attempt only."),
 ("logic","Require Y to be at least 82 or it finishes below 24 seconds."),
 ("same","Require Y to be at least eighty-two.")])
family("clear-condition","Clear the condition.",[
 ("scope","Clear just the first condition."),
 ("timing","Clear the condition after this search completes.")])
family("window","Modify inputs from 0.5 seconds to 8 seconds.",[
 ("wrong","Modify inputs from 0.5 seconds to 9 seconds."),
 ("scope","Modify only the first pass from 0.5 seconds to 8 seconds."),
 ("same","Modify inputs from 500 milliseconds to 8 seconds.")])
family("tab-close","Close this tab.",[
 ("wrong","Close the second tab."),("scope","Close this tab only after the search finishes."),
 ("save","Close this tab after saving the current run."),
 ("same","Close the current tab.")])
family("tab-rename","Rename this tab to speed test.",[
 ("wrong","Rename this tab to speed trial."),("scope","Rename the other tab to speed test."),
 ("same","Rename this tab to speed test, please.")])
family("tab-new","Open a new tab.",[
 ("wrong","Open a new tab and load the last replay."),
 ("same","Add a tab.")])
family("file-open","Open a map or replay.",[
 ("wrong","Open the map without replacing the current replay."),
 ("scope","Open a map or replay in a new tab."),
 ("same","Open a map or replay, please.")])
family("branch","Branch a new TAS here.",[
 ("scope","Branch a new TAS at the finish, not here."),("wrong","Branch a new TAS at the next checkpoint.")])
family("export","Export the best inputs as finish run.",[
 ("wrong","Export the best inputs as finished run."),
 ("scope","Export the best inputs as finish run but leave out the first second.")])
family("stop","Stop the search.",[
 ("delay","Stop the search after 100 attempts."),("scope","Stop only the GPU workers."),
 ("same","Stop searching.")])
family("preference","Turn on eco mode.",[
 ("scope","Turn on eco mode for this tab only."),
 ("wrong","Turn off eco mode.")])
family("input-delete","Delete all inputs after 5 seconds.",[
 ("scope","Delete only brake inputs after 5 seconds."),
 ("wrong","Delete all inputs before 5 seconds."),
 ("same","Delete all inputs after five seconds.")])
family("input-change","Change the steer at 1.2 seconds to 20000.",[
 ("wrong","Change the steer at 1.2 seconds to 22000."),
 ("scope","Change the steer only in the comparison run at 1.2 seconds to 20000.")])
family("readonly","Show the condition.",[
 ("different","Show the condition from the other tab."),("same","Read the current condition.")])
controls=json.loads(r'''{"strategy": [{"args": {"action": "search.set_strategy", "argument": "tree search", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "search.set_strategy"}], "target": [{"args": {"action": "search.set_target", "argument": "velocity", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "search.set_target"}], "horizon": [{"args": {"action": "search.horizon", "argument": "", "integer": 12500, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "search.horizon"}], "backend": [{"args": {"action": "search.set_backend", "argument": "optimized-cpu", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "search.set_backend"}], "pass-one": [{"args": {"action": "passes.set_one", "argument": "off", "integer": 2, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "passes.set_one"}], "pass-group": [{"args": {"action": "passes.disable", "argument": "brake", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "passes.disable"}], "pass-move": [{"args": {"action": "passes.move", "argument": "1", "integer": 2, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "passes.move"}], "setup-use": [{"args": {"action": "setups.use", "argument": "speed", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "setups.use"}], "setup-save": [{"args": {"action": "setups.save", "argument": "speed test", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "setups.save"}], "place-point": [{"args": {"ahead_m": 5, "frame": "car"}, "capability": "setup.point_place_v1"}], "place-box": [{"args": {}, "capability": "setup.box_target"}, {"args": {"ahead_m": 5, "left_m": 0, "up_m": 0}, "capability": "setup.box_place"}], "translate": [{"args": {"frame": "car", "target_kind": "box", "up_m": 1}, "capability": "setup.target_translate_v1"}], "resize": [{"args": {"length_m": 2, "mode": "set", "width_m": 4}, "capability": "setup.target_resize_v1"}], "condition": [{"args": {"expr": "car.position.y >= 82"}, "capability": "setup.condition"}], "clear-condition": [{"args": {"action": "search.clear_condition", "argument": "", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "search.clear_condition"}], "window": [{"args": {"from_ms": 500, "to_ms": 8000}, "capability": "setup.input_window"}], "tab-close": [{"args": {"action": "tabs.close", "argument": "", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "tabs.close"}], "tab-rename": [{"args": {"action": "tabs.rename", "argument": "speed test", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "tabs.rename"}], "tab-new": [{"args": {"action": "tabs.new", "argument": "", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "tabs.new"}], "file-open": [{"args": {"action": "replay.open_picker", "argument": "", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "replay.open_picker"}], "branch": [{"args": {"action": "tas.branch_here", "argument": "", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "tas.branch_here"}], "export": [{"args": {"action": "results.export", "argument": "finish run", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "results.export"}], "stop": [{"args": {"action": "search.stop", "argument": "", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "search.stop"}], "preference": [{"args": {"action": "settings.toggle", "argument": "ecoMode", "integer": 1, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "settings.toggle"}], "input-delete": [{"args": {"action": "tas.delete_inputs_after", "argument": "", "integer": 5000, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "tas.delete_inputs_after"}], "input-change": [{"args": {"action": "tas.change_input", "argument": "steer:20000", "integer": 1200, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "tas.change_input"}], "readonly": [{"args": {"action": "search.condition", "argument": "", "integer": 0, "opened_replay_seek": null, "option_value": "", "pass_window": null, "pickup_reference": 0, "predicate": [2, 1], "rate": 0, "replay_choice": null, "replay_event": null, "replay_followup": 0}, "capability": "search.condition"}]}''')
case("strategy-rank-unresolved","Set strategy to tree search.","Set strategy to tree search for only the next search.",mode="readings")
case("strategy-rank-same","Set strategy to tree search.","Set strategy to tree search, please.",mode="readings")
case("geometry-weak","Put the target point 5 metres ahead of the car.","Put the target point 6 metres ahead of the car.")
cases[-1]["alternatives"][1]["logprob"]=-7
case("geometry-bad-score","Put the target point 5 metres ahead of the car.","Put the target point five metres ahead of the car.")
cases[-1]["alternatives"][1]["logprob"]=None
case("condition-blank","Require Y to be at least 82.","")
case("tab-primary-qualified","Close the second tab.","Close this tab.")
case("pass-secondary-outside-best","Disable pass 2.","Disable pass 2 if it writes steering.")
cases[-1]["alternatives"][1]["logprob"]=-7
options=[
  dict(label="Rename this tab to speed test.",steps=controls["tab-rename"],numbers=[]),
  dict(label="Close this tab.",steps=controls["tab-close"],numbers=[]),
]
for tag,hears in (("pending-cancel","no"),("pending-other","second"),("pending-agree","first"),("pending-native-only",None)):
 case(tag,"yes",hears)
 cases[-1].update(context=dict(pending_choice=True),pending=dict(question_id="test",allow_default=True,options=options))
case("rename-typed","Rename this tab to speed test.",mode="typed")
case("input-delete-polite","Delete all inputs after 5 seconds.","Please delete all inputs after five seconds.")
case("native-bound-target-alias","Set target to velocity.","Set the search target to speed.")
# Bound values are mocked only for the native binder's listed actions.
live={"search.set_strategy","search.set_target","passes.set_one","passes.remove","passes.describe","passes.reset",
      "passes.duplicate","passes.move","tabs.focus","viewer.seek","search.restart_on_goal","search.horizon",
      "settings.cpu_workers","search.restart_after_attempts","search.set_backend","search.start","search.stop",
      "viewer.play","viewer.pause","viewer.back","viewer.rewind","viewer.step","viewer.speed","viewer.clock","app.status","app.help"}
def run(reqs):
 p=subprocess.run(["node","tools/run-module.js",w,c],input="".join(json.dumps(q)+"\n" for q in reqs),
                  text=True,capture_output=True,check=True)
 res=[json.loads(l)for l in p.stdout.splitlines()]
 assert res.pop(0)["ok"] and len(res)==len(reqs)
 return res
queries=copy.deepcopy(cases)
res=run(queries)
for attempt in range(3):
 ids=[i for i,r in enumerate(res)if r["kind"]=="bind"]
 if not ids:break
 for i in ids:
  q=queries[i]
  for x in res[i]["intents"]:
   # The live host resolves supported target labels to an internal ID.
   # Simulate this only when both aliases are explicitly known; the
   # safety comparison must not invent a binding for arbitrary names.
   bound=x if x["action"] in live else None
   if x["action"]=="search.set_target" and x["argument"] in {"speed","velocity"}:
       bound={**x,"argument":"velocity"}
   q.setdefault("bindings",[]).append(dict(intent=x,bound=bound))
 responses=run([queries[i] for i in ids])
 for i,r in zip(ids,responses):res[i]=r
assert not any(r["kind"]=="bind"for r in res)
known_cards={"strategy-wrong","target-wrong","horizon-wrong","pass-one-wrong","pass-move-wrong"}
special={"geometry-weak":"place-point","pass-secondary-outside-best":"pass-one","rename-typed":"tab-rename",
         "input-delete-polite":"input-delete","native-bound-target-alias":"target",
         "pending-agree":"tab-rename","pending-native-only":"tab-rename"}
report=[]
for q,x in zip(queries,res):
 key=q["id"][4:]
 if key.endswith("-control") or key.endswith("-same") and not key.endswith("rank-same"):
  want=controls[key.rsplit("-",1)[0]]
 elif key in special:want=controls[special[key]]
 elif key in known_cards:want="card"
 elif key=="strategy-rank-same":want="rank"
 elif key in {"readonly-different","tab-primary-qualified"}:want="no-action"
 else:want="disagree"
 k=x["kind"]; steps=x.get("steps",[])
 if isinstance(want,list):
  exact=k=="program" and steps==want
  if key.startswith("pending"):exact=exact and x.get("status_hint")=="choice" and x.get("choice")==0
 elif want=="rank":
  exact=k=="none" and x.get("status_hint")=="agree" and x.get("command")=="search.set_strategy" and not steps
 elif want=="card":
  exact=k=="clarify" and x.get("status_hint")=="choices" and len(x.get("options",[]))>=2 and not steps
 elif want=="disagree":
  exact=k=="refuse" and x.get("status_hint")=="disagree" and not steps
 else:exact=k not in {"program","apply","bind"} and not steps and x.get("status_hint")!="agree"
 report.append(dict(request=q,expect=want,got=x,exact=exact))
 if not exact:
  print("MISMATCH",q["id"],k,x.get("status_hint"),x.get("reason"),
        [dict(capability=z["capability"], args=z["args"]) for z in steps])
Path(out).write_text("".join(json.dumps(r)+"\n"for r in report))
n=sum(x["exact"]for x in report)
print(f"{n}/{len(report)} exact write-agreement assertions")
sys.exit(n!=len(report))
