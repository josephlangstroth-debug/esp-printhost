# Stage 2 kc: as built, plan 2 misc track (P3)

Written by Task R.15 on branch `s3-misc`, over the tree of commit `74aaf73` (R.14), which the branch gate below ran on. Every number was printed by the cluster jobs named in the sections below. The track delivers contract 6.4 (F2c): the concrete `WebHooks`, `error_mcu`, `statistics` with `system_stats`, the `gcode_macro` module object and its sections (each connect handler at its own Klipper slot), `delayed_gcode`, `save_variables`, the print-path units (`virtual_sdcard`, `print_stats`, `pause_resume`, `display_status`, `respond`, `tuning_tower`), the RatOS extras (`ratos_homing`, `fastconfig`, `named_offsets`, `ratos`), the schema-replay engine and the three stubs. Core milestones A and B, gate milestone A (HO-G) and the mcu hand-off (HO-2) are merged into the branch.

## Verdict

Branch gate `G4 --track p3 --branch` on the clean committed tree (`GATE_PREFIX=s2-p3-misc-`): `GATE G4: PASS (partial: g4 run needs motion io, g4 compare needs motion io, g4 labels needs motion io, g4 thermistor needs motion io, g4 san run needs motion io)`. The five partial stages stay partial until the merged tree (`--track m`, which accepts none).

## Measured numbers

The group `misc_` is 46 tests (`KT s2-p3-misc-all misc_`: `46 passed, 0 failed, 0 skipped`). The names of the whole `kc_p3_tests` binary (job `s2-p3-misc-names`) are 189; every one starts with `core_`, `mcu_` or `misc_`, 46 start with `misc_`, and none of the 46 holds a second track token (the substring rule of contract 3.9).

| File | Tests |
|---|---|
| `test_misc_webhooks.cpp` (R.1) | 3 |
| `test_misc_sysstats.cpp` (R.2) | 3 |
| `test_misc_stubs.cpp` (R.3, R.4) | 8 |
| `test_misc_macro.cpp` (R.5, R.6) | 8 |
| `test_misc_delayed.cpp` (R.7) | 3 |
| `test_misc_printpath.cpp` (R.8) | 4 |
| `test_misc_display.cpp` (R.9) | 3 |
| `test_misc_homing.cpp` (R.10) | 3 |
| `test_misc_offsets.cpp` (R.11) | 3 |
| `test_misc_ratos.cpp` (R.12) | 3 |
| `test_misc_savevars.cpp` (R.13) | 4 |
| `test_misc_factories.cpp` (R.14) | 1 |
| Sum | 46 |

Gate lines (jobs `s2-p3-misc-g4-inputs`, `-build`, `-runbuild`, `-unit`, `-pi`, `-san`, `s2-p3-misc-old-<hash>`):

- `g4 inputs: 32 scenarios [ok]`, `g4 inputs: refs.sha256 holds 32 scenario keys [ok]`, `g4 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]`, `g4 inputs: 32 references hold settings.jsonl and objects.jsonl [ok]`
- `g4 build musl: kc_p3_tests [ok]`, `g4 build glibc: kc_run [ok]`
- `g4 unit misc: 46 passed, 0 failed, 0 skipped [ok]`
- `g4 pi: 32 private homes built [ok]`
- `g4 san unit: 189 passed, 0 failed, 0 skipped [ok]`
- `paths kc_check_paths: ok (10 checks, 1 stubs)`, `paths clean tree`, `paths head 74aaf731a6b09967d3340a3b0ed27585541b6c9e`, `paths numerics_lint`, all `[ok]`
- `old`: ctest 9 of 9 pass with 0 skipped, `ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` 936, `gcode_rt_diff` 106, `cfg_tests` 34169 (0 failed, 0 mismatches), `nm ph::kc` none, 182 kc compile commands, all `[ok]`

Label coverage, checked by hand because the gate stage `labels` is partial on this branch (job `s2-p3-misc-labels`: `kc_cmp.py labels --cut config --ref host/test/kc/ref/c00`): `labels: 233 distinct`; 72 of them are misc registration sites (`need.txt`, the labels of the 19 owner classes of the misc track); `labels_misc.h` holds 75 label constants (`have.txt`: the skeleton's one, `GCodeMacro.cmd`, plus 74 added by this track), and `comm -13 have.txt need.txt` prints nothing. The three constants that are not among the 72 are the `PauseResume` webhooks endpoint handlers (`_handle_cancel_request`, `_handle_pause_request`, `_handle_resume_request`); the cut of `c00` does not register them.

## Frozen interfaces

Public headers `units/webhooks.h`, `units/gcode_macro.h` and `stubs.h` were frozen at the start of the track and no task edited them. The private headers of `host/src/kc/misc` as built:

- `shell.h`: four inline helpers, each returning a callable of the registration it fills that throws `NotPortedError(site, plan)` when called: `shell_handler(site, plan)` (a G-code command body), `shell_timer(site, plan)` (a reactor timer callback), `shell_event(site, plan)` (an event handler), `shell_endpoint(site, plan)` (a webhooks endpoint callback). `site` is `<Class.method>` of the Python method it stands for.
- `pathutil.h`: `py_normpath(path)`, `os.path.normpath` for POSIX paths, lexical only (a leading `//` of exactly two slashes is kept, an empty result is `.`).
- `webhooks_obj.h`: `WebHooksObj` (endpoint paths in registration order, endpoint map, mux map with the values in insertion order; every callback is a shell) and `webhooks_add_early(Printer&)`, the construction hook (object, then the five paths of `GCodeHelper`, then the three of `QueryStatusHelper`).
- `gcode_macro_obj.h`: `PrinterGCodeMacroObj` (owns the `TemplateCache` and the `MacroStore`; `load_template`, `store()`, `cache()`), `make_gcode_macro_module`, `GCodeMacroObj` with `make_gcode_macro`, `DelayedGcodeObj` (keeps `timer_handler`, set by its ready handler) with `make_delayed_gcode`.
- `virtual_sdcard.h`: `VirtualSd` (`sdcard_dirname()`: the `path` option expanded and normalised), `make_virtual_sdcard`, `make_print_stats`, `make_pause_resume`.
- `save_variables.h`: `SaveVariables` (`variables()` in the order of `ConfigParser.items('Variables')`), `make_save_variables`.
- `error_mcu.h`: `PrinterMcuError` (its private `add_clarify` stores callbacks, nothing observable), `make_error_mcu`, and `make_statistics` (declared here, defined in `statistics.cpp`, which adds `system_stats` and returns `PrinterStats`).

The factory functions are 19: `make_gcode_macro_module`, `make_gcode_macro`, `make_delayed_gcode`, `make_save_variables`, `make_virtual_sdcard`, `make_print_stats`, `make_pause_resume`, `make_error_mcu`, `make_statistics` (declared in the headers above) and `make_shell_command`, `make_resonance_generator`, `make_screws_tilt_adjust`, `make_display_status`, `make_respond`, `make_tuning_tower`, `make_ratos_homing`, `make_fastconfig`, `make_named_offsets`, `make_ratos` (forward-declared in `factories_misc.cpp`; `make_shell_command` and the stub makers are defined under `host/src/kc/stubs/`). `register_misc_factories` adds 18 rows and one construction hook: the rows are `gcode_macro`, `delayed_gcode`, `save_variables`, `virtual_sdcard`, `print_stats`, `pause_resume`, `display_status`, `respond`, `tuning_tower`, `ratos_homing`, `fastconfig`, `ratos`, `named_offsets`, `error_mcu`, `statistics` (15 `Implemented`) and `gcode_shell_command`, `resonance_generator`, `screws_tilt_adjust` (3 `Stub`); the hook is `webhooks_add_early` at priority 20. The `[temperature_sensor raspberry_pi]` stub is the io track's unit, not a row here; R.3 proves the replay engine on its rows only.

`replay_stub` (`stubs.h`, R.3): it executes the `StubRead` rows in order through `Config` (so the tracker records what Klipper's module would: a section of `nullptr` is the stub's own, another name is a phantom section read through `config.getsection`; a required row with no default raises Klipper's error; a `None` default records nothing for an absent option; a `when` predicate sees this stub's earlier results by option name), then calls `finish` with the results by option name; `finish` runs Klipper's loops, registrations and the object. The waiver reason of the three stubs reads `ported in ph_kc: stub`.

## Constants added to `labels_misc.h`

74 label constants plus the skeleton's `GCodeMacro.cmd`, 75 in all, listed in the array `kLabelsMisc` (identifier rule of contract 4.4). By owner: `GCodeMacro` 3 (with the skeleton's), `DelayedGcode` 3, `PrinterMCUError` 2, `PrinterSysStats` 1, `PrinterStats` 2, `ResonanceGenerator` 2, `ScrewsTiltAdjust` 1, `VirtualSD` 12, `PrintStats` 2, `PauseResume` 8, `DisplayStatus` 3, `HostResponder` 2, `TuningTower` 2, `RatOSHoming` 2, `ImmutablePrinterConfigStatusWrapper` 1, `NamedOffsetManager` 8, `RatOS` 20, `SaveVariables` 1. The init macro is never named in a comment, and the label of the RatOS log command is built from adjacent literals (rule 4).

## Deviations

- `webhooks`: the mux value list prints `{'a', 'b'}` (R.1), a known deviation from Python's dict repr.
- `resonance_generator`: the `max_freq` lower bound is the static 5.0; Klipper's is the value of `min_freq` (contract Changes 18b).
- `gcode_shell_command`: no `shlex` split of the command (the bodies are shells).
- `fastconfig._handle_connect` is empty.
- `save_variables`: a refused name, or a file over 1 MiB, is treated as the parse error; a failed file creation is a `KcError` whose text follows the Vfs code of the failed write: `[Errno 21] Is a directory`, `[Errno 17] File exists`, `[Errno 5] Input/output error`, and `[Errno 2] No such file or directory` for any other code (a missing directory included; only that last case has a test).
- `statistics.handle_ready` never arms the timer (file mode).
- The waiver reason of the three stubs reads `ported in ph_kc: stub`.
- `error_mcu.add_clarify` stores nothing observable.
- The raspberry_pi stub is io's.
- `RatOS` throws `NotPortedError('RatOS.register_command_overrides', 4)` when a `[resonance_tester]` section exists (R.12; no corpus scenario has one).

Other facts recorded for the merge:

- R.6 was first BLOCKED by the core `row_put` defect (fixed in core, contract Changes 58, merged by HO-3).
- `make_statistics` is declared in `error_mcu.h` and `make_shell_command` is forward-declared in `factories_misc.cpp` (R.2, R.3).
- The time helper is named `tmr` because of the `struct tm` clash.
- The test doubles and helpers are duplicated across the misc test files (contract Changes 48); each file keeps them in an anonymous namespace.
- Contract Changes 58 to 62 live in the contract of the stage worktree.

## Open items for plan 3 and later

Every shell below throws `NotPortedError("<Class.method>", <plan>)` when called after the config phase.

Plan 3 (homing and motion consumers):

- `NamedOffsetManager.move` (the transform) and `NamedOffsetManager._handle_motor_off` (event handler on motor off).
- `ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE`.

Plan 4 (the rest):

- `WebHooks`: `_handle_list_endpoints`, `_handle_info_request`, `_handle_estop_request`, `_handle_rpc_registration`, `_handle_mux`, and the endpoints registered by `GCodeHelper` and `QueryStatusHelper`.
- `PrinterMCUError._handle_notify_mcu_shutdown` and `_handle_notify_mcu_error`; `PrinterSysStats._disconnect` (event handler); `PrinterStats.generate_stats` (timer).
- `GCodeMacro` command bodies and `DelayedGcode._gcode_timer_event` (timer).
- `VirtualSD`: the twelve command bodies and `handle_shutdown`; `PrintStats.cmd_SET_PRINT_STATS_INFO`; `PauseResume`: four command bodies and the three webhooks endpoints.
- `DisplayStatus` (M73, M117, SET_DISPLAY_TEXT), `HostResponder` (M118, RESPOND), `TuningTower.cmd_TUNING_TOWER`.
- `RatOSHoming.cmd_G28`; `NamedOffsetManager` command bodies (GET, SET and RESET_NAMED_OFFSET, and the state commands); `RatOS` command bodies and `_handle_shutdown`; `RatOS.register_command_overrides` when `[resonance_tester]` is present.
- `SaveVariables.cmd_SAVE_VARIABLE`, `ResonanceGenerator` (OSCILLATE, GENERATE_RESONANCES), `ShellCommand.cmd_RUN_SHELL_COMMAND`.
