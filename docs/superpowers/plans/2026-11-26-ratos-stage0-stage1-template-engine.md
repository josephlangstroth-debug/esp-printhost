# RatOS on the ESP: Stage 0 base and Stage 1 template engine Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Put Gemini's work on a safe, reproducible branch, and prove on the PC that a C++ template engine renders all 198 real RatOS V-Minion macros exactly as Klipper's Jinja2 does.

**Architecture:** The portable host (`host/`) gains a vendored Jinja engine (`host/third_party/kjinja`, from llama.cpp `common/jinja`, MIT) retargeted to Klipper's delimiters. A Python oracle renders every macro through Klipper's real `gcode_macro.py` with real Jinja2 and writes golden cases; a C++ tool renders the same cases and reports a scoreboard. Engine gaps are closed one at a time until the scoreboard is 100%.

**Tech Stack:** C++17 (CMake, `-Wall -Wextra -Werror`), Python 3.12 + Jinja2 in a venv, Slurm on jogelab for every compile.

**Spec:** `docs/superpowers/specs/2026-11-26-ratos-on-esp-design.md` (sections 2, 3 and Stages 0-1). Evidence: `/home/joseph/klipper-esp32-full/research-2026-11-26/`.

## Global Constraints

- Branch `ratos-on-esp` in `/home/joseph/klipper-esp32-full/esp-printhost`. Commits are local only. Never push.
- Commit with `git -c user.name="Joseph Langstroth" -c user.email="254344668+josephlangstroth-debug@users.noreply.github.com" commit`, message ending `Co-Authored-By: Claude Fable 5.2 <noreply@anthropic.com>`.
- The home Wi-Fi password must never appear in a tracked file, a commit, a log, or any output. Check by count only.
- No compiles on the laptop. Every C/C++ build and test run goes through `host/tools/jogelab-test.sh` (Task 2). Python scripts and git run on the laptop.
- Do not open `/dev/ttyACM0`. Do not flash. No firmware builds in this plan.
- RatOS files (Rat-OS/RatOS-configurator `configuration/`: no licence file; only its Python extensions carry GPLv3 headers) are never committed, and neither is anything generated from their text. `host/test/ratos/ref/` (fetched files) and `host/test/ratos/golden/` (macro dump, contexts, rendered cases) are gitignored. Committed instead: `host/tools/ratos_oracle/refs.sha256` and `golden.sha256`. `python3 host/tools/ratos_oracle/make_golden.py` rebuilds both directories deterministically from the pinned commits.
- `ph_tests` stays green at every commit. A test that fails only because of a known engine gap is compiled under `#if KJ_KNOWN_GAPS` (off by default) with a `// GAP:` comment.
- Pinned sources: RatOS-configurator `9a820c035a4f112a5c78087ab343b5523be62831`; Rat-OS/klipper `2817b348` (branch `ratos/v2.1.x`); llama.cpp `28148b5f0666`.
- Klipper's Jinja environment is `jinja2.Environment('{%', '%}', '{', '}')`: single braces for expressions.
- Third-party code keeps its own licence header and lives under `host/third_party/`; it is compiled with warnings relaxed, never with `-Werror`.
- New first-party files carry `// SPDX-License-Identifier: GPL-3.0-only`.

## Review Focus

1. A macro whose output differs only in number formatting (`1.0` vs `1`, `0.30000000000000004`, banker's rounding in `|round`): Python's `str()` and `round()` rules are the standard, to the last digit.
2. A lookup of a printer object or key that does not exist: must become Jinja `Undefined`, and `|default(x)` must then apply, exactly as with Klipper's `GetStatusWrapper`.
3. `{` and `}` inside string literals and nested dict/list literals inside an expression: the expression must end at the matching brace, not the first `}`.
4. A macro that calls `action_raise_error`: the render must stop with that message, and text rendered before the call must not be emitted.
5. Integer versus float division and modulo with negative numbers (`//`, `%`, `/`): Python semantics, not C++.

Each of these gets a named test in Task 5 (`test_kjinja.cpp`) in addition to whatever the scoreboard finds.

---

### Task 1: Branch, credentials out of source, baseline commit

**Files:**
- Modify: `firmware/esp32s3/main/settings.c:24-25`, `.gitignore`
- Create: `firmware/esp32s3/main/wifi_secrets.h` (gitignored, holds the two literals moved out of settings.c), `firmware/esp32s3/main/wifi_secrets.example.h`
- Create: `firmware/esp32s3/components/klipper/KLIPPER_COMMIT`, `firmware/esp32s3/components/klipper/klipper-local.patch`, `firmware/esp32s3/components/klipper/fetch_klipper.sh`

**Interfaces:**
- Produces: branch `ratos-on-esp`; macros `SF_DEFAULT_STA_SSID` / `SF_DEFAULT_STA_PASS` (default `""`); a tree with no untracked source except gitignored paths.

- [ ] **Step 1:** `git switch -c ratos-on-esp`.
- [ ] **Step 2:** Move the SSID and password literals from `settings.c` into `wifi_secrets.h` as `#define SF_DEFAULT_STA_SSID "..."` / `#define SF_DEFAULT_STA_PASS "..."` with a script that never prints them. In `settings.c` include the header under `#if __has_include("wifi_secrets.h")`, define both macros as `""` when absent, and use them in the two `strlcpy` calls. Add `wifi_secrets.h` to `.gitignore`. Write `wifi_secrets.example.h` with empty strings.
- [ ] **Step 3:** Make `components/klipper/klipper/` reproducible instead of tracked: write its upstream URL and commit (`6cd174208bd9bbd51dc0d519a26661fb926d038a`, from `klipper_esp32/.gitmodules`) to `KLIPPER_COMMIT`; generate `klipper-local.patch` with `diff -ruN` against `/home/joseph/klipper-esp32-full/klipper_esp32/components/klipper/klipper` (exclude `.git`, `out`, `__pycache__`, `*.pyc`); write `fetch_klipper.sh` (clone at the commit, apply the patch); add `firmware/esp32s3/components/klipper/klipper/` to `.gitignore`.
- [ ] **Step 4: Verify.** `git add -A`, then: `git diff --cached | grep -c <password>` prints 0 (count only); `git status --short | grep -v '^A\|^M'` is empty; `git diff --cached --stat | tail -1` shows the staged size is under 1 MB.
- [ ] **Step 5: Commit** "Baseline: Gemini's uncommitted work (0.1.0-ratos); Wi-Fi credentials moved out of source".

### Task 2: Host builds and tests on jogelab

**Files:**
- Create: `host/tools/jogelab-test.sh`, `host/tools/jogelab-build.sbatch`

**Interfaces:**
- Produces: `host/tools/jogelab-test.sh [--name NAME] [--target TGT ...] [--run "CMD"]`. It rsyncs `host/` and `firmware/esp32s3/components/ktft_oled/` to `/shared/home/hpc/ratos-esp/NAME/` (default NAME `main`), submits the sbatch on partition `fast`, waits with a `sacct` loop, prints the last 60 log lines and exits with the job's status. With no `--target` it builds the test programs (`ph_tests ph_tests_fixed oled_tests bench_gcode`; the two serial-port tools need glibc) and runs `ctest`. `--run "CMD"` runs CMD in the build directory after the build, with `$HOSTSRC` set to the `host/` sources; its output is printed. It also copies `docs/configs` and `docs/bench`, which the tests read.

- [ ] **Step 1:** Write the sbatch following the rootless pattern in `/mnt/nas/_joge_verify/flo-display-fix/jogelab-build.sbatch` (Alpine minirootfs under bwrap, `apk add build-base cmake zlib-dev`), cached in `/shared/home/hpc/ratos-esp/rootfs/` so setup runs once. Build in `/tmp`, `cmake --build -j16`.
- [ ] **Step 2:** Write `jogelab-test.sh`.
- [ ] **Step 3: Verify.** `host/tools/jogelab-test.sh` on the Task 1 commit prints `1922 passed, 0 failed` for `ph_tests` (the count from Gemini's last run) and exits 0. If musl's headers trip `-Werror`, switch the rootfs to a glibc one rather than weakening flags, and record which in the script header.
- [ ] **Step 4: Commit** "Run host builds and tests on the jogelab cluster".

### Task 3: Reference fetcher and the Jinja2 oracle

**Files:**
- Create: `host/tools/ratos_oracle/fetch_refs.py`, `host/tools/ratos_oracle/refs.sha256`, `host/tools/ratos_oracle/oracle.py`, `host/tools/ratos_oracle/contexts.py`, `host/tools/ratos_oracle/README.md`
- Create (generated, gitignored): `host/test/ratos/golden/cases.jsonl`, `host/test/ratos/golden/ctx_cold.json`, `ctx_ready.json`, `ctx_printing.json`, `host/test/ratos/golden/macros.json`
- Modify: `.gitignore` (add `host/test/ratos/ref/`, `host/tools/ratos_oracle/.venv/`)

**Interfaces:**
- Produces `macros.json`: `{"<macro name upper-case>": {"gcode": "<template text exactly as Klipper passes it to Jinja>", "variables": {name: <json value>}, "rename_existing": str|null, "file": str}}` for all 198 `[gcode_macro]` sections plus the 5 `[delayed_gcode]` templates under the key `"delayed_gcode <name>"`.
- Produces `ctx_*.json`: one fully materialised `printer` object each (plain nested JSON; every `gcode_macro X` object with its variables; `configfile.config` and `configfile.settings`; `fastconfig`; `toolhead`, `gcode_move`, `extruder`, `heater_bed`, `fan`, `probe`, `print_stats`, `pause_resume`, `virtual_sdcard`, `webhooks`, `idle_timeout`, `ratos`, `named_offsets`, `save_variables`, `bed_mesh`).
- Produces `cases.jsonl`, one JSON object per line: `{"id": str, "macro": str, "ctx": "cold"|"ready"|"printing", "params": {UPPER: str}, "rawparams": str, "ok": bool, "out": str, "error": str, "actions": [[name, arg], ...]}`. `out` is the rendered text when `ok`; `error` is the exception message when not; `actions` lists `action_respond_info`, `action_raise_error`, `action_emergency_stop`, `action_call_remote_method` calls in order.

- [ ] **Step 1:** `fetch_refs.py` downloads, through `gh api`, the V-Minion + SKR 2 (429) file set listed in `/home/joseph/klipper-esp32-full/research-2026-11-26/ratos-vminion-skr2-config-set/` at the pinned RatOS-configurator commit into `host/test/ratos/ref/config/`, and `klippy/extras/gcode_macro.py` plus `klippy/configfile.py` at the pinned Rat-OS/klipper commit into `host/test/ratos/ref/klippy/`. It writes or verifies `refs.sha256`. Report what licence, if any, the RatOS files carry.
- [ ] **Step 2:** Create the venv with the Jinja2 version pinned in the fork's `scripts/klippy-requirements.txt`. If that version cannot install on Python 3.12, use the newest 3.1.x and record both versions in `README.md`.
- [ ] **Step 3:** `oracle.py` reads the config with Klipper's own include and comment rules, and renders through the real `gcode_macro.py` template classes with a mock printer, so the Jinja environment and the `action_*` functions are Klipper's, not a copy. `printer` lookups of a missing object must raise as `GetStatusWrapper` does.
- [ ] **Step 4:** `contexts.py` builds the three contexts. `cold`: nothing homed, heaters at 21 C with target 0, not printing. `ready`: all axes homed at X90 Y90 Z10, extruder 215/215, bed 60/60, idle. `printing`: as `ready`, `print_stats.state = "printing"`, `virtual_sdcard.is_active = true`, `pause_resume.is_paused = false`. Static parts come from the real config files; `settings` values are typed int, then float, then string.
- [ ] **Step 5:** Case generation. For every macro and every context: one case with no parameters, and one with every `params.NAME` the template mentions set to a plausible value (`1` for names the template passes to `|int`, `1.5` for `|float`, the lower-case name otherwise). Add hand-written cases for `START_PRINT`, `END_PRINT`, `PAUSE`, `RESUME`, `CANCEL_PRINT`, `LOAD_FILAMENT`, `UNLOAD_FILAMENT`, `G28`, `BED_MESH_CALIBRATE`, `M104`, `M109`, `M140`, `M190`, `SET_HEATER_TEMPERATURE` with the parameters a slicer sends.
- [ ] **Step 6: Verify.** `python3 -I host/tools/ratos_oracle/oracle.py --check` exits 0 and prints: macro count 198 (+5 delayed), case count, and how many cases are `ok` versus error. At least 90% of no-parameter `ready` cases must be `ok`; list the rest with their errors in `README.md` (they are either real `action_raise_error` paths or a context gap to fix).
- [ ] **Step 7: Commit** "RatOS macro oracle: golden renders from Klipper's own Jinja2 path".

### Task 4: Vendor the engine and retarget its delimiters

**Files:**
- Create: `host/third_party/kjinja/{lexer.h,lexer.cpp,parser.h,parser.cpp,runtime.h,runtime.cpp,value.h,value.cpp,string.h,string.cpp,utils.h,LICENSE,VENDORED.md}`, `host/third_party/kjinja/unicode_min.h`
- Create: `host/test/test_kjinja.cpp`
- Modify: `host/CMakeLists.txt` (PC build only: static library `ph_kjinja` without `-Werror`; `test_kjinja.cpp` added to `ph_tests` and `ph_tests_fixed`, which link `ph_kjinja`), `host/test/check.h` (declare `void test_kjinja();`), `host/test/test_main.cpp` (call it)

**Interfaces:**
- Produces: the engine's own API unchanged (`jinja::lexer`, `jinja::parser`, `jinja::runtime`, `jinja::value`), plus `host/third_party/kjinja/kjinja.h` declaring
  `struct KjResult { bool ok; std::string out; std::string error; };`
  `KjResult kj_render(const std::string& tmpl, const jinja::value& globals);`
  where `globals` is an object value whose members become template globals. `VENDORED.md` records the upstream commit and every local change.

- [ ] **Step 1: Write the failing tests** in `test_kjinja.cpp`, each `CHECK(kj_render(T, G).out == E)`:
  `"G1 X{x} Y{y}"` with x=1,y=2 gives `"G1 X1 Y2"`; `"{% if a %}A{% else %}B{% endif %}"` with a=false gives `"B"`; `"{% set v = 2 * 3 %}{v}"` gives `"6"`; `"{'a}b'}"` gives `"a}b"`; `"{ {'k': 1}['k'] }"` gives `"1"`; `"{# note #}X"` gives `"X"`; `"{missing|default(5)}"` gives `"5"`; `"{7 // 2} {-7 // 2} {-7 % 3} {7 / 2}"` gives `"3 -4 2 3.5"`; `"{1.0} {0.1 + 0.2} {2.5|round} {3.5|round} {1.25|round(1)}"` gives `"1.0 0.30000000000000004 2.0 4.0 1.2"`.
- [ ] **Step 2:** Run `host/tools/jogelab-test.sh`; expect a build failure (no `kjinja.h`).
- [ ] **Step 3:** Vendor the eleven files at the pinned commit (omit `caps.*`), replace the `unicode.h` and `json.h` dependencies with `unicode_min.h` (the one UTF-8 encode helper it uses) and nothing, and retarget the lexer to `{% %}`, `{# #}` and `{ }` with a brace-depth and string-aware scan for the expression close.
- [ ] **Step 4:** Implement `kj_render`.
- [ ] **Step 5:** Run `host/tools/jogelab-test.sh`. The delimiter tests must pass. Tests that fail for Python-semantics reasons stay in the file marked with a `// GAP:` comment and a line in `VENDORED.md`; they are Task 6's first inputs. `ph_tests` must otherwise still report every pre-existing test passing.
- [ ] **Step 6: Commit** "Vendor llama.cpp's Jinja engine as kjinja, retargeted to Klipper delimiters".

### Task 5: The differential tool and the first scoreboard

**Files:**
- Create: `host/tools/ratos_diff.cpp`, `host/third_party/nlohmann/json.hpp` (MIT, single header, PC tools only), `docs/dev/ratos-template-scoreboard.md`
- Modify: `host/CMakeLists.txt` (executable `ratos_diff` linking `ph_kjinja`; not in `ctest` yet), `host/test/test_kjinja.cpp` (the five Review Focus tests)

**Interfaces:**
- Consumes: `kj_render` (Task 4); `cases.jsonl`, `ctx_*.json`, `macros.json` (Task 3).
- Produces: `ratos_diff <golden-dir> [--macro NAME] [--show N]`. For each case it builds globals `printer`, `params`, `rawparams`, the macro's own variables, and the `action_*` functions (recording calls; `action_raise_error` aborts the render), renders, and compares `ok`, `out` or `error`, and `actions` with the golden. It prints `cases N  match M  mismatch K`, then mismatches grouped by cause (parse error message, runtime error message, or "output differs"), each with a count and the first N examples as a unified diff. Exit 0 only when K is 0.

- [ ] **Step 1:** Add the five Review Focus tests to `test_kjinja.cpp` (they may fail; mark `// GAP:` as in Task 4).
- [ ] **Step 2:** Write `ratos_diff.cpp`.
- [ ] **Step 3:** `host/tools/jogelab-test.sh --target ratos_diff --run './ratos_diff $HOSTSRC/test/ratos/golden --show 3'`; save the output.
- [ ] **Step 4:** Write `docs/dev/ratos-template-scoreboard.md`: date, commit, the three numbers, and the grouped causes ranked by case count. This is the measurement Stage 1 was for.
- [ ] **Step 5: Commit** "ratos_diff: first scoreboard of kjinja against Klipper's Jinja2".

### Task 6: Close the gaps until the scoreboard is 100%

**Files:**
- Modify: `host/third_party/kjinja/*` (each change listed in `VENDORED.md`), `host/test/test_kjinja.cpp`, `docs/dev/ratos-template-scoreboard.md`, `host/CMakeLists.txt` (add `ratos_diff` to `ctest` at the end)

- [ ] **Step 1:** Take the cause with the most cases from the scoreboard.
- [ ] **Step 2:** Write the smallest template that reproduces it as a failing `CHECK` in `test_kjinja.cpp`, with the expected string taken from the Python oracle (`oracle.py --eval '<template>' --ctx ready` prints it).
- [ ] **Step 3:** Fix the engine. Python is the standard: number formatting as `str()`/`repr()`, `round()` to even, `%` string formatting, `dict` and `str` methods the macros call (`is_integer`, `pop`, `format`, `split`, `__setitem__`), `|pprint`, lazy `printer` lookups.
- [ ] **Step 4:** `host/tools/jogelab-test.sh --target ratos_diff --target ph_tests --run './ph_tests | tail -1; ./ratos_diff $HOSTSRC/test/ratos/golden'`; the match count must go up and no unit test may regress. Append one line to the scoreboard file.
- [ ] **Step 5: Commit** one cause per commit.
- [ ] **Step 6:** Repeat from Step 1 until `mismatch 0`. Then add `ratos_diff` to `ctest`, run the full suite once more, and commit "kjinja renders all RatOS V-Minion macros identically to Klipper".

If a cause cannot be closed in the vendored engine without rewriting its value model, stop and record it in the scoreboard file with the evidence; that is the signal to switch to the fallback (a purpose-built engine) rather than to bend the tests.

## Out of this plan

The macro runtime inside `Machine` (parameters, `SET_GCODE_VARIABLE`, `rename_existing`, nesting, `[delayed_gcode]`, saved variables), removal of Gemini's imitation macros and config, the 16 MB partition table, and the firmware build on jogelab each get their own plan once Task 6 fixes the engine's value and context API.
