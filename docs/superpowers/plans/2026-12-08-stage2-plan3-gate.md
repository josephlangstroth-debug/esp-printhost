# Stage 2 Plan 3, gate track (G5, G6, G7: library, stages, fuzz, pins)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build gates G5, G6 and G7: the shared library, the stage functions, the fuzz stages and the literal pins, each written against the canary and canned job output.

**Architecture:** One parametrised library (`gx_set 5|6|7`) serves three gates; the gate A, B, C and D sets are written in the order of the hand-offs so that no script waits for a core.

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

## Track gate (g5.sh, g6.sh, g7.sh, the shared judge library g5_lib.sh, the helper scripts g5_*.sh, the G5-G7 fixtures of test_gate.sh)

Branch `s4-gate`, worktree `/home/joseph/klipper-esp32-full/wt-s4-gate` (contract 2.1), forked at HO-0 (the gate tables, the stubs `g5.sh` to `g7.sh`, `kc_hand_off_present` and the 83/9 pins are in place, T0.12). Delivers gates G5, G6 and G7 as stage code plus one fixture per FAIL row of contract 8.2 to 8.4; it retires no plan 2 shell and builds no section 7 unit, and no `g6_*.sh` or `g7_*.sh` helper exists (the `g5_` helpers take the gate through their arguments). It adds one file beyond contract 3.5's list, `host/tools/kc_gate/g5_lib.sh` (matches the row's `g5_*.sh`): the judges and job helpers that G5, G6 and G7 share, parametrised by `gx_set <5|6|7>`; each `gN.sh` holds only its table (`gN_tab`), its stage wrappers and what is specific to the gate.
A-set (gate A, merged at milestone A before HO-A): the G5 stages `inputs build unit pi ckpt paths old` (G.1-G.5; **after G.5 the controller can merge the A-set**). Later merges: gate B (G.6-G.11, G5 `run compare fuzz sanitizers`) before HO-B, gate C (G.12-G.13, `g6.sh`) before HO-C, gate D (G.14, G.15 and Steps 1-4 of G.16, `g7.sh`) before HO-D; G.16 Step 5 runs after HO-D and its commit is merged by M.2 Step 1; the merges are the controller's (contract 2.2).
Hand-offs: none is needed to write a stage (canary and canned job output, as `g4.sh`); live runs wait: `inputs build pi` and the canary only for HO-0 (already in), `ckpt` for HO-A, G5 `run compare fuzz sanitizers` and G6 `run compare sanitizers` for HO-B, G7 `run compare fuzz sanitizers` for HO-C (contract 8.4); `s4-gate` never holds `hom`'s or `msh`'s code, so the live G6 and G7 run stages are never run on it (G.13 Step 2, G.15 Step 2: their full-run lines come from `s4-hom`, `s4-msh` and the merged tree). The track hands nothing to another track.
Gate that closes it: G.16 runs `test_gate.sh`, the guard, and `kc_gate.sh G5|G6|G7 --track p4 --branch`, writes `docs/dev/kc-as-built-p4-gate.md`, and after HO-D drives `kc_gate.sh G7 --track m` on the merged tree (the controller's verdict).

Track conventions (every task). Cluster jobs only (the owner: "always use the cluster for this kind of work"): the laptop edits, drives jobs and runs `git`, `ssh`, `rsync`, `bash` self-tests that compile nothing (`bash host/tools/kc_gate/test_gate.sh`, `bash -n`, `sh -n`) and text filters (`sed`, `awk`, `sort`, `comm`, `wc`, `cmp`, `sha256sum`; write `command grep`, plain `grep` only inside script texts and run strings); never python (not even `python3 --version`), cmake, ninja, a compiler or a test executable. Run from `/home/joseph/klipper-esp32-full/wt-s4-gate`. Shorthands, written out literally: `KG <args>` = `GATE_PREFIX=s2-p4-gate- bash host/tools/kc_gate.sh <args>`; `JT` = `host/tools/jogelab-test.sh`; `KN` = `host/tools/kc_ref/kc_noble.sh`; `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000`; `JV` = `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000`. Where each job runs is contract 2.4; the gate's own job names are `${GP}g5-<what>` (`g6`, `g7` alike) with `GP` = `s2-p4-gate-` (the stage code adds the gate tag), a job a task runs by hand is `s2-p4-gate-<what>` and a measurement that is no gate stage `s2-p4-gate-meas-<what>`. The track writes no C++ test: its tests are fixtures in `test_gate.sh` (pure bash over canned job output), and a fixture step passes when `bash host/tools/kc_gate/test_gate.sh` ends `gate tests: ok (<n> checks)` with n = the previous n plus the number of checks the step names (every fixture line is one `pass()`); a red run ends `gate tests: FAIL: gx <what>: got '<text>'`. A C++ run on the cluster (G.5 onward, through the gate) passes when the registry's last line is `<n> passed, 0 failed, 0 skipped`, n > 0 and equal to the names listed, with `kc_p4_tests` (exit 77 is a failure); a Python unittest run, where a step needs one, passes when its last line is exactly `OK` (any skipped is a failure). Helper scripts run only inside jobs, are POSIX `sh`, print only the labelled lines their task names and always end `exit 0` (failures are in the lines); every parse of those lines is a pure `gx_*` function that the fixtures feed with canned text. A run string passed to `kc_jt` or `kc_noble.sh` holds no single quote (inner quotes are double; a helper script file may use them); on the laptop the string is built so that the node expands `\$HOSTSRC`, `\$?`, `\$(...)` and `\${t}` (escape each). Judges print table lines only, never call a job, and count DISTINCT ids (the parked `g4_judge_*` minor of the deferred list: a repeated line never raises a count). The `kc_cmp` lines a judge reads are split on whitespace, never on a column. Contract rules 4, 6 and 7 hold for every committed text. Commits: `git commit -m "kc: plan 3 G.<n> <title>" -m "<the session's Co-Authored-By trailer>"`, local only, never pushed, each preceded by `bash host/tools/kc_check_paths.sh` (last line starts `kc_check_paths: ok`).

Fixture helpers (written in G.1, used by every later task; this track has no C++ test token, contract 2.1). `gxt <cmd...>` runs its command in a subshell that does `set -uo pipefail; mkdir -p "$T/gxlog"; LOG=$T/gxlog GP=zz- DRY=${GXD:-0} BRANCH=${GXB:-0}`, sources `lib.sh`, `g5_lib.sh`, `g5.sh` and (when they exist) `g6.sh`, `g7.sh`, then runs `gx_set ${GXG:-5}`, `KC_CORPUS_N=${GXN:-$KC_CORPUS_N}`, `GX_PROGRAMS=${GXP:-$GX_PROGRAMS}` and `eval "${GXE:-}"` (a test may override any table variable that way); `gxw <what> <wanted output> <cmd...>` runs `gxt` and dies `gx <what>: got '<out>'` unless the output equals the wanted text, then `pass`; `gxb <branch> <cmd...>` is `gxt` with `GXB=1`, `gx_branch_name() { echo <branch>; }` and `kc_hand_off_present() { case " ${GXHO:-} " in *" $1 "*) return 0 ;; esac; return 1; }` defined after the sourcing; `gxv <NAME>` prints `${!NAME}`; `gxdiff` prints the ids of `$GX_IDS` whose `gx_sobj` differs from `$GX_SOBJ`, space separated. Canned files are built with `printf` into `$T/gx*`.

### Task G.1: The shared library: job helpers, gate tables, branch table, hand-off and KC_IDS rules (A-set)

**Files:**
- Create: `host/tools/kc_gate/g5_lib.sh`
- Modify: `host/tools/kc_gate/g5.sh` (header comment, `. host/tools/kc_gate/g5_lib.sh`, `g5_tab`; the stage stubs of T0.12 stay), `host/tools/kc_gate/test_gate.sh` (append the fixture helpers and the checks below before its final `gate tests: ok` line)

**Interfaces:**
- Consumes: contract 8.1 (table), 8.4 (the branch table, the `KC_IDS` knob, the FAIL text), 2.1 (track names), 2.4; `lib.sh`: `kc_hand_off_present`, `kc_partial`, `kc_jt`, `kc_noble`, `KC_CORPUS_N`; the pattern of `g4.sh:52-110` (job helpers, copied and renamed `g4` -> `gx`).
- Produces: `GX_CL=/shared/home/hpc/ratos-esp/kc`; `gx_set <n>` (sets `GX_N`, `GX_TAG` = `g<n>`, then calls `g<n>_tab`, which sets `GX_IDS`, `GX_SOBJ` (default list), `GX_OVR` (`id:object` words), `GX_GROUPS`, `GX_CANARY` (`id:listed:unlisted`), `GX_SAN_IDS`, `GX_FUZZ` (`moves`, `surf` or `-`), `GX_NEED` (the hand-off of the run stages), `GX_TCLASS`, `GX_HOMES` (extra homes of stage `pi`)); `GX_PROGRAMS` (1000, the fuzz program count of 5.6); `gx_paths` (`GX_PI` = `$GX_CL/work/${GP}${GX_TAG}-pi/out/pi`, `GX_OUT`, `GX_GOT` = `.../${GX_TAG}-compare/out/got`, `GX_SANOUT`, `GX_CKOUT`, `GX_FZOUT`: `$GX_CL/work/${GP}${GX_TAG}-<out|sanout|ckout|fzout>`, and `GX_INPUTS=${KC_INPUTS:-$GX_CL/inputs}`); `gx_jt`, `gx_nj`, `gx_bg`, `gx_nbg` (`$LOG/<name>.lines` and `.rc`, DRY prints only), `gx_ran <stage> <name>` (prints `${GX_TAG} <stage> [FAIL: job <name> exit <rc>]`), `gx_sec`, `gx_kv`, `gx_lab`; `gx_branch_name`, `gx_branch_group <branch>` (the unit tokens judged in full: `p4t0` plus the track's own token; `s4-base`, `s4-num`, `s4-gate` only `p4t0`; rc 1 and no output for a name outside 2.1's fourteen), `gx_plan` (sets `GX_BR`, `GX_OWN` under `--branch`; else the FAIL line of 8.4), `gx_need <HO-x> <label>` (0 off a branch or when `kc_hand_off_present`; else, on a branch without the hand-off: under `DRY` it records no partial, prints `${GX_TAG} <label> would be partial: needs <HO-x> [info]` and returns 0, so that a dry run prints the commands the stage would run with the hand-off present (the verification steps G.6, G.8, G.10, G.12, G.14 count those commands on branches that lack HO-B or HO-C); not under `DRY`: `kc_partial "${GX_TAG} <label> needs <HO-x>"` and 1), `gx_ids <label>` (sets `GX_RUN_IDS` from `GX_IDS` and `KC_IDS`: 8.4's knob), `gx_sobj <id>` (default list plus the id's `GX_OVR` object).
- [ ] **Step 1: write the failing fixtures** (33 checks: 14 + 1 + 2 + 3 + 3, then the 2 DRY checks of `gx_need` and the 8 table pins at the end of the block):
```bash
gxw "group s4-run" "p4t0 p4run" gx_branch_group s4-run   # one call per track: s4-base and s4-num and s4-gate "p4t0"; wrt mva mvk mve gcm mod mcu sta hom msh "p4t0 p4<name>" (14 calls)
gxt gx_branch_group s4-x > /dev/null 2>&1; [ $? -eq 1 ] || die "gx unknown branch did not return 1"; pass
gxw "unknown branch" "g5 branch [FAIL: --branch on s4-x: not a track branch of 2.1]" gxb s4-x gx_plan
gxw "plan off a branch" "" gx_plan
gxw "need without HO-A" "partial note: g5 ckpt needs HO-A (cross-track stage not run on a branch) [ok]" gxb s4-run gx_need HO-A ckpt
GXHO="HO-A" gxw "need with HO-A" "" gxb s4-run gx_need HO-A ckpt
gxw "need off a branch" "" gx_need HO-B run
KC_IDS=m01,m02 gxw "KC_IDS on a branch" "g5 run: ids restricted to m01,m02 (branch run, not a verdict) [ok]
partial note: g5 run: ids restricted to m01,m02 (cross-track stage not run on a branch) [ok]" gxb s4-run gx_ids run
KC_IDS=m99 gxw "KC_IDS unknown id" "g5 run [FAIL: KC_IDS names m99, not a scenario of this gate]" gxb s4-run gx_ids run
KC_IDS=m01 gxw "KC_IDS off a branch" "g5 run: KC_IDS=m01 ignored (not a branch run) [info]" gx_ids run
GXD=1 gxw "need dry on a branch without HO-B" "g5 run would be partial: needs HO-B [info]" gxb s4-run gx_need HO-B run   # DRY: an [info] line, no partial note, rc 0 (the next line proves the rc)
gx_dry_probe() { gx_need HO-B run > /dev/null; echo "rc=$? notes=$([ -s "$LOG/partial.notes" ] && echo yes || echo no)"; }   # a function of the test file: the gxt subshell inherits it
GXD=1 gxw "need dry rc and notes" "rc=0 notes=no" gxb s4-run gx_dry_probe   # DRY: status 0 and no partial.notes entry
# the table pins of contract 8.1 (a table edit must fail a fixture): G5 literal default list, no override, ids, groups, canary, sanitizer ids, homes, hand-off
gxw "g5 default list" "toolhead,gcode_move,extruder" gxv GX_SOBJ
gxw "g5 no override" "" gxdiff
gxw "g5 ids" "$(printf 'm%02d ' $(seq 1 40) | sed 's/ $//')" gxv GX_IDS    # 40 ids m01..m40
gxw "g5 groups" "p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta" gxv GX_GROUPS   # ten tokens
gxw "g5 canary" "m01:gcode_move:idle_timeout" gxv GX_CANARY
gxw "g5 san ids" "m01 m17 m33" gxv GX_SAN_IDS
gxw "g5 homes" "1" gxv GX_HOMES
gxw "g5 need" "HO-B" gxv GX_NEED
```
(every call runs `gx_set 5` first, through `gxt`; `$LOG/partial.notes` may not exist in the fixture log directory, which `[ -s ]` reads as empty). Run `bash host/tools/kc_gate/test_gate.sh`; expected `gate tests: FAIL: gx group s4-run: got ''`.
- [ ] **Step 2: implement** `g5_lib.sh` and `g5_tab` (`GX_IDS` = `m01`..`m40`, `GX_SOBJ` = `toolhead,gcode_move,extruder`, `GX_OVR` empty, `GX_GROUPS` = the ten tokens of 8.1's G5 column, `GX_CANARY` = `m01:gcode_move:idle_timeout`, `GX_SAN_IDS` = `m01 m17 m33`, `GX_FUZZ` = `moves`, `GX_NEED` = `HO-B`, `GX_TCLASS` = 0, `GX_HOMES` = 1). Approach: the helpers are `g4.sh:52-110` with the gate tag in the FAIL line; the branch table is one `case` over the fourteen names; `gx_ids` prints its restriction line then calls `kc_partial` with the same text. DRY rule for the whole track (the dispatcher's `run_stage` returns a stage function's status even under `--dry-run`, and `all --dry-run` stops at the first stage that returns non-zero): EVERY stage function of `g5.sh`, `g6.sh` and `g7.sh` returns 0 under `DRY=1` after printing the commands it would run, as the stubs of T0.12 do with their first line `[ "${DRY:-0}" = 1 ] && return 0`; a stage that is still a stub when `all --dry-run` runs keeps that line, and a stage that replaces a stub never calls `kc_partial` or a judge under `DRY` (the `gx_need` rule above).
- [ ] **Step 3: run** `bash host/tools/kc_gate/test_gate.sh`; expected `gate tests: ok (<n> checks)`; `sh -n host/tools/kc_gate/g5_lib.sh` and `bash -n host/tools/kc_gate/g5.sh` print nothing.
- [ ] **Step 4: commit** `kc: plan 3 G.1 gate library, tables and branch rules`.

### Task G.2: Stage 3 `unit` for G5 (A-set)

**Files:**
- Modify: `host/tools/kc_gate/g5_lib.sh` (`gx_check_names`, `gx_group_n`, `gx_judge_group`, `gx_judge_unit`, `gx_unit_partial`, `gx_unit`), `host/tools/kc_gate/g5.sh` (`stage_G5_unit`), `host/tools/kc_gate/test_gate.sh`

**Interfaces:**
- Consumes: contract 8.2 row 3 (texts), 8.1 (group lists), 3.7 (the twelve tokens, trailing underscore), 8.4 (own groups on a branch, partial note); G.1: `gx_set`, `gx_jt`, `gx_ran`, `gx_sec`, `gx_branch_group`, `gx_plan`.
- Produces: `GX_TOKENS="p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom p4msh"`; `gx_check_names <listfile>` (every name starts with exactly one `<token>_` and holds none elsewhere; one FAIL line per bad name, rc 1); `gx_judge_group <token> <group line> <n listed>` (the row's pass line or FAIL, rc 1); `gx_judge_unit <lines file> "<tokens judged>" <full 0|1>` (names first; T = the listed names that start with a token of `GX_GROUPS`: the executable also holds the tokens of the later gates, which are name-checked and not counted here; the total line only when `<full>` is 1); `stage_G5_unit` (job `${GP}g5-unit` on `jogewindows`, target `kc_p4_tests`; run string `./kc_p4_tests --list > g5.list; echo list-begin; cat g5.list; echo list-end; for t in <tokens>; do ./kc_p4_tests ${t}_ > g5.$t.out 2>&1; echo "group $t rc=$? $(tail -n 1 g5.$t.out)"; done`; on a branch only `gx_branch_group` tokens run and `gx_unit_partial` follows: `kc_partial "${GX_TAG} unit needs <the tokens of GX_GROUPS that are not in gx_branch_group>"`, nothing when there are none; every name of the list is checked on a branch too).
- [ ] **Step 1: write the failing fixtures** (16 checks, the two last ones close with the block; the two names are the contract's own example):
```bash
printf 'p4run_a\np4mva_move_p4run_x\nmove_calc\np4hom_b\n' > "$T/gxnames"
gxw "names" "g5 unit names [FAIL: test p4mva_move_p4run_x: p4run_ inside the name]
g5 unit names [FAIL: test move_calc: no track token at the start]" gx_check_names "$T/gxnames"
gxw "group ok" "g5 unit p4run: 4 passed, 0 failed, 0 skipped [ok]" gx_judge_group p4run "group p4run rc=0 4 passed, 0 failed, 0 skipped" 4
gxw "group skipped" "g5 unit p4mva [FAIL: unit p4mva: 3 passed, 0 failed, 1 skipped]" gx_judge_group p4mva "group p4mva rc=77 3 passed, 0 failed, 1 skipped" 4
gxw "group count" "g5 unit p4mve [FAIL: unit p4mve: 5 passed but --list names 6]" gx_judge_group p4mve "group p4mve rc=0 5 passed, 0 failed, 0 skipped" 6
gxw "group exit" "g5 unit p4run [FAIL: unit p4run: exit 1: 4 passed, 0 failed, 0 skipped]" gx_judge_group p4run "group p4run rc=1 4 passed, 0 failed, 0 skipped" 4
gxw "group zero" "g5 unit p4run [FAIL: unit p4run: 0 passed, 0 failed, 0 skipped]" gx_judge_group p4run "group p4run rc=0 0 passed, 0 failed, 0 skipped" 0
gxw "group missing" "g5 unit p4mod [FAIL: unit p4mod: no group line]" gx_judge_group p4mod "" 2
# canned files: gx.unit = list-begin, p4run_a p4run_b p4wrt_c p4hom_d, list-end, then `group p4run rc=0 2 passed, 0 failed, 0 skipped` and `group p4wrt rc=0 1 passed, 0 failed, 0 skipped`; GX_GROUPS is "p4run p4wrt" (GXE="GX_GROUPS=\"p4run p4wrt\"")
GXE='GX_GROUPS="p4run p4wrt"' gxw "unit ok" "g5 unit p4run: 2 passed, 0 failed, 0 skipped [ok]
g5 unit p4wrt: 1 passed, 0 failed, 0 skipped [ok]
g5 unit total: 3 tests in 2 groups [ok]" gx_judge_unit "$T/gx.unit" "p4run p4wrt" 1     # p4hom_d is name-checked, not counted
gxw "unit no list" "g5 unit [FAIL: no test list]" gx_judge_unit "$T/gx.nolist" "p4run" 1
GXE='GX_GROUPS="p4run p4wrt"' gxw "unit total" "g5 unit p4run: 2 passed, 0 failed, 0 skipped [ok]
g5 unit [FAIL: unit total: 2 of 3]" gx_judge_unit "$T/gx.unit" "p4run" 1   # only p4run judged while p4wrt_c is listed
gxw "unit on a branch" "g5 unit p4run: 2 passed, 0 failed, 0 skipped [ok]" gx_judge_unit "$T/gx.unit" "p4run" 0
gxw "unit bad name stops" "g5 unit names [FAIL: test move_calc: no track token at the start]" gx_judge_unit "$T/gx.badname" "p4run" 1   # list holds move_calc; no group line is judged
gxw "unit partial" "partial note: g5 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta (cross-track stage not run on a branch) [ok]" gxb s4-gate gx_unit_partial
out=$(GXD=1 gxt stage_G5_unit 2>&1); printf '%s\n' "$out" | command grep -q -e '--name zz-g5-unit-' && printf '%s\n' "$out" | command grep -q -e '--target kc_p4_tests' && ! printf '%s\n' "$out" | command grep -q 'FAIL' || die "gx unit dry: $out"; pass
# off a branch (the merged tree accepts no partial): the unit partial is empty and the stage names EVERY token of GX_GROUPS, never the gx_branch_group subset
gxw "unit partial off a branch" "" gx_unit_partial
out=$(GXD=1 gxt stage_G5_unit 2>&1); for t in p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta; do printf '%s\n' "$out" | command grep -q -e "\b$t\b" || die "gx unit dry off a branch: no $t in: $out"; done; pass
```
Run: expected `gate tests: FAIL: gx names: got ''`.
- [ ] **Step 2: implement** the functions (`gx_check_names` after `g4_check_names`, tokens with the trailing underscore, the inside check on the name minus its first character; `gx_judge_group` after `g4_judge_group` with `$GX_TAG`; names counted with `sort -u`; `gx_unit_partial` prints nothing and returns 0 unless `BRANCH` is 1, and the stage runs every token of `GX_GROUPS` (not the `gx_branch_group` subset) unless `BRANCH` is 1).
- [ ] **Step 3: run** the fixtures; expected `gate tests: ok (<n> checks)`; `KG G5 --track p4 --branch --dry-run --only 3` prints the one `kc_jt` command and no `[FAIL`.
- [ ] **Step 4: commit** `kc: plan 3 G.2 G5 stage unit`.

### Task G.3: Stages 1 `inputs`, 2 `build` and 4 `pi` for G5, with their helper scripts (A-set)

**Files:**
- Create: `host/tools/kc_gate/g5_inputs.sh`, `host/tools/kc_gate/g5_pi.sh`
- Modify: `host/tools/kc_gate/g5_lib.sh` (`gx_judge_inputs`, `gx_judge_pi`, `gx_inputs`, `gx_build`, `gx_pi`), `host/tools/kc_gate/g5.sh` (`stage_G5_inputs`, `stage_G5_build`, `stage_G5_pi`), `host/tools/kc_gate/test_gate.sh`

**Interfaces:**
- Consumes: contract 8.2 rows 1, 2, 4 (jobs, pass lines, FAIL texts), 5.6 (`--check`, `--list-dropped`, the four pins `KC_FUZZ_DROPPED_{MOVES,SURF}_{N,SHA}` of `lib.sh` and the function `kc_fuzz_dropped_check <family> <n> <sha256>`, T0.9, Changes 11), 2.4; `lib.sh` `kc_corpus_check`, `kc_manifest_unchecked`; `g4_inputs.sh` and `g4_pi.sh` as the pattern (copied: they print labelled sections, always `exit 0`).
- Produces: `g5_inputs.sh <moves|surf|->` (noble job `${GP}g<n>-inputs`, `--sync host/third_party/klipper_chelper --sync host/third_party/klipper_libm --sync host/tools/kc_gate`): sections `ids-begin/-end` (`kc_scn.py list`), `manifest-begin/-end` (the output of `kc_cmp.py manifest --check --inputs "$KC_INPUTS"` then `manifest rc=<n>`), `refs-begin/-end` (`missing <id> <file>` for each of `s.jsonl t.tape.jsonl settings.jsonl objects.jsonl` absent under `host/test/kc/ref/<id>`), and for a family `fuzz-begin/-end`: `check rc=<n> <last line of kc_fuzz_<family>.py --check>` and `dropped n=<count> sha=<sha256 of the --list-dropped text>`; `g5_pi.sh <moves|-> <id>...` (noble, `--cpus 4 --time 20`): `pi <id> rc=<n>` per id as `g4_pi.sh`, and for `moves` first `kc_fuzz_moves.py --seeds 1-1 --out $KC_WORK/fz1`, `kc_ref.py --pi-only` on the one scenario file it wrote and `cp -a /home/pi $KC_WORK/out/pi/fuzz`, line `pi fuzz rc=<n>`; `gx_judge_inputs <file> <family|->` and `gx_judge_pi <file>` (pure); `stage_G5_inputs`, `stage_G5_build` (jobs `${GP}g5-build` target `kc_p4_tests` on `jogewindows` and `${GP}g5-runbuild` target `kc_run` on `jogelab-vm`, side by side), `stage_G5_pi` (job `${GP}g5-pi`: `g5_pi.sh moves <GX_IDS>`, and `-` instead of `moves` when `GX_HOMES` is 0; the count of the pass line is the number of ids plus `GX_HOMES`).
- [ ] **Step 1: write the failing fixtures** (with `GXN=2`, `KC_FUZZ_DROPPED_MOVES_N=3`, `KC_FUZZ_DROPPED_MOVES_SHA=<64 times a>`; the manifest and fuzz texts are the contract's; 14 checks):
```bash
gxw "inputs ok" "g5 inputs: 2 scenarios [ok]
g5 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g5 inputs: 2 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]
g5 inputs: fuzz moves: 1000 seeds, generator deterministic [ok]
g5 inputs: fuzz moves: 3 dropped seeds match the pin [ok]" gx_judge_inputs "$T/gx.in.ok" moves   # ids m01 m02; manifest: ok (882 keys checked, 0 unchecked) + manifest rc=0; fuzz: check rc=0 kc_fuzz_moves: ok (1000 seeds) / dropped n=3 sha=<the pin>
gxw "inputs ids" "g5 inputs [FAIL: 3 scenario ids, expected 2]" ...        # 3 ids in the file
gxw "inputs STALE" "g5 inputs [FAIL: manifest STALE ref/m01/e.jsonl]" ...   # UNKEYED and MISSING alike: one fixture each
gxw "inputs unchecked" "g5 inputs [FAIL: manifest 1 unchecked]" ...
gxw "inputs lacks" "g5 inputs [FAIL: m02 lacks t.tape.jsonl]" ...
gxw "inputs fuzz check" "g5 inputs [FAIL: fuzz generator check: kc_fuzz_moves: FAIL (domain)]" ...   # check rc=3
gxw "inputs dropped n" "g5 inputs [FAIL: dropped seeds changed after Task 0]" ...   # n=4 against the pin 3; a second fixture for a wrong sha
GXE="GX_TAG=g6" gxw "inputs no fuzz" "g6 inputs: 2 scenarios [ok]
g6 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g6 inputs: 2 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]" gx_judge_inputs "$T/gx.in.ok6" -   # the family-less form prints these three lines only; the real newlines are written out in the fixture
gxw "pi ok" "g5 pi: 3 private homes built [ok]" gx_judge_pi "$T/gx.pi.ok" 3   # pi m01 rc=0, pi m02 rc=0, pi fuzz rc=0
gxw "pi exit" "g5 pi m02 [FAIL: kc_ref exit 2]" gx_judge_pi "$T/gx.pi.rc2" 3
gxw "pi short" "g5 pi [FAIL: 2 of 3 private homes built]" gx_judge_pi "$T/gx.pi.short" 3   # a duplicated pi line does not count twice
```
Run: expected `gate tests: FAIL: gx inputs ok: got ''`. The `g5 inputs: refs.sha256 holds <N> scenario keys [ok]` line is `kc_corpus_check "g5 inputs:"` on the laptop, printed second by the stage (not by the judge, as `g4.sh` `stage_G4_inputs`).
- [ ] **Step 2: implement** the two scripts and the judges; `stage_G5_build` and the others use `gx_set 5`, `gx_ran` and DRY returns as `stage_G4_build`. Approach: copy `g4.sh`'s `g4_judge_inputs` and `g4_judge_pi`, add the fuzz section (the FAIL order: scenario count, manifest, references, fuzz check, dropped) and the distinct-id counts. The dropped-seed comparison is one call of `kc_fuzz_dropped_check <family> <n> <sha>` with the `n` and `sha` of the `dropped` line (Changes 11); the judge calls it with its output discarded (`>/dev/null`: its own `fuzz <family> ...` line is not a table line) and prints the contract line itself from the return status: return 0 prints `g<N> inputs: fuzz <family>: <n> dropped seeds match the pin [ok]`, return 1 prints `[FAIL: dropped seeds changed after Task 0]`; the judge never re-implements the pin test (G.14 does the same for `surf`).
- [ ] **Step 3: run** the fixtures (`gate tests: ok`); `sh -n host/tools/kc_gate/g5_inputs.sh host/tools/kc_gate/g5_pi.sh`; then live, as far as HO-0 allows: `KG G5 --track p4 --branch --only 1,2,4`; expected lines `g5 inputs: 74 scenarios [ok]` and the five more lines of row 1 (the judge prints four of them; the sixth line of the row, `g5 inputs: refs.sha256 holds <N> scenario keys [ok]`, is printed by `kc_corpus_check` on the laptop and is not in the judge's fixtures), `g5 build musl: kc_p4_tests [ok]`, `g5 build glibc: kc_run [ok]`, `g5 pi: 41 private homes built [ok]`, no `[FAIL`.
- [ ] **Step 4: commit** `kc: plan 3 G.3 G5 stages inputs, build and pi`.

### Task G.4: The compare block, its judge and stage 5 `ckpt` (A-set)

**Files:**
- Create: `host/tools/kc_gate/g5_cmp.sh`
- Modify: `host/tools/kc_gate/g5_lib.sh` (`gx_judge_cmp_id`, `gx_run_fields`, `gx_judge_ckpt`, `gx_ckpt`), `host/tools/kc_gate/g5.sh` (`stage_G5_ckpt`), `host/tools/kc_gate/test_gate.sh`

**Interfaces:**
- Consumes: contract 8.2 rows 5 and 7 (ckpt lines, the verdict line, the evidence rule), 8.1 (verdict line, `--gate`), 5.3 (`--s-objects`, PH9's indented `  gline: <i>` line, exit 4 for a listed name no record holds), D29; 4.6 (the last stdout line of `kc_run`: `kc_run: <id> run done: end=<end> virtual_end=<%.17g> lines=<gline> m=<n> m2=<n> s=<n> t=<n> k=<n> e=<n>` or `kc_run: <id> FAIL: <text>`); `g4_compare.sh` as the pattern.
- Produces: `g5_cmp.sh [--ref-root <dir>]... [--no-k] [--sobj <list>] --got-root <dir> --channels <list> --gate <Gn> (<id>[:<s-objects>]... | --all)` (noble job; `--ref-root` defaults to `host/test/kc/ref`; an id without a colon gets `--s-objects <list>` of `--sobj` when that option is given, else none; `<id>:` is the empty list; `--all` takes the ids of the sub-directories of the reference roots that hold `s.jsonl` (so the `pi/` directory of the `surf` family's reference root, contract 5.6, is skipped and never read as a program id); per id, in this order: `refcls <id> <classes>` (the `classes=` of `kc_cmp compare --ref R --got R` over a copy of the reference, same channels and projection), a copy of the got directory to `$KC_WORK/out/got/<id>` (cleared first), `norm <id> rc=<n>` (`kc_cmp normalise` of the copy, dictionary `$KC_INPUTS/dict/skr2.dict`), `cmp-begin <id>` / the compare output / `cmp rc=<n>` / `cmp-end <id>`, `meta <id> end=<e> virtual_end=<v>` and `refmeta <id> end=<e> virtual_end=<v>` (sed over the two `meta.json`), and unless `--no-k` `kcmp <id> rc=<n>` (the same two directories with `--channels k --gate <Gn>`, output discarded); a missing got directory prints `cmp-missing <id>`); `gx_judge_cmp_id <file> <id> <scn|fz>` (mode `scn` prints the id's `kc_cmp` lines and the `  gline:` line, then `g5 compare <id> [ok]` or one `[FAIL...]`; mode `fz` prints only the `kc_cmp ... [FAIL` lines and the `  gline:` line, then `g5 fuzz <id> [FAIL...]` and prints nothing for a pass; texts of rows 7 (scn) and 8 (fz): the id is repeated inside the brackets in `scn` only; order: norm exit, compare exit, first failing tag, verdict line equal to `kc_cmp: PASS channels=<channels> classes=<refcls> s-objects=<gx_sobj id>`, every channel line of m, t, s with n > 0, `end`, `virtual_end` by awk `==`); `gx_run_fields <last line>` (prints `<end> <lines> <s> <t>` for a `run done` line, nothing otherwise); `gx_judge_ckpt <run lines> <cmp lines>` (its own verdict check, `kc_cmp: PASS channels=m,t classes=<refcls m21>`, no `s-objects=`); `stage_G5_ckpt` (`gx_need HO-A ckpt` first; job `${GP}g5-ckpt` on `jogelab-vm` with target `kc_run` (`gx_jt jogelab-vm ${GP}g5-ckpt kc_run "<run string>"`: an empty target list builds the old-suite default and no `kc_run`); `g5_run.sh` is G.6's, so here the run string is `./kc_run --mode run --channels m,t --scenario \$HOSTSRC/test/kc/scenarios/m/m21.json --inputs $GX_INPUTS --pi $GX_PI/m21 --out $GX_CKOUT/m21 > ckpt.log 2>&1; echo "run m21 rc=\$? \$(tail -n 1 ckpt.log)"`, then noble `${GP}g5-ckptcmp`: `g5_cmp.sh --no-k --got-root $GX_CKOUT --channels m,t --gate G5 m21`).
- [ ] **Step 1: write the failing fixtures** (12 checks; a canned block for `m01` as `gxcb` builds it: `refcls m01 C,D10,D11,D15,S`, `cmp-begin m01`, the lines `kc_cmp m C 12/12 [ok]`, `kc_cmp m D10 3/3 [ok]`, `kc_cmp t tape 180/180 [ok]`, `kc_cmp s status 4/4 [ok]`, `kc_cmp: PASS channels=m,t,s classes=C,D10,D11,D15,S s-objects=toolhead,gcode_move,extruder`, `cmp rc=0`, `cmp-end m01`, `norm m01 rc=0`, `meta m01 end=eof_restart virtual_end=5`, `refmeta m01 end=eof_restart virtual_end=5.0`, `kcmp m01 rc=0`; the verdict line is `kc_cmp: PASS channels=m,t classes=C` in the ckpt fixtures):
```bash
gxw "cmp ok" "<the five kc_cmp channel lines and the verdict line>
g5 compare m01 [ok]" gx_judge_cmp_id "$T/gx.cmp.ok" m01 scn
gxw "cmp tag" "kc_cmp t [FAIL: T tape]
  gline: 3
g5 compare m01 [FAIL: T tape]" ...          # cmp rc=1 with that line and the gline line
gxw "cmp pass line" "g5 compare m01 [FAIL: m01 pass line is kc_cmp: PASS channels=m,t,s classes=C s-objects=toolhead]" ...   # the printed kc_cmp lines come first, then this line
gxw "cmp n=0" "g5 compare m01 [FAIL: m01 t n=0]" ...                # kc_cmp t tape 0/0 [ok]
gxw "cmp end" "g5 compare m01 [FAIL: m01 end error_exit, reference eof_restart]" ...
gxw "cmp virtual_end" "g5 compare m01 [FAIL: m01 virtual_end 5.5, reference 5.0]" ...
gxw "cmp exit 3" "g5 compare m01 [FAIL: kc_cmp exit 3]" ...
gxw "cmp fuzz form" "g5 fuzz fm0001 [FAIL: pass line is (none)]" gx_judge_cmp_id "$T/gx.cmp.nopass" fm0001 fz
gxw "ckpt ok" "g5 ckpt: m21 ran, end=eof_restart, t=212 rows [ok]
g5 ckpt: m21 tape and M classes equal [ok]" gx_judge_ckpt "$T/gx.ck.run" "$T/gx.ck.cmp"
gxw "ckpt tag" "g5 ckpt [FAIL: T tape]
  gline: -" ...     # a second fixture: kc_run exit 4 -> "g5 ckpt [FAIL: kc_run exit 4: kc_run: m21 FAIL: ..." (first line = the text after FAIL:)
gxw "ckpt pass line" "g5 ckpt [FAIL: ckpt pass line is kc_cmp: PASS channels=m,t classes=C,S]" ...   # refcls says C
```
Run: expected `gate tests: FAIL: gx cmp ok: got ''`.
- [ ] **Step 2: implement** `g5_cmp.sh` (after `g4_compare.sh`: the canary part is G.7's) and the judges (after `g4_judge_cmp_id` and `g4_cmp_count`); the ckpt judge builds its first line from `gx_run_fields` and the second from the compare lines, `refcls` giving `<L>` (UNVERIFIED until T0.10 measures it: expected `C`).
- [ ] **Step 3: run** the fixtures (`gate tests: ok`); `sh -n host/tools/kc_gate/g5_cmp.sh`; live proof of the reference side, which needs no core: `KN --name s2-p4-gate-meas-cmp --cpus 2 --time 10 --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g5_cmp.sh --no-k --got-root \$KC_WORK/none --channels m,t,s --gate G5 m01:toolhead,gcode_move,extruder"`; expected exactly two lines, `refcls m01 <the classes of ref/m01, for example C,D10,D11,D15,S>` and `cmp-missing m01` (the first live per-id compare is G.6/G.7 at HO-B and the ckpt at HO-A).
- [ ] **Step 4: commit** `kc: plan 3 G.4 compare block, judge and G5 ckpt`.

### Task G.5: Gate A branch run (A-SET COMPLETE: the controller can merge `s4-gate` after this task)

**Files:**
- Modify: none (a verification task; a defect found is fixed in the file that owns it, with a fixture, and noted in the commit)

**Interfaces:**
- Consumes: G.1 to G.4; `paths` and `old` are the shared stages (T0.12 stubs already call `kc_stage_paths` and `kc_stage_old`); contract 8.4 (partial rules), 2.2 (HO-A needs gate A).
- Produces: the evidence that the G5 stages `inputs build unit pi ckpt paths old` are written and green or partial as 8.4 says; no new name.
- [ ] **Step 1: run on the clean committed tree** `bash host/tools/kc_gate/test_gate.sh` (last line `gate tests: ok (<n> checks)`) and the REAL command on the real scripts directory (never only the empty-directory fixture of `test_gate.sh`, which does not see the stage code): `bash host/tools/kc_gate.sh all --dry-run | command grep -c '^=== stage '` (prints `83`), `... | command grep -c '^=== gate '` (prints `9`) and `... | command grep -c '^GATE .*: FAIL'` (prints `0`); every stage function of `g5.sh`, including the stubs of stages 6 to 9 that are still T0.12 stubs, returns 0 under `--dry-run` (the DRY rule of G.1).
- [ ] **Step 2: run** `KG G5 --track p4 --branch`; expected lines: `g5 inputs: 74 scenarios [ok]` (and the five more lines of row 1: four from the judge and `g5 inputs: refs.sha256 holds <N> scenario keys [ok]` from `kc_corpus_check` on the laptop), `g5 build musl: kc_p4_tests [ok]`, `g5 build glibc: kc_run [ok]`, `g5 unit p4t0: <n> passed, 0 failed, 0 skipped [ok]`, `g5 pi: 41 private homes built [ok]`, for stage 5 `partial note: g5 ckpt needs HO-A (cross-track stage not run on a branch) [ok]` (without HO-A in the history), the T0.12 stub notes of stages 6 to 9, the shared `paths` and `old` lines, and last `GATE G5: PASS (partial: ...)`. Any `[FAIL` stops the task.
- [ ] **Step 3: when HO-A is in the history** (a later merge into `s4-gate` by the controller; not a condition of this task) run `GATE_PREFIX=s2-p4-gate- bash host/tools/kc_gate.sh G5 --track p4 --only 4,5`; expected `g5 ckpt: m21 ran, end=eof_restart, t=<n> rows [ok]` and `g5 ckpt: m21 tape and M classes equal [ok]`; record `<n>` and the class list in the commit message.
- [ ] **Step 4: commit** nothing unless a fix was needed (`kc: plan 3 G.5 gate A fixes`); report the three numbers (checks, unit n, homes).

### Task G.6: Stage 6 `run` and `g5_run.sh` (B)

**Files:**
- Create: `host/tools/kc_gate/g5_run.sh`
- Modify: `host/tools/kc_gate/g5_lib.sh` (`gx_judge_run`, `gx_run`), `host/tools/kc_gate/g5.sh` (`stage_G5_run`), `host/tools/kc_gate/test_gate.sh`

**Interfaces:**
- Consumes: contract 8.2 row 6 (pass line, FAIL texts), 4.6 (CLI of `kc_run --mode run`, exit codes 0, 2, 3, 4, 5, the last stdout line), 8.4 (`gx_need`, `KC_IDS`); `g4_run.sh` as the pattern.
- Produces: `g5_run.sh <exe> <out root> <inputs> <plain root|-> <channels|-> <each|one|shard> <pi path|-> <spec>...` (job script, cwd the build directory, `HOSTSRC` set; a spec is a scenario id (found below `$HOSTSRC/test/kc/scenarios`) or a directory whose `*.json` are all run; home of an id: `each` = `<pi path>/<id>`, `one` = `<pi path>`, `shard` = `<spec dir>/../ref/pi/<id>`; runs `<exe> --mode run --scenario <f> --inputs <inputs> --pi <home> --out <out root>/<id> [--channels <list>]`, log in `<out root>/<id>.log`); prints `inputs <inputs>` once, then per id `run <id> rc=<n> <last log line>`, `expect <id> <end>` (the scenario's `expect.end`, sed), `san <id> <n>` (log lines holding `AddressSanitizer` or `runtime error:`) and, when `<plain root>` is not `-`, `same <id> <n>` (the number of `s.jsonl` and `t.tape.jsonl` files that differ from `<plain root>/<id>`, a file on one side only counting, -1 when the plain directory is absent); `gx_judge_run <lines file> <ids...>` (pure); `stage_G5_run` (`gx_ids run`, `gx_need` HO-B, job `${GP}g5-run` on `jogelab-vm` target `kc_run`, `gx_ran`, then `g5 run: inputs <dir> [ok]` and the judge).
- [ ] **Step 1: write the failing fixtures** (7 checks, ids `m01 m02`; last lines as 4.6; `gxrk` writes `run m01 rc=0 kc_run: m01 run done: end=eof_restart virtual_end=5 lines=4 m=30 m2=0 s=4 t=212 k=3 e=88`, `expect m01 eof_restart`, `san m01 0`, then the same for `m02` with the tail given per fixture):
```bash
gxw "run ok" "g5 run m01: end=eof_restart lines=4 s=4 t=212 [ok]
g5 run m02: end=eof_restart lines=4 s=4 t=212 [ok]" gx_judge_run "$T/gx.run.ok" m01 m02
gxw "run exit 5" "g5 run m01 [FAIL: kc_run exit 5: virtual time limit]" ...        # last line kc_run: m01 FAIL: virtual time limit
gxw "run ended otherwise" "g5 run m01 [FAIL: m01 ended error_exit, expected eof_restart]" ...   # rc=4 with a run done line end=error_exit
gxw "run expected error_exit" "g5 run m24: end=error_exit lines=6 s=6 t=40 [ok]" ...   # rc=0, expect m24 error_exit
gxw "run not a scenario" "g5 run [FAIL: 1 scenarios ran, expected 2]" ...           # m02 missing
gxw "run duplicate" "g5 run [FAIL: 1 scenarios ran, expected 2]" ...                # m01 twice, m02 missing: distinct ids
gxw "run NotPorted" "g5 run m01 [FAIL: kc_run exit 4: MotionReport.shutdown: plan 4]" ...   # the text after FAIL: is the first line
```
Run: expected `gate tests: FAIL: gx run ok: got ''`.
- [ ] **Step 2: implement** (`gx_judge_run` after `g4_judge_run`: a `run done` last line with rc 0 passes; rc 4 with such a line is the "ended" FAIL; any other rc, or no `run done` line, is the exit FAIL whose first line is the text after `kc_run: <id> FAIL: ` when the marker is there).
- [ ] **Step 3: run** the fixtures (`gate tests: ok`); `sh -n host/tools/kc_gate/g5_run.sh`; `KG G5 --track p4 --branch --dry-run --only 6` prints one `kc_jt` command naming `g5_run.sh` and no `[FAIL: single quote` (on `s4-gate` or a track branch whose history lacks HO-B, under `--dry-run` the stage also prints `g5 run would be partial: needs HO-B [info]` and still prints the command, G.1's DRY rule for `gx_need`); with HO-B in the history: `KG G5 --track p4 --only 6` (the first live run: ids that end `error_exit` print `end=error_exit` lines; the others `end=eof_restart`).
- [ ] **Step 4: commit** `kc: plan 3 G.6 G5 stage run`.

### Task G.7: Stage 7 `compare`: the canary, the per-id compares, the K summary (B)

**Files:**
- Modify: `host/tools/kc_gate/g5_cmp.sh` (the `--canary` mode), `host/tools/kc_gate/g5_lib.sh` (`gx_judge_canary`, `gx_judge_compare`, `gx_compare`), `host/tools/kc_gate/g5.sh` (`stage_G5_compare`), `host/tools/kc_gate/test_gate.sh`

**Interfaces:**
- Consumes: contract 8.2 row 7 (the canary of four checks, G16, the lines), 8.1 (the K summary line, `[info]`), 5.3; G.4's block format and `gx_judge_cmp_id`; `g4_judge_canary` as the pattern.
- Produces: `g5_cmp.sh --canary <id> <listed> <unlisted> <s-objects> --channels <list> --gate <Gn>` (copies `host/test/kc/ref/<id>` five times and prints `canary <kind> rc=<n> tag=<yes|no|-> [gline=<yes|no>]` (`-` when the compare passed and printed no FAIL tag): `self` (unchanged, rc 0), `tmut` (`sed -i 2s/"t":"/"t":"z/` on `t.tape.jsonl`; wants `T tape` and an indented `gline:` line), `sframe` (line 1 of `s.jsonl`: `"pt":{"f":"0x` -> `"pt":{"f":"0xz`; wants `S status`), `slisted` (line 1: `"<listed>":{` -> `"<listed>z":{`; wants `S status`), `sunlisted` (line 1: `"<unlisted>":{` -> `"<unlisted>z":{`; rc 0)); `gx_judge_canary <file>` (the line of row 7 or `<g> compare canary [FAIL: <self-compare|T mutation|S mutation|unlisted mutation>]`, a missing line counts); `gx_judge_compare <lines file> <ids...>` (canary first, then each id through `gx_judge_cmp_id ... scn`, then `g5 compare: <N> of <N> scenarios equal [ok]` or `g5 compare [FAIL: <k> of <N> scenarios equal]`; and `g5 compare k: <a> of <N> scenarios equal on K [info]` with ` (first difference: <id>)` before ` [info]` when a < N, counting `kcmp <id> rc=0`); `stage_G5_compare` (`gx_ids compare`, `gx_need`, noble `${GP}g5-compare` `--cpus 4 --time 20 --sync host/tools/kc_gate`: first `g5_cmp.sh --canary ...`, then `g5_cmp.sh --got-root $GX_OUT --channels m,t,s --gate G5 <id>:<gx_sobj id>...`; the got copies stay under `$GX_GOT`).
- [ ] **Step 1: write the failing fixtures** (10 checks; the canned canary file holds the five lines `canary self rc=0 tag=-`, `canary tmut rc=1 tag=yes gline=yes`, `canary sframe rc=1 tag=yes`, `canary slisted rc=1 tag=yes`, `canary sunlisted rc=0 tag=-`):
```bash
gxw "canary ok" "g5 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]" gx_judge_canary "$T/gx.can.ok"
gxw "canary self" "g5 compare canary [FAIL: self-compare]" ...        # self rc=1
gxw "canary T" "g5 compare canary [FAIL: T mutation]" ...             # tmut rc=0, and a second fixture with gline=no
gxw "canary S" "g5 compare canary [FAIL: S mutation]" ...             # slisted rc=0 (the projection does not see the listed object: G16)
gxw "canary unlisted" "g5 compare canary [FAIL: unlisted mutation]" ...   # sunlisted rc=1
gxw "compare ok" "<each id's kc_cmp lines and g5 compare <id> [ok]>
g5 compare: 2 of 2 scenarios equal [ok]
g5 compare k: 2 of 2 scenarios equal on K [info]" gx_judge_compare "$T/gx.cmpall.ok" m01 m02
gxw "compare k difference" "..." ...   # the last line g5 compare k: 1 of 2 scenarios equal on K (first difference: m02) [info]; still [ok] overall
gxw "compare one failing" "g5 compare [FAIL: 1 of 2 scenarios equal]" ...   # m02 fails its tag; the id's FAIL line is printed above it
gxw "compare canary stops" "g5 compare canary [FAIL: T mutation]" ...      # nothing else printed
```
Run: expected `gate tests: FAIL: gx canary ok: got ''`.
- [ ] **Step 2: implement** (the canary function in `g5_cmp.sh` after the canary part of `g4_compare.sh`; the judges after `g4_judge_canary` and `g4_judge_compare`; `gx_judge_compare` keeps the K summary even after a FAIL so that the difference is visible).
- [ ] **Step 3: run** the fixtures (`gate tests: ok`); `sh -n`; live (needs only HO-0): `KN --name s2-p4-gate-meas-canary --cpus 2 --time 10 --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g5_cmp.sh --canary m01 gcode_move idle_timeout toolhead,gcode_move,extruder --channels m,t,s --gate G5"` prints exactly the five canary lines of the fixture; with HO-B: `KG G5 --track p4 --only 6,7`, expected `g5 compare: 40 of 40 scenarios equal [ok]` and one K summary line.
- [ ] **Step 4: commit** `kc: plan 3 G.7 G5 stage compare and canary`.

### Task G.8: Stage 9 `sanitizers` (B)

**Files:**
- Modify: `host/tools/kc_gate/g5_lib.sh` (`gx_judge_san_unit`, `gx_judge_san_run`, `gx_san`), `host/tools/kc_gate/g5.sh` (`stage_G5_sanitizers`), `host/tools/kc_gate/test_gate.sh`

**Interfaces:**
- Consumes: contract 8.2 row 9, 2.4 (`${GP}g5-san` on `jogewindows`, `${GP}g5-sanrun` on `jogelab-vm`); `lib.sh` `kc_asan_count_ok`; `g4_judge_san_unit`, `g4_judge_san_run` and `stage_G4_sanitizers` as the pattern; G.6's `g5_run.sh`.
- Produces: `gx_judge_san_unit <file>` (`g5 san unit: <n> passed, 0 failed, 0 skipped [ok]`; FAIL `[FAIL: san no __asan_init in kc_p4_tests]`, `[FAIL: san report: <line>]`, `[FAIL: san unit summary '<line>']`), `gx_judge_san_run <file> <ids...>` (per id `g5 san run <id> [ok]`; FAIL `[FAIL: san run <id> exit <n>: <text>]`, `[FAIL: san run <id> sanitizer report (<n> lines)]`, `[FAIL: san run <id>: s or t differs from the plain run]`, `[FAIL: san run <id>: no plain run output]`, `[FAIL: san no __asan_init in kc_run]`); `stage_G5_sanitizers` (unit part always, run part after `gx_need HO-B "san run"`; run string of the unit job `cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo "asan-init kc_p4_tests $(nm kc_p4_tests | grep -c __asan_init)" && ./kc_p4_tests`; the run job builds `kc_run` the same way and calls `g5_run.sh ../san/kc_run $GX_SANOUT $GX_INPUTS $GX_OUT - each $GX_PI <GX_SAN_IDS>`).
- [ ] **Step 1: write the failing fixtures** (8 checks; canned job lines as `g4`'s `san.*` files, ids `m01 m17`):
```bash
gxw "san unit ok" "g5 san unit: 12 passed, 0 failed, 0 skipped [ok]" gx_judge_san_unit "$T/gx.su.ok"
gxw "san unit no init" "g5 san [FAIL: san no __asan_init in kc_p4_tests]" ...
gxw "san unit report" "g5 san [FAIL: san report: ==1==ERROR: AddressSanitizer: heap-use-after-free]" ...
gxw "san unit ubsan" "g5 san [FAIL: san report: x.cpp:3:5: runtime error: signed integer overflow]" ...
gxw "san unit zero" "g5 san [FAIL: san unit summary '0 passed, 0 failed, 0 skipped']" ...
gxw "san run ok" "g5 san run m01 [ok]
g5 san run m17 [ok]" gx_judge_san_run "$T/gx.sr.ok" m01 m17      # asan-init kc_run 9, run/san/same lines with same 0
gxw "san run differs" "g5 san [FAIL: san run m17: s or t differs from the plain run]" ...   # same m17 1
gxw "san run no plain" "g5 san [FAIL: san run m01: no plain run output]" ...                # same m01 -1
```
Run: expected `gate tests: FAIL: gx san unit ok: got ''`.
- [ ] **Step 2: implement** after the two `g4` judges (the `same` count here is over `s.jsonl` and `t.tape.jsonl`).
- [ ] **Step 3: run** the fixtures (`gate tests: ok`); `KG G5 --track p4 --branch --dry-run --only 9` prints the two commands (without HO-B in the history the run part is preceded by `g5 san run would be partial: needs HO-B [info]`, G.1's DRY rule); live unit part: `KG G5 --track p4 --branch --only 9` ends (without HO-B) with `g5 san unit: <n> passed, 0 failed, 0 skipped [ok]` and the partial note `g5 san run needs HO-B`.
- [ ] **Step 4: commit** `kc: plan 3 G.8 G5 stage sanitizers`.

### Task G.9: Stage 8 `fuzz`, part 1: the helper, the reference shards and the determinism pass (B)

**Files:**
- Create: `host/tools/kc_gate/g5_fuzz.sh`
- Modify: `host/tools/kc_gate/g5_lib.sh` (`gx_judge_fzref`, `gx_judge_fzdet`, `gx_fuzz_ref`), `host/tools/kc_gate/test_gate.sh`

**Interfaces:**
- Consumes: contract 5.6 (`kc_fuzz_<family>.py --seeds <a>-<b> --out`, `kc_fuzz_ref.sh <moves|surf> <first> <last> <out-dir>` and its `RESULT <id> rc=<n> end=<end> ms=<n> pi=<ok|->` and `TOTAL ms=<n> programs=<n>` lines, the determinism sample of 20), 8.2 row 8 and 8.3 (texts, jobs `${GP}g5-fz0` to `fz7` and `fzdet`); G.4's `g5_cmp.sh` is not used here.
- Produces: `g5_fuzz.sh ref <moves|surf> <a> <b>` (noble; writes the scenarios of those indexes to `$KC_WORK/out/scn` with `kc_fuzz_<family>.py --seeds <a>-<b> --out`, then `sh host/tools/kc_ref/kc_fuzz_ref.sh <family> <a> <b> $KC_WORK/out/ref` and passes its lines through; `kc_run` of G.10 reads `out/scn` and, for `surf`, `out/ref/pi/<id>`) and `g5_fuzz.sh det <family>` (`kc_fuzz_ref.sh <family> 1 20` into `$KC_WORK/out/a` and `.../b`, passing the 40 `RESULT` lines through as `detres a <RESULT line>` and `detres b <RESULT line>`, then per id `det <id> rc=<n> tag=<first [FAIL: <tag>] of kc_cmp compare --ref a/<id> --got b/<id> --channels m,t,s | -> pass=<yes|no>`, where `pass=yes` only when the last output line starts `kc_cmp: PASS channels=m,t,s classes=`; a `kc_cmp` that exits 3 or 4 (malformed input, a channel file on one side only, a missing `b/<id>` because the second reference run failed) prints no `[FAIL: <tag>]` line, so its `rc` and `pass` are the only evidence); `gx_judge_fzref <files...>` (pure; reads every `RESULT` line, distinct ids against `GX_PROGRAMS` (1000): `g5 fuzz reference: 1000 programs, 0 failed [ok]`, for `surf` `g7 fuzz reference: 1000 programs, 1000 homes, 0 failed [ok]`; FAIL `g5 fuzz <id> [FAIL: reference ended <end>]` for a non-zero `rc` or an `end` other than `eof_restart`, `[FAIL: <id> has no home]` for `pi=-` in `surf`, `[FAIL: <k> programs, expected 1000]`); `gx_judge_fzdet <file>` (`g5 fuzz determinism: 20 programs rerun, equal on m t s [ok]` only when all of these hold: all 40 `detres` lines (distinct run and id) are `rc=0` with `end=eof_restart`, and each of 20 distinct ids has `det <id> rc=0 tag=- pass=yes`; FAIL texts in this order per id: `[FAIL: fuzz determinism run <a|b> <id> ended <end> rc=<n>]`, `[FAIL: fuzz determinism <id> <tag>]` for a tag, `[FAIL: fuzz determinism <id> exit <n>]` for an `rc` other than 0 without a tag, `[FAIL: fuzz determinism <id> no pass line]` for `rc=0 pass=no`; the first per-id FAIL line ends the judge (return 1) and no count line follows it; `[FAIL: fuzz determinism <k> of 20 programs compared]` is printed only when no per-id FAIL line was printed and fewer than 20 distinct ids passed all of it (an id is missing); a program is never counted as compared and equal on a missing verdict); `gx_fuzz_ref` (the nine noble jobs side by side, `--cpus 2 --time 20 --sync host/tools/kc_gate`: shard k covers indexes 125k+1 to 125k+125).
- [ ] **Step 1: write the failing fixtures** (12 checks, the determinism files holding 40 `detres` lines and 20 `det ... pass=yes` lines in the ok case; canned files hold 1000 `RESULT fm<nnnn> rc=0 end=eof_restart ms=660 pi=-` lines for the ok case, written by a `seq` loop in the fixture, and short ones otherwise):
```bash
gxw "fz ref ok" "g5 fuzz reference: 1000 programs, 0 failed [ok]" gx_judge_fzref "$T/gx.fz.ok"
gxw "fz ref ended" "g5 fuzz fm0007 [FAIL: reference ended error_exit]" ...        # one line rc=3 end=error_exit; "-" when no end
gxw "fz ref short" "g5 fuzz [FAIL: 999 programs, expected 1000]" ...               # a repeated id does not count twice
GXE="GX_FUZZ=surf GX_TAG=g7" gxw "fz surf ok" "g7 fuzz reference: 1000 programs, 1000 homes, 0 failed [ok]" gx_judge_fzref "$T/gx.fs.ok"   # pi=ok on every line
GXE="GX_FUZZ=surf GX_TAG=g7" gxw "fz surf no home" "g7 fuzz fs0003 [FAIL: fs0003 has no home]" ...         # pi=-
gxw "fz det ok" "g5 fuzz determinism: 20 programs rerun, equal on m t s [ok]" gx_judge_fzdet "$T/gx.det.ok"
gxw "fz det tag" "g5 fuzz [FAIL: fuzz determinism fm0004 S status]" ...
gxw "fz det short" "g5 fuzz [FAIL: fuzz determinism 19 of 20 programs compared]" ...   # the lines of one id are absent: no per-id FAIL line precedes the count line
gxw "fz det exit 4 no tag" "g5 fuzz [FAIL: fuzz determinism fm0004 exit 4]" ...       # det fm0004 rc=4 tag=- pass=no: a kc_cmp exit with no FAIL tag
gxw "fz det missing second dir" "g5 fuzz [FAIL: fuzz determinism fm0009 exit 4]" ...  # the second reference run of fm0009 failed: detres b fm0009 rc=3 end=error_exit is reported first as the next fixture; here only the det line (rc=4) is canned
gxw "fz det no pass line" "g5 fuzz [FAIL: fuzz determinism fm0004 no pass line]" ...   # det fm0004 rc=0 tag=- pass=no
gxw "fz det reference run" "g5 fuzz [FAIL: fuzz determinism run b fm0009 ended error_exit rc=3]" ...   # detres b fm0009 rc=3 end=error_exit
```
(the surf fixtures need `GXG=7` to find `g7_tab`: they are written now and pass once G.14 defines `g7_tab`; until then `gxt` falls back to setting `GX_FUZZ=surf GX_TAG=g7` by hand in the fixture, so G.9 does not wait for G.14). Run: expected `gate tests: FAIL: gx fz ref ok: got ''`.
- [ ] **Step 2: implement** (the helper is `g7c_run.sh` of F7 made permanent only through `kc_fuzz_ref.sh`; this script adds the scenario directory and the determinism mode; the judges take the family from `GX_FUZZ`).
- [ ] **Step 3: run** the fixtures (`gate tests: ok`); `sh -n host/tools/kc_gate/g5_fuzz.sh`; live (HO-0 suffices, no core): `KN --name s2-p4-gate-meas-fz --cpus 2 --time 20 --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g5_fuzz.sh ref moves 1 3"` prints three `RESULT fm... rc=0 end=eof_restart ... pi=-` lines and `TOTAL`; `... det moves` prints 40 `detres` lines (`rc=0 end=eof_restart`) and 20 `det <id> rc=0 tag=- pass=yes` lines.
- [ ] **Step 4: commit** `kc: plan 3 G.9 G5 fuzz helper, reference shards and determinism`.

### Task G.10: Stage 8 `fuzz`, part 2: the kc_run batch, the compare shards and the stage (B)

**Files:**
- Modify: `host/tools/kc_gate/g5_lib.sh` (`gx_judge_fzrun`, `gx_judge_fzcmp`, `gx_fuzz`), `host/tools/kc_gate/g5.sh` (`stage_G5_fuzz`), `host/tools/kc_gate/test_gate.sh`

**Interfaces:**
- Consumes: contract 8.2 row 8 (the five steps, the evidence rule G9, FAIL texts), 8.3 (the `surf` homes), 2.4 (`${GP}g5-fzrun0` to `3` on `jogelab-vm` with 250 programs each, `${GP}g5-fzcmp0` to `3` in noble); G.6's `g5_run.sh` (`one` and `shard` modes), G.4's `g5_cmp.sh --all --ref-root`, G.9's `gx_fuzz_ref`.
- Produces: `gx_judge_fzrun <files...>` (`g5 fuzz run: 1000 programs [ok]`; FAIL `g5 fuzz <id> [FAIL: kc_run exit <n>: <first line>]`, `g5 fuzz <id> [FAIL: ended <end>, expected eof_restart]`, `[FAIL: <k> programs ran, expected 1000]`); `gx_judge_fzcmp <files...>` (each id through `gx_judge_cmp_id ... fz`, the first failing id's line, then `g5 fuzz compare: 1000 of 1000 programs equal [ok]` or `g5 fuzz compare [FAIL: fuzz compare <k> of 1000 programs equal]`; the `kc_cmp` lines of passing ids are not printed in this stage); `stage_G5_fuzz` (`gx_need HO-B fuzz`; step 1 `gx_fuzz_ref` and its judges; step 3 four `kc_jt` jobs `${GP}g5-fzrun<j>` on `jogelab-vm`, each with target `kc_run` (`gx_jt jogelab-vm ${GP}g5-fzrun<j> kc_run "<run string>"`), over the shards 2j and 2j+1: `sh \$HOSTSRC/tools/kc_gate/g5_run.sh ./kc_run $GX_FZOUT $GX_INPUTS - m,t,s one $GX_PI/fuzz <scn dir of shard 2j> <scn dir of shard 2j+1>` (`shard` mode and `-` for the home of `surf`); step 4 four noble jobs `${GP}g5-fzcmp<j>`: `g5_cmp.sh --no-k --all --ref-root <ref dir of shard 2j> --ref-root <ref dir of shard 2j+1> --got-root $GX_FZOUT --channels m,t,s --gate G5 --sobj toolhead,gcode_move,extruder`, which makes `--all` honour `--sobj` for ids without a colon). For `surf` (G7) the `--ref-root` of a shard is its `out/ref` directory, which also holds `pi/` with one home per id (5.6): `--all` skips it because it holds no `s.jsonl` (G.4), so `gx_judge_fzcmp` still counts 1000 programs (no fixture: the skip lives in the helper script, and G.14 Step 3 checks the roots in a dry run).
- [ ] **Step 1: write the failing fixtures** (7 checks, `PROGRAMS` overridden to 2 through `GXP=2` so that the canned files stay short):
```bash
GXP=2 gxw "fz run ok" "g5 fuzz run: 2 programs [ok]" gx_judge_fzrun "$T/gx.fr.ok"
GXP=2 gxw "fz run exit" "g5 fuzz fm0002 [FAIL: kc_run exit 4: MotionReport.shutdown: plan 4]" ...
GXP=2 gxw "fz run ended" "g5 fuzz fm0002 [FAIL: ended error_exit, expected eof_restart]" ...
GXP=2 gxw "fz cmp ok" "g5 fuzz compare: 2 of 2 programs equal [ok]" gx_judge_fzcmp "$T/gx.fc.ok"
GXP=2 gxw "fz cmp tag" "kc_cmp s [FAIL: S status]
g5 fuzz fm0002 [FAIL: S status]
g5 fuzz compare [FAIL: fuzz compare 1 of 2 programs equal]" ...
GXP=2 gxw "fz cmp n0" "g5 fuzz fm0002 [FAIL: t n=0]
g5 fuzz compare [FAIL: fuzz compare 1 of 2 programs equal]" ...
GXP=2 gxw "fz cmp end" "g5 fuzz fm0002 [FAIL: end error_exit, reference eof_restart]
g5 fuzz compare [FAIL: fuzz compare 1 of 2 programs equal]" ...
```
(the compare blocks use G.4's format; the fixtures reuse its builder). Run: expected `gate tests: FAIL: gx fz run ok: got ''`.
- [ ] **Step 2: implement**; `stage_G5_fuzz` runs the steps in the order of the row and stops at the first stage line that is a FAIL; under `DRY` it prints every command (nine reference jobs, four run jobs, four compare jobs) and no `[FAIL`.
- [ ] **Step 3: run** the fixtures (`gate tests: ok`); `KG G5 --track p4 --branch --dry-run --only 8 | command grep -c -e '--name '` prints `17` (the determinism job is one of the nine; on a branch without HO-B the dry run first prints `g5 fuzz would be partial: needs HO-B [info]` and still prints all 17 commands, G.1's DRY rule for `gx_need`); with HO-B in the history, measure on one shard: `KG G5 --track p4 --only 8` (first live run; the wall time goes into the as-built note).
- [ ] **Step 4: commit** `kc: plan 3 G.10 G5 stage fuzz`.

### Task G.11: Gate B branch run (B-SET COMPLETE: the controller can merge `s4-gate` before HO-B)

**Files:**
- Modify: none (verification; a defect is fixed in the owning file with a fixture)

**Interfaces:**
- Consumes: G.6 to G.10; contract 8.4 (`run compare fuzz sanitizers` are partial until HO-B), 2.2 (gate B before HO-B).
- Produces: the evidence that all eleven G5 stages are written.
- [ ] **Step 1: run on the clean committed tree** `bash host/tools/kc_gate/test_gate.sh` (last line `gate tests: ok (<n> checks)`).
- [ ] **Step 2: run** `KG G5 --track p4 --branch`; expected without HO-B: stages 1 to 4 and 10, 11 `[ok]`, the unit part of stage 9 `[ok]`, and partial notes `g5 ckpt needs HO-A` (or the two ckpt lines once HO-A is in), `g5 run needs HO-B`, `g5 compare needs HO-B`, `g5 fuzz needs HO-B`, `g5 san run needs HO-B`, last `GATE G5: PASS (partial: ...)`; with HO-B in the history the same command ends `GATE G5: PASS` and prints every line of contract 8.2 once. Any `[FAIL` stops the task.
- [ ] **Step 3: run** `KC_IDS=m01,m02 KG G5 --track p4 --branch --only 6,7`; expected `g5 run: ids restricted to m01,m02 (branch run, not a verdict) [ok]` and `g5 compare: 2 of 2 scenarios equal [ok]` (with HO-B in the history).
- [ ] **Step 4: commit** nothing unless a fix was needed (`kc: plan 3 G.11 gate B fixes`).

### Task G.12: `g6.sh`: its table, wrappers, the T-class check and the literal pins (C)

**Files:**
- Modify: `host/tools/kc_gate/g6.sh` (the T0.12 stub: the file is this track's from HO-0)
- Modify: `host/tools/kc_gate/g5_lib.sh` (the T-class rule in `gx_judge_cmp_id`), `host/tools/kc_gate/test_gate.sh`

**Interfaces:**
- Consumes: contract 8.3 (G6 paragraph), 6.3, D31, 8.1 table (G6 column), 8.4 (G6 partial rows), G.1 to G.10 (every judge and helper is generic through `gx_set 6`).
- Produces: `g6_tab` (`GX_IDS` `h01`..`h10`, `GX_SOBJ` `toolhead,gcode_move,extruder,query_endstops`, `GX_OVR` `h07:probe h08:probe h09:probe h10:probe`, `GX_GROUPS` the G5 tokens plus `p4hom`, `GX_CANARY` `h01:query_endstops:idle_timeout`, `GX_SAN_IDS` `h01 h07`, `GX_FUZZ` `-`, `GX_NEED` `HO-B`, `GX_TCLASS` 1, `GX_HOMES` 0); the stage functions `stage_G6_inputs build unit pi run compare sanitizers` as one-line wrappers (`gx_set 6; gx_<stage>`, with one exception: `stage_G6_sanitizers` is `gx_set 6; gx_san`, G.8's name), `stage_G6_paths`/`old` untouched (the shared stages); `gx_judge_cmp_id` with `GX_TCLASS` = 1: every `T<n>` class of `refcls` must have a printed line `kc_cmp m T<n> <c>/<c> [ok]`, else `g6 compare <id> [FAIL: <id> no T class]` (checked after the verdict line).
- [ ] **Step 1: write the failing fixtures** (the literal pins of 8.3, the lists spelled out, the table pins `GX_IDS`, `GX_CANARY` and `GX_NEED` (the G5 ones are G.1's) and the T-class cases; 18 checks):
```bash
GXG=6 gxw "g6 default list" "toolhead,gcode_move,extruder,query_endstops" gx_sobj h01
GXG=6 gxw "g6 probe list" "toolhead,gcode_move,extruder,query_endstops,probe" gx_sobj h07   # h08, h09, h10 the same: three more calls
GXG=6 gxw "g6 no other override" "h07 h08 h09 h10" gxdiff
GXG=6 gxw "g6 groups" "p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom" gxv GX_GROUPS
GXG=6 gxw "g6 pi line" "g6 pi: 10 private homes built [ok]" gx_judge_pi "$T/gx.pi6.ok" 10        # ten pi lines
GXG=6 gxw "g6 T class ok" "<lines>
g6 compare h01 [ok]" gx_judge_cmp_id "$T/gx.t.ok" h01 scn          # refcls h01 C,S,T1,T2 and the lines kc_cmp m T1 30/30 [ok], kc_cmp m T2 3/3 [ok]
GXG=6 gxw "g6 T class missing" "<lines>
g6 compare h01 [FAIL: h01 no T class]" ...                           # the line of T2 is absent
GXG=6 gxw "g6 compare line" "g6 compare: 2 of 2 scenarios equal [ok]" ...     # GXN=2 and a two-id canned file
GXG=6 gxw "g6 canary line" "g6 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]" gx_judge_canary "$T/gx.can6.ok"
GXG=6 gxw "g6 san ids" "h01 h07" gxv GX_SAN_IDS
GXG=6 gxw "g6 ids" "h01 h02 h03 h04 h05 h06 h07 h08 h09 h10" gxv GX_IDS
GXG=6 gxw "g6 canary" "h01:query_endstops:idle_timeout" gxv GX_CANARY
GXG=6 gxw "g6 need" "HO-B" gxv GX_NEED
GXG=6 gxw "g6 branch needs" "partial note: g6 run needs HO-B (cross-track stage not run on a branch) [ok]" gxb s4-hom gx_need HO-B run
GXG=6 gxw "g6 unit partial" "partial note: g6 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom (cross-track stage not run on a branch) [ok]" ...   # on s4-gate: only p4t0 judged
```
Run: expected `gate tests: FAIL: gx g6 default list: got ''`.
- [ ] **Step 2: implement** `g6.sh` (header comment naming the stages and `. host/tools/kc_gate/g5_lib.sh`) and the T-class rule (an awk over the block, comparing the `T<n>` words of `refcls` with the lines of the block).
- [ ] **Step 3: run** the fixtures (`gate tests: ok`); `KG G6 --track p4 --branch --dry-run` lists `1:inputs 2:build 3:unit 4:pi 5:run 6:compare 7:sanitizers 8:paths 9:old` (the `want_list` line of T0.12) and every command carries a `g6-` job name; live (HO-0 suffices for 1 to 4 and the canary): `KG G6 --track p4 --branch --only 1,2,3,4` ends with `g6 inputs: 74 scenarios [ok]` (no fuzz line), `g6 pi: 10 private homes built [ok]`.
- [ ] **Step 4: commit** `kc: plan 3 G.12 gate G6 script`.

### Task G.13: Gate C branch run (C-SET COMPLETE: the controller can merge `s4-gate` before HO-C)

**Files:**
- Modify: none (verification)

**Interfaces:**
- Consumes: G.12; contract 8.3, 8.4, 2.2 (gate C before HO-C).
- Produces: the evidence that `g6.sh` is written.
- [ ] **Step 1: run on the clean committed tree** `bash host/tools/kc_gate/test_gate.sh` (`gate tests: ok (<n> checks)`) and the real command on the real scripts directory: `bash host/tools/kc_gate.sh all --dry-run | command grep -c '^=== stage '` (`83`), the `^=== gate ` count (`9`) and the `^GATE .*: FAIL` count (`0`); every stage function of `g6.sh` returns 0 under `--dry-run` (G.1's DRY rule), also `G6 --track p4 --branch --dry-run --only 5,6,7`, which prints the `would be partial` `[info]` lines of the stages that need HO-B and their commands.
- [ ] **Step 2: run** `KG G6 --track p4 --branch`; expected without HO-B: stages 1 to 4, 8 and 9 `[ok]`, the unit part of stage 7 `[ok]`, partial notes `g6 run needs HO-B`, `g6 compare needs HO-B`, `g6 san run needs HO-B`, last `GATE G6: PASS (partial: ...)`. Run it before HO-B is merged into `s4-gate` (overview step 9): `s4-gate` never holds `hom`'s code (`G28`, the probe bodies), so with HO-B in its history the stages 5-7 would run `h01`-`h10` against shells and fail; if HO-B is already in, run `KG G6 --track p4 --branch --only 1,2,3,4,8,9` instead (last line `gate: stages 1,2,3,4,8,9 done (partial run, no verdict)`; contract 8.4: a branch without the owning track's code keeps those stages out by hand, `KC_IDS` is no substitute). The full-run lines of G6 (`g6 compare: 10 of 10 scenarios equal [ok]`, `g6 san run h01 [ok]` ...) are produced only on `s4-hom` (H.15 Step 5) and on the merged tree. Any `[FAIL` stops the task.
- [ ] **Step 3: commit** nothing unless a fix was needed (`kc: plan 3 G.13 gate C fixes`).

### Task G.14: `g7.sh`: its table, wrappers, the surface fuzz variants and the literal pins (D)

**Files:**
- Modify: `host/tools/kc_gate/g7.sh` (the T0.12 stub: the file is this track's from HO-0)
- Modify: `host/tools/kc_gate/test_gate.sh`

**Interfaces:**
- Consumes: contract 8.3 (G7 paragraph), 6.4, 5.6 (the homes `<shard>/pi/<id>`, the `pi=-` rule), D28, D31, 8.4 (G7 partial rows: `run compare fuzz sanitizers` need HO-C), G.9 and G.10 (generic through `GX_FUZZ`).
- Produces: `g7_tab` (`GX_IDS` `p01`..`p12`, `GX_SOBJ` `toolhead,gcode_move,extruder,bed_mesh`, `GX_OVR` `p01:probe p09:cfg p12:exclude_object`, `GX_GROUPS` all twelve tokens, `GX_CANARY` `p03:bed_mesh:idle_timeout`, `GX_SAN_IDS` `p03 p09`, `GX_FUZZ` `surf`, `GX_NEED` `HO-C`, `GX_TCLASS` 0, `GX_HOMES` 0); `stage_G7_inputs build unit pi run compare fuzz sanitizers` wrappers (`gx_set 7; gx_<stage>`, except `stage_G7_sanitizers`, which is `gx_set 7; gx_san`); the `surf` fuzz stage: the kc_run jobs use the `shard` home mode, the reference stage keeps `<shard>/pi/<id>` (`pi=ok` lines), and the lines are the `g7` ones of 8.3.
- [ ] **Step 1: write the failing fixtures** (18 checks: the 14 below, the first being one loop with one `pass()`, and the four table pins at their end):
```bash
for p in p02 p03 p04 p05 p06 p07 p08 p10 p11; do out=$(GXG=7 gxt gx_sobj $p 2>&1); [ "$out" = "toolhead,gcode_move,extruder,bed_mesh" ] || die "gx g7 default list: got '$out'"; done; pass   # one check over the nine ids without an override
GXG=7 gxw "g7 p01" "toolhead,gcode_move,extruder,bed_mesh,probe" gx_sobj p01
GXG=7 gxw "g7 p09" "toolhead,gcode_move,extruder,bed_mesh,cfg" gx_sobj p09
GXG=7 gxw "g7 p12" "toolhead,gcode_move,extruder,bed_mesh,exclude_object" gx_sobj p12
GXG=7 gxw "g7 overrides" "p01 p09 p12" gxdiff
GXG=7 gxw "g7 groups" "p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom p4msh" gxv GX_GROUPS
GXG=7 gxw "g7 inputs surf" "g7 inputs: 2 scenarios [ok]
g7 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g7 inputs: 2 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]
g7 inputs: fuzz surf: 1000 seeds, generator deterministic [ok]
g7 inputs: fuzz surf: 5 dropped seeds match the pin [ok]" gx_judge_inputs "$T/gx.in7.ok" surf    # pins KC_FUZZ_DROPPED_SURF_N=5 and _SHA
GXG=7 gxw "g7 inputs dropped" "g7 inputs [FAIL: dropped seeds changed after Task 0]" ...
GXG=7 gxw "g7 pi line" "g7 pi: 12 private homes built [ok]" gx_judge_pi "$T/gx.pi7.ok" 12
GXG=7 gxw "g7 fuzz run" "g7 fuzz run: 1000 programs [ok]" ...
GXG=7 gxw "g7 fuzz compare" "g7 fuzz compare: 1000 of 1000 programs equal [ok]" ...
GXG=7 gxw "g7 fuzz determinism" "g7 fuzz determinism: 20 programs rerun, equal on m t s [ok]" ...
GXG=7 gxw "g7 canary line" "g7 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]" ...
GXG=7 gxw "g7 needs HO-C" "partial note: g7 fuzz needs HO-C (cross-track stage not run on a branch) [ok]" gxb s4-msh gx_need HO-C fuzz
GXG=7 gxw "g7 san ids" "p03 p09" gxv GX_SAN_IDS
GXG=7 gxw "g7 canary" "p03:bed_mesh:idle_timeout" gxv GX_CANARY
GXG=7 gxw "g7 ids" "p01 p02 p03 p04 p05 p06 p07 p08 p09 p10 p11 p12" gxv GX_IDS
GXG=7 gxw "g7 homes" "0" gxv GX_HOMES
```
Run: expected `gate tests: FAIL: gx g7 default list: got ''`.
- [ ] **Step 2: implement** `g7_tab` and the wrappers in `g7.sh` (the `surf` code paths already exist in G.3, G.9 and G.10 behind `GX_FUZZ`; the `surf` dropped-seed line comes from `kc_fuzz_dropped_check surf` called with its output discarded, as G.3 Step 2 says; the fuzz stage passes the `shard` home mode, whose directories are `$GX_CL/work/${GP}g7-fz<k>/out/scn`).
- [ ] **Step 3: run** the fixtures (`gate tests: ok`); `KG G7 --track p4 --branch --dry-run` lists `1:inputs 2:build 3:unit 4:pi 5:run 6:compare 7:fuzz 8:sanitizers 9:paths 10:old` and prints no single-quote FAIL; the surf reference directories are passed as compare roots (G.4, G.10): `KG G7 --track p4 --branch --dry-run --only 7 | command grep -e 'g7-fzcmp' | command grep -c -e '--ref-root [^ ]*g7-fz[0-7]/out/ref --ref-root [^ ]*g7-fz[0-7]/out/ref'` prints `4` and `KG G7 --track p4 --branch --dry-run --only 7 | command grep -c -e '--ref-root [^ ]*/pi'` prints `0`; live: `KG G7 --track p4 --branch --only 1,2,4` ends `g7 inputs: fuzz surf: 1000 seeds, generator deterministic [ok]` and `g7 pi: 12 private homes built [ok]`.
- [ ] **Step 4: commit** `kc: plan 3 G.14 gate G7 script`.

### Task G.15: Gate D branch run (D-SET COMPLETE: the controller can merge `s4-gate` before HO-D)

**Files:**
- Modify: none (verification)

**Interfaces:**
- Consumes: G.14; contract 8.3, 8.4, 2.2 (gate D before HO-D).
- Produces: the evidence that `g7.sh` is written.
- [ ] **Step 1: run on the clean committed tree** `bash host/tools/kc_gate/test_gate.sh` and the real command on the real scripts directory: `bash host/tools/kc_gate.sh all --dry-run` with `^=== stage ` count `83`, `^=== gate ` count `9` and `^GATE .*: FAIL` count `0` (every stage function of `g7.sh` returns 0 under `--dry-run`, G.1's DRY rule).
- [ ] **Step 2: run** `KG G7 --track p4 --branch`; expected without HO-C: stages 1 to 4, 9 and 10 `[ok]`, the unit part of stage 8 `[ok]`, partial notes `g7 run needs HO-C`, `g7 compare needs HO-C`, `g7 fuzz needs HO-C`, `g7 san run needs HO-C`, last `GATE G7: PASS (partial: ...)`. Run it before HO-C is merged into `s4-gate` (overview step 10): `s4-gate` never holds `msh`'s code (bed_mesh), so with HO-C in its history the stages 5-8 would run `p01`-`p12` and the `fs` programs against shells and fail; if HO-C is already in, run `KG G7 --track p4 --branch --only 1,2,3,4,9,10` instead (last line `gate: stages 1,2,3,4,9,10 done (partial run, no verdict)`; contract 8.4). The full-run lines of G7 (`g7 compare: 12 of 12 scenarios equal [ok]` and the four `g7 fuzz` lines) are produced only on `s4-msh` (B.22 Step 4) and on the merged tree. Any `[FAIL` stops the task.
- [ ] **Step 3: commit** nothing unless a fix was needed (`kc: plan 3 G.15 gate D fixes`).

### Task G.16: Merge-readiness check, the as-built note and G7 on the merged tree

**Files:**
- Create: `docs/dev/kc-as-built-p4-gate.md`

**Interfaces:**
- Consumes: contract 2.1 (last paragraph), 8.4, 2.2 (milestone D), 3.5 (the note); every task above.
- Produces: the note (frozen interfaces: the `gx_*` names and the labelled helper lines of G.3, G.4, G.6, G.7, G.9; measured numbers; deviations).
- [ ] **Step 1: run on the clean committed tree** `bash host/tools/kc_gate/test_gate.sh` (last line `gate tests: ok (<n> checks)`), `bash host/tools/kc_check_paths.sh` (last line starts `kc_check_paths: ok`), `bash host/tools/kc_gate.sh all --dry-run | command grep -c '^=== stage '` (`83`), `... | command grep -c '^=== gate '` (`9`) and `... | command grep -c '^GATE .*: FAIL'` (`0`): the real command on the real scripts directory, with every stage function of `g5.sh`, `g6.sh` and `g7.sh` returning 0 under `--dry-run` (G.1's DRY rule).
- [ ] **Step 2: run** `KG G5 --track p4 --branch`, `KG G6 --track p4 --branch` and `KG G7 --track p4 --branch`; expected for each: no `[FAIL`, stages `paths` and `old` `[ok]`, last line `GATE G<n>: PASS (partial: ...)` whose notes are exactly those of contract 8.4 for the hand-offs not yet in the history of `s4-gate`: G5 `g5 ckpt needs HO-A` and `g5 run`, `g5 compare`, `g5 fuzz`, `g5 san run` `needs HO-B`; G6 `g6 run`, `g6 compare`, `g6 san run` `needs HO-B`; G7 `g7 run`, `g7 compare`, `g7 fuzz`, `g7 san run` `needs HO-C`; in every gate `<g> unit needs <the tokens of the other tracks>`; with HO-A and HO-B in the history G5 runs those stages in full (its code is complete at HO-B). G6 and G7 on `s4-gate` follow G.13 Step 2 and G.15 Step 2: once HO-B (G6) or HO-C (G7) is in the history of `s4-gate`, which never holds `hom`'s or `msh`'s code, run `KG G6 --track p4 --branch --only 1,2,3,4,8,9` and `KG G7 --track p4 --branch --only 1,2,3,4,9,10` instead (contract 8.4); their full-run lines come from `s4-hom`, `s4-msh` and the merged tree (Step 5).
- [ ] **Step 3: write the note** with: the frozen interfaces; the measured numbers (the fixture count `<n>`, the unit count per group of the last run, `g5 ckpt` rows `t=<n>` and its class list `L`, `g5 compare k` counts of the three gates, wall time of the fuzz stage and of each gate, the data size of a G5 run); the deviations and the contract questions this plan settled: T of `g5 unit total` counts only the gate's own tokens (the executable also holds the later gates' tests); `g6`/`g7` repeat the sanitizer unit part; `${GP}g5-ckptcmp` and `g5_fuzz.sh` are additions; the unlisted FAIL rows (`<k> programs, expected 1000`, `KC_IDS names <id>`, `san run <id>: no plain run output`, `[FAIL: unit <token>: exit <rc>: <last line>]` (G.2), `g5 pi [FAIL: <k> of <n> private homes built]` (G.3), `g5 compare [FAIL: <k> of <N> scenarios equal]` (G.7), `g5 fuzz <id> [FAIL: virtual_end <a>, reference <b>]` (the fuzz mode of `gx_judge_cmp_id`, G.4 and G.10)); `KC_IDS` off a branch prints an `[info]` line; the `gx_*` helpers and judges (`gx_ran`, `gx_nj`, `gx_check_names`, `gx_judge_group`, `gx_judge_inputs`, `gx_judge_pi`, `gx_judge_cmp_id`, `gx_judge_run`, `gx_judge_canary`, `gx_judge_san_*`) are a renamed copy of `g4.sh:52-110` and the `g4_judge_*` functions, about 400 duplicated lines, accepted because plan 3 does not edit plan 2's `g4.sh`; the parked `g4_judge_*` minor of the deferred list is the place where a later plan merges the two copies.
- [ ] **Step 4: commit** `kc: plan 3 G.16 gate track as-built note` (after `bash host/tools/kc_check_paths.sh`); then, because this docs-only commit follows the Step 2 verdicts (Global Constraints), rerun only the `paths` stages: `KG G5 --track p4 --branch --only 10`, `KG G6 --track p4 --branch --only 8` and `KG G7 --track p4 --branch --only 9`: each `paths` line is `[ok]`, each `paths head <sha> [ok]` line names this commit (`git rev-parse HEAD`), and each run ends `gate: stages <n> done (partial run, no verdict)`.
- [ ] **Step 5: after HO-D** (the controller has merged every track into `stage2-core` and `stage2-core` into `s4-gate`; the gate run itself is the controller's merged-tree verdict, so this step only drives and records it): in `/home/joseph/klipper-esp32-full/wt-stage2` run `bash host/tools/kc_gate.sh G7 --track m`; expected every line of contract 8.3's G7 paragraph and last `GATE G7: PASS` with no partial note; append the measured `g7 fuzz` wall time, the `g7 compare k` count and the final `<n> checks` of `test_gate.sh` to the note in `wt-s4-gate` and commit it there (`kc: plan 3 G.16 G7 merged-tree numbers`, local only; the controller merges it before the final `all` run: this commit lands on `s4-gate` after gate D was merged, and M.2 Step 1 merges it, its `git merge-base --is-ancestor` test seeing the later tip).
