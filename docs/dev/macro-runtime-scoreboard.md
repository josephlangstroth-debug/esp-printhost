# Macro runtime scoreboard: the C++ runtime against Klipper's GCodeDispatch and GCodeMacro

Date: 2026-11-26. Tool: `gcode_rt_diff` (host/tools/gcode_rt_diff.cpp) on branch `ratos-on-esp`; the commit is the
one that adds this file on top of `8bb19be` (a commit cannot name its own hash). Reference: Klipper's `gcode.py`,
`gcode_macro.py` and `delayed_gcode.py` under CPython, driven by `host/tools/ratos_oracle/runtime_oracle.py`
(`--ratos --generate`). This file only measures: nothing was fixed to get these numbers and no comparison was softened.

Rules of this file: aggregates and macro NAMES only. Every repro below is a template I wrote; no RatOS text,
no diff text and no event text is pasted.

## How the numbers are made

`gcode_rt_diff <golden-dir>` builds the runtime once per scenario (one shared `TemplateCache`, so each of the 193
templates compiles once), replays the scenario's jobs, and compares the whole event stream with `compare_streams`
(strict, event by event). After each scenario it checks design section 9: runner depth 0 and idle, no macro still
`in_script`, and no leak (live bytes of `alloc_count.h` before building the runtime and after destroying it are
equal; the scenario runs once unmeasured first). `--effects-off` runs the runtime with every effect op disabled and
compares with `streams_noeffects.jsonl`. `--chaos S` replays seeds 1..S over a sample.

Macro count, computed in `check_ratos` from `oracle.read_config_set`: 198 `[gcode_macro` headers, 10 of them
redefinitions of an earlier section of the same name, so 188 distinct macros, plus 5 `delayed_gcode` = 193 templates.

## Current state

After the round-1 fix (cause 1, commit named in the history below):

```
case     scenarios  936  match  936  mismatch   0  state-violations 0  leaks 0
fault    scenarios  135  match  135  mismatch   0  state-violations 0  leaks 0
perturb  scenarios 1128  match 1128  mismatch   0  state-violations 0  leaks 0
total    scenarios 2199  match 2199  mismatch   0  state-violations 0  leaks 0
```

`gcode_rt_diff --synthetic`: 48 scenarios, 48 match, self-test ok. Plain suite: ph_tests 13352 passed, gcode_rt_tests
8685 passed. With `--effects-off` the totals are the same: 2199 scenarios, 2199 match, 0 mismatch, 0 violations, 0 leaks.
`--chaos 60` (sample): 13,194 runs, `chaos seeds 60: all identical` (105 s on the cluster, none skipped now that no
scenario differs without chaos). The first scoreboard (84 + 63
mismatches) is kept under "History".

## Causes, ranked by scenarios

| # | Scenarios | Macros | Cause | Whose | State |
|---|---|---|---|---|---|
| 1 | 137 (84 case, 53 perturb) | 20, among them COLD_PULL, LOAD_FILAMENT, UNLOAD_FILAMENT, M600 and the `_DEFAULT_`/`_IDEX_` load and unload helpers | The recorded `printer` tree holds an object named `gcode_macro T0` although the V-Minion config set has no macro `T0`. Python serves it from the tree; the test kit's status provider answered nothing for any `gcode_macro *` name, so the template's attribute read on it was an undefined error and the macro ended early with an echo. | Test kit (status provider in `Harness`, host/test/gcode_rt/scenario.cpp), not the runtime and not the engine | closed (regression: synthetic world `ctxobj`, scenarios `ctxobj_ghost_read`, `ctxobj_ghost_iter`; failed 2 of 48 before the fix) |
| 2 | 8 (all perturb) | ECHO_T_VARS | Same cause as 1, reached through iterating that object's items. | same | closed with 1 |
| 3 | 1 | M109 | One perturbed scenario with heater target 0 against -1. | was open | gone with 1: the scenario ran past the early stop of cause 1 and matches; no separate cause |
| 4 | 1 | _CHAMBER_HEATER_ON | One perturbed scenario with a different `{% if %}` branch on a numeric status value. | was open | gone with 1, same reason |

Row 1 and 2 arithmetic: 84 case mismatches are all cause 1 (the two single causes are perturb); 137 + 8 = 145, so 61
perturb scenarios belong to causes 1 and 2 (53 + 8) and 2 to causes 3 and 4. Counts in the table come from the tool's
own grouping line.

None of the four causes is the template engine's as far as I can tell (no `kj_render` failure other than the
undefined read of cause 1, which is the runtime serving no object), so none belongs in
`docs/dev/ratos-template-scoreboard.md` yet. Causes 3 and 4 must be checked for that by Task 20.

Minimal synthetic repro of cause 1: a macro `{% set v = printer["gcode_macro NOSUCH"].x %}{action_respond_info(v)}`
in a world whose ctx file has an object `gcode_macro NOSUCH` with a key `x` but no `[gcode_macro NOSUCH]` section.
Python prints the value; the C++ run reports a render error.

## Engine causes

None. No scenario ends in a `kj_render` failure that Python does not also have; nothing is handed to the engine engineer.

## History (one line of aggregates per step)

- Task 20 close (2026-12-01): every run prints `state-violations 0  leaks 0`. `--chaos 60` sample: 13,194 runs, all identical, 0
  skipped (104 s); `--chaos 60 --chaos-all`: 131,940 runs, all identical, 0 skipped (1,050 s on the cluster, 21 min job
  including the other runs); `--effects-off`: 2199 of 2199; `--effects-off --chaos 60`: all identical. Step limit raised to 102,520
  (see the maxima). Synthetic 48 of 48, now also a ctest test (`gcode_rt_diff_synthetic`).
- Round 1, cause 1 (and 2, 3, 4 with it): total 2199 scenarios, 2199 match, 0 mismatch (plain); synthetic 48 of 48.
  `--effects-off`: 2199 of 2199 match. Chaos 60: 13,194 runs, all identical. Maxima now: frame depth 11 (limit 32, M600), macro chain depth 10 (oracle 10, limit 16), steps per render 5126
  (limit 13820), wrapper depth 11 (limit 64), output 12639 bytes (limit 262144). Chain depth 10 equals the oracle's.

## Maxima over the whole run (after round 1)

| Quantity | Maximum | Limit | First reached in |
|---|---|---|---|
| runner frame depth | 11 | 32 (`kMaxFrames`) | M600 |
| macro chain depth | 10 | 16 (oracle) | M600 |
| engine steps in one render | 5,126 | 102,520 (`kRenderMaxSteps`, was 13,820) | _TIP_FORMING |
| engine wrapper depth in one render | 11 | 64 (`kRenderMaxDepth`) | HEATSOAK_SETTINGS |
| rendered output of one render | 12,639 bytes | 262,144 (`kRenderMaxOutput`) | _TIP_FORMING |

Margins checked in Task 20: steps 5,126 against 13,820 was a margin of only 2.7, so the step limit became 20 x 5,126 =
102,520 (the 20-fold rule of the measurements file); depth 11 of 64 and chain depth 10 of 16 stay. The oracle's deepest macro nesting is 10 (its limit 16); the C++ chain reached only 7 in the first scoreboard because
145 scenarios stopped early at cause 1; with cause 1 closed it reaches 10, the oracle's depth (table above).

## Sensitivity to the effects table (Task 18)

With every effect op of the Python oracle disabled, once `fx` and `final.status` are ignored, 40 of 2,199 scenarios
still differ: case 12 of 936, fault 0 of 135, perturb 28 of 1,128. The effects table decides little of what the gate
sees.

## What the numbers do not say

- The three recorded contexts (cold, ready, printing) are a floor, and the perturbation family is a seeded sample
  (parameters and numeric status leaves), not coverage of the parameter space.
- `effects.json` is a model of what templates branch on, not a printer. A branch that depends on printer state it does
  not model is taken the same way on both sides without being proven. The sensitivity figures above (12/936 case,
  0/135 fault, 28/1,128 perturb) say how little the table moves the result: the fault family would behave the same
  without any effects, and the gate would not catch a wrong effect interpreter much.
- Timers fire only between jobs. A timer firing while a job is parked mid-wait is not modelled, and a timer is started
  exactly at its wake time (a late timer, which Klipper would drift, is not modelled).
- RatOS's Python extensions are not run: the commands they register are recorders driven by `effects.json` on both
  sides, so what they do to the stream is not in the gate. The try-style command is not modelled.
- Only five macros have error paths probed by the fault matrix.
- Some expected results look unintended but are the same on both sides, from the real config and contexts: 284
  `!! The value 'T0' is not valid for MACRO` errors (SET_GCODE_VARIABLE on a macro the set does not have), and 17 case
  and 18 perturb streams that end in a shutdown from an emergency stop in a template.
- Both sides share the oracle's own tables, so a wrong shared assumption is invisible.
- Error texts that carry a Python-specific reason (object addresses, parser messages, engine excerpts) are compared up
  to the prefix, per Decision 6. Strings are ASCII-only for `upper`, and ints beyond int64, `\N{...}` escapes and a
  `printer` iteration are documented deviations, not measured here.
