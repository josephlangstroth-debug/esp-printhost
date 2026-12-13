# Stage 2 Plan 3, mvk track (CartKinematics, McuStepperImpl and PrinterRail runtime)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the `CartKinematics`, `McuStepperImpl` and `PrinterRail` runtime that moves need.

**Architecture:** Kinematics state and checks and the stepper position arithmetic are ported with unit tests on the fixture; `check_move` needs mva's `Move` (exchange X1); the endstop dispatch uses `as_endstop()` so the RTTI ratchet drops to 10.

**Tech Stack:** C++17 and C (CMake, Ninja, g++ 15 on Alpine musl and glibc x86-64), the in-repo test registry `kc_p4_tests`, Python 3.12.3 in the noble sandbox (Klipper 2817b348, `kc_ref`, `kc_cmp`, the fuzz generators), POSIX sh and bash gate scripts, Slurm on the jogelab cluster

**Spec:** `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/specs/2026-12-02-stage2-klippy-core-design.md`

**Contract:** `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` (binding: read the sections each task names; its last section, "Changes after the plan authors", amends older text and wins)

**Overview:** `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/plans/2026-12-08-stage2-plan3-overview.md` (its Review Focus and Execution order bind every task here)

## Global Constraints

- Reference: unmodified Rat-OS/klipper commit `2817b348e23c779b68ae5f27f2b9b9af8cfcf0da` (2817b348), CPython 3.12.3, glibc 2.39. Starting point: branch `stage2-core` at `e9b1430` (plans 1 and 2 built: G0-G4 and GCH PASS) plus the plan documents (the contract copy and the sixteen plan files, docs only); Task 0 checks it. Guard base commit: `fb5598c915cec2201e7def9e8326fbfbd927e60f`, stored in `host/tools/kc_base_commit`; guards diff against it, never against `git merge-base`.
- Pass rule (spec 5.1): per class, payload bytes and `minclock`/`reqclock` equal and exact order within each class; classes C, S, T[n], D[oid], X[oid]; no cross-queue order claimed; allow-list empty on the main MCU (channel K only, at most 5 entries, each with `removed_by`).
- G5 compares (D2): M-channel classes S, D[oid] and C (all classes present), the tape T, and the status channel S projected with `--s-objects toolhead,gcode_move,extruder` (the framing fields `i`, `cmd`, `pt`, `cpos` of every S line stay); G6 for `h01`-`h10` the same plus `query_endstops`, and for `h07`-`h10` also `probe` (D31: `PrinterProbe::get_status` exact by G6), the T[n] classes among all classes; G7 for `p01`-`p12` the G5 list plus `bed_mesh`, with `probe` for `p01`, `cfg` for `p09` (D28) and `exclude_object` for `p12`. The verdict line is exactly `kc_cmp: PASS channels=m,t,s classes=<the classes present> s-objects=<list>`. E and K are not compared before G10; each compare stage prints one `[info]` K summary line that never decides (D32).
- Corpus after the one re-key (D3): 74 scenarios (`c00`-`c04`, `m01`-`m40`, `h01`-`h10`, `p01`-`p12`, `w1` and its six variants), 882 manifest keys, six `.kcfg` configs; G4 still checks the config phase of all 74 (`kc_cmp: PASS channels=m,e,k,cfg,obj classes=C cut=config`, `c00`-`c04` and `w1*` stay at `--cut config`, D6); fuzz (D4, D26): 1,000 moves programs `fm<seed:04d>` for G5 and 1,000 surface programs `fs<seed:04d>` for G7, regenerated from pinned Klipper at every gate run, splitmix64, `PROGRAMS = 1000`, `DROPPED_SEEDS` final after Task 0 and pinned in `lib.sh`.
- Reference facts that stay: `allocate_oids count=29` and `finalize_config crc=942140474` (owner chain, SKR 2 dictionary); `m01` (`bare1.kcfg`) has 98 settings entries, 36 `load_object` rows, 16 oids, 21 class-C lines and 88 tape rows before `READY`; the old suites keep their floors (`ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` 936, `gcode_rt_diff --synthetic` 106, `cfg_tests` 34169, `Total Tests: 9`).
- Numeric flags on every kc target: `-O2 -ffp-contract=off -fno-fast-math`; never `-ffast-math`, `-mfma`, `-march=native`, `-flto` (except the `KC_CHELPER_LTO` twin build); no x87, no `long double`, no `float` in `ph::kc`; Python floats are IEEE binary64, one rounding per operation, left to right.
- CLUSTER ONLY. The owner: "always use the cluster for this kind of work. thats why i put it together". Every compile, test, reference run, Python run and batch job runs on the jogelab cluster over all capable nodes, never on the 2-core laptop: C++ through `host/tools/jogelab-test.sh` (the gates use `kc_jt`), Klipper and `kc_ref` through `host/tools/kc_ref/kc_noble.sh` (and `host/tools/kc_ref/kc_ref_all.sh`), single Python jobs through `/home/joseph/klipper-esp32-full/tools/jogelab-py.sh`, line-per-item batches through `/home/joseph/klipper-esp32-full/tools/jogelab-shard.sh`; `kc_run` runs only on `jogelab-vm`.
- The laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash` self-tests that compile nothing (`test_gate.sh`, `test_check_paths.sh`, `bash -n`, `sh -n`) and text filters (`sed`, `awk`, `cmp`, `diff`, `sort`, `comm`, `wc`, `sha256sum`, `tr`, `cut`); never `python` (not even a bare `python3` or `python3 --version`), `cmake`, `ninja`, `gcc`, `g++` or a test executable. In shells write `command grep` (grep is aliased to ugrep).
- Every task step that compiles or runs something names its cluster tool and its job name; job names start with the track prefix `s2-p4-<track>-` (`base`, `run`, `wrt`, `mva`, `mvk`, `mve`, `gcm`, `mod`, `mcu`, `sta`, `hom`, `msh`, `num`, `gate`; a measurement that is not part of a gate uses `s2-p4-<track>-meas-<what>`; the merged tree uses `s2-m-`). A job name selects a separate source copy and build directory on the cluster, and a node is reused (for an incremental build) only for the same name, so the `UT <n> <filter>` shorthand of a track's unit runs and its plan 2 regression shorthands `UP <n> <filter>` and `UM <n>` use ONE stable name per track, `s2-p4-<track>-ut` (the step number `<n>` is a label in the plan, not part of the name; `UP` and `UM` differ from `UT` only in `--target kc_p3_tests`, which stays incremental on the same name), and distinct names are kept only for runs that must go in parallel. A run string passed to `jogelab-test.sh --run` or `kc_jt` holds no single quote (use double quotes inside).
- Secrets: never open, read, grep or print `firmware/esp32s3/main/wifi_secrets.h`, the Wi-Fi lines of `settings.c`, or anything under `/mnt/nas/klipper-esp32-backup-20261126/`; no task touches them.
- The only planned download is the glibc 2.39 trig sources of `num` (contract D7, Q1): the step is marked **Download: needs the owner's yes before running.** and stops when the sources are not found; no task adds another.
- Never push. Commits are local only, on the track's own branch; `ratos-on-esp` is never touched; only the controller creates branches and worktrees and performs merges, syncs, exchanges and hand-offs (merge commits, never a rebase). No flashing; never open `/dev/ttyACM0`.
- RatOS config or macro text, and anything generated from it, is never committed or quoted (names of macros, options and commands are allowed where an interface needs them); all scenario G-code, `.kcfg` files and fuzz output are invented; plan 2's contract rule 4 (marker words), rule 6 (guard words in kc code and comments; plan 3 adds the RTTI ratchet: `dynamic_cast` and `dynamic_pointer_cast` code lines in `host/src/kc` and `host/include/ph/kc` must not exceed the literal of `kc_check_paths.sh`, 14 at `e9b1430`, 10 after `mvk`, 9 after `hom`, and new code reaches a derived class through `as_endstop()` or another virtual accessor) and rule 7 (privacy: no personal name other than "the owner", no LAN address, no Wi-Fi name, no e-mail address) hold for every committed file and every code text in this plan.
- Exit code 77 (a skipped test) counts as a failure in every gate and every task step; a stale reference is a FAIL, never a skip; a stage that prints no `[ok]` line fails; an `[info]` line is neither.
- Gate verdicts are taken on a clean committed tree (the shared stage `paths` fails on any uncommitted change and reads HEAD); after a docs-only or empty commit rerun only the `paths` stage of the gate.
- Test names obey contract 3.7: `<token><unit>_<behaviour>` with one of the twelve tokens `p4t0_ p4run_ p4wrt_ p4mva_ p4mvk_ p4mve_ p4gcm_ p4mod_ p4mcu_ p4sta_ p4hom_ p4msh_` exactly once, at position 0 (the `num` tests are `pynum_trig_*`, `pynum_isclose_*`, `pynum_angle_*` in `kc_p1_tests`); every helper of a file under `host/test/kc/p4/` sits in an anonymous namespace, except `McuTestAccess` (contract Changes 42); a test run passes only with `<n> passed, 0 failed, 0 skipped`, n > 0 and n equal to the number of listed names with that token.
- Interfaces and files: every name, path, signature, CLI flag, output line and exit code of the contract copy is binding; a task that must change one stops and reports it to the controller; no two tracks edit one file (contract 3); the contract's last section, "Changes after the plan authors", amends older text and wins.
- Style of new files: new C and C++ sources and headers start with `// SPDX-License-Identifier: GPL-3.0-only`; shell and cmake files carry it as a `#` comment on the second line (the first after a shebang) or the first line; `kc_path_exceptions.txt`, JSON and text data files carry none; `#pragma once` in headers, namespace `ph::kc` (`ph::kc::chan` for the channel writers), builds under `-Wall -Wextra -Werror`, ESP-portable except where the contract says "PC only" (`src/kc/run/*`).
- Constructors and shells (plan 2 D2, plan 3 D10): handler bodies that run inside the config phase are real; a unit that plan 3 does not port, and every live branch that cannot be ported (rule 11), is a `NotPortedError("<Class.method>", <plan>)` shell naming plan 4 or 5, never a silent omission; no plan 3 scenario reaches one.
- Commits: `git commit -m "<subject>" -m "<the session's Co-Authored-By trailer>"` (the trailer the implementing session's own attribution instruction gives; do not copy a model name from this plan).

## Track mvk (CartKinematics runtime, McuStepperImpl runtime, PrinterRail aliases)

Branch `s4-mvk`, worktree `/home/joseph/klipper-esp32-full/wt-s4-mvk` (contract 2.1), forked at HO-0. Delivers (contract 3.5, 7.1): the `CartKinematics` runtime (`_motor_off`, `set_position`, `note_z_not_homed`, `calc_position`, `get_status`, `check_move` with `_check_endstops`), the `McuStepperImpl` runtime (`set_position`, `get_past_mcu_position`, `mcu_to_commanded_position`, `calc_position_from_coord`, `is_active_axis`, `units_in_radians`, `get_oid`, rotation distance and direction, the borrowed kinematics of ForceMove), the three `PrinterRail` aliases, and the `as_endstop()` dispatch of 4.12 (the RTTI ratchet goes from 14 to 10). It retires the three `stepper.cpp` shells and renumbers the dual-carriage refusal to plan 5.
A-set: MK.1 only (`CartKinematics::_motor_off`, plus the test fixture); the controller can merge it after MK.1 (marked there) at milestone A. The second merge (MK.2-MK.9) is the first of the three motion-core merges (mvk, then mva, then mve) before HO-M; the controller exchanges `s4-mvk` into `s4-mve` after MK.4 (X2) and into `s4-mva` after MK.9 (X3). It is used by: `set_rotation_distance`, `get_rotation_distance`, `set_dir_inverted`, `get_dir_inverted` (mve, by exchange X2), `CartKinematics::set_position`, `check_move` and `get_status` (mva: the toolhead calls them, by exchange X3), and at HO-M (contract Changes 76: the receivers are `mod`, `hom`, `msh`) `calc_position`, `set_position`, `get_past_mcu_position`, `calc_position_from_coord`, `is_active_axis` and the `PrinterRail` aliases (hom), `set_position`, `units_in_radians` and `set_stepper_kinematics_borrowed` (mod: force_move), and the whole chain for the probe programs (msh, B.22); `McuStepper::get_oid` (mcu: endstop and trsync) is read by mcu's real bodies only on the merged tree, its tests use `McStepper`.
It waits for one thing: MK.8 builds a real `Move` (mva), so it runs only in a tree that holds mva's `Move`, `limit_speed` and `move_error` (Interfaces of MK.8; cross-track need). Its branch gate is the `p4mvk_` group, `paths`, `old`, and the G4 config-phase regression of MK.9 (the other G5 stages print their partial notes until the merged tree, 8.4).

Track conventions (every task). Cluster jobs only (the owner's rule: every compile, test and reference run goes to the jogelab cluster over all capable nodes, never to the 2-core laptop); the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash` self-tests that compile nothing and text filters (`sed`, `awk`, `sort`, `wc`; write `command grep`, plain `grep` only inside run strings); never python (not even `python3 --version`), cmake, ninja, a compiler or a test executable. Run from `/home/joseph/klipper-esp32-full/wt-s4-mvk`. Shorthands, written out literally: `JT` = `host/tools/jogelab-test.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000` (musl: every build and unit run of this track); `JV` = `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000` (glibc, sees `/shared`: only the whole-executable count of `kc_p1_tests`, MK.9 step 1); `UT <n> <filter>` = `JW JT --name s2-p4-mvk-ut --target kc_p4_tests --run './kc_p4_tests <filter>'`; `UM <n>` = `JW JT --name s2-p4-mvk-ut --target kc_p3_tests --run './kc_p3_tests motion_ | tail -n 1; ./kc_p3_tests --list | grep -c motion_'` (the plan 2 regression: the first line is `<k> passed, 0 failed, 0 skipped` and the second line is k); `KG <args>` = `GATE_PREFIX=s2-p4-mvk- bash host/tools/kc_gate.sh --track p4 <args>`. Job names are `s2-p4-mvk-<what>` (a measurement: `s2-p4-mvk-meas-<what>`). A C++ run passes when its last line is `<k> passed, 0 failed, 0 skipped` with k the number of tests the step names (the registry filter is a SUBSTRING match, so every name holds `p4mvk_` once, at position 0; exit 77 is a failure); a red run ends with a failed count above 0 and, for a retired shell, the stub's `NotPortedError` text ending `: plan 3`. A Python run is never needed here. Run strings hold no single quote (inner quotes are double). Test files: `#include "../kctest.h"`, `#include "mvk_testenv.h"`, `using namespace ph::kc;`, every helper in an anonymous namespace (contract 3.7); `KC_CHECK_EQ` binds its first argument with `auto&&`, so bind a returned vector or pair to a local first. Rule 6 words never appear in a new file, comments included (write "real" for a Python float; no `dynamic_cast`: the ratchet counts it). New C++ files start with `// SPDX-License-Identifier: GPL-3.0-only`; no personal name, LAN address or Wi-Fi name in any file (rule 7). Every commit step is preceded by `bash host/tools/kc_check_paths.sh` (text only; its last line must start `kc_check_paths: ok`). Commits: `git commit -m "kc: plan 3 MK.<n> <title>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed.

### Task MK.1: Test fixture and `CartKinematics::_motor_off` (A-SET COMPLETE: the controller can merge `s4-mvk` after this task)

**Files:**
- Create: `host/test/kc/p4/mvk_testenv.h`, `host/test/kc/p4/test_mvk_cart.cpp`
- Modify: `host/src/kc/motion/kinematics_impl.h`, `host/src/kc/motion/kinematics.cpp`

**Interfaces:**
- Consumes: contract 4.17 (`CartKinematics` private state: `limits_` initialised `(1.0, -1.0)` per axis, `_motor_off` resets it), 4.10, 3.7; `TestHostEnv` and `load_text` of `p4_testenv.h` (T0.7); plan 2 `MotionFixture` (`host/test/kc/p3/motion_testenv.h` lines 100-223, copied, never included: contract 3.1).
- Produces: in the anonymous namespace of `mvk_testenv.h`: the constants `kMkMcu` (`[mcu]\nserial: /dev/null\n`), `kMkPrinter` (the text of `kPrinter` in `motion_testenv.h`: max_velocity 200, max_accel 3000, minimum_cruise_ratio 0.5, max_z_velocity 15, max_z_accel 200, square_corner_velocity 5), `kMkStepperX`, `kMkStepperY` (the text of `kStepperX`, `kStepperY`), `kMkStepperZ` (the text of `kStepperZ` with `endstop_pin: ^PA2`, `position_endstop: 0`, `position_min: 0` and no probe), `kMkX1` (`[stepper_x1]\nstep_pin: PE8\ndir_pin: PE9\nrotation_distance: 40\nmicrosteps: 64\n`), `kMkSections` = `"[idle_timeout]\n" + kMkPrinter + kMkStepperX + kMkStepperY + kMkStepperZ`; `mk_what_of(f)` (the `what()` of the exception `f` throws, `""` when none); `mk_delta(f, n0)` (the E rows after the snapshot `n0`); the fakes of the other tracks' units as `MkWebHooks`, `MkMacro`, `MkHeater`, `MkHeaters`, `MkDummy`, `MkErrorMcu` with `mk_dummy_factory`, `mk_error_mcu_factory`; `MkFixture` (the body of `MotionFixture` over `p4_testenv.h`'s `TestHostEnv`, `register_core_factories`, `register_mcu_factories`, `register_motion_factories`, the dictionary `ph::kc::testdata::kSkr2DictJson` from `../golden/skr2_dict.h`) with `rows()`, `mcu()`, `identify()`, `connect()` and `toolhead()` (`printer->lookup_as<ToolHeadImpl>("toolhead")`). Section values of `kMkSections`: three rails with range 0 to 180 on every axis, so `axes_min` is `{0, 0, 0, 0}` and `axes_max` `{180, 180, 180, 0}`. 2 tests.

- [ ] **Step 1: Write the failing tests** in `test_mvk_cart.cpp` (includes `../../../src/kc/motion/{kinematics_impl,toolhead_impl}.h`):
```cpp
KC_TEST(p4mvk_env_kinematics_of_the_fixture) {   // K/kinematics/cartesian.py:12-50 through the plan 2 constructor
  MkFixture f(kMkMcu + kMkSections, true); auto th = f.toolhead(); CHECK(th != nullptr); if (!th) return;
  CartKinematics& kin = th->get_kinematics(); KC_CHECK_EQ(kin.rails().size(), (size_t)3);
  CHECK(kin.axes_min() == (std::vector<double>{0., 0., 0., 0.})); CHECK(kin.axes_max() == (std::vector<double>{180., 180., 180., 0.}));
}
KC_TEST(p4mvk_cart_motor_off_event_row_and_no_throw) {   // F2 14: the tail's row names the handler; the handler is no longer a shell (cartesian.py:99-100)
  MkFixture f(kMkMcu + kMkSections, true); const size_t n0 = f.rows().size();
  KC_CHECK_EQ(mk_what_of([&] { f.printer->send_event("stepper_enable:motor_off", EventArgs{}); }), std::string());
  const std::vector<std::string> d = mk_delta(f, n0); KC_CHECK_EQ(d.size(), (size_t)1);
  CHECK(d[0].find("\"ev\":\"send_event\",\"event\":\"stepper_enable:motor_off\",\"handlers\":[\"CartKinematics._motor_off\"]") != std::string::npos);
}
```
- [ ] **Step 2: Run.** `UT 1 p4mvk_` builds and ends `1 passed, 1 failed, 0 skipped`: the second test fails with the text `CartKinematics._motor_off: plan 3`.
- [ ] **Step 3: Implement.** `kinematics_impl.h`: private member `std::vector<std::pair<double, double>> limits_ = {{1.0, -1.0}, {1.0, -1.0}, {1.0, -1.0}};` (cartesian.py:51; `#include <utility>`). `kinematics.cpp`: replace the `motion_shell_event(lbl::CartKinematicsMotorOff, 3)` argument by `[this](const EventArgs&) { limits_.assign(3, {1.0, -1.0}); }` (the registration, its label and its place in the constructor stay, so the E rows of the config phase do not change; the handler ignores `print_time`).
- [ ] **Step 4: Run and regress.** `UT 2 p4mvk_` ends `2 passed, 0 failed, 0 skipped`; `UM 1` prints two equal numbers and a pass line (the registration row is unchanged: `motion_toolhead_` pins it).
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 MK.1 CartKinematics motor_off and the mvk fixture". **A-set complete here.**

### Task MK.2: `McuStepperImpl` position arithmetic: `set_position`, `mcu_to_commanded_position`, `calc_position_from_coord`, `is_active_axis`, `units_in_radians`, `get_oid`

**Files:**
- Create: `host/test/kc/p4/test_mvk_stepper.cpp`
- Modify: `host/src/kc/motion/stepper.cpp`, `host/src/kc/motion/stepper_impl.h` (the `int get_oid() const override` line, only if T0.7 did not declare it), `host/test/kc/p3/test_motion_stepper.cpp`, `host/test/kc/p4/mvk_testenv.h` (the helper `mk_stepper`, shared with MK.6)

**Interfaces:**
- Consumes: contract 4.17 (`set_position`, `calc_position_from_coord`, `is_active_axis`, `units_in_radians`), 4.11 (`McuStepper::get_oid`, a non-pure virtual with a throwing default, T0.7); the facade `chelper::StepperKinematics::{set_position, calc_position_from_coord, is_active_axis}`; `MkFixture` (MK.1).
- Produces: the four bodies; `McuStepperImpl::get_oid() const override` (returns `oid_`: mcu's endstop and trsync read it through `McuStepper&`); `inline`, in the anonymous namespace of `mvk_testenv.h` (defined once there; `test_mvk_stepper.cpp` and MK.6's `test_mvk_rail.cpp` both use it; the header includes `../../../src/kc/motion/stepper_impl.h` if it does not yet): `mk_stepper(f, step_pin = "PE2", dir_pin = "!PE3", axis = 'x')` returning `std::unique_ptr<McuStepperImpl>` named `"stepper_" + axis` (rotation distance 32.0, 4096.0 steps per rotation: step distance 2^-7 exactly, so every product below is exact; the pins come from `f.printer->pins().lookup_pin(pin, true)`; then `setup_itersolve_cartesian(axis)`); 4 tests. Retires `stepper.cpp:198` and `:202` and the two matching lines of `motion_stepper_shells`.

- [ ] **Step 1: Write the failing tests** (the helper `mk_stepper` of Produces goes into `mvk_testenv.h` first; the tests below include that header):
```cpp
KC_TEST(p4mvk_stepper_set_position_keeps_mcu_position) {   // K/stepper.py:132-137: get_mcu_position, itersolve_set_position, _set_mcu_position
  MkFixture f(kMkMcu); auto s = mk_stepper(f);
  s->set_position({1.5, 7.0, 9.0}); KC_CHECK_BITS_EQ(s->get_commanded_position(), 1.5); KC_CHECK_EQ(s->get_mcu_position(), 0);
  KC_CHECK_BITS_EQ(s->mcu_to_commanded_position(0), 1.5);
  s->set_mcu_position(100); s->set_position({-2.0, 0., 0.});   // offset 0.78125 - 1.5 = -0.71875, then 2.78125
  KC_CHECK_BITS_EQ(s->get_commanded_position(), -2.0); KC_CHECK_EQ(s->get_mcu_position(), 100); KC_CHECK_BITS_EQ(s->mcu_to_commanded_position(100), -2.0);
}
KC_TEST(p4mvk_stepper_mcu_to_commanded_position_formula) {   // K/stepper.py:157-158: mcu_pos * step_dist - offset
  MkFixture f(kMkMcu); auto s = mk_stepper(f); s->set_mcu_position(-64);   // offset = -64 * 2^-7 - 0 = -0.5
  KC_CHECK_BITS_EQ(s->mcu_to_commanded_position(-64), 0.0); KC_CHECK_BITS_EQ(s->mcu_to_commanded_position(0), 0.5); KC_CHECK_BITS_EQ(s->mcu_to_commanded_position(192), 2.0);
}
KC_TEST(p4mvk_stepper_calc_position_from_coord_per_axis) {   // K/stepper.py:128-131 over the cartesian kinematics of each axis
  MkFixture f(kMkMcu); auto x = mk_stepper(f, "PE2", "!PE3", 'x'); auto y = mk_stepper(f, "PE5", "!PE6", 'y'); auto z = mk_stepper(f, "PD4", "!PD5", 'z');
  const std::vector<double> c{1.5, 7.0, 9.0};
  KC_CHECK_BITS_EQ(x->calc_position_from_coord(c), 1.5); KC_CHECK_BITS_EQ(y->calc_position_from_coord(c), 7.0); KC_CHECK_BITS_EQ(z->calc_position_from_coord(c), 9.0);
}
KC_TEST(p4mvk_stepper_axis_flags_oid_and_radians) {   // K/stepper.py:231-234 (itersolve.c:235-240: a char outside x..z is 0), :61-63, :106-107
  MkFixture f(kMkMcu); auto x = mk_stepper(f, "PE2", "!PE3", 'x'); auto z = mk_stepper(f, "PD4", "!PD5", 'z');
  CHECK(x->is_active_axis('x')); CHECK(!x->is_active_axis('y')); CHECK(!x->is_active_axis('z')); CHECK(z->is_active_axis('z')); CHECK(!z->is_active_axis('e'));
  McuStepper& base = *x; KC_CHECK_EQ(base.get_oid(), 0); KC_CHECK_EQ(z->get_oid(), 1);
  KcPinParams& sp = f.printer->pins().lookup_pin("PD7", true); KcPinParams& dp = f.printer->pins().lookup_pin("!PD8", true);
  McuStepperImpl r(*f.printer, "stepper_r", sp, dp, 6.283185307179586, 4096.0, std::nullopt, true);
  CHECK(r.units_in_radians()); CHECK(!x->units_in_radians());
}
```
- [ ] **Step 2: Run.** `UT 3 p4mvk_stepper_` ends with four failures (the stubs throw `NotPortedError` ending `: plan 3`).
- [ ] **Step 3: Implement** in `stepper.cpp`, each as the Python line for line: `set_position`: `mcu_pos = get_mcu_position()`, `kinematics().set_position(coord.at(0), coord.at(1), coord.at(2))`, `set_mcu_position(mcu_pos)` (the three-row triple of REF/m01 tape rows 103-105); `mcu_to_commanded_position`: `static_cast<double>(mcu_pos) * step_dist_ - mcu_position_offset_`; `calc_position_from_coord`: `kinematics().calc_position_from_coord(coord.at(0), coord.at(1), coord.at(2))`; `is_active_axis`: `kinematics().is_active_axis(axis) != 0`; `units_in_radians` returns the existing member; `get_oid` returns `oid_`.
- [ ] **Step 4: Retire the plan 2 pins.** In `host/test/kc/p3/test_motion_stepper.cpp` delete the two lines of `motion_stepper_shells` that call `s.set_position` and `s.mcu_to_commanded_position` (lines 113 and 115 at `e9b1430`) and change its comment to "one shell". `UT 4 p4mvk_stepper_` ends `4 passed, 0 failed, 0 skipped`; `UM 2` prints a pass line and two equal numbers.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 MK.2 stepper position arithmetic and axis queries".

### Task MK.3: `McuStepperImpl::get_past_mcu_position`

**Files:**
- Modify: `host/src/kc/motion/stepper.cpp`, `host/test/kc/p4/test_mvk_stepper.cpp`, `host/test/kc/p3/test_motion_stepper.cpp`

**Interfaces:**
- Consumes: contract 4.17 (`get_past_mcu_position`); `McuModel::print_time_to_clock`, `McuModel::flush_moves`, `chelper::StepCompress::find_past_position`, `chelper::Trapq::append`, `chelper::StepperKinematics::generate_steps` (all real since plan 1 and 2).
- Produces: the body. 1 test. Retires `stepper.cpp:200` and the last shell line of `motion_stepper_shells`.

- [ ] **Step 1: Write the failing test** (the stepper is built before `connect`, so the queue is registered in the steppersync that connect makes; one move of 1 mm at 1 mm/s is 128 steps of 2^-7 mm, step n at (n - 0.5) * 1312500 clocks of 168 MHz, from itersolve's half-step rule; the compression error is 4200 clocks, far below the 656,250-clock margin of the print time 0.5, which falls between step 64 and step 65):
```cpp
KC_TEST(p4mvk_stepper_past_position_before_during_after) {   // K/stepper.py:152-156 over stepcompress.c:586-612
  MkFixture f(kMkMcu); chelper::Trapq tq; auto s = mk_stepper(f); s->set_trapq(&tq); f.identify(); f.connect();
  tq.append(0.0, 0.0, 1.0, 0.0, 0., 0., 0., 1., 0., 0., 1.0, 1.0, 0.0);   // print_time, accel_t, cruise_t, decel_t, start xyz, axes_r xyz, start_v, cruise_v, accel
  KC_CHECK_EQ(mk_what_of([&] { s->generate_steps(2.0); f.mcu().flush_moves(2.0, 0.0); }), std::string());
  KC_CHECK_EQ(s->get_past_mcu_position(0.0), 0); KC_CHECK_EQ(s->get_past_mcu_position(0.5), 64);
  KC_CHECK_EQ(s->get_past_mcu_position(1.5), 128); KC_CHECK_EQ(s->get_past_mcu_position(2.0), 128);
}
```
- [ ] **Step 2: Run.** `UT 5 p4mvk_stepper_past` fails with `MCU_stepper.get_past_mcu_position: plan 3`.
- [ ] **Step 3: Implement** `get_past_mcu_position`: `clock = mcu_->print_time_to_clock(print_time)` then `stepcompress_.find_past_position(static_cast<uint64_t>(clock))` (the facade returns the `int64_t` that Python's `int(pos)` keeps; a negative clock is not reachable: a trigger time is positive).
- [ ] **Step 4: Run and retire.** Delete the remaining `get_past_mcu_position` line of `motion_stepper_shells` (line 114 at `e9b1430`, line 113 after MK.2) and change its comment to "no shell remains" (the test keeps its two no-throw checks, name unchanged). `UT 6 p4mvk_stepper_` ends `5 passed, 0 failed, 0 skipped`; `UM 3` passes. If the value at 0.5 is 63 or 65, recompute from the `queue_step` records of `f.mcu().sink()` (interval, count, add) before touching the assertion, and report it.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 MK.3 stepper get_past_mcu_position".

### Task MK.4: `McuStepperImpl` rotation distance and step direction

**Files:**
- Modify: `host/src/kc/motion/stepper.cpp`, `host/src/kc/motion/stepper_impl.h` (private `int orig_invert_dir_;` declared right after `invert_dir_`, initialised from `dir_pin.p.invert` in the constructor), `host/test/kc/p4/test_mvk_stepper.cpp`

**Interfaces:**
- Consumes: contract 4.17 (`set_rotation_distance`, `get_rotation_distance`, `set_dir_inverted`, `get_dir_inverted`), 4.10 (the row of event `stepper:set_dir_inverted`: sent by `McuStepperImpl::set_dir_inverted`, `values` none, `EventArgs::object` is the stepper as a `McuStepper*`, no handler in plan 3; a handler reads it with `static_cast<McuStepper*>(a.object)`); `chelper::StepCompress::set_invert_sdir`; `mcalc::step_dist`.
- Produces: the four bodies (`get_rotation_distance` returns `{rotation_dist_, static_cast<int64_t>(steps_per_rotation_)}`: contract 4.17 spells the second member `int64_t` although Python's value is a real; the only caller ignores it, K/kinematics/extruder.py:121; reported). 2 tests.

- [ ] **Step 1: Write the failing tests:**
```cpp
KC_TEST(p4mvk_stepper_rotation_distance_keeps_mcu_position) {   // K/stepper.py:110-117: the new step_dist is used by the inner get_mcu_position, then the outer _set_mcu_position restores
  MkFixture f(kMkMcu); auto s = mk_stepper(f); s->set_mcu_position(100); s->set_rotation_distance(16.0);
  KC_CHECK_BITS_EQ(s->step_dist(), 0.00390625); KC_CHECK_EQ(s->get_mcu_position(), 100); KC_CHECK_BITS_EQ(s->mcu_to_commanded_position(100), 0.0);
  auto rd = s->get_rotation_distance(); KC_CHECK_BITS_EQ(rd.first, 16.0); KC_CHECK_EQ(rd.second, (int64_t)4096);
}
KC_TEST(p4mvk_stepper_dir_inverted_event_and_state) {   // K/stepper.py:118-127; "!PE3" gives invert 1, so the pair starts as (true, true)
  MkFixture f(kMkMcu); auto s = mk_stepper(f); std::vector<void*> seen;
  f.printer->register_event_handler("stepper:set_dir_inverted", "MvkTest.dir", [&](const EventArgs& a) { seen.push_back(a.object); });
  CHECK(s->get_dir_inverted() == std::make_pair(true, true));
  s->set_dir_inverted(true); KC_CHECK_EQ(seen.size(), (size_t)0);   // unchanged: no event
  s->set_dir_inverted(false); CHECK(s->get_dir_inverted() == std::make_pair(false, true)); KC_CHECK_EQ(seen.size(), (size_t)1); CHECK(seen[0] == static_cast<McuStepper*>(s.get()));
  s->set_dir_inverted(false); KC_CHECK_EQ(seen.size(), (size_t)1);
  s->set_dir_inverted(true); CHECK(s->get_dir_inverted() == std::make_pair(true, true)); KC_CHECK_EQ(seen.size(), (size_t)2);
}
```
- [ ] **Step 2: Run.** `UT 7 p4mvk_stepper_` ends `5 passed, 2 failed, 0 skipped` (the stubs' `: plan 3` texts).
- [ ] **Step 3: Implement.** `set_rotation_distance`: `mcu_pos = get_mcu_position()`, `rotation_dist_ = r`, `step_dist_ = mcalc::step_dist(r, steps_per_rotation_)`, `install(sk_)` (the body of `set_stepper_kinematics(self._stepper_kinematics)`; its result is ignored), `set_mcu_position(mcu_pos)`: the tape order of the Python is two `itersolve_get_commanded_pos`, `itersolve_set_stepcompress`, `itersolve_set_trapq`, two more `itersolve_get_commanded_pos`, and `install` produces exactly that. `set_dir_inverted(bool)`: return when equal to `invert_dir_ != 0`; else `invert_dir_ = value ? 1 : 0`, `stepcompress_.set_invert_sdir(static_cast<uint32_t>(invert_dir_))`, then `printer_.send_event("stepper:set_dir_inverted", args)` with `args.object = static_cast<McuStepper*>(this)`. `get_dir_inverted` returns `{invert_dir_ != 0, orig_invert_dir_ != 0}`.
- [ ] **Step 4: Run.** `UT 8 p4mvk_stepper_` ends `7 passed, 0 failed, 0 skipped`; `UM 4` passes (the constructor change is invisible to plan 2).
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 MK.4 stepper rotation distance and direction". After this task is reviewed the controller can send exchange X2 (`s4-mvk` into `s4-mve`: ME.5 needs MK.4, ME.6 needs MK.2).

### Task MK.5: `McuStepperImpl` borrowed kinematics and the step-generation hooks

**Files:**
- Modify: `host/src/kc/motion/stepper.cpp`, `host/test/kc/p4/test_mvk_stepper.cpp`

**Interfaces:**
- Consumes: contract 4.17 (`set_stepper_kinematics_borrowed`: installs a kinematics the stepper does not own and returns the replaced one; the owned one is put back with `set_stepper_kinematics(already_owned)`), F2 0.7, 0.10; plan 2 `install`, `add_active_callback`, `generate_steps`.
- Produces: `set_stepper_kinematics_borrowed` (body `return install(&sk);`, no entry in `kinematics_`); 3 tests, of which the two `active_callback` tests pin plan 2 behaviour that G5 depends on (F5: "active-callback non-zero path untested") and pass at once.

- [ ] **Step 1: Write the tests:**
```cpp
KC_TEST(p4mvk_stepper_borrowed_kinematics_swap_and_restore) {   // F2 0.10; K/extras/force_move.py:80-92, K/stepper.py:167-176
  MkFixture f(kMkMcu); auto s = mk_stepper(f); chelper::StepperKinematics shared = chelper::StepperKinematics::cartesian('x');
  chelper::StepperKinematics* own = s->get_stepper_kinematics(); s->set_mcu_position(100);
  CHECK(s->set_stepper_kinematics_borrowed(shared) == own); CHECK(s->get_stepper_kinematics() == &shared); KC_CHECK_EQ(s->get_mcu_position(), 100);
  CHECK(s->set_stepper_kinematics(own) == &shared); CHECK(s->get_stepper_kinematics() == own); KC_CHECK_EQ(s->get_mcu_position(), 100);
  KC_CHECK_EQ(mk_what_of([&] { s->set_stepper_kinematics(&shared); }), std::string("set_stepper_kinematics: the kinematics is not owned by this stepper"));   // a borrowed one is never adopted
}
KC_TEST(p4mvk_stepper_active_callbacks_run_once_with_first_active_time) {   // K/stepper.py:216-229; REF/m01 tape rows 114-115 (check_active returns the first move's print time)
  MkFixture f(kMkMcu); chelper::Trapq tq; auto s = mk_stepper(f); s->set_trapq(&tq); f.identify(); f.connect();
  tq.append(0.25, 0.0, 1.0, 0.0, 0., 0., 0., 1., 0., 0., 1.0, 1.0, 0.0);   // trapq.c:98-116 puts the inactive null move [0, 0.25] in front
  int calls = 0; double seen = -1.; s->add_active_callback([&](double t) { calls++; seen = t; });
  s->generate_steps(0.1); KC_CHECK_EQ(calls, 0); KC_CHECK_EQ(s->active_callback_count(), (size_t)1);   // the null move ends after the flush time
  s->generate_steps(0.5); KC_CHECK_EQ(calls, 1); KC_CHECK_BITS_EQ(seen, 0.25); KC_CHECK_EQ(s->active_callback_count(), (size_t)0);
  s->generate_steps(0.6); KC_CHECK_EQ(calls, 1);
}
KC_TEST(p4mvk_stepper_active_callback_added_during_run_is_kept) {   // K/stepper.py:222-226: the list is replaced before the callbacks run (motor_disable re-arms from outside, stepper_enable.py:67)
  MkFixture f(kMkMcu); chelper::Trapq tq; auto s = mk_stepper(f); s->set_trapq(&tq); f.identify(); f.connect();
  tq.append(0.25, 0.0, 1.0, 0.0, 0., 0., 0., 1., 0., 0., 1.0, 1.0, 0.0);
  int calls = 0; McuStepperImpl* sp = s.get();
  s->add_active_callback([&](double) { calls++; sp->add_active_callback([&](double) { calls += 10; }); });
  s->generate_steps(0.5); KC_CHECK_EQ(calls, 1); KC_CHECK_EQ(s->active_callback_count(), (size_t)1);
  s->generate_steps(0.6); KC_CHECK_EQ(calls, 11); KC_CHECK_EQ(s->active_callback_count(), (size_t)0);
}
```
- [ ] **Step 2: Run.** `UT 9 p4mvk_stepper_` ends `9 passed, 1 failed, 0 skipped` (the borrowed test fails with the stub's `: plan 3` text); if either active-callback test fails, plan 2's `generate_steps` has a defect: fix it in this task with the test as its proof and list it in the as-built note.
- [ ] **Step 3: Implement** `set_stepper_kinematics_borrowed(chelper::StepperKinematics& sk)` as above.
- [ ] **Step 4: Run.** `UT 10 p4mvk_stepper_` ends `10 passed, 0 failed, 0 skipped` (the whole stepper file: 4 + 1 + 2 + 3); `UM 5` passes.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 MK.5 stepper borrowed kinematics and generation hooks".

### Task MK.6: `PrinterRail` aliases and the `as_endstop()` dispatch (RTTI ratchet 14 to 10)

**Files:**
- Create: `host/test/kc/p4/test_mvk_rail.cpp`
- Modify: `host/src/kc/motion/rail.cpp`, `host/src/kc/motion/rail_impl.h` (only if T0.7's spelling of the three declarations differs from the one below), `host/tools/kc_check_paths.sh`

**Interfaces:**
- Consumes: contract 4.17 (`PrinterRail::set_position(coord)` stepper.py:419-421, `get_commanded_position()` and `calc_position_from_coord(coord)`: the aliases of `steppers[0]` bound at :309-311), 4.12 and rule 6 (`PinObject::as_endstop()`, `EndstopObject`; the four `dynamic_cast` code lines of `rail.cpp` go), T0.2 (the `RTTI` literal of check h); `MkFixture`, `mk_stepper` shapes of MK.1-MK.2.
- Produces: `void PrinterRail::set_position(const std::vector<double>&)`, `double get_commanded_position() const`, `double calc_position_from_coord(const std::vector<double>&)`; `endstop_add_stepper` and `endstop_position` through `as_endstop()` with the same `KcError` text; the ratchet literal 10; 4 tests. Handed to hom (`calc_position_from_coord` in `Homing`, aliases in `CartKinematics`).

- [ ] **Step 1: Write the failing tests.** In the anonymous namespace: `struct MkEndstop : EndstopObject` (a constructor taking `McuModel&`; members `McuModel& m`, `std::vector<McuStepper*> added`, `std::optional<double> pos`; `get_mcu` returns `m`, `add_stepper` records `&stepper`, `get_steppers` returns `added`, `home_start` returns `nullptr`, `home_wait(t)` returns `t`, `query_endstop` returns 0, `get_position_endstop` returns `pos`) and `struct MkPlainPin : PinObject {}`; the rail of `stepper_x` with its `[stepper_x1]` is built the way plan 2's `motion_rail_` tests do (`MkFixture f(kMkMcu + kMkStepperX + kMkX1 + kMkStepperY); Config c = f.root.getsection("stepper_x"); auto rail = lookup_multi_rail(c); rail->setup_itersolve_cartesian('x');`):
```cpp
KC_TEST(p4mvk_rail_set_position_every_stepper) {   // K/stepper.py:419-421
  /* the rail above */ rail->set_position({1.5, 7.0, 9.0, 0.}); auto st = rail->get_steppers(); KC_CHECK_EQ(st.size(), (size_t)2);
  KC_CHECK_BITS_EQ(st[0]->get_commanded_position(), 1.5); KC_CHECK_BITS_EQ(st[1]->get_commanded_position(), 1.5);
}
KC_TEST(p4mvk_rail_aliases_use_the_primary_stepper) {   // K/stepper.py:309-311 bind steppers[0]
  /* the rail above */ rail->set_position({1.5, 7.0, 9.0, 0.}); auto st = rail->get_steppers(); st[1]->set_position({5.0, 0., 0.});
  KC_CHECK_BITS_EQ(rail->get_commanded_position(), 1.5); KC_CHECK_BITS_EQ(rail->calc_position_from_coord({2.0, 3.0, 4.0}), 2.0);
}
KC_TEST(p4mvk_rail_endstop_dispatch_through_the_virtual_accessor) {   // contract 4.12: no cast; K/stepper.py:313-320, 409
  MkFixture f(kMkMcu); auto s = mk_stepper(f); MkEndstop e(f.mcu()); PinObject& pin = e;
  endstop_add_stepper(pin, *s); KC_CHECK_EQ(e.added.size(), (size_t)1); CHECK(e.added[0] == s.get());
  CHECK(!endstop_position(pin).has_value()); e.pos = 1.25; KC_CHECK_BITS_EQ(*endstop_position(pin), 1.25);
}
KC_TEST(p4mvk_rail_endstop_unknown_pin_type_text) {   // the plan 2 text stays
  MkFixture f(kMkMcu); auto s = mk_stepper(f); MkPlainPin plain; const std::string want = "PrinterRail: the endstop object of this pin type is not supported";
  KC_CHECK_EQ(mk_what_of([&] { endstop_add_stepper(plain, *s); }), want); KC_CHECK_EQ(mk_what_of([&] { endstop_position(plain); }), want);
}
```
(`mk_stepper` is the `inline` helper of `mvk_testenv.h` that MK.2 added, in that header's anonymous namespace: this file uses it, no copy.)
- [ ] **Step 2: Run.** `UT 11 p4mvk_rail_` ends `1 passed, 3 failed, 0 skipped`: the two alias tests fail in the stubs, the dispatch test fails with the `KcError` text because the fake is not a `McuEndstop`, and the unknown-pin test passes at once (it pins the plan 2 text that must survive the rewrite).
- [ ] **Step 3: Implement.** In `rail.cpp`: the three alias bodies (`set_position`: every stepper in order; the other two on `steppers_.front()`); `endstop_add_stepper` is `EndstopObject* e = endstop.as_endstop(); if (!e) throw KcError(<the same text>); e->add_stepper(stepper);` and `endstop_position` returns `e->get_position_endstop()` (nullopt for `McuEndstop`, `z_offset` for the probe wrapper) after the same null test; drop the `probe_impl.h` include if nothing else in the file uses it; `#include <ph/kc/endstop.h>`. In `kc_check_paths.sh` change the two occurrences of 14 in the `RTTI` line and its message to 10 (a lowered literal is merged with the track that causes it, 4.12).
- [ ] **Step 4: Run and prove the ratchet.** `UT 12 p4mvk_rail_` ends `4 passed, 0 failed, 0 skipped`; `UM 6` passes (the plan 2 rail tests keep their behaviour); `git grep -n -E 'dynamic_(pointer_)?cast' -- host/src/kc host/include/ph/kc | command grep -v -E '^[^:]+:[0-9]+:[[:space:]]*//' | wc -l` prints `10`; `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (10 checks, 1 stubs)`; `bash host/tools/kc_gate/test_check_paths.sh` ends the line T0.3 fixed (`check_paths tests: ok (36 mutations rejected, clean tree and the fourteen fixtures pass)`); if `bash host/tools/kc_gate/test_check_paths.sh` fails after the literal change, stop and report to the controller (contract 3.2 gives that file to T0 alone; its checks M33 and M34 read the literal with `sed`, so no edit is expected).
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 MK.6 rail aliases and as_endstop dispatch".

### Task MK.7: `CartKinematics` state: `calc_position`, `set_position`, `note_z_not_homed`, `get_status`; the dual-carriage renumber

**Files:**
- Modify: `host/src/kc/motion/kinematics.cpp`, `host/src/kc/motion/kinematics_impl.h` (the stubs of 4.17 take bodies; no new public member), `host/test/kc/p4/test_mvk_cart.cpp`, `host/test/kc/p3/test_motion_toolhead.cpp` (line 152 only)

**Interfaces:**
- Consumes: contract 4.17 (`calc_position` cartesian.py:54-60, `set_position` :67-75, `note_z_not_homed` :76-78, `get_status` :124-130, `limits_`), 4.1 (`StatusVal::{dict, set, str, coord, find, entries, items}`), 4.2, 7.1, Q2; `PrinterRail::set_position` and `get_range` (MK.6).
- Produces: the four bodies; `[dual_carriage]` refusal renumbered `NotPortedError("CartKinematics.__init__", 5)`; 4 tests. `get_status` returns a Dict `{homed_axes: Str, axis_minimum: coord, axis_maximum: coord}` in that order (`homed_axes` = the letters of the axes whose `limits_` pair has `l <= h`, in x, y, z order; the two coords are `StatusVal::coord(x, y, z, 0.0)` of `axes_min`/`axes_max`, the `e` member a real). mva's `ToolHead::get_status` copies these three keys first (F2 16).

- [ ] **Step 1: Write the failing tests** (`#include <stdexcept>` in the file for `std::out_of_range`; helper in the file: `std::string mk_homed(CartKinematics& k) { return k.get_status(0.).find("homed_axes")->as_str(); }`):
```cpp
KC_TEST(p4mvk_cart_calc_position_by_rail_name) {   // cartesian.py:54-60
  MkFixture f(kMkMcu + kMkSections, true); CartKinematics& kin = f.toolhead()->get_kinematics();
  CHECK(kin.calc_position({{"stepper_x", 1.5}, {"stepper_y", 2.5}, {"stepper_z", 3.5}}) == (std::vector<double>{1.5, 2.5, 3.5}));
  bool out_of_range_seen = false; try { kin.calc_position({{"stepper_x", 1.0}}); } catch (const std::out_of_range&) { out_of_range_seen = true; }   // a missing name is the Python KeyError: the `map::at` of the body, not a stub's NotPortedError or another error (those fail the test as uncaught)
  CHECK(out_of_range_seen);
}
KC_TEST(p4mvk_cart_set_position_sets_rails_and_limits) {   // cartesian.py:67-75; every rail range is (0, 180)
  MkFixture f(kMkMcu + kMkSections, true); CartKinematics& kin = f.toolhead()->get_kinematics();
  kin.set_position({10., 20., 30., 0.}, {}); KC_CHECK_EQ(mk_homed(kin), std::string());
  const double want[3] = {10., 20., 30.}; for (int i = 0; i < 3; i++) KC_CHECK_BITS_EQ(kin.rails()[i]->get_commanded_position(), want[i]);
  kin.set_position({10., 20., 30., 0.}, {2, 0}); KC_CHECK_EQ(mk_homed(kin), std::string("xz"));   // axis order, not argument order
  kin.set_position({1., 2., 3., 0.}, {1}); KC_CHECK_EQ(mk_homed(kin), std::string("xyz"));
}
KC_TEST(p4mvk_cart_note_z_not_homed_and_motor_off) {   // cartesian.py:76-78, 99-100
  MkFixture f(kMkMcu + kMkSections, true); CartKinematics& kin = f.toolhead()->get_kinematics();
  kin.set_position({0., 0., 0., 0.}, {0, 1, 2}); KC_CHECK_EQ(mk_homed(kin), std::string("xyz"));
  kin.note_z_not_homed(); KC_CHECK_EQ(mk_homed(kin), std::string("xy"));
  f.printer->send_event("stepper_enable:motor_off", EventArgs{}); KC_CHECK_EQ(mk_homed(kin), std::string());
}
KC_TEST(p4mvk_cart_get_status_shape) {   // cartesian.py:124-130; F2 16 (axis_minimum [0,0,0,0], axis_maximum [180,180,180,0] on this config)
  MkFixture f(kMkMcu + kMkSections, true); StatusVal st = f.toolhead()->get_kinematics().get_status(1.0);
  KC_CHECK_EQ(st.entries().size(), (size_t)3); KC_CHECK_EQ(st.entries()[0].first, std::string("homed_axes")); KC_CHECK_EQ(st.entries()[1].first, std::string("axis_minimum")); KC_CHECK_EQ(st.entries()[2].first, std::string("axis_maximum"));
  const StatusVal* mx = st.find("axis_maximum"); CHECK(mx->is_coord()); KC_CHECK_EQ(mx->items().size(), (size_t)4);
  const double want[4] = {180., 180., 180., 0.}; for (int i = 0; i < 4; i++) { KC_CHECK_EQ((int)mx->items()[i].kind(), (int)StatusVal::Kind::Float); KC_CHECK_BITS_EQ(mx->items()[i].as_real(), want[i]); }
  CHECK(st.find("axis_minimum")->is_coord());
}
```
- [ ] **Step 2: Run.** `UT 13 p4mvk_cart_` ends `1 passed, 4 failed, 0 skipped` (MK.1's `p4mvk_cart_motor_off_event_row_and_no_throw` passes; its `p4mvk_env_` test does not match the filter; the four stubs fail).
- [ ] **Step 3: Implement** in `kinematics.cpp`, each as the Python line for line: `calc_position` (`stepper_positions.at(rail->get_name())` per rail, three elements; no dual-carriage branch), `set_position` (every rail `set_position(newpos)`, then `limits_.at(axis) = rails_[axis]->get_range()` for each axis of `homing_axes`), `note_z_not_homed` (`limits_[2] = {1.0, -1.0}`), `get_status`. Change the dual-carriage throw to plan 5 (`kinematics.cpp:29`, Q2) and, in `test_motion_toolhead.cpp` line 152, the expected text `CartKinematics.__init__: plan 3` to `CartKinematics.__init__: plan 5` (mva's task edits the neighbouring lines of that file; the edits do not overlap).
- [ ] **Step 4: Run.** `UT 14 p4mvk_cart_` ends `5 passed, 0 failed, 0 skipped`; `UM 7` passes.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 MK.7 CartKinematics position, limits and status".

### Task MK.8: `CartKinematics::check_move` and `_check_endstops` (needs mva's `Move`)

**Files:**
- Modify: `host/src/kc/motion/kinematics.cpp`, `host/src/kc/motion/kinematics_impl.h` (private `void check_endstops(Move& move) const;`), `host/test/kc/p4/test_mvk_cart.cpp`

**Interfaces:**
- Consumes: contract 4.17 (`check_move` cartesian.py:101-123, `Move` of `move.h`: `end_pos`, `axes_d`, `move_d`, `limit_speed`, `move_error`; `move_error` returns the `ph::kc::CommandError` that the caller throws, D9), F2 4 (the Z path of `m03`, `m06`, `m18`, the range text of `m20` K#5, `Must home axis first` of `m24`), 2.2. NEEDS from mva, by exchange X1 (contract 2.2: the controller merges the reviewed `s4-mva` after MA.6 into `s4-mvk`) before this task starts: the real `Move` constructor (toolhead.py:15-50), `limit_speed` (:51-58) and `move_error` (:61-64). Until then the first run fails in `Move`'s stub; stop and report, never fake a `Move` (cross-track need).
- Produces: the two bodies; 5 tests (the fifth is Review Focus 4 of the overview). The scenarios that observe them at G5: `m24`, `m25`, `m35`, `m03`, `m06`, `m18`, `m20`.

- [ ] **Step 1: Write the failing tests** (helper: `std::string mk_cm(MkFixture& f, CartKinematics& k, std::vector<double> a, std::vector<double> b)` builds `Move m(*f.toolhead(), a, b, 100.)`, calls `k.check_move(m)` and returns the `what()` of a `CommandError` it throws, `""` when none; `mk_home(k)` is `k.set_position({0., 0., 0., 0.}, {0, 1, 2})`; the texts are `"%s: %.3f %.3f %.3f [%.3f]"` of `end_pos`, toolhead.py:61-64):
```cpp
KC_TEST(p4mvk_cart_check_move_unhomed_text) {   // limits (1.0, -1.0): cartesian.py:101-109
  /* fixture, kin */ KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {10,0,0,0}), std::string("Must home axis first: 10.000 0.000 0.000 [0.000]"));
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {0,0,5,0}), std::string("Must home axis first: 0.000 0.000 5.000 [0.000]"));
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {0,0,0,5}), std::string());   // an extrude-only move moves no axis: the first flush of m23 passes
  kin.set_position({0., 0., 0., 0.}, {1}); KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {10,10,0,0}), std::string("Must home axis first: 10.000 10.000 0.000 [0.000]"));   // only y is homed
}
KC_TEST(p4mvk_cart_check_move_range_texts) {   // after homing, every rail is (0, 180); REF/m20 K#5 has the same text for X 500
  /* fixture, kin */ mk_home(kin);
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {500,0,0,0}), std::string("Move out of range: 500.000 0.000 0.000 [0.000]"));
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {10,200.5,0,0}), std::string("Move out of range: 10.000 200.500 0.000 [0.000]"));
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {0,0,500,0}), std::string("Move out of range: 0.000 0.000 500.000 [0.000]"));
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {180,180,0,0}), std::string());   // the limits are inclusive
}
KC_TEST(p4mvk_cart_check_move_xy_passes_unchanged) {   // cartesian.py:115-117: a move without Z keeps the toolhead limits (accel 3000, velocity 100 of the call)
  /* fixture, kin */ mk_home(kin); Move m(*f.toolhead(), {0,0,0,0}, {10,0,0,0}, 100.); kin.check_move(m);
  KC_CHECK_BITS_EQ(m.accel, 3000.0); KC_CHECK_BITS_EQ(m.max_cruise_v2, 10000.0);
}
KC_TEST(p4mvk_cart_check_move_z_limit_speed) {   // cartesian.py:118-123 with max_z_velocity 15 and max_z_accel 200 (kMkPrinter)
  /* fixture, kin */ mk_home(kin); Move z(*f.toolhead(), {0,0,0,0}, {0,0,10,0}, 100.); kin.check_move(z);
  KC_CHECK_BITS_EQ(z.accel, 200.0); KC_CHECK_BITS_EQ(z.max_cruise_v2, 225.0); KC_CHECK_BITS_EQ(z.min_move_t, 10.0 / 15.0);
  Move d(*f.toolhead(), {0,0,0,0}, {3,4,12,0}, 100.); kin.check_move(d);   // move_d = 13, z_ratio = 13 / 12
  KC_CHECK_BITS_EQ(d.accel, 200.0 * (13.0 / 12.0));
}
KC_TEST(p4mvk_cart_check_move_untouched_axes_are_not_checked) {   // Review Focus 4, cartesian.py:101-123: the end-position test calls _check_endstops, which tests only the axes that move (move.axes_d[i])
  /* fixture, kin (fresh: every limit is (1.0, -1.0)) */ kin.set_position({0., 0., 0., 0.}, {1});         // only Y homed
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {0,10,0,0}), std::string());                                     // x end position 0 is outside (1.0, -1.0) but x does not move
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {5,10,0,0}), std::string("Must home axis first: 5.000 10.000 0.000 [0.000]"));
  kin.set_position({250., 0., 0., 0.}, {0, 1, 2});                                                      // SET_KINEMATIC_POSITION X=250: X outside its (0, 180), Y and Z inside
  KC_CHECK_EQ(mk_cm(f, kin, {250,0,0,0}, {250,10,0,0}), std::string());                                 // Y only: no error
  KC_CHECK_EQ(mk_cm(f, kin, {250,0,0,0}, {260,0,0,0}), std::string("Move out of range: 260.000 0.000 0.000 [0.000]"));   // X further out
  KC_CHECK_EQ(mk_cm(f, kin, {250,0,0,0}, {100,0,0,0}), std::string());                                  // X back inside
}
```
- [ ] **Step 2: Run.** `UT 15 p4mvk_cart_check` ends `0 passed, 5 failed, 0 skipped` with the `: plan 3` text of `CartKinematics.check_move` (the T0.7 stub); a failure inside `Move`'s own stub means mva's work is missing: stop (Interfaces).
- [ ] **Step 3: Implement** `check_endstops` and `check_move` in `kinematics.cpp`, line for line: `check_endstops`: for `i` in 0..2, when `move.axes_d[i] != 0.` and `end_pos[i] < limits_[i].first || end_pos[i] > limits_[i].second`: `throw move.move_error("Must home axis first")` when `limits_[i].first > limits_[i].second`, else `throw move.move_error()`. `check_move`: `xpos, ypos = end_pos[0], end_pos[1]`; when outside the x or y pair call `check_endstops`; `if (move.axes_d[2] == 0.) return;`; `check_endstops` again; `z_ratio = pynum::py_div(move.move_d, std::fabs(move.axes_d[2]))`; `move.limit_speed(max_z_velocity_ * z_ratio, max_z_accel_ * z_ratio)` (no fused operation: the build has `-ffp-contract=off`).
- [ ] **Step 4: Run.** `UT 16 p4mvk_cart_` ends `10 passed, 0 failed, 0 skipped`; `UM 8` passes.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 MK.8 CartKinematics check_move".

### Task MK.9: Merge-readiness check and the as-built note

**Files:**
- Create: `docs/dev/kc-as-built-p4-mvk.md`

**Interfaces:**
- Consumes: contract 2.1 (last paragraph), 8.4, 10.2; T0.1's baseline counts in `docs/dev/kc-as-built-p4-base.md`.
- Produces: the note; the verdict lines below.

- [ ] **Step 1: The units.** `JW JT --name s2-p4-mvk-final --target kc_t0_tests --target kc_p2_tests --target kc_p3_tests --target kc_p4_tests --run 'for e in kc_t0_tests kc_p2_tests kc_p3_tests kc_p4_tests; do echo "== $e"; ./$e | tail -n 1; done; ./kc_p4_tests p4mvk_ | tail -n 1; ./kc_p4_tests --list | grep -c ^p4mvk_; ./kc_p4_tests --list | grep -vc ^p4mvk_'`: the first three counts equal T0.1's (`6`, `67` and `337` passed, 0 failed, 0 skipped); `kc_p4_tests` ends `<25 + t> passed, 0 failed, 0 skipped` with t the last number printed (the listed names that are not this track's: the two `p4t0_` names and the A-set tests that HO-A put in the branch); the `p4mvk_` filter prints `25 passed, 0 failed, 0 skipped` and the list count is `25` (1 env, 10 cart, 10 stepper, 4 rail). Then `JV JT --name s2-p4-mvk-ut --target kc_p1_tests --run './kc_p1_tests | tail -n 1'` ends `132 passed, 0 failed, 0 skipped` (T0.1's 131 plus T0.3's PR9 test): `kc_p1_tests` needs `/shared` for its two W1 replay tests, so its whole-executable count runs on `jogelab-vm`, never on jogewindows.
- [ ] **Step 2: Sanitizers.** `JW JT --name s2-p4-mvk-san --target kc_p4_tests --run 'cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo "asan-init kc_p4_tests $(nm kc_p4_tests | grep -c __asan_init)" && ./kc_p4_tests p4mvk_ 2>&1 | tail -n 3'`: `asan-init kc_p4_tests` above 0, last line `25 passed, 0 failed, 0 skipped`, no `AddressSanitizer` or `runtime error:` line.
- [ ] **Step 3: The config phase is unchanged** (this track edits the constructor of `CartKinematics`, `rail.cpp` and `stepper.cpp`): `KG G4 --only 4,5,6,11` prints no `[FAIL` and every stage ends in an `[ok]` line (the config phase of the 32 old ids is byte-identical, as T0.7's proof; stage 4 rebuilds the private homes that stage 5 reads under this prefix).
- [ ] **Step 4: Guard and branch gate.** `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (10 checks, 1 stubs)`; the RTTI count of MK.6 step 4 prints `10`. `KG G5 --branch` on the clean committed tree: with the base's stub `g5.sh` every stage except `paths` and `old` (the shared stages, which print their own `[ok]` lines) prints `g5 <stage> partial (needs the gate track) [ok]` and the last line starts `GATE G5: PASS (partial:`; with the gate track's `g5.sh` in the history `inputs`, `build`, `pi`, `paths`, `old` end `[ok]`, stage 3 prints `g5 unit p4mvk: 25 passed, 0 failed, 0 skipped [ok]` and `g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]` (the other groups print `needs <token>` on a branch whatever the history holds); HO-A is in the branch, so `ckpt` runs in full and prints `g5 ckpt: m21 ran, end=eof_restart, t=<n> rows [ok]` and `g5 ckpt: m21 tape and M classes equal [ok]`; `run`, `compare`, `fuzz`, `sanitizers` print `needs HO-B`, and the last line is `GATE G5: PASS (partial: ...)`. This track's first integration verdicts are the controller's: HO-M's `p4mvk_` group and, at HO-B, scenarios `m03`, `m06`, `m18`, `m20`, `m24`, `m25`, `m33`, `m34`, `m35`, `m37` of G5.
- [ ] **Step 5: Write `docs/dev/kc-as-built-p4-mvk.md`**: frozen interfaces (the public members of MK.2-MK.7 with their Python lines, `limits_`, `check_endstops`, `orig_invert_dir_`, `mvk_testenv.h`); measured numbers (the counts of steps 1-4, the RTTI count 10); retired and renumbered shells (`stepper.cpp:198, 200, 202` retired, `kinematics.cpp:35` retired, the dual-carriage refusal renumbered to plan 5, the three lines of `motion_stepper_shells`, line 152 of `test_motion_toolhead.cpp`); deviations (`get_rotation_distance` second member truncated to `int64_t` as contract 4.17 spells it while Python's value is a real; `update_limits` (idex only), `dump_steps` and `note_homing_end` (file mode skips it) not ported: no corpus path reaches them; the fixture copy instead of an include of plan 2's `motion_testenv.h`, the duplication that contract Changes 29 mandates; `mk_stepper` is defined once, in `mvk_testenv.h`); UNVERIFIED carried forward (the exact tape row order of `set_position`, `set_rotation_distance` and `set_dir_inverted` is checked only by the G5 `m01`-`m37` tape compare after HO-A, because the tape seam is `wrt`'s; the 0.5 s value of MK.3 is derived, not measured). Commit `kc: plan 3 MK.9 mvk as-built note`. This is a docs-only commit after the verdict of Step 4: run `KG G5 --branch --only 10` and expect the `paths` line `[ok]` with `paths head` naming this commit. **After this task is reviewed and committed the controller can merge the second part of `mvk` (before HO-M, first of mvk, mva, mve) and send exchange X3 (`s4-mvk` into `s4-mva`: MA.13 needs the kinematics runtime).**
