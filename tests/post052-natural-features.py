#!/usr/bin/env python3
"""Read-only .55/.56 compatibility gate on three exported native catalogs."""
import argparse
import json
from pathlib import Path
import subprocess

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("wasm",type=Path)
parser.add_argument("legacy",type=Path)
parser.add_argument("rc15",type=Path)
parser.add_argument("rc16",type=Path)
parser.add_argument("--red",action="store_true")
parser.add_argument("--save",type=Path)
args=parser.parse_args()
runner=Path(__file__).resolve().parents[1]/"tools/run-module.js"

valid = [
    ("Only count speed that lasts at least four ticks", "velocity_hold_v1", {"kind":"speed","ticks":4}),
    ("Require speed to persist for five ticks", "velocity_hold_v1", {"kind":"speed","ticks":5}),
    ("Ignore single-tick speed spikes", "velocity_hold_v1", {"kind":"speed","ticks":2}),
    ("Don't count one-tick ubers", "velocity_hold_v1", {"kind":"speed","ticks":2}),
    ("Require direction alignment for at least six ticks", "velocity_hold_v1", {"kind":"direction","ticks":6}),
    ("Set direction hold to 3 ticks", "velocity_hold_v1", {"kind":"direction","ticks":3}),
    ("On the third pass, make steering last between forty and eighty milliseconds",
     "steering_hold_v1", {"pass_number":3,"minimum_ms":40,"maximum_ms":80}),
    ("For pass four make inserted steering hold between 0.03 and 0.06 seconds",
     "steering_hold_v1", {"pass_number":4,"minimum_ms":30,"maximum_ms":60}),
    ("For the second pass keep steering hold for at most 50 ms",
     "steering_hold_v1", {"pass_number":2,"maximum_ms":50}),
    ("Set the minimum steering duration on pass 2 to 30 milliseconds",
     "steering_hold_v1", {"pass_number":2,"minimum_ms":30}),
    ("Make speed count for seventy percent of the trigger score",
     "trigger_weight_v1", {"speed_percent":70}),
    ("Score the trigger using 25% time and 75% speed", "trigger_weight_v1", {"speed_percent":75}),
    ("Judge the trigger with 10 percent speed and 90 percent time", "trigger_weight_v1", {"speed_percent":10}),
    ("Avoid the second box between one and two seconds", "anti_trigger_v1", {"box_number":2,"from_ms":1000,"to_ms":2000}),
    ("Keep out of box three from 1.5 s through 3 s", "anti_trigger_v1", {"box_number":3,"from_ms":1500,"to_ms":3000}),
    ("Don't enter box 4 from 0 to 200 ms", "anti_trigger_v1", {"box_number":4,"from_ms":0,"to_ms":200}),
    ("When the pose is within tolerance, pick the earliest hit", "pose_secondary_v1", {"goal":"time"}),
    ("Within pose tolerance favor the highest speed", "pose_secondary_v1", {"goal":"speed"}),
    ("When we're within pose tolerance choose the closest result to my configured point", "pose_secondary_v1", {"goal":"point"}),
    ("Only score runs with higher Y than the last improvement", "last_improvement_condition_v1", {"expr":"car.y > last_improvement.y"}),
    ("Require a lower speed than the last improvement's speed", "last_improvement_condition_v1", {"expr":"car.speed < last_improvement.speed"}),
    ("Keep only the past two and a half seconds of the trajectory", "trajectory_tail_v1", {"tail_ms":2500}),
    ("Shorten the trajectory trail to 650 ms", "trajectory_tail_v1", {"tail_ms":650}),
    ("Show the full trajectory again", "trajectory_tail_v1", {"tail_ms":0}),
    ("Advance the comparison car by 150 milliseconds relative to the original timing", "comparison_offset_v1", {"offset_ms":-150}),
    ("Set the comparison replay to play 240 ms later", "comparison_offset_v1", {"offset_ms":240}),
    ("Move the comparison 0.25 seconds earlier than its original replay", "comparison_offset_v1", {"offset_ms":-250}),
    ("Reset the comparison time offset", "comparison_offset_v1", {"offset_ms":0}),
    ("Switch the second pass to digital steering", "keyboard_steering_v1", {"pass_number":2}),
    ("On pass two permit only left or straight keyboard steering", "keyboard_steering_v1", {"pass_number":2,"directions":3}),
    ("For the third pass use only left, straight, and right digital steering", "keyboard_steering_v1",
     {"pass_number":3,"directions":7}),
    ("Hold the speed for five ticks", "velocity_hold_v1", {"kind":"speed","ticks":5}),
    ("Keep the direction for four ticks", "velocity_hold_v1", {"kind":"direction","ticks":4}),
    ("Don't count speed bursts shorter than three ticks", "velocity_hold_v1", {"kind":"speed","ticks":3}),
    ("On pass two, hold steering between 20 and 40 ms", "steering_hold_v1",
     {"pass_number":2,"minimum_ms":20,"maximum_ms":40}),
    ("On the first pass, keep each steering value for at least 30 ms", "steering_hold_v1",
     {"pass_number":1,"minimum_ms":30}),
    ("Make the steering on pass two stay put for 20 to 40 milliseconds", "steering_hold_v1",
     {"pass_number":2,"minimum_ms":20,"maximum_ms":40}),
    ("Make the trigger speed weight fifty percent", "trigger_weight_v1", {"speed_percent":50}),
    ("Give speed a weight of a quarter in the trigger", "trigger_weight_v1", {"speed_percent":25}),
    ("Add an anti-trigger on box one from 2 to 3 seconds", "anti_trigger_v1",
     {"box_number":1,"from_ms":2000,"to_ms":3000}),
    ("Stay out of the fourth box between three and five seconds", "anti_trigger_v1",
     {"box_number":4,"from_ms":3000,"to_ms":5000}),
    ("When the pose matches, pick the earliest one", "pose_secondary_v1", {"goal":"time"}),
    ("Within the pose tolerance, go for maximum speed", "pose_secondary_v1", {"goal":"speed"}),
    ("Require car speed above the last improvement's speed", "last_improvement_condition_v1",
     {"expr":"car.speed > last_improvement.speed"}),
    ("Set the trajectory tail to 3 seconds", "trajectory_tail_v1", {"tail_ms":3000}),
    ("Show a three second trail behind the car", "trajectory_tail_v1", {"tail_ms":3000}),
    ("Set the comparison replay offset to plus 50 ms", "comparison_offset_v1", {"offset_ms":50}),
    ("Steer with the keyboard on the second pass", "keyboard_steering_v1", {"pass_number":2}),
]
angles = [
    ("Require roll to stay below twelve degrees using TMInterface angles", "deg(car.tmi.roll) < 12"),
    ("Keep yaw at most 95 degrees in the TM Interface convention", "deg(car.tmi.yaw) <= 95"),
    ("Set a condition that pitch is above minus six degrees using ForeverTAS angles", "deg(car.pitch) > -6"),
    ("Require ForeverTAS roll under eleven degrees", "deg(car.roll) < 11"),
    ("Only score if yaw stays at least 3 degrees by the ForeverTAS angle convention", "deg(car.yaw) >= 3"),
]
invalid = [
    "Only count speed that lasts for 17 ticks",
    "On the second pass make steering last between forty and thirty milliseconds",
    "On the second pass make steering last between forty-one and eighty milliseconds",
    "Score the trigger using 50% time and 70% speed",
    "Score the trigger using 40% time and 60% time",
    "Avoid the second box between 5 seconds and 1 second",
    "Require a lower speed than the last improvement's height",
    "Shorten the trajectory trail to 121 seconds",
    "Delay the comparison car by 100 milliseconds",
    "Move the comparison 0.25 seconds earlier",
    "On the third pass use only left and left keyboard steering",
    "Ignore single-tick speed spikes?!",
    "Require ForeverTAS roll under eleven degrees?",
    "Require TMInterface roll below 15 degrees?",
    "Can you require TMInterface roll below 15 degrees?",
    "Would you please require TMInterface roll below 15 degrees? !",
    "Require roll under 15 degrees using the ForeverTAS convention?!",
    "Can you set direction hold to 3 ticks?",
    "Could you reset the comparison time offset?",
    "On the third pass, hold steering between 20 and 45 milliseconds",
    "Make the trigger speed weight 120 percent",
    "Require car speed above the last improvement's height",
    "When the pose matches, pick the earliest one?",
    "Shift the comparison ghost by 200 milliseconds",
]
mixed = [
    "Start the search and then ignore single-tick speed spikes",
    "Shorten the trajectory trail to 650 ms; begin the search",
    "Avoid box 2 between 1 and 2 seconds, then start the search",
    "Show a three second trail behind the car and start the search",
]
tests=[]
def case(text,want,cap=None,params=None,mode="typed",convention="tminterface",**extra):
    req=dict(interface=1,id=f"p56-{len(tests)+1}",context_revision=56,transcript=text,mode=mode,final=True,
             confidence=None,native_final=mode=="speech",stable=mode=="speech",
             context={"orientation_condition_convention_v1":convention},alternatives=[])
    req.update(extra)
    tests.append((req,want,cap,params))
for mode in ("typed","speech"):
    for convention in ("forevertas","tminterface"):
        for text,cap,params in valid:
            case(text,"write",cap,params,mode,convention,preview_staged=True)
        for text,expr in angles:
            case(text,"angle","condition",{"expr":expr},mode,convention)
        case("Require roll below 15 degrees","regular","condition",{},mode,convention)
    for text in invalid:
        case(text,"invalid",mode=mode,preview_staged=True)
    for text in mixed:
        case(text,"mixed",mode=mode,preview_staged=True)
    case("Disable pass 2", "control",mode=mode)
    case("Set target to velocity", "control",mode=mode)
    case("Allow left keyboard steering on the second pass", "no-write",mode=mode)
    case("How do I set the comparison replay to play 240 ms later?", "no-write",mode=mode)
for text,alt,agree in [
        (valid[0][0],"Make speed hold for 4 ticks",True),
        (valid[0][0],"Only count speed that lasts at least five ticks",False),
        (valid[14][0],"Keep out of box three from 1.5 s through 4 s",False),
        (valid[24][0],"Set comparison offset to minus 150 milliseconds",True),
        (valid[24][0],"Set comparison offset to 150 milliseconds",False),
        (valid[29][0],"Allow only right and straight keyboard steering on pass 2",False),
        (angles[0][0],"Require TMInterface roll below 12 degrees",True),
        (angles[0][0],"Require ForeverTAS roll below 12 degrees",False),
        (angles[0][0],"Require TMInterface roll below 12 degrees?",False)]:
    mapping={r[0]:(r[1],r[2]) for r in valid}
    mapping.update({r[0]:("condition",{"expr":r[1]}) for r in angles})
    cap,values=mapping[text]
    case(text,("angle" if cap=="condition" else "write") if agree else "disagree",cap,values,
         mode="speech",preview_staged=True,alternatives=[{"text":text,"logprob":-1},{"text":alt,"logprob":-2}])
case(valid[0][0],"none",mode="speech",final=False)
case(valid[0][0],"none",mode="speech",pending={"token":"unrelated"})
case(valid[0][0],"rank",mode="readings",rank_only=True,alternatives=[{"text":valid[0][0],"logprob":-1}])

no_fields=("options","chosen_text","allow_default","steps","intents")
def exact(host,q,r,w,cap,vals):
    if (r.get("interface"),r.get("id"),r.get("context_revision"))!=(1,q["id"],56):
        return "incorrect reply identity"
    if (w=="write" and host!="rc16") or (w=="angle" and host=="legacy") or (w=="rank" and host!="rc16"):
        w="newer"
    if w=="regular":
        expr="deg(car.tmi.roll) < 15" if host!="legacy" and q["context"]["orientation_condition_convention_v1"]=="tminterface" else "deg(car.roll) < 15"
        cap="condition"
        vals={"expr":expr}
        w="write"
    if w in ("write","angle"):
        if r.get("kind")!="program" or r.get("steps")!=[{"capability":"setup."+cap,"args":vals}]:
            return f"expected exact {cap} {vals}"
    elif w=="control":
        if r.get("kind")!="program" or len(r.get("steps",[]))!=1:
            return "existing action lost"
    elif w=="none" or w=="rank":
        if r.get("kind")!="none" or any(r.get(k) for k in no_fields):
            return "expected no action in a non-execution mode"
    elif w=="no-write":
        if any(r.get(k) for k in no_fields):
            return "unexpected action from ambiguous/read-only phrasing"
    else:
        if r.get("kind")!="refuse" or any(r.get(k) for k in no_fields):
            return f"expected {w} refusal only"
        if q.get("preview_staged") and r.get("restore_preview") is not True:
            return "did not restore staged preview"
        if w=="newer" and "needs a newer ForeverTAS" not in r.get("reason",""):
            return "did not give the older-host explanation"
        if w in ("invalid","disagree") and r.get("status_hint")!=w:
            return f"expected {w} status"
        if w=="mixed" and "its own command" not in r.get("reason",""):
            return "mixed request not explicitly refused"
    return None

payload="".join(json.dumps(q)+"\n" for q,*_ in tests)
if args.save:
    args.save.mkdir(exist_ok=True,parents=True)
    (args.save/"requests.jsonl").write_text(payload)
mismatches=0
for host,catalog in [("legacy",args.legacy),("rc15",args.rc15),("rc16",args.rc16)]:
    raw=subprocess.check_output(["node",str(runner),str(args.wasm),str(catalog)],text=True,input=payload)
    init,*replies=list(map(json.loads,raw.splitlines()))
    assert init=={"ok":True} and len(replies)==len(tests)
    failures=[]
    for (q,w,cap,vals),r in zip(tests,replies,strict=True):
        if error:=exact(host,q,r,w,cap,vals):
            failures.append({"request":q,"error":error,"answer":r})
    mismatches+=len(failures)
    print(f"{host}: {len(tests)-len(failures)}/{len(tests)} exact ({len(failures)} mismatches)")
    for f in failures[:6]:
        print(f["request"]["transcript"],f["request"]["mode"],f["error"],f["answer"].get("reason",""))
    if args.save:
        (args.save/f"{host}.jsonl").write_text(raw)
        (args.save/f"{host}-failures.json").write_text(json.dumps(failures,indent=2)+"\n")
assert bool(mismatches)==args.red,mismatches
