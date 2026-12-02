# Macro runtime, phase 1: tasks 1 to 19 as built

Written 2026-11-26 from the reports of the implementers and reviewers of tasks 1 to 19 of
`docs/superpowers/plans/2026-11-26-macro-runtime-phase1.md`. Where this file and the plan disagree, this file
and the code in the tree are right: the plan was written before the code existed. Each entry gives the
interfaces as they were built, what was done differently from the plan and why, and what the reviewer
said later tasks must take into account. Commit ids are on branch `ratos-on-esp`.

Suite at the end of task 10 (cluster, commit 5c7f873): `ph_tests` 13294 passed, `gcode_rt_tests` 6248 passed,
`ratos_diff` 936 of 936 cases, ctest 5 of 5.


## Task 1: Reference reading, notes, and amending the design (build step 0, reading half)

Status: DONE_WITH_CONCERNS; review passed: True. Commits: cef8996 docs: macro runtime reference notes, pinned fetch of the further Klipper and RatOS files, design amended.


### Interfaces as built

Produced as the plan specifies. Pinned copies: ref/klippy/{klippy,reactor,toolhead,heaters,gcode_move,pause_resume,virtual_sdcard,save_variables,respond,display_status,idle_timeout,homing,homing_override,print_stats}.py and ref/klippy/ratos/{ratos,named_offsets,ratos_homing,gcode_shell_command}.py. fetch_refs.py gained RATOS_PY_FILES and the extra KLIPPER_FILES entries. The notes file has sections N1 to N12 under exactly those titles. N3 holds the two literal lists, N3_RENAME_BASES and N3_RENAME_TARGETS, 15 entries each in config order, which Task 18 and Task 8 consume. N1 holds the not-ready text as the literal '\nPrinter is not ready\nThe klippy host software is attempting to connect.  Please\nretry in a few moments.\n'. Task 6 should set constants.shutdown_suffix to "" or drop it (see deviation 1).


### Done differently from the plan

- constants.shutdown_suffix: the plan expected a suffix on the shutdown state text. klippy.py:203-216 stores msg as is, so there is no suffix at this pin. The state text after M112 is exactly 'Shutdown due to M112 command', and after action_emergency_stop it is 'Shutdown due to <msg>'. Multi-line state messages occur only for config errors and for MCU shutdowns (mcu.py, not pinned). Task 6 should use shutdown_suffix = "" (or drop the key) and keep not_ready_message as the literal above. Documented in N1 and in the design's C6 amendment.
- C6 refinement: the shutdown echo '// Klipper state: Shutdown' is emitted inside invoke_shutdown, before the caller continues. So it precedes the first state-message error line in the stream.
- The plan's Task 9 'catch_errors frame' does not match RatOS's try-style command _TRY (ratos.py:385-416). _TRY runs the except script on failure and then RE-RAISES the original exception. It always runs the finally script, and errors inside those two scripts are swallowed after gcode echoes them. Nothing in the pinned RatOS code stops an error from propagating. Task 9 should model _TRY as 'child frame, then except frame on error, re-raise, finally frame', or keep catch_errors only for non-Klipper callers. Noted in N12 and in a design amendment.
- N3 count: the pinned code gives 15 distinct rename_existing lines plus 6 Python takeovers (SAVE_GCODE_STATE, RESTORE_GCODE_STATE, GET_POSITION in named_offsets.py; G28 in ratos_homing.py; TEST_RESONANCES and SHAPER_CALIBRATE in ratos.py) = 21. The brief's 18 is not reproducible. homing_override's G28 takeover is not used, because the config has no [homing_override] section.
- N2 / C9: the timer callback receives the reactor's clock reading at fire time, which is >= waketime. The next wake is eventtime + duration, so a late timer drifts. The virtual-clock model (fire exactly at waketime) agrees with Klipper only when timers are not late. Recorded as a remark, not modelled.
- N4: M104/M109/M140/M190 handlers are in extruder.py and heater_bed, which are not in the pinned set. N4 records only heaters.py: PID busy is abs(target-T) > 1 or abs(deriv) > 0.1, bang-bang busy is T < target - max_delta, polled once a second. N5 gets the extruder, heater_bed and fan status keys from the recorded contexts (key names only), not from source.
- The plan's Global Constraints name branch stage0-clean in wt-fwbuild, but the task assigns branch ratos-on-esp in the esp-printhost checkout. I committed on ratos-on-esp as instructed.


### What later tasks must take into account (reviewer)

- Task 6: set constants.shutdown_suffix to "" or drop the key. At this pin the state text after a shutdown is exactly 'Shutdown due to M112 command' or 'Shutdown due to <msg>', one line, with no suffix (klippy.py:203-216, gcode.py:322, gcode_macro.py:97-98). constants.not_ready_message is the three-line literal in N1 with a leading and a trailing newline and two spaces after 'connect.'. Echo shape before ready: three '// ' info lines, then '!! Printer is not ready'.
- Task 6 and Task 9 (C6): the '// Klipper state: Shutdown' echo is emitted inside invoke_shutdown, before the caller continues. Only if the printer was ready (gcode.py:175-181 returns early when it is not ready). It therefore precedes the first state-message error line in the stream.
- Task 9: the plan's catch_errors frame does not model RatOS's `_TRY` (ratos.py:385-416). `_TRY` runs the child script, then on any error runs the except script and RE-RAISES the original error, and always runs the finally script. Errors inside the except and finally scripts are swallowed after gcode echoes them. Model it as child frame, except frame, re-raise, finally frame. Keep catch_errors only for non-Klipper callers.
- Task 5: take_command returns the READY-table entry and must keep Entry.help. Klipper's register_command(x, None) leaves gcode_help intact, and named_offsets reads the old help back after taking the command. Takeovers re-register with the same when_not_ready flag. put_command is needed only for rename_existing.
- Task 18 and Task 8: use the two literal lists in N3 (N3_RENAME_BASES and N3_RENAME_TARGETS, 15 entries each, in config order). The Python takeover set is 6 commands, not 3 (SAVE_GCODE_STATE, RESTORE_GCODE_STATE, GET_POSITION, G28, TEST_RESONANCES, SHAPER_CALIBRATE). The homing_override G28 takeover is not used because the config has no [homing_override] section. TEST_RESONANCES and SHAPER_CALIBRATE are taken over only when [resonance_tester] exists.
- Task 18 or 19: reconcile the macro counts (188 in the plan, 198 '[gcode_macro' headers, 193 entries in macros.json) before asserting a number.
- Machine phase and the scoreboard: heater wait uses the PID predicate abs(target-T) > 1 or abs(deriv) > 0.1, or bang-bang T < target - max_delta, polled once a second. N2 notes that a late timer drifts, because the next wake is eventtime + duration with the eventtime passed at fire time. The virtual-clock model agrees with Klipper only when timers are not late.


### Open concerns

- Task 5: take_command must not drop the help text. Klipper's register_command(x, None) leaves gcode_help intact, and named_offsets reads the old help back after taking the command. Entry.help is enough if the caller reuses it.
- Taking and re-registering a non-traditional command wraps it in the extended-params closure twice in Python. This is unobservable, because the re-parse is idempotent. The plan's 'keeps extended, no second wrap' is equivalent.
- The plan says 188 macros, while a grep of config sections finds 198 '[gcode_macro' headers and macros.json has 193 entries. This is not Task 1's concern, but Task 18 or 19 should reconcile the counts.
- The new notes and design lines contain macro names, file:line citations and key names only. No RatOS macro text was committed.


## Task 2: Python number rules, the differential-vector generator, and the `ph_gcode_rt` library and `gcode_rt_tests` skeleton

Status: DONE; review passed: True. Commits: 7721659 gcode_rt: Python int/float parsing with differential vectors, d51f49f gcode_rt: py_int/py_float strip only ASCII whitespace (not x1c-x1f).


### Interfaces as built

Unchanged signatures in namespace ph::gc, header host/include/ph/gcode_rt/py_num.h: bool py_int(std::string_view, int64_t&); bool py_float(std::string_view, double&); std::string py_float_repr(double); std::string py_int_repr(int64_t).
The one behaviour change is that py_int and py_float now strip only ASCII ' ' and \t \n \v \f \r. \x1c-\x1f are no longer stripped, matching CPython. Unicode whitespace (U+0085, U+00A0, ...) is still rejected, and that is a documented deviation pinned in test_py_num_documented_deviations.
The test kit (gcrt::vector_dir(), the kTests[] table, tests.h) and the gen_vectors.py SECTIONS API are unchanged.
NUM_HAND in gen_vectors.py gained 7 whitespace vectors: '\x1c5', '5\x1f', '\x1d', '1\x1e', '\x0b5', '5\x0c', '\r5\n'.


### Done differently from the plan

- Step 3 (the failing run) was done after the files were written. I stashed only host/CMakeLists.txt to get the build failure, then restored it. The failure seen is 'unknown target gcode_rt_tests'.
- py_int and py_float strip only ASCII whitespace (space, \t \n \v \f \r, \x1c-\x1f). Python also strips Unicode whitespace such as U+0085 and U+00A0. This extends the plan's stated ASCII-only deviation, and no vector covers it because the vector alphabet is ASCII. The plan's deviation test checks Arabic-Indic digits and int64 overflow only.
- The vector files and gen_vectors.py do not print python '<found> != <manifest>' with patch versions. They compare major.minor and print the two major.minor strings, as the plan specifies.
- The plan has no step for this fix. I followed the reviewer's recommended fix and committed it as a new commit.
- The deviation test pins the Unicode-whitespace cases for py_int and py_float using UTF-8 bytes (U+00A0 as \xc2\xa0, U+0085 as \xc2\x85). Python's int('5\xa0') and float('5\xa0') succeed, so this is the documented ASCII-only deviation.


### What later tasks must take into account (reviewer)

- Later tasks that reuse py_int/py_float get the corrected whitespace set: ASCII ' ' and \t..\r only. The implementer's earlier note that Python strips \x1c-\x1f for int()/float() is wrong and must not be relied on.


### Open concerns

- py_float still depends on the C numeric locale (strtod) and py_float_repr on GCC 11 or later (std::to_chars for double). Both are PC-only and were already reported.
- Task 3 and later tasks that reuse py_int and py_float now get the corrected ASCII whitespace set. The implementer's report said Python strips \x1c-\x1f; that was wrong and later tasks should not rely on it.


## Task 3: shlex

Status: DONE; review passed: True. Commits: 300730a gcode_rt: shlex port with differential vectors and fuzz.


### Interfaces as built

Header host/include/ph/gcode_rt/shlex.h, namespace ph::gc: bool shlex_split(std::string_view s, std::vector<std::string>& out); as the plan specifies. On false (ValueError) `out` is left empty. Vector files: host/test/gcode_rt/vectors/shlex.json ({python, generator, cases:[{text, tokens|null}]}) and host/test/gcode_rt/vectors/fuzz/shlex_fuzz.jsonl (20000 lines, about 717 KB). gen_vectors.py: SECTIONS gained "shlex" and "shlex_fuzz". A generator for a .jsonl path returns a list of objects, which are written one per line. A .json generator still returns one object. vectors.sha256 now lists all three files. Test names: shlex_vectors, shlex_fuzz_20000 (declared in tests.h, registered in main.cpp kTests and in the CMake test list). The test reads the vectors through gcrt::vector_dir(), not a repo_file helper (none exists in the tree).


### Done differently from the plan

- The fuzz test locates its file through the existing gcrt::vector_dir() (compiled-in GCRT_VECTOR_DIR, env GCRT_VECTORS override) instead of the plan's `__FILE__` trick of `repo_file`, which does not exist in the tree. A missing file is CHECK(false) with the restore message, never a skip.
- I added about 25 hand cases beyond the plan's list: newline-terminated comments, empty quoted strings, escapes inside single and double quotes, \r and \n whitespace, non-ASCII text, a NUL byte, and a lone quote. All expected values come from CPython. The plan's 10 listed cases are included and match the results it states.
- The failing run (Step 3) was a link error rather than the plan's 'no target' error, because test_shlex.cpp and shlex.cpp were written before the CMake edit. It is still a failure at the point the plan intends.


### What later tasks must take into account (reviewer)

- Later tasks should use gcrt::vector_dir() to find vector files. No repo_file helper exists.
- gen_vectors.py SECTIONS generators for .jsonl paths must return a list of objects (one per line). A .json generator returns a single object.
- The shlex_split signature is as specified: bool shlex_split(std::string_view, std::vector<std::string>&) in ph::gc, header ph/gcode_rt/shlex.h. On false, out is empty.


## Task 4: parse_line, ParamMap, GCodeCommand

Status: DONE_WITH_CONCERNS; review passed: True. Commits: 35bca86 gcode_rt: command-line parser, ParamMap and GCodeCommand with differential vectors.


### Interfaces as built

Header host/include/ph/gcode_rt/command.h, source host/src/gcode_rt/command.cpp, namespace ph::gc, all as the plan's Interfaces block, with these differences.
Additions beyond the plan, all in command.h:
- std::string_view py_strip(std::string_view) strips space and \t..\r and \x1c-\x1f, which is what Python's str.strip() does for ASCII.
- bool is_traditional_gcode(std::string_view), a port of gcode.py is_traditional_gcode. Task 5's registry can reuse it.
- std::string py_upper_ascii(std::string_view), as the plan lists it.
Behaviour notes:
- GCodeCommand's respond_raw functor may be empty, in which case messages are dropped.
- reparse_extended leaves params untouched when it throws.
- ack() treats an empty msg as no message.
- get_float and get_float_or take optional<double> bounds, as in the plan. Error text always prints a bound with Python's float repr, so an int bound passed in Python (message 'minimum of 6') prints here as '6.0'.
- get_opt(name) is get(name, None). There is no get-with-string-default.
- ParamMap::find returns const std::string* (nullptr if absent).
- ParsedLine{cmd, params, origline}: origline is the stripped line with the comment kept.
Test and vector kit:
- tests.h declares and main.cpp registers test_parse_line_vectors, test_parse_line_fuzz_6000, test_get_vectors, test_params_duplicate_key_keeps_first_position, test_rawparams_keeps_case_and_comment, test_parse_first_token_truncation, test_parse_m117_space_redispatch, test_parse_nonascii_documented_deviation, test_ack_and_respond.
- gen_vectors.py SECTIONS gained "parse" (vectors/parse.json) and "parse_fuzz" (vectors/fuzz/parse_fuzz.jsonl).
- parse.json holds: lines (line, cmd, orig, params, raw, ext), getters (line, params, call [fn, name, kwargs], result {type, v} or error), set_command, deviations.
- gen_vectors.py also gained capture_line(line) and the real-gcode.py loader _gcode().


### Done differently from the plan

- The plan says rawparams of 'M117 3D PRINT' is '3D PRINT'. Real Klipper (gcode.py get_raw_command_parameters, run by the oracle) gives 'D PRINT', because the parsed command 'M117 3' already covers the '3'. The test pins the Python value 'D PRINT'. The plan's '3D PRINT' only appears after cmd_default's re-dispatch sets the command to M117, so I added a 'set_command' vector section (generated by the real GCodeCommand with _command = realcmd) and the test replays it via set_command(). Task 8's cmd_default_m117_space_redispatch should expect the handler to see rawparams '3D PRINT' after set_command('M117').
- str.strip() also strips \x1c-\x1f for ASCII. The port implements this (py_strip), and hand vectors cover it.
- Added vectors the plan did not list: about 57 hand lines in total (N-prefix variants, checksum variants, control-character whitespace, empty and degenerate lines), 992 getter calls (16 parameter sets with get/get_opt/get_int/get_float and bound combinations, including nan, inf, 1_0, 0x10 and a trailing space), 4 deviation lines (U+00DF, U+00A0, U+2003, U+0131), and a 'set_command' section. Fuzz uses the plan's alphabet and pieces: units are chosen at random and the result is truncated to the drawn length of 0-24.
- The gen_vectors.py --only flag still crashes on --update when other sections' files do not exist yet, because the manifest reads all files. This is pre-existing, and I ran full --update instead.
- A first compile failed on a GCC 15 -Werror=free-nonheap-object false positive when comparing std::vector<std::string> with a temporary initializer list. The test now compares size and element instead; the ParamMap check using Items temporaries compiles fine.
- No vector-coverage count is asserted beyond lower bounds (lines >= 50, getters >= 500, deviations >= 3, set_command >= 5).


### What later tasks must take into account (reviewer)

- Task 8, cmd_default_m117_space_redispatch: the plan's 'rawparams 3D PRINT' only holds after set_command('M117'). Right after parse_line, 'M117 3D PRINT' has command 'M117 3' and rawparams 'D PRINT'. This matches gcode.py:40-48 and the oracle. The vector section set_command (parse.json) pins the post-set_command values. I confirmed the commit's test pins 'D PRINT'. The handler must see '3D PRINT' only after set_command.
- Any later task that ports a Klipper handler passing an int bound to get_float will print '0.0' where Klipper prints '0'. Add an int/float-flagged bound type if that text matters. The vectors currently use only float bounds for get_float.
- Reuse is_traditional_gcode(), py_strip() and py_upper_ascii() from command.h in the Task 5 registry for the register_command name validation. Takeovers go through the same rule.
- GCodeCommand::respond_raw may be empty and drops messages then. Later tasks that need output capture must pass a functor. ack() treats an empty msg as 'ok' only, which matches Python's 'if msg:'.
- Use ParsedLine.origline (the stripped line, comment kept) as the commandline argument to GCodeCommand. The error texts and rawparams depend on it.


### Open concerns

- get_float cannot distinguish an int bound from a float bound, as the plan's signature has optional<double>. Python prints 'must have minimum of 0' for minval=0 and '0.0' for minval=0.0. The vectors use float bounds for get_float and int bounds for get_int only, and the test returns a failure string if a vector ever has an int get_float bound. Later tasks that port a Klipper handler with an int bound on get_float will print '0.0' where Klipper prints '0'. If that matters, add a bound type with an int/float flag.
- py_int and py_float reject Unicode whitespace and ints beyond int64, as Task 2 documented. A getter on a value with a non-ASCII digit therefore differs from Python.
- Non-ASCII text is a documented deviation: ASCII-only upper() and strip(), and byte-wise slicing in rawparams. The test parse_nonascii_documented_deviation fails if a deviation line starts to agree with Python.
- ctest does not print the ph_tests pass count, so I could not read '13294 passed' directly. ph_tests passed under ctest, and no ph_tests source was touched.


## Task 5: The command registry

Status: DONE; review passed: True. Commits: fa0225c gcode_rt: command registry with take/put, mux and the ready/not-ready tables.


### Interfaces as built

Header host/include/ph/gcode_rt/step.h, namespace ph::gc, as the plan states. Wait has an enum Kind (None, MovesIdle, Homing, Heater, TempRange, ProbeRun, IdleThenMotorsOff, Throttle, Until), kind, heater, a and b. FrameOpts has catch_errors, on_caught and on_pop. Step has kind (Done, Wait, PushScript), wait, script and opts, plus static done(), wait_for(Wait) and push(std::string, FrameOpts = {}), all defined inline (no step.cpp). `using Handler = std::function<Step(GCodeCommand&)>`.

Header host/include/ph/gcode_rt/registry.h, source host/src/gcode_rt/registry.cpp. Entry is {Handler fn; bool extended; std::string help;}. CommandRegistry is non-copyable and has these members, matching the plan's Interfaces block with no signature difference:
- static bool is_traditional(std::string_view), which delegates to is_traditional_gcode
- register_command(name, Handler, bool when_not_ready=false, const std::string& help="")
- std::optional<Entry> take_command(name)
- put_command(name, Entry)
- register_mux_command(cmd, key, std::optional<std::string> value, Handler, help="")
- const Entry* find(name) const, which searches the active table
- set_ready(bool), bool ready() const
- std::vector<std::string> names() const, which returns the active table's names sorted

Behaviour:
- take_command returns the READY entry with its help, and erases the name from both tables.
- put_command sets extended = e.extended || !is_traditional(name). An entry already wrapped for extended parsing stays extended under a traditional name, and a plain entry put under a non-traditional name becomes extended. Both match the Python wrapper.
- put_command never adds the entry to the base table.
- register_mux_command registers the dispatcher handler first (so a failed registration leaves no mux entry), and the mux table is keyed by the original command name and never erased.
- The duplicate-value error text is "mux command C K V already registered ({'a', None})". The part after " already registered (" is not Python's dict repr, and the test compares only up to that marker.

Vector file host/test/gcode_rt/vectors/registry.json, section "registry" in gen_vectors.py. Format: {python, generator, is_traditional:[[cmd,bool]], cases:[{id, ops, expect}]}. Each op is {op: register, name, tag, not_ready, help}, {op: take, name}, {op: put, name, tag}, {op: mux, cmd, key, value|null, tag}, {op: ready, value} or {op: dispatch, line}. Each expect row is {error|null, took|null, handled_by|null}.

Tag convention: the mux command itself carries the tag "mux:<CMD>". `took` for a taken mux command is "mux:<CMD>", and put of that tag re-registers it under a new name. The cases are register_basic, invalid_names, not_ready_tables, take_put, take_put_extended, extended_dispatch, mux_basic, mux_survives_take and mux_name_conflicts. The generator stores the duplicate-mux error text cut right after " already registered (", because the dict repr contains function addresses and would make the vectors non-deterministic.

Tests registered in tests.h and main.cpp: registry_is_traditional_vectors, registry_cases_match_python, registry_take_put_keeps_help_and_flags, step_constructors. CMakeLists.txt has registry.cpp in ph_gcode_rt and test_registry.cpp in gcode_rt_tests.


### Done differently from the plan

- Step 3 (the failing run) was done after writing the files, by stashing only host/CMakeLists.txt. The failure seen was a link error, not the plan's 'build failure' on a missing target.
- The plan's take_put and register_basic cases are extended. register_basic also sets ready=true and dispatches FOO and 'FOO A=1'. take_put also checks that a put entry is not in the base table. I added take_put_extended, extended_dispatch (extended parsing and 'Malformed command'), and mux_name_conflicts (a mux over an existing plain command, over a traditional name, and with an invalid name). All expected values come from the real GCodeDispatch.
- put_command computes extended as e.extended || !is_traditional(name), instead of 'keeps extended' as the plan words it. This follows gcode.py exactly (the wrapper is kept and a new name gets its own wrapper). For a plain entry put under a non-traditional name, the plan's literal text would have given extended=false.
- The vectors carry the entry tag 'mux:<CMD>' for mux commands. This is a convention of mine because the plan does not say how a mux command's own entry is tagged. In the test, identifying a taken entry works by running its handler on a probe command, except for mux entries, which use the driver's own bookkeeping.
- The non-traditional name rule is ASCII-only (the name must match [A-Z0-9_], with no digit at index 0 or 1). Python's isalnum() and upper() also accept Unicode letters. This is documented in registry.h, but no vector pins it.


### What later tasks must take into account (reviewer)

- Later tasks that rename or take over commands must re-register through put_command(new_name, taken_entry). Do not call register_command with a copied Handler, or help and extended are lost.
- register_mux_command always registers its dispatcher in the ready table only (when_not_ready=false), as Python does. The mux table is keyed by the original command name and never erased, so a renamed mux command still dispatches.
- Task 8's dispatcher must run reparse_extended() when Entry.extended is true and report 'default' when find() returns null. The registry has no dispatch method of its own. The test's Replay::run shows the intended driver shape, including copying the Entry before calling it.
- Registry::find searches only the active table (ready or base, selected by set_ready). Klipper's shutdown swap to base handlers is therefore set_ready(false).
- A duplicate-mux error message is 'mux command C K V already registered ({...})', where the C++ dict text is not Python's repr. Any later golden comparison of this text must cut at ' already registered ('.


### Open concerns

- Help text: Python keeps gcode_help keyed by command name for the life of the dispatcher, so help survives take_command. It also stays under the OLD name after put_command under a new name, and a later register_command(name, fn, desc=None) after a take still shows the old help. The C++ Entry.help travels with the entry, as the plan and reviewer notes require. The help listing can therefore differ from Python in those two edge cases. No vector covers help, and the plan does not need it until the status 'commands' tree (Task 13 or later).
- register_command and put_command take a Handler by value, so a handler registered under a name and later put under another is a copy of the same std::function. Handlers that capture mutable state by value would be duplicated. Task 16 should capture shared state by reference or pointer, as Klipper's bound methods do.


## Task 6: The Python runtime oracle core, the effects table, and the worlds `bare` and `cmddefault` with committed goldens

Status: DONE_WITH_CONCERNS; review passed: True. Commits: 62a3703 ratos_oracle: Klipper-driven runtime oracle, effects table, worlds bare and cmddefault with committed goldens.


### Interfaces as built

Paths:
- Oracle: host/tools/ratos_oracle/runtime_oracle.py, effects.py, effects.json.
- Inputs and goldens: host/test/gcode_rt/scenarios/{worlds.json, ctx_small.json, scenarios.json, scenarios.sha256, expected/<id>.jsonl}.
- README section "Runtime oracle" documents all formats.

CLI: `runtime_oracle.py --synthetic [--world W] --update|--check`, `--list-unknown WORLD`, `--export-macros WORLD [--out FILE]`.
- `--check` runs the assertions, determinism, disk and manifest comparison, the stray-file check, and the Python major.minor check against the manifest header `# python 3.12.3`.
- The manifest lines are `<sha256>  test/gcode_rt/scenarios/expected/<id>.jsonl`.
- `--export-macros` prints macros_raw.json to stdout, or to `--out`. `--synthetic` does not write macros_raw.json yet; Task 16 has to decide where it goes.

Python API:
- `effects.Effects.load(path)`, `.with_commands(extra, skip_global)`, `.apply(cmd_name, gcmd, state)` returning `(fx, {'waits': [...], 'script': None | {'text', 'catch'}})`.
- `EffectsState(status)` holds `.status` and `.saved`.
- `effects.constants` has `software_version`, `shutdown_suffix` (""), `not_ready_message` and `home_position`, plus `*_source` strings.
- `runtime_oracle.World(world_spec, sc, effects_base)` and `run_scenario(sc, worlds, effects_base)` returning `(stream, world)`.
- `World` has `.rec.events`, `.macros`, `.delayed`, `.reactor`, `.printer`, `.state`, `.unknown`, `run_job()`, `advance()`, `fire()`, `final_event()`.
- Names asserted: `assert_nested_prim_fail`, `assert_post_state`, `ASSERTIONS`, `GLOBAL_ASSERTIONS`.

Event stream: one compact JSON object per line, in the order given in the README table. Fields match the plan; the points below are what the plan left open.
- A `job` event comes AFTER the mutex release.
- A shutdown emits `shutdown {msg}`, then `event klippy:shutdown`, then `say // Klipper state: Shutdown`.
- `event` is emitted only for gcode:command_error and klippy:shutdown.
- The `macro` exit event is emitted on error too.
- `cmd.params` are the real parsed params, so a traditional G-code line carries `["G","28"]` and `M117 hello` carries `["HELLO",""]`.
- `cmd.fx` is a flat `{path: value}` of the leaf paths written, in write order. A float written from a set_param is a float, for example `fan/speed` from `M106 S128` is 0.5019607843137255.
- `final.status` leaves are flattened dict paths, and an empty dict counts as a leaf.

Recorders are registered ready-only (`when_not_ready=False`). Before ready, every recorder name reaches cmd_default and raises the state message.

Per-world `ctx_small.json` leaves are the same `a/b/c` paths the effects ops use, for example `toolhead/position/x`, `gcode_move/gcode_position/e`, `heater_bed/target`.


### Done differently from the plan

- Plan step 1 says the failing run is `FAILED: no generator`. I produced it with a stub main that holds the assertion functions, then replaced the stub with the full oracle.
- The plan says a console job emits no job-ordering detail. I chose and documented: `job` is emitted after the mutex release, and a shutdown emits `shutdown`, then `event klippy:shutdown`, then the dispatcher's `Klipper state: Shutdown` say. Task 7/8 must emit the same order.
- constants.shutdown_suffix is "" (per the Task 1 note), with `shutdown_suffix_source` and `not_ready_message_source` strings next to the constants. `--check` verifies the not-ready text equals klippy.py's message_startup, read with ast.
- assert_nested_prim_fail: the plan text is ambiguous about 'exactly one ok after them'. I assert exactly one `ok` between the last echo and the P_C cmd event, because P_C's own line also acks. The real stream is 4 echoes, `ok`, P_C, `ok`.
- Recorders are registered ready-only. The plan does not say, and real M118 is when_not_ready. Net effect: `M118` before ready raises the state message in cmddefault_not_ready, which is what that golden shows.
- ReactorTimer clock handling: while an `advance` timer runs, `monotonic()` equals its wake time even if that is below the current clock, and the clock ends at max(original clock, `to`). `fire` runs the callback at the current clock.
- `--synthetic` does not yet write macros_raw.json; only `--export-macros` does. The plan says '`--synthetic` from Task 16 on', so Task 16 must wire it and pick the path.
- The effects_matrix scenario is 49 lines rather than 'about 40'. It adds M104.1, M109.1, M190, M221, a bare SAVE/RESTORE_GCODE_STATE, SET_HEATER_TEMPERATURE without TARGET, `G1 Y2 X7`, M400, PROBE, G4, M117, M118, RESPOND, SAVE_VARIABLE, `G28 Z` and M204 beyond the plan's list.
- Wait ops produce no stream event. Both sides must therefore yield the Wait kinds from the same table; the effects_matrix golden does not carry them.


### What later tasks must take into account (reviewer)

- Task 7 and Task 8: reproduce the event order fixed by the goldens: `job` after the mutex release; shutdown order `shutdown`, `event klippy:shutdown`, `say // Klipper state: Shutdown`; the `macro` exit event also on error; `event` only for gcode:command_error and klippy:shutdown; `cmd.params` as the real parsed params (`M117 hello` gives [["HELLO",""]], `G28` gives [["G","28"]]); `cmd.fx` as the flat leaf paths in write order, with a float written from set_param kept a float; `final.status` as flattened leaf paths where an empty dict counts as a leaf.
- Task 7: add a separate check of pending Wait kinds, since the stream does not carry them. Use the same effects.json wait kinds, with WAIT_HOME giving Homing and WAIT_IDLE giving MovesIdle.
- Task 8: register recorders ready-only (when_not_ready=false), and register the C++ cmddefault world's M117, M118 and M23 the same way, so cmddefault_not_ready matches. A name that a macro renames to is never registered as a recorder, and `world.unknown` bookkeeping is Python-only.
- Task 16: wire `--synthetic` to write macros_raw.json at a gitignored path, add the cfg-world scenarios and their world assertion functions, and use the `scen_dir` parameter of World for a world-specific cfg path. Also keep `--update --world W` byte-identical for earlier goldens.
- Task 18: --list-unknown only sees names a scenario dispatched while ready. Compute the rename bases from the raw config, as the plan says.


### Open concerns

- The goldens fix an event order that the plan left open (job after release; the shutdown, event, say order). Task 7's stream comparison and Task 8's runner must reproduce it, or the oracle and goldens must be regenerated together. This is the main thing the Task 6 reviewer should confirm.
- Waits are not observable in the stream, so a wrong Wait kind in the C++ effects interpreter would not be caught by the goldens. Task 7 needs a separate check of the pending waits.
- The cfg-world paths (macros, rename, delayed timers, `vars`, `timer`, `macro` events) have no committed golden yet. I exercised them only with an uncommitted smoke cfg. Tasks 16 and 17 add the committed ones.
- `RtMutex` raises RuntimeError if contended. That cannot happen in the current model, but a future parked-holder model would have to replace it.
- Python tooling ran on the laptop only; the only cluster build was the unchanged default suite.


## Task 7: The C++ effects interpreter and the stream comparison (test kit)

Status: DONE; review passed: True. Commits: 3489e03 gcode_rt test kit: effects interpreter and stream comparison.


### Interfaces as built

Namespace ph::gc::testkit, using json = nlohmann::ordered_json.

host/test/gcode_rt/stream.h and stream.cpp:
- bool strict_equal(const json&, const json&);
- std::string normalize_message(const std::string&);
- struct StreamDiff { bool same; std::string description; };
- StreamDiff compare_streams(const std::vector<json>& golden, const std::vector<json>& got);
- std::vector<json> read_jsonl(const std::string& path); throws std::runtime_error when the file is unreadable or a line does not parse.
- std::string hostsrc_path(const std::string& rel); uses the __FILE__ trick and throws if __FILE__ does not end in /test/gcode_rt/stream.cpp.

host/test/gcode_rt/effects.h and effects.cpp (effects.h includes stream.h):
- struct EffectsTable { static EffectsTable load(const std::string& path); json constants; json commands; bool has(const std::string&) const; const json* ops(const std::string&) const; std::vector<std::string> names() const; void add_extra(const json&); }
- struct EffectsState { json status; std::map<std::string, json> saved; static EffectsState from_ctx(const json& ctx_printer); }
- struct EffectResult { json fx; std::optional<std::string> script; bool script_catch; std::optional<Wait::Kind> wait; }
- EffectResult apply_effects(const EffectsTable&, EffectsState&, GCodeCommand&); throws CommandError.
- json status_diff(const json& before, const json& after);

Differences from the plan's Interfaces block: the signatures are as specified, with these additions. EffectsTable has a public `json commands` member (the table name -> ops array). load() and add_extra() validate ops like effects.py (unknown op, unknown wait kind, script op not last) and throw std::runtime_error.

CMake: ph_gcode_rt_testkit is a STATIC library of test/gcode_rt/effects.cpp and stream.cpp. It links ph_gcode_rt PUBLIC, has third_party as a SYSTEM PUBLIC include dir and test/gcode_rt as a PUBLIC include dir. gcode_rt_tests now links ph_gcode_rt_testkit, and its own source list is main.cpp plus the test_*.cpp files, with test_effects.cpp added.

Tests registered in tests.h and main.cpp: effects_replay_golden_matrix, effects_ops_by_hand, normalize_message_rule, strict_equal_and_diff, compare_streams_reports_first_difference.

Pattern for later tasks: build a GCodeCommand for a recorder with parse_line, then GCodeCommand(pl.cmd, pl.origline, pl.params, false, {}), then reparse_extended() when !CommandRegistry::is_traditional(pl.cmd). That is what the matrix test does.


### Done differently from the plan

- strict_equal compares objects key by key IN ORDER, so two objects with the same entries in a different order differ. The plan says only 'like ==, but 5 differs from 5.0 and true from 1'. I made order matter because the streams are exact, including the first-write order of fx. This is deliberately stricter than nlohmann's ==. Signed and unsigned integers count as one kind.
- status_diff compares leaves with Python's != (5 equals 5.0), not strict_equal. The golden final.status is built with Python's != in runtime_oracle.py:539, so this matches it. An empty object, an array and a {"__tuple__": [...]} tag are leaves, and only leaves new or changed in `after` are listed (a leaf removed in `after` is not reported, as in Python).
- normalize_message accepts an optional prefix. A leading '// ' or '!! ' is kept, but job.error and timer.error carry no prefix, so a bare 'Error evaluating ...' is normalized the same way. The plan's rule only names the prefixed form.
- EffectResult.wait holds the LAST wait op of a command, because the plan's EffectResult has a single optional. Python collects a list. Every command in the table has at most one wait, so nothing differs today. Task 8 must add a check if a command ever gets two.
- The test finds the matrix lines by reading scenarios.json (scenario effects_matrix, jobs[0].text) and walks the golden's cmd events and '!! ' say events in order. It also compares the golden's line, cmd, raw and params for each cmd event, which the plan did not ask for.
- hostsrc_path uses the __FILE__ trick as the plan says. It works on the cluster copy and I did not use the vector_dir() CMake definition. It throws if __FILE__ is relative, but CMake passes absolute paths, so it did not trigger.
- The failing run in Step 2 was a CMake 'No SOURCES given to target' error. The plan expected 'effects.h missing'. It is a build failure at the intended point.


### What later tasks must take into account (reviewer)

- Task 8: use the testkit as built. The include dir test/gcode_rt is PUBLIC on ph_gcode_rt_testkit and third_party is a SYSTEM include. scenario.cpp goes into the ph_gcode_rt_testkit library in CMakeLists.txt, never into gcode_rt_tests. Also add a check that no command yields two waits, since EffectResult.wait is a single optional.
- Task 8: build commands the way test_effects.cpp's make_cmd does (parse_line, GCodeCommand(pl.cmd, pl.origline, pl.params, false, respond_fn), reparse_extended() when !CommandRegistry::is_traditional(pl.cmd)). Pass a real respond functor, because an empty RespondFn drops messages.
- Task 8 and 9: compare_streams applies normalize_message to say.text, job.error and timer.error. normalize_message also accepts text with no '// ' or '!! ' prefix (so job.error and timer.error are normalized too), which goes beyond the plan's rule but is needed by it.
- Task 8 and 9: cover the `script`, `fail` and `wait` ops through the scenario goldens (waits, nested macros, injections). Task 7 cross-checks only the matrix ops against Python.
- Task 7's replay test finds its matrix lines by reading scenarios.json, so Task 16 changes to scenarios.json must keep the effects_matrix id and jobs[0].text intact.


### Open concerns

- effects_replay_golden_matrix only exercises the ops that the effects_matrix scenario covers, which is all ops except `script` and `fail`. Those two, and `wait` yielding Wait kinds, are covered only by hand in effects_ops_by_hand through add_extra, so they have no cross-check against Python.
- The restore_state implementation does not check that the saved gcode_position and position objects have all four of x, y, z and e keys. It would throw std::out_of_range, as Python would raise KeyError. This is unreachable with the committed ctx_small.json.


## Task 8: GCodeRuntime core and the ScriptRunner (frames, waits, FIFO mutex), with the scenario driver

Status: DONE; review passed: True. Commits: 1df6116 gcode_rt: GCodeRuntime core, script runner with frames, waits and FIFO mutex; scenario driver.


### Interfaces as built

All in namespace ph::gc unless noted.

host.h (include/ph/gcode_rt): WaitState, JobResult, JobDone, RuntimeHost and Observer exactly as in the plan, plus constexpr double kNever = 9999999999999999.0. It includes <kjinja/kjinja.h> and uses jinja::value only in RuntimeHost::remote_method.

runtime.h: GCodeRuntime(RuntimeHost&, Observer* = nullptr), non-copyable. Members:
- registry(), runner(), host(), observer()
- on_connect(fn), on_ready(fn), connect(), set_ready()
- shutdown(msg), is_ready(), is_shutdown()
- respond_raw(text), respond_info(msg, bool log = true), respond_error(msg)
- Step cmd_default(GCodeCommand&)
cmd_default may throw CommandError, for the not-ready state text or a bad S value. The state text comes from host().state_message(shutdown_, first_shutdown_msg).

runner.h: ScriptRunner(GCodeRuntime&), non-copyable, with a destructor defined out of line because Frame is private and incomplete in the header.
- submit_console(text, JobDone = {}), submit_script(text, JobDone = {})
- tick(double now, int max_lines = 60)
- busy(), depth() (the frame count; the root counts), max_depth_seen()
- abort_all(reason) is an empty stub, left for Task 9
- static constexpr size_t kMaxFrames = 32
Order at a root's end: on_pop, then Observer::mutex(false), then done(JobResult{}).

Testkit (namespace ph::gc::testkit):
- recording_host.h: chaos_draw(seed, stream, n), and RecordingHost : RuntimeHost, Observer.
  - RecordingHost(json constants, ChaosConfig). Public: events, clock, macro_depth, mutex_held, emit(json), draw_budget(), draw_submit_delay(), chaos().
  - Observer::send_event emits `event <name>`. Observer::shutdown emits `shutdown` then `event klippy:shutdown`.
  - state_message(true, r) returns r + constants.shutdown_suffix.
- scenario.h:
  - ChaosConfig as in the plan.
  - World{name, cfg, ctx, recorders, effects_extra, skip_global}, with static from_json(name, spec) and load_all(), which reads worlds.json.
  - ScenarioRun{events, depth_after, busy_after}.
  - Harness(const json& scenario, const World&, const ChaosConfig&), non-copyable. Methods: runtime(), host() (RecordingHost&), events(), effects(), submit_job({kind: console|script, text}), tick(), busy(), finish().
  - run_scenario(scenario, World, ChaosConfig), check_scenario(id, ChaosConfig), recorder_names(base EffectsTable, World, rename_targets).
  - Harness throws std::runtime_error for a world with a cfg, and for job kinds other than console and script. Both are for Task 16 and Task 17.


### Done differently from the plan

- Step 2 (the failing run) was skipped: I wrote the implementation and the tests together and went straight to a passing build. There was no failing-first evidence for this task.
- Harness is an addition to scenario.h that the plan's Interfaces block does not list. run_scenario is built on it. Tests that drive the runner by hand (submit, tick, abort_all, a pending wait) need it, so Task 9's runner_abort_all_leaves_no_state should use Harness.
- recorder_names takes the BASE effects table and applies skip_global, effects_extra and the world's recorders itself, so the caller does not pass a pre-merged table. A rename target is dropped from the list.
- Eight tests were registered, three more than the plan lists: runner_effects_table_one_step_per_command, runtime_respond_error_multiline and runtime_shutdown_order_and_idempotence. The test-kit review note asked for the first; the other two check respond_error and the shutdown event order against slices of the committed goldens (cmddefault_not_ready and builtins_m112), since the runner's error path belongs to Task 9.
- ScriptRunner::tick throws std::logic_error when a wait returns Failed, because failure unwinding is Task 9. abort_all is an empty stub, and push_frame does not enforce kMaxFrames yet (Task 9).
- RecordingHost::wait_done keeps a per-wait pending counter. The first poll of a wait draws its pending-poll count from chaos_draw(seed, 1, seq), where seq is the wait's sequence number. The runner polls once in the same tick that the wait begins.
- ChaosConfig.wait_fail_injections is declared but has no effect yet (Task 9). An injected 'command' failure is always thrown as CommandError for now.
- The scenario driver's final event writes vars as {} and in_script as []. The macro store (Task 16) must supply both.
- The Harness constructor takes the clock start from the scenario's 'start' and advances it by 0.001 per tick. This is not observable in the stream.


### What later tasks must take into account (reviewer)

- Task 9: the tests must drive the runner through testkit::Harness (submit_job/tick/busy/finish/runtime()), which the plan's Interfaces block omits. For example, runner_abort_all_leaves_no_state needs it.
- Task 9: wait_fail_injections is declared in ChaosConfig but has no effect. RecordingHost::wait_done never returns Failed, and recorder() always throws CommandError for a 'command' injection. Task 9 must add the failure-delivery path in RecordingHost or the Harness recorder. runner_wait_failed_unwinds needs a host that can return Failed.
- Task 9: tick() and finish_command() are where unwinding goes. dispatch_line has no try/catch, and reparse_extended() is called there unguarded, so a Malformed command throw also needs handling. abort_all is an empty stub. cancel_wait is only implemented in RecordingHost, and the runner never calls it yet.
- Task 9: kMaxFrames is not enforced. push_frame must refuse a child beyond 32 frames (the root counts) with CommandError("Macro nesting too deep (32)") raised at the calling line. frames_.reserve(kMaxFrames) is already done.
- Task 9: the RatOS _TRY model (child frame, then except frame, re-raise, finally frame) from the Task 1 notes still applies. The current FrameOpts has only catch_errors and on_caught.
- Task 16: Harness throws std::runtime_error for a world with a cfg, and for job kinds other than console and script. The final event writes vars as {} and in_script as []. The macro store must supply real values and macro enter/exit events (Observer::macro), and must call RecordingHost's macro_depth hooks. Also decide where --synthetic writes macros_raw.json.
- Task 10: register_builtins() is called from the GCodeRuntime constructor, which currently registers nothing. Builtins must be registered with when_not_ready=true. state_message(true, r) returns r + constants.shutdown_suffix, which is "" today, so the M112 state text is 'Shutdown due to M112 command'.
- Later tasks that build recorders: recorder_names takes the BASE effects table and applies skip_global, effects_extra and the world's recorders itself. Do not pass a pre-merged table.


### Open concerns

- Nothing here exercises the error path (CommandError, internal error, failing waits). An injection that fires, or a `fail` op, would terminate the process until Task 9 lands.
- Task 9's runner_depth_limit_32 and runner_abort_all tests need hooks I only stubbed. The loop in tick() and finish_command() is the place to add unwinding. The frame stack is heap-allocated, so the C stack does not recurse.
- In dispatch_line, extended entries call reparse_extended() before the handler, and a throw there is Task 9's job as well. The Handler is copied before the call because a handler may re-register commands.


## Task 9: ScriptRunner error unwinding, catch frames, internal errors, the frame limit and abort_all

Status: DONE_WITH_CONCERNS; review passed: True. Commits: 610faf0 gcode_rt: error unwinding, catch frames, internal errors, frame limit and abort_all.


### Interfaces as built

No new public names, as the plan says.
- ScriptRunner (runner.h): the public API is unchanged. abort_all(reason) is now implemented. New private members: std::unique_ptr<Frame> take_top() (pops the top frame and runs its on_pop once) and void raise_at(bool internal, const std::string& msg). Frame gained cur_name, the command name as parsed.
- Test kit, additions to RecordingHost (recording_host.h): public bool hold_waits (every wait stays Pending while set), int cancel_count (cancel_wait calls), void arm_wait_failure(std::string msg) (the next wait that begins fails with msg after its pending polls; wait_done then returns WaitState::Failed and sets *err). cancel_wait also clears an armed failure.
- Harness::recorder: with chaos.wait_fail_injections, an injected 'command' failure arms RecordingHost::arm_wait_failure(message) and returns Step::wait_for(Wait{kind=Wait::Until}) instead of throwing. Injections of kind 'internal' still throw std::logic_error.
- Tests registered in tests.h and main.cpp, and test_unwind.cpp is in CMake's gcode_rt_tests: runner_scenarios_match_oracle_all, runner_nested_error_echo_per_level, runner_console_continues_after_error, runner_catch_frame_stops_error, runner_internal_error_shuts_down, runner_depth_limit_32, runner_abort_all_leaves_no_state, runner_wait_failed_unwinds, cmd_default_blank_line_when_not_ready_raises.
- Behaviour that later tasks consume: error order in raise_at is echo (respond_error plus the gcode:command_error event, or shutdown plus respond_error for an internal error), then ack and continue (need_ack frame), or pop with on_pop (then on_caught for a catching frame and the parent's line completes, or raise at the parent's line). At a root, the order is on_pop, Observer::mutex(false), then done(ok=false, original message). Dispatch exceptions are classified as CommandError (echo plus event) versus any other std::exception or '...' (internal). The command name in the Internal error text is the parsed name (f.cur_name), as in Python.


### Done differently from the plan

- The plan's Step 2 said to run the failing test with the new tests in place: I did that by reverting only runner.cpp and runner.h (the test and testkit changes stayed). The failures were the 'terminate called after throwing CommandError' the plan predicts.
- A PushScript refused by the 32-frame limit still runs the step's opts.on_pop once, before the CommandError is raised at the calling line. Reason: the handler (the future macro store) has already done its enter-side work (in_script, macro enter event), and a frame that never exists would otherwise leak it. Task 16 must make its enter and exit hooks balanced under this rule. The plan does not say what happens to on_pop in this case.
- The wait-failure delivery for ChaosConfig.wait_fail_injections is done in Harness::recorder plus RecordingHost (Wait::Until as the carrier kind), not in the runner. The wait still draws its pending polls before failing, so the echo timing varies per seed but the stream does not.
- runner_depth_limit_32 also asserts max_depth_seen() == kMaxFrames, a check the plan did not list. runner_wait_failed_unwinds adds a script-root variant (job event ok=false, error 'homing failed'). runner_abort_all_leaves_no_state uses two nested pushers with on_pop counters and also checks that a queued second job gets done(false, 'test'), that no echo or gcode:command_error appears, that Observer::mutex(false) is emitted, and that abort_all on an idle runner changes nothing.
- abort_all emits Observer::mutex(false) for the root that held the mutex and calls dones in this order: the running root first, then queued jobs. It moves frames and queue out of the runner before calling any done, so a done that submits a new job is not aborted.
- The catch frame stays as the plan's catch_errors (CommandError only, internal errors pass through) and is not remodelled as RatOS's _TRY. See concerns.


### What later tasks must take into account (reviewer)

- Task 16 or 18, whichever ports RatOS _TRY, must extend FrameOpts and the runner. _TRY needs a child frame, then an except frame on error, then a re-raise of the original error, then a finally frame, with errors inside the except and finally scripts swallowed after their echo. catch_errors only models the plan's synthetic bare_catch.
- Task 16: the macro enter and exit hooks (in_script, the macro enter/exit events, macro_depth) must be balanced under the rule that on_pop runs once even when the 32-frame limit refuses the child.
- Task 16: the macro exit event is emitted on error as well. After a refused push the macro enter event has already happened, so on_pop must emit the exit.
- Tests that need a failing wait can use RecordingHost::arm_wait_failure and hold_waits. cancel_count is available for abort tests.
- abort_all calls the running root's done first, then the queued jobs' dones. It moves the frames and queue out of the runner before calling any done, so a done that submits a new job survives the abort.


### Open concerns

- RatOS _TRY is not modelled. Task 1's notes say _TRY runs the child frame, then an except frame on error, re-raises the original error, and always runs the finally frame, with errors in the except and finally scripts swallowed after being echoed. FrameOpts has only catch_errors, on_caught and on_pop, which cannot express that. The bare_catch golden is the plan's synthetic catch, which the runner reproduces. Whichever task ports ratos _TRY (Task 16 or 18) must extend FrameOpts and the runner, or compose it from child, except and finally frames in the handler. Nothing in the pinned RatOS code needs catch_errors to swallow an error.
- The 'Internal error' path uses the exception's what() as the message for done() at a script root. Python's message for a bare RuntimeError is not compared anywhere, so this is unobservable in the goldens, but a later scenario that compares job.error after an internal error at a script root should check it against the oracle first.
- The two-wait check asked for in the Task 8 review (no command yields two waits) was already covered by Task 8's runner_effects_table_one_step_per_command, which still passes.


## Task 10: The dispatcher's own commands

Status: DONE; review passed: True. Commits: 5c7f873 gcode_rt: M110, M112, M115, RESTART, ECHO, STATUS and HELP.


### Interfaces as built

GCodeRuntime::register_builtins() is private, declared in include/ph/gcode_rt/runtime.h and called from the GCodeRuntime constructor. It registers in the order of gcode.py:108-113. Helps are RESTART "Reload config file and restart host software", FIRMWARE_RESTART "Restart firmware, host, and reload config", STATUS "Report the printer status", HELP "Report the list of available extended G-Code commands". M110, M112, M115 and ECHO have no help.
Handler details:
- M115 acks "FIRMWARE_NAME:Klipper FIRMWARE_VERSION:<host.software_version()>" and falls back to gcmd.respond_info when the ack is not sent.
- ECHO calls respond_info(commandline).
- STATUS throws CommandError of the state message with trailing whitespace stripped, plus "\nKlipper state: Not ready", when the printer is not ready.
- HELP lists names from registry().names() (the active table, sorted) that have a help, as "%-10s: %s", and prefixes "Printer is not ready - not all commands available." when not ready.
- request_restart is called with "restart" or "firmware_restart".
Test kit:
- RecordingHost::request_restart(kind) override emits {"e":"restart","kind":kind}.
- New tests, registered in tests.h and main.cpp: builtins_scenarios_match_oracle, builtins_echo_bare_word_is_malformed, builtins_m112_then_everything_errors. They live in test/gcode_rt/test_builtins.cpp, which is added to gcode_rt_tests in CMake.
- Scenarios builtins_help and builtins_help_not_ready are new in scenarios.json, with goldens in expected/ and updated entries in scenarios.sha256.
No signature of the plan's Interfaces block differs.


### Done differently from the plan

- The plan's tests do not cover HELP, and no existing golden did. I added two oracle scenarios (builtins_help, builtins_help_not_ready) to scenarios.json and regenerated them with runtime_oracle.py --synthetic --update. The expected HELP text comes from real gcode.py running in the oracle, not from memory. builtins_scenarios_match_oracle covers 5 ids (the plan's 3 plus these 2).
- RecordingHost had no request_restart override, so RESTART produced no 'restart' event, which the golden expects. I added the override in test/gcode_rt/recording_host.h, emitting {e:restart, kind}.
- Step 2 (failing run) was done after the implementation was written, by temporarily commenting out the register_builtins() call. The failure seen was '13 passed, 310 failed', not the plan's literal '// Unknown command:"M110"' message, though the cause is the same.
- register_builtins is private, not public. The plan only says the constructor calls it.
- Test name builtins_echo_bare_word_is_malformed checks the two says (the Malformed echo and '// ECHO MSG=hi') from the builtins_ready run. builtins_m112_then_everything_errors checks the post-shutdown state echo plus ack for both jobs and that no cmd event occurs (P_A and P_B never reach a handler).
- In Python, RESTART when the printer is ready does toolhead dwell and wait_moves before request_exit. The C++ only calls host.request_restart(kind). The oracle also replaces request_restart with an event, so the goldens carry no such waits.


### What later tasks must take into account (reviewer)

- Task 16 and Task 18: do not register recorders or macros under M110, M112, M115, RESTART, FIRMWARE_RESTART, ECHO, STATUS or HELP. If a config renames one, use take_command and put_command so the help text and the extended flag survive.
- HELP lists names from the active table, so any later command that gets a help string will change the builtins_help goldens. Task 16 and later must regenerate the goldens deliberately, and only if they register commands with help in the cmddefault world.
- Task 17 (real host): the host's request_restart must do the toolhead dwell and wait_moves that Python's request_restart does when the printer is ready. The runtime only signals the request.
- RecordingHost::request_restart now emits {e:restart,kind}. Any new scenario that uses RESTART or FIRMWARE_RESTART must expect that event.


### Open concerns

- Later tasks that register recorders or macros under the names M110, M112, M115, RESTART, FIRMWARE_RESTART, ECHO, STATUS or HELP will conflict with or override the builtins. The effects table and the worlds currently have none of these names. Task 16 and Task 18 should keep it that way, or use take_command and put_command if a config renames one.


---

Suite at the end of task 19 (commit 0f8e74b, as reported by the task; see the scoreboard `docs/dev/macro-runtime-scoreboard.md`):
`ph_tests` 13352 passed, `gcode_rt_tests` 8685 passed, `ratos_diff` 936 of 936, `gcode_rt_diff` 2052 of 2199 RatOS scenarios
(147 mismatches in four causes, 0 state violations, 0 leaks), 46 of 46 synthetic scenarios.


## Task 11: kjinja compile once, render many, and the step/depth hook (engine addition 1)

Status: DONE; review passed: True. Commits: f1cf185 kjinja: compile once and render many, step and depth limits.


### Interfaces as built

As the plan, with these details. runtime.h: jinja::exec_limits {max_steps, max_depth, should_abort, steps, depth, max_depth_seen, tripped enum None/Steps/Depth/Abort}. It sits before struct context, which gets the member `exec_limits* limits = nullptr`. The copy constructor (and therefore snapshot()) copies it. runtime.h also gains the includes <cstdint> and <functional>. kjinja_rt.h (includes only <kjinja/kjinja.h>, <memory>, <string>): using KjLimits = jinja::exec_limits; kKjStepLimitMsg, kKjDepthLimitMsg and kKjAbortMsg as inline constexpr const char*; class KjTemplate { static compile(name, source); name(); source(); } (copyable, shared_ptr<const jinja::program>, compile throws std::runtime_error); KjResult kj_render(const KjTemplate&, const jinja::value& globals, KjLimits* limits = nullptr), declared as a friend of KjTemplate. Counting: one step and one depth level per call of statement::execute when ctx.limits is set. The call that makes steps exceed max_steps (steps == max_steps+1) or depth exceed max_depth throws. should_abort is polled when (steps & 255) == 0. A tripped limit surfaces in KjResult.error as the engine's "While executing ... Error: <msg>" wrapper text, so match it with find(), not equality. The CMake source ph_kjinja now includes kjinja_rt.cpp.


### Done differently from the plan

- Step 0 (merge the engine) was already satisfied, as the task text says; nothing done.
- The plan lists the test additions to check.h, test_main.cpp and CMakeLists.txt; test_kjinja_rt.cpp is added to both ph_tests and ph_tests_fixed. test_kjinja_rt() is called from test_main.cpp right after test_kjinja().
- limits_depth in the test also checks that depth returns to 0 after a render (l10.depth == 0 and l20.depth == 0), one more check than the plan lists.
- VENDORED.md: the three new rows (runtime.h, runtime.cpp, kjinja_rt.*) went at the end of the existing Local changes table.


### What later tasks must take into account (reviewer)

- Task 14 and later: a step or depth limit is measured in statement::execute wrapper calls, not template nesting. A macro recursion level costs about 2 depth units, and each if or for body adds more. Calibrate max_depth and max_steps from measurement as Task 14 plans, not from guesses at nesting.
- Later tasks should treat KjLimits::tripped as the authority for why a render stopped. The error text is the engine's 'While executing ...' wrapper around the message, so it needs find() and not equality.
- kj_render(const KjTemplate&, ...) takes the globals as a jinja::value, as the string overload does. A KjLimits object can be reused or shared across renders, and its steps and max_depth_seen accumulate. Callers that want per-render counts must reset it or use a fresh object.


### Open concerns

- No engine rendering differences from Jinja2 were found, so there is nothing to report there.
- The step counter increments at the top of the wrapper, inside the try block. A limit error is therefore wrapped by the wrapper's own source-position message, and each enclosing statement re-throws it through the rethrown_exception path. Callers that need the cause should rely on KjLimits::tripped rather than parse the text.
- The ratos_diff numbers are the 936 cases and 0 mismatches; the macro count printed there (193 with cases) matches the 193 templates the task text mentions.


## Task 12: kjinja deep copy and Python repr (engine addition 2)

Status: DONE; review passed: True. Commits: 08b99ea kjinja: deep copy and repr entry points.


### Interfaces as built

kjinja_rt.h additions: jinja::value kj_deepcopy(const jinja::value& v); std::string kj_repr(const jinja::value& v); (wraps jinja::value_to_string_repr). kj_deepcopy copies ARRAY and TUPLE (tuple stays tuple) recursively, copies objects whose dynamic type is exactly jinja::value_object_t recursively (keys copied too, order and has_builtins kept), and shares everything else: scalars, functions, null (stays null) and any subclass of value_object_t (so the later lazy printer/status views are shared, not copied). Tuples are built with jinja::mk_val<jinja::value_tuple>(std::vector<jinja::value>); there is no kj_tuple helper in kjinja.h (the test file has a local one). Tests: repr_matches_python, deepcopy_independent, deepcopy_keeps_key_order_and_kinds in test_kjinja_rt.cpp, called from test_kjinja_rt().


### Done differently from the plan

- kj_deepcopy shares (does not copy) objects that are subclasses of value_object_t, a choice the plan did not state; the plan's 'objects are copied recursively' applies to plain objects. Later tasks that need a snapshot of a lazy view (Task 13, C4 whole-object snapshot at first access) must do it themselves.
- The expected repr literals were checked against CPython 3.12 on the laptop before writing the tests, as the plan says; the tab case is the string with a real tab and expects 'tab\there' (backslash t).
- Step 2 was run with the implementation temporarily reverted to confirm the failing build, then restored.


### What later tasks must take into account (reviewer)

- Task 13 and any later task needing a snapshot of a lazy view (C4 whole-object snapshot) must build it themselves: kj_deepcopy returns the same shared view for any value_object_t subclass.
- kj_deepcopy has no cycle protection. Later tasks that deep-copy template-built data (SET_GCODE_VARIABLE values, delayed_gcode state) should know this.
- There is no kj_tuple helper in kjinja.h. Tuples are built with jinja::mk_val<jinja::value_tuple>(std::vector<jinja::value>); Task 14's json_bridge.h and Task 15 must use that.
- Task 12 created no docs/dev/macro-runtime-measurements.md because no engine repr gaps were found. Task 14 must create it, including the 'Engine gaps found' heading.


### Open concerns

- No engine rendering or repr differences from Python were found, so nothing was added to docs/dev/macro-runtime-measurements.md.


## Task 13: The lazy printer object and the status registry

Status: DONE; review passed: True. Commits: 36e6f21 gcode_rt: status registry and lazy printer object.


### Interfaces as built

Header host/include/ph/gcode_rt/status.h, namespace ph::gc, includes only <kjinja/kjinja.h>. Names as the plan: using StatusBuilder = std::function<jinja::value(double)>; using PrefixBuilder = std::function<jinja::value(const std::string&, double)>; class StatusRegistry { void add(const std::string&, StatusBuilder); void add_prefix(const std::string&, PrefixBuilder); jinja::value get(const std::string&, double) const; }; jinja::value make_printer_object(const StatusRegistry&, std::function<double()> now). Details beyond the plan: add() of an existing name replaces it. get() tries the exact name, then each matching prefix in order, and an empty return from an exact or prefix builder falls through to the next. PrinterObject is private to status.cpp (anonymous namespace). It overrides find, has_key, both at(const value&) overloads and as_ordered_object (which throws, so iteration, |list and the like fail). It has_builtins=false and caches per stripped name in a std::map. The registry is held by reference, so it must outlive the render. Misses are not cached, so a prefix builder is called again for each miss. Key text is value_to_py_str(key) stripped of ASCII whitespace and \x1c-\x1f. Templates in this engine use Klipper single-brace syntax ({expr}, {% %}), as the plan writes them.


### Done differently from the plan

- Step 2 (see the failing build first) was not run as a clean failing build. My first test run used {{ }} delimiters by mistake, which failed to parse, and the reference was already compiled against the new header. So I did not see the planned 'status.h missing' build failure. I fixed the braces and ran again to see the tests pass.
- now() is called lazily at the first lookup of ANY name, including a missing one, as the plan says. Python only sets eventtime after it finds an object with get_status, so a template that touches only missing objects advances our clock once where Python's would not. Nothing observable besides a counting clock.
- Added one check beyond the plan, in printer_iteration_unsupported_and_attribute_quirk_documented: {printer.items is defined} renders True here (the engine returns a bound dict method) and False in Python. Python's GetStatusWrapper has no such attribute and Jinja2 falls back to the failed item lookup. Documented in status.h and in the test.
- Added a mutation check to printer_cache_and_eventtime: {% set _ = printer.toolhead.position.update({'x': 9}) %} then reading x gives 9 with one builder call. This shows the cached tree is the one the template mutates; checked against Python.
- No runtime.cpp or other engine patch was needed: member access, `in` and `is defined` all go through the virtual find and has_key. VENDORED.md is not touched.


### What later tasks must take into account (reviewer)

- Task 16 and later: a prefix builder for `gcode_macro X` (C4, whole-object snapshot at first access) must take its own snapshot. kj_deepcopy shares PrinterObject and other value_object_t subclasses, and PrinterObject caches the tree per render, so the prefix builder must return a fresh, independent tree on each call.
- Task 16 and later: StatusRegistry::get tries the exact name, then each matching prefix in order, and an empty return falls through. Misses are not cached, so a prefix builder is called again for every miss in a render. Keep prefix builders cheap and side-effect free.
- Task 16 and later: iterating `printer` (`{% for n in printer %}`, `|list`) raises a render error by design. Do not add census-derived tests that iterate it.
- If the engine engineer fixes dict_method to respect has_builtins, flip the `printer.items is defined` CHECK in test_status.cpp to False. Until then, printer objects named like dict methods (get, items, keys, values, pop, update) would read as bound methods. Klipper has no such object.


### Open concerns

- Engine difference from Jinja2, which I did not fix: the static member path (`obj.name`) calls py_get_attr first, so any object with has_builtins=false still answers dict method names (get, items, keys, values, pop, update, ...) with a bound method. Python's GetStatusWrapper answers Undefined for these. Minimal template: `{printer.items is defined}` gives Jinja2 'False' and the engine 'True'. It only matters if a template reads a printer object named like a dict method, and Klipper has none. A fix would be to make dict_method respect has_builtins. That edit belongs to the engine engineer.
- Documented deviation: printer.cache, printer.eventtime and printer.printer are Undefined here; in Python printer.cache is defined.
- strip() handles only ASCII whitespace and \x1c-\x1f, not Unicode spaces such as U+00A0. Python's str.strip removes those too. No status object name in Klipper or RatOS contains one.
- kj_deepcopy shares PrinterObject, as Task 12 documented. A later task that snapshots `printer["gcode_macro X"]` (C4, whole-object snapshot at first access) must do it itself in the prefix builder or in the macro view.


## Task 14: JSON bridge and the measurements the design asks for

Status: DONE_WITH_CONCERNS; review passed: True. Commits: 693100d gcode_rt: JSON bridge; measurements of template size, render time, limits and stack.


### Interfaces as built

json_bridge.h (host/test/gcode_rt/, header-only, global namespace, includes <kjinja/kjinja.h>, <kjinja/kjinja_rt.h>, <nlohmann/json.hpp>):
- `jinja::value json_to_value(const nlohmann::ordered_json&)` as planned. A `{"__tuple__": [...]}` object becomes a value_tuple, any other object becomes a dict with key order kept, an integer is an int, a float stays a float.
- `nlohmann::ordered_json value_to_json(const jinja::value&)` as planned. A tuple is written tagged, a non-string key becomes kj_repr(key), none and undefined become null.
- DIFFERENCE FROM THE PLAN: call it as `::value_to_json(v)`. The engine has jinja::value_to_json (value.h:173) with default arguments, so an unqualified call with a jinja::value argument is ambiguous through ADL.
- Tests that use it must have `third_party` as an include dir. gcode_rt_tests already has it as a SYSTEM include dir.

alloc_count.h (host/tools/): `size_t ac_live(); size_t ac_peak(); void ac_reset_peak();`. alloc_count.cpp replaces the global operator new/delete (plain, array, nothrow, sized) with a 16-byte size header. It counts requested bytes only. It is linked into kj_measure only. The plan also names gcode_rt_diff, which does not exist yet, so Task 19 links it there.

kj_measure (CMake target, PC tool, not in ctest):
- `kj_measure <golden-dir> parse-size | render-time [--macro NAME] [--ctx ready] [--runs 200] | limits | stack`. The CMake target has include dirs `tools` and `test/gcode_rt`, and `third_party` as SYSTEM.
- Its helpers are in an anonymous namespace: Golden/load_golden, make_globals(golden, case, Counter&) (the same globals as ratos_diff's render_case, with the printer converted once per context), pick_case, scan_limits.

CMake and test registration: gcode_rt_tests gets test/gcode_rt/test_json_bridge.cpp. tests.h declares `void test_json_bridge_roundtrip();` and main.cpp lists "json_bridge_roundtrip" (7 CHECKs).

Numbers for Task 16, from docs/dev/macro-runtime-measurements.md: kRenderMaxSteps = 13820 (20 x 691); kRenderMaxDepth = 64 (max(64, 3 x 11)).


### Done differently from the plan

- The plan's Interfaces block names `value_to_json`, but an unqualified call is ambiguous with the engine's jinja::value_to_json. I kept the plan's name, defined the function in the global namespace and made every call site use `::value_to_json`, with a comment in the header. Task 15 and later tasks must call `::value_to_json(...)`. Renaming would have broken the plan's interface for later tasks.
- Stack mode uses pthread_attr_setstack on an mmap'd region with a PROT_NONE guard page, painted for a high-water mark, instead of pthread_attr_setstacksize. Reason: setstacksize has no guard control and no high-water mark, and glibc and musl put the thread control block and TLS on the thread stack. My first attempt used makecontext/swapcontext; the cluster is musl and has no ucontext, so I replaced it. Sizes tried are 4, 6, 8, 12, 16, 24, 32, 48, 64, 128 KB (the plan's list plus 4, 6 and 128). The bytes per nested if level are reported from the high-water marks, with the plan's formula over the smallest passing sizes as a coarse extra row. Every stack figure includes the thread control block and TLS at the top of the stack.
- Step 5's 'peak' for parse-size is defined as two numbers: the peak transient above baseline while compiling one template (max over templates) and the peak while loading all 193 with ASTs kept. The plan does not define 'peak'. 'Retained' subtracts the heap cost of copying the source and name strings, as the plan says.
- The stack table also shows the render-only and compile+render columns separately. The plan asks for one smallest-passing-size per subject. I measured compile inside the small stack as well because it turned out to be the larger need. For the deepest real template the render alone needs 12 KB and compile plus render needs 24 KB.
- The doc says 'commit' as the Task 13 tree 36e6f21 plus the Task 14 commit, because a commit's own hash cannot be written into a file in that commit.
- render-time shares the already converted printer object between runs and builds the other globals per run. Converting the 900 KB printer JSON per run would measure the JSON bridge and not the render. The firmware uses the lazy printer object, so this is the realistic choice. The doc states it.


### What later tasks must take into account (reviewer)

- Tasks 15 to 20: call the bridge as ::value_to_json(v). An unqualified call with a jinja::value argument is ambiguous with jinja::value_to_json. Tests that use json_bridge.h need `third_party` as an include dir.
- Task 16: limits.h must hold kRenderMaxSteps = 13820, kRenderMaxDepth = 64 and kRenderMaxOutput = 262144, citing docs/dev/macro-runtime-measurements.md. Depth counts statement::execute wrappers and one macro recursion level costs about 2 units. Recheck the 64 margin on real nested macro chains in Tasks 16 and 20.
- Task 19: link tools/alloc_count.cpp into gcode_rt_diff. It is currently linked into kj_measure only and must never go into a test executable.
- Firmware phase: compile plus render needs 24 KB for real templates and 128 KB for a 64-deep nested if, and the parser guard JINJA_RECURSIVE_LIMIT is 128. Templates must be compiled at load on a larger stack, and START_PRINT's render needs 16 KB, so a doubled Xtensa estimate of 32 KB leaves no slack on the 32 KB render task.


### Open concerns

- STACK RESULT, for the firmware phase: the deepest real template's render needs 12 KB, which meets the 'at most 12 KB' criterion with no slack. START_PRINT's render needs 16 KB (14.4 KB high-water), more than the template with the maximum wrapper depth, because stack depends on expression shapes and not only on wrapper depth. Compile plus render needs 24 KB for the real templates and 128 KB for a synthetic 64-deep nested if (about 1,184 B per nesting level). With a doubling for Xtensa, compile on the 32 KB render task would not fit. Templates must be compiled at load on a larger stack. The parser guard JINJA_RECURSIVE_LIMIT is 128, which at that rate does not protect a small stack. Recorded in the doc; the decision is the firmware phase's.
- kRenderMaxDepth = 64 comes from the planned formula max(64, 3 x 11). A macro-recursion level costs about 2 wrapper depth units (Task 11 reviewer note), and the limits measurement is per template, not a whole nested macro chain. Task 16 and Task 20 should check the margin on real chains.
- The limits pass counts the 129 golden cases that end in an error up to their error. Their steps are lower bounds, but none of them holds the maximum.
- Hand-case choice: render-time picks the case id containing '|hand:slicer-full', which exists for START_PRINT in the ready context. For other --macro values it falls back to the first hand case that renders ok, then the first ok case.
- The plan says 'x86-64, musl' and that is what the cluster really is (Alpine g++ 15.2.0, musl). The jogelab login node is Debian glibc and is not used for builds. Compile-time and memory figures may differ on other libcs.
- No engine difference from Jinja2 was found while writing the JSON bridge or the measurements, so the 'Engine gaps found' section says None. The engine-side conflict was only the name clash of value_to_json described above, which is in my code's naming and not an engine bug.


## Task 15: The Python literal parser

Status: DONE; review passed: True. Commits: bf167b5 gcode_rt: Python literal parser with differential vectors and fuzz.


### Interfaces as built

Header host/include/ph/gcode_rt/py_literal.h, namespace ph::gc, includes <kjinja/kjinja.h>, <string>, <string_view>.
- `struct LiteralResult { bool ok = false; jinja::value value; std::string error; };`
- `LiteralResult py_literal_eval(std::string_view text);`
- `struct PyLiteralDeviation { const char* text; const char* why; };` and `inline const PyLiteralDeviation py_literal_deviations[]`, with 5 entries (the plan said only "a constant list").

Behaviour beyond the plan text that Task 16 should know:
- A tuple is a jinja::value_tuple. `(1)` is the int, `1,2` and `1,` are tuples.
- A dict is a plain jinja::value_object. Keys are deduplicated by Python equality before insert, so the engine's hasher never decides equality.
- `value->kind` is INTEGER, REAL, STRING, BOOLEAN, NONE, ARRAY, TUPLE or OBJECT.
- `error` is non-empty whenever ok is false, and it is never Python's text.
- A sign applies only to a plain number constant. `-(5)` is accepted. `-(+5)`, `--1`, `-True` and `-(5,)` are rejected, as in CPython.
- `-9223372036854775808` and `-(9223372036854775808)` are accepted. A bare 9223372036854775808 is rejected.

Test names registered in main.cpp: py_literal_accept_reject_vectors, py_literal_documented_deviations, py_literal_fuzz_20000, py_literal_tuple_survives.

Vector files (in the vectors.sha256 manifest, committed): vectors/py_literal.json (95 accept, 138 reject, 5 deviation) and vectors/fuzz/py_literal_fuzz.jsonl (20,000 lines, 1,235 of them accepted by Python, 1.05 MB).

gen_vectors.py has a new `lit_ref(text)` helper. It also asserts that every hand-written repr, reject and deviation vector agrees with CPython.


### Done differently from the plan

- Step 3 (see the build fail first): I wrote the header and parser before the first run. I then removed py_literal.cpp from CMakeLists.txt temporarily and ran the test target, which gave a link failure (undefined reference to ph::gc::py_literal_eval). I restored CMakeLists.txt and ran again to see it pass.
- tests.h and main.cpp also changed, as in earlier tasks. host/CMakeLists.txt gets py_literal.cpp in ph_gcode_rt and test_py_literal.cpp in gcode_rt_tests.
- The plan lists two documented deviations (ints outside int64, \N{...} escapes). I documented five. The three added:
- - A lone-surrogate escape such as '\ud800'. Python accepts it, but it cannot be written as UTF-8 in a std::string, so it is rejected.
- - Bracket nesting deeper than 100 levels. This is the plan's own guard of 100, and CPython allows about 200. One hundred levels are accepted and 101 are rejected.
- - -9223372036854775808 is accepted, because CPython accepts it. Only the bare positive 2^63 and beyond are rejected.
- Dict key rule: a tuple, list or dict key is rejected. A list or dict key raises TypeError in Python, and a tuple key makes json.dumps raise TypeError.
- I added 70 or so hand vectors beyond the plan's list. They cover newlines, comments, backslash continuation, indentation, form feed, string escapes and prefixes, radix and underscore numbers, bool/int/float key equality and the int64 edges. The plan's own vectors are all included. Every hand repr is asserted against CPython by the generator.
- The plan's fuzz piece list has `' '` between `False` and `0x1f`, which is ambiguous. I included both a bare space piece and the quoted `' '` piece.
- One of my own hand reprs was wrong ('((1,))' is '(1,)' in Python). The generator's assertion caught it and I fixed the vector.
- Whitespace follows CPython 3.12 in these cases:
- - An indented content line is an error, including `\n 5` and `\f 5`.
- - A trailing line of only blanks with no newline is an error, as in `(1)\n  `.
- - A backslash-newline directly at EOF is an error, but `1\\\n ` is accepted.
- - `\r\n` and `\r` are translated to `\n` first, and a NUL byte is rejected.


### What later tasks must take into account (reviewer)

- Task 16: call py_literal_eval(text) and check ok. The result has value, whose kind is INTEGER, REAL, STRING, BOOLEAN, NONE, ARRAY, TUPLE or OBJECT. A tuple is a value_tuple and a dict is a plain value_object with Python-equality-deduplicated keys. error is non-empty whenever ok is false. error is never Python's text, so tests must compare the Option 'variable_x' ... 'is not a valid literal: ' message and the SET_GCODE_VARIABLE 'Unable to parse' message only up to the colon and space before the reason (C8).
- Task 16: values from py_literal_eval are fresh trees. kj_deepcopy copies tuples, arrays and plain dicts but shares value_object_t subclasses. The parser returns plain objects, so deep-copying them for defaults is safe.
- Task 16: ints outside int64 are rejected here and accepted by Python. Strings that use \N{...} or lone-surrogate escapes are also rejected here. Bracket nesting deeper than 100 is rejected. A macro-variable test that uses such a value would hit these deviations. Keep them out of scenario vectors, or add them to the deviation list.
- Task 16: the new test names (py_literal_*) are registered in main.cpp. Continue the same tests.h and main.cpp pattern, and keep calling the JSON bridge as ::value_to_json.


### Open concerns

- Beyond the committed fuzz I ran two one-off extended differentials on the cluster, 20,000 lines each, with extra pieces. They added newline, backslash-newline, comment, form feed, tab, signs, escapes, 0b/0o, 1j, a lone dot, `_`, `01`, `r'`, `u'`, a stray backslash and so on. The second run agreed on all 20,000 lines (1,073 accepted). The first disagreed only on the intended int64 deviation, from the big-int pieces I had added. These files were not committed and the committed fuzz file was restored byte for byte (`gen_vectors.py --check` ok). Only the plan's piece set is covered by the committed fuzz.
- Not compared: invalid UTF-8 in string literals (Python input is str, here bytes pass through) and non-printable non-ASCII characters in repr output. No vector uses them. Engine repr of such characters was not tested here.
- No engine rendering or repr differences from Jinja2 or Python were found, so nothing is added to the measurements doc. The engine's repr matched CPython for every accepted vector and fuzz line, including inf, -0.0, tuples, bool and None keys, and non-ASCII strings.
- Strings are stored as raw UTF-8 bytes. A lone-surrogate escape is therefore the only way a Python str cannot be represented, and it is documented as a deviation.
- Rendered a macro template that uses tuples (colours) via this parser only in the unit test (`(0.0, 1.0, 1.0)`). Task 16 wires it into variables and SET_GCODE_VARIABLE, and its tests should cover that.


## Task 16: The macro store: loading, variables, rename_existing, the template context, SET_GCODE_VARIABLE

Status: DONE_WITH_CONCERNS; review passed: True. Commits: 4a017a2 gcode_rt: macro store with variables, rename_existing, template context, SET_GCODE_VARIABLE.


### Interfaces as built

limits.h (ph::gc): kRenderMaxSteps = 13820 (uint64_t), kRenderMaxDepth = 64 (int), kRenderMaxOutput = 262144 (size_t), with a comment citing the measurements doc.

macro.h (ph::gc), as the plan with these additions:
- MacroSpec and DelayedSpec are as the plan.
- MacroState is the plan's fields plus `std::string name` (second word of the section as written) and `last_reprs` (kj_repr per variable at the last snapshot, used for `vars` events).
- TemplateCache::get(name, source) is as the plan; failures are not cached.
- MacroStore(GCodeRuntime&, StatusRegistry&, TemplateCache* = nullptr) installs `status.add_prefix("gcode_macro ", ...)`. Its builder returns a plain value_object of a kj_deepcopy of every variable, built fresh per call.
- MacroStore methods: load_macro, apply_overrides, find (const and non-const), variable_reprs, plus new `std::vector<std::string> sections() const` (load order) and `default_reprs(section) const` (kj_repr of `defaults`).
- apply_overrides adds a variable that does not exist, throws std::runtime_error for an unknown section or a bad literal, and re-snapshots defaults and last_reprs.
- The handler of a macro command returns Step::push(text, {on_pop}). on_pop clears in_script and emits Observer::macro(alias, false). Every failure path emits the exit event itself, after in_script is cleared.
- Errors: a template's own action_raise_error gives CommandError("Error evaluating '<section>:gcode': gcode.CommandError: <msg>\n"). Anything else gives "...: kjinja.RenderError: <engine text with newlines turned into spaces>". An output over kRenderMaxOutput gives "...kjinja.RenderError: output limit exceeded (more than 262144 characters)".

Test kit:
- scenario.h gains `std::vector<MacroSpec> macro_specs(const json& macros_raw)`, `struct ConfigCaseResult {stage, error}` and `ConfigCaseResult run_config_case(const json& macros_raw)` (loads the macros into `bare` and connects; stage is "load", "connect" or empty).
- Harness gains `MacroStore* macros()`.
- ScenarioRun gains `in_script_after` (sections) and `vars_after` (section -> kj_repr per variable).
- check_scenario also fails if a macro is still in_script afterwards.
- RecordingHost::remote_method emits {"e":"remote","method","kwargs"} through ::value_to_json.
- Harness builds a world with a cfg from `expected/<world>.macros_raw.json`. Order: recorders (rename targets dropped), MacroStore, a ctx status provider added with add_prefix(""), load_macro per section, overrides, connect, ready. The ctx provider serves state_.status via json_to_value and excludes `gcode`, `gcode_macro` and `gcode_macro *`.
- final.vars is sorted by section, then by variable, listing only variables that differ from default_reprs. final.idle.in_script lists the sorted sections still in_script.
- Jobs of kind advance and fire still throw; a `delayed` entry in a cfg throws "needs Task 17".

Oracle (runtime_oracle.py):
- `--synthetic --update` also writes expected/<world>.macros_raw.json for each world with a cfg and expected/config_errors.json.
- The manifest scenarios.sha256 now also lists those .json files.
- New functions: macros_raw_dict, macros_raw_text, run_config_case, generate_artifacts.
- World() takes cfg_path and stage_out.
- ctx_patch and overrides were already supported.

Scenario files (all committed, written for this project): worlds basic and rename (worlds/*.cfg), 22 new scenarios, config_errors.json (8 cases), expected/config_errors.json, expected/{basic,rename}.macros_raw.json. A macros_raw.json of a synthetic world is committed, not gitignored.

Python-side assertion functions added in runtime_oracle.py: assert_nested_render_fail, assert_basic_prim_fail, assert_recursion, assert_stop_mid_render, assert_snapshot, assert_mutate_fail, assert_rename_chain, assert_effects_to_render, assert_view_mutation, assert_ctx_patch, assert_set_var, assert_config_errors.


### Done differently from the plan

- The plan says `--synthetic` writes macros_raw.json at a gitignored path, while its Files list names `scenarios/expected/{basic,rename}.macros_raw.json` as committed. I committed them: the cfg text is ours, and a clean checkout must be green without ref/.
- The plan's rename.cfg prints `P_A ONE`. P_A is an extended command, so a token without `=` is `Malformed command`. I wrote `P_A WHO=ONE` and `P_B WHO=TWO`. The rename_chain cmd order is still P_B, P_A, CHAIN_CMD_ONE.
- The C++ side has no config loader, so each config-error case in expected/config_errors.json carries an extra `raw` field with the macros_raw structure of its cfg, which run_config_case loads. The plan listed only {id, stage, error}.
- The three error texts with Python-specific reasons (both literal cases and the template case) are stored cut after ': '. The reason holds an object address or a parser message, so the full text would make the golden non-deterministic. The C++ test compares those up to the cut and requires some reason after it. Decision 6d is honoured.
- The engine's multi-line error text is joined into one line with spaces in 'kjinja.RenderError: ...'. Otherwise respond_error adds an info block that the Python golden, whose message is one line, does not have, and the event count differs. The text after the prefix is still compared only up to the prefix, as in Decision 6a.
- The tests are in test_macro.cpp. I added a 'Bare' fixture, so macro_limits_are_errors and macro_variables_defaults_and_repr build their own specs without the oracle.
- I added the sections() and default_reprs() accessors, extra MacroState fields and extra ScenarioRun fields, as listed in interfaces_as_built.
- The ctx status provider excludes the names gcode, gcode_macro and 'gcode_macro *'. Python's printer.objects['gcode'] has a get_status of its own that is not modelled. No scenario reads printer.gcode. The Python world also serves a ctx key named 'gcode_macro X' when no such macro section exists. The C++ side never does. Neither case occurs in ctx_small.json.


### What later tasks must take into account (reviewer)

- Task 17: MacroStore::load_delayed, the timer start function and scenario.cpp need Harness support for a cfg `delayed` entry; it currently throws 'needs Task 17'. Jobs of kind advance and fire still throw. The cfg-world path already works through expected/<world>.macros_raw.json, which --synthetic --update writes and which is committed for synthetic worlds. Add expected/delayed.macros_raw.json the same way, and keep the macros_raw.json and scenarios.sha256 manifest entries in step.
- Task 17 and later: new scenarios must be named basic_* or rename_* to be picked up by macro_scenarios_match_oracle. Any other prefix needs its own test, as the timer_* ids will have in test_timers.cpp.
- Task 17: capture MacroStore* or MacroState* by pointer, not by value, as Task 16 does. MacroState lives in a std::deque, so addresses stay stable.
- Task 18: the ratos world has to build a MacroStore with a TemplateCache, the ctx status provider (add_prefix with an empty prefix that excludes gcode, gcode_macro and 'gcode_macro *'), and the recorders-then-store order the Harness uses. It must also use the rename targets of the real config for recorder_names. Run_config_case and ConfigCaseResult exist for config-error cases.
- Task 18 and Task 20: the engine's multi-line error text is joined into one line after the 'kjinja.RenderError: ' prefix, and comparisons cut at that prefix. Any ratos golden that contains a Python-side render error must be compared up to the prefix too.
- Task 19: MacroStore takes an optional TemplateCache*. gcode_rt_diff should pass one shared cache for the whole run so each of the 193 templates compiles once.
- Task 20: recheck kRenderMaxDepth = 64 on the deepest real macro chains, and consider the step limit per top-level call. Each macro call gets a fresh KjLimits, so the limit is per render, not per chain.


### Open concerns

- RatOS _TRY is not modelled. The plan decided recorders drive effects.json on both sides, so this is for a later phase.
- Depth margin: kRenderMaxDepth = 64 was not rechecked on real nested macro chains. The tests only reach nesting of 3 to 4 macros. A macro recursion level costs about 2 depth units, so the first margin check is for Task 20.
- The macro_limits_are_errors test shows the step limit and the output limit become one-line CommandErrors, leave in_script false, and the next call works. It uses `{% for i in range(10000000) %}` and `{'x' * 300000}`, which the engine handles.
- No engine difference from Jinja2 was found in this task. `cache.__setitem__`, `printer["gcode_macro X"].count`, `.d.__setitem__`, kwargs to action_call_remote_method and `params.X|default('none')` all matched the oracle.
- Handlers capture MacroStore* and MacroState* (states are held in a std::deque, so addresses are stable). The store must outlive the runtime's registered commands and any running frames; Harness declares it after rt_ for that reason.
- A failing render's kjinja text carries the engine's source excerpt, which includes an arrow character and the engine's own newline marker. It is only compared up to the prefix.


## Task 17: delayed_gcode templates and the virtual-time timer model

Status: DONE_WITH_CONCERNS; review passed: True. Commits: 1a82ce3 gcode_rt: delayed_gcode templates and a virtual-time timer model.


### Interfaces as built

TimerList (runtime.h, ph::gc, reached through GCodeRuntime::timers()).
- Aliases `Finished = std::function<void(double next_wake)>` and `Start = std::function<void(double eventtime, Finished finished)>`.
- Constructor `explicit TimerList(std::function<bool()> runner_busy)`. GCodeRuntime builds it with `[this]{ return runner_.busy(); }`, and `timers_` is declared right after `runner_`.
- Plan methods: `int add(const std::string& name, Start, double waketime)` (handles are 0, 1, ... in registration order), `void update(int, double)`, `double waketime(int) const`, `bool start_due(double limit)`, `bool fire(int handle, double eventtime)`, `bool any_running() const`.
- start_due starts the earliest idle timer with waketime <= limit and < kNever, ties by registration order, with eventtime equal to its waketime. It returns false if the runner is busy, if any timer is running, or if nothing is due.
- Not in the plan: `int find(const std::string& name) const` (-1 if absent) and `std::optional<double> next_due(double limit) const`. next_due gives the wake time of the timer start_due would start and ignores runner busy. The driver uses it to set the clock before the start.
- fire(handle, eventtime) starts an idle timer whatever its wake time. It returns false for an unknown or running handle and does not check runner busy.
- A second call of Finished is ignored. update() on a running timer is overwritten by Finished's next wake.

host.h: `Observer::job(const std::string& kind, bool ok, const std::string& error)` is new (default no-op). It reports a script that the runtime itself submitted (a timer's run_script).

macro.h:
- `struct DelayedState { section; name; KjTemplate tpl; double duration; bool inside_timer, repeat; int handle = -1; }`.
- `void MacroStore::load_delayed(const DelayedSpec&)` (throws ConfigError) and `const DelayedState* find_delayed(const std::string& section) const`.
- Private: `timer_event` and `update_delayed`.
- DelayedSpec is as the plan, and its "used by Task 17" comment is gone.
- load_delayed order: section words, template compile, `initial_duration < 0` check, ready handler, then `register_mux_command("UPDATE_DELAYED_GCODE", "ID", name, ..., "Update the duration of a delayed_gcode")`.
- At ready: `waketime = duration != 0 ? host.now() + duration : kNever`, `timers.add(section, ...)`, then `Observer::timer("register", section, waketime, "")`.

macro.cpp: the render context and the error text moved into anonymous-namespace helpers shared by macros and timers. They are `add_template_context(value_object_t&, GCodeRuntime&, StatusRegistry&, flags)`, `eval_error(section, flags, engine_error)` and `render_limited(tpl, globals)`. Macro behaviour is unchanged.

Timer behaviour:
- timer_event renders with ONLY printer and the action_* natives, under the same limits as a macro.
- A render failure reports `Observer::timer("fired", section, next, "Error evaluating '<section>:gcode': <text>")` and nothing is echoed. Otherwise it calls `submit_script(text, done)`.
- done calls `obs->job("script", ok, error)` and then reports `fired`.
- next is `repeat ? eventtime + duration : kNever`, with the duration as it is after the run. inside_timer and repeat are cleared. Then Finished(next) is called.
- UPDATE_DELAYED_GCODE does `duration = get_float("DURATION", 0.0)`. Inside the timer it sets `repeat = duration != 0`. Outside it calls `timers.update(handle, ...)` and `Observer::timer("update", section, waketime, "")`.

Test kit:
- scenario.h gains `std::vector<DelayedSpec> delayed_specs(const json& macros_raw)`.
- Harness gains `static bool is_timer_job(const json&)`, `void advance_timers(double to)` and `void fire_timer(const std::string& section)`. `submit_job` now accepts {"kind":"advance","to"} and {"kind":"fire","timer":"<full section name>"}. These run synchronously and throw if the runner is busy.
- run_scenario lets the runner go idle before a timer job.
- `Harness::tick()` NO LONGER advances `host_->clock`. It feeds the runner a private `tick_time_`, so chaos never changes the clock. The clock now moves only through advance_timers: to each timer's waketime while it runs, then max(original, to).
- RecordingHost::job emits {"e":"job","kind","ok","error"}.
- Scenario ids are timer_once, timer_repeat, timer_slide, timer_bad, timer_between_jobs, timer_fire and timer_update_errors, in world `delayed`.
- Goldens: expected/timer_*.jsonl and expected/delayed.macros_raw.json (committed), plus worlds/delayed.cfg. `to` in an advance job is an absolute time (start + n).
- Python: assert_timers plus 7 per-scenario assertion functions registered in ASSERTIONS.
- Tests, in test_timers.cpp and registered in main.cpp and tests.h: timer_scenarios_match_oracle, timer_render_has_no_params_or_variables, timer_update_inside_uses_duration_after_run, timer_never_interrupts_running_job, timer_update_outside_rearms_and_disarm_stops, timer_update_errors, timer_list_ordering_and_states (the last is an extra, by hand).


### Done differently from the plan

- Observer gained a `job` hook (host.h) and RecordingHost implements it. The plan's interfaces do not list it. It is needed because the Python oracle's RtDispatch.run_script emits a `job` event for every run_script call, including a timer's, and nothing else in C++ could emit it. Later tasks that implement Observer (the real host) get a default no-op.
- TimerList gained `find(name)` and `next_due(limit)`, which the plan does not list. The driver needs find to look up the timer of a `fire` job by section name. It needs next_due to set the host clock to a timer's waketime BEFORE start_due runs the timer, because the timer's render and the UPDATE_DELAYED_GCODE inside it call host.now().
- Harness::tick() no longer adds 0.001 to RecordingHost::clock (it uses a separate tick_time_). The plan says 'chaos never changes the clock', and a ticking clock would make `now() + duration` differ between runs. I checked that nothing else read the ticking clock: test_macro's Bare fixture advances its own host clock, and no golden carries a clock value.
- run_scenario: before a timer job (advance or fire) is submitted, the runner must be idle. The plan's driver text does not say this. Without it, chaos submit delays could queue console jobs behind the synchronous timer job and reorder the stream against Python's strictly sequential jobs.
- Step 3 (see the failing build first) was not run as a separate red build. I wrote the implementation and the tests before the first cluster run, which was green. The 7 goldens are independent of the C++ and came from the real delayed_gcode.py.
- Step 1's `--synthetic --check` red run was done (8 failures, no goldens on disk) and then --update and --check ended `check: ok`, as the plan says.
- The plan's T_SLIDE and T_BAD lines were rewritten to be valid for extended commands. T_SLIDE prints `P_SLIDE V={count|default('novar')}`, because `P_SLIDE novar` is `Malformed command`. T_BAD prints `P_A X={params.X}`, because P_BAD is not a recorder in the world's list. The behaviour is unchanged: the render fails on the undefined `params`.
- `fired.at` is the NEXT wake time, not the fire time. assert_timers and the C++ tests therefore state fire times through `at`. T_REPEAT fires at +2, +4, +6, so its fired events have at = +4, +6, +8. T_SLIDE fires at +1, +4, +7, so its fired events have at = +4, +7, +10.
- ConfigError texts of load_delayed that Klipper's config reader would produce are approximated: a section with no name, and a negative initial_duration ('Option ... must have minimum of 0.0'). No scenario or config-error case covers them, because the config reader rejects them before C++ sees the cfg.


### What later tasks must take into account (reviewer)

- Task 18: the oracle World for the real config must register delayed_gcode timers the same way, and the `fire` job takes the full section name, for example 'delayed_gcode T_ONCE'. The `advance` job's `to` is an absolute time, not a delta.
- Task 18 and later: a `fired` event's `at` is the NEXT wake time, not the fire time. Streams that compare timer events must account for this.
- Task 19/20: Harness::tick() no longer advances RecordingHost::clock. The clock moves only through advance_timers and fire_timer. Any code that relied on a ticking clock must use its own time source.
- Task 19: any harness other than the Harness class (gcode_rt_diff) needs the same runner-idle precondition before a timer job, plus the advance/fire logic. Reuse Harness rather than copying it.
- Observer::job(kind, ok, error) is a new hook with a default no-op. Task 19's tool and the real host that implement Observer get the no-op by default. The comparison stream expects a `job` event from a timer's run_script, which only RecordingHost emits.
- Timers fire only between jobs in this model. The Task 19 scoreboard's 'What the numbers do not say' section must keep the note that firing while a job is parked mid-wait is not modelled.


### Open concerns

- Every scenario of the world `delayed` runs the self-re-arming T_SLIDE (period 3, plus T_BAD once at +1). timer_once advances to start+100, so its stream has about 34 fires of T_SLIDE and the golden is longer than the others. This is deterministic and under 100 KB, but a reader should know it is expected.
- Python's reactor passes the fire-time clock to a timer callback (N2/C9). Here a timer is started exactly at its waketime, so a late timer, which Klipper would drift, is not modelled. The virtual clock agrees with Klipper only when timers are not late. This was already recorded as a remark and I did not change it.
- A timer script that waits (Wait::Until or similar) is not exercised: the scenarios only use plain commands. advance_timers and fire_timer loop with a 2,000,000-tick guard if a wait never resolves.
- update() of a timer while it is running is overwritten by its Finished next wake. This matches Python only because UPDATE_DELAYED_GCODE for a timer's own id inside the timer only sets `repeat`. An update of another running timer is unreachable in the one-at-a-time model.
- load_delayed pops the failed section from `delayed_` on error but load_macro does not remove its state on a ConfigError. That is existing behaviour, left alone.
- No kjinja engine differences from Jinja2 were found: the failing `{params.X}` render fails in both, and the C++ text is compared only up to the `Error evaluating '<name>': ` prefix (Decision 6a). Nothing was written to measurements or VENDORED.md, and no kjinja file was touched.
- docs/dev/macro-runtime-as-built.md was not edited. It still ends at Task 10 and the orchestrator is collecting reports for Tasks 11 to 17.


## Task 18: The RatOS world and the goldens for all 193 templates (Python side)

Status: DONE_WITH_CONCERNS; review passed: True. Commits: 8bb19be ratos_oracle: RatOS world, fault and perturbation families, goldens for all 193 templates.


### Interfaces as built

Oracle (host/tools/ratos_oracle/runtime_oracle.py):
- CLI: `--ratos --generate|--check|--sensitivity`. `--list-unknown ratos` generates in memory and prints every command dispatched while ready that nothing registers. It is empty now.
- World.__init__ gained `shared=None`: a dict with 'fileconfig', 'ctxs' ({name: untagged printer tree}) and 'templates' (a compile cache by source text, installed by wrapping gm.env.from_string). World reads sc['ctx'] from shared['ctxs'] when shared is set.
- New names: RatosWorld(effects_base) with .run(sc, effects_base=None), .sections, .delayed_sections, .default_image, .raw, .info, .cases, .ctxs, .macros_json. Also ratos_generate(), ratos_macros_raw(), derive_overrides(rw, ctx), case_scenarios, perturb_scenarios, fault_scenarios, effects_off, check_ratos, ratos_sensitivity, do_ratos, write_ratos, jimage.
- Constants: RATOS_SPEC, N3_RENAME_BASES, N3_RENAME_TARGETS, FAULT_TARGETS, PERTURB_CTXS, PERTURB_SEEDS, POOL_VALUES, POOL_INTS, POOL_FACTORS, MAX_CHAIN_DEPTH = 16, RATOS_FILES.

Generated files in host/test/ratos/golden/:
- macros_raw.json: format of macros_raw_dict, whole set, config order, 188 macros + 5 delayed.
- scenarios.json: a JSON array with one scenario per line. Keys: id, world ('ratos'), family (case|fault|perturb), ctx (cold|ready|printing, which replaces world.ctx), ready, start (1000.0), ctx_patch ({'a/b/c': json}, leaf replacements applied BEFORE overrides are derived), overrides ({section: {var: repr text}}), injections, jobs.
- Ids: case = the cases.jsonl id (e.g. 'START_PRINT|ready|hand:slicer-full'); `fault:<macro>:<ctx>:<n>`; `perturb:<macro>:<ctx>:<seed>`.
- Jobs: {'kind':'console','text'} or {'kind':'fire','timer':'delayed_gcode NAME'}. A fire job is used for delayed cases.
- Injection: {'cmd':'*','nth':n,'message':'inject failed','kind':'command'}.
- streams.jsonl and streams_noeffects.jsonl: one line per scenario, {"id","events":[...]}, tuples tagged {"__tuple__":[...]}. The event vocabulary is the existing one, including `timer register` events for the 5 delayed timers at ready.
- ctx_patch values may be bool, int or float (including 0.0 and -0.0).
- Perturb PRNG: gen_vectors.XorShift32(20261126 + 7919*seed + 104729*k), k = index of (macro, ctx) in the sorted list of (macro key, ctx) pairs with ctx in ('printing','ready'). Draw order: parameters sorted by name (drop draw % 3; if kept, value draw % 8 from POOL_VALUES), then ctx leaves sorted by path (draw % 6; if 0, one more draw % 4 for an int or a float; a bool is flipped with no extra draw).
- A perturb line is the macro's allparams line with the same traditional-versus-KEY=value rule as cases, or the bare macro key.

effects.json:
- New top-level "why" ({name: sentence}). The C++ loader reads only version, constants and commands, so it ignores it.
- 12 rename bases added with empty ops: PAUSE, RESUME, CANCEL_PRINT, M84, TEMPERATURE_WAIT, SDCARD_PRINT_FILE, SKEW_PROFILE, SET_SKEW, SET_VELOCITY_LIMIT, BED_MESH_CALIBRATE, SET_GCODE_OFFSET, SCREWS_TILT_CALCULATE. The other 3 bases, M104, M109 and SET_HEATER_TEMPERATURE, were already in the table.
- Entries under the dispatched names of the renamed originals, which are not registered as recorders in the ratos world:
  - PAUSE_BASE sets pause_resume/is_paused to true.
  - RESUME_BASE sets pause_resume/is_paused to false.
  - CANCEL_PRINT_BASE sets pause_resume/is_paused to false and virtual_sdcard/is_active to false.
  - M84.1 sets toolhead/homed_axes to "".
  - SET_HEATER_TEMPERATURE_BASE is a copy of the SET_HEATER_TEMPERATURE ops.
  - TEMPERATURE_WAIT_BASE has a wait op of kind TempRange.
  - SDCARD_PRINT_FILE_BASE sets virtual_sdcard/file_path from FILENAME and virtual_sdcard/is_active to true.
  - SET_VELOCITY_LIMIT_BASE sets four toolhead keys from VELOCITY, ACCEL, SQUARE_CORNER_VELOCITY and MINIMUM_CRUISE_RATIO.
  - SET_GCODE_OFFSET_BASE sets gcode_move/homing_origin/x, y and z from X, Y and Z.
- One real op: SET_FAN_SPEED sets the path 'fan_generic {FAN}/speed' from SPEED.
- Recorders with empty ops: BED_MESH_CLEAR, BED_MESH_PROFILE, FORCE_MOVE, PID_CALIBRATE, SET_DUAL_CARRIAGE, SET_KINEMATIC_POSITION, TEST_RESONANCES, CACHE_IS_GRAPH_FILES, CONSOLE_ECHO, HELLO_RATOS, PROCESS_GCODE_FILE, RATOS_LOG, RESET_NAMED_OFFSET, RUN_SHELL_COMMAND, SET_ZERO_REFERENCE_POSITION, SHOW_IS_GRAPH_FILES, _MOVE_TO_SAFE_Z_HOME, _RAISE_ERROR, _SELECT_TOOL.
- Total 75 commands. The synthetic worlds register the new names as ordinary recorders and their goldens did not change.

Task 19 inputs:
- The world is built per scenario from shared read-only parts, not by reset().
- The C++ side loads macros_raw.json, scenarios.json and the ctx files, and replays the streams.
- C++ recorder_names for the ratos world must use the real rename targets (the 15 N3_RENAME_TARGETS) and the whole effects.json commands table (75 names) as recorders, minus the 15 rename targets present in it (M104.1, M109.1 and the new ones). Targets with entries such as PAUSE_BASE and M84.1 are not registered as recorders.


### Done differently from the plan

- Plan Step 1 asks for the failing check first. I wrote check_ratos() and the generator together. The first --ratos --check run did fail, on two assertions, which I then fixed as described in the next two items. A separate no-generator red run was not made.
- The plan says one World built once and reset() per scenario. I build a fresh World per scenario and share only what is read-only: the parsed config, the compiled Jinja templates (cache over env.from_string, keyed by source) and the contexts. It costs about 35 ms per scenario and a generation takes about 2 min 45 s. I did this because a fresh World needs no proof that no state survives between scenarios. Documented in the README.
- N3's lists are called 'in config order', but the merged config set (read_config_set) has the rename sections in another order (M84, M104, M109, SET_HEATER_TEMPERATURE, ... then PAUSE, RESUME, CANCEL_PRINT, SCREWS_TILT_CALCULATE at the end). The check therefore asserts the 15 base to target pairs as a mapping and reports that the order differs. The order is the one in which the renames happen at connect, so Task 19 should take it from macros_raw.json and not from N3.
- The plan's no-non-ASCII check would fail on the corpus. 43 traditional M117 lines carry U+00B0 (the degree sign), in 40 scenarios. U+00B0 has no case mapping and is not whitespace, so Python upper()/strip() and the ASCII-only C++ versions agree on it. I refined the check to fail only when a non-ASCII character on a traditional command line changes under Python's upper(), lower() or isspace(), and it prints the characters it saw. Review Focus 5's concern, the ASCII-only deviation, is still enforced.
- effects.json got a top-level "why" object, because the commands map is name to list of ops and cannot carry a string. The C++ loader ignores it, and the cluster suite is green.
- Beyond the plan's list (rename bases and the names --list-unknown reports), I added entries under the dispatched names of the renamed originals (PAUSE_BASE, RESUME_BASE, CANCEL_PRINT_BASE, M84.1, SET_HEATER_TEMPERATURE_BASE, TEMPERATURE_WAIT_BASE, SDCARD_PRINT_FILE_BASE, SET_VELOCITY_LIMIT_BASE, SET_GCODE_OFFSET_BASE) and a SET_FAN_SPEED op. They follow the plan's rule: add ops where a template reads the status key. SET_HEATER_TEMPERATURE_BASE is required for correctness. The ops are on the base name in the table, but the dispatched name after the rename is the _BASE name, so without it that effect would have been lost.
- The plan's sensitivity compares ignoring `fx` keys. I also drop `final.status` from the comparison. It is the effects themselves, so every stream with an effect would differ trivially.
- The scenario `ctx` key (the context name) is new in the ratos scenarios, along with `family`. Synthetic scenarios use the world's ctx file instead.


### What later tasks must take into account (reviewer)

- Task 19: build C++ worlds with the rename-target order taken from macros_raw.json (config-set order), not N3's listed order.
- Task 19: for the ratos world, load scenarios.json (family, ctx and ctx_patch keys, leaf paths separated by '/') and apply ctx_patch to the ctx before deriving or applying overrides. The overrides in scenarios.json are already derived, so use them as given.
- Task 19: every ratos stream starts with 5 `timer register` events, and `fire` jobs take the full section name ('delayed_gcode NAME'). The `timer register` stream events come only from the 5 delayed timers.
- Task 19: the scoreboard's "What the numbers do not say" must include the sensitivity figures (12/936 case, 0/135 fault, 28/1,128 perturb) and the fact that 284 `!! The value 'T0' is not valid for MACRO` errors and 17 plus 18 shutdown streams are expected on both sides.
- Task 20: kRenderMaxDepth = 64 and the chain-depth margin still need checking against the real chains. The oracle's maximum macro nesting is 10 (limit 16, kMaxFrames 32).
- The macro-count reconciliation is now done in check_ratos (198 headers, 10 redefinitions, 188 distinct plus 5 delayed gives 193). Docs and tests in Tasks 19 and 20 can cite those numbers, computed from `oracle.read_config_set`.


### Open concerns

- The effects table decides very little: 40 of 2,199 scenarios (case 12 of 936, fault 0 of 135, perturb 28 of 1,128) differ with every effect op disabled, once fx and final.status are ignored. A zero-fault figure means the fault family behaves the same with or without effects. The plan says to say so in Task 19's scoreboard. The gate would not catch a wrong effect interpreter much.
- Some scenario results depend on things that look unintended but come from the real config and contexts, identically on both sides. 284 `!! The value 'T0' is not valid for MACRO` errors come from SET_GCODE_VARIABLE MACRO=T0 when the V-Minion set has no `gcode_macro T0`. 17 case streams and 18 perturb streams end in a shutdown, from action_emergency_stop in templates. 235 case, 135 fault and 252 perturb streams contain at least one `!!` echo. Task 20 may meet more of these.
- Each scenario ready-path also registers the 5 delayed_gcode timers, so every stream has 5 `timer register` events. Several timers have a nonzero initial_duration. No ratos scenario advances the clock, so none of them fires except through the `fire` jobs of the 5 delayed case scenarios.
- The perturb patches change macro variables through overrides, and many numeric ctx leaves (settings, positions). A value such as -0.0 can occur, from a negative float times 0.0, and is written as -0.0 in scenarios.json. The C++ JSON bridge must keep it as a float.
- Full generation takes about 2 min 45 s. `--ratos --check` runs it twice, plus the sensitivity pass if requested, so it takes 6 min. `make_golden.py` also takes about 3 min more than before.
- RatOS-derived output (macros_raw.json, scenarios.json, streams) is in the gitignored host/test/ratos/golden/ only. Neither committed docs nor this report carry macro or event text beyond macro names, counts and the single character U+00B0.
- I did not touch kjinja, the C++ test kit or docs/dev/macro-runtime-as-built.md. No engine rendering differences from Jinja2 arose in this task, since it ran only the Python side.


## Task 19: The differential tool and the scoreboard

Status: DONE_WITH_CONCERNS; review passed: True. Commits: 0f8e74b gcode_rt_diff: first scoreboard of the C++ runtime against Klipper's GCodeDispatch and GCodeMacro.


### Interfaces as built

gcode_rt_diff usage (host/tools/gcode_rt_diff.cpp, CMake target gcode_rt_diff, linked with tools/alloc_count.cpp, not in ctest):
`gcode_rt_diff <golden-dir> [--id ID] [--macro NAME] [--family case|fault|perturb] [--effects-off] [--show N] [--chaos SEEDS [--chaos-all]] [--summary-json FILE]` and `gcode_rt_diff --synthetic [--chaos ...]`.
- `--effects-off` is rejected with `--synthetic`.
- Exit 0 only when mismatch, violations and leaks are 0 and chaos agrees.
- `--summary-json` writes the totals, the families, the causes and the maxima.

Additions to the test kit and runtime:
- scenario.h: `struct RatosInputs { macros_raw, ctxs, specs, delayed; static RatosInputs load(golden_dir) }`.
- scenario.h: `struct HarnessOptions { const RatosInputs* ratos; bool effects_off; RenderStats* render_stats; }`.
- `Harness(scenario, world, chaos, const HarnessOptions& = {})` and `run_scenario(scenario, world, chaos, const HarnessOptions& = {})`. The Harness reads the ctx name from the scenario's `ctx` key when `opts.ratos` is set. `effects_off` empties every command's ops.
- `TemplateCache& scenario_template_cache()` is now public. It is the one cache of the process.
- `Harness::max_macro_depth()`.
- `ScenarioRun` gained `max_frames` and `max_macro_depth`.
- `RecordingHost::max_macro_depth`.
- `StreamDiff` gained `index`, the first differing event.
- macro.h: `struct RenderStats { max_steps, max_depth, max_output, steps_section, depth_section, output_section }` and `MacroStore::set_render_stats(RenderStats*)`.
- macro.cpp: `render_limited` records into it for macro and timer renders.

No kjinja file was touched.


### Done differently from the plan

- Step 1 (see the missing-target failure first) and the other red runs were not done. The tool and the CMake target were already in the working tree as uncommitted work from an earlier attempt. I read all of it, built and ran it, and committed it together with the scoreboard.
- The plan lists changes to scenario.cpp only for ctx_patch and effects-off. The tool also needed RatosInputs, HarnessOptions, render-stat hooks in macro.h and macro.cpp, max_frames and max_macro_depth in ScenarioRun, and StreamDiff.index. All are optional and default to off. The default suite stayed green.
- The chaos sample skips scenarios that already mismatch without chaos, because they are not a chaos question. The tool reports the skip count.
- The scoreboard says 'the commit that adds this file on top of 8bb19be' instead of a hash, because a commit cannot name its own hash.
- The sbatch --time is unchanged. The sampled chaos run took 97 s, well under the 10-minute threshold.


### What later tasks must take into account (reviewer)

- Task 20, first fix: make the Harness ctx provider serve a 'gcode_macro X' ctx key when no macro section X exists, as the oracle does. This should remove causes 1 and 2 (145 scenarios). It is a test-kit change in host/test/gcode_rt/scenario.cpp, not an engine change. After it, re-read the maxima: the C++ macro chain depth has reached only 7 against the oracle's 10, because 145 scenarios stop early. Re-check kRenderMaxDepth = 64 (currently 11 seen) and chain depth <= 16.
- Task 20: diagnose cause 3 (M109, S0 against S-1) and cause 4 (_CHAMBER_HEATER_ON) with minimal synthetic repros of its own. Decide runtime or engine for each. If the engine, record the scenario id and a synthetic template under 'Engine causes' in the scoreboard and hand it over; do not fix it.
- Task 20, Step 5: the chaos sample skips scenarios that mismatch without chaos. When mismatches reach 0 the skip count must be 0. Quote the chaos line and 'skipped' count in the final commit, and ideally also run --chaos 60 --chaos-all once.
- Task 20, Step 7: add `gcode_rt_diff --synthetic` to ctest. It needs no RatOS files, prints the self-test line, and exits 0 in under a second. The target already exists and links alloc_count.cpp, which must stay out of every test executable.
- The scoreboard's 'Current state' numbers and the cause table must be updated in place by Task 20, with one aggregate line per fix as Step 3 says. The 'Whose' column should keep naming test kit, runtime or engine.


### Open concerns

- Task 20 needs the four cause rows of the scoreboard. Cause 1 is 137 scenarios (84 case, 53 perturb) and cause 2 is 8 perturb scenarios (ECHO_T_VARS). Both have the same root. The recorded ctx has an object `gcode_macro T0` although the V-Minion macro set has no macro T0; I checked this in ctx_ready.json and macros_raw.json. Python serves that object. The C++ Harness's `add_prefix("")` provider excludes every `gcode_macro *` name, so printer["gcode_macro T0"] is undefined and the macro ends early. The fix is in the test kit's ctx provider: serve a `gcode_macro X` ctx key when no macro section X exists. This is the Task 16 note that Python does it and C++ does not. It is not an engine bug.
- Causes 3 and 4 are one perturb scenario each and were not diagnosed. In perturb:M109:printing:2 the golden's heater target is 0 and the C++ run's is -1. In perturb:_CHAMBER_HEATER_ON:ready:1 the two sides take different branches of a numeric condition. Task 20 must decide whether either is an engine cause. I guessed at neither beyond noting int against float or a clamp for the first.
- The effects-off output I saw was cut by `head`. The M109 mismatch still showed an `fx` difference in its cause line even though effects are off. I did not look into it, and Task 20 should check it.
- The maxima are lower bounds. 145 scenarios stop early at cause 1, so the C++ macro chain depth reached only 7, against the oracle's 10. The kRenderMaxDepth = 64 margin on real chains must be rechecked by Task 20. Measured so far: wrapper depth 11, steps 5126, output 12,639 bytes.
- The scoreboard states the Task 18 sensitivity figures and the other known caveats. These are the 284 T0 SET_GCODE_VARIABLE errors and the 17 case and 18 perturb shutdown streams. The timers-fire-only-between-jobs note is also in it.


## Probe findings, 2026-12-01 (round after Task 20)

Testers wrote their own macro worlds (`runtime_oracle.py --probe`, `gcode_rt_diff --synthetic --dir`) and found seven
differences. What was done, one cause per commit:

- An empty `description:` is a help text (gcode.py:144 registers it when `desc is not None`; gcode_macro.py:142 returns
  `''` for an empty option). `Entry::help` and the `register_command` help parameter are `std::optional<std::string>`;
  HELP lists a command with an empty help as `NAME:` with nothing after the colon. Runtime fix. Worlds `helpdesc`.
- `printer.gcode.commands` (gcode.py:165-174) is served by the test kit from `CommandRegistry::names_in_order()` (Python
  dict order: registration order). This replaces the old statement above that no scenario reads `printer.gcode`; the
  runtime itself never reads it. World `gcodeobj`.
- `gcode_rt_diff --synthetic` (and `--dir`) compares `expected/config_errors.json` too (`check_config_case`, shared with
  the `config_errors_match_oracle` test, whose hard-coded `cases.size() == 8` is now a comparison with the input
  `config_errors.json`). Test kit fix.
- A non-finite float in a stream is the tagged object `{"__nonfinite__": "nan"}` on both sides, and one unreadable golden
  stream is that scenario's mismatch. Test kit and reference fix.
- A timer whose wake time is NaN is never due (`reactor.py:156`, `eventtime >= waketime` is false); `TimerList` tested
  `waketime >= kNever || waketime > limit`, both false for NaN, so it started such a timer at the first advance.
  Runtime fix. World `nanwake`.
- The oracle's message for a world that does not load, and for a config case that does not fail, now says where such a
  cfg belongs. Reference usability fix.
- Not fixed, recorded in the scoreboard under "Engine causes": filters that accept surplus arguments, integer powers
  beyond int64, `lipsum(0)`.

## Probe findings, second round, 2026-12-01

Testers' macro worlds again (twelve findings). One finding was a runtime difference, two were test-kit or reference
problems, the rest are engine causes recorded in the scoreboard (E6 to E21; nothing under `host/third_party/kjinja` was
touched). What was done, one cause per commit:

- A macro variable that contains itself (`l.append(l)`): the runtime ended the run (the repr of the `vars` event threw out
  of `MacroStore::run` and left the macro `in_script`; the printer copy would have recursed without end). Klipper:
  `repr` prints `[3, 1, 2, [...]]` (CPython's `Py_ReprEnter`), `GetStatusWrapper` deep-copies with `copy.deepcopy`'s memo
  (gcode_macro.py:38-41 / copy.py `_deepcopy_list`), and the garbage collector frees the cycle. Runtime fix: `py_value.h`
  (`py_repr`, `py_deepcopy`, `py_break_cycles`; the store and the printer object break the cycles they own when they are
  destroyed). World `selfref`, five unit tests. Not freed: a cycle that SET_GCODE_VARIABLE replaces mid-run (it cannot be
  told from a list another variable shares) and one built in a render's local variable (engine, E11). Both are in
  `known-deviations.md`.
- `gcode_rt_diff` probe mode: the self-test took the first scenario of the directory, whatever `--id` said, so one that
  threw ended the process with exit 2 and one that differed printed only `self-test: FAILED`; `--id` did not isolate. Test
  kit fix (the self-test uses the first selected scenario that runs; an exception is that scenario's mismatch with its text;
  the events after the first difference are printed; `--progress` names the scenario about to run, for a segmentation
  fault).
- The oracle's probe mode died with a traceback on an `overrides` entry that named a missing macro or held a bad literal.
  Reference fix: `FAILED: scenario X: ...`.
- Reproduced and not a runtime difference: every engine finding of the list (default filter on dicts, int to float above
  2**53, constant list multiplication, `x == x` on a cyclic list, `printer is mapping`, tojson of None/True/tuple keys and
  views, a partly sorted list after a failed sort, `{% with %}`, `recursive`, dict unpacking, `set ... | filter`,
  varargs/kwargs, missing methods), and the leak of a cycle built inside one render (E11). `printer is mapping` is the
  runtime's `PrinterObject` seen through the engine's kind-based tests (E12).
- Totals unchanged: gcode_rt_tests 8720 passed (was 8685, five new tests), ph_tests 13352, synthetic 58 of 58 (was 55),
  RatOS 2199 of 2199 and ratos_diff cases 936 match 936, `--effects-off` 2199 of 2199, ctest 100%.

## Probe findings, third round, 2026-12-01

Testers' macro worlds a third time (thirteen findings). Six were runtime or test-kit differences, two were problems of the
reference, six are engine causes recorded in the scoreboard (E22 to E27; nothing under `host/third_party/kjinja` was
touched; two of the findings are the same family as E4 and E12 and were added there). Eight commits, one cause each; the
regression scenarios are new world `actions` (41 scenarios, `worlds/actions.cfg`, macros of my own) and two scenarios of
world `delayed`, goldens from `runtime_oracle.py --synthetic --update`. Each fix was reproduced first with the testers'
probe directories (`p3-delayed`: 28 mismatches, `p3-context`: 28) and with the world `actions` against the unfixed
runtime (22 mismatches, then a segmentation fault).

- An `action_raise_error("")`: `traceback.format_exception_only` prints `gcode.CommandError` alone for an empty message, the
  runtime wrote `gcode.CommandError: `. Fixed in `eval_error`. The stream comparison (Decision 6 (a)) keeps a text that
  starts with `gcode.CommandError: ` in full and replaces the rest by `<engine error>`; the bare class name now counts as a
  CommandError text too (class name followed by a line end or the end of the text), otherwise it would have been replaced
  on the golden side. A console echo strips the line end and the trailing space, so only a job's or timer's error shows the
  difference (`act_timer_empty`, `act_script_empty`).
- The four `action_*` functions are Python methods (`gcode_macro.py:97-107`); a surplus positional or unknown keyword, a
  doubly given argument or a missing one is a `TypeError` at the call. `bind_args` binds as CPython does and the natives
  take what it hands them (two findings of the list, thirteen testers' scenarios).
- `RuntimeHost::remote_method` takes the method as a `jinja::value` (it was a string: `None` arrived as `"None"`); the kit's
  JSON writer writes dict keys as `json.dumps` does (`null`, `true`, `false`, decimal, float repr). The second part was a
  test-kit difference only.
- A NUL byte in a command line cut the error text: `CommandError::what()` is a C string. `CommandError::text()` keeps the
  `std::string`; the runner uses it. (An internal error that is not a `CommandError` still goes through `what()`; no real
  source of a NUL there.)
- A remote call that `json.dumps` refuses stopped the oracle's probe with a Python traceback. The testers suggested making
  it the render result; Klipper does something else (`webhooks.py:270-278`: shutdown `json encoding error: ...`, nothing
  sent, the macro goes on), so the oracle's webhooks stand-in and the runtime now do that. A container that holds itself
  made the kit's JSON writer recurse until the process died (found with my own scenario, not by the testers). The engine
  cannot tell `range` or a dict view from a list (E22).
- A status value of inf or NaN (`ctx_patch` written by Python's json as a bare `Infinity`) stopped the C++ loader. The tagged
  `{"__nonfinite__": ...}` form that carries a NaN wake time is now accepted in `ctx_patch`, ctx files and every stream value;
  the oracle refuses a bare token by name, and its final-status diff no longer lists an untouched NaN (`nan != nan`).
- Reference: a `fire` job with no timer (`ready: false`) is `FAILED: scenario X: ...` (the oracle still writes no golden for the
  directory, as for every input error); an effect that creates a top-level object is visible to templates in the oracle too
  (it was in the C++ kit), see the README.
- Not reproduced as a difference of the runtime: nothing. Every finding reproduced (the probe's `p3-delayed` and
  `p3-context` runs showed all of them), including the printer's `get` and truthiness, which are engine causes (E26).
- Totals: gcode_rt_tests 8726 passed (was 8720, six new), ph_tests 13352 passed, `gcode_rt_diff --synthetic` 101 of 101
  (was 58), RatOS 2199 of 2199, ratos_diff cases 936 match 936, `--effects-off` 2199 of 2199, ctest 100% (6 of 6).
- Re-check of the same findings, 2026-12-01 (oracle run on the cluster, probes `p3-delayed` 439 scenarios and `p3-context` 384): every
  scenario of the testers' list that is a runtime or test-kit cause matches. The 27 scenarios that still differ are engine causes
  E6, E23 to E27 (`ctx_ctx_vars`, `ctx_ctx_names`, `c_pa_*`, `c_expr_num`, `x_patch_*`) or the declared ASCII-only deviation
  (Unicode whitespace and digits: `name_a`, `name_axa0b`, `ws_*`, `u_unicode_dig`, `num_39`, `num_40`, `c_ctrl_cmd6`), none new.

## Probe findings, fourth round, 2026-12-01

Testers' macro worlds again; every finding reproduced (probes `pf5` and `pf5e` of mine, run against the code before the
fixes, 4 of 5 scenarios and 5 of 5 config cases differed, and both engine templates differed). One cause per commit:

- `printer["gcode_macro<TAB>NAME"]`: the macro store's status provider was registered with the prefix `"gcode_macro "`,
  so an object name with a tab (or any whitespace other than a space) never reached it. Klipper keys the object by the
  section name as written and splits the header at any whitespace (`printer.py` load_config_prefix); the prefix is now
  `"gcode_macro"` and the next character must be whitespace (the `str.split()` set). Runtime fix. World `tabbed` (a tab
  header, `SET_GCODE_VARIABLE`, an override keyed by the tab name, a two-space header).
- A timer whose script fails with an empty message was reported as success: `Observer::timer` took a plain string where
  `""` meant "no error". It takes `std::optional<std::string>` now (set whenever the script failed, as the job event
  has `ok`). Runtime API fix. World `timerempty`.
- Config-error cases and worlds ignored `delayed_gcode` sections and their order. The reference writes `order` (section
  names of both kinds, config order) into the synthetic `macros_raw` files and into the config-error records, and the kit
  loads in that order (`load_in_order`); the RatOS file has no `order` and loads macros, then delayed ones. Test kit fix,
  cases `alias_udg_no_rename` and `alias_udg_macro_first` (the text is the same in both orders).
- A rename onto a native command could not be said (the recorder list is "every command minus the rename targets", needed
  for the RatOS targets). A config-error case may list `"natives"`; they stay registered, the record carries them. Test kit
  fix, case `rename_target_native` (`gcode command P_B already registered` at connect).
- The duplicate-mux error text holds an address in Python: the stored text is cut after ` already registered (` (the plan's
  C8) and the C++ comparison goes up to it. Cases `dup_mux_ws`, `dup_mux_ws_tab`, `dup_delayed_ws`; recorded in
  `known-deviations.md`.
- Not fixed, recorded in the scoreboard under "Engine causes": `\N{NAME}` in a string literal (E28), `indent("x")` (E29).
- Totals: gcode_rt_tests 8750 passed (was 8726), ph_tests 13352 passed, `gcode_rt_diff --synthetic` 106 of 106 (was 101) and
  14 config-error cases (was 8), RatOS 2199 of 2199, ratos_diff cases 936 match 936, `--effects-off` 2199 of 2199, ctest 100%.
