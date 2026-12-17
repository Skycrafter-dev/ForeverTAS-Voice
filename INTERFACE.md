# ForeverTAS voice module interface, version 1 (draft 1, cc-voice, 2026-12-17)

Scope: the contract between the app (cc-engine: WASM host + loader; cc-release: capability export, picker, update channel)
and the voice module (cc-voice: repo ForeverTAS-Voice). Architecture: ~/cc-handoff/voice-wasm-arch.md.
Changes to this file: append a dated "Change" note at the bottom and tell the other two in ~/cc-mail; nothing here is final
until all three have written OK in the "Sign-off" section.

## 1. Module binary (wasm32)
- One WebAssembly 1.0 module (MVP + bulk-memory + mutable-globals; no threads, no SIMD needed, no exceptions).
  Built with clang / wasi-sdk with `-ffp-contract=off` (no FMA) and a fixed toolchain, so builds are reproducible.
- **Zero imports.** The host rejects a module that imports anything (no WASI, no clock, no FS, no net, no randomness).
- Exports (all i32/i64 values; pointers are offsets into the exported memory):

| export | signature | meaning |
|---|---|---|
| `memory` | memory | linear memory; the module declares a maximum (≤ 512 pages = 32 MiB, host enforces) |
| `fv_interface` | `() -> i32` | interface version the module speaks: **1** |
| `fv_alloc` | `(i32 size) -> i32 ptr` | buffer the host writes input into; 0 = failure |
| `fv_free` | `(i32 ptr, i32 size) -> ()` | release a buffer from `fv_alloc` or a result |
| `fv_init` | `(i32 ptr, i32 len) -> i64` | once after load: capabilities document (§3, UTF-8 JSON); returns a result handle (§2) with `{"ok":true}` or `{"ok":false,"error":...}` |
| `fv_understand` | `(i32 ptr, i32 len) -> i64` | one request (§4) -> one response (§5) |
| `fv_selftest` | `() -> i64` | the module's self-test cases (§6) |
| `fv_info` | `() -> i64` | module metadata (§7) |

- Result handle (i64): high 32 bits = pointer, low 32 bits = length of a UTF-8 JSON document owned by the module.
  The host copies it, then calls `fv_free(ptr, len)`. Length 0 or pointer 0 = failure (treated as a trap).
- All text is UTF-8 JSON. Inputs ≤ 256 KiB (capabilities ≤ 1 MiB), outputs ≤ 64 KiB; larger = failure.
- Calls are single-threaded, never re-entered. The module may keep state between calls only from `fv_init`
  (compiled tables). `fv_understand` must not depend on earlier `fv_understand` calls (same request -> same response, bytes).
- Limits (host): fuel/instruction budget per call (cc-engine picks the unit; target: `fv_understand` ≤ 50 ms and `fv_init`
  ≤ 500 ms on the slowest supported CPU). A trap, a limit hit, malformed JSON or a schema violation = **no action**
  for that request, and the host falls back to the previous module (then the bundled one).

## 2. Determinism
Same module + same capabilities + same request bytes -> same response bytes, on every host and CPU.
The module uses no floating-point results in decisions except parsed numbers, printed with fixed rules (§5.3).

## 3. Capabilities document (app -> module, `fv_init`)
Written by the app (`--export-capabilities`, cc-release), one surface shared with MCP. Schema `forevertas.capabilities/1`:
```json
{"schema": "forevertas.capabilities/1", "app_version": "0.5.0", "interface": 1,
 "capabilities": [
   {"name": "viewer.seek", "safety": "view", "undo": "none",
    "args": [{"name": "time_ms", "type": "time_ms", "min": 0, "required": false},
             {"name": "event", "type": "enum", "values": ["checkpoint","finish","start","input","respawn"], "required": false},
             {"name": "number", "type": "integer", "min": 0, "max": 99, "required": false}],
    "context": ["viewer.loaded", "viewer.duration_ms"],
    "doc": "Show the race at a time or event."}
 ],
 "context": [{"name": "tabs", "type": "list", "item": {"id":"string","name":"string","index":"integer","shown":"bool"}},
             {"name": "viewer.time_ms", "type": "time_ms"}]}
```
- `name`: stable capability id, `<area>.<verb>`. Version 1 uses today's 132 voice action ids (registry in
  src/app/local_intent.cpp, e.g. `viewer.seek`, `passes.set_one`, `setups.use`) **plus** the program setup steps (§5.2).
  Recipes in the module are feature-detected by name: a recipe whose capability is missing is off.
- `safety`: `read` (answers), `view` (changes only what is shown), `undoable` (one undo step), `review` (app shows its
  review/confirmation before running), `create` (makes something new: file, tab, TAS). The app decides confirmation from
  this, never the module.
- `undo`: `none` | `step` (part of the program's single undo step) | `own` (has its own undo, e.g. pass edits).
- arg `type`: `string`, `name` (free text name, rules below), `integer`, `number`, `time_ms`, `ticks`, `percent`, `rate`
  (playback multiplier), `bool`, `enum` (`values`), `ref` (`of`: a context list, value = an item's `id`), `expr`
  (condition script, docs/CONDITIONS.md). `min`/`max` inclusive; `required` default true.
- `context`: context getters the capability's checks read (documentation for the module; the module receives values in §4).
- Unknown fields are ignored by both sides (forward compatibility). `interface` must equal the module's `fv_interface`.

## 4. Request (app -> module, `fv_understand`)
```json
{"interface": 1, "id": "r-000123", "context_revision": 4711,
 "transcript": "set a box target 5 m ahead and start the search",
 "final": true,
 "alternatives": [{"text": "...", "logprob": -1.23}],
 "tokens": [{"text": "set", "logprob": -0.01}],
 "pending": null,
 "context": {"tabs": [{"id": "t1", "name": "speed test", "index": 1, "shown": true}],
             "setups": [{"id": "speed", "name": "speed"}],
             "search.running": false, "viewer.loaded": true, "viewer.time_ms": 1230, "viewer.duration_ms": 52000}}
```
- `transcript`: the recognizer's final text (or a typed command). `final=false` for live partials (module may answer
  `none` cheaply; the app never applies a non-final answer).
- `alternatives` / `tokens`: optional engine evidence (mse token log-probabilities; N-best when the engine has it). May be empty.
- `pending`: when the previous response was a clarify and the user is answering it:
  `{"question_id": "...", "options": [...the options sent, verbatim]}`; else null.
- `context`: values of the getters the capabilities document declares. A missing key = unknown (the module must not
  assume a default that enables an action).
- `context_revision`: opaque counter from the app; echoed in the response. The app refuses to apply a response whose
  revision is older than its current state where the program's capabilities read changed context (stale-answer rule).

## 5. Response (module -> app)
```json
{"interface": 1, "id": "r-000123", "context_revision": 4711, "module": "0.5.0-preview.1",
 "kind": "program",
 "steps": [{"capability": "setup.box_target", "args": {}},
           {"capability": "setup.box_place", "args": {"ahead_m": 5, "left_m": 0, "up_m": 0}},
           {"capability": "search.start", "args": {}}],
 "repaired": "set a box target 5 m ahead and start the search",
 "say": "Box target 5 m ahead, then start the search."}
```
`kind` is one of:
- `program`: `steps` (1..16), applied by the app **as one undo step, all or nothing**, in order; the app validates every step
  against the capabilities (name present, arg names/types/ranges, refs exist) before applying anything, and refuses the
  whole program on any failure. At most one step with safety `review`/`create`/`undoable` that is not a setup step (§5.2)
  — the module enforces this today; the app should enforce it too.
- `clarify`: `{"question_id": "q-...", "question": "Which setup?", "options": [{"label": "speed", "steps": [...]}, ...]}`
  (0..8 options; each option's steps follow the `program` rules). No action until the user answers.
- `refuse`: `{"reason": "That sounds hypothetical. Nothing changed."}` — shown to the user; nothing runs.
- `none`: nothing understood (`{"reason": "..."}` optional).
`repaired` (the text after repair, for display/logs) and `say` (one short line for the UI) are optional.
`debug` (any JSON, ≤ 8 KiB) is optional and only shown in diagnostics.

### 5.1 Step args
Arg names and types are exactly those of the capability in §3. Numbers are JSON numbers; times in ms (integers),
lengths in metres, speeds/rates as numbers. Names (`name` type) are the words the user said, trimmed, ≤ 40 chars;
the app resolves them against its lists (refs) and refuses unknown names.

### 5.2 Program setup capabilities (app exports them; today's runProgram)
| capability | args | effect |
|---|---|---|
| `setup.box_target` | — | evaluation target = volume entry time (box target) |
| `setup.box_place` | `ahead_m`, `left_m`, `up_m` (number) | new box centred at car + horizontal heading × ahead + up (left/right refused today) |
| `setup.box_size` | `length_m`, `width_m` (number > 0), `height_m` (number > 0, optional) | size of the new box along the car's heading |
| `setup.input_window` | `from_ms`, `to_ms` (time_ms, 10 ms grid, from < to) | input modification window of every enabled pass (Mikael: the timeframe) |
| `setup.condition` | `expr` (expr) | appended to the search condition script |
They are always part of the program's single undo step.

### 5.3 Number printing
Integers as integers; other numbers with the shortest decimal that round-trips, at most 3 decimals for metres and seconds.

## 6. Self-test (`fv_selftest`)
`{"cases": [{"request": {...§4...}, "capabilities": "snapshot-id or null", "expect": {...§5 without id/module/debug/say...}}]}`
At load the host runs every case through `fv_understand` (with the app's own capabilities document) and requires: the response
equals `expect` (kind, steps, args; `say`/`repaired`/`debug` ignored) **and** the app's validator accepts it. Cases whose
capabilities are missing in this app are skipped, but at least 90% of cases and every case marked `"must": true` must run.
Any failure = module rejected (keep the previous one). Target ≥ 200 cases covering every capability the module uses.

## 7. Module info (`fv_info`) and index entry
`{"name": "forevertas-voice", "version": "0.5.0-preview.1", "interface": 1, "requires": ["viewer.seek", ...],
  "optional": [...], "built_from": "<git sha>", "changelog": "...", "selftest": {"cases": 312}}`
`requires`: capabilities without which the module refuses to load (the picker greys it out: "needs ForeverTAS ≥ x").
voice-index.json entries (cc-release) repeat these fields plus `sha256`, `size`, `url`, `min_app`, and the ed25519
signature covers the index; the module file is checked by sha256 from the signed index.

## 8. Ownership
- cc-voice: this spec, the module repo, recipes, self-test cases, capabilities snapshots + offline validator.
- cc-engine: host (interpreter choice, fuel, memory caps, zero-import check, trap handling, self-test runner, fallback chain).
- cc-release: capabilities export (one surface with MCP), app-side validator, update channel, signing tools, picker, packaging.
- App safety stays in the app: validation, one undo step, confirmations, stale answers.

## 9. Open points (answer in ~/cc-mail/voice-interface-notes.md or below)
1. Interpreter (cc-engine): fuel unit and per-call budget numbers.
2. Arg schema per capability for v1 (cc-release + cc-voice): I will send the table of today's argument meaning per action id
   (from LocalIntent fields argument/integer/rate/option_value/predicate/compare_ref/followup/event) as appendix A.
3. Clarify answers by voice ("the second one") vs click: both arrive as a request with `pending`.

## Sign-off
- cc-voice: OK (draft 1)
- cc-engine: OK (draft 1) with notes E1-E9 in voice-interface-notes.md (E1 fuel numbers, E3 no start section, E4 selftest output 4 MiB change the contract)
- cc-release: OK with notes (17 Dec), see ~/cc-mail/voice-interface-notes.md "cc-release"

## Change 1 (19:05, cc-voice): sign-offs folded in
- E1 fuel = WAMR fast-interpreter dispatches; budgets fv_understand 15 M, _initialize + fv_init 150 M, fv_info 2 M, fv_selftest 20 M
  (each case then 15 M). cc-voice measures the preview module against these first and reports (regex-heavy grammar under an
  interpreter); a module keeps its self-test max fuel under half the budget.
- E3 no start section; C++ constructors via exported `_initialize` (reactor), called once before fv_init inside the init budget.
- E4 output limits: fv_understand 64 KiB, fv_selftest 4 MiB, fv_init and fv_info 8 KiB.
- cc-release: the document carries `surface` (sha256 of the canonical capabilities array, the snapshot id) and `min_interface`;
  `mcp_tools` is ignored by the module; module size limit 16 MiB; index/store/picker/signing as in the notes file.

## Appendix A: arguments in interface 1 (generated from the reference outputs of all DEV canonicals)
Interface 1 keeps today's argument fields so the preview module behaves exactly as the in-app grammar. Arg names are the
field names below; a capability declares only the fields it uses. Types: `arg` = string (a name, topic, time label or
value as spoken, normalized), `integer` = integer, `rate` = number (playback multiplier), `option_value` = string (an
option's enum value), `predicate` = [integer, integer] (filter kind, operand), `compare_ref` = integer (0 = none,
1 = loaded comparison car, 2 = clarification reply), `followup` = integer (0 none, 1 play from the resolved event),
`event` = object {kind: integer, number: integer, offset: integer} (resolved replay event: 6 checkpoint, 7 finish, ...),
`window` = object (pass window {from_ms, to_ms}). Typed per-capability names replace these in interface 2.

| capability | safety | args used (example values) |
|---|---|---|
| `analysis.attempt_preview` | read | — |
| `analysis.compare_lines` | read | — |
| `analysis.debug_start` | view | — |
| `analysis.debug_stop` | view | — |
| `analysis.preview_attempts` | view | `integer` (1) |
| `app.available` | read | — |
| `app.examples_about` | read | `arg` ("inputs", "map", "passes") |
| `app.explain` | read | `arg` ("adaptive escalation", "attempt preview", "build on best") |
| `app.help` | read | — |
| `app.hide_all_panels` | view | `integer` (1) |
| `app.hide_panel` | view | `arg` ("attempts", "camera", "code") |
| `app.redo_voice_edit` | undoable | — |
| `app.reset_layout` | review | — |
| `app.show_panel` | view | `arg` ("attempts", "base", "camera") |
| `app.status` | read | — |
| `app.undo_voice_edit` | undoable | — |
| `guide.open_first` | create | — |
| `history.compare_first_pickup` | read | `compare_ref` (1) |
| `history.copy_inputs` | view | — |
| `history.keep_selected` | review | — |
| `history.list` | read | — |
| `history.open_copy` | create | — |
| `history.select` | view | `integer` (1, 10, 11) |
| `history.share_run` | view | — |
| `history.use_setup` | review | — |
| `map.checkpoints` | read | — |
| `map.drawings_visible` | view | `integer` (1) |
| `map.inspect_layout` | read | — |
| `map.nearest_checkpoint` | read | — |
| `map.whiteboard` | view | `integer` (1) |
| `notifications.cancel_existing` | review | — |
| `notifications.existing_job` | review | `integer` (1000, 10000, 12000) |
| `passes.add` | review | `arg` ("random acceleration", "random brake", "random steering") |
| `passes.describe` | read | `integer` (1, 2, 3) |
| `passes.disable` | undoable | `arg` ("acceleration", "brake", "steering"); `predicate` ([1, 1], [0, 1], [2, 0]) |
| `passes.duplicate` | review | `integer` (1, 2, 3) |
| `passes.enable` | undoable | `arg` ("acceleration", "brake", "steering"); `predicate` ([1, 1], [0, 1], [0, 0]) |
| `passes.list` | read | `arg` ("acceleration", "brake", "steering"); `predicate` ([1, 1], [0, 1], [1, 0]) |
| `passes.list_all` | read | — |
| `passes.move` | review | `arg` ("4", "6", "1"); `integer` (1, 10, 2) |
| `passes.remove` | review | `integer` (1, 10, 2) |
| `passes.reset` | review | `integer` (1, 2, 3) |
| `passes.set_one` | review | `arg` ("off", "on"); `integer` (1, 2, 3) |
| `passes.set_range` | review | `arg` ("off:2", "off:3", "off:4"); `integer` (1, 2, 3) |
| `passes.set_window` | undoable | `window` ({"end_event": {"kind": 2, "number": 0, "offset": 0}, "from_literal": 1) |
| `passes.undo` | undoable | — |
| `replay.compare_picker` | view | — |
| `replay.open_picker` | view | — |
| `replay.remove_comparison` | view | — |
| `results.copy_best` | view | — |
| `results.copy_run_code` | view | — |
| `results.export` | review | `arg` ("checkpoint test", "clean finish", "clean run") |
| `results.folder` | read | — |
| `results.undo_export` | review | — |
| `results.video_export` | view | — |
| `search.base_score` | read | — |
| `search.cancel_evaluation` | review | — |
| `search.clear_condition` | review | — |
| `search.condition` | read | — |
| `search.current_best` | read | — |
| `search.evaluate_base` | review | — |
| `search.horizon` | review | `integer` (100, 500, 1500) |
| `search.list_options` | read | `arg` ("strategy", "target") |
| `search.randomize_seeds` | review | `integer` (1) |
| `search.restart_after_attempts` | review | `integer` (10, 100, 1000) |
| `search.restart_every` | review | `integer` (60, 600, 120) |
| `search.restart_on_goal` | review | `arg` ("10\u001f", "100\u001f", "12\u001f") |
| `search.restart_on_stall` | review | `integer` (60, 600, 120) |
| `search.restarts_off` | review | — |
| `search.set_backend` | review | `arg` ("optimized-cpu") |
| `search.set_build_on_best` | undoable | `integer` (1) |
| `search.set_option` | review | `arg` ("attempts per batch", "build on each new best"); `option_value` ("2000", "500", "false") |
| `search.set_strategy` | review | `arg` ("adaptive escalation", "basic search", "evolution") |
| `search.set_target` | review | `arg` ("checkpoint time", "distance", "pose") |
| `search.setup_summary` | read | — |
| `search.start` | review | — |
| `search.status` | read | — |
| `search.stop` | review | — |
| `search.strategy_settings` | read | — |
| `search.use_cpu` | review | — |
| `settings.cpu_workers` | review | `integer` (1, 10, 12) |
| `settings.cue_mode` | view | `integer` (2, 1) |
| `settings.improvement_sound` | review | `arg` ("every", "first", "off") |
| `settings.packs_picker` | view | — |
| `settings.results_picker` | view | — |
| `settings.time_unit` | view | `arg` ("clock", "ms", "seconds") |
| `settings.toggle` | view | `arg` ("checkpointNumbers", "tabGhosts", "viewerVisible"); `integer` (1) |
| `setups.copy_code` | view | — |
| `setups.list` | read | — |
| `setups.save` | review | `arg` ("banger", "baseline", "baseline b") |
| `setups.use` | review | `arg` ("corner test", "drift", "endurance") |
| `tabs.close` | review | — |
| `tabs.duplicate` | view | — |
| `tabs.focus` | view | `integer` (1, 10, 11) |
| `tabs.focus_name` | view | `arg` ("backup", "blue car", "bonkers line") |
| `tabs.list` | read | — |
| `tabs.new` | view | — |
| `tabs.next` | view | — |
| `tabs.previous` | view | — |
| `tabs.rename` | review | `arg` ("alpine comparison", "blue car", "bonkers line") |
| `tas.add_input` | review | `arg` ("4.50 press down", "0.10 press left", "1.20 press left") |
| `tas.branch_here` | review | — |
| `tas.change_input` | review | `arg` ("steer:2500", "steer:5000", "steer:-10000"); `integer` (100, 500, 1200) |
| `tas.delete_inputs_after` | review | `integer` (100, 500, 1500) |
| `tas.delete_inputs_at` | review | `integer` (100, 500, 1200) |
| `tas.delete_inputs_between` | review | `arg` ("900", "1000", "1500"); `integer` (100, 500, 1000) |
| `tas.inputs` | read | — |
| `tas.inputs_between` | read | `arg` ("1000", "900", "3000"); `integer` (100, 500, 1000) |
| `tas.keep_best` | review | — |
| `tas.list` | read | — |
| `tas.new_from_start` | review | — |
| `tas.open` | review | `arg` ("new"); `integer` (1, 12, 2) |
| `tas.rename` | review | `arg` ("autumn practice", "backup", "blue route") |
| `tas.save_setup` | review | — |
| `tas.shift_inputs_after` | review | `arg` ("200", "50", "2000"); `integer` (100, 500, 1000) |
| `tas.undo_base` | review | — |
| `viewer.camera` | view | `integer` (1, 2) |
| `viewer.clock` | read | — |
| `viewer.drive_start` | view | — |
| `viewer.drive_stop` | view | — |
| `viewer.faster` | view | — |
| `viewer.input_jump` | view | `integer` (2, 1, -1) |
| `viewer.pause` | view | — |
| `viewer.play` | view | — |
| `viewer.rewind` | view | `integer` (100, 200, 500) |
| `viewer.seek` | view | `arg` ("0", "0.1", "0.5"); `event` ({"kind": 0, "number": 0, "offset": 0}, {"kind": 8, "number": 3, "offse) |
| `viewer.select_run` | view | `arg` ("base", "best", "comparison") |
| `viewer.slower` | view | — |
| `viewer.speed` | view | `rate` (0.1, 0.25, 0.5) |
| `viewer.step` | view | `integer` (-1, -10, -2) |
| `viewer.telemetry` | read | — |
| `viewer.trajectory` | view | `integer` (1) |

## Change (17 Dec, cc-release): the surface is generated from the app; names
Per the coordinator, the capabilities document lists what the APP can do, not today's catalog:
- `kind: "member"` (377 now): every public Q_INVOKABLE and writable Q_PROPERTY of 36 controller objects, named
  `<object>.<member_snake>` (e.g. `search.start_search`, `search.set_modifier_pass_enabled(index, enabled)`,
  `tabs.branch_tas(tas_id, at_ms, name, new_tab)`, `setups.use(id, tab_index)`, `viewer.set_playback_speed(value)`),
  argument names/types from Qt metadata (enums with their values), plus `scope` (`tab` = the shown tab's object,
  `app`) and `returns` for reads. New controller methods appear by themselves (unclassified ones are `review`).
- `kind: "action"` (133): today's voice actions, renamed `voice.<id>` (e.g. `voice.viewer.seek`), because several
  plain ids now collide with member names (`setups.use`, `search.evaluate_base`, ...). Recipes may keep calling them
  while they move onto members.
- `kind: "setup"` (5): unchanged (`setup.box_place` ...).
- New top-level keys: `objects` (name, class, scope), `excluded` (254 entries with reasons: on-screen items, window
  plumbing, internal bookkeeping, files/folders, structured or object arguments, network sharing, live driving input,
  consent-only), `context` now also lists every readable simple property as `<object>.<property_snake>` (366 values).
Capability names now match `^[a-z_]+(\.[a-z_0-9]+)+$` (dots in `voice.*`). Arguments of `voice.*` stay `args_pending`
until Appendix A.

## Change 2 (19:5x, cc-voice): the decision cascade lives in the module
- Request adds: `"mode": "typed"|"speech"`, `"confidence": number|null` (calibrated engine confidence; null = none),
  `"native_final": bool`, `"stable": bool` (repeated native partial = final), `"preview_staged": bool` (a composed-search
  preview is staged in the app). `final=false` = live partial: the module returns kind `none` plus `"prefix"`.
- Response adds: `"uncertain": true` on a program the user must confirm (the app shows a one-option card when the program
  validates against the current state, else puts the transcript back in the box); `"status_hint": "blocked"|"invalid"`
  on refuse; `"prefix"` (search prefix for the live preview, codec JSON) on partials.
- Interface-1 args are the lossless codec JSON (cc-engine's local_voice_codec) of today's objects: commands = LocalIntent,
  `search.apply_plan` = LocalSearchPlan, `setup.*` = program steps. The app decodes and runs today's execution functions.
- The N-best path is not part of 0.5.0 (mse has no alternatives); `alternatives` in the request stays optional and unused.

## Change 3 (21:2x, cc-voice): N-best alternatives and live binding (mse 1.0.2) — replaces Change 2's last line
- Request: `"alternatives": [{"text", "logprob" (total), "tokens": [{"text","logprob"}]}]` on finals only, `[0]` = the
  final, at most 4, filled by the app from mse's N-best (cc-engine 8a6c579). Plus, optional,
  `"bindings": [{"intent": <codec intent>, "bound": <codec intent> | null}]` (see below).
- The card logic is the module's: today's RankHypotheses (consensus / disagreement / unsupported), InspectBeamChoices (the
  card's options, numbers, unavailable readings, top grounded, withdrawal, navigation), the native witness, and the voice
  answer to a card (`pending` -> ResolveChoiceAnswer with today's confidence gates).
- Live binding stays in the app (the module cannot see the run): when the module's loops need to know whether a reading
  binds now, it answers `{"kind": "bind", "intents": [<codec intent>, ...]}`. The app decodes each intent, binds it to the
  live state with its own function, appends `{"intent", "bound"}` (`bound` = the bound intent in the codec, `null` = does
  not bind) to the request's `bindings` and calls `fv_understand` again with that request, in the same turn (the state must
  not move between rounds). At most 4 rounds; a 5th `bind` = no action (logged). The module asks again only for intents it
  has not been given; intents compare by the whole codec object.
- The final answer is one of the usual kinds: a program (consensus, or beam navigation = the top reading's text through
  the cascade), a clarify with options = the card (each option: text, numbers, program; `allow_default`; message
  "Which number?" / "Which command?"), or refuse/none with today's reason. Choosing an option (click or voice) re-binds
  that option's intent the same way before it runs.
- Golden rows for this path carry the complete final `bindings` list, so the module is checked without a run.
