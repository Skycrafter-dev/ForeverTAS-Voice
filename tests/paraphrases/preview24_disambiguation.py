#!/usr/bin/env python3
"""Contrast selection vs mutation, and a named factor vs its reference speed."""
import json
import subprocess
import sys
from pathlib import Path

wasm, caps, dest = sys.argv[1:4]
cases = [
    ("Change my selected run to be the base run.", "viewer.select_run", {"argument": "base"}),
    ("Set my selected run to the base run.", "viewer.select_run", {"argument": "base"}),
    ("Select the base run.", "viewer.select_run", {"argument": "base"}),
    ("Show the comparison run.", "viewer.select_run", {"argument": "comparison"}),
    ("Make the selected history result the base.", "history.keep_selected", {}),
    ("Use the selected history result as the base.", "history.keep_selected", {}),
    ("Change my current tab to be the one called speed test.", "tabs.focus_name", {"argument": "speed test"}),
    ("Set the active tab to the tab named practice.", "tabs.focus_name", {"argument": "practice"}),
    ("Switch to the speed test tab.", "tabs.focus_name", {"argument": "speed test"}),
    ("Change my current tab name to be speed test.", "tabs.rename", {"argument": "speed test"}),
    ("Set the active tab's name to Practice Run.", "tabs.rename", {"argument": "practice run"}),
    ("Rename this tab to Be Ready.", "tabs.rename", {"argument": "be ready"}),
    ("Change my current tab name to be Be Ready.", "tabs.rename", {"argument": "be ready"}),
    ("I want it to play again at half the normal speed.", "viewer.speed", {"rate": 0.5}),
    ("Play the replay at half of normal speed.", "viewer.speed", {"rate": 0.5}),
    ("Play again at a quarter of the normal speed.", "viewer.speed", {"rate": 0.25}),
    ("Play it at normal speed.", "viewer.speed", {"rate": 1}),
    ("Play at 2x.", "viewer.speed", {"rate": 2}),
    ("Select the base car instead of the winner.", "viewer.select_run", {"argument": "base"}),
    ("Switch the displayed run back to base.", "viewer.select_run", {"argument": "base"}),
    ("My displayed car should be the base.", "viewer.select_run", {"argument": "base"}),
    ("Go back to showing my base car in the viewer.", "viewer.select_run", {"argument": "base"}),
    ("I want the car I see to be my Base again.", "viewer.select_run", {"argument": "base"}),
    ("Put me on my tab named speed test again.", "tabs.focus_name", {"argument": "speed test"}),
    ("Find my tab called speed test and focus it.", "tabs.focus_name", {"argument": "speed test"}),
    ("Go back to the tab named speed test.", "tabs.focus_name", {"argument": "speed test"}),
    ("I want my speed test tab to be active.", "tabs.focus_name", {"argument": "speed test"}),
    ("Go back to my speed test tab.", "tabs.focus_name", {"argument": "speed test"}),
    ("I want late brake on this tab’s label.", "tabs.rename", {"argument": "late brake"}),
    ("My tab should be called speed test.", "tabs.rename", {"argument": "speed test"}),
    ("Put my tab name back to speed test.", "tabs.rename", {"argument": "speed test"}),
    ("I want the name of this tab to be speed test.", "tabs.rename", {"argument": "speed test"}),
    ("Pick the first row in History.", "history.select", {"integer": 1}),
    ("My selected History result should be number two.", "history.select", {"integer": 2}),
    ("Change my History selection to be the second result.", "history.select", {"integer": 2}),
    ("Go back to my second saved History row.", "history.select", {"integer": 2}),
    ("I want my History result 2 to be selected again.", "history.select", {"integer": 2}),
    ("Restore the settings from this selected History row.", "history.use_setup", {}),
    ("My setup should be the one of this selected History result.", "history.use_setup", {}),
    ("Change my search setup back to the one saved on this History row.", "history.use_setup", {}),
    ("I want the setup from my selected History run to be the current one.", "history.use_setup", {}),
    ("Set the restart limit to one thousand attempts.", "search.restart_after_attempts", {"integer": 1000}),
    ("Each search restart should get a thousand iterations.", "search.restart_after_attempts", {"integer": 1000}),
    ("My search should restart after two thousand attempts.", "search.restart_after_attempts", {"integer": 2000}),
    ("Put the restart back at two thousand tries.", "search.restart_after_attempts", {"integer": 2000}),
    ("I want a fresh restart once my search has done 2000 attempts.", "search.restart_after_attempts", {"integer": 2000}),
    ("If the best hasn’t improved for two minutes, restart.", "search.restart_on_stall", {"integer": 120}),
    ("My search should restart if there is no improvement for ninety seconds.", "search.restart_on_stall", {"integer": 90}),
    ("Change my stall restart to be one minute and a half.", "search.restart_on_stall", {"integer": 90}),
    ("Put the no-improvement restart back at 90 seconds.", "search.restart_on_stall", {"integer": 90}),
    ("I want it to restart after my best did not improve for a minute and a half.", "search.restart_on_stall", {"integer": 90}),
    ("Restart the search every two minutes.", "search.restart_every", {"integer": 120}),
    ("Change my stall restart to be seven seconds.", None, {}),
    ("Set the restart limit to zero attempts.", None, {}),
    ("No autorestarts this time.", None, {}),
    ("Could you go back to the previous tab?", "tabs.previous", {}),
    ("Could you go back to the last tab, cheers?", "tabs.previous", {}),
    ("Change my current tab to speed test.", None, {}),
    ("Change my selected run to be the base run, or make it the comparison run.", None, {}),
    ("Don't change my selected run to be the base run.", None, {}),
    ("Change my current tab to be the one called speed test, or rename it.", None, {}),
    ("Don't change my current tab name to be speed test.", None, {}),
    ("I was going to play the replay at half of normal speed.", None, {}),
    ("Play at half the normal speed or at a quarter of it.", None, {}),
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
