# Stage 2 kc: as built, plan 3 hom track (P4)

Written by Task H.15 on branch `s4-hom` (tasks H.1 to H.14 reviewed and committed). Every number below was printed by a cluster job named beside it, or is copied from the task reports of H.1 to H.14 with text filters only. The laptop ran git, text filters and `kc_check_paths.sh`; every compile and test ran on the jogelab cluster. Contract means `docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 156 ("Changes N" is an entry of its last section). `K/` is the pinned Klipper tree (2817b348).

The branch holds, besides its own commits, the HO-0 hand-off `cbbc7aa` (the fork point), the HO-A hand-off `4e29a3c`, the HO-M hand-off `926797e` (its one expected conflict, the RTTI literal of `kc_check_paths.sh`, resolved to 9: Changes 53), the HO-B hand-off `9afbfe3` (with mcu's 64-bit M record fix of Changes 156) and the sync `585e875` (`kc: sync stage2-core into s4-hom`, which brings gate C's real `g6.sh` and, through `stage2-core`, the HO-N hand-off `c40a7f1`). H.1 is the A-set of this track (milestone A); H.2 to H.15 are its second part, merged before HO-C.

## Merge readiness (contract 2.1 last paragraph, 8.3, 8.4)

The verdicts below were taken on the clean committed tree `eaf464c2b87a28f81d9c81618cdee3c37b9d7e35` (the H.14 commit). This note is the only later commit, and it is docs only.

These are the H.15 run records, and they come before the final-review fixes (see "Final-review fixes (2026-12-11)" below). Their counts (`p4hom_` 69, `kc_p4_tests` 456 = 69 + 387) belong to that tree. The counts at HEAD are in "Tests" and "Measured numbers".

| Check | Command (shorthands of the track context) | Result |
|---|---|---|
| Old executables and the group | H.15 Step 1, `JW JT --name s2-p4-hom-final` (job 10603, `jogewindows`) | `kc_t0_tests` `6 passed, 0 failed, 0 skipped`; `kc_p2_tests` `67 passed, ...`; `kc_p3_tests` `337 passed, ...` (the T0.1 floors of `kc-as-built-p4-base.md`); `kc_p4_tests` `456 passed, 0 failed, 0 skipped`; `./kc_p4_tests p4hom_` `69 passed, 0 failed, 0 skipped`; listed `p4hom_` names `69`; listed names that are not this track's `387` (the two `p4t0_` names and the tests of the tracks that HO-A, HO-M and HO-B put in the branch), so 456 = 69 + 387; no compiler warning in the build |
| `kc_p1_tests` | `JV JT --name s2-p4-hom-final-p1 --target kc_p1_tests` (job 10604, `jogelab-vm`, which sees `/shared` for the two W1 replay tests) | `151 passed, 0 failed, 0 skipped`; `./kc_p1_tests --list \| grep -c ^pynum_` printed `34`. See "Counts against the brief" below: 151 = 131 (T0.1) + 1 (T0.3's PR9 test) + 19 (the whole `num` track, which HO-N put in `stage2-core` before the sync) |
| Sanitizers | H.15 Step 2, `JW JT --name s2-p4-hom-san` (job 10606, `-DKC_SANITIZE=ON`) | `asan-init kc_p4_tests 1`; `./kc_p4_tests p4hom_` last line `69 passed, 0 failed, 0 skipped`; 0 lines with `AddressSanitizer` or `runtime error:` in the job output (the only warnings of that build are `-Wunused-function` in `third_party/kjinja`, outside the kc paths) |
| Guard | `bash host/tools/kc_check_paths.sh` | `kc_check_paths: ok (10 checks, 1 stubs)`; the RTTI literal is 9 and the tree holds 9 such code lines (H.12 lowered 14 to 13; the HO-M merge brought `mvk`'s 10 and the conflict was resolved to 9, Changes 53) |
| Shell sites | H.15 Step 3, the brief's `command grep ... \| wc -l` over the eight hom sources | `6` (below) |
| Plan 2 regressions | `UP 6 motion_`, `UP 7 misc_` (one job, `s2-p4-hom-ut`, job 10607) | `82 passed, 0 failed, 0 skipped` and `46 passed, 0 failed, 0 skipped` (listed `82` and `46`) |
| Config-phase regression | `KG G4 --only 4,5,6,11` | `g4 pi: 74 private homes built [ok]`, 74 `g4 run <id>: ... [ok]` lines (`m01`: `objects=45 settings=98 events=202 k=1 startable=true`; `h07`: `objects=46 settings=111 events=215 k=1 startable=true`; `c00`: `objects=278 settings=904 events=1100 k=1 startable=true`), `g4 compare: 74 of 74 scenarios equal [ok]`, the old floors exact (`old compile-commands: 354 kc commands`), no `[FAIL`; last line `gate: stages 4,5,6,11 done (partial run, no verdict)`. The track edited constructors only through private members, so the config phase is byte-identical |
| Branch gate | `KG G6 --branch` | `GATE G6: PASS (partial: g6 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta)` (the only partial part is the other tracks' unit groups, 8.4); `g6 inputs: 74 scenarios [ok]`; `g6 unit p4hom: 69 passed, 0 failed, 0 skipped [ok]` and `g6 unit p4t0: 2 passed, ...`; `g6 pi: 10 private homes built [ok]`; ten `g6 run` lines `h01`-`h10` `[ok]`; the canary line `[ok]`; ten `kc_cmp: PASS channels=m,t,s` verdicts with the `s-objects` lists of 8.3 (`,probe` for `h07`-`h10`) and a T class line for every T class of each reference; `g6 compare: 10 of 10 scenarios equal [ok]`; `g6 compare k: 10 of 10 scenarios equal on K [info]`; `g6 san unit: 456 passed, ...`, `g6 san run h01 [ok]`, `g6 san run h07 [ok]`; `paths` (head `eaf464c`) and `old` `[ok]`; no `[FAIL`. The first verdict of the merged tree (G6, milestone C) is the controller's 

### Counts against the brief

- `kc_p1_tests`: the brief's form `<132 + p>` with p the `^pynum_` count assumed that plan 1 held no `pynum_` name and that only NU.1 and NU.2 (exchange X5) reached this branch. Neither holds: plan 1 already lists 17 `pynum_` names (the `py_*` arithmetic tests of `test_pynum.cpp` and its neighbours), and the sync `585e875` carried the whole `num` track (HO-N `c40a7f1` is in the history). The names added since `e9b1430` are, by `git grep` of `KC_TEST(` in `host/test/kc/p1` at `e9b1430` and at HEAD (131 and 151): `chelper_trapq_matches_raw_alloc` (T0.3), 17 `pynum_angle_*`, `pynum_isclose_*` and `pynum_trig_*` names (NU.1-NU.12) and 2 `numstream_*` names (NU.3, NU.4). 131 + 1 + 17 + 2 = 151, every listed name passes, and 151 is the count the controller measured independently at the mcu fix (Changes 156).
- `kc_p4_tests`: 456 = 69 + 387 as the brief's form `<69 + t>` says. This is on `eaf464c`, before the final-review fixes. At HEAD the merged plan 3 tree lists 539 = 73 + 466.

### Gate output

`KG G6 --branch` on `eaf464c` (the H.15 run, before the final-review fixes), every line except the per-class `kc_cmp` lines of classes C, S, D and the channels t, s, e (all `[ok]`; 0 lines hold `[FAIL`):

```
g6 inputs: 74 scenarios [ok]
g6 inputs: refs.sha256 holds 74 scenario keys [ok]
g6 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g6 inputs: 74 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]
g6 build musl: kc_p4_tests [ok]
g6 build glibc: kc_run [ok]
g6 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]
g6 unit p4hom: 69 passed, 0 failed, 0 skipped [ok]
partial note: g6 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta (cross-track stage not run on a branch) [ok]
g6 pi: 10 private homes built [ok]
g6 run: inputs /shared/home/hpc/ratos-esp/kc/inputs [ok]
g6 run h01: end=eof_restart lines=7 s=7 t=8499 [ok]
g6 run h02: end=eof_restart lines=8 s=8 t=16668 [ok]
g6 run h03: end=eof_restart lines=7 s=7 t=8514 [ok]
g6 run h04: end=eof_restart lines=3 s=3 t=2991 [ok]
g6 run h05: end=eof_restart lines=5 s=5 t=8385 [ok]
g6 run h06: end=error_exit lines=3 s=3 t=1655 [ok]
g6 run h07: end=eof_restart lines=20 s=20 t=9193 [ok]
g6 run h08: end=eof_restart lines=35 s=35 t=11163 [ok]
g6 run h09: end=eof_restart lines=10 s=10 t=7155 [ok]
g6 run h10: end=error_exit lines=6 s=6 t=3074 [ok]
g6 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]
kc_cmp m T2  10/10 [ok]
kc_cmp m T5  10/10 [ok]
kc_cmp m T8  10/10 [ok]
kc_cmp: PASS channels=m,t,s classes=C,S,T2,T5,T8,D10,D11,D12 s-objects=toolhead,gcode_move,extruder,query_endstops
g6 compare h01 [ok]
kc_cmp m T2  30/30 [ok]
kc_cmp m T5  10/10 [ok]
kc_cmp m T8  20/20 [ok]
kc_cmp: PASS channels=m,t,s classes=C,S,T2,T5,T8,D10,D11,D12 s-objects=toolhead,gcode_move,extruder,query_endstops
g6 compare h02 [ok]
kc_cmp m T2  10/10 [ok]
kc_cmp m T5  10/10 [ok]
kc_cmp m T8  10/10 [ok]
kc_cmp: PASS channels=m,t,s classes=C,S,T2,T5,T8,D10,D11,D12 s-objects=toolhead,gcode_move,extruder,query_endstops
g6 compare h03 [ok]
kc_cmp m T2  5/5 [ok]
kc_cmp m T5  10/10 [ok]
kc_cmp: PASS channels=m,t,s classes=C,S,T2,T5,D10,D11 s-objects=toolhead,gcode_move,extruder,query_endstops
g6 compare h04 [ok]
kc_cmp m T2  10/10 [ok]
kc_cmp m T5  5/5 [ok]
kc_cmp m T8  10/10 [ok]
kc_cmp: PASS channels=m,t,s classes=C,S,T2,T5,T8,D10,D11,D12 s-objects=toolhead,gcode_move,extruder,query_endstops
g6 compare h05 [ok]
kc_cmp m T2  10/10 [ok]
kc_cmp: PASS channels=m,t,s classes=C,S,T2,D10 s-objects=toolhead,gcode_move,extruder,query_endstops
g6 compare h06 [ok]
kc_cmp m T1  30/30 [ok]
kc_cmp m T4  10/10 [ok]
kc_cmp m T7  10/10 [ok]
kc_cmp: PASS channels=m,t,s classes=C,S,T1,T4,T7,D10,D11,D12 s-objects=toolhead,gcode_move,extruder,query_endstops,probe
g6 compare h07 [ok]
kc_cmp m T1  75/75 [ok]
kc_cmp m T4  10/10 [ok]
kc_cmp m T7  10/10 [ok]
kc_cmp: PASS channels=m,t,s classes=C,S,T1,T4,T7,D10,D11,D12 s-objects=toolhead,gcode_move,extruder,query_endstops,probe
g6 compare h08 [ok]
kc_cmp m T1  15/15 [ok]
kc_cmp: PASS channels=m,t,s classes=C,S,T1,D12 s-objects=toolhead,gcode_move,extruder,query_endstops,probe
g6 compare h09 [ok]
kc_cmp m T4  10/10 [ok]
kc_cmp m T7  10/10 [ok]
kc_cmp: PASS channels=m,t,s classes=C,S,T4,T7,D10,D11 s-objects=toolhead,gcode_move,extruder,query_endstops,probe
g6 compare h10 [ok]
g6 compare: 10 of 10 scenarios equal [ok]
g6 compare k: 10 of 10 scenarios equal on K [info]
g6 san unit: 456 passed, 0 failed, 0 skipped [ok]
g6 san run h01 [ok]
g6 san run h07 [ok]
paths kc_check_paths: ok (10 checks, 1 stubs) [ok]
paths clean tree [ok]
paths head eaf464c2b87a28f81d9c81618cdee3c37b9d7e35 [ok]
paths numerics_lint [ok]
old ctest 100% tests passed [ok]
old ctest skipped 0 [ok]
old ctest total 9 [ok]
old ph_tests passed 35839 >= 35839, failed 0 [ok]
old gcode_rt_tests passed 8750 >= 8750, failed 0 [ok]
old ratos_diff match 936 >= 936, mismatch 0 [ok]
old gcode_rt_diff match 106 >= 106, mismatch 0 [ok]
old cfg_tests passed 34169 >= 34169, failed 0 [ok]
old nm ph::kc none [ok]
old compile-commands: 354 kc commands [ok]
GATE G6: PASS (partial: g6 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta)
```

## Tests

73 `p4hom_` tests in 14 files at HEAD. That is the 69 of H.1 to H.14 (the cumulative counts of the track context: H.1 3, H.2 4, H.3 3, H.4 3, H.5 5, H.6 6, H.7 3, H.8 5, H.9 3, H.10 5, H.11 8, H.12 6, H.13 9, H.14 6) plus the 4 of the final-review fix `938fcc5`: 1 in `test_hom_run_probe.cpp`, 1 in `test_hom_cmd_probe.cpp` and 2 in `test_hom_cmd_accuracy.cpp`.

- `test_hom_status.cpp` 3 (H.1): `query_endstops_status_empty_dict`, `manual_probe_status_keys_and_kinds`, `status_bodies_are_not_shells`.
- `test_hom_probe_status.cpp` 4 (H.2): `probe_get_status_keys_and_values`, `probe_get_status_is_the_registry_provider`, `calc_probe_z_average_mean`, `calc_probe_z_average_median`.
- `test_hom_query_endstops.cpp` 3 (H.3): `query_endstops_cmd_open_text_and_ints`, `query_endstops_cmd_triggered_text`, `query_endstops_m119_is_the_same_entry`.
- `test_hom_probe_model.cpp` 3 (H.4): `probe_model_closed_forms`, `probe_model_noise_range_and_determinism`, `probe_model_vectors`.
- `test_hom_probe_session.cpp` 5 (H.5): `probe_params_defaults_and_overrides`, `probe_params_error_texts`, `probe_session_state_machine`, `probe_session_command_error_event_ends_session`, `probe_printer_probe_delegates`.
- `test_hom_run_probe.cpp` 7 (H.6; `938fcc5`): `run_probe_session_and_homed_checks`, `probe_single_sample_row_event_result`, `probe_report_sign_bit_nan_prints_nan` (`938fcc5`), `probe_samples_median_and_retract_moves`, `probe_samples_exceed_tolerance_and_retry`, `probe_timeout_hint_appended`, `run_probe_seam_replaces_run_probe`.
- `test_hom_cmd_probe.cpp` 4 (H.7; `938fcc5`): `cmd_probe_result_row_and_last_z`, `cmd_probe_sign_bit_nan_prints_nan` (`938fcc5`), `cmd_probe_error_leaves_session_for_the_event`, `cmd_query_probe_text_state_and_print_time`.
- `test_hom_cmd_accuracy.cpp` 7 (H.8; `938fcc5`): `cmd_probe_accuracy_header_results_and_retracts`, `cmd_probe_accuracy_statistics`, `cmd_probe_accuracy_sign_bit_nan_prints_nan` (`938fcc5`), `cmd_probe_accuracy_samples_error`, `cmd_z_offset_apply_probe` (the HO-A test; closed after the HO-A sync), `cmd_z_offset_apply_probe_sign_bit_nan_prints_nan` (`938fcc5`), `cmd_probe_calibrate_stays_a_plan_4_shell`.
- `test_hom_manual_probe.cpp` 3 (H.9): `verify_no_manual_probe_rows`, `verify_no_manual_probe_already_active`, `manual_probe_commands_are_plan_4_shells`.
- `test_hom_probe_points.cpp` 5 (H.10): `probe_points_move_sequence_with_offsets`, `probe_points_no_offsets`, `probe_points_callback_gets_offsets_and_results`, `probe_points_retry_restarts_at_point_zero`, `probe_points_errors`.
- `test_hom_homing.cpp` 8 (H.11): `home_axis_positions`, `plan_retract_values`, `calc_endstop_rate`, `multi_complete`, `homing_move_needs_a_toolhead`, `homing_move_endstop_list_and_no_movement`, `g28_guard_motor_off_and_rethrow`, `g28_guard_shutdown_text`.
- `test_hom_probe_wrapper.cpp` 6 (H.12): `wrapper_is_endstop_object`, `wrapper_stow_each_sample_prepare_finish`, `wrapper_multi_probe_states`, `wrapper_toolhead_moved_errors`, `probe_helper_move_events_only_for_the_probe_endstop`, `probe_helper_home_rails_and_error_reset` (the HO-A test; closed after the HO-A sync).
- `test_hom_g28.cpp` 9 (H.13): `g28_all_axes_six_moves`, `g28_axis_selection_and_homed_axes_progress`, `g28_axis_order_is_always_xyz` (Review Focus 5), `g28_max_endstop_and_zero_retract`, `g28_then_move_of_an_unhomed_axis`, `query_endstops_and_m119_after_homing`, `homing_move_error_texts_and_first_error_wins`, `home_rails_still_triggered_after_retract`, `home_rails_events_carry_homing_and_rails`.
- `test_hom_probe_it.cpp` 6 (H.14): `probe_z_homing_counted_lines`, `probe_result_bits_status_and_k_rows`, `probe_accuracy_and_query_probe_rows`, `probe_error_chain_continues_to_the_end`, `probing_move_prior_to_movement`, `probing_move_shutdown_text`.

Every name above is written without its `p4hom_` prefix; each holds the token once, at position 0. Every helper sits in an anonymous namespace (`hom_testenv.h`). Under ASan and UBSan all 69 of H.1 to H.14 passed (job 10606, before the final-review fixes). No sanitizer run is recorded for the 4 tests of `938fcc5`.

## Frozen interfaces as built

All in `host/src/kc/motion/` (private to the motion directory; tests reach them through these headers), except `ProbeModel` (`host/include/ph/kc/probe_model.h`, `host/src/kc/run/probe_model.cpp`, PC only).

Bodies by task, with their Python lines (`K/extras/` unless named):

- H.1: `QueryEndstops::get_status` (`query_endstops.py:22-23`, `{'last_query': {name: value}}`, an empty dict before the first query) and `ManualProbe::get_status` (`manual_probe.py:60-61`, the status dict `reset_status` (`:53-59`) leaves).
- H.2: `PrinterProbe::get_status` and `ProbeCommandHelper::get_status` (`probe.py:65-68, 574-575`: `name`, `last_query`, `last_z_result`; exact by G6, D31), `PrinterProbe::get_offsets` (`:371-372, 572-573`), the free `calc_probe_z_average` (`:17-30`, mean or median by z).
- H.3: `QueryEndstops::cmd_QUERY_ENDSTOPS` behind `QUERY_ENDSTOPS` and `M119` (`query_endstops.py:34-42`; retires both shells).
- H.4: `make_probe_model` and the families FLAT, PLANE, BOWL, NOISE (contract 4.14, 5.4; D5, D27).
- H.5: `ProbeSessionHelper::get_probe_params` (`probe.py:290-309`), `start_probe_session`, `end_probe_session`, `_probe_state_error`, `pull_probed_results` (`:274-289, 360-363`), the session's `gcode:command_error` handler (`:268-273`), `ProbeEndstopWrapper::multi_probe_begin`/`multi_probe_end` (`:538-546`), the homing helper's `gcode:command_error` handler (`:217-222`).
- H.6: `ProbeSessionHelper::_probe` (`probe.py:310-330`, the timeout hint of `:318-322`) and `run_probe` (`:331-359`) with the S1 seam (`StartArgs::probe_model`: `[x, y, model z]` at the toolhead position, nothing else), the probing hook, the shared `command_error_text` (D9).
- H.7: `cmd_QUERY_PROBE` (`probe.py:70-77`), `cmd_PROBE` (`:79-82`), `run_single_probe` (`:488-493`).
- H.8: `cmd_PROBE_ACCURACY` (`probe.py:113-157`), `cmd_Z_OFFSET_APPLY_PROBE` (`:159-173`, through wrt's `ConfigFileObject::set`).
- H.9: `verify_no_manual_probe` (`manual_probe.py:117-124`); the four `manual_probe` commands renumbered to plan 4.
- H.10: `ProbePointsHelper::set_finalize_callback` (`probe.py:384`), `start_probe` (`:433-468`), `_move`, `_raise_tool`, `_invoke_callback`, `_move_next` (`:411-432`); `_manual_probe_start` (`:469-480`) a plan 4 shell.
- H.11: `home_axis_positions` (`cartesian.py:81-90`), `plan_retract` (`homing.py:204-212`), `calc_endstop_rate` (`:55-66`), `multi_complete` (`:13-23`), `StepperPosition` (`:26-42`), the `HomingMove` frame (`:45-54, 153-159`), the `Homing` state (`:162-172`), `PrinterHoming::run_guarded` (`:280-287`).
- H.12: the wrapper's runtime (`probe.py:516-557`: the forwarding endstop calls through `as_endstop()`, `_raise_probe`, `_lower_probe`, `probe_prepare`, `probe_finish`, `probing_move`) and the four homing handlers of `HomingViaProbeHelper` (`:201-216`); `PrinterHoming::probing_move` declared.
- H.13: `HomingMove::calc_toolhead_pos` (`homing.py:67-74`) and `homing_move` (`:75-152`), `Homing::fill_coord` (`:177-183`), `get_trigger_position` and `set_stepper_adjustment` (`:173-176`), `home_rails` (`:186-236`), `PrinterHoming::cmd_G28` (`:269-287`), `CartKinematics::home` and `home_axis` (`cartesian.py:79-98`).
- H.14: `PrinterHoming::probing_move` (`homing.py:255-268`).

Public additions to `probe_impl.h` (beyond the plan 2 declarations):

```cpp
struct ProbeParams { double probe_speed, lift_speed; int samples; double sample_retract_dist, samples_tolerance; int samples_tolerance_retries; std::string samples_result; };   // probe.py:290-309
std::vector<double> calc_probe_z_average(const std::vector<std::vector<double>>& positions, const std::string& method = "average");                          // probe.py:17-30
// ProbeCommandHelper
void bind(PrinterProbe& probe);                                     // the probe is bound after construction (PrinterProbe's constructor)
ph::gc::Step cmd_QUERY_PROBE(ph::gc::GCodeCommand&); ph::gc::Step cmd_PROBE(ph::gc::GCodeCommand&);
ph::gc::Step cmd_PROBE_ACCURACY(ph::gc::GCodeCommand&); ph::gc::Step cmd_Z_OFFSET_APPLY_PROBE(ph::gc::GCodeCommand&);
std::function<int(double)> query_endstop;                           // probe.py:41; the wrapper's query_endstop, nullptr is the test seam of probe.py:71-72
// ProbeSessionHelper
ProbeParams get_probe_params(const ph::gc::GCodeCommand* gcmd = nullptr) const;
ProbeSessionHelper& start_probe_session(const ph::gc::GCodeCommand&); void end_probe_session();
std::vector<std::vector<double>> pull_probed_results(); void run_probe(const ph::gc::GCodeCommand&);
void push_result_for_test(std::vector<double> epos);                // test seam (Changes 48, 133)
using ProbingFn = std::function<std::vector<double>(const std::vector<double>& pos, double speed)>;
void set_probing_hook(ProbingFn fn);                                // test seam: _probe calls it instead of the wrapper's probing_move
// ProbeEndstopWrapper
enum class Multi { Off, First, On }; void multi_probe_begin(); void multi_probe_end();
std::vector<double> probing_move(const std::vector<double>& pos, double speed);   // probe.py:547-549
void probe_prepare(HomingMove*); void probe_finish(HomingMove*);
// PrinterProbe
ProbeCommandHelper& cmd_helper(); ProbeSessionHelper& session();
ProbeParams get_probe_params(const ph::gc::GCodeCommand* gcmd = nullptr) const; ProbeSessionHelper& start_probe_session(const ph::gc::GCodeCommand&);
std::vector<double> run_single_probe(PrinterProbe& probe, const ph::gc::GCodeCommand& gcmd);   // probe.py:488-493
```

Public additions to `homing_impl.h`:

```cpp
std::optional<std::string> command_error_text(const std::exception_ptr& e);   // D9: the text of either CommandError type, nullopt otherwise (Changes 133)
struct HomeAxisPositions { std::vector<std::optional<double>> forcepos, homepos; };
HomeAxisPositions home_axis_positions(int axis, const HomingInfo& hi, double position_min, double position_max);
struct RetractPlan { std::vector<double> retractpos, startpos; };
RetractPlan plan_retract(const std::vector<double>& startpos, const std::vector<double>& homepos, double retract_dist);
double calc_endstop_rate(const std::vector<double>& startpos, const std::vector<double>& movepos, double speed, const std::vector<double>& steps);
std::shared_ptr<Completion> multi_complete(Printer& printer, const std::vector<std::shared_ptr<Completion>>& completions);
class StepperPosition;   // stepper_name, endstop_name, start_pos, halt_pos, trig_pos, note_home_end, verify_no_probe_skew
class HomingMove;        // HomingMove(printer, endstops, toolhead = nullptr), get_mcu_endstops, stepper_positions, calc_toolhead_pos, homing_move, check_no_movement
class Homing;            // set_axes, get_axes, get_trigger_position, set_stepper_adjustment, home_rails, set_endstops_hook (test seam)
// PrinterHoming
void cmd_G28(ph::gc::GCodeCommand&); void run_guarded(const std::function<void()>& fn);
std::vector<double> probing_move(EndstopObject& mcu_probe, const std::vector<double>& pos, double speed);
```

`probe_points_impl.h`: `FinalizeFn` (`std::function<bool(offsets, positions)>`, true is Python's "retry"), `set_finalize_callback(FinalizeFn)` and `start_probe(const ph::gc::GCodeCommand&)` (const, Changes 75); both handed to `msh` at HO-C with `ProbeModel`.

`host/test/kc/p4/hom_testenv.h` (H.1, grown by H.3, H.6, H.8, H.10, H.11, H.12, H.13): the `kHm*` configs (`kHmBare`, `kHmProbe`, `kHmStepperZProbe`, `hm_probe_cfg`, `hm_hmax_cfg`), `HmFixture` (plan 2's `MotionFixture` with the `StartArgs` fields `probe_model` and `debuginput`), the doubles `HmFakeWebHooks`, `HmFakeMacro`, `HmTemplate`, `HmMacro`, `HmFakeHeater(s)`, `HmToolHead`, `HmStepperEnable`, `HmGCodeMove`, `HmEndstop` (with `on_home_wait`), the rigs `HmRig`, `HmProbeRig`, `HmPointsRig`, `HmHomeRig`, and the helpers `hm_rows`, `hm_cmd`, `hm_run`, `hm_err_of`, `hm_k`, `hm_hex`, `hm_start_probe`, `hm_count`, `hm_any_row`, `hm_s_for_all`, `hm_s_for_cmd`, `hm_k_has`, `hm_ok`. Header only, everything in an anonymous namespace, every free function and constant inline. `HmToolHead` never serves a channel-s run (the P4Run programs of H.13 and H.14 use the real toolhead), so Changes 152's two overrides were not needed.

## Measured numbers

Steps 1 to 5 are the H.15 runs on `eaf464c`, and they come before the final-review fixes. The last bullet gives the counts at HEAD.

- Step 1: `kc_t0_tests` 6, `kc_p2_tests` 67, `kc_p3_tests` 337, `kc_p4_tests` 456 (69 + 387), `p4hom_` 69 of 69 listed; `kc_p1_tests` 151 on `jogelab-vm`.
- Step 2: `asan-init kc_p4_tests 1`, `p4hom_` 69 passed under ASan and UBSan.
- Step 3: shell sites 6; `kc_check_paths: ok (10 checks, 1 stubs)`; plan 2 `motion_` 82, `misc_` 46.
- Step 4: `KG G4 --only 4,5,6,11`: 74 of 74 scenarios equal on the config phase, the old floors exact (`ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` 936, `gcode_rt_diff` 106, `cfg_tests` 34169, `Total Tests: 9`), 354 kc compile commands.
- Step 5, T-line counts per scenario (the `kc_cmp m T<n> <c>/<c> [ok]` lines of `KG G6 --branch`): `h01` T2 10, T5 10, T8 10; `h02` T2 30, T5 10, T8 20; `h03` T2 10, T5 10, T8 10; `h04` T2 5, T5 10; `h05` T2 10, T5 5, T8 10; `h06` T2 10; `h07` T1 30, T4 10, T7 10; `h08` T1 75, T4 10, T7 10; `h09` T1 15; `h10` T4 10, T7 10 (each `<c>/<c>`, core equal to reference). Run lines (`end`, `lines`, `s`, `t` rows): `h01` eof_restart 7/7/8499, `h02` eof_restart 8/8/16668, `h03` eof_restart 7/7/8514, `h04` eof_restart 3/3/2991, `h05` eof_restart 5/5/8385, `h06` error_exit 3/3/1655, `h07` eof_restart 20/20/9193, `h08` eof_restart 35/35/11163, `h09` eof_restart 10/10/7155, `h10` error_exit 6/6/3074.
- At HEAD (the code of `938fcc5`, after the final-review fixes): `./kc_p4_tests --list` prints 539 names, 73 of them `p4hom_`, so 539 = 73 + 466 (job 11062, `s2-p4-hom-rw-1`, `jogewindows`). The fixer's job 10985 and the re-review's job 11039 printed `73 passed, 0 failed, 0 skipped` for `./kc_p4_tests p4hom_` and `539 passed, 0 failed, 0 skipped` for the whole `./kc_p4_tests`.

## Retired, renumbered and added shells

Counted with the brief's filter (`motion_shell_handler`, `motion_shell_event`, `NotPortedError(`) over `homing.cpp`, `homing_move.cpp`, `kinematics_home.cpp`, `query_endstops.cpp`, `probe.cpp`, `probe_session.cpp`, `probe_points.cpp`, `manual_probe.cpp`: 27 lines at HO-0 (`cbbc7aa`), 6 now.

- Retired, 13 plan 3 shell sites of contract 7.1 (line numbers of `cbbc7aa`): `homing.cpp:13` (G28, H.13); `query_endstops.cpp:25, 27` (`QUERY_ENDSTOPS`, `M119`, H.3); in `probe.cpp` the four commands `QUERY_PROBE` `:73` and `PROBE` `:75` (H.7), `PROBE_ACCURACY` `:78` and `Z_OFFSET_APPLY_PROBE` `:81` (H.8), the five `HomingViaProbeHelper` events `:102, 104, 106, 108` (H.12) and `:110` (`gcode:command_error`, H.5), and the session's `gcode:command_error` `:135` (H.5).
- Renumbered to plan 4, 5: `PROBE_CALIBRATE` (`probe.cpp:76` then, `:191` now; it needs the interactive `ManualProbeHelper`) and the four `manual_probe` commands `MANUAL_PROBE`, `Z_ENDSTOP_CALIBRATE`, `Z_OFFSET_APPLY_ENDSTOP`, `Z_OFFSET_APPLY_DELTA_ENDSTOPS` (`manual_probe.cpp:34, 43, 45, 51` then, `:35, 44, 46, 52` now; H.9).
- Added, 1: `ProbePointsHelper::_manual_probe_start` (`probe_points.cpp:93`, `NotPortedError("ProbePointsHelper._manual_probe_start", 4)`, H.10).
- The 9 T0.7 stubs of plan 3 that this track owned in these files (`ProbeEndstopWrapper.home_start`, `.home_wait`, `.query_endstop`, `Homing.get_axes`, `CartKinematics._home_axis`, `CartKinematics.home`, `ProbePointsHelper.set_finalize_callback`, `.start_probe`, `manual_probe.verify_no_manual_probe`) and the interim `NotPortedError` bodies of H.5 (`_raise_probe`), H.6 (`ProbeEndstopWrapper.probing_move`), H.11 (`HomingMove.homing_move`, `Homing.home_rails`) and H.12 (`PrinterHoming.probing_move`) are all replaced by H.12, H.13 and H.14: 27 - 13 - 9 + 1 = 6.
- Plan 2 test lines edited (contract 3.8, each in the commit of its code), three in `host/test/kc/p3/test_motion_probe.cpp`: the `gcode:command_error` pin deleted (H.5), the `homing:home_rails_begin` pin deleted and the comment above it rewritten (H.12). `kc_p3_tests` stays 337, its `motion_` group 82.
- The cast removed: H.12 replaced the `dynamic_cast<McuEndstop*>` of `ProbeEndstopWrapper`'s constructor with `as_endstop()` and lowered the ratchet literal of `kc_check_paths.sh` from 14 to 13; the HO-M merge set it to 9 (Changes 53).

## Deviations

- `PrinterHoming::manual_home` (`homing.py:244-254`) is not ported: no C++ caller (its only caller, `manual_stepper`, is not a plan 3 unit).
- `Homing::set_homed_position` (`homing.py:184-185`) is not ported: its callers are plan 4 units (`ratos_homing`, the TMC endstop phase). The brief also names `get_trigger_position` and `set_stepper_adjustment` (`:173-176`) as not ported, but H.13 ported both (one line each) so that `home_rails` follows `:186-236` in full, its offsets branch (`:226-236`) included; no plan 3 unit calls them and no test reaches that branch (H.13 report, concern 1; review r0 minor).
- The `query_endstop is None` branch of `cmd_QUERY_PROBE` (`probe.py:71-72`) is ported and reached only through the test seam `query_endstop = nullptr`, since every plan 3 probe passes one.
- Plan 2's `motion_testenv.h` is not edited: its `FakeMacro` reaches T0.7's working `load_template_handle` default (X-05).
- The two-endstop branch of `multi_complete` is ported and only its identity and pending state are tested; no reference reaches it.
- The probing move of `ProbeSessionHelper` goes through a hook (`set_probing_hook`) that unit tests use; `Homing::set_endstops_hook`, `HmRig`'s `debuginput` argument and `HmEndstop::on_home_wait` are test seams for the error branches that no program reaches.
- Contract 4.17's `start_probe` takes a const reference (Changes 75).
- The S1 seam branch of `run_probe` comes before the session check, because `surface.py` replaces the whole method.
- `probe.cpp`'s `make_gcode_cmd` and `make_dummy_gcode_cmd` were replaced by `GCodeDispatch::create_gcode_command("", "", params)` (H.13); the response path is the same.
- H.14's RED count was 65 passed, 4 failed, not the brief's 63/6: `p4hom_probe_z_homing_counted_lines` and `p4hom_probe_error_chain_continues_to_the_end` never reach `probing_move` (H.14 review r0, minor 1).

## UNVERIFIED, carried forward

- `deactivate_on_each_sample: False` and an inverted endstop pin have no reference (F3 11).
- `-0.000000` in a `%.6f` (whether a negative zero prints with its sign in the `%.6f` texts of `PROBE`, `PROBE_ACCURACY` and the session's `probe at ... is z=` row: C `snprintf` and Python's `%` are expected to agree, but no reference reaches a value that rounds to a signed zero) is not pinned by a reference.
- The over_steps branch of `homing_move`: its only exercise is the scripted unit test `p4hom_home_rails_still_triggered_after_retract`.

## Cluster jobs of H.15

`s2-p4-hom-final` (job 10603, `jogewindows` 8/9000), `s2-p4-hom-final-p1` (job 10604, `jogelab-vm` 4/3000), `s2-p4-hom-san` (job 10606, `jogewindows` 8/9000), `s2-p4-hom-ut` (job 10607, `jogewindows`, `UP` motion_ and misc_), and the gate jobs of `KG G4 --only 4,5,6,11`, `KG G6 --branch`, `KG G6 --branch --only 8` and `KG G5 --branch --only 10,11` (prefix `s2-p4-hom-`).

## Final-review fixes (2026-12-11)

These are the commits on `s4-hom` after the sync `13769cd` (`kc: sync stage2-core into s4-hom`, which brings in the merged plan 3), from `git log --oneline 13769cd..HEAD`:

- `938fcc5` `kc: plan 3 final review fix (hom): probe texts print every NaN as nan`. Five probe texts now pass each real through `py_fmt_real` (`probe.cpp`, `probe_session.cpp`): `PROBE`, the `PROBE_ACCURACY` header and results, `Z_OFFSET_APPLY_PROBE` (also the configfile pending value on S) and the session's `probe at ... is z=`. The reason: CPython's `%` prints `nan` for a NaN with the sign bit set, glibc prints `-nan`, and a typed `-nan` passes every `above`/`minval` check. The commit adds 4 tests (`p4hom_` 69 to 73).
- The residual commit that follows it, `kc: plan 3 final review residual (hom): ...`, is docs only. It corrects the test counts of this note to HEAD (`p4hom_` 73, `kc_p4_tests` 539), marks the H.15 run records as earlier than the fixes, and adds this section. The note still pinned 69 and 456 (re-review r1, minor).
