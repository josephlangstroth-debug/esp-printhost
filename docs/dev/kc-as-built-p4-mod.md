# Stage 2 kc: as built, plan 3 mod track (P4, stepper_enable, idle_timeout, force_move, firmware_retraction, input_shaper, motion_report)

Written by Task MD.13 on branch `s4-mod`, the close of the track (MD.1 to MD.12, checked here). Every number below was printed by a cluster job (names in `### Cluster jobs`) or by a text filter on the committed tree `ba10763` (the tree the verdicts of MD.13 Steps 1 to 4 were taken on); this note is the only file MD.13 adds. Contract means `docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 154. `K/` is Klipper 2817b348's `klippy/`.

Sources: `host/src/kc/motion/{stepper_enable,idle_timeout,force_move,firmware_retraction,input_shaper,motion_report}.cpp` and their private headers `*_impl.h` (contract 4.17, 6.2, Changes 41); tests `host/test/kc/p4/test_mod_{env,enable,idle,force,retract,shaper,report}.cpp` with the helper header `host/test/kc/p4/mod_testenv.h` (Changes 29); plan 2 tests edited under contract 3.8 (Changes 40): `host/test/kc/p3/test_motion_enable.cpp` (the `motor_enable` and `motor_disable` shell pins, MD.2; the `gcode:request_restart` and `motor_off` shell pins, MD.3) and `host/test/kc/p3/test_motion_shaper.cpp` (the shell loop of `motion_retract_reads_rows`, MD.10; the `SET_INPUT_SHAPER` shell assert and its then unused helper `run_command`, and the two `InputShaperParams.get_shaper` asserts renumbered to plan 5, MD.12).

Commits of the track (first parent): `f88e49d` MD.1, `ccf0a78` MD.2, `c4ff91a` MD.3, `dec8ce8` MD.4, `a77ba5f` MD.5 (the A-set marker, merged into `stage2-core` as `kc: merge mod A-set (plan 3)`), `d6e0a43` MD.6, `ccaccd9` exchange X5 (`s4-num`) and `4bb06df` the X5 manifest re-key (resolved to `stage2-core`'s `refs.sha256` at the HO-M merge), `ed25775` HO-A, `517f239` MD.7, `e91b251` MD.8, `743ae17` MD.9, `e5bfec7` MD.10, `5d08a0e` HO-M (with HO-N and contract entry 154), `23b90a7` MD.11, `ba10763` MD.12; then this note.

## Frozen interfaces

All six headers are private to `host/src/kc/motion` (contract Changes 41); the members below are public because a test names them. Everything else the plan 2 headers declared is unchanged.

### `stepper_enable_impl.h`

- `StepperEnablePin` (K/extras/stepper_enable.py:11-24): `virtual ~StepperEnablePin()`, `void set_enable(double print_time)` (:16-19: writes 1 when the count was 0, then counts up), `void set_disable(double print_time)` (:20-23: counts down, writes 0 when the count reaches 0), `virtual void send_digital(double print_time, int value)` (the seam: the default forwards to `mcu_enable->set_digital`; `MdPin` records instead). A line with no enable pin keeps its count 9999 and never reaches `send_digital`.
- `EnableTrackingImpl`: `motor_enable(double)` (:54-59) and `motor_disable(double)` (:60-67, arms the active callback again through the private `arm()`, guarded by the tracking object's lifetime), both `override` of the public unit interface.
- `StepperEnableImpl`: `motor_off()` (:91-98, walks the registration order, never the `std::map`), `motor_debug_enable(const std::string&, bool)` (:99-110), `StatusVal get_status(double)` (:111-114, `{"steppers": {name: Bool}}` in registration order); the `gcode:request_restart` handler and the commands `M18`, `M84` (one body) and `SET_STEPPER_ENABLE` (private `cmd_SET_STEPPER_ENABLE`, :121-128) are registered with the plan 2 names, owners and help.

### `idle_timeout_impl.h`

- Constants `kPinMinTime` 0.100 and `kReadyTimeout` 0.500 (K/extras/idle_timeout.py:15-16).
- `StatusVal get_status(double)` (`state`, `printing_time`).
- `void handle_sync_print_time(double curtime, double print_time, double est_print_time)` (:96-105; the Python parameter names, i.e. the event's three values in order).
- `double timeout_handler(double eventtime)` (:73-95, the timer callback registered by `handle_ready`), `double check_idle_timeout(double eventtime)` (:57-72, the Ready branch), `double transition_idle_state(double eventtime)` (:44-56: the state becomes Printing, then the plan 4 shell of the template render).
- Accessors `state()`, `last_print_start_systime()`, `idle_timeout()`, `timeout_timer()`; the private `cmd_SET_IDLE_TIMEOUT` (:107-113).

### `force_move_impl.h`

- The free `struct MoveTime { double axis_r, accel_t, cruise_t, cruise_v; }` and `MoveTime calc_move_time(double dist, double speed, double accel)` (K/extras/force_move.py:16-29).
- `ForceMoveImpl`: `bool force_enable(McuStepperImpl&)` (:58-67, `_force_enable`, returns was_enable), `void restore_enable(McuStepperImpl&, bool was_enable)` (:68-76, `_restore_enable`), `void manual_move(McuStepperImpl&, double dist, double speed, double accel = 0.)` (:77-95: the shared kinematics, borrowed and never owned by the stepper, and the module's trapq for one move, both put back). Private: `lookup_stepper_cmd` (:96-100, `Unknown stepper <n>`), `cmd_STEPPER_BUZZ` (:102-115), `cmd_FORCE_MOVE` (:117-125), `cmd_SET_KINEMATIC_POSITION` (:127-135).

### `input_shaper_impl.h`

- `InputShaperParams::update(const ph::gc::GCodeCommand&)` (K/extras/input_shaper.py:24-36: the two numbers assigned first, the type checked lower-cased, `Unsupported shaper type: <as given>`), `std::string InputShaperParams::report_text() const` (:44-48, 83-86).
- `AxisInputShaper::update(const ph::gc::GCodeCommand&)` (:60-62) and `report(const ph::gc::GCodeCommand&) const` (:83-86).
- `InputShaper`: `std::vector<AxisInputShaper>& shapers()`, `void cmd_SET_INPUT_SHAPER(ph::gc::GCodeCommand&)` (:160-166), `void update_input_shaping(bool as_command_error)` (:126-150: `CommandError` for the command, `ConfigError` for the connect handler; was private in plan 2).

### `firmware_retraction_impl.h`

- `StatusVal get_status(double)` (K/extras/firmware_retraction.py:26-32, four Floats in order) and the four command bodies `cmd_SET_RETRACTION` (:34-45), `cmd_GET_RETRACTION` (:47-51), `cmd_G10` (:53-61), `cmd_G11` (:63-71); the private `Printer& printer_`.

### `motion_report_impl.h`

- `kStatusRefreshTime` 0.250 (K/extras/motion_report.py:130) and `StatusVal get_status(double)` (:203-230: keys `live_position` (a Coord), `live_velocity`, `live_extruder_velocity`, `steppers`, `trapq`; the stored dict before connect and while `eventtime < next_status_time`). Private state `next_status_time_`, `last_status_`.

### `mod_testenv.h` (contract 3.7, Changes 29, 102, 111)

Header-only, no test names; one anonymous namespace, every name prefixed `Md`, `md_` or `kMd`:

- Config texts: `kMdMcu`, `kMdPrinter`, `kMdStepperX`, `kMdStepperY`, `kMdStepperZ`, `kMdProbe`, `kMdExtruder`, `kMdRetraction`, `kMdChain` (the mod chain: idle_timeout, input_shaper, force_move with `enable_force_move`, retraction, probe, printer, steppers, extruder).
- Text helpers: `md_pinless`, `md_replace_first`, `md_num`, `md_what_of`, `md_member_text`.
- Fakes: `MdWebHooks`, `MdMacro`, `MdHeater`, `MdHeaters`, `MdDummyModule` with `md_dummy_factory`, `MdErrorMcu` with `md_error_mcu_factory`; `MdToolHead` (a recording `ToolHead` double: log, dwells, last move time, position, busy info) with `md_toolhead`; `MdPin` (the `send_digital` recorder).
- `MdFixture` (a copy of plan 2's `MotionFixture` over `p4_testenv.h`), `MdReply` and `md_run` (the dispatch stand-in: parse, `reparse_extended`, call the registered handler; `.error`, `.out`), `md_command`, `md_stepper`, `md_stepper_radians`, `md_load<T>`, `md_evs` (E rows after a snapshot), `md_sent_index` (the first class-C record of an MCU's sink equal to an encoded command).

### The 71 `p4mod_` tests by file

- `test_mod_env.cpp` (1): `p4mod_env_fixture_and_fakes`.
- `test_mod_enable.cpp` (15): `p4mod_enable_motor_enable_order`, `p4mod_enable_motor_disable_rearm`, `p4mod_enable_shared_pin_count`, `p4mod_enable_no_pin_line`, `p4mod_enable_first_move_enables`, `p4mod_enable_motor_off_sequence`, `p4mod_enable_motor_off_event_args`, `p4mod_enable_request_restart_handler`, `p4mod_enable_get_status`, `p4mod_enable_cmd_m18_m84`, `p4mod_enable_cmd_set_stepper_enable`, `p4mod_enable_cmd_invalid_stepper_text`, `p4mod_enable_cmd_bad_enable_value`, `p4mod_enable_real_pin_messages`, `p4mod_enable_real_pin_shared_count`.
- `test_mod_idle.cpp` (15): `p4mod_idle_printing_event_value`, `p4mod_idle_sync_timer_wake`, `p4mod_idle_sync_ignored_while_printing`, `p4mod_idle_get_status`, `p4mod_idle_timeout_busy_lookahead`, `p4mod_idle_timeout_busy_negative_buffer`, `p4mod_idle_timeout_wait_ready`, `p4mod_idle_timeout_shutdown_never`, `p4mod_idle_cmd_set_timeout_text`, `p4mod_idle_cmd_set_timeout_nan_prints_nan`, `p4mod_idle_cmd_set_timeout_bound`, `p4mod_idle_ready_transition`, `p4mod_idle_timeout_mutex_busy`, `p4mod_idle_check_idle_timeout_ladder`, `p4mod_idle_cmd_set_timeout_ready_updates_timer`.
- `test_mod_force.cpp` (16): `p4mod_force_calc_move_time_cruise`, `p4mod_force_calc_move_time_accel`, `p4mod_force_calc_move_time_negative_and_zero`, `p4mod_force_calc_move_time_underflow_zero_division`, `p4mod_force_force_move_underflow_zero_division`, `p4mod_force_set_kinematic_position`, `p4mod_force_set_kinematic_position_defaults`, `p4mod_force_force_move_log_no_accel`, `p4mod_force_force_move_log_accel`, `p4mod_force_force_move_restores_stepper`, `p4mod_force_force_move_errors`, `p4mod_force_enabled_stepper_keeps_enable`, `p4mod_force_buzz_disabled_stepper`, `p4mod_force_buzz_enabled_stepper`, `p4mod_force_buzz_unknown_stepper`, `p4mod_force_buzz_radians_pair`.
- `test_mod_retract.cpp` (12): `p4mod_retract_get_status`, `p4mod_retract_set_retraction_values`, `p4mod_retract_set_retraction_bounds`, `p4mod_retract_get_retraction_text`, `p4mod_retract_g10_script_text`, `p4mod_retract_g10_g11_toggle`, `p4mod_retract_percent_d_truncates`, `p4mod_retract_percent_d_nan_raises`, `p4mod_retract_percent_d_inf_raises`, `p4mod_retract_percent_d_big_exact`, `p4mod_retract_nan_prints_nan`, `p4mod_retract_is_retracted_only_on_success`.
- `test_mod_shaper.cpp` (8): `p4mod_shaper_report_text`, `p4mod_shaper_report_nan_prints_nan`, `p4mod_shaper_update_reads_and_lowercases`, `p4mod_shaper_update_partial_on_error`, `p4mod_shaper_nonzero_freq_is_plan5_shell`, `p4mod_shaper_cmd_report_only`, `p4mod_shaper_cmd_with_params`, `p4mod_shaper_cmd_errors_are_command_errors`.
- `test_mod_report.cpp` (4): `p4mod_report_status_keys_and_lists`, `p4mod_report_status_before_connect`, `p4mod_report_live_position_from_history`, `p4mod_report_status_refresh_gate`.

## Measured numbers

Each test line ends `<n> passed, 0 failed, 0 skipped`.

- Tests per file at HEAD: env 1, enable 15, idle 15, force 16, retract 12, shaper 8, report 4 (71; by task MD.1 to MD.5: 1 + 5 + 4 + 4 + 4 = 18, MD.6 to MD.12: 5 + 4 + 6 + 6 + 8 + 9 + 7 = 45, the final-review fixes: 2 + 3 + 3 = 8). `command grep -h "KC_TEST(p4mod_" host/test/kc/p4/test_mod_*.cpp | wc -l` prints 71.
- Step 2 (`jogewindows`, musl), at HEAD (job `s2-p4-mod-rw-2`, Slurm 11055, the tree of the residual fix `4f777ae`): `./kc_p4_tests p4mod_` 71; `./kc_p4_tests --list | grep -c ^p4mod_` prints 71; the whole executables: `kc_p4_tests` 543, `kc_p3_tests` 337 (the plan 2 floor of `docs/dev/kc-as-built-p4-base.md`). On `ba10763` the same counts were 63, 63, 377 and 337 (jobs `s2-p4-mod-ut`, Slurm 10444; `s2-p4-mod-list`, 10446; `s2-p4-mod-all`, 10445).
- Step 3 (`-DKC_SANITIZE=ON`), at HEAD (job `s2-p4-mod-rw-2`, Slurm 11056): `asan-init kc_p4_tests 1`; `./kc_p4_tests p4mod_` 71; no `AddressSanitizer` or `runtime error:` line. On `ba10763`: 63 (job `s2-p4-mod-san`, Slurm 10447).
- Step 4, `KG G5 --branch` on the clean committed tree `ba10763` (HO-A, HO-M and HO-N in the history; gate A's `g5.sh` real for `inputs`, `build`, `unit`, `pi`, `ckpt`): `inputs` (54 s) `74 scenarios`, `refs.sha256 holds 74 scenario keys`, `manifest check, 0 unkeyed 0 missing 0 stale`, `74 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl`, `fuzz moves: 1000 seeds, generator deterministic`, `fuzz moves: 0 dropped seeds match the pin`, each `[ok]` (the X5 key is `stage2-core`'s since HO-N); `build` (3 min 24 s) `g5 build musl: kc_p4_tests [ok]`, `g5 build glibc: kc_run [ok]`; `unit` (2 min 9 s) `g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]`, `g5 unit p4mod: 63 passed, 0 failed, 0 skipped [ok]` (the 63 tests of `ba10763`; 71 at HEAD, not re-gated) and the partial note `g5 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mcu p4sta`; `pi` (42 s) `g5 pi: 41 private homes built [ok]`; `ckpt` (3 min 17 s) `g5 ckpt: m21 ran, end=eof_restart, t=126 rows [ok]`, `g5 ckpt: m21 tape and M classes equal [ok]`; `run` prints its partial note and `compare`, `fuzz`, `sanitizers` each `g5 <stage> partial (needs the gate track) [ok]` (under 1 s together: gate B, which fills these stages and would print `needs HO-B` on a branch, is not merged into `stage2-core` yet; either way they are partial here); `paths` (65 s) `paths kc_check_paths: ok (10 checks, 1 stubs) [ok]`, `paths clean tree [ok]`, `paths head ba10763b3fd8e47a5fbc01de53f59f47eeaef370 [ok]`, `paths numerics_lint [ok]`; `old` (6 min 8 s) ctest 100 %, skipped 0, total 9, `ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` 936, `gcode_rt_diff` 106, `cfg_tests` 34169, each with 0 failures, `old nm ph::kc none`, `old compile-commands: 339 kc commands`; the last line is `GATE G5: PASS (partial: g5 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mcu p4sta, run, compare, fuzz, sanitizers)`, 17 min 44 s in all. No `[FAIL` line.
- `NotPortedError` sites left in the six units (Step 1's grep prints exactly three): plan 4 `IdleTimeout.transition_idle_state` (`idle_timeout.cpp:67`, new, Changes 39), plan 4 `PrinterMotionReport._shutdown` (`motion_report.cpp:31`, the `klippy:shutdown` shell handler, renumbered from 3), plan 5 `InputShaperParams.get_shaper` (`input_shaper.cpp:63`, non-zero frequency, renumbered from 3).
- The 18 retired plan 2 sites by file (counted on `e9b1430` with Step 1's grep): `stepper_enable` 7 (`EnableTracking.motor_enable`, `EnableTracking.motor_disable`, the `gcode:request_restart` handler, `M18`, `M84`, `SET_STEPPER_ENABLE`, `PrinterStepperEnable.motor_off`), `force_move` 3 (`STEPPER_BUZZ`, `FORCE_MOVE`, `SET_KINEMATIC_POSITION`), `idle_timeout` 3 (`SET_IDLE_TIMEOUT`, the timer, the `toolhead:sync_print_time` handler), `firmware_retraction` 4 (`SET_RETRACTION`, `GET_RETRACTION`, `G10`, `G11`; plan 4 shells in plan 2), `input_shaper` 1 (`SET_INPUT_SHAPER`). Plan 2 tests: `test_motion_enable.cpp`, `test_motion_force.cpp`, `test_motion_report.cpp` pin no `: plan [345]` text; `test_motion_shaper.cpp` pins only the two `InputShaperParams.get_shaper: plan 5` asserts.
- RTTI: `stepper_enable.cpp` and `motion_report.cpp` hold only the two `dynamic_pointer_cast` lines plan 2 wrote (`McuDigitalOut` of the enable pin, `PrinterExtruder` of the connect handler); the track adds none. `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (10 checks, 1 stubs)`.

## Deviations from the contract

1. MD-D1: `IdleTimeout.transition_idle_state` is a new plan 4 shell (Changes 39): the idle template cannot be rendered before plan 4's template engine; no scenario reaches it because `estimated_print_time` is 0.0 in file mode (F2 0.13), so the Ready branch never times out.
2. MD-D2: `StepperEnablePin::send_digital` is a virtual test seam of a private header (Changes 41), so the A-set tests ran before `McuDigitalOut::set_digital` (HO-A); MD.8's two real-pin tests exercise the default forwarding.
3. MD-D3: `mod_testenv.h` is a file outside the list of contract 3.5 (as `mva_testenv.h`), and its copy of plan 2's `MotionFixture` as `MdFixture`, instead of an include of `motion_testenv.h`, is the duplication that contract Changes 29 mandates (Changes 111).
4. MD-D4: `InputShaperParams.get_shaper` is renumbered to plan 5 and `PrinterMotionReport._shutdown` to plan 4, as contract 7.1 says. The shutdown site is pinned by MD.13 Step 1's grep only: a `klippy:shutdown` handler's exception is swallowed at registration (`printer.cpp:118-121`, Changes 129), so no unit test observes it and `p4mod_report_shutdown_shell_plan4` was dropped.
5. MD-D5: the radians pair of `STEPPER_BUZZ` (K/extras/force_move.py:11-12, `math.radians` at import) is computed on first use through `pynum::py_radians` (a function-local static), not at load time; the values are the same bits (`p4mod_force_buzz_radians_pair`).
6. MD-D6 (informational, contract entry 154): `p4mod_retract_percent_d_truncates` pins `F1997` for a speed of 33.3 mm/s (Python's `%d` of `33.3*60`), not the plan's `F1998`.
7. MD-D7 (informational): `update_input_shaping(bool)` and `cmd_SET_INPUT_SHAPER` are public (Changes 41); `InputShaperParams::update` lower-cases ASCII only, as `bed_mesh.cpp` does (no scenario uses a non-ASCII type).

## Open items

- `p4mod_force_buzz_radians_pair` (the last test of MD.11) depends on `py_radians` of `num` (exchange X5, now in `stage2-core` through HO-N); any change of `py_radians` reaches it.
- Help strings of the mod commands are pinned by plan 2 tests only (the plan 3 tests pin bodies, not the registration texts).
- The idle default script (`idle_gcode`) is not observable before plan 4: the render is the `transition_idle_state` shell.
- End-to-end evidence is G5 on the merged tree (`m17`, `m28`, `m33`, `m34`, `m35`, `m38` exercise this track): a divergence found there is fixed on `s4-mod` before HO-B.

### Cluster jobs

`s2-p4-mod-ut` (Slurm 10444), `s2-p4-mod-all` (10445), `s2-p4-mod-list` (10446), `s2-p4-mod-san` (10447), and the jobs of `KG G5 --branch`: `s2-p4-mod-g5-inputs`, `s2-p4-mod-g5-build-ce017e1b` (10449, `jogewindows`), `s2-p4-mod-g5-runbuild-ce017e1b` (10450, `jogelab-vm`), `s2-p4-mod-g5-unit-ce017e1b` (10451, `jogewindows`), `s2-p4-mod-g5-pi`, `s2-p4-mod-g5-ckpt-ce017e1b` (10453, `jogelab-vm`), `s2-p4-mod-g5-ckptcmp`, `s2-p4-mod-old-ce017e1b` (10456, `jogewindows`); after the commit of this note, `KG G5 --branch --only 10` (paths only).

## Final-review fixes (2026-12-11)

The fix commits on `s4-mod` after `8913b12` (`kc: sync stage2-core into s4-mod`): the final-review wave, then the residual wave.

- `f4c16af` calc_move_time divides through py_div: the three divisions of K/extras/force_move.py:16-29 go through `pynum::py_div`, so a divisor that underflows to 0 (`1e-170, 5., 1e-170`) raises Python's ZeroDivisionError instead of returning inf (`p4mod_force_calc_move_time_underflow_zero_division`, `p4mod_force_force_move_underflow_zero_division`).
- `0c65874` every NaN prints "nan" in the mod texts: CPython's %-formatting prints a sign-bit NaN as `nan` where glibc prints `-nan`, so `SET_IDLE_TIMEOUT`, `GET_RETRACTION` with the G10 and G11 script texts, and the `SET_INPUT_SHAPER` report clear the sign bit of a NaN first (`p4mod_idle_cmd_set_timeout_nan_prints_nan`, `p4mod_retract_nan_prints_nan`, `p4mod_shaper_report_nan_prints_nan`).
- `4f777ae` (residual) G10/G11 `F%d` follows Python's `%d` of a float: `static_cast<int>(speed * 60)` was undefined for NaN, infinity and values beyond the int range (a NaN or infinite speed passes `minval=1` in `SET_RETRACTION` and the config); a non-finite product now throws `pynum::PyError` through `pynum::py_int` (ValueError, OverflowError, CPython's texts: a plain exception, so the dispatch loop's internal-error path runs as for Klipper's raise) and a finite one prints the exact integer of its truncation, 33.3 mm/s still `F1997` (`p4mod_retract_percent_d_nan_raises`, `p4mod_retract_percent_d_inf_raises`, `p4mod_retract_percent_d_big_exact`; expected texts checked against CPython 3.12.3 in the noble sandbox, job `s2-p4-mod-rw-oracle`; RED job `s2-p4-mod-rw-1`, Slurm 11050, `9 passed, 3 failed`; GREEN Slurm 11055 and 11056 above).
