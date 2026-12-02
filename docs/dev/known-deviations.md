# Known deviations from real Klipper

Behaviour in this tree that differs from real Klipper (or from what a printer needs), which
someone wiring up a printer should know. This is a list of facts, not a to-do list. Last checked
2026-11-26 against branch `stage0-clean`.

## Fans and heaters

- `[controller_fan]` is driven by bed temperature here, not by stepper or heater activity as in
  Klipper. It is built as a `[heater_fan]` whose heater defaults to `heater_bed` (or `extruder` when there is no bed)
  and whose `heater_temp` defaults to 45 C. Klipper's own default is "run while any stepper is
  enabled or any listed heater is on, then idle for `idle_timeout`". The options `idle_timeout`,
  `idle_speed` and `stepper` are read and thrown away, so a config that sets them is accepted but
  does not behave as written.
- `[output_pin]` is digital only. `pwm`, `cycle_time`, `scale`, `hardware_pwm` and
  `maximum_mcu_duration` are accepted and ignored; the pin is a plain on/off output.
- `hardware_pwm` on a fan is also ignored (software PWM is used).

## Security

- There is no authentication on any web endpoint: the G-code console (`/gcode`), the printer.cfg
  editor (`/config`), the settings page, firmware update (`/update`) and file upload are open to
  anyone who can reach the ESP32. The slicer upload API ignores the API key that OrcaSlicer or
  PrusaSlicer asks for. The Moonraker websocket needs no token either.
- The access point is always on and its default password is the upstream one (`skipperflipper`,
  `CONFIG_SKIPPER_AP_PASSWORD`). Anyone who knows it, or can read this repository, can join and
  then control the printer, change its config or flash it.
- The touchscreen dashboard prints the access point password on the screen (tft_screen.c).
- The USB serial/JTAG port accepts G-code lines with no authentication (`usb_gcode_task` in main.c), so
  anyone with a cable has the same control.

## Build and hardware

- The build is configured for 8 MB flash (`tiers/skipper.defaults`, `CONFIG_ESPTOOLPY_FLASHSIZE_8MB`)
  on a chip that has 16 MB. The other 8 MB are unused. The base `sdkconfig.defaults` says 2 MB; the tier file overrides it.
- The motion engine has never printed a part. It has only been run against an RP2040 board
  (BTT SKR Pico); the SKR 2 (STM32F429) is untested, including its dictionary and pin names.
- Images built on the cluster are compile-tested only here (nothing was flashed or booted for this
  cleanup). They contain no Wi-Fi credentials; set them on the /settings page.

## Moonraker and slicer API shim

- Only a small part of the Moonraker API exists (server.info, printer.info, an object list and
  subscription, file upload, a few gcode calls). It is not Moonraker: there is no database, no
  update manager, no authorisation, no webcam or power components. Mainsail is not expected to work with it yet.
- `/server/info` and `/printer/info` now report the real link state (ready only when the board is
  identified and configured). The version strings are neutral shim names, not Klipper or Moonraker versions.
- `/api/version` identifies as "OctoPrint 1.9.0" because PrusaSlicer insists on that prefix.

## G-code and config

- The config reader has no `[include]`, no Jinja templates in `[gcode_macro]` (a macro that contains
  `{` is refused), no macro parameters or variables, and no `rename_existing`. A real RatOS config
  cannot be loaded yet. Sections it does not consume are accepted with a "not used yet" note, including `[ratos]` and `[safe_z_home]`
  (a real `[safe_z_home]` is therefore not applied: use `[homing_override]` for now).
- `START_PRINT`, `END_PRINT`, `PRIME_LINE`, `MAYBE_HOME`, `LOAD_FILAMENT`, `UNLOAD_FILAMENT`, `CENTER`,
  `PARK` and `M600` are unknown commands unless printer.cfg defines a `[gcode_macro]` of that name.
  The panel buttons use `SF_LOAD_FILAMENT` and `SF_UNLOAD_FILAMENT`.
- `QUERY_PROBE` and `SET_PIN` exist and work as in Klipper's basic form; `SET_PIN` accepts only 0 or 1.
- The ATC Semitec 104NT-4-R025H42G thermistor is built in from Klipper's table, but no
  RatOS or V-Minion heater tuning (PID values, fan pins, TMC currents) ships with this tree.
- The on-chip "ESP32-S3 Klipper MCU" link mode (settings: link mode 2) is an experiment that starts from `default_printer_cfg_esp32s3()`; it is not a printer.

## Macro runtime (stand-alone, Phase 1)

The macro runtime (`host/include/ph/gcode_rt`, `host/src/gcode_rt`) is a PC library tested against Klipper's own
`gcode.py`, `gcode_macro.py` and `delayed_gcode.py` under CPython; it is not wired into `Machine` or the print path
yet (see the list at the end of the Phase 1 plan). Where it differs from Klipper, on purpose:

- Limits Klipper does not have. A macro chain deeper than 32 frames (`kMaxFrames`, the root counts) fails with
  "Macro nesting too deep (32)" at the calling line. One render stops at 102,520 statement steps (`kRenderMaxSteps`, 20 times the largest real render),
  at wrapper depth 64 (`kRenderMaxDepth`, about two units per macro recursion level inside one render) and at
  262,144 output characters (`kRenderMaxOutput`). The deepest real V-Minion chain needs 11 frames (limit 32), the
  heaviest render 5,126 steps, wrapper depth 11 and 12,639 output characters (macro names in
  `docs/dev/macro-runtime-scoreboard.md`), so none is reached by the RatOS set.
- ASCII only. `upper()` and `strip()` change and strip only ASCII characters (Python also handles Unicode), `py_int`
  and `py_float` reject Unicode whitespace (NBSP, U+0085, U+3000) and non-ASCII digits, and a section name or a command line is split
  only at ASCII whitespace (`delayed_gcode a<NBSP>b` is one name here, two words in Python: probe scenarios name_a, name_axa0b,
  ws_08, ws_09, ws_26, ws_27, u_unicode_dig, num_39, num_40, c_ctrl_cmd6), a non-traditional command name must match
  `[A-Z0-9_]`, and `rawparams` is sliced by bytes.
- `py_literal_eval` (macro `variable_*` values, SET_GCODE_VARIABLE) rejects ints beyond int64, string escapes
  `\N{...}` and lone surrogates, and bracket nesting deeper than 100; Python accepts those.
- The `printer` object cannot be iterated (`printer.items()`, `|list` and similar fail), and `{printer.items is
  defined}` is true here (the engine returns a bound dict method) and false in Python, which has no such attribute
  on `GetStatusWrapper`. `printer.cache`, `printer.eventtime` and `printer.printer` are undefined here; in Python
  `printer.cache` is defined.
  `{{ printer is mapping }}` and `{{ printer is sequence }}` are true here (the engine's tests go by value kind and
  `printer` is an object value; Python's `GetStatusWrapper` is neither) and `{{ printer.nosuch is callable }}` is false
  (a Jinja2 `Undefined` is callable); engine causes E12 in `docs/dev/macro-runtime-scoreboard.md`.
- A macro can put a variable's list or dict into itself (`l.append(l)`). The `vars` event shows it as Python does
  (`[3, 1, 2, [...]]`, the runtime's own `py_repr`), the printer copy keeps the cycle (`py_deepcopy`), and the store
  breaks the cycles of its variables when it is destroyed. A value nested deeper than 128 levels prints `...` at the
  limit (Python prints it in full). A cycle that `SET_GCODE_VARIABLE` replaces during a run, and one a render builds in a
  local `{% set %}`, is not freed (128 bytes per list, 344 per dict) until the process ends: values are reference
  counted. Inside the render the engine fails `{{ x }}` and `x|string` on such a value and overflows the stack on
  `x == x` (engine causes E9 to E11), where Python prints `[[...]]` and compares equal.
- An internal error (anything that is not a `CommandError`) shuts the runtime down exactly as Klipper does: the
  `// Klipper state: Shutdown` echo, then the "Internal error on command" line, and the state text stays. Whether
  the `Machine` phase relaxes this is its decision, not made here.
- Timers (`delayed_gcode`) run in virtual time. They start only between jobs, exactly at their wake time. A timer
  that would fire while a script is parked mid-wait does not fire there, and the drift of a late timer (the next
  wake is the clock at fire time plus the duration, `delayed_gcode.py`) is not modelled.
- The effects table (`effects.json`, interpreted by the runtime's test kit) is a model of what templates branch on
  (a few heater, position, homing, fan and pause states), not a printer. A branch on state it does not model is
  taken identically on both sides without being proven; with every effect off, 40 of 2,199 scenarios differ
  (`docs/dev/macro-runtime-scoreboard.md`).
- No 500 ms wall-time abort and no per-render allocation cap. `KjLimits::should_abort` (polled every 256 steps) is
  the hook; nothing sets a deadline yet, and the cap needs the firmware's scoped `operator new`.
- M112 is not an out-of-order bypass of the mutex: an `M112` line runs in order, behind the lines already queued.
  Klipper's input path (`gcode.py:409-444`) runs it ahead of the queue when fewer than 20 lines are pending.
- RatOS's Python extensions are not ported: the commands they register are recorders, and the try-style command
  (`_TRY`, `ratos.py:385-416`) is not modelled; the runner's `catch_errors` frame catches `CommandError` only.
- The parameters of `action_call_remote_method` are checked for what `json.dumps` refuses (an `Undefined`, a bound method,
  a key that is not a str, int, float, bool or None, a container that holds itself: a shutdown, `json encoding error: ...`,
  as `ClientConnection.send` does in `webhooks.py:270-278`). A `range` or a dict view is an array in the engine, so it is not
  refused here; `printer` itself (a `GetStatusWrapper` in Python) is an object here and is not refused either (engine causes
  E22 and E26). The runtime has no webhooks: the host stands for one client that registered every method, where Klipper
  raises (and the action logs and swallows) `Remote method 'x' not registered` for a method nobody registered, and hands the
  host the method as the template passed it (any object, not a string).
- In the test kit the status tree is the whole world: an effect or a `ctx_patch` that names a path under an object the
  context does not hold creates that object, and templates see it (both the oracle and the C++ kit). Klipper's objects are
  fixed at config load. The real RatOS contexts hold every object a macro reads, so the case does not arise there.
- The error text of a duplicate mux value (two `gcode_macro` sections whose names are the same word, or two
  `delayed_gcode` sections that share an ID) is `mux command C K V already registered ({...})`. Klipper formats a dict of
  bound methods there (`gcode.py:158-161`, with a memory address), the runtime a dict of the registered values, so the
  text can never be equal byte for byte. The stage (`load`) and the text up to ` already registered (` are equal, and
  the config-error comparison cuts at that marker (plan Decision 6, C8): cases `dup_mux_ws`, `dup_mux_ws_tab`,
  `dup_delayed_ws`.
