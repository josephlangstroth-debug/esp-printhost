# Stage 2 Plan 3, mve track (PrinterExtruder, ExtruderStepper commands, DummyExtruder)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the `PrinterExtruder`, `ExtruderStepper` command and `DummyExtruder` runtime.

**Architecture:** Status and commands come first (fake heater, facade `Trapq`), then `check_move`, `calc_junction` and `move` once mvk's stepper methods and mva's `Move` arrive by exchange; the zero-guard first flush is pinned by a characterisation test.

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

## Track mve (PrinterExtruder runtime, ExtruderStepper commands, DummyExtruder)

Branch `s4-mve`, worktree `/home/joseph/klipper-esp32-full/wt-s4-mve` (contract 2.1), forked at HO-0. Delivers (contract 3.5, 7.1; `K/kinematics/extruder.py` 41-133, 188-250, 276-303): `PrinterExtruder::check_move`, `move`, `calc_junction`, `get_status` (with `ExtruderStepper::get_status`), the four commands `SET_PRESSURE_ADVANCE` (default and named form), `SET_EXTRUDER_ROTATION_DISTANCE`, `SYNC_EXTRUDER_MOTION`, `ACTIVATE_EXTRUDER`, and the four overrides of `DummyExtruder` (defined in `extruder.cpp`). It retires the 7 plan 2 shells `extruder.cpp:59, 61, 62, 64, 120, 126, 128` and the five `: plan 3` pins of `test_motion_extruder.cpp`; `M104`/`M109` stay plan 4 shells.
No A-set: the track merges once, with `mva` and `mvk`, before HO-M (contract 2.2), and hands over `check_move`, `calc_junction`, `move`, `get_name` (the toolhead calls them) and `get_status` (S record of the object `extruder`) at HO-M.
Hand-offs it waits for: none for ME.1-ME.4 (tests use a fake heater and the facade `Trapq`); ME.5-ME.6 need `mvk`'s MK.2 and MK.4 (`McuStepperImpl` rotation distance, direction and `set_position`) and ME.7-ME.9 need `mva`'s MA.6 (`Move` constructor, `limit_speed`, `move_error`), each delivered by an exchange merge of the controller (X2 from `s4-mvk` after MK.4, X1 from `s4-mva` after MA.6, contract 2.2): `mve` merges after `mvk` and `mva`. HO-A is needed by no test (`s4-mve` still receives it with the other tracks, contract 2.2).
Gate that closes it: the `p4mve_` group (32 tests), `paths`, `old` and the G4 config-phase regression on the branch (the other G5 stages print their partial notes, 8.4); its integration verdicts are the controller's at HO-B (ME.10).

Track conventions (every task). Cluster jobs only (the owner's rule: every compile, test and reference run goes to the jogelab cluster over all capable nodes, never to the 2-core laptop); the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash` self-tests that compile nothing and text filters (`sed`, `awk`, `sort`, `wc`; write `command grep`, plain `grep` only inside run strings); never python (not even `python3 --version`), cmake, ninja, a compiler or a test executable. Run from `/home/joseph/klipper-esp32-full/wt-s4-mve`. Shorthands, written out literally: `JT` = `host/tools/jogelab-test.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000` (musl: every build and unit run); `UT <n> <filter>` = `JW JT --name s2-p4-mve-ut --target kc_p4_tests --run './kc_p4_tests <filter>'`; `UM <n>` = `JW JT --name s2-p4-mve-ut --target kc_p3_tests --run './kc_p3_tests motion_ | tail -n 1; ./kc_p3_tests --list | grep -c motion_'` (the plan 2 regression: the first line is `<k> passed, 0 failed, 0 skipped` and the second line is k); `KG <args>` = `GATE_PREFIX=s2-p4-mve- bash host/tools/kc_gate.sh --track p4 <args>`. Job names are `s2-p4-mve-<what>` (a measurement: `s2-p4-mve-meas-<what>`). A C++ run passes when its last line is `<k> passed, 0 failed, 0 skipped` with k the number of tests the step names (the registry filter is a SUBSTRING match, so every name holds `p4mve_` once, at position 0; exit 77 is a failure); a red run ends with a failed count above 0 and, for a retired shell, the shell's `NotPortedError` text ending `: plan 3`. A Python run is never needed here (a Python unittest run would pass only with last line exactly `OK` and no skipped test). Run strings hold no single quote (inner quotes are double). Test files: `#include "../kctest.h"`, `#include "mve_testenv.h"`, `using namespace ph::kc;`, every helper in an anonymous namespace (contract 3.7); `KC_CHECK_EQ` binds its first argument with `auto&&`, so bind a returned vector to a local first. Rule 6 words never appear in a new file, comments included (write "real" for a Python float; no `dynamic_cast`: the ratchet counts it). New C++ files start with `// SPDX-License-Identifier: GPL-3.0-only`; no personal name, LAN address or Wi-Fi name in any file (rule 7). Numerics: `1. / x` is `pynum::py_div`, `**2` is `pynum::py_pow2` (`numerics_sites.txt` row `kinematics/extruder.py:234`); products are written in Python's order (the core builds with `-ffp-contract=off`); `%.3f` and `%.6f` are `std::snprintf` into a 256-byte buffer. A Klipper `printer.command_error` or `move.move_error` is thrown as `ph::kc::CommandError`, a `gcmd.error` or a getter violation as `ph::gc::CommandError` (D9: the dispatch loop treats both alike); every handler returns `ph::gc::Step::done()` (D21). Every commit step is preceded by `bash host/tools/kc_check_paths.sh` (text only; its last line must start `kc_check_paths: ok`). Commits: `git commit -m "kc: plan 3 ME.<n> <title>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed.

### Task ME.1: Test environment and the status of `PrinterExtruder` and `ExtruderStepper`

**Files:**
- Create: `host/test/kc/p4/mve_testenv.h`, `host/test/kc/p4/test_mve_status.cpp`
- Modify: `host/src/kc/motion/extruder_impl.h`, `host/src/kc/motion/extruder.cpp`

**Interfaces:**
- Consumes: contract 4.1 (`StatusVal`), 4.2 (`Module::get_status`; `PrinterExtruder` already answers `has_get_status()` true), 4.11 (`Heater::get_status(double)` and `Heater::can_extrude() const`, non-pure with throwing defaults since T0.7; the real bodies are `sta`'s), 7.2 (the `extruder` status is compared from G5, D2), F2 5.1 and 16 (keys and kinds of `REF/m05` S#0: `temperature, target, power, can_extrude, pressure_advance, smooth_time, motion_queue`; reals, bool, reals, null), 3.7; `TestHostEnv` and `load_text` of `p4_testenv.h` (T0.7); the plan 2 fixture `host/test/kc/p3/motion_testenv.h` (copied, never included: contract 3.1).
- Produces: `ExtruderStepper::get_status(double eventtime) const` returning a Dict of `pressure_advance`, `smooth_time` (reals) and `motion_queue` (None, or Str), the private member `std::optional<std::string> motion_queue_` with the public `const std::optional<std::string>& motion_queue() const`, and `PrinterExtruder::get_status(double eventtime) override`; in the anonymous namespace of `mve_testenv.h`: `kMeBody` (the text of `kBody` of `motion_testenv.h`), `kMeExt` (the text of `kExtruder`: pressure_advance 0.03, smooth time 0.02, `max_extrude_only_velocity` 120, `_accel` 800, `_distance` 200), `kMeExtDefaults` (`kMeExt` without those three lines, so the defaults 53.21621607382886, 798.2432411074329 and 50 apply), `kMeExt1` (`[extruder1]\nsensor_type: EPCOS 100K B57560G104F\nnozzle_diameter: 0.4\nfilament_diameter: 1.75\n`), `kMeNoStepper` (the same text under `[extruder]`); `MeHeater : Heater` (public `bool can_extrude_v = true`, `double temp_v = 0.`; `get_status` returns the Dict `temperature`, `target`, `power` as three reals (`temp_v`, 0., 0.); `can_extrude()` returns the flag), `MeHeaters : PrinterHeaters` (the body of `FakeHeaters`, one new `MeHeater` per `setup_heater`), `MeWebHooks`, `MeMacro`, `MeDummy` with `me_dummy_factory`, `MeErrorMcu` with `me_error_mcu_factory` (the fakes of `motion_testenv.h`), `MeFixture` (the body of `MotionFixture` over `TestHostEnv`, `register_core_factories`, `register_mcu_factories`, `register_motion_factories` and `ph::kc::testdata::kSkr2DictJson` of `../golden/skr2_dict.h`) with `rows()`, `identify()`, `connect()`, `th()` (`lookup_as<ToolHeadImpl>("toolhead")`), `ex(name = "extruder")` (`lookup_as<PrinterExtruder>`); `me_heater(PrinterExtruder&)` (`static_cast<MeHeater&>(*ex.get_heater())`), `me_what_of(fn)` (the `what()` of a thrown `std::exception`, `""` when none), `me_delta(f, n0)` (the E rows after the snapshot), `me_spy(ToolHeadImpl&)` (registers a step generator and returns a `std::shared_ptr<std::vector<double>>` of its `flush_time` arguments), `me_cmd(MeFixture&, const std::string& line, std::string* out = nullptr)` (splits `line` into the command and `KEY=value` parameters, builds a `ph::gc::GCodeCommand` whose `commandline` is `line` and whose respond function appends to `*out`, sets the registry ready once, runs `registry().find(cmd)->fn`, returns the `what()` of what it throws, `""` when none). 3 tests.

- [ ] **Step 1: Write `mve_testenv.h` as listed under Produces, then the failing tests.** The fixture is a copy of `motion_testenv.h` lines 100-223 with every name renamed `Me<Name>`, `me_<name>` or `kMe<Name>` (the verbatim copy of `MotionFixture` is the duplication that contract Changes 29 mandates and records; no helper is shared across tracks). The tests go in `test_mve_status.cpp` (includes `../../../src/kc/motion/{extruder_impl,toolhead_impl}.h`; in each body `f.identify(); f.connect();` precede, so `pressure_advance` is 0.03 and `smooth_time` 0.02 as `motion_extruder_connect_chain` pins):
```cpp
KC_TEST(p4mve_status_stepper_dict) {   // K/kinematics/extruder.py:45-48
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return;
  StatusVal s = ex->extruder_stepper()->get_status(0.0); KC_CHECK_EQ(s.entries().size(), (size_t)3);
  KC_CHECK_EQ(s.entries()[0].first, std::string("pressure_advance")); KC_CHECK_EQ(s.entries()[1].first, std::string("smooth_time")); KC_CHECK_EQ(s.entries()[2].first, std::string("motion_queue"));
  CHECK(s.entries()[0].second.kind() == StatusVal::Kind::Float); KC_CHECK_BITS_EQ(s.entries()[0].second.as_real(), 0.03); KC_CHECK_BITS_EQ(s.entries()[1].second.as_real(), 0.02); CHECK(s.entries()[2].second.kind() == StatusVal::Kind::None); }
KC_TEST(p4mve_status_extruder_key_order_and_kinds) {   // :190-195; REF/m05 S#0 (F2 16): a real 0.0 and a bool, never an int
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return; StatusVal s = ex->get_status(0.0);
  const std::vector<std::string> want = {"temperature", "target", "power", "can_extrude", "pressure_advance", "smooth_time", "motion_queue"}; KC_CHECK_EQ(s.entries().size(), want.size());
  for (size_t i = 0; i < want.size() && i < s.entries().size(); i++) KC_CHECK_EQ(s.entries()[i].first, want[i]);
  for (const char* k : {"temperature", "target", "power", "pressure_advance", "smooth_time"}) CHECK(s.find(k) && s.find(k)->kind() == StatusVal::Kind::Float);
  CHECK(s.find("can_extrude") && s.find("can_extrude")->kind() == StatusVal::Kind::Bool && s.find("can_extrude")->as_bool());
  me_heater(*ex).can_extrude_v = false; StatusVal t = ex->get_status(1.0); CHECK(t.find("can_extrude") && !t.find("can_extrude")->as_bool()); }
KC_TEST(p4mve_status_extruder_without_stepper) {   // :193-194: the stepper keys are added only when extruder_stepper is not None
  MeFixture f(kMeBody + kMeNoStepper, true); auto ex = f.ex(); CHECK(ex != nullptr && ex->extruder_stepper() == nullptr); if (!ex) return; StatusVal s = ex->get_status(0.0);
  KC_CHECK_EQ(s.entries().size(), (size_t)4); KC_CHECK_EQ(s.entries()[3].first, std::string("can_extrude")); }
```
- [ ] **Step 2: Run.** `UT 1 p4mve_status` fails to compile (`no member named get_status` in `ExtruderStepper`).
- [ ] **Step 3: Implement** the declarations in `extruder_impl.h` and the two bodies in `extruder.cpp` (`#include <ph/kc/status.h>`): `PrinterExtruder::get_status` takes the Dict of `heater_->get_status(eventtime)`, `set("can_extrude", StatusVal::boolean(heater_->can_extrude()))`, then, when a stepper exists, `set`s each entry of its `get_status` in order (Python `dict.update`); `ExtruderStepper::get_status` builds its Dict with `StatusVal::real` twice and `none()` or `str()`.
- [ ] **Step 4: Run.** `UT 2 p4mve_status` ends `3 passed, 0 failed, 0 skipped`; `UM 1` prints a pass line and two equal numbers (the plan 2 pins stay green).
- [ ] **Step 5: Commit**, subject "kc: plan 3 ME.1 extruder status and the mve fixture".

### Task ME.2: `SET_PRESSURE_ADVANCE` (named and default form)

**Files:**
- Create: `host/test/kc/p4/test_mve_cmd.cpp`
- Modify: `host/src/kc/motion/extruder.cpp`, `host/src/kc/motion/extruder_impl.h`, `host/test/kc/p3/test_motion_extruder.cpp`

**Interfaces:**
- Consumes: contract D9, D21; F2 5.2 (bodies and texts), 0.9, 18 (scenarios `m22`, `m27`, `m36`); `gcmd.get_float_or`, whose bound texts (`0.0`, `0.2`) are those of Python's float bounds; ME.1's fixture and `me_cmd`; plan 2's `ExtruderStepper::set_pressure_advance` (real, `extruder.cpp:76-88`; the registration order and help texts stay, so the E rows of `motion_extruder_rows` do not change).
- Produces: public `void ExtruderStepper::cmd_set_pressure_advance(ph::gc::GCodeCommand&)` (`:93-104`) and `void cmd_default_set_pressure_advance(ph::gc::GCodeCommand&)` (`:85-92`), bound by the two registrations of the constructor (retires shell sites `extruder.cpp:59` and `:61`; `kCmdDefaultSetPressureAdvance` and `kCmdSetPressureAdvance` are deleted). 5 tests. Observed at G5 by `m22`, `m27`, `m36`.

- [ ] **Step 1: Write the failing tests** (every body starts with the fixture `MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto th = f.th(); auto ex = f.ex(); auto es = ex->extruder_stepper();` and a `CHECK(ex && es); if (!ex || !es) return;`):
```cpp
KC_TEST(p4mve_cmd_pa_named_values_and_text) {   // connect state: advance 0.03, smooth 0.02, kin_flush_times {0.01}
  std::string out; KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=0.04 SMOOTH_TIME=0.03", &out), std::string());
  KC_CHECK_EQ(out, std::string("// pressure_advance: 0.040000\n// pressure_advance_smooth_time: 0.030000"));
  KC_CHECK_BITS_EQ(es->pressure_advance(), 0.04); KC_CHECK_BITS_EQ(es->smooth_time(), 0.03); CHECK(th->kin_flush_times() == (std::vector<double>{0.015})); KC_CHECK_BITS_EQ(th->kin_flush_delay(), 0.015); }   // note_step_generation_scan_time(0.03 * .5, old_delay=0.02 * .5)
KC_TEST(p4mve_cmd_pa_zero_advance_quirk) {   // :66-83: a zero advance forces both smooth times to 0 for the scan time, but the stored smooth_time is the one read
  std::string out; KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=0", &out), std::string());
  KC_CHECK_EQ(out, std::string("// pressure_advance: 0.000000\n// pressure_advance_smooth_time: 0.020000")); KC_CHECK_BITS_EQ(es->pressure_advance(), 0.0); KC_CHECK_BITS_EQ(es->smooth_time(), 0.02);
  CHECK(th->kin_flush_times().empty()); KC_CHECK_BITS_EQ(th->kin_flush_delay(), 0.001);   // SDS_CHECK_TIME
  KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=0.05"), std::string()); CHECK(th->kin_flush_times() == (std::vector<double>{0.01})); }   // old smooth time forced to 0 because the advance was 0
KC_TEST(p4mve_cmd_pa_unchanged_smooth_time_adds_no_scan_note) {   // the defaults are the current values
  std::string out; KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=0.07", &out), std::string());
  KC_CHECK_EQ(out, std::string("// pressure_advance: 0.070000\n// pressure_advance_smooth_time: 0.020000")); CHECK(th->kin_flush_times() == (std::vector<double>{0.01}));
  KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder SMOOTH_TIME=0.02"), std::string()); CHECK(th->kin_flush_times() == (std::vector<double>{0.01})); KC_CHECK_BITS_EQ(es->pressure_advance(), 0.07); }
KC_TEST(p4mve_cmd_pa_parameter_errors) {   // gcode.py:67-72 with real bounds (minval=0., maxval=.200): "0.0" and "0.2"; m27 sends the default form
  KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=-1"), std::string("Error on 'SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=-1': ADVANCE must have minimum of 0.0"));
  KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder SMOOTH_TIME=0.3"), std::string("Error on 'SET_PRESSURE_ADVANCE EXTRUDER=extruder SMOOTH_TIME=0.3': SMOOTH_TIME must have maximum of 0.2"));
  KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder SMOOTH_TIME=-0.1"), std::string("Error on 'SET_PRESSURE_ADVANCE EXTRUDER=extruder SMOOTH_TIME=-0.1': SMOOTH_TIME must have minimum of 0.0"));
  KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE ADVANCE=-1"), std::string("Error on 'SET_PRESSURE_ADVANCE ADVANCE=-1': ADVANCE must have minimum of 0.0")); KC_CHECK_BITS_EQ(es->pressure_advance(), 0.03); }   // nothing changed
KC_TEST(p4mve_cmd_pa_default_form_forwards) {   // :85-92: no EXTRUDER value, the active extruder's stepper
  std::string out; KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE ADVANCE=0.05", &out), std::string()); KC_CHECK_EQ(out, std::string("// pressure_advance: 0.050000\n// pressure_advance_smooth_time: 0.020000")); KC_CHECK_BITS_EQ(es->pressure_advance(), 0.05); }
```
- [ ] **Step 2: Run.** `UT 3 p4mve_cmd_pa` ends `0 passed, 5 failed, 0 skipped` with the text `ExtruderStepper.cmd_SET_PRESSURE_ADVANCE: plan 3` or `ExtruderStepper.cmd_default_SET_PRESSURE_ADVANCE: plan 3`.
- [ ] **Step 3: Implement** the two member functions and bind them in the constructor in place of the two `motion_shell_handler` arguments (`[this](ph::gc::GCodeCommand& g) -> ph::gc::Step { ...; return ph::gc::Step::done(); }`), line for line: named form reads `get_float_or("ADVANCE", pressure_advance_, 0.0)` then `get_float_or("SMOOTH_TIME", pressure_advance_smooth_time_, 0.0, 0.200)`, calls `set_pressure_advance`, then `gcmd.respond_info` of the two `%.6f` lines (no `set_rollover_info`: log only, the Python object has no C++ counterpart). Default form: `PrinterExtruder` of the active extruder = `printer_.lookup_as<PrinterExtruder>(toolhead->get_extruder().get_name())` (no cast: `MotionExtruder` has no stepper accessor); no `extruder_stepper()` throws `ph::gc::CommandError("Active extruder does not have a stepper")`; `stepper().get_trapq() != ext->get_trapq()` throws `ph::gc::CommandError("Unable to infer active extruder stepper")`; then the named body of that stepper.
- [ ] **Step 4: Retire the pins.** In `test_motion_extruder.cpp` delete the two `run_command` lines of `motion_extruder_rows` that expect `ExtruderStepper.cmd_default_SET_PRESSURE_ADVANCE: plan 3` and `ExtruderStepper.cmd_SET_PRESSURE_ADVANCE: plan 3`, and reword the comment above them to "the bodies of the other commands are shells of plan 3". `UT 4 p4mve_cmd_pa` ends `5 passed, 0 failed, 0 skipped`; `UM 2` passes (the rows of the registrations are unchanged).
- [ ] **Step 5: Commit**, subject "kc: plan 3 ME.2 SET_PRESSURE_ADVANCE".

### Task ME.3: `ACTIVATE_EXTRUDER` and the default form on an extruder without a stepper

**Files:**
- Modify: `host/src/kc/motion/extruder.cpp`, `host/src/kc/motion/extruder_impl.h`, `host/test/kc/p4/test_mve_cmd.cpp`, `host/test/kc/p3/test_motion_extruder.cpp`

**Interfaces:**
- Consumes: F2 5.1 (`cmd_ACTIVATE_EXTRUDER` `:276-284`); `ToolHeadImpl::set_extruder`, `flush_step_generation`, `get_extruder` (plan 2); ME.2.
- Produces: public `void PrinterExtruder::cmd_activate_extruder(ph::gc::GCodeCommand&)`, a private `Printer& printer_` (the constructor stores its argument), bound by the `ACTIVATE_EXTRUDER` registration (retires shell site `extruder.cpp:120`, the constant `kCmdActivateExtruder` is deleted). 3 tests. The handler of the event, `GCodeMove._handle_activate_extruder`, is `gcm`'s and a shell on this branch until `gcm` merges, so the switch test accepts both outcomes of its event (stated in the test) until ME.10 Step 1 tightens it to `""` (HO-A, which carries gcm's A-set, is in the branch by then).

- [ ] **Step 1: Write the failing tests** (`/* fixture */` = `MeFixture f(kMeBody + kMeExt + kMeExt1, true); f.identify(); f.connect();`):
```cpp
KC_TEST(p4mve_cmd_activate_already_active) {   // :277-279
  /* fixture */ std::string out; const size_t n0 = f.rows().size(); KC_CHECK_EQ(me_cmd(f, "ACTIVATE_EXTRUDER EXTRUDER=extruder", &out), std::string()); KC_CHECK_EQ(out, std::string("// Extruder extruder already active"));
  for (const std::string& r : me_delta(f, n0)) CHECK(r.find("extruder:activate_extruder") == std::string::npos); }
KC_TEST(p4mve_cmd_activate_switch) {   // :280-284: text, flush, set_extruder, event
  /* fixture */ auto th = f.th(); auto spy = me_spy(*th); std::string out; const size_t n0 = f.rows().size(); const std::string w = me_cmd(f, "ACTIVATE_EXTRUDER EXTRUDER=extruder1", &out);
  CHECK(w.empty() || w == "GCodeMove._handle_activate_extruder: plan 3");   // the handler is gcm's: a shell until gcm merges, "" after
  KC_CHECK_EQ(out, std::string("// Activating extruder extruder1")); KC_CHECK_EQ(th->get_extruder().get_name(), std::string("extruder1")); KC_CHECK_EQ(spy->size(), (size_t)1);   // flush_step_generation ran once
  const auto pos = th->get_position(); KC_CHECK_BITS_EQ(pos[3], 0.0); int ev = 0; for (const std::string& r : me_delta(f, n0)) if (r.find("\"event\":\"extruder:activate_extruder\"") != std::string::npos) ev++; KC_CHECK_EQ(ev, 1);
  out.clear(); me_cmd(f, "ACTIVATE_EXTRUDER EXTRUDER=extruder1", &out); KC_CHECK_EQ(out, std::string("// Extruder extruder1 already active")); }
KC_TEST(p4mve_cmd_pa_default_no_stepper) {   // :86-87: extruder1 has no stepper
  /* fixture */ me_cmd(f, "ACTIVATE_EXTRUDER EXTRUDER=extruder1"); KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE ADVANCE=0.05"), std::string("Active extruder does not have a stepper")); }
```
- [ ] **Step 2: Run.** `UT 5 p4mve_cmd_` ends `5 passed, 3 failed, 0 skipped` (the five of ME.2 pass); the three fail with `PrinterExtruder.cmd_ACTIVATE_EXTRUDER: plan 3`.
- [ ] **Step 3: Implement** `cmd_activate_extruder` line for line: `&toolhead->get_extruder() == this` (a `PrinterExtruder` converts to `MotionExtruder*`; no cast) answers `gcmd.respond_info("Extruder <name> already active")` and returns; else `respond_info("Activating extruder <name>")`, `toolhead->flush_step_generation()`, `toolhead->set_extruder(*this, last_position_)`, `printer_.send_event("extruder:activate_extruder")`.
- [ ] **Step 4: Retire the pin and run.** Delete the `run_command` line of `motion_extruder_rows` that expects `PrinterExtruder.cmd_ACTIVATE_EXTRUDER: plan 3`. `UT 6 p4mve_cmd_` ends `8 passed, 0 failed, 0 skipped`; `UM 3` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 ME.3 ACTIVATE_EXTRUDER".

### Task ME.4: The zero guard of the first flush (m23)

**Files:**
- Create: `host/test/kc/p4/test_mve_extruder.cpp`

**Interfaces:**
- Consumes: contract 6.2 (`m23`), 10.2 (the C6 question: the walk is invisible to Python); F1 7.2, F7 C6; `itersolve.c:146-212`, `kin_extruder.c:100-107`; the facade `Trapq::append`, `StepperKinematics::generate_steps` and `commanded_pos`; `ExtruderStepper::stepper().get_stepper_kinematics()`. A test-only task: it characterises plan 1's `kTrapqPad` and passes on the first run (a task that finds it red reports it).
- Produces: 1 test, `p4mve_extruder_zero_guard_first_flush`, the name that contract 6.2 fixes; it also runs in the sanitizer run of ME.10.

- [ ] **Step 1: Write the test.** The file adds `extern "C" { #include "list.h" #include "trapq.h" #include "itersolve.h" }` (as `host/test/kc/p1/test_chelper.cpp:19-24`) and in the anonymous namespace `kMeTrapqPad` = `(sizeof(::move) + 15) & ~static_cast<size_t>(15)` and `::move* me_move_of(::list_node* n)` (the enclosing `::move` through `offsetof(::move, node)`, as `chelper.cpp:134-140`). The test drives the call sequence of `m23`'s first flush without a `Move` (no `SET_KINEMATIC_POSITION` before it) and asserts the preconditions that make `itersolve_generate_steps` read the head sentinel:
```cpp
KC_TEST(p4mve_extruder_zero_guard_first_flush) {   // m23; itersolve.c:146-176: the null move [0, 0.27] is generated up to force_steps_time = 0 + post_active, so move_time < hst and pa_range_integrate walks back past the head sentinel
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return;
  chelper::StepperKinematics* sk = ex->extruder_stepper()->stepper().get_stepper_kinematics(); const double hst = 0.02 * .5;   // kMeExt: smooth time 0.02
  CHECK(sk->raw()->last_flush_time < hst); CHECK(sk->raw()->gen_steps_post_active > 0.);   // the connect-time call was itersolve_generate_steps(sk, 0.0) (TAPE/m05 row 83)
  ex->get_trapq()->append(0x1.147ae147ae148p-2, 0x1.9a805e60598b0p-8, 0x1.fccaff433f4d0p-1, 0x1.9a805e60598b0p-8, 0., 0., 0., 1., 0., 0., 0., 0x1.4p+2, 0x1.8f1f22864cbbdp+9);   // TAPE/m04 row 114: G1 E5 F300
  ::trapq* tq = ex->get_trapq()->raw(); ::move* head = me_move_of(tq->moves.root.next); ::move* nul = me_move_of(head->node.next);
  KC_CHECK_BITS_EQ(head->move_t, 0.0); KC_CHECK_BITS_EQ(nul->print_time, 0.0); KC_CHECK_BITS_EQ(nul->move_t, 0x1.147ae147ae148p-2); KC_CHECK_BITS_EQ(nul->axes_r.y, 0.0);   // the null move that the walk starts from
  const unsigned char* pad = reinterpret_cast<const unsigned char*>(tq) - kMeTrapqPad; for (size_t i = 0; i < kMeTrapqPad; i++) CHECK(pad[i] == 0);   // kin_extruder.c is built without ASan (p1.cmake:33-41): this read is where a missing pad fails the sanitizer run
  KC_CHECK_EQ(sk->generate_steps(1.3), 0); CHECK(std::fabs(sk->commanded_pos() - 5.0) < 0.001); }   // finite steps ending at 5 mm (a NaN half_accel gave garbage on the ESP heap)
```
- [ ] **Step 2: Run.** `UT 7 p4mve_extruder_zero` ends `1 passed, 0 failed, 0 skipped`. A failure of the first two `CHECK` lines means the connect-time call changed `last_flush_time` (report it: the contract's C6 reading is then wrong); a failure after `generate_steps` is a defect of plan 1's facade (report, do not work around).
- [ ] **Step 3: Commit**, subject "kc: plan 3 ME.4 zero guard test of the first extruder flush".

### Task ME.5: `SET_EXTRUDER_ROTATION_DISTANCE` (needs mvk's MK.4)

**Files:**
- Modify: `host/src/kc/motion/extruder.cpp`, `host/src/kc/motion/extruder_impl.h`, `host/test/kc/p4/test_mve_cmd.cpp`, `host/test/kc/p3/test_motion_extruder.cpp`

**Interfaces:**
- Consumes: contract 4.7 (`get_float_opt(gcmd, "DISTANCE")` of `gcode_args.h`), 4.17 (`McuStepperImpl::set_rotation_distance`, `get_rotation_distance() const` returning `std::pair<double, int64_t>`, `set_dir_inverted(bool)`, `get_dir_inverted() const` returning `(invert_dir, orig_invert_dir)`); F2 5.2 (`:106-126`), 18 (`m37`). NEEDS from `mvk`, by exchange X2 (the reviewed `s4-mvk` after MK.4 merged into `s4-mve`) before this task: MK.4 (until then the first run fails in the stepper stub; stop and report, never fake a stepper).
- Produces: public `void ExtruderStepper::cmd_set_e_rotation_distance(ph::gc::GCodeCommand&)`, bound by its registration (retires shell site `extruder.cpp:62`, `kCmdSetERotationDistance` deleted). 4 tests.

- [ ] **Step 1: Write the failing tests** (`/* fixture */` = `MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return; auto& st = ex->extruder_stepper()->stepper();`; the pin `dir_pin: !PD8` makes the initial direction pair `(true, true)`, so the sign rules are written with `init = st.get_dir_inverted()`):
```cpp
KC_TEST(p4mve_cmd_rotation_report) {   // :121-126: no DISTANCE reports without a flush
  /* fixture */ auto spy = me_spy(*f.th()); std::string out; KC_CHECK_EQ(me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder", &out), std::string());
  KC_CHECK_EQ(out, std::string("// Extruder 'extruder' rotation distance set to 5.570000")); KC_CHECK_EQ(spy->size(), (size_t)0); }
KC_TEST(p4mve_cmd_rotation_set) {   // :113-117: flush, set_rotation_distance, set_dir_inverted(orig)
  /* fixture */ auto spy = me_spy(*f.th()); std::string out; KC_CHECK_EQ(me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE=22.5", &out), std::string());
  KC_CHECK_EQ(out, std::string("// Extruder 'extruder' rotation distance set to 22.500000")); KC_CHECK_EQ(spy->size(), (size_t)1); KC_CHECK_BITS_EQ(st.get_rotation_distance().first, 22.5); }
KC_TEST(p4mve_cmd_rotation_negative_flips_direction) {   // :111-116, 122-124
  /* fixture */ const auto init = st.get_dir_inverted(); std::string out; KC_CHECK_EQ(me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE=-22.5", &out), std::string());
  KC_CHECK_EQ(out, std::string("// Extruder 'extruder' rotation distance set to -22.500000")); KC_CHECK_BITS_EQ(st.get_rotation_distance().first, 22.5); const auto now = st.get_dir_inverted(); CHECK(now.first == !init.second && now.second == init.second);
  out.clear(); me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE=22.5", &out); KC_CHECK_EQ(out, std::string("// Extruder 'extruder' rotation distance set to 22.500000")); CHECK(st.get_dir_inverted() == init); }
KC_TEST(p4mve_cmd_rotation_zero_and_unparsable) {   // :108-109 and gcode.py:62-66
  /* fixture */ KC_CHECK_EQ(me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE=0"), std::string("Rotation distance can not be zero"));
  KC_CHECK_EQ(me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE=abc"), std::string("Error on 'SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE=abc': unable to parse abc")); KC_CHECK_BITS_EQ(st.get_rotation_distance().first, 5.57); }
```
- [ ] **Step 2: Run.** `UT 8 p4mve_cmd_rotation` ends `0 passed, 4 failed, 0 skipped` with `ExtruderStepper.cmd_SET_E_ROTATION_DISTANCE: plan 3`.
- [ ] **Step 3: Implement** `cmd_set_e_rotation_distance` line for line (`get_float_opt`; zero raises `ph::gc::CommandError("Rotation distance can not be zero")`; the flush is `toolhead->flush_step_generation()` through `printer_.lookup_as<ToolHead>("toolhead")`; the reported value is negated when `invert_dir != orig_invert_dir`; text `Extruder '%s' rotation distance set to %0.6f`).
- [ ] **Step 4: Retire the pin and run.** Delete the `run_command` line of `motion_extruder_rows` that expects `ExtruderStepper.cmd_SET_E_ROTATION_DISTANCE: plan 3`. `UT 9 p4mve_cmd_rotation` ends `4 passed, 0 failed, 0 skipped`; `UM 4` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 ME.5 SET_EXTRUDER_ROTATION_DISTANCE".

### Task ME.6: `SYNC_EXTRUDER_MOTION` (needs mvk's MK.2)

**Files:**
- Modify: `host/src/kc/motion/extruder.cpp`, `host/src/kc/motion/extruder_impl.h`, `host/test/kc/p4/test_mve_cmd.cpp`, `host/test/kc/p3/test_motion_extruder.cpp`

**Interfaces:**
- Consumes: 4.17 (`McuStepperImpl::set_position(const std::vector<double>&)`), `McuStepperImpl::set_trapq`, `get_trapq` (plan 2); F2 5.2 (`:52-65`, `:128-132`), 18 (`m37`). NEEDS from `mvk` (as ME.5): MK.2.
- Produces: public `void ExtruderStepper::sync_to_extruder(const std::string& extruder_name)` (`:52-65`) and `cmd_sync_extruder_motion(ph::gc::GCodeCommand&)`, bound by the registration (retires shell site `extruder.cpp:64`, `kCmdSyncExtruderMotion` deleted); the `motion_queue_` member of ME.1 is written here. 4 tests.

- [ ] **Step 1: Write the failing tests** (`/* fixture */` as in ME.5 without `st`):
```cpp
KC_TEST(p4mve_cmd_sync_clear) {   // :53-58, 130-132
  /* fixture */ auto spy = me_spy(*f.th()); std::string out; KC_CHECK_EQ(me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder MOTION_QUEUE=", &out), std::string()); KC_CHECK_EQ(out, std::string("// Extruder 'extruder' now syncing with ''"));
  CHECK(ex->extruder_stepper()->stepper().get_trapq() == nullptr); CHECK(!ex->extruder_stepper()->motion_queue().has_value()); KC_CHECK_EQ(spy->size(), (size_t)1); }
KC_TEST(p4mve_cmd_sync_to_extruder_and_status) {   // :60-65: back to the extruder's own trapq, motion_queue is the name
  /* fixture */ me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder MOTION_QUEUE="); std::string out; KC_CHECK_EQ(me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder MOTION_QUEUE=extruder", &out), std::string());
  KC_CHECK_EQ(out, std::string("// Extruder 'extruder' now syncing with 'extruder'")); CHECK(ex->extruder_stepper()->stepper().get_trapq() == ex->get_trapq());
  StatusVal s = ex->get_status(0.0); CHECK(s.find("motion_queue") && s.find("motion_queue")->kind() == StatusVal::Kind::Str && s.find("motion_queue")->as_str() == "extruder"); }
KC_TEST(p4mve_cmd_sync_invalid_name) {   // :59-62: the flush happens first; stepper_x is not a PrinterExtruder
  /* fixture */ auto spy = me_spy(*f.th()); KC_CHECK_EQ(me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder MOTION_QUEUE=stepper_x"), std::string("'stepper_x' is not a valid extruder."));
  KC_CHECK_EQ(me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder MOTION_QUEUE=nosuch"), std::string("'nosuch' is not a valid extruder.")); KC_CHECK_EQ(spy->size(), (size_t)2); CHECK(ex->extruder_stepper()->stepper().get_trapq() == ex->get_trapq());
  KC_CHECK_EQ(me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder"), std::string("Error on 'SYNC_EXTRUDER_MOTION EXTRUDER=extruder': missing MOTION_QUEUE")); }
KC_TEST(p4mve_cmd_pa_default_unable_to_infer) {   // :88-90: the stepper no longer follows the extruder's trapq
  /* fixture */ me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder MOTION_QUEUE="); KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE ADVANCE=0.05"), std::string("Unable to infer active extruder stepper")); }
```
- [ ] **Step 2: Run.** `UT 10 p4mve_cmd_` ends `12 passed, 4 failed, 0 skipped`; the four fail with `ExtruderStepper.cmd_SYNC_EXTRUDER_MOTION: plan 3`.
- [ ] **Step 3: Implement** line for line: `sync_to_extruder` flushes first; `""` clears (`set_trapq(nullptr)`, `motion_queue_.reset()`); else `printer_.lookup_object(name, nullptr)` that is null or whose `class_label()` is not `PrinterExtruder::kLabel` throws `ph::kc::CommandError("'<name>' is not a valid extruder.")`; then `stepper_->set_position({extruder->last_position(), 0., 0.})`, `set_trapq(extruder->get_trapq())`, `motion_queue_ = name`; the command reads `gcmd.get("MOTION_QUEUE")` and responds `Extruder '<name>' now syncing with '<ename>'`.
- [ ] **Step 4: Retire the pin and run.** Delete the `run_command` line that expects `ExtruderStepper.cmd_SYNC_EXTRUDER_MOTION: plan 3` and reword the comment above the remaining lines to "M104 and M109 are shells of plan 4". `UT 11 p4mve_cmd_` ends `16 passed, 0 failed, 0 skipped`; `UM 5` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 ME.6 SYNC_EXTRUDER_MOTION".

### Task ME.7: `PrinterExtruder::check_move` (needs mva's `Move`)

**Files:**
- Modify: `host/src/kc/motion/extruder.cpp` (`#include "move.h"`), `host/src/kc/motion/extruder_impl.h` (`override` on the declarations of `check_move`, `move`, `get_name`), `host/test/kc/p4/test_mve_extruder.cpp`

**Interfaces:**
- Consumes: contract 4.17 (`MotionExtruder::check_move(Move&)`, `Move` of `move.h`: `axes_d`, `axes_r`, `move_d`, `accel`, `max_cruise_v2`, `limit_speed`), 4.11 (`Heater::can_extrude() const`), D9; F2 5.1 (`:204-230`, error texts), 18 (`m26`, `m04`); `TAPE/m04` row 114 for the E-only values. NEEDS from `mva` (by exchange X1: the reviewed `s4-mva` after MA.6 merged into `s4-mve`): MA.6 (`Move::Move`, `limit_speed`, `move_error`); until then the first run fails in `Move`'s stub: stop and report, never fake a `Move` (cross-track need).
- Produces: `PrinterExtruder::check_move(Move&) override` (retires shell site `extruder.cpp:126`). 4 tests. Observed at G5 by `m26`, `m04`, `m05`, `m07`, `m12`-`m17`.

- [ ] **Step 1: Write the failing tests** (`/* fixture */` = `MeFixture f(kMeBody + kMeExtDefaults, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;`: `max_e_velocity` 53.21621607382886, `max_e_accel` 798.2432411074329, distance 50, `max_extrude_ratio` 0.2661; `Move m(*f.th(), start, end, speed)`; `me_chk(*ex, m)` = the `what()` of what `ex->check_move(m)` throws, `""` when none):
```cpp
KC_TEST(p4mve_extruder_check_move_e_only_m04_limits) {   // G1 E5 F300: TAPE/m04 row 114 has accel 0x1.8f1f22864cbbdp+9 and cruise_v 5 for this move
  /* fixture */ Move m(*f.th(), {0, 0, 0, 0}, {0, 0, 0, 5}, 5.0); KC_CHECK_EQ(me_chk(*ex, m), std::string()); KC_CHECK_BITS_EQ(m.accel, 0x1.8f1f22864cbbdp+9); KC_CHECK_BITS_EQ(m.max_cruise_v2, 25.0);
  Move r(*f.th(), {0, 0, 0, 5}, {0, 0, 0, 3}, 5.0); KC_CHECK_EQ(me_chk(*ex, r), std::string()); KC_CHECK_BITS_EQ(r.accel, 0x1.8f1f22864cbbdp+9); }   // a retraction takes the same branch (axis_r -1)
KC_TEST(p4mve_extruder_check_move_unlimited_and_tiny) {   // :219-223: m05's XY+E move is not limited; m26's tiny extrusion returns before the error
  /* fixture */ Move a(*f.th(), {0, 0, 0, 0}, {20, 10, 0, 1}, 50.0); KC_CHECK_EQ(me_chk(*ex, a), std::string()); KC_CHECK_BITS_EQ(a.accel, 3000.0); KC_CHECK_BITS_EQ(a.max_cruise_v2, 2500.0);
  Move t(*f.th(), {0, 0, 0, 0}, {0.2, 0, 0, 0.1}, 50.0); KC_CHECK_EQ(me_chk(*ex, t), std::string()); KC_CHECK_BITS_EQ(t.accel, 3000.0); }   // axis_r 0.5 > 0.2661 and E 0.1 <= 0.4 * 0.2661
KC_TEST(p4mve_extruder_check_move_error_texts_m26) {   // F2 5.1: the two-line texts of m26 (K/gcode.py:244-249 splits them into two rows)
  /* fixture */ Move l(*f.th(), {0, 0, 0, 0}, {0, 0, 0, 100}, 5.0); KC_CHECK_EQ(me_chk(*ex, l), std::string("Extrude only move too long (100.000mm vs 50.000mm)\nSee the 'max_extrude_only_distance' config option for details"));
  Move c(*f.th(), {0, 0, 0, 0}, {100, 0, 0, 30}, 50.0); KC_CHECK_EQ(me_chk(*ex, c), std::string("Move exceeds maximum extrusion (0.722mm^2 vs 0.640mm^2)\nSee the 'max_extrude_cross_section' config option for details")); }
KC_TEST(p4mve_extruder_check_move_below_min_temp) {   // :206-209: tested before any geometry
  /* fixture */ me_heater(*ex).can_extrude_v = false; Move m(*f.th(), {0, 0, 0, 0}, {10, 0, 0, 1}, 50.0);
  KC_CHECK_EQ(me_chk(*ex, m), std::string("Extrude below minimum temp\nSee the 'min_extrude_temp' config option for details")); }
```
(`me_chk` is added to `test_mve_extruder.cpp`'s anonymous namespace in this step.)
- [ ] **Step 2: Run.** `UT 12 p4mve_extruder_` ends `1 passed, 4 failed, 0 skipped` (the zero guard of ME.4 passes); the four fail with `PrinterExtruder.check_move: plan 3`.
- [ ] **Step 3: Implement** `PrinterExtruder::check_move` line for line in `extruder.cpp`, throwing `ph::kc::CommandError` (the texts come from `std::snprintf` with `%.3f`; `1. / abs(axis_r)` is `pynum::py_div(1.0, std::fabs(axis_r))`; the extrude-only condition is `axes_d[0] == 0. && axes_d[1] == 0.` or `axis_r < 0.`; the tiny-extrusion test reads `nozzle_diameter_ * max_extrude_ratio_`).
- [ ] **Step 4: Run.** `UT 13 p4mve_extruder_` ends `5 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 ME.7 PrinterExtruder check_move".

### Task ME.8: `PrinterExtruder::calc_junction` and the four `DummyExtruder` overrides (needs mva's `Move`)

**Files:**
- Modify: `host/src/kc/motion/extruder.cpp`, `host/src/kc/motion/extruder_impl.h` (`PrinterExtruder::calc_junction`), `host/test/kc/p4/test_mve_extruder.cpp`

**Interfaces:**
- Consumes: contract 4.17 (`MotionExtruder::calc_junction(const Move& prev_move, const Move& move)`, `get_name() const` returning `const std::string&`, `move(double, Move&)`; the `DummyExtruder` overrides are declared in `toolhead_impl.h` by T0.7 and DEFINED in `extruder.cpp`); F2 5.1 (`:231-235`, `:287-303`); `numerics_sites.txt` row `kinematics/extruder.py:234` (`py_pow2`); NEEDS from `mva` as ME.7 (`Move` constructor, `move_error`).
- Produces: `PrinterExtruder::calc_junction`; `DummyExtruder::check_move` (throws `move.move_error("Extrude when no extruder present")`), `calc_junction` (returns `move.max_cruise_v2`), `move` (throws `KcError("DummyExtruder.move: unreachable, check_move raises first")`), `get_name` (a reference to a function-local static empty string). 5 tests.

- [ ] **Step 1: Write the failing tests** (`fx` = `MeFixture f(kMeBody + kMeExtDefaults, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;` with the real extruder; `fd` = `MeFixture f(kMeBody, true)` with none, so `th()->get_extruder()` is the dummy):
```cpp
KC_TEST(p4mve_extruder_calc_junction_equal_ratio) {   // :232-235: diff_r 0 returns move.max_cruise_v2
  /* fx */ Move a(*f.th(), {0, 0, 0, 0}, {20, 10, 0, 1}, 50.0), b(*f.th(), {20, 10, 0, 1}, {40, 20, 0, 2}, 50.0); KC_CHECK_BITS_EQ(ex->calc_junction(a, b), b.max_cruise_v2); }
KC_TEST(p4mve_extruder_calc_junction_ratio_change) {   // axis_r 1.0 then 0.1: diff_r = 0.1 - 1.0 = -0.9; (instant_corner_v 1.0 / 0.9) ** 2 through py_pow2
  /* fx */ Move a(*f.th(), {0, 0, 0, 0}, {0, 0, 0, 5}, 5.0), b(*f.th(), {0, 0, 0, 5}, {10, 0, 0, 6}, 50.0); KC_CHECK_BITS_EQ(ex->calc_junction(a, b), pynum::py_pow2(1.0 / 0.9)); KC_CHECK_BITS_EQ(ex->calc_junction(b, a), pynum::py_pow2(1.0 / 0.9)); }   // abs(diff_r): the sign does not matter
KC_TEST(p4mve_extruder_dummy_check_move_text) {   // :292-293 with toolhead.py:61-64
  /* fd */ Move m(*f.th(), {0, 0, 0, 0}, {0, 0, 0, 5}, 5.0); KC_CHECK_EQ(me_what_of([&] { f.th()->get_extruder().check_move(m); }), std::string("Extrude when no extruder present: 0.000 0.000 0.000 [5.000]")); }
KC_TEST(p4mve_extruder_dummy_calc_junction_and_name) {   // :296-299
  /* fd */ Move a(*f.th(), {0, 0, 0, 0}, {10, 0, 0, 0}, 50.0), b(*f.th(), {10, 0, 0, 0}, {20, 0, 0, 0}, 50.0); MotionExtruder& d = f.th()->get_extruder(); KC_CHECK_BITS_EQ(d.calc_junction(a, b), b.max_cruise_v2);
  KC_CHECK_EQ(d.get_name(), std::string("")); CHECK(&d.get_name() == &f.th()->get_extruder().get_name()); }
KC_TEST(p4mve_extruder_dummy_move_unreachable) {   // the dummy's check_move raises first, so toolhead.py:355-356 never calls move; a KcError, not a command error
  /* fd */ Move m(*f.th(), {0, 0, 0, 0}, {0, 0, 0, 5}, 5.0); KC_CHECK_EQ(me_what_of([&] { f.th()->get_extruder().move(0.27, m); }), std::string("DummyExtruder.move: unreachable, check_move raises first")); }
```
- [ ] **Step 2: Run.** `UT 14 p4mve_extruder_` ends `5 passed, 5 failed, 0 skipped`; the five fail with the throwing defaults of T0.7 (texts ending `: plan 3`).
- [ ] **Step 3: Implement** the five functions (`diff_r = move.axes_r[3] - prev_move.axes_r[3]`; non-zero: `py_pow2(py_div(instant_corner_v_, std::fabs(diff_r)))`; zero: `move.max_cruise_v2`).
- [ ] **Step 4: Run.** `UT 15 p4mve_extruder_` ends `10 passed, 0 failed, 0 skipped` (one zero guard, four check_move, five of this task).
- [ ] **Step 5: Commit**, subject "kc: plan 3 ME.8 extruder calc_junction and the dummy extruder".

### Task ME.9: `PrinterExtruder::move` (needs mva's `Move`)

**Files:**
- Modify: `host/src/kc/motion/extruder.cpp`, `host/test/kc/p4/test_mve_extruder.cpp`

**Interfaces:**
- Consumes: contract 4.17 (`move(double print_time, Move& move)`), 5.2 (the tape row is `trapq_append` of the extruder's `trapq:2`); F2 5.1 (`:236-250`), 13; `TAPE/m05` row 115 and `TAPE/m04` row 114 (hex values below); the facade `Trapq::append`, `finalize_moves`, `extract_old` and `chelper::PullMove`. NEEDS from `mva` as ME.7.
- Produces: `PrinterExtruder::move(double, Move&) override` (retires shell site `extruder.cpp:128`): `append` with the arguments `print_time, move.accel_t, move.cruise_t, move.decel_t, move.start_pos[3], 0., 0., 1., can_pressure_advance, 0., start_v, cruise_v, accel`, `can_pressure_advance` 1.0 when `axis_r > 0.` and `axes_d[0]` or `axes_d[1]` is non-zero, else 0.0, then `last_position_ = move.end_pos[3]`. 3 tests.

- [ ] **Step 1: Write the failing tests** (`/* fixture */` as in ME.7; helper `me_pulls(chelper::Trapq&)` calls `finalize_moves(10.0, 0.0)`, then `extract_old(p, 8, 0.0, 10.0)` (read `trapq.c:231-256` for the window: it covers every piece) and returns the `PullMove`s as a vector; each test compares the extruder's queue with a second `chelper::Trapq` that holds the literal tape arguments):
```cpp
KC_TEST(p4mve_extruder_move_xy_with_e_m05_row) {   // TAPE/m05 row 115: pressure advance flag 1.0 because XY moves
  /* fixture */ Move m(*f.th(), {0, 0, 0, 0}, {20, 10, 0, 1}, 50.0); m.accel_t = 0x1.1111111111111p-6; m.cruise_t = 0x1.b8e14b4aedcc8p-2; m.decel_t = 0x1.1111111111111p-6; m.start_v = 0.0; m.cruise_v = 0x1.9p+5; m.accel = 0x1.77p+11;   // row 114's XY values
  ex->move(0x1.147ae147ae148p-2, m); chelper::Trapq want; want.append(0x1.147ae147ae148p-2, 0x1.1111111111111p-6, 0x1.b8e14b4aedcc8p-2, 0x1.1111111111111p-6, 0., 0., 0., 1., 1., 0., 0., 0x1.1e3779b97f4a8p+1, 0x1.0c54021de755dp+7);
  const auto a = me_pulls(*ex->get_trapq()), b = me_pulls(want); CHECK(!a.empty()); KC_CHECK_EQ(a.size(), b.size()); CHECK(a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(chelper::PullMove)) == 0); KC_CHECK_BITS_EQ(ex->last_position(), 1.0); }
KC_TEST(p4mve_extruder_move_e_only_m04_row) {   // TAPE/m04 row 114: y_r 0.0 (no XY), accel from check_move
  /* fixture */ Move m(*f.th(), {0, 0, 0, 0}, {0, 0, 0, 5}, 5.0); ex->check_move(m); m.accel_t = 0x1.9a805e60598b0p-8; m.cruise_t = 0x1.fccaff433f4d0p-1; m.decel_t = 0x1.9a805e60598b0p-8; m.start_v = 0.0; m.cruise_v = 0x1.4p+2;
  ex->move(0x1.147ae147ae148p-2, m); chelper::Trapq want; want.append(0x1.147ae147ae148p-2, 0x1.9a805e60598b0p-8, 0x1.fccaff433f4d0p-1, 0x1.9a805e60598b0p-8, 0., 0., 0., 1., 0., 0., 0., 0x1.4p+2, 0x1.8f1f22864cbbdp+9);
  const auto a = me_pulls(*ex->get_trapq()), b = me_pulls(want); CHECK(!a.empty() && a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(chelper::PullMove)) == 0); KC_CHECK_BITS_EQ(ex->last_position(), 5.0); }
KC_TEST(p4mve_extruder_move_retraction_has_no_pressure_advance) {   // :244-246: axis_r < 0 is never a pressure-advance move even with XY
  /* fixture */ Move m(*f.th(), {0, 0, 0, 5}, {10, 0, 0, 3}, 50.0); m.accel_t = 0.01; m.cruise_t = 0.1; m.decel_t = 0.01; m.start_v = 0.0; m.cruise_v = 20.0; m.accel = 2000.0; ex->move(0.27, m);
  const auto p = me_pulls(*ex->get_trapq()); CHECK(!p.empty()); for (const auto& pm : p) { KC_CHECK_BITS_EQ(pm.y_r, 0.0); KC_CHECK_BITS_EQ(pm.x_r, 1.0); CHECK(pm.start_x <= 5.0 && pm.start_x >= 3.0); } KC_CHECK_BITS_EQ(ex->last_position(), 3.0); }   // every piece lies between E 5 and E 3 (the order of extract_old is not asserted)
```
- [ ] **Step 2: Run.** `UT 16 p4mve_extruder_` ends `10 passed, 3 failed, 0 skipped`; the three fail with `PrinterExtruder.move: plan 3`.
- [ ] **Step 3: Implement** `PrinterExtruder::move` as in Produces (axis_r products in Python's order: `accel = move.accel * axis_r`).
- [ ] **Step 4: Run.** `UT 17 p4mve_extruder_` ends `13 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 ME.9 PrinterExtruder move".

### Task ME.10: Merge-readiness check and the as-built note

**Files:**
- Create: `docs/dev/kc-as-built-p4-mve.md`
- Modify: `host/test/kc/p4/test_mve_cmd.cpp` (the OR of `p4mve_cmd_activate_switch`, Step 1)

**Interfaces:**
- Consumes: contract 2.1 (last paragraph), 8.4, 10.2; T0.1's baseline counts in `docs/dev/kc-as-built-p4-base.md`; HO-A in the branch (gcm's real `GCodeMove._handle_activate_extruder`).
- Produces: the tightened switch test; the note; the verdict lines below.

- [ ] **Step 1: Tighten the switch test, then the units.** HO-A is in the branch, so gcm's handler is real: in `p4mve_cmd_activate_switch` replace the line `CHECK(w.empty() || w == "GCodeMove._handle_activate_extruder: plan 3");   // the handler is gcm's: a shell until gcm merges, "" after` by `KC_CHECK_EQ(w, std::string());   // gcm's handler, real since HO-A`; `UT 18 p4mve_cmd_activate` ends `2 passed, 0 failed, 0 skipped` (a failure with the text `GCodeMove._handle_activate_extruder: plan 3` means HO-A is not in the branch: stop and report); `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok`; commit, subject "kc: plan 3 ME.10 tighten the activate switch check". Then the units: `JW JT --name s2-p4-mve-final --target kc_t0_tests --target kc_p2_tests --target kc_p3_tests --target kc_p4_tests --run 'for e in kc_t0_tests kc_p2_tests kc_p3_tests kc_p4_tests; do echo "== $e"; ./$e | tail -n 1; done; ./kc_p4_tests p4mve_ | tail -n 1; ./kc_p4_tests --list | grep -c ^p4mve_; ./kc_p4_tests --list | grep -c ^p4t0_; ./kc_p4_tests --list | grep -vc ^p4mve_'`: the three counts equal T0.1's (`6`, `67` and `337` passed, 0 failed, 0 skipped), and `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000 JT --name s2-p4-mve-ut --target kc_p1_tests --run './kc_p1_tests | tail -n 1'` ends `132 passed, 0 failed, 0 skipped` (T0.1's 131 plus T0.3's PR9 test; `kc_p1_tests` needs `/shared` for its two W1 replay tests, so its whole-executable count runs on `jogelab-vm`, never on jogewindows); `kc_p4_tests` ends `<32 + t> passed, 0 failed, 0 skipped` with t the last number printed (every listed name that is not this track's: the `p4t0_` names and the A-set tests that HO-A put in the branch; n0 is the number printed by the `p4t0_` count line); the `p4mve_` filter prints `32 passed, 0 failed, 0 skipped` and the list count is `32` (3 status, 16 cmd, 13 extruder).
- [ ] **Step 2: Sanitizers.** `JW JT --name s2-p4-mve-san --target kc_p4_tests --run 'cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo "asan-init kc_p4_tests $(nm kc_p4_tests | grep -c __asan_init)" && ./kc_p4_tests p4mve_ 2>&1 | tail -n 3'`: `asan-init kc_p4_tests` above 0, last line `32 passed, 0 failed, 0 skipped`, no `AddressSanitizer` or `runtime error:` line (the zero guard test of ME.4 is part of it).
- [ ] **Step 3: The config phase is unchanged** (this track edits the constructors' registrations): `KG G4 --only 4,5,6,11` prints no `[FAIL` and every stage ends in an `[ok]` line (the E rows of the 32 old ids are byte-identical; stage 4 rebuilds the private homes that stage 5 reads under this prefix).
- [ ] **Step 4: Guard and branch gate.** `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok` (the RTTI ratchet is unchanged: this track adds no `dynamic_cast`). `KG G5 --branch` on the clean committed tree: with the base's stub `g5.sh` every stage prints `partial (needs the gate track) [ok]` and the last line starts `GATE G5: PASS (partial:`; with the gate track's `g5.sh` in the history `inputs`, `build`, `pi`, `paths`, `old` end `[ok]`, stage 3 prints `g5 unit p4mve: 32 passed, 0 failed, 0 skipped [ok]` and `g5 unit p4t0: <n0> passed, 0 failed, 0 skipped [ok]` (the other groups print `needs <token>` on a branch whatever the history holds); HO-A is in the branch, so `ckpt` runs in full and prints `g5 ckpt: m21 ran, end=eof_restart, t=<n> rows [ok]` and `g5 ckpt: m21 tape and M classes equal [ok]`; `run`, `compare`, `fuzz` and `sanitizers` print `needs HO-B`, and the last line is `GATE G5: PASS (partial: ...)`. This track's integration verdicts are the controller's: `p4mve_` at HO-M and, at HO-B, the scenarios that move the extruder (`m04`, `m05`, `m07`, `m08`, `m12`-`m17`, `m22`, `m23`, `m26`, `m27`, `m36`, `m37`, `m40`) and the G5 fuzz; the `extruder` object of the S record needs `sta`'s `Heater::get_status` and `can_extrude` (HO-A).
- [ ] **Step 5: Write `docs/dev/kc-as-built-p4-mve.md`**: frozen interfaces (the public members of ME.1-ME.9 with their Python lines: `get_status`, `motion_queue`, the six `cmd_*` and `sync_to_extruder`, `printer_`, `check_move`, `calc_junction`, `move`, the four `DummyExtruder` bodies, `mve_testenv.h`); measured numbers (the counts of steps 1-4); retired shells (`extruder.cpp` sites 59, 61, 62, 64, 120, 126, 128; the five `: plan 3` lines of `motion_extruder_rows`; `M104`/`M109` stay plan 4); deviations (`set_rollover_info` of `SET_PRESSURE_ADVANCE` has no C++ counterpart: log only; `gcmd.respond_info(msg, log=False)`: the `log` flag is not modelled; `find_past_position` (only `filament_motion_sensor` calls it) and the raising `get_heater`/`get_trapq` of the dummy are not ported: no corpus path reaches them; the default form reaches the active `PrinterExtruder` by `get_name()` and `lookup_as`, because `MotionExtruder` has no stepper accessor and the RTTI ratchet forbids a cast; the fixture copy in `mve_testenv.h` instead of an include of plan 2's `motion_testenv.h`, the duplication that contract Changes 29 mandates); UNVERIFIED carried forward (the head-sentinel walk itself cannot be observed from Python (F7 C6): ME.4 asserts the preconditions of `itersolve.c:166-176`, and the sanitizer run covers a missing pad only through ME.4's own read of the pad, because `kin_extruder.c` is built without ASan, `p1.cmake:33-41`; the exact tape rows of `set_rotation_distance`, `set_dir_inverted` and `set_position` that ME.5 and ME.6 cause are checked only by the G5 tape compare of `m37` after HO-A); tightened (the OR of ME.3's switch test was replaced by `KC_CHECK_EQ(w, std::string())` in Step 1, with HO-A in the branch). Commit `kc: plan 3 ME.10 mve as-built note`. **After this task is reviewed and committed the controller can merge `s4-mve` (HO-M, after `mvk` and `mva`).**
