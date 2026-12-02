# Configuration loader (ph_cfg), phase 1: as built

Each task of `docs/superpowers/plans/2026-11-26-config-loader-phase1.md` appends a section: interfaces as built, every deviation
from the plan with its reason, and the notes later tasks need. Where this file and the plan disagree, this file wins.

## Baseline counts after the merge

Measured on the cluster (`host/tools/jogelab-test.sh --name cfg1`, 2026-12-01) at branch `config-loader` after the merge commit
`37389c0` (the merge of `ratos-on-esp` up to `86022f8`, made in the fix round of task 1; the earlier merge `d3a6c37` was already in).
Task 18 compares against these numbers, not against any written before the merge.

| Program | Result |
|---|---|
| default run (`ctest`) | `100% tests passed, 0 tests failed out of 6` (ph_tests, ph_tests_fixed, oled_tests, gcode_rt_tests, gcode_rt_diff_synthetic, ratos_diff); `86022f8` added `gcode_rt_diff_synthetic` to ctest |
| `ph_tests` | 13352 passed, 0 failed |
| `gcode_rt_tests` | 8685 passed, 0 failed |
| `ratos_diff $HOSTSRC/test/ratos/golden --skip-if-missing --groups 10` | cases 936, match 936, mismatch 0 (193 macros with cases, all match in every case) |
| `gcode_rt_diff --synthetic` | scenarios 48, match 48, mismatch 0, state-violations 0, leaks 0 (now in ctest) |
| `gcode_rt_diff $HOSTSRC/test/ratos/golden` (built with `--target gcode_rt_diff`, not in ctest) | scenarios 2199, match 2199, mismatch 0 (case 936, fault 135, perturb 1128) |

`python3 host/tools/ratos_oracle/make_golden.py` (re-run after the merge) ends `golden.sha256: verified (9 files)`; `macros_raw.json`
has 188 macros and 5 delayed gcodes (`188 5`). The counts equal those measured before the merge at `d3a6c37` (13352 / 8685 / 936; 48 and
2199): `86022f8` changed limits and one test line but no pass count. The ctest total rose from 5 to 6 because of the new test.


Re-checked 2026-12-01 at 2f30304 (after merging a25cb8f, which adds gcode_rt_diff to the default cluster targets) from a
CLEAN build directory: "100% tests passed, 0 tests failed out of 6". Before that merge the default run from a clean build
directory failed gcode_rt_diff_synthetic as "Not Run" (the Task 1 reviewer's finding); the 6-of-6 row above held only in a
build directory where gcode_rt_diff had been built earlier.

## Task 1: Reference reading, bring-up, notes, and amending the design

No code. Files: `docs/dev/config-loader-reference-notes.md` (sections N1 to N9), this file, design amendments, `host/tools/ratos_oracle/fetch_refs.py`,
`host/tools/ratos_oracle/refs.sha256`, `.gitignore`.

- `fetch_refs.py` `KLIPPER_FILES` gained `pins.py`, `board_pins.py` (from `klippy/extras/board_pins.py`), `mcu.py`, `stepper.py` and `msgproto.py`.
  `fetch_refs.py --update` ended `refs: 5 files fetched, 53 already cached, 58 total; hash check ok`; no old hash changed; a second run ends `hash check ok`.
  The new files sit flat under `host/test/ratos/ref/klippy/` (gitignored).
- `.gitignore` gained `host/test/cfg/ref/`, `host/test/cfg/golden/`, `host/test/cfg/fuzz/`, `host/test/ratos/pack/`.
- Design amendments: 18 lines carrying `plan, task 1)` (P1 to P8, U3 and U6 settled, section 14 refused paths, G2 counts, G10, the N9 re-checks);
  31 `Amended 2026-11-26` lines in all.
- Deviations from the plan: (1) the plan's citation of `glob.py:126-130` for the hidden-name rule is `glob.py:105-109` in this interpreter's file
  (the rule itself is as the plan says); (2) design row 10 corrected (indented `[include x]` after an option line is a continuation); (3) amendments for table
  rows and code blocks stand under the table or fence, not between rows, so the markdown stays valid; (4) the second `ratos-on-esp` merge (`e274c55`, `86022f8`) was refused by the classifier in the first attempt and done in the fix round as `37389c0`; the baseline table was re-measured after it.
- Notes for later tasks: `_find_autosave_data` with a header on line 1 returns the corrupt result, not a clean "no header" (N7); a second
  header right after the first is accepted as block text (N7); `getlists` on an `aliases` value with a newline instead of a comma is the
  `must have 2 elements` error (N4, run today); `glob` with a trailing slash returns the slash (N2); the include-chain depth of the owner
  chain is 4 nested `_parse_config` calls (N9).
- Fix round: besides the merge, the reviewer's open point on N6 is recorded here for Tasks 9 and 10: `SaveVariables.__init__`
  (`save_variables.py:15-16`) can raise `OSError` from `open(filename, 'w')` when the directory is unwritable; that is not a `command_error`,
  so Klipper does not turn it into `config.error`. Task 9 or 10 must decide how the C++ side reports it. Do not run a cluster job while
  `make_golden.py` is writing `host/test/ratos/golden` (rsync fails with code 23).

## Task 2: Oracle foundation and the hand-written reader vectors (recorded in Task 3 from the Task 2 report)

All files under `host/tools/cfg_oracle/`, run as `python3 -I -X utf8 <script>`.

- `common.py`: `PYVER = '3.12.3'`; `HOST`, `REF_DIR`, `REFS_SHA`; `load_klipper(name)` (`configfile`, `pins`, `board_pins`, `save_variables`; checks the file against
  `refs.sha256`, raises `SystemExit('<file> sha256 differs from refs.sha256')`); `FakePrinter(config_file)` (nested `command_error`, `get_start_args()`,
  `lookup_object(name, default=None)` which always returns the gcode stub with `register_command` and `request_restart`); `scratch_dir()` (fresh directory under
  `/dev/shm`, `$TMPDIR` with a warning if it is missing); `canon(obj)`; `file_bytes(value)`; `VRoot(files)` (`.root`, `.real(vpath)`, `.to_v(text)`);
  `real_save(main_path, sets, removes) -> str` (the real `ConfigAutoSave.set`, `remove_section`, `cmd_SAVE_CONFIG`; gcode errors propagate as `FakePrinter.command_error`).
- `oracle_reader.py`: `run_case(case)`, `run_edit_case(chain_dir, target, new_bytes, main='printer.cfg')` (the `main` keyword is an addition to the plan's
  signature; copytree follows symlinks; texts map the scratch copy to `/v`), `load_real(main_real, to_v)`, `--selftest`.
- `gen_reader_vectors.py`: `--update`, `--check`, `--catalogue`, `--interp-diff`. 293 cases in `host/test/cfg/vectors/reader/{parser,include,autosave}.jsonl`;
  manifest `host/test/cfg/vectors.sha256` (first line `# python 3.12.3`). 74 of the 293 have `ok=false`.
- Result fields in fixed order: `ok`, `error{class,text}`, `files`, `sections`, `defaults`, `autosave{found,sections,defaults}`, `warnings`, `raw_config`.

Notes later tasks and the C++ comparison must follow (they are baked into the expected values):

1. `'/v/'` in the TEXT of a vector file means an absolute path: the oracle rewrites it to the scratch path when it writes the file (text files only, not `{"hex"}`)
   and maps the scratch path back to `/v` in every reported text.
2. A case file key ending in `/` makes an empty directory (an addition to the plan's case format).
3. `autosave.found` means "the block text returned by `_find_autosave_data` is non-empty". It is true for a header followed by an empty block (the real code
   returns `'\n\n'`), false after a corruption warning and when `ok=false`. A file with no header and no corruption gives `found=false` too. The C++ reader or the
   comparison must reproduce this meaning, or derive "header present" separately.
4. `sections` and `defaults` come from the parser's private `_sections` and `_defaults` (no inherited defaults in a section's options); `raw_config` uses `options()`
   order, so inherited defaults come last. The returned `sections` is the merged regular parser after `load_main_config`, which already has the autosave block appended;
   `autosave` holds the autosave-only parser.
5. Klipper opens files in text mode, so lone `\r` and `\r\n` become `\n` before parsing; the C++ reader's CR and CRLF handling must match. Invalid UTF-8 (a `{"hex"}`
   file) gives `Unable to open config file <path>` (Klipper catches the decode error as a failed open).
6. Only `ConfigFileReader.read_config_file` (file order) and `ConfigAutoSave._find_autosave_data` (`found`) are wrapped, recording only; `append_fileconfig` is not.
7. Open concerns of Task 2: `run_edit_case` and `real_save` had no committed test then; Task 3 now exercises `real_save` (the `+block` chains); `run_edit_case` is
   exercised by the fuzz tasks (Task 18). 74 of the 293 vectors are rejections; the comparison must follow the result fields exactly, including the silently
   dropped autosave duplicate.

## Task 3: Real-chain corpus, Configurator variants, and the L2 spike

Files: `host/tools/cfg_oracle/fetch_tree.py`, `make_corpus.py`, `ratos_tree.sha256` (920 lines: the comment line plus 919 files), `corpus.json`, `corpus.sha256`,
`l2/run_l2.sh`, `l2/l2_node.sh`, `l2/l2_dump.py`; `README.md` gained three table rows. Nothing generated is committed: `host/test/cfg/ref/tree/`,
`host/test/cfg/ref/chains/`, `host/test/cfg/ref/oracle-root/`, `host/test/cfg/golden/chains/` and `host/test/cfg/golden/l2/` are gitignored (the existing `.gitignore`
lines cover them).

### Interfaces as built

- `fetch_tree.py [--update] [--tarball F]`: `gh api repos/Rat-OS/RatOS-configurator/tarball/<pin>`, extracts `configuration/` into `host/test/cfg/ref/tree/`, verifies
  every file against `ratos_tree.sha256` (also extra and missing files). Prints `tarball sha256 <hex>` and `tree: 356 cfg files, manifest ok`. Python names:
  `TREE`, `MANIFEST`, `sha256_file(path)`, `walk(root)` (sorted relative paths), `verify(root) -> [problems]`, `COMMIT`.
- `make_corpus.py --update | --check | --generate`; Python names later tasks may import: `CHAINS`, `ORACLE_ROOT`, `GOLDEN`, `run_chain(chain_dir, main) -> result`,
  `counts(result)`, `chain_dir(name)`, `main_of(name)` (`printer.cfg`, or `RatOS.cfg` for `oracle-root`), `entry_list()`, `STORED`, `DERIVED`, `GENERATED`.
  `--check` verifies the tree manifest, `corpus.sha256`, that each chain's `RatOS/` equals the tree byte for byte, re-runs the real reader on every chain and compares
  the counts in `corpus.json` and the golden file; it ends `corpus ok: 19 entries (8 generated, 6 derived, 0 failed)`. `--update` is deterministic (run twice,
  `corpus.sha256` byte-equal).
- Chains: `host/test/cfg/ref/chains/<name>/` is a real directory with `printer.cfg`, `RatOS.cfg`, `ratos-variables.cfg` (and `sensorless-homing-x.cfg` / `-y.cfg` for the
  sensorless variants) and `RatOS/`. Goldens: `host/test/cfg/golden/chains/<name>.json` = canonical JSON (`common.canon`) of the `load_real` result, one line, main
  `/v/printer.cfg` (`/v/RatOS.cfg` for `oracle-root`). Paths in texts are `/v/...`.
- `corpus.json`: `{"tree_commit", "python", "entries": [...]}`; entry = `name`, `kind` (`stored`, `oracle-root`, `derived`, `generated`, `failed`), `choices` (words), `files_read`,
  `sections`, `options`, `macros`, `delayed`, `kinds`, plus `ok` and `error_class` (added; a Klipper error would be a result). `failed` entries carry `error` instead of counts.
  `corpus.sha256`: `<sha256>  chains/<name>/<file>` (or `oracle-root/<file>`) for every file except the `RatOS/` copies (those are covered by `ratos_tree.sha256`).

### Counts measured (all ok=true, no Klipper error)

| entry | kind | files | sections | options | macros | delayed | kinds |
|---|---|---|---|---|---|---|---|
| owner | stored | 23 | 236 | 586 | 189 | 5 | 37 |
| baseline | stored | 23 | 236 | 587 | 189 | 5 | 37 |
| variant-extruder-e0, variant-hotend-rapido-uhf | stored | 23 | 236 | 587 | 189 | 5 | 37 |
| oracle-root | oracle-root | 26 | 232 | 484 | 188 | 5 | 35 |
| owner+include, owner+crlf | derived | 23 | 236 | 586 | 189 | 5 | 37 |
| owner+block | derived | 23 | 236 | 587 | 189 | 5 | 37 |
| baseline+include, baseline+crlf | derived | 23 | 236 | 587 | 189 | 5 | 37 |
| baseline+block | derived | 23 | 236 | 588 | 189 | 5 | 37 |
| gen-sensorless-x, gen-sensorless-y | generated | 24 | 236 | 589 | 189 | 5 | 37 |
| gen-accel-sbc | generated | 24 | 238 | 590 | 189 | 5 | 37 |
| gen-accel-controlboard | generated | 23 | 237 | 589 | 189 | 5 | 37 |
| gen-toolboard, gen-3z-toolboard-ebb42 | generated | 23 | 241 | 599 | 189 | 5 | 38 |
| gen-filament-sensor | generated | 23 | 238 | 594 | 189 | 5 | 37 |
| gen-4pin-fans | generated | 23 | 236 | 589 | 189 | 5 | 37 |

The plan's expected numbers hold: baseline files 23, sections 236, options 587, macros 189, delayed 5, kinds 37; owner options 586 (sections and files equal). So no
amendment of design section 1 was needed. "macros" counts sections named `gcode_macro *`, "delayed" `delayed_gcode *`, "kinds" the distinct first words of section
names. The `+block` chains: the block is the real one written by `common.real_save` (probe `z_offset`, input_shaper `shaper_freq_x`, extruder `control` = pid and `pid_kp`);
the golden has `autosave.found` true, three autosave sections and no warning. `+include` reads no extra file (the glob matches nothing; files stays 23).

### Step 1, the Configurator probe: passed

Sensorless X endstop generated `printer.cfg`, `RatOS.cfg`, `ratos-variables.cfg` and `sensorless-homing-x.cfg`. Deviation: the plan's pass criterion
`grep -c '^\[' printer.cfg` above 100 cannot hold, because the Configurator's `printer.cfg` and `RatOS.cfg` hold only 8 and 37 header lines (the rest is included from the
tree); the sensible reading, sections of the LOADED chain above 100, holds (236). The result is recorded in `corpus.json` as `gen-sensorless-x`.

### Step 4, generated variants: 8 of 8 generated, 0 failed

All eight attempts (sensorless X, sensorless Y, accelerometers on the host computer, accelerometers on the control board, toolboard EBB36, a filament sensor on the
control board, a toolboard EBB42 for the control board's 3-Z file, 4-pin fans) succeeded and load through the real reader. Overrides are in the stage-2 workspace
`choices/gen-*.overrides.json` (outside every repository). The `gen-3z-toolboard-ebb42` entry gives the same counts as `gen-toolboard`; the two are different
toolboards, not different 3-Z files (the board's `extruderlessConfig` is chosen by the Configurator whenever every toolhead has a toolboard); I did not diff their text.
To save queue time all eight ran in one `srun` allocation (the per-call `generate.sh` waited about 12 minutes in the Slurm queue behind other jobs for each of its two
steps); `make_corpus.py --generate` keeps the per-call path for re-generation.

### Deviations from the plan

1. Each chain's `RatOS/` holds the 356 `*.cfg` files of the tree, not the whole 919-file tree (286 MB of images, scripts and JSON that the reader never opens; 20 copies in
   `/dev/shm` for the mutation cases would not pay). `fetch_tree.py` and `ratos_tree.sha256` cover all 919 files; `--check` compares each chain's `RatOS/` to the tree.
2. `ratos_tree.sha256` lists the 919 files of the whole `configuration/` directory (the plan says "356 `.cfg` files and the rest as fetched"). `fetch_tree.py` refuses
   links and `..` in the tarball. The whole tree is byte-equal to `stage2-groundwork/configurator/src/configuration` (`diff -rq` prints nothing), so the plan's 21-file check
   holds a fortiori.
3. `corpus.json` entries carry `ok` and `error_class` (not in the plan) and `failed` entries; `--generate` is a mode of `make_corpus.py`.
4. The probe criterion, see above.
5. The L2 spike ran on `jogelab-vm` (venv from wheels), not in a bwrap sandbox on `jogewindows`, see below.

### L2 spike: success (about 40 minutes of the 3-hour time box)

Real `klippy.py` of Rat-OS/klipper at the pin reaches `ready` over the `baseline` and the `owner` chains and writes `printer.configfile.settings` (233 sections, 904 option
entries for `baseline`; a `l2_dump` section is among them) as JSON to `host/test/cfg/golden/l2/<chain>.json` (gitignored). Run: `host/tools/cfg_oracle/l2/run_l2.sh [chain]`
(about 45 s once the node answers). Facts the next person needs:

- Where: `/shared/home/hpc/ratos-esp/cfgl2/` (own directory), `srun -p fast -w jogelab-vm` (override with `L2_NODE`). `jogewindows` is busy with 16-CPU build jobs of others and
  its queue wait was the dominant cost of Task 3 (12 minutes per Configurator call); `jogelab-vm` (Python 3.14.4, gcc, no `bwrap` needed) was idle.
- Environment: a venv in `/tmp/cfgl2-venv-<uid>` on the node, `pip install cffi pyserial greenlet jinja2 markupsafe numpy` (wheels, current versions, not
  `klippy-requirements.txt`'s pins). Klipper therefore ran on CPython 3.14.4 with Jinja2 3.x, NOT 3.12.3 with Jinja2 2.11.3: the L2 output is a cross-check of the loader's
  typed reads, not an authority for the macro text (Task 15 and the macro oracle keep their own pinned versions). `chelper` compiles with the node's gcc.
- Klipper files: `klippy/` of the pin, fetched with `gh api` and cached in `$TMPDIR/cfgl2-klippy-<pin>`. RatOS's own extensions (`ratos`, `ratos_homing`, `gcode_shell_command`,
  `z_offset_probe`, `fastconfig`, `named_offsets`, ...: the tree's `klippy/*.py`) are copied into `klippy/extras` as `scripts/ratos-common.sh` symlinks them on a real install; without
  them `check_unused` fails with `Section 'ratos_homing' is not a valid config section`. `ratos.py` imports numpy. `pygam` (tree `klippy/requirements.txt`) was not needed.
- Config: the chain is copied to `<run>/home/printer_data/config`, `/home/pi/printer_data` in `printer.cfg` and `RatOS.cfg` is rewritten to the run directory (the generated
  `[save_variables] filename` is an absolute path of a real install and Klipper creates the file at load), and a last section `[l2_dump]` (extras module `l2/l2_dump.py`) is
  appended to the COPY. It writes `configfile.get_status(0.)` (`settings`, `config`, `save_config_pending`) when `klippy:ready` fires.
- MCUs: `-i empty.gcode -o <run>/out.bin -d <skr2 dict> -d rpi=<skr2 dict>`. The pin's `klippy.py` takes `-d name=file` for a second MCU (`arg_dictionary`, klippy.py:249);
  the chain has an `[mcu rpi]` and no Linux-MCU dictionary exists here, so the SKR 2 dictionary stands in for it (batch mode only reads the command table). `-o /dev/null` fails
  (`/dev/null-rpi` is opened for the second MCU), hence the real output file name.
- Consequences for the gate: `settings` lists only the options Klipper actually read (233 of 236 sections), which is what the design 15.1 getter-trace comparison needs.
  Nothing in the gate depends on L2, as planned (decision 7). Not done: L2 over the other 17 chains; a diff of `settings` against the loader (phase 1 has no loader yet).

### Notes for later tasks

- Tasks 5 and later read the corpus through `host/test/cfg/ref/chains/<name>/` (copy to the cluster with the rest of `host/test/cfg/ref/`, which `jogelab-test.sh` copies) and the
  goldens in `host/test/cfg/golden/chains/<name>.json`. The goldens' `files` are `/v/printer.cfg`, `/v/RatOS.cfg`, `/v/RatOS/...`.
- `--update` rebuilds all chains and goldens (about 3 seconds). It never regenerates the Configurator output; for that use `--generate` (needs `ssh jogelab`, 12+ minutes if the
  node is busy) after deleting a chain directory.
- The default cluster run was not repeated for this task: no C or C++ file, CMake file or test changed (only Python, shell, JSON, hash manifests and Markdown).

## Task 4: Build wiring, pyrules, limits, cfg_tests harness

Files: `host/cmake/cfg.cmake` (included by the last line of `host/CMakeLists.txt`), `host/include/ph/cfg/{pyrules,limits}.h`,
`host/src/cfg/pyrules.cpp`, `host/test/cfg/{main.cpp,tests.h,testkit.h,test_pyrules.cpp}`, `host/tools/cfg_oracle/gen_unit_vectors.py`,
`host/test/cfg/vectors/unit/pyrules.jsonl` (219 cases), `host/test/cfg/vectors/unit.sha256`. `host/tools/jogelab-build.sbatch` default
`TARGETS` gained `cfg_tests`.

Interfaces as built (namespace `ph::cfg`, as the plan): `utf8_valid`, `utf8_decode(s, i, cp)`, `is_py_space`, `py_strip/py_lstrip/py_rstrip`,
`py_indent` (code points), `is_ascii`, `ascii_lower`, `PyRepr{text, inexact}` and `py_repr_str`; `Limits` with the eight design-13 numbers.
Test kit (`namespace cfgt`): `vector_dir()` (`$CFGT_VECTORS` else compiled-in `CFGT_VECTOR_DIR`), `read_jsonl`, `hex_decode`.
Later tasks: add a source to the `ph_cfg` list and a test file to the `cfg_tests` list in `host/cmake/cfg.cmake`, a declaration to
`tests.h` and a row to `kTests` in `main.cpp`.

`gen_unit_vectors.py --update <section>` / `--check [section]`; manifest first line `# python 3.12.3`; `--update` rewrites only its
section's row. Section `pyrules` ops and `expect` shapes: `strip` -> `{"both","left","right"}`, `indent` -> int, `utf8` (`in` is a hex
string) -> bool, `repr` -> `{"text","exact"}` (exact=false for any non-ASCII text, only `inexact` is compared), `lower` -> string.

Notes for later tasks:
- The ctest total is now 7 (ph_tests, ph_tests_fixed, oled_tests, gcode_rt_tests, gcode_rt_diff_synthetic, ratos_diff, cfg_tests); the
  plan text says 6 there, which counted the five old tests plus cfg_tests and missed `gcode_rt_diff_synthetic`.
- `py_rstrip` treats a trailing incomplete or invalid sequence as non-whitespace (stops there); `py_lstrip` likewise.
- `py_indent` on a line whose first non-whitespace item is an invalid byte counts the whitespace before it (the invalid byte is "\S").
- Cluster results at this commit: cfg_tests 556 passed, 0 failed; ph_tests 13352, gcode_rt_tests 8685, ratos_diff 936/936 mismatch 0,
  gcode_rt_diff --synthetic 48/48; `100% tests passed, 0 tests failed out of 7`.
- The red step (header hidden) failed as the plan says: `fatal error: ph/cfg/pyrules.h: No such file or directory`.

Deviations: none from the plan's design; the ctest count in step 4 (7, not 6) is explained above.

## Task 5: Paths, the file system seam and its backends

Files: `host/include/ph/cfg/{path,vfs,dir_backend}.h`, `host/src/cfg/{path,vfs,dir_backend}.cpp`, `host/test/cfg/{test_path,test_vfs}.cpp`,
`host/test/cfg/vectors/unit/paths.jsonl` (1960 cases), section `paths` of `gen_unit_vectors.py`. `host/cmake/cfg.cmake`: `path.cpp` and `vfs.cpp` join `ph_cfg`;
new library `ph_cfg_pc` (`dir_backend.cpp`, links `ph_cfg`); `cfg_tests` links `ph_cfg_pc ph_cfg`.

Interfaces as built (namespace `ph::cfg`), as the plan: `py_normpath`, `py_join`, `py_split(p, head, tail)`, `py_dirname`, `py_abspath` (virtual cwd `/`);
`NodeKind`, `FsErr` (kFsOk, kFsNotFound, kFsIsDir, kFsTooBig, kFsIo, kFsExists), `FileSource`, `FileSink`, `MemBackend` (`put`, `mkdir`), `Vfs` (`mount(prefix, src, sink = nullptr)`),
`DirBackend(host_root)`. No difference from the plan's Interfaces block. `MemBackend()` has a default constructor that creates `/`.

Vector section `paths`: ops `normpath`, `dirname`, `abspath` (expect string), `split` (expect `[head, tail]`), `join` (`in` is `[a, b]`). Inputs: every string of length 0..5 over `/ . a`,
a hand list (two and three leading slashes, `...`, non-ASCII components, the virtual-root paths), and a 20 x 20 join grid.

Behaviour decisions the plan left open:
- `Vfs` resolves an absolute path component by component; `..` needs the directory being left to be a `Dir` (the mount table counts mount points and their ancestors), else the whole path
  is `None` / `kFsNotFound`. A relative path is `None` (the reader joins against the virtual cwd first). `..` at the root stays at the root.
- No fall-through: the longest mount prefix owns the path, even when it says `None` and a shorter mount has the name. A mount point or a directory above one is a `Dir` even when a parent
  backend has a file of that name. `list` of a directory adds the mount points directly below it (once) and returns sorted, unique names.
- Sink calls: no mount gives `kFsNotFound`, a mount without a sink gives `kFsIo`, a mount point gives `kFsIsDir`, copy and rename across two mounts give `kFsIo`.
- `MemBackend` and `DirBackend` agree: `write_replace` needs the parent directory (else `kFsNotFound`) and refuses a directory target (`kFsIsDir`); `copy`, `rename` and `remove` work on files only
  (`kFsIsDir` for a directory); `rename` replaces. `DirBackend` normalises vpaths lexically first, so `..` cannot leave `host_root`; a regular read larger than `max` is refused from `stat` before reading.
- `MemBackend` keys never keep a double leading slash (`//x` is `/x` there); only `py_normpath` itself keeps two.

Notes for later tasks: the include walker must call `py_normpath` only for the recursion key (`py_abspath`) and hand the unnormalised joined string to `Vfs` (P6). `Vfs::list` returns names in sorted order,
but the contract says any order, so glob must sort itself as plain code-point strings.

Cluster results at this commit: cfg_tests 2655 passed, 0 failed; ph_tests 13352, gcode_rt_tests 8685 (unchanged); `100% tests passed, 0 tests failed out of 7`.
The red step (path.h hidden) failed with `fatal error: ph/cfg/path.h: No such file or directory`; it was run once with all sources and tests present, then path.h restored.

Deviations: none from the plan. The plan's step 4 says `100% tests passed`; the count is 7 (see Task 4).

## Task 6: glob and fnmatch

Files: `host/include/ph/cfg/glob.h`, `host/src/cfg/glob.cpp` (joins `ph_cfg`), `host/test/cfg/test_glob.cpp` (joins `cfg_tests`), vectors `host/test/cfg/vectors/unit/{glob,fnmatch}.jsonl`,
sections `glob` and `fnmatch` of `gen_unit_vectors.py`. Notes N2 of the reference notes already held the glob and fnmatch answers (Task 1), so Step 1 needed no append (`grep -c '^## N2'` prints 1).

Interfaces as built (namespace `ph::cfg`), as the plan: `bool glob_has_magic(std::string_view)`, `bool fnmatch_case(std::string_view name, std::string_view pattern)`,
`std::vector<std::string> glob_match(const FileSource&, std::string_view pattern)`. No difference from the plan's Interfaces block.

Design of `fnmatch_case`: the pattern is translated like `fnmatch.translate` of 3.12.3 into tokens (literal, any, set, never, star). The `[` branch is a line-by-line port (chunk splitting with the
`k+3` skip, reversed-range merge, the `\`, `-`, `&`, `~`, `|` escapes, the `!`/`^`/`[` leading rules, `(?!)` and `.` special cases); the resulting regex class body is then read the way sre_parse reads a class
(escaped character is literal, unescaped `-` between two items is a range, leading `]` is a member). Matching clones the regex: fixed start piece, each interior `STAR fixed` is the atomic first occurrence of
the fixed piece (no backtracking into it), the last piece is anchored at the end. `(?s)` is honoured (`?` and `[!...]` match newline). Invalid UTF-8 in name or pattern: false.

`glob_match`: `_iglob`, `_glob0`, `_glob1` ported with an explicit level list for the directory part (no recursion). Hidden rule P1 (names starting with `.` are dropped unless the PATTERN starts with `.`),
`dironly` for the directory parts (a literal basename in a directory part is only a `lexists`, as in glob.py), a trailing `/` keeps the slash and needs a directory, results sorted by bytes. Only `FileSource::stat` and `list` are used;
`..` inside a pattern reaches the Vfs unnormalised and resolves physically (P6; vectors `*/../*.cfg`, `sub/nodir/../*.cfg`). A relative pattern with magic and no directory lists the directory `""`, which a Vfs answers with
false, so it yields nothing (Python would list the working directory); the include walker always joins against `/` first.

Vectors: `fnmatch` 2768 cases: 17 names x 71 hand patterns as `one` cases (1207), every pattern of length 1..4 over `[ ] ! - a b` against 12 names as `many` cases, and star-chain cases. `glob` 117 cases over four
trees (general, hidden names, ordering, empty), expected from `glob.glob` on a real scratch tree (sorted). The exhaustive set raised no exception in Python (no IndexError,
no re.error), so no error-shaped expectation exists. Case format of `glob`: `{"id","files":{"/v/..":""},"dirs":[...],"pattern","expect":[..]}`; the C++ test mounts a MemBackend at `/v`.

Cluster results at this commit: cfg_tests 22734 passed, 0 failed; ph_tests 13352, gcode_rt_tests 8685 (unchanged); `100% tests passed, 0 tests failed out of 7`.
The red step (glob.h hidden) failed with `fatal error: ph/cfg/glob.h: No such file or directory`; as in Task 5, glob.cpp was written before the red run and glob.h was hidden for it, then restored.

Deviations: none from the plan's design. One build fix: `-Wmissing-field-initializers` rejected aggregate `Tok{kind}`, so `Tok` has a constructor. The default ctest count is 7.

## Task 7: the store, the arena and the parser core

Files: `host/include/ph/cfg/{store,reader}.h`, `host/src/cfg/{store,reader}.cpp` (join `ph_cfg`), `host/test/cfg/{result_json.h,result_json.cpp}` (new library `ph_cfg_testkit`,
PUBLIC include dir `test/cfg`, SYSTEM `third_party`; `cfg_tests` links it), `host/test/cfg/test_parser.cpp` (joins `cfg_tests`; 16 tests).

Interfaces as built (namespace `ph::cfg`) are the plan's Interfaces block: `Span`, `Origin`, `Arena`, `OptionRec`, `SectionRec`, `ConfigStore`, `ParserProfile`, `HostIssue`, `ReadStatus`,
`ParserCore::read(text, source, file, first_line)`, `append_fileconfig(store, limits, data, source, file, first_line)`; test kit `cfgt::store_sections_json`, `cfgt::store_defaults_json`, `cfgt::run_parser_case`.
Differences and details:
- `Arena` is copyable (deep copy through its AllocFn, so `ConfigStore` is copyable); chunks are released with `::operator delete`, so a custom `AllocFn` must return operator-new compatible memory.
  `bytes()` counts every byte ever put (live + orphaned); `freeze()` rebuilds from live records, so afterwards it equals the live name and value bytes.
- `ConfigStore::open_section` after an overflow returns an internal scratch section for any name not yet present; `set_value` into it stores nothing. `get_raw` and `has_option` lower-case the option by ASCII rules like `has_option`.
  `options(section)` of a missing section or of "DEFAULT" returns nothing (Python raises NoSectionError there). `set_value` on an existing option replaces value AND origin in the first position.
- Limits: `ph-limit-sections` when a new section would exceed `max_sections`; `ph-limit-options` at `max_options` (all options, [DEFAULT] included); `ph-limit-text` when arena bytes plus the new name and value would exceed `max_arena_bytes`.
  `ParserCore::read` reports the first overflow of a call as one `HostIssue` with that code (once per call) and goes on parsing, so later K-class errors are still found.
- `ph-limit-line`: a line longer than `max_line_bytes` (counted without its `\n`) is a `HostIssue` and is parsed and stored like any other line (the issue is informational; the arena limit protects memory).
- `ParserCore::read` details: a bad line (neither header nor option) does NOT close the open option (as in `_read`, where `optname` survives); an option with an empty name is recorded as an error line AND stored (as `_read` does), never continued;
  `MissingSectionHeader` stops the buffer at once and discards a pending `ParsingError`; line numbers in the Python texts are counted from the buffer start (`'[line %2d]'`), `Origin.line` from `first_line`.
  The header rule is `value[0] == '['` and the last `]` at index >= 2 (greedy `.+`); the option name ends where the whitespace run before the FIRST `=` or `:` begins (lazy `.*?` then `\s*`).
  Inline `;` and `#` are searched with the nested `while` of `_read` ported literally; "preceded by whitespace" looks at the previous code point (so NBSP or U+2028 before `;` counts).
- Test kit `run_parser_case` applies text-mode newline translation (CRLF and lone CR to LF) before parsing, and returns `{"skip": reason}` for a missing main file, a directory and invalid UTF-8. It also returns `host` (issue codes) and `error.class/text/inexact`.
- `parser_vectors` replays `reader/parser.jsonl`: 136 of 144 cases are compared (ok, error class, error text unless the repr is inexact, sections and defaults for ok cases); 8 are left to Task 8 because Klipper
  follows an include (`expect.files` has more than one entry) or the main file is unreadable (missing, a directory, invalid UTF-8). 4 failing cases carry a non-ASCII repr and are compared on class only (plan decision 3).
  One ok case (`plain_unicode_names`) has option names that Python lower-cases beyond ASCII (U+00C4, U+0130): it is host-refused (`ph-nonascii-name`) and compared on `ok` only.

Cluster results at this commit: cfg_tests parser 204 + limit 27 + store 7 checks, 0 failed; default run `100% tests passed, 0 tests failed out of 7` (ph_tests, gcode_rt_tests, ratos_diff, gcode_rt_diff_synthetic all Passed).
The red step (store.h hidden) failed with `fatal error: ph/cfg/store.h: No such file or directory`; as in Tasks 5 and 6 the implementation was written before the red run.

Deviations: none from the plan's design. The 15 tests named in the plan are 16 here (`store_freeze_drops_orphans_and_keeps_order` also checks that a copy is independent).
Operations note: the jogewindows `/tmp` (12 GB tmpfs) was full of stale `ratos-esp-build-*` directories and the first run failed with `No space left on device`; I removed only this run's earlier build dirs (cfg1, cfg4, cfg5, cfg6).

## Task 8: includes, the file reader, diagnostics and `load_main_config` without the autosave

Files: `host/include/ph/cfg/{diag,loader}.h`, `host/src/cfg/loader.cpp` (joins `ph_cfg`), `host/test/cfg/{compare.h,compare.cpp}` (join `ph_cfg_testkit`),
`host/test/cfg/{result_json.h,result_json.cpp}` (additions), `host/test/cfg/test_include.cpp` (17 tests, joins `cfg_tests`), `host/tools/cfg_diff.cpp` (new executable `cfg_diff`, linked with
`tools/alloc_count.cpp`, `ph_cfg_testkit`, `ph_cfg_pc`; not in ctest, build it with `--target cfg_diff`). `host/cmake/cfg.cmake` lists them.

Interfaces as built (namespace `ph::cfg`) are the plan's Interfaces block exactly: `Sev`, `Diag`, `LoadReport` (header-only, `add`, `loaded`, `startable`, `klipper_first`), `LoadOptions`, `Loaded`,
`ReadCode`, `read_config_file`, `build_fileconfig_with_includes`, `load_main_config`. Test kit: `cfgt::run_reader_case`, `cfgt::result_json(store, report)`, `cfgt::store_raw_config_json`,
`cfgt::compare_result(expected, actual, fields) -> Mismatch{Verdict verdict, what}` with `Verdict {Exact, HostRefused, Inexact, Mismatch}`.

Behaviour that later tasks need:
- `build_fileconfig_with_includes` adds the top file to the store itself (`files()[0]`, index 0 for a fresh store), so the caller must not. `load_main_config` adds the main file itself only when it cannot
  be read (so `files()` of an unreadable-main result is `[main]`, as the oracle's). A relative `main_path` is joined against `/`. `load_main_config` calls `freeze()` on the store at the end.
- Every read ATTEMPT of an include is recorded with `add_file` before the read (the oracle records `read_config_file` calls, failed opens included), so a directory or invalid UTF-8 include still appears in `files()`.
  A recursive include is read first and refused afterwards (as in Python, where the check is in `_parse_config`), so it appears in `files()` too. A missing non-magic include is never read and is not in `files()`.
- Order of the refusals per include: depth (`stack size + 1 > max_include_depth`, the top file counts as 1, so the plan's 17-file chain fails at the 17th and a 16-file chain loads), files read (`files().size() >= max_files_read`, the top file
  counts), read (`ph-limit-file` for too big, `file.open` otherwise), recursion. Depth and files are checked before the read, so a refused file is not added to `files()`. `ph-limit-glob` is checked after the glob and the sort.
- All fourteen codes of the plan are used; all are `Sev::Error`. Host-only codes have an empty `klipper_text` and `text` = `[host] ...`. `Diag.where` is `{file index of the including file, include line}` for include and open errors and
  `{file index, true first line of the buffer}` for `parse.errors` and `parse.no-section-header` (and `{0, 0}` for an unreadable main). Host issues of `ParserCore` (`ph-limit-line`, `ph-nonascii-name`) carry their own true line.
  The store overflow issues (`ph-limit-sections`, `ph-limit-options`, `ph-limit-text`) are reported once per walk, not once per buffer. Host issues of a buffer are added before that buffer's Klipper-class error.
- Collect-all: after any refusal the walk goes on with the next include or buffer. The parser keeps what it parsed, so `config` of a failed load holds the sections read before and after the error; nothing may start from it (`loaded()` is false).
  Klipper stops at the first error, so a comparison with a failing Klipper case must use the first K-class error and treat the expected `files` as a PREFIX of the actual ones (`compare_result` does).
- `run_reader_case` result: the Task 2 fields plus `host` (codes of host-only Errors) and in `error` the fields `inexact` and `klipper` (whether it is a Klipper-class error). `error` is the first Klipper-class Error, else the first host Error.
  `ok` is `loaded()`. On `ok=false` every list except `files` is `[]`. `autosave` is `{"found": false, "sections": [], "defaults": []}` and `warnings` `[]` until Task 9. `error.class` is derived from the code
  (`parse.errors` is `ParsingError`, `parse.no-section-header` is `MissingSectionHeaderError`, everything else `Error`) and IS compared (stronger than the plan's "not compared").
- `compare_result` verdicts: expected ok and actual with a Klipper-class Error is a Mismatch; expected ok and actual with only host-only Errors is `HostRefused` (not compared further, plan decision 3); expected failure needs a Klipper-class Error
  of the same class, expected files as a prefix and the same text unless the actual text is inexact (then `Inexact`).
- Files and `Vfs`: the walker hands the unnormalised joined path to the `Vfs` (physical `..`, P6) and uses `py_abspath` of the path only as the recursion key. The Vfs behaviours the plan left open in Task 5 suit the walker as they are.
- `cfg_diff chains <golden-dir> <chains-dir>`: `oracle-root` is read from `<chains-dir>/../oracle-root` with main `RatOS.cfg`, every other chain from `<chains-dir>/<name>` with main `printer.cfg`, mounted at `/v`.
  A golden whose `autosave.sections` is non-empty (the two `+block` chains) is DEFERRED to Task 9: only `ok`, `files` and the error are compared, it is printed with that note and counted in the line `deferred to Task 9 ...`,
  not in `exact`. Task 9 must remove that deferral (the `deferred` branch in `cmd_chains`). Each chain line also prints `peak_heap` (bytes allocated at the peak during `load_main_config`, through `alloc_count`; about 590 KB because
  the 356-file chain text is held by the walker and the store; informational, Task 18 measures the limits properly).

Cluster results at this commit (job names cfg8, red run cfg8red):
- Red step: `fatal error: ph/cfg/diag.h: No such file or directory` (diag.h hidden, fresh build dir; the stale copy in an old build dir hides a removed header, so a red run needs a fresh `--name`).
- `./cfg_tests include`, `read`, `limit`, `collect`, `diag` all `0 failed`. `cfg_diff reader parser.jsonl include.jsonl`: 228 cases, `class counts: exact=222 host-refused=2 inexact=4 mismatch=0`.
  The two host-refused are `plain_unicode_names` (ph-nonascii-name) and `inc_depth_17_chain` (ph-limit-depth, Klipper has no depth limit). The four inexact are error cases with a non-ASCII repr.
- `cfg_diff chains`: 19 chains, `class counts: exact=17 host-refused=0 inexact=0 mismatch=0` plus 2 deferred. `baseline` `files=23 sections=236 options=587`, `owner` `files=23 sections=236 options=586`.
- Default run: `100% tests passed, 0 tests failed out of 7`.

Deviations: the red step ran after the implementation was written (as in Tasks 5 to 7). The plan expected `host-refused=0` in the reader replay; the real count is 2, for the two cases above, which the plan's own decision 3 and the depth limit make host-refused.
The plan expected every chain exact; the two `+block` chains are deferred to Task 9 because the autosave block is not read yet. The `ok=false` comparison uses expected `files` as a prefix of the actual ones (collect-all). Tests compare the file list element by element
(`files_are`) because comparing with a one-element `std::vector<std::string>` temporary trips a GCC 15 `-Wfree-nonheap-object` false positive under `-Werror`.
Operations note: the jogewindows `/tmp` (12 GB tmpfs) was full again (only 540 MB free); I removed this run's own `cfg7` and `cfg8` build dirs and the temporary `cfg8red`. The `cfgr*` directories (about 410 MB each) are not mine and were left.

## Task 9: autosave find, strip duplicates, merge

Files: `host/include/ph/cfg/autosave.h`, `host/src/cfg/autosave_read.cpp` (joins `ph_cfg`), `host/test/cfg/test_autosave.cpp` (11 tests, joins `cfg_tests`); changed: `host/src/cfg/loader.cpp`, `host/include/ph/cfg/loader.h`,
`host/test/cfg/{result_json.h,result_json.cpp}`, `host/tools/cfg_diff.cpp`, `host/test/cfg/test_include.cpp` (field list), `host/cmake/cfg.cmake`, `host/test/cfg/{tests.h,main.cpp}`.

Interfaces as built (namespace `ph::cfg`): the plan's block exactly (`kAutosaveHeader`, `AutosaveSplit{regular, autosave, warning}`, `find_autosave_data`, `strip_duplicates`, `kAutosaveWarningText[3]`), plus
`constexpr uint16_t kAutosaveFile = 0xFFFF` and `bool Loaded::autosave_found`.
- `load_main_config` now follows configfile.py:301-313: read, `find_autosave_data`, regular text through the walker (which adds the top file to `files()`), `strip_duplicates` against the regular store, the block parsed into
  `Loaded::autosave` (own store, `files()[0]` = the top file, source = the top file name, first line 1), then the same text appended to `config` with source `*AUTOSAVE*`. `Loaded::autosave` is always set (empty store with no block, and
  after an unreadable main). Both stores are frozen. If the block does not parse, the merge into `config` is skipped (Klipper raises before it); the error is a `parse.errors` / `parse.no-section-header` Error with `where = {0, 1}`.
- Warnings: `Loaded::warnings` holds the text, and a `Sev::Warn` Diag with code `autosave.corrupt` (warning 1) or `autosave.modified` (warning 2) carries it; `klipper_text` = `text`. With a warning the whole text is the regular text.
- `Loaded::autosave_found` = the block text from `find_autosave_data` is non-empty (the Task 2 meaning): true for a file with no header and no corruption, and for a header with an empty block; false after a warning. `result_json` reports
  `autosave.found = false` and empty lists whenever `ok` is false.
- `cfgt::result_json` now takes a `const Loaded&` (was store + report); `cfg_diff` and `run_reader_case` were changed with it. The reader replay of `test_include.cpp` and `cfg_diff` compare the fields `files, sections, defaults, raw_config,
  autosave, warnings`. The Task 8 'deferred' branch of `cmd_chains` and its counter line are gone: all 19 chains are compared on every field.

Deviations and notes:
- Options merged from the block into `config` carry `Origin::file = kAutosaveFile` (0xFFFF), not a `files()` index: `files()` must stay equal to the oracle's `read_config_file` list, and Klipper's source name `*AUTOSAVE*` is no file. Later code that
  indexes `files()` by `Origin::file` (Task 10 onwards) must treat 0xFFFF as '*AUTOSAVE*'. `ConfigStore::add_file` already refuses 0xFFFF as an index (limit `0xFFFF` in the walker).
- Two headers in a row are a valid block, as in Klipper: `strip()` removes the newline the second header needs, so `find()` does not see it. A second header after a line inside the block is warning 1 (test `autosave_find_return_values`).
- Overflow limit issues from the block merge are reported only if the walker did not already report the same code. The plan did not say.
- A red run (autosave.h hidden, fresh name cfg9red) failed to build; it ran after the implementation was written, as in Tasks 5 to 8.
- Results on the cluster: `cfg_tests autosave` 109 passed (65 autosave vectors exact, 0 host-refused, 0 inexact), `strip` tests pass, include vectors exact=222 host-refused=2 inexact=4 (the same 228 as before),
  `cfg_diff reader autosave.jsonl` 65 cases mismatch=0, `cfg_diff chains` exact=19 host-refused=0 inexact=0 mismatch=0 (the two +block chains included). Default run: 100% tests passed, 0 failed out of 7.
- Operations: the jogewindows /tmp was full (0 bytes free) at the first run; I removed only my own cfg1 to cfg9 and cfg9red build dirs there, which gave 686 MB free. The cfgr* dirs of others (about 410 MB each) remain.

## Task 10: PyVal, ConfigWrapper, the access tracker, deprecations and check_unused

Files: `host/include/ph/cfg/{pyval,wrapper,validate}.h`, `host/src/cfg/{pyval,wrapper,validate}.cpp` (all in `ph_cfg`), `host/test/cfg/test_wrapper.cpp` (18 tests, in `cfg_tests`), `host/tools/cfg_oracle/oracle_wrapper.py`,
`host/test/cfg/vectors/unit/wrapper.jsonl` (499 cases, section `wrapper` of `gen_unit_vectors.py`); changed: `host/cmake/cfg.cmake`, `host/test/cfg/{result_json.h,result_json.cpp,tests.h,main.cpp}`, `host/tools/cfg_oracle/README.md`.

Interfaces as built (namespace `ph::cfg`): exactly the plan's block (`PyVal`, `Dflt`, `PyNum`, `py_num_cmp`, `ConfigError`, `AccessTracker`, `DeprecationLog`, `ElemKind`, `ConfigWrapper`, `SettingEntry`, `check_unused`), plus
- `bool py_eq(const PyVal&, const PyVal&)` in `pyval.h`: Python `==` for the getter kinds (bool, int and float compare as numbers, `True == 1 == 1.0`, nan unequal; str, None, tuples). `getchoice` uses it for `c in choices`.
- Test kit: `cfgt::pyval_to_json`, `pyval_from_json`, `pynum_from_json` (tagged JSON, `result_json.h`).
- `cfg.cmake` compiles `src/gcode_rt/py_num.cpp` into `ph_cfg` directly (it includes only `py_num.h` and the standard library). The comment in `cfg.cmake` notes that a target linking `ph_gcode_rt` too sees the source twice (first archive wins, harmless).

Oracle and vector format (`wrapper.jsonl`): `{"id","cfg","autosave","objects","calls","expect"}` as the plan. The main file given to the real `ConfigAutoSave.load_main_config` (and to `load_main_config` in C++) is `cfg` followed, when `autosave` is not empty,
by `AUTOSAVE_HEADER` and every block line behind `#*# ` (an empty line is `#*#`): `file_text` in `oracle_wrapper.py` and in `test_wrapper.cpp`. `autosave` is therefore the plain block text. Call fields as the plan, plus ops `prefix_sections` (value: tuple of names),
`runtime_warning` (field `message`, calls `PrinterConfig.runtime_warning`), `has_section` and `prefix_options` take their argument in `option`. A call without `default`, or with `{"required": true}`, is the sentinel. `expect.check.settings` is flattened from
`status_settings` (grouped by section, first appearance, options in tracker order); the C++ `settings` vector has the same order. Warnings are the dicts of `PrinterConfig.status_warnings`.

Deviations and findings (code at the pin wins over the plan text):
- `check_unused` texts at the pin are `Section '%s' is not a valid config section` (lower-cased) and `Option '%s' is not valid in section '%s'` (option, section, both lower-cased), configfile.py:441 and :446. The plan quoted `Option 'x' is not a valid config option`, which is not in this file. The vectors carry the real text.
- Klipper raises at the FIRST problem; the host collects all, the first flagged `klipper_first` (codes `config.section-unknown`, `config.option-unknown`, `Sev::Error`, `where` = section or option origin). The options of an unknown section are not checked (Klipper never gets there).
- `valid_sections` of Klipper is built from the KEYS of the access dict, so an autosave section with no options at all (and no `[DEFAULT]` keys) does not become valid; `check_unused` reproduces that.
- `settings` is filled only when this call added no Error (an Error already in the report from earlier does not suppress it).
- `ConfigWrapper::get_prefix_options` on a missing section throws `ConfigError("No section: '<name>'")` (configparser `NoSectionError`); verified by a vector. A wrapper on section `""` with a present [DEFAULT] option throws the same text (not reachable from Klipper configs).
- Getters inherit the documented `py_int`/`py_float` deviations (ASCII digits and whitespace only, ints beyond int64 refused, `\x1c-\x1f` not stripped); the vectors avoid them. `getboolean` lower-cases ASCII only (no state word is reachable from a non-ASCII letter).
- `getlists` with an empty separator throws the parse error only for a non-blank value (Python's `split('')` is only reached then); with no separators every present option is a parse error (IndexError in Python).
- The red step ran after the implementation was written, with `pyval.h` hidden and a fresh name (`cfg10red`), as in Tasks 5 to 9.

Results on the cluster (job name cfg10, red run cfg10red): red = `fatal error: ph/cfg/pyval.h: No such file or directory`. `./cfg_tests getter` 2793 passed 0 failed (499 vectors, four parts each, plus the hand tests), `getlists`, `getchoice`, `check_unused` (16), `tracker`, `deprecate` (9), `prefix` (12), `has_option`,
`py_num_cmp` (15) and `pyval` (14) all `0 failed`. `gen_unit_vectors.py --update wrapper` prints `wrapper: 499 cases`, `--check wrapper` prints `ok`. Default run: `100% tests passed, 0 tests failed out of 7`.
Operations: the jogewindows /tmp was 100% full at the first run; I removed only my own `cfg10` and `cfg10red` build dirs there (499 MB free afterwards). The `cfgr*`, `probe*`, `rt*`, `rv*` dirs of others remain (cfgr4 to cfgr8 are about 410 MB each).

## Task 11: Pins, board_pins, the [mcu] reads and the module runner

Files: `host/include/ph/cfg/{pins,modules}.h`, `host/src/cfg/{pins,modules}.cpp` (both in `ph_cfg`), `host/test/cfg/test_pins.cpp` (12 tests, in `cfg_tests`), `host/tools/cfg_oracle/oracle_pins.py`,
`host/test/cfg/vectors/unit/{pins,board_pins}.jsonl` (360 and 84 cases, sections `pins` and `board_pins` of `gen_unit_vectors.py`); changed: `host/cmake/cfg.cmake`, `host/test/cfg/{result_json.h,result_json.cpp,tests.h,main.cpp}`,
`host/tools/cfg_diff.cpp` (command `pins-chains`), `host/tools/cfg_oracle/{make_corpus.py,README.md}`.

Interfaces as built (namespace `ph::cfg`): the plan's block as written (`PinError`, `PinParams`, `PinResolver`, `ChipKind`, `PinSpace`, `load_board_pins`, `load_mcu`, `ModuleRunner`, `load_pin_objects`), plus
- `PinSpace::chip_names()` (registration order) and `PinSpace::chip_kind(name)` (Virtual for an unknown name); `std::string py_first_word(std::string_view)` in `modules.h` (the first word of `str.split()`, the way klippy.py `load_object` picks a module).
- `load_mcu(config, pins)` takes the wrapper of ONE mcu section (`[mcu]` or `[mcu X]`); the klippy loop (`[mcu]` first, then every `mcu ` prefix section, then the other sections in order) is `load_pin_objects`.
- `ModuleRunner` is header-only; `run(section, f)` catches `ConfigError` and `PinError`, adds a `Sev::Error` Diag with code `module.error`, `klipper_text == text == what()`, `section` set, and returns false. `load_pin_objects` goes on with the next module after an error (Klipper stops at the first).
- `PinSpace::reset_pin_sharing` of an unknown key throws `PinError("KeyError: '<key>'")` (Python's `del` raises KeyError; oracle op `reset` shows the same text).
- Test kit: `cfgt::pins_chain_json(const Loaded&)` (`result_json.h`): `{chips, objects (sorted), state, error, tracker}`.

Oracle and vector formats (also in the header of `oracle_pins.py`):
- `pins.jsonl`: `{"id","chips":[names],"ops":[...],"expect":{"results":[{"ok":true,"value"}|{"ok":false,"error"}],"state":{chip:{aliases,reserved}}}}`. Ops: `register_chip alias reserve parse lookup setup allow_multi reset claim update_command` (`claim` is the oracle's `update_command(' pin=NAME')` minus the prefix, since pins.py has no separate function). A parameters value is `{chip_name,pin,invert,pullup}` plus `share_type` (text or null) for `lookup` and `setup`; `parse` leaves `share_type` out, as pins.py does.
- `board_pins.jsonl`: `{"id","chips","cfg","expect":{"ok","error","state","tracker"}}`. The real `PrinterBoardAliases` runs once per section whose first word is `board_pins`, in section order, and stops at the first error. `tracker` is every (section, option, tagged value) of the access tracking, so the getter order and recorded values are compared too, not only the pin state.
- `<name>.pins.json` goldens (gitignored, `host/test/cfg/golden/chains/`): `{chips, objects, state, error, tracker}` of `oracle_pins.chain_result`. The mcu getter sequence (`mcu.py:550-600`) cannot be imported (serialhdl, chelper), so `_mcu_init` in the oracle is a TRANSCRIPTION of its getter calls and `register_chip`; the getters themselves are Klipper's real `ConfigWrapper`. Same for `canbus_ids` (not loaded: its `add_uuid` reads no option; unchecked). `make_corpus.py --update` and `--check` write and verify them; `make_corpus.py --pins` rewrites only them from the chains on disk (it needs no Configurator sources, so it runs on the cluster).
- `cfg_diff chains` skips `*.pins.json`; `cfg_diff pins-chains <golden-dir> <chains-dir>` loads every chain with `load_main_config` and `load_pin_objects` and compares chips, objects, state, error and tracker with the golden; after an expected error only the prefix up to it (Klipper stops, the host goes on).

Behaviour notes:
- Pin descriptions and aliases test whitespace with Python's `str.split()` set (`is_py_space` over code points); an invalid UTF-8 byte is never whitespace. Errors print the raw text (`%s`), not a repr, so none is inexact.
- `PinResolver` keeps `active_pins` as a map; `claim` does the `setdefault` before the alias check and before the reserved check, so a failed claim still leaves the pin claimed (vector `update_command_partial_state_kept_after_error`). `update_command` is scanned by hand for `[ _]pin=` and `[^ ]*` (only U+0020 ends a name), non-overlapping, left to right; a throw keeps the earlier matches claimed.
- `lookup_pin` returns the FIRST pin's parameters for a shared pin (also under `allow_multi_use_pin`, where the polarity may differ: vector `allow_multi_returns_first_params`). The sharing key is `chip:pin` as written after stripping; aliases are not resolved (test `pins_share_key_as_written`).
- A missing `[mcu]` is the error of its first required getter, `Option 'serial' in section 'mcu' must be specified` (has_option on a missing section is false in configparser), not a "no section" error. `restart_method` is read only when `baud` was read, and its None default is never recorded; the chip is registered after `restart_method` and before `max_stepper_error`, so a bad `max_stepper_error` leaves the chip registered (test `mcu_getter_order_and_registration`).
- Real chains: 19 of 19 equal. The owner chains give `chips=2 aliases=54 reserved=0` (`mcu` and `mcu rpi`, 7 tracked getters), the toolboard chains `chips=3 aliases=90`, `oracle-root` (no board_pins) `chips=2 aliases=0`. No chain errors, so the error-prefix branch of `pins-chains` is exercised only by hand.

Deviations and findings:
- The plan wrote `[ _]pin=<non-space run>`; the regular expression is `(?P<prefix>[ _]pin=)(?P<name>[^ ]*)`: only U+0020 ends a name (a tab or newline inside a name stays in it); the vectors `update_command_tab_in_name` and `_newline_in_name` pin this.
- `load_mcu` takes one section's wrapper (see above); the plan's comment block was ambiguous about it.
- The plan's example `board_pins_blank_and_comment_lines_in_aliases` is a hand test over the real reader; the 84 vectors add the other comment and blank-line shapes, all through the real configfile.
- Pre-existing build defect fixed in `cfg_diff.cpp`: since Task 10 `result_json.cpp` (`pyval_from_json`) uses `CHECK`, which needs `g_pass` and `g_fail`; `cfg_diff` did not define them and failed to LINK (cfg_tests defines them in its own main). `cfg_diff` now defines them. Task 10 did not build `cfg_diff` after that change.
- The red step ran after the implementation was written, with `pins.h` and `modules.h` hidden and a fresh name (`cfg11red`), as in Tasks 5 to 10: `fatal error: ph/cfg/modules.h: No such file or directory` and the same for `pins.h`.
- An unknown pin type to `setup_pin` just means no modifiers (pins.py:114-118), same as the oracle (vectors `setup_adc_*`, `setup_empty_*`).

Results on the cluster (job name cfg11; Python jobs through `tools/jogelab-py.sh`, name cfg11py): `gen_unit_vectors.py --update pins` prints `pins: 360 cases`, `--update board_pins` `board_pins: 84 cases`, `--check` ok for all sections; `make_corpus.py --pins` wrote 19 goldens and `--check` prints `corpus ok: 19 entries`.
`./cfg_tests pins` 554 passed 0 failed, `board_pins` 178 passed, `mcu` 33 passed, `module_runner` 11 passed; `cfg_diff pins-chains` 19 chains mismatch=0; `cfg_diff chains` exact=19 mismatch=0 and `cfg_diff reader` 293 cases exact=287 host-refused=2 inexact=4 mismatch=0 (unchanged).
Default run: `100% tests passed, 0 tests failed out of 7`.

## Task 12: LoadReport classification and the default-deny section policy

Files: `host/include/ph/cfg/policy.h`, `host/src/cfg/policy.cpp`, `host/src/cfg/policy_table.cpp` (all in `ph_cfg`), `host/test/cfg/test_policy.cpp` (8 tests in `cfg_tests`), `diag.h` (`Diag::waived`, `LoadReport::startable` honours it), `cfg_diff kinds <golden-dir>`.

Interfaces as built (namespace `ph::cfg`, exactly the plan's block): `Impl`, `Risk`, `Disp`, `OptInfo`, `KindInfo`, `find_kind(section_name)` (module = `py_first_word`, binary search), `kind_count()`, `kind_at(i)`, `Overrides{waived}`, `classify(config, overrides, report)`.

Behaviour:
- One Diag per kind in first-appearance order. Codes: `section.note`, `section.warn`, `section.block`, `section.unlisted` (no row, Block), `option.block`, `option.warn`, `override.used` (Note), `policy.unreviewed` (Note, count of used rows with `reviewed == false`). Option rows are scanned in every section of the kind.
- `waived` is set only on Block diags of a waived kind (including its option Blocks). `startable()` is true with no Error and every Block waived.
- `skew_correction`: Warn without a `skew_correction <name>` section, BlockPrint with one (handled in `classify`, text gets a suffix).
- Table: 37 baseline rows (21 Note, 3 BlockAll, 6 BlockPrint, 6 Warn, 1 skew) plus rows for kinds the generated corpus contains (plan decision 4, BlockPrint, `reviewed = false`): `filament_switch_sensor`, `gcode_button`, `resonance_tester`. All rows `reviewed = false`, owner decision O3 in the reason (not ruled; the design's recommendation is followed).
- `cfg_diff kinds` prints `<name>: kinds=<n> unlisted=[...]` per golden and exits 1 on any unlisted kind. Result: 19 chains, none unlisted; baseline and owner kinds=37; generated chains 37 to 39.

Results (job cfg12): `./cfg_tests policy` 8 ok, `274 passed, 0 failed`; `cfg_diff kinds` as above; default run `100% tests passed, 0 tests failed out of 7`.

## Task 13: plan_dump, the characterisation of today's board plan

Files: `host/tools/plan_dump.cpp`, `host/test/cfg/plans/plan_characterisation.json` (committed, 6 plans, longest line 93 bytes), `host/cmake/cfg.cmake` (executable `plan_dump`, links `ph_core`, ctest entry `cfg_plan_characterisation`), `host/tools/jogelab-build.sbatch` (`plan_dump` added to the default `TARGETS`).

Interfaces as built, exactly the plan's: `plan_dump --docs <dir>` prints the JSON document; `--check <file>` prints `ok: <n> plans` (exit 0), the first differing line (exit 1) or `cannot open <file>` (exit 2). The three `docs/configs/*.cfg` files are read by sorted name, then the three default configurations. Reads boardcfg only; `git status --short host/src host/include firmware` is empty.

Golden: all six plans have `ok=true` (no first error to record). Two runs of the program give identical output (cmp), and the check passes twice.

Notes:
- The default ctest count is now 8 (the earlier 7 plus `cfg_plan_characterisation`), not the plan's 7.
- `jogelab-test.sh` may pick the arm64 node macstudio (GCC 15.3). The full default build there fails in the existing `test_autosave.cpp` (`test_strip_duplicates_empty_section_name_tests_defaults`) with `-Werror=free-nonheap-object`, the same GCC 15 false positive Task 8 saw. It is not caused by this task. The green default run used `JOGELAB_NODE=jogewindows`. Later tasks should set it if macstudio is picked.
- Red step: with no golden, the check exits 2 with `cannot open .../plan_characterisation.json`.

Results (job name cfg13): `plan_dump --check` prints `ok: 6 plans` twice; default run `100% tests passed, 0 tests failed out of 8`.

## Task 14: RPK1 pack format, PackBackend, the laptop builder and the A/B slot choice

Files: `host/include/ph/cfg/crc32.h`, `host/src/cfg/crc32.cpp`, `host/include/ph/cfg/pack.h`, `host/src/cfg/pack.cpp` (all in `ph_cfg`); test kit `host/test/cfg/pack_writer.{h,cpp}`, `host/test/cfg/sha256.{h,cpp}` (in `ph_cfg_testkit`); `host/test/cfg/test_pack.cpp` (9 tests in `cfg_tests`); `host/tools/ratos_pack.py`; vectors `host/test/cfg/vectors/unit/crc32.jsonl` (60 cases), `vectors/pack/small.rpk` and `small.json` (manifest rows in `unit.sha256`); `gen_unit_vectors.py` sections `crc32` (a jsonl section) and `pack` (a `FILE_SECTIONS` entry that writes the two binary files); `cfg_diff` flags `--pack`; `run_reader_case(json, bool via_pack = false)`.

Interfaces as built, namespace `ph::cfg`, as the plan's block unless listed under differences:
- `uint32_t crc32_update(uint32_t crc, const void*, size_t)`: zlib CRC-32, `crc32_update(0, p, n) == zlib.crc32(p)`.
- `struct PackReader {read, ctx}`, `struct PackInfo {seq, file_count, tree_commit[20], configurator_commit[20], sha256[32]}`, `enum PackErr {kPackOk=0, kPackMagic=-1, kPackVersion=-2, kPackHeader=-3, kPackCrc=-4, kPackRanges=-5, kPackIndex=-6}`.
- `class PackBackend : FileSource`: default constructor, `static int open(const PackReader&, uint32_t slot_size, PackBackend& out, PackInfo* = nullptr)`, `stat`, `list`, `read`. The index and path table are copied into the object at `open()` (size `index_len`, about 20 KB for the 356 files).
- `int pick_slot(a, size_a, b, size_b, PackBackend& out)`.
- Test kit (`cfgt`): `std::string pack_build(files, seq, tree[20], cfgr[20], bool normalize = true)`, `PackReader mem_reader(const std::string& image)`, `std::string sha256(std::string_view)` (32 raw bytes) and `sha256_hex`.
- Python: `ratos_pack.build_pack(files: dict[str, bytes], seq, tree_commit_hex, configurator_commit_hex) -> bytes`, `parse_pack(image) -> (header dict, {path: bytes})` (an independent reader used by `--selftest` and the generator), CLI `--tree DIR --out FILE [--seq N]` and `--selftest`.

Layout facts the plan left open (fixed by the code and by `small.json`):
- The path table lists the paths back to back in entry order (no separators); `path_off` of entry 0 is `file_count * 20`. The index is zero padded to a multiple of 4, each file is zero padded to a multiple of 4, `data_off` of a file is relative to the header's `data_off`.
- The builder refuses (Python `ValueError`, C++ `std::invalid_argument`, both naming the path): an empty path, a leading or trailing `/`, a NUL, `//`, a `.` or `..` component, a duplicate, a name that is both a file and a directory, invalid UTF-8 (only when normalising).
- `tree_commit` and `configurator_commit` of `ratos.rpk` are both the pinned RatOS-configurator commit (`fetch_tree.COMMIT`): this phase has no separate tree commit.

Behaviour of `open()` (order of checks): header unreadable or `slot_size < 128` is -3 (a failing reader gives -3, not -1); magic -1; version -2; `header_len != 128` -3; header CRC -4; then, all -5: `index_off != 128`, `index_len` not a multiple of 4 or less than `file_count * 20` (64-bit arithmetic), `data_off != index_off + index_len`, `data_len` not a multiple of 4, the image not inside `slot_size`; then the index is read (a failed read is -6) and each entry is checked, -6: path inside the path table and past the entries, non-empty, no NUL, no leading slash, file range inside `data_len`, paths strictly ascending by bytes. The header CRC covers only bytes 0..123: index corruption is caught by the structure checks, the SHA-256 is an update-time check (`cfg_diff chains --pack` verifies it and prints it).

Behaviour of the backend:
- `stat("/")` is a Dir (also for an empty pack). A path is a File on an exact match and a Dir when some path starts with `<p>/`. A relative path, an empty one and a path with a trailing slash are `None`: the pack expects the normalised paths a `Vfs` hands down, whereas `MemBackend` normalises `/d1/` to `/d1`. The test `pack_list_and_stat_match_mem_backend` therefore compares the two backends on every probe except the trailing-slash ones, which it asserts separately.
- `list` returns the first path components, ascending and without duplicates, false for a file or a missing path. `read`: Dir gives `kFsIsDir`, missing `kFsNotFound`, a file larger than `max` `kFsTooBig` (before any read, `out` empty), a failed reader or a CRC mismatch `kFsIo` (`out` empty).
- `pick_slot` returns 0 when A was chosen, 1 for B, -1 when neither opens; `out` is the chosen backend. A slot that fails `open()` never wins, whatever its seq.
- The pack format has no directory entries, so an empty directory cannot be stored. The real tree has none.

Differences from the plan:
- `pick_slot` returns the chosen slot (0 or 1) instead of the plan's unspecified non-negative value, so a test can tell which slot won.
- `crc32.jsonl` has 60 cases (the plan says 60); the `{"len", "pattern"}` patterns are `counter` and `fill:<hex byte>`. `small.json` also carries the file contents (`{"text"}` or `{"repeat", "count"}`) and 17 `sha256_vectors` from `hashlib.sha256`, because the C++ test rebuilds the image from it and checks the test kit's SHA-256 against Python.
- `pack_path_equals_directory_path_for_reader_vectors` replays the 293 reader cases through a pack with `excluded=0`, but the 3 cases with an empty-directory key (`inc_glob_matches_directory_fails_open`, `inc_directory_named_directly`, `main_is_a_directory`) get the empty directories from a `MemBackend` overlay (`PackOverlay` in `result_json.cpp`; the pack answers first for everything it holds), because a pack cannot hold an empty directory. The test prints the overlay count (3).
- `cfg_diff chains --pack <rpk>` skips `oracle-root` and says so: that chain keeps the tree at its top and has no `RatOS/` directory for the pack to shadow. The other 18 chains are compared: `exact=18 mismatch=0`, the same per-chain counts as without the pack. `--pack` is a bare flag of `cfg_diff reader`, and takes the image path in `chains`.
- `gen_unit_vectors.py --update/--check` now writes each manifest row for the path relative to `host/test/cfg/`, so `pack` can list `vectors/pack/small.rpk` and `small.json`.
- GCC 15 `-Werror=free-nonheap-object` again: comparing a `std::vector<std::string>` with a temporary vector in `test_pack.cpp` failed the build on jogewindows (as in Task 8); the test compares element by element.
- The red step ran after the implementation was written, with `pack.h` hidden and a fresh name (`cfg14red`): `fatal error: ph/cfg/pack.h: No such file or directory`.

Notes for later tasks:
- `host/test/ratos/pack/ratos.rpk` is gitignored and must be built on the laptop before a cluster run that needs it: `python3 -I -X utf8 host/tools/ratos_pack.py --tree host/test/cfg/ref/tree --out host/test/ratos/pack/ratos.rpk` prints `packed 356 files, 742976 bytes, sha256 9a3b35d9...` (742,976 bytes against the 1,572,864 limit; two runs give the same hash). `jogelab-test.sh` copies it.
- Mounting for the real chain: the chain directory at `/v` (a `DirBackend`) and the pack at `/v/RatOS`; the longest prefix wins, so the stored copy is shadowed.
- A real chain through the pack reads the same 23 files and finds the same 236 sections as the directory run.

## Task 15: ConfigSnapshot and macro_specs

Files: `host/include/ph/cfg/snapshot.h`, `host/src/cfg/snapshot.cpp` (in `ph_cfg`); `host/include/ph/cfg/specs.h`, `host/src/cfg/specs.cpp` (new library `ph_cfg_gcrt`, links `ph_cfg` and `ph_gcode_rt`); `section_module` and `py_split_words` in `host/include/ph/cfg/modules.h` and `host/src/cfg/modules.cpp`; `host/test/cfg/test_specs.cpp` (10 tests); `host/tools/cfg_oracle/oracle_specs.py`, `export_chain_macros.py`; `host/test/cfg/vectors/unit/specs.jsonl` (88 cases, manifest row in `unit.sha256`); changed: `host/cmake/cfg.cmake`, `host/test/cfg/{result_json.h,result_json.cpp,tests.h,main.cpp}`, `host/tools/cfg_diff.cpp` (command `macros`), `host/tools/cfg_oracle/{common.py,gen_unit_vectors.py,make_corpus.py,README.md}`.

Interfaces as built (namespace `ph::cfg`), the plan's block as written:
- `struct ConfigSnapshot { std::shared_ptr<const ConfigStore> store; std::vector<SettingEntry> settings; std::vector<DeprecationLog::Warning> warnings; }` and `std::shared_ptr<const ConfigSnapshot> build_snapshot(const Loaded&, const std::vector<SettingEntry>&, const DeprecationLog&)`. `store` is the very `Loaded::config` pointer (shared, not copied), `settings` is the vector as given (check_unused fills it grouped by section in first-appearance order, so it equals the raw tracker order only when options are read section by section, as macro_specs does), `warnings` is `status_warnings()`.
- `void macro_specs(const Loaded&, AccessTracker&, std::vector<gc::MacroSpec>&, std::vector<gc::DelayedSpec>&, LoadReport&)` in `specs.h`.
- `std::optional<std::string> section_module(std::string_view, LoadReport&)` in `modules.h`; added `std::vector<std::string> py_split_words(std::string_view)` (str.split() with no argument).
- Test kit (`cfgt`, `result_json.h`): `specs_json(macros, delayed)`, `snapshot_json(snapshot)` as in the plan, and `tracker_json(const AccessTracker&)` (added). `ph_cfg_testkit` now links `ph_cfg_gcrt`; `cfg_tests` and `cfg_diff` link it too.

Behaviour of `macro_specs`:
- It visits EVERY section of `loaded.config` in `sections()` order and calls `section_module` first. A whitespace-only name (`[ ]`) is therefore reported HERE as the Error `section.no-module-name` (klipper_text `list index out of range`) and skipped. `load_pin_objects` does not call `section_module`, so phase 2 must not call both on the same load without removing the duplicate Diag (the loop of klippy.py is one loop; macro_specs is the first place it is written).
- Only sections whose first word is exactly `gcode_macro` or `delayed_gcode` (case-sensitive, as the module file name) and that have two or more words are read. A bare `[gcode_macro]` and a bare `[delayed_gcode]` are skipped with no reads.
- The `gcode_macro` getter order is the name check (`ConfigError` text `Name of section '<section>' contains illegal whitespace`, raised before any read), `get('gcode')`, `get('rename_existing', None)`, `get('description', 'G-Code macro')`, then `get(option)` for each `get_prefix_options('variable_')`. The tracker therefore holds `gcode`, `description` and the variables in that order; the None default of `rename_existing` is NOT recorded (configfile.py records a default only when it is not None), so an absent `rename_existing` leaves no entry. `rename_existing: ` (empty) is a present empty string, not None.
- `delayed_gcode`: `get('gcode')`, `getfloat('initial_duration', 0.0, minval=0.0)`; the default is recorded as a float. A value `nan` or `inf` passes the minval check (every comparison with nan is false) and cannot be written as JSON, so the vectors leave them out.
- Errors (ConfigError, PinError) become `module.error` Diags through `ModuleRunner` (collect-all); a section with an Error produces no spec but the tracker keeps the reads made before the error (vector `tracker_keeps_reads_before_the_error`).

Oracle and vector formats:
- `oracle_specs.py` runs the REAL `GCodeMacro` and `DelayedGcode` (`gcode_macro.py`, `delayed_gcode.py`, hashes in `refs.sha256`; `common.load_klipper` knows both now) over the real configfile and `ConfigWrapper`, in `sections()` order, catching the error of each section. Result `{"specs": {"macros": [...], "delayed": [...]}, "tracker": [[section, option, tagged value]], "errors": [text]}`. It needs jinja2 and runs with `host/tools/ratos_oracle/.venv/bin/python -I -X utf8` (on the cluster `tools/jogelab-py.sh` makes that interpreter the cluster oracle Python). The real `TemplateWrapper` compiles every template with jinja2, so a broken template is an error here; no vector and no real chain has one.
- Two substitutions in the oracle, both because the plan keeps those checks in `MacroStore::load_macro`: `ast.literal_eval` inside `gcode_macro` is the identity (so `variables` holds the raw text of each `variable_` option, and an invalid literal is not an error here), and the fake gcode's `is_traditional_gcode` is constant False (so `G-Code macro rename of different types` cannot fire). The getter sequence, the tracker and every other error are real.
- `common.py`: `FakePrinter` gained `load_object`, `get_reactor`, `register_event_handler`, a `config_error` class, and its gcode stub `register_mux_command`, `register_event_handler`, `is_traditional_gcode`, `get_reactor`. The earlier oracles are unaffected: `gen_unit_vectors.py --check` for wrapper, pins and board_pins and `make_corpus.py --check` stay equal.
- `specs.jsonl`: `{"id", "cfg": <text of one main file>, "expect": {specs, tracker, errors}}`, 88 cases of invented names. Whitespace-in-name cases use only ASCII whitespace (`\t`, `\x0b`, `\x0c`, `\x1c`, `\x1d`): the reader refuses a non-ASCII byte in a section name (`ph-nonascii-name`, Task 7), so a non-breaking space in a name cannot load.
- Chain goldens (gitignored, `host/test/cfg/golden/macros/`): `<name>.json` is `runtime_oracle.macros_raw_dict` of the chain's main file in the macros_raw shape (via `export_chain_macros.py`), `<name>.tracker.json` is the whole `oracle_specs.py --chain` output (specs, tracker, errors). 20 chains (the 19 of the corpus and `oracle-root`; `oracle-root.json` is byte-identical to `host/test/ratos/golden/macros_raw.json`). They come from `make_corpus.py --macros` (serial) or, split over the cluster, `--macros-worker IN OUT` per shard and `--macros-install OUT` on the joined file. `--update` and `--check` do NOT write or verify them (19 chains of jinja work would not belong on the laptop; the comparison of `cfg_diff macros` is the check).
- `cfg_diff macros <macros_raw json> <mount dir> <main> [<tracker json>]`: loads `<mount dir>` at `/v` with `DirBackend`, runs `macro_specs`, compares every field (floats by value) and, with the fourth argument, the whole tracker in order. Prints `macros: <n> delayed: <m> mismatches: <k>` and `tracker: <touched> touched of <options> options, mismatches: <k>`; `<options>` counts the own options of the macro and delayed_gcode sections, so `touched` can be larger (it includes the defaults the getters recorded for options the file does not have). Exit 1 on any mismatch or load failure.

Deviations and findings:
- The red step ran after the implementation was written, with `snapshot.h` hidden and a fresh name (`cfg15red`): `fatal error: ph/cfg/snapshot.h: No such file or directory`, as in Tasks 5 to 14.
- The plan asks for `specs` vectors with the `rename of different types` and `is not a valid literal` cases only as "supplied raw, no error"; the oracle substitutions above are how that is realised.
- `make_corpus.py` has the extra modes `--macros`, `--macros-worker` and `--macros-install` instead of calling the exporter from `--update` (see above).
- The default ctest count is 8 (Task 13), not the plan's 7.
- `JOGELAB_NODE=jogewindows` was set for every build (the macstudio GCC 15 `-Werror=free-nonheap-object` problem recorded in Task 13).

Results on the cluster (job name cfg15; the 20 chain goldens were produced with `tools/jogelab-shard.sh` over the corpus names, 33 shards, about 5 minutes including the queue):
- `gen_unit_vectors.py --update specs` prints `specs: 88 cases`; `--check specs`, `wrapper`, `pins`, `board_pins` ok; `make_corpus.py --check` prints `corpus ok: 19 entries`.
- `./cfg_tests specs` 215 passed, 0 failed; `./cfg_tests snapshot` 16 passed; `./cfg_tests section_` 54 passed.
- `cfg_diff macros` over the oracle root with `host/test/ratos/golden/macros_raw.json`: `macros: 188 delayed: 5 mismatches: 0`; over `baseline` with its tracker: `macros: 189 delayed: 5 mismatches: 0` and `tracker: 554 touched of 407 options, mismatches: 0`. The same holds for all 18 other chains (every chain has 189 macros, 5 delayed, 554 tracker entries; the oracle root has 512).
- Default run: `100% tests passed, 0 tests failed out of 8`.

## Task 16: AutoSave, SavePlan and the SAVE_CONFIG bytes

Files: `host/include/ph/cfg/save.h`, `host/src/cfg/save.cpp` (in `ph_cfg`); `ConfigStore::add_section`, `remove_section`, `write_config_string` in `store.h` and `store.cpp`; `host/test/cfg/test_save.cpp` (17 tests); `host/tools/cfg_oracle/oracle_save.py`; `host/test/cfg/vectors/unit/save.jsonl` (251 cases, manifest row in `unit.sha256`); changed: `host/cmake/cfg.cmake`, `host/test/cfg/{result_json.h,result_json.cpp,tests.h,main.cpp}`, `host/tools/cfg_oracle/{gen_unit_vectors.py,README.md}`.

Interfaces as built (namespace `ph::cfg`), the plan's block with the additions listed below:
- `ConfigStore`: `bool add_section(sv)` (false for `DEFAULT`, an existing name, or a limit), `bool remove_section(sv)`, `std::string write_config_string() const` (RawConfigParser.write then `str.strip()`, via `py_strip`, so a trailing space of the last `name = ` line is stripped too).
- `save.h`: `PendingStatus`, `Clock`, `FixedClock`, `SeqClock`, `SavePlan`, `AutoSave` exactly as the plan; `AutoSave::state()` (the working copy of the autosave store) was added.
- `AutoSave::set(section, option, value)`: 0; -1 for `DEFAULT`; -2 when a store limit is hit; -3 when the option name has a byte >= 0x80 (Python's `lower()` is not reproduced, the same rule as the reader). Nothing changes on a nonzero result.
- Diag codes of `SavePlan::error` (all Klipper-class, `klipper_text` is the exact `gcmd.error` text): `save.unreadable`, `save.corrupt`, `save.unparsable`, `save.conflict` (with `section` and `option` set); host-only: `ph-limit-file` and the limit codes of the include walker.
- Test kit (`cfgt`): `run_save_case(json)` and `pending_json(PendingStatus)` in `result_json.h`.

Behaviour that later tasks need:
- The pending status keeps the option key AS GIVEN to `set` (Klipper's `pending[section][option]` is not lower-cased), while the store lower-cases it. Two sets with `K` and `k` give two pending keys and one stored option.
- `set("", option, v)` follows `RawConfigParser`: the section `""` is created (empty) and the option goes to `[DEFAULT]`. The new file then fails to read back (`[]` is not a header); vectors `section_empty_name` and `option_empty_name` record that Klipper does the same.
- `remove_section` of a section that came from the loaded block counts as an existing section (pending item `None`).
- `plan` joins a relative main path against `/` (as `load_main_config` does) and returns `main_name` joined. The include-conflict check iterates `AutoSave` sections in store order and `options()` order (own options, then `[DEFAULT]` keys), so the first conflict in that order is the reported one.
- `apply` is D10: copy main to backup, write_replace temp, rename temp over main. Klipper renames main to backup first, so there is a moment with no main file; here the main file is always old or new. An existing backup of the same stamp is replaced (as `os.rename` does).
- `SeqClock` scans the directory of the main file with `FileSource::list`; the digits after `-seq` may be 1 to 9 long; `<stem>-seqN.cfg` for a `.cfg` main, `<name>-seqN` otherwise.

Oracle and vector format (`oracle_save.py`): the case is `{"id", "files", "main" (default /v/printer.cfg), "ops", "after_load"}`; `after_load` (an addition to the plan's format) maps a path to new text or `null` and is applied between the load and SAVE_CONFIG. It is how the vectors produce the cases the plan lists as "an unreadable main file" and "an include that does not exist": a real `load_main_config` cannot succeed on such a case, so the file is damaged after the load. `expect` is `{ok, error, set_results, pending, files, restart, reload}`; `set_results` (addition) is 0 per op, or -1 where `add_section("DEFAULT")` raised `ValueError`; `reload` is the full `oracle_reader.load_real` result of the main file after the call. `time.strftime` is replaced by a function returning `-20260101_120000`. The C++ test compares `ok`, `error`, `set_results`, `pending`, `files` (byte for byte, every file below `/v`), `restart`, and from `reload` the fields `ok`, `sections`, `defaults` and, when the reload fails, the error class and text.

Deviations and findings:
- The red step ran after the implementation was written, with `save.h` hidden and a fresh name (`cfg16red`): `fatal error: ph/cfg/save.h: No such file or directory`, as in Tasks 5 to 15.
- The plan asks for `>= 120` cases; there are 251: 60 fixed-seed random `set`/`remove_section` sequences over five top files, the rest hand-written (value shapes, existing and corrupt blocks, includes, name rules, pending shapes, `after_load` damage).
- Cases found while writing the vectors that differ from what one would assume: a header on line 1 makes the existing block corrupt in `cmd_SAVE_CONFIG` too (its lines 2 and 3 start with `\n#*# `); a CR inside a value is written as it is and the file does not read back (Klipper's text-mode open turns it into a newline, so the reload error is `ParsingError`); two headers in the top file give the corruption error, also for a state that has sections.
- The vectors were first generated on the laptop (one run of 0.6 s under `nice prlimit`, after two cluster attempts failed on two invalid cases of mine: a BOM first line and an option before the first header), then `--check save` was run on the cluster (`jogelab-py.sh`, native on jogewindows): `ok: save 251 cases`.
- The default ctest count is 8 (Task 13).
- `JOGELAB_NODE=jogewindows` was set for every build (the macstudio GCC 15 `-Werror=free-nonheap-object` problem recorded in Task 13).

Results on the cluster (job name cfg16): `./cfg_tests save`, `autosave` and `store`: 2563 passed, 0 failed for the first filter (the vector replay is 2550 of them), 144 passed for `autosave`, 12 passed for `store`; default run `100% tests passed, 0 tests failed out of 8`.

## Task 17: [save_variables]: strict parser profile, BasicInterpolation and VariablesFile

Files: `host/include/ph/cfg/interp.h`, `host/src/cfg/interp.cpp` (in `ph_cfg`, strings only); `host/include/ph/cfg/savevars.h`, `host/src/cfg/savevars.cpp` (in `ph_cfg_gcrt`); `ParserProfile::strict` in `reader.h` and `reader.cpp`; `host/test/cfg/test_savevars.cpp` (16 tests); `host/tools/cfg_oracle/oracle_vars.py`; `host/test/cfg/vectors/unit/interp.jsonl` (71 cases) and `vars.jsonl` (158 cases: 79 `read`, 79 `save`), manifest rows in `unit.sha256`; changed: `host/cmake/cfg.cmake`, `host/test/cfg/{tests.h,main.cpp}`, `host/tools/cfg_oracle/{gen_unit_vectors.py,README.md}`.

Interfaces as built (namespace `ph::cfg`), the plan's block with the additions listed below:
- `ParserProfile::strict` (default false). `ReadStatus::Code` gained `DuplicateSection` and `DuplicateOption`; `ReadStatus::text` is empty for both (Python's text is not observable through `loadVariables`). The profile of `configparser.ConfigParser()` is `{inline_prefixes = false, strict = true}`.
- `bool interp_before_set_ok(string_view)`, `bool interp_before_get(string_view, const std::function<std::optional<std::string>(string_view)>& lookup, std::string& out)`. `lookup` receives the ASCII-lower-cased name and returns the RAW text of the option (Python's `map[var]`), which is interpolated in turn only when it contains a `%`.
- `savevars.h`: `VarEntry`, `VarsRead`, `variables_read`, `SaveVarCode`, `SaveVarResult`, `variables_save` exactly as the plan. Addition: `VarsRead::host_refused`, true when a section or option name, or the name of a `%(name)s` reference, has a byte >= 0x80 (Python lower-cases with Unicode rules, the host with ASCII rules). Any `ReadStatus::host` issue sets it. `variables_save` returns `HostRefusedName` when ANY name of the new dictionary (an old one too) has a byte >= 0x80.

Behaviour that later tasks need:
- Strict mode follows `_read` exactly: a second non-DEFAULT header in one buffer fails at once; `[DEFAULT]` may be repeated but its options may not repeat (also across two `[DEFAULT]` headers); the duplicate test runs after `optionxform` (`A` then `a` fails); a duplicate stops the read and drops a pending `ParsingError`.
- `ConfigParser.items('Variables')` order is [DEFAULT] options FIRST (a section option that overrides a default keeps the default's position), then the section's own others. The plan's text said "own options, then [DEFAULT]": that is wrong, the vectors (`read_default_overridden_by_section`, `read_same_name_in_default_and_section_order`) record the real order and `VarsRead::vars` follows it. The order is only visible in `vars` order, since the dictionary is keyed by name.
- `variables_read` takes the file text; text mode is reproduced inside it (invalid UTF-8 fails, CRLF and lone CR become LF). The caller must not translate. A missing file is the empty text.
- A value such as `1 # x` is a valid Python literal (Python's own comment), so `a = 1 # x` loads as 1; `a = 1 ; x` fails. Values are not cut at `#` or `;` (no inline prefixes).
- `save` with a name that sorts equal after lower-casing (`Foo` and `foo`): the later pair in sorted byte order wins, i.e. the OLD lower-case value. A name starting with `#` or `;` is written as a comment line and the variable disappears on reload (`ok`, but absent); a name like `[a]` becomes a section header on reload (`ok`, absent); an empty name, a newline in a name, make the reload fail.
- The oracle runs the REAL `SaveVariables` class (not a quoted copy): `read` writes the text to a scratch file and constructs it, `save` constructs it over an empty file, sets `allVariables` from `current` and calls the real `cmd_SAVE_VARIABLE` with a gcmd whose `get` returns the case's name and value. `common.load_klipper('save_variables')` already verifies the file against `refs.sha256`, so no line-range hash is needed. The exception classes of `ast.literal_eval` are learned first, so a `SyntaxError` is recorded as `{"code": "literal", "python_class": "SyntaxError"}`; the C++ test accepts `LiteralRejected` for both (deviation V1). The vectors contain no case where Python accepts a literal that `py_literal_eval` rejects.

Deviations and findings:
- The red step ran after the implementation was written, with `interp.h` hidden and a fresh name (`cfg17red`): `fatal error: ph/cfg/interp.h: No such file or directory`, as in Tasks 5 to 16.
- Plan said `items` gives "own options, then [DEFAULT]": corrected above (the oracle says [DEFAULT] first).
- Plan said `vars` case `save "%(x)s"` has `code: reload`: it does when there is no `x`; with an existing `x` the reference resolves and the save is ok (both cases are in the vectors).
- Counts: 71 interp cases (plan >= 40) and 158 vars cases (plan >= 90). The generator asserts both floors.
- The test count is 16, every name the plan lists (the first two are the vector replays).
- Not compared with Python (host-refused or out of scope): names with a byte >= 0x80, sets, bytes and complex literals, tuple dictionary keys and ints beyond int64 (all in the `py_literal_eval` deviation list), deep nesting. No vector contains them; hand tests cover the non-ASCII refusal.
- Vectors were generated on the laptop (about 1 s each under `nice prlimit`, 229 small cases, no batch to split); `--check interp` and `--check vars` print `ok: interp 71 cases`, `ok: vars 158 cases`.
- The default ctest count is 8; `JOGELAB_NODE=jogewindows` was set for every build.

Results on the cluster (job name cfg17): `./cfg_tests interp` 99 passed, `./cfg_tests vars` 500 passed, `./cfg_tests parser` 216 passed, 0 failed each; default run `100% tests passed, 0 tests failed out of 8`.

## Task 18: Fuzz, the gate, sanitizers, limits measurement, coverage, licence guard

Files: `host/tools/cfg_oracle/gen_fuzz.py`, `gate.sh`, `cluster_coverage.sh`, `check_paths.sh`; `host/test/cfg/fuzz_apply.{h,cpp}`, `replay.{h,cpp}`, `test_fuzz.cpp`; `host/test/cfg/fuzz-seeds/{small.cfg,blocks.cfg,support.json}`;
`host/test/cfg/vectors/fuzz-slice/{reader,getter,glob,pins,save}.jsonl` (300 cases each) and `vectors/unit/canon.jsonl` (44 cases, section `canon` of `gen_unit_vectors.py`, which also gained `--interp-diff <section>`);
changed: `host/tools/cfg_diff.cpp` (commands `fuzz`, `explain`, `measure`, `fuzzcrash`, `gate`), `loader.h`/`loader.cpp` (`Loaded::stats`, `LoadStats`), `host/cmake/cfg.cmake` (options `CFG_SANITIZE`, `CFG_COVERAGE`, `cfg_diff` gets `CFGT_CFG_DIR`),
`test_wrapper.cpp`, `test_pins.cpp`, `test_glob.cpp`, `test_savevars.cpp` (their vector replays now call the shared `replay.cpp`), `README.md`.

Interfaces as built (namespace `cfgt` unless noted):
- `fuzz_apply.h`: `std::string apply_edits(std::string, const json& edits)`, `std::string canon_json(const json&)`, `std::string canon_sha(const json&)`, `struct FuzzEnv {seeds_dir, chains_dir}`, `struct FuzzResult {Verdict, what}`, `FuzzResult fuzz_check(kind, line, env)`, `json fuzz_host_result(kind, line, env)`.
- `replay.h`: `json run_wrapper_case(const json&)` (`{"load_failed": true}` when the host cannot load the file), `json run_pins_case`, `json pins_state_json(PinSpace&)`, `std::vector<std::string> run_glob_case`, `std::string vars_case_diff(const json&)`. These were moved out of the test files; `cfg_tests` and `cfg_diff` share them.
- `ph::cfg::LoadStats {peak_open_text_bytes, files_read}` and `Loaded::stats`; `build_fileconfig_with_includes(..., LoadStats* = nullptr)`. `peak_open_text_bytes` is the most text the include walker holds at once (the sum of the open files of the include stack).
- `Arena::compact(std::vector<Span*>&)` (in `store.h`): rebuilds the arena from the spans given, consuming and freeing the old chunks in offset order.
- Result JSON of the test kit gained `host_first`: the first Error of the report is host-only.
- `cfg_diff fuzz <kind> <file>... [--seeds-dir D] [--chains-dir D]`, `explain <kind> <file> <id>`, `measure <chains-dir> <name>`, `fuzzcrash <seconds> <seed>`, `gate <test/cfg dir>`; `gen_fuzz.py --kind K --seeds S --count N --seed S --out F | --jobs IN OUT | --make-jobs KIND SEEDS TOTAL PER OUT [BASE] | --slice | --check-slice | --explain F ID | --stats F | --selftest`.

Deviations from the plan, with the reason:
- The canonical JSON of the fuzz hashes sorts object keys on both sides (`json.dumps(..., sort_keys=True)` against `nlohmann::json`, whose objects are sorted); the plan wanted `ordered_json` with the oracle's insertion order. Arrays keep their order, so the comparison is as strict. Test `canon_json_matches_python` (44 vectors, astral characters and control characters included) covers the encoder.
- Reader fuzz lines carry two more fields than the plan lists: `cls` (the Python error class) and `fsha` (SHA-256 of the files-read list), so an error case can be checked for class, text and the files read before the error without the full oracle result. A getter, glob, pins or save line has only the hash; `gen_fuzz.py --explain` and `cfg_diff explain` give the two full results for a diff.
- The seeds are valid configurations. The plan said every construct of design 15.2 (4) appears in a seed line; the constructs that make a load fail (mutual and self includes, missing files, bad headers, a corrupted autosave header, the 17-deep chain) are in the generator's construct list and in the support tree `fuzz-seeds/support.json`, not in `small.cfg` and `blocks.cfg`, which would otherwise fail on their first line. Both seeds load clean (18 and 9 sections).
- Real-chain mutation constructs contain no `/v/` (an absolute include of the synthetic seeds): `run_edit_case` writes the bytes as they are, so Klipper could not follow them.
- Fuzz generation went through `tools/jogelab-shard.sh` (33 shards over the five nodes, one `--make-jobs` job file per file) instead of the laptop: 100000 + 25004 reader cases, 100000 getter, 50000 glob, 50000 pins, 20001 synthetic and 1000 real-chain save cases take a few minutes in all, most of it the copy of the tree. `cfg_diff gate` counts a file as real-chain when its name contains `-chain`.
- Classification: an `inexact` verdict needs a non-ASCII repr on either side (the host sets its own flag), which is narrower than "the input contains a byte >= 0x80"; an ok=true case with non-ASCII bytes must be exact. After a host refusal that comes first in the report (`host_first`) the case is `host-refused` without a comparison of the later errors, because the refusal may have replaced Klipper's error at that point (a NUL path, a limit); Klipper's first error before any refusal is compared as usual.
- Generator exclusions, each because the oracle's answer is not a loader input: glob patterns that leave `/v` by `..` (they read the scratch directory's parent, which holds other jobs' files, so the same case gave different answers on two runs); `claim` pin names that contain a space (`claim` is a one-name convenience, `update_command` is compared).
- `check_paths.sh`: (a) is checked against the first merge (`37389c0`) as planned; (e) is checked against the `ratos-on-esp` side of the LATEST merge (`04cc19f^2`), because the later merges legitimately add lines to `host/CMakeLists.txt` (the merge of the other branch's `py_value.cpp`); check (c) allows `host/test/gcode_rt/scenarios/worlds/*.cfg` (the macro runtime's invented scenario worlds, committed by the other branch); check (d) exempts names that are public (Marlin M-codes, `RatOS`, `PAUSE`, `RESUME`), uses whole-word matching and covers the loader's own files (`host/test/cfg`, `host/tools/cfg_oracle`, `docs/dev/config-loader-*.md`, the loader's plan and design), because the other branch's macro-runtime documents and the older ratos-on-esp design legitimately list macro names.
- The sanitizer and coverage builds instrument only the loader's own targets (`ph_cfg`, `ph_cfg_pc`, `ph_cfg_gcrt`, `ph_cfg_testkit`, `cfg_tests`, `cfg_diff`), not the macro runtime and the template engine.
- `cfg_diff gate` also prints `G4 pin objects` (the `pins-chains` comparison) and the G3 save-sequence line separately; `gate.sh` adds the G7, G9, G10 and interpreter lines and the limit-test line of G8 (`./cfg_tests limit`, same job), which the in-process gate cannot run.
- The fuzz files are generated only when missing or older than `gen_fuzz.py` (`gate.sh --force` regenerates). After the last two generator edits (the glob pattern filter and the invented section name of the real-chain save sequences) only `glob-small` and `save-chain` were regenerated; the files of the kinds whose generation code did not change were touched, not regenerated (the file dates are the plan's staleness rule, the contents did not depend on the edit).
- `check_paths.sh` (d) caught a RatOS macro name in `gen_fuzz.py` (a section name in the list of the real-chain save sequences) in the first full gate run; it was replaced by an invented name and the gate rerun. The gate's final run is the second full one: stages 1 to 8, `GATE G1-G10: PASS`.
- The gate's `G4 touched options` line counts tracker pairs whose option exists in the chain, with section names compared lower-cased (the tracker records them lower-cased; the golden chain keeps their case).

Findings of the gate that changed the code (each has a test or a vector):
- G8, peak heap: the first measurement of the baseline was 588287 bytes against the budget of 460800. Steady live heap after the load is 308950 bytes (arena 207691). The rest was transient: `freeze()` built a second arena beside the first, `read_config_file` held a file twice, the walker's line buffer was a second copy of each file, and `append_fileconfig` made a third copy to cut `#` comments the walker had already cut. Now: `Arena::compact` frees old chunks as it consumes them, newline translation is done in place, the walker packs its line buffer inside the file's own text (never past the read position), `append_fileconfig` skips its copy when the text has no `#`, and the store's arena chunks are 16 KB. Result 424713 bytes, `max_open_text` 105023 (budget 133120). All 34000 cfg_tests checks and the 293 reader vectors, 19 chains and the fuzz still equal Klipper afterwards.
- Glob fuzz: `file/.` is not a path in POSIX (ENOTDIR) and Python's glob does not match it; `Vfs` dropped `.` lexically and said the file exists. `Vfs::resolve` now treats `.` like `..` (the directory it is applied to must exist). Test `vfs_dot_after_a_file_is_not_a_path`.
- Reader fuzz: a NUL byte in an include path. Python raises `ValueError("embedded null byte")` for a magic pattern and says "does not exist" for a plain name; the host looked the NUL name up. It now refuses both with the host-only error `ph-nul-in-path` (counted `host-refused`) and goes on. Test `include_nul_in_path_is_host_refused`.

## Phase 1 in short: what each task turned out to be

One paragraph per task, in the style of `docs/dev/macro-runtime-as-built.md`: what the plan said, what was true, what changed. The full records
(interfaces, counts, notes) are the per-task sections above and below; where a paragraph and a section disagree the section is right.

- **Task 1 (reading, bring-up, notes, design amendments).** The plan expected a clean reading of the pinned Klipper and RatOS code. The pin had five more
  files to fetch (`pins.py`, `board_pins.py`, `mcu.py`, `stepper.py`, `msgproto.py`; 58 in all), one line citation of `glob.py` was off (`105-109`, not
  `126-130`), and a second merge of `ratos-on-esp` changed the baseline counts: the default run is 8 tests now, not the 5 and 6 that were quoted at different
  times. The design gained 18 amendments (P1 to P8 and the rest); nothing about the loader's shape changed.
- **Task 2 (oracle foundation, 293 hand-written reader vectors).** The plan's case format needed three additions: a file key ending in `/` (an empty directory),
  the literal `/v/` in file text meaning the scratch root (so absolute includes work for Klipper), and `run_edit_case(..., main=...)`. `autosave.found` turned
  out to mean "the block text of `_find_autosave_data` is non-empty", which is true with no header at all (Klipper returns `"\n\n"`); every later comparison is
  built on that reading.
- **Task 3 (real-chain corpus, Configurator variants, L2 spike).** The plan's `printer.cfg` section-count criterion (above 100) could not hold: the Configurator's
  `printer.cfg` has 8 header lines and the rest comes in through includes (236 sections after loading). Each chain's `RatOS/` holds the 356 `.cfg` files, not the
  919-file tree. All 8 Configurator variants generated; the L2 spike ran real `klippy.py` to `ready` on the cluster over `baseline` and `owner` (233 of 236
  sections touched) on CPython 3.14.4, a cross-check of typed reads and not an authority for macro text.
- **Task 4 (build wiring, pyrules, limits, harness).** The default ctest count is 7 after this task, not 6: the plan's count missed `gcode_rt_diff_synthetic`.
  `py_rstrip` and `py_indent` stop at invalid UTF-8 (an invalid byte is never white space); real Klipper never sees such text because the file is refused first.
- **Task 5 (paths, Vfs, backends).** The plan left the mount rules open; they were decided: the longest mount wins with no fall-through, mount points and the
  directories above them are always directories, relative paths stat as None (the include walker joins against `/` first), a sink call on a mount without a sink
  is `kFsIo`. `Vfs::list` order is unspecified by contract.
- **Task 6 (glob, fnmatch).** A hand port of the regex semantics (atomic `.*?fixed`, sre class parsing), verified by 2768 oracle cases rather than the planned 480.
  A relative magic pattern with no directory part lists the directory `""`, which a Vfs answers with false, so the walker must join against `/` first. The
  exhaustive enumeration of every pattern of length 1 to 4 over `[ ] ! - a b` raised no Python exception, so no error-shaped expectation exists.
- **Task 7 (store, arena, parser core).** 16 tests, not 15. The parser replays 136 of the 144 parser vectors; 8 follow an include or an unreadable main and wait
  for Task 8. A line over the limit still parses and is stored (the plan did not say). Non-ASCII option names are host-refused: Python lower-cases beyond ASCII.
- **Task 8 (includes, file reader, diagnostics, `load_main_config`).** The plan expected `host-refused=0` in the reader replay; the real count is 2
  (`plain_unicode_names`, `inc_depth_17_chain`: Klipper has no depth limit). `error.class` is compared, which is stronger than the plan. The `+block` chains were
  deferred to Task 9, then compared on every field. Several of the helper behaviours (the walker adds the top file itself, every read attempt is recorded in
  `files()`, a refused file is not) are recorded in the Task 8 section.
- **Task 9 (autosave split, strip duplicates, merge).** `Origin::file` of options merged from the block is the sentinel `kAutosaveFile` (0xFFFF), not an index into
  `files()`; a parse error in the block skips the merge, as Klipper raises first; two headers in a row are valid block text (Klipper's `strip()` removes the newline
  the second one needs), which the author first got wrong and the oracle corrected.
- **Task 10 (PyVal, ConfigWrapper, tracker, deprecations, `check_unused`).** The plan quoted a message that the pinned `configfile.py` does not have: the real
  texts are `Section '%s' is not a valid config section` and `Option '%s' is not valid in section '%s'`. `[DEFAULT]` keys of a block are exempt for every section the
  block names. `py_eq` was added beside `same_as` (dictionary-key equality versus type-exact). 499 getter vectors, not the 220 planned.
- **Task 11 (pins, `board_pins`, the `[mcu]` reads, module runner).** `load_mcu` takes the wrapper of one `mcu` section; the klippy loop is `load_pin_objects`.
  The oracle's mcu getter sequence is a transcription of `mcu.py:550-600` (that file cannot be imported without `serialhdl` and `chelper`); the getters are the real
  ones. A pre-existing link failure of `cfg_diff` (the test kit's `CHECK` needs `g_pass`/`g_fail`) was fixed here. 360 pins and 84 `board_pins` vectors.
- **Task 12 (classification and the default-deny policy).** As planned, no deviation. `classify()` is explicit: it is not part of `load_main_config`.
- **Task 13 (`plan_dump`).** The default ctest count rose to 8. The macstudio node (aarch64, GCC 15.3) trips `-Werror=free-nonheap-object` on a vector compare in
  `test_autosave.cpp`, so default runs set `JOGELAB_NODE=jogewindows`.
- **Task 14 (RPK1 pack).** `pick_slot` returns the chosen slot (0 or 1), not only -1. The pack holds no empty directories, so three reader cases are served from a
  memory overlay in the via-pack replay; `oracle-root` has no `RatOS/` to shadow and is skipped (18 chains via pack, not 19). The index is not covered by the header
  CRC: a flipped index byte that keeps the structure valid is caught only at the first file read or by the update-time SHA-256.
- **Task 15 (snapshot, macro and delayed specs).** The oracle makes `ast.literal_eval` the identity and `is_traditional_gcode` constant False, so the literal and rename
  checks belong to `MacroStore::load_macro` and are not compared. `make_corpus.py --macros` produces the goldens on the cluster. `macro_specs` calls `section_module` for
  every section, so a whitespace-only section name yields `section.no-module-name` there and phase 2 must not duplicate it.
- **Task 16 (`AutoSave`, SAVE_CONFIG bytes).** `AutoSave::set` returns -2 and -3 beyond the planned -1 and 0; `apply` follows D10 (atomic rename of the main file), not
  Klipper's rename order. 251 vectors; the real-chain pending-set sequences moved to this task's fuzz (1000 of them, gate line `G3 save sequences`).
- **Task 17 (`[save_variables]`).** `items()` order is `[DEFAULT]` first, the opposite of the plan's text; `a = 1 # x` is a valid Python literal and loads as 1. The oracle runs
  the REAL `SaveVariables` class instead of a quoted copy. V1: `py_literal_eval` rejects sets, bytes, complex, tuple keys, ints beyond int64 and deep nesting.

## G7 probe

Run on jogewindows (Alpine g++ 15.2.0 inside bwrap, the node `jogelab-test.sh` picks by default) with the plan's command (`host/tools/jogelab-test.sh --name cfgprobe --target plan_dump --run '<probe>'`); it printed:

```
ASAN_UBSAN_OK
UBSAN_ONLY_OK
```

So AddressSanitizer and UBSan are both in the cached rootfs and the first branch of the plan's step 5 applies: `-DCFG_SANITIZE=ON` adds `-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer` to the loader's own targets (`ph_cfg`, `ph_cfg_pc`, `ph_cfg_gcrt`, `ph_cfg_testkit`, `cfg_tests`, `cfg_diff`). Results of that build (job name `cfgasan`, final run of `gate.sh`): `cfg_tests` 34115 passed, 0 failed; `cfg_diff gate` `PASS` with every `mismatch=0` (the same table as the optimised build, the fuzz included); `cfg_diff fuzzcrash 600 7` (a separate job, the Slurm limit is 30 minutes): `fuzzcrash: 624810 cases, 0 crashes (129793 loaded, 78383 saved)` (an earlier manual run of 600 s: 615022 cases, 0 crashes). The first `fuzzcrash` run found a heap-use-after-free in the TOOL itself (a range-for over a temporary `json::parse(l)["edits"]` while loading the construct pool), not in the loader; it was fixed in `cfg_diff.cpp` and the run repeated. The probe on `jogelab-vm` (the glibc node) was not needed: its job could not be submitted (the default 8 cpus exceed the node's 4; `JOGELAB_CPUS` would be needed).

## Interpreter check

Design G2: the expected values are CPython 3.12.3; RatOS images run CPython 3.11, which is neither on the laptop nor on the cluster; CPython 3.13.5 is on the cluster's head node (`ssh jogelab`, `python3.13`), so the stdlib-only oracles were run there on the copy of the tree (`gen_reader_vectors.py --interp-diff` and `gen_unit_vectors.py --interp-diff <section>`, a flag added in this task; `gen_fuzz.py --check-slice` too). 3.11 itself stays unchecked.

| Result set | Cases | Differing under 3.13.5 |
|---|---|---|
| reader vectors (parser, include, autosave) | 293 | 0 |
| pyrules | 219 | 0 |
| paths | 1960 | 0 |
| glob | 117 | 0 |
| fnmatch | 2768 | 0 |
| wrapper | 499 | 0 |
| save | 251 | 2: `str_cr_73`, `str_last_cr_74` |
| interp | 71 | 0 |
| vars | 158 | 0 |
| pins, board_pins, crc32, canon | 360, 84, 60, 44 | 0 |
| fuzz slices (reader, getter, glob, pins, save) | 300 each | 0 (`--check-slice` reproduces them byte for byte) |

The two ids are a value with a lone `\r` written by `ConfigAutoSave.cmd_SAVE_CONFIG`: `RawConfigParser._write_section` is `str(value).replace('\n', '\n\t')` at `configparser.py:910` in 3.12.3 and `.replace('\r', '\n').replace('\n', '\n\t')` at `configparser.py:971` in 3.13.5, so 3.13 writes `a\r b` as a continuation line, the saved block reloads cleanly, and 3.12 writes the bare `\r`, which reads back as a line break the next load rejects. The host follows 3.12 (the vectors). Not skipped: the Jinja2-dependent sections (`specs`) and the golden chains, which need the pinned Jinja2 2.11.3 venv; they are listed as not checked under 3.13. The gate prints one line: `G2 interpreter ... differ under 3.13.5: str_cr_73 str_last_cr_74 ...; 3.11 is not checked`.

## Measured numbers of the gate

| Item | Value |
|---|---|
| G8 peak heap, baseline (`alloc_count`, one `load_main_config` through `DirBackend`) | 424713 bytes (budget 460800; 588287 before the memory fixes of Task 18) |
| G8 most text held open at once, baseline | 105023 bytes (budget 133120) |
| G8 steady live heap after the load, baseline | 308950 bytes (arena 207691, 236 sections, 23 files) |
| G8 bytes per second (20 loads, optimised build) | 88 to 129 MB/s measured over several runs on jogewindows (21 MB/s in the ASan build) |
| G9 line coverage of `src/cfg` | 97.25% of 2651 lines; every file at least 90% (lowest `wrapper.cpp` 90.45%, `save.cpp` 91.43%, `store.cpp` 94.68%). Before the coverage tests three files were below 90%: `pyval.cpp` 85.71%, `wrapper.cpp` 87.76%, `dir_backend.cpp` 88.30% (total 96.11%); the tests `pyval_same_as_none_bool_and_tuple_branches`, `pyval_py_eq_str_and_tuple_branches`, `wrapper_where_finds_section_default_and_absent_options`, `getfloat_above_and_below_error_texts` and `dir_backend_special_files_trailing_slash_root_and_io_errors` closed them |
| G1 reader vectors | exact 287, host-refused 2, inexact 4, mismatch 0 (293) |
| G1 chains via directory | 19 chains exact (owner, baseline, 2 variants, oracle-root, 8 generated, 6 derived) |
| G2 reader fuzz | 100000 synthetic (50000 `small`, 50000 `blocks`) and 25004 real-chain cases: exact 122208, host-refused 1085, inexact 1711, mismatch 0; catalogue counts 14626 (Unable to open), 1980 (Include file), 734 (Recursive include), 23160 (parsing errors), 29626 (no section headers) |
| G3 | getter 100000, glob 50000, pins 50000, save 20001 synthetic and 1000 real-chain pending-set sequences (against the real `cmd_SAVE_CONFIG`), vars 158: mismatch 0 |
| G4 | macro specs oracle-root 188+5, baseline 189+5, owner 189+5 (19 chains), tracker mismatches 0; touched options owner 410 of 586, baseline 410 of 587, oracle-root 368 of 484 (the readers of Tasks 11 and 15 touch about 70% of a chain's options; the rest is phase 2) |
| G5 | reader vectors through the pack: replayed 293, excluded 0; 18 chains via `PackBackend` exact |
| G6 | `unlisted=[]` for 19 chains |
| G7 | ASan+UBSan: `cfg_tests` 34115 passed, `cfg_diff gate` PASS, `fuzzcrash 600 7` 624810 cases, 0 crashes |
| G10 | `check_paths: ok (5 checks)` |

## Owner decisions still open

None of design section 18 is settled by phase 1; phase 1 followed the recommendations where it needed one and never asked: O1 (one USB reflash for a 16 MB image: needed from phase 3), O2 (extruder connector and hotend: the corpus uses both E0 and E1, so the owner's answer is still wanted), O3 (the section and option dispositions of design 11.2: every table row is `reviewed = false`, the policy gates default-deny), O4 (control-board and host temperature sensors: phase 4), O5 (10 backups kept: phase 3), O6 (`-seq000123` backup name without a clock: built as `SeqClock`), O7 (`SAVE=1` commands write the autosave block: phase 3), O8 (who regenerates the Configurator files: `ratos_pack.py` plus `generate.sh` on the laptop, as built), O9 (a `RatOS.cfg` that does not match its recorded hash: Warn, phase 3), O10 (no tree file overlay), O11 (committing the SKR 2 pin-name list: not done; `PinSpace` is built, the list is phase 2), O12 (CPython 3.12.3 recorded in every golden and manifest).

## Default run after Task 18

`host/tools/jogelab-test.sh --name cfg18` (job of stage 8 of `gate.sh`, `JOGELAB_NODE=jogewindows`): `100% tests passed, 0 tests failed out of 8`. `ph_tests` 13352 passed (the Task 1 baseline), `gcode_rt_tests` 8726 passed (8685 at the baseline; the later merges of `ratos-on-esp` added tests), `ratos_diff` and `gcode_rt_diff --synthetic` pass in ctest (the latter now reports 101 scenarios, 101 matches). `cfg_tests` has 34115 checks.

## Post-merge fixes A

- **AutoSave::set is all-or-nothing and bounded.** `set()` now goes through the new `ConfigStore::set_checked`, which checks the section, option and arena limits first and returns false with the store untouched (no empty new section, `overflow_` never set), so a failed `set()` leaves `plan()` byte-identical and later sets work. Replaced values are no longer orphaned for good: the store counts garbage and `set_checked` runs `freeze()` when it exceeds 64 KiB or when the value would not otherwise fit. Tests: `autosave_failed_set_changes_nothing`, `autosave_replace_same_option_100k_times_keeps_arena_bounded`.
- **SavePlan::plan bounds the merged text.** When the rstripped regular text plus the block is larger than `limits.max_file_bytes`, `plan()` returns `ph-limit-file` with the loader's own text (`[host] config file '<path>' is larger than N bytes`) instead of an `ok` plan the loader would refuse to read back. Test: `save_plan_refuses_merged_text_over_file_limit` (exactly N fits, N-1 is refused).
- **get_raw("") is NoSectionError.** `ConfigStore::get_raw` no longer treats an empty section name as `[DEFAULT]` (CPython 3.12.3 `RawConfigParser.get('', o)` raises NoSectionError, unless a section named "" was add_section'ed, which is then a real section); `has_option("")` is unchanged. The only non-test caller, `ConfigWrapper::get_wrapper`, already expected the throw. Tests: `store_get_raw_empty_section_is_no_section`, `wrapper_empty_section_get_is_no_section`.
- **build_snapshot refuses a failed load.** It returns nullptr when `!loaded.report.loaded()` (the only callers are tests). Test: `snapshot_refused_for_failed_load`.
- **GCC 15 build.** `host/cmake/cfg.cmake` adds `-Wno-error=free-nonheap-object` to the loader's own targets for GCC >= 15 (a known false positive on inlined `std::vector<std::string>` destructors, seen on macstudio); `-Werror` stays on everywhere else. Proof: a full default build and ctest on macstudio. The `JOGELAB_NODE=jogewindows` pin in gate.sh is no longer needed.

## Post-merge fixes B

**B1, bounded host diagnostics.** `ParserCore::read` lists at most 16 `ph-nonascii-name` and 16 `ph-limit-line` issues per buffer and closes with ONE summary `HostIssue` per code (`HostIssue::count` = how many it stands for, text "N more ... not listed"); the first issue is never moved or dropped. The include walker and the autosave part of `load_main_config` pass every issue through an `IssueGate`: the three `ph-limit-sections/options/text` codes stay once per load, every other code is listed at most 16 times per load and the rest are counted into one closing `[host] N further <code> issues are not listed` diag, so a 256 KiB file of `[é]` lines adds 17 diags instead of about 52,000 (five strings each). Proven by `limit_nonascii_names_issues_are_capped` and `limit_line_issues_are_capped` (one buffer: 16 listed + 1 summary, line of the first issue unchanged; exactly 16 offenders give no summary) and `limit_nonascii_issues_are_capped_per_load` (three files of 10 issues: 16 listed over the whole load, summary "14 further", first diag still line 1 of the main file). The gate classes did not move (see the run below).

**B2, peak heap of a large top file.** `load_main_config` no longer copies the top text: `Loaded::top_text` is gone (nothing in the tree read it; SAVE_CONFIG re-reads the file as Klipper does), `find_autosave_data_inplace(std::string&&)` cuts the read text in place (`regular` is the moved buffer, resized), and `build_fileconfig_with_includes_moved(..., std::string&&, ...)` moves it into the walker's top frame (the string_view overload still copies, for callers that keep their text). `strip_duplicates` now streams line by line into its result instead of building a vector of line copies, and `AutoSave::plan` releases its intermediate copies as soon as they are dead and moves the block-split text into the walker (one-line change in `save.cpp`). Budget for an invented top file of S bytes (`cfg_diff measure <any> big`, G8 line "G8 big top file"; 200 KB of synthetic `gcode_macro` sections plus an autosave block, never RatOS text, written to a temp dir and read through `DirBackend`): load peak <= 2.5 x S + 64 KiB, walker open text <= S, `SavePlan::plan` peak <= 4.0 x S + 64 KiB. Why: the text is held once, but the `DirBackend` read grows its string by doubling so the buffer can be up to 2 x S; the store arena adds about 0.45 x S here; the plan additionally holds the merged new text and the walker's copy of the block-split text. Measured at S = 206,199: load 1,014,368 -> 396,132 bytes (4.9 x -> 1.9 x S), plan 1,679,901 -> 751,766 (8.1 x -> 3.6 x S); both failed the new budget before the fix. The baseline did not get worse: load peak 424,713 -> 409,014 (budget 460,800, `max_open_text` 105,023 unchanged), and the new `SavePlan::plan` measurement on the baseline is 441,806 before and 419,129 after (asserted <= 460,800 in G8 and `cfg_diff measure`). `Loaded::top_text` was in the design record only; `docs/superpowers` still lists it.

## Post-merge fixes C

Group C of the whole-branch review: the test harness and the strictness of the gate. Branch `cfgfix-c`; the gate was run with `GATE_PREFIX=fxc`.

**C1, the host-refused class is bounded.** The comparison returns `HostRefused` at the first host-only error and compares nothing after it, and the gate used to require only `mismatch == 0`, so a loader that refused real chains with a spurious `ph-limit-*` would have passed. `cfg_diff gate` now requires, for G1 and G5 (the chains), `host_refused == 0` and `inexact == 0`; for the reader vectors exactly `host_refused == 2` and `inexact == 4` (G5 must reproduce the G1 counts); for the fuzz an allow-list of refusal codes (`ph-nonascii-name`, `ph-nul-in-path` and the eight `ph-limit-*` codes) and a ceiling on the refused share per kind set. Refusals are printed grouped by code on every line. Measured today: vectors 2 refused (`ph-limit-depth` 1, `ph-nonascii-name` 1); reader small+blocks 1037 of 100000 (`ph-nonascii-name` 766, `ph-limit-depth` 258, `ph-nul-in-path` 16), ceiling 11000 per million; reader chains 48 of 25004 (all `ph-nonascii-name`), ceiling 2100 per million (the brief assumed 0 for the chain files; the measured value is 48); getter, glob, pins and save 0, ceiling 0. Proof: `cfg_diff selftest` (the judging on made-up counts: a different count, a share one above the ceiling, a code outside the list, a cut-off code array) and `gate_negative.sh`, which adds one more refused vector to a copy of the reader vectors and requires G1 to FAIL with `host-refused=3`.

**C2, G4 compares the real classes.** `cfg_diff macros` now also compares `specs` (macros and delayed) and `errors` of `<name>.tracker.json`, which come from the real `GCodeMacro` and `DelayedGcode` classes, against the host's `macro_specs`; before, only the hand-extracted `macros_raw` and the tracker were compared. The `golden/macros` files are verified: `make_corpus.py --check` regenerates every `<name>.json` and `<name>.tracker.json` (venv python, as `--macros` does) and compares them byte for byte, and names files of chains that no longer exist. The first run of that check found all 19 `<name>.json` stale: they predated the `order` key that `macros_raw_dict` now writes (the C++ comparison ignores `order`); they were regenerated with `make_corpus.py --macros` and the tracker files were unchanged. Proof: `gate_negative.sh` makes `cfg_diff macros` reject a tracker file with a changed macro `gcode`, a changed `initial_duration` and an invented config error, and accept the unmodified one.

**C3, warning capture works.** `oracle_pins`, `oracle_wrapper`, `oracle_save`, `oracle_specs` and `oracle_vars` call `logging.disable(CRITICAL)` at import, so once `make_corpus.py` had imported one of them `oracle_reader._Capture` never received a record and every chain golden and every fuzz hash carried `warnings: []`. `load_real` now sets `logging.disable(NOTSET)` around the capture and restores the previous level. Proof: `oracle_reader.py --selftest` imports `oracle_pins` first and requires the "autosave state corrupted" warning for a stray `#*#` line (it failed before the change with `warnings: []`); gate stage 2 runs it. `make_corpus.py --goldens` (new, rewrites only the chain goldens, by rename) reproduced all 19 chain goldens byte for byte: the real chains have no corrupted block, so none changed. The committed unit vectors `vectors/unit/save.jsonl` (and its line in `unit.sha256`) were regenerated too: 12 save cases that read back a corrupted autosave block now carry the real warning in `reload.warnings` (the C++ comparison does not read that field). The fuzz files were regenerated after the fix (C4), so their hashes now include the warnings, and the gate passes against them: a host that dropped the warning would now fail the reader fuzz.

**C4, fuzz files carry a stamp.** `gate.sh` stage 3 writes `<file>.jsonl.stamp` beside each fuzz file: the SHA-256 of the generator arguments, `gen_fuzz.py`, `common.py`, every `oracle_*.py`, `host/tools/ratos_oracle/refs.sha256` and, for the chain kinds, `corpus.json` and `corpus.sha256`. A file is reused only when the stamp equals the current one; a missing or different stamp regenerates it (the old file and stamp are removed first, so a failed run leaves nothing to trust). `--force` still regenerates everything. All eight fuzz files were regenerated over the cluster after the C3 fix (jogelab-shard, 33 shards each) and the full `cfg_diff gate` passed on them with mismatch 0.

**C5, gate.sh robustness.** (a) `GATE_PREFIX` (default empty, so today's names) prefixes every cluster job and copy name: `cfg18`, `cfg18g`, `cfg18gate`, `cfgprobe`, `cfgasan`, `cfgcov`, and the copy path stage 7 reads. (b) Stage 8 fails when ctest reports any SKIPPED test (it counts them from the full ctest output; `ratos_diff` exits 77 when its goldens are missing and `100% tests passed` still prints) and checks the counts of `ph_tests`, `gcode_rt_tests`, `ratos_diff` and `gcode_rt_diff --synthetic` against the Task 1 baseline (13352, 8685, match 936, match 48; a missing line fails too, and the failed and mismatch counts must be 0). (c) `cluster_coverage.sh` keeps the exit status of the instrumented `cfg_tests` and `cfg_diff gate` and ends with `coverage tests: ok` or `coverage tests: FAIL ...` (exit 1); stage 6 requires the ok line. Stage 4 also requires `cfg_diff selftest` and `gate_negative.sh` to pass. `JOGELAB_NODE=jogewindows` is kept (group A removes the pin after the merge). Stages 6 and 8 were run with the new code: coverage 97.25% with `coverage tests: ok`; stage 8 with 0 skipped, `ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` match 936, `gcode_rt_diff --synthetic` match 106.

### Deferred

Deliberately not fixed in this group:

1. The host-side `inexact` flag can switch off the error-text comparison for a line whose Klipper text is pure ASCII after Python's non-printable escapes (`fuzz_apply.cpp:195`, `pyrules.cpp:141`). Only the texts of refusal-path errors are affected; the error class and the files read are still compared.
2. SAVE_CONFIG backups (`-seqNNNNNN`) are never pruned (`save.cpp:157`). On a 2 MB LittleFS partition this will eventually make every SAVE_CONFIG fail. Klipper itself never prunes. An owner decision for phase 3 (device storage): prune to the newest N, or refuse with a clear message.
3. `classify()` checks only a section's own options, not the ones it inherits from `[DEFAULT]`.
4. The library throws `ConfigError` and `PinError` and uses `std::stoll`, so the firmware build needs `-fexceptions` (the design already says so).
