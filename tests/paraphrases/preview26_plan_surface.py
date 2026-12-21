#!/usr/bin/env python3
"""Test editing, display settings, and explicit launch semantics."""
import json
import subprocess
import sys
from pathlib import Path

wasm, caps, dest = sys.argv[1:4]
cases = [
    ('Can you get my History pane back?', 'app.show_panel', {'argument': 'history'}),
    ('My History panel should be visible.', 'app.show_panel', {'argument': 'history'}),
    ('Change my History panel to be open.', 'app.show_panel', {'argument': 'history'}),
    ('I want to have History open again.', 'app.show_panel', {'argument': 'history'}),
    ('Pull back to the far camera preset.', 'viewer.camera', {'integer': 1}),
    ('My camera should be the far one.', 'viewer.camera', {'integer': 1}),
    ('Get the comparison ghost off the track.', 'replay.remove_comparison', {}),
    ('Take out the replay I was comparing against.', 'replay.remove_comparison', {}),
    ('Let me choose the game Packs directory.', 'settings.packs_picker', {}),
    ('Open the folder picker for Trackmania Packs.', 'settings.packs_picker', {}),
    ('Use a stationary highlight instead of the moving cursor.', 'settings.cue_mode', {'integer': 1}),
    ('Switch to still highlights for the action cue.', 'settings.cue_mode', {'integer': 1}),
    ('Save the winning inputs with the label finish run.', 'results.export', {'argument': 'finish run'}),
    ('Export my top input script under the name finish run.', 'results.export', {'argument': 'finish run'}),
    ('What does adaptive escalation actually do?', 'app.explain', {'argument': 'adaptive escalation'}),
    ('Can you tell me what adaptive escalation means here?', 'app.explain', {'argument': 'adaptive escalation'}),
    ('Describe how this track is laid out.', 'map.inspect_layout', {}),
    ('Can you give me an overview of the course?', 'map.inspect_layout', {}),
    ('Let’s see it run.', 'viewer.play', {}),
    ('Okay, call off the search.', 'search.stop', {}),
    ('Are we still searching or not?', 'search.status', {}),
    ('What else is open in this session?', 'tabs.list', {}),
    ('Can I get a fresh tab?', 'tabs.new', {}),
    ('Undo the change you just made.', 'app.undo_voice_edit', {}),
    ('Put back the voice edit I just undid.', 'app.redo_voice_edit', {}),
    ('Tell me about this track’s checkpoints.', 'map.checkpoints', {}),
    ('All set, start looking for improvements.', 'search.start', {}),
    ('Change pass number two to be off.', 'passes.set_one', {'integer': 2, 'argument': 'off'}),
    ('I want my second input pass to not run.', 'passes.set_one', {'integer': 2, 'argument': 'off'}),
    ('Can you put my pass two back to disabled?', 'passes.set_one', {'integer': 2, 'argument': 'off'}),
    ('My passes that modify brake inputs should be disabled.', 'passes.disable', {'argument': 'brake', 'predicate': [2, 1]}),
    ('My passes that modify steering inputs should be turned on.', 'passes.enable', {'argument': 'steering', 'predicate': [0, 1]}),
    ('Drop pass 2 entirely, not just disable it.', 'passes.remove', {'integer': 2}),
    ('My inputs after 2 seconds should be 0.2 seconds later.', 'tas.shift_inputs_after', {'integer': 2000, 'argument': '200'}),
    ('Change my inputs after two seconds to be a fifth of a second later.', 'tas.shift_inputs_after', {'integer': 2000, 'argument': '200'}),
    ('I want every input after two seconds to happen 0.2 seconds later again.', 'tas.shift_inputs_after', {'integer': 2000, 'argument': '200'}),
    ('Keep through 5.0, remove all later inputs.', 'tas.delete_inputs_after', {'integer': 5000}),
    ('Put my base script back one revision.', 'tas.undo_base', {}),
    ('My search should restart when my best gets to 12.5.', 'search.restart_on_goal', {'argument': '12.5\x1f'}),
    ('I want my restart back at a best score of 12.50.', 'search.restart_on_goal', {'argument': '12.50\x1f'}),
    ('It should restart again if my best reaches twelve and a half.', 'search.restart_on_goal', {'argument': '12.5\x1f'}),
    ('Leave acceleration alone; switch off the brake-changing passes.', None, {}),
    ('Do not remove the comparison car.', None, {}),
    ('Let me choose the game Packs directory and upload the files.', None, {}),
    ('Change the input shift to 0.205 seconds.', None, {}),
    ('Select the far camera preset in a different application.', None, {}),
    ('Go to checkpoint time, modify inputs from half a second to checkpoint pickup, maximize speed with Y at least 82, start Basic bruteforce on optimized CPU, and ping me if it gets two kph above base or after 5000 attempts.', 'search.apply_plan', {'checkpoint': {'kind': 0, 'number': 0}, 'modification_start_ms': 500, 'minimum_world_y': 82, 'improvement_kph': 2, 'attempts_limit': '5000'}),
    ('Go to checkpoint time, modify inputs from half a second to checkpoint pickup, maximize speed with Y at least 82, run bruteforce using optimized CPU, and ping me if it gets two kph above base or after 5000 attempts.', 'search.apply_plan', {'checkpoint': {'kind': 0, 'number': 0}, 'modification_start_ms': 500, 'minimum_world_y': 82, 'improvement_kph': 2, 'attempts_limit': '5000'}),
    ('Go to checkpoint time, modify inputs from half a second to checkpoint pickup, maximize speed with Y at least 82, start on optimized CPU, and ping me if it gets two kph above base or after 5000 attempts.', None, {}),
    ('Go to checkpoint time, modify inputs from half a second to checkpoint pickup, maximize speed with Y at least 82, start tree search on optimized CPU, and ping me if it gets two kph above base or after 5000 attempts.', None, {}),
    ('Go to checkpoint time, modify inputs from half a second to checkpoint pickup, maximize speed with Y at least 82, start Basic bruteforce on GPU, and ping me if it gets two kph above base or after 5000 attempts.', None, {}),
    ('Do not go to checkpoint time, modify inputs from half a second to checkpoint pickup, maximize speed with Y at least 82, start Basic bruteforce on optimized CPU, and ping me if it gets two kph above base or after 5000 attempts.', None, {}),
    ('At checkpoint time, use an input window from half a second to the pickup. Max speed, Y at least eighty-two, optimized CPU. Tell me at base plus two kph or five thousand attempts.', None, {}),
]
probes = []
for number, (text, want, args) in enumerate(cases):
    for mode in ("typed", "speech"):
        q = dict(id=f"{number}-{mode}", context_revision=number + 1, interface=1, transcript=text,
                 mode=mode, final=True, context={})
        if mode == "speech":
            q.update(native_final=True, confidence=-1, stable=True)
        probes.append((q, want, args))
whole, _, args = next(c for c in cases if c[1]=="search.apply_plan" and "start Basic bruteforce" in c[0])
lead = whole.partition("start Basic bruteforce")[0]
def spoken_gate(label, text, want, expected_args=None, **kw):
    q = dict(id=label, context_revision=121+len(probes), interface=1, transcript=text,
             mode="speech", final=True, context={}, native_final=True, confidence=-1,
             stable=True, **kw)
    probes.append((q, want, expected_args or {}))

def alternatives(*texts):
    return [dict(text=text, logprob=-1-i) for i,text in enumerate(texts)]

spoken_gate("same-strategy", whole, "search.apply_plan", args,
            alternatives=alternatives(whole,whole.replace("start Basic","run Basic")))
spoken_gate("missing-strategy-reading", whole, "reject-and-restore",
            alternatives=alternatives(whole,whole.replace("start Basic bruteforce","start the search")),
            preview_staged=True)
spoken_gate("different-world-y", whole, "reject-and-restore",
            alternatives=alternatives(whole,whole.replace("least 82","least 83")), preview_staged=True)
spot = dict(checkpoint={"kind":0,"number":0}, modification_start_ms=500,
            maximum_speed=False, minimum_world_y=None, optimized_cpu=False)
spoken_gate("partial-before-strategy", lead[:-2], "prefix", spot)
probes[-1][0]["final"] = False
spoken_gate("partial-strategy-and-device", lead+"start Basic bruteforce on optimized CPU and ping me",
            "prefix",{**spot, "maximum_speed":True,"minimum_world_y":82,"optimized_cpu":True})
probes[-1][0]["final"] = False

device_cases = [
    ("Enable GPU search.", {"local_gpu_choices_v1":["cuda"]}, "search.set_backend", {"argument":"cuda"}),
    ("Enable the GPU for the search.", {"local_gpu_choices_v1":["hip"]}, "search.set_backend", {"argument":"hip"}),
    ("Use the graphics card to search.", {"local_gpu_choices_v1":["hip"]}, "search.set_backend", {"argument":"hip"}),
    ("Move my search to the graphics card.", {"local_gpu_choices_v1":["cuda","hip"],"selected_local_gpu_v1":"hip"},
     "search.set_backend", {"argument":"hip"}),
    ("Enable the GPU for the search.", {"local_gpu_choices_v1":["cuda","hip"]}, None, {}),
    ("Enable the GPU for the search.", {"local_gpu_choices_v1":[]}, None, {}),
    ("Use GPU brute force.", {"local_gpu_choices_v1":["hip"]}, None, {}),
    ("Use GPU bruteforce.", {"local_gpu_choices_v1":["hip"]}, None, {}),
    ("Enable GPU bruteforce.", {"local_gpu_choices_v1":["cuda"]}, None, {}),
    ("Show GPU controls.", {"local_gpu_choices_v1":["cuda"]}, None, {}),
    ("Do not enable GPU search.", {"local_gpu_choices_v1":["cuda"]}, None, {}),
    ("Can I start GPU search?", {"local_gpu_choices_v1":["cuda"]}, None, {}),
    ("Can I delete this tab?", {}, None, {}),
]
for k,(text,ctx,want,args) in enumerate(device_cases):
    for mode in ("typed","speech"):
        q=dict(id=f"device-{k}-{mode}",context_revision=151+k,interface=1,
               transcript=text,mode=mode,final=True,context=ctx)
        if mode=="speech":q.update(native_final=True,confidence=-1,stable=True)
        probes.append((q,want,args))

raw = subprocess.run(["node", "tools/run-module.js", wasm, caps], check=True, text=True, capture_output=True,
                     input="".join(json.dumps(q) + "\n" for q, _, _ in probes))
results = [json.loads(line) for line in raw.stdout.splitlines()]
assert results.pop(0).get("ok") and len(results) == len(probes)
report = []
for (q, want, args), got in zip(probes, results):
    steps = got.get("steps", [])
    if want is None:
        exact = got["kind"] not in ("program", "apply") and not steps
    elif want=="reject-and-restore":
        exact = not steps and got.get("status_hint")=="disagree" and got.get("restore_preview") is True
    elif want=="prefix":
        exact = not steps and got.get("prefix")==args
    elif isinstance(want, list):
        exact = ([s["capability"] for s in steps] == want
                 and all(all(s["args"].get(k) == v for k, v in arg.items())
                         for s, arg in zip(steps, args)))
    else:
        exact = (len(steps) == 1 and steps[0]["capability"] == want
                 and all(steps[0]["args"].get(k) == v for k, v in args.items()))
    report.append(dict(request=q, capability=want, args=args, exact=exact, got=got))

Path(dest).write_text("".join(json.dumps(row) + "\n" for row in report))
failures = [row for row in report if not row["exact"]]
for row in failures:
    print("MISMATCH", row["request"]["mode"], row["request"]["transcript"], row["got"].get("steps", row["got"]["kind"]))
print(f"{len(report)-len(failures)}/{len(report)} exact disambiguation assertions")
sys.exit(bool(failures))
