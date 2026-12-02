# cfg_oracle: expected values from Klipper's own configuration code

Stdlib-only Python that imports Klipper's UNCHANGED `configfile.py` (later also `pins.py`, `board_pins.py`, `save_variables.py`)
from `host/test/ratos/ref/klippy/` (gitignored; `host/tools/ratos_oracle/fetch_refs.py` fetches it) after checking its SHA-256
against `host/tools/ratos_oracle/refs.sha256` (a mismatch stops with `configfile.py sha256 differs from refs.sha256`). Pin:
`Rat-OS/klipper` 2817b348e23c779b68ae5f27f2b9b9af8cfcf0da. Interpreter: CPython 3.12.3, always `python3 -I -X utf8 <script>`
(`-I` puts no script directory on the path, so each script inserts its own). Python jobs that may take more than a second run as
`nice prlimit --as=8589934592 -- <command>`. The cluster has no CPython 3.12, so the oracles run on the laptop and the C++ side
reads the files they write.

## Files

| File | What |
|---|---|
| `common.py` | `load_klipper`, `FakePrinter`, `VRoot`, `scratch_dir`, `canon`, `real_save`, `PYVER` |
| `oracle_reader.py` | `run_case`, `run_edit_case`, `--selftest` |
| `oracle_wrapper.py` | `run_case(case)` (real ConfigWrapper, check_unused, PrinterConfig.deprecate over one file), `file_text`, `to_json`/`from_json`, `--selftest`; used by `gen_unit_vectors.py --update wrapper` |
| `oracle_pins.py` | `run_pins_case`, `run_board_pins_case` (real `pins.py` and `extras/board_pins.py`), `chain_result`/`run_chain` (the mcu getter sequence of `mcu.py:550-600` transcribed, the getters real; then real board_pins), `--selftest`, `--chain <dir> [main]`; used by `gen_unit_vectors.py --update pins` and `--update board_pins` and by `make_corpus.py` |
| `gen_reader_vectors.py` | the hand-written reader vectors: `--update`, `--check`, `--catalogue`, `--interp-diff` |
| `fetch_tree.py` | fetch the pinned RatOS `configuration/` tree into `host/test/cfg/ref/tree/` and verify it against `ratos_tree.sha256` (`--update` writes the manifest) |
| `oracle_specs.py` | `run_case`, `run_chain`, `--selftest`, `--chain <dir> [main]`: the real `GCodeMacro` and `DelayedGcode` classes over the real configfile, in `sections()` order, printing `{specs, tracker, errors}`; needs jinja2, so it runs with `host/tools/ratos_oracle/.venv/bin/python -I -X utf8` (cluster: `tools/jogelab-py.sh`); `ast.literal_eval` is the identity and `is_traditional_gcode` is constant False (the literal and rename checks belong to `MacroStore::load_macro`); used by `gen_unit_vectors.py --update specs` and `make_corpus.py --macros` |
| `oracle_save.py` | `run_case(case)`, `--selftest`: the real `ConfigAutoSave` (`load_main_config`, `set`, `remove_section`, `cmd_SAVE_CONFIG`) over a scratch tree with `time.strftime` fixed to `-20260101_120000`; the result carries every file below `/v` afterwards, the pending status, whether a restart was requested and the real reader's result of the new main file; case fields `ops` and (optional) `after_load` (files rewritten or deleted between the load and SAVE_CONFIG); used by `gen_unit_vectors.py --update save` |
| `oracle_vars.py` | `run_case(case)`, `--selftest`: the real `SaveVariables` of `save_variables.py` (constructor = `loadVariables`, `cmd_SAVE_VARIABLE`) over a scratch file, and the real `configparser.BasicInterpolation`; ops `set`, `get` (interp), `read`, `save` (vars); used by `gen_unit_vectors.py --update interp` and `--update vars` |
| `export_chain_macros.py` | `<chain dir> <out json> [main]`: the macros_raw shape of a chain through `runtime_oracle.macros_raw_dict` (venv python); used by `make_corpus.py --macros` |
| `make_corpus.py` | the real-chain corpus (`--update`, `--check`, `--generate`, and `--pins` which rewrites only the `<name>.pins.json` goldens and runs on the cluster; `--macros`, `--macros-worker IN OUT` and `--macros-install OUT` for the `golden/macros/<name>.json` and `<name>.tracker.json` files, the worker being the piece `tools/jogelab-shard.sh` splits over the nodes): chains under `host/test/cfg/ref/chains/`, the real Klipper result of each under `host/test/cfg/golden/chains/`, `corpus.json`, `corpus.sha256` |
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

## Not compared (design 15.2 class X)

Log lines other than the two corruption warnings, Python exception class names, tracebacks, timing, resolved pin numbers, host module
load order, status of Absent objects, `..` across a mount, symlink and case rules of the file system. Class E1 (texts carrying the root
path, parsing-error line numbers, `repr` of non-ASCII before the printable table lands, ints beyond int64, the first of several errors)
is compared as the design says, in the C++ comparison tool of a later task.
