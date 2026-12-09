# Stage 2 Plan 3, wrt track (S and T writers, chelper tape seam, configfile status and set)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the S record writer, the tape T writer and its chelper seam, and the `ConfigFileObject` status, `set` and `remove_section`.

**Architecture:** `TapeLog` is defined inline in `chan_t.h` and written by the facade and by explicit rows of `mcu`; the S record is one `Printer::write_s_record` over `StatusVal` providers; `ConfigFileObject` keeps Python's copy-on-write autosave state. The whole track is the A-set.

**Tech Stack:** C++17 and C (CMake, Ninja, g++ 15 on Alpine musl and glibc x86-64), the in-repo test registry `kc_p4_tests`, Python 3.12.3 in the noble sandbox (Klipper 2817b348, `kc_ref`, `kc_cmp`, the fuzz generators), POSIX sh and bash gate scripts, Slurm on the jogelab cluster

**Spec:** `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/specs/2026-12-02-stage2-klippy-core-design.md`

**Contract:** `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` (binding: read the sections each task names; its last section, "Changes after the plan authors", amends older text and wins)

**Overview:** `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/plans/2026-12-08-stage2-plan3-overview.md` (its Review Focus and Execution order bind every task here)

## Global Constraints

- Reference: unmodified Rat-OS/klipper commit `2817b348e23c779b68ae5f27f2b9b9af8cfcf0da` (2817b348), CPython 3.12.3, glibc 2.39. Starting point: branch `stage2-core` at `e9b1430` (plans 1 and 2 built: G0-G4 and GCH PASS) plus the plan documents (the contract copy and the sixteen plan files, docs only); Task 0 checks it. Guard base commit: `fb5598c915cec2201e7def9e8326fbfbd927e60f`, stored in `host/tools/kc_base_commit`; guards diff against it, never against `git merge-base`.
- Pass rule (spec 5.1): per class, payload bytes and `minclock`/`reqclock` equal and exact order within each class; classes C, S, T[n], D[oid], X[oid]; no cross-queue order claimed; allow-list empty on the main MCU (channel K only, at most 5 entries, each with `removed_by`).
- G5 compares (D2): M-channel classes S, D[oid] and C (all classes present), the tape T, and the status channel S projected with `--s-objects toolhead,gcode_move,extruder` (the framing fields `i`, `cmd`, `pt`, `cpos` of every S line stay); G6 for `h01`-`h10` the same plus `query_endstops`, and for `h07`-`h10` also `probe` (D31: `PrinterProbe::get_status` exact by G6), the T[n] classes among all classes; G7 for `p01`-`p12` the G5 list plus `bed_mesh`, with `probe` for `p01`, `cfg` for `p09` (D28) and `exclude_object` for `p12`. The verdict line is exactly `kc_cmp: PASS channels=m,t,s classes=<the classes present> s-objects=<list>`. E and K are not compared before G10; each compare stage prints one `[info]` K summary line that never decides (D32).
- Corpus after the one re-key (D3): 74 scenarios (`c00`-`c04`, `m01`-`m40`, `h01`-`h10`, `p01`-`p12`, `w1` and its six variants), 882 manifest keys, six `.kcfg` configs; G4 still checks the config phase of all 74 (`kc_cmp: PASS channels=m,e,k,cfg,obj classes=C cut=config`, `c00`-`c04` and `w1*` stay at `--cut config`, D6); fuzz (D4, D26): 1,000 moves programs `fm<seed:04d>` for G5 and 1,000 surface programs `fs<seed:04d>` for G7, regenerated from pinned Klipper at every gate run, splitmix64, `PROGRAMS = 1000`, `DROPPED_SEEDS` final after Task 0 and pinned in `lib.sh`.
- Reference facts that stay: `allocate_oids count=29` and `finalize_config crc=942140474` (owner chain, SKR 2 dictionary); `m01` (`bare1.kcfg`) has 98 settings entries, 36 `load_object` rows, 16 oids, 21 class-C lines and 88 tape rows before `READY`; the old suites keep their floors (`ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` 936, `gcode_rt_diff --synthetic` 106, `cfg_tests` 34169, `Total Tests: 9`).
- Numeric flags on every kc target: `-O2 -ffp-contract=off -fno-fast-math`; never `-ffast-math`, `-mfma`, `-march=native`, `-flto` (except the `KC_CHELPER_LTO` twin build); no x87, no `long double`, no `float` in `ph::kc`; Python floats are IEEE binary64, one rounding per operation, left to right.
- CLUSTER ONLY. The owner: "always use the cluster for this kind of work. thats why i put it together". Every compile, test, reference run, Python run and batch job runs on the jogelab cluster over all capable nodes, never on the 2-core laptop: C++ through `host/tools/jogelab-test.sh` (the gates use `kc_jt`), Klipper and `kc_ref` through `host/tools/kc_ref/kc_noble.sh` (and `host/tools/kc_ref/kc_ref_all.sh`), single Python jobs through `/home/joseph/klipper-esp32-full/tools/jogelab-py.sh`, line-per-item batches through `/home/joseph/klipper-esp32-full/tools/jogelab-shard.sh`; `kc_run` runs only on `jogelab-vm`.
- The laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash` self-tests that compile nothing (`test_gate.sh`, `test_check_paths.sh`, `bash -n`, `sh -n`) and text filters (`sed`, `awk`, `cmp`, `diff`, `sort`, `comm`, `wc`, `sha256sum`, `tr`, `cut`); never `python` (not even a bare `python3` or `python3 --version`), `cmake`, `ninja`, `gcc`, `g++` or a test executable. In shells write `command grep` (grep is aliased to ugrep).
- Every task step that compiles or runs something names its cluster tool and its job name; job names start with the track prefix `s2-p4-<track>-` (`base`, `run`, `wrt`, `mva`, `mvk`, `mve`, `gcm`, `mod`, `mcu`, `sta`, `hom`, `msh`, `num`, `gate`; a measurement that is not part of a gate uses `s2-p4-<track>-meas-<what>`; the merged tree uses `s2-m-`). A job name selects a separate source copy and build directory on the cluster, and a node is reused (for an incremental build) only for the same name, so the `UT <n> <filter>` shorthand of a track's unit runs and its plan 2 regression shorthands `UP <n> <filter>` and `UM <n>` use ONE stable name per track, `s2-p4-<track>-ut` (the step number `<n>` is a label in the plan, not part of the name; `UP` and `UM` differ from `UT` only in `--target kc_p3_tests`, which stays incremental on the same name), and distinct names are kept only for runs that must go in parallel. A run string passed to `jogelab-test.sh --run` or `kc_jt` holds no single quote (use double quotes inside).
- Secrets: never open, read, grep or print `firmware/esp32s3/main/wifi_secrets.h`, the Wi-Fi lines of `settings.c`, or anything under `/mnt/nas/klipper-esp32-backup-20261126/`; no task touches them.
- The only planned download is the glibc 2.39 trig sources of `num` (contract D7, Q1): the step is marked **Download: needs the owner's yes before running.** and stops when the sources are not found; no task adds another.
- Never push. Commits are local only, on the track's own branch; `ratos-on-esp` is never touched; only the controller creates branches and worktrees and performs merges, syncs, exchanges and hand-offs (merge commits, never a rebase). No flashing; never open `/dev/ttyACM0`.
- RatOS config or macro text, and anything generated from it, is never committed or quoted (names of macros, options and commands are allowed where an interface needs them); all scenario G-code, `.kcfg` files and fuzz output are invented; plan 2's contract rule 4 (marker words), rule 6 (guard words in kc code and comments; plan 3 adds the RTTI ratchet: `dynamic_cast` and `dynamic_pointer_cast` code lines in `host/src/kc` and `host/include/ph/kc` must not exceed the literal of `kc_check_paths.sh`, 14 at `e9b1430`, 10 after `mvk`, 9 after `hom`, and new code reaches a derived class through `as_endstop()` or another virtual accessor) and rule 7 (privacy: no personal name other than "the owner", no LAN address, no Wi-Fi name, no e-mail address) hold for every committed file and every code text in this plan.
- Exit code 77 (a skipped test) counts as a failure in every gate and every task step; a stale reference is a FAIL, never a skip; a stage that prints no `[ok]` line fails; an `[info]` line is neither.
- Gate verdicts are taken on a clean committed tree (the shared stage `paths` fails on any uncommitted change and reads HEAD); after a docs-only or empty commit rerun only the `paths` stage of the gate.
- Test names obey contract 3.7: `<token><unit>_<behaviour>` with one of the twelve tokens `p4t0_ p4run_ p4wrt_ p4mva_ p4mvk_ p4mve_ p4gcm_ p4mod_ p4mcu_ p4sta_ p4hom_ p4msh_` exactly once, at position 0 (the `num` tests are `pynum_trig_*`, `pynum_isclose_*`, `pynum_angle_*` in `kc_p1_tests`); every helper of a file under `host/test/kc/p4/` sits in an anonymous namespace, except `McuTestAccess` (contract Changes 42); a test run passes only with `<n> passed, 0 failed, 0 skipped`, n > 0 and n equal to the number of listed names with that token.
- Interfaces and files: every name, path, signature, CLI flag, output line and exit code of the contract copy is binding; a task that must change one stops and reports it to the controller; no two tracks edit one file (contract 3); the contract's last section, "Changes after the plan authors", amends older text and wins.
- Style of new files: new C and C++ sources and headers start with `// SPDX-License-Identifier: GPL-3.0-only`; shell and cmake files carry it as a `#` comment on the second line (the first after a shebang) or the first line; `kc_path_exceptions.txt`, JSON and text data files carry none; `#pragma once` in headers, namespace `ph::kc` (`ph::kc::chan` for the channel writers), builds under `-Wall -Wextra -Werror`, ESP-portable except where the contract says "PC only" (`src/kc/run/*`).
- Constructors and shells (plan 2 D2, plan 3 D10): handler bodies that run inside the config phase are real; a unit that plan 3 does not port, and every live branch that cannot be ported (rule 11), is a `NotPortedError("<Class.method>", <plan>)` shell naming plan 4 or 5, never a silent omission; no plan 3 scenario reaches one.
- Commits: `git commit -m "<subject>" -m "<the session's Co-Authored-By trailer>"` (the trailer the implementing session's own attribution instruction gives; do not copy a model name from this plan).

## Track wrt (the S writer, the T writer and the chelper tape seam, ConfigFileObject status and pending state)

Branch `s4-wrt`, worktree `/home/joseph/klipper-esp32-full/wt-s4-wrt` (contract 2.1), forked at HO-0. Delivers (contract 3.4, 7.1): `json_status` (4.8), `SLog` and `Printer::write_s_record` with the `cfg` hash (4.3, 4.5, 5.1), `TapeLog` with `Arg`, `Mute`, the handle table and the `n`/`t`/`GLINE`/`READY`/`DRAIN` rows (4.5, 5.2), the chelper tape seam (`set_tape_log`, the rows of every facade class and of `SinkQueue::alloc_command_queue`), and `ConfigFileObject::get_status`, `set`, `remove_section`, `save_config_pending` (4.9, D12).
A-set: everything (W.1-W.11), merged at milestone A; there is no second merge. Hands off at HO-A: `write_s_record` and `SLog` to run (its dispatch loop calls them), `TapeLog::call*`, `event`, `gline` to mcu and run (their explicit rows: `serialqueue_alloc`, `serialqueue_send`, `READY`, `GLINE`, `DRAIN`). It retires no plan 2 shell (contract 7.1 lists all its rows as new code), so no plan 2 test is edited.
It waits for no hand-off (every test uses fakes or the facade alone, D15); its first integration is the controller's HO-A checkpoint (stage `ckpt`: the whole tape of `m21`, config-phase rows included, 2.2). It closes with W.11: its own units, G2 stages 1-2 (it edits `chelper.cpp`, 3.4), the guard and the branch G5 run, which prints the partial note until the merged tree.

Track conventions (every task). Cluster jobs only (the owner's rule; every compile, test and Python run goes to the jogelab cluster over all capable nodes); the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash` self-tests that compile nothing and text filters (`sed`, `awk`, `cmp`, `sort`, `wc`, `sha256sum`; write `command grep`); never python (not even `python3 --version`), cmake, ninja, a compiler or a test executable. Run from `/home/joseph/klipper-esp32-full/wt-s4-wrt`. Shorthands (write the expansion literally): `JT` = `host/tools/jogelab-test.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000` (musl: every C++ build and run, except a whole-executable run of `kc_p1_tests`); `JV` = `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000` (glibc, sees `/shared`: the whole `kc_p1_tests`, whose two W1 replay tests read a reference that is a link into `/shared`); `JP` = `/home/joseph/klipper-esp32-full/tools/jogelab-py.sh`; `KG` = `GATE_PREFIX=s2-p4-wrt- bash host/tools/kc_gate.sh`; `UT <n> <filter>` = `JW JT --name s2-p4-wrt-ut --target kc_p4_tests --run './kc_p4_tests <filter>'`. Job names are `s2-p4-wrt-<what>` (a measurement: `s2-p4-wrt-meas-<what>`). A C++ run passes when its last line is `<n> passed, 0 failed, 0 skipped` with n > 0 and n the number of listed names that start with the filter (exit 77 is a skip and a skip is a failure); a red run ends with a failed count above 0 (the T0.7 stubs throw `NotPortedError` or do nothing). A Python run passes when its last line is exactly `OK` (any skipped fails); wrt's one Python job only prints a vector. No run string passed to `JT --run` holds a single quote (use double quotes inside). Test names are `p4wrt_<unit>_<behaviour>` (contract 3.7: the token only at position 0); every helper of a test file is in an anonymous namespace (the helpers shared by the test files, `wr_S`, `wr_row` and `wr_hx`, are inline functions in an anonymous namespace in `host/test/kc/p4/wrt_testenv.h`, which W.1 creates; every name of it is prefixed `wr_`); a test file starts with `#include "../kctest.h"` and `#include "p4_testenv.h"` and `#include "wrt_testenv.h"` and `using namespace ph::kc;` plus the `ph/kc` headers of the names it uses and the standard headers it needs (`<limits>`, `<cstdio>`, `<sstream>`, `<memory>`, `<functional>`), and `wr_S(x)` below is the `std::string wr_S(const char* s) { return s; }` of `wrt_testenv.h`. Rule 6 words (contract rule 6) never appear in a new file, comments included: write "real" for a Python float. Every commit step is preceded by `bash host/tools/kc_check_paths.sh` (text only; its last line must start `kc_check_paths: ok`). Commits: `git commit -m "kc: plan 3 W.<n> <title>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed.

### Task W.1: json_status, the status encoder (no integration)

**Files:**
- Modify: `host/src/kc/chan/chan_json.cpp` (the T0.7 stub of `json_status` gets its body; `chan_json.h` keeps the text of 4.8)
- Test: Create `host/test/kc/p4/wrt_testenv.h`, `host/test/kc/p4/test_wrt_json.cpp`

**Interfaces:**
- Consumes: contract 4.1 (`StatusVal`: `kind()`, `entries()`, `items()`), 4.8, 5 (value encoding V); `chan::json_str` and `chan::json_real` of `chan_json.cpp`.
- Produces: `chan::json_status(std::string& out, const StatusVal& v, bool sort_keys = false)`; the test helper header `wrt_testenv.h` (the one helper header of this track, contract 3.4 and Changes 126): `wr_S`, `wr_row` and `wr_hx`, inline, in an anonymous namespace, used by the test files of W.1 to W.10 instead of per-file copies.

- [ ] **Step 1: Write the failing tests** (values: contract 4.1, 5.1 examples; `0x1.9000000000000p+5` is 50.0). First create `wrt_testenv.h` (SPDX line, `#pragma once`, `<string>`, `ph/kc/chan_m.h`):
```cpp
namespace {
inline std::string wr_S(const char* s) { return s; }
inline std::string wr_row(int n, const char* t, const std::string& rest) { return "{\"n\":" + std::to_string(n) + ",\"t\":\"" + t + "\"," + rest + "}"; }   // a tape row: n, t, then the fields
inline double wr_hx(const char* s) { double d = 0.0; ph::kc::parse_hexfloat(s, d); return d; }
}
```
Then `test_wrt_json.cpp`:
```cpp
namespace { std::string js(const StatusVal& v, bool sorted = false) { std::string o; chan::json_status(o, v, sorted); return o; } }
KC_TEST(p4wrt_json_kinds) {
  KC_CHECK_EQ(js(StatusVal::none()), wr_S("null")); KC_CHECK_EQ(js(StatusVal::boolean(true)), wr_S("true")); KC_CHECK_EQ(js(StatusVal::integer(-7)), wr_S("-7"));
  KC_CHECK_EQ(js(StatusVal::integer(0)), wr_S("0")); KC_CHECK_EQ(js(StatusVal::real(0.0)), wr_S("{\"f\":\"0x0.0p+0\"}"));   // an Int 0 and a real 0.0 differ
  KC_CHECK_EQ(js(StatusVal::real(3.0)), wr_S("{\"f\":\"0x1.8000000000000p+1\"}")); KC_CHECK_EQ(js(StatusVal::real(-0.0)), wr_S("{\"f\":\"-0x0.0p+0\"}"));
  KC_CHECK_EQ(js(StatusVal::real(std::numeric_limits<double>::infinity())), wr_S("{\"f\":\"inf\"}")); KC_CHECK_EQ(js(StatusVal::str("a\"b\n\xc3\xa9")), wr_S("\"a\\\"b\\n\\u00e9\""));
}
KC_TEST(p4wrt_json_containers) {
  StatusVal d = StatusVal::dict(); d.set("b", StatusVal::integer(1)).set("a", StatusVal::list().push(StatusVal::str("x")).push(StatusVal::none()));
  KC_CHECK_EQ(js(d), wr_S("{\"b\":1,\"a\":[\"x\",null]}")); KC_CHECK_EQ(js(StatusVal::dict()), wr_S("{}")); KC_CHECK_EQ(js(StatusVal::list()), wr_S("[]"));
  KC_CHECK_EQ(js(StatusVal::coord(50, 0, 0, 0)), wr_S("[{\"f\":\"0x1.9000000000000p+5\"},{\"f\":\"0x0.0p+0\"},{\"f\":\"0x0.0p+0\"},{\"f\":\"0x0.0p+0\"}]"));
}
KC_TEST(p4wrt_json_sort_keys) {   // json.dumps(sort_keys=True): code point order B (0x42) < _ (0x5f) < a (0x61) < e-acute (0xe9); lists keep their order
  StatusVal in = StatusVal::dict(); in.set("z", StatusVal::integer(1)).set("a", StatusVal::integer(2));
  StatusVal d = StatusVal::dict(); d.set("a", StatusVal::integer(1)).set("\xc3\xa9", StatusVal::integer(2)).set("_", StatusVal::integer(3)).set("B", StatusVal::integer(4)).set("l", StatusVal::list().push(in));
  KC_CHECK_EQ(js(d, true), wr_S("{\"B\":4,\"_\":3,\"a\":1,\"l\":[{\"a\":2,\"z\":1}],\"\\u00e9\":2}")); KC_CHECK_EQ(js(d), wr_S("{\"a\":1,\"\\u00e9\":2,\"_\":3,\"B\":4,\"l\":[{\"z\":1,\"a\":2}]}"));
}
```
- [ ] **Step 2: Run and see it fail.** `UT json-red p4wrt_json_` (builds `kc_p4_tests`): `FAIL` for the three names, last line `0 passed, 3 failed, 0 skipped`.
- [ ] **Step 3: Implement** `json_status` in `chan_json.cpp`: recursive over `StatusVal::Kind` (None `null`, Bool, Int `std::to_string`, Float `json_real`, Str `json_str`, List `[`..`]` with `,`, Dict `{`..`}` with `json_str(key)` `:` value); with `sort_keys` a Dict's entries are visited through a vector of pointers sorted by `std::string::compare` (byte order of UTF-8 equals code point order); a coord list is a plain list.
- [ ] **Step 4: Run and see it pass.** `UT json-green p4wrt_json_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `kc: plan 3 W.1 json_status`.

### Task W.2: SLog, the S record line (no integration)

**Files:**
- Modify: `host/src/kc/chan/chan_s.cpp` (the stub `SLog` members; `Printer::write_s_record` is W.5), `host/include/ph/kc/chan_s.h` (private members only)
- Test: Create `host/test/kc/p4/test_wrt_slog.cpp`

**Interfaces:**
- Consumes: contract 4.5 (`SLog`), 5.1 (key order `i, cmd, status, pt, cpos, cfg`; the example record), W.1 `json_status`.
- Produces: `SLog::record`, `enable`, `enabled`, `size`, `lines`, `write_jsonl`; private `std::vector<std::string> rows_`, `bool on_ = false`.

- [ ] **Step 1: Write the failing tests** (the line is the shape of 5.1 with contract values; `cfg` is the 5.1 example hash).
```cpp
namespace { StatusVal st() { StatusVal t = StatusVal::dict(); t.set("print_time", StatusVal::real(0.25)).set("stalls", StatusVal::integer(0)); StatusVal d = StatusVal::dict(); d.set("toolhead", t); return d; }
  const char* const kCfg = "f9d9555b2a2aca14771aa1f499577273be9b308a586d13a1c23954a98ef29577"; }
KC_TEST(p4wrt_s_record_line_shape) { chan::SLog s; s.record(2, "G1", st(), StatusVal::real(0.25), StatusVal::coord(50, 0, 0, 0), kCfg);
  KC_CHECK_EQ(s.lines().at(0), wr_S("{\"i\":2,\"cmd\":\"G1\",\"status\":{\"toolhead\":{\"print_time\":{\"f\":\"0x1.0000000000000p-2\"},\"stalls\":0}},\"pt\":{\"f\":\"0x1.0000000000000p-2\"},\"cpos\":[{\"f\":\"0x1.9000000000000p+5\"},{\"f\":\"0x0.0p+0\"},{\"f\":\"0x0.0p+0\"},{\"f\":\"0x0.0p+0\"}],\"cfg\":\"f9d9555b2a2aca14771aa1f499577273be9b308a586d13a1c23954a98ef29577\"}")); KC_CHECK_EQ(s.size(), size_t{1}); }
KC_TEST(p4wrt_s_record_null_toolhead_and_cmd_upper) { chan::SLog s; s.record(0, "g90", StatusVal::dict(), StatusVal::none(), StatusVal::none(), kCfg); s.record(3, "", StatusVal::dict(), StatusVal::none(), StatusVal::none(), kCfg);
  KC_CHECK_EQ(s.lines().at(0), wr_S("{\"i\":0,\"cmd\":\"G90\",\"status\":{},\"pt\":null,\"cpos\":null,\"cfg\":\"f9d9555b2a2aca14771aa1f499577273be9b308a586d13a1c23954a98ef29577\"}"));   // hooks.py _write_s: cmd.upper()
  KC_CHECK_EQ(s.lines().at(1).substr(0, 22), wr_S("{\"i\":3,\"cmd\":\"\",\"statu")); }
KC_TEST(p4wrt_s_enable_default_off) { chan::SLog s; KC_CHECK_EQ(s.enabled(), false); s.enable(true); KC_CHECK_EQ(s.enabled(), true); s.enable(false); KC_CHECK_EQ(s.enabled(), false); }
KC_TEST(p4wrt_s_record_write_jsonl) { chan::SLog s; s.record(0, "G90", StatusVal::dict(), StatusVal::none(), StatusVal::none(), kCfg); s.record(1, "G1", st(), StatusVal::none(), StatusVal::none(), kCfg);
  std::FILE* f = std::tmpfile(); s.write_jsonl(f); std::rewind(f); char b[4096]; size_t n = std::fread(b, 1, sizeof b, f); std::fclose(f);
  KC_CHECK_EQ(std::string(b, n), s.lines()[0] + "\n" + s.lines()[1] + "\n"); }   // each row then a newline, like KLog
```
- [ ] **Step 2: Run and see it fail.** `UT slog-red p4wrt_s_`: failed above 0 (the T0.7 stubs throw or return false).
- [ ] **Step 3: Implement** `SLog` in `chan_s.cpp`: `record` renders `{"i":<i>,"cmd":<json_str of the ASCII-upper-cased cmd>,"status":<json_status>,"pt":..,"cpos":..,"cfg":"<cfg_hex>"}` into `rows_` at once (the caller, not `record`, tests `enabled()`, 4.3); `lines()` copies `rows_`; `write_jsonl` writes each row plus `\n` and throws `std::runtime_error("SLog::write_jsonl: write error")` on a short write (the `KLog` pattern, `chan_k.cpp`).
- [ ] **Step 4: Run and see it pass.** `UT slog-green p4wrt_s_` ends `4 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `kc: plan 3 W.2 SLog`.

### Task W.3: TapeLog, the writer core: header, events, Mute, rows in memory (no integration)

**Files:**
- Modify: `host/include/ph/kc/chan_t.h` (every `TapeLog` and `Arg` member becomes an inline definition; private members added), `host/src/kc/chan/chan_t.cpp` (the T0.7 stub definitions are removed; the file keeps its SPDX line and a comment)
- Test: Create `host/test/kc/p4/test_wrt_tape.cpp`

**Interfaces:**
- Consumes: contract 4.5 (`TapeLog`, `kTapeKlipper`, `kTapePython`), 5.2 (header, `n`, `t`, rows), D23; `hexfloat` of `chan_m.h`.
- Produces: `TapeLog::begin`, `enabled`, `event`, `gline`, `Mute`, `size`, `lines`, `write_jsonl`, private `rows_`, `header_`, `muted_`, `now_`. Why inline: `chelper.cpp` lives in `ph_kc_chfacade`, which links `ph_kc_codec` but not `ph_kc_core`, and nobody edits a CMake file (3.6): an out-of-line `TapeLog` in `chan_t.cpp` (the `chan/*.cpp` glob of `ph_kc_core`) would leave `kc_p1_tests`, `kc_replay` and `kc_digest` unlinkable once W.6 calls it. A disabled log (before `begin`) ignores every call, so tracks calling it before HO-A are safe.

- [ ] **Step 1: Write the failing tests** (header: contract 5.2 / `TAPE/m01` line 1; event rows: `TAPE/m01` rows 88, 89, 180; `0x1.4000000000000p+2` is 5.0).
```cpp
// wr_S and wr_row come from wrt_testenv.h (W.1)
KC_TEST(p4wrt_tape_header_and_disabled) { chan::TapeLog t; double now = 0.0; t.event("READY"); t.gline(0);
  KC_CHECK_EQ(t.size(), size_t{0}); KC_CHECK_EQ(t.enabled(), false); KC_CHECK_EQ(t.lines().size(), size_t{0});
  t.begin("m01", "bce533cf2f7164a325407871c56ebced0b14c6c608361dc3adc3177959cc967a", [&] { return now; }); KC_CHECK_EQ(t.enabled(), true); KC_CHECK_EQ(t.size(), size_t{0});
  KC_CHECK_EQ(t.lines().at(0), wr_S("{\"tape\":1,\"klipper\":\"2817b348e23c779b68ae5f27f2b9b9af8cfcf0da\",\"scenario\":\"m01\",\"python\":\"3.12.3\",\"dict_sha256\":\"bce533cf2f7164a325407871c56ebced0b14c6c608361dc3adc3177959cc967a\"}"));
  bool a = false, b = false; try { t.begin("m01", "x", [&] { return now; }); } catch (const std::logic_error&) { a = true; }                                  // a second begin
  chan::TapeLog u; try { u.begin("bad id\"", "x", [&] { return now; }); } catch (const std::invalid_argument&) { b = true; } KC_CHECK_EQ(a, true); KC_CHECK_EQ(b, true); }   // a scenario id is [A-Za-z0-9_.-]+
KC_TEST(p4wrt_tape_event_rows) { chan::TapeLog t; double now = 0.0; t.begin("m01", "x", [&] { return now; }); t.event("READY"); now = 5.0; t.gline(0); t.gline(1); t.event("DRAIN");
  KC_CHECK_EQ(t.lines(), (std::vector<std::string>{t.lines()[0], wr_row(0, "0x0.0p+0", "\"ev\":\"READY\""), wr_row(1, "0x1.4000000000000p+2", "\"ev\":\"GLINE\",\"i\":0"), wr_row(2, "0x1.4000000000000p+2", "\"ev\":\"GLINE\",\"i\":1"), wr_row(3, "0x1.4000000000000p+2", "\"ev\":\"DRAIN\"")}));
  KC_CHECK_EQ(t.size(), size_t{4}); }
KC_TEST(p4wrt_tape_mute_counts_only_written_rows) { chan::TapeLog t; double now = 0.0; t.begin("m01", "x", [&] { return now; }); t.event("READY");
  { chan::TapeLog::Mute m1(t); t.event("A"); { chan::TapeLog::Mute m2(t); t.gline(0); } t.event("B"); KC_CHECK_EQ(t.size(), size_t{1}); }
  t.event("DRAIN"); KC_CHECK_EQ(t.lines().at(2), wr_row(1, "0x0.0p+0", "\"ev\":\"DRAIN\"")); }   // no gap in n
KC_TEST(p4wrt_tape_write_jsonl) { chan::TapeLog t; double now = 0.0; t.begin("m01", "x", [&] { return now; }); t.event("READY");
  std::FILE* f = std::tmpfile(); t.write_jsonl(f); std::rewind(f); char b[1024]; size_t n = std::fread(b, 1, sizeof b, f); std::fclose(f); KC_CHECK_EQ(std::string(b, n), t.lines()[0] + "\n" + t.lines()[1] + "\n"); }
```
- [ ] **Step 2: Run and see it fail.** `UT tape-red p4wrt_tape_`: failed above 0 (the T0.7 stubs do nothing and `enabled()` stays false).
- [ ] **Step 3: Implement** in `chan_t.h` (inline): `begin` throws `std::logic_error("TapeLog::begin: already begun")` when enabled and `std::invalid_argument("TapeLog::begin: scenario id")` for a scenario id outside `[A-Za-z0-9_.-]+` (so no JSON escaping is needed), stores `now_`, writes the header line of 5.2 from `kTapeKlipper`, `kTapePython`, the id and the dict hash; a private `put(fields)` builds `{"n":<rows_.size()>,"t":"<hexfloat(now_())>",<fields>}` and returns without effect when disabled or `muted_ > 0`; `event` writes `"ev":"<ev>"`, `gline` `"ev":"GLINE","i":<i>`; `Mute` increments and decrements `muted_` (copy deleted); `lines()` is the header then `rows_`; `write_jsonl` writes each line plus `\n` and throws `std::runtime_error("TapeLog::write_jsonl: write error")` on a short write.
- [ ] **Step 4: Run and see it pass.** `UT tape-green p4wrt_tape_` ends `4 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit** `kc: plan 3 W.3 TapeLog core`.

### Task W.4: TapeLog, Arg encodings, handle table and call rows (no integration)

**Files:**
- Modify: `host/include/ph/kc/chan_t.h` (the `Arg` factories, the handle table, `call`, `call_i`, `call_d`, `call_new`)
- Test: Modify `host/test/kc/p4/test_wrt_tape.cpp` (add `using Arg = chan::TapeLog::Arg;` and `#include <limits>` in it)

**Interfaces:**
- Consumes: contract 4.5 (the `Arg` factories and the worked call), 5.2 (encoding by C type, handles per struct name, `"r"`), `replay.cpp:303-585` (argument lists), `tapeproxy.py` `LibProxy` (handles resolved in argument order before the call, a new handle after it; a muted call touches no table).
- Produces: `Arg::i u ch d h bytes u32s dbls handles buf`, `TapeLog::call`, `call_i`, `call_d`, `call_new`. `Arg` keeps private data (rendered text, or kind and address(es) resolved when the row is written); a handle table keyed by (kind, address), counters per kind.

- [ ] **Step 1: Write the failing tests** (rows: `TAPE/m01` rows 1, 37, 43, 53, 178 with `n` and handle numbers as the script makes them).
```cpp
KC_TEST(p4wrt_tape_call_serialqueue_send_row) { chan::TapeLog t; double now = 0.0; t.begin("m01", "x", [&] { return now; }); for (int k = 0; k < 53; k++) t.event("X");
  int sq = 0, cq = 0; const uint8_t m[2] = {8, 16}; t.call("serialqueue_send", {Arg::h("serialqueue", &sq), Arg::h("command_queue", &cq), Arg::bytes(m, 2), Arg::i(2), Arg::u(0), Arg::u(0), Arg::u(0)});
  KC_CHECK_EQ(t.lines().at(54), wr_S("{\"n\":53,\"t\":\"0x0.0p+0\",\"fn\":\"serialqueue_send\",\"a\":[\"serialqueue:0\",\"command_queue:0\",[8,16],2,0,0,0]}")); }   // TAPE/m01 row 53
KC_TEST(p4wrt_tape_arg_encodings) { chan::TapeLog t; double now = 0.0; t.begin("x", "x", [&] { return now; }); const uint8_t b[2] = {8, 16}; const uint32_t w[2] = {1, 4294967295u}; const double d[2] = {0.5, 2.0}; const double inf = std::numeric_limits<double>::infinity();
  t.call("f", {Arg::i(-1), Arg::u(18446744073709551615ull), Arg::ch('x'), Arg::d(3.0), Arg::d(0.0), Arg::d(-0.0), Arg::d(inf), Arg::d(-inf), Arg::d(std::numeric_limits<double>::quiet_NaN()), Arg::bytes(b, 2), Arg::bytes(b, 0), Arg::u32s(w, 2), Arg::dbls(d, 2), Arg::buf(64), Arg::h("trapq", nullptr)});
  KC_CHECK_EQ(t.lines().at(1), wr_row(0, "0x0.0p+0", "\"fn\":\"f\",\"a\":[-1,18446744073709551615,120,\"0x1.8000000000000p+1\",\"0x0.0p+0\",\"-0x0.0p+0\",\"inf\",\"-inf\",\"nan\",[8,16],[],[1,4294967295],[\"0x1.0000000000000p-1\",\"0x1.0000000000000p+1\"],{\"buf\":64},null]")); }
KC_TEST(p4wrt_tape_handles_first_appearance) { chan::TapeLog t; double now = 0.0; t.begin("x", "x", [&] { return now; }); int x0, x1, x2; const void* hs[2] = {&x2, &x0};
  t.call("f", {Arg::h("trapq", &x0), Arg::h("trapq", &x1), Arg::h("stepcompress", &x2), Arg::h("trapq", &x0), Arg::h("stepcompress", &x0)}); t.call("g", {Arg::handles("stepcompress", hs, 2)});
  KC_CHECK_EQ(t.lines().at(1), wr_row(0, "0x0.0p+0", "\"fn\":\"f\",\"a\":[\"trapq:0\",\"trapq:1\",\"stepcompress:0\",\"trapq:0\",\"stepcompress:1\"]")); KC_CHECK_EQ(t.lines().at(2), wr_row(1, "0x0.0p+0", "\"fn\":\"g\",\"a\":[[\"stepcompress:0\",\"stepcompress:1\"]]")); }
KC_TEST(p4wrt_tape_return_forms) { chan::TapeLog t; double now = 0.0; t.begin("x", "x", [&] { return now; }); int ss, sk, td, cq0, cq1, sq, tdm, y;
  t.call_i("steppersync_flush", {Arg::h("steppersync", &ss), Arg::u(322000000), Arg::u(0)}, 0); t.call_d("itersolve_get_commanded_pos", {Arg::h("stepper_kinematics", &sk)}, 0.0); t.call("trdispatch_stop", {Arg::h("trdispatch", &td)});
  t.call_new("serialqueue_alloc_commandqueue", {}, "command_queue", &cq0); t.call_new("serialqueue_alloc_commandqueue", {}, "command_queue", &cq1);
  t.call_new("trdispatch_mcu_alloc", {Arg::h("trdispatch", &td), Arg::h("serialqueue", &sq), Arg::h("command_queue", &cq1), Arg::u(2), Arg::u(28), Arg::u(27), Arg::u(4294967279u)}, "trdispatch_mcu", &tdm);
  t.call_new("trapq_alloc", {}, "trapq", nullptr); const auto L = t.lines();
  KC_CHECK_EQ(L.at(1), wr_row(0, "0x0.0p+0", "\"fn\":\"steppersync_flush\",\"a\":[\"steppersync:0\",322000000,0],\"r\":0")); KC_CHECK_EQ(L.at(2), wr_row(1, "0x0.0p+0", "\"fn\":\"itersolve_get_commanded_pos\",\"a\":[\"stepper_kinematics:0\"],\"r\":\"0x0.0p+0\""));
  KC_CHECK_EQ(L.at(3), wr_row(2, "0x0.0p+0", "\"fn\":\"trdispatch_stop\",\"a\":[\"trdispatch:0\"]")); KC_CHECK_EQ(L.at(4), wr_row(3, "0x0.0p+0", "\"fn\":\"serialqueue_alloc_commandqueue\",\"a\":[],\"r\":\"command_queue:0\""));
  KC_CHECK_EQ(L.at(6), wr_row(5, "0x0.0p+0", "\"fn\":\"trdispatch_mcu_alloc\",\"a\":[\"trdispatch:0\",\"serialqueue:0\",\"command_queue:1\",2,28,27,4294967279],\"r\":\"trdispatch_mcu:0\""));   // TAPE/m01 row 43
  KC_CHECK_EQ(L.at(7), wr_row(6, "0x0.0p+0", "\"fn\":\"trapq_alloc\",\"a\":[],\"r\":null"));   // a null return enters no handle
  bool threw = false; t.call_new("trapq_alloc", {}, "trapq", &y); try { t.call_new("trapq_alloc", {}, "trapq", &y); } catch (const std::logic_error&) { threw = true; } KC_CHECK_EQ(threw, true); KC_CHECK_EQ(t.size(), size_t{8}); }   // an address returned twice aliases two handles
KC_TEST(p4wrt_tape_mute_and_disabled_skip_handles) { chan::TapeLog off; int z; off.call("f", {Arg::h("trapq", &z)}); off.call_new("trapq_alloc", {}, "trapq", &z); KC_CHECK_EQ(off.size(), size_t{0});   // a log that was never begun ignores every call
  chan::TapeLog t; double now = 0.0; t.begin("x", "x", [&] { return now; }); int p; { chan::TapeLog::Mute m(t); t.call("f", {Arg::h("trapq", &p)}); t.call_new("trapq_alloc", {}, "trapq", &p); }
  KC_CHECK_EQ(t.size(), size_t{0}); t.call("g", {Arg::h("trapq", &p)}); KC_CHECK_EQ(t.lines().at(1), wr_row(0, "0x0.0p+0", "\"fn\":\"g\",\"a\":[\"trapq:0\"]")); }   // a muted call creates no handle and uses no n
```
- [ ] **Step 2: Run and see it fail.** `UT tapecall-red p4wrt_tape_`: failed above 0 (the T0.7 stubs write no row).
- [ ] **Step 3: Implement** in `chan_t.h`: each factory renders its JSON text at once (`i` and `u` decimal, `ch` the unsigned ordinal, `d` the quoted `hexfloat`, arrays `[a,b]` with no spaces, `buf` `{"buf":<n>}`) except `h` and `handles`, which keep (kind, address) and are resolved when the row is written, in argument order, a null address giving `null` and an unseen pair entering the table now; `call*` return at once when disabled or muted (before any resolution), else build `{"n":..,"t":..,"fn":"<fn>","a":[<args>]}` and append `,"r":` + the integer (`call_i`), the quoted `hexfloat` (`call_d`) or the handle (`call_new`: a null address gives `null` and enters nothing; a (kind, address) pair already in the table throws `std::logic_error` before the row is written) before the closing brace; the per-kind counter gives `k` in order of first appearance.
- [ ] **Step 4: Run and see it pass.** `UT tapecall-green p4wrt_tape_` ends `9 passed, 0 failed, 0 skipped` (the four of W.3 and these five).
- [ ] **Step 5: Commit** `kc: plan 3 W.4 TapeLog arguments, handles and call rows`.

### Task W.5: Printer::write_s_record, the muted providers and the cfg preimage (no integration; fakes)

**Files:**
- Modify: `host/src/kc/chan/chan_s.cpp` (defines `Printer::write_s_record`: the declaration is in run's `printer.h`, the body is wrt's by contract 7.1, so it lives in wrt's file; if T0.7 put a stub of it in `printer.cpp`, delete that stub in this commit and report it)
- Test: Create `host/test/kc/p4/test_wrt_swrite.cpp`

**Interfaces:**
- Consumes: contract 4.2 (`Module::get_status`), 4.3 (`write_s_record`, `Recorders::s`, `Recorders::tape`), 4.11 (`ToolHead::get_print_time`, `get_commanded_pos`), 5.1; W.1-W.4 (`json_status`, `SLog`, `TapeLog::Mute`); `ModuleRegistry::entries`, `sha256_hex`.
- Produces: `void Printer::write_s_record(int64_t i, const std::string& cmd)`.

- [ ] **Step 1: Write the failing tests.** Helpers: `FakeObj : Module` (label, `StatusVal body`, `double seen`, `int calls`, `std::function<void()> hook`; `has_get_status()` true; `get_status(ev)` records `seen = ev`, `++calls`, runs `hook`, returns `body`), `NoStatus : Module` (label `B`), `FakeHead : ToolHead` (the five pure functions empty, `class_label()` returns `kLabel`, `get_print_time()` 0.25, `get_commanded_pos()` {50,0,0,0}, `get_status` the dict `{homed_axes: "xyz"}`), and `SFix { TestPrinter tp{""}; SFix() { tp.printer->registry().set("gcode", nullptr); tp.rec.s.enable(true); } }` (the `gcode` status is run's: a stub at HO-0, its handlers are never sent here). The three hashes are the `sha256sum` of the preimages written in the comments of `p4wrt_s_cfg_preimage` and of `[null,null]` (contract 5.1: `json.dumps([configfile, fastconfig-or-null], sort_keys=True, separators=(",",":"))`).
```cpp
KC_TEST(p4wrt_s_write_registry_order_and_skips) { SFix f; f.tp.clock.advance(1.5); auto a = std::make_shared<FakeObj>("A", StatusVal::dict().set("x", StatusVal::integer(1)));
  auto c = std::make_shared<FakeObj>("C", StatusVal::dict().set("y", StatusVal::real(0.5))); auto& r = f.tp.printer->registry(); r.add("a", a); r.add("b", std::make_shared<NoStatus>()); r.add("c", c);
  f.tp.printer->write_s_record(2, "G1");
  KC_CHECK_EQ(f.tp.rec.s.lines(), (std::vector<std::string>{wr_S("{\"i\":2,\"cmd\":\"G1\",\"status\":{\"a\":{\"x\":1},\"c\":{\"y\":{\"f\":\"0x1.0000000000000p-1\"}}},\"pt\":null,\"cpos\":null,\"cfg\":\"95cb9b4f84ceff132cc7a875d8c192bf4997016a939ee64141c1fd628c0e8738\"}")}));
  KC_CHECK_EQ(a->seen, 1.5); KC_CHECK_EQ(c->seen, 1.5); KC_CHECK_EQ(a->calls, 1); }   // eventtime = reactor().monotonic(), once per record
KC_TEST(p4wrt_s_write_disabled_is_noop) { SFix f; f.tp.rec.s.enable(false); auto a = std::make_shared<FakeObj>("A", StatusVal::dict()); f.tp.printer->registry().add("a", a);
  f.tp.printer->write_s_record(0, "G1"); KC_CHECK_EQ(a->calls, 0); KC_CHECK_EQ(f.tp.rec.s.size(), size_t{0}); }
KC_TEST(p4wrt_s_write_toolhead_pt_cpos) { SFix f; f.tp.printer->registry().add("toolhead", std::make_shared<FakeHead>()); f.tp.printer->write_s_record(0, "G90");
  KC_CHECK_EQ(f.tp.rec.s.lines().at(0), wr_S("{\"i\":0,\"cmd\":\"G90\",\"status\":{\"toolhead\":{\"homed_axes\":\"xyz\"}},\"pt\":{\"f\":\"0x1.0000000000000p-2\"},\"cpos\":[{\"f\":\"0x1.9000000000000p+5\"},{\"f\":\"0x0.0p+0\"},{\"f\":\"0x0.0p+0\"},{\"f\":\"0x0.0p+0\"}],\"cfg\":\"95cb9b4f84ceff132cc7a875d8c192bf4997016a939ee64141c1fd628c0e8738\"}")); }
KC_TEST(p4wrt_s_cfg_preimage) {   // configfile and fastconfig are hashed, never listed; the third hash is the one of fastconfig {"a":1}
  SFix f; StatusVal c = StatusVal::dict(); c.set("config", StatusVal::dict().set("sec", StatusVal::dict().set("opt", StatusVal::str("1")))).set("warnings", StatusVal::list()).set("save_config_pending", StatusVal::boolean(false)).set("save_config_pending_items", StatusVal::dict()).set("settings", StatusVal::dict());
  f.tp.printer->registry().add("configfile", std::make_shared<FakeObj>("PrinterConfig", c)); f.tp.printer->write_s_record(0, "G90");
  f.tp.printer->registry().add("fastconfig", std::make_shared<FakeObj>("Fast", StatusVal::dict().set("a", StatusVal::integer(1)))); f.tp.printer->write_s_record(1, "G90");
  const auto L = f.tp.rec.s.lines();   // [{"config":{"sec":{"opt":"1"}},"save_config_pending":false,"save_config_pending_items":{},"settings":{},"warnings":[]},null]  and the same with ,{"a":1} for the second
  KC_CHECK_EQ(L.at(0), wr_S("{\"i\":0,\"cmd\":\"G90\",\"status\":{},\"pt\":null,\"cpos\":null,\"cfg\":\"1a9101209e1c6f4c99a1b1de4ff382962af129b30fa6baecb285a485d6da922f\"}"));
  KC_CHECK_EQ(L.at(1), wr_S("{\"i\":1,\"cmd\":\"G90\",\"status\":{},\"pt\":null,\"cpos\":null,\"cfg\":\"99f79f9d030cc36cb8119b883d0fcd97f63de22fb527c356aa959870c4a39192\"}")); }
KC_TEST(p4wrt_s_write_tape_muted_and_provider_failure) { SFix f; double now = 0.0; f.tp.rec.tape.begin("t", "d", [&] { return now; }); auto a = std::make_shared<FakeObj>("A", StatusVal::dict()); f.tp.printer->registry().add("a", a);
  a->hook = [&] { f.tp.rec.tape.event("INSIDE"); }; f.tp.printer->write_s_record(0, "G1"); KC_CHECK_EQ(f.tp.rec.tape.size(), size_t{0}); KC_CHECK_EQ(f.tp.rec.s.size(), size_t{1});   // the providers run with the tape muted
  a->hook = [&] { throw NotPortedError("A.get_status", 4); }; bool threw = false; try { f.tp.printer->write_s_record(1, "G1"); } catch (const NotPortedError&) { threw = true; }
  KC_CHECK_EQ(threw, true); KC_CHECK_EQ(f.tp.rec.s.size(), size_t{1}); f.tp.rec.tape.event("AFTER"); KC_CHECK_EQ(f.tp.rec.tape.size(), size_t{1}); }   // no row for a failed record; the mute is released (a shell fails loudly, 4.4)
```
- [ ] **Step 2: Run and see it fail.** `UT swrite-red p4wrt_s_write_` and `UT swrite-red2 p4wrt_s_cfg`: failed above 0 (the stub returns or throws).
- [ ] **Step 3: Implement** `Printer::write_s_record` in `chan_s.cpp`: return at once when `!recorders().s.enabled()`; `eventtime = reactor().monotonic()` once; a `chan::TapeLog::Mute` on `recorders().tape` for the whole body; walk a COPY of `registry().entries()` (as `list(printer.objects.items())`): skip a null object or one without `has_get_status()`; `configfile` and `fastconfig` keep their `get_status(eventtime)` for the hash, every other entry goes into the `status` Dict under its name; `pt`/`cpos` from `lookup_as<ToolHead>("toolhead")` when `registry().contains("toolhead")` (`StatusVal::real(get_print_time())`; a List of four reals from `get_commanded_pos()`), else `StatusVal::none()`; `cfg` = `sha256_hex` of `json_status` of a two-element List (configfile status or none, fastconfig status or none) with `sort_keys` true; then `recorders().s.record(i, cmd, status, pt, cpos, cfg)`. A throwing provider propagates (no row, the Mute is released by its destructor).
- [ ] **Step 4: Run and see it pass.** `UT swrite-green p4wrt_s_write_` ends `4 passed, 0 failed, 0 skipped`; `UT swrite-green2 p4wrt_s_cfg` ends `1 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Vector check on the cluster** (contract 10.2: "Python-computed vector made on the cluster"): `JP --name s2-p4-wrt-meas-cfgvec --no-back -- python3 -I -c 'import json,hashlib;c={"config":{"sec":{"opt":"1"}},"warnings":[],"save_config_pending":False,"save_config_pending_items":{},"settings":{}};[print(t,hashlib.sha256(t.encode("ascii")).hexdigest(),sep="|") for t in (json.dumps(x,sort_keys=True,separators=(",",":"),ensure_ascii=True) for x in ([None,None],[c,None],[c,{"a":1}]))]'` prints three lines whose hashes equal the three constants of this task, in that order (a difference stops the task: the preimage rule is wrong).
- [ ] **Step 6: Commit** `kc: plan 3 W.5 Printer::write_s_record and the cfg hash`.

### Task W.6: The tape seam, first half: the slot, Trapq, StepCompress, SinkQueue (no integration)

**Files:**
- Modify: `host/src/kc/chelper/chelper.cpp` (the slot `set_tape_log` and `tape_log` exist since T0.7, Changes 23: keep them, add the rows of `Trapq`, `StepCompress`, `SinkQueue::alloc_command_queue`), `host/include/ph/kc/chelper.h` (private members only)
- Test: Create `host/test/kc/p4/test_wrt_seam.cpp`

**Interfaces:**
- Consumes: contract 4.5 (the seam table: rows are written at the point where Klipper's Python makes the call, after the C call returns, with the `Arg`s of `replay.cpp:303-585`), 5.2; W.4 `TapeLog`.
- Produces: the facade rows below: one row per call of `trapq_alloc`, `trapq_append`, `trapq_finalize_moves`, `trapq_set_position`, `trapq_extract_old`, `stepcompress_alloc`, `_fill`, `_set_invert_sdir`, `_reset`, `_set_last_position`, `_find_past_position`, `_queue_msg`, `_queue_mq_msg`, `_extract_old`, `serialqueue_alloc_commandqueue`. Never logged: every `*_free`, `free_command_queue`. A facade call with no installed log, or a log that is not enabled, does nothing extra (G2 and every plan 1 test run unchanged).

- [ ] **Step 1: Write the failing tests** (file helpers `wr_row` (third parameter `const std::string&`) and `wr_hx(s)` = `parse_hexfloat` from `wrt_testenv.h`; `Seam { chan::TapeLog tape; double t = 0.0; Seam() { tape.begin("x", "d", [this] { return t; }); chelper::set_tape_log(&tape); } ~Seam() { chelper::set_tape_log(nullptr); } }`; rows: `TAPE/m01` rows 1, 4, 41, 99).
```cpp
KC_TEST(p4wrt_seam_no_log_is_noop) { chelper::set_tape_log(nullptr); KC_CHECK_EQ(chelper::tape_log() == nullptr, true); { chelper::Trapq tq; chelper::StepCompress sc(0); sc.set_invert_sdir(0); }
  chan::TapeLog idle; chelper::set_tape_log(&idle); { chelper::Trapq tq; } KC_CHECK_EQ(idle.size(), size_t{0}); chelper::set_tape_log(nullptr); }   // not begun: no row
KC_TEST(p4wrt_seam_trapq_rows) { Seam s; chelper::Trapq tq; tq.append(0.25, 0.0, 0.5, 0.0, 1.0, 2.0, 3.0, 1.0, 0.0, 0.0, 0.0, 10.0, 0.0); s.t = 5.0; tq.finalize_moves(wr_hx("0x1.eb851eb851eb9p-6"), -30.0); tq.set_position(0.25, 0.0, 0.0, 0.0);
  KC_CHECK_EQ(s.tape.lines(), (std::vector<std::string>{s.tape.lines()[0], wr_row(0, "0x0.0p+0", "\"fn\":\"trapq_alloc\",\"a\":[],\"r\":\"trapq:0\""),
    wr_row(1, "0x0.0p+0", "\"fn\":\"trapq_append\",\"a\":[\"trapq:0\",\"0x1.0000000000000p-2\",\"0x0.0p+0\",\"0x1.0000000000000p-1\",\"0x0.0p+0\",\"0x1.0000000000000p+0\",\"0x1.0000000000000p+1\",\"0x1.8000000000000p+1\",\"0x1.0000000000000p+0\",\"0x0.0p+0\",\"0x0.0p+0\",\"0x0.0p+0\",\"0x1.4000000000000p+3\",\"0x0.0p+0\"]"),
    wr_row(2, "0x1.4000000000000p+2", "\"fn\":\"trapq_finalize_moves\",\"a\":[\"trapq:0\",\"0x1.eb851eb851eb9p-6\",\"-0x1.e000000000000p+4\"]"),   // TAPE/m01 row 99
    wr_row(3, "0x1.4000000000000p+2", "\"fn\":\"trapq_set_position\",\"a\":[\"trapq:0\",\"0x1.0000000000000p-2\",\"0x0.0p+0\",\"0x0.0p+0\",\"0x0.0p+0\"]")})); }
KC_TEST(p4wrt_seam_stepcompress_rows) { Seam s; chelper::StepCompress sc(0); sc.fill(4200, 22, 21); sc.set_invert_sdir(0); int r3 = sc.reset(0); int r4 = sc.set_last_position(0, 0); int64_t r5 = sc.find_past_position(0); const uint32_t m[2] = {1, 2}; int r6 = sc.queue_msg(m, 2);
  const auto L = s.tape.lines(); KC_CHECK_EQ(L.at(1), wr_row(0, "0x0.0p+0", "\"fn\":\"stepcompress_alloc\",\"a\":[0],\"r\":\"stepcompress:0\"")); KC_CHECK_EQ(L.at(2), wr_row(1, "0x0.0p+0", "\"fn\":\"stepcompress_fill\",\"a\":[\"stepcompress:0\",4200,22,21]"));   // TAPE/m01 row 41
  KC_CHECK_EQ(L.at(3), wr_row(2, "0x0.0p+0", "\"fn\":\"stepcompress_set_invert_sdir\",\"a\":[\"stepcompress:0\",0]")); KC_CHECK_EQ(L.at(4), wr_row(3, "0x0.0p+0", ("\"fn\":\"stepcompress_reset\",\"a\":[\"stepcompress:0\",0],\"r\":" + std::to_string(r3)).c_str()));
  KC_CHECK_EQ(L.at(5), wr_row(4, "0x0.0p+0", ("\"fn\":\"stepcompress_set_last_position\",\"a\":[\"stepcompress:0\",0,0],\"r\":" + std::to_string(r4)).c_str())); KC_CHECK_EQ(L.at(6), wr_row(5, "0x0.0p+0", ("\"fn\":\"stepcompress_find_past_position\",\"a\":[\"stepcompress:0\",0],\"r\":" + std::to_string(r5)).c_str()));
  KC_CHECK_EQ(L.at(7), wr_row(6, "0x0.0p+0", ("\"fn\":\"stepcompress_queue_msg\",\"a\":[\"stepcompress:0\",[1,2],2],\"r\":" + std::to_string(r6)).c_str())); }
KC_TEST(p4wrt_seam_sinkqueue_commandqueue_rows) { Seam s; RecordingSink sink; chelper::SinkQueue q(sink); ::command_queue* a = q.alloc_command_queue(); ::command_queue* b = q.alloc_command_queue(); q.free_command_queue(a); q.free_command_queue(b);
  KC_CHECK_EQ(s.tape.lines(), (std::vector<std::string>{s.tape.lines()[0], wr_row(0, "0x0.0p+0", "\"fn\":\"serialqueue_alloc_commandqueue\",\"a\":[],\"r\":\"command_queue:0\""), wr_row(1, "0x0.0p+0", "\"fn\":\"serialqueue_alloc_commandqueue\",\"a\":[],\"r\":\"command_queue:1\"")})); }   // frees are never logged
KC_TEST(p4wrt_seam_extract_old_rows_and_mute) { Seam s; chelper::Trapq tq; tq.append(0.25, 0.0, 0.5, 0.0, 1.0, 2.0, 3.0, 1.0, 0.0, 0.0, 0.0, 10.0, 0.0); chelper::PullMove pm[4]; int n = tq.extract_old(pm, 4, 0.0, 10.0);
  KC_CHECK_EQ(s.tape.lines().at(3), wr_row(2, "0x0.0p+0", ("\"fn\":\"trapq_extract_old\",\"a\":[\"trapq:0\",{\"buf\":4},4,\"0x0.0p+0\",\"0x1.4000000000000p+3\"],\"r\":" + std::to_string(n)).c_str()));
  { chan::TapeLog::Mute m(s.tape); tq.extract_old(pm, 4, 0.0, 10.0); } KC_CHECK_EQ(s.tape.size(), size_t{3}); }   // motion_report's status call, muted by write_s_record, writes no row
```
- [ ] **Step 2: Run and see it fail.** `UT seam-red p4wrt_seam_`: the five names fail (no rows are written).
- [ ] **Step 3: Implement** in `chelper.cpp`: use the existing slot (`set_tape_log`, `tape_log()`; T0.7, Changes 23) through a local `live()` returning it only when it is enabled; every method of the three classes calls the C function first, then `if (auto* t = live()) t->call...` with `Arg`s in the C order (a returned handle through `call_new`, an integer through `call_i`, the pointer arguments through `Arg::h(<struct name>, raw())`, arrays through `u32s` and the `{"buf":max}` of a `pull_*` output through `Arg::buf(max)` followed by `Arg::i(max)`); `SinkQueue::alloc_command_queue` logs `call_new("serialqueue_alloc_commandqueue", {}, "command_queue", cq)`.
- [ ] **Step 4: Run and see it pass.** `UT seam-green p4wrt_seam_` ends `5 passed, 0 failed, 0 skipped`; `JW JT --name s2-p4-wrt-ut --target kc_p1_tests --run './kc_p1_tests chelper_'` ends `12 passed, 0 failed, 0 skipped` (T0.1's 11 `chelper_` names plus T0.3's `chelper_trapq_matches_raw_alloc`; the filter leaves out the two W1 replay tests, so jogewindows is fine).
- [ ] **Step 5: Commit** `kc: plan 3 W.6 tape seam for trapq, stepcompress and command queues`.

### Task W.7: The tape seam, second half: kinematics, input shaper, steppersync, trdispatch, the m01 prefix (no integration)

**Files:**
- Modify: `host/src/kc/chelper/chelper.cpp`
- Test: Modify `host/test/kc/p4/test_wrt_seam.cpp`

**Interfaces:**
- Consumes: contract 4.5 and 5.2, W.6's slot and helpers; `TAPE/m01` rows 0-7, 36, 37, 43, 87, 91, 92, 178.
- Produces: rows of `cartesian_stepper_alloc`, `extruder_stepper_alloc`, `itersolve_set_trapq`, `_set_stepcompress`, `_generate_steps`, `_check_active`, `_is_active_axis`, `_calc_position_from_coord`, `_set_position`, `_get_commanded_pos`, `extruder_set_pressure_advance`, `input_shaper_alloc`, `_set_sk`, `_set_shaper_params`, `_get_step_generation_window`, `steppersync_alloc`, `_set_time`, `_flush`, `trdispatch_alloc`, `trdispatch_mcu_alloc`, `_mcu_setup`, `trdispatch_start`, `trdispatch_stop`. Those 49 `FUNCS` minus the serialqueue four of mcu (`serialqueue_alloc`, `_send`, `_set_clock_est`, `_exit`) and the never-logged ones are now all written by the facade.

- [ ] **Step 1: Write the failing tests** (each row text is built as in W.6: fixed prefix, then `"r":` + the facade's own return; the fixed parts are the references named).
```cpp
KC_TEST(p4wrt_seam_kinematics_rows) { Seam s; chelper::Trapq tq; chelper::StepCompress sc(0); auto x = chelper::StepperKinematics::cartesian('x'); auto e = chelper::StepperKinematics::extruder();
  x.set_trapq(&tq); x.set_stepcompress(&sc, 0.0125); x.set_trapq(nullptr); x.set_trapq(&tq); int g = x.generate_steps(wr_hx("0x1.999999999999ap-5")); double c = x.check_active(0.05); int a = x.is_active_axis('x'); double p = x.calc_position_from_coord(1.0, 2.0, 3.0); x.set_position(1.0, 2.0, 3.0); double q = x.commanded_pos(); e.set_pressure_advance(0.25, 0.05, 0.04);
  const auto L = s.tape.lines();   // rows 2..14 after the header and rows 0, 1 (trapq, stepcompress)
  KC_CHECK_EQ(L.at(3), wr_row(2, "0x0.0p+0", "\"fn\":\"cartesian_stepper_alloc\",\"a\":[120],\"r\":\"stepper_kinematics:0\"")); KC_CHECK_EQ(L.at(4), wr_row(3, "0x0.0p+0", "\"fn\":\"extruder_stepper_alloc\",\"a\":[],\"r\":\"stepper_kinematics:1\""));
  KC_CHECK_EQ(L.at(5), wr_row(4, "0x0.0p+0", "\"fn\":\"itersolve_set_trapq\",\"a\":[\"stepper_kinematics:0\",\"trapq:0\"]")); KC_CHECK_EQ(L.at(6), wr_row(5, "0x0.0p+0", "\"fn\":\"itersolve_set_stepcompress\",\"a\":[\"stepper_kinematics:0\",\"stepcompress:0\",\"0x1.999999999999ap-7\"]"));
  KC_CHECK_EQ(L.at(7), wr_row(6, "0x0.0p+0", "\"fn\":\"itersolve_set_trapq\",\"a\":[\"stepper_kinematics:0\",null]"));   // TAPE/m01 row 36 shape
  KC_CHECK_EQ(L.at(9), wr_row(8, "0x0.0p+0", ("\"fn\":\"itersolve_generate_steps\",\"a\":[\"stepper_kinematics:0\",\"0x1.999999999999ap-5\"],\"r\":" + std::to_string(g)).c_str()));   // TAPE/m01 row 92
  KC_CHECK_EQ(L.at(10), wr_row(9, "0x0.0p+0", ("\"fn\":\"itersolve_check_active\",\"a\":[\"stepper_kinematics:0\",\"0x1.999999999999ap-5\"],\"r\":\"" + hexfloat(c) + "\"").c_str()));   // row 91
  KC_CHECK_EQ(L.at(11), wr_row(10, "0x0.0p+0", ("\"fn\":\"itersolve_is_active_axis\",\"a\":[\"stepper_kinematics:0\",120],\"r\":" + std::to_string(a)).c_str()));
  KC_CHECK_EQ(L.at(12), wr_row(11, "0x0.0p+0", ("\"fn\":\"itersolve_calc_position_from_coord\",\"a\":[\"stepper_kinematics:0\",\"0x1.0000000000000p+0\",\"0x1.0000000000000p+1\",\"0x1.8000000000000p+1\"],\"r\":\"" + hexfloat(p) + "\"").c_str()));
  KC_CHECK_EQ(L.at(13), wr_row(12, "0x0.0p+0", "\"fn\":\"itersolve_set_position\",\"a\":[\"stepper_kinematics:0\",\"0x1.0000000000000p+0\",\"0x1.0000000000000p+1\",\"0x1.8000000000000p+1\"]"));
  KC_CHECK_EQ(L.at(14), wr_row(13, "0x0.0p+0", ("\"fn\":\"itersolve_get_commanded_pos\",\"a\":[\"stepper_kinematics:0\"],\"r\":\"" + hexfloat(q) + "\"").c_str()));
  KC_CHECK_EQ(L.at(15), wr_row(14, "0x0.0p+0", "\"fn\":\"extruder_set_pressure_advance\",\"a\":[\"stepper_kinematics:1\",\"0x1.0000000000000p-2\",\"0x1.999999999999ap-5\",\"0x1.47ae147ae147bp-5\"]")); }   // TAPE/m01 row 87
KC_TEST(p4wrt_seam_input_shaper_rows) { Seam s; auto x = chelper::StepperKinematics::cartesian('x'); auto sh = chelper::StepperKinematics::input_shaper(); int r2 = sh.set_sk(x); int r3 = sh.set_shaper_params('x', 0, nullptr, nullptr); double w = sh.step_generation_window();
  const auto L = s.tape.lines(); KC_CHECK_EQ(L.at(2), wr_row(1, "0x0.0p+0", "\"fn\":\"input_shaper_alloc\",\"a\":[],\"r\":\"stepper_kinematics:1\"")); KC_CHECK_EQ(L.at(3), wr_row(2, "0x0.0p+0", ("\"fn\":\"input_shaper_set_sk\",\"a\":[\"stepper_kinematics:1\",\"stepper_kinematics:0\"],\"r\":" + std::to_string(r2)).c_str()));
  KC_CHECK_EQ(L.at(4), wr_row(3, "0x0.0p+0", ("\"fn\":\"input_shaper_set_shaper_params\",\"a\":[\"stepper_kinematics:1\",120,0,[],[]],\"r\":" + std::to_string(r3)).c_str())); KC_CHECK_EQ(L.at(5), wr_row(4, "0x0.0p+0", ("\"fn\":\"input_shaper_get_step_generation_window\",\"a\":[\"stepper_kinematics:1\"],\"r\":\"" + hexfloat(w) + "\"").c_str())); }
KC_TEST(p4wrt_seam_steppersync_rows) { Seam s; RecordingSink sink; chelper::SinkQueue q(sink); chelper::StepCompress a(0), b(3); chelper::StepperSync ss(q.raw(), {&a, &b}, 495); ss.set_time(0.0, 1048576.0); int f = ss.flush(322000000, 0); const auto L = s.tape.lines();
  KC_CHECK_EQ(L.at(3), wr_row(2, "0x0.0p+0", "\"fn\":\"steppersync_alloc\",\"a\":[\"serialqueue:0\",[\"stepcompress:0\",\"stepcompress:1\"],2,495],\"r\":\"steppersync:0\"")); KC_CHECK_EQ(L.at(4), wr_row(3, "0x0.0p+0", "\"fn\":\"steppersync_set_time\",\"a\":[\"steppersync:0\",\"0x0.0p+0\",\"0x1.0000000000000p+20\"]"));
  KC_CHECK_EQ(L.at(5), wr_row(4, "0x0.0p+0", ("\"fn\":\"steppersync_flush\",\"a\":[\"steppersync:0\",322000000,0],\"r\":" + std::to_string(f)).c_str())); }   // TAPE/m01 row 178 shape
KC_TEST(p4wrt_seam_trdispatch_rows) { Seam s; RecordingSink sink; chelper::SinkQueue q(sink); ::command_queue* cq = q.alloc_command_queue();
  { chelper::TrDispatch td; auto m = td.mcu_alloc(q.raw(), cq, 2, 28, 27, 4294967279u); td.mcu_setup(m, 10, 20, 30, 40); td.start(1); td.stop(); }   // the pattern of chelper_trdispatch_trigger_reaches_sink
  const auto L = s.tape.lines(); KC_CHECK_EQ(L.at(2), wr_row(1, "0x0.0p+0", "\"fn\":\"trdispatch_alloc\",\"a\":[],\"r\":\"trdispatch:0\"")); KC_CHECK_EQ(L.at(3), wr_row(2, "0x0.0p+0", "\"fn\":\"trdispatch_mcu_alloc\",\"a\":[\"trdispatch:0\",\"serialqueue:0\",\"command_queue:0\",2,28,27,4294967279],\"r\":\"trdispatch_mcu:0\""));   // row 43
  KC_CHECK_EQ(L.at(4), wr_row(3, "0x0.0p+0", "\"fn\":\"trdispatch_mcu_setup\",\"a\":[\"trdispatch_mcu:0\",10,20,30,40]")); KC_CHECK_EQ(L.at(5), wr_row(4, "0x0.0p+0", "\"fn\":\"trdispatch_start\",\"a\":[\"trdispatch:0\",1]")); KC_CHECK_EQ(L.at(6), wr_row(5, "0x0.0p+0", "\"fn\":\"trdispatch_stop\",\"a\":[\"trdispatch:0\"]")); q.free_command_queue(cq); }
KC_TEST(p4wrt_seam_m01_prefix_rows) { Seam s; RecordingSink sink; chelper::SinkQueue q(sink); ::command_queue* c0 = q.alloc_command_queue(); chelper::Trapq t0; auto sk0 = chelper::StepperKinematics::cartesian('x'); chelper::Trapq t1; chelper::StepCompress sc0(0); sc0.set_invert_sdir(0); chelper::TrDispatch td0; ::command_queue* c1 = q.alloc_command_queue();
  const auto L = s.tape.lines(); const char* want[8] = {"\"fn\":\"serialqueue_alloc_commandqueue\",\"a\":[],\"r\":\"command_queue:0\"", "\"fn\":\"trapq_alloc\",\"a\":[],\"r\":\"trapq:0\"", "\"fn\":\"cartesian_stepper_alloc\",\"a\":[120],\"r\":\"stepper_kinematics:0\"", "\"fn\":\"trapq_alloc\",\"a\":[],\"r\":\"trapq:1\"",
    "\"fn\":\"stepcompress_alloc\",\"a\":[0],\"r\":\"stepcompress:0\"", "\"fn\":\"stepcompress_set_invert_sdir\",\"a\":[\"stepcompress:0\",0]", "\"fn\":\"trdispatch_alloc\",\"a\":[],\"r\":\"trdispatch:0\"", "\"fn\":\"serialqueue_alloc_commandqueue\",\"a\":[],\"r\":\"command_queue:1\""};   // TAPE/m01 rows 0-7 verbatim
  KC_CHECK_EQ(L.size(), size_t{9}); for (int k = 0; k < 8; k++) KC_CHECK_EQ(L.at(static_cast<size_t>(k) + 1), wr_row(k, "0x0.0p+0", want[k])); q.free_command_queue(c0); q.free_command_queue(c1); }
```
- [ ] **Step 2: Run and see it fail.** `UT seam2-red p4wrt_seam_`: the five new names fail.
- [ ] **Step 3: Implement** the remaining rows in `chelper.cpp` the way W.6 did: `cartesian` logs `call_new("cartesian_stepper_alloc", {Arg::ch(axis)}, "stepper_kinematics", p)` inside the static function, `extruder` and `input_shaper` likewise with no arguments; `set_trapq(nullptr)` and `set_stepcompress(nullptr, ..)` pass `Arg::h(..., nullptr)` (null); `generate_steps`, `is_active_axis`, `set_sk`, `set_shaper_params` (`Arg::ch(axis), Arg::i(n), Arg::dbls(a, n), Arg::dbls(t, n)`), `StepperSync` (`steppersync_alloc` with `Arg::handles("stepcompress", <the raw addresses>, n)` then `Arg::i(n), Arg::i(move_num)`; `flush` through `call_i`), `TrDispatch::mcu_alloc` through `call_new` with kind `trdispatch_mcu` and `mcu_setup`, `start`, `stop` through `call`.
- [ ] **Step 4: Run and see it pass.** `UT seam2-green p4wrt_seam_` ends `10 passed, 0 failed, 0 skipped`; `JV JT --name s2-p4-wrt-ut --target kc_p1_tests --run './kc_p1_tests'` ends `132 passed, 0 failed, 0 skipped` (T0.1's 131 plus T0.3's `chelper_trapq_matches_raw_alloc`; the whole executable runs on `jogelab-vm` because its two W1 replay tests read `host/test/kc/ref/w1/m.jsonl`, a link into `/shared`, and fail as "missing input" on jogewindows).
- [ ] **Step 5: Commit** `kc: plan 3 W.7 tape seam for kinematics, steppersync and trdispatch`. After this task is reviewed the controller can send exchange X4 (`s4-wrt` into `s4-mcu`: U.5-U.7 and U.11 write tape rows; contract 2.2).

### Task W.8: The tape replays: the round trip (no integration)

**Files:**
- Test: Create `host/test/kc/p4/test_wrt_roundtrip.cpp` (no source edit; this task proves W.3-W.7 together)

**Interfaces:**
- Consumes: contract 5.2 ("exact inverse of the decoder in `replay.cpp:303-585`", test `p4wrt_tape_roundtrip_replay`: `ok` and the digest equal to the digest of the same sequence run directly), `replay_tape`, `Digest`, `ReplayOptions`; the scene of `direct_inline` in `host/test/kc/p1/test_replay.cpp` (3 mm at 0.0125 mm per step, 240 steps).
- Produces: nothing new.

- [ ] **Step 1: Write the test** (the sequence is the plan 1 scene with the one explicit `serialqueue_alloc` row that mcu writes at `klippy:mcu_identify`, a `READY`, a `GLINE` and a `DRAIN`):
```cpp
KC_TEST(p4wrt_tape_roundtrip_replay) { RecordingSink sink; std::string text; size_t rows = 0; using namespace ph::kc::chelper; using Arg = chan::TapeLog::Arg;
  { chan::TapeLog tape; double now = 0.0; tape.begin("inline", "x", [&] { return now; }); set_tape_log(&tape);
    { SinkQueue q(sink); tape.call_new("serialqueue_alloc", {Arg::i(7), Arg::ch('f'), Arg::i(0)}, "serialqueue", q.raw()); Trapq tq; StepCompress sc(7); sc.fill(4200, 22, 21); sc.set_invert_sdir(0); StepperKinematics sk = StepperKinematics::cartesian('x'); sk.set_trapq(&tq); sk.set_stepcompress(&sc, 0.0125);
      StepperSync ss(q.raw(), {&sc}, 64); ss.set_time(0.0, 168e6); tape.event("READY"); sink.mark_ready(); now = 5.0; tape.gline(0); tq.append(1.0, 0.1, 0.2, 0.1, 0, 0, 0, 1, 0, 0, 0, 10, 100); sk.generate_steps(2.0); ss.flush(336000000, 0); tape.event("DRAIN"); }
    set_tape_log(nullptr); for (const std::string& l : tape.lines()) text += l + "\n"; rows = tape.size(); }
  Digest da; da.set_tags(22, 21); for (const auto& r : sink.records()) if (!r.msg.from_python) da.add(r.msg);   // the direct run's class S messages
  std::istringstream in(text); RecordingSink sink_b; Digest db; ReplayResult res = replay_tape(in, sink_b, &db, ReplayOptions());
  KC_CHECK_EQ(res.ok, true); KC_CHECK_EQ(res.exit_code, 0); KC_CHECK_EQ(res.rows, static_cast<uint64_t>(rows)); KC_CHECK_EQ(res.errorf_count, 0u);
  KC_CHECK_EQ(db.steps, uint64_t{240}); KC_CHECK_EQ(db.msgs, da.msgs); KC_CHECK_EQ(db.d_pay_hex(), da.d_pay_hex()); KC_CHECK_EQ(db.d_full_hex(), da.d_full_hex()); }
```
- [ ] **Step 2: Run it.** `UT roundtrip p4wrt_tape_roundtrip` ends `1 passed, 0 failed, 0 skipped`. A failure is a writer defect: its `error` text names the first bad row (`row <n> (line <l>)`); fix the row in the task that wrote it (W.3-W.7), never here, and run that task's tests again.
- [ ] **Step 3: Commit** `kc: plan 3 W.8 tape round trip through replay_tape`.

### Task W.9: ConfigFileObject::get_status (no integration)

**Files:**
- Modify: `host/src/kc/printer/configfile.cpp`, `host/include/ph/kc/configfile.h` (private members only)
- Test: Create `host/test/kc/p4/test_wrt_configfile.cpp`

**Interfaces:**
- Consumes: contract 4.9 (key order `config, warnings, save_config_pending, save_config_pending_items, settings`; the three warning shapes; "built once at `read_main_config`"), 5.1 (`cfg`), `K/configfile.py:457-458, 499-536`, `Loaded::config` (the merged store, autosave block last), `ConfigStore::sections/options/get_raw/name_of`, `DeprecationLog::status_warnings`, `settings()`; W.1; W.5.
- Produces: `StatusVal ConfigFileObject::get_status(double)`; private `StatusVal config_status_` (a Dict, empty until `read_main_config` builds it: Python's `status_raw_config = {}`), filled in `read_main_config`.

- [ ] **Step 1: Write the failing tests** (the autosave header is `AUTOSAVE_HEADER` of `K/configfile.py:238-241`; warning texts are those of `test_core_configfile.cpp`, F1 3.2 and 3.5).
```cpp
namespace { const char* const kHdr = "\n#*# <---------------------- SAVE_CONFIG ---------------------->\n#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n";
  std::string st(ConfigFileObject& cf) { std::string o; chan::json_status(o, cf.get_status(0.0), false); return o; } }
KC_TEST(p4wrt_configfile_status_key_order) { TestPrinter tp(""); auto r = tp.root("[sec]\nopt: 1\n"); std::vector<std::string> k; StatusVal v = r.cf->get_status(0.0); for (const auto& e : v.entries()) k.push_back(e.first);
  KC_CHECK_EQ(k, (std::vector<std::string>{"config", "warnings", "save_config_pending", "save_config_pending_items", "settings"})); }
KC_TEST(p4wrt_configfile_status_config_dict) { TestPrinter tp(""); const std::string text = std::string("[sec]\nopt: 1\nrate: 0.5\n") + kHdr + "#*# [saved]\n#*# val = 3\n";
  auto early = std::make_shared<ConfigFileObject>(*tp.printer, load_text(tp.env, text)); KC_CHECK_EQ(st(*early), wr_S("{\"config\":{},\"warnings\":[],\"save_config_pending\":false,\"save_config_pending_items\":{},\"settings\":{}}"));   // nothing before read_main_config
  early->read_main_config(); KC_CHECK_EQ(st(*early), wr_S("{\"config\":{\"sec\":{\"opt\":\"1\",\"rate\":\"0.5\"},\"saved\":{\"val\":\"3\"}},\"warnings\":[],\"save_config_pending\":false,\"save_config_pending_items\":{},\"settings\":{}}")); }   // the merged config: regular text, then the autosave block; every value is the raw text
KC_TEST(p4wrt_configfile_status_warnings_shapes) { TestPrinter tp(""); auto r = tp.root("[sec]\nold: 1\n"); Config s = r.cfg.getsection("sec"); r.cf->runtime_warning("hello"); s.deprecate("old"); s.deprecate("old", std::string("x"));
  KC_CHECK_EQ(st(*r.cf).substr(st(*r.cf).find("\"warnings\"")), wr_S("\"warnings\":[{\"type\":\"runtime_warning\",\"message\":\"hello\"},{\"type\":\"deprecated_option\",\"message\":\"Option 'old' in section 'sec' is deprecated.\",\"section\":\"sec\",\"option\":\"old\"},{\"type\":\"deprecated_value\",\"value\":\"x\",\"message\":\"Value 'x' in option 'old' in section 'sec' is deprecated.\",\"section\":\"sec\",\"option\":\"old\"}],\"save_config_pending\":false,\"save_config_pending_items\":{},\"settings\":{}}")); }
KC_TEST(p4wrt_configfile_status_settings_kinds) { TestPrinter tp(""); auto r = tp.root("[sec]\nopt: 1\nrate: 0.5\nrows: 1, 2\n"); Config s = r.cfg.getsection("sec"); s.getint("opt"); s.getfloat("rate"); s.getintlist("rows"); r.cf->check_unused_options(r.cfg);
  KC_CHECK_EQ(st(*r.cf).substr(st(*r.cf).find("\"settings\"")), wr_S("\"settings\":{\"sec\":{\"opt\":1,\"rate\":{\"f\":\"0x1.0000000000000p-1\"},\"rows\":[1,2]}}}")); }   // typed values; a Tuple is a List
KC_TEST(p4wrt_s_cfg_from_real_configfile) { TestPrinter tp(""); auto r = tp.root("[sec]\nopt: 1\n"); tp.printer->registry().set("gcode", nullptr); tp.rec.s.enable(true); tp.printer->write_s_record(0, "G90");   // the same hash as W.5's vector: the real status equals the fake one
  KC_CHECK_EQ(tp.rec.s.lines().at(0), wr_S("{\"i\":0,\"cmd\":\"G90\",\"status\":{},\"pt\":null,\"cpos\":null,\"cfg\":\"1a9101209e1c6f4c99a1b1de4ff382962af129b30fa6baecb285a485d6da922f\"}")); }
```
- [ ] **Step 2: Run and see it fail.** `UT cfgstat-red p4wrt_configfile_status` and `UT cfgstat-red2 p4wrt_s_cfg_from`: failures (the T0.7 stub of `ConfigFileObject::get_status` in `configfile.cpp` throws `NotPortedError`).
- [ ] **Step 3: Implement** `get_status` and the `read_main_config` build in `configfile.cpp`: `config_status_` = Dict of `loaded_->config->sections()` in stored order, key `name_of(section)`, value a Dict over `options(name, out)` (own options then `[DEFAULT]` keys) with `StatusVal::str(get_raw(name, option))`; `get_status` returns a Dict with `config` = `config_status_`, `warnings` = a List with one Dict per `deprecations_.status_warnings()` entry (`type`, then `value` only for `deprecated_value`, then `message`, then `section` and `option` unless the type is `runtime_warning`: contract 4.9 key order), `save_config_pending` = `StatusVal::boolean(false)` and `save_config_pending_items` an empty Dict (W.10 replaces both), `settings` = a Dict of `settings()` grouped by section in list order with each `PyVal` converted (None, Bool, Int, Float to `real`, Str, Tuple to List recursively).
- [ ] **Step 4: Run and see it pass.** `UT cfgstat-green p4wrt_configfile_status` ends `4 passed, 0 failed, 0 skipped`; `UT cfgstat-green2 p4wrt_s_cfg_from` ends `1 passed, 0 failed, 0 skipped`; `JW JT --name s2-p4-wrt-ut --target kc_p3_tests --run './kc_p3_tests core_configfile'` ends `0 failed` with n equal to the number of listed `core_configfile` names.
- [ ] **Step 5: Commit** `kc: plan 3 W.9 ConfigFileObject::get_status`.

### Task W.10: ConfigFileObject set, remove_section and the pending state (D12; no integration)

**Files:**
- Modify: `host/src/kc/printer/configfile.cpp`, `host/include/ph/kc/configfile.h` (private members only)
- Test: Modify `host/test/kc/p4/test_wrt_configfile.cpp`

**Interfaces:**
- Consumes: contract 4.9 (`set`, `remove_section`, `save_config_pending`), D12, `K/configfile.py:317-343` (in Python these act on `ConfigAutoSave.fileconfig`, the AUTOSAVE BLOCK alone built at `:310`, not on the merged config), `ph::gc::py_float_repr` (`ph/gcode_rt/py_num.h`); W.9.
- Produces: `set`, `remove_section`, `save_config_pending()` and the live `save_config_pending` and `save_config_pending_items` of `get_status`; private `std::vector<std::string> save_sections_` (the section names of `loaded_->autosave->sections()`, i.e. `fileconfig.sections()`; options are not mirrored: `SAVE_CONFIG` is plan 4's), `std::vector<std::pair<std::string, std::optional<std::vector<std::pair<std::string, std::string>>>>> pending_` (insertion order; a nullopt value is Python `None`), `bool save_pending_ = false`.

- [ ] **Step 1: Write the failing tests** (the behaviour is the Python at `:317-343`; the contract's "a section in the file text" is the autosave block: a section of the regular text is not in `fileconfig`).
```cpp
namespace { std::string items(ConfigFileObject& cf) { std::string o = st(cf); size_t p = o.find("\"save_config_pending\""); return o.substr(p, o.find(",\"settings\"") - p); } }
KC_TEST(p4wrt_configfile_set_str_forms) { TestPrinter tp(""); auto r = tp.root("[sec]\nopt: 1\n"); const std::pair<PyVal, const char*> c[] = {{PyVal::integer(5), "5"}, {PyVal::real(0.1), "0.1"}, {PyVal::real(1e-07), "1e-07"}, {PyVal::real(3.0), "3.0"}, {PyVal::boolean(true), "True"}, {PyVal::none(), "None"}, {PyVal::str("a b"), "a b"}};
  std::string want = "\"save_config_pending\":true,\"save_config_pending_items\":{\"s\":{"; for (size_t k = 0; k < 7; k++) { r.cf->set("s", "o" + std::to_string(k), c[k].first); want += std::string(k ? "," : "") + "\"o" + std::to_string(k) + "\":\"" + c[k].second + "\""; }
  KC_CHECK_EQ(items(*r.cf), want + "}}"); bool threw = false; try { r.cf->set("s", "t", PyVal::tuple({PyVal::integer(1)})); } catch (const std::logic_error&) { threw = true; } KC_CHECK_EQ(threw, true); }   // str(value): Python reprs; no caller sets a tuple
KC_TEST(p4wrt_configfile_set_pending_order) { TestPrinter tp(""); auto r = tp.root("[sec]\nopt: 1\n"); r.cf->set("bed_mesh preload", "points", PyVal::str("0.1")); r.cf->set("skew x", "a", PyVal::str("1")); r.cf->set("bed_mesh preload", "extra", PyVal::str("2")); r.cf->set("bed_mesh preload", "points", PyVal::str("0.3"));
  KC_CHECK_EQ(items(*r.cf), wr_S("\"save_config_pending\":true,\"save_config_pending_items\":{\"bed_mesh preload\":{\"points\":\"0.3\",\"extra\":\"2\"},\"skew x\":{\"a\":\"1\"}}")); }   // an existing section and option keep their place and take the new value
KC_TEST(p4wrt_configfile_remove_section_cases) { TestPrinter tp(""); auto r = tp.root(std::string("[sec]\nopt: 1\n") + kHdr + "#*# [saved]\n#*# val = 3\n"); ConfigFileObject& cf = *r.cf;
  cf.remove_section("nosuch"); cf.remove_section("sec"); KC_CHECK_EQ(cf.save_config_pending(), false); KC_CHECK_EQ(items(cf), wr_S("\"save_config_pending\":false,\"save_config_pending_items\":{}"));   // not in the autosave block: no change (the regular text is not `fileconfig`)
  cf.remove_section("saved"); KC_CHECK_EQ(items(cf), wr_S("\"save_config_pending\":true,\"save_config_pending_items\":{\"saved\":null}"));
  cf.set("x", "o", PyVal::str("1")); cf.remove_section("x"); KC_CHECK_EQ(items(cf), wr_S("\"save_config_pending\":true,\"save_config_pending_items\":{\"saved\":null,\"x\":null}"));   // set this session: removed, kept as None
  cf.set("saved", "val", PyVal::str("9")); KC_CHECK_EQ(items(cf), wr_S("\"save_config_pending\":true,\"save_config_pending_items\":{\"saved\":{\"val\":\"9\"},\"x\":null}")); }   // a pending None becomes a new Dict in its place
KC_TEST(p4wrt_configfile_save_pending_flag) { TestPrinter tp(""); auto r = tp.root("[sec]\nopt: 1\n"); KC_CHECK_EQ(r.cf->save_config_pending(), false); r.cf->remove_section("nosuch"); KC_CHECK_EQ(r.cf->save_config_pending(), false); r.cf->set("s", "o", PyVal::integer(1)); KC_CHECK_EQ(r.cf->save_config_pending(), true); }
```
The `elif` of `:336-343` (a pending Dict section that `fileconfig` lacks) cannot be reached through `set` and `remove_section`; it is implemented as written and has no test.
- [ ] **Step 2: Run and see it fail.** `UT cfgset-red p4wrt_configfile_` : the four new names fail (the T0.7 stubs throw).
- [ ] **Step 3: Implement** in `configfile.cpp`: the constructor fills `save_sections_` from `loaded_->autosave->sections()` (`name_of`); `set` throws `std::logic_error("ConfigFileObject::set: tuple value")` for a Tuple, else `svalue` = Int decimal, Float `ph::gc::py_float_repr`, Str as is, Bool `True`/`False`, None `None`; it appends the section to `save_sections_` when absent (case-sensitive, as `has_section`), then in `pending_`: a missing or None section becomes a new empty option list in its place (appended when missing), the option is replaced in place or appended, `save_pending_ = true`; `remove_section` follows `:331-343` (`save_sections_` holds it: erase it, `pending_[section]` = None in place or appended, flag; else only when `pending_` holds a non-None entry for it: erase that entry, flag); `get_status` builds `save_config_pending_items` as a Dict (None entries `StatusVal::none()`) and `save_config_pending` from `save_pending_`.
- [ ] **Step 4: Run and see it pass.** `UT cfgset-green p4wrt_configfile_` ends `8 passed, 0 failed, 0 skipped` (the four status tests of W.9 and these four).
- [ ] **Step 5: Commit** `kc: plan 3 W.10 ConfigFileObject set, remove_section and the pending state`.

### Task W.11: Merge-readiness check and the as-built note (A-SET COMPLETE: the controller can merge `s4-wrt` after this task)

**Files:**
- Create: `docs/dev/kc-as-built-p4-wrt.md`

**Interfaces:**
- Consumes: contract 2.1 (last paragraph), 3.4 (the G2 run before the merge), 8.4, 10.2; T0.1's baseline counts (in `docs/dev/kc-as-built-p4-base.md`): `kc_t0_tests` 6, `kc_p2_tests` 67, `kc_p3_tests` 337, and `kc_p1_tests` 131 on `jogelab-vm` (132 after T0.3's `chelper_trapq_matches_raw_alloc`).
- Produces: the note; the verdict lines below.

- [ ] **Step 1: The units.** `JW JT --name s2-p4-wrt-ut --target kc_t0_tests --target kc_p2_tests --target kc_p3_tests --target kc_p4_tests --run 'for e in kc_t0_tests kc_p2_tests kc_p3_tests kc_p4_tests; do echo "== $e"; ./$e | tail -n 1; done; ./kc_p4_tests p4wrt_ | tail -n 1; ./kc_p4_tests --list | grep -c ^p4wrt_'`: the three counts equal T0.1's (`6`, `67` and `337` passed, 0 failed, 0 skipped), `kc_p4_tests` ends `43 passed, 0 failed, 0 skipped` (the `p4t0_` pair and the 41 names of this track), the `p4wrt_` filter prints `41 passed, 0 failed, 0 skipped` and the `--list` count is `41` (3 json, 4 slog, 9 tape, 5 swrite, 10 seam, 1 roundtrip, 8 configfile, 1 `p4wrt_s_cfg_from_real_configfile`). Then `JV JT --name s2-p4-wrt-ut --target kc_p1_tests --run './kc_p1_tests | tail -n 1'` ends `132 passed, 0 failed, 0 skipped` (T0.1's 131 plus T0.3's PR9 test): `kc_p1_tests` needs `/shared` for its two W1 replay tests, so its whole-executable count runs on `jogelab-vm`, never on jogewindows.
- [ ] **Step 2: Sanitizers.** `JW JT --name s2-p4-wrt-san --target kc_p4_tests --run 'cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo "asan-init kc_p4_tests $(nm kc_p4_tests | grep -c __asan_init)" && ./kc_p4_tests p4wrt_ 2>&1 | tail -n 3'`: `asan-init kc_p4_tests` above 0, last line `41 passed, 0 failed, 0 skipped`, no `AddressSanitizer` or `runtime error:` line.
- [ ] **Step 3: G2 stages 1 and 2** (3.4: `chelper.cpp` changed; stage 2 regenerates the references of every non-`w1` id, one noble job each): `KG G2 --track p4 --only 1,2` prints no `[FAIL`, ends no stage without an `[ok]` line, and prints `build jogewindows kc_replay kc_digest kc_p1_tests smoke ok` and a `g2 replay M-class tapes compared <n> (minimum <min>) [ok]` line (`--only` prints no verdict line).
- [ ] **Step 4: Guard and branch gate.** `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok`; `KG G5 --track p4 --branch` on the clean committed tree (nothing uncommitted: it reads HEAD): with the base's stub `g5.sh` (the gate track is not in this branch's history) every stage except `paths` and `old` (the shared stages, which print their own `[ok]` lines) prints `g5 <stage> partial (needs the gate track) [ok]`, and the last line starts `GATE G5: PASS (partial:`; with the gate track's `g5.sh` in the history, stages `inputs`, `build`, `pi`, `paths`, `old` end `[ok]`, stage 3 prints `g5 unit p4wrt: 41 passed, 0 failed, 0 skipped [ok]` and `g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]` (the other groups print a `needs <token>` partial note), `ckpt` prints its partial note `needs HO-A` and `run`, `compare`, `fuzz`, `sanitizers` print `needs HO-B` until the merged tree (8.4); the last line is then `GATE G5: PASS (partial: ...)` naming at least `ckpt`, `run`, `compare`, `fuzz` and `sanitizers`. The first integration verdict of this track is the controller's HO-A checkpoint: `g5 ckpt: m21 tape and M classes equal [ok]`.
- [ ] **Step 5: Write `docs/dev/kc-as-built-p4-wrt.md`**: frozen interfaces (the private members of W.2-W.10, `wrt_testenv.h`, `chan_t.h` inline with the reason of W.3, `write_s_record` in `chan_s.cpp`, the `TapeLog::begin` rules); measured numbers (the counts of steps 1-3, the replay row count of W.8, the three `cfg` vector hashes); deviations (inline `TapeLog`, `write_s_record` location, `SLog::record` upper-cases `cmd`, `save_sections_` mirrors section names only); UNVERIFIED carried forward (the raw option text of a multi-line `points` value is checked only by the `cfg` of `p09` at G7; `ModuleRegistry::set("gcode", nullptr)` in the S tests; a freed address reused by a new object would throw `std::logic_error` from `call_new`, as Python raises `HarnessError`; `trapq_extract_old` and `stepcompress_extract_old` rows are written when unmuted though no replay row exists for them). Commit `kc: plan 3 W.11 wrt as-built note`.
