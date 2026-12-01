# Configuration loader ("ph_cfg") for Skipper Flipper: merged design

Status: design, 2026-11-26, branch `config-loader`. Nothing here was compiled, flashed or run on the board.
Merged by the lead engineer from three independent designs (called **F** = fidelity, **C** = chip, **U** = use in the
existing program). Every Klipper claim below was checked against the pinned source; "Checked" lists what I opened.
RatOS material is referred to by name, count and file:line only. No RatOS configuration or macro text is in this
document, and none may be committed (see section 14).

Pins used: Rat-OS/klipper `2817b348e23c779b68ae5f27f2b9b9af8cfcf0da` (local copies in
`host/test/ratos/ref/klippy/`, plus `pins.py`, `extras/board_pins.py`, `mcu.py`, `stepper.py`, `klippy.py` fetched
read-only at the pin into a scratch directory); RatOS-configurator `9a820c035a4f112a5c78087ab343b5523be62831`
(`configuration/klippy/fastconfig.py` fetched at the pin, 79 lines). Parity target for Python behaviour: CPython 3.12.3
(the interpreter on the laptop). The owner's printer does not run Python; which CPython RatOS would use is irrelevant
to the target, but 3.13 changed `configparser`, so the version is recorded in every golden (section 16, U1).

## 1. The problem and the gate, in plain words

Today the host reads one flat text of at most 64 KB. It cuts comments by a rule that differs from Klipper's, stops
reading at the first `#*#` line (so saved calibration is ignored), refuses `[include]`, lower-cases section names, accepts
unknown sections and several options silently, and can only check pins after a board answers.
The real RatOS configuration for this printer is 23 files and 269,435 bytes (measured today with the real
`configfile.py` on the Configurator baseline: 236 sections, 587 options, 37 section kinds, 189 `gcode_macro`, 5
`delayed_gcode`; merged value text 192,671 bytes of which 184,679 are `gcode` bodies; longest source line 486 bytes;
largest file 60,034 bytes; chain depth 4 files). Its pins are all `[board_pins]` aliases, its calibration lives in the
autosave block, and its macros read the configuration back through `printer.fastconfig`.

The loader must therefore: (1) read that tree unchanged with exactly the result of Klipper's `configfile.py`; (2) report
every problem instead of dropping it, including everything Klipper would accept but this host cannot honour; (3) work on
an ESP32-S3 with a few hundred KB of PSRAM and almost no internal RAM; (4) validate as much as possible before a board is
connected; (5) feed the macro runtime, the board plan, the status trees and SAVE_CONFIG.

**The gate of the first phase** (full list in section 15.3) in one sentence: on the cluster, a PC library `ph_cfg`
produces, for the reference chain, the Configurator outputs for at least nine hardware choices and 200,000 mutated
configurations, the same merged configuration, file read order, getter results, autosave handling, SAVE_CONFIG bytes,
pin results and error texts as Klipper's own Python run on the same input, except at stated, listed points.

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** P3: the gate counts are those of G2 (125,000 mutated configurations: 100,000 synthetic-seed and 25,000 real-chain-seed), not 200,000.

## 2. Facts checked, and what I corrected

Checked by me against the files named. Where designs disagreed the winner is the one stated.

| # | Claim (who) | Verdict | Evidence |
|---|---|---|---|
| 1 | A lone `\r` stays in the data and is not a line break (U) | **Wrong.** `open(filename,'r')` uses universal newlines, so `\r` and `\r\n` both become `\n`. F and C were right. Tested: a file with only `\r` line ends loads as separate lines | configfile.py:148-157; test on 3.12.3 |
| 2 | Whitespace set of `str.strip` has 25 code points (F) | **Wrong, 29**: U+0009-000D, U+001C-001F, U+0020, U+0085, U+00A0, U+1680, U+2000-200A, U+2028, U+2029, U+202F, U+205F, U+3000. C was right | enumerated with `str.isspace` over all code points on 3.12.3 |
| 3 | Real chain is "about 254 KB" (task text, U) | **269,435 bytes in 23 files.** 253,679 bytes is the 30-file reference set (gap map), which is a different set | measured with `configfile.py` over the baseline output plus the pinned tree |
| 4 | `macros.cfg` globs 11 files (task text) | **13** files (the task's own list names 13) | include chain check in the task text; chain test: 23 files read |
| 5 | Merged value bytes 192,683 (C) vs 192,671 (U) | **192,671**; gcode 184,679 | measured today |
| 6 | Section kinds: 34 (C) / 36 (U) | **37 kinds incl. `gcode_macro` and `delayed_gcode`, so 35 other kinds** | measured today; list in section 11.2 |
| 7 | Flattened merged text cannot round-trip (U) | **Not shown.** `build_config_string` then re-parse gave identical options, values and order for all 587 options of the baseline. The reasons to reject flattening stand on size (above the 64 KB cap), lost file:line, doubled memory and a second access map, not on lossiness | configfile.py:158-161; round-trip run today |
| 8 | `_find_autosave_data` returns `""` when there is no header (F, U implied) | **Corrected.** No header and no corruption returns `(data, "\n\n")`, a truthy two-newline string; only the two corrupt cases return `(data, "")` | configfile.py:254-276; run today |
| 9 | Autosave header starts with a newline (F, U) | Confirmed: the literal is `"\n#*# <---...SAVE_CONFIG...--->\n#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n"`, so a header on line 1 is not found | configfile.py:239-243 |
| 10 | Indented `[include x]`, `[include]`, `[include<TAB>x]` are not includes (all three) | Confirmed by running: they become sections named `include x`, `include`, `include<TAB>x`, rejected later as not valid sections. `[include  x ]` (two spaces) is an include | configfile.py:217-224; run today |
| 11 | `[a] junk` has header `a`, `[b] c]` has header `b] c` (F, C, U) | Confirmed by running | SECTCRE greedy, no end anchor |
| 12 | Option or continuation line right after `[include ...]` and before a new header raises `File contains no section headers`, line number relative to the buffer (C, F) | Confirmed: text `File contains no section headers.\nfile: '<including file>', line: 1\n'<line>\n'` | configfile.py:210-228; run today |
| 13 | `;` is cut only at column 0 or after whitespace in the reader, but anywhere in `_strip_duplicates` (F, U) | Confirmed. Run: `x: 1;2` keeps `1;2`, `y: 1 ;2` gives `1`. `_strip_duplicates` uses `[#;].*$` | configfile.py:277; run today |
| 14 | A tab-indented `#` comment inside a value becomes a blank line in the value; a tab-indented `;` line vanishes (F) | Confirmed: `g:` then tab-`#` line, then text gave a value starting `\n\n` | run today |
| 15 | `%` in a `SAVE_VARIABLE` value makes `ConfigParser.set` raise `ValueError`, outside the `try`, so Klipper shuts down (C only) | Confirmed: `ValueError: invalid interpolation syntax` raised by `set`; `cmd_SAVE_VARIABLE` has no try around `set`; a non-`gcode.error` exception goes to "Internal error on command" and `invoke_shutdown`. F left this open; C is right | save_variables.py:37-50; gcode.py:218-223; run today |
| 16 | Default idle gcode includes `TURN_OFF_HEATERS` (F, U) | Confirmed, but only inside `{% if 'heaters' in printer %}`, then `M84`; timeout `getfloat('timeout', 600., above=0.)` | idle_timeout.py:10-14, :25 |
| 17 | Alias resolution happens on command text at config send, `parse_pin`/`lookup_pin` never resolve (U) | Confirmed. Sharing key is `chip:pin` as written | pins.py:41-53, :96-113; mcu.py:682-687 |
| 18 | `update_command` checks `pin %s is an alias for %s` (validate_aliases) (F) | Confirmed; `register_chip` creates `PinResolver()` with validation on | pins.py:17, :131 |
| 19 | `RESERVE_PINS_*` constants reserve pins at connect; unknown pin name raises a config error | Confirmed at mcu.py:803 and :714 (`Pin '%s' is not a valid pin name on mcu '%s'`). F and U gave approximate lines | mcu.py:803, :712-716 |
| 20 | `baud` is not read for serial paths starting `/dev/rpmsg_` or `/tmp/klipper_host_` (F) | Confirmed, so `[mcu rpi]` never reads `baud`; `[mcu X]` name is `name[4:]` | mcu.py:556, :570-571 |
| 21 | `board_pins.py`: `aliases` is read with a required default; `getlists(seps=('=',','),count=2)` (all) | Confirmed. `mcu` is `getlist('mcu', ('mcu',))` | board_pins.py:7-21 |
| 22 | `fastconfig` snapshots `configfile.get_status` at `klippy:connect`, removes the two `save_config_pending*` keys, returns itself from `get_status`, `__deepcopy__`, `__copy__`; is a `Mapping` with no mutators; `get_status` before init raises `RuntimeError` | Confirmed | RatOS configuration/klippy/fastconfig.py:25-50 (pin 9a820c03) |
| 23 | `config_set_option` appends a missing section after any `#*#` block, which makes Klipper discard the block (U) | Confirmed: the scan loop breaks at the marker with `start` still -1, then appends at the end of the text. Latent today because no printer.cfg with a block is accepted | config_ini.cpp:187-214; configfile.py:268-273 |
| 24 | `boardcfg.cpp` `parse_pin` accepts modifiers in any order and checks the dictionary at once; duplicates by `pin_owner` on the board name (U, F) | Confirmed | boardcfg.cpp:119-153 |
| 25 | `known_unused` silently accepts `shutdown_speed` and others (U) | Confirmed | boardcfg.cpp:886-904 (`shutdown_speed` at :897) |
| 26 | LittleFS is in ESP-IDF 5.4 core (F wrote "to verify"); subtype `0x83` (F) vs custom `0x42` (C) | **Not in core**: IDF v5.4.1's own LittleFS example depends on component `joltwallet/littlefs ~1.14.8` via the component manager; core has only `fatfs` and `spiffs`. The subtype **`0x83` exists** (`ESP_PARTITION_SUBTYPE_DATA_LITTLEFS`). The project builds with `IDF_COMPONENT_MANAGER=0`, so it must be vendored. Use 0x83 | /shared/home/hpc/ratos-esp/idf/esp-idf-v5.4.1: examples/storage/littlefs/main/idf_component.yml, components/esp_partition/include/esp_partition.h:108, components/partition_table/gen_esp32part.py:83; firmware/esp32s3/build.sh:13 |
| 27 | Existing flash layout (all) | Confirmed: first 8 MB used, `gcode` at 0x620000 size 0x1c0000 subtype 0x40, `CONFIG_ESPTOOLPY_FLASHSIZE_8MB`; `printer.cfg` is two copies at the end of the gcode partition, 4-64 KB (`SKIPPER_CFG_KB`) | tiers/partitions_skipper.csv; tiers/skipper.defaults; Kconfig.projbuild:56-58; storage.c:35-66 |
| 28 | `GCodeMacro` getter order: name check, `gcode`, `rename_existing` (default None), `description` (default "G-Code macro"), then `variable_*` literals | Confirmed. Also a K-class error the designs missed: `G-Code macro rename of different types` (needs `is_traditional_gcode`); and `variable_*` literal errors `Option '%s' in section '%s' is not a valid literal: %s`. Class is `GCodeMacro.__init__` at :130-168 (not 127-160) | gcode_macro.py:130-168, :145-148, :160-168; delayed_gcode.py:17 |
| 29 | Calibration saves land in the top file only for this chain | Confirmed for the baseline: `[extruder]` and `[heater_bed]` `pid_*` and `[probe] z_offset` are all in generated printer.cfg (top file), none in RatOS.cfg or the tree, so the include-conflict rule would not block PID_CALIBRATE or PROBE_CALIBRATE | grep of generated files today |
| 30 | `contexts.py build_settings` types non-macro options "int, then float, then string" | Confirmed; this is an approximation, not Klipper's `settings` (which records the getter's typed result and defaults). The loader must not copy it | host/tools/ratos_oracle/contexts.py:139-160 |

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** Row 15: Line detail and one correction of scope (P5). The handler dispatch is `gcode.py:213-223` (`except self.error` at :213, bare `except` with `invoke_shutdown` at :217-223). `save_variables.py:42` catches only `ValueError` around `ast.literal_eval`, so a `SyntaxError` value (for example `1 +`) is also an internal error and a shutdown (run today on 3.12.3: `1 +` gives SyntaxError, `foo` gives ValueError). `loadVariables` (:23-34) wraps everything in a bare `except`, so every read failure becomes `Unable to parse existing variable file`.

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** Row 10: Refinement: an indented `[include x]` right after an option line is a continuation of that value (the value became `1` newline `[include x]`); it becomes a section named `include x` only when it follows a section header or an empty value (configfile.py:217 matches `SECTCRE` on the unstripped line, configparser.py:1044 on the stripped one). Run today: `[a]`, `  [include x]`, `k: 1` gives sections `a` and `include x`.

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** Row 7: Re-measured: `build_config_string` of the baseline is 215,923 bytes (above the 64 KB cap), and re-parsing it gives the same 587 (section, option, value) triples in the same order. Confirmed.

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** Row 28: Confirmed on re-read: `GCodeMacro.__init__` (gcode_macro.py:130-168) first raises `Name of section '%s' contains illegal whitespace` when the name has more than two words (:131-134), then reads `gcode` (:139), `rename_existing` (:141), `description` (:142), then the `variable_*` literals (:160-168).

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** Row 2: Confirmed: exactly the 29 code points listed, and `str.isspace` and `not str.strip()` agree on all 1,114,112 code points (run today on 3.12.3).

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** Row 1: Confirmed: a file `[a]` CR `x: 1` CR `y: 2` CR loads as section `a` with `x` = `1` and `y` = `2`.

Not re-checked by me (taken from the Configurator engineer's report, which another engineer verified): the 23-file read
order, the Configurator choices, the "traps" list (each of which I re-derived above where it matters).
Open at the end of this document: section 16.

## 3. Scores of the three designs (1 to 10)

| Design | Fidelity to Klipper | Fit with existing host | Cost and safety on ESP32-S3 | Testability | Size of first useful step |
|---|---|---|---|---|---|
| **F** fidelity | 9: most complete rule list (`_strip_duplicates`, Unicode, pins, SAVE_CONFIG); one wrong number (25 vs 29) | 7: right decision on boardcfg, but light on today's code (no list of what breaks) | 7: good arena and limits; no guard against flash writes stalling the printer link | 8: strong gate numbers, but L2 (real klippy) left vague | 6: phase 1 is very large and defers every module schema |
| **C** chip | 8: measured the real chain and quirks; mixed some Klipper rules into the chip section | 6: adapter named, but few consumer details | 9: only design that thought about cache stalls during flash writes, wear, vendoring, boot recovery, tree/generated-file agreement | 7: oracles listed, L2 not in the gate | 7: clear phase table, but pack format, builder and everything else all in phase 1 |
| **U** use | 7: otherwise exact but lone `\r` is wrong and the "lossy flatten" claim does not hold | 10: 17-row table of what breaks, found the `config_set_option` bug, characterisation golden of the old plan, steps that leave the program working | 6: flash plan is the weakest (2 MB slots, no write gating) | 10: tiers T1-T3, L0-L2, S0-S8 steps each with a named Klipper comparison | 8: smallest steps, each shippable |

## 4. Decisions, each with the rejected alternative

| # | Decision | Rejected |
|---|---|---|
| D1 | The reader is a stage-by-stage C++ port of `ConfigFileReader` plus CPython's `RawConfigParser._read` (first-`#` cut, buffer flush at each include, per-buffer parser state and line numbers, `[DEFAULT]`, universal newlines) | A tolerant INI parser "with similar rules", or extending `config_ini.cpp` (its comment rule, section-name folding, `#*#` stop and blank-line dropping are all divergences) |
| D2 | `boardcfg.cpp` reads **through the loader** (tracked config tree and section facade), not flattened text | Flattened text: 254+ KB against a 64 KB cap, a second parse and a second copy, `line_of` points into text nobody wrote, two access maps; plus the unknown-option check needs one tracked tree. (Not rejected for lossiness: see fact 7) |
| D3 | Reader, store, Vfs, autosave and save code are exception-free (result codes). The `ConfigWrapper` getters throw `ConfigError` whose `what()` is Python's `str(e)`, so module ports read like Klipper; a per-section `ModuleRunner` catches and records, giving collect-all. Firmware exceptions are already planned on by the macro runtime ("Out of this plan", exceptions and RTTI on) | Throwing everywhere (reader cannot be fuzzed cheaply, stack unwinding in the core) and result-codes everywhere (module ports stop looking like Klipper, which is where bugs hide) |
| D4 | Errors are **collected**; the first K-class error in Klipper's phase order is flagged `klipper_first` and its text equals Klipper's. A configuration with any Error is never used, not even partly | Stop at the first error (loses "report every problem") |
| D5 | Validity of options and the `settings` tree come from what Klipper's modules read: implemented C++ modules read through the same `ConfigWrapper` (access map = truth); unimplemented-but-known sections replay a generated **schema** of reads (`when` predicates for conditional reads) and are marked `approx`; everything is gated against real klippy where it runs (L2) | Instrumenting only the C++ modules (a missed read silently changes `settings` and "is defined" tests); the oracle's "int/float/string guess" |
| D6 | **Default-deny** table of section kinds and options the host does not honour: Block unless listed Warn; override list lives outside the config text and is always reported | Accept silently with a note (today, boardcfg.cpp:1039-1049) |
| D7 | Section names are kept as written and case-sensitive; option names lower-cased with ASCII `lower()`; **non-ASCII in a section or option name is an explicit Error `ph-nonascii-name`** in phase 1. Whitespace for `strip` is the exact 29-code-point set. Generated CPython tables for full Unicode `lower()` and `repr` are an optional later step | Partial Unicode lower-casing that looks exact and is not |
| D8 | Read-only RatOS tree = packed image in two A/B partitions (header written last, sequence number, per-file CRC32, SHA-256 at update); writable files = LittleFS (vendored `joltwallet/littlefs`, subtype 0x83) | FAT with wear levelling (not power-fail safe); SPIFFS; writing the tree file by file into any file system (a cut leaves a mixture of two pins that never existed); extending the gcode-partition config slot (4-64 KB, one file) |
| D9 | Virtual config root is `/home/pi/printer_data/config` (the Configurator's baked absolute paths resolve unchanged); `<root>/RatOS` is the pack, everything else under `<root>` is the writable file system | Rewriting paths in the text |
| D10 | SAVE_CONFIG follows Klipper byte for byte except the swap: copy to backup, write temp, fsync, one atomic rename over the main file (Klipper's two renames leave a moment with no main file, configfile.py:401-402); backup suffix from the clock or a sequence number; backups pruned and reported | Klipper's literal rename pair; never deleting backups |
| D11 | "Unchanged" = the text is never edited, filtered or conditionally included; what the ESP cannot honour is an entry in a host-owned bindings file and the report, never a dropped line | Stripping `[mcu rpi]` or rewriting `serial` |
| D12 | Status trees are one immutable shared snapshot (lazy native values over the store, phase 2); `fastconfig` returns the same value every render; `configfile` shares `config` and `settings` and adds the two live save keys. Host-only diagnostics go to a separate object `printer.skipper_config`, never into `configfile.warnings` (whose entry shapes are Klipper's) | Eager `jinja::value` trees per render; extra warning types |
| D13 | Flash writes go through a `FlashGate` that waits until the toolhead queue is idle; evidence it is enough: in the reference tree `SAVE_VARIABLE` is called only from filament load/unload and util macros | Writing at any time (flash writes stall the cache for both cores) |
| D14 | Phase 1 is PC-only, additive, and ends with the oracle gate; the L2 real-klippy oracle gets a time-boxed feasibility spike inside phase 1, and becomes the phase-2 gate for `settings` | Claiming `settings` parity from L0/L1 alone |
| D15 | Parity target CPython 3.12.3; the version is stored in every golden; a case where 3.11 and 3.12 disagree is listed and excluded | Pretending to match every Python |
| D16 | Existing `build_board_plan(text)`, `ph::Config::parse` and `config_set_option` stay as thin wrappers until the callers move (27 test sites and the web editor use them) | Deleting them at once |

## 5. Architecture

Namespace `ph::cfg`; headers `host/include/ph/cfg/`, sources `host/src/cfg/`. Targets (CMake additions only, one `include()` line
in `host/CMakeLists.txt`, which other engineers are editing):

- `ph_cfg`: pure C++17, no kjinja, no exceptions in the core. Files: `pyrules`, `vfs`, `pack`, `reader`, `store`,
  `wrapper`, `autosave`, `validate`, `pins`, `policy`, `report`, `savevars`, `limits`.
- `ph_cfg_gcrt`: links `ph_gcode_rt`; `specs` (MacroSpec/DelayedSpec) now, status views in phase 2.
- `ph_cfg_tools`: `cfg_dump` (canonical JSON of what the loader produced), `cfg_wrap` (replays getter vectors),
  `cfg_pins`, `cfg_save`, `cfg_vars`, `plan_dump` (characterisation of today's board plan).
- `ph_cfg_tests`.

> **Amended 2026-11-26 (config-loader-phase1 plan):** Target names as built: `ph_cfg`, `ph_cfg_gcrt`, test program `cfg_tests`, tools `cfg_diff` and `plan_dump` (the pattern of `gcode_rt_tests`); glob and fnmatch live in `glob.{h,cpp}`, not in `pyrules`; `savevars` lives in `ph_cfg_gcrt` because `py_literal_eval` and `kj_repr` use the engine's value type and `ph_cfg` stays free of kjinja.

### 5.1 File system seam

```cpp
namespace ph::cfg {
enum class NodeKind { None, File, Dir };
class FileSource {                       // read side
 public:
  virtual ~FileSource() = default;
  virtual NodeKind stat(std::string_view vpath) const = 0;
  virtual bool list(std::string_view vdir, std::vector<std::string>& names) const = 0;   // names only
  virtual int  read(std::string_view vpath, std::string& out, size_t max) = 0;           // 0 ok, else FsErr; never partial
};
class FileSink {                         // write side, atomic by contract
 public:
  virtual ~FileSink() = default;
  virtual int write_replace(std::string_view vpath, std::string_view data) = 0;  // old or new complete content, never neither; durable on return
  virtual int copy(std::string_view from, std::string_view to) = 0;
  virtual int rename(std::string_view from, std::string_view to) = 0;            // atomic, replaces
  virtual int remove(std::string_view vpath) = 0;
};
class Vfs : public FileSource {          // mount table, longest prefix wins
 public:
  void mount(std::string_view prefix, FileSource*, FileSink* = nullptr);
};
}
```
Backends: `DirBackend` (PC directory, virtual root as a parameter), `MemBackend` (fuzzer), `PackBackend` (RPK1 image over a
`ReadFn(off, buf, len)`: a memory block or file on the PC, `esp_partition_read` on the chip, same code), later
`LfsBackend`. Paths are virtual absolute POSIX strings; `..` is resolved lexically, as `os.path.abspath` does for the
recursion test (configfile.py:203). A `..` that would leave its mount is a host Error `ph-vfs-escape`. Absolute include specs

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** P6: Klipper hands the UNNORMALISED joined string to `glob.glob` and `os.path.lexists` (configfile.py:191-192; glob.py:62-72, :111-118), so the kernel decides: `<dir>/nodir/../x.cfg` does not exist while `<dir>/sub/../x.cfg` does (run today: `[]` and a hit). `abspath` (posixpath.py:413-422) is used only for the recursion test (configfile.py:203). The `Vfs` therefore resolves `..` physically (the directory being left must exist as a directory), there is no `ph-vfs-escape`, and the include error text prints the unnormalised joined string.

discard the directory (as `os.path.join` does).

### 5.2 Store, origin, diagnostics

```cpp
struct Span   { uint32_t off = 0, len = 0; };               // into the arena
struct Origin { uint16_t file; uint32_t line; };            // true file and line (diagnostics only)
struct OptionRec  { Span name; Span value; Origin origin; };
struct SectionRec { Span name; std::vector<OptionRec> opts; Origin origin; };   // name as written

class ConfigStore {                                         // = RawConfigParser state after all read_file calls
 public:
  std::span<const SectionRec> sections() const;             // first-appearance order (dict order)
  const SectionRec* find(std::string_view section) const;   // case-sensitive
  bool has_option(std::string_view sec, std::string_view opt) const;   // lower-cases opt; consults [DEFAULT]; false for a missing section
  std::optional<std::string_view> get_raw(std::string_view sec, std::string_view opt) const;
  void options(std::string_view sec, std::vector<std::string_view>& out) const;  // own, then DEFAULT's not already present
  const std::vector<std::string>& files() const;            // read order, for the oracle
  void freeze();                                            // compacts the arena, drops orphans
};

enum class Sev { Error, Block, Warn, Note };                // Error: Klipper refuses. Block: Klipper accepts, host cannot honour it safely
struct Diag { Sev sev; std::string code;                    // stable, e.g. "include.missing", "section.block"
              std::string klipper_text;                     // exactly str(e) when Klipper has one, else empty
              std::string text; Origin where; std::string section, option; bool klipper_first; };
struct LoadReport { std::vector<Diag> diags;
                    bool loaded() const;                    // no Error
                    bool startable() const;                 // no Error and no Block (after owner overrides)
                    const Diag* klipper_first() const; };
```

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** P7: `Diag` gets a field `bool inexact = false`: `repr` of text containing a byte >= 0x80 cannot be exact without the Unicode printable table (plan decision 3); a case whose text carries the flag is compared on error class only and counted in the gate's `inexact` bucket.

> **Amended 2026-11-26 (config-loader-phase1 plan):** `std::span` is C++20 and the project builds as C++17 (host/CMakeLists.txt:62). `ConfigStore::sections()` returns `const std::vector<SectionRec>&`.
Host-only diagnostics carry a `[host]` prefix in `text` and an empty `klipper_text`. The true file:line is separate from
Klipper's buffer-relative number, which stays inside `klipper_text`.

### 5.3 Loader entry

```cpp
struct Limits;                                               // section 13
struct LoadOptions { Limits limits; std::string root; bool collect = true; };
struct Loaded {
  std::shared_ptr<const ConfigStore> config;                 // regular text with the autosave laid over it
  std::shared_ptr<const ConfigStore> regular;                // before the autosave was appended (SAVE_CONFIG needs it)
  std::shared_ptr<const ConfigStore> autosave;               // ConfigAutoSave.fileconfig
  std::string top_text;                                      // top file as read (newlines folded)
  LoadReport report;
};
Loaded load_main_config(Vfs&, std::string_view main_path, const LoadOptions&);   // = ConfigAutoSave.load_main_config
```

> **Amended 2026-11-26 (config-loader-phase1 plan):** `Loaded::regular` and `LoadOptions::root` are dropped. Klipper never holds a pre-autosave copy: `load_main_config` appends the autosave text to `regular_fileconfig` in place (configfile.py:310-313) and `cmd_SAVE_CONFIG` re-reads and re-parses the top file (configfile.py:352-386). A second store would only cost memory; `top_text` and `autosave` are kept.

### 5.4 ConfigWrapper

```cpp
using PyVal = std::variant<std::monostate, bool, int64_t, double, std::string, std::vector<PyVal> /*tuple*/>;
struct Required {}; struct NoneDefault {};
using Default = std::variant<Required, NoneDefault, std::string, int64_t, double, bool>;   // Klipper: sentinel / None / value
struct PyNum { std::variant<int64_t,double> v; };            // bounds keep int vs float so the text prints 0 or 0.0
struct ConfigError : std::runtime_error {};                  // what() == str(e)

class AccessTracker;                                         // insertion-ordered (lower(section), lower(option)) -> PyVal
class ConfigWrapper {                                        // = ConfigWrapper
 public:
  ConfigWrapper(const ConfigStore&, AccessTracker&, std::string section);
  std::string get(sv opt, const Default& d = Required{}, bool note_valid = true);
  std::optional<std::string> get_opt(sv opt, bool note_valid = true);                     // default None
  int64_t getint(sv opt, const Default&, std::optional<PyNum> minval = {}, std::optional<PyNum> maxval = {}, bool note = true);
  double  getfloat(sv opt, const Default&, std::optional<PyNum> minval = {}, std::optional<PyNum> maxval = {},
                   std::optional<PyNum> above = {}, std::optional<PyNum> below = {}, bool note = true);
  bool    getboolean(sv opt, const Default&, bool note = true);
  template <class T> T getchoice(sv opt, const std::vector<std::pair<PyChoiceKey,T>>&, const Default&, bool note = true);
  std::vector<PyVal> getlists(sv opt, const Default&, std::vector<std::string> seps, std::optional<int> count, ElemKind, bool note = true);
  // getlist / getintlist / getfloatlist as thin wrappers (default sep ',')
  ConfigWrapper getsection(sv); bool has_section(sv) const;
  std::vector<ConfigWrapper> get_prefix_sections(sv prefix) const;                        // sections() order
  std::vector<std::string> get_prefix_options(sv prefix) const;                           // options() order, [DEFAULT] included
  void deprecate(sv opt, std::optional<sv> value = {});
  Origin where(sv opt) const;                                                             // for host-side messages
};
```

> **Amended 2026-11-26 (config-loader-phase1 plan):** The typed getters cannot return `double`/`int64_t` and still reproduce Klipper: `_get_wrapper` returns the default object itself and records it unchanged (configfile.py:34-40), so `getfloat('x', 0)` returns the int `0`, records the int, and `settings` prints `0` where `0.0` would be wrong. The implementation is one generic call returning `PyVal`; typed getters are thin wrappers over it. Two more signatures cannot compile or cannot express Klipper: `using PyVal = std::variant<..., std::vector<PyVal>>` names itself (an alias cannot), so `PyVal` is a struct wrapping the variant; and the `Default` variant has no tuple, while board_pins.py:10 passes `('mcu',)`, so `Default` is `std::optional<PyVal>` (nullopt = Klipper's sentinel, a monostate `PyVal` = None).

### 5.5 Pins

```cpp
struct PinParams { std::string chip_name, pin; int invert = 0, pullup = 0; std::optional<std::string> share_type; };
class PinResolver {                    // pins.py:16-58
 public:
  void reserve_pin(sv pin, sv name);   // throws ConfigError-compatible PinError with Klipper's text
  void alias_pin(sv alias, sv pin);
  std::string claim(std::string name); // pin_fixup of update_command: alias, active_pins, reserved
  std::map<std::string,std::string> aliases, reserved;
};
enum class ChipKind { UartMcu, Absent, Virtual };   // Virtual: probe, tmc virtual endstops
class PinSpace {                       // = PrinterPins
 public:
  void register_chip(sv name, ChipKind);                                   // strips, "Duplicate chip name"
  PinParams parse_pin(sv desc, bool can_invert = false, bool can_pullup = false);
  PinParams lookup_pin(sv desc, bool can_invert, bool can_pullup, std::optional<sv> share_type = {});
  void allow_multi_use_pin(sv desc);
  PinResolver& resolver(sv chip);                                          // "Unknown chip name '%s'"
};
struct BoardAliases { static void load(ConfigWrapper, PinSpace&); };       // board_pins.py, same getter order
```

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** P8: `pins.py:8-9` declares its own `class error(Exception)`, which is not `configparser.Error`, so a getter that raised it would not pass `except self.error` (configfile.py:41). The port uses `PinError : std::runtime_error`, separate from `ConfigError`; Klipper catches both at connect (klippy.py:136).

### 5.6 SAVE_CONFIG, variables, specs

```cpp
class AutoSave {                       // = ConfigAutoSave
 public:
  void set(sv section, sv option, std::string value);       // value is str(value); callers format with py_float_repr/py_int_repr
  void remove_section(sv section);
  PendingStatus pending() const;                            // save_config_pending, save_config_pending_items (copy-on-write)
  SavePlan plan(const Loaded&, FileSource&, const Clock&);  // all of cmd_SAVE_CONFIG up to the write; returns new_text, backup_name, temp_name or a Diag
  int apply(const SavePlan&, FileSink&);                    // copy backup, write temp, atomic rename
};
class VariablesFile {                  // save_variables.py, second parser profile (section 9.3)
 public:
  static int  read(std::string_view text, std::vector<std::pair<std::string,PyVal>>& out, Diag&);
  static int  write(const std::map<std::string,PyVal>&, std::string& text, Diag&);
};
// ph_cfg_gcrt
void macro_specs(const Loaded&, AccessTracker&, std::vector<gc::MacroSpec>&, std::vector<gc::DelayedSpec>&, LoadReport&);
```

## 6. Reading rules, exactly as Klipper

Rules R1-R30 are all phase 1. "cp" means CPython 3.12.3 `configparser`, "cf" means configfile.py.

**File level**
- R1. Read the whole file in text mode with universal newlines (`\r\n` and lone `\r` become `\n`), then `.replace('\r\n','\n')`. Any failure,

> **Amended 2026-11-26 (config-loader-phase1 plan):** `open(filename, 'r')` uses the locale's preferred encoding (configfile.py:150). The oracle must run with `python3 -I -X utf8` (`-I` ignores `PYTHONUTF8`); the C++ reader validates strict UTF-8 as CPython's utf-8 codec does (no surrogates, no overlong forms, nothing above U+10FFFF).
  including invalid UTF-8 and a directory, gives `Unable to open config file <filename>`. A BOM is kept as U+FEFF and breaks the first header (tested: MissingSectionHeaderError). cf:148-157.
- R2. The autosave block is searched in the **top file only**, before include processing; `#*#` in included files is a plain comment. cf:301-313.
- R3. Split the file at `\n`; **cut every line at the first `#` anywhere**, no whitespace needed; applies inside `gcode` bodies. cf:213-215 and again at :169-172.

**Includes**
- R4. A line is an include only if `SECTCRE.match(line)` on the cut, **unstripped** line matches (so column 0), where SECTCRE is `\[(?P<header>.+)\]` anchored at the start only, greedy to the last `]`, and the header starts with exactly `include ` (one space). The spec is `header[8:].strip()`. `[include]`, `[include<TAB>x]` and an indented `[include x]` are ordinary sections. cf:217-224.
- R5. At an include, the lines buffered so far are handed to a **fresh** parser read and the buffer restarts. Parser state (`cursect`, option, indent) resets, so an option or continuation line after an include and before a header is `File contains no section headers.\nfile: '<including file>', line: <n>\n'<line + \n>'` with `n` counted from the start of the buffer; an empty joined buffer is skipped. cf:162-175, :208-228.
- R6. Resolution: `dirname(source)` as given, `join(dirname, spec)` (absolute spec wins), `glob.glob`; no match and no `[*?[` anywhere in the joined string (directory part included) gives `Include file '<joined>' does not exist`; an empty glob with magic is fine; matches are `sort()`ed as plain strings of the full path (code point order, so `-` sorts before `.`); each match is read and parsed in that order. A matched directory fails as `Unable to open config file`. cf:187-201.
- R7. Glob: hidden names (leading `.`) never match a magic pattern; magic in directory parts expands; `**` without `recursive` is `*`; a non-magic basename after a magic directory is tested with `lexists`. The fnmatch translation (`[!...]`, `[]...]`, reversed ranges) is cloned and fuzzed against CPython, because `fnmatch.translate` was not read (section 16, U3).

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** P1: hidden names are dropped only when the PATTERN's basename does not start with `.` (glob.py:105-109 `_glob1`, `_ishidden` at :230-231). Run today on 3.12.3: `d/.*` matches `d/.hid`, `d/[.]*` matches nothing, `d/*` lists neither. `fnmatch.translate` and the `glob` internals were read in task 1 (notes N2 in `docs/dev/config-loader-reference-notes.md`; fnmatch.py:74-185, interior stars become the atomic group `(?>.*?x)`), which settles U3.

- R8. Recursion: `visited` holds `abspath(filename)` of the files on the current stack; entering one again gives `Recursive include of config file '<filename>'` with the raw filename; removed on leaving, so diamonds and sequential repeats are allowed (the file is read and merged twice). cf:202-206, :231.

**Parser (`_read`)**
- R9. Inline `;` and `#` prefixes apply only at column 0 or after whitespace; a stripped line starting with `;`/`#` is a full comment. (Klipper's own first-`#` cut has already run, so only `;` matters.) A full-comment line adds nothing to an open value. cp `_read`.
- R10. After `strip()` (Python's 29-code-point set), an empty value adds an empty line to the open option **only if no comment was found on the line**. So a tab-indented `# note` line, emptied by Klipper's cut, **adds a blank line** to the value, and a tab-indented `; note` line adds nothing. This is the `[board_pins]` `aliases:` and `gcode:` case.
- R11. Continuation: an option is open and the line's indent (index of first non-space) is greater than the indent of the line that opened the current option or header; the text is `line.strip()` (indentation lost). An indented line when no option is open is a header or option line, not a continuation. An indented `[b]` after an option is part of its value.
- R12. Section header: `SECTCRE.match` on the stripped line (greedy to the last `]`, trailing text ignored: `[a] junk` is `a`, `[b] c]` is `b] c`). Names are case-sensitive, inner whitespace is kept. A repeated name reuses the section (strict=False). `DEFAULT` is the default section: its options appear in `has_option`, `get` and `options()` of every section, after the section's own.
- R13. Option line: `(.*?)\s*(=|:)\s*(.*)$`, so the **first** `=` or `:` delimits (`a = b: c` is `b: c`; `a: b = c` is `b = c`); the name is right-stripped and ASCII-lower-cased. An empty name or a line with no delimiter is a collected parsing error and parsing continues. An option before any header is `MissingSectionHeaderError`, raised at once (options already read stay).
- R14. Repeated option: value replaced **in its first position**. Section order and option order are first-appearance; `get_prefix_options` and the macro `variable_*` order depend on it.
- R15. Join: `'\n'.join(parts)` then `rstrip()`. An empty first value followed by continuation lines gives a value starting with `\n` (the `gcode` shape in macros_raw.json).
- R16. Error texts: `Source contains parsing errors: <repr(source)>` then per bad line `\n\t[line %2d]: <repr(line)>` (the repr keeps the trailing `\n` except for the buffer's last line); `File contains no section headers.\nfile: <repr>, line: <n>\n<repr(line)>`. Line numbers are buffer-relative; the `source` is the including file's name.

**Autosave**
- R17. `_find_autosave_data`: `data.find(AUTOSAVE_HEADER)`; regular part before it; tail stripped. Corrupt (a **warning only**, whole text becomes regular, no autosave): `"\n#*# "` inside the regular part (also true with no header at all), a second header in the tail, or a tail line that does not start with `#*#` or is longer than 3 characters without `#*# `. Output lines drop their first 4 characters; result `"\n".join(["", *lines, ""])`. No header and no corruption gives `"\n\n"`. cf:254-276.
- R18. Load: parse the regular part with includes; `_strip_duplicates(autosave, regular)` comments out (prefix `#`) every autosave option line that already exists in the regular config, and its indented continuation lines, so **the regular text wins at load, silently**; parse the remaining autosave text alone (`Loaded::autosave`); append it to the merged config under the name `*AUTOSAVE*`. cf:277-313.

> **Amended 2026-11-26 (config-loader-phase1 plan):** The autosave tail is parsed with `build_fileconfig(autosave_data, filename)` (configfile.py:310), so an error in the block names the TOP file, with the line number relative to the `"\n...\n"` text (run today: `[t` in the block gives `line: 2`); the later merge uses the source name `*AUTOSAVE*`.
- R19. `_strip_duplicates` has its own tokenizer, ported as is: cut at `[#;].*$` (`;` anywhere), right-strip, skip blank lines without changing state, indented lines belong to a duplicate field, a line starting `[` gives `section = pruned[1:-1].strip()` (no lower-casing), the field is the text up to the first character outside `[A-Za-z0-9_]` (so `my-opt` becomes `my`), `has_option` lower-cases it, section None checks `[DEFAULT]`. cf:277-300.

> **Amended 2026-11-26 (config-loader-phase1 plan):** `has_option` is also true for an EMPTY section name, not only for `None` and `DEFAULT`: CPython's `RawConfigParser.has_option` tests `if not section or section == default_section` (configparser.py, 3.12.3). A tail line `[ ]` gives `section = ''` after `strip()`, so its options are compared against `[DEFAULT]`. Run today: a duplicate of a `[DEFAULT]` option under `[ ]` in the block is commented out, a new option is kept. Also `[DEFAULT]` in the block is legal and adds options to the defaults of the merged parser while `Loaded::autosave.sections()` stays empty, so `check_unused` does not exempt them (configfile.py:422-427 iterates `sections()` only).

**Access (ConfigWrapper), end-of-load check**
- R20. `_get_wrapper`: missing option with no default, and missing section, are the same text `Option '%s' in section '%s' must be specified`; a parser failure that is not a configparser error is `Unable to parse option '%s' in section '%s'`; the value is **recorded before the bound checks** under `(section.lower(), option.lower())`; a default is recorded only if `note_valid and default is not None`; bounds in the order min, max, above, below with `must have minimum of %s`, `maximum of %s`, `must be above %s`, `must be below %s` where `%s` is Python's `str()` of the caller's number (`0` vs `0.0`). cf:29-63.
- R21. `getint` is `int()`, `getfloat` `float()`, `getboolean` the configparser table (`1 yes true on` / `0 no false off`, case-insensitive; anything else is the "Unable to parse" text). Numbers reuse `ph::gc::py_int`, `py_float`, `py_float_repr`, `py_int_repr` (host/include/ph/gcode_rt/py_num.h), whose documented deviations (ASCII-only digits and strip, int64 only) are inherited and reported with their own code, never silently.
- R22. `getchoice`: a list becomes an identity map; int-keyed choices go through `getint`; miss gives `Choice '%s' for option '%s' in section '%s' is not a valid choice` (also for a default not in the choices); the tracker holds the inner value, not the mapped result. cf:76-86.
- R23. `getlists`: empty or whitespace-only value is `[]`; parts stripped; nested levels drop empty parts; `count` checked only at the innermost level with `Option '%s' in section '%s' must have %d elements`; results are tuples. cf:87-111.
- R24. `get_prefix_sections` uses `startswith` in section order; `get_prefix_options` uses `options(section)` order including `[DEFAULT]` keys; `deprecate` and `PrinterConfig.deprecate` produce records `{type: deprecated_option|deprecated_value, message, section, option[, value]}`, a changed message replaces. cf:124-145, :504-519.
- R25. `check_unused`: valid sections are the registered object names plus every section named by an access; for each section in order `Section '%s' is not a valid config section` (name lower-cased in the text), then for each option `Option '%s' is not valid in section '%s'`; options present in the autosave block are exempt; `settings` is built from the **original** tracker (no autosave markers) in insertion order; the tracker is then cleared. cf:416-459.
- R26. Phase order of Klipper at start: read main config, build the `config` status (raw strings, before modules load), register `pins` and `mcu` (every `mcu <name>` section registers a chip named `name[4:]`), then every section in first-appearance order through its module (module = `section.split()[0]`; none found means silently skipped), then `toolhead`, then `check_unused`. klippy.py:90-127; cf:482-495, :521-526; mcu.py:556, :1013-1020.

> **Amended 2026-11-26 (config-loader-phase1 plan):** A section whose name is only whitespace (`[ ]`, legal: SECTCRE needs one character) makes `section.split()[0]` raise IndexError in `load_object` (klippy.py:93-94, not caught as a config error): the printer reports `Internal error during connect: list index out of range` (klippy.py:154-157). The loader reports it as a K-class Error `section.no-module-name` with that `klipper_text` (str of the IndexError).

**Not Klipper, explicit**
- R27. Unicode: ASCII `lower()`; non-ASCII in a section or option name is Error `ph-nonascii-name` (D7); values pass through as bytes; `strip` uses the 29-code-point set; `repr` in error text is exact for ASCII and escapes bytes >= 0x80 as `\xNN` only after the optional generated table lands (until then such cases are excluded from the exact class and flagged).
- R28. Limits (section 13) refuse configurations Klipper would load.
- R29. Collect-all (D4): after a reader error the load continues with the next include only to collect further diagnostics; the result is marked unusable.
- R30. `Origin` (true file:line) is recorded for every option, section and diagnostic.

## 7. Pins

Source at the pin: pins.py (138 lines), extras/board_pins.py (27 lines), mcu.py. All texts below were read, not remembered.

1. `[board_pins <name>]` (`board_pins.py:7-24`, both `load_config` and `load_config_prefix`, so several sections work): `mcu` is `getlist('mcu', ('mcu',))` (a list; default `mcu`); options are `aliases` (**required**, even if only `aliases_x` exists) plus every `aliases_*` in option order; each is `getlists(opt, seps=('=',','), count=2)`; entry `name=value`; a value that starts with `<` and ends with `>` reserves the name, anything else is an alias, applied to every listed chip. `x=null` is an ordinary alias to the pin name `null`; it fails only when something uses it. `x=` aliases to the empty string.
2. Odd forms, each a test: trailing commas; blank lines and tab-indented comment-only lines inside the block (become empty parts, dropped by `if p`); `;` lines (vanish); a part without `=` or with two `=` (`must have 2 elements`); duplicate alias with the same pin (fine) or another pin (`Alias %s mapped to %s - can't alias to %s`); alias chains and back-propagation; target containing `^ ~ ! :` or whitespace (`Invalid pin alias '%s'\n`); `reserve_pin` conflicts (`Pin %s reserved for %s - can't reserve for %s`); several sections; `mcu:` listing several chips; unknown chip (`Unknown chip name '%s'`).
3. `parse_pin` (pins.py:67-95): strip; `^`/`~` only if `can_pullup`, then `!` only if `can_invert`, each followed by a strip; `chip:pin` split at the first `:`; `Unknown pin chip name '%s'`; remaining `^~!:` or whitespace gives `Invalid pin description '%s'\nFormat is: %s[chip_name:] pin_name` with `[^~] ` and `[!] ` pieces. So `!^x` is an invalid description, not a modifier error. Today's boardcfg accepts any order (fact 24).
4. `lookup_pin` (pins.py:96-113): key `chip:pin` **as written** (aliases not resolved); reuse needs equal `share_type`; errors `pin %s used multiple times in config` and `Shared pin %s must have same polarity`; `allow_multi_use_pin` bypasses.
5. `update_command` (pins.py:41-58): rewrites `[ _]pin=NAME` in command text with `aliases.get(name,name)`; raises `pin %s is an alias for %s` (two names for one pin) and `pin %s is reserved for %s`. In Klipper it runs when the MCU config is sent (mcu.py:682-687); the dictionary's `RESERVE_PINS_*` constants are reserved at connect (mcu.py:803); a name the board does not know is `Pin '%s' is not a valid pin name on mcu '%s'` (mcu.py:712-716).
6. In the host the plan builder emits no command text, so `PinSpace` resolves a name where the plan consumes it, in the same order the plan will emit, and runs `claim` over every requested name. This reproduces `is an alias for` for every requested pin, which is slightly more than Klipper (it checks only pins that reach a command); the difference is listed.

**Validation tiers** (each `Diag` says which tier found it):
- V0, no board: all alias/reserve errors, chip names (`mcu` plus every `[mcu NAME]`, including absent ones), syntax of every pin option (needs the per-option pin type from the schema: `endstop` allows `^~!`, `digital_out` and `pwm` allow `!`), `lookup_pin` sharing, alias collisions, references to absent chips.
- V1, cached or bundled dictionary (the SKR 2 dictionary exists and is 9,370 bytes; the pin names alone fit in a few KB): pin enumeration and `RESERVE_PINS_*`. Marked "from cache"; V2 repeats it.
- V2, connected: authoritative, as today (`mp.enum_value("pin", ...)`, boardcfg.cpp:143).
`stepper.py` uses `lookup_pin(..., can_invert=True)` for step and dir (stepper.py:243-245); its endstop sharing rules were not read (section 16, U6).

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** U6 settled (notes N5). Step and dir use `lookup_pin(can_invert=True)` with no `share_type` (stepper.py:243-245), so a pin already in `active_pins` raises `pin %s used multiple times in config` (pins.py:101-106). `PrinterRail.add_extra_stepper` (stepper.py:376-409) normalises the endstop pin to `chip_name:pin`, keeps one `setup_pin('endstop')` per normalised name inside one rail in `endstop_map` (:388-398), and a later stepper naming the same endstop with another invert or pullup raises `Pinter rail %s shared endstop pin %s must specify the same pullup/invert settings` (:405-408; `Pinter` is Klipper's typo). The enumeration error is `Unknown value '%s' in enumeration '%s'` (msgproto.py:87-92), turned into the config error `Pin '%s' is not a valid pin name on mcu '%s'` (mcu.py:709-716).

## 8. Status trees

Klipper:
- `printer.configfile` status is `{config, warnings, save_config_pending, save_config_pending_items, settings}` (cf:527-533, :314-316, :457-458).
- `config`: every section (name as written), every option (lower-case name) with `get(note_valid=False)`, i.e. the raw string with `[DEFAULT]` merged in, built once from the final merged config **before** modules load (cf:521-526, :489).
- `settings`: `{section.lower(): {option: typed value}}` from the access tracker after all modules loaded (cf:453-456). Section presence in `settings` is data: templates test `settings.<kind> is defined` (38 such reads of the one absent-by-design kind in the reference set).
- `warnings`: runtime warnings then deprecation records (cf:504-520).
- `fastconfig` (RatOS configuration/klippy/fastconfig.py:25-50): `deepcopy` of `configfile.get_status` at `klippy:connect`, minus the two save keys; returns itself everywhere. Only `fastconfig` is read by the reference macros (90 reads; 0 of `printer.configfile`, per the gap map).

Design:
```cpp
struct SettingEntry { uint16_t section_idx; Span option; PyVal value; };   // about 40 bytes
struct ConfigSnapshot {                                  // immutable, shared_ptr<const>
  std::shared_ptr<const ConfigStore> store;              // `config` is a view over it, no copy
  std::vector<SettingEntry> settings;                    // insertion order of first access
  std::vector<Warning> warnings;                         // Klipper's shapes
};
```
- Phase 1 builds the snapshot as plain C++ and dumps it as canonical JSON for comparison with the oracle.
- Phase 2 wraps it in lazy native `jinja::value` objects registered through `StatusRegistry::add` (status.h:13-22 wants a builder that returns a value tree; the builder returns the **same cached** value for `fastconfig`). kjinja has the virtuals needed (`find`, `has_key`, `as_ordered_object`, `is_immutable`: value.h:116-137), so `printer.fastconfig.settings.probe.z_offset` can be answered by direct lookup and a section materialised only on iteration. Whether the engine's dict methods and iteration work on a subclass, and that `update`, `pop`, `setdefault`, `append` on the immutable snapshot fail instead of mutating it, is a phase-2 spike with a template test (U5). Fallback: eager per-section build with a cache.
- `printer.configfile` returns a second view of the same snapshot plus the two live save keys built per call. Python deep-copies per access, so a template that mutates it changes a private copy there; here mutation fails. Listed deviation.
- Host-only diagnostics (absent hardware, blocked sections, ignored options) are in `printer.skipper_config`, never in `warnings`.
- Memory (estimates from counts, not measured): store index about 24 KB, arena about 215 to 240 KB, settings 250 to 900 entries x 40 B, hash indexes about 20 KB; total 300 to 350 KB in PSRAM. Gcode text is copied into a `jinja::value` only if a template reads it (96% of the text is gcode and no template reads it through the tree).

### 8.1 How `settings` exists when most modules are C++
Rule (D5): a C++ module reads through `ConfigWrapper` using Klipper's getter, default and bounds, so the tracker records what Klipper's module would. For sections whose C++ module is absent, a generated schema supplies the reads:
`{option, getter, default, minval, maxval, above, below, choices, seps, count, when, pin-type tag, host-use}`. `when` is a small predicate over earlier reads of the same section (a heater's `control` gates the PID options; Klipper reads them only then). A `SchemaRunner` replays the schema through the real wrapper; a section replayed from a schema with conditional reads is marked `approx` because the replay may accept an option Klipper would reject. The schema is generated by an AST scan of `klippy/extras/*.py` at the pin (literal `config.get*` calls, `get_prefix_sections`, conditional nesting flagged), hand-reviewed, and gated against L2. A debug-build check makes a C++ module fail if it reads an undeclared option or with another getter or default. Option-level `host-use` is `applied`, `ignored_safe(reason)` (Warn) or `ignored_unsafe(reason)` (Block); an option Klipper reads that is neither applied nor listed becomes Block. Today's `known_unused` rows (boardcfg.cpp:886-904) become rows of this table.
Cheapest faithful fallback if the schema effort is cut: schema only for the kinds macros read (probe, bed_mesh, stepper_x/y/z, extruder, ratos, and the absent `beacon`/`bltouch`/`dual_carriage`), every other kind marked `unchecked` in the report and Block unless Implemented.

## 9. Consumers

### 9.1 Macro store (phase 1, `ph_cfg_gcrt`)
`macro_specs` produces exactly what `macros_raw.json` has, in `sections()` order after include flattening:
- `section` as written (`gcode_macro T0`); a name with more than two `split()` words is `Name of section '%s' contains illegal whitespace` (gcode_macro.py:130-135).
- `gcode` = `config.get('gcode')` (required, raw, with a leading `\n` when the first value is empty); then `rename_existing` = `get(..., None)`; `description` = `get(..., "G-Code macro")` (recorded in settings); then `variable_*` from `get_prefix_options('variable_')` in order, **raw option string**, name without prefix (gcode_macro.py:137-168). Each read goes through the tracker so these options are valid and appear in `settings`.
- The `G-Code macro rename of different types` check (gcode_macro.py:145-148) and the `is not a valid literal` check (:160-168) belong to `MacroStore::load_macro`; the loader supplies the strings and the traditional-command table is the macro runtime's.
- `DelayedSpec`: `gcode`, `initial_duration = getfloat(..., 0., minval=0.)` (delayed_gcode.py:16-17).

> **Amended 2026-11-26 (config-loader-phase1 plan):** `delayed_gcode` has no illegal-whitespace check: `DelayedGcode.__init__` takes `config.get_name().split()[1]` (delayed_gcode.py:13), so `[delayed_gcode a b]` loads with name `a`. A bare `[delayed_gcode]` has no `load_config` and is skipped by `load_object` (klippy.py:108-110). A bare `[gcode_macro]` is the template factory (`PrinterGCodeMacro`, `load_config`) and has no options. `GCodeMacro` calls `load_template(config,'gcode')` first (gcode_macro.py:135-141), which also compiles the template, before `rename_existing` and `description`.
- Test: equal field by field to `golden/macros_raw.json` (188 macros, 5 delayed) for the oracle root, and to a new export of the real baseline chain (189 macros, the extra one generated).
- Memory: `MacroSpec` holds `std::string`s, so one transient 185 KB copy exists beside the loader arena and the template engine's own source (the 3.32 MB AST figure is separate: macro-runtime-measurements.md:25). A `string_view` overload of `load_macro` is a later option, not required.

### 9.2 Board plan (decision D2)
From the code: `build_board_plan(const std::string&, const MsgProto&, double)` creates its own `Config` and calls `parse` (boardcfg.cpp:972-976); `Ctx` holds `Config&` (:100-107); the section builders call `ConfigSection::get/getf/geti/getb/has/line_of/report` about 100 times (config_ini.h); error texts embed `line_of` (:113-115); the board session fetches the text and builds the plan only after identify (board_session.cpp:69-72). Therefore:
- Phase 2 (PC): `cfg::LegacySection`, a facade with the old `ConfigSection` surface but Klipper semantics underneath (Klipper-text errors, access tracking, `line_of` returning the true origin line). `Config::parse(text)` is implemented through `MemBackend`. The old entry point stays. `unused_keys()` is replaced by `check_unused`. A characterisation golden of today's plan over `docs/configs/*.cfg` and the test configs (`plan_dump`, step S0b) is recorded first, and every later difference is named in known-deviations.md.
- Phase 3: `build_board_plan` is split into `ConfigPlan build_config_plan(const Loaded&, PinSpace&)` (everything that needs no board: pin names, parameters, Klipper-typed values; V0 checks) and `bind_to_board(ConfigPlan&, MsgProto&, clock)` (enum lookups, command text, oids). `macros_external` skips `build_macros`/`macro_lines`, which today refuse any `{` (boardcfg.cpp:918-940). Gap-map fixes ride on this: the comment rule, case-kept names, `cycle_time` minimum (boardcfg.cpp:866), `temperature_mcu` and `temperature_host` (:177), `shutdown_speed` and the other silent options.
Phase 1 changes none of this.

## 10. Writing

### 10.1 SAVE_CONFIG (library in phase 1, UI in phase 3)
Klipper rules (cf:317-409):
1. `set` creates the autosave section if needed, stores `str(value)`; `pending` is copy-on-write; `remove_section` marks a section removed or drops a pending one (cf:317-343).
2. `cmd_SAVE_CONFIG` returns silently when the autosave state has no sections.
3. Autosave text = `RawConfigParser.write` of the state, stripped; each line `('#*# ' + line).strip()` (blank lines become `#*#`); `"\n" + AUTOSAVE_HEADER.rstrip()` prepended; trailing `""`.
4. Re-read the current top file (`Unable to read existing config on SAVE_CONFIG`); split; `_strip_duplicates(regular, autosave_state)` comments out in the **top file only** every option the autosave defines (and continuation lines); `data = regular.rstrip() + autosave`.
5. `_find_autosave_data(data)` must give a block (`Existing config autosave is corrupted. Can't complete SAVE_CONFIG`); parse with includes (`Unable to parse existing config on SAVE_CONFIG`); `_disallow_include_conflicts`: an autosave option that still exists in the include-expanded regular config is `SAVE_CONFIG section '%s' option '%s' conflicts with included value` (cf:344-351). It can fire only for options defined in included files, since the top file's duplicates were just commented out. For this chain the PID and z_offset options are in the top file (fact 29), so calibration saves work; an option living only in the machine-owned RatOS.cfg can never be saved over and the UI must say "override it in printer.cfg first".
6. Names: `cfg[:-4] + strftime("-%Y%m%d_%H%M%S") + ".cfg"` for the backup, `cfg[:-4] + "_autosave.cfg"` for the temp (cf:388-394). Write failure: `Unable to write config file during SAVE_CONFIG`. Then `request_restart('restart')`: a soft host reload, not an MCU restart.

ESP differences (all reported, none change `printer.cfg` content): the swap (D10); no clock means the suffix is `-seq%06d` in the same field width and the UI says so; backups kept at N (default 10, owner decision) and each deletion reported, only after a successful save; boot recovery: if `printer.cfg` is missing and `printer_autosave.cfg` exists and parses with a valid block, promote it and report, otherwise report the missing file and never invent one.

### 10.2 Today's `config_set_option`
Kept for the legacy flat path through phase 2 (11 product callers: machine.cpp:1521, 1699, 1716-1721, 1744, 2202; machine_pro.cpp:391 and others; each does `config_text()`, edit, `save_config`, restart). It diverges from Klipper (comment rule, `#*#` stop, name folding, writes in the top file only, appends a missing section after the autosave block, fact 23). A one-test fix of the append bug lands as step S2.1. In phase 3 each caller becomes `AutoSave::set` so PID, SGTHRS, run_current, rotation_distance and mesh results land in the `#*#` block. That is visible to web-editor users (their own lines become commented out); owner decision O7.

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** P2: S2.1 is moved to phase 3: the bug is reachable today but independent of the loader, and fixing it edits `config_ini.cpp` and the old suite. Its callers become `AutoSave::set` in phase 3; G10 loses its `config_ini.cpp` exception.

### 10.3 `[save_variables]` file
`save_variables.py:12-60`: `filename = os.path.expanduser(config.get('filename'))`; created empty if absent; read with `configparser.ConfigParser()` (**interpolation on**, strict, comment prefixes `#` and `;` only as full lines, no inline comments, keys lower-cased, `%` goes through interpolation, a duplicate key is an error), `has_section('Variables')`, each value through `ast.literal_eval`; any failure is `Unable to parse existing variable file`. Writing sorts by name and writes `repr(val)` through `set` and `write` (`[Variables]\nname = repr\n...\n\n`). A `%` in a repr makes `set` raise `ValueError` outside the try; Klipper turns it into `Internal error on command:"SAVE_VARIABLE"` and a shutdown (fact 15). This is reproduced, not fixed, and has a differential test. `VariablesFile` uses the reader's `ParserCore` with `ParserProfile{strict=true, basic_interpolation=true, inline_prefixes=none}`; literal parsing uses `gc::py_literal_eval`, whose acceptance includes the macro runtime's `json.dumps` step, so a set literal in a variables file is accepted by Klipper and rejected here: a listed deviation. Writes use `write_replace`, deferred by `FlashGate`. The path resolves through the virtual root; `~` is mapped through the mount.

## 11. Hardware that is not there, and unimplemented sections

### 11.1 What "unchanged" means
- I1. No byte of the owner's or RatOS's files is edited, filtered or conditionally included. All 23 files are parsed with Klipper's rules; `[mcu rpi]`, `[temperature_sensor raspberry_pi]` and the rest appear in `printer.configfile.config`.
- I2. The merged tree, `config`, and (where implemented) `settings` equal Klipper's for the same text.
- I3. Whatever the host cannot honour is a `Diag` with a disposition, visible in `printer.skipper_config` and the UI. A Block holds the printer. Nothing is dropped without a trace.
Mapping decisions live in a host-owned `skipper-bindings.json` in the writable file system, outside the config chain, never included, hashed and shown in the report; an `ack` list there only silences the Warn text, never a Block, and is itself reported.
- `[mcu] serial` (a `/dev/RatOS/...` path): read as Klipper does, shown, **bound** to the UART link; never opened. A `baud` other than the link's is a Warn.
- `[mcu rpi]` (serial `/tmp/klipper_host_mcu`): registered as chip `rpi`, flagged `Absent`, so `rpi:gpioN` pins still parse and `Unknown pin chip name 'rpi'` never appears. A heater, stepper, endstop or fan pin on an absent chip is Block; adxl345 or led on one is Warn.
- `[temperature_sensor raspberry_pi]` (`temperature_host`) and the control board's own sensor (`temperature_mcu`): section valid and read; the status object is either a declared substitution (ESP die temperature, shown as substituted) or absent (templates see Undefined) plus one Warn. Owner decision O4.
- Toolboards, `canbus_uuid`, accelerometers over a Linux SPI bus: Absent; Warn unless a safety section references them.
- Paths (`save_variables` filename, `virtual_sdcard` path, `~`): a `PathMap` onto the writable file system and the gcode partition; an unmapped absolute path is a Warn.
- `[gcode_shell_command X]` (3 in the chain): loads, valid, Warn; the registered command raises a loud error naming the section when called. Never silently succeeds.
- Macro reference scan (phase 3 tool): for every skipped or unimplemented object, scan every template for `printer.<object>` and `printer["<object>"]`, report macro name and line, and list dynamic keys as "cannot be scanned", so a template that tests a missing sensor is not silently always false.

### 11.2 Section policy (default-deny)
```cpp
enum class Impl { Implemented, SchemaOnly, Absent, Unimplementable, UnknownToKlipper };
enum class Risk { None, Ui, Print, Motion, Heater, Pin, Monitor };
enum class Disp { Note, Warn, BlockPrint, BlockAll };
struct KindInfo { sv kind; bool prefix; Impl impl; Risk risk; Disp disp; std::span<const OptInfo> options; };
```
Rules: a kind with no module in Klipper and no read by an implemented module is a K-class Error from `check_unused`. A kind the host does not implement with risk Heater, Motion, Pin or Monitor is BlockAll; Print is BlockPrint; Ui and None are Warn. A kind not in the table is Block with reason "no entry in the unimplemented-sections table". A corpus test asserts every kind in every test configuration has an explicit row. Overrides live in the bindings file, per kind and tree id, each use shown on every report. `startable()` is the single gate the board session uses.

**Proposed rows for the 37 kinds of the baseline** (a proposal; every safety-relevant row is for the owner to approve, O3):
- Implemented in the host today, with option-level rows from section 8.1: `printer`, `stepper_x`, `stepper_y`, `stepper_z`, `extruder`, `heater_bed`, `tmc2209`, `probe`, `output_pin`, `fan`, `heater_fan`, `controller_fan`, `bed_mesh`, `screws_tilt_adjust`, `firmware_retraction`, `input_shaper`, `exclude_object`; macro runtime: `gcode_macro`, `delayed_gcode`; loader-owned: `mcu`, `board_pins`.
- Block until the C++ port lands (BlockPrint unless it moves or heats, then BlockAll): `idle_timeout` (BlockAll: default idle gcode turns heaters off, idle_timeout.py:10-14), `ratos`, `ratos_homing`, `named_offsets`, `fastconfig`, `save_variables`, `pause_resume`, `force_move`, `virtual_sdcard`.
- Conditional: `skew_correction` is Warn while no stored profile exists and Block when a profile section is present (a stored profile that does not apply moves the nozzle wrong).
- Warn: `display_status`, `respond`, `adxl345` (absent chip), `resonance_generator`, `gcode_shell_command`, `temperature_sensor` variants per 11.1.
- Option-level Blocks until implemented: fan `shutdown_speed` (set in two sections of the baseline), `max_power` style options, `min_temp`-class options the host reads and ignores.

## 12. Where files come from (point 1)

### 12.1 Layout (phase 3 builds it; phase 1 defines `Vfs`, `DirBackend`, `MemBackend`, `PackBackend`, the pack format and the laptop builder)
The first 8 MB are unchanged (existing OTA slots keep their offsets). New tier `skipper16` with `CONFIG_ESPTOOLPY_FLASHSIZE_16MB` and a table whose first 8 MB are byte-identical to today's; the partition table is not rewritten by OTA, so existing units need one USB flash (owner action, O1). New rows:
```
ratos_a, data, 0x41, 0x800000, 0x180000    # read-only packed RatOS tree, slot A (1.5 MB)
ratos_b, data, 0x41, 0x980000, 0x180000    # slot B
cfgfs,   data, littlefs(0x83), 0xB00000, 0x200000   # 2 MB writable file system
# 0xD00000-0xFFFFFF (3 MB) left free
```
The whole `configuration/**/*.cfg` set is 356 files, 722,881 bytes (measured), so 1.5 MB holds it with room; only `.cfg` files are packed (nothing in the chain reads the `.json` or the Python extensions, which are C++ ports). Packing all 356, not just this chain's 23, means a hardware-choice change needs no new tree.

### 12.2 Pack format RPK1
Header (64 B): magic, version, `seq`, file count, index offset and length, 40-hex tree commit, 40-hex Configurator commit, SHA-256 of index plus data, header CRC32; header written **last**. Index sorted by path bytes: `{path_off, path_len, data_off, data_len, crc32}`. Data uncompressed, 4-byte aligned, LF-only and UTF-8-validated at build, so the runtime path needs no recoding. Directories are implied by path prefixes; `list_dir` is a binary-search range scan. Boot picks the valid slot with the higher `seq`; update is A/B (erase inactive, write, verify SHA-256 and commit id, write header with `seq+1`); a torn write leaves the other slot active. Per-file CRC32 is checked on read (`esp_rom_crc32_le` is already used by storage.c); SHA-256 only at update. Read through `esp_partition_read` into one reusable PSRAM scratch buffer sized to the largest file; `esp_partition_mmap` is an optimisation not relied on (its interaction with octal PSRAM windows is unverified, U9).

> **Amended 2026-11-26 (config-loader-phase1 plan):** The header cannot be 64 bytes: two 40-hex commit ids alone are 80 bytes. Decision: 128-byte little-endian header with the two commit ids as 20-byte binary, SHA-256 as 32 bytes (see the phase-1 plan, Task 14, for the field list).

### 12.3 Writable files: LittleFS in `cfgfs`
Vendor `joltwallet/littlefs` (version ~1.14.8 is what IDF v5.4.1's example pins; licence and size to confirm before vendoring, U8) under `firmware/esp32s3/components/`, like `dns_server` and `ktft_oled`. Reasons: copy-on-write, atomic rename over an existing file (littlefs documents this; not tested here), directories (users can write `[include sub/x.cfg]`), wear levelling. Estimated cost 8 to 12 KB of internal RAM for caches (unverified). Wear: 10 saves a day is a few hundred block erases a day spread over 512 blocks.

| File | Written by | Power cut mid-write |
|---|---|---|
| `printer.cfg` | user, Configurator push, SAVE_CONFIG | atomic rename of a complete temp file: old or new, never half |
| `printer_autosave.cfg` (temp) | SAVE_CONFIG | ignored at boot unless the main file is missing (recovery above) |
| `printer-<stamp>.cfg` backups | SAVE_CONFIG copy | a torn backup is harmless; length verified after copy |
| `ratos-variables.cfg` | `SAVE_VARIABLE` (temp then rename) | old or new |
| `RatOS.cfg`, other generated files | push | staged: upload to `stage/`, one commit call verifies hashes and renames each into place; a boot with a half-finished `stage/` discards it, or rolls forward if the commit marker exists |
| `skipper-bindings.json`, `ratos.manifest.json` | UI, push | write temp, rename |
| `RatOS/` tree | pack update | A/B slots, header last |

Flash writes stall the cache for both cores, including PSRAM access (standard for the S3; not measured here), and a 4 KB erase takes tens of milliseconds, while the printer link task must not starve mid-move. `FlashGate` defers `SAVE_VARIABLE` and `SAVE_CONFIG` writes until the toolhead queue is idle (D13); a deferred write lost to a power cut is shown as "unsaved".
Legacy migration: on first boot with the new partitions, if `printer.cfg` does not exist in `cfgfs` and the old two-copy store (`sf_cfgstore`) holds text, seed it once; the old store is left intact so older firmware still works.
Tree and generated files must agree: `ratos.manifest.json` records the tree commit, the Configurator commit and the SHA-256 of the `RatOS.cfg` it was generated with. Different commits are a Warn; a `RatOS.cfg` hash mismatch is a Warn too (the user may have edited a file whose header says do not edit, and "unchanged" says we load what is there), both reported. Owner decision O9.

### 12.4 Getting the tree there
Laptop script `host/tools/ratos_pack.py` (fetch half in phase 1): fetch the tarball at the pin with `gh api` (sha256 `fc34149e...60be9` is recorded for the Configurator tarball), check against a committed hashes-only manifest (as `refs.sha256`), pack `configuration/**/*.cfg` into a gitignored directory, never commit pack, tarball or any `.cfg`. The generated `RatOS.cfg`, `printer.cfg` and `ratos-variables.cfg` come from the headless Configurator driver already in `stage2-groundwork/configurator/generate.sh` (the Configurator is a Node application and never runs on the ESP). Upload (phase 3) goes over the existing `esp_http_server` (`ota.c` is the model): `POST /api/ratos/pack` streams into the inactive slot, verifies, dry-runs the loader on staged pack plus current writable files (a second tree of about 240 KB, freed after), writes the header, reboots; the existing OTA rollback pattern (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`) reactivates the previous slot if the first boot's load has fatal errors, and the failure is shown. `PUT /api/cfg/file?path=` writes `<path>.new`, loads the candidate tree, returns every diagnostic, and renames only with zero Errors (or with an explicit force when only Warns remain).

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** P4: GitHub does not promise byte-stable tarballs, so the check is a per-file SHA-256 manifest of the extracted tree (`host/tools/cfg_oracle/ratos_tree.sha256`, hashes only, committed); the tarball sha256 is only a hint.

## 13. Limits on the ESP32-S3

| Item | Real chain | Limit | When exceeded |
|---|---|---|---|
| file size | 60,034 B largest | 256 KB | Error `ph-limit-file` naming file, size, limit; load unusable |
| files read in one load (repeats count) | 23 | 256 | Error |
| include depth | 4 | 16 | Error `ph-limit-depth` with the chain (distinct from Klipper's recursion error) |
| glob matches per include | 13 | 256 | Error |
| sections / options | 236 / 587 | 1024 / 8192 | Error |
| source line | 486 B | 64 KB | Error, line shown truncated |
| arena (value text and names, after `freeze`) | about 215 to 240 KB estimated | 1 MiB | Error `ph-limit-text` |
| steady PSRAM for the whole loader | about 300 to 350 KB estimated | 450 KB budget (tested with `host/tools/alloc_count.*` on the PC) | allocation failure never leaves a partial store in use |
| internal RAM | not held | parser stack under 4 KB, no per-section heap in internal RAM | n/a |

No limit truncates. A load is all-or-nothing; a failed reload keeps the previous tree running (only if the user asked for a reload while running, never at boot); a failed first load at boot leaves the printer unusable with the diagnostics on the web page. Parsing is an explicit stack (no recursion). Values are written straight into the arena as lines are scanned (indentation stripped, continuation joined, so a view into the source is impossible); names are interned; the index uses 32-bit offsets; the file buffer is transient (one file at a time in PSRAM, released after its last buffer). The arena takes its chunk allocator as a function pointer (`malloc` on the PC, `heap_caps_malloc(MALLOC_CAP_SPIRAM)` on the chip). Parse time: nothing is measured on the chip. Estimate 0.1 to 0.4 s for the 270 KB chain at boot and after each save, algorithmic only; the PC records bytes per second as a proxy; the number that counts is measured on the board in phase 3, before the board session starts. Other PSRAM users to remember: the template ASTs are 3.32 MB (macro-runtime-measurements.md:25), so the loader must not hold a second or third copy of the gcode text.

## 14. Licence rule for tests and documents
The RatOS configuration and macro text carries no licence. Committed: this and other documents (names, counts, file:line), synthetic test vectors with invented names, hashes-only manifests, tools. Never committed: the tree pack, the tarball, generated or merged configurations, goldens derived from RatOS text, fuzz seeds derived from RatOS text. A failing fuzz case derived from RatOS text is minimised in a gitignored directory and re-expressed with invented names before it is committed. A pre-commit check refuses paths under `host/test/cfg/golden/` and `host/test/ratos/pack/` and greps committed vectors for known macro names.

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** The refused paths also include `host/test/cfg/ref/` and `host/test/cfg/fuzz/`; all of `host/test/cfg/ref/`, `host/test/cfg/golden/`, `host/test/cfg/fuzz/` and `host/test/ratos/pack/` are gitignored from task 1 on.

## 15. Tests and the oracle

### 15.1 Oracle (`host/tools/cfg_oracle/`, Python, `-I`, light on the laptop, bulk on the cluster)
- `fetch_klipper_tree.py`: the whole `klippy/` directory of Rat-OS/klipper at the pin into a gitignored directory with a committed hashes-only manifest (today `ref/klippy` holds a subset); add `pins.py` and `extras/board_pins.py` to `fetch_refs.py` `KLIPPER_FILES` and to `refs.sha256`.
- `oracle_reader.py`: real `ConfigAutoSave.load_main_config` over a temp tree with a fake printer (`get_start_args`, `lookup_object('gcode')`, `command_error`); emits JSON `{ok, error {class,text}, files_in_read_order, sections[{name, options[[k,v]]}], defaults, autosave_found, autosave_tree, warnings, status_raw_config}`. Existing `check.py` and `myload.py` in the Configurator scratch show the open-hook idea.
- `oracle_wrapper.py`: a JSON list of calls `{section, op, option, default, minval, ...}` replayed with the real `ConfigWrapper` and tracker; values, errors, tracker order, `check_unused` verdict.
- `oracle_pins.py`: real `PrinterPins`/`PinResolver` and `board_pins.PrinterBoardAliases`.
- `oracle_save.py`: real `cmd_SAVE_CONFIG` in a temp directory with `time.strftime` injected and `os.rename` observed; compares the resulting files byte for byte and the pending status. `oracle_vars.py`: real `SaveVariables`.
- `cfg_dump` (C++, cluster) reads the same case JSON and writes the same JSON; a Python comparator applies the classes below. Run with `host/tools/jogelab-test.sh --name cfg --target <t> --run '<cmd>'`.

> **Amended 2026-11-26 (config-loader-phase1 plan):** Two facts change this. (1) The cluster has no CPython 3.12.3 (head node 3.13.5, compute node host 3.14.4; compute jobs run in an Alpine rootfs without Python), so the parity oracle runs on the laptop only and expected values travel to the cluster as files. (2) The comparison therefore runs in C++ (a single `cfg_diff` tool, nlohmann/json test-side, the pattern of `ratos_diff` and `gcode_rt_diff`), not in a Python comparator; fuzz cases carry the SHA-256 of Klipper's canonical result instead of the result (a mutated real-chain case is 200 KB of JSON). Python 3.13.5 gave identical output to 3.12.3 on 31 hand cases of section 6 (not exhaustive).
- **L2 whole startup** (feasibility spike inside phase 1): real `klippy.py -i <gcode> -o <out> -d <dict>` (klippy.py:261-298; mcu.py:656-669 `_connect_file`) with the existing SKR 2 dictionary and a small extras module kept in the oracle directory that prints `printer.configfile.settings`, `config` and `warnings` at ready. It would give the true `settings` for every section and the true unknown-section and unknown-option errors. Needs a Python environment with cffi and gcc for `chelper` prepared on the head node (compute nodes have no network; same pattern as the Configurator node environment). Not tried. If it cannot run, the fallback is the schema AST extraction plus instrumented-wrapper traces, and the loss is written in the as-built note. L2 becomes the phase-2 gate for `settings`.

### 15.2 Corpora and exactness classes
Corpora: (1) the 30-file reference set with the oracle's synthetic root and the real 23-file chain; (2) Configurator output: baseline, `variant-extruder-e0`, `variant-hotend-rapido-uhf` (exist under stage2-groundwork), plus at least six new runs from `generate.sh --choices` over `options.json` (sensorless homing, accelerometer `sbc` which adds an include, toolboard which adds a `board_pins` with `mcu:`, filament sensor, the 3-Z board file, 2-pin versus 4-pin fans; feasibility not yet verified), stretch 30; (3) hand-written synthetic cases (committed): every construct of section 6; (4) mutated text, a seeded structure-aware fuzzer plus a byte-level layer, inserting the constructs of section 6: glued, spaced and indented `#`; `;` at column 0, after a space, glued; CRLF, lone CR, BOM, NUL, form feed, `\x1c`, NBSP, U+2028, invalid UTF-8; no final newline; tab and space continuation with blank, `#` and `;` lines inside `aliases:` and `gcode:`; first value empty and non-empty; headers with spaces, case, `[a] junk`, `[b] c]`, `[]`, indented, `[DEFAULT]`, `[a]]`; options with `=` before `:`, empty name, no delimiter, duplicates in one buffer and across files; includes (relative, `../`, absolute, `*`, `?`, `[ab]`, `[!a]`, hidden files, `**`, magic in the directory part, empty glob, directory, missing, self, mutual, diamond, indented, `[include]`, extra spaces, in a continuation, option after include with no header, as last line without newline, 17-deep chain); autosave (valid, corrupt by `\n#*# ` before the header, second header, line without the space, `#*#x`, empty block, header at end without newline, header on line 1, duplicates against the top file and against an include, `;` in autosave lines, `my-opt` names); `board_pins` forms; (5) getter fuzz (ints with underscores, `nan`, `inf`, hex, empty, whitespace, every getter with random bounds, defaults, choices, lists); (6) glob and fnmatch fuzz against CPython on a real directory; (7) SAVE_CONFIG sequences (random `set`/`remove_section` on each corpus configuration); (8) pins (random alias lists and descriptions).

| Class | What | Rule |
|---|---|---|
| E0 exact | merged map (section order, option order, raw strings, `[DEFAULT]`); files-read order; getter results and texts; tracker/settings mechanics; autosave split, strip and merge; SAVE_CONFIG file bytes and conflict/corruption texts; `board_pins` and pin results and texts; save_variables bytes including the `%` failure; `MacroSpec`/`DelayedSpec` equal macros_raw; `config` status tree | byte-equal canonical JSON |
| E1 up to a stated point | texts containing the root path (mapped to a token, the rest compared including `..` and sort order); backup names (injected clock); parsing-error line numbers (buffer-relative, compared as Klipper gives them, true file:line checked separately); `int()`/`float()` of non-ASCII digits and ints beyond int64 (py_num deviation); `repr` of non-ASCII before the table lands; when several errors exist Klipper reports one: the first host error must equal Klipper's, later ones are not compared; for a config Klipper accepts the host has no K-class Error; module-level `settings` of sections replayed from a schema: map equality, order only for sections ported line by line | equal after the named normalisation or containment |
| X not compared | log lines, Python exception class names, tracebacks, timing, resolved pin numbers, host module load order, status of Absent objects, `..` across a mount, symlink and case rules of the file system | none |

### 15.3 The gate that ends phase 1 (all on the cluster, one command `host/tools/cfg_oracle/gate.sh`, which prints the numbers)
- G1. E0 classes: 100% of committed synthetic vectors, the reference set, the oracle root, the baseline plus the two stored variants plus at least six new Configurator variants, with `files_read` order equal.
- G2. Reader fuzz: 100,000 cases for each of two seed sets, zero E0/E1 mismatches; every error text in the catalogue below produced at least 20 times; a case where 3.11 and 3.12 disagree (if 3.11 is available) is listed and excluded.

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** P3: 100,000 cases for the synthetic seed set and 25,000 for the real-chain seed set. One real-chain Klipper load takes 36 ms on the laptop (measured: 5 loads of the baseline, 0.036 s each, 2 cores), so 25,000 cases are about 15 minutes of laptop CPU once, run under `nice`. The mutated-configuration total is therefore 125,000, not 200,000 (section 1).

- G3. 100,000 getter cases, 50,000 glob cases, 20,000 SAVE_CONFIG sequences (including 1,000 pending sets compared against the real `cmd_SAVE_CONFIG`, and Klipper-written blocks loaded by the host and host-written blocks loaded by real configfile.py), 50,000 pin cases, the save_variables vector set: zero mismatches.
- G4. `macro_specs` equals `macros_raw.json` (188 + 5) and the baseline export (189 + 5).
- G5. The pack path gives results identical to the directory path for every case (the same `PackBackend` code the chip will run).
- G6. The `LoadReport` for each corpus classifies every section kind (no unlisted kind); a test fails if a generated set contains a kind absent from the table.
- G7. ASan and UBSan clean on the cluster; a 10-minute libFuzzer run of `ParserCore` and the include stack finds no crash.

> **Amended 2026-11-26 (config-loader-phase1 plan):** The cluster toolchain is the Alpine rootfs with g++ and no clang, so libFuzzer is not available. G7 becomes: ASan and UBSan build of `cfg_tests` and `cfg_diff` under g++ if the rootfs ships libasan and libubsan (probed in the plan's last task), plus a 10-minute run of the in-tree random mutation driver (`cfg_diff fuzzcrash`) under them; the probe result is recorded either way.
- G8. Limits tests produce the specified Errors; peak heap for the baseline with the allocation counter at most 450 KB and per-file transient at most 130 KB; bytes per second recorded.

> **Amended 2026-11-26 (config-loader-phase1 plan):** The counting `operator new` (tools/alloc_count.cpp) may be linked only into tools, never a test program, so the allocation figure comes from `cfg_diff measure`, and the arena's PC chunk allocator must be `operator new` or the counter does not see it.
- G9. Line coverage of `src/cfg` at least 95%; a README lists deviations E1 and the not-compared list; the as-built note `docs/dev/config-loader-as-built.md` exists.
- G10. `git diff` shows no change under `host/src/machine*.cpp`, `host/src/boardcfg.cpp`, `host/src/board_session.cpp`, `firmware/`, other than additive files; `config_ini.cpp` changes only in S2.1 (one test first); CMake only adds targets. A check script refuses licence-sensitive paths (section 14).

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** P2: `config_ini.cpp` is not changed at all in phase 1. The only edits outside additive files are the one `include()` line in `host/CMakeLists.txt`, the target list of `host/tools/jogelab-build.sbatch`, `.gitignore`, and the fetch list of `host/tools/ratos_oracle/fetch_refs.py` with `refs.sha256`.

Catalogue of texts the loader can produce (each has a test; the coverage gate): `Unable to open config file %s`; `Include file '%s' does not exist`; `Recursive include of config file '%s'`; the parsing-error text with line records; `File contains no section headers...`; `Option '%s' in section '%s' must be specified`; `Unable to parse option '%s' in section '%s'`; the four bound texts; `Choice ... is not a valid choice`; `Option ... must have %d elements`; `Section '%s' is not a valid config section`; `Option '%s' is not valid in section '%s'`; the pin texts of section 7; the six SAVE_CONFIG texts plus the conflict text; autosave warnings (`Can't read autosave from config file - autosave state corrupted` and `- modifications after header`, Warn); `Name of section '%s' contains illegal whitespace`; `Unable to parse existing variable file`.

## 16. Phase split, and exactly where phase 1 ends

Each step lands only with its differential green on the cluster, `ph_tests`, `gcode_rt_tests` and `ratos_diff` unchanged in pass count (before this work 13294, 6248, 936 of 936 per macro-runtime-as-built.md), no committed RatOS text, and a paragraph in `docs/dev/config-loader-as-built.md`.

**Phase 1: PC library `ph_cfg` (steps S0-S9)**

| Step | Adds | Compared with Klipper by |
|---|---|---|
| S0a | `cfg_oracle` skeleton, case format, canonical JSON, full-tree fetch, parity-version recording | oracle self-test: `configfile.py` sha equals the pinned manifest |
| S0b | `plan_dump`: runs today's `build_board_plan` over `docs/configs/*.cfg` and the test configs and dumps the plan canonically (reads boardcfg only) | records old behaviour: characterisation golden for phase 2 |
| S0c | L2 feasibility spike (real klippy batch mode with the SKR 2 dictionary) | result recorded either way |
| S1 | `pyrules` (strip, lower, repr, glob, fnmatch, paths), `Vfs`, `DirBackend`, `MemBackend`, reader (R1-R16), `ConfigStore`, limits, `cfg_dump` | L0: merged-tree equality, reader fuzz |
| S2 | autosave find, strip, merge (R17-R19), `Loaded`; S2.1 the one-test fix of `config_set_option` | L0 with Klipper-written blocks from the real `cmd_SAVE_CONFIG`; corruption variants |
| S3 | `ConfigWrapper`, `AccessTracker`, `check_unused` with a pluggable section registry, deprecations (R20-R25) | L1 getter vectors |
| S4 | `PinSpace`, `PinResolver`, `BoardAliases`; read `stepper.py` sharing and msgproto's enumeration error first | L1 against pins.py and board_pins.py |
| S5 | `LoadReport`, section policy table and classifier, `usable_*` | corpus classification; K-class errors equal on mutated chains where L2 runs |
| S6 | `PackBackend`, RPK1 reader, `ratos_pack.py`, overlay mount | G5 identical results |
| S7 | `macro_specs`/`DelayedSpec`, `ConfigSnapshot` as plain C++ with JSON dump | macros_raw equality; `config` tree vs oracle |
| S8 | `AutoSave`, `SavePlan`, apply over `FileSink` | L1 byte equality |
| S9 | `VariablesFile` | L1 vs real `SaveVariables` |

> **Amended 2026-11-26 (config-loader-phase1 plan, task 1):** P2: S2.1 is no longer part of S2 (moved to phase 3); phase 1 does not touch `config_ini.cpp`.

**Phase 1 ends** when G1-G10 pass on the cluster at tag `ph_cfg-p1`. It contains the library, the pack reader and builder, the policy table and the full oracle, fuzz and gate. It contains **no** module schemas beyond what tests need (`gcode_macro`, `delayed_gcode`, `board_pins`, `mcu`, `save_variables`), no lazy kjinja views, no `LegacySection` adapter, no change to `machine.cpp`, `boardcfg.cpp`, `board_session.cpp` or `firmware/`, no flash file system, no partition change, no HTTP endpoint.

Interfaces phase 1 leaves, with their later users:

| Interface | Later user |
|---|---|
| `FileSource`, `FileSink`, `Vfs` mount table | `LfsBackend` and `FlashPackReadFn` (phase 3) |
| `Loaded`, `ConfigStore`, `ConfigWrapper`, `AccessTracker`, `ConfigError` | `LegacySection` facade, then module migration (phases 2 and 3) |
| `PinSpace`, `PinResolver`, `BoardAliases` | `build_config_plan` and V0 checks (phase 3), V1 cache |
| `LoadReport`, `KindInfo` table, `startable()` | board-session gate (phase 3), `printer.skipper_config` |
| `AutoSave`, `SavePlan` | UI and the 11 `config_set_option` callers (phase 3) |
| `ConfigSnapshot` | lazy status views and `StatusRegistry` wiring (phase 2) |
| `macro_specs` | `MacroStore::load_macro`/`load_delayed` wiring (macro-runtime wiring plan) |
| `VariablesFile` | `SAVE_VARIABLE` command path |

**Phase 2 (PC):** schema generator and content (AST scan, reviewed, with `when` predicates), L2 as gate for `settings`, `LegacySection` facade and `Config::parse` via `MemBackend`, lazy status views and the mutation-safety test, pin-name universe for the SKR 2.
**Phase 3 (firmware):** `skipper16` tier and one USB flash, vendored LittleFS, `FlashVfs` backends, upload endpoints and staged push, boot recovery, `FlashGate`, SAVE_CONFIG UI, `build_config_plan`/`bind_to_board` split, limits measured on the board (time, heap, stack), exceptions on in the firmware if not already.
**Phase 4:** bindings UI, substitutions, option-policy completion, remaining kinds, the macro reference scan.

## 17. Still uncertain (nobody verified), and how to settle each

| # | Fact | How to settle |
|---|---|---|
| U1 | Python version differences in `configparser._read` (3.13 changed rules; 3.11 untested); only 3.12.3 was read and run | run the oracle on 3.11 and 3.13 on the cluster; record version in goldens; exclude disagreements |
| U2 | Unicode: Python's `lower()` and `repr`/`isprintable` for non-ASCII; Unicode DB versions differ between Pythons | generate tables from the pinned CPython; test against a Unicode corpus; until then D7 refusal |
| U3 | `fnmatch.translate`, `glob` internals, `os.path.abspath/normpath` were not read | read them in S1; fuzz against CPython (G3) |
| U4 | Whether real klippy batch mode (`-i/-o/-d`) with the SKR 2 dictionary runs under the cluster rootfs (cffi, chelper C build, pinned requirements) | S0c spike |
| U5 | Whether kjinja lazy native objects give Undefined semantics, iteration order and mutation failure that templates need | phase-2 spike with a template that calls `update`, `pop`, `setdefault`, `append`, iterates, and tests `is defined` |
| U6 | `stepper.py` endstop sharing and `msgproto`'s enumeration error text were not read (only `stepper.py:243-245` seen) | fetch and read at the pin in S4 before writing vectors |
| U7 | Flash writes stalling the cache and PSRAM on the S3; time of a 4 KB erase; effect on the link task | measure on the board in phase 3 with the printer link running; QEMU cannot show it |
| U8 | `joltwallet/littlefs` version, licence, RAM caches, mount time, atomic-rename behaviour under power loss | read its repository; power-cut test with a fault-injecting `FileSink` on the PC and a real cut on the board |
| U9 | `esp_partition_mmap` and octal PSRAM window sharing | measure; not needed for correctness |
| U10 | Whether a 16 MB header on the owner's board boots with the new table (owner says 16 MB; bootloader flash-size check not run); whether the board's flash chip really is 16 MB | owner flashes `skipper16` once; read flash id with the existing tools |
| U11 | All memory and time figures (arena 215 to 240 KB, parse 0.1 to 0.4 s, status 300 to 350 KB) are estimates from byte counts | PC allocation counter in G8; board measurement in phase 3 |
| U12 | Which Configurator choices generate (only extruder slot and hotend variants were run); the extruder connector (E1 vs E0) and hotend model are the owner's facts | run `generate.sh --choices` for each; ask the owner |
| U13 | Whether the full set of 35 non-macro kinds' option lists (schema) can be extracted reliably; only `gcode_macro`, `delayed_gcode`, `save_variables`, `idle_timeout` and `board_pins` getters were read by me | S5 AST extraction, gated by L2 |
| U14 | Klipper start-up beyond configuration (`pins` alias resolution against the real pin list, probe pin validation, extras) | out of scope for the loader; L2 covers it only where it runs |
| U15 | Firmware exception setting for code compiled outside `ph_gcode_rt` | check the firmware CMake when the macro runtime lands |

## 18. Decisions for the owner

| # | Decision | Recommendation |
|---|---|---|
| O1 | May the board be reflashed once over USB with a new bootloader, 16 MB flash setting and partition table (OTA cannot do it)? Without it the upper 8 MB is unusable and the tree would have to take space from the gcode partition | Yes. The first 8 MB keep their offsets, and one flash is a one-time cost |
| O2 | Is the extruder connector on the SKR 2 E0 or E1 and which hotend is fitted (the Configurator defaults are guesses)? | Tell us; the test corpus uses both until then |
| O3 | Approve or change the section and option dispositions of section 11.2, especially `idle_timeout`, `ratos_homing`, `ratos`, `pause_resume`, `virtual_sdcard`, `skew_correction` (Block until ported), and Warn for `adxl345`, `gcode_shell_command`, `resonance_generator` | Approve as proposed: every Block is a safety call that default-deny makes in your favour, and the override list lets you waive one explicitly |
| O4 | Should the control board's temperature sensor and the host temperature sensor be substituted or dropped? | Control board sensor: implement later (it is a real sensor on the board; today it is a plan error). Host sensor: drop explicitly with a Warn (no Linux host exists) |
| O5 | How many `printer.cfg` backups to keep on flash (Klipper keeps all) | 10 |
| O6 | Backup name when no clock is set | `-seq000123` in the same width, shown in the UI |
| O7 | Should `SAVE=1` style commands (SET_TMC_CURRENT, SET_ROTATION_DISTANCE, SET_STALLGUARD, shaper and pressure-advance saves) write Klipper's autosave block instead of editing your own lines? | Yes, in phase 3. It is what Klipper does, it works when the option lives in an included file, and the include-conflict rule protects you; visible effect: your original lines are commented out |
| O8 | Who regenerates RatOS's Configurator files: laptop script then upload, or manual upload only? | Laptop script (`ratos_pack.py` plus the existing `generate.sh`); a C++ Configurator is not worth building |
| O9 | A `RatOS.cfg` that does not match its recorded hash or tree commit: Warn or Error? | Warn, shown prominently |
| O10 | Whether to upload one tree file overlay (an edited tree file) | No: keeps "exactly the pin" provable; use `printer.cfg` overrides |
| O11 | Commit the SKR 2 pin-name list (names only, derived from the dictionary) or keep it local? | Commit the plain name list (it is Klipper data, not RatOS text); keep the dictionary itself as today |
| O12 | The Python version to match | CPython 3.12.3, recorded in goldens; no input needed unless you want another |
