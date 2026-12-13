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
  (`gate tests: ok (24 checks)`: 23 at the T0 merge, check 24 added after the final review, contract amendment 95: it runs G1 stage 5's
  `g1_recorded_compare` on canned job output); `bash host/tools/kc_gate/test_paths_lint.sh` (stub `jogelab-py.sh`, `paths lint tests: ok (6 checks)`;
  no gate runs it, see the open items of `kc-as-built.md`).

**`host/tools/kc_ref/kc_noble.sh`** (contract 5.3): `--name N [--cpus C=1] [--mem MB=3000] [--time MIN=10] [--sync PATH]...
[--fetch REMOTE_REL:LOCAL_DIR]... -- '<command>'`; work directory `/shared/home/hpc/ratos-esp/kc/work/<name>` (`src`, `pi`, `out`); environment
`KC_SRC` (copy root), `KC_WORK`, `KC_INPUTS` (falls back to the R4 kit `/shared/home/hpc/ratos-esp/s2u` while `$KC_INPUTS/venv` is absent);
`--fetch` bases are relative to `$KC_WORK`; exit code is the command's.

## Frozen interfaces (P0)

Names of tasks P0.1 to P0.12. The manifest hashes every `host/tools/kc_ref/*.py` (`input:harness/<f>`), so an edit to one of them makes
`kc_cmp manifest --check` print `STALE` until the controller re-runs `manifest --add`. Everything below runs in the noble sandbox through
`kc_noble.sh` unless it says "stdlib" (then `jogelab-py.sh` runs it natively); nothing runs on the laptop.

**Inputs and scenarios (P0.1)**
- `host/tools/kc_ref/setup_inputs.sh [--check]` populates `$KC_INPUTS` (`/shared/home/hpc/ratos-esp/kc/inputs`: `venv`, `klipper`, `ratos-configuration`,
  `owner/`, `dict/{skr2,linux}.dict`, `baseline/{t4,base,gap0.02,gap0.5,gap2.0}.serial`, `inputs.sha256` with 17 keys); `--check` prints `STALE <key>`
  and exits 5; last line `setup_inputs: ok (<n> inputs)`. `host/tools/kc_ref/r4/` (the R4 kit scripts) and `host/tools/kc_ref/poc/` (the F2 proof of
  concept, verbatim) are starting material, not interfaces.
- `kc_scn.py` (stdlib): `validate <file>...`, `gen-gap --base F --gap S`, `gen-r2f --base F --r2f S`, `gen-cost --base F --ms MS`, `list <dir>`; functions
  `validate`, `load`, `gen_gap`, `gen_r2f`, `gen_cost`, exception `ScnError`. Exit 0 / 2.

**Tape and launcher (P0.2, P0.3)**
- `tapeproxy.py`: `FUNCS` (the 49 functions of contract 4.1, table order), `HarnessError`, `HandleTable`, `TapeWriter(path, scenario, dict_sha256)`
  (`row`, `event`, `flush`, `close`, `suspended`), `LibProxy`, `install(chelper_module, writer, clock)`, `hexfloat`.
- `deframe.py --serial F --dict D --out M.JSONL --as-m [--first-c N]` (functions `deframe`, `as_m_records`, `write_jsonl`, `m_record`); exit 0 / 2.
- `vtime.py`: `Feed(ready_to_feed, chunks, eof_at, rounding)`, `VPoll`, `VirtualReactor`, `LimitReached`.
- `hooks.py`: `Hooks(writer, out_dir, channels)` with `install_chelper/_encode/_ready/_drain/_run/_gcode/_k/_s/_e`, `install`, `uninstall`,
  `commit_channels`, `discard_channels`; `HookedLib`, `label`, `encode_status`, `build_m_records`, `HarnessError`.
- `kc_ref.py --scenario F --out DIR [--inputs I] [--channels m,m2,k,s,e,t] [--variant V] [--cost-ms F] [--cost-per-1000-steps-ms F] [--ready-to-feed F]
  [--feed-rounding exact|ms] [--real-time] [--jitter-ms F] [--jitter-seed N] [--max-virtual-s F] [--keep-log]`; output `<DIR>/<id>/` (`meta.json`, `m.jsonl`,
  `m2.jsonl`, `t.tape.jsonl`, `raw.serial`, `raw.serial-rpi`, `k.jsonl`, `s.jsonl`, `e.jsonl`); exit 0 / 2 usage / 3 harness / 4 limit / 5 stale input;
  functions `feed_schedule`, `RealClock`, `RealFeed`, `check_inputs`, `build_pi`, `write_meta`.
- `handoff.sh <out dir>` publishes the W1 tape and raw M to `/shared/home/hpc/ratos-esp/kc/handoff/` (read-only, `HANDOFF.sha256`).

**Comparator (P0.4 to P0.6, `host/tools/kc_cmp/`, stdlib)**
- `kc_chan.py normalise --dir D --dict F` (`normalise_dir`, `normalise_records`, `class_sizes`, `derive_class`, `read_channel`, `write_channel`); exit 0 / 2 / 4.
- `kc_cmp.py compare|self|manifest|normalise|neg-suite` as contract 5.2, plus `--p1-only`, `--diff-count`, `kc_cmp <ch> absent on both [ok]`, the criterion
  tags (`P1 payload`, `P2 args`, `P2 count`, `P3 clock`, `P4 allow`, `P5 derived`, `P6 rpi`, `partition`, `T tape`, `E events`, `K text`, `S status`, `STALE`);
  exit 0 / 1 / 2 / 3 / 4. Modules: `rules.py` (`check_m`, `check_class`, `check_p5`, `check_p6`, `check_partition`, `diff_count`), `allow.py` (`load`,
  `validate`), `manifest.py` (`run`, `check_ref`, `tree_hash`, `file_hash`, `meta_hash`, `cmds_hash`, `scan_keys`), `neg_suite.py` (36 mutations).
- `host/test/kc/allow.json` is `{"version":1,"entries":[]}`.

**Corpus and batch (P0.7)**
- 28 scenarios below `host/test/kc/scenarios/`: `c/c00`, `m/m01`-`m20`, `w/w1` and the six variants `w1_gap0.02`, `w1_gap0.5`, `w1_gap2.0`, `w1_r2f0.5`,
  `w1_r2f2.5`, `w1_cost2`; the bare config `host/test/kc/configs/bare1.kcfg`.
- `kc_ref_all.sh <dir> <out> [--jobs N] [--tag rN] [--skip a,b] [--variant V] [--dry-run]` (exit 0 / 1 / 2; last line `kc_ref_all: <n> ok, <m> failed, <s> s`).

**Channels, round trip, screen, variants, seams (P0.8 to P0.11)**
- `roundtrip.py --ref DIR --dict F [--rpi-dict F]` (exit 0 / 1 / 2). `screen.py --scenario F --ref DIR --seeds 1-5 --jitter-ms 30 --out DIR`,
  `screen.py summarize --screens DIR --out FILE`, `screen.py summarize --committed FILE`. `variants.py make --variant V --inputs I --dest D` (variants `base`,
  `fma`, `pow2mul`, `sumnaive`, `all`, `record`; `SITES` has 39 rows). `seams.py --scenario F` (three verdict lines).
- Tests: `host/tools/kc_ref/test_{channels,corpus,deframe,kc_ref_w1,kc_scn,realtime,seams,tapeproxy,variants,vtime}.py` (ten files, noble) and
  `host/tools/kc_cmp/test_{allow,cmp_cli,kc_chan,manifest,neg_suite}.py` (stdlib); a run passes only with the last line exactly `OK`.

**Gate G0 (P0.12)**
- `host/tools/kc_gate/g0.sh` defines `stage_G0_inputs`, `_selftest`, `_virtual`, `_real`, `_roundtrip`, `_rounding`, `_sensitivity`, `_manifest` (stages 9
  `paths` and 10 `old` are the shared ones). Committed outputs: `host/test/kc/refs.sha256` and `host/test/kc/acceptance.json`. The references are cluster
  files: `host/test/kc/ref` is a symbolic link to `<work>/kc-g0/run1` (see the P0.12 entries below), `host/test/kc/tape/<id>.tape.jsonl` are real files; both
  are gitignored.

## Measured numbers

(One block per P0 task and gate run below. A figure that is a state of the P0 branch says so; the merged-tree figures are in `kc-as-built.md`.)

**Batch runner and corpus (Task P0.7, Q9)** (`bash host/tools/kc_ref/kc_ref_all.sh host/test/kc/scenarios /shared/home/hpc/ratos-esp/kc/work/s2-p0-all --jobs 4`,
2026-12-02, the jogewindows load average was 3.8 before the run, so the lowering to 4 jobs did not apply):
- `kc_ref_all: 28 ok, 0 failed, 218 s`: seven waves of four jobs, 26 to 35 s per job (mean 31 s, `m20` included, which ends in Klipper's `error_exit`).
  Almost all of that is the start-up of the sandbox job: a `kc_noble.sh` call that runs `true` took 20.5 s and one that runs `python -c pass` 16.8 s
  (ssh, the rsync of `host/tools` and `host/test/kc`, `srun`, `bwrap`), a `kc_ref.py` run of `m01` took 22.9 s in all, so the input check and Klipper
  add 2 to 6 s per job on a warm page cache; `meta.json` `wall_s` (`klippy.main()` only) is 0.08 to 0.09 s for the bare
  scenarios and 0.77 to 0.79 s for the W variants. The G0 job sizing may use 31 s per job (it assumed 30 s).
- Bare scenarios (`bare1.kcfg`, one MCU, no `m2`): C is 21 in all twenty (`allocate_oids`, 4 `config_stepper`, 3 `config_endstop`, 3 `config_trsync`,
  5 `config_digital_out`, `config_analog_in`, `query_analog_in`, `queue_digital_out`, `set_digital_out_pwm_cycle`, `finalize_config`), S from 8 (`m20`) to 2,407 (`m12`), and
  the D classes are the oids of the steppers and the extruder (`D10` X, `D11` Y, `D12` Z, `D15` extruder; `m20` has a single `D10`
  record, the stream ends before the second one). No T class exists in a bare run: nothing homes, so no trsync is started (the three
  `config_trsync` records are phase C).
  S per scenario: m01 15, m02 40, m03 22, m04 16, m05 54, m06 53, m07 41, m08 77, m09 60, m10 52, m11 113, m12 2,407, m13 53, m14 128, m15 130,
  m16 112, m17 144, m18 76, m19 59, m20 8.
- W variants, same run: `w1_gap0.5` has S 5,123 (W1 5,124) and `D22` 3 (W1 2); `w1_cost2` has S 5,124 and `D22` 3, `virtual_end` 11.526 s
  (W1 6.974 s). Both would have exited 3 against W1's inherited `expect.class_sizes`; the generators now drop it.

**W1 virtual reference run** (`kc_ref.py --scenario host/test/kc/scenarios/w/w1.json`, noble sandbox on jogewindows, 2026-12-02; the hand-off
run is the cluster job `s2-p0-w1`; `t.tape.jsonl` was byte-identical in every run, three in `test_kc_ref_w1`; the raw `m.jsonl` file order across queues is not):
- Time and memory (`meta.json`, informational and volatile): `wall_s` 0.77 (first run after the code was copied, 0.769 for the hand-off run),
  `rss_kb` 56,664 and 56,264, `drain_waited_ms` 0, `blocks` 1,946 and 1,914 (the block count of the main stream varies with thread timing, F2 3.1).
  `wall_s` times `klippy.main()` only. The input check before it hashes the 919 files of the RatOS tree and takes 3.4 s on a cold page cache,
  well under 1 s warm; it is not in `wall_s`. `virtual_end` 6.973999999999908 s, `ready_t0` 0.0.
- Messages: `n` = main 5,339 (215 Python-sent, 5,124 from C), rpi 2 (both Python-sent); 45 of the main records are phase C; 88 Python-sent records
  carry an integer of 2^32 or more (26 `trsync_start`, 26 `trsync_set_timeout`, 26 `endstop_home`, 10 `queue_digital_out`).
- Tape (`t.tape.jsonl`, 2,105,670 bytes): 15,335 call rows over 36 distinct functions plus 2,455 event rows (1 `READY`, 2 `DRAIN`,
  2,452 `GLINE`), 17,790 rows in all. Call rows: `serialqueue_send` 217, `trapq_append` 129, `steppersync_flush` 3,118, `trapq_finalize_moves` 3,118,
  `itersolve_generate_steps` 6,235, `itersolve_check_active` 1,687, `itersolve_get_commanded_pos` 399, `trapq_set_position` 38,
  `itersolve_set_position` 114, `itersolve_calc_position_from_coord` 62, `stepcompress_find_past_position` 31, `trdispatch_mcu_setup` 31,
  `trdispatch_start` 31, `trdispatch_stop` 31, `serialqueue_alloc_commandqueue` 20, `itersolve_set_trapq` 12, `itersolve_set_stepcompress` 8,
  `cartesian_stepper_alloc` 4, `stepcompress_alloc` 4, `stepcompress_fill` 4, `stepcompress_set_invert_sdir` 4, `input_shaper_get_step_generation_window` 4,
  `input_shaper_set_shaper_params` 4, `trapq_alloc` 3, `input_shaper_alloc` 3, `input_shaper_set_sk` 3, `trdispatch_alloc` 3, `trdispatch_mcu_alloc` 3,
  `serialqueue_alloc` 2, `serialqueue_exit` 2, `serialqueue_set_clock_est` 2, `steppersync_alloc` 2, `steppersync_set_time` 2,
  `extruder_stepper_alloc` 1, `extruder_set_pressure_advance` 1; no `serialqueue_get_stats` row. 47 `serialqueue_send` rows precede `READY`.
  The F2 derived total of 15,335 call rows is exact.
- Hand-off (`/shared/home/hpc/ratos-esp/kc/handoff/`, read-only): `w1.tape.jsonl`, `w1.m.jsonl` (1,082,616 bytes), `skr2.dict`, `scenario/w1.json`,
  `scenario/w1.gcode`, `HANDOFF.sha256` (five lines); `sha256sum -c` prints `OK` for each (job `s2-p0-w1v`).

**K, S and E channels (Task P0.8)** (`kc_ref.py --scenario host/test/kc/scenarios/w/w1.json`, job `s2-p0-rt`, 2026-12-02, default channels of W1):
- `k.jsonl` 94 records (6,589 bytes, no `!!` line), `e.jsonl` 1,247 records (133,794 bytes), `s.jsonl`
  2,452 records, 106,577,723 bytes (about 43 KB per record; the `gcode` status with its command help is the largest part, `configfile` and `fastconfig` are only
  the hash). `m01`: K 6, S 4, E 158 records (36 `load_object`, 42 `event_handler`, 13 `timer`, 8 `send_event`, 59 `gcode_cmd`).
- W1 with all six channels: `wall_s` 9.5 (0.77 without the S hook: the status of every object after each of 2,452 lines), `rss_kb`
  61,956; `t.tape.jsonl` 2,105,670 bytes with the same sha256 (`b4f08d27...76e3`) as the hand-off tape, 17,791 lines; `m.jsonl` 1,082,616 bytes, class sizes unchanged.
- `roundtrip.py` on that run (Step 4 command): `roundtrip w1: 215 + 2 python messages, MessageFormat.encode ok, PyVlq ok [ok]`.
- `test_channels.py` 16 tests in 17 s (job `s2-p0-ch`), `test_corpus.py` 19 tests with the mandatory K check in 41 s (`s2-p0-corp2`), `test_kc_ref_w1.py` 18 tests in 77 s (`s2-p0-w1t`).

**Real-time mode and screen (Task P0.9)** (noble sandbox on jogewindows, 2026-12-02; jobs `s2-p0-rtm`, `s2-p0-rtw1`, `s2-p0-rtgap`, `s2-p0-rtfull`):
- `screen.py` on W1 with seeds 1-5 and 30 ms jitter (virtual W1 run as the reference, M and M2): 5 of 5 `class-equal`, `accepted` true. `w1_gap0.02` (13 chunks,
  13 jitter draws) against its own virtual run, seeds 1-3: 3 of 3 `class-equal`. `m01` seeds 1-2: `class-equal`. `test_realtime.py`: 10 tests in 26 s; the whole
  `host/tools/kc_ref` directory: 151 tests in 157 s, `OK`.

**Gate G0, references and screen (Task P0.12 Steps 3 and 4)** (`kc_gate.sh G0 --branch --track p0 --only 3` and `--only 4`, 2026-12-03, work directory
`/shared/home/hpc/ratos-esp/kc/work/kc-g0` (renamed from `s2-p0-g0` after the review of this task, see the next entry; the job names below keep their `s2-p0-` prefix); other tracks were running jobs on the cluster at the same time, so the times are upper bounds):
- Stage 3: three batches of 28 `kc_ref_all.sh` jobs at `--jobs 4` took 234, 257 and 259 s (28 ok each), the 56 comparisons of the one job `s2-p0-g0-vcmp` passed for all 28
  scenarios, and the whole stage took 15 min 30 s. Q9 throughput line: `virtual throughput: 84 runs in 750 s at jobs=4` (8.9 s per run, about 31 s per sandbox job as P0.7
  measured; the 28 runs of one batch need 234 to 259 s). The first full-gate run of stage 3 therefore costs about 16 minutes.
- Sizes: `run1` is 747 MB in all, a W-type reference directory about 105 MB (`w1` 107,808 KB; `s.jsonl` is nearly all of it), `c00` 7.2 MB, `m12` 2.0 MB, the other `m` references 84 to 204 KB.
  The 28 `tape/<id>.tape.jsonl` files together are 15 MB (`w1.tape.jsonl` 2,105,670 bytes, 17,791 rows). Contract amendment 83 estimated 0.8 GB for the 28 references.
- W1 in `run1` (all six channels, S hook on): `wall_s` 9.519, `rss_kb` 61,844, `virtual_end` 6.973999999999908 s, `n` main 5,339 and rpi 2, class sizes as in the Global Constraints
  (C 45, S 5124, T7 135, T10 10, T13 10, D 15), `blocks` 1,960 in `run1` against 1,946 in `run2` (the `info blocks` line of the comparison; the block count varies with thread timing, F2 3.1).
- Hand-off (Step 4): the `sha256sum` of `tape/w1.tape.jsonl` is `b4f08d27c24cf6d4344bd5b944ee1ec552838dcdd7fc23e55b6ab9c6dbae76e3`, the same as the `w1.tape.jsonl` line of
  `/shared/home/hpc/ratos-esp/kc/handoff/HANDOFF.sha256` (and `sha256sum -c HANDOFF.sha256` prints `OK` for all five files), so the hand-off was not republished.
- Stage 4, the real-time screen, `screen.py --seeds 1-5 --jitter-ms 30`, scenarios one after the other (see the deviation above): the 20 `m` scenarios, `c00`, `w1`, `w1_gap0.02`,
  `w1_gap0.5`, `w1_gap2.0`, `w1_r2f0.5` and `w1_r2f2.5` were `class-equal` in 5 of 5 seeds each (135 of 135), so 27 of 28 scenarios are accepted. `w1_cost2` diverged in all five
  seeds (class `D21` at index 1; `divergence` `{"D21":5,"D22":5}`): its virtual reference charges 2 ms per G-code command and a real run does not, so it is the scenario the screen excludes. The job
  `s2-p0-g0-real-m` (20 scenarios, 100 seeds) took about 9 min and `s2-p0-g0-real-cw` (8 scenarios, 40 seeds) about 7 min; stage 4 as a whole 17 min 58 s. W1 against R4's `t4.serial`
  (`deframe.py --as-m --first-c 45`, `kc_cmp compare --p1-only --channels m`): all 12 classes equal, `real w1 vs R4 t4.serial class-equal [ok]`.
- `host/test/kc/acceptance.json` is 1,173 bytes (sha256 `d24272c208495a1c0975755e0ab7436a2d840b2d52bb0e68b6bf069223cc5e94`). `refs.sha256` has the five header lines and 243 keys: 148 `ref/...`
  (28 `meta.json` and 120 channel files), 28 `tape/...`, 28 `scenarios/...`, `acceptance.json`, and 38 `input:` keys (17 of `inputs.sha256`, 20 `input:harness/<f>` and `input:dict/linux.dict#cmds`);
  `numpy` in the venv is 2.5.5 (job `s2-p0-numpy`). State of the P0 branch (five header lines: `# python`, `# klipper`, `# configurator`,
  `# generator`, `# venv`; the first version of this note said four): on the merged tree P2 added 21 keys and P1 67, so `manifest --check` reports 331 keys.

**Gate G0, the full run (Task P0.12 Step 6)** (`bash host/tools/kc_gate.sh G0 --branch --track p0` on the clean commit `ae9ad9a`, 2026-12-03, ends `GATE G0: PASS` with no partial note;
all ten stages `[ok]`; wall time 41 min 14 s, of which stage 2 about 4 min, stage 3 about 9 min (it keeps `run1`, so two batches), stage 4 about 18 min, stages 5 to 8 together about 5 min, and the shared
stage `old` the rest):
- Stage 2: 83 `kc_cmp` unit tests (`Ran 83 tests`, `OK`), `neg-suite: ok (36 mutations rejected, self-compare pass)`, `check_paths tests: ok (22 mutations ...)`, `gate tests: ok (23 checks)`, and the ten `kc_ref`
  test files, 165 tests in all (channels 16, corpus 19, deframe 5, kc_ref_w1 18, kc_scn 32, realtime 10, seams 6, tapeproxy 14, variants 8, vtime 37), every one ending exactly `OK`; the longest are
  `test_variants.py` (85 s) and `test_kc_ref_w1.py` (77 s).
- Stage 3 (runs 2 and 3 afresh against the kept `run1`): 28 ok in 208 s and 216 s, `virtual throughput: 56 runs in 424 s at jobs=4`, 28 `virtual <id> 3 runs identical`.
- Stage 4: 135 `class-equal` lines (27 scenarios x 5 seeds), `w1_cost2` diverged in 5 of 5 seeds again, so the committed `acceptance.json` verdicts equal this run's (the compare path, divergence counts not compared), W1 accepted, and
  `real w1 vs R4 t4.serial class-equal`.
- Stage 5: 28 round trips, `roundtrip w1: 215 + 2 python messages` (`c00` 45 + 2, `w1_cost2` 216 + 2, `w1_gap0.5` and `w1_gap2.0` 216 + 2, the 20 `m` scenarios 22 to 27 messages).
- Stage 6, `diff-lines` of the virtual run against the real baseline under `--feed-rounding exact` and `ms` (`--p1-only --channels m`): `w1` (t4) 0 and 0, `w1_r2f0.5` (t4) 0 and 0, `w1_r2f2.5` (t4) 0 and 0,
  `w1_gap0.02` 0 and 0, `w1_gap0.5` 0 and 0, `w1_gap2.0` 0 and 0, `rounding verdict: exact <= ms on 6 of 6 baselines`. The exact rule stays within F2 section 8.3's values (0, and 3 for `w1_gap0.5`, which now measures 0).
  The rules are not identical runs: `virtual_end` moves by 1 ms with `ms` where the feed has a gap (`w1_gap0.5` 11.5 to 11.501 s, `w1_gap2.0` 31.0 to 31.001 s) and the `m.jsonl` files differ byte for byte (not evidence by itself: `fo` alone makes two runs of one rule differ), but they never differ in the
  payload bytes or class counts that `--p1-only` compares, so on these six baselines the metric cannot separate them and the verdict holds as `exact <= ms` with equality. Q5 (exact is the default) is therefore not contradicted but also not strengthened by this stage.
- Stage 7: 135 `sensitivity <id> <variant> equals base [ok]` lines (27 accepted scenarios x `fma`, `pow2mul`, `sumnaive`, `all`, `record`) and the 5 informational ones of the excluded `w1_cost2`, which also equal base; the variants really ran
  (`variant_hits` and, for `fma` and `all`, 95 `vfmadd` in `meta.json` of the W1 run). The stage took 2 min 44 s with two variant jobs at a time (the `fma` and `all` trees recompile `c_helper.so`).
- Stage 8: `manifest update byte-identical`. Stage 9: `kc_check_paths: ok (10 checks, 2 stubs)` (the P0 branch state: the `refs.sha256` stub is gone and the two left are `NOT_BUILT_LIVE` and `numerics_lint.py`; on the merged tree `numerics_lint.py` exists too, so the line is `1 stubs`), clean tree, `paths head ae9ad9ad56baaa19bc407120deb34dd8be8f4507`. Stage 10 (old
  suites): ctest 100% (9 tests, 0 skipped), `ph_tests` 35,839 passed, `gcode_rt_tests` 8,750, `ratos_diff` match 936, `gcode_rt_diff` match 106, no `ph::kc` symbol, 2 kc compile commands.
- First-run cost of the whole gate on a fresh work directory: about 41 min plus one more stage 3 batch (about 4 min).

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
- P0.3 `vtime.py`: `Feed(ready_to_feed, chunks, eof_at, rounding)` creates and owns the pipe (`.rfd` is what `-i /proc/self/fd/<rfd>` names; the descriptor
  that klippy opens and registers is another one on the same pipe, so `VPoll` polls real descriptors with a zero-timeout `select.poll` and the
  registration filter of VTB 1 is the real one); `chunks` are `(at, bytes)` after `t0 = ready_t0 + ready_to_feed` (arrival `t0 + at`, the order of the
  C++ `Feed`), `ready_t0` is set by the ready hook and nothing arrives before it. The rounding is `Feed.rounding` when it is not `None`, else the
  reactor attribute `feed_rounding`. `VirtualReactor.limit_hit` is set before `LimitReached` is raised, because `Printer.run` swallows the exception
  (a second `reactor.run()` raises it again and ends `error_exit`); `kc_ref` reads the flag (exit 4, `meta.end` `limit`, `meta.json` only).
- P0.3 `hooks.py`: the second proxy layer `HookedLib` sits over `tapeproxy.LibProxy` (one place for the per-1000-steps charge, the file behind each
  `serialqueue_alloc` through `/proc/self/fd/<fd>`, and the first `HarnessError`, which Klipper's own `except` clauses would otherwise swallow).
  `build_m_records(cmds, send_rows, enc_rows, streams)` takes the tape rows (send call rows and the `READY` event row), `cmds` and the result per stream
  key (`m`, `m2`), and `streams` maps tape handle labels to those keys; phase of a `py:false` record is C when it stands at or before the last C record of
  its stream in the file; "a Python send with no file command, or the reverse" is read as a send row without a command in its stream file and a send
  row without a `MessageFormat.encode` capture (a file command without a send is a legitimate `py:false` record). Two Python integers that differ
  only above bit 32 encode to the same bytes, so equal bytes take the first unmatched row and capture.
- P0.3 dispatch wrapper: it runs charge, counter, `GLINE` event in that order (the event's `t` is after the charge); a handler already carrying
  `kc_wrapped` is never wrapped again and the lambda that `register_command` stores for an extended command is marked as well, so the
  `rename_existing` path of gcode_macro counts once for both command types; the wrapper keeps the original in `kc_orig` for the E-channel labels
  of P0.8. (P0.3 counted a `cmd_default` that hands an `M117`/`M118`/`M23` line to its handler twice; P0.8 changed that, see the P0.8 entry on the
  counting rule.)
- P0.3 `kc_ref.py`: the input check hashes everything of `inputs.sha256` (both trees included) and the `input:` keys of `host/test/kc/refs.sha256`
  once it exists, except `input:harness/*` and `#cmds` keys (kc_ref is the generator; those are `kc_cmp manifest` keys); `wall_s` is the time of
  `klippy.main()`; `blocks` is the block count of the main stream; `expect.class_sizes` is checked from P0.4 on (see the P0.4 entry);
  the klippy log goes to a temporary file that is deleted unless `--keep-log`; stale channel files of an earlier run in the output directory are
  removed first. `deframe.py --as-m` without a tape needs `--as-m` (the only mode; usage exit 2) and writes through `deframe.write_jsonl`.
- P0.3 `handoff.sh` also removes the write bit of both directories (`handoff/` and `handoff/scenario/`); a rerun restores `u+w` first.
- P0.4 `kc_chan.py` (stdlib only, `host/tools/kc_cmp/`): `normalise_dir(dir, dict)` checks every record of `m.jsonl` (and `m2.jsonl` when present) against
  the one dictionary given (name in it, argument names equal to its format order, a `%*s` argument a lowercase hex string of whole bytes),
  computes both channels before writing anything (a malformed record leaves the directory untouched), and sets `meta.class_sizes` from `m.jsonl`
  only (`m2` is normalised but gives no sizes; the rpi stream is checked against the same dictionary, which is enough for its two guard
  commands). CLI exit codes: 0; 2 usage, or an unreadable or missing input (no `m.jsonl`, no dictionary); 4 a malformed record, record
  key, channel line or dictionary command. Input keys are strict: the ten raw keys are required, `fo`, `cls`, `text` and `case` optional, any
  other key is malformed. `fo` of an already normalised record is kept (idempotent), a recorded `cls` that differs from the derived one is
  malformed, a recorded `text` is simply rebuilt. Multi-case files sort by case first, then class, and learn the endstop-to-trsync
  mapping per case; `class_sizes` counts all cases together. A tmcuart or adxl345 command is any runtime name containing `tmcuart` or
  `adxl345` (class `X<oid>`), every other runtime command with an `oid` is `D<oid>`.
- P0.4 text rule, pinned by `test_enumeration_arguments_print_as_their_key` against a W1-shaped record (`config_spi`, W1 `m.jsonl` line 1):
  Python-sent records carry an enumerated parameter as its key string (`["pin","PB12"]`, C-sent ones are decoded to the same string);
  `text` prints that string verbatim, unquoted (`config_spi oid=0 pin=PB12 cs_active_high=0`), integers in decimal at full width (no 32-bit
  mask: the reference text of a Python-sent record keeps a 64-bit clock, amendment 73), a `%*s` buffer as its hex string. The rule needs
  no dictionary knowledge beyond the check above, because args already hold every value in its printable form.
- P0.4 `kc_ref.py` computes `meta.class_sizes` in memory with `kc_chan.class_sizes` from the raw main-stream records (an unclassifiable record
  is a harness error, exit 3) whenever the run got as far as building records, so `--channels` does not matter. `expect.class_sizes` is
  checked for the classes it lists only (the contract example lists C and S; a class not listed is not checked), in bytewise class order, and
  the first mismatch is exit 3 `kc_ref: expect.class_sizes mismatch: <class> want <a> got <b>` (`got` 0 for an absent class), after
  `meta.json` and the channels are written. It applies to flag-overridden runs too: W1 with `--cost-ms 0.5 --ready-to-feed 4.0
  --feed-rounding ms` has `D22` 3 instead of 2, so a timing-flag run of W1 needs a scenario copy without the expectation (the
  `test_flags_override_the_scenario_and_are_recorded` test does that). `kc_scn` generators deep-copy the base scenario, `expect` included, so
  a generated W1 variant (gap, r2f, cost) inherits W1's `class_sizes`; whoever commits those files (P0.7) must drop or restate it if the variant's sizes differ.
- P0.5 `kc_cmp.py compare` (stdlib; siblings `rules.py`, `allow.py`, `manifest.py`, `kc_chan.py`): default `--channels` is all six; the tape is compared and
  printed first, then m, m2, e, k, s, and the PASS line lists the requested channels in the order m, m2, t, e, k, s plus `classes=` (channel m,
  canonical class order, exactly the named classes under `--classes`). A channel line that is not an M record is the raw JSON line of the file
  (`kc_cmp t     <n>/<n> [ok]`, failure `FAIL at line <k>` with `<none>` for a missing side); t, e, k and s are exact line equality, k after the
  allow-list (matching records dropped on both sides, the rest compared without `i`); a row count difference fails at the first missing line.
  Informational `[info]` lines never count: `differs only by numbering` (t without `n`, e/k/s without `i`), `cross-queue timed order differs`
  (m, py records with a `req_clock`, class sequence ordered by clock; not printed under `--classes` or `--p1-only`), `kc_cmp info blocks`
  (both `meta.json` have `blocks`). Failing rules counted in the verdict: one per failing class, one per channel-line failure, one per whole-channel
  rule line (P5 once, P6 once per side, partition once per queue or class per side, P4 once per allow-list violation).
- P0.5 pass rules (`rules.py`): at one position of a class P1 is tested before P2 before P3; the first failing position gives the tag, a count difference
  fails at index `min(len)` as `P2 count`. P3 compares `min_clock` and `req_clock` whenever both records have a non-null value. P5 compares the
  list of `allocate_oids count` and `finalize_config crc` values over the whole channel, P6 (channel m2 only) checks both sides for the two records, the
  partition check runs per side on m and m2, and the three are skipped under `--classes` and under `--p1-only` (which also skips P2 args and P3: payload
  bytes and counts only). Multi-case files are compared as one sequence per class (cases in file order). A failing class prints indented context
  lines (they never start with `kc_cmp`): `role:` (first `config_*` record of the oid in ref, else got), `position:` (`i` and `fo` of both sides),
  `tape: n=<row> GLINE=<i>` when the reference directory holds `t.tape.jsonl` (the row is the j-th `serialqueue_send` of the record's bytes for the j-th such
  Python-sent record in producer order; `n=-` for a record the C code made), and `--context` records of each side around the index.
- P0.5 `--classes` with channel m requested and absent on both sides fails every named class as `P2 count` (a filter must never select nothing); a
  channel m2 absent on both sides stays `[ok]` and `--classes` does not apply to it. `kc_cmp compare` checks the reference directory first against
  `--manifest` (default `host/test/kc/refs.sha256` when it exists): the `ref/<dir name>/<f>` entries of every file the directory holds (meta.json hashed
  without its volatile fields) and `tape/<dir name>.tape.jsonl` against `t.tape.jsonl`; an absent file is `MISSING <key>` only for a channel being
  compared; mismatch is `STALE <key>`, exit 3, nothing compared. `self --ref <dir>` runs the compare of every channel file present against itself and
  exits 4 when `i` is not the file index, `cls` is not the derived class or the file is not in canonical order. An unreadable `--allow` or `--manifest`
  file is exit 2; an unparsable allow file or a malformed manifest is exit 4; allow-list violations are failures `kc_cmp allow FAIL: <what> [FAIL: P4 allow]`
  (every violation uses the tag P4, not only an entry on channel m); `allow.json` itself is created by P0.7 (the default path is used only when it exists).
- P0.5 `manifest.py`: layout derived from the manifest path (`<host>/test/kc/refs.sha256`; `third_party/...` and `input:harness/<f>` resolve against the
  host directory two levels up). `--check` prints, sorted by key, `STALE`, `MISSING` (repo-class key: also `input:harness` and `third_party/...`), `UNCHECKED`
  (input: key without `--inputs`, no failure), `UNKNOWN` (a key of no kind), then `UNKEYED <key>` (sorted) for present files of the key kinds, and ends
  `manifest: ok (<n> keys checked, <m> unchecked)` or `manifest: FAIL (<p> problems)` (exit 3); an input: key whose file is absent under a given `--inputs` is
  `STALE`. The UNKEYED kinds: `ref/<id>/{m,m2,k,s,e}.jsonl` and `meta.json`, `tape/<id>.tape.jsonl`, `scenarios/<class>/<id>.json`, `host/tools/kc_ref/*.py` as
  `input:harness/<f>`, and per vendored directory `MANIFEST.sha256` plus the files its lines name. `--update` recomputes the existing keys only (it never adds
  one, writes nothing when a key is MISSING or STALE-unreadable, leaves UNCHECKED lines as they are) and the file is rewritten only when its bytes change;
  `--add` writes nothing when a key is MISSING (exit 3), prints `UNCHECKED` for an input: key without `--inputs` and does not add it; on a missing file it
  creates only `# python 3.12.3`. Exit 4 is a malformed manifest (first line, a malformed or duplicate line), exit 2 an unreadable one or a bad key.
  `input:ratos-tree` and `input:klipper-tree` use the tree hash of the Q8 section; `test_tree_hash_agrees_with_setup_inputs` runs the `treehash()` function of
  `setup_inputs.sh` through bash on a fixture, and a cluster run against the real `$KC_INPUTS` gave identical values for all 17 keys of `inputs.sha256`.
  `input:dict/<f>#cmds` is the sha256 of `json.dumps({commands, responses, config, enumerations}, sort_keys=True, separators=(',', ':'))` of the dictionary file
  (a dictionary without one of the four parts is `STALE`); it is computed by `kc_cmp manifest --add` and is not written by `setup_inputs.sh`.
- P0.7 `kc_ref_all.sh`: besides the contract's arguments it takes `--dry-run` (prints `kc_ref_all: job <name> <id>` per scenario and `kc_ref_all: dry run, <n> of
  <total> scenarios, nothing executed`, never contacts the cluster; `test_corpus.py` runs inside the sandbox, where ssh does not exist, and asserts the
  26 of 28 of `--skip m01,m02` through it). `--jobs` outside 1..8, a `--skip` id that is not in the directory, a bad `--tag` or `--variant`, a relative `<out>` and a
  scenario directory outside the worktree are usage errors (exit 2). The scenario ids come from `find` and shell string operations on the laptop (no Python there); the
  dictionary id of each scenario is read inside the sandbox. A scenario directory outside `host/test/kc` is passed to `kc_noble.sh` as `--sync`. A load
  line that cannot be read counts as busy (4 jobs). Each ok job prints `kc_ref_all: ok <id> <s> s`, a failed one its log tail on stderr; the last line is the
  contract's `kc_ref_all: <n> ok, <m> failed, <s> s`.
- P0.7 `kind: file` needed no change of code: `kc_ref.build_pi` (P0.3) already copies the `.kcfg` (resolved against the copy root) to the private `printer.cfg`; the
  docstring of `kc_ref.py` now says so. `bare1.kcfg` reached `eof_restart` for all twenty scenarios on the first try with the text of the brief; its
  `[mcu] serial` is a made-up path that is never opened. The generated W variants hold W1's G-code inline (`kc_scn.load` resolves a `file` chunk), so they
  have no `.gcode` file next to them.
- P0.7 ruling carried from P0.4: `kc_scn`'s three generators drop `expect.class_sizes` of the base (`expect.end` stays), pinned by
  `test_generators_drop_class_sizes` and `test_committed_variants_carry_no_class_sizes`; the six committed variants carry only `{"end": "eof_restart"}`.
- P0.8 counting rule (GLINE, S, cost charge): one source line is one GLINE, one S record and one cost charge. The dispatcher's handler of a line is
  what `_process_commands` calls (`gcode_handlers.get(cmd, cmd_default)`), so `cmd_default` is that handler for a blank line, a comment, an unknown
  command and for the `M117`/`M118`/`M23` lines whose text starts with a digit (the command parses as `M117 1`, `cmd_default` then calls the real
  handler itself, `gcode.py:289-297`). `cmd_default` owns the count of such a line; the handler it calls is not counted again (the `_handoff` flag
  that the `cmd_default` wrapper sets is consumed by the first wrapped handler it calls). The S record of that line has `cmd` `M117` (the first word
  of the command), its status is taken after the nested handler ran, and macro-produced lines inside a handler still count on their own. This
  replaces the P0.3 behaviour (two GLINEs); the W1 tape is unchanged by it (same sha256 as the hand-off), because W1 holds no such line. Pinned by
  `test_default_handoff_counts_one_line_once` (`M117 1 hi` with `[display_status]`: 7 source lines, 7 GLINE rows, 7 S records, the message is `1 hi`).
  The core's dispatcher must do the same: one counter step per line handed to the dispatcher's handler.
- P0.8 S record: written in a `finally` after the counted handler returns or raises (a closure per call carries the counter taken at entry, which
  is the stack of the brief), so nested macro lines finish first: the S file is in completion order (`i` of a macro line comes after the `i` of the
  lines it ran), and `sorted(i)` equals the GLINE rows. `cmd` is the first word of `gcmd.get_command()`; the empty command of a blank line or
  comment is `""`. `status` holds `get_status` of every object of `printer.objects` that has one, in registration order, except `configfile` and
  `fastconfig`: those two are only the `cfg` hash (spec 5.8.1 "as a hash"; the contract text of the `status` sentence says every object, but the
  hash would then repeat the largest value of the record, and the configuration of W1 is hundreds of kilobytes). `cfg` is the sha256 of
  `json.dumps([V(configfile status), V(fastconfig status)], sort_keys=True, separators=(',', ':'))` (`null` for an object that does not exist).
  `V` accepts any `collections.abc.Mapping` (fastconfig's `ImmutablePrinterConfigStatusWrapper` is one), a dict key that is not a string is
  unsupported; every `get_status` runs with the tape muted (`TapeWriter.suspended()`); a `get_status` that raises or returns another type
  (`set`, `bytes`, an object) is a harness error: `unsupported status value type <type> at <object><path>`, exit 3, no channel file.
- P0.8 K record: `g` is the GLINE counter of the line most recently entered (`gline - 1`, -1 before the first), so the `ok` of line `i` has
  `g` `i`, and a message produced after a nested macro line finished carries that nested line's counter, not the outer one's.
- P0.8 E records: written in memory and written when the run is committed (`i` is the file index); `load_object` is recorded before the load
  (so a parent precedes the objects it loads) and removed again when the section is not in `printer.objects` afterwards (a module that does not
  exist, with a default given, or a failing constructor), so only loads that happened are in the file. `by` is `<type>.<method>` for a caller
  with `self`, else `co_qualname`. A timer `unregister` carries `wake` of the reactor's `NEVER`, a `gcode_cmd` `unregister` the label of the
  handler that was removed (`null` when none was registered); a wrapped handler is labelled by the original it wraps (`kc_orig`, also set on the
  lambda stored for an extended command), so the `rename_existing` registration of `M117.1` carries `DisplayStatus.cmd_M117`. The first records
  are not `load_object`: `Printer.__init__` registers a reactor callback and `GCodeDispatch.__init__` its event handlers and eight commands
  before the first `load_object` (the brief's "first record is `load_object`" cannot hold for the hooks it lists). Timers that the reactor makes for
  itself (`ReactorCallback.invoke`, `greenlet.switch` of a `pause`) are recorded like any other: 13 timer records on `m01`, none of them a `pause`.
- P0.8 channel files are written to `<name>.tmp` and renamed when the M records are written (`Hooks.commit_channels`), so a run that exits 3 or 4
  leaves none; they are held on a descriptor number of 200 or more (a dup of the opened file), because the tape records the descriptor of the
  serialqueue's output file (`serialqueue_alloc`, first argument): two extra descriptors below it changed that number and the tape differed
  between a `--channels m,t` run and a full run. `kc_ref.py` still removes the known channel and stream files of an earlier run one by one
  (and their `.tmp` names) instead of removing the directory.
- P0.8 `m.jsonl` is not byte-identical between two runs even with the same channels (the position of a record of one queue among those of another
  is thread timing, P0.3), so `test_channels_do_not_change_m_or_t` compares the tape byte for byte and `m.jsonl` after `kc_chan.normalise_records`
  (class by class in arrival order, `i` and `fo` dropped), and `k.jsonl`, `s.jsonl`, `e.jsonl` byte for byte between two full runs of `m01`.
- P0.8 `roundtrip.py`: the output names the check that failed (`MessageFormat.encode FAIL`, `PyVlq FAIL`) and the `[FAIL: <name> <hex a> <hex b>]`
  tail is the first failing record, `a` the record's bytes and `b` what the first failing check computed (`error:<text>` when it raised). The
  `<id>` is `meta.json` `scenario`, else the directory name. A buffer parameter is `%s`, `%.*s` or `%*s`; an enumerated parameter is found with the
  `msgproto.lookup_params` rule (first enumeration of the parser, in order, with `name == enum` or `name` ending `_<enum>`).

- P0.9 `kc_ref.py --real-time`: the reactor is klippy's own (`reactor.Reactor` is not replaced, `gc_checking` stays True); `Hooks.reactor` is a `RealClock`
  (`now` = `time.monotonic()`, no cost charge, `.feed` the `RealFeed`), so tape `t` values and `meta.ready_t0` are raw monotonic readings, and `meta.virtual_end`
  is null. `RealFeed.ready_t0` is a setter: the ready hook assigns it and that starts the feeder thread, which writes chunk k at `ready_t0 + schedule[k]` and
  closes the write end at `schedule[-1]`; nothing is written before the ready marker. `kc_ref.feed_schedule(chunks, eof_at, ready_to_feed, jitter_ms, seed)`
  returns one entry per chunk (scenario chunks or `(at, data)` pairs, stable-sorted by `at`) and then the EOF entry, all in seconds after the ready marker:
  entry k is `ready_to_feed + at_k + uniform(0, jitter_ms)/1000` (one draw per chunk, none for the EOF), clamped so that an entry is never earlier than the one
  before it, and the EOF entry is `ready_to_feed + eof_at` or the last chunk's entry when that is later (or `eof_at` is None). Defaults: `--jitter-ms 30`, `--jitter-seed 1`.
- P0.9 flags: a cost flag (`--cost-ms`, `--cost-per-1000-steps-ms`) or `--feed-rounding` with `--real-time`, and a jitter flag without it, is exit 2 (the flag would
  be silently ignored otherwise). A real run records `cost_ms` 0.0, `cost_per_1000_steps_ms` 0.0 and `feed_rounding` null in `meta.json` (nothing is charged or
  rounded), `mode` "real", `jitter_ms`, `jitter_seed`. `--max-virtual-s` is the wall-clock limit in real mode: a watchdog thread asks the printer to exit
  (`request_exit('exit')` through an async reactor callback), the run ends exit 4 with `meta.end` "limit" and no channel files.
- P0.9 a real run does not check the scenario's `expect` (neither `end` nor `class_sizes`): those fields describe the virtual reference, and a real run that differs
  is exactly what `screen.py` records as a divergence. A generated variant without `expect.class_sizes` is therefore never held to W1's sizes in a real run either.
- P0.9 `screen.py`: `--ref` is the normalised output directory of the scenario itself (`$GW/run1/<id>`, the one holding `m.jsonl`), `--out` receives `seed<n>/<id>/`
  and `screen.json`; a stale `screen.json` is removed first, and none is written when a seed hits a harness error (exit 3, `screen <id> seed <n> [FAIL: harness error]`).
  Each seed is one `kc_ref.py --real-time --channels m[,m2]` subprocess (one Klipper per process), then `kc_chan.normalise_dir` and the `compare` function of `kc_cmp`
  on the scenario's own `m`/`m2`. The class named on a `diverges` line is the first failing class of that comparison (`m2/<class>` for the rpi stream; a whole-channel
  rule is `derived`, `queues`, `m2/rpi`, `m2/queues` and prints index 0); `divergence` in `screen.json` counts, per failing class or rule, the seeds in which it failed.
  `summarize --screens` skips a `<dir>/<id>/` without `screen.json` (a screen that never finished; the G0 stage counts the ids) and exits 3 on a malformed one;
  `summarize --committed` reads any file of the acceptance shape. Canonical JSON everywhere: sorted keys, no spaces, one newline.
- P0.9 `test_realtime.py` has 10 tests (the brief named four and, in the Produces line, `test_summarize_committed`; the rest pin the divergence-as-data exit 0, the
  harness-error exit 3, the usage rules, the wall-clock limit and the malformed `screen.json`). `test_kc_ref_w1.py`: the `--real-time` exit-2 assertion is gone
  (`test_variants_exit_2` keeps the variant ones).
- P0.10 `variants.py make --variant V --inputs I --dest D` copies only `$KC_INPUTS/klipper/klippy` to `D/klippy` (noble has no git, so `.git` and `lib` add nothing; the nine RatOS
  symlinks are kept as symlinks) and writes `D/.kc_variant.json` (variant, sha256 of `variants.py`, `input:klipper-tree`). kc_ref uses `$KC_VARIANTS/V/klipper` (default `$KC_WORK/variants`),
  made on first use through a temporary sibling and one rename; an existing copy whose marker differs is exit 5 `STALE variant ...`. `base` is still `$KC_INPUTS/klipper` itself.
  `$KC_WORK` is per `kc_noble.sh` job, so each job of a batch builds its own copy (the `fma` and `all` copies run one LTO chelper build); a batch that wants one shared copy sets
  `KC_VARIANTS` to a shared directory (`kc_noble.sh` does not forward it, so it has to be set in the job's command line).
- P0.10 SITES holds 39 rows: the SPEC 5.7 sites, the bed_mesh `**2` sqrt terms (558, 559, 564, 565; spelled `x ** 2` on 558 and 559), both float sums of bed_mesh 1493, `extras/thermistor.py:45`
  (the beta `math.log`) and the line-26 `**3` terms. A row is applied by (file, line, old text), the text must be one token on its line (no identifier character or dot in front).
  Recorded sites are labelled by the pinned line (`toolhead.py:46`); the variants add their `import kc_record as _kcr` to the first import line (no line is added, so the labels stay valid;
  `sumnaive` inserts its block after the first blank line following the first import, so its files shift, and it runs after the site patches in `all`).
- P0.10 `meta.json` of a non-base run adds `variant_hits` (calls per replaced site; `pow2mul` counts `x*x` calls per site, `sumnaive` counts per file as `<file>:sum`, `fma` is `{}`) and, for
  `fma` and `all`, `vfmadd` (objdump of the `c_helper.so` the run loaded; 0 is exit 3, a stale base build). W1 reaches these sites: pow2mul `toolhead.py:46` 121, `:52` 72, `:616` 12,
  `extruder.py:148` 1, `:149` 1, `:234` 12; sumnaive `toolhead.py:sum` 121, `homing.py:sum` 34, `bed_mesh.py:sum` 111; `fma` has 95 vfmadd (the base .so has 0). `record` writes
  `recorded.jsonl` (7,025 lines on W1: round 6,514, sum 260, pow2 223, pow3 10, mathpow 8, log 6, exp 4; every double is a hex float, no integer) and its variant_hits equal the line counts per site.
- P0.10 the raw cross-queue arrival order of M (`fo`) is not reproducible from run to run, patched or not (fix round 1, 9 W1 runs on the cluster, `fo` the only key that ever differed:
  four plain base runs: three differ from the first in 82, 51 and 51 records; three `fma` runs: one differs, in 72 records; two `record` runs: none). So the cause is the run, not the variant:
  the C serialqueue thread runs on the real clock and the Python side feeds the queues from other threads. The earlier guess "a slower patched Python side" is withdrawn (two of three `fma` runs, the same
  Python as base, equal the first base run), and so is the bytecode-cache guess: the sandbox sets PYTHONDONTWRITEBYTECODE=1 and neither the inputs tree nor a variant copy holds a `__pycache__`.
  `test_variants.py` therefore asserts that base against `record`, and base against a second base run, differ in no key other than `fo`. kc_cmp's pass rule never reads `fo` (rules.check_m works on `i`);
  kc_cmp reads it only for the `[info]` cross-queue timed-order line and the context lines of a failure (`test_kc_cmp_pass_ignores_fo` passes base against base with every `fo` reversed).
  The tape T of the `record` variant differs in the file descriptors it passes to `serialqueue_alloc` (the open recorded.jsonl takes one), which is why T is not compared here.
- P0.10 `test_kc_ref_w1.py`: `test_variants_exit_2` became `test_bad_variant_and_rounding_exit_2` (the variants are available now).
- P0.12 additions to the contract's lists (the Produces lines of P0.1 to P0.12, all in the amendments): `kc_cmp compare --p1-only` and `--classes`, the
  criterion tags, `kc_cmp ... absent on both [ok]`, `--diff-count`; `host/tools/kc_ref/poc/` (F2 proof of concept, verbatim) and `r4/`; `handoff.sh`;
  `roundtrip.py`; `kc_scn.py gen-cost` and `list`; `deframe.py --as-m --first-c`; `kc_ref_all.sh --tag --skip --variant --dry-run`; `screen.py summarize`;
  `variants.py`; the T0 additions `kc_t0_tests`, the stage protocol (`lib.sh`, `stage_<G>_<name>`) and the check letters a..j of `kc_check_paths.sh`.
- P0.12 reference location (controller ruling): the 28 references (about 0.75 GB; `s.jsonl` of the W1-type runs is about 100 MB each) are not copied to the laptop.
  Stage 3 of `g0.sh` makes `host/test/kc/ref` a symbolic link to `/shared/home/hpc/ratos-esp/kc/work/kc-g0/run1` (`ln -sfn`, the link dangles on the laptop), so the
  `rsync -a` of `kc_noble.sh` and `jogelab-test.sh` carries the link and a job reads the references on the shared filesystem. `host/test/kc/.gitignore` now says `/ref` instead of
  `/ref/` (a directory-only pattern does not match a link; the one T0-owned file P0 edits, a controller exception). The tapes stay real files,
  `host/test/kc/tape/<id>.tape.jsonl` (15 MB in all), copied from `run1/<id>/t.tape.jsonl`. The keys of `refs.sha256` are unchanged (`ref/<id>/<channel>` as read through the
  link). Consequence for later plans (corrected by the final review, I6, contract amendment 95): `kc_cmp compare` first decided "this `--ref` is a committed reference" by the
  realpath of the directory, and the realpath of `host/test/kc/ref/<id>` is below the link target, not below `host/test/kc/ref/`, so a stale reference reached through the link
  was silently not checked unless the caller passed `--manifest` (a probe of the P0 reviewer: wrong hash, symlinked ref, no `--manifest`: exit 0). It now decides lexically
  (`os.path.abspath` of the path as written, links not resolved), so `--ref host/test/kc/ref/<id>` is checked against `refs.sha256` without `--manifest`, while a scratch directory
  and the real path of the cluster directory (`kc-g0/run1/<id>`, which G0 compares as run 1 against runs 2 and 3) stay unchecked as designed; any other path still needs
  `--manifest` (then every `--ref` is checked, `check_ref(strict=True)`). G0 stages 1 and 8 and G2's merged-tree check run the whole-manifest check explicitly, so no verdict of plan 1
  depended on the old behaviour. Stage 1 and the merge controller's `manifest --check` read the references through the link, so they are only meaningful
  while `kc-g0/run1` exists on the cluster. Stage 3 regenerates it whenever ONE ssh probe (`g0_run1_complete`) does not exit 0, not only when it is incomplete or under `--force`
  (the earlier wording of this paragraph): see the run1 policy in "Rules and corrections added by the final review" below.
- P0.12 `run1` is kept, not regenerated, by a gate run: `m.jsonl` of a multi-queue reference is not byte-reproducible (the raw arrival position `fo` of a record across the queues is
  thread timing, P0.10; in the Step 3 batch `m.jsonl` of run 2 differs from run 1 for 13 of the 28 scenarios and that of run 3 for 12, while `m2`, `k`, `s`, `e` and the tape are byte-identical in all three), but the manifest hashes the bytes
  of `ref/<id>/m.jsonl`. A gate that regenerated `run1` would therefore end with stage 8 (`manifest --update` byte-identical) failing on the first rerun, and a reference could never
  stay equal to its committed hash. Stage 3 therefore keeps a complete `<work>/kc-g0/run1` (all 28 `m.jsonl`, `meta.json`, `t.tape.jsonl`; `kc_gate.sh --force` regenerates it, after which the
  controller refreshes `refs.sha256`) and makes runs 2 and 3 afresh, compared with it channel by channel under the pass rule (`fo` is not read by the rule). The first run of a fresh work directory makes all three.
  The contract's wording "three runs, M identical per class" is met; "M bytes identical" never held (a manifest key over bytes that vary is the weak point: if a later plan wants the key stable it can
  have `kc_chan.normalise_dir` drop `fo`, which no rule reads, and the controller re-adds the affected keys).
- P0.12 the reference work directory does not depend on the job prefix (review finding, fix round 1): `g0.sh` computes `GW=/shared/home/hpc/ratos-esp/kc/work/kc-g0` for every track and every `GATE_PREFIX`;
  only the job names (`${GP}g0-<stage>`) carry the prefix. Before the fix the directory was `work/${GP}g0`, so the merged-tree gate (`--track m`, prefix `s2-m-`) looked for `work/s2-m-g0/run1`, found none, regenerated it
  (new `fo` values), re-pointed `host/test/kc/ref` and failed stage 8 and `manifest --check` on the 13 `ref/<id>/m.jsonl` keys. Now the merged-tree gate finds the kept run1 of the branch gate. Nothing needs to be
  passed by hand (no `GATE_PREFIX=s2-p0-`); the controller must not delete `work/kc-g0/run1` before the merge, and `--force` (which regenerates run1) must be followed by `manifest --update` of the affected keys.
  The old directory `work/s2-p0-g0` was renamed to `work/kc-g0` on the cluster (the same filesystem, so a rename); a symbolic link `host/test/kc/ref` that still points at the old name is re-made by stage 3.
- P0.12 manifest operations run on the job's own copy of `host/test/kc/refs.sha256`: the layout of a manifest is derived from its path (`<host>/test/kc/refs.sha256`, `manifest.Layout`),
  so the brief's `--manifest $KC_WORK/out/refs.sha256` would look for `ref/`, `tape/` and `scenarios/` below `$KC_WORK/out` and print `MISSING` for every repo key. Stage 8 and Step 3 therefore
  run `manifest --update` / `--add` on `host/test/kc/refs.sha256` inside the job's source copy (which `kc_noble.sh` makes fresh from the laptop file) and `cp` the result to
  `$KC_WORK/out/refs.sha256` for `--fetch`; the committed file on the laptop is only replaced by hand (Step 3) or compared (stage 8, `cmp`).
- P0.12 screening and sensitivity run their scenarios one after the other inside a job (`xargs -P 1`), not four at a time: `kc_ref.py` wipes and rebuilds the private `/home/pi` of the
  sandbox job on every run, so two `kc_ref` processes of one job delete each other's `printer.cfg` (first attempt: `screen.py` exit 3 on `m01`, `m04`, `m05`, `kc_ref: cannot build the
  private home /home/pi`). The jobs of stage 3 (`kc_ref_all.sh`, one job per scenario) and stage 2 (one job per test file) are unaffected, and the round trip and the 56 comparisons start no Klipper,
  so those stay `xargs -P 4`. Sequential screening is also the better real-time measurement (no four Klippers on one node).
- P0.12 `g0.sh` details the brief left open: job names `${GP}g0-inputs`, `-self-cmp`, `-self-neg`, `-self-<test file>`, `-vcmp`, `-real-m`, `-real-cw`, `-acc`, `-r4`, `-rt`, `-rnd`, `-sens-<variant>`, `-manifest`
  (all noble jobs except the two `jogelab-py.sh` ones); scripts that run in the sandbox are text in `g0.sh` (a heredoc each, written to `$KC_WORK` by the job, Python in them uses double
  quotes only); the job prints its data between `<name>-begin` and `<name>-end` marker lines and the laptop turns that into table lines with `sed`, `grep`, `awk`; stage 2 starts the ten
  `kc_ref` test jobs in the background (`xargs -P 4`) and runs the `kc_cmp` tests, the negative suite and the two shell self-tests meanwhile; the five sensitivity variants are `fma`, `pow2mul`, `sumnaive`,
  `all` and `record` (`base` is the reference), each compared on `m` (and `m2`) only, and every one of the 28 x 5 results must be present; stage 6 runs a copy of each scenario without `expect.class_sizes` (a
  flag-overridden run is otherwise held to the default run's class sizes, P0.4), channel `m` only, `--feed-rounding exact` and `ms`, compared as `kc_cmp compare --ref <virtual> --got <baseline> --p1-only
  --channels m --diff-count` (`--first-c 45` for every baseline serial, as for R4).
- P0.12 hand-off check (Step 4): `sha256sum` of `host/test/kc/tape/w1.tape.jsonl` equals the `w1.tape.jsonl` line of `HANDOFF.sha256` (`b4f08d27...76e3`), so nothing was republished. The hand-off's
  `scenario/w1.json` is the P0.3 copy and lacks the `expect.class_sizes` that P0.4 added to `host/test/kc/scenarios/w/w1.json`; P1.19 reads only `w1.tape.jsonl` and `w1.m.jsonl`, so it was left alone.

## Rules and corrections added by the final review (2026-12-03)

The whole-branch review of plan 1 (62b947b..0841614) found nothing that makes a recorded verdict wrong; these are the rules it asks later plans to know
about, in the order of its findings. The full list of what was fixed, what was only documented and what moved to plan 2 is in `kc-as-built.md`.

**run1 is the frozen reference, and its keep-probe is fragile (I1).** G0 stage 3 keeps `<work>/kc-g0/run1` only when ONE ssh probe (`g0_run1_complete`, `g0.sh`;
`ssh -o BatchMode=yes`, no `ConnectTimeout`) exits 0. Its output goes to `/dev/null`, and every non-zero exit takes the regenerate branch: an ssh failure (255), a scenario id in the
laptop's `scenarios/` that run1 does not hold (adding scenario 29 makes the probe fail), or one missing file. `kc_ref_all.sh` then replaces every `<run1>/<id>` with new output
(`rm -rf $OUT/$id; cp -r ...`). 13 of 28 `m.jsonl` differ between runs in the field `fo` (amendment 88) and `refs.sha256` hashes the bytes, so a regenerated run1 never matches the
committed keys: G0 stages 1 and 8, G2's merged-tree manifest check and `kc_gate.sh all` fail until the controller re-keys those 13 files (the references stay class-equal, and the keys can
be re-added with `manifest --update`; what is lost is the frozen identity that the manifest chain rests on). Policy until plan 2 Task 0 makes the probe three-valued (0 keep; 1 run1 absent,
generate; anything else a FAIL; `--force` moves the old directory to `run1.prev.<date>` first; `-o ConnectTimeout=15`): (1) do not run G0 stage 3 or `kc_gate.sh all` while ssh to the
cluster is unreliable; (2) copy run1 before adding a scenario (a new scenario also needs the other constants of the corpus list in `kc-as-built.md`); (3) a second copy exists: a tar archive
of the 28 reference directories (layout `run1/<id>/...`, 162,434,081 bytes) on the owner's NAS share, folder `stage2-backups`, file `kc-g0-run1-20261203.tar.gz`, with
`kc-g0-run1-20261203.tar.gz.sha256` beside it (sha256 `7b4fe8346c15170815341353211d0493b25136334657854947dc6643b847f71f`, checked with `sha256sum -c`; restore with `tar xzf` into
the `kc-g0` work directory after moving a damaged `run1` away, then `manifest --check`); (4) the cluster copy lies in the cache pool export, and the review could not confirm that the
owner's offsite backup covers it. The sentence "stage 3 regenerates it only when it is incomplete or under `--force`" in the P0.12 reference-location entry above is corrected accordingly.

**`cpu_per_1000_steps_ms` is inert and must stay 0 (I5, contract amendment 90).** The CLI flag `--cost-per-1000-steps-ms`, the scenario field and the `meta.json` field are accepted and
recorded, but `hooks.py` (`HookedLib`, the `itersolve_generate_steps` wrapper) charges `fabs(n) * cost / 1000 / 1000` from the RETURN VALUE `n`, and the vendored
`itersolve_generate_steps` returns 0 or the error code of `stepcompress_append`, never a step count (all 6,235 rows of W1's tape carry `"r":0`). `StepCostCase` in `test_vtime.py`
drives a fake library that returns 2500 and so pins behaviour the real library cannot show. All 28 scenarios set 0. Plan 2 Task 0 rejects a non-zero value and tests the real library; the
invariance sweep needs only the per-command cost, which works.

**Other deviations and rules (F10).**
- `kc_noble.sh` sets no `PYTHONHASHSEED`, although spec 5.3.2 says the reference runs with `PYTHONHASHSEED=0`. Harmless today (the pinned Klipper iterates no set of strings on the hot
  modules, and three identical G0 runs would show it); record the deviation or add `--setenv PYTHONHASHSEED 0`.
- `POW2MUL_FILES = ('toolhead.py', 'kinematics/extruder.py')` rewrites 7 of the 12 `pow2` rows. The thermistor `y**2` (`thermistor.py:64`, reached on every owner-chain run) and the four
  bed_mesh radius terms stay `**2`, so G0 stage 7 does not test "every `x**2` as `x*x`" (spec 5.8.8), only those 7 sites.
- Rule P3 compares `min_clock` and `req_clock` only when both sides are non-null (`rules.py:81`): a core that drops the clocks of Python-sent records passes; the test pins only the
  direction in which the reference is null (PH3).
- `compare` prints `kc_cmp <ch> absent on both [ok]` for a channel absent on both sides when `--classes` is not given (including `m`), and its PASS line lists every requested channel,
  also those never compared (PH4); P5 is satisfied when neither side has `allocate_oids` or `finalize_config`.
- The 21 `.gcode` inputs (`m01` to `m20`, `w1`) and `host/tools/kc_cmp/*.py` are not keyed in `refs.sha256` (PH13); an edited `.gcode` is caught only because G0 stage 3 compares fresh runs
  with the frozen run1, and `test_manifest.py` asserts that `.gcode` is not UNKEYED.
- The S channel keeps `configfile` and `fastconfig` only as a sha256 over canonical, key-sorted JSON (spec 5.8.1), which erases the option order, so G4's "settings equals Klipper's
  `configfile.settings` (touched options in the same order)" cannot be evaluated from the committed references (PH10); plan 2 adds an artifact written at `klippy:ready` and re-keys once.
- Contract 5.4 says "no Python runs on the laptop", but `host/tools/jogelab-shard.sh` (the owner's tool) runs `python3 -c 'import json,sys; ...'` locally per shard (GM15): state the one
  exception or have the owner switch to `printf %q` as `jogelab-py.sh` does.

## Seam spike

Task P0.11 (`host/tools/kc_ref/seams.py`, test `test_seams.py`; SPEC 5.8.6, risk 12; not a G0 criterion). `seams.py --scenario <json>` runs the
scenario's config through `kc_ref.main` in virtual time with an empty script and one added G-code line, `KC_SEAM_RUN` (registered by a patch of
`GCodeDispatch.__init__`), whose handler makes the three attempts after `klippy:ready`, each in its own try block. stdout is exactly the three
verdict lines; details (the scripted values, the fake's rows, the G-code output) go to stderr. Job `s2-p0-seam2`, scenario `c00` (the owner chain),
Klipper 2817b348:

```
seam adc: holds
seam probe: holds
seam tmc: holds
```

No seam failed, so there is no cause to record. What each verdict rests on:

- **adc** holds. `MCU_adc._handle_analog_in_state` of the extruder thermistor (`ATC Semitec 104NT-4-R025H42G`, from `heaters.lookup_heater('extruder').sensor.mcu_adc`)
  was called with the ADC value of 200 C (`calc_adc(200.0)` divided by `_inv_max_adc`: 2838) at print time 2.0; `Heater.get_status()['temperature']` went
  from 0.0 to 200.0 (`temperature_callback`, the PID `temperature_update` and `Heater.set_pwm` ran unmodified; the target is 0, so no PWM command followed).
- **probe** holds. `ProbeSessionHelper.run_probe` replaced by a lookup of the toolhead's (x, y) in a table (default z 1.25) that appends the position to
  `self.results`; `gcode.run_script_from_command('PROBE')` then ran the real `cmd_PROBE`, `run_single_probe` and the session start and end, and
  reported `Result is z=1.250000`. Nothing needed a homed Z because the replaced function is the only caller of `_probe`.
- **tmc** holds. `MCU_TMC_uart.set_register` wrapped so `printer.get_start_args()['debugoutput']` is None only while the real body runs (restored in
  a `finally`); `tmcuart_send_cmd` of every bitbang uart behind a `tmc2209` object (every row of the fake has oid 2) replaced by a recording fake that counts writes
  into IFCNT and answers reads through the uart's own `_encode_write`. `SET_TMC_CURRENT STEPPER=stepper_x CURRENT=0.5` produced exactly the real
  sequence: an IFCNT read, one write of IHOLD_IRUN (`minclock` 42000000) and the IFCNT read that checks it, then
  `Run Current: 0.49A Hold Current: 0.49A`. The retry loop, the IFCNT comparison and `_encode_write` are Klipper's own.

Reading: the three seams of 5.8.6 work in the pinned fork without editing a Klipper file, so the standalone-oracle fallback of 5.8.6 is not needed for
them. The spike proves the call path only: the scripted ADC time series, the surface tables, the model chip and the comparator rows (`tmcuart_send`
decoded lines) are plan-later work, and the temperature_mcu and trsync/endstop seams of 5.8.6 were not tried. `seams.py` exits 3 only when `kc_ref` itself cannot run the scenario (2 for a missing or invalid
scenario file or argument).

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
