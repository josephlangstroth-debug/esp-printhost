# Stage 2 kc: as built, plan 3 mve track (P4, PrinterExtruder runtime, ExtruderStepper commands, DummyExtruder)

Written by Task ME.10 on branch `s4-mve`, the close of the track (ME.1 to ME.9, checked here; the track has no A-set). Every number below was printed by a cluster job (names in `### Cluster jobs`) or by a text filter on the committed tree `73decb5` (ME.10 Step 1, the tree the verdicts were taken on); this note is the only other file ME.10 adds. Contract means `docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 152. `K/` is Klipper 2817b348's `klippy/`.

Source: `host/src/kc/motion/extruder.cpp` (the runtime of `K/kinematics/extruder.py` 41-133, 188-250, 276-303) and its private header `host/src/kc/motion/extruder_impl.h`; tests `host/test/kc/p4/test_mve_status.cpp`, `test_mve_cmd.cpp`, `test_mve_extruder.cpp` with the helper header `host/test/kc/p4/mve_testenv.h`; one plan 2 test edited under contract 3.8 (`host/test/kc/p3/test_motion_extruder.cpp`, `motion_extruder_rows`).

Commits of the track: `c828b5c` ME.1 (extruder status and the mve fixture), `13b3b4b` ME.2 (`SET_PRESSURE_ADVANCE`), `10f4037` ME.3 (`ACTIVATE_EXTRUDER`), `fcc9a81` ME.4 (zero guard test of the first extruder flush), `6c8e1d0` ME.5 (`SET_EXTRUDER_ROTATION_DISTANCE`, after the exchange X2 `6985897`), `075b2c3` ME.6 (`SYNC_EXTRUDER_MOTION`), `80e1a55` ME.7 (`check_move`, after the exchange X1 `0a6fd84`), `de00df7` ME.8 (`calc_junction` and the dummy extruder), `3fc75fc` ME.9 (`move`); HO-A received as `f61327b`; `73decb5` ME.10 Step 1 (the tightened switch test) and this note.

## Frozen interfaces

### `extruder_impl.h`, `ExtruderStepper` (contract 4.17)

Public members added by the track, beyond the plan 2 constructor, accessors and `handle_connect`:

- `StatusVal get_status(double eventtime) const` (`extruder.py:45-48`): a dict `pressure_advance`, `smooth_time` (two reals), `motion_queue` (None or a string), in that order.
- `const std::optional<std::string>& motion_queue() const` (`:23`, the attribute `self.motion_queue`; the private member `motion_queue_`, empty until `sync_to_extruder` sets it).
- `void sync_to_extruder(const std::string& extruder_name)` (`:52-65`): `flush_step_generation` first; `""` is `set_trapq(None)` and `motion_queue` None; a name that is no object or whose class label is not `PrinterExtruder` throws `ph::kc::CommandError("'<name>' is not a valid extruder.")`; otherwise `set_position([last_position, 0., 0.])`, the extruder's trapq, and `motion_queue` the name.
- `void cmd_default_set_pressure_advance(ph::gc::GCodeCommand&)` (`:85-92`): the active extruder's `ExtruderStepper`; `Active extruder does not have a stepper` and `Unable to infer active extruder stepper` are `ph::gc::CommandError`; then the named body.
- `void cmd_set_pressure_advance(ph::gc::GCodeCommand&)` (`:93-104`): `ADVANCE` (minval 0.) and `SMOOTH_TIME` (minval 0., maxval .200), each defaulting to the current value, the private `set_pressure_advance` (`:66-83`, plan 2), then `pressure_advance: %.6f\npressure_advance_smooth_time: %.6f`.
- `void cmd_set_e_rotation_distance(ph::gc::GCodeCommand&)` (`:106-126`): `DISTANCE` read with `get_float_opt`; zero is `Rotation distance can not be zero`; a negative value inverts the original direction (`get_dir_inverted().second`); then `flush_step_generation`, `set_rotation_distance`, `set_dir_inverted`; without `DISTANCE` the current distance; the reported value is negated when the direction is inverted (`%0.6f`).
- `void cmd_sync_extruder_motion(ph::gc::GCodeCommand&)` (`:128-132`): `MOTION_QUEUE` (required, may be empty), `sync_to_extruder`, then `Extruder '<name>' now syncing with '<ename>'`.

The four mux registrations of the constructor (plan 2 order, help texts and labels unchanged) now call these members through lambdas that return `ph::gc::Step::done()` (D21).

### `extruder_impl.h`, `PrinterExtruder` (contract 4.17)

- `Printer& printer_` (private, first member, set by the constructor): the commands and `cmd_activate_extruder` reach the toolhead through it.
- `StatusVal get_status(double eventtime) override` (`:190-195`): the heater's status, `can_extrude`, then the stepper's three keys set in their order (`dict.update`: `StatusVal::set` keeps the place of a present key).
- `void cmd_activate_extruder(ph::gc::GCodeCommand&)` (`:276-284`): the active extruder answers `Extruder <name> already active`; otherwise `Activating extruder <name>`, `flush_step_generation`, `set_extruder(*this, last_position)`, then the event `extruder:activate_extruder` (whose handler is gcm's real `GCodeMove._handle_activate_extruder` since HO-A).
- `void check_move(Move&) override` (`:204-230`): `Extrude below minimum temp` when the heater cannot extrude; an extrude-only or retraction move (`axes_d[0] == 0. && axes_d[1] == 0.`, or `axes_r[3] < 0.`) longer than `max_extrude_only_distance` is `Extrude only move too long (%.3fmm vs %.3fmm)`, otherwise `limit_speed(max_e_velocity * inv_extrude_r, max_e_accel * inv_extrude_r)` with `inv_extrude_r = py_div(1., fabs(axis_r))`; an extrusion above `max_extrude_ratio` passes when tiny (`axes_d[3] <= nozzle_diameter * max_extrude_ratio`) and is `Move exceeds maximum extrusion (%.3fmm^2 vs %.3fmm^2)` otherwise. Each error is `ph::kc::CommandError` (`printer.command_error`), with the config hint line of the Python.
- `double calc_junction(const Move& prev_move, const Move& move) override` (`:231-235`): `py_pow2(py_div(instant_corner_v, fabs(diff_r)))` when the extrusion ratio changes (`numerics_sites.txt` row `kinematics/extruder.py:234`), else `move.max_cruise_v2`.
- `void move(double print_time, Move& move) override` (`:236-250`): `trapq_append` on the extruder trapq with `accel`, `start_v`, `cruise_v` each `move.<x> * axis_r` (Python's order), the pressure-advance flag 1.0 only for `axis_r > 0.` with XY motion, then `last_position = move.end_pos[3]`.

### `DummyExtruder` (declared in `toolhead_impl.h`, bodies in `extruder.cpp`; `K/kinematics/extruder.py:287-303`)

- `check_move`: `throw move.move_error("Extrude when no extruder present")` (`:292-293`).
- `calc_junction`: `move.max_cruise_v2` (`:296-297`).
- `move`: `KcError("DummyExtruder.move: unreachable, check_move raises first")`: Klipper's `DummyExtruder` has no `move`; its `check_move` raises first, so `toolhead.py:355-356` never reaches it.
- `get_name`: `""` (`:298-299`), a function-local static.

### `mve_testenv.h` (contract 3.7, Changes 29)

Header-only, no test names; every name sits in one anonymous namespace with the prefix `Me`, `me_` or `kMe`:

- The config texts `kMeBody` (plan 2's `kBody`), `kMeExt` (plan 2's `kExtruder`), `kMeExtDefaults` (without the three extrude-only lines), `kMeExt1` and `kMeNoStepper`.
- The fakes `MeWebHooks`, `MeMacro`, `MeHeater` (its status and its extrude flag set by a test), `MeHeaters`, `MeDummy`, `MeErrorMcu` and the factories `me_dummy_factory`, `me_error_mcu_factory`; `MeFixture` (plan 2's `MotionFixture` standing in for the read_config steps, with the SKR 2 dictionary; `mcu`, `identify`, `connect`, `webhooks`, `rows`, `th`, `ex`).
- `me_heater`, `me_what_of`, `me_delta` (the E rows after a snapshot), `me_spy` (an extra step generator that records each `flush_time`), `me_cmd` (one command line through the registry: the first word is the command, every further word `KEY=value`, so no reparse is needed, Changes 102).

`test_mve_extruder.cpp` keeps its own anonymous helpers `kMeTrapqPad`, `me_move_of`, `me_chk`, `me_pulls`.

## Measured numbers

Each test line ends `<n> passed, 0 failed, 0 skipped`.

- Step 1, the tightened test (job `s2-p4-mve-ut`, `jogewindows`, musl, Slurm 10114): `./kc_p4_tests p4mve_cmd_activate` 2.
- Step 1, the units (job `s2-p4-mve-final`, `jogewindows`, Slurm 10129), the counts corrected to HEAD after the final-review wave (`grep -c 'KC_TEST(p4mve_'` over the three files, confirmed by the `--list` run of job `s2-p4-mve-rw-1`, `jogewindows`, Slurm 11051): `kc_t0_tests` 6, `kc_p2_tests` 67, `kc_p3_tests` 337 (T0.1's counts, unchanged at HEAD); `kc_p4_tests` 539; `./kc_p4_tests p4mve_` 36; `--list | grep -c ^p4mve_` 36; `--list | grep -c ^p4t0_` 2 (n0 = 2); `--list | grep -vc ^p4mve_` 503 (t = 503: the `p4t0_` names and the other tracks' tests of the merged plan 3), so 539 = 36 + 503. `kc_p1_tests` 151 at HEAD (job `s2-p4-mve-rw-2` on `jogelab-vm`, Slurm 11053; 132 at Step 1, job `s2-p4-mve-ut`, Slurm 10123).
- The 36 `p4mve_` tests by file: `test_mve_status.cpp` 3, `test_mve_cmd.cpp` 18, `test_mve_extruder.cpp` 15.
- Step 2 (job `s2-p4-mve-san`, `jogewindows`, `-DKC_SANITIZE=ON`, Slurm 10145): `asan-init kc_p4_tests 1`; `./kc_p4_tests p4mve_` ends `32 passed, 0 failed, 0 skipped` (the 32 tests of that commit; 36 at HEAD, not rerun under the sanitizers); no `AddressSanitizer` or `runtime error:` line (the zero guard test of ME.4 is part of it).
- Step 3: `KG G4 --only 4,5,6,11` printed no `[FAIL` and every stage ended `[ok]`: `g4 pi: 74 private homes built`, 74 `g4 run <id>` lines (each `startable=true`), `g4 compare canary: self-compare pass, E mutation rejected, settings mutation rejected`, `g4 compare: 74 of 74 scenarios equal` (the E rows of the 32 old ids byte-identical: the constructors' registrations this track edited are unchanged), and stage 11: ctest total 9 at 100 %, skipped 0, `ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` 936, `gcode_rt_diff` 106, `cfg_tests` 34169, `old nm ph::kc none`, `old compile-commands: 322 kc commands`.
- Step 4: `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (10 checks, 1 stubs)`; the RTTI count is 14, the ratchet literal of this tree (`mvk`'s lowering to 10 is not in this branch: the exchange X2 brought `mvk` up to MK.4 only); this track adds no `dynamic_cast` (`command grep -c dynamic_cast host/src/kc/motion/extruder.cpp` prints 0) and `command grep -c NotPortedError host/src/kc/motion/extruder.cpp` prints 0. `KG G5 --branch` on the clean committed tree `73decb5`, with the gate track's gate A `g5.sh` in the history (G.2 to G.4: `inputs`, `build`, `unit`, `pi`, `ckpt` real; `run`, `compare`, `fuzz`, `sanitizers` still the T0.12 stubs): `inputs` ends `[ok]` (74 scenarios, 74 scenario keys, manifest `0 unkeyed 0 missing 0 stale`, fuzz moves 1000 seeds deterministic, 0 dropped seeds match the pin); `build` prints `g5 build musl: kc_p4_tests [ok]` and `g5 build glibc: kc_run [ok]`; stage 3 prints `g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]` and `g5 unit p4mve: 32 passed, 0 failed, 0 skipped [ok]` (32 at `73decb5`; 36 at HEAD) and the partial note `g5 unit needs p4run p4wrt p4mva p4mvk p4gcm p4mod p4mcu p4sta`; `pi` prints `g5 pi: 41 private homes built [ok]`; HO-A is in the branch, so `ckpt` runs in full: `g5 ckpt: m21 ran, end=eof_restart, t=126 rows [ok]` and `g5 ckpt: m21 tape and M classes equal [ok]`; `run`, `compare`, `fuzz` and `sanitizers` each print `g5 <stage> partial (needs the gate track) [ok]` (the stub text, not `needs HO-B`: gate B, which fills these stages, is not merged yet; either way they are partial on this branch); `paths` prints `paths kc_check_paths: ok (10 checks, 1 stubs) [ok]`, `paths clean tree [ok]`, `paths head 73decb5438bec2923dd72bc694e4ec212bd80b0d [ok]`, `paths numerics_lint [ok]`; `old` prints the stage 11 lines of G4 above; the last line is `GATE G5: PASS (partial: g5 unit needs p4run p4wrt p4mva p4mvk p4gcm p4mod p4mcu p4sta, run, compare, fuzz, sanitizers)`. A first run of the same command failed `paths clean tree` because this note was an untracked file in the worktree while the gate ran; the note was moved out and the whole gate rerun, with the result above. After this note's commit (docs only) the `paths` stage is rerun alone (`KG G5 --branch --only 10`).

### Cluster jobs

`s2-p4-mve-ut` (twice: the focused `p4mve_cmd_activate` run on `jogewindows`, then `kc_p1_tests` on `jogelab-vm`), `s2-p4-mve-final`, `s2-p4-mve-san`, the stage jobs of `KG G4 --only 4,5,6,11` (`s2-p4-mve-g4-pi`, `s2-p4-mve-g4-run-b3cc0d61`, `s2-p4-mve-old-b3cc0d61`), of `KG G5 --branch`, run twice (`s2-p4-mve-g5-inputs`, `s2-p4-mve-g5-build-b3cc0d61`, `s2-p4-mve-g5-runbuild-b3cc0d61`, `s2-p4-mve-g5-unit-b3cc0d61`, `s2-p4-mve-g5-pi`, `s2-p4-mve-g5-ckpt-b3cc0d61`, `s2-p4-mve-paths-lint`, `s2-p4-mve-old-b3cc0d61`; the stub stages start no job) and of the `paths` rerun after this commit.

## Retired shells

- The 7 plan 2 shells of contract 7.1 in `extruder.cpp` at HO-0: lines 59 (`SET_PRESSURE_ADVANCE`, default value None), 61 (`SET_PRESSURE_ADVANCE EXTRUDER=<name>`), 62 (`SET_EXTRUDER_ROTATION_DISTANCE`), 64 (`SYNC_EXTRUDER_MOTION`), 120 (`ACTIVATE_EXTRUDER`), 126 (`PrinterExtruder.check_move`) and 128 (`PrinterExtruder.move`). Each registration keeps its place, label and help text and now calls the member.
- The five `: plan 3` lines of `motion_extruder_rows` (`host/test/kc/p3/test_motion_extruder.cpp`, contract 3.8), deleted in the commits that retired their shells; the comment above the remaining pins now reads `M104 and M109 are shells of plan 4`.
- `M104` and `M109` stay plan 4 shells (`motion_shell_handler(..., 4)`, `extruder.cpp:204-205`), still pinned by `motion_extruder_rows`.

## Deviations

- `set_rollover_info` of `SET_PRESSURE_ADVANCE` (`extruder.py:103`) has no C++ counterpart: it only feeds the log.
- `gcmd.respond_info(msg, log=False)` (`:104`): the `log` flag is not modelled; the response text is the same.
- `find_past_position` (`:49`, `:251`, `:294`; only `filament_motion_sensor` calls it) and the raising `get_heater`/`get_trapq` of `DummyExtruder` (`:300-303`) are not ported: no corpus path reaches them.
- The default form of `SET_PRESSURE_ADVANCE` reaches the active `PrinterExtruder` by `toolhead->get_extruder().get_name()` and `lookup_as<PrinterExtruder>`, because `MotionExtruder` has no stepper accessor and the RTTI ratchet forbids a cast.
- `mve_testenv.h` holds a copy of plan 2's fixture (`MotionFixture` and its doubles) instead of an include of `motion_testenv.h`, the duplication that contract Changes 29 mandates.
- The debug log of `check_move` (`:225-226`) has no counterpart.

## UNVERIFIED, carried forward

- The head-sentinel walk itself cannot be observed from Python (F7 C6): ME.4 (`p4mve_extruder_zero_guard_first_flush`) asserts the preconditions of `itersolve.c:166-176` (`last_flush_time < hst`, `post_active > 0`, the null move after the head sentinel) and reads the zeroed pad; the sanitizer run covers a missing pad only through ME.4's own read of the pad, because `kin_extruder.c` is built without ASan (`p1.cmake:33-41`, Changes 36).
- The exact tape rows of `set_rotation_distance`, `set_dir_inverted` and `set_position` that ME.5 and ME.6 cause are checked only by the G5 tape compare of `m37` after HO-A (the controller's run at HO-B).
- The integration verdicts are the controller's: `p4mve_` on the merged tree at HO-M; at HO-B the scenarios that move the extruder (`m04`, `m05`, `m07`, `m08`, `m12`-`m17`, `m22`, `m23`, `m26`, `m27`, `m36`, `m37`, `m40`) and the G5 fuzz; the `extruder` object of the S record needs `sta`'s `Heater::get_status` and `can_extrude` (in the branch since HO-A).

## Tightened

- The OR of ME.3's switch test (`CHECK(w.empty() || w == "GCodeMove._handle_activate_extruder: plan 3")`) was replaced by `KC_CHECK_EQ(w, std::string())` in Step 1 (`73decb5`), with HO-A in the branch: gcm's handler is real, and a regression to the shell now fails the test.

## Final-review fixes (2026-12-11)

The fix commits after `40d5aa4` (`kc: sync stage2-core into s4-mve`), one line each:

- `d9b4729` (final-review wave): `extruder.cpp` clears a NaN's sign bit before formatting (`unsigned_nan`) in the two values of `SET_PRESSURE_ADVANCE`, the report of `SET_EXTRUDER_ROTATION_DISTANCE` and the `Move exceeds maximum extrusion` text of `check_move`, because Python's `%` format prints every NaN as `nan` where glibc prints a sign-bit NaN as `-nan` (tests `p4mve_cmd_pa_nan_prints_unsigned`, `p4mve_cmd_rotation_nan_prints_unsigned`, `p4mve_extruder_check_move_nan_prints_unsigned`).
- `16132d7` (residual wave): `mcalc::extruder_base` (`calc.cpp:52`, the one plan 2 line that contract entry 158 gives this track) and the quotient of `:153` (`extruder.cpp:192`) divide by `filament_area` with `pynum::py_div` (SPEC 5.7), because Klipper's `extruder.py:150` raises `float division by zero` at the extruder's construction when `filament_area` underflows to 0.0 (both diameters about 1e-162 or smaller) where kc started the printer with NaN ratios (test `p4mve_extruder_filament_area_underflow_zero_division`: RED job `s2-p4-mve-rw-1` Slurm 11047, GREEN Slurm 11048 with `p4mve_` 36 and `kc_p4_tests` 539 passed; `kc_p3_tests` 337 passed, Slurm 11049).
- `b530cf5` (residual wave, round 1): the test's 1e-163 config also sets `max_extrude_cross_section: 0`, because `extruder.cpp:192`'s `py_div` of 0.0 / 0.0 made the test pass with `calc.cpp:52` reverted; Klipper raises at `:150` before `:151` reads that option, so the expected text stays `float division by zero`, and with `calc.cpp:52` reverted kc now raises the option's above-0 `ConfigError` instead (mutation RED Slurm 11068, GREEN Slurm 11069 with `p4mve_` 36, `kc_p4_tests` 539 and `kc_p3_tests` 337 passed; no count changes).
