# Stage 2 kc: as built, plan 3 gate track (P4, gates G5, G6 and G7)

Written by Task G.16 (Steps 1 to 4) on branch `s4-gate`, the close of the gate track (G.1 to G.15, checked here). Contract means
`docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 156. Files of the track: `host/tools/kc_gate/g5.sh`, `g6.sh`,
`g7.sh`, the shared library `g5_lib.sh` (Changes 57), the helper scripts `g5_inputs.sh`, `g5_pi.sh`, `g5_cmp.sh`, `g5_run.sh`, `g5_fuzz.sh`, and the
G5-G7 fixtures of `host/tools/kc_gate/test_gate.sh`. No `g6_*.sh` or `g7_*.sh` helper exists: the gate goes in through `gx_set <5|6|7>` and the
helpers' arguments.

Commits of the track (first parent of `s4-gate`): `ae9dbbd` G.1, `e2ff212` G.2 and `d1fe4a5` its fix, `b3c5b94` G.3, `85b37fc` G.4 and `eedd808` its fix
(the gate A marker; G.5 committed nothing), `5d98a4f` G.6 and `9c46434` its fix, `aae52bf` G.7, `e0a5901` G.8, `1dee71a` G.9, `7cb39d9` G.10 and
`9981efa` its fix (the gate B marker; G.11 committed nothing), `fde6256` G.12 (the gate C marker; G.13 committed nothing), `abc0a39` G.14 (the gate D
marker; G.15 committed nothing), `646cc57` HO-A, `d0d176c` HO-B; then this note. The verdicts of section 2 were taken on the clean committed tree
`d0d176c` (Steps 1 and 2); Step 4 reran only the `paths` stages on this note's commit. Status: every branch gate that the contract lets `s4-gate`
run passes; the merged-tree G7 verdict after HO-D (Step 5) is the controller's and is appended here later (section 4).

## 1. Frozen interfaces as built

Textual form: `GP` is the job prefix (`s2-p4-gate-` on this branch, `s2-m-` on the merged tree), `<tag>` is `g5`, `g6` or `g7`, `GX_CL` is
`/shared/home/hpc/ratos-esp/kc`. Every job writes its lines to `$LOG/<name>.lines` and its exit status to `$LOG/<name>.rc`; a stage that runs a job
calls `gx_ran` first, so a job that printed every expected line and was then killed never passes. The judges are pure functions of a lines file,
print table lines only and never call a job; `test_gate.sh` feeds them canned text. DRY rule (Changes 80, G.1): under `--dry-run` every stage
function of `g5.sh`, `g6.sh` and `g7.sh` prints the commands it would run and returns 0; it never calls `kc_partial` or a judge there.

### Library variables and tables (G.1, G.12, G.14)

`gx_set <n>` sets `GX_N`, `GX_TAG` (`g<n>`) and calls `g<n>_tab`. Constants of `g5_lib.sh`: `GX_PROGRAMS=1000` (5.6), `GX_DETN=20` (the determinism
sample), `GX_TOKENS="p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom p4msh"`.

| variable | G5 (`g5_tab`) | G6 (`g6_tab`) | G7 (`g7_tab`) |
|---|---|---|---|
| `GX_IDS` | `m01`..`m40` | `h01`..`h10` | `p01`..`p12` |
| `GX_SOBJ` | `toolhead,gcode_move,extruder` | `toolhead,gcode_move,extruder,query_endstops` | `toolhead,gcode_move,extruder,bed_mesh` |
| `GX_OVR` | empty | `h07:probe h08:probe h09:probe h10:probe` | `p01:probe p09:cfg p12:exclude_object` |
| `GX_GROUPS` | the ten tokens `p4t0` .. `p4sta` | the G5 ten plus `p4hom` | all twelve |
| `GX_CANARY` | `m01:gcode_move:idle_timeout` | `h01:query_endstops:idle_timeout` | `p03:bed_mesh:idle_timeout` |
| `GX_SAN_IDS` | `m01 m17 m33` | `h01 h07` | `p03 p09` |
| `GX_FUZZ` | `moves` | `-` | `surf` |
| `GX_NEED` | `HO-B` | `HO-B` | `HO-C` |
| `GX_TCLASS` | 0 | 1 | 0 |
| `GX_HOMES` | 1 (the home `fuzz`) | 0 | 0 |

The stage functions are one-line wrappers `stage_G<n>_<stage>() { gx_set <n>; gx_<stage>; }` (`sanitizers` calls `gx_san`); `paths` and `old` are the
shared `kc_stage_paths` and `kc_stage_old` of `lib.sh`.

### Job helpers, parsers and the branch rules (G.1, G.2)

| function | what it does |
|---|---|
| `gx_paths` | `GX_PI=$GX_CL/work/${GP}<tag>-pi/out/pi`, `GX_OUT`, `GX_SANOUT`, `GX_CKOUT`, `GX_FZOUT` = `$GX_CL/work/${GP}<tag>-<out\|sanout\|ckout\|fzout>`, `GX_GOT=$GX_CL/work/${GP}<tag>-compare/out/got`, `GX_INPUTS=${KC_INPUTS:-$GX_CL/inputs}` |
| `gx_jt <node> <name> "<targets>" "<cmd>"`, `gx_nj <name> <kc_noble args>`, `gx_bg`, `gx_nbg` | one `jogelab-test.sh` job (`kc_jt`) or one noble job; lines and rc files; background forms (foreground under DRY) |
| `gx_ran <stage> <name>` | 0, or up to three `[FAIL` lines of the job and `<tag> <stage> [FAIL: job <name> exit <rc>]` |
| `gx_sec <file> <marker>`, `gx_kv <file> <label> <id> <key>`, `gx_lab <file> <label> <id>` | the section between `<marker>-begin`/`-end`; a `key=value` of the last `<label> <id>` line; the rest of that line |
| `gx_branch_name`, `gx_branch_group <branch>` | the branch; the unit tokens judged in full on it: `p4t0` plus the track token (`s4-base`, `s4-num`, `s4-gate`: `p4t0` only); rc 1 for a name outside 2.1 |
| `gx_plan` | under `--branch` sets `GX_BR`, `GX_OWN`, or prints `<tag> branch [FAIL: --branch on <name>: not a track branch of 2.1]` |
| `gx_need <HO-x> <label>` | 0 off a branch or with the hand-off in the history (`kc_hand_off_present`); else the partial note `<tag> <label> needs <HO-x>` and 1 (under DRY the `[info]` line `<tag> <label> would be partial: needs <HO-x>` and 0) |
| `gx_ids <label>` | `GX_RUN_IDS` from `GX_IDS` and the `KC_IDS` knob of 8.4 (see section 3) |
| `gx_sobj <id>` | `GX_SOBJ` plus `,<object>` of the id's `GX_OVR` word |
| `gx_fzcat <files...>` | the readable files one after another (a missing file reads as no lines) |
| `gx_block`, `gx_cmp_fail`, `gx_num_eq`, `gx_run_fields`, `gx_run_line`, `gx_group_n` | the compare block of an id; the first failing `kc_cmp` tag; awk `==`; `<end> <lines> <s> <t>` of a `run done` line; the last `run <id> rc=` line; the passed count of a group line |

### Judges, in stage order (the table lines are contract 8.2 and 8.3)

| stage | judge | reads |
|---|---|---|
| 1 `inputs` | `gx_judge_inputs <file> <family\|->` | `g5_inputs.sh` sections; the pin test is one call of `kc_fuzz_dropped_check` (`lib.sh`, Changes 11); the `refs.sha256` key line is `kc_corpus_check`'s, printed second |
| 2 `build` | `gx_build` | the two build jobs |
| 3 `unit` | `gx_check_names <listfile>`, `gx_judge_group <token> <group line> <n listed>`, `gx_judge_unit <file> "<tokens>" <full 0\|1>`, `gx_unit_partial` | `list-begin`/`list-end` and `group <t> rc=<n> <last line>` |
| 4 `pi` | `gx_judge_pi <file> <expected homes>` | `pi <id> rc=<n>`, `pidetail <id> <line>` |
| 5 `ckpt` (G5) | `gx_judge_ckpt <run lines> <cmp lines>` | `run m21 rc=<n> <last line>` and the `g5_cmp.sh` block of `m21`; verdict `kc_cmp: PASS channels=m,t classes=<refcls m21>` |
| 6 `run` | `gx_judge_run <file> <ids...>` | `inputs`, `run`, `expect` lines of `g5_run.sh` |
| 7 `compare` | `gx_judge_canary <file>`, `gx_judge_cmp_id <file> <id> <scn\|fz>`, `gx_judge_compare <file> <ids...>` | the canary lines and the per-id blocks of `g5_cmp.sh`; `kcmp <id> rc=<n>` for the K summary |
| 8 `fuzz` (G5, G7) | `gx_judge_fzref <files...>`, `gx_judge_fzdet <file>`, `gx_judge_fzrun <files...>`, `gx_judge_fzcmp <files...>` | the `RESULT`, `detres`, `det` lines of `g5_fuzz.sh`; the `run` lines of the four batch jobs; the blocks of the four compare jobs |
| 9 `sanitizers` | `gx_judge_san_unit <file>`, `gx_judge_san_run <file> <ids...>` | `asan-init <exe> <n>`, the sanitizer lines, the run, `san` and `same` lines |

`gx_judge_cmp_id` order (G.4, G.12): normalise exit, compare exit, first failing tag (with the indented `  gline:` line of PH9), the verdict line
`kc_cmp: PASS channels=<channels> classes=<refcls> s-objects=<gx_sobj id>`, with `GX_TCLASS` 1 a line `kc_cmp m T<n> <c>/<c> [ok]` per `T<n>` class of
`refcls`, n > 0 for m, t and s, `end` equal, `virtual_end` equal by awk `==`. Mode `scn` prints the id's `kc_cmp` lines and `<tag> compare <id> [ok]`
or one FAIL with the texts of row 7 (the id repeated inside the brackets); mode `fz` prints only the failing `kc_cmp` lines and `<tag> fuzz <id> [FAIL: ...]` (no id inside) and
nothing for a pass. Judges count DISTINCT ids: a repeated line never raises a count.

### Helper scripts and their labelled lines (POSIX sh, inside jobs, always `exit 0` after their lines; a usage error is exit 2)

- `g5_inputs.sh <moves|surf|->` (G.3; noble `${GP}<tag>-inputs`): `ids-begin`/`ids-end` (`kc_scn.py list`), `manifest-begin` / the
  `kc_cmp manifest --check --inputs` output / `manifest rc=<n>` / `manifest-end`, `refs-begin` / `missing <id> <file>` (for `s.jsonl`, `t.tape.jsonl`,
  `settings.jsonl`, `objects.jsonl`) / `refs-end`; for a family `fuzz-begin` / `check rc=<n> <last line of kc_fuzz_<family>.py --check>` /
  `dropped n=<lines> sha=<sha256>` (`n=- sha=-` when `--list-dropped` fails) / `fuzz-end`.
- `g5_pi.sh <moves|-> <id>...` (G.3; noble `${GP}<tag>-pi`): `pi <id> rc=<n>` per home, kept as `$KC_WORK/out/pi/<id>`; for `moves` first
  `pi fuzz rc=<n>` (the home of `fm0001`, written by `kc_fuzz_moves.py --seeds 1-1`); `pidetail <id> <line>` (three) under a failing line.
- `g5_cmp.sh [--ref-root <dir>]... [--no-k] [--sobj <list>] --got-root <dir> --channels <list> --gate <Gn> (<id>[:<s-objects>]... | --all)` (G.4,
  G.10): per id `refcls <id> <classes>`, `cmp-missing <id>` (then nothing more), `norm <id> rc=<n>`, `cmp-begin <id>` / the compare output /
  `cmp rc=<n>` / `cmp-end <id>`, `meta <id> end=<e> virtual_end=<v>`, `refmeta <id> end=<e> virtual_end=<v>` and, unless `--no-k`, `kcmp <id> rc=<n>`.
  `--all` takes the sub-directories of the reference roots that hold `s.jsonl`, so the `pi/` of a `surf` shard is never an id.
- `g5_cmp.sh --canary <id> <listed> <unlisted> <s-objects> --channels <list> --gate <Gn>` (G.7, Changes 61): five lines
  `canary <self|tmut|sframe|slisted|sunlisted> rc=<n> tag=<yes|no|-> [gline=<yes|no>]` (`gline` for `tmut` only).
- `g5_run.sh <exe> <out root> <inputs> <plain root|-> <channels|-> <each|one|shard> <pi path|-> <spec>...` (G.6): `inputs <inputs>` once, then per id
  `run <id> rc=<n> <last log line>`, `expect <id> <end>`, `san <id> <n>` and, with a plain root, `same <id> <n>` (-1: no plain directory); an unknown
  home mode prints `run <id> rc=2 g5_run: unknown home mode <mode>`.
- `g5_fuzz.sh ref <moves|surf> <a> <b>` (G.9; noble `${GP}<tag>-fz0` .. `fz7`, shard k = indexes 125k+1 .. 125k+125): writes `$KC_WORK/out/scn`,
  passes `RESULT <id> rc=<n> end=<end> ms=<n> pi=<ok|->` and `TOTAL ms=<n> programs=<n>` of `kc_fuzz_ref.sh` through (references in `out/ref`, `surf`
  homes in `out/ref/pi/<id>`). `g5_fuzz.sh det <family>` (`${GP}<tag>-fzdet`): `detres a <RESULT line>`, `detres b <RESULT line>` (40), then per id
  `det <id> rc=<n> tag=<tag|-> pass=<yes|no>`.

### Cluster directories and job names

Jobs (with `<tag>`): `${GP}<tag>-inputs`, `-build` (`kc_p4_tests`, `jogewindows`), `-runbuild` (`kc_run`, `jogelab-vm`), `-unit` (`jogewindows`),
`-pi`, `g5-ckpt` (`jogelab-vm`) and `g5-ckptcmp` (noble), `-run` (`jogelab-vm`), `-compare` (noble, `--cpus 4 --time 20`), `-fz0` .. `-fz7` and
`-fzdet` (noble, `--cpus 2 --time 20`), `-fzrun0` .. `-fzrun3` (`jogelab-vm`, 250 programs each), `-fzcmp0` .. `-fzcmp3` (noble), `-san`
(`jogewindows`), `-sanrun` (`jogelab-vm`); the shared `${GP}paths-lint` and `${GP}old`. `kc_jt` names carry a source-hash suffix (`-0f1cde97` on
`d0d176c`). Work directories `$GX_CL/work/<job name>`.

## 2. Measured numbers (tree `d0d176c`, Steps 1 and 2)

- Step 1: `bash host/tools/kc_gate/test_gate.sh` ends `gate tests: ok (553 checks)` (the fixture count `<n>` at this note's commit `aa4e2ad`; the
  final count is 556, see "Merged-tree numbers" below); `bash host/tools/kc_check_paths.sh` ends `kc_check_paths: ok (10 checks, 1 stubs)`;
  `bash host/tools/kc_gate.sh all --dry-run` exits 0 with 83 `^=== stage ` lines, 9 `^=== gate ` lines and 0 `^GATE .*: FAIL` lines, last line
  `gate: dry run, nothing executed` (its nine `[FAIL` texts are the printed command of the shared `old` stage, `[FAIL: cmake or cc_check]`, once per
  gate; none is a verdict).
- Hand-offs in the history of `s4-gate` (`kc_hand_off_present`): HO-0, HO-A, HO-M, HO-B and HO-N (the HO-B merge brought `stage2-core`'s HO-N with
  it); not HO-C, not HO-D. No stage of G5-G7 reads HO-M or HO-N.
- `KG G5 --track p4 --branch`: exit 0, no `[FAIL`, last line `GATE G5: PASS (partial: g5 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu
  p4sta)`. With HO-A and HO-B in the history G5 ran every stage in full: `g5 ckpt: m21 ran, end=eof_restart, t=126 rows [ok]` and
  `g5 ckpt: m21 tape and M classes equal [ok]` (class list `L` of `ref/m21` = `C`, 21 rows, as contract 8.2 row 5 expected and the HO-A record
  showed; its stage 7 block reads `kc_cmp t 127/127`, `kc_cmp m C 21/21`, `kc_cmp s 2/2`; the t counts differ by one for every id because
  `kc_cmp t` counts the lines of `t.tape.jsonl`, header line 0 included, and `kc_run`'s `t=` only the rows: `host/tools/kc_cmp/rules.py:238`
  `len(ref)` against `host/include/ph/kc/chan_t.h:112` `TapeLog::size`); 40 `g5 run <id>` lines (`m20`, `m24`-`m27` end `error_exit`, the other
  35 `eof_restart`; `m34` holds the longest tape, `t=2369`; `m12` the most lines, 203); the canary line;
  `g5 compare: 40 of 40 scenarios equal [ok]`; `g5 compare k: 40 of 40 scenarios equal on K [info]`; `g5 fuzz reference: 1000 programs, 0 failed [ok]`,
  `g5 fuzz determinism: 20 programs rerun, equal on m t s [ok]`, `g5 fuzz run: 1000 programs [ok]`, `g5 fuzz compare: 1000 of 1000 programs equal [ok]`;
  `g5 san unit: 390 passed, 0 failed, 0 skipped [ok]`, `g5 san run m01|m17|m33 [ok]`; `paths head d0d176c... [ok]`; `old` at the floors (ph_tests
  35839, gcode_rt_tests 8750, ratos_diff 936, gcode_rt_diff 106, cfg_tests 34169, ctest total 9, no `ph::kc` symbol, 341 kc compile commands).
- Unit counts of that run: on the branch only `g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]` is judged (8.4). Its `--list` names 390 tests:
  p4t0 2, p4run 69, p4wrt 41, p4mva 59, p4mvk 25, p4mve 32, p4gcm 38, p4mod 63, p4mcu 34, p4sta 24 (the ten G5 groups: T = 387, the merged-tree
  `g5 unit total: 387 tests in 10 groups` of HO-B), p4hom 3 (hom's A-set), p4msh 0; the sanitizer unit run executes all 390.
- `KG G6 --track p4 --branch --only 1,2,3,4,8,9` (HO-B in the history, contract 8.4): exit 0, no `[FAIL`, stages 1-4, 8, 9 `[ok]`
  (`g6 inputs` without fuzz lines, `g6 build` both, `g6 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]` with the partial note
  `g6 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom`, `g6 pi: 10 private homes built [ok]`, `paths`, `old`), last line
  `gate: stages 1,2,3,4,8,9 done (partial run, no verdict)`.
- `KG G7 --track p4 --branch` (HO-C not in the history): exit 0, no `[FAIL`, stages 1-4, 9, 10 and the unit part of stage 8 `[ok]` (`g7 inputs`
  with `fuzz surf: 1000 seeds, generator deterministic` and `0 dropped seeds match the pin`, `g7 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]`,
  `g7 pi: 12 private homes built [ok]`, `g7 san unit: 390 passed, 0 failed, 0 skipped [ok]`), last line `GATE G7: PASS (partial: g7 unit needs p4run
  p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom p4msh, g7 run needs HO-C, g7 compare needs HO-C, g7 fuzz needs HO-C, g7 san run needs HO-C)`.
- `g5 compare k` counts: G5 40 of 40 (this run); G6 and G7 compare nothing on `s4-gate` (contract 8.4:
  their run stages are left out by `--only` or stop at `needs HO-C`), so their counts come from the merged tree (HO-C for G6; HO-D for G7, Step 5).
- Wall times (laptop clock, from the first stage line to the verdict line): G5 2910 s (48.5 min): inputs 24 s, build 199 s, unit 135 s, pi 11 s,
  ckpt 184 s, run 173 s, compare 84 s, fuzz 1161 s, sanitizers 543 s, paths 20 s, old 347 s. The fuzz stage: references and determinism side by side
  412 s (nine noble jobs), the `kc_run` batch 548 s (four `jogelab-vm` jobs of 4 CPUs, run one after another on the 4-CPU node), the four compare jobs
  and the laptop judge 201 s. G6 (`--only 1,2,3,4,8,9`) 503 s. G7 799 s (stages 5-7 and the run part of 8 stop at `needs HO-C` before any job).
- Data size of a G5 run: 2.5 GB in `$GX_CL/work/s2-p4-gate-g5-*` without the job source copies (3.6 GB with them): the `kc_run` channel output
  0.73 GB (`g5-fzout` 724 MB, `g5-out` 7.5 MB; contract 8.5's ESTIMATE was 0.7 GB), the eight reference shards about 113 MB each (references,
  scenarios, logs), the four compare shards about 210 MB each (normalised got copies), `g5-fzdet` 98 MB.

## 3. Deviations and the contract questions this plan settled

1. `<T>` of `<tag> unit total` counts only the listed names that start with a token of the gate's own group list (Changes 58): the executable also holds
   the later gates' tests (on this tree `p4hom` 3), which are name-checked against all twelve tokens and not counted.
2. G6 and G7 repeat the sanitizer unit part (`g6 san unit`, `g7 san unit`, Changes 60), so the stage prints an `[ok]` on a branch before its hand-off.
3. Additions to the contract's tables: the second ckpt job `${GP}g5-ckptcmp` (Changes 59) and the helper `g5_fuzz.sh` (Changes 57); the library
   `g5_lib.sh` itself (Changes 57) and the table constant `GX_DETN=20` (G.9; the helper keeps the literal `1 20` of 5.6).
4. FAIL rows that the tables of 8.2-8.4 do not list (each a stage-internal criterion; none adds or changes a pass line):
   - `<tag> fuzz [FAIL: <k> programs, expected 1000]` for the reference, run and compare judges (Changes 59; G.10 used this text for the run judge
     where its brief wrote `<k> programs ran, expected 1000`);
   - `<tag> run [FAIL: KC_IDS names <id>, not a scenario of this gate]` (and the same for `compare`, Changes 59);
   - `<tag> san [FAIL: san run <id>: no plain run output]` (Changes 59), and from the `g4` pattern `san run <id> exit unknown: no run line`,
     `san run <id> has no san line`, `san run <id> has no same line` (G.8);
   - `<tag> unit <token> [FAIL: unit <token>: exit <rc>: <last line>]` and `[FAIL: unit <token>: no group line]` (G.2);
   - `<tag> pi [FAIL: <k> of <n> private homes built]` (G.3);
   - `<tag> compare [FAIL: <k> of <N> scenarios equal]` (G.7);
   - `<tag> fuzz <id> [FAIL: virtual_end <a>, reference <b>]`: the fuzz mode of `gx_judge_cmp_id` (G.4, G.10) applies the `virtual_end` check of the
     scenarios to every program, beyond row 8's evidence rule;
   - `[FAIL: fuzz determinism run <a|b> <id> ended <end> rc=<n>]`, `[FAIL: fuzz determinism <id> exit <n>]`, `[FAIL: fuzz determinism <id> no pass
     line]` and `[FAIL: fuzz determinism <k> of 20 programs compared]` (G.9; the last is Changes 59);
   - the inputs judge's `[FAIL: manifest exit <rc>]`, `[FAIL: manifest <u> unchecked]`, `[FAIL: no references section]`,
     `[FAIL: fuzz generator check: no check line]`, the ckpt judge's `[FAIL: no kc_run line for m21]`, `[FAIL: kc_run exit 0 without a run done line:
     <text>]`, `[FAIL: m21 ended <end>, expected eof_restart]`, the run judge's `[FAIL: no inputs line]`, and `gx_judge_cmp_id`'s
     `[FAIL: <id> no kc_run output]` and `[FAIL: <id> normalise exit <rc>]`;
   - with `GX_TCLASS` 1 the T-class rule in fuzz mode would print `[FAIL: no T class]`; no gate with a fuzz family sets `GX_TCLASS`, so it never shows.
5. `KC_IDS` set off a branch prints `<tag> <stage>: KC_IDS=<list> ignored (not a branch run) [info]` (Changes 59, Q14) and is otherwise ignored.
6. `gx_judge_fzref` prints one FAIL line per failing program (not only the first), so every reference drift is visible; the fzrun judge does the same;
   `gx_judge_fzcmp` prints the first failing program's lines and counts the rest.
7. Fixtures that do not run the real per-program judge at 1000 programs (laptop cost of `gx_judge_cmp_id`, about 50-65 s per 1000 ids): the G5
   stage-wiring fixture runs the fuzz stage with `GX_PROGRAMS=8` (G.10), and the G7 `1000 of 1000` fixture uses a stand-in judge through `GXE`
   (G.14); the count of 1000 stays pinned by G.9's `fz ref ok` fixture, the real judge in fuzz mode runs in the 8-program fixtures. Some run-part FAIL
   rows have no fixture of their own because the briefs fixed the check counts (G.8: `san no __asan_init in kc_run`, `san run <id> sanitizer report
   (<n> lines)`, `san run <id> exit <n>: <text>`; G.10: the count rows of run and compare and `g5 fuzz <id> [FAIL: pass line is <text>]`).
8. On a branch without the owning track's code (`s4-gate`), G6 runs `--only 1,2,3,4,8,9` once HO-B is in the history and G7 `--only 1,2,3,4,9,10`
   once HO-C is (Changes 109); `KC_IDS` is no substitute. Those runs end `gate: stages ... done (partial run, no verdict)` and leave out the sanitizer
   unit part of stage 7 (G6) and 8 (G7).
9. The `gx_*` helpers and judges (`gx_ran`, `gx_nj`, `gx_check_names`, `gx_judge_group`, `gx_judge_inputs`, `gx_judge_pi`, `gx_judge_cmp_id`,
   `gx_judge_run`, `gx_judge_canary`, `gx_judge_san_*`) are a renamed copy of `g4.sh:52-110` and the `g4_judge_*` functions, about 400 duplicated
   lines, accepted because plan 3 does not edit plan 2's `g4.sh`. The parked `g4_judge_*` minor of the deferred list (count DISTINCT ids) is the place
   where a later plan merges the two copies; the `gx_*` copy already counts distinct ids.
10. The four `fzrun` jobs each ask for 4 CPUs on the 4-CPU `jogelab-vm`, so Slurm runs them one after another (contract 2.4's one job per 250
    programs); measured 548 s for the batch (section 2).

## 4. Open

- Step 5 of G.16 (after HO-D): the controller's merged-tree verdict `bash host/tools/kc_gate.sh G7 --track m` in the `stage2-core` worktree, expected
  every line of contract 8.3's G7 paragraph and `GATE G7: PASS` with no partial note; the measured `g7 fuzz` wall time, the `g7 compare k` count and
  the final `<n> checks` of `test_gate.sh` are appended here then (commit `kc: plan 3 G.16 G7 merged-tree numbers`).
- The G6 and G7 full-run lines (`g6 compare: 10 of 10 scenarios equal [ok]`, `g7 compare: 12 of 12 scenarios equal [ok]`, the four `g7 fuzz`
  lines, the live `h01` and `p03` canaries, the san run lines) come from `s4-hom` (H.15 Step 5), `s4-msh` (B.22 Step 4) and the merged tree, never
  from `s4-gate`.

## Merged-tree numbers (Step 5, after HO-D)

The controller's merged-tree runs of 2026-12-10 in the `stage2-core` worktree (`kc_gate.sh --track m`, job prefix `s2-m-`); each ends with its
verdict line and no partial note, with no `[FAIL` line anywhere (G6 and G7 exit 0):

- G5 (milestone B, HO-B run 3) on `stage2-core` `ebe09ff`: `GATE G5: PASS`; `g5 unit total: 387 tests in 10 groups [ok]`,
  `g5 compare: 40 of 40 scenarios equal [ok]`, `g5 compare k: 40 of 40 scenarios equal on K [info]`,
  `g5 fuzz compare: 1000 of 1000 programs equal [ok]`.
- G6 (milestone C, HO-C) on `db3bd5d`: `GATE G6: PASS`; `g6 unit total: 456 tests in 11 groups [ok]`, `g6 compare: 10 of 10 scenarios equal [ok]`,
  `g6 compare k: 10 of 10 scenarios equal on K [info]`.
- G7 (milestone D, the run of Step 5): `GATE_PREFIX=s2-m- bash host/tools/kc_gate.sh --track m G7` on `a066c9a`, exit 0, last line
  `GATE G7: PASS`; `g7 unit total: 535 tests in 12 groups [ok]`, `g7 compare: 12 of 12 scenarios equal [ok]`,
  `g7 compare k: 12 of 12 scenarios equal on K [info]`, `g7 fuzz compare: 1000 of 1000 programs equal [ok]`,
  `g7 san unit: 535 passed, 0 failed, 0 skipped [ok]`.
- `compare k` counts of the three gates (section 2 left G6's to HO-C and G7's to Step 5): G5 40 of 40 (branch and merged tree), G6 10 of 10,
  G7 12 of 12.
- G7 wall time. Stage end stamps (local clock, from the `G7-<n>.table` files of the run's job directory): inputs 22:18:28, build 22:28:31,
  unit 22:35:55, pi 22:36:29, run 22:43:41, compare 22:44:28, fuzz 23:13:45, sanitizers 23:31:34, paths 23:32:01, old 23:42:47. The `g7 fuzz`
  stage took 1757 s (29 min 17 s), the whole gate about 1 h 25 min (22:17:22 to 23:42:47; the other stages from the stamps: build 603 s,
  unit 444 s, pi 34 s, run 432 s, compare 47 s, sanitizers 1069 s, paths 27 s, old 646 s).
- `bash host/tools/kc_gate/test_gate.sh` ends `gate tests: ok (557 checks)`, the final `<n>`: 553 at this note's commit `aa4e2ad`, + 2 by gate
  fix `7250598`, + 1 by gate fix 2 `a18e45a`, + 1 by the final review fix (next section).
- Trees: G5's and G6's trees hold neither gate fix; G7's `a066c9a` holds gate fix 1 (`9902cdf`) and contract entry 157, and gate fix 2 was merged after
  it (`d870efd`), in functions that no G5-G7 stage calls. Neither fix changes a printed line of a judgement that does not race.

## Gate fixes after the note

1. Gate fix `7250598` (`kc: gate fix: judge pipelines read their input to the end (SIGPIPE under pipefail, Changes 79)`, merged into
   `stage2-core` as `9902cdf`). What: in `host/tools/kc_gate/g5_lib.sh` the verdict checks of `gx_judge_cmp_id` and `gx_judge_ckpt` and the
   summary checks of `gx_judge_group` and `gx_judge_san_unit` count with `grep -c`, which reads its input to the end, and test the count
   fail-closed (`[ "${n:-0}" -gt 0 ]`); every printed line, FAIL text and return code is unchanged. Why: under the `set -uo pipefail` of
   `kc_gate.sh`, `printf '%s\n' "$block" | grep -qxF "$verdict"` lets grep exit at the matching line while bash's printf, which writes a
   multi-line block in several write() calls, is still writing; printf dies by SIGPIPE (141), the pipeline fails and the judge prints
   `[FAIL: pass line is <the verdict itself>]` for a compare that passed. Found when `s4-msh`'s `KG G7 --branch` run 1 rejected fuzz program
   `fs0899`, whose block held the exact PASS verdict (once in about 3,100 judgements of that run; about 7 in 40,000 judgements of a real-sized
   block, measured on the cluster, contract entry 157). Fixtures (2 checks of `test_gate.sh`): a block with the verdict on its first line
   followed by 192 KiB of channel lines, through the real `gx_judge_cmp_id` in fuzz mode and the real `gx_judge_ckpt`, under `set -uo pipefail`.
2. Gate fix 2 `a18e45a` (`kc: gate fix 2: judge pipelines in the frozen gate files read their input to the end (contract entry 157)`, merged as
   `d870efd`). Contract entry 157 (amends 3.2 and 3.5) lets the gate track change the same idiom in six lines of files it otherwise does not
   own (line numbers as at `74763f9`): `host/tools/kc_gate/g4.sh:659` (`g4_judge_cmp_id`, the verdict of every G4 compare scenario),
   `host/tools/spikes/kc_timing/kc_p10_cluster.sh:228`, `:763` and `:765` (the GCH digest checks), `host/tools/kc_gate/g0.sh:693`
   (`stage_G0_roundtrip`) and `host/tools/kc_gate/g2.sh:517` (`stage_G2_replay`); each takes a count read to the end and tests it with the same
   polarity. Fixture (1 check): `g4_judge_cmp_id` over an `m01` block whose verdict is the first line, followed by 210,210 bytes of channel
   lines. A replay of the old and new `kc_p10_cluster.sh` condition lines on four cluster nodes, 20,000 runs per form on each: the old pc line
   took the FAIL branch 6 times in 80,000, the old identity lines 14 times in 80,000, the new lines 0 times.
3. Final review fix (`kc: plan 3 final review fix (gate): stage ckpt clears its output directory before kc_run`; finding G-gate
   `g5_lib.sh:634`). What: the run string of G5 stage 5 `ckpt` (`gx_ckpt`) begins `rm -rf $GX_CKOUT/m21 && mkdir -p $GX_CKOUT/m21 && `, as
   `g5_run.sh` clears `<out>/<id>` before each of its runs; no stage line, FAIL text or return code changes (a failing `rm` or `mkdir` puts its
   non-zero status on the `run m21 rc=<n>` line, which the judge already fails), and `all --track m --dry-run` still prints 83 stage and 9 gate
   lines. Why: `kc_run` only creates its `--out` directory and `g5_cmp.sh` copies the whole `<got-root>/m21` into the compare, so a file left
   by an earlier run under the same prefix (the `t.tape.jsonl` of the last G5 run in `s2-m-g5-ckout/m21`, say) was compared as this build's
   output when a regression stopped writing it, and the stage printed `g5 ckpt: m21 tape and M classes equal [ok]`; every other `kc_run` call
   of G5-G7 goes through `g5_run.sh`. Fixture (1 check of `test_gate.sh`): the run string that `gx_ckpt` sends is run by sh in a scratch build
   directory with a stub `kc_run` that writes `m.jsonl` alone, over an out directory that holds a stale `t.tape.jsonl`; the canned compare job
   must see `m.jsonl` only (the old run string left `m.jsonl t.tape.jsonl` and both `[ok]` lines). The G5 canned-run fixture pins the new run
   string.
