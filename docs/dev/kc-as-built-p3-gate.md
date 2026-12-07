# Gate track as built (stage 2 plan 2, G.1 to G.5)

Branch `s3-gate`, files `host/tools/kc_gate/g4.sh`, `g4_inputs.sh`, `g4_pi.sh`, `g4_run.sh`, `g4_compare.sh`, `g4_therm.sh`, the G4 checks of
`test_gate.sh`. Gate G4 compares the config phase of the 32 scenarios (`c00`-`c04`, `m01`-`m20`, `w1` and its six variants) with the references. Every
judge is a pure function of a lines file and is fed canned text by `test_gate.sh`; the helper scripts run only inside cluster jobs. Status at the end
of G.5: the branch run passes, the first merged-tree run does NOT (see `## Open`).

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
  `cmp-end <id>`, `norm <id> rc=<n>`, `meta <id> ...`, `lines <id> ...`.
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

First merged-tree run `kc_gate.sh G4 --track m` (output `host/test/kc/out/g4-merged.txt`, gitignored; 507 s wall, ending in `GATE G4: FAIL (run)` at
stage 5). Stages 6 to 11 were then run one by one with `--only` for the diagnosis (`g4-merged-rest.txt`, `g4-merged-only-7.txt`, `-8`, `-9`, `-10-11`).

- Stages 1 to 4 pass: 32 scenarios, 32 refs.sha256 keys, manifest 0 unkeyed 0 missing 0 stale, 32 private homes. Unit groups core 74, mcu 72, motion
  82, io 61, misc 46; total `<T>` = 335 tests in five groups (the list job's `core_` count, 74, equals the core group). Labels: 235 reference labels,
  all in the table. Sanitizer unit build: 335 passed.
- Marker `k` of `config_end` (Q3, expected 1): 1 on `m01` (and on the 19 other one-MCU scenarios), as `meta.json` and the `k` channel of `kc_cmp` say;
  `c00` stops before its `config_end` row (k=0 in its partial output).
- Stage 5 line of `m01`: `g4 run m01: objects=45 settings=98 events=202 k=1 startable=true [ok]` (identical for `m01`-`m20`). The contract's
  figure of 36 `load_object` rows for `m01` is stale: the reference holds 45 and `kc_cmp` reports `obj 45/45`. `c00` has no stage 5 pass line (see Open);
  its partial output holds m=45, m2=2, e=1049, cfg=904, obj=278 (the counts of contract section 8.2 for m, m2, cfg and obj already agree).
- `m01` compare block: m 21/21, m2 absent on both, e 202/202, k 1/1, cfg 98/98, obj 45/45, then the verdict line: 7 `kc_cmp` lines per one-MCU
  scenario. A two-MCU block has the same 7 lines (the m2 line holds `n/n` instead of `absent on both`); it was not measured on a passing `c00`.
- Job `Elapsed` (Slurm): `-build` 00:01:02, `-runbuild` 00:01:15, `-unit` 00:01:27 (stages 2 and 3), `-pi` 00:00:02 (stage 4, noble sandbox),
  `-run` 00:01:16 (stage 5), `-compare` 00:00:12 (stage 6; the stage in 37 s with the dispatcher). Stage 7 alone 33 s, stage 8 alone 54 s, stage 9
  alone 404 s (the sanitizer build dominates), stages 10 and 11 alone 442 s. Branch run (`s3-gate`, `--branch`): 959 s, `GATE G4: PASS (partial: ...)`.

## 3. Deviations from the contract

1. Stage 3 runs the five groups in one job (`${GP}g4-unit`) after the `--list` name check, instead of five jobs.
2. Stage 6 normalises a copy of each stage 5 directory under `${GP}g4-compare/out/got/<id>` (cleared first, so a rerun never normalises twice) and takes
   the four counts from `kc_run`'s `meta.json`, so it runs without stage 5's log; stage 8 reads those copies.
3. The extra pass line `g4 thermistor unit: 4 passed, 0 failed, 0 skipped [ok]` (stage 8's unit part).
4. Stage-internal FAIL texts that the contract's Changes entry (Changes 64) adds on top of the table; they add no pass line and change none:
   - G.1: `g4 inputs [FAIL: no references section]`, `g4 inputs [FAIL: manifest exit unknown]`, `g4 unit <t> [FAIL: unit <t>: no group line]`,
     `g4 unit <t> [FAIL: unit <t>: exit <rc>: <last>]`.
   - G.2: `g4 run [FAIL: no inputs line]`, `g4 san [FAIL: san run <id> exit unknown: no run line]`, `g4 san [FAIL: san run <id> has no same line]`.
   - G.3: `<id> no kc_run counts in meta.json`, `<id> is neither a one-MCU (m01-m20) nor a two-MCU (c00-c04, w1*) scenario`, a missing channel line read as
     `<id> <ch> n=0`, a missing or `-` lines value counted as 0.
   - G.4: `g4 thermistor <name> [FAIL: thermistor <name> has no result line]`, `g4 thermistor <name> [FAIL: thermistor <name> reference: no file]`.
   - G.5 review carry-overs (commit "kc: G.5 review carry-overs", each with a `test_gate.sh` fixture): `g4 san [FAIL: san run <id> has no san line]`
     (a missing `san <id>` line is no longer read as 0; judged after the exit status and before the `same` line); `g4_compare.sh` prints
     `norm <id> rc=<n>` (the exit status of `kc_cmp normalise`, whose log stays on the cluster) and the judge turns a non-zero value into
     `g4 compare <id> [FAIL: <id> normalise exit <rc>]` and a missing line into `[FAIL: <id> normalise exit unknown: no norm line]`, judged before the
     compare exit status; `g4 labels [FAIL: labels summary says <s> distinct, <n> label lines read]` and
     `g4 labels [FAIL: labels summary line missing, <n> label lines read]` (the `labels: <n> distinct` line of `kc_cmp labels` against the distinct
     `label` lines read, between the empty check and the table comparison); and `kc_reap_src` passes `-o ConnectTimeout=20` to its ssh (it starts every
     real gate run, so a half-up cluster must not hang it).
5. `g4_branch_needs` and the partial note texts above (`g4 <label> needs <tracks>`) as printed in section 1.
6. The helper scripts are `g4_inputs.sh`, `g4_pi.sh`, `g4_run.sh`, `g4_compare.sh`, `g4_therm.sh` (contract 8.2 names the stages, not the files).

## Open

The first merged-tree run fails at stage 5 (`GATE G4: FAIL (run)`): 12 of the 32 scenarios (`c00`-`c04` and the seven `w1` ones: the owner config chain, which has fan sections; none of the 20
bare `m` ones does) end in the same error before their `config_end` row.

```
g4 run c00 [FAIL: kc_run exit 4: Internal error during connect: GCodeRequestQueue._flush_notification: plan 4]
(the same line for c01, c02, c03, c04, w1, w1_cost2, w1_gap0.02, w1_gap0.5, w1_gap2.0, w1_r2f0.5, w1_r2f2.5)
```

Stage 6 run on its own then reports `g4 compare [FAIL: 20 of 32 scenarios equal]`: `m01`-`m20` are equal, the 12 others print
`kc_cmp: malformed input: got e.jsonl has no config_end row` (exit 4, the `norm` exit status is 0). Stage 9 alone: `g4 san [FAIL: san run c00 exit 4:
kc_run: c00 FAIL: Internal error during connect: GCodeRequestQueue._flush_notification: plan 4]` and `g4 san run m01 [ok]`. Stages 7, 8 (the thermistor
lines read the partial `c00` copy, so they are not yet meaningful), 10 and 11 pass on their own.

Diagnosis (owner: the io track, `host/src/kc/io/output_pin.cpp`, `GCodeRequestQueue::flush_notification`): the constructor registers the method as an
MCU flush callback, as `output_pin.py` does; during connect the input shaper's `connect` (`update_input_shaping`) calls `ToolHead::flush_step_generation`, which
reaches `McuModel::flush_moves` (real code, motion and mcu tracks), which runs every flush callback. The Klipper body returns at once when its request
queue is empty (it always is before the cut), but the shell throws `NotPortedError` unconditionally. The fix belongs to io: return when the queue is
empty and keep the throw only for a non-empty queue. Further connect-phase shells may show up behind this one; the gate prints them one per scenario.
Nothing of the gate's own scripts failed, so no gate script was changed for this.
