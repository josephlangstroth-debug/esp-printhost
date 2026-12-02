# cfg_oracle: expected values from Klipper's own configuration code

Stdlib-only Python that imports Klipper's UNCHANGED `configfile.py` (later also `pins.py`, `board_pins.py`, `save_variables.py`)
from `host/test/ratos/ref/klippy/` (gitignored; `host/tools/ratos_oracle/fetch_refs.py` fetches it) after checking its SHA-256
against `host/tools/ratos_oracle/refs.sha256` (a mismatch stops with `configfile.py sha256 differs from refs.sha256`). Pin:
`Rat-OS/klipper` 2817b348e23c779b68ae5f27f2b9b9af8cfcf0da. Interpreter: CPython 3.12.3, always `python3 -I -X utf8 <script>`
(`-I` puts no script directory on the path, so each script inserts its own). Python jobs that may take more than a second run as
`nice prlimit --as=8589934592 -- <command>`. The cluster has CPython 3.12.3 for every node's architecture (results identical byte for
byte to the laptop's, checked), so since Task 18 every Python job beyond a few seconds runs there: `tools/jogelab-py.sh` for one job,
`tools/jogelab-shard.sh` for a line-per-item batch spread over about 33 cores. The C++ side reads the files they write.

## Files

| File | What |
|---|---|
| `common.py` | `load_klipper`, `FakePrinter`, `VRoot`, `scratch_dir`, `canon`, `real_save`, `PYVER` |
| `oracle_reader.py` | `run_case`, `run_edit_case`, `--selftest`; `load_real` re-enables logging while it captures the warnings (the other oracle modules call `logging.disable(CRITICAL)` at import; the selftest imports `oracle_pins` first and still sees the corruption warning) |
| `oracle_wrapper.py` | `run_case(case)` (real ConfigWrapper, check_unused, PrinterConfig.deprecate over one file), `file_text`, `to_json`/`from_json`, `--selftest`; used by `gen_unit_vectors.py --update wrapper` |
| `oracle_pins.py` | `run_pins_case`, `run_board_pins_case` (real `pins.py` and `extras/board_pins.py`), `chain_result`/`run_chain` (the mcu getter sequence of `mcu.py:550-600` transcribed, the getters real; then real board_pins), `--selftest`, `--chain <dir> [main]`; used by `gen_unit_vectors.py --update pins` and `--update board_pins` and by `make_corpus.py` |
| `gen_reader_vectors.py` | the hand-written reader vectors: `--update`, `--check`, `--catalogue`, `--interp-diff` |
| `fetch_tree.py` | fetch the pinned RatOS `configuration/` tree into `host/test/cfg/ref/tree/` and verify it against `ratos_tree.sha256` (`--update` writes the manifest) |
| `oracle_specs.py` | `run_case`, `run_chain`, `--selftest`, `--chain <dir> [main]`: the real `GCodeMacro` and `DelayedGcode` classes over the real configfile, in `sections()` order, printing `{specs, tracker, errors}`; needs jinja2, so it runs with `host/tools/ratos_oracle/.venv/bin/python -I -X utf8` (cluster: `tools/jogelab-py.sh`); `ast.literal_eval` is the identity and `is_traditional_gcode` is constant False (the literal and rename checks belong to `MacroStore::load_macro`); used by `gen_unit_vectors.py --update specs` and `make_corpus.py --macros` |
| `oracle_save.py` | `run_case(case)`, `--selftest`: the real `ConfigAutoSave` (`load_main_config`, `set`, `remove_section`, `cmd_SAVE_CONFIG`) over a scratch tree with `time.strftime` fixed to `-20260101_120000`; the result carries every file below `/v` afterwards, the pending status, whether a restart was requested and the real reader's result of the new main file; case fields `ops` and (optional) `after_load` (files rewritten or deleted between the load and SAVE_CONFIG); used by `gen_unit_vectors.py --update save` |
| `oracle_vars.py` | `run_case(case)`, `--selftest`: the real `SaveVariables` of `save_variables.py` (constructor = `loadVariables`, `cmd_SAVE_VARIABLE`) over a scratch file, and the real `configparser.BasicInterpolation`; ops `set`, `get` (interp), `read`, `save` (vars); used by `gen_unit_vectors.py --update interp` and `--update vars` |
| `export_chain_macros.py` | `<chain dir> <out json> [main]`: the macros_raw shape of a chain through `runtime_oracle.macros_raw_dict` (venv python, a hand extraction); used by `make_corpus.py --macros`. `cfg_diff macros` compares the host against it AND against the real `GCodeMacro`/`DelayedGcode` specs and errors in `<name>.tracker.json` |
| `make_corpus.py` | the real-chain corpus (`--update`, `--check`, `--generate`, and `--pins` which rewrites only the `<name>.pins.json` goldens and runs on the cluster; `--macros`, `--macros-worker IN OUT` and `--goldens` which rewrites only the `<name>.json` chain goldens from the chains on disk (by rename; says per chain whether the file changed), `--check` which also regenerates every `golden/macros` file in the venv python and compares them byte for byte (`--check --no-macros` skips that), `--macros-install OUT` for the `golden/macros/<name>.json` and `<name>.tracker.json` files, the worker being the piece `tools/jogelab-shard.sh` splits over the nodes): chains under `host/test/cfg/ref/chains/`, the real Klipper result of each under `host/test/cfg/golden/chains/`, `corpus.json`, `corpus.sha256` |
| `gen_fuzz.py` | the fuzz generators of design 15.2 (4)-(8): `--kind reader|getter|glob|pins|save --seeds ... --count N --seed S --out F`, `--jobs IN OUT` (one JSON job per line; the piece `tools/jogelab-shard.sh` splits over the nodes), `--make-jobs`, `--slice` / `--check-slice` (the committed slices `vectors/fuzz-slice/<kind>.jsonl`, 300 cases per kind, synthetic seeds only), `--explain FILE ID` (the oracle's full result for one id), `--stats FILE`, `--selftest`; every case line carries the SHA-256 of the canonical JSON (sorted keys) of the oracle's result; used by `gate.sh` |
| `gate.sh` | the one-command gate, G1-G10: stages 1-8 (goldens and manifest, vector `--check`, sharded fuzz generation, cluster build and `cfg_diff gate`, sanitizers, coverage, path guard and CPython 3.13 diff, default ctest); `--dry-run`, `--force`, `--only N`; every CPU-heavy step runs on the cluster. `GATE_PREFIX` (environment, default empty) is put in front of every cluster job and copy name so two runs never collide. A fuzz file is reused only when `<file>.stamp` equals the SHA-256 of the generator arguments, `gen_fuzz.py`, `common.py`, `oracle_*.py`, `host/tools/ratos_oracle/refs.sha256` and (chain kinds) `corpus.json` and `corpus.sha256`; a file without a matching stamp is regenerated |
| `gate_negative.sh` | runs on a cluster node beside `cfg_diff`: a reader-vector set with one more host-refused case must fail G1, and a tracker file with a changed macro gcode, a changed `initial_duration` or an invented config error must fail `cfg_diff macros`; prints `gate negatives: ok (n checks)`; stage 4 requires it (with `cfg_diff selftest`, the judging of the host-refused class on made-up counts) |
| `cluster_coverage.sh` | runs on a node (`jogelab-test.sh --name cfgcov --run 'sh $HOSTSRC/tools/cfg_oracle/cluster_coverage.sh'`): coverage build in `../cov`, `cfg_tests` and `cfg_diff gate`, `gcov -n` per `src/cfg` object, total as `src/cfg lines executed: <p>% of <n>` |
| `check_paths.sh` | the licence and additivity guard (G10), five checks, prints `check_paths: ok (5 checks)` |
| `l2/run_l2.sh` | L2 spike: real `klippy.py` in batch mode over a chain, `printer.configfile.settings` as JSON (`l2/l2_node.sh`, `l2/l2_dump.py`) |

Scratch trees live under `/dev/shm` (RAM; the laptop's flash is an eMMC). Vectors: `host/test/cfg/vectors/reader/{parser,include,autosave}.jsonl`,
manifest `host/test/cfg/vectors.sha256` (first line `# python 3.12.3`, then SHA-256 and path of each file). All names in them are invented
(`alpha`, `beta_opt`, `gamma/*.cfg`); no RatOS text is committed.

## Case format (JSON lines)

`{"id": str, "files": {"/v/x.cfg": "text" | {"hex": "..."}}, "main": "/v/printer.cfg", "expect": <result>}`

- Files live under the virtual root `/v`; the oracle writes them to a scratch directory and maps that path back to `/v` in every text
  it reports (error texts, `files`, warnings). A key ending in `/` is an empty directory. `{"hex"}` is for bytes that are not UTF-8.
- In UTF-8 file TEXT the literal `/v/` is replaced by the scratch path when written, so an absolute include `[include /v/a.cfg]` works for
  Klipper as it will for the host's mount; vectors use `/v/` in file text only for that purpose.
- Texts keep `\r`, `\0` and every control character through JSON escapes. Klipper reads files in text mode, so a lone `\r` and `\r\n`
  become `\n` before its own `replace` (this is part of the expected value, not a normalisation of ours).

## Result fields (fixed order)

`ok`; `error` (null or `{"class", "text"}`; the class is the Python class name, not compared); `files` (virtual paths in the order
`read_config_file` was entered, failed opens included); `sections` and `defaults` (the merged regular parser as `load_main_config`
returns it, which already has the autosave block appended; `DEFAULT` is not among the sections; read from the parser's own
`_sections` / `_defaults` so the options of a section do not include inherited defaults); `autosave` (`found` = `_find_autosave_data`
returned a non-empty block, plus the sections and defaults of the autosave-only parser); `warnings` (WARNING-level log records, i.e.
the two corruption strings, in order); `raw_config` (`[[section, [[k, v], ...]]]` from `PrinterConfig._build_status_config`, options in
`options()` order, so defaults come last). On `ok=false` the lists are empty and `autosave.found` is false.

The reader is driven through `ConfigAutoSave(printer).load_main_config()`. Two class attributes are wrapped for recording only
(`ConfigFileReader.read_config_file` for the file order, `ConfigAutoSave._find_autosave_data` for `found`); the wrappers call the
originals and return their results unchanged.

## Canonical JSON

`common.canon`: `json.dumps(obj, ensure_ascii=True, separators=(',', ':'))`, field order as inserted. Compared as parsed JSON; hashed
(SHA-256 of the canonical bytes) only for fuzz.

## Modes of `gen_reader_vectors.py`

- `--update` writes the three files and the manifest (refuses another Python than 3.12.3).
- `--check` regenerates in memory and compares with the disk bytes and the manifest; on another interpreter it fails with
  `python <found> != <manifest>`.
- `--catalogue` prints how often each reader-level error text occurs in the expected values (floor 3 each) and how many parsing
  errors carry two or more bad lines.
- `--interp-diff` regenerates under the running interpreter and prints the ids whose result differs from the disk vectors (exit 0):
  design G2's check against a second CPython.

## Not compared (design 15.2 class X) and deviations (class E1)

Not compared at all (X): log lines other than the two corruption warnings, Python exception class names (a reader case compares the class
the host derives from its diagnostic code, which is stronger than the plan; the fuzz compares it too), tracebacks, timing, resolved pin
numbers, host module load order, status of Absent objects, `..` across a mount, symlink and case rules of the file system. Also not compared
with Klipper and listed by the gate by name:

- **`check_unused`, the access tracker and `settings` are proven by unit vectors only**, and on the real chains only for the options the Task 11
  (`mcu`, `board_pins`) and Task 15 (`gcode_macro`, `delayed_gcode`) readers touch: gate line `G4 touched options` prints the share (for example
  `owner <k> of <n>`). The option names of the other 35 section kinds are not checked against Klipper until phase 2, so the gate can pass
  while the host would wrongly accept or reject one of them.
- The Jinja template compile of a macro, and the literal and rename-of-different-types checks of `MacroStore::load_macro` (the oracle makes
  `ast.literal_eval` the identity and `is_traditional_gcode` constant False).
- The failure text `Unable to write config file during SAVE_CONFIG`: the test kit derives it from a nonzero result of `AutoSave::apply`; `SavePlan`
  covers `cmd_SAVE_CONFIG` only up to the write. `apply` follows design D10 (the main file is only ever replaced by one atomic rename), not
  Klipper's order of renames, and an existing backup of the same stamp is replaced.
- Fuzz of the `save_variables` path: its 229 unit vectors are the whole comparison (gate line `G3 vars`).

Deviations (E1), each counted and printed:

- Non-ASCII section and option names: Python lower-cases with Unicode rules, the host with ASCII rules, so the reader refuses them
  (`ph-nonascii-name`, counted as `host-refused`). `AutoSave::set` refuses them too (-3), `variables_read` flags them.
- Limits (design 13): a case Klipper accepts that exceeds a host limit (include depth over 16, files over 256, a file over 256 KB, ...) is
  `host-refused`. The 17-deep include chain of the vectors is one.
- `py_num` deviations: `int()` and `float()` accept ASCII digits and ASCII white space only (no non-ASCII digits, `\x1c`-`\x1f` are not
  stripped) and integers beyond int64 are refused. The getter fuzz draws its inputs so that these classes do not occur.
- V1: `ast.literal_eval` in `save_variables` is `py_literal_eval`; sets, bytes, complex numbers, tuple dictionary keys, ints beyond int64
  and deep nesting are rejected where Python accepts them, and the host cannot tell `ValueError` from `SyntaxError` (Python shuts the printer
  down on the latter, P5). `SaveVarCode::LiteralRejected` covers both; phase 3 must turn every one into a command error.
- A NUL byte in an include path: Python raises `ValueError("embedded null byte")` for a magic pattern (from `scandir`) and says "does not exist" for
  a plain name; no real path holds a NUL. The host refuses both with the host-only error `ph-nul-in-path` (counted as `host-refused`) and goes on.
- A host refusal that comes first in the report (a limit, a NUL path) may have replaced a Klipper error at that very point, so the cases after it
  are not compared further (`host_first` in the result); a Klipper-class error that comes BEFORE any host refusal is compared as usual.
- An error text that contains a non-ASCII repr (`inexact`): both sides must fail with the same class after the same files; the text itself is
  not compared until the printable table of `repr` lands.
- When several errors exist Klipper reports one: the host's first Klipper-class error must equal it; later host errors are not compared. After
  an error Klipper stops reading; the host collects, so the files Klipper read before the error must be a prefix of the host's list.
- Canonical JSON for fuzz hashes sorts object keys on both sides (the test kit builds `nlohmann::json`, whose objects are sorted); arrays keep
  their order. The plan's `ordered_json` with the oracle's insertion order was not needed for the comparison.
- Fuzz inputs the generators leave out on purpose, each because the oracle's answer depends on the scratch directory or on something that is not a
  loader input: glob patterns that leave `/v` by `..` (they read the scratch directory's parent, which holds other jobs' files); `claim` pin names
  that contain a space (`claim` is a one-name convenience; `update_command`, which is compared, reads up to the space); `/v/` in the edited text of
  a real-chain mutation.
- The edited text of a fuzz case may contain the literal `/v/` only in include lines of synthetic seeds (Klipper reads the scratch path
  there); constructs for real-chain mutations contain none.

## Fuzz kinds and how to read the output

`gen_fuzz.py` kinds: `reader` (mutations of `fuzz-seeds/small.cfg`, `blocks.cfg` and every real chain; the support tree `fuzz-seeds/support.json`
holds the include targets, the invented names `alpha`, `beta`, `inc/glob/g1.cfg`, ...), `getter` (random getter calls over random section
texts, against `oracle_wrapper`), `glob` (random trees and patterns against CPython's `glob` on a scratch directory), `pins` (random alias
lists and descriptions against `oracle_pins`), `save` (random `set` / `remove_section` sequences against `oracle_save`, and 1000 sequences
over real chains against the real `cmd_SAVE_CONFIG`). The seeds are valid configurations; the erroring constructs (mutual and self includes,
missing files, bad headers, a corrupted autosave header) are in the generator's construct list and the support tree.

`cfg_diff gate` prints one line per gate item, ending `[ok]` or `[FAIL: <criterion>]`; `gate.sh` adds G7 (which sanitizer ran), G9
(coverage), G10 (path guard) and the interpreter line, and ends `GATE G1-G10: PASS` only when every line is ok. The class counts mean:
`exact` (equal to Klipper's result), `host-refused` (Klipper accepts, the host refuses on purpose, see E1), `inexact` (both fail alike, the
text has a non-ASCII repr), `mismatch` (anything else; must be 0). A mismatch line names the case id; `gen_fuzz.py --explain <file> <id>`
re-runs the oracle for it and prints the full result to diff against the host.
