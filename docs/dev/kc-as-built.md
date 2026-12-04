# Stage 2 kc: as built, plan 1 (foundations), consolidated

Written by Task M.1 (Steps 5 and 6) after the five gates of plan 1 passed on the merged tree (`bash host/tools/kc_gate.sh all --track m`, commit `0841614`, 2026-12-03) and
after the whole-branch review of plan 1 (62b947b..0841614) had been adjudicated and its fix wave applied. The binding text is the plan 1 contract
(`docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md`) and its last section "Changes after the plan authors" (amendments 1 to 95); this file is the index of what was built, the list of interfaces
plan 2 is written against, the gate results, the open items and the rulings of the controller. The detail is in the four track notes.

## Per-track notes

| Note | Track | What to read there |
|---|---|---|
| `kc-as-built-p0.md` | T0 and P0 | T0's frozen machinery (CMake macros, test registry, path guard `kc_check_paths.sh`, gate dispatcher and stage protocol, `kc_noble.sh`); P0's reference harness and comparator (`kc_ref`, `kc_scn`, `tapeproxy`, `hooks`, `vtime`, `kc_cmp` with its pass rules, the manifest, the 28-scenario corpus, G0); measured numbers of the corpus and of G0; the seam spike; the Q8 tree hashes; the rules the final review added (the run1 policy and its second copy, the inert per-1000-steps knob, the deviations of F10) |
| `kc-as-built-p1.md` | P1 | The frozen headers (`pynum.h`, `pyvlq.h`, `dictionary.h`, `cmdenc.h`, `mcu_msg.h`, `chelper.h`, `digest.h`, `chan_m.h`, `replay.h`), the executables and exit codes, the numbers of G1 and G2 (sweeps, recorded inputs, replay, twin, LTO twin, aarch64, sanitizers), every deviation from the contract, the facts a later plan needs (ESP, error bounds, the numerics table, the recorder list) and the stale-copy rule for reused job names |
| `kc-as-built-p2.md` | P2 | The reactor, fibers, clocks, pollers and feed headers, `kc_trace_run` and `run_all.sh`, the numbers of G3, the deviations from `reactor.py`, what G3 stage 6 does and does not compare (the corner divergences of `VirtualPoller` and `Feed`), the threading, lifetime and porting rules |
| `kc-as-built-p10.md` | P10 | The replay driver and the KCP1 packs, the gate GCH (QEMU 9.2.2 with PSRAM, the identity check on the emulated ESP32-S3), the operation counts and the ESTIMATE, the trapq head-sentinel guard, the open issues of the merged tree and the pins to update when the corpus or the IDF changes |
| `kc-p10-d2_3-debug.md` | P10 | The root cause of the d2_3 chip/PC mismatch (a heap read before the trapq head sentinel in the vendored `kin_extruder.c`), with its evidence and the adversarial check |

## Frozen interfaces plan 2 is written against

A change to anything below needs a contract amendment. Plan 2 reads the headers in `host/include/ph/kc/` (the declarations are the interface), the contract's section 3 as amended by its last section, and the
notes above for what the code does where the contract left a choice. Where this list and a track note differ, the track note and the amendments win.

### Headers (`host/include/ph/kc/`)

| Header | Track | What plan 2 relies on (amendments in brackets) |
|---|---|---|
| `kc_libm.h` | P1 | C linkage `kc_fma`, `kc_pow_sse2`, `kc_exp_sse2`, `kc_log_sse2`, `kc_pow_fma`, `kc_exp_fma`, `kc_log_fma`: the vendored musl libm renamed `kc_musl_*` inside (80) |
| `pynum.h` | P1 | `ph::kc::pynum`: `Config` (`libm`, `sum`, `pow2_exact`), `PyError`, `py_pow py_pow2 py_math_pow py_exp py_log py_sqrt py_sum py_round py_div py_floordiv py_mod py_min py_max py_fma py_int py_floordiv_i py_mod_i`; the numerics table `numerics_sites.txt` is the port worklist (82) |
| `pyvlq.h` | P1 | `PT`, `PyVlq::{max_length, encode, encode_string, decode}` (msgproto.py:37-95); wrap and length rules (82); the repo's `ph::vlq_encode` differs for unsigned values from 2^31 (the stage 4 encoder switch, 82d) |
| `dictionary.h` | P1 | `MsgParam`, `MsgDef`, `Dictionary` (`load_json`, `by_id`, `by_name`, `by_format`, `enum_value`, `enum_key`, `config_num`, `command_count`, `response_count`); not copyable; only numeric constants are kept (the string constants of the SKR2 dictionary are not: open item PR7) |
| `cmdenc.h` | P1 | `CmdValue`, `CommandEncoder` (`lookup_command`, `encode`, `encode_by_name`, `create_command`; `CommandEncoder(Dictionary&&)` deleted), `DecodedMsg`, `decode_payload`, `format_text` (63, 73) |
| `mcu_msg.h` | P1 | `McuMsg`, `McuSink`, `RecordingSink` with `Rec::case_id`, `set_case` and `clock_est()` (10). A Python-sent message carries the id `alloc_command_queue()` returned, a batch member an opaque steppersync-queue id outside that space (93); the real `serialqueue_send` clamps, the shim does not (92) |
| `chelper.h` | P1 | `SinkQueue` (several over one sink, 66), `Trapq` (zero-padded: the accepted form of the head-sentinel guard, 85), `StepCompress`, `StepperKinematics`, `StepperSync`, `TrDispatch`, `PullMove`, `PullHistorySteps`; error hook and `error_count()` as a delta (69) |
| `sha256.h`, `digest.h` | P1 | `Sha256`, `sha256_hex`; `Digest` (`add`, `end_batch`, `set_tags`, `reset`, `d_pay_hex`, `d_full_hex`, `d_batch_hex`), fed by `send_batch` members only (47) |
| `chan_m.h` | P1 | `hexfloat`, `parse_hexfloat`, `MRec`, `write_m_jsonl`, `read_m_jsonl` |
| `replay.h` | P1 | `ReplayOptions` (`allow_errorf`, `dict_sha256_hex`, `on_case_done`), `ReplayResult`, `replay_tape` (70, 89) |
| `clock.h`, `poller.h`, `feed.h` | P2 | `kNow`, `kNever`, `Clock`, `VirtualClock`, `RealClock`; `Poller`, `kAsyncFd`, `VirtualPoller` (with `set_feed_rounding_ms` and the registration filter, 48), `RealPoller`; `Feed`, `FeedChunk` (the corner divergences from `vtime.Feed` are in `kc-as-built-p2.md`) |
| `fiber.h`, `reactor.h` | P2 | `Fiber` (two `create` overloads, 74; `FiberKilled` is not a `std::exception`), `Value`, `Timer`, `Completion` (waiters wake in pause-timer slot order, 91), `Mutex`, `Reactor`, `FiberCapExceeded`; the threading, lifetime and porting rules of the headers' comments |

### Executables and scripts

| Name | What it takes and returns |
|---|---|
| `host/tools/kc_ref/kc_ref.py` | `--scenario F --out DIR [--inputs I] [--channels m,m2,k,s,e,t] [--variant V] [--cost-ms F] [--cost-per-1000-steps-ms F (inert, must stay 0, 90)] [--ready-to-feed F] [--feed-rounding exact\|ms] [--real-time] [--jitter-ms F] [--jitter-seed N] [--max-virtual-s F] [--keep-log]`; exit 0, 2 usage, 3 harness, 4 limit, 5 stale input; runs in the noble sandbox through `kc_noble.sh` |
| `host/tools/kc_ref/kc_ref_all.sh` | `<scenario dir> <out> [--jobs N] [--tag rN] [--skip a,b] [--variant V] [--dry-run]`; last line `kc_ref_all: <n> ok, <m> failed, <s> s` |
| `host/tools/kc_cmp/kc_cmp.py` | `compare --ref D --got D [--channels ...] [--classes ...] [--p1-only] [--diff-count] [--manifest F]`, `self`, `manifest (--check\|--update\|--add)`, `normalise`, `neg-suite`; exit 0 pass, 1 differences, 2 usage, 3 stale reference or manifest, 4 malformed input; criterion tags `P1 payload`, `P2 args`, `P2 count`, `P3 clock`, `P4 allow`, `P5 derived`, `P6 rpi`, `partition`, `T tape`, `E events`, `K text`, `S status`, `STALE`. A `--ref` under `<manifest dir>/ref/` (by its path as written, links not resolved, 95) is checked against the manifest without `--manifest` |
| `kc_replay` | `--tape F [--out DIR] [--dict F] [--digest] [--allow-errorf] [--allow-dict-mismatch]`; exit 0, 1 `errorf`, 2 usage, 3 a row outside the replay set, 4 malformed tape or `dict_sha256` difference; stderr ends `errorf=<n>` |
| `kc_digest` | `--m F [--class S] [--scenario ID]`: the digest line of an M file |
| `kc_num_stream` | V2 streams (`--fn <fn> --variant fma\|sse2` for the libm functions, `--variant none` for `sum` and `round`, `--dist`, `--seed`, `--n`, `--block`), `--fn fmacheck`, `--recorded F [--variant fma\|sse2]` (one 16-hex-digit line per record, 67) |
| `kc_trace_run` | `<trace> [--out F] [--fiber-cap N]`; exit 0, 2 usage, 4 malformed trace; `host/tools/kc_g3/run_all.sh py\|cpp` drives it |
| `kc_p10_replay` | `[--selftest] [--selftest-ops] [--fnv] <pack.kcp1>...`; exit is the worst `kcp_run` code (0, 1, 3, 4; 2 usage); `kc_p10_d2pack --b64`; `pack_tape.py`, `ops_report.py` |
| `host/tools/kc_gate.sh` | `G0\|G1\|G2\|G3\|GCH\|all [--track p0\|p1\|p2\|p10\|m] [--branch] [--dry-run] [--force] [--only N[,N...]]`; last line `GATE <id>: PASS`, `GATE <id>: PASS (partial: ...)` or `GATE <id>: FAIL (<stage>)`; a passing `--only` run ends `gate: stages <n> done (partial run, no verdict)` |
| `host/tools/kc_check_paths.sh` | the ten guard checks (a to j); last line `kc_check_paths: ok (10 checks, <n> stubs)` (1 stub on the merged tree) |
| `host/tools/kc_ref/kc_noble.sh` | `--name N [--cpus C] [--mem MB] [--time MIN] [--sync PATH]... [--fetch REMOTE_REL:LOCAL_DIR]... -- '<command>'` |

### File formats (contract section 4, with its amendments)

- **Tape T** (4.1): a header line `{"tape":1,"klipper":<commit>,"scenario":<id>,"python":"3.12.3","dict_sha256":<hex>}`, then call rows `{"n","t","fn","a","r"}` over the 49 functions of `FUNCS` (hex floats, handles as `struct:ordinal`)
  and event rows `READY`, `GLINE`, `DRAIN`, `CASE`. Written by `tapeproxy.py`, read by `kc_replay` and packed by `pack_tape.py`.
- **Channels M, M2, K, S, E** (4.2): a normalised M record has the key order `i,q,phase,py,name,bytes,args,min_clock,req_clock,notify_id,fo,cls,text` (then `case`); classes `C`, `S`, `T<oid>`, `D<oid>`,
  `X<oid>`; `m2` is the second MCU's queue; one GLINE, one S record and one cost charge per source line (83b); S omits `configfile` and `fastconfig` (83c); E keeps the reactor's own timers (83d); `meta.json` has the
  volatile fields `wall_s` and `rss_kb`, which the manifest hashes away.
- **Scenario input** (4.3): `host/test/kc/scenarios/<class>/<id>.json` (id equal to the file stem, `dict`, `config`, `gcode` chunks with `at`, `eof_at`, `cost`, `expect`); 28 files.
- **`allow.json`** (4.4): `{"version":1,"entries":[]}`; at most five entries, channel `k` only, each with a reason and `removed_by` in G0 to G12.
- **`refs.sha256`** (4.5): five header lines, then `<sha256>  <key>` sorted bytewise (see the next section).
- **Reactor trace** (4.6): the G3 trace language of `host/test/kc/reactor/traces/` (20 hand traces) and the generated set (`golden/reactor/gen_traces.tar.gz` and `gen.sha256`, gitignored, written by G3 stage 3).
- **G1 vectors, streams and recorded inputs** (4.7): V1 vectors with `variant` (`fma`, `sse2`) and `host` fields, V2 streams hashed per block, V3 `recorded.jsonl` of the record variant.
- **Digest lines** (4.8): `digest scenario=<id> case=<k> msgs= queue_step= set_next_step_dir= steps= D_pay= D_full= D_batch=` and, from the chip driver, `rets scenario=<id> case=<k> n= pysends= D_ret=`.
- **`KCP1` chip pack** (4.9) and **`skr2_dict.h`** (4.10, gitignored, made by `kc_gen_dict.py`).

### The reference manifest `host/test/kc/refs.sha256`

Header lines: `# python 3.12.3`, `# klipper: <commit>`, `# configurator: <commit>`, `# generator: <commit>` (informational, read by nothing) and `# venv: ...`. 331 keys on the merged tree, of the classes
`ref/<id>/{m,m2,k,s,e}.jsonl` and `ref/<id>/meta.json` (volatile fields hashed away), `tape/<id>.tape.jsonl`, `scenarios/<class>/<id>.json`, `acceptance.json`, `input:harness/<f>` (every `host/tools/kc_ref/*.py`),
`input:klipper-tree`, `input:ratos-tree`, `input:dict/<f>` and `input:dict/linux.dict#cmds`, `input:owner/<f>`, `input:baseline/<f>`, `input:klipper/klippy/<f>`, the vendored files as
`third_party/klipper_chelper/<f>` and `third_party/klipper_libm/<f>`, the vector files of `vectors/num.sha256` and `vectors/vlq.sha256`, and `reactor/traces.sha256` with the 20 traces. `manifest --check` prints
`UNKEYED <key>` for a present file of these classes that has no line, `MISSING <key>` for a listed repository file that is absent, `STALE <key>` for a hash that differs. After the P0 merge the controller is the
only writer (amendment 64), and every `manifest` call runs on the job's own copy of the file (89f). `fo` is part of the hashed bytes of `m.jsonl` (88, I1 of the final review).

### The corpus and the gate shape are hard-coded in these places (change them together; final review F12)

Adding a scenario, a `kc_ref` test file, a gate or a track changes every item of this list; plan 2 Task 0 replaces them by one table. The list was written so that the author of plan 2 does not find them stage by stage,
some of them only after cluster work has run (and see the run1 rule below: adding a scenario triggers the run1 overwrite).

- `g0.sh`: `G0_EXPECT=28` (line 20), the `nfiles -ne 10` check of the ten `kc_ref` test files (line 273) and the "28 tapes" wording of the virtual stage.
- `g1.sh`: `stage_G1_recorded` (the lines `kc_ref_all: 28 ok, 0 failed` and `cnt != 28`).
- `gchip.sh`: `GCH_TAPES=28` (line 16) and the QEMU set `GCH_QEMU_DEFAULT` (`w1 m01 m02 m03 m04 m05`).
- `g2.sh`: `G2_MIN_M=20` (line 39).
- `test_gate.sh`: the 42 stage lines of `all --dry-run` and the five stage lists.
- `lib.sh`: `KC_GATES` and `KC_STAGES_G0` to `KC_STAGES_GCH` (lines 24 to 29); `kc_gate.sh`: the `--track` case (line 54) and the default prefixes.
- `host/tools/kc_ref/test_corpus.py`: `IDS` (28, from `BARE` and `VARIANTS`).
- `host/test/kc/acceptance.json` and the `refs.sha256` keys (every scenario has ref, tape and scenario keys).
- The neg-suite count 36 (`neg_suite.py`, the line that `g0.sh` selftest requires, the `kc_cmp.py` docstring).

### What you need to reproduce a gate, and the gate rules (final review F13)

- The gates run only on the owner's private cluster: the ssh alias `jogelab`, the `/shared/home/hpc/ratos-esp` paths and the node tables of `kc_jt` are in the scripts, and the helper scripts live OUTSIDE the
  repository (`tools/jogelab-py.sh`, `tools/jogelab-shard.sh` next to the worktree directory, and `host/tools/jogelab-test.sh` with `jogelab-build.sbatch`, which are the owner's and outside the guard's paths).
  `kc_gate.sh` finds the first two through the variable `GATE_TOOLS`, an override that works without `KC_GATE_TEST=1` and is not announced (GM5).
- The gitignored references, tapes, goldens and `skr2_dict.h` are regenerated from cluster inputs (`kc/inputs` below the project directory: the pinned Klipper tree, the RatOS configuration tree, the dictionaries,
  the real-time baselines, the sandbox venv). The fact sheets F1 to F5 and the kits that the notes cite (16 times: P0 7, P2 1, P10 8) are not in the repository.
- **run1** (the frozen reference, `kc/work/kc-g0/run1` on the cluster): G0 stage 3 regenerates all 28 directories when ONE ssh probe does not exit 0, and `refs.sha256` then fails on the 13 keys whose `fo` differs.
  Do not run stage 3 or `all` over an unreliable ssh, copy run1 before adding a scenario, and know that a second copy exists (the policy and the restore are in `kc-as-built-p0.md`).
- **Fresh job names after a deletion or rename** (final review I4): the build script copies `host/` into a node-local directory without deleting, so after a file under `host/` is deleted or renamed, use a new
  `GATE_PREFIX` (or `--name`) until the script deletes. No such deletion occurred in plan 1.
- `kc_cmp compare` checks a `--ref` under `<manifest dir>/ref/` against `refs.sha256` without `--manifest` since the review fix (95); for any other path pass `--manifest`.
- Never run two G0 prefixes at once: the reference work directory `kc-g0` is shared by every prefix (88).
- A gate verdict is taken on a clean committed tree (the `paths` stage fails on any uncommitted change and names the commit it validated); a docs-only commit afterwards is followed by `--only <paths stage>` of each gate.

## Gate results

The merged-tree run `bash host/tools/kc_gate.sh all --track m` of 2026-12-03 on `stage2-core` commit `0841614` printed, in this order:

```
GATE G0: PASS
GATE G1: PASS
GATE G2: PASS
GATE G3: PASS
GATE GCH: PASS
GATE all: PASS
```

No partial note, no skipped test, no exit 77, no `override` line; 997 `[ok]` lines and no `[FAIL` line; 306 cluster jobs, all `COMPLETED 0:0`; 5 h 41 min in all (G0 41 min, G1 1 h 53, G2 1 h 55, G3 13 min, GCH 58 min).
`kc_check_paths: ok (10 checks, 1 stubs)` and a clean tree on every `paths` stage (`paths head 08416147d011b2e563ab626d86f641d11e19425e`).

| Gate | What the run showed |
|---|---|
| G0 (reference harness) | 28 scenarios, three virtual runs per scenario (runs 2 and 3 class-equal to the kept run1), the real-time screen (135 `class-equal` lines, `w1_cost2` excluded by design), 28 round trips, the rounding verdict `exact <= ms on 6 of 6 baselines` (equality), 140 sensitivity lines (135 plus the 5 informational ones of the excluded `w1_cost2`), `manifest update byte-identical`, 331 keys checked with none unkeyed; the selftest ran 83 `kc_cmp` tests, the 36-mutation neg-suite, 22 path-guard mutations, 23 gate tests and ten `kc_ref` test files |
| G1 (numerics) | 1e9 inputs per function and variant for pow, exp, log and pow2 (fma and sse2) and 1e8 for py_sum, py_round and the pow2 CPython check: 0 mismatches against the references, aarch64 identical; 50,698 recorded inputs of 28 scenarios (pow2 1,933; pow3 180; sum 2,069; round 46,192; log 108; exp 72; mathpow 144) all equal, the sse2 pass over 324 records; 662 lint sites |
| G2 (chelper replay) | the 28 tapes replayed with exit 0, `errorf=0`, `dict_sha256=ok` and the S class equal to the reference; 6 twin modes x 20 shards x 2,500 cases = 300,000 cases equal, 0 mismatches; the LTO twin is a different binary (8 of 8 `-flto` commands against 0 of 8) with equal digests; aarch64 equal; ASan, UBSan and LSan clean over the units of the stage and the W1 replay; the whole manifest check on the merged tree |
| G3 (reactor) | `kc_p2_tests` 61 of 61 on musl, glibc and aarch64; the 20 hand traces and 2,000 generated traces byte-equal to Klipper's `reactor.py` on all three nodes; sanitizers clean; stage 6 `crosscheck 20 traces equal` (with `FakePoll`, see `kc-as-built-p2.md`) |
| GCH (chip) | the Q10 fallback was not needed. QEMU 9.2.2 with 8 MB octal PSRAM on one node: the QEMU set `d2_0` to `d2_4`, `w1`, `m01` to `m05` is **11 of 11 equal** to the PC in `D_pay`, `D_full`, `D_batch` and `D_ret` on the emulated ESP32-S3 (the vendored step code is bit-exact on the ROM soft-double routines for everything the replays exercise); 28 tapes equal across x86-64 and aarch64; the `kc_replay` cross-check equal for 28 tapes. Soft-double bit-exactness is shown on the emulated chip, not on silicon, and no timing was measured (plan 5) |

### After the final review: the fix wave

Commits after `0841614` (`git log 0841614..HEAD`): the kc_cmp fix (I6), the G1 stage 5 fix (I2), the comment corrections, the documentation fixes and the commit that carries this note. Only gate scripts, the comparator,
comments and documents changed, so the merged-tree verdicts above stand; the stage-scoped reruns that the changes call for, on a clean tree, were:

| Rerun | Result |
|---|---|
| `kc_cmp` unit tests (cluster) | 85 tests OK (83 and the two new tests of I6); the symlink test failed before the fix with exit 0; neg-suite `36 mutations rejected, self-compare pass` |
| `bash host/tools/kc_gate.sh G0 --track m --only 2` | `gate: stages 2 done (partial run, no verdict)`: 85 `kc_cmp` tests, neg-suite, 22 path-guard mutations, `gate tests: ok (24 checks)`, ten `kc_ref` test files, all `[ok]` |
| `bash host/tools/kc_gate.sh G1 --track m --only 5` | all `[ok]`: 28 scenario files, 50,698 records, the seven kinds as above, `sse2 ... n=324`; the same counts as the recorded run |
| build of `kc_p2_tests` and `kc_p1_tests` (cluster) | `kc_p2_tests` 61 passed, `kc_p1_tests shim_` 10 passed, `chelper_` 11 passed, no failure and no skip (the comment changes) |
| `bash host/tools/kc_gate.sh G2 --track m --only 1,2` | `gate: stages 1,2 done (partial run, no verdict)`, 92 `[ok]` lines and no `[FAIL`: the 28 tapes replayed, W1 and the 20 M-class tapes compared (the W1 compare reaches `host/test/kc/ref/w1` through the link and is checked against the manifest since the I6 fix), the manifest check (313 keys checked, 18 unchecked), the sanitizer pass clean |
| the reviewer's probe of I6 on the real layout (a noble job: wrong hash of `ref/w1/m2.jsonl` in the job's copy of the manifest, `compare` without `--manifest`) | exit 3 with `STALE ref/w1/m2.jsonl` (it was exit 0 before the fix); the committed manifest passes; the same files by the real path of the cluster directory stay unchecked; a wrong `tape/w1.tape.jsonl` entry is `STALE` too |
| paths-only reruns of the five gates on the commit that carries this note (`G0 --only 9`, `G1 --only 8`, `G2 --only 6`, `G3 --only 7`, `GCH --only 7`) | each must end `gate: stages <n> done (partial run, no verdict)` with its `paths` line `[ok]` and `paths head` naming that commit; the output belongs to the controller's ledger, not to the repository |

## Corrections to the track notes (final review F3)

- `kc-as-built-p0.md`: "four header lines and 243 keys" is five header lines (`python`, `klipper`, `configurator`, `generator`, `venv`) and 243 keys on the P0 branch, 331 on the merged tree; the leftover scaffold
  sentence of the measured-numbers section is gone; "2 stubs" is the state of the P0 branch (1 on the merged tree). Fixed in place.
- T0.4 (`0841614`, "test_check_paths fixtures independent of the vendored files on the tree") appears in no track note: the self-test `host/tools/kc_gate/test_check_paths.sh` assumed empty vendored directories
  in its clean-clone fixtures (M7, M17, M18 and fixture 5), so on the merged tree its check f failed on the real vendored files and G0's selftest stopped the first merged-tree run. A `novendor` helper now builds those
  fixtures without the tree's vendored files; the guard itself is unchanged, and the self-test passes on the merged tree and on the pre-P1 commit `4a26826`.
- Amendment 89(b) appears in no track note: `on_case_done` skips the empty implicit case 0 of a tape that opens with a CASE row, and the `RecordingSink`'s phase stays R after the first READY.
- `kc-as-built-p1.md` listed the amendments that bind P1 only up to 85; it now names 86 to 89, 92, 93 and 95 as well.

## Open items

Nothing below makes a recorded verdict wrong. Items are named by the id of the final review (I = important finding, F = minor to fix before merge, and the catalogue ids GM gate machinery, PH P0 harness, PN P1 numerics, PR P1
replay, PV P2 reactor, PC P10 chip, DH docs and hygiene); the review's workspace holds the full text of each.

### Plan 2 starts with a Task 0: verification-stack upkeep

The work is code in the T0-owned and P0-owned files (edits to keyed `kc_ref` files come with one re-key, preferably the `fo` re-key that amendment 88 foresees). It comes first because plan 2 adds test executables, scenarios and keys.

- **I1 (code):** make the run1 probe three-valued (0 keep, 1 absent: generate, anything else a FAIL), move the old directory to `run1.prev.<date>` under `--force`, add `-o ConnectTimeout=15`, pin it with a dry-run assertion in `test_gate.sh`;
  hash `m.jsonl` and `m2.jsonl` modulo `fo` or drop `fo` from the normalised channel, re-key once, together with the unkeyed `.gcode` inputs (PH13).
- **I3:** a standing run for T0's safety nets: one G0 stage 2 job for `kc_t0_tests` and `run_registry_checks.sh` (`registry checks: ok (5)`), `test_paths_lint.sh` and `test_gen_dict.py`, fixture tests for `cc_check.sh`
  (`-mfma`, a kc object without `-ffp-contract=off`, `-flto` outside an lto directory: exit 1; one good file: exit 0), and a check that every test executable of `KC_TEST_EXES` is named by some gate.
- **I4 (kc side):** `kc_jt` appends a hash of `git ls-files host` to every job name; the `rsync -a --delete` in `jogelab-build.sbatch` is the owner's script and needs the owner's approval.
- **I5 (code):** `kc_scn._check` and `kc_ref.main` reject a non-zero `per_1000_steps_ms` (exit 2); `StepCostCase` is replaced by a test against the real chelper that `itersolve_generate_steps` returns 0; amend VTB 6 (90).
- **I7:** make `VirtualPoller` and `Feed` identical to `vtime.VPoll` and `vtime.Feed` (the four corners in `kc-as-built-p2.md`) and promote the reviewer's differential to a noble-side generator plus a C++ replay run (unit test or
  G3 stage); delete the cluster scratch `kc/work/s2-fr-vp` afterwards. The VTB corner decisions may move to a core task of plan 2.
- **F12 (code):** one `KC_CORPUS_N` and one gate and track table in `lib.sh` that the gate scripts read, and `test_gate.sh` derives its counts from it (GM13).
- **Gate machinery:** GM5 print `gate: override GATE_TOOLS=...` and `GCH_FW_DIR=...`; GM6 mark a run with test knobs as "not a verdict" in its last line; GM7 raise the four old-suite floors to the counts at 62b947b (13352, 8685, 936, 48 are
  historic baselines far below 35839, 8750, 936, 106); GM8 validate `GATE_PREFIX` (`^[A-Za-z0-9][A-Za-z0-9._-]*$`); GM9 drop the R4 venv fallback of `kc_noble.sh` or add `--strict`; GM10 header and test for the failing `--only` line, reject `--only 01`;
  GM11 the awk `NR == FNR` idiom of `g1_missing` returns 0 differences when the first file is empty; GM12 require `__asan_init` in the sanitizer builds and `[1-9][0-9]* passed` in G3's sanitizer unit line; GM14 a `GCH_D2` list through `gch_set_lacks` and
  `image_default_ids` fails instead of skipping; GM16 compute the exact stub count in the paths stage.
- **Harness:** PH3 require both clocks non-null where the reference has one (P3); PH4 exit 4 when `m` is requested and absent on both sides, list only compared channels; PH8 `build_pi` requires a mount or a marker file before it wipes the sandbox's fixed home directory.
- **Numerics and replay:** PN3 reverse check and one injection per pattern in `numerics_lint --self-test`, and a G1 stage 7 comparison of `--modules`; PN6 `nm`-check that the libm archive defines only `kc_` symbols, `sites.sh` exits 1 unless 21/9/23;
  PN8 add the G1 prefixes (at least `pynum_ libm_ numstream_`) to G2's sanitizer pass; PR4 `ReplayOptions::check_returns` over W1 and the M tapes (11,591 recorded returns compared with nothing); PR5 with PC1 `set_property(SOURCE ... APPEND ...)`
  instead of overwriting, delete the stale ASan exclusion; PR9 a unit test that the `Trapq` facade matches the raw `trapq_alloc` structure.
- **Reactor and chip:** PV9 fold the extended trace generator into `g3_gen.py` and re-pin `G3_EVENTS`; PC2 compare the whole `digest` line in `gch_xcheck`; PC4 bounded waits and shorter QEMU time limits; PC5 a `test_gch.sh` with canned logs; PC9 widen the default QEMU set to
  `c00` and `m01` to `m20` and accept `.` in scenario ids; PC13 a sanitizer replay of `kc_p10_replay` in GCH stage 2; DH9 add four paths to the marker-word scan of the guard.

### Plan 2 core tasks (config phase)

PH10 an ordered-settings artifact written at `klippy:ready` for G4, with one re-key (the S channel keeps `configfile` only as a hash); PR7 an interface amendment so that the dictionary keeps every constant as text (`MCU`, `BUS_PINS_*`, `RESERVE_PINS_*`: 17 string constants that
`mcu.py` reads in the config phase); PV3 the reactor edges `Printer.run` meets (`sys_pause(kNever)`, `Mutex::lock` outside a loop, `pause` after a failed run); PV7 a finalize error hook once there is a logger; the `FiberKilled` guard check (`catch (...)` outside `rt/`);
PR12 the first link of `ph_kc_codec` with `ph_core`; PN4 and PN5 when a plan ports a module: a kinds column in `numerics_sites.txt`, `SITES` generated from the table; the VTB corner decisions and the permanent differential of I7; F6 and F7 (the clamp and the cq id space) when the real-time sink is written.

### Plans 3 and 4

PR3 malformed-tape robustness of the replay (`move_num <= 0`, generate before `input_shaper_set_sk`, free while referenced); PR6 `McuSink::send` exceptions through C frames, before a failing sink exists; PR8 digest tags per steppersync and signed message ids; PH9 the G-code line in a failing T diagnosis; PH12 many scenarios per `kc_ref` process (plan 4's 20,000 fuzz
cases will not scale at 31 s per sandbox job); PR13 twin coverage (homing-style and two-stepper cases); PN2 an exact-result `kc_fma` vector family; PC10 the `trapq_alloc(` grep guard (plan 3's first task); the probe-surface oracle of plan 3 must use a table value that differs from the default (the seam spike proves the call path only).

### Plan 5 and the ESP port (stage 4)

PN1 build and run the P1 numerics for esp32s3 under QEMU (exceptions or a status-code twin API, contract Q3); PV2 create the backing task before `pause()` mutates anything (a creation failure leaves a stale timer); PV4 check the caller's thread in `current()`, `switch_to()` and `kill()`; PC6 reproducibility of the IDF and QEMU install;
PC7 a combined estimate row; PC8 the CASE-first pack difference; the exceptions policy; the ESP notes of `kc-as-built-p2.md`.

### Publish pass (one pass, after the stage 2 work merges)

History rewrite on a fresh clone for the home Wi-Fi name (still in the history of the spec), the owner's personal e-mail address and the placeholder author, with the `kc_base_commit` remap (the guard's diff base) and the SHAs quoted in documents and in `refs.sha256` (DH2); absolute home paths in
seven lines of five files (DH3, PR10, PN10); personal names in documents (DH4); `THIRD_PARTY.md` and the shim credits (DH5); plan-task labels in headers and tests (F5, PN9); SPDX lines for, or removal of, the four seed files and the unused `harness.c` (PN10); the cluster scratch left by the reviewers.

### Decisions that belong to the owner

The `rsync -a --delete` that `jogelab-build.sbatch` needs in place of its `cp -r` (I4; the script is outside the guard's paths); the one laptop `python3 -c` of `jogelab-shard.sh` (GM15: state the exception in contract 5.4 or switch to `printf %q` as
`jogelab-py.sh` does); whether the old-suite baselines of the spec (13352, 8685, 936, 48) and contract 5.4's "no Python on the laptop" wording should be revised; any download (none is pending); and when, and from which account, the repository is published.

### Unverified, and the Q10 outcome

- Contract Q10 (what if the QEMU cannot run) did not apply: `GATE GCH: PASS`. The statement "soft-double bit-exactness on Xtensa" holds for the emulated ESP32-S3 with the ROM libgcc routines of IDF 5.4.1, not for silicon, and QEMU models no PSRAM latency, cache or ROM cycle cost: every figure
  of the ESTIMATE is an estimate.
- No P1 numerics source has been built or run for Xtensa (PN1); `Reactor::pause` before `run()` under `RealClock` does not wait (use unverified); the real-time baselines (`t4`, `base`, `gap0.02`, `gap0.5`, `gap2.0`) and the fact sheets are inputs that the repository does not hold; the
  spec's old-suite baselines and contract 5.4's "no Python on the laptop" wording are authority questions for the spec's owner.

## Controller rulings

Every ruling the controller recorded in the ledger of plan 1, in the order of the ledger, each with what it costs if it was wrong. R1 to R36 are the lines of the ledger that contain the word "Ruling".

**R1. Models.** Every subagent runs on Sonnet (the owner's global setting, forced by an environment variable); the skill's model tiers become effort levels (implementers and reviewers high, fix rounds 4 and 5 and the final review xhigh or max). Cost if wrong: a weaker final review, offset by several review lenses.

**R2. Parallel tracks.** The four tracks run in parallel, each in its own worktree and branch, and tasks inside a track run strictly one after another (the skill's "never parallel implementers" guards against file conflicts, which separate worktrees and the contract's file ownership prevent). Cost if wrong: merge conflicts at M.1.

**R3. Local merges.** The controller performs the plan's local merges into `stage2-core` (T0, and the M.1 merges) without a further ask, as steps of the plan the owner accepted by choosing the execution method; nothing is pushed and `ratos-on-esp` is never touched. Cost if wrong: resetting a local branch.

**R4. Fix rounds.** A fix round dispatches a fresh implementer with the brief, the report and the findings, because workflow agents cannot be resumed; the report file carries the memory. Cost if wrong: a fixer without context could repeat an earlier mistake.

**R5. Ignored test inputs.** Every new worktree gets `host/test/ratos/{golden,pack,ref}` (all gitignored), not only `golden` as the plan says, because `pack` is read by `ratos_pack.py`; copying ignored inputs cannot dirty the guard. Cost if wrong: 1.7 MB of extra files.

**R6. Pre-flight scan.** Every proposed ruling of the pre-flight scan (73 findings: 2 blocker, 27 major, 44 minor) is adopted as written, and where the scanner offered alternatives the spec decided: test and tool executables and `kc_testmain` get `third_party` as a SYSTEM include directory; the guard's stub count is computed in its self-test;
a gate verdict is taken on a clean committed tree (commit first, then gate); `p1util.h` joins the modify lists; recorded streams print 16 hex digits and have a committed fixture; the command-text comparison rule; `Fiber::create` has two overloads; `reactor.h` declares every private member up front. Cost if wrong: one more amendment later.

**R7. Cannot-verify items.** Cannot-verify items and plan-mandated findings are resolved by the controller when each track workflow returns (a confirmed gap gets a fix dispatch before the next batch of that track), because the workflow cannot pause for the controller. Cost if wrong: a later task builds on an unconfirmed item for one batch.

**R8. Acceptance on a rerun (P0-ACCEPT, amendment 79).** G0 stage 4 compares only the accepted or excluded verdicts on a rerun, not the divergence counts, which are wall-clock noise. Cost if wrong: a changed divergence count of an excluded scenario goes unnoticed (it is informational anyway).

**R9. No Python on the laptop.** The runner's rules say explicitly that not even a bare `python3` may be typed on the laptop (implementers had typed stray, harmless `python3 -` commands). Cost if wrong: none; it only makes the cluster-only rule explicit.

**R10. T0 merge.** T0 was merged with a merge commit instead of the plan's fast-forward, because `stage2-core` had received a docs-only commit after T0 forked; no rebase, so the reviewed SHAs stay valid. Cost if wrong: one extra merge commit in the history.

**R11. Generated dictionary header.** The gitignored `skr2_dict.h` is copied into each track worktree instead of regenerated (same generator, same input). Cost if wrong: a stale header if the dictionary changes (it is pinned).

**R12. kill() and the baton.** The P2.3 minor "`kill()` may never return when the entry swallows `FiberKilled`" is load-bearing for `finalize`, so it is fixed in P2.6 (the baton goes to the killer whenever one is set) with tests. Cost if wrong: a hang in `finalize`.

**R13. Handle ordinals in the chip driver.** The P10 driver exited 4 on a handle ordinal not yet allocated although contract 4.1 creates a handle when it is first seen as an argument or a return value; treated as a failed spec item and fixed at the start of P10.4 with a selftest case (amendment 81). Cost if wrong: W1 and M tapes rejected with exit 4 at P10.8.

**R14. Stack and counters on the chip.** The P10.2 minors that matter on the chip (a 2.3 KB stack frame on an 8,192-byte task stack, `gen_ops` not cleared at CASE) are carried into P10.7, which measures the stack high-water mark and reads the counters. Cost if wrong: a stack overflow or a wrong operation count on the chip.

**R15. Publishing.** The owner will publish the repository, but nothing is pushed until he says so; the runner's rules forbid adding LAN addresses, the home Wi-Fi name, personal names, e-mail addresses or home paths to committed files beyond what a brief requires. Cost if wrong: a leak in the public history, which the publish pass would have to rewrite.

**R16. Vendored libm deviations (amendment 80).** The P1.2 and P1.3 deviations are accepted: renames as `#define`s in a compat header (`-D` breaks glibc's `math.h`), 19 vendored files, a variant argument for `run_vector_file`, NaN equal to NaN in vector compares, weak fma declarations with a linker option, and `sites.sh` needing `--sync host/src/kc/pynum`. They are forced by glibc hosts and keep every contract check. Cost if wrong: none found.

**R17. Reactor use-after-free fixes.** The P2.5 and P2.6 minors "finalize leaves pause timers of killed fibers holding a dangling `Fiber*`" and "`unregister_fd` erases by fd, not by handle identity" are fixed in P2.7 with tests, because no sanitizer run existed to catch them and G3 traces may run after `finalize`. Cost if wrong: a latent use-after-free.

**R18. Selftest count and handle default (amendments 81, 86).** The chip driver's selftest count moved in the plan and the contract (6 to 7, later 8) and a handle first seen as an argument gets a default object; `kc_replay` may still exit 4 there, W1 has none, M.1 checks the M tapes. Cost if wrong: an M tape rejected by one of the two replays.

**R19. QEMU node.** QEMU runs go to the one x86 node whose libraries satisfy the binary, at most two at once (a small box that also serves live services); image builds stay on the fast node; no download of libraries was needed. Cost if wrong: extra load on that box, or a download that needs the owner's yes.

**R20. Publish edits wait.** No publish edits now: the firmware attribution fixes touch files that the stage 2 guard protects, so every publish fix happens in one pass at publish time, with a history rewrite on a fresh clone just before the first push. Cost if wrong: the audit's must-fix list (destination, public identity, credit for firmware code taken from another project) is forgotten or done twice.

**R21. QEMU watchdog.** The `wdt_disable` failure of QEMU 9.0.0 is load-bearing for the long W1 replays, so P10.7 had to find the right device property or disable the watchdogs in the image and add a log check for a second boot banner. Cost if wrong: boot-looping chip runs that time out.

**R22. The sse2 recorded pass.** Contract 4.7 V3 wants the recorded log, exp and mathpow inputs checked against `kc_libm_ref` in both variants but the tools evaluated only the fma one, so G1 stage 5 had to add the sse2 pass (done, amendment 89g). Cost if wrong: stage 5 misses the SSE2 variant.

**R23. Class sizes of generated variants.** `expect.class_sizes` of W1 is deep-copied into generated W1 variants and would make `kc_ref` exit 3 for a variant whose counts differ, so the generators drop it, and the manifest must key every `kc_ref/*.py` and the linux dictionary command hash. Cost if wrong: variants rejected, or an unkeyed harness file.

**R24. Numerics lint and codec deviations (amendment 82).** The P1.7 to P1.9 deviations are accepted: the `mathfn` kind is an open item for porting plans, lexical closure rules and a RatOS include fallback, `thermistor.py:64` hand-set to pow3, the `wire.cpp` encoder difference for unsigned values from 2^31 recorded for plan 5, PyVlq wrap and length rules, sorted-key dictionary loading. Each keeps the gate checks and is pinned by a test. Cost if wrong: a later plan rediscovers a `mathfn` site.

**R25. Dictionary copies.** `Dictionary` keeps implicit copy operations although its maps hold raw pointers into its own deque, so the copy operations are deleted in P1.10 before dictionaries are passed around. Cost if wrong: dangling pointers in a copied dictionary.

**R26. References stay on the cluster (amendment 84).** No T0 fix task for the sync size: G0 stage 3 makes `host/test/kc/ref` a symbolic link to the cluster run directory instead of copying 0.8 GB to the laptop, and `host/test/kc/.gitignore` says `/ref` (a controller exception to T0 ownership); tapes stay real files. Cost if wrong: a laptop-side tool that tests the directory sees a dangling link (the final review's I6 was a consequence for `kc_cmp`, fixed).

**R27. P10 pause.** P10 paused its task chain: a debug worktree hosted a systematic investigation of the d2_3 mismatch and a research agent pinned the newest Espressif QEMU with ESP32-S3 PSRAM for the owner's download approval; P10.7's review ran after the rulings landed. Cost if wrong: P10 waits a few hours.

**R28. Message ownership.** `SinkQueue` must not free messages it passed to the shim, which owns and frees them. Cost if wrong: a double free.

**R29. Zero-padded Trapq (amendment 85).** P1's zero padding in front of each trapq is an accepted form of the head-sentinel guard, the plan-mandated `chelper_d2_squares_pa_digest` test stays, and `kc_replay` allocates every trapq through the padded facade. Cost if wrong: a replay path that bypasses the facade reads heap garbage.

**R30. The frozen run1 (amendment 88).** `refs.sha256` hashes the bytes of `m.jsonl`, which include the non-reproducible field `fo`, so G0 keeps run1 as the frozen reference and regenerates only runs 2 and 3, compared by class; accepted for plan 1, a later plan may drop `fo` and re-key. Cost if wrong: a regenerated run1 invalidates 13 keys until the controller re-keys them (the final review's I1).

**R31. Merge order.** M.1 merges P0 and P2 before the first merged-tree gate (an equivalent order, the tracks own disjoint files). Cost if wrong: a later merge conflict; none arose.

**R32. P1.16 to P1.18 deviations (amendment 89).** The deviations are accepted and written after M.1 part A (a `stage2-core` commit earlier would have moved HEAD under the running gates); the plan-mandated `KC_SKIP` for the optional W1 tests is overruled by the global rule that exit 77 is a failure, so they FAIL without the hand-off files. Cost if wrong: tests that skip silently.

**R33. One merged-tree run.** The intermediate per-merge runs of G1, G2 and GCH (M.1 steps 2 and 3) are skipped: P1's keys are added and `kc_gate.sh all --track m` runs once on the fully merged tree, which covers every gate, the per-track gates having passed on their branches. Cost if wrong: a failure is localised by gate name only (hours saved).

**R34. Task T0.4.** The controller added a task to make the `test_check_paths.sh` fixtures independent of the tree's vendored files (a test-only change to a frozen T0 file; the guard is unchanged), because the first merged-tree run stopped at G0's selftest. Cost if wrong: none (test-only).

**R35. Final review in seven areas.** The final whole-branch review (345 files, 188,000 lines including vectors and vendored copies) was split across seven area reviewers (gate machinery, P0, P1 numerics, P1 replay, P2, P10, documents and hygiene) at effort max on Sonnet, plus one synthesis that verified every Critical and Important finding and triaged the deferred minors; one reviewer cannot hold the diff. Cost if wrong: cross-area issues are caught only by the synthesis.

**R36. Adjudication of the final review.** Fix before merge in one wave: I8, I2 and I6 (code), the documentation halves of I1, I4, I5 and I7, F1 to F14, and M.1 steps 5 and 6; operationally a second copy of run1. Deferred to plan 2 Task 0: the code of I1, I3, I4, I5, I7 and the corner decisions, and F12's single corpus constant. Deferred to the publish pass: the history rewrite of the Wi-Fi name, the personal e-mail address and the placeholder author, the `kc_base_commit` remap, home paths and `THIRD_PARTY` rows.
Cost if wrong: plan 2 starts with known upkeep work.
