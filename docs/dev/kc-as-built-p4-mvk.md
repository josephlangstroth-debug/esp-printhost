# Stage 2 kc: as built, plan 3 mvk track (P4)

Written by Task MK.9 on branch `s4-mvk` (tasks MK.1 to MK.8 reviewed and committed). Every number below was printed by a cluster job named beside it, or is copied from the task reports of MK.1 to MK.8 with text filters only. The laptop ran git, text filters and `kc_check_paths.sh`; every compile and test ran on the jogelab cluster. Contract means `docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 152 ("Changes N" is an entry of its last section).

The branch holds three merges besides its own commits: the HO-0 hand-off `cbbc7aa` (the fork point), the exchange X1 `53bb570` (`kc: exchange s4-mva into s4-mvk`: mva's `Move`, `limit_speed` and `move_error` of MA.6, which MK.8 needs) and the HO-A hand-off `402c01b` (`stage2-core` `fc32b09`, every A-set and gate A). MK.1 is the A-set of this track (merged into `stage2-core` as `e7907f5`); MK.2 to MK.9 are its second part, the first of the three motion-core merges (mvk, mva, mve) before HO-M.

## Merge readiness (contract 2.1 last paragraph, 8.4)

The verdicts below were taken on the clean committed tree `402c01bf596338da2c4b31077cf444e3ada9c466` (the HO-A merge, whose first parent is the MK.8 commit `ba335fa`). This note is the only later commit, and it is docs only.

| Check | Command (shorthands of the track context) | Result |
|---|---|---|
| Old executables and the group | MK.9 Step 1, `JW JT --name s2-p4-mvk-final` (job 10125, `jogewindows`) | `kc_t0_tests` `6 passed, 0 failed, 0 skipped`; `kc_p2_tests` `67 passed, ...`; `kc_p3_tests` `337 passed, ...` (the T0.1 floors of `kc-as-built-p4-base.md`); `kc_p4_tests` `261 passed, 0 failed, 0 skipped`; `./kc_p4_tests p4mvk_` `25 passed, 0 failed, 0 skipped`; listed `p4mvk_` names `25`; listed names that are not this track's `236` (the two `p4t0_` names and the A-set tests HO-A put in the branch), so 261 = 25 + 236; no compiler warning in the build |
| `kc_p1_tests` | `JV JT --name s2-p4-mvk-ut --target kc_p1_tests` (job 10118, `jogelab-vm`, which sees `/shared` for the two W1 replay tests) | `132 passed, 0 failed, 0 skipped` (T0.1's 131 plus T0.3's PR9 test, Changes 112) |
| Sanitizers | MK.9 Step 2, `JW JT --name s2-p4-mvk-san` (job 10128, `-DKC_SANITIZE=ON`) | `asan-init kc_p4_tests 1`; `./kc_p4_tests p4mvk_` last line `25 passed, 0 failed, 0 skipped`; 0 lines with `AddressSanitizer` or `runtime error:` in the job output |
| Config-phase regression | `KG G4 --only 4,5,6,11` | `g4 pi: 74 private homes built [ok]`, 74 `g4 run <id>: ... [ok]` lines (`m01`: `objects=45 settings=98 events=202 k=1 startable=true`; `c00`: `objects=278 settings=904 events=1100 k=1 startable=true`), `g4 compare: 74 of 74 scenarios equal [ok]` (the 32 old ids among them), the old floors exact (`old compile-commands: 320 kc commands`), no `[FAIL`; last line `gate: stages 4,5,6,11 done (partial run, no verdict)`. The constructor edits of `CartKinematics` (the `_motor_off` lambda keeps its label, the dual-carriage refusal is never reached) and the bodies of `rail.cpp` and `stepper.cpp` leave the config phase byte-identical |
| Guard | `bash host/tools/kc_check_paths.sh` | `kc_check_paths: ok (10 checks, 1 stubs)`; the RTTI count of MK.6 Step 4 (`git grep -n -E 'dynamic_(pointer_)?cast' -- host/src/kc host/include/ph/kc`, comment-only lines dropped, `wc -l`) prints `10` |
| Branch gate | `KG G5 --branch` | gate A's `g5.sh` (HO-A brought it): `inputs`, `build`, `pi`, `paths`, `old` end `[ok]`; stage 3 prints `g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]` and `g5 unit p4mvk: 25 passed, 0 failed, 0 skipped [ok]`, the other groups a partial note; `ckpt` runs in full (HO-A is in the history): `g5 ckpt: m21 ran, end=eof_restart, t=126 rows [ok]` and `g5 ckpt: m21 tape and M classes equal [ok]`; `run`, `compare`, `fuzz`, `sanitizers` print `g5 <stage> partial (needs the gate track) [ok]` (their bodies are gate B's; see below); no `[FAIL`; last line `GATE G5: PASS (partial: g5 unit needs p4run p4wrt p4mva p4mve p4gcm p4mod p4mcu p4sta, run, compare, fuzz, sanitizers)` |

Stages 1 to 5 of `KG G5 --branch`:

```
g5 inputs: 74 scenarios [ok]
g5 inputs: refs.sha256 holds 74 scenario keys [ok]
g5 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g5 inputs: 74 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]
g5 inputs: fuzz moves: 1000 seeds, generator deterministic [ok]
g5 inputs: fuzz moves: 0 dropped seeds match the pin [ok]
g5 build musl: kc_p4_tests [ok]
g5 build glibc: kc_run [ok]
g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]
g5 unit p4mvk: 25 passed, 0 failed, 0 skipped [ok]
partial note: g5 unit needs p4run p4wrt p4mva p4mve p4gcm p4mod p4mcu p4sta (cross-track stage not run on a branch) [ok]
g5 pi: 41 private homes built [ok]
g5 ckpt: m21 ran, end=eof_restart, t=126 rows [ok]
g5 ckpt: m21 tape and M classes equal [ok]
```

The `paths` and `old` lines:

```
paths kc_check_paths: ok (10 checks, 1 stubs) [ok]
paths clean tree [ok]
paths head 402c01bf596338da2c4b31077cf444e3ada9c466 [ok]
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
old compile-commands: 320 kc commands [ok]
```

Stages 6 to 9 print `partial (needs the gate track)` instead of the brief's `needs HO-B`: the branch holds gate A's `g5.sh`, which fills `inputs`, `build`, `unit`, `pi`, `ckpt`, `paths` and `old` only (contract 2.1, gate row); the four other stage bodies are gate B's (G.6-G.11) and still the T0.12 stubs here. Either text is partial and the verdict line is the same `GATE G5: PASS (partial: ...)`. The compile-commands count is 320 (286 after `sta`; HO-A brought the test files of the other A-sets).

What this branch cannot show (8.4): stages `run`, `compare`, `fuzz` and the `kc_run` part of `sanitizers` need HO-B. This track's first integration verdicts are the controller's: HO-M's `p4mvk_` group on the merged tree and, at HO-B, the G5 scenarios `m03`, `m06`, `m18`, `m20`, `m24`, `m25`, `m33`, `m34`, `m35`, `m37`, whose moves reach `check_move`, `set_position`, `get_status` and the stepper position arithmetic.

## Tests

25 `p4mvk_` tests in three files (1 env, 10 cart, 10 stepper, 4 rail; contract Changes 74 and 90):

- `host/test/kc/p4/test_mvk_cart.cpp` 11: `p4mvk_env_kinematics_of_the_fixture` (MK.1), `p4mvk_cart_motor_off_event_row_and_no_throw` (MK.1), four of MK.7 (`calc_position_by_rail_name`, `set_position_sets_rails_and_limits`, `note_z_not_homed_and_motor_off`, `get_status_shape`) and five of MK.8 (`check_move_unhomed_text`, `check_move_range_texts`, `check_move_xy_passes_unchanged`, `check_move_z_limit_speed`, `check_move_untouched_axes_are_not_checked`, the Review Focus 4 pin).
- `host/test/kc/p4/test_mvk_stepper.cpp` 10: four of MK.2 (`set_position_keeps_mcu_position`, `mcu_to_commanded_position_formula`, `calc_position_from_coord_per_axis`, `axis_flags_oid_and_radians`), one of MK.3 (`past_position_before_during_after`), two of MK.4 (`rotation_distance_keeps_mcu_position`, `dir_inverted_event_and_state`), three of MK.5 (`borrowed_kinematics_swap_and_restore`, `active_callbacks_run_once_with_first_active_time`, `active_callback_added_during_run_is_kept`).
- `host/test/kc/p4/test_mvk_rail.cpp` 4 (MK.6): `set_position_every_stepper`, `aliases_use_the_primary_stepper`, `endstop_dispatch_through_the_virtual_accessor`, `endstop_unknown_pin_type_text`.

Every name holds `p4mvk_` once, at position 0; every helper sits in an anonymous namespace. Under ASan and UBSan all 25 pass (job 10128).

## Frozen interfaces as built

`host/src/kc/motion/kinematics_impl.h`, `CartKinematics` (contract 4.17; K/kinematics/cartesian.py):

```cpp
std::vector<double> calc_position(const std::map<std::string, double>& stepper_positions) const;   // :54-60, the rail names in x, y, z order; a missing name is std::out_of_range (Python's KeyError)
void set_position(const std::vector<double>& newpos, const std::vector<int>& homing_axes);          // :67-75, every rail, then limits_[axis] = that rail's range for each homing axis
void note_z_not_homed();                                                                            // :76-78, limits_[2] = (1.0, -1.0)
void check_move(Move& move);                                                                        // :110-123, check_endstops when x or y is out, return when axes_d[2] == 0, else check_endstops and limit_speed(max_z_velocity * z_ratio, max_z_accel * z_ratio)
StatusVal get_status(double eventtime) const;                                                       // :124-130, homed_axes (the letters with l <= h), axis_minimum, axis_maximum (two coords)
// private
std::vector<std::pair<double, double>> limits_ = {{1.0, -1.0}, {1.0, -1.0}, {1.0, -1.0}};          // :51
void check_endstops(Move& move) const;                                                              // _check_endstops :101-109, only the axes the move changes: "Must home axis first" when unhomed, else move_error()
```

`_motor_off` (:99-100) is the lambda of the constructor registered for `stepper_enable:motor_off` under the unchanged label `lbl::CartKinematicsMotorOff`: `limits_.assign(3, {1.0, -1.0})`; its `print_time` argument is not read (MK.1).

`host/src/kc/motion/stepper_impl.h`, `McuStepperImpl` (contract 4.17, 4.11; K/stepper.py):

```cpp
int get_oid() const override;                                                     // :106-107 (MK.2), McuStepper's virtual that mcu's endstop and trsync bodies read
void set_position(const std::vector<double>& coord);                              // :132-137 (MK.2), the mcu position is kept across the kinematics' set_position
double mcu_to_commanded_position(int64_t mcu_pos);                                // :157-158 (MK.2), mcu_pos * step_dist - mcu_position_offset
double calc_position_from_coord(const std::vector<double>& coord);               // :128-131 (MK.2), itersolve_calc_position_from_coord
bool is_active_axis(char axis);                                                   // :231-234 (MK.2)
bool units_in_radians() const;                                                    // :61-63 (MK.2)
int64_t get_past_mcu_position(double print_time);                                 // :152-156 (MK.3), print_time_to_clock, then stepcompress_find_past_position
void set_rotation_distance(double rotation_dist);                                 // :112-117 (MK.4), position, step distance, set_stepper_kinematics of the current kinematics, position restored
std::pair<double, int64_t> get_rotation_distance() const;                         // :110-111 (MK.4), (rotation_dist, steps_per_rotation)
void set_dir_inverted(bool invert_dir);                                           // :120-127 (MK.4), no change no call; else stepcompress_set_invert_sdir, then the event stepper:set_dir_inverted with object = static_cast<McuStepper*>(this) (Changes 127)
std::pair<bool, bool> get_dir_inverted() const;                                   // :118-119 (MK.4), (invert_dir, orig_invert_dir)
chelper::StepperKinematics* set_stepper_kinematics_borrowed(chelper::StepperKinematics& sk);   // F2 0.10, :167-176 with ForceMove's shared kinematics (MK.5); not kept in the owned list, put back with set_stepper_kinematics(already_owned)
// private
int orig_invert_dir_;                                                             // MK.4: the dir pin's inversion at construction (orig_invert_dir of the constructor)
```

`host/src/kc/motion/rail_impl.h`, `PrinterRail` (K/stepper.py:309-311, 419-421; MK.6): `set_position(coord)` sets every stepper in order; `get_commanded_position()` and `calc_position_from_coord(coord)` are the aliases of the primary stepper (`steppers_.front()`). The two dispatch functions of `rail.cpp`, `endstop_add_stepper` and `endstop_position`, reach the endstop protocol through `PinObject::as_endstop()` (contract 4.12): `McuEndstop` and the probe's `ProbeEndstopWrapper` answer with themselves, any other pin object with `nullptr`, which keeps plan 2's `KcError("PrinterRail: the endstop object of this pin type is not supported")`. The four `dynamic_cast` lines they held are gone and the RTTI literal of `kc_check_paths.sh` is 10 (14 at `e9b1430`; Changes 35, 53).

`host/test/kc/p4/mvk_testenv.h` (Changes 29, 32, 111): the `kMk*` config constants (three rails of range 0 to 180, a z rail with a real endstop and no probe, `kMkX1` for a second x stepper), `MkFixture` (a copy of plan 2's `MotionFixture` over `p4_testenv.h`), the recording doubles `MkWebHooks`, `MkMacro`, `MkHeater`, `MkHeaters`, `MkDummy`, `MkErrorMcu`, and the helpers `mk_what_of`, `mk_delta` and `mk_stepper` (defined once, here; MK.2 and MK.6 use it). Header-only, every type in an anonymous namespace, every free function inline.

## Retired and renumbered shells

- Retired (the line numbers of `e9b1430`): `stepper.cpp:198, 200, 202` (`MCU_stepper.set_position`, `.get_past_mcu_position`, `.mcu_to_commanded_position`: MK.2, MK.3) and `kinematics.cpp:35` (the `motion_shell_event` of `CartKinematics._motor_off`: MK.1). The T0.7 stubs of plan 3 that this track owned in `kinematics.cpp` (`calc_position`, `set_position`, `note_z_not_homed`, `check_move`, `get_status`), `stepper.cpp` (`calc_position_from_coord`, `is_active_axis`, `units_in_radians`, `set_rotation_distance`, `get_rotation_distance`, `set_dir_inverted`, `get_dir_inverted`, `set_stepper_kinematics_borrowed`) and `rail.cpp` (`set_position`, `get_commanded_position`, `calc_position_from_coord`) all have their real bodies. The home functions of `CartKinematics` stay T0.7 stubs of hom's file `kinematics_home.cpp`.
- Renumbered: the `[dual_carriage]` refusal `NotPortedError("CartKinematics.__init__", 3)` (`kinematics.cpp:29` at `e9b1430`) is now plan 5 (MK.7; contract 7.1, Changes 34). Plan 2's as-built note `docs/dev/kc-as-built-p3-motion.md:110` still says plan 3; it is a historical record and was not edited.
- Plan 2 tests edited (contract 3.8, each in the commit of its code): the three pin lines of `motion_stepper_shells` in `host/test/kc/p3/test_motion_stepper.cpp` were deleted (MK.2 two, MK.3 one; the test keeps its name and its two no-throw checks, its comment says no shell remains) and line 152 of `host/test/kc/p3/test_motion_toolhead.cpp` pins `CartKinematics.__init__: plan 5` (MK.7). `kc_p3_tests` stays 337 and its `motion_` group 82.

## Deviations

- `get_rotation_distance`'s second member is `int64_t`, as contract 4.17 spells it, while Python's `_steps_per_rotation` is a real (K/stepper.py:290 can make it fractional); the cast truncates. The only caller, K/kinematics/extruder.py:121, ignores the second member, so nothing observes it (Changes 33).
- Not ported, because no corpus path reaches them: `update_limits` (cartesian.py, idex only), `dump_steps` (K/stepper.py) and `note_homing_end` (K/stepper.py; file mode skips it). None is declared, so a later plan that needs one adds it.
- The test fixture is a copy of plan 2's `MotionFixture` in `mvk_testenv.h` instead of an include of plan 2's `motion_testenv.h`: the duplication that contract Changes 29 mandates (Changes 111).
- Stale comments, left because no brief of this track listed the lines: `host/src/kc/motion/stepper_impl.h` line 3 and the section comments above `set_position` (`// ---- shells (plan 3) ----`) and above `calc_position_from_coord` (the T0.7 stub wording) describe bodies that are real since MK.2 to MK.5; `host/src/kc/motion/rail_impl.h:57` still names the T0.7 stubs; the comment on line 151 of `test_motion_toolhead.cpp` still says "a shell of plan 3" above the plan 5 pin. Comments only; no behaviour depends on them.

## UNVERIFIED, carried forward

- The exact tape row order of `set_position`, `set_rotation_distance` and `set_dir_inverted` (the itersolve and stepcompress calls of contract 5.2) is checked only by the G5 tape compare of `m01`-`m37` after HO-A, on the merged tree, because the tape seam is `wrt`'s. The unit tests pin the positions and state, not the rows.
- The value 64 of `get_past_mcu_position(0.5)` in MK.3's test is derived from the brief's step arithmetic, not measured against a Klipper reference.

## Cluster jobs of MK.9

`s2-p4-mvk-final` (job 10125, `jogewindows` 8/9000), `s2-p4-mvk-ut` (job 10118, `jogelab-vm` 4/3000, `kc_p1_tests`), `s2-p4-mvk-san` (job 10128, `jogewindows` 8/9000), and the gate jobs of `KG G4 --only 4,5,6,11`, `KG G5 --branch` and `KG G5 --branch --only 10` (prefix `s2-p4-mvk-`).
