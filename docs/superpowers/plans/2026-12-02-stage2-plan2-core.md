# Stage 2 Plan 2, core track (Printer, registry, events, config, writers, start sequence, kc_run)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the Klipper-shaped core of ph_kc: `Printer`, the module registry and event bus, `Config` and `configfile`, the chip registry, the E, K, settings and objects writers, the start sequence and the `kc_run` CLI.

**Architecture:** The core implements headers 4.1-4.14 of the contract behind the base skeleton; milestone A (C.1-C.8) is HO-1, milestone B (C.9-C.14) is HO-3; every row a unit writes goes through the core's writers so that its output is byte-compatible with `hooks.py`.

**Tech Stack:** C++17 and C (CMake, Ninja, g++ 15 on Alpine musl and glibc x86-64), the in-repo test registry `kc_p3_tests`, POSIX sh and bash gate scripts, Slurm on the jogelab cluster

**Spec:** `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/specs/2026-12-02-stage2-klippy-core-design.md`

**Contract:** `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/plans/2026-12-02-stage2-plan2-contract.md` (binding: read the sections each task names; its last section amends older text)

**Overview:** `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/plans/2026-12-02-stage2-plan2-overview.md` (its Review Focus and Execution order bind every task here)

## Global Constraints

- Reference: unmodified Rat-OS/klipper commit `2817b348e23c779b68ae5f27f2b9b9af8cfcf0da` (2817b348), CPython 3.12.3, glibc 2.39. Starting point: branch `stage2-core` at `372ceb8` (plan 1 built: G0-G3 and GCH PASS). Guard base commit: `fb5598c915cec2201e7def9e8326fbfbd927e60f`, stored in `host/tools/kc_base_commit`; guards diff against it, never against `git merge-base`.
- Pass rule (spec 5.1): per class, payload bytes and `minclock`/`reqclock` equal and exact order within each class; classes C, S, T[n], D[oid], X[oid]; no cross-queue order claimed; allow-list empty on the main MCU (channel K only, at most 5 entries, each with `removed_by`).
- G4 compares the config phase of each scenario (contract D1): M class C and M2 in full, `settings.jsonl`, `objects.jsonl`, E up to and including the `config_end` row, the K rows before it, `startable()` true; 32 scenarios (`c00`-`c04`, `m01`-`m20`, `w1` and its six variants). Nothing after the first timer callback or G-code line is compared.
- Reference facts G4 depends on: `allocate_oids count=29`; C class 45 lines (the 40 config lines plus the 5 init `queue_digital_out`; 3 of the 45 are `query_analog_in`); `finalize_config crc=942140474`; the `[mcu rpi]` stream is exactly `allocate_oids count=0` and `finalize_config crc=3912464276` (M2, two lines); owner thermistor pairs of `query_analog_in`: `c00` oid 18 (12005, 32303) and oid 26 (652, 32332), `m01` oid 13 (1290, 32303).
- Facts the contract pins for the new artifacts: `c00` has 904 `settings.jsonl` lines and 278 `objects.jsonl` lines (278 registry entries at ready), `m01` (`bare1.kcfg`) has 98 settings entries, 36 `load_object` rows, 16 oids and 21 class-C lines; the K count `k` of `config_end` is expected to be 1 on every scenario (UNVERIFIED until T0.6 prints it); E row numbers quoted in the contract are those of the pre-re-key tape and move at T0.6, so a test or a review pins a row by `(ev, name or owner)`, never by index.
- Numeric flags on every kc target: `-O2 -ffp-contract=off -fno-fast-math`; never `-ffast-math`, `-mfma`, `-march=native`, `-flto` (except the `KC_CHELPER_LTO` twin build); no x87, no `long double`, no `float` in `ph::kc`.
- CLUSTER ONLY. The owner: "always use the cluster for this kind of work. thats why i put it together". Every compile, test, reference run, Python run and batch job runs on the jogelab cluster over all capable nodes, never on the 2-core laptop: C++ through `host/tools/jogelab-test.sh` (the gates use `kc_jt`), Klipper and `kc_ref` through `host/tools/kc_ref/kc_noble.sh` (and `host/tools/kc_ref/kc_ref_all.sh`), single Python jobs through `/home/joseph/klipper-esp32-full/tools/jogelab-py.sh`, line-per-item batches through `/home/joseph/klipper-esp32-full/tools/jogelab-shard.sh`; `kc_run` runs only on `jogelab-vm`.
- The laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash` self-tests that compile nothing (`test_gate.sh`, `test_check_paths.sh`, `test_paths_lint.sh`, `bash -n`, `sh -n`) and text filters (`grep`, `sed`, `awk`, `cmp`, `diff`, `sort`, `comm`, `wc`, `sha256sum`, `tr`, `cut`); never `python` (not even a bare `python3`), `cmake`, `ninja`, `gcc`, `g++` or a test executable. In shells write `command grep` (grep is aliased to ugrep).
- Every task step that compiles or runs something names its cluster tool and its job name; job names start with the track prefix `s2-p3-<track>-` (`base`, `core`, `mcu`, `motion`, `io`, `misc`, `gate`; the merged tree uses `s2-m-`). A run string passed to `jogelab-test.sh --run` or `kc_jt` holds no single quote (use double quotes inside).
- Secrets: never open, read, grep or print `firmware/esp32s3/main/wifi_secrets.h`, the Wi-Fi lines of `settings.c`, or anything under `/mnt/nas/klipper-esp32-backup-20261126/`; no task touches them.
- No download is planned and none may be added; any step that fetches something would be marked **Download: needs the owner's yes before running.**
- Never push. Commits are local only, on the track's own branch; `ratos-on-esp` is never touched; only the controller creates branches and worktrees and performs merges and hand-offs. No flashing; never open `/dev/ttyACM0`.
- RatOS config or macro text, and anything generated from it, is never committed or quoted (manifests only); contract rule 4 (marker words `gcode_macro RatOS`, `RATOS_`, `PRIME_BLOB` built from adjacent literals when a string needs one), rule 6 (guard words in kc code and comments) and rule 7 (privacy: no personal name other than "the owner", no LAN address, no Wi-Fi name, no e-mail address) hold for every committed file and every code text in this plan.
- Exit code 77 (a skipped test) counts as a failure in every gate and every task step; a stale reference is a FAIL, never a skip; a stage that prints no `[ok]` line fails.
- Gate verdicts are taken on a clean committed tree (the shared stage `paths` fails on any uncommitted change and reads HEAD); after a docs-only commit rerun only the `paths` stage of the gate.
- Test names obey contract D36 and §3.9: `<track>_<unit>_<behaviour>` with the track token (`core_ mcu_ motion_ io_ misc_`; base tests use `core_`) exactly once, at position 0; every helper of a file under `host/test/kc/p3/` sits in an anonymous namespace; a test passes only with `<n> passed, 0 failed, 0 skipped`, n > 0.
- Interfaces and files: every name, path, signature, CLI flag, output line and exit code of the contract copy is binding; a task that must change one stops and reports it to the controller; no two tracks edit one file (contract §3); the contract's last section amends older text.
- Style of new files: new C and C++ sources and headers start with `// SPDX-License-Identifier: GPL-3.0-only`; shell and cmake files carry it as a `#` comment on the second line (the first after a shebang) or the first line; `kc_path_exceptions.txt`, JSON and text data files carry none; `#pragma once` in headers, namespace `ph::kc`, builds under `-Wall -Wextra -Werror`, ESP-portable except where the contract says "PC only".
- Constructors: handler bodies that run inside the config phase are real; every method that runs after the cut is a shell that throws `NotPortedError("<Class.method>: plan <n>")` (contract D2).
- Commits: `git commit -m "<subject>" -m "<the session's Co-Authored-By trailer>"` (the trailer the implementing session's own attribution instruction gives; do not copy a model name from this plan).

## Track core

Branch `s3-core` in `/home/joseph/klipper-esp32-full/wt-s3-core` (contract §2.1), forked at HO-0 from `stage2-core` (the base merged: skeleton, re-keyed references, `p3_testenv.h`, the A1/A2/A7 edits, `VirtualPoller::set_limit`). Tasks C.1 to C.8 are milestone A: errors and `PyVal` helpers, the E and K writers, registry, events, `Config`, `ChipRegistry`, `Printer` (construction, registry, events, timers, state), `GCodeDispatch`, `ConfigFileObject` (getters and tracker). **After C.8 is reviewed and committed the controller checks the `core_` unit run and the guard, then performs HO-1 to mcu, motion, io and misc (the branch stages 2 and 3 are a check when HO-G is in the branch, never a wait).** Tasks C.9 to C.14 are milestone B: `BoardPins`, the settings and objects writers with `check_unused_options`, the start sequence (success path, then the failure branches), `run_config_phase` with `FixedHostEnv`, and `kc_run`. **After C.14 the controller performs HO-3.** C.15 is PV3 (reactor edges); C.16 is the merge-readiness check.
The track waits for no other constructor track. It needs HO-0 from the start and HO-G (`g4.sh` stage code) merged into the branch before C.16 (the gate run); C.1 to C.15 run only `kc_p3_tests` and `kc_run` jobs. Its tests build every table row themselves (D24) and never need `mcu`, `motion`, `io` or `misc` code. The gate that closes it is the `core` row of contract §2.1 (`kc_gate.sh G4 --track p3 --branch`, stages 1, 2, 3 (group `core`), 4, 9 (unit part), 10, 11 `[ok]`, the rest partial).

Track conventions (every task). Every command typed on the laptop says `command grep` (grep is aliased to ugrep; plain `grep` appears only inside script texts and cluster run strings). Cluster jobs only; the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash` self-tests that compile nothing and text filters (`grep`, `sed`, `awk`, `cmp`, `diff`, `sort`, `comm`, `tr`, `wc`, `sha256sum`); never python, cmake, ninja, a compiler or a test executable on the laptop. Run from `/home/joseph/klipper-esp32-full/wt-s3-core`. Textual shorthands (write the expansion literally, with any `VAR=value` prefix in front): `JT` = `host/tools/jogelab-test.sh`; `KN` = `host/tools/kc_ref/kc_noble.sh`; `KG` = `GATE_PREFIX=s2-p3-core- bash host/tools/kc_gate.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000` (musl: every unit run); `JV` = `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000` (glibc, sees `/shared`: every `kc_run` run); `UT <n> <filter>` = `JW JT --name s2-p3-core-c<n> --target kc_p3_tests --run './kc_p3_tests <filter>'` (contract §2.4; the job name is `s2-p3-core-c` plus the task number, a rerun reuses it). A unit run passes when its last line is `<k> passed, 0 failed, 0 skipped` with k the number of tests the task names (the registry filter is a substring match, so every name below holds `core_` once, at position 0; exit 77 is a failure). A failing first run is a build that stops with `undefined reference to <the symbol of the task>` unless the step says otherwise. Every test file keeps its helpers in an anonymous namespace (contract §3.9) and begins with `what_of(f)` (the `what()` of the `std::exception` that `f` throws, `""` when none) where it checks error texts; `evs(rows)` reduces each E line to `<ev>|<a>|<b>` with `a` the first present of `name event cmd op msg k` and `b` the value of `owner` or `by` (empty when absent or null); `delta(tp, n0)` is `tp.e_rows()` from index `n0`. `tp.e_rows()`, `tp.k_rows()`, `delta`, `EventLog::lines()`, `KLog::lines()` and `EventBus::owners()` return vectors by value, and `KC_CHECK_EQ` binds its first argument with `auto&&`: never index or call `back()` on such a vector inside `KC_CHECK_EQ` (the reference points into a vector destroyed at the end of the statement, and the ASan unit run of G4 stage 9 reports heap-use-after-free); bind it first (`auto r = tp.e_rows();`) or copy the element (`std::string(tp.e_rows()[0])`). Rows of `TestPrinter` before a task adds units are only those of the units already built, so a test records `n0 = tp.e_rows().size()` and asserts the rows after it. Contract rules 4, 6 and 7 hold for every code text (no marker word, no rule-6 word in `host/include/ph/kc` or `host/src/kc`, `"flo" "at"` where a type name is needed, no `catch (...)`; no personal name or LAN address). A `JT --run` string is wrapped in single quotes on the laptop and holds no single quote itself (`jogelab-test.sh` quotes it remotely; inner quotes are double). Commits: `git commit -m "<subject>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed; subjects start `kc: C.<n>`.

### Task C.1: Errors, `PyVal` helpers, the core CMake check

**Files:**
- Create: `host/src/kc/printer/errors.cpp`, `host/src/kc/printer/pyval.cpp`, `host/test/kc/p3/test_core_errors.cpp`
- Modify: `host/cmake/kc/p3_core.cmake` (only a line of the §3.1 rows `ph_kc_core` and `ph_kc_runpc` that the base left out)

**Interfaces:**
- Consumes: contract §4.1 (`errors.h`, `translate_errors` is a header template), §4.2 (`pyval.h`), D11, D16; `ph::gc::CommandError(const std::string&)`, `ph::cfg::ConfigError`, `ph::cfg::PinError`, `ph::gc::ConfigError`, `FiberKilled` (`fiber.h`).
- Produces: out-of-line `EnumerationError::EnumerationError(std::string, std::string, std::string)`, `DripModeEndSignal::DripModeEndSignal()`, `NotPortedError::NotPortedError(const std::string&, int)`; `as_real`, `as_int`, `as_bool`, `as_str`, `as_list`, `type_tag`.

- [ ] **Step 1: Write the failing tests** (4) in `test_core_errors.cpp`:
```cpp
KC_TEST(core_errors_hierarchy_and_texts) {   // contract 4.1 class split; texts of F2c webhooks and msgproto
  try { throw WebRequestError("Path already registered to an endpoint"); } catch (const CommandError& e) { KC_CHECK_EQ(std::string(e.what()), "Path already registered to an endpoint"); }
  EnumerationError ee("Unknown value 'PZ9' in enumeration 'pin'", "pin", "PZ9"); CHECK(dynamic_cast<ProtocolError*>(&ee) && ee.enum_name == "pin" && ee.enum_value == "PZ9");
  KC_CHECK_EQ(what_of([] { throw DripModeEndSignal(); }), std::string());   // Python str(DripModeEndSignal()) is empty
  McuError me("m"); StepperError se("s"); CHECK(dynamic_cast<const KcError*>(&me) && dynamic_cast<const KcError*>(&se) && !dynamic_cast<const ConfigError*>(&me));   // the classes of 4.1 are siblings under KcError
}
KC_TEST(core_errors_not_ported_text) { NotPortedError e("PrinterFan._apply_speed", 4); KC_CHECK_EQ(std::string(e.what()), "PrinterFan._apply_speed: plan 4"); KC_CHECK_EQ(e.site, std::string("PrinterFan._apply_speed")); KC_CHECK_EQ(e.plan, 4); }
KC_TEST(core_errors_translate_library_types) {   // contract 4.1 boundary
  KC_CHECK_EQ(what_of([] { translate_errors([] { throw ph::cfg::ConfigError("Option 'x' in section 's' must be specified"); }); }), std::string("Option 'x' in section 's' must be specified"));
  auto kind = [](const std::function<void()>& thrower) -> std::string {   // the kc class that arrives, by dynamic type
    try { translate_errors(thrower); } catch (const ConfigError&) { return "config"; } catch (const PinError&) { return "pin"; } catch (const CommandError& e) { return std::string("command:") + e.what(); }
    catch (const FiberKilled&) { return "killed"; } catch (const std::runtime_error& e) { return std::string("runtime:") + e.what(); } return "none"; };
  KC_CHECK_EQ(kind([] { throw ph::cfg::ConfigError("a"); }), std::string("config")); KC_CHECK_EQ(kind([] { throw ph::cfg::PinError("b"); }), std::string("pin")); KC_CHECK_EQ(kind([] { throw ph::gc::ConfigError("c"); }), std::string("config"));
  KC_CHECK_EQ(kind([] { throw ph::gc::CommandError("d"); }), std::string("command:d"));   // the text is .text() of the library type
  KC_CHECK_EQ(kind([] { throw std::runtime_error("r"); }), std::string("runtime:r")); KC_CHECK_EQ(kind([] { throw FiberKilled{}; }), std::string("killed")); KC_CHECK_EQ(kind([] {}), std::string("none"));   // everything else passes unchanged
}
KC_TEST(core_pyval_helpers_read_own_payload) {   // contract 4.2; F3 0 item 13
  KC_CHECK_BITS_EQ(as_real(PyVal::integer(3)), 3.0); KC_CHECK_BITS_EQ(as_real(PyVal::boolean(true)), 1.0); KC_CHECK_EQ(as_int(PyVal::boolean(true)), (int64_t)1);
  PyVal f = PyVal::real(2.5); f.i = 7; KC_CHECK_EQ(what_of([&] { as_int(f); }), std::string("not an integer"));   // an unused payload field is never read
  KC_CHECK_EQ(what_of([] { as_real(PyVal::str("x")); }), std::string("not a number")); CHECK(!as_bool(PyVal::integer(0))); CHECK(as_bool(PyVal::integer(2)));
  KC_CHECK_EQ(what_of([] { as_bool(PyVal::str("x")); }).empty(), false); KC_CHECK_EQ(as_str(PyVal::str("a")), std::string("a")); KC_CHECK_EQ(as_list(PyVal::tuple({PyVal::integer(1)})).size(), (size_t)1);
  KC_CHECK_EQ(type_tag(PyVal::none()), std::string("none")); KC_CHECK_EQ(type_tag(PyVal::boolean(false)), std::string("bool")); KC_CHECK_EQ(type_tag(PyVal::integer(1)), std::string("int"));
  KC_CHECK_EQ(type_tag(PyVal::str("")), std::string("str")); KC_CHECK_EQ(type_tag(PyVal::tuple({})), std::string("tuple")); KC_CHECK_EQ(type_tag(PyVal::real(1.0)), std::string("flo") + "at");
}
```
- [ ] **Step 2: Run to see it fail.** `UT 1 core_errors_` and `UT 1 core_pyval_` fail to link (`undefined reference to ph::kc::NotPortedError::NotPortedError`).
- [ ] **Step 3: Implement** the three constructors in `errors.cpp` (`NotPortedError` what = `site + ": plan " + std::to_string(plan)`; `DripModeEndSignal` passes an empty text to `KcError`) and the six helpers in `pyval.cpp` with the throw texts of contract §4.2 (`KcError("not a number")`, `KcError("not an integer")`; `as_bool`, `as_str`, `as_list` throw `KcError` with their own text). Open `host/cmake/kc/p3_core.cmake`: `command grep -n GLOB host/cmake/kc/p3_core.cmake` must show globs with `CONFIGURE_DEPENDS` over `src/kc/printer/*.cpp` (minus `factories.cpp`, `labels.cpp`), `src/kc/chan/*.cpp` for `ph_kc_core` and `src/kc/run/run.cpp`, `fixed_hostenv.cpp` for `ph_kc_runpc`; add any missing one.
- [ ] **Step 4: Run to see it pass.** `UT 1 core_errors_` ends `3 passed, 0 failed, 0 skipped`; `UT 1 core_pyval_` ends `1 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** (`git add` the files above), subject "kc: C.1 errors and PyVal helpers".

### Task C.2: The JSON, E and K writers

**Files:**
- Create: `host/src/kc/chan/chan_json.cpp`, `host/src/kc/chan/chan_e.cpp`, `host/src/kc/chan/chan_k.cpp`, `host/test/kc/p3/test_core_chan.cpp`
- Modify: `host/include/ph/kc/chan_e.h`, `host/include/ph/kc/chan_k.h` (private members only)

**Interfaces:**
- Consumes: contract §4.13 (all signatures), §5.3 (row kinds and shapes), D5, D26; `hexfloat` (`chan_m.h`); `PyVal` (C.1; `type_tag` is C.10's, `json_pyval` does not need it).
- Produces: `chan::json_str`, `json_real`, `json_pyval`; `chan::EventLog` (all members of §4.13); `chan::KLog`. Every later task writes rows only through them.

- [ ] **Step 1: Write the failing tests** (6) in `test_core_chan.cpp`; the shapes are those of contract §5.3 with `i` the row's index:
```cpp
KC_TEST(core_chan_json_str_escapes) { std::string o; json_str(o, "a\"b\\c\n\r\t\b\f"); KC_CHECK_EQ(o, std::string("\"a\\\"b\\\\c\\n\\r\\t\\b\\f\""));
  o.clear(); json_str(o, std::string("\x01") + "\x7f" + "\xc3\xa9" + "\xf0\x9f\x98\x80"); KC_CHECK_EQ(o, std::string("\"\\u0001\\u007f\\u00e9\\ud83d\\ude00\""));   // json.dumps ensure_ascii escapes every code point outside 0x20-0x7e: lower-case hex, DEL as \u007f, UTF-16 surrogate pair
  o.clear(); json_str(o, " ~"); KC_CHECK_EQ(o, std::string("\" ~\"")); }   // the two ends of the literal range stay unescaped
KC_TEST(core_chan_json_real_hex) { auto j = [](double v) { std::string o; json_real(o, v); return o; };
  KC_CHECK_EQ(j(3.0), std::string("{\"f\":\"0x1.8000000000000p+1\"}")); KC_CHECK_EQ(j(0.0), std::string("{\"f\":\"0x0.0p+0\"}")); KC_CHECK_EQ(j(-0.0), std::string("{\"f\":\"-0x0.0p+0\"}"));
  KC_CHECK_EQ(j(kNever), std::string("{\"f\":\"0x1.1c37937e08000p+53\"}")); }   // contract 5.3 NEVER
KC_TEST(core_chan_json_pyval_encoding) { auto j = [](const PyVal& v) { std::string o; json_pyval(o, v); return o; };
  KC_CHECK_EQ(j(PyVal::none()), std::string("null")); KC_CHECK_EQ(j(PyVal::boolean(true)), std::string("true")); KC_CHECK_EQ(j(PyVal::integer(-42)), std::string("-42")); KC_CHECK_EQ(j(PyVal::str("x")), std::string("\"x\""));
  KC_CHECK_EQ(j(PyVal::tuple({PyVal::integer(1), PyVal::real(0.5), PyVal::tuple({})})), std::string("[1,{\"f\":\"0x1.0000000000000p-1\"},[]]")); }
KC_TEST(core_chan_e_row_shapes) { EventLog l;   // one row of every kind, in this order; i = 0..11
  l.timer("register", "ReactorCallback.invoke", 0.0); l.load_object("error_mcu", "error_mcu", "MCU.__init__"); l.load_hit("mcu", "Printer._read_config"); l.add_object("pins", "add_printer_objects");
  l.timer("unregister", "ReactorCallback.invoke", kNever); l.event_handler("klippy:connect", "MCU._connect"); l.send_event("klippy:mcu_identify", {"MCU._mcu_identify", "MCU._mcu_identify"});
  l.invoke("klippy:connect", "MCU._connect"); l.gcode_cmd("register", "M110", "GCodeDispatch.cmd_M110"); l.gcode_cmd("unregister", "M84", nullptr); l.shutdown("x"); l.config_end(1);
  auto r = l.lines(); KC_CHECK_EQ(r.size(), (size_t)12); KC_CHECK_EQ(l.size(), (size_t)12);
  KC_CHECK_EQ(r[0], std::string("{\"i\":0,\"ev\":\"timer\",\"op\":\"register\",\"owner\":\"ReactorCallback.invoke\",\"wake\":{\"f\":\"0x0.0p+0\"}}"));
  KC_CHECK_EQ(r[1], std::string("{\"i\":1,\"ev\":\"load_object\",\"name\":\"error_mcu\",\"module\":\"error_mcu\",\"by\":\"MCU.__init__\"}")); KC_CHECK_EQ(r[2], std::string("{\"i\":2,\"ev\":\"load_hit\",\"name\":\"mcu\",\"by\":\"Printer._read_config\"}"));
  KC_CHECK_EQ(r[3], std::string("{\"i\":3,\"ev\":\"add_object\",\"name\":\"pins\",\"by\":\"add_printer_objects\"}")); KC_CHECK_EQ(r[4], std::string("{\"i\":4,\"ev\":\"timer\",\"op\":\"unregister\",\"owner\":\"ReactorCallback.invoke\",\"wake\":{\"f\":\"0x1.1c37937e08000p+53\"}}"));
  KC_CHECK_EQ(r[5], std::string("{\"i\":5,\"ev\":\"event_handler\",\"event\":\"klippy:connect\",\"owner\":\"MCU._connect\"}")); KC_CHECK_EQ(r[6], std::string("{\"i\":6,\"ev\":\"send_event\",\"event\":\"klippy:mcu_identify\",\"handlers\":[\"MCU._mcu_identify\",\"MCU._mcu_identify\"]}"));
  KC_CHECK_EQ(r[7], std::string("{\"i\":7,\"ev\":\"invoke\",\"event\":\"klippy:connect\",\"owner\":\"MCU._connect\"}")); KC_CHECK_EQ(r[8], std::string("{\"i\":8,\"ev\":\"gcode_cmd\",\"op\":\"register\",\"cmd\":\"M110\",\"owner\":\"GCodeDispatch.cmd_M110\"}"));
  KC_CHECK_EQ(r[9], std::string("{\"i\":9,\"ev\":\"gcode_cmd\",\"op\":\"unregister\",\"cmd\":\"M84\",\"owner\":null}")); KC_CHECK_EQ(r[10], std::string("{\"i\":10,\"ev\":\"shutdown\",\"msg\":\"x\"}")); KC_CHECK_EQ(r[11], std::string("{\"i\":11,\"ev\":\"config_end\",\"k\":1}")); }
KC_TEST(core_chan_e_drop_shifts_rows) { EventLog l; l.timer("register", "A", 0.0); size_t h = l.load_object("x", "x", "S.s"); l.event_handler("e", "O.o"); l.drop(h);   // hooks.py `del events[k]`
  auto r = l.lines(); KC_CHECK_EQ(r.size(), (size_t)2); KC_CHECK_EQ(r[1], std::string("{\"i\":1,\"ev\":\"event_handler\",\"event\":\"e\",\"owner\":\"O.o\"}")); }
KC_TEST(core_chan_k_rows_and_file) { KLog k; k.write("// Klipper state: Ready", -1); k.write("x\"y", 3); KC_CHECK_EQ(k.size(), (size_t)2); auto kl = k.lines();
  KC_CHECK_EQ(kl[0], std::string("{\"i\":0,\"g\":-1,\"text\":\"// Klipper state: Ready\"}")); KC_CHECK_EQ(kl[1], std::string("{\"i\":1,\"g\":3,\"text\":\"x\\\"y\"}"));
  /* write_jsonl into std::tmpfile(): read back, the text is lines()[0] + "\n" + lines()[1] + "\n"; the same check for EventLog::write_jsonl */ }
```
- [ ] **Step 2: Run to see it fail.** `UT 2 core_chan_` fails to link (`undefined reference to ph::kc::chan::json_str`).
- [ ] **Step 3: Implement** `chan_json.cpp` (`json_str` per the §4.13 comment; `json_real` appends `{"f":"` + `hexfloat(v)` + `"}`; `json_pyval` by kind with `type_tag` not needed), `chan_e.cpp` (`EventLog` keeps one pre-rendered text per row without its `i`; `lines()` and `write_jsonl` prepend `{"i":<index>,` at write time so `drop` shifts later rows; ordered containers only) and `chan_k.cpp` (`KLog` keeps `(g, text)` pairs). Row keys and order exactly as the expected strings above.
- [ ] **Step 4: Run to see it pass.** `UT 2 core_chan_` ends `6 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: C.2 JSON, E and K channel writers".

### Task C.3: `ModuleRegistry` and `EventBus`

**Files:**
- Create: `host/src/kc/printer/registry.cpp`, `host/src/kc/printer/events.cpp`, `host/test/kc/p3/test_core_registry.cpp`
- Modify: `host/include/ph/kc/registry.h`, `host/include/ph/kc/events.h` (private members only)

**Interfaces:**
- Consumes: contract §4.5, §4.6, D26, D35; `chan::EventLog` (C.2); `ConfigError` (C.1); `Module`, `ModulePtr` (`module.h`).
- Produces: `ModuleRegistry` (all members of §4.6), `EventBus` (all members of §4.5), used by `Printer` (C.6).

- [ ] **Step 1: Write the failing tests** (6) in `test_core_registry.cpp` (a `TestMod : Module` with a settable label is declared in the anonymous namespace):
```cpp
KC_TEST(core_registry_add_set_rules) { ModuleRegistry r; auto a = std::make_shared<TestMod>("A"); r.add("gcode", a);
  KC_CHECK_EQ(what_of([&] { r.add("gcode", a); }), std::string("Printer object 'gcode' already created"));   // klippy.py:73
  r.add("mcu", nullptr); r.set("gcode", std::make_shared<TestMod>("B"));   // set replaces IN PLACE
  KC_CHECK_EQ(r.entries()[0].name, std::string("gcode")); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(r.entries()[0])), std::string("B")); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(r.entries()[1])), std::string("NoneType"));
  CHECK(r.contains("mcu") && r.get("mcu") == nullptr && !r.contains("nope")); r.set("late", a); KC_CHECK_EQ(r.entries().size(), (size_t)3); KC_CHECK_EQ(r.names().count("late"), (size_t)1); }
KC_TEST(core_registry_module_prefix) { ModuleRegistry r; for (const char* n : {"heater_fan a", "mcu b", "mcu", "mcuX", "mcu rpi"}) r.add(n, nullptr);   // klippy.py:81-89
  auto v = r.with_module_prefix("mcu"); KC_CHECK_EQ(v.size(), (size_t)3); KC_CHECK_EQ(v[0].name, std::string("mcu")); KC_CHECK_EQ(v[1].name, std::string("mcu b")); KC_CHECK_EQ(v[2].name, std::string("mcu rpi"));
  KC_CHECK_EQ(r.with_module_prefix("heater_fan").size(), (size_t)1); KC_CHECK_EQ(r.with_module_prefix("zz").size(), (size_t)0); }
KC_TEST(core_events_rows_and_calls) { chan::EventLog l; EventBus b(l); std::vector<std::string> t; size_t at1 = 0, at2 = 0;
  b.register_handler("klippy:mcu_identify", "A.h1", [&](const EventArgs&) { t.push_back("h1"); at1 = l.size(); }); b.register_handler("klippy:mcu_identify", "B.h2", [&](const EventArgs&) { t.push_back("h2"); at2 = l.size(); });
  b.send("klippy:mcu_identify"); KC_CHECK_EQ(evs(l.lines()), (std::vector<std::string>{"event_handler|klippy:mcu_identify|A.h1", "event_handler|klippy:mcu_identify|B.h2", "send_event|klippy:mcu_identify|", "invoke|klippy:mcu_identify|A.h1", "invoke|klippy:mcu_identify|B.h2"}));
  KC_CHECK_EQ(at1, (size_t)4); KC_CHECK_EQ(at2, (size_t)5);   // the invoke row precedes each call
  auto ln = l.lines(); KC_CHECK_EQ(ln[2], std::string("{\"i\":2,\"ev\":\"send_event\",\"event\":\"klippy:mcu_identify\",\"handlers\":[\"A.h1\",\"B.h2\"]}"));
  b.register_handler("gcode:request_restart", "C.h3", [](const EventArgs&) {}); b.send("gcode:request_restart"); KC_CHECK_EQ(l.size(), (size_t)7);   // event_handler + send_event, no invoke row
  KC_CHECK_EQ(b.count("klippy:mcu_identify"), (size_t)2); auto ow = b.owners("klippy:mcu_identify"); KC_CHECK_EQ(ow[1], std::string("B.h2")); }
KC_TEST(core_events_live_list_and_exception) { chan::EventLog l; EventBus b(l); std::vector<std::string> t;   // klippy.py:220-223: the live list, the first exception ends the pass
  struct Live { EventBus* b; std::vector<std::string>* t; int tag; int seen; } live{&b, &t, 41, 0};   // the first closure holds one pointer, so std::function keeps it inside the vector's own storage: the push_back below reallocates (two handlers, capacity two) while the closure runs
  b.register_handler("e", "A.a", [p = &live](const EventArgs&) { p->t->push_back("a"); p->b->register_handler("e", "C.c", [p](const EventArgs&) { p->t->push_back("c"); }); p->seen = p->tag; }); b.register_handler("e", "B.b", [&](const EventArgs&) { t.push_back("b"); });
  b.send("e"); KC_CHECK_EQ(t, (std::vector<std::string>{"a", "b", "c"})); KC_CHECK_EQ(live.seen, 41);   // `p` is read from the running closure after it has registered the third handler (use after free under the ASan run if send() calls the handler in place)
  chan::EventLog l2; EventBus b2(l2); int later = 0; b2.register_handler("e", "A.a", [](const EventArgs&) { throw std::runtime_error("boom"); }); b2.register_handler("e", "B.b", [&](const EventArgs&) { later++; });
  KC_CHECK_EQ(what_of([&] { b2.send("e"); }), std::string("boom")); KC_CHECK_EQ(later, 0); }
KC_TEST(core_events_run_loop_stop) { chan::EventLog l; EventBus b(l); std::vector<std::string> t; for (const char* o : {"A.a", "B.b", "C.c"}) b.register_handler("klippy:connect", o, [&t, o](const EventArgs&) { t.push_back(o); });
  b.run_loop("klippy:connect", [&] { return t.empty(); });   // klippy.py:132-135: keep_going is asked before each handler
  KC_CHECK_EQ(t, (std::vector<std::string>{"A.a"})); auto ev = evs(l.lines()); KC_CHECK_EQ(ev.back(), std::string("invoke|klippy:connect|A.a")); for (auto& s : ev) CHECK(s.rfind("send_event", 0) != 0); }   // no send_event row
KC_TEST(core_events_invoke_set) { for (const char* e : {"klippy:mcu_identify", "klippy:connect", "klippy:ready"}) CHECK(EventBus::records_invoke(e));
  for (const char* e : {"klippy:shutdown", "klippy:disconnect", "klippy:firmware_restart", "toolhead:sync_print_time", "klippy:notify_mcu_error"}) CHECK(!EventBus::records_invoke(e)); }   // D26
```
- [ ] **Step 2: Run to see it fail.** `UT 3 core_registry_` and `UT 3 core_events_` fail to link (`undefined reference to ph::kc::ModuleRegistry::add`).
- [ ] **Step 3: Implement** both classes. `ModuleRegistry` keeps a `std::vector<ObjectEntry>` and a `std::map<std::string, size_t, std::less<>>` index; `EventBus` keeps `std::map<std::string, std::vector<std::pair<const char*, EventFn>>>`, iterates by index re-reading the size, and asks `records_invoke` before each call. `send()` and `run_loop()` copy the `EventFn` and the owner pointer out of the vector before each call and re-read the vector size after each call (a handler may register a handler on the same event during the pass, `push_back` may reallocate the vector and move the `std::function` that is executing, and Python's live list has no such hazard; `core_events_live_list_and_exception` pins it).
- [ ] **Step 4: Run to see it pass.** `UT 3 core_registry_` ends `2 passed, 0 failed, 0 skipped`; `UT 3 core_events_` ends `4 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: C.3 module registry and event bus".

### Task C.4: `HostEnv::expanduser` and `Config`

**Files:**
- Create: `host/src/kc/printer/hostenv.cpp`, `host/src/kc/printer/config.cpp`, `host/test/kc/p3/test_core_config.cpp`
- Modify: `host/include/ph/kc/config.h` (private members only)

**Interfaces:**
- Consumes: contract §4.7 (`expanduser`), §4.8 (`Config`, texts and recording), D11, D16, F1 3.2 (texts, measured), F3 2.3 (the `ph::cfg::ConfigWrapper` signatures); `translate_errors` (C.1); `TestHostEnv` (`p3_testenv.h`).
- Produces: `HostEnv::expanduser`; `Config` (all members of §4.8), constructed `Config(printer, ph::cfg::ConfigWrapper(*loaded->config, tracker, "<section>"))` by the tests and by `ConfigFileObject` (C.8). The `Config` tests need a real `Printer` (`TestPrinter` constructs one, and `Printer::Printer` is first defined in C.6), so they are written, run and committed in C.6 Step 1 and Step 4 (`core_config_`, 3 tests); C.4 builds `config.cpp` and runs the one test that needs only `TestHostEnv`.

- [ ] **Step 1: Write the failing test** (1), in `test_core_config.cpp`:
```cpp
KC_TEST(core_hostenv_expanduser) { TestHostEnv env;   // home() is /home/pi; "~root/x", "a~", "" and "/x~" are returned unchanged
  KC_CHECK_EQ(env.expanduser("~"), std::string("/home/pi")); KC_CHECK_EQ(env.expanduser("~/a/b"), std::string("/home/pi/a/b")); KC_CHECK_EQ(env.expanduser("~root/x"), std::string("~root/x"));
  KC_CHECK_EQ(env.expanduser("a~"), std::string("a~")); KC_CHECK_EQ(env.expanduser(""), std::string("")); KC_CHECK_EQ(env.expanduser("/x~"), std::string("/x~")); }
```
- [ ] **Step 2: Run to see it fail.** `UT 4 core_hostenv_` fails to link (`undefined reference to ph::kc::HostEnv::expanduser`).
- [ ] **Step 3: Implement** `HostEnv::expanduser` (`~` or a text starting `~/`) in `hostenv.cpp`, and `Config` in `config.cpp`: each getter forwards to the wrapper inside `translate_errors` and returns its `PyVal`; `getsection` and `get_prefix_sections` wrap the library's wrappers with the same printer; `raw()` returns the wrapper; no logic of its own (`config.cpp` must compile and link here; its tests come in C.6).
- [ ] **Step 4: Run to see it pass.** `UT 4 core_hostenv_` ends `1 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: C.4 Config getters and expanduser".

### Task C.5: `ChipRegistry`

**Files:**
- Create: `host/src/kc/printer/chips.cpp`, `host/test/kc/p3/test_core_chips.cpp`
- Modify: `host/include/ph/kc/chips.h` (private members only)

**Interfaces:**
- Consumes: contract §4.9, D17; F3 2.5 (`PinSpace`, `PinResolver`, texts), F1 4.1 (texts, measured); `ph::cfg::PinSpace`, `PinParams`; `PinError` (C.1).
- Produces: `ChipRegistry` (all members of §4.9, `kLabel` `PrinterPins`); used by the `pins` early hook (C.7), `BoardPins` (C.9) and every pin user of the other tracks.

- [ ] **Step 1: Write the failing tests** (3). `FakeChip : PinChip` records `pin_type:pin:invert:pullup` of each `setup_pin` call and returns `std::make_shared<PinObject>()`; `ph::cfg::PinSpace space; ChipRegistry reg(space);`:
```cpp
KC_TEST(core_chips_register_and_resolver) { FakeChip a, b; reg.register_chip("mcu", &a); reg.register_chip("rpi", &b); KC_CHECK_EQ(what_of([&] { reg.register_chip("mcu", &b); }), std::string("Duplicate chip name 'mcu'"));   // PinError
  CHECK(reg.chip("mcu") == &a && reg.chip("zz") == nullptr); KC_CHECK_EQ(space.chip_names(), (std::vector<std::string>{"mcu", "rpi"})); KC_CHECK_EQ(what_of([&] { reg.get_pin_resolver("zz"); }), std::string("Unknown chip name 'zz'"));
  space.register_chip("late", ph::cfg::ChipKind::UartMcu); CHECK(reg.chip("late") == nullptr); FakeChip c; reg.attach_chip("late", &c); CHECK(reg.chip("late") == &c); }   // [mcu] chips come from ph::cfg::load_mcu, then attach_chip
KC_TEST(core_chips_shared_pin_identity) { /* chip "mcu" registered; */ std::optional<std::string> st("tmc_uart_rx");   // pins.py:96-113; F1 4.2 (class slot shared by every user)
  KcPinParams& r1 = reg.lookup_pin("PA1", false, false, st); r1.user = std::make_shared<int>(5); KcPinParams& r2 = reg.lookup_pin("PA1", false, false, st); CHECK(&r1 == &r2 && *std::static_pointer_cast<int>(r2.user) == 5 && r1.chip == reg.chip("mcu"));
  KC_CHECK_EQ(what_of([&] { reg.lookup_pin("PA1"); }), std::string("pin PA1 used multiple times in config")); bool is_pin_error = false; try { reg.lookup_pin("PA1"); } catch (const PinError&) { is_pin_error = true; } CHECK(is_pin_error);   // the kc class, not ph::cfg::PinError: Printer::connect catches the kc classes only
  reg.lookup_pin("!PB2", true, false, st);
  KC_CHECK_EQ(what_of([&] { reg.lookup_pin("PB2", true, false, st); }), std::string("Shared pin PB2 must have same polarity"));
  reg.reset_pin_sharing(r1); reg.lookup_pin("PA1");   // freed; allowed again
  reg.allow_multi_use_pin("PD0"); CHECK(&reg.lookup_pin("PD0") == &reg.lookup_pin("PD0")); }
KC_TEST(core_chips_setup_pin_flags) { /* FakeChip f on "mcu" */ reg.setup_pin("endstop", "^!PC2"); KC_CHECK_EQ(f.seen.back(), std::string("endstop:PC2:1:1")); reg.setup_pin("digital_out", "!PC3"); KC_CHECK_EQ(f.seen.back(), std::string("digital_out:PC3:1:0"));   // pins.py:114-118
  KC_CHECK_EQ(what_of([&] { reg.parse_pin("^PA1"); }), std::string("Invalid pin description '^PA1'\nFormat is: [chip_name:] pin_name")); KC_CHECK_EQ(what_of([&] { reg.parse_pin("a:b:c"); }), std::string("Unknown pin chip name 'a'")); }   // F1 4.1 [p2] verbatim
```
- [ ] **Step 2: Run to see it fail.** `UT 5 core_chips_` fails to link (`undefined reference to ph::kc::ChipRegistry::lookup_pin`).
- [ ] **Step 3: Implement** `ChipRegistry` over the `PinSpace&` it is given: `register_chip` calls `space.register_chip` (name stripped as the library does) and stores the `PinChip*`; `lookup_pin` calls `space.lookup_pin` for the checks and texts and keeps its own `std::map<std::string, KcPinParams>` keyed `<chip_name>:<pin>` (node-based: the returned reference stays valid; the share rule is that of `pins.cpp:33`); `setup_pin` computes the two flags of `pins.py:114-118`, calls `lookup_pin` then `chip->setup_pin`; every `ph::cfg::PinError` leaves through `translate_errors`.
- [ ] **Step 4: Run to see it pass.** `UT 5 core_chips_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: C.5 chip registry".

### Task C.6: `Printer`: construction, registry, events, timers, state

**Files:**
- Create: `host/src/kc/printer/printer.cpp`, `host/test/kc/p3/test_core_printer.cpp`
- Modify: `host/include/ph/kc/printer.h` (private members only), `host/include/ph/kc/labels_core.h` (adds `PrinterReadConfig` = `Printer._read_config`), `host/test/kc/p3/test_core_config.cpp` (the `core_config_` tests moved here from C.4)

**Interfaces:**
- The `core_config_` tests use the config text `[sec]\nbad_int: x\ni: 5\nf: 2.5\nchoice: b\nil: 1,2,3\nb: yes\nbb: maybe\nlst: a=b=c\nfl: 1.5,2\nnl: x=1,y=2\n`; each such test starts with `TestPrinter tp("")` and builds `auto loaded = load_text(tp.env, text); ph::cfg::AccessTracker tr; Config c(*tp.printer, ph::cfg::ConfigWrapper(*loaded->config, tr, "sec"));` (`loaded` is declared before `c` because the wrapper holds a reference to the store, so the `Loaded` is never a temporary; the tracker offers `tr.items()`, `tr.contains(section_lower, option_lower)`); every thrown type is `ph::kc::ConfigError`.
- Consumes: contract §4.11 (every public member; `connect` and `read_config` get empty bodies here, HO-3 fills them in C.11), §4.4, D9, D32, D35; `ModuleRegistry`, `EventBus` (C.3), `EventLog`, `KLog` (C.2), `Config` (C.4), `ChipRegistry` (C.5), `ph::cfg::PinSpace`, `RecordingSink`; `TestPrinter`, `load_text` (`p3_testenv.h`).
- Rule for every later unit (§4.17): a Python `load_object` site is `load_as` or `load_object` (writes a row), a `lookup_object` site is `lookup_as` (writes none).
- Produces: `Printer` (everything of §4.11 except the two private bodies), `Recorders::new_sink`, `lbl::PrinterReadConfig`; the rows and tests of D35. `core_printer_load_as_rows` and `core_printer_load_object_drops_failed_row` are the names §4.11 fixes.

- [ ] **Step 1: Write the failing tests**: 9 in `test_core_printer.cpp` and, appended after them to `test_core_config.cpp` (C.4 created it), the 3 `core_config_` tests of the `Config` getters (the C.4 `Config` code needs the `Printer` of this task to be tested at all). In the `core_printer_` tests `UnitA : Module` (label `UnitA`, `kLabel` `UnitA`), the factory `make_a` registers `klippy:connect` owner `UnitA.connect` and returns a `UnitA`; `Config cfg` is built right after `tp` as `auto loaded = load_text(tp.env, ""); ph::cfg::AccessTracker tracker; Config cfg(*tp.printer, ph::cfg::ConfigWrapper(*loaded->config, tracker, "printer"));` (`loaded` before `cfg`: the wrapper keeps a reference to the store); `add_rows` adds `{"unit_a", Implemented, make_a, nullptr, "UnitA"}`, `{"unit_bad", Implemented, make_bad, ...}` (registers `klippy:connect` owner `Bad.connect`, then throws `ConfigError("boom")`), `{"unit_none", Implemented, make_none, ...}` (returns nullptr), `{"unit_foreign", Implemented, make_foreign, ...}` (registers `klippy:connect` owner `Foreign.connect`, then throws the type chosen by a test global), `{"unit_p", Implemented, nullptr, make_prefix, "UnitP"}`, `{"unit_null", Implemented, nullptr, nullptr, "UnitNull"}`:
```cpp
KC_TEST(core_printer_construction_rows) { TestPrinter tp(""); KC_CHECK_EQ(std::string(tp.e_rows()[0]), std::string("{\"i\":0,\"ev\":\"timer\",\"op\":\"register\",\"owner\":\"ReactorCallback.invoke\",\"wake\":{\"f\":\"0x0.0p+0\"}}"));   // klippy.py:32
  KC_CHECK_EQ(tp.printer->get_state_message().first, std::string(Printer::kMessageStartup)); KC_CHECK_EQ(tp.printer->get_state_message().second, std::string("startup")); KC_CHECK_EQ(tp.printer->run_result(), std::string()); CHECK(!tp.printer->config_done()); }
KC_TEST(core_printer_registry_rules) { TestPrinter tp("", rows); size_t n0 = tp.e_rows().size(); auto a = std::make_shared<UnitA>(); tp.printer->add_object("x", a, "S.s");
  KC_CHECK_EQ(std::string(delta(tp, n0)[0]), "{\"i\":" + std::to_string(n0) + ",\"ev\":\"add_object\",\"name\":\"x\",\"by\":\"S.s\"}");
  KC_CHECK_EQ(what_of([&] { tp.printer->add_object("x", a, "S.s"); }), std::string("Printer object 'x' already created")); KC_CHECK_EQ(delta(tp, n0).size(), (size_t)1);   // a failed add writes no row
  KC_CHECK_EQ(what_of([&] { tp.printer->lookup_object("y"); }), std::string("Unknown config object 'y'")); CHECK(tp.printer->lookup_object("y", nullptr) == nullptr); CHECK(tp.printer->lookup_as<UnitA>("x") == a);
  tp.printer->add_object("w", std::make_shared<TestMod>("Other"), "S.s"); KC_CHECK_EQ(what_of([&] { tp.printer->lookup_as<UnitA>("w"); }).empty(), false);   // wrong class label: KcError
  tp.printer->add_object("mcu", a, "S.s"); tp.printer->add_object("mcu b", a, "S.s"); KC_CHECK_EQ(tp.printer->lookup_objects("mcu").size(), (size_t)2); KC_CHECK_EQ(tp.printer->lookup_objects().size(), tp.printer->registry().entries().size()); }
KC_TEST(core_printer_load_as_rows) { TestPrinter tp("", rows); size_t n0 = tp.e_rows().size(); auto a = tp.printer->load_as<UnitA>(cfg, "unit_a", "TestSite.run");
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"load_object|unit_a|TestSite.run", "event_handler|klippy:connect|UnitA.connect"}));   // the factory's own rows follow the load_object row
  KC_CHECK_EQ(std::string(delta(tp, n0)[0]), "{\"i\":" + std::to_string(n0) + ",\"ev\":\"load_object\",\"name\":\"unit_a\",\"module\":\"unit_a\",\"by\":\"TestSite.run\"}");
  n0 = tp.e_rows().size(); CHECK(tp.printer->load_as<UnitA>(cfg, "unit_a", "TestSite.run") == a); KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"load_hit|unit_a|TestSite.run"}));
  n0 = tp.e_rows().size(); CHECK(tp.printer->lookup_as<UnitA>("unit_a") == a); KC_CHECK_EQ(delta(tp, n0).size(), (size_t)0); }   // a lookup writes no row
KC_TEST(core_printer_load_object_drops_failed_row) { TestPrinter tp("", rows); size_t n0 = tp.e_rows().size();
  KC_CHECK_EQ(what_of([&] { tp.printer->load_object(cfg, "unit_bad", Printer::OnMissing::Raise, "S.s"); }), std::string("boom")); KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"event_handler|klippy:connect|Bad.connect"}));   // only the load_object row is dropped; i renumbered
  CHECK(!tp.printer->registry().contains("unit_bad")); n0 = tp.e_rows().size();
  CHECK(tp.printer->load_object(cfg, "unit_none", Printer::OnMissing::Raise, "S.s") == nullptr); CHECK(tp.printer->registry().contains("unit_none")); KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"load_object|unit_none|S.s"}));   // None kept: class NoneType
  n0 = tp.e_rows().size(); CHECK(tp.printer->load_object(cfg, "nosuch", Printer::OnMissing::ReturnNull, "S.s") == nullptr); CHECK(tp.printer->load_object(cfg, "unit_null", Printer::OnMissing::ReturnNull, "S.s") == nullptr); CHECK(tp.printer->load_object(cfg, "unit_p", Printer::OnMissing::ReturnNull, "S.s") == nullptr);   // no row, a one-word section with only load_config_prefix is missing
  KC_CHECK_EQ(delta(tp, n0).size(), (size_t)0); KC_CHECK_EQ(what_of([&] { tp.printer->load_object(cfg, "nosuch", Printer::OnMissing::Raise, "S.s"); }), std::string("Unable to load module 'nosuch'"));
  tp.printer->load_object(cfg, "unit_p x", Printer::OnMissing::Raise, "S.s"); /* make_prefix saw a Config named "unit_p x" and the row says module "unit_p" */ }
KC_TEST(core_printer_load_object_foreign_exception) {   // review focus 4: a factory may throw something that is neither kc::Error nor a std::exception (a unit bug, a FiberKilled, std::out_of_range from .at()); the greenlet carries any Python exception, so the port must too
  TestPrinter tp("", rows); size_t n0 = tp.e_rows().size(); bool seen = false; g_foreign = 0;   // the anonymous namespace holds `struct ForeignThrow { int v; }` and `int g_foreign`; make_foreign throws ForeignThrow{7} for 0 and std::out_of_range("x") for 1
  try { tp.printer->load_object(cfg, "unit_foreign", Printer::OnMissing::Raise, "S.s"); } catch (const ForeignThrow& f) { seen = (f.v == 7); }   // the dynamic type arrives unchanged: not a kc error, not a wrapper
  CHECK(seen); KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"event_handler|klippy:connect|Foreign.connect"})); CHECK(!tp.printer->registry().contains("unit_foreign"));   // only the load_object row is dropped
  g_foreign = 1; KC_CHECK_EQ(what_of([&] { tp.printer->load_object(cfg, "unit_foreign", Printer::OnMissing::Raise, "S.s"); }), std::string("x")); KC_CHECK_EQ(delta(tp, n0).size(), (size_t)2);   // one more handler row, no load_object row
  n0 = tp.e_rows().size(); tp.printer->load_object(cfg, "unit_a", Printer::OnMissing::Raise, "S.s");   // still works, and the row takes the next index
  KC_CHECK_EQ(std::string(delta(tp, n0)[0]), "{\"i\":" + std::to_string(n0) + ",\"ev\":\"load_object\",\"name\":\"unit_a\",\"module\":\"unit_a\",\"by\":\"S.s\"}"); }
KC_TEST(core_printer_timer_rows) { TestPrinter tp(""); size_t n0 = tp.e_rows().size(); auto t = tp.printer->register_timer("Foo.cb", [](double) { return kNever; }, 5.0); tp.printer->update_timer(t, 2.0); tp.printer->unregister_timer(t);
  auto d = delta(tp, n0); KC_CHECK_EQ(d.size(), (size_t)3); KC_CHECK_EQ(d[0], "{\"i\":" + std::to_string(n0) + ",\"ev\":\"timer\",\"op\":\"register\",\"owner\":\"Foo.cb\",\"wake\":{\"f\":\"0x1.4000000000000p+2\"}}");
  KC_CHECK_EQ(d[1].substr(d[1].find("\"op\"")), std::string("\"op\":\"update\",\"owner\":\"Foo.cb\",\"wake\":{\"f\":\"0x1.0000000000000p+1\"}}")); KC_CHECK_EQ(d[2].substr(d[2].find("\"op\"")), std::string("\"op\":\"unregister\",\"owner\":\"Foo.cb\",\"wake\":{\"f\":\"0x1.1c37937e08000p+53\"}}")); }   // the owner the timer was registered with
KC_TEST(core_printer_callback_rows) { TestPrinter tp(""); size_t n0 = tp.e_rows().size(); bool ran = false; tp.printer->register_callback([&](double) -> Value { ran = true; tp.printer->request_exit("done"); return {}; });
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"timer|register|ReactorCallback.invoke"})); KC_CHECK_EQ(tp.printer->run(), 4); CHECK(ran); KC_CHECK_EQ(tp.printer->run_result(), std::string("done"));   // run() is 4 until config_end exists (HO-3)
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"timer|register|ReactorCallback.invoke", "timer|unregister|ReactorCallback.invoke", "timer|unregister|ReactorCallback.invoke"})); }   // the constructor's callback first, then ours: reactor.py:41-47
KC_TEST(core_printer_state_and_shutdown) { TestPrinter tp(""); tp.rec.new_sink("mcu"); tp.printer->set_state(Printer::kMessageReady); KC_CHECK_EQ(tp.printer->get_state_message().second, std::string("ready")); KC_CHECK_EQ(tp.printer->run_result(), std::string());
  McuMsg m; tp.rec.mcus[0].sink->send(m); CHECK(tp.rec.mcus[0].sink->records().back().phase == 'R');   // set_state(ready) marks every sink
  size_t n0 = tp.e_rows().size(); int second = 0; tp.printer->register_event_handler("klippy:shutdown", "A.a", [](const EventArgs&) { throw std::runtime_error("x"); }); tp.printer->register_event_handler("klippy:shutdown", "B.b", [&](const EventArgs&) { second++; });
  tp.printer->invoke_shutdown("m"); tp.printer->invoke_shutdown("m2"); CHECK(tp.printer->is_shutdown()); KC_CHECK_EQ(second, 1); KC_CHECK_EQ(tp.printer->get_state_message().first, std::string("m")); KC_CHECK_EQ(tp.printer->get_state_message().second, std::string("shutdown"));
  auto d = delta(tp, n0); KC_CHECK_EQ(d[d.size() - 2], "{\"i\":" + std::to_string(n0 + d.size() - 2) + ",\"ev\":\"shutdown\",\"msg\":\"m\"}"); CHECK(d.back().find("\"event\":\"klippy:notify_mcu_shutdown\",\"handlers\":[]") != std::string::npos);
  TestPrinter t2(""); t2.printer->set_state("boom"); KC_CHECK_EQ(t2.printer->get_state_message().second, std::string("error")); t2.printer->set_state("later"); KC_CHECK_EQ(t2.printer->get_state_message().first, std::string("boom")); KC_CHECK_EQ(t2.printer->run_result(), std::string("error_exit"));
  t2.printer->request_exit("again"); KC_CHECK_EQ(t2.printer->run_result(), std::string("error_exit")); }   // klippy.py:57-62, 224-227: set once
KC_TEST(core_printer_recorders_sinks_per_mcu) { Recorders r; auto& a = r.new_sink("mcu"); auto& b = r.new_sink("rpi"); CHECK(&a != &b && r.mcus.size() == 2 && r.mcus[1].name == "rpi"); KC_CHECK_EQ(a.alloc_command_queue(), 0u); KC_CHECK_EQ(b.alloc_command_queue(), 0u); }   // D30: ordinals per sink
KC_TEST(core_config_texts_and_recording) {   // texts: F1 3.2 measured; order of checks and recording: contract 4.8
  KC_CHECK_EQ(what_of([&] { c.getint("bad_int"); }), std::string("Unable to parse option 'bad_int' in section 'sec'")); KC_CHECK_EQ(what_of([&] { c.getint("missing"); }), std::string("Option 'missing' in section 'sec' must be specified"));
  bool is_kc_error = false; try { c.getint("missing"); } catch (const ConfigError&) { is_kc_error = true; } CHECK(is_kc_error);   // the kc class, not ph::cfg::ConfigError: Printer::connect catches the kc classes only (contract 4.1, D11)
  KC_CHECK_EQ(what_of([&] { c.getint("i", std::nullopt, PyNum::integer(6)); }), std::string("Option 'i' in section 'sec' must have minimum of 6"));
  CHECK(tr.contains("sec", "i") && tr.items().back().second.kind == PyVal::Kind::Int && tr.items().back().second.i == 5);   // recorded BEFORE the bound check
  KC_CHECK_EQ(what_of([&] { c.getint("i", std::nullopt, {}, PyNum::integer(4)); }), std::string("Option 'i' in section 'sec' must have maximum of 4"));
  KC_CHECK_EQ(what_of([&] { c.getfloat("f", std::nullopt, {}, {}, PyNum::real(2.5)); }), std::string("Option 'f' in section 'sec' must be above 2.5")); KC_CHECK_EQ(what_of([&] { c.getfloat("f", std::nullopt, {}, {}, {}, PyNum::real(2.5)); }), std::string("Option 'f' in section 'sec' must be below 2.5"));
  KC_CHECK_EQ(what_of([&] { c.getchoice("choice", {{PyVal::str("a"), PyVal::str("a")}}); }), std::string("Choice 'b' for option 'choice' in section 'sec' is not a valid choice"));
  KC_CHECK_EQ(what_of([&] { c.getchoice("i", {{PyVal::integer(1), PyVal::integer(1)}}); }), std::string("Choice '5' for option 'i' in section 'sec' is not a valid choice")); KC_CHECK_EQ(what_of([&] { c.getintlist("il", std::nullopt, ",", 2); }), std::string("Option 'il' in section 'sec' must have 2 elements"));
  CHECK(c.getint("d1", PyVal::integer(1), PyNum::integer(6)).i == 1);   // a default is never bound-checked
  c.getint("d2", PyVal::integer(7)); CHECK(tr.items().back().second.kind == PyVal::Kind::Int);   // recorded with the literal's type
  c.getfloat("d3", PyVal::integer(0)); CHECK(tr.items().back().second.kind == PyVal::Kind::Int); c.getfloat("d4", PyVal::real(1.0)); CHECK(tr.items().back().second.kind == PyVal::Kind::Float);
  c.get("d5", PyVal::none()); c.get("d6", PyVal::str("z"), false); CHECK(!tr.contains("sec", "d5") && !tr.contains("sec", "d6"));   // None and note_valid=false record nothing
  PyVal ch = c.getchoice("choice", {{PyVal::str("b"), PyVal::str("B")}}); CHECK(ch.s == "B"); for (auto& it : tr.items()) if (it.first.second == "choice") CHECK(it.second.s == "b");   /* the KEY is recorded, the call returns the mapped value "B" */ }
KC_TEST(core_config_sections) { CHECK(c.getsection("nope").get_name() == "nope");   // no existence check
  size_t n = tr.items().size(); CHECK(c.has_section("sec") && !c.has_section("nope") && tr.items().size() == n);   // records nothing
  KC_CHECK_EQ(what_of([&] { c.getsection("nope").get_prefix_options(""); }), std::string("No section: 'nope'")); KC_CHECK_EQ(c.get_prefix_sections("s").size(), (size_t)1); CHECK(&c.get_printer() == tp.printer.get()); }
KC_TEST(core_config_getter_kinds) {   // one line per forwarded getter: the kind of the value and of the recorded value pins each mapping (a getfloatlist forwarded as ElemKind::Int, a getboolean as getint, a dropped sep all fail here)
  PyVal b = c.getboolean("b"); CHECK(b.kind == PyVal::Kind::Bool && b.b); CHECK(c.getboolean("nb", PyVal::boolean(false)).kind == PyVal::Kind::Bool); CHECK(tr.items().back().second.kind == PyVal::Kind::Bool && !tr.items().back().second.b);
  KC_CHECK_EQ(what_of([&] { c.getboolean("bb"); }), std::string("Unable to parse option 'bb' in section 'sec'"));   // "maybe" is not a boolean
  PyVal l = c.getlist("lst", std::nullopt, "="); CHECK(l.kind == PyVal::Kind::Tuple && l.t.size() == 3 && l.t[2].kind == PyVal::Kind::Str && l.t[2].s == "c");   // sep is honoured, elements stay text
  PyVal il = c.getintlist("il"); CHECK(il.t.size() == 3 && il.t[0].kind == PyVal::Kind::Int && il.t[2].i == 3);
  PyVal fl = c.getfloatlist("fl"); CHECK(fl.t.size() == 2 && fl.t[0].kind == PyVal::Kind::Float && fl.t[1].kind == PyVal::Kind::Float); KC_CHECK_BITS_EQ(fl.t[1].f, 2.0);   // "2" parses as a float
  PyVal nl = c.getlists("nl", std::nullopt, {"=", ","}, 2, ElemKind::Str);   // the board_pins shape: (("x", "1"), ("y", "2"))
  CHECK(nl.kind == PyVal::Kind::Tuple && nl.t.size() == 2 && nl.t[0].kind == PyVal::Kind::Tuple && nl.t[0].t.size() == 2 && nl.t[0].t[0].s == "x" && nl.t[1].t[1].s == "2"); CHECK(tr.items().back().second.kind == PyVal::Kind::Tuple);
  KC_CHECK_EQ(what_of([&] { c.getlists("nl", std::nullopt, {"=", ","}, 3, ElemKind::Str); }), std::string("Option 'nl' in section 'sec' must have 3 elements")); }
```
- [ ] **Step 2: Run to see it fail.** `UT 6 core_printer_` and `UT 6 core_config_` fail to link (`undefined reference to ph::kc::Printer::Printer`).
- [ ] **Step 3: Implement** `printer.cpp`. The constructor follows contract §4.11 in order: `register_callback` of a lambda calling the private `connect()`, state `kMessageStartup`, the construction hooks of the table in order. `register_callback` registers the wrapped callback with `Reactor::register_callback`, writes the `timer register` row (owner `ReactorCallback.invoke`, wake `kNow`) and the wrapper writes `timer unregister` first when it runs; `register_timer`, `update_timer` (row before the reactor call), `unregister_timer` use a `TimerPtr -> owner` map; `load_object`, `load_as`, `lookup_as` per §4.11 (the row removal is `EventLog::drop` with the handle `load_object` returned; a scope guard declared right after the row is written calls `drop(h)` in its destructor unless it was disarmed straight after `registry().set`, so a factory exception of any type, a non-std one and `FiberKilled` included, drops the row while it propagates unchanged, and so does every no-row exit; there is no `catch (...)`); `class_label` mismatch is a `KcError`); `get_state_message` categories ready, startup, shutdown, error; `set_state` marks every sink on ready and calls `request_exit("error_exit")` for any other text while `debuginput`; `invoke_shutdown` per §4.11. `connect()` and `read_config()` are empty here (C.11); `run()` calls `reactor().run()` and returns 0 when `config_done()`, else 4. Add `PrinterReadConfig` to `labels_core.h`.
- [ ] **Step 4: Run to see it pass.** `UT 6 core_printer_` ends `9 passed, 0 failed, 0 skipped` (the base's `core_skeleton_links` is not matched by this filter); `UT 6 core_config_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** (`git add` the files above and `host/test/kc/p3/test_core_config.cpp`), subject "kc: C.6 Printer registry, events, timers and state, Config tests".

### Task C.7: `GCodeDispatch`, `GCodeIo` and the core factory rows

**Files:**
- Create: `host/src/kc/printer/gcode_object.cpp`, `host/test/kc/p3/test_core_gcode.cpp`
- Modify: `host/src/kc/printer/factories_core.cpp` (hook `gcode` construction 10, hook `pins` early 10), `host/include/ph/kc/gcode_object.h` (private members only), `host/include/ph/kc/labels_core.h`

**Interfaces:**
- Consumes: contract §4.10 (all), §4.16 (A7 `CommandRegistry::set_listener`, landed by T0.11), §6.1 rows `gcode`, `gcode_io`, `pins`, D4, D35, F3 3.1-3.2; `Printer` (C.6), `ChipRegistry` (C.5), `EventLog` (C.2); `ph::gc::GCodeRuntime`, `RuntimeHost` (`host.h`: `wait_done`, `respond_raw`, `now`, `state_message`).
- Produces: `GCodeDispatch`, `GCodeIo`; in `labels_core.h` the constants for `GCodeDispatch._handle_ready`, `._handle_shutdown`, `._handle_disconnect`, `GCodeDispatch.cmd_M110 M112 M115 RESTART FIRMWARE_RESTART ECHO STATUS HELP`, `GCodeIO._handle_ready`, `GCodeIO._handle_shutdown`; `register_core_factories` with the hooks `gcode` (adds `gcode`, then `gcode_io`, both `by` `add_early_printer_objects`) and `pins` (adds `ChipRegistry(printer.pin_space())` `by` `add_printer_objects`; its first test is C.11).

- [ ] **Step 1: Write the failing tests** (4) in `test_core_gcode.cpp`:
```cpp
KC_TEST(core_gcode_construction_rows) { TestPrinter tp("");   // contract 4.10 and F1 2.1; E rows 1-13 of the old c00 tape, now with the add_object rows
  std::vector<std::string> want = {"timer|register|ReactorCallback.invoke", "event_handler|klippy:ready|GCodeDispatch._handle_ready", "event_handler|klippy:shutdown|GCodeDispatch._handle_shutdown", "event_handler|klippy:disconnect|GCodeDispatch._handle_disconnect"};
  for (const char* c : {"M110", "M112", "M115", "RESTART", "FIRMWARE_RESTART", "ECHO", "STATUS", "HELP"}) want.push_back(std::string("gcode_cmd|") + c + "|GCodeDispatch.cmd_" + c);
  for (auto& s : std::vector<std::string>{"add_object|gcode|add_early_printer_objects", "event_handler|klippy:ready|GCodeIO._handle_ready", "event_handler|klippy:shutdown|GCodeIO._handle_shutdown", "add_object|gcode_io|add_early_printer_objects"}) want.push_back(s);
  KC_CHECK_EQ(evs(tp.e_rows()), want); KC_CHECK_EQ(tp.printer->registry().entries()[0].name, std::string("gcode")); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(tp.printer->registry().entries()[1])), std::string("GCodeIO"));
  auto& r = tp.printer->gcode().registry(); KC_CHECK_EQ(*r.find("RESTART")->help, std::string("Reload config file and restart host software")); KC_CHECK_EQ(*r.find("FIRMWARE_RESTART")->help, std::string("Restart firmware, host, and reload config"));
  KC_CHECK_EQ(*r.find("STATUS")->help, std::string("Report the printer status")); KC_CHECK_EQ(*r.find("HELP")->help, std::string("Report the list of available extended G-Code commands")); CHECK(!r.find("M110")->help);   // gcode.py:341-357
  auto all = all_labels(); for (const auto& s : want) { auto o = s.substr(s.rfind('|') + 1); if (!o.empty()) CHECK(std::binary_search(all.begin(), all.end(), o)); } }   // every label is in the table
KC_TEST(core_gcode_wrapper_writes_one_row) { TestPrinter tp(""); auto& g = tp.printer->gcode(); ph::gc::Handler h; size_t n0 = tp.e_rows().size();   // contract 4.10 and 4.16 (the muted listener)
  g.register_command("FOO", "Foo.cmd", h); auto e = g.take_command("FOO"); CHECK(e.has_value()); g.put_command("FOO", *e); CHECK(!g.take_command("NOPE").has_value()); g.register_mux_command("MUXC", "K", std::string("a"), h); g.register_mux_command("MUXC", "K", std::string("b"), h);
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"gcode_cmd|FOO|Foo.cmd", "gcode_cmd|FOO|Foo.cmd", "gcode_cmd|FOO|Foo.cmd", "gcode_cmd|NOPE|", "gcode_cmd|MUXC|<anon>"}));   // register, unregister, register (the remembered label), unregister with null owner, first mux value only
  KC_CHECK_EQ(std::string(delta(tp, n0)[3]), "{\"i\":" + std::to_string(n0 + 3) + ",\"ev\":\"gcode_cmd\",\"op\":\"unregister\",\"cmd\":\"NOPE\",\"owner\":null}");
  KC_CHECK_EQ(what_of([&] { g.register_mux_command("MUXC", "K", std::string("a"), h); }).rfind("mux command MUXC K a already registered (", 0), (size_t)0); KC_CHECK_EQ(what_of([&] { g.register_command("FOO", "Foo.cmd", h); }), std::string("gcode command FOO already registered")); }   // kc::ConfigError
KC_TEST(core_gcode_listener_owner_labels) { TestPrinter tp(""); auto& g = tp.printer->gcode(); ph::gc::Handler h; size_t n0 = tp.e_rows().size();   // contract 4.16 (informative, core-owned)
  { GCodeDispatch::OwnerScope s(g, "GCodeMacro.cmd"); g.registry().register_command("LIBCMD", h); g.set_name_label("LIBCMD2", "Fixed.label"); g.registry().register_command("LIBCMD2", h); auto t = g.registry().take_command("LIBCMD"); g.registry().put_command("LIBCMD", *t); }
  g.registry().register_command("LIBCMD3", h);
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"gcode_cmd|LIBCMD|GCodeMacro.cmd", "gcode_cmd|LIBCMD2|Fixed.label", "gcode_cmd|LIBCMD|GCodeMacro.cmd", "gcode_cmd|LIBCMD|GCodeMacro.cmd", "gcode_cmd|LIBCMD3|<anon>"})); }   // take writes the remembered label, put the same one
KC_TEST(core_gcode_ready_writes_k_row) { TestPrinter tp(""); tp.printer->send_event("klippy:ready"); KC_CHECK_EQ(tp.k_rows(), (std::vector<std::string>{"{\"i\":0,\"g\":-1,\"text\":\"// Klipper state: Ready\"}"})); CHECK(tp.printer->gcode().runtime().is_ready());   // gcode.py:174; contract 6.1
  tp.printer->send_event("klippy:shutdown"); KC_CHECK_EQ(std::string(tp.k_rows()[1]), std::string("{\"i\":1,\"g\":-1,\"text\":\"// Klipper state: Shutdown\"}")); KC_CHECK_EQ(what_of([&] { tp.printer->send_event("klippy:disconnect"); }), std::string("GCodeDispatch._handle_disconnect: plan 4")); }
```
- [ ] **Step 2: Run to see it fail.** `UT 7 core_gcode_` fails to link (`undefined reference to ph::kc::GCodeDispatch::GCodeDispatch`).
- [ ] **Step 3: Implement** `GCodeDispatch` in the order of the §4.10 comment (three handlers, the runtime with a private `RuntimeHost` whose `respond_raw` writes `recorders().k.write(text, -1)`, `now` is `reactor().monotonic()`, `state_message` returns `printer.get_state_message().first`, the A7 listener, the eight command rows with the owners above and Klipper's help texts through `register_command`, registered with `when_not_ready` true as `gcode.py:108-113` does, so that `registry().find("RESTART")` finds them before ready, while the wrapper's default stays false; the private `RuntimeHost`'s pure `wait_done` throws `NotPortedError("GCodeDispatch.wait_done", 4)` and its `request_restart` throws `NotPortedError("GCodeDispatch.request_restart", 4)`: their callers run after the cut); the wrappers mute the listener with a depth counter and translate library errors with `translate_errors`; the listener rules are the last paragraph of contract §4.16; `_handle_ready` calls `runtime().set_ready()`, `_handle_shutdown` calls `runtime().shutdown(printer.get_state_message().first)`, `_handle_disconnect` throws `NotPortedError("GCodeDispatch._handle_disconnect", 4)`. `GCodeIo` registers its two handlers with empty bodies. The two factory hooks in `factories_core.cpp`; label constants identifier-made by the rule of contract §4.4.
- [ ] **Step 4: Run to see it pass.** `UT 7 core_gcode_` ends `4 passed, 0 failed, 0 skipped`; `UT 7 core_printer_` still ends `9 passed, 0 failed, 0 skipped` (the construction rows changed only by being added: the tests use `n0`).
- [ ] **Step 5: Commit**, subject "kc: C.7 GCodeDispatch, GCodeIO and the core hooks".

### Task C.8: `ConfigFileObject` (getters and tracker)

**Files:**
- Create: `host/src/kc/printer/configfile.cpp`, `host/test/kc/p3/test_core_configfile.cpp`
- Modify: `host/include/ph/kc/configfile.h` (private members only), `host/include/ph/kc/labels_core.h` (`ConfigAutoSave.cmd_SAVE_CONFIG`)

**Interfaces:**
- Consumes: contract §4.8 (`ConfigFileObject` except `check_unused_options`), §6.1 row `configfile`, D4; F1 3.5 (warning texts); `GCodeDispatch::register_command` (C.7), `Config` (C.4); `ph::cfg::AccessTracker`, `DeprecationLog`.
- Produces: `ConfigFileObject` constructor, `read_main_config`, `tracker`, `deprecations`, `loaded`, `runtime_warning`, `deprecate` and `settings()` (returns the private member `settings_`, a `std::vector<SettingLine>`, empty until C.10 fills it); only `check_unused_options` stays declared and is defined by C.10. Tests build it as `std::make_shared<ConfigFileObject>(*tp.printer, load_text(tp.env, text))` and store it with `tp.printer->registry().set("configfile", cf)`.

- [ ] **Step 1: Write the failing tests** (3) in `test_core_configfile.cpp`:
```cpp
KC_TEST(core_configfile_save_config_row) { TestPrinter tp(""); size_t n0 = tp.e_rows().size(); auto cf = std::make_shared<ConfigFileObject>(*tp.printer, load_text(tp.env, "[sec]\nopt: 1\n"));   // configfile.py:252; E row 15 of the old tape
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"gcode_cmd|SAVE_CONFIG|ConfigAutoSave.cmd_SAVE_CONFIG"})); KC_CHECK_EQ(std::string(cf->class_label()), std::string("PrinterConfig")); CHECK(cf->has_get_status());
  tp.printer->send_event("klippy:ready"); KC_CHECK_EQ(*tp.printer->gcode().registry().find("SAVE_CONFIG")->help, std::string("Overwrite config file and restart")); }   // registered with when_not_ready false: only the ready table holds it
KC_TEST(core_configfile_shared_tracker) { /* cf as above */ Config root = cf->read_main_config(); KC_CHECK_EQ(root.get_name(), std::string("printer")); KC_CHECK_EQ(root.getsection("sec").getint("opt").i, (int64_t)1);
  CHECK(cf->tracker().contains("sec", "opt")); CHECK(cf->settings().empty()); CHECK(cf->loaded().config != nullptr); }
KC_TEST(core_configfile_deprecation_warnings) { TestPrinter tp(""); auto r = tp.root("[sec]\nold: 1\n"); auto& w = r.cf->deprecations().status_warnings(); Config s = r.cfg.getsection("sec");   // F1 3.2 and 3.5 texts
  s.deprecate("old"); s.deprecate("old"); KC_CHECK_EQ(w.size(), (size_t)1); KC_CHECK_EQ(w[0].message, std::string("Option 'old' in section 'sec' is deprecated."));   // the same key and text twice: one record
  s.deprecate("old", std::string("x")); KC_CHECK_EQ(w.size(), (size_t)2); KC_CHECK_EQ(w[1].message, std::string("Value 'x' in option 'old' in section 'sec' is deprecated."));
  s.deprecate("absent"); KC_CHECK_EQ(w.size(), (size_t)2);   // an absent option adds nothing
  r.cf->runtime_warning("hello"); KC_CHECK_EQ(w.size(), (size_t)3); KC_CHECK_EQ(w[0].type, std::string("runtime_warning")); KC_CHECK_EQ(w[0].message, std::string("hello")); }   // runtime warnings come first
```
- [ ] **Step 2: Run to see it fail.** `UT 8 core_configfile_` fails to link (`undefined reference to ph::kc::ConfigFileObject::ConfigFileObject`).
- [ ] **Step 3: Implement** the constructor (registers `SAVE_CONFIG` through `printer.gcode().register_command` with owner `ConfigAutoSave.cmd_SAVE_CONFIG`, `when_not_ready` false, help `Overwrite config file and restart`; the handler throws `NotPortedError("ConfigAutoSave.cmd_SAVE_CONFIG", 4)`), a `ph::cfg::AccessTracker` and `DeprecationLog` member, `read_main_config` (a root `ph::cfg::ConfigWrapper` named `printer` over `loaded->config`, sharing both), `runtime_warning` and `deprecate` forwarding to the log, and `settings()` returning `settings_` (empty here; C.10 only fills it).
- [ ] **Step 4: Run to see it pass.** `UT 8 core_configfile_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: C.8 ConfigFileObject getters and tracker". **HO-1 point: the controller reviews C.1-C.8, checks that the `kc_p3_tests` `core_` run (`UT 8 core_`) ends `<n> passed, 0 failed, 0 skipped` and that `bash host/tools/kc_check_paths.sh` is ok on the committed tree, and merges into `stage2-core` as HO-1; when HO-G is in the branch the controller also runs `KG G4 --track p3 --branch --only 2,3` on `s3-core` as a check, not a wait.**

### Task C.9: `BoardPins`

**Files:**
- Create: `host/src/kc/printer/board_pins.cpp`, `host/src/kc/printer/board_pins.h` (private: the two factory declarations), `host/test/kc/p3/test_core_board_pins.cpp`
- Modify: `host/src/kc/printer/factories_core.cpp` (row `board_pins`)

**Interfaces:**
- Consumes: contract §6.1 row `board_pins`, F1 4.2 and `K/extras/board_pins.py:7-24`, F3 2.6 (`ph::cfg::load_board_pins(ConfigWrapper&, PinSpace&)`); `Printer::load_object`, `ChipRegistry`, `ConfigFileObject` (C.5, C.6, C.8).
- Produces: class `BoardPins` (`class_label` `PrinterBoardAliases`) and the row `{"board_pins", Implemented, load_config, load_config_prefix, "BoardPins"}` (both functions call the same constructor).

- [ ] **Step 1: Write the failing tests** (2). Setup: `TestPrinter tp("")`, `add_object("pins", make_shared<ChipRegistry>(tp.printer->pin_space()), lbl::AddPrinterObjects)`, `tp.printer->pins().register_chip("mcu", nullptr, ph::cfg::ChipKind::UartMcu)`, a `ConfigFileObject cf` over the text, stored as `configfile`, `Config root = cf->read_main_config()`:
```cpp
KC_TEST(core_board_pins_aliases_and_reserves) { /* text "[board_pins btt]\naliases: x_step=PE3, spare=<spare>\n" */ size_t n0 = tp.e_rows().size(); tp.printer->load_object(root, "board_pins btt", Printer::OnMissing::Raise, lbl::PrinterReadConfig);
  auto& rv = tp.printer->pins().get_pin_resolver("mcu"); KC_CHECK_EQ(rv.aliases().at("x_step"), std::string("PE3")); KC_CHECK_EQ(rv.reserved().at("spare"), std::string("<spare>"));   // board_pins.py:15-21
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"load_object|board_pins btt|Printer._read_config"})); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(tp.printer->registry().entries().back())), std::string("PrinterBoardAliases"));
  auto& it = cf->tracker().items(); KC_CHECK_EQ(it[0].first.second, std::string("mcu")); CHECK(it[0].second.kind == PyVal::Kind::Tuple && it[0].second.t.size() == 1 && it[0].second.t[0].s == "mcu"); KC_CHECK_EQ(it[1].first.second, std::string("aliases")); }   // getlist('mcu', ('mcu',)) first, then aliases
KC_TEST(core_board_pins_errors) { /* one text holding both sections: "[board_pins a]\nmcu: nosuch\naliases: p=q\n[board_pins b]\nmcu: mcu\n" */ std::string pe; try { tp.printer->load_object(root, "board_pins a", Printer::OnMissing::Raise, "S.s"); } catch (const PinError& e) { pe = e.what(); } KC_CHECK_EQ(pe, std::string("Unknown chip name 'nosuch'"));   // the kc PinError class (a ph::cfg::PinError that escaped translate_errors is not caught here and fails the test), with Klipper's text
  KC_CHECK_EQ(what_of([&] { tp.printer->load_object(root, "board_pins b", Printer::OnMissing::Raise, "S.s"); }), std::string("Option 'aliases' in section 'board_pins b' must be specified")); }
```
- [ ] **Step 2: Run to see it fail.** `UT 9 core_board_pins_` fails: test 1 with `Unable to load module 'board_pins btt'` (the row does not exist, so `load_object` raises it), test 2 with the same text for `board_pins a`; test 2 reads one config text that holds `[board_pins a]` and `[board_pins b]`.
- [ ] **Step 3: Implement** `BoardPins : Module` whose constructor calls `translate_errors([&]{ ph::cfg::load_board_pins(config.raw(), printer.pin_space()); })`, the two factories and the row in `register_core_factories`.
- [ ] **Step 4: Run to see it pass.** `UT 9 core_board_pins_` ends `2 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: C.9 board pins unit".

### Task C.10: The settings and objects writers and `check_unused_options`

**Files:**
- Create: `host/src/kc/chan/chan_cfg.cpp`, `host/test/kc/p3/test_core_settings.cpp`
- Modify: `host/src/kc/printer/configfile.cpp` (`check_unused_options`; `settings()` is C.8's), `host/include/ph/kc/configfile.h` (private members only)

**Interfaces:**
- Consumes: contract §4.8 (`check_unused_options`), §4.13 (`write_settings_jsonl`, `write_objects_jsonl`), §5.2 (formats and the `acc` and `file` rules), D17, D25; F1 3.3 and 3.5; F3 2.4 (`ph::cfg::check_unused(config, tracker, autosave, objects, report, settings)`, `Diag::klipper_first`, `klipper_text`); `ModuleRegistry::names()` (C.3), `json_pyval` (C.2).
- Produces: `ConfigFileObject::check_unused_options(Config&)`, which fills `settings_` (the `std::vector<SettingLine>` that C.8's `settings()` returns), `chan::write_settings_jsonl`, `chan::write_objects_jsonl`.

- [ ] **Step 1: Write the failing tests** (4). Except where a test builds its own, a helper builds `TestPrinter tp("")`, `cf` over a text, stores it as `configfile`, `Config root = cf->read_main_config()` (`tp.root(text)` does the same):
```cpp
KC_TEST(core_configfile_check_unused_texts) {   // klippy.py:127; configfile.py:430-452; first problem, section lower-cased
  /* text "[known]\na: 1\nb: 2\n[Ghost Town]\nq: 1\n"; read only known.a */ KC_CHECK_EQ(what_of([&] { cf->check_unused_options(root); }), std::string("Option 'b' is not valid in section 'known'")); CHECK(cf->settings().empty() && !cf->tracker().items().empty());   // a failure clears nothing
  /* read known.b too */ KC_CHECK_EQ(what_of([&] { cf->check_unused_options(root); }), std::string("Section 'ghost town' is not a valid config section"));
  tp.printer->registry().set("Ghost Town", std::make_shared<TestMod>("T")); KC_CHECK_EQ(what_of([&] { cf->check_unused_options(root); }), std::string("Section 'ghost town' is not a valid config section"));   // an object registered with capitals never matches (C17)
  tp.printer->registry().set("ghost town", std::make_shared<TestMod>("T")); KC_CHECK_EQ(what_of([&] { cf->check_unused_options(root); }), std::string("Option 'q' is not valid in section 'ghost town'"));   // the name is valid, the unread option is not
  root.getsection("Ghost Town").getint("q"); cf->check_unused_options(root); KC_CHECK_EQ(cf->settings().size(), (size_t)3); }   // known.a, known.b, ghost town.q
KC_TEST(core_configfile_settings_order) {   // contract 5.2: grouped by section at first access, acc = flat index, file = defined in some section of the merged config
  /* text "[known]\nb: 2\na: 1\n[Mixed Case]\nx: 1\n[other]\nz: 3\n"; reads in this order: known.b, other.z, known.a, known.c (default int 9), Mixed Case.x */ cf->check_unused_options(root); auto& s = cf->settings(); KC_CHECK_EQ(s.size(), (size_t)5);
  auto line = [&](size_t i) { return s[i].section + "|" + s[i].option + "|" + std::to_string(s[i].access_index) + "|" + (s[i].in_file ? "1" : "0"); };
  KC_CHECK_EQ(line(0), std::string("known|b|0|1")); KC_CHECK_EQ(line(1), std::string("known|a|2|1")); KC_CHECK_EQ(line(2), std::string("known|c|3|0")); KC_CHECK_EQ(line(3), std::string("other|z|1|1")); KC_CHECK_EQ(line(4), std::string("mixed case|x|4|1"));
  CHECK(cf->tracker().items().empty()); CHECK(s[2].value.kind == PyVal::Kind::Int && s[2].value.i == 9); }   // the tracker is cleared on success, as Klipper does
KC_TEST(core_configfile_settings_sources) {   // contract 5.2: the autosave block, [DEFAULT] and a repeated read (the c01-c04 scenarios depend on all three)
  const std::string auto_hdr = "\n#*# <---------------------- SAVE_CONFIG ---------------------->\n#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n";   // ph/cfg/autosave.h
  TestPrinter tp(""); auto r = tp.root("[DEFAULT]\ndopt: 4\n[sec]\nr: 1\n" + auto_hdr + "#*# [sec]\n#*# ao = 7\n#*# aunread = 8\n"); Config s = r.cfg.getsection("sec");
  s.getint("r"); s.getint("ao"); s.getint("dopt"); s.getint("twice", PyVal::integer(1)); s.getint("twice", PyVal::integer(2));   // aunread is never read
  r.cf->check_unused_options(r.cfg); auto& v = r.cf->settings();   // (a) an unread autosave option is no "Option 'aunread' is not valid" error and has no settings line
  KC_CHECK_EQ(v.size(), (size_t)4); auto line = [&](size_t i) { return v[i].option + "|" + std::to_string(v[i].access_index) + "|" + (v[i].in_file ? "1" : "0") + "|" + std::to_string(v[i].value.i); };
  KC_CHECK_EQ(line(0), std::string("r|0|1|1")); KC_CHECK_EQ(line(1), std::string("ao|1|1|7"));   // (b) an autosave-only option that is read: in_file true
  KC_CHECK_EQ(line(2), std::string("dopt|2|1|4"));   // (c) a [DEFAULT] option read through a section: in_file true
  KC_CHECK_EQ(line(3), std::string("twice|3|0|2")); }   // (d) one line at the first position, the last value; not in the file
KC_TEST(core_cfg_writers_shapes) { std::vector<SettingLine> v = {{"mcu", "serial", PyVal::str("/dev/example"), 0, true}, {"mcu", "baud", PyVal::integer(250000), 1, false}, {"stepper_x", "gear_ratio", PyVal::tuple({}), 57, false}, {"fan", "max_power", PyVal::real(1.0), 58, false}};   // the four shape lines of contract 5.2; `read_all(FILE*)` (rewind, read to the end into a std::string, fclose) sits in the anonymous namespace
  FILE* f = std::tmpfile(); chan::write_settings_jsonl(f, v);
  KC_CHECK_EQ(read_all(f), std::string("{\"i\":0,\"sec\":\"mcu\",\"opt\":\"serial\",\"ty\":\"str\",\"val\":\"/dev/example\",\"acc\":0,\"file\":true}\n" "{\"i\":1,\"sec\":\"mcu\",\"opt\":\"baud\",\"ty\":\"int\",\"val\":250000,\"acc\":1,\"file\":false}\n"
    "{\"i\":2,\"sec\":\"stepper_x\",\"opt\":\"gear_ratio\",\"ty\":\"tuple\",\"val\":[],\"acc\":57,\"file\":false}\n" "{\"i\":3,\"sec\":\"fan\",\"opt\":\"max_power\",\"ty\":\"float\",\"val\":{\"f\":\"0x1.0000000000000p+0\"},\"acc\":58,\"file\":false}\n"));
  ModuleRegistry r; r.add("gcode", std::make_shared<TestMod>("GCodeDispatch")); r.add("adc_temperature", nullptr); FILE* g2 = std::tmpfile(); chan::write_objects_jsonl(g2, r);
  KC_CHECK_EQ(read_all(g2), std::string("{\"i\":0,\"name\":\"gcode\",\"cls\":\"GCodeDispatch\"}\n" "{\"i\":1,\"name\":\"adc_temperature\",\"cls\":\"NoneType\"}\n")); }
```
- [ ] **Step 2: Run to see it fail.** `UT 10 core_configfile_check_unused` and `UT 10 core_cfg_` fail to link (`undefined reference to ph::kc::chan::write_settings_jsonl`).
- [ ] **Step 3: Implement** `check_unused_options`: copy `tracker().items()`; run `ph::cfg::check_unused(*loaded.config, tracker(), *loaded.autosave, printer.registry().names(), report, entries)` with a fresh `LoadReport`; when `report.klipper_first()` is set throw `ConfigError(klipper_text)` (no clear, `settings_` stays empty); else fill `settings_` (C.8 defined the accessor `settings()`: this task adds no definition of it) from `entries` in order, `access_index` = position of `(section, option)` in the copy, `in_file` = some section of `loaded.config->sections()` (the store that holds the merged autosave block; `[DEFAULT]` counts through `has_option`) has the ASCII-lower-cased name `section` and `has_option(name, option)`; then `tracker().clear()`. The writers: `write_settings_jsonl` one line per entry with keys `i sec opt ty val acc file`, `ty` from `type_tag`, `val` from `json_pyval`; `write_objects_jsonl` keys `i name cls` with `ModuleRegistry::class_of`.
- [ ] **Step 4: Run to see it pass.** `UT 10 core_configfile_` ends `6 passed, 0 failed, 0 skipped` (the three of C.8 and three of this task); `UT 10 core_cfg_` ends `1 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: C.10 settings and objects writers, check_unused_options".

### Task C.11: The start sequence, success path

**Files:**
- Modify: `host/src/kc/printer/printer.cpp` (`Printer::read_config`, `Printer::connect`, the `run` tail), `host/include/ph/kc/printer.h` (private members only)
- Create: `host/test/kc/p3/test_core_start.cpp`
- Modify: `host/test/kc/p3/test_core_printer.cpp` (`core_printer_callback_rows`, rewritten in Step 4)

**Interfaces:**
- Consumes: contract §4.11 "The start sequence" steps 1 to 4, 6 and 7 (the failure branches of step 5 and the ready-handler exception are C.12), D9, D32; F1 2.4; `ConfigFileObject` (C.8, C.10), `EventBus::run_loop` (C.3), the table hooks (C.7), `EventLog::config_end`, `KLog::size`.
- Produces: `Printer::read_config`, `Printer::connect` (steps 1-4, 6, 7), `Printer::run()` returning 0 after `config_end`; the test `core_start_takes_no_virtual_time` that the contract keeps.

- [ ] **Step 1: Write the failing tests** (3). Every test starts with `tp.poller.set_limit(1.0)` right after `TestPrinter tp(...)` (`VirtualPoller` has no limit by default, so a `run()` that never ends would spin on the node instead of failing). `rows` adds: the row `unit_a` of C.6 (its factory also registers `klippy:ready` owner `UnitA.ready` and reads `x` through `config.getint("x", PyVal::integer(1))`), an early hook `t_early_b` order 30 and `t_early_a` order 20 (each `add_object`s `t_b` / `t_a` with `by` `lbl::AddPrinterObjects` and reads `config.getsection("t_b").getint("v", PyVal::integer(0))` or `t_a`), a late hook `t_late` order 10 (`add_object("t_late", ...)` and a read, `config.getsection("t_late_sec").getint("w", PyVal::integer(0))`, as Klipper's late `toolhead` reads options of the printer section: a `check_unused_options` that ran before the late hooks would fail), added in the order b, a, late:
```cpp
KC_TEST(core_start_takes_no_virtual_time) { TestPrinter tp("[unit_a]\nx: 2\n", rows); tp.poller.set_limit(1.0); KC_CHECK_EQ(tp.printer->run(), 0); KC_CHECK_BITS_EQ(tp.clock.monotonic(), 0.0); KC_CHECK_BITS_EQ(tp.reactor.monotonic(), 0.0);   // contract Q2: a config phase takes 0 virtual seconds
  CHECK(tp.printer->config_done()); KC_CHECK_EQ(tp.printer->run_result(), std::string("config_done")); KC_CHECK_EQ(tp.printer->get_state_message().second, std::string("ready")); }
KC_TEST(core_start_row_order) { TestPrinter tp("[unit_a]\nx: 2\n[t_a]\nv: 1\n[t_b]\nv: 2\n[t_late_sec]\nw: 1\n", rows); tp.poller.set_limit(1.0); size_t n0 = tp.e_rows().size(); KC_CHECK_EQ(n0, (size_t)16); KC_CHECK_EQ(tp.printer->run(), 0);   // rows 0-15 are the construction rows of C.7
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"timer|unregister|ReactorCallback.invoke", "gcode_cmd|SAVE_CONFIG|ConfigAutoSave.cmd_SAVE_CONFIG", "add_object|pins|add_printer_objects", "add_object|t_a|add_printer_objects", "add_object|t_b|add_printer_objects",
    "load_object|unit_a|Printer._read_config", "event_handler|klippy:connect|UnitA.connect", "event_handler|klippy:ready|UnitA.ready", "load_hit|t_a|Printer._read_config", "load_hit|t_b|Printer._read_config", "add_object|t_late|add_printer_objects",
    "send_event|klippy:mcu_identify|", "invoke|klippy:connect|UnitA.connect", "invoke|klippy:ready|GCodeDispatch._handle_ready", "invoke|klippy:ready|GCodeIO._handle_ready", "invoke|klippy:ready|UnitA.ready", "config_end|1|"}));   // K rows so far: the one ready line
  KC_CHECK_EQ(std::string(tp.e_rows().back()), "{\"i\":" + std::to_string(tp.e_rows().size() - 1) + ",\"ev\":\"config_end\",\"k\":1}"); KC_CHECK_EQ(tp.k_rows().size(), (size_t)1);
  std::vector<std::string> names; for (auto& e : tp.printer->registry().entries()) names.push_back(e.name); KC_CHECK_EQ(names, (std::vector<std::string>{"gcode", "gcode_io", "configfile", "pins", "t_a", "t_b", "unit_a", "t_late"}));   // configfile is a direct store: no add_object row
  KC_CHECK_EQ(tp.printer->configfile().settings().size(), (size_t)4); }   // x, v, v, w (the late hook's read: an early check_unused would stop at "Section 't_late_sec' is not a valid config section")
KC_TEST(core_start_hook_order_and_hits) { /* tp: the config and the rows of the previous test */ tp.poller.set_limit(1.0); CHECK(tp.printer->run() == 0); auto e = evs(tp.e_rows());   // early hooks ascending by order (pins 10, t_a 20, t_b 30) before the section loop, late hooks after it
  auto at = [&](const std::string& s) { return std::find(e.begin(), e.end(), s) - e.begin(); }; for (const char* x : {"add_object|t_b|add_printer_objects", "load_object|unit_a|Printer._read_config", "add_object|t_late|add_printer_objects"}) CHECK(at(x) < (long)e.size());   // a missing row is index size(): it must not pass the order checks below
  CHECK(at("add_object|t_b|add_printer_objects") < at("load_object|unit_a|Printer._read_config")); CHECK(at("load_object|unit_a|Printer._read_config") < at("add_object|t_late|add_printer_objects")); }
```
- [ ] **Step 2: Run to see it fail.** `UT 11 core_start_` ends with `3 failed`: the three tests FAIL with `unexpected exception virtual time limit` (the empty `connect` never requests an exit, so the reactor idles and the limit of 1.0 virtual second that every `core_start_` test sets with `tp.poller.set_limit(1.0)` stops it; without the limit the run would spin to the job's time limit; a correct run never reaches the limit, a config phase takes 0 virtual seconds).
- [ ] **Step 3: Implement** `read_config` (2a to 2f of contract §4.11: store `ConfigFileObject` directly, `read_main_config`, the early hooks, the section loop over `config.get_prefix_sections("")` with `load_object(..., OnMissing::ReturnNull, lbl::PrinterReadConfig)` (the list is taken before the loop), the late hooks, `check_unused_options`) and `connect` (the callback body: `send_event("klippy:mcu_identify")`, `run_loop("klippy:connect", state is startup)`, `set_state(kMessageReady)`, `run_loop("klippy:ready", state is ready)`, then if the state is still ready `event_log().config_end(recorders().k.size())`, `config_done_ = true`, `request_exit("config_done")`); every body inside `try` blocks is C.12's, here none is needed.
- [ ] **Step 4: Run to see it pass.** `UT 11 core_start_` ends `3 passed, 0 failed, 0 skipped`. The real `connect` now runs inside the constructor's callback, so edit `core_printer_callback_rows` of C.6 in the same step: `run()` returns `0`, `run_result()` is `config_done` (the first request wins) and the assertion `ran` stays (the reactor's pass calls every due timer, `reactor.py:136-163`); the last assertion becomes the delta of an empty printer after `n0`: `evs(delta(tp, n0)) == {"timer|register|ReactorCallback.invoke" (ours, written at registration), "timer|unregister|ReactorCallback.invoke" (the constructor's callback), "gcode_cmd|SAVE_CONFIG|ConfigAutoSave.cmd_SAVE_CONFIG", "add_object|pins|add_printer_objects", "send_event|klippy:mcu_identify|", "invoke|klippy:ready|GCodeDispatch._handle_ready", "invoke|klippy:ready|GCodeIO._handle_ready", "config_end|1|", "timer|unregister|ReactorCallback.invoke" (ours, last: its callback runs in the same pass)}` (the same rows as `kc_run` on an empty home in C.14, without the 16 construction rows); then `UT 11 core_printer_` ends `9 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** (`git add` the four files: `host/src/kc/printer/printer.cpp`, `host/include/ph/kc/printer.h`, `host/test/kc/p3/test_core_start.cpp`, `host/test/kc/p3/test_core_printer.cpp`), subject "kc: C.11 start sequence, success path".

### Task C.12: The start sequence, failure branches

**Files:**
- Modify: `host/src/kc/printer/printer.cpp` (`Printer::connect`)
- Modify: `host/test/kc/p3/test_core_start.cpp`

**Interfaces:**
- Consumes: contract §4.11 steps 5 and 6 (the four texts, the ready-handler shutdown), §4.1 (first-error semantics), F1 2.5 (table of texts, measured); `Printer::set_state`, `invoke_shutdown`, `send_event` (C.6).
- Produces: the catch clauses of `Printer::connect`: `ConfigError` and `PinError` -> `what + "\n" + kMessageRestart`; `ProtocolError` -> `Protocol error` plus `klippy:notify_mcu_error`; `McuError` -> `MCU error during connect` plus the same event; any other `std::exception` (`NotPortedError` included) -> `Internal error during connect: <what>\n<restart>`; a `std::exception` from a ready handler -> `invoke_shutdown("Internal error during ready callback: <what>")`.

- [ ] **Step 1: Write the failing tests** (10) in `test_core_start.cpp`. The anonymous namespace holds `std::function<void()> g_throw`, `std::vector<Value> g_err`, `int g_calls`, `int g_rc` (the return value of the last `run()`), the factory `make_f` (reads `v` with `config.getint("v", PyVal::integer(0))`, the typed default that records the read without failing on a config that has no option, then calls `g_throw()`, returns a `TestMod`), the factory `make_c` (registers `klippy:connect` owner `T.conn` whose body calls `g_throw()` and `klippy:notify_mcu_error` owner `T.err` which stores `a.values` in `g_err`, returns a `TestMod`), `make_r` (a `klippy:ready` handler `T.rdy` calling `g_throw()`), `make_h` (two `klippy:connect` handlers `T.h1`, which calls `set_state("halt")` and counts in `g_calls`, and `T.h2`, which only counts) and `make_h2` (the same pair on `klippy:ready`, `T.r1` setting `"halt2"`, `T.r2`), `run_case(text, thrower)` (sets `g_throw`, clears `g_err`, builds a `TestPrinter` over `text` with the rows `unit_f`, `unit_c`, `unit_r`, `unit_h`, `unit_h2` (their factories above), calls `tp->poller.set_limit(1.0)` (a stuck run throws `virtual time limit` instead of spinning; a config phase takes 0 virtual seconds), calls `run()` once and keeps its return value in `g_rc`, returns the `std::unique_ptr<TestPrinter>`), `halted(tp, state, category)` (checks `g_rc == 4`, `run_result() == "error_exit"`, `!config_done()`, `get_state_message()` equals `(state, category)` and that no entry of `evs(tp.e_rows())` starts with `config_end|`) and `const std::string R = Printer::kMessageRestart`. One test per failure text (klippy.py:136-158, F1 2.5); each ends with `halted(*tp, <state>, "error")`:
```cpp
KC_TEST(core_start_failure_config_error) { auto tp = run_case("[unit_f]\n", [] { throw ConfigError("bad"); }); halted(*tp, "bad\n" + R, "error"); }   // from the section loop
KC_TEST(core_start_failure_pin_error) { auto tp = run_case("[unit_f]\n", [] { throw PinError("pe"); }); halted(*tp, "pe\n" + R, "error"); }
KC_TEST(core_start_failure_unknown_section) { auto tp = run_case("[nosuch_kind]\nq: 1\n", [] {}); halted(*tp, "Section 'nosuch_kind' is not a valid config section\n" + R, "error"); }   // no row, ReturnNull, then check_unused_options
KC_TEST(core_start_failure_std_exception) { auto tp = run_case("[unit_c]\n", [] { throw std::runtime_error("x"); }); halted(*tp, "Internal error during connect: x\n" + R, "error"); }   // from a klippy:connect handler
KC_TEST(core_start_failure_not_ported) { auto tp = run_case("[unit_c]\n", [] { throw NotPortedError("A.b", 3); }); halted(*tp, "Internal error during connect: A.b: plan 3\n" + R, "error"); }
KC_TEST(core_start_failure_command_error) { auto tp = run_case("[unit_c]\n", [] { throw CommandError("c"); }); halted(*tp, "Internal error during connect: c\n" + R, "error"); }
KC_TEST(core_start_failure_protocol_error) { auto tp = run_case("[unit_c]\n", [] { throw ProtocolError("p"); }); halted(*tp, "Protocol error", "error");
  KC_CHECK_EQ(g_err.size(), (size_t)2); KC_CHECK_EQ(std::get<std::string>(g_err[0]), std::string("Protocol error")); KC_CHECK_EQ(std::get<std::string>(g_err[1]), std::string("p"));   // values {message, what}
  auto d = evs(tp->e_rows()); CHECK(std::find(d.begin(), d.end(), "send_event|klippy:notify_mcu_error|") != d.end()); }
KC_TEST(core_start_failure_error_of_the_mcu) { auto tp = run_case("[unit_c]\n", [] { throw McuError("m"); }); halted(*tp, "MCU error during connect", "error");
  KC_CHECK_EQ(g_err.size(), (size_t)2); KC_CHECK_EQ(std::get<std::string>(g_err[0]), std::string("MCU error during connect")); KC_CHECK_EQ(std::get<std::string>(g_err[1]), std::string("m")); }
KC_TEST(core_start_ready_handler_error) { auto tp = run_case("[unit_r]\n", [] { throw std::runtime_error("r"); }); auto d = evs(tp->e_rows());   // klippy.py:165-168
  CHECK(std::find(d.begin(), d.end(), "shutdown|Internal error during ready callback: r|") != d.end()); CHECK(tp->printer->is_shutdown());
  KC_CHECK_EQ(tp->printer->get_state_message().first, std::string("Internal error during ready callback: r")); KC_CHECK_EQ(tp->printer->get_state_message().second, std::string("shutdown")); CHECK(!tp->printer->config_done()); KC_CHECK_EQ(g_rc, 4); }   // run() ran once, in run_case: invoke_shutdown requested error_exit, and a second run() would restart the idle loop
KC_TEST(core_start_stops_when_state_changes) { g_calls = 0; auto tp = run_case("[unit_h]\n", [] {});   // klippy.py:132-135: unit_h registers two klippy:connect handlers, T.h1 calls printer.set_state("halt") and counts, T.h2 only counts
  KC_CHECK_EQ(g_calls, 1); for (auto& s : evs(tp->e_rows())) CHECK(s != "invoke|klippy:connect|T.h2"); halted(*tp, "halt", "error");
  g_calls = 0; auto t2 = run_case("[unit_h2]\n", [] {}); KC_CHECK_EQ(g_calls, 1); halted(*t2, "halt2", "error"); }   // unit_h2: the same pair on klippy:ready (T.r1 sets "halt2"); the loop stops and no config_end row exists
```
- [ ] **Step 2: Run to see it fail.** `UT 12 core_start_failure` fails (an uncaught `ConfigError` escapes `Printer::run`: `FAIL core_start_failure_config_error: unexpected exception bad`).
- [ ] **Step 3: Implement** the clauses in the order `ConfigError`, `PinError`, `ProtocolError` (catches `EnumerationError` too), `McuError`, `std::exception`; each calls `set_state` and returns; the `notify_mcu_error` event carries `values {msg, what}`; a `FiberKilled` is not a `std::exception` and passes. The ready loop sits in its own `try` whose handler calls `invoke_shutdown`.
- [ ] **Step 4: Run to see it pass.** `UT 12 core_start_` ends `13 passed, 0 failed, 0 skipped` (the three of C.11 and ten of this task).
- [ ] **Step 5: Commit**, subject "kc: C.12 start sequence failure branches".

### Task C.13: `FixedHostEnv` and `run_config_phase`

**Files:**
- Modify: `host/src/kc/run/run.cpp`, `host/src/kc/run/fixed_hostenv.cpp`, `host/include/ph/kc/fixed_hostenv.h` (private members only; `run.h` has none and is not touched)
- Create: `host/test/kc/p3/test_core_run.cpp`

**Interfaces:**
- Consumes: contract §4.7 (`FixedHostEnv`), §4.14 (`RunOptions`, `RunReport`, exit codes, the files and `meta.json`), D33, D44; `ph::cfg::load_main_config`, `Overrides`, `classify`, `py_first_word`, `Dictionary::load_json` (`dictionary.h`), `write_m_jsonl`, `VirtualPoller::set_limit` (T0.13), `Printer::run`, `Recorders`; `TestHostEnv` (`p3_testenv.h`).
- Produces: `FixedHostEnv(const std::string& pi_dir)`; `run_config_phase`. Choices the contract leaves open, pinned here: with no sink `m.jsonl` is written empty and no `m2.jsonl`; exit 4 writes the files too (`meta.json` `"end":"error_exit"`), exits 3 and 5 write nothing; `RunReport::diags` holds the `text` of every diag in order; the dictionary of a sink is `opt.dictionary_json` under `""` for the sink named `mcu`, else under the sink's name.

- [ ] **Step 1: Write the failing tests** (8) in `test_core_run.cpp` (a `mkdtemp` directory below `/tmp` for `out_dir`; a `TestHostEnv env`; the table is `register_core_factories` plus rows `unit_a` (as C.11), `unit_s` (below) and `unit_out` (status `Out`, a factory that reads nothing and returns a module)):
```cpp
KC_TEST(core_run_ready_startable) { env.put("printer_data/config/printer.cfg", "[unit_a]\nx: 2\n"); RunReport rep; RunOptions o; o.scenario_id = "t"; o.out_dir = dir; KC_CHECK_EQ(run_config_phase(o, env, table, rep), 0); CHECK(rep.loaded && rep.startable && rep.ready); KC_CHECK_EQ(rep.state, std::string(Printer::kMessageReady));
  /* e.jsonl, k.jsonl, settings.jsonl, objects.jsonl have n_e, n_k, n_cfg, n_obj lines; m.jsonl exists and is empty (no sink); no m2.jsonl; meta.json is exactly
     {"scenario":"t","mode":"core","end":"config_done","startable":true,"n":{"m":0,"m2":0,"e":<n_e>,"k":1,"cfg":<n_cfg>,"obj":<n_obj>}}\n */ }
KC_TEST(core_run_not_startable_exit_1) { /* text "[unit_out]\n" */ KC_CHECK_EQ(run_config_phase(o, env, table, rep), 1); CHECK(rep.loaded && rep.ready && !rep.startable); /* channels written; meta.json has "startable":false */ }   // D33: a row with status Out is not waived
KC_TEST(core_run_load_failed_exit_3) { /* no printer.cfg in env */ KC_CHECK_EQ(run_config_phase(o, env, table, rep), 3); CHECK(!rep.loaded && !rep.diags.empty()); KC_CHECK_EQ(rep.diags[0], std::string("Unable to open config file /home/pi/printer_data/config/printer.cfg")); /* the out directory holds no file */ }   // F3 2.1 failure contract
KC_TEST(core_run_state_error_exit_4) { /* text "[unit_a]\nx: 2\n[nosuch_kind]\nq: 1\n" */ KC_CHECK_EQ(run_config_phase(o, env, table, rep), 4); CHECK(!rep.ready); CHECK(rep.state.rfind("Section 'nosuch_kind' is not a valid config section\n", 0) == 0); /* meta.json holds "end":"error_exit"; settings.jsonl is empty */ }
KC_TEST(core_run_limit_maps_to_exit_5) { /* a test row whose klippy:ready handler runs printer.reactor().pause(printer.reactor().monotonic() + 5.0); o.max_virtual_s = 1.0 */ KC_CHECK_EQ(run_config_phase(o, env, table, rep), 5); /* nothing written */ }   // contract 4.14, T0.13
KC_TEST(core_run_crlf_config_equals_lf) {   // review focus 1: the owner edits printer.cfg on other machines; Klipper reads it in text mode (universal newlines), so CRLF text and LF text are the same config
  // the table also holds the row `unit_s` (a factory that reads the string option `s` with `config.get("s")`: a CR kept in a string value cannot be hidden by a number parser); the helpers `run_text(text)` (fresh `TestHostEnv`, `printer.cfg` = text, `mkdtemp` out directory, `run_config_phase` with the table, exit 0 checked, returns the directory) and `slurp(path)` sit in the anonymous namespace
  const std::string lf = "# c\n[unit_s]\ns: abc\n\n", crlf = "# c\r\n[unit_s]\r\ns: abc\r\n\r\n"; std::string d1 = run_text(lf), d2 = run_text(crlf);   // a CRLF comment line and a CRLF blank line too
  for (const char* f : {"e.jsonl", "k.jsonl", "settings.jsonl", "objects.jsonl", "meta.json"}) KC_CHECK_EQ(slurp(d1 + "/" + f), slurp(d2 + "/" + f));
  std::string st = slurp(d2 + "/settings.jsonl"); CHECK(st.find('\r') == std::string::npos && st.find("\\r") == std::string::npos); CHECK(st.find("\"opt\":\"s\",\"ty\":\"str\",\"val\":\"abc\"") != std::string::npos); }
  // The CR handling belongs to `ph::cfg::load_main_config`; if this test fails there, stop and report: a fix is an additive edit of a `ph_cfg` file and needs a line in `host/tools/kc_path_exceptions.txt`, which only the controller adds
KC_TEST(core_fixedhostenv_constants) { /* mkdtemp dir D */ FixedHostEnv fe(D); KC_CHECK_EQ(fe.home(), std::string("/home/pi")); std::string t; CHECK(fe.read_proc_meminfo(t) && t.empty()); CHECK(!fe.read_host_temperature("/x", t)); KC_CHECK_EQ(fe.expanduser("~/a"), std::string("/home/pi/a")); }
KC_TEST(core_fixedhostenv_symlink) { /* D/printer_data/config/printer.cfg holds "#x\n"; D/real/a.cfg holds "[s]\n"; symlink D/printer_data/config/RatOS -> D/real */ FixedHostEnv fe(D); std::string o; KC_CHECK_EQ(fe.vfs().read("/home/pi/printer_data/config/RatOS/a.cfg", o, 1 << 16), ph::cfg::kFsOk); KC_CHECK_EQ(o, std::string("[s]\n")); }   // D34
```
- [ ] **Step 2: Run to see it fail.** `UT 13 core_run_` fails (`run_config_phase` returns 2: `FAIL core_run_ready_startable: 2 != 0`); `UT 13 core_fixedhostenv_` fails the same way on empty reads.
- [ ] **Step 3: Implement** `FixedHostEnv` (a `ph::cfg::Vfs` with `DirBackend(pi_dir)` mounted at `/home/pi`, source and sink) and `run_config_phase` in the order of the comment of contract §4.14 (load, `Overrides` waiving every Implemented or Stub row with `ported in ph_kc: <unit>`, `classify`, exit 3 on `!loaded()` with the diag texts; `VirtualClock`, empty `Feed`, `VirtualPoller` with `set_limit`, `Reactor`, `Recorders`, `Printer` with a `StartArgs sa` whose `debuginput` is true and whose `dictionary_json` is filled from `opt.dictionary_json` entry by entry (`for (const auto& kv : opt.dictionary_json) sa.dictionary_json.emplace(kv.first, kv.second);`: `StartArgs::dictionary_json` is a `std::map<std::string,std::string,std::less<>>` (contract 4.11) and `RunOptions::dictionary_json` a `std::map<std::string,std::string>` (4.14), so the maps differ in their comparator, there is no implicit conversion and `StartArgs{true, opt.dictionary_json}` does not compile), `run()`; a `std::runtime_error` whose `what()` is `virtual time limit` is exit 5, anything else propagates; `startable` = `report.startable()` and every present kind (first word of each section name) has a table row that is not Out; `ready` = the state text equals `kMessageReady`; the files of §5, `meta.json` as the test shows; return 0, 1 or 4).
- [ ] **Step 4: Run to see it pass.** `UT 13 core_run_` ends `6 passed, 0 failed, 0 skipped`; `UT 13 core_fixedhostenv_` ends `2 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: C.13 FixedHostEnv and run_config_phase".

### Task C.14: The `kc_run` CLI

**Files:**
- Modify: `host/src/kc/run/kc_run_main.cpp` (the only file that includes nlohmann)

**Interfaces:**
- Consumes: contract §4.14 (CLI, files, last stdout line, exit codes); `run_config_phase`, `FixedHostEnv` (C.13), `full_factory_table()`, `all_labels()`; the scenario files' keys `id`, `dict`, `rpi_dict` (`host/test/kc/scenarios/*/*.json`: `"dict": "skr2"`, `"rpi_dict": "linux"`).
- Produces: the tool `kc_run`: `--pi`, `--out`, `--scenario`, `--inputs` (default `$KC_INPUTS`), `--dict F` and `--dict rpi=F` (repeatable), `--max-virtual-s`, `--list-labels`; a scenario value `dict` or `rpi_dict` is read from `<inputs>/dict/<value>.dict` into `RunOptions::dictionary_json` under `""` and `"rpi"`; a scenario without `dict` has no dictionary. Exit 2 and a usage line on stderr for a missing `--pi` or `--out`, an unreadable dictionary or scenario or an unknown flag. Last stdout line `kc_run: <id> config phase done: objects=<n> settings=<n> events=<n> k=<n> m=<n> m2=<n> startable=<true|false>` for exits 0 and 1, `kc_run: <id> FAIL: <first line of the state text, else the first diagnostic, else virtual time limit>` for 3, 4 and 5.

- [ ] **Step 1: Write the failing check** (a cluster command; no test file exists for a CLI). `JV JT --name s2-p3-core-c14 --target kc_run --run './kc_run --list-labels | head -n 2; ./kc_run --out /tmp/s2c14; echo "exit=$?"'`. Expected after the change: the first line `label <anon>`, a second line starting `label `, then a usage message and `exit=2`.
- [ ] **Step 2: Run it to see it fail.** The skeleton prints `kc_run: not implemented` and `exit=2`, with no `label ` line.
- [ ] **Step 3: Implement** the argument parser, the dictionary and scenario readers (nlohmann for the scenario, plain files for the dictionaries), `--list-labels` (one `label <text>` line per `all_labels()` entry, exit 0 before any other flag is checked), the call `run_config_phase(opt, fixed_env, full_factory_table(), report)` and the last line; no other file includes nlohmann.
- [ ] **Step 4: Run to see it pass, with a real run** on an empty private home, on `s3-core`, whose mcu, motion and misc factory functions in `full_factory_table()` are still the skeleton's empty bodies (any real mcu or toolhead hook fails an empty `printer.cfg` and the real webhooks hook adds an object and a row, so the numbers below hold only here; `\042` is the double quote for `printf`). `JV JT --name s2-p3-core-c14 --target kc_run --run 'rm -rf /tmp/s2c14; mkdir -p /tmp/s2c14/pi/printer_data/config; : > /tmp/s2c14/pi/printer_data/config/printer.cfg; printf "{\042id\042:\042t\042}" > /tmp/s2c14/t.json; ./kc_run --pi /tmp/s2c14/pi --out /tmp/s2c14/out --scenario /tmp/s2c14/t.json; echo "exit=$?"; LC_ALL=C ls -1 /tmp/s2c14/out; ./kc_run --pi /tmp/s2c14/pi --out /tmp/s2c14/out --scenario /tmp/s2c14/t.json --dict /nonexistent; echo "exit=$?"'` prints `kc_run: t config phase done: objects=4 settings=0 events=23 k=1 m=0 m2=0 startable=true` (objects `gcode`, `gcode_io`, `configfile`, `pins`; the 23 rows are the 16 construction rows, `timer unregister`, `SAVE_CONFIG`, `add_object pins`, `send_event klippy:mcu_identify`, the two ready `invoke` rows and `config_end`), then `exit=0`, then the listing, one name per line in this order (`ls -1` under `LC_ALL=C`; the order of `m.jsonl` and `meta.json` depends on the locale otherwise): `e.jsonl`, `k.jsonl`, `m.jsonl`, `meta.json`, `objects.jsonl`, `settings.jsonl`, then a usage line and `exit=2` for the unreadable dictionary. That `JV` run is the proof of `kc_run`; the G4 stage waits for HO-G (before it `g4.sh` is a header comment and a stage prints `[FAIL: stage not implemented]`): when `command grep -c g4_branch_stages host/tools/kc_gate/g4.sh` prints a number above 0, `KG G4 --track p3 --branch --only 2` also prints `g4 build glibc: kc_run [ok]`; otherwise C.16 reruns it.
- [ ] **Step 5: Commit**, subject "kc: C.14 kc_run CLI". **HO-3 point: the controller reviews C.9-C.14, checks that `UT 14 core_` ends `<n> passed, 0 failed, 0 skipped` (every core test of C.1 to C.14, with the Step 4 run above as the proof for `kc_run`) and that `bash host/tools/kc_check_paths.sh` is ok on the committed tree, and merges into `stage2-core` as HO-3 (gate, motion, io and misc then use `run`); when HO-G is in the branch the controller also runs `KG G4 --track p3 --branch --only 2,3` as a check, not a wait.**

### Task C.15: PV3, the reactor edges `Printer::run` meets

**Files:**
- Modify: `host/src/kc/rt/reactor.cpp`, `host/include/ph/kc/reactor.h` (the one declaration `bool loop_running() const`, which Changes entry 10 allows)
- Create: `host/test/kc/p3/test_core_pv3.cpp`

**Interfaces:**
- Consumes: contract §3.3 row `reactor.cpp` and ASB (PV3), plan 1's final review PV3 (the two probed differences from `reactor.py`); **The amendment of §3.3 that allows the edit (D35 says the Reactor stays unchanged, §3.3 says an edit is an amendment first) is the contract's Changes entry "PV3 reactor edit", in the contract before any worktree exists; Step 3 may start.** `Reactor::pause`, `sys_pause`, `Mutex::lock`.
- Produces: `sys_pause` throws `std::logic_error` for `waketime >= kNever`; `Mutex::lock` outside a loop throws `std::logic_error` instead of waiting (it asks the new accessor `Reactor::loop_running()`, true while a dispatch fiber exists, before it queues); `pause()` after an exception ended `run()` returns the waketime at once with the clock untouched (Python's switch into a dead greenlet).

- [ ] **Step 1: Write the failing tests** (3), each on a standalone `VirtualClock clock{0.0}; Feed feed{0.0, {}, kNever}; VirtualPoller poller{clock, &feed, -1}; Reactor reactor{clock, poller};`:
```cpp
KC_TEST(core_pv3_sys_pause_never) { KC_CHECK_EQ(what_of([&] { reactor.pause(kNever); }), std::string("pause(NEVER) outside a loop")); /* the type is std::logic_error; Python raises OverflowError here */ KC_CHECK_BITS_EQ(clock.monotonic(), 0.0); }   // before: the clock advances to 1e16
KC_TEST(core_pv3_mutex_lock_outside_loop) { Mutex m(reactor, true); KC_CHECK_EQ(what_of([&] { m.lock(); }), std::string("Mutex::lock outside a loop")); /* std::logic_error */ KC_CHECK_BITS_EQ(clock.monotonic(), 0.0); }   // before: lock() of a held mutex queues and loops for ever (not run in Step 2)
KC_TEST(core_pv3_pause_after_failed_run) { reactor.register_callback([](double) -> Value { throw std::runtime_error("boom"); }); KC_CHECK_EQ(what_of([&] { reactor.run(); }), std::string("boom"));
  double r = 0; CHECK(what_of([&] { r = reactor.pause(0.51); }).empty()); KC_CHECK_BITS_EQ(r, 0.51); KC_CHECK_BITS_EQ(clock.monotonic(), 0.0); }   // final review probe: Python returned 0.51 with the clock untouched; before: std::logic_error "switch_to on a dead fiber"
```
- [ ] **Step 2: Run to see it fail.** Only `UT 15 core_pv3_sys` and `UT 15 core_pv3_pause` run here, and each ends with its test failed (the summary line reports `1 failed`): the first with an empty text and a clock at 1e16, the second with the logic_error text above. `core_pv3_mutex_lock_outside_loop` is not run in Step 2: before the fix `Mutex::lock` of a held mutex loops for ever (`pause(kNever)` returns at once and `next_pending_` is never set), and the clock moves by `sys_pause`, not by the poller, so no poller limit stops it.
- [ ] **Step 3: Implement** the three changes in `reactor.cpp` (`sys_pause` throws `std::logic_error("pause(NEVER) outside a loop")` for `waketime >= kNever`; `Mutex::lock` checks for a running loop itself before it queues, through `Reactor::loop_running()` (declared in `reactor.h`, `g_dispatch_ != nullptr`; the accessor is allowed by Changes entry 10), and throws `std::logic_error("Mutex::lock outside a loop")` when none runs; `pause` treats a dead `g_dispatch_` as "return the waketime"); no other behaviour changes, so `kc_p2_tests` stays as it is.
- [ ] **Step 4: Run to see it pass.** `UT 15 core_pv3_` ends `3 passed, 0 failed, 0 skipped`; then the reactor suites of plan 1 still pass: `JW JT --name s2-p3-core-c15-p2 --target kc_p2_tests --run './kc_p2_tests'` ends `<k> passed, 0 failed, 0 skipped` with k = 67 (`kc_p2_tests` ends `67 passed, 0 failed, 0 skipped`: the 61 of plan 1 plus six new tests, recorded by base T0.13 Step 4 in the `reactor suite total` section of `docs/dev/kc-as-built-p3-base.md`); `KG G3 --track p3 --only 1,2,4,5,8` ends `gate: stages 1,2,4,5,8 done (partial run, no verdict)` with no `[FAIL` (stage 7, `paths`, fails on the uncommitted tree, so it waits for Step 6).
- [ ] **Step 5: Commit**, subject "kc: C.15 PV3 reactor edges".
- [ ] **Step 6: The guard on the committed tree.** `KG G3 --track p3 --only 7` ends `gate: stages 7 done (partial run, no verdict)` with the `paths` lines `[ok]` and no `[FAIL`.

### Task C.16: Merge-readiness check and the core as-built note

**Files:**
- Create: `docs/dev/kc-as-built-p3-core.md`

**Interfaces:**
- Consumes: contract §2.1 row `core` ("Must pass before merge"), §8.2 (stage lines), §8.3 (row `s3-core`, the partial notes), §5.5 `labels`, §4.4; **HO-G merged into this branch** (check: `command grep -c g4_branch_stages host/tools/kc_gate/g4.sh` prints a number above 0); every task of this section.
- Produces: the verdict of the core gate; `docs/dev/kc-as-built-p3-core.md` (the frozen interfaces as built, measured numbers, deviations).

- [ ] **Step 1: Clean tree and the label check.** `git status --short` prints nothing. Collect: `KN --name s2-p3-core-labels -- 'python host/tools/kc_cmp/kc_cmp.py labels --cut config --ref host/test/kc/ref/c00' > host/test/kc/out/core-ref-labels.txt` and `JV JT --name s2-p3-core-krunlabels --target kc_run --run './kc_run --list-labels' > host/test/kc/out/core-table-labels.txt` (both gitignored); then `command grep '^label ' host/test/kc/out/core-ref-labels.txt | sort -u > host/test/kc/out/core-ref.txt` and the same for the table file to `host/test/kc/out/core-tab.txt`, and `comm -13 host/test/kc/out/core-tab.txt host/test/kc/out/core-ref.txt | command grep -E '^label (GCodeDispatch\.|GCodeIO\.|ConfigAutoSave\.|Printer\.|ReactorCallback\.|<anon>|add_printer_objects|add_early_printer_objects|load_config)'` must print nothing (every core-owned label of the c00 config phase is in `kLabelsCore`; the labels of `MCU.`, `ToolHead.` and the other tracks are theirs).
- [ ] **Step 2: Run the branch gate** (the controller's `core` row): `KG G4 --track p3 --branch`. It must print, with no `[FAIL` line: `g4 inputs: 32 scenarios [ok]`, `g4 inputs: refs.sha256 holds 32 scenario keys [ok]`, `g4 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]`, `g4 inputs: 32 references hold settings.jsonl and objects.jsonl [ok]`, `g4 build musl: kc_p3_tests [ok]`, `g4 build glibc: kc_run [ok]`, `g4 unit core: <n> passed, 0 failed, 0 skipped [ok]` (n = the 4 base tests plus the 69 of C.1 to C.15, so 73: the list of the build, `JW JT --name s2-p3-core-list --target kc_p3_tests --run './kc_p3_tests --list' > host/test/kc/out/core-list.txt`, filtered on the laptop by `command grep -c '^core_' host/test/kc/out/core-list.txt`, prints n), `g4 pi: 32 private homes built [ok]`, `g4 san unit: <n> passed, 0 failed, 0 skipped [ok]` and the shared lines of stages 10 (`paths`) and 11 (`old`); stages 5 to 8 and the `kc_run` part of 9 print the partial note `needs mcu motion io misc`; the last line is `GATE G4: PASS (partial: ` followed by those notes. A stage that prints no `[ok]` fails.
- [ ] **Step 3: Write the as-built note** `docs/dev/kc-as-built-p3-core.md`: (1) frozen interfaces as built: every public name of contract §4.1-§4.11, §4.13, §4.14 with any deviation (the private header `host/src/kc/printer/board_pins.h`, the label constants added to `kLabelsCore`, with their identifiers; the event arguments of `klippy:notify_mcu_error` and `klippy:notify_mcu_shutdown`, which are dicts in Klipper (`{"error": text}`; `{"reason", "mcu", "event_type"}`): the kc event carries the error text as `values[1]` and drops the shutdown details, and plan 4 widens `EventArgs` when it ports `error_mcu`); (2) measured numbers: the core test count n of Step 2, `kc_run` on the empty home (`objects=4 settings=0 events=23 k=1`, valid only while the mcu, motion and misc factory functions of `full_factory_table()` are the skeleton's empty bodies: record this condition beside the numbers), the exit-code test names, the three PV3 results; (3) the choices of C.13 (empty `m.jsonl` with no sink, files written on exit 4, `diags` text) and the order of the 16 construction rows; (4) the shells (`GCodeDispatch._handle_disconnect`, `GCodeDispatch.wait_done`, `GCodeDispatch.request_restart` and `ConfigAutoSave.cmd_SAVE_CONFIG`: `NotPortedError`, plan 4); (5) open items for the controller (`Printer::run` stops at the marker, so the second `reactor.run()` of `klippy.py:181-184` is plan 4). The note names no person, no LAN address and no Wi-Fi name: `command grep -n -i -E 'jose[p]h|@|[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+|wi-?fi' docs/dev/kc-as-built-p3-core.md` prints nothing.
- [ ] **Step 4: Commit the note** (`git add docs/dev/kc-as-built-p3-core.md`, subject "kc: C.16 core as-built note"), then rerun only the paths stage on the committed tree: `KG G4 --track p3 --branch --only 10` prints no `[FAIL` and ends `gate: stages 10 done (partial run, no verdict)`. The controller merges `s3-core` into `stage2-core`.
