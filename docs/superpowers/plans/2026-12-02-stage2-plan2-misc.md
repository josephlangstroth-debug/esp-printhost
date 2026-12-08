# Stage 2 Plan 2, misc track (webhooks, RatOS ports, print path, macros, save_variables, stubs with schema replay)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the RatOS and print-path objects, the `gcode_macro` and `delayed_gcode` sections with their per-slot connect, `webhooks`, `statistics`, `save_variables` and the stubs with schema replay.

**Architecture:** The `webhooks` object and shell helpers first, then the schema-replay engine and the three stubs, the macro module and sections (A1, A2), the print path, the RatOS units and the factory rows; tests build configs from inline text through `TestPrinter`.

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

## Track misc

Branch `s3-misc`, worktree `/home/joseph/klipper-esp32-full/wt-s3-misc`, forked from `stage2-core` at HO-0 (contract §2.1). The track delivers contract §6.4 (F2c): the concrete `WebHooks`, `error_mcu`, `statistics` with `system_stats`, `gcode_macro` (module object and the 189 sections through A1/A2/A7, each connect handler at its own Klipper slot) and `delayed_gcode`, the RatOS extras (`ratos_homing`, `ratos`, `named_offsets`, `fastconfig`), `save_variables`, the print-path constructors (`virtual_sdcard`, `print_stats`, `pause_resume`, `display_status`, `respond`, `tuning_tower`) and the schema-replay engine (`ph/kc/stubs.h`) with the three stubs (`gcode_shell_command`, `resonance_generator`, `screws_tilt_adjust`), and their tests (group `misc_`).
It hands nothing to another branch before the merge: `motion` and `io` test against fakes of `WebHooks` and `PrinterGCodeMacro` (contract §2.2), and the concrete classes meet their callers at HO-4. Every task needs HO-0 and HO-1 merged into `s3-misc` (`Printer`, `EventBus`, `GCodeDispatch`, `ConfigFileObject`, `TestPrinter`); no unit allocates an oid (F2c 0.14), so HO-2 is needed only by the build of Task R.15, which also needs HO-G for `kc_gate.sh G4`.
The gate that closes the track is the branch run of G4 (contract §2.1, §8.3): stages `inputs`, `build`, `unit` (group `misc_`), `pi`, the unit part of `sanitizers`, `paths` and `old` in full; `run`, `compare`, `labels`, `thermistor` and the `kc_run` part of `sanitizers` print the partial note `needs motion io` until the merged tree (Task R.15).
Scope note: the `[temperature_sensor raspberry_pi]` stub (C13) is the io track's unit `TemperatureHost` (contract §6.4, D22); Task R.3 only proves the replay engine on its rows (F2c 6.4).

Track conventions (every task). Source shorthands used in every task: `K/` = `/home/joseph/klipper-esp32-full/stage2-groundwork/klipper-src/klippy/`, `R/` = `/home/joseph/klipper-esp32-full/stage2-groundwork/configurator/src/configuration/klippy/`, `F2c n.m` = section n.m of `/home/joseph/klipper-esp32-full/stage2-groundwork/stage2-plan2-inputs/F2c-ratos-misc-stubs.md` (contract line 5). Every command typed on the laptop says `command grep` (grep is aliased to ugrep; plain `grep` appears only inside script texts and cluster run strings). Cluster jobs only; the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `sed`, `grep`, `sort`, `comm`. `JT` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000 host/tools/jogelab-test.sh` (musl: every unit run, contract §2.4, as in the motion and io tracks); `KT <job> <filter>` = `JT --name <job> --target kc_p3_tests --run "./kc_p3_tests <filter>"`; `KN` = `host/tools/kc_ref/kc_noble.sh` (shorthands: write the expansion literally, run from the worktree root, job names start `s2-p3-misc-`). A C++ run passes when its last line is `<n> passed, 0 failed, 0 skipped` (exit 77, any skip, is a failure); a task's "see it fail" run ends `0 passed, <n> failed, 0 skipped` unless the step says the build fails. No run string contains a single quote (`jogelab-test.sh` quotes it). This track has no Python test. Test files include `<ph/kc/...>` and `"p3_testenv.h"` (`TestPrinter`, `load_text`, `TestHostEnv`), reach private headers of `host/src/kc/misc` by relative path (`"../../../src/kc/misc/x.h"`), and keep every helper in an anonymous namespace (contract §3.9). Every test file starts with the same three helpers: `using Root = TestRoot;` (`TestRoot { std::shared_ptr<ConfigFileObject> cf; Config cfg; }` and `TestRoot TestPrinter::root(const std::string& text)` are in `p3_testenv.h` since the base (the contract's Changes entry "TestPrinter root": `load_text(env, text)`, `cf = std::make_shared<ConfigFileObject>(*printer, loaded)`, `printer->registry().set("configfile", cf)`, `cfg = cf->read_main_config()`; a test writes `Root r = t.root(text)`); `ModulePtr load(TestPrinter& t, Root& r, const std::string& section)` (`t.printer->load_object(r.cfg, section, Printer::OnMissing::ReturnNull, "Printer._read_config")`); `int at(const std::vector<std::string>& rows, const std::string& needle, size_t from = 0)` (index of the first row from `from` that contains the needle, else -1); needle builders for the E rows of contract §5.3 that start at the `"ev"` key, so the `i` key never matters: `gc(op, cmd, owner)` = `"ev":"gcode_cmd","op":"<op>","cmd":"<cmd>","owner":"<owner>"`, `eh(event, owner)`, `inv(event, owner)`, `hit(name, by)`, `lo(name, module, by)`, `tm(op, owner, wake_hex)` = `"ev":"timer","op":"<op>","owner":"<owner>","wake":{"f":"<wake_hex>"}` (a needle never carries the surrounding braces: an E row starts `{"i":N,"ev"`). A test that must see a connect or ready pass calls `t.printer->events().run_loop("klippy:connect", [] { return true; })` (rows `invoke`, no `send_event`). Help texts are read with `t.printer->gcode().registry().set_ready(true)` and `find(name)->help`; tracker entries with `r.cf->tracker().items()` (pairs of `(section, option)` lower-cased and `PyVal`; compare with `same_as`). Base commands that a rename or takeover needs are registered by the test through `t.printer->gcode().register_command(name, owner, handler, when_not_ready, help)`; modules of other tracks are replaced by fakes in an anonymous namespace (a `Module` subclass with `class_label()`, `GCodeMove`, `homing`) added through the `add_rows` argument of `TestPrinter`. Rule 4: a label, command or section text that holds a marker word is written as adjacent literals or `std::string("RATOS") + "_LOG"`, and the init macro is never named in a comment. Rule 6: no guard word in `host/src/kc` or `host/include/ph/kc`, comments included (write `real`, not the Python type name). Every label constant follows the identifier rule of contract §4.4 and sits in `labels_misc.h` (never a text of `labels_core.h`); every registration passes a constant as `owner` or `by`. Help and description strings are ported verbatim from the Python module named in the step. Every task needs HO-0 and HO-1 merged into `s3-misc` (R.15 also HO-G and HO-2); `units/webhooks.h`, `units/gcode_macro.h` and `stubs.h` are frozen and no task edits them. Commits: `git commit -m "<subject>" -m "<the session's Co-Authored-By trailer>"`, local only.

### Task R.1: `WebHooks`, the shell helpers, the factory scaffold

**Files:**
- Create: `host/src/kc/misc/shell.h`, `host/src/kc/misc/webhooks_obj.h`, `host/src/kc/misc/webhooks.cpp`, `host/test/kc/p3/test_misc_webhooks.cpp`
- Modify: `host/src/kc/misc/factories_misc.cpp` (hook), `host/cmake/kc/p3_misc.cmake` (only if its glob lacks `src/kc/misc/*.cpp` or `src/kc/stubs/*.cpp`, both with `CONFIGURE_DEPENDS`)

**Interfaces:**
- Consumes: contract §4.17 (`WebHooks`, `WebRequestError`), §4.3 (`add_construction_hook`), §4.1 (`NotPortedError`), §4.5 (`EventFn`), §4.4, §6.4 row `webhooks`; HO-1 (`Printer::add_object`, `lookup_as`, `TestPrinter`); core label `lbl::AddEarlyPrinterObjects`.
- Produces: four inline functions in `shell.h`, each returning a callable that throws `NotPortedError(site, plan)`: `ph::gc::Handler shell_handler(const char* site, int plan)` (G-code command bodies), `Reactor::TimerFn shell_timer(const char* site, int plan)` (timer callbacks), `EventFn shell_event(const char* site, int plan)` (event handlers, contract §4.5) and `WebHooks::EndpointFn shell_endpoint(const char* site, int plan)` (webhooks endpoint callbacks, contract §4.17); every shell of every later task uses the one that matches the registration it fills; `class WebHooksObj : public WebHooks` and `void webhooks_add_early(Printer&)`; the hook `webhooks` (order 20) in `register_misc_factories`.

- [ ] **Step 1: Write the failing tests** (`cfg0` = `"[printer]\n"`; `TestPrinter t(cfg0, [](FactoryTable& f) { register_misc_factories(f); })`):

```cpp
KC_TEST(misc_webhooks_seeded_paths) {   // K/webhooks.py:304-316, 417-431, 459-470; F2c 3.12
  auto wh = t.printer->lookup_as<WebHooks>("webhooks"); KC_CHECK_EQ(std::string(wh->class_label()), "WebHooks"); CHECK(wh->has_get_status());
  CHECK(at(t.e_rows(), R"("ev":"add_object","name":"webhooks","by":"add_early_printer_objects")") >= 0);
  for (p : {"list_endpoints","info","emergency_stop","register_remote_method","gcode/help","gcode/script","gcode/restart","gcode/firmware_restart","gcode/subscribe_output","objects/list","objects/query","objects/subscribe"})
    registering p throws WebRequestError with what() == "Path already registered to an endpoint";
  wh->register_endpoint("x/new", {}) succeeds, and a second call throws the same error; }
KC_TEST(misc_webhooks_mux_errors) {
  register_mux_endpoint("x/mux","stepper","a",{}) and (...,"b",{}) succeed; ("x/mux","other","c") throws ConfigError "mux endpoint x/mux other c may have only one key (stepper)";
  ("x/mux","stepper","a") throws ConfigError "mux endpoint x/mux stepper a already registered ({'a', 'b'})"; register_endpoint("x/mux",{}) throws WebRequestError;
  register_mux_endpoint("x/m2","k",std::nullopt,{}) then again: ConfigError "mux endpoint x/m2 k None already registered ({None})"; }
KC_TEST(misc_webhooks_shell_handler_throws_not_ported) {   // GCodeCommand g("X","X",{},false,{});
  shell_handler("A.cmd_B",4)(g), shell_timer("A.t",4)(0.0), shell_event("A.e",4)(EventArgs{}) and shell_endpoint("A.p",4)() each throw NotPortedError with what() == "A.cmd_B: plan 4", "A.t: plan 4", "A.e: plan 4" and "A.p: plan 4" }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-hooks misc_webhooks_`. Expected: the build fails (`shell.h: No such file or directory`).
- [ ] **Step 3: Implement** `webhooks_obj.h`/`webhooks.cpp`: `WebHooksObj` keeps `std::vector<std::string>` paths in registration order and a map `path -> (key, vector<optional<string>> values)`; the constructor seeds `list_endpoints` (a dict literal, no call), then `info`, `emergency_stop`, `register_remote_method` through `register_endpoint`; `webhooks_add_early` builds it, `printer.add_object("webhooks", obj, lbl::AddEarlyPrinterObjects)`, then registers the GCodeHelper paths (`gcode/help`, `gcode/script`, `gcode/restart`, `gcode/firmware_restart`, `gcode/subscribe_output`, after `printer.lookup_object("gcode")`) and the QueryStatusHelper paths (`objects/list`, `objects/query`, `objects/subscribe`); every callback is a shell (through `shell_endpoint`); the duplicate texts of contract §4.17, the value list printed as `{'a', 'b'}` in insertion order (`None` for a null value; a known deviation from Python's dict repr, noted in the as-built note). `shell.h` is four inline functions (`shell_handler`, `shell_timer`, `shell_event`, `shell_endpoint`). `register_misc_factories` gains `add_construction_hook("webhooks", 20, &webhooks_add_early)`. `labels_misc.h` is not touched here (the only `by` is core's).
- [ ] **Step 4: See it pass**: `KT s2-p3-misc-hooks misc_webhooks_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `git add host/src/kc/misc host/cmake/kc/p3_misc.cmake host/test/kc/p3/test_misc_webhooks.cpp`, subject `kc: misc WebHooks and shell helpers`; then `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (`.

### Task R.2: `error_mcu`, `statistics` with `system_stats`

**Files:**
- Create: `host/src/kc/misc/error_mcu.h`, `error_mcu.cpp`, `statistics.cpp`, `host/test/kc/p3/test_misc_sysstats.cpp`
- Modify: `host/src/kc/misc/factories_misc.cpp`, `host/include/ph/kc/labels_misc.h`

**Interfaces:**
- Consumes: contract §6.4 rows `error_mcu`, `statistics`, §4.7 (`HostEnv::read_proc_meminfo`), §4.5; R.1 `shell_event`, `shell_timer`; core `lbl::LoadConfig`.
- Produces: `ModulePtr make_error_mcu(Printer&, Config&)` (class `PrinterMcuError`, label `PrinterMCUError`, method `add_clarify(msg, std::function<void()>)`, private; io has no consumer in the cut, contract Changes entry 17(c)), `ModulePtr make_statistics(Printer&, Config&)`; rows `error_mcu` (`load_config`) and `statistics` (`load_config`), both Implemented, units `PrinterMcuError` and `PrinterStats`.

- [ ] **Step 1: Write the failing tests** (`misc_sysstats_`; `NEVER` = `0x1.1c37937e08000p+53`, contract §5.3; sources F2c 3.13, 3.14, K/extras/statistics.py:9-74, error_mcu.py:61-68):

```cpp
KC_TEST(misc_sysstats_mcuerror_registers_two_handlers) { load(t, r, "error_mcu") after a mark m;
  rows after m, in order: lo("error_mcu","error_mcu","Printer._read_config"), eh("klippy:notify_mcu_shutdown","PrinterMCUError._handle_notify_mcu_shutdown"), eh("klippy:notify_mcu_error","PrinterMCUError._handle_notify_mcu_error");
  a second load writes hit("error_mcu","Printer._read_config") and nothing else; class_label "PrinterMCUError"; !has_get_status(); no tracker entry }
KC_TEST(misc_sysstats_statistics_construction_rows) { load(t, r, "statistics"): rows in this order: lo("statistics","statistics","Printer._read_config"), eh("klippy:disconnect","PrinterSysStats._disconnect"),
  "ev":"add_object","name":"system_stats","by":"load_config", the timer row tm("register","PrinterStats.generate_stats",NEVER), eh("klippy:ready","PrinterStats.handle_ready");
  registry entry names end [..., "system_stats", "statistics"] with class_label "PrinterSysStats" (has_get_status true) and "PrinterStats" (false); tracker empty }
KC_TEST(misc_sysstats_statistics_ready_arms_nothing) { load statistics, run_loop klippy:ready: inv("klippy:ready","PrinterStats.handle_ready") present, no row contains "op":"update" (file mode: K/statistics.py:62) }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-sysstats misc_sysstats_` ends `0 passed, 3 failed, 0 skipped` (the table has no row).
- [ ] **Step 3: Implement** `make_error_mcu` (two handlers in that order; both bodies shells, plan 4, `shell_event("PrinterMCUError._handle_notify_mcu_shutdown", 4)` and `shell_event("PrinterMCUError._handle_notify_mcu_error", 4)`; `add_clarify` stores nothing observable) and `make_statistics` in Klipper's order: construct `PrinterSysStats` (calls `printer.env().read_proc_meminfo(buf)` and ignores the result; handler `klippy:disconnect` (label `PrinterSysStats._disconnect`) is a shell, `shell_event("PrinterSysStats._disconnect", 4)`, as contract §6.4 lists it and the disconnect pass runs after the cut: it is not run in any test here), `printer.add_object("system_stats", sys, lbl::LoadConfig)`, then `PrinterStats` (`printer.register_timer(lbl::PrinterStatsGenerateStats, shell_timer("PrinterStats.generate_stats", 4), kNever)`, handler `klippy:ready` `PrinterStats.handle_ready` real, empty because kc is always file mode); add the rows and the labels (`PrinterMCUError._handle_notify_mcu_shutdown`, `PrinterMCUError._handle_notify_mcu_error`, `PrinterSysStats._disconnect`, `PrinterStats.generate_stats`, `PrinterStats.handle_ready`).
- [ ] **Step 4: See it pass**: same command ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** (`git add` the files above) subject `kc: misc error_mcu and statistics`.

### Task R.3: the schema-replay engine and `gcode_shell_command`

**Files:**
- Create: `host/src/kc/stubs/replay.cpp`, `host/src/kc/stubs/shell_command.cpp`, `host/test/kc/p3/test_misc_stubs.cpp`
- Modify: `host/src/kc/misc/factories_misc.cpp`

**Interfaces:**
- Consumes: contract §4.15 (`StubRead`, `StubSpec`, `replay_stub`, as landed in `stubs.h`, unchanged), §4.8 (`Config`), §4.10 (`register_mux_command`), §6.4 row `gcode_shell_command`; F2c 6.1, 6.4; R.1 `shell_handler`.
- Produces: `ModulePtr replay_stub(const StubSpec&, Printer&, Config&)` in `ph::kc`; `ModulePtr make_shell_command(Printer&, Config&)` (class label `ShellCommand`); row `gcode_shell_command` (`load_config_prefix`, Stub, unit text `stub`).

- [ ] **Step 1: Write the failing tests** (`misc_stub_`; the engine test uses a `StubSpec` of its own named `stubprobe` whose rows are the five rows of F2c 6.4 and whose `finish` returns a `FakeModule` that keeps the result map):

```cpp
KC_TEST(misc_stub_replay_records_in_order) { config "[stubprobe x]\nsensor_type: temperature_host\n"; `Config s = r.cfg.getsection("stubprobe x"); replay_stub(spec, *t.printer, s)`:
  tracker items == [("stubprobe x","sensor_type") str "temperature_host", (..,"sensor_path") str "/sys/class/thermal/thermal_zone0/temp", (..,"min_temp") PyVal::real(-273.15), (..,"max_temp") PyVal::real(99999999.9)]
  (rows: Get required; Get default str; GetFloat dflt -273.15 minval -273.15; GetFloat dflt 99999999.9 above -273.15; Get dflt PyVal::none() for gcode_id, untracked); finish saw results["sensor_type"] == str "temperature_host" }
KC_TEST(misc_stub_replay_when_phantom_and_required) {
  a row {section "phantom_sec", "a", GetFloat, real(1.5)} records under ("phantom_sec","a") although no such section exists; a row whose `when` returns false leaves no entry; a GetChoice row records the KEY (choices {{str("k1"),int(7)}}, default str("k1")) as str "k1";
  a required row for an absent option throws ph::kc::ConfigError "Option 'zz' in section 'stubprobe x' must be specified"; a repeated option name keeps its first position and takes the last value (rows accel 75.0 then 60.0 give one entry at the first position, value 60.0) }
KC_TEST(misc_stub_shell_command_rows_and_mux) {   // F2c 3.6, 6.1, 7.2: three sections "gcode_shell_command g1", "g2", "g3" with command/timeout/verbose in the file for g1 and only command for g2, g3
  per section the tracker holds (command str), (timeout real, default 2.0), (verbose bool, default True) in this order; exactly one row gc("register","RUN_SHELL_COMMAND","<anon>") over the three loads; class_label "ShellCommand", !has_get_status();
  help (after set_ready) == "Run a linux shell command"; the reference chain also sets timeout above 0.0: "timeout: 0" gives ConfigError "Option 'timeout' in section 'gcode_shell_command g1' must be above 0.0" }
KC_TEST(misc_stub_shell_command_duplicate_name) { "gcode_shell_command g1" and "gcode_shell_command other g1" share the name g1 (get_name().split()[-1]): the second load throws ConfigError "mux command RUN_SHELL_COMMAND CMD g1 already registered ({'g1'})" }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-stub misc_stub_`. Expected: the link fails (`undefined reference to ph::kc::replay_stub`; `stubs.h` declares it and only this task defines it).
- [ ] **Step 3: Implement** `replay_stub`: for each row in order, skip it when `when` is set and returns false for the map of earlier results (keyed by option name, last value wins), take `config.getsection(row.section)` when `section` is set, call the `Config` getter of `kind` with the row's default, bounds and `note_valid` (`GetList` through `getlist` with `seps[0]` or `","`, `GetLists` through `getlists`), store the result under the option name, then return `spec.finish(printer, config, results)`; `make_shell_command` is `replay_stub` over the rows of F2c 6.1 (`command` required, `timeout` real 2.0 above 0.0, `verbose` boolean true) whose `finish` expands `~` through `printer.env().expanduser` (the `shlex` split is not ported: no recorded effect, noted in the as-built note) and registers `register_mux_command("RUN_SHELL_COMMAND", "CMD", <last word of the section name>, shell_handler("ShellCommand.cmd_RUN_SHELL_COMMAND", 4), "Run a linux shell command")`. Row: `{"gcode_shell_command", Stub, nullptr, &make_shell_command, "stub"}`.
- [ ] **Step 4: See it pass**: same command ends `4 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** subject `kc: misc replay_stub and gcode_shell_command stub`.

### Task R.4: stubs `resonance_generator` and `screws_tilt_adjust`

**Files:**
- Create: `host/src/kc/stubs/resonance_generator.cpp`, `host/src/kc/stubs/screws_tilt_adjust.cpp`
- Modify: `host/test/kc/p3/test_misc_stubs.cpp`, `host/src/kc/misc/factories_misc.cpp`, `host/include/ph/kc/labels_misc.h`

**Interfaces:**
- Consumes: R.3 `replay_stub`; contract §6.4 rows, §4.15 last paragraph; F2c 3.16, 6.2, 6.3, 7.2; `R/resonance_generator.py:81-94, 137-149`, `K/extras/screws_tilt_adjust.py:11-48`, `K/extras/probe.py:381-396`.
- Produces: `make_resonance_generator`, `make_screws_tilt_adjust` (labels `ResonanceGenerator`, `ScrewsTiltAdjust`; rows `resonance_generator` and `screws_tilt_adjust`, both `load_config`, Stub, unit `stub`).

- [ ] **Step 1: Write the failing tests** (extend `misc_stub_`; the coordinates are invented):

```cpp
KC_TEST(misc_stub_resonance_phantom_reads) { config "[resonance_generator]\n" (no resonance_tester section): tracker items are exactly six, all section "resonance_tester", in this order and with these values:
  accel_per_hz real(60.0), min_freq real(5.0), max_freq real(135.0), hz_per_sec real(1.0), sweeping_accel real(400.0), sweeping_period real(1.2); nothing is recorded for "resonance_generator" (F2c 6.3) }
KC_TEST(misc_stub_resonance_commands) { rows gc("register","OSCILLATE","ResonanceGenerator.cmd_OSCILLATE") then gc("register","GENERATE_RESONANCES","ResonanceGenerator.cmd_GENERATE_RESONANCES");
  help "Oscillate AXIS at the given FREQ for TIME amount of seconds." and "Generate resonances for AXIS from FREQ_START to FREQ_END hz."; class_label "ResonanceGenerator"; !has_get_status() }
KC_TEST(misc_stub_screws_rows_and_command) { "[screws_tilt_adjust]\nscrew1: 10,20\nscrew2: 30,40\nscrew3: 50,60\nscrew_thread: CCW-M4\nhorizontal_move_z: 10\nspeed: 200\n": nine tracker entries in this order (F2c 6.2):
  screw1 tuple(real 10.0, real 20.0), screw1_name str "screw at 10.000,20.000", screw2 tuple(30,40), screw2_name "screw at 30.000,40.000", screw3 tuple(50,60), screw3_name "screw at 50.000,60.000", screw_thread str "CCW-M4", horizontal_move_z real 10.0, speed real 200.0;
  gc("register","SCREWS_TILT_CALCULATE","ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE"), help "Tool to help adjust bed leveling screws by calculating the number of turns to level it."; class_label "ScrewsTiltAdjust"; has_get_status() true (F2c 3.16: error, max_deviation, results) }
KC_TEST(misc_stub_screws_error_texts) { two screws: ConfigError "screws_tilt_adjust: Must have at least three screws" and no entry for option screw_thread; "screw1: 10" gives ConfigError "Option 'screw1' in section 'screws_tilt_adjust' must have 2 elements" }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-stub misc_stub_` ends `4 passed, 4 failed, 0 skipped`.
- [ ] **Step 3: Implement** both as `StubSpec` tables plus a `finish`. `resonance_generator`: rows on section `resonance_tester` in the order of F2c 6.3 (the second `accel_per_hz` default is 60.0; the `max_freq` lower bound is the constant 5.0, a known deviation because `StubRead` bounds are static; Klipper uses the value of `min_freq`). `screws_tilt_adjust`: the factory first runs the loop of `K/extras/screws_tilt_adjust.py:20-27` itself through `Config` (up to 99 screws: `get(prefix, None)` stops it, then `getfloatlist(prefix, count=2)`, then `get(prefix + "_name", "screw at %.3f,%.3f")`, the default built from the tuple), throws the three-screw error, and only then calls `replay_stub` for the rows `screw_thread` (`GetChoice`, the 8 keys of the source dict, default str `CW-M3`), `points` (`Get`, none), `horizontal_move_z` (real 5.0), `speed` (real 50.0 above 0.0); `finish` registers the command with the help of the source (strings of the two sources are concatenated literals, copied verbatim). Bodies are shells: `OSCILLATE` and `GENERATE_RESONANCES` use `shell_handler("ResonanceGenerator.cmd_OSCILLATE", 4)` and `shell_handler("ResonanceGenerator.cmd_GENERATE_RESONANCES", 4)`; `SCREWS_TILT_CALCULATE` uses `shell_handler("ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE", 3)`; `ScrewsTiltAdjust::has_get_status()` is true and `ResonanceGenerator` false.
- [ ] **Step 4: See it pass**: same command ends `8 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** subject `kc: misc resonance_generator and screws_tilt_adjust stubs`.

### Task R.5: the `gcode_macro` module object and `load_template`

**Files:**
- Create: `host/src/kc/misc/gcode_macro_obj.h`, `host/src/kc/misc/gcode_macro_module.cpp`, `host/test/kc/p3/test_misc_macro.cpp`
- Modify: `host/src/kc/misc/factories_misc.cpp`, `host/include/ph/kc/labels_misc.h`

**Interfaces:**
- Consumes: contract §4.17 (`PrinterGCodeMacro`), §6.4 rows `gcode_macro`, §4.10 (`GCodeDispatch::runtime()`, `status()`); `ph::gc::MacroStore`, `TemplateCache` (`macro.h`); `K/extras/gcode_macro.py:86-96`.
- Produces: `class PrinterGCodeMacroObj : public PrinterGCodeMacro` (private header; `ph::gc::MacroStore& store()`, `ph::gc::TemplateCache& cache()`); `ModulePtr make_gcode_macro_module(Printer&, Config&)`; the row `gcode_macro` (`load_config` here; `load_config_prefix` in R.6; Implemented, unit `PrinterGCodeMacro`).

- [ ] **Step 1: Write the failing tests** (`misc_macro_`; section `[tmpl_user]` in the config text; sources F2c 3.5):

```cpp
KC_TEST(misc_macro_module_object_rows) { load(t, r, "gcode_macro"): the rows after the mark are exactly lo("gcode_macro","gcode_macro","Printer._read_config") and nothing else (no gcode_cmd, no event_handler); a second load writes hit("gcode_macro","Printer._read_config");
  class_label "PrinterGCodeMacro", !has_get_status() }
KC_TEST(misc_macro_load_template_records_default_text) { auto m = t.printer->lookup_as<PrinterGCodeMacro>("gcode_macro"); Config s = r.cfg.getsection("tmpl_user");
  m->load_template(s, "gcode", std::string("M117 hi\n")) returns "M117 hi\n" and records (tmpl_user, gcode) = str "M117 hi\n"; with "gcode: M118 x" in the file it returns that text;
  without a default and without the option it throws ConfigError "Option 'gcode' in section 'tmpl_user' must be specified" }
KC_TEST(misc_macro_load_template_compile_error_text) { load_template of the text "{% if x %}" throws ConfigError whose what() starts with "Error loading template 'tmpl_user:gcode': " }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-macro misc_macro_` ends `0 passed, 3 failed, 0 skipped`.
- [ ] **Step 3: Implement**: `PrinterGCodeMacroObj` owns a `TemplateCache` and a `MacroStore(printer.gcode().runtime(), printer.gcode().status(), &cache)`; `load_template(config, option, default_text)` is `config.get(option, default)` (default `nullopt` when `default_text` is empty-optional, else `PyVal::str`), compiles with `cache.get(config.get_name() + ":" + option, text)` and maps a `std::runtime_error` to `ConfigError("Error loading template '<section>:<option>': <what>")`, returning the text.
- [ ] **Step 4: See it pass**: same command ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** subject `kc: misc gcode_macro module object`.

### Task R.6: `gcode_macro <name>` sections, A1 and A2, per-slot connect

**Files:**
- Create: `host/src/kc/misc/gcode_macro.cpp`
- Modify: `host/src/kc/misc/gcode_macro_obj.h` (adds `class GCodeMacroObj`), `host/src/kc/misc/factories_misc.cpp`, `host/include/ph/kc/labels_misc.h`, `host/test/kc/p3/test_misc_macro.cpp`

**Interfaces:**
- Consumes: contract §4.16 A1 `ph::cfg::read_macro_spec(ConfigWrapper&, section, words)`, A2 `GCodeRuntime::take_connect_handlers()`, A7 (through `GCodeDispatch::OwnerScope`, `set_name_label`; core, T0.11 and HO-1), §6.4 row `gcode_macro <name>`, §4.1 `translate_errors`; `ph::gc::MacroStore::load_macro`; R.5 `PrinterGCodeMacroObj`.
- Produces: `ModulePtr make_gcode_macro(Printer&, Config&)` (class label `GCodeMacro`, `has_get_status` true); the `load_config_prefix` of row `gcode_macro`; labels `GCodeMacro.__init__` and `GCodeMacro.handle_connect` (`GCodeMacro.cmd` is the skeleton's seed of `kLabelsMisc`: keep it).

- [ ] **Step 1: Write the failing tests** (extend `misc_macro_`; sections invented; `M84` and `M104` are registered as base commands by the test with owners `PrinterStepperEnable.cmd_M18` and `PrinterExtruder.cmd_M104`):

```cpp
KC_TEST(misc_macro_plain_rows) { "[gcode_macro A]\ngcode: M117 a\n" and "[gcode_macro B]\ngcode: M117 b\n", loaded in this order: for A the rows are lo("gcode_macro A","gcode_macro","Printer._read_config"), lo("gcode_macro","gcode_macro","GCodeMacro.__init__"), gc("register","A","GCodeMacro.cmd"), gc("register","SET_GCODE_VARIABLE","<anon>");
  for B: lo(B), hit("gcode_macro","GCodeMacro.__init__"), gc("register","B","GCodeMacro.cmd") and no second SET_GCODE_VARIABLE row; registry names end ["gcode_macro","gcode_macro A","gcode_macro B"], labels PrinterGCodeMacro, GCodeMacro, GCodeMacro; has_get_status true for the macros }
KC_TEST(misc_macro_rename_event_order) {   // contract §4.16; F2c 3.5 (the 15 renames), 7.1
  "[gcode_macro M84]\nrename_existing: M84.1\ngcode: x\n" then a plain "[gcode_macro C]": at(eh("klippy:connect","GCodeMacro.handle_connect")) < at(gc("register","SET_GCODE_VARIABLE","<anon>")); no gc("register","M84",...) row before connect; C writes only its alias row;
  run_loop connect: rows in order inv("klippy:connect","GCodeMacro.handle_connect"), gc("unregister","M84","PrinterStepperEnable.cmd_M18"), gc("register","M84.1","PrinterStepperEnable.cmd_M18"), gc("register","M84","GCodeMacro.cmd");
  after set_ready(true): help of M84.1 == "Renamed builtin of 'M84'", help of M84 == "G-Code macro"; the help of SET_GCODE_VARIABLE (a mux command registered with desc by the first macro, K/extras/gcode_macro.py:150-156, 180) == "Set the value of a G-Code macro variable" }
KC_TEST(misc_macro_rename_per_slot_order) { sections in file order: gcode_macro M84 (rename M84.1), a test-only section "slotmark" whose factory registers a connect handler with owner "Test.slot", gcode_macro M104 (rename M104.1):
  invoke rows come in the order GCodeMacro.handle_connect, Test.slot, GCodeMacro.handle_connect, and the M104 rename rows (gc("unregister","M104",...)) come after inv("klippy:connect","Test.slot") while the M84 ones come before it }
KC_TEST(misc_macro_read_order_in_tracker) { "[gcode_macro RD]\nvariable_a: 1\nvariable_b: 'x'\ngcode: M117\n": tracker entries of section "gcode_macro rd" in this order: gcode, description (str "G-Code macro", the recorded default), variable_a (str "1"), variable_b (str "'x'"); rename_existing (absent, default None) leaves no entry }
KC_TEST(misc_macro_error_texts) { "[gcode_macro a b]\ngcode: x\n" throws ConfigError "Name of section 'gcode_macro a b' contains illegal whitespace"; "[gcode_macro FOO]\nrename_existing: M99\ngcode: x\n" throws "G-Code macro rename of different types ('FOO' vs 'M99')";
  a rename of a base that is not registered: the connect pass throws ph::kc::ConfigError (not the library type) "Existing command 'M84' not found in gcode_macro rename"; "[gcode_macro e]\nvariable_x: (1\ngcode: x\n" gives ConfigError whose what() starts "Option 'variable_x' in section 'gcode_macro e' is not a valid literal: " }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-macro misc_macro_` ends `3 passed, 5 failed, 0 skipped`.
- [ ] **Step 3: Implement** `make_gcode_macro` in this order: `load_as<PrinterGCodeMacro>(config, "gcode_macro", lbl::GCodeMacroInit)`; `spec = translate_errors(read_macro_spec(config.raw(), config.get_name(), ph::cfg::py_split_words(config.get_name()).size()))`; if `spec.rename_existing` register on the bus, BEFORE the library call, a thunk with owner `GCodeMacro.handle_connect` that calls a `std::function` held by `shared_ptr` (empty until filled); `GCodeDispatch::OwnerScope scope(gcode, lbl::GCodeMacroCmd)`; `gcode.set_name_label("SET_GCODE_VARIABLE", lbl::Anon)`; `translate_errors(store.load_macro(spec))`; then `take_connect_handlers()`: exactly one for a rename macro (fill the thunk with a function that runs it inside `OwnerScope(lbl::GCodeMacroCmd)` under `translate_errors`), none for a plain one (anything else is `KcError`).
- [ ] **Step 4: See it pass**: same command ends `8 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** subject `kc: misc gcode_macro sections with per-slot connect`.

### Task R.7: `delayed_gcode <name>` sections

**Files:**
- Create: `host/src/kc/misc/delayed_gcode.cpp`, `host/test/kc/p3/test_misc_delayed.cpp`
- Modify: `host/src/kc/misc/gcode_macro_obj.h` (adds `class DelayedGcodeObj`), `host/src/kc/misc/factories_misc.cpp`, `host/include/ph/kc/labels_misc.h`

**Interfaces:**
- Consumes: A1 `read_delayed_spec`, A2 `take_ready_handlers` (contract §4.16), §6.4 row `delayed_gcode <name>`, §4.1; R.1 `shell_timer`; R.5 `PrinterGCodeMacroObj`; core `Printer::register_timer`, `reactor().monotonic()`.
- Produces: `ModulePtr make_delayed_gcode(Printer&, Config&)` (label `DelayedGcode`, no status); the row `delayed_gcode` (`load_config_prefix`, Implemented, unit `DelayedGcodeObj`); labels `DelayedGcode.__init__`, `DelayedGcode._handle_ready`, `DelayedGcode._gcode_timer_event`.

- [ ] **Step 1: Write the failing tests** (`misc_delayed_`; five sections `delayed_gcode d1` to `d5` with `initial_duration` absent, `0`, `2.0`, `0.1`, `2.0` and `gcode: M117 x`; sources F2c 3.5, 7.3, the timer wakes of F2c 0.11):

```cpp
KC_TEST(misc_delayed_event_order) {   // contract §4.16
  loading d1..d5 in order: before the first gc("register","UPDATE_DELAYED_GCODE","<anon>") row there is eh("klippy:ready","DelayedGcode._handle_ready") (at(eh) < at(gc)); over the five loads exactly one UPDATE_DELAYED_GCODE row and five eh(ready) rows;
  d1 writes lo("gcode_macro","gcode_macro","DelayedGcode.__init__") (the first load of the module object) and d2 to d5 each write hit("gcode_macro","DelayedGcode.__init__");
  after set_ready(true) the help of UPDATE_DELAYED_GCODE (a mux command registered with desc by the first section, K/extras/delayed_gcode.py:21-24, 42) == "Update the duration of a delayed_gcode" }
KC_TEST(misc_delayed_ready_timers) { run_loop("klippy:ready"): five inv("klippy:ready","DelayedGcode._handle_ready") rows and five rows tm("register","DelayedGcode._gcode_timer_event",<wake>), in order, with wake NEVER (0x1.1c37937e08000p+53), NEVER, 0x1.0000000000000p+1, 0x1.999999999999ap-4, 0x1.0000000000000p+1 (virtual now is 0.0) }
KC_TEST(misc_delayed_reads_label_and_error) { tracker of "delayed_gcode d1": gcode (str), initial_duration (real 0.0, the recorded default); class_label "DelayedGcode", !has_get_status();
  "initial_duration: -1" throws ConfigError "Option 'initial_duration' in section 'delayed_gcode d1' must have minimum of 0.0" }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-delayed misc_delayed_` ends `0 passed, 3 failed, 0 skipped`.
- [ ] **Step 3: Implement** in Klipper's order (`K/extras/delayed_gcode.py:10-24`): `load_as<PrinterGCodeMacro>(config, "gcode_macro", lbl::DelayedGcodeInit)`; `read_delayed_spec(config.raw(), config.get_name())` under `translate_errors`; register on the bus the ready handler `DelayedGcode._handle_ready` BEFORE the library call (its body registers `printer.register_timer(lbl::DelayedGcodeGcodeTimerEvent, shell_timer("DelayedGcode._gcode_timer_event", 4), wake)` with `wake = initial_duration != 0 ? reactor().monotonic() + initial_duration : kNever`); `gcode.set_name_label("UPDATE_DELAYED_GCODE", lbl::Anon)`; `translate_errors(store.load_delayed(spec))`; `take_ready_handlers()` returns exactly one function, which is discarded (it would register into the library's `TimerList`), else `KcError`.
- [ ] **Step 4: See it pass**: `KT s2-p3-misc-delayed misc_delayed_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** subject `kc: misc delayed_gcode sections`.

### Task R.8: print path: `virtual_sdcard`, `print_stats`, `pause_resume`

**Files:**
- Create: `host/src/kc/misc/pathutil.h`, `virtual_sdcard.h`, `virtual_sdcard.cpp`, `print_stats.cpp`, `pause_resume.cpp`, `host/test/kc/p3/test_misc_printpath.cpp`
- Modify: `host/src/kc/misc/factories_misc.cpp`, `host/include/ph/kc/labels_misc.h`

**Interfaces:**
- Consumes: contract §6.4 rows `virtual_sdcard`, `print_stats`, `pause_resume`, §4.7 (`expanduser`), §4.17 (`GCodeMove`, `WebHooks`, `PrinterGCodeMacro`); R.1 (`shell_event`, `shell_endpoint`, `shell_handler`), R.5; `K/extras/virtual_sdcard.py:17-48`, `print_stats.py:8-17`, `pause_resume.py:8-32`.
- Produces: `std::string py_normpath(const std::string&)` (`os.path.normpath`, lexical), `class VirtualSd` (label `VirtualSD`; `const std::string& sdcard_dirname() const`, used by R.12), `make_virtual_sdcard`, `make_print_stats` (label `PrintStats`), `make_pause_resume` (label `PauseResume`); `has_get_status` true for all three objects; rows with the same module names, `load_config`, Implemented, units `VirtualSd`, `PrintStats`, `PauseResume`; labels of F2c 3.8, 3.9 (`VirtualSD.handle_shutdown`, `VirtualSD.cmd_M20`, `cmd_M21`, `cmd_M23` to `cmd_M27`, `VirtualSD.cmd_error`, `VirtualSD.cmd_SDCARD_RESET_FILE`, `VirtualSD.cmd_SDCARD_PRINT_FILE`, `VirtualSD.__init__`, `PrintStats.__init__`, `PrintStats.cmd_SET_PRINT_STATS_INFO`, `PauseResume.handle_connect`, `PauseResume.cmd_PAUSE`, `cmd_RESUME`, `cmd_CLEAR_PAUSE`, `cmd_CANCEL_PRINT`, and the three endpoint sites `PauseResume._handle_cancel_request`, `PauseResume._handle_pause_request`, `PauseResume._handle_resume_request`).

- [ ] **Step 1: Write the failing tests** (`misc_printpath_`; the test table adds a fake `gcode_move` row (a `GCodeMove` subclass, label `GCodeMove`, registers nothing); the module object `gcode_macro` is loaded first):

```cpp
KC_TEST(misc_printpath_sdcard_rows_and_settings) { "[virtual_sdcard]\npath: ~/gcodes\n": rows in order eh("klippy:shutdown","VirtualSD.handle_shutdown"), lo("print_stats","print_stats","VirtualSD.__init__"), lo("gcode_move","gcode_move","PrintStats.__init__"),
  gc("register","SET_PRINT_STATS_INFO","PrintStats.cmd_SET_PRINT_STATS_INFO"), hit("gcode_macro","VirtualSD.__init__"), then twelve gcode_cmd rows: M20 M21 M23 M24 M25 M26 M27 (owners VirtualSD.cmd_<same>), M28 M29 M30 (owner VirtualSD.cmd_error), SDCARD_RESET_FILE, SDCARD_PRINT_FILE (owners VirtualSD.cmd_<same>);
  tracker (virtual_sdcard,path) str "~/gcodes" and (virtual_sdcard,on_error_gcode) str "\n{% if 'heaters' in printer %}\n   TURN_OFF_HEATERS\n{% endif %}\n" (the default text, K/extras/virtual_sdcard.py:10-14); registry names end ["gcode_move","print_stats","virtual_sdcard"];
  helps (set_ready): SDCARD_RESET_FILE "Clears a loaded SD File. Stops the print if necessary", SDCARD_PRINT_FILE "Loads a SD file and starts the print.  May include files in subdirectories.", no help for M20; has_get_status() true (virtual_sdcard.py:92) }
KC_TEST(misc_printpath_sdcard_path_expanded_and_normalised) { "path: ~/printer_data//gcodes/../gcodes/": static_cast<VirtualSd&>(...).sdcard_dirname() == "/home/pi/printer_data/gcodes" }
KC_TEST(misc_printpath_printstats_rows) { load "print_stats" alone: rows lo(gcode_move, by PrintStats.__init__) then gc(register SET_PRINT_STATS_INFO ...); help "Pass slicer info like layer act and total to klipper"; no tracker entry; has_get_status true }
KC_TEST(misc_printpath_pause_rows_and_endpoints) { "[pause_resume]\n": tracker (pause_resume,recover_velocity) real 50.0; rows eh("klippy:connect","PauseResume.handle_connect") then gc registers PAUSE, RESUME, CLEAR_PAUSE, CANCEL_PRINT (owners PauseResume.cmd_<same>);
  WebHooks paths pause_resume/cancel, pause_resume/pause, pause_resume/resume now throw WebRequestError on register_endpoint (the test table includes register_misc_factories, so webhooks exists); helps "Pauses the current print", "Resumes the print from a pause", "Clears the current paused state without resuming the print", "Cancel the current print"; has_get_status() true (pause_resume.py:41) }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-print misc_printpath_`. Expected: the build fails (`virtual_sdcard.h: No such file or directory`).
- [ ] **Step 3: Implement** each constructor in the order of its Python source (the numbered lists of F2c 3.8 and 3.9); `VirtualSd` loads `print_stats` with `printer.load_object(config, "print_stats", OnMissing::Raise, lbl::VirtualSDInit)` and the template through `load_as<PrinterGCodeMacro>(...)->load_template(config, "on_error_gcode", DEFAULT_ERROR_GCODE)` (the constant is the Python text); `PrintStats` loads `gcode_move` through `load_as<GCodeMove>(config, "gcode_move", lbl::PrintStatsInit)`; every command body is a `shell_handler` shell and `handle_shutdown` a `shell_event("VirtualSD.handle_shutdown", 4)` shell (plan 4); the three `pause_resume/*` endpoint callbacks registered through `webhooks.register_endpoint` are `shell_endpoint("PauseResume._handle_cancel_request", 4)`, `shell_endpoint("PauseResume._handle_pause_request", 4)` and `shell_endpoint("PauseResume._handle_resume_request", 4)`; `PauseResume.handle_connect` real (a `lookup_object("virtual_sdcard", nullptr)` that stores the pointer); `py_normpath` collapses `//`, `.` and `..` lexically.
- [ ] **Step 4: See it pass**: `KT s2-p3-misc-print misc_printpath_` ends `4 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** subject `kc: misc virtual_sdcard, print_stats, pause_resume`.

### Task R.9: `display_status`, `respond`, `tuning_tower`

**Files:**
- Create: `host/src/kc/misc/display_status.cpp`, `respond.cpp`, `tuning_tower.cpp`, `host/test/kc/p3/test_misc_display.cpp`
- Modify: `host/src/kc/misc/factories_misc.cpp`, `host/include/ph/kc/labels_misc.h`

**Interfaces:**
- Consumes: contract §6.4 rows `display_status, respond`, `tuning_tower`, §4.10 (`register_command` with `when_not_ready`), §4.8 (`getchoice`), §4.17 (`GCodeMove`); R.1; F2c 3.10, 3.11, 7.2; `K/extras/tuning_tower.py:10-23`.
- Produces: `make_display_status` (label `DisplayStatus`, status true), `make_respond` (label `HostResponder`, no status), `make_tuning_tower` (label `TuningTower`, no status); rows `display_status`, `respond`, `tuning_tower` (`load_config`, Implemented, units `DisplayStatus`, `HostResponder`, `TuningTower`); labels `DisplayStatus.cmd_M73`, `cmd_M117`, `cmd_SET_DISPLAY_TEXT`, `HostResponder.cmd_M118`, `cmd_RESPOND`, `TuningTower.__init__`, `TuningTower.cmd_TUNING_TOWER`.

- [ ] **Step 1: Write the failing tests** (`misc_display_`; fake `gcode_move` as in R.8):

```cpp
KC_TEST(misc_display_status_commands_no_reads) { "[display_status]\n": gc registers M73, M117, SET_DISPLAY_TEXT in order (owners DisplayStatus.cmd_<same>); tracker empty; help of SET_DISPLAY_TEXT "Set or clear the display message", M73 and M117 have no help; has_get_status true }
KC_TEST(misc_display_respond_choice_key) { "[respond]\n": tracker (respond,default_type) str "echo" (the KEY) and (respond,default_prefix) str "echo:"; with "default_type: command" they are "command" and "//" ("//" is the default of the second read);
  "default_type: bogus" throws ConfigError "Choice 'bogus' for option 'default_type' in section 'respond' is not a valid choice"; before set_ready the base table holds both commands (registry().find("M118") and ("RESPOND") are non-null), owners HostResponder.cmd_M118 and HostResponder.cmd_RESPOND, help of RESPOND "Echo the message prepended with a prefix", none for M118 }
KC_TEST(misc_display_tuning_tower_rows) { "[tuning_tower]\n": lo("gcode_move","gcode_move","TuningTower.__init__") then gc("register","TUNING_TOWER","TuningTower.cmd_TUNING_TOWER"); help "Tool to adjust a parameter at each Z height" }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-disp misc_display_` ends `0 passed, 3 failed, 0 skipped`.
- [ ] **Step 3: Implement** in Python order: `respond` reads `getchoice("default_type", {echo: echo:, command: //, error: !!}, "echo")` then `get("default_prefix", <the choice value>)` and registers `M118` (base, no help) and `RESPOND` (base, with help); `display_status` registers the three commands with no read; `tuning_tower` loads `gcode_move` then registers; every body is a shell (plan 4).
- [ ] **Step 4: See it pass**: `KT s2-p3-misc-disp misc_display_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** subject `kc: misc display_status, respond, tuning_tower`.

### Task R.10: `ratos_homing` and `fastconfig`

**Files:**
- Create: `host/src/kc/misc/ratos_homing.cpp`, `fastconfig.cpp`, `host/test/kc/p3/test_misc_homing.cpp`
- Modify: `host/src/kc/misc/factories_misc.cpp`, `host/include/ph/kc/labels_misc.h`

**Interfaces:**
- Consumes: contract §6.4 rows `ratos_homing`, `fastconfig`, §4.10 (`take_command`, `register_command`), §4.17 (`PrinterGCodeMacro`); R.1, R.5; F2c 3.1, 3.4; `R/ratos_homing.py:13-24`, `R/fastconfig.py:22-35` (by path and line only).
- Produces: `make_ratos_homing` (label `RatOSHoming`), `make_fastconfig` (label `ImmutablePrinterConfigStatusWrapper`, status true); rows `ratos_homing` and `fastconfig` (`load_config`, Implemented, units `RatosHoming`, `FastConfig`); labels `RatOSHoming.__init__`, `RatOSHoming.cmd_G28`, `ImmutablePrinterConfigStatusWrapper._handle_connect`.

- [ ] **Step 1: Write the failing tests** (`misc_homing_`; the table adds a fake `homing` row whose factory registers `G28` with owner `PrinterHoming.cmd_G28`; the module object `gcode_macro` is loaded first; the section text uses invented values):

```cpp
KC_TEST(misc_homing_g28_takeover_rows) { "[ratos_homing]\nz_hop: 15\nz_hop_speed: 15\naxes: xyz\ngcode: M117 homed\n": after lo("ratos_homing","ratos_homing","Printer._read_config") the rows in order are hit("gcode_macro","RatOSHoming.__init__"), lo("homing","homing","RatOSHoming.__init__"),
  gc("register","G28","PrinterHoming.cmd_G28"), gc("unregister","G28","PrinterHoming.cmd_G28"), gc("register","G28","RatOSHoming.cmd_G28"); tracker order z_hop real 15.0, z_hop_speed real 15.0, axes str "xyz", gcode str; the index of "homing" in registry names is below that of "ratos_homing"; class_label "RatOSHoming"; no help for G28 }
KC_TEST(misc_homing_reads_and_errors) { only "gcode: M117 x": z_hop real 0.0, z_hop_speed real 15.0, axes str "XYZ" are recorded as defaults; "z_hop_speed: 0" throws ConfigError "Option 'z_hop_speed' in section 'ratos_homing' must be above 0.0" }
KC_TEST(misc_homing_fastconfig_connect_handler) { "[fastconfig]\n": tracker empty, row eh("klippy:connect","ImmutablePrinterConfigStatusWrapper._handle_connect"); run_loop connect writes the invoke row and does not throw; class_label "ImmutablePrinterConfigStatusWrapper"; has_get_status true }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-homing misc_homing_` ends `0 passed, 3 failed, 0 skipped`.
- [ ] **Step 3: Implement** `make_ratos_homing` in the order of F2c 3.1 (`getfloat("z_hop", real 0.0)`, `getfloat("z_hop_speed", real 15.0, above real 0.0)`, `get("axes", "XYZ")` (upper-cased only in the object), `load_as<PrinterGCodeMacro>` then `load_template(config, "gcode")`, `printer.load_object(config, "homing", OnMissing::Raise, lbl::RatOSHomingInit)`, `take_command("G28")`, `register_command("G28", lbl::RatOSHomingCmdG28, shell_handler("RatOSHoming.cmd_G28", 4))`; the taken entry is kept in the object); `make_fastconfig` reads nothing and registers the connect handler with an EMPTY body (contract §6.4: the deep copy of the configfile status has no recorded effect inside the cut; F14).
- [ ] **Step 4: See it pass**: `KT s2-p3-misc-homing misc_homing_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** subject `kc: misc ratos_homing and fastconfig`.

### Task R.11: `named_offsets`

**Files:**
- Create: `host/src/kc/misc/named_offsets.cpp`, `host/test/kc/p3/test_misc_offsets.cpp`
- Modify: `host/src/kc/misc/factories_misc.cpp`, `host/include/ph/kc/labels_misc.h`

**Interfaces:**
- Consumes: contract §6.4 row `named_offsets`, §4.17 (`GCodeMove::set_move_transform`, `MoveTransform`), §4.10 (`take_command`, `register_command`, `registry().find`), §4.1; R.1; F2c 3.3, 7.1; `R/named_offsets.py:79-140`.
- Produces: `make_named_offsets` (label `NamedOffsetManager`, status true; the object is also a `MoveTransform`: `get_position` is REAL (`next_transform->get_position()` with the four components of the combined offset subtracted, `named_offsets.py:347-353`; the offset is zero at construction), because `GCodeMove._handle_ready` (real, motion track) calls the outermost transform's `get_position` through `reset_last_position`, and a shell would fail the ready handler of every owner-chain scenario; `move` is a shell, plan 3; the Changes entry "motion rows"); row `named_offsets` (`load_config`, Implemented, unit `NamedOffsets`); labels `NamedOffsetManager._handle_connect`, `_handle_motor_off`, `NamedOffsetManager.cmd_GET_NAMED_OFFSETS`, `cmd_SET_NAMED_OFFSET`, `cmd_RESET_NAMED_OFFSET`, `cmd_SAVE_GCODE_STATE`, `cmd_RESTORE_GCODE_STATE`, `cmd_GET_POSITION`.

- [ ] **Step 1: Write the failing tests** (`misc_offsets_`; the table adds a fake `gcode_move` row that records the arguments of `set_move_transform`; the test registers `SAVE_GCODE_STATE` and `RESTORE_GCODE_STATE` as ready commands (owners `GCodeMove.cmd_SAVE_GCODE_STATE`, `GCodeMove.cmd_RESTORE_GCODE_STATE`, help "h1", "h2") and `GET_POSITION` as a base command (owner `GCodeMove.cmd_GET_POSITION`, help "h3"), and sets a fake `ratos` object with `registry().set`):

```cpp
KC_TEST(misc_offsets_constructor_rows) { "[named_offsets]\n": tracker empty; rows in order eh("klippy:connect","NamedOffsetManager._handle_connect"), eh("stepper_enable:motor_off","NamedOffsetManager._handle_motor_off"), gc registers GET_NAMED_OFFSETS, SET_NAMED_OFFSET, RESET_NAMED_OFFSET (owners NamedOffsetManager.cmd_<same>);
  helps "Report information about named offsets", "Set a named offset.", and a text of 136 characters for RESET_NAMED_OFFSET (F2c 3.3); class_label "NamedOffsetManager" }
KC_TEST(misc_offsets_connect_takeovers) { run_loop connect: inv("klippy:connect","NamedOffsetManager._handle_connect") then, in order, gc("unregister","SAVE_GCODE_STATE","GCodeMove.cmd_SAVE_GCODE_STATE"), gc("register","SAVE_GCODE_STATE","NamedOffsetManager.cmd_SAVE_GCODE_STATE"), the same pair for RESTORE_GCODE_STATE,
  then gc("unregister","GET_POSITION","GCodeMove.cmd_GET_POSITION"), gc("register","GET_POSITION","NamedOffsetManager.cmd_GET_POSITION") (F2c 3.3: E rows 744-749); GET_POSITION is still a base command (registry().find before set_ready is non-null) and keeps help "h3"; the fake gcode_move saw one set_move_transform with a non-null transform and force == true ; the fake returns a previous transform whose get_position() is {1.0, 2.0, 3.0, 4.0}, and transform->get_position() then returns {1.0, 2.0, 3.0, 4.0} without throwing (zero offsets), while transform->move(...) throws NotPortedError "NamedOffsetManager.move: plan 3" }
KC_TEST(misc_offsets_connect_error_texts) { SAVE_GCODE_STATE registered as a base command: ConfigError "SAVE_GCODE_STATE is a base (aka 'when-not-ready') gcode handler, this is not expected. named_offsets cannot be enabled."; GET_POSITION registered as a ready command: "GET_POSITION is not a base (aka 'when-not-ready') gcode handler, this is not expected. named_offsets cannot be enabled.";
  RESTORE_GCODE_STATE absent: "RESTORE_GCODE_STATE command is not registered, named_offsets cannot be enabled."; no fake ratos: "Unknown config object 'ratos'" (each in its own TestPrinter) }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-offsets misc_offsets_` ends `0 passed, 3 failed, 0 skipped`.
- [ ] **Step 3: Implement** the constructor (no read, two handlers, `lookup_object("gcode")`, three commands, a real `get_position`, `_handle_motor_off` is `shell_event("NamedOffsetManager._handle_motor_off", 3)` (contract §6.4: plan 3), a shell plan 3 for `move` and plan 4 for the commands) and `_handle_connect` in the order of `R/named_offsets.py:115-140`: `_override_command` x3 (the base test is `registry().find(name)` while the registry is not ready, `is_base != when_not_ready` is the error of the first test, `take_command`, a missing entry is the error of the third, then `register_command(name, owner, shell, when_not_ready, help)` with the taken entry's help), then `lookup_object("ratos")` (raises `ConfigError("Unknown config object 'ratos'")`), `lookup_as<GCodeMove>("gcode_move")` and `set_move_transform(this, true)`; the name in the texts is `config.get_name()`.
- [ ] **Step 4: See it pass**: `KT s2-p3-misc-offsets misc_offsets_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** subject `kc: misc named_offsets`.

### Task R.12: `ratos`

**Files:**
- Create: `host/src/kc/misc/ratos.cpp`, `host/test/kc/p3/test_misc_ratos.cpp`
- Modify: `host/src/kc/misc/factories_misc.cpp`, `host/include/ph/kc/labels_misc.h`

**Interfaces:**
- Consumes: contract §6.4 row `ratos`, §4.17; R.1; R.8 `VirtualSd::sdcard_dirname()`; F2c 3.2, 6.6, 7.2; `R/ratos.py:103-178, 226-244` (by path and line only; every `desc_*` string is copied verbatim and split into adjacent literals where it holds a marker word).
- Produces: `make_ratos` (label `RatOS`, status true; row `ratos`, `load_config`, Implemented, unit `Ratos`); labels `RatOS._connect`, `RatOS._handle_shutdown` and `RatOS.cmd_<method>` for the 18 commands (method name = command name without a leading underscore).

- [ ] **Step 1: Write the failing tests** (`misc_ratos_`; `Names` = the 18 command names in this order, F2c 3.2: HELLO_RATOS CACHE_IS_GRAPH_FILES SHOW_IS_GRAPH_FILES CONSOLE_ECHO `std::string("RATOS") + "_LOG"` PROCESS_GCODE_FILE ALLOW_UNKNOWN_GCODE_GENERATOR BYPASS_GCODE_PROCESSING _SYNC_GCODE_POSITION _CHECK_BED_MESH_PROFILE_EXISTS _RAISE_ERROR _TRY _DEBUG_ECHO_STACK_TRACE _MOVE_TO_SAFE_Z_HOME _BEACON_CHECK_DIRECTIONAL_REPEATABILITY _CAMERA_SNAPSHOT BEACON_PROBE_CLEAN SET_ZERO_REFERENCE_POSITION; the owner of each is `"RatOS.cmd_"` plus the name without a leading underscore):

```cpp
KC_TEST(misc_ratos_reads_once_recorded) { "[ratos]\nallow_unknown_gcode_generator: True\n": exactly four tracker entries, in order: enable_gcode_transform bool false, bypass_post_processing bool false, allow_unknown_gcode_generator bool true, allow_unsupported_slicer_versions bool false (the second round of reads adds none, F2c 3.2) }
KC_TEST(misc_ratos_registers_18_commands_then_two_handlers) { rows after lo("ratos","ratos","Printer._read_config"): the 18 gc("register",<name>,<owner>) rows consecutive and in the order of Names, then eh("klippy:connect","RatOS._connect"), then eh("klippy:shutdown","RatOS._handle_shutdown");
  helps (set_ready, find(name)->help): each equals the string literal of its `desc_*` line of `R/ratos.py` (`command grep -n 'desc_' R/ratos.py`; the implementer pastes the 18 literals into the expected table in the order of Names, a literal that holds a marker word as adjacent literals, the one of the log command ends with a space), and their sizes in that order are 30 33 48 24 23 39 86 42 137 140 130 41 182 77 97 273 83 67 (F2c T#4089-4106: the cross-check of the paste); class_label "RatOS" }
KC_TEST(misc_ratos_connect_lookups_and_errors) { fakes set with registry().set: "gcode_macro Rat" "OS", "gcode_macro CALCULATE_PRINTABLE_AREA", toolhead, display_status, and the real "virtual_sdcard" (loaded through its factory with the fake gcode_move); config without dual_carriage, rmmu_hub, bed_mesh, beacon sections: run_loop connect writes inv("klippy:connect","RatOS._connect") and does not throw (no other row);
  (each error in a fresh TestPrinter, same order as the source, K/klippy.py:76-78) without virtual_sdcard: KcError what() == "'NoneType' object has no attribute 'sdcard_dirname'"; without display_status: ConfigError "Unknown config object 'display_status'"; with a "[bed_mesh]" section and no bed_mesh object: "Unknown config object 'bed_mesh'" }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-ratos misc_ratos_` ends `0 passed, 3 failed, 0 skipped`.
- [ ] **Step 3: Implement** the constructor in the order `lookup_object("gcode")`, `load_settings` (four `getboolean(..., PyVal::boolean(false))`), `register_commands` (18 `register_command(name, owner, shell_handler(owner, 4), false, desc)`), the two handlers, `load_settings` again; `_connect` real: `lookup_object("virtual_sdcard", nullptr)` then its `sdcard_dirname()` (a null pointer is the `KcError` of the test), lookups of the two macro objects (the first name is written `"gcode_macro " "RatOS"`), `toolhead`, `display_status`, `has_section` checks with `lookup_object("dual_carriage", nullptr)`, `lookup_object("rmmu_hub", nullptr)`, `lookup_object("bed_mesh")`, `lookup_object("beacon")`, and `register_command_overrides` (nothing without a `resonance_tester` section); `_handle_shutdown` is `shell_event("RatOS._handle_shutdown", 4)`.
- [ ] **Step 4: See it pass**: `KT s2-p3-misc-ratos misc_ratos_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** subject `kc: misc ratos`.

### Task R.13: `save_variables`

**Files:**
- Create: `host/src/kc/misc/save_variables.h`, `save_variables.cpp`, `host/test/kc/p3/test_misc_savevars.cpp`
- Modify: `host/src/kc/misc/factories_misc.cpp`, `host/include/ph/kc/labels_misc.h`

**Interfaces:**
- Consumes: contract §6.4 row `save_variables`, §4.7 (`HostEnv::vfs()`, `expanduser`), `ph::cfg::variables_read` and `VarEntry` (`savevars.h`), `ph::cfg::FileSource::read`, `FileSink::write_replace`, `stat` (`vfs.h`); the base `TestHostEnv` mounts its `MemBackend` at `/home/pi` as source and sink, so `write_replace` into an existing directory succeeds (contract §3.1 row `p3_testenv.h`); R.1; F2c 3.7; `K/extras/save_variables.py:10-35`.
- Produces: `class SaveVariables` (label `SaveVariables`, status true; `const std::vector<ph::cfg::VarEntry>& variables() const`), `make_save_variables`; row `save_variables` (`load_config`, Implemented, unit `SaveVariables`); labels `SaveVariables.cmd_SAVE_VARIABLE`.

- [ ] **Step 1: Write the failing tests** (`misc_savevars_`; the file goes in through `t.env.put("printer_data/config/vars.cfg", text)`; the section text is `[save_variables]\nfilename: ~/printer_data/config/vars.cfg\n`):

```cpp
KC_TEST(misc_savevars_loads_existing_file) { file "[Variables]\nalpha = 1\nbeta = 2.5\n": variables() names == {"alpha","beta"}; tracker (save_variables,filename) str "~/printer_data/config/vars.cfg" (the raw text); the only row after lo("save_variables","save_variables","Printer._read_config") is gc("register","SAVE_VARIABLE","SaveVariables.cmd_SAVE_VARIABLE") and no other;
  help "Save arbitrary variables to disk"; class_label "SaveVariables"; has_get_status true }
KC_TEST(misc_savevars_creates_missing_file) { no file: after the load t.env.vfs().stat("/home/pi/printer_data/config/vars.cfg") == ph::cfg::NodeKind::File and reading it gives ""; variables() empty }
KC_TEST(misc_savevars_unparsable_file) { file "[Variables]\nx = (\n": ConfigError "Unable to parse existing variable file"; a second sub-case, a file whose option name is the two bytes 0xC3 0xA9 (valid UTF-8, so only the `host_refused` flag can refuse it), gives the same ConfigError }
KC_TEST(misc_savevars_missing_directory) { "filename: ~/nodir/x.cfg": throws ph::kc::KcError (not ConfigError) with what() == "[Errno 2] No such file or directory: '/home/pi/nodir/x.cfg'" }
```

- [ ] **Step 2: See it fail**: `KT s2-p3-misc-savevars misc_savevars_`. Expected: the build fails (`save_variables.h: No such file or directory`).
- [ ] **Step 3: Implement** in Klipper's order: `get("filename")` (required), `printer.env().expanduser`, `stat`: `NodeKind::None` creates the file with `write_replace(path, "")` (a failing write is the `KcError` of the test), read through `vfs().read(path, text, 1 << 20)`: any non-zero return code, `kFsTooBig` included, is `ConfigError("Unable to parse existing variable file")`; then `VarsRead r = variables_read(text)`: `if (!r.ok || r.host_refused)` the same `ConfigError` (`host_refused` is a separate flag of `savevars.h` that can be set while `ok` stays true); then `lookup_object("gcode")` and `register_command("SAVE_VARIABLE", lbl::SaveVariablesCmdSAVEVARIABLE, shell_handler("SaveVariables.cmd_SAVE_VARIABLE", 4), false, "Save arbitrary variables to disk")`.
- [ ] **Step 4: See it pass**: `KT s2-p3-misc-savevars misc_savevars_` ends `4 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** subject `kc: misc save_variables`.

### Task R.14: the rows of `register_misc_factories`

**Files:**
- Create: `host/test/kc/p3/test_misc_factories.cpp`
- Modify: `host/src/kc/misc/factories_misc.cpp` (only if the test shows a row or field that differs from contract §6.4)

**Interfaces:**
- Consumes: contract §4.3 (`FactoryTable::find`, `entries`, `construction_hooks`), §6.4, D33 (rows with both functions null belong to the core and motion, not here); every earlier task.
- Produces: the pinned table of the misc track (18 rows and one construction hook), which D33 and `startable()` read.

- [ ] **Step 1: Write the failing test**:

```cpp
KC_TEST(misc_factories_table_rows) {   // a bare FactoryTable; register_misc_factories(f); columns: module, status, has load_config, has load_config_prefix, unit
  error_mcu Impl 1 0 "PrinterMcuError"; gcode_macro Impl 1 1 "PrinterGCodeMacro"; delayed_gcode Impl 0 1 "DelayedGcodeObj"; ratos_homing Impl 1 0 "RatosHoming"; ratos Impl 1 0 "Ratos"; named_offsets Impl 1 0 "NamedOffsets"; fastconfig Impl 1 0 "FastConfig";
  save_variables Impl 1 0 "SaveVariables"; virtual_sdcard Impl 1 0 "VirtualSd"; print_stats Impl 1 0 "PrintStats"; pause_resume Impl 1 0 "PauseResume"; display_status Impl 1 0 "DisplayStatus"; respond Impl 1 0 "HostResponder"; statistics Impl 1 0 "PrinterStats";
  tuning_tower Impl 1 0 "TuningTower"; gcode_shell_command Stub 0 1 "stub"; resonance_generator Stub 1 0 "stub"; screws_tilt_adjust Stub 1 0 "stub"; entries().size() == 18; construction_hooks() has exactly one entry {name "webhooks", order 20} }
```

- [ ] **Step 2: Run the table test: it passes at once when R.1-R.13 are right**: `KT s2-p3-misc-rows misc_factories_` ends `1 passed, 0 failed, 0 skipped` when every earlier task is right; a failing line names the module, and the fix is in `factories_misc.cpp`.
- [ ] **Step 3: Implement** the correction named by the failing line (none expected).
- [ ] **Step 4: See it pass**: `KT s2-p3-misc-rows misc_factories_` ends `1 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** subject `kc: misc factory table test`.

### Task R.15: merge readiness: branch gate, label coverage, as-built note

**Files:**
- Create: `docs/dev/kc-as-built-p3-misc.md`

**Interfaces:**
- Consumes: HO-G (`g4.sh`), HO-1, HO-2 merged into `s3-misc`; contract §2.1 (the misc row), §8.2, §8.3; R.1 to R.14.
- Produces: the misc as-built note (frozen interfaces, measured numbers, deviations); a green branch gate.

- [ ] **Step 1: Whole group.** `KT s2-p3-misc-all misc_` ends `46 passed, 0 failed, 0 skipped` (R.1 3, R.2 3, R.3-R.4 8, R.5-R.6 8, R.7 3, R.8 4, R.9 3, R.10 3, R.11 3, R.12 3, R.13 4, R.14 1; a task that added a test changes this line and the `46` below). Then `JT --name s2-p3-misc-names --target kc_p3_tests --run "./kc_p3_tests --list"` prints, after the line `----- run output -----` (cut the job output there first: `sed -n '/^----- run output -----$/,$p' | sed 1d`; the lines before it are the build log and name `test_misc_*.cpp`), only names that start with `core_`, `mcu_` or `misc_` (the tests that arrived with HO-1 and HO-2); of those, `command grep -c '^misc_'` prints 46 and `command grep '^misc_' | command grep -E '.(core|mcu|motion|io|misc)_'` prints nothing (the substring rule of contract §3.9).
- [ ] **Step 2: Label coverage** (stage `labels` is partial on this branch, so check by hand): `KN --name s2-p3-misc-labels --fetch misclab:/home/joseph/klipper-esp32-full/wt-s3-misc/host/test/kc/out/misc-labels -- 'mkdir -p $KC_WORK/misclab && python host/tools/kc_cmp/kc_cmp.py labels --cut config --ref host/test/kc/ref/c00 > $KC_WORK/misclab/labels.txt'` ends with the line `labels: <n> distinct`; then on the laptop `sed -n 's/^label //p' host/test/kc/out/misc-labels/labels.txt | command grep -E '^(GCodeMacro|DelayedGcode|RatOSHoming|RatOS|NamedOffsetManager|ImmutablePrinterConfigStatusWrapper|SaveVariables|VirtualSD|PrintStats|PauseResume|DisplayStatus|HostResponder|PrinterSysStats|PrinterStats|PrinterMCUError|TuningTower|ScrewsTiltAdjust|ResonanceGenerator|ShellCommand)\.' | sort -u > host/test/kc/out/misc-labels/need.txt`, then `test -s host/test/kc/out/misc-labels/need.txt` (an empty file would make the `comm` check pass vacuously) and `wc -l < host/test/kc/out/misc-labels/need.txt` (at least the number of misc registration sites in the cut; the count goes into the as-built note), `sed -n -e 's/" "//g' -e 's/^.*= "\(.*\)";.*$/\1/p' host/include/ph/kc/labels_misc.h | sort -u > host/test/kc/out/misc-labels/have.txt`, and `comm -13 host/test/kc/out/misc-labels/have.txt host/test/kc/out/misc-labels/need.txt` prints nothing (a line it prints is a label that `labels_misc.h` lacks: add it to the owning task's constants and the array `kLabelsMisc`; the one held in `labels_core.h` is not misc's).
- [ ] **Step 3: Commit everything, then the branch gate.** `git status --short` prints nothing; run `GATE_PREFIX=s2-p3-misc- host/tools/kc_gate.sh G4 --track p3 --branch`. Pass lines: `g4 inputs: 32 scenarios [ok]`, `g4 inputs: refs.sha256 holds 32 scenario keys [ok]`, `g4 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]`, `g4 inputs: 32 references hold settings.jsonl and objects.jsonl [ok]`, `g4 build musl: kc_p3_tests [ok]`, `g4 build glibc: kc_run [ok]`, `g4 unit misc: 46 passed, 0 failed, 0 skipped [ok]`, `g4 pi: 32 private homes built [ok]`, `g4 san unit: <n> passed, 0 failed, 0 skipped [ok]` (`<n>` at least 46), the shared `paths` and `old` lines, and a last line that starts `GATE G4: PASS (partial:` and names `motion` and `io`. Stages 5 `run`, 6 `compare`, 7 `labels`, 8 `thermistor` and the `kc_run` part of stage 9 print the partial note `needs motion io` and stay partial until the merged tree (`--track m`, which accepts none). Any `[FAIL` is a task defect: fix it in the owning task's files and rerun.
- [ ] **Step 4: Write `docs/dev/kc-as-built-p3-misc.md`** with: the frozen interfaces (the private headers of `host/src/kc/misc`: `shell.h`, `pathutil.h`, `webhooks_obj.h`, `gcode_macro_obj.h`, `virtual_sdcard.h`, `save_variables.h`, `error_mcu.h`; the 19 `make_*` factory functions and the 18 rows plus the hook of R.14; `replay_stub` semantics of R.3; the constants added to `labels_misc.h`, counted); the measured numbers (46 tests, the gate lines of Step 3 with the job names, the `labels` count and the `need.txt` line count of Step 2); the deviations: `webhooks` mux value list printed as `{'a', 'b'}`, `max_freq` bound of `resonance_generator` static 5.0, `gcode_shell_command` without the `shlex` split, `fastconfig._handle_connect` empty, `save_variables` treats a refused name or a file over 1 MiB as the parse error, a failed file creation is a `KcError` with the Errno text of a missing directory only, `statistics.handle_ready` never arms the timer (file mode), the waiver reason of the three stubs reads `ported in ph_kc: stub`, `error_mcu.add_clarify` stores nothing, the raspberry_pi stub is io's; and the open items for plan 3 (shell bodies by class, with their `NotPortedError` plan numbers: 3 for the `named_offsets` transform and `_handle_motor_off` and for `screws_tilt_adjust`, 4 for the rest, `PrinterSysStats._disconnect` (plan 4) among them). The text holds no marker word, no LAN address, no personal name other than "the owner". Rule 7 is also checked mechanically: `command grep -n -i -E 'jose[p]h|@|[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+|wi-?fi' docs/dev/kc-as-built-p3-misc.md` prints nothing.
- [ ] **Step 5: Commit** subject `kc: misc as-built note`; then `GATE_PREFIX=s2-p3-misc- host/tools/kc_gate.sh G4 --track p3 --branch --only 10` ends `gate: stages 10 done (partial run, no verdict)` with the `paths` lines `[ok]` (a docs-only commit needs only the `paths` rerun).

The controller merges `s3-misc` into `stage2-core` when the branch gate and the note are committed; **HO-4 point: once motion, io and misc are all merged the controller merges `stage2-core` into `s3-gate`** (the gate track's G.5 waits for it).
