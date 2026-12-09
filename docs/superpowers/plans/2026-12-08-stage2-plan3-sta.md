# Stage 2 Plan 3, sta track (heater, heaters, webhooks and system-stats status, template handle)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the small status bodies and handlers of heaters, webhooks and system stats, the `GCodeTemplate` handle and the shell renumbering.

**Architecture:** Pure `get_status` bodies over `StatusVal` in Klipper's key order, plus the empty-template counted line that needs run's loop (a sync after `run`'s A-set). The whole track is the A-set.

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

## Track sta (the small status bodies and handlers of io and misc)

Branch `s4-sta`, worktree `/home/joseph/klipper-esp32-full/wt-s4-sta` (contract 2.1), forked at HO-0. Delivers (contract 3.5, 4.11, 7.1; `K/extras/heaters.py` 34-36, 104-110, 139-145, 243-245, 310-312, `K/webhooks.py` 392-394, `K/extras/statistics.py` 20-23, 47-50, `K/extras/tuning_tower.py` 102-103, `K/extras/gcode_macro.py` 62-96): `Heater::get_status`, `can_extrude`, `set_temp`, `PrinterHeaters::get_status` and `turn_off_all_heaters(double)` (with its `gcode:request_restart` handler), `WebHooks::get_status`, `PrinterSysStats::get_status` and `_disconnect`, the `GCodeTemplate` handle (`load_template_handle`, `run_gcode_from_command`), `TuningTower::is_active` (pinned), and the renumbering of two plan 3 shells that stay.
It retires 2 plan 2 shells (`heaters.cpp:99` `turn_off_all_heaters`, `statistics.cpp:22` `_disconnect`) and edits the one plan 2 line that pins the first (`test_io_heaters.cpp:61`); the other plan 2 pins of contract 3.8 (`test_misc_webhooks.cpp`, `test_io_tmc.cpp`) pin the shell helpers or other texts and stay (ST.4, ST.7 re-grep).
A-set = everything: the track merges once, at milestone A; no second merge, no hand-off to wait for except `run` (ST.8 needs `run`'s `GCodeDispatch::process_commands` of contract 4.4 and the real `_handle_disconnect` of RU.3, brought into `s4-sta` by the controller as a sync of `stage2-core` after `run`'s A-set is merged, which is the first A-set merge: contract 2.2, Changes 69; ST.1-ST.7 need nothing). It hands over, at HO-A: `heaters` and `system_stats` and `webhooks` bodies (the S writer walks them), `Heater::get_status` and `can_extrude` (mve's `extruder` status, G5), `Heater::set_temp`, the template handle (hom's `ProbeEndstopWrapper` templates), `TuningTower::is_active` (msh's `exclude_object`).
The four `units/*.h` headers and `webhooks_obj.h` of contract 3.5 are landed by T0.7; `gcode_macro.cpp` changes only by ST.6's status shell. Gate that closes it: the `p4sta_` group (24 tests), `paths`, `old` and the G4 config-phase regression on the branch (the other G5 stages print their partial notes, 8.4); its integration verdicts are the controller's at HO-A and HO-B. **The controller can merge the A-set after ST.9.**

Track conventions (every task). Cluster jobs only (the owner's rule: every compile, test and reference run goes to the jogelab cluster over all capable nodes, never to the 2-core laptop); the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash` self-tests that compile nothing and text filters (`sed`, `awk`, `sort`, `wc`; write `command grep`, plain `grep` only inside run strings); never python (not even `python3 --version`), cmake, ninja, a compiler or a test executable. Run from `/home/joseph/klipper-esp32-full/wt-s4-sta`. Shorthands, written out literally: `JT` = `host/tools/jogelab-test.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000` (musl: every build and unit run); `JV` = `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000` (glibc, sees `/shared`: the whole-executable count of `kc_p1_tests`, whose two W1 replay tests read the reference through `/shared`); `UT <n> <filter>` = `JW JT --name s2-p4-sta-ut --target kc_p4_tests --run './kc_p4_tests <filter>'`; `UM <n>` = `JW JT --name s2-p4-sta-ut --target kc_p3_tests --run './kc_p3_tests | tail -n 1'` (the plan 2 regression: the line is `<k> passed, 0 failed, 0 skipped` with k the `kc_p3_tests` count of T0.1 in `docs/dev/kc-as-built-p4-base.md`); `KG <args>` = `GATE_PREFIX=s2-p4-sta- bash host/tools/kc_gate.sh --track p4 <args>`. Job names are `s2-p4-sta-<what>` (a measurement: `s2-p4-sta-meas-<what>`). A C++ run passes when its last line is `<k> passed, 0 failed, 0 skipped` with k the number of tests the step names (the registry filter is a SUBSTRING match, so every name holds `p4sta_` once, at position 0; exit 77 is a failure); a red run ends with a failed count above 0 and, for an unported body, the shell text `<Class.method>: plan 3` that the declaration rule of contract 4.11 throws. A Python run is never needed here (a Python unittest run would pass only with last line exactly `OK` and no skipped test). Run strings hold no single quote (inner quotes are double). Test files: `#include "../kctest.h"`, `#include "sta_testenv.h"`, `using namespace ph::kc;`, every helper in an anonymous namespace (contract 3.7); `KC_CHECK_EQ` binds its first argument with `auto&&`, so bind a returned vector to a local first. Rule 6 words never appear in a new file, comments included (write "real" for a Python float, never call a function whose name ends in the word time followed by an opening parenthesis except `print_time(`; no `dynamic_cast`: the ratchet counts it, a derived class is reached by `std::static_pointer_cast` from a handle the unit itself made). New C++ files start with `// SPDX-License-Identifier: GPL-3.0-only`; no personal name, LAN address or Wi-Fi name in any file (rule 7). A Klipper `printer.command_error` is thrown as `ph::kc::CommandError`; every handler returns `ph::gc::Step::done()` (D9, D21). `round(x, 2)` is `pynum::py_round(x, 2)` (`numerics_sites.txt` row `extras/heaters.py:144`, a G1 recorded site); `%.1f` is `std::snprintf` into a 256-byte buffer. Every commit step is preceded by `bash host/tools/kc_check_paths.sh` (text only; its last line must start `kc_check_paths: ok`). Commits: `git commit -m "kc: plan 3 ST.<n> <title>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed.

### Task ST.1: The sta fixture and `Heater::get_status`, `can_extrude`

**Files:**
- Create: `host/test/kc/p4/sta_testenv.h`, `host/test/kc/p4/test_sta_heater.cpp`
- Modify: `host/src/kc/io/heater.h`, `host/src/kc/io/heater.cpp` (the four `units/*.h` headers of contract 3.5 need no edit: T0.7 landed their declarations)

**Interfaces:**
- Consumes: contract 4.1 (`StatusVal`), 4.2, 4.11 (`Heater::get_status(double)` and `can_extrude() const`, non-pure with throwing defaults since T0.7), 7.3 (a provider reads only its own state; `round` computed at the call), 3.7; F7 3.1.1 row `extruder` (`temperature` 0.0, `target` 0.0, `power` 0.0: reals) and `REF/m01/s.jsonl` line 1; F2 0.17; `TestHostEnv`, `TestPrinter`, `TestRoot` and `load_text` of `p4_testenv.h` (T0.7); the plan 2 fixtures `host/test/kc/p3/test_io_util.h` and `test_misc_display.cpp` (copied, never included: contract 3.1).
- Produces: in `heater.h`, `HeaterUnit` members `target_temp_`, `smoothed_temp_`, `last_pwm_value_` (reals, 0.), `StatusVal get_status(double eventtime) override`, `bool can_extrude() const override` (the plan 2 non-virtual accessor now overrides), and `void set_smoothed_and_pwm(double smoothed_temp, double last_pwm_value)` (the two fields that plan 4's `temperature_callback` and `set_pwm` assign under the lock). In `sta_testenv.h` (anonymous namespace): `kStaMcu` (`[mcu]\nserial: /dev/example\n`), `kStaExtruder` (`kStaMcu` plus a `[extruder]` section: `heater_pin: PD7`, `sensor_type: EPCOS 100K B57560G104F`, `sensor_pin: PA1`, `control: pid`, `pid_Kp: 22.2`, `pid_Ki: 1.08`, `pid_Kd: 114`, `min_temp: 0`, `max_temp: 270`), `kStaBed` (`kStaExtruder` plus `[heater_bed]` with `heater_pin: PD8`, `sensor_pin: PA2`, the same sensor, control and `min_temp: 0`, `max_temp: 130`), `StaRig` (the body of `IoRig`, `test_io_util.h:179-240`, over `TestPrinter` and `load_text`, with the rows `register_mcu_factories`, `register_io_factories` and `FakeErrorMcu`, `FakeMacro`, `FakeStepperEnable`, `FakeForceMove`, their four factories and `add_doubles` of `test_io_util.h`, copied under `Sta` names; members `p()`, `sec(name)`, `root`, `mark()`, `since(mark)`), `sta_heater(StaRig&, section, gcode_id)` (loads `HeatersUnit` with `load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon)`, calls `setup_heater(r.sec(section), gcode_id)`, returns `std::static_pointer_cast<HeaterUnit>`), `sta_what(fn)` (the `thrown` helper of `test_misc_webhooks.cpp:28-37`: `<ConfigError|CommandError|NotPortedError|other>|<what>`, `""` when none), `StaMisc` (a `TestPrinter` with the rows `register_misc_factories` and a `gcode_move` row of the `FakeGCodeMove` of `test_misc_display.cpp:19-31`, plus its `TestRoot` as member `root`; constructor `StaMisc(const std::string& printer_cfg_text)`, `p()` is `*printer`, `e_rows()` is `TestPrinter::e_rows()` (the E rows with their `{"i":<n>,` prefix), `load(section)` is `load_object(root.cfg, section, Printer::OnMissing::ReturnNull, "Printer._read_config")`). 3 tests.

- [ ] **Step 1: Write the failing tests** in `test_sta_heater.cpp` (includes `../../../src/kc/io/heater.h` and `heaters.h`):
```cpp
KC_TEST(p4sta_heater_status_keys_and_kinds) {   // heaters.py:139-145; REF/m01 S#0 (F7 3.1.1): temperature, target, power, three reals 0.0 (never ints)
  StaRig r(kStaExtruder); auto h = sta_heater(r, "extruder", "T0"); Heater& base = *h; StatusVal s = base.get_status(0.0);   // through the interface class
  const std::vector<std::string> want = {"temperature", "target", "power"}; KC_CHECK_EQ(s.entries().size(), want.size());
  for (size_t i = 0; i < want.size() && i < s.entries().size(); i++) { KC_CHECK_EQ(s.entries()[i].first, want[i]); CHECK(s.entries()[i].second.kind() == StatusVal::Kind::Float); KC_CHECK_BITS_EQ(s.entries()[i].second.as_real(), 0.0); } }
KC_TEST(p4sta_heater_status_rounds_only_the_temperature) {   // :144 round(smoothed_temp, 2): CPython rounds the exact binary value and ties to even
  StaRig r(kStaExtruder); auto h = sta_heater(r, "extruder", "T0"); struct C { double smoothed; double want; };
  for (C c : {C{2.675, 2.67}, C{0.125, 0.12}, C{215.126, 215.13}}) { h->set_smoothed_and_pwm(c.smoothed, 0.123456); StatusVal s = h->get_status(0.0);   // 2.675 is 2.67499999999999982...; 0.125 is an exact tie
    KC_CHECK_BITS_EQ(s.find("temperature")->as_real(), c.want); KC_CHECK_BITS_EQ(s.find("power")->as_real(), 0.123456); KC_CHECK_BITS_EQ(s.find("target")->as_real(), 0.0); } }
KC_TEST(p4sta_heater_can_extrude_true_in_file_mode) {   // :34-36 `min_extrude_temp <= 0. or is_fileoutput`; kc runs only on a file, min_extrude_temp stays 170.
  StaRig r(kStaExtruder); auto h = sta_heater(r, "extruder", "T0"); Heater& base = *h; CHECK(base.can_extrude()); KC_CHECK_BITS_EQ(h->min_extrude_temp(), 170.0); }
```
- [ ] **Step 2: Run.** `UT 1 p4sta_heater` fails to compile (`no member named set_smoothed_and_pwm in HeaterUnit`).
- [ ] **Step 3: Implement** the three members and the three functions in `heater.h` and `heater.cpp` (`#include <ph/kc/status.h>`, `#include <ph/kc/pynum.h>`): `get_status` builds the Dict `temperature` = `StatusVal::real(pynum::py_round(smoothed_temp_, 2))`, `target` = `real(target_temp_)`, `power` = `real(last_pwm_value_)`; `can_extrude` keeps its body. The fixture is written first, from the copies named above.
- [ ] **Step 4: Run.** `UT 2 p4sta_heater` ends `3 passed, 0 failed, 0 skipped`; `UM 1` prints the T0.1 count.
- [ ] **Step 5: Commit**, subject "kc: plan 3 ST.1 sta fixture, Heater status and can_extrude".

### Task ST.2: `Heater::set_temp`, `PrinterHeaters::turn_off_all_heaters` and the restart handler

**Files:**
- Create: `host/test/kc/p4/test_sta_heaters.cpp`
- Modify: `host/src/kc/io/heater.h`, `host/src/kc/io/heater.cpp`, `host/src/kc/io/heaters.h`, `host/src/kc/io/heaters.cpp`, `host/test/kc/p3/test_io_heaters.cpp` (line 61 only)

**Interfaces:**
- Consumes: contract 4.11 (`Heater::set_temp(double)`, `PrinterHeaters::turn_off_all_heaters(double print_time = 0.)`, the `HeatersUnit` override of T0.7), D9, D10 (the heater side stays plan 4), 7.1 (retires `heaters.cpp:99`); F7 3.11 b (the EOF tail's handler list `[PrinterStepperEnable._handle_request_restart, PrinterHeaters.turn_off_all_heaters]`, `REF/m01/e.jsonl` row 209: the `send_event` row that `EventBus::send` writes, no row from the handler itself, no message on bare1); ST.1's `sta_heater`, `kStaBed`.
- Produces: `void HeaterUnit::set_temp(double degrees) override` (`:104-110`: `degrees != 0.` and outside `[min_temp, max_temp]` throws `ph::kc::CommandError("Requested temperature (%.1f) out of range (%.1f:%.1f)")`, else `target_temp_ = degrees`), `void HeatersUnit::turn_off_all_heaters(double print_time = 0.) override` (`:310-312`: `set_temp(0.)` of every heater of `heaters_` in insertion order; the argument is unused), the `gcode:request_restart` handler of the constructor calls it (it replaces T0.7's shell body, which still throws `PrinterHeaters.turn_off_all_heaters: plan 4`). 4 tests; observed at G5 by every scenario's EOF tail.

- [ ] **Step 1: Write the failing tests** (`StaRig r(kStaBed)`; `auto e = sta_heater(r, "extruder", "T0")`, `auto b = sta_heater(r, "heater_bed", "B")` share one `HeatersUnit`, found by `r.p().lookup_as<HeatersUnit>("heaters")`):
```cpp
KC_TEST(p4sta_heaters_set_temp_stores_the_target) {   // :104-110: `degrees and (...)`, so 0 skips the range check; the bound itself is allowed
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0"); for (double d : {210.0, 270.0, 0.0}) { e->set_temp(d); KC_CHECK_BITS_EQ(e->get_status(0.0).find("target")->as_real(), d); } }
KC_TEST(p4sta_heaters_set_temp_range_error_text) {   // :105-108; %.1f shows 270.04 as 270.0; the failed call leaves the target alone
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0"); e->set_temp(100.0);
  KC_CHECK_EQ(sta_what([&] { e->set_temp(300.0); }), std::string("CommandError|Requested temperature (300.0) out of range (0.0:270.0)"));
  KC_CHECK_EQ(sta_what([&] { e->set_temp(-0.5); }), std::string("CommandError|Requested temperature (-0.5) out of range (0.0:270.0)"));
  KC_CHECK_EQ(sta_what([&] { e->set_temp(270.04); }), std::string("CommandError|Requested temperature (270.0) out of range (0.0:270.0)")); KC_CHECK_BITS_EQ(e->get_status(0.0).find("target")->as_real(), 100.0); }
KC_TEST(p4sta_heaters_turn_off_all_zeroes_every_target) {   // :310-312; the print_time argument is ignored; called through the interface class
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0"); auto b = sta_heater(r, "heater_bed", "B"); e->set_temp(200.0); b->set_temp(60.0);
  PrinterHeaters& base = *r.p().lookup_as<HeatersUnit>("heaters"); base.turn_off_all_heaters(12.5);
  KC_CHECK_BITS_EQ(e->get_status(0.0).find("target")->as_real(), 0.0); KC_CHECK_BITS_EQ(b->get_status(0.0).find("target")->as_real(), 0.0); base.turn_off_all_heaters(); }   // the default argument compiles and does not throw
KC_TEST(p4sta_heaters_request_restart_event_turns_heaters_off) {   // :243-245: the handler of gcode:request_restart (REF/m01 E row 209)
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0"); e->set_temp(215.0); EventArgs a; a.values.push_back(Value(12.5)); size_t m = r.mark();
  r.p().send_event("gcode:request_restart", a); KC_CHECK_BITS_EQ(e->get_status(0.0).find("target")->as_real(), 0.0); auto rows = r.since(m); KC_CHECK_EQ(rows.size(), (size_t)1); if (!rows.empty()) CHECK(rows[0].find("\"ev\":\"send_event\"") != std::string::npos && rows[0].find("PrinterHeaters.turn_off_all_heaters") != std::string::npos); }   // the handler writes no row of its own; the one row is the send_event row (REF/m01 e.jsonl row 209)
```
- [ ] **Step 2: Run.** `UT 1 p4sta_heaters` ends with 4 failed and the text `Heater.set_temp: plan 3` (each test stops at its first `set_temp`; once that is implemented the last two would stop at `PrinterHeaters.turn_off_all_heaters: plan 4`).
- [ ] **Step 3: Implement** in `heater.cpp` and `heaters.cpp`: the two bodies above (`std::snprintf` for the text), the handler `[this](const EventArgs&) { turn_off_all_heaters(); }`. In `test_io_heaters.cpp` replace only line 61 (the `turn_off_all_heaters: plan 4` pin of `io_heaters_ready_and_shells`) by `h->turn_off_all_heaters();` with no expectation of a throw; lines 60 and 62 stay (re-grep first: `command grep -n "NotPortedError" host/test/kc/p3/test_io_heaters.cpp` lists 60-62).
- [ ] **Step 4: Run.** `UT 2 p4sta_heaters` ends `4 passed, 0 failed, 0 skipped`; `UM 1` prints the T0.1 count.
- [ ] **Step 5: Commit**, subject "kc: plan 3 ST.2 set_temp and turn_off_all_heaters".

### Task ST.3: `PrinterHeaters::get_status`

**Files:**
- Modify: `host/test/kc/p4/test_sta_heaters.cpp`, `host/src/kc/io/heaters.h`, `host/src/kc/io/heaters.cpp`

**Interfaces:**
- Consumes: contract 4.2 (object `heaters`, sta, HO-A), 7.3; F7 3.1.1 row `heaters` (`available_heaters` `["extruder"]`, `available_sensors` `["extruder"]`, `available_monitors` `[]`; `REF/m01/s.jsonl` line 1; K/extras/heaters.py:306-309).
- Produces: `StatusVal HeatersUnit::get_status(double eventtime) override` (a Dict of three Lists of Str, from `available_heaters_`, `available_sensors_`, `available_monitors_`, in that key order). 3 tests.

- [ ] **Step 1: Write the failing tests** (appended to `test_sta_heaters.cpp`):
```cpp
KC_TEST(p4sta_heaters_status_empty_lists_in_key_order) {   // REF/m01: available_monitors is [], a List, not None
  StaRig r(kStaBed); auto hs = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); StatusVal s = hs->get_status(0.0);
  const std::vector<std::string> want = {"available_heaters", "available_sensors", "available_monitors"}; KC_CHECK_EQ(s.entries().size(), want.size());
  for (size_t i = 0; i < want.size() && i < s.entries().size(); i++) { KC_CHECK_EQ(s.entries()[i].first, want[i]); CHECK(s.entries()[i].second.kind() == StatusVal::Kind::List); KC_CHECK_EQ(s.entries()[i].second.items().size(), (size_t)0); } }
KC_TEST(p4sta_heaters_status_lists_hold_section_names_in_registration_order) {   // setup_heater appends the section name to heaters and sensors (:268-278, 294-303); register_monitor to monitors (:304)
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0"); auto b = sta_heater(r, "heater_bed", "B"); auto hs = r.p().lookup_as<HeatersUnit>("heaters"); hs->register_monitor(r.sec("heater_bed"));
  StatusVal s = hs->get_status(0.0); auto names = [&](const char* k) { std::vector<std::string> v; for (const StatusVal& x : s.find(k)->items()) { CHECK(x.kind() == StatusVal::Kind::Str); v.push_back(x.as_str()); } return v; };
  KC_CHECK_EQ(names("available_heaters"), (std::vector<std::string>{"extruder", "heater_bed"})); KC_CHECK_EQ(names("available_sensors"), (std::vector<std::string>{"extruder", "heater_bed"})); KC_CHECK_EQ(names("available_monitors"), (std::vector<std::string>{"heater_bed"})); }
KC_TEST(p4sta_heaters_status_through_the_registry_object) {   // the S writer's route (contract 4.3): ModuleRegistry::get("heaters")->get_status
  StaRig r(kStaBed); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); sta_heater(r, "extruder", "T0"); ModulePtr m = r.p().registry().get("heaters"); CHECK(m && m->has_get_status());
  if (m) KC_CHECK_EQ(m->get_status(0.0).find("available_heaters")->items().size(), (size_t)1); }
```
- [ ] **Step 2: Run.** `UT 1 p4sta_heaters_status` ends 3 failed with `PrinterHeaters.get_status: plan 3`.
- [ ] **Step 3: Implement** `HeatersUnit::get_status` in `heaters.cpp` (declare it in `heaters.h` beside `has_get_status`): one Dict, three `StatusVal::list()` filled by `push(StatusVal::str(name))`.
- [ ] **Step 4: Run.** `UT 2 p4sta_heaters` ends `7 passed, 0 failed, 0 skipped` (ST.2's 4 plus these 3).
- [ ] **Step 5: Commit**, subject "kc: plan 3 ST.3 PrinterHeaters status".

### Task ST.4: `WebHooks::get_status`

**Files:**
- Create: `host/test/kc/p4/test_sta_webhooks.cpp`
- Modify: `host/src/kc/misc/webhooks_obj.h`, `host/src/kc/misc/webhooks.cpp`

**Interfaces:**
- Consumes: contract 4.2 (object `webhooks`, sta, HO-A), 7.3; F7 3.1.1 row `webhooks` (`state` the category `ready`, `state_message` `Printer is ready`; both change after a shutdown); `Printer::get_state_message()` (text, category), `set_state`, `invoke_shutdown`, `kMessageStartup`, `kMessageReady` (printer.h); `StaMisc` of ST.1. Re-grep of the retired pins: `command grep -n "NotPortedError" host/test/kc/p3/test_misc_webhooks.cpp` lists lines that pin `shell_*` helpers only (35, 74-77): none changes.
- Produces: `WebHooksObj(Printer& printer)` (the constructor takes the printer; `webhooks_add_early` passes it), `StatusVal get_status(double eventtime) override` (Dict `state` = the category Str, then `state_message` = the text Str: Python unpacks `state_message, state = get_state_message()`). 2 tests.

- [ ] **Step 1: Write the failing tests:**
```cpp
KC_TEST(p4sta_webhooks_status_ready_and_startup) {   // webhooks.py:392-394; F7 3.1.1: {state: ready, state_message: Printer is ready}
  StaMisc t("[printer]\n"); auto wh = t.p().lookup_as<WebHooks>("webhooks"); CHECK(wh != nullptr); if (!wh) return; StatusVal s = wh->get_status(0.0);
  KC_CHECK_EQ(s.entries()[0].first, std::string("state")); KC_CHECK_EQ(s.entries()[0].second.as_str(), std::string("startup")); KC_CHECK_EQ(s.entries()[1].first, std::string("state_message")); KC_CHECK_EQ(s.entries()[1].second.as_str(), std::string(Printer::kMessageStartup));
  t.p().set_state(Printer::kMessageReady); StatusVal r = wh->get_status(1.0); KC_CHECK_EQ(r.find("state")->as_str(), std::string("ready")); KC_CHECK_EQ(r.find("state_message")->as_str(), std::string("Printer is ready")); }
KC_TEST(p4sta_webhooks_status_after_shutdown) {   // klippy.py:45-54: category shutdown, the text is the shutdown message
  StaMisc t("[printer]\n"); auto wh = t.p().lookup_as<WebHooks>("webhooks"); if (!wh) return; t.p().set_state(Printer::kMessageReady); t.p().invoke_shutdown("boom");
  StatusVal s = wh->get_status(0.0); KC_CHECK_EQ(s.find("state")->as_str(), std::string("shutdown")); KC_CHECK_EQ(s.find("state_message")->as_str(), std::string("boom")); KC_CHECK_EQ(s.entries().size(), (size_t)2); }
```
- [ ] **Step 2: Run.** `UT 1 p4sta_webhooks` ends 2 failed with `WebHooks.get_status: plan 3`.
- [ ] **Step 3: Implement**: store `Printer& printer_` in `WebHooksObj` (`webhooks_obj.h`), change the constructor and the `make_shared` of `webhooks_add_early`, and add `get_status` (`auto sm = printer_.get_state_message();` Dict `state` = `str(sm.second)`, `state_message` = `str(sm.first)`).
- [ ] **Step 4: Run.** `UT 2 p4sta_webhooks` ends `2 passed, 0 failed, 0 skipped`; `UM 1` prints the T0.1 count (the seeded-path tests of plan 2 stay green).
- [ ] **Step 5: Commit**, subject "kc: plan 3 ST.4 WebHooks status".

### Task ST.5: `PrinterSysStats` status and `_disconnect`

**Files:**
- Create: `host/test/kc/p4/test_sta_sysstats.cpp`
- Modify: `host/src/kc/misc/statistics.cpp`

**Interfaces:**
- Consumes: contract 4.2 (object `system_stats`, sta, HO-A), 7.1 (retires `statistics.cpp:22`), 7.3 (the three constants, `memavail` an Int); F7 3.1.1 row `system_stats` (`sysload` 0.0, `cputime` 0.0, `memavail` 0 **int**) and 3.11 e (`_disconnect` closes the meminfo file, no visible effect; `REF/m01/e.jsonl` row 214); `HostEnv::read_proc_meminfo` (false = cannot open); `lbl::PrinterSysStatsDisconnect` stays; `StaMisc`.
- Produces: `StatusVal PrinterSysStats::get_status(double) override` (Dict `sysload` real 0., `cputime` real 0., `memavail` `StatusVal::integer(0)`: file mode never runs `stats()`, so the three never change) and the real handler of `klippy:disconnect` (a member `mem_file_open_`, set from the return of `read_proc_meminfo` in the constructor and cleared by `_disconnect`, idempotent). The class stays in the anonymous namespace of `statistics.cpp`. 1 test here; the two `klippy:disconnect` tests of this group are written in ST.8 (the plan 2 `GCodeDispatch._handle_disconnect` shell is registered before the statistics handler on the same event and throws until `run`'s body is synced in, so `send_event("klippy:disconnect")` cannot reach `_disconnect` before then).

- [ ] **Step 1: Write the failing test** (its body starts with `StaMisc t("[printer]\n[statistics]\n"); t.load("statistics"); ModulePtr o = t.p().lookup_object("system_stats"); CHECK(o != nullptr); if (!o) return;`):
```cpp
KC_TEST(p4sta_sysstats_status_constants_and_kinds) {   // statistics.py:47-50; the split between a real 0.0 and an int 0 is compared (F7 3.1.1)
  StatusVal s = o->get_status(0.0); const std::vector<std::string> want = {"sysload", "cputime", "memavail"}; KC_CHECK_EQ(s.entries().size(), want.size());
  for (size_t i = 0; i < want.size(); i++) KC_CHECK_EQ(s.entries()[i].first, want[i]);
  CHECK(s.find("sysload")->kind() == StatusVal::Kind::Float); CHECK(s.find("cputime")->kind() == StatusVal::Kind::Float); CHECK(s.find("memavail")->kind() == StatusVal::Kind::Int);
  KC_CHECK_BITS_EQ(s.find("sysload")->as_real(), 0.0); KC_CHECK_BITS_EQ(s.find("cputime")->as_real(), 0.0); KC_CHECK_EQ(s.find("memavail")->as_int(), (int64_t)0); }
```
- [ ] **Step 2: Run.** `UT 1 p4sta_sysstats` ends `0 passed, 1 failed, 0 skipped` with the text `PrinterSysStats.get_status: plan 3`.
- [ ] **Step 3: Implement** in `statistics.cpp`: the member, the `get_status` body, and replace `shell_event("PrinterSysStats._disconnect", 4)` by a lambda that clears the member (the `shell.h` include stays: `PrinterStats` still uses `shell_timer`). The handler is written here and first observed by ST.8's two tests.
- [ ] **Step 4: Run.** `UT 2 p4sta_sysstats` ends `1 passed, 0 failed, 0 skipped`; `UM 1` prints the T0.1 count (`misc_sysstats_statistics_construction_rows` pins only the registration row).
- [ ] **Step 5: Commit**, subject "kc: plan 3 ST.5 system_stats status and _disconnect".

### Task ST.6: The `GCodeTemplate` handle and the `GCodeMacro` status shell

**Files:**
- Create: `host/test/kc/p4/test_sta_template.cpp`
- Modify: `host/src/kc/misc/gcode_macro_obj.h`, `host/src/kc/misc/gcode_macro_module.cpp`, `host/src/kc/misc/gcode_macro.cpp`

**Interfaces:**
- Consumes: contract 4.11 (`GCodeTemplate` with pure `text()` and `run_gcode_from_command()`; `PrinterGCodeMacro::load_template_handle(Config&, option, default_text)`, non-pure with a WORKING default since T0.7 (`return std::make_shared<TextTemplate>(load_template(config, option, default_text));` with the small inline `TextTemplate : GCodeTemplate` of `units/gcode_macro.h`, whose `text()` returns the text and whose `run_gcode_from_command()` throws `NotPortedError("GCodeTemplate.run_gcode_from_command", 4)` for a non-empty text: the one exception to the declaration rule, so that plan 2's `FakeMacro` keeps working); "`load_template` stays and calls this"), D10 (a non-empty template is plan 4), 7.2; F3 0.5 (the empty `activate_gcode` and `deactivate_gcode` templates run one counted empty line each; hom's wrapper consumes the handle); `K/extras/gcode_macro.py` 62-96; `StaMisc`.
- Produces: in `gcode_macro_obj.h` the private class `GCodeTemplateObj : GCodeTemplate` (members `Printer&`, the text; `text()`; `run_gcode_from_command()` throws `NotPortedError("GCodeTemplate.run_gcode_from_command", 4)` for every text in this task, ST.8 adds the empty branch), `PrinterGCodeMacroObj::load_template_handle` override (the same `config.get` reads and the same `cache_.get` compile and `ConfigError` text as the plan 2 body, which moves here), `load_template` overridden as well, rewritten as `return load_template_handle(config, option, default_text)->text();` (the real class overrides BOTH functions, so there is no loop: the T0.7 default of `load_template_handle` calls the pure `load_template`, and this override of `load_template_handle` does not call back), and `GCodeMacroObj::get_status` as a shell `NotPortedError("GCodeMacro.get_status", 4)` (the module default says plan 3; the macro variables are plan 4's macro store). 5 tests.

- [ ] **Step 1: Write the failing tests** (every body starts with `StaMisc t("[printer]\n[probe_like]\nactivate_gcode: G90\n[gcode_macro M1]\ngcode:\n  G90\n"); auto gm = t.p().load_as<PrinterGCodeMacro>(t.root.cfg, "gcode_macro", ph::kc::lbl::Anon); Config c = t.root.cfg.getsection("probe_like");`; ST.8's test uses the same preface):
```cpp
KC_TEST(p4sta_template_handle_text_and_default) {   // gcode_macro.py:90-96: a default of "" is not None, so a missing option reads ""
  auto a = gm->load_template_handle(c, "activate_gcode", std::string("")); KC_CHECK_EQ(a->text(), std::string("G90")); auto d = gm->load_template_handle(c, "deactivate_gcode", std::string("")); KC_CHECK_EQ(d->text(), std::string("")); }
KC_TEST(p4sta_template_load_template_returns_the_handle_text) { KC_CHECK_EQ(gm->load_template(c, "activate_gcode"), std::string("G90")); KC_CHECK_EQ(gm->load_template(c, "deactivate_gcode", std::string("")), std::string("")); }
KC_TEST(p4sta_template_missing_option_error_is_unchanged) { KC_CHECK_EQ(sta_what([&] { gm->load_template_handle(c, "deactivate_gcode"); }), std::string("ConfigError|Option 'deactivate_gcode' in section 'probe_like' must be specified")); }
KC_TEST(p4sta_template_nonempty_run_names_plan4) { auto a = gm->load_template_handle(c, "activate_gcode", std::string("")); KC_CHECK_EQ(sta_what([&] { a->run_gcode_from_command(); }), std::string("NotPortedError|GCodeTemplate.run_gcode_from_command: plan 4")); }
KC_TEST(p4sta_template_macro_object_status_names_plan4) { ModulePtr m = t.load("gcode_macro M1"); CHECK(m != nullptr && m->has_get_status()); if (m) KC_CHECK_EQ(sta_what([&] { m->get_status(0.0); }), std::string("NotPortedError|GCodeMacro.get_status: plan 4")); }
```
(the missing-option text is the one `test_core_config.cpp:28` pins for `Config::getint`; `get` raises the same text.)
- [ ] **Step 2: Run.** `UT 1 p4sta_template` ends `4 passed, 1 failed, 0 skipped`: the first four tests pin what the T0.7 default `TextTemplate` handle already does (the text and default, the plan 2 `load_template` result, the `ConfigError` text, the plan 4 throw of a non-empty run), so they are green on arrival and must stay green when ST.6 replaces the handle by `GCodeTemplateObj`; the last fails with `GCodeMacro.get_status: plan 3`.
- [ ] **Step 3: Implement** as listed in Produces; `GCodeTemplateObj` reaches the dispatcher by `printer_.gcode()`.
- [ ] **Step 4: Run.** `UT 2 p4sta_template` ends `5 passed, 0 failed, 0 skipped`; `UM 1` prints the T0.1 count (`misc_macro_*` pin `load_template`'s text and error unchanged).
- [ ] **Step 5: Commit**, subject "kc: plan 3 ST.6 GCodeTemplate handle and GCodeMacro status shell".

### Task ST.7: `TuningTower::is_active` and the two renumbered shells

**Files:**
- Create: `host/test/kc/p4/test_sta_shells.cpp`
- Modify: `host/src/kc/misc/tuning_tower.cpp`, `host/src/kc/io/tmc2209.cpp`, `host/src/kc/stubs/screws_tilt_adjust.cpp`, `host/test/kc/p4/sta_testenv.h` (the constant `kStaTmc`)

**Interfaces:**
- Consumes: contract 4.11 (`TuningTower : Module`, `kLabel`, pure `is_active() const`; T0.7 renamed the plan 2 class `TuningTowerObj` and made `is_active()` return false), 7.1 and Q2 (the owner of a retired-or-renumbered shell changes the plan number in the commit that touches the neighbouring code: `TMCVirtualPinHelper.setup_pin` at `tmc2209.cpp:27` and `ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE` at `screws_tilt_adjust.cpp:38` go from 3 to 4), 3.8 (`test_io_tmc.cpp`: re-grep `command grep -n "plan 3\|, 3)" host/test/kc/p3/test_io_tmc.cpp host/test/kc/p3/test_misc_stubs.cpp`: no line pins either text, so no plan 2 test is edited); `K/extras/tuning_tower.py:102-103`; `StaRig`, `StaMisc`; the config text of `kTmc` in `host/test/kc/p3/test_io_tmc.cpp:25-29` with `diag_pin: PA0` added to its `[tmc2209 stepper_x]` section (copied as `kStaTmc` into `sta_testenv.h`) and the `[screws_tilt_adjust]` text of `test_misc_stubs.cpp:253`.
- Produces: `TuningTowerObj` keeps a private `bool active_ = false` that `is_active()` returns (plan 4's `TUNING_TOWER` sets it with the move transform), and the two plan numbers become 4. 3 tests. Observed at G7 by `p12` (`exclude_object` asks `is_active`).

- [ ] **Step 1: Write the failing tests.** First add `kStaTmc` (the text named in Consumes) to the anonymous namespace of `sta_testenv.h`, the one edit that ST.7 makes to the file ST.1 created; then:
```cpp
KC_TEST(p4sta_shells_tuning_tower_is_active_false) {   // tuning_tower.py:102-103 `normal_transform is not None`; false until TUNING_TOWER runs (plan 4)
  StaMisc t("[printer]\n[tuning_tower]\n"); auto tt = t.p().load_as<TuningTower>(t.root.cfg, "tuning_tower", ph::kc::lbl::Anon); CHECK(tt != nullptr); if (!tt) return;
  KC_CHECK_EQ(std::string(tt->class_label()), std::string("TuningTower")); CHECK(!tt->is_active()); CHECK(!tt->has_get_status()); }
KC_TEST(p4sta_shells_tmc_virtual_pin_names_plan4) {   // tmc.py:489-495: the checks pass (diag_pin present), the homing machinery is plan 4
  StaRig r(kStaTmc); r.p().load_object(*r.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(sta_what([&] { r.p().pins().setup_pin("endstop", "tmc2209_stepper_x:virtual_endstop"); }), std::string("NotPortedError|TMCVirtualPinHelper.setup_pin: plan 4")); }
KC_TEST(p4sta_shells_screws_tilt_command_names_plan4) {   // screws_tilt_adjust.py:46-48 needs the probe helper session (plan 4)
  const std::string cfg = "[screws_tilt_adjust]\nscrew1: 10,20\nscrew2: 30,40\nscrew3: 50,60\nscrew_thread: CCW-M4\nhorizontal_move_z: 10\nspeed: 200\n"; StaMisc t(cfg); t.load("screws_tilt_adjust");
  t.p().gcode().registry().set_ready(true); const ph::gc::Entry* e = t.p().gcode().registry().find("SCREWS_TILT_CALCULATE"); CHECK(e != nullptr); if (!e) return;
  ph::gc::GCodeCommand g("SCREWS_TILT_CALCULATE", "SCREWS_TILT_CALCULATE", {}, false, {}); KC_CHECK_EQ(sta_what([&] { e->fn(g); }), std::string("NotPortedError|ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE: plan 4")); }
```
- [ ] **Step 2: Run.** `UT 1 p4sta_shells` ends `1 passed, 2 failed, 0 skipped`: the first test passes at once (T0.7 landed `is_active() { return false; }`, so it is a pin), the other two fail with the texts ending `: plan 3`.
- [ ] **Step 3: Implement**: in `tuning_tower.cpp` the member `active_` and `bool is_active() const override { return active_; }`; in `tmc2209.cpp:27` and `screws_tilt_adjust.cpp:38` the literal `3` of the `NotPortedError`/`shell_handler` call becomes `4` (no other `3` of those files changes: `lookup_tmc_uart_bitbang(config, 3)` is an oid argument).
- [ ] **Step 4: Run.** `UT 2 p4sta_shells` ends `3 passed, 0 failed, 0 skipped`; `UM 1` prints the T0.1 count.
- [ ] **Step 5: Commit**, subject "kc: plan 3 ST.7 TuningTower is_active, TMC and screws shells renumbered".

### Task ST.8: The empty template runs one counted line and the two `klippy:disconnect` tests of `system_stats` (needs `run`)

**Files:**
- Modify: `host/test/kc/p4/test_sta_template.cpp`, `host/test/kc/p4/test_sta_sysstats.cpp`, `host/src/kc/misc/gcode_macro_obj.h`, `host/src/kc/misc/gcode_macro_module.cpp`

**Interfaces:**
- Consumes: contract 4.4 (`GCodeDispatch::run_script_from_command(const std::string&)` = `process_commands(split(script), false)`; `begin_line` counts every line, an empty line included: `Recorders::gline++`), 4.11 (the empty template renders to "" and runs ONE counted empty line; any other text stays plan 4), D20; F3 0.5. **Needs `run`'s task that implements `process_commands` and `begin_line` (`run`'s A-set merged into `stage2-core` first, then `stage2-core` synced into `s4-sta` by the controller, Changes 69); before that sync this task waits.** The two sysstats tests also need run's real `GCodeDispatch._handle_disconnect` (RU.3), which the same sync delivers: until then the plan 2 shell registered before the statistics handler throws `NotPortedError` and `EventBus::send` has no try, so the chain stops before `PrinterSysStats._disconnect`.
- Produces: the empty branch of `GCodeTemplateObj::run_gcode_from_command` (`if (text_.empty()) { printer_.gcode().run_script_from_command(std::string()); return; }`, else the plan 4 shell of ST.6). 3 tests (1 template, 2 sysstats).

- [ ] **Step 1: Write the failing test and the two sysstats tests.** The template test is appended to `test_sta_template.cpp` (fixture of ST.6); its first statement makes the library runtime ready, because `StaMisc` is a config-mode printer that never receives `klippy:ready` and the library's `cmd_default` throws the state message for an empty line before it reaches the empty-command test while not ready (`runtime.cpp` `cmd_default`, the order of `gcode.py` `cmd_default`):
```cpp
KC_TEST(p4sta_template_empty_run_is_one_counted_line) {   // probe.py:524-537 with the default empty template: run_script_from_command("") is one line that goes through cmd_default and counts (F3 0.5)
  t.p().gcode().runtime().set_ready();   // cmd_default of the library answers an empty line only when ready (gcode.py cmd_default order)
  auto d = gm->load_template_handle(c, "deactivate_gcode", std::string("")); const int64_t g0 = t.p().recorders().gline; d->run_gcode_from_command();
  KC_CHECK_EQ(t.p().recorders().gline, g0 + 1); d->run_gcode_from_command(); KC_CHECK_EQ(t.p().recorders().gline, g0 + 2); }
```
The two `klippy:disconnect` tests are appended to `test_sta_sysstats.cpp` (each body starts with the preface of ST.5: `StaMisc t("[printer]\n[statistics]\n"); t.load("statistics"); ModulePtr o = t.p().lookup_object("system_stats"); CHECK(o != nullptr); if (!o) return;`):
```cpp
KC_TEST(p4sta_sysstats_disconnect_handler_returns) {   // statistics.py:20-23: closing a closed file is a no-op, so the event may be sent twice; the test pins that the handler is registered under its owner label and that the second call raises nothing
  KC_CHECK_EQ(sta_what([&] { t.p().send_event("klippy:disconnect"); t.p().send_event("klippy:disconnect"); }), std::string()); auto rows = t.e_rows(); CHECK(!rows.empty() && rows.back().find("PrinterSysStats._disconnect") != std::string::npos); }
KC_TEST(p4sta_sysstats_status_survives_disconnect) {   // a status call after the event still answers (the closed file only matters to stats(), which file mode never runs)
  t.p().send_event("klippy:disconnect"); KC_CHECK_EQ(o->get_status(2.0).find("memavail")->as_int(), (int64_t)0); }
```
- [ ] **Step 2: Run.** `UT 1 p4sta_template_empty` ends `0 passed, 1 failed, 0 skipped` with the text `GCodeTemplate.run_gcode_from_command: plan 4`. `UT 2 p4sta_sysstats` ends `3 passed, 0 failed, 0 skipped` at once (the two new tests characterize ST.5's handler plus run's `_handle_disconnect`; a red result is a defect of those, to be reported to the controller; in a tree without the sync they end `2 failed` with `GCodeDispatch._handle_disconnect: plan 4`).
- [ ] **Step 3: Implement** the empty branch above (`gcode_macro_obj.h` holds the class, `gcode_macro_module.cpp` the body).
- [ ] **Step 4: Run.** `UT 3 p4sta_template` ends `6 passed, 0 failed, 0 skipped` (the 5 of ST.6 plus this one) and `UT 4 p4sta_sysstats` ends `3 passed, 0 failed, 0 skipped` (ST.5's one plus these two); the group total is 24 with these tests.
- [ ] **Step 5: Commit**, subject "kc: plan 3 ST.8 the empty template runs one counted line, sysstats disconnect tests".

### Task ST.9: Merge-readiness check and the as-built note (A-set complete: the controller may merge after this task)

**Files:**
- Create: `docs/dev/kc-as-built-p4-sta.md`

**Interfaces:**
- Consumes: contract 2.1 (last paragraph), 8.4, 10.2; T0.1's baseline counts in `docs/dev/kc-as-built-p4-base.md`.
- Produces: the note; the verdict lines below.

- [ ] **Step 1: The units.** `JW JT --name s2-p4-sta-final --target kc_t0_tests --target kc_p2_tests --target kc_p3_tests --target kc_p4_tests --run 'for e in kc_t0_tests kc_p2_tests kc_p3_tests kc_p4_tests; do echo "== $e"; ./$e | tail -n 1; done; ./kc_p4_tests p4sta_ | tail -n 1; ./kc_p4_tests --list | grep -c ^p4sta_; ./kc_p4_tests --list | grep -vc ^p4sta_'`: the three counts equal T0.1's (`6`, `67` and `337` passed, 0 failed, 0 skipped); `kc_p4_tests` ends `<24 + t> passed, 0 failed, 0 skipped` with t the last number printed (the listed names that are not this track's: the two `p4t0_` names and the `p4run_` tests that the sync of `stage2-core` put in the branch); the `p4sta_` filter prints `24 passed, 0 failed, 0 skipped` and the list count is `24` (3 heater, 7 heaters, 2 webhooks, 3 sysstats, 6 template, 3 shells). Then `JV JT --name s2-p4-sta-ut --target kc_p1_tests --run './kc_p1_tests | tail -n 1'` ends `132 passed, 0 failed, 0 skipped` (T0.1's 131 plus T0.3's PR9 test): `kc_p1_tests` needs `/shared` for its two W1 replay tests, so its whole-executable count runs on `jogelab-vm`, never on jogewindows.
- [ ] **Step 2: Sanitizers.** `JW JT --name s2-p4-sta-san --target kc_p4_tests --run 'cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo "asan-init kc_p4_tests $(nm kc_p4_tests | grep -c __asan_init)" && ./kc_p4_tests p4sta_ 2>&1 | tail -n 3'`: `asan-init kc_p4_tests` above 0, last line `24 passed, 0 failed, 0 skipped`, no `AddressSanitizer` or `runtime error:` line.
- [ ] **Step 3: The config phase is unchanged** (this track edits constructors and a handler registration): `KG G4 --only 4,5,6,11` prints no `[FAIL` and every stage ends in an `[ok]` line (the E rows of the 32 old ids are byte-identical; the `PrinterSysStats._disconnect` and `PrinterHeaters.turn_off_all_heaters` rows keep their labels; stage 4 rebuilds the private homes that stage 5 reads under this prefix).
- [ ] **Step 4: Guard and branch gate.** `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok` (the RTTI ratchet is unchanged: this track adds no `dynamic_cast`). `KG G5 --branch` on the clean committed tree: with the gate track's `g5.sh` in the history `inputs`, `build`, `pi`, `paths`, `old` end `[ok]`, stage 3 prints `g5 unit p4sta: 24 passed, 0 failed, 0 skipped [ok]` and `g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]` (the other groups print `needs <token>`), `ckpt` prints `needs HO-A`, `run`, `compare`, `fuzz` and `sanitizers` print `needs HO-B`, and the last line is `GATE G5: PASS (partial: ...)`; with the base's stub `g5.sh` only, every stage except `paths` and `old` (the shared stages, which print their own `[ok]` lines) prints `g5 <stage> partial (needs the gate track) [ok]` and the last line starts `GATE G5: PASS (partial:`. This track's integration verdicts are the controller's: at HO-A the `ckpt` stage (the EOF tail's `turn_off_all_heaters` and the epilogue's `PrinterSysStats._disconnect` run in `m21`), at HO-B every scenario's `extruder` object of the S record and, because the S writer walks every registered object (D13), a built `heaters`, `webhooks` and `system_stats` body in every S record even though D2's projection does not compare them.
- [ ] **Step 5: Write `docs/dev/kc-as-built-p4-sta.md`**: frozen interfaces (`HeaterUnit::set_smoothed_and_pwm`, `set_temp`, `get_status`, `can_extrude` override; `HeatersUnit::get_status`, `turn_off_all_heaters(double)`; `WebHooksObj(Printer&)` and `get_status`; `PrinterSysStats::get_status` and the `_disconnect` handler; `GCodeTemplateObj`, `load_template_handle`, the empty branch; `TuningTowerObj::active_`; `sta_testenv.h`); measured numbers (the counts of steps 1-4); retired shells (`heaters.cpp:99`, `statistics.cpp:22`, the `test_io_heaters.cpp:61` pin) and renumbered ones (`tmc2209.cpp:27`, `screws_tilt_adjust.cpp:38`, both now plan 4; the new `GCodeMacro.get_status` shell, plan 4); deviations (T0.7's default `load_template_handle` is a working `TextTemplate` and ST.6's `PrinterGCodeMacroObj` overrides both it and `load_template`; the two `klippy:disconnect` tests of `system_stats` are ST.8's because they need run's `_handle_disconnect`; `StaRig`, `StaMisc` and their doubles are a copy of plan 2's `IoRig` and fakes, the duplication that contract 3.5 and Changes 29 mandate: reviewers do not raise it, and it is an open item of M.2's index; a non-empty template stays plan 4 although a whitespace-only text would render to blank lines, contract 4.11; `gcode_macro.cpp`, `heater_bed.cpp` and `GCodeMacroObj::get_status` are named in open items); UNVERIFIED carried forward (the counted line of an empty template is checked at unit level by ST.8 only after `run` is merged and at G6 by `h07`-`h10` through hom; `PrinterHeaterBed::get_status` (heater_bed.py:12, the heater's status) has no owner in contract 3.5: no bare config holds `[heater_bed]`, the owner-chain S record reaches it in plan 4).
- [ ] **Step 6: Commit, then rerun only the `paths` stage.** Commit the note (`git add docs/dev/kc-as-built-p4-sta.md`), subject "kc: plan 3 ST.9 sta as-built note"; `KG G5 --branch --only 10` prints the `paths` lines `[ok]`, no `[FAIL`, and ends `gate: stages 10 done (partial run, no verdict)`. **A-set complete here: after this task is reviewed and committed the controller can merge `s4-sta`.**
