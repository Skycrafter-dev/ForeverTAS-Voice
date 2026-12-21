#!/usr/bin/env python3
"""Resolve typed timeline, modifier and search requests without dropping scope."""
import json
import subprocess
import sys
from pathlib import Path

wasm, caps, dest = sys.argv[1:4]
cases = [
    ('My playhead should be two ticks earlier than right now.', 'viewer.step', {'integer': -2}),
    ('Go three game ticks earlier.', 'viewer.step', {'integer': -3}),
    ('Go back two more game ticks on my replay.', 'viewer.step', {'integer': -2}),
    ('Move my time two ticks backward again.', 'viewer.step', {'integer': -2}),
    ('I want my run back by only two ticks.', 'viewer.step', {'integer': -2}),
    ('Move my playhead five ticks forward.', 'viewer.step', {'integer': 5}),
    ('Set playback to 0.5 times normal.', 'viewer.speed', {'rate': 0.5}),
    ('Set replay speed to 1.5 times normal speed.', 'viewer.speed', {'rate': 1.5}),
    ('Swap the pass order so pass number two runs before pass number one.', 'passes.move', {'integer': 2, 'argument': '1'}),
    ('My third pass should be the first one.', 'passes.move', {'integer': 3, 'argument': '1'}),
    ('Change my pass order to have number three in front.', 'passes.move', {'integer': 3, 'argument': '1'}),
    ('Put my pass number three back on top of the list.', 'passes.move', {'integer': 3, 'argument': '1'}),
    ('I want the third input pass to run in position one.', 'passes.move', {'integer': 3, 'argument': '1'}),
    ('I need one more copy of my second pass.', 'passes.duplicate', {'integer': 2}),
    ('Make my pass two be there twice with the same settings.', 'passes.duplicate', {'integer': 2}),
    ('Duplicate my second input pass again.', 'passes.duplicate', {'integer': 2}),
    ('I want another of my pass number two.', 'passes.duplicate', {'integer': 2}),
    ('My second pass should be at its default settings.', 'passes.reset', {'integer': 2}),
    ('I want my pass number two as it was by default.', 'passes.reset', {'integer': 2}),
    ('Set my pass two back to stock.', 'passes.reset', {'integer': 2}),
    ('Change passes 2 through 4 to be disabled.', 'passes.set_range', {'integer': 2, 'argument': 'off:4'}),
    ('My second, third and fourth pass should all be off.', 'passes.set_range', {'integer': 2, 'argument': 'off:4'}),
    ('Set my passes back to disabled from number 2 to number 4.', 'passes.set_range', {'integer': 2, 'argument': 'off:4'}),
    ('Read me the inputs in the one-to-two-second stretch.', 'tas.inputs_between', {'integer': 1000, 'argument': '2000'}),
    ('I want to start steering left at 1.20 seconds.', 'tas.add_input', {'argument': '1.20 press left'}),
    ('My steer at 1.2 seconds should be 18000.', 'tas.change_input', {'integer': 1200, 'argument': 'steer:18000'}),
    ('Put my steer back to 18000 at one point two seconds.', 'tas.change_input', {'integer': 1200, 'argument': 'steer:18000'}),
    ('My inputs between 1 and 2 seconds should be removed.', 'tas.delete_inputs_between', {'integer': 1000, 'argument': '2000'}),
    ('Change the input script to have no inputs between one and two seconds.', 'tas.delete_inputs_between', {'integer': 1000, 'argument': '2000'}),
    ('Make my inputs empty between one second and two seconds.', 'tas.delete_inputs_between', {'integer': 1000, 'argument': '2000'}),
    ('What results are saved in History?', 'history.list', {}),
    ('Give this History result its own tab.', 'history.open_copy', {}),
    ('Take me into the second TAS on this map.', 'tas.open', {'integer': 2}),
    ('Load number two from my TAS list.', 'tas.open', {'integer': 2}),
    ('What’s the car doing right here?', 'viewer.telemetry', {}),
    ('Read the telemetry at the current tick.', 'viewer.telemetry', {}),
    ('End my manual driving session.', 'viewer.drive_stop', {}),
    ('I don’t need that base evaluation, cancel it.', 'search.cancel_evaluation', {}),
    ('Call off the base-only evaluation.', 'search.cancel_evaluation', {}),
    ('Only my CPU should be searching.', 'search.use_cpu', {}),
    ('Give me fresh pass seeds whenever I start.', 'search.randomize_seeds', {'integer': 1}),
    ('Shuffle the seed each time the search launches.', 'search.randomize_seeds', {'integer': 1}),
    ('My search should not restart by itself.', 'search.restarts_off', {}),
    ('Change my automatic restarts to be off.', 'search.restarts_off', {}),
    ('I want my auto restart back to disabled.', 'search.restarts_off', {}),
    ('It should just keep going without auto restarts.', 'search.restarts_off', {}),
    ('My search should use six CPU workers, not four.', 'settings.cpu_workers', {'integer': 6}),
    ('It should be six cores that are used for my CPU search.', 'settings.cpu_workers', {'integer': 6}),
    ('Take my whiteboard marks out of view.', 'map.drawings_visible', {'integer': 0}),
    ('My drawings should not be visible on the map.', 'map.drawings_visible', {'integer': 0}),
    ('Put my whiteboard marks back to hidden.', 'map.drawings_visible', {'integer': 0}),
    ('I want to not see my drawings for now.', 'map.drawings_visible', {'integer': 0}),
    ('My second, fourth and fifth pass should all be off.', None, {}),
    ('Swap the pass order so pass number four runs before pass number one.', None, {}),
    ('Swap the order so number two runs before number one.', None, {}),
    ('Go forward two ticks earlier.', None, {}),
    ('My inputs between 1 and 2 seconds?', None, {}),
    ('I want to start steering left at 1.207 seconds.', None, {}),
    ('Open sharing for the highlighted History result.', None, {}),
    ('No autorestarts this time.', None, {}),
    ('Turn the map drawings off for a minute.', None, {}),
    ('Go three game ticks earlier, then read the telemetry at the current tick.',
     ['viewer.step', 'viewer.telemetry'], [{'integer': -3}, {}]),
    ('Set playback to 0.5 times normal, then go back two more game ticks on my replay.',
     ['viewer.speed', 'viewer.step'], [{'rate': 0.5}, {'integer': -2}]),
    # The host cannot transact this pair of configuration changes yet.
    # Ask instead of applying the first clause and silently losing the second.
    ('Change passes 2 through 4 to be disabled and then set the restart limit to one thousand attempts.',
     None, {}),
    ('Make my inputs empty between 1 and 2 seconds, then do it again tomorrow.', None, {}),
]
probes = []
for number, (text, want, args) in enumerate(cases):
    for mode in ("typed", "speech"):
        q = dict(id=f"{number}-{mode}", context_revision=number + 1, interface=1, transcript=text,
                 mode=mode, final=True, context={})
        if mode == "speech":
            q.update(native_final=True, confidence=-1, stable=True)
        probes.append((q, want, args))
raw = subprocess.run(["node", "tools/run-module.js", wasm, caps], check=True, text=True, capture_output=True,
                     input="".join(json.dumps(q) + "\n" for q, _, _ in probes))
results = [json.loads(line) for line in raw.stdout.splitlines()]
assert results.pop(0).get("ok") and len(results) == len(probes)
report = []
for (q, want, args), got in zip(probes, results):
    steps = got.get("steps", [])
    if want is None:
        exact = got["kind"] not in ("program", "apply") and not steps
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
