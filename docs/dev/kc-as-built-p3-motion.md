# Stage 2 kc: as built, plan 2 motion track (P3, F2a scope)

Written by Task N.15 on branch `s3-motion`. Every number below was printed by a cluster job (names in `### Cluster jobs` of `## Measured numbers`) or by a text filter on the committed tree; the branch gate verdict is `GATE G4: PASS (partial: g4 run needs io misc, g4 compare needs io misc, g4 labels needs io misc, g4 thermistor needs io misc, g4 san run needs io misc)`, taken on the committed tree `66168dad984543e7859e7e1193a84e65d8c3a775`.

Source tree: `host/src/kc/motion/` (one unit per `.cpp`, private classes in the `*_impl.h` beside it, never in `host/include`); cross-track headers `host/include/ph/kc/units/{toolhead,stepper,force_move,stepper_enable,gcode_move}.h`; labels `host/include/ph/kc/labels_motion.h`; tests `host/test/kc/p3/test_motion_*.cpp` with the helper header `host/test/kc/p3/motion_testenv.h`.

## Frozen interfaces

### The five cross-track headers (`host/include/ph/kc/units/`, contract 4.17, unchanged since the skeleton)

- `toolhead.h`: `class ToolHead : public Module`, `kLabel` "ToolHead"; pure virtuals `flush_step_generation()`, `note_step_generation_scan_time(double delay, double old_delay = 0.)`, `double get_last_move_time()`, `register_lookahead_callback(std::function<void(double print_time)>)`, `register_step_generator(std::function<void(double flush_time)>)`.
- `stepper.h`: `class McuStepper` (not a `Module`): `get_name(bool short_name = false) const`, `McuModel& get_mcu() const`, `setup_default_pulse_duration(double, bool step_both_edge)`, `std::pair<double, bool> get_pulse_duration() const`.
- `force_move.h`: `class ForceMove : public Module`, `kLabel` "ForceMove": `McuStepper& lookup_stepper(const std::string&)` (`ConfigError("Unknown stepper <n>")`).
- `stepper_enable.h`: `class EnableTracking` (`is_motor_enabled`, `has_dedicated_enable`, `register_state_callback`) and `class PrinterStepperEnable : public Module`, `kLabel` "PrinterStepperEnable": `lookup_enable(name)`, `get_steppers()`.
- `gcode_move.h`: `class MoveTransform` (`get_position`, `move`) and `class GCodeMove : public Module`, `kLabel` "GCodeMove": `MoveTransform* set_move_transform(MoveTransform*, bool force = false)`, `reset_last_position()`.

The implementations are `McuStepperImpl`, `ToolHeadImpl`, `ForceMoveImpl`, `StepperEnableImpl` (with `EnableTrackingImpl`) and `GCodeMoveImpl`.

### Private classes other tracks may meet (`host/src/kc/motion/*_impl.h`)

- `stepper_impl.h`: `McuStepperImpl : McuStepper`, non-copyable (the config callback and the connect handler hold `this`); public accessors `step_dist()`, `oid()`, `get_trapq()`, `set_trapq()`, `get_stepper_kinematics()`, `set_stepper_kinematics()` (two overloads: an owning one, and one for a kinematics object already owned), `setup_itersolve_cartesian(char)`, `setup_itersolve_extruder()`, `add_active_callback()`, `active_callback_count()`, `generate_steps(double)`, `get_commanded_position()`, `get_mcu_position()`, `set_mcu_position()`; shells `set_position`, `get_past_mcu_position`, `mcu_to_commanded_position`.
- `rail_impl.h`: `PrinterRail` (constructor `(Config&, bool need_position_minmax = true, std::optional<double> default_position_endstop = nullopt, bool units_in_radians = false)`, `get_name`, `get_range`, `get_homing_info`, `get_steppers`, `get_endstops`, `add_extra_stepper`, `setup_itersolve_cartesian`, `generate_steps`, `set_trapq`), `HomingInfo`, the free functions `load_stepper` (PrinterStepper), `lookup_multi_rail`, `endstop_add_stepper`, `endstop_position`.
- `toolhead_impl.h`: `ToolHeadImpl : ToolHead, MoveTransform` (accessors `max_velocity`, `max_accel`, `junction_deviation`, `max_accel_to_decel`, `min_cruise_ratio`, `square_corner_velocity`, `kin_flush_delay`, `kin_flush_times`, `print_time`, `special_queuing_state`, `can_pause`, `step_generator_count`, `all_mcus`, `lookahead`, `get_kinematics`, `get_trapq`, `get_max_velocity`, `get_extruder`, `set_extruder`), `LookAheadQueue` (`set_flush_time`, `get_last`, `flush`, `junction_flush`), `MotionExtruder` (the one extruder type of a toolhead; `update_move_time`), `DummyExtruder`, the forward declaration `struct Move;` and its deleter `MoveDelete` (contract 6.2 lists `Move` as declared; `Move` itself is plan 3's, so `MoveDelete::operator()` is a shell).
- `kinematics_impl.h`: `CartKinematics` (rails, `axes_min`, `axes_max`, `max_z_velocity`, `max_z_accel`, `get_steppers`).
- `extruder_impl.h`: `ExtruderStepper` (non-copyable; `handle_connect`, `pressure_advance`, `smooth_time`, `config_pa`, `config_smooth_time`) and `PrinterExtruder : Module, MotionExtruder` (`get_trapq`, `get_heater`, `get_name`, `extruder_stepper`, the nozzle and limit accessors, shells `check_move` and `move`); the `extruder` null-factory row and the late hook belong to it.
- `probe_impl.h`: `PrinterProbe`, `ProbeEndstopWrapper : PinObject`, `ProbeCommandHelper`, `ProbeOffsetsHelper`, `ProbeSessionHelper`, `HomingViaProbeHelper : PinChip` (non-copyable: the chip registry keeps its address); `probe_points_impl.h`: `ProbePointsHelper`.
- The remaining units, each with its private class: `StepperEnablePin`, `QueryEndstops`, `PrinterHoming`, `PrinterMotionReport`, `ManualProbe`, `IdleTimeout`, `InputShaper` (`InputShaperParams`, `AxisInputShaper`), `FirmwareRetraction`, `PrinterSkew` (`SkewProfile`), `ExcludeObject`, `BedMesh` (`MeshParams`, `OrigParams`, `RapidScanHelper`, `ProbeManager`, `BedMeshCalibrate`, `MoveSplitter`, `ProfileManager`, `BedMeshStatus`).

### The 19 rows and the two late hooks (`factories_motion.cpp`)

Fourteen rows with a load function: `force_move`, `stepper_enable`, `motion_report`, `query_endstops`, `homing`, `probe`, `gcode_move`, `manual_probe` (status Stub, as contract 6.2 says), `idle_timeout`, `input_shaper`, `firmware_retraction`, `skew_correction`, `exclude_object`, `bed_mesh`. Five null-factory rows, unit `ToolHead`: `printer`, `stepper_x`, `stepper_y`, `stepper_z`, `extruder`. Two late hooks: `toolhead` (order 10, `toolhead_add_printer_objects`) and `extruder` (order 20, `extruder_add_printer_objects`).

### The label array

`labels_motion.h` holds 94 label constants (`inline constexpr const char*`) and the array `kLabelsMotion` with 94 entries, one per constant, none twice. `motion_labels_cover_registrations` (N.14) checks that every text the motion units register is in it.

### The tests (82 names, by file)

- `test_motion_calc.cpp` (4): `motion_calc_step_maths`, `motion_calc_homing_positive_dir`, `motion_calc_junction_deviation`, `motion_calc_extruder_defaults`.
- `test_motion_stepper.cpp` (6): `motion_stepper_construction_rows`, `motion_stepper_names_and_step_dist`, `motion_stepper_build_config_text`, `motion_stepper_dir_pin_other_chip_error`, `motion_stepper_kinematics_and_trapq`, `motion_stepper_shells`.
- `test_motion_enable.cpp` (4): `motion_enable_constructor_rows`, `motion_enable_register_stepper_dedicated`, `motion_enable_shared_pin`, `motion_enable_no_pin_and_lookup_errors`.
- `test_motion_force.cpp` (3): `motion_force_constructor_rows_enabled`, `motion_force_constructor_rows_default`, `motion_force_lookup_stepper`.
- `test_motion_report.cpp` (5): `motion_report_constructor_rows`, `motion_report_register_stepper_endpoints`, `motion_query_endstops_constructor`, `motion_query_endstops_register_order`, `motion_homing_g28_row`.
- `test_motion_rail.cpp` (7): `motion_rail_x_read_order_and_values`, `motion_rail_rows_oids_and_queues`, `motion_rail_homing_info_and_range`, `motion_rail_error_texts`, `motion_rail_extra_stepper_shares_primary_endstop`, `motion_rail_extra_stepper_same_pin_reuses_endstop`, `motion_rail_set_trapq_and_generate_steps`.
- `test_motion_probe.cpp` (5): `motion_probe_read_order_and_values`, `motion_probe_constructor_rows_and_oids`, `motion_probe_chip_and_virtual_endstop`, `motion_probe_z_rail_uses_the_wrapper`, `motion_probe_z_position_source`.
- `test_motion_gcodemove.cpp` (7): `motion_gcode_move_constructor_rows`, `motion_gcode_move_not_ready_flags_and_help`, `motion_gcode_move_set_move_transform`, `motion_gcode_move_ready_handler`, `motion_manual_probe_constructor`, `motion_manual_probe_endstop_commands`, `motion_idle_timeout_reads_rows_and_ready`.
- `test_motion_toolhead.cpp` (9): `motion_toolhead_read_order_values`, `motion_toolhead_constructor_rows`, `motion_toolhead_oids_and_all_mcus`, `motion_toolhead_kinematics_wrap`, `motion_toolhead_state_and_shells`, `motion_probe_identify_adds_z_stepper`, `motion_toolhead_flush_step_generation`, `motion_toolhead_scan_time_and_lookahead_callback`, `motion_toolhead_repeat_get_last_move_time`.
- `test_motion_lookahead.cpp` (1): `motion_lookahead_empty_queue`.
- `test_motion_extruder.cpp` (8): `motion_extruder_read_order_values`, `motion_extruder_computed_defaults_recorded`, `motion_extruder_rows`, `motion_extruder_connect_chain`, `motion_extruder_connect_without_pressure_advance`, `motion_extruder_dummy_replaced`, `motion_report_connect_lists`, `motion_toolhead_flush_after_connect_sends_nothing`.
- `test_motion_shaper.cpp` (5): `motion_shaper_reads_and_rows`, `motion_shaper_unsupported_type_and_frequency`, `motion_shaper_connect_wraps_xy`, `motion_retract_reads_rows`, `motion_retract_defaults_and_bounds`.
- `test_motion_skew.cpp` (5): `motion_skew_constructor_rows`, `motion_skew_stored_profile_reads`, `motion_skew_connect_installs_transform`, `motion_exclude_constructor_rows`, `motion_exclude_connect_lookup`.
- `test_motion_bedmesh.cpp` (6): `motion_bedmesh_read_order_values`, `motion_bedmesh_base_points`, `motion_bedmesh_constructor_rows`, `motion_bedmesh_transform_conflict_and_get_position`, `motion_bedmesh_pair_parse`, `motion_bedmesh_error_texts`.
- `test_motion_chain.cpp` (7): `motion_chain_oid_map`, `motion_chain_connect_handler_order`, `motion_chain_config_text`, `motion_chain_move_transform_chain`, `motion_chain_status_flags`, `motion_factories_table_rows`, `motion_labels_cover_registrations`.

### `motion_testenv.h`: helpers and fakes (contract 3.9 and Changes 48)

Header-only, everything in an anonymous namespace, free functions `inline`; it is a motion file (it carries no test name). The duplication of these doubles with `p3_testenv.h`, `mcu_testenv.h` and `test_io_util.h` is the accepted one of Changes 48; plan 3's Task 0 may fold the shared doubles into one base-owned header.

- Config constants: `kMcu`, `kPrinter`, `kStepperX`, `kStepperY`, `kStepperZ`, `kProbe`, `kExtruder`.
- Helpers: `what_of` (the text an exception carries), `member_text`, `evs` (E rows reduced to `<ev>|<a>|<b>`), `delta`, `has_row`, `acc`, `acc_flat` (the access tracker), `sent_index` (the position of an encoded message in what an MCU has taken).
- `MotionFixture`: a `Printer` that carries the SKR dictionaries and stands in for the read_config steps (configfile object, root `Config`, early hooks; with `sections` also a `load_object` per section and the late hooks); members `mcu()`, `identify()`, `connect()`, `webhooks()`, `rows()`.
- Recording fakes of other tracks' units: `FakeWebHooks` (records endpoints and mux endpoints in call order, calls nothing), `FakeMacro` (a `PrinterGCodeMacro` that reads the option and compiles nothing), `FakeHeater` and `FakeHeaters` (a `PrinterHeaters` whose `setup_heater` reads `sensor_type` first), `FakeDummyModule` with `fake_dummy_factory` (the `statistics` and `tuning_tower` rows of misc that `ToolHead.__init__` loads), `FakeErrorMcu` with `fake_error_mcu_factory` (the `error_mcu` row).

## Measured numbers

### Tests per file

Totals: 82 `KC_TEST(motion_` names (`command grep -h 'KC_TEST(motion_' host/test/kc/p3/test_motion_*.cpp | wc -l`). Per file: calc 4, stepper 6, enable 4, force 3, report 5, rail 7, probe 5, gcodemove 7, toolhead 9, lookahead 1, extruder 8, shaper 5, skew 5, bedmesh 6, chain 7. The unit stage ran the three groups present on this branch: `core` 71, `mcu` 72, `motion` 82 passed, 0 failed, 0 skipped (`io` and `misc` match no test on this branch, as expected); the ASan/UBSan run of all units passed 225 (= 71 + 72 + 82) with `asan-init kc_p3_tests 1`.

### Branch gate run (`KG G4 --track p3 --branch`, tree `66168dad`)

Printed lines (every one `[ok]`, no `[FAIL`):

- stage 1: `g4 inputs: 32 scenarios`, `refs.sha256 holds 32 scenario keys`, `manifest check, 0 unkeyed 0 missing 0 stale`, `32 references hold settings.jsonl and objects.jsonl`
- stage 2: `g4 build musl: kc_p3_tests`, `g4 build glibc: kc_run`
- stage 3: `g4 unit motion: 82 passed, 0 failed, 0 skipped`
- stage 4: `g4 pi: 32 private homes built` (32 lines `pi <id> rc=0`)
- stages 5 to 8: `partial note: g4 run|compare|labels|thermistor needs io misc`
- stage 9: `g4 san unit: 225 passed, 0 failed, 0 skipped`, `partial note: g4 san run needs io misc`
- stage 10: `paths kc_check_paths: ok (10 checks, 1 stubs)`, `paths clean tree`, `paths head 66168dad984543e7859e7e1193a84e65d8c3a775`, `paths numerics_lint`
- stage 11: `old ctest 100% tests passed`, `old ctest skipped 0`, `old ctest total 9`, `old ph_tests passed 35839 >= 35839, failed 0`, `old gcode_rt_tests passed 8750 >= 8750, failed 0`, `old ratos_diff match 936 >= 936, mismatch 0`, `old gcode_rt_diff match 106 >= 106, mismatch 0`, `old cfg_tests passed 34169 >= 34169, failed 0`, `old nm ph::kc none`, `old compile-commands: 184 kc commands`
- last line: `GATE G4: PASS (partial: g4 run needs io misc, g4 compare needs io misc, g4 labels needs io misc, g4 thermistor needs io misc, g4 san run needs io misc)`

Stage times (the gate prints none; these are the modification times of the stage tables of the run on 2026-12-07, each the time a stage ended): stage 1 05:07, stage 2 05:10, stage 3 05:13, stages 4 to 8 05:14, stage 9 05:17, stage 10 05:18, stage 11 05:25; the run ended 05:25:20.

### Cluster jobs

The cluster jobs of the branch gate run and its `--only 10` rerun (job prefix `s2-p3-motion-`; the hex suffix is the file-list hash that `kc_jt` appends): `g4-inputs`,
`g4-build-360fe485`, `g4-runbuild-360fe485`, `g4-unit-360fe485`, `g4-pi`, `g4-san-360fe485`, `old-360fe485`, `paths-lint` (twice: the run and the rerun). The numbers of the
tables above come from these jobs; the figures counted with `command grep` and `git` (the test names, the `NotPortedError` sites, the labels) come from text filters on the
committed tree. Laptop work: git, ssh, text filters and `kc_check_paths.sh` only.

### `NotPortedError` sites

- Step 1 figure: `command grep -rn 'NotPortedError' host/src/kc/motion | wc -l` prints 28 (every line that names the type: the 17 throwing sites in `.cpp` files, the shell factory header `motion_shell.h`, one `catch` in `toolhead.cpp`, and comment lines of `*_impl.h` and sources).
- Throwing sites in code by plan: plan 3: 16 direct throws; plan 4: 0; plan 5: 1 (`MCU_stepper._query_mcu_position` in `stepper.cpp`, plan 5 because it needs a live MCU).
- Shells made through `motion_shell_handler`, `motion_shell_event` and `motion_shell_timer` (73 call sites in 17 sources): plan 3: 67; plan 4: 6 (`M104` and `M109` of the extruder, and the four `firmware_retraction` commands); plan 5: 0.
- By plan, the two groups together: plan 3: 83, plan 4: 6, plan 5: 1 (90).
- `command grep -rn 'trapq_alloc' host/src/kc/motion` prints nothing (every trapq is a `chelper::Trapq`, amendment 85); N.15 had to reword one comment of `force_move_impl.h` for this (commit `66168da`), the code was already free of it.

## Deviations from the contract

Plan-2 rule: a method that runs after the cut is a shell; these are real or different because the cut runs them, or because the config phase needs them.

- N-D1: `McuStepperImpl::set_trapq`, `set_stepper_kinematics`, `get_mcu_position`, `get_commanded_position` and `set_mcu_position` are real (contract 6.2 lists them as real in the cut; they are the ones `setup_itersolve`, `InputShaper.connect` and the connect chain call).
- N-D2: `ToolHead.get_position` (`ToolHeadImpl::get_position`, the commanded position) is real, because `GCodeMove._handle_ready`, `PrinterSkew` and `BedMesh` read it at connect time through the `MoveTransform` interface.
- N-D3: `PrinterSkew` and `BedMesh` (with a null z mesh) are real in the parts the cut runs (constructor, `_handle_connect`, `get_position`); `PrinterSkew.move` and `BedMesh.move` are shells (plan 3).
- N-D4: `GCodeMove._handle_ready` is real (it calls `reset_last_position`), because the cut reaches `klippy:ready`.
- N-D5: `McuStepperImpl::get_pulse_duration` returns 0.0 for a None duration (the interface returns a `std::pair<double, bool>`, there is no optional; no reader looks at it before the TMC sets it).
- N-D6: only `cartesian` kinematics are built. Klipper also builds `corexy` and the others without error; kc answers `ConfigError("Error loading kinematics '<name>'")`, so such a config is not startable, which is safe (the owner chain and `bare1.kcfg` are cartesian). A `[dual_carriage]` section is a `NotPortedError("CartKinematics.__init__", 3)`.
- N-D7: a non-zero `shaper_freq_x` or `shaper_freq_y` is a shell (`NotPortedError("InputShaperParams.get_shaper", 3)`); a zero frequency builds the none shaper.
- N-D8: `PrinterMotionReport::connect` (N.10) and the probe's `_handle_mcu_identify` handler (N.8) are real; they were shells when their units landed (N.4, N.6); N.8 had to update one N.6 probe test when the identify handler became real (listed below).
- N-D9: the `extruder` late hook is separate from the `toolhead` hook (order 20 against 10), as the extruder is built after `ToolHead`'s constructor, which installs a `DummyExtruder`.
- N-D10: `motion_testenv.h` is a motion file: the motion track owns it although the contract's file list of 3.5 names only the sources, `test_motion_*.cpp`, the cmake file and this note (Changes 16 and 48).
- N-D11: `ToolHead` has plan-3 stubs where Klipper's code needs moves: the flush timer callback, `klippy:shutdown`, `G4`, `M400`, `SET_VELOCITY_LIMIT`, `M204`, `ToolHead.move`, a non-empty `LookAheadQueue.flush`, `register_lookahead_callback` on a non-empty queue, and `Move.release`. All throw `NotPortedError(..., 3)`.
- N-D12: the `ToolHead` cut calls (`_calc_print_time`, `_advance_flush_time`, `_flush_lookahead`, `flush_step_generation`, `get_last_move_time`) are real as contract 6.2 says, but only for an empty look-ahead queue.
- N-D13 (final fix wave, MS-02): `mcalc::steps_per_rotation` takes the section name as its first argument and multiplies `full_steps_per_rotation` by `microsteps` with `__builtin_mul_overflow`. Python multiplies exact big integers (`stepper.py:290`) and goes on; a product that does not fit an `int64_t` (above about 9.2e18) is here `ConfigError("Option 'full_steps_per_rotation' times option 'microsteps' is too large in section '<section>'")` instead of a signed overflow. Both options have only a minimum of 1, so the product is reachable from a user config, but not from the owner chain or `bare1.kcfg`; `motion_calc_step_maths` pins the largest square that fits and the overflow text.

### Items the controller asked to record, each with its commit

- RTTI (`dynamic_cast`, `dynamic_pointer_cast`) in the motion units; an open item for stage 4, where the firmware build has RTTI off today (other tracks' units in the merged tree, `spi_bus.cpp` and `tmc_uart.cpp` of io, use it too; they are not in this branch, so that part is as the controller reported it). Sites in the motion sources: `stepper.cpp` chip to `McuModel` (N.2, `05f3fe6`); `rail.cpp` `McuEndstop` dispatch (N.5, `d5179fa`) and `ProbeEndstopWrapper` dispatch (N.6, `fe7607f`); `probe.cpp` endstop check (N.6, `fe7607f`); `gcode_move.cpp` toolhead to `MoveTransform` (N.7, `8d386c7`); `toolhead.cpp` registry entry to `McuModel` (N.8, `0e70d7c`); `stepper_enable.cpp` `McuDigitalOut` (N.3, `41f2275`); `motion_report.cpp` `PrinterExtruder` (N.10, `a09344a`); `bed_mesh.cpp` toolhead to `MoveTransform` (N.13, `aab7e7a`). The tests use it to reach private classes (`dynamic_pointer_cast` in every `test_motion_*.cpp`, `dynamic_cast<DummyExtruder*>` in N.8 and N.10 tests).
- Constructors that register a handler or callback capturing `this`, or a raw pointer into a rail-owned stepper. All are harmless while a config error ends the run (the printer, the rails and the toolhead live to the end); it is a plan 3 item to make the lifetimes explicit. `this` captures: `McuStepperImpl` connect handler (N.2, `05f3fe6`), `EnableTrackingImpl` active callback (N.3, `41f2275`, guarded by a `weak_ptr` flag), `GCodeMoveImpl` ready handler and `IdleTimeout` ready handler (N.7, `8d386c7`), `HomingViaProbeHelper` chip registration (N.6, `fe7607f`) and its identify handler (N.8, `0e70d7c`), `ExtruderStepper` connect handler and `PrinterMotionReport` connect handler (N.10, `a09344a`), `InputShaper` connect handler (N.11, `1c27254`), `PrinterSkew` and `ExcludeObject` connect handlers (N.12, `46e0772`), `BedMesh` connect handler (N.13, `aab7e7a`, guarded by a `weak_ptr` flag). Raw pointers into steppers that the rails own: the step generators registered by `CartKinematics` (N.8, `0e70d7c`) and `PrinterExtruder` (N.10, `a09344a`), and the stepper map of `ForceMoveImpl` and `PrinterMotionReport` (N.3, `41f2275`, N.4, `710ddbd`).
- N.5 (`d5179fa`): `lookup_multi_rail` and `PrinterRail` take an optional `units_in_radians` parameter (default false), passed down to `PrinterStepper`; Klipper has it for rotary rails.
- N.6 (`fe7607f`): the rail's endstop dispatch (`endstop_add_stepper`, `endstop_position` in `rail.cpp`) knows `McuEndstop` and `ProbeEndstopWrapper`; any other `PinObject` type is a `KcError`.
- N.8 (`0e70d7c`): one assertion of an N.6 probe test changed, in `motion_probe_constructor_rows_and_oids`: the identify handler is real now, so firing `klippy:mcu_identify` in a fixture with no toolhead gives `Unknown config object 'toolhead'` instead of the shell text.
- ToolHead plan-3 stubs: see N-D11 (`0e70d7c` for the constructor-time shells and `Move.release`; `02fad55`, N.9, for `LookAheadQueue.flush` of a non-empty queue and `register_lookahead_callback` on a non-empty queue).
- The `motor_off` shell (`22eedd1`, "stepper_enable motor_off shell"): `PrinterStepperEnable::motor_off` throws `NotPortedError("PrinterStepperEnable.motor_off", 3)`; it was added before N.5, whose rails need the method to exist.
- N.10 (`a09344a`): the `motion_report` `klippy:connect` handler is routed through `PrinterMotionReport::connect()`, which N.4 had left a shell.
- The test doubles of `motion_testenv.h`: contract Changes 48 (listed above).
- N.13 (`aab7e7a`) was written during the cluster outage (the Slurm controller's root filesystem went read-only) and finished after the cluster came back on 2026-12-07 at 04:38.

## Open items

- The mcu track's `McuModel::get_max_stepper_error()` is the one dependency of `McuStepperImpl::build_config` (`stepper.cpp`); it is in this branch through HO-2 (`mcu_model.h`, `mcu_model.cpp`) and the unit tests pass against it. Nothing is left to do unless the mcu track changes its signature.
- The `FakeHeaters`, `FakeWebHooks` and `FakeMacro` doubles of `motion_testenv.h` stand in for the real io and misc classes. Closed by the merged-tree G4: the motion units ran against the real `PrinterHeaters::setup_heater` (the first read of `PrinterExtruder`'s constructor), the real `WebHooks` endpoint registrations of `motion_report`, `query_endstops` and `bed_mesh`, and the real `PrinterGCodeMacro::load_template` of `idle_timeout`, and all 32 scenarios were equal (`g4 compare: 32 of 32 scenarios equal [ok]`, first on tree `c41fe8a`, again on `a008e3e`; see `docs/dev/kc-as-built-p3-gate.md` section 2). The binding verdict is the M.1 run after the final fix wave.
- `ToolHead.__init__` loads `statistics` and `tuning_tower` (`kDefaultModules` in `toolhead.cpp`); they are misc's rows and the tests use `FakeDummyModule`. They met this track at the merge: the merged tree loads misc's real rows, and the same G4 compare (E rows, settings and objects of all 32 scenarios) is equal.
- Help strings and `DEFAULT_IDLE_GCODE` (`kDefaultIdleGcode` in `idle_timeout.cpp`) are pinned by the unit tests only: no gate compares them, because E rows carry no help or template text. This covers the help rule of the track conventions in every command-registering task (N.3, N.4, N.7, N.8, N.10 to N.13) and `motion_idle_timeout_reads_rows_and_ready` (N.7).
- RTTI in the motion units (see the list above) must be removed or enabled for the firmware build in stage 4.
- The lifetime of `this` captures and raw stepper pointers (see the list above) is a plan 3 item.
- Plan 3 owns the 83 plan-3 shells, plan 4 the 6 plan-4 shells and plan 5 the one plan-5 site (counts above); `Move` and the look-ahead queue contents, the kinematics other than `cartesian`, and the input shaper tables are the largest pieces.
