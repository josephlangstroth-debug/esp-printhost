# Gate track as built (stage 2 plan 2, G.1 to G.5)

Branch `s3-gate`, files `host/tools/kc_gate/g4.sh`, `g4_inputs.sh`, `g4_pi.sh`, `g4_run.sh`, `g4_compare.sh`, `g4_therm.sh`, the G4 checks of
`test_gate.sh`. Gate G4 compares the config phase of the 32 scenarios (`c00`-`c04`, `m01`-`m20`, `w1` and its six variants) with the references. Every
judge is a pure function of a lines file and is fed canned text by `test_gate.sh`; the helper scripts run only inside cluster jobs. Status at the end
of G.5: the branch run passes and the merged-tree run passes (`kc_gate.sh G4 --track m` ends `GATE G4: PASS`, no `partial`): the first PASS was on tree
`c41fe8a`, and `a008e3e` then narrowed the P2 reduction to class C (`rules.py`, `test_cmp_cli.py`) and passed again (section 2). The binding merged-tree verdict
is the M.1 run, the controller's G4 run on the merged tree after the final fix wave; nothing else is open (`## Open`).

## 1. Frozen interfaces as built

Textual form: `GP` is the job prefix (`s2-p3-gate-` on the branch, `s2-m-` on the merged tree), `$G4_CL` is `/shared/home/hpc/ratos-esp/kc`. Every job
writes its lines to `$LOG/<name>.lines` and its exit status to `$LOG/<name>.rc`; a stage that runs a job calls `g4_ran` first, so a job that printed
everything and was then killed never passes.

### Job helpers and shared parsers

| function | input | output |
|---|---|---|
| `g4_jt <node> <name> <targets> <cmd>` | one `jogelab-test.sh` job through `kc_jt` | lines and rc files; under DRY only the command |
| `g4_nj <name> <kc_noble args>` | one noble job | lines and rc files; under DRY only the command |
| `g4_bg`, `g4_nbg` | the same, in the background (foreground under DRY) | the caller waits |
| `g4_ran <stage> <name>` | the rc file of the job | 0, or up to three `[FAIL` lines of the job and `g4 <stage> [FAIL: job <name> exit <rc>]` |
| `g4_sec <file> <marker>` | `<marker>-begin` and `<marker>-end` lines | the lines between them |
| `g4_lab <file> <label> <id>` | `<label> <id> <value...>` lines | the value of the last such line, fields joined by one space |
| `g4_kv <file> <label> <id> <key>` | `<label> <id> k=v ...` lines | the value of `<key>` on the last such line |
| `g4_cmp_count <block> <channel>` | `kc_cmp <channel> ... <n>/<n> [ok]` | the first number, empty when absent |
| `g4_cmp_two <id>` | an id | exit 0 two MCUs (`c00`-`c04`, `w1*`), 1 one MCU (`m01`-`m20`), 2 anything else |
| `g4_paths` | the prefix | `G4_PI`, `G4_OUT`, `G4_GOT`, `G4_SANOUT`, `G4_INPUTS` (the cluster directories below) |
| `g4_plan`, `g4_cross <label>` | `--branch` and the branch name | `G4_BR`, `G4_FULL`, `G4_GROUP`; the partial note `g4 <label> needs <tracks>` |

The branch table (contract 8.3), as printed:

```
g4_branch_stages: s3-base "10,11 -"; s3-core, s3-mcu, s3-motion, s3-io, s3-misc "1,2,3,4,9,10,11 <own group>"; s3-gate "1,2,3,4,9,10,11 core"
g4_branch_needs:  s3-core "mcu motion io misc"; s3-mcu "motion io misc"; s3-motion "io misc"; s3-io "motion misc"; s3-misc "motion io";
                  s3-gate and s3-base "every track"; any other name returns 1
```

### Judges, in stage order (the table lines are the contract)

| stage | judge | reads | prints |
|---|---|---|---|
| 1 | `g4_judge_inputs` | `g4_inputs.sh` sections `ids`, `manifest` (with `manifest rc=<n>`), `refs` (`missing <id> <file>`) | `g4 inputs: <n> scenarios [ok]`, `g4 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]`, `g4 inputs: <N> references hold settings.jsonl and objects.jsonl [ok]`; the refs.sha256 key count line (`kc_corpus_check`) comes between the first and second |
| 2 | `stage_G4_build` | the two build jobs | `g4 build musl: kc_p3_tests [ok]`, `g4 build glibc: kc_run [ok]` |
| 3 | `g4_check_names`, `g4_group_n`, `g4_judge_group` | `list-begin`/`list-end` names and `group <t> rc=<n> <last line>` | `g4 unit <t>: <n> passed, 0 failed, 0 skipped [ok]` per group, then `g4 unit total: <T> tests in five groups [ok]` (no total on a branch) |
| 4 | `g4_judge_pi` | `pi <id> rc=<n>` (and `pidetail <id> <line>`) | `g4 pi: <N> private homes built [ok]` |
| 5 | `g4_judge_run` | `inputs <dir>`, `run <id> rc=<n> <last log line>` | `g4 run: inputs <dir> [ok]`, then `g4 run <id>: objects=<o> settings=<s> events=<e> k=<k> startable=true [ok]` per id |
| 6 | `g4_judge_canary`, `g4_judge_cmp_id`, `g4_judge_compare` | `canary <id> self rc=<n>`, `canary <id> emut\|smut rc=<n> tag=<yes\|no>`, per id `cmp-begin`/`cmp rc=<n>`/`cmp-end`, `norm <id> rc=<n>`, `meta <id> m= m2= e= k= cfg= obj=`, `lines <id> m=<n\|-> m2=<n\|->` | `g4 compare canary: self-compare pass, E mutation rejected, settings mutation rejected [ok]`, the `kc_cmp` lines of each block, `g4 compare <id> [ok]`, `g4 compare: <N> of <N> scenarios equal [ok]` |
| 7 | `g4_judge_labels` | the `label <text>` and `labels: <n> distinct` lines of `kc_cmp labels --cut config`, the `label <text>` lines of `./kc_run --list-labels` | `g4 labels: <n> reference labels, all in the table [ok]` |
| 8 | `g4_judge_therm_unit`, `g4_judge_therm` | the last line of the unit job; `therm <name> got=<n> ref=<n>` | `g4 thermistor unit: 4 passed, 0 failed, 0 skipped [ok]`, then `g4 thermistor <name> min_value=<min> max_value=<max> [ok]` for `heater_bed`, `extruder`, `bare1` |
| 9 | `g4_judge_san_unit`, `g4_judge_san_run` | `asan-init <exe> <n>`, the sanitizer lines, `run`, `san <id> <n>`, `same <id> <n>` | `g4 san unit: <n> passed, 0 failed, 0 skipped [ok]`, `g4 san run c00 [ok]`, `g4 san run m01 [ok]` |
| 10, 11 | the shared `paths` and `old` of `lib.sh` | | the `paths ...` and `old ...` lines |

Judging order inside a stage is part of the contract: stage 5 counts the run lines first; stage 6 judges the canary first (a failing canary is the only
line), then per scenario the `norm` exit status, the compare exit status, the failing tag, the verdict text, `n > 0` per channel, the four counts against
`meta.json`, the two line counts against the class C counts; stage 9 judges per id the exit status, the sanitizer lines, the `same` line.

### Helper scripts (POSIX sh, inside jobs, always exit 0 after their lines)

- `g4_inputs.sh`: sections `ids-begin`/`ids-end`, `manifest-begin`/`manifest rc=<n>`/`manifest-end`, `refs-begin`/`missing <id> <file>`/`refs-end`.
- `g4_pi.sh`: `pi <id> rc=<n>` per scenario (a copy of the private home is kept as `$KC_WORK/out/pi/<id>`), `pidetail <id> <line>` for a failure.
- `g4_run.sh <exe> <out dir> <pi root> <inputs> <plain out dir or -> <ids|all>`: `inputs <dir>`, then per scenario `run <id> rc=<n> <last log line>`,
  `san <id> <n>`, and with a plain out dir `same <id> <n>` (-1: no plain directory).
- `g4_compare.sh <out root>`: the `canary` lines, then per scenario `cmp-missing <id>` or `cmp-begin <id>` / `kc_cmp compare` output / `cmp rc=<n>` /
  `cmp-end <id>`, `norm <id> rc=<n>`, `meta <id> ...`, `lines <id> ...`. Every `kc_cmp compare` of it (the six canary runs and the per-scenario ones) passes
  `--gate G4`, so an allow-list entry whose `removed_by` is G4 or earlier fails the run (final fix wave, section 3 item 8).
- `g4_therm.sh <got root> <name:id:oid:min:max>...`: `therm <name> got=<n> ref=<n>` (`-` for a missing file).

### Cluster directories and job names

- `$G4_CL/work/${GP}g4-pi/out/pi` (private homes, stage 4), `${GP}g4-out` (kc_run output, stage 5), `${GP}g4-sanout` (sanitized output, stage 9),
  `${GP}g4-compare/out/got` (normalised copies, read by stage 8; `<id>` below it). Inputs: `$G4_CL/inputs`.
- Jobs: `${GP}g4-inputs`, `-build`, `-runbuild` (also stage 7's `--list-labels`), `-unit` (also stage 8's thermistor unit part), `-pi`, `-run`,
  `-compare`, `-labels`, `-therm`, `-san`, `-sanrun`. Node assignment: units on `jogewindows`, `kc_run` only on `jogelab-vm`, `kc_cmp` and `kc_ref` in
  the noble sandbox.
- Partial notes on a branch: `g4 run needs <tracks>`, `g4 compare needs ...`, `g4 labels needs ...`, `g4 thermistor needs ...`, `g4 san run needs ...`,
  with `<tracks>` from `g4_branch_needs` (`every track` on `s3-gate`); the verdict reads `GATE G4: PASS (partial: g4 run needs every track, ...)`.

## 2. Measured numbers

First merged-tree run `kc_gate.sh G4 --track m` on the committed tree `c41fe8a` (375 s wall; its transcript `host/test/kc/out/g4-merged.txt`, gitignored, was
overwritten by the rerun on `a008e3e` below), ending in `GATE G4: PASS`: no `partial` (`grep -c partial` prints 0), no `[FAIL`, `g4 run <id>: ... startable=true [ok]` for all 32 ids, the canary line,
`g4 compare: 32 of 32 scenarios equal [ok]`, `g4 labels: 235 reference labels, all in the table [ok]`, `g4 thermistor unit: 4 passed, 0 failed, 0 skipped [ok]`
and the three thermistor lines (`heater_bed` 12005/32303, `extruder` 652/32332, `bare1` 1290/32303), `g4 san unit: 335 passed ...`, `g4 san run c00 [ok]`,
`g4 san run m01 [ok]`, and the shared `paths` (`paths head c41fe8a...`) and `old` lines (ph_tests 35839, gcode_rt_tests 8750, the RatOS differential 936, the synthetic gcode_rt differential
106, cfg_tests 34169, `ctest` total 9, no `ph::kc` symbol, 249 kc compile commands).

History of the first merged-tree runs, for the record: the first run failed at stage 5 (12 owner-chain scenarios, `GCodeRequestQueue._flush_notification:
plan 4`, a shell that threw for an empty request queue: fixed on the io track by `ee4e7b4`, merged here as `d5fa514`); a rerun after that fix passed stage 5 and failed
at stage 6 on rule P2 (`config_stepper ... invert_step=-1` against `4294967295`: the reference holds the Python int of the command text, `kc_run` the 32-bit
value decoded from the payload, the payload bytes being equal): fixed by contract Changes 65 in `host/tools/kc_cmp/rules.py` (commit `c41fe8a`, section 3).

After that PASS, `a008e3e` (the class-C restriction of P2: `rules.py` and `test_cmp_cli.py`, so it is not a docs-only commit) was committed and G4 was run again on
it: `GATE G4: PASS`, 371 s, `g4 compare: 32 of 32 scenarios equal [ok]`, `g4 unit total: 335 tests in five groups [ok]`, `paths head a008e3e...`; that transcript is
the `g4-merged.txt` on disk. Stage2-core `4e50b95` is code-identical to `a008e3e` (`git diff a008e3e 4e50b95 -- host` is empty). The numbers below are those of the
first run on `c41fe8a` (the rerun passed the same judges with the same pinned counts). The binding merged-tree verdict is the M.1 run after the final fix wave, which supersedes both.

- Stage 5 lines: `g4 run c00: objects=278 settings=904 events=1100 k=1 startable=true [ok]` (also `c02`, `c03` and the seven `w1` ones); `c01`
  `objects=278 settings=905 events=1100`, `c04` `objects=279 settings=908 events=1103`; `g4 run m01: objects=45 settings=98 events=202 k=1 startable=true
  [ok]` (identical for `m01`-`m20`). The marker `k` of `config_end` (Q3, expected 1) is 1 on all 32 scenarios. The contract's pinned facts for `c00`
  (904 `settings.jsonl` lines, 278 `objects.jsonl` rows) and for `m01` (98 settings, 21 class-C lines) are met.
- `m01` wording: `objects=45` counts every row of `objects.jsonl` (every registered object; `kc_cmp obj 45/45`), while the contract's "36 `load_object`
  rows" counts only the `load_object` rows of the E channel (36 in the reference and in the `kc_run` output, read with `grep -c` on both files). The two
  numbers are different counts and both hold; the contract's figure is not stale.
- Totals: unit groups core 74, mcu 72, motion 82, io 61, misc 46; `<T>` = 335 tests in five groups (the list job's `core_` count, 74, equals the core group);
  the sanitizer unit build runs the same 335. `<n>` labels: 235. After the final fix wave (merged as `cacc571`, contract Changes 66): core 76, total 337 in five groups, sanitizer unit 337.
- `kc_cmp` lines per compare block: 7 for a two-MCU id (`c00`: `m C 45/45`, `m2 C 2/2`, `e cut 1100/1100`, `k cut 1/1`, `cfg 904/904`, `obj 278/278`, the
  verdict `kc_cmp: PASS channels=m,m2,e,k,cfg,obj classes=C cut=config`) and 7 for a one-MCU id (`m01`: `m C 21/21`, `m2 absent on both`, `e cut 202/202`,
  `k cut 1/1`, `cfg 98/98`, `obj 45/45`, the verdict without `m2`), all 32 blocks measured. `c04` reads `m C 46/46`,
  `e cut 1103/1103`, `cfg 908/908`, `obj 279/279`.
- Wall time of the whole first run: 375 s (371 s on the rerun on `a008e3e`; the per-name build directories on the cluster were warm, see below). Job `Elapsed` (Slurm) and the stage wall from job
  start to the next stage's first job, warm: stage 1 `-inputs` 12 s (stage 42 s); stage 2 `-build` 6 s and `-runbuild` 3 s (32 s); stage 3 `-unit` 6 s
  (17 s); stage 4 `-pi` 2 s (24 s); stage 5 `-run` 2 s (13 s); stage 6 `-compare` 27 s (41 s); stage 7 `-labels` 0 s and `./kc_run --list-labels` 1 s
  (45 s); stage 8 thermistor unit 2 s and `-therm` 0 s (37 s); stage 9 `-san` 12 s and `-sanrun` 7 s (56 s); stage 10 (28 s, with the numerics lint job
  1 s); stage 11 `old` 28 s (29 s). The first merged-tree run (cold build directories) took: `-build` 1:02, `-runbuild` 1:15, `-unit` 1:27, stage 9
  alone 404 s (the sanitizer build dominates), stages 10 and 11 alone 442 s; a new job name starts from a cold build directory. Branch run (`s3-gate`, `--branch`, cold):
  959 s, `GATE G4: PASS (partial: ...)`.

## 3. Deviations from the contract

1. Stage 3 runs the five groups in one job (`${GP}g4-unit`) after the `--list` name check, instead of five jobs.
2. Stage 6 normalises a copy of each stage 5 directory under `${GP}g4-compare/out/got/<id>` (cleared first, so a rerun never normalises twice) and takes
   the four counts from `kc_run`'s `meta.json`, so it runs without stage 5's log; stage 8 reads those copies.
3. The extra pass line `g4 thermistor unit: 4 passed, 0 failed, 0 skipped [ok]` (stage 8's unit part).
4. Stage-internal FAIL texts that the contract's Changes entry (Changes 49) adds on top of the table; they add no pass line and change none:
   - G.1: `g4 inputs [FAIL: no references section]`, `g4 inputs [FAIL: manifest exit unknown]`, `g4 unit <t> [FAIL: unit <t>: no group line]`,
     `g4 unit <t> [FAIL: unit <t>: exit <rc>: <last>]`.
   - G.2: `g4 run [FAIL: no inputs line]`, `g4 san [FAIL: san run <id> exit unknown: no run line]`, `g4 san [FAIL: san run <id> has no same line]`.
   - G.3: `<id> no kc_run counts in meta.json`, `<id> is neither a one-MCU (m01-m20) nor a two-MCU (c00-c04, w1*) scenario`, a missing channel line read as
     `<id> <ch> n=0`, a missing or `-` lines value counted as 0, `g4 compare <id> [FAIL: no kc_run output for <id>]` (a `cmp-missing` line) and
     `g4 compare <id> [FAIL: kc_cmp exit unknown]` (no `cmp rc=` line; `g4.sh` `g4_judge_cmp_id`); neither is in Changes 49 yet.
   - G.4: `g4 thermistor <name> [FAIL: thermistor <name> has no result line]`, `g4 thermistor <name> [FAIL: thermistor <name> reference: no file]`.
   - G.5 review carry-overs (commit "kc: G.5 review carry-overs", each with a `test_gate.sh` fixture): `g4 san [FAIL: san run <id> has no san line]`
     (a missing `san <id>` line is no longer read as 0; judged after the exit status and before the `same` line); `g4_compare.sh` prints
     `norm <id> rc=<n>` (the exit status of `kc_cmp normalise`, whose log stays on the cluster) and the judge turns a non-zero value into
     `g4 compare <id> [FAIL: <id> normalise exit <rc>]` and a missing line into `[FAIL: <id> normalise exit unknown: no norm line]`, judged before the
     compare exit status; `g4 labels [FAIL: labels summary says <s> distinct, <n> label lines read]` and
     `g4 labels [FAIL: labels summary line missing, <n> label lines read]` (the `labels: <n> distinct` line of `kc_cmp labels` against the distinct
     `label` lines read, between the empty check and the table comparison); and `kc_reap_src` passes `-o ConnectTimeout=20` (and, after the final review, `-o ServerAliveInterval=15 -o ServerAliveCountMax=4`) to its ssh (it starts every
     real gate run, so a half-up cluster must not hang it).
5. `g4_branch_needs` and the partial note texts above (`g4 <label> needs <tracks>`) as printed in section 1.
6. The helper scripts are `g4_inputs.sh`, `g4_pi.sh`, `g4_run.sh`, `g4_compare.sh`, `g4_therm.sh` (contract 8.2 names the stages, not the files).
7. Rule P2 of `kc_cmp` (not a gate script; contract Changes 65, found by the first merged-tree run): for a class-C record whose reference side is `py` true
   (the class-C qualifier of Changes 65: the reference side's `py` and class decide, whatever the got side says),
   `kc_cmp compare` compares each integer argument as value mod 2^32 on both sides, so the reference's `invert_step=-1` equals the decoded `4294967295`;
   names, argument names, their order, non-integer values, `py` false records and records of every class other than C stay exact, and P1 (payload bytes) still runs first.
   `host/tools/kc_cmp/rules.py` with tests in `test_cmp_cli.py` (commits `c41fe8a` and the class-C restriction `a008e3e` after it); `kc_cmp` is not keyed in `refs.sha256`, so no re-key.
8. Both `kc_cmp compare` calls of `g4_compare.sh` pass `--gate G4` (final fix wave, finding GS-1): the allow-list expiry (`removed_by`) is then enforced at G4, which
   contract 8.1 and plan 1 contract 4.4 intend and which the first version of the gate never applied; contract 8.1 prints the compare command without the flag.
   `test_gate.sh` has a stub `kc_cmp` that refuses a compare without it.

## Open

Nothing of Step 3 is open: the merged-tree run passes, and the two defects it found are fixed (the io flush shell by `ee4e7b4`, rule P2 by Changes 65,
section 3 item 7). The recorded verdicts are the first PASS on tree `c41fe8a` and the rerun on tree `a008e3e` (section 2); `a008e3e` changed `rules.py` and
`test_cmp_cli.py`, so the note was not a docs-only follow-up of the first run. The binding merged-tree verdict is the M.1 run after the final fix wave.
