# Stage 2 kc: as built, plan 3 mcu track (P4)

Written by Task U.12 on branch `s4-mcu` (tasks U.1 to U.11 reviewed and committed; U.7 is the A-set marker, merged at milestone A; U.8 to U.12 are the second part, which merges into `stage2-core` before HO-B). Every number below was printed by a cluster job named beside it, or is copied from the task reports of U.1 to U.11 with text filters only. The laptop ran git, text filters and `kc_check_paths.sh`; every compile and test ran on the jogelab cluster. Contract means `docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 152 ("Changes N" is an entry of its last section).

The branch holds wrt's tasks W.3 to W.7 through exchange X4 (before U.5) and every A-set through HO-A (`fc32b09` `kc: hand-off HO-A`, merged into `s4-mcu` as `c01ab4c`), which brought run's RU.8: the `Printer` constructor installs `chelper::set_tape_log` (contract 4.5, Changes 125), without which the facade rows of U.11 are not written (U.11's first attempt stopped there).

Source: `host/include/ph/kc/mcu_model.h`, `host/include/ph/kc/dictionary.h` (private members), `host/src/kc/codec/dictionary.cpp`, `host/src/kc/mcu/{mcu_model,command_wrapper,digital_out,trsync,endstop}.cpp`; tests `host/test/kc/p4/test_mcu_*.cpp` (eight files) with the helper header `host/test/kc/p4/mcu_testenv.h`. `adc.cpp`, `pwm.cpp`, `clock_file.cpp` and `factories_mcu.cpp` are untouched.

Commits of the track: `78ac22e` U.1 (Dictionary typed constants and build versions), `554d13d` U.2 (mcu fixture and `McuModel::get_status`), `c1fe35e` U.3 (`McuDigitalOut::set_digital`), `e8b813d` U.4 (`McuModel::handle_disconnect`), `8dc4021` U.5 (`McuModel::raw_send`), `840c771` U.6 (identify tape rows), `ad94b18` U.7 (disconnect tape rows; the A-set marker), `b30b1a8` U.8 (`McuTrsync` start, set_home_end_time, stop), `f4e73b5` U.9 (`TriggerDispatch` start, wait_end, stop), `bbb1006` U.10 (`McuEndstop` home_start, home_wait, query_endstop), `c72bc5c` U.11 (homing tape row order test).

## Merge readiness (contract 2.1 last paragraph, 8.4)

The verdicts below were taken on the clean committed tree `c72bc5c3a33c5e06102c5419de95be1b47fe5632` (the U.11 commit). This note is the only later commit, and it is docs only. Everything in this section and in `## Measured numbers` that quotes a job or a gate line (33 `p4mcu_` tests, 245 names in `kc_p4_tests`, `g5 unit p4mcu: 33`) predates the plan 1 defect fix `b3493fb` (merged as `ebe09ff`, see `## Plan 1 defect found at HO-B (contract entry 156)`) and is kept as the historical record of that tree. At HEAD there are 34 `p4mcu_` tests and 246 names in `kc_p4_tests`.

| Check | Command (shorthands of the track context) | Result |
|---|---|---|
| Old executables and the group | U.12 Step 1, `JW JT --name s2-p4-mcu-final` (job 10139, `jogewindows`) | `kc_t0_tests` `6 passed, 0 failed, 0 skipped`; `kc_p2_tests` `67 passed, ...`; `kc_p3_tests` `337 passed, ...` (the T0.1 floors of `kc-as-built-p4-base.md`); `kc_p4_tests` `245 passed, 0 failed, 0 skipped`; `./kc_p4_tests p4mcu_` `33 passed, 0 failed, 0 skipped`; listed `p4mcu_` names `33`; listed names that are not this track's `212` (`p4t0_` 2 and the A-set tests that HO-A put in the branch: `p4run_` 69, `p4wrt_` 41, `p4gcm_` 38, `p4sta_` 24, `p4mod_` 18, `p4mva_` 15, `p4hom_` 3, `p4mvk_` 2; split counted from the test sources with a text filter), so 245 = 33 + 212 |
| `kc_p1_tests` | `JV JT --name s2-p4-mcu-ut --target kc_p1_tests` (job 10137, `jogelab-vm`, which sees `/shared` for the two W1 replay tests) | `132 passed, 0 failed, 0 skipped` (T0.1's 131 plus T0.3's PR9 test) |
| Sanitizers | U.12 Step 2, `JW JT --name s2-p4-mcu-san` (job 10152, `-DKC_SANITIZE=ON`) | `asan-init kc_p4_tests 1`; `./kc_p4_tests p4mcu_` last line `33 passed, 0 failed, 0 skipped`; 0 lines with `AddressSanitizer` or `runtime error:` in the whole captured output (the build's only compiler warnings are in the vendored chelper C files and a jinja header, none in this track's files) |
| Config-phase regression | `KG G4 --only 4,5,6,11` | `g4 pi: 74 private homes built [ok]`, 74 `g4 run <id>: ... [ok]` lines, `g4 compare: 74 of 74 scenarios equal [ok]` (`m01`: `m C 21/21`, `e cut 202/202`, `k cut 1/1`, `cfg 98/98`, `obj 45/45`; `c00`: `m C 45/45`, `m2 C 2/2`, `e cut 1100/1100`, `cfg 904/904`, `obj 278/278`), the old floors exact, no `[FAIL`; last line `gate: stages 4,5,6,11 done (partial run, no verdict)`. The tape is off in config mode, so no tape row of this track appears there; the edits to the identify handler, the connect path and the `McuEndstop` constructor leave the config phase unchanged |
| Guard and RTTI | `bash host/tools/kc_check_paths.sh`; `git diff $(git merge-base HEAD stage2-core) HEAD -- host/src host/include \| command grep -c "^+.*dynamic_cast"`; `command grep -rn "NotPortedError(" host/src/kc/mcu \| wc -l` | `kc_check_paths: ok (10 checks, 1 stubs)`; `0` (also `0` over the whole track diff from HO-0: this track adds no cast and lowers no ratchet); `14` |
| Branch gate | `KG G5 --branch` | the lines below; last line `GATE G5: PASS (partial: g5 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4sta, run, compare, fuzz, sanitizers)` |

The lines of `KG G5 --branch` on `c72bc5c` (the `kc_cmp` detail lines of `ckpt` and the `partial note:` echo lines of stages 6 to 9 left out):

```
g5 inputs: 74 scenarios [ok]
g5 inputs: refs.sha256 holds 74 scenario keys [ok]
g5 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g5 inputs: 74 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]
g5 inputs: fuzz moves: 1000 seeds, generator deterministic [ok]
g5 inputs: fuzz moves: 0 dropped seeds match the pin [ok]
g5 build musl: kc_p4_tests [ok]
g5 build glibc: kc_run [ok]
g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]
g5 unit p4mcu: 33 passed, 0 failed, 0 skipped [ok]
partial note: g5 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4sta (cross-track stage not run on a branch) [ok]
g5 pi: 41 private homes built [ok]
g5 ckpt: m21 ran, end=eof_restart, t=126 rows [ok]
g5 ckpt: m21 tape and M classes equal [ok]
g5 run partial (needs the gate track) [ok]
g5 compare partial (needs the gate track) [ok]
g5 fuzz partial (needs the gate track) [ok]
g5 sanitizers partial (needs the gate track) [ok]
paths kc_check_paths: ok (10 checks, 1 stubs) [ok]
paths clean tree [ok]
paths head c72bc5c3a33c5e06102c5419de95be1b47fe5632 [ok]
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
old compile-commands: 319 kc commands [ok]
GATE G5: PASS (partial: g5 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4sta, run, compare, fuzz, sanitizers)
```

The history holds gate A's `g5.sh` (G.1 to G.5, through HO-A), so `inputs`, `build`, `unit`, `pi` and `ckpt` ran for real, and HO-A is in the history, so `ckpt` ran in full: `m21` ends `eof_restart` with 126 tape rows, tape and M classes equal to the reference, the figures of the controller's HO-A checkpoint (Changes 152). The stages `run`, `compare`, `fuzz` and `sanitizers` print `partial (needs the gate track)`, not `needs HO-B`: their bodies are gate B's (G.6 to G.11), which this branch does not hold yet, so they are still the T0.12 stubs. The `unit` partial note names the other tokens of G5's group list (`GX_GROUPS` in `g5.sh`: `p4hom_` and `p4msh_` are G6 and G7 groups, not in it; `p4hom_`'s 3 A-set tests pass in the Step 1 job).

What this branch cannot show: this track's integration verdicts are the controller's: the tape rows of `m21` at the HO-A checkpoint (`g5 ckpt`, which also passes here), and the D class and T classes of `m01`-`m40` and `h01`-`h06` at HO-B and HO-C (the homing rows of U.8 to U.11 are first compared end to end through hom's homing at G6).

## Tests

34 `p4mcu_` tests in eight files: `test_mcu_dict.cpp` 3 (U.1), `test_mcu_status.cpp` 2 (U.2), `test_mcu_digital.cpp` 4 (U.3 3, with the Review Focus pin `p4mcu_digital_set_digital_clock_beyond_35_bits`, and 1 from the plan 1 defect fix `b3493fb`: `p4mcu_digital_m_record_keeps_64_bit_clock`, see `## Plan 1 defect found at HO-B (contract entry 156)`), `test_mcu_disconnect.cpp` 6 (U.4 2, U.7 4), `test_mcu_rawsend.cpp` 4 (U.5), `test_mcu_tape.cpp` 3 (U.6), `test_mcu_trsync_run.cpp` 7 (trsync 4 of U.8, dispatch 3 of U.9), `test_mcu_endstop_run.cpp` 5 (U.10 4, U.11 1). Every name holds `p4mcu_` once, at position 0; every helper sits in an anonymous namespace except `ph::kc::McuTestAccess` (Changes 42).

Plan 2 test lines removed (contract 3.8, Changes 46), each in the commit of the code that retires its shell: 3 in `host/test/kc/p3/test_mcu_trsync.cpp` for `McuTrsync` (U.8), 3 there for `TriggerDispatch` (U.9), 3 in `host/test/kc/p3/test_mcu_endstop.cpp` (U.10), 1 in `host/test/kc/p3/test_mcu_pins.cpp` (the `set_digital ... plan 4` pin, U.3); and one comment of `host/test/kc/p3/test_mcu_model.cpp` (line 130, now "MCU._disconnect is covered by p4mcu_disconnect_ in kc_p4_tests.", U.4). `kc_p3_tests` stays 337 (`mcu_` group 72 after every task). The two edited plan 2 tests keep their names `mcu_trsync_shells` and `mcu_endstop_shells` although they no longer pin those shells (3.8 lets a track edit only the pinning lines).

## Frozen interfaces as built

### `Dictionary` (contract 4.13; U.1)

```cpp
const std::vector<DictConstant>& typed_constants() const;   // msgproto.py:423-424 get_constants(): every `config` entry, Int or Str, in the order of constants();
                                                            // an entry whose number is not integral makes it throw KcError("Dictionary.typed_constants: constant <name> is a real number")
const std::string& build_versions() const;                  // msgproto.py:409 get('build_versions', ''): "" when the key is absent
// private: std::vector<DictConstant> typed_; std::string build_versions_; std::string bad_real_;   (cleared wherever load_json clears constants_)
```

The T0.7 stubs (`std::logic_error`, Changes 139) are gone; `dictionary.cpp` includes the header-only `<ph/kc/errors.h>`, so `ph_kc_codec` gains no link dependency.

### `McuModel` (contract 4.12, 4.5; U.2, U.4 to U.7)

```cpp
StatusVal get_status(double eventtime) override;   // mcu.py:1001-1002: an empty Dict until _mcu_identify; then mcu_version, mcu_build_versions, mcu_constants
                                                   // (a Dict of the typed constants, StatusVal::integer or StatusVal::str, in dictionary order)
void raw_send(McuMsg& msg);                        // serialhdl.py:256-258: when the tape is enabled the row serialqueue_send(serialqueue, command_queue of msg.cq, bytes,
                                                   // len, min_clock, req_clock, notify_id), then sink_->send(msg); the only caller of the sink's send
                                                   // (CommandWrapper::send and the connect handler's config and init lines call it)
private:
void handle_disconnect();                          // mcu.py:905-907, the klippy:disconnect handler (owner MCU._disconnect, unchanged): while sq_live_ and the tape is
                                                   // enabled the event DRAIN then the row serialqueue_exit(serialqueue); then sq_live_ = false; steppersync_.reset()
friend class McuTrsync;                            // (plan 2)
friend class TriggerDispatch;                      // start makes its completion through printer_.reactor().completion() (U.9)
friend struct McuTestAccess;                       // test_mcu_disconnect.cpp reaches handle_disconnect (U.4)
bool status_ready_ = false;                        // set as the last statement of _mcu_identify (mcu.py:821-823)
bool sq_live_ = false;                             // set where serialqueue_alloc is written, cleared by disconnect (serialhdl.py:201-216)
```

The identify handler (U.6), right after the dictionary loads: when the tape is enabled `call_new("serialqueue_alloc", {11 + 3 * k, 'f', 0}, "serialqueue", sink_queue_->raw())`, then `sq_live_ = true`, then `get_constant_float("CLOCK_FREQ")` and `sync_->connect_file(...)`, then when enabled `serialqueue_set_clock_est(serialqueue, est_freq, conv_time, conv_clock, last_clock)` from `sink_->clock_est()` (TAPE/m01 rows 39-40). The order is serialhdl `connect_file`, ClockSync `connect_file`, as in Klipper: a missing `CLOCK_FREQ` leaves the alloc row written.

### `McuDigitalOut::set_digital` (mcu.py:392-396; U.3)

```cpp
void set_digital(double print_time, int value);   // clock = print_time_to_clock(print_time); queue_digital_out [oid, clock, (value != 0) ^ (invert_ != 0)]
                                                  // with minclock = last_clock_, reqclock = clock; then last_clock_ = clock
// private: int64_t last_clock_ = 0;   (mcu.py:364; Changes 141)
```

The clock argument encodes as `PT_uint32` (VLQ of the low 35 bits: 1000.0 s at 168 MHz is `f1 ec d2 a0 00`) while `min_clock` and `req_clock` stay exact 64-bit values.

### `McuTrsync` (mcu.py:191-224; U.8)

```cpp
void start(double print_time, double report_offset, std::shared_ptr<Completion> trigger_completion, double expire_timeout);
    // stores the completion, resets home_end_clock_; clock = print_time_to_clock(print_time); expire_ticks = seconds_to_clock(expire_timeout);
    // expire_clock = clock + expire_ticks; report_ticks = seconds_to_clock(expire_timeout * .3);
    // report_clock = clock + py_int(double(report_ticks) * report_offset + .5); min_extend_ticks = py_int(double(report_ticks) * .8 + .5);
    // trdispatch_mcu_setup(clock, expire_clock, expire_ticks, min_extend_ticks); trsync_start [oid, report_clock, report_ticks, REASON_COMMS_TIMEOUT]
    // (reqclock report_clock); one stepper_stop_on_trigger per stepper; trsync_set_timeout [oid, expire_clock] (reqclock expire_clock).
    // register_response has no counterpart (no row, no tape).
void set_home_end_time(double home_end_time);    // home_end_clock_ = print_time_to_clock(home_end_time); sends nothing
int stop();                                      // resets the completion; file mode returns kReasonEndstopHit (1); live branch: NotPortedError("MCU_trsync.stop live branch", 5)
// private: std::shared_ptr<Completion> trigger_completion_; std::optional<int64_t> home_end_clock_;   (Changes 42)
```

### `TriggerDispatch` (mcu.py:258-285; U.9)

```cpp
std::shared_ptr<Completion> start(double print_time);   // trigger_completion_ = reactor().completion(); expire timeout .250 with one trsync (TRSYNC_SINGLE_MCU_TIMEOUT),
                                                        // else .025 (TRSYNC_TIMEOUT); trsync i starts with report_offset i / count; then trdispatch_start(REASON_HOST_REQUEST)
void wait_end(double home_end_time);                    // set_home_end_time on the first trsync; file mode completes the trigger with true, then waits (returns at once);
                                                        // live branch: NotPortedError("TriggerDispatch.wait_end live branch", 5)
int stop();                                             // trdispatch_stop, then every trsync's stop; the first result >= REASON_COMMS_TIMEOUT, else the first
// private: std::shared_ptr<Completion> trigger_completion_;   (after trsyncs_)
```

### `McuEndstop` (mcu.py:322-353; U.10)

```cpp
std::shared_ptr<Completion> home_start(double print_time, double sample_time, int sample_count, double rest_time, bool triggered = true) override;
    // clock = print_time_to_clock(print_time); rest_ticks_ = print_time_to_clock(print_time + rest_time) - clock; completion = dispatch_->start(print_time);
    // endstop_home [oid, clock, seconds_to_clock(sample_time), sample_count, rest_ticks, (triggered ? 1 : 0) ^ invert_, trsync oid, REASON_ENDSTOP_HIT]
    // with minclock 0, reqclock clock
double home_wait(double home_end_time) override;   // dispatch_->wait_end; the all-zero endstop_home; res = dispatch_->stop(); res >= 4: CommandError
                                                   // "Communication timeout during homing"; res != 1: 0.; file mode: home_end_time;
                                                   // live branch: NotPortedError("MCU_endstop.home_wait live branch", 5)
int query_endstop(double print_time) override;     // print_time_to_clock is computed (the live branch's minclock); file mode returns the int 0 and sends nothing;
                                                   // live branch: NotPortedError("MCU_endstop.query_endstop live branch", 5)
// private: int invert_; (after pullup_, set by the constructor from pin_params['invert']); int64_t rest_ticks_ = 0;   (Changes 141)
```

hom reaches these three through `as_endstop()` (contract 4.12), never through a cast.

### Homing tape order (U.11)

One `home_start` and `home_wait` of an endstop with one trsync writes 8 tape rows in this order (F3 2.3 steps h and k; TAPE/w1 rows 809-814 and 1950-1951): `trdispatch_mcu_setup` (`trdispatch_mcu:0`, 45360000, 87360000, 42000000, 10080000 at the test's print time), `serialqueue_send` (`trsync_start`), `serialqueue_send` (`stepper_stop_on_trigger`), `serialqueue_send` (`trsync_set_timeout`), `trdispatch_start` (`trdispatch:0`, 2), `serialqueue_send` (`endstop_home`), `serialqueue_send` (the all-zero `endstop_home`), `trdispatch_stop` (`trdispatch:0`). The three facade rows come from wrt's `trdispatch_*` seam (W.7) through the slot that the `Printer` installs (RU.8).

### `mcu_testenv.h` (contract 3.5, 3.7, Changes 29, 111)

Header-only, no test names; every name in one anonymous namespace, prefix `Mc`, `mc_` or `kMc`: the configs `kMcMain` (one `[mcu]`) and `kMcTwo` (adds `[mcu rpi]`), the print time `kMcPt` (`45360000.5 / 168000000.0`, clock 45360000 at 168 MHz), `mc_skr2()` (the SKR 2 dictionary text), the stepper double `McStepper(name, mcu, oid)`, the `error_mcu` double `McErrorMcu` with `mc_error_mcu_factory`, `McFixture(cfg_text, tape = false, main_dict, rpi_dict)` (plan 2's `McuFixture` body over `p4_testenv.h`; with `tape` true it begins the tape log before the Printer is built; members `mcu(name)`, `identify()`, `connect()`, `tape()` (the rows without the header line), `e_rows()`, `k_rows()`), and the checks `mc_body(row)`, `mc_msg_is(m, r, text, min_clock, req_clock, cq)` and `mc_payload_has(r, bytes)`.

## Shells (contract 7.1, Changes 43)

`command grep -rn "NotPortedError(" host/src/kc/mcu | wc -l` prints `14` on `c72bc5c`: plan 3 0, plan 4 4, plan 5 10. At `e9b1430` (plan 2) it was 21 (plan 3 9, plan 4 6, plan 5 6); at HO-0 it was 24, because T0.7 added the three plan 3 stubs `MCU.get_status`, `SerialReader.send` and `MCU._disconnect` (`mcu_model.cpp`, Changes 108), which U.2, U.5 and U.4 replaced with bodies (they are not plan 2 shells and no shell count of 7.1 includes them).

Retired plan 2 shells (11):

- plan 3 (9): `MCU_trsync.start`, `MCU_trsync.set_home_end_time`, `MCU_trsync.stop` (U.8); `TriggerDispatch.start`, `TriggerDispatch.wait_end`, `TriggerDispatch.stop` (U.9); `MCU_endstop.home_start`, `MCU_endstop.home_wait`, `MCU_endstop.query_endstop` (U.10);
- plan 4 (2): `MCU_digital_out.set_digital` (`digital_out.cpp:40`, U.3) and `MCU._disconnect` (the `klippy:disconnect` handler, U.4).

Added plan 5 shells (4), the live branches (`is_fileoutput()` false) that rule 11 requires as named shells: `MCU_trsync.stop` (`trsync.cpp:84`), `TriggerDispatch.wait_end` (`trsync.cpp:145`), `MCU_endstop.home_wait` (`endstop.cpp:59`), `MCU_endstop.query_endstop` (`endstop.cpp:67`).

What stays (14 lines): plan 4 `MCU._shutdown` (`mcu_model.cpp:190`), `MCU_trsync._shutdown` (`trsync.cpp:25`), `MCU_pwm.set_pwm` (`pwm.cpp:74`), `MCU_adc._handle_analog_in_state` (`adc.cpp:53`); plan 5 the two firmware restart sites (`mcu_model.cpp:83, 129`), `CommandWrapper.send_wait_ack` and `QueryCommand.send` (`command_wrapper.cpp:49, 63`), the clock timer and `SecondarySync.calibrate_clock` (`clock_file.cpp:14, 37`) and the four live branches above.

## Deviations (each with its reason)

1. **The serialqueue descriptor (Changes 44, D23).** `k` of `fd = 11 + 3 * k` is the index of the MCU's sink in `printer.recorders().mcus` (the identify handlers run in construction order); `serialqueue_set_clock_est` takes its values from `RecordingSink::clock_est()`, the values the sink took from `ClockFile::connect_file`.
2. **`typed_constants` cannot tell `4095.0` from `4095`.** `json_mini` keeps every JSON number as a real, so an integral value is taken as an Int; a dictionary that wrote `4095.0` would read as the Int 4095 where Python keeps a float. None occurs in a Klipper dictionary (the SKR 2 dictionary has none). A non-integral number is a `KcError` from `typed_constants` (never silently a wrong type), while `load_json` and `constants()` accept it as before.
3. **`McuTestAccess` is the one test helper outside an anonymous namespace** (Changes 42): on this branch before HO-A the plan 2 `GCodeDispatch._handle_disconnect` shell stopped the `klippy:disconnect` chain before `MCU._disconnect`, so `test_mcu_disconnect.cpp` reaches the private `handle_disconnect` through a friend.
4. **The live branches are shells, not silent omissions** (rule 11, Changes 43): every branch taken when `is_fileoutput()` is false throws a named `NotPortedError(..., 5)`; no plan 3 scenario reaches one, because every kc run is file output.
5. **Copied fixtures (contract 3.5, Changes 29 and 111).** `McFixture`, `McStepper`, `McErrorMcu` and the constants of `mcu_testenv.h` are a copy of plan 2's `McuFixture` and doubles, the duplication that contract 3.5 and Changes 29 mandate: reviewers do not raise it, and it is an open item of M.2's index.
6. **Readings taken by the tasks:** `test_mcu_dict.cpp` includes only the brief's headers, not `mcu_testenv.h` (U.1: none of its tests needs the fixture); U.6 moved one `return out;` of the brief's test helper to its own line for `-Werror=misleading-indentation` (no token or value changed); `set_digital` and `TriggerDispatch::wait_end` dereference state that only an earlier call sets (`set_cmd_` after the config callback, the completion after `start`), as Python would raise `AttributeError`; no caller reaches either out of order (U.3, U.9).

## UNVERIFIED carried forward

- **More than one trsync.** The multi-trsync path (`TRSYNC_TIMEOUT` 0.025 and the report offsets `i / count` of more than one trsync) has no reference: no plan 3 scenario homes across two MCUs. It is pinned only by the unit tests of U.9 and is read line for line from mcu.py:258-271.
- **The `!` endstop pin value.** `(triggered ? 1 : 0) ^ invert_` with an inverted endstop pin (`^!PE4` in `p4mcu_endstop_home_start_pin_value_inverted`) has no reference scenario: every endstop pin of the six `.kcfg` configs is `^PA<n>` (or the probe's virtual endstop), none with `!`.
- **The live branches** have no reference (file output only).
- **The row order of the config phase on the mcu side** (the identify rows `serialqueue_alloc` and `serialqueue_set_clock_est`, the connect handler's `serialqueue_send` rows through `raw_send`, the disconnect rows `DRAIN` and `serialqueue_exit`) is checked against a reference only by the HO-A checkpoint (`g5 ckpt: m21 tape and M classes equal`); the tape is off in config mode, so G4 does not see it. The D class and T classes of `m01`-`m40` and `h01`-`h06` are the controller's verdicts at HO-B and HO-C.

## Measured numbers

- `kc_p4_tests`: 246 names at HEAD (`p4mcu_` 34 and 212 others; counted over `host/test/kc/p4/test_mcu_*.cpp`: dict 3, status 2, digital 4, disconnect 6, endstop_run 5, rawsend 4, tape 3, trsync_run 7). Job 10139 (before the fix `b3493fb`, tree `c72bc5c`) printed 245 names (`p4mcu_` 33 and 212 others), all pass; `p4mcu_` alone 33 of 33 (jobs 10139 and 10152, same tree).
- `kc_t0_tests` 6, `kc_p2_tests` 67, `kc_p3_tests` 337 (job 10139); `kc_p1_tests` 132 on `jogelab-vm` (job 10137, tree `c72bc5c`; 151 at HEAD after the plan 3 num tasks).
- Sanitizer build: `asan-init kc_p4_tests 1`, 33 of 33 `p4mcu_` pass, no sanitizer line (job 10152, tree `c72bc5c`, before the fix; the Step 3 gates on `ddd0940` ran 34 of 34 `p4mcu_` under the sanitizers as part of `g5 san unit: 577 passed`).
- `kc_check_paths: ok (10 checks, 1 stubs)` before every commit of the track; this track adds no `dynamic_cast` line.
- `NotPortedError(` lines in `host/src/kc/mcu`: 14 (plan 3 0, plan 4 4, plan 5 10), as Changes 43 states; 21 at `e9b1430`, 24 at HO-0.
- G4 `--only 4,5,6,11` on `c72bc5c`: 74 of 74 equal, the old floors exact, `old compile-commands: 319 kc commands`.
- G5 `--branch` on `c72bc5c`: `g5 unit p4mcu: 33 passed, 0 failed, 0 skipped [ok]`, `g5 ckpt: m21 ran, end=eof_restart, t=126 rows [ok]`, `GATE G5: PASS (partial: ...)`.
- The `p4mcu_` group grew 3, 5, 8, 10, 14, 17, 21 (U.1 to U.7, the A-set), then 25, 28, 32, 33 (U.8 to U.11), then 34 with the HO-B defect test of `b3493fb` (the Step 3 run printed `g5 unit p4mcu: 34 passed, 0 failed, 0 skipped [ok]`); the plan 2 `mcu_` group of `kc_p3_tests` stayed 72 after every task.

## Plan 1 defect found at HO-B (contract entry 156)

This is the one defect that the mcu track's fix wave found in a plan 1 interface, after the verdicts above were taken (they predate it).

- **What.** The M record of a message sent through `CommandWrapper::send` (a `py:true` record) must hold the integers that Python gave to `MessageFormat.encode`, 64-bit exact (P1C 4.2; `hooks.py` captures them at encode). The core's M writer, `write_m_jsonl` in `host/src/kc/codec/chan_m.cpp`, took every argument from the decode of the bytes instead, where an unsigned parameter is masked to 32 bits (Klipper's own parse, `pyvlq.cpp`), because `CommandWrapper::send` kept only the bytes in `McuMsg`. A clock past 2^32 ticks (about 23.9 s at 168 MHz) therefore printed modulo 2^32 (the HO-B example: reference `clock=9435770708`, core `845836116`).
- **Why it showed only at HO-B.** The 40 G5 scenarios never pass 2^32 ticks. The merged-tree G5 run on `1cfb3d7` ended `g5 fuzz compare [FAIL: fuzz compare 92 of 1000 programs equal]`: only the classes D10, D11, D12 and D15 (the stepper enable pins' runtime `queue_digital_out`) differed, in `P2 args`; bytes, `min_clock`, `req_clock` and the tape were equal. The same fix covers the trsync and endstop sends, which go through the same `send`.
- **The fix.** Commit `b3493fb` (`kc: plan 3 mcu fix: the M record keeps the 64-bit ints given to CommandWrapper::send (plan 1 defect, contract entry 156)`), merged into `stage2-core` as `ebe09ff` (`kc: merge mcu fix (plan 3)`). `McuMsg` (`host/include/ph/kc/mcu_msg.h`, a frozen plan 1 interface, amended by this ruling) gains `std::vector<int64_t> py_ints`. `CommandWrapper::send` fills it after a successful encode with the integer values as given, one per parameter (0 for an enumerated or buffer parameter). `write_m_jsonl` writes `py_ints[a]` for the integer arguments of a `from_python` record whose `py_ints` has one entry per argument; every other message (config and init lines, batch members, replayed tape rows) keeps the decoded values, so `kc_replay` is unchanged. The comments of `chan_m.h` and `mcu_model.h` were updated. The ruling reverses the bytes-are-the-authority convention (P1C amendment 73, P2C Changes 65) for `CommandWrapper::send` records only.
- **The test.** `p4mcu_digital_m_record_keeps_64_bit_clock` in `host/test/kc/p4/test_mcu_digital.cpp` (RED before the fix, GREEN after; it pins the clock of the fuzz program that showed the defect, 9435770708). It is the 34th `p4mcu_` test; HO-B runs 1 and 2 printed `g5 unit total: 386` and the runs after the fix 387 in the G5 groups.
- **Verified by the controller** (contract entry 156): `kc_p4_tests` 390 passed, `kc_p1_tests` 151 passed on `jogelab-vm`, all 1000 G5 fuzz programs `kc_cmp: PASS` on m, t and s, G4 `--only 4,5,6` 74 of 74 equal.

## Open items

- **Stale comments the briefs did not let the track fix** (comment only, no behaviour): the section heading `---- plan 3 (contract 4.12; mcu): NotPortedError stubs of T0.7 ----` in `host/src/kc/mcu/mcu_model.cpp` now heads the real `get_status`, `raw_send` and `handle_disconnect` (U.2, U.5); the private-state comment of `McuModel` in `mcu_model.h` says it is "declared once here (U.3) so that no later task edits this header", which U.4, U.8 to U.10 then did as the briefs and Changes 42 and 141 required.
- **Write-only private state:** `McuTrsync::home_end_clock_` and `McuEndstop::rest_ticks_` are set and read by no ported code (their readers, the `trsync_state` handler and the live branch of `home_wait`, are plan 5); kept because the briefs port the bodies line for line.
- **The plan 2 test names** `mcu_trsync_shells` and `mcu_endstop_shells` no longer describe their content (contract 3.8 lets a track edit only the pinning lines).
