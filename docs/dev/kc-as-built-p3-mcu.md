# Stage 2 kc: as built, plan 2 mcu track (P3)

Written by Task U.13 on branch `s3-mcu`, over the tree of commit `3430487` (U.12), which the branch gate below ran on. Every number was printed by the cluster jobs named in the gate section. The track delivers the `Dictionary` amendment (C8), `ClockFile`, the `McuModel` family, `CommandWrapper` and `QueryCommand`, the four pin objects, `McuTrsync`, `TriggerDispatch`, `McuEndstop` and the `mcu` label array. Milestone A (U.1 to U.12) was handed over as HO-2; this note is the merge-readiness record and the interface freeze for motion, io, misc, the gate and the controller.

## Verdict

Branch gate `G4 --track p3 --branch` on the clean committed tree: `GATE G4: PASS (partial: g4 run needs motion io misc, g4 compare needs motion io misc, g4 labels needs motion io misc, g4 thermistor needs motion io misc, g4 san run needs motion io misc)`. `G1 --track p3 --branch --only 1,2` keeps `dict_` green. No line of either run holds `[FAIL`. The live run and compare stages of G4 are partial on this branch because `kc_run` (HO-3) is not in it; the unit parts of stages 3 and 9 are complete.

## Frozen interfaces

All of them are in `host/include/ph/kc/mcu_model.h` and `host/include/ph/kc/dictionary.h`; no public signature of the base declaration changed during the track (contract Changes 47). The mcu track edited `mcu_model.h` for private members, `friend class McuTrsync;`, the deleted copy and move operations (Changes 62) and the parameter name of the flush callback (see below).

`Dictionary` (additions of U.1, C8; `config_num`, `enum_key`, `enum_value` and the message tables are unchanged):

- `bool config_str(name, std::string& out) const`: a constant as text. A JSON string is returned as it is (the empty string included), a JSON number as its integer decimal text when integral (Python `str(int)`), otherwise as the `%.17g` text; false when absent.
- `const std::vector<std::pair<std::string, std::string>>& constants() const`: every `config` entry as (name, text), in sorted-key order of the parsed object.
- `bool enum_exists(enum_name) const`.
- `bool enum_key_exact(enum_name, int64_t value, std::string& out) const`: false when the value has no key (where `enum_key` answers `?<value>`); `bus.py resolve_bus_name` needs the difference.
- `const std::map<std::string, int64_t, std::less<>>* enumeration(enum_name) const`: nullptr for an unknown enumeration.
- `Dictionary` is not copyable (its lookup tables point into its own message deque); it is movable. A failed `load_json` leaves it empty.

`McuModel` (registry names `mcu` and `mcu <name>`; also a `PinChip`):

- Construction `McuModel(Printer&, Config&, std::shared_ptr<ClockFile>)`: it owns the clock. `kLabel` is `MCU`. Public: `clock()`, `name()` (the section name without the `mcu ` prefix, `mcu` for the main one), `sink()`, `sink_queue()`, `is_fileoutput()`, `dictionary()` (empty until `_mcu_identify`).
- Config API: `create_oid()`, `register_config_callback`, `add_config_cmd(cmd, is_init, on_restart)` (`is_init` wins), `get_query_slot(oid)`, `seconds_to_clock`, `print_time_to_clock`, `clock_to_print_time`, `estimated_print_time` (0.0 in file mode), `alloc_command_queue()`, `request_move_queue_slot()`.
- Command lookups: `lookup_command`, `try_lookup_command` (nullopt on `ProtocolError` only), `lookup_query_command`.
- Constants: `get_constant` (text or nullopt), `get_constant_float`, `get_constant_int` (whole-text Python parsing; errors prefixed `mcu '<name>': `).
- Added by the base and defined by U.3 and U.12: `get_max_stepper_error() const` (the value read as `max_stepper_error`, default 0.000025; `stepper.py:101` needs it).
- Step queues: `register_stepqueue(chelper::StepCompress*)` (appended in `McuStepper` construction order; the order decides the stream, test twin `mcu_flush_register_stepqueue_order`), `register_flush_callback(std::function<void(double flush_time, uint64_t flush_clock)>)`, `flush_moves(print_time, clear_history_time)`.
- Flush callback meaning: the second argument is `print_time_to_clock(print_time)` (`mcu.py:972`), not the clock of the clear-history time. U.12 renamed the header parameter from `clear_history_clock` to `flush_clock` (comment fix, no type change). `flush_moves` is real: it returns when there is no steppersync, returns when the clock is negative, runs every callback over the live list (size re-read each pass, function copied before the call), then `StepperSync::flush` with `max(0, print_time_to_clock(clear_history_time))`; a non-zero result throws `McuError("Internal error in MCU '<name>' stepcompress")`.
- `setup_pin(pin_type, KcPinParams&)`: `endstop` -> `McuEndstop`, `digital_out` -> `McuDigitalOut`, `pwm` -> `McuPwm`, `adc` -> `McuAdc`, else `PinError("pin type <t> not supported on mcu")`.

`ClockFile`: file-mode `ClockSync` and `SecondarySync` (`connect_file`, `print_time_to_clock`, `clock_to_print_time`, `estimated_print_time`, `mcu_freq`); `calibrate_clock` is a shell (`SecondarySync.calibrate_clock: plan 5`, dead code in batch).

`CommandWrapper` (`send`, `msgtag`, `command_queue`; `send_wait_ack` is a shell, plan 5) and `QueryCommand` (looks up both formats, request first; `send` is a shell, plan 5).

Pin objects: `McuDigitalOut`, `McuPwm`, `McuAdc`, `McuEndstop`, and `McuTrsync` and `TriggerDispatch` with the shells below. All six delete copy and move (their registered callbacks capture `this`, Changes 62); consumers own them through pointers.

Shells of U.10 and U.11 (each throws `NotPortedError("<PyClass.method>: plan <n>")`, Changes 13): `McuEndstop::home_start`, `home_wait`, `query_endstop` (plan 3); `McuTrsync::start`, `set_home_end_time`, `stop` (plan 3); `TriggerDispatch::start`, `wait_end`, `stop` (plan 3); `McuDigitalOut::set_digital`, `McuPwm::set_pwm`, `McuAdc::handle_analog_in_state` (plan 4); `MCU_trsync._shutdown` handler (plan 4); `MCU._firmware_restart` and `MCU._firmware_restart_bridge` (plan 5), `MCU._shutdown` (plan 4), `MCU._disconnect`, `MCU._ready`.

## Private `McuModel` rules

- Raw queue by ordinal: `raw_queues_[n]` is the shim `::command_queue*` of the queue ordinal `n` (ordinal 0 is the default queue, allocated first, as `serialhdl.py:24`). `McuTrsync` reads it through `friend class McuTrsync`; `trdispatch_mcu_alloc` takes the raw queue of the trsync's own ordinal.
- `pins_` keeps the objects built through `setup_pin` alive (U.11); the trsync dispatchers they own die with them.
- Member order is destruction order backwards. `sink_queue_` is declared before everything that references it: the `QueueReaper`, `steppersync_`, `pins_`. The reaper frees `raw_queues_` through `sink_queue_` after the `StepperSync`, the pin objects and the trsync dispatchers are gone (`SinkQueue` never frees the shim queues it hands out; without the reaper every `McuModel` leaks them and leaves stale entries in the process-wide id map). `TriggerDispatch` declares `trdispatch_` before its trsyncs. The ASan/UBSan run of the units (115 tests) is clean with this order.
- Config callbacks run over the live list by index; a callback that registers another one is safe (the `std::function` is copied before the call).

## The 72 tests by file

`UT mcu_` prints `72 passed, 0 failed, 0 skipped`; the count per file is the one below, and the sum of the 10 files is 72.

| File | Tests | Names |
|---|---|---|
| `test_mcu_dictionary.cpp` | 7 | `mcu_dictionary_config_str_skr2`, `mcu_dictionary_constants_sorted_and_counted`, `mcu_dictionary_numeric_constants_unchanged`, `mcu_dictionary_enum_exact_and_fallback`, `mcu_dictionary_enumeration_view`, `mcu_dictionary_two_loaded_independent`, `mcu_dictionary_failed_load_clears` |
| `test_mcu_clock.cpp` | 5 | `mcu_clockfile_timer_rows`, `mcu_clockfile_main_before_and_after_connect`, `mcu_clockfile_secondary_adjusted`, `mcu_clockfile_connect_sets_sink_estimate`, `mcu_clockfile_calibrate_not_ported` |
| `test_mcu_model.cpp` | 9 | `mcu_model_construction_rows`, `mcu_model_tracked_reads`, `mcu_model_chip_and_registry`, `mcu_model_default_queue_first`, `mcu_model_missing_serial_error`, `mcu_model_max_stepper_error_value`, `mcu_model_shell_handlers`, `mcu_factories_table_rows`, `mcu_labels_texts` |
| `test_mcu_identify.cpp` | 10 | `mcu_identify_main_state`, `mcu_identify_reserved_pins`, `mcu_identify_clock_estimate`, `mcu_identify_rpi_linux`, `mcu_identify_bridge_handler`, `mcu_identify_missing_dictionary`, `mcu_identify_bad_dictionary_text`, `mcu_identify_missing_emergency_stop`, `mcu_constants_text_and_numbers`, `mcu_constants_errors` |
| `test_mcu_commands.cpp` | 6 | `mcu_command_lookup_texts`, `mcu_command_tags`, `mcu_command_send_record`, `mcu_command_send_large_clock`, `mcu_command_try_lookup`, `mcu_query_lookup_both` |
| `test_mcu_connect.cpp` | 10 | `mcu_connect_config_api_oids_and_callbacks`, `mcu_connect_rpi_stream`, `mcu_connect_rpi_command_in_stream`, `mcu_connect_callbacks_live_list`, `mcu_connect_pin_alias_crc`, `mcu_connect_error_mapping`, `mcu_connect_get_config_lookup_first`, `mcu_connect_too_few_moves`, `mcu_connect_ready_returns`, `mcu_connect_bare1_stream` |
| `test_mcu_pins.cpp` | 12 | `mcu_digital_out_lines`, `mcu_digital_out_errors`, `mcu_digital_out_move_slot_count`, `mcu_pwm_software_lines`, `mcu_pwm_hardware_truncation`, `mcu_pwm_start_value_invert`, `mcu_pwm_errors`, `mcu_pwm_move_slots`, `mcu_adc_c00_lines`, `mcu_adc_thermistor_clamps`, `mcu_adc_no_sample_no_oid`, `mcu_adc_missing_adc_max` |
| `test_mcu_trsync.cpp` | 6 | `mcu_trsync_oid_queue_handler`, `mcu_trsync_config_lines`, `mcu_trigger_dispatch_second_mcu`, `mcu_trsync_shared_axis_error`, `mcu_trsync_add_stepper_dedupe`, `mcu_trsync_shells` |
| `test_mcu_endstop.cpp` | 5 | `mcu_endstop_lines_and_pullup`, `mcu_endstop_oid_order`, `mcu_pin_setup_dispatch`, `mcu_pin_setup_unsupported_type`, `mcu_endstop_shells` |
| `test_mcu_flush.cpp` | 2 | `mcu_flush_callbacks_and_early_returns`, `mcu_flush_register_stepqueue_order` |

Besides the 72 runtime tests, `static_assert` pins in `test_mcu_trsync.cpp` (`McuTrsync`, `TriggerDispatch`), `test_mcu_pins.cpp` (`McuDigitalOut`, `McuPwm`, `McuAdc`) and `test_mcu_endstop.cpp` (`McuEndstop`) check that none of these types is copy constructible.

## Measured numbers

Gate runs under the job prefix `s2-p3-mcu-` on the clean tree `3430487573e0cb22db58b5203daf75e419957b71`.

- `G1 --track p3 --branch --only 1,2`: stage 2 `unit dict_ 10 passed, 0 failed, 0 skipped [ok]` (also `pynum_` 17, `libm_` 5, `pyvlq_` 9, `cmdenc_` 9, `mcusink_` 7, `sha256_` 3, `numstream_` 12, all `[ok]`); last line `gate: stages 1,2 done (partial run, no verdict)`.
- `G4 --track p3 --branch`, in order: `g4 inputs: 32 scenarios [ok]` (and `refs.sha256 holds 32 scenario keys`, `manifest check, 0 unkeyed 0 missing 0 stale`, `32 references hold settings.jsonl and objects.jsonl`); `g4 build musl: kc_p3_tests [ok]`; `g4 build glibc: kc_run [ok]`; `g4 unit mcu: 72 passed, 0 failed, 0 skipped [ok]` (the stage-3 group runs print `core` 43 passed and `mcu` 72 passed; the name check passed); `g4 pi: 32 private homes built [ok]`; `g4 san unit: 115 passed, 0 failed, 0 skipped [ok]` (core 43 plus mcu 72); stages 5 to 8 and the `san run` part of stage 9 print `partial note: g4 <label> needs motion io misc`; stage 10 `paths` four lines `[ok]` (`kc_check_paths: ok (10 checks, 1 stubs)`, clean tree, head `3430487573e0cb22db58b5203daf75e419957b71`, `numerics_lint`); stage 11 `old` ten lines `[ok]` (`ctest` 9 of 9, 0 skipped; `ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` 936, `gcode_rt_diff` 106, `cfg_tests` 34169 passed with 0 failed or mismatched; `nm ph::kc none`; `compile-commands: 143 kc commands`).
- Stage times (the gate prints none; these are the gaps between the modification times of its job files): stage 1 about 1 min, stage 2 (build) 2 min 39 s, stage 3 (unit) 1 min 35 s, stage 4 (pi) 54 s, stages 5 to 8 under 1 s (partial notes), stage 9 (sanitizers) 1 min 7 s, stage 10 (paths) 2 min 9 s, stage 11 (old) 6 min 42 s; total 16 min 1 s.
- Tests per file: see the table above. Several tasks also ran the unit tests on the aarch64 node (macstudio) as a cross-check, all with 0 failed and 0 skipped; the gate's own unit runs are musl.

## Doubles and duplications accepted

All are in `host/test/kc/p3/mcu_testenv.h` (anonymous namespace, inline functions, no test names; contract Changes 14 and 48). The same kind of double is repeated by `p3_testenv.h`, `motion_testenv.h` and `test_io_util.h` by design: one test executable, one owner per file and the one-definition rule leave no shared header that every track may edit.

- `FakeStepper` (a `McuStepper` double for the trsync and endstop tests: name, MCU and pulse-duration stubs) and the fake `error_mcu` row (`FakeErrorMcu`, whose class label is `PrinterMCUError`, and `fake_error_mcu_factory`) are the track's own doubles; the motion and io tracks hold their own stand-ins (Changes 48).
- `McuFixture` builds a `Printer` that carries `StartArgs` dictionaries, which `TestPrinter` cannot (its `StartArgs` is empty, so an `McuModel` could not identify). Its set-up therefore repeats the member list of `TestPrinter` and the `TestPrinter::root` steps (Changes 14).
- The configs `kMain` and `kTwo` (the second adds `[mcu rpi]`) and the helper `strip_i` (strips the leading index of an E row) live once in `mcu_testenv.h`; `test_mcu_clock.cpp` and the others use them from there. The same header holds `what_of`, `skr2_json`, `edit_dict`, `linux_json`, `crc_of`, `hex_bytes` and `sent_equals`.
- `sent_equals` compares the encoded bytes of a sink (never decoded text; the references hold the Python text). `crc_of` is the Klipper `zlib.crc32` of the lines joined by a newline.

## Deviations from the contract and readings taken

Each entry names the commit that made it.

- Two labels beyond the seeded array, one beyond the base inventory: `kLabelsMcu` was seeded with `MCU._mcu_identify`, U.3 added six (`MCU.__init__`, `MCU._firmware_restart`, `MCU._connect`, `MCU._shutdown`, `MCU._disconnect`, `MCU._ready`) and U.2 the two clock labels, U.4 (`f915631`) added `MCU._firmware_restart_bridge` and U.10 (`55a00b3`) added `MCU_trsync._shutdown`; `kLabelsMcu` now holds 11 texts. The bridge handler is registered only for a CAN bridge, so no scenario's reference has it (it is not in the inventory of `kc-as-built-p3-base.md`, which lists the other ten). `mcu_labels_texts` follows the count (9 at U.3, 10 at U.4, 11 at U.10).
- `mcu_model_shell_handlers` (U.3, `78be782`) pins "no throw, owner `MCU._shutdown`" for `klippy:shutdown`, not the `NotPortedError` the brief expected: `Printer::register_event_handler` wraps every `klippy:shutdown` handler in a `std::exception` catch (`klippy.py:211-215`), so a shell cannot propagate. `MCU._disconnect` cannot be reached through `send_event` because the earlier core shell `GCodeDispatch._handle_disconnect` throws first; the rows test pins its registration. `klippy:firmware_restart` does throw `MCU._firmware_restart: plan 5`.
- Extra private `QueueReaper` (U.3, `78be782`), see the private rules.
- U.3 `is_fileoutput()` returns the sink's flag (true for a `RecordingSink`) instead of a literal. `stats_base_` is a real number (`STATS_SUMSQ_BASE` goes through `get_constant_float`).
- U.6 (`9b73ba6`) omits the `get_constant('MCU')` pin-map read of `_send_config`: no observable output. `get_config` is looked up twice, as `_connect` does.
- U.4 (`f915631`): `constants()` is iterated in sorted-key order for the `RESERVE_PINS_` loop, where Python iterates in file order. It changes only which of two conflicting reservations errors first (the SKR2 and linux dictionaries have no such pair). A missing dictionary for the MCU is a plain `KcError` with the Python `open(None)` text (`expected str, bytes or os.PathLike object, not NoneType`), a class that is neither `ConfigError` nor `ProtocolError`.
- `CANBUS_BRIDGE` handler (U.4): a non-empty `CANBUS_BRIDGE` constant registers `klippy:firmware_restart` with owner `MCU._firmware_restart_bridge` (a shell, plan 5), pinned by `mcu_identify_bridge_handler`.
- The empty-parser default messages are not preloaded: the `identify` and `identify_response` entries of `msgproto.py:9-12` enter `dictionary()` with the load of a dictionary, so `identify` is not in `dictionary()` before `_mcu_identify`. The three optional commands `emergency_stop_`, `reset_`, `config_reset_` are reset before `load_json`, because they point into the dictionary that `load_json` replaces.
- U.8 (`7956c90`): `McuPwm::build_config` calls `estimated_print_time(0.)` where `mcu.py` passes `reactor.monotonic()`; in file mode the argument is ignored and the clock read has no side effect, and `McuModel` exposes no reactor accessor. `d4cb511` reworded two comments that held a rule-6 guard word (comments only).
- U.11 (`e7b799b`): `McuEndstop` stores neither `invert` nor `rest_ticks` (only the post-cut shells use them; plan 3 adds them). Its `setup_pin` dispatch is the same four-way table for every caller.
- `2f0d258`: copy and move of the `[this]`-callback classes deleted, `McuEndstop` included, and the never-read `McuModel&` member of `TriggerDispatch` removed (contract Changes 62).
- U.12 (`3430487`): the flush callback parameter renamed `flush_clock` (see the frozen interfaces).
- U.8 `build_config` and U.9 `McuAdc::build_config` follow `mcu.py:431-473` and `:513-541`; the register_response call of the ADC has no effect in file mode and is not made.
- Contract Changes entries that name this track: 13 and 47 (the base lands `get_max_stepper_error` and six shells; the mcu track defines the bodies and edits `mcu_model.h` for private members only), 14 and 48 (`mcu_testenv.h` and the accepted duplication), 59 (a dictionary or `--dict` key is the MCU's section name), 62 (not copyable).

## Facts with no stream effect, left untested

- The `reset`, `config_reset` and `SERIAL_BAUD` state of `_mcu_identify`. `reset_` and `config_reset_` are looked up with `try_lookup_command` (rpi has none); `SERIAL_BAUD` is not read.
- The restart command lists (`restart_cmds_`) and `queue_pwm_out` as an `on_restart` line: nothing in file mode sends them, so the stream cannot show a difference.

## Reference streams: where each is pinned

- `c00`: `allocate_oids count=29`, the 45 lines of C class and `finalize_config crc=942140474` are pinned by G4 stage 6 on the merged tree, not by a unit test: the lines derive from the owner chain and stay out of committed files (rules 4 and 8). The owner thermistor pairs are covered by the arithmetic tests `mcu_adc_c00_lines` and `mcu_adc_thermistor_clamps`, and by io's own pair test.
- `m01` (`bare1.kcfg`): the 18 body lines, 2 init lines and `finalize_config crc=3215279577` are pinned here by `mcu_connect_bare1_stream` (construction order of `m01`, CRC also checked through `crc_of`).
- The `[mcu rpi]` pair `allocate_oids count=0` and `finalize_config crc=3912464276` is pinned here by `mcu_connect_rpi_stream` and `mcu_adc_no_sample_no_oid`; `mcu_connect_rpi_command_in_stream` shows that a command on `rpi` changes the stream (`count=1`, the `config_*` line, another CRC) and is not swallowed by a fixed pair.

## Open items

- The Python `TypeError` text of a missing dictionary (`expected str, bytes or os.PathLike object, not NoneType`) is reproduced from the CPython message and pinned only by class; no reference scenario has an MCU without a dictionary.
- The `%.17g` text of a non-integral numeric constant (`Dictionary::config_str`) is reproduced from the rule, not compared to a CPython `str(float)`; the SKR2 and linux dictionaries have none. `json_mini` stores numbers as doubles, so JSON `1.0` and `1` are the same constant (both `1`).
- The real `linux.dict` (the `[mcu rpi]` dictionary) is exercised only at G4 stage 5 and 6 on the merged tree; the unit tests use the SKR2 dictionary and `linux_json()`, the SKR2 messages with the constants of a linux-process MCU and no `reset` command.
- The live run and compare stages of G4 (stages 5 to 8 and the `san run` part of 9) are partial on this branch and run for the first time on the merged tree (G.5).
