# Stage 2 kc: as built, plan 3 wrt track (P4)

Written by Task W.11 at the end of the wrt track of plan 3 (branch `s4-wrt`, forked at HO-0 `cbbc7aa`). The whole track is its A-set (W.1 to W.11); the controller merges the marker commit of W.11 into `stage2-core` right after run's A-set, and there is no second merge. The numbers below were printed by the cluster jobs named beside them, or are copied from the task reports of W.1 to W.10 with text filters only. The laptop ran git, text filters and the bash self-tests that compile nothing; every compile, test and Python run went to the jogelab cluster. Contract means `docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 150.

## What the track delivers

| Task | Commit | What |
|---|---|---|
| W.1 | `5cf8c83` | `chan::json_status` (4.8): the status encoder, `sort_keys` passed down into nested containers; `wrt_testenv.h` |
| W.2 | `11f1b2f` | `SLog` (4.5, 5.1): `record`, `enable`, `enabled`, `size`, `lines`, `write_jsonl` |
| W.3 | `c6e95eb` | `TapeLog` core (4.5, 5.2): `begin`, `enabled`, `event`, `gline`, `Mute`, `size`, `lines`, `write_jsonl` |
| W.4 | `e9c051a` | `TapeLog::Arg` factories, the handle table, `call`, `call_i`, `call_d`, `call_new` |
| W.5 | `9f83428` | `Printer::write_s_record` and the `cfg` hash (4.3, 5.1) |
| W.6 | `7e4f70a` | the chelper tape seam, first half: `Trapq`, `StepCompress`, `SinkQueue::alloc_command_queue` |
| W.7 | `d298a82` | the seam, second half: `StepperKinematics` (cartesian, extruder, input shaper), `StepperSync`, `TrDispatch` |
| W.8 | `a3d2960` | the tape round trip through plan 1's `replay_tape` (test only; contract entry 150 links `ph_kc_replay` into `kc_p4_tests`) |
| W.9 | `02c4213` | `ConfigFileObject::get_status` (4.9) |
| W.10 | `62cbe3d` | `ConfigFileObject::set`, `remove_section`, `save_config_pending` and the live pending state (4.9, D12) |
| W.11 | this note | merge-readiness check |

The track retires no plan 2 shell (contract 7.1 lists all its rows as new code), so no plan 2 test was edited. Of the 14 status objects of a bare run (4.2, Changes 66) it delivers `configfile` (its status goes only into the `cfg` hash of the S record, never into `status`).

## Frozen interfaces

The public declarations are the contract's (4.5, 4.8, 4.9); the track changed none. What it added and what later tracks may rely on:

- `host/include/ph/kc/chan_t.h`: `TapeLog` and `TapeLog::Arg` are defined inline in the header, every member. The reason (W.3, Changes 23): `chelper.cpp` lives in `ph_kc_chfacade`, which links `ph_kc_codec` but not `ph_kc_core`, and `chan/*.cpp` is globbed into `ph_kc_core`; an out-of-line `TapeLog` in `chan_t.cpp` would leave `kc_p1_tests`, `kc_replay` and `kc_digest` unlinkable once the facade calls it, and no track may edit a CMake file. `chan_t.cpp` keeps only its SPDX line and a comment. Private members: `rows_`, `header_`, `muted_`, `now_` (W.3); `labels_` (the handle table, `(kind, address)` to `"<kind>:<k>"`) and `counts_` (handles entered per kind) (W.4); the private helpers `put`, `live`, `call_fields`, `key`, `enter`, `ref`, `put_line`. `Arg` keeps a form (`kText`, `kHandle`, `kHandles`), its rendered text, or the kind and the address(es); every factory renders at once except `h` and `handles`, which the row resolves when it is written, in argument order and before the returned handle of `call_new`.
- `TapeLog::begin` rules (Changes 25, W.3): a second `begin` throws `std::logic_error("TapeLog::begin: already begun")`; a scenario id outside `[A-Za-z0-9_.-]+` (the empty id included) throws `std::invalid_argument("TapeLog::begin: scenario id")`, so the header needs no JSON escaping; `begin` stores the clock and builds the header line of 5.2 (`{"tape":1,"klipper":...,"scenario":...,"python":"3.12.3","dict_sha256":...}`). A log before `begin` is disabled and ignores every call (`lines()` is empty, `write_jsonl` writes nothing), which is why tracks may call it before HO-A. A row is `{"n":<rows written>,"t":"<hexfloat of the clock>",...}`; while a `Mute` is alive (it nests) no row is written, `n` counts only written rows, and a muted `call*` touches no handle table. `call_new` with a null address writes `"r":null` and enters nothing; a `(kind, address)` pair already in the table throws `std::logic_error` before the row is written.
- `host/include/ph/kc/chan_s.h`: private `rows_` (the rendered lines) and `on_` (W.2). `SLog::record` renders each line at once in the key order `i`, `cmd`, `status`, `pt`, `cpos`, `cfg`; the caller tests `enabled()` (4.3), not `record`.
- `Printer::write_s_record` is defined in `host/src/kc/chan/chan_s.cpp`, never in `printer.cpp` (Changes 22, W.5): it returns at once when `rec_.s` is off; it holds one `TapeLog::Mute` on the tape for the whole body; it walks a copy of the registry entries in order, skips a null entry and an object without `get_status`, puts `configfile` and `fastconfig` only into the hash, and reads `pt` and `cpos` from `toolhead` when the registry holds one (`null` otherwise); `cfg` is the SHA-256 hex of `json_status([configfile or null, fastconfig or null], sort_keys)`. A throwing provider propagates: no row is written and the Mute is released.
- `host/src/kc/chelper/chelper.cpp`: the slot `g_tape_log` with `set_tape_log` and `tape_log` (T0.7, kept), and a file-local `live()` that returns the slot only when it is non-null and begun. Every facade method calls its C function first and writes its row afterwards, one `Arg` per C argument in the order `replay.cpp:303-585` decodes them. Never logged: the `*_free` calls and `free_command_queue`. The creating sites free what they allocated when `call_new` throws. `extract_old` with `max <= 0` makes no C call but writes its row (`r` 0). The rows of `serialqueue_alloc`, `serialqueue_send`, `READY`, `GLINE` and `DRAIN` are explicit rows of `mcu` and `run` (HO-A), not facade rows.
- `host/include/ph/kc/configfile.h`: private `config_status_` (`status_raw_config`, an empty Dict until `read_main_config` builds it; W.9), `save_sections_`, `pending_` (insertion order, `nullopt` is Python `None`) and `save_pending_` (W.10), plus `#include <utility>`.
- `host/test/kc/p4/wrt_testenv.h` (W.1, Changes 126): `wr_S`, `wr_row`, `wr_hx`, inline functions in an anonymous namespace, used by every `test_wrt_*.cpp`.

## Measured numbers

W.11 Step 1, job `s2-p4-wrt-ut` (job 9651, `jogewindows`, musl):

| Executable | Count | T0.1 floor |
|---|---|---|
| `kc_t0_tests` | 6 passed, 0 failed, 0 skipped | 6 |
| `kc_p2_tests` | 67 passed, 0 failed, 0 skipped | 67 |
| `kc_p3_tests` | 337 passed, 0 failed, 0 skipped | 337 |
| `kc_p4_tests` | 43 passed, 0 failed, 0 skipped (the 2 `p4t0_` and the 41 `p4wrt_`) | 2 after T0.7 |
| `kc_p4_tests p4wrt_` | 41 passed, 0 failed, 0 skipped; `--list` names 41 | |
| `kc_p1_tests` (job `s2-p4-wrt-ut`, job 9657, `jogelab-vm`, glibc) | 132 passed, 0 failed, 0 skipped | 132 after T0.3 |

The 41 `p4wrt_` names: 3 json, 4 slog, 9 tape, 5 swrite, 10 seam, 1 roundtrip, 8 configfile and `p4wrt_s_cfg_from_real_configfile`.

W.11 Step 2, job `s2-p4-wrt-san` (job 9663, `jogewindows`, `-DKC_SANITIZE=ON`): `asan-init kc_p4_tests 1`, `./kc_p4_tests p4wrt_` ends `41 passed, 0 failed, 0 skipped`, no `AddressSanitizer` or `runtime error:` line.

W.11 Step 3, `G2 --track p4 --only 1,2` (prefix `s2-p4-wrt-`, on `62cbe3d`, the W.10 tree; this note changes no code): no `[FAIL`, both stages end `[ok]`, the run ends `gate: stages 1,2 done (partial run, no verdict)`. The lines that matter:

- stage 1: `build jogewindows kc_replay kc_digest kc_p1_tests smoke ok (199 s) [ok]`; the LTO twin `lto chelper-commands=8 flto-commands=8; def chelper-commands=8 flto-commands=0 ... (195 s) [ok]`.
- stage 2: `g2 replay references 73 ok, 0 failed, 1607 s [ok]` (one noble job per non-`w1` id); `g2 replay manifest --check ok (864 keys checked, 18 unchecked) [ok]`; the plan 1 groups `replay_` 13, `chelper_` 12, `shim_` 10, `digest_` 12, `chanm_` 13, each `<n> passed, 0 failed, 0 skipped`, plain and under the sanitizers (`w1 replay clean (ASan+UBSan+LSan, errorf=0)`); every one of the 74 ids replays with exit 0 and `errorf=0` (`w1`: 17791 tape rows, 5341 M records); `g2 replay w1 kc_cmp m S 5124/5124, kc_cmp: PASS [ok]`; the five ids without class S (`m21`, `m24`-`m27`, Changes 147) print `S: none in the reference or the replay [ok]`; `g2 replay M-class tapes compared 40 (minimum 20) [ok]`.

So the seam, a no-op without an installed `TapeLog`, leaves plan 1's replay of the 74 tapes unchanged.

W.8's round trip: the tape of plan 1's inline scene (3 mm at 0.0125 mm per step) has 16 rows; the replay gives 240 steps and 25 class S messages, and its digests equal the direct run's.

The three `cfg` vectors (W.5, job `s2-p4-wrt-meas-cfgvec`, native Python on the cluster; the SHA-256 of each preimage):

| Preimage | `cfg` |
|---|---|
| `[null,null]` | `95cb9b4f84ceff132cc7a875d8c192bf4997016a939ee64141c1fd628c0e8738` |
| `[{"config":{"sec":{"opt":"1"}},"save_config_pending":false,"save_config_pending_items":{},"settings":{},"warnings":[]},null]` | `1a9101209e1c6f4c99a1b1de4ff382962af129b30fa6baecb285a485d6da922f` |
| the same with `{"a":1}` for the second member | `99f79f9d030cc36cb8119b883d0fcd97f63de22fb527c356aa959870c4a39192` |

W.9's `p4wrt_s_cfg_from_real_configfile` gives the second hash from the real `ConfigFileObject` status, so the real status equals the fake one of W.5.

## Deviations

- `TapeLog` is inline in `chan_t.h` (Changes 23; the reason is above), not out of line in `chan_t.cpp` as 4.5 first had it.
- `Printer::write_s_record` is defined in `chan_s.cpp`, not in `printer.cpp` (Changes 22): a member may be defined in any translation unit of the library, and `printer.cpp` is run's file.
- `SLog::record` upper-cases the ASCII letters of `cmd` (`hooks.py _write_s` writes `cmd.upper()`; Changes 25); the caller passes the first word as it stands.
- `save_sections_` mirrors only the section names of the autosave block (`fileconfig.sections()`), not its options: `SAVE_CONFIG` is plan 4's, and `set` and `remove_section` need only `has_section`.
- Test text: the briefs' `KC_CHECK_EQ(x.lines().at(k), ...)` on a `lines()` that returns by value is wrapped as `std::string(x.lines().at(k))` (W.2 to W.6, W.9), and W.4 initialised locals whose addresses only are used (`-Werror=maybe-uninitialized`); no expected value changed. W.8 takes its digest from `ReplayOptions::on_case_done` (Changes 150).
- W.7 added the guard marker `// kc: rethrows FiberKilled (the handler ends in throw;)` to the five `catch (...)` lines of `chelper.cpp` (each ends in `throw;`); W.6's commit had left the guard red on three of them.

## UNVERIFIED, carried forward

- The raw option text of a multi-line `points` value (10.2, `ConfigFileObject::set` against `ph::cfg`) is checked only by the `cfg` of `p09` at G7, whose autosave profile holds a multi-line `points` value.
- The S tests (`test_wrt_swrite.cpp`, `test_wrt_configfile.cpp`) set `ModuleRegistry::set("gcode", nullptr)`: the `gcode` provider is run's, so the S record of a real run with the `gcode` object is first checked at the HO-A checkpoint and at G5.
- A freed address reused by a new object would throw `std::logic_error` from `call_new`, as Python raises `HarnessError`; `p4wrt_tape_return_forms` checks the throw for a repeated `(kind, address)` pair on the `TapeLog` alone, but no test frees a facade object and gets its address back, and no scenario is known to reach it.
- `trapq_extract_old` and `stepcompress_extract_old` rows are written when unmuted, though no replay row exists for them; an unmuted call (outside the S writer's `Mute`) would put a row on the tape on which `replay_tape` stops (`<fn> is not in the replay set`, exit 3, `replay.cpp:260`); the HO-A checkpoint and G5 compare the tape with the reference's.

## Merge readiness

W.11 Step 4: `bash host/tools/kc_check_paths.sh` and `KG G5 --track p4 --branch` on the committed tree are the task report's evidence (the note's commit is the marker the controller merges). This branch holds the base's stub `g5.sh` (the gate track is not in its history), so every G5 stage except `paths` and `old` prints `g5 <stage> partial (needs the gate track) [ok]`. The first integration verdict of the track is the controller's HO-A checkpoint, `g5 ckpt: m21 tape and M classes equal [ok]`.

## Notes for later tasks

- The head comment of `chan_s.h` (lines 2-3) still describes the T0.7 stubs ("record does nothing, size() is 0"); the briefs allowed only private-member edits to that header, so it was left. A later owner may reword it.
