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
| `runtime_oracle.py`, `effects.py`, `effects.json` | runtime oracle (Klipper-driven event streams), see "Runtime oracle" |
| `.venv/` | gitignored Python venv (Jinja2 2.11.3, MarkupSafe 1.1.1) |

## Runtime oracle

`runtime_oracle.py` drives Klipper's real `gcode.py` (`GCodeDispatch`, `GCodeCommand`), `gcode_macro.py`
(`PrinterGCodeMacro`, `GCodeMacro`) and `delayed_gcode.py`, unchanged, under the venv's CPython. The C++
macro runtime (`ph_gcode_rt`) replays the same scenarios and must produce the same event stream. Only the
printer, the reactor (virtual clock and a recording mutex), the webhooks object and a recorder for every
non-macro command are ours. Everything in the committed scenarios is written for this project; nothing is
RatOS text.

```
host/tools/ratos_oracle/.venv/bin/python -I host/tools/ratos_oracle/runtime_oracle.py --synthetic --update [--world W]
host/tools/ratos_oracle/.venv/bin/python -I host/tools/ratos_oracle/runtime_oracle.py --synthetic --check  [--world W]
host/tools/ratos_oracle/.venv/bin/python -I host/tools/ratos_oracle/runtime_oracle.py --probe DIR           (see "Probe mode")
host/tools/ratos_oracle/.venv/bin/python -I host/tools/ratos_oracle/runtime_oracle.py --list-unknown WORLD
host/tools/ratos_oracle/.venv/bin/python -I host/tools/ratos_oracle/runtime_oracle.py --export-macros WORLD [--out FILE]
```

`--check` regenerates every stream, requires two generations to be byte-identical, runs the assertion
functions (`assert_post_state` on every stream, plus the per-scenario ones), compares with the files in
`host/test/gcode_rt/scenarios/expected/` and with `scenarios.sha256`, rejects files without a scenario, and
fails with `python <found> != <manifest>` when the running major.minor differs from the manifest's first line.
It also checks that the not-ready text of `effects.json` equals `message_startup` of the pinned `klippy.py`
(read with `ast`). `--update --world W` rewrites only that world's goldens; every other golden stays
byte-identical. `--list-unknown WORLD` prints every command name the world's scenarios dispatched while ready
that nothing handled (neither macro, builtin, recorder nor an `effects.json` entry). `--export-macros WORLD`
prints `macros_raw.json` (see below) for a world that has a `cfg`. `--synthetic --update` also writes
`expected/<world>.macros_raw.json` for every world with a cfg (the C++ side reads that file instead of a config
loader; the cfg text is written for this project, so the file is committed) and `expected/config_errors.json`
(`--world bare` or no `--world`); `--check` regenerates both and compares them with the disk and the manifest.

### Probe mode: your own macro worlds, on both sides

`--probe DIR` treats a scratch directory exactly like `host/test/gcode_rt/scenarios/`: same formats (`worlds.json`,
`scenarios.json`, `worlds/*.cfg`, ctx files, optional `config_errors.json`), same code path as `--synthetic --update`
(`generate()` and `generate_artifacts()`, with the directory globals pointed at DIR). It writes
`DIR/expected/<id>.jsonl` for every scenario and `DIR/expected/<world>.macros_raw.json` for every world with a cfg
(and `expected/config_errors.json` when DIR has `config_errors.json` and a world `bare`), and nothing else: no
manifest, no committed file is touched. On the C++ side `gcode_rt_diff --synthetic --dir DIR` loads the same
directory with the same loader and comparison as `--synthetic`; for every mismatching scenario it prints the index
and kind of the first differing event and both events, to the terminal only. Exit status 0 means all scenarios match
and there are no state violations and no leaks. `--chaos S` works as in `--synthetic`.

`--id ID` selects a scenario of the directory (the self-test then also uses only selected scenarios, so a scenario that
crashes the process is run only when selected). A scenario that throws is that scenario's `MISMATCH` with the exception
text; the three events after the first difference are printed too (a failed render's error text is among them).
`--progress` prints `running ID` to stderr before each scenario, so a crash that no handler catches names its scenario.
The self-test uses the first selected scenario that runs, matches its golden and has two events, so the first
scenario of a probe directory may differ or throw. An `overrides` entry that names a section that is not a macro of the
world (the key is `gcode_macro NAME`) or a value that is not a Python literal stops the oracle with `FAILED: scenario X: ...`.

Config-error cases of a probe directory are cases of `config_errors.json` in it (`[{"id": ..., "cfg": "<cfg text>"}]`,
one cfg per case; a world named `bare` must exist). The oracle writes `DIR/expected/config_errors.json` (stage and
message) for them and `gcode_rt_diff --synthetic --dir DIR` compares it too (the same check as the
`config_errors_match_oracle` test, one record per case), printing `config-error cases N  match M  mismatch K` and a
`CONFIG-ERROR MISMATCH ...` line for each difference; any difference makes the exit status 1.

A golden stream that cannot be read is that scenario's mismatch (`golden stream unreadable`), not the end of the run. A
non-finite float of a stream (the wake time of `UPDATE_DELAYED_GCODE DURATION=nan`) is the tagged object
`{"__nonfinite__": "nan"}` on both sides.

A `fire` job needs a timer that exists: timers are registered by `klippy:ready`, so a scenario with `"ready": false`
(or a `fire` of a name that is no `delayed_gcode` section of the world) has nothing to fire. That is the author's mistake
like the ones above: the oracle stops with `FAILED: scenario X: fire: no timer ...` (it names the scenario) and writes no
golden for any scenario of the directory, so fix or remove that scenario. The state before `klippy:ready` (no timer
registered, `UPDATE_DELAYED_GCODE` refused) is probed with `advance` and `console` jobs.

A world must load: a cfg that fails to load (a rename of a command that does not exist, say) stops the oracle with
`FAILED: scenario X: world W does not load: ...`. A config that is meant to fail goes into `config_errors.json`, one cfg
per case, and every case must fail.

Keep probe directories under `host/test/gcode_rt/probe/` (gitignored): the cluster copy made by
`host/tools/jogelab-test.sh` then carries them, at `$HOSTSRC/test/gcode_rt/probe/<name>`. Never put RatOS text into
one that you commit elsewhere.

A complete example (the files below are exactly what was run; the real Klipper result is in the output):

```
mkdir -p host/test/gcode_rt/probe/demo/worlds
cp host/test/gcode_rt/scenarios/ctx_small.json host/test/gcode_rt/probe/demo/
```

`probe/demo/worlds.json`: one world; `recorders` lists the commands that are not macros (each becomes a recorder
that logs the command with its parameters).

```json
{"mine": {"cfg": "worlds/mine.cfg", "ctx": "ctx_small.json", "recorders": ["P_HELLO"],
          "effects_extra": {}, "skip_global": false}}
```

`probe/demo/worlds/mine.cfg`: two macros.

```
[gcode_macro GREET]
variable_count: 0
gcode:
    SET_GCODE_VARIABLE MACRO=GREET VARIABLE=count VALUE={printer["gcode_macro GREET"].count + 1}
    P_HELLO WHO={params.WHO|default("world")} N={printer["gcode_macro GREET"].count}

[gcode_macro GREET_TWICE]
gcode:
    GREET WHO=Ann
    GREET
```

`probe/demo/scenarios.json`: three scenarios (the third makes the second `P_HELLO` fail, as an injection).

```json
[
 {"id": "greet_once", "world": "mine", "ready": true, "start": 1000.0, "ctx_patch": {}, "overrides": {}, "injections": [],
  "jobs": [{"kind": "console", "text": "GREET WHO=Bob"}]},
 {"id": "greet_twice", "world": "mine", "ready": true, "start": 1000.0, "ctx_patch": {}, "overrides": {}, "injections": [],
  "jobs": [{"kind": "console", "text": "GREET_TWICE"}]},
 {"id": "greet_fails", "world": "mine", "ready": true, "start": 1000.0, "ctx_patch": {}, "overrides": {},
  "injections": [{"cmd": "P_HELLO", "nth": 2, "message": "hello failed", "kind": "command"}],
  "jobs": [{"kind": "console", "text": "GREET_TWICE\nP_HELLO WHO=after"}]}
]
```

The two commands: the reference on the laptop, the C++ tool on the cluster (never compile on the laptop).

```
host/tools/ratos_oracle/.venv/bin/python -I host/tools/ratos_oracle/runtime_oracle.py --probe host/test/gcode_rt/probe/demo
host/tools/jogelab-test.sh --name probe --target gcode_rt_diff \
    --run './gcode_rt_diff --synthetic --dir $HOSTSRC/test/gcode_rt/probe/demo'
```

Expected output of the first command (the second line of `ls DIR/expected` lists what it wrote: `greet_fails.jsonl`,
`greet_once.jsonl`, `greet_twice.jsonl`, `mine.macros_raw.json`):

```
probe <abs path>/host/test/gcode_rt/probe/demo: wrote 3 scenarios and 1 other files to <abs path>/.../demo/expected
```

Expected output of the second (the numbers after "(synthetic scenarios," vary; the maxima lines are printed too):

```
self-test: ok (corrupted event N of M reported as mismatch 1 at index N)
scenarios 3  match 3  mismatch 0  state-violations 0  leaks 0
(synthetic scenarios, 0.0 s)
```

The `greet_twice` golden stream shows what the macros did: `GREET` prints `N=0` for its first call although
`SET_GCODE_VARIABLE` ran before it, because the whole template is rendered before any of its lines runs; the second
call prints `N=1`. If the two sides disagreed (here: the golden was edited so that the second call says `N=9`), the
tool prints a block like this for every such scenario, and exits with status 1:

```
MISMATCH greet_twice: first difference at event 9, kind cmd [line{P_HELLO WHO=world N=#}]
  expected: {"e":"cmd","cmd":"P_HELLO","line":"P_HELLO WHO=world N=9","raw":"WHO=world N=1",...}
  got:      {"e":"cmd","cmd":"P_HELLO","line":"P_HELLO WHO=world N=1","raw":"WHO=world N=1",...}
scenarios 3  match 2  mismatch 1  state-violations 0  leaks 0
```

### Files (`host/test/gcode_rt/scenarios/`)

- `worlds.json`: `{"<world>": {"cfg": "worlds/x.cfg" | null, "ctx": "ctx_small.json", "recorders": [names],
  "effects_extra": {command: [ops]}, "skip_global": bool}}`. `skip_global` registers only the world's own
  recorders and `effects_extra`, not the commands of `effects.json`.
- `ctx_small.json`: `{"printer": {...}}`, the status tree served to templates. The recorders mutate it.
  The tree is the model's whole world: an effect (`set`) or a `ctx_patch` that names a path under an object the
  file does not hold creates that object, and templates see it as `printer["<object>"]` from then on, on both sides
  (the oracle's `lookup_object` falls back to the live tree). Klipper has no such thing, its objects are fixed at
  config load, which is why the real RatOS contexts hold every object a macro reads.
  A number that JSON cannot hold (an infinite or NaN temperature) is the tagged object
  `{"__nonfinite__": "nan" | "inf" | "-inf"}` in `ctx_patch`, in ctx files and in streams (as the timer wake time already
  was); a bare `NaN` or `Infinity` token, which Python's json writes by default, is refused by the oracle with
  `FAILED: <file>: the bare token ...`, because the C++ loader cannot read it and would stop the whole run.
- `scenarios.json`: array of `{"id", "world", "ready", "start", "ctx_patch", "overrides", "injections", "jobs"}`.
  Jobs: `{"kind":"console","text"}` (`_process_commands` of the lines inside the mutex, need_ack true),
  `{"kind":"script","text"}` (one `gcode.run_script`), `{"kind":"advance","to"}` (fires every timer with
  wake time <= to in `(waketime, registration)` order, each with `eventtime == waketime`, clock left at
  `max(clock, to)`), `{"kind":"fire","timer":"<section>"}` (one timer callback now). Injections:
  `{"cmd": name | "*", "nth", "message", "kind": "command" | "internal"}`, counted per recorder dispatch from 1
  (`*` counts all), by the name the handler sees.
- `expected/<id>.jsonl`, `scenarios.sha256`: the goldens and their manifest (the manifest also lists the
  `expected/*.json` files below).
- `worlds/<name>.cfg`: the macros of a world (Klipper config syntax). `worlds/basic.cfg` and `worlds/rename.cfg`
  are the Task 16 worlds. Extended commands take `KEY=value` parameters only, so a recorder line in a macro is
  written `P_A WHO=ONE`, not `P_A ONE` (that is a `Malformed command`).
- `config_errors.json`: `[{"id", "cfg"}]`; each cfg text is loaded into the world `bare` with the real classes.
  `expected/config_errors.json` holds `{"id", "stage", "error", "raw"}` per case: `stage` is `load` (while the
  sections are built) or `connect` (`klippy:connect`, where a `rename_existing` takes over), `error` is the text of
  the `configfile.error`, and `raw` is the macros_raw structure of that cfg (the C++ side loads it). The texts whose
  reason is Python's own (`Option ... is not a valid literal: <reason>`, `Error loading template '...': <reason>`)
  are stored cut right after the colon and space, because the reason holds an object address or a parser message. A duplicate-mux text is stored cut right after ` already registered (` (it formats a dict of bound methods). A case
  may carry `"natives": [names]`: those recorders stay registered although a macro renames onto them ("rename target
  already exists"); the record repeats `natives`.
- `expected/<world>.macros_raw.json`: the macros_raw structure (below) of a world's cfg.
- `effects.json` (next to the oracle): constants and the table `command -> [ops]`. Ops: `set`, `set_param`,
  `home`, `move`, `save_state`, `restore_state`, `fail`, `wait` (no effect in Python; the C++ side yields a
  Wait of that kind), `script` (last op only). `effects.py` is the Python interpreter, using the real
  `get_float/get_int/get`. `shutdown_suffix` is `""` because the pinned `invoke_shutdown` stores the message
  as is (notes N1).

### Event stream (one JSON object per line, compact separators, keys in this order)

| event | fields |
|---|---|
| `mutex` | `op` acquire/release |
| `job` | `kind` console/script, `ok`, `error`; emitted AFTER the mutex release of that job. A timer's script is a `script` job; a failed timer render emits none (its `timer fired` carries the error) |
| `macro` | `phase` enter/exit, `name` (alias); exit is emitted on error too |
| `cmd` | `cmd` (name as the handler sees it), `line`, `raw`, `params` `[[k,v]...]`, `depth` (macros active), `fx` `{path: value}`; emitted after the effects were applied and before a final `script` op runs |
| `inject` | `cmd`, `nth` (no effects, no `cmd` event) |
| `say` | `text`: every `respond_raw` (`ok`, `ok T:0`, `// ...`, `!! ...`), multi-line texts in one event |
| `event` | `name` gcode:command_error (sent by the dispatcher) or klippy:shutdown |
| `shutdown` | `msg` as given to `invoke_shutdown`; order inside one shutdown: `shutdown`, `event klippy:shutdown`, then the dispatcher's `say // Klipper state: Shutdown` |
| `vars` | `macro` (section as written), `changed` `{var: repr}`; after every render attempt of that macro (failed or not) and after `SET_GCODE_VARIABLE`, only if something changed since the last snapshot |
| `timer` | `op` register/update/fired, `timer` (section), `at` (null = NEVER), `error` |
| `remote` | `method` (the object the template passed: None, a number, a list are written as JSON, not turned into text), `kwargs` (keys as `json.dumps` writes them: None is `null`). The model has one client that registered every method and encodes the call as `ClientConnection.send` does (`webhooks.py:270-278`): a value `json.dumps` refuses (an Undefined, a bound method, a container that holds itself, a key that is not a str, int, float, bool or None) sends nothing and is a `shutdown` with `json encoding error: <TypeError text>`; the macro's later lines then meet a shut-down printer |
| `restart` | `kind` (`restart`/`firmware_restart`); the real `request_restart` is replaced, it needs a toolhead |
| `caught` | `error`: a `catch` script op stopped a CommandError |
| `final` | `vars` (`{section: {var: repr}}` that differ from the initial state, sorted), `status` (`{a/b/c: value}` leaves that differ from the initial ctx, sorted), `idle` `{mutex_held, in_script}` |

Python tuples inside `fx`, `status` and `kwargs` are written as `{"__tuple__": [...]}` (`contexts.tag_tuples`).
The ready message (`say // Klipper state: Ready`) opens the stream of a ready world. A world with
`ready: false` never sends `klippy:ready`, so the dispatcher stays on the base table and the state message
is the not-ready text.

Recorders are registered through the real `register_command` as ready-only commands (never
`when_not_ready`), so before ready every recorder name reaches `cmd_default` and raises the state message.
A name that a macro of the world's cfg renames to is never registered as a recorder (`handle_connect`
registers it, `gcode.py:131-133` would raise otherwise).

### `macros_raw.json` (`--export-macros`)

`{"macros": [{"section", "gcode", "variables": [[name, raw text]...], "rename_existing": str | null,
"description"}], "delayed": [{"section", "gcode", "initial_duration"}]}` in config order, read with
`raw=True` from the same `configparser` object Klipper builds. The files of the synthetic worlds and the `raw` of
the config-error records also hold `"order"`: the section names of both kinds in config order (a `delayed_gcode` section
and a `gcode_macro` section interleave in Klipper's load order); the RatOS file has none.

### The RatOS world (`--ratos`)

```
host/tools/ratos_oracle/.venv/bin/python -I host/tools/ratos_oracle/runtime_oracle.py --ratos --generate
host/tools/ratos_oracle/.venv/bin/python -I host/tools/ratos_oracle/runtime_oracle.py --ratos --check
host/tools/ratos_oracle/.venv/bin/python -I host/tools/ratos_oracle/runtime_oracle.py --ratos --sensitivity
host/tools/ratos_oracle/.venv/bin/python -I host/tools/ratos_oracle/runtime_oracle.py --list-unknown ratos
```

The world `ratos` runs the real classes over the whole config set of `oracle.read_config_set` (the merged RatOS
files for the V-Minion) and the recorded contexts `golden/ctx_{cold,ready,printing}.json` (tuples read back as
real tuples). It is generated, never committed: its inputs and outputs are RatOS text (`host/test/ratos/golden/`,
gitignored, rebuilt by `make_golden.py`, hashed in `golden.sha256`). Each scenario builds a fresh `World`; only
what is read-only is shared between scenarios (the parsed config, the compiled Jinja templates, the contexts), so
a generation takes about three minutes. One `World` that is `reset()` would be faster but would have to prove
that nothing survives between scenarios, and a fresh `World` needs no such proof.

Output files (`host/test/ratos/golden/`):
- `macros_raw.json`: the macros_raw structure of the whole set, in config order (what the C++ side loads).
- `scenarios.json`: a JSON array, one scenario per line, the keys of the synthetic format plus `family` and `ctx`
  (the name of the recorded context, which replaces `world`'s ctx file): `{"id", "world": "ratos", "family",
  "ctx", "ready", "start", "ctx_patch", "overrides", "injections", "jobs"}`.
- `streams.jsonl`: `{"id", "events": [...]}` per scenario, the event stream above.
- `streams_noeffects.jsonl`: the same scenarios with every effect op disabled (the recorders stay). Compared with
  the stream above it shows how much the effects table decides (`--sensitivity`).

Scenario families (ids):
- `case`: one per case of `cases.jsonl`, id = the case id (936). The job is the case's console line, or a `fire`
  of the delayed timer for a `delayed_gcode` case. `overrides` holds, for every `gcode_macro X` object of the ctx,
  each variable whose ctx value differs from the default's JSON image, as the Python `repr` of the ctx value.
- `fault:<macro>:<ctx>:<n>`: the hand case of START_PRINT (`slicer-full`) in `ready`, of END_PRINT in `ready`,
  and of PAUSE, RESUME and CANCEL_PRINT in `ready` and `printing`, with the injection
  `{"cmd": "*", "nth": n, "message": "inject failed", "kind": "command"}` for every `n` from 1 to the number of
  recorder calls of the uninjected run.
- `perturb:<macro>:<ctx>:<seed>`: every `gcode_macro` section (not the delayed ones), ctx `ready` and `printing`,
  seed 1 to 3. The line is the macro's `allparams` line with each parameter dropped with probability 1/3 and each
  kept value drawn from `0 1 -1 7 0.5 215 abc yes` (the bare command when the macro has no `allparams` case or all
  are dropped), and `ctx_patch` replaces, with probability 1/6 per leaf, every bool leaf (flipped), int leaf (one
  of 0 1 2 100) and float leaf (times one of 0.0 0.5 2.0 10.0) of the ctx that is not inside a tuple or list.
  The generator is `gen_vectors.XorShift32` seeded `20261126 + 7919*seed + 104729*k` (`k` = index of
  `(macro, ctx)` in the sorted list); draws are in a fixed order: the parameters by name (a drop draw modulo 3,
  then for a kept one a value draw modulo 8), then the ctx leaves by path (a draw modulo 6; if it is 0 one more
  draw modulo 4 for an int or a float). The numbers 1,128 and 135 are computed by the generator, not typed.

Counting the macros: the plan says 188 macros and 5 delayed templates, `macros.json` has 193 entries, and a
plain grep of the config tree finds 198 `[gcode_macro` headers. They agree: `read_config_set` reports the headers
it met in the files of the set (198, ten of which redefine a section that an earlier file had already defined),
188 distinct `gcode_macro` sections and 5 `delayed_gcode` sections; `macros.json` has one entry per distinct
section (188 + 5 = 193), and `--ratos --check` asserts these equalities before any count is used.

`--ratos --check` asserts: the Python major.minor equals `scenarios.sha256`'s; the counts above; the 15 rename
pairs of the raw config equal notes N3 (as a mapping: the merged config set connects them in another order than
N3 lists them) and each base has a recorder entry in `effects.json` (read from the raw config, because
`--list-unknown` sees only names a scenario dispatched); `assert_post_state` on every stream; every override text
round-trips through `ast.literal_eval`; no `// Unknown command:` in a ready-context `case` stream; the maximum
macro nesting is at most 16 (kMaxFrames is 32; the value is printed); no traditional command line holds a
non-ASCII character that Python's `upper()` or `strip()` would treat differently from the C++ ASCII-only ones;
no internal error in any stream; two generations are byte-identical and equal the files on disk.

`effects.json` has a top-level `"why"` object next to `"commands"` (the C++ loader ignores it): one sentence per
command that was added for this world, saying what the command is and why its ops are what they are. The 15
rename bases are recorders with empty ops; the renamed originals (`PAUSE_BASE`, `M84.1`, ...) are not registered
as recorders (their entries are found by the dispatched name, as for `M104.1`), and where a template reads the
status key that such a command changes, the entry carries the op. The commands that RatOS's Python extensions
register (`ratos.py`, `named_offsets.py`, `ratos_homing.py`, `gcode_shell_command.py`) are recorders on both
sides; the plan does not port them.

