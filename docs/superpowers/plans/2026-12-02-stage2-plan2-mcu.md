# Stage 2 Plan 2, mcu track (Dictionary amendment, McuModel family, config API, oid objects)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the `McuModel` family of ph_kc so that every oid-allocating object produces Klipper's config stream byte for byte.

**Architecture:** The `Dictionary` amendment comes first (C8), then `ClockFile`, `McuModel` (identify, config API, `_connect`), the command wrappers and the oid objects (digital out, PWM, ADC, trsync, endstop), the step-queue plumbing and the full bare-config stream test; U.12 closes milestone A (HO-2).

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

## Track mcu

Branch `s3-mcu` in `/home/joseph/klipper-esp32-full/wt-s3-mcu` (contract §2.1), forked at HO-0 from `stage2-core` (base merged: skeleton, `p3_testenv.h`, re-keyed references). The track delivers the `Dictionary` amendment (U.1, C8), `ClockFile`, `McuModel` (construction, early hook `mcu`, identify, config API, connect), `CommandWrapper`, `QueryCommand`, the four pin objects, `McuTrsync`, `TriggerDispatch`, `McuEndstop` and the `mcu` label array. U.1 needs no hand-off; U.2 to U.12 build and run `Printer`-based tests, so **HO-1 (core milestone A) must be merged into `s3-mcu` before U.2 starts**; U.13 needs **HO-G**.
Milestone A is U.1 to U.12. **After U.12 is committed, `UT mcu_` ends `72 passed, 0 failed, 0 skipped` and `bash host/tools/kc_check_paths.sh` is ok on the committed tree the controller performs HO-2** (motion, io and misc wait on it: they need `create_oid`, `register_config_callback`, `register_stepqueue`, `lookup_command`, `setup_pin` and the pin objects). U.13 is the merge-readiness check and the as-built note; HO-2 does not wait for it. The gate that closes the track is the `mcu` row of contract §2.1 (`kc_gate.sh G4 --track p3 --branch`: stages 1, 2, 3 (group `mcu`), 4, 9 (unit part), 10, 11 `[ok]`, the rest partial `needs motion io misc`; plus `kc_p1_tests dict_` through G1 `--only 1,2`).

Track conventions (every task). Every command typed on the laptop says `command grep` (grep is aliased to ugrep; plain `grep` appears only inside script texts and cluster run strings). Cluster jobs only; the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash` self-tests that compile nothing and text filters (`grep`, `sed`, `awk`, `cmp`, `diff`, `sort`, `wc`); never python, cmake, ninja, a compiler or a test executable on the laptop. Run from `/home/joseph/klipper-esp32-full/wt-s3-mcu`. Textual shorthands (write the expansion literally, with any `VAR=value` prefix in front): `JT` = `host/tools/jogelab-test.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000` (musl: every unit run, contract §2.4); `UT <filter>` = `JW JT --name s2-p3-mcu-unit --target kc_p3_tests --run "./kc_p3_tests <filter>"` (job names start `s2-p3-mcu-`; a rerun of the name is incremental); `KG` = `GATE_PREFIX=s2-p3-mcu- bash host/tools/kc_gate.sh`. A unit run passes when the output after `----- run output -----` ends `<k> passed, 0 failed, 0 skipped` with k the count the step names (exit 77 and any `SKIP` are failures); every Step 4 runs the whole prefix `mcu_`, so k is cumulative and earlier tasks stay green. A "see it fail" run is a build that stops with `undefined reference` to the symbol of the task unless the step says otherwise. A Python `unittest` run (none in this track) passes only when its last line is exactly `OK`; any `skipped` is a failure. Test names are `mcu_<unit>_<behaviour>`: `mcu_` once, at position 0, and none of `core_ io_ misc_ motion_` anywhere (so `ratio`, `scenario`, `score` are not used in a name); every helper sits in an anonymous namespace (contract §3.9); sources start `// SPDX-License-Identifier: GPL-3.0-only`. Texts: `[c00]`, `[m01]` are the frozen references (`m.jsonl` `text` fields), `F1 5.3` a fact-sheet section; tests assert them by the encoded bytes (`sent_equals`, U.3), never by decoded text, because the references hold the Python text. Contract rules 4, 6 and 7 hold for every code text (no marker word; no rule-6 word in `host/include/ph/kc` or `host/src/kc`: say "real" for a double, `get_constant_float` is the contract's name, no `sleep`, no `time(` except `print_time(` and `set_time(`; no `catch (...)`; no personal name, LAN address or Wi-Fi name). Run strings contain no single quote. Commits: `git commit -m "<subject>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed; subjects start `kc: U.<n>`. The duplication of fixtures and test doubles in `p3_testenv.h`, `mcu_testenv.h`, `motion_testenv.h` and `test_io_util.h` is mandated by contract §3.9 and Changes entries 14, 16, 17 and 41 (one test executable, anonymous-namespace helpers, one owner per file); this track's as-built note (U.13) lists its doubles.

### Task U.1: Dictionary amendment (C8)

**Files:**
- Modify: `host/include/ph/kc/dictionary.h`, `host/src/kc/codec/dictionary.cpp`
- Create: `host/test/kc/p3/test_mcu_dictionary.cpp`

**Interfaces:**
- Consumes: the five throwing stubs of the skeleton (`std::logic_error("Dictionary::<name>: HO-2")`, contract §3.1); `testdata::kSkr2DictJson` (`host/test/kc/golden/skr2_dict.h`, copied into the worktree, not in git); `CommandEncoder` (`cmdenc.h`).
- Produces: `config_str`, `constants`, `enum_exists`, `enum_key_exact`, `enumeration` exactly as contract §4.12 (additive; `kc_p1_tests dict_` stays green: 10 tests, `kc-as-built-p1.md`); used by U.4 (reserved pins, constants), by io's `bus.py` port (`enumeration`, `enum_key_exact`) and `adxl345`.

- [ ] **Step 1: Write the failing tests** (7) in `test_mcu_dictionary.cpp` (`skr2()` as in `test_dict.cpp`; values from the dictionary text and F5 C7, F1 7):
```cpp
KC_TEST(mcu_dictionary_config_str_skr2) { /* config_str: MCU "stm32f429xx"; CLOCK_FREQ "168000000" (a JSON number as integer text); STEPPER_BOTH_EDGE "1"; RESERVE_PINS_crystal "PH0,PH1"; RESERVE_PINS_serial "PA10,PA9"; BUS_PINS_spi2 "PB14,PB15,PB13"; NO_SUCH false */ }
KC_TEST(mcu_dictionary_constants_sorted_and_counted) { /* constants().size()==24, keys strictly ascending bytewise, exactly 17 texts that are not all digits (14 BUS_PINS_*, MCU, 2 RESERVE_PINS_*) */ }
KC_TEST(mcu_dictionary_numeric_constants_unchanged) { /* config_num (KC_CHECK_BITS_EQ): CLOCK_FREQ 168000000, ADC_MAX 4095, PWM_MAX 255, STEPPER_BOTH_EDGE 1, STATS_SUMSQ_BASE 256, SERIAL_BAUD 250000; config_num("MCU") false */ }
KC_TEST(mcu_dictionary_enum_exact_and_fallback) { /* enum_exists pin, spi_bus true, "nope" false; enum_key_exact("pin",21)->"PB5", ("pin",254)->"ADC_TEMPERATURE", ("spi_bus",0)->"spi2" (value 0 has a key); ("pin",9999) false while enum_key("pin",9999)->"?9999" true; ("spi_bus",7) false while enum_key gives "?7"; ("nope",0) false */ }
KC_TEST(mcu_dictionary_enumeration_view) { /* enumeration("spi_bus") has 7 entries spi1=1 spi1a=2 spi2=0 spi2a=3 spi3=4 spi3a=5 spi4=6; enumeration("pin")->size()==145; enumeration("nope")==nullptr */ }
KC_TEST(mcu_dictionary_two_loaded_independent) { /* d2 from {"commands":{"allocate_oids count=%c":8,"finalize_config crc=%u":6},"responses":{},"config":{"ADC_MAX":4095,"CLOCK_FREQ":50000000,"E":"","MCU":"linux","PWM_MAX":32768,"STATS_SUMSQ_BASE":256,"X":"1"}}:
   d2 config_str MCU "linux", E true with "", X "1" and config_num X 1.0, config_num PWM_MAX 32768 (skr2 still 255), config_str STEPPER_BOTH_EDGE false, enum_exists pin false, enumeration("pin")==nullptr;
   CommandEncoder(d2).create_command("allocate_oids count=0") bytes 0800 and "finalize_config crc=3912464276" bytes 068ec9cdef14 (F1 8.3) */ }
KC_TEST(mcu_dictionary_failed_load_clears) { /* load_json("{\"commands\":") false; constants().empty(); config_str("MCU") false; reloading skr2 gives constants().size()==24 */ }
```
- [ ] **Step 2: See it fail.** `UT mcu_dictionary_`: the build succeeds and the run prints `FAIL ... uncaught exception: Dictionary::config_str: HO-2` for six of the seven tests (`mcu_dictionary_numeric_constants_unchanged` calls only the existing `config_num` and passes: it is the regression guard).
- [ ] **Step 3: Implement** the five members in `dictionary.cpp` replacing the stubs: `load_json` fills a `std::vector<std::pair<std::string,std::string>> constants_` from `cfg->obj` (already sorted-key order) in the same loop as `config_`: a string as it is, an integral number as its decimal integer text, any other number as `%.17g`; clear it wherever `config_` is cleared; `enum_exists` is `enums_.find`; `enum_key_exact` reads `by_value` (false when the enumeration or the value is missing); `enumeration` returns `&by_key` or nullptr. No existing signature or behaviour changes (`config_num` untouched).
- [ ] **Step 4: See it pass.** `UT mcu_` ends `7 passed, 0 failed, 0 skipped`; then `JW JT --name s2-p3-mcu-p1dict --target kc_p1_tests --run "./kc_p1_tests dict_"` ends `10 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: U.1 Dictionary string constants, exact enumerations".

### Task U.2: `ClockFile` and the clock labels

**Files:**
- Create: `host/src/kc/mcu/clock_file.cpp`, `host/test/kc/p3/test_mcu_clock.cpp`
- Modify: `host/include/ph/kc/labels_mcu.h`, `host/cmake/kc/p3_mcu.cmake` (only if T0.10a did not already glob `src/kc/mcu/*.cpp` into `ph_kc_mcu`: check with `command grep -n GLOB host/cmake/kc/p3_mcu.cmake`)

**Interfaces:**
- Consumes: HO-1 `Printer::register_timer(const char* owner, Reactor::TimerFn, double waketime = kNever)`; `TestPrinter` and `e_rows()` (`p3_testenv.h`); `pynum::py_int`, `py_div`; `RecordingSink::clock_est()`.
- Produces: `ClockFile` as contract §4.12 (`connect_file`, `print_time_to_clock`, `clock_to_print_time`, `estimated_print_time`, `mcu_freq`, `calibrate_clock`); `lbl::ClockSyncGetClockEvent` = `ClockSync._get_clock_event`, `lbl::SecondarySyncGetClockEvent` = `SecondarySync._get_clock_event` in `kLabelsMcu`. Used by U.3 and U.4.

- [ ] **Step 1: Write the failing tests** (5; `TestPrinter tp("[mcu]\nserial: /dev/null\n")`, rows after `n0 = e_rows().size()` with the `"i":N,` prefix removed by a file-local stripper in an anonymous namespace that U.3 Step 3 replaces by the `strip_i` of `mcu_testenv.h`):
```cpp
KC_TEST(mcu_clockfile_timer_rows) { /* ClockFile main(*tp.printer, nullptr) adds exactly {"ev":"timer","op":"register","owner":"ClockSync._get_clock_event","wake":{"f":"0x1.1c37937e08000p+53"}};
   ClockFile sec(*tp.printer, &main) adds the same with owner "SecondarySync._get_clock_event" (old c00 E rows 16 and 26); both constants are in kLabelsMcu */ }
KC_TEST(mcu_clockfile_main_before_and_after_connect) { /* before: mcu_freq()==1.0, print_time_to_clock(0.2)==0, (5.7)==5, clock_to_print_time(3)==3.0 (clocksync.py:19);
   connect_file(sink, 168000000.0, 0.0): 0.2->33600000, 1.0->168000000, 0.25->42000000, 33.3333333->5599999994, 2.5e-05->4200, -0.5->-84000000 (F1 6, [p2]); clock_to_print_time(168000000)==1.0; mcu_freq()==168000000.0; estimated_print_time(123.0)==0.0 (KC_CHECK_BITS_EQ) */ }
KC_TEST(mcu_clockfile_secondary_adjusted) { /* sec before connect: print_time_to_clock(0.2)==0 (clock_adj (0,1), clocksync.py:167); after connect_file(sink2, 50000000.0, 0.0): 0.2->10000000, 1.0->50000000, clock_to_print_time(50000000)==1.0, estimated_print_time(9.0)==0.0 */ }
KC_TEST(mcu_clockfile_connect_sets_sink_estimate) { /* RecordingSink s; connect_file(s, 168000000.0, 12.5): s.clock_est() non-null, est_freq==1e12, conv_time==12.5, conv_clock==0, last_clock==0 (F1 5.4 item 3; tape rows 46 and 48) */ }
KC_TEST(mcu_clockfile_calibrate_not_ported) { /* sec.calibrate_clock(0., 0.) throws NotPortedError, what()=="SecondarySync.calibrate_clock: plan 5" */ }
```
- [ ] **Step 2: See it fail.** `UT mcu_clockfile_` stops with `undefined reference to ph::kc::ClockFile::ClockFile`.
- [ ] **Step 3: Implement** `ClockFile` in `clock_file.cpp` (members: printer, `main_`, `freq_ = 1.0`, `adj_offset_ = 0.0`, `adj_freq_ = 1.0`, the `TimerPtr`): the constructor registers the timer through `printer.register_timer` with owner `ClockSync._get_clock_event` (or `SecondarySync._get_clock_event` when `main != nullptr`) and a callback that throws `NotPortedError("<that owner>: plan 5")`; `connect_file` per the contract comment (a secondary then sets `adj = (0, freq)`); conversions through `pynum::py_int` and `py_div` (secondary: `int((t - off) * adj_freq)`, `clock / adj_freq + off`); `estimated_print_time` returns 0.0; `calibrate_clock` throws the pinned text.
- [ ] **Step 4: See it pass.** `UT mcu_` ends `12 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: U.2 ClockFile".

### Task U.3: `McuModel` construction, early hook `mcu`, the `mcu` row, `mcu_testenv.h`

**Files:**
- Create: `host/src/kc/mcu/mcu_model.cpp`, `host/test/kc/p3/mcu_testenv.h`, `host/test/kc/p3/test_mcu_model.cpp`
- Modify: `host/src/kc/mcu/factories_mcu.cpp`, `host/include/ph/kc/labels_mcu.h`, `host/test/kc/p3/test_mcu_clock.cpp` (the file-local `"i":N,` stripper becomes the `strip_i` of `mcu_testenv.h`), `host/include/ph/kc/mcu_model.h` (the private members of the whole track listed in Step 3 and `friend class McuTrsync;`; the public declarations of the Changes entry "McuModel additions", `get_max_stepper_error` and the shells of U.10 and U.11, are the base's, T0.10a, and are not touched; no later task of this track edits the header except the U.12 comment fix)

**Interfaces:**
- Consumes: HO-1 `Printer` (`load_object(Config&, section, OnMissing::Raise, by)`, `add_object`, `register_event_handler`, `recorders().new_sink`, `pins()`), `ChipRegistry::attach_chip`, `FactoryTable::add` and `add_early_hook`, `ConfigFileObject` (`read_main_config`, `tracker`), `lbl::AddPrinterObjects` (`labels_core.h`), `ph::cfg::load_mcu`, `TestHostEnv` and `load_text` (`p3_testenv.h`); `ClockFile` (U.2).
- Produces: `McuModel(Printer&, Config&, std::shared_ptr<ClockFile>)`, `name()`, `clock()`, `sink()`, `sink_queue()`, `alloc_command_queue()`, `is_fileoutput()`, `get_max_stepper_error()` (defined here, declared by the base), the `setup_pin` skeleton (Step 3); `register_mcu_factories`: `FactoryEntry{"mcu", Implemented, nullptr, nullptr, "McuModel"}` and `add_early_hook("mcu", 20, ...)` (contract §6.1, D33); labels `MCUInit` = `MCU.__init__`, `MCUFirmwareRestart`, `MCUMcuIdentify` (the skeleton's seed: keep it), `MCUConnect`, `MCUShutdown`, `MCUDisconnect`, `MCUReady` (the `MCU._<name>` texts). `mcu_testenv.h` (anonymous namespace, no test names; every function of the header is `inline` (an unused helper is no `-Wunused-function` error, and `sent_equals` may call `McuModel::dictionary()` before U.4 defines it); classes need no `inline`; the Changes entry "mcu_testenv.h") is what U.4 to U.12 use: `inline const std::string kMain = "[mcu]\nserial: /dev/null\n"` and `kTwo = kMain + "[mcu rpi]\nserial: /tmp/klipper_host_mcu\n"` (the configs of every test file of the track); `strip_i(row)` (the row with the `"i":N,` that follows its opening brace removed; used by `rows()` and by `test_mcu_clock.cpp`); `skr2_json()`; `edit_dict(json, f)` (nlohmann edit of a dictionary text); `linux_json()` (skr2 with `config` replaced by ADC_MAX 4095, CLOCK_FREQ 50000000, MCU "linux", PCA9685_MAX 4096, PWM_MAX 32768, STATS_SUMSQ_BASE 256 and the command `reset` erased: contract §4.12 says ids 8 and 6 are the same in both); `what_of(f)`; `struct FakeStepper : McuStepper` (name and `McuModel&` given, the other two members trivial); `struct McuFixture` with `TestPrinter`'s member order (`TestHostEnv env; VirtualClock clock; Feed feed; VirtualPoller poller; Reactor reactor; Recorders rec; FactoryTable table;`) plus `cf` and `root`: `McuFixture(cfg_text, main_dict = skr2_json(), rpi_dict = "")` puts a non-empty text into `StartArgs::dictionary_json[""]` and `["rpi"]`, adds `register_core_factories`, `register_mcu_factories` and a fake `error_mcu` row (module `error_mcu`, class label `PrinterMCUError`, registers `klippy:notify_mcu_shutdown` and `klippy:notify_mcu_error` with owners `PrinterMCUError._handle_notify_mcu_shutdown` and `_handle_notify_mcu_error`: old c00 E rows 18-19), builds the `Printer`, then stands in for `read_config` steps (a) to (c): `cf = ConfigFileObject(*printer, loaded)`, `registry().set("configfile", cf)`, `root = cf->read_main_config()`, every `table.early_hooks()` entry called in order; `mcu(name = "mcu")` is `printer->lookup_as<McuModel>`; `identify()` and `connect()` send `klippy:mcu_identify` and `klippy:connect`; `rows()` is `e_rows()` with every row through `strip_i`; `sent_equals(McuModel&, {texts})` checks `sink().records().size()` equals the number of texts and, record by record, phase `C`, `from_python`, `min_clock == req_clock == notify_id == 0`, `cq == 0` and bytes equal to `CommandEncoder(m.dictionary()).create_command(text)`, printing the first difference; `crc_of({lines})` returns a `uint32_t`, `ph::cfg::crc32_update(0, ...)` over the lines joined by `"\n"`.

- [ ] **Step 1: Write the failing tests** (9) in `test_mcu_model.cpp` (configs `kMain` and `kTwo` come from `mcu_testenv.h`):
```cpp
KC_TEST(mcu_model_construction_rows) { /* McuFixture(kTwo, skr2_json(), linux_json()); from the first "ClockSync._get_clock_event" row the rows are, in order (c00 E rows 16-32 old numbering, plus D26 rows):
   timer register ClockSync._get_clock_event (wake {"f":"0x1.1c37937e08000p+53"}); load_object name error_mcu module error_mcu by MCU.__init__; the two PrinterMCUError handlers; event_handler klippy:firmware_restart MCU._firmware_restart, klippy:mcu_identify MCU._mcu_identify,
   klippy:connect MCU._connect, klippy:shutdown MCU._shutdown, klippy:disconnect MCU._disconnect, klippy:ready MCU._ready; add_object name mcu by add_printer_objects;
   then timer register SecondarySync._get_clock_event; load_hit name error_mcu by MCU.__init__; the same six event_handler rows; add_object name "mcu rpi" by add_printer_objects */ }
KC_TEST(mcu_model_tracked_reads) { /* f.cf->tracker().items(): (mcu,serial,Str "/dev/null"), (mcu,baud,Int 250000), (mcu,max_stepper_error,Float 2.5e-05), (mcu rpi,serial), (mcu rpi,max_stepper_error): five entries, no sixth (restart_method default None is not recorded; the re-reads use note_valid=false) (F1 5.1) */ }
KC_TEST(mcu_model_chip_and_registry) { /* pins().chip("mcu") == static_cast<PinChip*>(&mcu()) and chip("rpi") likewise; mcu().name()=="mcu", mcu("mcu rpi").name()=="rpi"; class_label()=="MCU"; registry names appear in the order pins, error_mcu, mcu, "mcu rpi"; rec.mcus names {"mcu","rpi"}; is_fileoutput() true */ }
KC_TEST(mcu_model_default_queue_first) { /* mcu().alloc_command_queue()==1 and mcu("mcu rpi").alloc_command_queue()==1 (the default queue took 0 on each sink, D30), the next call 2 */ }
KC_TEST(mcu_model_missing_serial_error) { /* McuFixture("[mcu]\n") throws ConfigError "Option 'serial' in section 'mcu' must be specified" (contract §4.8 text) */ }
KC_TEST(mcu_model_max_stepper_error_value) { /* default KC_CHECK_BITS_EQ 0.000025; "max_stepper_error: 0.0001" gives 0.0001; "max_stepper_error: -1" throws ConfigError "Option 'max_stepper_error' in section 'mcu' must have minimum of 0.0" */ }
KC_TEST(mcu_model_shell_handlers) { /* send_event("klippy:firmware_restart") throws NotPortedError "MCU._firmware_restart: plan 5"; send_event("klippy:shutdown") throws NotPortedError "MCU._shutdown: plan 4" (after the two real gcode handlers) */ }
KC_TEST(mcu_factories_table_rows) { /* FactoryTable t with register_core_factories and register_mcu_factories: find("mcu") has status Implemented, both load functions nullptr, unit "McuModel"; early_hooks() names {"pins","mcu"} with orders {10,20} */ }
KC_TEST(mcu_labels_texts) { /* the seven constants equal "MCU.__init__", "MCU._firmware_restart", "MCU._mcu_identify", "MCU._connect", "MCU._shutdown", "MCU._disconnect", "MCU._ready" and, with the U.2 pair, all nine are in kLabelsMcu */ }
```
- [ ] **Step 2: See it fail.** `UT mcu_model_` stops with `undefined reference to ph::kc::McuModel::McuModel`.
- [ ] **Step 3: Implement** `McuModel::McuModel` in `mcu_model.cpp` in the order of the §4.12 comment: name (section name minus `mcu `); `translate_errors` around `ph::cfg::load_mcu(config.raw(), printer.pins().space())`; `pins().attach_chip(name(), this)`; the two re-reads with `note_valid = false` (`max_stepper_error` is kept for `get_max_stepper_error`); `printer.recorders().new_sink(name())`; the owned `SinkQueue` over it; the default queue through `sink_queue().alloc_command_queue()` FIRST (every later queue likewise; keep the raw `command_queue*` by ordinal in a private vector for U.10); `printer.load_object(config, "error_mcu", Printer::OnMissing::Raise, lbl::MCUInit)`; the six `register_event_handler` calls with the owners of the test (bodies: `_mcu_identify` and `_connect` empty until U.4 and U.6, `_ready` returns, the other three throw `NotPortedError("MCU._<name>: plan 5|4|4")`). Declare members so that everything referencing the `SinkQueue` (later `StepperSync` and pin objects) is declared after it and dies first. This step declares, in `mcu_model.h`, every private member of the whole track in this declaration order, so that no later task edits the header (after the members U.3 itself needs: the name, the `ClockFile` pointer, the value of `max_stepper_error`): `dict_`, `mcu_freq_`, `stats_base_` (the sums base of U.4), `emergency_stop_`, `reset_`, `config_reset_` (each `std::optional<CommandWrapper>`), `oid_count_`, `config_callbacks_`, `config_cmds_`, `restart_cmds_`, `init_cmds_`, `reserved_move_slots_`, `stepqueues_`, `flush_callbacks_`, `raw_queues_` (the raw `command_queue*` by ordinal), `sink_queue_`, `steppersync_`, `pins_`; the SinkQueue comes before the StepperSync and `pins_`, which therefore die first. Define `McuModel::setup_pin` here as the dispatch skeleton (parameters unnamed) that throws `PinError("pin type " + t + " not supported on mcu")` for every type: the vtable of `McuModel` needs its key function (`PinChip::setup_pin`, the only out-of-line virtual of the class) at link time, so every `UT mcu_` run from here on links; U.11 Step 3 replaces the body by the four-way dispatch. In `test_mcu_clock.cpp` replace the file-local stripper by `strip_i` of `mcu_testenv.h` (the U.2 tests stay green). `factories_mcu.cpp`: the row and the hook; the hook builds `ClockFile` then `McuModel` for `config.getsection("mcu")`, `printer.add_object("mcu", ..., lbl::AddPrinterObjects)`, then for each `get_prefix_sections("mcu ")` the secondary `ClockFile(printer, main.get())` BEFORE its `McuModel` and `add_object(section name, ..., lbl::AddPrinterObjects)` (contract §4.11 step 2c).
- [ ] **Step 4: See it pass.** `UT mcu_` ends `21 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: U.3 McuModel construction and the mcu early hook".

### Task U.4: `_mcu_identify`, firmware constants, clock arithmetic

**Files:**
- Modify: `host/src/kc/mcu/mcu_model.cpp`, `host/include/ph/kc/labels_mcu.h`
- Create: `host/test/kc/p3/test_mcu_identify.cpp`

**Interfaces:**
- Consumes: `Dictionary` (U.1: `load_json`, `constants`, `config_str`), `ClockFile::connect_file` (U.2), `McuFixture` helpers (U.3), `PinResolver::reserve_pin`, `StartArgs::dictionary_json`, `pynum::py_int`, `pynum::py_div`.
- Produces: the `klippy:mcu_identify` body (contract §4.12 `_mcu_identify`, F1 5.4), `dictionary()`, `get_constant(name)` (text, nullopt when absent), `get_constant_float`, `get_constant_int`, `seconds_to_clock`, `print_time_to_clock`, `clock_to_print_time`, `estimated_print_time`, `get_query_slot`; label `MCUFirmwareRestartBridge` = `MCU._firmware_restart_bridge`. Used by every later task and by motion, io, misc.

- [ ] **Step 1: Write the failing tests** (10) in `test_mcu_identify.cpp` (`McuFixture(kMain)`, `identify()`; values from F1 5.2, 5.4, F5 C7, F5 `dict_check_output.txt`):
```cpp
KC_TEST(mcu_identify_main_state) { /* before identify: dictionary().by_name("allocate_oids")==nullptr, seconds_to_clock(1.0)==0 (mcu.py:592), clock().print_time_to_clock(0.2)==0; after: get_constant_float("CLOCK_FREQ")==168000000.0, seconds_to_clock(0.5)==84000000, (2.5e-05)==4200,
   print_time_to_clock(0.2)==33600000, (33.3333333)==5599999994, get_query_slot(16)==194880000, (18)==198240000, (26)==211680000, (13)==189840000, clock_to_print_time(168000000)==1.0, estimated_print_time(123.0)==0.0 */ }
KC_TEST(mcu_identify_reserved_pins) { /* pins().get_pin_resolver("mcu").reserved() == {PH0:crystal, PH1:crystal, PA10:serial, PA9:serial} (F1 0 item 11); the resolver of "rpi" has none */ }
KC_TEST(mcu_identify_clock_estimate) { /* f.clock.advance(12.5) before identify: sink().clock_est() has est_freq==1e12, conv_time==12.5, conv_clock==0, last_clock==0 */ }
KC_TEST(mcu_identify_rpi_linux) { /* McuFixture(kTwo, skr2_json(), linux_json()): rpi get_constant_float("CLOCK_FREQ")==50000000.0, get_constant("MCU")=="linux", seconds_to_clock(0.5)==25000000, print_time_to_clock(0.2)==10000000, get_query_slot(0)==50000000; main keeps "stm32f429xx" and 168000000.0 */ }
KC_TEST(mcu_identify_bridge_handler) { /* edit_dict adding config CANBUS_BRIDGE 1: rows after identify() hold one {"ev":"event_handler","event":"klippy:firmware_restart","owner":"MCU._firmware_restart_bridge"}; the plain skr2 run holds none */ }
KC_TEST(mcu_identify_missing_dictionary) { /* McuFixture(kMain, "") then identify() throws a KcError that is neither ConfigError nor ProtocolError (Python TypeError from open(None); only the class is pinned) */ }
KC_TEST(mcu_identify_bad_dictionary_text) { /* main_dict "{\"commands\":" : ProtocolError whose what() starts "mcu 'mcu': Error during identify: " */ }
KC_TEST(mcu_identify_missing_emergency_stop) { /* edit_dict erasing the command "emergency_stop": ProtocolError "mcu 'mcu': Unknown command: emergency_stop" (F1 7, [p2]) */ }
KC_TEST(mcu_constants_text_and_numbers) { /* get_constant("MCU")=="stm32f429xx"; get_constant("SERIAL_BAUD")=="250000" (text, F1 5.4); get_constant("NOPE") nullopt; get_constant_int("CLOCK_FREQ")==168000000; get_constant_float("PWM_MAX")==255.0 */ }
KC_TEST(mcu_constants_errors) { /* get_constant_float("NOPE") ProtocolError "mcu 'mcu': Firmware constant 'NOPE' not found"; get_constant_float("MCU") "mcu 'mcu': Unable to parse firmware constant MCU: stm32f429xx" ([p2]); get_constant_int("BUS_PINS_spi2") "mcu 'mcu': Unable to parse firmware constant BUS_PINS_spi2: PB14,PB15,PB13" */ }
```
- [ ] **Step 2: See it fail.** `UT mcu_identify_` (stops with `undefined reference to ph::kc::McuModel::get_constant_float`).
- [ ] **Step 3: Implement** in `mcu_model.cpp`: the identify body in the order of F1 5.4 and `mcu.py:656-675, 799-826`: the dictionary text from `start_args().dictionary_json` (key `""` when `name() == "mcu"`, else `name()`; a missing key throws `KcError`); `dict_.load_json` failure is `ProtocolError("mcu '<name>': Error during identify: " + err)`; `clock().connect_file(sink(), get_constant_float("CLOCK_FREQ"), printer.reactor().monotonic())`; then the loop over `dict_.constants()` for names starting `RESERVE_PINS_` (each text split at `,` as Python `split(',')`, `reserve_pin(pin, name.substr(13))`, every call inside `translate_errors`: the resolver throws `ph::cfg::PinError`); `mcu_freq_` and the sums base from `get_constant_float`; `lookup_command("emergency_stop")` (U.5 supplies the lookup; until then call the dictionary's `by_name` and throw the pinned text), `try_lookup_command` of `reset` and `config_reset` (state only); `CANBUS_BRIDGE` present with a non-empty text registers the bridge handler (shell, `NotPortedError("MCU._firmware_restart_bridge: plan 5")`). Constants: errors prefixed `mcu '<name>': `, numbers parsed as Python parses a real and an integer from the text (the whole text, surrounding blanks allowed; anything else is the "Unable to parse" error); `seconds_to_clock(t)` is `pynum::py_int(t * mcu_freq_)`; `get_query_slot(oid)` is `seconds_to_clock(oid * .01)` first, then `t = py_int(estimated_print_time(reactor.monotonic()) + 1.5)`, result `print_time_to_clock(double(t)) + slot`; `estimated_print_time` returns 0.0.
- [ ] **Step 4: See it pass.** `UT mcu_` ends `31 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: U.4 MCU identify, constants and clock arithmetic".

### Task U.5: `CommandWrapper`, `QueryCommand` and the lookups

**Files:**
- Create: `host/src/kc/mcu/command_wrapper.cpp`, `host/test/kc/p3/test_mcu_commands.cpp`
- Modify: `host/src/kc/mcu/mcu_model.cpp` (`lookup_command`, `try_lookup_command`, `lookup_query_command`)

**Interfaces:**
- Consumes: `CommandEncoder::lookup_command` and `encode` (`cmdenc.h`), `McuSink::send`, `McuMsg`, U.4 (identified model).
- Produces: `CommandWrapper`, `QueryCommand` (contract §4.12 with its `NotPortedError` texts) and the three `McuModel` lookups; used by U.6 to U.12, by motion (`MCU_stepper._build_config`) and by io (`adxl345`, `tmc_uart`).

- [ ] **Step 1: Write the failing tests** (6) in `test_mcu_commands.cpp` (identified `McuFixture(kTwo, skr2_json(), linux_json())`):
```cpp
KC_TEST(mcu_command_lookup_texts) { /* lookup_command("no_such_cmd oid=%c") throws ProtocolError "mcu 'mcu': Unknown command: no_such_cmd" ("mcu 'rpi': ..." on the rpi model);
   lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%hu") throws "mcu 'mcu': Command format mismatch: queue_digital_out oid=%c clock=%u on_ticks=%hu vs queue_digital_out oid=%c clock=%u on_ticks=%u" (F1 7, [p2]) */ }
KC_TEST(mcu_command_tags) { /* msgtag(): "queue_digital_out oid=%c clock=%u on_ticks=%u" 15, "trsync_set_timeout oid=%c clock=%u" 28, "trsync_trigger oid=%c reason=%c" 27, "trsync_state oid=%c can_trigger=%c trigger_reason=%c clock=%u" 4294967279 (negative id -17 masked, F1 5.3 and 10.9); command_queue() is 0 by default and 5 when cq=5 */ }
KC_TEST(mcu_command_send_record) { /* CommandWrapper w = mcu.lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%u", 2); w.send({Int(17), Int(33600000), Int(1)}, 5, 33600000): the last sink record has cq 2, min_clock 5, req_clock 33600000, notify_id 0, from_python true, phase 'C', bytes == create_command("queue_digital_out oid=17 clock=33600000 on_ticks=1") */ }
KC_TEST(mcu_command_send_large_clock) { /* "trsync_set_timeout oid=%c clock=%u" send({Int(7), Int(7127679999)}, 0, 7127679999): bytes 1c079ac6df877f (the cmdenc vector of plan 1), req_clock 7127679999 as given (pre-clamp, P1C amendment 31) */ }
KC_TEST(mcu_command_try_lookup) { /* try_lookup_command("emergency_stop") has a value, ("no_such_cmd") is nullopt; send_wait_ack throws NotPortedError "CommandWrapper.send_wait_ack: plan 5" */ }
KC_TEST(mcu_query_lookup_both) { /* lookup_query_command("get_config", "config is_config=%c crc=%u is_shutdown=%c move_count=%hu") succeeds (F1 5.5 item 1); an unknown response name or a mismatching first format throws ProtocolError with the texts above; send({}) throws NotPortedError "QueryCommand.send: plan 5" and sink().records() stays empty */ }
```
- [ ] **Step 2: See it fail.** `UT mcu_command_` stops with `undefined reference to ph::kc::CommandWrapper::CommandWrapper`.
- [ ] **Step 3: Implement** in `command_wrapper.cpp`: `CommandWrapper` keeps `McuModel*`, the `MsgDef*`, `msgtag = uint32_t(id)` (masked), the queue ordinal (default 0); the constructor turns a failed `CommandEncoder::lookup_command` into `ProtocolError("mcu '<name>': " + err)`; `send` encodes with `CommandEncoder::encode` and calls `mcu.sink().send(McuMsg{cq, minclock, reqclock, 0, bytes, "", true})` (a failed encode is the same prefixed `ProtocolError`); `QueryCommand` looks up both formats and stores `_response = first word`. `McuModel` lookups construct them; `try_lookup_command` catches `ProtocolError` only; the identify body of U.4 now stores `lookup_command("emergency_stop")`, `try_lookup_command("reset")` and `try_lookup_command("config_reset")` through them (replace its temporary `by_name` check; `mcu_identify_missing_emergency_stop` stays green).
- [ ] **Step 4: See it pass.** `UT mcu_` ends `37 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: U.5 CommandWrapper and QueryCommand".

### Task U.6: Config API and `MCU._connect`

**Files:**
- Modify: `host/src/kc/mcu/mcu_model.cpp`
- Create: `host/test/kc/p3/test_mcu_connect.cpp`

**Interfaces:**
- Consumes: U.5 lookups; `ph::cfg::crc32_update`; `PinResolver::update_command` via `pins().get_pin_resolver(name())`; `CommandEncoder::create_command`; `chelper::StepperSync(::serialqueue*, const std::vector<StepCompress*>&, int)` and `set_time`; `McuError`, `ConfigError`, `ProtocolError`, `EnumerationError` (`errors.h`).
- Produces: `create_oid`, `register_config_callback`, `add_config_cmd`, `request_move_queue_slot`, the `klippy:connect` body (contract §4.12 `_connect` paragraph and the three facts K8); consumed by every constructor track.

- [ ] **Step 1: Write the failing tests** (9) in `test_mcu_connect.cpp` (identified fixtures; `sent_equals` and `crc_of` from U.3):
```cpp
KC_TEST(mcu_connect_config_api_oids_and_callbacks) { /* create_oid()x3 gives 0,1,2; a callback adds "config_trsync oid=0"; add_config_cmd("queue_digital_out oid=0 clock=0 on_ticks=0", true, true) goes to the init list (is_init wins), add_config_cmd("update_digital_out oid=0 value=1", false, true) to the restart list (never sent);
   connect(): sent == {"allocate_oids count=3", "config_trsync oid=0", "finalize_config crc=" + crc_of({the first two}), "queue_digital_out oid=0 clock=0 on_ticks=0"} */ }
KC_TEST(mcu_connect_rpi_stream) { /* McuFixture(kTwo, skr2_json(), linux_json()), identify, connect: the rpi sink holds two records, bytes 0800 and 068ec9cdef14, texts allocate_oids count=0 and finalize_config crc=3912464276 (F1 8.3, F5 C10), cq 0 on its own sink (D30), min_clock=req_clock=notify_id=0, from_python true, phase 'C'; sent_equals on mcu("mcu rpi") passes with those two texts */ }
KC_TEST(mcu_connect_rpi_command_in_stream) {   // review focus 3: the spec says a config that puts any command on [mcu rpi] must fail the gate, which only works if the secondary model builds its stream by the same code as the main one (no hard-coded pair of lines)
  McuFixture f(kTwo, skr2_json(), linux_json()); f.identify(); McuModel& r = f.mcu("mcu rpi"); KC_CHECK_EQ(r.create_oid(), 0);
  const std::string cmd = "config_digital_out oid=0 pin=PA1 value=0 default_value=0 max_duration=0"; r.add_config_cmd(cmd); f.connect();
  const std::vector<std::string> body = {"allocate_oids count=1", cmd}; sent_equals(r, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))});   // the pin is resolved by the rpi resolver
  CHECK(crc_of(body) != 3912464276u);   // not the crc of the empty pair
  const std::vector<std::string> own = {"allocate_oids count=0"}; sent_equals(f.mcu(), {own[0], "finalize_config crc=" + std::to_string(crc_of(own))}); }   // the main sink holds only its own pair
KC_TEST(mcu_connect_callbacks_live_list) { /* callbacks A (registers B while running) and C registered before connect: run order is A, C, B (mcu.py:678-679 iterates the live list) */ }
KC_TEST(mcu_connect_pin_alias_crc) { /* pins().get_pin_resolver("mcu").alias_pin("x_dir_pin","PE1"); create_oid(); add_config_cmd("config_digital_out oid=0 pin=x_dir_pin value=0 default_value=0 max_duration=0"):
   sent == {"allocate_oids count=1", "config_digital_out oid=0 pin=PE1 value=0 default_value=0 max_duration=0", "finalize_config crc=" + crc_of(the two REWRITTEN lines)} (F1 0 item 3; finalize_config is added after the rewrite and is not in the crc) */ }
KC_TEST(mcu_connect_error_mapping) { /* "config_digital_out oid=0 pin=NOPE value=0 default_value=0 max_duration=0": ConfigError "Pin 'NOPE' is not a valid pin name on mcu 'mcu'"; "no_such_cmd oid=1": ProtocolError "mcu 'mcu': Unknown command: no_such_cmd";
   "config_digital_out oid=0 pin=PH0 value=0 default_value=0 max_duration=0": kc::PinError (not a generic exception) with the library text "pin PH0 is reserved for crystal" (PH0 is reserved by the identify of the skr2 dictionary);
   "spi_set_bus oid=0 spi_bus=NOSUCH mode=3 rate=5000000": EnumerationError, enum_name "spi_bus", enum_value "NOSUCH", what() "Unknown value 'NOSUCH' in enumeration 'spi_bus'" (no prefix, F1 7) */ }
KC_TEST(mcu_connect_get_config_lookup_first) { /* edit_dict erasing the command "get_config": connect() throws ProtocolError "mcu 'mcu': Unknown command: get_config" and no registered callback ran and sink().records() is empty */ }
KC_TEST(mcu_connect_too_few_moves) { /* request_move_queue_slot() 499 times: connect succeeds; 501 times: McuError "Too few moves available on MCU 'mcu'" (move_count 500, mcu.py:717-722, 761-762) */ }
KC_TEST(mcu_connect_ready_returns) { /* after connect(), send_event("klippy:ready") does not throw (MCU._ready returns at once in file mode) */ }
```
- [ ] **Step 2: See it fail.** `UT mcu_connect_` stops with `undefined reference to ph::kc::McuModel::create_oid`.
- [ ] **Step 3: Implement** in `mcu_model.cpp`: `create_oid` (`oid_count_++`), `register_config_callback`, `add_config_cmd` (is_init, then on_restart, else config), `request_move_queue_slot`; the connect body: `send_get_config` is two `lookup_query_command` calls (`get_config`, the `config is_config=...` response) answering `{0, 500, 0}` in file mode; `send_config`: callbacks by index with the size re-read each pass, `allocate_oids count=<oid_count_>` inserted at index 0, `update_command` over the config, restart and init lists in that order (the three passes inside `translate_errors`: a reserved or aliased pin throws `ph::cfg::PinError`, which must reach `Printer::connect` as the kc `PinError`, not as a generic `std::exception`), `ph::cfg::crc32_update(0, ...)` over the config lines joined by `"\n"`, `finalize_config crc=<n>` appended unresolved, then each config and init line through `CommandEncoder::create_command` and `sink().send(McuMsg{0, 0, 0, 0, bytes, "", true})` (default queue ordinal 0); a failed encode whose text starts `Unknown value '` is an enumeration error (a `ConfigError("Pin '<v>' is not a valid pin name on mcu '<name>'")` when the enumeration is `pin`, else `EnumerationError(text, enum, value)`), any other failure `ProtocolError("mcu '<name>': " + err)`; then `move_count < reserved` throws `McuError("Too few moves available on MCU '<name>'")`, and a `chelper::StepperSync(sink_queue().raw(), stepqueues_, 500 - reserved)` plus `set_time(0.0, mcu_freq_)` is kept in a member.
- [ ] **Step 4: See it pass.** `UT mcu_` ends `46 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: U.6 MCU config API and connect".

### Task U.7: `McuDigitalOut`

**Files:**
- Create: `host/src/kc/mcu/digital_out.cpp`, `host/test/kc/p3/test_mcu_pins.cpp`

**Interfaces:**
- Consumes: U.6 API, U.5 `lookup_command`, `KcPinParams` (`chips.h`; tests use `printer->pins().parse_pin(desc, can_invert)`), `pynum::py_int`.
- Produces: `McuDigitalOut` (contract §4.12; `_build_config` texts F1 5.3, `set_digital` shell `NotPortedError("MCU_digital_out.set_digital: plan 4")`); consumed by motion (`stepper_enable`), io (`output_pin`, fans).

- [ ] **Step 1: Write the failing tests** (3) in `test_mcu_pins.cpp` (objects built directly: `McuDigitalOut d(mcu, params)` outlives `connect()`; `McuFixture(kMain)` + `identify()` per sub-case):
```cpp
KC_TEST(mcu_digital_out_lines) { /* "PC13" with setup_max_duration(0.), setup_start_value(1., 0.): sent {"allocate_oids count=1", "config_digital_out oid=0 pin=PC13 value=1 default_value=0 max_duration=0" ([c00] line 5, oid renumbered), finalize crc};
   "!PE4" with setup_max_duration(0.): "config_digital_out oid=0 pin=PE4 value=1 default_value=1 max_duration=0" ([m01] line 2: start=shutdown=invert); "PD6" with no setup call: "... pin=PD6 value=0 default_value=0 max_duration=336000000" (2.0 s x 168 MHz);
   after connect the next alloc_command_queue() is 2 and the next create_oid() is 1; set_digital(0., 1) throws NotPortedError "MCU_digital_out.set_digital: plan 4" */ }
KC_TEST(mcu_digital_out_errors) { /* setup_start_value(1., 0.) with the default max duration 2.: PinError "Pin with max duration must have start value equal to shutdown value"; setup_max_duration(13.0): PinError "Digital pin max duration too large" (13 x 168e6 >= 2^31); both thrown by connect() */ }
KC_TEST(mcu_digital_out_move_slot_count) { /* 499 objects connect; 501 objects throw McuError "Too few moves available on MCU 'mcu'": exactly one reserved slot per object (a pin params object may be shared by the objects in the test) */ }
```
- [ ] **Step 2: See it fail.** `UT mcu_digital_out_` stops with `undefined reference to ph::kc::McuDigitalOut::McuDigitalOut`.
- [ ] **Step 3: Implement** `McuDigitalOut` per `mcu.py:355-396`: the constructor registers its callback, `start = shutdown = invert`, `max_duration = 2.`; `setup_start_value` is `(v != 0) ^ invert`; `_build_config` in the order of F1 5.3 (checks, `request_move_queue_slot`, `create_oid`, the two `add_config_cmd` calls with `update_digital_out` as `on_restart`, `alloc_command_queue`, `lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%u", queue)`); `mdur_ticks` through `seconds_to_clock`, `>= 1 << 31` is the PinError text.
- [ ] **Step 4: See it pass.** `UT mcu_` ends `49 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: U.7 McuDigitalOut".

### Task U.8: `McuPwm`

**Files:**
- Create: `host/src/kc/mcu/pwm.cpp`
- Modify: `host/test/kc/p3/test_mcu_pins.cpp`

**Interfaces:**
- Consumes: as U.7; `get_constant_float("PWM_MAX")` (U.4).
- Produces: `McuPwm` (contract §4.12; `set_pwm` shell `NotPortedError("MCU_pwm.set_pwm: plan 4")`); consumed by io (heaters, fans, `output_pin`).

- [ ] **Step 1: Write the failing tests** (5) appended to `test_mcu_pins.cpp` (pins from `parse_pin(desc, true)`):
```cpp
KC_TEST(mcu_pwm_software_lines) { /* heater "PD7" (setup_max_duration(5.0), setup_cycle_time(0.1, false), setup_start_value(0., 0.)) then fan "PB7" (setup_max_duration(0.), setup_cycle_time(0.01, false), setup_start_value(0., 1.)): sent
   "allocate_oids count=2", "config_digital_out oid=0 pin=PD7 value=0 default_value=0 max_duration=840000000", "set_digital_out_pwm_cycle oid=0 cycle_ticks=16800000", "config_digital_out oid=1 pin=PB7 value=0 default_value=1 max_duration=0", "set_digital_out_pwm_cycle oid=1 cycle_ticks=1680000",
   finalize crc, then the init lines "queue_digital_out oid=0 clock=33600000 on_ticks=0", "queue_digital_out oid=1 clock=33600000 on_ticks=0" ([c00] lines 7-10, 39-40; F1 5.3); second fixture: max_duration 0, start 0.5, shutdown 0.: "... value=0 default_value=0 max_duration=0" and init on_ticks=8400000 (int(0.5 * 16800000 + 0.5)) */ }
KC_TEST(mcu_pwm_hardware_truncation) { /* "PB7" setup_cycle_time(0.01, true), start = shutdown = 0.5, default max duration: "config_pwm_out oid=0 pin=PB7 cycle_ticks=1680000 value=127 default_value=127 max_duration=336000000" (%d of 0.5 x 255.0 truncates, mcu.py:441-446); start = shutdown = 1.0: value=255 default_value=255 */ }
KC_TEST(mcu_pwm_start_value_invert) { /* "!PB7", hardware, max duration 0., setup_start_value(0.25, 0.75) inverts to 0.75 and 0.25: "... value=191 default_value=63 max_duration=0"; non-inverted setup_start_value(2.0, -1.0) clamps to 1.0 and 0.0: value=255 default_value=0 */ }
KC_TEST(mcu_pwm_errors) { /* PinError texts at connect: soft, max duration 0., start 0., shutdown 0.5: "shutdown value must be 0.0 or 1.0 on soft pwm"; start 0., shutdown 1., default max duration: "Pin with max duration must have start value equal to shutdown value";
   max duration 13.0 with start = shutdown: "PWM pin max duration too large"; cycle time 13.0 soft with max duration 0.: "PWM pin cycle time too large"; hardware with the constant PWM_MAX erased (edit_dict): ProtocolError "mcu 'mcu': Firmware constant 'PWM_MAX' not found" */ }
KC_TEST(mcu_pwm_move_slots) { /* 300 McuPwm + 199 McuDigitalOut connect; 301 + 200 throw McuError "Too few moves available on MCU 'mcu'" (one slot per oid-creating object, software and hardware alike) */ }
```
- [ ] **Step 2: See it fail.** `UT mcu_pwm_` stops with `undefined reference to ph::kc::McuPwm::McuPwm`.
- [ ] **Step 3: Implement** `McuPwm` per `mcu.py:398-483` and F1 5.3: defaults `cycle_time 0.100`, `max_duration 2.`, `start = shutdown = real(invert)`; `setup_start_value` inverts as `1. - v` then clamps to [0, 1]; `_build_config`: the equality check, `alloc_command_queue()` FIRST, `_last_clock = print_time_to_clock(estimated_print_time(reactor.monotonic()) + 0.200)`, `cycle_ticks`, `mdur_ticks` (`>= 1 << 31`: "PWM pin max duration too large"), hardware branch (`PWM_MAX`, `request_move_queue_slot`, `create_oid`, the `config_pwm_out` text with the `%d` of the products by `py_int` truncation, `queue_pwm_out` as `on_restart`, lookup of `queue_pwm_out oid=%c clock=%u value=%hu`), software branch (the shutdown check, `cycle_ticks >= 1 << 31`, `request_move_queue_slot`, `create_oid`, `config_digital_out` with `value = start >= 1.0` and `default_value = shutdown >= 0.5`, `set_digital_out_pwm_cycle`, init `queue_digital_out` with `svalue = py_int(start * cycle_ticks + 0.5)`, the lookup).
- [ ] **Step 4: See it pass.** `UT mcu_` ends `54 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: U.8 McuPwm".

### Task U.9: `McuAdc`

**Files:**
- Create: `host/src/kc/mcu/adc.cpp`
- Modify: `host/test/kc/p3/test_mcu_pins.cpp`

**Interfaces:**
- Consumes: as U.7; `get_constant_float("ADC_MAX")`, `get_query_slot` (U.4); `pynum::py_int` (the `math.ceil` site of `mcu.py:523-525` is `py_int(std::ceil(x))`, D40).
- Produces: `McuAdc` (contract §4.12; `handle_analog_in_state` shell `NotPortedError("MCU_adc._handle_analog_in_state: plan 4")`); consumed by io (`temperature_mcu`, `adc_temperature`, heaters).

- [ ] **Step 1: Write the failing tests** (4) appended to `test_mcu_pins.cpp` (`McuAdc a(mcu, parse_pin("..."))`, `create_oid()` called N times first so the oid is N):
```cpp
KC_TEST(mcu_adc_c00_lines) { /* 16 prior oids, "ADC_TEMPERATURE", setup_adc_sample(0.001, 8), setup_adc_callback(0.3, cb): sent "allocate_oids count=17" (bytes 0811), "config_analog_in oid=16 pin=ADC_TEMPERATURE" (bytes 2010817e, F1 8.2), finalize crc,
   init "query_analog_in oid=16 clock=194880000 sample_ticks=168000 sample_count=8 rest_ticks=50400000 min_value=0 max_value=32760 range_check_count=0" ([c00] lines 3 and 37) */ }
KC_TEST(mcu_adc_thermistor_clamps) { /* 26 prior oids, setup_adc_sample(0.001, 8, 652.5 / 32760.0, 32331.5 / 32760.0, 4): init "query_analog_in oid=26 clock=211680000 sample_ticks=168000 sample_count=8 rest_ticks=50400000 min_value=652 max_value=32332 range_check_count=4" ([c00] line 43; the io track feeds the real thermistor limits);
   minval = maxval = 3.0: min_value=65535 max_value=65535; minval = maxval = -1.0: min_value=0 max_value=0 (mcu.py:522-525) */ }
KC_TEST(mcu_adc_no_sample_no_oid) { /* an McuAdc with no setup_adc_sample: connect sends only "allocate_oids count=0" (0800) and "finalize_config crc=3912464276" (068ec9cdef14, F5 C10); handle_analog_in_state({}) throws NotPortedError "MCU_adc._handle_analog_in_state: plan 4" */ }
KC_TEST(mcu_adc_missing_adc_max) { /* edit_dict erasing config ADC_MAX: connect throws ProtocolError "mcu 'mcu': Firmware constant 'ADC_MAX' not found" */ }
```
- [ ] **Step 2: See it fail.** `UT mcu_adc_` stops with `undefined reference to ph::kc::McuAdc::McuAdc`.
- [ ] **Step 3: Implement** `McuAdc` per `mcu.py:485-541` and F1 5.3: `_build_config` returns when `sample_count == 0`; else `create_oid`, `config_analog_in oid=%d pin=%s`, `clock = get_query_slot(oid)`, `sample_ticks`, `ADC_MAX`, `max_adc = sample_count * ADC_MAX`, `report_clock`, `min_sample = max(0, min(0xffff, py_int(min * max_adc)))`, `max_sample = max(0, min(0xffff, py_int(std::ceil(max * max_adc))))`, the init `query_analog_in` text of F1 5.3; the response registration is a no-op in file mode.
- [ ] **Step 4: See it pass.** `UT mcu_` ends `58 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: U.9 McuAdc".

### Task U.10: `McuTrsync` and `TriggerDispatch`

**Files:**
- Create: `host/src/kc/mcu/trsync.cpp`, `host/test/kc/p3/test_mcu_trsync.cpp`
- Modify: `host/include/ph/kc/labels_mcu.h` (`mcu_model.h` is not modified: the shells `McuTrsync::set_home_end_time(double)` and `stop()`, `TriggerDispatch::wait_end(double)` and `stop()`, all `[[noreturn]] void`, are declared by the base, T0.10a, Changes entry "McuModel additions"; this task defines them in `trsync.cpp`)

**Interfaces:**
- Consumes: `chelper::TrDispatch` (`mcu_alloc(::serialqueue*, ::command_queue*, oid, tags...)`), the raw `command_queue*` by ordinal that U.3 keeps (private; `McuTrsync` is a friend), `McuStepper` (`units/stepper.h`, abstract, base skeleton), `FakeStepper` (U.3), `Printer::register_event_handler`.
- Produces: `McuTrsync`, `TriggerDispatch` (contract §4.12, F1 5.3, F2a 4.7); label `MCUTrsyncShutdown` = `MCU_trsync._shutdown`; used by U.11 and by motion's rails (`add_stepper`).

- [ ] **Step 1: Write the failing tests** (6) in `test_mcu_trsync.cpp` (identified fixtures; the second MCU uses `McuFixture(kTwo, skr2_json(), linux_json())`):
```cpp
KC_TEST(mcu_trsync_oid_queue_handler) { /* TriggerDispatch td(mcu) on a fresh identified model: td.get_oid()==0, td.get_command_queue()==1; the next create_oid() is 1 and the next alloc_command_queue() is 2; exactly one new row {"ev":"event_handler","event":"klippy:shutdown","owner":"MCU_trsync._shutdown"} (F2a 4.7: oid, queue, callback, handler) */ }
KC_TEST(mcu_trsync_config_lines) { /* connect: sent {"allocate_oids count=1", "config_trsync oid=0", finalize crc} ([c00] line 20); with the response "trsync_state" erased (edit_dict) connect throws ProtocolError "mcu 'mcu': Unknown command: trsync_state" */ }
KC_TEST(mcu_trigger_dispatch_second_mcu) { /* K6: td(main) (oid 0, queue 1); FakeStepper A "stepper_x" on main, B "stepper_y" on rpi; td.add_stepper(A): one MCU_trsync._shutdown row; td.add_stepper(B): two rows, td.get_steppers() == [A, B], rpi.create_oid()==1 and rpi.alloc_command_queue()==2 (the new McuTrsync took oid 0 and queue 1 on rpi);
   a second fixture without those two calls: identify, connect, then the rpi sink holds {"allocate_oids count=1", "config_trsync oid=0", finalize crc} (its own config callback ran) */ }
KC_TEST(mcu_trsync_shared_axis_error) { /* A "stepper_x" on main, then C "stepper_x1" on rpi: ConfigError "Multi-mcu homing not supported on multi-mcu shared axis" (the first 9 characters match); "stepper_y" on rpi and a stepper named "extruder" raise nothing (mcu.py:240-255) */ }
KC_TEST(mcu_trsync_add_stepper_dedupe) { /* the same FakeStepper added twice leaves get_steppers().size()==1, on main and on rpi (mcu.py:132-135) */ }
KC_TEST(mcu_trsync_shells) { /* td.start(0.) "TriggerDispatch.start: plan 3", td.wait_end(1.) "TriggerDispatch.wait_end: plan 3", td.stop() "TriggerDispatch.stop: plan 3"; with a local chelper::TrDispatch trd and McuTrsync t(mcu, trd): t.start(0., 0., nullptr, 0.025) "MCU_trsync.start: plan 3", t.set_home_end_time(1.) "MCU_trsync.set_home_end_time: plan 3", t.stop() "MCU_trsync.stop: plan 3" */ }
```
- [ ] **Step 2: See it fail.** `UT mcu_trsync_` stops with `undefined reference to ph::kc::McuTrsync::McuTrsync`.
- [ ] **Step 3: Implement** in `trsync.cpp` per `mcu.py:105-285` and F1 5.3: `McuTrsync` constructor order `create_oid`, `alloc_command_queue`, `register_config_callback`, `klippy:shutdown` handler `MCU_trsync._shutdown` (shell `NotPortedError("MCU_trsync._shutdown: plan 4")`); the callback adds `config_trsync oid=%d` and the restart `trsync_start oid=%d report_clock=0 report_ticks=0 expire_reason=0`, then the five lookups on its queue (the fourth `lookup_query_command("trsync_trigger oid=%c reason=%c", "trsync_state oid=%c can_trigger=%c trigger_reason=%c clock=%u", oid, queue)`), three unqueued tag lookups, `trdispatch.mcu_alloc(sink_queue().raw(), raw queue, oid, set_timeout_tag, trigger_tag, state_tag)`; `TriggerDispatch` owns a `chelper::TrDispatch` declared BEFORE its `std::vector<std::unique_ptr<McuTrsync>>` and builds the first trsync; `add_stepper` as `mcu.py:240-255` (trsync of the stepper's `McuModel` by address, a new one otherwise, dedupe inside `McuTrsync`, then the shared-axis check on the first 9 characters of a `stepper_*` name); shells with the pinned texts.
- [ ] **Step 4: See it pass.** `UT mcu_` ends `64 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: U.10 McuTrsync and TriggerDispatch".

### Task U.11: `McuEndstop` and `McuModel::setup_pin`

**Files:**
- Create: `host/src/kc/mcu/endstop.cpp`, `host/test/kc/p3/test_mcu_endstop.cpp`
- Modify: `host/src/kc/mcu/mcu_model.cpp` (`setup_pin`: the body replaces the U.3 skeleton) (`mcu_model.h` is not modified: the shells `McuEndstop::home_wait(double)` and `query_endstop(double)`, `[[noreturn]] void`, are declared by the base, T0.10a, Changes entry "McuModel additions"; this task defines them in `endstop.cpp`)

**Interfaces:**
- Consumes: `TriggerDispatch` (U.10), `McuDigitalOut` (U.7), `McuPwm` (U.8), `McuAdc` (U.9), `ChipRegistry::setup_pin` (HO-1: `can_invert` for endstop, digital_out, pwm and `can_pullup` for endstop).
- Produces: `McuEndstop` (contract §4.12), `McuModel::setup_pin(pin_type, KcPinParams&)` (replaces the U.3 skeleton) returning the four objects and keeping each alive in the model (callbacks hold `this`; private `pins_`, declared in U.3 after `sink_queue_`); consumed by motion's rails and probe, io's heaters, fans and `output_pin`.

- [ ] **Step 1: Write the failing tests** (5) in `test_mcu_endstop.cpp`:
```cpp
KC_TEST(mcu_endstop_lines_and_pullup) { /* pins().setup_pin("endstop", "^PE4") cast to McuEndstop: connect sends {"allocate_oids count=2", "config_endstop oid=0 pin=PE4 pull_up=1", "config_trsync oid=1", finalize crc} ([c00] lines 19-20, oids renumbered; endstop callback first); "PC1" gives pull_up=0, "~PA0" gives pull_up=-1 */ }
KC_TEST(mcu_endstop_oid_order) { /* a fresh McuEndstop: the next create_oid() is 2 and the next alloc_command_queue() is 2 (endstop oid 0, trsync oid 1 with queue 1; F1 5.3), one MCU_trsync._shutdown row */ }
KC_TEST(mcu_pin_setup_dispatch) { /* pins().setup_pin gives an McuDigitalOut for "digital_out", McuPwm for "pwm", McuAdc for "adc", McuEndstop for "endstop" (dynamic_cast); dropping the returned pointers before connect() still lets the digital_out line "config_digital_out oid=0 pin=PD6 value=0 default_value=0 max_duration=336000000" be sent (the model keeps the objects alive) */ }
KC_TEST(mcu_pin_setup_unsupported_type) { /* mcu.setup_pin("foo", params) throws PinError "pin type foo not supported on mcu" (F1 5.2) */ }
KC_TEST(mcu_endstop_shells) { /* home_start(0., 0.001, 1, 0.) "MCU_endstop.home_start: plan 3", home_wait(1.) "MCU_endstop.home_wait: plan 3", query_endstop(0.) "MCU_endstop.query_endstop: plan 3"; add_stepper(FakeStepper) is forwarded: get_steppers().size()==1 and get_mcu() is the model */ }
```
- [ ] **Step 2: See it fail.** `UT mcu_endstop_` stops with `undefined reference to ph::kc::McuEndstop::McuEndstop`.
- [ ] **Step 3: Implement** `McuEndstop` per `mcu.py:287-353`: `create_oid` FIRST, `register_config_callback`, then `TriggerDispatch`; `_build_config` adds `config_endstop oid=%d pin=%s pull_up=%d` and the restart `endstop_home oid=%d clock=0 sample_ticks=0 sample_count=0 rest_ticks=0 pin_value=0 trsync_oid=0 trigger_reason=0`, then `lookup_command("endstop_home oid=%c clock=%u sample_ticks=%u sample_count=%c rest_ticks=%u pin_value=%c trsync_oid=%c trigger_reason=%c", queue)` and the query lookup (`endstop_query_state oid=%c`, `endstop_state oid=%c homing=%c next_clock=%u pin_value=%c`) on the trsync's queue; `McuModel::setup_pin` replaces the U.3 skeleton body by the four-way dispatch on the type names (endstop, digital_out, pwm, adc), keeps each object in `pins_` and throws `PinError("pin type <t> not supported on mcu")` otherwise (the unsupported-type case is the skeleton's behaviour, so `mcu_pin_setup_unsupported_type` stays valid).
- [ ] **Step 4: See it pass.** `UT mcu_` ends `69 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: U.11 McuEndstop and setup_pin".

### Task U.12: Step queues, flush, and the bare1 stream (milestone A closes)

**Files:**
- Modify: `host/src/kc/mcu/mcu_model.cpp` (`register_stepqueue`, `register_flush_callback`, `flush_moves`), `host/include/ph/kc/mcu_model.h` (the comment fix of the flush callback only), `host/test/kc/p3/test_mcu_connect.cpp`
- Create: `host/test/kc/p3/test_mcu_flush.cpp`

**Interfaces:**
- Consumes: `chelper::StepCompress`, `chelper::StepperSync::flush(uint64_t, uint64_t)`, U.6 connect (the steppersync), everything above.
- Produces: `register_stepqueue`, `register_flush_callback`, `flush_moves` (contract §4.12; the callback receives `(print_time, print_time_to_clock(print_time))`, `mcu.py:972`, not the clear-history clock); with this task every item of HO-2 exists. **HO-2 point: the controller merges `s3-mcu` into `stage2-core` and into motion, io and misc once U.12 is committed, `UT mcu_` ends `72 passed, 0 failed, 0 skipped` and `bash host/tools/kc_check_paths.sh` is ok on the committed tree.**

- [ ] **Step 1: Write the failing tests** (3):
```cpp
KC_TEST(mcu_flush_callbacks_and_early_returns) { /* (test_mcu_flush.cpp) callbacks A and B recorded; before connect() flush_moves(1.0, 0.5) calls neither (no steppersync); after identify and connect it calls A then B with (1.0, 168000000); flush_moves(-0.5, -1.0) calls neither (clock < 0, mcu.py:970-971);
   on the rpi model a callback gets (1.0, 50000000) */ }
KC_TEST(mcu_flush_register_stepqueue_order) { /* (test_mcu_flush.cpp; a helper in the anonymous namespace runs the scene for a given registration order and returns the bytes of the records the flush adds, so the test body calls it twice)
   scene: two chelper::StepCompress sc0(8), sc1(11), each fill(4200, 22, 21), declared BEFORE the fixture; identify; register_stepqueue(&sc0) then (&sc1) (the twin: (&sc1) then (&sc0)); connect (it builds the steppersync from the list); n0 = sink().records().size(); queue one distinct message per queue as test_chelper.cpp does,
   sc0.queue_msg({1, 2, 3}, 3) and sc1.queue_msg({4, 5, 6}, 3); flush_moves(1.0, 0.5) throws nothing;
   KC_CHECK_EQ on the records after n0: exactly two, both from_python false and with equal cq, bytes {01 02 03} then {04 05 06} (the vendored steppersync_flush takes the message of the lowest req_clock and, on equal clocks (both queues have last_step_clock 0), the queue first in the list: registration order, [c00] tape rows 114-115);
   twin (registration order sc1, sc0 and the same two messages): bytes {04 05 06} then {01 02 03}, so the two runs differ and a register_stepqueue that does nothing, or one that ignores the order, fails; the clocks of the records are not asserted */ }
KC_TEST(mcu_connect_bare1_stream) { /* (test_mcu_connect.cpp) cfg "[mcu]\nserial: /dev/serial/by-id/kc-bare1-unused\n"; the m01 construction order of F2b 4 with the model's own API: per rail x, y, z: oid = create_oid() and a callback adding "config_stepper oid=<oid> step_pin=<s> dir_pin=<d> invert_step=0 step_pulse_ticks=336", then
   pins().setup_pin("digital_out", "!<enable>") + setup_max_duration(0.), then pins().setup_pin("endstop", "^<pin>"); x PE2 PE3 !PE4 ^PA0, y PE5 PE6 !PE7 ^PA1, z PD4 PD5 !PD6 ^PA2; then the extruder: setup_pin("adc", "PC0") with setup_adc_sample(0.001, 8, 1290.5 / 32760.0, 32302.5 / 32760.0, 4) and setup_adc_callback(0.3, cb),
   setup_pin("pwm", "PB0") with setup_max_duration(5.0), setup_cycle_time(0.1, false), setup_start_value(0., 0.), then its stepper (oid = create_oid(), PD7 PD8) and setup_pin("digital_out", "!PD9") + setup_max_duration(0.). identify(), connect(): sent_equals with the 18 config texts, finalize, 2 init texts of [m01] m.jsonl:
   allocate_oids count=16 | config_stepper oid=0 step_pin=PE2 dir_pin=PE3 invert_step=0 step_pulse_ticks=336 | config_digital_out oid=10 pin=PE4 value=1 default_value=1 max_duration=0 | config_endstop oid=1 pin=PA0 pull_up=1 | config_trsync oid=2
   | config_stepper oid=3 step_pin=PE5 dir_pin=PE6 ... | config_digital_out oid=11 pin=PE7 value=1 default_value=1 max_duration=0 | config_endstop oid=4 pin=PA1 pull_up=1 | config_trsync oid=5 | config_stepper oid=6 step_pin=PD4 dir_pin=PD5 ... | config_digital_out oid=12 pin=PD6 value=1 default_value=1 max_duration=0
   | config_endstop oid=7 pin=PA2 pull_up=1 | config_trsync oid=8 | config_analog_in oid=13 pin=PC0 | config_digital_out oid=14 pin=PB0 value=0 default_value=0 max_duration=840000000 | set_digital_out_pwm_cycle oid=14 cycle_ticks=16800000 | config_stepper oid=9 step_pin=PD7 dir_pin=PD8 ... | config_digital_out oid=15 pin=PD9 value=1 default_value=1 max_duration=0
   | finalize_config crc=3215279577 (F5 C10: 18 lines, 982 bytes) | query_analog_in oid=13 clock=189840000 sample_ticks=168000 sample_count=8 rest_ticks=50400000 min_value=1290 max_value=32303 range_check_count=4 | queue_digital_out oid=14 clock=33600000 on_ticks=0 */ }
```
- [ ] **Step 2: See it fail.** `UT mcu_flush_` stops with `undefined reference to ph::kc::McuModel::flush_moves`; the bare1 test is run by Step 4.
- [ ] **Step 3: Implement** in `mcu_model.cpp` per `mcu.py:960-980`: `register_stepqueue` appends the pointer (the objects belong to the caller and must outlive the steppersync, which `_connect` already builds from this list); `register_flush_callback` appends; `flush_moves`: nothing when the steppersync is absent, `clock = print_time_to_clock(print_time)`, nothing when `clock < 0`, every callback by index with `(print_time, clock)`, `clear_history_clock = max(0, print_time_to_clock(clear_history_time))`, `StepperSync::flush`, a non-zero result is `McuError("Internal error in MCU '<name>' stepcompress")`. Fix the comment of the callback parameter in `mcu_model.h` (the second argument is the clock of `print_time`).
- [ ] **Step 4: See it pass.** `UT mcu_` ends `72 passed, 0 failed, 0 skipped`; if `mcu_connect_bare1_stream` differs in one line or in the CRC, the wrong unit is the one whose text differs from the line above, never the test.
- [ ] **Step 5: Commit**, subject "kc: U.12 McuModel step queues, flush and the bare1 stream"; then, on the committed tree, `bash host/tools/kc_check_paths.sh` ends ok (rules 4, 6, 7 over every file of the track; HO-2 starts only when this is ok too). A check, not a wait: when HO-G is already in `s3-mcu` the controller also runs `KG G4 --track p3 --branch --only 9` (the ASan/UBSan unit run catches a `McuModel` member-order defect before motion, io and misc receive the class); a `[FAIL` line is fixed in the unit it names before HO-2.

### Task U.13: Merge-readiness check and the mcu as-built note

**Files:**
- Create: `docs/dev/kc-as-built-p3-mcu.md`

**Interfaces:**
- Consumes: HO-G merged into `s3-mcu` (`g4.sh` stage functions; check with `KG G4 --track p3 --dry-run`, which prints 11 stages with commands); U.1 to U.12 committed.
- Produces: the track's verdict (contract §2.1 `mcu` row) and the note with the interfaces frozen for motion, io, misc, gate and the controller.

- [ ] **Step 1: Check the tree is clean and complete.** `git status --short` prints nothing; `command grep -h 'KC_TEST(mcu_' host/test/kc/p3/test_mcu_*.cpp | wc -l` prints 72; `bash host/tools/kc_check_paths.sh` ends ok (rules 4, 6, 7 over every file of the track).
- [ ] **Step 2: Run G1 stage 1 and 2 (`dict_` stays green).** `KG G1 --track p3 --branch --only 1,2`: the stage-2 line `unit dict_ 10 passed, 0 failed, 0 skipped [ok]` is present, no line holds `[FAIL`, and, as `--only` prints no verdict, the last line is `gate: stages 1,2 done (partial run, no verdict)`.
- [ ] **Step 3: Run the branch gate.** `KG G4 --track p3 --branch`. Pass: `g4 inputs: 32 scenarios [ok]`, `g4 build musl: kc_p3_tests [ok]`, `g4 build glibc: kc_run [ok]`, `g4 unit mcu: 72 passed, 0 failed, 0 skipped [ok]` (the name check of stage 3 passes: every `--list` name starts with a track token and holds no other), `g4 pi: 32 private homes built [ok]`, `g4 san unit: <n> passed, 0 failed, 0 skipped [ok]` (the ASan/UBSan run of the units; the destruction order of `SinkQueue`, `StepperSync` and `TrDispatch` is what it can catch; fix the member order, not the test), the shared lines of stages 10 and 11, stages 5 to 8 and the `kc_run` part of 9 print their partial note `needs motion io misc`, and the last line is `GATE G4: PASS (partial: ...)`. A `[FAIL` line stops the task: fix the cause in the unit it names and rerun that stage with `--only <number>`.
- [ ] **Step 4: Write `docs/dev/kc-as-built-p3-mcu.md`** (counts and times from the Step 3 run): the frozen interfaces (the public classes of `mcu_model.h` and `Dictionary`, with the additions `get_max_stepper_error` and the shells of U.10 and U.11 and the flush callback meaning), the private `McuModel` rules (raw queue by ordinal, `pins_` keeps objects built through `setup_pin`, member order), the 72 test names by file, the measured numbers (tests per file, gate stage times, `dict_` 10 passed), the doubles and duplications of the track as accepted (`FakeStepper`, the fake `error_mcu` row and `McuFixture`, whose `Printer` set-up repeats the `TestPrinter` member list and the `TestPrinter::root` steps because it needs `StartArgs` dictionaries, Changes entry 14; the `kMain`/`kTwo` configs and `strip_i` live once in `mcu_testenv.h`), the deviations from the contract (each entry of the Changes section that names this track, the `CANBUS_BRIDGE` handler, the empty-parser default messages not preloaded: `identify` is not in `dictionary()` before identify), the facts with no stream effect left untested (the `reset`, `config_reset` and `SERIAL_BAUD` state of `_mcu_identify`, the restart lists, `queue_pwm_out` as `on_restart`: nothing in file mode sends them), the statement that c00's 29 oids, 45 C-class lines and `finalize_config crc=942140474` are pinned by G4 stage 6 on the merged tree and not by a unit test (the lines derive from the owner chain and stay out of committed files, rules 4 and 8), while the m01 stream (18 lines, crc 3215279577) and the rpi pair (crc 3912464276) are pinned here, and the open items (the Python `TypeError` text of a missing dictionary, `%.17g` text of a non-integral constant, the real `linux.dict` is exercised only at G4 stage 5 and 6). The note names no person, no LAN address and no Wi-Fi name (guard check e does not scan `docs/`): `command grep -n -i -E 'jose[p]h|@|[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+|wi-?fi' docs/dev/kc-as-built-p3-mcu.md` prints nothing.
- [ ] **Step 5: Commit, then rerun only the `paths` stage.** Commit the note, subject "kc: U.13 mcu as-built note"; `KG G4 --track p3 --branch --only 10` prints the `paths` lines `[ok]`, no `[FAIL`, and ends `gate: stages 10 done (partial run, no verdict)` on the clean tree (a docs-only commit after the gate run needs only that stage).
