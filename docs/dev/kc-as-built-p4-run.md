# Stage 2 kc: as built, plan 3 run track (P4)

Written by Task RU.12 on branch `s4-run` (tasks RU.1 to RU.11 reviewed and committed; the whole track is the A-set of milestone A, merged once). Every number below was printed by a cluster job named beside it, or is copied from the task reports of RU.1 to RU.11 with text filters only. The laptop ran git, text filters and `kc_check_paths.sh`; every compile and test ran on the jogelab cluster. Contract means `docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 149 ("Changes N" is an entry of its last section).

## Merge readiness (contract 2.1 last paragraph, 8.4)

The verdicts below were taken on the clean committed tree `63cd55a9975f3c28e400ae1cbf5b5b7c718c37ce` (the RU.11 commit). At RU.12 this note was the only later commit, and it is docs only. The counts of this table are RU.12's; the counts at HEAD, after the final-review fixes, are under Tests and Measured numbers.

| Check | Command (shorthands of the track context) | Result |
|---|---|---|
| Guard | `bash host/tools/kc_check_paths.sh` | `kc_check_paths: ok (10 checks, 1 stubs)`; the RTTI literal stays 14 (this track adds no `dynamic_cast` line); the ESP-portability scan covers `gcode_loop.cpp`, `gcode_io.cpp` and `printer.cpp` |
| The `p4run_` group | `UT 12 p4run_` (job 9733, `s2-p4-run-ut`, `jogewindows`) | `69 passed, 0 failed, 0 skipped` |
| Listed names | `./kc_p4_tests --list \| grep -c ^p4run_` (job 9735) | `69` |
| Whole executables | `./kc_p4_tests; ./kc_p3_tests` (job 9740, `--target kc_p4_tests --target kc_p3_tests`) | `kc_p4_tests` `71 passed, 0 failed, 0 skipped` with 71 listed names (`p4t0_` 2 + `p4run_` 69); `kc_p3_tests` `337 passed, 0 failed, 0 skipped` with 337 listed names, the plan 2 floor of `kc-as-built-p4-base.md` |
| Sanitizers | the RU.12 Step 3 job (job 9743, `s2-p4-run-san`, `-DKC_SANITIZE=ON`) | `asan-init kc_p4_tests 1`; `./kc_p4_tests p4run_` exit 0, last line `69 passed, 0 failed, 0 skipped`; 0 lines with `AddressSanitizer` or `runtime error:` in the whole output (counted with `grep -c`, not only in the last three lines) |
| Branch gate | `KG G5 --branch` | `paths` and `old` ran for real (below); stages 1 to 9 print `g5 <stage> partial (needs the gate track) [ok]` (the T0.12 stub; gate A merges last); last line `GATE G5: PASS (partial: inputs, build, unit, pi, ckpt, run, compare, fuzz, sanitizers)` |
| Config-mode regression | `KG G4 --only 4,5,6` | `g4 pi: 74 private homes built [ok]`, 74 `g4 run <id>: ... [ok]` lines, `g4 compare: 74 of 74 scenarios equal [ok]`, no `[FAIL` (RU.11 step 4 gave the same on the same tree) |

The `paths` and `old` lines of `KG G5 --branch`:

```
paths kc_check_paths: ok (10 checks, 1 stubs) [ok]
paths clean tree [ok]
paths head 63cd55a9975f3c28e400ae1cbf5b5b7c718c37ce [ok]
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
old compile-commands: 280 kc commands [ok]
```

The compile-commands count is 280, against 270 at the end of Task 0: the ten new test files `host/test/kc/p4/test_run_*.cpp`.

What this branch cannot show (8.4): `g5 unit p4run: 76 passed, 0 failed, 0 skipped [ok]`, `needs HO-A` and `needs HO-B` first appear on the merged tree. No end-to-end `kc_run --mode run` verdict exists here: the tape and M classes of `m21` are the controller's HO-A run (`KG G5 --only 4,5` on the merged tree: `g5 ckpt: m21 ran, end=eof_restart, t=<n> rows [ok]` and `g5 ckpt: m21 tape and M classes equal [ok]`). The A-set merge evidence of overview row 5 (the detached worktree at the marker sha, `KG G5 --only 10,11` and the `s2-p4-run-aset` job) is the controller's.

## Tests

76 `p4run_` tests in ten files at HEAD (counted with `grep -c 'KC_TEST(p4run_'`; 76 listed names in job 11059), by the task that created each file: RU.1 `test_run_args.cpp` 4, RU.2 `test_run_cli.cpp` 5, RU.3 `test_run_gcode.cpp` 9, RU.4 `test_run_loop.cpp` 9, RU.5 `test_run_errors.cpp` 11, RU.6 `test_run_restart.cpp` 3, RU.7 `test_run_io.cpp` 9, RU.8 `test_run_printer.cpp` 8, RU.9 `test_run_feed.cpp` 10, RU.10 `test_run_scenario.cpp` 8 (4 + 5 + 9 + 9 + 11 + 3 + 9 + 8 + 10 + 8 = 76). RU.12 counted 69 (Changes 90); the final-review fixes added 7 (`test_run_gcode.cpp` 1, `test_run_io.cpp` 2, `test_run_printer.cpp` 2, `test_run_feed.cpp` 2). Every name holds `p4run_` once, at position 0. Under ASan and UBSan all 76 pass with no sanitizer line (job 11060; RU.12's 69 in job 9743). RU.11 adds no unit test: its evidence is the `s2-p4-run-cli` job (four usage first lines) and G4.

## Frozen interfaces as built

The public parts of `printer.h`, `gcode_object.h` and `run.h` are those of contract 4.3, 4.4 and 4.6, unchanged. The track added only these private members.

`host/include/ph/kc/gcode_object.h`, `GCodeDispatch` (RU.3, RU.4):

```cpp
struct Token { bool valid = false; int64_t i = 0; std::string cmd; };   // the counted line, valid from begin_line until end_line uses it up
Token begin_line(const ph::gc::GCodeCommand& gcmd);                    // the cost charge, then GLINE i = gline++ (hooks.py _begin)
void end_line(Token& tok);                                             // the S record of a valid token, once (hooks.py _end)
void handle_command_error(Token& tok, const std::string& text, bool need_ack);   // gcode.py:211-215
void respond_error(const std::string& msg);                            // gcode.py:244-251
std::shared_ptr<Mutex> mutex_;                                         // gcode.py:100, made in the constructor; get_mutex() hands it out
```

`GCodeIo` (RU.7; it had no private section before):

```cpp
void handle_ready();                   // gcode.py:391-395
void handle_shutdown();                // gcode.py:402-408
void register_feed();                  // reactor.register_fd(StartArgs::gcode_fd, process_data)
Printer& printer_;
Reactor::FdHandlePtr fd_handle_;       // null while the feed is not registered
std::string partial_input_;
std::vector<std::string> pending_commands_;
bool is_processing_data_ = false;
bool ready_ = false;                   // GCodeIO.is_printer_ready, its own flag
```

`host/include/ph/kc/printer.h`, `Printer` (RU.8 and its fix round):

```cpp
void epilogue();                 // klippy.py:188-196: firmware_restart (when it is the result), then disconnect, in one try
bool ready_seen_ = false;        // hooks.py ready_t0: set_state has seen kMessageReady once, whatever the state
bool tape_installed_ = false;    // the constructor installed rec_.tape in the chelper slot (Changes 125)
```

`P4Run` (`host/test/kc/p4/p4_testenv.h`, RU.9; Changes 21, Q13): the T0.7 two-argument constructor and every T0.7 member stay. Added:

- `P4Run(const std::string& printer_cfg_text, const std::string& gcode, const std::string& channels, std::function<void(ph::kc::FactoryTable&)> rows = {})`; the two-argument form delegates with `"m,k,s,e,t"`. Channel `s` enables the S log; channel `t` calls `tape.begin("p4run", sha256_hex of the dictionary bytes, the virtual clock)`. With `rows` the table is `register_core_factories` plus `rows`, else `full_factory_table()`.
- `double virtual_end() const`, `std::vector<std::string> e_rows() const`, `std::vector<std::string> diags() const`.
- Private: `static bool has_channel(list, tok)` and the members, in this order: `TestHostEnv env_`, `VirtualClock clock_{0.0}`, `Feed feed_` (5.0, one chunk at 0.0, EOF 0.0), `VirtualPoller poller_{clock_, &feed_, 7}` (limit 60.0), `Reactor reactor_`, `Recorders rec_`, `FactoryTable own_table_`, `std::unique_ptr<Printer> printer_`, `end_`, `virtual_end_`, `diags_`. The object is not copyable; its destructor finalizes the Reactor first (idempotent).

`host/src/kc/run/run_common.h` (RU.10; private to `src/kc/run`, inline, namespace `ph::kc`): `struct RunFileCloser`, `write_file(dir, name, fn, report)`, `dictionary_key(mcu_name)`, `mcu_dictionary_keys(store)`, `key_label(key)`, all moved unchanged from `run.cpp`, and `int run_front(const std::map<std::string, std::string>& dicts, HostEnv&, const FactoryTable&, RunReport&, std::shared_ptr<const ph::cfg::Loaded>& out)`. `run_front` is the front half of `run_config_phase` (dictionary load check, `load_main_config`, dictionary-key check, `classify`, the diagnostics, `report.loaded`, `report.startable`) and returns 2, 3 or 0. Both `run_config_phase` and `run_scenario` call it.

`host/test/kc/p4/run_testenv.h` (RU.1, RU.3, RU.9; every name in an anonymous namespace, prefix `ru_`/`Ru`, plus `kRuBare`):

- `ru_what_of(fn)`: the `what()` of the thrown `std::exception`, `""` when none.
- `ru_evs(rows)`: an E row as `<ev>|<a>|<b>` (a copy of plan 2's `evs`).
- `ru_k(rows)`: a K row as `<g>|<text>`, JSON escapes kept as written.
- `ru_cmd(line, need_ack = false)`: a `GCodeCommand` from `parse_line`, with `reparse_extended()` for a non-traditional command (Changes 102).
- `ru_nop(counter = nullptr)`: a handler that returns done.
- `RuToolHead`: a `ToolHead` double that logs `get_last_move_time`, `dwell <s>` and `wait_moves` into `RuToolHead::log()`.
- `RuFixture(bool)`: env, clock, feed, poller, reactor, rec, table, printer, then `head` and the chunk queue `chunks`; `ready()` adds the double as `toolhead` through `registry().add` (no `add_object` E row).
- `kRuBare`: the text of `bare1.kcfg` without its four comment lines.
- `RuHeadUnit`, `ru_make_head`: the row `ru_head`, which adds a `RuToolHead` as `toolhead` and the commands `T_NOP` (done), `T_BAD` (throws `CommandError("boom")`) and `T_PAUSE` (`reactor().pause(monotonic() + 1.0)`). `ru_add_rows(table)` registers that row.

## Rules as built

**E rows (Q12, Changes 89).** The run mode writes exactly the E rows that existing code writes: no rows for `Reactor::pause`, that is none of the reference's pair of `timer` register and unregister rows with owner `<anon>` (F7 3.4), pinned by `p4run_e_has_no_pause_rows`, which fails for any E row that has `"ev":"timer"` together with `"owner":"<anon>"`, so that plan 4's observer fails it loudly. `Reactor` has no observer; `reactor.h` and G3 stay untouched.

**The FAIL line of `kc_run --mode run` (RU.11).** This clarifies contract 4.6, whose parenthesis lists the four sources in another order. An exception names its site, and the state text is used only when the printer is not ready. `why` is chosen in this order:

1. `virtual time limit` (exit 5);
2. else the first line of `diags[0]` when `report.end` is empty (an exception ended the run with its text first in the diagnostics, or the config did not load);
3. else the first line of the state text when the state is not `Printer is ready`;
4. else `ended <end>, expected <expect.end>`.

Exit 2 prints the diagnostics on stderr and the usage text instead. An exception that escapes `run_scenario` prints the FAIL line with its first line and exits 4.

**No epilogue after an exception (Changes 20, 101).** The epilogue (`klippy:firmware_restart` when that is the result, then `klippy:disconnect`, both in one `try` that swallows `std::exception`) runs whenever `reactor().run()` returns, also after a failed connect. An exception out of `reactor().run()`, a `NotPortedError` shell included, propagates out of `Printer::run` without the epilogue. Pinned by `p4run_printer_exception_propagates_without_epilogue`.

**Unregister at 20.** A nested read (`is_processing_data`) only queues, and it unregisters the fd once 20 lines are pending (gcode.py:438-444). `p4run_feed_pause_queues_twenty_empty_lines` pins this indirectly: without the unregister the nested polls spin until the 60 s limit throws, so the test could not reach 22 `ok` rows. The exact point, the 20th read, has no accessor. An owner-chain run in plan 4 is the first to observe it.

**The abandoned fiber (F7 3.3).** `p4run_feed_abandoned_fiber_unwinds_silently` runs `T_BAD`, `T_PAUSE`, `T_NOP` in-process. The K rows and `gline` are always checked: `-1|// Klipper state: Ready`, `0|!! boom`, `0|ok`, `1|// Klipper state: Disconnect`, gline 2, end `error_exit`, no exception out of `run()`. Its tape and S assertions are guarded by `!r.tape_lines().empty()`, so they run only on the merged tree. There the controller's HO-A evidence reruns `./kc_p4_tests p4run_` (job `s2-m-hoa-p4run`), and the line `abandoned: tape rows <n> s rows <m>` must show tape rows above 0. Expected there: exactly one `GLINE` row with `i` 1, no S record for it, and nothing written by the unwind (after that row only the epilogue's rows, and one S record in all).

**`P4Run` mirrors `run_scenario` (RU.9, Changes 126).** `P4Run` is its own harness, not a call to `run_scenario`. It mirrors steps 1 to 6 of `run_scenario`: the clock, Feed, poller, Reactor, Recorders and StartArgs construction, the `try`, `finalize` before the Printer dies (D22), and the exception mapping (4, empty end, text first in the diagnostics). A change to the one needs the same change in the other. The known differences are listed under Deviations (items 12 to 14).

**S and tape content never compared on this branch.** The TapeLog and SLog writers are the T0.7 stubs here (`enabled()` false, Changes 24). So the READY row, the tape-slot install and clear, every GLINE row, every S record and the epilogue's tape rows exist only as code paths in this branch. Their first comparison is the controller's HO-A run (G5 `ckpt`: the tape and M classes of `m21`, and the abandoned line of `s2-m-hoa-p4run`), then HO-B (G5 `run` and `compare` with S projected on `toolhead,gcode_move,extruder`).

## The RU.1 step 4 list (contract 4.7, last sentence)

The re-grep of `get_float(` over the fourteen Klipper files of RU.1 step 4 (continuation lines included) found no call with an integer-literal `minval`, `maxval`, `above` or `below` beyond the two already known: `minval=1` in `extras/firmware_retraction.py:38` (`RETRACT_SPEED`) and `:42` (`UNRETRACT_SPEED`). Every other bound is a float literal or absent. None found.

## Plan 2 pins (contract 3.8)

`command grep -n "plan [0-9]\|NotPortedError"` over the three plan 2 files:

| File | Lines | What they pin |
|---|---|---|
| `host/test/kc/p3/test_core_start.cpp` | 3 (150, 189, 205) | the `error_mcu` notify handlers, plan 4 shells that `run` does not retire (150, 205), and the generic `NotPortedError("A.b", 3)` fixture (189) |
| `host/test/kc/p3/test_core_gcode.cpp` | 0 | line 86 pinned `GCodeDispatch._handle_disconnect: plan 4`; RU.3 replaced it, in the code's commit, with the check of the K row `// Klipper state: Disconnect` |
| `host/test/kc/p3/test_core_run.cpp` | 0 | |

The count for `test_core_start.cpp` equals contract 3.8's estimate of 3. No line pins the retired `_handle_disconnect` text.

## Measured numbers

- `kc_p4_tests` at HEAD (the merged plan 3): 542 names, of them `p4run_` 76 and `p4t0_` 2, all pass (job 11059); at RU.12 it held 71 names (`p4t0_` 2, `p4run_` 69), all pass (job 9740). `kc_p3_tests`: 337, all pass (job 9740, again in job 11059, and the core groups after RU.3 to RU.10: `core_` 76, `core_start_` 15, `core_run_` 6).
- Sanitizer build: `asan-init kc_p4_tests 1`, 76 of 76 `p4run_` pass (job 11060); at RU.12, 69 of 69 (job 9743).
- `kc_check_paths: ok (10 checks, 1 stubs)` before every commit of the track; the RTTI literal stays 14.
- G5 `--branch` on `63cd55a`: the 14 `paths` and `old` lines above, `old compile-commands: 280 kc commands`.
- G4 `--only 4,5,6` on `63cd55a`: `g4 compare: 74 of 74 scenarios equal [ok]` (RU.11 step 4 and again here), so `--mode config` is byte-identical after the move to `parse_cli` and `run_front`.
- RU.10's from-scratch build on `jogelab-vm` (glibc, job 9627, 173 s) and the plan 2 regression on the tree before the `run_front` refactor (job 9628): `core_run_` 6 before and after.
- RU.9: `p4run_feed_pause_queues_twenty_empty_lines` counted 22 `ok` rows on its first run. A temporary print (never committed) showed that `p4run_feed_plan4_command_ends_loudly` reaches the four intended shells (`PrinterHeaters.cmd_M105`, `PrinterExtruder.cmd_M104`, `PrinterExtruder.cmd_M109`, `ConfigAutoSave.cmd_SAVE_CONFIG`, each `plan 4`) at line 0, virtual time 5, with gline 1 and no `ok`.

## Deviations (each with its reason)

1. **K-row literals of the briefs (RU.4, RU.5).** Three brief expectations wrote `Unknown command:"FOO"` and `Internal error on command:"T_BOOM"` with plain quotes. `ru_k` keeps the K row's JSON escapes (track convention), so the tests use `\\\"FOO\\\"` and `\\\"T_BOOM\\\"`. The emitted texts equal Klipper's; only the test literals changed.
2. **Internal-error text (RU.4, `gcode_loop.cpp`).** The message `Internal error on command:"<cmd>"` uses the command parsed before the call (the Python local `cmd`, gcode.py:219), not `gcmd.command()` read after it as 4.4's pseudo-code says. The two differ only when the library's default handler renames a numeric `M117`/`M118`/`M23` command and that handler then raises a non-`CommandError`; there the Python prints the full `cmd`. No test reaches that branch.
3. **`RuToolHead::get_last_move_time` logs (RU.3).** The RU.6, RU.7 and RU.9 briefs expect `get_last_move_time` as the first log entry, and none of them owns `run_testenv.h`, so the double logs it from RU.3 on.
4. **`RuFixture::ready()` (RU.3)** adds the double through `registry().add`, which writes no `add_object` E row (as `TestPrinter::root` registers `configfile`). RU.5's E-row counts depend on that.
5. **`gcode` status help (RU.3).** The help comes from the registry entry's `help`. Klipper keeps a separate `gcode_help` dict that `register_command(cmd, None)` never clears, so a command that is registered with a description, unregistered and registered again without one shows the old help in Python and `{}` here. No ported module does this.
6. **Plan erratum, `p4run_restart_after_shutdown_only_exits` (RU.7).** The run plan's RU.6 text expects run_result `exit`. Once `GCodeIO._handle_shutdown` is real (RU.7: `ready_` set unconditionally, `error_exit` on shutdown, gcode.py:392 and 402-408), the result is `error_exit`, because `request_exit` keeps the first result, as in Klipper. RU.7 changed only that expectation. The test still checks that the toolhead is not touched.
7. **Read buffer (RU.7).** The 4096-byte read buffer is a heap `std::string` per call, not a stack `buf[4096]`. This keeps 4 KB off the fiber stack on nested reads. The cap is the same.
8. **`unregister_fd` guards (RU.7).** Both `unregister_fd` calls of `process_data` are guarded by `if (fd_handle_)`. Python would raise `AttributeError` on `None`. This is reachable only by direct calls before ready or after an earlier unregister, never from the Reactor.
9. **`read_gcode` time and M112 matcher (RU.7).** `read_gcode` gets the callback's `eventtime` (4.4's pseudo-code); 4.3 names it `now`. Both are the same value on the Reactor path. The M112 pre-check matcher's `\s` is ASCII whitespace only, because scenario text is ASCII (F7 H6).
10. **`is_processing_data_` after an exception (RU.7).** When a `NotPortedError` or `FiberKilled` escapes `process_commands`, the flag stays set and the rest of the batch is lost, as in the Python (no try/finally). Either exception ends the run in kc (4.6, D22), so nothing observes it today.
11. **Tape slot order (RU.8).** The destructor clears the chelper tape slot before `registry_.destroy_back_to_front()`, so teardown writes no row (Klipper writes none). Contract 4.5 does not fix the order.
12. **`P4Run` and the time limit (RU.9).** A `std::runtime_error("virtual time limit")` maps to 4 with an empty `end()`, where `run_scenario` gives exit 5 and end `limit`. The RU.9 brief's rule is "a std::exception returns 4", and no `P4Run` test reaches the limit.
13. **`P4Run::run()` drops `Printer::run()`'s value (RU.9).** A normal return gives 0 even when `Printer::run` returned 4 after a failed connect; `end()` then reads `error_exit`. This is the RU.9 brief's rule ("on a normal return ... the return is 0").
14. **The `try` scope of `run_scenario` (RU.10).** The `try` covers `make_probe_model`, the StartArgs and the Printer's construction as well as `printer->run()`, so the Printer is a `std::unique_ptr`. The construction order and the D22 destruction order are those of the brief. The reason: `make_probe_model` stays a throwing stub until `hom` implements it, and 4.6 promises a FAIL line with the exception's site; with the narrow `try` such a throw would abort `kc_run` with no FAIL line. `P4Run` constructs its Printer outside its `try`, so this is a difference between the two harnesses.
15. **The limit test (RU.10)** recognises `what() == "virtual time limit"` on any `std::exception`; 4.6 names a `std::runtime_error`. Only the poller throws that text.
16. **The EOF rule (RU.10, `bb3fa74`).** Without `eof_at`, EOF is the largest chunk `at`, starting from the first chunk's `at` (not from 0.0), so chunk times that are all negative give their largest value. Without chunks it is 0.0.
17. **Duplication (RU.10).** The counts block (`n_m` to `n_obj`) and the `write_m` lambda are copied between `run.cpp` and `run_scenario.cpp` (about 16 lines). The brief fixed the contents of `run_common.h`, and those are not on its list.
18. **Config mode through `parse_cli` (RU.2, RU.11).** `kc_run --mode config` now takes `parse_cli`'s rules. A second `--dict` for one MCU is a usage error (plan 2 let the later one win). `--channels` in config mode is refused. An explicit `--inputs ""` falls back to `$KC_INPUTS`, because the frozen `CliArgs` has only `std::string inputs`. In run mode an empty channel token gives `--channels: unknown channel ` (with an empty name). No gate uses any of these forms; G4 is 74 of 74 equal.
19. **Run-mode scenario screen (RU.11).** `read_run_keys` checks the type and value of each key that is present. A missing key keeps the `RunOptions` default, and unknown top-level keys are accepted, so a hand-written scenario with a misspelt `chunks` would run an empty feed. A negative `eof_at`, or one before the last chunk, is accepted, and so is any hex text that `strtod` reads (non-canonical forms included). The strict screen is `kc_scn` (T0.4), which every committed and fuzz scenario passes. `surface_real` maps any parameter name it does not list to `amp`, which is right for today's table only.
20. **Process (RU.4, RU.6).** Their RED runs used the stable name `s2-p4-run-ut` instead of a fresh name. The RED outputs show the new tests built and failing on the T0.7 stub texts, so no stale binary was involved.

## Final review fixes (plan 3)

1. **The decode step of `GCodeIO._process_data` (gcode.py:412-415).** `process_data` checks each read as CPython's strict UTF-8 decoder does (`py_utf8_decodes`: overlong forms, surrogates, code points above U+10FFFF, missing or cut-off continuation bytes all fail) and on failure returns at once: the read is lost, `partial_input_`, `pending_commands_` and the fd registration stay as they were, as after Klipper's `logging.exception("Read g-code"); return`. `read_gcode` (Feed::read) has the boundaries of `os.read(fd, 4096)` on the reference's pipe and on a regular file (what has arrived, across chunks, up to 4096 bytes), so a character cut by the 4096-byte boundary loses both reads on both sides. Contract 4.4's line `scenario text is ASCII (invalid UTF-8 is untested, F7 H6)` is superseded for the read; tests `p4run_io_invalid_utf8_read_is_dropped_whole`, `p4run_io_valid_utf8_passes_unchanged`, `p4run_feed_utf8_cut_by_read_boundary_drops_both_reads`.
2. **M112 is a loud shell (gcode.py:320-322, D10).** Contract 4.4 registered the library's M112 builtin as in plan 2, whose handler only calls `GCodeRuntime::shutdown` (no `Printer::invoke_shutdown`, no E shutdown row, no `klippy:shutdown` handlers, no `error_exit`); a lone `M112` line, which the pre-check skips, diverged silently. The builtin keeps its row, label `GCodeDispatch.cmd_M112`, help (none) and `when_not_ready`; its body throws `NotPortedError("GCodeDispatch.cmd_M112", 4)`. No scenario holds M112 in any spelling. Tests `p4run_gcode_m112_is_a_shell`, `p4run_feed_lone_m112_ends_loudly`.
3. **The tape slot when a construction hook throws (printer.cpp).** The constructor body after the install runs in a `try`; its `catch (...)` clears the slot (when this constructor installed it) and destroys the registry back to front, the order of `~Printer`, then rethrows. The slot stays installed while the hooks run (none of today's hooks reaches the facade). Test `p4run_printer_hook_throw_clears_tape_slot`.

Evidence: the five behaviour tests RED on the pre-fix tree (job 10965, `beelink`; the guard `p4run_io_valid_utf8_passes_unchanged` green there too); GREEN (job 10967, `jogewindows`): `./kc_p4_tests p4run_` `75 passed, 0 failed, 0 skipped` with 75 listed `p4run_` names, the whole `kc_p4_tests` `541 passed, 0 failed, 0 skipped` (541 listed), `kc_p3_tests` `337 passed, 0 failed, 0 skipped`; sanitizers (job 10970, `-DKC_SANITIZE=ON`): `asan-init 1`, `p4run_` `75 passed, 0 failed, 0 skipped`, 0 `AddressSanitizer` or `runtime error:` lines. The NaN-sign sweep of the run files found two real formats, both outside the recorded channels: `g17` (`%.17g`) of `meta.json` (`virtual_end`, `ready_to_feed`; the gate compares `virtual_end` numerically) and the `kc_run` stdout summary line; no change.

## Final-review fixes (2026-12-11)

The fix commits on `s4-run` after the sync commit `b92cdd4` (`git log --oneline b92cdd4..HEAD`), one line each:

- `ec83dbe` (final-review wave): fixes 1 to 3 above. The feed read drops a read that is not well-formed UTF-8, because Klipper's `decode()` raises there and the read is lost. The M112 builtin throws the plan 4 shell, because `cmd_M112` calls `invoke_shutdown`. The constructor clears the tape slot when a hook throws, because the slot would otherwise point at a destroyed `Recorders`.
- `9208ca9` (residual wave): when a construction hook throws, the constructor's `catch` unregisters the connect callback's timer from the caller's Reactor (no E row), because its lambda captures the dead Printer and `rec_` and a later `run()` of that Reactor would use them after free. `Reactor::register_callback` returns only the Completion, so the constructor reads the timer with `for_each_timer` right after the call (`register_timer` appends). The UTF-8 tests now also use the leads E1, EC, E2 and F1, F3, with an out-of-range second byte after E1, EC, F1 and F3, because before this either branch of `py_utf8_decodes` could be deleted with every test still green. Tests: `p4run_printer_hook_throw_unregisters_connect_timer` was RED on the pre-fix `printer.cpp` (job 11057, `2 != 1` timers left) and is GREEN in job 11059. On scratch copies in job 11057, deleting either branch fails `p4run_io_valid_utf8_passes_unchanged`, and a second-byte range of 7F-C0 in either branch fails `p4run_io_invalid_utf8_read_is_dropped_whole`.

## Open items

- **HO-A evidence (the controller's).** `KG G5 --only 4,5` on the merged tree (`m21` tape and M classes; the class list of `m21` as T0.10 measured it), and the job `s2-m-hoa-p4run` with `abandoned: tape rows <n> s rows <m>` showing tape rows above 0. Then HO-B for the S records of all 40 M scenarios and the fuzz family.
- **Not yet observable:** the READY row and the tape-slot install and clear (RU.8; first seen by the HO-A tape compare); the exact unregister point of the 20th nested read (plan 4 owner chain).
- **The shells that stay in run's files, all plan 4 (D10):**
  - `Host::wait_done` and `Host::request_restart` (`gcode_object.cpp`);
  - `GCodeDispatch.process_commands: Step::push` (`gcode_loop.cpp`);
  - `GCodeIO._process_data: M112 pre-check` (`gcode_io.cpp`);
  - `GCodeDispatch.cmd_M112`, the body of the M112 builtin (`gcode_object.cpp`, final review fix 2).
  - `make_probe_model` (`host/src/kc/run/probe_model.cpp`) is `hom`'s, not this track's.
- **Stale public comments** in `host/include/ph/kc/gcode_object.h`, which the briefs (private members only) did not let the track edit:
  - line 21 still says `_handle_disconnect: NotPortedError plan 4`;
  - line 97 says the `GCodeIo` constructor's handler bodies are empty.
  - The plan 2 comment at `host/test/kc/p3/test_mcu_model.cpp:130` (an `mcu` file) says `MCU._disconnect` cannot be reached because the gcode shell throws first. That is no longer true, and no assertion depends on it.
- **Exception safety of the tape slot (RU.8 review, minor):** fixed by final review fix 3.
- **Non-ASCII text after the decode (final review fix 1).** A well-formed UTF-8 read now passes as in Klipper, but its lines then meet byte-wise code where Klipper works on code points: Unicode whitespace in the M112 pre-check's `\s` (deviation 9) and in `line.strip()`, and `str.upper()` of non-ASCII letters, in the frozen library (`ph_gcode_rt`, D1). No scenario holds a non-ASCII byte; the corpus stays ASCII (F7 H6).
- **Coverage the reviews named and the briefs did not ask for:**
  - the nested-read `>= 20` branch of `process_data` and negative M112 matcher cases (`M1120`, `XM112`);
  - the Changes 18 not-startable run, an explicit `eof_at` and a negative chunk time in `run_scenario`;
  - the `probe_surface` validation messages, inline `gcode` chunks and the FAIL-line branches of `kc_run --mode run`, which no job reaches yet (G5 to G7 `run` stages cover the scenario side).
- **Mixed tool output (RU.9's report).** One RU.9 run of `host/tools/jogelab-test.sh` printed another track's job lines mixed into its captured output. The per-job files on the cluster were clean. Verdicts are read from each job's own output.
