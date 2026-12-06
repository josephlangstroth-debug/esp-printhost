# Stage 2 Plan 2, io track (thermistor numerics, TMC tables, heaters, sensors, fans, output pins, adxl345, tmc2209)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the thermal and I/O objects of the config phase, including the owner thermistor pairs, with Klipper's reads, registrations and config commands.

**Architecture:** Numerics and data tables first (thermistor through `pynum`, TMC field tables, default sensors), then `PrinterHeaters` with the sensor rows, the heater and fan units, the SPI and UART based units, and the 24 factory rows; tests share one rig header owned by this track.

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

## Track io

Branch `s3-io`, worktree `wt-s3-io` (beside `tools/`, contract §2.1), forked from `stage2-core` at HO-0. The track builds the F2b scope of contract §6.3: `heaters` with the default-sensor machinery (19 default sections, 16 hits), the thermistor numerics and the owner pairs of §7, the ADC sensors with `query_adc`, `temperature_sensor`, `temperature_mcu`, the `raspberry_pi` host-sensor stub, `heater_bed`, `verify_heater`, `pid_calibrate`, the three fans, `output_pin` with the ten display rows of D31, `adxl345` with its SPI helper, `tmc2209` with `tmc_uart` and the whole `tmc2208`/`tmc2209` tables.
It hands nothing to another track before the merge (§2.2): motion's `PrinterExtruder` calls `PrinterHeaters::setup_heater` through the abstract class the base landed (§4.17), and the concrete one arrives with the merge (HO-4).
Tasks I.1-I.4 need no hand-off; I.5-I.14 need HO-1 (`Printer`, `Config`, registry, E writer) and HO-2 (`McuModel`, `McuAdc`, the `Dictionary` additions) merged into `s3-io`; I.15 also needs HO-G (`g4.sh`).
The gate that closes the track is `kc_gate.sh G4 --track p3 --branch` with `GATE_PREFIX=s2-p3-io-` (group `io_`; stage 8 runs the four `io_thermistor_` tests here), Task I.15.

Track conventions (every task). Every command typed on the laptop says `command grep` (grep is aliased to ugrep; plain `grep` appears only inside script texts and cluster run strings). Cluster jobs only (rule 5): the laptop edits files, drives jobs, runs `git` and text filters (`grep`, `sed`, `awk`, `diff`, `wc`); it never runs a compiler, a test executable or any Python. `UT <name> <filter>` is a textual shorthand, written out literally: `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000 host/tools/jogelab-test.sh --name s2-p3-io-<name> --target kc_p3_tests --run './kc_p3_tests <filter>'` (musl, contract §2.4; every job name of this track starts `s2-p3-io-`, and after a file of `host/` was deleted or renamed a job takes a new name, rule 9). A C++ run passes when its last line is `<n> passed, 0 failed, 0 skipped` with the `n` the step names (the filter is a substring match; exit 77 is a failure); a build error or `FAIL <name>` is the expected result of every see-it-fail step. A Python unittest run passes when its last line is exactly `OK` and any skipped is a failure (no task of this track runs a Python unittest; the one oracle job of I.1 Step 1 runs a Python one-liner on the cluster). No run string contains a single quote (`jogelab-test.sh` puts it inside single quotes); write double quotes inside it. Source facts: `K/` and `F2b` are as in the contract header; a line number below is a line of `K/extras/<module>.py` unless a path says otherwise; read the cited Python in full before porting it. Test files are `host/test/kc/p3/test_io_<unit>.cpp`; test names are `io_<unit>_<behaviour>`, the token `io_` only at position 0 and none of `core_ mcu_ motion_ misc_` anywhere else (§3.9: write `mcutemp`, never `temperature_mcu_`; no word ending in `io`, such as `ratio`, `scenario` or `gpio`, before an underscore); the four names `io_thermistor_*` of §7 exist exactly once each and no other test name contains `io_thermistor_` (G4 stage 8 expects 4). Every test file puts `using namespace ph::kc;` after its includes (the only namespace it opens; `ph::cfg` names are written in full) and every helper of it sits in an anonymous namespace; a test includes the private headers of this track as `"../../../src/kc/io/<unit>.h"` and the shared helper header `test_io_util.h` (Task I.5) by name. Help rule: a test of a unit that registers commands checks each command through `help_of(rig, cmd)` (Task I.5), which is `std::nullopt` exactly where the Python passes no `desc` and otherwise equals the string literal of the Python `cmd_<name>_help` (`command grep -n '_help =' K/extras/<file>`; the implementer pastes the literal into the expected value: C14; no gate compares help text, E rows carry none). Status rule: a test of a module checks `has_get_status()` against whether the Python object defines `get_status` (the flags are listed in the I.15 note). Units are classes in `ph::kc`, headers beside the sources in `host/src/kc/io/` (never in `host/include`), each file starts `// SPDX-License-Identifier: GPL-3.0-only`. Port rules for every unit: a Python `printer.load_object(config, x)` is `printer.load_as<T>` or `load_object` (it writes a row), a `lookup_object` is `lookup_as` (none); every registration passes a `lbl::` constant (the owner or `by` label of D41, identifier rule of §4.4, in `host/include/ph/kc/labels_io.h`, appended to `kLabelsIo`; the four shared texts `load_config`, `load_config_prefix`, `add_printer_objects`, `add_early_printer_objects` are `labels_core.h`'s: include, never define; mux commands register with owner `<anon>` through `register_mux_command`); config getters take typed defaults (`0.` is `PyVal::real(0.0)`, `0` is `PyVal::integer(0)`, a bound written `0.` is `PyNum::real(0.0)`) in the order of the cited lines, and the texts of F2b 3 and §6.3 are ported character for character; every method listed in the "Shell" column of §6.3 is a body that throws `NotPortedError("<Class.method>", <plan>)` and takes no parameters until its plan; a handler body inside the cut is real. Guard words (rule 6) stay out of every `host/src/kc` and `host/include/ph/kc` file, comments included: write `real`, call `py_log`/`py_pow`/`py_exp` only through those names, no `std::pow`. Temporaries rule: never pass an indexed or dereferenced temporary (a container element, a `std::optional` dereference, a `string_view` of a returned string) to `KC_CHECK_EQ` or `CHECK`; bind the value to a named local first, because `KC_CHECK_EQ` keeps a reference to each side and the gate's sanitizer stage runs every test under ASan. Config constants: each test file defines the config constants it uses in its own anonymous namespace as `const std::string` (`kMcu` = `"[mcu]\nserial: /dev/example\n"`, and `kBed`, `kBedCfg`, `kPin`, `kAdxl`, `kTmc` from the text of the task that names them), never through another test file. Test doubles: the duplication of fixtures and test doubles across `p3_testenv.h`, `mcu_testenv.h`, `motion_testenv.h` and `test_io_util.h` (each track owns its own test header and every helper sits in an anonymous namespace of the one test executable) is mandated by contract §3.9 and Changes entries 14, 16, 17 and 41; this track's as-built note (I.15) lists the doubles of `test_io_util.h`. Commit: `git add <the Files of the task>`, then `git commit -m "<subject>" -m "<the session's Co-Authored-By trailer>"`, local only.

### Task I.1: Thermistor numerics (`Thermistor`, `sorted_points`, `adc_minmax`) and the owner pairs

**Files:**
- Create: `host/src/kc/io/thermistor.h`, `host/src/kc/io/thermistor.cpp`, `host/test/kc/p3/test_io_thermistor.cpp`
- Modify: `host/cmake/kc/p3_io.cmake` (only when Step 3's `grep` prints nothing)

**Interfaces:**
- Consumes: `ph::kc::pynum` (`py_log`, `py_pow`, `py_math_pow`, `py_exp`, `py_sqrt`, `py_div`, `py_int`; `pynum.h`), §7 route table; no hand-off.
- Produces: `class Thermistor` (`Thermistor(double pullup, double inline_resistor)`; `void setup_coefficients(double t1, double r1, double t2, double r2, double t3, double r3)` = `K/extras/thermistor.py:17-41`; `void setup_coefficients_beta(double t1, double r1, double beta)` = `:42-48`; `double calc_adc(double temp) const` = `:56-69`; `c1() c2() c3()`; every `/` of the three methods goes through `py_div`), `using ThermPoint = std::pair<double, double>; std::array<ThermPoint, 3> sorted_points(std::array<ThermPoint, 3>)` (stable, Python tuple order: temperature, then resistance; `:99`), `std::pair<double, double> adc_minmax(const std::function<double(double)>& calc_adc, double min_temp, double max_temp)` (`[calc_adc(min), calc_adc(max)]` then Python `sorted` of two numbers; `adc_temperature.py:34-36`; the production caller is `PrinterADCtoTemperature::setup_minmax` of I.6, which passes its own `calc_adc`; the test passes `[&](double t) { return th.calc_adc(t); }`).

- [ ] **Step 1: Write the failing tests** `test_io_thermistor.cpp` (`#include "../kctest.h"`, `"../../../src/kc/io/thermistor.h"`, `<ph/kc/pynum.h>`, `<cmath>`, `<algorithm>`, `<functional>`). Helpers `epcos()` = `Thermistor(4700.0, 0.0)` with `setup_coefficients(25.0, 100000.0, 150.0, 1641.9, 250.0, 226.15)`, `atc()` likewise with `(25.0, 100000.0, 160.0, 1074.0, 300.0, 82.78)` (data of `temperature_sensors.cfg:56-72`). Oracle values: contract §7 and F2b 6.1 (`F2b-evidence/f2b_thermistor.txt`). Beta-fallback oracle, measured once before the last two lines of `io_ntcmath_beta_path` are written: `/home/joseph/klipper-esp32-full/tools/jogelab-py.sh --name s2-p3-io-beta-oracle -- python3 -c "import math; k=-273.15; i1=1./(25.-k); i2=1./(150.-k); i3=1./(250.-k); l1=math.log(100000.); l2=math.log(1500.); l3=math.log(335.); i12,i13=i1-i2,i1-i3; l12,l13=l1-l2,l1-l3; q12,q13=l1**3-l2**3,l1**3-l3**3; c3=(i12-i13*l12/l13)/(q12-q13*l12/l13); print(c3<=0., (1./(l13/i13)).hex())"` prints one line `True 0x<hex>` (`True` says the points reach the fallback of `thermistor.py:34-39`; any other first word stops the task); the hex literal is pasted as the expected `c2`.
```cpp
KC_TEST(io_thermistor_coefficients_epcos) { Thermistor t = epcos();
  KC_CHECK_BITS_EQ(t.c1(), 0x1.7a9b7ea4659f5p-11); KC_CHECK_BITS_EQ(t.c2(), 0x1.c697aa0bbff68p-13); KC_CHECK_BITS_EQ(t.c3(), 0x1.7f83547a7bb4ap-24); }
KC_TEST(io_thermistor_coefficients_atc) { Thermistor t = atc();
  KC_CHECK_BITS_EQ(t.c1(), 0x1.a13dc57955b30p-11); KC_CHECK_BITS_EQ(t.c2(), 0x1.bff8472c64e91p-13); KC_CHECK_BITS_EQ(t.c3(), 0x1.16715e1b87774p-24); }
KC_TEST(io_thermistor_calc_adc_values) {   // the five values of the §7 table
  KC_CHECK_BITS_EQ(epcos().calc_adc(0.0),   0x1.f8d8034d3f359p-1); KC_CHECK_BITS_EQ(epcos().calc_adc(130.0), 0x1.77435f999a5e2p-2);
  KC_CHECK_BITS_EQ(epcos().calc_adc(260.0), 0x1.42bc73d9edf83p-5); KC_CHECK_BITS_EQ(atc().calc_adc(0.0),    0x1.f94f108463276p-1);
  KC_CHECK_BITS_EQ(atc().calc_adc(290.0),   0x1.461da82760c49p-6); }
KC_TEST(io_thermistor_pairs) {   // mcu.py:520-525 with sample_count 8 and ADC_MAX 4095: max_adc = 32760.0; the formula is copied here (McuAdc itself is the mcu track's mcu_adc_thermistor_clamps; I.6 checks the sensor's floats)
  const double max_adc = 8 * 4095.0;
  Thermistor te = epcos(), ta = atc(); std::function<double(double)> fe = [&](double t) { return te.calc_adc(t); }, fa = [&](double t) { return ta.calc_adc(t); };   // the callable that PrinterADCtoTemperature::setup_minmax passes (I.6)
  struct P { bool is_atc; double tmin, tmax; int64_t lo, hi; };
  for (P p : {P{false, 0.0, 130.0, 12005, 32303}, P{true, 0.0, 290.0, 652, 32332}, P{false, 0.0, 260.0, 1290, 32303}}) {
    auto [a, b] = adc_minmax(p.is_atc ? fa : fe, p.tmin, p.tmax);
    KC_CHECK_EQ(std::max<int64_t>(0, std::min<int64_t>(0xffff, ph::kc::pynum::py_int(a * max_adc))), p.lo);
    KC_CHECK_EQ(std::max<int64_t>(0, std::min<int64_t>(0xffff, ph::kc::pynum::py_int(std::ceil(b * max_adc)))), p.hi); }
  auto [a, b] = adc_minmax(fe, 0.0, 130.0);   // F2b 3.13 intermediates: product before int and before ceil
  KC_CHECK_BITS_EQ(a * max_adc, 12005.489936119076); KC_CHECK_BITS_EQ(b * max_adc, 32302.115039980134);
  auto [c, d] = adc_minmax(fa, 0.0, 290.0);
  KC_CHECK_BITS_EQ(c * max_adc, 652.0724578938944); KC_CHECK_BITS_EQ(d * max_adc, 32331.87067930221); }
KC_TEST(io_ntcmath_beta_path) { Thermistor t(4700.0, 0.0); t.setup_coefficients_beta(25.0, 100000.0, 3974.0);   // the Honeywell default sensor
  KC_CHECK_BITS_EQ(t.c3(), 0.0); KC_CHECK_BITS_EQ(t.c2(), 1.0 / 3974.0);
  double inv_t1 = 1.0 / (25.0 - -273.15); KC_CHECK_BITS_EQ(t.c1(), inv_t1 - t.c2() * ph::kc::pynum::py_log(100000.0));
  NEAR(t.calc_adc(25.0), 100000.0 / (4700.0 + 100000.0), 1e-9);
  KC_CHECK_BITS_EQ(epcos().calc_adc(-273.15), 1.0); KC_CHECK_BITS_EQ(epcos().calc_adc(-300.0), 1.0);   // thermistor.py:58-59
  Thermistor f(4700.0, 0.0); f.setup_coefficients(25.0, 100000.0, 150.0, 1500.0, 250.0, 335.0);   // thermistor.py:34-39: these points give c3 < 0, so the fallback runs with beta = ln_r13 / inv_t13 and returns
  KC_CHECK_BITS_EQ(f.c3(), 0.0); KC_CHECK_BITS_EQ(f.c2(), 0x<paste>); }   // c2 = 1. / beta: the hex literal printed by the beta-fallback oracle of Step 1 replaces 0x<paste>
KC_TEST(io_ntcmath_sorted_points) { using P = ThermPoint;
  auto s = sorted_points({P{300.0, 82.78}, P{25.0, 100000.0}, P{160.0, 1074.0}});
  CHECK(s[0] == P(25.0, 100000.0) && s[1] == P(160.0, 1074.0) && s[2] == P(300.0, 82.78));
  auto u = sorted_points({P{25.0, 9.0}, P{25.0, 3.0}, P{10.0, 1.0}}); CHECK(u[0] == P(10.0, 1.0) && u[1] == P(25.0, 3.0) && u[2] == P(25.0, 9.0)); }
KC_TEST(io_ntcmath_division_errors) { Thermistor t(4700.0, 0.0);
  try { t.setup_coefficients(25.0, 1.0, 150.0, 1.0, 250.0, 2.0); CHECK(false); }   // ln_r12 == 0 : Python ZeroDivisionError
  catch (const ph::kc::pynum::PyError& e) { KC_CHECK_EQ(int(e.kind()), int(ph::kc::pynum::PyError::Kind::ZeroDivision)); KC_CHECK_EQ(std::string(e.what()), "float division by zero"); } }
```
- [ ] **Step 2: See it fail.** `UT thermistor io_` Expected: build error `thermistor.h: No such file or directory`.
- [ ] **Step 3: Implement** `thermistor.h/.cpp` (`class Thermistor` in `ph::kc`; port the operation list of F2b 3.5 literally, Python left-to-right order, constants `K = -273.15`; `calc_adc` tests `if self.c3:` as `c3 != 0.0`; the beta fallback of `:34-39` calls `setup_coefficients_beta(t1, r1, ln_r13 / inv_t13)` and returns, with no log line). First run `command grep -n 'src/kc/io' host/cmake/kc/p3_io.cmake`: it must print the glob line the base landed; if it prints nothing, add `file(GLOB KC_IO_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/../../src/kc/io/*.cpp)` and `target_sources(ph_kc_units PRIVATE ${KC_IO_SRC})` and record that in the as-built note (Task I.15).
- [ ] **Step 4: See it pass.** `UT thermistor io_thermistor_` ends `4 passed, 0 failed, 0 skipped`; `UT ntcmath io_` ends `7 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): io thermistor numerics through pynum with the owner pairs`.

### Task I.2: TMC field tables (`tmc2208`, `tmc2209`) and `FieldHelper`

**Files:**
- Create: `host/src/kc/io/tmc_fields.h`, `host/src/kc/io/tmc_fields.cpp`, `host/test/kc/p3/test_io_tmc_fields.cpp`

**Interfaces:**
- Consumes: nothing (data of `K/extras/tmc2208.py:11-175` and `tmc2209.py:11-52`; no hand-off).
- Produces: `struct FieldDef { const char* name; uint32_t mask; }`, `struct RegFields { const char* reg; std::vector<FieldDef> fields; }`; `tmc2208_registers()`, `tmc2209_registers()` (`const std::vector<std::pair<const char*, uint32_t>>&`, dict order), `tmc2208_read_registers()`, `tmc2209_read_registers()` (`const std::vector<const char*>&`), `tmc2208_fields()`, `tmc2209_fields()` (`const std::vector<RegFields>&`, dict order; tmc2209 = tmc2208's with the five replaced or added entries appended in the order COOLCONF, IOIN, SGTHRS, SG_RESULT, TCOOLTHRS), `tmc_signed_fields()` (`cur_a cur_b pwm_scale_auto`); `class FieldHelper` (`FieldHelper(const std::vector<RegFields>& tables, const std::vector<const char*>& signed_fields)`; `std::optional<std::string> lookup_register(std::string_view field) const` with Python's last-register-wins; `int64_t get_field(std::string_view field, std::optional<uint32_t> reg_value = {}, std::optional<std::string> reg_name = {}) const`; `uint32_t set_field(std::string_view field, int64_t value, std::optional<uint32_t> reg_value = {}, std::optional<std::string> reg_name = {})` stores into the ordered `registers()` (`const std::vector<std::pair<std::string, uint32_t>>&`, first-set order, as `tmc.py:18-50`; the field mask arithmetic on `uint64_t`); `struct ConfigKind { bool is_bool; int64_t minval, maxval; }; static ConfigKind config_kind(uint32_t mask, bool is_signed)` = the `maxval`/`ffs` rule of `tmc.py:52-65`).

- [ ] **Step 1: Write the failing tests** (`test_io_tmc_fields.cpp`; counts measured over the two sources by `awk`, F2b 3.11):
```cpp
KC_TEST(io_tmcfields_table_counts) {
  auto total = [](const std::vector<RegFields>& v) { size_t n = 0; for (auto& r : v) n += r.fields.size(); return n; };
  KC_CHECK_EQ(tmc2208_registers().size(), 20u); KC_CHECK_EQ(tmc2208_read_registers().size(), 14u); KC_CHECK_EQ(tmc2208_fields().size(), 21u); KC_CHECK_EQ(total(tmc2208_fields()), 98u);
  KC_CHECK_EQ(tmc2209_registers().size(), 24u); KC_CHECK_EQ(tmc2209_read_registers().size(), 15u); KC_CHECK_EQ(tmc2209_fields().size(), 26u); KC_CHECK_EQ(total(tmc2209_fields()), 115u);
  KC_CHECK_EQ(tmc_signed_fields().size(), 3u); }
KC_TEST(io_tmcfields_masks_and_order) {   // spot masks and the order the dicts have in the source
  auto mask = [](const std::vector<RegFields>& t, std::string r, std::string f) { for (auto& x : t) if (r == x.reg) for (auto& d : x.fields) if (f == d.name) return d.mask; return 0xdeadu; };
  const auto& t9 = tmc2209_fields();
  KC_CHECK_EQ(mask(t9, "GCONF", "pdn_disable"), 0x40u); KC_CHECK_EQ(mask(t9, "GCONF", "mstep_reg_select"), 0x80u); KC_CHECK_EQ(mask(t9, "CHOPCONF", "mres"), 0x0fu << 24);
  KC_CHECK_EQ(mask(t9, "DRV_STATUS", "cs_actual"), 0x1fu << 16); KC_CHECK_EQ(mask(t9, "IOIN", "spread_en"), 0x100u); KC_CHECK_EQ(mask(t9, "IOIN", "version"), 0xffu << 24);
  KC_CHECK_EQ(mask(t9, "COOLCONF", "seimin"), 0x8000u); KC_CHECK_EQ(mask(t9, "SGTHRS", "sgthrs"), 0xffu); KC_CHECK_EQ(mask(t9, "SG_RESULT", "sg_result"), 0x3ffu); KC_CHECK_EQ(mask(t9, "TCOOLTHRS", "tcoolthrs"), 0xfffffu);
  KC_CHECK_EQ(std::string(t9[21].reg), "COOLCONF"); KC_CHECK_EQ(std::string(t9[22].reg), "IOIN"); KC_CHECK_EQ(std::string(t9[25].reg), "TCOOLTHRS");
  KC_CHECK_EQ(std::string(tmc2209_registers()[20].first), "TCOOLTHRS"); KC_CHECK_EQ(tmc2209_registers()[20].second, 0x14u); KC_CHECK_EQ(tmc2209_registers()[23].second, 0x41u);
  KC_CHECK_EQ(std::string(tmc2209_read_registers().back()), "SG_RESULT"); }
KC_TEST(io_tmcfields_helper_get_set) {
  FieldHelper f9(tmc2209_fields(), tmc_signed_fields()), f8(tmc2208_fields(), tmc_signed_fields());
  auto lr_enn = f9.lookup_register("enn"); auto lr_ver = f9.lookup_register("version"); auto lr_enn8 = f8.lookup_register("enn"); auto lr_sel = f9.lookup_register("sel_a");   // named locals: KC_CHECK_EQ keeps a reference (Track conventions)
  CHECK(lr_enn && lr_ver && lr_enn8 && lr_sel);
  KC_CHECK_EQ(*lr_enn, "IOIN"); KC_CHECK_EQ(*lr_ver, "IOIN"); KC_CHECK_EQ(*lr_enn8, "IOIN@TMC220x");   // last register wins
  KC_CHECK_EQ(*lr_sel, "IOIN@TMC220x"); CHECK(!f9.lookup_register("en_pwm_mode")); CHECK(!f9.lookup_register("diag0_stall"));
  f9.set_field("pdn_disable", 1); f9.set_field("senddelay", 2); f9.set_field("mres", 2); f9.set_field("irun", 25); f9.set_field("ihold", 25); f9.set_field("iholddelay", 8);
  KC_CHECK_EQ(f9.registers()[0].first, "GCONF"); KC_CHECK_EQ(f9.registers()[0].second, 0x40u); KC_CHECK_EQ(f9.registers()[1].second, 0x200u); KC_CHECK_EQ(f9.registers()[2].second, 0x02000000u);
  KC_CHECK_EQ(f9.registers()[3].first, "IHOLD_IRUN"); KC_CHECK_EQ(f9.registers()[3].second, 0x00081919u); KC_CHECK_EQ(f9.get_field("irun"), 25);
  KC_CHECK_EQ(f9.get_field("cur_a", 0x1ffu, std::string("MSCURACT")), -1); KC_CHECK_EQ(f9.get_field("cur_a", 0x0ffu, std::string("MSCURACT")), 255); KC_CHECK_EQ(f9.get_field("cur_a", 0x100u, std::string("MSCURACT")), -256); }
KC_TEST(io_tmcfields_config_kind) {   // tmc.py:52-65: maxval = mask >> ffs(mask); 1 is the boolean path
  auto k = [](uint32_t m, bool s) { return FieldHelper::config_kind(m, s); };
  CHECK(k(0x8000, false).is_bool); CHECK(k(0x1u << 18, false).is_bool); CHECK(!k(0x0f, false).is_bool);
  KC_CHECK_EQ(k(0x0f, false).maxval, 15); KC_CHECK_EQ(k(0x0f, false).minval, 0); KC_CHECK_EQ(k(0xffu, false).maxval, 255); KC_CHECK_EQ(k(0x0fu << 16, false).maxval, 15);
  KC_CHECK_EQ(k(0x1ff, true).minval, -256); KC_CHECK_EQ(k(0x1ff, true).maxval, 255); }
```
- [ ] **Step 2: See it fail.** `UT tmcfields io_tmcfields_` Expected: build error `tmc_fields.h: No such file or directory`.
- [ ] **Step 3: Implement** both files; the tables are a transcription of the two Python files in source order (the IOIN of `tmc2208` stays under the two keys `IOIN@TMC222x` and `IOIN@TMC220x`); no `FieldFormatters` (DUMP_TMC text is out of scope, Q4).
- [ ] **Step 4: See it pass.** `UT tmcfields io_` ends `11 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): tmc2208 and tmc2209 field tables with FieldHelper`.

### Task I.3: TMC current helper numerics

**Files:**
- Create: `host/src/kc/io/tmc_current.h`, `host/src/kc/io/tmc_current.cpp`, `host/test/kc/p3/test_io_tmc_current.cpp`

**Interfaces:**
- Consumes: `py_sqrt`, `py_int` (`pynum.h`; D40 sites `tmc2130.py:142, 149`); no hand-off.
- Produces: `struct CurrentBits { bool vsense; int irun; int ihold; }`; `int tmc_current_bits(double current, double sense_resistor, bool vsense)` (`tmc2130.py:137-143`, `int(...)` through `py_int`, clamp 0..31); `double tmc_current_from_bits(int cs, double sense_resistor, bool vsense)` (`:144-149`); `CurrentBits tmc_calc_current(double run_current, double hold_current, double sense_resistor)` (`:150-162`, including the `irun == 31` vsense retry); `constexpr double kTmcMaxCurrent = 2.000`.

- [ ] **Step 1: Write the failing tests** (`test_io_tmc_current.cpp`; bits from F2b 6.4 and `[c00]` `s.jsonl` record 0; the three derived cases are hand-computed from `:137-162`: 3.7683 -> irun 2; 65.37 -> 31 then the vsense-false retry; hold 0.4 -> 13.57 -> ihold 12):
```cpp
KC_TEST(io_tmccurrent_bits_owner_drivers) {
  CurrentBits x = tmc_calc_current(0.8, 2.0, 0.110);   KC_CHECK_EQ(x.vsense, true); KC_CHECK_EQ(x.irun, 25); KC_CHECK_EQ(x.ihold, 25);
  CurrentBits e = tmc_calc_current(0.707, 2.0, 0.110); KC_CHECK_EQ(e.vsense, true); KC_CHECK_EQ(e.irun, 22); KC_CHECK_EQ(e.ihold, 22);
  KC_CHECK_EQ(tmc_current_bits(0.8, 0.110, true), 25); }
KC_TEST(io_tmccurrent_vsense_retry_and_clamp) {
  CurrentBits a = tmc_calc_current(2.0, 2.0, 0.110); KC_CHECK_EQ(a.vsense, false); KC_CHECK_EQ(a.irun, 31); KC_CHECK_EQ(a.ihold, 31);
  CurrentBits b = tmc_calc_current(0.1, 2.0, 0.110); KC_CHECK_EQ(b.vsense, true); KC_CHECK_EQ(b.irun, 2); KC_CHECK_EQ(b.ihold, 2);
  CurrentBits c = tmc_calc_current(0.8, 0.4, 0.110); KC_CHECK_EQ(c.irun, 25); KC_CHECK_EQ(c.ihold, 12);
  KC_CHECK_EQ(tmc_current_bits(100.0, 0.110, true), 31); KC_CHECK_EQ(tmc_current_bits(0.001, 0.110, true), 0); }
KC_TEST(io_tmccurrent_from_bits_status_values) {   // the run_current and hold_current of the status, re-derived from the bits
  KC_CHECK_BITS_EQ(tmc_current_from_bits(25, 0.110, true), 0x1.974b2334f2345p-1); KC_CHECK_BITS_EQ(tmc_current_from_bits(22, 0.110, true), 0x1.684c50601155bp-1); }
```
- [ ] **Step 2: See it fail.** `UT tmccurrent io_tmccurrent_` Expected: build error `tmc_current.h: No such file or directory`.
- [ ] **Step 3: Implement** the three functions in `tmc_current.cpp`; operation order as Python (`sense_resistor + 0.020`, `32. * sr * current * sqrt2 / vref + .5`, `(cs + 1) * vref / (32. * sr * sqrt2)`), `py_sqrt(2.0)` called at each use.
- [ ] **Step 4: See it pass.** `UT tmccurrent io_` ends `14 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): tmc current helper numerics through pynum`.

### Task I.4: Embedded default-sensor table and its private store

**Files:**
- Create: `host/src/kc/io/sensors_default.h`, `host/src/kc/io/sensors_default.cpp`, `host/test/kc/p3/test_io_sensdefault.cpp`

**Interfaces:**
- Consumes: `ph::cfg::ConfigStore` (`open_section`, `set_value`, `get_raw`, `sections()`), `ph::cfg::ConfigWrapper`, `ph::cfg::AccessTracker` (`ph/cfg/store.h`, `wrapper.h`); no hand-off. Data: `K/extras/temperature_sensors.cfg` (Klipper's file, not RatOS).
- Produces: `struct DefaultSensors { ph::cfg::ConfigStore store; ph::cfg::AccessTracker tracker; }`; `std::unique_ptr<DefaultSensors> make_default_sensors()` (the 19 sections in file order: the 11 module sections with no options, then the 8 `thermistor <name>` sections with the options of the file, values as the text of the file, option names lower case); `const std::vector<std::string>& default_sensor_section_names()`.

- [ ] **Step 1: Write the failing tests** (`test_io_sensdefault.cpp`):
```cpp
KC_TEST(io_sensdefault_section_names) {
  std::vector<std::string> want = {"adc_temperature", "bme280", "ds18b20", "htu21d", "sht3x", "aht10", "lm75", "spi_temperature", "temperature_host", "temperature_mcu", "temperature_combined",
    "thermistor ATC Semitec 104GT-2", "thermistor ATC Semitec 104NT-4-R025H42G", "thermistor EPCOS 100K B57560G104F", "thermistor Generic 3950", "thermistor SliceEngineering 450",
    "thermistor TDK NTCG104LH104JT1", "thermistor Honeywell 100K 135-104LAG-J01", "thermistor NTC 100K MGB18-104F39050L32"};
  KC_CHECK_EQ(default_sensor_section_names(), want); auto d = make_default_sensors(); KC_CHECK_EQ(d->store.sections().size(), 19u);
  for (size_t i = 0; i < want.size(); i++) KC_CHECK_EQ(std::string(d->store.name_of(d->store.sections()[i])), want[i]); }
KC_TEST(io_sensdefault_thermistor_values) {   // text of temperature_sensors.cfg:47-113; (t1, r1, t2, r2, t3, r3) or (t1, r1, beta)
  struct T { const char* sec; std::vector<const char*> v; };
  const char* o3[] = {"temperature1", "resistance1", "temperature2", "resistance2", "temperature3", "resistance3"};
  std::vector<T> rows = {{"thermistor ATC Semitec 104GT-2", {"20", "126800", "150", "1360", "300", "80.65"}}, {"thermistor ATC Semitec 104NT-4-R025H42G", {"25", "100000", "160", "1074", "300", "82.78"}},
    {"thermistor EPCOS 100K B57560G104F", {"25", "100000", "150", "1641.9", "250", "226.15"}}, {"thermistor Generic 3950", {"25", "100000", "150", "1770", "250", "230"}},
    {"thermistor SliceEngineering 450", {"25", "500000", "200", "3734", "400", "240"}}, {"thermistor TDK NTCG104LH104JT1", {"25", "100000", "50", "31230", "125", "2066"}}};
  auto d = make_default_sensors();
  for (auto& t : rows) for (size_t i = 0; i < 6; i++) { auto v = d->store.get_raw(t.sec, o3[i]); CHECK(v); KC_CHECK_EQ(std::string(*v), std::string(t.v[i])); }
  KC_CHECK_EQ(std::string(*d->store.get_raw("thermistor Honeywell 100K 135-104LAG-J01", "beta")), "3974"); KC_CHECK_EQ(std::string(*d->store.get_raw("thermistor NTC 100K MGB18-104F39050L32", "beta")), "4100");
  CHECK(!d->store.get_raw("thermistor Honeywell 100K 135-104LAG-J01", "temperature2")); }
KC_TEST(io_sensdefault_private_store) {   // reads go to the private tracker of the store only
  auto d = make_default_sensors(); ph::cfg::ConfigWrapper w(d->store, d->tracker, "printer"); auto s = w.getsection("thermistor EPCOS 100K B57560G104F");
  ph::cfg::PyVal r2 = s.getfloat("resistance2", std::nullopt, ph::cfg::PyNum::real(0.0)); CHECK(r2.same_as(ph::cfg::PyVal::real(1641.9)));
  ph::cfg::PyVal b = s.getfloat("beta", ph::cfg::PyVal::none(), std::nullopt, std::nullopt, ph::cfg::PyNum::real(0.0)); CHECK(b.same_as(ph::cfg::PyVal::none()));
  KC_CHECK_EQ(d->tracker.items().size(), 1u); }
```
- [ ] **Step 2: See it fail.** `UT sensdefault io_sensdefault_` Expected: build error `sensors_default.h: No such file or directory`.
- [ ] **Step 3: Implement** both files: a `static` array of `{section, {{option, value}...}}` and a builder that calls `open_section(name, Origin{})` and `set_value(section, lower_name, value, Origin{})` per option; the names vector is filled from the same array.
- [ ] **Step 4: See it pass.** `UT sensdefault io_` ends `17 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): embedded default temperature sensor table`.

### Task I.5: `PrinterHeaters`, the default-sensor load, the eleven sensor module rows, the `thermistor` section row, and the test rig

**Files:**
- Create: `host/src/kc/io/sensors.h`, `host/src/kc/io/heaters.h`, `host/src/kc/io/heaters.cpp`, `host/src/kc/io/sensor_modules.cpp`, `host/src/kc/io/adc_temperature.h`, `host/src/kc/io/adc_temperature.cpp` (here only `make_thermistor_sensor`, Task I.6 fills it), `host/test/kc/p3/test_io_util.h`, `host/test/kc/p3/test_io_heaters.cpp`
- Modify: `host/src/kc/io/factories_io.cpp` (13 rows: `heaters`, the 11 module rows, `thermistor`), `host/include/ph/kc/labels_io.h`

**Interfaces:**
- Consumes: HO-1 (`Printer::load_as`, `load_object`, `register_event_handler`, `registry()`, `GCodeDispatch::register_command`, `Config`, `TestPrinter`), HO-2 (`McuModel` through the early hook `mcu`); I.1 `sorted_points`; I.4 `make_default_sensors`; core labels `lbl::Anon`, `lbl::LoadConfig`, `lbl::LoadConfigPrefix`; abstract `PrinterHeaters` of `units/heaters.h` (§4.17).
- Produces: `sensors.h`: `class TempSensor` (`virtual void setup_minmax(double min_temp, double max_temp) = 0; virtual void setup_callback(std::function<void(double read_time, double temp)>) = 0; virtual double get_report_time_delta() const = 0`), `using SensorFactory = std::function<std::shared_ptr<TempSensor>(Config&)>`, `struct ThermistorParams { std::string name; double t1, r1; std::optional<double> beta; double t2 = 0, r2 = 0, t3 = 0, r3 = 0; }`. `heaters.h`: `class HeatersUnit : public PrinterHeaters` (registry name `heaters`, `PrinterHeaters::kLabel` inherited so `load_as<HeatersUnit>` works; `has_get_status()` true): `void load_config(Config&)` (`heaters.py:253-265` through `make_default_sensors`, a private `Config` over its store and tracker, `load_object(dconfig, <name>, OnMissing::Raise, lbl::PrinterHeatersLoadConfig)` for each `get_prefix_sections("")`), `void add_sensor_factory(const std::string&, SensorFactory)`, `std::shared_ptr<TempSensor> setup_sensor(Config&)` (`:286-293`: `have_load_sensors` set before the loop), `void register_sensor(Config&, const std::optional<std::string>& gcode_id)` (`:294-303`; the ids are kept as a name set until plan 4), `void register_monitor(Config&)`, `void handle_ready()` (sets `has_started`), `bool has_started() const`, `const std::vector<std::string>& available_heaters() const`, `available_sensors() const`, `std::vector<std::string> sensor_factory_names() const` (registration order); `setup_heater` and `lookup_heater` are declared and throw `NotPortedError("PrinterHeaters.setup_heater", 3)` until I.9; shells `[[noreturn]] void cmd_TURN_OFF_HEATERS()`, `cmd_M105()`, `cmd_TEMPERATURE_WAIT()`, `turn_off_all_heaters()` (plan 4). `adc_temperature.h`: `std::shared_ptr<TempSensor> make_thermistor_sensor(Config&, const ThermistorParams&)` (I.5: throws `NotPortedError("PrinterThermistor.create", 3)`; I.6 replaces the body). `test_io_util.h` (header-only, all in an anonymous namespace, and every free function of it is `inline`: a non-inline function of an anonymous namespace that a test file includes and does not use is a `-Wunused-function` error under `-Werror`): `struct IoRig` (`explicit IoRig(const std::string& cfg_text)`: builds `TestPrinter(cfg_text, add_rows)` with `add_rows` calling `register_mcu_factories`, `register_io_factories` and `add_doubles`; `TestPrinter` keeps no `Loaded`, so the rig loads the text again with `load_text(tp.env, cfg_text)`, keeps `loaded`, an `ph::cfg::AccessTracker tracker` and `std::unique_ptr<Config> root` (`Config(*tp.printer, ph::cfg::ConfigWrapper(*loaded->config, tracker, "printer"))`), then runs `tp.table.early_hooks()` in order with `(*tp.printer, *root)`; `Printer& p()`, `Config sec(const std::string& section)`, `size_t mark()`, `std::vector<std::string> since(size_t mark)` = the E rows after `mark` with the leading `{"i":<n>,` removed; `std::optional<std::string> help_of(const std::string& cmd)` = `p().gcode().registry().set_ready(true)`, then `find(cmd)`, `CHECK(found)` and its `help`; a second constructor argument `const std::string& dict_json = ""`: when it is not empty the rig builds the `Printer` itself in the member order of `TestPrinter` (contract §3.1 row `p3_testenv.h`) with `StartArgs::dictionary_json[""] = dict_json` instead of through `TestPrinter`, and offers `identify()` (`send_event("klippy:mcu_identify")`) and `connect()` (`events().run_loop("klippy:connect", always true)`)); the row builders `e_load(name, module, by)`, `e_hit(name, by)`, `e_add(name, by)`, `e_handler(event, owner)`, `e_cmd(cmd, owner)`, `e_timer(op, owner, wake_hex)` returning those row tails of §5.3 (for example `"ev":"gcode_cmd","op":"register","cmd":"M105","owner":"PrinterHeaters.cmd_M105"}`); `settings_of(const ph::cfg::AccessTracker&, const std::string& section_lower)` returning `<option>=<PyVal::repr()>` per tracker item of that section, in order; `inline std::string skr2_without(const std::string& msgformat)` (the header includes `"../golden/skr2_dict.h"`; a plain text edit of `testdata::kSkr2DictJson`, which is compact JSON: it `CHECK`s that `"<msgformat>":<id>` is present and returns the text with that entry and its trailing comma removed; no JSON library, an io file never includes `mcu_testenv.h`, which would redefine `FakeStepper`); test doubles, each answering `class_label()` with the `kLabel` of the class it stands for and each complete here so that no later task edits this header: `FakeErrorMcu`, `FakeMacro : PrinterGCodeMacro` (`load_template` returns ""), `FakeEnable : EnableTracking` (`has_dedicated_enable` returns the public member `bool dedicated = true`; `size_t callbacks() const` counts `register_state_callback` calls), `FakeStepperEnable : PrinterStepperEnable` (`explicit FakeStepperEnable(std::vector<std::string> names = {})`, `get_steppers()` returns them, `lookup_enable(name)` and `FakeEnable& enable(const std::string&)` return the `FakeEnable` of that name, created on first use), `FakeStepper : McuStepper` (`FakeStepper(std::string name, McuModel* mcu)`, `get_pulse_duration()` is `{0.0, true}`, `double default_pulse() const` and `bool default_both_edges() const` return the arguments of the last `setup_default_pulse_duration`), `FakeForceMove : ForceMove` (`void add(std::shared_ptr<FakeStepper>)`; `lookup_stepper` of another name throws `ConfigError("Unknown stepper <n>")`), `FakeToolHead : ToolHead` (every method throws `std::logic_error`), `FakeWebHooks : WebHooks` (records `register_mux_endpoint`; `std::vector<std::string> mux_calls() const` returns `"<path> <key> <value>"` per call); `add_doubles(FactoryTable&)` adds the rows `error_mcu`, `gcode_macro`, `stepper_enable`, `force_move` (status Stub, `load_config` returning the double, unit `"TestDouble"`); a test sets `toolhead` or `webhooks` with `rig.p().registry().set(name, ptr)` (no E row). Handlers are called directly by tests (`handle_ready()`, never `send_event`, which would also run `MCU._connect`).

- [ ] **Step 1: Write `test_io_util.h` and the failing tests** `test_io_heaters.cpp` (`#include "p3_testenv.h"`, `"test_io_util.h"`, `"../../../src/kc/io/heaters.h"`). `test_io_util.h` is written complete here, as the Interfaces block describes it, in the same step (it includes no file of `host/src/kc/io/`, so the only missing file at Step 2 is `heaters.h`). `kMcu` = `"[mcu]\nserial: /dev/example\n"`; `kThermNames` = the 8 names of I.4 without the word `thermistor` and `kMods` = the 11 module names of I.4 in order (both `std::vector<std::string>` in the anonymous namespace).
```cpp
KC_TEST(io_rig_smoke) { IoRig r(kMcu); CHECK(r.p().registry().contains("pins")); CHECK(r.p().registry().contains("mcu")); CHECK(r.p().pins().chip("mcu") != nullptr); }
KC_TEST(io_heaters_ctor_rows) { IoRig r(kMcu); size_t m = r.mark(); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("heaters", "heaters", "<anon>"), e_handler("klippy:ready", "PrinterHeaters._handle_ready"),
    e_handler("gcode:request_restart", "PrinterHeaters.turn_off_all_heaters"), e_cmd("TURN_OFF_HEATERS", "PrinterHeaters.cmd_TURN_OFF_HEATERS"),
    e_cmd("M105", "PrinterHeaters.cmd_M105"), e_cmd("TEMPERATURE_WAIT", "PrinterHeaters.cmd_TEMPERATURE_WAIT")}));
  KC_CHECK_EQ(std::string(r.p().registry().get("heaters")->class_label()), "PrinterHeaters"); CHECK(h->has_get_status());   // heaters.py:306
  CHECK(r.help_of("TURN_OFF_HEATERS") == std::optional<std::string>("Turn off all heaters")); CHECK(!r.help_of("M105")); CHECK(r.help_of("TEMPERATURE_WAIT") == std::optional<std::string>("Wait for a temperature on a sensor")); }
KC_TEST(io_heaters_default_sensor_rows) {   // 19 load_object rows, 16 hits: 8 module hits by load_config, 8 thermistor hits by load_config_prefix; htu21d, sht3x, aht10 only look up (K3)
  IoRig r(kMcu); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark(); h->load_config(*r.root);
  std::vector<std::string> want;
  for (std::string n : kMods) { want.push_back(e_load(n, n, "PrinterHeaters.load_config")); if (n != "htu21d" && n != "sht3x" && n != "aht10") want.push_back(e_hit("heaters", "load_config")); }
  for (std::string n : kThermNames) { want.push_back(e_load("thermistor " + n, "thermistor", "PrinterHeaters.load_config")); want.push_back(e_hit("heaters", "load_config_prefix")); }
  KC_CHECK_EQ(r.since(m), want);
  std::vector<std::string> names; bool seen = false; for (auto& e : r.p().registry().entries()) { if (seen) { names.push_back(e.name); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(e)), "NoneType"); } if (e.name == "heaters") seen = true; }
  std::vector<std::string> wn(kMods.begin(), kMods.end()); for (std::string n : kThermNames) wn.push_back("thermistor " + n); KC_CHECK_EQ(names, wn);
  KC_CHECK_EQ(settings_of(r.tracker, "thermistor epcos 100k b57560g104f").size(), 0u); }   // the private tracker: nothing reaches settings
KC_TEST(io_heaters_factory_names) {   // F2b 3.1: 33 names in registration order
  IoRig r(kMcu); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); h->load_config(*r.root);
  std::vector<std::string> want = {"AD595", "AD597", "AD8494", "AD8495", "AD8496", "AD8497", "PT100 INA826", "PT1000", "BME280", "DS18B20", "SI7013", "SI7020", "SI7021", "SHT21", "HTU21D", "SHT3X", "AHT10",
    "LM75", "MAX6675", "MAX31855", "MAX31856", "MAX31865", "temperature_host", "temperature_mcu", "temperature_combined"};
  for (std::string n : kThermNames) want.push_back(n); KC_CHECK_EQ(h->sensor_factory_names(), want); KC_CHECK_EQ(want.size(), 33u); }
KC_TEST(io_heaters_setup_sensor_errors) {   // the first call loads the defaults BEFORE sensor_type is read; the flag is set before the loop (heaters.py:254, 287)
  IoRig r("[mcu]\nserial: /dev/example\n[probe_s]\nsensor_type: nope\n"); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark();
  for (int i = 0; i < 2; i++) { try { h->setup_sensor(r.sec("probe_s")); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Unknown temperature sensor 'nope'"); } }
  size_t loads = 0; for (auto& t : r.since(m)) if (t.find("\"ev\":\"load_object\"") != std::string::npos) loads++; KC_CHECK_EQ(loads, 19u); }
KC_TEST(io_heaters_register_sensor_errors) { IoRig r("[mcu]\nserial: /dev/example\n[s1]\ngcode_id: T9\n[s2]\nx: 1\n"); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
  h->register_sensor(r.sec("s1"), std::nullopt); h->register_sensor(r.sec("s2"), std::string("B"));   // None reads gcode_id (T9); an explicit id registers B
  KC_CHECK_EQ(h->available_sensors(), (std::vector<std::string>{"s1", "s2"}));
  try { h->register_sensor(r.sec("s2"), std::string("B")); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "G-Code sensor id B already registered"); } }
KC_TEST(io_heaters_ready_and_shells) { IoRig r(kMcu); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
  CHECK(!h->has_started()); h->handle_ready(); CHECK(h->has_started());
  try { h->cmd_M105(); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "PrinterHeaters.cmd_M105: plan 4"); }
  try { h->turn_off_all_heaters(); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "PrinterHeaters.turn_off_all_heaters: plan 4"); } }
KC_TEST(io_ntcsection_reads_and_registers) {   // `thermistor <name>` of the main config: reads first, then the hit, then add_sensor_factory; the object is None (heaters.py via thermistor.py:87-108)
  IoRig r(std::string(kMcu) + "[thermistor bench3]\ntemperature1: 25\nresistance1: 100000\ntemperature2: 150\nresistance2: 1641.9\ntemperature3: 250\nresistance3: 226.15\n"
    "[thermistor benchbeta]\ntemperature1: 25\nresistance1: 100000\nbeta: 3950\n");
  auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark();
  r.p().load_object(*r.root, "thermistor bench3", Printer::OnMissing::Raise, ph::kc::lbl::Anon); r.p().load_object(*r.root, "thermistor benchbeta", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("thermistor bench3", "thermistor", "<anon>"), e_hit("heaters", "load_config_prefix"), e_load("thermistor benchbeta", "thermistor", "<anon>"), e_hit("heaters", "load_config_prefix")}));
  KC_CHECK_EQ(settings_of(r.tracker, "thermistor bench3"), (std::vector<std::string>{"temperature1=25.0", "resistance1=100000.0", "temperature2=150.0", "resistance2=1641.9", "temperature3=250.0", "resistance3=226.15"}));
  KC_CHECK_EQ(settings_of(r.tracker, "thermistor benchbeta"), (std::vector<std::string>{"temperature1=25.0", "resistance1=100000.0", "beta=3950.0"}));
  KC_CHECK_EQ(h->sensor_factory_names(), (std::vector<std::string>{"bench3", "benchbeta"}));
  CHECK(r.p().registry().contains("thermistor bench3")); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(r.p().registry().entries().back())), "NoneType"); }
KC_TEST(io_ntcsection_bounds) {   // thermistor.py:90-93: temperature minval -273.15, resistance minval 0., beta above 0.
  auto text = [](const char* sec, const char* body) { return std::string("[mcu]\nserial: /dev/example\n[thermistor ") + sec + "]\n" + body; };
  struct B { const char* sec; const char* body; const char* msg; };
  for (B b : {B{"badt", "temperature1: -300\nresistance1: 1\nbeta: 1\n", "Option 'temperature1' in section 'thermistor badt' must have minimum of -273.15"},
              B{"badr", "temperature1: 25\nresistance1: -1\nbeta: 1\n", "Option 'resistance1' in section 'thermistor badr' must have minimum of 0.0"},
              B{"badb", "temperature1: 25\nresistance1: 1\nbeta: 0\n", "Option 'beta' in section 'thermistor badb' must be above 0.0"}}) {
    IoRig r(text(b.sec, b.body)); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
    try { r.p().load_object(*r.root, std::string("thermistor ") + b.sec, Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), b.msg); } } }
```
- [ ] **Step 2: See it fail.** `UT heaters io_` Expected: build error `heaters.h: No such file or directory`.
- [ ] **Step 3: Implement** the files of the Interfaces block. `sensor_modules.cpp` holds the 11 module `load_config` functions (each: `printer.load_as<HeatersUnit>(config, "heaters", lbl::LoadConfig)`, or `lookup_as<HeatersUnit>("heaters")` for `htu21d`, `sht3x`, `aht10`; then `add_sensor_factory` of its names in the order of `io_heaters_factory_names`; every factory except the thermistors' throws `NotPortedError("<factory name>", 4)` when called, `temperature_mcu` and `temperature_host` get theirs in I.7; returns `nullptr`) and the `thermistor` prefix function (`CustomThermistor.__init__` reads in the order of F2b 3.5 on the section it is given, sorted with `sorted_points`, then `load_as<HeatersUnit>(config, "heaters", lbl::LoadConfigPrefix)`, then `add_sensor_factory(name, ...)` with a closure that calls `make_thermistor_sensor(config, params)`; name = the section name without its first word). Rows in `factories_io.cpp` (`FactoryEntry{module, status, load_config, load_config_prefix, unit}`): `heaters` Implemented (`PrinterHeaters`); `adc_temperature`, `temperature_mcu` Implemented; `temperature_host`, `bme280`, `ds18b20`, `htu21d`, `sht3x`, `aht10`, `lm75`, `spi_temperature`, `temperature_combined` Stub; `thermistor` Implemented with only `load_config_prefix` (unit `CustomThermistor`); the other `unit` texts are `PrinterADCtoTemperature` for `adc_temperature`, `PrinterTemperatureMCU`, `TemperatureHost`, and `SensorFactoryStub` for the eight other module rows (the contract's unit column does not name them, open issue). Labels to add: `PrinterHeaters._handle_ready`, `PrinterHeaters.turn_off_all_heaters`, `PrinterHeaters.cmd_TURN_OFF_HEATERS`, `PrinterHeaters.cmd_M105`, `PrinterHeaters.cmd_TEMPERATURE_WAIT` (`PrinterHeaters.load_config` is seeded).
- [ ] **Step 4: See it pass.** `UT heaters io_` ends `26 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): PrinterHeaters with the default sensor load and the io test rig`.

### Task I.6: ADC temperature sensors, `HelperTemperatureDiagnostics`, `query_adc`, thermistor creation

**Files:**
- Modify: `host/src/kc/io/adc_temperature.h`, `host/src/kc/io/adc_temperature.cpp`, `host/src/kc/io/factories_io.cpp` (row `query_adc`), `host/include/ph/kc/labels_io.h`
- Test: `host/test/kc/p3/test_io_adc.cpp`

**Interfaces:**
- Consumes: I.5 (`HeatersUnit`, `TempSensor`, `ThermistorParams`, `IoRig`, rows), I.1 `Thermistor`, `adc_minmax(calc_adc, min_temp, max_temp)` (called by `setup_minmax`); HO-2 `McuAdc` (`setup_adc_sample`, `setup_adc_callback`), `ChipRegistry::setup_pin("adc", desc)`; misc's `error_mcu` row (a hit or a real load in the rig through `FakeErrorMcu`).
- Produces: `class PrinterADCtoTemperature : public TempSensor` (`PrinterADCtoTemperature(Config&, std::function<double(double)> calc_adc)` = `adc_temperature.py:20-26`: `sensor_pin` required, `setup_pin("adc", ...)`, `setup_adc_callback(0.300, ...)`, then `HelperTemperatureDiagnostics`; `setup_minmax` = `:34-40`: `adc_minmax(calc_adc, min_temp, max_temp)` of I.1 (the pair arithmetic exists once), then `McuAdc::setup_adc_sample(0.001, 8, lo, hi, 4)`; `std::pair<double, double> adc_range() const` after `setup_minmax`; `get_report_time_delta()` = 0.300); `class HelperTemperatureDiagnostics` (`:44-53`: `printer.load_as<QueryADC>(config, "query_adc", lbl::HelperTemperatureDiagnosticsInit)`, then `register_adc(config.get_name(), adc)`, then `printer.load_object(config, "error_mcu", OnMissing::Raise, lbl::HelperTemperatureDiagnosticsInit)` (`adc_temperature.py:50-52`); `add_clarify` is not called: no recorded effect in the cut and no §4.17 interface, open issue); `class QueryADC : public Module` (registry `query_adc`, `kLabel` `"QueryADC"`; ctor registers `QUERY_ADC`, help `"Report the last value of an analog pin"`, owner `QueryADC.cmd_QUERY_ADC`; `register_adc(const std::string&, std::shared_ptr<McuAdc>)`; `std::vector<std::string> adc_names() const`; shell `cmd_QUERY_ADC` plan 4); `make_thermistor_sensor` real: `PrinterThermistor.create` (`thermistor.py:72-83`: `pullup_resistor` default 4700. above 0., `inline_resistor` default 0. minval 0., `Thermistor`, `setup_coefficients_beta` when `params.beta` else `setup_coefficients`, then `PrinterADCtoTemperature(config, [t](double x) { return t.calc_adc(x); })`).

- [ ] **Step 1: Write the failing tests** (`test_io_adc.cpp`; `kBed` config = `kMcu` + `[probe_s]` with `sensor_type: EPCOS 100K B57560G104F`, `sensor_pin: PA1`):
```cpp
KC_TEST(io_adc_thermistor_sensor_rows_settings) { IoRig r(kBed); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); h->load_config(*r.root); size_t m = r.mark();
  auto s = std::static_pointer_cast<PrinterADCtoTemperature>(h->setup_sensor(r.sec("probe_s")));
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("query_adc", "query_adc", "HelperTemperatureDiagnostics.__init__"), e_cmd("QUERY_ADC", "QueryADC.cmd_QUERY_ADC"), e_hit("error_mcu", "HelperTemperatureDiagnostics.__init__")}));
  KC_CHECK_EQ(settings_of(r.tracker, "probe_s"), (std::vector<std::string>{"sensor_type='EPCOS 100K B57560G104F'", "pullup_resistor=4700.0", "inline_resistor=0.0", "sensor_pin='PA1'"}));
  s->setup_minmax(0.0, 130.0); KC_CHECK_BITS_EQ(s->adc_range().first, 0x1.77435f999a5e2p-2); KC_CHECK_BITS_EQ(s->adc_range().second, 0x1.f8d8034d3f359p-1); KC_CHECK_BITS_EQ(s->get_report_time_delta(), 0.3);
  KC_CHECK_BITS_EQ(s->adc_range().first * (8 * 4095.0), 12005.489936119076); KC_CHECK_BITS_EQ(s->adc_range().second * (8 * 4095.0), 32302.115039980134);   // the floats McuAdc turns into 12005 and 32303 (mcu_adc_thermistor_clamps pins that half)
  auto q = r.p().lookup_as<QueryADC>("query_adc"); KC_CHECK_EQ(q->adc_names(), (std::vector<std::string>{"probe_s"})); }
KC_TEST(io_adc_beta_sensor) { IoRig r(std::string(kMcu) + "[probe_b]\nsensor_type: Honeywell 100K 135-104LAG-J01\nsensor_pin: PA2\n"); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
  auto s = std::static_pointer_cast<PrinterADCtoTemperature>(h->setup_sensor(r.sec("probe_b"))); s->setup_minmax(0.0, 300.0);
  CHECK(s->adc_range().first > 0.0 && s->adc_range().first < s->adc_range().second && s->adc_range().second < 1.0); }
KC_TEST(io_adc_query_command_row) { IoRig r(kMcu); size_t m = r.mark(); r.p().load_as<QueryADC>(*r.root, "query_adc", ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("query_adc", "query_adc", "<anon>"), e_cmd("QUERY_ADC", "QueryADC.cmd_QUERY_ADC")}));
  CHECK(r.help_of("QUERY_ADC") == std::optional<std::string>("Report the last value of an analog pin")); CHECK(!r.p().lookup_as<QueryADC>("query_adc")->has_get_status());   // query_adc.py has no get_status
  try { r.p().lookup_as<QueryADC>("query_adc")->cmd_QUERY_ADC(); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "QueryADC.cmd_QUERY_ADC: plan 4"); } }
KC_TEST(io_adc_error_texts) { IoRig r(std::string(kMcu) + "[probe_z]\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\npullup_resistor: 0\n[probe_i]\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\ninline_resistor: -1\n");
  auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
  try { h->setup_sensor(r.sec("probe_z")); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Option 'pullup_resistor' in section 'probe_z' must be above 0.0"); }
  try { h->setup_sensor(r.sec("probe_i")); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Option 'inline_resistor' in section 'probe_i' must have minimum of 0.0"); } }
```
- [ ] **Step 2: See it fail.** `UT adc io_adc_` Expected: `FAIL io_adc_thermistor_sensor_rows_settings` or a build error on `PrinterADCtoTemperature`.
- [ ] **Step 3: Implement** the classes in `adc_temperature.h/.cpp` and the `query_adc` row (`QueryADC`, Implemented, `load_config`); the `McuAdc` comes from `std::static_pointer_cast<McuAdc>(printer.pins().setup_pin("adc", pin))`. Labels: `HelperTemperatureDiagnostics.__init__`, `QueryADC.cmd_QUERY_ADC`.
- [ ] **Step 4: See it pass.** `UT adc io_` ends `30 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): ADC temperature sensors, thermistor creation and query_adc`.

### Task I.7: `temperature_sensor`, `temperature_mcu` (file mode) and the host-sensor stub

**Files:**
- Create: `host/src/kc/io/temperature_sensors.h`, `host/src/kc/io/temperature_sensors.cpp`
- Modify: `host/src/kc/io/sensor_modules.cpp` (the factories `temperature_mcu`, `temperature_host`), `host/src/kc/io/factories_io.cpp` (row `temperature_sensor`: `load_config_prefix`), `host/include/ph/kc/labels_io.h`
- Test: `host/test/kc/p3/test_io_temperature.cpp`

**Interfaces:**
- Consumes: I.5 `HeatersUnit` (`setup_sensor`, `register_sensor`), I.6 `HelperTemperatureDiagnostics`; HO-2 `McuAdc::setup_adc_sample`.
- Produces: `class PrinterSensorGeneric : public Module` (registry `temperature_sensor <name>`, label `PrinterSensorGeneric`, `has_get_status` true; ctor = `temperature_sensor.py:10-24` in order: `load_as<HeatersUnit>(config, "heaters", lbl::PrinterSensorGenericInit)`, `setup_sensor`, `min_temp` (`getfloat`, default -273.15, minval -273.15), `max_temp` (default 99999999.9, above `min_temp`), `setup_minmax`, `setup_callback`, `register_sensor(config, nullopt)`; shells `temperature_callback`, status values (4)); `class PrinterTemperatureMCU : public TempSensor` (`temperature_mcu.py:16-42` file-mode branch: `sensor_mcu` default `"mcu"` recorded, `sensor_temperature1` default None and, only when present, `sensor_adc1`, `sensor_temperature2`, `sensor_adc2`; `setup_pin("adc", sensor_mcu + ":ADC_TEMPERATURE")`; `setup_adc_callback(0.300, ...)`; `HelperTemperatureDiagnostics`; `setup_adc_sample(0.001, 8)` with the default min 0. and max 1. and no `klippy:mcu_identify` handler); `class TemperatureHost : public Module, public TempSensor` (the C13 stub, label `Temperature_HOST`, `has_get_status` true (`temperature_host.py:71`): reads `sensor_path` default `"/sys/class/thermal/thermal_zone0/temp"`, `printer.add_object("temperature_host " + name, self, lbl::TemperatureHOSTInit)`, returns: no timer, no file, no handler; `get_report_time_delta()` = 1.0).

- [ ] **Step 1: Write the failing tests** (`test_io_temperature.cpp`; the E order is the c00 tape rows 883-1006 of the F2b trace; the object order is F2b 2):
```cpp
KC_TEST(io_sensor_generic_rows_and_settings) { IoRig r(std::string(kMcu) + "[temperature_sensor boardtemp]\nsensor_type: temperature_mcu\n"); size_t m = r.mark();
  r.p().load_object(*r.root, "temperature_sensor boardtemp", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  auto t = r.since(m); std::vector<std::string> want = {e_load("temperature_sensor boardtemp", "temperature_sensor", "<anon>"), e_load("heaters", "heaters", "PrinterSensorGeneric.__init__"),
    e_handler("klippy:ready", "PrinterHeaters._handle_ready"), e_handler("gcode:request_restart", "PrinterHeaters.turn_off_all_heaters"), e_cmd("TURN_OFF_HEATERS", "PrinterHeaters.cmd_TURN_OFF_HEATERS"),
    e_cmd("M105", "PrinterHeaters.cmd_M105"), e_cmd("TEMPERATURE_WAIT", "PrinterHeaters.cmd_TEMPERATURE_WAIT")};   // then the 35 default rows of I.5, then:
  for (size_t i = 0; i < want.size(); i++) KC_CHECK_EQ(t[i], want[i]);
  KC_CHECK_EQ(t.size(), want.size() + 35 + 3); KC_CHECK_EQ(t[t.size() - 3], e_load("query_adc", "query_adc", "HelperTemperatureDiagnostics.__init__"));
  KC_CHECK_EQ(t[t.size() - 2], e_cmd("QUERY_ADC", "QueryADC.cmd_QUERY_ADC")); KC_CHECK_EQ(t[t.size() - 1], e_hit("error_mcu", "HelperTemperatureDiagnostics.__init__"));
  KC_CHECK_EQ(settings_of(r.tracker, "temperature_sensor boardtemp"), (std::vector<std::string>{"sensor_type='temperature_mcu'", "sensor_mcu='mcu'", "min_temp=-273.15", "max_temp=99999999.9"}));
  std::vector<std::string> names; for (auto& e : r.p().registry().entries()) names.push_back(e.name);
  KC_CHECK_EQ(names.back(), "temperature_sensor boardtemp"); KC_CHECK_EQ(names[names.size() - 2], "query_adc");
  KC_CHECK_EQ(std::string(r.p().registry().get("temperature_sensor boardtemp")->class_label()), "PrinterSensorGeneric"); CHECK(r.p().registry().get("temperature_sensor boardtemp")->has_get_status());
  KC_CHECK_EQ(r.p().lookup_as<HeatersUnit>("heaters")->available_sensors(), (std::vector<std::string>{"temperature_sensor boardtemp"})); }
KC_TEST(io_sensor_mcutemp_file_mode) {   // no mcu_identify handler is registered in file mode (F2b 3.7); sensor_mcu is the only read besides the two optional temperatures
  IoRig r(std::string(kMcu) + "[temperature_sensor b2]\nsensor_type: temperature_mcu\nsensor_mcu: mcu\n"); size_t m = r.mark();
  r.p().load_object(*r.root, "temperature_sensor b2", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  for (auto& t : r.since(m)) CHECK(t.find("klippy:mcu_identify") == std::string::npos);
  auto sb = settings_of(r.tracker, "temperature_sensor b2"); KC_CHECK_EQ(sb[1], "sensor_mcu='mcu'"); }
KC_TEST(io_sensor_hostpi_stub) {   // contract C13: 4 settings entries, two registry objects, no sensor value
  IoRig r(std::string(kMcu) + "[temperature_sensor raspberry_pi]\nsensor_type: temperature_host\n"); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark();
  r.p().load_object(*r.root, "temperature_sensor raspberry_pi", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  auto rows = r.since(m);   // one named vector: begin() and end() below must belong to the same container
  KC_CHECK_EQ(rows.front(), e_load("temperature_sensor raspberry_pi", "temperature_sensor", "<anon>")); KC_CHECK_EQ(rows[1], e_hit("heaters", "PrinterSensorGeneric.__init__"));
  CHECK(std::find(rows.begin(), rows.end(), e_add("temperature_host raspberry_pi", "Temperature_HOST.__init__")) != rows.end());
  KC_CHECK_EQ(settings_of(r.tracker, "temperature_sensor raspberry_pi"), (std::vector<std::string>{"sensor_type='temperature_host'", "sensor_path='/sys/class/thermal/thermal_zone0/temp'", "min_temp=-273.15", "max_temp=99999999.9"}));
  auto& es = r.p().registry().entries(); KC_CHECK_EQ(es[es.size() - 2].name, "temperature_host raspberry_pi"); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(es[es.size() - 2])), "Temperature_HOST"); KC_CHECK_EQ(es.back().name, "temperature_sensor raspberry_pi");
  CHECK(r.p().registry().get("temperature_host raspberry_pi")->has_get_status()); CHECK(r.p().registry().get("temperature_sensor raspberry_pi")->has_get_status()); }
KC_TEST(io_sensor_generic_bounds) {
  struct B { const char* body; const char* msg; };
  for (B b : {B{"min_temp: -300\n", "Option 'min_temp' in section 'temperature_sensor x' must have minimum of -273.15"}, B{"max_temp: -300\n", "Option 'max_temp' in section 'temperature_sensor x' must be above -273.15"}}) {
    IoRig r(std::string(kMcu) + "[temperature_sensor x]\nsensor_type: temperature_host\n" + b.body); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
    try { r.p().load_object(*r.root, "temperature_sensor x", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), b.msg); } } }
```
- [ ] **Step 2: See it fail.** `UT temperature io_sensor_` Expected: `FAIL io_sensor_generic_rows_and_settings` (`temperature_sensor` has no factory: `Unable to load module 'temperature_sensor boardtemp'`).
- [ ] **Step 3: Implement** the three classes and wire `temperature_mcu` and `temperature_host` into `sensor_modules.cpp` (their factories construct `PrinterTemperatureMCU` and `TemperatureHost`; `TemperatureHost` is both a `Module` and the sensor, one object). Labels: `PrinterSensorGeneric.__init__`, `Temperature_HOST.__init__`.
- [ ] **Step 4: See it pass.** `UT temperature io_` ends `34 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): temperature_sensor, temperature_mcu file mode and the host sensor stub`.

### Task I.8: `verify_heater` and `pid_calibrate`

**Files:**
- Create: `host/src/kc/io/heater_checks.h`, `host/src/kc/io/heater_checks.cpp`
- Modify: `host/src/kc/io/factories_io.cpp` (rows `verify_heater`: `load_config_prefix`, Implemented, unit `HeaterCheck`; `pid_calibrate`: `load_config`, Stub, unit `PIDCalibrate`), `host/include/ph/kc/labels_io.h`
- Test: `host/test/kc/p3/test_io_verify.cpp`

**Interfaces:**
- Consumes: HO-1 (`Printer`, `Config`, `register_event_handler`, `GCodeDispatch::register_command`) and HO-2 (the rig builds the `mcu` early hook); no other unit.
- Produces: `class HeaterCheck : public Module` (registry `verify_heater <name>`, label `HeaterCheck`; ctor = `verify_heater.py:14-33`: handlers `klippy:connect` (`HeaterCheck.handle_connect`) then `klippy:shutdown` (`HeaterCheck.handle_shutdown`), then `hysteresis` (default 5., minval 0.), `max_error` (120., minval 0.), `heating_gain` (2., above 0.), `check_gain_time` (default 60. when the second word of the section name is `heater_bed`, else 20.; minval 1.); `void handle_connect()` returns at once (file mode, `:35-37`); `void handle_shutdown()` does nothing while no timer exists; shells `check_event`, `heater_fault` (plan 4)); `class PIDCalibrate : public Module` (registry `pid_calibrate`, label `PIDCalibrate`; ctor registers `PID_CALIBRATE`, help `"Run PID calibration test"`, owner `PIDCalibrate.cmd_PID_CALIBRATE`; shell body plan 4).

- [ ] **Step 1: Write the failing tests** (`test_io_verify.cpp`):
```cpp
KC_TEST(io_verify_rows_and_settings) { IoRig r(std::string(kMcu) + "[verify_heater heater_bed]\n[verify_heater extruder]\n"); size_t m = r.mark();
  r.p().load_object(*r.root, "verify_heater heater_bed", Printer::OnMissing::Raise, ph::kc::lbl::Anon); r.p().load_object(*r.root, "verify_heater extruder", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("verify_heater heater_bed", "verify_heater", "<anon>"), e_handler("klippy:connect", "HeaterCheck.handle_connect"), e_handler("klippy:shutdown", "HeaterCheck.handle_shutdown"),
    e_load("verify_heater extruder", "verify_heater", "<anon>"), e_handler("klippy:connect", "HeaterCheck.handle_connect"), e_handler("klippy:shutdown", "HeaterCheck.handle_shutdown")}));
  KC_CHECK_EQ(settings_of(r.tracker, "verify_heater heater_bed"), (std::vector<std::string>{"hysteresis=5.0", "max_error=120.0", "heating_gain=2.0", "check_gain_time=60.0"}));
  auto sx = settings_of(r.tracker, "verify_heater extruder"); KC_CHECK_EQ(sx[3], "check_gain_time=20.0"); KC_CHECK_EQ(std::string(r.p().registry().get("verify_heater extruder")->class_label()), "HeaterCheck"); CHECK(!r.p().registry().get("verify_heater extruder")->has_get_status()); }
KC_TEST(io_verify_connect_file_mode) { IoRig r(std::string(kMcu) + "[verify_heater heater_bed]\nhysteresis: -1\n");   // a present value is bound-checked: minval 0.
  try { r.p().load_object(*r.root, "verify_heater heater_bed", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Option 'hysteresis' in section 'verify_heater heater_bed' must have minimum of 0.0"); }
  CHECK(!r.p().registry().contains("verify_heater heater_bed"));   // the failed load leaves no object
  IoRig q(std::string(kMcu) + "[verify_heater extruder]\n"); auto v = std::static_pointer_cast<HeaterCheck>(q.p().load_object(*q.root, "verify_heater extruder", Printer::OnMissing::Raise, ph::kc::lbl::Anon));
  size_t m = q.mark(); v->handle_connect(); v->handle_shutdown(); KC_CHECK_EQ(q.since(m).size(), 0u); }   // no heaters lookup, no timer row
KC_TEST(io_pidcal_command_row) { IoRig r(kMcu); size_t m = r.mark(); r.p().load_object(*r.root, "pid_calibrate", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("pid_calibrate", "pid_calibrate", "<anon>"), e_cmd("PID_CALIBRATE", "PIDCalibrate.cmd_PID_CALIBRATE")}));
  CHECK(r.help_of("PID_CALIBRATE") == std::optional<std::string>("Run PID calibration test")); CHECK(!r.p().registry().get("pid_calibrate")->has_get_status()); }
```
- [ ] **Step 2: See it fail.** `UT verify io_verify_` Expected: `FAIL io_verify_rows_and_settings` (`Unable to load module 'verify_heater heater_bed'`).
- [ ] **Step 3: Implement** both classes and the two rows. Labels: `HeaterCheck.handle_connect`, `HeaterCheck.handle_shutdown`, `PIDCalibrate.cmd_PID_CALIBRATE`.
- [ ] **Step 4: See it pass.** `UT verify io_` ends `37 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): verify_heater and pid_calibrate constructors`.

### Task I.9: `Heater`, the two controls, `setup_heater`, `lookup_heater`, `heater_bed`

**Files:**
- Create: `host/src/kc/io/heater.h`, `host/src/kc/io/heater.cpp`, `host/src/kc/io/heater_bed.cpp`
- Modify: `host/src/kc/io/heaters.h`, `host/src/kc/io/heaters.cpp` (`setup_heater`, `lookup_heater` real), `host/src/kc/io/factories_io.cpp` (row `heater_bed`: `load_config`, Implemented, unit `PrinterHeaterBed`), `host/include/ph/kc/labels_io.h`
- Test: `host/test/kc/p3/test_io_heater.cpp`

**Interfaces:**
- Consumes: I.5 (`HeatersUnit`, `TempSensor`), I.6 (the thermistor sensor), I.8 (`verify_heater`, `pid_calibrate` rows); HO-2 `McuPwm` (`setup_cycle_time`, `setup_max_duration(5.0)`; `Heater.__init__` makes no `setup_start_value` call, `heaters.py:52-58`; their effects are the mcu track's).
- Produces: `class HeaterUnit : public Heater` (`HeaterUnit(Config&, std::shared_ptr<TempSensor>)` = `heaters.py:19-66` in the order of F2b 3.1 table rows 1-21: `min_temp` (minval -273.15), `max_temp` (above `min_temp`), `sensor->setup_minmax`, `setup_callback`, `pwm_delay = get_report_time_delta()`, `min_extrude_temp` (170., minval `min_temp`, maxval `max_temp`; a default is never bound-checked), `can_extrude` (true in file mode, no read), `max_power` (1., above 0., maxval 1.), `smooth_time` (1., above 0.), `getchoice("control", {"watermark", "pid"})` (records the key), `ControlPID` (`pid_Kp`, `pid_Ki`, `pid_Kd` required, each divided by 255.; `temp_integ_max = max_power / Ki` when Ki is non-zero) or `ControlBangBang` (`max_delta` default 2.0, above 0.), `heater_pin` (required), `setup_pin("pwm", ...)`, `pwm_cycle_time` (default 0.100, above 0., maxval `pwm_delay`) then `setup_cycle_time`, `setup_max_duration(5.0)`, `printer.load_object(config, "verify_heater " + short_name)`, `load_object(config, "pid_calibrate")` (both by `lbl::HeaterInit`), `register_mux_command("SET_HEATER_TEMPERATURE", "HEATER", short_name, ...)`, handler `klippy:shutdown` (`Heater._handle_shutdown`); `get_name()`; shells `set_pwm`, `temperature_callback`, `check_busy`, `_handle_shutdown`, the control updates (plan 4)); `HeatersUnit::setup_heater(Config&, const std::string& gcode_id)` (`:268-278`; `Heater <name> already registered` ConfigError; `available_heaters` gets `config.get_name()`) and `lookup_heater(name)` (`Unknown heater '<name>'`); `class PrinterHeaterBed : public Module` (registry `heater_bed`, label `PrinterHeaterBed`, `has_get_status` true; `heater_bed.py:8-17`: `load_as<HeatersUnit>(config, "heaters", lbl::PrinterHeaterBedInit)`, `setup_heater(config, "B")`, commands `M140`, `M190` with owners `PrinterHeaterBed.cmd_M140`, `PrinterHeaterBed.cmd_M190`, no help, bodies shells plan 4).

- [ ] **Step 1: Write the failing tests** (`test_io_heater.cpp`; `kBedCfg` = `kMcu` + `[heater_bed]` with `heater_pin: PD7`, `sensor_type: EPCOS 100K B57560G104F`, `sensor_pin: PA1`, `control: pid`, `pid_Kp: 54.0`, `pid_Ki: 0.8`, `pid_Kd: 105.0`, `min_temp: 0`, `max_temp: 130`):
```cpp
KC_TEST(io_heater_ctor_reads_and_rows) { IoRig r(kBedCfg); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); h->load_config(*r.root); size_t m = r.mark();
  auto hb = h->setup_heater(r.sec("heater_bed"), "B"); auto t = r.since(m);
  KC_CHECK_EQ(settings_of(r.tracker, "heater_bed"), (std::vector<std::string>{"sensor_type='EPCOS 100K B57560G104F'", "pullup_resistor=4700.0", "inline_resistor=0.0", "sensor_pin='PA1'", "min_temp=0.0", "max_temp=130.0",
    "min_extrude_temp=170.0", "max_power=1.0", "smooth_time=1.0", "control='pid'", "pid_kp=54.0", "pid_ki=0.8", "pid_kd=105.0", "heater_pin='PD7'", "pwm_cycle_time=0.1"}));   // F2b 3.1: 15 options
  std::vector<std::string> tail = {e_load("verify_heater heater_bed", "verify_heater", "Heater.__init__"), e_handler("klippy:connect", "HeaterCheck.handle_connect"), e_handler("klippy:shutdown", "HeaterCheck.handle_shutdown"),
    e_load("pid_calibrate", "pid_calibrate", "Heater.__init__"), e_cmd("PID_CALIBRATE", "PIDCalibrate.cmd_PID_CALIBRATE"), e_cmd("SET_HEATER_TEMPERATURE", "<anon>"), e_handler("klippy:shutdown", "Heater._handle_shutdown")};
  KC_CHECK_EQ(std::vector<std::string>(t.end() - 7, t.end()), tail); KC_CHECK_EQ(hb->get_name(), "heater_bed");
  KC_CHECK_EQ(h->available_heaters(), (std::vector<std::string>{"heater_bed"})); KC_CHECK_EQ(h->lookup_heater("heater_bed").get(), hb.get());
  CHECK(r.help_of("SET_HEATER_TEMPERATURE") == std::optional<std::string>("Sets a heater temperature")); }
KC_TEST(io_heater_control_choices) {   // watermark reads max_delta between control and heater_pin; an invalid key is the choice error
  IoRig w(std::string(kMcu) + "[heater_bed]\nheater_pin: PD7\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\ncontrol: watermark\nmin_temp: 0\nmax_temp: 130\n");
  auto h = w.p().load_as<HeatersUnit>(*w.root, "heaters", ph::kc::lbl::Anon); h->setup_heater(w.sec("heater_bed"), "B");
  auto s = settings_of(w.tracker, "heater_bed"); KC_CHECK_EQ(s[9], "control='watermark'"); KC_CHECK_EQ(s[10], "max_delta=2.0"); KC_CHECK_EQ(s[11], "heater_pin='PD7'");
  IoRig b(std::string(kMcu) + "[heater_bed]\nheater_pin: PD7\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\ncontrol: foo\nmin_temp: 0\nmax_temp: 130\n");
  try { b.p().load_as<HeatersUnit>(*b.root, "heaters", ph::kc::lbl::Anon)->setup_heater(b.sec("heater_bed"), "B"); CHECK(false); }
  catch (const ph::kc::ConfigError& x) { KC_CHECK_EQ(std::string(x.what()), "Choice 'foo' for option 'control' in section 'heater_bed' is not a valid choice"); } }
KC_TEST(io_heater_error_texts) {
  struct B { const char* extra; const char* msg; };   // each extra line replaces nothing: appended to a valid section (a later line of the same key wins)
  for (B b : {B{"max_power: 2\n", "Option 'max_power' in section 'heater_bed' must have maximum of 1.0"}, B{"pwm_cycle_time: 0.5\n", "Option 'pwm_cycle_time' in section 'heater_bed' must have maximum of 0.3"},
              B{"smooth_time: 0\n", "Option 'smooth_time' in section 'heater_bed' must be above 0.0"}, B{"min_extrude_temp: 200\n", "Option 'min_extrude_temp' in section 'heater_bed' must have maximum of 130.0"}}) {
    IoRig r(std::string(kBedCfg) + b.extra); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
    try { h->setup_heater(r.sec("heater_bed"), "B"); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), b.msg); } } }
KC_TEST(io_heater_lookup_and_duplicate) { IoRig r(kBedCfg); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); h->setup_heater(r.sec("heater_bed"), "B");
  try { h->setup_heater(r.sec("heater_bed"), "B2"); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Heater heater_bed already registered"); }
  try { h->lookup_heater("zz"); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Unknown heater 'zz'"); } }
KC_TEST(io_heater_bed_rows_objects) { IoRig r(kBedCfg); size_t m = r.mark(); r.p().load_object(*r.root, "heater_bed", Printer::OnMissing::Raise, ph::kc::lbl::Anon); auto t = r.since(m);
  KC_CHECK_EQ(t[0], e_load("heater_bed", "heater_bed", "<anon>")); KC_CHECK_EQ(t[1], e_load("heaters", "heaters", "PrinterHeaterBed.__init__"));
  KC_CHECK_EQ(t[t.size() - 2], e_cmd("M140", "PrinterHeaterBed.cmd_M140")); KC_CHECK_EQ(t[t.size() - 1], e_cmd("M190", "PrinterHeaterBed.cmd_M190"));
  auto& es = r.p().registry().entries(); KC_CHECK_EQ(es[es.size() - 3].name, "verify_heater heater_bed"); KC_CHECK_EQ(es[es.size() - 2].name, "pid_calibrate"); KC_CHECK_EQ(es.back().name, "heater_bed");
  KC_CHECK_EQ(std::string(ModuleRegistry::class_of(es.back())), "PrinterHeaterBed");
  CHECK(!r.help_of("M140")); CHECK(!r.help_of("M190")); CHECK(r.p().registry().get("heater_bed")->has_get_status()); }   // heater_bed.py:12 aliases get_status
KC_TEST(io_heater_shells_not_ported) { IoRig r(kBedCfg); auto hb = std::static_pointer_cast<HeaterUnit>(r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon)->setup_heater(r.sec("heater_bed"), "B"));
  try { hb->check_busy(); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "Heater.check_busy: plan 4"); } }
```
- [ ] **Step 2: See it fail.** `UT heater io_heater_` Expected: `FAIL io_heater_ctor_reads_and_rows` (`setup_heater` throws `NotPortedError`).
- [ ] **Step 3: Implement** `HeaterUnit`, the controls, `setup_heater`, `lookup_heater` and `PrinterHeaterBed`; the `McuPwm` is `std::static_pointer_cast<McuPwm>(printer.pins().setup_pin("pwm", heater_pin))`. Labels: `Heater.__init__`, `Heater._handle_shutdown`, `PrinterHeaterBed.__init__`, `PrinterHeaterBed.cmd_M140`, `PrinterHeaterBed.cmd_M190`.
- [ ] **Step 4: See it pass.** `UT heater io_` ends `43 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): Heater with PID and watermark control, heater_bed and setup_heater`.

### Task I.10: `output_pin`, `GCodeRequestQueue` and the display machinery rows

**Files:**
- Create: `host/src/kc/io/output_pin.h`, `host/src/kc/io/output_pin.cpp`
- Modify: `host/src/kc/io/factories_io.cpp` (row `output_pin`: `load_config_prefix`, Implemented, unit `PrinterOutputPin`), `host/include/ph/kc/labels_io.h`
- Test: `host/test/kc/p3/test_io_output_pin.cpp`

**Interfaces:**
- Consumes: HO-2 `McuModel::register_flush_callback`, `McuDigitalOut`, `McuPwm`; `lookup_as<ToolHead>` (§4.17); misc's `gcode_macro` row through `load_as<PrinterGCodeMacro>` (D31: nothing else of it is called; the rig's `FakeMacro` stands in).
- Produces: `class GCodeRequestQueue` (`GCodeRequestQueue(Config& config, McuModel& mcu)` = `output_pin.py:18-26`: `mcu.register_flush_callback(...)` (no row) THEN handler `klippy:connect` with owner `GCodeRequestQueue._handle_connect`; the Python `callback` argument is dropped because only the plan 4 shells use it; `void handle_connect()` = `lookup_as<ToolHead>("toolhead")` stored; shells `flush_notification`, `send_async_request`, `queue_gcode_request` (plan 4); public so that `Fan` (I.11) builds one with the same signature); `class PrinterOutputPin : public Module` (registry `output_pin <name>`, label `PrinterOutputPin`, `has_get_status` true (`output_pin.py:216`; the two display objects false); `GCodeRequestQueue& queue()` returns the queue its ctor built; ctor = `:183-215`: `pwm` (False), then for pwm: `pin`, `cycle_time` (0.100, above 0., maxval 5.0), `hardware_pwm` (False), `setup_cycle_time`, `scale` (1., above 0.), else `pin` with `setup_pin("digital_out", ...)`; `setup_max_duration(0.)`; `value` and `shutdown_value` (0., minval 0., maxval `scale`, each divided by `scale`); `setup_start_value`; `GCodeRequestQueue`; the template evaluator rows of D31 through `lookup_template_eval`; `register_mux_command("SET_PIN", "PIN", <name>, ...)` with help `"Set the value of an output pin"`); the display machinery inside the unit (D31: `lookup_display_templates` = `display.py:168-174`, `PrinterDisplayTemplate` label with `kLabel` `"PrinterDisplayTemplate"` holding the 4 default template names `_heater_temperature _fan_speed _printing_time _print_status` and the 3 default groups `_default_16x4 _multiextruder_16x4 _default_20x4`, `PrinterTemplateEvaluator` label `"PrinterTemplateEvaluator"`; user sections of the three display kinds are not startable, D33, and are not read).

- [ ] **Step 1: Write the failing tests** (`test_io_output_pin.cpp`; `kPin` = `kMcu` + `[output_pin Motor_Power]` with `pin: PC13`, `value: 1`, and a second section `[output_pin Second]` with `pin: PC14`):
```cpp
KC_TEST(io_output_pin_display_rows) {   // D31: ten rows, in Klipper's order; the tape rows 1036-1170 of the F2b trace
  IoRig r(kPin); size_t m = r.mark(); r.p().load_object(*r.root, "output_pin Motor_Power", Printer::OnMissing::Raise, ph::kc::lbl::Anon); auto t = r.since(m);
  std::vector<std::string> want = {e_load("output_pin Motor_Power", "output_pin", "<anon>"), e_handler("klippy:connect", "GCodeRequestQueue._handle_connect"), e_load("gcode_macro", "gcode_macro", "DisplayTemplate.__init__"),
    e_hit("gcode_macro", "DisplayTemplate.__init__"), e_hit("gcode_macro", "DisplayTemplate.__init__"), e_hit("gcode_macro", "DisplayTemplate.__init__"),
    e_hit("gcode_macro", "DisplayGroup.__init__"), e_hit("gcode_macro", "DisplayGroup.__init__"), e_hit("gcode_macro", "DisplayGroup.__init__"),
    e_add("display_template", "lookup_display_templates"), e_hit("gcode_macro", "PrinterTemplateEvaluator.__init__"), e_add("template_evaluator", "lookup_template_eval"), e_cmd("SET_PIN", "<anon>")};
  KC_CHECK_EQ(t, want);   // one real load, seven hits, two add_object rows between the pin's handler and SET_PIN
  auto& es = r.p().registry().entries(); KC_CHECK_EQ(es[es.size() - 3].name, "display_template"); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(es[es.size() - 3])), "PrinterDisplayTemplate");
  KC_CHECK_EQ(es[es.size() - 2].name, "template_evaluator"); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(es[es.size() - 2])), "PrinterTemplateEvaluator"); KC_CHECK_EQ(es.back().name, "output_pin Motor_Power");
  size_t m2 = r.mark(); r.p().load_object(*r.root, "output_pin Second", Printer::OnMissing::Raise, ph::kc::lbl::Anon);   // the evaluator exists: only the pin's own rows; SET_PIN is the second value of PIN, no row
  KC_CHECK_EQ(r.since(m2), (std::vector<std::string>{e_load("output_pin Second", "output_pin", "<anon>"), e_handler("klippy:connect", "GCodeRequestQueue._handle_connect")}));
  CHECK(r.help_of("SET_PIN") == std::optional<std::string>("Set the value of an output pin"));
  CHECK(r.p().registry().get("output_pin Motor_Power")->has_get_status()); CHECK(!r.p().registry().get("display_template")->has_get_status()); CHECK(!r.p().registry().get("template_evaluator")->has_get_status()); }
KC_TEST(io_output_pin_reads_pwm_and_digital) {
  IoRig r(std::string(kMcu) + "[output_pin d]\npin: PC13\nvalue: 1\n[output_pin p]\npwm: True\npin: PC14\nscale: 2\nvalue: 1\n");
  r.p().load_object(*r.root, "output_pin d", Printer::OnMissing::Raise, ph::kc::lbl::Anon); r.p().load_object(*r.root, "output_pin p", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(settings_of(r.tracker, "output_pin d"), (std::vector<std::string>{"pwm=False", "pin='PC13'", "value=1.0", "shutdown_value=0.0"}));
  KC_CHECK_EQ(settings_of(r.tracker, "output_pin p"), (std::vector<std::string>{"pwm=True", "pin='PC14'", "cycle_time=0.1", "hardware_pwm=False", "scale=2.0", "value=1.0", "shutdown_value=0.0"})); }
KC_TEST(io_output_pin_queue_connect) { IoRig r(kPin); r.p().load_object(*r.root, "output_pin Motor_Power", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  auto q = std::static_pointer_cast<PrinterOutputPin>(r.p().registry().get("output_pin Motor_Power"));
  try { q->queue().handle_connect(); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Unknown config object 'toolhead'"); }
  r.p().registry().set("toolhead", std::make_shared<FakeToolHead>()); q->queue().handle_connect();
  try { q->queue().send_async_request(); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "GCodeRequestQueue.send_async_request: plan 4"); } }
KC_TEST(io_output_pin_error_texts) {
  struct B { const char* body; const char* msg; };
  for (B b : {B{"pin: PC13\nvalue: 2\n", "Option 'value' in section 'output_pin e' must have maximum of 1.0"}, B{"pin: PC13\nshutdown_value: -1\n", "Option 'shutdown_value' in section 'output_pin e' must have minimum of 0.0"},
              B{"pwm: True\npin: PC13\ncycle_time: 9\n", "Option 'cycle_time' in section 'output_pin e' must have maximum of 5.0"}}) {
    IoRig r(std::string(kMcu) + "[output_pin e]\n" + b.body);
    try { r.p().load_object(*r.root, "output_pin e", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), b.msg); } } }
```
- [ ] **Step 2: See it fail.** `UT outpin io_output_pin_` Expected: `FAIL io_output_pin_display_rows` (`Unable to load module 'output_pin Motor_Power'`).
- [ ] **Step 3: Implement** the two classes and the display objects (`PrinterOutputPin::queue()` returns the `GCodeRequestQueue`); every `load_object` of `gcode_macro` is `printer.load_as<PrinterGCodeMacro>(config, "gcode_macro", <label>)` with `config` the pin's own section (the module's `load_config` reads nothing). Labels: `GCodeRequestQueue._handle_connect`, `DisplayTemplate.__init__`, `DisplayGroup.__init__`, `PrinterTemplateEvaluator.__init__`, `lookup_display_templates`, `lookup_template_eval`.
- [ ] **Step 4: See it pass.** `UT outpin io_` ends `47 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): output_pin, GCodeRequestQueue and the display template rows`.

### Task I.11: `fan`, `heater_fan`, `controller_fan`

**Files:**
- Create: `host/src/kc/io/fan.h`, `host/src/kc/io/fan.cpp`
- Modify: `host/src/kc/io/factories_io.cpp` (rows `fan` (`load_config`), `heater_fan`, `controller_fan` (both `load_config_prefix`), all Implemented, units `PrinterFan`, `PrinterHeaterFan`, `ControllerFan`), `host/include/ph/kc/labels_io.h`
- Test: `host/test/kc/p3/test_io_fan.cpp`

**Interfaces:**
- Consumes: I.10 `GCodeRequestQueue`; I.9 `HeatersUnit::lookup_heater`; HO-2 `McuPwm`, `McuDigitalOut`; `PrinterStepperEnable` (§4.17: `get_steppers`, `lookup_enable(...).is_motor_enabled`, loaded with `load_as`); `Printer::register_timer`, `reactor().monotonic()`.
- Produces: `class Fan` (`Fan(Config&, double default_shutdown_speed)` = `fan.py:9-45`: `max_power` (1., above 0., maxval 1.), `kick_start_time` (0.1, minval 0.), `off_below` (0., minval 0., maxval 1.), `cycle_time` (0.010, above 0.), `hardware_pwm` (False), `shutdown_speed` (the default argument, minval 0., maxval 1.), `setup_pin("pwm", pin)`, `setup_max_duration(0.)`, `setup_cycle_time`, `shutdown_power = max(0., min(max_power, shutdown_speed))`, `setup_start_value(0., shutdown_power)`, `enable_pin` (default None; when set a `digital_out` with `setup_max_duration(0.)`), `GCodeRequestQueue(config, mcu_fan->get_mcu())` (the signature of I.10), `tachometer_pin` (default None; when set `NotPortedError("FanTachometer.__init__", 4)`), handler `gcode:request_restart` (`Fan._handle_request_restart`, body shell plan 4); shell `apply_speed`); `class PrinterFan : public Module` (registry `fan`, `has_get_status` true like `PrinterHeaterFan` and `ControllerFan`, `fan.py:111`, `heater_fan.py:26`, `controller_fan.py:46`; `fan.py:104-121`: `Fan(config, 0.)`, `M106` and `M107`, owners `PrinterFan.cmd_M106`/`PrinterFan.cmd_M107`, no help); `class PrinterHeaterFan : public Module` (`heater_fan.py:11-20`: `load_as<HeatersUnit>(config, "heaters", lbl::PrinterHeaterFanInit)`, handler `klippy:ready` (`PrinterHeaterFan.handle_ready`), `getlist("heater", ("extruder",))`, `heater_temp` (50.0), `Fan(config, 1.)`, `fan_speed` (1., minval 0., maxval 1.); `void handle_ready()` looks every heater up with `lookup_heater` and registers the timer owner `PrinterHeaterFan.callback` at `reactor().monotonic() + 0.100`; callback shell plan 4); `class ControllerFan : public Module` (`controller_fan.py:11-27`: handlers `klippy:ready` (`ControllerFan.handle_ready`) then `klippy:connect` (`ControllerFan.handle_connect`) FIRST, `getlist("stepper", None)`, `load_as<PrinterStepperEnable>(config, "stepper_enable", lbl::ControllerFanInit)`, `load_as<HeatersUnit>(config, "heaters", lbl::ControllerFanInit)`, `Fan(config, 0.)`, `fan_speed` (1.), `idle_speed` (default = `fan_speed`, a real), `idle_timeout` (int 30, minval 0), `heater` (`("extruder",)`); `void handle_connect()` = `:29-42`; `void handle_ready()` registers the timer `ControllerFan.callback` at `monotonic() + 0.100`).

- [ ] **Step 1: Write the failing tests** (`test_io_fan.cpp`; `kBedCfg` is restated here: `kMcu` + `[heater_bed]` with `heater_pin: PD7`, `sensor_type: EPCOS 100K B57560G104F`, `sensor_pin: PA1`, `control: pid`, `pid_Kp: 54.0`, `pid_Ki: 0.8`, `pid_Kd: 105.0`, `min_temp: 0`, `max_temp: 130`, followed by the fan sections of each test; only the last two tests, `io_fan_ready_timers` and `io_fan_controller_connect_errors`, build the heater with `h->setup_heater(r.sec("heater_bed"), "B")`, because only they look `heater: heater_bed` up; `FakeStepperEnable` is added to the registry with `registry().set("stepper_enable", ...)` only in the last test, the others use the `stepper_enable` double row):
```cpp
KC_TEST(io_fan_rows_and_settings) { IoRig r(kBedCfg + std::string("[fan]\npin: PB7\n")); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark();
  r.p().load_object(*r.root, "fan", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("fan", "fan", "<anon>"), e_handler("klippy:connect", "GCodeRequestQueue._handle_connect"), e_handler("gcode:request_restart", "Fan._handle_request_restart"),
    e_cmd("M106", "PrinterFan.cmd_M106"), e_cmd("M107", "PrinterFan.cmd_M107")}));
  KC_CHECK_EQ(settings_of(r.tracker, "fan"), (std::vector<std::string>{"max_power=1.0", "kick_start_time=0.1", "off_below=0.0", "cycle_time=0.01", "hardware_pwm=False", "shutdown_speed=0.0", "pin='PB7'"}));
  CHECK(!r.help_of("M106")); CHECK(!r.help_of("M107")); CHECK(r.p().registry().get("fan")->has_get_status());
  IoRig u(kBedCfg + std::string("[fan]\npin: PB7\nenable_pin: PB9\n")); u.p().load_object(*u.root, "fan", Printer::OnMissing::Raise, ph::kc::lbl::Anon);   // the enable_pin branch (fan.py:31-34): read after pin
  auto su = settings_of(u.tracker, "fan"); KC_CHECK_EQ(su.size(), 8u); KC_CHECK_EQ(su[6], "pin='PB7'"); KC_CHECK_EQ(su[7], "enable_pin='PB9'");
  IoRig t(kBedCfg + std::string("[fan]\npin: PB7\ntachometer_pin: PB8\n"));   // fan.py:88-94: the tachometer needs a FrequencyCounter, plan 4
  try { t.p().load_object(*t.root, "fan", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "FanTachometer.__init__: plan 4"); } }
KC_TEST(io_fan_heater_fan_rows) { IoRig r(kBedCfg + std::string("[heater_fan hf]\npin: PB6\nheater: heater_bed\n")); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark();
  r.p().load_object(*r.root, "heater_fan hf", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("heater_fan hf", "heater_fan", "<anon>"), e_hit("heaters", "PrinterHeaterFan.__init__"), e_handler("klippy:ready", "PrinterHeaterFan.handle_ready"),
    e_handler("klippy:connect", "GCodeRequestQueue._handle_connect"), e_handler("gcode:request_restart", "Fan._handle_request_restart")}));
  KC_CHECK_EQ(settings_of(r.tracker, "heater_fan hf"), (std::vector<std::string>{"heater=('heater_bed',)", "heater_temp=50.0", "max_power=1.0", "kick_start_time=0.1", "off_below=0.0", "cycle_time=0.01", "hardware_pwm=False", "shutdown_speed=1.0", "pin='PB6'", "fan_speed=1.0"})); CHECK(r.p().registry().get("heater_fan hf")->has_get_status()); }
KC_TEST(io_fan_controller_rows) { IoRig r(kBedCfg + std::string("[controller_fan cf]\npin: PB5\nidle_speed: 0.3\n")); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark();
  r.p().load_object(*r.root, "controller_fan cf", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("controller_fan cf", "controller_fan", "<anon>"), e_handler("klippy:ready", "ControllerFan.handle_ready"), e_handler("klippy:connect", "ControllerFan.handle_connect"),
    e_load("stepper_enable", "stepper_enable", "ControllerFan.__init__"), e_hit("heaters", "ControllerFan.__init__"), e_handler("klippy:connect", "GCodeRequestQueue._handle_connect"), e_handler("gcode:request_restart", "Fan._handle_request_restart")}));
  KC_CHECK_EQ(settings_of(r.tracker, "controller_fan cf"), (std::vector<std::string>{"max_power=1.0", "kick_start_time=0.1", "off_below=0.0", "cycle_time=0.01", "hardware_pwm=False", "shutdown_speed=0.0", "pin='PB5'", "fan_speed=1.0", "idle_speed=0.3", "idle_timeout=30", "heater=('extruder',)"})); CHECK(r.p().registry().get("controller_fan cf")->has_get_status()); }
KC_TEST(io_fan_ready_timers) {   // wake = monotonic() (0.0 on the virtual clock) + 0.100 = 0x1.999999999999ap-4 (E rows 761-762 of the old c00 tape)
  IoRig r(kBedCfg + std::string("[heater_fan hf]\npin: PB6\nheater: heater_bed\n[controller_fan cf]\npin: PB5\nheater: heater_bed\n")); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); h->setup_heater(r.sec("heater_bed"), "B");
  auto hf = std::static_pointer_cast<PrinterHeaterFan>(r.p().load_object(*r.root, "heater_fan hf", Printer::OnMissing::Raise, ph::kc::lbl::Anon));
  auto cf = std::static_pointer_cast<ControllerFan>(r.p().load_object(*r.root, "controller_fan cf", Printer::OnMissing::Raise, ph::kc::lbl::Anon)); size_t m = r.mark();
  hf->handle_ready(); cf->handle_ready();
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_timer("register", "PrinterHeaterFan.callback", "0x1.999999999999ap-4"), e_timer("register", "ControllerFan.callback", "0x1.999999999999ap-4")})); }
KC_TEST(io_fan_controller_connect_errors) { IoRig r(kBedCfg + std::string("[controller_fan cf]\npin: PB5\nheater: heater_bed\nstepper: stepper_q\n[controller_fan badh]\npin: PB4\nheater: nope\n[controller_fan allst]\npin: PB3\nheater: heater_bed\n"));
  auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); h->setup_heater(r.sec("heater_bed"), "B");
  r.p().registry().set("stepper_enable", std::make_shared<FakeStepperEnable>(std::vector<std::string>{"stepper_x", "stepper_y"}));
  auto cf = std::static_pointer_cast<ControllerFan>(r.p().load_object(*r.root, "controller_fan cf", Printer::OnMissing::Raise, ph::kc::lbl::Anon));
  try { cf->handle_connect(); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "One or more of these steppers are unknown: ('stepper_q',) (valid steppers are: stepper_x, stepper_y)"); }
  auto bad = std::static_pointer_cast<ControllerFan>(r.p().load_object(*r.root, "controller_fan badh", Printer::OnMissing::Raise, ph::kc::lbl::Anon));
  try { bad->handle_connect(); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Unknown heater 'nope'"); }
  auto all = std::static_pointer_cast<ControllerFan>(r.p().load_object(*r.root, "controller_fan allst", Printer::OnMissing::Raise, ph::kc::lbl::Anon)); size_t m = r.mark();
  all->handle_connect(); KC_CHECK_EQ(r.since(m).size(), 0u); }   // no stepper option (None): stepper_names = all_steppers and return, no error (controller_fan.py:35-37)
```
(In `io_fan_controller_rows` the `stepper_enable` row is the double's real load, so the sequence differs from the c00 tape only by the rows that motion's own `stepper_enable` adds inside it. In `io_fan_controller_connect_errors` the `registry().set` comes before the first `controller_fan` load, so both loads find the object through `load_hit`.)
- [ ] **Step 2: See it fail.** `UT fan io_fan_` Expected: `FAIL io_fan_rows_and_settings` (`Unable to load module 'fan'`).
- [ ] **Step 3: Implement** the four classes and three rows. `getlist` returns a tuple in Klipper (`configfile.py:102`), so a present `heater` is recorded as `('heater_bed',)` and the default as `('extruder',)`, both as `PyVal::repr()` of the library's tuple. Labels: `Fan._handle_request_restart`, `PrinterFan.cmd_M106`, `PrinterFan.cmd_M107`, `PrinterHeaterFan.__init__`, `PrinterHeaterFan.handle_ready`, `PrinterHeaterFan.callback`, `ControllerFan.__init__`, `ControllerFan.handle_ready`, `ControllerFan.handle_connect`, `ControllerFan.callback`. The `ConfigError` text of the unknown steppers prints `self.stepper_names` (that tuple) with `PyVal::repr()`, then the valid names joined by `", "`.
- [ ] **Step 4: See it pass.** `UT fan io_` ends `52 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): fan, heater_fan and controller_fan constructors and ready handlers`.

### Task I.12: `adxl345` with its SPI helper and bus resolution

**Files:**
- Create: `host/src/kc/io/spi_bus.h`, `host/src/kc/io/spi_bus.cpp`, `host/src/kc/io/adxl345.h`, `host/src/kc/io/adxl345.cpp`
- Modify: `host/src/kc/io/factories_io.cpp` (row `adxl345`: `load_config` and `load_config_prefix`, Implemented, unit `Adxl345`)
- Test: `host/test/kc/p3/test_io_adxl.cpp`

**Interfaces:**
- Consumes: HO-2 (`McuModel::create_oid`, `alloc_command_queue`, `register_config_callback`, `add_config_cmd`, `lookup_command`, `lookup_query_command`, `dictionary()`; the `Dictionary` additions `config_str`, `enumeration`; `ChipRegistry::lookup_pin`, `reset_pin_sharing`, `get_pin_resolver`); `lookup_as<WebHooks>("webhooks")` (`register_mux_endpoint`, §4.17); `GCodeDispatch::register_mux_command`.
- Produces: `std::string resolve_bus_name(const Dictionary&, const std::string& mcu_name, ph::cfg::PinResolver&, const std::string& param, const std::optional<std::string>& bus)` (`bus.py:8-33`; `PinError` texts `Must specify <param> on mcu '<mcu>'`, `Unknown <param> '<bus>'`; returns `"0"` when the dictionary has neither the enumeration nor `bus`; reserves the pins of `BUS_PINS_<bus>`); `class SpiUnit` (`bus.py:42-100` and `MCU_SPI_from_config :107-136`: `static SpiUnit from_config(Config&, int mode, int default_speed)` reads `cs_pin`, `spi_speed` (default `default_speed`, minval 100000), `spi_software_sclk_pin` (None), `spi_bus` (None) in that order, `lookup_pin(cs_pin, false, false, nullopt)`; ctor: `create_oid()` (oid 0 before the ADXL's), direct `add_config_cmd("config_spi oid=%d pin=%s cs_active_high=%d")` (or `config_spi_without_cs oid=%d` for pin `None`), the format of the bus command, `alloc_command_queue()`, `register_config_callback(build_config)` whose body is `bus.py:77-87`; the software-SPI branch with its three pins and `<name>: spi pins must be on same mcu`); `class Adxl345 : public Module` (registry `adxl345 <name>`, label `ADXL345`; ctor = `adxl345.py:191-219`: the four mux commands with key `CHIP` (`ACCELEROMETER_MEASURE`, `_QUERY`, `_DEBUG_READ`, `_DEBUG_WRITE`; a second round with value None only for a one-word section name), `axes_map` (`getlist("axes_map", ("x","y","z"), count=3)`, error `Invalid axes_map parameter`), `rate` (int default 3200; error `Invalid rate parameter: <rate>`; valid keys 25 50 100 200 400 800 1600 3200), the SPI, `create_oid()`, direct `config_adxl345 oid=%d spi_oid=%d` and restart `query_adxl345 oid=%d rest_ticks=0`, `register_config_callback(build_config)` whose public body `void build_config()` is `adxl345.py:220-225` (on the SPI's command queue: `lookup_command("query_adxl345 oid=%c rest_ticks=%u")`, then `lookup_query_command("query_adxl345_status oid=%c", "sensor_bulk_status oid=%c clock=%u query_ticks=%u next_sequence=%hu buffered=%u possible_overflows=%hu", oid)` as `FixedFreqReader.setup_query_command`, `bulk_sensor.py:196-205`; the `BulkDataQueue.register_response` that follows has no effect in file mode and no §4.12 interface, so it is not called: I.15(c); the `FixedFreqReader` and `BatchBulkHelper` objects of `:206-218` create nothing observable in the cut), the webhooks mux endpoint `adxl345/dump_adxl345` with key `sensor` and value the section's last word; `std::vector<std::pair<int, double>> read_axes_map(Config&, double sx, double sy, double sz)`; shells for measurement and the command bodies (plan 4)).

- [ ] **Step 1: Write the failing tests** (`test_io_adxl.cpp`, `#include "../golden/skr2_dict.h"`; `kAdxl` = `kMcu` + `[adxl345 controlboard]` with `cs_pin: PB12`, `spi_bus: spi2`):
```cpp
KC_TEST(io_adxl_rows_oids_settings) { IoRig r(kAdxl); auto wh = std::make_shared<FakeWebHooks>(); r.p().registry().set("webhooks", wh); size_t m = r.mark();
  r.p().load_object(*r.root, "adxl345 controlboard", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("adxl345 controlboard", "adxl345", "<anon>"), e_cmd("ACCELEROMETER_MEASURE", "<anon>"), e_cmd("ACCELEROMETER_QUERY", "<anon>"), e_cmd("ACCELEROMETER_DEBUG_READ", "<anon>"), e_cmd("ACCELEROMETER_DEBUG_WRITE", "<anon>")}));
  KC_CHECK_EQ(settings_of(r.tracker, "adxl345 controlboard"), (std::vector<std::string>{"axes_map=('x', 'y', 'z')", "rate=3200", "cs_pin='PB12'", "spi_speed=5000000", "spi_bus='spi2'"}));
  auto calls = wh->mux_calls(); KC_CHECK_EQ(calls.size(), 1u); KC_CHECK_EQ(calls[0], std::string("adxl345/dump_adxl345 sensor controlboard"));
  KC_CHECK_EQ(r.p().lookup_as<McuModel>("mcu")->create_oid(), 2);   // SPI took oid 0 and the ADXL oid 1 in the constructors
  KC_CHECK_EQ(std::string(r.p().registry().get("adxl345 controlboard")->class_label()), "ADXL345"); CHECK(!r.p().registry().get("adxl345 controlboard")->has_get_status());   // adxl345.py has no get_status
  CHECK(r.help_of("ACCELEROMETER_MEASURE") == std::optional<std::string>("Start/stop accelerometer")); CHECK(r.help_of("ACCELEROMETER_QUERY") == std::optional<std::string>("Query accelerometer for the current values"));
  CHECK(r.help_of("ACCELEROMETER_DEBUG_READ") == std::optional<std::string>("Query register (for debugging)")); CHECK(r.help_of("ACCELEROMETER_DEBUG_WRITE") == std::optional<std::string>("Set register (for debugging)"));
  auto build = [&](const std::string& dict) {   // the config callbacks: a rig with a dictionary, the ADXL loaded, then identify() and connect() run the SPI's and the ADXL's build_config
    IoRig q(kAdxl, dict); q.p().registry().set("webhooks", std::make_shared<FakeWebHooks>());
    q.p().load_object(*q.root, "adxl345 controlboard", Printer::OnMissing::Raise, ph::kc::lbl::Anon); q.identify(); q.connect(); };
  build(std::string(ph::kc::testdata::kSkr2DictJson));   // the skr2 dictionary: the two lookups find their commands, no throw
  struct G { const char* gone; const char* msg; };   // each command erased in turn by skr2_without of test_io_util.h (an io file never includes mcu_testenv.h)
  for (G g : {G{"query_adxl345 oid=%c rest_ticks=%u", "mcu 'mcu': Unknown command: query_adxl345"}, G{"query_adxl345_status oid=%c", "mcu 'mcu': Unknown command: query_adxl345_status"}}) {
    try { build(skr2_without(g.gone)); CHECK(false); } catch (const ph::kc::ProtocolError& x) { KC_CHECK_EQ(std::string(x.what()), std::string(g.msg)); } }
}
KC_TEST(io_adxl_axes_map_and_rate) {
  IoRig r(std::string(kMcu) + "[adxl345 a]\ncs_pin: PB12\n[adxl345 b]\ncs_pin: PB12\naxes_map: x, q, z\n[adxl345 c]\ncs_pin: PB12\nrate: 3201\n"); r.p().registry().set("webhooks", std::make_shared<FakeWebHooks>());
  auto am = read_axes_map(r.sec("adxl345 a"), 0x1.281516a55df2fp+5, 0x1.281516a55df2fp+5, 0x1.32702dd2a1222p+5);   // SCALE_XY, SCALE_Z of F2b 3.12
  KC_CHECK_EQ(am.size(), 3u); KC_CHECK_EQ(am[0].first, 0); KC_CHECK_EQ(am[2].first, 2); KC_CHECK_BITS_EQ(am[2].second, 0x1.32702dd2a1222p+5);
  try { r.p().load_object(*r.root, "adxl345 b", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Invalid axes_map parameter"); }
  try { r.p().load_object(*r.root, "adxl345 c", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Invalid rate parameter: 3201"); }
  IoRig s(std::string(kMcu) + "[mcu rpi]\nserial: /tmp/klipper_host_mcu\n[adxl345 d]\ncs_pin: PB12\nspi_software_miso_pin: rpi:gpio5\nspi_software_mosi_pin: PB14\nspi_software_sclk_pin: PB13\n[adxl345 e]\ncs_pin: PB11\nspi_software_sclk_pin: PB13\n");
  s.p().registry().set("webhooks", std::make_shared<FakeWebHooks>());   // the software-SPI branch (bus.py:121-134): the three pins are read in the order miso, mosi, sclk
  try { s.p().load_object(*s.root, "adxl345 d", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::PinError& x) { KC_CHECK_EQ(std::string(x.what()), "adxl345 d: spi pins must be on same mcu"); }
  try { s.p().load_object(*s.root, "adxl345 e", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& x) { KC_CHECK_EQ(std::string(x.what()), "Option 'spi_software_miso_pin' in section 'adxl345 e' must be specified"); } }
KC_TEST(io_adxl_bus_resolution) {   // skr2: spi_bus = {spi1:1, spi1a:2, spi2:0, spi2a:3, spi3:4, spi3a:5, spi4:6}, BUS_PINS_spi2 = "PB14,PB15,PB13" (F2b 3.12)
  Dictionary d; std::string err; CHECK(d.load_json(ph::kc::testdata::kSkr2DictJson, &err)); ph::cfg::PinResolver pr;
  KC_CHECK_EQ(resolve_bus_name(d, "mcu", pr, "spi_bus", std::string("spi2")), "spi2");
  KC_CHECK_EQ(pr.reserved().size(), 3u); KC_CHECK_EQ(pr.reserved().at("PB14"), "spi2"); KC_CHECK_EQ(pr.reserved().at("PB15"), "spi2"); KC_CHECK_EQ(pr.reserved().at("PB13"), "spi2");
  ph::cfg::PinResolver p2; KC_CHECK_EQ(resolve_bus_name(d, "mcu", p2, "spi_bus", std::nullopt), "spi2");   // no bus: the key whose value is 0
  try { resolve_bus_name(d, "mcu", p2, "spi_bus", std::string("spi9")); CHECK(false); } catch (const ph::kc::PinError& e) { KC_CHECK_EQ(std::string(e.what()), "Unknown spi_bus 'spi9'"); }
  KC_CHECK_EQ(resolve_bus_name(d, "mcu", p2, "no_such_param", std::string("x")), "x"); }   // an enumeration that does not exist: the bus as given (bus.py:11-14)
```
- [ ] **Step 2: See it fail.** `UT adxl io_adxl_` Expected: build error `adxl345.h: No such file or directory`.
- [ ] **Step 3: Implement** the files (`FakeWebHooks::mux_calls()` of the rig returns the string the test compares). The `resolve_bus_name` of the callback passes `mcu.dictionary()`, `mcu.name()` and `printer.pins().get_pin_resolver(mcu.name())`. No label constant is added here: the mux commands register with owner `<anon>`, so `labels_io.h` stays unchanged and is not staged. If the positive `build` case of `io_adxl_rows_oids_settings` (identify and connect on the skr2 dictionary) throws for a reason outside the io track (a defect in the mcu track's `connect()` or in the dictionary additions), stop and report it to the controller; do not weaken the test and do not edit mcu files.
- [ ] **Step 4: See it pass.** `UT adxl io_` ends `55 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): adxl345 with its SPI helper and bus name resolution`.

### Task I.13: `tmc_uart` and the `tmc2209` unit

**Files:**
- Create: `host/src/kc/io/tmc_uart.h`, `host/src/kc/io/tmc_uart.cpp`, `host/src/kc/io/tmc2209.h`, `host/src/kc/io/tmc2209.cpp`
- Modify: `host/src/kc/io/factories_io.cpp` (row `tmc2209`: `load_config_prefix`, Implemented, unit `Tmc2209`), `host/include/ph/kc/labels_io.h`
- Test: `host/test/kc/p3/test_io_tmc.cpp`

**Interfaces:**
- Consumes: I.2 `FieldHelper` and tables, I.3 current numerics; HO-2 (`McuModel`, `create_oid`, `alloc_command_queue`, `register_config_callback`, the callback's `add_config_cmd` and `lookup_query_command`); `ChipRegistry::lookup_pin` / `register_chip` (`ChipKind::Virtual`), `KcPinParams::user`; `ForceMove::lookup_stepper`, `McuStepper::setup_default_pulse_duration`, `get_pulse_duration`, `PrinterStepperEnable::lookup_enable`, `EnableTracking::register_state_callback`, `has_dedicated_enable` (§4.17); `Mutex` of `reactor.h`.
- Produces: `class PrinterTMCUartMutexes : public Module` (`tmc_uart.py:61-71`, registry `tmc_uart`, label `PrinterTMCUartMutexes`, added by `lookup_tmc_uart_mutex(Printer&, McuModel&)` with `add_object("tmc_uart", ..., lbl::LookupTmcUartMutex)` when `lookup_object("tmc_uart", None)` finds none; one `Mutex` per MCU); `class TmcUartBitbang` (`:78-120`: `create_oid()`, `alloc_command_queue()`, `register_config_callback(build_config)` whose body is `:93-105` (`config_tmcuart oid=%d rx_pin=%s pull_up=%d tx_pin=%s bit_time=%d`, bit time through `seconds_to_clock(1. / baud)` with `baud` = `int tmc_uart_baud(const std::string& mcu_constant)` (a free function declared in `tmc_uart.h`) applied to `get_constant("MCU")` (nullopt is `""`): 9000 when the text starts with `atmega` or `at90usb`, else 40000 (`tmc_uart.py:73-74, 94-98`; both divisions are the plain IEEE `1. / double(baud)`), the `tmcuart_send`/`tmcuart_response` query lookup with `is_async`); `register_instance` with the texts `Shared TMC uarts must use the same pins` and `Shared TMC uarts need unique address or select_pins polarity`; `select_pins` present: `NotPortedError("MCU_TMC_uart_bitbang.__init__ (select_pins)", 4)`); `lookup_tmc_uart_bitbang(Config&, int max_addr)` (`:189-209`: `uart_pin` required with `lookup_pin(..., can_pullup, "tmc_uart_rx")`, `tx_pin` None, `select_pins` None, `uart_address` (0, minval 0, maxval `max_addr`), `PinError` `TMC uart rx and tx pins must be on the same mcu`, the shared object kept in `KcPinParams::user`); `class Tmc2209 : public Module` (registry `tmc2209 <name>`, label `TMC2209`, `has_get_status` true; ctor = `tmc2209.py:57-106` and the helpers it calls, in the order of F2b 3.11 steps 1-9; the Python helper classes `TMCCurrentHelper`, `TMCMicrostepHelper` and `TMCCommandHelper` (and `TMCVirtualPinHelper`, `TMCStealthchopHelper`, `TMCVcoolthrsHelper`) are not C++ classes: they are file-local free functions of `tmc2209.cpp` in an anonymous namespace (`set_config_field`, the current step, the microstep step, the command-helper step) that the constructor calls in this order: fields, uart, `pdn_disable` True, `senddelay` 2, `TMCVirtualPinHelper` (`diag_pin` default None unrecorded, `register_chip("tmc2209_" + last word, ...)` with `PinChip::setup_pin` raising the three `PinError` texts of `tmc.py:491-495` and then `NotPortedError("TMCVirtualPinHelper.setup_pin", 3)`), `TMCCurrentHelper` (`run_current` above 0. maxval 2.0, `hold_current` default 2.0, `sense_resistor` default 0.110 above 0.; `vsense`, `ihold`, `irun` set), `TMCCommandHelper` (`TMCErrorCheck` data, `load_as<PrinterStepperEnable>(config, "stepper_enable", lbl::TMCCommandHelperInit)`, handlers `stepper:sync_mcu_position`, `stepper:set_sdir_inverted` (`TMCCommandHelper._handle_sync_mcu_pos`), `klippy:mcu_identify`, `klippy:connect`, `TMCMicrostepHelper` (error `Could not find config section '[<stepper>]' required by tmc driver`; `getchoice("microsteps", {256:0, ... 1:8})` on the stepper section, `interpolate` default True), the four mux commands `SET_TMC_FIELD`, `INIT_TMC`, `SET_TMC_CURRENT`, then `DUMP_TMC`), `mstep_reg_select` True, `TMCStealthchopHelper` (`stealthchop_threshold` default None minval 0.; `tpwmthrs` 0xfffff; a positive velocity throws `NotPortedError("TMCtstepHelper", 4)`, open issue), `TMCVcoolthrsHelper` (`coolstep_threshold`, same), the 20 `driver_<FIELD>` reads of the F2b table through a free `set_config_field(Config&, FieldHelper&, name, Dflt)` using `FieldHelper::config_kind`; `driver_seimin` default is `PyVal::integer(0)` on the boolean path; `const FieldHelper& fields() const` and `FieldHelper& fields()`, `struct RegInfo { uint32_t last_value; std::string reg; uint32_t mask, err_mask, cs_actual_mask; }; RegInfo drv_status_info() const` (the DRV_STATUS entry of `TMCErrorCheck`, `tmc.py:119-130`, `[0, "DRV_STATUS", 3903, 62, 0]` for the 2209); `void handle_mcu_identify()` (`ForceMove::lookup_stepper(stepper_name)`, `setup_default_pulse_duration(.000000100, true)`), `void handle_connect()` (`tmc.py:391-408`: `get_pulse_duration`, `dedge` 1 when both-edge, `lookup_enable(stepper_name)`, `register_state_callback(...)` whose body registers a callback that is a shell plan 4; then, when `!has_dedicated_enable()` (a pin shared by several steppers, the z rails), `toff = get_field("toff")` and `set_field("toff", 0)`; `_init_registers` sends nothing in file mode; the owner chain does not take the branch, F2b 3.11; `int64_t toff() const` returns the stored `self.toff`, 0 until the branch runs); shells `reg_read`, `reg_write`, `do_enable`, `start_checks`, the command bodies (plan 4)).

- [ ] **Step 1: Write the failing tests** (`test_io_tmc.cpp`, which includes `"../../../src/kc/io/tmc2209.h"` first and `"../../../src/kc/io/tmc_uart.h"` (for `tmc_uart_baud`); `kTmc` = `kMcu` + `[stepper_x]\nmicrosteps: 64\n[stepper_y]\nmicrosteps: 64\n` + `[tmc2209 stepper_x]` with `uart_pin: PE0`, `run_current: 0.8`, `interpolate: False`, `stealthchop_threshold: 0`, `driver_TOFF: 3`, `driver_HSTRT: 0`, `driver_HEND: 3`, `driver_TBL: 1`, `sense_resistor: 0.11` and `[tmc2209 stepper_y]` the same with `uart_pin: PD3`; the option values are those of the F2b trace rows 3401-3449):
```cpp
KC_TEST(io_tmc_rows_settings_registers) { IoRig r(kTmc); size_t m = r.mark(); auto t = std::static_pointer_cast<Tmc2209>(r.p().load_object(*r.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon));
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("tmc2209 stepper_x", "tmc2209", "<anon>"), e_add("tmc_uart", "lookup_tmc_uart_mutex"), e_load("stepper_enable", "stepper_enable", "TMCCommandHelper.__init__"),
    e_handler("stepper:sync_mcu_position", "TMCCommandHelper._handle_sync_mcu_pos"), e_handler("stepper:set_sdir_inverted", "TMCCommandHelper._handle_sync_mcu_pos"),
    e_handler("klippy:mcu_identify", "TMCCommandHelper._handle_mcu_identify"), e_handler("klippy:connect", "TMCCommandHelper._handle_connect"),
    e_cmd("SET_TMC_FIELD", "<anon>"), e_cmd("INIT_TMC", "<anon>"), e_cmd("SET_TMC_CURRENT", "<anon>"), e_cmd("DUMP_TMC", "<anon>")}));
  CHECK(r.help_of("SET_TMC_FIELD") == std::optional<std::string>("Set a register field of a TMC driver")); CHECK(r.help_of("INIT_TMC") == std::optional<std::string>("Initialize TMC stepper driver registers"));
  CHECK(r.help_of("SET_TMC_CURRENT") == std::optional<std::string>("Set the current of a TMC driver")); CHECK(r.help_of("DUMP_TMC") == std::optional<std::string>("Read and display TMC stepper driver registers"));
  CHECK(!r.p().registry().get("tmc_uart")->has_get_status());   // tmc_uart.py has no get_status; the TMC2209 object's flag is true (tmc2209.py:73)
  std::vector<std::string> names; for (auto& s : settings_of(r.tracker, "tmc2209 stepper_x")) names.push_back(s.substr(0, s.find('=')));
  KC_CHECK_EQ(names.size(), 27u); KC_CHECK_EQ(names[0], "uart_pin"); KC_CHECK_EQ(names[4], "sense_resistor"); KC_CHECK_EQ(names[5], "interpolate"); KC_CHECK_EQ(names[6], "stealthchop_threshold"); KC_CHECK_EQ(names[7], "driver_multistep_filt"); KC_CHECK_EQ(names[26], "driver_sgthrs");
  auto s = settings_of(r.tracker, "tmc2209 stepper_x"); KC_CHECK_EQ(s[1], "uart_address=0"); KC_CHECK_EQ(s[3], "hold_current=2.0"); KC_CHECK_EQ(s[16], "driver_seimin=0"); KC_CHECK_EQ(s[7], "driver_multistep_filt=True");   // the default object is stored as given: int 0, not False
  KC_CHECK_EQ(settings_of(r.tracker, "stepper_x"), (std::vector<std::string>{"microsteps=64"}));   // the TMC is the first reader of microsteps
  const auto& reg = t->fields().registers(); std::vector<std::pair<std::string, uint32_t>> want = {{"GCONF", 0x1c0}, {"SLAVECONF", 0x200}, {"CHOPCONF", 0x02028183}, {"IHOLD_IRUN", 0x00081919}, {"TPWMTHRS", 0xfffff},
    {"TCOOLTHRS", 0}, {"COOLCONF", 0}, {"PWMCONF", 0xc80d0e24}, {"TPOWERDOWN", 0x14}, {"SGTHRS", 0}};   // F2b 3.11 register image of stepper_x
  KC_CHECK_EQ(reg.size(), want.size()); for (size_t i = 0; i < want.size(); i++) { KC_CHECK_EQ(reg[i].first, want[i].first); KC_CHECK_EQ(reg[i].second, want[i].second); }
  KC_CHECK_EQ(t->drv_status_info().mask, 3903u); KC_CHECK_EQ(t->drv_status_info().err_mask, 62u);
  CHECK(r.p().pins().chip("tmc2209_stepper_x") != nullptr); KC_CHECK_EQ(r.p().lookup_as<McuModel>("mcu")->create_oid(), 1);   // one UART oid in the constructor
  auto& es = r.p().registry().entries(); KC_CHECK_EQ(es[es.size() - 3].name, "tmc_uart"); KC_CHECK_EQ(es[es.size() - 2].name, "stepper_enable"); KC_CHECK_EQ(es.back().name, "tmc2209 stepper_x"); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(es.back())), "TMC2209");   // tmc_uart is added first (MCU_TMC_uart), stepper_enable is stored when its load returns (TMCCommandHelper.__init__), the driver last
  CHECK(r.p().registry().get("tmc2209 stepper_x")->has_get_status());
  KC_CHECK_EQ(tmc_uart_baud("atmega2560"), 9000); KC_CHECK_EQ(tmc_uart_baud("at90usb1286"), 9000); KC_CHECK_EQ(tmc_uart_baud("stm32f429xx"), 40000); KC_CHECK_EQ(tmc_uart_baud(""), 40000); }   // tmc_uart.py:94-98: the AVR branch is reached through the pure function (the owner dictionaries are stm32 and linux)
KC_TEST(io_tmc_identify_connect) { IoRig r(kTmc); auto fm = std::make_shared<FakeForceMove>(); auto fs = std::make_shared<FakeStepper>("stepper_x", r.p().lookup_as<McuModel>("mcu").get()); fm->add(fs); r.p().registry().set("force_move", fm);
  auto en = std::make_shared<FakeStepperEnable>(std::vector<std::string>{"stepper_x"}); r.p().registry().set("stepper_enable", en);
  auto t = std::static_pointer_cast<Tmc2209>(r.p().load_object(*r.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon));
  t->handle_mcu_identify(); KC_CHECK_BITS_EQ(fs->default_pulse(), 0.0000001); CHECK(fs->default_both_edges());
  t->handle_connect(); KC_CHECK_EQ(t->fields().get_field("dedge"), 1); KC_CHECK_EQ(t->fields().registers()[2].second, 0x22028183u); KC_CHECK_EQ(en->enable("stepper_x").callbacks(), 1u); KC_CHECK_EQ(t->toff(), 0);   // dedicated enable: toff stays 3 in the image
  IoRig q(kTmc); auto fm2 = std::make_shared<FakeForceMove>(); auto fs2 = std::make_shared<FakeStepper>("stepper_x", q.p().lookup_as<McuModel>("mcu").get()); fm2->add(fs2); q.p().registry().set("force_move", fm2);
  auto en2 = std::make_shared<FakeStepperEnable>(std::vector<std::string>{"stepper_x"}); en2->enable("stepper_x").dedicated = false; q.p().registry().set("stepper_enable", en2);   // shared enable pin (tmc.py:402-406)
  auto t2 = std::static_pointer_cast<Tmc2209>(q.p().load_object(*q.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon)); t2->handle_mcu_identify(); t2->handle_connect();
  KC_CHECK_EQ(t2->toff(), 3); KC_CHECK_EQ(t2->fields().get_field("toff"), 0); KC_CHECK_EQ(t2->fields().registers()[2].second, 0x22028180u); }   // toff saved and cleared, dedge set
KC_TEST(io_tmc_second_driver_rows) { IoRig r(kTmc); r.p().load_object(*r.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon); size_t m = r.mark();
  r.p().load_object(*r.root, "tmc2209 stepper_y", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("tmc2209 stepper_y", "tmc2209", "<anon>"), e_hit("stepper_enable", "TMCCommandHelper.__init__"), e_handler("stepper:sync_mcu_position", "TMCCommandHelper._handle_sync_mcu_pos"),
    e_handler("stepper:set_sdir_inverted", "TMCCommandHelper._handle_sync_mcu_pos"), e_handler("klippy:mcu_identify", "TMCCommandHelper._handle_mcu_identify"), e_handler("klippy:connect", "TMCCommandHelper._handle_connect")}));   // the four mux commands are second values: no rows
  KC_CHECK_EQ(r.p().lookup_as<McuModel>("mcu")->create_oid(), 2); }
KC_TEST(io_tmc_shared_uart_errors) {   // two drivers on one uart pin share one TmcUartBitbang and take one oid; the same address twice is an error
  IoRig r(std::string(kMcu) + "[stepper_x]\nmicrosteps: 64\n[stepper_y]\nmicrosteps: 64\n[tmc2209 stepper_x]\nuart_pin: PE0\nrun_current: 0.8\n[tmc2209 stepper_y]\nuart_pin: PE0\nuart_address: 1\nrun_current: 0.8\n"
    "[stepper_z]\nmicrosteps: 64\n[tmc2209 stepper_z]\nuart_pin: PE0\nuart_address: 1\nrun_current: 0.8\n");
  r.p().load_object(*r.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon); r.p().load_object(*r.root, "tmc2209 stepper_y", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  try { r.p().load_object(*r.root, "tmc2209 stepper_z", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Shared TMC uarts need unique address or select_pins polarity"); }
  KC_CHECK_EQ(r.p().lookup_as<McuModel>("mcu")->create_oid(), 1); }
KC_TEST(io_tmc_error_texts) {
  IoRig r(std::string(kMcu) + "[tmc2209 stepper_q]\nuart_pin: PE0\nrun_current: 0.8\n[stepper_x]\nmicrosteps: 64\n[tmc2209 stepper_x]\nuart_pin: PE1\nrun_current: 3\n"
    "[stepper_s]\nmicrosteps: 64\n[tmc2209 stepper_s]\nuart_pin: PE2\nrun_current: 0.8\nstealthchop_threshold: 5\n[stepper_c]\nmicrosteps: 64\n[tmc2209 stepper_c]\nuart_pin: PE3\nrun_current: 0.8\ncoolstep_threshold: 5\n"
    "[tmc2209 stepper_p]\nuart_pin: PE4\nselect_pins: PA1, PA2\nrun_current: 0.8\n");
  try { r.p().load_object(*r.root, "tmc2209 stepper_q", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Could not find config section '[stepper_q]' required by tmc driver"); }
  try { r.p().load_object(*r.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Option 'run_current' in section 'tmc2209 stepper_x' must have maximum of 2.0"); }
  struct N { const char* sec; const char* msg; };   // the three NotPortedError branches: a positive velocity (tmc.py:615-618, 633-635, TMCtstepHelper) and select_pins (tmc_uart.py:200-205)
  for (N n : {N{"tmc2209 stepper_s", "TMCtstepHelper: plan 4"}, N{"tmc2209 stepper_c", "TMCtstepHelper: plan 4"}, N{"tmc2209 stepper_p", "MCU_TMC_uart_bitbang.__init__ (select_pins): plan 4"}}) {
    try { r.p().load_object(*r.root, n.sec, Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), std::string(n.msg)); } } }
```
- [ ] **Step 2: See it fail.** `UT tmc io_tmc_` Expected: build error `tmc2209.h: No such file or directory`.
- [ ] **Step 3: Implement** the four files; in `Tmc2209`'s constructor the sequence is exactly that of the Interfaces block (the order of reads and registrations is the contract: trace rows 3401-3449). Labels: `TMCCommandHelper.__init__`, `TMCCommandHelper._handle_sync_mcu_pos`, `TMCCommandHelper._handle_mcu_identify`, `TMCCommandHelper._handle_connect`, `lookup_tmc_uart_mutex`.
- [ ] **Step 4: See it pass.** `UT tmc io_` ends `60 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `feat(kc): tmc_uart and the tmc2209 constructor with its register image`.

### Task I.14: The factory rows of the track and the label array

**Files:**
- Modify: `host/src/kc/io/factories_io.cpp` (final order and statuses), `host/include/ph/kc/labels_io.h`
- Test: `host/test/kc/p3/test_io_factories.cpp`

**Interfaces:**
- Consumes: every row of I.5-I.13; `FactoryTable`, `FactoryEntry` (§4.3).
- Produces: `register_io_factories(FactoryTable&)` with exactly the 24 rows of §6.3 and no hook; `kLabelsIo` holding every label constant the track defines.

- [ ] **Step 1: Write the failing test** (`test_io_factories.cpp`; rows from §6.3, statuses from its table column and the Stub marks):
```cpp
KC_TEST(io_factories_table_rows) {
  ph::kc::FactoryTable t; ph::kc::register_io_factories(t);
  struct R { const char* mod; ph::kc::UnitStatus st; bool lc, lcp; const char* unit; };
  using S = ph::kc::UnitStatus;
  std::vector<R> want = {{"adc_temperature", S::Implemented, true, false, "PrinterADCtoTemperature"}, {"adxl345", S::Implemented, true, true, "Adxl345"}, {"aht10", S::Stub, true, false, "SensorFactoryStub"},
    {"bme280", S::Stub, true, false, "SensorFactoryStub"}, {"controller_fan", S::Implemented, false, true, "ControllerFan"}, {"ds18b20", S::Stub, true, false, "SensorFactoryStub"}, {"fan", S::Implemented, true, false, "PrinterFan"},
    {"heater_bed", S::Implemented, true, false, "PrinterHeaterBed"}, {"heater_fan", S::Implemented, false, true, "PrinterHeaterFan"}, {"heaters", S::Implemented, true, false, "PrinterHeaters"},
    {"htu21d", S::Stub, true, false, "SensorFactoryStub"}, {"lm75", S::Stub, true, false, "SensorFactoryStub"}, {"output_pin", S::Implemented, false, true, "PrinterOutputPin"}, {"pid_calibrate", S::Stub, true, false, "PIDCalibrate"},
    {"query_adc", S::Implemented, true, false, "QueryADC"}, {"sht3x", S::Stub, true, false, "SensorFactoryStub"}, {"spi_temperature", S::Stub, true, false, "SensorFactoryStub"}, {"temperature_combined", S::Stub, true, false, "SensorFactoryStub"},
    {"temperature_host", S::Stub, true, false, "TemperatureHost"}, {"temperature_mcu", S::Implemented, true, false, "PrinterTemperatureMCU"}, {"temperature_sensor", S::Implemented, false, true, "PrinterSensorGeneric"},
    {"thermistor", S::Implemented, false, true, "CustomThermistor"}, {"tmc2209", S::Implemented, false, true, "Tmc2209"}, {"verify_heater", S::Implemented, false, true, "HeaterCheck"}};   // sorted by module name, as FactoryTable::entries()
  KC_CHECK_EQ(t.entries().size(), want.size()); KC_CHECK_EQ(want.size(), 24u);
  for (size_t i = 0; i < want.size(); i++) { const auto& e = t.entries()[i]; KC_CHECK_EQ(std::string(e.module), std::string(want[i].mod)); CHECK(e.status == want[i].st); CHECK((e.load_config != nullptr) == want[i].lc); CHECK((e.load_config_prefix != nullptr) == want[i].lcp); KC_CHECK_EQ(std::string(e.unit), std::string(want[i].unit)); }
  CHECK(t.construction_hooks().empty() && t.early_hooks().empty() && t.late_hooks().empty()); }
```
- [ ] **Step 2: See it fail.** `UT factories io_factories_` Expected: `FAIL io_factories_table_rows` only if a status, unit text or row of I.5-I.13 differs from §6.3 (the expected list is §6.3 verbatim; `thermistor`'s unit is `CustomThermistor`); otherwise the test passes at once and this step records that. If a row differs, fix `factories_io.cpp` in Step 3.
- [ ] **Step 3: Align** `factories_io.cpp` with the list (the display, `tmc_uart` and `template_evaluator` objects have no row). Text filter for the label array, which must print nothing: `for n in $(sed -n 's/^ *inline constexpr const char\* \([A-Za-z0-9]*\) = .*/\1/p' host/include/ph/kc/labels_io.h); do awk '/kLabelsIo\[\] *=/,/};/' host/include/ph/kc/labels_io.h | command grep -qw "$n" || echo MISSING $n; done` (every constant is in `kLabelsIo`). Every `lbl::` name used under `host/src/kc/io/` is defined in `labels_io.h` or `labels_core.h` (the build proves it).
- [ ] **Step 4: See it pass.** `UT factories io_` ends `61 passed, 0 failed, 0 skipped`; `UT labels core_skeleton_links` ends `1 passed, 0 failed, 0 skipped` (no label text is in two arrays).
- [ ] **Step 5: Commit** `feat(kc): io factory rows and label array complete`.

### Task I.15: Merge-readiness check of the io branch and the as-built note

**Files:**
- Create: `docs/dev/kc-as-built-p3-io.md`

**Interfaces:**
- Consumes: HO-G (`g4.sh` on the branch), HO-1, HO-2; every task above, committed.
- Produces: the io branch gate result and the note the controller indexes at M.1.

- [ ] **Step 1: Clean committed tree.** `git status --porcelain` prints nothing; `host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (` (the stub count after it is whatever the tree holds). `git diff --stat stage2-core -- host/include/ph/kc/units/heaters.h host/cmake/kc/p3_io.cmake` prints nothing unless I.1's fallback ran.
- [ ] **Step 2: The whole group once.** `UT all io_` ends `61 passed, 0 failed, 0 skipped`; `UT therm io_thermistor_` ends `4 passed, 0 failed, 0 skipped`; `UT names --list` with the run string `./kc_p3_tests --list` (the job output piped through the filters): `command grep -c '^io_'` prints 61 and `command grep -E '^io_.*(core_|mcu_|motion_|misc_|io_)'` prints nothing.
- [ ] **Step 3: The branch gate.** `GATE_PREFIX=s2-p3-io- host/tools/kc_gate.sh G4 --track p3 --branch`. Pass lines (contract §8.2): `g4 inputs: 32 scenarios [ok]`, `g4 inputs: refs.sha256 holds 32 scenario keys [ok]`, `g4 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]`, `g4 inputs: 32 references hold settings.jsonl and objects.jsonl [ok]`, `g4 build musl: kc_p3_tests [ok]`, `g4 build glibc: kc_run [ok]`, `g4 unit io: 61 passed, 0 failed, 0 skipped [ok]`, `g4 pi: 32 private homes built [ok]`, `g4 thermistor unit: 4 passed, 0 failed, 0 skipped [ok]` (stage 8's unit half, which runs here), `g4 san unit: <n> passed, 0 failed, 0 skipped [ok]` (n > 0), the shared `paths` and `old` lines; stages 5, 6, 7, the grep half of 8 and the `kc_run` half of 9 print the partial notes `g4 run needs motion misc`, `g4 compare needs motion misc`, `g4 labels needs motion misc`, `g4 thermistor needs motion misc` and `g4 san run needs motion misc` (the Changes entry "branch table outputs", row `io` of `g4_branch_needs`), and the last line is `GATE G4: PASS (partial: g4 run needs motion misc, g4 compare needs motion misc, g4 labels needs motion misc, g4 thermistor needs motion misc, g4 san run needs motion misc)`. Any `[FAIL` line or a last line `GATE G4: FAIL (<stage>)` stops the task; fix the cause in the owning task's files and rerun only that stage with `--only <n>`.
- [ ] **Step 4: Write `docs/dev/kc-as-built-p3-io.md`**: (a) frozen interfaces: the private headers and classes of `host/src/kc/io/` (`Thermistor`, `HeatersUnit`, `HeaterUnit`, `TempSensor`, `SensorFactory`, `ThermistorParams`, `PrinterADCtoTemperature`, `QueryADC`, `PrinterSensorGeneric`, `PrinterTemperatureMCU`, `TemperatureHost`, `HeaterCheck`, `PIDCalibrate`, `PrinterHeaterBed`, `GCodeRequestQueue`, `PrinterOutputPin`, `Fan`, `PrinterFan`, `PrinterHeaterFan`, `ControllerFan`, `SpiUnit`, `Adxl345`, `TmcUartBitbang`, `Tmc2209`, `FieldHelper` with the tables; the two `tmc2208` keys `IOIN@TMC222x` and `IOIN@TMC220x` are written `IOIN at TMC222x` and `IOIN at TMC220x` in the note, without the at sign, because the privacy filter below rejects it), the mapping from the contract's §6.3 unit column to these classes (`Spi` is `SpiUnit`, `Heater` is `HeaterUnit`, `PrinterHeaters` is `HeatersUnit`, and `TmcCurrentHelper`, `TmcMicrostepHelper` and `TmcCommandHelper` are steps of `Tmc2209`'s constructor, not classes; the unit texts of the table rows, which D33 uses, already agree), the 24 table rows with status and unit, the labels of `kLabelsIo` (count), and `test_io_util.h` with the list of its test doubles (`FakeErrorMcu`, `FakeMacro`, `FakeEnable`, `FakeStepperEnable`, `FakeStepper`, `FakeForceMove`, `FakeToolHead`, `FakeWebHooks`; they duplicate the doubles of the other tracks' test headers by contract §3.9), and the `has_get_status` flags (true: `heaters`, `temperature_sensor`, `temperature_host`, `heater_bed`, `output_pin`, `fan`, `heater_fan`, `controller_fan`, `tmc2209`; false: `query_adc`, `verify_heater`, `pid_calibrate`, `adxl345`, `tmc_uart`, `display_template`, `template_evaluator`); (b) measured numbers: tests per unit and 61 in all, the 19 default `load_object` rows and 16 hits, the 33 factory names, the five `calc_adc` values and three pairs of §7, the ten display rows, the oids taken in constructors (SPI 0, ADXL 1, one per TMC UART), the register image of `tmc2209`; (c) deviations from the contract, each with its reason: `PrinterHeaters` keeps G-code ids as a name set; `error_mcu` `add_clarify` skipped; `BulkDataQueue.register_response` of the ADXL not called (no file-mode effect, no interface); the thermistor pairs of §7 are checked in two halves (I.1 by the formula of `mcu.py:520-525`, I.6 by the sensor's `adc_range`; `McuAdc`'s own arithmetic is the mcu track's `mcu_adc_thermistor_clamps`); `TMCtstepHelper` with a positive velocity, `select_pins` and `tachometer_pin` throw `NotPortedError`; no `FieldFormatters`; user sections of the display kinds not read; the `unit` text `SensorFactoryStub` of eight rows; `adc_temperature <name>` custom sensors have no `load_config_prefix`; the I.1 `p3_io.cmake` fallback if it ran; the `heater` list recording text if I.11 used the library's; (d) what G4 stages 5 to 8 still have to confirm on the merged tree (the callback lines of every unit, the `query_analog_in` lines of §8.2 stage 8). The note names no person, no LAN address and no Wi-Fi name: `command grep -n -i -E 'jose[p]h|@|[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+|wi-?fi' docs/dev/kc-as-built-p3-io.md` prints nothing.
- [ ] **Step 5: Commit** `docs: io track as-built note` (`git add docs/dev/kc-as-built-p3-io.md`), then rerun only the paths stage: `GATE_PREFIX=s2-p3-io- host/tools/kc_gate.sh G4 --track p3 --branch --only 10` ends `gate: stages 10 done (partial run, no verdict)` with its `paths` lines `[ok]` and no `[FAIL`.

The controller merges `s3-io` into `stage2-core` when the branch gate and the note are committed; **HO-4 point: once motion, io and misc are all merged the controller merges `stage2-core` into `s3-gate`** (the gate track's G.5 waits for it).
