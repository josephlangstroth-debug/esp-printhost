# Stage 2 Plan 3, mod track (stepper_enable, idle_timeout, motion_report, firmware_retraction, force_move, input_shaper)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build `stepper_enable`, `idle_timeout`, `motion_report`, `firmware_retraction`, `force_move` and the none shaper of `input_shaper`.

**Architecture:** The A-set (`stepper_enable`, `idle_timeout`) is what the EOF tail needs; the rest follow after HO-A and HO-M, with a seam in `StepperEnablePin` so that tests run before `McuDigitalOut::set_digital` exists.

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

## Track mod

Branch `s4-mod` in `/home/joseph/klipper-esp32-full/wt-s4-mod` (contract 2.1), forked at HO-0 from `stage2-core`. The track delivers the runtime of `stepper_enable` (`motor_enable`, `motor_disable`, `motor_off`, `motor_debug_enable`, the `gcode:request_restart` handler, `M18`, `M84`, `SET_STEPPER_ENABLE`, status), `idle_timeout` (both handlers, the timer, `SET_IDLE_TIMEOUT`, status), `force_move` (`FORCE_MOVE`, `STEPPER_BUZZ`, `SET_KINEMATIC_POSITION`), `firmware_retraction` (the four commands, status), `input_shaper` (`SET_INPUT_SHAPER` with the none shaper) and the `motion_report` status; it retires 18 plan 2 shells and renumbers two (contract 7.1, 3.8).
A-set (merged at milestone A): MD.1 to MD.5 (`stepper_enable` motor functions, `motor_off`, the request_restart handler and status; `idle_timeout` handler, timer body and status). **After MD.5 is reviewed and committed the controller can merge the A-set** (the EOF tail sends `gcode:request_restart` and, through `get_last_move_time`, `toolhead:sync_print_time`). The rest, MD.6 to MD.13, is the second merge before HO-B (contract 2.2).
Hand-offs it waits for: none for MD.1 to MD.6 and the first four tests of MD.10 and of MD.12 (fakes: `MdToolHead`, `MdPin`, direct handler calls); MD.7 needs HO-A (mva's `ToolHeadImpl::get_extruder_name` of MA.2 and the real toolhead object of the `kMdChain` tests); MD.8, MD.9 and the last four tests of MD.10 need HO-A (`McuDigitalOut::set_digital`, `GCodeDispatch::get_mutex`, `run_script_from_command`); MD.11 and the last three tests of MD.12 need HO-M (`s4-mvk`: `McuStepperImpl::set_position`, `units_in_radians`, `set_stepper_kinematics_borrowed`; `s4-mva`'s flush chain); the last test of MD.11 needs `py_radians` of `s4-num` (exchange X5 of contract 2.2, after NU.2). It hands the bodies of `stepper_enable` and `idle_timeout` to the EOF tail at HO-A and the status bodies of `firmware_retraction` and `motion_report` before HO-B (contract 4.2).
Gate that closes it: the `p4mod_` group (63 tests), `paths` and `old` of G5 on the branch, then milestone B on the merged tree (contract 2.1 last paragraph, 8.4; MD.13).

Track conventions (every task). Cluster jobs only (the owner's rule: every compile, test, reference run and batch job runs on the jogelab cluster over all capable nodes, never on the 2-core laptop); the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash -n` and text filters (`sed`, `awk`, `cmp`, `diff`, `sort`, `wc`, `tr`; write `command grep`, plain `grep` appears only inside run strings); never python (not even `python3 --version`), cmake, ninja, a compiler or a test executable. Run from `/home/joseph/klipper-esp32-full/wt-s4-mod`. Shorthands, written out literally: `JT` = `host/tools/jogelab-test.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000` (musl, every unit run); `UT <n> <filter>` = `JW JT --name s2-p4-mod-ut --target kc_p4_tests --run './kc_p4_tests <filter>'`; `UP <n> <filter>` = the same with `kc_p3_tests` and name `s2-p4-mod-ut` (plan 2 regressions); `KG <args>` = `GATE_PREFIX=s2-p4-mod- bash host/tools/kc_gate.sh --track p4 <args>`. Job names are `s2-p4-mod-<what>` (a measurement outside a gate: `s2-p4-mod-meas-<what>`). A C++ unit run passes when its last line is `<k> passed, 0 failed, 0 skipped` with k the number the step names (the registry filter is a SUBSTRING match, so every name holds `p4mod_` once at position 0; exit 77 and any skip are failures); a Python unittest run (none is planned) passes when its last line is exactly `OK` with no skipped test. Because the skeleton holds throwing stubs, a "see it fail" run builds and fails on a check line or on the stub text (`<site>: plan 3`), not on a link error, unless the step says otherwise. Run strings hold no single quote (inner quotes are double). Test files keep every helper in an anonymous namespace (contract 3.7); shared helpers are in `host/test/kc/p4/mod_testenv.h` (MD.1), every name prefixed `Md`, `md_` or `kMd`; `th`, `en`, `f` in a snippet are an `MdToolHead`, a loaded `StepperEnableImpl` and an `MdFixture`; `KC_CHECK_EQ` binds its first argument with `auto&&`, so bind a returned vector before indexing it. A command is run with `md_run(f, "<line>")` (parse, find, call the registered handler as the dispatch loop would, `.error` = the text of a `ph::gc::CommandError` or `ph::kc::CommandError`, `.out` = the raw respond lines, `respond_info` lines start with `// `); command errors are `ph::kc::CommandError` (D9), config-time errors `ConfigError`. Python's `%.2f`, `%.3f`, `%.5f`, `%.6f` are `std::snprintf` of the same format (as `bed_mesh.cpp:56`); a `%d` of a real truncates toward zero; sums and products are written in Python's order (the core builds with `-ffp-contract=off`); `min`, `max`, `**2` and `sqrt` go through `pynum::py_min`, `py_max`, `py_pow2`, `py_sqrt`. Events and timers are used only through `printer.send_event`, `register_timer`, `update_timer` (they write the E rows). Where a step names a Python line it is `K/extras/<file>:<line>`; facts are cited `F2 <n>` and `F1 <n>`. A shell that stays is `throw NotPortedError("<Class.method>", <plan>)` with no try around it (a Python bare `except` does not swallow a shell). A `klippy:shutdown` handler's exception is swallowed at registration (`Printer::register_event_handler` wraps every such handler in a try that drops a `std::exception`, `printer.cpp:118-121`), so no test observes a shutdown shell through `send_event`. Contract rules 4, 6 and 7 hold for every code text (no marker word; none of the rule-6 words in `host/src/kc`, no `catch (...)`, no `dynamic_cast`, no personal name or LAN address). New C++ files start with `// SPDX-License-Identifier: GPL-3.0-only`. Commits: `git commit -m "kc: MD.<n> <title>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed; after each commit `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (`.


### Task MD.1: Test environment
**Files:**
- Create: `host/test/kc/p4/mod_testenv.h`, `host/test/kc/p4/test_mod_env.cpp`
**Interfaces:**
- Consumes: contract 3.1 (`p4_testenv.h`: its `TestHostEnv`; copy `load_text` from `host/test/kc/p3/p3_testenv.h` if `p4_testenv.h` lacks it), 3.7, 4.10, 4.11 (the `ToolHead` virtuals with throwing defaults); the models `host/test/kc/p3/motion_testenv.h` and `test_io_util.h` (another executable's directory: copy, never include).
- Produces (anonymous namespace): `kMdMcu`, `kMdPrinter`, `kMdProbe`, `kMdExtruder`, `kMdStepperX/Y/Z` (copies of the plan 2 constants), `kMdRetraction` (`[firmware_retraction]` with `retract_length: 0.8`, `retract_speed: 35`, `unretract_extra_length: 0.1`, `unretract_speed: 25`: the bare1 values, F2 16), `kMdChain` (`kMdMcu + "[idle_timeout]\n[input_shaper]\n[force_move]\nenable_force_move: True\n" + kMdRetraction + kMdProbe + kMdPrinter + X + Y + Z + kMdExtruder`), `md_pinless(text)` (drops every `enable_pin:` line), `MdFixture` (the members and API of `MotionFixture` except `delta`: `MdFixture f(cfg, sections = false)`, `f.printer`, `f.root`, `f.reactor`, `f.mcu()`, `f.identify()`, `f.connect()`, `f.rows()`), `struct MdToolHead : ToolHead` (public `std::vector<std::string> log`, `std::vector<double> dwells`, `double last_move_time = 0.`, `std::vector<double> pos = {0,0,0,0}`, `BusyInfo busy = {0., 0., true}`; overrides log `"flush_step_generation"`, `"get_last_move_time"` (returns `last_move_time`), `"dwell <md_num>"`, `"wait_moves"`, `"note_mcu_movequeue_activity <md_num>"`, `"set_position <four md_num joined by comma> <homing axes joined by comma>"`, `get_position`, `check_busy`; the scan-time, lookahead and generator functions are no-ops), `md_toolhead(f)` (registers one under `"toolhead"` with `printer->registry().set`, returns it), `struct MdReply { std::string error; std::vector<std::string> out; }` and `MdReply md_run(MdFixture&, const std::string& line)` (`error` is `"<no such command>"` when the registry holds none), `md_stepper(f, name, step, dir, rotation_distance)` (a `std::unique_ptr<McuStepperImpl>` as plan 2's `make_stepper`), `md_stepper_radians(...)` (the same with the constructor's `units_in_radians` true), `ph::gc::GCodeCommand md_command(line)` (`parse_line`, an empty respond function, `need_ack` false, `reparse_extended()` unless `ph::gc::is_traditional_gcode(cmd)`, as the dispatch loop does: values of extended commands keep their case), `md_replace_first(text, from, to)`, `md_load<T>(f, name)` (`load_object` of a section, `static_pointer_cast`), `md_evs(f, n0)` (the plan 2 `evs` of the rows after `n0`), `md_what_of`, `md_num(double)` (the shortest text that reads back equal), `md_sent_index(McuModel&, text)` (plan 2 `sent_index`); 1 test.
- [ ] **Step 1: Write the failing test** in `test_mod_env.cpp`:
```cpp
KC_TEST(p4mod_env_fixture_and_fakes) {   // the fixtures stand for ToolHead and the dispatcher until HO-A
  MdFixture f(kMdMcu); auto th = md_toolhead(f); th->last_move_time = 1.5;
  CHECK(f.printer->lookup_as<ToolHead>("toolhead").get() == th.get());
  KC_CHECK_BITS_EQ(th->get_last_move_time(), 1.5); th->dwell(0.1); th->wait_moves();
  KC_CHECK_EQ(th->log, (std::vector<std::string>{"get_last_move_time", "dwell 0.1", "wait_moves"})); KC_CHECK_EQ(th->dwells.size(), (size_t)1);
  KC_CHECK_EQ(md_run(f, "NOSUCH").error, std::string("<no such command>")); KC_CHECK_EQ(md_num(0.27), std::string("0.27"));
}
```
- [ ] **Step 2: See it fail.** `UT 1 p4mod_env_` stops with a missing `mod_testenv.h`.
- [ ] **Step 3: Implement** `mod_testenv.h` as a copy of `motion_testenv.h` plus the fake and the two helpers above (renamed as listed; `md_run` builds `ph::gc::GCodeCommand gcmd(parsed.cmd, parsed.origline, parsed.params, false, <lambda appending to out>)` from `ph::gc::parse_line`, calls `reparse_extended()` when the entry is `extended`, then `entry->fn(gcmd)`). The verbatim copy of `MotionFixture` is the duplication that contract Changes 29 mandates and records; no helper is shared across tracks.
- [ ] **Step 4: See it pass.** `UT 1 p4mod_env_` ends `1 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MD.1 mod test environment".

### Task MD.2: `EnableTracking::motor_enable` and `motor_disable`
**Files:**
- Modify: `host/src/kc/motion/stepper_enable_impl.h`, `host/src/kc/motion/stepper_enable.cpp`, `host/test/kc/p4/mod_testenv.h`, `host/test/kc/p3/test_motion_enable.cpp` (the three asserts of `motion_enable_no_pin_and_lookup_errors` that pin `EnableTracking.motor_enable`, `.motor_disable`, `PrinterStepperEnable.motor_off`: delete the comment and the two motor asserts now, the `motor_off` assert in MD.3)
- Create: `host/test/kc/p4/test_mod_enable.cpp`
**Interfaces:**
- Consumes: contract 4.11 (the non-pure `motor_enable`, `motor_disable` of `EnableTracking`; if T0.7 already marked the two `EnableTrackingImpl` members `override`, keep it), 3.8; `K/extras/stepper_enable.py:11-23, 45-71`; F2 0.7, 8.
- Produces: `StepperEnablePin::set_enable(double)`, `set_disable(double)` (:16-23) and `virtual void send_digital(double print_time, int value)` (default `mcu_enable->set_digital(print_time, value)`; the one seam, so that tests of the A-set need no `McuDigitalOut`); virtual destructor; `EnableTrackingImpl::motor_enable`, `motor_disable` overrides; a private `arm()` that registers the guarded active callback (`alive_`), called by the constructor and by `motor_disable`; in `mod_testenv.h` `struct MdPin : StepperEnablePin` (`MdPin() : StepperEnablePin(nullptr, 0)`, public `std::vector<std::pair<double,int>> writes`, `send_digital` appends); 5 tests.
- [ ] **Step 1: Write the failing tests** in `test_mod_enable.cpp` (each builds `MdFixture f(kMdMcu + kMdStepperX + kMdStepperY)`, `auto x = md_stepper(f, "stepper_x", "PE2", "!PE3", 40.0)`, `auto pin = std::make_shared<MdPin>()`, `EnableTrackingImpl line(*x, pin)`):
```cpp
KC_TEST(p4mod_enable_motor_enable_order) {   // :54-59: every callback (t, True) in registration order, then set_enable, then the flag; a second call does nothing
  std::vector<std::string> log; line.register_state_callback([&](double, bool e) { log.push_back(e ? "a on" : "a off"); }); line.register_state_callback([&](double, bool e) { log.push_back(e ? "b on" : "b off"); });
  line.motor_enable(0.27); KC_CHECK_EQ(log, (std::vector<std::string>{"a on", "b on"})); KC_CHECK_EQ(pin->writes.size(), (size_t)1); KC_CHECK_BITS_EQ(pin->writes[0].first, 0.27); KC_CHECK_EQ(pin->writes[0].second, 1); CHECK(line.is_motor_enabled());
  line.motor_enable(0.5); KC_CHECK_EQ(log.size(), (size_t)2); KC_CHECK_EQ(pin->writes.size(), (size_t)1);
}
KC_TEST(p4mod_enable_motor_disable_rearm) {   // :60-67: only when enabled; callbacks (t, False), set_disable, flag, the active callback is armed again (F2 0.7)
  line.motor_disable(0.1); KC_CHECK_EQ(pin->writes.size(), (size_t)0); KC_CHECK_EQ(x->active_callback_count(), (size_t)1);   // not enabled: nothing; the constructor armed one
  line.motor_enable(0.27); line.motor_disable(0.8); KC_CHECK_EQ(pin->writes.size(), (size_t)2); KC_CHECK_EQ(pin->writes[1].second, 0); CHECK(!line.is_motor_enabled()); KC_CHECK_EQ(x->active_callback_count(), (size_t)2);
}
KC_TEST(p4mod_enable_shared_pin_count) {   // :16-23: a pin shared by two lines is written on the first enable and the last disable only
  auto y = md_stepper(f, "stepper_y", "PE5", "!PE6", 40.0); EnableTrackingImpl other(*y, pin);
  line.motor_enable(1.0); other.motor_enable(2.0); line.motor_disable(3.0); KC_CHECK_EQ(pin->writes.size(), (size_t)1);
  other.motor_disable(4.0); KC_CHECK_EQ(pin->writes.size(), (size_t)2); KC_CHECK_BITS_EQ(pin->writes[1].first, 4.0); KC_CHECK_EQ(pin->writes[1].second, 0);
}
KC_TEST(p4mod_enable_no_pin_line) {   // :27-30: StepperEnablePin(None, 9999) never reaches set_digital; the state still toggles
  EnableTrackingImpl bare(*x, std::make_shared<StepperEnablePin>(nullptr, 9999));
  KC_CHECK_EQ(md_what_of([&] { bare.motor_enable(1.0); }), std::string()); CHECK(bare.is_motor_enabled());
  KC_CHECK_EQ(md_what_of([&] { bare.motor_disable(2.0); }), std::string()); CHECK(!bare.is_motor_enabled());
}
KC_TEST(p4mod_enable_first_move_enables) {   // F2 0.7: the active callback fires with the first move's start time (REF/m01 T#114: itersolve_check_active returns 0.27)
  chelper::Trapq tq; x->setup_itersolve_cartesian('x'); x->set_trapq(&tq);
  tq.append(0.27, 0., 0.1, 0., 0., 0., 0., 1., 0., 0., 0., 100., 0.); x->generate_steps(1.0);
  CHECK(line.is_motor_enabled()); KC_CHECK_EQ(pin->writes.size(), (size_t)1); KC_CHECK_BITS_EQ(pin->writes[0].first, 0.27); x->set_trapq(nullptr);
}
```
- [ ] **Step 2: See it fail.** `UT 2 p4mod_enable_` fails to compile (`MdPin` has no base `send_digital`).
- [ ] **Step 3: Implement** the pin methods as the Python lines say (`if (enable_count == 0) send_digital(t, 1); enable_count += 1`; `enable_count -= 1; if (enable_count == 0) send_digital(t, 0)`); `motor_enable` walks `callbacks_` then `enable_->set_enable`, sets `is_enabled_`; `motor_disable` does the same with `false`, `set_disable`, clears the flag and calls `arm()` last. In `test_motion_enable.cpp` delete the lines named under Files.
- [ ] **Step 4: See it pass.** `UT 2 p4mod_` ends `6 passed, 0 failed, 0 skipped`; `UP 2 motion_enable_` ends `<n> passed, 0 failed, 0 skipped` (record n).
- [ ] **Step 5: Commit**, subject "kc: MD.2 enable tracking motor functions".

### Task MD.3: `motor_off`, the request_restart handler, `get_status`
**Files:**
- Modify: `host/src/kc/motion/stepper_enable_impl.h`, `host/src/kc/motion/stepper_enable.cpp`, `host/test/kc/p3/test_motion_enable.cpp` (the comment and the `send_event("gcode:request_restart")` shell assert at the end of `motion_enable_constructor_rows`; the `motor_off` shell assert at the end of `motion_enable_no_pin_and_lookup_errors`)
- Modify: `host/test/kc/p4/test_mod_enable.cpp`
**Interfaces:**
- Consumes: MD.1, MD.2; contract 4.2 (`get_status` returns `StatusVal`), 4.10 (`gcode:request_restart` and `stepper_enable:motor_off` carry `{print_time}`), 4.11 (`ToolHead::dwell`, `get_last_move_time`; `PrinterStepperEnable::motor_off` is a non-pure virtual); `K/extras/stepper_enable.py:8, 91-98, 111-116`; F2 0.6, 8; F1 4.5.
- Produces: `StepperEnableImpl::motor_off() override` (:91-98, `DISABLE_STALL_TIME` 0.100 as `kDisableStallTime`; iterates `order_`, never the `std::map`: F2 0.6), the `gcode:request_restart` handler (owner `lbl::PrinterStepperEnableHandleRequestRestart`, ignores its argument and calls `motor_off`), `get_status` (`{"steppers": {name: Bool}}` in registration order); 4 tests.
- [ ] **Step 1: Write the failing tests** (config `kMdMcu + md_pinless(kMdStepperX) + md_pinless(kMdStepperY) + md_pinless(kMdStepperZ)`; `th = md_toolhead(f)`, `en = md_load<StepperEnableImpl>(f, "stepper_enable")`; the three steppers (`md_stepper` on PE2/!PE3, PE5/!PE6, PD4/!PD5) are registered with `Config c = f.root.getsection(name); en->register_stepper(c, *s);` (one named `Config` per stepper: `register_stepper` takes `Config&`, so never the temporary of `getsection`) in the order `stepper_y`, `stepper_x`, `stepper_z` so that a sorted walk is wrong; every state callback appends `"cb <name> on|off"` to `th->log`; a probe handler `f.printer->register_event_handler("stepper_enable:motor_off", "test", ...)` stores `std::get<double>(values[0])` in `seen` and appends `"event motor_off"` to `th->log`; `th->last_move_time = 1.5`; `stepper_y` and `stepper_z` are enabled first through `en->lookup_enable(...).motor_enable(1.0)` and the log is cleared; each test starts from this setup):
```cpp
KC_TEST(p4mod_enable_motor_off_sequence) {   // :91-98, F2 8: dwell, last move time, disable of the ENABLED lines in insertion order, event, dwell
  en->motor_off();
  KC_CHECK_EQ(th->log, (std::vector<std::string>{"dwell 0.1", "get_last_move_time", "cb stepper_y off", "cb stepper_z off", "event motor_off", "dwell 0.1"}));   // stepper_x was never enabled: no callback
  CHECK(!en->lookup_enable("stepper_y").is_motor_enabled()); CHECK(!en->lookup_enable("stepper_x").is_motor_enabled());
}
KC_TEST(p4mod_enable_motor_off_event_args) {   // contract 4.10: stepper_enable:motor_off carries {print_time}; the E row follows the disables
  size_t n0 = f.rows().size(); en->motor_off(); KC_CHECK_BITS_EQ(seen, 1.5);
  KC_CHECK_EQ(md_evs(f, n0), (std::vector<std::string>{"send_event|stepper_enable:motor_off|"}));
}
KC_TEST(p4mod_enable_request_restart_handler) {   // :115-116, F2 1.1: the EOF tail's event runs motor_off
  size_t n0 = f.rows().size(); EventArgs a; a.values = {Value(1.0)}; f.printer->send_event("gcode:request_restart", a);
  KC_CHECK_EQ(md_evs(f, n0), (std::vector<std::string>{"send_event|gcode:request_restart|", "send_event|stepper_enable:motor_off|"}));
  KC_CHECK_EQ(th->dwells.size(), (size_t)2); CHECK(!en->lookup_enable("stepper_z").is_motor_enabled());
}
KC_TEST(p4mod_enable_get_status) {   // :111-114: an insertion-ordered dict of Bool (F2 16: all false until a flush enables them)
  StatusVal st = en->get_status(0.); KC_CHECK_EQ(st.entries().size(), (size_t)1); KC_CHECK_EQ(st.entries()[0].first, std::string("steppers"));
  const auto& d = st.entries()[0].second.entries(); KC_CHECK_EQ(d.size(), (size_t)3);
  KC_CHECK_EQ(d[0].first, std::string("stepper_y")); KC_CHECK_EQ(d[1].first, std::string("stepper_x")); KC_CHECK_EQ(d[2].first, std::string("stepper_z"));
  CHECK(d[0].second.as_bool()); CHECK(!d[1].second.as_bool()); CHECK(d[2].second.kind() == StatusVal::Kind::Bool);
}
```
- [ ] **Step 2: See it fail.** `UT 3 p4mod_enable_motor_off` fails with `PrinterStepperEnable.motor_off: plan 3`; `UT 3 p4mod_enable_get_status` fails with the default `get_status` shell text.
- [ ] **Step 3: Implement.** `motor_off` is the Python body over `printer_.lookup_as<ToolHead>("toolhead")`, `send_event("stepper_enable:motor_off", args with values {print_time})`; the handler lambda replaces the event shell; `get_status` builds the nested dict with `StatusVal::dict()`/`set`. Delete the plan 2 asserts named under Files.
- [ ] **Step 4: See it pass.** `UT 3 p4mod_` ends `10 passed, 0 failed, 0 skipped`; `UP 3 motion_enable_` ends `<n> passed, 0 failed, 0 skipped` (same n as MD.2: only asserts were removed).
- [ ] **Step 5: Commit**, subject "kc: MD.3 motor_off, request_restart handler and enable status".

### Task MD.4: `IdleTimeout::handle_sync_print_time` (swapped argument names) and `get_status`
**Files:**
- Modify: `host/src/kc/motion/idle_timeout_impl.h`, `host/src/kc/motion/idle_timeout.cpp`
- Create: `host/test/kc/p4/test_mod_idle.cpp`
**Interfaces:**
- Consumes: MD.1; contract 4.10 (the `idle_timeout:printing` row and the swapped names), 4.2; `K/extras/idle_timeout.py:15-16, 34-38, 96-105`; F2 0.5, 0.13, 9; F1 5.5.
- Produces (public in `idle_timeout_impl.h`): `void handle_sync_print_time(double curtime, double print_time, double est_print_time)` (the Python parameter names: they are the event's `values[0]`, `values[1]`, `values[2]`, so "print_time" is the toolhead's ESTIMATE and "est_print_time" the toolhead's real print time), constants `kPinMinTime = 0.100`, `kReadyTimeout = .500`, accessors `const std::string& state() const`, `double last_print_start_systime() const`, `double idle_timeout() const`, `const TimerPtr& timeout_timer() const`, and `get_status` override; the event handler registered by `handle_ready` calls it; 4 tests (every test: `MdFixture f(kMdMcu + "[idle_timeout]\n")`, `md_toolhead(f)`, `auto idle = md_load<IdleTimeout>(f, "idle_timeout")`, `idle->handle_ready()`).
- [ ] **Step 1: Write the failing tests** in `test_mod_idle.cpp` (the event is `EventArgs a; a.values = {Value(5.0), Value(0.0), Value(0.27)}` = `{curtime, est_print_time, print_time}` of toolhead.py:335, with the first move's start 0.27 and the batch's 5.0 s ready time of REF/m05):
```cpp
KC_TEST(p4mod_idle_printing_event_value) {   // contract 4.10, F1 5.5: the value is the THIRD argument (the toolhead's print_time) plus PIN_MIN_TIME, not the estimate
  double seen = -1.; f.printer->register_event_handler("idle_timeout:printing", "test", [&](const EventArgs& a) { seen = std::get<double>(a.values.at(0)); });
  f.printer->send_event("toolhead:sync_print_time", a); KC_CHECK_BITS_EQ(seen, 0.27 + 0.100);
}
KC_TEST(p4mod_idle_sync_timer_wake) {   // F2 0.5: wake = curtime + (0.5 + print_time - est_print_time) with the swapped names = 5.0 + (0.5 + 0.0 - 0.27)
  size_t n0 = f.rows().size(); f.printer->send_event("toolhead:sync_print_time", a);
  KC_CHECK_EQ(md_evs(f, n0), (std::vector<std::string>{"send_event|toolhead:sync_print_time|", "timer|update|IdleTimeout.timeout_handler", "send_event|idle_timeout:printing|"}));   // F2 9: REF/m05 E#205-E#207
  const double w = idle->timeout_timer()->waketime; KC_CHECK_BITS_EQ(w, 5.0 + (0.5 + 0.0 - 0.27)); CHECK(fabs(w - 5.23) < 1e-12);   // the tape value 0x1.4eb851eb851ecp+2 (REF/m05 E#206) is compared bit for bit by G5
  KC_CHECK_EQ(idle->state(), std::string("Printing")); KC_CHECK_BITS_EQ(idle->last_print_start_systime(), 5.0);
}
KC_TEST(p4mod_idle_sync_ignored_while_printing) {   // :97-98
  f.printer->send_event("toolhead:sync_print_time", a); size_t n0 = f.rows().size(); EventArgs b; b.values = {Value(9.0), Value(0.0), Value(1.0)};
  f.printer->send_event("toolhead:sync_print_time", b); KC_CHECK_EQ(md_evs(f, n0), (std::vector<std::string>{"send_event|toolhead:sync_print_time|"})); KC_CHECK_BITS_EQ(idle->last_print_start_systime(), 5.0);
}
KC_TEST(p4mod_idle_get_status) {   // :34-38: Str state, Float printing_time (0.0 unless Printing), keys in that order
  StatusVal s0 = idle->get_status(7.5); KC_CHECK_EQ(s0.entries().size(), (size_t)2); KC_CHECK_EQ(s0.entries()[0].first, std::string("state")); KC_CHECK_EQ(s0.entries()[1].first, std::string("printing_time"));
  KC_CHECK_EQ(s0.find("state")->as_str(), std::string("Idle")); CHECK(s0.find("printing_time")->kind() == StatusVal::Kind::Float); KC_CHECK_BITS_EQ(s0.find("printing_time")->as_real(), 0.0);
  f.printer->send_event("toolhead:sync_print_time", a); StatusVal s1 = idle->get_status(7.5); KC_CHECK_EQ(s1.find("state")->as_str(), std::string("Printing")); KC_CHECK_BITS_EQ(s1.find("printing_time")->as_real(), 2.5);
}
```
- [ ] **Step 2: See it fail.** `UT 4 p4mod_idle_` fails to compile (no member `state`, `last_print_start_systime`, `idle_timeout`, `timeout_timer`, `handle_sync_print_time`, no `get_status` override: contract 3.1 leaves `idle_timeout_impl.h` unchanged at HO-0, Changes 41 puts these additions here); declare them in `idle_timeout_impl.h` with the old shell behaviour (the accessors return the members, `handle_sync_print_time` throws `NotPortedError(lbl::IdleTimeoutHandleSyncPrintTime, 3)`, the `get_status` override throws `NotPortedError("IdleTimeout.get_status", 3)`, the text of the `Module` default), then it fails with `IdleTimeout.handle_sync_print_time: plan 3` (the first three tests) and the `get_status` shell text (the fourth).
- [ ] **Step 3: Implement.** `handle_ready` registers a lambda `[this](const EventArgs& a) { handle_sync_print_time(get<double>(values[0]), get<double>(values[1]), get<double>(values[2])); }` with the unchanged owner label; the body is `idle_timeout.py:96-105` line by line (`check_time = kReadyTimeout + print_time - est_print_time` left to right, `printer_.update_timer(timeout_timer_, curtime + check_time)`, `send_event("idle_timeout:printing", {est_print_time + kPinMinTime})`); `get_status` returns the dict.
- [ ] **Step 4: See it pass.** `UT 4 p4mod_idle_` ends `4 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MD.4 idle_timeout sync handler and status".

### Task MD.5: `IdleTimeout::timeout_handler` and `check_idle_timeout` up to the mutex test (A-SET COMPLETE)
**Files:**
- Modify: `host/src/kc/motion/idle_timeout_impl.h`, `host/src/kc/motion/idle_timeout.cpp`, `host/test/kc/p4/test_mod_idle.cpp`
**Interfaces:**
- Consumes: MD.4; contract 4.11 (`ToolHead::check_busy` returns `BusyInfo{print_time, est_print_time, lookahead_empty}`), 4.4 (`get_mutex`: a stub until HO-A, so no test of this task reaches a mutex test); `K/extras/idle_timeout.py:57-95`; F2 9.
- Produces (public): `double timeout_handler(double eventtime)` (:73-95; the timer registered by `handle_ready` calls it, owner label unchanged) and `double check_idle_timeout(double eventtime)` (:57-72); the mutex test, the `Ready` transition and `transition_idle_state` are written in MD.9 (it needs HO-A); here the two functions end at the `get_mutex().test()` call with `throw NotPortedError("IdleTimeout.timeout_handler: mutex", 3)` placeholders that MD.9 replaces; 4 tests (fixture of MD.4, `th->busy` set per case; the state is the initial `Idle`, which takes the same branch as `Printing`, :76).
- [ ] **Step 1: Write the failing tests** (`eventtime` 7.0; sums in Python's order `eventtime + READY_TIMEOUT + x`):
```cpp
KC_TEST(p4mod_idle_timeout_busy_lookahead) {   // :82-84: min(2., 10 - 4) = 2.0, lookahead not empty
  th->busy = {10.0, 4.0, false}; KC_CHECK_BITS_EQ(idle->timeout_handler(7.0), 7.0 + 0.5 + 2.0);
}
KC_TEST(p4mod_idle_timeout_busy_negative_buffer) {   // :84: max(0., -1.0) = 0.0
  th->busy = {3.0, 4.0, false}; KC_CHECK_BITS_EQ(idle->timeout_handler(7.0), 7.0 + 0.5 + 0.0);
}
KC_TEST(p4mod_idle_timeout_wait_ready) {   // :85-87: lookahead empty and buffer_time 0.25 > -READY_TIMEOUT
  th->busy = {4.25, 4.0, true}; KC_CHECK_BITS_EQ(idle->timeout_handler(7.0), 7.0 + 0.5 + 0.25);
}
KC_TEST(p4mod_idle_timeout_shutdown_never) {   // :74-75
  f.printer->invoke_shutdown("test"); KC_CHECK_BITS_EQ(idle->timeout_handler(7.0), kNever);
}
```
- [ ] **Step 2: See it fail.** `UT 5 p4mod_idle_timeout` fails to compile (no public member `timeout_handler`); declare `timeout_handler` and `check_idle_timeout` public in `idle_timeout_impl.h` with bodies that throw `NotPortedError(lbl::IdleTimeoutTimeoutHandler, 3)` (the old timer shell), then the four tests fail with `IdleTimeout.timeout_handler: plan 3`.
- [ ] **Step 3: Implement** the two functions as the Python lines say (`printer_.is_shutdown()` first; `toolhead_->check_busy(eventtime)`; `pynum::py_min(2., print_time - est_print_time)`, `py_max(0., buffer_time)`); the registered timer lambda is `[this](double t) { return timeout_handler(t); }`.
- [ ] **Step 4: See it pass.** `UT 5 p4mod_` ends `18 passed, 0 failed, 0 skipped`; `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (`.
- [ ] **Step 5: Commit**, subject "kc: MD.5 idle_timeout timer body (A-set complete)". **After this task is reviewed and committed the controller can merge the A-set of `mod`.**

### Task MD.6: `calc_move_time` and `SET_KINEMATIC_POSITION`
**Files:**
- Modify: `host/src/kc/motion/force_move_impl.h`, `host/src/kc/motion/force_move.cpp`
- Create: `host/test/kc/p4/test_mod_force.cpp`
**Interfaces:**
- Consumes: MD.1; contract 4.11 (`ToolHead::get_position`, `set_position(newpos, homing_axes)`), 3.8 (`test_motion_force.cpp` pins no shell text: `command grep -n ": plan [345]" host/test/kc/p3/test_motion_force.cpp` prints nothing; edit it only if it prints); `K/extras/force_move.py:16-29, 127-135`; F2 7; REF/m01 (`SET_KINEMATIC_POSITION X=0 Y=0 Z=0`).
- Produces (public): `struct MoveTime { double axis_r, accel_t, cruise_t, cruise_v; }` and free `MoveTime calc_move_time(double dist, double speed, double accel)` (:16-29, `py_pow2`, `py_sqrt`); the `SET_KINEMATIC_POSITION` body (owner unchanged): `get_last_move_time()` (result discarded), `get_position()`, `get_float_or` of `X`, `Y`, `Z` with the current coordinate as default, `set_position({x, y, z, curpos[3]}, {0, 1, 2})`; 5 tests (command tests: `MdFixture f(kMdMcu + "[force_move]\nenable_force_move: True\n")`, `th = md_toolhead(f)` with `pos = {1., 2., 3., 4.5}`, `md_load<ForceMoveImpl>(f, "force_move")`).
- [ ] **Step 1: Write the failing tests** (values hand-computed from :16-29, exact in binary):
```cpp
KC_TEST(p4mod_force_calc_move_time_cruise) {   // :21-22 (accel 0): dist 10, speed 50 -> (1, 0, 10/50, 50)
  MoveTime m = calc_move_time(10., 50., 0.); KC_CHECK_BITS_EQ(m.axis_r, 1.0); KC_CHECK_BITS_EQ(m.accel_t, 0.0); KC_CHECK_BITS_EQ(m.cruise_t, 0.2); KC_CHECK_BITS_EQ(m.cruise_v, 50.0);
}
KC_TEST(p4mod_force_calc_move_time_accel) {   // :23-29: 10 * 500 is not below 50**2: accel_t 0.1, accel_decel_d 5.0, cruise_t 0.1; and 1 * 100 < 2500 limits the speed to sqrt(100) = 10
  MoveTime a = calc_move_time(10., 50., 500.); KC_CHECK_BITS_EQ(a.accel_t, 0.1); KC_CHECK_BITS_EQ(a.cruise_t, 0.1); KC_CHECK_BITS_EQ(a.cruise_v, 50.0);
  MoveTime b = calc_move_time(1., 50., 100.); KC_CHECK_BITS_EQ(b.cruise_v, 10.0); KC_CHECK_BITS_EQ(b.accel_t, 0.1); KC_CHECK_BITS_EQ(b.cruise_t, 0.0);
}
KC_TEST(p4mod_force_calc_move_time_negative_and_zero) {   // :18-21: a negative distance flips axis_r; a zero distance takes the cruise branch (0 / speed) even with accel
  MoveTime n = calc_move_time(-10., 50., 0.); KC_CHECK_BITS_EQ(n.axis_r, -1.0); KC_CHECK_BITS_EQ(n.cruise_t, 0.2);
  MoveTime z = calc_move_time(0., 50., 500.); KC_CHECK_BITS_EQ(z.axis_r, 1.0); KC_CHECK_BITS_EQ(z.accel_t, 0.0); KC_CHECK_BITS_EQ(z.cruise_t, 0.0); KC_CHECK_BITS_EQ(z.cruise_v, 50.0);
}
KC_TEST(p4mod_force_set_kinematic_position) {   // :127-135: missing axes keep the current value, the extruder coordinate is kept (get_position writes no log row)
  KC_CHECK_EQ(md_run(f, "SET_KINEMATIC_POSITION X=10 Z=0").error, std::string());
  KC_CHECK_EQ(th->log, (std::vector<std::string>{"get_last_move_time", "set_position 10,2,0,4.5 0,1,2"}));
}
KC_TEST(p4mod_force_set_kinematic_position_defaults) {   // m01-m20 pass X=0 Y=0 Z=0; no parameter keeps all three
  md_run(f, "SET_KINEMATIC_POSITION"); KC_CHECK_EQ(th->log.back(), std::string("set_position 1,2,3,4.5 0,1,2")); md_run(f, "SET_KINEMATIC_POSITION X=0 Y=0 Z=0"); KC_CHECK_EQ(th->log.back(), std::string("set_position 0,0,0,4.5 0,1,2"));
}
```
- [ ] **Step 2: See it fail.** `UT 6 p4mod_force_` fails to compile (no `calc_move_time`).
- [ ] **Step 3: Implement** as above.
- [ ] **Step 4: See it pass.** `UT 6 p4mod_` ends `23 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MD.6 calc_move_time and SET_KINEMATIC_POSITION".

### Task MD.7: `motion_report` status and the plan 4 renumbering (needs HO-A)
**Files:**
- Modify: `host/src/kc/motion/motion_report_impl.h`, `host/src/kc/motion/motion_report.cpp`
- Create: `host/test/kc/p4/test_mod_report.cpp`
**Interfaces:**
- Consumes: MD.1; HO-A (mva's A-set: the real `[printer]` `ToolHeadImpl` of the `kMdChain` tests and its `get_extruder_name` of MA.2); contract 4.11 (`ToolHead::get_extruder_name`, a throwing default until HO-A), 4.2, 7.1 (`motion_report.cpp:18` stays, renumbered plan 4), 3.8 (`command grep -n ": plan [345]" host/test/kc/p3/test_motion_report.cpp` prints nothing; edit only if it prints); `K/extras/motion_report.py:105-117, 130-145, 203-230`; F2 0.13, 12, 16.
- Produces: `get_status` (:203-230 line by line: `if (eventtime < next_status_time_ || trapqs_.empty()) return last_status_`; `next_status_time_ = eventtime + 0.250`; `print_time = mcu.estimated_print_time(eventtime)` (0.0 in file mode); the toolhead position through `chelper::Trapq::extract_old(&p, 1, 0., print_time)` and Python's `max`/`min`/`dist`/`pos` formula, the active extruder's name from `toolhead->get_extruder_name()`; the stored status is a `StatusVal` dict, `live_position` replaced by `StatusVal::coord(...)`; its initial value is the constructor's :141-145); the shutdown handler is `motion_shell_event(lbl::PrinterMotionReportShutdown, 4)` (no unit test can see it: the `klippy:shutdown` wrapper swallows its exception; MD.13 Step 1's grep pins the plan 4 site); 4 tests (tests 1, 3, 4 start with `MdFixture f(kMdChain, true); f.identify(); f.connect(); auto mr = f.printer->lookup_as<PrinterMotionReport>("motion_report");`).
- [ ] **Step 1: Write the failing tests:**
```cpp
KC_TEST(p4mod_report_status_keys_and_lists) {   // F2 12, 16: five keys in this order, constant zeros, sorted lists
  StatusVal s = mr->get_status(1.0); const char* keys[] = {"live_position", "live_velocity", "live_extruder_velocity", "steppers", "trapq"}; KC_CHECK_EQ(s.entries().size(), (size_t)5);
  for (size_t i = 0; i < 5; i++) KC_CHECK_EQ(s.entries()[i].first, std::string(keys[i]));
  CHECK(s.find("live_position")->is_coord()); KC_CHECK_BITS_EQ(s.find("live_position")->items()[3].as_real(), 0.0); KC_CHECK_BITS_EQ(s.find("live_velocity")->as_real(), 0.0); KC_CHECK_BITS_EQ(s.find("live_extruder_velocity")->as_real(), 0.0);
  const auto& st = s.find("steppers")->items(); KC_CHECK_EQ(st.size(), (size_t)4); KC_CHECK_EQ(st[0].as_str(), std::string("extruder")); KC_CHECK_EQ(st[3].as_str(), std::string("stepper_z"));
  const auto& tq = s.find("trapq")->items(); KC_CHECK_EQ(tq.size(), (size_t)2); KC_CHECK_EQ(tq[0].as_str(), std::string("extruder")); KC_CHECK_EQ(tq[1].as_str(), std::string("toolhead"));
}
KC_TEST(p4mod_report_status_before_connect) {   // :141-145: empty lists and Coord(0., 0., 0., 0.) from the constructor (builds its own fixture)
  MdFixture g(kMdMcu); auto m = md_load<PrinterMotionReport>(g, "motion_report"); StatusVal s = m->get_status(1.0);
  KC_CHECK_EQ(s.find("steppers")->items().size(), (size_t)0); KC_CHECK_EQ(s.find("trapq")->items().size(), (size_t)0); CHECK(s.find("live_position")->is_coord());
}
KC_TEST(p4mod_report_live_position_from_history) {   // :105-117, 213-216: a history move covering print_time 0.0 (start x 5 at -1.0 s, 10 mm/s, 2 s long): move_time min(2, 0 - (-1)) = 1, dist 10, pos 15, velocity 10
  auto* tq = f.printer->lookup_as<ToolHeadImpl>("toolhead")->get_trapq(); tq->append(-1.0, 0., 2.0, 0., 5., 0., 0., 1., 0., 0., 10., 10., 0.); tq->finalize_moves(1.5, -100.0);
  StatusVal s = mr->get_status(1.0); KC_CHECK_BITS_EQ(s.find("live_position")->items()[0].as_real(), 15.0); KC_CHECK_BITS_EQ(s.find("live_position")->items()[1].as_real(), 0.0); KC_CHECK_BITS_EQ(s.find("live_velocity")->as_real(), 10.0);
}
KC_TEST(p4mod_report_status_refresh_gate) {   // :204-206: STATUS_REFRESH_TIME 0.250: before next_status_time the stored dict, at it a recomputation (print_time is 0.0 at every eventtime in file mode)
  auto* tq = f.printer->lookup_as<ToolHeadImpl>("toolhead")->get_trapq(); tq->append(-1.0, 0., 2.0, 0., 5., 0., 0., 1., 0., 0., 10., 10., 0.); tq->finalize_moves(1.5, -100.0); mr->get_status(1.0);   // stores 15.0, next_status_time 1.25
  tq->append(-0.5, 0., 1.0, 0., 100., 0., 0., 1., 0., 0., 10., 10., 0.); tq->finalize_moves(1.5, -100.0);   // a newer history entry covering print_time 0.0: move_time min(1, 0 - (-0.5)) = 0.5, pos 100 + 10 * 0.5 = 105; trapq_extract_old walks from the newest entry, so the recomputation finds it (nothing is cleared: trapq_finalize_moves keeps the newest history entry)
  KC_CHECK_BITS_EQ(mr->get_status(1.1).find("live_position")->items()[0].as_real(), 15.0); KC_CHECK_BITS_EQ(mr->get_status(1.25).find("live_position")->items()[0].as_real(), 105.0);
}
```
- [ ] **Step 2: See it fail.** `UT 7 p4mod_report_` fails with the default `get_status` shell text (the shell throws before `get_extruder_name` is reached).
- [ ] **Step 3: Implement** as above.
- [ ] **Step 4: See it pass.** `UT 7 p4mod_` ends `27 passed, 0 failed, 0 skipped` (a run whose failures carry `ToolHead.get_extruder_name: plan 3` means HO-A is not merged: stop and report); `UP 7 motion_report_` ends `<n> passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MD.7 motion_report status".

### Task MD.8: `M18`, `M84`, `SET_STEPPER_ENABLE`, `motor_debug_enable`, the real enable pin (needs HO-A)
**Files:**
- Modify: `host/src/kc/motion/stepper_enable_impl.h`, `host/src/kc/motion/stepper_enable.cpp`, `host/test/kc/p4/test_mod_enable.cpp`
**Interfaces:**
- Consumes: MD.3; HO-A (`McuDigitalOut::set_digital` of the mcu A-set, contract 4.12, for the last two tests); contract 4.11 (`motor_debug_enable(const std::string&, bool)` non-pure virtual); `K/extras/stepper_enable.py:99-110, 117-128`; F2 0.7, 8 (REF/m05: enable at 0.27 s of the inverted pin `!PE4` is `queue_digital_out ... clock=45360000 on_ticks=0`, min 0, req 45360000).
- Produces: `motor_debug_enable` override, the three command bodies (owners `lbl::PrinterStepperEnableCmdM18` twice and `...CmdSETSTEPPERENABLE`, help unchanged); 6 tests (the first four: the fixture of MD.3 without the probe handler, no line enabled, tests use `stepper_x`; the fifth: `MdFixture f(kMdMcu + kMdStepperX)` with its enable pin, `en`, `x` and `Config xc = f.root.getsection("stepper_x"); en->register_stepper(xc, *x);` as plan 2's `motion_enable_register_stepper_dedicated`, then `f.identify(); f.connect();`: the stepper takes oid 0 and the pin oid 1; the sixth builds its own fixture `g`).
- [ ] **Step 1: Write the failing tests:**
```cpp
KC_TEST(p4mod_enable_cmd_m18_m84) {   // :117-119: both names run motor_off; an enabled line is disabled
  en->lookup_enable("stepper_x").motor_enable(1.0); th->log.clear(); KC_CHECK_EQ(md_run(f, "M18").error, std::string());
  KC_CHECK_EQ(th->log, (std::vector<std::string>{"dwell 0.1", "get_last_move_time", "cb stepper_x off", "dwell 0.1"})); md_run(f, "M84"); KC_CHECK_EQ(th->dwells.size(), (size_t)4);
}
KC_TEST(p4mod_enable_cmd_set_stepper_enable) {   // :99-110, 121-128: ENABLE defaults to 1, any non-zero enables
  md_run(f, "SET_STEPPER_ENABLE STEPPER=stepper_x"); KC_CHECK_EQ(th->log, (std::vector<std::string>{"dwell 0.1", "get_last_move_time", "cb stepper_x on", "dwell 0.1"}));
  th->log.clear(); md_run(f, "SET_STEPPER_ENABLE STEPPER=stepper_x ENABLE=0"); KC_CHECK_EQ(th->log[2], std::string("cb stepper_x off")); CHECK(!en->lookup_enable("stepper_x").is_motor_enabled());
  md_run(f, "SET_STEPPER_ENABLE STEPPER=stepper_x ENABLE=2"); CHECK(en->lookup_enable("stepper_x").is_motor_enabled());
}
KC_TEST(p4mod_enable_cmd_invalid_stepper_text) {   // :123-126: an info text and a return, not an error; a missing STEPPER prints Python's None
  MdReply r = md_run(f, "SET_STEPPER_ENABLE STEPPER=nope"); KC_CHECK_EQ(r.error, std::string()); KC_CHECK_EQ(r.out, (std::vector<std::string>{"// SET_STEPPER_ENABLE: Invalid stepper \"nope\""}));
  KC_CHECK_EQ(md_run(f, "SET_STEPPER_ENABLE").out, (std::vector<std::string>{"// SET_STEPPER_ENABLE: Invalid stepper \"None\""})); KC_CHECK_EQ(th->log.size(), (size_t)0);
}
KC_TEST(p4mod_enable_cmd_bad_enable_value) {   // gcode.py:67-69
  KC_CHECK_EQ(md_run(f, "SET_STEPPER_ENABLE STEPPER=stepper_x ENABLE=x").error, std::string("Error on 'SET_STEPPER_ENABLE STEPPER=stepper_x ENABLE=x': unable to parse x"));
}
KC_TEST(p4mod_enable_real_pin_messages) {   // F2 8: min_clock is the pin's previous clock (0 first), req_clock this clock; on_ticks = (value != 0) ^ invert; the disable at 0.8338802621666247 s is clock 140091884 (REF/m05)
  auto& line = en->lookup_enable("stepper_x"); line.motor_enable(0.27);
  int a = md_sent_index(f.mcu(), "queue_digital_out oid=1 clock=45360000 on_ticks=0"); CHECK(a >= 0); const auto& r0 = f.mcu().sink().records()[a].msg; KC_CHECK_EQ(r0.min_clock, (uint64_t)0); KC_CHECK_EQ(r0.req_clock, (uint64_t)45360000);
  line.motor_disable(0.8338802621666247);
  int b = md_sent_index(f.mcu(), "queue_digital_out oid=1 clock=140091884 on_ticks=1"); CHECK(b >= 0); const auto& r1 = f.mcu().sink().records()[b].msg; KC_CHECK_EQ(r1.min_clock, (uint64_t)45360000); KC_CHECK_EQ(r1.req_clock, (uint64_t)140091884);
}
KC_TEST(p4mod_enable_real_pin_shared_count) {   // :16-23 with a shared pin (oids: x 0, y 1, the pin 2, as plan 2's motion_enable_shared_pin): one message per first enable and per last disable (168 MHz: 1.0 s = 168000000)
  MdFixture g(kMdMcu + kMdStepperX + md_replace_first(kMdStepperY, "enable_pin: !PE7", "enable_pin: !PE4")); auto e2 = md_load<StepperEnableImpl>(g, "stepper_enable");
  auto x2 = md_stepper(g, "stepper_x", "PE2", "!PE3", 40.0); auto y2 = md_stepper(g, "stepper_y", "PE5", "!PE6", 40.0);
  Config xc = g.root.getsection("stepper_x"); Config yc = g.root.getsection("stepper_y"); e2->register_stepper(xc, *x2); e2->register_stepper(yc, *y2); g.identify(); g.connect();   // register_stepper takes Config&: a named object, never the temporary of getsection
  auto& lx = e2->lookup_enable("stepper_x"); auto& ly = e2->lookup_enable("stepper_y"); lx.motor_enable(1.0); ly.motor_enable(2.0); lx.motor_disable(3.0);
  CHECK(md_sent_index(g.mcu(), "queue_digital_out oid=2 clock=168000000 on_ticks=0") >= 0); CHECK(md_sent_index(g.mcu(), "queue_digital_out oid=2 clock=336000000 on_ticks=0") < 0); CHECK(md_sent_index(g.mcu(), "queue_digital_out oid=2 clock=504000000 on_ticks=1") < 0);
  ly.motor_disable(4.0); CHECK(md_sent_index(g.mcu(), "queue_digital_out oid=2 clock=672000000 on_ticks=1") >= 0);
}
```
- [ ] **Step 2: See it fail.** `UT 8 p4mod_enable_cmd` fails with `PrinterStepperEnable.cmd_M18: plan 3`; `UT 8 p4mod_enable_real` fails with `MCU_digital_out.set_digital: plan 3` or `: plan 4` (HO-A not merged: stop and report).
- [ ] **Step 3: Implement.** The handlers are lambdas over `this` returning `Step::done()` (D21); `SET_STEPPER_ENABLE` reads `gcmd.get_opt("STEPPER")` (an absent name prints `None`), then `get_int_or("ENABLE", 1)`, then `motor_debug_enable` (:99-110); a message of `set_digital` that differs from the reference values is a defect of `set_digital` (mcu) or of `StepperEnablePin`: report it, never adjust the test.
- [ ] **Step 4: See it pass.** `UT 8 p4mod_` ends `33 passed, 0 failed, 0 skipped`; `UP 8 motion_enable_` ends `<n> passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MD.8 M18, M84, SET_STEPPER_ENABLE and the real enable pin".

### Task MD.9: `SET_IDLE_TIMEOUT`, the mutex-gated branches and the `Ready` state (needs HO-A)
**Files:**
- Modify: `host/src/kc/motion/idle_timeout_impl.h`, `host/src/kc/motion/idle_timeout.cpp`, `host/test/kc/p4/test_mod_idle.cpp`
**Interfaces:**
- Consumes: MD.5; HO-A (`GCodeDispatch::get_mutex()`, `Mutex::test()`, `Mutex::Guard`); `K/extras/idle_timeout.py:44-72, 88-95, 106-113`; F2 9 (no reference reaches these branches, 0.13); F6 10 (the idle script path: nothing to compare).
- Produces: the mutex tests of `timeout_handler` and `check_idle_timeout` (replacing the MD.5 placeholders), the `Ready` transition (`send_event("idle_timeout:ready", {est_print_time + kPinMinTime})`, return `eventtime + idle_timeout_`), `transition_idle_state(double eventtime)` public: `state_ = "Printing"` then `throw NotPortedError("IdleTimeout.transition_idle_state", 4)` (rendering and running the idle template is plan 4's template engine; a new plan 4 shell site, reported in the as-built note), the `SET_IDLE_TIMEOUT` body (owner `lbl::IdleTimeoutCmdSETIDLETIMEOUT`, help unchanged): `get_float_or("TIMEOUT", idle_timeout_, {}, {}, 0.)` (above 0.), the field update, `respond_info("idle_timeout: Timeout set to %.2f s")`, and in the `Ready` state `update_timer(timeout_timer_, reactor.monotonic() + timeout)`; 6 tests (fixture of MD.4, initial state `Idle`).
- [ ] **Step 1: Write the failing tests:**
```cpp
KC_TEST(p4mod_idle_cmd_set_timeout_text) {   // :107-110: the %.2f text, the field, the current value when TIMEOUT is absent
  MdReply r = md_run(f, "SET_IDLE_TIMEOUT TIMEOUT=30"); KC_CHECK_EQ(r.out, (std::vector<std::string>{"// idle_timeout: Timeout set to 30.00 s"})); KC_CHECK_BITS_EQ(idle->idle_timeout(), 30.0);
  KC_CHECK_EQ(md_run(f, "SET_IDLE_TIMEOUT").out, (std::vector<std::string>{"// idle_timeout: Timeout set to 30.00 s"}));
  KC_CHECK_EQ(md_run(f, "SET_IDLE_TIMEOUT TIMEOUT=0.005").out, (std::vector<std::string>{"// idle_timeout: Timeout set to 0.01 s"}));   // %.2f of the exact binary value
}
KC_TEST(p4mod_idle_cmd_set_timeout_bound) {   // above=0.; the default 600 is the config default (:25)
  MdReply r = md_run(f, "SET_IDLE_TIMEOUT TIMEOUT=0"); KC_CHECK_EQ(r.error, std::string("Error on 'SET_IDLE_TIMEOUT TIMEOUT=0': TIMEOUT must be above 0.0")); KC_CHECK_BITS_EQ(idle->idle_timeout(), 600.0);
}
KC_TEST(p4mod_idle_ready_transition) {   // :88-95: buffer_time -1.0 <= -READY_TIMEOUT, mutex free: Ready, event value est_print_time + PIN_MIN_TIME, wake eventtime + idle_timeout
  th->busy = {3.0, 4.0, true}; double seen = -1.; f.printer->register_event_handler("idle_timeout:ready", "test", [&](const EventArgs& a) { seen = std::get<double>(a.values.at(0)); });
  KC_CHECK_BITS_EQ(idle->timeout_handler(7.0), 7.0 + 600.0); KC_CHECK_EQ(idle->state(), std::string("Ready")); KC_CHECK_BITS_EQ(seen, 4.0 + 0.100);
}
KC_TEST(p4mod_idle_timeout_mutex_busy) {   // :88-90
  th->busy = {3.0, 4.0, true}; ph::kc::Mutex::Guard g(f.printer->gcode().get_mutex()); KC_CHECK_BITS_EQ(idle->timeout_handler(7.0), 7.0 + 0.5); KC_CHECK_EQ(idle->state(), std::string("Idle"));
}
KC_TEST(p4mod_idle_check_idle_timeout_ladder) {   // :57-72 in the Ready state: idle_time = est_print_time - print_time
  th->busy = {3.0, 4.0, true}; idle->timeout_handler(7.0);   // Ready
  th->busy = {3.0, 3.5, true}; KC_CHECK_BITS_EQ(idle->timeout_handler(20.0), 20.0 + 600.0);           // idle_time 0.5 < 1: busy
  th->busy = {3.0, 100.0, false}; KC_CHECK_BITS_EQ(idle->timeout_handler(20.0), 20.0 + 600.0);        // lookahead not empty: busy
  th->busy = {3.0, 100.0, true}; KC_CHECK_BITS_EQ(idle->timeout_handler(20.0), 20.0 + 600.0 - 97.0);  // wait for the timeout
  th->busy = {3.0, 700.0, true}; { ph::kc::Mutex::Guard g(f.printer->gcode().get_mutex()); KC_CHECK_BITS_EQ(idle->timeout_handler(20.0), 20.0 + 1.); }
  KC_CHECK_EQ(md_what_of([&] { idle->timeout_handler(20.0); }), std::string("IdleTimeout.transition_idle_state: plan 4")); KC_CHECK_EQ(idle->state(), std::string("Printing"));
}
KC_TEST(p4mod_idle_cmd_set_timeout_ready_updates_timer) {   // :111-113: only in the Ready state, wake = monotonic + timeout
  th->busy = {3.0, 4.0, true}; idle->timeout_handler(7.0); md_run(f, "SET_IDLE_TIMEOUT TIMEOUT=30"); KC_CHECK_BITS_EQ(idle->timeout_timer()->waketime, f.reactor.monotonic() + 30.0);
}
```
- [ ] **Step 2: See it fail.** `UT 9 p4mod_idle_` fails with `IdleTimeout.cmd_SET_IDLE_TIMEOUT: plan 3` and the placeholder `IdleTimeout.timeout_handler: mutex: plan 3` (a first run that stops on `GCodeDispatch.get_mutex: plan 3` means HO-A is not merged: stop and report).
- [ ] **Step 3: Implement** as above; remove the MD.5 placeholders.
- [ ] **Step 4: See it pass.** `UT 9 p4mod_` ends `39 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MD.9 SET_IDLE_TIMEOUT, ready state and mutex branches".

### Task MD.10: `firmware_retraction`: status, `SET_RETRACTION`, `GET_RETRACTION`, `G10`, `G11` (the last four tests need HO-A)
**Files:**
- Modify: `host/src/kc/motion/firmware_retraction_impl.h`, `host/src/kc/motion/firmware_retraction.cpp`, `host/test/kc/p3/test_motion_shaper.cpp` (in `motion_retract_reads_rows` delete the loop `for (const char* name : {"SET_RETRACTION", "GET_RETRACTION", "G10", "G11"})` that asserts the plan 4 shell text and the words "and the shells (plan 4)" of the comment above it)
- Create: `host/test/kc/p4/test_mod_retract.cpp`
**Interfaces:**
- Consumes: MD.1; contract 4.7 (`get_float_int_minval`, frozen by T0.7), 4.2, 3.8; HO-A (`GCodeDispatch::run_script_from_command`, 4.4: blocking, `process_commands(lines, false)`; a nested error is echoed, sends `gcode:command_error` and is rethrown as `ph::kc::CommandError`); `K/extras/firmware_retraction.py:26-71`; F2 0.8, 0.9, 11, 16; F6 3.
- Produces: `get_status` (four Floats `retract_length`, `retract_speed`, `unretract_extra_length`, `unretract_speed`); `SET_RETRACTION` (reads in the Python order, each field assigned as soon as it is read, so a later failing read keeps the earlier assignments; then `unretract_length_ = retract_length_ + unretract_extra_length_`, `is_retracted_ = false`; the speeds through `get_float_int_minval(gcmd, name, current, 1)`, the lengths through `get_float_or(name, current, 0.)`); `GET_RETRACTION` (one `respond_info`, `%.5f` four times); `G10` and `G11` (owners unchanged, no help): the script `"SAVE_GCODE_STATE NAME=_retract_state\nG91\nG1 E-%.5f F%d\nRESTORE_GCODE_STATE NAME=_retract_state"` (`G11`: `G1 E%.5f F%d`) built with `std::snprintf`, the `%d` argument `static_cast<int>(speed * 60)`, run through `printer.gcode().run_script_from_command`, `is_retracted_` set AFTER it returned (an exception leaves it unchanged); 8 tests (config `kMdMcu + kMdRetraction`, `fr = md_load<FirmwareRetraction>(f, "firmware_retraction")`; the G10 tests call `f.printer->gcode().registry().set_ready(true)` and register a recorder for each of `SAVE_GCODE_STATE`, `G91`, `G1`, `RESTORE_GCODE_STATE` that appends `gcmd.commandline()` to a vector `ran` and returns `ph::gc::Step::done()`, except that the `G1` recorder throws `ph::kc::CommandError("Move out of range: 500.000 0.000 0.000 [0.000]")` while the test variable `fail_g1` is true (a command cannot be registered twice)).
- [ ] **Step 1: Write the failing tests:**
```cpp
KC_TEST(p4mod_retract_get_status) {   // :26-32, REF/m05 S#0: 0.8, 35.0, 0.1, 25.0 in this order, all Float
  StatusVal s = fr->get_status(0.); KC_CHECK_EQ(s.entries().size(), (size_t)4);
  const char* keys[] = {"retract_length", "retract_speed", "unretract_extra_length", "unretract_speed"}; const double vals[] = {0.8, 35.0, 0.1, 25.0};
  for (size_t i = 0; i < 4; i++) { KC_CHECK_EQ(s.entries()[i].first, std::string(keys[i])); CHECK(s.entries()[i].second.kind() == StatusVal::Kind::Float); KC_CHECK_BITS_EQ(s.entries()[i].second.as_real(), vals[i]); }
}
KC_TEST(p4mod_retract_set_retraction_values) {   // REF/m17 S#3: 1.0, 40.0, 0.0, 30.0 after the m17 line; unretract_length recomputed
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_LENGTH=1.0 RETRACT_SPEED=40 UNRETRACT_EXTRA_LENGTH=0.0 UNRETRACT_SPEED=30").error, std::string());
  KC_CHECK_BITS_EQ(fr->retract_length(), 1.0); KC_CHECK_BITS_EQ(fr->retract_speed(), 40.0); KC_CHECK_BITS_EQ(fr->unretract_extra_length(), 0.0); KC_CHECK_BITS_EQ(fr->unretract_speed(), 30.0); KC_CHECK_BITS_EQ(fr->unretract_length(), 1.0 + 0.0);
}
KC_TEST(p4mod_retract_set_retraction_bounds) {   // F2 0.9: the INT bound prints as 1, the real bound as 0.0; earlier reads stay assigned (:35-42)
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_SPEED=0").error, std::string("Error on 'SET_RETRACTION RETRACT_SPEED=0': RETRACT_SPEED must have minimum of 1"));
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION UNRETRACT_SPEED=0.5").error, std::string("Error on 'SET_RETRACTION UNRETRACT_SPEED=0.5': UNRETRACT_SPEED must have minimum of 1"));
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_LENGTH=-1").error, std::string("Error on 'SET_RETRACTION RETRACT_LENGTH=-1': RETRACT_LENGTH must have minimum of 0.0"));
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_LENGTH=2.0 RETRACT_SPEED=0").error, std::string("Error on 'SET_RETRACTION RETRACT_LENGTH=2.0 RETRACT_SPEED=0': RETRACT_SPEED must have minimum of 1"));
  KC_CHECK_BITS_EQ(fr->retract_length(), 2.0); KC_CHECK_BITS_EQ(fr->retract_speed(), 35.0); KC_CHECK_BITS_EQ(fr->unretract_length(), 0.8 + 0.1);
}
KC_TEST(p4mod_retract_get_retraction_text) {   // :47-51
  KC_CHECK_EQ(md_run(f, "GET_RETRACTION").out, (std::vector<std::string>{"// RETRACT_LENGTH=0.80000 RETRACT_SPEED=35.00000 UNRETRACT_EXTRA_LENGTH=0.10000 UNRETRACT_SPEED=25.00000"}));
}
KC_TEST(p4mod_retract_g10_script_text) {   // F2 11: 35 * 60 = 2100.0 prints 2100; the E value is %.5f of retract_length
  md_run(f, "G10"); KC_CHECK_EQ(ran, (std::vector<std::string>{"SAVE_GCODE_STATE NAME=_retract_state", "G91", "G1 E-0.80000 F2100", "RESTORE_GCODE_STATE NAME=_retract_state"})); CHECK(fr->is_retracted());
}
KC_TEST(p4mod_retract_g10_g11_toggle) {   // :54, 64: G11 first and G10 twice do nothing; G11 uses unretract_length 0.8 + 0.1 and speed 25 * 60
  md_run(f, "G11"); KC_CHECK_EQ(ran.size(), (size_t)0); md_run(f, "G10"); md_run(f, "G10"); KC_CHECK_EQ(ran.size(), (size_t)4);
  ran.clear(); md_run(f, "G11"); KC_CHECK_EQ(ran[2], std::string("G1 E0.90000 F1500")); CHECK(!fr->is_retracted()); md_run(f, "G11"); KC_CHECK_EQ(ran.size(), (size_t)4);
}
KC_TEST(p4mod_retract_percent_d_truncates) {   // F2 11: 33.3 * 60 = 1998.0000000000002 prints 1998; %.5f of 0.123456789 is 0.12346
  md_run(f, "SET_RETRACTION RETRACT_LENGTH=0.123456789 RETRACT_SPEED=33.3"); md_run(f, "G10"); KC_CHECK_EQ(ran[2], std::string("G1 E-0.12346 F1998"));
}
KC_TEST(p4mod_retract_is_retracted_only_on_success) {   // :55-61: an inner error leaves the flag clear, is echoed once by the nested frame (one event) and reaches the caller
  fail_g1 = true; size_t n0 = f.rows().size(); MdReply r = md_run(f, "G10"); KC_CHECK_EQ(r.error, std::string("Move out of range: 500.000 0.000 0.000 [0.000]")); CHECK(!fr->is_retracted());
  int events = 0; for (const std::string& row : md_evs(f, n0)) if (row == "send_event|gcode:command_error|") events++; KC_CHECK_EQ(events, 1);
}
```
- [ ] **Step 2: See it fail.** `UT 10 p4mod_retract_` fails with `FirmwareRetraction.cmd_SET_RETRACTION: plan 4` (a first run of the last four that stops on `GCodeDispatch.run_script_from_command: plan 3` means HO-A is not merged: stop and report).
- [ ] **Step 3: Implement** as above; edit the plan 2 test as named under Files.
- [ ] **Step 4: See it pass.** `UT 10 p4mod_` ends `47 passed, 0 failed, 0 skipped`; `UP 10 motion_retract` ends `<n> passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MD.10 firmware_retraction status and commands".

### Task MD.11: `FORCE_MOVE` and `STEPPER_BUZZ` (needs HO-M; the last test needs `py_radians` by exchange X5)
**Files:**
- Modify: `host/src/kc/motion/force_move_impl.h`, `host/src/kc/motion/force_move.cpp`, `host/test/kc/p4/test_mod_force.cpp`
**Interfaces:**
- Consumes: MD.3, MD.6; HO-M (`McuStepperImpl::set_position`, `units_in_radians()`, `set_stepper_kinematics_borrowed` of contract 4.17); exchange X5 (`pynum::py_radians`: D7 makes `force_move.py:11` a ported site; the controller merges the reviewed `s4-num` after NU.2 into this branch before the last test; HO-N itself is not needed; the merge brings NU.1-NU.2's rewrite of `host/test/kc/vectors/num.sha256`, a key of `refs.sha256`, so right after it the controller re-keys that file on `s4-mod` and commits `refs.sha256` as "kc: manifest vectors/num.sha256 (X5)" (X-01); a G5 `inputs` stage of this branch is expected `[ok]` only after that commit); contract 4.11 (`ToolHead::note_mcu_movequeue_activity`, `dwell`, `flush_step_generation`); `K/extras/force_move.py:9-13, 58-125`; F2 0.10, 7.
- Produces (public): `bool force_enable(McuStepperImpl&)` (:58-67), `void restore_enable(McuStepperImpl&, bool was_enable)` (:68-76), `void manual_move(McuStepperImpl&, double dist, double speed, double accel = 0.)` (:77-95: `flush_step_generation`; the shared kinematics installed with `set_stepper_kinematics_borrowed` (the stepper never owns it) keeping `prev_sk`; `set_trapq(&trapq_)`; `set_position({0,0,0})`; `calc_move_time`; `get_last_move_time`; `trapq_.append(print_time, accel_t, cruise_t, accel_t, 0,0,0, axis_r, 0,0, 0., cruise_v, accel)`; `print_time = print_time + accel_t + cruise_t + accel_t`; `generate_steps(print_time)`; `trapq_.finalize_moves(print_time + 99999.9, print_time + 99999.9)`; the trapq and the kinematics put back; `note_mcu_movequeue_activity(print_time)`; `dwell(accel_t + cruise_t + accel_t)`; `flush_step_generation`), the `FORCE_MOVE` body (:117-125: `_lookup_stepper` first (an unknown name is `ph::kc::CommandError("Unknown stepper <name>")`, :96-100, not `lookup_stepper`'s `ConfigError`), then `DISTANCE`, `VELOCITY` above 0., `ACCEL` minval 0. default 0., `force_enable`, `manual_move`), the `STEPPER_BUZZ` body (:102-115: ten times `manual_move(+dist)`, `dwell(.050)`, `manual_move(-dist)`, `dwell(.450)`, then `restore_enable`; distance 1. and speed `1. / .250` = 4.0, for `units_in_radians()` the pair `py_radians(1.)` and `py_radians(1.) / .250` computed on first use); 9 tests (every test builds `MdFixture f(kMdMcu + md_pinless(kMdStepperX) + "[force_move]\nenable_force_move: True\n")`, `th = md_toolhead(f)` with `last_move_time = 2.0`, `en = md_load<StepperEnableImpl>(f, "stepper_enable")`, `fm = md_load<ForceMoveImpl>(f, "force_move")`, `x = md_stepper(f, "stepper_x", "PE2", "!PE3", 40.0)` with `x->setup_itersolve_cartesian('x')`, and registers `x` with both through one named `Config xc = f.root.getsection("stepper_x");` (`register_stepper` takes `Config&`, so never the temporary of `getsection`); `test_mod_force.cpp` adds `#include <ph/kc/pynum.h>` to its includes for the last test (`pynum::py_radians`: `using namespace ph::kc;` does not expose the nested `pynum` names); the trace of the steps and the `trapq_append` tape rows are compared by G5 on `m33`, not here).
- [ ] **Step 1: Write the failing tests:**
```cpp
KC_TEST(p4mod_force_force_move_log_no_accel) {   // F2 7: _force_enable (last move time, motor_enable, dwell .1), then manual_move: flush, last move time, note (2.0 + 0 + 0.2 + 0), dwell 0.2, flush
  KC_CHECK_EQ(md_run(f, "FORCE_MOVE STEPPER=stepper_x DISTANCE=10 VELOCITY=50").error, std::string());
  KC_CHECK_EQ(th->log, (std::vector<std::string>{"get_last_move_time", "dwell 0.1", "flush_step_generation", "get_last_move_time", "note_mcu_movequeue_activity 2.2", "dwell 0.2", "flush_step_generation"})); CHECK(en->lookup_enable("stepper_x").is_motor_enabled());
}
KC_TEST(p4mod_force_force_move_log_accel) {   // ACCEL=500: accel_t 0.1, cruise_t 0.1; Python's left-to-right sum
  md_run(f, "FORCE_MOVE STEPPER=stepper_x DISTANCE=10 VELOCITY=50 ACCEL=500"); KC_CHECK_EQ(th->dwells.size(), (size_t)2); KC_CHECK_BITS_EQ(th->dwells[1], 0.1 + 0.1 + 0.1);
}
KC_TEST(p4mod_force_force_move_restores_stepper) {   // :80-92: kinematics and trapq are put back
  auto* sk = x->get_stepper_kinematics(); auto* tq = x->get_trapq(); md_run(f, "FORCE_MOVE STEPPER=stepper_x DISTANCE=10 VELOCITY=50"); CHECK(x->get_stepper_kinematics() == sk); CHECK(x->get_trapq() == tq);
}
KC_TEST(p4mod_force_force_move_errors) {   // :96-100 and gcode.py:67-78; no toolhead call happens before the reads succeed
  KC_CHECK_EQ(md_run(f, "FORCE_MOVE STEPPER=nosuch DISTANCE=1 VELOCITY=5").error, std::string("Unknown stepper nosuch"));
  KC_CHECK_EQ(md_run(f, "FORCE_MOVE STEPPER=stepper_x DISTANCE=1 VELOCITY=0").error, std::string("Error on 'FORCE_MOVE STEPPER=stepper_x DISTANCE=1 VELOCITY=0': VELOCITY must be above 0.0"));
  KC_CHECK_EQ(md_run(f, "FORCE_MOVE STEPPER=stepper_x VELOCITY=5").error, std::string("Error on 'FORCE_MOVE STEPPER=stepper_x VELOCITY=5': missing DISTANCE"));
  KC_CHECK_EQ(md_run(f, "FORCE_MOVE STEPPER=stepper_x DISTANCE=1 VELOCITY=5 ACCEL=-1").error, std::string("Error on 'FORCE_MOVE STEPPER=stepper_x DISTANCE=1 VELOCITY=5 ACCEL=-1': ACCEL must have minimum of 0.0"));
  KC_CHECK_EQ(th->log.size(), (size_t)0);
}
KC_TEST(p4mod_force_enabled_stepper_keeps_enable) {   // :63-67: an enabled stepper gets no motor_enable and no 0.1 dwell
  en->lookup_enable("stepper_x").motor_enable(1.0); md_run(f, "FORCE_MOVE STEPPER=stepper_x DISTANCE=10 VELOCITY=50");
  KC_CHECK_EQ(th->log.front(), std::string("get_last_move_time")); KC_CHECK_EQ(th->log[1], std::string("flush_step_generation")); CHECK(en->lookup_enable("stepper_x").is_motor_enabled());
}
KC_TEST(p4mod_force_buzz_disabled_stepper) {   // F2 7, :58-76, 102-115: dwell 0.1 after the enable, ten (0.25, 0.05, 0.25, 0.45) groups (a buzz move is calc_move_time(1, 4, 0): cruise 0.25), then dwell 0.1, last move time, disable, dwell 0.1
  KC_CHECK_EQ(md_run(f, "STEPPER_BUZZ STEPPER=stepper_x").error, std::string()); const auto& d = th->dwells; KC_CHECK_EQ(d.size(), (size_t)43); KC_CHECK_BITS_EQ(d[0], 0.1);
  for (size_t i = 0; i < 10; i++) { KC_CHECK_BITS_EQ(d[1 + 4 * i], 0.25); KC_CHECK_BITS_EQ(d[2 + 4 * i], 0.05); KC_CHECK_BITS_EQ(d[3 + 4 * i], 0.25); KC_CHECK_BITS_EQ(d[4 + 4 * i], 0.45); }
  KC_CHECK_BITS_EQ(d[41], 0.1); KC_CHECK_BITS_EQ(d[42], 0.1); CHECK(!en->lookup_enable("stepper_x").is_motor_enabled());
}
KC_TEST(p4mod_force_buzz_enabled_stepper) {   // was_enable true: no extra dwells, the stepper stays enabled
  en->lookup_enable("stepper_x").motor_enable(1.0); md_run(f, "STEPPER_BUZZ STEPPER=stepper_x"); KC_CHECK_EQ(th->dwells.size(), (size_t)40); CHECK(en->lookup_enable("stepper_x").is_motor_enabled());
}
KC_TEST(p4mod_force_buzz_unknown_stepper) { KC_CHECK_EQ(md_run(f, "STEPPER_BUZZ STEPPER=nosuch").error, std::string("Unknown stepper nosuch")); KC_CHECK_EQ(th->log.size(), (size_t)0); }
KC_TEST(p4mod_force_buzz_radians_pair) {   // :11-12, 108-109 (needs `py_radians`, exchange X5): a rotary stepper moves math.radians(1.) at that over .250
  KC_CHECK_BITS_EQ(pynum::py_radians(1.0), 0.017453292519943295);
  auto r = md_stepper_radians(f, "stepper_r", "PE5", "!PE6", 40.0); r->setup_itersolve_cartesian('x');   // no enable pin: registered with stepper_x's pin-less section
  Config sc = f.root.getsection("stepper_x"); en->register_stepper(sc, *r); fm->register_stepper(sc, *r);
  MoveTime m = calc_move_time(0.017453292519943295, 0.017453292519943295 / 0.25, 0.);
  md_run(f, "STEPPER_BUZZ STEPPER=stepper_r"); KC_CHECK_BITS_EQ(th->dwells[1], 0. + m.cruise_t + 0.);   // dwells[0] is the 0.1 of _force_enable
}
```
- [ ] **Step 2: See it fail.** `UT 11 p4mod_force_` fails with `ForceMove.cmd_FORCE_MOVE: plan 3` and `ForceMove.cmd_STEPPER_BUZZ: plan 3`.
- [ ] **Step 3: Implement** the functions as above (`printer_.lookup_as<ToolHead>("toolhead")`, `lookup_as<PrinterStepperEnable>("stepper_enable")`).
- [ ] **Step 4: See it pass.** `UT 11 p4mod_` ends `56 passed, 0 failed, 0 skipped` (if `py_radians` is still the stub the last test stops with `py_radians: plan 3 track num`: report it, do not weaken the test).
- [ ] **Step 5: Commit**, subject "kc: MD.11 FORCE_MOVE and STEPPER_BUZZ".

### Task MD.12: `input_shaper`: parameter update, report, `SET_INPUT_SHAPER` (the last three tests need HO-M)
**Files:**
- Modify: `host/src/kc/motion/input_shaper_impl.h`, `host/src/kc/motion/input_shaper.cpp`, `host/test/kc/p3/test_motion_shaper.cpp` (in `motion_shaper_unsupported_type_and_frequency` the two `InputShaperParams.get_shaper: plan 3` asserts, about lines 96 and 102: `plan 3` becomes `plan 5`; in `motion_shaper_reads_and_rows` delete the `SET_INPUT_SHAPER` shell assert, about line 77)
- Create: `host/test/kc/p4/test_mod_shaper.cpp`
**Interfaces:**
- Consumes: MD.1; HO-M (the real `ToolHeadImpl::flush_step_generation` after ready, for the last three tests); contract 7.1 (`input_shaper.cpp:42` stays, renumbered plan 5), 3.8; `K/extras/input_shaper.py:24-36, 44-48, 60-62, 83-86, 126-166`; F2 0.14, 10; scenario `m38` (`bare_shaper.kcfg`: report only, then `SHAPER_FREQ_X=0 SHAPER_TYPE_X=mzv`).
- Produces: `NotPortedError("InputShaperParams.get_shaper", 5)`; `InputShaperParams::update(const ph::gc::GCodeCommand&)` (:24-36: `DAMPING_RATIO_<AXIS>` (minval 0., maxval 1.), `SHAPER_FREQ_<AXIS>` (minval 0.), then `get_opt("SHAPER_TYPE")`, else `get_opt("SHAPER_TYPE_<AXIS>")`, else the current type; the two numbers are assigned before the type check, so a rejected type leaves them changed; `ph::kc::CommandError("Unsupported shaper type: <as given>")`; the stored type is lower-cased), `std::string InputShaperParams::report_text() const` (:44-48, 83-86: `shaper_type_<a>:<t> shaper_freq_<a>:%.3f damping_ratio_<a>:%.6f`), `AxisInputShaper::update(const GCodeCommand&)` (:60-62: params update, then `get_shaper`) and `report(const GCodeCommand&)` (`respond_info(report_text())`), a non-const `std::vector<AxisInputShaper>& InputShaper::shapers()`, `InputShaper::update_input_shaping(bool as_command_error)` (the connect handler passes false: `ConfigError`; the command passes true: a failed shaper throws `ph::kc::CommandError("Failed to configure shaper(s) <names> with given parameters")`, :147-150), the `SET_INPUT_SHAPER` body (:160-166: when `!gcmd.params().empty()` every shaper `update`, then `update_input_shaping(true)`; then `report` for x then y; owner unchanged); 7 tests (tests 1 to 4: `MdFixture f(kMdMcu + "[input_shaper]\n")`, `is = md_load<InputShaper>(f, "input_shaper")`; tests 5 to 7: `MdFixture f(kMdChain, true); f.identify(); f.connect();`, `is = f.printer->lookup_as<InputShaper>("input_shaper")`).
- [ ] **Step 1: Write the failing tests** (`md_command` re-reads extended parameters, so values keep their case as in the dispatch loop):
```cpp
KC_TEST(p4mod_shaper_report_text) {   // :83-86 with the defaults mzv, 0.0, 0.1 (F2 10)
  KC_CHECK_EQ(is->shapers()[0].params().report_text(), std::string("shaper_type_x:mzv shaper_freq_x:0.000 damping_ratio_x:0.100000")); KC_CHECK_EQ(is->shapers()[1].params().report_text(), std::string("shaper_type_y:mzv shaper_freq_y:0.000 damping_ratio_y:0.100000"));
}
KC_TEST(p4mod_shaper_update_reads_and_lowercases) {   // :24-36: SHAPER_TYPE wins over SHAPER_TYPE_X, the type is stored lower-case
  AxisInputShaper& x = is->shapers()[0]; auto g = md_command("SET_INPUT_SHAPER DAMPING_RATIO_X=0.25 SHAPER_FREQ_X=0 SHAPER_TYPE_X=MZV"); x.update(g);
  KC_CHECK_EQ(x.params().shaper_type, std::string("mzv")); KC_CHECK_BITS_EQ(x.params().damping_ratio, 0.25); KC_CHECK_EQ(x.n(), 0);
  auto h = md_command("SET_INPUT_SHAPER SHAPER_TYPE=zv SHAPER_TYPE_X=ei"); x.update(h); KC_CHECK_EQ(x.params().shaper_type, std::string("zv"));
}
KC_TEST(p4mod_shaper_update_partial_on_error) {   // :26-35: the frequency is already assigned when the type is rejected; the text keeps the case as given
  AxisInputShaper& x = is->shapers()[0]; auto g = md_command("SET_INPUT_SHAPER SHAPER_FREQ_X=40 SHAPER_TYPE_X=Foo");
  KC_CHECK_EQ(md_what_of([&] { x.update(g); }), std::string("Unsupported shaper type: Foo")); KC_CHECK_BITS_EQ(x.params().shaper_freq, 40.0); KC_CHECK_EQ(x.params().shaper_type, std::string("mzv"));
}
KC_TEST(p4mod_shaper_nonzero_freq_is_plan5_shell) {   // contract 7.1: the tables of a non-zero frequency stay a shell, now plan 5
  InputShaperParams p = is->shapers()[0].params(); p.shaper_freq = 40.; int n; std::vector<double> a, t; KC_CHECK_EQ(md_what_of([&] { p.get_shaper(n, a, t); }), std::string("InputShaperParams.get_shaper: plan 5"));
}
KC_TEST(p4mod_shaper_cmd_report_only) {   // :165-166: no parameter, no update: two respond_info lines, x then y, wrapper count unchanged
  size_t w = is->wrapper_count(); MdReply r = md_run(f, "SET_INPUT_SHAPER"); KC_CHECK_EQ(r.error, std::string());
  KC_CHECK_EQ(r.out, (std::vector<std::string>{"// shaper_type_x:mzv shaper_freq_x:0.000 damping_ratio_x:0.100000", "// shaper_type_y:mzv shaper_freq_y:0.000 damping_ratio_y:0.100000"})); KC_CHECK_EQ(is->wrapper_count(), w);
}
KC_TEST(p4mod_shaper_cmd_with_params) {   // m38: SHAPER_FREQ_X=0 SHAPER_TYPE_X=mzv reads the none shaper through _update_input_shaping, then reports the new values
  MdReply r = md_run(f, "SET_INPUT_SHAPER DAMPING_RATIO_X=0.2 SHAPER_FREQ_X=0 SHAPER_TYPE_X=MZV"); KC_CHECK_EQ(r.error, std::string());
  KC_CHECK_EQ(r.out.size(), (size_t)2); KC_CHECK_EQ(r.out[0], std::string("// shaper_type_x:mzv shaper_freq_x:0.000 damping_ratio_x:0.200000"));
}
KC_TEST(p4mod_shaper_cmd_errors_are_command_errors) {   // :35: a command error with Klipper's text and no report line
  MdReply r = md_run(f, "SET_INPUT_SHAPER SHAPER_TYPE=foo"); KC_CHECK_EQ(r.error, std::string("Unsupported shaper type: foo")); KC_CHECK_EQ(r.out.size(), (size_t)0);
  KC_CHECK_EQ(md_run(f, "SET_INPUT_SHAPER SHAPER_FREQ_X=-1").error, std::string("Error on 'SET_INPUT_SHAPER SHAPER_FREQ_X=-1': SHAPER_FREQ_X must have minimum of 0.0"));
}
```
- [ ] **Step 2: See it fail.** `UT 12 p4mod_shaper_` fails to compile (no `report_text`, no `shapers()`).
- [ ] **Step 3: Implement** as above; `get_shaper` keeps its none-shaper branch; `connect()` calls `update_input_shaping(false)`; the plan 2 asserts are edited as named under Files.
- [ ] **Step 4: See it pass.** `UT 12 p4mod_` ends `63 passed, 0 failed, 0 skipped`; `UP 12 motion_shaper_` ends `<n> passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: MD.12 input shaper update, report and SET_INPUT_SHAPER".

### Task MD.13: Merge-readiness check and the mod as-built note (contract 2.1 last paragraph, 8.4, 3.8)
**Files:**
- Create: `docs/dev/kc-as-built-p4-mod.md`
**Interfaces:**
- Consumes: MD.1 to MD.12 committed; HO-A and HO-M in the branch; contract 2.1, 7.1, 8.2 (stage lines), 8.4 (partial stages), 3.8.
- Produces: the verdicts below and the note: public additions to the six `_impl.h` headers, `mod_testenv.h`, measured numbers, deviations.
- [ ] **Step 1: Check the tree.** `git status --short` prints nothing; `command grep -h "KC_TEST(p4mod_" host/test/kc/p4/test_mod_*.cpp | wc -l` prints `63`; `command grep -n "NotPortedError(\"\|motion_shell_\(handler\|event\|timer\)(" host/src/kc/motion/stepper_enable.cpp host/src/kc/motion/force_move.cpp host/src/kc/motion/idle_timeout.cpp host/src/kc/motion/firmware_retraction.cpp host/src/kc/motion/input_shaper.cpp host/src/kc/motion/motion_report.cpp` prints exactly three lines (`IdleTimeout.transition_idle_state` plan 4, `InputShaperParams.get_shaper` plan 5, `PrinterMotionReport._shutdown` plan 4); `command grep -n ": plan [345]" host/test/kc/p3/test_motion_enable.cpp host/test/kc/p3/test_motion_force.cpp host/test/kc/p3/test_motion_report.cpp` prints nothing, and the same grep on `host/test/kc/p3/test_motion_shaper.cpp` lists only the two `InputShaperParams.get_shaper: plan 5` asserts; `command grep -rn "dynamic_cast\|dynamic_pointer_cast" host/src/kc/motion/stepper_enable.cpp host/src/kc/motion/motion_report.cpp` lists only the two casts that plan 2 wrote (no new one); `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (`.
- [ ] **Step 2: The `p4mod_` group.** `UT 13 p4mod_` ends `63 passed, 0 failed, 0 skipped`, and `JW JT --name s2-p4-mod-list --target kc_p4_tests --run './kc_p4_tests --list | grep -c ^p4mod_'` prints `63` (MD.1 to MD.5: 1 + 5 + 4 + 4 + 4 = 18; MD.6 to MD.12: 5 + 4 + 6 + 6 + 8 + 9 + 7 = 45). Both executables: `JW JT --name s2-p4-mod-all --target kc_p4_tests --target kc_p3_tests --run './kc_p4_tests; ./kc_p3_tests'` ends `<n> passed, 0 failed, 0 skipped` for each, with the plan 2 floor of `docs/dev/kc-as-built-p4-base.md`.
- [ ] **Step 3: Sanitizers.** `JW JT --name s2-p4-mod-san --target kc_p4_tests --run 'cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo "asan-init kc_p4_tests $(nm kc_p4_tests | grep -c __asan_init)" && ./kc_p4_tests p4mod_ 2>&1 | tail -n 3'`: `asan-init kc_p4_tests` above 0, last line `63 passed, 0 failed, 0 skipped`, no `AddressSanitizer` or `runtime error:` line (the borrowed shared kinematics and the guarded active callbacks are the point).
- [ ] **Step 4: Branch gate.** `KG G5 --branch` ends `GATE G5: PASS (partial: ...)` on the committed tree: stages `inputs`, `build`, `pi`, `paths`, `old` print `[ok]` (`inputs` is expected `[ok]` only after the controller's X5 manifest commit "kc: manifest vectors/num.sha256 (X5)" on `s4-mod`, MD.11 Consumes; without it `inputs` prints `[FAIL: manifest STALE vectors/num.sha256]`: stop and report to the controller, never re-key it in a track commit); `unit` prints `g5 unit p4mod: 63 passed, 0 failed, 0 skipped [ok]`, the `p4t0` line and, for every other group, `needs <token>` on a branch whatever the history holds; HO-A is in the branch, so `ckpt` prints `g5 ckpt: m21 ran, end=eof_restart, t=<n> rows [ok]` and `g5 ckpt: m21 tape and M classes equal [ok]`; `run`, `compare`, `fuzz`, `sanitizers` print `needs HO-B`. A `[FAIL` stops the task: fix the unit and rerun that stage with `--only <number>`. The end-to-end evidence is G5 on the merged tree (`m17`, `m28`, `m33`, `m34`, `m35`, `m38` exercise this track): a divergence found there is fixed on this branch before HO-B.
- [ ] **Step 5: Write `docs/dev/kc-as-built-p4-mod.md`** with headings `## Frozen interfaces`, `## Measured numbers`, `## Deviations from the contract`, `## Open items`. Frozen interfaces: the public members added to `stepper_enable_impl.h` (`StepperEnablePin::set_enable`, `set_disable`, `send_digital`), `idle_timeout_impl.h` (`handle_sync_print_time`, `timeout_handler`, `check_idle_timeout`, `transition_idle_state`, the accessors), `force_move_impl.h` (`calc_move_time`, `force_enable`, `restore_enable`, `manual_move`), `input_shaper_impl.h` (`update`, `report_text`, `report`, `shapers()`, `update_input_shaping(bool)`), `firmware_retraction_impl.h` and `motion_report_impl.h` (`get_status`), the helpers and fakes of `mod_testenv.h`, the test list by file (63 names). Measured numbers: tests per file, the stage times of Step 4, the `NotPortedError` sites by plan (the three of Step 1), the 18 retired sites by file (`stepper_enable` 7, `force_move` 3, `idle_timeout` 3, `firmware_retraction` 4, `input_shaper` 1). Deviations (one line each, numbered MD-D1...): `IdleTimeout.transition_idle_state` is a new plan 4 shell (the idle template cannot be rendered before plan 4; no scenario reaches it because `estimated_print_time` is 0.0, F2 0.13); `StepperEnablePin::send_digital` is a test seam of a private header; `mod_testenv.h` is a file outside the list of contract 3.5 (as `mva_testenv.h`), and its copy of `MotionFixture` instead of an include of plan 2's `motion_testenv.h` is the duplication that contract Changes 29 mandates; `InputShaperParams.get_shaper` renumbered to plan 5 and `PrinterMotionReport._shutdown` to plan 4 as 7.1 says (the shutdown site is pinned by Step 1's grep only: a `klippy:shutdown` handler's exception is swallowed at registration, so no unit test observes it); the radians pair of `STEPPER_BUZZ` is computed on first use through `py_radians`. Open items: the `py_radians` dependency of the last test of MD.11; help strings are pinned by plan 2 tests only; the idle default script is not observable before plan 4. The note names no person, no LAN address and no Wi-Fi name: `command grep -n -i -E "jose[p]h|@|[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+|wi-?fi" docs/dev/kc-as-built-p4-mod.md` prints nothing.
- [ ] **Step 6: Commit, then rerun only the `paths` stage.** Commit the note (`git add docs/dev/kc-as-built-p4-mod.md`), subject "kc: MD.13 as-built note and merge readiness"; `KG G5 --branch --only 10` prints the `paths` lines `[ok]`, no `[FAIL`, and ends `gate: stages 10 done (partial run, no verdict)`. **After this task is reviewed and committed the controller can merge the second part of `mod` (before HO-B).**
