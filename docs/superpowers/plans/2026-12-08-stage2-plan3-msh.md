# Stage 2 Plan 3, msh track (py_json, ZMesh, MoveSplitter, BedMesh, profiles, skew, exclude_object, named_offsets)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the mesh family: `py_json`, `ZMesh`, `MoveSplitter`, `BedMesh` with its commands and profiles, `skew_correction`, `exclude_object` and the `named_offsets` transform.

**Architecture:** Pure numerics and texts against fakes first (B.1-B.16), then the profile and finalize work that needs wrt's `configfile.set` (HO-A), the skew trig and offsets after HO-N, and an integration task against G7; there is no A-set.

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

## Track msh

Branch `s4-msh` in `/home/joseph/klipper-esp32-full/wt-s4-msh` (contract 2.1), forked at HO-0. The track delivers the runtime of the BedMesh family (`ZMesh` with bicubic, lagrange and direct sampling, `MoveSplitter`, `ProfileManager`, the six commands, `probe_finalize`, native `ADAPTIVE`, status), `skew_correction`, `exclude_object`, the `named_offsets` transform and `py_json` (contract 4.18); it retires 19 plan 2 shells (7 `bed_mesh`, 5 `skew`, 5 `exclude_object`, 2 `named_offsets`; contract 7.1).
There is no A-set: `msh` merges once, after HO-C and before HO-D (contract 2.2), and hands nothing to another track. Waits for: nothing in B.1 to B.16 (fakes only); HO-A in B.17 to B.19 (wrt's `ConfigFileObject::set` and `remove_section`, D12); HO-N in B.20 and B.21 (`py_tan`, `py_acos`, `py_degrees`, `py_isclose`); HO-A, HO-M, HO-B, HO-C and HO-N all in B.22 (`ProbePointsHelper`, the probe seam and the toolhead chain run the P scenarios).
Gate that closes it: the `p4msh_` group (78 tests), then `kc_gate.sh G7 --track p4 --branch` (B.22), then milestone D on the merged tree (the controller, `G7 --track m`: contract 2.1 last paragraph, 8.3, 8.4).

Track conventions (every task). Cluster jobs only (the owner's rule: every compile, test, reference run and batch job runs on the jogelab cluster over all capable nodes, never on the 2-core laptop); the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash -n` and text filters (`sed`, `awk`, `cmp`, `diff`, `sort`, `wc`, `tr`; write `command grep`, plain `grep` only inside run strings); never python (not even `python3 --version`), cmake, ninja, a compiler or a test executable. Run from `/home/joseph/klipper-esp32-full/wt-s4-msh`. Shorthands, written out literally: `JT` = `host/tools/jogelab-test.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000` (musl, every unit run); `UT <n> <filter>` = `JW JT --name s2-p4-msh-ut --target kc_p4_tests --run './kc_p4_tests <filter>'`; `UP <n> <filter>` = the same with `kc_p3_tests` and name `s2-p4-msh-ut` (plan 2 regressions: pass when the last line has `0 failed, 0 skipped` and a positive count); `KG <args>` = `GATE_PREFIX=s2-p4-msh- bash host/tools/kc_gate.sh --track p4 <args>`. Job names are `s2-p4-msh-<what>` (contract 2.1; a measurement outside a gate: `s2-p4-msh-meas-<what>`). A C++ unit run passes when its last line is `<k> passed, 0 failed, 0 skipped` with k the number the step names (every name holds `p4msh_` once at position 0; the registry filter is a SUBSTRING match; exit 77 is a failure); a "see it fail" run stops with a compile error naming the new symbol or fails on the stub text `<site>: plan 3`. A Python unittest run (none is planned) passes when its last line is exactly `OK` with no skipped test. Run strings hold no single quote (inner quotes are double). Test files keep every helper in an anonymous namespace (contract 3.7); the shared helpers are in `host/test/kc/p4/msh_testenv.h` (B.3), every name prefixed `Ms`, `ms_` or `kMs`; `KC_CHECK_EQ` binds its first argument with `auto&&`, so a `StatusVal` that `get_status` returns is first bound to a local (`StatusVal st = ...;`) before a reference or pointer is read out of it. A test body opens with `MsRig r(ms_cfg()); auto &f = r.f, &c = r.c;` (the `MsRig r(...)` of a test that shows another config replaces the first statement; `f` is the fixture, `c` the chain of fakes) and loads the unit it tests with `r.bed_mesh()`, `r.skew()` or `r.exclude()` (each loads the section, calls `handle_connect()` and returns the `shared_ptr`). Klipper lines are `K/extras/<file>:<line>`; `F4 <n>` is provenance only (every value a step needs is in the step); `RES/unit:<name>` is the result of the REAL pinned module on the cluster (`F4-evidence/results/res_unit.jsonl`). Numerics (the core builds with `-ffp-contract=off`): write each expression in Python's left-to-right order and never regroup; `min` and `max` of two values are `pynum::py_min`, `py_max`; `sum([...])` of reals is `py_sum`; `round(x, n)` is `py_round`; `int(math.floor(x))` is `py_int(std::floor(x))`; a division whose divisor can be 0 is `py_div`; `sqrt` is `py_sqrt`; int `%` and `//` are `py_mod_i`, `py_floordiv_i`; `"%.6f" % x`, `%f`, `%d` of a real (truncation) are `std::snprintf`; `str(float)` and `repr(float)` are `ph::gc::py_float_repr`; the `isclose` of `bed_mesh.py:25-26` is `bed_mesh_isclose` (B.4), never `py_isclose`. A command body replaces the `motion_shell_handler(<label>, 3)` argument of the plan 2 registration with `[this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step { ...; return ph::gc::Step::done(); }` (D21); label, help text and registration order stay; errors are `ph::kc::CommandError` (D9); where Python has `gcmd.respond_info` the handler calls `gcmd.respond_info` (tests read `MsReply::out`), where it has `self.gcode.respond_info` it calls `printer_.gcode().respond_info` (tests read `ms_k`). Contract rules 4, 6 and 7 hold for every code text (no marker word; none of the rule-6 words in `host/include/ph/kc` and `host/src/kc`; no new `dynamic_cast`; no personal name or LAN address). New files start `// SPDX-License-Identifier: GPL-3.0-only`. Commits: `git commit -m "kc: plan 3 B.<n> <title>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed.

### Task B.1: `py_json_loads` (no integration)
**Files:**
- Create: `host/test/kc/p4/test_msh_pyjson.cpp`
- Modify: `host/src/kc/motion/py_json.h` and `py_json.cpp` (T0.7's stubs; keep the two declarations of contract 4.18)
**Interfaces:**
- Consumes: contract 4.18 (grammar and rules of `loads`), 4.1 (`StatusVal`).
- Produces: `StatusVal py_json_loads(std::string_view)`: a number token without `.`, `e`, `E` is an Int, any other a Float read by `std::strtod` on the token; strings decode `\" \\ \/ \b \f \n \r \t \uXXXX` (surrogate pairs) to UTF-8 and a raw control character below 0x20 is an error; `NaN`, `Infinity`, `-Infinity` are Floats; a repeated key keeps its first place with the last value; every error is `KcError("json: <reason>")`; 3 tests.
- [ ] **Step 1: Write the failing tests** (`ms_what_of` is a file-local helper until B.3 moves it into the shared header; the file opens with it):
```cpp
#include <functional>
namespace {   // B.3 replaces this block by the ms_what_of of msh_testenv.h
std::string ms_what_of(const std::function<void()>& fn) { try { fn(); } catch (const std::exception& e) { return e.what(); } return std::string(); }
}  // namespace
KC_TEST(p4msh_pyjson_int_float_kinds) {   // contract 4.18: 1 and 1.0 stay apart (value encoding V)
  auto k = [](const char* t) { return py_json_loads(t).kind(); };
  CHECK(k("1") == StatusVal::Kind::Int); CHECK(k("-0") == StatusVal::Kind::Int); CHECK(k("1.0") == StatusVal::Kind::Float); CHECK(k("1e0") == StatusVal::Kind::Float);
  StatusVal v = py_json_loads("[100,100.5]"); CHECK(v.items()[0].kind() == StatusVal::Kind::Int); KC_CHECK_EQ(v.items()[0].as_int(), (int64_t)100); KC_CHECK_BITS_EQ(v.items()[1].as_real(), 100.5);
  KC_CHECK_BITS_EQ(py_json_loads("0.1").as_real(), 0.1); KC_CHECK_BITS_EQ(py_json_loads("1E-2").as_real(), 0.01);
}
KC_TEST(p4msh_pyjson_strings_and_nonfinite) {   // CPython json.decoder: escapes, NaN and the infinities, whitespace, duplicate keys
  StatusVal v = py_json_loads(" {\"a\": [true, false, null, \"x\\u00e9\\n\"], \"b\": NaN, \"c\": -Infinity, \"a\": 7} ");
  KC_CHECK_EQ(v.entries().size(), (size_t)3); KC_CHECK_EQ(v.entries()[0].first, std::string("a")); KC_CHECK_EQ(v.find("a")->as_int(), (int64_t)7); CHECK(std::isnan(v.find("b")->as_real())); CHECK(v.find("c")->as_real() < 0 && std::isinf(v.find("c")->as_real()));
  StatusVal w = py_json_loads("[true, false, null, \"x\\u00e9\\n\"]"); CHECK(w.items()[0].as_bool()); CHECK(w.items()[2].kind() == StatusVal::Kind::None); KC_CHECK_EQ(w.items()[3].as_str(), std::string("x\xc3\xa9\n"));
}
KC_TEST(p4msh_pyjson_malformed_text) {   // each is a KcError starting "json: "; the last token exceeds int64 (contract 4.18)
  for (const char* t : {"", "[1,", "{\"a\" 1}", "01", "1.", ".5", "+1", "[1] x", "tru", "\"\\q\"", "\"a\nb\"", "12345678901234567890"}) KC_CHECK_EQ(ms_what_of([&] { py_json_loads(t); }).rfind("json: ", 0), (size_t)0);
}
```
- [ ] **Step 2: See them fail.** `UT 1 p4msh_pyjson_` ends `0 passed, 3 failed, 0 skipped` with `py_json_loads: plan 3`.
- [ ] **Step 3: Implement** `py_json_loads` as one recursive-descent parser over an index (no depth limit).
- [ ] **Step 4: See it pass.** `UT 1 p4msh_pyjson_` ends `3 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.1 py_json loads".

### Task B.2: `py_json_dumps` (no integration)
**Files:**
- Modify: `host/src/kc/motion/py_json.cpp`, `host/test/kc/p4/test_msh_pyjson.cpp`
**Interfaces:**
- Consumes: contract 4.18 (`dumps` defaults); `ph::gc::py_float_repr`.
- Produces: `std::string py_json_dumps(const StatusVal&)`: separators `", "` and `": "`, `ensure_ascii` (UTF-8 to `\uXXXX`, a non-BMP code point as a surrogate pair; `"` `\` `\n` `\r` `\t` `\b` `\f` escaped, other controls `\u00XX`), Dict in insertion order, a Float through `py_float_repr` (`NaN`, `Infinity`, `-Infinity`), an Int in decimal, `true`, `false`, `null`; 2 tests.
- [ ] **Step 1: Write the failing tests**:
```cpp
KC_TEST(p4msh_pyjson_dumps_separators_and_repr) {   // contract 4.18
  KC_CHECK_EQ(py_json_dumps(py_json_loads("{\"a\":1.5,\"b\":[1,2.0]}")), std::string("{\"a\": 1.5, \"b\": [1, 2.0]}")); KC_CHECK_EQ(py_json_dumps(StatusVal::real(0.1 + 0.2)), std::string("0.30000000000000004"));
  KC_CHECK_EQ(py_json_dumps(StatusVal::list()), std::string("[]")); KC_CHECK_EQ(py_json_dumps(StatusVal::dict()), std::string("{}"));
}
KC_TEST(p4msh_pyjson_dumps_ascii_nonfinite_order) {   // CPython json.encoder defaults
  KC_CHECK_EQ(py_json_dumps(StatusVal::str("x\xc3\xa9\"\n")), std::string("\"x\\u00e9\\\"\\n\""));
  KC_CHECK_EQ(py_json_dumps(StatusVal::real(INFINITY)), std::string("Infinity")); KC_CHECK_EQ(py_json_dumps(StatusVal::real(-INFINITY)), std::string("-Infinity"));
  StatusVal d = StatusVal::dict(); d.set("z", StatusVal::integer(1)); d.set("a", StatusVal::boolean(true)); d.set("m", StatusVal::none()); KC_CHECK_EQ(py_json_dumps(d), std::string("{\"z\": 1, \"a\": true, \"m\": null}"));
}
```
- [ ] **Step 2: See them fail.** `UT 2 p4msh_pyjson_dumps` ends `0 passed, 2 failed, 0 skipped` with `py_json_dumps: plan 3`.
- [ ] **Step 3: Implement** `py_json_dumps` (a recursive writer into one string).
- [ ] **Step 4: See it pass.** `UT 2 p4msh_pyjson_` ends `5 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.2 py_json dumps".

### Task B.3: Test environment (no integration)
**Files:**
- Create: `host/test/kc/p4/msh_testenv.h`, `host/test/kc/p4/test_msh_env.cpp`
- Modify: `host/test/kc/p4/test_msh_pyjson.cpp` (use the shared `ms_what_of`)
**Interfaces:**
- Consumes: contract 3.1 (`p4_testenv.h`), 3.7; the models `host/test/kc/p3/motion_testenv.h` (`MotionFixture` and its config constants: another executable's directory, copy, never include), `test_motion_bedmesh.cpp` (`FakeToolHead`), `test_misc_offsets.cpp` (`FakeGCodeMove`); contract 4.11 (`ToolHead::get_extruder_name`), `units/tuning_tower.h`, `host/src/kc/motion/probe_impl.h` (`PrinterProbe`, `probe_offsets()`).
- Produces (anonymous namespace): `MsFixture` (the `MotionFixture` copy: the contract-mandated duplication of Changes 29, X-09; reviewers do not raise it; the members and API of `MotionFixture`: `MsFixture f(cfg, sections = false)`, `f.printer`, `f.root`, `f.cf`, `f.rows()`); `kMsBedMeshDefault` (`"speed: 200\nhorizontal_move_z: 5\nmesh_min: 20, 20\nmesh_max: 180, 180\nprobe_count: 5, 5\n"`, contract 6.1) and `ms_cfg(bed_mesh_body = kMsBedMeshDefault, extra = "")` (the bare1 text of `kMcu`, printer, three steppers and extruder, then `[probe]` with pin `^PA3`, `x_offset -20`, `y_offset -10`, `z_offset 1.2`, `speed 15`, `lift_speed 50`, `[bed_mesh]` with the body, `[skew_correction]`, `[exclude_object]`, then `extra`); `kMsStoredProfile` (`[bed_mesh prof1]`: `version: 1`, `points` of `kMsM3` as three indented `%.6f` rows, `x_count: 3`, `y_count: 3`, `mesh_x_pps: 2`, `mesh_y_pps: 2`, `algo: lagrange`, `tension: 0.2`, `min_x: 20.0`, `max_x: 140.0`, `min_y: 20.0`, `max_y: 100.0`); `kMsAutosaveHeader` (`AUTOSAVE_HEADER` of `K/configfile.py:238-241`: an empty line, `#*# <---------------------- SAVE_CONFIG ---------------------->`, `#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.`, `#*#`) and `ms_autosave(text)` (the header followed by every line of `text` prefixed `#*# `, an empty line becoming `#*#`) and `ms_cfg_saved(bed_mesh_body, saved_text, extra = "")` (`ms_cfg(bed_mesh_body, extra)` followed by `ms_autosave(saved_text)`: the sections of `saved_text` sit in the AUTOSAVE BLOCK, the only place where `ConfigFileObject::remove_section` acts on a section that the file already holds, contract 4.9 and Changes 26; the merged config still contains them, so `ProfileManager` reads them as stored profiles); `kMsSkewProfiles` (`[skew_correction p1]`: `xy_skew: 0.0021223946974441455`, `xz_skew: 0`, `yz_skew: 0`; `[skew_correction p2]`: `0.0625`, `0.03125`, `0.015625`); `kMsParams4`, `kMsParamsL3`, `kMsParamsD4` (`MeshParamList`, key order `x_count y_count mesh_x_pps mesh_y_pps algo tension min_x max_x min_y max_y`; `kMsParams4` = 4, 4, 2, 2, `bicubic`, 0.2, 20., 140., 20., 110.; `kMsParamsL3` = it with `lagrange`, counts 3, 3, `max_y` 100.; `kMsParamsD4` = it with `direct`, pps 0, 0), `kMsM4` (`{{0.01,0.02,0.035,0.05},{0.015,0.022,0.04,0.061},{0.005,0.018,0.033,0.047},{-0.01,0.0,0.021,0.039}}`), `kMsM3` (`{{0.01,0.02,0.035},{0.015,0.022,0.04},{0.005,0.018,0.033}}`); `ms_params(x_count, y_count, pps, algo, min_x, max_x, min_y, max_y)`; `ms_ramp(rows, cols)` (`0.125 * (i + j)`); `ms_positions(n, z0)` (n rows `{0., 0., z0 + 0.125 * i}`); `ms_bits_eq(const std::vector<double>&, std::initializer_list<double>)`; `struct MsToolHead : ToolHead, MoveTransform` (public `pos`, `moves` (`std::vector<std::pair<std::vector<double>, double>>`), `extruder = "extruder"`; `move` records and copies the position into `pos`; `get_position` returns `pos`; `get_extruder_name` returns `extruder`; the other ToolHead functions are no-ops); `struct MsGCodeMove : GCodeMove` (`resets`, `calls`, `last`, `last_force`; `set_move_transform(t, force)` counts, records and returns the transform installed before, initially the `MsToolHead`); `struct MsTuningTower : TuningTower` (`bool active`); `MsChain` (`gm`, `th`, `tt` shared pointers) and `struct MsRig { MsFixture f; MsChain c; explicit MsRig(const std::string& cfg); std::shared_ptr<BedMesh> bed_mesh(); std::shared_ptr<PrinterSkew> skew(); std::shared_ptr<ExcludeObject> exclude(); std::shared_ptr<PrinterProbe> probe(); }` (the constructor registers one `MsGCodeMove`, `MsToolHead` and `MsTuningTower` under `gcode_move`, `toolhead`, `tuning_tower`; the loaders use `load_object` and `handle_connect()`; `probe()` is `load_object(root, "probe", Printer::OnMissing::Raise, lbl::PrinterReadConfig)` then `lookup_as<PrinterProbe>("probe")` (`probe_impl.h`), as plan 2's `load_probe` of `test_motion_probe.cpp`: the `[mcu]` of `ms_cfg` is already loaded by the fixture's early hook `mcu`, so it loads nothing else first, and it needs no `connect()` (`print_generated_points` reads only `probe_offsets()`); a rig that does not call it has no `probe` object, `bed_mesh.py:373-376` then takes the offsets 0, 0); `struct MsReply { std::string error; std::vector<std::string> out; }` and `MsReply ms_run(MsFixture&, const std::string& line)` (ready table; `parse_line`; `reparse_extended()` for an extended entry; calls the handler as the loop does; `error` is the text of a `ph::gc::CommandError` or `ph::kc::CommandError`, `"<no such command>"` when none; any other exception propagates; `out` = the respond texts of `gcmd`); `ph::gc::GCodeCommand ms_command(line, std::vector<std::string>* out = nullptr)` (the same sequence as `ms_run`: `parse_line`, then a `GCodeCommand(cmd, origline, params, false, respond)` whose respond function appends to `*out` when it is set, then `reparse_extended()` when `!ph::gc::is_traditional_gcode(cmd)`: `X` and every `BED_MESH_*` line are extended, and without the reparse every value keeps the leading `=` of the traditional split, so `PROBE_COUNT=5` would read `=5`; `gcode.py:139-140`); `std::vector<std::string> ms_k(MsFixture&, size_t n0)` (the `text` of every K row after row `n0`; `\n` and `\"` unescaped); `ms_what_of(F)`; `struct MsYields { int n = 0; std::function<void()> fn(); }`; 1 test.
- [ ] **Step 1: Write the failing test** in `test_msh_env.cpp`:
```cpp
KC_TEST(p4msh_env_fixture_and_fakes) {   // the fakes stand for ToolHead and GCodeMove until the merges
  MsRig r(ms_cfg()); auto &f = r.f, &c = r.c; c.th->pos = {1., 2., 3., 4.};
  CHECK(f.printer->lookup_as<ToolHead>("toolhead").get() == c.th.get()); KC_CHECK_EQ(c.th->get_extruder_name(), std::string("extruder"));
  MoveTransform* t = c.th.get(); CHECK(c.gm->set_move_transform(nullptr, true) == t); KC_CHECK_EQ(c.gm->calls, 1);
  c.th->move({5., 6., 7., 8.}, 9.); KC_CHECK_EQ(c.th->moves.size(), (size_t)1); KC_CHECK_EQ(ms_run(f, "NOSUCH").error, std::string("<no such command>"));
  MsYields y; y.fn()(); y.fn()(); KC_CHECK_EQ(y.n, 2);
}
```
- [ ] **Step 2: See it fail.** `UT 3 p4msh_env_` stops with a missing `msh_testenv.h`.
- [ ] **Step 3: Implement** `msh_testenv.h` as a copy of `motion_testenv.h` plus the fakes and helpers above; `ms_run` builds `ph::gc::GCodeCommand` from `ph::gc::parse_line` and calls `reparse_extended()` when the entry is `extended`, as `GCodeDispatch::process_commands` does.
- [ ] **Step 4: See it pass.** `UT 3 p4msh_` ends `6 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.3 msh test environment".

### Task B.4: `ZMesh` construction and sampling (no integration)
**Files:**
- Modify: `host/src/kc/motion/bed_mesh_impl.h`, `host/src/kc/motion/bed_mesh.cpp` (the anonymous `isclose` becomes the declared `bed_mesh_isclose`), `host/src/kc/motion/zmesh.cpp`, `host/test/kc/p4/msh_testenv.h`
- Create: `host/test/kc/p4/test_msh_zmesh.cpp`
**Interfaces:**
- Consumes: `K/extras/bed_mesh.py:25-26, 1358-1397, 1450-1454, 1519-1673`; contract 4.15 (the `isclose` rule); the plan 2 `ProfileManager::Profile::mesh_params` (`std::vector<std::pair<std::string, PyVal>>`).
- Produces in `bed_mesh_impl.h`: `using Matrix = std::vector<std::vector<double>>; using MeshParamList = std::vector<std::pair<std::string, PyVal>>; using PrintFn = std::function<void(const std::string&)>; bool bed_mesh_isclose(double a, double b, double rel_tol = 1e-09, double abs_tol = 0.0);` and `class ZMesh` with `using Yield = std::function<void()>; ZMesh(const MeshParamList& params, std::optional<std::string> name, Yield yield = {}); void set_yield(Yield); void build_mesh(const Matrix&); Matrix get_mesh_matrix(); Matrix get_probed_matrix(); const MeshParamList& get_mesh_params() const; const std::string& get_profile_name() const; void print_probed_matrix(const PrintFn&) const; void print_mesh(const PrintFn&, std::optional<double> move_z = std::nullopt); void set_zero_reference(double, double); void set_mesh_offsets(const std::array<std::optional<double>, 2>&); double calc_z(double x, double y) const; std::pair<double, double> get_z_range() const; double get_z_average() const;` and accessors `int mesh_x_count() const, mesh_y_count() const; double mesh_x_dist() const, mesh_y_dist() const; const Matrix& mesh_matrix() const, probed_matrix() const; bool aliased() const`. A nullopt name becomes `"adaptive-%X"` of `this` (Python's `id`: not reproducible, not compared); the matrix is COPIED (no scenario observes the caller's list); `direct` makes `mesh_matrix` the same storage as `probed_matrix` (`aliased()`); the two `BedMeshError("bed_mesh: Error finding x control points")` texts stay as written. This task implements the constructor, `set_yield`, `build_mesh` (without `print_mesh` until B.6), the three samplers and the accessors; every other member is declared in `bed_mesh_impl.h` with the inline body `{ throw NotPortedError("ZMesh.<fn>", 3); }` that B.5 and B.6 remove there (each then defines the body in `zmesh.cpp`). `ms_mesh(params, matrix, name = "t", yield = {})` joins `msh_testenv.h` (a built `std::shared_ptr<ZMesh>`); 3 tests.
- [ ] **Step 1: Write the failing tests** in `test_msh_zmesh.cpp`:
```cpp
KC_TEST(p4msh_zmesh_bicubic_vectors) {   // RES/unit:unit_bicubic4x4 (4x4 probes, pps 2, tension 0.2, x 20..140, y 20..110)
  ZMesh z(kMsParams4, std::string("b")); z.build_mesh(kMsM4);
  KC_CHECK_EQ(z.mesh_x_count(), 10); KC_CHECK_EQ(z.mesh_y_count(), 10); KC_CHECK_BITS_EQ(z.mesh_x_dist(), 13.333333333333334); KC_CHECK_BITS_EQ(z.mesh_y_dist(), 10.0); CHECK(!z.aliased()); CHECK(z.probed_matrix() == kMsM4);
  CHECK(ms_bits_eq(z.mesh_matrix()[0], {0.01, 0.012518518518518519, 0.016814814814814814, 0.02, 0.024185185185185185, 0.030592592592592595, 0.035, 0.03955555555555556, 0.04611111111111111, 0.05}));
  CHECK(ms_bits_eq(z.mesh_matrix()[9], {-0.01, -0.00757037037037037, -0.0033629629629629634, 0.0, 0.005785185185185185, 0.01485925925925926, 0.021, 0.026555555555555554, 0.034377777777777785, 0.039}));
}
KC_TEST(p4msh_zmesh_lagrange_vectors) {   // RES/unit:unit_lagrange3x3 (3x3 probes, pps 2, x 20..140, y 20..100)
  ZMesh z(kMsParamsL3, std::string("l")); z.build_mesh(kMsM3); KC_CHECK_EQ(z.mesh_x_count(), 7); KC_CHECK_BITS_EQ(z.mesh_x_dist(), 20.0); KC_CHECK_BITS_EQ(z.mesh_y_dist(), 13.333333333333334);
  CHECK(ms_bits_eq(z.mesh_matrix()[0], {0.01, 0.012777777777777777, 0.01611111111111111, 0.02, 0.024444444444444446, 0.029444444444444447, 0.035}));
  CHECK(ms_bits_eq(z.mesh_matrix()[6], {0.005, 0.009111111111111111, 0.013444444444444441, 0.018, 0.022777777777777775, 0.027777777777777776, 0.033}));
}
KC_TEST(p4msh_zmesh_direct_alias_and_name) {   // RES/unit:unit_direct4x4 ("alias": true); a nullopt name is "adaptive-<hex>"
  ZMesh z(kMsParamsD4, std::string("d")); z.build_mesh(kMsM4); KC_CHECK_EQ(z.mesh_x_count(), 4); KC_CHECK_BITS_EQ(z.mesh_x_dist(), 40.0); KC_CHECK_BITS_EQ(z.mesh_y_dist(), 30.0); CHECK(z.aliased()); CHECK(z.mesh_matrix() == kMsM4);
  KC_CHECK_EQ(ZMesh(kMsParams4, std::nullopt).get_profile_name().rfind("adaptive-", 0), (size_t)0);
}
```
- [ ] **Step 2: See them fail.** `UT 4 p4msh_zmesh_` stops with a compile error naming `ZMesh`.
- [ ] **Step 3: Implement** the declarations and `zmesh.cpp` line for line from the Python (the sampling loops, `_calc_lagrange`, the control points and `_cardinal_spline` in the written order; bicubic yields once at the start of `_sample_bicubic`, once per X-pass row and once per Y-pass column, `bed_mesh.py:1584, 1594, 1602`, through `yield_` when it is set).
- [ ] **Step 4: See them pass.** `UT 4 p4msh_zmesh_` ends `3 passed, 0 failed, 0 skipped`; `UP 4 motion_bedmesh_` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.4 ZMesh sampling".

### Task B.5: `ZMesh` lookup, ranges, zero reference, offsets (no integration)
**Files:**
- Modify: `host/src/kc/motion/bed_mesh_impl.h` (the inline `NotPortedError` bodies of the members below are removed: declarations only), `host/src/kc/motion/zmesh.cpp`, `host/test/kc/p4/test_msh_zmesh.cpp`
**Interfaces:**
- Consumes: `K/extras/bed_mesh.py:1455-1518`; the B.4 declarations.
- Produces: bodies of `calc_z`, `_get_linear_index`, `get_z_range`, `get_z_average` (`py_round(py_sum(row sums) / int sum of row sizes, 2)`, inner sums through `py_sum`), `set_zero_reference` (`offset = calc_z` once, then the loop over `[probed, mesh]`: an aliased matrix is subtracted twice), `set_mesh_offsets` (a nullopt keeps the stored value); with no mesh built `calc_z` is 0., the range `(0., 0.)`, the average 0.; 4 tests.
- [ ] **Step 1: Write the failing tests** (constants of `RES/unit`):
```cpp
const double kP[8][2] = {{20., 20.}, {33.3, 41.7}, {80., 65.}, {139.999, 109.5}, {141., 111.}, {19., 19.}, {100., 20.}, {57.123456, 98.765432}};
KC_TEST(p4msh_zmesh_calc_z_vectors) {   // RES/unit calc_z lists; (141,111) clamps to the last cell, (19,19) to the first
  const double bic[8] = {0.01, 0.01591146816049382, 0.028493456790123446, 0.03909891373209876, 0.039, 0.01, 0.035, 0.005093898324751548};
  const double lag[8] = {0.01, 0.015280303240740738, 0.02175, 0.032999738888888894, 0.033, 0.01, 0.024444444444444446, 0.013064277401065385};
  const double dir[8] = {0.01, 0.016220141666666667, 0.02825, 0.03913288499999999, 0.039, 0.01, 0.035, 0.005940812977067517};
  ZMesh b(kMsParams4, std::string("b")); b.build_mesh(kMsM4); ZMesh l(kMsParamsL3, std::string("l")); l.build_mesh(kMsM3); ZMesh d(kMsParamsD4, std::string("d")); d.build_mesh(kMsM4);
  for (int i = 0; i < 8; i++) { KC_CHECK_BITS_EQ(b.calc_z(kP[i][0], kP[i][1]), bic[i]); KC_CHECK_BITS_EQ(l.calc_z(kP[i][0], kP[i][1]), lag[i]); KC_CHECK_BITS_EQ(d.calc_z(kP[i][0], kP[i][1]), dir[i]); }
  ZMesh none(kMsParams4, std::string("n")); KC_CHECK_BITS_EQ(none.calc_z(50., 50.), 0.0); KC_CHECK_BITS_EQ(none.get_z_average(), 0.0);
}
KC_TEST(p4msh_zmesh_range_and_average) {   // RES/unit: avg and range
  ZMesh b(kMsParams4, std::string("b")); b.build_mesh(kMsM4); KC_CHECK_BITS_EQ(b.get_z_range().first, -0.01); KC_CHECK_BITS_EQ(b.get_z_range().second, 0.061); KC_CHECK_BITS_EQ(b.get_z_average(), 0.03);
  ZMesh l(kMsParamsL3, std::string("l")); l.build_mesh(kMsM3); KC_CHECK_BITS_EQ(l.get_z_range().first, 0.005); KC_CHECK_BITS_EQ(l.get_z_range().second, 0.04); KC_CHECK_BITS_EQ(l.get_z_average(), 0.02);
}
KC_TEST(p4msh_zmesh_zero_reference_direct_twice) {   // RES/unit:unit_direct_zero_reference (probed and mesh are one list: the offset 0.02825 is subtracted twice), unit_bicubic_zero_reference
  ZMesh d(kMsParamsD4, std::string("d")); d.build_mesh(kMsM4); d.set_zero_reference(80., 65.);
  CHECK(ms_bits_eq(d.probed_matrix()[0], {-0.0465, -0.036500000000000005, -0.0215, -0.006499999999999999})); CHECK(ms_bits_eq(d.mesh_matrix()[0], {-0.0465, -0.036500000000000005, -0.0215, -0.006499999999999999}));
  ZMesh b(kMsParams4, std::string("b")); b.build_mesh(kMsM4); b.set_zero_reference(80., 65.); CHECK(ms_bits_eq(b.probed_matrix()[0], {-0.018493456790123444, -0.008493456790123446, 0.006506543209876557, 0.021506543209876557}));
  KC_CHECK_BITS_EQ(b.mesh_matrix()[0][0], -0.018493456790123444); KC_CHECK_BITS_EQ(b.mesh_matrix()[0][1], -0.015974938271604927);
}
KC_TEST(p4msh_zmesh_mesh_offsets_shift_lookup) {   // :1465-1483: the offset shifts the lookup only; nullopt keeps the stored value (25.5 + 8.0 = 33.5 is exact)
  ZMesh b(kMsParams4, std::string("b")); b.build_mesh(kMsM4); const double ref = b.calc_z(33.5, 41.0);
  b.set_mesh_offsets({8.0, std::nullopt}); KC_CHECK_BITS_EQ(b.calc_z(25.5, 41.0), ref); b.set_mesh_offsets({std::nullopt, 0.0}); KC_CHECK_BITS_EQ(b.calc_z(25.5, 41.0), ref);
}
```
- [ ] **Step 2: See them fail.** `UT 5 p4msh_zmesh_` ends with 3 passed and 4 failed, the failures with `ZMesh.calc_z: plan 3`.
- [ ] **Step 3: Implement** the five bodies line for line.
- [ ] **Step 4: See them pass.** `UT 5 p4msh_zmesh_` ends `7 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.5 ZMesh lookup and zero reference".

### Task B.6: `ZMesh` texts and the yield counts (no integration)
**Files:**
- Modify: `host/src/kc/motion/bed_mesh_impl.h` (the last inline `NotPortedError` bodies of B.4 are removed: declarations only), `host/src/kc/motion/zmesh.cpp`, `host/test/kc/p4/test_msh_zmesh.cpp`
**Interfaces:**
- Consumes: `K/extras/bed_mesh.py:1398-1454`; the yield formulas of F4 3.10 (stated in the test).
- Produces: `get_mesh_matrix` and `get_probed_matrix` (a rounded copy by `py_round(z, 6)`, one yield per row; `[[]]` without a matrix), `print_probed_matrix` (`" %f"` per value; `"bed_mesh: bed has not been probed"` without a matrix), `print_mesh` (`get_mesh_matrix()`, one yield, the header lines, one yield, then the rows from the last y index down with `"  %f"` and one yield each), `build_mesh` ending with `print_mesh` into a no-op print and one yield; 2 tests.
- [ ] **Step 1: Write the failing tests**:
```cpp
KC_TEST(p4msh_zmesh_texts_probed_and_mesh) {   // :1416-1449 on RES/unit:unit_lagrange3x3 (average 0.02, range 0.005..0.04)
  ZMesh l(kMsParamsL3, std::string("l")); l.build_mesh(kMsM3); std::string got; l.print_probed_matrix([&](const std::string& s) { got = s; });
  KC_CHECK_EQ(got, std::string("Mesh Leveling Probed Z positions:\n 0.010000 0.020000 0.035000\n 0.015000 0.022000 0.040000\n 0.005000 0.018000 0.033000\n")); l.print_mesh([&](const std::string& s) { got = s; }, 5.0);
  const std::string head = "Mesh X,Y: 7,7\nSearch Height: 5\nMesh Offsets: X=0.0000, Y=0.0000\nMesh Average: 0.02\nMesh Range: min=0.0050 max=0.0400\nInterpolation Algorithm: lagrange\nMeasured points:\n";
  CHECK(got.rfind(head + "  0.005000  0.009111  0.013444  0.018000  0.022778  0.027778  0.033000\n", 0) == 0);   // the LAST y row prints first
  CHECK(got.size() == head.size() + 7 * 71); CHECK(got.compare(got.size() - 71, 71, "  0.010000  0.012778  0.016111  0.020000  0.024444  0.029444  0.035000\n") == 0);
}
KC_TEST(p4msh_zmesh_yield_counts) {   // F4 3.10: build_mesh = sample + print_mesh (my + 2 + my) + 1; sample = bicubic 1 + yc + mx, else 0
  auto run = [](const MeshParamList& p, const Matrix& m, int* probed, int* mesh, int* print) { MsYields y; ZMesh z(p, std::string("z"), y.fn()); z.build_mesh(m); const int b = y.n; y.n = 0; z.get_probed_matrix(); *probed = y.n; y.n = 0; z.get_mesh_matrix(); *mesh = y.n; y.n = 0; z.print_mesh([](const std::string&) {}); *print = y.n; return b; };
  int p = 0, m = 0, r = 0; KC_CHECK_EQ(run(ms_params(5, 5, 2, "bicubic", 20., 180., 20., 180.), ms_ramp(5, 5), &p, &m, &r), 48); KC_CHECK_EQ(p, 5); KC_CHECK_EQ(m, 13); KC_CHECK_EQ(r, 28);
  KC_CHECK_EQ(run(ms_params(5, 5, 0, "direct", 20., 180., 20., 180.), ms_ramp(5, 5), &p, &m, &r), 13); KC_CHECK_EQ(run(ms_params(5, 5, 0, "bicubic", 20., 180., 20., 180.), ms_ramp(5, 5), &p, &m, &r), 24); KC_CHECK_EQ(run(kMsParamsL3, kMsM3, &p, &m, &r), 17);
  ZMesh quiet(kMsParams4, std::string("q")); quiet.build_mesh(kMsM4); KC_CHECK_EQ(quiet.mesh_x_count(), 10);   // no yield function: nothing is counted and nothing throws, the mesh is still built
}
```
- [ ] **Step 2: See them fail.** `UT 6 p4msh_zmesh_texts` fails with `ZMesh.print_probed_matrix: plan 3`.
- [ ] **Step 3: Implement** the bodies (`%d` of `move_z` is `static_cast<int>` printed with `%d`).
- [ ] **Step 4: See them pass.** `UT 6 p4msh_zmesh_` ends `9 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.6 ZMesh texts and yields".

### Task B.7: `MoveSplitter` (no integration)
**Files:**
- Modify: `host/src/kc/motion/bed_mesh_impl.h`, `host/src/kc/motion/splitter.cpp`
- Create: `host/test/kc/p4/test_msh_splitter.cpp`
**Interfaces:**
- Consumes: `K/extras/bed_mesh.py:1294-1355`; `ZMesh::calc_z` (B.5), `bed_mesh_isclose`, `py_sum`, `py_sqrt`.
- Produces: `MoveSplitter::initialize(ZMesh* mesh, double fade_offset)`, `build_move(const std::vector<double>& prev, const std::vector<double>& next, double factor)`, `std::optional<std::vector<double>> split()` (nullopt once `traverse_complete()`), `bool traverse_complete() const`, `double total_move_length() const`, `std::array<bool, 4> axis_move() const`, `const ZMesh* mesh() const`; `axis_move[i] = !bed_mesh_isclose(d, 0., 1e-09, 1e-10)`, `total_move_length = py_sqrt(py_sum(the three squares))`; the loop and the final segment as written; 4 tests.
- [ ] **Step 1: Write the failing tests** (the rig is the first lines of the test file):
```cpp
struct SplitRig { MsFixture f{ms_cfg()}; Config c = f.root.getsection("bed_mesh"); MoveSplitter sp{c}; std::shared_ptr<ZMesh> z = ms_mesh(kMsParams4, kMsM4); explicit SplitRig(double fade) { sp.initialize(z.get(), fade); } };   // split_delta_z 0.025, move_check_distance 5.0
KC_TEST(p4msh_splitter_diag_two_segments) {   // RES/unit:unit_splitter_diag: [25,25,0.3,0] -> [135,105,0.3,1.5] at factor 1, fade_offset 0
  SplitRig s(0.0); s.sp.build_move({25., 25., 0.3, 0.}, {135., 105., 0.3, 1.5}, 1.0); KC_CHECK_BITS_EQ(s.sp.total_move_length(), 136.01470508735443); CHECK(s.sp.axis_move() == (std::array<bool, 4>{true, true, false, true}));
  std::vector<std::vector<double>> segs; while (!s.sp.traverse_complete()) segs.push_back(*s.sp.split()); KC_CHECK_EQ(segs.size(), (size_t)2);
  CHECK(ms_bits_eq(segs[0], {126.09201053789856, 98.52146220938077, 0.3369324392837061, 1.3785274164258896})); CHECK(ms_bits_eq(segs[1], {135.0, 105.0, 0.3383162345679012, 1.5}));
}
KC_TEST(p4msh_splitter_diag_fade_half) {   // RES/unit:unit_splitter_diag_fade_half: fade_offset 0.12, factor 0.5: one segment
  SplitRig s(0.12); s.sp.build_move({25., 25., 0.3, 0.}, {135., 105., 0.3, 1.5}, 0.5); auto seg = s.sp.split(); CHECK(ms_bits_eq(*seg, {135.0, 105.0, 0.3791581172839506, 1.5})); CHECK(s.sp.traverse_complete());
}
KC_TEST(p4msh_splitter_axis_move_isclose_and_z_only) {   // :1315-1316 with the isclose of bed_mesh.py:25-26 (abs_tol 1e-10): 5e-11 is no move, 2e-10 is
  SplitRig s(0.0); s.sp.build_move({50., 50., 0.3, 0.}, {50. + 5e-11, 50. + 2e-10, 3., 0.}, 1.0); CHECK(s.sp.axis_move() == (std::array<bool, 4>{false, true, true, false}));
  s.sp.build_move({50., 50., 0.3, 0.}, {50., 50., 3., 0.}, 1.0); auto seg = s.sp.split(); KC_CHECK_BITS_EQ((*seg)[2], 3.0 + s.z->calc_z(50., 50.));   // z_offset = 1.0 * (z - 0.) + 0.
}
KC_TEST(p4msh_splitter_split_after_complete_is_none) { SplitRig s(0.0); s.sp.build_move({50., 50., 0.3, 0.}, {50., 50., 0.3, 0.}, 1.0); CHECK(s.sp.split().has_value()); CHECK(s.sp.traverse_complete()); CHECK(!s.sp.split().has_value()); }
```
- [ ] **Step 2: See them fail.** `UT 7 p4msh_splitter_` stops with a compile error naming `initialize`.
- [ ] **Step 3: Implement** the members in `splitter.cpp` and the private state in the header; the plan 2 public member `fade_offset` keeps its meaning.
- [ ] **Step 4: See them pass.** `UT 7 p4msh_splitter_` ends `4 passed, 0 failed, 0 skipped`; `UP 7 motion_bedmesh_` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.7 MoveSplitter".

### Task B.8: `BedMesh` transform: `set_mesh`, `get_position`, `move` (no integration)
**Files:**
- Modify: `host/src/kc/motion/bed_mesh_impl.h`, `host/src/kc/motion/bed_mesh.cpp`, `host/test/kc/p3/test_motion_bedmesh.cpp` (line 327: the `BedMesh.move: plan 3` assert)
- Create: `host/test/kc/p4/test_msh_bedmesh.cpp`
**Interfaces:**
- Consumes: `K/extras/bed_mesh.py:146-238, 241-263`; B.4 to B.7; contract 3.8 (retires the shell `bed_mesh.cpp:467`).
- Produces: `void set_mesh(std::shared_ptr<ZMesh>)` (nullptr = None; the two `gcode.error`s as `ph::kc::CommandError`; `mesh->set_yield([this] { yield(); })`), `double get_z_factor(double) const`, `get_position` and `move` with a mesh, `ZMesh* get_mesh() const`, `std::shared_ptr<ZMesh> z_mesh() const`, `void yield()` (public: B.17's `ProfileManager` and B.18's `probe_finalize` call it; the hook; the default is `bed_mesh_pause(Reactor&)` = `reactor.pause(reactor.monotonic() + 0.006)`), `void set_yield_hook(std::function<void()>)` (the one test seam), `update_status()` filling the plan 2 `BedMeshStatus` fields (`:241-263`; B.9 adds the dictionary). The one `dynamic_cast` line of `bed_mesh.cpp` (plan 2's, counted in the RTTI ratchet of 14) becomes one private helper `MoveTransform& toolhead_transform()` shared by `get_position` and `move`; no cast is added. `move` without a mesh or with factor 0 calls the toolhead with `[x, y, z + fade_target, e]`; 6 tests.
- [ ] **Step 1: Write the failing tests** (the file starts with `const std::string kFade = ms_cfg(kMsBedMeshDefault + "fade_start: 1\nfade_end: 10\n");` inside the anonymous namespace):
```cpp
KC_TEST(p4msh_bedmesh_set_mesh_fade_errors) {   // :163-174, the missing spaces are Klipper's
  { MsRig r(ms_cfg(kMsBedMeshDefault + "fade_start: 0.01\nfade_end: 0.06\n")); auto bm = r.bed_mesh();
    KC_CHECK_EQ(ms_what_of([&] { bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); }), std::string("bed_mesh:  Mesh extends outside of the fade range, please see the fade_start and fade_end options inexample-extras.cfg. fade distance: 0.05 mesh min: -0.0100mesh max: 0.0610")); }
  { MsRig r(ms_cfg(kMsBedMeshDefault + "fade_start: 1\nfade_end: 10\nfade_target: 5\n")); auto bm = r.bed_mesh();
    KC_CHECK_EQ(ms_what_of([&] { bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); }), std::string("bed_mesh: ERROR, fade_target lies outside of mesh z range\nmin: -0.0100, max: 0.0610, fade_target: 5.0000")); }
}
KC_TEST(p4msh_bedmesh_set_mesh_error_keeps_status_and_splitter) {   // F4 13: both error exits run before splitter.initialize and update_status
  MsRig r(kFade); auto bm = r.bed_mesh(); auto first = ms_mesh(kMsParams4, kMsM4, "first"); bm->set_mesh(first); Matrix big = kMsM4; big[0][0] = 9.5;
  CHECK(!ms_what_of([&] { bm->set_mesh(ms_mesh(kMsParams4, big, "second")); }).empty());
  CHECK(bm->get_mesh() == nullptr); KC_CHECK_BITS_EQ(bm->fade_target(), 0.0); KC_CHECK_EQ(bm->status().profile_name, std::string("first")); CHECK(bm->splitter().mesh() == first.get());
}
KC_TEST(p4msh_bedmesh_get_z_factor_ranges) {   // :184-191 with fade_start 1, fade_end 10 (fade_dist 9); without fade both are 0x7FFFFFFF
  MsRig r(kFade); auto bm = r.bed_mesh(); KC_CHECK_BITS_EQ(bm->get_z_factor(0.5), 1.0); KC_CHECK_BITS_EQ(bm->get_z_factor(1.0), (10. - 1.0) / 9.); KC_CHECK_BITS_EQ(bm->get_z_factor(5.5), (10. - 5.5) / 9.); KC_CHECK_BITS_EQ(bm->get_z_factor(10.0), 0.0); KC_CHECK_BITS_EQ(bm->get_z_factor(12.0), 0.0);
  MsRig q(ms_cfg()); auto nf = q.bed_mesh(); KC_CHECK_BITS_EQ(nf->fade_end(), 2147483647.0); KC_CHECK_BITS_EQ(nf->get_z_factor(1e6), 1.0);
}
KC_TEST(p4msh_bedmesh_get_position_with_mesh_and_fade) {   // :192-217; calc_z(80, 65) = 0.028493456790123446 (RES/unit), fade_target = the average 0.03; each expected value is the same formula written out
  MsRig r(kFade); auto &c = r.c; auto bm = r.bed_mesh(); bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); const double adj = 0.028493456790123446 - 0.03;
  c.th->pos = {80., 65., 0.3, 2.}; auto p = bm->get_position(); KC_CHECK_BITS_EQ(p[2], 0.3 - (1. * adj + 0.03)); KC_CHECK_BITS_EQ(p[3], 2.0);                                        // below fade_start: factor 1
  c.th->pos = {80., 65., 12., 2.}; p = bm->get_position(); KC_CHECK_BITS_EQ(p[2], 12.0 - (0. * adj + 0.03));                                                                    // fade complete: factor 0
  c.th->pos = {80., 65., 5.5, 2.}; p = bm->get_position(); const double fac = (10. + 0.03 - 5.5) / (9. - adj); KC_CHECK_BITS_EQ(p[2], 5.5 - (fac * adj + 0.03));                      // inside the fade
}
KC_TEST(p4msh_bedmesh_move_without_mesh_or_zero_factor) {   // :218-238: toolhead.move([x, y, z + fade_target, e], speed)
  MsRig r(kFade); auto &c = r.c; auto bm = r.bed_mesh(); bm->move({10., 20., 3., 4.}, 50.); KC_CHECK_EQ(c.th->moves.size(), (size_t)1); CHECK(ms_bits_eq(c.th->moves[0].first, {10., 20., 3.0, 4.})); KC_CHECK_BITS_EQ(c.th->moves[0].second, 50.0);
  bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); c.th->moves.clear(); bm->move({10., 20., 12., 4.}, 50.); CHECK(ms_bits_eq(c.th->moves[0].first, {10., 20., 12.0 + 0.03, 4.}));
}
KC_TEST(p4msh_bedmesh_move_splits_diagonal_under_mesh) {   // no fade (factor 1, fade_target 0); the splitter starts at BedMesh's own last_position = the previous move's newpos; RES/unit:unit_splitter_diag
  MsRig r(ms_cfg()); auto &c = r.c; auto bm = r.bed_mesh(); bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); bm->move({25., 25., 0.3, 0.}, 50.); c.th->moves.clear(); bm->move({135., 105., 0.3, 1.5}, 50.);
  KC_CHECK_EQ(c.th->moves.size(), (size_t)2); CHECK(ms_bits_eq(c.th->moves[0].first, {126.09201053789856, 98.52146220938077, 0.3369324392837061, 1.3785274164258896})); CHECK(ms_bits_eq(c.th->moves[1].first, {135.0, 105.0, 0.3383162345679012, 1.5}));
}
```
- [ ] **Step 2: See them fail.** `UT 8 p4msh_bedmesh_` stops with a compile error naming `set_mesh` (the plan 2 header declares none of `set_mesh`, `get_z_factor`, `get_mesh`, `set_yield_hook`).
- [ ] **Step 3: Implement** `set_mesh`, `get_z_factor`, `get_position`, `move`, `get_mesh`, `z_mesh`, `yield`, `set_yield_hook`, `bed_mesh_pause`, `update_status`; `constrain` is `py_min(max_val, py_max(min_val, val))`; the `logging.info` of `move` is not kept. In the plan 2 test replace the `BedMesh.move: plan 3` assert by `KC_CHECK_EQ(what_of([&] { bm->move({1., 2., 3., 4.}, 5.); }), std::string());` (its `FakeToolHead::move` accepts it); `command grep -n ": plan 3" host/test/kc/p3/test_motion_bedmesh.cpp` then prints nothing.
- [ ] **Step 4: See them pass.** `UT 8 p4msh_bedmesh_` ends `6 passed, 0 failed, 0 skipped`; `UP 8 motion_bedmesh_` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.8 BedMesh transform".

### Task B.9: `BedMesh` status (no integration)
**Files:**
- Modify: `host/src/kc/motion/bed_mesh_impl.h`, `host/src/kc/motion/bed_mesh.cpp`, `host/test/kc/p4/test_msh_bedmesh.cpp`
**Interfaces:**
- Consumes: `K/extras/bed_mesh.py:239-263`; contract 4.1, 4.2 (key order is the dict order); the plan 2 `BedMeshStatus` (kept: plan 2 tests read it) and `ProfileManager::get_profiles()`.
- Produces: `BedMeshStatus` gains `StatusVal profiles = StatusVal::dict()`; `update_status()` (a snapshot: the mesh fields through `get_probed_matrix()` and `get_mesh_matrix()` with their yields, and the profiles at that moment); `StatusVal get_status(double) override` with keys `profile_name, mesh_min, mesh_max, probed_matrix, mesh_matrix, profiles` (`mesh_min`, `mesh_max` two Floats; matrices of Floats; `profiles` = `{name: {points: rows, mesh_params: {key: Int|Float|Str}}}` in profile order, `mesh_params` in the profile's own key order, ints stay Int); the constructor and `set_mesh` call `update_status`; 2 tests.
- [ ] **Step 1: Write the failing tests**:
```cpp
KC_TEST(p4msh_bedmesh_status_keys_and_kinds) {   // :241-263; RES/unit mesh_matrix_6 row 0; the empty bed is the plan 2 default
  MsRig r(ms_cfg()); auto bm = r.bed_mesh(); StatusVal s0 = bm->get_status(0.);
  KC_CHECK_EQ(s0.entries().size(), (size_t)6); KC_CHECK_EQ(s0.find("profile_name")->as_str(), std::string("")); CHECK(s0.find("mesh_min")->items()[0].kind() == StatusVal::Kind::Float); KC_CHECK_EQ(s0.find("probed_matrix")->items().size(), (size_t)1); KC_CHECK_EQ(s0.find("probed_matrix")->items()[0].items().size(), (size_t)0);
  bm->set_mesh(ms_mesh(kMsParams4, kMsM4, "t")); StatusVal s = bm->get_status(0.); const char* keys[] = {"profile_name", "mesh_min", "mesh_max", "probed_matrix", "mesh_matrix", "profiles"}; for (size_t i = 0; i < 6; i++) KC_CHECK_EQ(s.entries()[i].first, std::string(keys[i]));
  KC_CHECK_BITS_EQ(s.find("mesh_max")->items()[1].as_real(), 110.0); KC_CHECK_BITS_EQ(s.find("probed_matrix")->items()[3].items()[0].as_real(), -0.01);
  const auto& row0 = s.find("mesh_matrix")->items()[0].items(); KC_CHECK_EQ(row0.size(), (size_t)10); KC_CHECK_BITS_EQ(row0[1].as_real(), 0.012519); KC_CHECK_BITS_EQ(row0[9].as_real(), 0.05); KC_CHECK_EQ(s.find("profiles")->entries().size(), (size_t)0);
}
KC_TEST(p4msh_bedmesh_status_profiles_dict_typed) {   // :1686-1713 read side: PROFILE_OPTIONS order and the kinds of the reads
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsStoredProfile)); auto bm = r.bed_mesh(); StatusVal st = bm->get_status(0.); const StatusVal* p = st.find("profiles")->find("prof1");
  const char* keys[] = {"min_x", "max_x", "min_y", "max_y", "x_count", "y_count", "mesh_x_pps", "mesh_y_pps", "algo", "tension"}; const auto& mp = p->find("mesh_params")->entries(); for (size_t i = 0; i < 10; i++) KC_CHECK_EQ(mp[i].first, std::string(keys[i]));
  CHECK(mp[0].second.kind() == StatusVal::Kind::Float); CHECK(mp[4].second.kind() == StatusVal::Kind::Int); CHECK(mp[8].second.kind() == StatusVal::Kind::Str); KC_CHECK_BITS_EQ(p->find("points")->items()[1].items()[1].as_real(), 0.022);
}
```
- [ ] **Step 2: See them fail.** `UT 9 p4msh_bedmesh_status` fails with `BedMesh.get_status: plan 3` (the default of `Module::get_status`).
- [ ] **Step 3: Implement** `update_status` (profiles) and `get_status`.
- [ ] **Step 4: See them pass.** `UT 9 p4msh_bedmesh_` ends `8 passed, 0 failed, 0 skipped`; `UP 9 motion_bedmesh_` passes (the plan 2 `status()` asserts hold).
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.9 BedMesh status".

### Task B.10: `BED_MESH_OUTPUT`, `MAP`, `CLEAR`, `OFFSET` (no integration)
**Files:**
- Modify: `host/src/kc/motion/bed_mesh_impl.h` (the declaration of `BedMeshCalibrate::print_generated_points`), `host/src/kc/motion/bed_mesh.cpp`, `host/test/kc/p4/test_msh_bedmesh.cpp`
**Interfaces:**
- Consumes: `K/extras/bed_mesh.py:264-303`; `py_json_dumps` (B.2), `ZMesh::print_*` (B.6), `get_float_opt` of `gcode_args.h` (contract 4.7); contract 3.8 (retires `bed_mesh.cpp:437, 439, 440, 442`).
- Produces: the four handlers. `OUTPUT`: `PGP` non-zero calls `bmc.print_generated_points(print, true)` (declared here in `bed_mesh_impl.h` as `void print_generated_points(const PrintFn&, bool force = false)` with the body `throw NotPortedError("BedMeshCalibrate.print_generated_points", 3)` in `bed_mesh.cpp`; B.11 writes the body), no mesh: `respond_info("Bed has not been probed")`, else `print_probed_matrix` through `gcmd.respond_info` and `print_mesh` through `gcmd.respond_raw` with `horizontal_move_z`. `MAP`: `gcmd.respond_raw("mesh_map_output " + py_json_dumps(dict {mesh_min [x, y], mesh_max [x, y], z_positions}))`. `CLEAR`: `set_mesh(nullptr)`. `OFFSET`: `X`, `Y`, `ZFADE` through `get_float_opt`, `set_mesh_offsets`, `tool_offset`, `reset_last_position()`; without a mesh `"No mesh loaded to offset"`; 4 tests.
- [ ] **Step 1: Write the failing tests** (`kFade` as in B.8):
```cpp
KC_TEST(p4msh_bedmesh_cmd_output_texts) {   // :267-275; respond_info strips each line and writes "// "; print_mesh goes out raw
  MsRig r(ms_cfg()); auto &f = r.f; auto bm = r.bed_mesh(); KC_CHECK_EQ(ms_run(f, "BED_MESH_OUTPUT").out, (std::vector<std::string>{"// Bed has not been probed"}));
  bm->set_mesh(ms_mesh(kMsParamsL3, kMsM3)); auto o = ms_run(f, "BED_MESH_OUTPUT"); KC_CHECK_EQ(o.out.size(), (size_t)2);
  KC_CHECK_EQ(o.out[0], std::string("// Mesh Leveling Probed Z positions:\n// 0.010000 0.020000 0.035000\n// 0.015000 0.022000 0.040000\n// 0.005000 0.018000 0.033000"));
  CHECK(o.out[1].rfind("Mesh X,Y: 7,7\nSearch Height: 5\nMesh Offsets: X=0.0000, Y=0.0000\n", 0) == 0); KC_CHECK_EQ((int)std::count(o.out[1].begin(), o.out[1].end(), '\n'), 14);
  KC_CHECK_EQ(ms_what_of([&] { ms_run(f, "BED_MESH_OUTPUT PGP=1"); }), std::string("BedMeshCalibrate.print_generated_points: plan 3"));   // :268-270: PGP is tested before the mesh; B.11 replaces this line by the real texts
}
KC_TEST(p4msh_bedmesh_cmd_map_json) {   // :276-286, F4 3.8: ", " and ": " separators, tuples as arrays, the rounded probed matrix
  MsRig r(ms_cfg()); auto bm = r.bed_mesh(); bm->set_mesh(ms_mesh(kMsParamsL3, kMsM3));
  KC_CHECK_EQ(ms_run(r.f, "BED_MESH_MAP").out, (std::vector<std::string>{"mesh_map_output {\"mesh_min\": [20.0, 20.0], \"mesh_max\": [140.0, 100.0], \"z_positions\": [[0.01, 0.02, 0.035], [0.015, 0.022, 0.04], [0.005, 0.018, 0.033]]}"}));
}
KC_TEST(p4msh_bedmesh_cmd_clear_resets_state) {   // :287-289: set_mesh(None): fade_target 0, tool_offset 0, the default status, nothing printed
  MsRig r(kFade); auto &f = r.f; auto &c = r.c; auto bm = r.bed_mesh(); bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); ms_run(f, "BED_MESH_OFFSET ZFADE=0.1"); const int r0 = c.gm->resets; auto o = ms_run(f, "BED_MESH_CLEAR"); CHECK(o.out.empty() && o.error.empty());
  CHECK(bm->get_mesh() == nullptr); KC_CHECK_BITS_EQ(bm->fade_target(), 0.0); KC_CHECK_BITS_EQ(bm->tool_offset(), 0.0); KC_CHECK_EQ(bm->status().profile_name, std::string("")); KC_CHECK_EQ(c.gm->resets, r0 + 1);
}
KC_TEST(p4msh_bedmesh_cmd_offset) {   // :290-303: no mesh -> text; with a mesh X shifts the lookup (25.5 + 8.0 is exact), ZFADE sets tool_offset and moves the fade window
  MsRig r(kFade); auto &f = r.f; auto &c = r.c; auto bm = r.bed_mesh(); KC_CHECK_EQ(ms_run(f, "BED_MESH_OFFSET X=3").out, (std::vector<std::string>{"// No mesh loaded to offset"}));
  auto z = ms_mesh(kMsParams4, kMsM4); bm->set_mesh(z); const int r0 = c.gm->resets; const double ref = z->calc_z(33.5, 41.0); auto o = ms_run(f, "BED_MESH_OFFSET X=8 ZFADE=0.1"); CHECK(o.out.empty() && o.error.empty());
  KC_CHECK_BITS_EQ(z->calc_z(25.5, 41.0), ref); KC_CHECK_BITS_EQ(bm->tool_offset(), 0.1); KC_CHECK_EQ(c.gm->resets, r0 + 1); KC_CHECK_BITS_EQ(bm->get_z_factor(0.95), (10. - (0.95 + 0.1)) / 9.);
}
```
- [ ] **Step 2: See them fail.** `UT 10 p4msh_bedmesh_cmd_` fails with `BedMesh.cmd_BED_MESH_OUTPUT: plan 3`.
- [ ] **Step 3: Implement** the four lambdas inside the existing registrations.
- [ ] **Step 4: See them pass.** `UT 10 p4msh_bedmesh_` ends `12 passed, 0 failed, 0 skipped`; `UP 10 motion_bedmesh_` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.10 bed_mesh output, map, clear, offset".

### Task B.11: `BedMeshCalibrate` configuration path and `print_generated_points` (no integration)
**Files:**
- Modify: `host/src/kc/motion/bed_mesh_impl.h`, `host/src/kc/motion/bed_mesh.cpp`, `host/test/kc/p4/test_msh_bedmesh.cpp`
**Interfaces:**
- Consumes: `K/extras/bed_mesh.py:63-90, 372-401, 439-478, 585-652, 924-987`; the plan 2 `ProbeManager::generate_points` and `BedMeshCalibrate::verify_algorithm`; `ph::gc::py_int`, `py_float`.
- Produces: free functions `std::pair<int, int> parse_gcmd_pair(const ph::gc::GCodeCommand&, const char* name, std::optional<int> minval = {}, std::optional<int> maxval = {})` and `Point2 parse_gcmd_coord(const ph::gc::GCodeCommand&, const char* name)` (`ph::kc::CommandError` with the texts of `:63-90`; Python's `int()`, `float()` are `py_int`, `py_float` after a strip); the constructor of `BedMeshCalibrate` becomes `(Config&, BedMesh&)` (BedMesh passes `*this`); `verify_algorithm(const std::function<void(const std::string&)>& error)` (the constructor passes a lambda throwing `ConfigError`, `update_config` one throwing `ph::kc::CommandError`; texts unchanged); `ProbeManager::generate_points(..., const std::string& probe_method = "automatic")` (`:969`: the case-sensitive compare `== "manual"` gives `Disabled`); `void update_config(const ph::gc::GCodeCommand&)` (`:585-652`; a `BedMeshError` of `generate_points` propagates; "Generating new points..." and the table go through `gcmd.respond_info`); `void print_generated_points(const PrintFn&, bool force = false)` (`:372-401`; the offsets are `printer.lookup_object("probe", nullptr)` as `PrinterProbe`, then `probe_offsets().x_offset`, `y_offset`, else 0; the substitutes print as a list of tuples with `py_float_repr`; B.10 declared it, this task writes the body); a non-const `BedMesh::bmc()` and next to it a non-const `ProbeManager& BedMeshCalibrate::probe_mgr()` (the const overload stays); `BedMeshCalibrate::probe_finalize(const std::vector<double>& offsets, const Matrix& positions)` declared here with the body `throw NotPortedError("BedMeshCalibrate.probe_finalize", 3)`; `ProbeManager` gains `using FinalizeFn = std::function<void(const std::vector<double>& offsets, const Matrix& positions)>; void set_finalize(FinalizeFn)` and a private `FinalizeFn finalize_` (Python passes `self.probe_finalize` to the `ProbeManager` at construction, `:352-357`, and the `ProbeManager` constructor of plan 2 takes no such argument, so the constructor of `BedMeshCalibrate` calls `probe_mgr_->set_finalize([this](const std::vector<double>& o, const Matrix& p) { probe_finalize(o, p); })` right after `probe_mgr_.emplace` at `bed_mesh.cpp:295`; B.12's `start_probe` reads `finalize_`, it never reaches back to `BedMeshCalibrate` by name); 5 tests.
- [ ] **Step 1: Write the failing tests** (`ms_cfg()` is the 5x5 mesh 20..180 with probe offsets -20 and -10; the offsets are read only when the rig has loaded the probe with `r.probe()`), and in B.10's `p4msh_bedmesh_cmd_output_texts` replace the `PGP=1` line by the real texts (`force`: the header and all 25 rows through `gcmd.respond_info`, which strips each line; no probe is loaded there, so the offsets are 0):
```cpp
  auto g = ms_run(f, "BED_MESH_OUTPUT PGP=1"); KC_CHECK_EQ(g.out.size(), (size_t)26); KC_CHECK_EQ(g.out[0], std::string("// bed_mesh: generated points\n// Index |  Tool Adjusted  |   Probe")); KC_CHECK_EQ(g.out[1], std::string("// 0   | (20.0, 20.0)    | (20.0, 20.0)"));   // :268-270
```
The new tests:
```cpp
KC_TEST(p4msh_calibrate_parse_gcmd_pair_and_coord) {   // :63-90
  auto g = [](const char* t) { return ms_command(t); };
  CHECK(parse_gcmd_pair(g("X PROBE_COUNT=5"), "PROBE_COUNT") == std::make_pair(5, 5)); CHECK(parse_gcmd_pair(g("X PROBE_COUNT=4,5"), "PROBE_COUNT") == std::make_pair(4, 5));
  KC_CHECK_EQ(ms_what_of([&] { parse_gcmd_pair(g("X PROBE_COUNT=1,2,3"), "PROBE_COUNT"); }), std::string("Unable to parse parameter 'PROBE_COUNT'")); KC_CHECK_EQ(ms_what_of([&] { parse_gcmd_pair(g("X PROBE_COUNT=a"), "PROBE_COUNT"); }), std::string("Unable to parse parameter 'PROBE_COUNT'"));
  KC_CHECK_EQ(ms_what_of([&] { parse_gcmd_pair(g("X PROBE_COUNT=2"), "PROBE_COUNT", 3); }), std::string("Parameter 'PROBE_COUNT' must have a minimum of 3")); KC_CHECK_EQ(ms_what_of([&] { parse_gcmd_pair(g("X MESH_PPS=9"), "MESH_PPS", 0, 6); }), std::string("Parameter 'MESH_PPS' must have a maximum of 6"));
  // quoted: an unquoted space is split by the extended parse ("Malformed command"), so only a quoted value reaches the strip of bed_mesh.py:83-88
  Point2 p = parse_gcmd_coord(g("X MESH_MIN=\"10, 20.5\""), "MESH_MIN"); KC_CHECK_BITS_EQ(p.second, 20.5);
  KC_CHECK_EQ(ms_what_of([&] { parse_gcmd_coord(g("X MESH_MIN=10"), "MESH_MIN"); }), std::string("Unable to parse parameter 'MESH_MIN'"));   // :85-87: one value fails the 2-tuple unpack
}
KC_TEST(p4msh_calibrate_update_config_resets_from_orig) {   // :585-652, F4 0: every call starts from orig_config; a parameter regenerates the points and says so
  MsRig r(ms_cfg()); auto bm = r.bed_mesh(); auto& bmc = bm->bmc(); std::vector<std::string> t;
  bmc.update_config(ms_command("BED_MESH_CALIBRATE MESH_MIN=40,40 MESH_MAX=140,120 PROBE_COUNT=3,3 ALGORITHM=Lagrange", &t)); CHECK(bmc.mesh_min() == Point2(40., 40.)); KC_CHECK_EQ(bmc.mesh_config().x_count, 3); KC_CHECK_EQ(bmc.mesh_config().algo, std::string("lagrange")); KC_CHECK_EQ(bm->base_points().size(), (size_t)9); KC_CHECK_EQ(t[0], std::string("// Generating new points..."));
  bmc.update_config(ms_command("BED_MESH_CALIBRATE")); CHECK(bmc.mesh_min() == Point2(20., 20.)); KC_CHECK_EQ(bmc.mesh_config().x_count, 5); KC_CHECK_EQ(bm->base_points().size(), (size_t)25);
  MsRig q(ms_cfg(kMsBedMeshDefault + "mesh_pps: 0, 0\nalgorithm: bicubic\n")); auto b2 = q.bed_mesh(); KC_CHECK_EQ(b2->bmc().mesh_config().algo, std::string("direct")); b2->bmc().update_config(ms_command("BED_MESH_CALIBRATE")); KC_CHECK_EQ(b2->bmc().mesh_config().algo, std::string("bicubic"));   // F4 0: the downgrade lives in mesh_config only
}
KC_TEST(p4msh_calibrate_update_config_command_errors) {   // :439-478 through gcmd.error, :937-938 as BedMeshError
  MsRig r(ms_cfg()); auto bm = r.bed_mesh(); auto e = [&](const char* t) { return ms_what_of([&] { bm->bmc().update_config(ms_command(t)); }); };
  KC_CHECK_EQ(e("BED_MESH_CALIBRATE ALGORITHM=foo"), std::string("bed_mesh: Unknown algorithm <foo>")); KC_CHECK_EQ(e("BED_MESH_CALIBRATE ALGORITHM=lagrange PROBE_COUNT=7,7"), std::string("bed_mesh: cannot exceed a probe_count of 6 when using lagrange interpolation. Configured Probe Count: 7, 7"));
  KC_CHECK_EQ(e("BED_MESH_CALIBRATE MESH_MIN=20,20 MESH_MAX=20.5,20.5"), std::string("bed_mesh: min/max points too close together")); KC_CHECK_EQ(e("BED_MESH_CALIBRATE PROBE_COUNT=2"), std::string("Parameter 'PROBE_COUNT' must have a minimum of 3"));
}
KC_TEST(p4msh_calibrate_print_generated_points_texts) {   // :372-401: offsets (-20, -10): "%-4d| %-16s| %s", the tool-adjusted point first; the texts are passed to respond_info, which strips each line
  MsRig r(ms_cfg()); r.probe(); auto bm = r.bed_mesh(); std::vector<std::string> t; auto pr = [&](const std::string& s) { t.push_back(s); }; bm->bmc().print_generated_points(pr);
  KC_CHECK_EQ(t.size(), (size_t)26); KC_CHECK_EQ(t[0], std::string("bed_mesh: generated points\nIndex |  Tool Adjusted  |   Probe")); KC_CHECK_EQ(t[1], std::string("  0   | (40.0, 30.0)    | (20.0, 20.0)"));
  MsRig q(ms_cfg(kMsBedMeshDefault + "log_points_truncate: 3\nzero_reference_position: 10, 10\n")); q.probe(); auto b2 = q.bed_mesh(); t.clear(); b2->bmc().print_generated_points(pr);
  KC_CHECK_EQ(t.size(), (size_t)6); KC_CHECK_EQ(t[4], std::string("  (truncated, increase [bed_mesh] log_points_truncate to see more)")); KC_CHECK_EQ(t[5], std::string("bed_mesh: zero_reference_position is (10.00, 10.00)")); t.clear(); b2->bmc().print_generated_points(pr, true); KC_CHECK_EQ(t.size(), (size_t)27);   // force: all 25 rows, the header, the reference line
}
KC_TEST(p4msh_calibrate_generate_points_zero_ref_modes) {   // :969-977: "manual" disables (case-sensitive); inside the mesh InMesh, outside Probe (the 26th point)
  MsRig r(ms_cfg(kMsBedMeshDefault + "zero_reference_position: 100, 100\n")); auto bm = r.bed_mesh(); auto& m = bm->bmc().probe_mgr(); const auto& cfg = bm->bmc().mesh_config(); CHECK(m.get_zero_ref_mode() == ZrefMode::InMesh);
  m.generate_points(cfg, Point2(20., 20.), Point2(180., 180.), std::nullopt, std::nullopt, "manual"); CHECK(m.get_zero_ref_mode() == ZrefMode::Disabled); m.generate_points(cfg, Point2(20., 20.), Point2(180., 180.), std::nullopt, std::nullopt, "Manual"); CHECK(m.get_zero_ref_mode() == ZrefMode::InMesh);
  MsRig q(ms_cfg(kMsBedMeshDefault + "zero_reference_position: 10, 10\n")); auto b2 = q.bed_mesh(); CHECK(b2->bmc().probe_mgr().get_zero_ref_mode() == ZrefMode::Probe); KC_CHECK_EQ(b2->std_path_len(), (size_t)26);
}
```
- [ ] **Step 2: See them fail.** `UT 11 p4msh_calibrate_` stops with a compile error naming `parse_gcmd_pair`.
- [ ] **Step 3: Implement** the declarations and bodies; `update_config` resets the five fields from `orig_config` and then tests PRESENCE (`gcmd.params().find(NAME) != nullptr`, not a value) in the Python's order: when `radius` is set (a round bed): `MESH_RADIUS` (`gcmd.get_float`, then `radius = double(py_int(std::floor(radius * 10))) / 10.`, `mesh_min = (-radius, -radius)`, `mesh_max = (radius, radius)`), `MESH_ORIGIN` (`parse_gcmd_coord`), `ROUND_PROBE_COUNT` (`gcmd.get_int` with `minval` 3, set as both `x_count` and `y_count`); otherwise `MESH_MIN` and `MESH_MAX` (`parse_gcmd_coord`) and `PROBE_COUNT` (`parse_gcmd_pair` with `minval` 3); then, for both beds, `MESH_PPS` (`parse_gcmd_pair` with `minval` 0, into `mesh_x_pps` and `mesh_y_pps`) and `ALGORITHM` (`strip` then lower-case into `algo`); then the position of `need_cfg_update |= self.set_adaptive_mesh(gcmd)` (`:633`; B.16 writes the call, so here nothing is called and `need_cfg_update` stays as the options set it), `probe_method = gcmd.get_opt("METHOD")` else `"automatic"`, and the two `generate_points` branches of `:635-652` (the update branch first runs `verify_algorithm`, then `generate_points`, `Generating new points...` and the table); the `logging.info` lines are not kept.
- [ ] **Step 4: See them pass.** `UT 11 p4msh_calibrate_` ends `5 passed, 0 failed, 0 skipped`; `UT 11 p4msh_bedmesh_` ends `12 passed, 0 failed, 0 skipped` (the `PGP=1` texts); `UP 11 motion_bedmesh_` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.11 BedMeshCalibrate configuration".

### Task B.12: `BED_MESH_CALIBRATE` and `ProbeManager::start_probe` (no integration)
**Files:**
- Modify: `host/src/kc/motion/bed_mesh_impl.h`, `host/src/kc/motion/bed_mesh.cpp`, `host/test/kc/p4/test_msh_bedmesh.cpp`
**Interfaces:**
- Consumes: `K/extras/bed_mesh.py:668-677, 903-913, 1215-1262`; contract 4.17 (`ProbePointsHelper::set_finalize_callback`, `start_probe`, `FinalizeFn`: `true` = "retry"); contract 3.8 (retires `bed_mesh.cpp:302`).
- Produces: the command body (`PROFILE` default `"default"`; a blank value is `"Value for parameter 'PROFILE' must be specified"`; `set_mesh(nullptr)`; `update_config` with a `BedMeshError` turned into `ph::kc::CommandError(e.what())`; `probe_mgr.start_probe(gcmd)`); `ProbeManager::start_probe(const ph::gc::GCodeCommand&)` (`METHOD` lower-cased, default `automatic`; `printer.lookup_object("probe", nullptr)` as `PrinterProbe`, its `get_status(0.)` entry `name` starting `probe_eddy_current` with method `rapid_scan` calls `RapidScanHelper::perform_rapid_scan`, a `NotPortedError("RapidScanHelper.perform_rapid_scan", 4)` (D34: no `atan`, `sin`, `cos`; no scenario reaches it); otherwise it binds `probe_helper_.set_finalize_callback([this](const std::vector<double>& offsets, const std::vector<std::vector<double>>& positions) { finalize_(offsets, positions); return false; })` (`finalize_` is the `std::function` that `BedMeshCalibrate`'s constructor set in B.11, since `ProbeManager` holds no reference to `BedMeshCalibrate`; this branch first checks it: an empty `finalize_` is `KcError("ProbeManager.start_probe: no finalize callback")`, thrown before the helper is reached) AT THE FIRST CALL (a constructor-time binding would reach hom's stub before HO-C) and calls `probe_helper_.start_probe(gcmd)`); `_profile_name` becomes an optional internally (`profile_name()` keeps returning the text, `""` for none; `profile_name_is_none()` is added); 3 tests.
- [ ] **Step 1: Write the failing tests**:
```cpp
KC_TEST(p4msh_calibrate_cmd_blank_profile_and_mesh_kept) {   // :668-672: the name check comes before set_mesh(None)
  MsRig r(ms_cfg()); auto bm = r.bed_mesh(); bm->set_mesh(ms_mesh(kMsParams4, kMsM4, "old")); KC_CHECK_EQ(ms_run(r.f, "BED_MESH_CALIBRATE PROFILE=").error, std::string("Value for parameter 'PROFILE' must be specified")); CHECK(bm->get_mesh() != nullptr);
}
KC_TEST(p4msh_calibrate_cmd_config_error_is_command_error) {   // :673-677: a BedMeshError of update_config is gcmd.error(str(e)); set_mesh(None) already ran
  MsRig r(ms_cfg()); auto bm = r.bed_mesh(); bm->set_mesh(ms_mesh(kMsParams4, kMsM4, "old")); auto o = ms_run(r.f, "BED_MESH_CALIBRATE PROFILE=x MESH_MIN=20,20 MESH_MAX=20.5,20.5");
  KC_CHECK_EQ(o.error, std::string("bed_mesh: min/max points too close together")); CHECK(bm->get_mesh() == nullptr); KC_CHECK_EQ(bm->status().profile_name, std::string("")); KC_CHECK_EQ(bm->bmc().profile_name(), std::string("x"));
}
KC_TEST(p4msh_calibrate_start_probe_guard_and_automatic_branch) {   // :903-913: an empty finalize_ is the KcError of B.12 before the helper; with no probe object (the rig never calls r.probe()) can_scan is false, so METHOD=Rapid_Scan (lower-cased) takes the helper path, never the rapid scan
  MsRig r(ms_cfg()); auto bm = r.bed_mesh(); auto& m = bm->bmc().probe_mgr(); m.set_finalize({});
  KC_CHECK_EQ(ms_what_of([&] { m.start_probe(ms_command("BED_MESH_CALIBRATE")); }), std::string("ProbeManager.start_probe: no finalize callback"));
  m.set_finalize([](const std::vector<double>&, const Matrix&) {}); const std::string w = ms_what_of([&] { m.start_probe(ms_command("BED_MESH_CALIBRATE METHOD=Rapid_Scan")); });
  CHECK(w == "ProbePointsHelper.set_finalize_callback: plan 3" || w == "ProbePointsHelper.start_probe: plan 3" || w == "ProbePointsHelper._manual_probe_start: plan 4");   // a T0.7 stub of probe_points.cpp before HO-C; after it hom's start_probe takes the manual branch (no probe object, probe.py:441-447); never "RapidScanHelper.perform_rapid_scan: plan 4"
}
```
- [ ] **Step 2: See them fail.** `UT 12 p4msh_calibrate_` stops with a compile error naming `start_probe` (the plan 2 `ProbeManager` has none; without the third test the first two fail with `BedMeshCalibrate.cmd_BED_MESH_CALIBRATE: plan 3`).
- [ ] **Step 3: Implement** the body and `start_probe` (the order of checks is Python's; the `finalize_` check opens the helper branch).
- [ ] **Step 4: See them pass.** `UT 12 p4msh_calibrate_` ends `8 passed, 0 failed, 0 skipped`; `UP 12 motion_bedmesh_` passes. The probing past the helper is exercised by B.22 only (it needs hom's `ProbePointsHelper`).
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.12 BED_MESH_CALIBRATE command".

### Task B.13: `PrinterSkew` transform, `SET_SKEW` CLEAR and format errors, `SKEW_PROFILE LOAD` (no integration)
**Files:**
- Modify: `host/src/kc/motion/skew_impl.h`, `host/src/kc/motion/skew.cpp`, `host/test/kc/p3/test_motion_skew.cpp` (line 181: the `PrinterSkew.move: plan 3` assert)
- Create: `host/test/kc/p4/test_msh_skew.cpp`
**Interfaces:**
- Consumes: `K/extras/skew_correction.py:14-17, 57-77, 96-125`; contract 3.8 (retires `skew.cpp:30, 32, 34, 35, 73`: `move` and `SET_SKEW` here, `SKEW_PROFILE` here for `LOAD` and in B.19 for `SAVE`/`REMOVE`, `GET_CURRENT_SKEW` and `CALC_MEASURED_SKEW` in B.20).
- Produces: `calc_skew(pos)` (`pos[0] - pos[1] * xy - pos[2] * (xz - (xy * yz))`), `move`, `_update_skew` (sets the three factors, `reset_last_position()`), `SET_SKEW` (`CLEAR` int non-zero; each plane `XY`, `XZ`, `YZ`: strip, split at most twice on `,`, `ph::gc::py_float` of each stripped part, anything but three numbers is `CommandError("skew_correction: improperly formatted entry for plane [<plane>]\n<commandline>")`; the factor is `calc_skew_factor(a, b, c)`, declared as `double calc_skew_factor(double ac, double bd, double ad)` with the body `throw NotPortedError("calc_skew_factor", 3)` until B.20), `SKEW_PROFILE` (`LOAD`: `"skew_correction:  Load failed, unknown profile [<name>]"` through `gcmd.respond_info`; `SAVE` and `REMOVE` are `NotPortedError("PrinterSkew.cmd_SKEW_PROFILE: SAVE", 3)` and `...: REMOVE` until B.19); `GET_CURRENT_SKEW` and `CALC_MEASURED_SKEW` stay the plan 2 shells; 4 tests.
- [ ] **Step 1: Write the failing tests** (`ms_cfg(kMsBedMeshDefault, kMsSkewProfiles)`; `sk = r.skew()`, whose `next_transform()` is the `MsToolHead`):
```cpp
KC_TEST(p4msh_skew_move_applies_calc_skew) {   // RES/base:skew: factor 0.0021223946974441455 moves G1 X100 Y100 Z0.3 to [99.78776053025558, 100.0, 0.3, 0.0] and X150 Y120 Z5 to [149.7453126363067, 120.0, 5.0, 0.0]
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsSkewProfiles)); auto &c = r.c; auto sk = r.skew(); ms_run(r.f, "SKEW_PROFILE LOAD=p1"); sk->move({100., 100., 0.3, 0.}, 50.); sk->move({150., 120., 5., 0.}, 50.);
  CHECK(ms_bits_eq(c.th->moves[0].first, {99.78776053025558, 100.0, 0.3, 0.0})); CHECK(ms_bits_eq(c.th->moves[1].first, {149.7453126363067, 120.0, 5.0, 0.0})); KC_CHECK_BITS_EQ(c.th->moves[1].second, 50.0);
}
KC_TEST(p4msh_skew_calc_skew_xz_yz_round_trip) {   // :57-66 with the exact binary factors of p2: calc_skew([100,80,20,1.5]) = [94.39453125, 79.6875, 20, 1.5], and get_position unskews it back
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsSkewProfiles)); auto &c = r.c; auto sk = r.skew(); ms_run(r.f, "SKEW_PROFILE LOAD=p2"); sk->move({100., 80., 20., 1.5}, 10.); CHECK(ms_bits_eq(c.th->moves[0].first, {94.39453125, 79.6875, 20., 1.5}));
  c.th->pos = {94.39453125, 79.6875, 20., 1.5}; CHECK(ms_bits_eq(sk->get_position(), {100., 80., 20., 1.5}));
}
KC_TEST(p4msh_skew_clear_and_load_reset_last_position) {   // :72-77, 116-125: CLEAR and LOAD reset the position, an unknown profile does not
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsSkewProfiles)); auto &c = r.c; auto sk = r.skew(); KC_CHECK_EQ(ms_run(r.f, "SKEW_PROFILE LOAD=nosuch").out, (std::vector<std::string>{"// skew_correction:  Load failed, unknown profile [nosuch]"})); KC_CHECK_EQ(c.gm->resets, 0);
  ms_run(r.f, "SKEW_PROFILE LOAD=p2"); KC_CHECK_EQ(c.gm->resets, 1); KC_CHECK_BITS_EQ(sk->xy_factor(), 0.0625); ms_run(r.f, "SET_SKEW CLEAR=1"); KC_CHECK_EQ(c.gm->resets, 2); KC_CHECK_BITS_EQ(sk->xy_factor(), 0.0); KC_CHECK_BITS_EQ(sk->yz_factor(), 0.0);
}
KC_TEST(p4msh_skew_set_skew_format_errors) {   // :104-112: the error names the plane and quotes the command line
  MsRig r(ms_cfg()); auto sk = r.skew(); for (const char* l : {"SET_SKEW XY=1,2", "SET_SKEW XZ=1,2,x", "SET_SKEW YZ=1,2,3,4"}) { const std::string line = l; KC_CHECK_EQ(ms_run(r.f, line).error, "skew_correction: improperly formatted entry for plane [" + line.substr(9, 2) + "]\n" + line); }
}
```
- [ ] **Step 2: See them fail.** `UT 13 p4msh_skew_` fails with `PrinterSkew.move: plan 3`.
- [ ] **Step 3: Implement** as listed. In the plan 2 test replace the `PrinterSkew.move: plan 3` assert by `KC_CHECK_EQ(what_of([&] { skew->move({1., 2., 3., 4.}, 5.); }), std::string());` (the plan 2 fake transform accepts it); `command grep -n ": plan 3" host/test/kc/p3/test_motion_skew.cpp` then prints nothing.
- [ ] **Step 4: See them pass.** `UT 13 p4msh_skew_` ends `4 passed, 0 failed, 0 skipped`; `UP 13 motion_skew_` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.13 PrinterSkew transform".

### Task B.14: `ExcludeObject` state, definitions, commands and status (no integration)
**Files:**
- Modify: `host/src/kc/motion/exclude_object_impl.h`, `host/src/kc/motion/exclude_object.cpp`
- Create: `host/test/kc/p4/test_msh_exclude.cpp`
**Interfaces:**
- Consumes: `K/extras/exclude_object.py:11-36, 75-83, 195-302`; contract 4.18, 4.2; `ph::gc::py_upper_ascii`; contract 3.8 (retires `exclude_object.cpp:28, 29, 31, 33, 36` together with B.15).
- Produces: state `objects_` (a `StatusVal` list of dicts), `excluded_objects_` (`std::vector<std::string>`), `current_object_` (`std::optional<std::string>`); `StatusVal get_status(double) override` = `{objects, excluded_objects (a list of Str), current_object (Str or None)}`; `_reset_state`, `_reset_file` (the `virtual_sdcard:reset_file` handler body and `EXCLUDE_OBJECT_DEFINE RESET=1`), the four commands, `_add_object_definition` (a stable sort by `name`), `_list_objects`, `_list_excluded_objects`. A definition is built as Python builds it: `{name}`, then the remaining raw parameters of `gcmd.params()` in command-line order (keys as parsed, upper-case; values `StatusVal::str`), THEN `center` (`py_json_loads("[" + center + "]")`) and `polygon` when present. `_exclude_object` and `_unexclude_object` write their K lines through `printer_.gcode().respond_info`; `_exclude_object` calls a private `_register_transform()` whose body here is `throw NotPortedError("ExcludeObject._register_transform", 3)` (B.15 writes it); `_reset_file` calls a private `_unregister_transform()` (`:75-76`), which B.14 declares with only the first statement of the Python, `if next_transform_ == nullptr: return` over a private `MoveTransform* next_transform_ = nullptr` (nothing sets it before B.15, so the early return is the whole body here and test 5 reaches it), and B.15 completes the body; 6 tests.
- [ ] **Step 1: Write the failing tests**:
```cpp
KC_TEST(p4msh_exclude_object_define_sorted_and_list) {   // :245-271, RES/base:exclude_define: names are upper-cased, the list is sorted, JSON=1 prints json.dumps
  MsRig r(ms_cfg()); auto &f = r.f; auto ex = r.exclude(); ms_run(f, "EXCLUDE_OBJECT_DEFINE NAME=obj2 EXTRA=abc CENTER=120.5,120 POLYGON=[[110,110],[130,110]]"); ms_run(f, "EXCLUDE_OBJECT_DEFINE NAME=obj1");
  KC_CHECK_EQ(ms_run(f, "EXCLUDE_OBJECT_DEFINE").out, (std::vector<std::string>{"// Known objects: OBJ1 OBJ2"}));
  KC_CHECK_EQ(ms_run(f, "EXCLUDE_OBJECT_DEFINE JSON=1").out, (std::vector<std::string>{"// Known objects: [{\"name\": \"OBJ1\"}, {\"name\": \"OBJ2\", \"EXTRA\": \"abc\", \"center\": [120.5, 120], \"polygon\": [[110, 110], [130, 110]]}]"}));
}
KC_TEST(p4msh_exclude_object_status_kinds) {   // contract 4.18: Int and Float stay apart in the status; center and polygon follow the raw FOO=bar
  MsRig r(ms_cfg()); auto ex = r.exclude(); ms_run(r.f, "EXCLUDE_OBJECT_DEFINE NAME=part FOO=bar CENTER=100,100.5 POLYGON=[[90,90],[110.5,90],[110,110]]"); StatusVal st = ex->get_status(0.); const StatusVal& o = st.find("objects")->items()[0];
  const char* keys[] = {"name", "FOO", "center", "polygon"}; for (size_t i = 0; i < 4; i++) KC_CHECK_EQ(o.entries()[i].first, std::string(keys[i]));
  CHECK(o.find("center")->items()[0].kind() == StatusVal::Kind::Int); CHECK(o.find("center")->items()[1].kind() == StatusVal::Kind::Float); CHECK(o.find("polygon")->items()[1].items()[0].kind() == StatusVal::Kind::Float); CHECK(o.find("polygon")->items()[1].items()[1].kind() == StatusVal::Kind::Int);
  KC_CHECK_EQ(st.entries()[0].first, std::string("objects")); KC_CHECK_EQ(st.entries()[1].first, std::string("excluded_objects")); KC_CHECK_EQ(st.entries()[2].first, std::string("current_object")); CHECK(st.find("current_object")->kind() == StatusVal::Kind::None);
}
KC_TEST(p4msh_exclude_object_start_end_texts) {   // :195-216: START of an unknown name defines it; END with another name says so and still ends; with no transform and no current object END is silent
  MsRig r(ms_cfg()); auto &f = r.f; auto ex = r.exclude(); ms_run(f, "EXCLUDE_OBJECT_START NAME=a"); StatusVal st = ex->get_status(0.); KC_CHECK_EQ(st.find("current_object")->as_str(), std::string("A")); KC_CHECK_EQ(st.find("objects")->items().size(), (size_t)1);
  KC_CHECK_EQ(ms_run(f, "EXCLUDE_OBJECT_END NAME=b").out, (std::vector<std::string>{"// EXCLUDE_OBJECT_END NAME=B does not match the current object NAME=A"})); CHECK(ex->get_status(0.).find("current_object")->kind() == StatusVal::Kind::None); CHECK(ms_run(f, "EXCLUDE_OBJECT_END").out.empty());
}
KC_TEST(p4msh_exclude_object_list_current_and_unexclude) {   // :218-243 without a transform: no argument lists, CURRENT with no current object is an error, RESET with a NAME unexcludes (K through the dispatcher)
  MsRig r(ms_cfg()); auto &f = r.f; auto ex = r.exclude(); KC_CHECK_EQ(ms_run(f, "EXCLUDE_OBJECT").out, (std::vector<std::string>{"// Excluded objects:"})); KC_CHECK_EQ(ms_run(f, "EXCLUDE_OBJECT CURRENT=1").error, std::string("There is no current object to cancel"));
  const size_t k0 = f.printer->recorders().k.size(); ms_run(f, "EXCLUDE_OBJECT RESET=1 NAME=x"); KC_CHECK_EQ(ms_k(f, k0), (std::vector<std::string>{"// Unexcluding object X"})); ms_run(f, "EXCLUDE_OBJECT RESET=1"); KC_CHECK_EQ(ex->get_status(0.).find("excluded_objects")->items().size(), (size_t)0);
}
KC_TEST(p4msh_exclude_object_define_reset_and_reset_file) {   // :81-83, 245-251: DEFINE RESET=1 and the virtual_sdcard:reset_file event both clear objects, excluded objects and the current object
  MsRig r(ms_cfg()); auto &f = r.f; auto ex = r.exclude(); ms_run(f, "EXCLUDE_OBJECT_DEFINE NAME=a"); ms_run(f, "EXCLUDE_OBJECT_START NAME=a"); ms_run(f, "EXCLUDE_OBJECT_DEFINE RESET=1"); StatusVal s = ex->get_status(0.); KC_CHECK_EQ(s.find("objects")->items().size(), (size_t)0); CHECK(s.find("current_object")->kind() == StatusVal::Kind::None);
  ms_run(f, "EXCLUDE_OBJECT_DEFINE NAME=b"); f.printer->send_event("virtual_sdcard:reset_file"); KC_CHECK_EQ(ex->get_status(0.).find("objects")->items().size(), (size_t)0);
  ms_run(f, "EXCLUDE_OBJECT_DEFINE NAME=c"); ms_run(f, "EXCLUDE_OBJECT_DEFINE RESET=0"); KC_CHECK_EQ(ex->get_status(0.).find("objects")->items().size(), (size_t)0);   // :248-250 RESET is tested as a non-empty STRING: "0" still resets
}
KC_TEST(p4msh_exclude_object_define_bad_json_is_internal_error) {   // :263, 266: json.loads raises a plain exception (the bare-except path, D10), not a CommandError: ms_run lets it propagate
  MsRig r(ms_cfg()); auto ex = r.exclude(); KC_CHECK_EQ(ms_what_of([&] { ms_run(r.f, "EXCLUDE_OBJECT_DEFINE NAME=a POLYGON=[1,"); }).rfind("json: ", 0), (size_t)0);
}
```
- [ ] **Step 2: See them fail.** `UT 14 p4msh_exclude_object_` fails with `ExcludeObject.cmd_EXCLUDE_OBJECT_DEFINE: plan 3`.
- [ ] **Step 3: Implement** the state, commands, status and `_reset_file`; the `virtual_sdcard:reset_file` handler keeps its label and its slot. `RESET` and `CURRENT` of `EXCLUDE_OBJECT` and `RESET` of `EXCLUDE_OBJECT_DEFINE` are read with `gcmd.get(..., None)` and tested by truthiness of the raw string (`exclude_object.py:220-224, 235, 247-250`): any non-empty value is set, so `RESET=0` resets and only `RESET=` is false; do not use `get_int`.
- [ ] **Step 4: See them pass.** `UT 14 p4msh_exclude_object_` ends `6 passed, 0 failed, 0 skipped`; `UP 14 motion_exclude_` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.14 ExcludeObject commands and status".

### Task B.15: `ExcludeObject` move transform (no integration)
**Files:**
- Modify: `host/src/kc/motion/exclude_object_impl.h`, `host/src/kc/motion/exclude_object.cpp`, `host/test/kc/p4/test_msh_exclude.cpp`
**Interfaces:**
- Consumes: `K/extras/exclude_object.py:38-79, 94-193`; contract 4.11 (`ToolHead::get_extruder_name`), `units/tuning_tower.h` (`TuningTower::is_active`), `GCodeMove::set_move_transform`, `reset_last_position`; `py_max`.
- Produces: `ExcludeObject` also derives `MoveTransform`; `_register_transform` (a no-op when `lookup_as<TuningTower>("tuning_tower")->is_active()`; else `next_transform_ = set_move_transform(this, true)`, `extrusion_offsets_` (`std::map<std::string, std::vector<double>>`), `initial_extrusion_moves_ = 5`, `last_position_`, then `get_position()` and the two `last_position_*` copies), `_unregister_transform` (the tuning-tower test, `set_move_transform(next, true)`, `next_transform_ = nullptr`, `reset_last_position()`), `get_position`, `move` with `_normal_move`, `_ignore_move`, `_move_into_excluded_region`, `_move_from_excluded_region`, `_test_in_excluded_region`; `max_position_extruded_` and `max_position_excluded_` start at 0. and use `py_max(old, newpos[3])`; the extruder name is `lookup_as<ToolHead>("toolhead")->get_extruder_name()`; 5 tests.
- [ ] **Step 1: Write the failing tests** (`MsToolHead` position `{0,0,0,0}`; the sequence is worked by hand from `:94-165`; tests 3 and 4 share it through the helper `ms_ex_leave_region`, added to the anonymous namespace of `test_msh_exclude.cpp`):
```cpp
namespace {
// EXCLUDE_OBJECT NAME=A, START NAME=A, five extruding moves (initial_extrusion_moves counts down), two moves inside A that are swallowed (X offsets 10, 20 and E offsets 1, 2), START NAME=B, one move out of the region
void ms_ex_leave_region(MsRig& r, MoveTransform& t) {
  ms_run(r.f, "EXCLUDE_OBJECT NAME=A"); ms_run(r.f, "EXCLUDE_OBJECT_START NAME=A");
  for (int i = 1; i <= 5; i++) t.move({10. * i, 0., 0., (double)i}, 50.); t.move({60., 0., 0., 6.}, 50.); t.move({70., 0., 0., 7.}, 50.);
  ms_run(r.f, "EXCLUDE_OBJECT_START NAME=B"); t.move({80., 0., 0., 8.}, 50.);
}
}  // namespace
KC_TEST(p4msh_exclude_object_register_and_unregister_transform) {   // :38-73: EXCLUDE_OBJECT registers the transform (force) BEFORE the K line; _reset_file puts the next one back and resets the position
  MsRig r(ms_cfg()); auto &f = r.f; auto &c = r.c; auto ex = r.exclude(); const size_t k0 = f.printer->recorders().k.size(); ms_run(f, "EXCLUDE_OBJECT NAME=obj1"); KC_CHECK_EQ(ms_k(f, k0), (std::vector<std::string>{"// Excluding object OBJ1"}));
  CHECK(c.gm->last == static_cast<MoveTransform*>(ex.get())); CHECK(c.gm->last_force); StatusVal st = ex->get_status(0.); KC_CHECK_EQ(st.find("excluded_objects")->items()[0].as_str(), std::string("OBJ1"));
  const int r0 = c.gm->resets; f.printer->send_event("virtual_sdcard:reset_file"); CHECK(c.gm->last == static_cast<MoveTransform*>(c.th.get())); KC_CHECK_EQ(c.gm->resets, r0 + 1);
}
KC_TEST(p4msh_exclude_object_tuning_tower_active_skips_transform) {   // :39-44: no transform; the text and the list still happen
  MsRig r(ms_cfg()); auto &f = r.f; auto &c = r.c; auto ex = r.exclude(); c.tt->active = true; const size_t k0 = f.printer->recorders().k.size(); ms_run(f, "EXCLUDE_OBJECT NAME=obj1"); KC_CHECK_EQ(c.gm->calls, 0); KC_CHECK_EQ(ms_k(f, k0), (std::vector<std::string>{"// Excluding object OBJ1"}));
}
KC_TEST(p4msh_exclude_object_ignore_and_leave_region) {   // the five extruding moves go out unchanged, the two inside A are swallowed (six moves in all: the 6th is the 80 move); the first move after START NAME=B goes out with E 8 - 2 = 6
  MsRig r(ms_cfg()); auto &c = r.c; auto ex = r.exclude(); MoveTransform& t = *ex; ms_ex_leave_region(r, t);
  KC_CHECK_EQ(c.th->moves.size(), (size_t)6); CHECK(ms_bits_eq(c.th->moves[4].first, {50., 0., 0., 5.})); CHECK(ms_bits_eq(c.th->moves[5].first, {80., 0., 0., 6.})); KC_CHECK_BITS_EQ(c.th->moves[5].second, 50.0);
}
KC_TEST(p4msh_exclude_object_get_position_adds_extrusion_offset) {   // :94-100 after the same sequence: the next position [80,0,0,6] plus the offset (0,0,0,2)
  MsRig r(ms_cfg()); auto &c = r.c; auto ex = r.exclude(); MoveTransform& t = *ex; ms_ex_leave_region(r, t);
  c.th->pos = {80., 0., 0., 6.}; CHECK(ms_bits_eq(t.get_position(), {80., 0., 0., 8.}));
}
KC_TEST(p4msh_exclude_object_end_with_transform_message) {   // :204-208: with the transform registered and no current object, END says so
  MsRig r(ms_cfg()); auto ex = r.exclude(); ms_run(r.f, "EXCLUDE_OBJECT NAME=A"); KC_CHECK_EQ(ms_run(r.f, "EXCLUDE_OBJECT_END").out, (std::vector<std::string>{"// EXCLUDE_OBJECT_END called, but no object is currently active"}));
}
```
- [ ] **Step 2: See them fail.** `UT 15 p4msh_exclude_object_` stops with a compile error naming `MoveTransform` (`ExcludeObject` does not derive it before this task, so `static_cast<MoveTransform*>(ex.get())` and `MoveTransform& t = *ex` do not compile).
- [ ] **Step 3: Implement** the transform members line for line (the five initial moves and the three offset-clearing conditionals of `_normal_move` stay as written). Afterwards `command grep -nE "(motion_shell_(handler|event)|NotPortedError)\(.*, 3\)" host/src/kc/motion/exclude_object.cpp` prints nothing.
- [ ] **Step 4: See them pass.** `UT 15 p4msh_exclude_object_` ends `11 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.15 ExcludeObject transform".

### Task B.16: native `ADAPTIVE` (`set_adaptive_mesh`) (no integration)
**Files:**
- Modify: `host/src/kc/motion/bed_mesh_impl.h`, `host/src/kc/motion/bed_mesh.cpp`, `host/test/kc/p4/test_msh_bedmesh.cpp`
**Interfaces:**
- Consumes: `K/extras/bed_mesh.py:475-583`; B.11 (`update_config` calls it), B.14 (`ExcludeObject::get_status`); contract 6.4 (no scenario compares it: ported and unit-tested only).
- Produces: `bool set_adaptive_mesh(const ph::gc::GCodeCommand&)` (public for the tests): `ADAPTIVE` int 0 returns false; no `exclude_object` object (`lookup_object("exclude_object", nullptr)`) says `"Exclude objects not enabled. Using full mesh..."` and returns false; no objects returns false silently; the texts `Found %s objects`, `Original mesh bounds: (%s,%s)`, `Original probe count: (%s,%s)`, `Adapted mesh bounds: (%s,%s)`, `Ratio: (%s, %s)`, `Adapted probe count: (%s,%s)` print Python's `str` of tuples and lists (`py_float_repr` per element: the original bounds are tuples `(20.0, 20.0)`, the adapted ones lists `[40.0, 40.0]`); the round-bed branch and `_profile_name = None` as written; polygon points are Int or Float `StatusVal`s read as reals; `ceil` is `py_int(std::ceil(x))`, `** 2` is `py_pow2`; 3 tests.
- [ ] **Step 1: Write the failing tests**:
```cpp
KC_TEST(p4msh_calibrate_adaptive_rectangular_texts) {   // :475-583 by hand: polygon 40..60, margin 0.0, original 20..180, 5x5: size (20.0, 20.0), ratio (0.125, 0.125), ceil(5 * 0.125) = 1 -> 3
  MsRig r(ms_cfg()); auto bm = r.bed_mesh(); auto ex = r.exclude(); ms_run(r.f, "EXCLUDE_OBJECT_DEFINE NAME=a POLYGON=[[40,40],[60,40],[60,60],[40,60]]"); std::vector<std::string> t; CHECK(bm->bmc().set_adaptive_mesh(ms_command("BED_MESH_CALIBRATE ADAPTIVE=1", &t)));
  const char* want[] = {"Found 1 objects", "Original mesh bounds: ((20.0, 20.0),(180.0, 180.0))", "Original probe count: (5,5)", "Adapted mesh bounds: ([40.0, 40.0],[60.0, 60.0])", "Ratio: (0.125, 0.125)", "Adapted probe count: (3,3)"};
  KC_CHECK_EQ(t.size(), (size_t)6); for (int i = 0; i < 6; i++) KC_CHECK_EQ(t[i], std::string("// ") + want[i]); KC_CHECK_EQ(bm->bmc().mesh_config().x_count, 3); CHECK(bm->bmc().mesh_min() == Point2(40., 40.)); CHECK(bm->bmc().profile_name_is_none());
}
KC_TEST(p4msh_calibrate_adaptive_round_branch) {   // :556-577: polygon +-10, mesh_radius 100: adapted radius sqrt(800) / 2 = 14.142135623730951, origin (0, 0), count max(3, 3) + 1 - (3 % 2) = 3
  MsRig r(ms_cfg("mesh_radius: 100\nround_probe_count: 5\nspeed: 200\nhorizontal_move_z: 5\n")); auto bm = r.bed_mesh(); auto ex = r.exclude(); ms_run(r.f, "EXCLUDE_OBJECT_DEFINE NAME=a POLYGON=[[-10,-10],[10,-10],[10,10],[-10,10]]");
  CHECK(bm->bmc().set_adaptive_mesh(ms_command("BED_MESH_CALIBRATE ADAPTIVE=1"))); KC_CHECK_BITS_EQ(*bm->bmc().radius(), 14.142135623730951); KC_CHECK_BITS_EQ(bm->bmc().origin()->first, 0.0); KC_CHECK_EQ(bm->bmc().mesh_config().x_count, 3);
}
KC_TEST(p4msh_calibrate_adaptive_fallbacks) {   // :476-486: ADAPTIVE=0, no objects, no exclude_object object
  MsRig r(ms_cfg()); auto bm = r.bed_mesh(); auto ex = r.exclude(); CHECK(!bm->bmc().set_adaptive_mesh(ms_command("BED_MESH_CALIBRATE"))); std::vector<std::string> t; CHECK(!bm->bmc().set_adaptive_mesh(ms_command("BED_MESH_CALIBRATE ADAPTIVE=1", &t))); CHECK(t.empty());
  MsRig q(ms_cfg()); auto b2 = q.bed_mesh(); CHECK(!b2->bmc().set_adaptive_mesh(ms_command("BED_MESH_CALIBRATE ADAPTIVE=1", &t))); KC_CHECK_EQ(t, (std::vector<std::string>{"// Exclude objects not enabled. Using full mesh..."}));
}
```
(the first two `MsRig` lines load `exclude_object` through `r.exclude()`; the third rig does not: its registry has no `exclude_object`.)
- [ ] **Step 2: See them fail.** `UT 16 p4msh_calibrate_adaptive_` stops with a compile error naming `set_adaptive_mesh`.
- [ ] **Step 3: Implement** `set_adaptive_mesh` and call it from `update_config` (`need_cfg_update |= ...`, the position of `:633`).
- [ ] **Step 4: See them pass.** `UT 16 p4msh_calibrate_` ends `11 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.16 native adaptive mesh".

### Task B.17: `ProfileManager` save, load, remove and the command (needs HO-A)
**Files:**
- Modify: `host/src/kc/motion/bed_mesh_impl.h`, `host/src/kc/motion/profile.cpp`, `host/src/kc/motion/bed_mesh.cpp`
- Create: `host/test/kc/p4/test_msh_profile.cpp`
**Interfaces:**
- Consumes: HO-A (`ConfigFileObject::set`, `remove_section`, contract 4.9; its status carries `save_config_pending` and `save_config_pending_items`); `K/extras/bed_mesh.py:1676-1816`; contract 3.8 (retires `bed_mesh.cpp:412`).
- Produces: `ProfileManager(Config&, BedMesh&)` (BedMesh passes `*this`, kept as `bedmesh_`); `save_profile`, `load_profile` (it builds `ZMesh(mesh_params, prof_name, [this] { bedmesh_.yield(); })`, a ZMesh constructed with the BedMesh yield as `bed_mesh.py:1774` passes `self.reactor`, because `build_mesh` runs before `set_mesh` installs one: the 17 yields of test 3), `remove_profile`, the command body (`LOAD`, `SAVE`, `REMOVE` in that order, each read with `get_opt`; a blank value, `SAVE=default` and `Invalid syntax '<commandline>'` as in `:1796-1816`); `save_profile` writes its K text through `printer_.gcode().respond_info`, sets `configfile.set(cfg_name, key, PyVal)` (`version` Int 1, `points` Str of `"\n" + rows joined by "\n"` with row `"  " + ", ".join("%.6f")`, then every param in the mesh's own order) with one `bedmesh.yield()` per row and per key, stores `{points, mesh_params}` in a copy of the profile list (an existing name keeps its slot) and calls `update_status()`; 5 tests.
- [ ] **Step 1: Write the failing tests** (`ms_cfg(kMsBedMeshDefault, kMsStoredProfile)`; `y` is a `MsYields` installed with `bm->set_yield_hook(y.fn())`; the pending items are read from `f.cf->get_status(0.)`):
```cpp
KC_TEST(p4msh_profile_save_pending_items) {   // :1728-1766, F4 3.7: str(value) strings in the mesh's param order, the rounded matrix, save_config_pending true
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsStoredProfile)); auto &f = r.f; auto bm = r.bed_mesh(); bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); ms_run(f, "BED_MESH_PROFILE SAVE=prof2"); StatusVal cs = f.cf->get_status(0.); CHECK(cs.find("save_config_pending")->as_bool());
  const StatusVal& p = *cs.find("save_config_pending_items")->find("bed_mesh prof2"); const char* keys[] = {"version", "points", "x_count", "y_count", "mesh_x_pps", "mesh_y_pps", "algo", "tension", "min_x", "max_x", "min_y", "max_y"}; for (size_t i = 0; i < 12; i++) KC_CHECK_EQ(p.entries()[i].first, std::string(keys[i]));
  KC_CHECK_EQ(p.find("points")->as_str(), std::string("\n  0.010000, 0.020000, 0.035000, 0.050000\n  0.015000, 0.022000, 0.040000, 0.061000\n  0.005000, 0.018000, 0.033000, 0.047000\n  -0.010000, 0.000000, 0.021000, 0.039000"));
  KC_CHECK_EQ(p.find("version")->as_str(), std::string("1")); KC_CHECK_EQ(p.find("tension")->as_str(), std::string("0.2")); KC_CHECK_EQ(p.find("min_x")->as_str(), std::string("20.0")); KC_CHECK_EQ(p.find("x_count")->as_str(), std::string("4"));
}
KC_TEST(p4msh_profile_save_status_text_and_pauses) {   // :1750-1766: the 3-line text, the new profile in the status, 3 * yc + my + 10 yields (4x4 bicubic pps 2: 12 + 10 + 10 = 32); without a mesh the unable text
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsStoredProfile)); auto &f = r.f; auto bm = r.bed_mesh(); MsYields y; bm->set_yield_hook(y.fn()); bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); const size_t k0 = f.printer->recorders().k.size(); y.n = 0; ms_run(f, "BED_MESH_PROFILE SAVE=prof2"); KC_CHECK_EQ(y.n, 32);
  KC_CHECK_EQ(ms_k(f, k0), (std::vector<std::string>{"// Bed Mesh state has been saved to profile [prof2]\n// for the current session.  The SAVE_CONFIG command will\n// update the printer config file and restart the printer."})); CHECK(bm->get_status(0.).find("profiles")->find("prof2") != nullptr);
  bm->set_mesh(nullptr); const size_t k1 = f.printer->recorders().k.size(); ms_run(f, "BED_MESH_PROFILE SAVE=x"); KC_CHECK_EQ(ms_k(f, k1), (std::vector<std::string>{"// Unable to save to profile [x], the bed has not been probed"}));
}
KC_TEST(p4msh_profile_load_and_unknown) {   // :1767-1779: LOAD of the stored lagrange 3x3 profile: build_mesh 17 + update_status 3 + 7 = 27 yields, no K text; unknown is gcode.error
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsStoredProfile)); auto &f = r.f; auto bm = r.bed_mesh(); MsYields y; bm->set_yield_hook(y.fn()); auto o = ms_run(f, "BED_MESH_PROFILE LOAD=prof1"); CHECK(o.error.empty() && o.out.empty()); KC_CHECK_EQ(y.n, 27); KC_CHECK_EQ(bm->get_mesh()->get_profile_name(), std::string("prof1"));
  KC_CHECK_EQ(ms_run(f, "BED_MESH_PROFILE LOAD=nosuch").error, std::string("bed_mesh: Unknown profile [nosuch]"));
}
KC_TEST(p4msh_profile_remove_texts) {   // :1780-1794; contract 4.9, Changes 26: remove_section acts on the AUTOSAVE BLOCK alone, so the stored profile sits there (ms_cfg_saved); the section becomes null in the pending items, the profile leaves the status, the 3-line text
  MsRig r(ms_cfg_saved(kMsBedMeshDefault, kMsStoredProfile)); auto &f = r.f; auto bm = r.bed_mesh(); const size_t k0 = f.printer->recorders().k.size(); ms_run(f, "BED_MESH_PROFILE REMOVE=prof1");
  KC_CHECK_EQ(ms_k(f, k0), (std::vector<std::string>{"// Profile [prof1] removed from storage for this session.\n// The SAVE_CONFIG command will update the printer\n// configuration and restart the printer"})); CHECK(bm->get_status(0.).find("profiles")->find("prof1") == nullptr);
  StatusVal cs = f.cf->get_status(0.); CHECK(cs.find("save_config_pending")->as_bool()); const StatusVal* pend = cs.find("save_config_pending_items")->find("bed_mesh prof1"); CHECK(pend != nullptr && pend->kind() == StatusVal::Kind::None);
  const size_t k1 = f.printer->recorders().k.size(); ms_run(f, "BED_MESH_PROFILE REMOVE=nosuch"); KC_CHECK_EQ(ms_k(f, k1), (std::vector<std::string>{"// No profile named [nosuch] to remove"}));
  MsRig q(ms_cfg(kMsBedMeshDefault, kMsStoredProfile)); auto b2 = q.bed_mesh(); ms_run(q.f, "BED_MESH_PROFILE REMOVE=prof1"); CHECK(b2->get_status(0.).find("profiles")->find("prof1") == nullptr);   // a profile of the REGULAR text leaves the status but is no change of the saved config: no pending entry, no pending flag
  StatusVal qs = q.f.cf->get_status(0.); CHECK(!qs.find("save_config_pending")->as_bool()); CHECK(qs.find("save_config_pending_items")->find("bed_mesh prof1") == nullptr);
}
KC_TEST(p4msh_profile_command_branches) {   // :1796-1816: LOAD, SAVE, REMOVE in that order, the blank value, the reserved name, the syntax text
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsStoredProfile)); auto &f = r.f; auto bm = r.bed_mesh(); KC_CHECK_EQ(ms_run(f, "BED_MESH_PROFILE").out, (std::vector<std::string>{"// Invalid syntax 'BED_MESH_PROFILE'"})); KC_CHECK_EQ(ms_run(f, "BED_MESH_PROFILE SAVE=default").out, (std::vector<std::string>{"// Profile 'default' is reserved, please choose another profile name."}));
  KC_CHECK_EQ(ms_run(f, "BED_MESH_PROFILE LOAD=").error, std::string("Value for parameter 'LOAD' must be specified")); KC_CHECK_EQ(ms_run(f, "BED_MESH_PROFILE LOAD=nosuch SAVE=x").error, std::string("bed_mesh: Unknown profile [nosuch]"));
}
```
- [ ] **Step 2: See them fail.** `UT 17 p4msh_profile_` fails with `ProfileManager.cmd_BED_MESH_PROFILE: plan 3` (the task cannot start before HO-A is in the branch).
- [ ] **Step 3: Implement** the four members; `load_profile` builds `ZMesh(mesh_params, prof_name, [this] { bedmesh_.yield(); })` from the stored `mesh_params` list (the BedMesh yield, B.8's public `yield()`), runs `build_mesh` and calls `bedmesh.set_mesh` (a `BedMeshError` becomes a command error).
- [ ] **Step 4: See them pass.** `UT 17 p4msh_profile_` ends `5 passed, 0 failed, 0 skipped`; `UP 17 motion_bedmesh_` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.17 ProfileManager".

### Task B.18: `probe_finalize` (needs HO-A)
**Files:**
- Modify: `host/src/kc/motion/bed_mesh_impl.h`, `host/src/kc/motion/bed_mesh.cpp`
- Create: `host/test/kc/p4/test_msh_finalize.cpp`
**Interfaces:**
- Consumes: HO-A (`save_profile` writes through `configfile.set`); `K/extras/bed_mesh.py:364-371, 678-825`; B.4, B.8, B.12, B.17.
- Produces: `BedMeshCalibrate::probe_finalize(offsets, positions)` with `_reactor_yield` and `_reactor_yield_interval(n, 500)` (a yield BEFORE element `i` when `i % 500 == 499`; every yield is `bedmesh.yield()`), the matrix assembly with `bed_mesh_isclose(pos[1], prev_pos[1], 1e-09, .1)`, the round-bed padding (`py_floordiv_i`), the four `gcode.error` texts, `ZMesh(params, profile_name, yield)` with `params` = `mesh_config` plus `min_x`, `max_x` (`min`/`max` by key over the base points: first on ties), `min_y`, `max_y` as `PyVal` Ints and Reals in that order, `set_zero_reference` in `InMesh` mode, `set_mesh`, `printer_.gcode().respond_info("Mesh Bed Leveling Complete")`, `save_profile` unless the profile name is none; positions are `round(p[0], 2)`, `round(p[1], 2)` (`py_round`) and the deviation `logging.info` is not kept; 6 tests.
- [ ] **Step 1: Write the failing tests** (the file starts with `const std::string kBody3 = "mesh_min: 20, 20\nmesh_max: 100, 100\nprobe_count: 3, 3\nhorizontal_move_z: 5\nspeed: 200\n";` in the anonymous namespace: base points `(20,20) (60,20) (100,20) | (100,60) (60,60) (20,60) | (20,100) (60,100) (100,100)`, default lagrange pps 2; offsets `{-20, -10, 1.25}`; the positions' x and y are not read except for a log line, `ms_positions` leaves them 0):
```cpp
KC_TEST(p4msh_finalize_matrix_rows_and_status) {   // :744-780, 808-825: odd rows are inserted at index 0, z_offset 1.25 is subtracted, the mesh is set and saved under the profile name
  MsRig r(ms_cfg(kBody3)); auto &f = r.f; auto bm = r.bed_mesh(); const size_t k0 = f.printer->recorders().k.size(); bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(9, 1.25));
  CHECK(bm->get_mesh()->probed_matrix() == (Matrix{{0., 0.125, 0.25}, {0.625, 0.5, 0.375}, {0.75, 0.875, 1.0}})); KC_CHECK_EQ(bm->status().profile_name, std::string("default")); KC_CHECK_EQ(ms_k(f, k0)[0], std::string("// Mesh Bed Leveling Complete"));
}
KC_TEST(p4msh_finalize_zero_ref_probe_mode_pops_last) {   // :685-692: zero_reference_position outside the mesh adds a tenth point whose z (3.125) becomes the z_offset
  MsRig r(ms_cfg(kBody3 + "zero_reference_position: 10, 10\n")); auto bm = r.bed_mesh(); bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(10, 2.0)); CHECK(bm->get_mesh()->probed_matrix()[0] == (std::vector<double>{-1.125, -1.0, -0.875}));
}
KC_TEST(p4msh_finalize_zero_ref_in_mesh_direct_twice) {   // :1455-1464, 815-819, F4 0.6: with mesh_pps 0,0 (direct) and the reference on the node (60, 60) the offset 0.5 is subtracted twice
  MsRig r(ms_cfg(kBody3 + "mesh_pps: 0, 0\nzero_reference_position: 60, 60\n")); auto bm = r.bed_mesh(); bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(9, 1.25));
  CHECK(bm->get_mesh()->probed_matrix() == (Matrix{{-1.0, -0.875, -0.75}, {-0.375, -0.5, -0.625}, {-0.25, -0.125, 0.0}}));
}
KC_TEST(p4msh_finalize_faulty_region_substitutes) {   // :706-733: the region 50..70 around (60, 60) probes four substitutes whose z average (1.9375 - 1.25) replaces the point
  MsRig r(ms_cfg(kBody3 + "faulty_region_1_min: 50, 50\nfaulty_region_1_max: 70, 70\n")); auto bm = r.bed_mesh(); KC_CHECK_EQ(bm->std_path_len(), (size_t)12); bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(12, 1.25));
  CHECK(bm->get_mesh()->probed_matrix() == (Matrix{{0., 0.125, 0.25}, {1.0, 0.6875, 0.375}, {1.125, 1.25, 1.375}}));
}
KC_TEST(p4msh_finalize_round_bed_padding) {   // :782-806: radius 40, 3 points: five probes in rows of 1, 3, 1; each short row is padded with its end values
  MsRig r(ms_cfg("mesh_radius: 40\nround_probe_count: 3\nhorizontal_move_z: 5\nspeed: 200\n")); auto bm = r.bed_mesh(); KC_CHECK_EQ(bm->std_path_len(), (size_t)5); bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(5, 1.25));
  CHECK(bm->get_mesh()->probed_matrix() == (Matrix{{0., 0., 0.}, {0.375, 0.25, 0.125}, {0.5, 0.5, 0.5}}));
}
KC_TEST(p4msh_finalize_errors_and_pause_total) {   // :738-743 the size text; lagrange 3x3 pps 2 totals 3 + 17 + 10 + 26 = 56 yields (F4 3.10, measured 56)
  MsRig r(ms_cfg(kBody3)); auto bm = r.bed_mesh(); MsYields y; bm->set_yield_hook(y.fn()); KC_CHECK_EQ(ms_what_of([&] { bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(8, 1.25)); }), std::string("bed_mesh: invalid position list size, generated count: 9, probed count: 8"));
  y.n = 0; bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(9, 1.25)); KC_CHECK_EQ(y.n, 56);
}
```
- [ ] **Step 2: See them fail.** `UT 18 p4msh_finalize_` fails with `BedMeshCalibrate.probe_finalize: plan 3`.
- [ ] **Step 3: Implement** `probe_finalize` line for line (a `BedMeshError` of `build_mesh` becomes `ph::kc::CommandError`).
- [ ] **Step 4: See them pass.** `UT 18 p4msh_finalize_` ends `6 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.18 probe_finalize".

### Task B.19: `SKEW_PROFILE SAVE` and `REMOVE` (needs HO-A)
**Files:**
- Modify: `host/src/kc/motion/skew.cpp`, `host/test/kc/p4/test_msh_skew.cpp`
**Interfaces:**
- Consumes: HO-A (`ConfigFileObject::set`, `remove_section`); `K/extras/skew_correction.py:126-158`.
- Produces: the `SAVE` branch (`configfile.set(name_ + " " + profile, "xy_skew" | "xz_skew" | "yz_skew", PyVal::real(factor))`, stored in `skew_profiles_`, the 3-line text through `gcmd.respond_info`) and the `REMOVE` branch (`remove_section("skew_correction " + name)`, erase, the 3-line text, or `"skew_correction: No profile named [<name>] to remove"`); 2 tests.
- [ ] **Step 1: Write the failing tests** (config as B.13, p2 = the exact binary factors):
```cpp
KC_TEST(p4msh_skew_profile_save_pending_and_text) {   // :129-146: str(float) of the three factors; the profile joins the local storage
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsSkewProfiles)); auto &f = r.f; auto sk = r.skew(); ms_run(f, "SKEW_PROFILE LOAD=p2"); auto o = ms_run(f, "SKEW_PROFILE SAVE=p3");
  KC_CHECK_EQ(o.out, (std::vector<std::string>{"// Skew Correction state has been saved to profile [p3]\n// for the current session.  The SAVE_CONFIG command will\n// update the printer config file and restart the printer."}));
  StatusVal cs = f.cf->get_status(0.); const StatusVal& p = *cs.find("save_config_pending_items")->find("skew_correction p3"); KC_CHECK_EQ(p.find("xy_skew")->as_str(), std::string("0.0625")); KC_CHECK_EQ(p.find("xz_skew")->as_str(), std::string("0.03125")); KC_CHECK_EQ(p.find("yz_skew")->as_str(), std::string("0.015625")); CHECK(sk->skew_profiles().count("p3") == 1);
}
KC_TEST(p4msh_skew_profile_remove_texts) {   // :147-158: a section set this session becomes null; an unknown name has its own text
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsSkewProfiles)); auto &f = r.f; auto sk = r.skew(); ms_run(f, "SKEW_PROFILE LOAD=p2"); ms_run(f, "SKEW_PROFILE SAVE=p3");
  KC_CHECK_EQ(ms_run(f, "SKEW_PROFILE REMOVE=p3").out, (std::vector<std::string>{"// Profile [p3] removed from storage for this session.\n// The SAVE_CONFIG command will update the printer\n// configuration and restart the printer"}));
  CHECK(f.cf->get_status(0.).find("save_config_pending_items")->find("skew_correction p3")->kind() == StatusVal::Kind::None); CHECK(sk->skew_profiles().count("p3") == 0); KC_CHECK_EQ(ms_run(f, "SKEW_PROFILE REMOVE=nosuch").out, (std::vector<std::string>{"// skew_correction: No profile named [nosuch] to remove"}));
}
```
- [ ] **Step 2: See them fail.** `UT 19 p4msh_skew_profile_` fails with `PrinterSkew.cmd_SKEW_PROFILE: SAVE: plan 3`.
- [ ] **Step 3: Implement** both branches.
- [ ] **Step 4: See them pass.** `UT 19 p4msh_skew_` ends `6 passed, 0 failed, 0 skipped`.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.19 skew profile save and remove".

### Task B.20: `calc_skew_factor`, planes, `GET_CURRENT_SKEW`, `CALC_MEASURED_SKEW` (needs HO-N)
**Files:**
- Modify: `host/src/kc/motion/skew.cpp`, `host/test/kc/p4/test_msh_skew.cpp`
**Interfaces:**
- Consumes: HO-N (`py_tan`, `py_acos`, `py_degrees`, contract 4.15); `K/extras/skew_correction.py:14-17, 78-115`; the library's `get_float` with `above=0.`.
- Produces: `calc_skew_factor` (`side = py_sqrt(2*ac*ac + 2*bd*bd - 4*ad*ad) / 2.`, then `py_tan(kPyPi / 2 - py_acos(py_div(ac*ac - side*side - ad*ad, 2*side*ad)))`; a zero divisor is `ZeroDivisionError` and a negative radicand `ValueError("math domain error")`, both plain exceptions), the `SET_SKEW` plane factors, `GET_CURRENT_SKEW` (`"Current Printer Skew:"` then `"\n<plane> Skew: %.6f radians, %.2f degrees"` per plane, degrees by `py_degrees`), `CALC_MEASURED_SKEW` (`AC`, `BD`, `AD` required, `above=0.`; `"Calculated Skew: %.6f radians, %.2f degrees"`); 4 tests.
- Fallback mode (contract Changes 55 and 72: the Q1 answer recorded before T0.8 is `no` or `none`, so `num` delivers `py_isclose`, `py_degrees`, `py_radians` only and `py_tan`, `py_acos` stay the T0.7 `std::logic_error` stubs): the four bodies are still written against `py_tan` and `py_acos`, but the four tests of this task need the trig and cannot pass; the controller moves them to plan 4 with the `SET_SKEW`, `GET_CURRENT_SKEW` and `CALC_MEASURED_SKEW` lines of `p12` (they are removed from `test_msh_skew.cpp`, B.20's step 4 and B.22's counts drop by four, 78 to 74) and records that in the contract. Skew through `SKEW_PROFILE LOAD=` (B.13, B.19) needs no trig and stays.
- [ ] **Step 1: Write the failing tests**:
```cpp
KC_TEST(p4msh_skew_calc_factor_vectors) {   // RES/unit:unit_skew_factor (real module); the two error classes are plain exceptions
  KC_CHECK_BITS_EQ(calc_skew_factor(141.5, 141.2, 100.0), 0.0021223946974441455); KC_CHECK_BITS_EQ(calc_skew_factor(100.2, 99.9, 70.9), 0.002998535926819172); KC_CHECK_BITS_EQ(calc_skew_factor(141.421356, 141.421356, 100.0), 0.0);
  KC_CHECK_BITS_EQ(calc_skew_factor(283.0, 282.0, 200.0), 0.003539844502772926); KC_CHECK_BITS_EQ(calc_skew_factor(150.0, 140.0, 100.0), 0.06913409073967144);
  KC_CHECK_EQ(ms_what_of([&] { calc_skew_factor(1., 1., 10.); }), std::string("math domain error")); KC_CHECK_EQ(ms_what_of([&] { calc_skew_factor(1., 1., 1.); }), std::string("float division by zero"));
}
KC_TEST(p4msh_skew_set_skew_planes_and_report) {   // :78-115: SET_SKEW XY=... sets one factor and does NOT reset the position; the report prints six decimals and two for degrees
  MsRig r(ms_cfg()); auto &c = r.c; auto sk = r.skew(); ms_run(r.f, "SET_SKEW XY=141.5,141.2,100"); KC_CHECK_BITS_EQ(sk->xy_factor(), 0.0021223946974441455); KC_CHECK_EQ(c.gm->resets, 0);
  KC_CHECK_EQ(ms_run(r.f, "GET_CURRENT_SKEW").out, (std::vector<std::string>{"// Current Printer Skew:\n// XY Skew: 0.002122 radians, 0.12 degrees\n// XZ Skew: 0.000000 radians, 0.00 degrees\n// YZ Skew: 0.000000 radians, 0.00 degrees"}));
}
KC_TEST(p4msh_skew_calc_measured_skew_text) {   // :88-95
  MsRig r(ms_cfg()); auto sk = r.skew(); KC_CHECK_EQ(ms_run(r.f, "CALC_MEASURED_SKEW AC=141.5 BD=141.2 AD=100").out, (std::vector<std::string>{"// Calculated Skew: 0.002122 radians, 0.12 degrees"}));
  CHECK(ms_run(r.f, "CALC_MEASURED_SKEW AC=0 BD=1 AD=1").error.rfind("Error on 'CALC_MEASURED_SKEW AC=0 BD=1 AD=1': AC must be above", 0) == 0);
}
KC_TEST(p4msh_skew_move_with_set_skew_factor) {   // RES/base:skew end to end through the trig: the same two toolhead positions as B.13
  MsRig r(ms_cfg()); auto &c = r.c; auto sk = r.skew(); ms_run(r.f, "SET_SKEW XY=141.5,141.2,100"); sk->move({100., 100., 0.3, 0.}, 50.); sk->move({150., 120., 5., 0.}, 50.);
  CHECK(ms_bits_eq(c.th->moves[0].first, {99.78776053025558, 100.0, 0.3, 0.0})); CHECK(ms_bits_eq(c.th->moves[1].first, {149.7453126363067, 120.0, 5.0, 0.0}));
}
```
- [ ] **Step 2: See them fail.** `UT 20 p4msh_skew_calc_` fails with `calc_skew_factor: plan 3`.
- [ ] **Step 3: Implement** the four bodies (the texts of the domain and zero-division errors are the pynum layer's; the test pins them).
- [ ] **Step 4: See them pass.** `UT 20 p4msh_skew_` ends `10 passed, 0 failed, 0 skipped`; `UP 20 motion_skew_` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.20 skew trig commands".

### Task B.21: `named_offsets` transform and the motor-off handler (needs HO-N)
**Files:**
- Create: `host/src/kc/misc/named_offsets_impl.h`, `host/test/kc/p4/test_msh_offsets.cpp`
- Modify: `host/src/kc/misc/named_offsets.cpp`, `host/test/kc/p3/test_misc_offsets.cpp` (lines 142, 146 and 203)
**Interfaces:**
- Consumes: HO-N (`py_isclose`); RatOS `named_offsets.py:41-72, 253-289, 292-361, 366-380` (path and lines only: no RatOS macro text); contract 3.8 (retires `named_offsets.cpp:28, 48`), 4.15.
- Produces: the class `NamedOffsetManager` moves out of the anonymous namespace into the private header `named_offsets_impl.h` (a test must reach its members; reported to the controller as a contract edit), plan 2 members unchanged, with these public additions: `void bind(std::shared_ptr<GCodeMove> gm)` (the last two lines of `handle_connect`), `set_offset(const std::string& name, const std::array<double, 4>& offset, bool move = false)` (the effect of `set()`, `:292-322`, zero offset pops the entry), `reset(name, move = false)`, `reset_on_event(event, move = false)`, `StatusVal get_status(double) override` (`{name: Coord for the five names in class order, combined_offset: Coord}` through `StatusVal::coord`), `virtual void debug_echo(const std::string& prefix, const std::string& msg)` (default `throw NotPortedError("NamedOffsetManager._debug_echo", 4)`: the Python runs a macro script), `offset_changed(move, speed)` (`:253-289`: the left-to-right sum over `offsets` in insertion order, clamped to `ZERO_OFFSET` when `py_isclose(v, 0.0, 1e-09, 1e-09)` holds for all four, the status rebuilt, an exact-zero `offset_delta` returns before `reset_last_position()`; `move == true` is `NotPortedError("NamedOffsetManager._offset_changed: MOVE", 4)` because `GCodeMove::last_position` and `move_with_transform` are not in `units/gcode_move.h`), `move` (`pos[i] += combined[i]`, then `next->move`), the `stepper_enable:motor_off` handler (`reset_on_event("motor_off")`); names and reset events as the class constants of `:41-72` (`toolhead_alignment`, `idex_mode`, `true_zero_correction` reset on `motor_off`, `hotend_thermal_expansion` on `motor_off` and `end_print`, `user_probe_z_offset` on none); `CommandError("Offset name '<name>' is not recognized.")` and `CommandError("Event '<event>' is not recognized.")`; the three commands and the takeovers stay plan 4 shells; 4 tests.
- [ ] **Step 1: Write the failing tests** (`struct MsOffsets : NamedOffsetManager` in the test file overrides `debug_echo` to count in `echoes`; it is built over `Config cfg = f.root.getsection("named_offsets")` from `ms_cfg(kMsBedMeshDefault, "[named_offsets]\n")`, then `bind(c.gm)`; the opening of each test is `MsRig r(ms_cfg(kMsBedMeshDefault, "[named_offsets]\n")); auto &f = r.f, &c = r.c; Config cfg = f.root.getsection("named_offsets"); MsOffsets off(*f.printer, cfg); off.bind(c.gm);`):
```cpp
KC_TEST(p4msh_offsets_move_and_get_position_keep_zero_signs) {   // :347-361, F4 11: move does pos[i] += 0.0 (-0.0 becomes +0.0), get_position does pos[i] -= 0.0 (-0.0 stays)
  off.move({-0.0, 1., 2., 3.}, 9.); KC_CHECK_BITS_EQ(c.th->moves[0].first[0], 0.0); c.th->pos = {-0.0, 0., 0., 0.}; KC_CHECK_BITS_EQ(off.get_position()[0], -0.0);
  off.set_offset("toolhead_alignment", {0.5, -0.25, 0., 0.}); off.move({1., 2., 3., 4.}, 9.); CHECK(ms_bits_eq(c.th->moves[1].first, {1.5, 1.75, 3., 4.})); c.th->pos = {0., 0., 0., 0.}; CHECK(ms_bits_eq(off.get_position(), {-0.5, 0.25, 0., 0.}));
}
KC_TEST(p4msh_offsets_changed_sum_and_clamp) {   // :253-289, 380: 0.1 + 0.2 - 0.3 = 5.55e-17 is clamped to exact zero; the status is rebuilt on every change
  off.set_offset("toolhead_alignment", {0.1, 0., 0., 0.}); off.set_offset("idex_mode", {0.2, 0., 0., 0.}); KC_CHECK_BITS_EQ(off.get_status(0.).find("combined_offset")->items()[0].as_real(), 0.1 + 0.2);
  off.set_offset("true_zero_correction", {-0.3, 0., 0., 0.}); StatusVal st = off.get_status(0.); KC_CHECK_BITS_EQ(st.find("combined_offset")->items()[0].as_real(), 0.0); CHECK(st.find("combined_offset")->is_coord()); KC_CHECK_EQ(st.entries().size(), (size_t)6); KC_CHECK_EQ(st.entries()[0].first, std::string("toolhead_alignment"));
}
KC_TEST(p4msh_offsets_motor_off_resets_by_event) {   // :125-126, 324-342: motor_off removes the entries that list it (the alignment), keeps user_probe_z_offset, resets the position once, echoes once per removed entry
  off.set_offset("toolhead_alignment", {1., 0., 0., 0.}); off.set_offset("user_probe_z_offset", {0., 0., 0.5, 0.}); const int r0 = c.gm->resets, e0 = off.echoes; f.printer->send_event("stepper_enable:motor_off", EventArgs{});
  KC_CHECK_EQ(off.echoes, e0 + 1); KC_CHECK_EQ(c.gm->resets, r0 + 1); KC_CHECK_BITS_EQ(off.get_status(0.).find("combined_offset")->items()[2].as_real(), 0.5); f.printer->send_event("stepper_enable:motor_off", EventArgs{}); KC_CHECK_EQ(c.gm->resets, r0 + 1);
}
KC_TEST(p4msh_offsets_errors_and_plan4_shells) {   // :292-310 texts; an unchanged offset resets nothing; MOVE and the macro echo are plan 4
  KC_CHECK_EQ(ms_what_of([&] { off.set_offset("nosuch", {1., 0., 0., 0.}); }), std::string("Offset name 'nosuch' is not recognized.")); KC_CHECK_EQ(ms_what_of([&] { off.reset_on_event("nosuch"); }), std::string("Event 'nosuch' is not recognized."));
  off.set_offset("idex_mode", {1., 0., 0., 0.}); const int r0 = c.gm->resets; off.set_offset("idex_mode", {1., 0., 0., 0.}); KC_CHECK_EQ(c.gm->resets, r0);
  KC_CHECK_EQ(ms_what_of([&] { off.set_offset("idex_mode", {2., 0., 0., 0.}, true); }), std::string("NamedOffsetManager._offset_changed: MOVE: plan 4"));
  MsRig q(ms_cfg(kMsBedMeshDefault, "[named_offsets]\n")); Config cq = q.f.root.getsection("named_offsets"); NamedOffsetManager plain(*q.f.printer, cq); plain.bind(q.c.gm);   // a second manager in `r` would register the commands twice
  KC_CHECK_EQ(ms_what_of([&] { plain.set_offset("idex_mode", {1., 0., 0., 0.}); }), std::string("NamedOffsetManager._debug_echo: plan 4"));
}
```
- [ ] **Step 2: See them fail.** `UT 21 p4msh_offsets_` stops with a missing `named_offsets_impl.h`.
- [ ] **Step 3: Implement** the header (the class moved verbatim, then the additions) and the bodies in `named_offsets.cpp`; `make_named_offsets` and the three command registrations stay. In `test_misc_offsets.cpp` change the two asserts and the comment above the first: line 142 (`// the motor-off body is a shell for plan 3`) becomes `// the motor-off handler resets by event (no entry: nothing happens)`, line 146 becomes a `stepper_enable:motor_off` send that throws nothing (`what` stays `"no error"`), line 203 a `move` that forwards to the previous transform (no exception); `command grep -n "plan 3" host/test/kc/p3/test_misc_offsets.cpp` (no colon: it also sees the comment) prints nothing.
- [ ] **Step 4: See them pass.** `UT 21 p4msh_offsets_` ends `4 passed, 0 failed, 0 skipped`; `UP 21 misc_offsets_` passes.
- [ ] **Step 5: Commit**, subject "kc: plan 3 B.21 named_offsets transform".

### Task B.22: Integration, branch gate, merge readiness and the as-built note (needs HO-A, HO-M, HO-B, HO-C, HO-N)
**Files:**
- Create: `docs/dev/kc-as-built-p4-msh.md`
**Interfaces:**
- Consumes: B.1 to B.21 committed; the five hand-offs in the history, each present (the form of `kc_hand_off_present`, contract 8.4: `for h in A M B C N; do n=$(git log --format=%s | command grep -cxF "kc: hand-off HO-$h"); echo "HO-$h $n"; done` prints five lines `HO-A <n>` to `HO-N <n>`, each with n at least 1); contract 2.1 (last paragraph), 8.3, 8.4 (G7 stages), 3.8, 10.2.
- Produces: the verdicts below and the note: public additions to the four `_impl.h` headers, `msh_testenv.h`, the seams (`set_yield_hook`, `NamedOffsetManager::debug_echo`, `bind`), measured numbers, deviations.
- [ ] **Step 1: Tree checks.** `git status --short` prints nothing; the hand-off loop of the Consumes line prints its five lines, each n at least 1; `command grep -h "KC_TEST(p4msh_" host/test/kc/p4/test_msh_*.cpp | wc -l` prints `78`; `command grep -nE "(motion_shell_(handler|event|timer)|shell_(handler|event)|NotPortedError)\(.*, 3\)" host/src/kc/motion/bed_mesh.cpp host/src/kc/motion/zmesh.cpp host/src/kc/motion/splitter.cpp host/src/kc/motion/profile.cpp host/src/kc/motion/skew.cpp host/src/kc/motion/exclude_object.cpp host/src/kc/misc/named_offsets.cpp host/src/kc/motion/py_json.cpp host/src/kc/motion/bed_mesh_impl.h host/src/kc/motion/skew_impl.h host/src/kc/motion/exclude_object_impl.h host/src/kc/misc/named_offsets_impl.h` prints nothing (every plan 3 shell of the track is retired, a stub that B.4, B.13 or B.14 put in a header included; the stays are numbered 4: the rapid scan, `_debug_echo`, `MOVE`, the three commands and the takeovers); `command grep -n "plan 3" host/test/kc/p3/test_motion_bedmesh.cpp host/test/kc/p3/test_motion_skew.cpp host/test/kc/p3/test_misc_offsets.cpp` (no colon: comments count too) prints nothing (contract 3.8 counts 5 lines there: `test_motion_bedmesh.cpp:327` (B.8), `test_motion_skew.cpp:181` (B.13) and `test_misc_offsets.cpp:142, 146, 203` (B.21)); `command grep -c "dynamic_cast\|dynamic_pointer_cast" host/src/kc/motion/bed_mesh.cpp` prints `1` and the same grep over the other files of the track prints no code line; `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (`.
- [ ] **Step 2: Units.** `UT 22 p4msh_` ends `78 passed, 0 failed, 0 skipped`; `JW JT --name s2-p4-msh-list --target kc_p4_tests --run './kc_p4_tests --list | grep -c ^p4msh_'` prints `78` (B.1 3, B.2 2, B.3 1, B.4 3, B.5 4, B.6 2, B.7 4, B.8 6, B.9 2, B.10 4, B.11 5, B.12 3, B.13 4, B.14 6, B.15 5, B.16 3, B.17 5, B.18 6, B.19 2, B.20 4, B.21 4); `JW JT --name s2-p4-msh-all --target kc_t0_tests --target kc_p2_tests --target kc_p3_tests --target kc_p4_tests --run 'for e in kc_t0_tests kc_p2_tests kc_p3_tests kc_p4_tests; do echo "== $e"; ./$e | tail -n 1; done'` and, because the two W1 replay tests of `kc_p1_tests` read `host/test/kc/ref/w1/m.jsonl` through the `/shared` link and fail as "missing input" on `jogewindows`, `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000 JT --name s2-p4-msh-all-p1 --target kc_p1_tests --run './kc_p1_tests | tail -n 1'` print `0 failed, 0 skipped` for each executable and the plan 2 counts of `docs/dev/kc-as-built-p4-base.md`.
- [ ] **Step 3: Sanitizers.** `JW JT --name s2-p4-msh-san --target kc_p4_tests --run 'cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo "asan-init kc_p4_tests $(nm kc_p4_tests | grep -c __asan_init)" && ./kc_p4_tests p4msh_ 2>&1 | tail -n 3'`: `asan-init kc_p4_tests` above 0, last line `78 passed, 0 failed, 0 skipped`, no `AddressSanitizer` or `runtime error:` line (the copied matrices, the aliased `direct` storage and the lambdas that capture `this` are the point).
- [ ] **Step 4: Branch gates (the gate-D scripts arrive through the controller's sync of `stage2-core` into `s4-msh`: contract 2.2, overview row 11).** First the regressions of the earlier milestones through this track's constructor edits (`BedMesh`, `BedMeshCalibrate`, `ProfileManager` changed signature): `KG G4 --only 4,5,6,11` prints no `[FAIL` and every stage ends `[ok]` (the config phase of the 74 ids is byte-identical), and `KG G5 --branch` and `KG G6 --branch` end `GATE G5: PASS (partial: ...)` and `GATE G6: PASS (partial: ...)`. Then `KG G7 --branch` on the clean committed tree (HO-C is in the history, so `run`, `compare`, `fuzz`, `sanitizers` are full; if `host/tools/kc_gate/g7.sh` still holds the T0.12 stub every stage prints `partial (needs the gate track) [ok]`: report that to the controller, run Steps 1 to 3 and rerun this step after the gate-D merge, and say so in the note): `inputs`, `build`, `pi`, `paths`, `old` end `[ok]`; stage 3 prints `g7 unit p4msh: 78 passed, 0 failed, 0 skipped [ok]` and the `p4t0` line, the other groups print `needs <token>` on a branch whatever the history holds (8.4); `run` prints `g7 run p01: end=eof_restart lines=<n> s=<n> t=<n> [ok]` through `p12`; `compare` prints `g7 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]`, `g7 compare p01 [ok]` through `p12`, `g7 compare: 12 of 12 scenarios equal [ok]` and the K summary `[info]`; `fuzz` prints `g7 fuzz reference: 1000 programs, 1000 homes, 0 failed [ok]`, `g7 fuzz determinism: 20 programs rerun, equal on m t s [ok]`, `g7 fuzz run: 1000 programs [ok]`, `g7 fuzz compare: 1000 of 1000 programs equal [ok]`; `sanitizers` prints `g7 san run p03 [ok]` and `g7 san run p09 [ok]`; the last line is `GATE G7: PASS (partial: ...)` (partial because the other tracks' unit groups are not run here). A `[FAIL` names the first failing id (a T diagnosis is followed by the `gline:` line of PH9): reproduce a scenario alone with `KC_IDS=<id> KG G7 --branch --only 5,6` (stages 5 `run` and 6 `compare`, which `KC_IDS` restricts; stage 7 `fuzz` is not started), and a fuzz program with `KG G7 --branch --only 7` or by hand with two cluster jobs (the reference program: `bash host/tools/kc_ref/kc_noble.sh --name s2-p4-msh-meas-fz<i> --cpus 2 --time 10 -- 'sh host/tools/kc_ref/kc_fuzz_ref.sh surf <i> <i> $KC_WORK/out/fz'`; the kc side: `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000 host/tools/jogelab-test.sh --name s2-p4-msh-meas-fzrun --target kc_run --run "./kc_run --mode run <that program>"`; neither runs on the laptop), turn the first divergence into a `p4msh_` regression test with the reference's numbers (one more named test per defect: the counts of Step 2 and of the note move together), fix it in this track's files and rerun; a divergence whose cause is another track's code (the toolhead flush chain, `ProbePointsHelper`, `ConfigFileObject`) is reported to the controller as a cross-track need, never patched here. `p09` is the first compare of `cfg` (D28): a differing hash means first the `points` text of `save_profile` (this track), then `ConfigFileObject::set` (wrt).
- [ ] **Step 5: Write `docs/dev/kc-as-built-p4-msh.md`** with headings `## Frozen interfaces`, `## Measured numbers`, `## Deviations from the contract`, `## Open items`. Frozen interfaces: the public members added to the four `_impl.h` headers (`ZMesh`, `MoveSplitter`, `BedMesh::set_mesh`, `get_z_factor`, `update_status`, `get_mesh`, `yield`, `set_yield_hook`, `BedMeshCalibrate::update_config`, `probe_finalize`, `set_adaptive_mesh`, `print_generated_points`, the `ProfileManager` members, the `PrinterSkew` members, `calc_skew_factor`, the `ExcludeObject` transform, `NamedOffsetManager` with `bind` and `debug_echo`), `py_json.h`, the helpers of `msh_testenv.h`, the 78 test names by file. Measured numbers: tests per file, the stage times of Step 4, the number of defects the G7 loop found and where each was fixed, the `NotPortedError` sites that remain by plan. Deviations (one line each, numbered MS-D1...): the rapid scan stays `NotPortedError(..., 4)` because D34 defers `atan`, `sin`, `cos` (contract 6.4 says "ported, unit-tested" for it: that applies to `ADAPTIVE` only); `named_offsets_impl.h` is a file outside 3.5; `NamedOffsetManager::_offset_changed(move = true)` and `_debug_echo` are plan 4 shells (plan 3 has no `last_position`, `move_with_transform` or macro runtime to call); `msh_testenv.h` is outside 3.5 (as `mva_testenv.h`); `BedMesh::set_yield_hook` and `ZMesh::Yield` are test seams of a private header; the profile name is an optional internally; `probe_finalize` is bound to the helper at the first `start_probe`, not at construction. Open items: `p09`'s `cfg` hash is the only observation of `ConfigFileObject::set` for a multi-line value; the `adaptive-%X` name is not reproducible and not compared; `dump_mesh` and `dump_calibration` are plan 4; the E rows of the 107 pauses per calibration are not compared before G10. The note names no person, no LAN address and no Wi-Fi name: `command grep -n -i -E "jose[p]h|@|[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+|wi-?fi" docs/dev/kc-as-built-p4-msh.md` prints nothing.
- [ ] **Step 6: Commit, then rerun only the `paths` stage.** Commit the note (`git add docs/dev/kc-as-built-p4-msh.md`), subject "kc: plan 3 B.22 as-built note and merge readiness"; `KG G7 --branch --only 9` prints the `paths` lines `[ok]`, no `[FAIL`, and ends `gate: stages 9 done (partial run, no verdict)` (G7 has the stages inputs 1, build 2, unit 3, pi 4, run 5, compare 6, fuzz 7, sanitizers 8, paths 9, old 10). **After this task is reviewed and committed the controller can merge `s4-msh`; milestone D is its verdict on the merged tree.**
