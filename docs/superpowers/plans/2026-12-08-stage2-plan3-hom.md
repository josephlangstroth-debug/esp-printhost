# Stage 2 Plan 3, hom track (homing, probing, QUERY_ENDSTOPS, ProbePointsHelper, ManualProbe, ProbeModel)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build homing, probing and `QUERY_ENDSTOPS`: `PrinterHoming`, `Homing`, `HomingMove`, the probe family, `ProbePointsHelper`, `ManualProbe` and the core side of the probe seam.

**Architecture:** Pure bodies (status, params, `ProbeModel`) first, then session and homing arithmetic against fakes, then program-level tests through `P4Run` once HO-M and HO-B are in; the A-set is the two small status bodies of the S record.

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

## Track hom (PrinterHoming, QueryEndstops, the probe family, ManualProbe status, ProbeModel)

Branch `s4-hom`, worktree `/home/joseph/klipper-esp32-full/wt-s4-hom` (contract 2.1), forked at HO-0. Delivers `Homing`, `HomingMove`, `G28` and the home hooks of `CartKinematics` (`homing.py` 13-290, `cartesian.py` 79-98), `QueryEndstops`, the runtime of `ProbeEndstopWrapper`, `HomingViaProbeHelper`, `ProbeSessionHelper`, `PrinterProbe` (status exact by G6, D31) and its commands, `ProbePointsHelper`, `ManualProbe` (status, `verify_no_manual_probe`) and `ProbeModel` (D5, D27). Of the plan 3 shells (contract 7.1) it retires 13 sites (homing 1, query_endstops 2, probe 10) and renumbers 5 to plan 4 (`PROBE_CALIBRATE`, the four `manual_probe` commands).
A-set (milestone A): H.1 only (`QueryEndstops::get_status`, `ManualProbe::get_status`); **after H.1 is reviewed and committed the controller can merge the A-set.** The rest, H.2 to H.15, is the second merge before HO-C; H.2 (`PrinterProbe::get_status`, a pure body, D15/D31) comes first so it exists before the first G6 verdict.
Waits for: H.1 to H.12 need no hand-off (fakes only), except two tests that need HO-A: H.8 test 4 (wrt's `ConfigFileObject::set`) and H.12 test 6 (gcm's `gcode:command_error` and `homing:home_rails_end` handlers, which the real toolhead of `hm_probe_cfg()` registers before the probe's: `gcode_move.cpp:53, 56`); before the HO-A sync reaches `s4-hom` they fail with their stub texts (track conventions), and H.8 and H.12 are closed only after the controller's rerun on that sync. H.13 and H.14 run programs through `P4Run` and need HO-M (`ToolHeadImpl::drip_move`, `set_position`, `move`, `CartKinematics::set_position`, `get_status`) and HO-B (endstop and trsync bodies, the S writer): hom receives HO-A, HO-M and HO-B from the controller (contract 2.2, Changes 68) and H.13 starts only after the HO-B merge. Hands `ProbePointsHelper::set_finalize_callback`, `start_probe` and `ProbeModel` to `msh` at HO-C (contract 2.2).
Gate that closes it: the `p4hom_` group (69 tests), `paths` and `old` of G5 and G6 on the branch, then HO-C and milestone C on the merged tree (H.15).

Track conventions (every task). Cluster jobs only (the owner's rule: every compile, test and reference run goes to the jogelab cluster over all capable nodes, never to the 2-core laptop); the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash` self-tests that compile nothing and text filters (`sed`, `awk`, `sort`, `wc`; write `command grep`, plain `grep` only inside run strings); never python (not even `python3 --version`), cmake, ninja, a compiler or a test executable. Run from `/home/joseph/klipper-esp32-full/wt-s4-hom`. Shorthands, written out literally: `JT` = `host/tools/jogelab-test.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000` (musl: every build and unit run); `JV` = `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000` (glibc, sees `/shared`: only the whole-executable count of `kc_p1_tests` in H.15 step 1, whose two W1 replay tests read a reference that is a link into `/shared`); `UT <n> <filter>` = `JW JT --name s2-p4-hom-ut --target kc_p4_tests --run './kc_p4_tests <filter>'`; `UP <n> <filter>` = the same with `kc_p3_tests` and the name `s2-p4-hom-ut` (plan 2 regressions); `KG <args>` = `GATE_PREFIX=s2-p4-hom- bash host/tools/kc_gate.sh --track p4 <args>`. Job names are `s2-p4-hom-<what>` (a measurement that is no part of a gate: `s2-p4-hom-meas-<what>`). A C++ run passes when its last line is `<k> passed, 0 failed, 0 skipped` with k the number of tests the step names (the registry filter is a SUBSTRING match and every name holds `p4hom_` once, at position 0, so every run below uses the filter `p4hom_` and its k is the cumulative count of this track: H.1 3, H.2 7, H.3 10, H.4 13, H.5 18, H.6 24, H.7 27, H.8 32, H.9 35, H.10 40, H.11 48, H.12 54, H.13 63, H.14 69; exit 77 is a failure); a red run ends with a failed count above 0 and, for a body that is still a T0.7 stub, the text `<Class.method>: plan 3`. The two HO-A tests (`p4hom_cmd_z_offset_apply_probe` of H.8, `p4hom_probe_helper_home_rails_and_error_reset` of H.12) fail before the HO-A sync reaches `s4-hom`, with the texts `ConfigFileObject.save_config_pending: plan 3` (the first T0.7 stub of `configfile` the test reaches; `ConfigFileObject.set` comes after it) and `GCodeMove._handle_home_rails_end: plan 3`; a `UT <n> p4hom_` run from H.8 Step 4 to H.12 Step 4 taken before that sync ends with m fewer passed and m more failed than the counts its step lists (H.8 Step 4: `31 passed, 1 failed, 0 skipped`; H.12 Step 4: `52 passed, 2 failed, 0 skipped`), m the number of those two tests that the step counts as passed and the extra failures exactly those names with those texts; after the sync the controller reruns the last `UT <n> p4hom_` of the track and it ends with the listed k and 0 failed (H.8 and H.12 are closed only then; H.13 starts after HO-B, so HO-A is in by then). No Python run is planned (it would pass only with last line exactly `OK`, any skipped a failure). Run strings hold no single quote (inner quotes are double). Test files: `#include "../kctest.h"`, `#include "hom_testenv.h"`, `using namespace ph::kc;`, every helper in an anonymous namespace (contract 3.7), every helper name prefixed `Hm`, `hm_` or `kHm`; every free function and every constant of `hom_testenv.h` is `inline` (constants `inline constexpr const char*` or `inline const std::string`), since all 14 `test_hom_*.cpp` files include it and an unused non-inline function is a `-Wunused-function` error under `-Werror`; `KC_CHECK_EQ` binds its first argument with `auto&&`, so bind a returned vector to a local first. A task that retires a shell edits only the lines of the plan 2 test that pin it (contract 3.8). Command errors (D9): `ph::kc::CommandError` and `ph::gc::CommandError` are two unrelated C++ types (the first derives `KcError`, the second `std::runtime_error`) that stand for the one Python `command_error`; EVERY site that Python writes as `except self.printer.command_error` (probe.py:318-322, homing.py:100-117, 146-152, 255-268, 282-287) catches both types with one shared body, takes the text from either (`what()` of the first, `text()` of the second) and rethrows `ph::kc::CommandError` with the same text; a handler that catches only one type is a defect. The shared body is the one helper `std::optional<std::string> command_error_text(const std::exception_ptr&)` of `homing_impl.h` (H.6): the text of either type, `std::nullopt` for any other exception; every site writes `catch (const std::exception&) { const std::optional<std::string> t = command_error_text(std::current_exception()); if (!t) throw; ... }`, so the pair of catch blocks is written once. Rule 6 words never appear in a new file, comments included (write "real" for a Python float; no `dynamic_cast`). New C++ files start with `// SPDX-License-Identifier: GPL-3.0-only`; no personal name, LAN address or Wi-Fi name in any file (rule 7); no RatOS text. Every commit step is preceded by `bash host/tools/kc_check_paths.sh` (text only; its last line must start `kc_check_paths: ok`). Commits: `git commit -m "kc: plan 3 H.<n> <title>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed. Code in a step is the test or the exact command; test lines marked `/* ... */` are filled in by the implementer from the description beside them.

### Task H.1: Test environment and the two A-set status bodies (A-SET COMPLETE: the controller can merge `s4-hom` after this task)

**Files:**
- Create: `host/test/kc/p4/hom_testenv.h`, `host/test/kc/p4/test_hom_status.cpp`
- Modify: `host/src/kc/motion/query_endstops_impl.h`, `host/src/kc/motion/query_endstops.cpp`, `host/src/kc/motion/manual_probe_impl.h`, `host/src/kc/motion/manual_probe.cpp`

**Interfaces:**
- Consumes: contract 4.1, 4.2 (the two bodies and their shapes), 3.5, 3.7; `TestHostEnv` of `p4_testenv.h`; the model `host/test/kc/p3/motion_testenv.h` (copied, never included); K/extras/query_endstops.py:22-23, K/extras/manual_probe.py:54-61.
- Produces: `hom_testenv.h` (anonymous namespace): `kHmMcu` (`[mcu]\nserial: /dev/null\n`, the whole config of a rig that needs only an MCU); `kHmBare` (the text of `host/test/kc/configs/bare1.kcfg`, comments dropped, in a raw string; it ALREADY holds its own `[mcu]` section (third section, a `serial:` line), so it is a complete config on its own: no rig, no `P4Run` and no helper ever prefixes it with `kHmMcu`, since the config reader reports `DuplicateSection` for a second `[mcu]`; `hm_probe_cfg()`, `hm_hmax_cfg()` and every `P4Run` use it as it stands); `kHmProbe` (the `[probe]` section of contract 6.1: pin `^PA3`, `x_offset -20`, `y_offset -10`, `z_offset 1.5`, `speed 5`, `lift_speed 20`, `samples 1`); `kHmStepperZProbe` (`kStepperZ` of `motion_testenv.h` with `endstop_pin: probe:z_virtual_endstop`, no `position_endstop`, `position_min: -5`); `hm_probe_cfg(const std::string& probe_extra = "")` (`kHmBare` with exactly the `bare_probe` differences of 6.1, `probe_extra` appended to `[probe]`); `hm_hmax_cfg()` (the `bare_hmax` differences of 6.1); `HmFixture` (the `MotionFixture` copy: the contract-mandated duplication of Changes 29, X-09; reviewers do not raise it); `HmRig(const std::string& cfg, const ProbeModel* model = nullptr, bool debuginput = true)` (the fixture with every section of `cfg` loaded in file order, `StartArgs::probe_model = model` and `StartArgs::debuginput = debuginput`: the one seam that lets `check_no_movement` run its real body, H.13 and H.14; `r.load<T>(name)` = `load_object` then `lookup_as<T>`; a `cfg` with `[printer]` has the real `ToolHeadImpl`, otherwise `add_toolhead()` registers the fake; the constructor ends with `f.printer->gcode().registry().set_ready(true)` after the sections and the late hooks are loaded: every hom command is registered with `when_not_ready` false, so it lives only in the ready table, and `ph::gc::CommandRegistry::find` searches the active table, whose flag defaults to false, `ph/gcode_rt/registry.h:50-51, 72`); `hm_rows(r)` (the E rows of the rig as a `std::vector<std::string>`, `r.f.rows()`) and `hm_rows_since(r, n)` (the rows after the first n, as `delta()` of `motion_testenv.h`); `HmToolHead : ToolHead` (public `std::vector<double> pos{0,0,0,0}`, `std::string homed`, `double last_move_time`, `int lmt_calls`, `std::vector<std::pair<std::vector<std::optional<double>>, double>> manual_moves`; `get_position` returns `pos`; `get_status` a Dict with `homed_axes` = Str `homed`; `manual_move` records and applies the non-null entries to `pos`; `get_last_move_time` counts and returns `last_move_time`); `hm_cmd(r, line)` (`ph::gc::parse_line`, then a `ph::gc::GCodeCommand(cmd, origline, params, false, respond)` with respond = `printer.gcode().respond_raw`, then `reparse_extended()` when `!ph::gc::is_traditional_gcode(cmd)`: `parse_line` is only the traditional split and leaves a leading `=` on every value of an extended line (`PROBE_SPEED` would read `=2`), and `reparse_extended` is what the `_get_extended_params` wrapper of `gcode.py:139-140` does for every non-traditional command, so every extended test line needs it); `hm_run(r, line)` (the dispatch of contract 4.4 without the counted line: `registry().find`, the same `reparse_extended` when the entry is extended, the handler; its exception propagates; the two helpers agree on the parsed values); `hm_err(r, line)` and `hm_err_of(fn)` (the `what()` of the `std::exception` that `hm_run` or `fn` throws, `""` if none); `hm_k(r)` (K rows written since the rig was built, `// ` prefixes included). Every free function and constant of the header is `inline` (track conventions). In the sources: `QueryEndstops::get_status`, private `std::vector<std::pair<std::string, int64_t>> last_state_`; `ManualProbe::get_status`, private `StatusVal status_` built by `reset_status()`. 3 tests.

- [ ] **Step 1: Write the failing tests** in `test_hom_status.cpp`, then `hom_testenv.h`:
```cpp
KC_TEST(p4hom_query_endstops_status_empty_dict) {   // query_endstops.py:22-23; F3 4: last_query is {} until the first query
  HmRig r(kHmBare); auto qe = r.load<QueryEndstops>("query_endstops"); StatusVal s = qe->get_status(0.0);
  KC_CHECK_EQ(s.entries().size(), (size_t)1); KC_CHECK_EQ(s.entries()[0].first, std::string("last_query"));
  CHECK(s.find("last_query")->kind() == StatusVal::Kind::Dict); KC_CHECK_EQ(s.find("last_query")->entries().size(), (size_t)0);
}
KC_TEST(p4hom_manual_probe_status_keys_and_kinds) {   // manual_probe.py:54-61 reset_status; contract 4.2: a constant Dict
  HmRig r(kHmBare); auto mp = r.load<ManualProbe>("manual_probe"); StatusVal s = mp->get_status(0.0); std::vector<std::string> k; for (const auto& e : s.entries()) k.push_back(e.first);
  KC_CHECK_EQ(k, (std::vector<std::string>{"is_active", "z_position", "z_position_lower", "z_position_upper"}));
  CHECK(s.find("is_active")->kind() == StatusVal::Kind::Bool && !s.find("is_active")->as_bool());
  for (const char* n : {"z_position", "z_position_lower", "z_position_upper"}) CHECK(s.find(n)->kind() == StatusVal::Kind::None);
}
KC_TEST(p4hom_status_bodies_are_not_shells) {   // the S writer calls get_status on every object with has_get_status (contract 4.3)
  HmRig r(kHmBare); for (const char* n : {"query_endstops", "manual_probe"}) { ModulePtr m = r.f.printer->lookup_object(n); CHECK(m->has_get_status()); m->get_status(0.0); }
}
```
- [ ] **Step 2: Run.** `UT 1 p4hom_` builds and ends `0 passed, 3 failed, 0 skipped`; the failure text is `QueryEndstops.get_status: plan 3` or `ManualProbe.get_status: plan 3` (the `Module` default of T0.7).
- [ ] **Step 3: Implement** both overrides in the key order of the Python dict literals: `{last_query: Dict {name: Int}}` from `last_state_`; a copy of `status_` (Bool false, three `StatusVal::none()`).
- [ ] **Step 4: Run.** `UT 2 p4hom_` ends `3 passed, 0 failed, 0 skipped`; `UP 1 motion_` ends with no failed test.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.1 hom test environment, QueryEndstops and ManualProbe status".

### Task H.2: `PrinterProbe::get_status`, `get_offsets`, `calc_probe_z_average` (D31; first task of the second merge; no integration)

**Files:**
- Create: `host/test/kc/p4/test_hom_probe_status.cpp`
- Modify: `host/src/kc/motion/probe_impl.h`, `host/src/kc/motion/probe.cpp`

**Interfaces:**
- Consumes: contract 4.2 (the exact `probe` body, test name `p4hom_probe_get_status_keys_and_values`), D31; K/extras/probe.py:17-30, 65-68, 366-372, 562-577; F3 0.10, 5.1, 5.2; `hm_probe_cfg` (H.1); `py_sum` of `pynum.h`.
- Produces: public members of `ProbeCommandHelper`: `StatusVal last_state = StatusVal::boolean(false)`, `double last_z_result = 0.`, `get_status`; `PrinterProbe::get_status`, `get_offsets() const` (3 elements), `ProbeCommandHelper& cmd_helper()`; the free function `std::vector<double> calc_probe_z_average(const std::vector<std::vector<double>>& positions, const std::string& method = "average")`. 4 tests.

- [ ] **Step 1: Write the failing tests:**
```cpp
KC_TEST(p4hom_probe_get_status_keys_and_values) {   // probe.py:65-68; contract 4.2; F3 5.2 (S: "name":"probe","last_query":false,"last_z_result":{"f":..})
  HmRig r(hm_probe_cfg()); auto p = r.load<PrinterProbe>("probe"); StatusVal s = p->get_status(0.0); std::vector<std::string> k; for (const auto& e : s.entries()) k.push_back(e.first);
  KC_CHECK_EQ(k, (std::vector<std::string>{"name", "last_query", "last_z_result"})); KC_CHECK_EQ(s.find("name")->as_str(), std::string("probe"));
  CHECK(s.find("last_query")->kind() == StatusVal::Kind::Bool && !s.find("last_query")->as_bool());
  CHECK(s.find("last_z_result")->kind() == StatusVal::Kind::Float); KC_CHECK_BITS_EQ(s.find("last_z_result")->as_real(), 0.0);
  KC_CHECK_EQ(p->get_offsets(), (std::vector<double>{-20.0, -10.0, 1.5}));   // probe.py:366-372, 573-574; contract 6.1
  p->cmd_helper().last_state = StatusVal::integer(0); p->cmd_helper().last_z_result = -5.0; StatusVal t = p->get_status(0.0);   // F3 0.10, 5.1: file mode makes last_query the Int 0
  CHECK(t.find("last_query")->kind() == StatusVal::Kind::Int); KC_CHECK_BITS_EQ(t.find("last_z_result")->as_real(), -5.0);   // -0x1.4000000000000p+2
}
KC_TEST(p4hom_probe_get_status_is_the_registry_provider) { HmRig r(hm_probe_cfg()); ModulePtr m = r.f.printer->lookup_object("probe"); CHECK(m->has_get_status()); KC_CHECK_EQ(m->get_status(0.0).entries().size(), (size_t)3); }
KC_TEST(p4hom_calc_probe_z_average_mean) {   // probe.py:17-22: sum of the column divided by the count, for the three coordinates, x and y too
  std::vector<double> a = calc_probe_z_average({{1., 2., 3.}, {3., 4., 5.}, {5., 12., 10.}}); KC_CHECK_EQ(a, (std::vector<double>{3.0, 6.0, 6.0}));
}
KC_TEST(p4hom_calc_probe_z_average_median) {   // :24-30: stable sort by z; odd count: the middle element itself; even count: the mean of the two middle elements
  KC_CHECK_EQ(calc_probe_z_average({{0., 0., 9.}, {1., 1., 1.}, {2., 2., 4.}}, "median"), (std::vector<double>{2.0, 2.0, 4.0}));
  KC_CHECK_EQ(calc_probe_z_average({{0., 0., 9.}, {1., 1., 1.}, {2., 2., 4.}, {4., 6., 2.}}, "median"), (std::vector<double>{3.0, 4.0, 3.0}));   // sorted z 1, 2, 4, 9: the pair (4,6,2) and (2,2,4)
}
```
- [ ] **Step 2: Run.** `UT 3 p4hom_` ends `3 passed, 4 failed, 0 skipped` (the first red is a compile error naming a missing member; after the declarations the stub text is `PrinterProbe.get_status: plan 3`).
- [ ] **Step 3: Implement**: the members above (`PrinterProbe::get_status` delegates to the helper: Dict `name` Str, `last_query` a copy of `last_state`, `last_z_result` `StatusVal::real`); `calc_probe_z_average` with `py_sum` over each coordinate column divided by `double(positions.size())`, the median by `std::stable_sort` on index 2 (`middle = n / 2`; odd returns the element, even recurses with the slice `[middle-1, middle+1)` and `"average"`).
- [ ] **Step 4: Run.** `UT 4 p4hom_` ends `7 passed, 0 failed, 0 skipped`; `UP 2 motion_probe_` ends with no failed test.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.2 probe status, offsets and z average".

### Task H.3: `QueryEndstops` commands `QUERY_ENDSTOPS` and `M119` (no integration)

**Files:**
- Create: `host/test/kc/p4/test_hom_query_endstops.cpp`
- Modify: `host/src/kc/motion/query_endstops.cpp`, `host/src/kc/motion/query_endstops_impl.h`, `host/test/kc/p4/hom_testenv.h`

**Interfaces:**
- Consumes: contract 4.11 (`ToolHead::get_last_move_time`), 4.12 (`EndstopObject::query_endstop`, `as_endstop()`); K/extras/query_endstops.py:34-42; F3 0.10, 4 (the row is `respond_raw`, no `// `; the values are ints).
- Produces: `QueryEndstops::cmd_QUERY_ENDSTOPS(ph::gc::GCodeCommand&)` bound to both registrations (labels and help unchanged); in `hom_testenv.h` `HmEndstop : EndstopObject` (`HmEndstop(McuModel& mcu, int query_value = 0)`, public `query_value`, `std::vector<double> query_times`; `get_mcu` the given mcu; `query_endstop(t)` records `t` and returns `query_value`; `home_start(print_time, ...)` records the print time in public `double last_start_time` and returns `make_completion()`, a public `std::function<std::shared_ptr<Completion>()>` (empty: `KcError("HmEndstop: no completion source")`; `HmHomeRig` of H.13 fills it from `printer.reactor().completion()`); `home_wait(t)` calls the public `std::function<double(double)> on_home_wait` when it is set and otherwise returns `t` (the file-mode body, contract 4.12), so a test scripts a trigger time, a zero or a thrown command error; `get_steppers` returns the public `std::vector<McuStepper*> steppers` (empty by default; `homing.py:55-66` takes a `max` over this list, so a test that runs a homing move through it fills it from a real rail); the other pure functions return empty values). Retires `query_endstops.cpp:25, 27`. 3 tests.

- [ ] **Step 1: Write the failing tests** (rig: `HmRig r(kHmMcu); auto th = r.add_toolhead(); th->last_move_time = 1.5; auto qe = r.load<QueryEndstops>("query_endstops");` and `auto ex = std::make_shared<HmEndstop>(r.f.mcu())`, likewise `ey`, `ez`, registered with `qe->register_endstop(ex, "x")` and so on):
```cpp
KC_TEST(p4hom_query_endstops_cmd_open_text_and_ints) {   // :34-42; F3 0.10 PR/f3h1: K row "x:open y:open z:open", S last_query {"x":0,"y":0,"z":0}
  /* rig */ hm_run(r, "QUERY_ENDSTOPS"); KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"x:open y:open z:open"}));
  const StatusVal lq = *qe->get_status(0.0).find("last_query"); KC_CHECK_EQ(lq.entries().size(), (size_t)3); KC_CHECK_EQ(lq.entries()[0].first, std::string("x")); KC_CHECK_EQ(lq.entries()[2].first, std::string("z"));
  for (const auto& e : lq.entries()) { CHECK(e.second.kind() == StatusVal::Kind::Int); KC_CHECK_EQ(e.second.as_int(), (int64_t)0); }
  KC_CHECK_EQ(th->lmt_calls, 1); for (auto* e : {ex.get(), ey.get(), ez.get()}) { KC_CHECK_EQ(e->query_times.size(), (size_t)1); KC_CHECK_BITS_EQ(e->query_times[0], 1.5); }   // :36-38: one print time, registration order
}
KC_TEST(p4hom_query_endstops_cmd_triggered_text) {   // :40-41: ["open", "TRIGGERED"][not not t]: any non-zero value
  /* rig */ ey->query_value = 1; ez->query_value = 7; hm_run(r, "M119"); KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"x:open y:TRIGGERED z:TRIGGERED"}));
  KC_CHECK_EQ(qe->get_status(0.0).find("last_query")->entries()[2].second.as_int(), (int64_t)7);
}
KC_TEST(p4hom_query_endstops_m119_is_the_same_entry) {   // :17-18: one handler and owner for both names, help only on QUERY_ENDSTOPS; the owner is read from the two gcode_cmd E rows (ph::gc::Entry holds only fn, extended and help)
  HmRig r(kHmMcu); r.add_toolhead(); size_t n0 = hm_rows(r).size(); r.load<QueryEndstops>("query_endstops"); const auto& reg = r.f.printer->gcode().registry();
  CHECK(reg.find("M119") != nullptr && reg.find("QUERY_ENDSTOPS") != nullptr); CHECK(reg.find("QUERY_ENDSTOPS")->help.has_value() && !reg.find("M119")->help.has_value());
  std::vector<std::string> g; for (const std::string& row : hm_rows_since(r, n0)) if (row.find("\"ev\":\"gcode_cmd\"") != std::string::npos) g.push_back(row);
  KC_CHECK_EQ(g.size(), (size_t)2); for (size_t i = 0; i < g.size() && i < 2; i++) CHECK(g[i].find(std::string("\"op\":\"register\",\"cmd\":\"") + (i == 0 ? "QUERY_ENDSTOPS" : "M119") + "\",\"owner\":\"" + lbl::QueryEndstopsCmdQUERYENDSTOPS + "\"") != std::string::npos);
}
```
- [ ] **Step 2: Run.** `UT 5 p4hom_` ends `8 passed, 2 failed, 0 skipped` (shell text `QueryEndstops.cmd_QUERY_ENDSTOPS: plan 3`; the third test pins the plan 2 registrations, which `HmRig`'s `set_ready(true)` makes visible to `find`, and passes at once).
- [ ] **Step 3: Implement** `cmd_QUERY_ENDSTOPS`: `print_time = lookup_as<ToolHead>("toolhead")->get_last_move_time()`, `last_state_` from `as_endstop()->query_endstop(print_time)` per `(endstop, name)` (a null `as_endstop()` is a `KcError`), the message joined by single spaces, `gcmd.respond_raw`, `Step::done()`; the constructor binds both registrations to it.
- [ ] **Step 4: Run.** `UT 6 p4hom_` ends `10 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.3 QUERY_ENDSTOPS and M119".

### Task H.4: `ProbeModel`, the core side of the probe seam (PC only; no integration)

**Files:**
- Create: `host/test/kc/p4/test_hom_probe_model.cpp`
- Modify: `host/src/kc/run/probe_model.cpp` (the T0.7 stub; `host/include/ph/kc/probe_model.h` is read, not edited: its declaration is complete)

**Interfaces:**
- Consumes: contract 4.14 (`SurfaceSpec`, `ProbeModel`, `make_probe_model`), 5.4 (the four formulas, `splitmix64`, `bits`, D27), 3.6 (`ph_kc_runpc`, built with `-ffp-contract=off`); `host/test/kc/vectors/surface.vec` (T0.4), read as `kct::vector_dir() + "/surface.vec"`.
- Produces: `make_probe_model(const SurfaceSpec&)` returning a private model class per family; `splitmix64` and the bit helper stay file-local. 3 tests.

- [ ] **Step 1: Write the failing tests** (`#include <ph/kc/probe_model.h>`, `<fstream>`, `<sstream>`, `<cstdlib>`):
```cpp
KC_TEST(p4hom_probe_model_closed_forms) {   // 5.4: flat z = a; plane (a + b * x) + c * y; bowl a + b * (dx * dx + dy * dy); noise with amp 0 is the plane
  SurfaceSpec f; f.family = SurfaceSpec::Family::Flat; f.a = -5.0; KC_CHECK_BITS_EQ(make_probe_model(f)->z(12.5, 99.0), -5.0);
  SurfaceSpec p; p.family = SurfaceSpec::Family::Plane; p.a = 1.0; p.b = 0.5; p.c = 0.25; KC_CHECK_BITS_EQ(make_probe_model(p)->z(2.0, 4.0), 3.0);   // (1 + 1) + 1
  SurfaceSpec b; b.family = SurfaceSpec::Family::Bowl; b.a = 1.0; b.b = 2.0; b.cx = 1.0; b.cy = 1.0; KC_CHECK_BITS_EQ(make_probe_model(b)->z(3.0, 2.0), 11.0);   // 1 + 2 * (4 + 1)
  SurfaceSpec n = p; n.family = SurfaceSpec::Family::Noise; n.amp = 0.0; n.seed = 12345; KC_CHECK_BITS_EQ(make_probe_model(n)->z(2.0, 4.0), 3.0);
}
KC_TEST(p4hom_probe_model_noise_range_and_determinism) {   // u = double(h >> 11) * 0x1p-52 - 1.0 lies in [-1, 1): |z - plane| <= amp, same bits on every call
  SurfaceSpec n; n.family = SurfaceSpec::Family::Noise; n.amp = 0.5; n.seed = 7; auto m1 = make_probe_model(n); auto m2 = make_probe_model(n); bool varies = false; double first = m1->z(0.0, 0.0);
  for (int i = 0; i < 40; i++) for (int j = 0; j < 25; j++) { double x = i * 5.0, y = j * 8.0, z = m1->z(x, y); CHECK(z >= -0.5 && z < 0.5); KC_CHECK_BITS_EQ(z, m2->z(x, y)); if (z != first) varies = true; }
  CHECK(varies);
}
KC_TEST(p4hom_probe_model_vectors) {   // 5.4: every line of surface.vec (surface.py --vectors, noble sandbox) is recomputed bit for bit
  std::ifstream in(kct::vector_dir() + "/surface.vec"); CHECK(in.good()); std::string line; int n = 0;
  while (std::getline(in, line)) { std::istringstream ls(line); std::vector<std::string> t; std::string w; while (ls >> w) t.push_back(w);
    SurfaceSpec s = hm_spec_from_tokens(t);   // t[0] family, then its parameters in the order of 5.4 (flat a; plane a b c; bowl a b cx cy; noise a b c amp seed with a decimal seed), then x, y, z as hex real text
    double x = std::strtod(t[t.size() - 3].c_str(), nullptr), y = std::strtod(t[t.size() - 2].c_str(), nullptr); KC_CHECK_BITS_EQ(make_probe_model(s)->z(x, y), std::strtod(t.back().c_str(), nullptr)); n++; }
  KC_CHECK_EQ(n, 200);
}
```
`hm_spec_from_tokens` is a helper of this file; the first act of the step is `command head -n 3 host/test/kc/vectors/surface.vec` on the laptop to read the real token layout. If it differs from the comment above the task stops and reports a contract 5.4 defect; it never guesses.
- [ ] **Step 2: Run.** `UT 7 p4hom_` ends `10 passed, 3 failed, 0 skipped` (the stub throws `NotPortedError` or returns null).
- [ ] **Step 3: Implement** `make_probe_model`: four small final classes over `SurfaceSpec`; the formulas written left to right with `+ - *` only, exactly as 5.4 (no fused form, no libm); bits by `std::memcpy`; `splitmix64(v)`: `v += 0x9E3779B97F4A7C15ULL; z = v; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL; z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL; return z ^ (z >> 31)`; `h = splitmix64(splitmix64(bits(x) ^ seed) ^ bits(y))`; `u = double(h >> 11) * 0x1p-52 - 1.0`.
- [ ] **Step 4: Run.** `UT 8 p4hom_` ends `13 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.4 ProbeModel families and vectors".

### Task H.5: `get_probe_params` and the probe session state (no integration)

**Files:**
- Create: `host/test/kc/p4/test_hom_probe_session.cpp`
- Modify: `host/src/kc/motion/probe_impl.h`, `host/src/kc/motion/probe_session.cpp`, `host/src/kc/motion/probe.cpp`, `host/test/kc/p3/test_motion_probe.cpp`

**Interfaces:**
- Consumes: contract 4.4 (D9: the dispatch loop treats `ph::gc::CommandError` and `ph::kc::CommandError`, two unrelated C++ types, as the one Python command error; every `except command_error` site of this track catches both, see the track conventions), 4.17; K/extras/probe.py:232-309, 264-289, 268-273, 562-577; F3 0.11, 5.2; `get_float_or(name, dflt, minval, maxval, above)` and `get_int_or` of `ph::gc::GCodeCommand`.
- Produces: `struct ProbeParams { double probe_speed, lift_speed; int samples; double sample_retract_dist, samples_tolerance; int samples_tolerance_retries; std::string samples_result; }`; `ProbeSessionHelper::get_probe_params(const ph::gc::GCodeCommand* gcmd = nullptr)` (null = a command with no parameters, `create_gcode_command("", "", {})`), `start_probe_session(gcmd)` (returns `ProbeSessionHelper&`), `end_probe_session()`, `pull_probed_results()`, `multi_probe_pending() const`, `results() const`, `push_result_for_test(std::vector<double>)` (a testing seam of the private header, contract Changes 48), the real `_handle_command_error`; `PrinterProbe::get_probe_params`, `start_probe_session`, `ProbeSessionHelper& session()`; `ProbeEndstopWrapper::multi_probe_begin()` and `multi_probe_end()` (`probe.py:538-546`, called by `start_probe_session` and `end_probe_session`, `:280, 289`) with `enum class Multi { Off, First, On }` and the private `Multi multi_ = Multi::Off`: both return at once when `stow_on_each_sample_`; otherwise `multi_probe_begin` sets `multi_ = Multi::First` and `multi_probe_end` calls the private `_raise_probe()` and then sets `multi_ = Multi::Off`, where `_raise_probe` is declared here with the body `throw NotPortedError("ProbeEndstopWrapper._raise_probe", 3);` until H.12 gives it its body; the real `gcode:command_error` handler of `HomingViaProbeHelper` (`probe.py:217-222`) with its private `bool multi_probe_pending_ = false`: `if (multi_probe_pending_) { multi_probe_pending_ = false; try { mcu_probe_->multi_probe_end(); } catch (const std::exception&) {} }`. That handler is registered before `ProbeSessionHelper`'s (the helper is a member built in the initializer list) and an exception stops the handlers after it (`events.cpp` `EventBus::send`), so the session handler runs only once this one is real (H.5 test 4 and H.7 test 2 need both). Retires `probe.cpp:100, 125`; deletes the `gcode:command_error` check of the plan 2 test (`test_motion_probe.cpp:99`, contract 3.8). 5 tests.

- [ ] **Step 1: Write the failing tests** (tests 1-3 and 5: `HmRig r(hm_probe_cfg()); auto p = r.load<PrinterProbe>("probe");`; test 4 builds its own rig without `[printer]`, so no real `GCodeMove` registers a plan 3 `gcode:command_error` shell before the probe's, `gcode_move.cpp:53`):
```cpp
KC_TEST(p4hom_probe_params_defaults_and_overrides) {   // :290-309 over :251-261; contract 6.1 bare_probe (speed 5, lift_speed 20, samples 1); defaults sample_retract_dist 2., tolerance 0.100, retries 0, "average"
  ProbeParams q = p->get_probe_params(); KC_CHECK_BITS_EQ(q.probe_speed, 5.0); KC_CHECK_BITS_EQ(q.lift_speed, 20.0); KC_CHECK_EQ(q.samples, 1); KC_CHECK_BITS_EQ(q.sample_retract_dist, 2.0);
  KC_CHECK_BITS_EQ(q.samples_tolerance, 0.100); KC_CHECK_EQ(q.samples_tolerance_retries, 0); KC_CHECK_EQ(q.samples_result, std::string("average"));
  auto g = hm_cmd(r, "PROBE PROBE_SPEED=2 LIFT_SPEED=7 SAMPLES=3 SAMPLE_RETRACT_DIST=1.5 SAMPLES_TOLERANCE=0 SAMPLES_TOLERANCE_RETRIES=2 SAMPLES_RESULT=median"); ProbeParams o = p->get_probe_params(&g);
  KC_CHECK_BITS_EQ(o.probe_speed, 2.0); KC_CHECK_BITS_EQ(o.lift_speed, 7.0); KC_CHECK_EQ(o.samples, 3); KC_CHECK_BITS_EQ(o.sample_retract_dist, 1.5); KC_CHECK_BITS_EQ(o.samples_tolerance, 0.0); KC_CHECK_EQ(o.samples_tolerance_retries, 2); KC_CHECK_EQ(o.samples_result, std::string("median"));
}
KC_TEST(p4hom_probe_params_error_texts) {   // F3 0.11 (PR/f3e1, f3e2): a real bound prints "above 0.0", an int bound prints "minimum of 1"; the other two bounds by the same rule
  auto text = [&](const char* line) { auto g = hm_cmd(r, line); try { p->get_probe_params(&g); } catch (const ph::gc::CommandError& e) { return std::string(e.text()); } return std::string(); };
  KC_CHECK_EQ(text("PROBE PROBE_SPEED=0"), std::string("Error on 'PROBE PROBE_SPEED=0': PROBE_SPEED must be above 0.0"));
  KC_CHECK_EQ(text("PROBE_ACCURACY SAMPLES=0"), std::string("Error on 'PROBE_ACCURACY SAMPLES=0': SAMPLES must have minimum of 1"));
  KC_CHECK_EQ(text("PROBE SAMPLES_TOLERANCE=-1"), std::string("Error on 'PROBE SAMPLES_TOLERANCE=-1': SAMPLES_TOLERANCE must have minimum of 0.0"));
  KC_CHECK_EQ(text("PROBE SAMPLES_TOLERANCE_RETRIES=-1"), std::string("Error on 'PROBE SAMPLES_TOLERANCE_RETRIES=-1': SAMPLES_TOLERANCE_RETRIES must have minimum of 0"));
}
KC_TEST(p4hom_probe_session_state_machine) {   // :264-266, 277-289, 360-363
  auto& s = p->session(); auto g = hm_cmd(r, "PROBE"); const std::string bad = "Internal probe error - start/end probe session mismatch"; CHECK(!s.multi_probe_pending());
  s.start_probe_session(g); CHECK(s.multi_probe_pending()); KC_CHECK_EQ(hm_err_of([&] { p->start_probe_session(g); }), bad);
  s.push_result_for_test({1., 2., 3.}); auto got = s.pull_probed_results(); KC_CHECK_EQ(got.size(), (size_t)1); KC_CHECK_EQ(s.results().size(), (size_t)0);   // pull empties the list
  s.end_probe_session(); CHECK(!s.multi_probe_pending()); KC_CHECK_EQ(hm_err_of([&] { s.end_probe_session(); }), bad);
}
KC_TEST(p4hom_probe_session_command_error_event_ends_session) {   // :268-273: the gcode:command_error handler ends a pending session silently; nothing without one
  HmRig r(std::string(kHmMcu) + kHmProbe + kHmStepperZProbe); r.add_toolhead(); auto p = r.load<PrinterProbe>("probe");   // no [printer]: only the two probe handlers listen
  auto& s = p->session(); auto g = hm_cmd(r, "PROBE"); r.f.printer->send_event("gcode:command_error"); CHECK(!s.multi_probe_pending());
  s.start_probe_session(g); r.f.printer->send_event("gcode:command_error"); CHECK(!s.multi_probe_pending());
}
KC_TEST(p4hom_probe_printer_probe_delegates) {   // :568-577: get_probe_params and start_probe_session of PrinterProbe are the session helper's
  auto g = hm_cmd(r, "PROBE SAMPLES=4"); KC_CHECK_EQ(p->get_probe_params(&g).samples, 4); p->start_probe_session(g); CHECK(p->session().multi_probe_pending());
}
```
- [ ] **Step 2: Run.** `UT 9 p4hom_` ends `13 passed, 5 failed, 0 skipped` (the first red is a compile error naming `ProbeParams`).
- [ ] **Step 3: Implement** `get_probe_params` with `get_float_or(NAME, dflt, {}, {}, 0.0)` for the speeds and the retract distance, `get_float_or("SAMPLES_TOLERANCE", dflt, 0.0)`, `get_int_or("SAMPLES", dflt, 1)`, `get_int_or("SAMPLES_TOLERANCE_RETRIES", dflt, 0)`, `get_opt("SAMPLES_RESULT")` else the default, in the Python order; the session methods and the handler (it catches `std::exception` around `end_probe_session` and swallows it, as the Python bare except; no `catch (...)`); `multi_probe_begin`, `multi_probe_end`, the `_raise_probe` stub and the `HomingViaProbeHelper` command-error handler as Produces says (the same `std::exception` catch). In `host/test/kc/p3/test_motion_probe.cpp` delete line 99 (the `gcode:command_error` check: both handlers are real now and print nothing); lines 96 and 98 are H.12's.
- [ ] **Step 4: Run.** `UT 10 p4hom_` ends `18 passed, 0 failed, 0 skipped`; `UP 3 motion_probe_` ends with no failed test.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.5 probe params and session state".

### Task H.6: `ProbeSessionHelper::_probe`, `run_probe` and the S1 seam (no integration; the probing move goes through a hook)

**Files:**
- Create: `host/test/kc/p4/test_hom_run_probe.cpp`
- Modify: `host/src/kc/motion/probe_impl.h`, `host/src/kc/motion/probe_session.cpp`, `host/src/kc/motion/probe.cpp`, `host/src/kc/motion/homing_impl.h`, `host/test/kc/p4/hom_testenv.h`

**Interfaces:**
- Consumes: contract 4.14 (seam point S1: what is skipped), 4.10 (`probe:update_results` object is `const std::vector<double>*`), 4.3 (`Printer::start_args().probe_model`), 5.4 (`surface.py` replaces the whole method); K/extras/probe.py:10-14, 310-359; F3 5.1, 5.2; H.2, H.5.
- Produces: `ProbeSessionHelper::run_probe(const ph::gc::GCodeCommand&)` and private `_probe(speed)`; `using ProbingFn = std::function<std::vector<double>(const std::vector<double>& pos, double speed)>; void set_probing_hook(ProbingFn)` (when set `_probe` calls it instead of `mcu_probe_->probing_move`); the constant `HINT_TIMEOUT`; `ProbeEndstopWrapper::probing_move(const std::vector<double>& pos, double speed)` returning `std::vector<double>`, declared with the body `throw NotPortedError("ProbeEndstopWrapper.probing_move", 3);` (H.12 makes it forward); in `homing_impl.h` the free helper `std::optional<std::string> command_error_text(const std::exception_ptr&)` of the track conventions (it rethrows the pointer and returns `what()` of a `ph::kc::CommandError`, `text()` of a `ph::gc::CommandError`, and `std::nullopt` from a last `catch (const std::exception&)`; no `catch (...)`; `_probe` is its first site, H.11, H.13 and H.14 use it too); in `hom_testenv.h` `HmProbeRig(const ProbeModel* model = nullptr, const std::string& probe_extra = "", const std::string& extra_sections = "")` (`HmRig` over `kHmMcu + kHmProbe + probe_extra + kHmStepperZProbe + extra_sections`: `probe_extra` is appended to `[probe]`, `extra_sections` after `[stepper_z]`; H.10 passes `extra_sections`, H.12 passes `probe_extra`; the fake toolhead with `homed = "xyz"` and `pos = {100,100,0,0}`, `p` = the `PrinterProbe`, `s` = its session, `g` = `hm_cmd(..., "PROBE")`, `calls` (the `(pos, speed)` of each hook call), `script` (a queue of epos vectors; the hook pops one per call, throws `KcError("script empty")` when it is exhausted, and after popping sets `th->pos = epos` (all four elements): that is `homing_move`'s `toolhead.set_position(haltpos)` at `homing.py:131, 143`, and `PROBE_ACCURACY` takes each lift from `toolhead.get_position()`, `probe.py:136-139`), `void epos(double z)` = push `{100,100,z,0}`, `begin()` = `s.start_probe_session(g)`), and `hm_k_contains(r, text)` (a K row equals `text`). The seam branch is FIRST in `run_probe`, before the session check and `get_probe_params`. 6 tests.

- [ ] **Step 1: Write the failing tests** (every body starts `HmProbeRig r;`; `/* ... */` as described):
```cpp
KC_TEST(p4hom_run_probe_session_and_homed_checks) {   // :311-314, 332-333; F3 0.11: both checks come before anything moves
  KC_CHECK_EQ(hm_err_of([&] { r.s.run_probe(r.g); }), std::string("Internal probe error - start/end probe session mismatch")); r.begin(); r.th->homed = "xy";
  KC_CHECK_EQ(hm_err_of([&] { r.s.run_probe(r.g); }), std::string("Must home before probe")); KC_CHECK_EQ(r.calls.size(), (size_t)0); KC_CHECK_EQ(hm_k(r).size(), (size_t)0);
}
KC_TEST(p4hom_probe_single_sample_row_event_result) {   // :315-330; F3 5.1 "probe at 100.000,100.000 is z=-5.000000"; z_position = position_min = -5, speed 5
  r.epos(-5.0); r.begin(); const std::vector<double>* seen = nullptr; r.f.printer->register_event_handler("probe:update_results", "<anon>", [&](const EventArgs& a) { seen = static_cast<const std::vector<double>*>(a.object); });
  r.s.run_probe(r.g); KC_CHECK_EQ(r.calls.size(), (size_t)1); KC_CHECK_BITS_EQ(r.calls[0].first[2], -5.0); KC_CHECK_BITS_EQ(r.calls[0].second, 5.0); CHECK(seen != nullptr && seen->size() == 4);
  KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"// probe at 100.000,100.000 is z=-5.000000"})); KC_CHECK_EQ(r.s.results().size(), (size_t)1); KC_CHECK_EQ(r.s.results()[0].size(), (size_t)3); KC_CHECK_BITS_EQ(r.s.results()[0][2], -5.0);
}
KC_TEST(p4hom_probe_samples_median_and_retract_moves) {   // :341-359: between samples manual_move(probexy + [pos[2] + retract], lift_speed), none after the last; values exact in binary
  for (double z : {-5.0, -4.75, -5.25}) r.epos(z); r.g = hm_cmd(r, "PROBE SAMPLES=3 SAMPLES_RESULT=median SAMPLES_TOLERANCE=0.5"); r.begin(); r.s.run_probe(r.g);
  KC_CHECK_EQ(r.th->manual_moves.size(), (size_t)2); KC_CHECK_EQ(r.th->manual_moves[0].first.size(), (size_t)3); KC_CHECK_BITS_EQ(*r.th->manual_moves[0].first[0], 100.0);
  KC_CHECK_BITS_EQ(*r.th->manual_moves[0].first[2], -3.0); KC_CHECK_BITS_EQ(*r.th->manual_moves[1].first[2], -2.75); KC_CHECK_BITS_EQ(r.th->manual_moves[0].second, 20.0); KC_CHECK_BITS_EQ(r.s.results()[0][2], -5.0);
}
KC_TEST(p4hom_probe_samples_exceed_tolerance_and_retry) {   // :344-353; the texts of F3 5.2
  r.epos(-5.0); r.epos(-4.75); r.g = hm_cmd(r, "PROBE SAMPLES=2"); r.begin(); KC_CHECK_EQ(hm_err_of([&] { r.s.run_probe(r.g); }), std::string("Probe samples exceed samples_tolerance"));   // default tolerance 0.100, retries 0
  HmProbeRig r2; for (double z : {-5.0, -4.75, -5.0, -5.0}) r2.epos(z); r2.g = hm_cmd(r2, "PROBE SAMPLES=2 SAMPLES_TOLERANCE_RETRIES=1"); r2.begin(); r2.s.run_probe(r2.g);   // the first pair differs: one retry, then two equal samples
  KC_CHECK_EQ(r2.calls.size(), (size_t)4); CHECK(hm_k_contains(r2, "// Probe samples exceed tolerance. Retrying...")); KC_CHECK_BITS_EQ(r2.s.results()[0][2], -5.0);
}
KC_TEST(p4hom_probe_timeout_hint_appended) {   // :318-322: a failure whose text holds "Timeout during endstop homing" gets HINT_TIMEOUT (a newline first and last)
  r.begin(); r.s.set_probing_hook([](const std::vector<double>&, double) -> std::vector<double> { throw ph::gc::CommandError("Timeout during endstop homing: z"); }); std::string t = hm_err_of([&] { r.s.run_probe(r.g); }); const std::string tail = "\nconsider reducing the Z axis minimum position so the probe\ncan travel further (the Z minimum position can be negative).\n";
  CHECK(t.rfind("Timeout during endstop homing: z\nIf the probe did not move far enough to trigger, then\n", 0) == 0); CHECK(t.size() >= tail.size() && t.compare(t.size() - tail.size(), tail.size(), tail) == 0);
}
KC_TEST(p4hom_run_probe_seam_replaces_run_probe) {   // contract 4.14 S1, 5.4: results.append([x, y, z]) with z = model(x, y) from toolhead.get_position()[:2]; nothing else happens
  SurfaceSpec sp; sp.family = SurfaceSpec::Family::Plane; sp.a = 1.0; sp.b = 0.5; sp.c = 0.25; auto model = make_probe_model(sp); HmProbeRig r(model.get()); r.th->pos = {2., 4., 0., 0.}; r.g = hm_cmd(r, "PROBE SAMPLES=0");
  r.s.run_probe(r.g); KC_CHECK_EQ(r.s.results().size(), (size_t)1); KC_CHECK_BITS_EQ(r.s.results()[0][0], 2.0); KC_CHECK_BITS_EQ(r.s.results()[0][2], 3.0);   // no session, no getter error
  KC_CHECK_EQ(r.calls.size(), (size_t)0); KC_CHECK_EQ(r.th->manual_moves.size(), (size_t)0); KC_CHECK_EQ(hm_k(r).size(), (size_t)0);
}
```
- [ ] **Step 2: Run.** `UT 11 p4hom_` ends `18 passed, 6 failed, 0 skipped`.
- [ ] **Step 3: Implement** `run_probe` and `_probe` as `probe.py:310-359` in order: the seam branch (`pos = toolhead.get_position()`, append `{pos[0], pos[1], model->z(pos[0], pos[1])}`, return), the session check, `get_probe_params`, the loop; `_probe` reads `homed_axes` from `toolhead.get_status(reactor().monotonic())` (a Str that must contain `z`), sets `pos[2] = z_position_`, calls the hook or `mcu_probe_->probing_move`, appends `HINT_TIMEOUT` to the text of a caught command error (BOTH types through `command_error_text`, track conventions: the test above throws the `ph::gc` one, and the implementer repeats its two assertions with a hook that throws `ph::kc::CommandError`) and rethrows it as `ph::kc::CommandError`, sends `probe:update_results` with `EventArgs.object = &epos`, writes `printer.gcode().respond_info` with `snprintf("probe at %.3f,%.3f is z=%.6f")`, returns the first three elements; the tolerance, retry and retract steps as written; `calc_probe_z_average` for the result.
- [ ] **Step 4: Run.** `UT 12 p4hom_` ends `24 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.6 probe session probing and the S1 seam".

### Task H.7: `PROBE` and `QUERY_PROBE` (no integration)

**Files:**
- Create: `host/test/kc/p4/test_hom_cmd_probe.cpp`
- Modify: `host/src/kc/motion/probe.cpp`, `host/src/kc/motion/probe_impl.h`

**Interfaces:**
- Consumes: K/extras/probe.py:70-82, 488-493; F3 5.1, 4, 0.10; `HmProbeRig` (H.6).
- Produces: `ProbeCommandHelper::cmd_QUERY_PROBE`, `cmd_PROBE` bound to their registrations (labels and help unchanged); the free function `std::vector<double> run_single_probe(PrinterProbe&, const ph::gc::GCodeCommand&)` (3 elements); public `std::function<int(double)> query_endstop` of `ProbeCommandHelper`, set by `PrinterProbe`'s constructor to forward to `mcu_probe_->query_endstop` (the Python passes `self.mcu_probe.query_endstop`) and replaced by tests. `ProbeCommandHelper` (a plan 2 struct built from `Config&` that knows only its `name`) gains a private `PrinterProbe* probe_ = nullptr` and a public `void bind(PrinterProbe&)`; `PrinterProbe`'s constructor calls `cmd_helper_.bind(*this)` and sets `query_endstop` in its body, after the members are built (the helper is a member constructed before the probe is complete, so a constructor argument cannot carry it). The registered handlers are lambdas that capture the helper's `this` and read `probe_` at call time (`cmd_PROBE` needs it for `run_single_probe(*probe_, gcmd)`, H.8's `cmd_PROBE_ACCURACY` and `cmd_Z_OFFSET_APPLY_PROBE` likewise); a handler that runs with `probe_` null is a `KcError`. Retires `probe.cpp:63, 65`. 3 tests.

- [ ] **Step 1: Write the failing tests** (`HmProbeRig r;` first):
```cpp
KC_TEST(p4hom_cmd_probe_result_row_and_last_z) {   // :79-82; F3 5.1 K rows and S last_z_result -0x1.4000000000000p+2
  r.epos(-5.0); hm_run(r, "PROBE"); KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"// probe at 100.000,100.000 is z=-5.000000", "// Result is z=-5.000000"}));
  KC_CHECK_BITS_EQ(r.p->get_status(0.0).find("last_z_result")->as_real(), -5.0); CHECK(!r.s.multi_probe_pending());   // run_single_probe ended its session
}
KC_TEST(p4hom_cmd_probe_error_leaves_session_for_the_event) {   // run_single_probe has no try/finally: the session ends at gcode:command_error (:268-273); last_z_result is untouched
  r.th->homed = "xy"; KC_CHECK_EQ(hm_err(r, "PROBE"), std::string("Must home before probe")); CHECK(r.s.multi_probe_pending());
  r.f.printer->send_event("gcode:command_error"); CHECK(!r.s.multi_probe_pending()); KC_CHECK_BITS_EQ(r.p->get_status(0.0).find("last_z_result")->as_real(), 0.0);
}
KC_TEST(p4hom_cmd_query_probe_text_state_and_print_time) {   // :70-77; F3 0.10 "// probe: open", last_query the Int 0 afterwards; print time from get_last_move_time
  r.th->last_move_time = 2.5; double seen = -1.; r.p->cmd_helper().query_endstop = [&](double t) { seen = t; return 0; }; hm_run(r, "QUERY_PROBE");
  KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"// probe: open"})); KC_CHECK_BITS_EQ(seen, 2.5); CHECK(r.p->get_status(0.0).find("last_query")->kind() == StatusVal::Kind::Int);
  r.p->cmd_helper().query_endstop = [](double) { return 1; }; hm_run(r, "QUERY_PROBE"); KC_CHECK_EQ(hm_k(r).back(), std::string("// probe: TRIGGERED"));
  r.p->cmd_helper().query_endstop = nullptr; KC_CHECK_EQ(hm_err(r, "QUERY_PROBE"), std::string("Probe does not support QUERY_PROBE"));   // :71-72: checked before the print time is read
}
```
- [ ] **Step 2: Run.** `UT 13 p4hom_` ends `24 passed, 3 failed, 0 skipped` (shell text `ProbeCommandHelper.cmd_PROBE: plan 3`).
- [ ] **Step 3: Implement** both handlers (`gcmd.respond_info("Result is z=%.6f")`, then `last_z_result = pos[2]`; an empty `query_endstop` throws `ph::gc::CommandError("Probe does not support QUERY_PROBE")` first (`probe.py:71-72`); the `"[open, TRIGGERED][not not res]"` text; `last_state = StatusVal::integer(res)`).
- [ ] **Step 4: Run.** `UT 14 p4hom_` ends `27 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.7 PROBE and QUERY_PROBE".

### Task H.8: `PROBE_ACCURACY`, `Z_OFFSET_APPLY_PROBE`, `PROBE_CALIBRATE` renumbered (test 4 needs wrt's `ConfigFileObject::set` and `save_config_pending` in the tree, HO-A)

**Files:**
- Create: `host/test/kc/p4/test_hom_cmd_accuracy.cpp`
- Modify: `host/src/kc/motion/probe.cpp`, `host/src/kc/motion/probe_impl.h`, `host/test/kc/p4/hom_testenv.h`

**Interfaces:**
- Consumes: contract 4.9 (`ConfigFileObject::set(section, option, PyVal)`, `save_config_pending()`), 7.1; K/extras/probe.py:95-111, 113-173; F3 5.1, 0.11 (PR/f3e1, f3e5), 10; `py_pow` of `pynum.h`; `GCodeDispatch::create_gcode_command`; `HmProbeRig`.
- Produces: `cmd_PROBE_ACCURACY`, `cmd_Z_OFFSET_APPLY_PROBE` bound; `PROBE_CALIBRATE` stays `motion_shell_handler(lbl::ProbeCommandHelperCmdPROBECALIBRATE, 4)` (renumbered: `ManualProbeHelper` is plan 4); in `hom_testenv.h` `HmGCodeMove : GCodeMove` (public `double origin_z`; `get_status` a Dict whose `homing_origin` is `StatusVal::coord(0, 0, origin_z, 0)`). Retires `probe.cpp:68, 71`. 5 tests.

- [ ] **Step 1: Write the failing tests** (`HmProbeRig r; r.th->pos = {100., 100., -5., 0.};`):
```cpp
KC_TEST(p4hom_cmd_probe_accuracy_header_results_and_retracts) {   // :113-157; F3 5.1 texts, three samples of -5.0; F3 10: one retract after EVERY sample incl. the last, [None, None, pos[2] + 2.0] at lift_speed; every lift is -3.0 because the HmProbeRig hook sets the toolhead position to the trigger epos (homing_move's set_position), as in Klipper
  for (int i = 0; i < 3; i++) r.epos(-5.0); hm_run(r, "PROBE_ACCURACY SAMPLES=3"); std::vector<std::string> k = hm_k(r);
  KC_CHECK_EQ(k.front(), std::string("// PROBE_ACCURACY at X:100.000 Y:100.000 Z:-5.000 (samples=3 retract=2.000 speed=5.0 lift_speed=20.0)"));
  KC_CHECK_EQ(k.back(), std::string("// probe accuracy results: maximum -5.000000, minimum -5.000000, range 0.000000, average -5.000000, median -5.000000, standard deviation 0.000000"));
  KC_CHECK_EQ(r.calls.size(), (size_t)3); KC_CHECK_BITS_EQ(r.p->get_status(0.0).find("last_z_result")->as_real(), 0.0);   // PROBE_ACCURACY leaves last_z_result alone
  KC_CHECK_EQ(r.th->manual_moves.size(), (size_t)3); for (const auto& m : r.th->manual_moves) { CHECK(!m.first[0].has_value() && !m.first[1].has_value()); KC_CHECK_BITS_EQ(*m.first[2], -3.0); KC_CHECK_BITS_EQ(m.second, 20.0); }
}
KC_TEST(p4hom_cmd_probe_accuracy_statistics) {   // :140-157: z -5.25, -5.0, -4.75: sigma = (sum of pow(z - avg, 2.) / n) ** 0.5 = 0.2041241452...
  for (double z : {-5.25, -5.0, -4.75}) r.epos(z); hm_run(r, "PROBE_ACCURACY SAMPLES=3");
  KC_CHECK_EQ(hm_k(r).back(), std::string("// probe accuracy results: maximum -4.750000, minimum -5.250000, range 0.500000, average -5.000000, median -5.000000, standard deviation 0.204124"));
}
KC_TEST(p4hom_cmd_probe_accuracy_samples_error) {   // F3 0.11 PR/f3e1: raised before any row and before any probe
  KC_CHECK_EQ(hm_err(r, "PROBE_ACCURACY SAMPLES=0"), std::string("Error on 'PROBE_ACCURACY SAMPLES=0': SAMPLES must have minimum of 1")); KC_CHECK_EQ(hm_k(r).size(), (size_t)0); KC_CHECK_EQ(r.calls.size(), (size_t)0);
}
KC_TEST(p4hom_cmd_z_offset_apply_probe) {   // :159-173; F3 5.1 (PR/f3e5): offset 0 prints "Nothing to do"; else one K row with embedded newlines and configfile.set("probe", "z_offset", "1.300")
  /* an HmGCodeMove `gm` registered as gcode_move; cf = lookup_as<ConfigFileObject>("configfile") */ gm->origin_z = 0.0; hm_run(r, "Z_OFFSET_APPLY_PROBE"); KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"// Nothing to do: Z Offset is 0"})); CHECK(!cf->save_config_pending());
  gm->origin_z = 0.2; hm_run(r, "Z_OFFSET_APPLY_PROBE"); CHECK(cf->save_config_pending());   // z_offset 1.5 - 0.2 = 1.3
  KC_CHECK_EQ(hm_k(r).back(), std::string("// probe: z_offset: 1.300\n// The SAVE_CONFIG command will update the printer config file\n// with the above and restart the printer."));
}
KC_TEST(p4hom_cmd_probe_calibrate_stays_a_plan_4_shell) { KC_CHECK_EQ(hm_err(r, "PROBE_CALIBRATE"), std::string(lbl::ProbeCommandHelperCmdPROBECALIBRATE) + ": plan 4"); }   // contract 7.1: needs the interactive ManualProbeHelper
```
- [ ] **Step 2: Run.** `UT 15 p4hom_` ends `27 passed, 5 failed, 0 skipped`.
- [ ] **Step 3: Implement** `cmd_PROBE_ACCURACY` (the reads in the Python order; `fo_gcmd = create_gcode_command("", "", params with SAMPLES = "1")`; one `manual_move` after every sample; `avg` and `median` through `calc_probe_z_average`, `deviation_sum` a plain `+=` of `py_pow(z - avg, 2.0)` and `sigma = py_pow(deviation_sum / n, 0.5)`; the two `snprintf` texts) and `cmd_Z_OFFSET_APPLY_PROBE` (`gcode_move->get_status(0.0).find("homing_origin")->items()[2]`, the `offset == 0.` test, `configfile->set(name, "z_offset", PyVal::str(buf))`, the three-line message); change the `PROBE_CALIBRATE` registration's plan number to 4.
- [ ] **Step 4: Run.** `UT 16 p4hom_` ends `32 passed, 0 failed, 0 skipped`; `UP 4 motion_probe_` ends with no failed test. Before the HO-A sync reaches `s4-hom`, tests 1-3 and 5 must pass now and `UT 16 p4hom_` ends `31 passed, 1 failed, 0 skipped`, the one failure `p4hom_cmd_z_offset_apply_probe` with the stub text `ConfigFileObject.save_config_pending: plan 3` (its first `CHECK` calls that T0.7 stub before `configfile.set` is reached); the task is committed (Step 5) and closed only when the controller's rerun after the HO-A sync ends `32 passed, 0 failed, 0 skipped` (track conventions).
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.8 PROBE_ACCURACY and Z_OFFSET_APPLY_PROBE".

### Task H.9: `verify_no_manual_probe` and the four renumbered `manual_probe` commands (no integration)

**Files:**
- Create: `host/test/kc/p4/test_hom_manual_probe.cpp`
- Modify: `host/src/kc/motion/manual_probe_impl.h`, `host/src/kc/motion/manual_probe.cpp`

**Interfaces:**
- Consumes: contract 4.17 (last item, test name `p4hom_verify_no_manual_probe_rows`), 7.1, Q2; K/extras/manual_probe.py:117-124; F3 0.13; `GCodeDispatch::register_command` (a name registered twice raises an error: read `gcode_object.cpp` and the library's `CommandRegistry` for its type and catch exactly that).
- Produces: `void verify_no_manual_probe(Printer&)` in `manual_probe_impl.h`; the four `motion_shell_handler(..., 3)` calls of `manual_probe.cpp` become `..., 4)`. 3 tests.

- [ ] **Step 1: Write the failing tests:**
```cpp
KC_TEST(p4hom_verify_no_manual_probe_rows) {   // F3 0.13: register ACCEPT, then unregister ACCEPT, both rows owner <anon>; the command table is unchanged afterwards
  HmRig r(kHmBare); size_t n0 = hm_rows(r).size(); verify_no_manual_probe(*r.f.printer); std::vector<std::string> d = hm_rows_since(r, n0); KC_CHECK_EQ(d.size(), (size_t)2);
  for (int i = 0; i < 2; i++) CHECK(d[i].find("gcode_cmd") != std::string::npos && d[i].find("ACCEPT") != std::string::npos && d[i].find("<anon>") != std::string::npos);
  CHECK(d[0].find("unregister") == std::string::npos && d[1].find("unregister") != std::string::npos); CHECK(r.f.printer->gcode().registry().find("ACCEPT") == nullptr);
}
KC_TEST(p4hom_verify_no_manual_probe_already_active) {   // :118-122: a second ACCEPT gives "Already in a manual Z probe. Use ABORT to abort it."
  HmRig r(kHmBare); /* register ACCEPT first with a no-op handler and the owner "<anon>" */ KC_CHECK_EQ(hm_err_of([&] { verify_no_manual_probe(*r.f.printer); }), std::string("Already in a manual Z probe. Use ABORT to abort it."));
}
KC_TEST(p4hom_manual_probe_commands_are_plan_4_shells) {   // contract 7.1: the four sites are renumbered from 3 to 4
  HmRig r(kHmBare); r.load<ManualProbe>("manual_probe"); r.f.printer->gcode().registry().set_ready(true);
  for (const char* c : {"MANUAL_PROBE", "Z_ENDSTOP_CALIBRATE", "Z_OFFSET_APPLY_ENDSTOP"}) CHECK(hm_err(r, c).find(": plan 4") != std::string::npos);   // the delta variant has the same edit, no bare config reaches it
}
```
- [ ] **Step 2: Run.** `UT 17 p4hom_` ends `32 passed, 3 failed, 0 skipped`.
- [ ] **Step 3: Implement** `verify_no_manual_probe`: `register_command("ACCEPT", dummy handler)` in a try that turns the duplicate-name error into `ph::kc::CommandError("Already in a manual Z probe. Use ABORT to abort it.")`, then the unregister (the library's registration with no handler), both with the owner `<anon>`; renumber the four sites.
- [ ] **Step 4: Run.** `UT 18 p4hom_` ends `35 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.9 verify_no_manual_probe and manual_probe plan numbers".

### Task H.10: `ProbePointsHelper::start_probe` and the finalize callback (no integration)

**Files:**
- Create: `host/test/kc/p4/test_hom_probe_points.cpp`
- Modify: `host/src/kc/motion/probe_points_impl.h`, `host/src/kc/motion/probe_points.cpp`, `host/test/kc/p4/hom_testenv.h`

**Interfaces:**
- Consumes: contract 4.17 (`FinalizeFn`, `set_finalize_callback`, `start_probe`; `true` = the Python's "retry"); K/extras/probe.py:381-485; F3 5.3, 0.11; `HmProbeRig`, H.9.
- Produces: private members `Printer* printer_` (from `config.get_printer()`), `FinalizeFn finalize_`, `double horizontal_move_z_`, `std::vector<double> probe_offsets_{0,0,0}`; `set_finalize_callback`, `start_probe(const ph::gc::GCodeCommand& gcmd)` (CONST reference: contract 4.17 is amended from the non-const form, because msh's `ProbeManager::start_probe` holds a const command and `hm_start_probe` below passes the prvalue of `hm_cmd`; `probe.py:433-468` only reads `gcmd`, and every `GCodeCommand` getter and `respond_info` it uses is const), private `_raise_tool`, `_move_next`, `_invoke_callback`; `_manual_probe_start` is `NotPortedError("ProbePointsHelper._manual_probe_start", 4)` (needs `ManualProbeHelper`); in `hom_testenv.h` `HmPointsRig : HmProbeRig` (adds the config section `probe_points_test` with `horizontal_move_z: 5` and `speed: 50` through the base's `extra_sections` argument, `HmProbeRig(nullptr, "", "[probe_points_test]\nhorizontal_move_z: 5\nspeed: 50\n")`, and `ProbePointsHelper h` built over it with the points `{{20,20},{100,20},{100,100}}`; right after building `h` it installs the default finalize callback `[](const std::vector<double>&, const std::vector<std::vector<double>>&) { return false; }`, since `_invoke_callback` without one is a `KcError` (tests 3-4 replace it); `hm_start_probe(rig, line)` = `h.start_probe(hm_cmd(rig, line))` with three scripted epos). 5 tests.

- [ ] **Step 1: Write the failing tests** (`HmPointsRig r;`, probe offsets `{-20, -10, 1.5}` and `lift_speed` 20 come from the probe config):
```cpp
KC_TEST(p4hom_probe_points_move_sequence_with_offsets) {   // :411-419, 424-431, 433-468: nozzle = point - offset; raise at the helper speed first, then at lift_speed; 4 raises + 3 moves
  r.h.use_xy_offsets(true); hm_start_probe(r, "BED_MESH_CALIBRATE"); auto& mm = r.th->manual_moves; KC_CHECK_EQ(mm.size(), (size_t)7);
  KC_CHECK_BITS_EQ(mm[0].second, 50.0); KC_CHECK_BITS_EQ(*mm[0].first[2], 5.0); KC_CHECK_BITS_EQ(mm[2].second, 20.0); KC_CHECK_EQ(mm[1].first.size(), (size_t)2);
  KC_CHECK_BITS_EQ(*mm[1].first[0], 40.0); KC_CHECK_BITS_EQ(*mm[1].first[1], 30.0); KC_CHECK_BITS_EQ(mm[1].second, 50.0); KC_CHECK_EQ(r.calls.size(), (size_t)3); CHECK(!r.s.multi_probe_pending());   // 20 - (-20), 20 - (-10)
}
KC_TEST(p4hom_probe_points_no_offsets) { hm_start_probe(r, "BED_MESH_CALIBRATE"); KC_CHECK_BITS_EQ(*r.th->manual_moves[1].first[0], 20.0); KC_CHECK_BITS_EQ(*r.th->manual_moves[1].first[1], 20.0); }   // :415-416
KC_TEST(p4hom_probe_points_callback_gets_offsets_and_results) {   // :419-424, 456-461: get_last_move_time first, then finalize(offsets, results)
  std::vector<double> off; size_t nres = 0; r.h.set_finalize_callback([&](const std::vector<double>& o, const std::vector<std::vector<double>>& res) { off = o; nres = res.size(); return false; });
  hm_start_probe(r, "BED_MESH_CALIBRATE"); KC_CHECK_EQ(off, (std::vector<double>{-20., -10., 1.5})); KC_CHECK_EQ(nres, (size_t)3); KC_CHECK_EQ(r.th->lmt_calls, 1);
}
KC_TEST(p4hom_probe_points_retry_restarts_at_point_zero) {   // :461-465: true = retry; probing restarts at point 0 and the loop-top raise is not doubled
  int n = 0; r.h.set_finalize_callback([&](const std::vector<double>&, const std::vector<std::vector<double>>&) { return ++n == 1; }); /* six scripted epos */ hm_start_probe(r, "BED_MESH_CALIBRATE"); KC_CHECK_EQ(r.calls.size(), (size_t)6); KC_CHECK_EQ(n, 2);
}
KC_TEST(p4hom_probe_points_errors) {   // :451-453 and F3 0.11 (PR/f3e3): plain text, before any move; :441-447: METHOD manual (lower-cased) is the plan 4 shell
  KC_CHECK_EQ(hm_err_of([&] { hm_start_probe(r, "BED_MESH_CALIBRATE HORIZONTAL_MOVE_Z=1"); }), std::string("horizontal_move_z can't be less than probe's z_offset")); KC_CHECK_EQ(r.th->manual_moves.size(), (size_t)0);
  KC_CHECK_EQ(hm_err_of([&] { hm_start_probe(r, "BED_MESH_CALIBRATE METHOD=MANUAL"); }), std::string("ProbePointsHelper._manual_probe_start: plan 4"));
}
```
- [ ] **Step 2: Run.** `UT 19 p4hom_` ends `35 passed, 5 failed, 0 skipped`.
- [ ] **Step 3: Implement** `start_probe` as `probe.py:433-468` (METHOD `lower()`, `HORIZONTAL_MOVE_Z` with the default, the probe from `lookup_object("probe", nullptr)`, the raise at the top of every pass, `verify_no_manual_probe` first), `_move_next` with a two-element coordinate, `_invoke_callback` (`toolhead.get_last_move_time()`, then the callback; a missing callback is a `KcError`); the constructor gains only `printer_(&config.get_printer())` in its initializer list; its reads, their order and the E rows are unchanged.
- [ ] **Step 4: Run.** `UT 20 p4hom_` ends `40 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.10 ProbePointsHelper start_probe".

### Task H.11: Homing arithmetic, `multi_complete`, the `HomingMove` frame and the G28 guard (no integration)

**Files:**
- Create: `host/test/kc/p4/test_hom_homing.cpp`
- Modify: `host/src/kc/motion/homing_impl.h`, `host/src/kc/motion/homing_move.cpp`, `host/src/kc/motion/homing.cpp`, `host/test/kc/p4/hom_testenv.h`

**Interfaces:**
- Consumes: contract 4.10 (`EventArgs::object2`), 4.11 (`PrinterStepperEnable::motor_off`), 4.12 (`EndstopObject`), 4.17 (`Homing`, `HomingMove` are hom-private, `Homing::get_axes`); K/extras/homing.py:8-10, 13-66, 161-185, 205-217, 269-287, K/kinematics/cartesian.py:79-91; F3 2.4 (worked numbers of `bare_hmax`), 2.6, 9; `HomingInfo` of `rail_impl.h`; `py_sum`, `py_sqrt`.
- Produces in `homing_impl.h`: `struct HomeAxisPositions { std::vector<std::optional<double>> forcepos, homepos; }` and `home_axis_positions(int axis, const HomingInfo&, double position_min, double position_max)`; `struct RetractPlan { std::vector<double> retractpos, startpos; }` and `plan_retract(startpos, homepos, retract_dist)`; `calc_endstop_rate(startpos, movepos, speed, const std::vector<double>& steps)` (`steps` = `abs(calc(start) - calc(move)) / step_dist` per stepper); `multi_complete(Printer&, const std::vector<std::shared_ptr<Completion>>&)`; `class StepperPosition` (public `stepper_name`, `endstop_name`, `int64_t start_pos`, `std::optional<int64_t> halt_pos, trig_pos`, `note_home_end`, `verify_no_probe_skew`); `class HomingMove` (`HomingMove(Printer&, std::vector<std::pair<EndstopObject*, std::string>> endstops, ToolHeadImpl* toolhead = nullptr)`, `get_mcu_endstops()`, `stepper_positions()`, `std::optional<std::string> check_no_movement()`; `homing_move` declared and defined as `throw NotPortedError("HomingMove.homing_move", 3);`, H.13 replaces the body); `class Homing` (`explicit Homing(Printer&)` (`homing.py:163-168`: it looks up `toolhead`), `set_axes`, `get_axes`; `home_rails` declared and defined as `throw NotPortedError("Homing.home_rails", 3);`, H.13 replaces the body; `using HomingEndstopsFn = std::function<std::vector<std::pair<EndstopObject*, std::string>>()>; void set_endstops_hook(HomingEndstopsFn)` with its real body, which stores the hook that H.13's `home_rails` reads); `PrinterHoming::run_guarded(const std::function<void()>&)`; in `hom_testenv.h` `HmStepperEnable : PrinterStepperEnable` (public `int motor_offs`, `motor_off()` counts) and `HmRig::add_stepper_enable()`. 8 tests.

- [ ] **Step 1: Write the failing tests:**
```cpp
KC_TEST(p4hom_home_axis_positions) {   // cartesian.py:81-90; F3 2.4 PR/f3h7: X endstop 200 positive dir: forcepos 200 - 1.5 * (200 - 0) = -100 (-0x1.9000000000000p+6); Y endstop 0: 0 + 1.5 * (200 - 0) = 300 (0x1.2c00000000000p+8)
  HomeAxisPositions x = home_axis_positions(0, HomingInfo{50., 200., 25., 8., true, 20.}, 0.0, 200.0); KC_CHECK_BITS_EQ(*x.forcepos[0], -100.0); KC_CHECK_BITS_EQ(*x.homepos[0], 200.0);
  for (int i = 1; i < 4; i++) CHECK(!x.forcepos[i].has_value() && !x.homepos[i].has_value());
  HomeAxisPositions y = home_axis_positions(1, HomingInfo{50., 0., 25., 0., false, 25.}, 0.0, 200.0); KC_CHECK_BITS_EQ(*y.forcepos[1], 300.0); KC_CHECK_BITS_EQ(*y.homepos[1], 0.0); CHECK(!y.forcepos[0].has_value());
}
KC_TEST(p4hom_plan_retract_values) {   // homing.py:205-217; F3 2.4: 8 mm back from 200 is 192, the new start 184; a distance longer than the move clamps retract_r to 1
  RetractPlan a = plan_retract({-100., 0., 0., 0.}, {200., 0., 0., 0.}, 8.0); CHECK(std::fabs(a.retractpos[0] - 192.0) < 1e-12 && std::fabs(a.startpos[0] - 184.0) < 1e-12); KC_CHECK_BITS_EQ(a.retractpos[1], 0.0);
  RetractPlan b = plan_retract({-100., 0., 0., 0.}, {200., 0., 0., 0.}, 500.0); KC_CHECK_BITS_EQ(b.retractpos[0], -100.0); KC_CHECK_BITS_EQ(b.startpos[0], -400.0);
}
KC_TEST(p4hom_calc_endstop_rate) {   // :55-66; F3 2.6: rest_ticks 42000 = 0.00025 s: move_t = 300 / 50 = 6, max_steps = 300 / 0.0125 = 24000
  KC_CHECK_BITS_EQ(calc_endstop_rate({-100., 0., 0., 0.}, {200., 0., 0., 0.}, 50.0, {24000.0}), 6.0 / 24000.0);
  KC_CHECK_BITS_EQ(calc_endstop_rate({-100., 0., 0., 0.}, {200., 0., 0., 0.}, 50.0, {10000.0, 24000.0}), 6.0 / 24000.0);   // the maximum over the endstop's steppers
  KC_CHECK_BITS_EQ(calc_endstop_rate({0., 0., 0., 0.}, {0., 0., 0., 0.}, 50.0, {0.0}), 0.001);   // max_steps <= 0.
}
KC_TEST(p4hom_multi_complete) {   // :13-23: one completion is returned as is; two give a new completion that is not complete yet
  HmRig r(kHmMcu); auto c1 = r.f.printer->reactor().completion(); auto c2 = r.f.printer->reactor().completion(); CHECK(multi_complete(*r.f.printer, {c1}) == c1);
  auto m = multi_complete(*r.f.printer, {c1, c2}); CHECK(m != c1 && m != c2 && !m->test());
}
KC_TEST(p4hom_homing_move_needs_a_toolhead) { HmRig r(kHmMcu); KC_CHECK_EQ(hm_err_of([&] { HomingMove m(*r.f.printer, {}); }), std::string("Unknown config object 'toolhead'")); }   // :46-52
KC_TEST(p4hom_homing_move_endstop_list_and_no_movement) {   // :53-54, 153-159: debuginput is set in kc, so check_no_movement is None
  HmRig r(hm_probe_cfg()); HmEndstop a(r.f.mcu()), b(r.f.mcu()); HomingMove m(*r.f.printer, {{&a, "x"}, {&b, "y"}}); std::vector<EndstopObject*> es = m.get_mcu_endstops();
  KC_CHECK_EQ(es.size(), (size_t)2); CHECK(es[0] == &a && es[1] == &b); CHECK(!m.check_no_movement().has_value());
}
KC_TEST(p4hom_g28_guard_motor_off_and_rethrow) {   // :282-287: a command error outside shutdown calls stepper_enable.motor_off() and rethrows the same text; success calls nothing
  HmRig r(kHmMcu); auto se = r.add_stepper_enable(); PrinterHoming hg(*r.f.printer);
  KC_CHECK_EQ(hm_err_of([&] { hg.run_guarded([] { throw ph::kc::CommandError("boom"); }); }), std::string("boom")); KC_CHECK_EQ(se->motor_offs, 1); hg.run_guarded([] {}); KC_CHECK_EQ(se->motor_offs, 1);
}
KC_TEST(p4hom_g28_guard_shutdown_text) {   // :283-285: during shutdown the text is replaced and motor_off is not called
  HmRig r(kHmMcu); auto se = r.add_stepper_enable(); PrinterHoming hg(*r.f.printer); r.f.printer->invoke_shutdown("m");
  KC_CHECK_EQ(hm_err_of([&] { hg.run_guarded([] { throw ph::gc::CommandError("boom"); }); }), std::string("Homing failed due to printer shutdown")); KC_CHECK_EQ(se->motor_offs, 0);
}
```
- [ ] **Step 2: Run.** `UT 21 p4hom_` ends `40 passed, 8 failed, 0 skipped` (compile errors for the missing names first).
- [ ] **Step 3: Implement**: the arithmetic functions as `homing.py` and `cartesian.py` write them (`d*d` terms through `py_sum` of the first three of `axes_d`, then `py_sqrt`; `retract_r = q < 1.0 ? q : 1.0`; `calc_endstop_rate` returns `.001` when `max_steps <= 0.`); `multi_complete` per `homing.py:13-23` (the identity for one; else two `reactor().register_callback` per the Python, E rows included); `StepperPosition` over a `McuStepperImpl*` (an endstop's `McuStepper*` is `static_cast` to it: every stepper added to an endstop is an `McuStepperImpl`, `rail.cpp` `endstop_add_stepper`); the `HomingMove` frame (`check_no_movement` returns nullopt when `printer.start_args().debuginput`); `run_guarded` catching `ph::kc::CommandError` and `ph::gc::CommandError` alike through `command_error_text` (D9) and throwing `ph::kc::CommandError`; the two `NotPortedError` bodies of `homing_move` and `home_rails` and the real `set_endstops_hook` (so that H.13's red run is a failed run, not a link error).
- [ ] **Step 4: Run.** `UT 22 p4hom_` ends `48 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.11 homing arithmetic, multi_complete, HomingMove frame, G28 guard".

### Task H.12: `ProbeEndstopWrapper` runtime, the `HomingViaProbeHelper` handlers and the first cast removal (no integration; test 6 needs HO-A)

**Files:**
- Create: `host/test/kc/p4/test_hom_probe_wrapper.cpp`
- Modify: `host/src/kc/motion/probe_impl.h`, `host/src/kc/motion/probe.cpp`, `host/src/kc/motion/homing_impl.h`, `host/src/kc/motion/homing.cpp`, `host/test/kc/p4/hom_testenv.h`, `host/test/kc/p3/test_motion_probe.cpp`, `host/tools/kc_check_paths.sh`

**Interfaces:**
- Consumes: contract 4.11 (`PrinterGCodeMacro::load_template_handle`, whose T0.7 default is a working one: a `TextTemplate` over the text `load_template` reads, X-05; `GCodeTemplate::run_gcode_from_command`), 4.12 (T0.7 landed `ProbeEndstopWrapper : EndstopObject` with the forwarding `get_mcu`, `add_stepper`, `get_steppers`, `get_position_endstop` and throwing `home_start`, `home_wait`, `query_endstop`), 4.10, rule 6 (RTTI ratchet), 3.8; K/extras/probe.py:176-229, 501-559; F3 0.5, 5.2.
- Produces: the three forwarding bodies (`home_start`, `home_wait`, `query_endstop` call the inner endstop); the forwarding body of `probing_move(pos, speed)` (H.6's stub: `lookup_as<PrinterHoming>("homing")->probing_move(*this, pos, speed)`, `probe.py:547-549`); in `homing_impl.h` `std::vector<double> PrinterHoming::probing_move(EndstopObject& mcu_probe, const std::vector<double>& pos, double speed)` declared, defined in `homing.cpp` as `throw NotPortedError("PrinterHoming.probing_move", 3);` (H.14 fills it); `probe_prepare(HomingMove*)`, `probe_finish(HomingMove*)` (the argument is unused, as in Python), the real private `_raise_probe` (H.5's stub; `multi_probe_begin`, `multi_probe_end` and `Multi` are H.5's) and `_lower_probe`; the two templates held as `std::shared_ptr<GCodeTemplate>` (the `activate_gcode()` and `deactivate_gcode()` accessors keep returning `text()`); the constructor takes the inner endstop through `as_endstop()` (the `dynamic_cast` of `probe.cpp:49` is gone) and `mcu_endstop()` returns `EndstopObject&`; the other four handlers of `HomingViaProbeHelper` (`homing:homing_move_begin`/`_end` read `static_cast<HomingMove*>(args.object)`, `homing:home_rails_begin`/`_end` read `static_cast<const std::vector<std::shared_ptr<PrinterRail>>*>(args.object2)` and set or clear H.5's `multi_probe_pending_`; the `gcode:command_error` handler is real since H.5); in `hom_testenv.h` `HmTemplate : GCodeTemplate` (public `int runs`, `std::function<void()> on_run`, `text()` = `""`) and `HmMacro : PrinterGCodeMacro` (the `FakeMacro` copy whose `load_template_handle` returns one `HmTemplate` per option name, kept in public `templates`; `HmRig` installs it as `gcode_macro` and keeps it in the public member `macro`, so `HmProbeRig` has it too; the `probe_extra` argument of `HmProbeRig` exists since H.6). Plan 2's `FakeMacro` (`motion_testenv.h`) overrides only `load_template`; the constructor's `load_template_handle` reaches T0.7's working default there, so `motion_testenv.h` is not edited (X-05). Retires `probe.cpp:92, 94, 96, 98` and the `dynamic_cast` of `probe.cpp:49`; edits the plan 2 test lines 96 and 98 (H.5 deleted line 99). 6 tests.

- [ ] **Step 1: Write the failing tests** (tests 2-4 use `HmProbeRig r; auto w = r.p->mcu_probe(); auto act = r.macro->templates["activate_gcode"], deact = r.macro->templates["deactivate_gcode"];`, tests 3 and 4 with the rig line `HmProbeRig r(nullptr, "deactivate_on_each_sample: False\n");`; tests 5-6 use `HmRig r(hm_probe_cfg(...))`, the real toolhead; `HmRig`, and so `HmProbeRig`, gains `macro` in this task):
```cpp
KC_TEST(p4hom_wrapper_is_endstop_object) {   // contract 4.12: no cast; the rail's as_endstop() reaches the wrapper; get_position_endstop is z_offset
  HmProbeRig r; auto w = r.p->mcu_probe(); EndstopObject* e = static_cast<PinObject&>(*w).as_endstop(); CHECK(e == static_cast<EndstopObject*>(w.get()));
  KC_CHECK_BITS_EQ(*e->get_position_endstop(), 1.5); CHECK(&w->mcu_endstop() != static_cast<EndstopObject*>(w.get()));   // the inner endstop is the one the pin made
}
KC_TEST(p4hom_wrapper_stow_each_sample_prepare_finish) {   // :524-557, stow_on_each_sample true: one activate per prepare, one deactivate per finish, multi stays Off (F3 0.5: two counted lines per move)
  /* rig */ w->probe_prepare(nullptr); KC_CHECK_EQ(act->runs, 1); w->probe_finish(nullptr); KC_CHECK_EQ(deact->runs, 1); w->probe_prepare(nullptr); KC_CHECK_EQ(act->runs, 2);
}
KC_TEST(p4hom_wrapper_multi_probe_states) {   // :538-557, deactivate_on_each_sample False: begin -> First; the first prepare lowers once and goes On; finish does nothing; end raises once and goes Off
  /* rig (deactivate_on_each_sample: False) */ w->multi_probe_begin(); w->probe_prepare(nullptr); w->probe_prepare(nullptr); KC_CHECK_EQ(act->runs, 1); w->probe_finish(nullptr); KC_CHECK_EQ(deact->runs, 0); w->multi_probe_end(); KC_CHECK_EQ(deact->runs, 1);
}
KC_TEST(p4hom_wrapper_toolhead_moved_errors) {   // :524-537: the first three coordinates of get_position must not change across the template
  /* rig */ act->on_run = [&] { r.th->pos[0] += 1.0; }; KC_CHECK_EQ(hm_err_of([&] { w->probe_prepare(nullptr); }), std::string("Toolhead moved during probe activate_gcode script"));
  deact->on_run = [&] { r.th->pos[1] += 1.0; }; KC_CHECK_EQ(hm_err_of([&] { w->probe_finish(nullptr); }), std::string("Toolhead moved during probe deactivate_gcode script"));
}
KC_TEST(p4hom_probe_helper_move_events_only_for_the_probe_endstop) {   // :203-208
  HmRig r(hm_probe_cfg()); auto w = r.load<PrinterProbe>("probe")->mcu_probe(); auto act = r.macro->templates["activate_gcode"], deact = r.macro->templates["deactivate_gcode"]; HmEndstop other(r.f.mcu());
  HomingMove with(*r.f.printer, {{static_cast<EndstopObject*>(w.get()), "probe"}}), without(*r.f.printer, {{&other, "x"}});
  r.f.printer->send_event("homing:homing_move_begin", EventArgs{{}, &without}); KC_CHECK_EQ(act->runs, 0); r.f.printer->send_event("homing:homing_move_begin", EventArgs{{}, &with}); KC_CHECK_EQ(act->runs, 1);
  r.f.printer->send_event("homing:homing_move_end", EventArgs{{}, &with}); KC_CHECK_EQ(deact->runs, 1);
}
KC_TEST(p4hom_probe_helper_home_rails_and_error_reset) {   // :209-229: the z rail holds the wrapper, the x rail does not; the command_error handler swallows an error of multi_probe_end; needs HO-A (gcm's real home_rails_end and command_error handlers run first)
  HmRig r(hm_probe_cfg("deactivate_on_each_sample: False\n")); r.load<PrinterProbe>("probe"); auto deact = r.macro->templates["deactivate_gcode"];
  auto rails = r.f.printer->lookup_as<ToolHeadImpl>("toolhead")->get_kinematics().rails(); std::vector<std::shared_ptr<PrinterRail>> xs{rails[0]}, zs{rails[2]};
  Homing hs(*r.f.printer);   // contract 4.10: object is the Homing* (empty axes); gcm's handler, registered before the probe's, reads get_axes() through it
  auto ev = [&](const char* n, const std::vector<std::shared_ptr<PrinterRail>>& v) { r.f.printer->send_event(n, EventArgs{{}, &hs, const_cast<void*>(static_cast<const void*>(&v))}); };
  ev("homing:home_rails_begin", xs); ev("homing:home_rails_end", xs); KC_CHECK_EQ(deact->runs, 0);   // the x rail does not hold the wrapper
  ev("homing:home_rails_begin", zs); ev("homing:home_rails_end", zs); KC_CHECK_EQ(deact->runs, 1);   // multi_probe_end raised the probe once
  ev("homing:home_rails_begin", zs); deact->on_run = [] { throw ph::kc::CommandError("x"); }; r.f.printer->send_event("gcode:command_error"); KC_CHECK_EQ(deact->runs, 2);   // the handler ran multi_probe_end and swallowed its error
  deact->on_run = nullptr; ev("homing:home_rails_end", zs); KC_CHECK_EQ(deact->runs, 2);   // the pending flag was cleared: the end event does nothing
}
```
(`EventArgs{{}, &with}` = `values` empty, `object` the pointer, `object2` null.)
- [ ] **Step 2: Run.** `UT 23 p4hom_` ends `48 passed, 6 failed, 0 skipped`.
- [ ] **Step 3: Implement** the bodies as `probe.py:176-229, 501-559` (the `klippy:mcu_identify` handler of plan 2 and the `gcode:command_error` handler of H.5 stay); the wrapper's `probing_move` forwards; `PrinterHoming::probing_move` is declared with its `NotPortedError` body. In `host/test/kc/p3/test_motion_probe.cpp` delete the `send_event` check of line 98 (`homing:home_rails_begin`; H.5 deleted the line 99 check), keep the `klippy:mcu_identify` assertion of line 97, and rewrite the comment of line 96 to "the identify handler is real; the other handlers run after the cut (plan 3 H.5, H.12)". In `host/tools/kc_check_paths.sh` lower the RTTI ratchet literal (find it with `command grep -n dynamic_cast host/tools/kc_check_paths.sh`) by one from the value in this tree (14 to 13; `mvk` lowers its own tree to 10 and the controller resolves the one-line merge conflict to 9, Changes 53); if `host/tools/kc_gate/test_check_paths.sh` pins that literal, edit the pin in the same commit and run `bash host/tools/kc_gate/test_check_paths.sh` (text only). The controller resolves the textual conflict with `mvk`'s literal at the merge so that the merged value is 9 (contract 4.12).
- [ ] **Step 4: Run.** `UT 24 p4hom_` ends `54 passed, 0 failed, 0 skipped` (before the HO-A sync `52 passed, 2 failed, 0 skipped`, the failures exactly `p4hom_cmd_z_offset_apply_probe` and `p4hom_probe_helper_home_rails_and_error_reset` with the texts of the track conventions; the task is closed only after the controller's rerun on that sync); `UP 5 motion_` ends with no failed test (plan 2's `FakeMacro` reaches T0.7's working `load_template_handle` default, X-05; no edit of `motion_testenv.h`); `command grep -c dynamic_cast host/src/kc/motion/probe.cpp` prints `0`; `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.12 probe endstop wrapper runtime and homing helper handlers".

### Task H.13: `homing_move`, `home_rails`, `cmd_G28`, `CartKinematics::home` (needs HO-M and HO-B; program-level tests)

**Files:**
- Create: `host/test/kc/p4/test_hom_g28.cpp`
- Modify: `host/src/kc/motion/homing_move.cpp`, `host/src/kc/motion/homing.cpp`, `host/src/kc/motion/kinematics_home.cpp`, `host/src/kc/motion/homing_impl.h`, `host/test/kc/p4/hom_testenv.h`

**Interfaces:**
- Consumes: contract 4.10 (`homing:*` events and their object pointers), 4.11 (`ToolHead::dwell`, `drip_move`, `set_position`, `get_position`, `flush_step_generation`, `get_last_move_time`), 4.12 (`home_start`, `home_wait`), 4.17 (`CartKinematics::home`, `home_axis`, `Homing::get_axes`, `ToolHeadImpl::move`), 5.2 (tape rows); K/extras/homing.py:75-152, 186-236, 255-287, K/kinematics/cartesian.py:79-98; F3 2.2-2.6, 10; `P4Run` of `p4_testenv.h` (run's, milestone A: `P4Run r(cfg, gcode)`, `r.run()` returns 0 when the run ends `eof_restart` (ignore its value for an `error_exit` program), `r.end()`, `r.tape_lines()`, `r.s_lines()`, `r.k_rows()`); H.11.
- Produces: `HomingMove::homing_move(movepos, speed, probe_pos = false, triggered = true, check_triggered = true)` returning `trigpos`; `Homing::home_rails(rails, forcepos, movepos)`; `PrinterHoming::cmd_G28`; `CartKinematics::home`, `home_axis`; in `hom_testenv.h`: `hm_count(rows, needle)` (the number of rows containing `needle`), `hm_any_row(rows, fn, text)` (a row of that `fn` containing `text`), `hm_s_for_cmd(r, cmd)` and `hm_s_for_all(r, cmd)` (the S line(s) with that `cmd`, file order), `hm_k_has(rows, text)`, `hm_ok(r)` (`KC_CHECK_EQ(r.run(), 0); KC_CHECK_EQ(r.end(), std::string("eof_restart"))`). For the error branches that no G-code program reaches (F3 0.1: in file mode no endstop triggers early and no move fails): `Homing::set_endstops_hook(HomingEndstopsFn)` (declared and defined in H.11; when set, `home_rails` takes its endstop list from the hook instead of `rail.get_endstops()`, `homing.py:195`; the same kind of seam as H.6's `set_probing_hook`, used by tests only), and in `hom_testenv.h` `struct HmHomeRig` (`explicit HmHomeRig(bool debuginput = true)`: `HmRig r(hm_probe_cfg(), nullptr, debuginput)` with the real `ToolHeadImpl` `th` and its `rails` (a copy of `th->get_kinematics().rails()`, a `std::vector<std::shared_ptr<PrinterRail>>`, so `h.rails[0]->get_range()` works); the public `HmEndstop ex(r.f.mcu())` with `ex.make_completion = [&] { return r.f.printer->reactor().completion(); }` and `ex.steppers` filled from `rails[0]->get_steppers()` (the x rail) unless `use_z_rail()` is called (then `rails[2]`, the z rail); the constructor ends with `th->set_position({100., 100., 10., 0.}, {0, 1, 2})`; `std::string go(const std::vector<double>& movepos, bool check_triggered = true)` = `hm_err_of` of `HomingMove(*r.f.printer, {{&ex, "x"}}).homing_move(movepos, 50., false, true, check_triggered)`). `PrinterHoming::manual_home` is NOT ported (no C++ caller: `manual_stepper` is not a plan 3 unit; recorded in the as-built note). Retires `homing.cpp:13`. 9 tests (the sixth is Review Focus 5 of the overview; the seventh and eighth pin the error and retract branches of `homing_move` and `home_rails`; the ninth pins the event objects of contract 4.10, X-04).

- [ ] **Step 1: Write the failing tests** (tests 1-6 each build `P4Run r(cfg, prog)` and call `hm_ok(r)`, except the error program, which calls `r.run()` and checks `r.end()`; tests 7, 8 and 9 use `HmHomeRig`, no program):
```cpp
KC_TEST(p4hom_g28_all_axes_six_moves) {   // F3 10 (PR/f3h1): bare1 G28 is 6 homing moves (T lines 30 = 6 x 5): one trdispatch_mcu_setup, _start, _stop and find_past row per stepper-move; S homed_axes xyz after the line, "" before
  P4Run r(kHmBare, "G90\nG28\n"); hm_ok(r); for (const char* fn : {"trdispatch_mcu_setup", "trdispatch_start", "trdispatch_stop", "stepcompress_find_past_position"}) KC_CHECK_EQ(hm_count(r.tape_lines(), std::string("\"fn\":\"") + fn + "\""), 6);
  CHECK(hm_s_for_cmd(r, "G28").find("\"homed_axes\":\"xyz\"") != std::string::npos); CHECK(hm_s_for_cmd(r, "G90").find("\"homed_axes\":\"\"") != std::string::npos);
}
KC_TEST(p4hom_g28_axis_selection_and_homed_axes_progress) {   // F3 1 f3h2: G28 X, G28 X, G28 Y, G28 Z, G28 X Z = 12 moves (T2 30, T5 10, T8 20); F3 2.6: homed x, x, xy, xyz, xyz
  P4Run r(kHmBare, "G90\nG28 X\nG28 X\nG28 Y\nG28 Z\nG28 X Z\n"); hm_ok(r); KC_CHECK_EQ(hm_count(r.tape_lines(), "\"fn\":\"trdispatch_start\""), 12); std::vector<std::string> g = hm_s_for_all(r, "G28"); KC_CHECK_EQ(g.size(), (size_t)5);
  const char* want[5] = {"x", "x", "xy", "xyz", "xyz"}; for (int i = 0; i < 5; i++) CHECK(g[i].find(std::string("\"homed_axes\":\"") + want[i] + "\"") != std::string::npos);
}
KC_TEST(p4hom_g28_axis_order_is_always_xyz) {   // Review Focus 5, homing.py:269-287: the axes are collected by walking "XYZ" and testing presence, so neither the order nor a value ("X10", an empty "Z") changes the program
  P4Run a(kHmBare, "G90\nG28 X Y Z\n"); hm_ok(a); P4Run b(kHmBare, "G90\nG28 Z Y X\n"); hm_ok(b); P4Run c(kHmBare, "G90\nG28 Y0 Z X10\n"); hm_ok(c);
  CHECK(b.tape_lines() == a.tape_lines()); CHECK(c.tape_lines() == a.tape_lines());   // the same rows, the same virtual times (the three programs have the same three counted lines)
  CHECK(b.s_lines() == a.s_lines() && c.s_lines() == a.s_lines()); KC_CHECK_EQ(hm_count(a.tape_lines(), "\"fn\":\"trdispatch_start\""), 6);
}
KC_TEST(p4hom_g28_max_endstop_and_zero_retract) {   // F3 2.4 PR/f3h7 on bare_hmax: X forcepos -100 and homepos 200, Y retract 0 is one move: 2 + 1 + 2 = 5 moves
  P4Run r(hm_hmax_cfg(), "G90\nG28 X Y Z\n"); hm_ok(r); auto t = r.tape_lines(); KC_CHECK_EQ(hm_count(t, "\"fn\":\"trdispatch_start\""), 5);
  CHECK(hm_any_row(t, "trapq_set_position", "-0x1.9000000000000p+6")); CHECK(hm_any_row(t, "trapq_set_position", "0x1.9000000000000p+7")); CHECK(hm_any_row(t, "trapq_set_position", "0x1.2c00000000000p+8"));   // -100, 200, 300
}
KC_TEST(p4hom_g28_then_move_of_an_unhomed_axis) {   // F3 0.11 PR/f3h4 (h06): after G28 X only x is homed, the Y move fails, the run ends error_exit
  P4Run r(kHmBare, "G90\nG28 X\nG1 Y10 F6000\n"); r.run(); KC_CHECK_EQ(r.end(), std::string("error_exit")); CHECK(hm_k_has(r.k_rows(), "!! Must home axis first: 0.000 10.000 0.000 [0.000]"));
}
KC_TEST(p4hom_query_endstops_and_m119_after_homing) {   // F3 0.10 PR/f3h1: both commands print the raw row; S last_query holds Int zeros
  P4Run r(kHmBare, "G90\nG28\nQUERY_ENDSTOPS\nM119\n"); hm_ok(r); KC_CHECK_EQ(hm_count(r.k_rows(), "x:open y:open z:open"), 2);
  CHECK(hm_s_for_cmd(r, "M119").find("\"query_endstops\":{\"last_query\":{\"x\":0,\"y\":0,\"z\":0}}") != std::string::npos);
}
KC_TEST(p4hom_homing_move_error_texts_and_first_error_wins) {   // homing.py:100-152, 205-225 (F3 0.1, 0.11: unreachable in a G-code program, so scripted through HmEndstop::on_home_wait on the real toolhead): every text, the precedence, the final raise
  const std::vector<double> in = {110., 100., 10., 0.}, out = {500., 100., 10., 0.};   // inside the x range, beyond position_max
  { HmHomeRig h; h.ex.on_home_wait = [](double) { return 0.0; }; KC_CHECK_EQ(h.go(in), std::string("No trigger on x after full movement"));
    HmHomeRig q; q.ex.on_home_wait = [](double) { return 0.0; }; KC_CHECK_EQ(q.go(in, false), std::string("")); }   // check_triggered false: a zero trigger time is no error
  { HmHomeRig h; h.ex.on_home_wait = [](double) -> double { throw ph::kc::CommandError("boom"); }; KC_CHECK_EQ(h.go(in), std::string("Error during homing x: boom"));
    HmHomeRig g; g.ex.on_home_wait = [](double) -> double { throw ph::gc::CommandError("gboom"); }; KC_CHECK_EQ(g.go(in), std::string("Error during homing x: gboom")); }   // both command-error types, D9
  { HmHomeRig h; h.ex.on_home_wait = [](double) -> double { throw ph::kc::CommandError("boom"); }; CHECK(h.go(out).rfind("Error during homing move: Move out of range", 0) == 0);   // the drip_move error is first: the home_wait error and the zero trigger after it do not replace it
    HmHomeRig q; q.ex.on_home_wait = [](double) { return 0.0; }; CHECK(q.go(out).rfind("Error during homing move: Move out of range", 0) == 0); }
  { HmHomeRig h; h.r.f.printer->register_event_handler("homing:homing_move_end", "<anon>", [](const EventArgs&) { throw ph::kc::CommandError("end boom"); }); KC_CHECK_EQ(h.go(in), std::string("end boom"));   // :145-149 the end-event error is the error when there is none yet
    HmHomeRig q; q.r.f.printer->register_event_handler("homing:homing_move_end", "<anon>", [](const EventArgs&) { throw ph::kc::CommandError("end boom"); }); q.ex.on_home_wait = [](double) { return 0.0; }; KC_CHECK_EQ(q.go(in), std::string("No trigger on x after full movement")); }   // ...and loses against an earlier one
  { HmHomeRig h; h.ex.on_home_wait = [](double) { return 0.0; }; bool typed = false; try { HomingMove m(*h.r.f.printer, {{&h.ex, "x"}}); m.homing_move(in, 50.); } catch (const ph::kc::CommandError&) { typed = true; } CHECK(typed); }   // :150-151 the final raise is ph::kc::CommandError
}
KC_TEST(p4hom_home_rails_still_triggered_after_retract) {   // homing.py:205-217 with check_no_movement (:153-159): the second homing that never moved; the body runs only without debuginput
  auto run = [](bool debuginput) { HmHomeRig h(debuginput); h.ex.on_home_wait = [&h](double) { return h.ex.last_start_time; };   // the trigger time is the start of the move: positive (get_last_move_time adds the start buffer) and before the first step
    Homing hs(*h.r.f.printer); hs.set_axes({0}); hs.set_endstops_hook([&h] { return std::vector<std::pair<EndstopObject*, std::string>>{{&h.ex, "x"}}; });
    auto rg = h.rails[0]->get_range(); HomeAxisPositions hp = home_axis_positions(0, h.rails[0]->get_homing_info(), rg.first, rg.second);
    return hm_err_of([&] { hs.home_rails({h.rails[0]}, hp.forcepos, hp.homepos); }); };
  KC_CHECK_EQ(run(false), std::string("Endstop x still triggered after retract")); KC_CHECK_EQ(run(true), std::string(""));   // with debuginput check_no_movement is None: the same program completes (the over_steps branch of the first homing runs too)
}
KC_TEST(p4hom_home_rails_events_carry_homing_and_rails) {   // contract 4.10, homing.py:188, 225: both events send (homing_state, rails): object = the Homing*, object2 = the rails vector; gcm's _handle_home_rails_end reads get_axes() through object
  HmHomeRig h; h.ex.on_home_wait = [&h](double) { return h.ex.last_start_time; }; Homing hs(*h.r.f.printer); hs.set_axes({0}); hs.set_endstops_hook([&h] { return std::vector<std::pair<EndstopObject*, std::string>>{{&h.ex, "x"}}; });
  std::vector<std::string> seen; std::vector<const void*> objs; std::vector<int> axes; std::vector<size_t> nrails;
  for (const char* n : {"homing:home_rails_begin", "homing:home_rails_end"}) h.r.f.printer->register_event_handler(n, "<anon>", [&, n](const EventArgs& a) { seen.push_back(n); objs.push_back(a.object); axes = static_cast<Homing*>(a.object)->get_axes(); nrails.push_back(a.object2 ? static_cast<const std::vector<std::shared_ptr<PrinterRail>>*>(a.object2)->size() : 0); });
  auto rg = h.rails[0]->get_range(); HomeAxisPositions hp = home_axis_positions(0, h.rails[0]->get_homing_info(), rg.first, rg.second);
  KC_CHECK_EQ(hm_err_of([&] { hs.home_rails({h.rails[0]}, hp.forcepos, hp.homepos); }), std::string(""));   // debuginput: completes, as test 8's run(true)
  KC_CHECK_EQ(seen, (std::vector<std::string>{"homing:home_rails_begin", "homing:home_rails_end"})); CHECK(objs.size() == 2 && objs[0] == &hs && objs[1] == &hs);
  KC_CHECK_EQ(axes, (std::vector<int>{0})); KC_CHECK_EQ(nrails, (std::vector<size_t>{1, 1}));
}
```
- [ ] **Step 2: Run.** `UT 25 p4hom_` ends `54 passed, 9 failed, 0 skipped` (`PrinterHoming.cmd_G28: plan 3` ends each run; tests 7-9 end with `HomingMove.homing_move: plan 3` or `Homing.home_rails: plan 3`, the H.11 stubs).
- [ ] **Step 3: Implement** `homing_move` in the order of `homing.py:75-152` and the rows of F3 2.3: the begin event, `flush_step_generation`, the `kin_spos` map in `kin.get_steppers()` order, the `StepperPosition`s, `get_last_move_time`, per endstop `calc_endstop_rate` then `home_start(print_time, ENDSTOP_SAMPLE_TIME, ENDSTOP_SAMPLE_COUNT, rest_time, triggered)`, `multi_complete`, `dwell(HOMING_START_DELAY)` (the constants of `homing.py:8-10`: `HOMING_START_DELAY` 0.001, `ENDSTOP_SAMPLE_TIME` 0.000015, `ENDSTOP_SAMPLE_COUNT` 4), `drip_move` inside a catch that sets `error = "Error during homing move: " + text`, `get_last_move_time`, `home_wait` per endstop with the texts `"Error during homing <name>: <text>"` and `"No trigger on <name> after full movement"`, `flush_step_generation`, `note_home_end`, the `probe_pos` and non-probe branches exactly (the over_steps branch stays, unreachable in file mode, F3 0.1; test 8 reaches it through the endstop seam), the end event inside its own catch (an error there becomes `error` only while `error` is still empty), a final raise as `ph::kc::CommandError`; the three catches (`drip_move`, `home_wait`, the end event) take both command-error types through `command_error_text` (track conventions) and the first error wins, each later one only when `error` is empty; `calc_toolhead_pos` adds `double(offset) * step_dist` to each stepper's commanded position in `kin.get_steppers()` order, then `kin.calc_position`, three elements plus `thpos[3]`; `home_rails` per `:186-236`, sending both `homing:home_rails_begin` and `homing:home_rails_end` with `EventArgs{{}, this, &rails}` (`object` = this `Homing*`, `object2` = the rails vector, contract 4.10; gcm's handler dereferences `object`), while `homing_move` sends `homing:homing_move_begin` and `_end` with `this` (a `HomingMove*`) as `object` (the retract branch ends `"Endstop <name> still triggered after retract"` when `check_no_movement()` returns a name, a command error; the endstop list comes from `rail.get_endstops()` unless `set_endstops_hook` is set); `cmd_G28` per `:269-287` (presence test `get_opt(axis).has_value()`) inside `run_guarded`; `CartKinematics::home` and `home_axis` (`home_axis_positions`, then `home_rails({rail}, forcepos, homepos)`).
- [ ] **Step 4: Run.** `UT 26 p4hom_` ends `63 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.13 homing moves, home_rails, G28 and the kinematics home hooks".

### Task H.14: `PrinterHoming::probing_move` and the probe programs (needs HO-M and HO-B)

**Files:**
- Create: `host/test/kc/p4/test_hom_probe_it.cpp`
- Modify: `host/src/kc/motion/homing.cpp` (H.12 declared `PrinterHoming::probing_move` and made the wrapper forward to it)

**Interfaces:**
- Consumes: H.12, H.13; contract 4.11 (`GCodeTemplate` with the empty text runs one counted empty line: sta's body), D31; K/extras/homing.py:255-268; F3 0.4, 0.5, 0.11, 5.1, 5.2, 10; `P4Run`, the helpers of H.13.
- Produces: the body of `PrinterHoming::probing_move(EndstopObject& mcu_probe, const std::vector<double>& pos, double speed)` (H.12's stub; a `HomingMove` on `{{&mcu_probe, "probe"}}`, `homing_move(pos, speed, true)`, the text `Probing failed due to printer shutdown` for a command error during shutdown, then `Probe triggered prior to movement` when `check_no_movement` is set); `ProbeEndstopWrapper::probing_move` calls it (since H.12); the `except command_error` of the Python catches both command-error types through `command_error_text` (track conventions). 6 tests (the fifth and sixth pin the two texts that no program reaches, with `HmHomeRig` of H.13).

- [ ] **Step 1: Write the failing tests** (tests 1-4: `P4Run r(hm_probe_cfg(), prog);` then `hm_ok(r)` as H.13, except the error program; tests 5 and 6: `HmHomeRig`):
```cpp
KC_TEST(p4hom_probe_z_homing_counted_lines) {   // F3 0.5, 10 (PR/f3p5): G28 Z through the probe = 2 moves x 2 empty template lines; the EOF line is the fifth blank
  P4Run r(hm_probe_cfg(), "G90\nG28 Z\n"); hm_ok(r); KC_CHECK_EQ(hm_count(r.s_lines(), "\"cmd\":\"\",\"status\""), 5); KC_CHECK_EQ(hm_count(r.tape_lines(), "\"ev\":\"GLINE\""), 7); KC_CHECK_EQ(hm_count(r.tape_lines(), "\"fn\":\"trdispatch_start\""), 2);   // G90, G28, 4 blanks, EOF
}
KC_TEST(p4hom_probe_result_bits_status_and_k_rows) {   // F3 5.1, 5.2 (PR/f3p1): the first probe lands on z = position_min = -5.0 exactly
  P4Run r(hm_probe_cfg(), "G90\nG28\nG1 X100 Y100 F6000\nPROBE\n"); hm_ok(r); CHECK(hm_k_has(r.k_rows(), "// probe at 100.000,100.000 is z=-5.000000")); CHECK(hm_k_has(r.k_rows(), "// Result is z=-5.000000"));
  CHECK(hm_s_for_cmd(r, "PROBE").find("\"probe\":{\"name\":\"probe\",\"last_query\":false,\"last_z_result\":{\"f\":\"-0x1.4000000000000p+2\"}}") != std::string::npos);
}
KC_TEST(p4hom_probe_accuracy_and_query_probe_rows) {   // F3 5.1, 10: 3 samples after G28 and PROBE = 10 homing moves in all; QUERY_PROBE makes last_query the Int 0
  P4Run r(hm_probe_cfg(), "G90\nG28\nG1 X100 Y100 F6000\nPROBE\nQUERY_PROBE\nPROBE_ACCURACY SAMPLES=3\n"); hm_ok(r); KC_CHECK_EQ(hm_count(r.tape_lines(), "\"fn\":\"trdispatch_start\""), 10);
  CHECK(hm_k_has(r.k_rows(), "// probe: open")); CHECK(hm_k_has(r.k_rows(), "// PROBE_ACCURACY at X:100.000 Y:100.000 Z:-5.000 (samples=3 retract=2.000 speed=5.0 lift_speed=20.0)"));
  CHECK(hm_k_has(r.k_rows(), "// probe accuracy results: maximum -5.000000, minimum -5.000000, range 0.000000, average -5.000000, median -5.000000, standard deviation 0.000000")); CHECK(hm_s_for_cmd(r, "QUERY_PROBE").find("\"last_query\":0") != std::string::npos);
}
KC_TEST(p4hom_probe_error_chain_continues_to_the_end) {   // contract 6.3 h10; F3 0.11 (f3e1, f3e2, f3e7): each error answers "!! <text>", the batch goes on, the run ends error_exit
  P4Run r(hm_probe_cfg(), "G90\nPROBE\nPROBE_ACCURACY SAMPLES=0\nPROBE PROBE_SPEED=0\nG28 X Y\nPROBE\n"); r.run(); KC_CHECK_EQ(r.end(), std::string("error_exit")); std::vector<std::string> k = r.k_rows(); size_t at = 0;
  for (const char* t : {"!! Must home before probe", "!! Error on 'PROBE_ACCURACY SAMPLES=0': SAMPLES must have minimum of 1", "!! Error on 'PROBE PROBE_SPEED=0': PROBE_SPEED must be above 0.0", "!! Must home before probe"}) { bool f = false; for (; at < k.size() && !f; at++) f = k[at].find(t) != std::string::npos; CHECK(f); }   // in this order
}
KC_TEST(p4hom_probing_move_prior_to_movement) {   // homing.py:255-268 with check_no_movement (:153-159); F3 0.1: unreachable in a program, so the trigger time is scripted to the start of the move; the check runs its body only without debuginput
  auto run = [](bool debuginput, bool early) { HmHomeRig h(debuginput); h.use_z_rail(); if (early) h.ex.on_home_wait = [&h](double) { return h.ex.last_start_time; };
    auto hg = h.r.f.printer->lookup_as<PrinterHoming>("homing"); std::vector<double> epos; std::string err = hm_err_of([&] { epos = hg->probing_move(h.ex, {100., 100., 5., 0.}, 5.); }); return std::make_pair(err, epos.size()); };
  KC_CHECK_EQ(run(false, true).first, std::string("Probe triggered prior to movement")); auto full = run(false, false); KC_CHECK_EQ(full.first, std::string("")); KC_CHECK_EQ(full.second, (size_t)4);   // a full move: the end position has four elements
  KC_CHECK_EQ(run(true, true).first, std::string(""));   // debuginput: check_no_movement is None and the same early trigger passes
}
KC_TEST(p4hom_probing_move_shutdown_text) {   // :255-262 over :100-152: a command error during shutdown is replaced; outside shutdown it propagates with the homing_move text (either command-error type)
  HmHomeRig h; h.use_z_rail(); h.ex.on_home_wait = [&h](double) -> double { h.r.f.printer->invoke_shutdown("m"); throw ph::kc::CommandError("Communication timeout during homing"); }; auto hg = h.r.f.printer->lookup_as<PrinterHoming>("homing");
  KC_CHECK_EQ(hm_err_of([&] { hg->probing_move(h.ex, {100., 100., 5., 0.}, 5.); }), std::string("Probing failed due to printer shutdown"));
  HmHomeRig q; q.use_z_rail(); q.ex.on_home_wait = [](double) -> double { throw ph::gc::CommandError("Communication timeout during homing"); }; auto qg = q.r.f.printer->lookup_as<PrinterHoming>("homing");
  KC_CHECK_EQ(hm_err_of([&] { qg->probing_move(q.ex, {100., 100., 5., 0.}, 5.); }), std::string("Error during homing probe: Communication timeout during homing"));
}
```
- [ ] **Step 2: Run.** `UT 27 p4hom_` ends `63 passed, 6 failed, 0 skipped` (`PrinterHoming.probing_move: plan 3`).
- [ ] **Step 3: Implement** `probing_move` per `homing.py:255-268` (the `except command_error` takes both command-error types; the shutdown text replaces the error only when `printer.is_shutdown()`; then `Probe triggered prior to movement` when `check_no_movement()` is set), replacing H.12's `NotPortedError` body; the wrapper's `probing_move` already forwards (H.12).
- [ ] **Step 4: Run.** `UT 28 p4hom_` ends `69 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 H.14 probing_move and the probe programs".

### Task H.15: Merge-readiness check and the as-built note (contract 2.1 last paragraph, 8.3, 8.4, 3.8, 7.1)

**Files:**
- Create: `docs/dev/kc-as-built-p4-hom.md`

**Interfaces:**
- Consumes: everything above; contract 2.1 (what must pass before the merge), 8.3 (G6 lines), 8.4 (partial stages), 7.1 (shell bookkeeping), 3.8, Q2; `docs/dev/kc-as-built-p4-base.md` (T0.1's counts).
- Produces: the verdicts below and the note.

- [ ] **Step 1: The units.** `JW JT --name s2-p4-hom-final --target kc_t0_tests --target kc_p2_tests --target kc_p3_tests --target kc_p4_tests --run 'for e in kc_t0_tests kc_p2_tests kc_p3_tests kc_p4_tests; do echo "== $e"; ./$e | tail -n 1; done; ./kc_p4_tests p4hom_ | tail -n 1; ./kc_p4_tests --list | grep -c ^p4hom_; ./kc_p4_tests --list | grep -vc ^p4hom_'`: the three counts equal T0.1's (`6`, `67` and `337` passed, 0 failed, 0 skipped); `kc_p4_tests` ends `<69 + t> passed, 0 failed, 0 skipped` with t the last number printed (the listed names that are not this track's: the two `p4t0_` names and the tests of the tracks that HO-A, HO-M and HO-B put in the branch); the `p4hom_` filter prints `69 passed, 0 failed, 0 skipped` and the list count is `69` (H.1 3, H.2 4, H.3 3, H.4 3, H.5 5, H.6 6, H.7 3, H.8 5, H.9 3, H.10 5, H.11 8, H.12 6, H.13 9, H.14 6). Then `JV JT --name s2-p4-hom-final-p1 --target kc_p1_tests --run './kc_p1_tests | tail -n 1; ./kc_p1_tests --list | grep -c ^pynum_'` ends `<132 + p> passed, 0 failed, 0 skipped` with p the last number printed (T0.1's 131 plus T0.3's PR9 test, plus the `pynum_` tests of NU.1 and NU.2 that exchange X5 carried through `mod` into the HO-B merge; `0` when they are not in the branch): `kc_p1_tests` needs `/shared` for its two W1 replay tests, so its whole-executable count runs on `jogelab-vm`, never on jogewindows.
- [ ] **Step 2: Sanitizers.** `JW JT --name s2-p4-hom-san --target kc_p4_tests --run 'cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo "asan-init kc_p4_tests $(nm kc_p4_tests | grep -c __asan_init)" && ./kc_p4_tests p4hom_ 2>&1 | tail -n 3'`: `asan-init kc_p4_tests` above 0, last line `69 passed, 0 failed, 0 skipped`, no `AddressSanitizer` or `runtime error:` line.
- [ ] **Step 3: Guard and shells.** `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok` (the RTTI ratchet one lower, H.12); `command grep -n "motion_shell_handler\|motion_shell_event\|NotPortedError(" host/src/kc/motion/homing.cpp host/src/kc/motion/homing_move.cpp host/src/kc/motion/kinematics_home.cpp host/src/kc/motion/query_endstops.cpp host/src/kc/motion/probe.cpp host/src/kc/motion/probe_session.cpp host/src/kc/motion/probe_points.cpp host/src/kc/motion/manual_probe.cpp | wc -l` prints `6` (`PROBE_CALIBRATE`, `ProbePointsHelper._manual_probe_start` and the four `manual_probe` commands, all plan 4: 13 plan 3 sites retired, 5 renumbered, 1 added; the interim `NotPortedError` bodies of H.5 `_raise_probe`, H.6 `ProbeEndstopWrapper.probing_move`, H.11 `HomingMove.homing_move` and `Homing.home_rails`, and H.12 `PrinterHoming.probing_move` are all replaced by H.12, H.13 and H.14, so none is left in the count); `UP 6 motion_` and `UP 7 misc_` end with no failed test.
- [ ] **Step 4: The G4 config phase is unchanged** (the track edits constructors only through private members): `KG G4 --only 4,5,6,11` prints no `[FAIL` and each stage ends in an `[ok]` line.
- [ ] **Step 5: Branch gate (HO-B is in the branch, and so is the gate track's `g6.sh` through the controller's sync of `stage2-core` into `s4-hom`: contract 2.2, overview row 10).** `KG G6 --branch` on the clean committed tree ends `GATE G6: PASS (partial: ...)` and prints: `g6 inputs: <N> scenarios [ok]`; `g6 unit p4hom: 69 passed, 0 failed, 0 skipped [ok]` and the `p4t0` line (the other groups print `needs <token>` on a branch whatever the history holds, 8.4); `g6 pi: 10 private homes built [ok]`; `g6 run <id>: end=<end> lines=<n> s=<n> t=<n> [ok]` for `h01`-`h10`; `g6 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]`; per scenario `kc_cmp: PASS channels=m,t,s classes=<...> s-objects=toolhead,gcode_move,extruder,query_endstops` (`h07`-`h10`: `...,query_endstops,probe`) and a `kc_cmp m T<n> <c>/<c> [ok]` line for every `T<n>` class of the reference; `g6 compare: 10 of 10 scenarios equal [ok]`; `g6 san run h01 [ok]`, `g6 san run h07 [ok]`; `paths` and `old` `[ok]`. With the base's stub `g6.sh` every stage prints `partial (needs the gate track) [ok]`: the task then stops and reports a cross-track need (no verdict is taken without the script). A scenario that differs is fixed on this branch before the merge request, never excused; `h05` and `h07`-`h10` exercise the retract and probe paths. The first verdict of the merged tree (G6, milestone C) is the controller's.
- [ ] **Step 6: Write `docs/dev/kc-as-built-p4-hom.md`**: frozen interfaces (the bodies of H.1-H.14 with their Python lines; the public additions to `probe_impl.h` (`ProbeParams`, `ProbingFn`, `set_probing_hook`, `cmd_helper()`, `session()`, `run_single_probe`, `calc_probe_z_average`), `homing_impl.h` (`HomeAxisPositions`, `RetractPlan`, `calc_endstop_rate`, `multi_complete`, `StepperPosition`, `HomingMove`, `Homing` with `set_endstops_hook`, `run_guarded`, `PrinterHoming::probing_move`, `command_error_text`), `ProbeCommandHelper::bind`, `ProbeSessionHelper::push_result_for_test`, `ProbeEndstopWrapper::multi_probe_begin`, `multi_probe_end`, `probing_move`, `probe_points_impl.h`; `hom_testenv.h`); measured numbers (the counts of steps 1-5 and the T-line counts per scenario); retired, renumbered and added shells (the 13, the 5, the 1; the three plan 2 test lines edited, the cast removed, the ratchet literal lowered); deviations (`PrinterHoming::manual_home` is not ported: no C++ caller; `Homing::get_trigger_position`, `set_stepper_adjustment` and `set_homed_position` (`homing.py:173-176, 184-185`) are not ported: their callers are plan 4 units (`ratos_homing`, the TMC endstop phase); the `query_endstop is None` branch of `cmd_QUERY_PROBE` (`probe.py:71-72`) is ported and reached only through the test seam `query_endstop = nullptr`, since every plan 3 probe passes one; plan 2's `motion_testenv.h` is not edited: its `FakeMacro` reaches T0.7's working `load_template_handle` default (X-05); the two-endstop branch of `multi_complete` is ported and only its identity and pending state are tested, no reference reaches it; the probing move of `ProbeSessionHelper` goes through a hook that unit tests use; `Homing::set_endstops_hook`, `HmRig`'s `debuginput` argument and `HmEndstop::on_home_wait` are test seams for the error branches that no program reaches; contract 4.17 `start_probe` takes a const reference; the seam branch is before the session check because `surface.py` replaces the whole method); UNVERIFIED carried forward (`deactivate_on_each_sample: False` and an inverted endstop pin have no reference, F3 11; `-0.000000` in a `%.6f`; the over_steps branch, whose only exercise is the scripted unit test `p4hom_home_rails_still_triggered_after_retract`). Commit (`git add docs/dev/kc-as-built-p4-hom.md`), subject "kc: plan 3 H.15 hom as-built note and merge readiness"; then, on the clean committed tree (the Global Constraint: a docs-only commit reruns only the `paths` stage), `KG G6 --branch --only 8` prints its `paths` line `[ok]` (G6 stage 8) and `KG G5 --branch --only 10,11` its `paths` and `old` lines `[ok]` (G5 stages 10 and 11), each `paths` head naming this commit. **After this task is reviewed and committed the controller can merge the second part of `hom` (HO-C, with the G6 verdict of the merged tree).**
