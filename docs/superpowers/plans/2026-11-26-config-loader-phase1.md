# Configuration Loader ("ph_cfg"), Phase 1 (PC library and oracle gate) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build `ph_cfg`, a PC C++17 library that reads the real RatOS configuration chain, the autosave block, the typed getters, the pin aliases, SAVE_CONFIG and the save_variables file exactly as Klipper's own Python does, and prove it on the cluster against that Python (gate G1-G10 of the design).

**Architecture:** New library `ph_cfg` (`host/include/ph/cfg/`, `host/src/cfg/`, namespace `ph::cfg`, no kjinja, no exceptions in the reader) plus `ph_cfg_gcrt` (links `ph_gcode_rt`: macro specs, save_variables), test program `cfg_tests` and comparison tool `cfg_diff`. Expected values come from stdlib-only Python oracles that import Klipper's unchanged `configfile.py`, `pins.py`, `board_pins.py`, `save_variables.py` under the laptop's CPython 3.12.3 (`python3 -I -X utf8`) and travel to the cluster as files; the comparison runs in C++.

**Tech Stack:** C++17 (`-Wall -Wextra -Werror`), CMake/Ninja on the jogelab Alpine rootfs (g++, no clang), Python 3.12.3 stdlib only for the oracles, nlohmann/json in test code and tools only, Slurm via `host/tools/jogelab-test.sh`.

**Spec:** `docs/superpowers/specs/2026-11-26-config-loader-design.md` (sections 1-16; where this plan corrects it, Task 1 writes the correction into the design). Reference code: `host/test/ratos/ref/klippy/` (gitignored). Format and the predecessor: `docs/superpowers/plans/2026-11-26-macro-runtime-phase1.md`, `docs/dev/macro-runtime-as-built.md`.

## Starting point (read before Task 1)

- Branch `config-loader` in `/home/joseph/klipper-esp32-full/wt-config` is two design commits on top of `1a82ce3`; `ratos-on-esp` is five commits ahead at the time of writing (`git log --oneline config-loader..ratos-on-esp`; checked: `git merge-tree --write-tree config-loader ratos-on-esp` exits 0, no conflict; the count may grow, the exit status is what matters). Those commits hold `golden/macros_raw.json` generation (`runtime_oracle.py --ratos`), `gcode_rt_diff` and a 13-line change to `macro.h`; gate G4 needs them, so Task 1 merges them (a merge, no history rewrite).
- The worktree has no gitignored files yet (`host/test/ratos/ref/`, `golden/`, `host/tools/ratos_oracle/.venv/`). Task 1 Step 1 creates them with `python3 host/tools/ratos_oracle/make_golden.py` (needs the authenticated `gh`; the venv is built with `CC=/bin/false --no-cache-dir`, nothing compiles on the laptop).
- `host/tools/jogelab-test.sh` copies `host/` to the cluster excluding `test/ratos/ref/`, `build/`, `.venv/`, `__pycache__/`. So everything the cluster needs from gitignored data lives under `host/test/cfg/ref/`, `host/test/cfg/golden/` or `host/test/cfg/fuzz/` (copied), never under `test/ratos/ref/`. `host/test/ratos/golden/` is copied (the G4 expected file).
- The cluster has no CPython 3.12 (head node 3.13.5; compute jobs run in an Alpine rootfs without Python), so every oracle runs on the laptop and writes files; the C++ side only reads them.
- The existing code is not touched: `machine*.cpp`, `boardcfg.cpp`, `config_ini.cpp`, `board_session.cpp`, `firmware/` stay as they are. Exceptions: one `include()` line in `host/CMakeLists.txt`, the target list of `host/tools/jogelab-build.sbatch` (Task 4), and `.gitignore`.

## Global Constraints

- No C or C++ compiles on the laptop; build and test on the cluster: `host/tools/jogelab-test.sh --name cfg [--target T ...] [--run 'CMD']` from the worktree root (use your own `--name`; `--run` executes in the build dir with `$HOSTSRC` = `host/`; a `;`-joined `--run` returns only the last status, join with `&&`). Python, git, gh run on the laptop.
- No serial port, no flashing, no firmware build, no request to the board or the printer; never read `firmware/esp32s3/main/wifi_secrets.h`; no credential, owner name, address or network name in a commit or an outside request.
- RatOS text and anything generated from it (tree, generated `printer.cfg`/`RatOS.cfg`, merged dumps, goldens, fuzz inputs derived from it, the RPK1 image of the tree) is never committed and never pasted into a committed document; committed files carry section names, option names, file names, counts, file:line, pinned commit ids and SHA-256 manifests. Gitignored: `host/test/cfg/ref/`, `host/test/cfg/golden/`, `host/test/cfg/fuzz/`, `host/test/ratos/pack/`. Vectors built from invented names are committed.
- Standard is real Klipper code on CPython 3.12.3: every expected value comes from an oracle running Klipper's own files or the real Python function, never from memory; Python version is written into every vector manifest and `--check` fails with `python <found> != <manifest>`.
- Every Klipper claim names file and line of the pin (`Rat-OS/klipper` 2817b348e23c779b68ae5f27f2b9b9af8cfcf0da; RatOS-configurator 9a820c035a4f112a5c78087ab343b5523be62831); every host claim names file:line; unchecked things are said to be unchecked.
- Commits are local on `config-loader`: `git -c user.name="Joseph Langstroth" -c user.email="254344668+josephlangstroth-debug@users.noreply.github.com" commit`, message ending with `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`; never pushed. The default cluster run (`host/tools/jogelab-test.sh --name cfg`, all of ctest) is 100% green at every commit; the pass counts of `ph_tests`, `gcode_rt_tests`, `ratos_diff` never go down.
- First-party files start with `// SPDX-License-Identifier: GPL-3.0-only`; naming as `machine.cpp`: snake_case functions, CamelCase types, trailing underscore on private members, 4-space indent; third-party code only under `host/third_party/`.
- `ph_cfg` itself: no exceptions in reader, store, Vfs, autosave and save code (result codes); `ConfigWrapper` getters throw `ConfigError`. No recursion in the include walker. No comparison is weakened to get a pass; every exclusion is a named class (E1/X of design 15.2) counted and printed by the gate.

## Where this plan departs from the design (checked against the code)

| # | Design says | Code or measurement says | Plan follows |
|---|---|---|---|
| P1 | R7: hidden names never match a magic pattern | `glob.py` `_glob1` (3.12.3, lines 126-130): hidden names are dropped only when the PATTERN does not start with `.`; `d/.*` matches `d/.hid`, `d/[.]*` does not (run today) | the code; test `glob_hidden_rule_depends_on_pattern_dot` |
| P2 | S2.1 fixes `config_set_option` inside phase 1 | the bug is reachable today but independent of the loader; fixing it edits `config_ini.cpp` and the old suite | moved to phase 3 (its callers become `AutoSave::set`); G10 loses the exception |
| P3 | G2: 100,000 mutated cases per seed set | one real-chain Klipper load takes 36 ms on the laptop (measured: 5 loads of the baseline, 0.036 s each, 2 cores) | 100,000 synthetic-seed cases and 25,000 real-chain-seed cases (about 15 min of laptop CPU once, `nice`) |
| P4 | 12.4: tarball sha256 as the check | GitHub does not promise byte-stable tarballs | per-file SHA-256 manifest of the extracted tree (`host/tools/cfg_oracle/ratos_tree.sha256`), tarball sha only as a hint |
| P5 | 10.3: `%` in a repr is the failure of SAVE_VARIABLE | `save_variables.py:38-42` catches only `ValueError` around `ast.literal_eval`: a `SyntaxError` value is also an internal error and a shutdown; `loadVariables` (`:25-34`) wraps everything in a bare `except` | both reproduced; vectors for both |
| P6 | 5.1: `..` is resolved lexically; a `..` leaving its mount is Error `ph-vfs-escape` | Klipper hands the unnormalised string to the kernel (`glob.glob`, `os.path.lexists`): `<dir>/nodir/../x.cfg` does not exist while `<dir>/sub/../x.cfg` does (run today: `[]` and a hit) | `Vfs` resolves `..` physically (the directory being left must exist as a directory); no `ph-vfs-escape`; the include error text prints the unnormalised joined string (Task 5, test `vfs_dotdot_leaves_only_existing_directories`) |
| P7 | 5.2: `Diag` has no field for inexact text | `repr` of text with a byte >= 0x80 cannot be exact without the Unicode printable table (decision 3) | `Diag` gets `bool inexact = false` (Task 8) |
| P8 | 5.5: pin errors are `ConfigError`-compatible | `pins.py:8-9` has its own `class error(Exception)`, not `configparser.Error`; a getter that raises it would not pass `except self.error` | `PinError : std::runtime_error`, separate from `ConfigError` (Task 11) |

## Review Focus

1. **Comment and blank-line rules inside values.** Klipper cuts every line at the first `#` (glued included), then CPython adds a blank line to the open value for a tab-indented `# note` line but nothing for a tab-indented `; note` line; `;` is cut only after whitespace by the reader but anywhere by `_strip_duplicates`. Tests: `parser_tab_hash_adds_blank_line_semicolon_does_not` (Task 7), `board_pins_blank_and_comment_lines_in_aliases` (Task 11).
2. **Include buffer boundaries and glob order.** The buffer restarts at each include (an option line right after an include is `File contains no section headers`, the line number counted from the buffer start), a diamond is read twice and the later read overrides, matches are sorted as plain strings (`-` before `.`), a magic pattern starting with `.` matches hidden names. Tests: `include_option_after_include_is_no_section_header`, `include_diamond_reads_twice_later_wins` (Task 8), `glob_sorted_by_codepoint_dash_before_dot`, `glob_hidden_rule_depends_on_pattern_dot` (Task 6).
3. **Autosave markers.** Header on line 1 is not a header; `"\n#*# "` in the regular part (also with no header at all) makes the block a warning and the whole text regular; `_strip_duplicates` comments continuation lines, uses its own tokenizer (`;` anywhere, `my-opt` becomes `my`), treats `[ ]` as the DEFAULT lookup; an error inside the block names the TOP file. Tests: `autosave_header_on_first_line_is_regular_text`, `autosave_no_header_but_marker_line_is_corrupt`, `strip_duplicates_tokenizer_cases`, `autosave_parse_error_names_top_file` (Task 9).
4. **Getter typing and recording.** A default is returned and recorded as the object the caller passed (`getfloat('x', 0)` gives the int 0 and `settings` shows `0`), the value is recorded before the bound checks, `nan` passes every bound, the bound text prints `0` or `0.0` as the caller wrote it, a list-count error records nothing. Tests: `getter_default_object_kept_int_zero`, `getter_records_before_bounds`, `getter_nan_passes_bounds`, `getter_bound_text_int_vs_float` (Task 10).
5. **Pin aliases.** Every RatOS pin is an alias; `x=null` is an ordinary alias that fails only when used; back-propagation of chains; a reserved name; `!^x` is an invalid description, not a modifier error; sharing key is `chip:pin` as written. Tests: `pins_alias_null_is_ordinary`, `pins_alias_chain_back_propagation`, `pins_invalid_description_modifier_order`, `pins_share_key_as_written` (Task 11).

## Decisions this plan settles

1. **Oracle shape.** One case file format for all comparisons (Task 2): JSON lines, each `{"id", <inputs>, "expect": <result>}`. Files in a case are addressed under the virtual root `/v`; the oracle runs in a temp directory and maps the temp path back to `/v` in every text. Non-UTF-8 file content is `{"hex": "..."}`. Results are canonical JSON: fixed field order, `ensure_ascii`, separators `,` `:`; compared as parsed JSON, hashed (SHA-256 of the canonical bytes) only for fuzz.
2. **Fuzz inputs are descriptors, not texts.** A case is `{"seed": <seed id>, "edits": [...]}`; Python and C++ apply the same six edit ops (Task 18), so 25,000 real-chain mutations cost no 200 KB files. The seed texts for synthetic seeds are committed (invented names); the real-chain seed is the corpus on disk.
3. **Inexact repr.** `py_repr` of text containing a byte >= 0x80 sets an `inexact` flag (no Unicode printable table); a case whose C++ error text carries the flag is compared on error class only and counted in the gate's `inexact` bucket. Host-only refusals (`ph-nonascii-name`, `ph-limit-*`, `ph-vfs-*`, `ph-py-num`) are never compared against Klipper; the case still compares the first Klipper-class diagnostic and is counted in `host-refused`.
4. **Unreviewed kinds default to `BlockPrint`.** A section kind in a generated configuration with no row in the policy table gets, in Task 12, a row with `reviewed=false`, `Disp::BlockPrint`, listed for owner decision O3.
5. **RPK1 header is 128 bytes** (field list in Task 14), written last, A/B choice by higher `seq`, no wraparound handling.
6. **Time and sequence names for SAVE_CONFIG backups** come from an injected `Clock`; `SeqClock` names `-seq000123` by scanning existing backups (decision O6).
7. **L2 (real klippy startup) is a time-boxed spike** (Task 3): its result, success or not, goes into the as-built note; nothing in the gate depends on it.
8. **One CMake file, one extra library.** All targets live in `host/cmake/cfg.cmake` (the only edit of `host/CMakeLists.txt` is the last line `include(cmake/cfg.cmake)`); POSIX directory code is its own library `ph_cfg_pc`, so the chip build never sees `<dirent.h>` (Task 5). Test helpers are `ph_cfg_testkit`, tools `cfg_diff` and `plan_dump` (Tasks 4, 7, 8, 13).
9. **Unit vectors have one generator and one manifest.** `gen_unit_vectors.py` has a section per task (`pyrules`, `paths`, `glob`, `fnmatch`, `wrapper`, `pins`, `board_pins`, `crc32`, `pack`, `specs`, `save`, `interp`, `vars`), files under `host/test/cfg/vectors/unit/`, manifest `unit.sha256`; reader vectors keep the Task 2 generator. Getter results are tagged JSON (`{"int": "0"}`, `{"float": "0.0"}`), never bare numbers, because nlohmann treats 0 and 0.0 as equal.
10. **The reader collects.** After a missing, unreadable or recursive include, and after a `ParsingError`, the walk goes on (R29); the first K-class Error carries `klipper_first`; the comparison with Klipper is on that first error. Host refusals (non-ASCII names, limits) never stop the parse, so the first Klipper-class diagnostic is still found (decision 3).
11. **Policy rows are proposals.** All 37 baseline rows and every added row have `reviewed = false` until the owner approves O3; the report counts them (Task 12).
12. **`SyntaxError` versus `ValueError` of `ast.literal_eval` is not reproduced** (deviation V1, Task 17): the host never shuts the printer down for a rejected `SAVE_VARIABLE` value, where Klipper does for a `SyntaxError`.
13. **`plan_dump` scope** (Task 13): the three sample configurations of `docs/configs` and the three default configurations against the SKR Pico dictionary; the inline configuration strings of the old tests are phase 2.

---

### Task 1: Reference reading, bring-up, notes, and amending the design (build step S0a, reading half)

No new code. Its checks are the merge, the manifest verification, the grep counts and the notes file.

**Files:**
- Modify: `host/tools/ratos_oracle/fetch_refs.py`, `host/tools/ratos_oracle/refs.sha256`, `.gitignore`
- Create: `docs/dev/config-loader-reference-notes.md`
- Modify: `docs/superpowers/specs/2026-11-26-config-loader-design.md` (amendments only)

**Interfaces:**
- Produces: `host/test/ratos/ref/klippy/pins.py` and `board_pins.py` (pinned, flat names like the existing files); the notes file with sections `N1 configparser`, `N2 glob and fnmatch`, `N3 posixpath`, `N4 pins and board_pins`, `N5 mcu and stepper`, `N6 save_variables`, `N7 save and autosave`, `N8 Klipper start order`, `N9 Configurator output`; later tasks cite them by name.

- [ ] **Step 1:** Merge and bring up: `git merge-tree --write-tree config-loader ratos-on-esp` must exit 0; then `git -c user.name="Joseph Langstroth" -c user.email="254344668+josephlangstroth-debug@users.noreply.github.com" merge ratos-on-esp -m "merge ratos-on-esp (macros_raw golden, scoreboard) into config-loader" -m "Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>"`; then `python3 host/tools/ratos_oracle/make_golden.py`. Last line must be `golden.sha256: verified (9 files)`; `python3 -c "import json;d=json.load(open('host/test/ratos/golden/macros_raw.json'));print(len(d['macros']),len(d['delayed']))"` must print `188 5`.
- [ ] **Step 2:** In `fetch_refs.py` add to `KLIPPER_FILES`: `'pins.py': 'klippy/pins.py'` and `'board_pins.py': 'klippy/extras/board_pins.py'`; add to `.gitignore` the four paths of Global Constraints. Run `python3 host/tools/ratos_oracle/fetch_refs.py --update`; expected last line `refs: 2 files fetched, 53 already cached, 55 total; hash check ok`; `git diff host/tools/ratos_oracle/refs.sha256 | grep '^-' | grep -vc '^---'` prints `0` (old hashes unchanged); `fetch_refs.py` run again ends `hash check ok`.
- [ ] **Step 3:** Read the sources named below and write `docs/dev/config-loader-reference-notes.md`, one section per name, file:line citations, the exact answer where a later task consumes it, no RatOS text. The questions:
  - N1: CPython 3.12.3 `/usr/lib/python3.12/configparser.py`: `RawConfigParser._read` (empty-value rule, continuation rule, `_handle_error`, empty option name is stored while the error is raised at the end), `SECTCRE`/`OPTCRE`, `has_option`, `options` (own keys then defaults not present), `optionxform`, `_join_multiline_values`, `write`/`_write_section` (`" = "`, `\n\t` continuation, blank line after a section, `[DEFAULT]` first), `add_section('DEFAULT')` (ValueError), and for the save_variables profile (`ConfigParser()`): `DuplicateSectionError`/`DuplicateOptionError` texts, `BasicInterpolation.before_set`/`before_get` (`%%`, `%(name)s`, `InterpolationSyntaxError`, `InterpolationMissingOptionError`, depth limit 10) with their `str()`.
  - N2: `glob.py` `_iglob`, `_glob0`, `_glob1`, `_listdir`/`_iterdir` (a non-directory lists nothing), `_ishidden`, `has_magic`; `fnmatch.py` `translate` (every branch: `[!`, `[]`, ranges merged when reversed, `(?!)`, `.` for `[!]`, escaped `&~|`, `(?s:...)\Z`). Settle: P1 of this plan; what `glob.glob` returns for a pattern ending in `/`.
  - N3: `posixpath.normpath/abspath/join/split/dirname` (exactly two leading slashes are kept; `..` at root disappears).
  - N4: `pins.py` and `board_pins.py` at the pin, all error texts and their order (the plan's Task 11 vectors are built from this list); `getlists` with `seps=('=',',')` splits on `,` first.
  - N5: `mcu.py:556,570-571,586,703-716,799-805,682-687` and `stepper.py:243-245,382-400` (settles design U6: step and dir pins use `lookup_pin(can_invert=True)` with no `share_type`, so a shared pin is `pin %s used multiple times in config`; `endstop_map` shares one `setup_pin` per normalised `chip:pin` inside a rail) and `msgproto.py:87-92` (`Unknown value '%s' in enumeration '%s'`, turned into the `Pin '%s' is not a valid pin name on mcu '%s'` config error at `mcu.py:712-716`).
  - N6: `save_variables.py:12-60` (P5 of this plan; `read` of a missing file; names are lower-cased by `set`; `write` format).
  - N7: `configfile.py:254-409` points the vectors rely on: `_find_autosave_data` return values in all four cases, `_strip_duplicates`, the order of checks in `cmd_SAVE_CONFIG`, which exception texts come from `gcmd.error`.
  - N8: `klippy.py:93-127` and `configfile.py:416-459,482-533` (design R25/R26 and the `[ ]` IndexError, re-run on the laptop and quoted as results).
  - N9: from the design's table of facts (section 2, rows 1-30): re-run rows 1, 2, 7-15, 28 on the laptop interpreter and mark each `confirmed` or `corrected`; any other value that the design quotes from the Configurator (23 files, 236 sections, 587 options, 37 kinds, chain depth 4) is re-measured from `stage2-groundwork/configurator/out/baseline.klipper-check.json`.
- [ ] **Step 4:** Amend the design. For each of P1-P8 above and for each `corrected` of N9 add, directly under the line it corrects, `> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** <the code's behaviour with file:line>`; in section 16 move S2.1 to phase 3; in G2 write the counts of P3; in section 14 add `host/test/cfg/ref/` and `host/test/cfg/fuzz/` to the refused paths. Check: `grep -c 'plan, task 1)' docs/superpowers/specs/2026-11-26-config-loader-design.md` prints at least 8, and `grep -c 'Amended 2026-11-26' ...` at least 21 (13 earlier amendments plus these).
- [ ] **Step 5: Commit** "docs: config loader reference notes, pinned fetch of pins.py and board_pins.py, design amended".

### Task 2: The oracle foundation and the hand-written reader vectors (S0a)

**Files:**
- Create: `host/tools/cfg_oracle/common.py`, `host/tools/cfg_oracle/oracle_reader.py`, `host/tools/cfg_oracle/gen_reader_vectors.py`, `host/tools/cfg_oracle/README.md`, `host/test/cfg/vectors/reader/{parser,include,autosave}.jsonl`, `host/test/cfg/vectors.sha256`
- Test: `python3 -I -X utf8 host/tools/cfg_oracle/gen_reader_vectors.py --check`

**Interfaces:**
- Produces (Python, stdlib only, run as `python3 -I -X utf8 <script>`; `-I` puts no script dir on the path, so each script starts with `sys.path.insert(0, os.path.dirname(__file__))`): `common.load_klipper(name)` returns the module `configfile`/`pins`/`board_pins`/`save_variables` loaded unchanged from `host/test/ratos/ref/klippy/` and checked against `refs.sha256` (raises `SystemExit('configfile.py sha256 differs from refs.sha256')`); `common.FakePrinter(config_file)` with `get_start_args`, `lookup_object(name, default=None)` (returns an object with `register_command(*a, **k)`), `command_error` (an `Exception` subclass); `common.VRoot` context manager that writes a case's `files` into a temp dir and maps its path to `/v` in every text (`vroot.to_v(text)`); `common.canon(obj) -> str` (canonical JSON, field order as inserted, `ensure_ascii=True`, separators `(',', ':')`); `common.PYVER = '3.12.3'`.
- Result object of a load (`oracle_reader.run_case(case) -> dict`), field order fixed: `ok` bool; `error` null or `{"class", "text"}`; `files` (virtual paths in the order `read_config_file` opened them); `sections` (`[{"name", "options": [[k, v], ...]}]` of the merged regular parser, DEFAULT not included); `defaults` (`[[k, v]]`); `autosave` (`{"found": bool, "sections": [...same...], "defaults": [...]}`); `warnings` (the two corruption strings, in the order logged); `raw_config` (`[[section, [[k, v], ...]]]` as `PrinterConfig._build_status_config` builds it, options in `options()` order). On `ok=false` the lists are `[]`.
- Case format: `{"id": str, "files": {"/v/x.cfg": "text" | {"hex": "..."}}, "main": "/v/printer.cfg", "expect": <result>}`; texts keep `\r` and `\0` through JSON escapes. Vector files are JSON lines.

- [ ] **Step 1:** Write `common.py` and `oracle_reader.py`: `run_case` writes the files, calls `ConfigAutoSave(FakePrinter(main)).load_main_config()` with `builtins.open`-free hooks only by subclassing `ConfigFileReader.read_config_file` to record `files` (behaviour unchanged, the pattern of `stage2-groundwork/configurator/check.py`), then builds `raw_config` with `PrinterConfig(printer)._build_status_config(ConfigWrapper(printer, fileconfig, {}, 'printer'))`. `logging` warnings are captured by a handler into `warnings`. Check: a self-test `oracle_reader.py --selftest` runs three inline cases (plain, include, autosave) and prints `selftest ok`.
- [ ] **Step 2:** Write `gen_reader_vectors.py`: for every bullet of design 15.2 corpus (3) and (4) (every construct of section 6, with the variants listed there) produce cases with invented names (`[alpha]`, `beta_opt`, `gamma/*.cfg`), grouped `parser` (R9-R16, one file), `include` (R1-R8, several files), `autosave` (R17-R19, the header, corruption and duplicate variants of 15.2). Floor: 250 cases; every reader-level text of the design 15 catalogue (`Unable to open config file`, `Include file ... does not exist`, `Recursive include`, `Source contains parsing errors` with at least two bad lines, `File contains no section headers`) appears at least 3 times (`--catalogue` prints the counts). Expected values come from `run_case`. Modes `--update` (write files and `vectors.sha256`, first line a comment `# python 3.12.3`), `--check` (regenerate in memory, compare with disk and manifest, exit 1 with `python <found> != <manifest>` on a version mismatch).
- [ ] **Step 3:** Run `--update`, then `--check`: it prints `ok: <n> cases` with `n >= 250` and `--catalogue` shows no text below 3. Spot check by hand: the case for `[a] junk` has section `a`, the case for a tab-indented `# note` line inside `g:` has a value starting `\n\n`, the case for an indented `[include x]` loads with a section named `include x` (rejecting it is `check_unused`, Task 10).
- [ ] **Step 4:** Write `README.md` (how to run, the case format, the result fields, the canonical JSON rule, the list of what is excluded: design 15.2 class X) and commit "cfg_oracle: oracle foundation, reader oracle, hand-written reader vectors".

### Task 3: Real-chain corpus, Configurator variants, and the L2 spike (S0a, S0c)

**Files:**
- Create: `host/tools/cfg_oracle/fetch_tree.py`, `host/tools/cfg_oracle/make_corpus.py`, `host/tools/cfg_oracle/ratos_tree.sha256`, `host/tools/cfg_oracle/corpus.json`, `host/tools/cfg_oracle/corpus.sha256`, `host/tools/cfg_oracle/l2/run_l2.sh`
- Test: `python3 -I -X utf8 host/tools/cfg_oracle/make_corpus.py --check`

**Interfaces:**
- Produces (all outputs gitignored): `host/test/cfg/ref/tree/` (the whole pinned `configuration/` directory of RatOS-configurator, 356 `.cfg` files and the rest as fetched); `host/test/cfg/ref/chains/<name>/` for each corpus entry, a real directory (no symlink) holding the Configurator's `printer.cfg`, `RatOS.cfg`, `ratos-variables.cfg` and `RatOS/` = a copy of the tree, plus `host/test/cfg/ref/oracle-root/` = copy of `host/test/ratos/ref/config/` plus `RatOS.cfg` written from `contexts.root_config_text()` (`host/tools/ratos_oracle/contexts.py:88`), and `host/test/cfg/golden/chains/<name>.json` = `oracle_reader.run_case` result of each (main = `/v/printer.cfg`, or `/v/RatOS.cfg` for the oracle root). `corpus.json` (committed) lists per entry: `name`, `kind` (`stored`|`generated`|`oracle-root`), `choices` (a short description in words, not option values), and after generation `files_read`, `sections`, `options`, `macros`, `delayed`, `kinds` (counts only); `corpus.sha256` holds SHA-256 of each generated file (hashes only).

- [ ] **Step 1:** Write `fetch_tree.py`: `gh api repos/Rat-OS/RatOS-configurator/tarball/9a820c035a4f112a5c78087ab343b5523be62831` to a scratch file, extract `configuration/` into `host/test/cfg/ref/tree/`, verify every file against `ratos_tree.sha256` (`--update` writes it on first run); print `tarball sha256 <hex>` (hint only; `stage2-groundwork/configurator/src.tar.gz.sha256` holds `fc34149e...60be9`). Check: the run ends `tree: 356 cfg files, manifest ok`, and the 21 tree files of the baseline chain are byte-equal to `stage2-groundwork/configurator/src/configuration/` (`diff -rq` on those paths prints nothing).
- [ ] **Step 2:** Write `make_corpus.py` for the stored entries: `owner` (the owner's own answers; the Configurator README says to use this one; it differs from `baseline` only in the part fan), `baseline`, `variant-extruder-e0`, `variant-hotend-rapido-uhf` copy `stage2-groundwork/configurator/out/<name>/` into `chains/<name>/` and the tree into `chains/<name>/RatOS/`; `oracle-root` as above. `--check` verifies `corpus.sha256` and prints the counts. Check for `baseline` (and `owner`, 236 sections as well): `files_read` 23, `sections` 236, `options` 587, `macros` 189, `delayed` 5, `kinds` 37 (design section 1; if a number differs, the measured one goes into `corpus.json` and the design line gets an amendment in this commit).
- [ ] **Step 3:** Generated entries: for each of the eight attempts (sensorless X and Y endstops, accelerometer `sbc`, accelerometer on the control board, a toolboard, a filament sensor, the 3-Z board file, 4-pin fans) write an overrides file in `/home/joseph/klipper-esp32-full/stage2-groundwork/configurator/choices/` (outside every repository; keys are the zod schema `src/src/zods/printer-configuration.tsx:101` of the stored tarball; `out/options.json` lists the legal ids), run `stage2-groundwork/configurator/generate.sh --choices v-minion <overrides> <choices>` then `generate.sh <choices> <outdir>`, and register the entry in `corpus.json`. A variant whose generation fails is recorded `kind: failed` with the Configurator's one-line error and dropped. Pass criterion: at least 6 generated entries load through `run_case` (a Klipper error is a result, recorded; a crash of the oracle is not). Write the generated entries' `printer.cfg`/`RatOS.cfg` only under `host/test/cfg/ref/chains/`.
- [ ] **Step 4:** L2 spike (time-box 3 hours, then stop and record): build `host/tools/cfg_oracle/l2/run_l2.sh` after the pattern of `stage2-groundwork/configurator/cluster/in-sandbox.sh` (read it first) in your own directory `/shared/home/hpc/ratos-esp/cfgl2/` (never `/tmp/ratos-esp-env`, `/tmp/ratos-esp-env-arm`, others' directories): fetch the whole `klippy/` and `scripts/klippy-requirements.txt` of Rat-OS/klipper at the pin into that directory, run `klippy.py -i <empty.gcode> -o /dev/null -d /home/joseph/klipper-esp32-full/skr2-firmware/klipper.dict <printer.cfg of chains/baseline>` in a sandbox that has Python, cffi and gcc for `chelper`. Pass criterion: the run reaches the `ready` state and a small extras module kept in `l2/` prints `printer.configfile.settings` as JSON. If it cannot be made to run in the time box, the fallback is design 15.1 (schema AST extraction plus instrumented getter traces) and the failure reason, each missing piece and the elapsed time go into `docs/dev/config-loader-as-built.md` (created here, one paragraph under `## Task 3 L2 spike`).
- [ ] **Step 5: Commit** "cfg_oracle: real-chain corpus builder, Configurator variants, L2 spike result".

### Task 4: Build wiring, Python string rules (`pyrules`), limits, and the `cfg_tests` harness (S1, first part)

**Files:**
- Create: `host/cmake/cfg.cmake`, `host/include/ph/cfg/pyrules.h`, `host/include/ph/cfg/limits.h`, `host/src/cfg/pyrules.cpp`, `host/test/cfg/main.cpp`, `host/test/cfg/tests.h`, `host/test/cfg/testkit.h`, `host/test/cfg/test_pyrules.cpp`, `host/tools/cfg_oracle/gen_unit_vectors.py`, `host/test/cfg/vectors/unit/pyrules.jsonl`, `host/test/cfg/vectors/unit.sha256`
- Modify: `host/CMakeLists.txt` (one `include(cmake/cfg.cmake)` line as the LAST line of the file, after the `set_tests_properties(ratos_diff ...)` line; other engineers edit this file, so nothing else changes in it), `host/tools/jogelab-build.sbatch` (add `cfg_tests` to the default `TARGETS` string)
- Test: `host/test/cfg/test_pyrules.cpp`

**Interfaces:**
- Consumes: `host/test/check.h` (`CHECK`, `g_pass`, `g_fail`), nlohmann/json from `host/third_party` (test code only).
- Produces (namespace `ph::cfg`, all pure functions, no exceptions):
  - `bool utf8_valid(std::string_view s);` CPython's strict `utf-8` codec: no surrogates (ED A0..BF xx), no overlong forms, nothing above U+10FFFF, no truncated sequence; a BOM is valid.
  - `size_t utf8_decode(std::string_view s, size_t i, char32_t& cp);` length 1..4 of the sequence at `s[i]`, `0` when invalid.
  - `bool is_py_space(char32_t cp);` exactly the 29 code points of `str.isspace` (design fact 2).
  - `std::string_view py_strip(std::string_view s); py_lstrip(...); py_rstrip(...);` `str.strip()` without argument; an invalid byte is never whitespace.
  - `size_t py_indent(std::string_view line);` the number of CODE POINTS before the first non-whitespace code point (`re.compile(r"\S").search(line).start()`, 0 when there is none: `configparser.py` `_read`, `cur_indent_level`). Not bytes: `NBSP NBSP x` is 2.
  - `bool is_ascii(std::string_view s); std::string ascii_lower(std::string_view s);` bytes >= 0x80 are left alone.
  - `struct PyRepr { std::string text; bool inexact; }; PyRepr py_repr_str(std::string_view s);` `repr(str)`: quote choice (`'` unless the text has `'` and no `"`), escapes `\\ \' \n \r \t`, other bytes < 0x20 and 0x7f as `\xNN` (lower-case hex); a byte >= 0x80 is copied and sets `inexact` (no printable table).
  - `struct Limits` in `limits.h`, defaults from design section 13: `max_file_bytes = 256*1024`, `max_files_read = 256`, `max_include_depth = 16`, `max_glob_matches = 256`, `max_sections = 1024`, `max_options = 8192`, `max_line_bytes = 64*1024`, `max_arena_bytes = 1024*1024` (all `size_t`).
  - Test kit (`testkit.h`, header-only): `namespace cfgt { const char* vector_dir(); std::vector<nlohmann::json> read_jsonl(const std::string& path); std::string hex_decode(const std::string&); }`; `vector_dir()` returns `$CFGT_VECTORS` if set, else the compiled-in `CFGT_VECTOR_DIR`; `read_jsonl` skips lines starting `#`, and `CHECK(false)` with the path printed when the file is missing.
  - Vector case format for unit vectors: `{"id": str, "op": str, "in": <json>, "expect": <json>}`, JSON lines, first line `# python 3.12.3`; byte strings that are not valid UTF-8 are `{"hex": "..."}`.

- [ ] **Step 1:** Write `gen_unit_vectors.py` with subcommands `--update <section>` / `--check [section]` (same version rule as Task 2: `python <found> != <manifest>`; manifest `host/test/cfg/vectors/unit.sha256`, lines `<sha256>  <relative path>`, `--update` rewrites only its section's lines) and the section `pyrules`: ops `strip` (every one of the 29 whitespace code points alone, at both ends of `x`, and doubled; plus the look-alikes U+200B, U+180E, U+FEFF, U+2060, which `strip` keeps; plus `""`, `" "`), `indent` (leading runs of space, tab, NBSP, U+2003, U+3000, mixed, all-whitespace, empty), `utf8` (valid: ASCII, 2-4 byte forms, BOM, U+10FFFF, U+D7FF; invalid as hex: ED A0 80, ED BF BF, C0 80, C1 BF, E0 80 80, F0 80 80 80, F4 90 80 80, F5 80 80 80, truncated E2 82, a lone 80, FF; `expect` is whether `bytes.decode('utf-8')` succeeds), `repr` (ASCII text with `'`, `"`, both, `\\`, tabs, `\n`, `\r`, `\x00`, `\x7f`, `\x1b`, empty; non-ASCII texts with `"exact": false`; expected from `repr(text)`), `lower` (ASCII and mixed, bytes >= 0x80 expected unchanged: the oracle applies `lower()` only to the ASCII letters, since D7 refuses non-ASCII names). Check: `python3 -I -X utf8 host/tools/cfg_oracle/gen_unit_vectors.py --update pyrules` prints `pyrules: <n> cases` with `n >= 150`, then `--check pyrules` prints `ok: pyrules <n> cases`.
- [ ] **Step 2:** Write the failing tests in `test_pyrules.cpp` (declared in `tests.h`, listed in the `kTests` table of `main.cpp`, which copies the pattern of `host/test/gcode_rt/main.cpp`: `./cfg_tests [name-substring]`, `int g_fail = 0, g_pass = 0;` defined there): `pyrules_whitespace_set_is_29` (counts `is_py_space(c)` over 0..0x10FFFF: exactly 29; true for 0x09-0x0D, 0x1C-0x1F, 0x20, 0x85, 0xA0, 0x1680, 0x2000-0x200A, 0x2028, 0x2029, 0x202F, 0x205F, 0x3000; false for 0x200B, 0x180E, 0xFEFF), `pyrules_strip_vectors`, `pyrules_indent_counts_code_points_not_bytes` (by hand: `py_indent("\xC2\xA0\xC2\xA0x") == 2`, `py_indent("\tx") == 1`, `py_indent("   ") == 0`, `py_indent("") == 0`, plus the vectors), `pyrules_utf8_valid_vectors`, `pyrules_repr_vectors` (exact cases compared whole; inexact cases only `inexact == true`), `pyrules_ascii_lower_leaves_high_bytes`, `limits_defaults_match_design_13` (the eight numbers above). Write `host/cmake/cfg.cmake` after the pattern of the `ph_gcode_rt` block of `host/CMakeLists.txt:116-157`: `add_library(ph_cfg STATIC src/cfg/pyrules.cpp)` with `target_include_directories(ph_cfg PUBLIC include)` (later tasks append sources to this one list), `add_executable(cfg_tests test/cfg/main.cpp test/cfg/test_pyrules.cpp)` linking `ph_cfg`, `target_include_directories(cfg_tests SYSTEM PRIVATE third_party)`, `target_compile_definitions(cfg_tests PRIVATE CFGT_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/cfg/vectors")`, `add_test(NAME cfg_tests COMMAND cfg_tests)`; every later task adds its test file to the `cfg_tests` list in this file. Add the `include` line and the `cfg_tests` default target. Check: `host/tools/jogelab-test.sh --name cfg --target cfg_tests` fails to compile with `fatal error: ph/cfg/pyrules.h: No such file or directory`.
- [ ] **Step 3:** Implement `pyrules.h`, `pyrules.cpp` and `limits.h` to the signatures above (`// SPDX-License-Identifier: GPL-3.0-only` first line). `is_py_space` is a switch over the 29 values, not a generic table.
- [ ] **Step 4:** Run: `host/tools/jogelab-test.sh --name cfg --target cfg_tests --run './cfg_tests'` then the default run `host/tools/jogelab-test.sh --name cfg`. Expected: after `----- run output -----` seven lines `ok   pyrules_...`/`ok   limits_...` and `<n> passed, 0 failed`; the default run ends with `100% tests passed, 0 tests failed out of 6` (the five old tests, `ratos_diff` counted, plus `cfg_tests`; if the count differs, `ctest -N` on the cluster says why) and the three old programs report the pass counts they had before this task.
- [ ] **Step 5: Commit** "ph_cfg: build wiring, Python string rules, limits, cfg_tests harness".

### Task 5: Paths, the file system seam and its backends (S1, second part)

**Files:**
- Create: `host/include/ph/cfg/path.h`, `host/include/ph/cfg/vfs.h`, `host/include/ph/cfg/dir_backend.h`, `host/src/cfg/path.cpp`, `host/src/cfg/vfs.cpp`, `host/src/cfg/dir_backend.cpp`, `host/test/cfg/test_path.cpp`, `host/test/cfg/test_vfs.cpp`, `host/test/cfg/vectors/unit/paths.jsonl`
- Modify: `host/cmake/cfg.cmake` (sources of `ph_cfg`: `path.cpp`, `vfs.cpp`; new library `ph_cfg_pc` = `dir_backend.cpp` linking `ph_cfg`, because the chip build must not see `<dirent.h>`; `cfg_tests` links `ph_cfg_pc`), `host/tools/cfg_oracle/gen_unit_vectors.py` (section `paths`)
- Test: `host/test/cfg/test_path.cpp`, `host/test/cfg/test_vfs.cpp`

**Interfaces:**
- Consumes: `ph::cfg::Limits` is not used here. Nothing from Task 4 except the harness.
- Produces (`path.h`, posixpath of CPython 3.12.3; notes N3): `std::string py_normpath(std::string_view p);` `std::string py_join(std::string_view a, std::string_view b);` (`b` absolute wins; `a` ending in `/` gets no second slash) `void py_split(std::string_view p, std::string& head, std::string& tail);` `std::string py_dirname(std::string_view p);` `std::string py_abspath(std::string_view p);` (a relative path resolves against the virtual cwd `/`).
- Produces (`vfs.h`, design 5.1 with these changes: P6 of this plan):
  ```cpp
  enum class NodeKind { None, File, Dir };
  enum FsErr : int { kFsOk = 0, kFsNotFound = -1, kFsIsDir = -2, kFsTooBig = -3, kFsIo = -4, kFsExists = -5 };
  class FileSource {
   public:
    virtual ~FileSource() = default;
    virtual NodeKind stat(std::string_view vpath) const = 0;
    virtual bool list(std::string_view vdir, std::vector<std::string>& names) const = 0;  // names only, any order; false if not a directory
    virtual int read(std::string_view vpath, std::string& out, size_t max) = 0;           // kFsOk; kFsNotFound; kFsIsDir; kFsTooBig (out empty, never partial)
  };
  class FileSink {   // atomic by contract, as design 5.1
   public:
    virtual ~FileSink() = default;
    virtual int write_replace(std::string_view vpath, std::string_view data) = 0;
    virtual int copy(std::string_view from, std::string_view to) = 0;
    virtual int rename(std::string_view from, std::string_view to) = 0;   // replaces
    virtual int remove(std::string_view vpath) = 0;
  };
  class MemBackend : public FileSource, public FileSink {   // paths absolute, normalised, relative to the mount
   public:
    void put(std::string_view vpath, std::string data);     // creates the parent directories
    void mkdir(std::string_view vpath);
    /* FileSource and FileSink overrides */
  };
  class Vfs : public FileSource, public FileSink {          // mount table
   public:
    void mount(std::string_view prefix, FileSource* src, FileSink* sink = nullptr);   // longest prefix wins; the backend sees the path below the prefix, starting with '/'
    /* overrides; a path that is a mount prefix, or a directory above one, is a Dir; list() of a directory also names the mount points directly below it */
  };
  ```
  Physical `..` (P6): `Vfs` resolves an absolute path component by component; for `..` the directory being left must exist (`stat` is `Dir`), else the whole path is `kFsNotFound`/`NodeKind::None`; `.` and empty components are skipped; the result is what the backend sees. Copy and rename across two mounts return `kFsIo` (not atomic).
  `class DirBackend : public FileSource, public FileSink { explicit DirBackend(std::string host_root); }` in `dir_backend.h`: vpath `/a/b` is `<host_root>/a/b`; `write_replace` writes `<path>.tmp`, `fsync`, `rename`; symlinks are followed by the OS and are not modelled (class X).

- [ ] **Step 1:** Extend `gen_unit_vectors.py` with section `paths`: ops `normpath`, `dirname`, `split`, `join` (pairs), `abspath` (the generator calls `os.chdir('/')` first) over at least 300 inputs: empty, `.`, `..`, `/`, `//`, `///`, `//a`, `///a//b`, `a/./b/../c/`, `/a/../..`, `../..`, `a/..`, `/..`, trailing slashes, a component named `...`, non-ASCII components; `join` with absolute second, empty first, first ending in `/`. Check: `--update paths` prints `paths: <n> cases`, `n >= 300`; `--check paths` prints `ok`. Spot check by hand: `normpath('//a')` is `//a`, `normpath('///a')` is `/a`, `normpath('/..')` is `/`.
- [ ] **Step 2:** Write the failing tests. `test_path.cpp`: `path_vectors` (all five ops against `paths.jsonl`). `test_vfs.cpp`: `vfs_dotdot_leaves_only_existing_directories` (Mem tree `/v/sub/a.cfg`, `/v/x.cfg`: `stat("/v/sub/../x.cfg") == File`, `stat("/v/nodir/../x.cfg") == None`, `stat("/v/x.cfg/../x.cfg") == None` (a file is not a directory), `stat("/v/sub/../../v/x.cfg") == File`, `stat("/../../v/x.cfg") == File`), `vfs_longest_prefix_wins_and_mount_points_are_dirs` (mounts `/v` and `/v/RatOS`: a file `/v/RatOS/a.cfg` in the second shadows the same name in the first; `stat("/") == Dir`, `stat("/v") == Dir`), `vfs_list_merges_child_mount_points` (`list("/v")` contains `RatOS` once even if the first backend also has a `RatOS` directory), `vfs_read_too_big_is_never_partial` (`read(.., max = size - 1)` returns `kFsTooBig` and `out.empty()`), `vfs_read_directory_is_kFsIsDir`, `memback_sink_operations` (`write_replace`, `copy`, `rename` over an existing file, `remove`, `copy` of a missing file is `kFsNotFound`), `dir_backend_matches_mem_backend` (builds a directory with `mkdtemp`, the same tree in a `MemBackend`, compares `stat`, sorted `list` and `read` for 12 paths including a missing one and a directory; removes the directory). Check: `host/tools/jogelab-test.sh --name cfg --target cfg_tests` fails with `fatal error: ph/cfg/path.h: No such file or directory`.
- [ ] **Step 3:** Implement `path.cpp` (port of the five posixpath functions, notes N3; keep exactly two leading slashes), `vfs.cpp` (`MemBackend` as an ordered map from normalised path to string, directories as a set; `Vfs`), `dir_backend.cpp` (POSIX `stat`, `opendir`, `open`/`read`; refuse a regular read larger than `max` before reading it).
- [ ] **Step 4:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --run './cfg_tests'`; expected: every test line `ok`, `0 failed`. Then the default run: `100% tests passed`.
- [ ] **Step 5: Commit** "ph_cfg: posixpath port, file system seam, Mem/Dir backends, physical dot-dot".

### Task 6: `glob` and `fnmatch` (S1, third part)

**Files:**
- Create: `host/include/ph/cfg/glob.h`, `host/src/cfg/glob.cpp`, `host/test/cfg/test_glob.cpp`, `host/test/cfg/vectors/unit/glob.jsonl`, `host/test/cfg/vectors/unit/fnmatch.jsonl`
- Modify: `host/cmake/cfg.cmake`, `host/tools/cfg_oracle/gen_unit_vectors.py` (sections `glob`, `fnmatch`)
- Test: `host/test/cfg/test_glob.cpp`

**Interfaces:**
- Consumes: `FileSource`, `NodeKind` (Task 5), `py_split`, `py_join` (Task 5), `utf8_decode`, `is_ascii` (Task 4).
- Produces (`glob.h`, namespace `ph::cfg`):
  - `bool glob_has_magic(std::string_view s);` `re.compile('([*?[])').search(s)` (glob.py `has_magic`).
  - `bool fnmatch_case(std::string_view name, std::string_view pattern);` `fnmatch.fnmatchcase`, over code points (`?` is one code point, not one byte); semantics of `fnmatch.translate` of 3.12.3: `*`, `?`, `[seq]`, `[!seq]`, `[]...]` and `[!]...]` (a leading `]` is a member), ranges, a reversed range matches nothing, an unclosed `[` is a literal. Invalid UTF-8 in `name` or `pattern` never matches a wildcard.
  - `std::vector<std::string> glob_match(const FileSource& fs, std::string_view pattern);` `glob.glob(pattern)` of 3.12.3 with `recursive=False` and `include_hidden=False`, results SORTED ascending by bytes (equal to Python's code point order for valid UTF-8, so `-` sorts before `.`); the caller `_resolve_include` of Klipper sorts again (configfile.py:196), so sorting inside makes no difference to the result and the test below proves it. A pattern ending in `/` matches directories only and keeps the slash.
  - `glob_match` uses only `FileSource::stat` and `list`; it never recurses (the directory part is expanded with an explicit work list).

- [ ] **Step 1:** Re-read `/usr/lib/python3.12/glob.py` (`_iglob`, `_glob0`, `_glob1`, `_listdir`, `_iterdir`, `_ishidden`, `has_magic`) and `fnmatch.py` `translate`; write the answers to design U3 into `docs/dev/config-loader-reference-notes.md` section N2 if Task 1 left a gap (Task 1 owns the file; append only). Check: `grep -c '^## N2' docs/dev/config-loader-reference-notes.md` prints `1`.
- [ ] **Step 2:** Extend `gen_unit_vectors.py` with `fnmatch` (a matrix of at least 40 patterns x 12 names, expected from `fnmatch.fnmatchcase`: `*`, `?`, `[abc]`, `[!abc]`, `[]a]`, `[!]a]`, `[a-c]`, `[c-a]`, `[a-]`, `[-a]`, `[`, `a[`, `[]`, `[!]`, `**`, `*.cfg`, `a?c`, `é?`, names with `é`, empty name) and `glob` (cases `{"id", "files": {"/v/...": text}, "dirs": [...], "pattern": "/v/...", "expect": [sorted list]}`; the oracle builds the tree in a temp directory through `common.VRoot` and maps the path back to `/v`; at least 80 cases): `*.cfg`, `?`, `[ab]*`, `[!a]*`, magic in the directory part (`/v/*/x.cfg`, `/v/*/*/x.cfg`), `**` without recursion, a non-magic directory after a magic one, a missing directory, a file used as directory, trailing slash (`/v/sub/` gives `['/v/sub/']`, `/v/x.cfg/` gives `[]`, `/v/*/` gives directories only), hidden files with each of `.*`, `*`, `[.]*`, `.h*`, `?hid`, names `a-b.cfg`, `a.cfg`, `a_b.cfg`, `A.cfg` (order), `é.cfg`, a directory named `x.cfg`. Check: `--update glob`, `--update fnmatch`, then `--check` prints `ok: glob <n> cases` with `n >= 80` and `ok: fnmatch <n> cases` with `n >= 480`.
- [ ] **Step 3:** Write the failing tests in `test_glob.cpp`: `fnmatch_vectors`, `fnmatch_question_mark_matches_one_code_point` (`fnmatch_case("\xC3\xA9", "?")`, not `"??"`), `glob_vectors`, `glob_hidden_rule_depends_on_pattern_dot` (tree `/v/d/.hid`, `/v/d/vis`: `glob_match(fs, "/v/d/.*") == {"/v/d/.hid"}`, `"/v/d/[.]*"` gives `{}`, `"/v/d/*"` gives `{"/v/d/vis"}`: measured on 3.12.3, P1), `glob_sorted_by_codepoint_dash_before_dot` (files `a.cfg`, `a-b.cfg`, `a_b.cfg`, `A.cfg`: result order `A.cfg`, `a-b.cfg`, `a.cfg`, `a_b.cfg`), `glob_trailing_slash_matches_directories_only`, `glob_nonmagic_basename_after_magic_dir_uses_lexists` (`/v/*/x.cfg` lists only directories that contain `x.cfg`; a dangling name counts: `MemBackend` has no symlinks, so the case is a file named `x.cfg` and a directory named `x.cfg`, both match). Add to `cfg_tests`. Check: build fails with `fatal error: ph/cfg/glob.h: No such file or directory`.
- [ ] **Step 4:** Implement `glob.cpp` (the function bodies are Python's, translated; no `std::regex`).
- [ ] **Step 5:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --run './cfg_tests glob && ./cfg_tests fnmatch'`; expected `0 failed` twice. Default run green.
- [ ] **Step 6: Commit** "ph_cfg: glob and fnmatch ports with differential vectors".

### Task 7: The store, the arena and the parser core (S1, reader part one: R9-R16, R27, R28)

**Files:**
- Create: `host/include/ph/cfg/store.h`, `host/include/ph/cfg/reader.h`, `host/src/cfg/store.cpp`, `host/src/cfg/reader.cpp`, `host/test/cfg/result_json.h`, `host/test/cfg/result_json.cpp`, `host/test/cfg/test_parser.cpp`
- Modify: `host/cmake/cfg.cmake` (sources of `ph_cfg`; new `ph_cfg_testkit` = `test/cfg/result_json.cpp`, linking `ph_cfg`, PUBLIC include dir `test/cfg`, `third_party` SYSTEM; `cfg_tests` links it)
- Test: `host/test/cfg/test_parser.cpp`, replaying `host/test/cfg/vectors/reader/parser.jsonl` (Task 2)

**Interfaces:**
- Consumes: Task 4 (`py_strip`, `py_lstrip`, `py_rstrip`, `py_indent`, `ascii_lower`, `is_ascii`, `utf8_valid`, `py_repr_str`, `Limits`), Task 2 vectors (case and result format).
- Produces (`store.h`, namespace `ph::cfg`; design 5.2 as amended, no `std::span`):
  ```cpp
  struct Span { uint32_t off = 0, len = 0; };
  struct Origin { uint16_t file = 0; uint32_t line = 0; };       // index into ConfigStore::files(); true 1-based line
  class Arena {                                                   // chunked; offsets are global
   public:
    using AllocFn = void* (*)(size_t);                            // default: ::operator new (so the G8 counter sees it)
    explicit Arena(AllocFn alloc = nullptr, size_t chunk = 64 * 1024);
    Span put(std::string_view s);                                 // never straddles chunks; a value larger than the chunk gets its own
    std::string_view view(Span s) const;
    size_t bytes() const;                                         // live + orphaned
  };
  struct OptionRec  { Span name; Span value; Origin origin; };    // name lower-cased
  struct SectionRec { Span name; std::vector<OptionRec> opts; Origin origin; };   // name as written
  class ConfigStore {                                             // = RawConfigParser state
   public:
    explicit ConfigStore(const Limits& = Limits{}, Arena::AllocFn = nullptr);
    uint16_t add_file(std::string_view path);                     // appends to files(), returns its index
    const std::vector<std::string>& files() const;
    const std::vector<SectionRec>& sections() const;              // first-appearance order, [DEFAULT] not included
    const SectionRec& defaults() const;
    const SectionRec* find(std::string_view section) const;       // case-sensitive; nullptr for "DEFAULT"
    bool has_section(std::string_view s) const;                   // false for "DEFAULT"
    bool has_option(std::string_view section, std::string_view option) const;   // RawConfigParser.has_option: an EMPTY section name or "DEFAULT" tests [DEFAULT] only; else own options then [DEFAULT]; option lower-cased (ASCII)
    std::optional<std::string_view> get_raw(std::string_view section, std::string_view option) const;   // own, then [DEFAULT]
    void options(std::string_view section, std::vector<std::string_view>& out) const;   // own in order, then [DEFAULT] keys not already present
    std::string_view name_of(const SectionRec&) const;
    std::string_view name_of(const OptionRec&) const;
    std::string_view value_of(const OptionRec&) const;
    SectionRec& open_section(std::string_view name, Origin where);              // existing, new, or defaults() for exactly "DEFAULT"
    void set_value(SectionRec& s, std::string_view lower_name, std::string_view value, Origin where);   // replaces in its FIRST position, else appends
    std::string_view overflow() const;                            // "" or "ph-limit-sections" / "ph-limit-options" / "ph-limit-text"; once set, open_section and set_value store nothing more
    void freeze();                                                // rebuilds the arena from live records only (orphans dropped), rewrites the Spans
    size_t arena_bytes() const;
  };
  ```
  `ConfigStore` is copyable (the autosave state of Task 16 copies one).
- Produces (`reader.h`):
  ```cpp
  struct ParserProfile { bool inline_prefixes = true; };                 // Task 17 adds `strict`
  struct HostIssue { std::string code; Origin where; std::string text; };  // "ph-nonascii-name", "ph-limit-line", "ph-limit-sections", ...
  struct ReadStatus {
    enum Code { Ok, ParsingError, MissingSectionHeader } code = Ok;
    std::string text;               // Python's str(e); empty when Ok
    bool inexact = false;           // the text contains a repr of non-ASCII
    std::vector<HostIssue> host;    // refusals of the host; parsing went on after each
  };
  class ParserCore {                                                     // configparser.RawConfigParser._read, CPython 3.12.3, notes N1
   public:
    ParserCore(ConfigStore&, const Limits&, ParserProfile = {});
    // read_file(StringIO(text), source) for ONE buffer; state (current section, open option, indent) starts empty and ends with the call;
    // `first_line` is the true line number of the buffer's first line (diagnostics only).
    ReadStatus read(std::string_view text, std::string_view source, uint16_t file, uint32_t first_line);
  };
  // ConfigFileReader.append_fileconfig (configfile.py:162-175): empty data returns Ok; every line is cut at its first '#'; then ParserCore::read.
  ReadStatus append_fileconfig(ConfigStore&, const Limits&, std::string_view data, std::string_view source, uint16_t file, uint32_t first_line);
  ```
  Behaviour that the code must carry (each has a named test): the lines of a buffer are separated by `\n` only (no other character is a line break); only the OPEN option accumulates, flushed at the next option, header or the end of the buffer, even when the read stops with an error (`finally: _join_multiline_values()`); the join is `'\n'.join(parts)` then `rstrip()`; a name with a byte >= 0x80 (section or option) is a `HostIssue` `ph-nonascii-name` and is stored as written (option lower-cased by ASCII rules); a line longer than `Limits::max_line_bytes` is a `HostIssue` `ph-limit-line`.
- Produces (test kit, `result_json.h`): `nlohmann::json cfgt::store_sections_json(const ConfigStore&)` (`[{"name", "options": [[k, v], ...]}]`) and `cfgt::store_defaults_json(const ConfigStore&)` (`[[k, v]]`), in the result format of Task 2; `nlohmann::json cfgt::run_parser_case(const nlohmann::json& c)` (one `append_fileconfig` of the case's `main` file text with source = `main`; returns `{"ok", "error": null|{"text"}, "sections", "defaults"}`; texts given as `{"hex": ...}` are decoded; invalid UTF-8 is not valid input here, those cases belong to Task 8).

- [ ] **Step 1:** Re-read `_read` in `/usr/lib/python3.12/configparser.py` (notes N1; the loop is 120 lines) and extend `host/tools/cfg_oracle/gen_reader_vectors.py` only if a rule below has no case in `parser.jsonl`: check `python3 -I -X utf8 host/tools/cfg_oracle/gen_reader_vectors.py --catalogue` still lists the three parser texts at least 3 times, and that `parser.jsonl` has cases with ids containing `tabhash`, `semicolon`, `firstdelim`, `greedy`, `repeat`, `missinghdr`, `emptyname`, `default`, `nonascii`, `crlf`. Missing groups are added to the generator (committed with this task). Check: `--check` prints `ok: <n> cases`.
- [ ] **Step 2:** Write the failing tests in `test_parser.cpp`. Exact values (all measured on CPython 3.12.3 with `strict=False, inline_comment_prefixes=(';','#')` and Klipper's `#` cut, source `x.cfg`):
  - `parser_vectors`: every case of `parser.jsonl`, compared on `ok`, `error.text`, `sections`, `defaults` (the other result fields are compared from Task 8 on).
  - `parser_tab_hash_adds_blank_line_semicolon_does_not`: `"[a]\ng:\n\t# note\n\tx\n"` gives `g` = `"\n\nx"`; `"[a]\ng:\n\t; note\n\tx\n"` gives `"\nx"`; `"[a]\ng:\n  one\n\n  two\n"` gives `"\none\n\ntwo"`.
  - `parser_first_delimiter_wins`: `a = b: c` is `b: c`; `a: b = c` is `b = c`; the option name is right-stripped and lower-cased (`Key Name : v` is `key name`).
  - `parser_header_is_greedy_and_trailing_text_ignored`: `"[a] junk\nk=1\n[b] c]\nx=2\n"` gives sections `a` {k=1} and `b] c` {x=2}; `[ ]` is a section named `" "` (one space, not stripped).
  - `parser_inline_comment_rules`: `"[a]\nk = 1;2\ny: 1 ;2\nz = a #b\n"` after the `#` cut gives `k=1;2`, `y=1`, `z=a`.
  - `parser_repeated_option_keeps_first_position`: `"[a]\nk: 1\nk: 2\nj: 3\nk: 4\n"` gives options `k=4`, `j=3` in that order.
  - `parser_continuation_needs_deeper_indent_than_the_opening_line`: `"[a]\nk: v\n  [b]\n  x: 1\n"` gives one section `a`, `k = "v\n[b]\nx: 1"`.
  - `parser_default_section_is_not_a_section`: `"[DEFAULT]\nd: 1\n[a]\nk: 2\n"` gives defaults `[["d","1"]]`, sections `[{"name":"a","options":[["k","2"]]}]`, and `store.has_option("a","d")`, `store.has_option("","d")`, `store.has_option("DEFAULT","d")` true, `store.has_option("missing","d")` false; `options("a")` is `k, d`.
  - `parser_error_missing_header_text_and_midbuffer_state`: `"k: v\n"` gives `MissingSectionHeader` with text `File contains no section headers.\nfile: 'x.cfg', line: 1\n'k: v\n'`; the mid-buffer case (state reset after an include) is the include case of Task 8, `include_option_after_include_is_no_section_header`.
  - `parser_error_parsing_errors_collects_every_bad_line`: `"[a]\njunk\nk: v\nmore\n"` gives `ParsingError` with text `Source contains parsing errors: 'x.cfg'\n\t[line  2]: 'junk\n'\n\t[line  4]: 'more\n'` (the repr keeps the trailing `\n` of every line; only a final line without a newline would lack it: the buffer's last line is `more\n`, the empty string after it is not a line); `"[a]\n= x\nk: 1\n"` gives `Source contains parsing errors: 'x.cfg'\n\t[line  2]: '= x\n'`.
  - `parser_nonascii_name_is_host_issue_and_parsing_continues`: `"[\xC3\xA9]\nk: 1\n"` loads section `é` and returns one `HostIssue` `ph-nonascii-name` with `where.line == 1`; an option `\xC3\x89x: 1` is stored as `\xC3\x89x` (ASCII-lower leaves the high bytes) with a second issue.
  - `limit_sections_over_max_is_overflow`, `limit_options_over_max_is_overflow`, `limit_line_over_max_is_host_issue`, `limit_arena_over_max_is_overflow`: each with a `Limits` whose one field is tiny (`max_sections = 2` and three sections; `max_options = 2`; `max_line_bytes = 8` and a 9-byte line; `max_arena_bytes = 64` and 80 bytes of value text): `overflow()` equals `ph-limit-sections`, `ph-limit-options`, `ph-limit-text`; the line limit is a `HostIssue` `ph-limit-line`; parsing continues to the end of the buffer without storing more (a later parse error is still reported).
  - `store_freeze_drops_orphans_and_keeps_order`: set `k` three times, `freeze()`, `arena_bytes()` equals the byte count of live names and values, `sections()` and `options` unchanged.
  Add to `cfg_tests`. Check: build fails with `fatal error: ph/cfg/store.h: No such file or directory`.
- [ ] **Step 3:** Implement `store.cpp` (Arena as a vector of `{base, size, data}` chunks with `view` by `upper_bound` on `base`; one `std::unordered_map<std::string, uint32_t>` for section lookup rebuilt after `freeze`; options scanned linearly) and `reader.cpp` (`ParserCore::read` is a port of the loop quoted in step 1, one pass over `text`, no `std::string` per line except the open value; no recursion; no exceptions). The inline-comment search is the nested `while` of `_read` ported literally (a prefix preceded by non-whitespace is skipped and the next occurrence is tried).
- [ ] **Step 4:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --run './cfg_tests parser && ./cfg_tests limit && ./cfg_tests store'`; expected `0 failed` and `ok` lines for the 15 tests above. Default run green.
- [ ] **Step 5: Commit** "ph_cfg: config store, arena and the configparser core with differential vectors".

### Task 8: Includes, the file reader, diagnostics and `load_main_config` without the autosave (S1 completed: R1-R8, R29, R30; gate G1 for the reader)

**Files:**
- Create: `host/include/ph/cfg/diag.h`, `host/include/ph/cfg/loader.h`, `host/src/cfg/loader.cpp`, `host/test/cfg/test_include.cpp`, `host/tools/cfg_diff.cpp`, `host/test/cfg/compare.h`, `host/test/cfg/compare.cpp`
- Modify: `host/test/cfg/result_json.h` and `host/test/cfg/result_json.cpp` (add `run_reader_case`, `result_json`), `host/cmake/cfg.cmake` (sources; `ph_cfg_testkit` gets `compare.cpp`; new `cfg_diff` executable from `tools/cfg_diff.cpp` + `tools/alloc_count.cpp` linking `ph_cfg_pc` and `ph_cfg_testkit`, not in ctest), `host/tools/jogelab-build.sbatch` (nothing: `cfg_diff` is built by `--target cfg_diff`)
- Test: `host/test/cfg/test_include.cpp`; vectors `host/test/cfg/vectors/reader/include.jsonl` and `parser.jsonl` (Task 2)

**Interfaces:**
- Consumes: Tasks 4-7 (`FileSource`, `glob_match`, `glob_has_magic`, `py_dirname`, `py_join`, `py_abspath`, `utf8_valid`, `py_repr_str`, `append_fileconfig`, `ConfigStore`, `Limits`).
- Produces (`diag.h`; design 5.2 plus `inexact`, P7):
  ```cpp
  enum class Sev { Error, Block, Warn, Note };
  struct Diag { Sev sev = Sev::Error; std::string code; std::string klipper_text; std::string text;
                Origin where; std::string section, option; bool klipper_first = false; bool inexact = false; };
  struct LoadReport {
    std::vector<Diag> diags;
    void add(Diag d);                 // the first Error with a non-empty klipper_text, in add order, gets klipper_first
    bool loaded() const;              // no Error
    bool startable() const;           // no Error and no Block (Task 12 refines it with waivers)
    const Diag* klipper_first() const;
  };
  ```
  Codes of this task (Error unless noted; `klipper_text` is Python's text, `text` equals it, host-only codes have an empty `klipper_text` and a `[host] ` prefix in `text`): `file.open`, `include.missing`, `include.recursive`, `parse.errors`, `parse.no-section-header`, `ph-limit-file`, `ph-limit-files`, `ph-limit-depth`, `ph-limit-glob`, `ph-limit-line`, `ph-limit-sections`, `ph-limit-options`, `ph-limit-text`, `ph-nonascii-name`.
- Produces (`loader.h`):
  ```cpp
  struct LoadOptions { Limits limits; };
  struct Loaded {
    std::shared_ptr<const ConfigStore> config;      // regular text, includes flattened (Task 9 appends the autosave to it)
    std::shared_ptr<const ConfigStore> autosave;    // null until Task 9
    std::string top_text;                           // top file as read_config_file returns it
    std::vector<std::string> warnings;              // the autosave corruption strings (Task 9)
    LoadReport report;
  };
  enum ReadCode { kReadOk = 0, kReadOpenFailed = 1, kReadTooBig = 2 };
  // configfile.py:148-157: strict UTF-8 (CPython `open(f, 'r')` under -X utf8), universal newlines (\r\n and lone \r become \n), then replace('\r\n','\n')
  int read_config_file(FileSource&, std::string_view vpath, const Limits&, std::string& data);
  // configfile.py:187-232 for one top file; false when any Error was added to `report`. Explicit stack, no recursion.
  bool build_fileconfig_with_includes(FileSource&, std::string_view data, std::string_view filename, ConfigStore&, LoadReport&, const Limits&);
  Loaded load_main_config(FileSource&, std::string_view main_path, const LoadOptions& = {});
  ```
  `load_main_config` here treats the whole top text as regular text (Task 9 splits the autosave block off first). After a reader error the walk goes on with the next include (collect-all, R29): the missing, unreadable and recursive include are Errors and the include is skipped; a `ParsingError` of one buffer does not stop the others; every Error appended in read order, the first K-class one flagged. `Origin.line` is the true line (the include line itself is in no buffer; the buffer after it starts on the next line).
  Include resolution (`_resolve_include`): `spec = header[8:].strip()` only for a header (`SECTCRE.match` on the cut, UNSTRIPPED line) that starts with `include ` (one space); `include_glob = py_join(py_dirname(filename), spec)`; matches = `glob_match`; none and `!glob_has_magic(include_glob)` is `Include file '<include_glob>' does not exist` (the unnormalised joined text); each match read and parsed in order; `visited` holds `py_abspath(filename)` of the files on the stack (`Recursive include of config file '<filename>'`, raw filename, removed on leaving).
- Produces (test kit): `nlohmann::json cfgt::run_reader_case(const nlohmann::json& c)` (the Task 2 case: files into a `MemBackend`, `load_main_config(main)`, result in the Task 2 format: `ok`, `error {class, text}` = the first Error (`class` is derived from the code: `parse.errors` is `ParsingError`, `parse.no-section-header` is `MissingSectionHeaderError`, the others `Error`), `files` = `store.files()` in read order, `sections`, `defaults`, `autosave` `{"found": false, "sections": [], "defaults": []}`, `warnings` `[]`, `raw_config`; on `ok=false` the lists are `[]`), and `cfgt::compare_result(expected, actual, fields) -> Mismatch` in `compare.h` (E0 equality of the named fields; `error.class` is not compared, X class; when the actual first Error is host-only the verdict is `HostRefused` and the case is counted, not failed). `cfg_diff` commands: `cfg_diff reader <jsonl>...` replays case files, `cfg_diff chains <golden-dir> <chains-dir>` replays real chains (Task 3 outputs); both print one line `class counts: exact=<n> host-refused=<n> inexact=<n> mismatch=<n>` and exit 1 on any mismatch.

- [ ] **Step 1:** Write the failing tests in `test_include.cpp` (expected values measured with Klipper's own `ConfigFileReader` on 3.12.3 over the virtual root `/v`):
  - `include_vectors`: `include.jsonl` and `parser.jsonl` through `run_reader_case`, fields `ok`, `error.text`, `files`, `sections`, `defaults`, `raw_config`.
  - `include_option_after_include_is_no_section_header`: main `"[a]\nk: 1\n[include sub.cfg]\nx: 2\n[b]\n"`, `sub.cfg` `"[c]\n"`: error text `File contains no section headers.\nfile: '/v/main.cfg', line: 1\n'x: 2\n'`; with collect-all the `[c]` of `sub.cfg` is still read (`files` is `/v/main.cfg`, `/v/sub.cfg`).
  - `include_diamond_reads_twice_later_wins`: main includes `b.cfg` then `c.cfg`, both include `d.cfg` (`[d] k: 0`): `files` is `/v/main.cfg /v/b.cfg /v/d.cfg /v/c.cfg /v/d.cfg`; sections in order `d, b, c`.
  - `include_glob_order_dash_before_dot`: `g/a.cfg` (`[a]`, `v: 1`) and `g/a-b.cfg` (`[a]`, `v: 2`) with `[include g/*.cfg]` then `[z]`: read order `g/a-b.cfg`, `g/a.cfg`; the later file wins (`v` is the value of `a.cfg`).
  - `include_recursive_text_names_raw_filename`: main includes `a.cfg`, `a.cfg` includes `main.cfg`: `Recursive include of config file '/v/main.cfg'`.
  - `include_missing_nonmagic_is_error_but_empty_magic_is_fine`: `[include nodir/x.cfg]` gives `Include file '/v/nodir/x.cfg' does not exist`; `[include nodir/*.cfg]` loads with no error.
  - `include_directory_is_unable_to_open`: `[include sub]` with a directory `/v/sub` gives `Unable to open config file /v/sub`.
  - `include_indented_header_is_continuation_text`: `"[a]\nk: 1\n  [include x.cfg]\n"` gives `k = "1\n[include x.cfg]"`, `files` is only the main file; `[include  x.cfg ]` (two spaces, trailing space) includes `x.cfg`.
  - `include_header_with_dotdot_goes_through_physical_resolution`: `[include sub/../x.cfg]` loads; `[include nodir/../x.cfg]` gives `Include file '/v/nodir/../x.cfg' does not exist` (P6).
  - `read_universal_newlines_cr_cr_lf_is_two_newlines`: file bytes `"[a]\r\rk: 1\r\n"` reads as `"[a]\n\nk: 1\n"` (`read_config_file`); `"a\rb"` is `"a\nb"`.
  - `read_invalid_utf8_is_unable_to_open`: bytes `"[a]\nk: \xFF"` give `Unable to open config file /v/main.cfg`, `ok == false`; a file with a NUL byte and one with U+0085 inside a value load (only `\n` splits lines); BOM: `"\xEF\xBB\xBF[a]\n"` gives `parse.no-section-header` with `inexact == true`.
  - `collect_all_continues_after_missing_include`: main `"[include nope.cfg]\n[include ok.cfg]\n"` with a good `ok.cfg` gives exactly one Error (`include.missing`, `klipper_first == true`) and the sections of `ok.cfg` are present; with a `ok.cfg` that is itself a missing-header error, two Errors in read order, only the first flagged.
  - `limit_file_over_max_is_ph_limit_file`, `limit_files_read_over_max`, `limit_include_depth_17_chain_is_ph_limit_depth` (a chain `f1` includes `f2` ... `f17`, `Limits::max_include_depth = 16`, default limits: Error `ph-limit-depth`, `klipper_text` empty, `text` starts `[host] `), `limit_glob_matches_over_max`: each with the one limit lowered (file 40 bytes max; 3 files max; depth 2; glob 2) except the depth case which uses the default 16.
  - `diag_klipper_first_is_first_klipper_class_error`: a `[host]` error added before a Klipper one does not take the flag.
  Add to `cfg_tests`. Check: build fails with `fatal error: ph/cfg/diag.h: No such file or directory`.
- [ ] **Step 2:** Implement `diag.h`, `loader.h`, `loader.cpp` (the walker keeps a `std::vector<Frame>`; a `Frame` owns its file text, the cut lines of the current buffer joined in a `std::string`, the buffer's first true line, the sorted matches of the include being processed and the index of the next one), `result_json.cpp` additions, `compare.{h,cpp}` and `cfg_diff.cpp` (arguments, the class counts, exit status).
- [ ] **Step 3:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --target cfg_diff --run './cfg_tests include && ./cfg_tests read && ./cfg_tests limit && ./cfg_tests collect && ./cfg_tests diag && ./cfg_diff reader $HOSTSRC/test/cfg/vectors/reader/parser.jsonl $HOSTSRC/test/cfg/vectors/reader/include.jsonl'`; expected `0 failed` for each test group and `class counts: exact=<n> host-refused=0 inexact=<k> mismatch=0` with `n + k` equal to the case count of the two files. Default run green.
- [ ] **Step 4:** Real chains (G1, first part): `cfg_diff chains` needs the Task 3 outputs on the cluster. Run `host/tools/jogelab-test.sh --name cfg --target cfg_diff --run './cfg_diff chains $HOSTSRC/test/cfg/golden/chains $HOSTSRC/test/cfg/ref/chains'` (`jogelab-test.sh` copies both gitignored directories). Expected: one line per chain `<name>: ok files=<n> sections=<n> options=<n>` for every entry of `corpus.json` whose Klipper result is `ok`, and for a chain whose Klipper result is an error the same error text; final `class counts: ... mismatch=0`. `baseline` and `owner` print `files=23 sections=236 options=587`.
- [ ] **Step 5: Commit** "ph_cfg: include walker, config file reader, diagnostics, load_main_config without autosave, cfg_diff"

### Task 9: Autosave: find, strip duplicates, merge (S2, R17-R19)

**Files:**
- Create: `host/include/ph/cfg/autosave.h`, `host/src/cfg/autosave_read.cpp`, `host/test/cfg/test_autosave.cpp`
- Modify: `host/src/cfg/loader.cpp` (`load_main_config` splits the block first), `host/cmake/cfg.cmake`, `host/test/cfg/result_json.cpp` (the `autosave` and `warnings` fields)
- Test: `host/test/cfg/test_autosave.cpp`, vectors `host/test/cfg/vectors/reader/autosave.jsonl` (Task 2)

**Interfaces:**
- Consumes: Task 8 (`load_main_config`, `build_fileconfig_with_includes`, `append_fileconfig`, `Loaded`, `LoadReport`), Task 7 (`ConfigStore::has_option`), Task 4 (`py_rstrip`, `py_strip`, `py_isspace` through `utf8_decode` + `is_py_space`).
- Produces (`autosave.h`):
  ```cpp
  constexpr std::string_view kAutosaveHeader = "\n#*# <---------------------- SAVE_CONFIG ---------------------->\n#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n";   // configfile.py:239-243
  struct AutosaveSplit {
    std::string regular;      // regular_data
    std::string autosave;     // "" means falsy: corrupt. No header and no corruption gives "\n\n".
    int warning = 0;          // 0 none; 1 "Can't read autosave from config file - autosave state corrupted"; 2 "... - modifications after header"
  };
  AutosaveSplit find_autosave_data(std::string_view data);                    // configfile.py:254-276
  std::string strip_duplicates(std::string_view data, const ConfigStore& fileconfig);   // configfile.py:277-300, its own tokenizer
  extern const char* const kAutosaveWarningText[3];                           // [1], [2] as above
  ```
  `load_main_config` (configfile.py:301-313): read top text; `find_autosave_data`; regular text through `build_fileconfig_with_includes` into `config`; `strip_duplicates(autosave, config)`; `autosave` store = `append_fileconfig` of the stripped text with source = the TOP file name (an error inside the block names the top file, line numbers relative to the `"\n...\n"` text); then the same text appended to `config` with source `*AUTOSAVE*`. `Loaded::autosave` is always set (empty store when there is no block); `Loaded::warnings` holds the warning text when `warning != 0`; both K-class warnings are `Sev::Warn` diags with code `autosave.corrupt` / `autosave.modified`.

- [ ] **Step 1:** Write the failing tests (values measured with `ConfigAutoSave` of `configfile.py` on 3.12.3; `H` is `kAutosaveHeader`, `blk` is `H + "#*# [a]\n#*# k = 9\n"`):
  - `autosave_vectors`: `autosave.jsonl` through `run_reader_case`, fields `ok`, `error.text`, `sections`, `defaults`, `autosave`, `warnings`.
  - `autosave_find_return_values`: `find_autosave_data("[a]\n")` is regular `"[a]\n"`, autosave `"\n\n"`, warning 0; `"[a]\n" + H` is the same pair; `"[a]\n" + H + "#*# [a]\n#*# k = 9\n#*#\n"` is autosave `"\n[a]\nk = 9\n\n"` (the tail is stripped, its three lines lose their first four characters, the bare `#*#` line becomes an empty line, and the result is joined with a leading and a trailing empty element); a block followed by `junk` is warning 2 with autosave `""` and regular = the whole text; `"#*#x"` as a tail line is warning 2.
  - `autosave_header_on_first_line_is_regular_text`: the text `blk` without its leading newline loads with zero sections and warning 1 (the `"\n#*# "` rule fires inside the "regular" part).
  - `autosave_no_header_but_marker_line_is_corrupt`: `"[a]\nk: 1\n#*# x\n"` gives section `a` {k=1}, warning 1, autosave store empty.
  - `autosave_block_loses_to_regular_value_silently`: `"[a]\nk: 1\nj: 2\n" + blk` gives config `a` {k=1, j=2} (`k = 9` is commented out), autosave store has section `a` with NO options, no warning.
  - `autosave_parse_error_names_top_file`: `"[a]\nk: 1\n" + blk + "#*# [t\n"` gives `Source contains parsing errors: '/v/main.cfg'\n\t[line  4]: '[t\n'` (the block text is `"\n[a]\n#k = 9\n[t\n"` after `strip_duplicates`, so `[t` is line 4; the file named is the top file, not `*AUTOSAVE*`).
  - `autosave_junk_after_block_is_a_regular_parse_error`: `"[a]\nk: 1\n" + blk + "junk\n"` gives `Source contains parsing errors: '/v/main.cfg'\n\t[line  9]: 'junk\n'`.
  - `strip_duplicates_tokenizer_cases`: with a store of `"[a]\nmy-opt: 1\nk: 2\n"`, `strip_duplicates("[a]\nmy-opt = 3\n  cont\nk = 4;x\n[a] junk\nk = 5\n[b]\nk: 1\n", store)` is `"[a]\nmy-opt = 3\n  cont\n#k = 4;x\n[a] junk\nk = 5\n[b]\nk: 1\n"` (the field of `my-opt` is `my`, absent: kept; `k = 4;x` duplicates `k`: commented, with the `;` inside the line; `[a] junk` makes the section `a] jun` (`pruned_line[1:-1].strip()`), so `k = 5` is not a duplicate); a duplicate field's indented continuation lines are commented too; a blank or comment-only line changes no state.
  - `strip_duplicates_empty_section_name_tests_defaults`: store `"[DEFAULT]\nd: 1\n[ ]\nq: 1\n"`, text `"[ ]\nd = 5\nnew = 6\n"` becomes `"[ ]\n#d = 5\nnew = 6\n"` (`[ ]` strips to `''`, `has_option('', 'd')` tests only `[DEFAULT]`); the loaded config has section `" "` with options `d=1` (from DEFAULT), `q=1`, `new=6`, and the autosave store has section `" "` with `new=6` only.
  - `autosave_default_section_in_block_leaves_autosave_sections_empty`: block `"#*# [DEFAULT]\n#*# x = 1\n"` adds `x` to the defaults of `config` and `Loaded::autosave->sections()` is empty (so `check_unused`, Task 10, does not exempt `x`).
  Add to `cfg_tests`. Check: build fails with `fatal error: ph/cfg/autosave.h: No such file or directory`.
- [ ] **Step 2:** Implement `autosave_read.cpp`: `find_autosave_data` and `strip_duplicates` ported line by line (the comment regex `[#;].*$` is `find_first_of("#;")`; the field regex `[^A-Za-z0-9_].*$` cuts at the first byte outside that set; `pruned_line[0].isspace()` and `[1:-1]` work on code points through `utf8_decode`), and the `load_main_config` change.
- [ ] **Step 3:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --target cfg_diff --run './cfg_tests autosave && ./cfg_tests strip && ./cfg_tests include && ./cfg_diff reader $HOSTSRC/test/cfg/vectors/reader/autosave.jsonl && ./cfg_diff chains $HOSTSRC/test/cfg/golden/chains $HOSTSRC/test/cfg/ref/chains'`; expected `0 failed`, `mismatch=0` for both `cfg_diff` calls (the chains now compare the `autosave` and `warnings` fields too: the stored `owner` chain has an autosave block). Default run green.
- [ ] **Step 4: Commit** "ph_cfg: autosave find, strip duplicates, merge, with differential vectors"

### Task 10: `PyVal`, `ConfigWrapper`, the access tracker, deprecations and `check_unused` (S3, R20-R25)

**Files:**
- Create: `host/include/ph/cfg/pyval.h`, `host/include/ph/cfg/wrapper.h`, `host/include/ph/cfg/validate.h`, `host/src/cfg/pyval.cpp`, `host/src/cfg/wrapper.cpp`, `host/src/cfg/validate.cpp`, `host/test/cfg/test_wrapper.cpp`, `host/tools/cfg_oracle/oracle_wrapper.py`, `host/test/cfg/vectors/unit/wrapper.jsonl`
- Modify: `host/cmake/cfg.cmake`, `host/test/cfg/result_json.{h,cpp}` (`pyval_to_json`, `pyval_from_json`, `pynum_from_json`), `host/tools/cfg_oracle/gen_unit_vectors.py` (section `wrapper`)
- Test: `host/test/cfg/test_wrapper.cpp`

**Interfaces:**
- Consumes: Task 7 (`ConfigStore`: `has_option`, `get_raw`, `options`, `sections`, `find`), Task 8 (`LoadReport`, `Diag`), Task 4 (`py_strip`, `ascii_lower`, `py_repr_str`), `ph::gc::py_int`, `py_float`, `py_float_repr`, `py_int_repr` (`host/include/ph/gcode_rt/py_num.h`; `cfg.cmake` adds `src/gcode_rt/py_num.cpp` to the sources of `ph_cfg` directly instead of linking `ph_gcode_rt`, so `ph_cfg` stays free of kjinja; step 3 checks that `py_num.cpp` includes nothing but `py_num.h` and the standard library).
- Produces (`pyval.h`; design 5.4 as amended there):
  ```cpp
  struct PyVal {
    enum class Kind { None, Bool, Int, Float, Str, Tuple };
    Kind kind = Kind::None; bool b = false; int64_t i = 0; double f = 0; std::string s; std::vector<PyVal> t;
    static PyVal none(); static PyVal boolean(bool); static PyVal integer(int64_t); static PyVal real(double);
    static PyVal str(std::string); static PyVal tuple(std::vector<PyVal>);
    std::string repr() const;      // Python repr: None, True, 12, 0.0, 'text', (1, 'a'), (1,)
    std::string to_str() const;    // Python str(): a str is itself, everything else as repr
    bool same_as(const PyVal&) const;   // type-exact: integer(0) is not same_as real(0.0); nan same_as nan. NOT Python's ==.
  };
  using Dflt = std::optional<PyVal>;          // nullopt = Klipper's `sentinel` (required); PyVal::none() = None
  struct PyNum { bool is_float = false; int64_t i = 0; double f = 0; static PyNum integer(int64_t); static PyNum real(double); std::string to_str() const; };
  int py_num_cmp(const PyVal& v /*Int or Float*/, const PyNum& n);   // -1, 0, 1 exact for int vs float (no double rounding of an int64); 2 when unordered (nan): every Python comparison with nan is false
  ```
- Produces (`wrapper.h`; design 5.4 with the changes above):
  ```cpp
  struct ConfigError : std::runtime_error { using std::runtime_error::runtime_error; };   // what() == str(e); configparser.Error
  class AccessTracker {                                    // insertion-ordered dict; re-assigning a key keeps its first position
   public:
    void note(std::string_view section, std::string_view option, PyVal v);   // keys lower-cased (ASCII)
    const std::vector<std::pair<std::pair<std::string, std::string>, PyVal>>& items() const;
    bool contains(std::string_view section_lower, std::string_view option_lower) const;
    void clear();
  };
  class DeprecationLog {                                   // PrinterConfig.runtime_warning / deprecate (configfile.py:499-519)
   public:
    struct Warning { std::string type; std::string message; std::string section, option; std::optional<std::string> value; };
    void runtime_warning(std::string msg);
    void deprecate(std::string section, std::string option, std::optional<std::string> value, std::string msg);   // same key and same msg: no change; same key, new msg: replaced IN PLACE
    const std::vector<Warning>& status_warnings() const; // runtime warnings, then the deprecation records in dict order
  };
  enum class ElemKind { Str, Int, Float };
  class ConfigWrapper {
   public:
    ConfigWrapper(const ConfigStore&, AccessTracker&, std::string section, DeprecationLog* dep = nullptr);
    const std::string& get_name() const;
    PyVal get(std::string_view option, const Dflt& d = std::nullopt, bool note_valid = true);
    PyVal getint(std::string_view option, const Dflt& d = std::nullopt, std::optional<PyNum> minval = {}, std::optional<PyNum> maxval = {}, bool note_valid = true);
    PyVal getfloat(std::string_view option, const Dflt& d = std::nullopt, std::optional<PyNum> minval = {}, std::optional<PyNum> maxval = {},
                   std::optional<PyNum> above = {}, std::optional<PyNum> below = {}, bool note_valid = true);
    PyVal getboolean(std::string_view option, const Dflt& d = std::nullopt, bool note_valid = true);
    // choices: (key, mapped value) in order; keys are Str or Int (`type(list(choices.keys())[0]) == int` picks getint, else get); a None key is allowed (restart_method)
    PyVal getchoice(std::string_view option, const std::vector<std::pair<PyVal, PyVal>>& choices, const Dflt& d = std::nullopt, bool note_valid = true);
    PyVal getlists(std::string_view option, const Dflt& d, const std::vector<std::string>& seps, std::optional<int> count, ElemKind elem, bool note_valid = true);   // a tuple, nested once per extra separator
    PyVal getlist(std::string_view option, const Dflt& d = std::nullopt, std::string sep = ",", std::optional<int> count = {}, bool note_valid = true);   // getintlist, getfloatlist alike
    ConfigWrapper getsection(std::string_view section) const;
    bool has_section(std::string_view section) const;
    std::vector<ConfigWrapper> get_prefix_sections(std::string_view prefix) const;      // sections() order, startswith
    std::vector<std::string> get_prefix_options(std::string_view prefix) const;         // options(section) order, [DEFAULT] keys included
    void deprecate(std::string_view option, std::optional<std::string> value = {});
    Origin where(std::string_view option) const;                                         // host-side messages only
  };
  ```
  Getter semantics are `_get_wrapper` (configfile.py:29-60) exactly: a missing option (and a missing section) with no default is `Option '%s' in section '%s' must be specified`; with a default, the DEFAULT OBJECT is returned unchanged and recorded unchanged when `note_valid and default is not None`; a parser failure that is not a `ConfigError` is `Unable to parse option '%s' in section '%s'`; the value is recorded BEFORE the bound checks; bounds in the order min, max, above, below with `must have minimum of %s`, `must have maximum of %s`, `must be above %s`, `must be below %s`, `%s` being `PyNum::to_str()` of the caller's number; `getboolean` is configparser's table (`1 yes true on` / `0 no false off`, case-insensitive; else "Unable to parse"); `getint` and `getfloat` use `ph::gc::py_int` / `py_float` (the documented deviations are inherited and listed in the README of Task 18); `getlists` follows configfile.py:87-106 (the separators are applied from the LAST one inward, so `('=', ',')` splits on `,` first; parts are stripped; nested levels drop empty parts; each element is parsed before the count is checked; `count` only at the innermost level; errors `Option '%s' in section '%s' must have %d elements`); `getchoice` errors `Choice '%s' for option '%s' in section '%s' is not a valid choice` (also for a default that is not a key; the tracker holds the inner value, not the mapped result).
- Produces (`validate.h`):
  ```cpp
  struct SettingEntry { std::string section, option; PyVal value; };     // phase 2 replaces the strings by indexes
  // ConfigValidate.check_unused (configfile.py:430-458). `objects`: names of the registered printer objects exactly as registered (NOT lower-cased: Klipper tests `section.lower() in valid_sections`, so an object registered with capitals never matches). Errors are all collected, the first flagged K-class; settings are built (from the tracker's own items, not the merged copy) only when there is no Error.
  void check_unused(const ConfigStore& config, const AccessTracker& tracker, const ConfigStore& autosave,
                    const std::set<std::string>& objects, LoadReport& report, std::vector<SettingEntry>& settings);
  ```
  The autosave exemption iterates `autosave.sections()` and `options(section)` of the AUTOSAVE store only (configfile.py:425-427); `[DEFAULT]` keys of the block are therefore not exempt.
- Produces (test kit): `pyval_to_json` / `pyval_from_json`: `{"none": true}`, `{"bool": true}`, `{"int": "-12"}`, `{"float": "0.0"}` (the repr text, so `0` and `0.0` differ and `nan`, `inf` survive), `{"str": "..."}`, `{"tuple": [...]}`; `PyNum` is `{"int": "0"}` or `{"float": "0.0"}`. nlohmann's `==` treats 0 and 0.0 as equal, so no getter result is ever compared as a bare JSON number.
- Oracle case format (`wrapper.jsonl`): `{"id", "cfg": <text of one file>, "autosave": <block text or "">, "objects": [names], "calls": [{"section", "op": "get|getint|getfloat|getboolean|getchoice|getlists|has_section|prefix_options|deprecate", "option", "default": <PyVal json> | {"required": true}, "minval", "maxval", "above", "below": <PyNum json> | null, "choices": [[key, value], ...], "seps": [...], "count": int | null, "elem": "str|int|float", "note": bool, "value": <for deprecate>}], "expect": {"results": [{"ok": true, "value": <PyVal json>} | {"ok": false, "error": text}], "tracker": [[section, option, <PyVal json>], ...], "warnings": [...], "check": {"ok": bool, "error": text | null, "settings": [[section, option, <PyVal json>], ...]}}}`. `oracle_wrapper.py` builds the file config with Klipper's `ConfigFileReader.build_fileconfig`, the autosave store as `ConfigAutoSave.load_main_config` does, runs the calls through the real `ConfigWrapper` and `ConfigValidate.check_unused` with `common.FakePrinter` (`lookup_objects()` returns the case's `objects`; `lookup_object('configfile')` returns a real `PrinterConfig` for `deprecate`).

- [ ] **Step 1:** Write `oracle_wrapper.py` and the generator section `wrapper` with at least 220 hand-written cases (invented section and option names): every getter with and without default; `note` false; defaults of each type (`int 0` for `getfloat`, `None`, a string, a tuple for `getlist`); ints with underscores (`1_0`), signs, `0x10`, `1e3`, `5.0` for `getint`, empty, spaces; floats `nan`, `inf`, `-inf`, `1e400`, `.5`, `5.`; booleans in every spelling and `maybe`; each bound alone, each equal to the value (`minval` equal passes, `above` equal fails), int bound vs float bound (`minval=0` vs `minval=0.0`); `nan` with all four bounds; choices with str keys, int keys, a None key with default None, a default not in the choices; `getlists` with one and two separators, empty value, whitespace value, empty parts, count right and wrong, int and float elements with one bad element before a count error; a missing section; `[DEFAULT]` options visible in `get`; `prefix_options` order with `[DEFAULT]` keys; `check_unused` cases (unknown section, unknown option, an option only in the autosave block, a `[DEFAULT]` option of the block, an object registered with a capital letter, two errors present: first one only in Klipper, section name lower-cased in the text); deprecation sequences (same message twice, a changed message). Check: `python3 -I -X utf8 host/tools/cfg_oracle/gen_unit_vectors.py --update wrapper` prints `wrapper: <n> cases` with `n >= 220`; `--check wrapper` prints `ok`; by hand: the case `getfloat default int 0` has result `{"int": "0"}` and tracker entry `{"int": "0"}`.
- [ ] **Step 2:** Write the failing tests in `test_wrapper.cpp`: `getter_vectors` (all of `wrapper.jsonl`: results, tracker, warnings, check), `getter_default_object_kept_int_zero` (`getfloat("x", PyVal::integer(0))` on a section without `x` returns `kind == Int`, `repr() == "0"`, and the tracker holds `Int 0`), `getter_default_none_is_returned_but_not_recorded`, `getter_records_before_bounds` (`x: 5`, `maxval = 1`: throws `Option 'x' in section 'a' must have maximum of 1` and the tracker already holds `Int`/`Float 5`), `getter_nan_passes_bounds` (`x: nan`, `getfloat` with minval 0, maxval 1, above 0, below 1 returns nan, no throw), `getter_bound_text_int_vs_float` (`minval = PyNum::integer(0)` prints `must have minimum of 0`, `PyNum::real(0.0)` prints `0.0`, `PyNum::real(0.5)` `0.5`), `getter_list_count_error_records_nothing` (`getlist("l", {}, ",", 2)` on `l: a, b, c` throws `Option 'l' in section 'a' must have 2 elements`, tracker empty), `getlists_two_separators_split_comma_first` (`"a=1, b=2"` with seps `{"=", ","}` count 2 gives `(('a','1'),('b','2'))`, `repr()` `(('a', '1'), ('b', '2'))`), `getchoice_int_keys_use_getint`, `getchoice_none_key_default_none`, `has_option_missing_section_is_must_be_specified`, `prefix_options_include_defaults`, `tracker_reassign_keeps_first_position`, `check_unused_errors_and_exemptions`, `check_unused_object_names_are_not_lowercased`, `check_unused_builds_settings_only_without_error`, `deprecate_changed_message_replaces_in_place`, `py_num_cmp_exact_int_vs_float` (`INT64_MAX` vs `9.223372036854775807e18`: the double is 2^63, so the int is less; `-1` vs `-0.0` is -1; nan gives 2). Add to `cfg_tests`. Check: build fails with `fatal error: ph/cfg/pyval.h: No such file or directory`.
- [ ] **Step 3:** Implement `pyval.cpp`, `wrapper.cpp`, `validate.cpp` and the testkit JSON helpers; first run `grep -n '#include' host/src/gcode_rt/py_num.cpp` (expected: `ph/gcode_rt/py_num.h` and standard headers only; if kjinja appears, copy the four functions into `host/src/cfg/pynum.cpp` and say so in the commit). `ConfigWrapper::getlists` must parse each element before it checks `count`.
- [ ] **Step 4:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --run './cfg_tests getter && ./cfg_tests getlists && ./cfg_tests getchoice && ./cfg_tests check_unused && ./cfg_tests tracker && ./cfg_tests deprecate && ./cfg_tests prefix && ./cfg_tests has_option && ./cfg_tests py_num_cmp'`; expected `0 failed` in each. Default run green.
- [ ] **Step 5: Commit** "ph_cfg: PyVal, ConfigWrapper with Klipper getter semantics, access tracker, check_unused"

### Task 11: Pins, `board_pins`, the `[mcu]` reads and the module runner (S4, R26, design section 7)

**Files:**
- Create: `host/include/ph/cfg/pins.h`, `host/include/ph/cfg/modules.h`, `host/src/cfg/pins.cpp`, `host/src/cfg/modules.cpp`, `host/test/cfg/test_pins.cpp`, `host/tools/cfg_oracle/oracle_pins.py`, `host/test/cfg/vectors/unit/pins.jsonl`, `host/test/cfg/vectors/unit/board_pins.jsonl`
- Modify: `host/cmake/cfg.cmake`, `host/tools/cfg_oracle/gen_unit_vectors.py` (sections `pins`, `board_pins`), `host/tools/cfg_diff.cpp` (command `pins-chains`)
- Test: `host/test/cfg/test_pins.cpp`

**Interfaces:**
- Consumes: Task 10 (`ConfigWrapper`, `PyVal`, `ConfigError`, `ElemKind`), Task 8 (`LoadReport`, `Diag`), Task 7 (`ConfigStore`).
- Produces (`pins.h`; design 5.5 with P8; the code is `pins.py` 138 lines at the pin and `extras/board_pins.py` 27 lines, notes N4):
  ```cpp
  struct PinError : std::runtime_error { using std::runtime_error::runtime_error; };     // pins.py:8, NOT a ConfigError
  struct PinParams { std::string chip_name, pin; int invert = 0, pullup = 0; std::optional<std::string> share_type; };
  class PinResolver {                                  // pins.py:18-53
   public:
    explicit PinResolver(bool validate_aliases = true);
    void reserve_pin(std::string_view pin, std::string_view reserve_name);   // "Pin %s reserved for %s - can't reserve for %s"
    void alias_pin(std::string_view alias, std::string_view pin);            // "Alias %s mapped to %s - can't alias to %s"; "Invalid pin alias '%s'\n"; chains and back-propagation
    std::string claim(std::string_view name);        // pin_fixup: the pin id; "pin %s is an alias for %s", "pin %s is reserved for %s"
    std::string update_command(std::string_view cmd);   // re_pin.sub: every `[ _]pin=<non-space run>` replaced by the claimed id
    const std::map<std::string, std::string>& aliases() const;               // observable content only (Python dict order is not observable here)
    const std::map<std::string, std::string>& reserved() const;
  };
  enum class ChipKind { UartMcu, Absent, Virtual };
  class PinSpace {                                     // pins.py:60-135
   public:
    void register_chip(std::string_view name, ChipKind kind);                // strips; "Duplicate chip name '%s'"
    bool has_chip(std::string_view name) const;
    PinParams parse_pin(std::string_view desc, bool can_invert = false, bool can_pullup = false) const;
    PinParams lookup_pin(std::string_view desc, bool can_invert = false, bool can_pullup = false, std::optional<std::string> share_type = std::nullopt);
    PinParams setup_pin(std::string_view pin_type, std::string_view desc);   // pins.py:114-118 without the chip: can_invert for endstop|digital_out|pwm, can_pullup for endstop
    void reset_pin_sharing(const PinParams&);
    void allow_multi_use_pin(std::string_view desc);
    PinResolver& get_pin_resolver(std::string_view chip);                    // "Unknown chip name '%s'"
  };
  ```
  Order and texts exactly as `pins.py`: `parse_pin` strips, takes `^`/`~` only when `can_pullup`, then `!` only when `can_invert` (each followed by a strip), splits `chip:pin` at the first `:` (default chip `mcu`), `Unknown pin chip name '%s'`, then `Invalid pin description '%s'\nFormat is: %s[chip_name:] pin_name` where the format text is `[^~] ` (can_pullup) and `[!] ` (can_invert) pieces, so `!^x` with both flags is an invalid description; `lookup_pin` key is `chip:pin` as written (aliases are not resolved), reuse needs an equal `share_type` (`pin %s used multiple times in config`; `Shared pin %s must have same polarity`), `allow_multi_use_pin` bypasses; a shared lookup returns the FIRST pin's params.
- Produces (`modules.h`):
  ```cpp
  void load_board_pins(ConfigWrapper& config, PinSpace& pins);      // board_pins.py:7-21, same getter order: getlist('mcu', default tuple ('mcu',)), get_pin_resolver for each, options = ["aliases"] + get_prefix_options("aliases_"), getlists(opt, required, seps ('=', ','), count 2); a value that starts with '<' and ends with '>' reserves the NAME, else aliases; applied to every listed chip's resolver
  // mcu.py:550-600 getter order: canbus_uuid (default None); with it canbus_interface (default 'can0'); else serial (required) and, unless the serial starts with /dev/rpmsg_ or /tmp/klipper_host_, baud (getint default 250000, minval 2400); then, when baud is read, restart_method (getchoice over [None,'arduino','cheetah','command','rpi_usb'], default None); then register_chip(name[4:] if the section starts with 'mcu ', else the section name); then max_stepper_error (getfloat default 0.000025, minval 0.)
  void load_mcu(ConfigWrapper& config, PinSpace& pins);
  // klippy.py:90-127 and mcu.py:1013-1020: [mcu] first, then every section starting with 'mcu ' in order, then every other section in first-appearance order through its module (here: board_pins only); `objects` receives the registered names ('mcu', 'mcu X', 'board_pins X')
  struct ModuleRunner {
    LoadReport& report;
    // runs f; a ConfigError or PinError becomes an Error Diag (code "module.error", klipper_text = what(), section set) and false is returned
    template <class F> bool run(const std::string& section, F&& f);
  };
  void load_pin_objects(const ConfigStore&, AccessTracker&, PinSpace&, LoadReport&, std::set<std::string>& objects);
  ```
  A chip is registered `Absent` when its `serial` starts with `/dev/rpmsg_` or `/tmp/klipper_host_`, or when `canbus_uuid` is present (design 11.1); `UartMcu` otherwise. Registration order and the `Duplicate chip name '%s'` error (`[mcu mcu]` after `[mcu]`) are Klipper's.

- [ ] **Step 1:** Write `oracle_pins.py`: real `pins.py` and `board_pins.py` (loaded unchanged by `common.load_klipper`) with `common.FakePrinter` extended by `lookup_object('pins')` returning a real `PrinterPins`. Case formats. `pins.jsonl`: `{"id", "chips": [...], "ops": [{"op": "alias|reserve|parse|lookup|setup|allow_multi|claim|update_command", "chip", "alias", "pin", "desc", "invert": bool, "pullup": bool, "share": str | null, "type", "name", "cmd"}], "expect": [{"ok": true, "value": <json>} | {"ok": false, "error": text}], "state": {"<chip>": {"aliases": {...}, "reserved": {...}}}}`; `board_pins.jsonl`: `{"id", "chips": [...], "cfg": <text>, "expect": {"ok", "error", "state": {...}}}` where the oracle builds `ConfigWrapper` over `build_fileconfig(cfg)` and runs `PrinterBoardAliases` once per `board_pins*` section in section order. Also `oracle_pins.py --chain <dir>`: loads a stored or generated chain through the oracle reader, registers `mcu` and every `mcu X` chip (as chips only, no MCU construction), loads every `board_pins` section, prints `{"state": ..., "error": ...}`; `make_corpus.py` (Task 3) gains the call that writes `host/test/cfg/golden/chains/<name>.pins.json` (gitignored). Generator section `pins`: at least 150 cases (alias chains `a=b, b=PA1`, back-propagation `c=a` then `a=PA1`, reserved names `<name>` twice, conflicting aliases, invalid targets with `^ ~ ! :` and spaces, empty `x=`, `null`, `update_command` on `step_pin=a dir_pin=!b` shapes including `validate_aliases` alias conflicts, parse with every modifier combination and order, `chip:pin` with spaces, unknown chip, `lookup` sharing with equal and different `share_type`, polarity mismatch, `allow_multi_use_pin`). Section `board_pins`: at least 60 cases (several `aliases_*` options, option order, `mcu: mcu, rpi`, trailing commas, blank lines inside the block, tab-indented `#` lines (blank parts), `;` lines, a part without `=` or with two, duplicate alias same and different pin, unknown chip, a missing required `aliases`, only `aliases_x`). Check: `--update pins`, `--update board_pins`, then `--check` prints `ok: pins <n> cases` (`n >= 150`) and `ok: board_pins <n> cases` (`n >= 60`).
- [ ] **Step 2:** Write the failing tests in `test_pins.cpp`: `pins_vectors`, `board_pins_vectors`, `pins_alias_null_is_ordinary` (`aliases: x=null` aliases `x` to `null`, no error until something claims `x`: then the pin id is `null`), `pins_alias_chain_back_propagation` (`alias_pin("a","b")`, `alias_pin("b","PA1")`: `aliases()` is `{a: PA1, b: PA1}`; the other order gives the same), `pins_invalid_description_modifier_order` (with `can_invert` and `can_pullup`, `parse_pin("!^PA1")` throws `Invalid pin description '!^PA1'\nFormat is: [^~] [!] [chip_name:] pin_name`; `parse_pin("^!PA1")` returns pullup 1, invert 1; with `can_invert` true and `can_pullup` false, `parse_pin("^PA1")` throws `Invalid pin description '^PA1'\nFormat is: [!] [chip_name:] pin_name`), `pins_share_key_as_written` (`lookup_pin("PA1")` then `lookup_pin("mcu:PA1")` is the same key and throws `pin PA1 used multiple times in config`; an alias name and the pin it names are different keys), `board_pins_blank_and_comment_lines_in_aliases` (an `aliases:` value of `a=PA1,\n\t# note\n\n\tb=PA2` after the reader's rules gives two aliases and no error; `;`-only lines vanish), `board_pins_reserve_with_angle_brackets`, `mcu_getter_order_and_registration` (a section `mcu rpi` with `serial: /tmp/klipper_host_mcu` reads no `baud` and no `restart_method`: `canbus_uuid` has default None and is never recorded, so the recorded keys are, in order, `(mcu rpi, serial)`, `(mcu rpi, max_stepper_error)`; `[mcu]` with `serial: /dev/x` records `serial`, `baud` (the default 250000, as an int), `max_stepper_error` in this order, and `restart_method` is not recorded because its default is None; with `restart_method: foo` the load throws `Choice 'foo' for option 'restart_method' in section 'mcu' is not a valid choice`), `mcu_duplicate_chip_name` (`[mcu]` and `[mcu mcu]` give `Duplicate chip name 'mcu'`), `mcu_absent_chip_kinds`, `module_runner_collects_pin_and_config_errors`. Add to `cfg_tests`. Check: build fails with `fatal error: ph/cfg/pins.h: No such file or directory`.
- [ ] **Step 3:** Implement `pins.cpp` (string work only; the `re_pin` pattern `[ _]pin=[^ ]*` is scanned by hand) and `modules.cpp`.
- [ ] **Step 4:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --target cfg_diff --run './cfg_tests pins && ./cfg_tests board_pins && ./cfg_tests mcu && ./cfg_tests module_runner && ./cfg_diff pins-chains $HOSTSRC/test/cfg/golden/chains $HOSTSRC/test/cfg/ref/chains'`; expected `0 failed` and, per chain, `<name>: pins ok chips=<n> aliases=<n> reserved=<n>` equal to the oracle (`cfg_diff pins-chains` loads each chain with `load_main_config`, `load_pin_objects`, and compares `state` and `error` with `<name>.pins.json`). Default run green.
- [ ] **Step 5: Commit** "ph_cfg: pin resolver, board_pins, mcu reads, module runner with differential vectors"

### Task 12: `LoadReport` classification and the default-deny section policy (S5, design 11.2; gate G6)

**Files:**
- Create: `host/include/ph/cfg/policy.h`, `host/src/cfg/policy.cpp`, `host/src/cfg/policy_table.cpp`, `host/test/cfg/test_policy.cpp`
- Modify: `host/include/ph/cfg/diag.h` (`Diag::waived`, `Overrides`), `host/src/cfg/loader.cpp` (`LoadReport::startable`), `host/cmake/cfg.cmake`, `host/tools/cfg_diff.cpp` (command `kinds`)
- Test: `host/test/cfg/test_policy.cpp`

**Interfaces:**
- Consumes: Task 8 (`Diag`, `LoadReport`, `Sev`), Task 7 (`ConfigStore::sections`, `options`).
- Produces (`policy.h`; design 11.2, no `std::span`):
  ```cpp
  enum class Impl { Implemented, SchemaOnly, Absent, Unimplementable, UnknownToKlipper };
  enum class Risk { None, Ui, Print, Motion, Heater, Pin, Monitor };
  enum class Disp { Note, Warn, BlockPrint, BlockAll };
  struct OptInfo { std::string_view option; Disp disp; std::string_view reason; };
  struct KindInfo { std::string_view kind; bool prefix; Impl impl; Risk risk; Disp disp; bool reviewed;
                    const OptInfo* options; size_t n_options; std::string_view reason; };
  const KindInfo* find_kind(std::string_view section_name);   // module = section.split()[0]; binary search over a table sorted by kind
  size_t kind_count();  const KindInfo& kind_at(size_t i);
  struct Overrides { std::map<std::string, std::string> waived; };   // kind -> reason; lives in the bindings file in phase 4, here only the type
  // one Diag per KIND present (section = the first section of that kind; text "[host] <kind> (<n> sections): <reason>"), in first-appearance order of the kinds;
  // Note -> Sev::Note, Warn -> Sev::Warn, BlockPrint/BlockAll -> Sev::Block with code "section.block"; a kind with no row -> Block "section.unlisted" ("no entry in the unimplemented-sections table");
  // option rows: one Diag per present option ("option.block"/"option.warn", option set); a waived kind keeps its Diag with `waived = true` and gets a Note "override.used" listing kind and reason;
  // one Note "policy.unreviewed" with the number of rows used by this configuration whose `reviewed` is false.
  void classify(const ConfigStore& config, const Overrides&, LoadReport&);
  ```
  `LoadReport::startable()` is true when there is no Error and every Block has `waived == true`; the skew rule: `skew_correction` rows are Warn while no section named `skew_correction <name>` exists and `BlockPrint` when one does (the kind row has `disp = Warn` and a flag handled in `classify`).
  Table (`policy_table.cpp`), 37 baseline rows, every one `reviewed = false` and owner decision O3 in the reason text: Implemented in the host's legacy planner, `Disp::Note`: `printer`, `stepper_x`, `stepper_y`, `stepper_z`, `extruder`, `heater_bed`, `tmc2209`, `probe`, `output_pin`, `fan`, `heater_fan`, `controller_fan`, `bed_mesh`, `screws_tilt_adjust`, `firmware_retraction`, `input_shaper`, `exclude_object`, `gcode_macro`, `delayed_gcode`, `mcu`, `board_pins` (21); `BlockAll` (moves or heats): `idle_timeout`, `ratos_homing`, `force_move`; `BlockPrint`: `ratos`, `named_offsets`, `fastconfig`, `save_variables`, `pause_resume`, `virtual_sdcard`; `Warn`: `display_status`, `respond`, `adxl345`, `resonance_generator`, `gcode_shell_command`, `temperature_sensor`; conditional: `skew_correction`. Option rows: `shutdown_speed` is `BlockAll` in `fan`, `heater_fan`, `controller_fan` (silently accepted today by `boardcfg.cpp:886-904`, `shutdown_speed` at :897). Other option-level classification is phase 2 (schema). Rows added for kinds that the generated corpus (Task 3) contains and the 37 do not (decision 4 of this plan): `reviewed = false`, `BlockPrint`, listed.
- [ ] **Step 1:** Write the failing tests: `policy_table_is_sorted_unique_and_has_37_baseline_rows` (sorted by `kind`, no duplicates; the 37 kinds above present; counts: 21 Note, 3 BlockAll, 6 BlockPrint, 6 Warn, 1 skew), `policy_unlisted_kind_is_block_print` (`[zzz_unknown_kind]` gives one `section.unlisted` Block, `startable() == false`), `policy_one_diag_per_kind_with_section_count` (13 `gcode_macro` sections give one Diag whose text contains `(13 sections)`), `policy_idle_timeout_is_block_all`, `policy_skew_correction_depends_on_profile_section` (`[skew_correction]`-less config: Warn; a section `skew_correction p1` present: Block), `policy_option_row_blocks_shutdown_speed` (`[fan]` with `shutdown_speed: 0` gives `option.block` naming `shutdown_speed`; the same option in `[heater_bed]` gives none), `policy_override_waives_block_but_is_reported` (`Overrides{{"ratos","test"}}`: the `ratos` Block has `waived`, `startable()` is true when it is the only Block, and an `override.used` Note exists), `policy_report_counts_unreviewed_rows`. Add to `cfg_tests`. Check: build fails with `fatal error: ph/cfg/policy.h: No such file or directory`.
- [ ] **Step 2:** Implement `policy.cpp`, `policy_table.cpp`, the `diag.h`/`loader.cpp` changes, and `cfg_diff kinds <golden/chains dir>`: for every `<name>.json` it takes the first word of each section name, prints `<name>: kinds=<n> unlisted=[...]`, and exits 1 when any kind has no row.
- [ ] **Step 3:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --target cfg_diff --run './cfg_tests policy && ./cfg_diff kinds $HOSTSRC/test/cfg/golden/chains'`; expected `0 failed` and `baseline: kinds=37 unlisted=[]`, `owner: kinds=37 unlisted=[]`, every other chain `unlisted=[]` (a generated chain with a new kind first fails here: the fix is a row with `reviewed = false`, then this step passes). Default run green.
- [ ] **Step 4: Commit** "ph_cfg: section policy table, classification and the unlisted-kind gate"

### Task 13: `plan_dump`, the characterisation of today's board plan (S0b)

Reads `boardcfg` only; changes nothing in it. The golden it makes is what phase 2 compares the `LegacySection` facade against.

**Files:**
- Create: `host/tools/plan_dump.cpp`, `host/test/cfg/plans/plan_characterisation.json` (committed: the inputs are the owner's own sample configurations and the project's default configurations, none of it RatOS text)
- Modify: `host/cmake/cfg.cmake` (executable `plan_dump` = `tools/plan_dump.cpp`, links `ph_core`, `target_include_directories(plan_dump SYSTEM PRIVATE third_party)`, `PRIVATE test`; `add_test(NAME cfg_plan_characterisation COMMAND plan_dump --docs ${CMAKE_CURRENT_SOURCE_DIR}/../docs/configs --check ${CMAKE_CURRENT_SOURCE_DIR}/test/cfg/plans/plan_characterisation.json)`), `host/tools/jogelab-build.sbatch` (add `plan_dump` to the default `TARGETS`)
- Test: the ctest entry `cfg_plan_characterisation`

**Interfaces:**
- Consumes (read-only, existing): `ph::build_board_plan(const std::string&, const MsgProto&, double)` and `BoardPlan` (`host/include/ph/boardcfg.h:186-227`), `ph::MsgProto::load_dictionary`, `SKR_PICO_DICT` (`host/test/skr_pico_dict.h`), `default_printer_cfg()`, `default_printer_cfg_tina2()`, `default_printer_cfg_ender3()` (`host/include/ph/default_printer_cfg.h`), the three `docs/configs/*.cfg` files (`ender3-skr-pico.cfg`, `qidi-xsmart3-skr-pico.cfg`, `tina2-skr-pico.cfg`; `jogelab-test.sh` copies `docs/configs` to the cluster, `host/../docs/configs`).
- Produces: `plan_dump --docs <dir>` prints one JSON document to stdout and nothing to stderr; `plan_dump --docs <dir> --check <file>` prints the document's first differing line and exits 1 on a difference, `ok: <n> plans` and exit 0 otherwise (exit 2 when a file is missing). Format (`nlohmann::ordered_json`, `dump(1)`, trailing newline): `{"format": 1, "clock_freq": 12000000, "dictionary": "SKR_PICO_DICT", "plans": [{"name", "ok", "errors": [...], "notes": [...], "skipped_sections": [...sorted], "oid_count", "cmds": [...every config command, in order], "counts": {"neopixels", "sensors", "heaters", "fans", "steppers", "tmcs", "endstops", "output_pins", "macros"}, "pins": {"steppers": [{"name", "step_pin", "dir_pin", "enable_pin"}], "heaters": [{"name", "pin"}], "fans": [{"name", "pin"}], "endstops": [{"pin", "pullup", "invert", "tmc"}], "sensors": [{"name", "pin", "type"}]}}]}`. Order of plans: the files of `--docs` sorted by name (`docs/configs/<file>`), then `default_printer_cfg`, `default_printer_cfg_tina2`, `default_printer_cfg_ender3`. `ok` is `errors.empty()`; a config whose pins the Pico dictionary does not know records its errors: that is the point of a characterisation. The inline configuration strings inside the old tests (`test_kboard.cpp`, `test_machine.cpp`) are not extracted; the design's "test configs" are covered by the three default configurations, and adding the inline ones is a phase 2 item (recorded in Out of this plan).

- [ ] **Step 1:** Write `plan_dump.cpp` with the two modes and no golden file yet. Check: `host/tools/jogelab-test.sh --name cfg --target plan_dump --run './plan_dump --docs $HOSTSRC/../docs/configs --check $HOSTSRC/test/cfg/plans/plan_characterisation.json'` exits 2 with `cannot open .../plan_characterisation.json` (the failing test).
- [ ] **Step 2:** Generate the golden: `host/tools/jogelab-test.sh --name cfg --target plan_dump --run './plan_dump --docs $HOSTSRC/../docs/configs'`, then `ssh jogelab 'cat /shared/home/hpc/ratos-esp/cfg/run.out' > host/test/cfg/plans/plan_characterisation.json` (the run output is the program's stdout; `plan_dump` writes nothing to stderr so the file is clean). Check: `python3 -c "import json;d=json.load(open('host/test/cfg/plans/plan_characterisation.json'));print(len(d['plans']),[p['ok'] for p in d['plans']])"` prints `6` and six booleans (any value; read them and write the `ok=false` plans' first error into the commit message), and the file has no line longer than 4 KB (a `cmds` list entry is one command).
- [ ] **Step 3:** Run `host/tools/jogelab-test.sh --name cfg --target plan_dump --run './plan_dump --docs $HOSTSRC/../docs/configs --check $HOSTSRC/test/cfg/plans/plan_characterisation.json'`; expected `ok: 6 plans`. Run it twice (determinism: the second output equals the first). The default run now includes `cfg_plan_characterisation` and ends `100% tests passed, 0 tests failed out of 7`.
- [ ] **Step 4:** `git status --short host/src host/include firmware` prints nothing: this task touched none of `host/src/machine*.cpp`, `host/src/boardcfg.cpp`, `host/src/board_session.cpp`, `host/src/config_ini.cpp`, `firmware/` (G10, first check; Task 18 repeats it for the whole phase).
- [ ] **Step 5: Commit** "plan_dump: characterisation golden of today's board plan over the sample and default configurations"

### Task 14: RPK1 pack format, `PackBackend`, the laptop builder and the A/B slot choice (S6; gate G5)

**Files:**
- Create: `host/include/ph/cfg/pack.h`, `host/src/cfg/pack.cpp`, `host/src/cfg/crc32.cpp`, `host/include/ph/cfg/crc32.h`, `host/tools/ratos_pack.py`, `host/test/cfg/pack_writer.h`, `host/test/cfg/pack_writer.cpp`, `host/test/cfg/sha256.h`, `host/test/cfg/sha256.cpp`, `host/test/cfg/test_pack.cpp`, `host/test/cfg/vectors/pack/small.rpk`, `host/test/cfg/vectors/pack/small.json`, `host/test/cfg/vectors/unit/crc32.jsonl`
- Modify: `host/cmake/cfg.cmake` (`pack.cpp`, `crc32.cpp` into `ph_cfg`; `pack_writer.cpp` and `sha256.cpp` into `ph_cfg_testkit`), `host/tools/cfg_oracle/gen_unit_vectors.py` (sections `crc32`, `pack`), `host/tools/cfg_diff.cpp` (flag `--pack` of `reader` and `chains`), `host/test/cfg/result_json.cpp` (`run_reader_case` takes an optional `via_pack`)
- Test: `host/test/cfg/test_pack.cpp`

**Interfaces:**
- Consumes: Task 5 (`FileSource`, `FsErr`, `NodeKind`, `MemBackend`), Task 8 (`run_reader_case`), `host/tools/ratos_oracle/fetch_refs.py` constants (`RATOS_COMMIT`).
- Produces: the RPK1 format (decision 5 of this plan; design 12.2 with its header corrected, all integers little-endian, offsets in bytes):
  ```
  header, 128 bytes at offset 0:
    0   char[4]  "RPK1"
    4   u16      version = 1
    6   u16      header_len = 128
    8   u32      seq
    12  u32      file_count
    16  u32      index_off      (= 128)
    20  u32      index_len      (file_count * 20, plus the path table, padded to a multiple of 4)
    24  u32      data_off       (= index_off + index_len)
    28  u32      data_len       (multiple of 4)
    32  u8[20]   tree_commit    (binary; this phase: the RatOS-configurator commit)
    52  u8[20]   configurator_commit
    72  u8[32]   sha256 of bytes [index_off, data_off + data_len)
    104 u32      flags = 0
    108 u8[16]   reserved = 0
    124 u32      header_crc32 = crc32(bytes 0..123)
  index at index_off: file_count entries of 20 bytes {path_off u32 (relative to index_off), path_len u32, data_off u32 (relative to header.data_off), data_len u32, crc32 u32 (of the file bytes)},
    sorted by path bytes ascending, strictly; then the path table (UTF-8, no leading slash, no NUL), zero padded to 4.
  data: the files back to back, each zero padded to 4. LF line ends only, valid UTF-8 (the builder converts \r\n and lone \r to \n exactly as Python's universal newlines and refuses invalid UTF-8, naming the path).
  The header is written LAST by the writer (a torn write leaves the slot invalid).
  ```
  `crc32.h`: `uint32_t crc32_update(uint32_t crc, const void* data, size_t len);` is zlib's CRC-32 (init 0 for the first call: `crc32_update(0, p, n)` equals `zlib.crc32(p)`, which is also what `esp_rom_crc32_le(0, p, n)` returns on the chip).
  `pack.h`:
  ```cpp
  struct PackReader { bool (*read)(void* ctx, uint32_t off, void* buf, uint32_t len); void* ctx; };   // false on a failed or out-of-range read
  struct PackInfo { uint32_t seq = 0, file_count = 0; uint8_t tree_commit[20] = {}, configurator_commit[20] = {}, sha256[32] = {}; };
  class PackBackend : public FileSource {            // read only; paths below the mount point start with '/'; stored paths have no leading slash
   public:
    // magic, version, header_len, header crc, index_off == 128, every range inside slot_size, entries strictly sorted and inside the path table and the data. Does not check SHA-256 (update time only) or the files' CRCs (per read).
    static int open(const PackReader&, uint32_t slot_size, PackBackend& out, PackInfo* info = nullptr);   // 0 ok, <0 reason (-1 magic, -2 version, -3 header, -4 crc, -5 ranges, -6 index)
    NodeKind stat(std::string_view vpath) const override;              // binary search over the sorted paths; a Dir when some path has the prefix "<p>/"; "/" is a Dir
    bool list(std::string_view vdir, std::vector<std::string>& names) const override;   // range scan, first components, no duplicates
    int read(std::string_view vpath, std::string& out, size_t max) override;            // kFsIo when the CRC differs, kFsTooBig, kFsIsDir, kFsNotFound
  };
  // A/B choice: the valid slot with the higher seq; equal seq prefers A; -1 when neither opens. `out` is the chosen one.
  int pick_slot(const PackReader& a, uint32_t size_a, const PackReader& b, uint32_t size_b, PackBackend& out);
  ```
  Test kit (`pack_writer.h`): `std::string cfgt::pack_build(const std::vector<std::pair<std::string, std::string>>& files, uint32_t seq, const uint8_t tree[20], const uint8_t cfgr[20]);` (the C++ twin of the Python builder; the `sha256` field comes from `cfgt::sha256_hex`/`cfgt::sha256` of a small public-domain-style SHA-256 written for this task in `host/test/cfg/sha256.h` and `sha256.cpp` (test kit; Task 18 reuses it), tested against `hashlib.sha256` vectors in `pack_writer_bytes_equal_python_builder`), `PackReader cfgt::mem_reader(const std::string& image)`.
  `ratos_pack.py`: `build_pack(files: dict[str, bytes], seq: int, tree_commit_hex: str, configurator_commit_hex: str) -> bytes` (the function the tests import), CLI `python3 -I -X utf8 host/tools/ratos_pack.py --tree host/test/cfg/ref/tree --out host/test/ratos/pack/ratos.rpk [--seq 1]` packing every `*.cfg` of the tree; prints `packed <n> files, <bytes> bytes, sha256 <hex>`; refuses an image larger than 0x180000 bytes; `--selftest` builds a tiny image and parses it back with an independent reader in the same file.

- [ ] **Step 1:** Write `ratos_pack.py` and extend `gen_unit_vectors.py`: section `crc32` (60 cases: empty, one byte, 4 KB of each byte value pattern, 1 MB of a counter pattern as `{"len": n, "pattern": "counter"}`; expected `zlib.crc32`), section `pack` (writes the committed binary `vectors/pack/small.rpk` from an invented tree of 14 files: nested directories `d1/d2/`, names `a-b.cfg`, `a.cfg`, `é.cfg`, an empty file, a 70,000-byte file, a CRLF source converted at build, and `small.json` listing paths, sizes, crc32 and the header fields). Check: `python3 -I -X utf8 host/tools/ratos_pack.py --selftest` prints `selftest ok`; `--update crc32`, `--update pack`, `--check` print `ok`; with the tree present, `python3 -I -X utf8 host/tools/ratos_pack.py --tree host/test/cfg/ref/tree --out host/test/ratos/pack/ratos.rpk` prints `packed 356 files, <bytes> bytes, sha256 <hex>` with `<bytes>` below 1572864 (design 12.1: 722,881 bytes of text plus index) and a second run prints the same sha256.
- [ ] **Step 2:** Write the failing tests in `test_pack.cpp`: `crc32_matches_zlib_vectors`, `pack_writer_bytes_equal_python_builder` (rebuild `small.rpk` from the file list of `small.json` with `pack_build` and compare all bytes), `pack_header_fields_and_crc` (the 128-byte layout above: offsets of every field, `header_len == 128`, `index_off == 128`), `pack_open_rejects_each_corruption` (one flipped byte each in magic, version, header_len, crc, index_off, index entry order, a path offset past the table, a data range past `data_len`, `file_count` too large: the return codes -1, -2, -3, -4, -5, -6 as listed), `pack_pick_slot_prefers_higher_seq_and_survives_torn_header` (A seq 3, B seq 4: B; B's header zeroed: A; both zeroed: -1; equal seq: A), `pack_file_crc_mismatch_is_kFsIo` (one flipped data byte), `pack_read_too_big_and_is_dir_and_not_found`, `pack_list_and_stat_match_mem_backend` (the 14 files of `small.json` plus 40 probe paths: missing, prefixes, the root, trailing slash is not a path), `pack_path_equals_directory_path_for_reader_vectors` (every case of `reader/*.jsonl` replayed with `via_pack`: the case's files are packed into one image, mounted at `/v` over an empty `MemBackend`; the result equals the direct run, `error.text` included). Add to `cfg_tests`. Check: build fails with `fatal error: ph/cfg/pack.h: No such file or directory`.
- [ ] **Step 3:** Implement `crc32.cpp` (table, 256 entries computed at first use), `pack.cpp`, `pack_writer.cpp`, the `--pack` flag.
- [ ] **Step 4:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --target cfg_diff --run './cfg_tests crc32 && ./cfg_tests pack && ./cfg_diff chains --pack $HOSTSRC/test/ratos/pack/ratos.rpk $HOSTSRC/test/cfg/golden/chains $HOSTSRC/test/cfg/ref/chains'` (the pack directory `host/test/ratos/pack/` is copied by `jogelab-test.sh`: it is not excluded); expected `0 failed` and, for the chains, the same per-chain lines as Task 8 step 4 with `via pack` appended and `mismatch=0` (the chain directory is mounted at `/v` and the pack over `/v/RatOS`, so the stored copy of the tree is shadowed: G5). Default run green.
- [ ] **Step 5: Commit** "ph_cfg: RPK1 pack format, PackBackend, A/B slot choice, builder, pack-path equals directory-path"

### Task 15: `ConfigSnapshot` and `macro_specs` (S7; gate G4)

**Files:**
- Create: `host/include/ph/cfg/snapshot.h`, `host/src/cfg/snapshot.cpp`, `host/include/ph/cfg/specs.h`, `host/src/cfg/specs.cpp`, `host/test/cfg/test_specs.cpp`, `host/tools/cfg_oracle/oracle_specs.py`, `host/tools/cfg_oracle/export_chain_macros.py`, `host/test/cfg/vectors/unit/specs.jsonl`
- Modify: `host/cmake/cfg.cmake` (`snapshot.cpp` into `ph_cfg`; new library `ph_cfg_gcrt` = `specs.cpp`, linking `ph_cfg` and `ph_gcode_rt`; `cfg_tests` and `cfg_diff` link it), `host/src/cfg/modules.cpp` and `host/include/ph/cfg/modules.h` (add `section_module`), `host/test/cfg/result_json.{h,cpp}` (`snapshot_json`, `specs_json`), `host/tools/cfg_oracle/common.py` (`FakePrinter` gets `load_object`, a `gcode` object with `register_command`, `register_mux_command`, `is_traditional_gcode`, `register_event_handler`, `get_reactor`), `host/tools/cfg_oracle/gen_unit_vectors.py` (section `specs`), `host/tools/cfg_diff.cpp` (command `macros`)
- Test: `host/test/cfg/test_specs.cpp`

**Interfaces:**
- Consumes: Task 10 (`ConfigWrapper`, `AccessTracker`, `DeprecationLog`, `SettingEntry`, `PyVal`, `PyNum`), Task 9 (`Loaded`), Task 11 (`ModuleRunner`), `ph::gc::MacroSpec`, `ph::gc::DelayedSpec` (`host/include/ph/gcode_rt/macro.h:24-37`: `section`, `gcode`, `variables` as `(name, raw literal text)` pairs, `rename_existing` optional, `description` default `"G-Code macro"`; `initial_duration` double).
- Produces (`snapshot.h`, in `ph_cfg`):
  ```cpp
  struct ConfigSnapshot {                                           // design section 8, plain C++ (phase 2 wraps it)
    std::shared_ptr<const ConfigStore> store;                       // `config` is a view over it
    std::vector<SettingEntry> settings;                             // insertion order of first access
    std::vector<DeprecationLog::Warning> warnings;
  };
  std::shared_ptr<const ConfigSnapshot> build_snapshot(const Loaded&, const std::vector<SettingEntry>& settings, const DeprecationLog&);
  ```
  (`specs.h`, in `ph_cfg_gcrt`):
  ```cpp
  // Reads the macro and delayed_gcode sections of loaded.config in sections() order, through ConfigWrapper and the tracker, in the getter order of
  // GCodeMacro.__init__ (gcode_macro.py:130-168) and DelayedGcode.__init__ (delayed_gcode.py:11-17). Errors go to `report` through a ModuleRunner (collect-all); a section with an Error produces no spec.
  void macro_specs(const Loaded& loaded, AccessTracker& tracker, std::vector<gc::MacroSpec>& macros, std::vector<gc::DelayedSpec>& delayed, LoadReport& report);
  ```
  Order of reads for `gcode_macro NAME`: `len(section.split()) > 2` is `Name of section '<section>' contains illegal whitespace`; `get('gcode')` (required, raw); `get('rename_existing', None)`; `get('description', 'G-Code macro')` (the default is recorded); then for each name of `get_prefix_options('variable_')` in options() order, `get(option)` (raw text), stored as `(option[9:], text)`. `delayed_gcode NAME`: name is the second word (no whitespace check, `delayed_gcode a b` loads, P of design 9.1 amendment); `get('gcode')`; `getfloat('initial_duration', 0.0, minval=0.0)`. A bare `[gcode_macro]` (template factory) and a bare `[delayed_gcode]` (no `load_config`) are skipped. The `rename of different types` and the `is not a valid literal` checks stay in `MacroStore::load_macro` (design 9.1).
  `modules.h` gains `std::optional<std::string> section_module(std::string_view section, LoadReport&)`: the first word of `section.split()` (Python's whitespace set); a section of only whitespace (`[ ]`) is the K-class Error `section.no-module-name` with `klipper_text` `list index out of range` (klippy.py:93-94, design R26 amendment) and returns nullopt.
  Test kit: `specs_json(macros, delayed)` in the shape of `macros_raw.json` (`{"macros": [{"section", "gcode", "variables": [[name, text]], "rename_existing", "description"}], "delayed": [{"section", "gcode", "initial_duration"}]}`); `snapshot_json(snapshot)`: `{"config": {section: {option: text}}, "settings": [[section, option, <PyVal json>]], "warnings": [...]}`.
  Oracle: `oracle_specs.py` runs the REAL `GCodeMacro` and `DelayedGcode` classes (`gcode_macro.py`, `delayed_gcode.py`, unchanged; they import Jinja2, so it runs with `host/tools/ratos_oracle/.venv/bin/python -I -X utf8`) over `common.FakePrinter`, in `sections()` order, catching the config error of each section; it prints `{"specs": <macros_raw shape>, "tracker": [[section, option, <PyVal json>]], "errors": [text]}`. `export_chain_macros.py <chain dir> <out json>` imports `runtime_oracle.macros_raw_dict` (`host/tools/ratos_oracle/runtime_oracle.py:867`) with the same venv python and writes the macros_raw shape of the chain's `printer.cfg`.

- [ ] **Step 1:** Write `oracle_specs.py`, `export_chain_macros.py` and the generator section `specs` (at least 60 cases with invented names: macro with every option; macro without `description` (recorded default); `rename_existing`; variables in a given order, with a `[DEFAULT]` `variable_x`; two words and three words in the name; missing `gcode`; empty first line `gcode:` then indented lines (value starts with `\n`); a `variable_` option with an invalid literal (the loader supplies the raw text, no error here); `delayed_gcode` with `initial_duration` `0`, `1.5`, `-1` (`Option 'initial_duration' in section 'delayed_gcode x' must have minimum of 0.0`), `x` (`Unable to parse option 'initial_duration' in section 'delayed_gcode x'`); `delayed_gcode a b`; bare `[gcode_macro]`; `[ ]`). Extend `make_corpus.py` (Task 3) to call `export_chain_macros.py` for every chain that loaded, writing `host/test/cfg/golden/macros/<name>.json`. Check: `--update specs`, `--check specs` print `ok: specs <n> cases` with `n >= 60`; `ls host/test/cfg/golden/macros/baseline.json` exists and `python3 -c "import json;d=json.load(open('host/test/cfg/golden/macros/baseline.json'));print(len(d['macros']),len(d['delayed']))"` prints `189 5`.
- [ ] **Step 2:** Write the failing tests in `test_specs.cpp`: `specs_vectors` (each case: `specs_json` equals `expect.specs`, the tracker equals `expect.tracker` in order, errors equal `expect.errors`), `specs_gcode_option_required` (`Option 'gcode' in section 'gcode_macro a' must be specified`), `specs_description_default_recorded` (tracker holds `(gcode_macro a, description) = 'G-Code macro'` as a str), `specs_variable_options_order_raw_text` (a macro with `variable_b: 2` then `variable_a: "x"` gives variables `[["b","2"],["a","\"x\""]]` and the tracker lists `gcode`, `description`, `variable_b`, `variable_a` in that order), `specs_delayed_getfloat_minval` (the `-1` and `x` texts above; `0` gives `initial_duration == 0.0`), `specs_illegal_whitespace_name`, `specs_bare_factory_sections_skipped`, `specs_delayed_name_allows_extra_words`, `section_whitespace_only_name_is_index_error` (`[ ]`: Error `section.no-module-name`, `klipper_text == "list index out of range"`), `snapshot_settings_order_is_first_access` (the settings of `build_snapshot` equal the tracker items; `warnings` empty). Add to `cfg_tests`. Check: build fails with `fatal error: ph/cfg/snapshot.h: No such file or directory`.
- [ ] **Step 3:** Implement `snapshot.cpp`, `specs.cpp`, `section_module`, the test-kit JSON helpers and `cfg_diff macros <expected macros_raw json> <main path under a mount dir>`: it loads the chain (or the oracle root `RatOS.cfg`) with `DirBackend`, runs `macro_specs`, and compares `specs_json` with the expected file field by field (floats by value), printing `macros: <n> delayed: <m> mismatches: 0`.
- [ ] **Step 4:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --target cfg_diff --run './cfg_tests specs && ./cfg_tests snapshot && ./cfg_tests section_ && ./cfg_diff macros $HOSTSRC/test/ratos/golden/macros_raw.json $HOSTSRC/test/cfg/ref/oracle-root /RatOS.cfg && ./cfg_diff macros $HOSTSRC/test/cfg/golden/macros/baseline.json $HOSTSRC/test/cfg/ref/chains/baseline /printer.cfg'`; expected `0 failed`, `macros: 188 delayed: 5 mismatches: 0` for the oracle root and `macros: 189 delayed: 5 mismatches: 0` for the baseline (G4). Default run green.
- [ ] **Step 5: Commit** "ph_cfg: ConfigSnapshot, macro and delayed specs equal to the oracle (macros_raw)"

### Task 16: `AutoSave`, `SavePlan` and the SAVE_CONFIG bytes (S8, R17, design 10.1)

**Files:**
- Create: `host/include/ph/cfg/save.h`, `host/src/cfg/save.cpp`, `host/test/cfg/test_save.cpp`, `host/tools/cfg_oracle/oracle_save.py`, `host/test/cfg/vectors/unit/save.jsonl`
- Modify: `host/include/ph/cfg/store.h`, `host/src/cfg/store.cpp` (`add_section`, `remove_section`, `write_config_string`), `host/cmake/cfg.cmake`, `host/test/cfg/result_json.{h,cpp}` (`run_save_case`), `host/tools/cfg_oracle/gen_unit_vectors.py` (section `save`)
- Test: `host/test/cfg/test_save.cpp`

**Interfaces:**
- Consumes: Task 9 (`find_autosave_data`, `strip_duplicates`, `kAutosaveHeader`, `load_main_config`, `Loaded::autosave`), Task 8 (`read_config_file`, `build_fileconfig_with_includes`, `Diag`), Task 5 (`FileSource`, `FileSink`, `MemBackend`), Task 10 (`PyVal::to_str`).
- Produces (`store.h` additions): `bool add_section(std::string_view name);` (`RawConfigParser.add_section`: false for `"DEFAULT"` and for an existing name), `bool remove_section(std::string_view name);`, `std::string write_config_string() const;` = `build_config_string` (configfile.py:158-161): `RawConfigParser.write` then `.strip()`; `[DEFAULT]` first when it has options, each section `[name]\n`, each option `name = value` with every `\n` of the value followed by a tab, a blank line after each section.
- Produces (`save.h`; design 5.6 with the clock decision O6):
  ```cpp
  struct PendingStatus {   // status_save_pending and save_config_pending (configfile.py:314-343); insertion order is data
    bool pending = false;
    std::vector<std::pair<std::string, std::optional<std::vector<std::pair<std::string, std::string>>>>> items;   // nullopt: the section was removed
  };
  class Clock { public: virtual ~Clock() = default; virtual std::string stamp(FileSource& fs, std::string_view main_path) const = 0; };   // "-YYYYmmdd_HHMMSS" or "-seq000123"
  class FixedClock : public Clock { public: explicit FixedClock(std::string s); /* returns s */ };
  class SeqClock : public Clock { /* "-seq%06d": 1 + the highest N among existing "<stem>-seqNNNNNN.cfg" in main_path's directory (0 when none) */ };
  struct SavePlan {
    bool ok = false; bool noop = false;          // noop: the autosave state has no sections (cmd_SAVE_CONFIG returns silently)
    Diag error;                                  // when !ok: klipper_text is the exact gcmd.error text
    std::string main_name, backup_name, temp_name, new_text;
  };
  class AutoSave {
   public:
    explicit AutoSave(const ConfigStore& loaded_autosave);          // copies the autosave store of Loaded
    int set(std::string_view section, std::string_view option, std::string value);   // 0; -1 for section "DEFAULT" (Klipper: ValueError from add_section, an internal error); `value` is str(value), the option is lower-cased
    void remove_section(std::string_view section);
    PendingStatus pending() const;
    // cmd_SAVE_CONFIG up to the write (configfile.py:352-394), in Klipper's order, reading main_path and its includes through `fs`
    SavePlan plan(std::string_view main_path, FileSource& fs, const Clock& clock, const Limits& limits) const;
    // D10: copy main to backup, write_replace temp, rename temp over main; 0 or the first nonzero FsErr (Klipper's text for it is "Unable to write config file during SAVE_CONFIG")
    int apply(const SavePlan&, FileSink&) const;
  };
  ```
  Order and texts of `plan`: no sections: `noop`; build the block (`'\n'.join` of `("#*# " + l).strip()` per line of `write_config_string()`, preceded by `"\n" + header.rstrip()`, followed by `""`); read the top file (`Unable to read existing config on SAVE_CONFIG`); `find_autosave_data`, `strip_duplicates(regular, autosave state)`, `data = rstrip(regular) + block`; `find_autosave_data(data)` must give a non-empty block (`Existing config autosave is corrupted. Can't complete SAVE_CONFIG`); parse with includes (`Unable to parse existing config on SAVE_CONFIG`); include conflict for every option of `options(section)` of the autosave state (DEFAULT keys included) that the include-expanded regular config has (`SAVE_CONFIG section '%s' option '%s' conflicts with included value`); names: a main path ending `.cfg` gives `<path minus 4>` + stamp + `.cfg` and `<path minus 4>_autosave.cfg`, otherwise `<path>` + stamp and `<path>_autosave`.
- Oracle: `oracle_save.py` case `{"id", "files": {...}, "main", "ops": [{"op": "set", "section", "option", "value": <PyVal json>} | {"op": "remove_section", "section"}], "expect": {"ok", "error", "pending": {"pending": bool, "items": [[section, [[k, v], ...] | null]]}, "files": {path: text}, "restart": bool, "reload": <result of loading the new main file with the real reader>}}`: the real `ConfigAutoSave` (`load_main_config` on the case, `set` / `remove_section` for the ops, then `cmd_SAVE_CONFIG(gcmd)` with `time.strftime` replaced by a function returning `-20260101_120000`, a `gcmd` whose `error` is `common.FakePrinter.command_error`, and `printer.lookup_object('gcode').request_restart` recording the call), in a temp directory mapped to `/v`; `files` is every file below `/v` after the call.

- [ ] **Step 1:** Write `oracle_save.py` and the generator section `save` (at least 120 cases, invented names): no autosave sections; one `set`; several sections and options; `set` of an option the top file defines (commented out in the top file only); the same option defined in an included file (`SAVE_CONFIG section 'a' option 'k' conflicts with included value`); a top file with an existing block (replaced), with a corrupt block (`#*#x`, junk after the block, `"\n#*# "` before the header: `Existing config autosave is corrupted. Can't complete SAVE_CONFIG`... check which text Klipper gives for each and record it), with the header on line 1; `remove_section` of a block section, of a pending one (back to no sections: noop), of a missing one; values with a newline (tab continuation), leading and trailing spaces, empty, a float written as Python writes it (`0.1`, `1e-05`, `1e+16`), a bool, an int, `None` is not used; a section name with spaces; an option name in capitals (lower-cased by `set`); a blank line inside a value (`'#*#'` alone); a main file not ending in `.cfg`; an unreadable main file (the case lists no main file); a main file that stops parsing after the merge (an include that does not exist). Check: `--update save`, `--check save` print `ok: save <n> cases` with `n >= 120`; by hand: the plain `set` case's `files` has the old top file under `/v/printer-20260101_120000.cfg`, the new one under `/v/printer.cfg`, and no `printer_autosave.cfg`.
- [ ] **Step 2:** Write the failing tests in `test_save.cpp`: `save_vectors` (each case: `Loaded` from the files, `AutoSave` from `Loaded::autosave`, the ops through `set` with `PyVal::to_str()` of the value and `remove_section`, `plan` with `FixedClock("-20260101_120000")`, `apply` on a `MemBackend` used as source and sink; compare `ok`, `error` text, the whole `files` map byte for byte, `pending`, and the reload: `load_main_config` of the new file equals `expect.reload` in sections and defaults), `save_noop_when_no_autosave_sections`, `save_strip_duplicates_in_top_file_only`, `save_conflict_with_included_value_text`, `save_corrupt_existing_autosave_text`, `save_unable_to_read_main_text`, `save_unable_to_parse_after_merge_text`, `save_backup_and_temp_names_for_cfg_and_other_names` (`/v/printer.cfg` gives `/v/printer-20260101_120000.cfg` and `/v/printer_autosave.cfg`; `/v/printer.conf` gives `/v/printer.conf-20260101_120000` and `/v/printer.conf_autosave`), `save_blank_lines_become_bare_marker`, `save_multiline_value_uses_tab_continuation`, `save_seq_clock_names_by_scanning_backups` (existing `printer-seq000002.cfg` and `printer-seq000010.cfg` give `-seq000011`; none give `-seq000001`), `save_apply_final_state_equals_klipper` (main new, backup old, temp absent), `save_apply_power_cut_old_or_new` (a `FileSink` wrapper that fails the n-th operation for n = 1, 2, 3: after each failure `main` holds the old text or the new text, never anything else, and `apply` returns nonzero), `autosave_set_default_section_refused` (`-1`, nothing changed), `autosave_set_lowercases_option_and_keeps_section`, `autosave_pending_status_shapes` (set, set again, remove, remove pending: the four shapes of configfile.py:317-343, order of `items` as inserted), `store_write_config_string_default_first_and_tab_continuation`. Add to `cfg_tests`. Check: build fails with `fatal error: ph/cfg/save.h: No such file or directory`.
- [ ] **Step 3:** Implement the store additions and `save.cpp`.
- [ ] **Step 4:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --run './cfg_tests save && ./cfg_tests autosave && ./cfg_tests store'`; expected `0 failed`. Default run green.
- [ ] **Step 5: Commit** "ph_cfg: AutoSave and SAVE_CONFIG plan/apply, byte-equal to cmd_SAVE_CONFIG"

### Task 17: `[save_variables]`: strict parser profile, BasicInterpolation and `VariablesFile` (S9, design 10.3, P5)

**Files:**
- Create: `host/include/ph/cfg/interp.h`, `host/src/cfg/interp.cpp`, `host/include/ph/cfg/savevars.h`, `host/src/cfg/savevars.cpp`, `host/test/cfg/test_savevars.cpp`, `host/tools/cfg_oracle/oracle_vars.py`, `host/test/cfg/vectors/unit/interp.jsonl`, `host/test/cfg/vectors/unit/vars.jsonl`
- Modify: `host/include/ph/cfg/reader.h`, `host/src/cfg/reader.cpp` (`ParserProfile::strict`), `host/cmake/cfg.cmake` (`interp.cpp` into `ph_cfg`, `savevars.cpp` into `ph_cfg_gcrt`), `host/tools/cfg_oracle/gen_unit_vectors.py` (sections `interp`, `vars`)
- Test: `host/test/cfg/test_savevars.cpp`

**Interfaces:**
- Consumes: Task 7 (`ParserCore`, `ParserProfile`, `ConfigStore`), `ph::gc::py_literal_eval` (`host/include/ph/gcode_rt/py_literal.h`), `kj_repr` (`host/third_party/kjinja/kjinja_rt.h:41`), Task 4 (`ascii_lower`, `is_ascii`).
- Produces: `ParserProfile::strict` (default false): a section header seen twice in one buffer and an option seen twice in one section of one buffer are failures with codes `ReadStatus::DuplicateSection` and `ReadStatus::DuplicateOption` (the text of Python's `DuplicateSectionError`/`DuplicateOptionError` is not observable: `loadVariables` replaces every failure by one fixed message). The profile of `configparser.ConfigParser()` is `ParserProfile{inline_prefixes = false, strict = true}`; full-line `#` and `;` comments stay (CPython's default `comment_prefixes`); `[DEFAULT]` handling is unchanged.
  `interp.h` (`ph_cfg`, string only; configparser.py `BasicInterpolation`, notes N1):
  ```cpp
  // before_set: false (Python raises ValueError "invalid interpolation syntax") when, after removing every "%%" and every "%(...)s" (regex %\(([^)]+)\)s), a '%' remains
  bool interp_before_set_ok(std::string_view value);
  // before_get: "%%" becomes "%", "%(name)s" is replaced by the value of lookup(ascii_lower(name)) interpolated in turn, depth limit 10; false on a '%' not followed by '%' or '(' , on a missing name, on a "%(" without ")s", on depth over 10
  bool interp_before_get(std::string_view value, const std::function<std::optional<std::string>(std::string_view)>& lookup, std::string& out);
  ```
  `savevars.h` (`ph_cfg_gcrt`; the values are the engine's `jinja::value`, as `py_literal_eval` returns them):
  ```cpp
  struct VarEntry { std::string name; jinja::value value; };
  struct VarsRead { bool ok = false; std::vector<VarEntry> vars; };
  // loadVariables (save_variables.py:23-35) over the file TEXT (a missing file is the empty text: ConfigParser.read ignores it): strict ConfigParser with interpolation; no section 'Variables' is ok and empty; each item of the section (own options, then [DEFAULT]) through before_get and literal_eval; any failure is ok=false ("Unable to parse existing variable file")
  VarsRead variables_read(std::string_view file_text);
  enum class SaveVarCode { Ok, LiteralRejected, SetValueError, ReloadFailed, HostRefusedName };
  struct SaveVarResult {
    SaveVarCode code = SaveVarCode::Ok;
    std::string file_text;           // the text Klipper would write (Ok and ReloadFailed)
    std::vector<VarEntry> vars;      // allVariables after the reload (Ok)
    std::string message;             // Klipper's text where it has one
  };
  // cmd_SAVE_VARIABLE (save_variables.py:37-59) without the file write: literal_eval(value_text); newvars = copy of `current` with newvars[varname] = value (exact-name dictionary); sorted by name (byte order); each pair through `set` (name lower-cased by optionxform, repr(value) through interp_before_set_ok, a later pair with the same lower-cased name replaces the earlier one in its position); `[Variables]\nname = repr\n...\n\n`; then loadVariables over that text.
  SaveVarResult variables_save(const std::vector<VarEntry>& current, std::string_view varname, std::string_view value_text);
  ```
  Codes: `LiteralRejected` message `Unable to parse '<value_text>' as a literal`; `SetValueError`: Klipper's `set` raised ValueError outside the `try`, an internal error and a shutdown (P5; design fact 15); `ReloadFailed`: the file was written but loading it fails (message `Unable to parse existing variable file`; e.g. a value `"%(x)s"`, whose repr passes `before_set` and fails `before_get`); `HostRefusedName`: a name with a byte >= 0x80 (Python's `lower()` is not reproduced). Deviation V1 (listed in the README of Task 18): `py_literal_eval` does not say whether Python would have raised `ValueError` (a command error) or `SyntaxError` (an internal error and a shutdown, P5); the host returns `LiteralRejected` for both and the phase 3 command turns it into a command error, never a shutdown; sets, bytes and complex literals that `ast.literal_eval` accepts are rejected too (the engine's literal parser, listed in `py_literal_deviations`).
- Oracle: `oracle_vars.py` runs the real `configparser.ConfigParser` and `ast.literal_eval` exactly as `save_variables.py` does (`loadVariables` and the body of `cmd_SAVE_VARIABLE` are quoted into the oracle; the oracle checks their text against the pinned file with a line-range hash so a change of the pin is noticed). Case formats: `interp.jsonl` `{"id", "op": "set|get", "value", "section": {name: text}, "expect": {"ok", "value"}}`; `vars.jsonl` `{"id", "op": "read", "text", "expect": {"ok", "vars": [[name, repr]]}}` and `{"id", "op": "save", "current": [[name, <python literal text>]], "name", "value", "expect": {"code": "ok|literal|set_value|reload", "file_text", "vars": [[name, repr]]}}` (the oracle maps a `ValueError` of `literal_eval` to `literal`, a `SyntaxError` to `literal` with `"python_class": "SyntaxError"` recorded; the C++ test accepts `LiteralRejected` for both).

- [ ] **Step 1:** Write `oracle_vars.py` and the generator sections (at least 40 `interp` cases and 90 `vars` cases): `interp`: `%%`, `%(a)s`, nested references, a loop (`a = %(b)s`, `b = %(a)s`: depth), a missing name, `%` at the end, `%x`, `%(`, `%()s`, names in capitals (lower-cased), a reference into `[DEFAULT]`; `vars` read: no section, empty text, one and several variables, a duplicate key, a duplicate section, a second `[DEFAULT]` option shown in `items`, `;` and `#` full-line comments, `a = 1 ; x` (fails: the value is `1 ; x`), strings with `%%`, a value that is not a literal (`abc`: fails), a list, dict, tuple, negative number, `None`, `True`; `vars` save: the cases of the notes below plus ordinary ones (new name, replaced name, a list value, a dict value, a string with quotes, a float, `True`, `None`). Check: `--update interp`, `--update vars`, `--check` print `ok` with at least 40 and 90 cases; by hand: the case `save "100%"` has `code: set_value`, the case `save "100%%"` has `file_text` `[Variables]\na = '100%%'\n\n` and `vars` `[["a", "'100%'"]]`, the case `save "%(x)s"` has `code: reload`, the case `current foo=1, save Foo=2` has `file_text` `[Variables]\nfoo = 1\n\n` (sorted `Foo` before `foo`; both lower-case to `foo`; the later pair, the OLD value, wins).
- [ ] **Step 2:** Write the failing tests in `test_savevars.cpp`: `interp_vectors`, `vars_vectors` (read and save; `vars` compared by `kj_repr` of each value), `vars_percent_in_repr_is_set_value_error`, `vars_percent_percent_changes_on_reload`, `vars_missing_interpolation_reference_fails_reload`, `vars_uppercase_name_collides_with_old_lowercase`, `vars_names_lowercased_by_set`, `vars_read_duplicate_key_is_failure`, `vars_read_duplicate_section_is_failure`, `vars_read_missing_section_is_empty_ok`, `vars_read_inline_semicolon_stays_in_value`, `vars_sorted_by_name_byte_order` (`B`, `a`, `_x` sort `B`, `_x`, `a`), `vars_write_format`, `vars_literal_rejected_covers_value_and_syntax_errors` (`abc` and `1+` both give `LiteralRejected` with message `Unable to parse 'abc' as a literal`), `vars_nonascii_name_is_host_refused`, `parser_strict_profile_duplicates` (`ParserCore` with the strict profile: `"[a]\nk: 1\nk: 2\n"` and `"[a]\n[a]\n"` fail with the two codes, the non-strict profile accepts both). Add to `cfg_tests`. Check: build fails with `fatal error: ph/cfg/interp.h: No such file or directory`.
- [ ] **Step 3:** Implement `interp.cpp`, the `strict` flag in `reader.cpp`, `savevars.cpp` (the dictionary-with-sorted-pairs logic is explicit code; `repr` is `kj_repr`).
- [ ] **Step 4:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --run './cfg_tests interp && ./cfg_tests vars && ./cfg_tests parser'`; expected `0 failed`. Default run green (the Task 7 parser tests still pass with the new flag).
- [ ] **Step 5: Commit** "ph_cfg: strict parser profile, BasicInterpolation and VariablesFile differential against save_variables"

### Task 18: Fuzz, the gate, sanitizers, limits measurement, coverage, licence guard and the as-built note (G2, G3 volumes, G5-G10)

**Files:**
- Create: `host/tools/cfg_oracle/gen_fuzz.py`, `host/tools/cfg_oracle/gate.sh`, `host/tools/cfg_oracle/cluster_coverage.sh`, `host/tools/cfg_oracle/check_paths.sh`, `host/test/cfg/fuzz_apply.h`, `host/test/cfg/fuzz_apply.cpp`, `host/test/cfg/test_fuzz.cpp`, `host/test/cfg/fuzz-seeds/small.cfg`, `host/test/cfg/fuzz-seeds/blocks.cfg`, `host/test/cfg/vectors/fuzz-slice/{reader,getter,glob,pins,save}.jsonl`, `docs/dev/config-loader-as-built.md` (extend: Task 3 created it)
- Modify: `host/tools/cfg_oracle/README.md` (deviations E1, not compared X, py_num and V1 deviations, how to read the gate output), `host/tools/cfg_diff.cpp` (commands `fuzz`, `measure`, `fuzzcrash`, `gate`), `host/include/ph/cfg/loader.h`, `host/src/cfg/loader.cpp` (`Loaded::stats`), `host/test/cfg/compare.cpp`, `host/cmake/cfg.cmake` (option `-DCFG_COVERAGE=ON` adds `--coverage -O0`, option `-DCFG_SANITIZE=ON` adds `-fsanitize=address,undefined -fno-sanitize-recover=all`), `.gitignore` (`host/test/cfg/fuzz/` is already there from Task 1)
- Test: `host/test/cfg/test_fuzz.cpp` (the committed slices) and the gate itself

**Interfaces:**
- Consumes: everything above; `host/tools/alloc_count.cpp` (`ac_live`, `ac_peak`, `ac_reset_peak`), `cfgt::sha256_hex` (Task 14).
- Produces:
  - Edit descriptors (decision 2; applied identically by `gen_fuzz.py` on `bytes` and by `fuzz_apply.cpp` on `std::string`, in order, with clamping `pos = min(pos, len)`, `len = min(len, size - pos)`, `i, j` taken modulo the line count): `{"op": "ins", "pos", "text" | "hex"}`, `{"op": "del", "pos", "len"}`, `{"op": "dup", "pos", "len", "at"}` (copy of the bytes inserted at `at`), `{"op": "rep", "pos", "len", "text" | "hex"}`, `{"op": "trunc", "pos"}`, `{"op": "swap", "i", "j"}` (swap two lines of the `\n`-split text). `fuzz_apply.h`: `std::string cfgt::apply_edits(std::string text, const nlohmann::json& edits);`.
  - Fuzz case lines (`host/test/cfg/fuzz/<kind>-<seedset>.jsonl`, gitignored; the committed slices of 300 cases per kind are `vectors/fuzz-slice/<kind>.jsonl`, made from the synthetic seeds only): reader `{"id", "seed": "small|blocks|chain:<name>", "target": <path of the edited file inside the seed tree>, "edits": [...], "sha256": <hex of the canonical result>, "ok": bool, "err": <Klipper error text or absent>, "inexact": bool}`; getter `{"id", <wrapper case without expect>, "sha256"}`; glob `{"id", "files", "pattern", "sha256"}`; pins `{"id", <pins case without expect>, "sha256"}`; save `{"id", <save case without expect>, "sha256"}`. The hash is SHA-256 of the canonical JSON of the oracle's result (Task 2 rule: `ensure_ascii`, separators `,` `:`, field order as the oracle builds it). The C++ side builds its canonical bytes with `cfgt::canon_json` (nlohmann `ordered_json`, `dump(-1, ' ', true)`: compact, `ensure_ascii`, lower-case `\uXXXX`, surrogate pairs; test `canon_json_matches_python` over 40 strings including astral characters and control characters).
  - Seed sets: `small` and `blocks` (committed, invented names: every construct of design 15.2 corpus (4) appears in at least one seed line; `blocks` carries valid autosave blocks), and `chain:<name>` for every real chain of `corpus.json` (the mutated file is chosen among the chain's files by the generator's RNG; mutation targets are weighted 1:3 toward the top file and `board_pins`/`macros` files).
  - Classes in the output of `cfg_diff fuzz`: `exact`, `inexact` (Klipper's error text or the input contains a byte >= 0x80: compared on `ok` only), `host-refused` (the C++ first Error is host-only: `ph-nonascii-name`, `ph-limit-*`, `ph-py-num`, `ph-vfs-*`; compared on the first Klipper-class diagnostic: it must equal Klipper's `err` when Klipper failed; when Klipper succeeded there is nothing to compare), `mismatch` (any other difference; the id and the first differing field are printed, at most 20 lines).
- [ ] **Step 1:** Write `gen_fuzz.py`: `--kind reader|getter|glob|pins|save --seeds <set> --count N --seed S --out <file>` (deterministic from `random.Random(S)`; `nice -n 19` is the caller's job) and `--slice` (writes the committed slices). Edit choices: constructs of design 15.2 (4) as an in-script list of byte strings (glued, spaced and indented `#`; `;` at column 0, after a space, glued; `\r\n`, lone `\r`, BOM, NUL, `\x0c`, `\x1c`, NBSP, U+2028, invalid UTF-8 as `hex`; headers `[a] junk`, `[b] c]`, `[]`, `[DEFAULT]`, `[a]]`, indented `[x]`; `=` before `:`, empty names, no delimiter; includes of every shape in the list: relative, `../`, absolute, `*`, `?`, `[ab]`, `[!a]`, hidden, `**`, magic in the directory, empty glob, directory, missing, self, mutual, diamond, indented, `[include]`, extra spaces, as the last line without a newline; autosave constructs of the list; `board_pins` forms) used as `ins`/`rep` texts, plus random byte edits (10% of edits). Getter kind: random calls over random section texts (ints with underscores, `nan`, `inf`, hex, empty, whitespace; every getter with random bounds, defaults, choices, lists). Glob kind: random trees of 1-12 names from a small alphabet including `.`, `-`, `_`, `é`, directories, random patterns with `* ? [ ] ! -`, trailing slash. Pins kind: random alias lists and descriptions. Save kind: random `set`/`remove_section` sequences over `small`, `blocks`, and the real chains (the real chains only for the 1,000 sequences the gate counts as "pending sets", since each costs 36 ms: the laptop run totals about 40 s). The reader fuzz stats file `<out>.stats.json` counts every Klipper error text class; `--stats` prints it. Check: `python3 -I -X utf8 host/tools/cfg_oracle/gen_fuzz.py --kind reader --seeds small --count 2000 --seed 1 --out host/test/cfg/fuzz/reader-small.jsonl` finishes in under 60 s and prints `reader small: 2000 cases, ok=<n> error=<m>` with `m > 400`; `--slice` rewrites the five committed slices and `--check-slice` reproduces them byte for byte.
- [ ] **Step 2:** Write the failing tests in `test_fuzz.cpp`: `canon_json_matches_python`, `fuzz_apply_ops_by_hand` (each of the six ops on `"a\nb\nc"`, values from the Python reference implementation of the same ops: `ins` pos 1 text `X` gives `"aX\nb\nc"`; `del` pos 1 len 2 gives `"a\nc"`; `dup` pos 0 len 2 at 4 gives `"a\nb\na\nc"`; `rep` pos 2 len 1 text `Z` gives `"a\nZ\nc"`; `trunc` pos 3 gives `"a\nb"`; `swap` i 0 j 2 gives `"c\nb\na"`; clamping: `del` pos 99 len 5 changes nothing, `swap` i 0 j 5 equals i 0 j 2), `fuzz_slice_reader`, `fuzz_slice_getter`, `fuzz_slice_glob`, `fuzz_slice_pins`, `fuzz_slice_save` (replay of the committed slices through the same code `cfg_diff fuzz` uses: zero `mismatch`; the seed trees `small` and `blocks` are read from `fuzz-seeds/`). Add to `cfg_tests`. Check: build fails with `fatal error: fuzz_apply.h: No such file or directory`.
- [ ] **Step 3:** Implement `fuzz_apply.cpp`, `cfg_diff fuzz <kind> <file> [--seeds-dir D] [--chains-dir D]` (reader cases build the seed tree in a `MemBackend` or `DirBackend`, apply the edits to the target, `run_reader_case`, hash, classify), `cfg_diff measure <chains-dir> <name>` (loads the chain 20 times through `DirBackend`, prints `measure <name>: peak_heap=<bytes> max_open_text=<bytes> bytes_per_sec=<n>`, exit 1 when peak_heap > 460800 (450 KB) or max_open_text > 133120 (130 KB), G8; `Loaded::stats` carries `peak_open_text_bytes` and `files_read`; the arena chunk allocator is `operator new` so `ac_peak()` sees it), `cfg_diff fuzzcrash <seconds> <seed>` (random mutation of the seed texts through `load_main_config` with no oracle, for the given wall time, printing `fuzzcrash: <n> cases, 0 crashes`), `cfg_diff gate <test/cfg dir>` (runs every comparison of Tasks 8, 9, 10, 11, 14, 15, 16, 17 over the files it finds and prints the table below). Check: the slice tests pass: `host/tools/jogelab-test.sh --name cfg --target cfg_tests --run './cfg_tests fuzz && ./cfg_tests canon'` prints `0 failed`.
- [ ] **Step 4:** Write `gate.sh` (laptop, one command; it runs the stages in order and stops at the first failing one): (1) `python3 host/tools/ratos_oracle/make_golden.py` and `python3 -I -X utf8 host/tools/cfg_oracle/make_corpus.py --check`; (2) `--check` of `gen_reader_vectors.py` and every `gen_unit_vectors.py` section; (3) the fuzz generators with `nice -n 19`: reader 100,000 synthetic (50,000 per seed set `small`, `blocks`; P3) and 25,000 real-chain, getter 100,000, glob 50,000, pins 50,000, save 20,000, each only when the target file is missing or older than its generator (`--force` regenerates; the real-chain reader file takes about 15 minutes of laptop CPU once); (4) `host/tools/jogelab-test.sh --name cfg --target cfg_tests --target cfg_diff --run './cfg_diff gate $HOSTSRC/test/cfg'`; (5) the stages of steps 5 to 8 below. It prints, and `cfg_diff gate` produces, exactly these lines (numbers are results; the pass criterion is on the right):
  ```
  G1 reader vectors        exact=<n> host-refused=<n> inexact=<n> mismatch=0      mismatch must be 0
  G1 chains (via dir)      <k> chains (>= 11: owner, baseline, 2 variants, oracle-root, >= 6 generated)   mismatch=0
  G2 reader fuzz           small+blocks <n> chain <n> exact inexact host-refused mismatch=0   n >= 100000 and 25000
  G2 catalogue             <text>: <count> for each text of the design 15 catalogue that the reader can produce   every count >= 20
  G3 getters/glob/pins/save <n> each: 100000 / 50000 / 50000 / 20000   mismatch=0
  G3 save sequences        pending-set sequences against the real cmd_SAVE_CONFIG: >= 1000   mismatch=0
  G3 vars                  <n> cases   mismatch=0
  G4 macro specs           oracle-root 188+5, baseline 189+5 (and owner)   mismatches 0
  G5 pack path             vectors and chains via PackBackend   mismatch=0
  G6 kinds                 unlisted=[] for every chain
  G8 limits                every limit test passed; baseline peak_heap=<..> (<= 460800) max_open_text=<..> (<= 133120); bytes_per_sec=<..>
  ```
  Check: `host/tools/cfg_oracle/gate.sh --dry-run` prints the stage list and the generator commands without running them.
- [ ] **Step 5:** G7, probe then run. Probe: `host/tools/jogelab-test.sh --name cfg --run 'echo "int main(){}" > /tmp/p.cc && (g++ -fsanitize=address,undefined /tmp/p.cc -o /tmp/p && /tmp/p && echo ASAN_UBSAN_OK) 2>&1 | tail -3; (g++ -fsanitize=undefined /tmp/p.cc -o /tmp/p2 && /tmp/p2 && echo UBSAN_ONLY_OK) 2>&1 | tail -3'` (the compute nodes have no network, so a missing library cannot be installed: this tells what the cached rootfs has). Record the printed lines in `docs/dev/config-loader-as-built.md` under `## G7 probe`. Run: with `ASAN_UBSAN_OK`: `host/tools/jogelab-test.sh --name cfgasan --run 'cmake -S $HOSTSRC -B ../asan -G Ninja -DCFG_SANITIZE=ON >/dev/null && ninja -C ../asan cfg_tests cfg_diff && ../asan/cfg_tests && ../asan/cfg_diff gate $HOSTSRC/test/cfg'` must print `0 failed` and the gate table with `mismatch=0`, then (a separate job: the slurm limit is 30 minutes) `--run '... ../asan/cfg_diff fuzzcrash 600 7'` prints `fuzzcrash: <n> cases, 0 crashes`. With only `UBSAN_ONLY_OK`: the same with `-DCFG_SANITIZE=ON` using `-fsanitize=undefined` (change the option's flags in `cfg.cmake` and record it). With neither: build with `-D_GLIBCXX_ASSERTIONS -fstack-protector-all -O1` through `CMAKE_CXX_FLAGS`, run the same commands, and write "no sanitizer in the rootfs" into the as-built note; G7 is then reported as partly met, not as passed.
- [ ] **Step 6:** Coverage (G9): write `cluster_coverage.sh` (configures `../cov` with `-DCFG_COVERAGE=ON`, builds `cfg_tests` and `cfg_diff`, runs `cfg_tests` and `cfg_diff gate`, runs `gcov -n` on every object of `src/cfg` and prints the per-file `Lines executed` lines and a total computed with `awk`). Run `host/tools/jogelab-test.sh --name cfgcov --run 'sh $HOSTSRC/tools/cfg_oracle/cluster_coverage.sh'`; expected final line `src/cfg lines executed: <p>% of <n>` with `p >= 95`. A file below 90% gets tests (named after the uncovered branch) in the task that owns it, as a fix commit on top; do not lower the number.
- [ ] **Step 7:** Licence and additivity guard (G10): write `check_paths.sh` (laptop): (a) with `M=$(git log --merges --grep='^merge ratos-on-esp' -1 --format=%H)` (the Task 1 merge commit), `git diff --stat $M HEAD -- host/src/machine.cpp host/src/machine_pro.cpp host/src/boardcfg.cpp host/src/board_session.cpp host/src/config_ini.cpp firmware` prints nothing (checked at planning time: the commits of `ratos-on-esp` that Task 1 merges touch `host/src/gcode_rt/macro.cpp` only among `host/src` and nothing in `firmware/`); (b) `git ls-files` contains nothing under `host/test/cfg/golden/`, `host/test/cfg/ref/`, `host/test/cfg/fuzz/`, `host/test/ratos/pack/`, `host/test/ratos/ref/`, `host/test/ratos/golden/`; (c) no committed file other than `docs/configs/*.cfg`, `host/test/cfg/fuzz-seeds/*.cfg` has the extension `.cfg`; (d) the names of the macros of `host/test/ratos/golden/macros_raw.json` (read at check time, never written out) do not occur in any committed file under `host/test/cfg`, `host/tools/cfg_oracle`, `docs/dev`, `docs/superpowers` (`git grep -F -f <names file in $TMPDIR>` prints nothing; the names file is deleted at the end); (e) `git diff $M HEAD -- host/CMakeLists.txt` is exactly the one added line `include(cmake/cfg.cmake)`. Check: `host/tools/cfg_oracle/check_paths.sh` prints `check_paths: ok (5 checks)`.
- [ ] **Step 8:** Write the as-built note: extend `docs/dev/config-loader-as-built.md` with one paragraph per task 1 to 17 in the style of `docs/dev/macro-runtime-as-built.md` (what the plan said, what was true, what changed: signatures that could not work, facts the reference code contradicted, helpers that did not exist), the G7 probe, the Task 3 L2 result, the measured numbers of G8 (peak heap, open text, bytes per second), the coverage total and the list of owner decisions open (O1-O12 of the design that phase 1 did not settle: none is settled by phase 1; O3 rows are `reviewed = false`). Extend `host/tools/cfg_oracle/README.md` as listed under Files. Run the whole of `gate.sh` once end to end. Check: `host/tools/cfg_oracle/gate.sh` ends with `GATE G1-G10: PASS` (every line of the table above meets its criterion, the sanitizer line says which tool ran) and `host/tools/cfg_oracle/check_paths.sh` ends `ok`; `host/tools/jogelab-test.sh --name cfg` ends `100% tests passed` with `ph_tests`, `gcode_rt_tests`, `ratos_diff` at their original pass counts (13294, 6248, 936 of 936).
- [ ] **Step 9: Commit** "ph_cfg: fuzz generators and slices, gate, sanitizer and coverage runs, path guard, as-built note"; then the tag: `git tag ph_cfg-p1` (local, never pushed).

## Out of this plan

Each later phase, with what it needs from this one (design section 16). Nothing below is started by phase 1.

- **Phase 2 (PC), module schemas and the facade.** (a) Schema generator and content for the 35 non-macro kinds (AST scan of `klippy/extras/*.py` at the pin, hand review, `when` predicates): needs `ConfigWrapper`, `AccessTracker`, `ModuleRunner`, `check_unused`, `SettingEntry`, `PyVal`, and the oracle layer (`common.py`, `oracle_wrapper.py`, `FakePrinter`). (b) L2 as the gate for `settings`: needs the Task 3 spike result in `docs/dev/config-loader-as-built.md` (a working `l2/run_l2.sh`, or the written reason it does not run). (c) `cfg::LegacySection` and `Config::parse(text)` through `MemBackend`: needs `ConfigStore` (`find`, `get_raw`, `options`, `Origin` for `line_of`), `ConfigWrapper`, `Loaded`, and `host/test/cfg/plans/plan_characterisation.json` (Task 13; the inline configurations of `test_kboard.cpp` and `test_machine.cpp` are added to `plan_dump` then). (d) Lazy status views and the mutation-safety test: need `ConfigSnapshot` (`store`, `settings`, `warnings`) and `StatusRegistry::add` (`host/include/ph/gcode_rt/status.h:13-22`). (e) The pin-name universe of the SKR 2 (O11): needs `PinSpace` and `PinResolver`. (f) `macro_specs` wiring into `MacroStore::load_macro` / `load_delayed` and `VariablesFile` into the `SAVE_VARIABLE` command: need `ph_cfg_gcrt` (`macro_specs`, `variables_read`, `variables_save`) and the macro runtime's wiring plan.
- **Phase 3 (firmware).** `skipper16` tier and one USB flash (O1), vendored LittleFS, `FlashVfs` backends of `FileSource` and `FileSink`, upload endpoints, boot recovery, `FlashGate`, the SAVE_CONFIG UI: need `FileSource`, `FileSink`, `Vfs` (mount table, physical `..`), `PackReader`, `PackBackend`, `pick_slot`, the RPK1 layout of Task 14 (`esp_partition_read` becomes a `PackReader`; `esp_rom_crc32_le(0, ...)` equals `crc32_update(0, ...)`), `AutoSave`, `SavePlan`, `Clock`, `SeqClock` (O6), `Limits` and the G8 figures as the budget to compare the board against, `LoadReport::startable()`. The `config_set_option` fix (S2.1, moved here by P2) and the 11 callers becoming `AutoSave::set` (O7). `build_config_plan` / `bind_to_board` split: needs `PinSpace` and `Loaded`. Exceptions on in the firmware build for the code that uses `ConfigWrapper` (U15), checked when the macro runtime lands.
- **Phase 4.** Bindings file and UI (`Overrides` of Task 12 gains its file format), substitutions for `temperature_mcu` and `temperature_host` (O4), option-level policy completion, remaining kinds, the macro reference scan: need `classify`, `find_kind`, `KindInfo`, `OptInfo` and the section policy table with its `reviewed` flags.

## Self-review

Made after the last task was written, against the design and the sources. What was checked and how, and what was not.

**Every phase 1 requirement has a task** (design section 16 steps and gate items): S0a Tasks 1-3; S0b Task 13; S0c Task 3 (L2 spike); S1 Tasks 4-8 (R1-R16, R27-R30: string rules and limits 4, paths and file system 5, glob 6, parser and store 7, includes, file reader, `Diag`, collect-all, `cfg_diff` 8); S2 Task 9 (R17-R19); S3 Task 10 (R20-R25); S4 Task 11 (design 7, R26 for `mcu`, `board_pins`); S5 Task 12 (11.2, G6); S6 Task 14 (12.2, 12.4, G5); S7 Task 15 (9.1, section 8 as plain C++, G4, R26 whitespace-only section name); S8 Task 16 (10.1, O6 clock); S9 Task 17 (10.3, P5); the gate G1 Tasks 3, 8, 9; G2, G3 volumes, G7-G10 Task 18; G4 Task 15; G5 Task 14; G6 Task 12; G10 first check Task 13. S2.1 is moved out of phase 1 (P2) and listed above.

**Review Focus lines have their tests**: 1 `parser_tab_hash_adds_blank_line_semicolon_does_not` (Task 7), `board_pins_blank_and_comment_lines_in_aliases` (11); 2 `include_option_after_include_is_no_section_header`, `include_diamond_reads_twice_later_wins` (8), `glob_sorted_by_codepoint_dash_before_dot`, `glob_hidden_rule_depends_on_pattern_dot` (6); 3 `autosave_header_on_first_line_is_regular_text`, `autosave_no_header_but_marker_line_is_corrupt`, `strip_duplicates_tokenizer_cases`, `autosave_parse_error_names_top_file` (9); 4 `getter_default_object_kept_int_zero`, `getter_records_before_bounds`, `getter_nan_passes_bounds`, `getter_bound_text_int_vs_float` (10); 5 `pins_alias_null_is_ordinary`, `pins_alias_chain_back_propagation`, `pins_invalid_description_modifier_order`, `pins_share_key_as_written` (11). Each name appears in the step that writes the failing test of its task (grep: `grep -c '<name>' docs/superpowers/plans/2026-11-26-config-loader-phase1.md` is at least 2 for each, the Review Focus line and the task).

**Names and types are consistent across tasks** (checked by reading the Interfaces blocks against each other): `Origin`, `Span`, `ConfigStore` (Task 7) are used unchanged by Tasks 8-17; `Diag`, `LoadReport`, `Sev` (Task 8) by 9, 10, 11, 12, 15, 16, with `Diag::inexact` (P7) and `waived` (12); `PyVal`, `Dflt`, `PyNum`, `ConfigWrapper`, `AccessTracker`, `SettingEntry` (Task 10) by 11, 15, 16, 17; `ModuleRunner` (11) by 15; `Loaded` fields grow in Task 9 (`autosave`, `warnings`) and Task 18 (`stats`) only; `FileSource`/`FileSink`/`MemBackend`/`Vfs` (Task 5) by 6, 8, 14, 16; `ParserProfile` grows `strict` in Task 17 only. `std::span` is nowhere (C++17).

**Commands were read against the tooling, not run**: `host/tools/jogelab-test.sh` options (`--name`, `--target` repeatable, `--run`, `$HOSTSRC`, run output in `<NAME>/run.out` with stdout and stderr together: `host/tools/jogelab-build.sbatch:68-75`), the 30-minute Slurm limit (`#SBATCH --time=00:30:00`, which is why the 10-minute fuzz run is its own job), `jogelab-test.sh` copying `docs/configs` and every `host/` path except `test/ratos/ref/` (so `test/cfg/ref`, `golden`, `fuzz` and `test/ratos/pack` do travel), the default target list in the sbatch, ctest names. Not run by the author of the plan: any C++ build, any ctest, any cluster job, `make_golden.py` in the worktree, `fetch_refs.py --update`, the counts quoted from the draft (`refs: 2 files fetched, 53 already cached, 55 total`, `golden.sha256: verified (9 files)`, `188 5`: the last two were read from the files on `ratos-on-esp`, the first is arithmetic on the 56-line manifest), the Configurator generation of the six variants (U12), and the ASan/UBSan availability (Task 18 probes it).

**Values quoted as results were measured in the planning session** on CPython 3.12.3 with Klipper's own `configfile.py` (reader error texts, include cases, autosave cases, `_strip_duplicates`), CPython's `glob` and `posixpath`, `configparser.ConfigParser` and `ast` (save_variables cases), the oracle's `macros_raw.json` shape, and `pins.py`/`board_pins.py`/`mcu.py` fetched at the pin into a scratch directory outside every repository (their texts were read for Tasks 11 and 15). Vectors, not these quotations, are the standard: where a quotation and a vector differ, the vector wins and the quotation is a plan error to record in the as-built note.

**Known weak points**: (1) Task 18 is the largest task; if it is split, the cut is after Step 3 (fuzz machinery) and before Step 4 (gate and the cluster runs); (2) `cfg_diff chains` needs Task 3's generated variants: if fewer than six generate, G1 as written cannot pass and the gate line says so rather than weakening it; (3) the host cannot tell `ValueError` from `SyntaxError` of `ast.literal_eval` (V1), so one P5 behaviour (shutdown on a `SyntaxError`) is a documented deviation, not a reproduction; (4) the plan is about 1.8 times the length of the design sections it implements, most of it test names with exact values: the design has none.

