# Stage 2 Plan 3, gcm track (GCodeMove)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the `GCodeMove` runtime: the sixteen commands, the event handlers and `get_status`.

**Architecture:** Each handler becomes a private member behind unchanged registrations and is tested through a fake transform and a fake toolhead; the whole track is the A-set because the `G90` of `m21` runs it.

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

## Track gcm (GCodeMove: the 16 commands, the event handlers, `get_status`, the move-transform chain)

Branch `s4-gcm` in `/home/joseph/klipper-esp32-full/wt-s4-gcm` (contract 2.1), forked at HO-0 from `stage2-core`. The track delivers the runtime of `extras/gcode_move.py` 52-276 in `host/src/kc/motion/gcode_move.cpp`: the six event handlers, the 16 command bodies (`G1`, `G0`, `G20`, `G21`, `M82`, `M83`, `G90`, `G91`, `G92`, `M114`, `M220`, `M221`, `SET_GCODE_OFFSET`, `SAVE_GCODE_STATE`, `RESTORE_GCODE_STATE`, `GET_POSITION`), the `Module::get_status` body and the move-transform chain behaviour that `bed_mesh`, `skew_correction`, `exclude_object` and `named_offsets` rely on. It retires the 10 shell sites `gcode_move.cpp:50-56, 62, 64-66` (contract 7.1) and adds no E row (registrations keep their order and labels).
A-set: all of it (GM.1 to GM.10, checked and closed by GM.11); there is no second merge. **After GM.11 is reviewed and committed the controller can merge the A-set** (`G90` is a `GCodeMove` command that `m21` runs; it works from GM.2 on). Every task is independent of other tracks: tests use the fakes of `gcm_testenv.h` (a recording `MoveTransform` and a `ToolHead` that is also one), so no hand-off is awaited.
It hands over at HO-A: the `gcode_move` status body (the S writer walks it, contract 4.2) and every `GCodeMove` command to the dispatch loop of `run`; the chain behaviour of GM.3 to `msh` (HO-D). Its first integration verdicts are the controller's: HO-A `ckpt` (`m21`), then at HO-B scenarios `m15`, `m16`, `m17`, `m20`, `m29`-`m32`, `m40` (the S objects `gcode_move` and `toolhead`), and at HO-C the `G28` path through `homing:home_rails_end`.
Gate that closes it: the `p4gcm_` group (38 tests), `paths` and `old` of G5 on the branch (every other stage prints its partial note, 8.4) and the G4 config-phase regression of GM.11.

Track conventions (every task). Cluster jobs only (the owner's rule: every compile, test and reference run goes to the jogelab cluster over all capable nodes, never to the 2-core laptop); the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash -n` and text filters (`sed`, `awk`, `sort`, `wc`; write `command grep`, plain `grep` only inside run strings); never python (not even `python3 --version`), cmake, ninja, a compiler or a test executable. Run from `/home/joseph/klipper-esp32-full/wt-s4-gcm`. Shorthands, written out literally: `JT` = `host/tools/jogelab-test.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000` (musl: every build and unit run of this track); `UT <n> <filter>` = `JW JT --name s2-p4-gcm-ut --target kc_p4_tests --run './kc_p4_tests <filter>'`; `UP <n> <filter>` = the same with `kc_p3_tests` and the name `s2-p4-gcm-ut` (the plan 2 regressions); `KG <args>` = `GATE_PREFIX=s2-p4-gcm- bash host/tools/kc_gate.sh --track p4 <args>`. Job names are `s2-p4-gcm-<what>` (a measurement that is no part of a gate: `s2-p4-gcm-meas-<what>`). A C++ run passes when its last line is `<k> passed, 0 failed, 0 skipped` with k the number of tests the step names (the registry filter is a SUBSTRING match, so every name holds `p4gcm_` once, at position 0; exit 77 is a failure); a red run ends with a failed count above 0 and, for a command that is still a shell, the text `GCodeMove.<site>: plan 3` (cumulative counts of the group after each task: GM.1 2, GM.2 6, GM.3 16, GM.4 19, GM.5 23, GM.6 27, GM.7 30, GM.8 33, GM.9 35, GM.10 38). No Python run is needed. Run strings hold no single quote (inner quotes are double). Test files: `#include "../kctest.h"`, `#include "gcm_testenv.h"`, `#include "../../../src/kc/motion/gcode_move_impl.h"`, `using namespace ph::kc;`, every helper in an anonymous namespace (contract 3.7); `KC_CHECK_EQ` binds its first argument with `auto&&`, so bind a returned vector to a local first. Values that Python derives are asserted with `KC_CHECK_BITS_EQ` when they are dyadic (exact) or cited from a reference, and with `gm_near` (1e-9) otherwise; bit equality of everything else is the G5 compare of `gcode_move` (S). Code follows Python's operation order (left to right, no regrouping; the core builds with `-ffp-contract=off`); a Python float is "real" in every comment (rule 6 words never appear in `host/src/kc` or `host/include/ph/kc`); no new `dynamic_cast` (the ratchet counts it). A command error is `throw ph::gc::CommandError(text)` (D9) and a handler returns `ph::gc::Step::done()` only (D21). New C++ files start with `// SPDX-License-Identifier: GPL-3.0-only`; no personal name, LAN address or Wi-Fi name in any file (rule 7). Every commit step is preceded by `bash host/tools/kc_check_paths.sh` (text only; its last line must start `kc_check_paths: ok`). Commits: `git commit -m "kc: plan 3 GM.<n> <title>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed.

### Task GM.1: Test environment and `get_status`

**Files:**
- Create: `host/test/kc/p4/gcm_testenv.h`, `host/test/kc/p4/test_gcm_status.cpp`
- Modify: `host/src/kc/motion/gcode_move_impl.h`, `host/src/kc/motion/gcode_move.cpp`

**Interfaces:**
- Consumes: contract 4.1 (`StatusVal`), 4.2 (`Module::get_status`, frozen at HO-0), 3.7; `TestHostEnv` and `load_text` of `p4_testenv.h` (T0.7; copy `load_text` from `host/test/kc/p3/p3_testenv.h` when it lacks it); the model `host/test/kc/p3/motion_testenv.h` (plan 2's fixture lives in another executable's directory, so it is copied, never included).
- Produces: in the anonymous namespace of `gcm_testenv.h`, every name prefixed `Gm`, `gm_` or `kGm`: `kGmMcu` (`[mcu]\nserial: /dev/null\n`); `GmFixture` (the fakes and the `MotionFixture` of `motion_testenv.h`, from the comment "the recording fakes of the other tracks' units" to the end of `delta()`, renamed with the prefix, over `p4_testenv.h`'s `TestHostEnv`; the verbatim copy of `MotionFixture` is the duplication that contract Changes 29 mandates and records, no helper is shared across tracks); `GmTransform : MoveTransform` (public `std::string name`, `std::vector<std::string>* log` (null: no log), `std::vector<double> pos`, `std::vector<std::pair<std::vector<double>, double>> moves`, `std::string throw_text`; `get_position()` logs `<name>.get_position` and returns `pos`; `move(newpos, speed)` logs `<name>.move`, then throws `ph::gc::CommandError(throw_text)` when `throw_text` is non-empty (nothing recorded), else appends `{newpos, speed}`); `GmToolHead : ToolHead, MoveTransform` (the `FakeToolHead` of `test_motion_gcodemove.cpp`, with `pos` and `moves` like `GmTransform`); `GmRig` (members `GmFixture f`, `GmTransform tr`, `std::shared_ptr<GCodeMoveImpl> gm`; constructor `GmRig(bool ready = true, std::vector<double> pos = {0., 0., 0., 0.})` loads `gcode_move` as `load_gcode_move` of `test_motion_gcodemove.cpp` does and, when `ready`, sets `tr.pos = pos`, calls `gm->set_move_transform(&tr)`, `reg_ready()` and `gm->handle_ready()`; `void reg_ready()` = `f.printer->gcode().registry().set_ready(true)`); `gm_add_toolhead(GmRig&)` (registers a `GmToolHead` as `toolhead` with `add_object(..., lbl::AddPrinterObjects)`, returns the `shared_ptr`); `gm_run(GmRig&, const std::string& line)` (the dispatch of contract 4.4 without the counted line: `ph::gc::parse_line`, a `GCodeCommand` with `need_ack` false whose respond callback appends to a vector, `registry().find(command)`, `reparse_extended()` when the entry is `extended`, `entry->fn(gcmd)` whose result must be `Step::Kind::Done`; returns the responses); `gm_err(GmRig&, const std::string& line)` (the `text()` of the `ph::gc::CommandError` that `gm_run` throws, `""` when none; any other exception propagates); `gm_what_of(fn)`; `gm_real(r, key)`, `gm_flag(r, key)`, `gm_coord(r, key)` (the `std::vector<double>` of a status Coord) over `r.gm->get_status(0.)`; `gm_near(a, b)`. In `gcode_move_impl.h` (public): `StatusVal get_status(double eventtime) override;` and, private, `std::vector<double> get_gcode_position() const;` `double get_gcode_speed() const;` `double get_gcode_speed_override() const;`. 2 tests.

- [ ] **Step 1: Write the failing tests** in `test_gcm_status.cpp`, then `gcm_testenv.h` as listed:
```cpp
KC_TEST(p4gcm_status_initial_values_and_key_order) {   // K/extras/gcode_move.py:97-108; F2 3.5; REF/m05 S#0
  GmRig r; StatusVal s = r.gm->get_status(0.0); std::vector<std::string> keys; for (const auto& e : s.entries()) keys.push_back(e.first);
  KC_CHECK_EQ(keys, (std::vector<std::string>{"speed_factor", "speed", "extrude_factor", "absolute_coordinates", "absolute_extrude", "homing_origin", "position", "gcode_position"}));
  KC_CHECK_BITS_EQ(gm_real(r, "speed_factor"), 1.0); KC_CHECK_BITS_EQ(gm_real(r, "speed"), 1500.0); KC_CHECK_BITS_EQ(gm_real(r, "extrude_factor"), 1.0);   // F2 3.5: 25 / (1 / 60) is exactly 1500.0
  CHECK(gm_flag(r, "absolute_coordinates")); CHECK(gm_flag(r, "absolute_extrude"));
  for (const char* k : {"speed_factor", "speed", "extrude_factor"}) CHECK(s.find(k)->kind() == StatusVal::Kind::Float);
}
KC_TEST(p4gcm_status_coords_are_flagged_lists_of_four_reals) {   // :105-107: Coord(*homing_position), Coord(*last_position), Coord(*_get_gcode_position())
  GmRig r(true, {1., 2., 3., 4.}); StatusVal s = r.gm->get_status(0.0);
  for (const char* k : {"homing_origin", "position", "gcode_position"}) { CHECK(s.find(k)->is_coord()); KC_CHECK_EQ(s.find(k)->items().size(), (size_t)4); }
  CHECK(gm_coord(r, "position") == (std::vector<double>{1., 2., 3., 4.})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{1., 2., 3., 4.})); CHECK(gm_coord(r, "homing_origin") == (std::vector<double>{0., 0., 0., 0.}));
}
```
- [ ] **Step 2: Run.** `UT 1 p4gcm_` builds and ends `0 passed, 2 failed, 0 skipped`; both fail with the text `GCodeMove.get_status: plan 3` (the `Module` default of T0.7).
- [ ] **Step 3: Implement** `GCodeMoveImpl::get_status` in `gcode_move.cpp`: the three private helpers (`p = last_position - base_position` per axis, then `p[3] /= extrude_factor`; `speed / speed_factor`; `speed_factor * 60.`) and the dict in the key order of `gcode_move.py:99-108` (`StatusVal::real` for the three reals, `boolean` for the two flags, `StatusVal::coord` for the three positions).
- [ ] **Step 4: Run.** `UT 2 p4gcm_` ends `2 passed, 0 failed, 0 skipped`; `UP 1 motion_gcode_move_` ends `4 passed, 0 failed, 0 skipped` (plan 2 regression).
- [ ] **Step 5: Commit**, subject "kc: plan 3 GM.1 gcm test environment and gcode_move get_status".

### Task GM.2: Wire every handler to a member; `G20`, `G21`, `M82`, `M83`, `G90`, `G91`, the three `reset_last_position` events

**Files:**
- Create: `host/test/kc/p4/test_gcm_flags.cpp`, `host/test/kc/p4/test_gcm_events.cpp`
- Modify: `host/src/kc/motion/gcode_move_impl.h`, `host/src/kc/motion/gcode_move.cpp`

**Interfaces:**
- Consumes: GM.1 helpers; `ph::gc::Handler`, `ph::gc::Step::done()`, `lbl::GCodeMove*` (`labels_motion.h`); contract 4.4 (D9, D21).
- Produces: private members of `GCodeMoveImpl`: `void cmd_G1(ph::gc::GCodeCommand&)`, `cmd_G20`, `cmd_G21`, `cmd_M82`, `cmd_M83`, `cmd_G90`, `cmd_G91`, `cmd_G92`, `cmd_M220`, `cmd_M221`, `cmd_SET_GCODE_OFFSET`, `cmd_SAVE_GCODE_STATE`, `cmd_RESTORE_GCODE_STATE`, `cmd_M114`, `cmd_GET_POSITION` (15 members: `G0` shares `cmd_G1`), `void handle_shutdown()`, `void handle_activate_extruder()`, `void handle_home_rails_end(const EventArgs&)`; no `cmd_*` or `handle_*` member becomes public (contract Changes 37 allows exactly three public names). A pointer to a private member cannot be formed at namespace scope, so the loop table moves into the constructor body: `kLoopCommands` and `LoopCommand` leave the anonymous namespace of `gcode_move.cpp` and the constructor holds a local array of `{name, owner, help, pointer to member}` rows (same rows, same order, `void (GCodeMoveImpl::*)(ph::gc::GCodeCommand&)` as the fourth member), from which it forms each handler lambda. `motion_shell.h` is no longer included. 4 tests (three in `test_gcm_flags.cpp`, one in `test_gcm_events.cpp`).

- [ ] **Step 1: Write the failing tests** in `test_gcm_flags.cpp`, plus the event test in `test_gcm_events.cpp`:
```cpp
KC_TEST(p4gcm_event_reset_last_position_on_three_events) {   // gcode_move.py:13-18, 109-111; F2 3.3
  GmRig r; double v = 1.0; for (const char* ev : {"toolhead:set_position", "toolhead:manual_move", "gcode:command_error"}) { r.tr.pos = {v, v, v, v}; r.f.printer->send_event(ev); CHECK(r.gm->last_position() == r.tr.pos); v += 1.0; }
}
```
the three flag tests:
```cpp
KC_TEST(p4gcm_flags_g90_g91_m82_m83) {   // gcode_move.py:151-162
  GmRig r; gm_run(r, "G91"); CHECK(!gm_flag(r, "absolute_coordinates")); CHECK(gm_flag(r, "absolute_extrude")); gm_run(r, "G90"); CHECK(gm_flag(r, "absolute_coordinates"));
  gm_run(r, "M83"); CHECK(!gm_flag(r, "absolute_extrude")); CHECK(gm_flag(r, "absolute_coordinates")); gm_run(r, "M82"); CHECK(gm_flag(r, "absolute_extrude"));
}
KC_TEST(p4gcm_flags_g20_raises_inches_error) {   // :145-147; F2 3.2
  GmRig r; KC_CHECK_EQ(gm_err(r, "G20"), std::string("Machine does not support G20 (inches) command")); CHECK(r.tr.moves.empty());
}
KC_TEST(p4gcm_flags_g21_changes_nothing) {   // :148-150
  GmRig r(true, {1., 2., 3., 4.}); gm_run(r, "G21"); CHECK(r.tr.moves.empty()); CHECK(gm_coord(r, "position") == (std::vector<double>{1., 2., 3., 4.})); CHECK(gm_flag(r, "absolute_coordinates") && gm_flag(r, "absolute_extrude"));
}
```
- [ ] **Step 2: Run.** `UT 3 p4gcm_` ends `2 passed, 4 failed, 0 skipped`; the four fail with `GCodeMove.cmd_G91: plan 3`, `GCodeMove.cmd_G20: plan 3`, `GCodeMove.cmd_G21: plan 3` and `GCodeMove.reset_last_position: plan 3`.
- [ ] **Step 3: Implement.** In the constructor replace every `motion_shell_*` argument by a call of the matching member, in the same order, with the same event names, owner labels, `when_not_ready` flags and help texts (so the 7 + 16 E rows do not change): the six event registrations become lambdas (`reset_last_position()` for the three `reset_last_position` events, `handle_*` for the other three), the 15 command bodies become `[this, fn](ph::gc::GCodeCommand& g) { (this->*fn)(g); return ph::gc::Step::done(); }`, formed inside the constructor, with `fn` the pointer to member of the constructor-local table row (`G0`, `M114` and `GET_POSITION` keep their own registrations after the loop, with `&GCodeMoveImpl::cmd_G1`, `cmd_M114`, `cmd_GET_POSITION`; `G0` and `G1` share `cmd_G1`); the members stay private. Every member except the six below starts as `throw NotPortedError(lbl::<its label>, 3)` (the text of the shell it replaces). Real now: `cmd_G20` throws `ph::gc::CommandError("Machine does not support G20 (inches) command")`; `cmd_G21` does nothing; `cmd_M82`, `cmd_M83` set `absolute_extrude_` true and false; `cmd_G90`, `cmd_G91` set `absolute_coord_` true and false. Update the header comment ("shells" now means the members still throwing).
- [ ] **Step 4: Run and regress.** `UT 4 p4gcm_` ends `6 passed, 0 failed, 0 skipped`; `UP 2 motion_gcode_move_` ends `4 passed, 0 failed, 0 skipped` (the registration rows are unchanged: `motion_gcode_move_constructor_rows`); `command grep -n "NotPortedError\|plan 3\|motion_shell" host/test/kc/p3/test_motion_gcodemove.cpp` prints nothing (no pin of a retired shell: contract 3.8 names this file, but no line of it needs an edit; GM.11 records it).
- [ ] **Step 5: Commit**, subject "kc: plan 3 GM.2 gcode_move handlers wired, G20 G21 M82 M83 G90 G91".

### Task GM.3: `G1` and `G0` (axes, the move call) and the transform chain

**Files:**
- Create: `host/test/kc/p4/test_gcm_move.cpp`
- Modify: `host/src/kc/motion/gcode_move.cpp`

**Interfaces:**
- Consumes: GM.1 and GM.2; `ph::gc::py_float` (`ph/gcode_rt/py_num.h`); contract 4.11 (`MoveTransform::move` of `units/gcode_move.h`).
- Produces: `GCodeMoveImpl::cmd_G1` for the axes X, Y, Z (the `E` and `F` branches are GM.4): every present axis is converted with `py_float`; a failed conversion throws `ph::gc::CommandError("Unable to parse move '" + commandline + "'")` and leaves the axes before it changed; relative (`!absolute_coord_`): `last_position_[i] += v`; else `last_position_[i] = v + base_position_[i]`; then `position_source_->move(last_position_, speed_)` (the outermost transform, or the toolhead; a null source is `KcError`). `position_source_` is the one object that Python binds as `move_with_transform` and `position_with_transform` together. 10 tests.

- [ ] **Step 1: Write the failing tests** in `test_gcm_move.cpp`:
```cpp
KC_TEST(p4gcm_g1_absolute_sets_position_and_calls_move) {   // gcode_move.py:117-125, 143
  GmRig r; gm_run(r, "G1 X10 Y-5 Z2.5"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)1); if (r.tr.moves.empty()) return;
  CHECK(r.tr.moves[0].first == (std::vector<double>{10., -5., 2.5, 0.})); KC_CHECK_BITS_EQ(r.tr.moves[0].second, 25.0);   // no F: the initial speed
  gm_run(r, "G1 Y7"); CHECK(r.tr.moves.back().first == (std::vector<double>{10., 7., 2.5, 0.}));   // an absent axis keeps its value
}
KC_TEST(p4gcm_g1_relative_adds_to_last_position) {   // :120-122
  GmRig r(true, {1., 2., 3., 4.}); gm_run(r, "G91"); gm_run(r, "G1 X10"); gm_run(r, "G1 X10 Z-1"); CHECK(r.gm->last_position() == (std::vector<double>{21., 2., 2., 4.}));
}
KC_TEST(p4gcm_g1_g0_is_the_same_handler) {   // :35
  GmRig r; gm_run(r, "G0 X5 Y6"); gm_run(r, "G1 X5 Y6"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)2); if (r.tr.moves.size() == 2) CHECK(r.tr.moves[0] == r.tr.moves[1]);
}
KC_TEST(p4gcm_g1_without_axes_still_calls_move) {   // contract 6.2 m25: "G1 XABC" is the token XABC, not an axis (parse_line); the move to the current position is still made
  GmRig r(true, {1., 2., 3., 4.}); gm_run(r, "G1 XABC"); gm_run(r, "G1"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)2);
  for (const auto& m : r.tr.moves) CHECK(m.first == (std::vector<double>{1., 2., 3., 4.}));
}
KC_TEST(p4gcm_g1_unparsable_value_text_and_partial_update) {   // :140-142, F2 3.2: X is applied before Y fails
  GmRig r; KC_CHECK_EQ(gm_err(r, "G1 X5 Y1.2.3"), std::string("Unable to parse move 'G1 X5 Y1.2.3'")); KC_CHECK_BITS_EQ(r.gm->last_position()[0], 5.0); CHECK(r.tr.moves.empty());
  KC_CHECK_EQ(gm_err(r, "G1 X"), std::string("Unable to parse move 'G1 X'"));
}
KC_TEST(p4gcm_g1_overflow_value_is_inf) {   // CPython's float() turns a digit text that overflows into inf without an error (F2 3.2: UNVERIFIED for py_float; if it rejects the text, stop and report, ph_gcode_rt is not edited). The text has no letter: "X1e999" would be split at the E (X='1', E='999') by the parse_line tokenizer, so 400 digits are used
  GmRig r; gm_run(r, "G1 X" + std::string(400, '1')); CHECK(std::isinf(r.gm->last_position()[0])); KC_CHECK_EQ(r.tr.moves.size(), (size_t)1);
}
KC_TEST(p4gcm_chain_outermost_transform_gets_move_and_position) {   // F4 2: bed_mesh (constructor, no force), skew (connect, force) keeps its next transform
  std::vector<std::string> log; GmRig r(false); GmTransform bed, skew; bed.name = "bed"; skew.name = "skew"; bed.log = skew.log = &log;
  CHECK(r.gm->set_move_transform(&bed) == nullptr);              // the toolhead is not built yet
  CHECK(r.gm->set_move_transform(&skew, true) == &bed);
  r.reg_ready(); r.gm->handle_ready(); gm_run(r, "G1 X1");     // no toolhead lookup: a transform is set
  KC_CHECK_EQ(log, (std::vector<std::string>{"skew.get_position", "skew.move"}));
}
KC_TEST(p4gcm_chain_force_replace_returns_previous_and_switches_source) {   // :78-88
  GmRig r(false); GmTransform t1, t2; t1.name = "t1"; t2.name = "t2"; CHECK(r.gm->set_move_transform(&t1) == nullptr); r.reg_ready(); r.gm->handle_ready();
  CHECK(r.gm->set_move_transform(&t2, true) == &t1); t2.pos = {3., 3., 3., 3.}; r.gm->reset_last_position(); CHECK(r.gm->last_position() == t2.pos);
  gm_run(r, "G1 X1"); KC_CHECK_EQ(t2.moves.size(), (size_t)1); CHECK(t1.moves.empty());
}
KC_TEST(p4gcm_chain_toolhead_put_back) {   // exclude_object._unregister_transform: set_move_transform(next_transform, force=True) with the toolhead as next_transform (exclude_object.py:62-73)
  GmRig r(false); auto th = gm_add_toolhead(r); GmTransform t1; t1.name = "t1"; MoveTransform* prev = r.gm->set_move_transform(&t1);
  CHECK(prev == static_cast<MoveTransform*>(th.get())); r.gm->set_move_transform(prev, true); CHECK(r.gm->move_transform() == prev);   // the toolhead IS the transform now, not None
  th->pos = {5., 6., 7., 8.}; r.reg_ready(); r.gm->handle_ready(); CHECK(r.gm->last_position() == th->pos); gm_run(r, "G1 X1");
  KC_CHECK_EQ(th->moves.size(), (size_t)1); CHECK(t1.moves.empty());
  KC_CHECK_EQ(gm_what_of([&] { r.gm->set_move_transform(&t1); }), std::string("G-Code move transform already specified"));
}
KC_TEST(p4gcm_chain_failed_move_then_command_error_resets) {   // F2 0.1 (b), REF/m20 S#4: the S record of a failing G1 X500 still shows X 500; the gcode:command_error handler resets afterwards
  GmRig r; r.tr.throw_text = "Move out of range: 500.000 0.000 0.000 [0.000]"; r.tr.pos = {20., 0., 0., 0.}; r.gm->reset_last_position();
  KC_CHECK_EQ(gm_err(r, "G1 X500"), std::string("Move out of range: 500.000 0.000 0.000 [0.000]")); KC_CHECK_BITS_EQ(r.gm->last_position()[0], 500.0);
  r.f.printer->send_event("gcode:command_error"); KC_CHECK_BITS_EQ(r.gm->last_position()[0], 20.0);
}
```
- [ ] **Step 2: Run.** `UT 5 p4gcm_` ends `6 passed, 10 failed, 0 skipped`; every new test fails with `GCodeMove.cmd_G1: plan 3`.
- [ ] **Step 3: Implement** `cmd_G1` for the axes as described under Produces (`#include <ph/gcode_rt/py_num.h>`); `gcode_move.py:116-143` is the model, the `E` and `F` branches follow in GM.4.
- [ ] **Step 4: Run.** `UT 6 p4gcm_` ends `16 passed, 0 failed, 0 skipped`; `UP 3 motion_gcode_move_` ends `4 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 GM.3 gcode_move G1 axes and the transform chain".

### Task GM.4: `G1` `E` and `F`

**Files:**
- Create: `host/test/kc/p4/test_gcm_extrude.cpp`
- Modify: `host/src/kc/motion/gcode_move.cpp`

**Interfaces:**
- Consumes: GM.3 (`cmd_G1`).
- Produces: the two remaining branches of `cmd_G1` (`gcode_move.py:126-139`), inside the same conversion rule as GM.3: `E`: `v = py_float(E) * extrude_factor_`, relative when `!absolute_coord_ || !absolute_extrude_` (`last[3] += v`) else `last[3] = v + base[3]`; `F`: `gcode_speed` conversion, `gcode_speed <= 0.` throws `ph::gc::CommandError("Invalid speed in '" + commandline + "'")` (a command error, never the parse text), else `speed_ = gcode_speed * speed_factor_`. 3 tests.

- [ ] **Step 1: Write the failing tests** in `test_gcm_extrude.cpp`:
```cpp
KC_TEST(p4gcm_g1_f_sets_speed_times_factor) {   // :134-139; F2 3.2: F becomes F * speed_factor, reported as speed / speed_factor
  GmRig r; gm_run(r, "G1 X30 F6000"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)1); if (r.tr.moves.empty()) return;
  KC_CHECK_BITS_EQ(r.tr.moves[0].second, 6000. * (1. / 60.)); CHECK(gm_near(gm_real(r, "speed"), 6000.0));
  gm_run(r, "G1 X40"); KC_CHECK_BITS_EQ(r.tr.moves.back().second, 6000. * (1. / 60.));   // no F: the stored speed stays
}
KC_TEST(p4gcm_g1_e_absolute_and_relative_rules) {   // :126-133
  GmRig r; gm_run(r, "G1 E5"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 5.0);                         // G90 and M82: absolute
  gm_run(r, "M83"); gm_run(r, "G1 E1"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 6.0);               // relative extrusion
  gm_run(r, "M82"); gm_run(r, "G1 E2"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 2.0);               // absolute again: v + base
  gm_run(r, "G91"); gm_run(r, "G1 E1"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 3.0);               // relative coordinates make E relative too
  gm_run(r, "G90"); gm_run(r, "G1 E4"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 4.0);
}
KC_TEST(p4gcm_g1_invalid_speed_keeps_partial_update) {   // :136-138; contract 6.2 m25
  GmRig r; KC_CHECK_EQ(gm_err(r, "G1 X10 F-5"), std::string("Invalid speed in 'G1 X10 F-5'")); KC_CHECK_BITS_EQ(r.gm->last_position()[0], 10.0); CHECK(r.tr.moves.empty());
  KC_CHECK_EQ(gm_err(r, "G1 F0"), std::string("Invalid speed in 'G1 F0'")); KC_CHECK_BITS_EQ(gm_real(r, "speed"), 1500.0);   // the stored speed did not change
}
```
- [ ] **Step 2: Run.** `UT 7 p4gcm_` ends `16 passed, 3 failed, 0 skipped` (check lines: the speed stays 25, E stays 0, no error text).
- [ ] **Step 3: Implement** the two branches in `cmd_G1`.
- [ ] **Step 4: Run.** `UT 8 p4gcm_` ends `19 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 GM.4 gcode_move G1 extrusion and speed".

### Task GM.5: `G92` and `M114`

**Files:**
- Create: `host/test/kc/p4/test_gcm_coords.cpp`
- Modify: `host/src/kc/motion/gcode_move.cpp`

**Interfaces:**
- Consumes: contract 4.7 (`get_float_opt` of `ph/kc/gcode_args.h`, inline, frozen at HO-0); GM.1 helpers.
- Produces: `cmd_G92` (`gcode_move.py:163-172`): `get_float_opt` per axis of `"XYZE"`; a present E is multiplied by `extrude_factor_` first; `base_position_[i] = last_position_[i] - offset`; all four absent: `base_position_ = last_position_`. `cmd_M114` (`:173-176`): `gcmd.respond_raw` of `"X:%.3f Y:%.3f Z:%.3f E:%.3f"` over `get_gcode_position()`, formatted by an anonymous-namespace helper `fixed(double v, int precision)` (two-pass `snprintf`, as `host/src/kc/stubs/screws_tilt_adjust.cpp:29`; no leading `// `). 4 tests.

- [ ] **Step 1: Write the failing tests** in `test_gcm_coords.cpp`:
```cpp
KC_TEST(p4gcm_g92_axes_set_base_position) {   // :163-170; F2 3.2, REF/m16 S#3: G1 X20, then G92 X0 Y0: position [20,0,0,0], gcode_position [0,0,0,0]
  GmRig r; gm_run(r, "G1 X20 F3000"); gm_run(r, "G92 X0 Y0"); CHECK(gm_coord(r, "position") == (std::vector<double>{20., 0., 0., 0.})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{0., 0., 0., 0.}));
  gm_run(r, "G1 X10"); CHECK(r.tr.moves.back().first == (std::vector<double>{30., 0., 0., 0.}));        // v + base_position
  gm_run(r, "G1 Z8"); gm_run(r, "G92 Z5"); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{10., 0., 5., 0.}));   // only the listed axis moves its base
}
KC_TEST(p4gcm_g92_bare_takes_last_position_as_base) {   // :171-172 (contract 6.2 m29)
  GmRig r; gm_run(r, "G1 X5 Y6"); gm_run(r, "G92"); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{0., 0., 0., 0.})); gm_run(r, "G1 X1"); KC_CHECK_BITS_EQ(r.tr.moves.back().first[0], 6.0);
}
KC_TEST(p4gcm_g92_parse_error_text) {   // K/gcode.py:62-66 through the library getter (the text pinned by p4run_args_float_opt_library_texts)
  GmRig r; KC_CHECK_EQ(gm_err(r, "G92 X1.2.3"), std::string("Error on 'G92 X1.2.3': unable to parse 1.2.3"));
}
KC_TEST(p4gcm_m114_text_format) {   // :173-176: "%.3f", a negative zero keeps its sign, respond_raw has no "// " prefix
  GmRig r(true, {-0.0, 0.0, 12.3456, -7.0}); std::vector<std::string> out = gm_run(r, "M114"); KC_CHECK_EQ(out, (std::vector<std::string>{"X:-0.000 Y:0.000 Z:12.346 E:-7.000"}));
}
```
- [ ] **Step 2: Run.** `UT 9 p4gcm_` ends `19 passed, 4 failed, 0 skipped`; the four fail with `GCodeMove.cmd_G92: plan 3` (three) and `GCodeMove.cmd_M114: plan 3`.
- [ ] **Step 3: Implement** `cmd_G92`, `cmd_M114` and `fixed` (`#include <ph/kc/gcode_args.h>`).
- [ ] **Step 4: Run.** `UT 10 p4gcm_` ends `23 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 GM.5 gcode_move G92 and M114".

### Task GM.6: `M220` and `M221`

**Files:**
- Modify: `host/src/kc/motion/gcode_move.cpp`, `host/test/kc/p4/test_gcm_coords.cpp`

**Interfaces:**
- Consumes: GM.5 (`test_gcm_coords.cpp`, `G92`); contract 4.7; the library getter `GCodeCommand::get_float_or(name, dflt, minval, maxval, above)`.
- Produces: `cmd_M220` (`gcode_move.py:177-181`): `value = get_float_or("S", 100., {}, {}, 0.) / (60. * 100.)`, then `speed_ = get_gcode_speed() * value` (division by the OLD factor first), `speed_factor_ = value`. `cmd_M221` (`:182-188`): `new = get_float_or("S", 100., {}, {}, 0.) / 100.`; `last_e = last_position_[3]`; `e_value = (last_e - base_position_[3]) / extrude_factor_`; `base_position_[3] = last_e - e_value * new`; `extrude_factor_ = new`. 4 tests (new ones in `test_gcm_coords.cpp`).

- [ ] **Step 1: Write the failing tests** (append to `test_gcm_coords.cpp`):
```cpp
KC_TEST(p4gcm_m220_rescales_speed_and_sets_factor) {   // REF/m15 S#2, S#4, S#6 (F2 3.2, 16): the reported speed is the F value, the factor is the percentage / 100
  GmRig r; gm_run(r, "M220 S50"); KC_CHECK_BITS_EQ(gm_real(r, "speed_factor"), 0.5); CHECK(gm_near(gm_real(r, "speed"), 1500.0));
  gm_run(r, "G1 X30 F6000"); CHECK(gm_near(gm_real(r, "speed"), 6000.0)); gm_run(r, "M220 S150"); KC_CHECK_BITS_EQ(gm_real(r, "speed_factor"), 1.5); CHECK(gm_near(gm_real(r, "speed"), 6000.0));
  gm_run(r, "M220 S100"); KC_CHECK_BITS_EQ(gm_real(r, "speed_factor"), 1.0);
}
KC_TEST(p4gcm_m220_m221_above_zero_errors) {   // :179, :184; F2 3.2 (contract 6.2 m27)
  GmRig r; KC_CHECK_EQ(gm_err(r, "M220 S0"), std::string("Error on 'M220 S0': S must be above 0.0")); KC_CHECK_EQ(gm_err(r, "M221 S-1"), std::string("Error on 'M221 S-1': S must be above 0.0"));
  KC_CHECK_BITS_EQ(gm_real(r, "speed_factor"), 1.0); KC_CHECK_BITS_EQ(gm_real(r, "extrude_factor"), 1.0);
}
KC_TEST(p4gcm_m221_rebases_e_and_scales_extrusion) {   // REF/m15 S#7, S#9, S#10: extrude_factor 0.5, then position E 0.5 with gcode_position E 1.0, then 2.0
  GmRig r; gm_run(r, "M221 S50"); KC_CHECK_BITS_EQ(gm_real(r, "extrude_factor"), 0.5); gm_run(r, "M83"); gm_run(r, "G1 X80 Y10 E1 F6000");
  CHECK(gm_coord(r, "position") == (std::vector<double>{80., 10., 0., 0.5})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{80., 10., 0., 1.0}));
  gm_run(r, "M221 S200"); KC_CHECK_BITS_EQ(gm_real(r, "extrude_factor"), 2.0); CHECK(gm_coord(r, "gcode_position")[3] == 1.0);        // the base moved: base[3] = 0.5 - 1.0 * 2.0
  gm_run(r, "G1 X100 Y20 E1"); CHECK(gm_coord(r, "position")[3] == 2.5); CHECK(gm_coord(r, "gcode_position")[3] == 2.0);
}
KC_TEST(p4gcm_g92_e_is_scaled_by_extrude_factor) {   // :168-169 (contract 6.2 m40)
  GmRig r; gm_run(r, "M221 S50"); gm_run(r, "G92 E5"); CHECK(gm_coord(r, "position")[3] == 0.0); CHECK(gm_coord(r, "gcode_position")[3] == 5.0);   // base[3] = 0 - 5 * 0.5
  gm_run(r, "G1 E7"); CHECK(gm_coord(r, "position")[3] == 1.0); CHECK(gm_coord(r, "gcode_position")[3] == 7.0);                                   // 7 * 0.5 + base
}
```
- [ ] **Step 2: Run.** `UT 11 p4gcm_` ends `23 passed, 4 failed, 0 skipped` (`GCodeMove.cmd_M220: plan 3`, `GCodeMove.cmd_M221: plan 3`).
- [ ] **Step 3: Implement** `cmd_M220` and `cmd_M221` as under Produces (plain IEEE division: the factors are above 0 by the getter, so no `py_div` is needed).
- [ ] **Step 4: Run.** `UT 12 p4gcm_` ends `27 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 GM.6 gcode_move M220 and M221".

### Task GM.7: `SET_GCODE_OFFSET`

**Files:**
- Create: `host/test/kc/p4/test_gcm_offset.cpp`
- Modify: `host/src/kc/motion/gcode_move.cpp`

**Interfaces:**
- Consumes: GM.6; contract 4.7 (`get_float_opt`); the library getters `get_int_or("MOVE", 0)` and `get_float_or("MOVE_SPEED", speed_, {}, {}, 0.)`.
- Produces: `cmd_SET_GCODE_OFFSET` (`gcode_move.py:190-208`): per axis of `"XYZE"`: `offset = get_float_opt(axis)`; when absent `offset = get_float_opt(axis + "_ADJUST")`, absent again skips the axis, else `offset += homing_position_[i]`; then `delta = offset - homing_position_[i]`, `move_delta[i] = delta`, `base_position_[i] += delta`, `homing_position_[i] = offset` (an error in a later axis leaves the earlier ones applied). `MOVE` non-zero: `speed = get_float_or("MOVE_SPEED", speed_, {}, {}, 0.)` (read after the offsets), `last_position_[i] += move_delta[i]` for all four, `position_source_->move(last_position_, speed)`. 3 tests.

- [ ] **Step 1: Write the failing tests** in `test_gcm_offset.cpp` (every value is dyadic, so the checks are exact):
```cpp
KC_TEST(p4gcm_offset_absolute_and_adjust) {   // :192-202; F2 3.2 (contract 6.2 m30)
  GmRig r; gm_run(r, "SET_GCODE_OFFSET X=1.5 Y=-2"); CHECK(gm_coord(r, "homing_origin") == (std::vector<double>{1.5, -2., 0., 0.})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{-1.5, 2., 0., 0.})); CHECK(r.tr.moves.empty());
  gm_run(r, "SET_GCODE_OFFSET Z_ADJUST=0.25"); CHECK(gm_coord(r, "homing_origin")[2] == 0.25);
  gm_run(r, "SET_GCODE_OFFSET X_ADJUST=0.5"); CHECK(gm_coord(r, "homing_origin")[0] == 2.0);            // offset = 0.5 + homing_position[0] (1.5)
  gm_run(r, "G1 X10 Y10 Z10"); CHECK(r.tr.moves.back().first == (std::vector<double>{12., 8., 10.25, 0.}));   // v + base_position
}
KC_TEST(p4gcm_offset_move_forms) {   // :203-208
  GmRig r; gm_run(r, "SET_GCODE_OFFSET X=1.5 Y=-2 Z=0.25"); gm_run(r, "G1 X10 Y10 Z10 F3000");            // last {11.5, 8, 10.25, 0}
  gm_run(r, "SET_GCODE_OFFSET X=0 Y=0 MOVE=1 MOVE_SPEED=20"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)2);
  CHECK(r.tr.moves.back().first == (std::vector<double>{10., 10., 10.25, 0.})); KC_CHECK_BITS_EQ(r.tr.moves.back().second, 20.0);   // deltas -1.5 and 2 are added to last_position
  CHECK(gm_coord(r, "homing_origin") == (std::vector<double>{0., 0., 0.25, 0.})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{10., 10., 10., 0.}));
  gm_run(r, "SET_GCODE_OFFSET Z=0.25 MOVE=1"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)3); KC_CHECK_BITS_EQ(r.tr.moves.back().second, 3000. * (1. / 60.));   // no MOVE_SPEED: the current speed
  gm_run(r, "SET_GCODE_OFFSET Z=0.5 MOVE=0"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)3);                  // MOVE=0 moves nothing
}
KC_TEST(p4gcm_offset_errors_keep_partial_update) {   // K/gcode.py:62-85 texts; the axes before the failure stay applied
  GmRig r; KC_CHECK_EQ(gm_err(r, "SET_GCODE_OFFSET X=abc"), std::string("Error on 'SET_GCODE_OFFSET X=abc': unable to parse abc"));
  KC_CHECK_EQ(gm_err(r, "SET_GCODE_OFFSET X=3 MOVE=1 MOVE_SPEED=0"), std::string("Error on 'SET_GCODE_OFFSET X=3 MOVE=1 MOVE_SPEED=0': MOVE_SPEED must be above 0.0"));
  CHECK(gm_coord(r, "homing_origin")[0] == 3.0); CHECK(r.tr.moves.empty());
}
```
- [ ] **Step 2: Run.** `UT 13 p4gcm_` ends `27 passed, 3 failed, 0 skipped` (`GCodeMove.cmd_SET_GCODE_OFFSET: plan 3`).
- [ ] **Step 3: Implement** `cmd_SET_GCODE_OFFSET` as under Produces.
- [ ] **Step 4: Run.** `UT 14 p4gcm_` ends `30 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 GM.7 gcode_move SET_GCODE_OFFSET".

### Task GM.8: `SAVE_GCODE_STATE` and `RESTORE_GCODE_STATE`

**Files:**
- Create: `host/test/kc/p4/test_gcm_state.cpp`
- Modify: `host/src/kc/motion/gcode_move.cpp`

**Interfaces:**
- Consumes: GM.7; `SavedState` and `saved_states_` of `gcode_move_impl.h` (already hold the eight members of `gcode_move.py:212-220`, so the struct is unchanged); the library getters `get_opt`, `get_int_or`, `get_float_or`.
- Produces: `cmd_SAVE_GCODE_STATE` (`gcode_move.py:210-220`): `name = get_opt("NAME").value_or("default")` (the value keeps its case), the eight members copied into `saved_states_[name]` (an existing name is replaced). `cmd_RESTORE_GCODE_STATE` (`:222-242`): an unknown name throws `ph::gc::CommandError("Unknown g-code state: " + name)`; the flags, `base_position_`, `homing_position_`, `speed_`, `speed_factor_`, `extrude_factor_` are restored from copies; `e_diff = last_position_[3] - saved.last_position[3]`, `base_position_[3] += e_diff`; with `get_int_or("MOVE", 0)` non-zero: `speed = get_float_or("MOVE_SPEED", speed_, {}, {}, 0.)` (the restored speed), `last_position_[0..2] = saved.last_position[0..2]`, `position_source_->move(last_position_, speed)`. 3 tests.

- [ ] **Step 1: Write the failing tests** in `test_gcm_state.cpp`:
```cpp
KC_TEST(p4gcm_state_restore_keeps_last_position_and_rebases_e) {   // :222-237; F2 3.2 (REF/m17 S#9: last_position is NOT restored without MOVE)
  GmRig r(true, {1., 2., 3., 4.}); gm_run(r, "SAVE_GCODE_STATE NAME=s1"); gm_run(r, "G91"); gm_run(r, "M83"); gm_run(r, "M220 S50"); gm_run(r, "G1 X10 E1");   // last {11, 2, 3, 5}
  gm_run(r, "RESTORE_GCODE_STATE NAME=s1"); CHECK(gm_flag(r, "absolute_coordinates") && gm_flag(r, "absolute_extrude")); KC_CHECK_BITS_EQ(gm_real(r, "speed_factor"), 1.0); KC_CHECK_BITS_EQ(gm_real(r, "speed"), 1500.0);
  CHECK(gm_coord(r, "position") == (std::vector<double>{11., 2., 3., 5.})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{11., 2., 3., 4.}));   // e_diff 1 moved base[3]
  KC_CHECK_EQ(r.tr.moves.size(), (size_t)1);                                                              // only the G1 moved
}
KC_TEST(p4gcm_state_restore_move) {   // :239-242 (contract 6.2 m31)
  GmRig r(true, {1., 2., 3., 4.}); gm_run(r, "SAVE_GCODE_STATE NAME=s1"); gm_run(r, "G91"); gm_run(r, "M83"); gm_run(r, "G1 X10 E1");
  gm_run(r, "RESTORE_GCODE_STATE NAME=s1 MOVE=1 MOVE_SPEED=30"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)2); if (r.tr.moves.size() != 2) return;
  CHECK(r.tr.moves[1].first == (std::vector<double>{1., 2., 3., 5.})); KC_CHECK_BITS_EQ(r.tr.moves[1].second, 30.0);   // XYZ restored, E kept
  gm_run(r, "RESTORE_GCODE_STATE NAME=s1 MOVE=1"); KC_CHECK_BITS_EQ(r.tr.moves.back().second, 25.0);               // no MOVE_SPEED: the restored speed
}
KC_TEST(p4gcm_state_names_default_case_and_unknown) {   // :211, :223-226 (contract 6.2 m27: "Unknown g-code state: nosuch")
  GmRig r; gm_run(r, "SAVE_GCODE_STATE"); gm_run(r, "G91"); gm_run(r, "RESTORE_GCODE_STATE"); CHECK(gm_flag(r, "absolute_coordinates"));      // both use the name default
  gm_run(r, "SAVE_GCODE_STATE NAME=Foo"); KC_CHECK_EQ(gm_err(r, "RESTORE_GCODE_STATE NAME=foo"), std::string("Unknown g-code state: foo"));
  KC_CHECK_EQ(gm_err(r, "RESTORE_GCODE_STATE NAME=nosuch"), std::string("Unknown g-code state: nosuch")); gm_run(r, "RESTORE_GCODE_STATE NAME=Foo");
  gm_run(r, "G91"); gm_run(r, "SAVE_GCODE_STATE NAME=Foo"); gm_run(r, "G90"); gm_run(r, "RESTORE_GCODE_STATE NAME=Foo"); CHECK(!gm_flag(r, "absolute_coordinates"));   // a second save replaces the first
}
```
- [ ] **Step 2: Run.** `UT 15 p4gcm_` ends `30 passed, 3 failed, 0 skipped` (`GCodeMove.cmd_SAVE_GCODE_STATE: plan 3`).
- [ ] **Step 3: Implement** the two commands as under Produces.
- [ ] **Step 4: Run.** `UT 16 p4gcm_` ends `33 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 GM.8 gcode_move SAVE_GCODE_STATE and RESTORE_GCODE_STATE".

### Task GM.9: `GET_POSITION`

**Files:**
- Create: `host/test/kc/p4/test_gcm_position.cpp`
- Modify: `host/src/kc/motion/gcode_move_impl.h`, `host/src/kc/motion/gcode_move.cpp`

**Interfaces:**
- Consumes: GM.8; contract 4.17 (`CartKinematics::calc_position(const std::map<std::string, double>&)`: mvk, a stub until HO-M; `ToolHeadImpl::get_kinematics`, `get_position`; `McuStepperImpl::get_name`, `get_mcu_position`, `get_commanded_position`); `Printer::lookup_as<ToolHeadImpl>` (as `extruder.cpp:101`); `GCodeCommand::respond_info`.
- Produces: in `gcode_move_impl.h` (namespace `ph::kc`, public): `struct PositionReport { std::vector<std::string> names; std::vector<int64_t> mcu_pos; std::vector<double> commanded, kin_xyz, toolhead_pos, gcode_pos, base_pos, homing_pos; };` and `std::string format_get_position(const PositionReport&);` (the `%` format of `gcode_move.py:265-273`: `mcu: ` names with `%d`, `stepper: ` with `%.6f`, `kinematic: ` letters `XYZ`, `toolhead: ` `XYZE`, `gcode: ` `XYZE`, `gcode base: ` `XYZE`, `gcode homing: ` `XYZ` of the first three; seven lines joined by `\n`, no trailing newline). `cmd_GET_POSITION` (`:245-273`): `lookup_object("toolhead", nullptr)` null throws `ph::gc::CommandError("Printer not ready")`; else `kin = get_kinematics()`, `steppers = kin.get_steppers()`; TWO passes over the steppers in this order (the tape of `m32` records one `itersolve_get_commanded_pos` per call): first `names` and `mcu_pos` (`get_mcu_position()`), then `commanded` (`get_commanded_position()`); `kin_xyz = kin.calc_position({name: commanded})`; the other vectors from `get_position()`, `last_position_`, `base_position_`, `homing_position_`; `gcmd.respond_info(format_get_position(report))`. 2 tests.

- [ ] **Step 1: Write the failing tests** in `test_gcm_position.cpp`:
```cpp
KC_TEST(p4gcm_position_text_format) {   // gcode_move.py:251-273; exact binary values, so the digits are those of Python's "%.6f" and "%d"
  PositionReport p; p.names = {"stepper_x", "stepper_y", "stepper_z"}; p.mcu_pos = {100, -200, 3}; p.commanded = {1.5, -2.25, 0.0}; p.kin_xyz = {1.5, -2.25, 0.0};
  p.toolhead_pos = {1.5, -2.25, 0.0, 0.125}; p.gcode_pos = {1.5, -2.25, 0.0, 0.125}; p.base_pos = {0., 0., 0., 0.}; p.homing_pos = {0., 0., 0.5, 0.};
  KC_CHECK_EQ(format_get_position(p), std::string("mcu: stepper_x:100 stepper_y:-200 stepper_z:3\nstepper: stepper_x:1.500000 stepper_y:-2.250000 stepper_z:0.000000\nkinematic: X:1.500000 Y:-2.250000 Z:0.000000\n"
      "toolhead: X:1.500000 Y:-2.250000 Z:0.000000 E:0.125000\ngcode: X:1.500000 Y:-2.250000 Z:0.000000 E:0.125000\ngcode base: X:0.000000 Y:0.000000 Z:0.000000 E:0.000000\ngcode homing: X:0.000000 Y:0.000000 Z:0.500000"));
}
KC_TEST(p4gcm_position_without_toolhead_is_not_ready) {   // :246-248; the command is registered when_not_ready, the rig has no toolhead object
  GmRig r; KC_CHECK_EQ(gm_err(r, "GET_POSITION"), std::string("Printer not ready"));
}
```
- [ ] **Step 2: Run.** `UT 17 p4gcm_` fails to compile (`format_get_position` and `PositionReport` are undeclared in `gcode_move_impl.h`).
- [ ] **Step 3: Implement.** Declare both in `gcode_move_impl.h`; define `format_get_position` and `cmd_GET_POSITION` in `gcode_move.cpp` (`fixed` of GM.5 for the reals, `std::to_string` for the ints, `#include "toolhead_impl.h"`).
- [ ] **Step 4: Run.** `UT 18 p4gcm_` ends `35 passed, 0 failed, 0 skipped`. The path with a toolhead (the rows of `m32`: texts and the two passes) is observed only after HO-M, by the T compare of G5 (the chelper call order) and the informational K line (the text): no `p4gcm_` test may depend on `calc_position` (mvk) because this track merges at HO-A; GM.11 records it.
- [ ] **Step 5: Commit**, subject "kc: plan 3 GM.9 gcode_move GET_POSITION".

### Task GM.10: The three remaining event handlers (`klippy:shutdown`, `extruder:activate_extruder`, `homing:home_rails_end`)

**Files:**
- Modify: `host/test/kc/p4/test_gcm_events.cpp` (GM.2), `host/src/kc/motion/gcode_move_impl.h`, `host/src/kc/motion/gcode_move.cpp`

**Interfaces:**
- Consumes: GM.9; contract 4.10 (`EventArgs::object` and `object2`; `homing:home_rails_end`: `object` is `Homing*`, `object2` is `const std::vector<std::shared_ptr<PrinterRail>>*`), 4.17 (`Homing::get_axes() const` of `homing_impl.h`, hom's stub until HO-C).
- Produces: `handle_shutdown` (`gcode_move.py:59-69`: returns when not ready, else clears `is_printer_ready_`; the `logging.info` writes no channel), `handle_activate_extruder` (`:70-73`: `reset_last_position()`, `extrude_factor_ = 1.`, `base_position_[3] = last_position_[3]`), `handle_home_rails_end(const EventArgs&)` (`:74-77`: a null `args.object` throws `KcError("homing:home_rails_end without a Homing object")` before any dereference; else `apply_home_rails_end(static_cast<Homing*>(args.object)->get_axes())`), and the public `void apply_home_rails_end(const std::vector<int>& axes)` (`reset_last_position()`, then `base_position_[axis] = homing_position_[axis]` for each axis). The glue of `handle_home_rails_end` cannot be unit tested before hom (no `Homing` can be built from a test): its observation is the G6 `h` scenarios; only its null guard is unit tested (folded into the third test, X-04). The three `reset_last_position` registrations already call the real method since GM.2. 3 tests.

- [ ] **Step 1: Write the failing tests** (append to `test_gcm_events.cpp`):
```cpp
KC_TEST(p4gcm_event_shutdown_clears_ready) {   // :59-69
  GmRig r; r.f.printer->send_event("klippy:shutdown"); r.tr.pos = {7., 7., 7., 7.}; r.f.printer->send_event("toolhead:set_position");
  CHECK(r.gm->last_position() == (std::vector<double>{0., 0., 0., 0.}));                               // not ready: reset_last_position does nothing
}
KC_TEST(p4gcm_event_activate_extruder_resets_factor_and_base_e) {   // :70-73
  GmRig r; gm_run(r, "M221 S50"); gm_run(r, "G1 E4"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 2.0); r.tr.pos = {0., 0., 0., 3.}; r.f.printer->send_event("extruder:activate_extruder");
  KC_CHECK_BITS_EQ(gm_real(r, "extrude_factor"), 1.0); CHECK(gm_coord(r, "position") == (std::vector<double>{0., 0., 0., 3.})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{0., 0., 0., 0.}));
}
KC_TEST(p4gcm_event_home_rails_end_base_from_homing_position) {   // :74-77 through apply_home_rails_end
  GmRig r; gm_run(r, "SET_GCODE_OFFSET X=1.5 Z=0.25"); gm_run(r, "G1 X10 Y10"); gm_run(r, "G92 Y3"); r.tr.pos = {0., 0., 0., 0.};     // homing moved the toolhead to the origin
  r.gm->apply_home_rails_end({0, 2}); CHECK(r.gm->last_position() == (std::vector<double>{0., 0., 0., 0.}));
  CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{-1.5, -7., -0.25, 0.}));                   // X and Z bases are the homing offsets, Y keeps its G92 base (10 - 3)
  KC_CHECK_EQ(gm_what_of([&] { r.f.printer->send_event("homing:home_rails_end"); }), std::string("homing:home_rails_end without a Homing object"));   // contract 4.10: object is the Homing*; a null one is refused, never dereferenced
}
```
- [ ] **Step 2: Run.** `UT 19 p4gcm_` does not compile (`apply_home_rails_end` is not a member of `GCodeMoveImpl`); after declaring it (public, empty body) in `gcode_move_impl.h` and `gcode_move.cpp` it ends `35 passed, 3 failed, 0 skipped` (the shutdown test fails on its first CHECK, not with a shell text: the handler's exception is swallowed, because `Printer::register_event_handler` wraps every `klippy:shutdown` handler in a try that drops a `std::exception`, `printer.cpp:118-121`; `GCodeMove._handle_activate_extruder: plan 3`; and a check failure of the empty `apply_home_rails_end`).
- [ ] **Step 3: Implement** the three handlers and `apply_home_rails_end` (declare the last in the public part of `gcode_move_impl.h`; `#include "homing_impl.h"` in the `.cpp`).
- [ ] **Step 4: Run.** `UT 20 p4gcm_` ends `38 passed, 0 failed, 0 skipped`; `command grep -c "NotPortedError\|motion_shell" host/src/kc/motion/gcode_move.cpp` prints `0` (all 10 sites retired).
- [ ] **Step 5: Commit**, subject "kc: plan 3 GM.10 gcode_move event handlers".

### Task GM.11: Merge-readiness check and the as-built note (A-SET COMPLETE: the controller can merge `s4-gcm` after this task)

**Files:**
- Create: `docs/dev/kc-as-built-p4-gcm.md`

**Interfaces:**
- Consumes: contract 2.1 (last paragraph), 8.4, 10.2; T0.1's baseline counts in `docs/dev/kc-as-built-p4-base.md`.
- Produces: the note; the verdict lines below.

- [ ] **Step 1: The units.** `JW JT --name s2-p4-gcm-final --target kc_t0_tests --target kc_p2_tests --target kc_p3_tests --target kc_p4_tests --run 'for e in kc_t0_tests kc_p2_tests kc_p3_tests kc_p4_tests; do echo "== $e"; ./$e | tail -n 1; done; ./kc_p4_tests --list | grep -c ^p4t0_; ./kc_p4_tests p4gcm_ | tail -n 1; ./kc_p4_tests --list | grep -c ^p4gcm_'`: the three counts equal T0.1's (`6`, `67` and `337` passed, 0 failed, 0 skipped), and `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000 JT --name s2-p4-gcm-ut --target kc_p1_tests --run './kc_p1_tests | tail -n 1'` ends `132 passed, 0 failed, 0 skipped` (T0.1's 131 plus T0.3's PR9 test; `kc_p1_tests` needs `/shared` for its two W1 replay tests, so its whole-executable count runs on `jogelab-vm`, never on jogewindows); `kc_p4_tests` ends `<n0 + 38> passed, 0 failed, 0 skipped` with n0 the number printed by the `p4t0_` count line (T0.7's skeleton names; the branch holds no other track); the `p4gcm_` filter prints `38 passed, 0 failed, 0 skipped` and the list count is `38` (2 status, 4 flags and reset event, 10 move and chain, 3 extrude, 4 coords, 4 m220/m221, 3 offset, 3 state, 2 position, 3 events).
- [ ] **Step 2: Sanitizers.** `JW JT --name s2-p4-gcm-san --target kc_p4_tests --run 'cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo "asan-init kc_p4_tests $(nm kc_p4_tests | grep -c __asan_init)" && ./kc_p4_tests p4gcm_ 2>&1 | tail -n 3'`: `asan-init kc_p4_tests` above 0, last line `38 passed, 0 failed, 0 skipped`, no `AddressSanitizer` or `runtime error:` line.
- [ ] **Step 3: The config phase is unchanged** (this track rewired the constructor of `GCodeMoveImpl`): `KG G4 --only 4,5,6,11` prints no `[FAIL` and every stage ends in an `[ok]` line (the E rows of the 32 old ids are byte-identical, as T0.7's proof); the plan 2 group: `JW JT --name s2-p4-gcm-ut --target kc_p3_tests --run './kc_p3_tests motion_ | tail -n 1; ./kc_p3_tests --list | grep -c motion_'` prints `<k> passed, 0 failed, 0 skipped` and then k.
- [ ] **Step 4: Guard and branch gate.** `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (10 checks, 1 stubs)`; `command grep -rn "dynamic_cast\|dynamic_pointer_cast" host/src/kc host/include/ph/kc | wc -l` prints `14` (this track neither adds nor removes a cast: `gcode_move.cpp:75, 85` stay, contract rule 6); `command grep -c "NotPortedError\|motion_shell" host/src/kc/motion/gcode_move.cpp` prints `0`. `KG G5 --branch` on the clean committed tree: with the base's stub `g5.sh` every stage prints `partial (needs the gate track) [ok]` and the last line starts `GATE G5: PASS (partial:`; with the gate track's `g5.sh` in the history `inputs`, `build`, `pi`, `paths`, `old` end `[ok]`, stage 3 prints `g5 unit p4gcm: 38 passed, 0 failed, 0 skipped [ok]` and `g5 unit p4t0: <n0> passed, 0 failed, 0 skipped [ok]` (the other groups print `needs <token>`), `ckpt` prints `needs HO-A`, `run`, `compare`, `fuzz`, `sanitizers` print `needs HO-B`, and the last line is `GATE G5: PASS (partial: ...)`.
- [ ] **Step 5: Write `docs/dev/kc-as-built-p4-gcm.md`**: frozen interfaces (the public additions of `gcode_move_impl.h`: `get_status`, `apply_home_rails_end`, `PositionReport`, `format_get_position`; the private `cmd_*` and `handle_*` members; `position_source_` as the single binding of `move_with_transform` and `position_with_transform`; `gcm_testenv.h` with its helpers); measured numbers (the counts of steps 1-4, the RTTI count 14); retired shells (`gcode_move.cpp:50-56, 62, 64-66`, 10 sites, none renumbered; the two tests named in contract 3.8 hold no pinning line, so no plan 2 test was edited); deviations (`_handle_shutdown` writes no log line: Python's `logging.info` reaches no channel; the one contract departure is that `gcode_move_impl.h` gains public members and `gcm_testenv.h` is a new file not named in 3.5; the loop table of the constructor is a local array with pointers to the private members (GM.2); the fixture copy in `gcm_testenv.h` instead of an include of plan 2's `motion_testenv.h`, the duplication that contract Changes 29 mandates); UNVERIFIED carried forward (the glue of `handle_home_rails_end` is observed only by the G6 `h` scenarios; `GET_POSITION` with a toolhead needs HO-M and is observed by the tape rows of `m32` and the informational K line; `py_float` of a 400-digit text is inf by `p4gcm_g1_overflow_value_is_inf` (the text `1e999` cannot reach it: the tokenizer splits at the E); the bit equality of `speed` after `M220` is the G5 S compare of `m15`). Commit `kc: plan 3 GM.11 gcm as-built note`.
