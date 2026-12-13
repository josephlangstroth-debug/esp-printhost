# Stage 2 kc: as built, plan 3 index (P4 to P6)

This is the index of plan 3, the run phase of `ph_kc` (spec phases P4, P5 and P6, gates G5, G6 and G7, plus the post-ready driver that the plan 3 contract's D1 moved here from plan 4): which note to read for what, the interfaces that plan 4 is written against, the gate results, and what is still open. Plan 3 starts at `e9b1430` (`kc: plan 2 as-built index and roadmap status`, 2026-12-07) and its merged head is `ddd0940` (`kc: merge mve (leak-test fix)`, 2026-12-12), the tree of M.2 Step 3. It was drafted from the fourteen track notes, the contract (`docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md`; entries 1 to 158 of its last section win over the older text, entries 150 to 158 being the controller's late rulings, 157 the gate-judge fixes and 158 the final whole-branch review), the controller's ledger (`.superpowers/sdd/2026-12-08-stage2-plan3-overview/progress.md`, gitignored) and the final review's findings. Every number below comes from one of those sources, from a gate transcript of the controller, or from a text filter or read-only `git` command on `ddd0940`; each filter is named where it is used. No build, test or job was run for this note. The gate results of M.2 Step 3 (`kc_gate.sh all --track m`, started 2026-12-13 00:11:50 on `ddd0940`, then G7 and GCH alone on the same head) are in `## Gate results`.

Size, for contract D30's estimate (9,000 to 17,000 lines): `git diff --shortstat e9b1430..ddd0940` prints 9469 insertions and 715 deletions over `host/src/kc` and `host/include/ph/kc` (128 files), 8975 insertions in `host/test/kc/p4` (100 files), 9712 in `host/third_party` (the vendored glibc `tan` and `acos`) and 7680 in `host/tools`; 335 commits are reachable from `ddd0940` and not from `e9b1430`, 55 of them on the first-parent line of `stage2-core`.

Ranges by commit (`git log --first-parent e9b1430..ddd0940`, `stage2-core`; dates 2026-12-08 to 2026-12-12):

- `b17cba2`, `255872f`: the plan files and the contract, then the pre-flight amendments (contract entries 103 to 136).
- `cbbc7aa`: HO-0, Task 0 (`s4-base`, T0.1 to T0.14; the one re-key, 882 keys).
- `ae6b003` to `fc32b09` (HO-A): contract entries 150 and 151, the ten A-set merges `408569f` to `25eac24`, entry 152 `277782d` and the run A-set fix `49c23db`.
- `2e71596` to `eabb205` (HO-N): the mvk merge, entries 153 and 154, the num merge `c40a7f1` (`kc: hand-off HO-N`) and the manifest after HO-N `eabb205` (906 keys).
- `2de2457` to `a1a83c6` (HO-M): the mva and mve merges.
- `6047391` to `ca324eb` (HO-B, G5): the mcu, gate B and mod merges, entry 155 `1cfb3d7`, entry 156 `4ea679d` and the plan 1 fix merge `ebe09ff`.
- `74eaf5b` to `903b1ad` (HO-C, G6): gate C, then hom `db3bd5d`.
- `4dfa8e4` to `eca1716` (HO-D, G7): gate D, msh `dfe9aa3`, gate fix `9902cdf`, entry 157 `a066c9a`.
- `d870efd` (gate fix 2) and `ce867c9` (M.2 Step 1, `kc: merge gate (plan 3)`): the final review read `e9b1430..d870efd`.
- `c0fbcb9` to `bba1218` (2026-12-11): the ten final-review fix and residual merges, one per track.
- `bfcce46`: contract entry 158. `ddd0940`: the mve leak-test fix (`bfcce46..ddd0940` changes only `test_mve_cmd.cpp` and the mve note).

## Per-track notes

Each note was written when its track closed. The task and tree are named in the note's first lines, and the note cites the contract entries that existed then. Later entries, up to 158 (the final review), win over the note.

The final-review fix and residual waves (contract 158) updated ten notes: run, sta, gcm, mod, mva, mve, hom, msh, num and gate. Each of these now has a final-review section, and its counts are taken at its own branch head. Four notes were not touched after their close: base, wrt, mcu and mvk.

Test counts below are `KC_TEST` names at HEAD `ddd0940`, counted with `git grep -h -E 'KC_TEST\(p4<track>_' HEAD -- host/test/kc/p4 | wc -l`:

| Group | Tests |
|---|---|
| `p4t0_` | 2 |
| `p4run_` | 76 |
| `p4wrt_` | 41 |
| `p4sta_` | 27 |
| `p4gcm_` | 43 |
| `p4mcu_` | 34 |
| `p4mod_` | 71 |
| `p4mva_` | 62 |
| `p4mvk_` | 25 |
| `p4mve_` | 36 |
| `p4hom_` | 73 |
| `p4msh_` | 87 |
| all of `kc_p4_tests` | 577 |

These equal the figures in contract 158. The same filter over `host/test/kc/p1`, `p2` and `p3` gives `kc_p1_tests` 151, `kc_p2_tests` 67 and `kc_p3_tests` 337.

**Note totals are branch totals.** A note's "`kc_p4_tests` at HEAD" figure (538 to 543) counts its own branch only: the 535 tests of the merged plan 3 plus that track's final-review tests. Only the merged tree holds 577.

**Sanitizer coverage.** Some notes say their newest tests were not rerun under the sanitizers (mva's 62, mve's 36, hom's 4 new tests). The merged-tree sanitizer reruns on `ddd0940` cover them: M.2 Step 2's `--only` reruns of the G5, G6 and G7 sanitizer stages each printed `san unit: 577 passed, 0 failed, 0 skipped` (ledger).

| Note | Track (written by; contract entries cited) | What a plan 4 author reads there |
|---|---|---|
| [`kc-as-built-p4-base.md`](kc-as-built-p4-base.md) | base (T0.14 on `a19aaf6`/`eca9230`; 1-149; not updated after its close) | Task 0 as built: **(1) Baseline:** floors `kc_t0` 6, `kc_p1` 131 then 132, `kc_p2` 67, `kc_p3` 337, the old suites; why whole-`kc_p1_tests` runs go to `jogelab-vm`. **(2) Guard:** check a's prefix, the RTTI ratchet (14 at HO-0, 9 at HEAD), PC10. **(3) Harness and comparator:** `--s-objects`, `--strict`, PH9, neg-suite 45. **(4) The D7 record:** `tan`/`acos` vendored; `sin`/`cos`/`atan` deferred with the rapid scan (D34); the `mathfn` rows left `none` and why. **(5) Skeleton:** `StatusVal`, `P4Run`, the 193-entry link table that rests on vtable emission. **(6) Corpus:** the 42 new scenarios; fuzz screens with 0 dropped seeds; the `kc_ref` trapq pad of contract 145. **(7) THE re-key:** 882 keys then, 906 at HEAD after HO-N's `eabb205`, by `grep -c -E '^[0-9a-f]{64}  ' host/test/kc/refs.sha256`. The one numeric exclusion is `m23` (fma abort, cause UNKNOWN). **(8) Lists:** the HO-0 frozen-file list; the deferred list (PV9, PR4, PR13, PH12, the hygiene items, the plan 5 items); the roadmap amendment text that M.2 Step 5 applies (the ledger's T0.14 carry: Step 5 words row 4's command takeovers, `run_blocking`, `virtual_sdcard`, `pause_resume`). **(9) Owner items:** Q1 answered with-trig. Q4 is still written OPEN, but its trigger did not occur: num's 1e9-input `tan`/`acos` sweeps had 0 mismatches. The kept NAS tars and cluster scratch dirs. **Not in the note:** the guard's portability grep skips `pynum`, `chelper` and `rt`, and guard h checks `unordered_` only in `chan_m.cpp` (contract 158 parked; plan 4 Task 0). |
| [`kc-as-built-p4-run.md`](kc-as-built-p4-run.md) | run (RU.12 on `63cd55a`, then final review; 1-149) | The post-ready driver as built: the private members of `GCodeDispatch` (`Token`, `begin_line`, `end_line`, `handle_command_error`, `respond_error`, `mutex_`), `GCodeIo` and `Printer` (`epilogue`, `ready_seen_`, `tape_installed_`); `P4Run`'s four-argument constructor, which mirrors `run_scenario` by hand (deviations 12-14 list where the two differ; a change to one needs the same change in the other); `run_common.h` with `run_front`; `run_testenv.h`. **Rules as built:** no pause E rows (Q12); the order of the FAIL line of `kc_run --mode run`; no epilogue after an exception; unregister at the 20th nested read; the abandoned fiber. **Deviations** 1-20; config mode now follows `parse_cli`'s stricter rules. **Final-review fixes:** each read is checked as strict UTF-8 and dropped whole on failure; `M112` is a loud plan 4 shell; the tape slot and the connect timer are cleared when a construction hook throws. **Count:** 76 `p4run_` tests at HEAD (args 4, cli 5, gcode 9, loop 9, errors 11, restart 3, io 9, printer 8, feed 10, scenario 8). **Open:** the plan 4 shells left in run's files (`Host::wait_done`, `Host::request_restart`, `Step::push`, the M112 pre-check, `cmd_M112`); the stale public comments at `gcode_object.h:21` and `:97`; non-ASCII text after the decode is handled byte-wise; the coverage gaps the reviews named. **Superseded:** the note's "HO-A evidence" item was made (`abandoned: tape rows 3 s rows 1`, 69 passed; ledger). **Not in the note:** contract 152's `RuToolHead` overrides of `get_print_time`/`get_commanded_pos` (`40c9396`). The final review's run-owned items: the bare-except branch drops `what()`; the K and E recorders have no off switch; `P4Run` was in no review package; no test lists SPEC 5.5's 15 `rename_existing` bases; the reference writes one `<anon>` timer register/unregister pair per greenlet hand-off, not per pause, so plan 4's observer must model that (critic). |
| [`kc-as-built-p4-wrt.md`](kc-as-built-p4-wrt.md) | wrt (W.11 on `62cbe3d`; 1-150; not updated after its close) | **Encoders and logs:** `chan::json_status` (`sort_keys` passed down); `TapeLog` and `TapeLog::Arg`, inline in `chan_t.h` by necessity (Changes 23), with the `begin` rules, row format, `Mute` and handle table; `SLog::record`'s key order. **S record:** `Printer::write_s_record`, defined in `chan_s.cpp`, holds one `Mute`; `configfile` and `fastconfig` go only into the `cfg` hash; a throwing provider writes no row. **Facade seam:** the C call comes first and the row after, one `Arg` per C argument in `replay.cpp`'s decode order; `*_free` calls are never logged. **ConfigFileObject:** `get_status`, `set`, `remove_section`, `save_config_pending`. Also `wrt_testenv.h`, the three `cfg` vectors, and the deviations (`cmd` upper-cased; `save_sections_` keeps names only). **Count:** 41 `p4wrt_` tests, unchanged at HEAD (no final-review fix touched wrt). **Still UNVERIFIED:** a freed address reused by a new facade object (`call_new` throws); unmuted `trapq_extract_old`/`stepcompress_extract_old` rows that `replay_tape` cannot replay (both under Open items, Plan 4 item 14). **Exercised since:** the multi-line `points` value (G7's `p09` `cfg` compare) and the S record with the live `gcode` provider (G5), both equal on the merged tree. **Stale comment:** `chan_s.h:2-3`. |
| [`kc-as-built-p4-sta.md`](kc-as-built-p4-sta.md) | sta (ST.9 on `41c2a00`, then final review; 1-151) | **Interfaces:** `HeaterUnit` (`can_extrude`, `set_temp`, `get_status`, `set_smoothed_and_pwm`), `HeatersUnit` (`get_status`, `turn_off_all_heaters`), `WebHooksObj`, `PrinterSysStats`, `GCodeTemplateObj` and `PrinterGCodeMacroObj` (the working default `load_template_handle`, Changes 107), `TuningTowerObj::is_active`, `sta_testenv.h`. Four of the 14 status objects of a bare run: `heaters`, `webhooks`, `system_stats`, and the heater body under `extruder`. **Shells:** retired, renumbered to plan 4, and new (`GCodeMacro.get_status`; the run of a non-empty template). **Final-review fixes:** the `set_temp` text is never cut; a NaN prints `nan`. **Count:** 27 `p4sta_` tests at HEAD. **Open:** `PrinterHeaterBed.get_status` is still the `Module` default shell with plan 3 text (no bare config has `[heater_bed]`; plan 4's first heater task renumbers it). In file mode the heater status stays 0.0 until plan 4's `temperature_callback`. Stale comments: `screws_tilt_adjust.cpp:4`, `heater.h:104`, `heaters.h:51`. Coverage gaps the reviews named. **Not in the note** (critic, contract 158): the note names both shells (`GCodeMacro.get_status`, and `PrinterHeaterBed.get_status` as the `Module` default), but not the consequence: both report `has_get_status()` true with a shell body, so every real config fails at its first S record. The critic's ruling makes this plan 4's first sta item. |
| [`kc-as-built-p4-gcm.md`](kc-as-built-p4-gcm.md) | gcm (GM.11 on `5e0161a`, then final review; 1-149) | **`gcode_move_impl.h` as built:** public `get_status`, `apply_home_rails_end`, `PositionReport` and `format_get_position`; the single `position_source_` binding; private handlers and the fifteen `cmd_*` members, registered from a constructor-local table (Changes 130). Also `gcm_testenv.h` and the 10 retired shell sites (no label renumbered). **Deviations:** `GET_POSITION` reaches the toolhead through `lookup_as<ToolHeadImpl>`; `_handle_shutdown` writes no log line. **Final-review fixes:** `py_div` at the three divisions by a stored factor (an underflowed `M220`/`M221` factor raises as in Klipper); `fixed()` prints `nan`. **Count:** 43 `p4gcm_` tests at HEAD (coords 12, position 3). **UNVERIFIED items:** it left them to HO-A, HO-B and HO-C (`m15` speed bits, the `G28` glue, `GET_POSITION` with a real toolhead); all are inside the merged-tree G5 and G6 passes. |
| [`kc-as-built-p4-mcu.md`](kc-as-built-p4-mcu.md) | mcu (U.12 on `c72bc5c`; 1-152; not updated after its close) | **Interfaces:** `Dictionary::typed_constants` and `build_versions`. `McuModel::get_status`, `raw_send` and `handle_disconnect`, with the identify and disconnect tape rows (`serialqueue_alloc` with fd `11 + 3k`, `DRAIN`, `serialqueue_exit`). `McuDigitalOut::set_digital`. The runtime bodies of `McuTrsync`, `TriggerDispatch` and `McuEndstop` (hom reaches them through `as_endstop()`). The 8-row homing tape order. `mcu_testenv.h` and the friend `McuTestAccess`. **Shells:** 14 `NotPortedError(` lines in `host/src/kc/mcu`: plan 4 has 4; plan 5 has 10, including the four live branches added under rule 11. **Deviation:** `typed_constants` cannot tell `4095.0` from `4095`. **UNVERIFIED:** more than one trsync, inverted endstop pins, the live branches. **The note predates contract 156; read that entry with it.** It covers the plan 1 defect fixed at HO-B: `McuMsg::py_ints`, so the M record keeps the 64-bit ints given to `CommandWrapper::send` (frozen `mcu_msg.h` and `chan_m.h` amended, commit `b3493fb`). Its test `p4mcu_digital_m_record_keeps_64_bit_clock` makes `p4mcu_` 34 at HEAD, not the note's 33, and `command_wrapper.cpp:49, 63` are now `:52, :66`. Contract 156 says the mcu note lists the defect under "plan 1 and 2 defects found and fixed" at M.2; the note at `ddd0940` does not, so this index carries it (`### Plan 1 and 2 defects found and fixed in plan 3` under Open items). **Not in the note (critic):** the plan 4 `MCU._shutdown` shell is swallowed by the `klippy:shutdown` wrapper. An internal-error run's M stream therefore lacks `emergency_stop`, and no gate line fails. |
| [`kc-as-built-p4-mod.md`](kc-as-built-p4-mod.md) | mod (MD.13 on `ba10763`, then final review; 1-154) | **Interfaces:** the six private headers (`stepper_enable_impl.h`, `idle_timeout_impl.h`, `force_move_impl.h`, `input_shaper_impl.h`, `firmware_retraction_impl.h`, `motion_report_impl.h`) and `mod_testenv.h`; the 71 `p4mod_` tests by name. **Shells:** 18 retired; three left. `IdleTimeout.transition_idle_state` and `PrinterMotionReport._shutdown` are plan 4; `InputShaperParams.get_shaper` is plan 5. These three sites supersede contract 7.1's rows for `stepper_enable`, `idle_timeout` and `force_move`, which the ledger calls stale. **Deviations:** MD-D1 to MD-D7, including `F1997` (entry 154). **Final-review fixes:** `calc_move_time` divides through `py_div`; a NaN prints `nan`; G10/G11 `F%d` follows Python's `%d` of a float. **Open:** the help strings are pinned by plan 2 tests only; the idle script cannot be observed before plan 4. **Not in the note:** `MdToolHead` lacks the two overrides of contract 152. Also parked in contract 158: a NaN `SET_IDLE_TIMEOUT` wake time reaches the reactor. |
| [`kc-as-built-p4-mva.md`](kc-as-built-p4-mva.md) | mva (MA.14 on `968cc9d`, then final review; 1-152) | **Interfaces:** the additions to `toolhead_impl.h`, public: `LookAheadQueue::plan`, `status_with`, the ten const accessors (among them `priming_timer()`); private: the `LookAheadQueue` friend, `priming_timer_`, `drip_completion_`. Also `MoveDelete` and `mva_testenv.h`. **Shells:** 9 retired; `ToolHead._handle_shutdown` renumbered to plan 4; three new plan 5 `pause` branches. **What G5 must pin:** the section "What the unit tests cannot pin, and G5 must". It covers the one-ulp `sync_print_time` remark, the `idle_timeout` consumers, and the branches no unit test reaches (the delayed-move arm, drip with kinematic moves, a non-origin `trapq_.set_position`, `print_stall`). **Deviation:** `drip_move` catches only `ph::kc::CommandError`. **Final-review fix:** the `move_error` text prints a NaN as `nan`. **Count:** 62 `p4mva_` tests at HEAD. **Stale comments:** `toolhead_impl.h:2-4, 6` and the section comment above `dwell` in `toolhead.cpp`. **Not in the note:** the critic's live-mode memory gap (contract 158). The `Move` layout of contract 4.17 is estimated at about 750 KB against SPEC 5.9's 150 KB. `ToolHeadImpl` has no `stats()`, so trapq history never expires once `can_pause` is true. |
| [`kc-as-built-p4-mvk.md`](kc-as-built-p4-mvk.md) | mvk (MK.9 on `402c01b`; 1-152; not updated after its close) | **Interfaces:** `kinematics_impl.h` `CartKinematics` (`calc_position`, `set_position`, `note_z_not_homed`, `check_move`, `get_status`, `limits_`). `stepper_impl.h` `McuStepperImpl` (`get_oid`, the position and rotation-distance members, the `stepper:set_dir_inverted` event, `set_stepper_kinematics_borrowed`). `rail_impl.h` `PrinterRail`, whose endstop dispatch through `as_endstop()` removed four casts (RTTI literal 10 then, 9 at HEAD). `mvk_testenv.h`. **Shells:** retired, and the `[dual_carriage]` refusal renumbered to plan 5. **Deviations:** `get_rotation_distance` truncates to int64; `update_limits`, `dump_steps` and `note_homing_end` are neither ported nor declared. **Count:** 25 `p4mvk_` tests, unchanged at HEAD. **UNVERIFIED:** the tape row order of `set_position`, `set_rotation_distance` and `set_dir_inverted` was left to the G5 tape compares, which pass on the merged tree; the 64 of `get_past_mcu_position(0.5)` was never measured. Stale shell comments. |
| [`kc-as-built-p4-mve.md`](kc-as-built-p4-mve.md) | mve (ME.10 on `73decb5`, then final review and the leak-test fix; 1-152) | **Interfaces:** `extruder_impl.h` `ExtruderStepper` (`get_status`, `motion_queue`, `sync_to_extruder`, the four `cmd_*`). `PrinterExtruder` (`printer_`, `get_status`, `cmd_activate_extruder`, `check_move`, `calc_junction`, `move`). The `DummyExtruder` bodies. `mve_testenv.h`. **Shells:** 7 retired; `M104` and `M109` stay plan 4. **Deviations:** no `set_rollover_info`; `find_past_position` not ported; the default `SET_PRESSURE_ADVANCE` goes through `lookup_as<PrinterExtruder>`. **Final-review fixes:** a NaN prints `nan`. A `filament_area` underflow raises through `py_div`, in plan 2's `calc.cpp:52` (contract 158, which let mve edit it, and L:284 cite `:51`, one line off; the line has not moved since `e9b1430`) and in `extruder.cpp`. The leak-test rewrite of `p4mve_cmd_pa_nan_prints_unsigned`. **Count:** 36 `p4mve_` tests at HEAD. **Open (upstream, for stage 4):** `kin_extruder.c:151-155` unlinks superseded `pa_params` entries without freeing them (32 bytes each on x86-64, 24 plus heap overhead on the ESP32-S3). A NaN smooth time hangs step generation at the next flush. Both behave the same in Klipper 2817b348, and no test may flush after a NaN smooth time. |
| [`kc-as-built-p4-hom.md`](kc-as-built-p4-hom.md) | hom (H.15 on `eaf464c`, then final review; 1-156) | **Bodies:** H.1-H.14, each with its Python lines. **`probe_impl.h` additions:** `ProbeParams`, `calc_probe_z_average`, `ProbeCommandHelper`, `ProbeSessionHelper` (test seams `push_result_for_test`, `set_probing_hook`), `ProbeEndstopWrapper`, `PrinterProbe`. **`homing_impl.h` additions:** `command_error_text`, `home_axis_positions`, `plan_retract`, `calc_endstop_rate`, `multi_complete`, `StepperPosition`, `HomingMove`, `Homing`, `PrinterHoming`. Also `probe_points_impl.h` (handed to msh), `ProbeModel` (`probe_model.h`, PC only) and `hom_testenv.h`. **Shells:** 27 down to 6, all plan 4 (`PROBE_CALIBRATE` now at `probe.cpp:196`, the four `manual_probe` commands, `_manual_probe_start`). **Branch gate:** the `KG G6 --branch` transcript with T-class counts per `h` scenario. **Deviations:** `manual_home` and `set_homed_position` not ported. **Final-review fix:** the probe texts print a NaN as `nan`. **Count:** 73 `p4hom_` tests at HEAD. **UNVERIFIED:** `deactivate_on_each_sample: False`; an inverted endstop pin; a `-0.000000` in a `%.6f`; the over_steps branch. **Not in the note:** `lookup_as<ToolHeadImpl>` has no dynamic-type guard (ledger, latent). `HmToolHead` lacks the contract 152 overrides. |
| [`kc-as-built-p4-msh.md`](kc-as-built-p4-msh.md) | msh (B.22 on `7e0ff2d`, then final review; 1-156) | **Interfaces:** every private header of the mesh family: `ZMesh`; `MoveSplitter`; `BedMesh` (status, the yield and its test seam); `BedMeshCalibrate`/`ProbeManager` (`probe_finalize` bound at the first `start_probe`, MS-D7); `ProfileManager`; `PrinterSkew` (`calc_skew_factor` on `py_tan`/`py_acos`); `ExcludeObject` (now a `MoveTransform`); `NamedOffsetManager` (`named_offsets_impl.h`). Also `py_json.h` with its nesting caps (loads 32, dumps 34; MS-D11, contract 158) and `msh_testenv.h`. **Count:** the 87 `p4msh_` tests by name: 79 at B.22 (including the controller's B.4 fix test, entry 153) plus 8 from the final review. **Other content:** the G7 branch transcript and per-scenario lines. Deviations MS-D1 to MS-D11; the rapid scan stays a plan 4 shell (D34). The plan 4 shells left: `perform_rapid_scan`, the three named-offset commands, `_offset_changed: MOVE`, `_debug_echo`, the three takeovers. At HEAD, `bed_mesh.cpp:246, 1067, 1087` are `:253, 1074, 1094`. **Open:** `p09`'s `cfg` is the only check of a multi-line `set`. `ADAPTIVE`, round beds and faulty regions are unit-tested only. `dump_mesh` and `dump_calibration` are plan 4. The E rows of the 107 pauses per calibration are not compared before G10 (the reference writes one `<anon>` timer register/unregister pair per greenlet hand-off, not rows per pause; Plan 4 Task 0 item 9). The judge race the note reports is fixed (gate fixes, contract 157). **Not in the note:** object and offset names are upper/lower-cased ASCII-only (contract 158 parked). The critic found the `named_offsets` transform and the real probe session in no compared scenario. |
| [`kc-as-built-p4-num.md`](kc-as-built-p4-num.md) | num (NU.5 and NU.13 on `726a6e4`, then final review; 1-149) | **Source decision (trig mode):** the glibc 2.39 download with its sha256; the `.sig` was not gpg-verified; `GS`. **NU.7-NU.12:** the vendored SSE2 `tan`/`acos`, and their FMA twins with every fused site written as `kc_fma` (50 `tan` sites, 121 `acos`/`asin` sites). **Frozen pynum additions:** `py_degrees`, `py_radians`, `py_isclose`, `py_tan`, `py_acos`; the four C functions of `kc_libm.h`; no `py_sin`, `py_cos` or `py_atan` exists. **G1 lists:** `G1_LIBM_FNS`, `G1_PY_FNS`, `G1_REC_KINDS` (13 kinds; the trig records come from `p12`). Also the vector files. **G1 branch transcript:** `GATE G1: PASS` in 4313 s; the 1e9-input sweeps had 0 mismatches on x86-64 and aarch64. **HO-N hand-over:** STALE 3, UNKEYED 16, 8 vectors added (906 keys after HO-N). **Counts at HEAD**, all in `kc_p1_tests` (151): `pynum_` 34, `libm_` 6 (one of them a substring match), `numstream_` 14. **Deviations:** test names `pynum_trig_*`; the reading of entry 143. **Open:** the G1 stage 4 rsync race on `host/test/kc/out/g1`; `py_int` raises for exactly -2^63; the uncalled asin half of `e_asin_fma.c`. **Closed since:** the note's `jogelab-shard.sh` item. On 2026-12-10 the controller moved that argv encoding to the head node (ledger), and the tool is outside the repository. |
| [`kc-as-built-p4-gate.md`](kc-as-built-p4-gate.md) | gate (G.16 on `d0d176c`, Step 5 append, final review fix; 1-156) | **G5-G7 as built:** the `g5_lib.sh` constants and the per-gate tables (`GX_IDS`, `GX_SOBJ`, `GX_OVR`, `GX_GROUPS`, `GX_CANARY`, `GX_SAN_IDS`, `GX_FUZZ`, `GX_NEED`, `GX_TCLASS`, `GX_HOMES`). The job helpers and branch rules. The judges in stage order, with the lines each reads. The labelled lines of the helper scripts (`g5_inputs.sh`, `g5_pi.sh`, `g5_cmp.sh`, `g5_run.sh`, `g5_fuzz.sh`). Job names and work directories. **Deviations:** the stage-internal FAIL rows that the contract tables lack (deviation 4); the about 400 lines copied from `g4.sh` (deviation 9). **Merged-tree numbers of HO-B, HO-C and HO-D:** unit totals 387, 456 and 535; compare 40/10/12; K 40/10/12; G7 fuzz 1757 s. Also the m21 `t=126` against `kc_cmp t 127/127` header-row offset. **The three gate fixes after the note:** the SIGPIPE-safe judge counts in `g5_lib.sh`; contract 157's six lines in frozen files; `ckpt` clears its output directory. **Count:** `test_gate.sh` 557 checks at HEAD (ledger). **Predates the final-review tests:** the note's merged-tree unit totals. M.2 Step 2's rerun on `bfcce46` printed 417, 490 and 577 (ledger). **Not in the note:** the owner's plan 4 Task 0 follow-up: spread the gate's independent jobs over every capable node, with a cross-node determinism check (ledger). Also the controller's cleanup of stale node build dirs before long gates (contract 155). |

## Frozen interfaces plan 4 is written against

A change to anything below is a contract amendment first (contract 3.9; the entries of the contract's last section win over its older text). Read on `stage2-core` `ddd0940` (the tree of M.2 Step 3). Public headers are in `host/include/ph/kc/` and `host/include/ph/kc/units/`, the private motion headers in `host/src/kc/motion/`; namespace `ph::kc`. Every public text was landed by T0.7 (`c6f6684`) and frozen at HO-0 (`cbbc7aa`). `git diff --stat cbbc7aa..ddd0940 -- host/include/ph/kc` touches 11 headers: `chan_m.h`, `chan_s.h`, `chan_t.h`, `configfile.h`, `dictionary.h`, `gcode_object.h`, `kc_libm.h`, `mcu_model.h`, `mcu_msg.h`, `printer.h`, `pynum.h`. Each change is a private member, a friend, an inline body (`chan_t.h`, Changes 23) or a comment (the final review's cross-cutting reading at `d870efd`, plus comment-only edits to `pynum.h` and `kc_libm.h` after it). The exceptions are two:
- the public field `McuMsg::py_ints` (Changes 156);
- `TapeLog::Mute`'s deleted copy operations.

`units/` has not changed since T0.7. The files contract 3.1 freezes (`status.h` with `chan/status.cpp`, `module.h`, `gcode_args.h`, `events.h`, `chips.h`, `endstop.h`, `labels_motion.h`, `p3_core.cmake`, `p4.cmake`) are unchanged since HO-0. The one exception is `p4.cmake`: `kc_p4_tests` links `ph_kc_replay` (Changes 150).

### Public headers

- `status.h`: `StatusVal` (kinds None, Bool, Int, Float, Str, List, Dict; the factories `none`, `boolean`, `integer`, `real`, `str`, `list`, `dict`, `coord`; `push`, `set`, `items`, `entries`, `find`, the `as_*` getters). Dict keeps insertion order; Int and Float are different kinds. Body in `host/src/kc/chan/status.cpp`. Contract 4.1. Changes 142: `items`, `entries` and `find` throw on a kind mismatch, and a `push` onto a coord keeps `is_coord()`.
- `module.h`: `Module::has_get_status()` and `get_status(double eventtime)`. The default body (`host/src/kc/printer/module.cpp:46`) throws `NotPortedError("<class_label>.get_status", 3)`. Contract 4.2; Changes 47 and 66.
- `printer.h`:
  - `StartArgs` gains `run_after_ready`, `gcode_fd`, `read_gcode`, `cost_per_command_ms`, `charge_clock`, `software_version` (`"?"`) and `probe_model`.
  - `Recorders` holds `events`, `k`, `s`, `tape`, `gline`, `mcus` and `new_sink`.
  - `Printer::run` has a config mode and a run mode; the run mode adds the epilogue of `klippy.py:175-197`.
  - `Printer::end_kind`.
  - `Printer::write_s_record` is defined in `host/src/kc/chan/chan_s.cpp:66`, never in `printer.cpp` (Changes 22).
  - `set_state` writes the tape event `READY` once.
  - Contract 4.3. Changes 19, 20, 101 (no epilogue after an exception) and 125 (private `tape_installed_`). Changes 158: a construction hook that throws clears the chelper slot and unregisters the connect timer.
- `gcode_object.h`:
  - `GCodeDispatch`: `has_get_status`/`get_status`, `is_printer_ready`, `get_mutex`, `process_commands(lines, need_ack = true)`, `run_script_from_command`, `run_script`, `create_gcode_command`, `request_restart`. Private: `Token`, `begin_line`, `end_line`, `handle_command_error`, `respond_error`, `mutex_`.
  - `GCodeIo`: `process_data`, `is_processing_data`, `pending_count`.
  - The loop is in `host/src/kc/printer/gcode_loop.cpp` and the feed in `gcode_io.cpp`.
  - Contract 4.4. Changes 88 (the `M106` S parse) and 102.
  - Changes 158: each read is checked as strict UTF-8 and dropped whole on failure, and the `M112` builtin's body is `NotPortedError("GCodeDispatch.cmd_M112", 4)`.
  - Two public comments are stale and parked in the run note: line 21 (`_handle_disconnect: NotPortedError plan 4`) and line 97.
- `gcode_args.h`: `get_float_opt` and `get_float_int_minval`, both inline. Contract 4.7.
- `run.h`:
  - `RunOptions` gains `chunks`, `eof_at`, `ready_to_feed`, `cost_per_command_ms`, `expect_end` and `probe_surface`; the default of `channels` is `"m,k,s,e,t,cfg,obj"`.
  - `RunReport` gains `end`, `virtual_end`, `n_s`, `n_t` and `n_gline`.
  - Functions and constants: `run_config_phase`, `run_scenario`, `kScenarioFeedFd = 7`, `CliArgs`, `parse_cli` (defined in `host/src/kc/run/run_cli.cpp`).
  - Contract 4.6; Changes 17 and 18. The run note's Deviations 14 to 19 cover the wide `try` of `run_scenario`, the EOF rule, the limit test, the config mode through `parse_cli` and the run-key screen.
- `chan_s.h`: `chan::SLog`, with `record`, `enable`, `enabled`, `size`, `lines` and `write_jsonl`. Contract 4.5. Changes 25: `record` upper-cases the ASCII of `cmd`.
- `chan_t.h`:
  - Constants: `kTapeKlipper` (`2817b348e23c779b68ae5f27f2b9b9af8cfcf0da`) and `kTapePython` (`"3.12.3"`).
  - `chan::TapeLog`: `begin`, `enabled`, `event`, `gline`, `Mute`, `call`, `call_i`, `call_d`, `call_new`, `size`, `lines`, `write_jsonl`.
  - `TapeLog::Arg` factories: `i`, `u`, `ch`, `d`, `h`, `bytes`, `u32s`, `dbls`, `handles`, `buf`.
  - Everything is inline in the header (Changes 23). Contract 4.5.
  - Changes 25: a second `begin` is `std::logic_error`, and a scenario id outside `[A-Za-z0-9_.-]+` is `std::invalid_argument`.
- `chan_json.h`: `json_status(out, v, sort_keys = false)`. Contract 4.8.
- `chelper.h:176`: `chelper::set_tape_log` and `chelper::tape_log`, defined in `host/src/kc/chelper/chelper.cpp:73-75`. Contract 4.5; Changes 23 and 125.
- `configfile.h`: `ConfigFileObject::get_status`, with the keys config, warnings, save_config_pending, save_config_pending_items and settings. Also `set`, `remove_section` and `save_config_pending`. Contract 4.9. Changes 26: `set` and `remove_section` act on the autosave block alone.
- `events.h`: `EventArgs::object2`. The event table is contract 4.10. Changes 106: both `homing:home_rails_*` events carry `Homing*` and the rails vector. Changes 127: `stepper:set_dir_inverted` carries `McuStepper*`.
- `chips.h`: `PinObject::as_endstop()`, const and non-const. Contract 4.12. The RTTI ratchet stands at 9 (Changes 35, 53).
- `endstop.h`: `EndstopObject`, with `get_mcu`, `add_stepper`, `get_steppers`, `home_start`, `home_wait`, `query_endstop`, and `get_position_endstop` returning `std::optional<double>`. Contract 4.12.
- `mcu_model.h`:
  - `McuModel`: `get_status` (an empty Dict before identify), `raw_send` (the only caller of the sink's `send`), the private `handle_disconnect`, and the friends `McuTrsync`, `TriggerDispatch` and `McuTestAccess`.
  - `McuTrsync`: the `kReason*` constants, `start`, `set_home_end_time`, `stop`.
  - `TriggerDispatch`: `start`, `wait_end`, `stop`.
  - `McuEndstop`.
  - `McuDigitalOut::set_digital`.
  - Contract 4.5 and 4.12. Changes 42, 43 (four new plan 5 live branches), 44 (`fd = 11 + 3 * k`) and 141.
- `dictionary.h`: `DictConstant`, `typed_constants()` and `build_versions()`. Contract 4.13. Changes 139: the T0.7 `std::logic_error` stubs were replaced by mcu U.1.
- `mcu_msg.h:27` and `chan_m.h:34-41`, plan 1 interfaces amended by Changes 156 (`b3493fb`, merged `ebe09ff`):
  - `CommandWrapper::send` fills `McuMsg::py_ints` with the integers it was given.
  - `write_m_jsonl` writes them for the integer arguments of a `from_python` record, so the 64-bit clocks stay exact.
  - Config and init lines, batch members and replayed rows keep the decoded values.
- `probe_model.h`: `SurfaceSpec` (`Family` Flat, Plane, Bowl, Noise; `a b c cx cy amp`; `seed`), `ProbeModel::z(x, y)`, and `make_probe_model`, defined in `host/src/kc/run/probe_model.cpp:66` (`ph_kc_runpc`, PC only). Contract 4.14; Changes 67.
- `pynum.h`: `kPyPi`, `py_tan`, `py_acos`, `py_degrees`, `py_radians` and `py_isclose`, defined in `host/src/kc/pynum/trig.cpp` and `isclose.cpp`. There is no `py_sin`, `py_cos` or `py_atan` (D34). Contract 4.15. Changes 146 (trig mode) and 158 (comments only).
- `kc_libm.h`: `kc_tan_sse2`, `kc_acos_sse2`, `kc_tan_fma` and `kc_acos_fma`, from glibc 2.39 dbl-64. Contract 4.15. Changes 122 to 124, 146 and 158.
- `labels_motion.h:64`: `ToolHeadPrimingHandler` (`"ToolHead._priming_handler"`). `kLabelsMotion` holds 95 labels, and `kc_run --list-labels` prints 241. Contract 4.16.

### `units/` cross-track headers (all landed by T0.7, unchanged since)

Under the declaration rule F02 (contract 4.11; Changes 107 and 112), a function added to a class that a plan 2 double derives from is non-pure, with an inline throwing default that names plan 3. Every real class overrides it.

- `units/toolhead.h` (mva): 11 throwing defaults: `dwell`, `wait_moves`, `get_position`, `set_position`, `manual_move`, `drip_move`, `note_mcu_movequeue_activity`, `BusyInfo check_busy`, `get_print_time`, `get_commanded_pos`, `get_extruder_name`. Changes 152: a `ToolHead` double that serves a channel-s run must override `get_print_time` and `get_commanded_pos`.
- `units/stepper.h` (mvk): `McuStepper::get_oid`.
- `units/stepper_enable.h` (mod): `EnableTracking::motor_enable` and `motor_disable`; `PrinterStepperEnable::motor_off` and `motor_debug_enable`.
- `units/heaters.h` (sta): `Heater::get_status`, `can_extrude` and `set_temp`; `PrinterHeaters::turn_off_all_heaters(double print_time = 0.)`.
- `units/gcode_macro.h` (sta): `GCodeTemplate`, with `text` and `run_gcode_from_command`, and the inline `TextTemplate`, whose non-empty text is `NotPortedError("GCodeTemplate.run_gcode_from_command", 4)`. `PrinterGCodeMacro::load_template_handle` has a working default (Changes 107).
- `units/tuning_tower.h` (sta, new): `TuningTower::is_active()`, pure. Its only implementation answers false until plan 4.
- Unchanged plan 2 headers: `units/gcode_move.h`, `units/webhooks.h`, `units/force_move.h`.

### Private motion headers that cross a track (contract 4.17, 4.18; `host/src/kc/motion/`)

- `move.h` (mva): `Move`, with `limit_speed`, `limit_next_junction_speed`, `move_error`, `calc_junction`, `set_junction` and `timing_callbacks`. Read by mvk (`kinematics.cpp`) and mve (`extruder.cpp`).
- `toolhead_impl.h` (mva):
  - `LookAheadQueue`: `reset`, `add_move`, `flush`, `empty`, and `plan(lazy)` (Changes 27).
  - `MotionExtruder`: four throwing defaults at `:77-80`.
  - `DummyExtruder`: its bodies are in mve's `extruder.cpp`.
  - The constants `BUFFER_TIME_LOW` to `DRIP_TIME`.
  - `ToolHeadImpl`: `status_with` and ten const accessors (Changes 28). Changes 140: the four commands are constructor lambdas and there is no public `handle_shutdown`.
  - Read by mod (`motion_report.cpp`, `input_shaper.cpp`), gcm (`gcode_move.cpp`), hom (`probe.cpp`, `homing.cpp`, `homing_move.cpp`), mvk (`kinematics.cpp`) and mve (`extruder_impl.h`).
- `kinematics_impl.h` (mvk; `home` and `home_axis` are hom's, in `kinematics_home.cpp`): `CartKinematics`, with `calc_position`, `set_position`, `note_z_not_homed`, `check_move`, `get_status` and the private `limits_`.
- `stepper_impl.h` (mvk): `McuStepperImpl`, with `set_position`, `get_past_mcu_position`, `mcu_to_commanded_position`, `calc_position_from_coord`, `is_active_axis`, `units_in_radians`, `set_rotation_distance`, `get_rotation_distance` (Changes 33), `set_dir_inverted`, `get_dir_inverted` and `set_stepper_kinematics_borrowed`.
- `rail_impl.h` (mvk): `PrinterRail`, with `set_position`, `get_commanded_position` and `calc_position_from_coord`. Read by hom (`homing_impl.h`) and mve (`extruder.cpp`).
- `stepper_enable_impl.h` (mod): `StepperEnablePin`, with `set_enable`, `set_disable` and the `send_digital` seam (Changes 41). `motor_off` walks `order_`. Read by mvk (`stepper.cpp`).
- `homing_impl.h` (hom):
  - `Homing::get_axes`. The as-built comment cites `homing.py:171-172`; contract 4.17 cites `:170-171`.
  - `Homing::set_endstops_hook` (a test seam) and `HomingMove`.
  - `command_error_text(std::exception_ptr)` (Changes 133).
  - Read by gcm (`gcode_move.cpp`).
- `probe_points_impl.h` (hom): `FinalizeFn`, `set_finalize_callback` and `start_probe(const GCodeCommand&)` (Changes 75). Read by msh (`bed_mesh_impl.h`).
- `manual_probe_impl.h` (hom): `verify_no_manual_probe(Printer&)`.
- `py_json.h` (msh, contract 4.18): `py_json_loads` and `py_json_dumps`. Changes 158: nesting is capped at 32 for loads and 34 for dumps (`py_json.cpp:29, 32`). This is a documented DEVIATION from CPython.
- Also cross a track, though 4.17 does not list them:
  - `probe_impl.h` (hom): msh's `bed_mesh.cpp:310, 475` reads `PrinterProbe::get_status` and `probe_offsets`.
  - `query_endstops_impl.h` (hom): mvk's `rail.cpp:101`.
  - `force_move_impl.h`, `motion_report_impl.h` and `stepper_enable_impl.h` (mod): the config-phase registration in mvk's `stepper.cpp:249-251`.
  - `extruder_impl.h` (mve): mod's `motion_report.cpp`.
  - `calc.cpp` (plan 2, `mcalc::extruder_base`): contract 158 let mve edit one of its lines, `calc.cpp:52` (contract 158 and L:284 cite `:51`, one line off), the `filament_area` division now through `py_div`.
- Track-private headers with test-visible public names:
  - `gcode_move_impl.h` (gcm): `apply_home_rails_end`, `PositionReport`, `format_get_position` (Changes 37, 130).
  - `host/src/kc/misc/named_offsets_impl.h` (msh, Changes 49).

### Command-line tools

- `kc_run` (`host/src/kc/run/kc_run_main.cpp`; flags through `parse_cli`):
  - Usage: `kc_run --mode config|run --pi <dir> --out <dir> [--scenario <json>] [--inputs <dir>] [--dict <file> | --dict <mcu>=<file>]... [--max-virtual-s F] [--channels <list>]` and `kc_run --list-labels`.
  - `--mode config` is plan 2's behaviour byte for byte (G4).
  - `--mode run` reads `id`, `dict`, `rpi_dict`, `chunks`, `ready_to_feed`, `eof_at`, `cost.per_command_ms`, `expect.end` and `probe_surface` from the scenario. A non-zero `cost.per_1000_steps_ms` is exit 2.
  - The run mode writes `m`, `m2`, `e`, `k`, `s`, `t.tape`, `settings` and `objects` (`.jsonl`) and `meta.json` (`"mode":"core-run"`, `virtual_end` printed `%.17g`).
  - The last stdout line is `kc_run: <id> run done: end=<end> virtual_end=<v> lines=<gline> m=.. m2=.. s=.. t=.. k=.. e=..` or `kc_run: <id> FAIL: <why>`.
  - Exit codes: 0, 2 usage, 3 load, 4, 5 limit.
  - Contract 4.6. Changes 17 gives the FAIL order: limit, exception text, state text, `ended <end>, expected <expect.end>`.
- `parse_cli` (`run.h`, `run_cli.cpp`) exits 2 for:
  - an unknown flag or a flag without its value;
  - a `--mode` other than config or run, and `--mode run` without `--scenario`;
  - `--channels` in config mode, or a token outside `m m2 k s e t cfg obj`;
  - a second `--dict` for one MCU;
  - a missing `--pi` or `--out`.
  - Pinned by `p4run_cli_*`. Contract 4.6; run note deviation 18.
- `kc_cmp.py` (contract 5.3; T0.5):
  - `compare ... --channels m,t,s --s-objects <list> [--gate Gn]` projects channel s on the listed objects. The token `cfg` keeps the hash, and `''` is the empty list.
  - Exit 4 when a listed name is in no record; exit 2 without channel s.
  - The verdict gains ` s-objects=<list>` (`-` for empty).
  - PH9 adds an indented `  gline: <i>` line under a failing `t` line.
  - `rekey-check --strict` compares E rows whole, plus `cfg` and `obj`.
  - `neg-suite` reports 45 mutations.
  - Exit codes: 0 pass, 1 differences, 2 usage, 3 stale, 4 malformed.
- `kc_fuzz_moves.py` and `kc_fuzz_surf.py` (contract 5.6, Changes 120): `--seeds a-b --out <dir>` indexes the KEPT list. The other modes are `--list-seeds`, `--raw-seeds a-b --out <dir>` (T0.9's screen), `--list-dropped` and `--check` (`kc_fuzz_<family>: ok (1000 seeds)`). Exit codes: 0, 2 usage, 3 check.
- `host/tools/kc_ref/kc_fuzz_ref.sh` (unkeyed; contract 5.6, Changes 85):
  - Usage: `sh kc_fuzz_ref.sh <moves|surf> [--raw] <first> <last> <out-dir>`, run inside a `kc_noble.sh` job.
  - Per program: `kc_ref.py`, then `kc_chan.py normalise` on the spot, and for `surf` a copy of the home to `<out>/pi/<id>`.
  - It prints `RESULT <id> rc=<n> end=<end> ms=<n> pi=<ok|->` per program, then `TOTAL ms=<n> programs=<n>`.
  - Exit codes: 0 when every rc is 0, 1 otherwise, 2 usage or generator failure.
- `kc_scn` strict top-level keys (contract 5.4): `id title config dict rpi_dict ready_to_feed chunks eof_at cost channels expect split_test probe_surface`. Any other key is `unknown key <name>`. `host/tools/kc_ref/kc_screen_p4.sh` is the unkeyed S1-S5 screen (Changes 10).
- `host/tools/kc_gate.sh G0|G1|G2|G3|G4|G5|G6|G7|GCH|all [--track p0|p1|p2|p3|p4|p10|m] [--branch] [--dry-run] [--force] [--only N[,N...]]`:
  - `KC_TRACKS` maps `p4` to `s2-p4-` and `m` to `s2-m-`.
  - `all --dry-run` prints 83 `=== stage ` and 9 `=== gate ` lines.
  - `kc_hand_off_present` counts and never uses `grep -q`.
  - Contract 8.1 and 8.4; Changes 79, 80, 99.

### Stage lines of G5, G6, G7 (contract 8.2, 8.3; Changes 57 to 61, 149, 157)

`lib.sh:37-39`:
- `KC_STAGES_G5="inputs build unit pi ckpt run compare fuzz sanitizers paths old"` (11 stages)
- `KC_STAGES_G6="inputs build unit pi run compare sanitizers paths old"` (9 stages)
- `KC_STAGES_G7="inputs build unit pi run compare fuzz sanitizers paths old"` (10 stages)

The gate tables are `g5_tab`, `g6_tab` and `g7_tab` in `g5.sh`, `g6.sh` and `g7.sh` (`g5.sh:15`, `g6.sh:16`, `g7.sh:18`). The one library `host/tools/kc_gate/g5_lib.sh` serves all three gates and selects a table with `gx_set <n>` (`g5_lib.sh:26-30`; Changes 57).

| Gate | ids | `--s-objects` (overrides) | canary (listed:unlisted) | sanitizer runs | fuzz |
|---|---|---|---|---|---|
| G5 | `m01`-`m40` | `toolhead,gcode_move,extruder` | `m01` (`gcode_move`:`idle_timeout`) | `m01 m17 m33` | moves, home `fuzz` |
| G6 | `h01`-`h10` | `...,query_endstops` (`h07`-`h10` `+probe`) | `h01` (`query_endstops`:`idle_timeout`) | `h01 h07` | none |
| G7 | `p01`-`p12` | `...,bed_mesh` (`p01 +probe`, `p09 +cfg`, `p12 +exclude_object`) | `p03` (`bed_mesh`:`idle_timeout`) | `p03 p09` | surf, one home per program |

Pass lines, with `<g>` = `g5`, `g6` or `g7`:

- `inputs`:
  - `<g> inputs: 74 scenarios [ok]`
  - `<g> inputs: refs.sha256 holds 74 scenario keys [ok]`
  - `<g> inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]`
  - `<g> inputs: 74 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]`
  - G5 and G7 also print `<g> inputs: fuzz <moves|surf>: 1000 seeds, generator deterministic [ok]` and `<g> inputs: fuzz <family>: 0 dropped seeds match the pin [ok]`.
- `build`: `<g> build musl: kc_p4_tests [ok]` and `<g> build glibc: kc_run [ok]`.
- `unit`:
  - One line `<g> unit <token>: <n> passed, 0 failed, 0 skipped [ok]` per group: 10 groups for G5, plus `p4hom` for G6 (11), plus `p4msh` for G7 (12).
  - Then `<g> unit total: <T> tests in <k> groups [ok]`. Changes 58: `T` counts the gate's own tokens only.
- `pi`: `g5 pi: 41 private homes built`, `g6 pi: 10 ...` or `g7 pi: 12 ...`.
- `ckpt` (G5 only; jobs `g5-ckpt`, `g5-ckptcmp`): `g5 ckpt: m21 ran, end=eof_restart, t=<n> rows [ok]`, then `g5 ckpt: m21 tape and M classes equal [ok]` when the verdict is exactly `kc_cmp: PASS channels=m,t classes=<classes of ref/m21>`.
- `run`: `<g> run: inputs <dir> [ok]`, then per id `<g> run <id>: end=<end> lines=<n> s=<n> t=<n> [ok]`.
- `compare`:
  - `<g> compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]`.
  - Per id `<g> compare <id> [ok]`, given when the verdict is exactly `kc_cmp: PASS channels=m,t,s classes=<..> s-objects=<list>`, every channel has n > 0, `end` is equal, and `virtual_end` is equal by awk `==`. G6 also needs a `kc_cmp m T<n> <c>/<c> [ok]` line for every T class of the reference.
  - `<g> compare: <N> of <N> scenarios equal [ok]`.
  - The K summary `<g> compare k: <a> of <N> scenarios equal on K [info]`, with `(first difference: <id>)` when a < N. It never decides the stage (D2).
- `fuzz` (G5, G7):
  - `<g> fuzz reference: 1000 programs, 0 failed [ok]`; G7 prints `1000 programs, 1000 homes, 0 failed`.
  - `<g> fuzz determinism: 20 programs rerun, equal on m t s [ok]`.
  - `<g> fuzz run: 1000 programs [ok]`.
  - `<g> fuzz compare: 1000 of 1000 programs equal [ok]`.
  - A program counts as equal only on the evidence rule G9.
- `sanitizers`: `<g> san unit: <n> passed, 0 failed, 0 skipped [ok]` (Changes 60 for G6 and G7), then `<g> san run <id> [ok]` per sanitizer id.
- `paths` and `old` (shared): `paths kc_check_paths: ok (10 checks, 1 stubs)`, `paths clean tree`, `paths head <sha>`, `paths numerics_lint`; then the old floors (`ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` 936, `gcode_rt_diff` 106, `cfg_tests` 34169, ctest total 9).
- The last line is `GATE G<n>: PASS`; a branch run prints `PASS (partial: ...)`.
- Branch-only lines: `KC_IDS` prints `<g> run: ids restricted to <list> (branch run, not a verdict) [ok]`, and is ignored off a branch with an `[info]` line.
- Changes 157: the judges read a pipe to the end (`n=$(... | grep -c ...)`), never `grep -q` under `pipefail`.

### File formats (contract 5)

- **S record** (`s.jsonl`; contract 5.1, 4.3):
  - One line per counted line, written only when channel `s` is listed (Changes 19). Lines are in completion order.
  - Keys in this order: `i`, `cmd` (upper-cased, Changes 25), `status`, `pt`, `cpos`, `cfg`.
  - `status` holds every registry object with `get_status` in registry order, except `configfile` and `fastconfig`, with one `eventtime` per record and the tape muted. `pt` and `cpos` come from `toolhead`, or `null` without one.
  - `cfg` is the SHA-256 of `json_status([configfile, fastconfig or null], sort_keys)`.
  - A provider that throws writes no row. An abandoned line has no record (Changes 89, 105).
  - Writer: `host/src/kc/chan/chan_s.cpp:66-94`.
- **Tape T** (`t.tape.jsonl`; contract 5.2, 4.5):
  - Header `{"tape":1,"klipper":"2817b348...","scenario":"<id>","python":"3.12.3","dict_sha256":"<hex>"}`.
  - Rows `{"n","t","fn","a",["r"]}` or `{"n","t","ev"[,"i"]}` for READY, GLINE and DRAIN.
  - Encoding by C type: ints exact, `char` as its ordinal, doubles as `float.hex()` text, handles `"<struct>:<k>"` over the eight struct kinds, arrays as lists, `{"buf":cap}`.
  - The functions are the 49 of `FUNCS` in `tapeproxy.py`. Never logged: `free`, `*_free`, `get_monotonic`, `set_python_logging_callback`, `serialqueue_get_stats`.
  - Write sites: the 4.5 table, plus Changes 44 (`serialqueue_alloc` fd `11 + 3 * k`).
  - kc_run's `t=` counts rows only, while kc_cmp's `t` count includes the header line (gate note).
- **`--s-objects` projection** (contract 5.3): the projected line keeps `i`, `cmd`, `pt`, `cpos`, the listed objects in record order, and `cfg` only when the `cfg` token is listed. It is re-serialised canonically and compared exactly. Failure tag `S status`.
- **`probe_surface`** (contract 5.4; Changes 14):
  - Families: `flat` {a}, `plane` {a b c}, `bowl` {a b cx cy}, `noise` {a b c amp seed}.
  - Reals are hex-float strings; `seed` is an integer from 0 to 2^63 - 1.
  - Evaluation uses `+ - *` only, left to right; `noise` uses `splitmix64` over the bit patterns.
  - Python side `host/tools/kc_ref/surface.py` (`evaluate`, `install` before `Printer.run` through `kc_ref.wire_surface`, `--vectors`); C++ side `make_probe_model`; `kc_run_main.cpp:96-133` validates the key.
- **`surface.vec`** (`host/test/kc/vectors/surface.vec`; contract 5.4, Changes 15):
  - 200 lines: 50 per family in the order flat, plane, bowl, noise.
  - Inputs: `x = k*3.7+0.25` and `y = (49-k)*3.9+0.5`; for noise `seed = k*7919+1` and `amp = 2^-20`.
  - A line holds the family, its parameters, then x, y and z: reals as canonical hex, the noise seed in decimal (`surface.py:21`).
  - `test_surface.py` checks it byte for byte, and `p4hom_probe_model_vectors` recomputes it bit for bit.
  - Not a manifest key.
- **Manifest and acceptance** (contract 5.5; Changes 148):
  - `refs.sha256` had 882 keys at T0.13 (`bea2b2b`) and has 906 after HO-N (`eabb205`): 906 key lines at `ddd0940`, generator `e5cefaa`.
  - `acceptance.json` has 74 entries; the one `numeric_exclusion` is `m23`.
- **Fuzz generators** (contract 5.6):
  - `PROGRAMS = 1000` and `DROPPED_SEEDS = ()` in both `kc_fuzz_moves.py:34-35` and `kc_fuzz_surf.py:32-33`.
  - The pins in `lib.sh:50-53` are `KC_FUZZ_DROPPED_{MOVES,SURF}_N=0` and `_SHA=e3b0c442...` (the empty list). The kept seeds are 1 to 1000.
  - Program ids are `fm<seed:04d>` and `fs<seed:04d>`, in the `m01.json` shape: `bare1.kcfg` (surf: `bare_mesh.kcfg` plus autosave), `ready_to_feed` 5.0, one chunk, `eof_at` 0.0, channels `m k s e t`, `expect.end` `eof_restart`.
  - Profile B is `seed % 5 == 0`. The never-emitted list is in 5.6.
  - A surf program is also dropped for `pi` other than `ok` (Changes 85).
- **Directories** (contract 5.7): `kc_run --mode run` writes `out/<id>/` with the files of 4.6. Config-mode directories are unchanged (no `s.jsonl`, no tape).

### The 14 status providers of a bare run (contract 4.2, 7.3; Changes 66)

The order is the registry order of a bare run (G4 pins it in `objects.jsonl`). Every body below is real at `ddd0940`.

| # | Object | Body (class, file:line) | Track (merge) | Keys |
|---|---|---|---|---|
| 1 | `gcode` | `GCodeDispatch::get_status`, `printer/gcode_object.cpp:176` | run (HO-A) | `commands` {name: {help} or {}} of the active table |
| 2 | `webhooks` | `WebHooksObj::get_status`, `misc/webhooks.cpp:50` | sta (HO-A) | `state`, `state_message` |
| 3 | `mcu` | `McuModel::get_status`, `mcu/mcu_model.cpp:310` | mcu (HO-A) | `mcu_version`, `mcu_build_versions`, `mcu_constants` (an empty Dict before identify) |
| 4 | `firmware_retraction` | `FirmwareRetraction::get_status`, `motion/firmware_retraction.cpp:79` | mod (second merge) | `retract_length`, `retract_speed`, `unretract_extra_length`, `unretract_speed` |
| 5 | `stepper_enable` | `StepperEnableImpl::get_status`, `motion/stepper_enable.cpp:172` | mod (HO-A) | `steppers` |
| 6 | `motion_report` | `PrinterMotionReport::get_status`, `motion/motion_report.cpp:92` | mod (second merge) | `last_status_` with `live_position` (Coord), `live_velocity`, `live_extruder_velocity` (motion_report.py:203-230) |
| 7 | `query_endstops` | `QueryEndstops::get_status`, `motion/query_endstops.cpp:41` | hom (HO-A) | `last_query` {name: Int}, empty before the first query |
| 8 | `gcode_move` | `GCodeMoveImpl::get_status`, `motion/gcode_move.cpp:190` | gcm (HO-A) | `speed_factor`, `speed`, `extrude_factor`, `absolute_coordinates`, `absolute_extrude`, `homing_origin`, `position`, `gcode_position` |
| 9 | `idle_timeout` | `IdleTimeout::get_status`, `motion/idle_timeout.cpp:134` | mod (HO-A) | `state`, `printing_time` |
| 10 | `system_stats` | `PrinterSysStats` (anonymous namespace), `misc/statistics.cpp:29` | sta (HO-A) | `sysload` 0.0, `cputime` 0.0, `memavail` Int 0 |
| 11 | `manual_probe` | `ManualProbe::get_status`, `motion/manual_probe.cpp:67` | hom (HO-A) | `is_active` false; `z_position`, `z_position_lower`, `z_position_upper` None |
| 12 | `toolhead` | `ToolHeadImpl::get_status` = `status_with(CartKinematics::get_status)`, `motion/toolhead.cpp:390, 393`, `motion/kinematics.cpp:100` | mva (HO-A), mvk | `homed_axes`, `axis_minimum`, `axis_maximum`, then `print_time`, `stalls`, `estimated_print_time`, `extruder`, `position`, `max_velocity`, `max_accel`, `minimum_cruise_ratio`, `square_corner_velocity` |
| 13 | `heaters` | `HeatersUnit::get_status`, `io/heaters.cpp:74` | sta (HO-A) | `available_heaters`, `available_sensors`, `available_monitors` |
| 14 | `extruder` | `PrinterExtruder::get_status`, `motion/extruder.cpp:221`; heater half `HeaterUnit::get_status`, `io/heater.cpp:72`; stepper half `ExtruderStepper::get_status`, `motion/extruder.cpp:85` | mve (HO-M), sta | `temperature`, `target`, `power`, `can_extrude`, `pressure_advance`, `smooth_time`, `motion_queue` |

- Providers that join on other configs:
  - `probe`: `PrinterProbe::get_status`, `motion/probe.cpp:433`, which forwards to `ProbeCommandHelper::get_status` (`:205`; keys `name`, `last_query`, `last_z_result`; exact from G6, D31; hom).
  - `bed_mesh`: `BedMesh::get_status`, `motion/bed_mesh.cpp:1259` (keys `profile_name`, `mesh_min`, `mesh_max`, `probed_matrix`, `mesh_matrix`, `profiles`; msh).
  - `exclude_object`: `ExcludeObject::get_status`, `motion/exclude_object.cpp:252` (keys `objects`, `excluded_objects`, `current_object`; msh).
- Hashed into `cfg`, not listed: `configfile` (`ConfigFileObject::get_status`, `printer/configfile.cpp:102`; wrt) and `fastconfig`.
- Still on the `Module` default, which throws `<class_label>.get_status: plan 3` as soon as a config holds the object and channel s is on (bodies for plan 4; 16 classes, found by grep: `has_get_status()` true and no `get_status` body):
  - `PrinterHeaterBed` (`io/heater.h:120`; Changes 47);
  - fastconfig's `ImmutablePrinterConfigStatusWrapper` (`misc/fastconfig.cpp:18`; the cfg hash calls it);
  - the three classes of `io/fan.h:58, 76, 102` (`PrinterFan`, `PrinterHeaterFan`, `ControllerFan`);
  - `PrinterOutputPin` (`io/output_pin.h:89`);
  - `Tmc2209` (`io/tmc2209.h:30`);
  - `PrinterSensorGeneric` and `TemperatureHost` (`io/temperature_sensors.h:27, 75`);
  - `PauseResume` (`misc/pause_resume.cpp:36`), `RatOS` (`misc/ratos.cpp:52`), `VirtualSd` (`misc/virtual_sdcard.h:16`), `DisplayStatus` (`misc/display_status.cpp:23`), `PrintStats` (`misc/print_stats.cpp:23`), `SaveVariables` (`misc/save_variables.h:17`);
  - `ScrewsTiltAdjust` (`stubs/screws_tilt_adjust.cpp:25`).
- `GCodeMacroObj::get_status` is the plan 4 shell `GCodeMacro.get_status` (`misc/gcode_macro.cpp:54-55`).
- `skew_correction` and `input_shaper` answer `has_get_status` false.

### The `P4Run` harness (`host/test/kc/p4/p4_testenv.h:108-183`)

Governing text: contract 9 T0.7 item 4 and Q13; Changes 21, 24, 102 (b), 105, 126 and 152.

- **Constructors.** `P4Run(cfg_text, gcode)` lists `m,k,s,e,t`. `P4Run(cfg_text, gcode, channels, rows = {})`: `s` enables the S log; `t` calls `tape.begin("p4run", sha256 of the SKR 2 dictionary, the clock)`. With `rows`, the table is `register_core_factories` plus `rows`, else `full_factory_table()`.
- **Fixed shape.** `VirtualClock(0.0)`; `Feed(5.0, {{0.0, gcode}}, 0.0)`; a poller on fd 7 with limit 60.0; `StartArgs` with `run_after_ready`, `gcode_fd` 7, `read_gcode`, `charge_clock`, `software_version "?"`, and the dictionary under `""`.
- **Members.** `run()` returns 0, or 4 with an empty `end()` and the exception text first in `diags()`; finalize runs before the return. Also `end()`, `printer()`, `s_lines()`, `tape_lines()`, `k_rows()`, `virtual_end()`, `e_rows()`, `diags()`.
- **Lifetime.** Not copyable; the destructor finalizes the Reactor first. Members may be added, never removed (Q13).
- **Differences from `run_scenario`:** the limit maps to 4 with an empty end (run note deviation 12); the return value of `Printer::run` is dropped (13); the Printer is built outside the `try` (14); neither `cost_per_command_ms` nor `probe_model` is set (the critic's gap). A change to one harness needs the same change in the other.
- **Users:** `test_run_feed.cpp`, `test_hom_g28.cpp` and `test_hom_probe_it.cpp`, through `run_testenv.h` and `hom_testenv.h`. `TestPrinter` (`p4_testenv.h:65`) is the config-phase rig.
- **Open (Changes 152):** a `ToolHead` double under channel s needs `get_print_time` and `get_commanded_pos`. `RuToolHead` (`run_testenv.h:105-106`) and `MsToolHead` (`msh_testenv.h:420-421`) have them. `MdToolHead` (`mod_testenv.h:264`), `HmToolHead` (`hom_testenv.h:340`) and `GmToolHead` (`gcm_testenv.h:200`) do not.

### Shells by plan number

Every shell throws `NotPortedError(<Class.method>, <plan>)` when reached; the plan is 4 (the rest of the runtime) or 5 (needs a live MCU), with the exceptions below. Counted on `ddd0940` with the filter of `kc-as-built-p3.md`:

```
git grep -n -E '(NotPortedError|shell_handler|shell_event|shell_timer|shell_endpoint|motion_shell_handler|motion_shell_event|motion_shell_timer)[ ]*\(' HEAD -- host/src/kc
```

then the text after `//` was dropped from each line, and the lines kept were those that still matched `(<same names>)[ ]*\([^;]*,[ ]*[345][ ]*\)` (a call whose last argument is the literal plan), counted by that digit. On `91818bf` the same pipeline prints plan 2's 96, 117 and 7 (220), so the filter is reproduced exactly. On `ddd0940` it gives **149 sites** under `host/src/kc` (the scope of `kc-as-built-p3.md`), and **170** when the scope is widened to `host/include/ph/kc` (21 more, all in `units/`). The variant that accepts any literal digit gives the same counts, so no site carries plan 0 to 2 or 6 and up. Before the strip, the only non-comment lines that carry one of the names without a literal plan are the 14 helper-definition lines (`misc/shell.h`, `motion/motion_shell.h`), the `errors.h:25` declaration, the `errors.cpp:14` constructor and the four `mcu_model.h` declarations in the `"<site>: plan N"` form. A site is a source line: a table-driven loop that passes a variable site (`io/sensor_modules.cpp:25`, `mcu/clock_file.cpp:14`, `misc/named_offsets.cpp:213`, `misc/ratos.cpp:65`, `misc/virtual_sdcard.cpp:43`, `misc/webhooks.cpp:68, 72`, `printer/module.cpp:46`) counts once and stands for several runtime shells.

| Directory | Plan 3 | Plan 4 | Plan 5 | Sites |
|---|---|---|---|---|
| `printer` (core) | 1 | 7 | 0 | 8 |
| `mcu` | 0 | 4 | 10 | 14 |
| `motion` | 4 | 12 | 6 | 22 |
| `io` | 0 | 57 | 0 | 57 |
| `misc` | 0 | 44 | 0 | 44 |
| `stubs` | 0 | 4 | 0 | 4 |
| `host/src/kc` | 5 | 128 | 16 | 149 |
| `host/include/ph/kc/units` | 20 | 1 | 0 | 21 |
| Total | 25 | 129 | 16 | 170 |

**M.2 Step 4's sentence "every `NotPortedError` site is plan 4 or 5" does not hold as counted.** None of the 96 plan 3 sites of plan 2's count is left, and no run-path shell of plan 3 work is left. But 25 lines still carry the literal plan 3, all landed by T0.7 (`c6f6684`, by `git blame`) as text the contract requires:

- **The `Module` default** (`printer/module.cpp:46`, text frozen by contract 4.2): `NotPortedError(<class_label> + ".get_status", 3)`. It is reached at run time by the 16 classes listed under the status providers above, as soon as a config holds one of them and channel s is on: the run ends `<label>.get_status: plan 3`. Contract 47 and the sta note name only `PrinterHeaterBed`. No gate scenario loads one of these sections (inferred from the G5-G7 PASS lines, not checked config by config).
- **24 declaration-rule defaults** (contract 4.11 F02 and 4.17): `units/toolhead.h` 11, `units/stepper_enable.h` 4, `units/heaters.h` 4, `units/stepper.h` 1, and the four `MotionExtruder` defaults of `motion/toolhead_impl.h:77-80`. Every production subclass overrides them (`ToolHeadImpl`, `HeaterUnit`, `HeatersUnit`, `McuStepperImpl`, `EnableTrackingImpl`, `StepperEnableImpl`, `PrinterExtruder`, `DummyExtruder`), so only plan 2's test doubles can reach them.

Renumbering them edits the frozen texts of contract 4.2 and 4.11, so it is left for a ruling (see Open items, Plan 4 Task 0 item 13). The one plan 4 site in `units/` is `TextTemplate` in `gcode_macro.h`.

Plan 5 is 16: the 9 estimated by contract 7.1, plus 3 (mva, Changes 31) plus 4 (mcu, Changes 43), as Changes 71 says. They are `mcu/clock_file.cpp:14` (the clock-timer callback) and `:37` (`SecondarySync.calibrate_clock`), `mcu/command_wrapper.cpp:52` (`CommandWrapper.send_wait_ack`) and `:66` (`QueryCommand.send`), `mcu/endstop.cpp:59, 67` (the `home_wait` and `query_endstop` live branches), `mcu/mcu_model.cpp:83, 129` (`MCU._firmware_restart`, `_firmware_restart_bridge`), `mcu/trsync.cpp:84, 145` (the `MCU_trsync.stop` and `TriggerDispatch.wait_end` live branches), `motion/input_shaper.cpp:64` (a non-zero shaper frequency), `motion/kinematics.cpp:34` (`[dual_carriage]`), `motion/stepper.cpp:112` (`MCU_stepper._query_mcu_position`) and `motion/toolhead.cpp:302, 479, 549` (the three `pause` branches).

Change from plan 2's count (`91818bf` to `ddd0940`, `host/src/kc`): 220 to 149; plan 3 96 to 5, plan 4 117 to 128, plan 5 7 to 16. By directory: `printer` gained the plan 4 sites `GCodeIO._process_data: M112 pre-check` (`gcode_io.cpp:136`), `Step::push` twice (`gcode_loop.cpp:61, 72`, D21) and `GCodeDispatch.cmd_M112` (`gcode_object.cpp:71`) and lost `_handle_disconnect`; `mcu` went from 9/6/6 to 0/4/10 (Changes 43); `motion` from 83/6/1 to 4/12/6; `io` from 1/57 to 0/57 (`TMCVirtualPinHelper.setup_pin` renumbered to plan 4); `misc` from 2/41 to 0/44; `stubs` from 1/3 to 0/4. The counts agree with the notes where a note gives one: mcu 14 (0/4/10), hom 6, mod 3, the mva lines of `toolhead.cpp`, msh 7 plan 4, sta.

Line numbers that moved after the notes were written (the notes cite the left column): `bed_mesh.cpp:246` is `:253`, `probe.cpp:191` is `:196`, `extruder.cpp:204-205` is `:209-210`, `idle_timeout.cpp:67` is `:68`.

## Gate results

Every run below is the controller's run in the `stage2-core` worktree with `--track m` (job prefix `s2-m-`), one gate at a time. From HO-B run 2 on, each run started after the build-directory cleanup of contract entry 155. The gate jobs run on their fixed nodes (contract 2.4: musl unit jobs and the noble Klipper reference on jogewindows, `kc_run` on jogelab-vm); on 2026-12-12 the owner decided to keep them there for Step 3. Times use the laptop's local clock (UTC-07:00, the zone of the commit dates). The gate prints no stage times. They are the gaps between the modification times of the stage tables `<gate>-<n>.table` in each run's job directory: `run_stage` in `kc_gate.sh` tees a stage's lines into its table, so the last write marks the stage's end. The first stage is timed from the creation of the run's `partial.notes`. The transcripts are the controller's files outside the tree: `m2s2-G<n>-ce867c9.out` and `m2s2-G<n>.out` (Step 2), `m2s2b-G<n>.out` (Step 2 reruns), `m2s3-all.out` (Step 3), plus `ctl-hob3-g5.out`, `ctl-hoc-g6.out` and `ctl-hod-g7.out` (milestones B to D).

### M.2 Step 3: all gates, `bash host/tools/kc_gate.sh all --track m`

The run started on `ddd0940` at `=== all start 12-13 00:11:50 head ddd0940`, after the node cleanup, and ended at `all rc=1 end 12-13 08:11:24` after 7 h 59 min 34 s with `GATE G7: FAIL (run)`; G7 and GCH then ran alone on the same head (below). Dates are 2026-12-13 and times are local. The run printed no per-gate wall time, so each wall time below is the gap between the previous gate's last stage-table stamp and this gate's last one (G0 from the `=== all start` line); the per-stage values are in `### Stage times`. The nine PASS lines of this step are G0 to G6 from the all run, plus G7 and GCH from the individual runs on the same head (the controller's ruling, paragraph below).

- `GATE G0: PASS` (2026-12-13, 00:11:50 to 01:58:42, 1 h 46 min 52 s). Stage 1 printed `inputs manifest: ok (906 keys checked, 0 unchecked) [ok]`, `inputs refs.sha256 holds 74 scenario keys [ok]`, `inputs kc_scn list: 74 scenario ids [ok]`.
- `GATE G1: PASS` (2026-12-13, 01:58:42 to 03:33:13, 1 h 34 min 31 s). The `kc_p1_tests` unit lines of stage 2: `unit pynum_ 34 passed`, `unit libm_ 6 passed`, `unit pyvlq_ 9 passed`, `unit dict_ 10 passed`, `unit cmdenc_ 9 passed`, `unit mcusink_ 7 passed`, `unit sha256_ 3 passed`, `unit numstream_ 14 passed`, each `, 0 failed, 0 skipped [ok]`; the aarch64 stage printed `aarch64 libm_ 6 passed` and `aarch64 pynum_ 34 passed`, and stage 5 `g1 recorded 74 scenario files, 210147 records`. The other `kc_p1_tests` groups (chanm 13, chelper 12, digest 12, replay 13, shim 10) are run by G2 (below).
- `GATE G2: PASS` (2026-12-13, 03:33:13 to 04:58:37, 1 h 25 min 24 s). `g2 replay M-class tapes compared 40 (minimum 20) [ok]`; the replay unit lines `replay_ 13`, `chelper_ 12`, `shim_ 10`, `digest_ 12`, `chanm_ 13` passed, 0 failed, 0 skipped, and the same five again under the sanitizers; the six `g2 twin` lines each read `20 x 'twin_cmp: 2500 cases equal'`.
- `GATE G3: PASS` (2026-12-13, 04:58:37 to 05:20:05, 21 min 28 s). `unit jogewindows 67 passed, 0 failed, 0 skipped [ok]` (the same on `jogelab-vm` and `macstudio`), `san jogewindows unit 67 passed, 0 failed, 0 skipped [ok]`.
- `GATE G4: PASS` (2026-12-13, 05:20:05 to 05:53:30, 33 min 25 s). `g4 compare: 74 of 74 scenarios equal [ok]`; `g4 labels: 235 reference labels, all in the table [ok]`; `g4 unit total: 337 tests in five groups [ok]`, `g4 san unit: 337 passed, 0 failed, 0 skipped [ok]`.
- `GATE G5: PASS` (2026-12-13, 05:53:30 to 06:48:34, 55 min 4 s). `g5 unit total: 417 tests in 10 groups [ok]`, `g5 pi: 41 private homes built [ok]`, `g5 compare: 40 of 40 scenarios equal [ok]`, `g5 compare k: 40 of 40 scenarios equal on K [info]`, `g5 fuzz compare: 1000 of 1000 programs equal [ok]`, `g5 san unit: 577 passed, 0 failed, 0 skipped [ok]`, san runs m01, m17 and m33.
- `GATE G6: PASS` (2026-12-13, 06:48:34 to 07:42:34, 54 min). `g6 unit total: 490 tests in 11 groups [ok]`, `g6 pi: 10 private homes built [ok]`, `g6 compare: 10 of 10 scenarios equal [ok]`, `g6 compare k: 10 of 10 scenarios equal on K [info]`, `g6 san unit: 577 passed, 0 failed, 0 skipped [ok]`.
- `GATE G7: FAIL (run)` in the all run (2026-12-13, 07:42:34 to 08:11:24; stages 1 to 4 `[ok]`, including `g7 unit total: 577 tests in 12 groups [ok]` and `g7 pi: 12 private homes built [ok]`; stage 5 printed `job s2-m-g7-run: exit 1 [FAIL: job s2-m-g7-run exit 1]`): an environment failure, see the paragraph below. Alone on the same head (`bash host/tools/kc_gate.sh G7 --track m`, 08:27:38 to 09:26:41, 59 min 3 s): `GATE G7: PASS`, with `g7 compare: 12 of 12 scenarios equal [ok]`, `g7 compare k: 12 of 12 scenarios equal on K [info]`, `g7 fuzz compare: 1000 of 1000 programs equal [ok]`, `g7 san unit: 577 passed, 0 failed, 0 skipped [ok]`, san runs p03 and p09, and `G7 rc=0 end 12-13 09:26:41`.
- `GATE GCH: PASS` alone on the same head (`bash host/tools/kc_gate.sh GCH --track m`, 2026-12-13, 09:26:45 to 10:13:13, 46 min 28 s). The handled `GATE GCH: FAIL (qemu)` case did not arise: `qemu version QEMU emulator version 9.2.2 (esp_develop_9.2.2_20261109) ssi_psram is_octal size_mbytes [ok]`, `qemu ldd missing=<none> [ok]`, `qemu smoke KC_PROBE add=69382 mul=78470 [ok]`; `pc tapes 74 of 74 packed, 74 x86-64 == aarch64 lines (plus the D2 packs) [ok]`; `gch qemu set: w1,m01,m02,m03,m04,m05 [ok]`; the eleven Xtensa runs (d2_0 to d2_4, w1, m01 to m05) each ended `qemu rc=0`, and each of the eleven `identity` lines reads `D_pay D_full D_batch D_ret equal [ok]`. Soft-double bit-exactness on Xtensa is shown.
- All run: started 12-13 00:11:50, ended 12-13 08:11:24 (7 h 59 min 34 s), last line `all rc=1 end 12-13 08:11:24`. No partial note, no exit 77 and no skipped test in any of the three outputs; the only `[FAIL` lines are the two of the G7 run job (`job s2-m-g7-run: exit 1`, `g7 run`). The seven `paths head` lines of the all run, and the one each of the G7 and GCH runs, read `paths head ddd09402e18ca549e5eb65a28743bf4e12e0f433 [ok]`, and each gate printed `old ctest skipped 0 [ok]`.
- Per-gate wall times (table stamps): G0 1 h 46 min 52 s, G1 1 h 34 min 31 s, G2 1 h 25 min 24 s, G3 21 min 28 s, G4 33 min 25 s, G5 55 min 4 s, G6 54 min, G7 (all run, failed at stage 5) 28 min 50 s, G7 alone 59 min 3 s, GCH 46 min 28 s.
- The md5 of the `kc_cmp`, `g<n> run <id>` and `g<n> compare <id>` lines (filter `grep -E "^(kc_cmp|g<n> run [a-z]+[0-9]|g<n> compare [a-z]+[0-9])"`, then `md5sum`) is equal to the `bfcce46` run of the same gate: G5 `3ad280bc1b52` (342 lines, from the G5 section of the all run), G6 `bc1e3dd69364` (118 lines, from the G6 section) and G7 `8e948478d48d` (118 lines, from the individual G7 run); the per-scenario tables are unchanged. Every gate printed `old compile-commands: 364 kc commands [ok]` (G0 to G6 in the all run, then G7 and GCH).
- After Step 3 (the controller's checks): `bash host/tools/kc_check_paths.sh` ended `kc_check_paths: ok (10 checks, 1 stubs)`, `git status --short` showed a clean tree (no untracked `ref/`, `tape/`, `golden/` or `out/` files), and `bash host/tools/kc_gate.sh all --track m --dry-run` counts `=== stage ` 83 and `=== gate ` 9.

The all run failed once, and the failure was in the environment, not in the code. The `g7 run` job `s2-m-g7-run` exited 1 with `cp: ... No space left on device` on `jogelab-vm`: the VM's 30 GB root file system had filled with 40 build directories left by the run's own jobs, and Slurm then drained the node (`SlurmdSpoolDir is full`). The controller removed the stale build directories (contract entry 155 clean-up: 31 directories on `jogelab-vm`, free space 0 to 20 GB, and 25 on `jogewindows`) and resumed the node with the owner's go-ahead (it drained once more while the clean-up job started and was resumed a second time). G7 and GCH were then run alone on the same head `ddd0940` and both printed PASS. The controller's ruling (ledger): the nine PASS lines of Step 3 are G0 to G6 from the all run and G7 and GCH from the individual runs on the same head.
- Expected stage counts, counted from the text of the `KC_STAGES_*` tables in `host/tools/kc_gate/lib.sh` at HEAD (no run): G0 10, G1 9, G2 7, G3 8, G4 11, G5 11, G6 9, G7 10, GCH 8. That is 83 stages in 9 gates. The last measured dry run printed 83 and 9; it was taken on the final-review gate fix `af63f70` (2026-12-11; gate note `Gate fixes after the note` 3), after gate fix 2 `a18e45a` (2026-12-10) had printed the same.
- Step 5's `--only <paths>` reruns run on the commit that adds this document, so they cannot appear in it. They are recorded in the ledger.

### M.2 Step 2: G5, G6 and G7 one at a time (`bash host/tools/kc_gate.sh G<n> --track m`)

**On the final merge `ce867c9`** (`kc: merge gate (plan 3)`: all fourteen tips merged, before the final-review fixes), 2026-12-11. Each gate exited 0 with no `[FAIL` line and no partial note:

- G5, 00:00:35 to 01:22:35, `GATE G5: PASS`. Lines: `g5 unit total: 387 tests in 10 groups [ok]`, `g5 pi: 41 private homes built [ok]`, `g5 ckpt: m21 tape and M classes equal [ok]`, `g5 compare: 40 of 40 scenarios equal [ok]`, `g5 compare k: 40 of 40 scenarios equal on K [info]`, `g5 fuzz compare: 1000 of 1000 programs equal [ok]`, `g5 san unit: 535 passed, 0 failed, 0 skipped [ok]`, `paths head ce867c9265107bb031393edde6414a53a1e4e0e4 [ok]`.
- G6, 01:22:39 to 03:57:35, `GATE G6: PASS`. Lines: `g6 unit total: 456 tests in 11 groups [ok]`, `g6 compare: 10 of 10 scenarios equal [ok]`, `g6 compare k: 10 of 10 scenarios equal on K [info]`, `g6 san unit: 535 passed, 0 failed, 0 skipped [ok]`. The build stage took 6997 s. The cluster was shared with the fix wave's unit jobs, and jogewindows was "Not responding" in Slurm from about 01:30 to 03:20.
- G7, 03:57:43 to 04:32:50, `GATE G7: PASS`. Lines: `g7 unit total: 535 tests in 12 groups [ok]`, `g7 compare: 12 of 12 scenarios equal [ok]`, `g7 compare k: 12 of 12 scenarios equal on K [info]`, `g7 fuzz compare: 1000 of 1000 programs equal [ok]`, `g7 san unit: 535 passed, 0 failed, 0 skipped [ok]`.
- These runs close the final review critic's gap that the G5 and G6 merged-tree verdicts (`ebe09ff`, `db3bd5d`) were taken before the msh merge.

**On the fixed tree `bfcce46`**, 2026-12-12. This tree adds the ten final-review fix and residual merges `c0fbcb9` to `bba1218` and contract entry 158. All three gates ended `FAIL (sanitizers)`, and nothing else failed:

- G5, 19:10:17 to 20:57:36. The first 15 minutes went to `kc_gate.sh`'s own pre-step, which removes old `/shared` source copies; the gate's jobs started at 19:24:58. Every line through stage 8 printed `[ok]`:
  - `g5 unit total: 417 tests in 10 groups [ok]`: p4t0 2, p4run 76, p4wrt 41, p4mva 62, p4mvk 25, p4mve 36, p4gcm 43, p4mod 71, p4mcu 34, p4sta 27.
  - pi 41, ckpt m21, 40 run lines.
  - `g5 compare: 40 of 40 scenarios equal [ok]` and `g5 compare k: 40 of 40 scenarios equal on K [info]`.
  - `g5 fuzz reference: 1000 programs, 0 failed [ok]`, `g5 fuzz determinism: 20 programs rerun, equal on m t s [ok]`, `g5 fuzz run: 1000 programs [ok]`, `g5 fuzz compare: 1000 of 1000 programs equal [ok]`.

  Then came `job s2-m-g5-san: exit 1 [FAIL: job s2-m-g5-san exit 1]` and `GATE G5: FAIL (sanitizers)`.
- G6, 20:57:41 to 21:46:54. Every line through stage 6 printed `[ok]`: `g6 unit total: 490 tests in 11 groups [ok]` (the G5 groups plus p4hom 73), pi 10, run h01 to h10, `g6 compare: 10 of 10 scenarios equal [ok]` and `g6 compare k: 10 of 10 scenarios equal on K [info]`. The gate then printed `GATE G6: FAIL (sanitizers)`.
- G7, 21:46:57 to 23:18:25. Every line through stage 7 printed `[ok]`:
  - `g7 unit total: 577 tests in 12 groups [ok]` (the G6 groups plus p4msh 87), pi 12, run p01 to p12.
  - `g7 compare: 12 of 12 scenarios equal [ok]` and `g7 compare k: 12 of 12 scenarios equal on K [info]`.
  - `g7 fuzz reference: 1000 programs, 1000 homes, 0 failed [ok]`, determinism 20, fuzz run 1000, `g7 fuzz compare: 1000 of 1000 programs equal [ok]`.

  The gate then printed `GATE G7: FAIL (sanitizers)`.
- The three san jobs failed for one cause. The sanitizer build of the whole `kc_p4_tests` printed `577 passed, 0 failed, 0 skipped`, then LeakSanitizer printed `SUMMARY: AddressSanitizer: 64 byte(s) leaked in 2 allocation(s).`. No runtime-error line appeared.
  - Both allocations came from the new mve final-review test `p4mve_cmd_pa_nan_prints_unsigned` (`d9b4729`).
  - The vendored `third_party/klipper_chelper/kin_extruder.c:151-155` list_dels `pa_params` entries without freeing them. This is upstream Klipper `2817b348` behaviour, and it has no effect on any channel.
- Ruling (ledger): fix the test, not the frozen, keyed C.
  - `4bd2f1b`: the test gets its own `[extruder]` with `pressure_advance: 0`, then sends `SMOOTH_TIME=-nan`, then `ADVANCE=-nan`. RED was Slurm 20988 (64 bytes leaked). GREEN was Slurm 20992 (577 passed, no sanitizer line).
  - `85f8248` updates the note.
  - Both were merged as `ddd0940` `kc: merge mve (leak-test fix)`. The diff `bfcce46..ddd0940` changes only `test_mve_cmd.cpp` and the mve note.
  - The upstream leak and the hang on a NaN smooth time go to Open items.

**Reruns on `ddd0940`**, following Step 2's FAIL rule (rerun every stage from sanitizers on), 2026-12-12 to 2026-12-13. Each exited 0 with no `[FAIL` and ended `gate: stages <list> done (partial run, no verdict)`:

- `G5 --only 9,10,11`, 23:19:31 to 23:44:50:
  - `g5 san unit: 577 passed, 0 failed, 0 skipped [ok]`, `g5 san run m01 [ok]`, `g5 san run m17 [ok]`, `g5 san run m33 [ok]`.
  - `paths kc_check_paths: ok (10 checks, 1 stubs) [ok]`, `paths clean tree [ok]`, `paths head ddd09402e18ca549e5eb65a28743bf4e12e0f433 [ok]`, `paths numerics_lint [ok]`.
  - the ten old lines (the nine listed in "Lines every merged-tree run printed" and `old compile-commands: 364 kc commands [ok]`).
- `G6 --only 7,8,9`, 23:44:50 to 23:58:07: `g6 san unit: 577 passed, 0 failed, 0 skipped [ok]`, `g6 san run h01 [ok]`, `g6 san run h07 [ok]`; the same paths and old lines.
- `G7 --only 8,9,10`, 23:58:07 to 00:11:30: `g7 san unit: 577 passed, 0 failed, 0 skipped [ok]`, `g7 san run p03 [ok]`, `g7 san run p09 [ok]`; the same paths and old lines.
- These reruns complete Step 2 on the fixed tree. The full verdicts on `ddd0940`, with no partial note, are Step 3's.

### Lines every merged-tree run printed

Seven full runs are compared here: the milestone run of each gate (B, C and D), the `ce867c9` run (Step 2) and the Step 3 run on `ddd0940` (G5 and G6 from the all run, G7 from the individual run). The `bfcce46` runs stopped at sanitizers but match up to that stage. Within each gate, the lines that describe a scenario are byte-identical across the runs that reached them (milestone, `ce867c9`, `bfcce46`, and Step 3). That covers every `g<n> run <id>` line, every `kc_cmp` line and every `g<n> compare <id>` line. The check: one md5 per run over those lines, and the hashes agree within each gate. For Step 3 the three hashes equal the `bfcce46` ones: G5 `3ad280bc1b52`, G6 `bc1e3dd69364`, G7 `8e948478d48d`. The run list of the old lines below gains Step 3: it ran the old stage in G0 to G6 (all run) and again in the individual G7 and GCH runs.

- G5:
  - Inputs: `g5 inputs: 74 scenarios [ok]`, `g5 inputs: refs.sha256 holds 74 scenario keys [ok]`, `g5 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]`, `g5 inputs: 74 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]`, `g5 inputs: fuzz moves: 1000 seeds, generator deterministic [ok]`, `g5 inputs: fuzz moves: 0 dropped seeds match the pin [ok]`.
  - Build: `g5 build musl: kc_p4_tests [ok]`, `g5 build glibc: kc_run [ok]`.
  - `g5 pi: 41 private homes built [ok]`.
  - ckpt: `g5 ckpt: m21 ran, end=eof_restart, t=126 rows [ok]` and `g5 ckpt: m21 tape and M classes equal [ok]`.
  - Run m01 to m40: 35 end `eof_restart`, and 5 end `error_exit` (m20, m24, m25, m26, m27).
  - Compare: the canary line `g5 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]`, and 40 verdicts `kc_cmp: PASS channels=m,t,s classes=<...> s-objects=toolhead,gcode_move,extruder`.
  - San runs: m01, m17 and m33.
- G6:
  - Inputs: the four inputs lines without a fuzz line.
  - `g6 pi: 10 private homes built [ok]`.
  - Run h01 to h10: h06 and h10 end `error_exit` as designed; the other eight end `eof_restart`.
  - Compare: `s-objects` adds `query_endstops` for h01 to h06, and `query_endstops,probe` for h07 to h10. The classes include T1, T2, T4, T5, T7 and T8.
  - San runs: h01 and h07.
- G7:
  - Inputs: `g7 inputs: fuzz surf: 1000 seeds, generator deterministic [ok]` and `g7 inputs: fuzz surf: 0 dropped seeds match the pin [ok]`.
  - `g7 pi: 12 private homes built [ok]`.
  - Run p01 to p12: all end `eof_restart`.
  - Compare: `s-objects` adds `bed_mesh`. p01 also adds `probe`, p09 adds `cfg` and p12 adds `exclude_object`. The classes are C, S, D12, D13 and D14; p01 has only C, S and D14.
  - San runs: p03 and p09.
- `old` lines, identical in every run and rerun that reached the old stage (the `bfcce46` runs stopped at sanitizers): `old ctest 100% tests passed [ok]`, `old ctest skipped 0 [ok]`, `old ctest total 9 [ok]`, `old ph_tests passed 35839 >= 35839, failed 0 [ok]`, `old gcode_rt_tests passed 8750 >= 8750, failed 0 [ok]`, `old ratos_diff match 936 >= 936, mismatch 0 [ok]`, `old gcode_rt_diff match 106 >= 106, mismatch 0 [ok]`, `old cfg_tests passed 34169 >= 34169, failed 0 [ok]`, `old nm ph::kc none [ok]`.
- The `old compile-commands` line is the one that changed. It read 341 kc commands at `ebe09ff`, 354 at `db3bd5d`, and 364 at `a066c9a`, `ce867c9` and `ddd0940`. Plan 2 ended with 249.
- `paths` lines: `paths kc_check_paths: ok (10 checks, 1 stubs) [ok]`, `paths clean tree [ok]`, `paths head <the run's full sha> [ok]`, `paths numerics_lint [ok]`.

### Per-scenario counts of the compare stage

These are the row counts of each `kc_cmp` block, written `a/b` with `a = b` in every case, so one number is shown. They come from the `bfcce46` runs and are identical in every merged-tree run. `t` counts the lines of `t.tape.jsonl` including its header line 0 (`rules.py:238`). The run line's `t=` counts tape rows only (`chan_t.h:112`), so `kc_cmp t` is always one higher: m21 prints `t=126` on its run line and `t 127/127` in its compare block.

Totals of the rows compared:

| Gate | Scenarios | t rows | m rows | s rows |
|---|---|---|---|---|
| G5 | 40 | 10565 | 5790 | 549 |
| G6 | 10 | 77307 | 10169 | 104 |
| G7 | 12 | 5070 | 6262 | 325 |

G5 (s-objects `toolhead,gcode_move,extruder`):

| id | end | t | m (per class) | s |
|---|---|---|---|---|
| m01 | eof_restart | 183 | 38 (C=21, S=15, D10=2) | 4 |
| m02 | eof_restart | 173 | 65 (C=21, S=40, D10=2, D11=2) | 4 |
| m03 | eof_restart | 173 | 45 (C=21, S=22, D12=2) | 4 |
| m04 | eof_restart | 184 | 39 (C=21, S=16, D15=2) | 5 |
| m05 | eof_restart | 167 | 81 (C=21, S=54, D10=2, D11=2, D15=2) | 5 |
| m06 | eof_restart | 195 | 76 (C=21, S=53, D12=2) | 5 |
| m07 | eof_restart | 166 | 64 (C=21, S=41, D15=2) | 6 |
| m08 | eof_restart | 167 | 104 (C=21, S=77, D10=2, D11=2, D15=2) | 5 |
| m09 | eof_restart | 207 | 85 (C=21, S=60, D10=2, D11=2) | 6 |
| m10 | eof_restart | 198 | 77 (C=21, S=52, D10=2, D11=2) | 6 |
| m11 | eof_restart | 227 | 138 (C=21, S=113, D10=2, D11=2) | 8 |
| m12 | eof_restart | 634 | 2432 (C=21, S=2407, D10=2, D11=2) | 203 |
| m13 | eof_restart | 223 | 76 (C=21, S=53, D10=2) | 11 |
| m14 | eof_restart | 193 | 153 (C=21, S=128, D10=2, D11=2) | 11 |
| m15 | eof_restart | 208 | 157 (C=21, S=130, D10=2, D11=2, D15=2) | 13 |
| m16 | eof_restart | 213 | 139 (C=21, S=112, D10=2, D11=2, D15=2) | 16 |
| m17 | eof_restart | 210 | 171 (C=21, S=144, D10=2, D11=2, D15=2) | 18 |
| m18 | eof_restart | 173 | 103 (C=21, S=76, D10=2, D11=2, D12=2) | 4 |
| m19 | eof_restart | 275 | 84 (C=21, S=59, D10=2, D11=2) | 5 |
| m20 | error_exit | 131 | 30 (C=21, S=8, D10=1) | 5 |
| m21 | eof_restart | 127 | 21 (C=21) | 2 |
| m22 | eof_restart | 180 | 98 (C=21, S=73, D10=2, D15=2) | 8 |
| m23 | eof_restart | 175 | 58 (C=21, S=35, D15=2) | 5 |
| m24 | error_exit | 117 | 21 (C=21) | 4 |
| m25 | error_exit | 121 | 21 (C=21) | 8 |
| m26 | error_exit | 119 | 21 (C=21) | 6 |
| m27 | error_exit | 124 | 21 (C=21) | 11 |
| m28 | eof_restart | 199 | 117 (C=21, S=92, D10=2, D15=2) | 25 |
| m29 | eof_restart | 178 | 63 (C=21, S=38, D10=2, D11=2) | 8 |
| m30 | eof_restart | 180 | 96 (C=21, S=69, D10=2, D11=2, D12=2) | 8 |
| m31 | eof_restart | 249 | 83 (C=21, S=60, D10=2) | 15 |
| m32 | eof_restart | 191 | 38 (C=21, S=15, D10=2) | 14 |
| m33 | eof_restart | 440 | 121 (C=21, S=92, D10=2, D11=2, D12=2, D15=2) | 9 |
| m34 | eof_restart | 2370 | 145 (C=21, S=120, D10=2, D12=2) | 6 |
| m35 | eof_restart | 327 | 54 (C=21, S=27, D10=6) | 12 |
| m36 | eof_restart | 227 | 129 (C=21, S=104, D10=2, D15=2) | 12 |
| m37 | eof_restart | 262 | 177 (C=21, S=152, D10=2, D15=2) | 14 |
| m38 | eof_restart | 236 | 50 (C=21, S=27, D10=2) | 9 |
| m39 | eof_restart | 222 | 190 (C=21, S=165, D10=2, D11=2) | 13 |
| m40 | eof_restart | 221 | 109 (C=21, S=84, D10=2, D15=2) | 16 |

G6 (s-objects `toolhead,gcode_move,extruder,query_endstops`, plus `probe` for h07 to h10):

| id | end | t | m (per class) | s |
|---|---|---|---|---|
| h01 | eof_restart | 8500 | 1111 (C=21, S=1054, T2=10, T5=10, T8=10, D10=2, D11=2, D12=2) | 7 |
| h02 | eof_restart | 16669 | 2120 (C=21, S=2033, T2=30, T5=10, T8=20, D10=2, D11=2, D12=2) | 8 |
| h03 | eof_restart | 8515 | 1094 (C=21, S=1037, T2=10, T5=10, T8=10, D10=2, D11=2, D12=2) | 7 |
| h04 | eof_restart | 2992 | 342 (C=21, S=302, T2=5, T5=10, D10=2, D11=2) | 3 |
| h05 | eof_restart | 8386 | 1086 (C=21, S=1034, T2=10, T5=5, T8=10, D10=2, D11=2, D12=2) | 5 |
| h06 | error_exit | 1656 | 194 (C=21, S=162, T2=10, D10=1) | 3 |
| h07 | eof_restart | 9194 | 1292 (C=21, S=1215, T1=30, T4=10, T7=10, D10=2, D11=2, D12=2) | 20 |
| h08 | eof_restart | 11164 | 1797 (C=21, S=1675, T1=75, T4=10, T7=10, D10=2, D11=2, D12=2) | 35 |
| h09 | eof_restart | 7156 | 766 (C=21, S=728, T1=15, D12=2) | 10 |
| h10 | error_exit | 3075 | 367 (C=21, S=324, T4=10, T7=10, D10=1, D11=1) | 6 |

G7 (s-objects `toolhead,gcode_move,extruder,bed_mesh`, plus `probe` for p01, `cfg` for p09 and `exclude_object` for p12):

| id | end | t | m (per class) | s |
|---|---|---|---|---|
| p01 | eof_restart | 174 | 56 (C=23, S=31, D14=2) | 5 |
| p02 | eof_restart | 374 | 437 (C=23, S=408, D12=2, D13=2, D14=2) | 26 |
| p03 | eof_restart | 430 | 478 (C=23, S=449, D12=2, D13=2, D14=2) | 27 |
| p04 | eof_restart | 387 | 416 (C=23, S=387, D12=2, D13=2, D14=2) | 28 |
| p05 | eof_restart | 404 | 490 (C=23, S=461, D12=2, D13=2, D14=2) | 27 |
| p06 | eof_restart | 510 | 683 (C=23, S=654, D12=2, D13=2, D14=2) | 27 |
| p07 | eof_restart | 397 | 610 (C=23, S=581, D12=2, D13=2, D14=2) | 29 |
| p08 | eof_restart | 686 | 1016 (C=23, S=987, D12=2, D13=2, D14=2) | 28 |
| p09 | eof_restart | 330 | 340 (C=23, S=311, D12=2, D13=2, D14=2) | 32 |
| p10 | eof_restart | 517 | 578 (C=23, S=549, D12=2, D13=2, D14=2) | 28 |
| p11 | eof_restart | 415 | 620 (C=23, S=591, D12=2, D13=2, D14=2) | 26 |
| p12 | eof_restart | 446 | 538 (C=23, S=509, D12=2, D13=2, D14=2) | 42 |

### Fuzz counts

- G5, family moves (`fm`), the same in every G5 merged-tree run that finished its fuzz stage (`ebe09ff`, `ce867c9`, `bfcce46`):
  - `g5 inputs: fuzz moves: 1000 seeds, generator deterministic [ok]`, `g5 inputs: fuzz moves: 0 dropped seeds match the pin [ok]`.
  - `g5 fuzz reference: 1000 programs, 0 failed [ok]`, `g5 fuzz determinism: 20 programs rerun, equal on m t s [ok]`, `g5 fuzz run: 1000 programs [ok]`, `g5 fuzz compare: 1000 of 1000 programs equal [ok]`.
- G7, family surf (`fs`), the same in every G7 merged-tree run (`a066c9a`, `ce867c9`, `bfcce46`):
  - `g7 inputs: fuzz surf: 1000 seeds, generator deterministic [ok]`, `g7 inputs: fuzz surf: 0 dropped seeds match the pin [ok]`.
  - `g7 fuzz reference: 1000 programs, 1000 homes, 0 failed [ok]`, `g7 fuzz determinism: 20 programs rerun, equal on m t s [ok]`, `g7 fuzz run: 1000 programs [ok]`, `g7 fuzz compare: 1000 of 1000 programs equal [ok]`.
- Total on the merged tree: 3000 G5 programs and 3000 G7 programs were judged equal in the three passing compares of each gate. The one fuzz-compare FAIL on the merged tree was HO-B run 2 (see Merged-tree milestones), the plan 1 M-writer defect. HO-B run 1 (`02cde67`) also ended `GATE G5: FAIL (fuzz)`, but from the full-disk environment failure of job `s2-m-g5-fzrun1` (`mkdir: No space left on device`; L:242), before its fuzz compare ran.
- Step 3 (`ddd0940`): `g5 fuzz reference: 1000 programs, 0 failed [ok]`, `g5 fuzz determinism: 20 programs rerun, equal on m t s [ok]`, `g5 fuzz run: 1000 programs [ok]`, `g5 fuzz compare: 1000 of 1000 programs equal [ok]` (all run, G5); `g7 fuzz reference: 1000 programs, 1000 homes, 0 failed [ok]`, `g7 fuzz determinism: 20 programs rerun, equal on m t s [ok]`, `g7 fuzz run: 1000 programs [ok]`, `g7 fuzz compare: 1000 of 1000 programs equal [ok]` (the individual G7 run; the all run failed before its fuzz stage). The seed lines (`g5 inputs: fuzz moves: 1000 seeds, ...`, `g7 inputs: fuzz surf: 1000 seeds, ...`, 0 dropped seeds) are the same as in the other runs. Step 3 adds 1000 G5 and 1000 G7 programs judged equal.

### K summary lines (informational, contract D32: they never decide)

- `g5 compare k: 40 of 40 scenarios equal on K [info]`: HO-B runs 1, 2 and 3, `ce867c9`, `bfcce46`.
- `g6 compare k: 10 of 10 scenarios equal on K [info]`: HO-C `db3bd5d`, `ce867c9`, `bfcce46`.
- `g7 compare k: 12 of 12 scenarios equal on K [info]`: HO-D `a066c9a`, `ce867c9`, `bfcce46`.
- D32 leaves to the gate track whether to gate K, once full runs show how many scenarios differ on K. Every merged-tree run so far shows 0 K differences.
- Step 3 (`ddd0940`): `g5 compare k: 40 of 40 scenarios equal on K [info]` and `g6 compare k: 10 of 10 scenarios equal on K [info]` (all run), `g7 compare k: 12 of 12 scenarios equal on K [info]` (individual G7 run); 0 K differences again.

### Stage times (seconds; from the stage-table stamps, not printed by the gate)

G5 (stages inputs, build, unit, pi, ckpt, run, compare, fuzz, sanitizers, paths, old):

| Run | Tree | Window | inputs | build | unit | pi | ckpt | run | compare | fuzz | san | paths | old | Wall |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| HO-B run 3 | `ebe09ff` | 12-10 14:45:39 to 15:34:59 | 21 | 111 | 106 | 17 | 98 | 92 | 53 | 758 | 1000 | 61 | 643 | 2960 (49 min 20 s) |
| Step 2 | `ce867c9` | 12-11 00:00:39 to 01:22:35 | 21 | 591 | 421 | 9 | 444 | 440 | 53 | 1732 | 1092 | 28 | 85 | 4916 (1 h 21 min 56 s) |
| Step 2 | `bfcce46` | 12-12 19:24:58 to 20:57:36 | 75 | 845 | 548 | 37 | 611 | 576 | 38 | 2180 | 648 (FAIL) | - | - | 5558 (1 h 32 min 38 s), plus 881 s of pre-step from 19:10:17 |
| Step 2 rerun | `ddd0940` | 12-12 23:19:36 to 23:44:50 | - | - | - | - | - | - | - | - | 880 | 163 | 471 | 1514 |

G6 (stages inputs, build, unit, pi, run, compare, sanitizers, paths, old):

| Run | Tree | Window | inputs | build | unit | pi | run | compare | san | paths | old | Wall |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| HO-C | `db3bd5d` | 12-10 17:05:02 to 18:00:28 | 58 | 609 | 451 | 35 | 428 | 46 | 1051 | 27 | 621 | 3326 (55 min 26 s) |
| Step 2 | `ce867c9` | 12-11 01:23:11 to 03:57:35 | 21 | 6997 | 462 | 8 | 471 | 23 | 1156 | 45 | 81 | 9264 (2 h 34 min 24 s) |
| Step 2 | `bfcce46` | 12-12 20:57:44 to 21:46:54 | 95 | 872 | 608 | 48 | 603 | 54 | 670 (FAIL) | - | - | 2950 (49 min 10 s) |
| Step 2 rerun | `ddd0940` | 12-12 23:44:55 to 23:58:07 | - | - | - | - | - | - | 698 | 34 | 60 | 792 |

G7 (stages inputs, build, unit, pi, run, compare, fuzz, sanitizers, paths, old):

| Run | Tree | Window | inputs | build | unit | pi | run | compare | fuzz | san | paths | old | Wall |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| HO-D | `a066c9a` | 12-10 22:17:27 to 23:42:47 | 61 | 603 | 444 | 34 | 432 | 47 | 1757 | 1069 | 27 | 646 | 5120 (1 h 25 min 20 s) |
| Step 2 | `ce867c9` | 12-11 03:58:53 to 04:32:50 | 20 | 157 | 155 | 9 | 178 | 26 | 928 | 442 | 30 | 92 | 2037 (33 min 57 s) |
| Step 2 | `bfcce46` | 12-12 21:47:01 to 23:18:25 | 98 | 840 | 590 | 52 | 619 | 44 | 2569 | 672 (FAIL) | - | - | 5484 (1 h 31 min 24 s) |
| Step 2 rerun | `ddd0940` | 12-12 23:58:11 to 12-13 00:11:30 | - | - | - | - | - | - | - | 700 | 40 | 59 | 799 |

The times depend on the cluster's load: the fuzz stage took 758 to 2180 s in G5 and 928 to 2569 s in G7. The build stage took 111 s with warm caches and 6997 s in the `ce867c9` G6 run, while the cluster was shared and jogewindows had stalled.

Step 3 on `ddd0940` (2026-12-13, same method; stage 1 counts from the run start for G0 and from the previous gate's last stamp for the others):

- G0 (inputs, selftest, virtual, real, roundtrip, rounding, sensitivity, manifest, paths, old): 78, 1016, 2205, 2534, 27, 52, 351, 67, 23, 59; wall 6412 s (1 h 46 min 52 s).
- G1 (build, unit, vectors, sweep, recorded, aarch64, lint, paths, old): 377, 29, 99, 1556, 1287, 1793, 28, 26, 476; wall 5671 s.
- G2 (build, replay, twin, lto, aarch64, paths, old): 437, 1346, 1295, 237, 1716, 27, 66; wall 5124 s.
- G3 (build, unit, python, cpp, sanitizers, crosscheck, paths, old): 280, 56, 206, 345, 286, 30, 22, 63; wall 1288 s.
- G4 (inputs, build, unit, pi, run, compare, labels, thermistor, sanitizers, paths, old): 73, 302, 301, 46, 309, 47, 33, 60, 753, 21, 60; wall 2005 s.
- GCH (qemu, pc, image, run, identity, opcounts, paths, old; individual run): 23, 2175, 143, 186, 8, 150, 24, 79; wall 2788 s (46 min 28 s).

| Gate | Tree | Window | inputs | build | unit | pi | ckpt | run | compare | fuzz | san | paths | old | Wall |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| G5 Step 3 | `ddd0940` | 12-13 05:53:30 to 06:48:34 | 21 | 311 | 281 | 11 | 319 | 314 | 18 | 1140 | 805 | 25 | 59 | 3304 (55 min 4 s) |

| Gate | Tree | Window | inputs | build | unit | pi | run | compare | san | paths | old | Wall |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| G6 Step 3 | `ddd0940` | 12-13 06:48:34 to 07:42:34 | 22 | 765 | 503 | 9 | 561 | 21 | 1279 | 21 | 59 | 3240 (54 min) |

| Gate | Tree | Window | inputs | build | unit | pi | run | compare | fuzz | san | paths | old | Wall |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| G7 Step 3, all run | `ddd0940` | 12-13 07:42:34 to 08:11:24 | 22 | 757 | 547 | 9 | 395 (FAIL, disk full) | - | - | - | - | - | 1730 (28 min 50 s) |
| G7 Step 3, alone | `ddd0940` | 12-13 08:27:38 to 09:26:41 | 19 | 35 | 36 | 4 | 118 | 11 | 1959 | 1281 | 21 | 59 | 3543 (59 min 3 s) |

The G7 run in the all run ended at 395 s because of the full disk; the individual G7 run had warm caches (build 35 s).

### Unit counts at HEAD (`ddd0940`)

These are KC_TEST names counted in the text, with the filter `grep -rhoE '^\s*KC_TEST\s*\(\s*[A-Za-z0-9_]+' host/test/kc/<dir>` (it agrees with the `git grep` filter of `## Per-track notes`). Names in `host/test/kc/p4` are grouped by prefix. They equal the counts the `bfcce46` gate runs printed, and `bfcce46..ddd0940` adds no test name.

- `kc_p4_tests` 577: p4t0 2, p4run 76, p4wrt 41, p4mva 62, p4mvk 25, p4mve 36, p4gcm 43, p4mod 71, p4mcu 34, p4sta 27, p4hom 73, p4msh 87.
- G5's ten groups sum to 417, G6's eleven (with p4hom) to 490, and G7's twelve (with p4msh) to 577. `san unit` runs the whole binary, so it prints 577 in every gate.
- Totals over plan 3:

  | Tree | Point | Total | Changed groups |
  |---|---|---|---|
  | `ebe09ff` | HO-B | 390 | 387 in the G5 groups plus p4hom 3 from hom's A-set |
  | `db3bd5d` | HO-C | 456 | |
  | `a066c9a` | HO-D | 535 | |
  | `ce867c9` | final merge | 535 | |
  | `bfcce46` | fixed tree | 577 | +42 from the final-review fixes: p4run +7, p4mva +3, p4mve +4, p4gcm +5, p4mod +8, p4sta +3, p4hom +4, p4msh +8 |

  HO-B runs 1 and 2 printed `g5 unit total: 386`. The +1 is the mcu fix test `p4mcu_digital_m_record_keeps_64_bit_clock` (contract entry 156).
- `kc_p1_tests` 151:
  - By group: chanm 13, chelper 12, cmdenc 9, dict 10, digest 12, libm 5, mcusink 7, numstream 14, pynum 34, pyvlq 9, replay 13, sha256 3, shim 10.
  - Plan 3 added 20 names. It was 131 at `e9b1430`, 132 at HO-0 `cbbc7aa` (T0.3's `chelper_trapq_matches_raw_alloc`), and 151 at HEAD.
  - The num groups gained pynum +17 (`pynum_angle_*` 3, `pynum_isclose_*` 3, `pynum_trig_*` 11) and numstream +2 (`numstream_angle_reference_hashes`, `numstream_recorded_int_sqrt_angle`).
  - 151 was measured as `151 passed` on jogelab-vm on `s4-hom` (H.15), on `s4-msh` (B.22) and by the HO-B debug verifier. The latest whole-executable measurement is the mve residual wave's job `s2-p4-mve-rw-2` (Slurm 11053, jogelab-vm, 2026-12-11): `kc_p1_tests` 151 at its HEAD (mve note, Step 1). The num residual job `s2-p4-num-rw-1` (Slurm 11063, jogelab-vm) listed 151 names and ran the `pynum_`, `libm_` and `numstream_` groups, 34, 6 and 14 passed (num note; `libm_` 6 includes one substring match).
  - Step 3 (`ddd0940`): G1 printed `unit pynum_ 34`, `libm_ 6`, `pyvlq_ 9`, `dict_ 10`, `cmdenc_ 9`, `mcusink_ 7`, `sha256_ 3`, `numstream_ 14` passed (92 of the 151 names; `libm_` 6 includes the one substring match noted above); G2 printed `replay_ 13`, `chelper_ 12`, `shim_ 10`, `digest_ 12`, `chanm_ 13` passed (60), 0 failed and 0 skipped in each line. The two groups add up to 152 by prefix, one more than the 151 names, because of the `libm_` substring match.
- `kc_t0_tests` 6, `kc_p2_tests` 67 and `kc_p3_tests` 337 are unchanged since plan 2 and are the T0.1 floors.

### Manifest key count

- The count is measured with `grep -vc '^#' host/test/kc/refs.sha256`, which gives 906 (the same as `grep -c -E '^[0-9a-f]{64}  '`). The file has 911 lines: 5 header comment lines (python, klipper, configurator, generator `e5cefaa`, venv) and 906 key lines, none blank.
- The 906 keys break down as follows:
  - 530 `ref/` keys: 74 ids times 7 files (`e.jsonl`, `k.jsonl`, `m.jsonl`, `meta.json`, `objects.jsonl`, `settings.jsonl`, `s.jsonl`), which is 518, plus 12 `m2.jsonl` (c00 to c04 and the seven w1 ids).
  - 137 `scenarios/` files: 74 `.json` and 63 `.gcode`.
  - 74 `tape/*.tape.jsonl`.
  - 55 `third_party/` files: 19 in `klipper_chelper`, and 36 in `klipper_libm` (incl. the 16 files keyed at HO-N: `COPYING.LIB`, 12 glibc and 3 glibc_fma).
  - 46 `input:` keys: 28 harness, plus 18 that need `--inputs` (owner 3, dict 3, klipper 5, baseline 5, ratos-tree 1, klipper-tree 1).
  - 36 `vectors/`: `num.sha256` and 31 `num/*` files, plus `vlq.sha256` and 3 `vlq/*`.
  - 21 `reactor/`, 6 `configs/*.kcfg` and `acceptance.json`.
- History of the count: 450 (plan 2), then 882 (T0.13 `bea2b2b`), then 906. The last step came from HO-N's manifest job `s2-m-hon-manifest` on `c40a7f1`, which printed `unkeyed 16 stale 3 missing 0`, `manifest: added 24 keys (0 unchecked)`, `manifest: updated (3 keys changed, 0 unchecked)` and `manifest: ok (906 keys checked, 0 unchecked)`. Its result was committed as `eabb205`, and the file has not changed since. G2 stage 2 checks without `--inputs`, so it reports those 18 input keys as unchecked: 864 + 18 at 882 keys.
- Step 3 (`ddd0940`): G0 stage 1 printed `inputs manifest: ok (906 keys checked, 0 unchecked) [ok]`, and G5, G6 and G7 each printed `manifest check, 0 unkeyed 0 missing 0 stale [ok]`.

### Gate self-test and path guard at HEAD

- `bash host/tools/kc_gate/test_gate.sh` ended `gate tests: ok (557 checks)` on the ten fix merges (`bba1218`, 2026-12-12 19:10) and again on `ddd0940`; these are the ledger's checks, not rerun for this note. The count grew as follows:
  - 553 at the gate note's commit `aa4e2ad`.
  - +2 from gate fix `7250598` (555).
  - +1 from gate fix 2 `a18e45a` (556).
  - +1 from the final-review gate fix `af63f70`, the ckpt stage clearing its output directory (557).
- `bash host/tools/kc_check_paths.sh` ended `kc_check_paths: ok (10 checks, 1 stubs)` after every merge, and in every merged-tree `paths` stage above.

### Merged-tree milestones before M.2

- **HO-A checkpoint**, 2026-12-10.
  - Run 1 on `25eac24` (all ten A-sets in), 04:00 to 04:26: `GATE_PREFIX=s2-m- kc_gate.sh --track m G5 --only 4,5` exited 0 with `g5 pi: 41 private homes built [ok]`, `g5 ckpt: m21 ran, end=eof_restart, t=126 rows [ok]` and `g5 ckpt: m21 tape and M classes equal [ok]`. This was the first end-to-end equality of the core's run mode with real Klipper.
  - But the evidence job `kc_jt s2-m-hoa-p4run` failed: listed p4run_ 69, `68 passed, 1 failed`, `abandoned: tape rows 2 s rows 0`. Cause: the test double RuToolHead lacked `get_print_time` and `get_commanded_pos`. The fix is contract entry 152 (`40c9396` on s4-run), merged as `49c23db`.
  - Rerun on `49c23db`, 04:49 to 04:52: the same three G5 lines, and `listed p4run_ 69`, `abandoned: tape rows 3 s rows 1`, `69 passed, 0 failed, 0 skipped`.
  - HO-A was made as `fc32b09`.
- **HO-N**, 2026-12-10 06:05 (`c40a7f1`): the manifest re-key described in Manifest key count, committed as `eabb205` (906 keys).
- **HO-M**, 2026-12-10 06:32 on `8ab6ae0`: `kc_jt s2-m-hom-motion` printed listed p4mva_ 59 with `59 passed, 0 failed, 0 skipped`, p4mvk_ 25/0/0, p4mve_ 32/0/0, and the whole `kc_p4_tests` `332 passed, 0 failed, 0 skipped`. HO-M was made as `a1a83c6`.
- **HO-B (G5)**, 2026-12-10, three runs:
  - Run 1 on `02cde67` ended `GATE G5: FAIL (fuzz)`. The only FAIL was `job s2-m-g5-fzrun1: exit 1`: Slurm job 10477 hit `mkdir: No space left on device` on jogelab-vm, an environment failure. Every other line was `[ok]`, with unit 386 and compare 40/40.
  - Run 2 on `1cfb3d7` ended `GATE G5: FAIL (fuzz)` with `g5 fuzz compare [FAIL: fuzz compare 92 of 1000 programs equal]`.
    - Only classes D10, D11, D12 and D15 differed: 908, 908, 903 and 907 programs, 3626 FAIL lines. The reference clock equalled the got clock plus 2^33.
    - This was a plan 1 defect: the M writer wrote 32-bit-masked decoded args.
    - Contract entry 156 fixed it, merged as `ebe09ff` `kc: merge mcu fix (plan 3)`.
  - Run 3 on `ebe09ff`, 14:45 to 15:35, exited 0 with no `[FAIL` and `GATE G5: PASS` (no partial note):
    - `g5 unit total: 387 tests in 10 groups [ok]`, `g5 compare: 40 of 40 scenarios equal [ok]`, `g5 compare k: 40 of 40 scenarios equal on K [info]`.
    - `g5 fuzz compare: 1000 of 1000 programs equal [ok]`, `g5 san unit: 390 passed, 0 failed, 0 skipped [ok]`, `paths head ebe09ff2c4ee91b9920f87b81e29d271e6e21a39 [ok]`.
  - HO-B was made as `ca324eb`.
- **HO-C (G6)**, 2026-12-10 17:05 to 18:00 on `db3bd5d`: exit 0, no `[FAIL`, `GATE G6: PASS` (no partial note). Lines: `g6 unit total: 456 tests in 11 groups [ok]`, `g6 pi: 10 private homes built [ok]`, run h01 to h10, `g6 compare: 10 of 10 scenarios equal [ok]`, `g6 compare k: 10 of 10 scenarios equal on K [info]`, `g6 san unit: 456 passed, 0 failed, 0 skipped [ok]`, san run h01 and h07, `paths head db3bd5dedb370c0fcb8c807026de4ba7a7890810 [ok]`. HO-C was made as `903b1ad`.
- **HO-D (G7)**, 2026-12-10 22:17 to 23:42 on `a066c9a`, which holds gate fix 1 and contract entry 157: exit 0, no `[FAIL`, `GATE G7: PASS` (no partial note).
  - `g7 unit total: 535 tests in 12 groups [ok]`, `g7 pi: 12 private homes built [ok]`, run p01 to p12.
  - `g7 compare: 12 of 12 scenarios equal [ok]`, `g7 compare k: 12 of 12 scenarios equal on K [info]`, `g7 fuzz compare: 1000 of 1000 programs equal [ok]`.
  - `g7 san unit: 535 passed, 0 failed, 0 skipped [ok]`, san run p03 and p09, `paths head a066c9afe451ed0efc94123fb47bbbe5cfe323ff [ok]`.
  - HO-D was made as `eca1716`. Gate fix 2 merged after it as `d870efd`.

### Branch verdicts of the other gates during plan 3 (Step 3 supersedes them)

- G0 and G4 on `s4-base` `bea2b2b` (T0.13 part 2, 2026-12-09):
  - `GATE G0: PASS`: stage 1 `inputs manifest: ok (882 keys checked, 0 unchecked) [ok]`, 74 `3 runs identical`, stage 8 `manifest update byte-identical [ok]`.
  - `GATE G4: PASS`: `g4 compare: 74 of 74 scenarios equal [ok]`, labels 235.
  - Neither gate printed a `[FAIL` line.
- G1 on `s4-num` `726a6e4` (NU.13, 2026-12-10, `--track p4 --branch`): `GATE G1: PASS`, all nine stages, no partial note, 4313 s. Every tan/acos fma/sse2 sweep over 1e9 inputs gave mismatches=0 on x86 and on aarch64, and all 13 `G1_REC_KINDS` lines were `[ok]`.
- G2, on the T0.11 run 2 at `7915a1c` and on W.11, printed `g2 replay M-class tapes compared 40 (minimum 20) [ok]`, and 74 replays exited 0.
  - Before T0.13, G2's only FAIL was the expected manifest check.
  - With W.11 at 882 keys, G2 printed `864 keys checked, 18 unchecked`.
- GCH (T0.11, T0.12a, 2026-12-09) printed `pc tapes 74 of 74 packed`.
- Ten of the fourteen track notes record a branch G4 run with 74 of 74 scenarios equal: base, run, sta, mcu, gcm, mva, mvk, mve, hom and msh. The track notes also record their `G5`, `G6` and `G7 --branch` runs, each `PASS (partial: ...)`.
- G3 has no plan 3 branch run in the ledger. Step 3 gives its first plan 3 verdict.

## Open items

Everything below is open on `stage2-core` `ddd0940` (the tree of M.2 Step 3) unless it stands under `### Plan 1 and 2 defects found and fixed in plan 3` or `### Closed since`. Each line names its source:

- `L:<n>`: line n of the controller's ledger `.superpowers/sdd/2026-12-08-stage2-plan3-overview/progress.md` (gitignored; line numbers as read on 2026-12-13);
- `C<n>`: entry n of the contract's last section, `Changes after the plan authors`; `C §<x>`: contract section x;
- `<track> note`: `kc-as-built-p4-<track>.md`, with the heading cited;
- `FR`: the final whole-branch review of `e9b1430..d870efd` (27 agents; findings file `fr/findings.json` in the controller's workspace): `FR conf` (confirmed by at least two of three refuters), `FR minor <file>:<line>`, `FR critic` (the critic's two findings), `FR gap <k>` (the critic's 15 coverage gaps, numbered in the file's order). Its file:line citations are those of `d870efd`.

Destinations are those the sources give. Where a source gives none, contract 9's rule for hygiene applies: the plan that next edits the file takes the item.

### Owner

1. **Q1 and the glibc download: answered; only the signature is open.** The T0.6 probe printed `glibc-src: absent` (job 7727); C137 recorded no answer when T0.8 started, so the D35 time box applied and T0.8 authored `p12` trig-free. On 2026-12-09 the owner said yes (C146; L:71): the controller fetched `glibc-2.39.tar.xz` (18,520,988 bytes, sha256 `f77bd47cf8170c57365ae7bf86696c118adb3b120d3259c64c502d3dc1e2d926`, md5 equal to the one Linux From Scratch 12.1 publishes) and its `.sig` (833 bytes) on the head node, nothing else, extracted it (`GS` = `/shared/home/hpc/ratos-esp/kc/work/glibc-src/glibc-2.39`) and passed NU.5 Step 3's tree check. Q1 became `with-trig`: T0.12a (`e5cefaa`) re-authored `p12` with `SET_SKEW`, `GET_CURRENT_SKEW` and `CALC_MEASURED_SKEW` before the one re-key, `num` ran trig mode (NU.6 skipped), HO-N delivered `py_tan` and `py_acos`, and C137's time-box consequences are withdrawn. Open: the `.sig` was not verified with gpg, because fetching the signer's public key is a further download that needs the owner's yes (base note `Decisions for the owner` 1; num note `Source decision`).
2. **`jogelab-build.sbatch` free-space prune** (C155; L:239-L:244). The script removes only build dirs unused for 3 days; on 2026-12-10 jogelab-vm's 30 GB disk filled with 138 dirs (27 GB), Slurm drained the node and the HO-B fuzz job `s2-m-g5-fzrun1` failed with `mkdir: No space left on device` (an environment failure); the owner approved the cleanup of 133 stale dirs. The script is stage 1 tooling outside the kc paths (check a), so plan 3 does not change it: a free-space prune (the controller's undone draft: while `/var/tmp` has under 6 GB free, delete the least recently used other `ratos-esp-build-*` dir untouched for 2 hours; L:241, L:243) is the owner's follow-up outside stage 2. Until then the controller removes the `ratos-esp-build-*` dirs untouched for 2 hours on jogelab-vm and jogewindows with a Slurm job as `hpc` before every long merged-tree gate (L:244, L:258, L:270, L:295).
3. **Gate job nodes** (L:293): on 2026-12-12 the owner decided that the gate jobs keep their fixed nodes for this run (contract 2.4: musl tests and the noble Klipper reference on jogewindows, `kc_run` on jogelab-vm, one gate at a time); M.2 Step 3 is unchanged. Spreading them is plan 4 Task 0 item 1.
4. **Data kept until the owner decides** (base note `Decisions for the owner`; L:106): the NAS tars `kc-g0-run1-20261203.tar.gz`, `-20261206.tar.gz`, `-20261208.tar.gz` (byte-identical to `-20261206`, L:102) and `-20261209.tar.gz` (the current one: 171,251,475 bytes, sha256 `c6e930817a47d74530416a01c86832bd5954fd0ea3910115ecf1ec1ffbe0dca8`, 765 entries); the cluster scratch directories `kc/work/kc-g0/rekey-p4`, `screen-p4`, `screen-fm*`, `screen-fs*`, `det-*` (the `fm0010` evidence) and `kc/work/s2-p4-base-g0-self-variants/variants.stale-t07`.
5. **Publishing**: nothing of plan 3 is pushed (L:6; M.2 "Do not push"); `stage2-core` is local. When, and from which account, stays the owner's.
6. **Process facts for the next report** (L:223 asks for it): the shared tool `tools/jogelab-shard.sh` (line 37 then) ran `python3 -c` on the laptop every time G1 stage 4 ran, against the no-Python-on-the-laptop rule (no agent typed it); fixed 2026-12-10 (argv goes NUL-separated to the head node and is JSON-encoded there; identical JSON in a test; the old file kept as a backup in the controller's workspace). An agent ran a bare `python3 -` on the laptop once (empty stdin, no code ran; L:66). B.17's implementer used `perl -0pi` for one laptop text edit (no compile or run; L:216). H.13's implementer wrote two files with a shell heredoc on the laptop (a process slip, content fine; L:257).
7. **Cluster infrastructure met during plan 3**: jogewindows rebooted itself on 2026-12-09 (01:33 local) and its keepalive task (InteractiveToken) cannot run until someone logs on; the controller started the keepalive remotely (L:51-L:52), so a keepalive that survives an unattended reboot is the owner's to arrange. jogewindows was `Not responding` in Slurm again from about 01:30 to 03:20 on 2026-12-11 (L:283). The old head node's sudo now asks for a password (L:240). On 2026-12-12 the cluster head moved to another node on the owner's instruction; a G5 attempt died when the old head dropped (L:287).

### Plan 4 Task 0

1. **Spread the gate's independent jobs** (L:293; the owner's standing rule to use all the nodes): the fuzz run and compare shards and the `kc_run` scenario batches over every capable x86 node (jogelab-vm, beelink, mini-s; macstudio, arm64, only with its own build), with a cross-node determinism check (a `kc_run` built on each node must give byte-equal channels). The check covers the libm variant a run selects (`config().libm` Fma or Sse2) against the reference CPU's ifunc choice, which no reviewer covered (FR F-num declined: num provides only the tested dispatch), and NaN text outside the fixed `%`-format sites, whose sign differs between the x86 and aarch64 default NaNs (FR minor `gcode_move.cpp:31`; the sites themselves are fixed, `### Closed since`). Related: the four `fzrun` jobs each ask for 4 CPUs on the 4-CPU jogelab-vm and so run one after another (gate note deviation 10).
2. **The frozen guard `kc_check_paths.sh`** (C158 parked; L:280): the ESP-portability grep (no `<iostream>`, `<fstream>`, `<filesystem>`, `std::cout`, ...) does not scan `host/src/kc/pynum`, `chelper` and `rt`, which compile for the ESP too (FR minor `kc_check_paths.sh:241`); guard h checks `unordered_` only in files named `chan_m.cpp` (`kc_check_paths.sh:249-252`), while plan 3 added the channel writers `chan_s.cpp` and `chan_t.h` and extended `chan_json.cpp` (FR minor `kc_check_paths.sh:250`; SPEC 5.11 rule 8). None uses an unordered container today. The RTTI ratchet (`kc_check_paths.sh:244`) counts `dynamic_cast` only, not `typeid` (FR minor `kc_check_paths.sh:241`); no `typeid` exists in `host/src/kc` today.
3. **SPEC 5.11 guard 9, the live twins** (FR gap 7; C158): no `live_sites.txt` exists and the count check is a stub (`kc_check_paths.sh:254, 267`). Plan 3's first file-mode-only branches of the run phase are marked by `NotPortedError(..., 5)` on their live side, not by `NOT_BUILT_LIVE(`. The file-mode condition lines (the critic's list): `endstop.cpp:58, :66`, `trsync.cpp:83, :145`, `stepper.cpp:111`, `toolhead.cpp:84, :301, :475, :547`, `homing_move.cpp:270`. The `NotPortedError(..., 5)` throw lines: `endstop.cpp:59, :67`, `trsync.cpp:84, :145` (condition and throw on one line), `stepper.cpp:112`, `toolhead.cpp:302, :479, :549`. `toolhead.cpp:84` (`can_pause_ = ...`) and `homing_move.cpp:270` (the `debuginput` return) are branch points with no throw. The five files are unchanged between `d870efd` and `ddd0940`, so these lines hold on both trees. No plan 3 document names the guard; whoever turns it on lists these sites.
4. **Sanitizer coverage of the gates** (FR gap 5; C158): the ASan/UBSan scenario runs are `m01`, `m17`, `m33` (G5), `h01`, `h07` (G6) and `p03`, `p09` (G7). No scenario that ends `error_exit` (`m20`, `m24`-`m27`, `h06`, `h10`), not `p12` (`py_json`, `exclude_object`, skew) and no fuzz program runs under them, although exceptions unwinding through fibers and `finalize` after an error end are where lifetime bugs are likeliest. The critic's suggestion: one more id per gate (`m24`, `h10`, `p12`). The sanitizer run of a scenario is compared with the plain run on `s.jsonl` and `t.tape.jsonl` only, not `m.jsonl` (contract 8.2 row 9; FR G-gate declined).
5. **Judge pipelines left after the two gate fixes** (L:271; C157): `g0.sh:565`, `:671` and `:248` have the same early-exit shape under `pipefail` but print their input in one write today (sections under 4 KiB; a section that grows needs another amendment); the `sed | head` assignments of `kc_p10_cluster.sh` and `kc_ref_all.sh:74` are theoretical.
6. **G1 stage 4 rsync race** (L:224; num note `Open items`): `g1_shard_run` rewrites `host/test/kc/out/g1/*` while concurrent `jogelab-test.sh` jobs rsync `host/` (rsync exit 24, seen once at NU.11). Workaround: delete the gitignored `out/g1` leftovers before a G1 run. Durable fix: exclude `test/kc/out/` in `host/tools/jogelab-test.sh:27` (it excludes only `build/`, `.venv/`, `test/ratos/ref/` and `__pycache__/`), or move the shard outputs out of `host/`.
7. **The reap pre-step of `kc_gate.sh`** (L:288): it walks every `/shared/home/hpc/ratos-esp/s2-*-<hash>/src` copy over NFS from the head node; on 2026-12-12 that was 586 dirs at about 25 s per `rm`, about 15 minutes before G5's stage 1 (the controller removed the stale set in parallel).
8. **G0 stage 4's `m` screen** takes 19 of its 25-minute cap (L:76; base note T0.10): watch it or split it.
9. **A design note for the E pause rows before plan 4's observer** (FR gap 12; owner run): the reference's rows are not one register/unregister pair per pause. `p03/e.jsonl:312` registers one `<anon>` timer (wake about 5.006 s) at the first pause of the dispatch greenlet and `:314` unregisters it in `_end_greenlet`; the other ~106 pauses reuse that timer through the callback's return value and write no rows (`reactor.py:155-162, 208-232`). Plan 4's observer must model greenlet hand-off, not pause calls; record this next to `p4run_e_has_no_pause_rows` in the run note.
10. **The notes were not reviewed against the code** (FR gap 3): no reviewer checked the `Deviations` and count lists of the 14 notes; the residual wave corrected the counts of the msh, mod, mva, mve and hom notes (L:285), the remaining wording slips are under `### Parked minors of the ledger`. The mcu note was not touched after U.12: it gives 33 `p4mcu_` tests (34 at HEAD) and does not list the plan 1 defect of C156, although C156 says it does at M.2; this index carries it (`### Plan 1 and 2 defects found and fixed in plan 3`), and a docs-only edit of the note would make C156's sentence true.
11. **Hand-over items** (C §9 `Deferred`; base note `Deferred list`): PV9 (the extended trace generator, `reactor/traces.sha256`, `G3_EVENTS`: a G3 re-key that no plan 3 gate reads; plan 4 Task 0 takes it or drops it). GM9, PN2, PN6, PN8, PR3, PR5 with PC1, PR6, PR8, PR12, PC2, PC4, PC5, PC9, PC13, GM14 with PC3 and IDX3's parked minors: hygiene for the plan that edits the file; the `g4_judge_*` distinct-id count is where a later plan merges `g4.sh`'s judges with their renamed copy, the `gx_*` helpers of `g5_lib.sh` (about 400 duplicated lines; gate note deviation 9).
12. **Process rules for plan 4's briefs** (the ledger's process lessons): wait for every background gate run to end before reporting, since a subagent's background run dies with it (L:86); never run GCH beside another gate (GCH rewrites `golden/chip/*.kcp1`, and a concurrent rsync of `host/test/kc` exits 24; L:92, base note `HO-0 content`); name scratch files with track and task (L:120); wrap `KC_CHECK_EQ` arguments that bind an element of a by-value temporary in `std::string(...)` (L:127); run `kc_check_paths.sh` after the commit too, because it judges HEAD (L:155); give each manifest check its own job name and read a gate verdict from the last non-blank line (L:102); read a verdict from the job's own output file: the captured output of `jogelab-test.sh` has carried another track's job lines (RU.9's report, run note `Open items`; MA.7's GREEN console; W.4's RED job 9251; L:126, L:141, L:150); laptop text edits with `sed` or `awk` only (L:216).
13. **The 25 plan 3 `NotPortedError` lines** (this index, `### Shells by plan number`): M.2 Step 4 says every site is plan 4 or 5, but the `Module` default (`printer/module.cpp:46`, contract 4.2's frozen text) and 24 declaration-rule defaults (`units/` 20, `toolhead_impl.h:77-80` 4; contract 4.11 F02 and 4.17) still carry plan 3, all from T0.7. Only the `Module` default is reached in production (the 16 status classes of Plan 4 item 7). It needs a ruling: renumber them (an amendment of 4.2 and 4.11; the sta note already gives the `Module` default to plan 4's first heater task) or read Step 4's sentence as covering the run-path shells only.

### Plan 4

1. **`ratos_homing` and the t2 baseline (D6; contract 1.1 S1).** Plan 3's H class is bare `G28` on committed `.kcfg` files. The t2 baseline (R4's 1,229 lines) and the owner-chain `G28` (the macro runtime, the RatOS natives, 175 boot-timer lines before the first chunk, the TMC enable callbacks) are plan 4's (G9, G10). Not ported for want of a caller: `Homing::set_homed_position` (callers `ratos_homing` and the TMC endstop phase) and `PrinterHoming::manual_home` (hom note `Deviations`). The RatOS `SET_ZERO_REFERENCE_POSITION` command is plan 4's too (contract 1.1 S4).
2. **`M112` and the shutdown paths.** The `M112` builtin throws `NotPortedError("GCodeDispatch.cmd_M112", 4)` (`gcode_object.cpp:71`; run note final review fix 2; C158), and the out-of-order pre-check is the shell `GCodeIO._process_data: M112 pre-check` (`gcode_io.cpp:136`). Every `klippy:shutdown` handler runs inside `Printer::register_event_handler`'s wrapper, which drops a `std::exception` (C129), so these plan 4 shells are swallowed silently on every internal-error shutdown: `MCU._shutdown` (`mcu_model.cpp:190`; Klipper's file-mode body sends `emergency_stop`, `mcu.py:908-912`), `MCU_trsync._shutdown` (`trsync.cpp:25`), `ToolHead._handle_shutdown` (`toolhead.cpp:164`), `PrinterMotionReport._shutdown` (`motion_report.cpp:31`), and the io handlers `Heater._handle_shutdown` (`heater.cpp:104`) and `HeaterCheck.handle_shutdown` (`heater_checks.cpp:39`). After any internal error (`Internal error on command`, a `StepperError` from stepcompress, a `py_div` ZeroDivisionError) kc's M stream lacks `emergency_stop` while the run still ends `error_exit` with exit 0, so a gate would compare a wrong M stream without failing; `acceptance.json`'s `m23` note shows that path one FMA variant away from the corpus (FR gap 11). The critic's suggested ruling for plan 4's first task: port `MCU._shutdown`'s two-line file-mode body, or make a swallowed `NotPortedError` in a shutdown handler turn the run's exit into 4. The epilogue likewise swallows a `NotPortedError` from a shell `klippy:disconnect` handler (L:141, RU.8). `PrinterMCUError._handle_notify_mcu_shutdown` (`error_mcu.cpp:14`) and RatOS's `_handle_shutdown` (`ratos.cpp`) are plan 4 shells.
3. **`RESTART` and `SAVE_CONFIG`**: `GCodeDispatch.request_restart` (`gcode_object.cpp:27`) and `GCodeDispatch.wait_done` (`:21`), `ConfigAutoSave.cmd_SAVE_CONFIG` (`configfile.cpp:27`), `Fan._handle_request_restart` (`fan.cpp:70`). `ConfigFileObject`'s `save_sections_` mirrors only the section names of the autosave block, not its options (wrt note `Deviations`).
4. **`delayed_gcode`**: the timer body `DelayedGcode._gcode_timer_event` is a shell (`delayed_gcode.cpp:34`).
5. **Macro-driven runs and command takeovers**: `GCodeMacro.get_status` (`gcode_macro.cpp:55`) and the run of a non-empty template (`gcode_macro_module.cpp:18`) are plan 4 shells (sta note `Shells`). A non-empty template stays the plan 4 shell even when its text is whitespace only, which Klipper renders to blank lines that it runs; only the empty text runs here, as one counted empty line (sta note `Deviations` 4). `Step::push` (`gcode_loop.cpp:61, :72`). SPEC 5.5's built-in test of the 15 `rename_existing` bases does not exist, while plan 3 gave real bodies to six base commands that RatOS macros rename (`SET_VELOCITY_LIMIT`, `SET_GCODE_OFFSET`, `BED_MESH_CALIBRATE`, `SKEW_PROFILE`, `SET_SKEW`, `M84`); `p4run_loop_handler_may_reregister_itself` covers only self-re-registration (FR gap 15; C158). Q15 (C §10.1: a takeover handler that calls the entry it took is counted once; Python may count it twice) is checked with an owner-chain scenario. The three `named_offsets` takeovers (`SAVE_GCODE_STATE`, `RESTORE_GCODE_STATE`, `GET_POSITION`) are plan 4 shells (`named_offsets.cpp:213`; msh MS-D3).
6. **`M104`/`M109`**: `motion_shell_handler(..., 4)` at `extruder.cpp:209-210`, pinned by plan 2's `motion_extruder_rows` (mve note `Retired shells`); likewise `PrinterHeaterBed.cmd_M140` and `cmd_M190` (`heater_bed.cpp:21-22`).
7. **`PrinterHeaterBed.get_status` and `GCodeMacroObj::get_status`** (sta note `UNVERIFIED carried forward`; FR gap 14; C158): `has_get_status()` is true with a shell body, so every real config (each has `[heater_bed]` and `[gcode_macro]`) fails at its first S record with channel s, a hard prerequisite for G9, G10 and the W class: make it the first item of plan 4's sta work. `PrinterHeaterBed.get_status` is the `Module` default, `NotPortedError("<class>.get_status", 3)` (`module.cpp:46`, text fixed by contract 4.2), which still prints plan 3 for every class plan 3 did not cover: the 16 classes listed under `### The 14 status providers of a bare run` (also fan, output_pin, temperature_sensors, tmc2209, fastconfig, save_variables, ratos, virtual_sdcard, print_stats, pause_resume, display_status, screws_tilt_adjust; FR D-run declined); plan 4's first heater task renumbers it (sta note; Plan 4 Task 0 item 13). In file mode the heater part of the `extruder` status stays `temperature` 0.0, `target` 0.0, `power` 0.0 until plan 4's `temperature_callback` (sta note). `HeaterUnit::set_smoothed_and_pwm` is reached only by the unit tests (sta note `UNVERIFIED carried forward`).
8. **The rapid scan**: `RapidScanHelper.perform_rapid_scan` (`bed_mesh.cpp:253`; msh MS-D1).
9. **`sin`, `cos`, `atan`** (base note `Numerics and the D7 decision`; D34): deferred until a reachable call site exists; their only sites on the ladder are the rapid scan's `extras/bed_mesh.py:1177-1208`; no `py_sin`, `py_cos` or `py_atan` exists.
10. **The E-channel pause rows** (Q12; run note `Rules as built`): the run mode writes no row for `Reactor::pause` (`Reactor` has no observer; `reactor.h` and G3 untouched), and `p4run_e_has_no_pause_rows` fails on any E row with `"ev":"timer"` and `"owner":"<anon>"`, so that plan 4's observer fails it loudly. Its design note is plan 4 Task 0 item 9.
11. **The full S and E/K compare of G10** (contract 1.1 S2, S3; D32): plan 3 compares S only through the `--s-objects` projections and never E or K (see `### Standing deviations and residual risks`). The 20,000 fuzz cases of SPEC 5.8.3 X are G11's (contract 1.1 S5).
12. **The verbatim copies of plan 2 fixtures and doubles in the track test helper headers.** `gcm_testenv.h`, `hom_testenv.h`, `mod_testenv.h`, `msh_testenv.h`, `mva_testenv.h`, `mve_testenv.h` and `mvk_testenv.h` copy plan 2's `MotionFixture` with its config constants and recording fakes (`*WebHooks`, `*Macro`, `*Heater`, `*Heaters`, `*DummyModule`, `*ErrorMcu`); `mcu_testenv.h` copies `McuFixture` and its doubles (`McFixture`, `McStepper`, `McErrorMcu`, the constants); `sta_testenv.h` copies `IoRig` and its fakes (`StaRig`, `StaMisc`; `StaForceMove` is a partial copy whose `lookup_stepper` always throws); `run_testenv.h`'s `ru_evs` copies plan 2's `evs`. A known duplication mandated by contract 3.5 and Changes 29 and 111, accepted for plan 3: a fixture fix must be made in each copy, and a later plan may fold them into one shared p4 header (gcm, hom, mcu, mod, msh, mva, mve, mvk and sta notes). Related (C152): `MdToolHead` (`mod_testenv.h:264`), `HmToolHead` (`hom_testenv.h:340`) and `GmToolHead` (`gcm_testenv.h:200`) lack the `get_print_time` and `get_commanded_pos` overrides that `RuToolHead` and `MsToolHead` have; the task that first puts one under channel s adds them.
13. **Other plan 4 shells**, by track: hom `PROBE_CALIBRATE` (`probe.cpp:196`), `MANUAL_PROBE`, `Z_ENDSTOP_CALIBRATE`, `Z_OFFSET_APPLY_ENDSTOP`, `Z_OFFSET_APPLY_DELTA_ENDSTOPS` (`manual_probe.cpp:35, 44, 46, 52`), `ProbePointsHelper._manual_probe_start` (`probe_points.cpp:93`); mod `IdleTimeout.transition_idle_state` (`idle_timeout.cpp:68`; the default `idle_gcode` is not observable before plan 4's template engine); msh `GET_NAMED_OFFSETS`, `SET_NAMED_OFFSET`, `RESET_NAMED_OFFSET` (`named_offsets.cpp:72-76`), `_offset_changed: MOVE` (`:167`), `_debug_echo` (`:193`; its seam drops the name prefix, L:234), `dump_mesh` and `dump_calibration` (msh note `Open items`); sta `TMCVirtualPinHelper.setup_pin` (`tmc2209.cpp:27`), `ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE` (`screws_tilt_adjust.cpp:42`); mcu `MCU_pwm.set_pwm` (`pwm.cpp:74`), `MCU_adc._handle_analog_in_state` (`adc.cpp:53`). Not declared (no corpus path reaches them): mvk `update_limits`, `dump_steps`, `note_homing_end`; mve `find_past_position` and `DummyExtruder`'s raising `get_heater`/`get_trapq`.
14. **Coverage that no plan 3 gate compares** (each ported and unit-tested only):
    - round beds, faulty regions and `ADAPTIVE` (contract 6.4; FR gap 8; msh note `Open items`): round-bed and faulty-region meshes are deterministic and could be P scenarios with no harness change; `ADAPTIVE`'s geometry could be compared through tape T with the `adaptive-%X` profile name (Python's `id(self)`, never reproducible) projected out;
    - the `named_offsets` move transform: no committed config has a `[named_offsets]` section (FR gap 9);
    - `BED_MESH_CALIBRATE` with the real probe session (`ProbePointsHelper`, `run_probe`, `probing_move`): P scenarios replace `run_probe` (seam S1) and H scenarios issue no `BED_MESH` command, so it first meets the reference in W1 at G10 (FR gap 10);
    - PR4 (`ReplayOptions::check_returns`) and PR13 (homing-style and two-stepper twins), revisited with the owner-chain H scenarios (C §9 `Deferred`);
    - Q9 (C §10.1, 10.2): the tape descriptor `11 + 3 * k` holds for the sandbox's first two MCUs only; the plan that adds a third MCU reads the reference first;
    - more than one trsync (`TRSYNC_TIMEOUT` 0.025, the report offsets `i / count`) and `multi_complete` with more than one completion (mcu and hom notes);
    - an inverted (`!`) endstop pin, `deactivate_on_each_sample: False`, a probe value that rounds to `-0.000000` in a `%.6f` text, and `homing_move`'s over_steps branch (mcu and hom notes, `UNVERIFIED`);
    - the exact unregister point of the 20th nested read (run note `Open items`);
    - `ConfigFileObject::set` of a multi-line value: `p09`'s `cfg` hash is its only observation (wrt note `UNVERIFIED`, msh note `Open items`; equal at G7);
    - the 42 new scenario files were checked against the `Isolates` column of contract 6.2-6.4 only for `p01`, `p09`, `p10`, `p12` and `h10` (and the configs against 6.1); a wrong file loses coverage silently (FR gap 2);
    - the committed `vectors/num/*.jsonl` and `vectors/surface.vec` were never checked against the generators' output for the pinned CPython and glibc beyond the hash G1 reads (FR gap 4; needs the cluster);
    - `P4Run` mirrors `run_scenario` by hand (`p4_testenv.h:110-112`) and nothing keeps the two in step: the limit maps to 4 with an empty `end()` (run note deviation 12), `Printer::run()`'s value is dropped (13), `P4Run` constructs its Printer outside its `try` while `run_scenario`'s `try` also covers `make_probe_model` and the construction (14; L:162), and `P4Run` sets neither `probe_model` nor `cost_per_command_ms` (FR gap 1);
    - the tests the reviews named and the briefs did not ask for (each note's `Open items`): run, the nested `>= 20` branch, negative `M112` matcher cases (`M1120`, `XM112`), the Changes 18 not-startable run, an explicit `eof_at`, a negative chunk time, the `probe_surface` validation texts and inline `gcode` chunks and the FAIL-line branches of `kc_run --mode run`, which no job reaches (the G5-G7 `run` stages cover the scenario side); sta, the `degrees != 0.` skip of `set_temp`, two `klippy:disconnect` handler runs, the `error` category of `webhooks`; mod, the command help strings (plan 2 tests only); mva, the delayed-move arm of `plan`, `trapq_.set_position` with a non-origin position, the `print_stall` increment and the `invoke_shutdown` paths of the two timer handlers (their only evidence is G5/G6 equality where the corpus reaches them); hom, `get_trigger_position`, `set_stepper_adjustment` and the offsets branch of `home_rails` (`homing.py:226-236`);
    - the tape across a free, and the extract rows (wrt note `UNVERIFIED, carried forward`): a freed facade address that a new object reuses makes `call_new` throw `std::logic_error` (Python's `HarnessError`); `p4wrt_tape_return_forms` checks the throw on the `TapeLog` alone, no test frees a facade object and gets its address back, and no run-phase free followed by a facade allocation is known (FR A-motion declined). `trapq_extract_old` and `stepcompress_extract_old` write a row when unmuted although `replay_tape` has no replay row for them (`<fn> is not in the replay set`, exit 3, `replay.cpp:260`): the corpus makes no unmuted call (the G5-G7 tape compares are equal), so a later caller outside the S writer's `Mute` adds the replay row first;
    - the core's trapq pad (contract amendment 85; mve note `UNVERIFIED, carried forward`): the walk past the head sentinel cannot be observed from Python (F7 C6); `p4mve_extruder_zero_guard_first_flush` (ME.4) asserts the preconditions of `itersolve.c:166-176` (`last_flush_time < hst`, `post_active > 0`, the null move after the head sentinel) and reads the zeroed pad, and the sanitizer runs see a missing pad only through that read, because `kin_extruder.c` is built without ASan (`p1.cmake:33-41`, Changes 36);
    - the order `kin.check_move` before `extruder.check_move` (`toolhead.py:476-479`) with mve's real `PrinterExtruder::check_move` and its own error texts: MA.13 pins it with `MvExtruder` only, and it is first observed by a G5 scenario whose move both checks refuse; the Drip branch of `process_moves` with kinematic moves rests on G6 equality alone (mva note `What the unit tests cannot pin, and G5 must`);
    - `p4mod_force_buzz_radians_pair` (MD.11) depends on num's `py_radians` (exchange X5, in `stage2-core` through HO-N): a change of `py_radians` reaches that mod test (mod note `Open items`);
    - run-mode `obj`/`cfg` and the feed anchor (FR D-run declined): `objects.jsonl` is written from the end-of-run registry while the reference snapshots at `config_end` (`hooks.py:552-556`); `cfg` and `obj` are independent channel tokens in `run_scenario` while the reference derives `settings.jsonl` and `objects.jsonl` from `e` (`hooks.py:305-308`); `meta.json` `ready_t0` is the literal 0.0 and the Feed is anchored at the absolute `ready_to_feed`, not READY time plus it (`vtime.py:48`). Equal today (no plan 3 gate compares `obj` in run mode; no connect or ready handler pauses); the plan that changes either checks it.
15. **Deviations C158 parks for plan 4**: object and offset names are upper- or lower-cased ASCII-only (`py_upper_ascii` in `exclude_object.cpp`, the lower-casing of `named_offsets.cpp:103-109` and of `InputShaperParams::update`) where Python's `str.upper()` and `str.lower()` are Unicode (FR minor `exclude_object.cpp:53`, plan-mandated by B.14, needs Unicode tables); non-ASCII text past the decode step is handled byte-wise (the M112 pre-check's `\s`, `line.strip()`, `str.upper()` in the frozen `ph_gcode_rt`; run note `Open items`; L:284); the dispatch loop's bare-except branch drops the exception's `what()`, so a kc invariant failure looks like a Klipper internal error and its cause is recorded nowhere (FR minor `gcode_loop.cpp:81`); a `SET_IDLE_TIMEOUT TIMEOUT=nan` hands a NaN wake time to the plan 1/2 reactor's `update_timer` (L:284).
16. **mcu, the 64-bit M record (C156)**: parked minor, substitute `py_ints` only for non-enum given Int parameters (the enum placeholder 0 is unreachable today; L:248-L:249); `py_ints` records a bool as an int64 where Python keeps JSON `true` (no plan 3 send passes a bool; it matters when a later plan ports the `MCU_bus` sends; FR E-mcu declined). Class C keeps the 32-bit masked decode under Changes 65.
17. **Latent defects the reviews named** (no corpus input reaches them; file:line at HEAD `ddd0940`, where the ledger cited the task trees' lines): the real toolhead segfaults when moved before `klippy:connect` (pre-existing; the rigs call identify and connect; L:257); `homing_move.cpp:143, 280` `lookup_as<ToolHeadImpl>` passes the label check for any ToolHead, with no dynamic-type guard (L:198, L:257; the ledger's `:350, 375`); after a failed `set_mesh` the splitter keeps the raw pointer of the dropped `ZMesh` (the throws at `bed_mesh.cpp:1113, 1121` skip `splitter_->initialize` at `:1130`; the ledger's `:522`), and `splitter.cpp:47` (`calc_z_offset`, called from `build_move` at `:34`) dereferences a null `z_mesh_` if `build_move` precedes `initialize` (L:193, B.7, B.8; the ledger's `:46`); `exclude_object.cpp`'s public `get_position()` and `move()` dereference `next_transform_` unconditionally (L:193, B.15); `static_cast<int>(*move_z)` (`zmesh.cpp:175`) is undefined for a NaN or |move_z| >= 2^31 (L:193, B.6); counts narrowed from int64 to int after the bound check (`bed_mesh.cpp`, `PROBE_COUNT=4294967299`, L:193 B.11; `probe_session.cpp` `SAMPLES`, L:142, FR B-homing declined); `stepper_enable.cpp:87, 97` (the range-for loops over `callbacks_`) iterator invalidation if a callback registers another (L:137; the ledger's `:68, 79`); `MvRig` (`mva_testenv.h:284-291`) declares `ex` after the fixture and the toolhead, so it destroys the extruder first, a dangling `extruder_` at test teardown (L:150, which cites `:355-362`; the struct stood at `:281-288` from MA.1 to MA.11); `digital_out.cpp:45` (`set_cmd_`) and `TriggerDispatch::wait_end` (`trsync.cpp:142-147`, the completion at `:146`) dereference state that only an earlier call sets (mcu note deviation 6; the ledger's `digital_out.cpp:44`, `trsync.cpp:131`); `drip_move` catches only `ph::kc::CommandError` (`toolhead.cpp:340`; mva note `Deviations`); a null `kind` is undefined behaviour where it becomes a `std::string` (`TapeLog::Arg`'s constructor, `chan_t.h:79-80`, and `call_new`, `:104-110`; L:126 cites `chan_t.h:68, 84, 119` of a wrt task tree); `py_int` raises `OverflowError` for exactly `-2^63`, which CPython's `int()` accepts (`pynum.cpp:181`, plan 2; a recorded `-2^63` would fail G1 stage 5; num note `Open items`, L:182), and more generally raises for any |x| >= 2^63 where `int()` gives a big integer, reachable through `McuStepperImpl::get_mcu_position` on absurd positions (FR A-motion declined); `Printer::unregister_timer` leaves its `timer_owners_` entry (`printer.cpp:163-168`; FR cites `:147-152` of `d870efd`), so a double unregister goes undetected (plan 2 code, reachable through plan 3's priming timer, no channel effect; FR H-crosscut declined); `Mutex::queue_` holds raw `Fiber*` across `finalize()` (`reactor.h:84`, plan 2; matters once plan 4's `run_script` contends for the mutex; FR H-crosscut declined); the process-global chelper state (`g_tape_log`, `g_cq_ids`, `g_owner`, `g_live` in `chelper.cpp`) against G11's two-thread split, for phase P9 (G11) of roadmap row 4 (FR H-crosscut declined, which calls it "plan 9 (P9/G11)"; every plan 3 gate is single-threaded).
18. **Stale comments and names** the briefs did not let the tracks fix (comments only, no behaviour): `gcode_object.h:21` (`_handle_disconnect: NotPortedError plan 4`) and `:97` (handler bodies empty) (run and sta notes); the T0.7 stub heading in `mcu_model.cpp` above the real `get_status`, `raw_send` and `handle_disconnect`, and `mcu_model.h:118` ("declared once here") (mcu note); `chan_s.h:2-3` (wrt note); `toolhead_impl.h:2-4, 6` and the section comment above `dwell` in `toolhead.cpp` (`:287`, "NotPortedError stubs of T0.7"; mva note, L:228), and `toolhead_impl.h:110, 127, 200`, which still call the `ToolHead` members T0.7 stubs numbered plan 3 (`:127` names `NotPortedError("ToolHead.move", 3)`, so a grep without the `//` strip counts it); `stepper_impl.h:3` and its section comments, `rail_impl.h:57`, `test_motion_toolhead.cpp:151` (mvk note); `screws_tilt_adjust.cpp:4`, `heater.h:104` (cites `heaters.py:45` for `last_pwm_value`, which is `:46`), `heaters.h:51` (sta note); `p3/test_motion_shaper.cpp:70, 84` (contract 3.8 bars the edit; L:236); the plan 2 test names `mcu_trsync_shells` and `mcu_endstop_shells` (mcu note); contract 7.1's rows for `StepperEnable`, `IdleTimeout` and `ForceMove` (L:137); contract 4.17's `homing.py:170-171` for `Homing::get_axes` (the code cites `:171-172`); contract 7.1's `ManualProbe` row (contract line 1157) cites `manual_probe.cpp:33, 42, 44, 50`, now `:35, 44, 46, 52` (L:197); contract 1.1 S7's "renumbered plan 4" for a non-zero `shaper_freq`, which 7.1 and the code (`input_shaper.cpp:64`) make plan 5.

### Plan 5

- The live branches (`is_fileoutput()` false; rule 11's named shells): `MCU_trsync.stop` (`trsync.cpp:84`), `TriggerDispatch.wait_end` (`trsync.cpp:145`), `MCU_endstop.home_wait` and `MCU_endstop.query_endstop` (`endstop.cpp:59, :67`), and the `can_pause_` branches `ToolHead.wait_moves: pause`, `ToolHead._check_pause: pause`, `ToolHead._update_drip_move_time: pause` (`toolhead.cpp:302, :479, :549`). Their live order (endstop_home, trsync_start, stepper_stop_on_trigger and trsync_set_timeout, the drip move, then `wait_end`) has no reference (FR B-homing declined). The write-only `McuTrsync::home_end_clock_` and `McuEndstop::rest_ticks_` get their readers there (mcu note `Open items`).
- mcu: the two firmware restart sites (`mcu_model.cpp:83, :129`), `CommandWrapper.send_wait_ack` and `QueryCommand.send` (`command_wrapper.cpp:52, :66`), the clock timer and `SecondarySync.calibrate_clock` (`clock_file.cpp:14, :37`); `MCU_stepper._query_mcu_position` (`stepper.cpp:112`).
- `[dual_carriage]` (`CartKinematics.__init__`, `kinematics.cpp:34`, renumbered by MK.7) and a non-zero `shaper_freq` (`InputShaperParams.get_shaper`, `input_shaper.cpp:64`; contract 7.1's `InputShaper` row, renumbered plan 5, and the mod note; contract 1.1 S7's "renumbered plan 4" is stale); the 160-byte buffer of `input_shaper.cpp:74` becomes reachable with it (L:236).
- Hand-over items PV2, PV4, PV7, PN1, PC6, PC7, PC8 (C §9 `Deferred`).

### Stage 4 (the ESP port)

1. **The K and E recorders have no off switch** (FR critic `chan_k.cpp:20`; FR minor `chan_e.h:9`; C158): `KLog::write` (through `respond_raw`, `gcode_object.cpp:23`) and `EventLog` (`chan_e.h:26`; one row per `register_timer`, `unregister_timer` or `update_timer`, `printer.cpp:156-175`) keep every row, unlike `SLog` (enable flag) and `TapeLog` (`begin`). Measured: `m12` (203 G-code lines) writes 205 K rows and 414 E rows on both sides; a million-line print would hold about 2 million strings against SPEC 5.9's 1.3-2.2 MB of 8 MB PSRAM. Fix before stage 4: an enable flag or a sink interface.
2. **The fiber stack budget** (C158; FR minor `probe.cpp:241`): stack buffers sized for 309-digit reals, nested on fiber stacks of 8-32 KB (SPEC 5.9): `char[2560]` (`probe.cpp:246`), `char[1024]` (`probe_session.cpp:112`), `char[512]` (`probe.cpp:231, 301`), `char[400]` in `toolhead.cpp:35`, `bed_mesh.cpp:65`, `idle_timeout.cpp:123` and `profile.cpp:26`, the 1500-byte buffer of `py_round` (`round.cpp:26`); also the 256-byte buffers of `extruder.cpp:141, 169, 250` (parked as convention, L:122, L:144) and the 160 bytes of `input_shaper.cpp:74`.
3. **Live-mode memory** (FR gap 13): contract 4.17's `Move` holds four `std::vector<double>` (about 380 B per move on a 32-bit target, estimated; about 750 KB for a 2 s window of 1 ms moves) against SPEC 5.9's 150 KB for Move objects (option: `std::array<double,4>`); `ToolHeadImpl` has no `stats()`, so `clear_history_time_` stays 0 once `can_pause` is true and trapq history never expires. Deep `StatusVal` copies on every `get_status` (`configfile.cpp:150`, `exclude_object.objects`, the bed_mesh profiles; L:175; FR C-mesh declined) are a cost of the ESP status path.
4. **An upstream leak and an upstream hang in the vendored Klipper C** (mve note `Final-review fixes`; L:289-L:290): `kin_extruder.c:151-155` (`extruder_set_pressure_advance`) unlinks superseded `pa_params` entries with `list_del` and never frees them: 32 bytes each on x86-64, 24 plus heap overhead on the ESP32-S3; with a NaN smooth time every entry but the last is dropped, with finite values each entry whose successor became active before the last flush time minus the half smooth time. Real Klipper 2817b348 leaks the same and no channel shows it. A NaN `SMOOTH_TIME` also hangs step generation at the next flush (`itersolve.c:205-207`; UBSan `signed integer overflow`); on the ESP a typed NaN smooth time hangs the printer exactly as Klipper does. The vendored set is frozen by `refs.sha256`: stage 4 counts the leak in its memory budget or frees the entry in a reviewed local change outside the byte-identical set, and a test never flushes moves after a NaN smooth time is in the C object.
5. **RTTI and exceptions**: 9 `dynamic_cast` or `dynamic_pointer_cast` code lines remain, the ratchet's limit (`kc_check_paths.sh:245`): `spi_bus.cpp`, `tmc_uart.cpp`, `bed_mesh.cpp`, `gcode_move.cpp` (2), `motion_report.cpp`, `stepper.cpp`, `stepper_enable.cpp`, `toolhead.cpp`. The firmware build has RTTI off; RTTI and exceptions on the ESP build (`std::exception_ptr` in `command_error_text`, typed catch clauses) stay the stage 4 decision of SPEC 5.9 (FR B-homing and E-mcu declined).
6. **`py_json` depth**: the caps of 32 (loads) and 34 (dumps) exist for the fiber stacks (C158); stage 4 sizes its stacks with them (deviation 3 below).
7. **NaN text on newlib**: the final review made every Python `%`-format site print `nan` for a sign-bit NaN under glibc (C158); NaN printing elsewhere, the S-record JSON encoder among them, under newlib against glibc and CPython was not reviewed (FR A-motion declined).
8. **The vendored libm under ESP-IDF** (FR F-num declined): no ESP-IDF build of `ph_kc_libm` exists yet; open there: whether ESP-IDF's newlib has a top-level `<endian.h>`, the flags `-ffp-contract=off -fno-fast-math -U__FP_FAST_FMA` in an IDF component, newlib's `scalbn` feeding musl's `fma`, and about 54 KB of duplicated rodata tables (`asincos.tbl`, `utan.tbl` in both the SSE2 and the FMA objects). None of this changes bytes, and none can be checked without that build.

### Standing deviations and residual risks

1. **The K residual risk (contract 1.1 S2).** E and K are not compared before G10, so the error texts and `respond_info` texts of the 42 new scenarios are checked in plan 3 only by the informational K line, which never decides. Measured on the merged tree: `g5 compare k: 40 of 40`, `g6 compare k: 10 of 10` and `g7 compare k: 12 of 12 scenarios equal on K [info]` at HO-B (`ebe09ff`), HO-C (`db3bd5d`) and HO-D (`a066c9a`) (gate note `Merged-tree numbers`), and again in M.2 Step 2 on `ce867c9` (L:282) and on the fixed tree `bfcce46` (the Step 2 outputs). E is compared by no gate: the E rows of the 107 pauses per calibration (msh note; one `<anon>` register/unregister pair per greenlet hand-off, FR gap 12), `idle_timeout`'s reading of `check_busy` and of `toolhead:sync_print_time` (mva note `What the unit tests cannot pin`), whether `_calc_print_time`'s second `toolhead:sync_print_time` fires (it turns on one ulp of `min_print_time > print_time` over `(a - d) + d`; the port evaluates the same IEEE expression in the same order; mva note `What the unit tests cannot pin, and G5 must`) and every other E row show in G5-G7 only through a change of M, T or the projected S. For the 2,000 fuzz programs no K line is computed at all (`g5_cmp.sh --no-k`, `kc_run --channels m,t,s`; contract 8.2 row 8; FR G-gate declined), so their K and E texts are unobserved.
2. **Numeric exclusions: one, `m23`** (`acceptance.json` `numeric_exclusion`; base note `Corpus, references and the re-key`; L:76). Under the `fma` and `all` variants the extruder's `itersolve_generate_steps` (tape row 103, `stepper_kinematics:4`) returns `ERROR_RET`, Klipper sends `emergency_stop` and kc_ref ends `error_exit` (`run=3`); `base`, `pow2mul`, `sumnaive` and `record` equal the base. The cause of the fma abort is UNKNOWN. `m23` is the one corpus id whose pressure-advance walk reaches the reference harness's trapq guard (C145); it stays `accepted: true` and G5 compares it. No P scenario differs under any variant, `p12` with its trig lines included. `w1_cost2` is the only `accepted: false`, by its real-time divergence `{"D21":5,"D22":5}`, not numerically.
3. **`py_json` nesting** (C158; msh MS-D11): `py_json_loads` stops at 32 levels and `py_json_dumps` at 34 (`kMaxDumpNesting` = 32 + 2, so `EXCLUDE_OBJECT_DEFINE JSON=1` lists every accepted `POLYGON` and `CENTER`); the next level throws a non-`CommandError` exception (`Internal error on command:"<CMD>"`, then the internal-error shutdown). CPython 3.12 accepts 33 to about 9,990 levels; exact parity is not reachable while `StatusVal` copy and destruction recurse per level on 256 KB (PC) or 8-32 KB (ESP) fiber stacks. No slicer writes more than 2 levels; the corpus's two `EXCLUDE_OBJECT_DEFINE` lines (`p12`) nest 2.
4. **Smaller deviations a later plan may meet** (each note's `Deviations` holds the full list): `get_rotation_distance`'s int64 member truncates a fractional steps-per-rotation (mvk; Changes 33); `typed_constants` reads `4095.0` as the Int 4095 (mcu deviation 2); `py_json` keeps a lone surrogate in its three-byte form and drops CPython's line and column from its error text (msh MS-D9); `GET_POSITION`, `print_generated_points` and `start_probe` reach objects by class label (`lookup_as`) where Python duck-types (gcm `Deviations`, msh MS-D10); the internal-error text uses the command parsed before the call (run deviation 2); a re-registered command without help keeps Python's old `gcode_help` but shows `{}` here (run deviation 5); `py_float` of a 400-digit text is inf, pinned by `p4gcm_g1_overflow_value_is_inf`, and the text `1e999` cannot reach it because the tokenizer splits the word at the `E` (gcm note `UNVERIFIED, carried forward`; no reference holds such a value); `py_json` rejects integer tokens beyond int64 where Python makes a big int (contract 4.18, tested); the JSON `{}` or `""` as a `POLYGON`, or a JSON bool as a coordinate, is an internal error here where Python iterates it or treats bool as int; a hand-edited profile with `x_count <= 0` or huge counts meets `.at()` errors or signed overflow where Python indexes negatively or uses big ints; a `ph::gc::CommandError` text holding a NUL byte is cut at the NUL when rethrown as `ph::kc::CommandError` (FR C-mesh and B-homing declined; no slicer or corpus input reaches them).

### The critic's 15 coverage gaps (FR; C158)

| Gap | Subject | Where it stands |
|---|---|---|
| 1 | `P4Run` vs `run_scenario` kept in step by hand | open, Plan 4 item 14 |
| 2 | the 42 scenario files vs contract 6.2-6.4 `Isolates` | open, Plan 4 item 14 |
| 3 | the notes and plan docs never reviewed against the code | in part (counts corrected, L:285); Plan 4 Task 0 item 10 |
| 4 | `vectors/num/*.jsonl`, `num.sha256`, `surface.vec` vs generator output | open, Plan 4 item 14 |
| 5 | no error-exit, `p12` or fuzz run under the sanitizers | open, Plan 4 Task 0 item 4 |
| 6 | G5 and G6 merged-tree verdicts predating the msh merge | closed by M.2 Step 2 (L:282, L:294) |
| 7 | SPEC 5.11 guard 9, `NOT_BUILT_LIVE` | open, Plan 4 Task 0 item 3 |
| 8 | round beds, faulty regions, `ADAPTIVE` never compared | open, Plan 4 item 14 |
| 9 | the `named_offsets` transform in no compared scenario | open, Plan 4 item 14 |
| 10 | `BED_MESH_CALIBRATE` with the real probe session | open, Plan 4 item 14 (G10) |
| 11 | `klippy:shutdown` shells swallowed silently | open, Plan 4 item 2 |
| 12 | a design note behind Q12 (greenlet hand-off) | open, Plan 4 Task 0 item 9 |
| 13 | `Move` layout and trapq history in live mode | open, Stage 4 item 3 |
| 14 | `PrinterHeaterBed` and `GCodeMacroObj` status shells | open, Plan 4 item 7 |
| 15 | SPEC 5.5's test of the 15 `rename_existing` bases | open, Plan 4 item 5 |

### Parked minors of the ledger (still open)

Each line gathers what a `Minors parked` or `Parked` line of the ledger left open, with the file:line as the ledger recorded it (the tree of that task). Destination: the plan that next edits the file; gate, guard and harness files: plan 4 Task 0. Items fixed later stand under `### Closed since`; minors about a finished task's report or evidence log are not repeated.

- **T0.2 to T0.13** (L:41, L:42, L:47, L:50, L:54, L:55, L:62, L:75, L:76, L:85, L:89, L:91, L:102): `kc_check_paths.sh:76` writes its limit twice on one line (contract text); F13 discriminates only while the HEAD count equals the literal; M32 is a regression pin, not RED; M35/M36 grep only `FAIL (h:` (add the PC10 text); the `M400` fallback rate is uncounted (`kc_fuzz_moves.py:907`); the private `kc_scn._check_*` are used across modules; Replay ignores a bare `G92` and the E and `_ADJUST` forms of `SET_GCODE_OFFSET` (not emitted); `kc_fuzz_ref.sh` has no usage or format regression test and mode 644; `kc_scn._bytewise` uses surrogateescape where surrogatepass fits; an IndexError on a last-line `M18`/`M84`; `_gline_before` duplicates `Tape.behind`'s scan; `--s-objects` with `s.jsonl` absent on both sides is unpinned; `test_sobjects.py:144` rc unasserted; `--strict` untested for an OBJ difference or a one-sided cfg; `RULES` and `NO_DEFAULT_RULE` are two sources; the `--list` fixture checks a prefix only; `test_new_kinds_have_helper_and_prefix` is vacuous; `variants.py:51` 203-character comment; `record kinds reached by W1` goes to stderr; `g1.sh:565` prints `modules header differs` when nothing was compared; `gc_error_of`'s comment says `what()`, it returns `text()`; `test_surface.py:271` ResourceWarning filter too wide; `kc_screen_p4.sh:178` a helper crash prints no FAIL line; `test_corpus.py:298` pins the six config names, `:265-277` checks four named lines of `p12` only; `bare_*.kcfg:2` copied comment; `HeapContentsCase` depends on heap layout (`test_tapeproxy.py:403, 506-558`) and uses a fixed `$KC_WORK/trapq-guard` dir; `hooks.py:285-288` a HarnessError from `link_trapq_guard` bypasses `hooks.harness_error`; `hooks.py:240-246` guard registry per `HookedLib` instance (latent); `lib.sh:89` string compare of a padded `wc -l`; `lib.sh:2` cites only plan 1 contract 5.4; no automated test of `screen.py summarize --committed` with `numeric_exclusion`; `g0.sh:206-208` `G0_SENS` exit status unchecked; `g0.sh:609, 618` `return 0` became `return 1` in a "text unchanged" region (base note); `g2.sh:550` stale comment; no laptop pin that `G2_T_CMP` still emits the scount line and the `RS!=0||w1` guard; the job name `s2-p4-base-g0-manifest` is shared by T0.13 Step 2(a) and G0 stage 8; the old-32 guard compares with HEAD; `host/test/kc/tape/` is gitignored, so the 74 keyed tapes live only in the worktrees, `run1` and the NAS tar.
- **gate** (L:147, L:186, L:205, L:267, L:284): `g5_lib.sh:99-101` `gx_kv` stale value; `KC_IDS=','` runs zero scenarios, glob expansion (`:150-170`); a second token source and a double parse (`:192-195`, `:132-141`); `:372-374` `exit 0` wording; `g5_run.sh:41` `for f in $files` relies on IFS and globbing; an empty log tail prints `[FAIL: kc_run exit <n>: ]` (`g5_lib.sh:674` and the G.10 site); `gx_run_fields` does not check the kc_run line's id (`:538`); no `${KC_WORK:?}` guard before `rm -rf` in `g5_cmp.sh:74-75` and `g5_fuzz.sh` (`out=$KC_WORK/out`, `:36` at HEAD); `g5_cmp.sh:137` `sunlisted` can pass vacuously; `g5_fuzz.sh:64` a scenario-generator failure shows only on stderr; `gx_judge_fzcmp` rescans the block per id; `GX_DETN=20` with the literal still hard-coded; `test_gate.sh:2627` unquoted `${txt/"$1"/$2}` under bash 5.2's patsub_repl; `[FAIL: no T class]` in fz mode is a text no contract row lists (gate note deviation 4); the canned `gx_nj` does not pin `--sync`/`--cpus`; the G7 canned `gx_jt`/`gx_nj` (about 100 lines) repeat the G5/G6 helpers; fixture gaps (`test_gate.sh:96-116`, `:328-354`, `:410-420`, `:433`, `:470`, `:476-500` always report HO-B present, `:2185-2213`, `:2464-2470`, `:2575`, `:2640`, `:2887` comment; T-class fixtures cover present and absent only); `test_gate.sh:6` header line of 171 characters; the `0 dropped seeds` literal holds only while the pin is 0; gate fix 1's fixture comment says bash writes in 128-byte chunks (wrong; the conclusion holds); a failing `rm` or `mkdir` of the ckpt run string quotes an old log tail (the verdict is still FAIL).
- **run** (L:141, L:161): `run_testenv.h:46` `ru_k` has no direct test; `test_run_cli.cpp:179` the duplicate `--dict` cases check the text, not rc 2; `test_run_gcode.cpp:20` unguarded `c->` after `CHECK(c && ...)`, `:24-25` the `create_gcode_command` K row pinned at gline 0 only; `test_run_loop.cpp:212-234` error routing partly covered; `gcode_loop.cpp:88-92` `first_word` upper-cases again; `test_run_errors.cpp:64, 78` the McuError and need_ack-false checks are partial; Python's `logging.info("Exiting ...")` is not ported (no channel); `test_run_printer.cpp:276-280` the `ru_head` row unused; `p4_testenv.h:79-80` destruction-order comment; the counts block and `write_m` duplicated between `run.cpp` and `run_scenario.cpp` (run deviation 17); the limit recognised by `what()` (deviation 15); no test pins Changes 18's not-startable run; `kc_run_main.cpp` screen gaps (deviation 19) and its try/catch FAIL block duplicated between run and config mode (`:204`, `:303`).
- **wrt** (L:126, L:175): `test_wrt_json.cpp:109-124` edge cases; `chan_json.cpp:51` wording; `tmpfile()` unchecked (`test_wrt_slog.cpp:139`, `test_wrt_tape.cpp:156`); short-write paths untested; `chan_t.h:53` `begin` accepts an empty function; an empty scenario id untested; `chan_t.h:69-83` triple join loop; `chan_s.cpp:74` `<memory>`; `test_wrt_seam.cpp:28` comment, `:46-68` no `L.size()` checks; `chelper.cpp:293, 302` two rows untested, `:105, 193, 253` try/catch rollback unrequested, `:231, 302` negative max, `:399-408` negative n; `test_wrt_roundtrip.cpp:27` dead `Digest dr`; `configfile.cpp:128` `value_or` empty; `configfile.h:6` `<utility>`; `test_wrt_configfile.cpp:32-42` no `[DEFAULT]`, `:43-52` warning order, `:251-257` pending after a throw; wrt note `:61` empty floor cell; `test_wrt_tape.cpp:237-255` edges; `test_wrt_swrite.cpp:149, 162` coverage.
- **sta** (L:125, L:188): `find()->` without a null check (`test_sta_heaters.cpp:161, 165`, `test_sta_webhooks.cpp:140-144`, `test_sta_sysstats.cpp:18-20`); `test_sta_webhooks.cpp:143` vacuous return; `statistics.cpp:45` `mem_file_open_` write-only; `test_sta_template.cpp:176-194` cannot tell `GCodeTemplateObj` from the default; `gcode_macro_obj.h:92` head comment; `sta_testenv.h:114, 116` duplicated TMC text; unused includes in `test_sta_heaters.cpp`; `test_sta_sysstats.cpp:91` counts disconnect rows; sta note `:118`, `:141` wording; the `heaters.h:145-150` heading (L:125).
- **mcu** (L:118, L:159, L:213): `test_mcu_dict.cpp:185-189` conditional key checks; `dictionary.cpp:103-104` label for |n| >= 9e18, `:44` `errors.h` coupling; `test_mcu_status.cpp:17-19` index after a non-aborting size check; `test_mcu_disconnect.cpp:191` absolute count; `test_mcu_rawsend.cpp:12` result ignored, non-zero cq untested; `mcu_model.cpp:98-100` sink lookup fallthrough (D23 design), `:104, 119` double `CLOCK_FREQ` lookup; `test_mcu_tape.cpp:22-23` cannot tell pass-through; `serialqueue_exit`'s t unchecked; the tape-disabled disconnect arm untested; `min_extend_ticks` and `mcu_setup` args unasserted; `mcu_model.h:32` comment; `EpSetup`'s tape parameter never true; `endstop.cpp:107` negative clock wrap; `test_mcu_endstop_run.cpp:51` does not name the failing index; mcu note `:173` (cites `e9b1430`'s `digital_out.cpp:40`), `:100`, `:19` wording.
- **gcm** (L:156): `gcode_move.cpp:46` the coord lambda drops extra elements; `.at()` throws `out_of_range`, not `KcError` (`:57, :70`); a double `toolhead` lookup (`:118-119`); include style (`gcode_move_impl.h:235-236`) and `:182` citation; untested: the not-ready guard of `reset_last_position`, the null `position_source_` `KcError` (`:65, :272`), E with extrude_factor and base, unparsable E/F, the `G92 E` branch (`test_gcm_coords.cpp:148-158`), bare `M220`/`M221`, the early return of `handle_shutdown`; `find()->` without a null check in tests; `test_gcm_move.cpp:141` skew.pos line; gcm note `:66` wording.
- **mod** (L:137, L:220, L:236): `mod_testenv.h:128` an `md_num` tie gives `1e+04`, `:289` the override drops the default, `:300` trailing space; `MdOffRig` movable with this-captures and unguarded indexing (`test_mod_enable.cpp:266-312`); `stepper_enable.cpp:71`, `stepper_enable_impl.h:160`, `force_move_impl.h:2`, `test_mod_idle.cpp:1-4`, `test_mod_report.cpp:29` citations; `stepper_enable.cpp:95` `.at()` where Python raises KeyError; `idle_timeout.cpp:69-82` `check_idle_timeout` branches and the non-Ready `SET_IDLE_TIMEOUT` waketime (`test_mod_idle.cpp:266-271`) untested; `test_mod_force.cpp:34-35, 332, 382-383`; `test_mod_report.cpp:20-45` active-extruder branch and move_time clamps; `motion_report_impl.h:188-191` duplicated name lists; `test_mod_retract.cpp:314, 320` unguarded `ran[2]`; the shaper `as_command_error` branch untested; mod note `:19`, `:27` wording; `test_mod_enable.cpp:275` re-arm coverage, `:286` unused preamble, `:312` a comment that contradicts the assert; `test_mod_idle.cpp:183, 191` coverage.
- **mva** (L:150, L:160, L:228): `mva_testenv.h:378-384` duplicated bodies; `check_busy` with a non-empty lookahead untested; `toolhead.cpp:322` `TimerPtr` comment; `toolhead_impl.h:76` ranges, `:129` comment; the status `dict.update` path untested; `test_mva_move.cpp:32-33, 145`; `move.cpp:76-90` partial-state claim untested; `lookahead.cpp:55-60` raw `Move*`; `test_mva_queue.cpp:352-353` high-buffer branch; `toolhead.cpp:207-210` a `std::function` copy per callback; `test_mva_cmd.cpp:289-295` the `ACCEL_TO_DECEL` clamp and the `MINIMUM_CRUISE_RATIO` override; a weak lazy-flush assertion; `toolhead.cpp:308-310` unchecked `newpos[0..2]`; `test_mva_tmove.cpp:25` (`:161` in L:160) reads `e.back()` without a size check.
- **mvk** (L:134, L:138, L:209): `test_mvk_cart.cpp:18-23` the limits reset is unobservable, `:197-203` no negative-Z or diagonal limits, `:226-228`; `kinematics_impl.h:72` comment; `test_mvk_stepper.cpp:4`, `:156-170` `set_invert_sdir` effect and tape order unasserted; `stepper.cpp:209` negative clock wraps (brief: unreachable), `:297` borrowed `sk_` non-owning; `test_mvk_rail.cpp:9-14`; `rail.cpp:20, 25` duplicated text; the value 64 of `get_past_mcu_position(0.5)` is derived, not measured (mvk note `UNVERIFIED`); the mvk note itself (`db94556`, its only commit, 132 lines): `:58` gives the unmeasured "286 after `sta`" (L:209 cites `:74`); L:209's `:143` "says HO-A where HO-B is meant" points past the end of the note, and the matching text is probably `:127` (the G5 tape compare "after HO-A", while the compare stages need HO-B, `:60`).
- **mve** (L:122, L:131, L:144): `extruder_impl.h:2-4` header comment and comment-only edits; `mve_testenv.h:252-257` `me_cmd` drops the handler's `Step` and joins responses with no separator; `test_mve_status.cpp:20-26` kinds, not values; transitive includes; the default-form error texts untested; the `DummyExtruder` error text differs (out of corpus); `lookup_as<ToolHeadImpl>` against `get_extruder_name`; `test_mve_cmd.cpp:239` weak `pos[3]` check, `:243-280` setup and negative cases; `test_mve_extruder.cpp:40` copies the pad formula, `:47-55` preconditions only (Changes 36), `me_what_of` catches any exception, retraction signs unchecked; `extruder.cpp:97` two `CommandError` namespaces, `:57` NaN comment wording (lines of ME.6 and ME.9).
- **hom** (L:142, L:165, L:167, L:197, L:257): `hom_testenv.h:327-328` duplicated load loop, `:214` `HmEndstop::add_stepper` no-op, `:650, 663` `.at()` throws on rows without the key; citations (`query_endstops_impl.h:27`, `homing_impl.h:168`, `test_hom_probe_status.cpp:235`) and the `manual_probe.cpp:2` header; `test_hom_status.cpp:15` asserts nothing; `test_hom_probe_status.cpp:242-249` ties, mean, empty; `query_endstops.cpp:79` error branch; `test_hom_query_endstops.cpp:18-30, 22`; `probe_model.cpp:93` nullptr after an exhaustive switch; `test_hom_probe_model.cpp:105, 121, 139`; `probe.cpp:128` and `probe_session.cpp:19` `command_error` rethrows `NotPortedError`; `probe_session.cpp:293-297` catch branches; `probe.cpp:157` `QUERY_PROBE` without `probe_` (faithful); untested: `probe.cpp:177` KeyError rendering, extra params, the default `SAMPLES=10`, `last_query`, `TRIGGERED` Int 1, `bound_probe`; median equal to average in the sample sets; `probe_points.cpp:59` the probe looked up twice, `:61` the missing-callback path; `test_hom_probe_points.cpp:356-361`; `homing_move.cpp:291` empty steps give `KcError("max() arg is an empty sequence")` where Python raises `ValueError`, `:305-308` `multi_complete` returns true for an empty completion, `:378` commented `const_cast`; `test_hom_homing.cpp:36-38`; `probe.cpp:129-139` guard texts; `probe.cpp:59-64` `xyz_changed` counts an unchanged NaN as changed; `test_hom_probe_wrapper.cpp:33-37`; `test_hom_probe_it.cpp:41-42` `auto&&` on a temporary's member; hom note `:15` (the 19 sanitizer-build warnings are 11 kjinja and 8 klipper_chelper), `:26` `py_*` for `pynum_*`; `test_hom_manual_probe.cpp:26` the `already_active` test checks the message text through `hm_err_of` (L:197).
- **msh** (L:193, L:217, L:234, L:263): `py_json.cpp:15-18` comment (a UTF-8 byte offset, not CPython's char position); `py_json.cpp:96-150` near-copy of `chan_json.cpp:13-60`; `zmesh.cpp:334, 395, 398, 438-475` `.at()` texts against Python's `list index out of range`; `bed_mesh_impl.h:134` and `bed_mesh.cpp:30` isclose citations disagree; `get_linear_index`'s `py_int` raises for |x| >= 2^63 (B.5); `zmesh.cpp:43, 49` the empty-list text unchecked against CPython 3.12.3; `aliased_ || mesh_matrix_` written three times; `zmesh.cpp:87` a negative `snprintf` return ignored; `bed_mesh.cpp:487` `toolhead_transform()` before connect throws a `KcError` naming `BedMesh.get_position`; `fmt_real` and `fmt2` (`bed_mesh.cpp:56, 63`) and `py_format` (`:135-141`) do one job; `bed_mesh.cpp:570` a `newpos` longer than 4 is accepted where Python's unpack raises; `split_commas` (`bed_mesh.cpp:130` at HEAD) copies `spi_bus.cpp:14`; `list_min`/`list_max` (`bed_mesh.cpp:171, 177` at HEAD) copy `zmesh.cpp:41-53`; `bed_mesh.cpp:269, 281` raise `ph::gc::CommandError`, not `ph::kc::CommandError`; `:526` `KeyError: 'polygon'` against the file's repr convention; `:90-93` the finalize callback is set on every `start_probe`; `:754-755` `x_cnt`/`y_cnt` read after the yield; `skew.cpp:55-61` duplicated `snprintf` idiom with an unchecked return, `:164` `calc_skew` before the null check; `exclude_object_impl.h:290, 317` `toolhead_` no longer read; `named_offsets.cpp:88-89` hard-coded reset events; provenance ranges (`bed_mesh_impl.h:2, 150, 204, 232, 262`); a private `BedMesh::save_profile` forwarder; untested: surrogate pairs and the escapes `\b \f \r \t \/ \"`, int64 bounds, an empty name, an unknown algo, the bicubic yield count, MAP's no-mesh branch, OFFSET's Y axis, the round-bed `update_config`, `ADAPTIVE_MARGIN`, `min_num_of_probes=4`, SAVE to an existing profile, load error conversion, SAVE then LOAD, the finalize error texts, a degenerate `CALC_MEASURED_SKEW` through the command path, the `set_offset` texts, `extruder_adj_ != 0`, a valid plane followed by a malformed one; msh note `:5`, `:23`, `:25` (the 19 warnings are 11 kjinja and 8 klipper_chelper) wording; `test_msh_zmesh.cpp:284` (the no-mesh range result and `set_zero_reference` without a mesh untested), `:298` (`set_mesh_offsets({8.0, nullopt})` cannot tell "nullopt keeps" from "nullopt sets 0"), `:219-231` (the `py_round(z, 6)` values of `get_mesh_matrix` and `get_probed_matrix` unpinned); `test_msh_exclude.cpp:30, 33` (the last `RESET=1` check runs on an already-empty list); `test_msh_bedmesh.cpp:21-44` (`update_status` with a mesh untested), `:224` (`profile_name` unasserted), `:686` comment; `msh_testenv.h:516` `ms_run` never restores the registry; `bed_mesh.cpp:25` and `bed_mesh_impl.h:453` library headers included with quotes; `bed_mesh.cpp:54` forward declarations, `:56` the unreachable `KcError` branch of `param_status`; `test_msh_skew.cpp:23` an unused `auto sk` binding.
- **num** (L:182; num note `Open items`): `gen_streams.py:309-312` `rec_x` inside the sqrt try; JSON integers >= 2^64 parse as float in nlohmann; `numerics_lint` prints `ok (662 sites)` twice in one chain (G1 parses the last line); `e_asin_fma.c` keeps the asin half of glibc's object (61 sites) that nothing calls or tests.

### Plan 1 and 2 defects found and fixed in plan 3

The base note's section of that name, written at T0.14, found none: T0.8 found no plan 2 constructor defect on the five new configs (74 `startable=true`, no C++ change), T0.11 found 0 plan 2 constructor defects and 0 plan 1 decoder omissions, and T0.13 part 2 changed no C++ (G4 74 of 74). The later work found and fixed these. C156 asks for the first one here (L:249); the mcu note does not list it (Plan 4 Task 0 item 10).

1. **Plan 1: the M record of `CommandWrapper::send` kept only 32 bits** (C156; L:246-L:249). Found by HO-B run 2's fuzz compare on `1cfb3d7`: `g5 fuzz compare [FAIL: fuzz compare 92 of 1000 programs equal]`, only classes D10, D11, D12 and D15 (the stepper enable pins' runtime `queue_digital_out`), 3626 FAIL lines, the core's clock equal to the reference's modulo 2^32 (ref `clock=9435770708`, got `845836116`); bytes, `min_clock`, `req_clock` and the tape were equal. Cause: `write_m_jsonl` (`codec/chan_m.cpp`) took every argument from the decode of the bytes, where `PyVlq::decode` masks an unsigned value to 32 bits (Klipper's own parse), because `CommandWrapper::send` kept only the bytes in `McuMsg`; the reference's `py:true` args are the 64-bit integers given to `MessageFormat.encode` (plan 1 contract 4.2). The 40 G5 scenarios never pass 2^32 ticks (about 23.9 s); most fuzz programs do. Fix `b3493fb` on `s4-mcu`, merged as `ebe09ff` `kc: merge mcu fix (plan 3)`: `McuMsg::py_ints` (the frozen plan 1 interfaces `mcu_msg.h` and `chan_m.h` amended), filled by `CommandWrapper::send` and written by `write_m_jsonl` for the integer arguments of a `from_python` record; regression test `p4mcu_digital_m_record_keeps_64_bit_clock` (RED then GREEN). The same fix covers the trsync and endstop sends. The ruling reverses, for `CommandWrapper::send` records only, the bytes-are-the-authority rule of plan 1 amendment 73 and plan 2 Changes 65: text config and init lines (class C), batch members and replayed tape rows keep the decoded values. Verified: `kc_p4_tests` 390 and `kc_p1_tests` 151 passed, all 1000 G5 fuzz programs `kc_cmp: PASS`, G4 74 of 74; then HO-B run 3 `GATE G5: PASS`. Parked minors: Plan 4 item 16.
2. **Plan 2: `mcalc::extruder_base` divided by `filament_area` with a plain `/`** (C158 residual round; L:284 (b), L:285). `host/src/kc/motion/calc.cpp:52` (C158 and L:284 cite `:51`, one line off) computed `def_cross_section / filament_area` where `extruder.py:150` raises `ZeroDivisionError` once the area underflows to 0.0 (filament diameters at or below about 1e-162). Now through `py_div`, with the matching quotient in `extruder.cpp` (`16132d7`) and the underflow test pinning the quotient (`b530cf5`); mve, merged as `cf24f83`. C158 amended 3.2 so that mve could edit that one plan 2 line.
3. **Plan 2: a `Printer` whose construction hook threw left its connect timer behind** (L:284 (c), L:285; run note final-review fixes). At `e9b1430` the constructor registers the connect callback (`printer.cpp:46` then) and then runs the construction hooks with no catch, so a hook that threw left a timer in the caller's reactor that captured the destroyed `Printer`. Fixed in `9208ca9` (run, merged as `85e7257`; test `p4run_printer_hook_throw_unregisters_connect_timer`, RED then GREEN), beside plan 3's own fix of the same class, the chelper slot (`ec83dbe`). The destroy order on that path was approved as it is (L:284).
4. **Plan 1 and 2 gate tooling: the SIGPIPE race under `pipefail`** (C157; L:267, L:271). The idiom `printf ... | grep -q` that failed `fs0899` in `g5_lib.sh` (gate fix `7250598`, merged `9902cdf`) also sat in frozen gate files of the earlier plans: `g4.sh:659` (`g4_judge_cmp_id`, 74 judgements per G4 compare stage), `kc_p10_cluster.sh:228, 763, 765` (the GCH digest checks), `g0.sh:693` (latent) and `g2.sh:517` (theoretical, in the false-PASS direction). Gate fix 2 `a18e45a`, merged as `d870efd`, changed exactly those six lines, with a `test_gate.sh` fixture for `g4_judge_cmp_id`. The lines of the same shape that stay are Plan 4 Task 0 item 5.

Not a plan 1 or plan 2 C++ defect, and found before the base note was written: **plan 1's reference harness had no trapq guard** (C145; `0a582bb`; L:66). T0.9 found it in Task 0, and the base note records it under `Corpus, references and the re-key` as "a fix of the reference harness (`kc_ref`), not a plan 1 or plan 2 C++ defect", outside its defects section. `kc_ref` starts print time at 0, so the extruder's pressure-advance walk (`kin_extruder.c` `pa_range_integrate`, lines 101-107) stepped back past the trapq head sentinel and read foreign heap bytes: the defect that plan 1 amendment 85 guards in the core but not in the harness. `fm0010`'s reference came out different about once in 200 runs, and `MALLOC_PERTURB_=255` reproduced it exactly. `hooks.HookedLib` now pads every trapq with a zeroed move (no C call added, the tape unchanged); of the 74 corpus ids only `m23` takes the walk, and all 74 equal their references with the pad.

Found and not fixed (open above): `py_int` raises for exactly -2^63 (`pynum.cpp:181`, plan 2; Plan 4 item 17); a NaN `SET_IDLE_TIMEOUT` wake time reaches the plan 1/2 reactor's `update_timer` (Plan 4 item 15).

### Closed since

Listed as open by a source above, closed by the result named:

- **HO-A** (run note `Open items`; L:153): after the test-double fix C152 (`40c9396`), `abandoned: tape rows 3 s rows 1` and `p4run_` 69 of 69 on `49c23db`, `g5 ckpt: m21 tape and M classes equal [ok]` (L:199-L:204); the plan-mandated red tests of H.8, H.12 and MA.10 green and G.5 Step 3 run (L:207-L:208). The READY row and the tape-slot install were seen by that m21 tape compare; the clear on a throwing construction is final review fix 3 (`ec83dbe`, `9208ca9`).
- **The integration verdicts the notes carried as UNVERIFIED** (gcm, mcu, mod, mva, mve, mvk, sta, wrt): G5 at HO-B on `ebe09ff` (compare 40 of 40 with `--s-objects toolhead,gcode_move,extruder`, fuzz 1000 of 1000; L:251), G6 at HO-C on `db3bd5d` (10 of 10; L:259), G7 at HO-D on `a066c9a` (12 of 12, fuzz 1000 of 1000; L:272), and again after the msh merge and the fixes (M.2 Step 2 on `ce867c9`, L:282; on `bfcce46` and `ddd0940`, L:289-L:294). These cover sta's heater status 0.0 in every S record and the counted empty-template line (`h07`-`h10`); wrt's `gcode` S provider and the extract rows of the corpus (no unmuted call; the latent case stays open, Plan 4 item 14); mcu's config-phase row order and the D and T classes; mvk's and mve's tape rows; gcm's `home_rails_end` glue, `GET_POSITION` and the `M220` speed bits; mod's scenarios; and FR gap 6. No ledger line closes them item by item: the reading is that the merged-tree PASS lines cover the scenarios the notes name.
- **Q4, a second re-key** (base note `Decisions for the owner` 2): did not arise; NU.13's `tan` and `acos` sweeps (FMA and SSE2) over 1e9 inputs printed mismatches=0 on x86 and aarch64 (L:222). The base note still writes Q4 OPEN.
- **The gate judge race** (msh note `Open items`; C157): gate fix `7250598` (merged `9902cdf`) and gate fix 2 `a18e45a` (merged `d870efd`); `test_gate.sh` 557 checks.
- **G.16 Step 5** (gate note `4. Open`): `d62f5e5` and `c260e8c` (L:276), with the G6 k count, the m21 `t=126`/127 offset and the 553 wording (L:255, L:267).
- **`tools/jogelab-shard.sh`'s laptop `python3 -c`** (num note `Open items`): fixed 2026-12-10 (L:223).
- **FR confirmed findings, all fixed** (C158; L:283): `py_json` unbounded recursion (`f7195d8`, `0a022f5`; deviation 3 above); `calc_move_time`'s plain `/` (`f4c16af`, which also closes the parked `force_move.cpp:31` speed 0, L:137); the decode step of `GCodeIo::process_data` (`ec83dbe`, coverage `9208ca9`); `M112` as a loud shell (`ec83dbe`).
- **FR minors and the critic finding fixed**: the NaN sign at every Python `%`-format site (`d9b4729` mve, `0c65874` mod, `a28540c` gcm, `43602d7` sta, `0fdf0b6` mva, `938fcc5` hom, `ae96f05` msh; also the parked `-nan` items of L:150, L:156, L:167, L:193, L:220, L:234); the three `gcode_move` divisions (`a28540c`); `heater.cpp:87`'s 256-byte cut (`43602d7`); `test_msh_bedmesh.cpp:125`'s three texts (`2da15d5`; the L:37 carry); `printer.cpp:48`'s chelper slot (`ec83dbe`); `VENDORED.md`, `numstream.h`, `pynum.h`, `kc_libm.h` (`189238b`, `8da1fa7`); `g5_lib.sh:634` ckpt out dir (`af63f70`).
- **The residual wave** (L:284-L:285): `firmware_retraction.cpp`'s `F%d` (`4f777ae`; also the parked int-cast UB of L:220); `calc.cpp:52` (C158 and L:284 cite `:51`, one line off) and `extruder.cpp`'s `filament_area` through `py_div` (`16132d7`, `b530cf5`); the connect timer on a throwing hook and the UTF-8 lead-byte coverage (`9208ca9`); the counts of the msh, mod, mva, mve and hom notes (`df3fc20`, `0014fc0`, `0b35796`, `4df84e0`, `c871648`); `test_msh_zmesh.cpp:70` no longer pins the `BED_MESH_OFFSET X=-nan` text that Klipper cannot print (`48d3967`; L:284 (d), L:285).
- **The M.2 Step 2 sanitizer FAIL** (L:289-L:292): `p4mve_cmd_pa_nan_prints_unsigned` no longer drives the upstream leak (`4bd2f1b`, `85f8248`, merged `ddd0940`); the leak and the hang themselves stay open under Stage 4 item 4.
- **msh `calc_lagrange`** (L:192): `py_div` in `1b659da` (C153).
- **PH12** (many scenarios per `kc_ref` process; base note `Deferred list`, C §9 `Deferred`): replaced by `kc_fuzz_ref.sh` for the fuzz stages; the per-scenario `kc_ref_all.sh` stays.
- **Smaller items closed by a later task**: the `kc_gate.sh` header (L:58; T0.12); the comment at `host/test/kc/p3/test_mcu_model.cpp:130` (run note `Open items`, recorded from `s4-run`'s older tree), which now names `p4mcu_disconnect_` (mcu U.4 `e8b813d`, merged with the mcu A-set `e9e7dab`); `gcode_move_impl.h:3-4` (L:156), which now reads "since GM.10 none is a shell" (GM.10 `5e0161a`, the last commit to touch the file); the link-guard note (L:59; base note `Skeleton`); `test_gate.sh:3-6` header (L:89; G.12); the RU.2 duplicated flag loop (L:141; RU.11); the `toolhead.cpp:344` placeholder (L:150; MA.9); `hm_hex` (L:142; H.10); `probe.cpp:47, 52` hand-built gcmds (L:142, L:165; H.13); `gcode_macro_obj.h:114` `printer_` (L:125; used since ST.8); `mcu_model.h`'s `handle_disconnect` comment (L:118; `:145` names the clear); the watch item on `test_mva_tmove.cpp`'s `e.back()` (L:160 cites `:161`; the file has 28 lines and the call is at `:25`): whether GM.2's E row changes `e.back()`, closed at HO-A by `p4mva_` 54 of 54 on `s4-mva` with HO-A merged (`2cf2598`, L:207; the missing size check before `e.back()` stays, mva line of the parked minors); T0.9's G.3/G.14 dropped-seed wiring (L:75; `0 dropped` in G5 and G7, L:146, L:272); G.11 Step 3 and the HO-B live lines (L:185; superseded by the merged-tree G5 PASS, L:251).
- **Accepted, not open**: the destroy order of `printer.cpp:62` on the throwing path (approved by the re-review, L:284).
- **Step 3 opened one environment item and closed none.** The gate's own jobs left 40 build directories on `jogelab-vm`'s 30 GB root file system during the all run; the disk filled, the G7 run job failed with `No space left on device` and Slurm drained the node. The clean-up of contract entry 155 and the owner's go-ahead fixed it for this run; nothing in the gate removes the directories itself, so a longer run of several gates on one VM can fill the disk again. Step 3 gave the first plan 3 verdicts for G0 to G4 and GCH, and the Xtensa soft-double bit-exactness is shown (no GCH fallback was needed).
