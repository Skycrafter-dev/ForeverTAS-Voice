# ForeverTAS voice module interface, version 1

The contract between ForeverTAS (the host) and a voice module: a WebAssembly file that turns what the user said or
typed into what ForeverTAS should do. The module decides; ForeverTAS checks every answer against its own action surface,
binds it to the live run, confirms destructive changes and runs it as one undo step.

## 1. Module binary
- One WebAssembly 1.0 module, wasm32, reactor style: an `_initialize` export and **no start section**.
- **No imports** (no WASI, clock, file system, network or randomness). A module that imports anything is rejected.
- A memory with a declared maximum of at most 512 pages (32 MiB).
- Exports:

| export | signature | meaning |
|---|---|---|
| `memory` | memory | the module's linear memory |
| `_initialize` | `() -> ()` | called once after instantiation |
| `fv_interface` | `() -> i32` | the interface version: **1** |
| `fv_alloc` | `(i32 size) -> i32` | a buffer for the host to write input into; 0 = failure |
| `fv_free` | `(i32 ptr, i32 size) -> ()` | releases a buffer from `fv_alloc` or a result |
| `fv_init` | `(i32 ptr, i32 len) -> i64` | once: the capabilities document (§3); result `{"ok":true}` or `{"ok":false,"error":...}` |
| `fv_understand` | `(i32 ptr, i32 len) -> i64` | one request (§4) -> one answer (§5) |
| `fv_selftest` | `() -> i64` | the self-test cases (§6) |
| `fv_info` | `() -> i64` | module information (§7) |

- A result (`i64`) is a handle: high 32 bits = pointer, low 32 bits = length of a UTF-8 JSON document. The host copies it
  and calls `fv_free(ptr, len)`. Pointer or length 0 = failure.
- Limits per call, counted in interpreter instructions (the same count on every machine): `_initialize` + `fv_init`
  400 M, `fv_understand` 60 M, `fv_info` 2 M, each self-test case 20 M. Outputs: 64 KiB per answer, 4 MiB for the
  self-test. A trap, a limit, malformed JSON or an answer the host's check refuses means no action for that request; the
  host then asks the previous module, then the bundled one.
- Calls are single-threaded and never re-entered. `fv_understand` must not depend on earlier `fv_understand` calls.

## 2. Determinism
The same module, capabilities document and request bytes give the same answer bytes on every machine. Build modules
with `-ffp-contract=off`; decisions never depend on floating-point results other than parsed numbers.

## 3. Capabilities document (`fv_init`)
ForeverTAS writes it (`ForeverTAS --export-capabilities FILE`). Schema `forevertas.capabilities/1`:
`{"schema", "app_version", "interface": 1, "capabilities": [...], "context": [...]}`.
- Each capability has a `name`, a `safety` (`read`, `view`, `undoable`, `review`, `create`) and its `args`.
- Voice actions keep their action ids (`viewer.seek`, `passes.set_one`, `setups.use`, ...) and take one argument object
  in the encoding named by `args_encoding` (`local_voice_codec/1`: the fields of a ForeverTAS voice intent).
- Program setup steps have typed arguments:

| capability | args |
|---|---|
| `setup.box_target` | none |
| `setup.box_place` | `ahead_m`, `left_m`, `up_m` (numbers, metres from the car along its heading) |
| `setup.box_size` | `length_m`, `width_m`, optional `height_m` (numbers > 0) |
| `setup.input_window` | `from_ms`, `to_ms` (10 ms grid, from < to): where every enabled pass may change inputs |
| `setup.condition` | `expr`: a condition script line |

- `search.apply_plan` runs a composed search plan (one codec object).
- A module checks the names it needs: an answer whose capability is missing becomes "ForeverTAS cannot do that yet".

## 4. Request (`fv_understand`)
```json
{"interface": 1, "id": "r-123", "context_revision": 4711, "context": {"pending_choice": false},
 "mode": "speech", "final": true, "transcript": "go forward three seconds",
 "confidence": null, "native_final": true, "stable": false, "preview_staged": false,
 "alternatives": [{"text": "go forward three seconds", "logprob": -0.9}, {"text": "go for what three seconds", "logprob": -1.2}],
 "bindings": []}
```
- `mode`: `typed` (the command field) or `speech`. `final: false` is a live partial: the answer is `none` with an
  optional `prefix` (the start of a search plan, for its preview).
- Speech evidence: `confidence` (calibrated, or null), `native_final` (the engine's own final), `stable` (the final
  repeated the last partials), `preview_staged` (a search-plan preview is shown), `alternatives` (the engine's N-best
  readings, `[0]` = the final, at most 4; a reading whose score is not finite is `{"text", "nonfinite": true}`).
- Length: a single command has at most 256 characters, a chain of settings 600, a search plan 620. A request whose
  `transcript` or any reading is longer than 620 is refused before anything is parsed, at almost no fuel.
- Work: a request that would take too much work to understand (long run-on speech whose readings all differ) is refused
  with `status_hint` `invalid` and "That is too much at once. Say one command at a time. Nothing changed.", well below
  the fuel limit of one call.
- `context.pending_choice`: true while ForeverTAS has an open choice question (replay or comparison choice).
- `pending`: the words answer a card the module asked:
  `{"question_id", "options": [the card's options], "allow_default": bool}`.
- `bindings`: the host's answers to a `bind` request (§5): `[{"intent": <codec intent>, "bound": <codec intent> | null}]`.
- Mode `readings` (`transcript` = the final, `alternatives`, `permit_navigation`, `rank_only`) asks only how the
  readings relate; it exists for hosts that decide a spoken final in two steps.

## 5. Answer
Every answer echoes `interface`, `id` and `context_revision` and carries `module` (the version) and `kind`:
- `program`: `steps` = `[{"capability", "args"}]`, 1 to 16 of them (a request for more is refused), all or nothing, as one undo step. The host applies the
  setup steps first, then the one step that changes state outside them, then the views; a program never relies on
  another order (a request whose spoken order means something else is refused). `uncertain: true` = show it as a one-option card first. `text` = the reading
  that was chosen, when it is not the final.
- `clarify`: `question_id`, `question` and `options` = `[{"label", "numbers", "steps", "bound"}]` (each option one
  program step), `allow_default`, `unavailable`. Nothing runs until the user chooses (by voice through `pending`, or a
  click).
- `refuse`: `reason` (shown to the user) and `status_hint`: `blocked`, `invalid` (not a command; the reason may name
  the closest command), `disagree` (the readings disagree), `cancelled` or `unrelated` (an answer to a card).
- `none`: nothing to run. `status_hint` `proposal` = put the text back in the command field; in mode `readings` the
  hint is the relation (`agree`, `unsupported`, `disagree`, `navigate`) with `chosen_text`.
- `bind`: `intents` = the codec intents the module needs bound to the live run. The host binds each one, adds the
  results to `bindings` and asks again with the same request, in the same turn, at most 4 times.

Spoken finals with `alternatives` are decided whole: the readings within 3 nats of the best one that are available
commands must agree; the answer is then the agreed command (run), a card of the real alternatives, or the disagreement.
If the highest-scored reading is not itself understood, changing state additionally requires two distinct readings that
independently name the same complete action and typed arguments, with no competing meaning in the margin. Duplicate
normalized spellings do not corroborate. With insufficient evidence, the answer asks for the whole command again, without
a default or executable choice. Pure read-only answers do not need this recovery quorum. An explicit conditional requirement such as
"while height is at least 82, require roll below zero" produces one implication, not two plain conditions.
An independent "only when speed is above 150 km/h" remains a plain scoring restriction; it may be
combined with other setup settings but cannot schedule a command to execute when the car reaches that state.
A latched "once" is not inferred. On a host advertising orientation_condition_convention_v1, only
new natural angle expressions use its TMInterface preference; existing explicit names stay unchanged.

## 6. Self-test (`fv_selftest`)
`{"cases": [{"request": {...}, "expect": {...}, "must": bool}]}`. When loading, the host runs every case through
`fv_understand` with its own capabilities document: every key of `expect` must equal the answer's (`say`, `repaired`,
`debug`, `id`, `module`, `interface` and `context_revision` are not compared), and the host's own answer check must accept
the answer. Any failure rejects the module. A case is skipped only when its `expect` has a step whose capability the host
lacks, never because of a context field: an expectation must hold on every host from `min_app` on
(`tests/selftest_hosts.py`).

## 7. Module information (`fv_info`) and index entry
`{"name": "forevertas-voice", "version", "interface": 1, "requires": [...], "changelog"}`. `requires` lists capabilities
without which the module does not load. A voice-index entry repeats these fields with `sha256`, `size`, `url`,
`min_app`, `built_from` (the source commit) and the self-test case count; the index is signed (Ed25519) and the file is
checked by its sha256 before it is installed.

### Versioned target geometry (preview.10)

These three undoable setup steps are declared in `fv_info.requires`. A host
without any one of them must not select this module. Distances are in metres.

- `setup.point_place_v1`: `frame: "world"` needs all of `x_m, y_m, z_m`
  (absolute, up to 1,000,000 in magnitude). `frame: "car"` takes one or more
  signed `ahead_m, left_m, up_m` (up to 2,000 each), relative to the replay
  car at the current tick. Explicitly placing a Point selects the Point
  evaluator; selection and placement share one Undo.
- `setup.target_translate_v1`: the same frames, but offsets from the active
  Point or selected search box, not absolute positions. Omitted axes are zero;
  each offset is bounded to 2,000. Optional `target_kind: "point" | "box"` is
  a precondition for named follow-ups. A mismatch refuses; this step never
  switches the evaluator or allocates a box.
- `setup.target_resize_v1`: `mode: "set" | "add"` and at least one of
  `length_m, width_m, height_m`. Edits only the selected search box, not the
  row being edited in Triggers. Dimensions left out are unchanged; each final
  dimension must be between 0.01 and 2,000. A Point is not resizable.

Car-relative horizontal offsets use horizontal velocity, falling back to
horizontal heading below 1 m/s. Width and length use the same dominant horizontal
axis convention as box creation. Missing direction when needed, mixed frames,
and incompatible targets refuse the whole edit. Approximate physics changes
fidelity only on a device which offers it; it never changes the chosen device
or starts a search.

### Distance to a checkpoint

`setup.checkpoint_collision_distance_v1` adds one condition on the distance between the car's collision shape and a checkpoint:
`relation` (`lt`, `lte`, `gt`, `gte`), `millimetres`, and optionally `checkpoint`, the number of the checkpoint on the map, from 0
as in the race view. Without `checkpoint` it is the nearest one.

### Latest ticks and spin

Rules on the latest ticks (`ticks_at_least`, `ticks_ago`, `sum_ticks`, `max_ticks`, 1 to 32 ticks) and on the spin about
the car's own axes (`car.velocity.localpitch`, `localyaw`, `localroll`) are plain `setup.condition` steps, one per request.
No capability announces them: a host whose condition compiler doesn't know the names refuses the step, and nothing changes.

### Bazooka target

In a host that offers it, `setup.bazooka_target_v1` chooses the Bazooka target in one undoable step. Its arguments are all
optional: `kind` (`forwards`, `backwards`, `running`), `least_height_m` and `least_speed_kmh` (0 to 1000). Only what was said
is sent; the host keeps the rest. The context field `bazooka_target_v1` (`selected`, `kind`, `editable`) is required:
`editable` false refuses the request, and "minimum height 2 metres" without the word bazooka counts only when `selected` is
true. The step is always alone in its program and never comes with a search start. A speed of 0 is refused, since a launch
forwards or backwards then never counts. Without the capability the answer is that it needs a newer ForeverTAS.

### Scoped Graphics and Conditions window support

In hosts that offer them, `setup.ingame_wireframe_v1` and
`setup.simplified_real_car_v1` are undoable single setup steps requiring a
boolean `enabled`. Each advertises its own boolean readiness flag
(`ingame_wireframe_ready_v1` or `simplified_real_car_ready_v1`). A request
needs the matching control and readiness from the active view. These steps
don't select another renderer or edit the separate In-game car setting.

A host can advertise a boolean `condition_search_windows_v1` to confirm
its engine handles search-clock and attempt-ordinal Always/Once windows.
The request context must supply that field as true to emit a new window.
The step is still `setup.condition` with its existing `expr` argument.
For example, `once 0.2-0.22: iterations = 2` uses inclusive race seconds
for the window and the search's ordinal for the expression; elapsed
search-clock thresholds use `time_since(last_restart.time)` or
`time_since(last_improvement.time)`, in seconds. A setup doesn't start a
search. Generic Conditions support, an app version, or a program decision
from an earlier turn cannot stand in for the advertised context.
