# RatOS Jinja2 oracle

Renders the real RatOS V-Minion macros through **Klipper's own `gcode_macro.py` and real Jinja2**
and records the results as golden cases, so that the C++ template engine (Stage 1) can be
tested against what Klipper really produces.

Nothing generated from RatOS text is committed. RatOS's config files carry no licence (no
LICENSE/COPYING file anywhere in the pinned Rat-OS/RatOS-configurator tree), so they and every
golden output derived from them live in gitignored directories. What is committed is code, plus
two hash manifests that let anyone rebuild and verify the same bytes.

## Run it

```
python3 host/tools/ratos_oracle/make_golden.py            # from nothing: fetch, venv, generate, verify
python3 host/tools/ratos_oracle/make_golden.py --update   # same, but rewrite golden.sha256
python3 -I host/tools/ratos_oracle/oracle.py --check      # regenerate in memory, compare with disk, print counts
host/tools/ratos_oracle/.venv/bin/python host/tools/ratos_oracle/oracle.py \
    --eval '<template text>' --ctx ready [--param NAME=VALUE ...] [--macro NAME]
```

`make_golden.py` needs only the system `python3` (3.12, no jinja2) and the authenticated `gh` CLI.
It (1) runs `fetch_refs.py`: downloads the pinned files into `host/test/ratos/ref/` and verifies
them against `refs.sha256`; (2) creates `host/tools/ratos_oracle/.venv` with the Jinja2 and
MarkupSafe versions pinned in Klipper's own `scripts/klippy-requirements.txt`; (3) runs
`oracle.py --generate`, which writes `host/test/ratos/golden/`; (4) verifies `golden.sha256`.
Generation is deterministic (see "Determinism"): two runs give byte-identical files.

`--eval` prints exactly what Klipper's Jinja renders to stdout (no newline added). A render
error goes to stderr as Klipper would word it (`Error evaluating 'eval': ...`) with exit status
1; `action_*` calls go to stderr as `ACTION ["name", arg]` lines. `--macro NAME` puts that
macro's variables in scope, as inside the macro. `params.X` values are strings, as in Klipper.
Use it to get expected strings for unit tests, for example:

```
oracle.py --eval '{ 7 // -2 } { -7 % 3 } { 2.5|round } { 3.5|round } { 0.1+0.2 }'    ->  -4 2 2.0 4.0 0.30000000000000004
```

## Pinned versions actually used

| Thing | Pin |
|---|---|
| RatOS config | Rat-OS/RatOS-configurator `9a820c035a4f112a5c78087ab343b5523be62831`, `configuration/` |
| Klipper (RatOS fork) | Rat-OS/klipper `2817b348e23c779b68ae5f27f2b9b9af8cfcf0da` (2817b348, branch ratos/v2.1.x) |
| Klipper modules used, unchanged | `klippy/extras/gcode_macro.py`, `klippy/configfile.py`, `klippy/gcode.py`, `klippy/extras/delayed_gcode.py` |
| Jinja2 | **2.11.3** (that is what `klippy-requirements.txt` pins; it installs and runs on Python 3.12) |
| MarkupSafe | **1.1.1**, pure-Python (`markupsafe._native`); see below |
| Python | 3.12.3 here (`greenlet` etc. in that requirements file are not needed) |

**The reference interpreter matters in one place.** CPython 3.12 made `sum()` of floats compensated, so
`{[0.1, 0.2, 0.3]|sum}` is `0.6` under this oracle and `0.6000000000000001` under CPython 3.11 and older (Raspberry
Pi OS Bookworm, which RatOS hosts run, has 3.11). kjinja follows 3.11 there; the golden set has no float `sum`.

Jinja2 2.11.3 semantics are the standard for the C++ engine, not Jinja 3.x. The oracle imports
the real modules and mocks only what they call on the printer (`MockPrinter`, reactor, webhooks).
`gcode_macro.GetStatusWrapper`, `TemplateWrapper`, `PrinterGCodeMacro` (which owns
`jinja2.Environment('{%', '%}', '{', '}')` and the `action_*` functions), `GCodeMacro`,
`DelayedGcode`, `configfile.ConfigFileReader` / `ConfigWrapper` and `gcode.GCodeDispatch` /
`GCodeCommand` are Klipper's own code. Importing them worked directly; no fallback was needed.

MarkupSafe 1.1.1 has an optional C speedup. This repo's rule is that nothing is compiled on the
laptop, so `make_golden.py` installs it with `CC=/bin/false --no-cache-dir`, which makes the
extension build fail and MarkupSafe fall back to its pure-Python implementation (same behaviour,
only slower; autoescaping is off in Klipper's environment anyway). It then checks that
`markupsafe.escape` comes from `markupsafe._native`.

## The config set and the include order

**Is the 30-file default set right?** The set is the V-Minion + BTT SKR 2 (STM32F429) default, and
it still matches the pinned repo (all 30 paths fetched at the pinned commit are byte-identical to
the research copies). But a real install does not include all 30 as files. A real install gets a
`printer.cfg` containing `[include RatOS.cfg]` (Configurator template `initialPrinterCfg`), and
`RatOS.cfg` is **generated** by `src/templates/printers/v-minion.ts` from the printer choice:

* `boards/rpi/config.cfg` is included first.
* The control board is **not** included as a file. `boards/btt-skr-2-429/config.cfg` and
  `config-3z.cfg` are read by the Configurator only for pin metadata, and it generates a
  `[board_pins]` alias block. They contain no macros.
* `homing.cfg`, `macros.cfg`, `shell-macros.cfg` (renderBase), then
  `printers/v-minion/v-minion.cfg` (which starts with `[include ../base.cfg]`) and
  `printers/v-minion/macros.cfg`.
* The extruder (`extruders/lgx-lite.cfg`) and hotend (`hotends/dragonfly.cfg`) files are pasted
  inline with comments, includes and driver sections stripped. Neither contains a macro.
* `sensors/rpi-adxl345.cfg` (renderInputShaper, because the accelerometer is on the Pi) and
  `z-probe/probe.cfg` (renderProbeIncludes).
* The part cooling fan section, `[resonance_tester]`, stepper and driver sections, speed limits
  and the `[gcode_macro RatOS]` overrides are **generated text**, not files from the set, so
  `4pin-fans/part-cooling-fan-25khz.cfg`, `printers/v-minion/input-shaper-xy.cfg`,
  `sensors/adxl345.cfg` and the board `config*.cfg` are in the 30-file set but are not part of a
  real include chain. Every file that defines a macro (homing.cfg, macros.cfg, macros/*.cfg,
  shell-macros.cfg, printers/v-minion/macros.cfg, z-probe/probe.cfg) *is* in the chain, so the
  macro census is unaffected by this.
* The Configurator also generates `[gcode_macro T0]` (renderToolheadMacro) and, in printer.cfg, the
  user's `[gcode_macro RatOS]` overrides. T0 is not in the 30 files; the contexts carry its
  variables as a printer object only (see below), and it is **not** one of the macros in
  `macros.json`.

**Include order used** (`contexts.INCLUDE_ORDER`, mirrors the generated `RatOS.cfg`):

```
boards/rpi/config.cfg
homing.cfg
macros.cfg                    -> its first line [include macros/*.cfg] runs first: macros/*.cfg sorted by name
                                 (calibration, chamber_filter, chamber_heater, heatsoaking, led_control,
                                  load_filament, mesh, overrides, parking, priming, unload_filament,
                                  user-hooks, util), then the body of macros.cfg
shell-macros.cfg
printers/v-minion/v-minion.cfg   -> [include ../base.cfg] first
printers/v-minion/macros.cfg
extruders/lgx-lite.cfg           -> includes ../steppers/ldo/36sth20-1004ahg/24v-0.7a-e.cfg
hotends/dragonfly.cfg
sensors/rpi-adxl345.cfg
z-probe/probe.cfg
<overlay>                        small block of our own text standing in for printer.cfg / generated sections
```

The reader is Klipper's `ConfigFileReader.build_fileconfig_with_includes`, so `#` comments are
stripped, includes (with globs, sorted) apply linearly, and a later section with the same name
merges over an earlier one option by option (`RawConfigParser(strict=False)`). The synthetic
root file is never read from disk; it is built from `INCLUDE_ORDER`.

**Overlay** (`contexts.GENERATED_OVERLAY`): `[mcu]`, `[printer]` speed limits, `[tmc2209 stepper_x/y/z]`
`run_current`, `[probe] z_offset`, `[gcode_macro RatOS]` travel speed and bed margins, `[save_variables]`.
Macros read these through `printer.fastconfig`, so without them they would fail in ways the real
machine would not. They are our own numbers for a default 180 mm V-Minion and are not counted as
macro sections.

### Counts

* `[gcode_macro]` sections in the 30-file set: **198** (same as the earlier census).
* Distinct macro names after merging: **188**. All 10 merged-away sections are `[gcode_macro RatOS]`,
  which is defined 11 times (homing.cfg, macros/chamber_filter, chamber_heater, heatsoaking, led_control,
  mesh, parking, priming, unload_filament, util, and z-probe/probe.cfg) and merged into one variable bag;
  its `file` in macros.json is `macros/util.cfg`, the file that supplies `gcode:`.
* `[delayed_gcode]` sections: 5 (all distinct). `macros.json` has 193 entries (188 + 5).
* Total sections in the merged config: 232 (227 from the set plus 5 only the overlay adds).
* No two macro names collide when upper-cased.

## Output files (`host/test/ratos/golden/`, gitignored)

All JSON is UTF-8, `ensure_ascii=false`, `\n` line ends. Key order is **insertion order, not sorted**:
deliberately, because it is Klipper's own order (config order for `variables`, `settings`, `config`)
and macros iterate it (`printer["gcode_macro RatOS"].items()` in ECHO_RATOS_VARS). The C++ JSON
reader must keep object key order. Generation is deterministic, so the order is stable.

**`macros.json`**: `{"<NAME>": {...}}`, keys sorted. `NAME` is the macro name upper-cased (the G-code
command, `name.upper()` as Klipper does), or `"delayed_gcode <name>"` for the 5 delayed templates.
Each value: `gcode` (the template text exactly as `config.get('gcode')` hands it to Jinja: comments
stripped, continuation lines joined with `\n`, indentation kept), `variables` (the config default of
each `variable_*`, parsed with `ast.literal_eval`, as a JSON object; `{}` for delayed_gcode),
`rename_existing` (string or null), `file` (the file that supplies the final `gcode:`, relative to
`configuration/`) and `files` (every file that defines a section of that name, in order).

**`ctx_cold.json`, `ctx_ready.json`, `ctx_printing.json`**: `{"printer": {object name: status}}`, plain
JSON. A missing printer object or key is simply absent, so Jinja sees `Undefined`.

* `configfile`: `config` (Klipper's own raw status: `{section as written: {option: raw string}}`,
  every section in the set), `settings` (`{lower-case section: {option: value}}`), `warnings: []`,
  `save_config_pending: false`, `save_config_pending_items: {}`.
* `fastconfig`: the same `settings`, `config`, `warnings`.
* `settings` values: for `gcode_macro` and `delayed_gcode` sections exactly what Klipper's access tracking
  records while the real classes read their options, so `gcode`, `description` (default
  `G-Code macro`), `rename_existing` and every `variable_*` are the **raw strings** `config.get` returns
  (this is what makes `printer.fastconfig.settings["gcode_macro ratos"].variable_x` behave as on a real
  printer), and `initial_duration` is a float. Every other section: each option typed int, then
  float, then string (`typed()` in contexts.py).
* every `"gcode_macro NAME"` object: its variables (188, in config order). Startup macros' effects are
  applied in all three contexts (`printable_x_max/y_max` 180.0, `calculated`/`completed` true).
  In `printing`, `is_printing_gcode` is true and `_ON_LAYER_CHANGE.layer_number` is 5.
  Plus `"gcode_macro T0"` (Configurator-generated; variables only).
* `toolhead`, `gcode_move`, `extruder`, `heater_bed`, `fan`, `probe`, `print_stats`, `pause_resume`,
  `virtual_sdcard`, `webhooks`, `idle_timeout`, `ratos`, `named_offsets`, `save_variables`, `bed_mesh`,
  plus `display_status`, `exclude_object`, `firmware_retraction`, `skew_correction`,
  `heater_fan toolhead_cooling_fan`, `controller_fan controller_fan`,
  `temperature_sensor raspberry_pi`.
* Absent on purpose (the default V-Minion has none): `dual_carriage`, `z_tilt`, `quad_gantry_level`,
  `beacon`, `extruder1`, `gcode_macro T1`, `heater_generic chamber_heater`, `fan_generic *`,
  `temperature_sensor chamber`, `output_pin chamber_heater_pin`, `filament_switch_sensor *`,
  `neopixel *`, `rmmu_hub`.
* `cold`: nothing homed, extruder and bed 21 C target 0, idle, no mesh. `ready`: homed `xyz` at
  X90 Y90 Z10, extruder 215/215, bed 60/60, idle_timeout `Ready`, print_stats `standby`, mesh loaded.
  `printing`: as `ready`, plus `print_stats.state` `"printing"`, `virtual_sdcard.is_active` true,
  idle_timeout `Printing`, part fan 0.4.
* Machine limits: X/Y 0..180, Z -5..180 (from `[stepper_*]` in the set), max_velocity 200, max_accel
  3000, minimum_cruise_ratio 0.5, square_corner_velocity 5.

**`cases.jsonl`**: one object per line:

```
{"id","macro","ctx","line","params","rawparams","ok","kind","out","error","exc_type","actions","lossy"}
```

* `id`: `<MACRO>|<ctx>|noparams`, `|allparams`, or `|hand:<label>`.
* `line`: the G-code line that produced `params`/`rawparams`; they were produced by the real
  `GCodeDispatch._process_commands` (extended commands via `_get_extended_params`, so keys are
  upper-cased and values are strings; traditional commands such as `M104 S215 T0` also carry the command
  letter, `{"M":"104","S":"215","T":"0"}`, exactly as Klipper builds it). `rawparams` is
  `get_raw_command_parameters()`. For a delayed_gcode template `line` is its name and `params` is `{}`.
* `ok`, `kind`: `ok`, `raise_error` (the template reached `action_raise_error`) or `exception` (any
  other Python exception). `ok` is `kind == "ok"`.
* `out`: when ok, the text Klipper's `GCodeMacro.cmd` passes to `gcode.run_script_from_command`
  (for a delayed_gcode, what `timer_gcode.render()` returns); otherwise `""`. Text rendered before a raising
  call is not emitted. Whitespace is Jinja's, untouched (no trim_blocks), so there are many blank lines.
* `error`: the message Klipper's `TemplateWrapper.render` builds, trailing newline kept:
  `Error evaluating '<section>:gcode': <module>.<Exception>: <msg>\n`; for `raise_error` that is
  `gcode.CommandError: <msg>`. `exc_type` is the original exception's `module.Class` for `exception`, else `""`.
* `actions`: `[["action_respond_info", msg] | ["action_raise_error", msg] | ["action_emergency_stop", msg] |
  ["action_call_remote_method", {"method": m, "kwargs": {...}}]]` in call order. (`action_emergency_stop`'s
  `msg` is the argument; Klipper wraps it as `Shutdown due to <msg>`.) Calls made before a later error are kept.
* Each macro runs from freshly deep-copied context data, so cases are independent.

Cases per macro and context: one with no parameters; one with every `params.NAME` the template
mentions (when there is at least one): `1` where it is passed to `|int`, `1.5` for `|float`,
the lower-case name otherwise, **except** `TOOLHEAD`, `T` and `INITIAL_TOOL`, which get `0` because the
V-Minion has one toolhead (tool 1 would only produce "no such object" errors; this is a deviation
from the plan's "1"). Plus hand-written slicer-style cases for START_PRINT (two variants), END_PRINT, PAUSE,
RESUME, CANCEL_PRINT, LOAD_FILAMENT, UNLOAD_FILAMENT, BED_MESH_CALIBRATE (two), M104 (two), M109,
SET_HEATER_TEMPERATURE (two). `G28`, `M140` and `M190` are **not macros in this set** (G28 is handled by
RatOS's Python `ratos_homing`; M140/M190 are Klipper built-ins), so no case exists for them.

## Lossy mappings (the C++ side must agree)

* **Python tuple -> tagged JSON object `{"__tuple__": [items...]}`.** `variable_*` options use `ast.literal_eval`,
  so `0.0,1.0,1.0` is a tuple. JSON has no tuple, so every plain Python `tuple` (not a namedtuple) in the contexts
  (`ctx_*.json`), in `macros.json` variables and in the recorded actions of `cases.jsonl` is written as an object
  with the single key `__tuple__` holding the items. The tag is unambiguous: no RatOS data has a dict whose only
  key is `__tuple__`. `oracle.py` turns the tag back into a real tuple when it loads a context (`contexts.untag_tuples`),
  and `ratos_diff` builds a real tuple value from it (and writes one back as the tag when it records an action
  argument), so both sides see the same type. Eight RatOS variables are tuples: `led_status_action/success/error/
  on/off/standby/heating/cooling`; the golden now renders them as Klipper does (`(0.0, 1.0, 1.0)` in
  `ECHO_RATOS_VARS`). Before this tag they were lists and 3 cases carried `"lossy": true`; the `lossy` field stays
  in the format and is 0 for every case (`oracle.py --check` prints the count). Changed 2026-11-26 (a deliberate
  oracle change: `golden.sha256` was rewritten with `make_golden.py --update`).
* `gcode.Coord` namedtuples (`toolhead.position`, `axis_minimum/maximum`, `gcode_move.*`, `named_offsets.*`)
  -> JSON objects `{x,y,z,e}`. The macros only use `.x .y .z`; indexing `position[2]` would differ.
* `ratos.safe_home_position` (a tuple in Klipper) -> 2-element list; the macros unpack it.
* Python `None` <-> JSON `null`; `True/False` <-> `true/false`; ints and floats stay distinct
  (`21.0` stays a float). Dict key order is preserved.
* No variable holds a non-string dict key, NaN, or a set.
* Klipper's own `settings` hold typed Python values (tuples for lists, etc.) only for options a module
  actually reads; here non-macro sections get a simple int/float/string typing instead, which is the plan's rule.

## Notes on comments

Klipper strips `#` comments from every line before parsing. The task brief says `;` stays; in fact
`configfile.py` creates `RawConfigParser(strict=False, inline_comment_prefixes=(';', '#'))`, so a `;`
preceded by whitespace is also stripped by configparser. The oracle uses Klipper's reader, so this is
whatever Klipper does by construction. In this config set there is no `;` left after `#` stripping, so it
makes no difference to any template.

## Unresolved cases

`--check` exits 0 only if every Python-exception case has a known, genuine cause. There are **no context
gaps**: every remaining exception is something the real Klipper would also raise.

Totals: 936 cases (579 no-parameter, 312 all-parameter, 45 hand-written). `ok` 807, `raise_error` 27, `exception` 102.
The same counts hold per context except where state changes the result.

Ready context, no parameters: 193 cases: **160 ok, 2 `action_raise_error`, 31 Python exceptions**. That is
82.9% ok, or 83.9% ok-or-genuine-raise: the plan's 90% target is not reached, and cannot be, because the
31 are macros that need a parameter (mostly internal `_HELPER` macros called by other macros with
arguments) and Klipper itself raises `UndefinedError` when they are called bare. They are valid golden
results (`ok=false`).

The two raise_error cases: `START_PRINT` (no `EXTRUDER_TEMP`), `USE_ADAPTIVE_HEATSOAK` (no beacon on this
printer).

The 31 ready/no-parameter exceptions, all `jinja2.exceptions.UndefinedError` on `params.<NAME>`, except where noted:

| Macro | Missing |
|---|---|
| `_AFTER_SET_GCODE_OFFSET` | Z_BEFORE |
| `_CLEANING_MOVE`, `_LOAD_FILAMENT`, `_LOAD_FILAMENT_FROM_COOLING_ZONE_TO_NOZZLE`, `_LOAD_FILAMENT_FROM_EXTRUDER_TO_COOLING_ZONE`, `_MOVE_TO_LOADING_POSITION`, `_ON_BOWDEN_FILAMENT_SENSOR_CLOG/_INSERT/_RUNOUT`, `_ON_FILAMENT_END`, `_ON_FILAMENT_SENSOR_BUTTON_PRESSED`, `_ON_TOOLHEAD_FILAMENT_SENSOR_CLOG/_INSERT/_RUNOUT`, `_PURGE_BEFORE_UNLOAD`, `_PURGE_FILAMENT`, `_UNLOAD_FILAMENT`, `_UNLOAD_FILAMENT_FROM_COOLING_ZONE_TO_EXTRUDER`, `_UNLOAD_FILAMENT_FROM_NOZZLE_TO_COOLING_ZONE`, `_IDEX_UNLOAD_FILAMENT` | TOOLHEAD |
| `_DEFAULT_LOAD_FILAMENT`, `_IDEX_LOAD_FILAMENT` | TEMP |
| `_NOZZLE_EXPANSION_COEFFICIENT_SANITY_CHECK`, `_START_PRINT_BED_MESH` | T |
| `_ON_LAYER_CHANGE` | LAYER |
| `_PARK` | X |
| `_RESET_GCODE_VARIABLES`, `_SHOW_GCODE_VARIABLES` | VARIABLES |
| `_START_PRINT_BEFORE_HEATING_BED`, `_START_PRINT_AFTER_HEATING_BED` | not a parameter: the template passes the not-yet-set variable `default_toolhead` as the fallback of `params.T`, so the `int` filter gets an Undefined and raises `'default_toolhead' is undefined` (a RatOS quirk; it works only when `T` is passed) |
| `delayed_gcode _CHAMBER_HEATER_CONTROL` | not a parameter: reads `printer['temperature_sensor chamber']` without a guard; there is no chamber sensor on this printer, and the timer is only armed (by `_CHAMBER_HEATER_ON`) when one exists |

The remaining 71 exception cases are the same macros in the other contexts, plus the all-parameter
cases whose cause is known: 84 cases in total are a required parameter missing, 6 a filament-sensor macro
(`_ON_FILAMENT_SENSOR_BUTTON_PRESSED`, `_ON_TOOLHEAD_FILAMENT_SENSOR_CLOG`: no filament sensor object on this
printer; Klipper calls them only from a sensor event), 6 the `default_toolhead` quirk, 3 the chamber timer,
and 3 `RESTORE_TOOLHEAD_SETTINGS` with `KEY=key` (not a key of its `cache` dict: a Python `KeyError`).
`START_PRINT` with placeholder (non-numeric) parameter values fails with `list object has no element 1`
in the all-parameter case; the slicer-style hand cases cover START_PRINT properly. `exception_cause()` in
oracle.py encodes these rules, and `oracle.py --check --list-failures` prints every non-ok case with its cause.

Printing every case: `host/tools/ratos_oracle/.venv/bin/python host/tools/ratos_oracle/oracle.py --check --list-failures`.

## Determinism

Same pinned inputs give byte-identical files: Python dict/insertion order only, no sets in output, no
timestamps, no absolute paths, no randomness; Jinja2/MarkupSafe are pinned. `golden.sha256` holds the SHA-256 of
each generated file; `make_golden.py` fails if a regeneration does not match, and `--update` rewrites it
(do that deliberately, after changing contexts.py or the oracle, and commit the new manifest). `refs.sha256`
is the same for the downloaded references (35 files: 30 RatOS config files, 4 Klipper modules, 1
requirements file); `fetch_refs.py --update` rewrites it.

## Files

| File | Role |
|---|---|
| `fetch_refs.py`, `refs.sha256` | fetch and verify the pinned references (gitignored `host/test/ratos/ref/`) |
| `make_golden.py`, `golden.sha256` | one command from nothing to verified golden files |
| `oracle.py` | mock printer around the real Klipper modules; `--generate`, `--check`, `--eval` |
| `contexts.py` | include order, overlay, the three printer contexts |
| `.venv/` | gitignored Python venv (Jinja2 2.11.3, MarkupSafe 1.1.1) |
