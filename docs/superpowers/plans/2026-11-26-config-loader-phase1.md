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
  - `parser_error_missing_header_text_and_midbuffer_state`: `"k: v\n"` gives `MissingSectionHeader` with text `File contains no section headers.\nfile: 'x.cfg', line: 1\n'k: v\n'`; `"[a]\nx: 1\n"` + text before a header cannot happen mid-buffer, so the mid-buffer case is the include case of Task 8 (`include_option_after_include_is_no_section_header`).
  - `parser_error_parsing_errors_collects_every_bad_line`: `"[a]\njunk\nk: v\nmore\n"` gives `ParsingError` with text `Source contains parsing errors: 'x.cfg'\n\t[line  2]: 'junk\n'\n\t[line  4]: 'more\n'` (the repr keeps `\n` except on the buffer's last line, which here has none because the buffer ends after `more\n`: the last element is the empty string after the final newline, so `more\n` keeps its newline); `"[a]\n= x\nk: 1\n"` gives `Source contains parsing errors: 'x.cfg'\n\t[line  2]: '= x\n'`.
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
- Modify: `host/include/ph/cfg/result_json.h` (`host/test/cfg/result_json.{h,cpp}`: add `run_reader_case`, `result_json`), `host/cmake/cfg.cmake` (sources; `ph_cfg_testkit` gets `compare.cpp`; new `cfg_diff` executable from `tools/cfg_diff.cpp` + `tools/alloc_count.cpp` linking `ph_cfg_pc` and `ph_cfg_testkit`, not in ctest), `host/tools/jogelab-build.sbatch` (nothing: `cfg_diff` is built by `--target cfg_diff`)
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
  - `include_glob_order_dash_before_dot`: `g/a.cfg` (`[a] v: 2`... ) and `g/a-b.cfg` with `[include g/*.cfg]` then `[z]`: read order `g/a-b.cfg`, `g/a.cfg`; the later file wins (`v` is the value of `a.cfg`).
  - `include_recursive_text_names_raw_filename`: main includes `a.cfg`, `a.cfg` includes `main.cfg`: `Recursive include of config file '/v/main.cfg'`.
  - `include_missing_nonmagic_is_error_but_empty_magic_is_fine`: `[include nodir/x.cfg]` gives `Include file '/v/nodir/x.cfg' does not exist`; `[include nodir/*.cfg]` loads with no error.
  - `include_directory_is_unable_to_open`: `[include sub]` with a directory `/v/sub` gives `Unable to open config file /v/sub`.
  - `include_indented_header_is_continuation_text`: `"[a]\nk: 1\n  [include x.cfg]\n"` gives `k = "1\n[include x.cfg]"`, `files` is only the main file; `[include  x.cfg ]` (two spaces, trailing space) includes `x.cfg`.
  - `include_header_with_dotdot_goes_through_physical_resolution`: `[include sub/../x.cfg]` loads; `[include nodir/../x.cfg]` gives `Include file '/v/nodir/../x.cfg' does not exist` (P6).
  - `read_universal_newlines_cr_cr_lf_is_two_newlines`: file bytes `"[a]\r\rk: 1\r\n"` reads as `"[a]\n\nk: 1\n"` (`read_config_file`); `"a\rb"` is `"a\nb"`.
  - `read_invalid_utf8_is_unable_to_open`: bytes `"[a]\nk: \xFF"` give `Unable to open config file /v/main.cfg`, `ok == false`; a file with a NUL byte and one with U+0085 inside a value load (only `\n` splits lines); BOM: `"\xEF\xBB\xBF[a]\n"` gives `parse.no-section-header` with `inexact == true`.
  - `collect_all_continues_after_missing_include`: main `"[include nope.cfg]\n[include ok.cfg]\n"` gives two diags only if `ok.cfg` is also bad; with a good `ok.cfg` one Error (`include.missing`, `klipper_first == true`) and the sections of `ok.cfg` present.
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
  - `autosave_find_return_values`: `find_autosave_data("[a]\n")` is regular `"[a]\n"`, autosave `"\n\n"`, warning 0; `"[a]\n" + H` is the same pair; `"[a]\n" + H + "#*# [a]\n#*# k = 9\n#*#\n"` is autosave `"\n[a]\nk = 9\n\n"` (the first line after the header is `#*# [a]`; the trailing `#*#` line gives an empty line: the text is `"\n[a]\nk = 9\n" + "" + "\n"`, see the vector); a block followed by `junk` is warning 2 with autosave `""` and regular = the whole text; `"#*#x"` as a tail line is warning 2.
  - `autosave_header_on_first_line_is_regular_text`: the text `blk` without its leading newline loads with zero sections and warning 1 (the `"\n#*# "` rule fires inside the "regular" part).
  - `autosave_no_header_but_marker_line_is_corrupt`: `"[a]\nk: 1\n#*# x\n"` gives section `a` {k=1}, warning 1, autosave store empty.
  - `autosave_block_loses_to_regular_value_silently`: `"[a]\nk: 1\nj: 2\n" + blk` gives config `a` {k=1, j=2} (`k = 9` is commented out), autosave store has section `a` with NO options, no warning.
  - `autosave_parse_error_names_top_file`: `"[a]\nk: 1\n" + blk + "#*# [t\n"` gives `Source contains parsing errors: '/v/main.cfg'\n\t[line  4]: '[t\n'` (the block text is `"\n[a]\nk = 9\n[t\n"`... see the vector for the exact tail; the file named is the top file, not `*AUTOSAVE*`).
  - `autosave_junk_after_block_is_a_regular_parse_error`: `"[a]\nk: 1\n" + blk + "junk\n"` gives `Source contains parsing errors: '/v/main.cfg'\n\t[line  9]: 'junk\n'`.
  - `strip_duplicates_tokenizer_cases`: with a store of `"[a]\nmy-opt: 1\nk: 2\n"`, `strip_duplicates("[a]\nmy-opt = 3\n  cont\nk = 4;x\n[a] junk\nk = 5\n[b]\nk: 1\n", store)` is `"[a]\nmy-opt = 3\n  cont\n#k = 4;x\n[a] junk\nk = 5\n[b]\nk: 1\n"` (the field of `my-opt` is `my`, absent: kept; `k = 4;x` duplicates `k`: commented, with the `;` inside the line; `[a] junk` makes the section `a] jun` (`pruned_line[1:-1].strip()`), so `k = 5` is not a duplicate); a duplicate field's indented continuation lines are commented too; a blank or comment-only line changes no state.
  - `strip_duplicates_empty_section_name_tests_defaults`: store `"[DEFAULT]\nd: 1\n[ ]\nq: 1\n"`, text `"[ ]\nd = 5\nnew = 6\n"` becomes `"[ ]\n#d = 5\nnew = 6\n"` (`[ ]` strips to `''`, `has_option('', 'd')` tests only `[DEFAULT]`); the loaded config has section `" "` with options `d=1` (from DEFAULT), `q=1`, `new=6`, and the autosave store has section `" "` with `new=6` only.
  - `autosave_default_section_in_block_leaves_autosave_sections_empty`: block `"#*# [DEFAULT]\n#*# x = 1\n"` adds `x` to the defaults of `config` and `Loaded::autosave->sections()` is empty (so `check_unused`, Task 10, does not exempt `x`).
  Add to `cfg_tests`. Check: build fails with `fatal error: ph/cfg/autosave.h: No such file or directory`.
- [ ] **Step 2:** Implement `autosave_read.cpp`: `find_autosave_data` and `strip_duplicates` ported line by line (the comment regex `[#;].*$` is `find_first_of("#;")`; the field regex `[^A-Za-z0-9_].*$` cuts at the first byte outside that set; `pruned_line[0].isspace()` and `[1:-1]` work on code points through `utf8_decode`), and the `load_main_config` change.
- [ ] **Step 3:** Run `host/tools/jogelab-test.sh --name cfg --target cfg_tests --target cfg_diff --run './cfg_tests autosave && ./cfg_tests strip && ./cfg_tests include && ./cfg_diff reader $HOSTSRC/test/cfg/vectors/reader/autosave.jsonl && ./cfg_diff chains $HOSTSRC/test/cfg/golden/chains $HOSTSRC/test/cfg/ref/chains'`; expected `0 failed`, `mismatch=0` for both `cfg_diff` calls (the chains now compare the `autosave` and `warnings` fields too: the stored `owner` chain has an autosave block). Default run green.
- [ ] **Step 4: Commit** "ph_cfg: autosave find, strip duplicates, merge, with differential vectors"
