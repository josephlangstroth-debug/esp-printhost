# Stage 2 kc: as built, plan 3 gcm track (P4, GCodeMove)

Written by Task GM.11 on branch `s4-gcm`, the close of the track's A-set (all of the track: GM.1 to GM.10, checked here). Every number below was printed by a cluster job (names in `### Cluster jobs`) or by a text filter on the committed tree `5e0161a60858f694e02c714cc23e14f97a73272a` (GM.10), the tree the verdicts were taken on; this note is the only file GM.11 adds. Contract means `docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 149.

Source: `host/src/kc/motion/gcode_move.cpp` (the runtime of `K/extras/gcode_move.py` 52-276) and its private header `host/src/kc/motion/gcode_move_impl.h`; tests `host/test/kc/p4/test_gcm_*.cpp` (nine files) with the helper header `host/test/kc/p4/gcm_testenv.h`. `host/include/ph/kc/units/gcode_move.h` is unchanged (contract 4.11).

Commits of the track: `0f818d8` GM.1 (test environment, `get_status`), `8ef6646` GM.2 (handlers wired; `G20`, `G21`, `M82`, `M83`, `G90`, `G91`), `043b766` GM.3 (`G1` axes and the transform chain), `bb4401a` GM.4 (`G1` extrusion and speed), `7a56422` GM.5 (`G92`, `M114`), `93d6ba2` GM.6 (`M220`, `M221`), `3e14f21` GM.7 (`SET_GCODE_OFFSET`), `e64e714` GM.8 (`SAVE_GCODE_STATE`, `RESTORE_GCODE_STATE`), `55be876` GM.9 (`GET_POSITION`), `5e0161a` GM.10 (the event handlers).

## Frozen interfaces

### `gcode_move_impl.h` (contract 4.17, Changes 37, 130)

`class GCodeMoveImpl : public GCodeMove`. Public, beyond the plan 2 members (the constructor, `class_label`, `handle_ready`, `set_move_transform`, `reset_last_position`, `last_position()`, `move_transform()`):

- `bool has_get_status() const override` (true) and `StatusVal get_status(double eventtime) override` (`gcode_move.py:97-108`): the keys `speed_factor`, `speed`, `extrude_factor`, `absolute_coordinates`, `absolute_extrude`, `homing_origin`, `position`, `gcode_position` in that order, the three coordinates each a flagged list of four reals (the Python's `Coord`).
- `void apply_home_rails_end(const std::vector<int>& axes)`: the body of `_handle_home_rails_end` after the `Homing` object (`gcode_move.py:74-77`): `reset_last_position`, then each homed axis takes its homing position as its base.
- The free declarations `struct PositionReport` (the values `GET_POSITION` prints, in its order: `names`, `mcu_pos`, `commanded`, `kin_xyz`, `toolhead_pos`, `gcode_pos`, `base_pos`, `homing_pos`) and `std::string format_get_position(const PositionReport&)` (`gcode_move.py:251-273`: seven lines joined by `\n`, no trailing newline, pairs as `zip` makes them, integers `%d`, reals `%.6f`, the homing line on `XYZ` only).

Private (no `cmd_*` or `handle_*` member is public, Changes 37 and 130): the handlers `handle_shutdown`, `handle_activate_extruder`, `handle_home_rails_end(const EventArgs&)` (object = the `Homing*`, object2 = the rails vector, Changes 106); the fifteen command members `cmd_G1` (shared by `G0`), `cmd_G20`, `cmd_G21`, `cmd_M82`, `cmd_M83`, `cmd_G90`, `cmd_G91`, `cmd_G92`, `cmd_M114`, `cmd_M220`, `cmd_M221`, `cmd_SET_GCODE_OFFSET`, `cmd_SAVE_GCODE_STATE`, `cmd_RESTORE_GCODE_STATE`, `cmd_GET_POSITION`, each `void (ph::gc::GCodeCommand&)`; the getters `get_gcode_position`, `get_gcode_speed`, `get_gcode_speed_override`; the `SavedState` struct (the dictionary of `gcode_move.py:212-220`) and the map `saved_states_`.

`position_source_` is the single binding of the Python's `move_with_transform` and `position_with_transform`: `handle_ready` sets it to the toolhead when no transform was set (the one `dynamic_cast` there), `set_move_transform` sets it to the new transform; `reset_last_position` reads it (null gives `[0., 0., 0., 0.]`, the Python's default lambda), `G1`, `SET_GCODE_OFFSET MOVE=1` and `RESTORE_GCODE_STATE MOVE=1` move through it (null is a `KcError` naming the command and "move_with_transform is None").

The registrations keep their plan 2 order, owners, `when_not_ready` flags and help texts (no E row changes, no label is renumbered): seven event handlers, then the loop of thirteen commands from a constructor-local table of name, owner, help and pointer to the private member (Changes 130; a pointer to a private member cannot be formed at namespace scope), then `G0`, `M114` and `GET_POSITION`. Every handler returns `ph::gc::Step::done()` (D21); a command error is `ph::gc::CommandError` (D9).

### `gcm_testenv.h` (contract 3.5, 3.7, Changes 29)

Header-only, no test names; every name sits in one anonymous namespace with the prefix `Gm`, `gm_` or `kGm`:

- `kGmMcu` (the one-section config), the fakes `GmFakeWebHooks`, `GmFakeMacro`, `GmFakeHeater`, `GmFakeHeaters`, `GmFakeDummyModule`, `GmFakeErrorMcu` and the factories `gm_fake_dummy_factory`, `gm_fake_error_mcu_factory`; `GmFixture` (the start sequence's read_config steps over `p4_testenv.h`'s host env) and `gm_delta`.
- `GmTransform` (a recording `MoveTransform`: `name`, `log`, `pos`, `moves`, `throw_text`), `GmToolHead` (a `ToolHead` that is also a `MoveTransform`, standing at `pos`, default `{5., 6., 7., 8.}`, recording its moves), `GmRig` (a loaded `GCodeMoveImpl`; `GmRig(true, pos)` makes `tr` the transform, activates the ready table and runs `handle_ready`) and `gm_add_toolhead`.
- `gm_run` (one line through the dispatch of contract 4.4 without the counted line: parse, the active table, `reparse_extended()` for an extended entry, the handler, which must return `Step::done()`), `gm_err` (the `CommandError` text or `""`), `gm_what_of`.
- The status readers `gm_status_value`, `gm_real`, `gm_flag`, `gm_coord`, and `gm_near` (1e-9).

## Measured numbers

Each test line ends `<n> passed, 0 failed, 0 skipped`.

- Step 1 (job `s2-p4-gcm-final`, `jogewindows`, musl): `kc_t0_tests` 6, `kc_p2_tests` 67, `kc_p3_tests` 337 (T0.1's counts); `kc_p4_tests` 40; `--list | grep -c ^p4t0_` 2 (n0 = 2, so 40 = n0 + 38); `./kc_p4_tests p4gcm_` 38; `--list | grep -c ^p4gcm_` 38. Job `s2-p4-gcm-ut` on `jogelab-vm` (glibc, sees `/shared`): `kc_p1_tests` 132 (T0.1's 131 plus T0.3's PR9 test).
- The 38 `p4gcm_` tests by task: GM.1 2 (status), GM.2 4 (three flags tests and the reset event), GM.3 10 (six `g1_`, four `chain_`), GM.4 3 (extrude), GM.5 4 (`G92`, `M114`), GM.6 4 (`M220`, `M221`, the extrude factor of `G92 E`), GM.7 3 (offset), GM.8 3 (state), GM.9 2 (position), GM.10 3 (events). By file: `test_gcm_status.cpp` 2, `test_gcm_flags.cpp` 3, `test_gcm_move.cpp` 10, `test_gcm_extrude.cpp` 3, `test_gcm_coords.cpp` 8, `test_gcm_offset.cpp` 3, `test_gcm_state.cpp` 3, `test_gcm_position.cpp` 2, `test_gcm_events.cpp` 4.
- Step 2 (job `s2-p4-gcm-san`, `jogewindows`, `-DKC_SANITIZE=ON`): `asan-init kc_p4_tests 1`; `./kc_p4_tests p4gcm_` ends `38 passed, 0 failed, 0 skipped`; no `AddressSanitizer` or `runtime error:` line.
- Step 3: `KG G4 --only 4,5,6,11` printed no `[FAIL` and every stage ended `[ok]`: `g4 pi: 74 private homes built`, 74 `g4 run <id>` lines (each `startable=true`), `g4 compare canary: self-compare pass, E mutation rejected, settings mutation rejected`, `g4 compare: 74 of 74 scenarios equal` (the E rows of the 32 old ids byte-identical, as T0.7's proof), and stage 11: ctest total 9 at 100 %, skipped 0, `ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` 936, `gcode_rt_diff` 106, `cfg_tests` 34169, `old nm ph::kc none`, `old compile-commands: 279 kc commands` (T0.13's 270 plus the nine `test_gcm_*.cpp` files). The plan 2 group (job `s2-p4-gcm-ut`, `jogewindows`): `./kc_p3_tests motion_` 82 and `--list | grep -c motion_` 82.
- Step 4: `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (10 checks, 1 stubs)`; the RTTI count (`dynamic_cast` and `dynamic_pointer_cast` lines in `host/src/kc` and `host/include/ph/kc`) is 14, the ratchet literal; this track neither added nor removed a cast: the two casts of `gcode_move.cpp` (lines 75 and 85 at HO-0, in `handle_ready` and `set_move_transform`) stay, now at lines 129 and 163; `command grep -c "NotPortedError\|motion_shell" host/src/kc/motion/gcode_move.cpp` prints 0. `KG G5 --branch` (the base's stub `g5.sh`; no gate track in the history), on the clean committed tree `5e0161a`: stages 1 to 9 each print `g5 <stage> partial (needs the gate track) [ok]` and their partial note; `paths` prints `paths kc_check_paths: ok (10 checks, 1 stubs) [ok]`, `paths clean tree [ok]`, `paths head 5e0161a60858f694e02c714cc23e14f97a73272a [ok]`, `paths numerics_lint [ok]`; `old` prints the stage 11 lines of G4 above, ending `old compile-commands: 279 kc commands [ok]`; the last line is `GATE G5: PASS (partial: inputs, build, unit, pi, ckpt, run, compare, fuzz, sanitizers)`. After this note's commit (docs only) the `paths` stage is rerun alone (`KG G5 --branch --only 10`). With the gate track's `g5.sh` in the history the unit stage would print `g5 unit p4gcm: 38 passed, 0 failed, 0 skipped [ok]` and `g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]`; that run is the controller's after the gate track merges.

### Cluster jobs

`s2-p4-gcm-final`, `s2-p4-gcm-ut` (twice: `kc_p1_tests` on `jogelab-vm`, then `kc_p3_tests motion_` on `jogewindows`), `s2-p4-gcm-san`, the stage jobs of `KG G4 --only 4,5,6,11` (`s2-p4-gcm-g4-pi`, `s2-p4-gcm-g4-run`, `s2-p4-gcm-g4-compare`, `s2-p4-gcm-old`) and of `KG G5 --branch` (`s2-p4-gcm-old`; the stub stages start no job).

## Retired shells

The 10 shell sites of contract 7.1, `gcode_move.cpp:50-56, 62, 64-66` at HO-0: the six event registrations of lines 50 to 56 (`klippy:shutdown`, the three `reset_last_position` events, `extruder:activate_extruder` over lines 54-55, `homing:home_rails_end`), the loop registration of line 62 and the three single registrations `G0`, `M114`, `GET_POSITION` of lines 64 to 66. Each now calls its private member; none was renumbered (labels and order unchanged). `gcode_move.cpp` no longer includes or calls `motion_shell.h`, which stays for the other motion units. The two plan 2 tests named in contract 3.8 (`motion_gcode_move_not_ready_flags_and_help`, `motion_gcode_move_ready_handler` in `test_motion_gcodemove.cpp`) hold no line that pins a retired shell (Changes 38), so no plan 2 test was edited.

## Deviations

- `_handle_shutdown` (`gcode_move.py:59-69`) writes no log line: the Python's `logging.info` of the state reaches no recorded channel; the body is the guard (nothing when not ready) and the clearing of the ready flag.
- The one contract departure: `gcode_move_impl.h` gains public members (`get_status`, `has_get_status`, `apply_home_rails_end`) and the free `PositionReport` and `format_get_position` (Changes 37), and `gcm_testenv.h` is a new file not named in 3.5 (Changes 29 names the helper headers).
- The loop table of the constructor is a local array with pointers to the private members (GM.2, Changes 130), bound through a constructor-local `bind` lambda that forms `[this, fn]` handlers.
- `gcm_testenv.h` copies plan 2's `MotionFixture` and its recording fakes instead of including `motion_testenv.h` (which belongs to `kc_p3_tests`): the duplication that Changes 29 mandates.
- `M114` and `GET_POSITION` format reals with C's `%.*f`; for a NaN with its sign bit set the C libraries print `-nan` where Python prints `nan`. Reachable only from a NaN position, which no scenario produces.
- `GET_POSITION` reaches the toolhead by its class label (`lookup_as<ToolHeadImpl>`); an object registered as `toolhead` of another class is a `KcError` where the Python would duck-type. Only the test double `GmToolHead` could trigger it, and no `GET_POSITION` test uses it.
- Process note: the commit of GM.3 (`043b766`) failed check g of `kc_check_paths.sh` (the word of rule 6 in a comment); GM.4 (`bb4401a`) rewrote the comment and every later commit passes.

## UNVERIFIED, carried forward

- The glue of `handle_home_rails_end` past its null guard (the `Homing*` of the event, `Homing::get_axes`) is observed only by the G6 `h` scenarios (HO-C); `apply_home_rails_end` itself is unit-tested (`p4gcm_event_home_rails_end_base_from_homing_position`).
- `GET_POSITION` with a real toolhead needs HO-M (`calc_position` is the `mvk` stub until then); it is observed by the tape rows of `m32` and the informational K line at G5.
- `py_float` of a 400-digit text is inf, pinned by `p4gcm_g1_overflow_value_is_inf`; the text `1e999` cannot reach it, because the tokenizer splits the word at the `E`.
- The bit equality of `speed` after `M220` is the G5 S compare of `m15` (the unit test asserts it with `gm_near`).
- The first integration verdicts are the controller's: HO-A `ckpt` (`m21`, whose `G90` runs `cmd_G90`), at HO-B the scenarios `m15`, `m16`, `m17`, `m20`, `m29`-`m32`, `m40` (S objects `gcode_move` and `toolhead`), at HO-C the `G28` path through `homing:home_rails_end`.
