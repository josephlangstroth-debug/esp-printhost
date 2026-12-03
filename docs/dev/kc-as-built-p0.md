# Stage 2 kc: as built, plan 1 (T0 and P0)

Seed written by Task T0.3; Task P0 fills `## Measured numbers`, `## Seam spike` and `## Q8 tree hashes`, and adds to the other two
sections. The binding text is the plan 1 contract (`docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md`) and its last section
"Changes after the plan authors"; this file records what the code does where the contract left a choice.

## Frozen interfaces (T0)

T0 is frozen once it is merged: the four tracks P0, P1, P2 and P10 add fragments and gate scripts only.

**CMake (`host/cmake/kc.cmake`, `host/cmake/kc/*.cmake`)**
- `kc_apply_flags(<tgt>)` (include dir, `-O2 -ffp-contract=off -fno-fast-math`, sanitizer and coverage options; appends to no list),
  `kc_target(<tgt>)`, `kc_test_exe(<name> DIR <dir> LIBS <libs...>)` (DIR relative to `host/`, globs `test_*.cpp`, links `kc_testmain`),
  `kc_tool_exe(<name> SOURCES <files...> LIBS <libs...>)`; the last two append to `KC_OWN_TARGETS` and `KC_ALL_TARGETS` themselves
  (`kc_test_exe` also to `KC_TEST_EXES`) and add `third_party` as a SYSTEM include directory.
- Library `kc_testmain`, INTERFACE library `ph_kc`, custom target `kc_tests` (depends on `KC_ALL_TARGETS`); options `KC_SANITIZE`,
  `KC_COVERAGE`, `KC_CHELPER_LTO`. Executable `kc_t0_tests` (unit prefix `t0_`, 6 tests).
- Test registry (`host/test/kc/kctest.h`, `main.cpp`): macros `KC_TEST KC_SKIP KC_CHECK_EQ KC_CHECK_BITS_EQ`; `kct::vector_dir`,
  `golden_dir`, `ref_dir`, `tape_dir`, `show`, `read_jsonl`, `eq`. Exit 0 with last line `<n> passed, 0 failed, 0 skipped`; 77 when a test
  skipped (a failure in every gate); 2 for a filter that matches nothing.
- `host/tools/kc_gen_dict.py <dictionary file> [--out host/test/kc/golden/skr2_dict.h]`: exit 0 / 2 usage / 3 bad dictionary.

**Path guard (`host/tools/kc_check_paths.sh`)**
- Check letters a..j are the spec guards 5.11-1..10; every failure line is `kc_check_paths: FAIL (<letter>: <what>)`; stub lines are
  `stub: <what>`; the last line is `kc_check_paths: ok (10 checks, <n> stubs)` with `n = 3 - [host/test/kc/refs.sha256 exists] -
  [host/tools/kc_num/numerics_lint.py exists]` (3 on the T0 tree); `--print-protected` writes the protected manifest. Base commit:
  `host/tools/kc_base_commit`.

**Gate dispatcher (`host/tools/kc_gate.sh`, `host/tools/kc_gate/lib.sh`)**
- `kc_gate.sh G0|G1|G2|G3|GCH|all [--track p0|p1|p2|p10|m] [--branch] [--dry-run] [--force] [--only N[,N...]]`. Default prefix by track:
  `s2-p0-` (the default track), `s2-p1-`, `s2-p2-`, `s2-p10-`, `s2-m-`; `GATE_PREFIX` overrides. The dispatcher exports `GATE_PREFIX` and `GP`
  and `JOGELAB_NODE` (default `jogewindows`). Output: `=== gate <G>`, `=== stage <n>: <name>`, table lines ending `[ok]` or
  `[FAIL: <criterion>]`, last line `GATE <id>: PASS` / `GATE <id>: PASS (partial: <notes>)` / `GATE <id>: FAIL (<stage>)`; `--only` ends
  `gate: stages <list> done (partial run, no verdict)`; `--dry-run` ends `gate: dry run, nothing executed`; `all` ends `GATE all: PASS`.
  Exit 0 pass, 1 fail, 2 usage (an unknown gate, `--branch` with `--track m` or `all`, a bad `--only`).
- Stage protocol: `lib.sh` holds `KC_STAGES_<G>` (the names in contract 5.4 order, `KC_STAGES_G0`, `_G1`, `_G2`, `_G3`, `_GCH`); a gate script
  `host/tools/kc_gate/<g0|g1|g2|g3|gchip>.sh` defines `stage_<G>_<name>` (for example `stage_G0_inputs`, `stage_GCH_qemu`) for each stage
  except the shared `paths` and `old`; a stage passes iff it returns 0, prints at least one line ending `[ok]` (a `kc_partial` note counts)
  and prints no `[FAIL`; a missing function prints `[FAIL: stage not implemented]` (under `--dry-run` it prints a note and no verdict). The
  run stops at the first failing stage.
- Helpers: `kc_run <cmd...>`; `kc_jt <name> "<targets>" "<cmd>" [<outfile>]` (node from the environment, CPUS and MEM from the contract 6.3
  table unless both `JOGELAB_CPUS` and `JOGELAB_MEM` are set in the call's environment; a run string with a single quote is refused);
  `kc_noble <args...>`; `kc_partial "<what>"`. Shared stages: `kc_stage_paths` (guard, clean tree, `paths head <sha>`, and the
  `${GP}paths-lint` cluster job once `numerics_lint.py` exists: stdout only, `--no-back`, the last stdout line must start `numerics_lint: ok`; the
  `job <id>:<STATE>` trailer of `jogelab-py.sh` is on stderr and goes to `$LOG/${GP}paths-lint.err`) and `kc_stage_old` (`${GP}old` job: ctest summary, skipped count,
  `ctest -N` total 9, the four baseline counts, `nm` check for `ph::kc`, `cc_check.sh`).
- Test knobs `KC_GATE_SCRIPTS`, `KC_GATE_SKIP_SHARED`, `KC_G2_MIN_SCENARIOS`, `KC_GCH_QEMU`, `KC_SWEEP_SCALE` are honoured only with
  `KC_GATE_TEST=1`; otherwise the dispatcher prints `gate: ignoring test knob <name>`. Every active `KC_*` variable is printed as
  `gate: override <name>=<value>` at the top.
- `host/tools/kc_gate/cc_check.sh <compile_commands.json>` (POSIX sh and awk): `-ffp-contract=off` and no `-ffast-math` on every kc object
  (`CMakeFiles/(ph_kc|kc_)*.dir`); no `-mfma`, `-march=native`, `-Ofast`, `-funsafe-math-optimizations`, `-ffp-contract=fast` anywhere; `-flto`
  only in a build directory named `lto`; last line `compile-commands: <n> kc commands [ok]`.
- Laptop self-tests: `bash host/tools/kc_gate/test_check_paths.sh` (22 mutations) and `bash host/tools/kc_gate/test_gate.sh`
  (`gate tests: ok (23 checks)`); `bash host/tools/kc_gate/test_paths_lint.sh` (stub `jogelab-py.sh`, `paths lint tests: ok (6 checks)`).

**`host/tools/kc_ref/kc_noble.sh`** (contract 5.3): `--name N [--cpus C=1] [--mem MB=3000] [--time MIN=10] [--sync PATH]...
[--fetch REMOTE_REL:LOCAL_DIR]... -- '<command>'`; work directory `/shared/home/hpc/ratos-esp/kc/work/<name>` (`src`, `pi`, `out`); environment
`KC_SRC` (copy root), `KC_WORK`, `KC_INPUTS` (falls back to the R4 kit `/shared/home/hpc/ratos-esp/s2u` while `$KC_INPUTS/venv` is absent);
`--fetch` bases are relative to `$KC_WORK`; exit code is the command's.

## Measured numbers

(Filled by Task P0.)

## Deviations from the contract

- `kc_noble.sh` fills no `pi/printer_data/config` tree; it only creates the empty private `<work>/pi` that is bound to `/home/pi`. Whoever
  needs the owner files there (`kc_ref.py`, contract 7.3) creates them inside the job.
- `kc_noble.sh` removes `<work>/src/<path>` on the cluster for a sync path that is absent in the worktree (contract: "skipped"), so a path
  deleted in the worktree does not keep working from a stale copy. A `--fetch` is also run after a failing command; the exit code stays
  the command's, and a failed fetch after a successful command exits 1.
- `kc_gate.sh all` ends with the line `GATE all: PASS` (the contract gives no id for it); a failing gate ends the run with that gate's own
  `GATE <G>: FAIL (<stage>)` line. With `--only` and `--dry-run` together the dry-run line wins.
- `kc_gate.sh` stops at the first failing stage of a gate (as `cfg_oracle/gate.sh` does) and a failing stage appends its own
  `stage <name> [FAIL: ...]` line when it returned non-zero or printed no `[ok]` line. `--force` only sets the variable `FORCE` for the gate scripts.
- `kc_jt` prints the lines after the run marker of the job output, and for a job that exits non-zero a `job <name>: exit <n> [FAIL: ...]`
  line followed by the tail of the job log, so a killed job fails its stage with a visible reason.
- The `old` stage turns the labelled lines of its run output into table lines on the laptop (`old ctest 100% tests passed [ok]`,
  `old nm ph::kc none [ok]`, `old compile-commands: <n> kc commands [ok]` ...); the job itself only echoes labelled lines, and ends with the
  `cc_check.sh` status so that a failed configure fails the job.
- `kc_scn.py` (P0.1): `title` and `cost` are required keys (every §4.3 key except `rpi_dict`, `split_test` and `expect.class_sizes`);
  unknown top-level keys are ignored; "under 4,096 bytes" is read strictly (a chunk of 4,096 bytes or more is rejected unless
  `"split_test": true`); an error line is `kc_scn: <id>: <reason>` with `<id>` the scenario's `id` (the file stem when `id` is absent or
  unreadable), exit 2 for every invalid, unreadable or badly called case; `validate` prints `kc_scn: ok (<n> scenarios)` on success;
  `list` prints the stems of every `*.json` below the directory (equal to the ids once they validate); a `file` config path is resolved
  against the repository root of the running copy. `gen-gap` sets `eof_at` to the last chunk's `at` plus the gap (13 lines of W1: 13 gaps,
  or the base `eof_at` if that is larger), rounds each `at` to nine decimals, and a CLI gap must be greater than 0 and finite.
- `setup_inputs.sh` (P0.1) keeps an existing copy of the R4 kit and of each baseline (a rerun never overwrites them; the baselines are
  made read-only), always redoes the nine symlinks, the owner and dictionary rsync and `inputs.sha256`, and in create mode prints
  `CHANGED <key>` for keys that differ from the previous `inputs.sha256`. Its jobs are `s2-p0-in-prep`, `s2-p0-in-chelper` (noble) and
  `s2-p0-in-hash` on the `x86` partition.

## Seam spike

(Filled by Task P0.)

## Q8 tree hashes

`setup_inputs.sh` (Task P0.1, run on the cluster, 2026-12-02) hashed the R4 RatOS tree (`$KC_INPUTS/ratos-configuration`, the tree that
produced the reference) and the Configurator tree `stage2-groundwork/configurator/src/configuration` (rsynced to the cluster scratch
directory `/shared/home/hpc/ratos-esp/kc/scratch/q8-configurator/` and hashed there; 919 files each):

```
ratos-tree: R4 22935b97efc0451dcce29e0d812548308b4184522f1b1f5b6802762796b1455d configurator 22935b97efc0451dcce29e0d812548308b4184522f1b1f5b6802762796b1455d [same]
```

The two trees are byte-identical (F2 1.4 left this unverified); `input:ratos-tree` in `inputs.sha256` is that hash.

Tree hash definition (`input:ratos-tree`, `input:klipper-tree`; `kc_cmp manifest` must use the same): sha256 of the listing
`<sha256>  <relative path>` of every regular file and file symlink below the directory (a symlink is hashed through the link), sorted
bytewise by relative path, no leading `./`, one line each. `input:klipper-tree` is taken over `$KC_INPUTS/klipper/klippy` as it stands in
the private copy: the nine RatOS symlinks and the prebuilt `chelper/c_helper.so` are part of it, there is no `__pycache__`.

`$KC_INPUTS/inputs.sha256` holds 17 keys: `input:owner/{printer.cfg,RatOS.cfg,ratos-variables.cfg}`, `input:ratos-tree`,
`input:klipper-tree`, `input:dict/{skr2.dict,linux.dict}`, `input:klipper/klippy/{mcu.py,klippy.py,reactor.py,serialhdl.py,chelper/__init__.py}`
and `input:baseline/{t4,base,gap0.02,gap0.5,gap2.0}.serial`. `input:dict/linux.dict#cmds` is not in it (its hash of commands, responses,
config and enumerations is defined and computed by `kc_cmp manifest`, Task P0.5).
