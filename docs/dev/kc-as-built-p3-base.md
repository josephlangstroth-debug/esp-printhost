# Stage 2 kc: as built, plan 2 base track (P3)

Written by Task T0.6 and completed by Task T0.14. The numbers below were printed by the cluster jobs named beside them.

## Re-key

Steps 1 to 10 of T0.6 (the controller committed `refs.sha256` and `acceptance.json` in step 8; the full G0 verdict and the NAS tar of steps 9 and 10 are recorded below).

- Tree: `T05` = `9a8e029fa64eacda07b0f8d7171093a4da4c5370`, `GEN` = `9a8e029fa64eacda07b0f8d7171093a4da4c5370`.
- Step 1 (`G0 --only 3 --force`): `PREV` = `run1.prev.20261206`; run 1 `kc_ref_all: 32 ok, 0 failed, 395 s`, run 2 `32 ok, 0 failed, 392 s`, run 3 `32 ok, 0 failed, 381 s`; 32 lines `3 runs identical [ok]`; `32 tapes in host/test/kc/tape`.
- Step 2 (`rekey-check`, job `s2-p3-base-g0-rekey`): 28 lines `kc_cmp rekey <id> [ok]`, last line `kc_cmp: rekey PASS ids=28`.
- Step 3 (job `s2-p3-base-g0-c0`), every value as printed:

| id | m | crc | cfg | obj | e | config_end rows | k |
|---|---|---|---|---|---|---|---|
| c00 | 45 | 942140474 | 904 | 278 | 1107 | 1 | 1 |
| c01 | 45 | 1076353796 | 905 | 278 | 1107 | 1 | 1 |
| c02 | 45 | 926057313 | 904 | 278 | 1107 | 1 | 1 |
| c03 | 43 | 4221516369 | 904 | 278 | 1107 | 1 | 1 |
| c04 | 46 | 1808537236 | 908 | 279 | 1110 | 1 | 1 |
| m01 | 38 | 3215279577 | 98 | 45 | 215 | 1 | 1 |

  The pinned lines: `c01 step 1`, `c02 pwm 1`, `c03 pwm 1`, `c04 oids 1`, all as expected.

- Step 5 (`G0 --only 4`, then job `s2-p3-base-g0-accdiff`): `real host/test/kc/acceptance.json written from this run (first run) [ok]`; 32 lines `acceptance <id> accepted|excluded [ok]` (31 accepted; `w1_cost2` excluded, as in the committed 28); `c01` to `c04` all `accepted`; `real w1 accepted [ok]`; `real w1 vs R4 t4.serial class-equal [ok]`; `acceptance28 equal` and `4`.
- Step 6 (job `s2-p3-base-g0-manifest`): `unkeyed 119` (64 `settings.jsonl` and `objects.jsonl`, 32 keys for `c01` to `c04` (their other files, tapes and scenarios), 21 `.gcode`, 2 harness tests); `manifest: added 119 keys`, `manifest: updated (73 keys changed, 0 unchecked)`, `manifest: ok (450 keys checked, 0 unchecked)`, `second update identical`. The 73 STALE keys of the first check equal the 73 keys built from the committed `refs.sha256` (28 `e.jsonl`, 28 `m.jsonl`, 8 `m2.jsonl`, 8 keyed harness files, `acceptance.json`): `diff` printed nothing. The working-tree `refs.sha256` holds 450 keys and its five header lines, with `# generator:` set to `GEN`; against HEAD it removes 73 keys and adds 192 lines (73 changed plus 119 added).
- Step 9 (`G0 --track p0`, all ten stages, run on the committed tree `fe58616854f8f10018a2333e0365953a6c56a2a4` with the 32 references of run 1 kept and runs 2 and 3 regenerated): no line holds `[FAIL`; ten stages each with `[ok]` lines; stage 1 `inputs manifest: ok (450 keys checked, 0 unchecked) [ok]` and `inputs kc_scn list: 32 scenario ids [ok]`; stage 3 `virtual run 1: the 32 references of ... are kept` with run 2 `kc_ref_all: 32 ok, 0 failed, 215 s` and run 3 `32 ok, 0 failed, 205 s`, 32 lines `3 runs identical [ok]`, `virtual 32 tapes in host/test/kc/tape [ok]`; stage 8 `manifest update byte-identical [ok]`; last line `GATE G0: PASS`.
- Step 10 (NAS tar): `kc-g0-run1-20261206.tar.gz` in the NAS stage 2 backup directory, 169536349 bytes, checksum file `kc-g0-run1-20261206.tar.gz.sha256` (`sha256sum -c` prints `OK`); the tar lists 32 entries ending `/settings.jsonl`, and its 312 file names and byte sizes equal a `find -printf` of the cluster `run1`. The old tar `kc-g0-run1-20261203.tar.gz` (162434081 bytes) and the cluster directory `run1.prev.20261206` are kept.

## Baseline and second differential

The two lines of `gcode_rt_diff` over the 2,199 scenarios of the RatOS goldens (936 + 135 + 1,128), run with `./gcode_rt_diff $HOSTSRC/test/ratos/golden` on the cluster. D45: the baseline separates a regression of the additive edits from a defect that was already there. Each line is in the body of its commit and was copied from there (`git log --format=%b | grep gcode_rt_diff`).

- Baseline (T0.1, commit `6f5bee5`, before any edit of `ph_cfg` or `ph_gcode_rt`; job `s2-p3-base-g4-diff0`): `baseline gcode_rt_diff: scenarios 2199  match 2199  mismatch 0  state-violations 0  leaks 0`
- After the additive edits A1, A2 and A7 (T0.11, commit `0e8dee4`; job `s2-p3-base-g4-diff`): `gcode_rt_diff after the edits: scenarios 2199  match 2199  mismatch 0  state-violations 0  leaks 0`

The two lines carry the same numbers (the second run's `diff1.txt` and the baseline's `diff0.txt` were compared with `diff` and it printed nothing). The old-suite `gcode_rt_diff --synthetic` floor (106 matches) is a different run, see `## Floors`.

Numbers read again at T0.14 Step 1, with text filters and `ssh` only:

- `host/test/kc/refs.sha256` holds 450 keys (`grep -c -E '^[0-9a-f]{64}  '`): the 331 keys of the merged plan 1 tree plus 119 added at T0.6 (64 `settings.jsonl` and `objects.jsonl`, 32 keys for `c01` to `c04`, 21 `.gcode`, 2 harness tests); the 73 re-keyed keys of plan 1 keep their names and change their hashes. 32 of the 450 are scenario keys (`kc_corpus_check` counts them against `KC_CORPUS_N=32`).
- NAS tars in the stage 2 backup directory: `kc-g0-run1-20261203.tar.gz` (162,434,081 bytes, the 28 references of plan 1) and `kc-g0-run1-20261206.tar.gz` (169,536,349 bytes, the 32 references of T0.6); `sha256sum -c` of each `.sha256` file prints `OK`.
- Cluster directory of the previous run1: `/shared/home/hpc/ratos-esp/kc/work/kc-g0/run1.prev.20261206` (only this one exists; the older 28-reference run1 of plan 1 is in the 20261203 tar).

## F12 table

Plan 1's final review (F12) found that adding a scenario, a `kc_ref` test file, a gate or a track changed a dozen hard-coded places and nothing found them. T0.5 and T0.7 replaced them by one table in `host/tools/kc_gate/lib.sh`; this is where each former literal now comes from.

| What | Where it lives now | Value |
|---|---|---|
| scenarios in the corpus | `KC_CORPUS_N` (`lib.sh`); read by `g0.sh` (`G0_EXPECT`), `g1.sh` stage 5 (`kc_ref_all: <N> ok, 0 failed`, `cnt != <N>`), `gchip.sh` (`GCH_TAPES`) | 32 |
| `kc_ref` test files | `KC_REF_TEST_FILES_N` (`lib.sh`), read by the file count of `g0.sh` | 12 |
| neg-suite mutations | `KC_NEG_N` (`lib.sh`), read by the neg-suite line of `g0.sh` | 42 |
| scenario keys of `refs.sha256` | `kc_corpus_check <prefix>` (`lib.sh`), called at G0 stage 1 as `inputs`; prints `<prefix> refs.sha256 holds <n> scenario keys [ok]` or `[FAIL: <n> scenario keys in refs.sha256, expected <N>]` or `[FAIL: host/test/kc/refs.sha256 is missing]` | 32 |
| manifest line | `kc_manifest_unchecked` (`lib.sh`): the line `manifest: ok (<n> keys checked, <u> unchecked)` passes only for `u` = 0 | 450 keys, 0 unchecked |
| gates and their stages | `KC_GATES` and `KC_STAGES_G0` to `KC_STAGES_GCH` (`lib.sh`); `kc_gate_script` maps a gate to its script (`g4.sh` for G4) | 6 gates, 53 stages |
| tracks and job prefixes | `KC_TRACKS` and `kc_track_prefix` (`lib.sh`); `kc_gate.sh` reads them for `--track` and its usage text | `p0 p1 p2 p3 p10 m` |
| test executables named by a gate | `KC_EXE_GATES` (`lib.sh`), compared at G0 stage 2 with `kc_test_exes.txt` that `kc.cmake` writes | `kc_t0_tests=G0 kc_p1_tests=G1,G2 kc_p2_tests=G3 kc_p3_tests=G4` |
| stage total of `all --dry-run` | computed from the tables by `test_gate.sh` (it asserts 53 and six `=== gate ` lines) | 53 stage lines |
| literals 27 and 28 in the gate scripts | a check of `test_gate.sh` greps `g?.sh` and `gchip.sh` for them (comment lines and the two `--time 28` minutes exempt) and must print nothing | none |

What stays a literal on purpose (coverage choices, not corpus counts): `G2_MIN_M=20` in `g2.sh`, the QEMU default set `GCH_QEMU_DEFAULT` (`w1,m01,m02,m03,m04,m05`; plan 3's Task 0 item PC9 widens it), the floors of `## Floors`. The old list of hard-coded places in `docs/dev/kc-as-built.md` ("The corpus and the gate shape are hard-coded in these places") is superseded by this table, except the counts of its last three bullets, which still name 28 and 36 and are history of plan 1.

## Floors

The old-suite floors of contract D39 (GM7, T0.8), enforced by the `old` stage of every gate (`old_atleast` in `lib.sh`; a missing line fails too, and the field that must be 0 is checked at the same time):

| Suite | Field | Floor | Must be 0 |
|---|---|---|---|
| `ph_tests` | passed | 35839 | failed |
| `gcode_rt_tests` | passed | 8750 | failed |
| `cfg_tests` | passed | 34169 | failed |
| `ratos_diff` | match | 936 | mismatch |
| `gcode_rt_diff --synthetic` | match | 106 | mismatch |

Also pinned by the `old` stage: `100% tests passed`, ctest skipped 0, `ctest -N` total 9 (no kc target calls `add_test`), `nm ph::kc` count 0 in the old test binaries, and the `compile-commands:` line of `cc_check.sh`. `cfg_tests` runs only inside ctest, so `KC_OLD_RUN` gained the line `cfg_tests: <its last output line>`. The values printed on this branch (T0.11 `KG G4 --track p3 --branch --only 11`): ph_tests 35839, gcode_rt_tests 8750, ratos_diff 936 with 0 mismatches, gcode_rt_diff 106 with 0, cfg_tests 34169.

## Additive edits

The only edits of existing `ph_cfg` and `ph_gcode_rt` files (contract 4.16, T0.11, commit `0e8dee4`). Every one adds lines and deletes none (`git diff --numstat 372ceb8` over the six files shows 0 in the deleted column: 5, 5, 4, 4, 3 and 12 lines added). `host/tools/kc_path_exceptions.txt` holds six lines, one pair per edit, and is the guard's only allowance for them; a further edit of these files is a contract amendment and must repeat the second differential.

| Edit | Files | What |
|---|---|---|
| A1 | `host/include/ph/cfg/specs.h`, `host/src/cfg/specs.cpp` | `read_macro_spec` and `read_delayed_spec`, public forwards to the file-local readers of `macro_specs` and `delayed_specs` |
| A2 | `host/include/ph/gcode_rt/runtime.h`, `host/src/gcode_rt/runtime.cpp` | `GCodeRuntime::take_connect_handlers` and `take_ready_handlers`: swap the stored handlers into a local and return it, so the caller takes them once and the runtime keeps none |
| A7 | `host/include/ph/gcode_rt/registry.h`, `host/src/gcode_rt/registry.cpp` | `CommandRegistry::set_listener`; the listener is called after `register_command` ("register"), after `put_command` ("put") and before the return of `take_command` ("take") |

Tests (all in `kc_p3_tests`, file `test_core_additive.cpp`): `core_additive_read_macro_spec_equals_macro_specs`, `core_additive_take_connect_handlers_moves_and_clears`, `core_additive_registry_listener_ops`. The differential after the edits is in `## Baseline and second differential`.

## Real-chelper test citation

The C7 requirement (the step generators and the flush run on the real vendored chelper, not on a double) is met by plan 1's `host/test/kc/p1/test_chelper.cpp`, lines 87 and 189: line 87 is the `generate_steps(1.0)` call of the helper `run_x_move` (used by `chelper_x_move_reaches_sink`, `chelper_two_queues_one_sink` and `chelper_input_shaper_passthrough`), line 189 the loop that calls `generate_steps(ft)` for every stepper and then `flush` of the real `StepperSync` in 0.5 s batches, as the toolhead does (the digest tests of the squares and pressure-advance moves). Both are followed by a check that the real `flush` returned 0. Plan 2 adds no new chelper test; the `Trapq` facade test (PR9) and the other chelper items stay with plans 3 to 5.

## Skeleton

Landed by T0.10a (`7cefac2`) and T0.10b (`5d6c969`); `aa7acc7` made `TestHostEnv` not copyable. The contract's table of §3.1 gives each file its owner after HO-0.

Frozen interfaces (a change is a contract amendment first):

- 26 headers in `host/include/ph/kc/` and 8 in `host/include/ph/kc/units/` that carry the text of contract 4.1 to 4.17: `errors pyval pyval_bridge module labels events registry hostenv fixed_hostenv config configfile chips gcode_object printer chan_json chan_e chan_k chan_cfg run labels_core mcu_model labels_mcu labels_motion labels_io labels_misc stubs` and `units/{toolhead stepper force_move stepper_enable gcode_move heaters gcode_macro webhooks}`. `mcu_model.h` also carries the public declarations of Changes 13 and 47: `McuModel::get_max_stepper_error() const` and the six `[[noreturn]]` shells (`McuEndstop::home_wait`, `query_endstop`, `McuTrsync::set_home_end_time`, `stop`, `TriggerDispatch::wait_end`, `stop`). `Dictionary` has its five additions with bodies `throw std::logic_error("Dictionary::<name>: HO-2")`.
- `FactoryTable` (`module.cpp`, real bodies: duplicate check, sorted insert, binary-search find, hooks stably sorted by `order`), `full_factory_table()` (`factories.cpp`: the five `register_<track>_factories` in the order core, mcu, motion, io, misc, each an empty function in the track's own file) and `all_labels()` (`labels.cpp`: the five arrays concatenated, sorted bytewise, unique).
- The five label arrays, each seeded: `kLabelsCore` with the six texts of contract 4.4 (`<anon>`, `ReactorCallback.invoke`, `add_printer_objects`, `add_early_printer_objects`, `load_config`, `load_config_prefix`), `kLabelsMcu` with `MCU._mcu_identify`, `kLabelsMotion` with `ToolHead.__init__`, `kLabelsIo` with `PrinterHeaters.load_config`, `kLabelsMisc` with `GCodeMacro.cmd`. `## Label inventory` says which array owns every other text.
- CMake: `host/cmake/kc/p3.cmake` (`ph_kc_units`, `ph_kc_p3`, the umbrella link, `kc_test_exe(kc_p3_tests ...)`, and `kc_vp_run` from T0.13 sits in `p2.cmake`) and the five `p3_<track>.cmake` fragments that each track extends. `kc.cmake` writes `kc_test_exes.txt` (T0.12). `ph_kc_units` and `ph_kc_p3` go through `kc_target`, so they carry `-ffp-contract=off`.
- `run.cpp`, `fixed_hostenv.cpp`, `kc_run_main.cpp`: minimal bodies (`run_config_phase` returns 2, empty `FixedHostEnv` reads, `main` prints `kc_run: not implemented` and exits 2).
- `host/tools/kc_gate/g4.sh`: header comment only; stages 1 to 9 print `[FAIL: stage not implemented]` until the gate track fills them, stages 10 and 11 are the shared functions and run.
- `host/tools/kc_path_exceptions.txt`: the six lines of `## Additive edits`.

Measured build facts (cluster jobs, no number below was taken on the laptop):

- `kc_p3_tests` builds and runs on `jogewindows` (musl x86-64, 8 CPUs, 9000 MB) and on `jogelab-vm` (glibc, 4 CPUs, 3000 MB): jobs `s2-p3-base-t10a-unit` and `s2-p3-base-t10a-final`. The ASan and UBSan build on `jogewindows` (`s2-p3-base-t10b-san2`) ran without running out of memory; its log warns only in `third_party` (kjinja unused functions, chelper sign-compare and unused parameters), never in kc code.
- `kc_run` builds on `jogelab-vm` with 4 CPUs and 3000 MB, plain (`s2-p3-base-t10a-run`) and sanitized (`s2-p3-base-t10b-sanrun`), and prints `kc_run: not implemented` and `kc_run rc 2`.
- `cc_check.sh` sees the numeric flags of the new targets: job `s2-p3-base-t10a-flags` printed `flags ph_kc_units 3 3` and `flags ph_kc_p3 2 2`.
- All 40 headers of `ph/kc` and `ph/kc/units` compile on their own under `-Wall -Wextra -Werror` (job `s2-p3-base-t10a-hdrs`; it found the `pyval.h` include, see the deviations).
- A deliberately broken header (the `#include <string>` of `labels.h` removed, job `s2-p3-base-t10a-bad`) fails the build in `labels.cpp` with GCC 15.2's wording `'string' is not a member of 'std'`.
- `kc_p1_tests dict_` stays green with the `Dictionary` stubs (`s2-p3-base-t10a-dict`: 10 passed).
- The ctest total stays 9 and `kc_check_paths.sh` prints `kc_check_paths: ok (10 checks, 1 stubs)` on the committed tree.
- Job names carry an 8-hex hash of the file list (T0.9, `kc_job_suffix`): a changed file list is a new name and a full build, and `kc_reap_src` removes regenerable source copies on the cluster that are older than 24 hours (since the early-review fix on s3-gate 1def81f: once per gate run, serially, before the first job, and never a copy whose `src` changed in the last 60 minutes; contract Changes 64).

Test doubles of `host/test/kc/p3/p3_testenv.h` (header-only, everything in an anonymous namespace, no test names; the same kind of double is duplicated by `mcu_testenv.h`, `motion_testenv.h` and `test_io_util.h` on purpose: one test executable, one owner per file, contract 3.9 and Changes 14, 16, 17 and 41):

- `TestHostEnv : HostEnv`: a `ph::cfg::MemBackend` mounted at `/home/pi` through a `ph::cfg::Vfs` as source and sink, so `write_replace` below it succeeds (Changes 45); `home()` is `/home/pi`, `read_proc_meminfo` is true with an empty text, `read_host_temperature` is false; `put(path_below_home, text)` writes a file into the tree (leading slashes are stripped). Copy and move are deleted: the `Vfs` points into the object's own backend.
- `load_text(env, printer_cfg_text)`: puts the text as `printer.cfg` and returns the `ph::cfg::Loaded` the loader makes of it.
- `TestRoot { cf, cfg }`: a `ConfigFileObject` and the root `Config` of one text.
- `TestPrinter`: members `env clock feed poller reactor rec table printer` in that order, a constructor `(printer_cfg_text, add_rows)`, `root(text)`, `e_rows()` and `k_rows()`. Its constructor and `root()` are only type-checked at the base: they link once core lands `Printer`, `ConfigFileObject` and `Recorders` (HO-1), and no test may use them before that.

## Deviations from the contract

The code or tests differ from the contract's text in these places; each was accepted by the controller.

- `pyval.h` also includes `ph/cfg/wrapper.h` (T0.10a): `ph::cfg::ElemKind`, which the contract's `using` names, is declared there, so the header as printed did not compile alone. The include is additive and renames nothing.
- The public addition `Feed::eof_reached(now)` (T0.13): a closed pipe reports POLLHUP beside unread data, which `Feed::at_eof` (no unread bytes) cannot express, and the permanent differential fails without it; `at_eof` is unchanged.
- The vpoll stage-4 FAIL texts read `cpp vpoll [FAIL: ...]` like every other stage-4 FAIL line, while contract Changes 28 wrote `g3 vpoll [FAIL: ...]` (controller ruling: the code's wording stands; the verdict keys on `[FAIL`).
- GM5's two override lines (`gate: override GATE_TOOLS=<v>` and `gate: override GCH_FW_DIR=<v>`) live in `kc_gate.sh`, not in `gchip.sh:83` (T0.8, follows the brief).
- Commit `e9a1d76` adjusted `test_check_paths.sh` fixture 6 so that it keeps the six committed exception lines (T0.12): the committed T0.11 edits need the six-line file, and without it the G0 selftest stage cannot pass.
- T0.3 updated the channel-file lists of `test_channels.py` and `test_kc_ref_w1.py` (the settings and objects files now exist whenever `e` is recorded).
- `TestHostEnv` deleted its copy and move operations (`aa7acc7`; the contract's text shows none).

Smaller departures that need no ruling: `find_dup` in `labels.cpp` also reports a text that occurs twice inside one array (T0.10a); `fixed_hostenv.h` is written from the prose of contract 4.7, which has no code block; the `chan_*` headers wrap their declarations in `ph::kc::chan`; extra standard includes in `config.h`, `printer.h` and `configfile.h` (T0.10a); `kc_corpus_check` also prints a FAIL line for a missing `refs.sha256` and `kc_gate.sh` sources `lib.sh` before it parses arguments (T0.7); stage 4 of G3 also requires exactly 300 sequences in the vpoll result line, `kc_vp_run` returns 2, 3 or 5 for usage, a malformed spec and an exception (T0.13, with the carry-over commit `bd91391`).

## Label inventory

Printed by `kc_cmp.py labels --cut config` over the 32 references of `run1` (job `s2-p3-base-g0-labels`): one `label <text>` line per label in printed order, then the count. T0.10a seeds `kLabelsCore` from this block.

```
label <anon>
label BedMesh.__init__
label BedMesh.cmd_BED_MESH_CLEAR
label BedMesh.cmd_BED_MESH_MAP
label BedMesh.cmd_BED_MESH_OFFSET
label BedMesh.cmd_BED_MESH_OUTPUT
label BedMesh.handle_connect
label BedMeshCalibrate.cmd_BED_MESH_CALIBRATE
label CartKinematics._motor_off
label ClockSync._get_clock_event
label ConfigAutoSave.cmd_SAVE_CONFIG
label ControllerFan.__init__
label ControllerFan.callback
label ControllerFan.handle_connect
label ControllerFan.handle_ready
label DelayedGcode.__init__
label DelayedGcode._gcode_timer_event
label DelayedGcode._handle_ready
label DisplayGroup.__init__
label DisplayStatus.cmd_M117
label DisplayStatus.cmd_M73
label DisplayStatus.cmd_SET_DISPLAY_TEXT
label DisplayTemplate.__init__
label ExcludeObject.__init__
label ExcludeObject._handle_connect
label ExcludeObject._reset_file
label ExcludeObject.cmd_EXCLUDE_OBJECT
label ExcludeObject.cmd_EXCLUDE_OBJECT_DEFINE
label ExcludeObject.cmd_EXCLUDE_OBJECT_END
label ExcludeObject.cmd_EXCLUDE_OBJECT_START
label ExtruderStepper._handle_connect
label Fan._handle_request_restart
label FirmwareRetraction.cmd_G10
label FirmwareRetraction.cmd_G11
label FirmwareRetraction.cmd_GET_RETRACTION
label FirmwareRetraction.cmd_SET_RETRACTION
label ForceMove.cmd_FORCE_MOVE
label ForceMove.cmd_SET_KINEMATIC_POSITION
label ForceMove.cmd_STEPPER_BUZZ
label GCodeDispatch._handle_disconnect
label GCodeDispatch._handle_ready
label GCodeDispatch._handle_shutdown
label GCodeDispatch.cmd_ECHO
label GCodeDispatch.cmd_FIRMWARE_RESTART
label GCodeDispatch.cmd_HELP
label GCodeDispatch.cmd_M110
label GCodeDispatch.cmd_M112
label GCodeDispatch.cmd_M115
label GCodeDispatch.cmd_RESTART
label GCodeDispatch.cmd_STATUS
label GCodeIO._handle_ready
label GCodeIO._handle_shutdown
label GCodeMacro.__init__
label GCodeMacro.cmd
label GCodeMacro.handle_connect
label GCodeMove._handle_activate_extruder
label GCodeMove._handle_home_rails_end
label GCodeMove._handle_ready
label GCodeMove._handle_shutdown
label GCodeMove.cmd_G1
label GCodeMove.cmd_G20
label GCodeMove.cmd_G21
label GCodeMove.cmd_G90
label GCodeMove.cmd_G91
label GCodeMove.cmd_G92
label GCodeMove.cmd_GET_POSITION
label GCodeMove.cmd_M114
label GCodeMove.cmd_M220
label GCodeMove.cmd_M221
label GCodeMove.cmd_M82
label GCodeMove.cmd_M83
label GCodeMove.cmd_RESTORE_GCODE_STATE
label GCodeMove.cmd_SAVE_GCODE_STATE
label GCodeMove.cmd_SET_GCODE_OFFSET
label GCodeMove.reset_last_position
label GCodeRequestQueue._handle_connect
label Heater.__init__
label Heater._handle_shutdown
label HeaterCheck.handle_connect
label HeaterCheck.handle_shutdown
label HelperTemperatureDiagnostics.__init__
label HomingViaProbeHelper._handle_command_error
label HomingViaProbeHelper._handle_home_rails_begin
label HomingViaProbeHelper._handle_home_rails_end
label HomingViaProbeHelper._handle_homing_move_begin
label HomingViaProbeHelper._handle_homing_move_end
label HomingViaProbeHelper._handle_mcu_identify
label HostResponder.cmd_M118
label HostResponder.cmd_RESPOND
label IdleTimeout.__init__
label IdleTimeout.cmd_SET_IDLE_TIMEOUT
label IdleTimeout.handle_ready
label IdleTimeout.handle_sync_print_time
label IdleTimeout.timeout_handler
label ImmutablePrinterConfigStatusWrapper._handle_connect
label InputShaper.cmd_SET_INPUT_SHAPER
label InputShaper.connect
label MCU.__init__
label MCU._connect
label MCU._disconnect
label MCU._firmware_restart
label MCU._mcu_identify
label MCU._ready
label MCU._shutdown
label MCU_stepper._query_mcu_position
label MCU_trsync._shutdown
label ManualProbe.__init__
label ManualProbe.cmd_MANUAL_PROBE
label ManualProbe.cmd_Z_ENDSTOP_CALIBRATE
label ManualProbe.cmd_Z_OFFSET_APPLY_ENDSTOP
label NamedOffsetManager._handle_connect
label NamedOffsetManager._handle_motor_off
label NamedOffsetManager.cmd_GET_NAMED_OFFSETS
label NamedOffsetManager.cmd_GET_POSITION
label NamedOffsetManager.cmd_RESET_NAMED_OFFSET
label NamedOffsetManager.cmd_RESTORE_GCODE_STATE
label NamedOffsetManager.cmd_SAVE_GCODE_STATE
label NamedOffsetManager.cmd_SET_NAMED_OFFSET
label PIDCalibrate.cmd_PID_CALIBRATE
label PauseResume.cmd_CANCEL_PRINT
label PauseResume.cmd_CLEAR_PAUSE
label PauseResume.cmd_PAUSE
label PauseResume.cmd_RESUME
label PauseResume.handle_connect
label PrintStats.__init__
label PrintStats.cmd_SET_PRINT_STATS_INFO
label Printer._read_config
label PrinterExtruder.__init__
label PrinterExtruder.cmd_M104
label PrinterExtruder.cmd_M109
label PrinterFan.cmd_M106
label PrinterFan.cmd_M107
label PrinterHeaterBed.__init__
label PrinterHeaterBed.cmd_M140
label PrinterHeaterBed.cmd_M190
label PrinterHeaterFan.__init__
label PrinterHeaterFan.callback
label PrinterHeaterFan.handle_ready
label PrinterHeaters._handle_ready
label PrinterHeaters.cmd_M105
label PrinterHeaters.cmd_TEMPERATURE_WAIT
label PrinterHeaters.cmd_TURN_OFF_HEATERS
label PrinterHeaters.load_config
label PrinterHeaters.turn_off_all_heaters
label PrinterHoming.cmd_G28
label PrinterMCUError._handle_notify_mcu_error
label PrinterMCUError._handle_notify_mcu_shutdown
label PrinterMotionReport._connect
label PrinterMotionReport._shutdown
label PrinterRail.add_extra_stepper
label PrinterSensorGeneric.__init__
label PrinterSkew._handle_connect
label PrinterSkew.cmd_CALC_MEASURED_SKEW
label PrinterSkew.cmd_GET_CURRENT_SKEW
label PrinterSkew.cmd_SET_SKEW
label PrinterSkew.cmd_SKEW_PROFILE
label PrinterStats.generate_stats
label PrinterStats.handle_ready
label PrinterStepper
label PrinterStepperEnable._handle_request_restart
label PrinterStepperEnable.cmd_M18
label PrinterStepperEnable.cmd_SET_STEPPER_ENABLE
label PrinterSysStats._disconnect
label PrinterTemplateEvaluator.__init__
label ProbeCommandHelper.cmd_PROBE
label ProbeCommandHelper.cmd_PROBE_ACCURACY
label ProbeCommandHelper.cmd_PROBE_CALIBRATE
label ProbeCommandHelper.cmd_QUERY_PROBE
label ProbeCommandHelper.cmd_Z_OFFSET_APPLY_PROBE
label ProbeEndstopWrapper.__init__
label ProbeSessionHelper._handle_command_error
label ProfileManager.cmd_BED_MESH_PROFILE
label QueryADC.cmd_QUERY_ADC
label QueryEndstops.cmd_QUERY_ENDSTOPS
label RatOS._connect
label RatOS._handle_shutdown
label RatOS.cmd_ALLOW_UNKNOWN_GCODE_GENERATOR
label RatOS.cmd_BEACON_CHECK_DIRECTIONAL_REPEATABILITY
label RatOS.cmd_BEACON_PROBE_CLEAN
label RatOS.cmd_BYPASS_GCODE_PROCESSING
label RatOS.cmd_CACHE_IS_GRAPH_FILES
label RatOS.cmd_CAMERA_SNAPSHOT
label RatOS.cmd_CHECK_BED_MESH_PROFILE_EXISTS
label RatOS.cmd_CONSOLE_ECHO
label RatOS.cmd_DEBUG_ECHO_STACK_TRACE
label RatOS.cmd_HELLO_RATOS
label RatOS.cmd_MOVE_TO_SAFE_Z_HOME
label RatOS.cmd_PROCESS_GCODE_FILE
label RatOS.cmd_RAISE_ERROR
label RatOS.cmd_RATOS_LOG
label RatOS.cmd_SET_ZERO_REFERENCE_POSITION
label RatOS.cmd_SHOW_IS_GRAPH_FILES
label RatOS.cmd_SYNC_GCODE_POSITION
label RatOS.cmd_TRY
label RatOSHoming.__init__
label RatOSHoming.cmd_G28
label ReactorCallback.invoke
label ResonanceGenerator.cmd_GENERATE_RESONANCES
label ResonanceGenerator.cmd_OSCILLATE
label SaveVariables.cmd_SAVE_VARIABLE
label ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE
label SecondarySync._get_clock_event
label TMCCommandHelper.__init__
label TMCCommandHelper._handle_connect
label TMCCommandHelper._handle_mcu_identify
label TMCCommandHelper._handle_sync_mcu_pos
label Temperature_HOST.__init__
label ToolHead.__init__
label ToolHead._flush_handler
label ToolHead._handle_shutdown
label ToolHead.cmd_G4
label ToolHead.cmd_M204
label ToolHead.cmd_M400
label ToolHead.cmd_SET_VELOCITY_LIMIT
label TuningTower.__init__
label TuningTower.cmd_TUNING_TOWER
label VirtualSD.__init__
label VirtualSD.cmd_M20
label VirtualSD.cmd_M21
label VirtualSD.cmd_M23
label VirtualSD.cmd_M24
label VirtualSD.cmd_M25
label VirtualSD.cmd_M26
label VirtualSD.cmd_M27
label VirtualSD.cmd_SDCARD_PRINT_FILE
label VirtualSD.cmd_SDCARD_RESET_FILE
label VirtualSD.cmd_error
label VirtualSD.handle_shutdown
label add_early_printer_objects
label add_printer_objects
label load_config
label load_config_prefix
label lookup_display_templates
label lookup_template_eval
label lookup_tmc_uart_mutex
labels: 235 distinct
```

### Owner arrays

Every text of the inventory with the array that owns it, by the rules of contract 4.4: a text belongs to the track that owns the Python class (`MCU.*`, `MCU_trsync`, `ClockSync` and `SecondarySync` to mcu; the toolhead, G-code move, stepper, rail, enable, probe, homing, input-shaper, bed-mesh, skew, exclude-object and firmware-retraction classes to motion; the heater, fan, sensor, ADC, TMC and display-template classes and the module-level `lookup_*` functions of `output_pin`, `display` and `tmc_uart` to io; `GCodeMacro`, `DelayedGcode`, the owner-chain modules, `virtual_sdcard` and the status, statistics and stub classes to misc; `Printer`, `GCodeDispatch`, `GCodeIO` and `ConfigAutoSave` to core), and a text that the modules of more than one track produce lives in the core array. The core array holds the six shared texts (`add_printer_objects`, `add_early_printer_objects`, `load_config`, `load_config_prefix`, `<anon>`, `ReactorCallback.invoke`), which T0.10a seeded; the inventory shows no further shared text (the three other module-level names, `lookup_display_templates`, `lookup_template_eval` and `lookup_tmc_uart_mutex`, are each produced by one io module). Counts: core 21, mcu 10, motion 93, io 39, misc 72, together the 235 distinct texts. A text marked `(seeded)` is already in the array of the skeleton; every other text is "to be added by <track>" when that track writes its constants.

#### kLabelsCore (21 texts)

```
<anon>  (seeded)
ConfigAutoSave.cmd_SAVE_CONFIG
GCodeDispatch._handle_disconnect
GCodeDispatch._handle_ready
GCodeDispatch._handle_shutdown
GCodeDispatch.cmd_ECHO
GCodeDispatch.cmd_FIRMWARE_RESTART
GCodeDispatch.cmd_HELP
GCodeDispatch.cmd_M110
GCodeDispatch.cmd_M112
GCodeDispatch.cmd_M115
GCodeDispatch.cmd_RESTART
GCodeDispatch.cmd_STATUS
GCodeIO._handle_ready
GCodeIO._handle_shutdown
Printer._read_config
ReactorCallback.invoke  (seeded)
add_early_printer_objects  (seeded)
add_printer_objects  (seeded)
load_config  (seeded)
load_config_prefix  (seeded)
```

#### kLabelsMcu (10 texts)

```
ClockSync._get_clock_event
MCU.__init__
MCU._connect
MCU._disconnect
MCU._firmware_restart
MCU._mcu_identify  (seeded)
MCU._ready
MCU._shutdown
MCU_trsync._shutdown
SecondarySync._get_clock_event
```

#### kLabelsMotion (93 texts)

```
BedMesh.__init__
BedMesh.cmd_BED_MESH_CLEAR
BedMesh.cmd_BED_MESH_MAP
BedMesh.cmd_BED_MESH_OFFSET
BedMesh.cmd_BED_MESH_OUTPUT
BedMesh.handle_connect
BedMeshCalibrate.cmd_BED_MESH_CALIBRATE
CartKinematics._motor_off
ExcludeObject.__init__
ExcludeObject._handle_connect
ExcludeObject._reset_file
ExcludeObject.cmd_EXCLUDE_OBJECT
ExcludeObject.cmd_EXCLUDE_OBJECT_DEFINE
ExcludeObject.cmd_EXCLUDE_OBJECT_END
ExcludeObject.cmd_EXCLUDE_OBJECT_START
ExtruderStepper._handle_connect
FirmwareRetraction.cmd_G10
FirmwareRetraction.cmd_G11
FirmwareRetraction.cmd_GET_RETRACTION
FirmwareRetraction.cmd_SET_RETRACTION
ForceMove.cmd_FORCE_MOVE
ForceMove.cmd_SET_KINEMATIC_POSITION
ForceMove.cmd_STEPPER_BUZZ
GCodeMove._handle_activate_extruder
GCodeMove._handle_home_rails_end
GCodeMove._handle_ready
GCodeMove._handle_shutdown
GCodeMove.cmd_G1
GCodeMove.cmd_G20
GCodeMove.cmd_G21
GCodeMove.cmd_G90
GCodeMove.cmd_G91
GCodeMove.cmd_G92
GCodeMove.cmd_GET_POSITION
GCodeMove.cmd_M114
GCodeMove.cmd_M220
GCodeMove.cmd_M221
GCodeMove.cmd_M82
GCodeMove.cmd_M83
GCodeMove.cmd_RESTORE_GCODE_STATE
GCodeMove.cmd_SAVE_GCODE_STATE
GCodeMove.cmd_SET_GCODE_OFFSET
GCodeMove.reset_last_position
HomingViaProbeHelper._handle_command_error
HomingViaProbeHelper._handle_home_rails_begin
HomingViaProbeHelper._handle_home_rails_end
HomingViaProbeHelper._handle_homing_move_begin
HomingViaProbeHelper._handle_homing_move_end
HomingViaProbeHelper._handle_mcu_identify
IdleTimeout.__init__
IdleTimeout.cmd_SET_IDLE_TIMEOUT
IdleTimeout.handle_ready
IdleTimeout.handle_sync_print_time
IdleTimeout.timeout_handler
InputShaper.cmd_SET_INPUT_SHAPER
InputShaper.connect
MCU_stepper._query_mcu_position
ManualProbe.__init__
ManualProbe.cmd_MANUAL_PROBE
ManualProbe.cmd_Z_ENDSTOP_CALIBRATE
ManualProbe.cmd_Z_OFFSET_APPLY_ENDSTOP
PrinterExtruder.__init__
PrinterExtruder.cmd_M104
PrinterExtruder.cmd_M109
PrinterHoming.cmd_G28
PrinterMotionReport._connect
PrinterMotionReport._shutdown
PrinterRail.add_extra_stepper
PrinterSkew._handle_connect
PrinterSkew.cmd_CALC_MEASURED_SKEW
PrinterSkew.cmd_GET_CURRENT_SKEW
PrinterSkew.cmd_SET_SKEW
PrinterSkew.cmd_SKEW_PROFILE
PrinterStepper
PrinterStepperEnable._handle_request_restart
PrinterStepperEnable.cmd_M18
PrinterStepperEnable.cmd_SET_STEPPER_ENABLE
ProbeCommandHelper.cmd_PROBE
ProbeCommandHelper.cmd_PROBE_ACCURACY
ProbeCommandHelper.cmd_PROBE_CALIBRATE
ProbeCommandHelper.cmd_QUERY_PROBE
ProbeCommandHelper.cmd_Z_OFFSET_APPLY_PROBE
ProbeEndstopWrapper.__init__
ProbeSessionHelper._handle_command_error
ProfileManager.cmd_BED_MESH_PROFILE
QueryEndstops.cmd_QUERY_ENDSTOPS
ToolHead.__init__  (seeded)
ToolHead._flush_handler
ToolHead._handle_shutdown
ToolHead.cmd_G4
ToolHead.cmd_M204
ToolHead.cmd_M400
ToolHead.cmd_SET_VELOCITY_LIMIT
```

#### kLabelsIo (39 texts)

```
ControllerFan.__init__
ControllerFan.callback
ControllerFan.handle_connect
ControllerFan.handle_ready
DisplayGroup.__init__
DisplayTemplate.__init__
Fan._handle_request_restart
GCodeRequestQueue._handle_connect
Heater.__init__
Heater._handle_shutdown
HeaterCheck.handle_connect
HeaterCheck.handle_shutdown
HelperTemperatureDiagnostics.__init__
PIDCalibrate.cmd_PID_CALIBRATE
PrinterFan.cmd_M106
PrinterFan.cmd_M107
PrinterHeaterBed.__init__
PrinterHeaterBed.cmd_M140
PrinterHeaterBed.cmd_M190
PrinterHeaterFan.__init__
PrinterHeaterFan.callback
PrinterHeaterFan.handle_ready
PrinterHeaters._handle_ready
PrinterHeaters.cmd_M105
PrinterHeaters.cmd_TEMPERATURE_WAIT
PrinterHeaters.cmd_TURN_OFF_HEATERS
PrinterHeaters.load_config  (seeded)
PrinterHeaters.turn_off_all_heaters
PrinterSensorGeneric.__init__
PrinterTemplateEvaluator.__init__
QueryADC.cmd_QUERY_ADC
TMCCommandHelper.__init__
TMCCommandHelper._handle_connect
TMCCommandHelper._handle_mcu_identify
TMCCommandHelper._handle_sync_mcu_pos
Temperature_HOST.__init__
lookup_display_templates
lookup_template_eval
lookup_tmc_uart_mutex
```

#### kLabelsMisc (72 texts)

```
DelayedGcode.__init__
DelayedGcode._gcode_timer_event
DelayedGcode._handle_ready
DisplayStatus.cmd_M117
DisplayStatus.cmd_M73
DisplayStatus.cmd_SET_DISPLAY_TEXT
GCodeMacro.__init__
GCodeMacro.cmd  (seeded)
GCodeMacro.handle_connect
HostResponder.cmd_M118
HostResponder.cmd_RESPOND
ImmutablePrinterConfigStatusWrapper._handle_connect
NamedOffsetManager._handle_connect
NamedOffsetManager._handle_motor_off
NamedOffsetManager.cmd_GET_NAMED_OFFSETS
NamedOffsetManager.cmd_GET_POSITION
NamedOffsetManager.cmd_RESET_NAMED_OFFSET
NamedOffsetManager.cmd_RESTORE_GCODE_STATE
NamedOffsetManager.cmd_SAVE_GCODE_STATE
NamedOffsetManager.cmd_SET_NAMED_OFFSET
PauseResume.cmd_CANCEL_PRINT
PauseResume.cmd_CLEAR_PAUSE
PauseResume.cmd_PAUSE
PauseResume.cmd_RESUME
PauseResume.handle_connect
PrintStats.__init__
PrintStats.cmd_SET_PRINT_STATS_INFO
PrinterMCUError._handle_notify_mcu_error
PrinterMCUError._handle_notify_mcu_shutdown
PrinterStats.generate_stats
PrinterStats.handle_ready
PrinterSysStats._disconnect
RatOS._connect
RatOS._handle_shutdown
RatOS.cmd_ALLOW_UNKNOWN_GCODE_GENERATOR
RatOS.cmd_BEACON_CHECK_DIRECTIONAL_REPEATABILITY
RatOS.cmd_BEACON_PROBE_CLEAN
RatOS.cmd_BYPASS_GCODE_PROCESSING
RatOS.cmd_CACHE_IS_GRAPH_FILES
RatOS.cmd_CAMERA_SNAPSHOT
RatOS.cmd_CHECK_BED_MESH_PROFILE_EXISTS
RatOS.cmd_CONSOLE_ECHO
RatOS.cmd_DEBUG_ECHO_STACK_TRACE
RatOS.cmd_HELLO_RATOS
RatOS.cmd_MOVE_TO_SAFE_Z_HOME
RatOS.cmd_PROCESS_GCODE_FILE
RatOS.cmd_RAISE_ERROR
RatOS.cmd_RATOS_LOG
RatOS.cmd_SET_ZERO_REFERENCE_POSITION
RatOS.cmd_SHOW_IS_GRAPH_FILES
RatOS.cmd_SYNC_GCODE_POSITION
RatOS.cmd_TRY
RatOSHoming.__init__
RatOSHoming.cmd_G28
ResonanceGenerator.cmd_GENERATE_RESONANCES
ResonanceGenerator.cmd_OSCILLATE
SaveVariables.cmd_SAVE_VARIABLE
ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE
TuningTower.__init__
TuningTower.cmd_TUNING_TOWER
VirtualSD.__init__
VirtualSD.cmd_M20
VirtualSD.cmd_M21
VirtualSD.cmd_M23
VirtualSD.cmd_M24
VirtualSD.cmd_M25
VirtualSD.cmd_M26
VirtualSD.cmd_M27
VirtualSD.cmd_SDCARD_PRINT_FILE
VirtualSD.cmd_SDCARD_RESET_FILE
VirtualSD.cmd_error
VirtualSD.handle_shutdown
```

## Reactor suite total

The unfiltered `kc_p2_tests` total on the base tree (T0.13 Step 4; the run of job `s2-p3-base-t13-all2` on `jogewindows`, repeated plain and with ASan and UBSan by G3 stage 5, `san jogewindows unit 67 passed`):

```
67 passed, 0 failed, 0 skipped
```

That is the 61 tests of plan 1 plus four poller tests and two feed tests of T0.13 (the extra assertions for a POLLHUP beside unread data sit inside `poller_virtual_hup_at_eof_without_in_flag`, so the count did not move). Core's task C.15 compares the total of the merged tree against this line: a lower number is a lost test, a higher one a test that core added to the reactor suite and must account for.

## Decisions for the owner

Six questions that the plan could not decide; none blocks the merge of the base.

1. `jogelab-build.sbatch`, lines 78 and 79, copy `host/` into the node-local build directory with `cp -r` and never delete, so a file that was removed or renamed under `host/` stays in the copy of every reused job name (a removed `test_*.cpp` would still be globbed, built and run). Should the script `rsync -a --delete` into `$W/src` (or `rm -rf "$W/src"` first)? This stays a question: the owner was asked on 2026-12-06 and has not answered, the file is the owner's and outside the guard's paths, and it was left as it is. Until then the job-name hash of T0.9 protects the kc jobs only (a changed file list is a new job name, a full build, and the old source copy is reaped after 24 hours); a job of another family that reuses a name is not protected.
2. `jogelab-shard.sh` runs one `python3 -c` on the laptop (GM15). Should the plan state this exception in P1C 5.4, or should the script switch to `printf %q` as `jogelab-py.sh` does?
3. Should the old-suite baselines of the spec and the wording "no Python on the laptop" of P1C 5.4 be revised to match what plan 2 found (the floors of `## Floors`, and the one exception of item 2)?
4. Is any download approved? None is pending: no step of plan 2 fetches anything, and a step that would is marked "Download: needs the owner's yes".
5. When, and from which account, is the repository published (the publish pass of the as-built index)? Nothing in plan 2 pushes; the commits are local on the track branches.
6. May `run1.prev.20261206` (and any `run1.prev.<date>-<n>` variant) on the cluster and the two NAS tars, `kc-g0-run1-20261203.tar.gz` and `kc-g0-run1-20261206.tar.gz`, be deleted? They stay until the owner decides.

Left for the owner, not a question: the cluster scratch directory `kc/work/s2-fr-vp` (21 MB, T0.13) was not removed because the controller's delete was refused by the permission layer; the owner can remove it.

## Base gate

The merge gate of contract 2.1, row "base" (T0.14 Step 4), run one command at a time with `GATE_PREFIX=s2-p3-base-` on the clean committed tree `7dc9d7e176f18c8b1274e5891e38ef1cf75c746b` (the carry-over commit `bd91391` and the note of the previous step on top of `0040bc1`). No run printed a `[FAIL` result line and none printed a partial note of a track that has not merged: G4's stages 1 to 9 are not run at the base (they print `[FAIL: stage not implemented]` if asked) and the gate track implements them from HO-G.

| | Command | Last line |
|---|---|---|
| (a) | `KG G0 --track p3` | `GATE G0: PASS` (all ten stages, the 32 re-keyed references: `inputs manifest: ok (450 keys checked, 0 unchecked)`, `inputs refs.sha256 holds 32 scenario keys`, `virtual throughput: 64 runs in 334 s at jobs=4`, `real w1 accepted`, `manifest update byte-identical`, `paths clean tree`) |
| (b) | `KG G1 --track p3 --only 5,8,9` | `gate: stages 5,8,9 done (partial run, no verdict)` |
| (c) | `KG G2 --track p3 --only 1,2,6,7` | `gate: stages 1,2,6,7 done (partial run, no verdict)` |
| (d) | `KG G3 --track p3 --only 1,2,4,5,7,8` | `gate: stages 1,2,4,5,7,8 done (partial run, no verdict)`; stage 4 carries the two review carry-overs: `g3 vpoll 300 sequences equal [ok]`, `g3 vpoll features: empty 128 modify_after_eof 25 null_eof 56 hup_without_in 20 [ok]`; the reactor suite ends `67 passed, 0 failed, 0 skipped` on `jogewindows`, `jogelab-vm` and `macstudio`, and in the sanitizer stage on `jogewindows` and `macstudio` |
| (e) | `KG GCH --track p3 --only 2,7,8` | `gate: stages 2,7,8 done (partial run, no verdict)` |
| (f) | `bash host/tools/kc_gate/test_gate.sh` | `gate tests: ok (100 checks)` |
| (g) | `KG all --track p3 --dry-run` | 6 lines `=== gate `, 53 lines `=== stage `, last line `gate: dry run, nothing executed` (the six occurrences of the text `[FAIL` in its output are inside the printed run strings of the `old` stage, which name their own failure texts; no result line) |
| (h) | `KG G4 --track p3 --branch --only 10,11` | `gate: stages 10,11 done (partial run, no verdict)` (`paths head` names `7dc9d7e176f18c8b1274e5891e38ef1cf75c746b`; `old ctest total 9`, ph_tests 35839, gcode_rt_diff 106, cfg_tests 34169, all at their floors with 0 failures) |
| (i) | `bash host/tools/kc_check_paths.sh` | `kc_check_paths: ok (10 checks, 1 stubs)` |
| (j) | `JW JT --name s2-p3-base-t14-unit --target kc_p3_tests --run './kc_p3_tests; ./kc_p3_tests --list'` | `4 passed, 0 failed, 0 skipped`, then the list of exactly four names: `core_additive_read_macro_spec_equals_macro_specs`, `core_additive_take_connect_handlers_moves_and_clears`, `core_additive_registry_listener_ops`, `core_skeleton_links` |

Verdict: the base gate passes. The controller merges `s3-base` into `stage2-core` (HO-0). This note's own commit is docs-only, so only the shared stage `paths` was run again after it (`KG G0 --track p3 --only 9`: `paths ... [ok]` with `paths head` naming the commit of this note).
