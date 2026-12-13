# Stage 2 Plan 3, mcu track (Dictionary additions, McuModel status, disconnect and tape rows, set_digital, trsync and endstop bodies)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the mcu side of the run: the `Dictionary` additions, `McuModel` status, disconnect and tape rows, `McuDigitalOut::set_digital`, and the trsync, dispatch and endstop bodies.

**Architecture:** Every send goes through the one funnel `raw_send`, which writes the `serialqueue_send` tape row; A-set U.1-U.7 serves the EOF tail and the checkpoint, U.8-U.12 serve homing and merge before HO-B.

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

## Track mcu (McuDigitalOut::set_digital, McuModel disconnect, status, tape rows and raw_send, the Dictionary additions, the endstop and trsync bodies)

Branch `s4-mcu`, worktree `/home/joseph/klipper-esp32-full/wt-s4-mcu` (contract 2.1), forked at HO-0. Delivers (contract 3.5, 7.1, 4.12, 4.13, 5.2): `Dictionary::typed_constants` and `build_versions`, `McuModel::get_status`, `McuDigitalOut::set_digital`, `McuModel::handle_disconnect`, the funnel `McuModel::raw_send` with the mcu side of tape T (`serialqueue_send`, `serialqueue_alloc`, `serialqueue_set_clock_est`, `DRAIN`, `serialqueue_exit`), and the bodies of `McuTrsync`, `TriggerDispatch` and `McuEndstop`. Of the 21 `NotPortedError` sites of `host/src/kc/mcu`, 11 are retired (9 plan 3, 2 plan 4); 4 plan 5 sites are added for the live branches; `adc.cpp`, `pwm.cpp`, `clock_file.cpp` and `factories_mcu.cpp` are not touched.
A-set: U.1-U.7 (`set_digital`, disconnect, status, tape rows, `raw_send`, Dictionary additions); the controller can merge after U.7 (marked), at milestone A. Second merge: U.8-U.11 (trsync, dispatch, endstop), with `mod`, before HO-B (they need no toolhead). Hands over: `get_status` and the tape rows at HO-A (run's S writer, the `ckpt` stage), `EndstopObject::home_start`, `home_wait`, `query_endstop` of `McuEndstop` at HO-B (hom, through `as_endstop()`).
Waits for one cross-track item: U.5-U.7 and U.11 read the tape through wrt's `TapeLog` (W.3, W.4) and facade rows (W.6 `SinkQueue`, W.7 `trdispatch_*`); the T0.7 stub never enables, so those four tasks turn green only in a tree that holds wrt's tasks W.3-W.7 (exchange X4 of contract 2.2: the controller merges the reviewed `s4-wrt` after W.7 into `s4-mcu` before U.5; the receivers of HO-A include `mcu`, so U.8-U.12 also see every A-set). U.1-U.4, U.8-U.10 need nothing else. Gate: the `p4mcu_` group, `paths`, `old`, and the G4 config-phase regression of U.12; the other G5 stages print their partial notes until the merged tree (8.4). The functions that T0.7's header edits declare for this track and do not define inline have their throwing stubs in the existing `.cpp` that owns the class (`dictionary.cpp` for `typed_constants` and `build_versions`; `mcu_model.cpp` for `get_status`, `raw_send` and the private `handle_disconnect`; contract 3.1 and 4.17 pass these files to `mcu` at HO-0 with the stub bodies, each named `<Class.method>` with plan 3), and U.1, U.2, U.4 and U.5 replace those bodies in place; `McuDigitalOut::set_digital` keeps its plan 2 body in `digital_out.cpp` (the plan 4 shell `MCU_digital_out.set_digital` at `digital_out.cpp:40`, contract 7.1), which U.3 retires; no task of this track adds a stub of its own.

Track conventions (every task). Cluster jobs only (the owner's rule: every compile, test and reference run goes to the jogelab cluster over all capable nodes, never to the 2-core laptop); the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash` self-tests that compile nothing and text filters (`sed`, `awk`, `sort`, `wc`; write `command grep`, plain `grep` only inside run strings); never python (not even `python3 --version`), cmake, ninja, a compiler or a test executable. Run from `/home/joseph/klipper-esp32-full/wt-s4-mcu`. Shorthands, written out literally: `JT` = `host/tools/jogelab-test.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000` (musl: every build and unit run of this track); `JV` = `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000` (glibc, sees `/shared`: the whole-executable count of `kc_p1_tests`, whose two W1 replay tests read the reference through `/shared`); `UT <n> <filter>` = `JW JT --name s2-p4-mcu-ut --target kc_p4_tests --run './kc_p4_tests <filter>'`; `UM <n>` = `JW JT --name s2-p4-mcu-ut --target kc_p3_tests --run './kc_p3_tests mcu_ | tail -n 1; ./kc_p3_tests --list | grep -c mcu_'` (the plan 2 regression: a pass line with k tests, then the number k); `KG <args>` = `GATE_PREFIX=s2-p4-mcu- bash host/tools/kc_gate.sh --track p4 <args>`. Job names are `s2-p4-mcu-<what>` (a measurement: `s2-p4-mcu-meas-<what>`). A C++ run passes when its last line is `<k> passed, 0 failed, 0 skipped` with k the number of tests the step names (the registry filter is a SUBSTRING match, so every name holds `p4mcu_` once, at position 0; exit 77 is a failure); a red run ends with a failed count above 0 (the T0.7 stubs throw `NotPortedError` or return empty values). This track runs no Python job (a Python run would pass only with last line exactly `OK`, any skipped a failure). Run strings hold no single quote (inner quotes are double). Test files: `#include "../kctest.h"`, `#include "mcu_testenv.h"`, `using namespace ph::kc;`, every helper in an anonymous namespace (contract 3.7; the one exception is `McuTestAccess` of U.4, a friend); `KC_CHECK_EQ` binds its first argument with `auto&&`, so bind a returned vector to a local first. A task that retires a shell edits only the lines of the plan 2 test that pin it (contract 3.8; re-grep with `command grep -n "plan [345]" host/test/kc/p3/test_mcu_*.cpp`). Rule 6 words never appear in a new file, comments included (write "real" for a Python float; no `dynamic_cast`). New C++ files start with `// SPDX-License-Identifier: GPL-3.0-only`; no personal name, LAN address or Wi-Fi name in any file (rule 7). Every commit step is preceded by `bash host/tools/kc_check_paths.sh` (text only; its last line must start `kc_check_paths: ok`). Commits: `git commit -m "kc: plan 3 U.<n> <title>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed.

### Task U.1: Dictionary additions: `typed_constants` and `build_versions` (no integration)

**Files:**
- Create: `host/test/kc/p4/test_mcu_dict.cpp`
- Modify: `host/src/kc/codec/dictionary.cpp`, `host/include/ph/kc/dictionary.h` (private members only)

**Interfaces:**
- Consumes: contract 4.13 (`DictConstant`, `typed_constants`, `build_versions`, declared with stubs by T0.7), 3.5; `ph::kc::testdata::kSkr2DictJson` (`host/test/kc/golden/skr2_dict.h`); K/msgproto.py:407-409, 423-424.
- Produces: the two accessors; private `std::vector<DictConstant> typed_`, `std::string build_versions_`, `std::string bad_real_` (all cleared where `load_json` clears `constants_`, in the early `fail` lambda too). 3 tests.

- [ ] **Step 1: Write the failing tests** in `test_mcu_dict.cpp` (includes `<ph/kc/dictionary.h>`, `<ph/kc/errors.h>`, `../golden/skr2_dict.h`; values: the SKR2 text, 24 constants in sorted-key order = file order, F7 3.1.1):
```cpp
KC_TEST(p4mcu_dict_typed_constants_skr2) {
  Dictionary d; std::string e; CHECK(d.load_json(testdata::kSkr2DictJson, &e));
  const auto& c = d.typed_constants(); KC_CHECK_EQ(c.size(), (size_t)24);
  KC_CHECK_EQ(c.front().name, std::string("ADC_MAX")); CHECK(c.front().is_int); KC_CHECK_EQ(c.front().int_value, (int64_t)4095);
  KC_CHECK_EQ(c.back().name, std::string("STEPPER_BOTH_EDGE")); CHECK(c.back().is_int); KC_CHECK_EQ(c.back().int_value, (int64_t)1);
  for (const auto& k : c) {
    if (k.name == "MCU") { CHECK(!k.is_int); KC_CHECK_EQ(k.str_value, std::string("stm32f429xx")); }
    if (k.name == "CLOCK_FREQ") { CHECK(k.is_int); KC_CHECK_EQ(k.int_value, (int64_t)168000000); }
    if (k.name == "BUS_PINS_i2c1") { CHECK(!k.is_int); KC_CHECK_EQ(k.str_value, std::string("PB6,PB7")); }
  }
}
KC_TEST(p4mcu_dict_build_versions) {   // msgproto.py:409 get('build_versions', '')
  Dictionary d; std::string e; CHECK(d.load_json(testdata::kSkr2DictJson, &e));
  KC_CHECK_EQ(d.build_versions(), std::string("gcc: (Alpine Linux) 16.2.0 binutils: (GNU Binutils) 2.45.1"));
  std::string t = testdata::kSkr2DictJson; size_t at = t.find("\"build_versions\""); CHECK(at != std::string::npos);
  t.replace(at, 16, "\"build_versionz\"");   // same length: the key is now absent
  Dictionary g; CHECK(g.load_json(t, &e)); KC_CHECK_EQ(g.build_versions(), std::string());
}
KC_TEST(p4mcu_dict_typed_real_is_kc_error) {   // contract 4.13: a real number is a KcError at the accessor; load_json and constants() are unchanged
  std::string t = testdata::kSkr2DictJson; size_t at = t.find("\"ADC_MAX\":4095"); CHECK(at != std::string::npos);
  t.replace(at, 14, "\"ADC_MAX\":4095.5");
  Dictionary d; std::string e; CHECK(d.load_json(t, &e)); KC_CHECK_EQ(d.constants().size(), (size_t)24);
  std::string what; try { d.typed_constants(); } catch (const KcError& x) { what = x.what(); }
  KC_CHECK_EQ(what, std::string("Dictionary.typed_constants: constant ADC_MAX is a real number"));
}
```
- [ ] **Step 2: Run.** `UT 1 p4mcu_dict_` builds and ends `0 passed, 3 failed, 0 skipped` (the T0.7 stubs).
- [ ] **Step 3: Implement** in `dictionary.cpp`: in the `config` loop of `load_json`, a JSON number whose value is integral gives `{name, true, int64, ""}`, a non-integral one sets `bad_real_` to its name when empty (json_mini keeps every number as a real, so `4095.0` reads as an Int: none occurs), a string gives `{name, false, 0, text}`; `build_versions_` from the `build_versions` string key; `typed_constants()` throws `KcError("Dictionary.typed_constants: constant " + bad_real_ + " is a real number")` when `bad_real_` is set, else returns `typed_`. Include `<ph/kc/errors.h>` (`KcError` is header-only, so the codec target gains no link dependency).
- [ ] **Step 4: Run.** `UT 2 p4mcu_dict_` ends `3 passed, 0 failed, 0 skipped`; `UM 1` prints a pass line and two equal numbers (`mcu_dictionary_` is unchanged).
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 U.1 Dictionary typed constants and build versions".

### Task U.2: The mcu test fixture and `McuModel::get_status` (no integration)

**Files:**
- Create: `host/test/kc/p4/mcu_testenv.h`, `host/test/kc/p4/test_mcu_status.cpp`
- Modify: `host/src/kc/mcu/mcu_model.cpp`, `host/include/ph/kc/mcu_model.h` (private `bool status_ready_ = false;`)

**Interfaces:**
- Consumes: contract 4.2 (the 14 objects: `mcu` row), 4.12 (`get_status` signature), 4.1 (`StatusVal`); U.1's `typed_constants` and `build_versions`; `TestHostEnv` and `load_text` of `p4_testenv.h` (T0.7); plan 2 `McuFixture` (`host/test/kc/p3/mcu_testenv.h`, copied, never included: contract 3.1); K/mcu.py:602, 821-823, 1001-1002; F7 3.1.1 row `mcu`.
- Produces: in the anonymous namespace of `mcu_testenv.h`: `kMcMain` (`[mcu]\nserial: /dev/null\n`), `kMcTwo` (`kMcMain` + `[mcu rpi]\nserial: /tmp/klipper_host_mcu\n`), `kMcPt` (`45360000.5 / 168000000.0`: its `print_time_to_clock` is 45360000 with a margin of one half tick), `mc_skr2()` (the text of `kSkr2DictJson`); `McStepper` (a `McuStepper`; constructor `(std::string name, McuModel& mcu, int oid = 0)`; overrides `get_name(bool)`, `get_mcu()`, `setup_default_pulse_duration`, `get_pulse_duration` as plan 2's `FakeStepper` and `get_oid()`); `McFixture` (the body of `McuFixture` over `p4_testenv.h`: constructor `(cfg_text, bool tape = false, main_dict = mc_skr2(), rpi_dict = "")`; with `tape` it calls `rec.tape.begin("mcu_test", "bce533cf2f7164a325407871c56ebced0b14c6c608361dc3adc3177959cc967a", [this] { return clock.monotonic(); })` BEFORE the `Printer` is built, through a `bool tape_on_` member declared right after `rec`; members `mcu(name = "mcu")`, `identify()`, `connect()`, `tape()` = `rec.tape.lines()` without the header line, empty while the log is off); `mc_body(row)` (a tape row from its `"fn":` or `"ev":` key to the end); `mc_msg_is(McuModel& m, const RecordingSink::Rec& r, const std::string& text, uint64_t min_clock, uint64_t req_clock, uint32_t cq)` (true when `r.msg.bytes` equals `CommandEncoder(m.dictionary()).create_command(text, ...)`, the clocks and `cq` equal, `notify_id` 0 and `from_python` true; prints the first difference). 2 tests.

- [ ] **Step 1: Write the failing tests** in `test_mcu_status.cpp` (the key order and values are `REF/m01/s.jsonl` line 1 as F7 3.1.1 reads it):
```cpp
KC_TEST(p4mcu_status_empty_before_identify) {   // mcu.py:602 _get_status_info = {}
  McFixture f(kMcMain); StatusVal s = f.mcu().get_status(0.0);
  CHECK(s.kind() == StatusVal::Kind::Dict); KC_CHECK_EQ(s.entries().size(), (size_t)0);
}
KC_TEST(p4mcu_status_keys_and_values_skr2) {   // mcu.py:821-823, 1001-1002
  McFixture f(kMcMain); f.identify(); StatusVal s = f.mcu().get_status(0.0); const auto& e = s.entries(); KC_CHECK_EQ(e.size(), (size_t)3);
  KC_CHECK_EQ(e[0].first, std::string("mcu_version")); KC_CHECK_EQ(e[0].second.as_str(), std::string("v0.10.0-1357-g2817b348"));
  KC_CHECK_EQ(e[1].first, std::string("mcu_build_versions")); KC_CHECK_EQ(e[1].second.as_str(), std::string("gcc: (Alpine Linux) 16.2.0 binutils: (GNU Binutils) 2.45.1"));
  KC_CHECK_EQ(e[2].first, std::string("mcu_constants")); const StatusVal& k = e[2].second; KC_CHECK_EQ(k.entries().size(), (size_t)24);
  KC_CHECK_EQ(k.entries().front().first, std::string("ADC_MAX")); CHECK(k.entries().front().second.kind() == StatusVal::Kind::Int); KC_CHECK_EQ(k.entries().front().second.as_int(), (int64_t)4095);
  CHECK(k.find("MCU") && k.find("MCU")->kind() == StatusVal::Kind::Str); KC_CHECK_EQ(k.find("MCU")->as_str(), std::string("stm32f429xx"));
  for (const auto& kv : k.entries()) CHECK(kv.second.kind() == StatusVal::Kind::Int || kv.second.kind() == StatusVal::Kind::Str);   // no real in the dictionary
}
```
- [ ] **Step 2: Run.** `UT 3 p4mcu_status_` ends `0 passed, 2 failed, 0 skipped`.
- [ ] **Step 3: Implement** `McuModel::get_status` in `mcu_model.cpp`: a Dict, empty while `status_ready_` is false; else `mcu_version` (`dict_.version()`), `mcu_build_versions` (`dict_.build_versions()`), `mcu_constants` (a Dict of `typed_constants()`: `StatusVal::integer` or `StatusVal::str`). The identify handler sets `status_ready_ = true` as its LAST statement, after the `CANBUS_BRIDGE` block (Python fills `_get_status_info` there, so a failed lookup earlier leaves it empty).
- [ ] **Step 4: Run.** `UT 4 p4mcu_` ends `5 passed, 0 failed, 0 skipped`; `UM 2` passes (`mcu_model_` pins `has_get_status`, unchanged).
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 U.2 mcu fixture and McuModel get_status".

### Task U.3: `McuDigitalOut::set_digital` (no integration)

**Files:**
- Create: `host/test/kc/p4/test_mcu_digital.cpp`
- Modify: `host/src/kc/mcu/digital_out.cpp`, `host/include/ph/kc/mcu_model.h` (private `int64_t last_clock_ = 0;` if T0.7 left it out), `host/test/kc/p3/test_mcu_pins.cpp` (the one line that pins the `set_digital` shell), `host/test/kc/p4/mcu_testenv.h` (the helper `bool mc_payload_has(const RecordingSink::Rec& r, std::initializer_list<int> bytes)`: true when the record's payload bytes `r.msg.bytes` contain that byte sequence; `RecordingSink::Rec` is the record type of `mcu_msg.h:50`, the same type that `mc_msg_is` of U.2 takes)

**Interfaces:**
- Consumes: contract 4.12 (`set_digital`, `last_clock_`), 7.1 (retires `digital_out.cpp:40`); `McFixture`, `mc_msg_is` (U.2); K/mcu.py:392-396; M records of `F3-evidence/ref-probes/f3h1/m.jsonl` i=25 and i=1108 (enable pins with invert: value 1 gives on_ticks 0, value 0 gives on_ticks 1, `min_clock` = the previous clock of the same pin, `req_clock` = the clock).
- Produces: `set_digital`; the retired plan 4 shell (`MCU_digital_out.set_digital`). 3 tests (the third is Review Focus 3 of the overview).

- [ ] **Step 1: Write the failing tests** in `test_mcu_digital.cpp` (the pin object is built as `test_mcu_pins.cpp:45-52` does; its own queue is ordinal 1, the default is 0):
```cpp
KC_TEST(p4mcu_digital_set_digital_inverted_pin) {   // f3h1 i=25 (clock 48888000, on_ticks 0, min 0) then i=1108 (on_ticks 1, min = 48888000)
  McFixture f(kMcMain); f.identify(); McuModel& m = f.mcu();
  KcPinParams p = f.printer->pins().parse_pin("!PC13", true); McuDigitalOut d(m, p); f.connect();
  const size_t n0 = m.sink().records().size(); d.set_digital(48888000.5 / 168000000.0, 1); d.set_digital(2.5, 0);
  const auto& r = m.sink().records(); KC_CHECK_EQ(r.size(), n0 + 2);
  CHECK(mc_msg_is(m, r[n0], "queue_digital_out oid=0 clock=48888000 on_ticks=0", 0, 48888000, 1));
  CHECK(mc_msg_is(m, r[n0 + 1], "queue_digital_out oid=0 clock=420000000 on_ticks=1", 48888000, 420000000, 1));   // 2.5 * 168e6 is exact
}
KC_TEST(p4mcu_digital_set_digital_plain_pin_value_is_bool) {   // mcu.py:394 (not not value) ^ invert: 5 gives 1 on a plain pin
  McFixture f(kMcMain); f.identify(); McuModel& m = f.mcu();
  KcPinParams p = f.printer->pins().parse_pin("PC14", true); McuDigitalOut d(m, p); f.connect();
  const size_t n0 = m.sink().records().size(); d.set_digital(0.5, 5); d.set_digital(1.0, 0);
  const auto& r = m.sink().records(); KC_CHECK_EQ(r.size(), n0 + 2);
  CHECK(mc_msg_is(m, r[n0], "queue_digital_out oid=0 clock=84000000 on_ticks=1", 0, 84000000, 1));
  CHECK(mc_msg_is(m, r[n0 + 1], "queue_digital_out oid=0 clock=168000000 on_ticks=0", 84000000, 168000000, 1));
}
KC_TEST(p4mcu_digital_set_digital_clock_beyond_35_bits) {   // Review Focus 3: 1000.0 s is clock 168000000000, above 2^35; PT_uint32.encode (msgproto.py:42-47) keeps bits 28-34 in its first byte; min/req clocks stay exact 64-bit
  McFixture f(kMcMain); f.identify(); McuModel& m = f.mcu();
  KcPinParams p = f.printer->pins().parse_pin("PC14", true); McuDigitalOut d(m, p); f.connect();
  const size_t n0 = m.sink().records().size(); d.set_digital(1000.0, 1); d.set_digital(3000.0, 0);   // both products are exact doubles
  const auto& r = m.sink().records(); KC_CHECK_EQ(r.size(), n0 + 2);
  CHECK(mc_msg_is(m, r[n0], "queue_digital_out oid=0 clock=168000000000 on_ticks=1", 0, 168000000000, 1));
  CHECK(mc_msg_is(m, r[n0 + 1], "queue_digital_out oid=0 clock=504000000000 on_ticks=0", 168000000000, 504000000000, 1));
  CHECK(mc_payload_has(r[n0], {0xf1, 0xec, 0xd2, 0xa0, 0x00}));   // the clock VLQ of 168000000000: (v>>28)&0x7f|0x80 = 0xf1, then 0xec, 0xd2, 0xa0, and v&0x7f = 0x00
}
```
- [ ] **Step 2: Run.** `UT 5 p4mcu_digital_` ends `0 passed, 3 failed, 0 skipped` (`MCU_digital_out.set_digital: plan 4`).
- [ ] **Step 3: Implement** `McuDigitalOut::set_digital` in `digital_out.cpp`: `clock = mcu_.print_time_to_clock(print_time)`; `set_cmd_->send({Int(oid_), Int(clock), Int((value != 0) ^ invert_)}, last_clock_, clock)`; then `last_clock_ = clock`. In `test_mcu_pins.cpp` delete the `KC_CHECK_EQ(pin_thrown(... d.set_digital ...: plan 4"))` line (line 57); the other plan 4 pins (`set_pwm`, `handle_analog_in_state`) stay.
- [ ] **Step 4: Run.** `UT 6 p4mcu_digital_` ends `3 passed, 0 failed, 0 skipped`; `UM 3` passes.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 U.3 McuDigitalOut set_digital".

### Task U.4: `McuModel::handle_disconnect` without the tape rows (no integration)

**Files:**
- Create: `host/test/kc/p4/test_mcu_disconnect.cpp`
- Modify: `host/src/kc/mcu/mcu_model.cpp`, `host/include/ph/kc/mcu_model.h` (private `bool sq_live_ = false;`, `friend struct McuTestAccess;`), `host/test/kc/p3/test_mcu_model.cpp` (the comment at line 130)

**Interfaces:**
- Consumes: contract 4.12 (`handle_disconnect`, private), 7.1 (retires `MCU._disconnect`, plan 4), 4.5 (the rows come in U.7); K/mcu.py:905-907, 966-968; K/serialhdl.py:208-216 (`disconnect` acts only while `serialqueue` exists); `McFixture` (U.2).
- Produces: the body; `sq_live_` (true from the point where Python has a serialqueue); `McuTestAccess` (why a friend: the earlier `klippy:disconnect` handler of `GCodeDispatch` is a plan 2 shell until HO-A and stops the event chain, so no test can reach `MCU._disconnect` through `send_event` on this branch). 2 tests.

- [ ] **Step 1: Write the failing tests** in `test_mcu_disconnect.cpp` (the friend struct is the one definition outside the anonymous namespace; its name is unique to this file):
```cpp
namespace ph::kc { struct McuTestAccess { static void disconnect(McuModel& m) { m.handle_disconnect(); } }; }
KC_TEST(p4mcu_disconnect_resets_steppersync) {   // mcu.py:905-907 _steppersync = None; flush_moves then returns before every callback (mcu.py:966-967)
  McFixture f(kMcMain); f.identify(); f.connect(); McuModel& m = f.mcu();
  int calls = 0; m.register_flush_callback([&](double, uint64_t) { calls++; });
  m.flush_moves(1.0, -1.0); KC_CHECK_EQ(calls, 1);
  McuTestAccess::disconnect(m); m.flush_moves(2.0, -1.0); KC_CHECK_EQ(calls, 1);
}
KC_TEST(p4mcu_disconnect_before_identify_is_quiet) {   // no serialqueue yet: serialhdl.py:209 skips everything, and _steppersync is already None
  McFixture f(kMcMain); std::string what; try { McuTestAccess::disconnect(f.mcu()); } catch (const std::exception& x) { what = x.what(); }
  KC_CHECK_EQ(what, std::string()); KC_CHECK_EQ(f.mcu().sink().records().size(), (size_t)0);
}
```
- [ ] **Step 2: Run.** Add `friend struct McuTestAccess;` to the private part of `McuModel` first (without it the file does not compile), then `UT 7 p4mcu_disconnect_` ends `0 passed, 2 failed, 0 skipped` (the T0.7 stub of `handle_disconnect` throws `NotPortedError`).
- [ ] **Step 3: Implement.** In `mcu_model.cpp` the `klippy:disconnect` lambda calls `handle_disconnect()`; `handle_disconnect`: `sq_live_ = false; steppersync_.reset();` (U.7 adds the rows before them). In the identify handler set `sq_live_ = true` on the line before `sync_->connect_file(...)` (the point where `serialqueue_alloc` happens in Python). In `test_mcu_model.cpp` reword the comment at line 130 to "MCU._disconnect is covered by p4mcu_disconnect_ in kc_p4_tests".
- [ ] **Step 4: Run.** `UT 8 p4mcu_disconnect_` ends `2 passed, 0 failed, 0 skipped`; `UM 4` passes.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 U.4 McuModel handle_disconnect".

### Task U.5: `McuModel::raw_send`, the one funnel, with its tape row

**Files:**
- Create: `host/test/kc/p4/test_mcu_rawsend.cpp`
- Modify: `host/src/kc/mcu/mcu_model.cpp`, `host/src/kc/mcu/command_wrapper.cpp`

**Interfaces:**
- Consumes: contract 4.12 (`raw_send`), 4.5 (the `serialqueue_send` row, `TapeLog::call`, `Arg`), 5.2; K/serialhdl.py:256-258; `TAPE/m01` row 53 (`[8,16],2,0,0,0` is `allocate_oids count=16`); `McFixture(.., tape = true)` and `mc_body` (U.2). **Needs wrt's `TapeLog` (W.3, W.4) in the tree** (exchange X4): until then the two tape tests fail by construction.
- Produces: `raw_send` (the tape row, then `sink_->send(msg)`; the only two callers: `CommandWrapper::send` and the `send_line` lambda of the connect handler). 4 tests.

- [ ] **Step 1: Write the failing tests** in `test_mcu_rawsend.cpp` (`allocate_oids` is message id 8 and a count below 96 is one VLQ byte, as `[8,16]` shows; `queue_digital_out` is id 15, `PR/f3h1` m.jsonl `0f..`):
```cpp
namespace {
McuMsg mc_msg(McuModel& m, const char* text, uint64_t mn, uint64_t rq) { McuMsg g; std::string err; CommandEncoder(m.dictionary()).create_command(text, g.bytes, &err); g.cq = 0; g.min_clock = mn; g.req_clock = rq; return g; }
const std::string kRow = "\"fn\":\"serialqueue_send\",\"a\":[\"serialqueue:0\",\"command_queue:0\",";
}
KC_TEST(p4mcu_rawsend_reaches_sink_unchanged) {   // the sink takes the pre-clamp clocks and from_python (mcu_msg.h)
  McFixture f(kMcMain); f.identify(); McuModel& m = f.mcu(); McuMsg g = mc_msg(m, "allocate_oids count=3", 5, 9); m.raw_send(g);
  KC_CHECK_EQ(m.sink().records().size(), (size_t)1); CHECK(mc_msg_is(m, m.sink().records()[0], "allocate_oids count=3", 5, 9, 0));
}
KC_TEST(p4mcu_rawsend_tape_row_values) {
  McFixture f(kMcMain, true); f.identify(); McuModel& m = f.mcu(); McuMsg g = mc_msg(m, "allocate_oids count=3", 5, 9); m.raw_send(g);
  const auto rows = f.tape(); CHECK(!rows.empty()); if (rows.empty()) return;
  KC_CHECK_EQ(mc_body(rows.back()), kRow + "[8,3],2,5,9,0]}");
}
KC_TEST(p4mcu_rawsend_command_wrapper_clocks) {   // CommandWrapper::send reaches the funnel with its own minclock and reqclock
  McFixture f(kMcMain, true); f.identify(); McuModel& m = f.mcu(); CommandWrapper w = m.lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%u");
  w.send({CmdValue::Int(1), CmdValue::Int(50), CmdValue::Int(0)}, 7, 50);
  CHECK(mc_msg_is(m, m.sink().records().back(), "queue_digital_out oid=1 clock=50 on_ticks=0", 7, 50, 0));
  const auto rows = f.tape(); CHECK(!rows.empty()); if (rows.empty()) return;
  KC_CHECK_EQ(mc_body(rows.back()), kRow + "[15,1,50,0],4,7,50,0]}");
}
KC_TEST(p4mcu_rawsend_connect_rows_match_sink) {   // F7 3.10: m01's 21 serialqueue_send rows are its 21 C messages; one row per message, the first is allocate_oids
  McFixture f(kMcMain, true); f.identify(); f.connect(); size_t sends = 0; std::string first;
  for (const std::string& r : f.tape()) if (r.find("\"fn\":\"serialqueue_send\"") != std::string::npos) { if (!sends) first = mc_body(r); sends++; }
  KC_CHECK_EQ(sends, f.mcu().sink().records().size()); CHECK(sends > 0); KC_CHECK_EQ(first, kRow + "[8,0],2,0,0,0]}");
}
```
- [ ] **Step 2: Run.** `UT 9 p4mcu_rawsend_` ends `0 passed, 4 failed, 0 skipped` (the stub of `raw_send` throws `NotPortedError`, or the T0.7 `TapeLog` stub writes no row).
- [ ] **Step 3: Implement** `raw_send` in `mcu_model.cpp`: when `printer_.recorders().tape.enabled()`, `tape.call("serialqueue_send", {Arg::h("serialqueue", sink_queue_->raw()), Arg::h("command_queue", raw_queues_.at(msg.cq)), Arg::bytes(msg.bytes.data(), msg.bytes.size()), Arg::i(msg.bytes.size()), Arg::u(msg.min_clock), Arg::u(msg.req_clock), Arg::u(msg.notify_id)})`; then `sink_->send(msg)`. Replace `sink_->send(msg)` in `send_line` and `mcu_->sink().send(msg)` in `CommandWrapper::send` by `raw_send(msg)`.
- [ ] **Step 4: Run.** `UT 10 p4mcu_rawsend_` ends `4 passed, 0 failed, 0 skipped`; `UM 5` passes (`sent_equals` of plan 2 still sees the same messages).
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 U.5 McuModel raw_send".

### Task U.6: The identify rows: `serialqueue_alloc` and `serialqueue_set_clock_est`

**Files:**
- Create: `host/test/kc/p4/test_mcu_tape.cpp`
- Modify: `host/src/kc/mcu/mcu_model.cpp`

**Interfaces:**
- Consumes: contract 4.5 (the table row for these two), D23 (`fd = 11 + 3 * k`), 5.2; K/serialhdl.py:199-204, K/clocksync.py:50-57; `TAPE/m01` rows 39-40 and `TAPE/c00` rows 45-48; `ClockFile::connect_file` (plan 2, `clock_file.cpp:17`); `RecordingSink::clock_est()`; `McFixture` (U.2). Needs wrt's `TapeLog` (exchange X4, as U.5).
- Produces: the two rows, written in the `klippy:mcu_identify` handler; `k` is the index of this MCU's sink in `printer_.recorders().mcus` (the identify handlers run in construction order). 3 tests.

- [ ] **Step 1: Write the failing tests** in `test_mcu_tape.cpp` (the main MCU's two rows equal `TAPE/m01` rows 39-40 but for `n`; the second MCU's `TAPE/c00` rows 47-48; both MCUs load the SKR2 text, only the rows matter):
```cpp
namespace {
const std::string kAlloc0 = "\"fn\":\"serialqueue_alloc\",\"a\":[11,102,0],\"r\":\"serialqueue:0\"}", kAlloc1 = "\"fn\":\"serialqueue_alloc\",\"a\":[14,102,0],\"r\":\"serialqueue:1\"}";
const std::string kEst0 = "\"fn\":\"serialqueue_set_clock_est\",\"a\":[\"serialqueue:0\",\"0x1.d1a94a2000000p+39\",\"0x0.0p+0\",0,0]}", kEst1 = "\"fn\":\"serialqueue_set_clock_est\",\"a\":[\"serialqueue:1\",\"0x1.d1a94a2000000p+39\",\"0x0.0p+0\",0,0]}";
std::vector<std::string> mc_sq_bodies(McFixture& f) { std::vector<std::string> out;   // the alloc and set_clock_est rows in tape order
  for (const std::string& r : f.tape()) if (r.find("\"fn\":\"serialqueue_alloc\"") != std::string::npos || r.find("\"fn\":\"serialqueue_set_clock_est\"") != std::string::npos) out.push_back(mc_body(r)); return out; }
}
KC_TEST(p4mcu_tape_identify_rows_main) {
  McFixture f(kMcMain, true); f.identify(); KC_CHECK_EQ(mc_sq_bodies(f), (std::vector<std::string>{kAlloc0, kEst0}));
  for (const std::string& r : f.tape()) if (r.find("\"fn\":\"serialqueue_alloc\",") != std::string::npos) CHECK(r.find("\"t\":\"0x0.0p+0\"") != std::string::npos);
}
KC_TEST(p4mcu_tape_identify_rows_two_mcus) { McFixture f(kMcTwo, true, mc_skr2(), mc_skr2()); f.identify(); KC_CHECK_EQ(mc_sq_bodies(f), (std::vector<std::string>{kAlloc0, kEst0, kAlloc1, kEst1})); }
KC_TEST(p4mcu_tape_identify_log_off_writes_nothing) { McFixture f(kMcMain); f.identify(); KC_CHECK_EQ(f.rec.tape.size(), (size_t)0); CHECK(!f.rec.tape.enabled()); }
```
- [ ] **Step 2: Run.** `UT 11 p4mcu_tape_` ends `1 passed, 2 failed, 0 skipped` (the log-off test already passes).
- [ ] **Step 3: Implement** in the identify handler, around `sync_->connect_file`: after the dictionary loads, when the tape is enabled `tape.call_new("serialqueue_alloc", {Arg::i(11 + 3 * k), Arg::ch('f'), Arg::i(0)}, "serialqueue", sink_queue_->raw())` immediately before the U.4 line `sq_live_ = true`; evaluate `get_constant_float("CLOCK_FREQ")` into a local, call `sync_->connect_file(*sink_, freq, monotonic)`; then, enabled, `tape.call("serialqueue_set_clock_est", {Arg::h("serialqueue", sink_queue_->raw()), Arg::d(e->est_freq), Arg::d(e->conv_time), Arg::u(e->conv_clock), Arg::u(e->last_clock)})` with `e = sink_->clock_est()` (the values the sink took).
- [ ] **Step 4: Run.** `UT 12 p4mcu_tape_` ends `3 passed, 0 failed, 0 skipped`; `UT 13 p4mcu_rawsend_` still `4 passed` (the handle `serialqueue:0` now enters at identify); `UM 6` passes.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 U.6 identify tape rows".

### Task U.7: The disconnect rows: `DRAIN` and `serialqueue_exit` (A-SET COMPLETE: the controller can merge `s4-mcu` after this task)

**Files:**
- Modify: `host/test/kc/p4/test_mcu_disconnect.cpp`, `host/src/kc/mcu/mcu_model.cpp`

**Interfaces:**
- Consumes: contract 4.5 (the `DRAIN`, `serialqueue_exit` row), 5.2; `hooks.py:570-595` (`install_drain`: the rows only `if sr.serialqueue is not None`, the event before the exit); `TAPE/m01` rows 180-181, `TAPE/c00` rows 386-389; U.4's `sq_live_` and `McuTestAccess`. Needs wrt's `TapeLog` (exchange X4).
- Produces: the two rows in `handle_disconnect`, once per MCU. 4 tests (6 in the file).

- [ ] **Step 1: Write the failing tests** (append; `t` is the virtual clock, `0x1.4000000000000p+2` is 5.0 as in `m01` row 180):
```cpp
namespace { const std::string kDrain = "\"ev\":\"DRAIN\"}", kExit0 = "\"fn\":\"serialqueue_exit\",\"a\":[\"serialqueue:0\"]}", kExit1 = "\"fn\":\"serialqueue_exit\",\"a\":[\"serialqueue:1\"]}";
  size_t mc_drains(McFixture& f) { size_t n = 0; for (const std::string& r : f.tape()) if (r.find("\"ev\":\"DRAIN\"") != std::string::npos) n++; return n; } }
KC_TEST(p4mcu_disconnect_tape_drain_then_exit) {
  McFixture f(kMcMain, true); f.identify(); f.connect(); f.clock.advance(5.0); McuTestAccess::disconnect(f.mcu());
  const auto rows = f.tape(); const size_t n = rows.size(); CHECK(n >= 2); if (n < 2) return;
  KC_CHECK_EQ(mc_body(rows[n - 2]), kDrain); KC_CHECK_EQ(mc_body(rows[n - 1]), kExit0); CHECK(rows[n - 2].find("\"t\":\"0x1.4000000000000p+2\"") != std::string::npos);
}
KC_TEST(p4mcu_disconnect_tape_two_mcus_in_order) {   // TAPE/c00 rows 386-389
  McFixture f(kMcTwo, true, mc_skr2(), mc_skr2()); f.identify(); McuTestAccess::disconnect(f.mcu()); McuTestAccess::disconnect(f.mcu("mcu rpi"));
  const auto rows = f.tape(); const size_t n = rows.size(); CHECK(n >= 4); if (n < 4) return;
  KC_CHECK_EQ(mc_body(rows[n - 4]), kDrain); KC_CHECK_EQ(mc_body(rows[n - 3]), kExit0); KC_CHECK_EQ(mc_body(rows[n - 2]), kDrain); KC_CHECK_EQ(mc_body(rows[n - 1]), kExit1);
}
KC_TEST(p4mcu_disconnect_tape_before_identify_nothing) { McFixture f(kMcMain, true); const size_t n0 = f.tape().size(); McuTestAccess::disconnect(f.mcu()); KC_CHECK_EQ(f.tape().size(), n0); }
KC_TEST(p4mcu_disconnect_tape_twice_once) { McFixture f(kMcMain, true); f.identify(); McuTestAccess::disconnect(f.mcu()); McuTestAccess::disconnect(f.mcu()); KC_CHECK_EQ(mc_drains(f), (size_t)1); }
```
- [ ] **Step 2: Run.** `UT 14 p4mcu_disconnect_` ends `3 passed, 3 failed, 0 skipped` (the two U.4 tests and `before_identify_nothing` pass).
- [ ] **Step 3: Implement** `handle_disconnect` as: `if (sq_live_ && tape enabled) { tape.event("DRAIN"); tape.call("serialqueue_exit", {Arg::h("serialqueue", sink_queue_->raw())}); }` then the U.4 lines `sq_live_ = false; steppersync_.reset();` (the rows come first, as `SerialReader.disconnect` runs before `_steppersync = None`).
- [ ] **Step 4: Run and regress.** `UT 15 p4mcu_` ends `21 passed, 0 failed, 0 skipped` (3 + 2 + 3 + 6 + 4 + 3 of U.1-U.7); `UM 7` passes.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 U.7 disconnect tape rows". **A-set complete here.**

### Task U.8: `McuTrsync::start`, `set_home_end_time`, `stop` (second merge; no toolhead)

**Files:**
- Create: `host/test/kc/p4/test_mcu_trsync_run.cpp`
- Modify: `host/src/kc/mcu/trsync.cpp`, `host/include/ph/kc/mcu_model.h` (private members of `McuTrsync`: `std::shared_ptr<Completion> trigger_completion_;`, `std::optional<int64_t> home_end_clock_;`), `host/test/kc/p3/test_mcu_trsync.cpp` (the three lines pinning `MCU_trsync.*: plan 3`)

**Interfaces:**
- Consumes: contract 4.12 (the `kReason*` constants, the three signatures; `stop` returns `int`), 7.1 (retires `trsync.cpp:55, 57, 59`); `McuStepper::get_oid` (declared by T0.7; mvk's body arrives at HO-M, so the tests use `McStepper`); `chelper::TrDispatch::mcu_setup` (plan 1; the tape rows are wrt's facade); K/mcu.py:106-109, 191-224; F3 3.1 (arithmetic), 0.1; M records of `F3-evidence/ref-probes/f3h1/m.jsonl` i=21-23 (first X homing: clock 45360000, offset 0, expire timeout 0.250); `kMcPt`, `McStepper`, `mc_msg_is` (U.2).
- Produces: the three bodies (`register_response` has no counterpart: it writes no row and no tape); the retired plan 3 shells. 4 tests.

- [ ] **Step 1: Write the failing tests** in `test_mcu_trsync_run.cpp` (the stand-ins of `f3h1`: two oids are taken first, so the trsync is oid 2 on queue 1 and the stepper oid is 0):
```cpp
namespace {
struct TrSetup { McFixture f{kMcMain}; McuModel& m; chelper::TrDispatch trd; McStepper s; McuTrsync t; size_t n0 = 0;
  static McuModel& boot(McFixture& g) { g.identify(); g.mcu().create_oid(); g.mcu().create_oid(); return g.mcu(); }
  TrSetup() : m(boot(f)), s("stepper_x", m, 0), t(m, trd) { t.add_stepper(s); f.connect(); n0 = m.sink().records().size(); } };
}
static_assert(McuTrsync::kReasonEndstopHit == 1 && McuTrsync::kReasonHostRequest == 2 && McuTrsync::kReasonPastEndTime == 3 && McuTrsync::kReasonCommsTimeout == 4, "mcu.py:106-109");
KC_TEST(p4mcu_trsync_start_messages) {   // f3h1 i=21-23; report_ticks 12600000 and expire_ticks 42000000 are F3 3.1's measured values
  TrSetup u; auto c = std::make_shared<Completion>(u.f.reactor); u.t.start(kMcPt, 0.0, c, 0.250);
  const auto& r = u.m.sink().records(); KC_CHECK_EQ(r.size(), u.n0 + 3);
  CHECK(mc_msg_is(u.m, r[u.n0], "trsync_start oid=2 report_clock=45360000 report_ticks=12600000 expire_reason=4", 0, 45360000, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 1], "stepper_stop_on_trigger oid=0 trsync_oid=2", 0, 0, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 2], "trsync_set_timeout oid=2 clock=87360000", 0, 87360000, 1));
}
KC_TEST(p4mcu_trsync_start_report_offset) {   // mcu.py:199: report_clock = clock + int(report_ticks * offset + .5) = 45360000 + 6300000 (derived by hand, not measured: no corpus config has two trsyncs, F3 3.1)
  TrSetup u; auto c = std::make_shared<Completion>(u.f.reactor); u.t.start(kMcPt, 0.5, c, 0.250);
  const auto& r = u.m.sink().records(); KC_CHECK_EQ(r.size(), u.n0 + 3);
  CHECK(mc_msg_is(u.m, r[u.n0], "trsync_start oid=2 report_clock=51660000 report_ticks=12600000 expire_reason=4", 0, 51660000, 1));   // reqclock = report_clock (mcu.py:206-208)
  CHECK(mc_msg_is(u.m, r[u.n0 + 2], "trsync_set_timeout oid=2 clock=87360000", 0, 87360000, 1));
}
KC_TEST(p4mcu_trsync_stop_and_constants) {   // mcu.py:215-219: file mode returns REASON_ENDSTOP_HIT before any query, sending nothing
  TrSetup u; auto c = std::make_shared<Completion>(u.f.reactor); u.t.start(kMcPt, 0.0, c, 0.250); const size_t n = u.m.sink().records().size();
  KC_CHECK_EQ(u.t.stop(), McuTrsync::kReasonEndstopHit); KC_CHECK_EQ(u.m.sink().records().size(), n);
}
KC_TEST(p4mcu_trsync_set_home_end_time_sends_nothing) {   // mcu.py:213-214 only stores a clock
  TrSetup u; u.t.set_home_end_time(1.0); KC_CHECK_EQ(u.m.sink().records().size(), u.n0);
}
```
- [ ] **Step 2: Run.** `UT 16 p4mcu_trsync_` ends `0 passed, 4 failed, 0 skipped` (`MCU_trsync.start: plan 3`).
- [ ] **Step 3: Implement** in `trsync.cpp`, line for line (`pynum::py_int` for `int()`, no fused operation: the build has `-ffp-contract=off`): `start`: store `trigger_completion_`, reset `home_end_clock_`; `clock = mcu_.print_time_to_clock(print_time)`; `expire_ticks = seconds_to_clock(expire_timeout)`; `expire_clock = clock + expire_ticks`; `report_ticks = seconds_to_clock(expire_timeout * .3)`; `report_clock = clock + py_int(double(report_ticks) * report_offset + .5)`; `min_extend_ticks = py_int(double(report_ticks) * .8 + .5)`; `dispatch_.mcu_setup(dispatch_mcu_, clock, expire_clock, expire_ticks, min_extend_ticks)`; then `start_cmd_->send({oid, report_clock, report_ticks, kReasonCommsTimeout}, 0, report_clock)`, one `stepper_stop_cmd_->send({s->get_oid(), oid})` per stepper of this trsync, `set_timeout_cmd_->send({oid, expire_clock}, 0, expire_clock)`. `set_home_end_time`: `home_end_clock_ = mcu_.print_time_to_clock(t)`. `stop`: reset `trigger_completion_`; return `kReasonEndstopHit` when `mcu_.is_fileoutput()`, else `throw NotPortedError("MCU_trsync.stop live branch", 5)`. In `host/test/kc/p3/test_mcu_trsync.cpp` delete the three `KC_CHECK_EQ(trsync_thrown(... MCU_trsync ...: plan 3"))` lines (185-187).
- [ ] **Step 4: Run.** `UT 17 p4mcu_trsync_` ends `4 passed, 0 failed, 0 skipped`; `UM 8` passes.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 U.8 McuTrsync start, set_home_end_time, stop".

### Task U.9: `TriggerDispatch::start`, `wait_end`, `stop` (second merge)

**Files:**
- Modify: `host/test/kc/p4/test_mcu_trsync_run.cpp`, `host/src/kc/mcu/trsync.cpp`, `host/include/ph/kc/mcu_model.h` (private `std::shared_ptr<Completion> trigger_completion_;` of `TriggerDispatch`; `friend class TriggerDispatch;` in `McuModel`), `host/test/kc/p3/test_mcu_trsync.cpp` (the three lines pinning `TriggerDispatch.*: plan 3`)

**Interfaces:**
- Consumes: contract 4.12 (`start` returns the completion, `stop` returns `int`), 7.1 (retires `trsync.cpp:103, 105, 107`); U.8; `Reactor::completion()`, `Completion::complete`, `test`, `wait` (plan 1); K/mcu.py:258-285; F3 0.1.
- Produces: the three bodies (the completion is made by `mcu.printer_.reactor().completion()`, hence the friend). 3 tests.

- [ ] **Step 1: Write the failing tests** (append; same `f3h1` stand-ins: oids 0 and 1 taken, the dispatcher's trsync is oid 2):
```cpp
namespace {
struct TdSetup {   // boot is TrSetup::boot of U.8 (same file, same anonymous namespace): identify, two oids
  McFixture f{kMcMain}; McuModel& m; McStepper s; TriggerDispatch td; size_t n0 = 0;
  TdSetup() : m(TrSetup::boot(f)), s("stepper_x", m, 0), td(m) { td.add_stepper(s); f.connect(); n0 = m.sink().records().size(); } };
}
KC_TEST(p4mcu_dispatch_start_messages_and_completion) {   // mcu.py:258-271: one trsync, so expire timeout 0.250 and report offset 0: the three messages of f3h1 i=21-23
  TdSetup u; KC_CHECK_EQ(u.td.get_oid(), 2); auto c = u.td.start(kMcPt); CHECK(c != nullptr); if (!c) return; CHECK(!c->test());
  const auto& r = u.m.sink().records(); KC_CHECK_EQ(r.size(), u.n0 + 3);
  CHECK(mc_msg_is(u.m, r[u.n0], "trsync_start oid=2 report_clock=45360000 report_ticks=12600000 expire_reason=4", 0, 45360000, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 1], "stepper_stop_on_trigger oid=0 trsync_oid=2", 0, 0, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 2], "trsync_set_timeout oid=2 clock=87360000", 0, 87360000, 1));
}
KC_TEST(p4mcu_dispatch_wait_end_completes) {   // mcu.py:272-277: file mode completes the trigger with true, and the wait returns at once
  TdSetup u; auto c = u.td.start(kMcPt); CHECK(c != nullptr); if (!c) return; u.td.wait_end(1.0);
  CHECK(c->test()); CHECK(std::get<bool>(c->wait()));
}
KC_TEST(p4mcu_dispatch_stop_returns_endstop_hit) {   // mcu.py:278-285: res[0] when no result is a communication timeout
  TdSetup u; u.td.start(kMcPt); const size_t n = u.m.sink().records().size(); KC_CHECK_EQ(u.td.stop(), McuTrsync::kReasonEndstopHit); KC_CHECK_EQ(u.m.sink().records().size(), n);
}
```
- [ ] **Step 2: Run.** `UT 18 p4mcu_dispatch_` ends `0 passed, 3 failed, 0 skipped` (`TriggerDispatch.start: plan 3`).
- [ ] **Step 3: Implement** in `trsync.cpp`: `start`: `trigger_completion_ = mcu.printer_.reactor().completion()` (`mcu` = `trsyncs_.front()->get_mcu()`); `expire_timeout` 0.250 when one trsync, else 0.025; per trsync `i` call `start(print_time, double(i) / double(size), trigger_completion_, expire_timeout)`; then `trdispatch_.start(McuTrsync::kReasonHostRequest)`; return the completion. `wait_end`: `trsyncs_.front()->set_home_end_time(t)`; file mode: `trigger_completion_->complete(Value(true))`, else `throw NotPortedError("TriggerDispatch.wait_end live branch", 5)`; then `trigger_completion_->wait()`. `stop`: `trdispatch_.stop()`, then every trsync's `stop()` (all of them), the first result `>= kReasonCommsTimeout` wins, else the first. In `host/test/kc/p3/test_mcu_trsync.cpp` delete the three `KC_CHECK_EQ(trsync_thrown(... TriggerDispatch ...: plan 3"))` lines (180-182).
- [ ] **Step 4: Run.** `UT 19 p4mcu_trsync_` `4 passed` and `UT 20 p4mcu_dispatch_` `3 passed, 0 failed, 0 skipped`; `UM 9` passes.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 U.9 TriggerDispatch start, wait_end, stop".

### Task U.10: `McuEndstop::home_start`, `home_wait`, `query_endstop` (second merge)

**Files:**
- Create: `host/test/kc/p4/test_mcu_endstop_run.cpp`
- Modify: `host/src/kc/mcu/endstop.cpp`, `host/include/ph/kc/mcu_model.h` (private `int invert_;`, `int64_t rest_ticks_ = 0;` if T0.7 left them out), `host/test/kc/p3/test_mcu_endstop.cpp` (the three lines pinning `MCU_endstop.*: plan 3`, lines 115-117)

**Interfaces:**
- Consumes: contract 4.12 (`EndstopObject`, `as_endstop()`, the three overrides), 7.1 (retires `endstop.cpp:37, 39, 41`), D9 (`CommandError`); U.8, U.9; K/mcu.py:287-353; F3 3.1 (`home_wait`, `query_endstop`, 0.1); M records `F3-evidence/ref-probes/f3h1/m.jsonl` i=21-24 (the four messages of the first X homing) and i=158 (the stop message).
- Produces: the three bodies; `invert_(params.p.invert)` in the constructor; the retired plan 3 shells. 4 tests.

- [ ] **Step 1: Write the failing tests** in `test_mcu_endstop_run.cpp` (stand-in oid 0 for the stepper, so the endstop is oid 1 and its trsync oid 2 on queue 1, as `f3h1`; `home_start(kMcPt, 0.000015, 4, 0.00025, true)` has clock 45360000, sample_ticks 2520, rest_ticks 42000):
```cpp
namespace {
struct EpSetup { McFixture f; McuModel& m; std::shared_ptr<PinObject> pin; McStepper s; EndstopObject* e = nullptr; size_t n0 = 0;
  static McuModel& boot(McFixture& g) { g.identify(); g.mcu().create_oid(); return g.mcu(); }
  explicit EpSetup(const char* desc = "^PE4", bool tape = false) : f(kMcMain, tape), m(boot(f)), pin(f.printer->pins().setup_pin("endstop", desc)), s("stepper_x", m, 0) {
    e = pin->as_endstop(); if (e) e->add_stepper(s); f.connect(); n0 = m.sink().records().size(); } };
}
KC_TEST(p4mcu_endstop_home_start_messages) {   // f3h1 i=21-24 (T#809-814 of w1 has the same order)
  EpSetup u; CHECK(u.e != nullptr); if (!u.e) return; auto c = u.e->home_start(kMcPt, 0.000015, 4, 0.00025, true); CHECK(c != nullptr);
  const auto& r = u.m.sink().records(); KC_CHECK_EQ(r.size(), u.n0 + 4);
  CHECK(mc_msg_is(u.m, r[u.n0], "trsync_start oid=2 report_clock=45360000 report_ticks=12600000 expire_reason=4", 0, 45360000, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 1], "stepper_stop_on_trigger oid=0 trsync_oid=2", 0, 0, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 2], "trsync_set_timeout oid=2 clock=87360000", 0, 87360000, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 3], "endstop_home oid=1 clock=45360000 sample_ticks=2520 sample_count=4 rest_ticks=42000 pin_value=1 trsync_oid=2 trigger_reason=1", 0, 45360000, 1));
}
KC_TEST(p4mcu_endstop_home_start_pin_value_inverted) {   // mcu.py:328 triggered ^ invert: an inverted pin gives 0 (derived from the source: F3 3.1 says a "!" pin is not exercised by any reference)
  EpSetup u("^!PE4"); CHECK(u.e != nullptr); if (!u.e) return; u.e->home_start(kMcPt, 0.000015, 4, 0.00025, true);
  const auto& r = u.m.sink().records(); KC_CHECK_EQ(r.size(), u.n0 + 4);
  CHECK(mc_msg_is(u.m, r[u.n0 + 3], "endstop_home oid=1 clock=45360000 sample_ticks=2520 sample_count=4 rest_ticks=42000 pin_value=0 trsync_oid=2 trigger_reason=1", 0, 45360000, 1));
}
KC_TEST(p4mcu_endstop_home_wait_message_and_result) {   // f3h1 i=158: the all-zero stop message on the trsync queue; file mode returns home_end_time (mcu.py:343-344)
  EpSetup u; CHECK(u.e != nullptr); if (!u.e) return; auto c = u.e->home_start(kMcPt, 0.000015, 4, 0.00025, true); const size_t n = u.m.sink().records().size();
  const double res = u.e->home_wait(123.456); KC_CHECK_BITS_EQ(res, 123.456); CHECK(c->test());
  const auto& r = u.m.sink().records(); KC_CHECK_EQ(r.size(), n + 1);
  CHECK(mc_msg_is(u.m, r[n], "endstop_home oid=1 clock=0 sample_ticks=0 sample_count=0 rest_ticks=0 pin_value=0 trsync_oid=0 trigger_reason=0", 0, 0, 1));
  auto c2 = u.e->home_start(kMcPt, 0.000015, 4, 0.00025, true); CHECK(c2 != c); CHECK(!c2->test());   // mcu.py:261: a new completion per start
}
KC_TEST(p4mcu_endstop_query_file_mode) {   // mcu.py:348-353: the clock is computed, file mode returns the int 0 and sends nothing (F3 0.10)
  EpSetup u; CHECK(u.e != nullptr); if (!u.e) return; static_assert(std::is_same_v<decltype(u.e->query_endstop(0.)), int>, "ints, not bools");
  KC_CHECK_EQ(u.e->query_endstop(1.0), 0); KC_CHECK_EQ(u.m.sink().records().size(), u.n0);
}
```
- [ ] **Step 2: Run.** `UT 21 p4mcu_endstop_` ends `0 passed, 4 failed, 0 skipped` (`MCU_endstop.home_start: plan 3`; if the pin parser refuses `^!PE4`, write `!^PE4` for the second test only).
- [ ] **Step 3: Implement** in `endstop.cpp`, line for line: `home_start`: `clock = print_time_to_clock(print_time)`; `rest_ticks = print_time_to_clock(print_time + rest_time) - clock`; store `rest_ticks_`; `completion = dispatch_->start(print_time)`; `home_cmd_->send({oid_, clock, seconds_to_clock(sample_time), sample_count, rest_ticks, (triggered ? 1 : 0) ^ invert_, dispatch_->get_oid(), McuTrsync::kReasonEndstopHit}, 0, clock)`; return `completion`. `home_wait`: `dispatch_->wait_end(t)`; `home_cmd_->send({oid_, 0, 0, 0, 0, 0, 0, 0})`; `res = dispatch_->stop()`; `res >= kReasonCommsTimeout` throws `CommandError("Communication timeout during homing")`; `res != kReasonEndstopHit` returns `0.`; file mode returns `home_end_time`, else `throw NotPortedError("MCU_endstop.home_wait live branch", 5)`. `query_endstop`: compute `print_time_to_clock(print_time)`, file mode returns `0`, else `throw NotPortedError("MCU_endstop.query_endstop live branch", 5)`. In `host/test/kc/p3/test_mcu_endstop.cpp` delete the three `KC_CHECK_EQ(endstop_thrown(... MCU_endstop ...: plan 3"))` lines.
- [ ] **Step 4: Run.** `UT 22 p4mcu_endstop_` ends `4 passed, 0 failed, 0 skipped`; `UM 10` passes.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 U.10 McuEndstop home_start, home_wait, query_endstop".

### Task U.11: The tape rows of one homing move (second merge; needs wrt's facade in the tree)

**Files:**
- Modify: `host/test/kc/p4/test_mcu_endstop_run.cpp` (no source file: a red result here is a defect of U.8-U.10 or of wrt's facade, to be reported to the controller)

**Interfaces:**
- Consumes: U.10's `EpSetup(desc, tape = true)`; wrt's facade rows `trdispatch_mcu_setup`, `trdispatch_start`, `trdispatch_stop` (W.7) and `TapeLog` (W.3, W.4); F3 2.3 steps h and k (`REF/w1` T#809-814 and T#1950-1951); `TAPE/w1` rows 809, 813, 1951 (`["trdispatch_mcu:1",227640000,269640000,42000000,10080000]`, `["trdispatch:1",2]`, `["trdispatch:1"]`: the handle numbers are those of `w1`; in this fixture the endstop's dispatcher is the first of each kind, so `:0`, and the clock is the one of U.10).
- Produces: one test. 1 test.

- [ ] **Step 1: Write the failing test** (append):
```cpp
KC_TEST(p4mcu_endstop_homing_tape_row_order) {
  EpSetup u("^PE4", true); CHECK(u.e != nullptr); if (!u.e) return; const size_t t0 = u.f.tape().size();
  u.e->home_start(kMcPt, 0.000015, 4, 0.00025, true); u.e->home_wait(2.0);
  const auto rows = u.f.tape(); KC_CHECK_EQ(rows.size(), t0 + 8); if (rows.size() != t0 + 8) return;
  const std::string send = "\"fn\":\"serialqueue_send\"";
  KC_CHECK_EQ(mc_body(rows[t0]), std::string("\"fn\":\"trdispatch_mcu_setup\",\"a\":[\"trdispatch_mcu:0\",45360000,87360000,42000000,10080000]}"));
  for (size_t i : {t0 + 1, t0 + 2, t0 + 3, t0 + 5, t0 + 6}) CHECK(rows[i].find(send) != std::string::npos);
  KC_CHECK_EQ(mc_body(rows[t0 + 4]), std::string("\"fn\":\"trdispatch_start\",\"a\":[\"trdispatch:0\",2]}"));
  KC_CHECK_EQ(mc_body(rows[t0 + 7]), std::string("\"fn\":\"trdispatch_stop\",\"a\":[\"trdispatch:0\"]}"));
}
```
- [ ] **Step 2: Run.** `UT 23 p4mcu_endstop_homing` ends `1 passed, 0 failed, 0 skipped` at once (the test is a characterization of U.8-U.10 plus W.6/W.7: X4 is merged before U.5, so the branch always holds wrt's facade rows, and a red result is a defect of those, to be reported to the controller). It fails with `0 passed, 1 failed` only on a tree without X4.
- [ ] **Step 3: Implement.** Nothing in this track: with W.3-W.7 in the tree the order follows from U.8-U.10 (start: `mcu_setup`, three sends, `trdispatch_start`, the `endstop_home` send; wait: the stop send, then `trdispatch_stop`).
- [ ] **Step 4: Run.** `UT 24 p4mcu_endstop_` ends `5 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** (after the guard), subject "kc: plan 3 U.11 homing tape row order test".

### Task U.12: Merge-readiness check and the as-built note

**Files:**
- Create: `docs/dev/kc-as-built-p4-mcu.md`

**Interfaces:**
- Consumes: contract 2.1 (last paragraph), 8.4, 7.1 (shell bookkeeping), 10.2; T0.1's baseline counts in `docs/dev/kc-as-built-p4-base.md`.
- Produces: the note; the verdict lines below.

- [ ] **Step 1: The units.** `JW JT --name s2-p4-mcu-final --target kc_t0_tests --target kc_p2_tests --target kc_p3_tests --target kc_p4_tests --run 'for e in kc_t0_tests kc_p2_tests kc_p3_tests kc_p4_tests; do echo "== $e"; ./$e | tail -n 1; done; ./kc_p4_tests p4mcu_ | tail -n 1; ./kc_p4_tests --list | grep -c ^p4mcu_; ./kc_p4_tests --list | grep -vc ^p4mcu_'`: the three counts equal T0.1's (`6`, `67` and `337` passed, 0 failed, 0 skipped); `kc_p4_tests` ends `<33 + t> passed, 0 failed, 0 skipped` with t the last number printed (the listed names that are not this track's: the two `p4t0_` names and the A-set tests that HO-A put in the branch); the `p4mcu_` filter prints `33 passed, 0 failed, 0 skipped` and the list count is `33` (3 dict, 2 status, 3 digital, 6 disconnect, 4 rawsend, 3 tape, 4 trsync, 3 dispatch, 5 endstop). Then `JV JT --name s2-p4-mcu-ut --target kc_p1_tests --run './kc_p1_tests | tail -n 1'` ends `132 passed, 0 failed, 0 skipped` (T0.1's 131 plus T0.3's PR9 test): `kc_p1_tests` needs `/shared` for its two W1 replay tests, so its whole-executable count runs on `jogelab-vm`, never on jogewindows.
- [ ] **Step 2: Sanitizers.** `JW JT --name s2-p4-mcu-san --target kc_p4_tests --run 'cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo "asan-init kc_p4_tests $(nm kc_p4_tests | grep -c __asan_init)" && ./kc_p4_tests p4mcu_ 2>&1 | tail -n 3'`: `asan-init kc_p4_tests` above 0, last line `33 passed, 0 failed, 0 skipped`, no `AddressSanitizer` or `runtime error:` line.
- [ ] **Step 3: The config phase is unchanged** (this track edits the identify handler, the connect path and the `McuEndstop` constructor): `KG G4 --only 4,5,6,11` prints no `[FAIL` and every stage ends in an `[ok]` line (stage 4 rebuilds the private homes that stage 5 reads under this prefix; the tape is off in config mode, so no row appears).
- [ ] **Step 4: Guard and branch gate.** `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok`; `git diff $(git merge-base HEAD stage2-core) HEAD -- host/src host/include | command grep -c "^+.*dynamic_cast"` prints `0` (this track adds no cast and lowers no ratchet); `command grep -rn "NotPortedError(" host/src/kc/mcu | wc -l` prints `14` (was 21: plan 3 9 to 0, plan 4 6 to 4, plan 5 6 to 10). `KG G5 --branch` on the clean committed tree: with the base's stub `g5.sh` every stage except `paths` and `old` (the shared stages, which print their own `[ok]` lines) prints `g5 <stage> partial (needs the gate track) [ok]` and the last line starts `GATE G5: PASS (partial:`; with the gate track's `g5.sh` in the history `inputs`, `build`, `pi`, `paths`, `old` end `[ok]`, stage 3 prints `g5 unit p4mcu: 33 passed, 0 failed, 0 skipped [ok]` and `g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]` (the other groups print `needs <token>` on a branch whatever the history holds); HO-A is in the branch, so `ckpt` runs in full and prints `g5 ckpt: m21 ran, end=eof_restart, t=<n> rows [ok]` and `g5 ckpt: m21 tape and M classes equal [ok]`; `run`, `compare`, `fuzz`, `sanitizers` print `needs HO-B`, and the last line is `GATE G5: PASS (partial: ...)`. This track's integration verdicts are the controller's: the tape rows of `m21` at the HO-A checkpoint (`g5 ckpt`), the D class and T classes of `m01`-`m40` and `h01`-`h06` at HO-B and HO-C.
- [ ] **Step 5: Write `docs/dev/kc-as-built-p4-mcu.md`**: frozen interfaces (the bodies of U.1-U.10 with their Python lines; private `status_ready_`, `sq_live_`, `last_clock_`, `invert_`, `rest_ticks_`, `trigger_completion_`, `home_end_clock_`; `friend struct McuTestAccess` and `friend class TriggerDispatch` in `mcu_model.h`; `mcu_testenv.h`); measured numbers (the counts of steps 1-4 and the NotPortedError recount); retired and added shells (the 9 plan 3 sites, `set_digital`, `MCU._disconnect`; the four plan 5 live-branch sites `MCU_trsync.stop`, `TriggerDispatch.wait_end`, `MCU_endstop.home_wait`, `MCU_endstop.query_endstop`; the plan 2 test lines removed: 3 + 3 + 3 + 1, and the comment of `test_mcu_model.cpp`); deviations (`k` of the serialqueue descriptor is the MCU's index in `recorders().mcus`; `serialqueue_set_clock_est` takes its values from `RecordingSink::clock_est()`; `typed_constants` cannot tell `4095.0` from `4095`, none occurs; `McuTestAccess` is the one test helper outside an anonymous namespace; the live branches are shells, not silent omissions; `McFixture`, `McStepper` and the constants of `mcu_testenv.h` are a copy of plan 2's `McuFixture` and doubles, the duplication that contract 3.5 and Changes 29 mandate: reviewers do not raise it, and it is an open item of M.2's index); UNVERIFIED carried forward (the multi-trsync path `TRSYNC_TIMEOUT` 0.025 and the report offsets of more than one trsync, the `!` endstop pin value, and the live branches have no reference; the row order of the config phase on the mcu side is checked only by the HO-A checkpoint).
- [ ] **Step 6: Commit, then rerun only the `paths` stage.** Commit the note (`git add docs/dev/kc-as-built-p4-mcu.md`), subject "kc: plan 3 U.12 mcu as-built note"; `KG G5 --branch --only 10` prints the `paths` lines `[ok]`, no `[FAIL`, and ends `gate: stages 10 done (partial run, no verdict)`. **After this task is reviewed and committed the controller can merge the second part of `mcu` (before HO-B; it needs HO-A and, for U.11, the exchange X4 already in the branch).**
