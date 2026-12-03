# Stage 2 kc: as built, plan 1 (P1: numerics, vendored chelper and libm, codec, replay, digest, twin)

Written by Task P1.19 after gates G1 and G2 had run on the branch. The binding text is the plan 1 contract
(`docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md`) and its last section "Changes after the plan authors"; this file records what the
code does where the contract left a choice, what the gates measured, and every place where P1 departs from the contract's text. The T0 and P0
parts are in `kc-as-built-p0.md`, the P2 part in `kc-as-built-p2.md`. Rows that say `pending` are measured by the G2 run of Task P1.19 Step 5
and replaced in Step 6.

## Frozen interfaces (P1)

The headers of contract section 3 below are frozen as they are in `host/include/ph/kc/` (plan 2 onward consumes them); a change needs a contract
amendment. Names are the contract's, with the additions of the deviation list below.

| Header | What it declares |
|---|---|
| `kc_libm.h` | C linkage: `kc_fma`, `kc_pow_sse2`, `kc_exp_sse2`, `kc_log_sse2`, `kc_pow_fma`, `kc_exp_fma`, `kc_log_fma` (the vendored musl library, renamed `kc_musl_*` inside) |
| `pynum.h` | `ph::kc::pynum`: `Config` (`libm`, `sum`, `pow2_exact`), `PyError`, `py_pow py_pow2 py_math_pow py_exp py_log py_sqrt py_sum py_round py_div py_floordiv py_mod py_min py_max py_fma py_int py_floordiv_i py_mod_i` |
| `pyvlq.h` | `PT`, `PyVlq::{max_length, encode, encode_string, decode}` (msgproto.py:37-95) |
| `dictionary.h` | `MsgParam`, `MsgDef`, `Dictionary` (`load_json`, `by_id`, `by_name`, `by_format`, `enum_value`, `enum_key`, `config_num`, `command_count`, `response_count`; not copyable, never erases a definition, so `MsgDef` pointers are stable) |
| `cmdenc.h` | `CmdValue`, `CommandEncoder` (`lookup_command`, `encode`, `encode_by_name`, `create_command`), `DecodedMsg`, `decode_payload`, `format_text` |
| `mcu_msg.h` | `McuMsg`, `McuSink`, `RecordingSink` (with `Rec::case_id` and `set_case`, below) |
| `chelper.h` | `SinkQueue`, `Trapq` (zero-padded), `StepCompress`, `StepperKinematics`, `StepperSync`, `TrDispatch`, `PullMove`, `PullHistorySteps` |
| `sha256.h`, `digest.h` | `Sha256`, `sha256_hex`; `Digest` (`add`, `end_batch`, `set_tags`, `reset`, `d_pay_hex`, `d_full_hex`, `d_batch_hex`) |
| `chan_m.h` | `hexfloat`, `parse_hexfloat`, `MRec`, `write_m_jsonl`, `read_m_jsonl` |
| `replay.h` | `ReplayOptions` (`allow_errorf`, `dict_sha256_hex`, `on_case_done`), `ReplayResult`, `replay_tape` |

Executables and their exit codes (contract 5.3): `kc_replay --tape F [--out DIR] [--dict F] [--digest] [--allow-errorf] [--allow-dict-mismatch]`
(0 ok; 1 `errorf` of the vendored code; 2 usage; 3 a tape row outside the replay set; 4 malformed tape or `dict_sha256` difference; stderr ends
with `errorf=<n>`), `kc_digest --m F [--class S] [--scenario ID]`, `kc_num_stream` (V2 streams, `--fn fmacheck`, `--recorded`), `kc_p1_tests`
(131 tests; unit prefixes `pynum_ libm_ pyvlq_ dict_ cmdenc_ mcusink_ sha256_ numstream_` for G1 and `replay_ chelper_ shim_ digest_ chanm_` for G2).
Tools: `kc_num/{gen_vectors,gen_streams,numerics_lint}.py`, `kc_num/run_ref.sh`, `kc_twin/{twin_gen,twin_cmp}.py`, the gate scripts
`kc_gate/g1.sh` and `kc_gate/g2.sh`.

Contract edits that bind this track (the amendment numbers of the contract's last section): 10 to 14 (`case_id`, `set_tags`, `on_case_done`,
`SinkQueue`, the shim's "Memory leak" report, the renamed text test, extra files), 24 (the hand-off reference is normalised from a directory
holding only `m.jsonl`), 29 (`kc_cmp compare` reads normalised directories), 35 (`-U__FP_FAST_FMA -U__FP_FAST_FMAF -DTOINT_INTRINSICS=0` on
`ph_kc_libm`), 62 (`--classes`), 63 and 73 (text of buffers and unsigned arguments), 66 (several `SinkQueue`s over one sink), 67 (`--recorded`
bit patterns, `--variant none`), 68 (`numerics_lint --modules`, `external:` tokens), 69 (`kc_shim_fastreader_count`, error-count deltas), 70
(`dict_sha256`), 71 (the LTO twin), 72 (`sites.sh`, the files that are not copied), 80 (compat header, 19 vendored libm files), 82 (the lint
and the dictionary loader), 85 (trapq guard).

## Measured numbers

| Item | Value |
|---|---|
| Vendored libm compat header (`kc_musl_compat.h`) | 32 lines; Q4 verdict: musl v1.2.6 (commit 9fa28ece75d8a2191de7c5bb53bed224c5947417) stays, the ARM optimized-routines fallback was not needed (the limit was about 60 lines) |
| Vendored libm files (`host/third_party/klipper_libm`) | 19 musl files (closure of pow/exp/log/fma plus `atomic.h` and the empty `fp_arch.h`); the only symbol taken from the node's libm is `scalbn`; every defined symbol starts with `kc_` |
| Contraction counts of P1.3 Step 1 (`sites.sh`, `gcc -O2 -mfma -mavx2`, fused instructions per object) | pow 21, exp 9, log 23; `libm_fma.c` carries one `kc_fma(...)` marker per site (21, 9, 23) |
| libm vectors | 38,190 lines in three files; inputs on which the fma and sse2 variants differ: pow 303, exp 305, log 300 |
| G1 sweeps (stage 4, all identical to the references) | 1e9 inputs per function and variant for pow, exp, log, pow2 (fma and sse2); 1e8 for py_sum, py_round and the pow2cpy check; macstudio (aarch64) streams identical to x86-64 |
| G1 sweep wall times | C++ halves 58 to 148 s (mostly the build), glibc references 21 to 38 s, CPython shards 59 s, pow2cpy 47 s, macstudio jobs 89 to 165 s; vectors check 22 to 30 s per section; whole gate rerun in Task P1.19 Step 5: pending |
| Replay, W1 (G2 stage 2, jogelab-vm) | pending |
| Replay, row counts | pending |
| Replay, the 20 M-class tapes and the 7 other tapes | pending |
| Compare, class S and the non-S classes | pending |
| Twin, sizes (shards, cases, bytes) | pending |
| Twin, generation, replay and comparison wall times per mode | pending |
| LTO twin (compile-command counts and hashes) | pending |
| aarch64 replay and twin wall times | pending |
| Sanitizer pass (ASan, UBSan, LSan; units `replay_ chelper_ shim_ digest_ chanm_` and the W1 replay) | pending |

## Deviations from the contract

Each entry is a place where the code differs from the text of the contract or the plan; the contract's amendment is named where one exists.

**API additions and changes**
- `RecordingSink::Rec::case_id` and `RecordingSink::set_case(k)`: later records carry `case_id = k` (default -1) and `write_m_jsonl` writes `"case":k`
  right after `"i"` when it is not -1 (amendment 10). Multi-case twin tapes need it; a tape without `CASE` rows keeps -1 and writes no key.
- `Digest::set_tags(queue_step_msgid, set_next_step_dir_msgid)` and `Digest::reset()` (amendment 10): the tags come from the `stepcompress_fill`
  row of the tape, `reset` starts the next case.
- `ReplayOptions::on_case_done(case_id, digest)` (one call per case, amendment 10), `ReplayOptions::dict_sha256_hex` (empty = no check; a
  difference from the tape header is exit 4, `dict_sha256 differs`) and `kc_replay --allow-dict-mismatch` (amendment 70).
- `SinkQueue` (amendments 10 and 66): the first one registers one process-global boundary thunk with `kc_shim_batch_boundary_hook`; the sink
  callback records the queue that received a batch member in a static current-owner pointer and the thunk flushes exactly that queue; the
  `command_queue*`-to-sink-id map is one static map shared by all `SinkQueue`s. A `serialqueue_alloc_commandqueue` row before the first
  `serialqueue_alloc` row (W1 opens with three) goes through a private bootstrap `SinkQueue` of the case instead of exit 4; `McuSink::alloc_command_queue`
  is still called once per row, in tape order.
- `kc_shim_fastreader_count(const serialqueue*)` in `kc_shim.h` (amendment 69); `kc_shim_error_count()` is a process-global counter without reset,
  so `ReplayResult::errorf_count` and the tests use deltas, and `kc_replay` (a fresh process) prints the absolute count as `errorf=<n>`.
- The shim's "Memory leak" branch of `serialqueue_free_commandqueue` is unreachable by design (amendment 10): a shim queue is never non-empty,
  because a message goes to the sink as soon as it is given, so the report of `serialqueue.c` cannot occur and the shim never makes it.
- `chelper::Trapq` allocates a zero-filled guard in front of every trapq (commit 5a6ee1b), the accepted form of the guard of amendment 85
  (the vendored `kin_extruder.c` and `kin_shaper.c` walk back past the head sentinel when the first move starts near print time 1.0 and
  would read heap bytes). `kc_replay` never calls the raw vendored `trapq_alloc`; the test `replay_trapq_heap_independent` pins it (Task P1.19 proved
  once, with a temporary change, that the test fails when the raw call is used: see the report).
- `chelper::StepperSync` passes a pointer to one null entry when the stepcompress list is empty (found by the G2 sanitizer pass, Task P1.19):
  the vendored `steppersync_alloc` copies the list with `memcpy`, whose second argument glibc declares non-null even for a length of 0; the rpi MCU
  of W1 has an empty list. Klipper's cffi call hands the library a valid pointer there too. The vendored file is unchanged.
- Test `cmdenc_text_vectors` is renamed `replay_cmdtext_vectors` (amendment 11, so G1 stage 2, which runs the prefix `cmdenc_` without P0's reference
  files, does not run it). Its comparison rule (amendment 73): records with `py:false` are compared with the reference `text` exactly; records
  with `py:true` are compared with the text rebuilt from `name` and `args`, each unsigned-PT argument reduced modulo 2^32 and every buffer
  argument as its hex string (amendment 63), because the reference text of a Python-sent message carries 64-bit integers that the decoder masks.
  It prints `cmdtext compared=<n> py_false=<a> py_true=<b>` (5,339, 5,124 and 215 on W1) and skips no record. The two W1 unit tests FAIL, they do not
  skip, when the hand-off or G0 files are absent (exit 77 is a failure everywhere); the G1 unit stage never selects them.
- `Dictionary::command_count()` and `response_count()` count the keys of the file's `commands` and `responses` objects (amendment 11).

**Files beyond the contract's list** (amendments 12 and 72)
- `host/src/kc/pynum/kc_musl_compat.h` (the `kc_musl_*` renames as `#define`s placed after the host includes, not `-D` options, because `-D` breaks
  glibc's `math.h`; amendment 80), `host/test/kc/p1/{p1util.h,numstream.h,test_sha256.cpp,test_numstream.cpp,test_pynum_sumround.cpp,test_chan_m.cpp}`,
  `host/tools/kc_num/seed/` (`powcmp.c`, `harness.c`, `py/sum_model.py`, `py/pow2_shortcut.py`; the seeds `ifunc.c` and `py/probe_py.py` are not copied
  and stay in `/shared/home/hpc/ratos-esp/s2p/f3`), `host/tools/kc_num/sites.sh`, `host/test/kc/vectors/num/recorded_fixture.jsonl` (all seven recorded
  kinds, so a branch exercises the recorded code before the merged tree has real data), `host/tools/kc_twin/twin_cmp.py` and
  `host/tools/kc_twin/golden/proxy3.tape.jsonl` (the golden of the twin's drift check).
- `sha256.h/.cpp` and `ph_kc_codec` are created in P1.6; `digest.cpp` lives in `src/kc/replay/` (amendment 12).

**Numerics tools** (amendments 13, 41, 67, 68, 82)
- `numerics_lint.py --modules` prints the `# modules:` header line of `numerics_sites.txt`; a module that resolves outside the searched Klipper tree
  (the RatOS extras) is the token `external:<name>` with no rows and no source text, so RatOS text never reaches a committed file; the numeric sites of
  those modules are deferred to the plan that ports them (the table's `mathfn` rows have rule `none`, open items for later plans).
- `kc_num_stream --variant none` is required for `sum` and `round` and rejected (exit 2) for `pow exp log pow2`; `--recorded` prints the 16 lowercase hex
  digits of the IEEE bit pattern per line (NaN as `7ff8000000000000`, a `pow2` overflow as `ffffffffffffffff`), so no hex-float formatter is needed on either side;
  `--recorded` also takes `--variant fma|sse2` (the sse2 pass accepts only the log, exp and mathpow kinds; added in P1.18).
- `run_ref.sh vec|stream` builds `kc_libm_ref` on demand (flock-guarded, temporary name).
- V1 vector fields `variant` (`fma|sse2`, libm files) and `host` (true: compared on `err` only). V2 rules: every NaN result is hashed as `0x7ff8000000000000`,
  a `pow2` with finite input and non-finite result as eight `0xff` bytes (the pow2 exception marker), a `py_sum` list has `2 + next() % 3` terms whose last
  term becomes `-first` when the next draw has low two bits 0, `py_round` uses `n = next() % 6`. The `py_pow2` reference is glibc 2.39 `pow(x, 2.0)` from `kc_libm_ref`
  in noble (CPython `x**2` is exactly that call), not CPython sharded on the node's own libc (2.43 on several nodes).
- Comparisons of vector files treat any NaN as equal to any NaN (the V1 format carries no NaN sign); every other float compares by bit pattern.

**The twin** (P1.17, amendments 70 and 72)
- The twin carries its own tape proxy, block splitter and hex-float formatter: deliberate copies of P0's (contract rule 2, tracks share no files),
  with the drift check `twin_gen.py --self-test` (the formatter against the five fixed lines of P0.4's `test_hexfloat`, a fixed three-case call sequence
  against the committed `golden/proxy3.tape.jsonl`).
- Extruder cases use `axes_r = (1, can_pressure_advance, 0)` with signed velocities (Klipper's `extruder.py` convention); the first move starts between 1.5
  and 4.0 s and moves are finalized at `flush_time - 0.05`, so the smoothing walk never reaches the head sentinel (amendment 85) on the real library either.
- The tape header holds the five keys of contract 4.1; `dict_sha256` is the hash of the dictionary bytes of `skr2_dict.h` (equal to `kSkr2DictSha256Hex`).
  `READY` is the second row of case 0 and the replay keeps the phase `R` for later cases (`RecordingSink` cannot reset it).
- `twin_cmp.py` compares `D_full` and `D_batch` only when both sides hold hashes (x86-64 against aarch64); a real Klipper run has `n/a` there.

**Gate G2** (this task)
- G2's non-S comparison (`--classes <the reference class_sizes keys minus S> --p1-only`) is a pass-through check of Python-sent T messages, not evidence that vendored C
  encoded them. The spec's parenthesis "and the C-encoded T messages" is not shown by file-mode replays: `trdispatch` sends nothing in a batch there, every non-S
  message (the T7, T10 and T13 messages of W1, the C and D classes) is a Python-sent `serialqueue_send` row that the replay passes through, so the compare is an
  echo check of the replay and the tape. Only class S (made by `itersolve_generate_steps` and `steppersync_flush`) is produced by vendored C.
- A replay merges every serialqueue into one sink, so the two records of W1's rpi MCU (`allocate_oids count=0`, `finalize_config crc=3912464276`; 5,341 lines
  against the reference's 5,339) are in the replay's `m.jsonl`. The compare job moves exactly those two lines (by their payload bytes `0800` and `068ec9cdef14`, not
  by queue number) into the replay's `m2.jsonl` before normalising, so class C is the main MCU's alone, and compares `m2` as a channel of its own against the reference's
  `m2.jsonl` (rule P6).
- W1's inputs on this branch are G0's own `host/test/kc/tape/w1.tape.jsonl` and `host/test/kc/ref/w1` (the branch holds P0's corpus since merge 7bce11b); the
  hand-off path of the brief (verify `HANDOFF.sha256`, copy, normalise through `jogelab-py.sh`) is implemented for a branch that lacks them. The other 27 tapes
  and their reference channels are a fresh `kc_ref_all.sh` run of this gate (the job names carry the tag `g2`), independent of G0's frozen `run1`.
- The stage runs a sanitizer pass (ASan, UBSan, LSan, `-DKC_SANITIZE=ON`, on beelink) over the units of the stage and the W1 replay, by controller ruling (the shim
  ownership paths of P1.12 had never run under a sanitizer). The compare jobs run in the noble sandbox (kc_noble.sh), not through `jogelab-py.sh`: they need
  `/shared`, and `kc_cmp.py` is standard-library only.
- The jobs that read tapes or references from `/shared` run on jogelab-vm, beelink or macstudio (native nodes, `/shared` visible); the Alpine job of jogewindows has no
  `/shared`, so only the plain build and smoke job of stage 1 runs there. A job script reaches `kc_jt` base64-encoded (a run string may hold no single quote).
- `kc_check_paths.sh` prints `1 stubs` on this tree.

**Process**
- `replay_trapq_heap_independent` and the other P1.16 tests were never run against a raw `trapq_alloc` until Task P1.19 (the carried item); the P1.19 report has the result.
- `jogelab-test.sh` keeps a node-local build directory per `--name`, so a removed file can leave a stale pass; red runs use fresh names.
