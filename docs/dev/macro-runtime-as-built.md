# Macro runtime, phase 1: tasks 1 to 10 as built

Written 2026-11-26 from the reports of the implementers and reviewers of tasks 1 to 10 of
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

