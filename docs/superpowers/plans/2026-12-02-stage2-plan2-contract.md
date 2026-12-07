# Stage 2 Plan 2 interface contract (base with Task 0, core, mcu, motion, io, misc, gate), as amended after the plan authors

Written 2026-12-05 for the authors and implementers of plan 2: spec phase P3 (the config phase, gate G4), Task 0 (the verification-stack upkeep of plan 1's final review) and the owner thermistor pairs. The plan files are `docs/superpowers/plans/2026-12-02-stage2-plan2-<track>.md` (C19: the guard's allowed-path regex accepts only the prefix `2026-12-02-stage2-`). This file is `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/plans/2026-12-02-stage2-plan2-contract.md`; the controller commits it on `stage2-core` before any worktree is created. Plan tasks cite its sections ("contract §4.3") instead of restating them. The last section, "Changes after the plan authors", amends the sections it names and wins over the older text.

Sources. `SPEC` = `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/specs/2026-12-02-stage2-klippy-core-design.md` (the authority). `P1C` = `docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md` with its 95 amendments (they stay binding wherever this file does not amend them). `ASB` = `docs/dev/kc-as-built.md` and its four notes `kc-as-built-p0.md`, `-p1.md`, `-p2.md`, `-p10.md` (the frozen interfaces: "Frozen interfaces plan 2 is written against"). `CR` = `/home/joseph/klipper-esp32-full/stage2-groundwork/stage2-plan2-inputs/controller-rulings.md` (uncommitted) (C1-C20, binding, restated in §1). `F1` to `F5` = the fact sheets in `/home/joseph/klipper-esp32-full/stage2-groundwork/stage2-plan2-inputs/` (`F1-klippy-config.md`, `F2a-modules-motion.md`, `F2b-modules-thermal-io.md`, `F2c-ratos-misc-stubs.md`, `F3-repo-surface.md`, `F4-asbuilt-harness-tasks0.md`, `F5-gaps.md`, with their `*-evidence/` folders); they are not committed; `F2a 4.8` = section 4.8 of F2a. Path shorthands: `W` = `/home/joseph/klipper-esp32-full/wt-stage2` (branch `stage2-core`, HEAD `372ceb8`, clean, guard base `host/tools/kc_base_commit` = `fb5598c915cec2201e7def9e8326fbfbd927e60f`), `H` = `W/host`, `K/` = `/home/joseph/klipper-esp32-full/stage2-groundwork/klipper-src/klippy/` (Rat-OS/klipper 2817b348), `R/` = the RatOS Python extras `/home/joseph/klipper-esp32-full/stage2-groundwork/configurator/src/configuration/klippy/` (cited by line only). `[c00]`, `[m01]` = the frozen references `/shared/home/hpc/ratos-esp/kc/work/kc-g0/run1/<id>/` (read-only). "UNVERIFIED" = not checked; each such item names how the implementing task verifies it. Nothing in this file was built or run: every name below is a decision, every number a fact with a source. "contract choice" = the facts leave a choice; its reason follows. E row numbers quoted in this file (`E rows 0 and 14`, `E rows 1-13`, `E row 14`, `E rows 16 and 26`, `E rows 18-19`) are the numbers of the c00 tape as measured BEFORE T0.6 ("old numbering"): T0.6 inserts `add_object`, `load_hit` and `invoke` rows and moves every index. They only identify a row; a test or a review pins a row sequence by `(ev, name or owner)`, never by an absolute index.

Rules for implementers of plan 2 (P1C's four rules stay; these are added or sharpened):

1. Every name, path, signature, field, exit code and output line in this file is binding. A task that must change one stops and reports it to the controller; only the controller edits this file and tells every track that consumes the name. A task never works around a contract name locally.
2. No two tracks own the same file (§3). A track never edits a file another track owns; it asks the controller. A file the base task creates for a later owner (a header skeleton, an empty array, `g4.sh`) passes to that owner when the base branch merges.
3. No download is planned. Any download needs the owner's yes, named in the plan task as **Download: needs the owner's yes before running.**
4. Marker words. Committed files outside `docs/` must not contain `gcode_macro RatOS`, `RATOS_` or `PRIME_BLOB` (guard check e, now over 16 paths, §9 T0.2). Help and description strings of ported Klipper and RatOS Python modules are ported verbatim (C14); a string that contains a marker word is written as adjacent literals (`"RATOS" "_"`), and a test or comment refers to a macro as "the init macro", never by its name. Section and command names of the owner chain may be tested only by their lower-case Klipper module names (`ratos_homing`, `idle_timeout`).
5. Cluster only (the owner's standing rule, repeated in every implementer prompt): no Python, compiler, test executable or generator runs on the laptop, not even a bare `python3`; the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `sed`, `grep` and `awk` text filters. Every compile, test and batch job runs on the jogelab cluster over every capable node (P1C §6.3 node table): C++ through `host/tools/jogelab-test.sh` (the gates use `kc_jt`), Python and Klipper through `host/tools/kc_ref/kc_noble.sh` or `/home/joseph/klipper-esp32-full/tools/jogelab-py.sh`. Job names `s2-p3-<track>-<what>` (§2).
6. Words that guard checks g and h reject in `host/include/ph/kc` and `host/src/kc`, comments and identifiers included (ASB; F3 7.2): `float`, `long double`, `pow(`, `exp(`, `log(` (outside `host/src/kc/pynum/`), `time(` (not `set_time(`, `print_time(`), `std::chrono`, `clock_gettime`, `sleep`, `usleep`, `condition_variable`, `pthread_create`, `std::thread`, `this_thread`, `switch_to(`, `thread_local`, `std::rand`, and `unordered_` in a file named `chan_m.cpp`; check h also rejects, outside `host/src/kc/rt/`, a line that holds `catch (...)` unless it is a comment-only line or also holds the text `kc: rethrows FiberKilled` (§9 T0.2). A text that must hold such a word is built from adjacent literals (`"flo" "at"`); a header comment never quotes a guard word, and the base runs the rule-6 patterns over every header text it lands (T0.10a). Method names: `getfloat`, `as_real`, `PyVal::real` are fine; never a function named `log`, `exp` or `pow`.
7. Privacy (P1C R15): no task opens a file body under `firmware/`, `wifi_secrets.h` or the klipper-esp32 backup tree; no document and no committed file holds the home Wi-Fi name, a LAN address, an e-mail address or a personal name other than "the owner". No RatOS macro body is quoted anywhere; option, section, command and class names are quoted where an interface needs them.
8. The references, tapes, goldens, `skr2_dict.h`, the fact sheets and their evidence stay uncommitted (guard check e); only hashes enter git (`refs.sha256`).
9. After a file under `host/` is deleted or renamed, every job uses a new name until Task 0's I4 (§9 T0.9) makes the name carry a hash of the file list.
10. A gate verdict is taken on a clean committed tree (ASB). Each track worktree runs its gates with `GATE_PREFIX=s2-p3-<track>-`; `--track p3` (default prefix `s2-p3-`) is for G4 runs on a track branch; the merged tree uses `--track m` (prefix `s2-m-`) as in plan 1.

---

## 1. Decisions that shape everything else

C1 to C20 are the controller's rulings of 2026-12-05 (`CR`), restated as contract decisions; D21 onwards are this file's own (the facts leave a choice; each has its reason). "Cost if wrong" of a ruling is in `CR`.

| # | Decision | Where | Reason and source |
|---|---|---|---|
| D1 | **G4 compares the config phase of each scenario**: everything Klipper does from process start to the end of the `klippy:ready` handler invocations. Per scenario: (a) channel M class C (every `config_*` line, `allocate_oids`, `finalize_config` with its CRC, the init lines) and channel M2 in full; (b) `settings.jsonl`; (c) `objects.jsonl`; (d) channel E up to and including the `config_end` marker row; (e) the K rows before the marker; (f) `startable()` true. Nothing after the first timer callback or G-code line. | §5.5, §8 | C1 (R1). The boot timers, macro runs and the EOF tail are P4/P8 content, compared by G5-G10. |
| D2 | **Constructor scope.** Plan 2 builds every object Klipper's config phase creates for the owner chain and for `bare1.kcfg`, in Klipper's order, including what `ToolHead` builds (rails, steppers, endstops, trsyncs, extruder, kinematics, default modules). Every constructor is complete: all config reads in order, all `load_object` calls, all handler and command registrations with Klipper's label, all oids and config commands. Handler bodies inside the cut (identify, connect, ready) are real; every method that runs after the cut is a shell that throws `NotPortedError("<Class.method>: plan <n>")`, n = 3 (P4-P6 content), 4 (P7-P9), 5 (query commands, restarts, live twins). | §4.1, §6 | C2 (R2); plan numbers from the roadmap. |
| D3 | **One explicit factory table, no static self-registration.** `FactoryTable` (`ph/kc/module.h`) is filled by five functions, one per track file (`register_core_factories`, `register_mcu_factories`, `register_motion_factories`, `register_io_factories`, `register_misc_factories`), which `host/src/kc/printer/factories.cpp` calls in that order. | §4.3 | C3 (R3); the `reg2` probe: a registrar in a static library registers 0 factories (F5 C9). Five arrays keep "no two tracks edit one file" (SPEC 5.10). |
| D4 | **ph_cfg and ph_gcode_rt: strictly additive.** Adopted: A1 (per-section macro readers), A2 (take the connect and ready handlers one section at a time, so every `gcode_macro` rename keeps its Klipper slot; the core registers the bus handler BEFORE it calls the library, so the E rows come in Klipper's order, §4.16), A7 (a registry listener for the E command rows). Not adopted in plan 2: A3, A4, A5, A6, A8 (§4.16 gives each its reason). The six edited files are listed in `host/tools/kc_path_exceptions.txt`, which Task 0 creates with guard self-test cases; the base lands the edits. | §4.16, §9 T0.2 | C4 (R4); F3 5, 7. The c00 E tape disproves SPEC 5.5's single `connect()` (F3 0.3). |
| D5 | **Two new reference artifacts and C++ writers.** `settings.jsonl` and `objects.jsonl` are written by `kc_ref` and by `kc_run` with byte-identical formats; E gains `load_hit`, `add_object`, `invoke` and `config_end` rows; K, E, settings and objects have C++ writers in `host/src/kc/chan/`, byte-compatible with `hooks.py`; Klipper's labels come from the label table (one label per registration site). | §4.4, §4.13, §5 | C5 (R5). A writer mismatch fails G4 loudly. |
| D6 | **C1-C4 = the measured feasible set**, not the spec's list (an autosave block cannot change steps, microsteps or endstop pins: Klipper strips fields the regular config defines). c01 `[stepper_x] step_pulse_duration`, c02 `[heater_bed] pwm_cycle_time`, c03 `[fan] hardware_pwm` and `cycle_time`, c04 a new `[output_pin kc_extra]` section. Generated on the cluster, never committed. | §5.8, §8 | C6 (R6); F5 C6 variants a to d. |
| D7 | **Task 0 first and alone**: I1 (three-valued run1 probe), then ONE re-key covering every change of a keyed file, then I3, I4, I5, I7, F12 and the owner-decisions paragraph. | §9 | C7 (R7). |
| D8 | **Dictionary first**: `Dictionary` gains string constants, enumerations with the absent-versus-`?value` distinction and numeric constants, and a run loads two dictionaries (skr2 and linux). It is the first task of the `mcu` track; the base skeleton lands the five declarations with throwing stubs so that `io` (`adxl345`) compiles against them from day one (§3.1). | §4.12 | C8 (R8); PR7; F1 0.11, F5 C7. |
| D9 | **Start-up inside the Reactor**: the `_connect` body runs as a Reactor callback at NOW, as Klipper's does. | §4.11 | C9 (R9); the two `ReactorCallback.invoke` timer rows (rows 0 and 14 of the old c00 tape). |
| D10 | G4 also checks `bare1.kcfg` (the 20 m-scenarios) and the config-phase cut of all 32 references (28 plus c01-c04). | §8 | C10 (R10); F5 C3. |
| D11 | **One `ph::kc` exception hierarchy** with Klipper's class split and exact texts; ph_cfg's and ph_gcode_rt's error types are caught at the boundary and rethrown as the kc class with the library's text; Klipper's first-error semantics (`check_unused` reports the first problem, section lower-cased). | §4.1, §4.8 | C11 (R11). |
| D12 | **`HostEnv`** is the one interface for everything a constructor touches outside the config (the save_variables file through the `Vfs`, `HOME`, `/proc/meminfo`, the host temperature file). `kc_run` supplies `FixedHostEnv` with `HOME=/home/pi`. | §4.7 | C12 (R12). |
| D13 | **`[temperature_sensor raspberry_pi]` is a stub** that reproduces its config-phase entries (4 settings entries, 2 registry objects, `available_sensors`) with no sensor. | §6.4 | C13 (R13); F2c 0.6. |
| D14 | Help and description strings of ported modules are ported verbatim; the marker-word rule is unchanged. | rule 4 | C14 (R14). |
| D15 | **G4 shape**: gate id `G4` after `G3` in the table; track `p3`, job prefix `s2-p3-`; `kc_run` jobs run on nodes that see `/shared`; the old stage repeats; G4's units run under ASan/UBSan. | §8 | C15 (R15). |
| D16 | **Values**: `ph::kc::PyVal` is `ph::cfg::PyVal` (kinds None, Bool, Int, Float, Str, Tuple) with helpers that never trust an unused payload field; the bridge to `jinja::value` is declared in `ph/kc/pyval_bridge.h` and defined in plan 4. | §4.2 | C16 (R16); F3 0.13. |
| D17 | `check_unused` uses the registry's names exactly as registered; `startable()` follows the core module table (Implemented, Stub, Out). | §4.6, §4.11 | C17 (R17). |
| D18 | Tape T and the rpi MCU's tape rows are not part of G4; `webhooks`, `statistics` and `motion_report` are shells that record registrations and status keys only. | §6, §8 | C18 (R18, R20). |
| D19 | Plan file names start `2026-12-02-stage2-plan2-`. | §2.1 | C19 (R19). |
| D20 | Plan 2 runs tracks in parallel after a base task, as plan 1; the contract fixes every interface between them. | §2 | C20. |
| D21 | **Seven tracks**: `base` (Task 0 incl. the harness Python side of C5/C6, the single re-key and the shared skeleton), `core`, `mcu`, `motion`, `io`, `misc`, `gate`. C20's "harness" is the second half of the base track: its edits of keyed files must precede the re-key and the re-key must precede every other merge (C7), so there is nothing to gain from a parallel worktree; it keeps its own plan file. C20's "core infrastructure" is two tracks: the McuModel family is the largest P3 unit (SPEC 5.2: about 1,100 lines) and every oid constructor waits for it. | §2 | C7, C20; balance of the critical path. |
| D22 | **Constructor tracks follow the fact sheets**: `motion` = F2a, `io` = F2b, `misc` = F2c. Overlaps: `idle_timeout`, `input_shaper`, `firmware_retraction`, `manual_probe`, `exclude_object`, `skew_correction`, `bed_mesh` go to `motion`; `ratos_homing`, `named_offsets`, `statistics` with `system_stats`, `tuning_tower`, `screws_tilt_adjust` and `resonance_generator` (stubs) go to `misc`; `temperature_host` and the `raspberry_pi` sensor go to `io`; `board_pins` goes to `core`. | §6 | the sheet is what each author reads; the split is by toolhead coupling (motion) and by RatOS and print path (misc). |
| D23 | **The base lands the skeleton**: every header of §4 as declarations, the abstract-class headers of the cross-track interfaces (§4.17), the five factory functions as empty bodies, the five label arrays, the per-track CMake fragments, `kc_p3_tests` with one test. Tracks implement behind the headers and compile against the same text from day one. | §3, §4 | independent authors; P1C D1 (T0 owns the shared files). |
| D24 | **The factory table is injected**: `Printer` takes a `const FactoryTable&`; `kc_run` passes `full_factory_table()`, unit tests pass a table of their own rows plus the core's. A track's tests never need another track's units. | §4.3, §4.11 | tracks stay independent; no global state. |
| D25 | **Settings artifact order**: lines in the grouped order of `configfile.settings` (sections at first access, options at first access inside the section), each with its flat first-access index `acc` and an in-file flag; the type tag set is `none bool int float str tuple` (`tuple` added: 16 values of c00 are tuples). | §5.2 | C5 says "Klipper's `configfile.settings` order" with a first-access index; F1 3.3, F4 A3 (243 flat runs against 233 sections), F2c 0.12. |
| D26 | **E additions**: `load_hit` (a `load_object` of an object already in `printer.objects`), `add_object` (each `Printer.add_object` call), `invoke` (one row before each handler call of `klippy:mcu_identify`, `klippy:connect`, `klippy:ready`), `config_end` (the marker, with the count `k` of K rows written so far). | §5.3 | C5 and C1(d); F4 A2 lists what E lacks; the marker must carry the K cut because K has no phase column. |
| D27 | **Channel keys `cfg` and `obj`** (settings, objects) are written whenever `e` is recorded; the 28 scenario files keep their `channels` lists and their hashes; because the lists do not name them, G0's `chans()` appends them whenever `e` is listed, so that runs 2 and 3 are compared with run 1 on the two new artifacts too (T0.5, G7). | §5.4 | smaller single re-key (F4 B8). |
| D28 | **`kc_cmp`**: channels `cfg` and `obj`, `compare --cut config`, subcommand `labels`, neg-suite 36 -> 42 mutations. | §5.5 | C1, C5; F4 A5 lists the places a channel touches. |
| D29 | **`kc_run` and the job shape**: `kc_ref.py --pi-only` builds the private home with the autosave block (one function shared by both sides); `kc_run` runs natively on a node that sees `/shared`; `kc_cmp` runs in noble. | §4.14, §8 | F5 C12 (`g2.sh` pattern: the Alpine node has no `/shared`). |
| D30 | **Command-queue ordinals are per sink**; `q` of M2 is 0 in `kc_run` output where the reference has 1; `kc_cmp` never compares `q` values (partition check only). | §4.12 | F1 0.10, Q3; ASB. |
| D31 | **Display templates are not compiled** (`display_template` holds names and counts, `template_evaluator` is an empty object, no Jinja), but the `output_pin` unit performs every `load_object` and `add_object` call of the Python machinery, in Klipper's order, so that E and `objects.jsonl` match: ten E rows, namely `load_object gcode_macro` (the one real load, `by` `DisplayTemplate.__init__`), three `load_hit gcode_macro` (`DisplayTemplate.__init__`: the other three of the four default `display_template` sections), three `load_hit gcode_macro` (`DisplayGroup.__init__`: the three default groups), `add_object display_template` (`by` `lookup_display_templates`), `load_hit gcode_macro` (`PrinterTemplateEvaluator.__init__`), `add_object template_evaluator` (`by` `lookup_template_eval`); class labels `PrinterDisplayTemplate` and `PrinterTemplateEvaluator`. The fact sheets list only the real load (F2b 3.10); the seven hits are new rows (`K/extras/display/display.py:41, 71`, `output_pin.py:96`). | §6.3 | F2b Q4; no settings effect; D26. |
| D32 | **`Printer::run` ends at the marker** (it calls `Reactor::end()` after the `config_end` row); the epilogue (`klippy:disconnect`, `firmware_restart`) is plan 4. | §4.11 | the cut; A4 not needed. |
| D33 | **`startable()`** = `LoadReport::startable()` after the waivers AND every present section kind has a table row whose status is not Out; the waiver reason is `ported in ph_kc: <unit>`. Rows with both factory functions null are the kinds that Klipper builds elsewhere and that have no `extras/` module: `printer`, `mcu` (built by the early hook `mcu`; `[mcu]` and `[mcu <name>]` are `load_hit` rows), `stepper_x`, `stepper_y`, `stepper_z` and `extruder` (built by `ToolHead`): `load_object` answers None, as `klippy.py:99-104` does. Kinds of the same sort that no plan-2 config holds (`extruder1` and up, `stepper_x1` and the like: `ToolHead` builds them and `extras/` has no module for them) get no row, so a config that has one is not startable (Q5). | §4.11, §6.1, §6.2 | C17; F3 0.14, Q11, Q12. |
| D34 | **RatOS tree through `DirBackend`** (a symlinked directory, as `kc_ref` lays it out), not through the `ratos.rpk` pack. | §4.7 | F3 Q5: no production `PackReader` exists; same bytes. |
| D35 | **Timers and callbacks only through `Printer::register_timer`, `unregister_timer`, `update_timer`, `register_callback`**; the Reactor stays unchanged. The `ReactorCallback.invoke` rows (E rows 0 and 14, old numbering) are written by `Printer::register_callback`. | §4.11 | `Reactor` has no observer or owner label (F4 A8); P2 is frozen. |
| D36 | **One test executable `kc_p3_tests`** over `host/test/kc/p3/test_<track>_<unit>.cpp`; test names `<track>_<unit>_<behaviour>` with the track token `core mcu motion io misc`; `base` tests use `core_`. The registry's filter is a substring match (`strstr`, `host/test/kc/main.cpp`), so a name holds a track token only at position 0 (§3.9). | §3.9, §8 | P1C 2.3; one gate stage with five groups, a name check from `--list` and a sum check. |
| D37 | **Task 0 scope**: C7's list plus the minors that touch the same files or keyed files (GM5-GM8, GM10-GM12, GM16, PH3, PH4, PH8, DH9, the `FiberKilled` guard check). The other minors (GM9, GM14, PN3, PN6, PN8, PR4, PR5, PR9, PV9, PC2-PC13) move to plan 3's Task 0 (list in §9.1). | §9 | cost and risk: they change plan 1 gate scripts that plan 2 does not otherwise need. |
| D38 | **`KC_CORPUS_N` is one literal in `lib.sh`** (32; with `KC_REF_TEST_FILES_N` = 12 and `KC_NEG_N` = 42 it is set in T0.5, BEFORE the re-key, because the G0 stages that T0.6 runs read all three), checked by `kc_corpus_check` (T0.7: the `scenarios/*.json` keys of `refs.sha256`) and by the id count of `kc_scn.py list` at the two `inputs` stages (G0 stage 1 and G4 stage 1); every other place reads it. | §8.4, §9 T0.5, T0.7 | F12 (F4 B6): a derived count would not protect against a vanished file; G0 stage 3 of T0.6 would fail on a literal 28. |
| D39 | **Old-suite floors** are raised to the counts at 372ceb8: `ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` match 936, `gcode_rt_diff --synthetic` match 106; a `cfg_tests` floor of 34169 is added; `Total Tests: 9` stays and no kc target calls `add_test`. | §9 T0.8 | GM7; F3 8. |
| D40 | **Numerics route**: constructor-time numerics of ported sites go through `pynum` (the thermistor sites through `py_log`, `py_pow`, `py_math_pow`, `py_exp`, `py_sqrt`; `mcu.py:523-525` through `py_int` of `std::ceil`; the extruder's two `**2` sites `kinematics/extruder.py:148-149`, which set recorded defaults, through `py_pow2`; `toolhead.py:616-617`, `junction_deviation`, not recorded, through `py_pow2` and `py_sqrt`); PN4 does not bind plan 2 and PN5 (the recorder's `SITES`) moves to plan 3's Task 0. | §7 | F5 C14; P1C amendments 80, 82. |
| D41 | **Label rule**: a label is the Python `Type.method` of the registered callable (bound method: `type(self).__name__ + "." + name`; plain function: its `__qualname__`; lambda, partial, builtin: `<anon>`; `by` of `load_object` and `add_object`: `Type.method` of the calling frame when it has `self`, else the function's qualname). Constants live in per-track arrays (`labels_<track>.h`); a text that the Python modules of more than one track produce (the module-level `add_printer_objects`, `add_early_printer_objects`, `load_config`, `load_config_prefix`) lives in `labels_core.h` only, and no text is in two arrays (`core_skeleton_links` checks); G4 stage `labels` requires every label of the E rows of the 32 references up to their `config_end` row to be in the table (labels registered after the cut belong to the plan that ports their site). | §4.4, §8 | P1C 4.2 (label rule); F4 open question 3. |
| D42 | **Error texts**: every text of F2a 7.1 and of the constructors' own `config_error`, `pins.error` and `printer.config_error` sites is ported; `ph_cfg` texts are reused. A text that needs a Python repr of a dict or bound methods (`mux command ... already registered (...)`) is ported with the library's value list (known deviation, `known-deviations.md`). `ToolHead`'s wrap is ported too: an error raised while the kinematics are built that is neither a `ConfigError` nor a `PinError` becomes `ConfigError("Error loading kinematics '<name>'")` (`toolhead.py:270-281`, §4.1). | §4.1, §6 | C11; F2b Q14. |
| D43 | **Host effects**: `save_variables` creates and parses its file through `HostEnv::vfs()` (`variables_read`, `FileSink::write_replace`); `statistics` opens `/proc/meminfo` through `HostEnv`; `temperature_host` reads nothing in file mode; `expanduser` uses `HostEnv::home()`; webhooks endpoints are recorded in a map that raises Klipper's duplicate texts. | §4.7, §6 | C12; F2c 0.8. |
| D44 | **Classification**: `kc_run` builds `ph::cfg::Overrides` from the factory table (every Implemented or Stub row is waived with the reason of D33), runs `classify`, and stops with exit 3 and the diagnostics when `!report.loaded()`. | §4.11, §4.14 | spec 5.5 steps 1-2; F3 2.7. |
| D45 | **Old suites and the 2,199-scenario differential**: the full `gcode_rt_diff` over `test/ratos/golden` (936 + 135 + 1,128 = 2,199 scenarios, mismatch 0) was never run at `372ceb8` (F3 8), so it runs TWICE: once on the unedited tree as the baseline (T0.1, a cluster job that needs no edit) and once after the base's additive edits (T0.11); both output lines are recorded in `kc-as-built-p3-base.md` (the exact text is UNVERIFIED until the first run) and must be the same line with mismatch 0; any later amendment of the six additive files repeats the run and records its line in that amendment's note. | §9 T0.1, T0.11 | F3 8; spec 5.5 (the gates stay green at every phase). |

### 1.1 Departures from the spec (the rulings' amendments; the spec stays the authority for everything else)

| # | Spec wording | This contract | Reason |
|---|---|---|---|
| S1 | SPEC 5.8.4, G4: "C0-C4: C class, `allocate_oids count=29`, `finalize_config crc=942140474`, M2 two lines, `settings` equals Klipper's `configfile.settings` (touched options in the same order), object creation order, load-dependency trace, event-handler order, channel K, `startable()` true" | D1: the config-phase cut; `count` and `crc` are c00's values only (c01-c04 and bare1 have their own, SPEC 5.1 P5 says they change with any config change) | C1: K and E extend past the config phase (boot timers, macro runs, the EOF tail) |
| S2 | SPEC 5.8.3: "C1-C4 owner chain plus a generated autosave block changing steps, microsteps, pwm cycle, endstop pins" | D6, §5.8: c01-c04 as measured | an autosave block cannot change an option the files define (F1 3.4; F5 C6 variant h) |
| S3 | SPEC 5.5 (the 15 `rename_existing` bases): "the core calls `connect()` at the handler slot of the first `gcode_macro` section" | D4 (A1, A2): each macro is read and its connect handler registered at its own slot | the c00 E tape: the fifteenth rename (slot 31) follows `named_offsets`' takeovers (slot 19) (F3 0 item 3; F2c 0 item 3) |
| S4 | SPEC 5.10: "each unit registers itself with a one-line `KC_REGISTER_FACTORY(...)`, collected by a CMake glob" | D3: one explicit table in five per-track functions | a registrar inside a static library registers nothing (F5 C9) |
| S5 | SPEC 5.4.2 and 7.2 call 4: `[mcu rpi]` is a bookkeeping model; `[temperature_sensor raspberry_pi]` is "skipped with a warning" | D2 and D13: `[mcu rpi]` is a complete file-mode `McuModel`; the host sensor is a stub that keeps its settings entries and registry objects | the reference E, M2 and `settings` hold their rows (F1 5.7; F2c 0 item 6) |
| S6 | SPEC 5.3.2 VTB 6: `cpu_per_1000_steps` charged per generated step | P1C amendment 90 (inert); Task 0 makes `kc_scn` and `kc_ref` reject a non-zero value; the invariance sweep needs the per-command cost only | the vendored `itersolve_generate_steps` returns no step count (F4 B4) |
| S7 | SPEC 5.8.1, channel E: load order with callers, timers, `send_event` handlers, registered commands, shutdown | §5.3: four more row kinds (`load_hit`, `add_object`, `invoke`, `config_end`) | E lacked `add_object`, hits, handler invocations and a config-phase marker (F4 A2) |
| S8 | SPEC 5.5 step 2: "`startable()` becomes true exactly when no kind is Out" | D33: and every present kind has a table row that is not Out | `classify` does not consult the module table (F3 0 item 14) |
| S9 | SPEC 5.2 module map and 5.6 | §6 adds `motion_report`, `query_adc`, `pid_calibrate`, `tmc_uart`, `template_evaluator`, `display_template`, `error_mcu`, `board_pins` and registers all 18 `ratos` commands (the spec lists ten) | G4's E, settings and objects see every module (F5 R2, F2c 0 item 9) |
| S10 | SPEC 5.11: marker words "in committed files outside docs/" | guard check e scans 16 paths, not 12 (DH9); check h gains the `catch (...)` rule | the rule's wording; PV7 |

---

## 2. Tracks, branches, worktrees, merge order, hand-offs

### 2.1 Tracks

Every worktree is created beside `tools/` (so `W/../tools` resolves, `gate.sh:30`) with `git worktree add -b s3-<track> /home/joseph/klipper-esp32-full/wt-s3-<track> stage2-core` (the base from `stage2-core` at `372ceb8`; every other track from `stage2-core` after the base merge). Commits stay local; nothing is pushed; `ratos-on-esp` is never touched (P1C R3). The controller performs the local merges into `stage2-core` (merge commits, no rebase, so reviewed SHAs stay valid: P1C R10). Tag = the owner letter of §3. Plan files: `docs/superpowers/plans/2026-12-02-stage2-plan2-<name>.md`.

| Track | Tag | Branch | Worktree | Default `GATE_PREFIX` | Plan file(s) | What it owns | Must pass before merge |
|---|---|---|---|---|---|---|---|
| base | B | `s3-base` | `/home/joseph/klipper-esp32-full/wt-s3-base` | `s2-p3-base-` | `-base` (T0.1, T0.2, T0.7-T0.14) and `-harness` (T0.3-T0.6) | Task 0 (§9): run1 probe, guard exceptions, the harness Python side of C5/C6, the single re-key, F12 table, gate-machinery minors, job-name hash, the additive `ph_cfg`/`ph_gcode_rt` edits, T0 safety nets, `VirtualPoller`/`Feed` fixes, the shared skeleton of §3.1 | `kc_gate.sh G0 --track p3` (full, on the re-keyed references), `kc_gate.sh G1 --track p3 --only 5,8,9`, `G2 --only 1,2,6,7`, `G3 --only 1,2,4,5,7,8` (stage 5 runs the sanitizers over the new `VirtualPoller` and `Feed` code), `GCH --only 2,7,8` (the stages that the base's edits and the four new tapes reach; the full runs are the controller's at M.1), `bash host/tools/kc_gate/test_gate.sh`, `kc_gate.sh all --track p3 --dry-run` lists 6 gates with G4's 11 stages, `kc_gate.sh G4 --track p3 --branch --only 10,11` (the two shared stages: `g4.sh` has no other stage until gate milestone A, HO-G), `kc_check_paths.sh` ok, `ninja kc_tests` builds `kc_p3_tests` and `./kc_p3_tests` ends `4 passed, 0 failed, 0 skipped` (`core_skeleton_links` and the three `core_additive_` tests; T0.10 alone shows 1) |
| core | C | `s3-core` | `/home/joseph/klipper-esp32-full/wt-s3-core` | `s2-p3-core-` | `-core` | `Printer`, registry, events, errors, `PyVal`, `HostEnv`, `Config`, `ConfigFileObject`, `ChipRegistry`, `GCodeDispatch`, `GCodeIo` shell, `BoardPins`, the E/K/settings/objects writers, the start sequence, `kc_run`, PV3 reactor edges, the `core` label array | `kc_gate.sh G4 --track p3 --branch` (after HO-G) with stages `inputs`, `build`, `unit` (group `core_`), `pi`, `sanitizers` (unit part), `paths`, `old` all `[ok]`, the others partial |
| mcu | U | `s3-mcu` | `/home/joseph/klipper-esp32-full/wt-s3-mcu` | `s2-p3-mcu-` | `-mcu` | the `Dictionary` amendment (first task, C8), `McuModel`, `ClockFile`, `CommandWrapper`, `QueryCommand`, `McuTrsync`, `TriggerDispatch`, `McuEndstop`, `McuDigitalOut`, `McuPwm`, `McuAdc`, the `mcu` label array | same, group `mcu_`; and `kc_p1_tests dict_` still green (G1 stage 2 on the branch: `--only 1,2`) |
| motion | N | `s3-motion` | `/home/joseph/klipper-esp32-full/wt-s3-motion` | `s2-p3-motion-` | `-motion` | F2a scope (§6.2) | same, group `motion_` |
| io | I | `s3-io` | `/home/joseph/klipper-esp32-full/wt-s3-io` | `s2-p3-io-` | `-io` | F2b scope (§6.3) and the thermistor pairs (§7) | same, group `io_` |
| misc | R | `s3-misc` | `/home/joseph/klipper-esp32-full/wt-s3-misc` | `s2-p3-misc-` | `-misc` | F2c scope and the stubs with schema replay (§6.4) | same, group `misc_` |
| gate | G | `s3-gate` | `/home/joseph/klipper-esp32-full/wt-s3-gate` | `s2-p3-gate-` | `-gate` | `host/tools/kc_gate/g4.sh` and its helper scripts, the G4 checks of `test_gate.sh`, the G4 as-built text (§8); milestone A first (HO-G, §2.2): the stages that need no other track's code and the branch table | milestone A: `bash host/tools/kc_gate/test_gate.sh` ok (with one fixture per row of the branch table, §8.3); `kc_gate.sh G4 --track p3 --dry-run` prints the 11 stages of §8 with their commands; `kc_gate.sh G4 --track p3 --branch` on `s3-gate` with stages 1 to 4, 9 (unit part), 10 and 11 in full and the rest partial. Milestone B (after HO-4): every stage runs |

A track on its branch runs `kc_gate.sh G4 --track p3 --branch`: stages that need another track's units print the partial note `needs <tracks>` through `kc_partial` and succeed; the merged-tree run (`--track m`, and `all`) never accepts a partial (P1C §5.4). Which stages are partial on which branch is fixed in §8 (table "branch runs"). The stage code is gate milestone A (HO-G, §2.2): a track can run G4 on its branch only after HO-G is merged into it; the base can run only the two shared stages (10 and 11).

Inputs that are not in git and must exist in every worktree (P1C R5, R11, ASB "What you need to reproduce a gate"): `host/test/ratos/{golden,pack,ref}` (copied), `host/test/kc/golden/skr2_dict.h` (copied from `W`, not regenerated), `host/test/kc/tape/` (real files, refreshed from the cluster after T0.6), `host/test/kc/ref` (a symbolic link to `/shared/home/hpc/ratos-esp/kc/work/kc-g0/run1`, amendment 84), `GATE_TOOLS` helpers next to the worktree directory. After T0.6 the controller refreshes `tape/` and checks the `ref` link in every worktree.

### 2.2 Merge order and hand-offs

```
base -> { core, mcu, gate A } -> { motion, io, misc } -> gate B -> M.1 (controller: merged-tree G4 and all)
```

Gate A is the gate track's first task: the stage functions of G4 that need no other track's code, the branch table and their `test_gate.sh` fixtures (HO-G). It is small, needs nothing but the skeleton, and is merged as soon as it passes its own gate; core and mcu merge only after HO-G is in their branch, because they cannot run G4 before. Gate B is the rest of `g4.sh` (stages 5 to 8 and the `kc_run` part of 9), which needs HO-3 and HO-4.

All six non-base worktrees fork when the base merges (HO-0). A constructor track writes code against the skeleton headers of the base and tests it only after the hand-offs below; its first tasks are the ones that need no integration (data tables, numerics, helper classes, schema rows) (motion N.1 is the exception: it needs HO-1, Changes 55). Hand-offs are merges of `stage2-core` into the receiving branch (not rebases), made by the controller when the sender's branch gate passes:

| Hand-off | Sender, milestone | Content | Receivers | Before the receiver may |
|---|---|---|---|---|
| HO-0 | base merged | the skeleton (§3.1), the re-keyed references, the guard exceptions file, F12 table, `g4.sh` empty | all | start |
| HO-G | gate milestone A | `g4.sh` with the stage functions that need no other track's code (1 `inputs`, 2 `build`, 3 `unit`, 4 `pi`, the unit part of 9 `sanitizers`; 10 and 11 are shared), the branch table and the `kc_partial` notes of §8.3, and their `test_gate.sh` fixtures | core, mcu, motion, io, misc | run `kc_gate.sh G4 --track p3 --branch` (the "must pass before merge" column of §2.1) |
| HO-1 | core milestone A | everything of §4.1 to §4.10 and §4.11 except the start sequence (the core-private `Printer::connect` and `read_config`, §4.11): errors, `PyVal`, module and factory types, labels, events, registry, `Config`, `ChipRegistry`, `HostEnv`, `GCodeDispatch`, the E and K writers (`chan_json.cpp`, `chan_e.cpp`, `chan_k.cpp`: every row a unit writes goes through them, so a `Printer` links only with them), `Printer` (construction, registry, events, timers, state), `ConfigFileObject` (getters and tracker, not `check_unused_options`) | mcu, motion, io, misc | run any test that constructs a `Printer` (HO-1 may be sent once the `kc_p3_tests` `core_` run ends `<n> passed, 0 failed, 0 skipped` and `kc_check_paths.sh` is ok on the committed tree; the branch G4 `--only 2,3` run is a controller check when HO-G is in the branch, never a precondition) |
| HO-2 | mcu milestone A | the `Dictionary` amendment, `ClockFile`, `CommandWrapper`, `QueryCommand`, `McuModel` (constructor, config API, identify, connect), the oid-allocating objects | motion, io, misc | run a test that allocates an oid or builds a config callback |
| HO-3 | core milestone B | the start sequence (`Printer::connect`, `read_config`), the settings and objects writers (`chan_cfg.cpp`), `run_config_phase`, `kc_run`, `ConfigFileObject::check_unused_options` | gate and the motion, io and misc branches (their `run`/`compare` branch stages); `s3-mcu` only if the controller wants its live run and compare stages | run `kc_run` |
| HO-4 | motion, io, misc merged | the full owner chain builds | gate (its last task) | the first merged-tree `kc_gate.sh G4 --track m` |

A constructor track whose tests register a webhooks endpoint (`motion`: `motion_report`, `query_endstops`, `bed_mesh`; `io`: `adxl345`) needs no hand-off for it: the test table adds a construction hook of its own that adds a recording fake derived from the abstract `WebHooks` of `units/webhooks.h` (D24, §4.17); the concrete class is misc's and meets them at the merge.

Merge conditions: a track merges when its branch gate (table above) passes and every hand-off it depends on has been merged into it (HO-G included: no track can run G4 without it). The merged-tree verdict (`kc_gate.sh all --track m`) is the controller's M.1 step; the old suites run in every `old` stage.

The references: after T0.6 `/shared/home/hpc/ratos-esp/kc/work/kc-g0/run1/` holds 32 directories (28 re-generated, 4 new) each with `m m2 k s e` files, `settings.jsonl`, `objects.jsonl`, `meta.json`, `t.tape.jsonl`; the previous run1 is `run1.prev.<date>` there (or the first free `run1.prev.<date>-<n>`, T0.1) and in a NAS tar (T0.1). Nothing in a track branch writes to `kc-g0`.

### 2.3 Task 0 in order (all in `wt-s3-base`, strictly one after another)

The order is C7's, refined by one fact: the re-key hashes keyed files, so every edit of a keyed file lands before the re-key (F4 B8). The keyed edits are therefore T0.3 and T0.4, even where C7 lists the item after the re-key (I5's keyed half, F12's `test_corpus.py`); T0.5 (the comparator and manifest code, not keyed) also precedes the re-key because the re-key's `manifest` runs and the safety comparison need it, and so does a second fact: G0's own stages read the corpus pins (`G0_EXPECT`, the `kc_ref` test-file count, the neg-suite line, the channel list of `chans()`), and T0.6 runs G0 stages 3 and 4 and then all ten on 32 references, so those pins move in T0.5 and only `kc_corpus_check`, which reads the 32 scenario keys of `refs.sha256` that exist after T0.6 step 5, waits for T0.7 (F04, G2).

| Task | Item | Section | Keyed files touched | Needs |
|---|---|---|---|---|
| T0.1 | I1: three-valued run1 probe, `run1.prev.<date>` under `--force`, `ConnectTimeout`, add-missing mode, a fresh verified copy of run1; the baseline run of the full `gcode_rt_diff` on the unedited tree (D45) | §9 | none | nothing: before any scenario is added |
| T0.2 | guard: `kc_path_exceptions.txt`, its self-test cases, DH9, the `FiberKilled` check | §9 | none | T0.1 |
| T0.3 | harness 1: E additions, `config_end`, `settings.jsonl`, `objects.jsonl` in `hooks.py` and `kc_ref.py`, `--pi-only`, PH8, I5 (keyed half) | §5, §9 | `hooks.py`, `kc_ref.py`, `kc_scn.py`, tests | T0.2 |
| T0.4 | harness 2: the `autosave` scenario key, `render_autosave`, c01-c04, `kc_scn.py` | §5.8 | `kc_scn.py`, `kc_ref.py`, `test_kc_scn.py`, `test_corpus.py` | T0.3 |
| T0.5 | harness 3: `kc_cmp` channels `cfg`/`obj`, `--cut config`, `labels` (with `--cut`), `rekey-check`, neg-suite 42, manifest (`fo` hash, `.gcode` keys, new `REF_FILES`), PH3, PH4; the corpus pins G0 reads (`KC_CORPUS_N`, `KC_REF_TEST_FILES_N`, `KC_NEG_N` in `lib.sh`, read by `g0.sh`) and G0's `cfg,obj` channels | §5.5, §8.4, §9 | none (`kc_cmp`, `lib.sh` and `g0.sh` are not keyed) | T0.4 |
| T0.6 | **THE re-key**: regenerate 32 references on the safe path, compare the 28 old ones with `rekey-check`, screen c01-c04, `manifest --add` of the 119 new keys and `--update` of the 331 old ones, the controller commits `refs.sha256` and `acceptance.json` (T0.4 committed the four scenario files); a new NAS tar | §9 | all of them (hash recorded here) | T0.1-T0.5 merged on the branch and committed |
| T0.7 | F12 rest: `kc_corpus_check` at the two `inputs` stages, the one gate/track table, G4 listed, the `g1.sh`/`g2.sh`/`gchip.sh` literals (the constants moved to T0.5) | §8.4, §9 | `test_corpus.py` already done in T0.4 | T0.6 |
| T0.8 | gate machinery minors: GM5, GM6, GM7, GM8, GM10, GM11, GM12, GM16 | §9 | none | T0.7 |
| T0.9 | I4: job names carry a hash of the file list (kc side) | §9 | none | T0.8 |
| T0.10a | the shared skeleton, part 1 (§3.1): headers, factory and label sources, CMake fragments, arrays, `kc_p3_tests` with `core_skeleton_links` (all five arrays written out), guard | §3.1, §4 | none | T0.9 |
| T0.10b | the shared skeleton, part 2: `p3_testenv.h` (with the `TestRoot` of Changes entry 15), the sanitized builds of `kc_p3_tests` and `kc_run`, the shared stages 10 and 11 | §3.1 | none | T0.10a |
| T0.11 | additive edits A1, A2, A7 and their tests; the second run of the full `gcode_rt_diff` (the baseline is T0.1's) | §4.16, §9 | none | T0.10b (the tests need `kc_p3_tests`) |
| T0.12 | I3: standing runs for the T0 safety nets | §9 | none | T0.9 |
| T0.13 | I7: `VirtualPoller` and `Feed` identical to `vtime`; the permanent differential | §9 | none | T0.9 |
| T0.14 | as-built note `kc-as-built-p3-base.md`, the owner-decisions paragraph | §9 | none | all |

### 2.4 Where jobs run (additions to P1C §6.3)

| Job | Where | How | `--name` |
|---|---|---|---|
| `kc_p3_tests` build and run, musl x86-64 | `jogewindows` (Alpine, g++ 15.2, 8 cpus) | `kc_jt` with `--target kc_p3_tests` | `${GP}g4-build`, `${GP}g4-unit` |
| `kc_run` build and run | `jogelab-vm` (glibc x86-64, sees `/shared`): `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000` | `kc_jt` | `${GP}g4-run` |
| private homes (`kc_ref.py --pi-only`), `kc_cmp normalise` and `compare`, `kc_cmp labels` | noble sandbox on `jogewindows` | `kc_noble.sh` (`--cpus 4 --time 20` for the batch of 32) | `${GP}g4-pi`, `${GP}g4-compare`, `${GP}g4-labels` |
| ASan/UBSan build and runs | `jogewindows` (build and units), `jogelab-vm` (`kc_run`) | `-DKC_SANITIZE=ON` | `${GP}g4-san`, `${GP}g4-sanrun` |
| the re-key (T0.6) | noble on `jogewindows`, 4 parallel jobs, 10-minute default cap of `kc_noble.sh` per job; a scenario that needs more is reported, not worked around (Changes 43); the safety comparison, the manifest runs and the label inventory are single noble jobs | `kc_gate.sh G0 --track p3 --only 3 --force`, later `--only 4` (T0.6 steps 1 and 4: two commands, the controller moves `acceptance.json` aside between steps 3 and 4); `kc_noble.sh` for `kc_cmp rekey-check`, `manifest` and `labels` | `${GP}g0-...`, `${GP}g0-rekey`, `${GP}g0-manifest`, `${GP}g0-labels` |
| the baseline differential (T0.1, T0.11) | `jogewindows` (musl) | `kc_jt` with `--target gcode_rt_diff` | `${GP}g4-diff0`, `${GP}g4-diff` |

The 10-minute default cap (Changes 43), the one-core noble jobs and "never two G0 prefixes at once" (the reference work directory `kc-g0` is shared by every prefix, amendment 88) still hold. `kc_run` never runs in the Alpine job (no `/shared` there; F5 C12).

---

## 3. File ownership

Paths are under `W`. Owner tags: B base, C core, U mcu, N motion, I io, R misc, G gate (§2.1). A directory owned by a track is owned file by file below it unless a row says otherwise. "B->X" = created by the base, owned by X after the base merge. All new C++ files start with `// SPDX-License-Identifier: GPL-3.0-only`; headers use `#pragma once`, namespace `ph::kc` (units in `ph::kc` as well, never `using namespace` of two namespaces in one file: `ph::cfg::Clock` and `ph::kc::Clock`, `ph::cfg::ConfigError`, `ph::gc::ConfigError` and `ph::kc::ConfigError` all exist, F3 4.2). Every library compiles under the global `-Wall -Wextra -Werror` and the flags of `kc_apply_flags` (P1C §2.1), is ESP-portable except where a row says "PC only" (no `<iostream>`, no nlohmann, no filesystem calls; exceptions allowed on the PC, Q3 of P1C stays open).

### 3.1 The skeleton the base lands (T0.10a and T0.10b), and who owns each file afterwards

| Path | Owner after the base | Content at the base merge |
|---|---|---|
| `host/include/ph/kc/errors.h`, `pyval.h`, `pyval_bridge.h`, `module.h`, `labels.h`, `events.h`, `registry.h`, `hostenv.h`, `fixed_hostenv.h`, `config.h`, `configfile.h`, `chips.h`, `gcode_object.h`, `printer.h`, `chan_json.h`, `chan_e.h`, `chan_k.h`, `chan_cfg.h`, `run.h` | C | the declarations of §4.1 to §4.14 verbatim (types, signatures, constants); inline bodies only where §4 shows them |
| `host/include/ph/kc/labels_core.h` | C | the array `kLabelsCore` with its seeds (§4.4: `<anon>`, `ReactorCallback.invoke` and the texts that several tracks produce) and its namespace |
| `host/include/ph/kc/mcu_model.h`, `host/include/ph/kc/labels_mcu.h` | U | §4.12 verbatim; array `kLabelsMcu` holding its one seed of §4.4 (Changes 44) |
| `host/include/ph/kc/units/toolhead.h`, `stepper.h`, `force_move.h`, `stepper_enable.h`, `gcode_move.h`, `labels_motion.h` (the last in `ph/kc/`) | N | §4.17 verbatim (abstract classes); array `kLabelsMotion` holding its one seed of §4.4 (Changes 44) |
| `host/include/ph/kc/units/heaters.h`, `host/include/ph/kc/labels_io.h` | I | §4.17 verbatim; array `kLabelsIo` holding its one seed of §4.4 (Changes 44) |
| `host/include/ph/kc/units/gcode_macro.h`, `host/include/ph/kc/units/webhooks.h`, `host/include/ph/kc/stubs.h`, `host/include/ph/kc/labels_misc.h` | R | §4.17 and §4.15 verbatim (`webhooks.h` is called by `motion` and `io`, so it is a cross-track header); array `kLabelsMisc` holding its one seed of §4.4 (Changes 44) |
| `host/include/ph/kc/dictionary.h`, `host/src/kc/codec/dictionary.cpp` | U | the five declarations of §4.12 added to `class Dictionary` and, in the `.cpp`, throwing stubs (`std::logic_error("Dictionary::<name>: HO-2")`); no existing signature changes and `kc_p1_tests dict_` stays green; `io`'s `adxl345` compiles against them before HO-2 (D8) |
| `host/src/kc/printer/module.cpp` | C | the out-of-line members of `FactoryTable` (§4.3) with their real bodies (about twenty lines: duplicate check, sorted insert, lookup, accessors): every track's test table and `full_factory_table()` use them, so they cannot wait for HO-1 |
| `host/src/kc/printer/factories_core.cpp`, `host/src/kc/mcu/factories_mcu.cpp`, `host/src/kc/motion/factories_motion.cpp`, `host/src/kc/io/factories_io.cpp`, `host/src/kc/misc/factories_misc.cpp` | C, U, N, I, R | one function each, `void register_<track>_factories(FactoryTable&) {}` (the five names of D3); the file keeps the track's rows |
| `host/src/kc/printer/factories.cpp`, `host/src/kc/printer/labels.cpp` | B (frozen) | `full_factory_table()` calling the five functions in the order core, mcu, motion, io, misc; `all_labels()` concatenating the five arrays, sorted bytewise, unique |
| `host/src/kc/run/run.cpp`, `host/src/kc/run/fixed_hostenv.cpp`, `host/src/kc/run/kc_run_main.cpp` | C | minimal bodies so that `ph_kc_runpc` and `kc_run` configure and link: `run_config_phase` returns 2, `FixedHostEnv` is declared and defined with empty reads, `main` prints `kc_run: not implemented` and exits 2 |
| `host/cmake/kc/p3.cmake` | B (frozen) | `ph_kc_units` (STATIC, empty glob list that the track fragments extend), `ph_kc_p3` (STATIC: `factories.cpp`, `labels.cpp`), the umbrella link `target_link_libraries(ph_kc INTERFACE ph_kc_p3)`, `kc_test_exe(kc_p3_tests DIR test/kc/p3 LIBS ph_kc_p3 ph_kc_runpc)`; `ph_kc_units` and `ph_kc_p3` are each passed to `kc_target(<lib>)` right after their `add_library`, as the libraries of `p3_core.cmake` and `p3_mcu.cmake` are, so that both carry `-ffp-contract=off`, which `cc_check.sh` demands (Changes 46) |
| `host/cmake/kc/p3_core.cmake`, `p3_mcu.cmake`, `p3_motion.cmake`, `p3_io.cmake`, `p3_misc.cmake` | C, U, N, I, R | each adds its sources to its library with `file(GLOB ... CONFIGURE_DEPENDS)` over its directories (the lists of §3.3-§3.7) and `kc_target(...)` where it creates a library; `p3_core.cmake` also creates `ph_kc_core`, `ph_kc_runpc` (PC only) and `kc_run`; `p3_mcu.cmake` creates `ph_kc_mcu`; the three constructor fragments only `target_sources(ph_kc_units PRIVATE ...)` |
| `host/test/kc/p3/test_core_skeleton.cpp` | B | one test `core_skeleton_links`: builds `full_factory_table()`, calls `all_labels()`, and walks the five arrays one by one: a text that two arrays hold fails with `label '<text>' is held by <array> and <array>` (`all_labels()` dedupes, so only the arrays can show it) |
| `host/test/kc/p3/p3_testenv.h` | B (frozen) | header-only test helper (no test names): `struct TestHostEnv : HostEnv` over `ph::cfg::MemBackend` mounted at `/home/pi` through a `ph::cfg::Vfs` as source AND sink (`vfs.mount("/home/pi", &backend, &backend)`; `Vfs::mount` defaults to no sink), so that `write_replace` into an existing directory below `/home/pi` succeeds (Changes 45) (`home()` is `"/home/pi"`, `read_proc_meminfo` true with an empty text, `read_host_temperature` false, `void put(const std::string& path_below_home, std::string text)` writes a file into the tree), and `std::shared_ptr<const ph::cfg::Loaded> load_text(TestHostEnv& env, const std::string& printer_cfg_text)` which puts `/home/pi/printer_data/config/printer.cfg` and runs `ph::cfg::load_main_config` on it; every track's unit tests build their configs from inline text through it, so no unit test needs the owner chain, the RatOS tree or a `.kcfg` file; and `struct TestPrinter`, the fixture of every test that needs a `Printer`: members in this order (so that the Reactor dies before its Poller and Clock, as its own rule asks) `TestHostEnv env; VirtualClock clock{0.0}; Feed feed{0.0, {}, kNever}; VirtualPoller poller{clock, &feed, -1}; Reactor reactor{clock, poller}; Recorders rec; FactoryTable table;` and `std::unique_ptr<Printer> printer`; its constructor `TestPrinter(const std::string& printer_cfg_text, const std::function<void(FactoryTable&)>& add_rows = {})` loads the text through `load_text`, calls `register_core_factories(table)` and then `add_rows(table)` (D24: a test never needs another track's rows), and constructs `printer` with `StartArgs{}`, which runs the construction hooks (no classify, no start sequence: `Printer::run` and `run_config_phase` are the test's own calls); `std::vector<std::string> e_rows() const` and `k_rows() const` return `rec.events.lines()` and `rec.k.lines()` (§4.13), so a test asserts the E rows its unit wrote by `(ev, name or owner)`. Every helper type, function and constant of a test file sits in an anonymous namespace: all tests link into the one `kc_p3_tests`, so two tracks' same-named helpers would be an ODR clash (§3.9) |
| `host/test/kc/p3/test_core_additive.cpp` | B | the tests of the additive edits (§4.16) |
| `host/tools/kc_gate/g4.sh` | G | the header comment only (no stage function: stages 1 to 9 print `[FAIL: stage not implemented]` until the gate track fills them, milestone A first, HO-G; stages 10 and 11 are the shared functions of `lib.sh` and already run) |
| `host/tools/kc_path_exceptions.txt` | B | the six lines of §4.16 |

Library order and links (allowed names only, guard check d; `ph_kc_units` is one library so that motion, io and misc may call each other without a link cycle):

| Target | Kind | Sources | PUBLIC links |
|---|---|---|---|
| `ph_kc_core` | STATIC | `src/kc/printer/*.cpp` (except `factories.cpp`, `labels.cpp`), `src/kc/chan/*.cpp` | `ph_cfg ph_cfg_gcrt ph_gcode_rt ph_kc_rt ph_kc_codec ph_kc_pynum ph_kc_chfacade` |
| `ph_kc_runpc` | STATIC (PC only) | `src/kc/run/run.cpp`, `src/kc/run/fixed_hostenv.cpp` | `ph_kc_core ph_cfg_pc` |
| `ph_kc_mcu` | STATIC | `src/kc/mcu/*.cpp` | `ph_kc_core` |
| `ph_kc_units` | STATIC | `src/kc/motion/*.cpp`, `src/kc/io/*.cpp`, `src/kc/misc/*.cpp`, `src/kc/stubs/*.cpp` | `ph_kc_mcu ph_kc_core` |
| `ph_kc_p3` | STATIC | `src/kc/printer/factories.cpp`, `src/kc/printer/labels.cpp` | `ph_kc_units ph_kc_mcu ph_kc_core` |
| `kc_run` | EXE (tool) | `src/kc/run/kc_run_main.cpp` (the only file that includes nlohmann) | `ph_kc_p3 ph_kc_runpc` |
| `kc_p3_tests` | EXE (test) | `test/kc/p3/test_*.cpp` | `kc_testmain ph_kc_p3 ph_kc_runpc` |
| `kc_vp_run` | EXE (tool) | `test/kc/reactor/vp_cpp.cpp` (T0.13) | `ph_kc_rt` |

No nlohmann in any `ph_kc_*` library (P1C §2.2). No target calls `add_test` (ctest stays at 9 tests, D39). `ph_kc_core` carries `ph_kc_rt` for `Reactor`; nothing links `ph_core`, `ph_core_fixed`, `ph_tests*` or a testkit (PR12 of ASB does not arise: no kc target links `ph_core`, and `ph_kc_codec` keeps compiling the three leaf files itself).

### 3.2 Base (B): Task 0

| Path | Responsibility |
|---|---|
| `host/tools/kc_check_paths.sh` | DH9 (marker scan over 16 paths), the `FiberKilled` check (§9 T0.2); T0-owned, a controller exception stated once |
| `host/tools/kc_path_exceptions.txt` (new), `host/tools/kc_gate/test_check_paths.sh` | the six exception lines; fixtures and mutations for the exceptions mechanism, DH9 and the new check |
| `host/tools/kc_gate.sh`, `host/tools/kc_gate/lib.sh`, `g0.sh`, `g1.sh`, `g2.sh`, `g3.sh`, `gchip.sh`, `test_gate.sh`, `test_paths_lint.sh` | the corpus pins and G0's `cfg,obj` channels (T0.5), F12 rest, GM5-GM8, GM10-GM12, GM16, I1, I4, I3; the G4 entry. `test_gate.sh` is B's until the base merges and G's alone afterwards (§3.9) |
| `host/tools/kc_gate/test_cc_check.sh` (new) | fixtures of `cc_check.sh` (I3) |
| `host/tools/kc_ref/kc_ref_all.sh`, `host/tools/kc_ref/kc_noble.sh` | I1 `kc_ref_all.sh --only` mode; GM9 is deferred (D37); `kc_noble.sh` gains the `.kc_noble_home` marker (PH8) and the rule that a relative `--fetch` LOCAL_DIR exits 2 (F1 Q10) |
| `host/tools/spikes/kc_timing/kc_p10_cluster.sh` | I4 (`jt()` appends the name hash) |
| `host/cmake/kc.cmake` | I3: writes `KC_TEST_EXES` to `${CMAKE_BINARY_DIR}/kc_test_exes.txt` after the fragment loop |
| `host/tools/kc_ref/hooks.py`, `kc_ref.py`, `kc_scn.py`, `test_channels.py`, `test_corpus.py`, `test_kc_scn.py`, `test_kc_ref_w1.py`, `test_vtime.py`, and the new `test_autosave.py`, `test_artifacts.py` | the keyed harness edits of T0.3-T0.5; `kc_ref` ends with 12 test files (10 + 2), the new pin of `g0.sh` |
| `host/tools/kc_cmp/kc_cmp.py`, `rules.py`, `manifest.py`, `neg_suite.py`, `test_cmp_cli.py`, `test_manifest.py`, `test_neg_suite.py`, and the new `test_cut.py`, `test_labels.py`, `test_rekey.py` | T0.5 (not keyed); `rekey-check` and `labels --cut` are in §5.5 |
| `host/test/kc/scenarios/c/c01.json` ... `c04.json`, `host/test/kc/acceptance.json`, `host/test/kc/refs.sha256` | T0.4 and T0.6; the last two are written by the controller only |
| `host/src/kc/rt/poller_virtual.cpp`, `feed.cpp`, `host/include/ph/kc/feed.h`, `host/include/ph/kc/poller.h` (the `VirtualPoller::set_limit` declaration), `host/test/kc/p2/test_poller.cpp`, `test_feed.cpp`, `host/tools/kc_g3/vp_py.py` (new), `host/test/kc/reactor/vp_cpp.cpp` (new), `host/cmake/kc/p2.cmake`, `host/tools/kc_gate/g3.sh` | I7 (T0.13) |
| `host/include/ph/cfg/specs.h`, `host/src/cfg/specs.cpp`, `host/include/ph/gcode_rt/runtime.h`, `host/src/gcode_rt/runtime.cpp`, `host/include/ph/gcode_rt/registry.h`, `host/src/gcode_rt/registry.cpp` | the additive edits A1, A2, A7 (T0.11) |
| the skeleton rows of §3.1 | T0.10a (every row except `p3_testenv.h`) and T0.10b (`p3_testenv.h`) |
| `docs/dev/kc-as-built-p3-base.md` | T0.14; also the amendments of VTB 6 and spec 5.3.2 text (I5), spec 5.3.2 amendment note |

### 3.3 Core (C)

| Path | Responsibility |
|---|---|
| `host/include/ph/kc/` the C rows of §3.1 | headers of §4.1-§4.11, §4.13, §4.14 |
| `host/src/kc/printer/{errors,pyval,module,events,registry,config,configfile,chips,gcode_object,hostenv,board_pins,printer,factories_core}.cpp` | the units of §4 (`module.cpp` is landed by the base, §3.1) |
| `host/src/kc/chan/{chan_json,chan_e,chan_k,chan_cfg}.cpp` | the writers (§4.13); no `unordered_` in a file named `chan_m.cpp` is the rule, these names are free but use ordered containers anyway |
| `host/src/kc/run/{run.cpp,fixed_hostenv.cpp,kc_run_main.cpp}` | `run_config_phase`, `FixedHostEnv` (PC only), the CLI |
| `host/src/kc/rt/reactor.cpp`, `host/include/ph/kc/reactor.h` (only if PV3 needs an edit) | PV3: `Printer::run`'s three edges (`sys_pause(kNever)`, `Mutex::lock` outside a loop, `pause` after a failed run) get tests; an edit of the reactor is a contract amendment first |
| `host/cmake/kc/p3_core.cmake`, `host/test/kc/p3/test_core_*.cpp` (except the two base files), `docs/dev/kc-as-built-p3-core.md` | |

### 3.4 mcu (U)

| Path | Responsibility |
|---|---|
| `host/include/ph/kc/dictionary.h`, `host/src/kc/codec/dictionary.cpp` | the C8 amendment (§4.12), additive: no existing signature changes; `kc_p1_tests dict_` stays green |
| `host/include/ph/kc/mcu_model.h`, `labels_mcu.h`, `host/src/kc/mcu/{mcu_model,clock_file,command_wrapper,trsync,endstop,digital_out,pwm,adc,factories_mcu}.cpp` | §4.12 |
| `host/cmake/kc/p3_mcu.cmake`, `host/test/kc/p3/test_mcu_*.cpp`, `docs/dev/kc-as-built-p3-mcu.md` | |

### 3.5 motion (N)

`host/include/ph/kc/units/{toolhead,stepper,force_move,stepper_enable,gcode_move}.h` (the cross-track subset, frozen, §4.17), `host/include/ph/kc/labels_motion.h`, `host/src/kc/motion/*.cpp` (private headers beside the sources, never in `host/include`), `host/cmake/kc/p3_motion.cmake`, `host/test/kc/p3/test_motion_*.cpp`, `docs/dev/kc-as-built-p3-motion.md`. Units: §6.2.

### 3.6 io (I)

`host/include/ph/kc/units/heaters.h`, `host/include/ph/kc/labels_io.h`, `host/src/kc/io/*.cpp` (including the embedded default-sensor table, the TMC field tables and the thermistor numerics), `host/cmake/kc/p3_io.cmake`, `host/test/kc/p3/test_io_*.cpp`, `docs/dev/kc-as-built-p3-io.md`. Units: §6.3.

### 3.7 misc (R)

`host/include/ph/kc/units/gcode_macro.h`, `host/include/ph/kc/units/webhooks.h` (the cross-track subset, frozen, §4.17), `host/include/ph/kc/stubs.h`, `host/include/ph/kc/labels_misc.h`, `host/src/kc/misc/*.cpp`, `host/src/kc/stubs/*.cpp`, `host/cmake/kc/p3_misc.cmake`, `host/test/kc/p3/test_misc_*.cpp`, `docs/dev/kc-as-built-p3-misc.md`. Units: §6.4.

### 3.8 gate (G)

`host/tools/kc_gate/g4.sh`, `host/tools/kc_gate/g4_*.sh` (helper scripts: private-home batch, run batch, compare batch), the G4 checks appended to `host/tools/kc_gate/test_gate.sh` (the base's version is the starting point; from the base merge on the file is the gate track's alone), `docs/dev/kc-as-built-p3-gate.md`. The work comes in two milestones: A (HO-G, right after the base: stage functions 1 `inputs`, 2 `build`, 3 `unit`, 4 `pi` and the unit part of 9 `sanitizers`, the branch table of §8.3 with its `kc_partial` notes, one `test_gate.sh` fixture per row of that table) and B (stages 5 to 8 and the `kc_run` part of 9, after HO-3 and HO-4). The controller writes `docs/dev/kc-as-built-p3.md` (the index, the interfaces plan 3 is written against, the gate results) at M.1.

### 3.9 Shared-file rules

- `host/CMakeLists.txt`: nobody (guard check b). `host/cmake/kc.cmake`: B only. `host/cmake/cfg.cmake` and the test directories of `cfg` and `gcode_rt` are outside the allowed paths: new tests of the additive edits live in `host/test/kc/p3/`.
- `host/test/kc/refs.sha256`, `host/test/kc/acceptance.json`: the controller only, through `kc_cmp.py manifest` (amendment 64); after T0.6 plan 2 adds no scenario and no keyed file, so no track edits them.
- `host/tools/kc_path_exceptions.txt`: B only. Any further additive edit of a `ph_cfg` or `ph_gcode_rt` file is a contract amendment that adds one line.
- `docs/dev/kc-as-built-p3-<track>.md`: one per track; the index is the controller's.
- `host/test/kc/p3/`: file names `test_<track>_<unit>.cpp` with `<track>` one of `core mcu motion io misc`; the two base files keep the names of §3.1 and the core track must not reuse them. A test name is `<track>_<unit>_<behaviour>`. The registry's filter is a SUBSTRING match, so a name holds a track token (`core_`, `mcu_`, `motion_`, `io_`, `misc_`) exactly once, at position 0, and no token anywhere else in it: `ratio_`, `scenario_`, `gpio_` and `radio_` hold `io_`, `score_` holds `core_`, so `motion_stepper_gear_ratio_default` is a name that fails; the behaviour is written with another word (`gear_rate_default`). G4 stage 3 checks every name of `kc_p3_tests --list` (§8.2), so a track meets the rule on its own branch.
- Every helper (type, function, constant) of a file under `host/test/kc/p3/` sits in an anonymous namespace: all test files link into the one `kc_p3_tests`, and a namespace-scope helper with the same name in two tracks' files is an ODR clash that the compiler does not report.
- `host/tools/kc_gate/test_gate.sh`: B until the base merges, then G only (the base's T0.1, T0.5, T0.7-T0.9 and T0.12 edits land first; the gate track's G4 checks are appended after them).
- The label arrays and the five `register_<track>_factories` functions: each track edits its own only.
- New bare configs that a track's tests need are committed as `host/test/kc/configs/p3_<track>_<what>.kcfg` (extension `.kcfg`, guard check e; no RatOS text) and owned by that track; most tests use inline text and `p3_testenv.h`.
- The C++ interface of §4 is frozen at the base merge; a track that needs a different one stops (rule 1).

---

## 4. C++ interfaces (headers as declarations)

Style: P1C §3 (`// SPDX-License-Identifier: GPL-3.0-only`, `#pragma once`, namespace `ph::kc`, no `float`, `long double`, `thread_local`, `unordered_*` in files that write channels, no wall-clock call). Angle-bracket includes for kc headers (`<ph/kc/x.h>`), quoted for `ph/cfg` and `ph/gcode_rt` headers, as in the existing files. The declarations below are what the base lands in the skeleton (§3.1); a body is shown only where it is part of the interface. Names in comments after `//` such as `klippy.py:112` are the Klipper line the declaration ports (`K/`).

**Plan 1 headers consumed (exact names from ASB "Frozen interfaces", all in namespace `ph::kc` unless stated).** `reactor.h`: `Reactor`, `Timer`, `TimerPtr`, `Completion`, `Mutex`, `Value` (= `std::variant<std::monostate, bool, int64_t, double, std::string>`), `FiberKilled` (fiber.h). `clock.h`: `kNow`, `kNever`, `Clock`, `VirtualClock`, `RealClock`. `poller.h`: `Poller`, `VirtualPoller`. `feed.h`: `Feed`, `FeedChunk`. `dictionary.h`: `Dictionary`, `MsgDef`, `MsgParam` (amended, §4.12). `cmdenc.h`: `CmdValue`, `CommandEncoder`. `pyvlq.h`: `PT`, `PyVlq`. `mcu_msg.h`: `McuMsg`, `McuSink`, `RecordingSink`. `chelper.h` (namespace `ph::kc::chelper`): `SinkQueue`, `Trapq`, `StepCompress`, `StepperKinematics`, `StepperSync`, `TrDispatch`, `set_error_hook`, `error_count`. `chan_m.h`: `hexfloat`, `write_m_jsonl`. `pynum.h` (`ph::kc::pynum`): `py_int`, `py_log`, `py_pow`, `py_math_pow`, `py_exp`, `py_sqrt`, `py_pow2`, `py_sum`, `py_round`, `py_div`, `py_floordiv`, `py_mod`, `py_min`, `py_max`. From the repo: `ph/cfg/{wrapper,pyval,store,loader,validate,diag,snapshot,pins,modules,policy,specs,vfs,save,savevars,dir_backend,crc32}.h` (namespace `ph::cfg`; `diag.h`: `LoadReport`; `policy.h`: `Overrides`, `classify`; `savevars.h`: `variables_read`; `dir_backend.h`: `DirBackend`; `store.h`: the `ConfigStore` behind `Loaded::config`, whose `sections()`, `has_section` and `has_option` give the `file` flag of §5.2), `ph/gcode_rt/{runtime,registry,command,macro,status,host,step}.h` (namespace `ph::gc`).

### 4.1 `ph/kc/errors.h`: the exception hierarchy (D11)

```cpp
#pragma once
#include <stdexcept>
#include <string>
#include "ph/cfg/wrapper.h"        // ph::cfg::ConfigError
#include "ph/cfg/pins.h"           // ph::cfg::PinError
#include "ph/gcode_rt/command.h"   // ph::gc::ConfigError, ph::gc::CommandError (.text())
namespace ph::kc {
struct KcError : std::runtime_error { using std::runtime_error::runtime_error; };   // base of every class below; no Python counterpart
struct ConfigError : KcError { using KcError::KcError; };      // configfile.error == printer.config_error == config.error; what() == str(e)
struct PinError : KcError { using KcError::KcError; };         // pins.error
struct CommandError : KcError { using KcError::KcError; };     // gcode.CommandError == printer.command_error
struct WebRequestError : CommandError { using CommandError::CommandError; };   // webhooks.WebRequestError(gcode.CommandError): "Path already registered to an endpoint"
struct McuError : KcError { using KcError::KcError; };         // mcu.error
struct StepperError : KcError { using KcError::KcError; };     // stepper.error
struct ProtocolError : KcError { using KcError::KcError; };    // msgproto.error
struct EnumerationError : ProtocolError {                       // msgproto.enumeration_error (get_enum_params)
    std::string enum_name, enum_value;
    EnumerationError(std::string what, std::string e, std::string v);
};
struct DripModeEndSignal : KcError { DripModeEndSignal(); };   // toolhead.DripModeEndSignal; declared now, thrown from plan 3
// A shell of the config phase (D2): what() == site + ": plan " + std::to_string(plan), e.g. "PrinterFan._apply_speed: plan 4".
// site is "<Class.method>" of the Python method it stands for; plan is 3, 4 or 5 (D2).
struct NotPortedError : KcError {
    NotPortedError(const std::string& site, int plan);
    std::string site; int plan;
};
// The boundary (D11): library errors become the kc class with the library's text. FiberKilled and every other type pass through.
template <class F> auto translate_errors(F&& f) -> decltype(f()) {
    try { return f(); }
    catch (const ph::cfg::ConfigError& e) { throw ConfigError(e.what()); }
    catch (const ph::cfg::PinError& e) { throw PinError(e.what()); }
    catch (const ph::gc::ConfigError& e) { throw ConfigError(e.what()); }
    catch (const ph::gc::CommandError& e) { throw CommandError(e.text()); }
}
}  // namespace ph::kc
```

Rules. Klipper raises at the first problem and so does every kc unit. A unit throws `ConfigError` where Python raises `config.error(...)` or `printer.config_error(...)`, `PinError` for `pins.error`, `McuError` for `mcu.error`, `StepperError` for `stepper.error` (the shared-endstop text of `K/stepper.py:406-408`, F2a 7.1), with Klipper's text character for character (the table of F2a 7.1 and the constructors' sites listed in F2b and F2c). `ToolHead`'s kinematics wrap (`K/toolhead.py:270-281`): the `ToolHead` unit catches every `std::exception` that is not a `ConfigError`, a `PinError` or a `NotPortedError` while it builds the kinematics (a `StepperError` with the shared-endstop text, a `McuError`, any other `KcError`) and throws `ConfigError("Error loading kinematics '<name>'")`, so such an error reaches `Printer::connect` as a `ConfigError` (the restart-message branch), never as the generic `Internal error during connect` branch; a `NotPortedError` passes through (it has no Python counterpart and must stay visible), and `FiberKilled`, which is not a `std::exception`, passes too. No kc code catches `...` except as P1C's FiberKilled rule says (guard check h, §9 T0.2). `ph::cfg::ModuleRunner` is never used by kc code (it collects all errors and catches two of the three classes, F3 0 item 8).

### 4.2 `ph/kc/pyval.h` and `pyval_bridge.h`: values (D16)

```cpp
#pragma once
#include "ph/cfg/pyval.h"
namespace ph::kc {
using PyVal = ph::cfg::PyVal;       // Kind { None, Bool, Int, Float, Str, Tuple }; factories none(), boolean(), integer(), real(), str(), tuple()
using PyNum = ph::cfg::PyNum;       // a bound as Python prints it: PyNum::integer(6) prints 6, PyNum::real(6.0) prints 6.0
using Dflt  = ph::cfg::Dflt;        // std::optional<PyVal>: nullopt = Klipper's `sentinel` (required); PyVal::none() = None
using ph::cfg::ElemKind;            // { Str, Int, Float }
inline bool is_none(const PyVal& v) { return v.kind == PyVal::Kind::None; }
double as_real(const PyVal& v);     // Float: its double. Int: the integer as a double. Bool: 0 or 1. Else throws KcError("not a number")
int64_t as_int(const PyVal& v);     // Int, or Bool as 0/1. Else throws KcError("not an integer")
bool as_bool(const PyVal& v);       // Bool; Int as i != 0 (a getboolean default written as the int 0). Else throws KcError
const std::string& as_str(const PyVal& v);                 // Str only
const std::vector<PyVal>& as_list(const PyVal& v);         // Tuple only
std::string type_tag(const PyVal& v);    // "none" "bool" "int" "str" "tuple"; for Float the five-letter Python type name, built as std::string("flo") + "at" (rule 6)
}
```
`as_*` read only the payload field of the value's own kind (F3 0 item 13: `.f` of an `Int` is 0). A default literal that is an int in Klipper's source is passed as `PyVal::integer`, a float literal as `PyVal::real` (`getfloat('x', 1.)` -> `PyVal::real(1.0)`; `getfloat('x', 0)` -> `PyVal::integer(0)`): the recorded settings type is that of the literal (F1 0 item 1). `pyval_bridge.h` includes `"ph/gcode_rt/status.h"` and declares `jinja::value to_jinja(const PyVal& v);` (None -> none, Bool, Int, Float as double, Str, Tuple as an array). It is defined in plan 4 (P8); no plan 2 code calls it.

### 4.3 `ph/kc/module.h`: the module unit interface and the factory table (D3, D24)

```cpp
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
namespace ph::kc {
class Printer; class Config;

// Every object of printer.objects derives from Module (a Python object that has a class name). Helper objects that are not in the registry
// (Heater, McuStepper, ...) need not.
class Module {
public:
    virtual ~Module() = default;
    virtual const char* class_label() const = 0;            // type(obj).__name__; written to objects.jsonl ("cls"); a null registry entry is "NoneType"
    virtual bool has_get_status() const { return false; }   // Klipper's object has get_status (the S channel, plans 3 and 4)
};
using ModulePtr = std::shared_ptr<Module>;                  // nullptr = Python None

// THE UNIT INTERFACE every constructor implements: the factory is Klipper's load_config(config) or load_config_prefix(config) of one module.
// It reads the section through `config`, registers what the Python registers (in the same order), and returns the object (nullptr = None).
// It runs inside Printer::load_object, which stores the result AFTER the factory returns (klippy.py:112). A unit that adds a helper object
// itself calls printer.add_object(name, obj, by) (the Python's printer.add_object).
using FactoryFn = ModulePtr (*)(Printer& printer, Config& config);
using ConstructionFn = void (*)(Printer& printer);          // <module>.add_early_printer_objects(printer)   (klippy.py:39-40): Klipper says "early", the table says "construction" (it runs inside Printer.__init__)
using ObjectsFn = void (*)(Printer& printer, Config& config);   // <module>.add_printer_objects(config)      (klippy.py:120-125)
enum class UnitStatus { Implemented, Stub, Out };           // SPEC 5.5 module table

struct FactoryEntry {
    const char* module;               // first word of the section = the Python module name (extras/<module>.py)
    UnitStatus status;
    FactoryFn load_config;            // the module's load_config (one-word section); nullptr if it has none
    FactoryFn load_config_prefix;     // its load_config_prefix (section with more words); nullptr if it has none
    const char* unit;                 // C++ unit name, the text of the waiver reason "ported in ph_kc: <unit>"
};                                    // both functions nullptr = a kind Klipper has no module for (printer, stepper_x, ...): load_object answers None

class FactoryTable {
public:
    void add(const FactoryEntry& e);                        // throws std::logic_error on a duplicate module name
    void add_construction_hook(const char* name, int order, ConstructionFn fn);   // Printer.__init__ hooks, ascending order
    void add_early_hook(const char* name, int order, ObjectsFn fn);         // before the section loop
    void add_late_hook(const char* name, int order, ObjectsFn fn);          // after the section loop
    const FactoryEntry* find(std::string_view module) const;                // nullptr = no row
    const std::vector<FactoryEntry>& entries() const;                       // sorted by module name
    struct ConstructionHook { const char* name; int order; ConstructionFn fn; };
    struct ObjectsHook { const char* name; int order; ObjectsFn fn; };      // early and late hooks
    const std::vector<ConstructionHook>& construction_hooks() const;        // sorted by order
    const std::vector<ObjectsHook>& early_hooks() const;
    const std::vector<ObjectsHook>& late_hooks() const;
private:
    std::vector<FactoryEntry> entries_; std::vector<ConstructionHook> construction_; std::vector<ObjectsHook> early_, late_;
};
void register_core_factories(FactoryTable&);      // factories_core.cpp:   hooks gcode (construction, 10), pins (early, 10); rows board_pins, ...
void register_mcu_factories(FactoryTable&);       // factories_mcu.cpp:    hook mcu (early, 20); row mcu
void register_motion_factories(FactoryTable&);    // factories_motion.cpp: hook toolhead (late, 10); rows of §6.2
void register_io_factories(FactoryTable&);        // factories_io.cpp:     rows of §6.3
void register_misc_factories(FactoryTable&);      // factories_misc.cpp:   hook webhooks (construction, 20); rows of §6.4
const FactoryTable& full_factory_table();         // factories.cpp: the five calls above, in this order, once (function-local static)
}  // namespace ph::kc
```

The sorted order of `entries()` and the explicit `order` of hooks make the result independent of call order within a track; the five-call order is fixed so that the construction hooks run `gcode` then `webhooks`, the early hooks `pins` then `mcu` (klippy.py:39, 120). The pairing of the types and the slots: a construction hook takes a `ConstructionFn` (the `add_early_printer_objects(printer)` of `gcode` and `webhooks`, run by `Printer`'s constructor); an early or a late hook takes an `ObjectsFn` (the `add_printer_objects(config)` of `pins` and `mcu` before the section loop, of `toolhead` after it). The members are defined in `host/src/kc/printer/module.cpp`, which the base lands with real bodies (§3.1). A unit test builds a table of its own rows plus `register_core_factories` (D24); `Printer` never calls `full_factory_table()`.

### 4.4 `ph/kc/labels.h`: the label table (D41)

```cpp
#pragma once
#include <string>
#include <vector>
namespace ph::kc {
std::vector<std::string> all_labels();      // labels.cpp (frozen): the five arrays below concatenated, sorted bytewise, unique;
                                            // a text that two arrays hold is a failure of core_skeleton_links
namespace lbl { /* one constant per label text, defined in labels_<track>.h */ }
}
```

`labels_<track>.h` (`core`, `mcu`, `motion`, `io`, `misc`), each of this shape:

```cpp
#pragma once
namespace ph::kc::lbl {
inline constexpr const char* Anon = "<anon>";                                   // core array only
inline constexpr const char* ReactorCallbackInvoke = "ReactorCallback.invoke";  // core array only
inline constexpr const char* AddPrinterObjects = "add_printer_objects";         // core array: produced by modules of several tracks
inline constexpr const char* AddEarlyPrinterObjects = "add_early_printer_objects";   // core array: likewise
inline constexpr const char* LoadConfig = "load_config";                        // core array: likewise
inline constexpr const char* LoadConfigPrefix = "load_config_prefix";           // core array: likewise
inline constexpr const char* const kLabelsCore[] = { Anon, ReactorCallbackInvoke, AddPrinterObjects, AddEarlyPrinterObjects, LoadConfig, LoadConfigPrefix /* , the rest of the track's labels */ };
}
```

Rules (K2, F05):

- One constant per distinct label text. The identifier is made from the text: every non-alphanumeric character is dropped, and the first letter of the text and every letter that follows a dropped character is upper-cased, the other letters unchanged (`Printer._read_config` -> `PrinterReadConfig`; `<anon>` -> `Anon`; `ReactorCallback.invoke` -> `ReactorCallbackInvoke`; `MCU._mcu_identify` -> `MCUMcuIdentify`; `ToolHead.__init__` -> `ToolHeadInit`; `load_config_prefix` -> `LoadConfigPrefix`). Two different texts that give one identifier are a compile error in `ph::kc::lbl`; the second takes a `2` as its last character (none is expected).
- A text is owned by the track that owns the Python class (`MCU.*` mcu; `ToolHead.*`, `GCodeMove.*` motion; `PrinterHeaters.*` io; `GCodeMacro.*` misc). A text that the Python modules of MORE THAN ONE track produce lives in `labels_core.h` and nowhere else, and the other tracks include that header and never define it, because two definitions of one text are two identical `lbl::` identifiers (a redefinition error in `labels.cpp`) and two array entries (a `core_skeleton_links` failure). The shared texts are the module-level function names `add_printer_objects` (`pins`: core, `mcu`: mcu, `toolhead` and `kinematics/extruder`: motion; `K/pins.py:137`, `mcu.py:1013`, `toolhead.py:676`, `kinematics/extruder.py:305`), `add_early_printer_objects` (`gcode`: core, `webhooks`: misc; `K/gcode.py:466`, `webhooks.py:551`), `load_config` and `load_config_prefix` (module-level functions of many `extras/` modules: the `by` of the hits that io's default sensors and the 8 thermistors write, and of the `system_stats` add of misc's `statistics`); the base seeds them in `kLabelsCore` (T0.10a) and adds every further shared text that the label inventory of T0.14 shows. A module-level name that one track's module alone produces (`lookup_tmc_uart_mutex`, `lookup_display_templates`, `lookup_template_eval`: io) is that track's.
- Every registration site of a unit passes one of these constants as its `owner` or `by`. The skeleton seeds each array with one real label so that none is empty (core: `<anon>`, `ReactorCallback.invoke` and the four shared texts above; mcu: `MCU._mcu_identify`; motion: `ToolHead.__init__`; io: `PrinterHeaters.load_config`; misc: `GCodeMacro.cmd`). `core_skeleton_links` walks the five arrays and fails with `label '<text>' is held by <array> and <array>` when a text is in two of them.
- The label of a registered callable follows D41 (the rule is `hooks.label`, `hooks.py:100-112`). The E rows of the 32 references UP TO THEIR `config_end` ROW are the oracle: G4 stage `labels` (§8) fails when such a label is not in `all_labels()` (`kc_cmp.py labels --cut config`, §5.5). Labels that occur only after the cut (`ToolHead._priming_handler`, registered and updated by the EOF-restart tail: rows 763-769 of the old c00 tape, F4 A1.2, `K/toolhead.py:395-402`; `TMCErrorCheck._do_periodic_check`, registered by the first driver enable of the scenarios that move, F2b 3.11; the other tail labels) are outside plan 2's table, because no config-phase code registers them: the plan that ports their registration site adds them and drops `--cut config` from its `labels` run. The inventory of T0.14 (the labels of `labels --cut config`, each with its owner array by the rules above) tells every track which constants its array needs.

### 4.5 `ph/kc/events.h`: `EventBus` (D26, klippy.py:220-223)

```cpp
#pragma once
#include <functional>
#include <string>
#include <vector>
#include <ph/kc/reactor.h>          // Value
namespace ph::kc {
namespace chan { class EventLog; }
struct EventArgs {                   // the *params of send_event: numbers and strings in `values`, an object by address in `object` (non-owning)
    std::vector<Value> values;       // e.g. toolhead:sync_print_time -> {curtime, est_print_time, print_time} as doubles
    void* object = nullptr;          // stepper:sync_mcu_position(stepper) and the like (per-event table in each plan that sends one)
};
using EventFn = std::function<void(const EventArgs&)>;
class EventBus {
public:
    explicit EventBus(chan::EventLog& log);
    // E row `event_handler {event, owner}`, then append (setdefault(event, []).append, klippy.py:220)
    void register_handler(const std::string& event, const char* owner, EventFn fn);
    // klippy.py:221-223: E row `send_event {event, handlers}` (the owners at call time, registration order), then every handler in order.
    // The list is the LIVE list: iterate by index and re-read the size, so a handler appended during the pass is called in it; an exception
    // from a handler propagates and the rest do not run. For the three events of records_invoke an `invoke` row precedes each call.
    void send(const std::string& event, const EventArgs& args = {});
    // the loops of klippy.py:132-135 (connect) and :161-164 (ready): live list; before each handler `keep_going()` is asked and false ends the
    // loop (the Python's `if self.state_message is not message_startup: return`); an `invoke` row precedes each call (no send_event row).
    void run_loop(const std::string& event, const std::function<bool()>& keep_going);
    size_t count(const std::string& event) const;
    std::vector<std::string> owners(const std::string& event) const;
    static bool records_invoke(const std::string& event);   // true for klippy:mcu_identify, klippy:connect, klippy:ready only (D26)
};
}
```

### 4.6 `ph/kc/registry.h`: `ModuleRegistry` (klippy.py:70-113)

```cpp
#pragma once
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include <ph/kc/module.h>
namespace ph::kc {
struct ObjectEntry { std::string name; ModulePtr obj; };     // obj == nullptr is Python None (module-only sections: adc_temperature, thermistor <name>, ...)
class ModuleRegistry {
public:
    bool contains(std::string_view name) const;
    // printer.add_object: appends; throws ConfigError("Printer object '<name>' already created") (klippy.py:73). No E row (Printer writes it).
    void add(const std::string& name, ModulePtr obj);
    // self.objects[name] = obj (klippy.py:112, :115): inserts at the end or replaces IN PLACE. No error, no E row.
    void set(const std::string& name, ModulePtr obj);
    ModulePtr get(std::string_view name) const;               // nullptr when absent OR None: use contains() to tell
    const std::vector<ObjectEntry>& entries() const;          // insertion order = printer.objects order
    // lookup_objects(module=...) (klippy.py:81-89): the entry named `module` first when present, then the names that start with module + ' ', in order
    std::vector<ObjectEntry> with_module_prefix(std::string_view module) const;
    std::set<std::string> names() const;                      // the exact registered names (check_unused, C17)
    static const char* class_of(const ObjectEntry& e);        // e.obj->class_label(), "NoneType" for nullptr
};
}
```

### 4.7 `ph/kc/hostenv.h`: `HostEnv` and `FixedHostEnv` (D12, D34, D43)

```cpp
#pragma once
#include <string>
#include <string_view>
#include "ph/cfg/vfs.h"
namespace ph::kc {
class HostEnv {                                        // everything a constructor touches outside the config; the ESP has its own in stage 4
public:
    virtual ~HostEnv() = default;
    virtual std::string home() const = 0;              // HOME for os.path.expanduser; "/home/pi" in kc_run (C12)
    virtual ph::cfg::Vfs& vfs() = 0;                   // the config tree and the save_variables file (read with FileSource, created with FileSink)
    virtual bool read_proc_meminfo(std::string& out) = 0;                                   // PrinterSysStats.__init__ (statistics.py:15-18); false = cannot open
    virtual bool read_host_temperature(const std::string& path, std::string& out) = 0;      // Temperature_HOST (not reached in file mode)
    // os.path.expanduser: "~" or a text that starts "~/" becomes home() + the rest; every other text is returned unchanged
    std::string expanduser(std::string_view path) const;
};
}
```

`host/include/ph/kc/fixed_hostenv.h` (PC only, library `ph_kc_runpc`): `class FixedHostEnv : public HostEnv { public: explicit FixedHostEnv(const std::string& pi_dir); ... }`: `home()` is `"/home/pi"`, `vfs()` has `DirBackend(pi_dir)` mounted at `/home/pi` with the backend as its sink too (symbolic links are followed: the `RatOS` directory of the private home is a link, D34), `read_proc_meminfo` returns true with an empty text, `read_host_temperature` returns false. Tests may use any `HostEnv` of their own.

### 4.8 `ph/kc/config.h` and `configfile.h`: config getters and `configfile` (D11, D17, D25)

```cpp
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "ph/cfg/wrapper.h"
#include <ph/kc/pyval.h>
namespace ph::kc {
class Printer;
// Klipper's ConfigWrapper (configfile.py:18-141) for kc code. A thin layer over ph::cfg::ConfigWrapper (Klipper's defaults, bounds, recording, texts,
// verified by the loader's gates, docs/dev/config-loader-as-built.md): every getter forwards and returns the library's PyVal unchanged; a ph::cfg::ConfigError becomes kc::ConfigError with
// the same text (translate_errors). Defaults are typed literals (D16). Readers of the access tracker: none; `note_valid = false` reads record nothing.
class Config {
public:
    Config(Printer& printer, ph::cfg::ConfigWrapper wrapper);
    Printer& get_printer() const;                           // config.get_printer()
    const std::string& get_name() const;
    PyVal get(std::string_view option, const Dflt& d = std::nullopt, bool note_valid = true);
    PyVal getint(std::string_view option, const Dflt& d = std::nullopt, std::optional<PyNum> minval = {}, std::optional<PyNum> maxval = {}, bool note_valid = true);
    PyVal getfloat(std::string_view option, const Dflt& d = std::nullopt, std::optional<PyNum> minval = {}, std::optional<PyNum> maxval = {},
                   std::optional<PyNum> above = {}, std::optional<PyNum> below = {}, bool note_valid = true);
    PyVal getboolean(std::string_view option, const Dflt& d = std::nullopt, bool note_valid = true);
    PyVal getchoice(std::string_view option, const std::vector<std::pair<PyVal, PyVal>>& choices, const Dflt& d = std::nullopt, bool note_valid = true);
    PyVal getlists(std::string_view option, const Dflt& d, const std::vector<std::string>& seps, std::optional<int> count, ElemKind elem, bool note_valid = true);
    PyVal getlist(std::string_view option, const Dflt& d = std::nullopt, std::string sep = ",", std::optional<int> count = {}, bool note_valid = true);
    PyVal getintlist(std::string_view option, const Dflt& d = std::nullopt, std::string sep = ",", std::optional<int> count = {}, bool note_valid = true);    // getlists(..., ElemKind::Int)
    PyVal getfloatlist(std::string_view option, const Dflt& d = std::nullopt, std::string sep = ",", std::optional<int> count = {}, bool note_valid = true);  // ElemKind::Float
    Config getsection(std::string_view name) const;         // no existence check
    bool has_section(std::string_view name) const;          // records nothing (F2a 7 item 15)
    std::vector<Config> get_prefix_sections(std::string_view prefix) const;
    std::vector<std::string> get_prefix_options(std::string_view prefix) const;
    void deprecate(std::string_view option, std::optional<std::string> value = {});
    ph::cfg::ConfigWrapper& raw();                          // for ph_cfg functions that take a ConfigWrapper (load_mcu, load_board_pins, read_macro_spec)
};
}
```

Behaviour and texts (Klipper's `_get_wrapper`, `K/configfile.py:29-118`; produced by `ph::cfg`, which the loader's gates verified, and pinned again for the kc layer by the test `core_config_texts_and_recording`): option absent -> the default as given (never bound-checked), recorded unless `note_valid` is false or the default is `None`; option absent without a default -> `Option '<o>' in section '<s>' must be specified`; a parse failure -> `Unable to parse option '<o>' in section '<s>'`; the value is recorded BEFORE the bound checks, which run in the order `minval`, `maxval`, `above`, `below` with `Option '<o>' in section '<s>' must have minimum of <n>`, `... must have maximum of <n>`, `... must be above <n>`, `... must be below <n>` (`<n>` as Python prints the bound: `3.0`, `6`); `getchoice` records the choice KEY and uses `getint` when the first key is an int; an invalid choice -> `Choice '<c>' for option '<o>' in section '<s>' is not a valid choice`; a list of the wrong length -> `Option '<o>' in section '<s>' must have <n> elements`; `getsection` of a missing section is not an error, `get_prefix_options` of a missing section -> `No section: '<name>'`. `printer.config_error` texts of the registry: `Printer object '<n>' already created`, `Unknown config object '<n>'`, `Unable to load module '<section>'`; of `check_unused`: `Section '<s lower-cased>' is not a valid config section`, `Option '<o>' is not valid in section '<s lower-cased>'`.

```cpp
// configfile.h
#pragma once
#include <memory>
#include <vector>
#include "ph/cfg/loader.h"
#include "ph/cfg/validate.h"
#include <ph/kc/config.h>
#include <ph/kc/module.h>
namespace ph::kc {
struct SettingLine { std::string section, option; PyVal value; size_t access_index; bool in_file; };   // one line of settings.jsonl (§5.2)

class ConfigFileObject : public Module {                    // PrinterConfig + ConfigAutoSave + ConfigValidate of configfile.py; registry name "configfile"
public:
    static constexpr const char* kLabel = "PrinterConfig";
    // PrinterConfig.__init__ (configfile.py:466-474) and ConfigAutoSave.__init__: registers SAVE_CONFIG through printer.gcode() with owner
    // "ConfigAutoSave.cmd_SAVE_CONFIG" and help "Overwrite config file and restart" (E row). The command body is a shell (NotPortedError, plan 4).
    ConfigFileObject(Printer& printer, std::shared_ptr<const ph::cfg::Loaded> loaded);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    // read_main_config (configfile.py:482-489): the root wrapper named "printer" over loaded->config, sharing tracker() and deprecations().
    Config read_main_config();
    // klippy.py:127 (check_unused_options): throws ConfigError with Klipper's FIRST problem (Diag::klipper_first of ph::cfg::check_unused; text with the
    // section lower-cased, "Section '<s>' is not a valid config section" / "Option '<o>' is not valid in section '<s>'"). `objects` = Printer's registry names
    // exactly as registered (C17). On success: copies tracker().items() (the flat access order) BEFORE the call, builds settings() from the grouped output of
    // ph::cfg::check_unused (grouped order, first-access index = position in the flat copy, in_file = §5.2 rule, read from loaded().config: a section of
    // ConfigStore::sections() whose ascii-lower-cased name is `sec` and for which ConfigStore::has_option(name, opt) holds), then calls tracker().clear() as Klipper does.
    void check_unused_options(Config& root);
    ph::cfg::AccessTracker& tracker();
    ph::cfg::DeprecationLog& deprecations();
    const ph::cfg::Loaded& loaded() const;
    const std::vector<SettingLine>& settings() const;       // empty until check_unused_options succeeded
    void runtime_warning(std::string msg);                  // configfile.py:499-503
    void deprecate(std::string section, std::string option, std::optional<std::string> value, std::string msg);   // :504-519
};
}
```

---

### 4.9 `ph/kc/chips.h`: `ChipRegistry` (pins.py:60-138, D17)

```cpp
#pragma once
#include <map>
#include <memory>
#include <optional>
#include <string>
#include "ph/cfg/pins.h"
#include <ph/kc/module.h>
namespace ph::kc {
class PinObject { public: virtual ~PinObject() = default; };     // what chip.setup_pin returns (McuEndstop, McuDigitalOut, McuPwm, McuAdc, the probe's endstop wrapper)
class PinChip;
struct KcPinParams {                  // the params dict of pins.py: chip, chip_name, pin, invert, pullup, share_type, and a free slot
    ph::cfg::PinParams p;             // chip_name, pin, invert (0/1), pullup (0, 1 or -1), share_type
    PinChip* chip = nullptr;
    std::shared_ptr<void> user;       // params['class'] (tmc_uart.py:191-206, stepper_enable.py:32-41): shared by every user of the pin
};
class PinChip {
public:
    virtual ~PinChip() = default;
    virtual std::shared_ptr<PinObject> setup_pin(const std::string& pin_type, KcPinParams& params) = 0;
};
class ChipRegistry : public Module {   // PrinterPins, registry name "pins"
public:
    static constexpr const char* kLabel = "PrinterPins";
    explicit ChipRegistry(ph::cfg::PinSpace& space);          // the PinSpace belongs to Printer (member), not to the registry
    const char* class_label() const override { return kLabel; }
    ph::cfg::PinSpace& space();
    // pins.py:126-131: PinSpace::register_chip (throws PinError "Duplicate chip name '%s'") plus the object. Chips that modules register
    // (tmc2209_<stepper>, probe) are ChipKind::Virtual; [mcu] chips are registered by ph::cfg::load_mcu and attached afterwards.
    void register_chip(const std::string& name, PinChip* chip, ph::cfg::ChipKind kind = ph::cfg::ChipKind::Virtual);
    void attach_chip(const std::string& name, PinChip* chip);
    PinChip* chip(const std::string& name) const;              // nullptr if none
    // pins.py:96-113: the checks and texts of PinSpace::lookup_pin (PinError); the returned record is the SAME object for every user of a shared
    // pin (key "<chip_name>:<pin>" as written, aliases not resolved, P1-level rule of pins.cpp:33), so `user` set by the first user is seen by the second.
    KcPinParams& lookup_pin(const std::string& desc, bool can_invert = false, bool can_pullup = false, std::optional<std::string> share_type = std::nullopt);
    KcPinParams parse_pin(const std::string& desc, bool can_invert = false, bool can_pullup = false) const;   // pins.py:67-95; no side effect (the rail calls it before setup_pin)
    std::shared_ptr<PinObject> setup_pin(const std::string& pin_type, const std::string& desc);   // pins.py:114-118: can_invert for endstop/digital_out/pwm, can_pullup for endstop; then chip->setup_pin
    void reset_pin_sharing(const KcPinParams& params);
    void allow_multi_use_pin(const std::string& desc);
    ph::cfg::PinResolver& get_pin_resolver(const std::string& chip_name);   // PinError "Unknown chip name '%s'"
};
}
```

### 4.10 `ph/kc/gcode_object.h`: `GCodeDispatch` and `GCodeIo` (gcode.py:91-113, 370-390)

```cpp
#pragma once
#include <optional>
#include <string>
#include "ph/gcode_rt/registry.h"
#include "ph/gcode_rt/runtime.h"
#include "ph/gcode_rt/status.h"
#include <ph/kc/module.h>
namespace ph::kc {
class GCodeDispatch : public Module {      // registry name "gcode"; wraps ph::gc::GCodeRuntime and its RuntimeHost (K channel, Reactor clock, Printer state text)
public:
    static constexpr const char* kLabel = "GCodeDispatch";
    // GCodeDispatch.__init__: (1) printer.register_event_handler klippy:ready, klippy:shutdown, klippy:disconnect with owners
    // GCodeDispatch._handle_ready, ._handle_shutdown, ._handle_disconnect (old rows 1-3); (2) construct the GCodeRuntime (its 8 builtins register with no row), install the
    // A7 listener; (3) write the 8 `gcode_cmd register` rows M110 M112 M115 RESTART FIRMWARE_RESTART ECHO STATUS HELP with owners GCodeDispatch.cmd_<NAME> (old rows 4-11).
    // _handle_ready body: runtime().set_ready() (the K row "// Klipper state: Ready"); _handle_shutdown: runtime().shutdown(msg); _handle_disconnect: NotPortedError plan 4.
    explicit GCodeDispatch(Printer& printer);
    const char* class_label() const override { return kLabel; }
    ph::gc::GCodeRuntime& runtime();
    ph::gc::CommandRegistry& registry();
    ph::gc::StatusRegistry& status();
    // gcode.py:122-146. The E row is written AFTER a successful registration, owner = the label of fn. Errors: the library's ConfigError texts as kc::ConfigError.
    void register_command(const std::string& cmd, const char* owner, ph::gc::Handler fn, bool when_not_ready = false,
                          std::optional<std::string> desc = std::nullopt);
    // register_command(cmd, None): erases cmd from both tables and returns the READY entry (nullopt: nobody had it). E row `unregister`, owner = the label of the
    // removed handler, or null when nobody had it. The label is remembered for the put_command that follows.
    std::optional<ph::gc::Entry> take_command(const std::string& cmd);
    // register_command(cmd, prev) with a taken entry (never when_not_ready); E row `register`, owner = the label of the entry that was taken.
    void put_command(const std::string& cmd, ph::gc::Entry e);
    // gcode.py:147-162: the first value of a key registers cmd (E row `register`, owner "<anon>": the Python registers a lambda); later values add no row.
    void register_mux_command(const std::string& cmd, const std::string& key, std::optional<std::string> value, ph::gc::Handler fn,
                              std::optional<std::string> desc = std::nullopt);
    void respond_raw(const std::string& text);                        // K channel (the RuntimeHost)
    void respond_info(const std::string& msg, bool log = true);
    // Registrations made INSIDE ph_gcode_rt calls (MacroStore::load_macro and load_delayed register aliases, muxes and the renames) reach the E log through the A7 listener.
    // The four wrappers above (register_command, take_command, put_command, register_mux_command) write their own row and MUTE the listener (a depth counter) while they
    // call the registry, so a direct registration writes exactly one `gcode_cmd` row; the listener serves only registrations made inside library calls.
    // An OwnerScope sets the owner label the listener uses for every `register` or `put` it sees until the scope ends (GCodeMacro.cmd around load_macro, ...);
    // set_name_label fixes a label for one command name for good (SET_GCODE_VARIABLE and UPDATE_DELAYED_GCODE: "<anon>").
    class OwnerScope { public: OwnerScope(GCodeDispatch& g, const char* label); ~OwnerScope(); };
    void set_name_label(const std::string& cmd, const char* label);
};
class GCodeIo : public Module {            // registry name "gcode_io"; a shell in plan 2 (the fd, chunking and the EOF restart are plan 4)
public:
    static constexpr const char* kLabel = "GCodeIO";
    explicit GCodeIo(Printer& printer);    // registers klippy:ready and klippy:shutdown with owners GCodeIO._handle_ready, GCodeIO._handle_shutdown (old rows 12-13); both bodies empty
    const char* class_label() const override { return kLabel; }
};
}
```

### 4.11 `ph/kc/printer.h`: `Printer`, `StartArgs`, `Recorders` (klippy.py:28-227, D9, D32, D33, D35)

```cpp
#pragma once
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "ph/cfg/loader.h"
#include "ph/cfg/pins.h"
#include <ph/kc/chan_e.h>
#include <ph/kc/chan_k.h>
#include <ph/kc/chips.h>
#include <ph/kc/configfile.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/hostenv.h>
#include <ph/kc/mcu_msg.h>
#include <ph/kc/module.h>
#include <ph/kc/reactor.h>
#include <ph/kc/registry.h>
namespace ph::kc {
struct StartArgs {                         // start_args (klippy.py:284-302)
    bool debuginput = true;                // file input: every non-ready state requests error_exit (klippy.py:60-62)
    std::map<std::string, std::string, std::less<>> dictionary_json;   // the dictionary file bytes by MCU name: "" = main (`-d path`), "rpi" = `-d rpi=path`
};
struct Recorders {                         // what a run records; owned by the caller of Printer, outlives it
    chan::EventLog events;                 // channel E
    chan::KLog k;                          // channel K
    struct Mcu { std::string name; std::unique_ptr<RecordingSink> sink; };
    std::vector<Mcu> mcus;                 // creation order: main, then each `mcu <name>` section in file order
    RecordingSink& new_sink(const std::string& mcu_name);   // one sink per MCU (SPEC 5.4.3); command-queue ordinals are per sink (D30)
};
class Printer {
public:
    static const char* const kMessageReady;     // "Printer is ready"
    static const char* const kMessageStartup;   // "\nPrinter is not ready\nThe klippy host software is attempting to connect.  Please\nretry in a few moments.\n"
    static const char* const kMessageRestart;   // "\nOnce the underlying issue is corrected, use the \"RESTART\"\ncommand to reload the config and restart the host software.\nPrinter is halted\n"
    // Printer.__init__ (klippy.py:28-40), in this order: register_callback(connect body) (E row `timer register ReactorCallback.invoke`), state = startup,
    // the construction hooks of the table in order (gcode, then webhooks: old rows 1-13). `loaded` has been classified (§4.14) and its report is loaded().
    Printer(Reactor& reactor, HostEnv& env, const FactoryTable& factories, Recorders& rec, StartArgs args, std::shared_ptr<const ph::cfg::Loaded> loaded);
    ~Printer();
    Printer(const Printer&) = delete; Printer& operator=(const Printer&) = delete;
    Reactor& reactor();  HostEnv& env();  Recorders& recorders();  const StartArgs& start_args() const;  const FactoryTable& factories() const;
    GCodeDispatch& gcode();  ChipRegistry& pins();  ConfigFileObject& configfile();     // throw KcError until the object exists
    ModuleRegistry& registry();  EventBus& events();  chan::EventLog& event_log();
    ph::cfg::PinSpace& pin_space();                                                     // member; ChipRegistry wraps it
    // ---- the registry (klippy.py:70-113) ----
    void add_object(const std::string& name, ModulePtr obj, const char* by);           // E row `add_object` after success; ConfigError "Printer object '<n>' already created"
    ModulePtr lookup_object(const std::string& name);                                    // ConfigError "Unknown config object '<n>'"
    ModulePtr lookup_object(const std::string& name, std::nullptr_t);                    // the `default=None` form
    template <class T> std::shared_ptr<T> lookup_as(const std::string& name);            // lookup_object, then class_label() must equal T::kLabel (else KcError), static_pointer_cast
    std::vector<ObjectEntry> lookup_objects(const std::string& module = "");
    enum class OnMissing { Raise, ReturnNull };
    // load_object (klippy.py:90-113). Already loaded: E row `load_hit`, return it. Else E row `load_object` (name, module = ph::cfg::py_first_word, by), look the module up in the
    // table, call load_config (one word) or load_config_prefix (more words) with config.getsection(section), and registry().set the result AFTER the call returns.
    // If the section is not in the registry afterwards (no row, both functions null, or the factory threw) the `load_object` row is removed again (EventLog::drop).
    // No row / null function: OnMissing::ReturnNull returns nullptr, Raise throws ConfigError("Unable to load module '<section>'").
    ModulePtr load_object(Config& config, const std::string& section, OnMissing on_missing, const char* by);
    // A Python `printer.load_object(config, name)` site (K4): load_object(config, section, OnMissing::Raise, by) (a real row or a `load_hit` row), then the same label check
    // and cast as lookup_as. Rule for every unit (§4.17): a Python load_object is a C++ load_as or load_object (it writes a row), a Python lookup_object is a C++
    // lookup_as or lookup_object (it writes none), never the reverse.
    template <class T> std::shared_ptr<T> load_as(Config& config, const std::string& section, const char* by);
    // ---- events, timers, callbacks: units call ONLY these (D35) ----
    void register_event_handler(const std::string& event, const char* owner, EventFn fn);
    void send_event(const std::string& event, const EventArgs& args = {});
    TimerPtr register_timer(const char* owner, Reactor::TimerFn fn, double waketime = kNever);   // E `timer register`, wake = the timer's waketime after registering
    void unregister_timer(const TimerPtr& t);                      // E `timer unregister` (wake NEVER) with the owner it was registered with, then Reactor::unregister_timer
    void update_timer(const TimerPtr& t, double waketime);         // E `timer update` (wake = the new time), then Reactor::update_timer
    // reactor.register_callback: E `timer register` owner "ReactorCallback.invoke" now; the wrapped callback writes `timer unregister` first (reactor.py:41-47)
    std::shared_ptr<Completion> register_callback(Reactor::CallbackFn fn, double waketime = kNow);
    // ---- state and shutdown (klippy.py:57-69, 203-227) ----
    std::pair<std::string, std::string> get_state_message() const;     // (text, category): ready, startup, shutdown or error
    bool is_shutdown() const;
    void set_state(const std::string& msg);          // only while ready or startup; for msg != ready and debuginput also request_exit("error_exit"); Ready also marks every sink (mark_ready)
    void request_exit(const std::string& result);    // run_result set once, then reactor().end()
    void invoke_shutdown(const std::string& msg);    // no-op when already shut down; E `shutdown` row; klippy:shutdown handlers each in try (a std::exception is swallowed); then send_event klippy:notify_mcu_shutdown
    const std::string& run_result() const;
    // ---- the config phase (klippy.py:114-170) ----
    int run();                                       // reactor().run(); 0 when the config_end row was written, 4 otherwise
    bool config_done() const;
private:                                             // core-private, not interface (the other private members are the implementer's); their bodies are HO-3
    void connect();                                  // the start sequence below: the body of the callback that the constructor registers
    void read_config();                              // step 2 of the start sequence (klippy.py:114-127)
    bool config_done_ = false;
};
}
```

Core tests that pin the row rules of this class (names fixed; each builds a `TestPrinter`, §3.1): `core_printer_load_as_rows` (`load_as` of an object that is not loaded yet writes one `load_object` row and the factory's own rows, `load_as` of a loaded one writes exactly one `load_hit` row, and `lookup_as` writes none), `core_printer_load_object_drops_failed_row` (the row is removed when the section is not in the registry afterwards).

**The start sequence** (`Printer::connect`, the callback body of the constructor's `register_callback`, runs at NOW inside the dispatch fiber: D9). Normative order; every E row it causes is written by the call named:

1. (before the body) `timer unregister ReactorCallback.invoke` (row 14 of the old c00 tape; written by the wrapper of `register_callback`).
2. `read_config` (klippy.py:114-127): (a) `registry().set("configfile", ConfigFileObject(...))` (no `add_object` row: a direct store); (b) `Config config = configfile().read_main_config()`; (c) the early hooks of the table in order, each with `config` (`pins`: `add_object("pins", ChipRegistry)`; `mcu`: for the `[mcu]` section the `ClockFile` of the main sync, then `add_object("mcu", McuModel)`, then for each section of `get_prefix_sections("mcu ")` in file order the secondary `ClockFile` BEFORE its `McuModel`, then `add_object(<section>, ...)` (each `McuModel` is built with a `std::shared_ptr<ClockFile>` and owns it, §4.12; the sink of each is `recorders().new_sink(name())` and its dictionary comes from `start_args().dictionary_json` under the key `""` for the main MCU, whose `name()` is `mcu`, and under `name()` for a secondary); `[mcu rpi]` is built as a complete file-mode `McuModel` with its own sink and its own `ClockFile` (SPEC 5.4.2 calls it a bookkeeping model; it must produce the two M2 lines and the handler, timer and command-queue rows of F1 5.7 exactly, which only a complete instance does)); (d) for every `Config s : config.get_prefix_sections("")` in `sections()` order: `load_object(config, s.get_name(), OnMissing::ReturnNull, lbl::PrinterReadConfig)` (the sections `mcu` and `mcu rpi` are `load_hit` rows); (e) the late hooks (`toolhead`: `add_object("toolhead", ToolHead)`, then the extruders); (f) `configfile().check_unused_options(config)`.
3. `send_event("klippy:mcu_identify")` (E `send_event` then `invoke` rows).
4. `events().run_loop("klippy:connect", [&]{ return state is kMessageStartup; })`.
5. The four failure texts of klippy.py:136-158 (F1 2.5): `ConfigError` or `PinError` -> `set_state(what + "\n" + kMessageRestart)`; `ProtocolError` -> `set_state("Protocol error")` and `send_event("klippy:notify_mcu_error")` with values {message, what}; `McuError` -> `set_state("MCU error during connect")` and the same event; any other `std::exception` (a `NotPortedError` included) -> `set_state("Internal error during connect: " + what + "\n" + kMessageRestart)`. A failure ends the callback; with `debuginput` the run exits as `error_exit`.
6. On success: `set_state(kMessageReady)` (each sink's `mark_ready()`), then `events().run_loop("klippy:ready", [&]{ return state is kMessageReady; })`; a `std::exception` from a ready handler -> `invoke_shutdown("Internal error during ready callback: " + what)`.
7. If the state is still ready: `event_log().config_end(recorders().k.size())`, `config_done_ = true`, `request_exit("config_done")` (D32: no disconnect epilogue, no timer is run).

`Printer::run()` calls `reactor().run()` once and returns 0 when `config_done()`, else 4. `Printer` keeps one `ph::cfg::PinSpace` member, the `ModuleRegistry`, the `EventBus` (over `recorders().events`), the `FactoryTable` reference and a `TimerPtr -> owner` map for the timer rows.

### 4.12 `ph/kc/mcu_model.h`: the McuModel family; `Dictionary` amendment (D8, D30)

**Dictionary amendment** (`dictionary.h`, `dictionary.cpp`, C8; additive: no existing signature changes, `kc_p1_tests dict_` stays green). Added to `class Dictionary`:

```cpp
bool config_str(std::string_view name, std::string& out) const;      // a constant as text: a JSON string as it is, a JSON number as its integer decimal text (Python str(int)); false when absent
const std::vector<std::pair<std::string, std::string>>& constants() const;   // every `config` entry (name, text), sorted-key order (json_mini order = file order for skr2 and linux: F5 C7)
bool enum_exists(std::string_view enum_name) const;
// false when the value has NO key (enum_key answers "?<value>" there): bus.py resolve_bus_name needs the difference (`0 not in rev_enums` raises "Must specify %s on mcu '%s'")
bool enum_key_exact(std::string_view enum_name, int64_t value, std::string& out) const;
const std::map<std::string, int64_t, std::less<>>* enumeration(std::string_view enum_name) const;   // nullptr if there is no such enumeration (bus.py:10)
```

`config_num` keeps its meaning (numeric constants `CLOCK_FREQ`, `ADC_MAX`, `PWM_MAX`, `STEPPER_BOTH_EDGE`, `STATS_SUMSQ_BASE`, `SERIAL_BAUD`). The 17 string constants of `skr2.dict` (14 `BUS_PINS_*`, `MCU`, `RESERVE_PINS_crystal`, `RESERVE_PINS_serial`) and the one of `linux.dict` (`MCU`) are kept (F5 C7). Each `McuModel` owns one `Dictionary`: a run loads two (main from `StartArgs::dictionary_json[""]`, the secondary from `["rpi"]`, as `K/mcu.py:659-664`).

```cpp
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <ph/kc/chips.h>
#include <ph/kc/cmdenc.h>
#include <ph/kc/dictionary.h>
#include <ph/kc/config.h>
#include <ph/kc/chelper.h>
#include <ph/kc/mcu_msg.h>
#include <ph/kc/reactor.h>
namespace ph::kc {
class Printer; class McuModel; class McuStepper;      // McuStepper: units/stepper.h (motion)

class ClockFile {            // ClockSync (clocksync.py:13-57) and SecondarySync (:164-217), file-mode paths only
public:
    // Registers its timer through printer.register_timer: owner "ClockSync._get_clock_event" (main) or "SecondarySync._get_clock_event" (main != nullptr), wake NEVER
    // (old rows 16 and 26). `main` is the main clock of a secondary; the McuModel that is built over a ClockFile owns it (§4.12 below).
    ClockFile(Printer& printer, ClockFile* main);
    void connect_file(McuSink& sink, double mcu_freq, double eventtime);   // clock_est = (0, 0, freq); sink.set_clock_est(1e12, eventtime, 0, 0); secondary: clock_adj = (0, freq)
    // int(print_time * freq) (pynum::py_int); secondary: int((print_time - offset) * adjusted_freq). Before connect_file the main sync's freq is 1.0 (clocksync.py:19)
    // and a secondary's clock_adj is (0., 1.0) (clocksync.py:167), so its products are int(print_time) there; only McuModel::seconds_to_clock uses MCU._mcu_freq,
    // which is 0. until _mcu_identify (mcu.py:592, 806). No constructor reaches either before identify.
    int64_t print_time_to_clock(double print_time) const;
    double clock_to_print_time(int64_t clock) const;        // clock / freq (true division)
    double estimated_print_time(double eventtime) const;    // 0.0 in file mode for every MCU (mcu.py:672-675)
    double mcu_freq() const;
    [[noreturn]] void calibrate_clock(double print_time, double eventtime);   // NotPortedError("SecondarySync.calibrate_clock: plan 5"): dead code in batch (F1 0 item 7)
};

class CommandWrapper {       // serialhdl.CommandWrapper (serialhdl.py:82-96)
public:
    // msgparser.lookup_command(msgformat): ProtocolError "mcu '<name>': Unknown command: <name>" or "mcu '<name>': Command format mismatch: <given> vs <dictionary>";
    // msgtag = msgid & 0xffffffff; cq defaults to the default queue
    CommandWrapper(McuModel& mcu, const std::string& msgformat, std::optional<uint32_t> cq = std::nullopt);
    // MessageFormat.encode (PyVlq, 64-bit exact) then McuSink::send with from_python = true, min_clock and req_clock as given (the pre-clamp values, P1C amendment 31)
    void send(const std::vector<CmdValue>& data, uint64_t minclock = 0, uint64_t reqclock = 0);
    [[noreturn]] void send_wait_ack(const std::vector<CmdValue>& data, uint64_t minclock = 0, uint64_t reqclock = 0);   // NotPortedError("CommandWrapper.send_wait_ack: plan 5")
    uint32_t msgtag() const;
    uint32_t command_queue() const;
};
class QueryCommand {         // serialhdl.CommandQueryWrapper, file-output stub (SPEC 5.4.3): looks up BOTH formats like Klipper, sends nothing
public:
    QueryCommand(McuModel& mcu, const std::string& msgformat, const std::string& respformat, std::optional<int> oid = std::nullopt,
                 std::optional<uint32_t> cq = std::nullopt, bool is_async = false);
    [[noreturn]] void send(const std::vector<CmdValue>& data, uint64_t minclock = 0, uint64_t reqclock = 0);   // NotPortedError("QueryCommand.send: plan 5") (a file-mode query never returns, F1 0 item 6)
};

class McuModel : public Module, public PinChip {     // mcu.MCU; registry names "mcu" and "mcu <name>"; [mcu rpi] is a full instance (F1 5.7)
public:
    static constexpr const char* kLabel = "MCU";
    // MCU.__init__ (mcu.py:550-616). Reads: ph::cfg::load_mcu(config.raw(), pins().space()) does the tracked reads in Klipper's order and registers the chip (ph_cfg texts);
    // then `serial` and `max_stepper_error` are re-read with note_valid = false (load_mcu returns void; no tracker effect). Then: attach_chip, new_sink, the default
    // command queue is allocated FIRST (serialhdl.py:24), load_object(config, "error_mcu", ...) with by "MCU.__init__", and the six handlers are registered in this order with
    // owners MCU._firmware_restart, MCU._mcu_identify, MCU._connect, MCU._shutdown, MCU._disconnect, MCU._ready.
    // `sync` is the ClockFile that the early hook `mcu` built for this MCU (the main one, or a secondary one that points at the main one); the McuModel OWNS it.
    McuModel(Printer& printer, Config& config, std::shared_ptr<ClockFile> sync);
    const char* class_label() const override { return kLabel; }
    ClockFile& clock();                                                  // the owned ClockFile
    // ---- config API (mcu.py:850-903, 960-965) ----
    // Section name without the "mcu " prefix: "mcu" for the main section (mcu.py:554-556). Recorders::Mcu::name and new_sink use it as it is; StartArgs::dictionary_json
    // is keyed "" for the main MCU and by name() for every other one ("rpi"), and run_config_phase (§4.14) applies the same mapping when it writes m and m2.
    const std::string& name() const;
    int create_oid();                                                    // _oid_count += 1; return _oid_count - 1
    void register_config_callback(std::function<void()> cb);
    void add_config_cmd(std::string cmd, bool is_init = false, bool on_restart = false);   // is_init wins over on_restart
    int64_t get_query_slot(int oid);                                     // print_time_to_clock(int(0. + 1.5)) + seconds_to_clock(oid * .01): oid * .01 FIRST, then * freq, then int()
    int64_t seconds_to_clock(double t);                                  // int(t * mcu_freq) through pynum::py_int; mcu_freq is 0 before identify
    int64_t print_time_to_clock(double print_time);
    double clock_to_print_time(int64_t clock);
    double estimated_print_time(double eventtime);                       // 0.0 (file mode)
    uint32_t alloc_command_queue();                                      // this MCU's sink queue ordinal
    CommandWrapper lookup_command(const std::string& msgformat, std::optional<uint32_t> cq = std::nullopt);
    std::optional<CommandWrapper> try_lookup_command(const std::string& msgformat);   // nullopt on ProtocolError
    QueryCommand lookup_query_command(const std::string& msgformat, const std::string& respformat, std::optional<int> oid = std::nullopt,
                                      std::optional<uint32_t> cq = std::nullopt, bool is_async = false);
    void request_move_queue_slot();                                      // _reserved_move_slots += 1
    void register_stepqueue(chelper::StepCompress* sc);                  // appended in McuStepper construction order
    void register_flush_callback(std::function<void(double flush_time, uint64_t clear_history_clock)> cb);
    void flush_moves(double print_time, double clear_history_time);      // real (ToolHead._advance_flush_time calls it in the cut): steppersync_flush through chelper::StepperSync; McuError "Internal error in MCU '<name>' stepcompress" on a non-zero return
    bool is_fileoutput() const;                                          // true
    const Dictionary& dictionary() const;                                // empty until _mcu_identify
    double get_constant_float(const std::string& name);                  // ProtocolError "mcu '<n>': Firmware constant '<c>' not found" / "Unable to parse firmware constant <c>: <text>"
    int64_t get_constant_int(const std::string& name);
    std::optional<std::string> get_constant(const std::string& name);   // text; nullopt = absent (the `default=None` form)
    RecordingSink& sink();  chelper::SinkQueue& sink_queue();
    // PinChip (mcu.py:844-849): endstop -> McuEndstop, digital_out -> McuDigitalOut, pwm -> McuPwm, adc -> McuAdc; else PinError("pin type <t> not supported on mcu")
    std::shared_ptr<PinObject> setup_pin(const std::string& pin_type, KcPinParams& params) override;
};

class McuTrsync {           // mcu.MCU_trsync (mcu.py:105-171); not in the registry
public:
    McuTrsync(McuModel& mcu, chelper::TrDispatch& dispatch);   // create_oid, alloc_command_queue, register_config_callback, klippy:shutdown handler "MCU_trsync._shutdown" (shell, plan 4); the callback does config_trsync, the restart trsync_start, five lookups on its own queue (the fourth a query lookup), three unqueued tag lookups and trdispatch_mcu_alloc (F1 5.3)
    McuModel& get_mcu();
    int get_oid() const;
    uint32_t get_command_queue() const;
    void add_stepper(McuStepper& stepper);                     // skips a stepper already in the list (mcu.py:132-135)
    std::vector<McuStepper*> get_steppers() const;
    [[noreturn]] void start(double print_time, double report_offset, std::shared_ptr<Completion> trigger_completion, double expire_timeout);   // mcu.py:191; NotPortedError("MCU_trsync.start: plan 3"); set_home_end_time and stop likewise
};
class TriggerDispatch {      // mcu.py:226-285
public:
    explicit TriggerDispatch(McuModel& mcu);      // trdispatch_alloc (chelper::TrDispatch), then McuTrsync(mcu, *this): oid, command queue, callback, klippy:shutdown handler "MCU_trsync._shutdown"
    int get_oid() const; uint32_t get_command_queue() const;
    // the per-MCU trsync lookup (mcu.py:240-255): the McuTrsync whose MCU is the stepper's, else a NEW McuTrsync for that MCU (own oid, command queue, config callback
    // and klippy:shutdown handler, appended to the list), then McuTrsync::add_stepper; ConfigError("Multi-mcu homing not supported on multi-mcu shared axis") when a
    // `stepper_*` name has a same-axis stepper (the first 9 characters of the name) in another trsync's list
    void add_stepper(McuStepper& stepper);
    std::vector<McuStepper*> get_steppers() const;
    [[noreturn]] void start(double print_time);   // NotPortedError("TriggerDispatch.start: plan 3"); wait_end, stop likewise
};
class McuEndstop : public PinObject {            // mcu.MCU_endstop (mcu.py:287-353)
public:
    McuEndstop(McuModel& mcu, KcPinParams& params);   // create_oid FIRST, register_config_callback, THEN TriggerDispatch (oid N endstop, N + 1 trsync)
    McuModel& get_mcu(); void add_stepper(McuStepper& stepper); std::vector<McuStepper*> get_steppers() const;
    // _build_config (callback): config_endstop oid=%d pin=%s pull_up=%d; add_config_cmd("endstop_home oid=%d clock=%d ... trsync_oid=0 trigger_reason=0", on_restart=True); two lookups on the trsync queue
    [[noreturn]] void home_start(double print_time, double sample_time, int sample_count, double rest_time, bool triggered = true);   // NotPortedError plan 3; home_wait, query_endstop likewise
};
class McuDigitalOut : public PinObject {         // mcu.MCU_digital_out (mcu.py:355-396)
public:
    McuDigitalOut(McuModel& mcu, KcPinParams& params);   // registers its callback; start = shutdown = invert; max_duration 2.
    McuModel& get_mcu(); void setup_max_duration(double max_duration);
    void setup_start_value(double start_value, double shutdown_value);   // mcu.py:370
    // _build_config: texts and order of F1 5.3: pins.error "Pin with max duration must have start value equal to shutdown value" / "Digital pin max duration too large", request_move_queue_slot, create_oid, config_digital_out, update_digital_out (on_restart), alloc_command_queue, lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%u")
    [[noreturn]] void set_digital(double print_time, int value);   // NotPortedError plan 4
};
class McuPwm : public PinObject {                // mcu.MCU_pwm (mcu.py:398-483)
public:
    McuPwm(McuModel& mcu, KcPinParams& params);
    McuModel& get_mcu(); void setup_max_duration(double max_duration);
    void setup_cycle_time(double cycle_time, bool hardware_pwm = false);
    void setup_start_value(double start_value, double shutdown_value);   // mcu.py:419
    // _build_config: alloc_command_queue FIRST, _last_clock = print_time_to_clock(0. + .200), software branch (config_digital_out, set_digital_out_pwm_cycle, init queue_digital_out) or hardware branch (config_pwm_out with the %d of floats, PWM_MAX): F1 5.3
    [[noreturn]] void set_pwm(double print_time, double value);   // mcu.py:476; NotPortedError plan 4
};
class McuAdc : public PinObject {                // mcu.MCU_adc (mcu.py:485-541)
public:
    McuAdc(McuModel& mcu, KcPinParams& params);
    McuModel& get_mcu();
    void setup_adc_sample(double sample_time, int sample_count, double minval = 0., double maxval = 1., int range_check_count = 0);   // mcu.py:499: sample_count is required
    void setup_adc_callback(double report_time, std::function<void(double read_time, double read_value)> callback);
    // _build_config: no oid when sample_count is 0; create_oid, config_analog_in oid=%d pin=%s, clock = get_query_slot(oid), ADC_MAX through get_constant_float, min and max samples through pynum::py_int (the math.ceil site through py_int of std::ceil), the init query_analog_in line
    [[noreturn]] void handle_analog_in_state(const std::vector<Value>& response);   // NotPortedError("MCU_adc._handle_analog_in_state: plan 4")
};
}
```

Signatures. Every public signature of this section follows the pinned Klipper exactly (parameter lists and defaults: `K/mcu.py`, `serialhdl.py`); a parameter that the pinned code does not have is not declared (a later Klipper's `is_static` or `cycle_time` is not in this pin), and a parameter it requires has no default (`sample_count`, `report_offset`). Test pinned by name (K6): `mcu_trigger_dispatch_second_mcu` (a stepper of a second MCU makes `TriggerDispatch::add_stepper` build an extra `McuTrsync` with its own oid, command queue, config callback and shutdown handler, and a same-axis `stepper_*` pair on two MCUs throws the shared-axis text).

Contract details the `mcu` track must keep (all from F1 5, measured on `[c00]`, checked line by line by F1): `_mcu_identify` (F1 5.4: debug files and the dictionary from `StartArgs`, `ClockFile::connect_file`, reserved pins in the dictionary's key order, `CLOCK_FREQ`, the lookups of `emergency_stop`, `reset`, `config_reset`, the `STEPPER_BOTH_EDGE` constant is read later by the stepper); `_connect` (F1 5.5: `get_config` lookups first, then `_send_config(None)` with the order callbacks -> `allocate_oids` at index 0 -> pin rewrite of config, restart, init lists in that order via `PinResolver::update_command` -> `crc32_update(0, text)` over `"\n".join(config_cmds)` -> `finalize_config crc=%d` appended unresolved -> send the config list then the init list with `CommandEncoder::create_command` and `McuSink::send` on the default queue; then `steppersync_alloc` and `steppersync_set_time(0., freq)`; `ProtocolError` from an unknown pin enumeration key is a `ConfigError("Pin '<v>' is not a valid pin name on mcu '<n>'")`). Three facts of `K/mcu.py` and `serialhdl.py` that the sequence must also keep (K8): (1) the loop `for cb in self._config_callbacks: cb()` runs over the LIVE list (`mcu.py:678-679`), so the C++ loop iterates by index and re-reads the size, and a callback that registers another callback has it called in the same pass; (2) in file mode `_send_get_config` answers `{is_config 0, move_count 500, crc 0}` (`mcu.py:717-722`), so `move_count < reserved_move_slots` throws `McuError("Too few moves available on MCU '<n>'")` (`mcu.py:761-762`) and `steppersync_alloc` receives `move_count - reserved_move_slots` (`mcu.py:763-768`); (3) the config and init lines are sent by `SerialReader.send(msg)`, which is `raw_send(cmd, 0, 0, default queue)` (`serialhdl.py:256-258`), so each is a `McuSink::send` with `from_python` true and `min_clock` = `req_clock` = 0 (non-null zeros, which the PH3 rule of §5.5 compares); `_ready` returns at once in file mode; `_shutdown`, `_disconnect`, `_firmware_restart` are shells (plan 4 and 5). The sink's `Dictionary` for the rpi MCU is the linux dictionary: `allocate_oids count=0` encodes `0800`, `finalize_config crc=3912464276` encodes `068ec9cdef14` (ids 8 and 6 in both dictionaries, F5 C7).

### 4.13 Channel writers: `chan_json.h`, `chan_e.h`, `chan_k.h`, `chan_cfg.h` (D5, D25, D26)

All writers are byte-compatible with `hooks.py` (`json.dumps(obj, separators=(',',':'), ensure_ascii=True)`, one object per line, `\n`, keys in the order of §5). The M and M2 writer is the existing `write_m_jsonl` (`chan_m.h`) and does not change. No file here is named `chan_m.cpp`. Everything in the four headers is in namespace `ph::kc::chan`.

```cpp
// chan_json.h
namespace ph::kc::chan {
void json_str(std::string& out, std::string_view utf8);      // appends json.dumps(s, ensure_ascii=True): quotes; only \" \\ \n \r \t \b \f get short escapes; every other code point outside 0x20-0x7e, DEL (0x7f)
                                                             // included, is \u00xx or \uxxxx (lower-case hex, UTF-16 units, surrogate pairs above U+FFFF); space through '~' stay literal; valid UTF-8 in
void json_real(std::string& out, double v);                  // appends {"f":"<hexfloat(v)>"}: the hex text of chan_m.h hexfloat(v), as CPython writes a double in hex (0x1.8000000000000p+1, 0x0.0p+0, -0x0.0p+0, inf, -inf, nan)
void json_pyval(std::string& out, const PyVal& v);           // value encoding V of hooks._v: None -> null, Bool -> true/false, Int -> digits, Float -> json_real, Str -> json_str, Tuple -> array of json_pyval
}
// chan_e.h
class EventLog {             // channel E; rows are kept in memory and written at the end (hooks.py commit_channels); `i` = the row's index at write time
public:
    size_t load_object(std::string_view name, std::string_view module, const char* by);   // returns the row's handle (its index now)
    void drop(size_t handle);                                 // removes the row; later rows shift down (hooks.py `del events[k]`)
    void load_hit(std::string_view name, const char* by);
    void add_object(std::string_view name, const char* by);
    void timer(const char* op, const char* owner, double wake);            // op: register | unregister | update
    void event_handler(std::string_view event, const char* owner);
    void send_event(std::string_view event, const std::vector<std::string>& handlers);
    void invoke(std::string_view event, const char* owner);
    void gcode_cmd(const char* op, std::string_view cmd, const char* owner_or_null);   // op: register | unregister; null owner writes JSON null
    void shutdown(std::string_view msg);
    void config_end(size_t k_rows);
    size_t size() const;
    std::vector<std::string> lines() const;                   // the rows as write_jsonl writes them (with `i`, without the line end): for the unit tests (TestPrinter::e_rows)
    void write_jsonl(std::FILE* f) const;
};
// chan_k.h
class KLog {                 // channel K: {"i":n,"g":g,"text":"..."}; g = the G-code line counter - 1 (-1 before the first line: always -1 in plan 2)
public:
    void write(std::string_view text, int64_t g);
    size_t size() const;
    std::vector<std::string> lines() const;                   // the rows as write_jsonl writes them (without the line end)
    void write_jsonl(std::FILE* f) const;
};
// chan_cfg.h
void write_settings_jsonl(std::FILE* f, const std::vector<SettingLine>& lines);   // §5.2
void write_objects_jsonl(std::FILE* f, const ModuleRegistry& registry);           // §5.2
```

### 4.14 `kc_run`: library entry and CLI (D29, D44)

`host/include/ph/kc/run.h` (library `ph_kc_runpc`, PC only: it writes the channel files with `std::FILE*`; every other read goes through the `HostEnv`'s `Vfs`):

```cpp
#pragma once
#include <map>
#include <string>
#include <vector>
#include <ph/kc/hostenv.h>
#include <ph/kc/module.h>
namespace ph::kc {
struct RunOptions {
    std::string scenario_id;                                  // meta.json "scenario"
    std::map<std::string, std::string> dictionary_json;       // MCU name -> the dictionary file BYTES: "" main, "rpi" secondary (kc_run_main reads the files; they become StartArgs::dictionary_json)
    std::string out_dir;                                      // the channel files are written here
    double max_virtual_s = 600.0;                             // VirtualPoller::set_limit(max_virtual_s) (T0.13, declared in poller.h): a wait that would pass it throws std::runtime_error("virtual time limit"), which run_config_phase maps to exit 5 (a config phase does not pause, so it never reaches the limit)
};
struct RunReport {
    bool loaded = false, startable = false, ready = false;
    std::string state;                                        // the Printer's state text at the end
    std::vector<std::string> diags;                           // the load report's diagnostics, one line each
    size_t n_m = 0, n_m2 = 0, n_e = 0, n_k = 0, n_cfg = 0, n_obj = 0;
};
// load_main_config over env.vfs() at "/home/pi/printer_data/config/printer.cfg"; Overrides from `table` (every Implemented or Stub row is waived, reason
// "ported in ph_kc: <unit>"); classify; !loaded() -> return 3 (diagnostics in report, nothing created); VirtualClock(0.0), an empty Feed(0.0, {}, kNever), VirtualPoller(clock, &feed, -1)
// (no descriptor is registered in a config phase, so the feed never reports), set_limit(max_virtual_s), Reactor, Printer, run() (a std::runtime_error from the poller's limit: return 5);
// then the channel files of §5 into opt.out_dir (m.jsonl from the first sink, m2.jsonl from the second; each is encoded with the dictionary of its MCU under the key rule of
// McuModel::name(): "" for the main MCU). startable = report.startable() && every present kind has a table row that is not Out (D33).
// Returns 0 ready + startable, 1 not startable (channels still written), 2 usage, 3 load failed, 4 state left ready, 5 limit.
int run_config_phase(const RunOptions& opt, HostEnv& env, const FactoryTable& table, RunReport& report);
}
```

CLI (`host/src/kc/run/kc_run_main.cpp`, tool `kc_run`; the only file that includes nlohmann):

```
kc_run --pi <dir> --out <dir> [--scenario <scenario.json>] [--inputs <KC_INPUTS dir>] [--dict <file> | --dict <mcu>=<file>]... [--max-virtual-s F]
kc_run --list-labels
```

- `--pi` is the private home laid out by `kc_ref.py --pi-only` (`<dir>/printer_data/config/...`), mounted at `/home/pi` by `FixedHostEnv`. `--scenario` reads `id`, `dict` and `rpi_dict` of the scenario file and resolves them as `<inputs>/dict/<id>.dict` (`--inputs` default `$KC_INPUTS`); `--dict` flags override or replace them (`--dict F` main, `--dict rpi=F`).
- `--list-labels` prints one line `label <text>` per entry of `all_labels()` (bytewise order) and exits 0; it needs no other flag.
- Writes into `<out>`: `m.jsonl` (raw, `write_m_jsonl` of the first sink), `m2.jsonl` (the second sink, only when the config has more than one MCU), `e.jsonl`, `k.jsonl`, `settings.jsonl`, `objects.jsonl`, `meta.json` = `{"scenario":"<id>","mode":"core","end":"config_done|error_exit","startable":true,"n":{"m":n,"m2":n,"e":n,"k":n,"cfg":n,"obj":n}}` (compact separators, `\n`).
- Last stdout line: `kc_run: <id> config phase done: objects=<n> settings=<n> events=<n> k=<n> m=<n> m2=<n> startable=<true|false>` or `kc_run: <id> FAIL: <first line of the state text or the first diagnostic>`.
- Exit codes: those of `run_config_phase` (0, 1, 3, 4, 5) and 2 for a usage error (missing flag, unreadable dictionary or scenario). The mapping of the limit is pinned by the core test `core_run_limit_maps_to_exit_5` (a test row whose ready handler pauses past a small `max_virtual_s`).

### 4.15 `ph/kc/stubs.h`: stubs with schema replay (D13; SPEC section 11 call 1)

```cpp
#pragma once
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
namespace ph::kc {
enum class ReadKind { Get, GetInt, GetFloat, GetBoolean, GetChoice, GetList, GetLists };
struct StubRead {                         // one getter call of Klipper's constructor, in order
    const char* section;                  // nullptr = the stub's own section; else config.getsection(section) (phantom sections such as resonance_tester)
    const char* option;
    ReadKind kind;
    Dflt dflt;                            // nullopt = required; PyVal::none() = None (an absent option records nothing); a typed literal otherwise (D16)
    std::optional<PyNum> minval, maxval, above, below;
    bool note_valid = true;
    std::vector<std::pair<PyVal, PyVal>> choices;     // GetChoice
    std::vector<std::string> seps; std::optional<int> count; ElemKind elem = ElemKind::Str;   // GetList, GetLists
    bool (*when)(const std::map<std::string, PyVal>& earlier) = nullptr;   // nullptr = always; `earlier` holds this stub's earlier results by option name
};
struct StubSpec {
    const char* module; const char* unit; UnitStatus status;
    std::vector<StubRead> rows;
    // after the rows: loops, the registrations (commands with Klipper's help text, handlers, timers in Klipper's order) and the object; receives the results by option name
    ModulePtr (*finish)(Printer&, Config&, const std::map<std::string, PyVal>&);
};
ModulePtr replay_stub(const StubSpec& spec, Printer& printer, Config& config);   // executes rows in order through Config (so the tracker records what Klipper's module would), then finish
}
```

The stub rows of the owner chain are in F2c 6.1 to 6.5 (getter, default type, bounds, the `when`). A stub also registers the object under the section name (else `check_unused` rejects a section that read nothing), the commands and help strings of F2c 7.2 in the same order, and raises Klipper's errors where a config can trigger them (F2c 6.1: the `screws_tilt_adjust` "Must have at least three screws" check after its loop).

### 4.16 Additive edits of `ph_cfg` and `ph_gcode_rt` (D4, C4)

Each edit is inserted lines and appended functions only; the guard accepts a path when it is a line of `host/tools/kc_path_exceptions.txt` AND `git diff --numstat` shows 0 deleted lines (F3 7.1). The exceptions file holds exactly these six lines (comment lines may carry reasons):

```
host/include/ph/cfg/specs.h
host/src/cfg/specs.cpp
host/include/ph/gcode_rt/runtime.h
host/src/gcode_rt/runtime.cpp
host/include/ph/gcode_rt/registry.h
host/src/gcode_rt/registry.cpp
```

| # | Change | Where (inserted or appended; no line changed) | Status |
|---|---|---|---|
| A1 | `gc::MacroSpec read_macro_spec(ConfigWrapper& w, const std::string& section, size_t words);` and `gc::DelayedSpec read_delayed_spec(ConfigWrapper& w, const std::string& section);`: the reads of ONE section (the anonymous `read_macro`, `read_delayed`), so the core reads each macro where Klipper's `load_object` meets it | declarations inserted in `specs.h` after the `macro_specs` declaration (after line 27, inside `ph::cfg`); definitions `{ return read_macro(w, section, words); }` and `{ return read_delayed(w, section); }` inserted in `specs.cpp` before the closing `}  // namespace ph::cfg` (line 61, same translation unit) | adopted (T0.11) |
| A2 | `std::vector<std::function<void()>> take_connect_handlers();` and `take_ready_handlers();` on `GCodeRuntime`: move the private handler vectors out and clear them; the core calls `load_macro` or `load_delayed` for ONE section, takes what it registered and makes it the body of the bus handler of that slot (owners `GCodeMacro.handle_connect`, `DelayedGcode._handle_ready`). **Order rule (K1, F02; Klipper's own order):** `DelayedGcode.__init__` registers its `klippy:ready` handler BEFORE the `UPDATE_DELAYED_GCODE` mux (`K/extras/delayed_gcode.py:20-21`) and `GCodeMacro.__init__` of a rename macro registers its `klippy:connect` handler BEFORE the `SET_GCODE_VARIABLE` mux (`gcode_macro.py:149, 154`), but `MacroStore::load_macro` and `load_delayed` register the mux INSIDE the call (`macro.cpp:363, 496`) and the A7 listener writes that row at once. So the core writes the `event_handler` row BEFORE it calls the library: it registers a forwarding thunk on the `EventBus` first (`Printer::register_event_handler(event, owner, thunk)`; the thunk calls a `std::function` held through a `shared_ptr` that is empty until it is filled), then calls `load_*`, then fills the thunk with the function that `take_*_handlers()` returned (exactly one, else `KcError`). For `delayed_gcode` the handler is the core's own (it needs only `initial_duration` of the spec) and `take_ready_handlers` is called only to discard the library's lambda; for a macro the thunk is registered only when the spec has `rename_existing` (a plain macro registers no handler; a `ConfigError` that `load_macro` raises after the thunk row, such as the rename-type check that Klipper makes before its own registration, ends the config phase with no `config_end` row, so no E compare sees the extra row). Without this rule the first `delayed_gcode` section, and a first `gcode_macro` section with `rename_existing`, would show `[gcode_cmd, event_handler]` against Klipper's `[event_handler, gcode_cmd]` and G4 `E events` would fail | declarations inserted in `runtime.h` after `on_ready` (line 71); definitions appended to `runtime.cpp` before the closing namespace line (`out.swap(connect_handlers_)`) | adopted (T0.11) |
| A7 | `void CommandRegistry::set_listener(std::function<void(const char* op, const std::string& name)>);` ops `"register"` (end of `register_command`, which the first call of `register_mux_command` also reaches), `"put"` (end of `put_command`), `"take"` (in `take_command` before `return old`, also when nothing was there); called after the change | `registry.h`: the setter inserted after `put_command` (public) and the member `std::function<void(const char*, const std::string&)> listener_;` inserted before `bool ready_flag_`; `registry.cpp`: three inserted lines `if (listener_) listener_("register", name);` etc. | adopted (T0.11) |
| A3 | `McuOptions` / `load_mcu_options` | | **not adopted**: `McuModel` re-reads `serial` and `max_stepper_error` with `note_valid = false` after `load_mcu` (no tracker effect, §4.12) |
| A4 | `GCodeRuntime::disconnect()` | | **not adopted**: the K row `// Klipper state: Disconnect` and `klippy:disconnect` are after the cut (D32); plan 4 adds it with the same inserted-line form |
| A5 | `set_fileinput`, `RuntimeHost::request_exit`, the `M106` clause | | **not adopted**: no file-input error or `M106` on the config path; plan 4 (P8) with the inserted-line form of F3 5 |
| A6 | the M112 shutdown hook | | **not adopted**: plan 4 (P8) |
| A8 | `StatusRegistry::names()` | | **not adopted**: the S writer is plan 4; `ModuleRegistry` supplies the object list |

The edits ship with `host/test/kc/p3/test_core_additive.cpp` (B): `core_additive_read_macro_spec_equals_macro_specs` (the per-section reader returns what `macro_specs` returns for a synthetic multi-section config and records the same tracker entries in the same order), `core_additive_take_connect_handlers_moves_and_clears`, `core_additive_registry_listener_ops` (register, put, take, and the first call of a mux command give the ops in order). The old suites must stay green (`old` stage) and the 2,199-scenario `gcode_rt_diff` is run twice, once before the edits and once after (D45, T0.1, T0.11). Inside the library the `GCodeDispatch` listener behaves as follows (informative, core-owned): on `register` the row owner is the name's fixed label (`set_name_label`), else the scope's label, else `<anon>`; on `take` the row owner is the label remembered for that name (null if none) and that label is remembered for the next `put`; on `put` the row owner is the remembered label; `GCodeDispatch`'s own wrappers mute the listener while they call the registry (§4.10), so a direct registration is one row, not two.

The tests that pin the two rules above are the owners' (they need `Printer` and the units): core `core_gcode_wrapper_writes_one_row` (a direct `register_command`, a `take_command` and `put_command` pair and the first `register_mux_command` each write exactly one `gcode_cmd` row), misc `misc_delayed_event_order` (for the first `delayed_gcode` section the `event_handler` row precedes the `gcode_cmd` row, and five sections write exactly one `gcode_cmd` row) and `misc_macro_rename_event_order` (a first `gcode_macro` with `rename_existing` writes `event_handler` before `gcode_cmd`; a plain macro writes only its alias row and the first one also the `SET_GCODE_VARIABLE` row).

### 4.17 The cross-track interfaces (D23)

A unit of one constructor track calls a unit of another only through these abstract classes (frozen at the base merge; a call not listed here is a contract amendment first). The owner derives its concrete class from the abstract one in a private header of its own source directory; its factory returns the concrete object; its `class_label()` returns the same text as `kLabel`. A consumer reaches the object the way the Python does (K4, D26): a Python `printer.load_object(config, name)` site is a C++ `printer.load_as<T>(config, name, by)` (or `load_object`), which writes a `load_object` or `load_hit` row, and a Python `printer.lookup_object(name)` site is a C++ `printer.lookup_as<T>(name)`, which writes none; never the reverse (the sites are `K/kinematics/extruder.py:141`, `extras/controller_fan.py:17-18`, `heater_fan.py:13`, `idle_timeout.py:26`, `gcode_macro.py:138`, `delayed_gcode.py:15`, `tmc.py:129, 241`, `heater_bed.py:10` for loads and `tmc.py:381` for a lookup). The fact sheets list the real `load_object` rows of the old tape, not the hits (D31, §6.3): a constructor task finds every site of its Python module with `grep -n 'load_object(' <module>.py` and the re-keyed references are the oracle. Headers: `host/include/ph/kc/units/<name>.h`.

```cpp
// units/stepper.h (owner N): MCU_stepper, the cross-track subset (stepper.py:20-234)
class McuStepper {
public:
    virtual ~McuStepper() = default;
    virtual std::string get_name(bool short_name = false) const = 0;                 // the section name; short drops a "stepper_" prefix
    virtual McuModel& get_mcu() const = 0;
    virtual void setup_default_pulse_duration(double pulse_duration, bool step_both_edge) = 0;   // tmc.py:384: decides the both-edge rule at _build_config
    virtual std::pair<double, bool> get_pulse_duration() const = 0;                  // (pulse_duration, step_both_edge) as stepper.py
};
// units/stepper_enable.h (owner N): registry name "stepper_enable", kLabel "PrinterStepperEnable"
class EnableTracking {
public:
    virtual ~EnableTracking() = default;
    virtual bool is_motor_enabled() const = 0;
    virtual bool has_dedicated_enable() const = 0;
    virtual void register_state_callback(std::function<void(double print_time, bool is_enable)> cb) = 0;
};
class PrinterStepperEnable : public Module {
public:
    static constexpr const char* kLabel = "PrinterStepperEnable";
    virtual EnableTracking& lookup_enable(const std::string& name) = 0;              // ConfigError("Unknown stepper '<n>'") (stepper_enable.py:131)
    virtual std::vector<std::string> get_steppers() const = 0;
};
// units/force_move.h (owner N): registry name "force_move", kLabel "ForceMove"
class ForceMove : public Module {
public:
    static constexpr const char* kLabel = "ForceMove";
    virtual McuStepper& lookup_stepper(const std::string& name) = 0;                 // ConfigError("Unknown stepper <n>") (force_move.py:56)
};
// units/toolhead.h (owner N): registry name "toolhead", kLabel "ToolHead": what other tracks call in the config phase
class ToolHead : public Module {
public:
    static constexpr const char* kLabel = "ToolHead";
    virtual void flush_step_generation() = 0;                                        // toolhead.py:374-377
    virtual void note_step_generation_scan_time(double delay, double old_delay = 0.) = 0;   // :592-599
    virtual double get_last_move_time() = 0;                                         // :378-384 (sends toolhead:sync_print_time through _calc_print_time)
    virtual void register_lookahead_callback(std::function<void(double print_time)> cb) = 0;   // :600-605
    virtual void register_step_generator(std::function<void(double flush_time)> sg) = 0;
};
// units/gcode_move.h (owner N): registry name "gcode_move", kLabel "GCodeMove"
class MoveTransform {                    // gcode_move's move_transform protocol
public:
    virtual ~MoveTransform() = default;
    virtual std::vector<double> get_position() = 0;
    virtual void move(const std::vector<double>& newpos, double speed) = 0;
};
class GCodeMove : public Module {
public:
    static constexpr const char* kLabel = "GCodeMove";
    // gcode_move.py:78-88: returns the previous transform; ConfigError("G-Code move transform already specified") when one exists and !force
    virtual MoveTransform* set_move_transform(MoveTransform* transform, bool force = false) = 0;
    virtual void reset_last_position() = 0;
};
// units/heaters.h (owner I): registry name "heaters", kLabel "PrinterHeaters"
class Heater { public: virtual ~Heater() = default; virtual std::string get_name() const = 0; };
class PrinterHeaters : public Module {
public:
    static constexpr const char* kLabel = "PrinterHeaters";
    // heaters.py:294-310: the extruder passes gcode_id "T0", the bed "B" (not the gcode_id option); callbacks 25 and 26 of the owner chain are created in here
    virtual std::shared_ptr<Heater> setup_heater(Config& config, const std::string& gcode_id) = 0;
    virtual std::shared_ptr<Heater> lookup_heater(const std::string& name) = 0;      // ConfigError("Unknown heater '<n>'")
};
// units/gcode_macro.h (owner R): registry name "gcode_macro", kLabel "PrinterGCodeMacro"
class PrinterGCodeMacro : public Module {
public:
    static constexpr const char* kLabel = "PrinterGCodeMacro";
    // gcode_macro.py:90-96: config.get(option, default_text) through Config, then the template is compiled; ConfigError("Error loading template '<section>:<option>': <what>")
    virtual std::string load_template(Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) = 0;
};
// units/webhooks.h (owner R, landed by the base; the concrete class is in host/src/kc/misc/): registry name "webhooks", kLabel "WebHooks". Called in the config phase
// by motion (motion_report, query_endstops, bed_mesh: register_endpoint; motion_report: the per-stepper mux endpoints) and by io (adxl345: bulk_sensor.py:97-100). Python reaches it
// with printer.lookup_object('webhooks'), so a consumer uses lookup_as<WebHooks>("webhooks"); the object exists from the construction hook `webhooks`.
class WebHooks : public Module {
public:
    static constexpr const char* kLabel = "WebHooks";
    using EndpointFn = std::function<void()>;        // the Python callback(web_request): a body is plan 4's, nothing calls it before then (plan 4 may widen the parameters by amendment)
    // webhooks.py:315-318: throws WebRequestError("Path already registered to an endpoint") when the path is taken (the paths WebHooks.__init__, GCodeHelper and
    // QueryStatusHelper register themselves count: misc registers them in Klipper's order)
    virtual void register_endpoint(const std::string& path, EndpointFn cb) = 0;
    // webhooks.py:320-334: the first value of a path registers the path itself through register_endpoint (so the duplicate error above applies) and records (key, values);
    // a second key is ConfigError("mux endpoint <path> <key> <value> may have only one key (<first key>)"), a repeated value is
    // ConfigError("mux endpoint <path> <key> <value> already registered (<values>)") (a nullopt value prints as None; the value list is the library's, D42)
    virtual void register_mux_endpoint(const std::string& path, const std::string& key, std::optional<std::string> value, EndpointFn cb) = 0;
};
```

What each cross-track caller needs in the cut: `PrinterExtruder` (N) calls `PrinterHeaters::setup_heater` (I); the four TMC units (I) call `ForceMove::lookup_stepper`, `McuStepper::setup_default_pulse_duration` and `get_pulse_duration`, `PrinterStepperEnable::lookup_enable` and `EnableTracking::register_state_callback`; `controller_fan` (I) calls `PrinterStepperEnable::get_steppers` and `lookup_enable(...).is_motor_enabled` (runtime only); `InputShaper`, `skew_correction`, `bed_mesh`, `exclude_object` are all N; `named_offsets` (R) calls `GCodeMove::set_move_transform`; `idle_timeout` and `probe` (N) call `PrinterGCodeMacro::load_template` (R); `output_pin`'s display machinery (I) loads `gcode_macro` through `load_as<PrinterGCodeMacro>` (R, the ten rows of D31) and calls nothing else of it (D31); `motion_report`, `query_endstops` and `bed_mesh` (N) call `WebHooks::register_endpoint` and `motion_report` its `register_mux_endpoint` (four calls at construction, one per stepper name, `motion_report/dump_stepper`, and two more at `PrinterMotionReport._connect`, `motion_report/dump_trapq` for the toolhead and then the extruder: six calls on the owner chain's bare shape, `K/extras/motion_report.py:19, 78, 156, 166`), `adxl345` (I) calls `register_mux_endpoint` once (R).

---

## 5. File formats

Conventions of P1C §4 hold: UTF-8, `\n` line ends, one JSON object per line, keys in the order written, `separators=(',',':')`, `ensure_ascii` true, integers exact, doubles never as JSON numbers but as `{"f":"<float.hex()>"}` objects (value encoding V of `hooks._v`: float -> `{"f":hex}`, bool -> `true`/`false`, int -> digits, None -> `null`, str -> string, list or tuple -> array). The Python side writes with `json.dumps(obj, separators=(',',':'), ensure_ascii=True)`; the C++ side with `chan_json.h` (§4.13). Examples below are shapes: indices and values are invented where marked "shape".

### 5.1 Reference directory after T0.6 (`kc/work/kc-g0/run1/<id>/`, 32 ids)

```
meta.json  m.jsonl  m2.jsonl (owner chain only)  k.jsonl  s.jsonl  e.jsonl  settings.jsonl  objects.jsonl  t.tape.jsonl
```

`settings.jsonl` and `objects.jsonl` are written whenever channel `e` is recorded (D27): every scenario file keeps its `channels` list. `kc_ref.py --channels` and `kc_scn.CHANNELS` accept the keys `cfg` (settings) and `obj` (objects), but both are implied by `e` and cannot be requested without it (`kc_ref` exit 2); `kc_scn.CHANNELS` becomes `('m','m2','k','s','e','t','cfg','obj')`. A `kc_run` directory (`out/<id>/`) holds `m.jsonl` (raw, normalised afterwards by `kc_cmp normalise`), `m2.jsonl` (owner chain), `e.jsonl`, `k.jsonl`, `settings.jsonl`, `objects.jsonl`, `meta.json` (§4.14); it has no `s.jsonl` and no tape (C18).

### 5.2 `settings.jsonl` and `objects.jsonl` (D5, D25)

`settings.jsonl`, one line per touched option, in the grouped order of Klipper's `configfile.settings` (sections in the order of their first access, the options of a section in the order of their first access inside it):

```json
{"i":0,"sec":"mcu","opt":"serial","ty":"str","val":"/dev/example","acc":0,"file":true}
{"i":1,"sec":"mcu","opt":"baud","ty":"int","val":250000,"acc":1,"file":false}
{"i":2,"sec":"stepper_x","opt":"gear_ratio","ty":"tuple","val":[],"acc":57,"file":false}
{"i":3,"sec":"fan","opt":"max_power","ty":"float","val":{"f":"0x1.0000000000000p+0"},"acc":58,"file":false}
```
(shape.) Keys, in order: `i` line index from 0; `sec` the section name LOWER-CASED (the access tracker's key: `temperature_sensor skr_2_429`); `opt` the option name (lower-cased); `ty` one of `none bool int float str tuple` (`float` is the Python type name; `tuple` carries lists as well; `none` never occurs because a default of `None` is not recorded); `val` the value in encoding V (a tuple is an array whose elements are V-encoded, nested tuples nested arrays); `acc` the 0-based index of the (section, option) key in the FLAT access order, i.e. in `access_tracking.items()` at the moment `check_unused` runs; `file` true iff some section `S` of the merged configuration (regular text, includes resolved, and the autosave block) satisfies `ascii_lower(S) == sec` and `has_option(S, opt)` (RawConfigParser semantics: the section's own options, then `[DEFAULT]`). The value is the last value recorded for the key and the position the first access's (`getchoice` records the key, a re-read with another absent default overwrites the value at the first position: F2a 0.7).

Both sides compute it identically:

1. At the call of `check_unused` copy the tracker: Python `list(self.access_tracking.items())` (a wrapper of `ConfigValidate.check_unused`, run before the original); C++ `ConfigFileObject::check_unused_options` copies `tracker().items()` before `ph::cfg::check_unused`.
2. After the check returned without a problem, walk the grouped dict: Python `self.status_settings` after the original returned; C++ the grouped `SettingEntry` list of `ph::cfg::check_unused` (grouped by section in first-appearance order, options in tracker order). Lines are numbered in that walk.
3. `acc` is the key's index in the copy of step 1; `file` and `ty`/`val` as above.
4. If `check_unused` raises, no settings file is written.

`objects.jsonl`, one line per entry of `printer.objects` in insertion order, written at the marker time (the end of the `klippy:ready` handlers), not later:

```json
{"i":0,"name":"gcode","cls":"GCodeDispatch"}
{"i":9,"name":"adc_temperature","cls":"NoneType"}
```
(shape.) `name` is the registry key as registered (case preserved), `cls` is `type(obj).__name__` (`NoneType` for a module-only section whose `load_config` returned None: Python `list(printer.objects.items())`; C++ `ModuleRegistry::entries()` with `class_of`). Direct stores (`configfile`, objects stored by `load_object`) are in it; so are objects added by `add_object` (the harness adds no object of its own: `kc_harness` objects are excluded if any exist).

### 5.3 Channel E (D26)

The row kinds, in the key order the writer uses; `i` is the row's index in the file (assigned when the file is written, so a dropped row shifts the later ones: `hooks.py commit_channels`).

| ev | Row (after `"i":N,`) | Written when | New |
|---|---|---|---|
| `load_object` | `"ev":"load_object","name":S,"module":S,"by":S` | BEFORE `Printer.load_object` loads a section that is not in `printer.objects`; removed again when the section is not in `printer.objects` afterwards (module missing with a default, or a failing constructor) | no |
| `load_hit` | `"ev":"load_hit","name":S,"by":S` | at a `Printer.load_object` call whose section is already in `printer.objects` (the early return of klippy.py:91-92), before returning | yes |
| `add_object` | `"ev":"add_object","name":S,"by":S` | AFTER a `Printer.add_object` call returned without raising (direct stores such as `configfile` leave no row: `objects.jsonl` has them) | yes |
| `timer` | `"ev":"timer","op":"register\|unregister\|update","owner":S,"wake":{"f":H}` | register and unregister after the Reactor call (register: the timer's waketime; unregister: wake NEVER = `0x1.1c37937e08000p+53`), update before it | no |
| `event_handler` | `"ev":"event_handler","event":S,"owner":S` | at `Printer.register_event_handler` | no |
| `send_event` | `"ev":"send_event","event":S,"handlers":[S,...]` | at `Printer.send_event`, the handler labels at call time in registration order | no |
| `invoke` | `"ev":"invoke","event":S,"owner":S` | immediately BEFORE each call of a handler of `klippy:mcu_identify`, `klippy:connect` or `klippy:ready` (the three events the config phase dispatches; handlers of other events, `klippy:shutdown` and `klippy:disconnect` included, leave no `invoke` row) | yes |
| `gcode_cmd` | `"ev":"gcode_cmd","op":"register\|unregister","cmd":S,"owner":S\|null` | after `GCodeDispatch.register_command`; an unregister carries the label of the removed handler, `null` when nobody had the command | no |
| `shutdown` | `"ev":"shutdown","msg":S` | at `invoke_shutdown` when not already shut down | no |
| `config_end` | `"ev":"config_end","k":K` | once, after the `klippy:ready` loop of `Printer._connect` returned with the state still ready; `K` = the number of K rows written so far | yes |

Shapes: `{"i":0,"ev":"timer","op":"register","owner":"ReactorCallback.invoke","wake":{"f":"0x0.0p+0"}}`, `{"i":9,"ev":"load_hit","name":"mcu","by":"Printer._read_config"}`, `{"i":10,"ev":"add_object","name":"pins","by":"add_printer_objects"}`, `{"i":20,"ev":"invoke","event":"klippy:connect","owner":"MCU._connect"}`, `{"i":30,"ev":"config_end","k":1}`.

Labels (D41): `owner` of a handler, command or timer is the label of the callable; `by` is the label of the CALLING frame of `load_object` or `add_object`: `Type.method` when the frame has `self`, else the function's qualified name (`co_qualname`: `add_printer_objects`, `lookup_tmc_uart_mutex`, `load_config`, ...). A `by` is never null on the C++ side. `invoke` and `send_event` labels are those of the registered callable, not of the wrapper.

How `hooks.py` writes the new rows (T0.3): `Printer.load_object` is extended with the hit row; `Printer.add_object` is patched; `Printer.register_event_handler` wraps the callback of the three invoke events in a closure that writes the `invoke` row and calls the original (the closure carries `kc_orig`, so `label()` and the `send_event` list name the original, and a harness callback marked `kc_harness` is never wrapped); `Printer._connect` is wrapped: after the original returns, if `printer.state_message is message_ready`, append `config_end` with `k = hooks._k_n` (0 when K is not recorded). `settings.jsonl` and `objects.jsonl` are written by `commit_channels` from memory like E (the settings snapshot at `check_unused`, the objects snapshot at the marker).

### 5.4 The cut (D1, D28): what `kc_cmp compare --cut config` does

The channels of a G4 compare are `m,m2,e,k,cfg,obj`. With `--cut config`:

- `m` and `m2`: restricted to class C: `--cut config` IMPLIES `--classes C` (the compare command of §8.1 passes no `--classes`), and an explicit `--classes` other than `C` is a usage error (exit 2). P5, P6 and the partition check are skipped as in any `--classes` run (the class-C records contain `allocate_oids`, `finalize_config` and all config and init lines, so equality of the class covers them).
- `e`: lines `0` to the first line whose JSON has `"ev":"config_end"` (inclusive) on each side are compared by exact line equality; a side without a `config_end` row is exit 4 (`malformed input: <side> e.jsonl has no config_end row`).
- `k`: the first `K` lines of each side, `K` being the `k` field of that side's `config_end` row (the rows themselves are compared with their `i`); a `k.jsonl` shorter than `K` is exit 4. The two `K` values are equal when the E cut is equal.
- `cfg`, `obj`: the whole files (they are written at the cut).
- `s` and `t` have no cut (C18): naming them with `--cut config` is exit 2 (`--cut config does not apply to channel s or t`).
- Output: per channel one line of the existing form with the class column `cut` for `e` and `k` (`kc_cmp e cut 7xx/7xx [ok]`, `kc_cmp k cut 1/1 [ok]`), `kc_cmp cfg 904/904 [ok]`, `kc_cmp obj 278/278 [ok]`, `kc_cmp m C 45/45 [ok]`, `kc_cmp m2 C 2/2 [ok]`; the verdict `kc_cmp: PASS channels=m,m2,e,k,cfg,obj classes=C cut=config`; a scenario with one MCU (`m01`-`m20`) has no `m2.jsonl` on either side, prints `kc_cmp m2 absent on both [ok]` and the verdict `kc_cmp: PASS channels=m,e,k,cfg,obj classes=C cut=config` (PH4: only the compared channels are listed). Failure tags: `E events`, `K text`, `CFG settings`, `OBJ objects` (plus the existing `P1`, `P2`). Exit codes as before (0, 1, 2, 3, 4).

### 5.5 `kc_cmp` changes (T0.5; not keyed)

- `kc_cmp.py`: `FILES` += `'cfg': 'settings.jsonl', 'obj': 'objects.jsonl'`; `CANON = ('m','m2','t','e','k','s','cfg','obj')`; `REPORT = ('t','m','m2','e','k','s','cfg','obj')`; option `--cut {config}` (it implies `--classes C`, §5.4); subcommands `labels` and `rekey-check` (below); docstring and usage text; `rules.py` `LINE_TAGS` += `'cfg': 'CFG settings', 'obj': 'OBJ objects'`; the cut applies the line slices before `compare_lines`.
- PH4: `compare` exits 4 when channel `m` is requested and absent or empty on both sides (a channel absent on both is still `absent on both [ok]` for `m2`, `cfg`, `obj`, `s`, `t`), and the PASS line lists only the compared channels. PH3: for a record with `py` true whose reference `min_clock` or `req_clock` is non-null, a null on the got side is a `P3 clock` failure (a core that drops the clocks of Python-sent records no longer passes); mirrored test.
- `kc_cmp.py labels [--cut config] --ref <dir>...` prints, for the `e.jsonl` of every directory (with `--cut config` only the rows up to and including its first `config_end` row, and a file without that row is exit 4: the stage `labels` and the inventory of T0.14 use it, K14 and G6), the distinct labels: every `owner` of `event_handler`, `invoke`, `gcode_cmd` (not null) and `timer` rows, every `by` of `load_object`, `load_hit` and `add_object` rows, and every handler label of `send_event` rows, each as `label <text>` once, in bytewise order of the union, then the last line `labels: <n> distinct`. Exit 0; 4 for an unreadable file.
- `kc_cmp.py rekey-check --old <dir> --new <dir> [--ids a,b,...]` (G9; T0.6 step 2; tested in `test_rekey.py`): for every id (default: every directory of `--old`) it compares a pre-T0.6 reference with the regenerated one: channels `m`, `m2`, `k`, `s`, `t` as `compare` does; channel `e` by exact line equality AFTER dropping from `--new` every row whose `ev` is `load_hit`, `add_object`, `invoke` or `config_end` and the `i` key of every row of both sides (the old numbering and the new differ); `meta.json` equal after dropping the keys that `meta_hash` drops (`wall_s`, `blocks`, `drain_waited_ms`, `rss_kb`), `class_sizes` included. Output one line per id, `kc_cmp rekey <id> [ok]` or `kc_cmp rekey <id> [FAIL: <E events|META|P1|...>]`, then `kc_cmp: rekey PASS ids=<n>` or `kc_cmp: rekey FAIL (<n> ids)`; exit 0, 1 (a difference), 2 (usage), 4 (malformed input or an id on one side only). The test: an invented old reference and a new one that differs only by the four row kinds, `i` and the volatile `meta` keys passes; a changed label, a dropped old row, a changed `class_sizes` value and an id on one side only each fail.
- `neg_suite.py`: six more mutations on the invented stream (it gains a settings file and an objects file): N37 a settings value changed (`CFG settings`); N38 a settings line dropped (`CFG settings`); N39 `acc` of one settings line changed by one (`CFG settings`: the flat order differs); N40 the `file` flag of one settings line flipped (`CFG settings`); N41 two adjacent objects swapped (`OBJ objects`); N42 the `cls` of one object changed (`OBJ objects`). The pins move together: `neg-suite: ok (42 mutations rejected, self-compare pass)` in `neg_suite.py`, `kc_cmp.py`, `test_neg_suite.py` and `g0.sh` (ASB: the places of the 36).
- `manifest.py`: `REF_FILES` += `settings.jsonl`, `objects.jsonl` (keys `ref/<id>/settings.jsonl`, `ref/<id>/objects.jsonl`); `ref/<id>/m.jsonl` and `ref/<id>/m2.jsonl` are hashed by `mjsonl_hash` (next to `meta_hash`): each line is parsed as JSON, the key `fo` is removed, the line re-serialised with `json.dumps(obj, separators=(',',':'), ensure_ascii=True)`, and the SHA-256 is taken over the lines joined with `\n` (one `\n` after each line); `check_ref` and `compute` use it, and `neg_suite.py`'s own manifest must follow; `scan_keys` lists `scenarios/<class>/<id>.gcode` (21 files) as keys (PH13), `test_manifest.py:160-167` flips accordingly.

### 5.6 Manifest keys after T0.6 (D7)

`refs.sha256` keeps its five header lines (`# python 3.12.3`, `# klipper:`, `# configurator:`, `# generator:` = the last commit that touched `host/tools/kc_ref` or `host/tools/kc_cmp`, `# venv:`) and sorted keys. `manifest --update` never rewrites a header and never adds a key: the controller sets the `# generator:` line by hand in T0.6 step 5 (the commit that the committed line names was lost with the history rewrite of 2026-12-05), and the new keys enter through `manifest --add`. Key classes added by plan 2: `ref/<id>/settings.jsonl` and `ref/<id>/objects.jsonl` for all 32 ids (64), for each of `c01` to `c04` also `ref/<id>/{m,m2,k,s,e}.jsonl`, `ref/<id>/meta.json`, `tape/<id>.tape.jsonl`, `scenarios/c/<id>.json` (8 each, 32), the 21 `.gcode` keys, and `input:harness/test_autosave.py`, `input:harness/test_artifacts.py`. Expected count: 331 + 64 + 32 + 21 + 2 = **450** keys, of which 331 exist already and 119 are added (UNVERIFIED until T0.6 prints it: with `--inputs`, `manifest --check` must end `manifest: ok (450 keys checked, 0 unchecked)` and print no `UNKEYED`, `MISSING` or `STALE` line; without `--inputs` the `input:` keys are `UNCHECKED` and the count is lower). Changed values: the 28 `ref/<id>/e.jsonl` hashes (every E file gains rows), the 28 `ref/<id>/m.jsonl` and the 8 `m2.jsonl` hashes (the new definition, modulo `fo`), `meta.json` of every scenario if the harness adds a key (it does not: D27), `input:harness/{hooks,kc_ref,kc_scn,test_channels,test_corpus,test_kc_scn,test_kc_ref_w1,test_vtime}.py`, `acceptance.json`. `kc_cmp manifest --update` on the re-keyed set must leave the file byte-identical (G0 stage 8).

### 5.7 `acceptance.json`

32 entries (the 28 of plan 1 and `c01` to `c04`), same schema `{"id":{"accepted":true,"divergence":{}}}`. The 28 old verdicts must be equal to the committed ones after T0.6 (only the verdict is compared on a rerun, amendment 79: divergence counts are wall-clock noise). Expected: c01 to c04 `accepted` (UNVERIFIED until screened).

### 5.8 Scenario schema addition: `config.autosave` (D6)

```json
"config": {"kind": "owner", "autosave": [{"section": "stepper_x", "option": "step_pulse_duration", "value": "0.000002"}]}
```

`kc_scn._check`: `autosave` is optional (any `kind`); a list of at most 20 objects with exactly the string keys `section`, `option`, `value`, all non-empty, `section` and `option` without `#`, `[`, `]`, `=` or newline, `value` without newline; otherwise `config.autosave[<i>] ...` (first problem as the other checks). `kc_scn.render_autosave(items) -> str` (one function, imported by `kc_ref.py`): the sections in first-appearance order; the text is

```
"\n#*# <---------------------- SAVE_CONFIG ---------------------->\n#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n"
then for each section in order: "#*# [<section>]\n", and for each item of it in list order "#*# <option> = <value>\n"; between two sections one line "#*#\n"; nothing after the last section
```

(what Klipper's `SAVE_CONFIG` appends, `K/configfile.py:239-243, 352-362`: `AUTOSAVE_HEADER`, then the `ConfigParser` text with `#*# ` in front of every line and `.strip()` applied, so a `#*#` line stands between two sections and none follows the last; `_find_autosave_data`, `:254-274`, accepts both forms). `build_pi` appends it to the copied `printer.cfg` after making sure that file ends with `\n`. Klipper must accept the block and the run must end `eof_restart` (`kc_ref` exit 3 otherwise), and every item must be an option the regular config does not define (else Klipper strips it: F1 3.4, F5 C6 variant h).

The four scenarios (invented, neutral names; files `host/test/kc/scenarios/c/c01.json` to `c04.json`, the structure of `c00.json` with these `config` objects; `channels` `["m","m2","k","s","e","t"]`, `ready_to_feed` 5.0, `chunks` `[]`, `eof_at` 0.0, `cost` zeros, `expect` `{"end":"eof_restart"}`):

| id | autosave items | What F5 C6 measured for the same block on the owner chain (acceptance check of T0.6) |
|---|---|---|
| `c01` | `stepper_x` `step_pulse_duration` = `0.000002` | `config_stepper oid=8` `invert_step=0 step_pulse_ticks=336` (the both-edge rule off), 45 lines, `finalize_config crc` 1076353796; +1 settings entry (in file) |
| `c02` | `heater_bed` `pwm_cycle_time` = `0.05` | `set_digital_out_pwm_cycle oid=19 cycle_ticks=8400000`, crc 926057313 |
| `c03` | `fan` `hardware_pwm` = `True` and `cycle_time` = `0.0001` | the three lines of oid 20 become `config_pwm_out oid=20 pin=PB7 cycle_ticks=16800 value=0 default_value=255 max_duration=0`, 43 lines, crc 4221516369 |
| `c04` | `output_pin kc_extra` `pin` = `PB4` | `allocate_oids count=30`, the new pin is oid 23 (its callback sits after the controller fan's and before the stepper enables), every later oid + 1, 46 lines, crc 1808537236; 2 more E rows; 4 more settings entries |

F5 measured them with a block of its own (section named differently for c04): the CRC contains pin text, not section names, so the values should repeat; T0.6 compares the regenerated values with this column and investigates a difference before it accepts the references. A bare-config C1-C4 is not built (F5 C3; the m01-m20 references already cover the bare config's C class).

`kc_ref.py --pi-only` (new, T0.3): `kc_ref.py --scenario F --pi-only [--inputs I]` builds the private home (`build_pi`, autosave block included) and exits 0 after printing `kc_ref: private home built for <id>`; it needs no `--out` and runs no Klipper. `build_pi` also requires the marker file `/home/pi/.kc_noble_home` (PH8): `kc_noble.sh` creates `<work>/pi/.kc_noble_home` in its `mkdir -p` step, `build_pi` keeps that file when it wipes and raises `UsageError('/home/pi is not the private home of a kc_noble job')` (exit 2, nothing wiped) when it is absent.

---

## 6. The module list

The objects below are all the objects of the owner chain (278 registry entries at ready: 189 `gcode_macro`, 5 `delayed_gcode`, 84 others; F2c 2.2, `F2c-evidence/c00-state-at_ready.json`) and of `bare1.kcfg` (a subset of the same units: `gcode gcode_io webhooks configfile pins error_mcu mcu force_move firmware_retraction`, the `heaters` family with its 19 default-sensor entries, `query_adc`, `stepper_enable`, `motion_report`, `query_endstops`, `homing`, `gcode_move`, `idle_timeout`, `statistics` with `system_stats`, `manual_probe`, `tuning_tower`, `toolhead`, `verify_heater extruder`, `extruder`; 36 `load_object` rows, 98 settings entries, 16 oids, 21 class-C lines: F5 C3). "cls" is the class label of `objects.jsonl`. Every constructor is complete (D2): every read of the getter lists in the cited fact-sheet section, in that order and with those typed defaults; every `load_object` (a load of an object that exists is a `load_hit` row, and the fact sheets list only the real loads: §4.17), event-handler, command, timer and webhooks registration of the section, in that order, with the label of its Python callable; every oid, command queue and config command. A "real" handler body is one whose effects lie inside the cut (E, M class C, settings, objects, K); every other body is a shell that throws `NotPortedError("<Class.method>: plan <n>")` (n in the last column). Where a handler's whole Python body is `return` in file mode it is real and empty. Command and event names, help strings and labels are Klipper's, ported verbatim (C14); the table of commands of F2c 7.2 and F2a 5.5 is part of the registration order.

`UnitStatus` of a table row is Implemented unless marked Stub below (the spec's stubs and the units that only register names and status keys). The `unit` text of a row is the C++ class named in "Unit".

### 6.1 Core and mcu units

| Registry name | cls | Unit (C++) | Table entry | Real in the cut | Shell (plan) | Facts |
|---|---|---|---|---|---|---|
| `gcode` | `GCodeDispatch` | `GCodeDispatch` (core) | construction hook `gcode` (10) | `_handle_ready` (`set_ready`: the K row `// Klipper state: Ready`), `_handle_shutdown` | `_handle_disconnect` (4); the builtin command bodies belong to `ph_gcode_rt` | F1 2.1; §4.10 |
| `gcode_io` | `GCodeIO` | `GCodeIo` (core) | same hook | none (both handlers empty: the fd and the chunking are plan 4) | none | F1 2.1 |
| `configfile` | `PrinterConfig` | `ConfigFileObject` (core) | direct store | `SAVE_CONFIG` registration, `check_unused_options` | `cmd_SAVE_CONFIG` (4) | F1 3; §4.8 |
| `pins` | `PrinterPins` | `ChipRegistry` (core) | early hook `pins` (10) | | | F1 4; §4.9 |
| `board_pins <name>` | `PrinterBoardAliases` | `BoardPins` (core): the constructor calls `ph::cfg::load_board_pins` | row `board_pins`: `load_config` and `load_config_prefix` | the whole constructor (aliases, `<...>` reservations) | none | F1 4.2 |
| `mcu`, `mcu rpi` | `MCU` | `McuModel` (mcu) with `ClockFile` | early hook `mcu` (20); row `mcu` (null factories: `extras/` has no `mcu` module, so `[mcu]` and `[mcu <name>]` are `load_hit` rows `by` `Printer._read_config`; D33) | `_mcu_identify`, `_connect`, `_ready` (returns in file mode) | `_firmware_restart` (5), `_shutdown` (4), `_disconnect` (4) | F1 5; §4.12 |
| (not registered) | | `McuTrsync`, `TriggerDispatch`, `McuEndstop`, `McuDigitalOut`, `McuPwm`, `McuAdc`, `CommandWrapper`, `QueryCommand` (mcu) | | the `_build_config` callbacks and oids of F1 5.3 | `home_start`, `home_wait`, `query_endstop`, `trsync start/stop`, `set_digital`, `set_pwm`, `_handle_analog_in_state` (3 and 4), queries (5) | F1 5.3, F1 8.1 |

### 6.2 motion (F2a)

`motion` builds steppers, rails, endstops and the extruder inside `ToolHead`, last, as Klipper does (F2a 0.1: oids 8-15 after the probe's 6 and 7, after SPI 0, ADXL 1 and the TMC UART oids 2-5). Table rows with null factories: `printer`, `stepper_x`, `stepper_y`, `stepper_z`, `extruder` (unit `ToolHead`).

| Registry name | cls | Unit | Table entry | Real in the cut | Shell (plan) | Facts |
|---|---|---|---|---|---|---|
| `toolhead` | `ToolHead` | `ToolHead`, `LookAheadQueue`, `Move` (declared) | late hook `toolhead` (10) | the constructor of F2a 4.9 (`all_mcus`, the `_flush_handler` timer registered with wake NEVER, the trapq, the kinematics (built inside the wrap of §4.1: an error that is neither `ConfigError` nor `PinError` becomes `ConfigError("Error loading kinematics '<name>'")`; `_calc_junction_deviation` runs through `py_pow2` and `py_sqrt`, §7), `G4 M400 SET_VELOCITY_LIMIT M204`, the shutdown handler, the six default modules through `load_object` by `ToolHead.__init__`) and, because the last connect handler runs them, `_calc_print_time`, `_advance_flush_time`, `_flush_lookahead`, `flush_step_generation`, `get_last_move_time`, `register_lookahead_callback`, `register_step_generator`, `note_step_generation_scan_time`, `LookAheadQueue::flush` and `get_last` on an empty queue (they produce E row `send_event toolhead:sync_print_time` with no handler, `kin_flush_delay` 0.01, `print_time` 0.25: F5 C4) | `_flush_handler`, `_handle_shutdown`, `move`, drip, `wait_moves`, `check_busy`, `stats`, the four commands (3) | F2a 4.9, F5 C4 |
| (kinematics, not registered) | | `CartKinematics` | | the constructor (three rails, `max_z_velocity`/`max_z_accel` reads, `stepper_enable:motor_off` handler) | `_motor_off`, `check_move`, `home` (3) | F2a 4.10 |
| `extruder` | `PrinterExtruder` | `PrinterExtruder`, `ExtruderStepper`, `DummyExtruder` | late hook (after `toolhead`) | the constructor (the heater through `PrinterHeaters::setup_heater(config, "T0")` FIRST, then the reads of F2a 0.16, the stepper), `ExtruderStepper._handle_connect` (`register_step_generator` then `_set_pressure_advance`), `update_move_time` (it calls `trapq_finalize_moves`; `_advance_flush_time` runs it) | `M104`, `M109` and the four mux commands' bodies (4 for the two heater commands, 3 for the others), `move`, `check_move` (3) | F2a 4.10, F2a 0.16 |
| (not registered) | | `McuStepper`, `PrinterStepper`, `PrinterRail`, `LookupMultiRail` | | constructors; `MCU_stepper._query_mcu_position` (returns at once in file mode); the `_build_config` callback; `generate_steps` (an `itersolve_generate_steps` call); `setup_default_pulse_duration`, `get_pulse_duration`; the event names `stepper:set_dir_inverted` (sent) and `stepper:set_sdir_inverted` (registered by TMC) exactly as Klipper spells them | `set_position`, `get_past_mcu_position`, `mcu_to_commanded_position` (3); real, because the cut runs them (`setup_itersolve` and `InputShaper.connect` call `set_stepper_kinematics`, `K/stepper.py:167-176`): `get_mcu_position`, `get_commanded_position`, `set_mcu_position` (`_set_mcu_position`), `set_stepper_kinematics` (returns the replaced kinematics) and `set_trapq` | F2a 4.1-4.3, F2a 0.9-0.10 |
| `stepper_enable` | `PrinterStepperEnable` | `PrinterStepperEnable`, `EnableTracking`, `StepperEnablePin` | row `stepper_enable` | constructor (commands `M18`/`M84`, `SET_STEPPER_ENABLE`, the shared enable pins with `user` set), `lookup_enable`, `get_steppers` | `_handle_request_restart`, `motor_off` (3) | F2a 4.4 |
| `force_move` | `ForceMove` | `ForceMove` | row `force_move` | constructor (`trapq_alloc`, `cartesian_stepper_alloc('x')`, the option `enable_force_move`, `STEPPER_BUZZ`, `FORCE_MOVE`, `SET_KINEMATIC_POSITION`), `lookup_stepper` | command bodies (3) | F2a 4.5 |
| `motion_report` | `PrinterMotionReport` | `PrinterMotionReport` (shell with status keys) | row `motion_report` | constructor (handlers, per-stepper webhooks mux endpoints recorded through `lookup_as<WebHooks>("webhooks")`, §4.17), `_connect` | `_shutdown`, `get_status` values (3) | F2a 4.20, C18 |
| `homing` | `PrinterHoming` | `PrinterHoming` | row `homing` | constructor (registers `G28` with owner `PrinterHoming.cmd_G28`) | `cmd_G28` and the helpers (3) | F2a 4.8 |
| `query_endstops` | `QueryEndstops` | `QueryEndstops` | row `query_endstops` | constructor (`QUERY_ENDSTOPS`, `M119`, the `query_endstops/status` endpoint through `WebHooks`, §4.17) | bodies (3) | F2a 4.20 |
| `probe` | `PrinterProbe` | `PrinterProbe`, `ProbeEndstopWrapper`, `ProbeCommandHelper`, `ProbeOffsetsHelper`, `ProbeSessionHelper`, `HomingViaProbeHelper` | row `probe` | constructor in the order of F2a 0.14 (endstop wrapper: oid 6 and trsync 7; chip `probe`; handlers), `HomingViaProbeHelper._handle_mcu_identify` | `PROBE` and the other command bodies, the home_rails handlers, `_handle_command_error` (3) | F2a 4.6 |
| `manual_probe` | `ManualProbe` | `ManualProbe` | row `manual_probe` (Stub) | constructor (the untracked `position_endstop` reads) | `MANUAL_PROBE` body (3) | F2a 4.21 |
| `gcode_move` | `GCodeMove` | `GCodeMove`, `MoveTransform` use | row `gcode_move` | constructor (7 handlers, 16 commands), `_handle_ready` (`reset_last_position`), `set_move_transform` | `_handle_shutdown`, `reset_last_position` callers, command bodies (3) | F2a 4.11, F2c 7.2 |
| `idle_timeout` | `IdleTimeout` | `IdleTimeout` | row `idle_timeout` | constructor (`load_template` through `PrinterGCodeMacro`, `SET_IDLE_TIMEOUT`), `handle_ready` (timer `IdleTimeout.timeout_handler` wake NEVER, handler `toolhead:sync_print_time`) | `timeout_handler`, `handle_sync_print_time` (3) | F2a 4.12 |
| `input_shaper` | `InputShaper` | `InputShaper`, `AxisInputShaper` | row `input_shaper` | constructor (the eight reads, `SET_INPUT_SHAPER`), `connect` (`flush_step_generation` and the pass-through wrapper on X and Y) | `cmd_SET_INPUT_SHAPER` (3) | F2a 4.13, F2c 6.5 |
| `bed_mesh` | `BedMesh` | `BedMesh`, `BedMeshCalibrate`, `ProbeManager`, `MoveSplitter`, `ProfileManager`, `ZMesh` (constructors only) | row `bed_mesh` | the 24 reads, the 25 generated points, the transform registered at construction, the `bed_mesh/dump_mesh` endpoint through `WebHooks` (§4.17), `handle_connect` | the six commands, mesh maths (3) | F2a 4.14 |
| `skew_correction` | `PrinterSkew` | `PrinterSkew` | row `skew_correction` | constructor, `_handle_connect` (`set_move_transform(force=True)`) | command bodies (3) | F2a 4.15 |
| `exclude_object` | `ExcludeObject` | `ExcludeObject` | row `exclude_object` | constructor (`load_object gcode_move`), `_handle_connect` | `_reset_file`, command bodies (3) | F2a 4.17 |
| `firmware_retraction` | `FirmwareRetraction` | `FirmwareRetraction` | row `firmware_retraction` | constructor (4 reads, 4 commands) | bodies (4) | F2a 4.16 |

### 6.3 io (F2b)

`PrinterHeaters::setup_sensor` triggers `PrinterHeaters.load_config` at its FIRST call (`have_load_sensors` is set before the loop; `K/extras/heaters.py:286-288`), whichever section reaches it first: in c00 the first `temperature_sensor` (the order of F2b), but in `bare1.kcfg` the extruder (the toolhead's late hook) through `setup_heater`, and in another config a `heater_bed` or a `heater_generic`; the 19 rows and the registry entries therefore come at the slot of that caller. `load_config` loads the 19 default sections of Klipper's `temperature_sensors.cfg` through a PRIVATE tracker (nothing reaches `settings`) and `load_object`s each: 19 `load_object` rows `by` `PrinterHeaters.load_config` (F2b 0.3). Each section's own module function then loads `heaters` again, which is a `load_hit` row right after that section's `load_object` row: 16 hits in all, `by` `load_config` for `adc_temperature`, `bme280`, `ds18b20`, `lm75`, `spi_temperature`, `temperature_host`, `temperature_mcu` and `temperature_combined` (`K/extras/adc_temperature.py:319`, `bme280.py:803`, `ds18b20.py:79`, `lm75.py:107`, `spi_temperature.py:354`, `temperature_host.py:79`, `temperature_mcu.py:175`, `temperature_combined.py:127`) and `by` `load_config_prefix` for each of the 8 thermistors (`thermistor.py:107`); `htu21d`, `sht3x` and `aht10` use `lookup_object` and write no row (K3). The data is embedded in `ph_kc` (`host/src/kc/io/sensors_default.cpp`); the 33 sensor factory names and their order are F2b 3.1. The other hit-only sites of this scope are in the rows below (the display machinery: D31).

| Registry name | cls | Unit | Table entry | Real in the cut | Shell (plan) | Facts |
|---|---|---|---|---|---|---|
| `heaters` | `PrinterHeaters` | `PrinterHeaters`, `Heater`, `ControlBangBang`, `ControlPID` | row `heaters` | constructor and `load_config` (default sensors, registrations), `setup_heater`, `setup_sensor`, `register_sensor`, `lookup_heater`, `_handle_ready` | `Heater.set_pwm`, `temperature_callback`, controls, `check_busy`, the commands' bodies, `_wait_for_temperature`, `Heater._handle_shutdown` (4) | F2b 3.1 |
| `adc_temperature`, `bme280`, `ds18b20`, `htu21d`, `sht3x`, `aht10`, `lm75`, `spi_temperature`, `temperature_host`, `temperature_mcu`, `temperature_combined` (the 11 module-only entries, registry order) | `NoneType` | one `load_config` each, returning nullptr after it reaches `PrinterHeaters` (`load_as` for the eight that call `load_object`, which writes the `load_hit` row above; `lookup_as` for `htu21d`, `sht3x`, `aht10`) and registers its sensor factory names (the factory of a sensor that is not on the owner chain throws `NotPortedError("<Sensor>: plan 4")` when a section selects it) | rows: `adc_temperature` and `temperature_mcu` Implemented, `temperature_host` and the other eight Stub | the factory registrations (`adc_temperature`: its default factory names, F2b 3.6; `temperature_mcu`: the file-mode constructor, F2b 3.7) | the sensor classes (4) | F2b 3.1, 3.6, 3.7 |
| `thermistor <name>` x8 | `NoneType` | `thermistor` prefix factory (the 8 default sensors; §7) | row `thermistor`: `load_config_prefix` | `CustomThermistor` constructor (private-tracker reads), `setup_coefficients`, `calc_adc` | `calc_temp` (4) | F2b 3.5, §7 |
| `query_adc` | `QueryADC` | `QueryADC` | row `query_adc` | constructor (command, registrations) | body (4) | F2b 3.6 |
| `temperature_sensor <name>` | `PrinterSensorGeneric` | `PrinterSensorGeneric` | row `temperature_sensor`: `load_config_prefix` | constructor (the sensor through `setup_sensor`; for `temperature_mcu` the ADC) | `temperature_callback`, status values (4) | F2b 3.8 |
| `temperature_host <name>` | `Temperature_HOST` | `TemperatureHost` (stub, D13, §6.4) | row `temperature_host` (Stub) | constructor (`sensor_path` read, `add_object`), returns before any file access in file mode | the sampling timer (4) | F2b 3.8, C13 |
| `heater_bed` | `PrinterHeaterBed` | `PrinterHeaterBed` | row `heater_bed` | constructor (`setup_heater(config, "B")`, `M140`, `M190`) | bodies (4) | F2b 3.2 |
| `verify_heater <name>` | `HeaterCheck` | `HeaterCheck` | row `verify_heater`: `load_config_prefix` | constructor, `handle_connect` (returns in file mode) | `check_event`, `heater_fault`, `handle_shutdown` (4) | F2b 3.3 |
| `pid_calibrate` | `PIDCalibrate` | `PIDCalibrate` | row `pid_calibrate` (Stub) | constructor (command registration) | execution (4) | F2b 3.4 |
| `fan` | `PrinterFan` | `PrinterFan`, `Fan` | row `fan` | constructor (flush callback, the connect handler through `GCodeRequestQueue` BEFORE the tachometer read, `gcode:request_restart` handler, `M106`, `M107`) | `_apply_speed`, `Fan._handle_request_restart`, bodies (4) | F2b 3.9 |
| `heater_fan <name>` | `PrinterHeaterFan` | `PrinterHeaterFan` | row `heater_fan`: `load_config_prefix` | constructor, `handle_ready` (timer `PrinterHeaterFan.callback`, wake 0.1) | `callback` (4) | F2b 3.9 |
| `controller_fan <name>` | `ControllerFan` | `ControllerFan` | row `controller_fan`: `load_config_prefix` | constructor (ready then connect handlers BEFORE the `stepper_enable` load), `handle_connect` (lookups; may raise the unknown-steppers `ConfigError`), `handle_ready` (timer `ControllerFan.callback`, wake 0.1) | `callback` (4) | F2b 3.9 |
| `output_pin <name>` | `PrinterOutputPin` | `PrinterOutputPin`, `GCodeRequestQueue` | row `output_pin`: `load_config_prefix` | constructor; the first one builds `display_template` and `template_evaluator` (names only) and writes the ten E rows of D31 (one real `load_object gcode_macro`, seven `load_hit`, two `add_object`) in Klipper's order, pinned by the unit test `io_output_pin_display_rows`; `GCodeRequestQueue._handle_connect` | `_flush_notification`, `send_async_request`, `SET_PIN` body (4) | F2b 3.10 |
| `display_template`, `template_evaluator` | `PrinterDisplayTemplate`, `PrinterTemplateEvaluator` | inside `PrinterOutputPin`'s unit | direct `add_object` (by `lookup_display_templates`, `lookup_template_eval`; rows 8 and 10 of the ten of D31) | | | F2b 3.10 |
| `adxl345 <name>` | `ADXL345` | `Adxl345`, `Spi` (`bus.MCU_SPI`) | row `adxl345`: `load_config` and `load_config_prefix` | constructors (SPI oid 0 and ADXL oid 1, direct `config_spi`, `config_adxl345` and the restart `query_adxl345`), `resolve_bus_name` (the `Dictionary` additions of §4.12, skeleton stubs until HO-2), the four mux commands, the webhooks mux endpoint recorded through `WebHooks::register_mux_endpoint` (§4.17) | measurement, `ACCELEROMETER_*` bodies (4) | F2b 3.12 |
| `tmc_uart` | `PrinterTMCUartMutexes` | inside the TMC unit | direct `add_object` by `lookup_tmc_uart_mutex` | | | F2b 3.11 |
| `tmc2209 <name>` x4 | `TMC2209` | `Tmc2209`, `TmcUartBitbang`, `FieldHelper`, `TmcCurrentHelper`, `TmcMicrostepHelper`, `TmcCommandHelper` | row `tmc2209`: `load_config_prefix` | constructor (reads of F2b 3.11, first reader of `<stepper>.microsteps`, chip `tmc2209_<stepper>`, the UART oid and `config_tmcuart`), `_handle_mcu_identify` (`ForceMove::lookup_stepper`, `setup_default_pulse_duration(.0000001, true)`), `_handle_connect` (`get_pulse_duration`, the `dedge` field, `lookup_enable`, `register_state_callback`) | `reg_read`, `reg_write`, `_do_enable`, `start_checks`, commands' bodies (4) | F2b 3.11 |

### 6.4 misc (F2c) and the stubs

| Registry name | cls | Unit | Table entry | Real in the cut | Shell (plan) | Facts |
|---|---|---|---|---|---|---|
| `webhooks` | `WebHooks` | `WebHooks` (state only) | construction hook `webhooks` (20) | the object, derived from the abstract `WebHooks` of `units/webhooks.h` (§4.17: `motion` and `io` call it); the endpoint maps, seeded in Klipper's order by `WebHooks.__init__`, `GCodeHelper` and `QueryStatusHelper` (`K/webhooks.py:303-316, 417-549`), so a duplicate path raises `WebRequestError("Path already registered to an endpoint")` and a mux key or value error raises Klipper's text | none (no server in file input) | F2c 3.12, C18 |
| `error_mcu` | `PrinterMCUError` | `PrinterMcuError` | row `error_mcu` | constructor (two handlers, old rows 18-19 of the c00 tape) | `_handle_notify_mcu_shutdown`, `_handle_notify_mcu_error` (4) | F2c 3.14 |
| `gcode_macro` (module object) | `PrinterGCodeMacro` | `PrinterGCodeMacro` (owns the `MacroStore`, the `TemplateCache`) | row `gcode_macro`: `load_config` | constructor, `load_template` | | F2c 3.5; §4.17 |
| `gcode_macro <name>` x189 | `GCodeMacro` | `GCodeMacroObj` | row `gcode_macro`: `load_config_prefix` | the section reads through A1 (`read_macro_spec`) in section order; the unit loads `gcode_macro` through `load_as<PrinterGCodeMacro>` (a `load_hit` row `by` `GCodeMacro.__init__`, `gcode_macro.py:138`); for a section that has `rename_existing` the bus thunk with owner `GCodeMacro.handle_connect` is registered BEFORE the library call (K1: Klipper registers the handler before the mux), then `MacroStore::load_macro` inside `OwnerScope(lbl::GCodeMacroCmd)` with `set_name_label("SET_GCODE_VARIABLE", <anon>)`, then A2 `take_connect_handlers` fills the thunk (14 rename macros before `named_offsets`' slot and the fifteenth after it); the registered handler runs the taken function inside the same `OwnerScope`; the renames' E rows come through the A7 listener; test `misc_macro_rename_event_order` | macro execution (4) | F2c 3.5, 7.1 |
| `delayed_gcode <name>` x5 | `DelayedGcode` | `DelayedGcodeObj` | row `delayed_gcode`: `load_config_prefix` | `read_delayed_spec` (A1); the unit loads `gcode_macro` through `load_as` (a `load_hit` row `by` `DelayedGcode.__init__`, `delayed_gcode.py:15`); the core registers its own ready handler `DelayedGcode._handle_ready` on the bus BEFORE the library call (K1, F02: Klipper registers the handler before the `UPDATE_DELAYED_GCODE` mux; the handler needs only `initial_duration` of the spec), a handler that calls `printer.register_timer("DelayedGcode._gcode_timer_event", fn, wake)` with wake `now + initial_duration` or NEVER (E rows: NEVER, NEVER, 2.0, 0.1, 2.0 in section order); then `load_delayed` inside `set_name_label("UPDATE_DELAYED_GCODE", <anon>)`; A2 `take_ready_handlers` is used only to DISCARD the library's ready lambda (it registers into the library's `TimerList`, not the Reactor); test `misc_delayed_event_order` | the timer body (4: runs the macro through `run_blocking`) | F2c 3.5, 7.1, 7.3 |
| `ratos_homing` | `RatOSHoming` | `RatosHoming` | row `ratos_homing` | constructor (3 reads and the template read, `load_object homing` by `RatOSHoming.__init__`, the G28 take and register: E register, unregister, register) | the homing wrapper body (4) | F2c 3.1, F2a 4.8 |
| `ratos` | `RatOS` | `Ratos` | row `ratos` | the two rounds of four reads around the 18 command registrations (all 18 in order with their description strings), the two handlers, `_connect` (lookups and overrides) | the command bodies, `_handle_shutdown` (4) | F2c 3.2, 6.6 |
| `named_offsets` | `NamedOffsetManager` | `NamedOffsets` | row `named_offsets` | constructor (handlers, 3 commands), `_handle_connect` (three takeovers by `GCodeDispatch::take_command` and `register_command`, the lookup of `ratos`, `GCodeMove::set_move_transform(self, true)`) | `_handle_motor_off`, the transform bodies (3) | F2c 3.3, F2a 4.15 |
| `fastconfig` | `ImmutablePrinterConfigStatusWrapper` | `FastConfig` | row `fastconfig` | constructor, `_handle_connect` registered at its connect slot with an EMPTY body: the Python body deep-copies the `configfile` status without the two save keys, which has no recorded effect inside the cut (no E row, setting or object), and `ConfigFileObject` declares no status accessor until plan 4 adds `get_status` with the copy (F14) | | F2c 3.4 |
| `save_variables` | `SaveVariables` | `SaveVariables` | row `save_variables` | constructor (`filename` read, `expanduser`, the file read through `HostEnv::vfs()` and `ph::cfg::variables_read`, created when missing, `SAVE_VARIABLE`) | `cmd_SAVE_VARIABLE` (4) | F2c 3.7 |
| `virtual_sdcard`, `print_stats` | `VirtualSD`, `PrintStats` | `VirtualSd`, `PrintStats` | rows | constructors (`print_stats` loads `gcode_move`; `virtual_sdcard` loads `print_stats`; `path` expanded through `HostEnv`; the ten M-code commands, `SDCARD_RESET_FILE`, `SDCARD_PRINT_FILE`, `SET_PRINT_STATS_INFO`) | `handle_shutdown`, `work_handler`, bodies (4) | F2c 3.8 |
| `pause_resume` | `PauseResume` | `PauseResume` | row `pause_resume` | constructor, `handle_connect` (lookup of `virtual_sdcard`) | bodies (4) | F2c 3.9 |
| `display_status`, `respond` | `DisplayStatus`, `HostResponder` | `DisplayStatus`, `HostResponder` | rows | constructors (commands with their help, reads `default_type` (choice key recorded), `default_prefix`) | bodies (4) | F2c 3.10, 3.11 |
| `system_stats`, `statistics` | `PrinterSysStats`, `PrinterStats` | `PrinterSysStats`, `PrinterStats` | row `statistics` (`load_config` adds `system_stats` by `load_config`, then returns `PrinterStats`) | constructors (`HostEnv::read_proc_meminfo`, the `klippy:disconnect` handler, the `PrinterStats.generate_stats` timer with wake NEVER, the `klippy:ready` handler `handle_ready`, whose body arms nothing in file mode) | `generate_stats`, `_disconnect` (4) | F2c 3.13, F2a 4.21 |
| `tuning_tower` | `TuningTower` | `TuningTower` | row `tuning_tower` | constructor (`load_object gcode_move`, `TUNING_TOWER`) | body (4) | F2a 4.21 |
| `gcode_shell_command <name>` x3 | `ShellCommand` | stub | row `gcode_shell_command` (Stub) | the rows of F2c 6.1, `RUN_SHELL_COMMAND` (first value only) | execution (4) | F2c 6.1 |
| `resonance_generator` | `ResonanceGenerator` | stub | row `resonance_generator` (Stub) | the seven reads of the phantom section `resonance_tester` (F2c 6.3: the two `accel_per_hz` defaults, 75. then 60.: recorded 60.0 at the first position), `OSCILLATE`, `GENERATE_RESONANCES` | bodies (4) | F2c 6.3 |
| `screws_tilt_adjust` | `ScrewsTiltAdjust` | stub | row `screws_tilt_adjust` (Stub) | the rows of F2c 6.2 with the loop over `screwN` and the three-screw error, `SCREWS_TILT_CALCULATE` (the rename base of the fifteenth `gcode_macro`) | execution (3) | F2c 6.2 |

**C13, the `[temperature_sensor raspberry_pi]` stub (io unit `TemperatureHost`):** the section loads through `temperature_sensor`; the reads are `sensor_type` (required), `sensor_path` (default `/sys/class/thermal/thermal_zone0/temp`, recorded), `min_temp` (`getfloat`, default -273.15, `minval` -273.15), `max_temp` (`getfloat`, default 99999999.9, `above` -273.15), `gcode_id` (default None, untracked): 4 recorded settings entries; the registry gets `temperature_host raspberry_pi` (by `add_object`, E `by` `Temperature_HOST.__init__`) and then `temperature_sensor raspberry_pi`; the sensor name is in `available_sensors`; in file mode the constructor returns right after `add_object`; no sensor value exists (the spec's "Warn: no host sensor" stays true at run time).

**Schema replay.** Stubs use `ph/kc/stubs.h` (§4.15): the rows of F2c 6.1-6.3 are `StubRead` tables; loops, registrations and the object are the `finish` function. A stub registers the object under its section name, the commands and help strings of F2c 7.2 in order, and raises Klipper's errors. Phantom sections (`resonance_tester`; the `verify_heater` of heater and extruder and the sections read by `ToolHead`) are read through `config.getsection(...)` of a name no file section has; `check_unused` gets no object for them.

**Not in plan 2** (stay out, SPEC 5.2 list): beacon, dual carriage, bltouch, `z_tilt`, `quad_gantry_level`, `bed_screws`, `manual_stepper`, `extruder_stepper` sync, `safe_z_home`, `homing_override`, stallguard, `resonance_tester` execution, LED and display families, canbus, filament sensors, `gcode_arcs`, the other TMC families. A config that has one of them is not startable (D33: its kind has no table row).

---

## 7. The thermistor pairs and their numerics route (D40)

The roadmap moved the owner thermistor pairs of `query_analog_in` from P1 to plan 2: they depend on the owner's sensor parameters, so they are checked as class-C contents. All three are explained to the last bit in F2b 6.1 (`F2b-evidence/f2b_thermistor.txt`, `f2b_thermistor_m01.txt`).

| Where | Sensor (section) | `min_temp`, `max_temp` | `calc_adc(min)`, `calc_adc(max)` | `min_value`, `max_value` of the init `query_analog_in` |
|---|---|---|---|---|
| c00, oid 18 (`heater_bed`, `pin` alias `heater_bed_sensor_pin`) | `EPCOS 100K B57560G104F` | 0., 130. | `0x1.f8d8034d3f359p-1`, `0x1.77435f999a5e2p-2` | **12005**, **32303**; `range_check_count=4` |
| c00, oid 26 (`extruder`) | `ATC Semitec 104NT-4-R025H42G` | 0., 290. | `0x1.f94f108463276p-1`, `0x1.461da82760c49p-6` | **652**, **32332**; `range_check_count=4` |
| `[m01]` and the other bare scenarios, oid 13 (`extruder`, `bare1.kcfg`) | `EPCOS 100K B57560G104F` | 0., 260. | `0x1.f8d8034d3f359p-1`, `0x1.42bc73d9edf83p-5` | **1290**, **32303**; `range_check_count=4` |

(The `temperature_mcu` ADC, oid 16 of c00, takes the file-mode defaults and gives `min_value=0 max_value=32760 range_check_count=0`: F2b 0.6.) Coefficients (hex): EPCOS `c1 = 0x1.7a9b7ea4659f5p-11`, `c2 = 0x1.c697aa0bbff68p-13`, `c3 = 0x1.7f83547a7bb4ap-24`; ATC 104NT-4 `c1 = 0x1.a13dc57955b30p-11`, `c2 = 0x1.bff8472c64e91p-13`, `c3 = 0x1.16715e1b87774p-24`; both have `c3 > 0` (no beta fallback); `pullup_resistor` 4700., `inline_resistor` 0. (defaults).

**Route.** The `thermistor` unit (io) ports `Thermistor.setup_coefficients` and `calc_adc` of `K/extras/thermistor.py` with every site through `ph::kc::pynum` (guard 5.11-7 and `numerics_lint.py` enforce that the table `host/tools/kc_num/numerics_sites.txt` stays the worklist; the rows are P1C amendments 80 and 82):

| Site (`K/extras/thermistor.py`) | Row (`numerics_sites.txt`) | C++ |
|---|---|---|
| `:23-25` `math.log(r1)`, `log(r2)`, `log(r3)` | 558-560, `log` | `py_log` (three calls, in this order) |
| `:26` `ln_r1**3, ln_r2**3, ln_r3**3` | 561, `pow3` | `py_pow(x, 3.0)` for each |
| `:53-54` `math.log(...)`, `ln_r**3` (beta/`calc_temp` path) | 563-564 | not executed in the cut (`calc_temp` is a shell, plan 4); the helpers stay `py_log`, `py_pow` when ported |
| `:64` `(self.c2 / (3. * self.c3))**3` and `y**2`; `math.sqrt` | 565 (hand-set `pow3`, amendment 82c; the `y**2` of the same line is not a separate row) | `py_pow(q, 3.0)`, `py_pow2(y)` (equal to `py_pow(y, 2.0)` bit for bit, `pynum.h`), `py_sqrt` |
| `:65` `math.pow(x - y, 1./3.)`, `math.pow(x + y, 1./3.)` | 566, `mathpow` | `py_math_pow` (two calls, in this order) |
| `:68` `math.exp(ln_r)` | 567, `exp` | `py_exp` |
| `:99` `sorted([(t1, r1), (t2, r2), (t3, r3)])`; `adc_temperature.py:36` `sorted(arange)` | 568, 139 (rule none) | a stable sort comparing as Python orders tuples and floats |
| `mcu.py:523` `int(min_sample * max_adc)`, `:524-525` `int(math.ceil(max_sample * max_adc))` | 61-63 (`:525` `mathfn`, rule none) | `py_int` of the product; `py_int(std::ceil(x))` (the `ceil` of a double is exact) |
| `kinematics/extruder.py:148` `math.pi * (filament_diameter * .5)**2`, `:149` `4. * self.nozzle_diameter**2`: they set the defaults of `max_extrude_cross_section`, `max_extrude_only_velocity` and `max_extrude_only_accel`, which `settings.jsonl` records whenever the option is absent (c00: `max_extrude_cross_section` = `0.6400000000000001`, F2a 0 item 6, 4.10) | 114-115, `pow2` | `py_pow2` (two calls, in this order); the products with `math.pi` and `4.` are plain IEEE |
| `toolhead.py:616` `self.square_corner_velocity**2`, `:617` `math.sqrt(2.)` (`_calc_junction_deviation`, run by the `ToolHead` constructor; the result is not recorded in plan 2) | 14-15, `pow2` and `sqrt` | `py_pow2`, `py_sqrt` |

Evaluation order per heater (F2b 6.1): `setup_coefficients` at sensor creation (3 `log`, then 3 cubes); `calc_adc(min_temp)` and `calc_adc(max_temp)` at `Heater.__init__` (`heaters.py:27`) with the `sorted` of the two ADC values; then, inside the config callback, `int(min_adc * 32760.)` and `ceil(max_adc * 32760.)` (`max_adc = sample_count * ADC_MAX` = 8 x 4095.). The libm variant is `LibmVariant::Fma` and the sum mode `Neumaier312` (the `pynum::Config` defaults: the reference's glibc FMA ifunc build). `H/src/thermistor.cpp` (the legacy `Machine` code) is never reused: it differs from Klipper in six places (F2b 6.5).

Unit tests of the `io` track (names fixed so that the gate stage 8 can run them, §8): `io_thermistor_coefficients_epcos`, `io_thermistor_coefficients_atc`, `io_thermistor_calc_adc_values` (the five `calc_adc` values of the table, `KC_CHECK_BITS_EQ`), `io_thermistor_pairs` (the three pairs by the min and max sample arithmetic of `mcu.py:520-525` applied to `adc_minmax`, and the sensor's `adc_range` floats (I.6); `McuAdc`'s own arithmetic is the mcu track's `mcu_adc_thermistor_clamps`). They localise a `pow`, `log` or `exp` difference to a call before G4's C-class equality does (F2b Q16).

---

## 8. Gate G4

### 8.1 Shape (D15)

`host/tools/kc_gate/lib.sh` (after T0.7): `KC_GATES="G0 G1 G2 G3 G4 GCH"`, `KC_STAGES_G4="inputs build unit pi run compare labels thermistor sanitizers paths old"`, `kc_gate_script G4` -> `g4.sh`; `host/tools/kc_gate.sh`: `--track p3` -> `PFX=s2-p3-`, usage `G0|G1|G2|G3|G4|GCH|all [--track p0|p1|p2|p3|p10|m]`. `--track p3` is for G4 runs on a track branch (`--branch` allowed); the merged tree uses `--track m` (prefix `s2-m-`) and `all`, which accept no partial (P1C §5.4). `all` stops at the first FAIL. A stage passes with return code 0, at least one `[ok]` line (a `kc_partial` note counts) and no `[FAIL`; the last line is `GATE G4: PASS`, `GATE G4: PASS (partial: ...)` or `GATE G4: FAIL (<stage>)`. `all --dry-run` prints 53 stage lines (G0 10, G1 9, G2 7, G3 8, G4 11, GCH 8): `test_gate.sh` derives the total from the table (T0.7).

The scenarios of G4 are the 32 of the corpus (D10): `c00` (C0), `c01` to `c04` (C1-C4, §5.8), `m01` to `m20` (the bare config `bare1.kcfg`, no RatOS input), `w1` and its six variants (the owner chain; their config phase equals c00's up to the cut). For each: `kc_run` on its private home, then `kc_cmp compare --ref host/test/kc/ref/<id> --got <out>/<id> --channels m,m2,e,k,cfg,obj --cut config` after `kc_cmp normalise` of the got side.

### 8.2 Stages, jobs and exact lines

Every table line ends in `[ok]` or `[FAIL: <criterion>]` (P1C §5.4). `<N>` = `KC_CORPUS_N` (32). Jobs run as in §2.4; `${GP}` is the gate prefix.

| # | Stage | What it does | Pass lines | FAIL criteria |
|---|---|---|---|---|
| 1 | `inputs` | noble job `${GP}g4-inputs`: `kc_scn.py list`; `kc_cmp manifest --check` (with `--sync host/third_party/klipper_chelper --sync host/third_party/klipper_libm`, amendment 61); `test -f` of `settings.jsonl` and `objects.jsonl` in `run1/<id>` for every id; on the laptop `kc_corpus_check` (T0.7: the count of the `scenarios/*.json` keys of `refs.sha256`, a text filter) | `g4 inputs: <N> scenarios [ok]`; `g4 inputs: refs.sha256 holds <N> scenario keys [ok]`; `g4 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]`; `g4 inputs: <N> references hold settings.jsonl and objects.jsonl [ok]` | `[FAIL: <n> scenario ids, expected <N>]`; `[FAIL: <k> scenario keys in refs.sha256, expected <N>]`; `[FAIL: manifest <STALE\|UNKEYED\|MISSING> <key>]`; `[FAIL: <id> lacks <file>]` |
| 2 | `build` | `kc_jt ${GP}g4-build "kc_p3_tests" ...` on `jogewindows` (musl); `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000 kc_jt ${GP}g4-runbuild "kc_run" ...` | `g4 build musl: kc_p3_tests [ok]`; `g4 build glibc: kc_run [ok]` | the job's `[FAIL: job <name> exit <n>]` |
| 3 | `unit` | on the musl build: `./kc_p3_tests --list` gives the T names; a name check on that list first (text filters; the registry filter is a SUBSTRING match, §3.9): every name starts with one of `core_ mcu_ motion_ io_ misc_` and holds none of the five tokens anywhere but at position 0; then for each track token `./kc_p3_tests <token>_` with the last line `<n> passed, 0 failed, 0 skipped`, n > 0 and n equal to the number of listed names that start with `<token>_` (exit 77 is a failure) | `g4 unit <track>: <n> passed, 0 failed, 0 skipped [ok]` for `core mcu motion io misc`; `g4 unit total: <T> tests in five groups [ok]` | `[FAIL: test <name>: <token>_ inside the name]`; `[FAIL: test <name>: no track token at the start]`; `[FAIL: unit <track>: <last line>]`; `[FAIL: unit <track>: <p> passed but --list names <n>]` (`<p>` is the count of the group's last line and `<n>` the number of listed names that start with `<track>_`; they differ); `[FAIL: no test list]` (the job output holds no `list-begin`) (Changes 49); `[FAIL: unit total: <sum> of <T>]` |
| 4 | `pi` | noble job `${GP}g4-pi --cpus 4 --time 20`: first `rm -rf $KC_WORK/out/pi; mkdir -p $KC_WORK/out/pi` (a rerun of the job name would otherwise nest the copy as `out/pi/<id>/pi`), then for every scenario `kc_ref.py --scenario <f> --pi-only --inputs $KC_INPUTS` and `cp -a /home/pi $KC_WORK/out/pi/<id>` (the `RatOS` link is kept); it needs no core code, so it runs in full on every branch | `g4 pi: <N> private homes built [ok]` | `g4 pi <id> [FAIL: kc_ref exit <n>]` |
| 5 | `run` | `kc_jt ${GP}g4-run` on `jogelab-vm`: per id `./kc_run --scenario <file> --inputs $KC_INPUTS --pi $KC_WORK_PI/<id> --out $KC_WORK_OUT/<id>` (paths below `/shared`); the dictionaries by the scenario's `dict` and `rpi_dict` | per id `g4 run <id>: objects=<n> settings=<n> events=<n> k=<n> startable=true [ok]` (from the `kc_run:` last line) | `g4 run <id> [FAIL: kc_run exit <n>: <first line>]`; `startable=false` is `[FAIL: not startable]` |
| 6 | `compare` | noble job `${GP}g4-compare --cpus 4 --time 20`: (a) the canary, which needs no core: a copy of the reference of `c00` and of `m01` compared with that reference passes, the same copy with one E row before the marker changed fails with the tag `E events`, and with one `settings.jsonl` line changed fails with `CFG settings`; (b) per id `kc_cmp normalise --dir <out>/<id> --dict $KC_INPUTS/dict/skr2.dict`, then the `compare` command of §8.1 | `g4 compare canary: self-compare pass, E mutation rejected, settings mutation rejected [ok]`; per id `g4 compare <id> [ok]` (the kc_cmp lines are printed above it), printed only when the verdict line is exactly `kc_cmp: PASS channels=m,m2,e,k,cfg,obj classes=C cut=config` (the 12 ids with two MCUs: `c00` to `c04`, `w1` and its six variants) or `kc_cmp: PASS channels=m,e,k,cfg,obj classes=C cut=config` (`m01` to `m20`), every channel line has n > 0, the `cfg`, `obj`, `e cut` and `k cut` counts equal `settings=`, `objects=`, `events=` and `k=` of the stage 5 line of that id (the run ends at the marker, so its totals are the cut's), and the normalised got `m.jsonl` and `m2.jsonl` have exactly as many lines as the `m C` and `m2 C` counts (a record sent after the state turned ready is class D, S or X, which `--classes C` leaves out); `g4 compare: <N> of <N> scenarios equal [ok]` | `g4 compare canary [FAIL: <which of the three>]`; `g4 compare <id> [FAIL: <tag of the first failing kc_cmp line>]` (tags of §5.4); `[FAIL: <id> pass line is <text>]`; `[FAIL: <id> <channel> n=0]`; `[FAIL: <id> <channel> count <a>, kc_run <b>]`; `[FAIL: <id> <file> has <a> lines, class C has <b>]`; exit 3 `STALE` and exit 4 are `[FAIL: kc_cmp exit <n>]` |
| 7 | `labels` | noble: `kc_cmp.py labels --cut config --ref host/test/kc/ref/<id>` for all ids (the E rows up to each `config_end` row: labels registered after the cut are outside plan 2's table, §4.4); native: `./kc_run --list-labels`; the sorted sets are compared with `comm -13` (reference minus table) | `g4 labels: <n> reference labels, all in the table [ok]` | `g4 labels [FAIL: <n> reference labels not in the table: <first five>]` |
| 8 | `thermistor` | `./kc_p3_tests io_thermistor_` on the musl build (4 tests, 0 skipped) and, in noble (the Alpine job has no `/shared`), on BOTH sides (the got side `<out>/<id>/m.jsonl`, already normalised by stage 6, and the reference `host/test/kc/ref/<id>/m.jsonl`, normalised by `kc_ref_all.sh`), a `grep -c` of the pattern `"text":"query_analog_in oid=<oid> clock=[0-9]* sample_ticks=[0-9]* sample_count=8 rest_ticks=[0-9]* min_value=<min> max_value=<max> range_check_count=4"` for `c00` oid 18 (12005, 32303) and oid 26 (652, 32332) and for `m01` oid 13 (1290, 32303); each count must be 1 | `g4 thermistor heater_bed min_value=12005 max_value=32303 [ok]`; `g4 thermistor extruder min_value=652 max_value=32332 [ok]`; `g4 thermistor bare1 min_value=1290 max_value=32303 [ok]` | `[FAIL: thermistor <name> <got\|reference> holds <n> matching lines]` |
| 9 | `sanitizers` | `-DKC_SANITIZE=ON` build of `kc_p3_tests` (jogewindows) and `kc_run` (jogelab-vm); the units run; `kc_run` on the private homes of `c00` and `m01`; GM12: `nm` of each sanitized executable must show `__asan_init`, the unit line must match `[1-9][0-9]* passed` | `g4 san unit: <n> passed, 0 failed, 0 skipped [ok]`; `g4 san run c00 [ok]`; `g4 san run m01 [ok]` | `[FAIL: san <what>]`; any `AddressSanitizer` or `runtime error:` line; a missing `__asan_init` |
| 10 | `paths` | shared (`kc_stage_paths`): guard, clean tree, `paths head <sha>`, the numerics lint job | the shared lines | the shared criteria |
| 11 | `old` | shared (`kc_stage_old`): the old suites with the floors of D39 (`ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` match 936, `gcode_rt_diff --synthetic` match 106, `cfg_tests` 34169), `Total Tests: 9`, the `ph::kc` symbol check, `cc_check.sh` | the shared lines | the shared criteria |

The C0-C4 criteria of D1 are inside stage 6: `kc_cmp m C <n>/<n> [ok]` (the C class with `allocate_oids` and `finalize_config crc`), `kc_cmp m2 C 2/2 [ok]` (owner chain), `kc_cmp cfg ...`, `kc_cmp obj ...`, `kc_cmp e cut ...`, `kc_cmp k cut ...`; `startable()` true is inside stage 5. A stage that prints no `[ok]` fails. G4 reads `host/test/kc/ref/<id>` only inside noble (the link target is a cluster path; F5 C12). The gate track's `test_gate.sh` fixtures (milestone A for stages 1 to 4, milestone B for 6) pin the stage lines with canned output: a `--list` that holds `motion_stepper_gear_ratio_default` makes stage 3 print `[FAIL: test motion_stepper_gear_ratio_default: io_ inside the name]`; a canned compare output whose verdict line lacks `cfg` makes stage 6 print `[FAIL: <id> pass line is <text>]`, a `cfg` count that differs from `settings=` prints `[FAIL: <id> cfg count <a>, kc_run <b>]`, and a canary whose mutated copy passes prints `[FAIL: ...]` (the stage can therefore be checked before M.1).

### 8.3 Branch runs (`--branch`, `--track p3`): which stages are partial

`kc_partial "needs <tracks>"` is used for a stage the branch cannot run; the merged tree has none.

**How `g4.sh` knows the branch** (G1): `kc_gate.sh` knows only `--track p3` for all seven worktrees, so `g4.sh` reads the branch from `git symbolic-ref --short HEAD` (`s3-<track>`, §2.1). It holds the table below once, as a pure function `g4_branch_stages <branch>` (it prints the stage numbers that run in full and the group of stage 3, and returns 1 for an unknown name); `lib.sh` does not repeat it. Under `--branch` any other name is `[FAIL: --branch on <name>: not a track branch of §2.1]`; a stage outside the row of the branch prints its partial note through `kc_partial`; without `--branch` no stage is partial. `test_gate.sh` has one fixture per row (it sources `g4.sh` and calls the function) and one for an unknown name.

| Branch | Stages that run in full | Partial (note) |
|---|---|---|
| `s3-base` | 10, 11 (the shared stages: `g4.sh` has no other stage until HO-G, so the base runs `--only 10,11` and `--dry-run`, §2.1) | 1 to 9 are not implemented yet |
| `s3-core` (after HO-G) | 1, 2, 3 (group `core`), 4, 9 (unit part), 10, 11 | 5 to 8 and 9's `kc_run` part (`needs mcu motion io misc`) |
| `s3-mcu` | 1, 2, 3 (group `mcu`), 4, 9 (unit part), 10, 11 | 5 to 8 and 9's `kc_run` part (`needs motion io misc`); and `kc_p1_tests dict_` via G1 `--only 1,2` |
| `s3-motion`, `s3-io`, `s3-misc` | 1, 2, 3 (own group), 4, 9 (unit part), 10, 11 | 5 to 8 and 9's `kc_run` part (`needs <the other two constructor tracks>`); stage 8 runs its `io_thermistor_` tests on the `io` branch |
| `s3-gate` | 1, 2, 3 (group `core`: the base's four tests), 4, 9 (unit part), 10, 11 | 5 to 8 and 9's `kc_run` part (`needs every track`) |

Stage 1 runs in full from T0.6 on (the references hold the new artifacts). A branch has no test in the groups of the other tracks, so stage 3 runs only its own group (`core` on `s3-gate`).

### 8.4 Updates to the shared gate machinery (T0.7, D38, F12)

| Place | Change |
|---|---|
| `lib.sh` | T0.5, before the re-key: `KC_CORPUS_N=32` (the one literal) and the pins `KC_REF_TEST_FILES_N=12`, `KC_NEG_N=42`. T0.7: `KC_GATES`, `KC_STAGES_G4`, `kc_gate_script`, `kc_corpus_check <line prefix>` (`grep -cE '^[0-9a-f]{64}  scenarios/[^/]+/[^/]+\.json$' host/test/kc/refs.sha256` must equal `KC_CORPUS_N`; it prints `<prefix> refs.sha256 holds <n> scenario keys [ok]` or `<prefix> refs.sha256 [FAIL: <n> scenario keys in refs.sha256, expected <N>]`; G0 stage 1 calls it with `inputs` and G4 stage 1 with `g4 inputs:`, next to their id count of `kc_scn.py list`, which is also compared with `KC_CORPUS_N`). T0.8: the old-suite floors (D39) |
| `kc_gate.sh` | the `--track` case gains `p3) PFX=s2-p3- ;;`; usage text; the default prefixes read from the table |
| `g0.sh` | T0.5, before the re-key (every G0 stage that T0.6 runs reads them: lines 20, 243, 273-274, 298, 360, 388, 405, 452, 494, 574 of `372ceb8`): `G0_EXPECT` becomes `$KC_CORPUS_N`; `nfiles -ne 10` becomes `-ne $KC_REF_TEST_FILES_N`; the neg-suite line reads `$KC_NEG_N` (`neg-suite: ok (42 mutations rejected, self-compare pass)`); `chans()` (the `channels` mode of the embedded `g0h.py`) appends `cfg,obj` whenever `e` is in the scenario's list, so stage 3 compares the two new artifacts of runs 2 and 3 with run 1 like every other channel (`mchannels` is unchanged; G7). T0.7: the `kc_corpus_check` call in stage 1. T0.1, T0.12: the I1, I3 and PH items of §9 |
| `g1.sh`, `g2.sh`, `gchip.sh` | T0.7: `kc_ref_all: 28 ok, 0 failed` and `cnt != 28` (G1 stage 5, `g1.sh:468-476`, message included) and `GCH_TAPES=28` (`gchip.sh:16`) read `$KC_CORPUS_N`; `g2.sh` computes its reference counts from the ids it finds and holds no corpus literal in code (its comments that name 27 are reworded); `G2_MIN_M=20` and the M-class regex are not corpus counts and stay; `GCH_QEMU_DEFAULT` stays (a coverage choice, plan 3's Task 0 widens it: PC9) |
| `test_gate.sh` | `want_list` gains G4; the stage total is computed from the table; the check count is its own counter (the literal `24` goes); one check that `grep -nE '\b(27\|28)\b' host/tools/kc_gate/g?.sh host/tools/kc_gate/gchip.sh \| grep -vE -e '--time 28' -e ':[0-9]+:[[:space:]]*#'` prints nothing (the two `--time 28` lines `g1.sh:254, 310` are minutes, and comment-only lines are exempt: `g0.sh:387`, `g1.sh:456`, `g2.sh:22, 451` are reworded to name no number); a fixture run with `N+1` scenario keys prints `N+1` where the old script printed 28 |
| `test_corpus.py` (keyed, T0.4) | `IDS` gains `c01`-`c04`; `scenario_path` still looks in `c`, `m`, `w`; the test names, counts and dry-run lines that carry 28 follow (§9 T0.4) |
| P10 pins | `GCH_TAPES`, the QEMU set and the selftest counts move with `KC_CORPUS_N`; the new tapes `c01`-`c04` are packed and replayed by G2/GCH like the others (the QEMU default set `w1 m01-m05` is unchanged) |

---

## 9. Task 0: the items, with defects, fixes, files and proofs (D7, D37)

Sources: the plan 1 final review (`stage2-groundwork/plan1-sdd-archive/final-review.md`: I1-I8, F1-F14, the catalogue of minors) as re-grepped at `372ceb8` in F4 part B, and ASB "Open items". Line numbers are those of `372ceb8` (the history was rewritten on 2026-12-05: every SHA that ASB quotes, `0841614`, `62b947b` and the rest, names a commit that no longer exists; documents of plan 2 quote `372ceb8` and the guard base `fb5598c`). Task 0 edits files that are frozen by agreement (`lib.sh`, `kc_gate.sh`, `kc.cmake`, `kc_noble.sh`, `kc_check_paths.sh`): this is the controller's exception, stated once. "Keyed" = hashed in `refs.sha256` as `input:harness/<f>` (every `host/tools/kc_ref/*.py`). All tasks run in `wt-s3-base`, in the order of §2.3, each followed by a review and a fix round (P1C R4).

### T0.1 I1: the run1 probe (files: `g0.sh`, `kc_ref_all.sh`, `test_gate.sh`)

**Defect.** `g0.sh:19` `G0_SSH="ssh -o BatchMode=yes"` has no `ConnectTimeout`; `g0_run1_complete` (`:336-341`) runs one ssh with its output to `/dev/null` and every non-zero status, an ssh failure (255) included, means "regenerate"; `stage_G0_virtual` (`:343-411`, keep condition `:352`, regeneration `:356`) then runs `kc_ref_all.sh host/test/kc/scenarios "$GW/run1" --jobs 4 --tag r1`, whose `job_cmd` (`kc_ref_all.sh:82`) replaces every directory of run1; `m.jsonl` of 13 of the 28 differ between runs in `fo` only (amendment 88), so `refs.sha256` fails on 13 keys until the controller re-keys. A scenario added to the laptop (plan 2 adds four) makes the probe fail the same way.

**Fix.** (1) `G0_SSH="ssh -o BatchMode=yes -o ConnectTimeout=15 -o ServerAliveInterval=15"`. (2) A function `g0_run1_state <GW>` over one ssh prints one word: `complete` (every laptop id has `m.jsonl`, `meta.json`, `t.tape.jsonl` below `run1`), `absent` (the directory `<GW>/run1` does not exist), `missing <ids>` (it exists, every directory in it is complete, some laptop ids have no directory), `incomplete <ids>` (a directory exists that lacks a file) or `unreadable` (the ssh status was not 0). Run 1 of stage 3: `complete` -> the existing keep line; `absent` -> generate; anything else -> `virtual run 1 [FAIL: run1 is <state>: repair it, add the ids with kc_ref_all.sh --only, or pass --force]` and no regeneration. The state `unreadable` is `virtual run 1 [FAIL: run1 is unreadable: ...]` and no regeneration whatever `--force` is (the words after the colon are the implementer's, but the hint `or pass --force` is not among them: the cluster could not be read, so nothing is moved). A non-zero status of the `--force` move is `virtual run 1 [FAIL: cannot move run1 to <name>]`: `g0_run1_prepare` returns 1, never 0 and never prints the `[ok]` line (Changes 50). Under `--force` and a state other than `absent` or `unreadable`: first move `<GW>/run1` to `<GW>/run1.prev.<date>` on the cluster (when that name exists, to the first free `run1.prev.<date>-2`, `-3`, ...: a failed regeneration leaves a partial run1 and a `run1.prev` behind, and a rerun on the same day must not be refused), print `virtual run 1: previous run1 kept as <name> [ok]`, then generate; with the state `absent` there is nothing to move and the move is skipped. Rollback after a failed regeneration (the state is then `incomplete` or `missing`): `rm -rf <GW>/run1 && mv <GW>/<name> <GW>/run1`, then check the tree against the `.sha256` of the NAS tar of (4). (3) `kc_ref_all.sh --only a,b` (new, for the controller's manual use): run only those ids into the output directory, leave the other directories untouched; an unknown id exits 2; exclusive with `--skip`; the last line `kc_ref_all: <n> ok, <m> failed, <s> s` counts the selected ids. (4) The controller makes a verified copy of run1 before T0.3 (`tar` to the first free name `/mnt/nas/stage2-backups/kc-g0-run1-<date>.tar.gz`, `kc-g0-run1-<date>-2.tar.gz`, ... (`test -e` before the redirect, never over an existing tar; Changes 54) with a `.sha256` beside it, checked with `sha256sum -c`); the tar of 2026-12-03 predates every new scenario. (5) The baseline differential (D45): at once, on the unedited tree (no C++ file is edited before T0.11), `kc_jt ${GP}g4-diff0 "gcode_rt_diff" "./gcode_rt_diff $HOSTSRC/test/ratos/golden" <out>` (no single quote in the run string); the 2,199 scenarios must show mismatch 0 and the output line goes to `kc-as-built-p3-base.md`; T0.11 must print the same line. A baseline that already shows a mismatch is a defect of `372ceb8`, not of plan 2: the task stops and the controller rules before any edit.

**Proof.** `test_gate.sh`: a dry-run assertion that the virtual stage's probe command contains `ConnectTimeout=15` and that `--force --dry-run` shows the `run1.prev` move; a PATH-stubbed `ssh` (`G0_SSH` is a plain variable and the stub is found through PATH) that drops its `-o` options and the host word, maps the cluster root of `g0_gw` to a fixture directory with `sed`, and runs the remaining command text with `bash -c`, so the remote snippet of `g0_run1_state` is exercised and not only the stage's reaction to canned words: fixture trees with `run1` complete, absent, with `m02` missing and with `m03` incomplete, and a second stub that exits 255 (`unreadable`): the stage prints the keep line, runs a stub `kc_ref_all.sh` (a marker file), FAILs, FAILs, FAILs, and never runs the stub on the FAIL cases (the two assertions of Changes 50 are folded into the existing checks: `g0_run1_prepare` with `FORCE=1` and the 255 stub returns 1 and leaves no `run1.prev`; with `FORCE=1` and a stub whose `mv` fails it returns 1 and prints the cannot-move text); with `--force` and a complete run1 the fixture shows `run1.prev.<date>`, a second such run the same day shows `run1.prev.<date>-2`, and with `--force` and the state `absent` no move is made. `kc_ref_all.sh --only` is tested through its `--dry-run` output (it contacts no cluster): `--only m01,m02` lists exactly two jobs and ends `dry run, 2 of <N> scenarios`, an unknown id exits 2, `--only` together with `--skip` exits 2.

### T0.2 The guard (files: `kc_check_paths.sh`, `kc_gate/test_check_paths.sh`, new `host/tools/kc_path_exceptions.txt`)

(a) Create `kc_path_exceptions.txt` with the six lines of §4.16 (comment lines carry the reasons: `# A1`, `# A2`, `# A7`). (b) DH9: the pathspec of check e (the marker-word scan) grows from 12 to 16 paths: add `host/tools/kc_gate.sh`, `host/tools/kc_gen_dict.py`, `host/cmake/kc.cmake`, `host/cmake/kc` (the rule says "committed files outside docs/"). (c) Check h gains a `catch (...)` rule (PV7, the `FiberKilled` check): in `host/src/kc` and `host/include/ph/kc` outside `host/src/kc/rt/`, a line that contains `catch (...)` fails unless the same line also contains the text `kc: rethrows FiberKilled` or the line is a comment-only line (its first non-blank characters are `//`, `/*` or `*`). The exemption is needed: `host/include/ph/kc/reactor.h:16-17` are two comment lines that explain the very rule, and a rule that rejected them would fail the guard on the committed tree and the clean-tree assertion of `test_check_paths.sh` (G4). The code above a marked line must be `catch (const FiberKilled&) { throw; }` (a review duty). In the shell: `git grep -n -F 'catch (...)' HEAD -- host/src/kc host/include/ph/kc | sed 's/^HEAD://' | grep -v -E '^host/src/kc/rt/' | grep -v -F 'kc: rethrows FiberKilled' | grep -v -E '^[^:]+:[0-9]+:[[:space:]]*(//\|/\*\|\*)'`. The check count stays 10: the final line is still `kc_check_paths: ok (10 checks, <n> stubs)`. (d) Self-tests in `test_check_paths.sh` (22 mutations M1-M22 and 5 fixtures today; a mutation must make the guard exit 1, a fixture must make it exit 0, and only mutations are counted by the `nmut` pin; the hard-coded count at `:109`, the header and the last line move to **29 mutations and 9 fixtures**). The new mutations: M23 an additive edit of `host/src/cfg/specs.cpp` WITHOUT its exceptions line fails check a naming the file; M24 a changed line (one deleted, one added) of a listed file fails; M25 a deleted-line-only edit of a listed file fails; M26 an edit of `host/cmake/cfg.cmake`, listed, fails (not an allowed path); M27 a marker word in `host/cmake/kc/p1.cmake` fails check e; M28 a marker word in `host/tools/kc_gate.sh` fails check e; M29 `catch (...)` in code without the comment in `host/src/kc/printer/x.cpp` fails check h. The new fixtures: (6) the same additive edit of `specs.cpp` WITH its exceptions line; (7) the `catch (...)` line of M29 with the text `kc: rethrows FiberKilled`; (8) `catch (...)` under `host/src/kc/rt/`; (9) a comment-only line that holds `catch (...)` in `host/src/kc/printer/y.cpp` (the clean-tree assertion covers the two real lines of `reactor.h` as well). The last line becomes `check_paths tests: ok (29 mutations rejected, clean tree and the nine fixtures pass)` (superseded by Changes entries 9 and 23: 31 mutations, eleven fixtures); `g0.sh:307` requires only the prefix `check_paths tests: ok (`, so no gate pin moves. **Proof**: the self-test itself (laptop, bash).

### T0.3 Harness 1: the artifacts and the E additions (keyed: `hooks.py`, `kc_ref.py`, `kc_scn.py`, `test_channels.py`, `test_vtime.py`, `test_kc_ref_w1.py`; new `test_artifacts.py`; unkeyed: `kc_noble.sh`)

- `hooks.py`: the E additions of §5.3 (`load_hit`, `add_object`, `invoke`, `config_end`); `install_cfg` (settings snapshot and writer, §5.2) and `install_obj` (objects snapshot at the marker); `CHANNEL_FILES` += `cfg: settings.jsonl`, `obj: objects.jsonl`; `commit_channels` writes both from memory; the effective channel set adds `cfg` and `obj` whenever `e` is recorded (D27); `install()` calls them.
- `kc_ref.py`: `CHANNELS` += `cfg`, `obj` (and the list of stale files it unlinks at `:377-378`); `--pi-only` (§5.8); PH8 (the `.kc_noble_home` marker, §5.8); I5, keyed half: `--cost-per-1000-steps-ms` with a non-zero value exits 2 with `kc_ref: --cost-per-1000-steps-ms must be 0 (inert, amendment 90)` before anything is written (next to `:311`).
- `kc_scn.py`: `CHANNELS` += `cfg`, `obj`; I5: `_check` rejects a non-zero `cost.per_1000_steps_ms` with `cost.per_1000_steps_ms must be 0: the knob is inert (amendment 90)`.
- `kc_noble.sh` (T0-owned): writes `<work>/pi/.kc_noble_home` in its `mkdir -p` step; a relative `--fetch` LOCAL_DIR exits 2 (`kc_noble: --fetch LOCAL_DIR must be absolute`, F1 Q10).
- Tests: `test_artifacts.py` (runs in noble on a tiny invented config through the real `kc_ref`, no owner text): `settings.jsonl` starts with the entries of the bare config's `mcu` reads and every line has the seven keys in order; a re-read with another default keeps the first `acc`; `file` is false for a default and true for a file option; the tuple tag; `objects.jsonl` starts `gcode gcode_io webhooks configfile pins error_mcu mcu` and holds `NoneType` entries; E holds `load_hit` for `mcu`, `add_object` for `pins`, `invoke` rows for `klippy:mcu_identify`, `klippy:connect`, `klippy:ready` and none for `klippy:shutdown`, and exactly one `config_end` whose `k` equals the K rows written before it; the E rows with the four new kinds removed and `i` dropped equal what the unpatched hooks write (proves nothing else moved). `test_vtime.py`: delete `StepCostCase` (`:327-360`) and the `FakeLib` that returns `n` (`:311-325`); add `StepCostInert` (reads `host/test/kc/tape/*.tape.jsonl`, asserts that every `itersolve_generate_steps` row has `"r":0`, counts the rows it checked and fails on a total of 0, and requires the `w1` tape to be present and to hold at least one such row: over an absent or empty directory a bare loop would pass without checking anything, and `kc_noble.sh` copies `host/test/kc` with its `tape/`). A tape shows only what the recorded run returned; the C7 "real-chelper test" is the pair of existing asserts `KC_CHECK_EQ(sk.generate_steps(...), 0)` through the vendored library at `host/test/kc/p1/test_chelper.cpp:87, 189`, which T0.14 cites in the as-built note. `test_kc_scn.py`: a scenario with `per_1000_steps_ms` 0.5 raises `ScnError`. `test_kc_ref_w1.py`: `kc_ref.py --cost-per-1000-steps-ms 1` exits 2 and writes nothing; `build_pi` with `PI` at a plain directory that holds a file exits 2 and the file survives (PH8). `test_channels.py`: the channel tables.

### T0.4 Harness 2: `autosave`, c01-c04, the corpus constant of the tests (keyed: `kc_scn.py`, `kc_ref.py`, `test_kc_scn.py`, `test_corpus.py`; new `test_autosave.py`; scenario files)

`kc_scn.py`: the `config.autosave` schema and `render_autosave` of §5.8; `kc_ref.py`: `build_pi` appends the block; the four scenario files `c01.json` to `c04.json` of §5.8 (data only, no owner text); `test_corpus.py`: `IDS` gains the four ids (32, sorted bytewise) and every assertion that carries 28 follows: `test_list_prints_the_28_ids_sorted_bytewise` becomes `..._32_ids_...` (`len(ids)` 32), `kc_scn: ok (32 scenarios)`, `test_all_28` becomes `test_all_32` (`kc_ref_all: dry run, 32 of 32 scenarios, nothing executed`), `test_skip_leaves_26_of_28` becomes `test_skip_leaves_30_of_32` (`30 of 32`); the `SIX` channel assertion of `test_channels_and_config` covers `c01`-`c04` as it covers `c00`, and a new `test_autosave_scenarios` pins their `config` objects (`kind` `owner` and the autosave items of §5.8) and `expect` `{"end":"eof_restart"}`; `test_autosave.py` (noble, no Klipper run): the bytes of `render_autosave` for one item, for two items in one section and for two sections; `_check` rejects an empty section, an option with `=`, a value with a newline, 21 items; `build_pi` appends to a `printer.cfg` that has no trailing newline and to one that has; `kc_scn.py list` prints 32 ids.

### T0.5 Harness 3: the comparator and the corpus pins of G0 (not keyed: `kc_cmp/*`, `lib.sh`, `g0.sh`, `test_gate.sh`)

§5.5 in full: channels `cfg` and `obj`, `--cut config`, `labels` (with `--cut`), `rekey-check`, neg-suite 42, `mjsonl_hash` and the new `REF_FILES`, `.gcode` keys, PH3, PH4; the tests `test_cut.py` (rows after the marker differ: pass with `--cut config`, fail without; a row before it differs: exit 1 `E events`; no marker: exit 4; the K cut with a longer `k.jsonl`; `--cut` with `s` or `t`: exit 2; `--classes S --cut config`: exit 2; `--cut config` without `--classes` selects class C; `cfg` and `obj` compared whole), `test_labels.py` (a synthetic `e.jsonl` gives the exact `label ...` lines and the count line; `--cut config` drops the labels after the marker and exits 4 without one), `test_rekey.py` (§5.5), `test_cmp_cli.py` (PH3 and PH4 mirrored cases: `compare` on two directories without `m.jsonl` exits 4; a two-channel run's PASS line names two channels), `test_manifest.py` (two `m.jsonl` differing only in `fo` hash equal, one differing in `bytes` is `STALE`, `scan_keys` reports `.gcode`), `test_neg_suite.py` (42). `neg_suite.py:355-358` builds its own manifest with `file_hash` of the same files and follows `mjsonl_hash`.

The corpus pins that G0 reads move here, BEFORE the re-key (F04, G2; §8.4): T0.6 runs G0 stages 3 and 4 and then all ten on 32 references, and `g0.sh` of `372ceb8` still expects 28 (`G0_EXPECT=28`, `nfiles -ne 10`, the neg-suite line with 36). `lib.sh` gains `KC_CORPUS_N=32`, `KC_REF_TEST_FILES_N=12` and `KC_NEG_N=42` (§8.4); `g0.sh` reads them (`G0_EXPECT=$KC_CORPUS_N`, the test-file count, the neg-suite line) and its `chans()` appends `cfg,obj` when `e` is listed (G7). Between here and T0.6 step 5 `refs.sha256` still holds 331 keys, so G0 stages 1 and 8 cannot pass; T0.6 runs neither before step 5. **Proof**: `bash host/tools/kc_gate/test_gate.sh` (a check that `g0.sh` holds no `G0_EXPECT=28` and reads the three pins) and, on the cluster, G0 stage 2 (`selftest`) with 12 `kc_ref` test files and `neg-suite: ok (42 mutations rejected, self-compare pass)`.

### T0.6 THE re-key (cluster; the controller commits)

Precondition: T0.1-T0.5 committed on `s3-base`, clean tree, the verified NAS tar of run1.

1. `kc_gate.sh G0 --track p3 --only 3 --force`: moves run1 to `run1.prev.<date>` (the first free name of T0.1, named by the line `virtual run 1: previous run1 kept as <name> [ok]`), regenerates all 32 references (the harness of T0.3-T0.5) with runs 2 and 3 compared with run 1 on every channel of the scenario, `cfg` and `obj` included (T0.5). Expected: 32 `ok`. A regeneration that fails part-way leaves a partial run1: the rollback of T0.1 (`rm -rf <GW>/run1 && mv <GW>/<name> <GW>/run1`, checked against the NAS tar) restores the old references before the next try; the cap per job is the 10-minute default of `kc_noble.sh`; a scenario that needs more is reported, not worked around (Changes 43).
2. Safety comparison, one noble job `${GP}g0-rekey`: `kc_cmp.py rekey-check --old <GW>/<name> --new <GW>/run1` (§5.5) must end `kc_cmp: rekey PASS ids=28`: the harness change altered no old channel (`m`, `m2`, `k`, `s`, `t`), no old `meta.json` value (volatile keys aside), and the new E equals the old E once the four new row kinds and the `i` field are dropped. Any difference stops the task.
3. c01-c04: the regenerated values equal the column of §5.8 (`finalize_config crc`, the changed lines, line counts, `allocate_oids count` 30 for c04); a difference is investigated before the references are accepted.
4. `acceptance.json`: the controller moves the committed file aside, runs `kc_gate.sh G0 --track p3 --only 4` (first-run path: writes the 32-entry summary), checks that the 28 old verdicts equal the saved ones (divergence counts may differ), keeps the new file; c01-c04 `accepted` (UNVERIFIED until screened).
5. In noble, on the job's own copy (job `${GP}g0-manifest`, with the two `--sync` flags and `--inputs $KC_INPUTS`: without `--inputs` the `input:` keys are `UNCHECKED` and the count is lower): `kc_cmp manifest --check` prints `UNKEYED <key>` for the 119 new keys (64 `settings.jsonl` and `objects.jsonl`, 32 of c01-c04, 21 `.gcode`, 2 harness tests); `kc_cmp manifest --add` of exactly those keys (collected with `sed -n 's/^UNKEYED //p'`); `kc_cmp manifest --update`, which re-hashes the 331 old keys and never adds one; then `kc_cmp manifest --check` must end `manifest: ok (450 keys checked, 0 unchecked)` with no `UNKEYED`, `MISSING` or `STALE` line (§5.6; the actual number goes to the as-built note). The controller copies `refs.sha256` back and sets its `# generator:` line by hand to the last commit that touched `host/tools/kc_ref` or `host/tools/kc_cmp` (`--update` never rewrites a header; the committed commit is lost); a second `--update` leaves the file byte-identical (G0 stage 8).
6. `kc_gate.sh G0 --track p3` (all ten stages) on the committed tree: `GATE G0: PASS`.
7. A new verified tar (+ `.sha256`) on the NAS at the first free name `kc-g0-run1-<date>.tar.gz`, `kc-g0-run1-<date>-2.tar.gz`, ... (`test -e` before the redirect; an `ls -l` of the tars shows that the old one is still there; Changes 54); the old tar stays; `run1.prev.<date>` stays until the owner says otherwise.
8. The controller refreshes `host/test/kc/tape/` and the `ref` link in every worktree (§2.1).
9. The label inventory (job `${GP}g0-labels`): `kc_cmp.py labels --cut config --ref <GW>/run1/<id>...` over the 32 ids; the list goes to `kc-as-built-p3-base.md` (T0.14) and T0.10a seeds `kLabelsCore` from it.

### T0.7 F12 rest: the corpus check and the gate and track table (files: `lib.sh`, `kc_gate.sh`, `g0.sh`, `g1.sh`, `g2.sh`, `gchip.sh`, `test_gate.sh`)

The table is §8.4; the defect is that adding a scenario, a `kc_ref` test file, a gate or a track changes every item of ASB's list and nothing finds them for you. The constants themselves (`KC_CORPUS_N`, `KC_REF_TEST_FILES_N`, `KC_NEG_N`) and G0's reads of them moved to T0.5; what stays here needs the 32 scenario keys of `refs.sha256` that exist only after T0.6 step 5: `kc_corpus_check`, called at G0 stage 1 and at G4 stage 1 (pass and FAIL lines in §8.4), and the gate and track table (`KC_GATES`, `KC_STAGES_G4`, `kc_gate_script`, `--track p3`), plus the literals of `g1.sh` and `gchip.sh`. **Proof**: `test_gate.sh` computes the stage total from the table (`53`), has its own check counter, a check that `grep -nE '\b(27|28)\b' host/tools/kc_gate/g?.sh host/tools/kc_gate/gchip.sh | grep -vE -e '--time 28' -e ':[0-9]+:[[:space:]]*#'` prints nothing (the two `--time 28` lines are minutes and comment-only lines are exempt, §8.4), and a fixture `refs.sha256` of N+1 scenario keys makes `kc_corpus_check inputs` print `inputs refs.sha256 [FAIL: N+1 scenario keys in refs.sha256, expected N]`, and a fixture of N keys prints `inputs refs.sha256 holds N scenario keys [ok]`.

### T0.8 Gate machinery minors (files: `kc_gate.sh`, `lib.sh`, `g1.sh`, `g2.sh`, `g3.sh`, `gchip.sh`, `test_gate.sh`, `test_paths_lint.sh`)

| Item | Location | Fix | Proof |
|---|---|---|---|
| GM5 | `kc_gate.sh:28, 76`; `gchip.sh:83` | print `gate: override GATE_TOOLS=<v>` and `gate: override GCH_FW_DIR=<v>` like the `KC_*` variables | `GATE_TOOLS=/x kc_gate.sh G0 --dry-run` prints the line |
| GM6 | `kc_gate.sh:70-76, 142-146` | with test knobs active the last line carries ` (test knobs active: <names>, not a verdict)` | fixture run with a knob |
| GM7 | `lib.sh:134-141, 170-173` | floors `ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` match 936, `gcode_rt_diff --synthetic` match 106 and a `cfg_tests` floor 34169 (D39); `Total Tests: 9` stays. `cfg_tests` runs today only inside `ctest`, so no line exists to read: `KC_OLD_RUN` gains `echo "cfg_tests: $(./cfg_tests \| tail -1)"`, the `sed` that turns the `N passed, M failed` lines into `passed N failed M` gains `cfg_tests`, and `old_atleast cfg_tests passed 34169 failed` is added | a canned `old.run` with `ph_tests passed 20000` prints `[FAIL`; one with `cfg_tests passed 100` prints `[FAIL`; one with no `cfg_tests:` line prints `[FAIL: ... missing` |
| GM8 | `kc_gate.sh:79` | `GATE_PREFIX` must match `^[A-Za-z0-9][A-Za-z0-9._-]*$`, else exit 2 | `a b`, `../x`, `-x` and an empty value each exit 2 |
| GM10 | `kc_gate.sh:14, 60-66, 85` | the header says a failing `--only` stage prints `GATE <id>: FAIL (<stage>)`; `--only 01` is rejected (exit 2) | `--only 01` exit 2; the failing line pinned |
| GM11 | `g1.sh:148` (`g1_missing`) | compare `FILENAME == ARGV[1]` and require the first file non-empty in subset mode | a call with an empty first file is non-zero |
| GM12 | `g3.sh:260-296` (`G3_SAN_RUN`, the unit-line test `*" passed, 0 failed, 0 skipped"`), `g2.sh:191-200` | `nm <exe> \| grep -c __asan_init` must be above 0 and the unit line must match `[1-9][0-9]* passed` | canned lines `0 passed, 0 failed, 0 skipped` and a missing `__asan_init` each FAIL |
| GM16 | `lib.sh:100` | demand the exact guard line `kc_check_paths: ok (10 checks, <n> stubs)` with `n = 3 - [refs.sha256 exists] - [numerics_lint.py exists]` | a stub guard that prints `2 stubs` while both files exist FAILs (`test_paths_lint.sh`) |

### T0.9 I4: job names carry a hash of the file list (files: `lib.sh`, `kc_p10_cluster.sh`, `test_gate.sh`)

**Defect.** `jogelab-build.sbatch:78-79` copies `host/` into a node-local directory named after the job (`W=/var/tmp/ratos-esp-build-$NAME`, `:28`) with `cp -r` and never deletes: a file deleted or renamed under `host/` stays in the copy of every reused name (a removed `test_*.cpp` is still globbed, built and run). Plan 2 adds and may rename files.

**Fix (kc side).** `lib.sh` gets `kc_job_suffix`: 8 hex characters of the SHA-256 of the bytewise-sorted list of the names of the files and links that the rsync of `jogelab-test.sh:27` sends (`find host \( -type f -o -type l \)` minus `build/`, `.venv/`, `test/ratos/ref/`, `__pycache__/`; names only, so an uncommitted `rm` or `mv` and the gitignored `golden/`, `tape/`, `skr2_dict.h` are seen); `kc_jt` passes `--name "<name>-<suffix>"` to `jogelab-test.sh` while the output file stays `$LOG/<name>.out` (every reader of `$LOG/${GP}...out` keeps working); `jt()` of `kc_p10_cluster.sh:69-91` does the same. The existing greps of `test_gate.sh` (`--name s2-p0-old`) are prefix matches and stay green. Cost: a changed file list is a new name and a full build (about 80 s on `jogewindows`; the build directories are pruned after 3 days). **Owner's part**: `jogelab-build.sbatch:78-79` (`rm -rf "$W/src"` before the copy, or `rsync -a --delete`; `rsync` on every node is UNVERIFIED) is the owner's script and outside the guard's paths (`kc_path_exceptions.txt` cannot carry it): asked from the owner at plan hand-off (T0.14), not done by plan 2. **Proof**: `kc_job_suffix` in a throwaway repository (as `test_paths_lint.sh` builds one): adding, removing and renaming a file changes it, editing a file's content does not, an untracked but present file changes it.

### T0.10 The skeleton (files: the rows of §3.1; split into T0.10a and T0.10b, Changes entry 25)

Lands every row of §3.1 (T0.10a: all rows except `p3_testenv.h`, which T0.10b lands with the sanitized builds and the shared stages): the headers of §4 as declarations (the five `Dictionary` additions with throwing stubs, `module.cpp` with its real bodies, `units/webhooks.h`), the abstract classes of §4.17, the five `register_<track>_factories` functions with empty bodies, the five label arrays (`kLabelsCore` seeded from the inventory of T0.6 step 9: the shared texts of §4.4 and every further text that more than one track produces), `factories.cpp` and `labels.cpp`, the CMake fragments, `kc_p3_tests` with the one test `core_skeleton_links`, the empty `g4.sh`, and the six-line `kc_path_exceptions.txt` (T0.2). **Proof**: `ninja kc_tests` builds `kc_p3_tests` and `./kc_p3_tests` ends `1 passed, 0 failed, 0 skipped` (T0.11 adds three tests: the base ends at 4); `kc_check_paths.sh` ok, which runs the rule-6 patterns over every header text just landed (F07: the comment of `json_real` held the bare word `float`); `cc_check.sh` sees the flags of the new targets (the flags job `s2-p3-base-t10a-flags` prints `flags ph_kc_units 3 3` and `flags ph_kc_p3 2 2`; Changes 46); `kc_gate.sh G4 --track p3 --branch --only 10,11` green; a deliberately wrong declaration in a header (a missing include) is caught by the build; `kc_run` builds on `jogelab-vm` with `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000`, plain and with `-DKC_SANITIZE=ON`, and `kc_p3_tests` builds with `-DKC_SANITIZE=ON` on `jogewindows` (G23: if a build runs out of memory, the node settings that work go to §2.4 as an amendment before gate A relies on them). T0.10b: `test_core_skeleton.cpp` gains one `CHECK`: after `put("a/b.txt", "x")`, `env.vfs().write_replace("/home/pi/a/c.txt", "y") == ph::cfg::kFsOk` (the test count stays 1 and the base gate stays at 4 passed; Changes 45).

### T0.11 The additive edits and one differential run (files: the six of §4.16, `test_core_additive.cpp`)

A1, A2, A7 exactly as §4.16, with the three tests; `old` stage green; then the second cluster run of the full differential: `kc_jt ${GP}g4-diff "gcode_rt_diff" './gcode_rt_diff $HOSTSRC/test/ratos/golden' <out>` (the run string is written in single quotes on the laptop so that the node expands `$HOSTSRC`, and holds no single quote itself; Changes entry 37): the 2,199 scenarios (936 + 135 + 1,128, F3 8) must show mismatch 0 AND the same output line as the baseline run of T0.1 (D45: the baseline separates a regression of the edits from a defect that was already there); both lines go to `kc-as-built-p3-base.md`. Any later amendment of the six additive files repeats this run.

### T0.12 I3: standing runs for the T0 safety nets (files: `g0.sh`, `test_gate.sh`, `cc_check.sh` untouched, new `test_cc_check.sh`, `kc.cmake`)

In G0 stage 2 (`selftest`): (1) one job `kc_jt "${GP}g0-t0" kc_t0_tests 'sh $HOSTSRC/test/kc/t0/run_registry_checks.sh ./kc_t0_tests'` (single quotes, Changes entry 37) whose output must hold `registry checks: ok (5)` (line `g0 selftest registry checks: ok (5) [ok]`); (2) `bash host/tools/kc_gate/test_paths_lint.sh` with last line `paths lint tests: ok (7 checks)`; (3) `test_gen_dict.py` through `jogelab-py.sh --name ${GP}g0-self-dict --also /home/joseph/klipper-esp32-full/skr2-firmware -- python3 -I -m unittest discover -s host/tools/kc_gate -p 'test_gen_dict.py'` with last line exactly `OK` (template: `g1.sh:194-196`); (4) `test_cc_check.sh`: synthetic `compile_commands.json` files, `-mfma` exits 1, a kc object without `-ffp-contract=off` exits 1, `-flto` outside a directory named `lto` exits 1, one good file exits 0 with `compile-commands: 1 kc commands [ok]`; (5) `kc.cmake` writes `KC_TEST_EXES` to `${CMAKE_BINARY_DIR}/kc_test_exes.txt` after the fragment loop; a stage compares it with the executables the gates name (`kc_t0_tests` G0, `kc_p1_tests` G1 and G2, `kc_p2_tests` G3, `kc_p3_tests` G4) and prints `[FAIL: <name> is named by no gate]` for any other; `g0_exes_verdict` also fails with `g0 selftest test executables [FAIL: no test-exes line or no names]` when the line is absent or lists no name, and with `g0 selftest test executables [FAIL: <name> is named by a gate but not built]` for a key of `KC_EXE_GATES` that the list lacks (check order: no names, unknown name, not built; Changes 51). **Proof**: each check has its negative as a canned-output test in the style of `test_gate.sh` check 24.

### T0.13 I7: `VirtualPoller` and `Feed` identical to `vtime.VPoll` and `vtime.Feed` (files: `poller_virtual.cpp`, `poller.h`, `feed.cpp`, `feed.h`, `test_poller.cpp`, `test_feed.cpp`, `p2.cmake`, `g3.sh`; new `host/tools/kc_g3/vp_py.py`, `host/test/kc/reactor/vp_cpp.cpp`)

The C++ side follows Python (`vtime.py` is the keyed reference and stays untouched): report POLLHUP at EOF for a registered feed fd whatever its `in` flag (`poller_virtual.cpp:21-24, 39-44`); `Feed` keeps empty chunks as zero-length arrival stops (`feed.cpp:15`); `feed.h` states that `eof_at = kNever` means the input never ends and the caller maps a null `eof_at` to the last chunk's `at`; `VirtualPoller` gets a runaway limit like `vtime`'s (`void set_limit(double max_virtual)`, declared in `host/include/ph/kc/poller.h`: `wait` throws `std::runtime_error("virtual time limit")` when the clock would pass it); core's `run_config_phase` calls it with `RunOptions::max_virtual_s` and maps that one exception to exit 5 (§4.14). The reviewer's differential is promoted: `vp_py.py` (copied after the marker check from `/shared/home/hpc/ratos-esp/kc/work/s2-fr-vp/vp/`: `vtime.VPoll` over real pipes with scripted sequences; 150 random sequences without the corner features gave identical output, 14 of 81 with a modify after EOF and 13 of 63 with an empty chunk differed) with the three feature switches ON, `vp_cpp.cpp` (tool `kc_vp_run`) and a run inside G3 stage 4 (`cpp`): `g3 vpoll <n> sequences equal [ok]`. Update `test_poller.cpp:25, 29` and `test_feed.cpp:15` to the new expectations. The controller deletes the cluster scratch `kc/work/s2-fr-vp` afterwards. **Proof**: equal outputs with the switches on; a sequence without EOF and a re-arming timer ends at the limit.

### T0.14 Documents

T0.14 writes `docs/dev/kc-as-built-p3-base.md` (the re-key numbers and the NAS tar, the key count, the additive edits and the two differential lines of D45, the F12 table, the floors, the citation of `test_chelper.cpp:87, 189` as the C7 real-chelper test, and the label inventory of T0.6 step 9: every label of `kc_cmp labels --cut config` over the 32 references with its owner array by the rules of §4.4, so that every track sees which constants its array needs) and the owner-decisions paragraph: (1) `jogelab-build.sbatch` must delete or the job name must change (I4); (2) the one laptop `python3 -c` of `jogelab-shard.sh` (GM15: state the exception in P1C 5.4 or switch to `printf %q` as `jogelab-py.sh` does); (3) whether the old-suite baselines of the spec and P1C 5.4's "no Python on the laptop" wording are revised; (4) any download (none is pending); (5) when, and from which account, the repository is published (the publish pass of ASB); (6) deleting `run1.prev.<date>` (and its `-<n>` variants) and the NAS tars. The headings of the note are exactly: `## Re-key`, `## Baseline and second differential`, `## F12 table`, `## Floors`, `## Additive edits`, `## Real-chelper test citation`, `## Skeleton`, `## Deviations from the contract`, `## Label inventory`, `## Reactor suite total`, `## Decisions for the owner` (11), then `## Base gate` (the 12th, added by the plan's Step 5) (Changes 53).

### 9.1 Items of plan 1's open list that move to plan 3's Task 0 (D37)

GM9 (the R4 venv fallback of `kc_noble.sh`), GM14 with PC3 (`GCH_D2` list), PN3 (lint reverse check), PN6 (`nm` of the libm archive, `sites.sh` exit code), PN8 (G1 prefixes in G2's sanitizer pass), PR4 (`ReplayOptions::check_returns`), PR5 with PC1 (`APPEND` of source properties), PR9 (the `Trapq` facade test), PV9 (the generator fold, a `reactor/traces.sha256` re-key), PC2, PC4, PC5, PC9 (widen the QEMU default set to `c00` and `m01`-`m20`), PC13. PN4 does not bind plan 2 (the constructor-time `math` sites of `bed_mesh` are `floor` only, F5 C14); PN5 (the recorder's `SITES` for `mcu.py:523-525`, `tmc2130.py:142, 149`, `toolhead.py:616-617`, `extruder.py:148-149`) moves with them: the plan 2 ports use `pynum` at these sites and the lint enforces the table, but G1 stage 5's recorded inputs for them wait. Plans 3 to 5 keep PR3, PR6, PR8, PH9, PH12, PR13, PN2, PC10 (plan 3 or 4) and PN1, PV2, PV4, PC6-PC8 (plan 5), as ASB says.

---

## 10. Open questions (each with the default chosen)

| # | Question | Default |
|---|---|---|
| Q1 | The exact `by` text of `add_object` and `load_hit` rows for module-level functions (`co_qualname`) and of the `Type.method` of frames inside nested helpers | the reference decides: whatever `hooks.py` writes is the oracle; G4 stage `labels` and the E compare name every difference; a `by` the table lacks is a track fix, not a contract change |
| Q2 | Does any identify, connect or ready handler of the owner chain or of `bare1.kcfg` call `pause`, `dwell` or `completion.wait` (VTB rule 5; F4 7.2.5)? | **Closed: none.** In the pinned source such a call sits only off the config-phase path of these two configs: `ClockSync.connect` (`clocksync.py:42`; file mode runs `connect_file`), `MCU._check_restart` (`mcu.py:654`; reached only with `restart_method: rpi_usb` or a CRC mismatch, neither in the two configs), `SerialRetryCommand` (`mcu.py:40`; a query, which file mode replaces by the fixed answer of `_send_get_config`), `TriggerDispatch.wait_end` (`mcu.py:277`, homing), the `ToolHead` pauses (`toolhead.py:411, 502, 519, 526, 622, 625`: `_check_pause`, `wait_moves`, drip moves, `G4`, `M400`), `GCodeDispatch.request_restart` (`gcode.py:338-339`, the EOF restart, after the cut) and `TMCCommandHelper._query_register` (`tmc.py:143`, a UART read retry at the first driver enable). `register_lookahead_callback` and `note_step_generation_scan_time`, the calls of the last connect handler, hold none. The Python config phase takes 0 virtual seconds (`ready_t0` 0.0 in every reference); `core_start_takes_no_virtual_time` stays as the regression test; a config with `restart_method: rpi_usb` is outside plan 2 |
| Q3 | The K row count at the marker for c00 (`// Klipper state: Ready` only, the init-macro text comes from the 0.1 s timer after the cut) | the marker's `k` decides (§5.4); the expected value is 1 on every scenario (UNVERIFIED until T0.6) |
| Q4 | The TMC table set: whole `tmc2208` plus `tmc2209` tables (about 200 lines of data) or the minimum of the constructor | whole; `DUMP_TMC` text stays out of scope (F2b Q8) |
| Q5 | The kinds Klipper has a module for but the table lacks (a config with `[bme280 x]` and no row) | not startable (D33); a later plan adds rows |
| Q6 | `webhooks` minimum | the endpoint and mux-endpoint maps with Klipper's duplicate texts (`Path already registered to an endpoint`, `mux endpoint ... may have only one key`, `... already registered`); no server; the abstract `WebHooks` of §4.17 is what `motion` and `io` call |
| Q7 | `HostEnv::read_proc_meminfo` in `FixedHostEnv` | returns true with an empty text; the unit ignores the content in file mode |
| Q8 | An aarch64 `kc_run` run | not in G4; G11 repeats the gates on `macstudio` with `-ffp-contract=off` |
| Q9 | The exact output line of the full `gcode_rt_diff` | recorded at T0.1 (the baseline on the unedited tree) and again at T0.11, and the two lines are equal (UNVERIFIED format; the requirement is mismatch 0 over 2,199 scenarios, D45) |
| Q10 | Re-key wall time: 32 scenarios, three virtual runs each, four parallel noble jobs, 10-minute default cap of `kc_noble.sh` per job (Changes 43; plan 1: G0 took 41 minutes for 28) | split the batch into more jobs if one exceeds the cap; the cost is the cluster's, not a contract matter |
| Q11 | Whether the owner approves the `jogelab-build.sbatch` change (I4) | asked at plan hand-off; the kc-side hash works without it |
| Q12 | Which old-suite floors the owner wants for the long run (D39 pins today's counts, which rise with later additions) | raise them in the plan that adds tests |
| Q13 | Does plan 2 add a `c05` for the autosave strip path (F5 C6 variant h: autosave lines for options that the chain's files define) and a small set of constructor-error scenarios before the re-key? | no. The strip is `ph_cfg`'s `strip_duplicates` (65 exact autosave vectors in the loader's own gates, `docs/dev/config-loader-as-built.md` Task 9), which kc code reuses through `load_main_config`; constructor error texts are pinned by unit tests (D42) and later error scenarios catch a slip (CR C11). Both additions are data only (`kc_ref_all.sh --only`, `manifest --add`, one `KC_CORPUS_N` bump) and need no re-key, so plan 3's Task 0 can add them. If the owner wants them in plan 2 the counts of this file change (33 scenarios, 460 keys, 10 more keys per scenario) and the controller amends them before T0.4 |

---

## Changes after the plan authors

Each entry amends the section it names and wins over any older wording. "Why" is one line. Entries are added by the controller only, numbered from 1, with the source in brackets (`[controller, after <task>, <date>]`).


Source of every entry below: `[controller, after the plan authors, 2026-12-06]`. They apply the authors' proposed edits and settle the cross-track conflicts between the eight plan files; where two authors disagreed, one name or one owner won and the losing plan file was edited to match. The opening paragraph's "C1-C20" is "C1-C22": rulings C21 (HO-G) and C22 (no c05) are binding too and are restated in §2.2 and §9.1.

1. **inputs not in git** (amends §2.1 last paragraph). Add `host/test/kc/golden/{reactor,num,chip}` to the inputs every worktree needs (copied from `W`), besides `skr2_dict.h`. Why: the base gate runs G3 `--only 1,2,4,5,7,8` (stage 4 reads `golden/reactor`, which only stage 3 writes), G1 stage 5 and GCH without regenerating them.
2. **G0 commands at T0.6** (amends §2.3, §2.4 row "the re-key", §9 T0.6 steps 1 and 4). `kc_gate.sh` has no `p3)` case until T0.7, which follows T0.6, so T0.6 runs `GATE_PREFIX=s2-p3-base- bash host/tools/kc_gate.sh G0 --track p0 ...` (the identical job prefix `s2-p3-base-`); from T0.7 on `--track p3` works. Why: T0.6 precedes T0.7.
3. **absolute `--fetch` and its callers** (amends §3.2 `kc_noble.sh` row, §9 T0.3, §9 T0.8). The rule "a relative `--fetch` LOCAL_DIR exits 2" stays and is T0.3's, together with the conversion of its four callers to `"$ROOT/<dir>"` (`g0.sh` stages 4 and 8, `g2.sh` `hexf`, `g3.sh` stage 3; `kc_gate.sh` sets `ROOT` before it sources them), so T0.3 also edits `g0.sh`, `g2.sh` and `g3.sh`; T0.8 keeps only the lint that no relative LOCAL_DIR returns; T0.13 uses an absolute path. Why: `kc_noble.sh` does `cd` to the worktree root before `rsync`, existing callers pass relative paths, and T0.6 runs G0 stage 4 before T0.8.
4. **the base as-built note and the D45 lines** (amends §3.2 last row, D45, §9 T0.1, T0.6, T0.11, T0.14). T0.1 and T0.11 write their `gcode_rt_diff` line into their commit body and into the gitignored `host/test/kc/out/diff0.txt` and `diff1.txt`; `docs/dev/kc-as-built-p3-base.md` is created by T0.6 (a one-line title, `## Re-key`, `## Label inventory`) and completed by T0.14, which copies both differential lines into it. Why: T0.1 and T0.11 run before T0.6 and T0.14, and §3.2 gives the note one creating task.
5. **the run1 decision as a function** (amends §9 T0.1 stage structure). The run-1 decision is `g0_run1_prepare <GW>` (returns 0 generate, 10 kept, 1 FAIL printed), called by `stage_G0_virtual`; the T0.1 proof calls it with the stub `ssh` instead of running the stage. Why: the stage goes on to runs 2 and 3 and a cluster compare job, which a fixture cannot stub.
6. **paths lint count** (amends §9 T0.8, §9 T0.12). The last line of `test_paths_lint.sh` is `paths lint tests: ok (7 checks)` (T0.8's GM16 proof adds one check) and T0.12 expects that line. Why: otherwise T0.12's pin fails.
7. **`kc_cmp` output and small choices** (amends §5.4, §5.5). The table lines above are written with single spaces, the real format is the existing `rules.ok_line` padding of the class column to three characters (`kc_cmp cfg     904/904 [ok]`, `kc_cmp e cut 7/7 [ok]`, `kc_cmp m C   45/45 [ok]`), so a parser splits on whitespace; the verdict line carries ` classes=<..>` only when `m` was compared and ` cut=config` under the cut (a run with only `e` prints `kc_cmp: PASS channels=e cut=config`). Choices: `--cut config` with channel `k` but without `e` exits 2 (`--cut config needs channel e when k is compared`); an explicit `--classes` other than `C` with the cut exits 2 (`--cut config selects class C only`); the exit-4 texts are `malformed input: <side> e.jsonl has no config_end row`, `malformed input: <side> k.jsonl has <n> lines, config_end says <K>` and, for PH4, `malformed input: channel m is absent or empty on both sides` (it replaces the old "absent m with --classes fails P2 count" shortcut; three existing `test_cmp_cli` assertions change); `kc_ref.py --pi-only` together with `--out` exits 2 (`kc_ref: --pi-only takes no --out`) and `--channels cfg|obj` without `e` exits 2 (`kc_ref: channels cfg and obj need channel e`); `rekey-check` takes its default ids from `--old` and ignores directories only in `--new`. Why: the plans' tests pin the real strings and the gate track's parser must not assume a column layout.
8. **T0.6 step order** (amends §9 T0.6). The label inventory (contract step 9) runs before the controller's commit, as T0.6 Step 4, so that its output is committed in the base note; the implementer prepares `acceptance.json` and `refs.sha256` in the working tree and only the commit of those two files is the controller's. Why: step 9 needs only the new `e.jsonl` files, and §3.9 reserves only the commit.
9. **ESP-portability include rule** (amends rule 6 and §9 T0.2 (c) and (d)). Check h also rejects, in `host/src/kc/{printer,chan,mcu,motion,io,misc,stubs}` and `host/include/ph/kc/units`, a line that holds `<iostream>`, `<fstream>`, `<filesystem>`, `std::cout`, `std::cerr`, `std::ifstream` or `std::ofstream` unless it is a comment-only line (message `h: ESP-portability: <first>`); `run/`, `replay/`, `codec/`, `shim/` and the test tree are PC code and stay outside; none of these seven directories exists on `372ceb8`. `test_check_paths.sh` gains M30 (`<iostream>` in `host/src/kc/printer/x.cpp`), M31 (`std::cerr` in `host/src/kc/mcu/y.cpp`) and fixtures 10 (`<fstream>` in `host/src/kc/run/run.cpp`) and 11 (a comment-only line), so its last line is `check_paths tests: ok (31 mutations rejected, clean tree and the eleven fixtures pass)`; the check count stays 10. Why: §3 says these directories are ESP-portable and nothing else would stop a PC-only include before stage 4 (Review Focus 2).
10. **PV3 reactor edit** (amends §3.3 row `reactor.cpp`, D35). The core track may edit `host/src/kc/rt/reactor.cpp` (and `reactor.h` only if a declaration must change) for PV3: `sys_pause` throws `std::logic_error` for `waketime >= kNever`, `Mutex::lock` outside a loop throws `std::logic_error`, `pause()` after an exception ended `run()` returns the waketime at once with the clock untouched; D35 ("the Reactor stays unchanged") holds for everything else. Why: plan 1's final review (PV3) probed all three defects; C.15 cannot start Step 3 without the amendment.
11. **`board_pins.h`** (amends §3.3). The core rows gain the private header `host/src/kc/printer/board_pins.h` (the two factory declarations). Why: `factories_core.cpp` names the `BoardPins` factories defined in `board_pins.cpp`.
12. **`run_config_phase` and `kc_run` choices** (amends §4.14). With no MCU sink `m.jsonl` is written empty and `m2.jsonl` not at all; exit 4 still writes the channel files (`meta.json` `"end":"error_exit"`), exits 3 and 5 write nothing; `RunReport::diags` holds the text of every diagnostic in order; exit 4 means `Printer::run()` returned 4; the dictionary of a sink is `dictionary_json[""]` for the sink named `mcu`, else under the sink's own name; a scenario without `dict` has no dictionary; `dict` and `rpi_dict` values resolve as `<inputs>/dict/<value>.dict`. Why: the contract left these open and the tests of C.13 and C.14 pin them.
13. **McuModel additions** (amends §4.12). `McuModel` gains the public `double get_max_stepper_error() const` (the value read as `max_stepper_error`, default 0.000025; `K/stepper.py:101` needs it); `McuEndstop::home_wait(double home_end_time)` and `query_endstop(double print_time)`, `McuTrsync::set_home_end_time(double)` and `stop()`, `TriggerDispatch::wait_end(double)` and `stop()` are declared as `[[noreturn]] void` shells that throw `NotPortedError("<PyClass.method>: plan 3")` (`MCU_endstop.home_wait`, `MCU_endstop.query_endstop`, `MCU_trsync.set_home_end_time`, `MCU_trsync.stop`, `TriggerDispatch.wait_end`, `TriggerDispatch.stop`); the second argument of the `register_flush_callback` callback is `print_time_to_clock(print_time)` (`mcu.py:972`), not `clear_history_clock`; the base (T0.10a) lands in `mcu_model.h` the public declarations of this entry (`McuModel::get_max_stepper_error() const` and the six `[[noreturn]] void` shells, each site text in its declaration comment); the mcu track modifies `mcu_model.h` only for private members (a raw `::command_queue*` per ordinal, `pins_` kept alive by `setup_pin`, the owned `SinkQueue` and `StepperSync` declared so that they are destroyed after the objects that reference them), `friend class McuTrsync;` and the comment fix of the flush callback (U.12), and defines the bodies in its `.cpp` files; no public signature changes (Changes 47). Why: motion's `McuStepper` needs the accessor; D2 requires a shell for every post-cut method.
14. **`mcu_testenv.h`** (amends §3.4, §3.9). The mcu track owns `host/test/kc/p3/mcu_testenv.h` (anonymous-namespace helpers only, no test names): `McuFixture`, `linux_json()`, `edit_dict()`, `sent_equals()`, `crc_of()`, `what_of()`, `FakeStepper`, a fake `error_mcu` row; U.3 creates it. Why: `TestPrinter` always builds `StartArgs{}` without dictionaries, so an `McuModel` test could not identify.
15. **TestPrinter root** (amends §3.1 row `p3_testenv.h`). `p3_testenv.h` (T0.10b) also holds `struct TestRoot { std::shared_ptr<ConfigFileObject> cf; Config cfg; }` and the member `TestRoot TestPrinter::root(const std::string& printer_cfg_text)`: `load_text(env, text)` again, `std::make_shared<ConfigFileObject>(*printer, loaded)`, `printer->registry().set("configfile", cf)`, `return TestRoot{cf, cf->read_main_config()}` (aggregate initialisation from the prvalue: `Config` has only the constructor `Config(Printer&, ph::cfg::ConfigWrapper)` of §4.8, so it cannot be default-initialised and assigned; Changes 52). Why: no unit test can call `load_object` without a root `Config`, and `Printer::read_config` is core-private until HO-3; the misc plan uses it, other tracks may.
16. **motion rows** (amends §3.5, §6.2, §4.17, §6.4 row `named_offsets`). (a) motion owns `host/test/kc/p3/motion_testenv.h` (N.2) and the private headers `host/src/kc/motion/*_impl.h`, `calc.h` and `motion_shell.h`; the shell helper is `motion_shell_handler(site, plan)`; `motion_shell.h` also provides `motion_shell_event`, `motion_shell_timer` and `motion_empty_endpoint` (Changes 56) (the misc track's `shell_handler` in `host/src/kc/misc/shell.h` keeps its name; `shell.h` holds four helpers, `shell_handler`, `shell_timer`, `shell_event` (`EventFn`, §4.5) and `shell_endpoint` (`WebHooks::EndpointFn`, §4.17), Changes 57; the two headers must not share one). (b) `set_trapq` leaves the shell list of the row "(not registered) McuStepper, PrinterStepper, PrinterRail, LookupMultiRail": it is real (`cartesian.py:41` and `extruder.py:178` call it at construction). (c) `get_position` of `ToolHead` (returns `commanded_pos`), `PrinterSkew` (`calc_unskew` of the next transform) and `BedMesh` (the z-mesh-null branch only) and of `NamedOffsetManager` (misc: `next_transform->get_position()` minus the combined offset; `move` stays a shell) are real, because `GCodeMove._handle_ready` (real in the cut) calls `reset_last_position`, which walks the whole transform chain. (d) The row `extruder` has a second late hook named `extruder`, order 20, registered by `register_motion_factories` next to the `toolhead` hook (order 10): Python's `kinematics.extruder.add_printer_objects` is a separate step after `ToolHead`. (e) `McuStepper::get_pulse_duration` returns 0.0 for a None step pulse duration (the signature has no optional; the value is unobservable in the cut). Why: the reasons are in each item.
17. **io files and rows** (amends §3.6, §6.3, §4.17, §4.4). (a) io owns `host/test/kc/p3/test_io_util.h` (I.5; header-only, anonymous namespace, no test names). (b) Table-row unit texts: `adc_temperature` = `PrinterADCtoTemperature`, `temperature_mcu` = `PrinterTemperatureMCU`, `temperature_host` = `TemperatureHost`, the eight other sensor module rows (`bme280`, `ds18b20`, `htu21d`, `sht3x`, `aht10`, `lm75`, `spi_temperature`, `temperature_combined`) = `SensorFactoryStub`, `thermistor` = `CustomThermistor`; 14 rows Implemented and 10 Stub (`pid_calibrate` is Stub); `io_factories_table_rows` pins all 24. (c) `HelperTemperatureDiagnostics` loads `error_mcu` (a hit or a real load row) but does not call `error_mcu.add_clarify` (`adc_temperature.py:53`): no abstract class for it exists in §4.17 and the call has no recorded effect in the cut; plan 4 adds it. (d) Branches that need code outside §4.17 throw `NotPortedError`: `TMCtstepHelper` with a positive `stealthchop_threshold` or `coolstep_threshold`, `MCU_TMC_uart_bitbang` with `select_pins`, `Fan` with `tachometer_pin`, `TMCVirtualPinHelper.setup_pin` after its three `PinError` checks; `PrinterHeaters` keeps G-code ids as a name set until plan 4; custom linear `adc_temperature <name>` sensors have no `load_config_prefix`; user `display_template`, `display_data`, `display_glyph` sections are not read. None is reached by the owner chain or `bare1.kcfg`. (e) `kLabelsIo` holds the label texts listed in the io plan's Task I.14 (identifier rule of §4.4; none is a shared text). Why: D33's waiver reason uses the unit text, and each deviation is a documented shell with its plan number.
18. **misc rows** (amends §6.4, §4.15, §4.16). (a) The `unit` text of the three stub rows is the literal `stub`, so the waiver reason is `ported in ph_kc: stub`. (b) `StubSpec` has no hook before its rows: `screws_tilt_adjust` runs its `screwN` loop and three-screw check in the factory and then calls `replay_stub`; the lower bound of `resonance_generator.max_freq` is the static 5.0 (Klipper uses the value of `min_freq`; no plan 2 config sets `[resonance_tester]`). (c) The forwarding thunk and the filled function of the `gcode_macro <name>` and `delayed_gcode <name>` rows run under `translate_errors` (§4.1), so a `ph::gc::ConfigError` raised by the library at the connect slot (for example `Existing command 'M84' not found in gcode_macro rename`) reaches `Printer::connect` as `kc::ConfigError` and takes the restart-message branch. (d) The `raspberry_pi` stub (`TemperatureHost`) stays in io (§6.4 C13 paragraph, D22); misc proves `replay_stub` on its own rows and builds no `temperature_host` row. Why: Klipper raises `config.error` at those sites, and the contract's row order was ambiguous about the screw loop.
19. **thermistor unit line** (amends §8.2 row 8, §8.3). Stage 8 prints `g4 thermistor unit: 4 passed, 0 failed, 0 skipped [ok]` (FAIL `[FAIL: thermistor unit: <last line>]`) for `./kc_p3_tests io_thermistor_`; it runs on the `io` branch and on the merged tree, exactly four tests carry the name (`io_ntcmath_` and `io_ntcsection_` hold the others). Why: the stage row listed the unit run but no pass line.
20. **branch table outputs** (amends §8.3, §3.8). `g4_branch_stages <branch>` prints `<comma-separated stage numbers> <group>` (`1,2,3,4,9,10,11 core` for `s3-core`; `s3-base` prints `10,11 -`) and returns 1 for an unknown name; a second pure function `g4_branch_needs <branch>` prints the tracks the partial stages need (core `mcu motion io misc`, mcu `motion io misc`, motion `io misc`, io `motion misc`, misc `motion io`, gate and base `every track`). The partial note is `g4 <label> needs <tracks>` with the labels `run`, `compare`, `labels`, `thermistor`, `san run`, so the `s3-gate` verdict is `GATE G4: PASS (partial: g4 run needs every track, g4 compare needs every track, g4 labels needs every track, g4 thermistor needs every track, g4 san run needs every track)`. Why: fixtures and every track plan quote these texts.
21. **gate helper scripts, job names, stage 3 and stage 6** (amends §3.8, §2.4, §8.2 rows 3 and 6). The helpers are `host/tools/kc_gate/g4_inputs.sh`, `g4_pi.sh`, `g4_run.sh`, `g4_compare.sh`, `g4_therm.sh`. Job names gain `${GP}g4-inputs`, `${GP}g4-therm` (noble) and `${GP}g4-sanrun` (`jogelab-vm`); stage 7's native `kc_run --list-labels` reuses `${GP}g4-runbuild` and stage 8's unit run reuses `${GP}g4-unit`. Stage 3 runs the five groups in one job `${GP}g4-unit` after `--list`; the name check is judged first and a failing name ends the stage before any group line; on a branch only the own group is judged and no `unit total` line is printed. Stage 6 normalises a COPY of each `kc_run` output directory under `/shared/home/hpc/ratos-esp/kc/work/${GP}g4-compare/out/got/<id>` (a rerun never normalises twice) and takes the four counts from `meta.json` `n` of the `kc_run` directory, so it runs without stage 5's log; stage 8's got side reads those copies. Why: one job per build, `kc_cmp normalise` rewrites in place and is not known to be idempotent, stages must run alone under `--only`.
22. **stage 9 compares with stage 5** (amends §8.2 row 9). The `san run` part also compares every channel file of the sanitized `kc_run` output of `c00` and `m01` with the output of stage 5 for the same id (`cmp -s` over `e k m m2 settings objects` `.jsonl` and `meta.json`); a difference is `[FAIL: san run <id> output differs from stage 5 in <n> files]`, a missing stage 5 directory `[FAIL: san run <id> has no stage 5 output to compare]`, so `--only 9` needs a stage 5 output on the cluster first (`--only 5,9`). Why: Review Focus 5.

Source of every entry below (23 to 36): `[controller, after the three fixers and the contract-only review, 2026-12-06]`. Where an entry changes text that is also shown in the older sections, the older text was edited in place only for the rows and headings that would otherwise mislead (the §2.2 HO-1 and HO-3 cells, the §2.3 rows of T0.10a, T0.10b and T0.11, the §3.1 heading and the §3.2 row, the §4.13 `json_str` comment, the §4.17 `motion_report` sentence, the §6.2 `McuStepper` row and the §7 last paragraph); every other changed text is carried by its entry alone.

23. **guard: ESP-portability over all headers, the no-space `catch(...)`, the exceptions file** (amends rule 6, Changes entry 9, §9 T0.2 (c) and (d)). (a) The ESP-portability include rule of check h covers `host/src/kc/{printer,chan,mcu,motion,io,misc,stubs}` and all of `host/include/ph/kc` (the `units/` headers included) except `host/include/ph/kc/run.h` and `host/include/ph/kc/fixed_hostenv.h`, which are PC only (pathspec `:(exclude)`); `host/include/ph/kc` holds 16 headers on `372ceb8` and none has such an include, so the committed tree stays clean. (b) The `catch (...)` rule of check h matches `git grep -E 'catch[[:space:]]*\(\.\.\.\)'` (the form without a space included); exemptions unchanged. (c) `test_check_paths.sh` gets two non-counted regressions after its `R-block` loop (`R-catch`: `catch(...)` without a space in `host/src/kc/printer/r.cpp`; `R-header`: `#include <iostream>` in `host/include/ph/kc/r.h`, each followed by `nmut=$((nmut - 1))`), fixture 10 also puts `<fstream>` in `run.h` and `fixed_hostenv.h`, and its clean-tree block checks that the non-comment lines of the committed `host/tools/kc_path_exceptions.txt`, sorted, equal exactly the six paths of §4.16 (a directory-prefix line fails). The pins stay: 31 mutations and eleven fixtures, check count 10. Why: the rule covered only seven source directories and `host/include/ph/kc/units`, so `<iostream>` in a plan 2 header passed (Review Focus 2); the spaced regex missed `catch(...)`; a prefix line in the exceptions file would have widened guard check a unnoticed. [contract-only review F08; fixer F07, F09]
24. **`kc_reap_src`** (amends §9 T0.9 Fix and Cost). `kc_jt` and `jt()` of `kc_p10_cluster.sh` first call `kc_reap_src` (not under `DRY`): one `ssh -o BatchMode=yes jogelab` that, in `/shared/home/hpc/ratos-esp`, removes `s2-*-<8 hex>/src` when that directory's `lastnode` file (written by `jogelab-test.sh` at every start) is older than 24 hours; `kc_job_suffix` also leaves `host/test/kc/out` out of the hash (scratch output no job reads; `host/test/kc/golden` stays in). The proof adds a PATH stub `ssh` that records its command (it holds `jogelab`, `-mmin +1440`, `rm -rf` and `/src`, and nothing under `DRY=1`) and hash cases for `out/` and `golden/`. UNVERIFIED until the T0.9 implementer runs the remote loop once, read-only first (a listing before the `rm`). Why: every new job name leaves a full host copy (about 600 MB) on the shared filesystem that nothing removes.
25. **T0.10 split** (amends §2.3 row T0.10, §3.1, §9 T0.10). T0.10a: headers, factory and label sources, CMake fragments, `kc_p3_tests` with `core_skeleton_links` (all five label arrays written out in the test) and the guard; T0.10b: `p3_testenv.h` (with the `TestRoot` of entry 15), the sanitized builds of `kc_p3_tests` and `kc_run`, the shared stages 10 and 11; each has its own commit; T0.11 needs T0.10b. The label inventory is read from the `## Label inventory` block that T0.6 Step 4 wrote into `kc-as-built-p3-base.md`, not taken again. Why: one task was too large for one implementer.
26. **`kc_manifest_unchecked`** (amends §8.4 row `lib.sh`, §8.2 row 1). `lib.sh` gains `kc_manifest_unchecked <manifest line>`: from a line `manifest: ok (<n> keys checked, <u> unchecked)` it prints `<u>` and returns 0 for 0 and 1 otherwise, and it returns 2 for any other line (`manifest: FAIL (...)`); G0 stage 1 and G4 stage 1 accept the `manifest: ok` line only with 0 unchecked; row 1 FAIL criteria gain `[FAIL: manifest <m> unchecked]` (G0: `inputs manifest --check [FAIL: manifest: ok (<n> keys checked, <m> unchecked)]`). Why: a key that cannot be checked passed both inputs stages.
27. **G4 stage 5 text and the killed-job rule** (amends §8.2 row 5 and the paragraph after the table). In row 5 `<first line>` means the text after `kc_run: <id> FAIL:` of the last stdout line; `[ok]` is printed only for exit 0 with a last line `kc_run: <id> config phase done: ... startable=true`; exit 0 with `startable=false` is `[FAIL: not startable]` and exit 0 with any other last line `[FAIL: kc_run exit 0: <line>]`. General rule: every stage that runs a job first ends with `g4 <stage> [FAIL: job <name> exit <rc>]` on a non-zero job exit, before any judge reads the job's lines (a killed job with a complete good output must not pass). Before HO-4 an owner-chain scenario exits 4 (a section without a constructor is a state error) or 1 (not startable); exit 3 means the config failed to load. Why: killed jobs and an inconsistent `kc_run` passed.
28. **`vp_py.py` features and the reactor suite total** (amends §9 T0.13 Proof). `vp_py.py` also writes `feat.txt` (four lines `FEAT empty|modify_after_eof|null_eof|hup_without_in <n>`, counted by the generator); `g3_vp_features <feat file>` in `g3.sh`; G3 stage 4 prints `g3 vpoll features: empty <a> modify_after_eof <b> null_eof <c> hup_without_in <d> [ok]` and fails with `g3 vpoll [FAIL: feature <name> never generated]` when a count is 0. The base records the unfiltered `kc_p2_tests` total, `67 passed, 0 failed, 0 skipped` (61 of plan 1 plus four poller and two feed tests), in the `## Reactor suite total` section of `kc-as-built-p3-base.md` (the headings of the note are named in §9 T0.14, Changes 53); core C.15 compares against it. Why: the differential could print `equal` with its corner generators never firing.
29. **absolute `--fetch`: three more texts** (amends entry 3, §9 T0.3). Besides the four callers, the failure hint of `host/test/kc/p1/test_chan_m.cpp` (line 116) and `host/tools/kc_twin/README.md` (lines 13 and 82), both text edits owned by the base for this purpose and neither keyed, are written with `$PWD/...` (run from the worktree root); the check is `git grep -n -E -e '--fetch "?[A-Za-z0-9_/-]+:[^/$"]' -- host ':(exclude)host/tools/kc_ref/kc_noble.sh'` printing nothing. Why: two more places recommended a relative LOCAL_DIR that now exits 2.
30. **T0.6 step 5 checks** (amends §9 T0.6 step 5). Before the controller copies `refs.sha256` back, the STALE keys of the first `manifest --check` must equal exactly the 73 keys of §5.6 (28 `e.jsonl`, 28 `m.jsonl`, 8 `m2.jsonl`, the 8 keyed harness files, `acceptance.json`), built from the HEAD `refs.sha256`; any other STALE key stops the task (the tape and scenario keys of the old 28 are expected unchanged). The controller's diff of `refs.sha256` must show those 73 changed and 119 added keys (192 added lines, 73 removed). The safety tar of run1 is checked by `sha256sum -c` and by a names-and-sizes comparison of its listing with `find -printf` on the cluster's run1 (28 ids), not by the checksum alone. Why: a plausible bad re-key passed every listed check.
31. **HO-1 and HO-3 receivers** (amends §2.2 rows HO-1 and HO-3, overview Execution order). HO-1 is sent when the `kc_p3_tests` `core_` run ends `<n> passed, 0 failed, 0 skipped` and `kc_check_paths.sh` is ok on the committed tree; the G4 `--only 2,3` branch run is a check, not a wait. HO-3 goes to the gate and to the motion, io and misc branches; `s3-mcu` receives it only if the controller wants its live run and compare stages (its branch gate prints them as partial otherwise). Why: mcu was neither named nor excluded; HO-1 waited on a stage run that adds nothing to the unit run.
32. **`json_str` and DEL** (amends §4.13 `chan_json.h`). Every code point outside 0x20-0x7e, DEL (0x7f) included, is written `\u00xx` or `\uxxxx` (lower-case hex, UTF-16 units above U+FFFF); only `\" \\ \n \r \t \b \f` get short escapes; space through `~` stay literal. Why: `json.dumps(..., ensure_ascii=True)` escapes everything its `ESCAPE_ASCII` pattern `[\\"]|[^ -~]` matches, so a raw 0x7f byte would differ from `hooks.py` in K, E and settings text.
33. **`McuStepper` shells** (amends §6.2 row `McuStepper`, `PrinterStepper`, `PrinterRail`, `LookupMultiRail`, entry 16 (b)). The shell list is `set_position`, `get_past_mcu_position`, `mcu_to_commanded_position` (3); `get_mcu_position`, `get_commanded_position`, `set_mcu_position` (`_set_mcu_position`), `set_stepper_kinematics` (returns the replaced kinematics) and `set_trapq` are real (`K/stepper.py:167-176`: `set_stepper_kinematics` calls `get_mcu_position`, `set_stepcompress`, `set_trapq` and `_set_mcu_position`, and `setup_itersolve` and `InputShaper.connect` call it). Why: a shell `get_mcu_position` would throw at every `setup_itersolve`.
34. **`motion_report` mux endpoints** (amends §4.17 last paragraph, D2). Four `register_mux_endpoint` calls at construction (`motion_report/dump_stepper`, one per stepper name) and two more at `PrinterMotionReport._connect` (`motion_report/dump_trapq` for the toolhead, then the extruder): six calls on the owner chain's bare shape (`K/extras/motion_report.py:19, 78, 156, 166`). Why: `DumpTrapQ.__init__` registers a mux endpoint through `BatchBulkHelper.add_mux_endpoint`; D2 requires every webhooks registration in the cut.
35. **`io_thermistor_pairs`** (amends §7 last paragraph). The io test checks the three pairs by the arithmetic of `mcu.py:520-525` applied to `adc_minmax`, and the sensor's `adc_range` floats (I.6); `McuAdc`'s own arithmetic is the mcu track's `mcu_adc_thermistor_clamps`. Why: I.1 has no `McuAdc` (no hand-off), so the arithmetic is replicated in the test body.
36. **stage 5 inputs line** (amends §8.2 row 5 pass lines). `g4_run.sh` takes the inputs directory as an argument (`G4_INPUTS` = `${KC_INPUTS:-$G4_CL/inputs}` on the laptop side, passed in both run strings of stage 5 and of the `san run` part of stage 9); stage 5 first prints `g4 run: inputs <dir> [ok]`, then the per-id lines. Why: the stage must run alone under `--only`, so it cannot assume the environment of an earlier stage.

Source of every entry below (37 to 42): `[controller, after the second review round, 2026-12-06]`.

37. **single-quoted run strings of T0.11 and T0.12** (amends §9 T0.11 proof and §9 T0.12 item 1; finding V2-14). The two calls are written `kc_jt ${GP}g4-diff "gcode_rt_diff" './gcode_rt_diff $HOSTSRC/test/ratos/golden' <out>` and `kc_jt "${GP}g0-t0" kc_t0_tests 'sh $HOSTSRC/test/kc/t0/run_registry_checks.sh ./kc_t0_tests'`: the run string is single-quoted on the laptop so that the node expands `$HOSTSRC` (double quotes expand it to the empty string on the laptop) and it holds no single quote itself, as the Global Constraints require. T0.12 item 2 also reads `paths lint tests: ok (7 checks)` in place (entry 6 already said 7). Why: the text as written would run `./gcode_rt_diff /test/ratos/golden`; `base.md` T0.11 Step 5 and T0.12 Step 3 already used single quotes.
38. **T0.1 proof removes `m02`, not `c01`** (amends §9 T0.1 proof; findings R2-02 and X01). The fixture tree "with one run1 directory missing" removes `m02` (an id of `g0_ids` that exists before and after T0.4); the state is `missing m02` and the stage's text is `virtual run 1 [FAIL: run1 is missing m02: ...]`; the `incomplete` case keeps `m03`. Why: `c01` to `c04` are created by T0.4, which follows T0.1, so a fixture without `c01` could not pass.
39. **`--fetch` lint excludes `test_gate.sh`** (amends entry 29; finding V2-03). The pathspec of the `git grep` is `-- host ':(exclude)host/tools/kc_ref/kc_noble.sh' ':(exclude)host/tools/kc_gate/test_gate.sh'`. Why: the check of T0.3 Step 1 (a) writes `kc_noble.sh --name x --fetch out:rel/dir` into `test_gate.sh` on purpose, and that text matches the lint.
40. **event arguments of `notify_mcu_error` and `notify_mcu_shutdown`** (amends §4.11 `invoke_shutdown` and the start sequence step 5; finding R2-K1). The interface stays (values `{message, what}`, `invoke_shutdown(const std::string&)`). In Klipper the second argument of both events is a dict (`klippy:notify_mcu_error`: `{"error": str(e)}`, `klippy.py:144` and `:151`; `klippy:notify_mcu_shutdown`: the `details` dict of `invoke_shutdown`, `klippy.py:216`; `error_mcu.py:71-74` reads `details['mcu']`, `details['reason']`, `details['event_type']`). The kc event carries the error text as `values[1]` and drops the shutdown details; plan 4 widens `EventArgs` when it ports `error_mcu`. The core as-built note (C.16 Step 3) records the deviation. Why: no G4 gate compares event arguments, so nothing is affected today, but the real `error_mcu` handlers cannot be fed until the argument is widened.
41. **io keeps its own `skr2_without`** (amends entries 14 and 17 (a); finding X02). `host/test/kc/p3/test_io_util.h` (io, I.5) also holds `inline std::string skr2_without(const std::string& msgformat)`, a plain text edit of the compact JSON in `testdata::kSkr2DictJson` with no JSON library; the io tests (I.12) use it for the two erased-command cases and no io file includes `mcu_testenv.h` (it would redefine `FakeStepper`). Why: `mcu_testenv.h` is the mcu track's anonymous-namespace header and is not a hand-off to io.
42. **G3 job names of the permanent poller differential** (amends §2.4 and §9 T0.13; consistency note). T0.13 adds to G3 stage 4 (`cpp`) the noble job `${GP}g3-vpy` (generates the sequences with `vp_py.py`, fetched with an absolute `--fetch vpoll:$ROOT/host/test/kc/golden/vpoll`) and the `jogewindows` job `${GP}g3-vp` (`kc_vp_run`, compared with `cmp`); both appear under `--dry-run`. Why: §2.4 listed only G0, G1 and G4 job names, and `base.md` T0.13 already uses these two.

Pre-flight amendments (2026-12-06), from the executor's conflict scan; each amends the text it names:

43. **re-key cap is the `kc_noble.sh` default** (amends §2.4 row "the re-key" and the paragraph after the §2.4 table, §9 T0.6 item 1, Q10; pre-flight finding T0-10). Each job of the re-key has the 10-minute default cap of `kc_noble.sh` (`TIME=10`; `kc_ref_all.sh` passes no `--time`); a scenario that needs more is reported, not worked around. Why: `harness.md` T0.6 and the code say 10 minutes while the contract said 30, so the two texts bound different behaviour.
44. **the label arrays hold one seed** (amends §3.1 rows `labels_mcu.h`, `labels_motion.h`, `labels_io.h`, `labels_misc.h`; pre-flight finding T0-11). Each of the four rows reads `array kLabels<Track> holding its one seed of §4.4` (`MCU._mcu_identify`, `ToolHead.__init__`, `PrinterHeaters.load_config`, `GCodeMacro.cmd`). Why: a zero-length array is ill-formed in C++, and §4.4 and the T0.10a test already require one seed each.
45. **`TestHostEnv` mounts its backend as source and sink** (amends §3.1 row `p3_testenv.h`, §9 T0.10; pre-flight finding X-01). `TestHostEnv` mounts the `MemBackend` at `/home/pi` as source AND sink (`vfs.mount("/home/pi", &backend, &backend)`; `Vfs::mount` defaults to no sink), so that `write_replace` into an existing directory below `/home/pi` succeeds, as misc's `save_variables` test needs. T0.10b adds one `CHECK` to `test_core_skeleton.cpp`: after `put("a/b.txt", "x")`, `env.vfs().write_replace("/home/pi/a/c.txt", "y") == ph::cfg::kFsOk`; the test count stays 1 and the base gate stays at 4 passed. Why: with a source-only mount every base test passes and misc's test then fails on a file that is frozen at the base merge.
46. **`ph_kc_units` and `ph_kc_p3` get `kc_target`** (amends §3.1 row `p3.cmake`, §9 T0.10 proof; pre-flight finding X-02). `ph_kc_units` and `ph_kc_p3` are each passed to `kc_target(<lib>)` right after their `add_library`, as the libraries of `p3_core.cmake` and `p3_mcu.cmake` are, so that both carry `-ffp-contract=off`. The T0.10a proof adds the flags job `s2-p3-base-t10a-flags`, which prints `flags ph_kc_units 3 3` and `flags ph_kc_p3 2 2`. Why: `cc_check.sh` matches every `ph_kc_*` object and would fail stage 11 at the end of the base for the two libraries that no row gave a `kc_target` call.
47. **the base lands the public `McuModel` declarations** (amends entry 13, §4.12; pre-flight finding X-03). The base (T0.10a) lands in `mcu_model.h` the public declarations of entry 13: `McuModel::get_max_stepper_error() const` and the six `[[noreturn]] void` shells (`McuEndstop::home_wait` and `query_endstop`, `McuTrsync::set_home_end_time` and `stop`, `TriggerDispatch::wait_end` and `stop`), declarations only, each site text in the declaration comment. The mcu track (U.3, U.10, U.11, U.12) modifies `mcu_model.h` only for private members, `friend class McuTrsync;` and the comment fix of the flush callback, and defines the bodies in its `.cpp` files. Why: contract 3.9 freezes the public interface at the base merge, and a second declaration by the mcu track would be a redeclaration.
48. **accepted duplication of test fixtures and doubles** (amends §3.9 and §3.1; pre-flight finding X-04). The duplication of fixtures and test doubles in `p3_testenv.h`, `mcu_testenv.h`, `motion_testenv.h` and `test_io_util.h` (the stand-in for the `read_config` steps (a) to (c) in `TestPrinter`, `McuFixture`, the motion fixture and the io fixtures; `FakeErrorMcu`, `FakeStepper`, `FakeMacro`, `FakeWebHooks`) is accepted: file ownership (no shared header that every track may edit), the anonymous-namespace rule and the one-executable ODR rule force it (§3.9 and entries 14, 16, 17, 41). Each track's as-built note lists its doubles; plan 3's Task 0 may fold the shared doubles into one base-owned header. Why: a reviewer will flag the duplication, and it is a known, mandated deviation.
49. **additive stage-internal FAIL texts of G4** (amends §8.2 rows 1, 3, 4, 5, 6, 7, 8 and 9; pre-flight finding PF-G1a). The gate scripts print these FAIL texts in addition to the criteria of the §8.2 table; they are stage-internal checks that add no pass line and change none, and G.5 Step 4 (3) of the gate plan lists them as deviations. Stage 1: `g4 inputs [FAIL: manifest exit <n>]` (a manifest section with a non-zero rc and no STALE, UNKEYED or MISSING line) and `g4 inputs [FAIL: manifest: <last manifest line>]` (rc 0 and the last line is not `manifest: ok (...)`). Stage 3: the two texts added to row 3, `[FAIL: unit <track>: <p> passed but --list names <n>]` and `[FAIL: no test list]`. Stage 4: `g4 pi [FAIL: <k> of <N> private homes built]`. Stage 5: `g4 run [FAIL: <k> scenarios ran, expected <N>]`, and `<first line>` of `[FAIL: kc_run exit <n>: <first line>]` is the text after `kc_run: <id> FAIL:` when the last stdout line has that marker and the whole last line otherwise (`kc_run: not implemented`, `kc_run: <id> gone wrong`). Stage 6: `g4 compare [FAIL: <k> of <N> scenarios equal]`. Stage 7: `g4 labels [FAIL: no reference labels]`. Stage 8: `g4 thermistor [FAIL: thermistor <name> got: no file (run stage 6 first)]`. Stage 9: `g4 san [FAIL: san run <id> exit <n>: <last line>]` (checked in the order exit, sanitizer lines, same). Why: rule 1 makes every output line binding, and these texts were in the plan but not in the contract.
50. **run1 FAIL texts under `--force`** (amends §9 T0.1 fix 2 and proof; pre-flight finding T0-03). `g0_run1_prepare` prints `virtual run 1 [FAIL: run1 is unreadable: ...]` and returns 1 for the state `unreadable` whatever `--force` is (under `--force` the hint `or pass --force` does not apply, and nothing is moved), and a non-zero status of the `--force` move prints `virtual run 1 [FAIL: cannot move run1 to <name>]` and returns 1, never 0 and never the `[ok]` line. The proof folds two assertions into the existing checks 5 and 6 of `test_gate.sh`, so no pinned count moves. Why: an implementer could otherwise print `previous run1 kept` after a failed move and let `kc_ref_all.sh` replace every directory of run1.
51. **`g0_exes_verdict` cannot pass vacuously** (amends §9 T0.12 item 5; pre-flight finding T0-04). `g0_exes_verdict` also fails with `g0 selftest test executables [FAIL: no test-exes line or no names]` when the line is absent or lists no name, and with `g0 selftest test executables [FAIL: <name> is named by a gate but not built]` for a key of `KC_EXE_GATES` that the list lacks; the check order is no names, unknown name, not built. Why: a broken CMake write of `kc_test_exes.txt`, or a gate-named executable that is not built, passed with an empty list.
52. **`TestPrinter::root` builds its result by aggregate initialisation** (amends entry 15; pre-flight finding T0-08). The body ends `return TestRoot{cf, cf->read_main_config()};`. Why: `Config` has only the constructor `Config(Printer&, ph::cfg::ConfigWrapper)` of §4.8, so a `Config` member cannot be default-initialised and assigned.
53. **headings of the base as-built note** (amends entry 28, §9 T0.14; pre-flight finding T0-17). The headings of `kc-as-built-p3-base.md` are exactly `## Re-key`, `## Baseline and second differential`, `## F12 table`, `## Floors`, `## Additive edits`, `## Real-chelper test citation`, `## Skeleton`, `## Deviations from the contract`, `## Label inventory`, `## Reactor suite total`, `## Decisions for the owner` (11), then `## Base gate` (the 12th, added by Step 5 of T0.14); core C.15 cites `## Reactor suite total`. Why: the section count of T0.14 Step 3 could not fail without a number, and entry 28 cited a section that Step 2 did not name.
54. **the new run1 tar never overwrites an older one** (amends §9 T0.1 fix 4 and T0.6 item 7; pre-flight finding T0-09). Both tars are written to the first free name `kc-g0-run1-<date>.tar.gz`, `kc-g0-run1-<date>-2.tar.gz`, ... (`test -e` before the redirect), and T0.6 Step 10 lists the tars (`ls -l` of the directory, filtered for `kc-g0-run1`) to show that the old one is still there. Why: the T0.1 fallback tar and the T0.6 tar are made the same day with the same command, and `>` would replace the first without notice.
55. **motion starts after HO-1** (amends overview Execution order row 5, §2.2 first-tasks sentence; pre-flight finding N-F01). Motion starts only after HO-1, N.1 included (N.1 calls `as_real`, which the base declares in `pyval.h` and core C.1 defines in `pyval.cpp`); N.2 onward also needs HO-2. No copy of `as_real` is made in motion's own files. The sentence of §2.2 that a track's first tasks need no integration holds for mcu U.1 and io I.1 to I.4, not for motion N.1. Why: before HO-1 the library has no definition of `as_real` and N.1 ends in an undefined reference.
56. **`motion_shell.h` helper list** (amends entry 16 (a); pre-flight finding N-F05). `motion_shell.h` also provides `motion_shell_event`, `motion_shell_timer` and `motion_empty_endpoint` besides `motion_shell_handler`. Why: most motion shells are event handlers, timers and empty endpoint callbacks, and each task would otherwise write its own lambda.
57. **`shell.h` helper list** (amends entry 16 (a); pre-flight finding M-01). The misc `shell.h` holds four helpers: `shell_handler`, `shell_timer`, `shell_event` (`EventFn`, §4.5) and `shell_endpoint` (`WebHooks::EndpointFn`, §4.17), each throwing `NotPortedError(site, plan)`. Why: event handlers and endpoint callbacks of misc would otherwise each carry a hand-written throwing lambda.

Execution amendments (2026-12-06), from the controller during plan 2's execution; each records what the built code does where the older text was silent, wrong or inexact:
58. **A put uses the label of the last take, whatever its name** (amends the informative paragraph of §4.16 after A7; found by misc R.6, fixed in core). `GCodeDispatch` keeps one remembered label: a take sets it to the label registered for the taken name (null if none) and the next put writes it as its row owner and uses it up, so `gcode_macro`'s rename (take `M84`, put `M84.1`) gives the `M84.1` register row the owner of `M84`. A put with nothing remembered writes owner null. Why: keying the label by name gave every rename's put row the owner `<anon>`.
59. **`kc_run --dict` names an MCU by its config name** (amends the `kc_run` text of §5 and entry 12). In `--dict <name>=<file>` the name is the MCU's section name: `mcu` is the main MCU (the same as `--dict <file>`), `rpi` is `[mcu rpi]`. A dictionary key, from `--dict` or from the scenario's `dict`/`rpi_dict`, that no MCU section of the config has is a usage error: exit 2 with the one line `kc_run: dictionary '<name>': the config has no [mcu <name>] section`, nothing written. Why: the key was read and silently ignored.
60. **G3 stage 4 FAIL wording** (amends entry 28). Every FAIL line of the permanent poller differential reads `cpp vpoll [FAIL: ...]`, like the other stage-4 lines (for example `cpp vpoll [FAIL: feature <name> never generated]`); the pass lines keep `g3 vpoll ...`. Why: the code, the T0.13 brief and the self-test agree on it; the stage verdict keys on `[FAIL`.
61. **Base additions to frozen headers** (amends §4.2 and the `feed.h` row of §3.1). `pyval.h` also includes `ph/cfg/wrapper.h` (it names `ph::cfg::ElemKind`; the header did not compile alone); `Feed` has the public `bool eof_reached(double now) const` (POLLHUP beside unread data, which `at_eof` cannot express); `TestHostEnv` deletes its copy and move operations (its `Vfs` points into its own backend). Why: found while building Task 0; each is additive or a restriction.
62. **mcu objects with `[this]` callbacks are not copyable** (amends §4.12). `McuDigitalOut`, `McuTrsync`, `TriggerDispatch` (and `McuPwm`, `McuAdc` where they register such a callback) delete their copy and move operations; `TriggerDispatch` has no `McuModel&` member. Why: a copy would carry a callback that points at the original; every consumer owns them through pointers.
63. **`Reactor::loop_running()`** (amends entry 10 and the `reactor.h` row of §3.3; built in C.15). `reactor.h` has the public `bool loop_running() const`, true while a dispatch fiber exists and is not dead (`g_dispatch_ != nullptr && !g_dispatch_->dead()`). `sys_pause(NEVER)`, `pause(NEVER)` and `Mutex::lock` on a held mutex throw their "outside a loop" texts when it is false, which also covers the time after a failed `run()`. Why: with only `g_dispatch_ != nullptr`, `Mutex::lock` after a failed run would pass the check and spin for ever, because `pause` now returns at once; the result for a live loop and for no loop is unchanged.
64. **`kc_reap_src` runs once per gate run** (amends entry 24, §9 T0.9 and the base plan's T0.9 Step 3 and Produces line; early-review finding TRI-01, built on `s3-gate` 1def81f). `kc_jt` and `jt()` of `kc_p10_cluster.sh` no longer reap. `kc_gate.sh` calls `kc_reap_src` once after argument parsing and before the first stage (never under `--dry-run`), and `kc_p10_cluster.sh` once before its dispatch. The remote loop also skips a job directory whose `src` was modified in the last 60 minutes (`find ... -mmin -60`). The limits of entry 24 stay exact: only `s2-*-<8 hex>/src`, never `kc/`, never `run1`, never a reference. Why: parallel `kc_jt` jobs (G4 stage 2, G3 stages 1, 2, 4, 5) could delete a sibling job's `src` during its rsync, because `jogelab-test.sh` writes `lastnode` only after the node pick.
65. **G4 rule P2 reduces integer arguments of Python-sent records modulo 2^32** (amends §8.1 rule P2 and `kc_cmp`'s rules; found by the first merged-tree G4 run, controller ruling). For a class-C record whose reference side is `py:true`, `kc_cmp compare` compares each integer argument as `value mod 2^32` on both sides (names, argument names and every non-integer value still exactly). Why: the reference arguments of a Python-sent record are the 64-bit Python ints of the command text (for example `config_stepper ... invert_step=-1` under the both-edge rule), while `kc_run` writes the value decoded from the payload, which for an unsigned parameter type, `%c` included, is the 32-bit masked value (`4294967295`); plan 1 contract amendment 73 set the same convention for its replay comparisons. Rule P1 (payload bytes equal in order) still runs first, so no real difference can hide behind the reduction. Every owner-config scenario has one (`c00`-`c04` and the seven `w1` ones; `c01` turns the both-edge rule off for `stepper_x` only); the `m` scenarios have none.
66. **The final fix wave** (amends §4.6, §4.10, §4.11 `invoke_shutdown` and start step 5, §4.12, §4.14, §6.2, §8.1, §8.2 row 6, entries 12, 24, 49 and 64; merged as `cacc571`, from the two whole-branch reviews). (a) The sends of `klippy:notify_mcu_shutdown` (in `invoke_shutdown`) and `klippy:notify_mcu_error` (start step 5) are best effort: a `std::exception` from one of their handlers is dropped (in plan 2 the `error_mcu` handlers are plan-4 shells); state text and exit status are unchanged. (b) `kc_run` catches a `std::exception` that `run_config_phase` rethrows and prints one line `kc_run: <id> FAIL: <first line of what()>` with exit 4 and no channel files, so exit 4 means either `Printer::run()` returned 4 or such an exception ended the run. (c) `ModuleRegistry` has the public `void destroy_back_to_front();`, and `~Printer()` destroys the registry from the last entry to the first (later-built users before the MCU, `GCodeDispatch` and the chip registry); a pin object another unit still holds may outlive its `McuModel` and must not touch its queues in its destructor. (d) `GCodeDispatch` and `McuModel` return `has_get_status()` true (Klipper's gcode and mcu objects have `get_status`). (e) `steps_per_rotation` throws a `ConfigError` naming the section and both options when `full_steps_per_rotation * microsteps` overflows `int64_t` (Python computes the exact big integer; no real config reaches it). (f) G4 stage 6 runs `kc_cmp compare` with `--gate G4` in both the canary and the per-scenario calls, so the allow-list `removed_by` expiry applies. (g) `kc_reap_src`'s ssh also carries `-o ServerAliveInterval=15 -o ServerAliveCountMax=4`. (h) Entry 49's list of additive stage-internal FAIL texts also holds `g4 compare <id> [FAIL: no kc_run output for <id>]` and `g4 compare <id> [FAIL: kc_cmp exit unknown]`. (i) `SpiUnit::from_config` reads the chip of `cs_pin` before `reset_pin_sharing`; `PrinterHeaters._wait_for_temperature` and `VirtualSD.work_handler` exist as plan-4 shells. Why: each closes a confirmed review finding; none changes an output byte of the 32 scenarios (merged-tree G4 PASS, 32 of 32 equal, on the fix tree).
