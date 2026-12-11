# Stage 2 kc: as built, plan 3 sta track (P4)

Written by Task ST.9 on branch `s4-sta` (tasks ST.1 to ST.8 reviewed and committed; the whole track is the A-set of milestone A, merged once). Every number below was printed by a cluster job named beside it, or is copied from the task reports of ST.1 to ST.8 with text filters only. The laptop ran git, text filters and `kc_check_paths.sh`; every compile and test ran on the jogelab cluster. Contract means `docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 151 ("Changes N" is an entry of its last section).

The branch holds `run`'s A-set through the sync `49c030c` (`kc: sync stage2-core into s4-sta`, after `408569f` `kc: merge run A-set (plan 3)`), which ST.8 needed for `process_commands`, `run_script_from_command`, `begin_line` and the real `GCodeDispatch._handle_disconnect` (contract 2.2, Changes 69).

## Merge readiness (contract 2.1 last paragraph, 8.4)

The verdicts below were taken on the clean committed tree `41c2a00cea829032faedad5bf77f4cdf6482f9be` (the ST.8 commit). This note is the only later commit, and it is docs only.

| Check | Command (shorthands of the track context) | Result |
|---|---|---|
| Old executables and the group | ST.9 Step 1, `JW JT --name s2-p4-sta-final` (job 9893, `jogewindows`) | `kc_t0_tests` `6 passed, 0 failed, 0 skipped`; `kc_p2_tests` `67 passed, ...`; `kc_p3_tests` `337 passed, ...` (the T0.1 floors of `kc-as-built-p4-base.md`); `kc_p4_tests` `95 passed, 0 failed, 0 skipped`; `./kc_p4_tests p4sta_` `24 passed, 0 failed, 0 skipped`; listed `p4sta_` names `24`; listed names that are not this track's `71` (`p4t0_` 2 and `p4run_` 69 from the sync), so 95 = 24 + 71 |
| `kc_p1_tests` | `JV JT --name s2-p4-sta-ut --target kc_p1_tests` (job 9896, `jogelab-vm`, which sees `/shared` for the two W1 replay tests) | `132 passed, 0 failed, 0 skipped` (T0.1's 131 plus T0.3's PR9 test, Changes 112) |
| Sanitizers | ST.9 Step 2, `JW JT --name s2-p4-sta-san` (job 9895, `-DKC_SANITIZE=ON`) | `asan-init kc_p4_tests 1`; `./kc_p4_tests p4sta_` last line `24 passed, 0 failed, 0 skipped`; 0 lines with `AddressSanitizer` or `runtime error:` in the job output (counted with `grep -c` over the whole captured output) |
| Config-phase regression | `KG G4 --only 4,5,6,11` | `g4 pi: 74 private homes built [ok]`, 74 `g4 run <id>: ... [ok]` lines, `g4 compare: 74 of 74 scenarios equal [ok]` (`m01`: `cfg 98/98`, `obj 45/45`, `e cut 202/202`, `k cut 1/1`, `m C 21/21`; `c00`: `cfg 904/904`, `obj 278/278`, `e cut 1100/1100`), the old floors exact, no `[FAIL`; last line `gate: stages 4,5,6,11 done (partial run, no verdict)` |
| Guard | `bash host/tools/kc_check_paths.sh` | `kc_check_paths: ok (10 checks, 1 stubs)`; the RTTI literal stays 14 (this track adds no `dynamic_cast` line) |
| Branch gate | `KG G5 --branch` | the base's stub `g5.sh` only (gate A is not merged yet, so no `g5 unit p4sta:` line exists here): stages 1 to 9 print `g5 <stage> partial (needs the gate track) [ok]`, `paths` and `old` ran for real (below); last line `GATE G5: PASS (partial: inputs, build, unit, pi, ckpt, run, compare, fuzz, sanitizers)` |

The E rows of the config phase are byte-identical for all 74 scenarios (the 32 old ids among them): the `PrinterSysStats._disconnect` and `PrinterHeaters.turn_off_all_heaters` handler rows keep their labels, because ST.2 and ST.5 changed only the bodies behind the registrations, never the registration lines.

The `paths` and `old` lines of `KG G5 --branch`:

```
paths kc_check_paths: ok (10 checks, 1 stubs) [ok]
paths clean tree [ok]
paths head 41c2a00cea829032faedad5bf77f4cdf6482f9be [ok]
paths numerics_lint [ok]
old ctest 100% tests passed [ok]
old ctest skipped 0 [ok]
old ctest total 9 [ok]
old ph_tests passed 35839 >= 35839, failed 0 [ok]
old gcode_rt_tests passed 8750 >= 8750, failed 0 [ok]
old ratos_diff match 936 >= 936, mismatch 0 [ok]
old gcode_rt_diff match 106 >= 106, mismatch 0 [ok]
old cfg_tests passed 34169 >= 34169, failed 0 [ok]
old nm ph::kc none [ok]
old compile-commands: 286 kc commands [ok]
```

The compile-commands count is 286, against 280 after `run`: the six new test files `host/test/kc/p4/test_sta_*.cpp`.

What this branch cannot show (8.4): with gate A's `g5.sh` the `unit` stage would print `g5 unit p4sta: 24 passed, 0 failed, 0 skipped [ok]` and `g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]`; that line first appears on the merged tree or after gate A reaches this branch. The integration verdicts of this track are the controller's: at HO-A the `ckpt` stage (the EOF tail's `turn_off_all_heaters` and the epilogue's `PrinterSysStats._disconnect` run in `m21`); at HO-B every scenario's `extruder` object of the S record (mve's body over `Heater::get_status` and `can_extrude`) and, because the S writer walks every registered object (D13), a built `heaters`, `webhooks` and `system_stats` body in every S record even though D2's projection does not compare them. The A-set merge evidence of overview row 5 (the detached worktree at the marker sha, `KG G5 --only 10,11` and the `s2-p4-sta-aset` job) is the controller's.

## Tests

24 `p4sta_` tests in six files: `test_sta_heater.cpp` 3 (ST.1), `test_sta_heaters.cpp` 7 (ST.2 4, ST.3 3), `test_sta_webhooks.cpp` 2 (ST.4), `test_sta_sysstats.cpp` 3 (ST.5 1, ST.8 2), `test_sta_template.cpp` 6 (ST.6 5, ST.8 1), `test_sta_shells.cpp` 3 (ST.7). Every name holds `p4sta_` once, at position 0. Under ASan and UBSan all 24 pass with no sanitizer line (job 9895). The one plan 2 test line edited is `host/test/kc/p3/test_io_heaters.cpp:61` (ST.2, in the commit of the code): the pin of `PrinterHeaters.turn_off_all_heaters: plan 4` became the call `h->turn_off_all_heaters();`, which must not throw (no heater in that rig). `kc_p3_tests` stays 337.

## Frozen interfaces as built

`host/src/kc/io/heater.h`, `HeaterUnit` (ST.1, ST.2; contract 4.11, 7.3):

```cpp
bool can_extrude() const override { return can_extrude_; }      // heaters.py:34-36 (true in file mode)
void set_temp(double degrees) override;                          // heaters.py:104-110: CommandError("Requested temperature (%.1f) out of range (%.1f:%.1f)"), 0 skips the check
StatusVal get_status(double eventtime) override;                 // heaters.py:139-145: temperature = py_round(smoothed_temp, 2), target, power; three reals in this order
void set_smoothed_and_pwm(double smoothed_temp, double last_pwm_value);   // the two fields plan 4's temperature_callback and set_pwm assign
// private: double target_temp_ = 0., smoothed_temp_ = 0., last_pwm_value_ = 0.;
```

`host/src/kc/io/heaters.h`, `HeatersUnit` (ST.2, ST.3):

```cpp
StatusVal get_status(double eventtime) override;                 // heaters.py:306-309: available_heaters, available_sensors, available_monitors, each a List of Str (an empty one stays a List)
void turn_off_all_heaters(double print_time = 0.) override;     // heaters.py:310-312: set_temp(0.) on every heater in insertion order; the argument is unused
```

The `gcode:request_restart` handler of the constructor (T0.7's lambda) reaches the real `turn_off_all_heaters`; its registration line and label did not change.

`host/src/kc/misc/webhooks_obj.h`, `WebHooksObj` (ST.4): `explicit WebHooksObj(Printer& printer)` (a `Printer& printer_` member; `webhooks_add_early` passes the printer) and `StatusVal get_status(double eventtime) override`, which returns `state` (the category of `get_state_message()`) then `state_message` (its text) (webhooks.py:392-394).

`PrinterSysStats` (`host/src/kc/misc/statistics.cpp`, anonymous namespace; ST.5): `get_status` returns `sysload` real 0.0, `cputime` real 0.0, `memavail` integer 0 (statistics.py:47-50); the `klippy:disconnect` handler (label `lbl::PrinterSysStatsDisconnect`) is the lambda that sets the private `mem_file_open_` to false (statistics.py:20-23: idempotent, no visible effect, F7 3.11 e). `mem_file_open_` is set in the constructor from `read_proc_meminfo`'s result and is otherwise never read, by design.

`host/src/kc/misc/gcode_macro_obj.h` (ST.6, ST.8):

```cpp
class GCodeTemplateObj : public GCodeTemplate {      // gcode_macro.py:62-85 TemplateWrapper
public:
    GCodeTemplateObj(Printer& printer, std::string text);
    const std::string& text() const override;
    void run_gcode_from_command() override;          // empty text: printer_.gcode().run_script_from_command(std::string()), one counted empty line; else NotPortedError("GCodeTemplate.run_gcode_from_command", 4)
private:
    Printer& printer_;
    std::string text_;
};
// PrinterGCodeMacroObj: overrides load_template_handle (the plan 2 body of load_template moved here: the config.get with Dflt, the cache compile,
// the ConfigError "Error loading template '<section>:<option>': ..." text) and load_template, which is load_template_handle(...)->text();
// a private Printer& printer_ is declared before cache_ and store_.
// GCodeMacroObj: StatusVal get_status(double) override, the shell NotPortedError("GCodeMacro.get_status", 4) (gcode_macro.cpp:55).
```

`TuningTowerObj` (`host/src/kc/misc/tuning_tower.cpp`; ST.7): `is_active() const override { return active_; }` with a private `bool active_ = false` (tuning_tower.py:102-103, `normal_transform is not None`); nothing sets it (the `TUNING_TOWER` command is a plan 4 shell).

`host/test/kc/p4/sta_testenv.h` (ST.1, ST.7; every name in an anonymous namespace, prefix `Sta`/`sta_`): the config texts `kStaMcu`, `kStaExtruder`, `kStaBed`, `kStaTmc`; the doubles `StaErrorMcu`, `StaMacro`, `StaEnable`, `StaStepperEnable`, `StaForceMove`, their four factories, `sta_add_doubles`, `sta_add_rows`; `StaRig` (the TestPrinter branch of plan 2's `IoRig`: `p()`, `sec()`, `root`, `mark()`, `since()`); `sta_heater`; `sta_what` (ConfigError, then CommandError, then NotPortedError, then other); `StaGCodeMove`, its factory, `sta_misc_rows`; `StaMisc` (derives from `TestPrinter`: `p()`, `e_rows()`, `load(section)`).

Objects of the 14 of a bare run (contract 4.2, Changes 66) that this track delivers: `heaters`, `webhooks`, `system_stats`, and the heater body under `extruder` (`Heater::get_status`; the `extruder` object itself is mve's).

## Shells

Retired (plan 2 shells, both plan 4 texts): `heaters.cpp:99` `PrinterHeaters.turn_off_all_heaters` (ST.2) and `statistics.cpp:22` `PrinterSysStats._disconnect` (ST.5), with the plan 2 pin `test_io_heaters.cpp:61` (contract 3.8, Changes 46). The declaration-rule defaults of contract 4.11 that this track overrides with real bodies: `Heater.get_status`, `Heater.can_extrude`, `Heater.set_temp`, `PrinterHeaters.turn_off_all_heaters` (the interface default, plan 3), `PrinterHeaters.get_status`, `WebHooks.get_status`, `PrinterSysStats.get_status`; the defaults stay in the `units/*.h` headers for the plan 2 doubles.

Renumbered from plan 3 to plan 4 (ST.7): `tmc2209.cpp:27` `TMCVirtualPinHelper.setup_pin` and `screws_tilt_adjust.cpp:41` (the `register_command` call; the `shell_handler` literal is on `:42`; lines as of the final review fix) `ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE`.

New plan 4 shells: `GCodeMacro.get_status` (`gcode_macro.cpp:55`, ST.6) and the non-empty branch of `GCodeTemplate.run_gcode_from_command` (`gcode_macro_module.cpp:18`, ST.6 and ST.8; the same text as the T0.7 `TextTemplate` default). No plan 3 site is left in this track's source files.

## Deviations (each with its reason)

1. **The default `load_template_handle` works (Changes 107).** T0.7's default of `PrinterGCodeMacro::load_template_handle` is a working `TextTemplate`, not a declaration-rule shell, and ST.6's `PrinterGCodeMacroObj` overrides both it and `load_template` (its `load_template` calls its own `load_template_handle`, so there is no loop). Plan 2's `FakeMacro` overrides only `load_template`, so the plan 2 tests that build `[probe]` keep working when hom takes its templates through the handle.
2. **The two `klippy:disconnect` tests of `system_stats` are ST.8's**, not ST.5's: they send the event through the printer and need run's real `GCodeDispatch._handle_disconnect` (a plan 4 shell before the sync would throw first).
3. **Copied fixtures (contract 3.5, Changes 29 and 111).** `StaRig`, `StaMisc` and their doubles are a copy of plan 2's `IoRig` and fakes, the duplication that contract 3.5 and Changes 29 mandate: reviewers do not raise it, and it is an open item of M.2's index. `StaForceMove` is a partial copy (no `FakeStepper`, no `add()`, so its `lookup_stepper` always throws, as its comment says); no sta test adds a stepper (ST.1 review).
4. **A non-empty template stays plan 4 (contract 4.11)**, although a whitespace-only text would render to blank lines that Klipper runs; only the empty text runs here (one counted empty line).
5. **Reasonable readings taken by the tasks:** ST.6 gave `PrinterGCodeMacroObj` a `Printer&` member (the handle needs the printer; the plan 2 constructor did not keep it); ST.8's template test opens with ST.6's one-line preface before the brief's statements. No expected value changed.

## UNVERIFIED carried forward

- **The counted line of an empty template** is checked at unit level by ST.8 (`p4sta_template_empty_run_is_one_counted_line`: `Recorders::gline` rises by one per run, twice, through run's `process_commands` and `begin_line`) now that `run` is merged; end to end it is first observed at G6 by `h07`-`h10` through hom (the `ProbeEndstopWrapper` templates).
- **`PrinterHeaterBed::get_status`** (heater_bed.py:12, the heater's status) has no owner in contract 3.5 (Changes 47): no bare config holds `[heater_bed]`; it stays the `Module` default shell `NotPortedError("PrinterHeaterBed.get_status", 3)`, and the owner-chain S record reaches it in plan 4, whose first heater task renumbers it.
- **The heater's status values in a run.** In file mode `smoothed_temp_` and `last_pwm_value_` stay 0. (nothing assigns them before plan 4's `temperature_callback`), so the heater part of the `extruder` object is expected as `temperature` 0.0, `target` 0.0 and `power` 0.0 in every S record; verified by the controller at HO-B (G5 `compare` with `--s-objects toolhead,gcode_move,extruder`). `set_smoothed_and_pwm` is reached only by the unit tests.

## Measured numbers

- `kc_p4_tests`: 95 names (`p4t0_` 2, `p4run_` 69, `p4sta_` 24), all pass (job 9893); `p4sta_` alone 24 of 24 (jobs 9893 and 9895).
- `kc_t0_tests` 6, `kc_p2_tests` 67, `kc_p3_tests` 337 (job 9893); `kc_p1_tests` 132 on `jogelab-vm` (job 9896).
- Sanitizer build: `asan-init kc_p4_tests 1`, 24 of 24 `p4sta_` pass (job 9895).
- `kc_check_paths: ok (10 checks, 1 stubs)` before every commit of the track; the RTTI literal stays 14.
- G4 `--only 4,5,6,11` on `41c2a00`: 74 of 74 equal, old floors exact, `old compile-commands: 286 kc commands`.
- G5 `--branch` on `41c2a00`: the 14 `paths` and `old` lines above; `GATE G5: PASS (partial: inputs, build, unit, pi, ckpt, run, compare, fuzz, sanitizers)`.
- The three ST.9 unit jobs and the sanitizer job rebuilt nothing (`ninja: nothing to do`): their build directories were already current with the sources of `41c2a00`; the counts match the listed names of that tree.

## Final review fixes (plan 3)

- **`Heater::set_temp`'s range error is never cut** (finding D-run minor `heater.cpp:87`). The text was formatted into a fixed `char[256]`, so a long `%.1f` (1e300 prints 303 characters, the text 352) lost its tail where Python's `%` has no limit. The body (only the body: the interface of contract 4.11 is frozen) sizes the text with a first `snprintf`. Test `p4sta_heaters_set_temp_range_error_text_is_never_cut` (the literal equals CPython 3.13's `'%.1f' % 1e300`, checked on the cluster head node).
- **A NaN prints `nan` in the sta texts** (the final review's NaN-sign rule). CPython's `%`-formatting prints every NaN as `nan`; glibc's `printf` prints a sign-bit NaN as `-nan`, and `-nan` passes every minval/maxval/above check. Two sites changed, each clearing the sign bit of a NaN before `snprintf`: `heater.cpp` `set_temp` (`min_temp: -nan` or `max_temp: -nan` reach the range error text; `degrees` itself is never NaN there) and `stubs/screws_tilt_adjust.cpp` `default_screw_name` (`screwN: -nan,...`: the default `screwN_name` lands in the access tracker, so in configfile's settings). Tests `p4sta_heaters_set_temp_range_error_nan_bound_prints_nan` and `p4sta_shells_screws_default_name_nan_prints_nan`. Swept with no real format: `heaters.cpp`, `heater.h`, `heaters.h`, `webhooks.cpp`, `statistics.cpp` (its status reals go through wrt's encoder), `tuning_tower.cpp`, `gcode_macro_module.cpp`, `gcode_macro.cpp` (`std::to_string` of two `size_t` counts only), `tmc2209.cpp`, the four `units/` headers, `webhooks_obj.h`, `gcode_macro_obj.h`.
- RED job 10971 (the three tests fail on the cut text and on `-nan`), GREEN job 10973: `p4sta_` 27 of 27, `kc_p4_tests` 538 of 538, `kc_p3_tests` 337 (the plan 2 screws pins unchanged). `p4sta_` is now 27 tests: `test_sta_heaters.cpp` 9, `test_sta_shells.cpp` 4.

## Open items

- **Files named for later plans:** `gcode_macro.cpp` (`GCodeMacroObj::get_status`, the plan 4 shell: the macro variables live in plan 4's macro store), `gcode_macro_module.cpp` (the non-empty template run), `heater_bed.cpp` (`PrinterHeaterBed::get_status`, above).
- **Stale comments the briefs did not let the track fix** (comment only, no behaviour):
  - `host/src/kc/stubs/screws_tilt_adjust.cpp:4` still says "Execution is a shell (plan 3)" (the shell now names plan 4; ST.7);
  - `host/src/kc/io/heater.h:104` cites `heaters.py:42 and :45` for the three fields; `last_pwm_value` is at `:46` (ST.1 review);
  - `host/src/kc/io/heaters.h:51`: `turn_off_all_heaters` still sits under the group comment `// shells of plan 4` (its own comment is correct; ST.2 review);
  - `host/include/ph/kc/gcode_object.h:21` (run's file) still says `_handle_disconnect: NotPortedError plan 4` (ST.8 review; also in run's as-built note).
- **Coverage the reviews named and the briefs did not ask for:** the `degrees != 0.` skip of `set_temp` is not distinguished (both rig heaters have `min_temp: 0`; a heater with `min_temp: 5` would pin it, ST.2 review); `p4sta_sysstats_disconnect_handler_returns` checks only the last row after two sends, not two handler runs (ST.8 review); the `error` category of `webhooks` status (Printer's branch, ST.4 review).
- **Unused includes** in `test_sta_heaters.cpp` (`heater.h`, `<vector>`; ST.2 review), harmless.
