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

`gcode_rt_diff --synthetic`: 55 scenarios, 55 match, self-test ok, 8 of 8 config-error cases match. Plain suite: ph_tests
13352 passed, gcode_rt_tests 8701 passed. With `--effects-off` the totals are the same: 2199 scenarios, 2199 match, 0 mismatch, 0 violations, 0 leaks.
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

None of the RatOS scenarios: no scenario of the RatOS goldens ends in a `kj_render` failure that Python does not also
have. The macro-world probes of 2026-12-01 (testers' own worlds, compared with real Klipper through
`runtime_oracle.py --probe`) found the engine causes below (E1 to E5 in the first round, E6 to E21 in the second, E22 to E27 in the third, E28 and E29 in the fourth). Nothing was fixed here: the engine is being changed
in another worktree, and `host/third_party/kjinja` was not touched. Each template below is a bare Jinja2 template of
mine; "Jinja2" is the real result under jinja2 2.11.3 (the oracle's venv), "engine" is what the C++ runtime did with the
same text in a macro (`gcode_rt_diff --synthetic --dir`, probes `pf1` and `pf2`; E6 to E21 in the second round). The runtime's error unwinding was identical to
Klipper's in all of them; only the render differs. The testers' scenario ids (their probe directories, gitignored) are
given for finding the cases again.

| # | Template | Jinja2 | Engine | Testers' ids |
|---|---|---|---|---|
| E1 | `{{ 'abc'\|int(base=2,bogus=1) }}` | `TypeError: do_int() got an unexpected keyword argument 'bogus'` | renders `0` | render_RE_FILTER2, expr_37 |
| E2 | `{{ 1\|string\|int(0,16,5) }}` | `TypeError: do_int() takes from 1 to 3 positional arguments but 4 were given` | renders `1` | expry_06 |
| E3 | `{{ [1]\|first(1) }}` | `TypeError: do_first() takes 2 positional arguments but 3 were given` | renders `1` | expry_07 |
| E4 | `{{ 10**10**10 }}` | `**` is left-associative in Jinja2, so this is (10**10)**10: renders 1 followed by 100 zeros (Python big integer) | the render fails (no big integers); this is the declared deviation "ints beyond int64" of Decision 8 | expr_40 |
| E5 | `{{ lipsum(0) }}` and `{{ lipsum(0)\|length }}` | renders `` (empty) and `0` | the render fails | expr_47, expry_03 |
| E6 | `{{ {'a': 1}\|default('x')\|length }}` (also an empty dict, a dict literal, `params\|default({})`, `default(none)`, `d(...)`) | `1` | the render fails: `the filter 'default' does not apply to type Object` | p4_001 to p4_011, p4_014, p4_015, p4_021 (probe p7); p4_001 to p4_009, p4_021 to p4_024, p4_029 to p4_038, p4_056, p4_057 (probe p6) |
| E7 | `{{ 9007199254740993 + 0.0 }}`, `{{ 9007199254740993\|float }}`, `{{ 123456789012345678 < 123456789012345679.0 }}` | `9007199254740992.0`, `9007199254740992.0`, `True` | `inf`, `inf`, `False` (every int that a double cannot hold exactly converts to `inf`; `(2**63-1)\|float` fails the render) | probe p5, 26 of 67 scenarios |
| E8 | `{% set x = [[]] * 2 %}{% set _ = x[0].append(9) %}{{ x }}` (also `([],) * 2`, `[{}] * 2`) | `[[9], []]` (Jinja2 folds a constant product at compile time, so each element is a new list) | `[[9], [9]]` (one shared inner list, as plain Python at run time) | p4_059 to p4_069 |
| E9 | `{% set x = [] %}{% set _ = x.append(x) %}{{ x == x }}` | `True` | stack overflow: a segmentation fault of the whole process (no guard in the value comparison) | p4_000 and an earlier batch |
| E10 | `{% set x = [] %}{% set _ = x.append(x) %}{{ x }}` and `{{ x\|string }}` | `[[...]]` and `[[...]]` | the render fails: `value is nested more than 128 levels deep` (an earlier engine build overflowed the stack on `x\|string` too) | p4_000 |
| E11 | `{% set x = [] %}{% set _ = x.append(x) %}{{ x\|length }}` | `1` | `1`, and the cycle is never freed: `leak: 128 bytes` (344 bytes for a dict that contains itself); values are reference counted | p4_000 and others |
| E12 | `{{ printer is mapping }}`, `{{ printer is sequence }}`, `{{ printer.nosuch is callable }}` | `False`, `False`, `True` (`GetStatusWrapper` is a plain object, a Jinja2 `Undefined` is callable) | `True`, `True`, `False` (the tests go by the engine's value kind, and `printer` is an object value) | probe pf2 `s_ism` |
| E13 | `{{ {none: 1}\|tojson }}`, `{{ {true: 1}\|tojson }}` | `{"null": 1}`, `{"true": 1}` | `{"None": 1}`, `{"True": 1}` | p4_154 to p4_167 |
| E14 | `{{ {(1,2): 3}\|tojson }}`, `{{ {'b':2}.keys()\|tojson }}`, `{{ range(3)\|tojson }}` | `TypeError` (keys must be str, int, float, bool or None; dict_keys and range are not JSON serializable) | `{"(1, 2)": 3}`, `["b"]`, `[0, 1, 2]`; `{{ {'b':2}.keys()\|string }}` is `dict_keys(['b'])` in Jinja2 and `['b']` in the engine | p4_154 to p4_167 |
| E15 | `{% set l = [3,1,2] %}{% set _ = l.append('x') %}{% set _ = l.sort() %}` | `TypeError` both sides, but `l` is left as `[1, 2, 3, 'x']` (the sorted prefix survives) | `l` stays `[3, 1, 2, 'x']` | p4_072, p4_073, p4_077, p4_078 |
| E16 | `{% with a = 7 %}{{ a }}{% endwith %}` | `7` | the template does not load (`Unknown statement`) | p4_150 to p4_153 |
| E17 | `{% for x in [3,1,2] recursive %}{{ x }}{% endfor %}` | `312` | the template does not load (`Parser Error: Expected %} (Got recursive)`) | p4_150 to p4_153 |
| E18 | `{% set x, y = {'b':2,'a':1} %}{{ x }}{{ y }}` | `ba` | the render fails: `Cannot unpack non-iterable type in set: Object` | p4_150 to p4_153 |
| E19 | `{% set x \| upper %}b{% endset %}{{ x }}` | `B` | the render fails: `Invalid LHS inside assignment expression: FilterExpression` | p4_150 to p4_153 |
| E20 | `{% macro m() %}{{ varargs }}{{ kwargs }}{% endmacro %}{{ m(1, 2, a=3) }}` | `(1, 2){'a': 3}` | the render fails: `macro 'm' takes not more than 0 argument(s)` (also `m.name`, `m.arguments` render empty and `{{ m }}` prints `Function<m>()` where Jinja2 prints `<Macro 'm'>`) | p4_150 to p4_153 |
| E21 | `{{ 'Hello'.isprintable() }}`, `{{ 'Hello World'\|wordwrap(5) }}`, `{{ [[1,2],[3]]\|sum(start=[]) }}`, `{{ [[1,2],[3]].0.1 }}`, `{{ 'x' is escaped }}`, `{{ (2.5).hex() }}`, `{{ (7).__class__ }}` | `True`, `Hello` and `World` on two lines, `[1, 2, 3]`, `2`, `False`, `0x1.4000000000000p+1`, `<class 'int'>` | each fails to render (method, filter or test not found; `.0.1` does not lex as two attributes) except `__class__`, which renders empty | expr_136, 145, 188, 216, 229, 232, 391, 392, 470 to 476, 523, 552 to 576, 595 to 626 |
| E22 | `{{ range(3)\|tojson }}` as a remote call parameter: `{action_call_remote_method("m", r=range(3))}` (the runtime's own check of what `json.dumps` refuses sees an array, because the engine has no `range` or dict-view kind) | the call is refused: shutdown `json encoding error: Object of type range is not JSON serializable`, nothing sent (`webhooks.py:270-278`) | a remote call with `r` = `[0, 1, 2]` is made | tester's R1, R3 (the `Undefined` and bound-method cases match; world "actions") |
| E23 | `{{ range }}`, `{{ dict }}`, `{{ namespace }}`, `{{ lipsum }}` (and `cycler`, `joiner`), also `{action_respond_info(range\|string)}` | `<class 'range'>`, `<class 'dict'>`, `<class 'jinja2.utils.Namespace'>`, ..., `<function generate_lorem_ipsum at 0x...>` (the last has an address) | `{{ range }}` prints `Function<range>()` (likewise `Function<dict>()`, `Function<namespace>()`); `range\|string` fails the render: `Function has no builtins` | ctx_ctx_names (probe p3-delayed) |
| E24 | `{{ [1, [2, 3]].1.1 }}` (a dot, an integer, a dot, an integer) | `3` (the lexer reads `.1.1` after a dot as two integer subscripts) | the render fails: `Static member property must be an identifier` (`list.0` alone works; `.1.1` is probably lexed as the float 1.1) | c_pa_listidx2 |
| E25 | `{{ 10**20 }}`, `{{ 12345678901 * 1000000000 }}`, `{{ 1e22\|int }}`; and a status integer beyond int64 (`extruder/big` = 123456789012345678901234567890) read as `{{ printer.extruder.big }}` | `100000000000000000000`, `12345678901000000000`, `10000000000000000000000`, and the status integer as it is | the render fails: `OverflowError: integer overflow (kjinja integers are 64-bit)`, the same for the product, and `integer beyond 64 bits` for `1e22\|int`; the status integer is loaded as a float and prints `1.2345678901234568e+29`. Adds three triggers to E4 (the declared deviation "ints beyond int64") | c_expr_num, c_pa_floats, x_patch_hugeint to x_patch_hugeint4 |
| E26 | `{{ not printer }}`, `{% if printer %}`, `{{ printer.get("toolhead")\|length }}` | `False`, the `if` branch is taken (`GetStatusWrapper` has no `__bool__` or `__len__`, so it is truthy); `get` is an `UndefinedError` (no attribute `get`) | `True`, the `else` branch (the engine treats the printer object as an empty mapping); `get("toolhead")` works and gives `3` (a dict method on the printer object). Like E12 | c_pa_printer_bool, c_pa_attr_methods, c_pa_wrapper_attr (`{printer.cache}`, `{printer.eventtime}`, `{printer.printer}`: Python's `GetStatusWrapper` attributes print a dict, `None` and an object repr with an address; the engine prints nothing) |
| E27 | `{{ printer\|string }}`, `{{ (printer\|string)\|length > 10 }}`, and a bound method printed as text (`{{ printer["x"].keys }}` on a dict that has the key `keys`) | `<gcode_macro.GetStatusWrapper object at 0x...>` and `<built-in method keys of dict object at 0x...>` (an address, so no stable text; the length test is `True`) | `printer\|string` fails: `the filter 'string' does not apply to type Object`; the bound method prints `Function<keys>({...the whole dict...})` | c_pa_printer_str, c_pa_shadow2, c_pa_wrapper_method |
| E28 | `{{ "\N{BULLET}"\|length }}`, `{{ "\N{BULLET}" }}` (a string literal with a `\N{NAME}` escape; Jinja2 decodes string literals with `unicode-escape`, so any Unicode character name works; `\t`, `\x41`, `\u00e9` and octal escapes are decoded correctly by the engine) | `1`, the bullet character U+2022 | `10`, the ten characters `\N{BULLET}` kept literally | tester's `we_00` (macro `ESC`), my `esc` (probe `pf5e`) |
| E29 | `{{ "abc"\|indent("x") }}` (a string as the width; `{{ "abc"\|indent(2) }}` renders `abc` on both sides) | `TypeError: can't multiply sequence by non-int of type 'str'` | renders without an error: the macro goes on, and a line `ABC` that the engine produced is then dispatched as an unknown command | tester's `indent_bad_width` (world `mt`), `re66` (world `errA`), my `ind` (probe `pf5e`) |

E6 matters most for RatOS-style macros: a variable that holds a dict (`variable_x: {}`) or `params|default({})` is ordinary
macro style, and the engine stops the whole render at such a `default` filter. None of the RatOS goldens does it (no
scenario ends in a `kj_render` failure Python does not also have). E7 to E21 need ints beyond 2**53, macros that put a
container into itself, or Python features rarely used in macros. Also on the list for the engine engineer: `s.encode()`,
`i.conjugate()`, `i.__add__(1)`, `f.as_integer_ratio()`, `l.__eq__`, `cycler`, `joiner` and `namespace(...)` with `|string`,
`'abc'|attr('upper')`, `printer|attr('toolhead')` (renders where Python fails) and `printer.nosuch|reverse` (prints `[]`
where Python prints a generator repr). Ids of the form `p4_*`, `expr_*` and `s_*` are the testers' scenarios (probe
directories, gitignored); `s_*` are mine (probe `pf2`).

E28 and E29 (fourth round, probe `pf5e` of mine, one macro per template, which showed the same Jinja2 and engine results):
neither is reached by a real macro as far as a text search of the 188 macros shows (no `\N{` and no `indent(` with a string
argument). E29 is the same family as E1 to E3, a wrong argument type instead of a surplus argument; the other bad-argument
filters the tester probed (`round`, `truncate`, `center`, `wordwrap`, `slice`, `batch`, `sum`, `replace`, `sort`, `format`)
matched Jinja2.

E22 to E27 (third round, probe worlds `p3-delayed` and `p3-context` of the testers, and a world of mine, `pf3e`, with one
macro per template above, which showed the same Jinja2 and engine results): none of them is reached by a real macro that
passes its arguments as the RatOS set does (no `range`, dict view or `printer` is printed, a `.N.N` subscript, an integer
beyond 2**63 or a `printer.get(...)` appears in the macro text as far as the names and counts show). E22 is the one place
where the runtime and the engine meet: the runtime refuses what `json.dumps` refuses (an `Undefined`, a bound method, a key
that is not a str, int, float, bool or None, a container that holds itself, all committed as scenarios of world "actions"),
but a `range` or `dict.keys()` is an array in the engine and is not refused.

E1 to E3: the engine's filters accept surplus arguments (keyword or positional) where a Python filter function raises
`TypeError`, so a macro that has such a call fails at render in Klipper and runs in the C++ runtime. E5: `lipsum` is a
Jinja2 default global that no RatOS macro uses; `lipsum(1, False, 1, 1)` raises `ValueError` on both sides and matched. None
of the five reaches the RatOS macro set as far as a text search shows (counts over the 188 macros: `lipsum` 0, a `first(`
or `int(` filter call with arguments 0; `**` appears in 1 macro, PRIME_BLOB, whose scenarios match).

## History (one line of aggregates per step)

- Probe findings, fourth round (2026-12-01): synthetic 101 to 106 scenarios (worlds timerempty and tabbed), config-error
  cases 8 to 14; two runtime causes fixed (a timer failure with an empty message was reported as success; a macro object whose
  section header separates the name with a tab), three test-kit or reference causes fixed (config-error cases and worlds
  ignored delayed_gcode sections and their order; a rename onto a native command could not be said; the duplicate-mux text
  with its address is compared up to ` already registered (`), engine causes E28 and E29 recorded. RatOS totals unchanged:
  2199 of 2199, ratos_diff cases 936 match 936, `--effects-off` 2199 of 2199.

- Probe findings, third round (2026-12-01): synthetic 58 to 101 scenarios (the new world actions has 41, world
  delayed two more); six runtime or test-kit causes fixed (an empty `action_raise_error` message, the signatures of the four
  action_* functions, a non-string remote method and the JSON key mapping, a NUL byte in an error text, a remote call that
  `json.dumps` refuses, inf and NaN status values), two reference fixes (a fire job with no timer to fire, an effect that
  creates an object); engine causes E22 to E27 recorded. RatOS totals unchanged: 2199 of 2199, ratos_diff cases 936 match 936,
  `--effects-off` 2199 of 2199.
- Probe findings, second round (2026-12-01): world selfref added (synthetic 55 to 58 scenarios), one runtime fix (a variable
  that contains itself), two test-kit or reference fixes, engine causes E6 to E21 recorded. RatOS totals unchanged: 2199 of
  2199, ratos_diff cases 936 match 936, `--effects-off` 2199 of 2199.
- Probe findings (2026-12-01): worlds helpdesc, gcodeobj and nanwake added (synthetic 48 to 55 scenarios), two runtime fixes
  (an empty description is a help text; a NaN timer wake time is never due), three test-kit or reference fixes (printer.gcode,
  config-error cases in gcode_rt_diff, NaN in a golden stream). RatOS totals unchanged: 2199 of 2199, ratos_diff cases 936
  match 936; the engine causes E1 to E5 above are recorded only.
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
