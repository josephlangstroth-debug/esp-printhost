# Macro runtime: reference reading notes

Written 2026-11-26 for the macro-runtime Phase 1 plan (Task 1). Everything here was read in the pinned
reference code under `host/test/ratos/ref/klippy/` (gitignored; Rat-OS/klipper `2817b348`, RatOS-configurator
`9a820c035a4f112a5c78087ab343b5523be62831`; hashes in `host/tools/ratos_oracle/refs.sha256`). Citations are
`file:line` in those copies. No RatOS macro text is quoted: macros appear by name only. Where a claim rests on
code that is not in the pinned set, it says so.

Local file names: Klipper modules sit flat in `ref/klippy/` (`gcode.py`, `klippy.py`, `reactor.py`,
`toolhead.py`, `heaters.py`, `gcode_move.py`, ...); the four RatOS Python extensions sit in `ref/klippy/ratos/`.

## N1 shutdown and state messages

`Printer.invoke_shutdown(msg, details={})` (`klippy.py:203-216`), in this order:

1. If `in_shutdown_state` is already true, return at once: a second call changes nothing and logs nothing (204-205).
2. Log, then set `in_shutdown_state = True` (206-207).
3. `_set_state(msg)` (208, defined 57-61): the state message is replaced by `msg` ONLY while it is still
   `message_ready` or `message_startup`; if it already holds an error text it is kept. (It also requests an exit
   when `debuginput` is set; irrelevant here.)
4. Call every `klippy:shutdown` handler in registration order, each in its own try/except (209-213). gcode.py's
   handler (`gcode.py:175-181`) does: return if `is_printer_ready` is already false; set it false; swap
   `gcode_handlers` back to `base_gcode_handlers`; rebuild the status command list; echo
   `// Klipper state: Shutdown` (`_respond_state`, 252-253, via `respond_info`, so it carries the `// ` prefix).
   That echo therefore happens INSIDE `invoke_shutdown`, before anything the caller does next.
5. Log reactor gc stats, then send `klippy:notify_mcu_shutdown(msg, details)` (214-216).

`get_state_message()` (`klippy.py:45-54`) returns `(state_message, category)`; category is `ready`, `startup`,
`shutdown` or `error`. `gcode.cmd_default` raises `gcmd.error(get_state_message()[0])` when the printer is not
ready (`gcode.py:281-283`). The texts (the plan's `effects.json` constants):

- `constants.not_ready_message` (state before ready; `message_startup`, `klippy.py:13-17`), exactly
  `'\nPrinter is not ready\nThe klippy host software is attempting to connect.  Please\nretry in a few moments.\n'`
  (leading and trailing newline, two spaces after "connect.").
- `constants.shutdown_suffix`: at this pin there is NO suffix. `invoke_shutdown` stores `msg` as is. For the two
  shutdown sources a macro run can reach, the state text is exactly `Shutdown due to M112 command`
  (`gcode.py:322`) and `Shutdown due to <msg>` from `action_emergency_stop` (`gcode_macro.py:97-98`; default msg
  `action_emergency_stop`). So the plan's "text and its formula" resolves to: `shutdown_suffix = ""`, the state
  text is the `Shutdown due to ...` string, one line. A multi-line state text exists only for config errors
  (`message_restart`, `klippy.py:19-23`, appended at 138 and 157) and, in code that is not in the pinned set
  (`mcu.py`), for MCU shutdowns via `update_error_msg` (65-69). Task 6 should put `shutdown_suffix: ""` in
  `effects.json` (or drop the key), and the not-ready message above. Consequence for echo shape: the startup
  text has 3 non-blank lines, so a command run before ready echoes `// Printer is not ready`, `// The klippy
  host software is attempting to connect.  Please` (stripped), `// retry in a few moments.`, then
  `!! Printer is not ready` (`_respond_error`, `gcode.py:244-252`: multi-line text is echoed as an info block
  first, then the first line as `!!`).
- `message_ready = "Printer is ready"` (`klippy.py:11`); `message_restart` above for completeness
  (`'\nOnce the underlying issue is corrected, use the "RESTART"\ncommand to reload the config and restart the host software.\nPrinter is halted\n'`).

`get_start_args()` (`klippy.py:41-42`) returns the dict built in `klippy.py` main; gcode.py reads from it:
`debuginput` (`gcode.py:93, 380`, sets `is_fileinput`), `gcode_fd` (376), and `software_version` (`gcode.py:325`,
used only by `cmd_M115`: it answers `FIRMWARE_NAME:Klipper FIRMWARE_VERSION:<software_version>`, `gcode.py:323-329`,
ack'd if the command asked for an ack, else `respond_info`). `software_version` is the git version string set at
`klippy.py:328`. `heaters.py` reads `debugoutput` (it skips waiting when set). The runtime needs only
`software_version`.

## N2 reactor timers and mutex

- Constants: `_NOW = 0.`, `_NEVER = 9999999999999999.` (`reactor.py:10-11`); `SelectReactor.NOW/NEVER` expose them (95-96).
- `register_timer(callback, waketime=NEVER)` (123-129) returns a `ReactorTimer` and lowers `_next_timer`;
  `update_timer(timer, waketime)` (120-122) just sets `timer.waketime` and lowers `_next_timer` (so setting
  `NEVER` disables a timer and setting `NOW` fires it on the next pass).
- What a timer callback receives: `_check_timers(eventtime, busy)` (135-166) is called from `_dispatch_loop`
  (262-285) with `eventtime = self.monotonic()` read just before. For every timer with `eventtime >= waketime` it
  sets `t.waketime = NEVER`, then calls `t.callback(eventtime)` and stores the RETURN VALUE as the timer's new
  waketime (146-149). So `eventtime` is the reactor's clock reading at the check, which is `>= waketime` and
  later when the reactor was busy. The callback returns the next waketime (`NEVER` = do not fire again).
- Consequence for `delayed_gcode` (C9, `delayed_gcode.py:31-41`): `nextwake = eventtime + self.duration` uses
  that `eventtime`, the value the reactor passed at FIRE time, even when `run_script` parked on the mutex for a
  while (the callback's greenlet pauses; when it resumes, `eventtime` is still the old argument). A late timer
  therefore schedules its successor relative to when it actually fired, not to its nominal waketime, so repeats
  drift later under load. The design's `t_fire + duration` is right if `t_fire` means the reactor's reading at
  fire; the plan's virtual clock fires each timer exactly at its `waketime`, where the two coincide. A
  late-timer remark belongs in the scoreboard, not in the model.
- `ReactorMutex` (`reactor.py:65-92`): `test()` returns `is_locked`. `__enter__`: if free, set locked and
  return; if held, append the current greenlet to `queue`, then loop `reactor.pause(NEVER)` until
  `next_pending and queue[0] is g`, then clear `next_pending`, pop itself and return (lock stays held: ownership
  is handed over, never released in between). `__exit__`: with an empty queue, unlock; otherwise set
  `next_pending = True` and `update_timer(queue[0].timer, NOW)` to wake the FIRST waiter. So the mutex is a
  strict FIFO hand-over; `GCodeDispatch.mutex` is `reactor.mutex()` (`gcode.py:100`).
- `reactor.pause(waketime)` (208-230) returns the eventtime at which the greenlet resumed; `pause(NOW)` yields.

## N3 renames: 15 versus 18

The 15 distinct `rename_existing` lines of the pinned config (found with a section-aware scan of
`ref/config/**/*.cfg`; one per section, none duplicated; sources: `macros.cfg`, `macros/overrides.cfg`,
`printers/v-minion/macros.cfg`). The 15 rename BASES (the command the macro takes over; the section name
upper-cased), in config order:

```
N3_RENAME_BASES = [PAUSE, RESUME, CANCEL_PRINT, M84, M104, M109, SET_HEATER_TEMPERATURE, TEMPERATURE_WAIT,
                   SDCARD_PRINT_FILE, SKEW_PROFILE, SET_SKEW, SET_VELOCITY_LIMIT, BED_MESH_CALIBRATE,
                   SET_GCODE_OFFSET, SCREWS_TILT_CALCULATE]
```

The 15 rename TARGETS (what the old command is renamed to), same order:

```
N3_RENAME_TARGETS = [PAUSE_BASE, RESUME_BASE, CANCEL_PRINT_BASE, M84.1, M104.1, M109.1,
                     SET_HEATER_TEMPERATURE_BASE, TEMPERATURE_WAIT_BASE, SDCARD_PRINT_FILE_BASE,
                     SKEW_PROFILE_BASE, SET_SKEW_BASE, SET_VELOCITY_LIMIT_BASE, _BED_MESH_CALIBRATE_BASE,
                     SET_GCODE_OFFSET_BASE, SCREWS_TILT_CALCULATE_ORIG]
```

(`M84.1`, `M104.1`, `M109.1` are traditional names; `gcode_macro.py:143-148` requires alias and target to be
the same kind. The names are the config's, so BED_MESH_CALIBRATE's target has a leading underscore.)

Python-side takeovers (the pattern `prev = register_command(x, None)` then `register_command(x, new)`), found by
grepping the whole pinned Klipper set plus the four RatOS files for `register_command(.*, None)`:

| command | where | notes |
|---|---|---|
| `SAVE_GCODE_STATE`, `RESTORE_GCODE_STATE` | `ratos/named_offsets.py:128-138` (`_override_command`, called from `_handle_connect`, 115-118) | `_override_command` checks the old handler is NOT a base (when-not-ready) handler, reuses the old help text, registers with the same flag |
| `GET_POSITION` | `ratos/named_offsets.py:118` | a BASE handler: registered with `when_not_ready=True` (the flag check is in `_override_command`) |
| `G28` | `ratos/ratos_homing.py:23-24` (`[ratos_homing]` is present in `homing.cfg:20`) | calls the saved handler for the non-override path |
| `TEST_RESONANCES`, `SHAPER_CALIBRATE` | `ratos/ratos.py:246-281` (`register_override`), only when `[resonance_tester]` exists, which the V-Minion config has (`printers/v-minion/input-shaper-xy.cfg`, `sensors/adxl345.cfg`) | |
| `G28` | `homing_override.py:18-19` | not configured: there is no `[homing_override]` section in the pinned config (RatOS uses `ratos_homing`) |

So the code gives 15 renames + 6 Python takeovers = 21 for this config (22 with `homing_override`, which is
not in use). The brief's "18" is not reproducible from the pinned code: 15 + the three that the census lists
under named_offsets (`SAVE_GCODE_STATE`, `RESTORE_GCODE_STATE`, `GET_POSITION`) is the likeliest source, but
`ratos_homing`'s `G28` and the two `ratos.py` overrides make it 21. The design's question is settled: 15
distinct renames, plus 6 Python takeovers.

Is `take_command`/`put_command` (Task 5) enough? Yes, for every one of them, with two requirements.
(1) The takeover pattern is `take` then `register_command(name, new, when_not_ready=<same flag>, desc=<old help>)`,
and the new handler CAPTURES the taken Entry and calls it (`prev_G28(gcmd)`); `put_command` is only needed for
`rename_existing` (`gcode_macro.py:176`). (2) Help text is not removed by `register_command(x, None)`
(`gcode.py:122-131` touches only the two handler tables; `gcode_help` keeps the old text, and named_offsets
reads it back with `get_command_help()` after the fact). Task 5's `take_command` must therefore leave the help
map alone or keep `Entry.help` available to the caller (the plan's `Entry` carries `help`, which is enough as
long as the caller reuses `entry->help`). Note also that `take` returns the READY-table entry, which for a
non-traditional command is Python's already-wrapped extended-params closure, and `put` of it under a new
non-traditional name wraps it again (`gcode.py:139-140`): the second wrap re-parses the same raw text and
gives the same params, so it is unobservable; the plan's "keeps `extended`, no second wrap" is equivalent.

## N4 heater wait predicate

(For the `Machine` phase; recorded only.) `heaters.py` has no M104/M109/M140/M190 handlers: those are in
`extruder.py` and `heater_bed` code, which is not in the pinned set (the only M104/M140 mention in the pinned
files is the silent-off special case in `gcode.py:298`). What is pinned is the waiting machinery:

- `PrinterHeaters.set_temperature(heater, temp, wait=False)` (`heaters.py:348-353`): registers a no-op lookahead
  callback, `heater.set_temp(temp)`, and if `wait and temp` calls `_wait_for_temperature(heater)`.
- `_wait_for_temperature` (`heaters.py:336-346`): returns at once when `debugoutput` is set; otherwise
  `while not printer.is_shutdown() and heater.check_busy(eventtime)`: echo the M105 temperature line
  (`respond_raw`, no `// `) and `eventtime = reactor.pause(eventtime + 1.)`. One second poll.
- `Heater.check_busy` delegates to the control object with `(eventtime, smoothed_temp, target_temp)`
  (`heaters.py:117-120`). Bang-bang control (`172-173`): `smoothed_temp < target_temp - max_delta`. PID control
  (`223-226`): `abs(target - smoothed) > 1.0 or abs(prev_temp_deriv) > 0.1`, with `PID_SETTLE_DELTA = 1.` and
  `PID_SETTLE_SLOPE = .1` (180-181). So the esp author's claim (|target-T| <= 1 and |dT/dt| <= 0.1) is the
  PID predicate; the host's `smoothed >= target-1` matches neither exactly.
- `TEMPERATURE_WAIT` (`heaters.py:355-378`): needs `SENSOR`; unknown sensor is `Unknown sensor '<name>'`;
  `MINIMUM` default -inf, `MAXIMUM` default +inf with `above=min`; both missing is the error
  `Error on 'TEMPERATURE_WAIT': missing MINIMUM or MAXIMUM.`; then polls once a second until
  `min <= temp <= max` (the sensor's `get_temp(eventtime)[0]`) or shutdown, echoing the M105 line each miss.
- The M105 line: `"%s:%.1f /%.1f"` per gcode-id sensor sorted by id, joined by space, `T:0` when none or before
  ready (`heaters.py:319-328`).

## N5 toolhead and gcode_move status keys

- `toolhead.get_status` (`toolhead.py:569-582`): the kinematics' own status (`homed_axes`, `axis_minimum`,
  `axis_maximum`; the kinematics module is not pinned, the keys are confirmed by the recorded context) plus
  `print_time`, `stalls`, `estimated_print_time`, `extruder` (name), `position`, `max_velocity`, `max_accel`,
  `minimum_cruise_ratio`, `square_corner_velocity`. `position` is `Coord(*self.commanded_pos)`: the COMMANDED
  toolhead position in machine coordinates (line 577), not the gcode position and not the measured one.
- `gcode_move.get_status` (`gcode_move.py:97-108`): `speed_factor` (= `speed_factor * 60`), `speed`
  (= `speed / speed_factor`), `extrude_factor`, `absolute_coordinates`, `absolute_extrude`, `homing_origin`
  (Coord of `homing_position`), `position` (Coord of `last_position`, the pre-offset commanded position
  the gcode layer last sent), `gcode_position` (`last_position - base_position`, E divided by `extrude_factor`,
  lines 89-92).
- `heaters.Heater.get_status` (`heaters.py:139-145`): `temperature` (rounded to 2), `target`, `power`. The
  `extruder` object adds `can_extrude`, `pressure_advance`, `smooth_time`, `motion_queue`; `heater_bed` is the
  three heater keys only; `fan` has `speed`, `rpm` (these three modules are not pinned: the key sets come from
  the recorded contexts `golden/ctx_*.json`, key names only).
- `idle_timeout.get_status` (`idle_timeout.py:34-38`): `state` (`"Idle"`, `"Printing"`, `"Ready"`) and
  `printing_time` (seconds since print start while Printing, else 0).
- `print_stats.get_status` (`print_stats.py:94-118`): `filename`, `total_duration`, `print_duration`,
  `filament_used`, `state` (`standby`, `printing`, `paused`, `complete`, `cancelled`, `error`; set in
  `note_*`, 27-58, `reset` 85-87 gives `standby`), `message` (the error text), `info` with `total_layer` and
  `current_layer`.
- Others the context carries: `pause_resume` (`is_paused`, `pause_resume.py:41-43`), `virtual_sdcard` (`file_path`,
  `file_position`, `file_size`, `is_active`, `progress`), `save_variables` (`variables`), `display_status`
  (`progress`, `message`, `display_status.py:20-33`).

## N6 save and restore gcode state

Stock behaviour (`gcode_move.py`):

- `SAVE_GCODE_STATE [NAME=]` (name default `default`, line 210-220): stores into `saved_states[name]` a snapshot
  of `absolute_coord`, `absolute_extrude`, copies of `base_position`, `last_position`, `homing_position`, plus
  `speed`, `speed_factor`, `extrude_factor`. Saving the same name overwrites. Nothing clears saved states
  (not on error, not on shutdown): the dict lives in the `GCodeMove` object (line 49).
- `RESTORE_GCODE_STATE [NAME=] [MOVE=] [MOVE_SPEED=]` (222-243): unknown name raises
  `Unknown g-code state: <NAME as given>` (line 226; the case of NAME is kept: `gcmd.get`'s raw value). Otherwise
  it restores `absolute_coord`, `absolute_extrude`, `base_position`, `homing_position`, `speed`, `speed_factor`,
  `extrude_factor`, but NOT `last_position`; then it adds the E movement that happened since the save so
  the relative E stays right: `base_position[3] += last_position[3] - saved_last_position[3]` (233-236). If
  `MOVE` is a non-zero int: `speed = MOVE_SPEED` (default `self.speed` AFTER the restore, `above=0`), set
  `last_position[:3]` to the saved xyz (E is left) and send one move to `last_position` at that speed.
- `SET_GCODE_OFFSET` (190-208): per axis X,Y,Z,E: `axis=` sets the offset, else `axis_ADJUST=` adds to the current
  offset; `delta = offset - homing_position[i]`; `base_position[i] += delta`; `homing_position[i] = offset`. With
  `MOVE` non-zero it adds the deltas to `last_position` and moves there at `MOVE_SPEED` (default current speed).
- Pause uses it (N8): `SAVE_GCODE_STATE NAME=PAUSE_STATE`, then resume runs
  `RESTORE_GCODE_STATE NAME=PAUSE_STATE MOVE=1 MOVE_SPEED=%.4f`.
- Also relevant to `GET_POSITION`/M114 echoes: M114 prints `X:%.3f Y:%.3f Z:%.3f E:%.3f` of `gcode_position` as
  `respond_raw` (173-176).
- RatOS replaces SAVE/RESTORE with `named_offsets.py` versions (N3); that port is out of Phase 1.

## N7 virtual_sdcard errors

(Machine phase; recorded only.) `virtual_sdcard.py`:

- Print loop (`work_handler`, 225-303): the timer is registered with `NOW` by `do_resume` (116-121); each pass
  reads a block, splits into lines, and before each line checks `gcode_mutex.test()`: if the gcode mutex is held
  by anyone it `pause(monotonic()+0.100)` and retries (261-263). So a file line is only dispatched when no
  other job holds the mutex, and console/timer jobs queued meanwhile run between file lines. Each line is run
  with `gcode.run_script(line)` (taking the mutex per line, need_ack False), with `cmd_from_sd = True` around it.
- On a command error (`except self.gcode.error`, 274): remember `str(e)`, run
  `run_script(on_error_gcode.render())` (277; failures only logged), then break out of the loop. The default
  `on_error_gcode` (`virtual_sdcard.py:10-14`) is `TURN_OFF_HEATERS` guarded by `'heaters' in printer`; RatOS
  may configure its own. After the loop: `work_timer = None`, `cmd_from_sd = False`, and `print_stats.note_error(msg)`
  on error, `note_pause()` if the file is still open (paused), else `note_complete()` (298-305). Any other
  exception breaks the loop silently (logged).
- Pause rule: `do_pause` sets `must_pause_work` and, unless called from inside an SD-run command
  (`cmd_from_sd`), polls every 1 ms until the work timer has ended (111-115). `SDCARD_PRINT_FILE` fails with
  `SD busy` if a print is active (`work_timer` set); M23/M26 likewise.
- Not the shutdown path: `handle_shutdown` (49-) sets `must_pause_work` and logs the upcoming file text.

## N8 pause_resume

`pause_resume.py`: state `is_paused` (status key), `sd_paused`, `pause_command_sent` (13-15).

- `PAUSE` (61-67): if already paused echo `Print already paused` (respond_info) and stop; else
  `send_pause_command()` (47-59: if not `pause_command_sent`, then when the SD print is active set
  `sd_paused = True` and `v_sd.do_pause()`, else echo `action:paused`; set `pause_command_sent`), then
  `run_script_from_command("SAVE_GCODE_STATE NAME=PAUSE_STATE")`, then `is_paused = True`.
- `RESUME [VELOCITY=]` (77-87): not paused -> echo `Print is not paused, resume aborted`; else
  `VELOCITY` default `recover_velocity` (config `recover_velocity`, default 50.) then
  `RESTORE_GCODE_STATE NAME=PAUSE_STATE MOVE=1 MOVE_SPEED=%.4f`, then `send_resume_command()` (68-76: SD paused ->
  `v_sd.do_resume()`, else echo `action:resumed`; clears `pause_command_sent`), then `is_paused = False`.
- `CLEAR_PAUSE` (89-90): clears `is_paused` and `pause_command_sent`. `CANCEL_PRINT` (92-97): when the SD print
  is active or `sd_paused` -> `v_sd.do_cancel()`, else echo `action:cancel`; then `CLEAR_PAUSE`.
- All four are plain (non-mux, extended, not when-not-ready) commands; RatOS renames three of them (N3).

## N9 save_variables

`save_variables.py`: file is an ini with section `[Variables]` (`configparser`), so names come back LOWER-CASED
(`loadVariables`, 33-45) and values are `ast.literal_eval`'d; the file is created empty if absent (23-25).
`SAVE_VARIABLE VARIABLE= VALUE=` (48-70): both via `gcmd.get` (missing -> `Error on '<line>': missing X`);
`VALUE` goes through `ast.literal_eval`; `ValueError` becomes `Unable to parse '<value>' as a literal` (note:
no reason text, unlike SET_GCODE_VARIABLE); a SyntaxError is NOT caught (it escapes as an internal error:
shutdown). The whole file is rewritten with all variables sorted by name, values as `repr(val)`; a write failure
is `Unable to save variable`; then the file is re-read. Status: `{'variables': allVariables}` (62-63).

## N10 respond and display_status

`respond.py`: `respond_types = {echo: 'echo:', command: '//', error: '!!'}`, `respond_types_no_space =
{echo_no_space: 'echo:'}` (lines 5-14). `default_type` config choice defaults to `echo`, then `default_prefix` may
override it (23-24).

- `M118 <text>` (28-30): `respond_raw("<default_prefix> <rawparams>")`, i.e. `echo: ` + the raw parameter text with
  case kept. M118 is a when-not-ready command.
- `RESPOND [TYPE=] [PREFIX=] [MSG=]` (32-52): `TYPE` lower-cased; known types set the prefix; `echo_no_space`
  sets the prefix and no separating space; an unknown type raises
  `RESPOND TYPE '<type>' is invalid. Must be one of 'echo', 'command', or 'error'`; then `PREFIX` (default the
  chosen prefix) and `MSG` (default empty). Output `"<prefix> <msg>"`, or `"<prefix><msg>"` for no_space.
  Output goes through `gcmd.respond_raw`, so there is no `// ` prefix added.
- `M117 <text>` (`display_status.py:42-44`): `message = rawparams or None`, prints nothing. `SET_DISPLAY_TEXT MSG=`
  sets the same field. `M73 P=` sets progress (clamped to 0..1, expires after 5 s). Status:
  `{progress, message}` (20-33).
- `cmd_default` re-dispatches `M117`/`M118`/`M23` when the command text has a space (`gcode.py:291-296`), the
  case behind `M117 3D PRINT`.

## N11 homing_override

`homing_override.py` (not configured in the pinned config; RatOS uses `ratos_homing`, N12): `__init__` takes over
`G28` (18-19). `cmd_G28` (20-63): when `in_script` is true it calls the saved real G28 and returns (the guard
that lets the override's own gcode call G28); with no X/Y/Z param the override always runs, with axis params it
runs only if one of `axes` (default `XYZ`) is given, else the saved G28; when it runs it optionally forces the
configured start position with `toolhead.set_position(pos, homing_axes=...)`, builds a template context with
`params` and `rawparams`, sets `in_script = True`, runs the template with
`run_gcode_from_command` (render, then `run_script_from_command`: no mutex), and clears `in_script` in `finally`.
`homing.py` `PrinterHoming.cmd_G28` (`homing.py:269-285`): axes = those with a param, else XYZ; `kin.home(...)`;
on a command error with the printer shut down it raises `Homing failed due to printer shutdown`, otherwise it
turns the motors off and re-raises. `homed_axes` is changed by the kinematics' `home`/`set_position`
(`toolhead.set_position(newpos, homing_axes)` forwards to `kin.set_position`, `toolhead.py:460-467`); the
kinematics module is not pinned, so the exact effect of a successful home is the recorded behaviour of the
effects table, not read here. `homing:home_rails_end` makes gcode_move reset `last_position` and set
`base_position[axis] = homing_position[axis]` for the homed axes (`gcode_move.py:74-77`): homing does NOT
clear a SET_GCODE_OFFSET, it re-bases onto it.

## N12 RatOS python extensions: overrides and the catch pattern

Files: `ratos/ratos.py` (1535 lines), `named_offsets.py`, `ratos_homing.py`, `gcode_shell_command.py`.

- The try-style command is `_TRY` (`ratos.py:238` registration, `cmd_TRY` 385-416). It is NOT a catch: it is a
  Python try/except/finally that RE-RAISES. `__COMMAND` is required (empty -> `Value for parameter
  '__COMMAND' must be specified`), `__EXCEPT` and `__FINALLY` optional. It runs
  `"<command> <raw params>"` with `gcode.run_script_from_command` (no mutex, need_ack False, so a failing command
  is echoed `!!` at each level of that script as usual and then raises). On ANY exception (bare `except:`) it
  runs the `__EXCEPT` script the same way (an error in it is swallowed after being echoed by gcode, and
  logged through `debug_echo`) and then `raise`s the ORIGINAL exception again. The `finally` clause runs the
  `__FINALLY` script (errors swallowed the same way). Net effect: `_TRY` never stops an error from propagating;
  it only guarantees that the except and finally scripts run. Phase 1's plan names a `catch_errors` frame
  (Task 9) for it: that frame, which stops the error, does NOT match `_TRY`; the faithful port is "run the
  child frame, then on error run the except script in another child frame, re-raise the original, and always run
  the finally script". This is a deviation for Task 9 to adjust (reported to the orchestrator).
- `_RAISE_ERROR` (`ratos.py:378-382`): raises `command_error(MSG)` directly so that the macro-name prefix is not
  added (the reason it exists next to `action_raise_error`).
- `debug_echo` (`ratos.py:708-710`) runs a `DEBUG_ECHO` command through `run_script_from_command` only when
  `gcode.is_printer_ready`; RatOS python code feeds many macros this way (lines 403-414, 460-461, 706-710,
  928-931, 1121-1131, 1201-1226).
- Commands taken over from existing ones: the table in N3 (`named_offsets` x3, `ratos_homing` G28, `ratos`
  TEST_RESONANCES and SHAPER_CALIBRATE; `register_override`, 250-281, errors when the command is missing unless
  `skip_if_not_registered`, and refuses a second override with a different function). `named_offsets`
  `_override_command` (128-138) raises a config error when the old handler's when-not-ready status differs from
  what is expected. `ratos_homing.cmd_G28` (23-86): when its own `in_script` is set it calls the saved G28
  directly; otherwise it may z-hop, then runs the template with `params` only (no `rawparams`, unlike
  homing_override), and wraps any failure with a bed-mesh hint when a bed mesh is loaded.
- Commands the Python side REGISTERS new (no takeover), for the Out-of-plan list: `HELLO_RATOS`,
  `CACHE_IS_GRAPH_FILES`, `SHOW_IS_GRAPH_FILES`, `CONSOLE_ECHO`, `RATOS_LOG`, `PROCESS_GCODE_FILE`,
  `ALLOW_UNKNOWN_GCODE_GENERATOR`, `BYPASS_GCODE_PROCESSING`, `_SYNC_GCODE_POSITION`,
  `_CHECK_BED_MESH_PROFILE_EXISTS`, `_RAISE_ERROR`, `_TRY`, `_DEBUG_ECHO_STACK_TRACE`, `_MOVE_TO_SAFE_Z_HOME`,
  `_BEACON_CHECK_DIRECTIONAL_REPEATABILITY`, `_CAMERA_SNAPSHOT`, `BEACON_PROBE_CLEAN`, `SET_ZERO_REFERENCE_POSITION`
  (`ratos.py:226-244`); `GET_NAMED_OFFSETS`, `SET_NAMED_OFFSET`, `RESET_NAMED_OFFSET` (`named_offsets.py:105-110`);
  the `RUN_SHELL_COMMAND` mux command (`gcode_shell_command.py:24`).
