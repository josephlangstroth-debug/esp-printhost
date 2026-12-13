# Stage 2 Plan 3, mva track (Move, look-ahead queue, toolhead flush chain)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build `Move`, the look-ahead queue and the toolhead flush chain with the four toolhead commands.

**Architecture:** `ToolHeadImpl`'s private chain (advance, check_pause, priming, flush handler, process_moves) is ported line by line behind fakes; the A-set (MA.1-MA.5) is what every run's EOF tail needs, the rest merges with `mvk` and `mve` before HO-M.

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

## Track mva

Branch `s4-mva` in `/home/joseph/klipper-esp32-full/wt-s4-mva` (contract 2.1), forked at HO-0 from `stage2-core`. The track delivers `Move`, `LookAheadQueue` (the planner), the toolhead flush chain and the `ToolHead` runtime of `toolhead.py` 14-191, 297-456, 458-612, 619-675: `move`, `dwell`, `wait_moves`, `drip_move`, `manual_move`, `set_position`, `check_busy`, the two timers, `get_status`, `note_mcu_movequeue_activity`, `G4`, `M400`, `SET_VELOCITY_LIMIT`, `M204`; it retires 9 plan 2 shells of `toolhead.cpp` (contract 7.1).
A-set (merged at milestone A): MA.1 to MA.5 (`dwell`, `wait_moves`, `_advance_move_time`, `_check_pause`, the two timers, `note_mcu_movequeue_activity`, `check_busy`, `get_status`); **after MA.5 is reviewed and committed the controller can merge the A-set** (the EOF tail of every run calls `get_last_move_time`, `dwell` and `wait_moves`). The rest, MA.6 to MA.14, is the second merge, together with `mvk` and `mve` at HO-M.
Hand-offs it waits for: none for MA.1 to MA.12 (tests use the fake extruder `MvExtruder`, queue extrude-only moves through `ToolHead::move` and kinematic `Move` objects only into the queue, so no kinematics, `motor_enable` or `set_digital` body is called); MA.13 needs HO-A (the sync that brings the other A-sets) and exchange X3 of contract 2.2 (the controller merges the reviewed `s4-mvk` after MK.9 into the branch) (`CartKinematics::set_position`, `check_move`, `get_status`, `motor_enable`, `set_digital`): `mva` therefore merges after `mvk` (the controller merges `mvk`, `mva`, `mve` in that order, overview step 7). It hands the flush chain and `Move` to `mod`, `hom`, `msh` at HO-M (contract 2.2, Changes 76); `run`'s EOF tail and `gcm` use the A-set at HO-A; nobody needs the A-set before HO-A.
Gate that closes it: the `p4mva_` group (59 tests), `paths` and `old` of G5 on the branch, then HO-M and milestone B on the merged tree (contract 2.1 last paragraph, 8.4; MA.14).

Track conventions (every task). Cluster jobs only (the owner's rule: every compile, test, reference run and batch job runs on the jogelab cluster over all capable nodes, never on the 2-core laptop); the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash -n` and text filters (`sed`, `awk`, `cmp`, `diff`, `sort`, `wc`, `tr`; write `command grep`, plain `grep` appears only inside run strings); never python (not even `python3 --version`), cmake, ninja, a compiler or a test executable. Run from `/home/joseph/klipper-esp32-full/wt-s4-mva`. Shorthands, written out literally: `JT` = `host/tools/jogelab-test.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000` (musl, every unit run); `UT <n> <filter>` = `JW JT --name s2-p4-mva-ut --target kc_p4_tests --run './kc_p4_tests <filter>'`; `UP <n> <filter>` = the same with `kc_p3_tests` and name `s2-p4-mva-ut` (plan 2 regressions); `KG <args>` = `GATE_PREFIX=s2-p4-mva- bash host/tools/kc_gate.sh --track p4 <args>`. Job names are `s2-p4-mva-<what>` (contract 2.1); a measurement that is no part of a gate uses `s2-p4-mva-meas-<what>`. A C++ unit run passes when its last line is `<k> passed, 0 failed, 0 skipped` with k the number of tests the task names (the registry filter is a SUBSTRING match, so every name holds `p4mva_` once at position 0 and the unit word after it; exit 77 is a failure); because the skeleton holds throwing stubs, a first run builds and fails with a check line or the stub's `NotPortedError` text (`ToolHead.dwell: plan 3`), not a link error, unless the step says otherwise. A Python unittest run (none is planned here) passes when its last line is exactly `OK` with no skipped test. Run strings hold no single quote (the shell wraps them in single quotes; inner quotes are double). Test files keep every helper in an anonymous namespace (contract 3.7); the shared helpers are in `host/test/kc/p4/mva_testenv.h` (MA.1), every name prefixed `Mv`, `mv_` or `kMv`; from MA.7 on a test body starts with `MvRig r; auto& f = r.f; auto& th = r.th; auto& ex = r.ex;` (MA.1: the fixture, its toolhead and a `MvExtruder` already installed with `set_extruder(ex, 0.)`), and `th`, `f`, `ex` in a snippet are those names; `KC_CHECK_EQ` binds its first argument with `auto&&`, so never index a vector that a function returns inside it (bind first). Times that Python builds as `(a - d) + d` are asserted with `fabs(x - y) < 1e-9` unless a tape value is cited (then `KC_CHECK_BITS_EQ` with the hex of the tape; bit equality of everything else is the G5 compare's job). Numerics: every `min`, `max`, `**2`, `sqrt`, `sum` and division of `toolhead.py` goes through `pynum::py_min`, `py_max`, `py_pow2`, `py_sqrt`, `py_sum`, `py_div`; products and sums are written in Python's order (left to right, no regrouping; the core builds with `-ffp-contract=off`). Timers and events are used only through `printer_.register_timer`, `update_timer`, `unregister_timer` and `send_event` (they write the E rows). A branch that the file-output mode never reaches (`can_pause_` true: the pausing branches of `_check_pause`, `wait_moves`, `_update_drip_move_time`) is written as `throw NotPortedError("<Class.method>: pause", 5)` and has no test (unreachable: `can_pause_` is `!is_fileoutput()` and every kc run is file output). Contract rules 4, 6 and 7 hold for every code text (no marker word; none of the rule-6 words in `host/include/ph/kc` and `host/src/kc`, no `catch (...)` there, no `dynamic_cast`; no personal name or LAN address). New C++ files start with `// SPDX-License-Identifier: GPL-3.0-only`. Commits: `git commit -m "kc: MA.<n> <title>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed.

### Task MA.1: Test environment and the toolhead accessors

**Files:**
- Create: `host/test/kc/p4/mva_testenv.h`, `host/test/kc/p4/test_mva_env.cpp`
- Modify: `host/src/kc/motion/toolhead_impl.h`

**Interfaces:**
- Consumes: contract 3.7, 4.17 (`ToolHeadImpl`, `MotionExtruder`, `Move`), 3.1 (`p4_testenv.h`: its `TestHostEnv` copy; copy `load_text` from `host/test/kc/p3/p3_testenv.h` if `p4_testenv.h` lacks it); the model `host/test/kc/p3/motion_testenv.h` (plan 2's fixture; another executable's directory, so it is copied, never included).
- Produces: in `toolhead_impl.h` public const accessors `need_check_pause()`, `check_stall_time()`, `print_stall()` (int), `last_flush_time()`, `min_restart_time()`, `need_flush_time()`, `step_gen_time()`, `do_kick_flush_timer()`, `const TimerPtr& flush_timer()`, `const TimerPtr& priming_timer()` (keep a name that T0.7 already declared), over the private member `TimerPtr priming_timer_;` (null) that this task declares next to `flush_timer_` (MA.3 registers and resets it); in `mva_testenv.h` (anonymous namespace): `kMvCfg` (= `kMvMcu + "[idle_timeout]\n" + kMvProbe + kMvPrinter + kMvStepperX/Y/Z`, the `kSections` of `test_motion_toolhead.cpp`), `MvFixture` (the members of `MotionFixture` plus `std::shared_ptr<ToolHeadImpl> th()`), `MvExtruder : MotionExtruder` (public `std::string name`, `int check_calls`, `std::string throw_text` (non-empty: `check_move` throws `CommandError(throw_text)`), `double calc_value` (NaN = return `move.max_cruise_v2`), `std::vector<MvMoveRec> moves` of `{print_time, accel_t, cruise_t, decel_t, start_v, cruise_v}` recorded by `move()`, `get_name()` returns `name`), `mv_spy(ToolHeadImpl&)` (registers a step generator, returns `std::shared_ptr<std::vector<double>>` of its `flush_time` arguments), `mv_evs(f, n0)` (= `evs(delta(f, n0))`), `mv_count(rows, text)` (number of equal rows), `mv_what_of(fn)` (the `what()` of a thrown `std::exception`, `""` when none), `MvRig` (members `MvFixture f{kMvCfg, true}`, `std::shared_ptr<ToolHeadImpl> th`, `MvExtruder ex`; the constructor installs `ex`), `Move* mv_add_x(ToolHeadImpl&, double x0, double x1, double speed)` (builds the kinematic `Move` from `{x0,0,0,0}` to `{x1,0,0,0}`, appends it with `lookahead().add_move`, returns the raw pointer), `Move* mv_add_e(ToolHeadImpl&, double e, double speed)` (the extrude-only `Move` from `{0,0,0,0}` to `{0,0,0,e}`), `std::unique_ptr<Move, MoveDelete> mv_move(ToolHeadImpl&, start, end, speed)` (both vectors of four); the three `Move` helpers include `host/src/kc/motion/move.h` (T0.7) and throw the stub's `NotPortedError` until MA.6; 1 test.

- [ ] **Step 1: Write the failing test** in `test_mva_env.cpp`:
```cpp
KC_TEST(p4mva_env_fixture_and_accessors) {   // initial state of K/toolhead.py:212-295 (F1 5.1); plan 2's motion_toolhead_state_and_shells reads the same values
  MvFixture f(kMvCfg, true); auto th = f.th(); CHECK(th != nullptr); if (!th) return;
  KC_CHECK_BITS_EQ(th->need_check_pause(), -1.0); KC_CHECK_BITS_EQ(th->check_stall_time(), 0.0); KC_CHECK_EQ(th->print_stall(), 0);
  KC_CHECK_BITS_EQ(th->last_flush_time(), 0.0); KC_CHECK_BITS_EQ(th->min_restart_time(), 0.0); KC_CHECK_BITS_EQ(th->need_flush_time(), 0.0); KC_CHECK_BITS_EQ(th->step_gen_time(), 0.0);
  CHECK(th->do_kick_flush_timer()); CHECK(th->priming_timer() == nullptr); CHECK(th->flush_timer() != nullptr); KC_CHECK_BITS_EQ(th->flush_timer()->waketime, kNever);
  auto spy = mv_spy(*th); th->flush_step_generation(); KC_CHECK_EQ(spy->size(), (size_t)1); KC_CHECK_BITS_EQ((*spy)[0], 0.0);   // the generator argument max(min(0 + 0.050, 0 - 0.001), 0)
}
```
- [ ] **Step 2: Run.** `UT 1 p4mva_env_` fails to compile (`no member named need_check_pause`).
- [ ] **Step 3: Implement** the accessors (one line each over the private members; `priming_timer_` is declared here as `TimerPtr priming_timer_;`, null, because no earlier text creates it) and `mva_testenv.h` as a copy of `motion_testenv.h` without `acc`, `acc_flat`, `sent_index`, `has_row`, every type renamed `Mv<Name>`, every function and constant `mv_<name>` / `kMv<Name>`, plus `MvExtruder`, `mv_spy`, `mv_evs`, `MvFixture::th()` (`printer->lookup_as<ToolHeadImpl>("toolhead")`). The verbatim copy of `MotionFixture` is the duplication that contract Changes 29 mandates and records; no helper is shared across tracks.
- [ ] **Step 4: Run to see it pass.** `UT 1 p4mva_env_` ends `1 passed, 0 failed, 0 skipped`; `UP 1 motion_toolhead_` ends `<n> passed, 0 failed, 0 skipped` (record n: the plan 2 pins stay green).
- [ ] **Step 5: Commit**, subject "kc: MA.1 mva test environment and accessors".

### Task MA.2: `note_mcu_movequeue_activity`, `check_busy`, the three getters

**Files:**
- Modify: `host/src/kc/motion/toolhead.cpp`, `host/src/kc/motion/lookahead.cpp` (the body of `LookAheadQueue::empty`, replacing T0.7's stub)
- Create: `host/test/kc/p4/test_mva_small.cpp`

**Interfaces:**
- Consumes: contract 4.11 (`note_mcu_movequeue_activity`, `BusyInfo`, `check_busy`, `get_print_time`, `get_commanded_pos`, `get_extruder_name`), 4.17 (`LookAheadQueue::empty`); F1 5.4; MA.1 helpers.
- Produces: the five bodies (`note_mcu_movequeue_activity`, `check_busy` and the three getters; `toolhead.py:606-612, 565-568`, the three attributes) in `toolhead.cpp` and `LookAheadQueue::empty()` (`queue_.empty()`) in `lookahead.cpp`; 3 tests.

- [ ] **Step 1: Write the failing tests** in `test_mva_small.cpp`:
```cpp
KC_TEST(p4mva_small_note_activity_kicks_flush_timer_once) {   // toolhead.py:606-612; E rows `timer update` (F1 8.2: "timer update to 0.0, once")
  MvFixture f(kMvCfg, true); auto th = f.th(); const size_t n0 = f.rows().size();
  th->note_mcu_movequeue_activity(1.5); KC_CHECK_BITS_EQ(th->need_flush_time(), 1.5); KC_CHECK_BITS_EQ(th->step_gen_time(), 0.0); CHECK(!th->do_kick_flush_timer()); KC_CHECK_BITS_EQ(th->flush_timer()->waketime, kNow);
  KC_CHECK_EQ(mv_evs(f, n0), (std::vector<std::string>{"timer|update|ToolHead._flush_handler"}));
  th->note_mcu_movequeue_activity(0.5, true); KC_CHECK_BITS_EQ(th->need_flush_time(), 1.5); KC_CHECK_BITS_EQ(th->step_gen_time(), 0.5);   // max() keeps the larger need_flush_time
  KC_CHECK_EQ(mv_evs(f, n0).size(), (size_t)1); }   // no second row: the kick is once per do_kick_flush_timer
KC_TEST(p4mva_small_check_busy_empty_queue) {   // toolhead.py:565-568; the estimate is 0.0 in file mode (K/mcu.py:672-675)
  MvFixture f(kMvCfg, true); auto th = f.th(); auto b = th->check_busy(7.0);
  KC_CHECK_BITS_EQ(b.print_time, 0.0); KC_CHECK_BITS_EQ(b.est_print_time, 0.0); CHECK(b.lookahead_empty);
  th->get_last_move_time(); KC_CHECK_BITS_EQ(th->check_busy(7.0).print_time, 0.25); }   // _calc_print_time: max(0 + 0.250, max(0 + 0.100, 0) + 0.001)
KC_TEST(p4mva_small_getters_and_extruder_name) {
  MvFixture f(kMvCfg, true); auto th = f.th(); MvExtruder ex; ex.name = "extruder"; th->set_extruder(ex, 2.5);
  CHECK((th->get_commanded_pos() == std::vector<double>{0., 0., 0., 2.5})); KC_CHECK_EQ(th->get_extruder_name(), std::string("extruder")); KC_CHECK_BITS_EQ(th->get_print_time(), 0.0); }
```
- [ ] **Step 2: Run.** `UT 2 p4mva_small_` fails with `ToolHead.note_mcu_movequeue_activity: plan 3`.
- [ ] **Step 3: Implement** the bodies in `toolhead.cpp` and `LookAheadQueue::empty` in `lookahead.cpp`; the kick is `printer_.update_timer(flush_timer_, kNow)`, `max` through `pynum::py_max`, `check_busy` reads `all_mcus_[0]->estimated_print_time(eventtime)`.
- [ ] **Step 4: Run to see it pass.** `UT 2 p4mva_small_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MA.2 toolhead activity note, check_busy, getters".

### Task MA.3: `_advance_move_time`, `_check_pause`, `_priming_handler`, `dwell`

**Files:**
- Modify: `host/src/kc/motion/toolhead.cpp`, `host/src/kc/motion/toolhead_impl.h` (private members only)
- Create: `host/test/kc/p4/test_mva_flush.cpp`

**Interfaces:**
- Consumes: contract 4.11 (`dwell`), 4.16 (`lbl::ToolHeadPrimingHandler`, added by T0.7), 4.17 (private chain), 4.10 (`toolhead:sync_print_time`); F1 5.4, 5.5, 5.6 (the `(flush_time, sg_flush_time, free_time)` groups); the existing `advance_flush_time`, `calc_print_time`, `flush_lookahead`.
- Produces: `advance_move_time` (`:317-326`), `check_pause` (`:385-416`), `priming_handler` (`:417-427`), `dwell` (`:491-494`), `wait_moves` (`:495-502`: `flush_lookahead()`, then the loop whose only reachable exit is `if (!can_pause_) break;`), the use of the member `priming_timer_` that MA.1 declared (register on first entry, update, unregister and null in the handler); 6 tests (`p4mva_adv_` 4, `p4mva_prime_` 2). A `_calc_print_time` run can bump `print_time` by one ulp and send a second `toolhead:sync_print_time` (F1 5.4), so no test below asserts the absence of that row after a second `get_last_move_time`.

- [ ] **Step 1: Write the failing tests** in `test_mva_flush.cpp` (fixture `kMvCfg`, kin_flush_delay 0.001, so pt_delay is 0.051; hand-derived from toolhead.py:317-326 and 297-316):
```cpp
KC_TEST(p4mva_adv_dwell_groups) {   // dwell(1.2): get_last_move_time -> 0.25; next 1.45; flush_time 0.199 -> want 1.399 in steps of 0.5: three groups, generator times flush_time + 0.050, the last capped by print_time - 0.001
  MvFixture f(kMvCfg, true); auto th = f.th(); auto spy = mv_spy(*th); const size_t n0 = f.rows().size(); th->dwell(1.2);
  KC_CHECK_EQ(spy->size(), (size_t)3); CHECK(std::fabs((*spy)[0] - 0.749) < 1e-9 && std::fabs((*spy)[1] - 1.249) < 1e-9 && std::fabs((*spy)[2] - 1.449) < 1e-9);
  CHECK(std::fabs(th->print_time() - 1.45) < 1e-9 && std::fabs(th->last_flush_time() - 1.399) < 1e-9);
  KC_CHECK_EQ(mv_evs(f, n0), (std::vector<std::string>{"send_event|toolhead:sync_print_time|", "timer|register|ToolHead._priming_handler", "timer|update|ToolHead._priming_handler"})); }
KC_TEST(p4mva_adv_dwell_zero_and_negative_still_flush_once) {   // max(0., delay); the do-while of :323-326 runs at least once
  MvFixture f(kMvCfg, true); auto th = f.th(); auto spy = mv_spy(*th); th->dwell(-5.); KC_CHECK_EQ(spy->size(), (size_t)1); KC_CHECK_BITS_EQ(th->print_time(), 0.25); }
KC_TEST(p4mva_adv_check_pause_enters_priming) {   // :390-402; the priming timer wakes at eventtime + max(0.100, buffer_time - 1.0) = 0.0 + 0.1
  MvFixture f(kMvCfg, true); auto th = f.th(); th->dwell(0.); KC_CHECK_EQ(th->special_queuing_state(), std::string("Priming")); KC_CHECK_BITS_EQ(th->need_check_pause(), -1.0);
  CHECK(th->priming_timer() != nullptr); KC_CHECK_BITS_EQ(th->priming_timer()->waketime, 0.1);
  const size_t n0 = f.rows().size(); th->dwell(0.); const auto e = mv_evs(f, n0); KC_CHECK_EQ(mv_count(e, "timer|register|ToolHead._priming_handler"), (size_t)0); KC_CHECK_EQ(mv_count(e, "timer|update|ToolHead._priming_handler"), (size_t)1); }   // registered once, updated on every pass
KC_TEST(p4mva_adv_check_pause_never_beyond_buffer_high) {   // :403-409: buffer_time 3.25 > 2.0 and can_pause false (file mode): need_check_pause = NEVER
  MvFixture f(kMvCfg, true); auto th = f.th(); th->dwell(3.0); CHECK(!th->can_pause()); KC_CHECK_BITS_EQ(th->need_check_pause(), kNever); KC_CHECK_EQ(th->special_queuing_state(), std::string("Priming")); }
KC_TEST(p4mva_prime_handler_flushes_and_sets_stall_time) {   // :417-427; F1 5.5: the timer row, the flush, check_stall_time = print_time
  MvFixture f(kMvCfg, true); auto th = f.th(); th->dwell(0.); auto t = th->priming_timer(); const size_t n0 = f.rows().size(); const double r = t->callback(0.1);   // copy the pointer first: the handler unregisters the timer and nulls the member while its own callable runs
  KC_CHECK_BITS_EQ(r, kNever); CHECK(th->priming_timer() == nullptr); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); KC_CHECK_BITS_EQ(th->check_stall_time(), th->print_time());
  KC_CHECK_EQ(mv_evs(f, n0), (std::vector<std::string>{"timer|unregister|ToolHead._priming_handler"})); }
KC_TEST(p4mva_prime_handler_ignored_after_wait_moves) {   // F1 probe s3f1e: M400 turns Priming into NeedPrime and the handler does nothing but unregister
  MvFixture f(kMvCfg, true); auto th = f.th(); th->dwell(0.); th->wait_moves(); auto t = th->priming_timer(); CHECK(t != nullptr); t->callback(0.1);
  CHECK(th->priming_timer() == nullptr); KC_CHECK_BITS_EQ(th->check_stall_time(), 0.0); }
```
- [ ] **Step 2: Run.** `UT 3 p4mva_adv_` fails with `ToolHead.dwell: plan 3`; `UT 3 p4mva_prime_` the same.
- [ ] **Step 3: Implement** as a literal port of the cited lines; the priming timer is `printer_.register_timer(lbl::ToolHeadPrimingHandler, [this](double t) { return priming_handler(t); })` with the default wake NEVER, then `update_timer`; the handler body is a `try` that catches `NotPortedError` and rethrows it and turns any other `std::exception` into `printer_.invoke_shutdown("Exception in priming_handler")`; `wait_moves`' loop is `if (!can_pause_) break;`.
- [ ] **Step 4: Run to see it pass.** `UT 3 p4mva_adv_` ends `4 passed, 0 failed, 0 skipped`, `UT 3 p4mva_prime_` `2 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MA.3 advance_move_time, check_pause, priming handler, dwell, wait_moves".

### Task MA.4: `_flush_handler`

**Files:**
- Modify: `host/src/kc/motion/toolhead.cpp`, `host/src/kc/motion/toolhead_impl.h` (private members only)
- Modify (test): `host/test/kc/p4/test_mva_flush.cpp`

**Interfaces:**
- Consumes: F1 5.5 (`_flush_handler`, the unreachable background branch), contract 4.17, 7.1 (retires `toolhead.cpp:76`); `lbl::ToolHeadFlushHandler`, constants `BUFFER_TIME_LOW`, `BGFLUSH_LOW_TIME`, `BGFLUSH_BATCH_TIME`, `BGFLUSH_EXTRA_TIME` (4.17).
- Produces: `flush_handler(double eventtime)` (`:428-456`) replacing `motion_shell_timer(lbl::ToolHeadFlushHandler, 3)` in the constructor (same registration place and order); 3 tests (`p4mva_fhandler_`; no test can reach the main-state branch before MA.9 (the state needs `process_moves`), so here that branch is a placeholder `throw NotPortedError("ToolHead._flush_handler: main state", 3)` and MA.9 replaces it with the port, pinned by its test 7: the A-set that the controller merges after MA.5 holds no untested live branch).

- [ ] **Step 1: Write the failing tests** (append to `test_mva_flush.cpp`):
```cpp
KC_TEST(p4mva_fhandler_advances_to_need_flush_time) {   // :445-456 from a fresh state: end_flush = 0 + 0.250 > last_flush 0; buffer 0 - 0 not above 0.200; ftime 0.4; one group at min(0.250, 0.4); then last_flush >= end_flush
  MvFixture f(kMvCfg, true); auto th = f.th(); th->note_mcu_movequeue_activity(0.0); CHECK(!th->do_kick_flush_timer()); auto spy = mv_spy(*th);
  const double r = th->flush_timer()->callback(0.0); KC_CHECK_BITS_EQ(r, kNever); KC_CHECK_EQ(spy->size(), (size_t)1); KC_CHECK_BITS_EQ((*spy)[0], 0.25);   // sg_flush_want = min(0.25 + 0.05, 0 - 0.001), sg_flush_time = max(that, 0.25)
  KC_CHECK_BITS_EQ(th->last_flush_time(), 0.25); CHECK(th->do_kick_flush_timer()); }
KC_TEST(p4mva_fhandler_reschedules_while_buffer_is_high) {   // :450-454: after dwell(1.2) last_flush_time is 1.399; need_flush_time 2.0 so end_flush 2.250; buffer 1.399 > 0.200: return eventtime + buffer - 0.200
  MvFixture f(kMvCfg, true); auto th = f.th(); th->dwell(1.2); th->note_mcu_movequeue_activity(2.0); auto spy = mv_spy(*th);
  const double r = th->flush_timer()->callback(0.0); CHECK(std::fabs(r - 1.199) < 1e-9); KC_CHECK_EQ(spy->size(), (size_t)0); }
KC_TEST(p4mva_fhandler_exception_paths) {   // :430-433 bare except: invoke_shutdown("Exception in flush_handler"); a NotPortedError is not swallowed (a shell must fail loudly, contract 7.2)
  MvFixture f(kMvCfg, true); auto th = f.th(); th->register_step_generator([](double) { throw StepperError("boom"); });
  KC_CHECK_BITS_EQ(th->flush_timer()->callback(0.0), kNever); CHECK(f.printer->is_shutdown());
  MvFixture g(kMvCfg, true); auto t2 = g.th(); t2->register_step_generator([](double) { throw NotPortedError("X.y", 4); });
  KC_CHECK_EQ(mv_what_of([&] { t2->flush_timer()->callback(0.0); }), std::string("X.y: plan 4")); }
```
- [ ] **Step 2: Run.** `UT 4 p4mva_fhandler_` fails with `ToolHead._flush_handler: plan 3`.
- [ ] **Step 3: Implement** `flush_handler` as a literal port (the `while 1` of `:445-456` is a `for (;;)`; the main-state branch (`if (special_queuing_state_.empty())`, `:431-441`) is written for now as `throw NotPortedError("ToolHead._flush_handler: main state", 3);` and MA.9 Step 3 replaces it with the port; the exception handling is that of `priming_handler`, and a `NotPortedError` passes through it, so the placeholder fails loudly).
- [ ] **Step 4: Run to see it pass.** `UT 4 p4mva_fhandler_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MA.4 flush handler".

### Task MA.5: `get_status` (A-set complete)

**Files:**
- Modify: `host/src/kc/motion/toolhead.cpp`, `host/src/kc/motion/toolhead_impl.h`
- Create: `host/test/kc/p4/test_mva_status.cpp`

**Interfaces:**
- Consumes: contract 4.1 (`StatusVal`), 4.2 (the `toolhead` provider; `Module::get_status`), 4.17 (`ToolHeadImpl::get_status`, `CartKinematics::get_status` is `mvk`'s); F2 16 (the `toolhead` row: 12 keys), F1 5.8, 8.4.
- Produces: `StatusVal status_with(StatusVal kin_status, double eventtime) const` (public helper: the toolhead's own nine keys appended to the kinematics' three, so that the dict is testable before `mvk` merges) and `get_status(double eventtime)` = `status_with(kin_->get_status(eventtime), eventtime)` (`:569-582`); the S writer needs `print_time` Float, `stalls` Int, `position` a coord; 2 tests.

- [ ] **Step 1: Write the failing tests** in `test_mva_status.cpp`:
```cpp
KC_TEST(p4mva_status_with_keys_kinds_and_values) {   // toolhead.py:569-582; the key order of REF/m01 S line 1 (F2 16, F1 5.8): homed_axes, axis_minimum, axis_maximum first (kinematics), then nine
  MvFixture f(kMvCfg, true); auto th = f.th(); MvExtruder ex; ex.name = "extruder"; th->set_extruder(ex, 0.);
  StatusVal kin = StatusVal::dict(); kin.set("homed_axes", StatusVal::str("")).set("axis_minimum", StatusVal::coord(0, 0, -5, 0)).set("axis_maximum", StatusVal::coord(180, 180, 180, 0));
  StatusVal st = th->status_with(kin, 0.0); std::vector<std::string> keys; for (const auto& e : st.entries()) keys.push_back(e.first);
  KC_CHECK_EQ(keys, (std::vector<std::string>{"homed_axes", "axis_minimum", "axis_maximum", "print_time", "stalls", "estimated_print_time", "extruder", "position", "max_velocity", "max_accel", "minimum_cruise_ratio", "square_corner_velocity"}));
  CHECK(st.find("print_time")->kind() == StatusVal::Kind::Float); CHECK(st.find("stalls")->kind() == StatusVal::Kind::Int); KC_CHECK_EQ(st.find("stalls")->as_int(), (int64_t)0);
  CHECK(st.find("estimated_print_time")->kind() == StatusVal::Kind::Float); KC_CHECK_EQ(st.find("extruder")->as_str(), std::string("extruder")); CHECK(st.find("position")->is_coord());
  KC_CHECK_BITS_EQ(st.find("max_velocity")->as_real(), 200.0); KC_CHECK_BITS_EQ(st.find("max_accel")->as_real(), 3000.0); KC_CHECK_BITS_EQ(st.find("minimum_cruise_ratio")->as_real(), 0.5); KC_CHECK_BITS_EQ(st.find("square_corner_velocity")->as_real(), 5.0); }
KC_TEST(p4mva_status_with_follows_state) {   // print_time and position are read at the call
  MvFixture f(kMvCfg, true); auto th = f.th(); MvExtruder ex; th->set_extruder(ex, 2.5); th->dwell(0.5);
  StatusVal st = th->status_with(StatusVal::dict(), 0.0); CHECK(std::fabs(st.find("print_time")->as_real() - 0.75) < 1e-9); KC_CHECK_BITS_EQ(st.find("position")->items()[3].as_real(), 2.5); }
```
- [ ] **Step 2: Run.** `UT 5 p4mva_status_` fails to compile (`status_with` is not a member).
- [ ] **Step 3: Implement** both functions; `print_time`, `estimated_print_time` (`all_mcus_[0]->estimated_print_time(eventtime)`), `max_*`, `minimum_cruise_ratio`, `square_corner_velocity` are `StatusVal::real`, `stalls` is `StatusVal::integer`, `position` is `StatusVal::coord(commanded_pos_[0..3])`, `extruder` is `extruder_->get_name()`; `printer.set_rollover_info` has no kc counterpart (log only), nothing is written for it.
- [ ] **Step 4: Run to see it pass.** `UT 5 p4mva_status_` ends `2 passed, 0 failed, 0 skipped`. The full `get_status` through `CartKinematics::get_status` is first run in MA.13.
- [ ] **Step 5: A-set check.** `UT 5b p4mva_` ends `15 passed, 0 failed, 0 skipped` (env 1, small 3, adv 4, prime 2, fhandler 3, status 2) and `UP 5 motion_toolhead_` ends with the n recorded in MA.1 step 4 (no plan 2 test is touched yet). Commit, subject "kc: MA.5 toolhead get_status". **After this task is reviewed and committed the controller can merge the A-set of `mva`.**

### Task MA.6: `Move` (constructor, `limit_speed`, `limit_next_junction_speed`, `move_error`, release)

**Files:**
- Modify: `host/src/kc/motion/move.cpp` (the T0.7 stub), `host/src/kc/motion/toolhead.cpp` (`MoveDelete::operator()`)
- Create: `host/test/kc/p4/test_mva_move.cpp`

**Interfaces:**
- Consumes: contract 4.17 (`Move`, `MoveDelete`), 4.4 (D9: `move_error` returns `ph::kc::CommandError`); F1 5.2, 10 (numerics rows: `py_sum`, `py_pow2`, `py_sqrt`); `calc.h` is not needed.
- Produces: `Move::Move`, `limit_speed`, `limit_next_junction_speed`, `move_error` (`toolhead.py:15-64`; the extrude-only branch for `move_d < .000000001`), `MoveDelete::operator()` = `delete move` (retires `Move.release`, `toolhead.cpp:30`); 5 tests.

- [ ] **Step 1: Write the failing tests** in `test_mva_move.cpp` (fixture `kMvCfg`: max_velocity 200, max_accel 3000, ratio 0.5, scv 5, so `max_accel_to_decel` 1500):
```cpp
KC_TEST(p4mva_mv_ctor_m01_50mm) {   // F1 5.2 worked check; the move of m01 (TAPE/m01 row 113): 50 mm at F3000 = 50 mm/s
  MvFixture f(kMvCfg, true); auto th = f.th(); Move m(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0);
  KC_CHECK_BITS_EQ(m.move_d, 50.0); CHECK(m.is_kinematic_move); CHECK((m.axes_r == std::vector<double>{1, 0, 0, 0})); KC_CHECK_BITS_EQ(m.max_cruise_v2, 2500.0); KC_CHECK_BITS_EQ(m.delta_v2, 300000.0);
  KC_CHECK_BITS_EQ(m.smooth_delta_v2, 150000.0); KC_CHECK_BITS_EQ(m.min_move_t, 1.0); KC_CHECK_BITS_EQ(m.next_junction_v2, 999999999.9); KC_CHECK_BITS_EQ(m.accel, 3000.0); KC_CHECK_BITS_EQ(m.junction_deviation, th->junction_deviation()); KC_CHECK_BITS_EQ(m.max_start_v2, 0.0);
  Move c(*th, {0, 0, 0, 0}, {3, 4, 12, 0}, 500.0); KC_CHECK_BITS_EQ(c.move_d, 13.0); KC_CHECK_BITS_EQ(c.velocity, 200.0); }   // sqrt(sum(d*d)); velocity = min(speed, max_velocity)
KC_TEST(p4mva_mv_ctor_extrude_only_and_zero) {   // :27-37: move_d < 1e-9: end_pos keeps the start xyz, axes_d xyz zeroed, move_d = |dE|, accel 99999999.9, velocity = speed (no max_velocity cap), not kinematic
  MvFixture f(kMvCfg, true); auto th = f.th(); Move e(*th, {1, 2, 3, 4}, {1, 2, 3, 9}, 400.0);
  CHECK(!e.is_kinematic_move); KC_CHECK_BITS_EQ(e.move_d, 5.0); CHECK((e.end_pos == std::vector<double>{1, 2, 3, 9})); CHECK((e.axes_d == std::vector<double>{0, 0, 0, 5})); CHECK((e.axes_r == std::vector<double>{0, 0, 0, 1}));
  KC_CHECK_BITS_EQ(e.accel, 99999999.9); KC_CHECK_BITS_EQ(e.velocity, 400.0); KC_CHECK_BITS_EQ(e.max_cruise_v2, 160000.0); KC_CHECK_BITS_EQ(e.min_move_t, 5.0 / 400.0); KC_CHECK_BITS_EQ(e.delta_v2, 2.0 * 5.0 * 99999999.9); KC_CHECK_BITS_EQ(e.smooth_delta_v2, 2.0 * 5.0 * 1500.0);
  Move r(*th, {1, 2, 3, 4}, {1, 2, 3, 1.5}, 40.0); KC_CHECK_BITS_EQ(r.move_d, 2.5); KC_CHECK_BITS_EQ(r.axes_r[3], -1.0);
  Move z(*th, {1, 2, 3, 4}, {1, 2, 3, 4}, 40.0); KC_CHECK_BITS_EQ(z.move_d, 0.0); CHECK((z.axes_r == std::vector<double>{0, 0, 0, 0})); }   // inv_move_d = 0. when move_d is 0: no division
KC_TEST(p4mva_mv_limit_speed) {   // :51-60
  MvFixture f(kMvCfg, true); auto th = f.th(); Move m(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0); m.limit_speed(30., 1000.);
  KC_CHECK_BITS_EQ(m.max_cruise_v2, 900.0); KC_CHECK_BITS_EQ(m.min_move_t, 50.0 / 30.0); KC_CHECK_BITS_EQ(m.accel, 1000.0); KC_CHECK_BITS_EQ(m.delta_v2, 2.0 * 50.0 * 1000.0); KC_CHECK_BITS_EQ(m.smooth_delta_v2, 100000.0);
  m.limit_speed(100., 5000.); KC_CHECK_BITS_EQ(m.max_cruise_v2, 900.0); KC_CHECK_BITS_EQ(m.accel, 1000.0);   // a faster limit changes nothing
  m.limit_next_junction_speed(10.); KC_CHECK_BITS_EQ(m.next_junction_v2, 100.0); }
KC_TEST(p4mva_mv_move_error_text) {   // :61-64 '%s: %.3f %.3f %.3f [%.3f]' of end_pos; the texts of m20 and m24 (F2 1: "Move out of range: 500.000 0.000 0.000 [0.000]")
  MvFixture f(kMvCfg, true); auto th = f.th(); Move m(*th, {0, 0, 0, 0}, {10, -20.25, 30.123456, 40}, 100.0);
  KC_CHECK_EQ(std::string(m.move_error().what()), std::string("Move out of range: 10.000 -20.250 30.123 [40.000]")); KC_CHECK_EQ(std::string(m.move_error("Must home axis first").what()), std::string("Must home axis first: 10.000 -20.250 30.123 [40.000]"));
  Move big(*th, {0, 0, 0, 0}, {1e9, 1e9, 1e9, 1e9}, 100.0); KC_CHECK_EQ(std::string(big.move_error().what()), std::string("Move out of range: 1000000000.000 1000000000.000 1000000000.000 [1000000000.000]")); }   // 80 characters: Python's text has no length limit, so no fixed buffer may cut it
KC_TEST(p4mva_mv_release_deletes_without_error) {   // plan 2's MoveDelete threw NotPortedError("Move.release", 3)
  MvFixture f(kMvCfg, true); auto th = f.th(); KC_CHECK_EQ(mv_what_of([&] { auto p = mv_move(*th, {0, 0, 0, 0}, {1, 0, 0, 0}, 1.0); }), std::string()); }
```
- [ ] **Step 2: Run.** `UT 6 p4mva_mv_` fails with `Move.__init__: plan 3` (the stub text of T0.7).
- [ ] **Step 3: Implement** in `move.cpp` (a literal port; `move_d = py_sqrt(py_sum({dx*dx, dy*dy, dz*dz}))`, the three products in order; `min` through `py_min`; `%.3f` through `snprintf`, sized by a first call `snprintf(nullptr, 0, ...)` and written into a `std::string` of that length, never a fixed buffer: Python's text is unbounded) and the one-line `MoveDelete`.
- [ ] **Step 4: Run to see it pass.** `UT 6 p4mva_mv_` ends `5 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MA.6 Move". After this task is reviewed the controller can send exchange X1 (`s4-mva` into `s4-mvk` and `s4-mve`: MK.8 and ME.7-ME.9 build real `Move` objects).

### Task MA.7: `Move::calc_junction`, `Move::set_junction`

**Files:**
- Modify: `host/src/kc/motion/move.cpp`, `host/test/kc/p4/test_mva_move.cpp`

**Interfaces:**
- Consumes: contract 4.17 (`calc_junction` calls `toolhead.get_extruder().calc_junction`, the fake `MvExtruder` here); F1 5.2 (the full formulas, the three-product sum of `junction_cos_theta` with no `sum()`); MA.6.
- Produces: `calc_junction` (`:65-96`) and `set_junction` (`:97-111`); 6 tests.

- [ ] **Step 1: Write the failing tests** (append; `th` as in MA.6, `MvExtruder ex; th->set_extruder(ex, 0.)` so that `calc_junction` returns `move.max_cruise_v2`):
```cpp
KC_TEST(p4mva_mv_set_junction_m01_values) {   // the trapq_append row of m01, TAPE/m01 row 113: accel_t, cruise_t, decel_t, start_v, cruise_v, accel
  Move m(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0); m.set_junction(0., 2500., 0.);
  KC_CHECK_BITS_EQ(m.accel_t, 0x1.1111111111111p-6); KC_CHECK_BITS_EQ(m.cruise_t, 0x1.f777777777778p-1); KC_CHECK_BITS_EQ(m.decel_t, 0x1.1111111111111p-6); KC_CHECK_BITS_EQ(m.start_v, 0.0); KC_CHECK_BITS_EQ(m.cruise_v, 0x1.9000000000000p+5); KC_CHECK_BITS_EQ(m.end_v, 0.0); KC_CHECK_BITS_EQ(m.accel, 0x1.7700000000000p+11); }
KC_TEST(p4mva_mv_set_junction_full_speed_ends) {   // start = cruise = end: no accel or decel distance
  Move m(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0); m.set_junction(2500., 2500., 2500.); KC_CHECK_BITS_EQ(m.accel_t, 0.0); KC_CHECK_BITS_EQ(m.decel_t, 0.0); KC_CHECK_BITS_EQ(m.cruise_t, 1.0); KC_CHECK_BITS_EQ(m.start_v, 50.0); KC_CHECK_BITS_EQ(m.end_v, 50.0); }
KC_TEST(p4mva_mv_calc_junction_collinear) {   // cos = -1: cos_theta_d2 is 0, the corner formulas are skipped; max_start_v2 = min(2500, 2500, 2500, 999999999.9, 0 + 300000); max_smoothed_v2 = min(2500, 0 + 150000)
  Move a(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0), b(*th, {50, 0, 0, 0}, {100, 0, 0, 0}, 50.0); b.calc_junction(a); KC_CHECK_BITS_EQ(b.max_start_v2, 2500.0); KC_CHECK_BITS_EQ(b.max_smoothed_v2, 2500.0); KC_CHECK_BITS_EQ(a.max_start_v2, 0.0); }
KC_TEST(p4mva_mv_calc_junction_right_angle) {   // R_jd * junction_deviation * accel = scv^2 by construction of _calc_junction_deviation (:615-618): 25; the centripetal terms are 75000
  Move a(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0), b(*th, {50, 0, 0, 0}, {50, 50, 0, 0}, 50.0); b.calc_junction(a); CHECK(std::fabs(b.max_start_v2 - 25.0) < 1e-9); }
KC_TEST(p4mva_mv_calc_junction_reversal) {   // reversal: cos = +1, sin_theta_d2 = 0, R_jd = 0: every corner term is 0, max_start_v2 = 0 exactly
  Move a(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0), r(*th, {50, 0, 0, 0}, {0, 0, 0, 0}, 50.0); r.calc_junction(a); KC_CHECK_BITS_EQ(r.max_start_v2, 0.0); }
KC_TEST(p4mva_mv_calc_junction_extruder_limit_and_non_kinematic) {   // the extruder's limit joins the min; a move that is not kinematic returns at once (:66-67)
  Move a(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0); ex.calc_value = 100.0; Move b(*th, {50, 0, 0, 0}, {100, 0, 0, 0}, 50.0); b.calc_junction(a); KC_CHECK_BITS_EQ(b.max_start_v2, 100.0);
  Move e(*th, {50, 0, 0, 0}, {50, 0, 0, 5}, 50.0); e.calc_junction(a); KC_CHECK_BITS_EQ(e.max_start_v2, 0.0); KC_CHECK_BITS_EQ(e.max_smoothed_v2, 0.0); }
```
- [ ] **Step 2: Run.** `UT 7 p4mva_mv_calc_` fails with `Move.calc_junction: plan 3` and `UT 7 p4mva_mv_set_` with `Move.set_junction: plan 3`.
- [ ] **Step 3: Implement** the two functions; `min` of several arguments is a left fold of `py_min` (the first minimal argument wins, as Python); `sin_theta_d2 = py_sqrt(py_max(0.5 * (1.0 - c), 0.))`; every division is `py_div` (a zero `cruise_v` raises as Python, `PyError`).
- [ ] **Step 4: Run to see it pass.** `UT 7 p4mva_mv_` ends `11 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MA.7 Move junction maths".

### Task MA.8: The look-ahead queue: `add_move`, `reset`, the planning pass

**Files:**
- Modify: `host/src/kc/motion/lookahead.cpp`, `host/src/kc/motion/toolhead_impl.h`
- Create: `host/test/kc/p4/test_mva_queue.cpp`

**Interfaces:**
- Consumes: contract 4.17 (`LookAheadQueue`); F1 5.3 (the backward pass, the worked cases); MA.1 (`mv_add_x`), MA.6, MA.7.
- Produces: `add_move` (`:183-191`: the first move is only appended; `junction_flush -= move.min_move_t`; at or below 0 `flush(lazy=true)`), `reset` (`:122-124`), and a public helper `std::size_t plan(bool lazy)` = lines `131-173` (resets `junction_flush` to 0.25, runs the backward pass, calls `set_junction`, returns the number of moves a flush processes: 0 when `update_flush_count or not flush_count`); `flush` keeps the plan 2 body until MA.9; 6 tests.

- [ ] **Step 1: Write the failing tests** in `test_mva_queue.cpp` (each body starts with the `MvRig` line of the conventions and `auto& q = th->lookahead();`; every move is `mv_add_x(*th, x0, x1, speed)`, a pointer into the queue):
```cpp
KC_TEST(p4mva_queue_add_move_counts_junction_flush) {   // :183-191; F1 5.3: the first move's min_move_t is not subtracted; the constructor set 2.0
  Move* p1 = mv_add_x(*th, 0, 50, 50.); KC_CHECK_BITS_EQ(q.junction_flush(), 2.0); CHECK(q.get_last() == p1);
  Move* p2 = mv_add_x(*th, 50, 100, 50.); KC_CHECK_BITS_EQ(q.junction_flush(), 1.0); CHECK(q.get_last() == p2); CHECK(!q.empty()); KC_CHECK_BITS_EQ(p2->max_start_v2, 2500.0); }   // calc_junction ran on the second
KC_TEST(p4mva_queue_reset) { mv_add_x(*th, 0, 50, 50.); mv_add_x(*th, 50, 100, 50.); q.reset(); CHECK(q.empty()); CHECK(q.get_last() == nullptr); KC_CHECK_BITS_EQ(q.junction_flush(), 0.25); }   // :122-124
KC_TEST(p4mva_queue_plan_single_move) {   // F1 5.3 worked check: start_v2 0, peak 2500, set_junction(0, 2500, 0); plan resets junction_flush first (:132)
  Move* p1 = mv_add_x(*th, 0, 50, 50.); KC_CHECK_EQ(q.plan(false), (size_t)1); KC_CHECK_BITS_EQ(q.junction_flush(), 0.25); KC_CHECK_BITS_EQ(p1->start_v, 0.0); KC_CHECK_BITS_EQ(p1->cruise_v, 50.0); KC_CHECK_BITS_EQ(p1->end_v, 0.0); KC_CHECK_BITS_EQ(p1->accel_t, 0x1.1111111111111p-6); }
KC_TEST(p4mva_queue_plan_two_collinear_moves) {   // hand-derived from :131-182, every value exact: m1 0 -> 50 -> 50, m2 50 -> 50 -> 0
  Move* p1 = mv_add_x(*th, 0, 50, 50.); Move* p2 = mv_add_x(*th, 50, 100, 50.); KC_CHECK_EQ(q.plan(false), (size_t)2);
  KC_CHECK_BITS_EQ(p1->start_v, 0.0); KC_CHECK_BITS_EQ(p1->cruise_v, 50.0); KC_CHECK_BITS_EQ(p1->end_v, 50.0); KC_CHECK_BITS_EQ(p1->decel_t, 0.0); KC_CHECK_BITS_EQ(p2->start_v, 50.0); KC_CHECK_BITS_EQ(p2->cruise_v, 50.0); KC_CHECK_BITS_EQ(p2->end_v, 0.0); KC_CHECK_BITS_EQ(p2->accel_t, 0.0); }
KC_TEST(p4mva_queue_plan_lazy_single_flushes_nothing) {   // :170-172: update_flush_count is never cleared (peak_cruise_v2 is 0 at the only move): nothing to process, nothing planned
  Move* p1 = mv_add_x(*th, 0, 50, 50.); KC_CHECK_EQ(q.plan(true), (size_t)0); KC_CHECK_BITS_EQ(p1->cruise_v, 0.0); KC_CHECK_BITS_EQ(p1->end_v, 0.0); }
KC_TEST(p4mva_queue_plan_lazy_three_moves_flushes_first) {   // three 1 mm moves at 1 mm/s (max_cruise_v2 1, delta_v2 6000, smooth_delta_v2 3000): flush_count becomes 1 at the middle move, only A is planned: 0 -> 1 -> 1
  q.set_flush_time(100.); Move* pa = mv_add_x(*th, 0, 1, 1.); Move* pb = mv_add_x(*th, 1, 2, 1.); Move* pc = mv_add_x(*th, 2, 3, 1.); KC_CHECK_EQ(q.plan(true), (size_t)1);
  KC_CHECK_BITS_EQ(pa->start_v, 0.0); KC_CHECK_BITS_EQ(pa->cruise_v, 1.0); KC_CHECK_BITS_EQ(pa->end_v, 1.0); KC_CHECK_BITS_EQ(pb->cruise_v, 0.0); KC_CHECK_BITS_EQ(pc->cruise_v, 0.0); }
```
- [ ] **Step 2: Run.** `UT 8 p4mva_queue_` fails with `LookAheadQueue.add_move: plan 3`.
- [ ] **Step 3: Implement** a literal port of `:131-173` with `std::vector<std::tuple<Move*, double, double>> delayed` and `reversed(delayed)` as a reverse loop; every `min` through `py_min`; the declaration `std::size_t plan(bool lazy)` goes into `LookAheadQueue` (public, a helper that contract 4.17 does not name: reported to the controller).
- [ ] **Step 4: Run to see it pass.** `UT 8 p4mva_queue_` ends `6 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MA.8 look-ahead queue planning".

### Task MA.9: `_process_moves`, queue `flush`, `limit_next_junction_speed`, `register_lookahead_callback` with a queue

**Files:**
- Modify: `host/src/kc/motion/toolhead.cpp`, `host/src/kc/motion/lookahead.cpp`, `host/src/kc/motion/toolhead_impl.h` (private: `friend class LookAheadQueue;`)
- Modify (test): `host/test/kc/p4/test_mva_queue.cpp`

**Interfaces:**
- Consumes: contract 4.17, 7.1 (retires `toolhead.cpp:44` and `:187`; line 101, the `klippy:shutdown` shell, stays until plan 4); F1 5.4 (`_process_moves`), 5.6, 7.2 (the toolhead appends only kinematic moves to its trapq; the zero guard is `mve`'s test `p4mve_extruder_zero_guard_first_flush`); MA.8; `MvExtruder::moves`.
- Produces: `process_moves(std::vector<Move*>)` (`:337-366`; the Drip branch calls `update_drip_move_time`, a T0.7 stub until MA.11), `LookAheadQueue::flush` (`plan`, then `process_moves` of the prefix, then erase it; an exception from `process_moves` leaves the queue as it is), `limit_next_junction_speed` (`:468-471`), the non-empty path of `register_lookahead_callback` (`move.timing_callbacks`, `:600-605`); 7 tests. They use extrude-only moves (`mv_add_e`): such a move has no kinematic part, so no stepper is active and no `motor_enable` runs; no scan-time call is made, so `print_time` becomes 0.25 and `kin_flush_delay` stays 0.001.

- [ ] **Step 1: Write the failing tests** (append to `test_mva_queue.cpp`; `MvRig` line first; `n0` is `f.rows().size()` before the first add):
```cpp
KC_TEST(p4mva_proc_extrude_only_single_move) {   // F1 5.4: NeedPrime -> main -> NeedPrime; extruder.move(print_time 0.25, move); the end of the move is ((0.25 + accel_t) + cruise_t) + decel_t
  mv_add_e(*th, 5., 50.); th->get_last_move_time(); KC_CHECK_EQ(ex.moves.size(), (size_t)1); const auto r = ex.moves[0]; KC_CHECK_BITS_EQ(r.print_time, 0.25); KC_CHECK_BITS_EQ(r.cruise_v, 50.0); KC_CHECK_BITS_EQ(r.start_v, 0.0);
  CHECK(std::fabs(th->print_time() - (((0.25 + r.accel_t) + r.cruise_t) + r.decel_t)) < 1e-9); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); CHECK(th->lookahead().empty()); }
KC_TEST(p4mva_proc_kicks_flush_timer_after_flush) {   // :362-363 note_mcu_movequeue_activity(next_move_time + kin_flush_delay, True); one `timer update` row (F1 8.2)
  const size_t n0 = f.rows().size(); mv_add_e(*th, 5., 50.); th->get_last_move_time(); CHECK(std::fabs(th->need_flush_time() - (th->print_time() + 0.001)) < 1e-9); CHECK(std::fabs(th->step_gen_time() - th->need_flush_time()) < 1e-12);
  KC_CHECK_EQ(mv_count(mv_evs(f, n0), "timer|update|ToolHead._flush_handler"), (size_t)1); }
KC_TEST(p4mva_proc_lookahead_callback_gets_move_end_time) {   // :600-605: with a queue the callback joins last_move.timing_callbacks and runs with the end time of _process_moves
  mv_add_e(*th, 5., 50.); double seen = -1.; th->register_lookahead_callback([&](double t) { seen = t; }); KC_CHECK_BITS_EQ(seen, -1.0); th->get_last_move_time(); const auto r = ex.moves[0];
  KC_CHECK_BITS_EQ(seen, ((0.25 + r.accel_t) + r.cruise_t) + r.decel_t); }
KC_TEST(p4mva_proc_limit_next_junction_speed) {   // :468-471: applies to the last queued move; a no-op on an empty queue
  th->limit_next_junction_speed(5.); Move* pm = mv_add_e(*th, 5., 50.); th->limit_next_junction_speed(7.); KC_CHECK_BITS_EQ(pm->next_junction_v2, 49.0); th->limit_next_junction_speed(100.); KC_CHECK_BITS_EQ(pm->next_junction_v2, 49.0); }
KC_TEST(p4mva_proc_threshold_triggers_lazy_flush) {   // three E 1 mm moves at speed 1 (min_move_t 1.0): 2.0 - 1.0 - 1.0 = 0 <= 0 at the third add: flush(lazy=True) processes only the first (hand-derived like MA.8); the state becomes main
  mv_add_e(*th, 1., 1.); mv_add_e(*th, 1., 1.); Move* pc = mv_add_e(*th, 1., 1.); KC_CHECK_EQ(ex.moves.size(), (size_t)1); KC_CHECK_EQ(th->special_queuing_state(), std::string());
  CHECK(!th->lookahead().empty()); CHECK(th->lookahead().get_last() == pc); KC_CHECK_BITS_EQ(th->lookahead().junction_flush(), 0.25); CHECK(!th->check_busy(0.).lookahead_empty); }
KC_TEST(p4mva_proc_main_state_defers_pause_checks) {   // :412-413: in the main state need_check_pause = est_print_time + 2.0 + 0.100; E 1 mm at speed 20 (min_move_t 0.05) with set_flush_time(0.1): the third add flushes A (0.1 - 0.05 - 0.05 = 0 exactly)
  th->lookahead().set_flush_time(0.1); mv_add_e(*th, 1., 20.); mv_add_e(*th, 1., 20.); mv_add_e(*th, 1., 20.); th->dwell(0.);   // get_last_move_time in the main state is lookahead.flush(): B and C
  KC_CHECK_EQ(th->special_queuing_state(), std::string()); CHECK(std::fabs(th->need_check_pause() - 2.1) < 1e-9); KC_CHECK_EQ(ex.moves.size(), (size_t)3); }
KC_TEST(p4mva_proc_flush_handler_main_state_branches) {   // :433-444: buffer 3.25 > 1.0 returns eventtime + 3.25 - 1.0 and flushes nothing; a low buffer flushes the queue and sets check_stall_time
  { MvRig a; mv_add_e(*a.th, 3., 1.); mv_add_e(*a.th, 1., 1.); mv_add_e(*a.th, 1., 1.);   // the third add flushes A, 3 s long: print_time ~ 3.25, main state
    CHECK(std::fabs(a.th->flush_timer()->callback(0.0) - 2.25) < 1e-6); CHECK(!a.th->lookahead().empty()); }
  { MvRig b; b.th->lookahead().set_flush_time(0.1); mv_add_e(*b.th, 1., 20.); mv_add_e(*b.th, 1., 20.); mv_add_e(*b.th, 1., 20.);   // print_time ~ 0.30
    b.th->flush_timer()->callback(0.0); CHECK(b.th->lookahead().empty()); KC_CHECK_EQ(b.th->special_queuing_state(), std::string("NeedPrime")); KC_CHECK_BITS_EQ(b.th->check_stall_time(), b.th->print_time()); } }
```
- [ ] **Step 2: Run.** `UT 9 p4mva_proc_` fails with `LookAheadQueue.flush: plan 3` (the plan 2 body for a non-empty queue); the callback of test 7 fails with `ToolHead._flush_handler: main state: plan 3` (MA.4's placeholder, which MA.9 Step 3 replaces).
- [ ] **Step 3: Implement** `process_moves` in the order of `:337-366`: the state transition, `calc_print_time`, per move `trapq_.append(...)` for a kinematic move (the 13 doubles in the order of 5.2) then `extruder_->move(next_move_time, move)` when `axes_d[3]`, `next_move_time = (next_move_time + accel_t + cruise_t + decel_t)` left to right, the timing callbacks; after the loop the Drip update, `note_mcu_movequeue_activity(next_move_time + kin_flush_delay_, true)`, `advance_move_time(next_move_time)`; then `flush`, `limit_next_junction_speed` and the callback path; and replace MA.4's `throw NotPortedError("ToolHead._flush_handler: main state", 3)` in `flush_handler` by the port of the main-state branch (`:431-441`: `buffer_time = print_time_ - est_print_time`, return `eventtime + buffer_time - BUFFER_TIME_LOW` while it is above `BUFFER_TIME_LOW`, else `flush_lookahead()` and, when `print_time_` changed, `check_stall_time_ = print_time_`).
- [ ] **Step 4: Run to see it pass.** `UT 9 p4mva_proc_` ends `7 passed, 0 failed, 0 skipped`; `UT 9b p4mva_queue_` still `6 passed`; `UP 9 motion_lookahead_` ends with no failure (the plan 2 empty-queue test).
- [ ] **Step 5: Commit**, subject "kc: MA.9 process_moves and queue flush".

### Task MA.10: `ToolHead::move`, `manual_move`

**Files:**
- Modify: `host/src/kc/motion/toolhead.cpp`, `host/test/kc/p3/test_motion_toolhead.cpp` (lines 194-195 only)
- Create: `host/test/kc/p4/test_mva_tmove.cpp`

**Interfaces:**
- Consumes: contract 4.11 (`manual_move`), 4.10 (`toolhead:manual_move`), 3.8 (the plan 2 pin), 7.1 (retires `toolhead.cpp:197`); F1 5.4 (`move`, `manual_move`).
- Produces: `ToolHeadImpl::move` (`:472-483`: a zero move returns; `kin_->check_move(move)` only for a kinematic move, then `extruder_->check_move` when `axes_d[3]`, then `commanded_pos_ = end_pos`, `add_move`, `check_pause` when `print_time_ > need_check_pause_`) and `manual_move` (`:484-490`; the entries of `coord` that are not `nullopt` replace the commanded values, then `move`, then the event); the kinematics call is `mvk`'s and its stub throws here, so no test below makes a kinematic move through `move` (its order before the extruder's is pinned in MA.13); the plan 2 pin changes in place: line 195 becomes `KC_CHECK_EQ(what_of([&] { th->move({0., 0., 0., 0.}, 1.0); }), std::string());   // a zero move is a no-op (toolhead.py:473-474)` and the comment of line 194 drops "of plan 3" (line 152 is the dual-carriage pin that `mvk` renumbers: not touched here); 5 tests.

- [ ] **Step 1: Write the failing tests** in `test_mva_tmove.cpp` (`MvRig` line first):
```cpp
KC_TEST(p4mva_tmove_zero_length_is_noop) {   // :473-474: an all-zero move changes nothing, the extruder is not even asked
  const size_t n0 = f.rows().size(); th->move({0, 0, 0, 0}, 50.); CHECK(th->lookahead().empty()); KC_CHECK_EQ(ex.check_calls, 0); KC_CHECK_EQ(mv_evs(f, n0).size(), (size_t)0); }
KC_TEST(p4mva_tmove_extrude_only_queues_and_checks_pause) {   // :479-483: extruder.check_move once, commanded_pos = end_pos, queued; print_time (0.0) > need_check_pause (-1.0) so _check_pause: Priming
  th->move({0, 0, 0, 5}, 50.); KC_CHECK_EQ(ex.check_calls, 1); CHECK((th->get_commanded_pos() == std::vector<double>{0, 0, 0, 5})); CHECK(!th->lookahead().empty()); KC_CHECK_EQ(th->special_queuing_state(), std::string("Priming")); CHECK(th->priming_timer() != nullptr); }
KC_TEST(p4mva_tmove_extruder_error_changes_nothing) {   // the checks run before any state change (F1 5.4)
  ex.throw_text = "Extrude only move too long (5.000mm vs 2.000mm)"; KC_CHECK_EQ(mv_what_of([&] { th->move({0, 0, 0, 5}, 50.); }), ex.throw_text); CHECK(th->lookahead().empty()); CHECK((th->get_commanded_pos() == std::vector<double>{0, 0, 0, 0})); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); }
KC_TEST(p4mva_tmove_manual_move_replaces_given_axes_and_sends_event) {   // :484-490: a nullopt entry keeps the commanded value; the event follows the move
  const size_t n0 = f.rows().size(); th->manual_move({std::nullopt, std::nullopt, std::nullopt, 2.5}, 50.); CHECK((th->get_commanded_pos() == std::vector<double>{0, 0, 0, 2.5})); const auto e = mv_evs(f, n0); KC_CHECK_EQ(e.back(), std::string("send_event|toolhead:manual_move|")); }
KC_TEST(p4mva_tmove_idle_stall_counts_after_priming_flush) {   // :390-394: the priming handler sets check_stall_time = print_time; the next move's _check_pause counts a stall (est_print_time 0.0 < check_stall_time) and clears it
  th->dwell(0.); auto t = th->priming_timer(); t->callback(0.1); KC_CHECK_EQ(th->print_stall(), 0); th->move({0, 0, 0, 1}, 50.); KC_CHECK_EQ(th->print_stall(), 1); KC_CHECK_BITS_EQ(th->check_stall_time(), 0.0); KC_CHECK_EQ(th->special_queuing_state(), std::string("Priming")); }
```
- [ ] **Step 2: Run.** `UT 10 p4mva_tmove_` fails with `ToolHead.move: plan 3`; `UP 10 motion_toolhead_` still passes (the old pin holds).
- [ ] **Step 3: Implement** `move` and `manual_move`; edit lines 194-195 of the plan 2 test as Produces says.
- [ ] **Step 4: Run to see it pass.** `UT 10 p4mva_tmove_` ends `5 passed, 0 failed, 0 skipped`; `UP 10 motion_toolhead_` ends with no failure.
- [ ] **Step 5: Commit**, subject "kc: MA.10 ToolHead move and manual_move".

### Task MA.11: `drip_move`, `_update_drip_move_time`

**Files:**
- Modify: `host/src/kc/motion/toolhead.cpp`, `host/src/kc/motion/toolhead_impl.h` (private: `drip_completion_`)
- Create: `host/test/kc/p4/test_mva_drip.cpp`

**Interfaces:**
- Consumes: contract 4.11 (`drip_move`), 4.4 (`ph::kc::DripModeEndSignal`, a `KcError`); F1 5.7 (cadence 0.05 s, one flush group per segment); `hom` calls it from `HomingMove` (after HO-M).
- Produces: `drip_move` (`:525-551`: the `try` around `move` sets the flush timer to NOW and runs `flush_step_generation()` before re-throwing a `CommandError`; a `DripModeEndSignal` from `lookahead.flush()` is caught: `lookahead.reset()`, `trapq_.finalize_moves(kNever, 0.)`) and `update_drip_move_time` (`:509-523`; its `wait_time > 0 && can_pause_` branch is the plan 5 shell); 3 tests.

- [ ] **Step 1: Write the failing tests** in `test_mva_drip.cpp` (`MvRig` line first; `auto done = std::make_shared<ph::kc::Completion>(f.reactor);`):
```cpp
KC_TEST(p4mva_drip_runs_segments_and_leaves_need_prime) {   // :525-551, never-completed completion: the move lasts 0.1000005 s (E 5 mm at 50: accel_t = decel_t = 5e-7), so the groups are dwell(0.001) 1, segments 0.05 / 0.05 / 5e-7 one each, the move's own _advance_move_time 1, the final flush_step_generation 1: six
  auto spy = mv_spy(*th); th->drip_move({0, 0, 0, 5}, 50., done); KC_CHECK_EQ(spy->size(), (size_t)6); CHECK(th->lookahead().empty()); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); KC_CHECK_BITS_EQ(th->flush_timer()->waketime, kNow); CHECK(!th->do_kick_flush_timer()); KC_CHECK_EQ(ex.moves.size(), (size_t)1); }
KC_TEST(p4mva_drip_completed_ends_before_first_segment) {   // :515-516 and 541-546: test() true raises DripModeEndSignal before print_time moves (0.25 + 0.001 from the first dwell); drip_move catches it and resets the queue
  done->complete(Value()); th->drip_move({0, 0, 0, 5}, 50., done); CHECK(th->lookahead().empty()); CHECK(std::fabs(th->print_time() - 0.251) < 1e-9); KC_CHECK_EQ(ex.moves.size(), (size_t)1); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); }
KC_TEST(p4mva_drip_command_error_restores_flush_timer) {   // :536-540
  ex.throw_text = "Extrude only move too long"; KC_CHECK_EQ(mv_what_of([&] { th->drip_move({0, 0, 0, 5}, 50., done); }), ex.throw_text); KC_CHECK_BITS_EQ(th->flush_timer()->waketime, kNow); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); CHECK(th->lookahead().empty()); }
```
- [ ] **Step 2: Run.** `UT 11 p4mva_drip_` fails with `ToolHead.drip_move: plan 3`.
- [ ] **Step 3: Implement** both; the check is `Completion::test()`; the `DripModeEndSignal` thrown from `update_drip_move_time` passes through `process_moves` and `LookAheadQueue::flush` (the erase of the prefix comes after the call, so the queue stays and `reset` clears it).
- [ ] **Step 4: Run to see it pass.** `UT 11 p4mva_drip_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MA.11 drip_move".

### Task MA.12: The four commands: `G4`, `M400`, `SET_VELOCITY_LIMIT`, `M204`

**Files:**
- Modify: `host/src/kc/motion/toolhead.cpp`, `host/test/kc/p3/test_motion_toolhead.cpp` (line 200 only), `host/test/kc/p4/mva_testenv.h` (the helper `mv_cmd`)
- Create: `host/test/kc/p4/test_mva_cmd.cpp`

**Interfaces:**
- Consumes: contract 4.4 (D9, D21: a handler returns `Step::done()`, the library getters raise `ph::gc::CommandError`), 4.7 (`get_float_opt`), 3.8, 7.1 (retires `toolhead.cpp:96-100`); F1 5.8; F2 18 (`m13`, `m14`, `m27`, `m39` exercise them).
- Produces: the four handlers (`:619-675`; `SET_VELOCITY_LIMIT` reads `VELOCITY` above 0, `ACCEL` above 0, `SQUARE_CORNER_VELOCITY` minval 0, `MINIMUM_CRUISE_RATIO` minval 0 below 1, then `ACCEL_TO_DECEL` above 0 only when the ratio is absent; the report is four `%.6f` lines through `respond_info`; `printer.set_rollover_info` has no counterpart) registered in the constructor's order and with its help rule; the `klippy:shutdown` handler `ToolHead._handle_shutdown` stays a shell and its plan number becomes 4 (Q2; no test: plan 2 pins only its registration row); `mv_cmd(f, line, out)` in `mva_testenv.h` (`parse_line`, a `GCodeCommand` whose respond callback appends to `out`, `reparse_extended()` when `is_traditional_gcode` is false, `registry().set_ready(true)`, `registry().find(name)->fn(cmd)`; returns the `what()` of a thrown exception, `""` otherwise); the plan 2 pin at `test_motion_toolhead.cpp:200` (line 200 only; line 199, the plain `CHECK(reg.find("G4") != nullptr);`, stays as it is) becomes `... fn(cmd) ...), std::string());` (the G4 handler now runs `dwell(0.)`); 7 tests.

- [ ] **Step 1: Write the failing tests** in `test_mva_cmd.cpp` (`MvRig` line first):
```cpp
KC_TEST(p4mva_cmd_g4_dwells_in_seconds) {   // :619-622: P in milliseconds; F2 18 (m13)
  std::string out; mv_cmd(f, "G4 P500", out); CHECK(std::fabs(th->print_time() - 0.75) < 1e-9); mv_cmd(f, "G4", out); CHECK(std::fabs(th->print_time() - 0.75) < 1e-9); }
KC_TEST(p4mva_cmd_g4_negative_p_error) { std::string out; KC_CHECK_EQ(mv_cmd(f, "G4 P-1", out), std::string("Error on 'G4 P-1': P must have minimum of 0.0")); }   // m27
KC_TEST(p4mva_cmd_m400_flushes_to_need_prime) { std::string out; th->dwell(0.); mv_cmd(f, "M400", out); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); }
KC_TEST(p4mva_cmd_set_velocity_limit_report) {   // :657-660: no argument given: respond_info of the four lines
  std::string out; mv_cmd(f, "SET_VELOCITY_LIMIT", out); for (const char* l : {"// max_velocity: 200.000000", "// max_accel: 3000.000000", "// minimum_cruise_ratio: 0.500000", "// square_corner_velocity: 5.000000"}) CHECK(out.find(l) != std::string::npos); }
KC_TEST(p4mva_cmd_set_velocity_limit_applies_and_recomputes) {   // :627-656
  std::string out; mv_cmd(f, "SET_VELOCITY_LIMIT VELOCITY=120 ACCEL=1000 SQUARE_CORNER_VELOCITY=3", out); CHECK(out.empty()); KC_CHECK_BITS_EQ(th->max_velocity(), 120.0); KC_CHECK_BITS_EQ(th->max_accel(), 1000.0); KC_CHECK_BITS_EQ(th->square_corner_velocity(), 3.0);
  CHECK(std::fabs(th->junction_deviation() - 9.0 * (std::sqrt(2.) - 1.) / 1000.) < 1e-15); KC_CHECK_BITS_EQ(th->max_accel_to_decel(), 500.0);
  mv_cmd(f, "SET_VELOCITY_LIMIT MINIMUM_CRUISE_RATIO=0.25", out); KC_CHECK_BITS_EQ(th->max_accel_to_decel(), 750.0);
  mv_cmd(f, "SET_VELOCITY_LIMIT ACCEL_TO_DECEL=500", out); KC_CHECK_BITS_EQ(th->min_cruise_ratio(), 0.5);   // 1 - min(1, 500 / the current max_accel 1000)
  mv_cmd(f, "SET_VELOCITY_LIMIT ACCEL=2000 ACCEL_TO_DECEL=500", out); KC_CHECK_BITS_EQ(th->min_cruise_ratio(), 0.75); }   // 1 - 500 / the new ACCEL
KC_TEST(p4mva_cmd_set_velocity_limit_error_texts) {   // m27, m39
  std::string out; KC_CHECK_EQ(mv_cmd(f, "SET_VELOCITY_LIMIT VELOCITY=0", out), std::string("Error on 'SET_VELOCITY_LIMIT VELOCITY=0': VELOCITY must be above 0.0")); KC_CHECK_EQ(mv_cmd(f, "SET_VELOCITY_LIMIT MINIMUM_CRUISE_RATIO=1", out), std::string("Error on 'SET_VELOCITY_LIMIT MINIMUM_CRUISE_RATIO=1': MINIMUM_CRUISE_RATIO must be below 1.0")); }
KC_TEST(p4mva_cmd_m204_forms) {   // :661-675; m14, m27
  std::string out; mv_cmd(f, "M204 S1500", out); KC_CHECK_BITS_EQ(th->max_accel(), 1500.0); mv_cmd(f, "M204 P2000 T1000", out); KC_CHECK_BITS_EQ(th->max_accel(), 1000.0);
  out.clear(); mv_cmd(f, "M204 P100", out); CHECK(out.find("// Invalid M204 command \"M204 P100\"") != std::string::npos); KC_CHECK_BITS_EQ(th->max_accel(), 1000.0); KC_CHECK_EQ(mv_cmd(f, "M204 S0", out), std::string("Error on 'M204 S0': S must be above 0.0")); }
```
- [ ] **Step 2: Run.** `UT 12 p4mva_cmd_` fails with `ToolHead.cmd_G4: plan 3`.
- [ ] **Step 3: Implement** the handlers as lambdas capturing `this`, each returning `ph::gc::Step::done()`; `snprintf("%.6f")` for the report; `motion_shell_event(lbl::ToolHeadHandleShutdown, 4)`; the two edits of the plan 2 test.
- [ ] **Step 4: Run to see it pass.** `UT 12 p4mva_cmd_` ends `7 passed, 0 failed, 0 skipped`; `UP 12 motion_toolhead_` ends with no failure.
- [ ] **Step 5: Commit**, subject "kc: MA.12 toolhead commands".

### Task MA.13: `set_position` and the integration tests (needs HO-A and `s4-mvk`)

**Files:**
- Modify: `host/src/kc/motion/toolhead.cpp`
- Create: `host/test/kc/p4/test_mva_integ.cpp`

**Interfaces:**
- Consumes: contract 4.11 (`set_position`), 4.10 (`toolhead:set_position`), 4.17 (`CartKinematics::set_position`, `check_move`, `get_status`: `mvk`; `motor_enable`: `mod` A-set; `set_digital`: `mcu` A-set); F1 5.6, 8.2; the tape of `m01` (`TAPE/m01` rows 77, 92, 116, 126, 136, 146, 158, 169: the X `itersolve_generate_steps` times).
- Produces: `ToolHeadImpl::set_position` (`:460-467`: `flush_step_generation()`, `trapq_.set_position(print_time_, x, y, z)`, `commanded_pos_ = newpos`, `kin_->set_position(newpos, homing_axes)`, event `toolhead:set_position`); 5 tests.

- [ ] **Step 1: Pre-flight.** The controller has merged HO-A and, by exchange X3, the reviewed `s4-mvk` into this branch: `git log --format=%s | command grep -cxF "kc: hand-off HO-A"` prints a number of at least 1 (2 on this receiver: the merge commit `kc: hand-off HO-A` and the controller's empty commit with the same subject that it merges; the count only proves presence) and `command grep -n "NotPortedError" host/src/kc/motion/kinematics.cpp host/src/kc/motion/stepper_enable.cpp host/src/kc/mcu/digital_out.cpp` lists only the dual-carriage refusal (plan 5); if not, stop and report (cross-track need).
- [ ] **Step 2: Write the failing tests** in `test_mva_integ.cpp` (`MvRig` line, then `f.identify(); f.connect();` as plan 2's `test_motion_extruder.cpp` does):
```cpp
KC_TEST(p4mva_integ_m01_flush_generator_times) {   // the whole m01 sequence; the expected times are the X generate_steps arguments of TAPE/m01 (hex)
  auto spy = mv_spy(*th); th->note_step_generation_scan_time(0.02); th->register_lookahead_callback([](double) {}); th->get_last_move_time(); th->set_position({0, 0, 0, 0}, {0, 1, 2}); th->move({50, 0, 0, 0}, 50.);
  th->get_last_move_time(); th->dwell(0.1); th->get_last_move_time(); th->dwell(0.1); th->dwell(0.5); th->wait_moves();   // the EOF tail without the messages: request_restart, motor_off, dwell(0.5), wait_moves (F1 5.6)
  const std::vector<double> want = {0x0.0p+0, 0x1.999999999999ap-5, 0x1.8000000000000p-1, 0x1.4000000000000p+0, 0x1.4444444444444p+0, 0x1.5dddddddddddep+0, 0x1.7777777777778p+0, 0x1.f777777777778p+0};
  KC_CHECK_EQ(spy->size(), want.size()); for (size_t i = 0; i < want.size() && i < spy->size(); i++) KC_CHECK_BITS_EQ((*spy)[i], want[i]); CHECK(std::fabs(th->print_time() - 1.986667) < 1e-6); }
KC_TEST(p4mva_integ_set_position_flushes_and_reports) {   // :460-467: the event row, the homed axes of the kinematics, the 12-key status
  const size_t n0 = f.rows().size(); th->set_position({1, 2, 3, 4}, {0, 1, 2}); CHECK((th->get_commanded_pos() == std::vector<double>{1, 2, 3, 4})); KC_CHECK_EQ(mv_evs(f, n0).back(), std::string("send_event|toolhead:set_position|"));
  StatusVal st = th->get_status(0.0); KC_CHECK_EQ(st.entries().size(), (size_t)12); KC_CHECK_EQ(st.find("homed_axes")->as_str(), std::string("xyz")); }
KC_TEST(p4mva_integ_lazy_flush_of_kinematic_moves) {   // three collinear 1 mm moves at 1 mm/s through ToolHead::move: the third add flushes the first (MA.8's hand derivation); main state; two stay queued
  th->set_position({0, 0, 0, 0}, {0, 1, 2}); th->move({1, 0, 0, 0}, 1.); th->move({2, 0, 0, 0}, 1.); th->move({3, 0, 0, 0}, 1.); KC_CHECK_EQ(th->special_queuing_state(), std::string()); CHECK(!th->lookahead().empty()); CHECK(th->lookahead().get_last() != nullptr); }
KC_TEST(p4mva_integ_out_of_range_changes_nothing) {   // m20 (F2 1): "Move out of range: 500.000 0.000 0.000 [0.000]"; commanded position and queue unchanged
  th->set_position({0, 0, 0, 0}, {0, 1, 2}); KC_CHECK_EQ(mv_what_of([&] { th->move({500, 0, 0, 0}, 50.); }), std::string("Move out of range: 500.000 0.000 0.000 [0.000]")); CHECK((th->get_commanded_pos() == std::vector<double>{0, 0, 0, 0})); CHECK(th->lookahead().empty()); }
KC_TEST(p4mva_integ_kinematic_check_runs_before_extruder_check) {   // :476-479: a move that both checks would refuse reports the kinematics' error, and the extruder is never asked
  ex.throw_text = "extruder error"; th->set_position({0, 0, 0, 0}, {0, 1, 2}); KC_CHECK_EQ(mv_what_of([&] { th->move({500, 0, 0, 5}, 50.); }), std::string("Move out of range: 500.000 0.000 0.000 [5.000]")); KC_CHECK_EQ(ex.check_calls, 0); }
```
- [ ] **Step 3: Run.** `UT 13 p4mva_integ_` fails with `ToolHead.set_position: plan 3`.
- [ ] **Step 4: Implement** `set_position`. If the m01 test is off by one group or one ulp, the defect is in MA.3 to MA.9 (the values are the reference's): fix it there, never in the test.
- [ ] **Step 5: Run to see it pass.** `UT 13 p4mva_integ_` ends `5 passed, 0 failed, 0 skipped`.
- [ ] **Step 6: Commit**, subject "kc: MA.13 set_position and toolhead integration tests".

### Task MA.14: Merge-readiness check and the as-built note (contract 2.1 last paragraph, 8.4, 3.8)

**Files:**
- Create: `docs/dev/kc-as-built-p4-mva.md`

**Interfaces:**
- Consumes: everything above; contract 2.1 (what must pass before the merge), 8.2 (stage lines), 8.4 (partial stages), 3.8 (plan 2 pins), 7.1 (shell bookkeeping), Q2.
- Produces: the verdicts below and the note: the public additions to `toolhead_impl.h` (the accessors of MA.1, `status_with`, `LookAheadQueue::plan`, the `friend`, `drip_completion_`), `mva_testenv.h`, the three new plan 5 shell sites (the `can_pause_` branches), the one-ulp remark of `_calc_print_time` (F1 5.4: a test asserts bits only where a tape value exists), measured numbers, deviations.

- [ ] **Step 1: Guard.** `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (10 checks, <n> stubs)` (no rule-6 word; no new `dynamic_cast`: the RTTI ratchet literal does not move).
- [ ] **Step 2: The `p4mva_` group.** `UT 14 p4mva_` ends `59 passed, 0 failed, 0 skipped`, and `JW JT --name s2-p4-mva-list --target kc_p4_tests --run './kc_p4_tests --list | grep -c ^p4mva_'` prints `59` (MA.1 to MA.5: 1 + 3 + 4 + 2 + 3 + 2 = 15; MA.6 to MA.13: 5 + 6 + 6 + 7 + 5 + 3 + 7 + 5 = 44; together 59). The whole executables: `JW JT --name s2-p4-mva-all --target kc_p4_tests --target kc_p3_tests --run './kc_p4_tests; ./kc_p3_tests'` ends `<n> passed, 0 failed, 0 skipped` for both, with the plan 2 floor of `docs/dev/kc-as-built-p4-base.md`.
- [ ] **Step 3: Sanitizers.** `JW JT --name s2-p4-mva-san --target kc_p4_tests --run 'cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo "asan-init kc_p4_tests $(nm kc_p4_tests | grep -c __asan_init)" && ./kc_p4_tests p4mva_ 2>&1 | tail -n 3'`: `asan-init kc_p4_tests` above 0, last line `59 passed, 0 failed, 0 skipped`, no `AddressSanitizer` or `runtime error:` line (the ownership of queued `Move` objects is the point).
- [ ] **Step 4: Plan 2 pins, shells and the config phase (contract 3.8, 7.1).** `command grep -n "plan 3\|NotPortedError" host/test/kc/p3/test_motion_toolhead.cpp` lists only line 37 (the helper), line 151 (a comment that contains `plan 3`, left as it is) and line 152 (the dual-carriage pin, `mvk`'s renumbering); `command grep -n "throw NotPortedError\|motion_shell_" host/src/kc/motion/toolhead.cpp host/src/kc/motion/move.cpp host/src/kc/motion/lookahead.cpp` lists only the `motion_shell_event(lbl::ToolHeadHandleShutdown, 4)` line (the `ToolHead._handle_shutdown` shell, plan 4) and the three `throw NotPortedError("...: pause", 5)` lines (plan 5; the include of `motion_shell.h`, the config-phase `catch (const NotPortedError&)` and the rethrows of the two timer handlers do not match the pattern, and MA.4's placeholder `ToolHead._flush_handler: main state` is gone): record both counts in the note (9 sites retired, 1 renumbered). `UP 14 motion_` ends with no failure. The constructor of `ToolHeadImpl` changed in MA.4 (the flush-handler timer) and MA.12 (the four commands), so the config phase is checked as MK.9 step 3 does: `KG G4 --only 4,5,6,11` prints no `[FAIL` and every stage ends `[ok]` (stage 4 builds the homes that stage 5 reads under this prefix).
- [ ] **Step 5: Branch gate.** `KG G5 --branch` ends `GATE G5: PASS (partial: ...)` on the committed tree: `paths` and `old` print `[ok]`; `unit` prints `g5 unit p4mva: 59 passed, 0 failed, 0 skipped [ok]` and the `p4t0` line, and, for every other group, `needs <token>` on a branch whatever the history holds; HO-A is in the branch (MA.13), so `ckpt` runs in full and prints `g5 ckpt: m21 ran, end=eof_restart, t=<n> rows [ok]` and `g5 ckpt: m21 tape and M classes equal [ok]`; `run`, `compare`, `fuzz`, `sanitizers` print `needs HO-B`. The first end-to-end evidence for the whole chain is G5 on the merged tree (`m01`, `m05`, `m12`, `m19`, `m20`, `m23`): a divergence found there is fixed on this branch before HO-M.
- [ ] **Step 6: Write `docs/dev/kc-as-built-p4-mva.md`** with the items of Produces and what the unit tests cannot pin and G5 must: the kinematic call order on the merged state (MA.13 test 5), the `toolhead:sync_print_time` one-ulp firing, the consumers of `check_busy` (`idle_timeout`), and the deviation of the `mva_testenv.h` copy of `MotionFixture` (contract Changes 29). Commit (`git add docs/dev/kc-as-built-p4-mva.md`), subject "kc: MA.14 as-built note and merge readiness". This is a docs-only commit after the verdict of Step 5: run `KG G5 --branch --only 10` and expect the `paths` line `[ok]` with `paths head` naming this commit. **After this task is reviewed and committed the controller can merge the second part of `mva` (HO-M, with `mvk` and `mve`).**
