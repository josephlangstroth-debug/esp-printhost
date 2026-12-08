# Stage 2 kc: as built, plan 2 core track (P3)

Written by Task C.16 on branch `s3-core` (tasks C.1 to C.15 reviewed and committed; milestone A is HO-1, milestone B is HO-3, gate milestone A is HO-G). Every number below was printed by a cluster job named beside it. Contract entries ("Changes N") are those of the contract's last section.

## Branch gate

`GATE_PREFIX=s2-p3-core- bash host/tools/kc_gate.sh G4 --track p3 --branch` on the clean committed tree `97f561d1eb197ddaf5e508924c3e625254f710d1` (the C.15 commit; this note is the only later commit):

```
g4 inputs: 32 scenarios [ok]
g4 inputs: refs.sha256 holds 32 scenario keys [ok]
g4 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g4 inputs: 32 references hold settings.jsonl and objects.jsonl [ok]
g4 build musl: kc_p3_tests [ok]
g4 build glibc: kc_run [ok]
g4 unit core: 74 passed, 0 failed, 0 skipped [ok]
g4 pi: 32 private homes built [ok]
partial note: g4 run needs mcu motion io misc (cross-track stage not run on a branch) [ok]
partial note: g4 compare needs mcu motion io misc (cross-track stage not run on a branch) [ok]
partial note: g4 labels needs mcu motion io misc (cross-track stage not run on a branch) [ok]
partial note: g4 thermistor needs mcu motion io misc (cross-track stage not run on a branch) [ok]
g4 san unit: 74 passed, 0 failed, 0 skipped [ok]
partial note: g4 san run needs mcu motion io misc (cross-track stage not run on a branch) [ok]
paths kc_check_paths: ok (10 checks, 1 stubs) [ok]
paths clean tree [ok]
paths head 97f561d1eb197ddaf5e508924c3e625254f710d1 [ok]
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
old compile-commands: 132 kc commands [ok]
GATE G4: PASS (partial: g4 run needs mcu motion io misc, g4 compare needs mcu motion io misc, g4 labels needs mcu motion io misc, g4 thermistor needs mcu motion io misc, g4 san run needs mcu motion io misc)
```

The label check of Step 1 (jobs `s2-p3-core-labels` on noble and `s2-p3-core-krunlabels` on `jogelab-vm`): the reference labels of the config phase of `c00` are 233 distinct texts, `kc_run --list-labels` prints 25 (the 21 constants of `kLabelsCore` plus the four seeds of the other arrays), and `comm -13` of the two sorted sets filtered on the core-owned prefixes (`GCodeDispatch.`, `GCodeIO.`, `ConfigAutoSave.`, `Printer.`, `ReactorCallback.`, `<anon>`, `add_printer_objects`, `add_early_printer_objects`, `load_config`) prints nothing: every core-owned label of the c00 config phase is in `kLabelsCore`. The other 208 reference labels (`MCU.`, `ToolHead.`, `PrinterHeaters.`, `GCodeMacro.` and the rest) belong to the other tracks and are in the table only after their merge.

## Frozen interfaces as built

Public names are those of contract 4.1 to 4.11, 4.13 and 4.14; the headers of `host/include/ph/kc` changed only by private members, `#include` lines and comments, with the public additions and restrictions of the list below. Where a section is not named, it is built exactly as the contract declares it.

Public additions and changes (the only ones):

- `Reactor::loop_running() const` (`reactor.h`, Changes entry 10), used by `Mutex::lock` (C.15). It is true while a live dispatch fiber exists (`g_dispatch_` set and not dead).
- `OwnerScope` of `GCodeDispatch` is non-copyable and nests (it restores the label that was in force); the public constructor and destructor are the contract's.
- `FixedHostEnv` copy construction and assignment are deleted (its `Vfs` holds a mount that points at its own backend).
- `run.h`: no name, signature or member changed; the comments of `RunOptions::dictionary_json` and of the return codes state the rule of Changes 59 (below).

Private header and labels:

- `host/src/kc/printer/board_pins.h` (Changes entry 11): `board_pins_load_config` and `board_pins_load_config_prefix`, the two factories of the row `board_pins` (`board_pins.py:24`, `:27-28`); both build the one class `BoardPins` (label `PrinterBoardAliases`, anonymous namespace of `board_pins.cpp`), whose constructor runs `load_board_pins` of `ph_cfg` inside `translate_errors`.
- Label constants added to `kLabelsCore` in `labels_core.h` beyond the six seeds of the skeleton (identifier rule of contract 4.4: non-alphanumeric characters dropped, the letter after each dropped character upper-cased):

| Identifier | Text | Added by |
|---|---|---|
| `PrinterReadConfig` | `Printer._read_config` | C.6 |
| `GCodeDispatchHandleReady` | `GCodeDispatch._handle_ready` | C.7 |
| `GCodeDispatchHandleShutdown` | `GCodeDispatch._handle_shutdown` | C.7 |
| `GCodeDispatchHandleDisconnect` | `GCodeDispatch._handle_disconnect` | C.7 |
| `GCodeDispatchCmdM110` | `GCodeDispatch.cmd_M110` | C.7 |
| `GCodeDispatchCmdM112` | `GCodeDispatch.cmd_M112` | C.7 |
| `GCodeDispatchCmdM115` | `GCodeDispatch.cmd_M115` | C.7 |
| `GCodeDispatchCmdRESTART` | `GCodeDispatch.cmd_RESTART` | C.7 |
| `GCodeDispatchCmdFIRMWARERESTART` | `GCodeDispatch.cmd_FIRMWARE_RESTART` | C.7 |
| `GCodeDispatchCmdECHO` | `GCodeDispatch.cmd_ECHO` | C.7 |
| `GCodeDispatchCmdSTATUS` | `GCodeDispatch.cmd_STATUS` | C.7 |
| `GCodeDispatchCmdHELP` | `GCodeDispatch.cmd_HELP` | C.7 |
| `GCodeIOHandleReady` | `GCodeIO._handle_ready` | C.7 |
| `GCodeIOHandleShutdown` | `GCodeIO._handle_shutdown` | C.7 |
| `ConfigAutoSaveCmdSAVECONFIG` | `ConfigAutoSave.cmd_SAVE_CONFIG` | C.8 |

  With the six seeds (`Anon`, `ReactorCallbackInvoke`, `AddPrinterObjects`, `AddEarlyPrinterObjects`, `LoadConfig`, `LoadConfigPrefix`) the array holds 21 texts; `core_skeleton_links` passes on it.

Event arguments of `klippy:notify_mcu_error` and `klippy:notify_mcu_shutdown` (Changes 40). In Klipper the second argument of both is a dict: `{"error": text}` for the error event (`klippy.py:144`, `:151`) and `{"reason", "mcu", "event_type"}` for the shutdown event (`klippy.py:216`; `error_mcu.py:71-74` reads those keys). The kc events carry `values = {message, what}` for the error event (the error text is `values[1]`) and `values = {msg}` for the shutdown event, so the shutdown details are dropped. Nothing in G4 compares event arguments. Plan 4 widens `EventArgs` when it ports `error_mcu`, and the real `error_mcu` handlers cannot be fed before that.

Section by section (readings taken where the contract is silent; none changes a contract name):

- 4.1 `errors.h`: as declared. `DripModeEndSignal` has an empty text, `NotPortedError::what()` is `site + ": plan " + n`, `EnumerationError` passes its first argument to `ProtocolError`.
- 4.2 `pyval.h`: as declared; the texts of `as_bool`, `as_str` and `as_list` failures are `not a boolean`, `not a string`, `not a tuple` (the contract names only the texts of `as_real` and `as_int`). `type_tag` builds the five-letter float name from adjacent literals (rule 6).
- 4.3 `module.h`: as declared. `register_core_factories` registers the construction hook `gcode` (order 10), the early hook `pins` (order 10) and the row `board_pins` (`Implemented`, both functions, unit `BoardPins`); the mcu, motion and misc registration functions of `full_factory_table()` are the skeleton's empty bodies on this branch.
- 4.4 `labels.h`: see the table above.
- 4.5 `events.h`: as declared. `send` and `run_loop` share one pass over the live list: it walks by index, re-reads the size each time, and copies the owner and the `EventFn` out of the vector before each call (a handler may append and reallocate). `send` of an event nobody registered writes the `send_event` row with no handlers and calls nothing. `run_loop` writes its `invoke` row through the same `records_invoke` gate as `send` (C.3): the header comment of `run_loop` in `events.h` says "an `invoke` row precedes each call" without naming the gate, so a `run_loop` of an event outside the set of three would write no `invoke` row. Both real uses (`klippy:connect`, `klippy:ready`) are in the set, so the output is the contract's. The comment is left as it is (a header edit after the gate run would void its verdict); a later task that touches `events.h` should align it.
- 4.6 `registry.h`: as declared (a vector of entries plus a name index).
- 4.7 `hostenv.h`: `expanduser` is `home()` plus the rest for `~` and `~/...` and the text unchanged otherwise (Python also strips a trailing `/` of `HOME`, irrelevant for `/home/pi`). `FixedHostEnv`: see above.
- 4.8 `config.h`, `configfile.h`: as declared. `Config` forwards each getter to the `ph::cfg` wrapper inside `translate_errors` and has no logic of its own. `ConfigFileObject` registers `SAVE_CONFIG` through `printer.gcode().register_command` with owner `ConfigAutoSave.cmd_SAVE_CONFIG` and help `Overwrite config file and restart`. `check_unused_options` copies `tracker().items()`, runs `ph::cfg::check_unused` with a fresh report, throws `ConfigError` with the first Klipper text (nothing is cleared and `settings()` stays empty), otherwise fills `settings()` in the grouped order and calls `tracker().clear()`. The object holds pointers into its own tracker and must not move (it is created only through `make_shared`).
- 4.9 `chips.h`: as declared. Readings: `setup_pin` on a chip that is registered but not attached throws `std::logic_error` (Klipper cannot reach it); `attach_chip` of a name the space does not know throws `PinError("Unknown chip name '<name>'")`; `lookup_pin` fills the `chip` of an existing shared record whenever it is still null (commit `95fcd2f`, pinned inside `core_chips_register_and_resolver`).
- 4.10 `gcode_object.h`: as declared, with these readings. The library's runtime registers its eight builtins silently; the constructor takes the eight entries out before the listener is installed and registers them again through the wrapper (same handlers and help, `when_not_ready` true), so each writes one row in the original order. `status()` returns a real private `StatusRegistry` member (the misc track's macro store needs one). `OwnerScope` nests and `set_name_label` fixes a label for good. Changes 58: `GCodeDispatch` keeps ONE remembered label; a take sets it to the label registered for the taken name (null when none), the next put writes it as its row owner whatever the put's name and uses it up, and a put with nothing remembered writes owner null (`taken_label_`, fix round `da3d295`; pinned in `core_gcode_wrapper_writes_one_row` and `core_gcode_listener_owner_labels`, count unchanged). A `register` row whose owner is null erases the stored label of that command. `_handle_ready` calls `runtime().set_ready()`, `_handle_shutdown` calls `runtime().shutdown(<state text>)`.
- 4.11 `printer.h`: as declared, with these readings. (a) Handlers registered for `klippy:shutdown` are wrapped in a `catch (const std::exception&)` by `Printer::register_event_handler` (the frozen `EventBus` has no per-handler try); `invoke_shutdown` walks the list with `run_loop` and writes no row of its own, as the Python iterates the list directly. Handlers registered straight on `events()` are not wrapped (units use `Printer`, D35). (b) The sink marking of `set_state(ready)`: the sinks are marked ready only when the state change was applied, that is when the state was ready or startup; a printer that already failed or shut down does not flip its sinks to phase R. (c) `update_timer` and `unregister_timer` of a timer that was not registered through `Printer::register_timer` throw `KcError` (a unit bug, not a silent row-less call); the owner map keeps its entries after an unregister so a second unregister still writes its row before the reactor throws. (d) `lookup_as` and `load_as` pass a null (Python `None`) object through as `nullptr`; a label mismatch is `KcError("Printer object '<n>' is a '<x>', not a '<T>'")`. (e) A section name that is only white space has an empty module, no table row, and takes the missing path. (f) `load_object` removes its row with a destructor guard on every exit without a registered object, including a non-`std::exception` (a `FiberKilled` reaches the caller with its type; no `catch (...)`).
- 4.13 channel writers: as declared. `EventLog` and `KLog` keep each row rendered without its index and prepend `"i":<n>,` when read or written, so `drop` shifts later rows. `EventLog::drop` of a bad handle throws `std::out_of_range`. A null `const char*` label writes JSON `null` in every row that takes a label. `json_str` turns a malformed UTF-8 byte into U+FFFD (the contract says valid UTF-8 comes in). A short `fwrite` throws `std::runtime_error`.
- 4.14 `run.h` and `kc_run`: see the choices below.

Contract Changes 59 as built (`a6d8459`): in `kc_run --dict <name>=<file>` the name is the MCU's config name; `mcu` is the main MCU (the same as `--dict <file>`, key `""`), `rpi` is `[mcu rpi]`. After the config has loaded and before anything runs, every key of `dictionary_json` must be the dictionary key of some MCU section (`[mcu]` gives `""`, `[mcu <name>]` gives `<name>`); the first key (map order) that none gives makes `run_config_phase` return 2 with one line in `report.diags`, `dictionary '<name>': the config has no [mcu <name>] section` (`dictionary 'mcu': the config has no [mcu] section` for the main key), and `kc_run` prints it with the usage lines on stderr and writes nothing. The check covers the keys that come from a scenario's `dict` and `rpi_dict` too. A config that did not load keeps exit 3 (no section list to check against).

## Measured numbers

- Core test count n (job `s2-p3-core-list`, `./kc_p3_tests --list` on `jogewindows`, filtered with `command grep -c '^core_'`): 74. The brief and the plan say 73 (the 4 base tests plus 69 for C.1 to C.15); C.1 to C.15 hold 70, because C.13 added a ninth test, `core_privatehome_run_reads_included_files` (the private home read through a real `FixedHostEnv`, with an include and a symbolic link), which matches neither counted filter of C.13 (`core_run_` stays 6, `core_fixedhostenv_` 2). The list holds no name of another track, so `kc_p3_tests` has 74 tests in total on this branch. The stage lines below carry the value the run printed. After the final fix wave (`7992fad`, `e2cc709`, `2089559`; contract Changes 66) the core group holds 76: two `core_start_` tests load the real `error_mcu`.
- `kc_run` on the empty home (job `s2-p3-core-c14`, `jogelab-vm`): `kc_run: t config phase done: objects=4 settings=0 events=23 k=1 m=0 m2=0 startable=true`, exit 0. Condition: this holds only while the mcu, motion and misc factory functions of `full_factory_table()` are the skeleton's empty bodies (no `[mcu]` unit, no sink, no toolhead). The 4 objects are `gcode`, `gcode_io`, `configfile` and `pins`; the 23 events are the 16 construction rows plus 7 (`timer unregister`, the `SAVE_CONFIG` row, `add_object pins`, `send_event klippy:mcu_identify`, the two `invoke klippy:ready` rows, `config_end`). After the three constructor tracks merge the numbers change (`m01` is `objects=45`).
- Exit-code tests (`test_core_run.cpp`): `core_run_ready_startable` (0), `core_run_not_startable_exit_1` (1), `core_run_load_failed_exit_3` (3), `core_run_state_error_exit_4` (4), `core_run_limit_maps_to_exit_5` (5); exit 2 has no unit test (usage errors and the dictionary rule are covered by the cluster runs of C.14 and its fix round `s2-p3-core-c14`, `s2-p3-core-c14x`, `s2-p3-core-c14fix1`). Also in the file: `core_run_crlf_config_equals_lf` (Review Focus 1).
- PV3 (C.15, commit `97f561d`, reactor edges that `Printer::run` meets; job `s2-p3-core-c15`, `3 passed, 0 failed, 0 skipped`): `core_pv3_sys_pause_never` (`pause(NEVER)` outside a loop throws `std::logic_error("pause(NEVER) outside a loop")` and leaves the clock untouched), `core_pv3_mutex_lock_outside_loop` (locking a held mutex outside a loop throws `std::logic_error("Mutex::lock outside a loop")` and leaves it held; an unlocked mutex still locks without a loop), `core_pv3_pause_after_failed_run` (a `pause` after an exception ended `run()` returns the waketime at once, clock untouched). `loop_running()` also asks that the dispatch fiber is not dead, one condition more than the brief, because after a failed `run()` the pointer still names the dead fiber. The old reactor suite `kc_p2_tests` stays at 67 passed on `jogewindows`, `jogelab-vm` and `macstudio`.

## Choices of C.13 and the construction rows

The choices of `run_config_phase` (contract 4.14 leaves them open):

- Order: every dictionary is probe-loaded first (a bad one returns 2, nothing written); then `load_main_config`; then the dictionary-key rule (Changes 59); then `classify` with every `Implemented` or `Stub` row waived as `ported in ph_kc: <unit>`; then the diagnostics are copied in order into `RunReport::diags` (the text of each `ph::cfg::Diag`, one line each); exit 3 when the config did not load, with nothing written.
- `m.jsonl` is empty when the run created no sink (no `[mcu]` unit on this branch); `m2.jsonl` exists only when a second sink exists; each is encoded with the dictionary under the key of its sink (`""` for the sink named `mcu`).
- Files are written on exit 4 as well (the state was left not ready): `meta.json` then carries `"end":"error_exit"`. Exits 3 and 5 write nothing. `meta.json` `end` follows the return of `run()` (0 gives `config_done`); `run_result()` agrees today.
- Exit 2 is also the choice for an unloadable dictionary and for an output file that cannot be written (the contract says "2 usage"); the diagnostic is a line in `diags`: `dictionary '<name>': <loader text>`, `cannot open <path> for writing`, `<path>: <text>` or `write error on <path>`.
- `startable` is `report.startable()` and every kind present (`py_first_word` of each section) has a table row that is not `Out`. `ready` is the state text equal to `Printer::kMessageReady`.
- `kc_run` CLI readings (C.14): without `--scenario` the id is the fixed text `run`; `--max-virtual-s` accepts a finite value of 0 or more (negative, `nan` and text are usage errors); the `--out` directory is created; the last stdout line of exits 3, 4 and 5 is `kc_run: <id> FAIL: <first line of the state text, else the first diagnostic, else virtual time limit>` (exit 5 returns before `report.state` is set, so a config with diagnostics shows its first diagnostic there); exit 2 from `run_config_phase` prints the diagnostics and the usage lines.

The 16 construction rows (`core_gcode_construction_rows` and `core_start_row_order`; the rows of `Printer::Printer` before the callback runs), in order:

| Row | Event |
|---|---|
| 0 | `timer register ReactorCallback.invoke` (the `register_callback` of the connect body) |
| 1 to 3 | `event_handler` `klippy:ready`, `klippy:shutdown`, `klippy:disconnect` with `GCodeDispatch._handle_ready`, `._handle_shutdown`, `._handle_disconnect` |
| 4 to 11 | `gcode_cmd register` `M110`, `M112`, `M115`, `RESTART`, `FIRMWARE_RESTART`, `ECHO`, `STATUS`, `HELP` with owners `GCodeDispatch.cmd_<NAME>` |
| 12 | `add_object gcode` by `add_early_printer_objects` |
| 13, 14 | `event_handler` `klippy:ready`, `klippy:shutdown` with `GCodeIO._handle_ready`, `GCodeIO._handle_shutdown` |
| 15 | `add_object gcode_io` by `add_early_printer_objects` |

Then the start sequence adds, for a table with no other unit: `timer unregister ReactorCallback.invoke`, the `gcode_cmd register SAVE_CONFIG` row of `ConfigFileObject`, `add_object pins` by `add_printer_objects`, the rows of the sections and the hooks of the table, `send_event klippy:mcu_identify`, the `invoke` rows of `klippy:connect` and `klippy:ready`, and `config_end` with `k` = 1 (the one K row, `// Klipper state: Ready`). `configfile` is a direct store into the registry and has no `add_object` row.

## Shells

Methods that run after the config phase, each a throwing shell (contract D2, plan 4 ports them):

- `GCodeDispatch._handle_disconnect`: `NotPortedError("GCodeDispatch._handle_disconnect", 4)`.
- `GCodeDispatch.wait_done` (the `RuntimeHost` hook of the library runtime): `NotPortedError("GCodeDispatch.wait_done", 4)`.
- `GCodeDispatch.request_restart` (same hook): `NotPortedError("GCodeDispatch.request_restart", 4)`.
- `ConfigAutoSave.cmd_SAVE_CONFIG` (the `SAVE_CONFIG` handler): `NotPortedError("ConfigAutoSave.cmd_SAVE_CONFIG", 4)`.
- `GCodeIO._handle_ready` and `GCodeIO._handle_shutdown` are registered with empty bodies (the fd, chunking and the EOF restart are plan 4).

## Open items for the controller

- `Printer::run` stops at the marker: it calls `reactor().run()` once and the connect body ends in `request_exit("config_done")`, so the second `reactor.run()` of `klippy.py:181-184` (the run after the config phase, the disconnect epilogue) is plan 4.
- `kc_run` has no unit test for exit 2 and for the CLI flags; the proof of C.14 is the cluster runs named above. A CLI test file is a candidate for plan 3's Task 0 or the gate track.
- The comment of `EventBus::run_loop` in `events.h` does not name the `records_invoke` gate (see 4.5 above).
- The notify arguments (Changes 40) and the shutdown details are the widening of `EventArgs` that plan 4 does with `error_mcu`.
- The numbers `objects=4 events=23` and `m=0` hold only on this branch; the first merged-tree run (gate G.5) replaces them.
