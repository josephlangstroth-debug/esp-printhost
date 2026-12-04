# Stage 2 kc: as built, plan 1 (P10, the chip check GCH)

Written by Task P10.8. Track P10 is the cluster half of G-chip (SPEC 5.9 steps 1-2): the vendored step code as one replay driver
(`driver_core.c`) that builds on x86-64, aarch64 and the ESP32-S3 (under Espressif QEMU, with soft-double operation counters), and the gate
`GCH` that compares the three. Nothing is flashed and nothing is timed: the timing steps are plan 5. The binding text is the plan 1 contract
(`docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md`, section 5.4 GCH and amendments 47, 76, 77, 81, 85, 86, 87); this file records what
the code does where the contract left a choice, and the numbers measured.

Result in one sentence: on the emulated chip `d2_0` to `d2_4` and W1 are identical to the PC in `D_pay`, `D_full`, `D_batch` and `D_ret`
(and so are `d2_3_keep` and `d2_4_keep` when they are run by hand), so the vendored step code is bit-exact on the ESP32-S3's soft-double
libgcc (ROM) routines for everything the replays exercise. `## Fallback` (soft-double bit-exactness NOT shown) is not needed: gate stage 1 passes.

Abbreviations: `KP` = `host/tools/spikes/kc_timing/kc_p10_cluster.sh`, `CH` = `host/test/kc/golden/chip` (gitignored), `JT` =
`host/tools/jogelab-test.sh`, `JP` = `tools/jogelab-py.sh`.

## The gate

`host/tools/kc_gate/gchip.sh` defines the six stages of GCH that are not shared; each is a thin call of a `KP` subcommand (job names
`${GP}gch-<stage>`, default prefix with `--track p10` is `s2-p10-`). `paths` and `old` are T0's shared stages.

| stage | name | what it runs |
|---|---|---|
| 1 | `qemu` | `KP qemu` only (never `qemu-install`): QEMU 9.2.2 present, `ssi_psram` has `is_octal` and `size_mbytes`, `ldd` finds every library, the probe image boots and its counters are above zero, QEMU printed no `warning` line |
| 2 | `pc` | `JP` job `${GP}gch-dict` (dictionary header), `KP pack`, `KP pc`, the track's own checks, the `kc_replay` cross-check, the partial notes (below) |
| 3 | `image` | `KP image`: one image per D2 pack and per member of the QEMU set; prints `gch qemu set: <ids> [ok]` |
| 4 | `run` | `KP run`: every image under QEMU on node mini-s |
| 5 | `identity` | `KP identity`: chip `D_pay`, `D_full`, `D_batch`, `D_ret` against `CH/expected-x86_64.digest` |
| 6 | `opcounts` | `KP ops` (`--branch` on a branch) and the load estimate (`JP` job `${GP}gch-est`) |
| 7, 8 | `paths`, `old` | shared |

Stage 2 in order: (1) `JP --name ${GP}gch-dict --also <skr2-firmware directory> -- python3 -I host/tools/kc_gen_dict.py <its klipper.dict>`
(without the header `kc_replay` has an `#error`); (2) `KP pack`, before `KP pc`, because `KP pc` replays only the `CH/*.kcp1` that exist when it
starts; (3) `KP pc` (stage-chelper, d2pack when the ten D2 packs are absent, every pack of `CH` on x86-64 and aarch64); (4) the track's own checks,
four cluster jobs side by side: `kc_p10_replay --selftest` on jogewindows (`${GP}gch-selftest-x86`) and on macstudio (`${GP}gch-selftest-a64`),
each output must hold `selftest: ok (8 checks)` (`pc selftest <node> [ok]`), and `test_pack_tape.py` and `test_ops_report.py` of `$KT/tools/`
(`${GP}gch-t-pack`, `${GP}gch-t-ops`), whose last line must be exactly `OK` (`OK (skipped=<n>)` fails) (`pc test_pack_tape [ok]`,
`pc test_ops_report [ok]`); (5) when `host/src/kc/replay/kc_replay_main.cpp` exists, `kc_replay --tape <t> --digest` through `JT` (target
`kc_replay`, job `${GP}gch-xcheck`) for every tape that packed, and `pc <id> D_pay == kc_replay [ok]` when every case's `D_pay` equals the chip
driver's x86-64 line, else the partial note `needs P1 kc_replay`; (6) last, `needs P0 W1 tape` when `host/test/kc/tape/` holds no tape.

Partial notes (a branch only; the merged tree fails instead, `kc_partial` fails there): each text is passed to `kc_partial` once per run
(`$LOG/gch-partial.txt` remembers the texts), stage 2's before stage 6's. Stage 6 turns the `partial: <text>` lines of `KP ops` into notes
(`needs P0 W1 tape`, `needs P0 M tapes`). A branch run that has the W1 tape locally and no P1 `kc_replay` and no M tape ends
`GATE GCH: PASS (partial: needs P1 kc_replay, needs P0 M tapes)`.

Merged tree (no `--branch`): the QEMU set is `KC_GCH_QEMU` (default `w1,m01,m02,m03,m04,m05`; only read with `KC_GATE_TEST=1`; a set that lacks a
member of the default is ignored and the default used); every member must have an image, a chip log, an identity line and an opcounts file,
else `[FAIL: qemu set lacks <id>]` (stage 6: `[FAIL: opcounts: no counts for <id>]`); stage 2 must have packed exactly 28 tapes and printed 28
`pc <id> x86-64 == aarch64 [ok]` lines whose id does not start with `d2_`, else `[FAIL: <n> of 28 tapes packed ...]`. The `pc <id>` line count rule:
the P10 branch prints one `x86-64 == aarch64` line per pack it replays (10 D2 packs plus the tapes it has: 11 here); the merged tree must print
28 tape lines plus 10 D2 lines, 38 in all.

`GCH_BREAK=1` (read only with `KC_GATE_TEST=1`) flips one hex digit of the `D_full` of `d2_0` in the chip log for stage 5 and restores the log
afterwards: the line `identity d2_0 [FAIL: d2_0 D_full differs]` prints. Whether the run ends `gate: stages 5 done (partial run, no verdict)` is the
dispatcher's business (T0, frozen): a failing stage ends `GATE GCH: FAIL (identity)` with and without `--only` (see open issues).

## Frozen interfaces (P10.1-P10.7)

**Replay driver (`main/driver_core.{c,h}`, plain C, builds on x86-64, aarch64 and Xtensa)**
- `int kcp_run(const uint8_t* pack, size_t len, const char* scenario, const kcp_hooks_t* hooks)`: replays one KCP1 pack (scenario id = file name
  without `.kcp1`) and prints, per case, the `digest` line of contract 4.8 and the `rets` line, then `errorf scenario=<id> count=<n>` if `errorf`
  was called. Returns 0 ok, 1 `errorf` was called, 3 a row outside the replay set (opcodes 7, 21, 35), 4 malformed pack (bad magic or version,
  truncated record, trailing bytes, handle ordinal >= 64, past the next unused ordinal of its kind or already freed, unknown opcode, array longer
  than 64).
- `typedef struct { void (*ops_read)(uint64_t out[KCP_NOPS]); } kcp_hooks_t`: chip hooks, NULL on the PC; `ops_read` runs before and after every
  `itersolve_generate_steps` row. `void kcp_ops_read(uint64_t out[KCP_NOPS])` (`wrap_counters.c`, chip image only) copies the 20 counters.
- Counter order `KO_*`: `KO_ADD KO_SUB KO_MUL KO_DIV KO_NEG KO_EQ KO_NE KO_LT KO_LE KO_GT KO_GE KO_UNORD KO_I2D KO_U2D KO_LL2D KO_ULL2D KO_D2I
  KO_D2LL KO_D2ULL KO_D2U`, `KCP_NOPS` 20. The 20 wrapped symbols (`-Wl,--wrap=__<name>`, `__wrap___<name>` counts and calls `__real___<name>`, the
  libgcc ROM routine): `adddf3 subdf3 muldf3 divdf3 negdf2 eqdf2 nedf2 ltdf2 ledf2 gtdf2 gedf2 unorddf2 floatsidf floatunsidf floatdidf floatundidf
  fixdfsi fixdfdi fixunsdfdi fixunsdfsi` (the 18 of F5 section C.3 plus `__negdf2` and `__unorddf2`); the image's `nm` shows all 20 and the map file
  puts `__adddf3` at the ROM address `0x40002184`.
- `int kcp_vlq_decode(const uint8_t* p, size_t n, int32_t* out)`: Klipper's VLQ integer, bytes used, 0 on error (empty, truncated, more than 5 bytes).
- `struct stepcompress* kcp_last_sc(unsigned i)`: handle ordinal `i` of kind stepcompress of the last `kcp_run`'s last case; NULL past the end or for a
  freed handle (the `--fnv` check reads the history through it).
- `int kcp_trdispatch_probe(void)`: `trdispatch_alloc`, `trdispatch_start` with reason 1, `trdispatch_stop`; prints `trdispatch probe ok`, returns 0
  (a mutex-only probe: with no `trdispatch_mcu` set up `trdispatch_start` returns at once).
- `kcp_test_trapq_hooks(alloc_fn, free_fn, guard)`: selftest hook of the trapq guard (below); `(NULL, NULL, 1)` is the production behaviour.
- `p10_shim.c`: the eleven symbols of contract 3.5 plus `kcp_shim_set_batch_cb`, `kcp_shim_set_batch_end_cb`, `kcp_shim_sq_new/free`,
  `kcp_shim_reset`, `kcp_shim_error_count`, `kcp_shim_pysends`; `send_batch` clamps like `serialqueue.c:786-788`, a batch whose summed length is 0
  delivers nothing and gets no `0xFF`.
- Handle rule (contract amendment 81, following contract 4.1): a handle ordinal that is the next unused ordinal of its kind and first appears as an
  ARGUMENT (not as a return value) gets a default object of that kind (a trapq, stepcompress, kinematics object, ...); a gap, a freed handle and an
  ordinal >= 64 stay exit 4. W1 has no such row. P1's `kc_replay` may still exit 4 on use before creation, so the two replays can differ only on
  tapes that have one; the M.1 check of the M tapes covers it.

**Digest lines (contract 4.8, amendment 47)**: `digest scenario=<id> case=<k> msgs queue_step set_next_step_dir steps D_pay D_full D_batch` and
`rets scenario=<id> case=<k> n=<rows hashed> pysends=<n> D_ret=<64 hex>`. The digest is fed by `send_batch` members only; opcode 5
(`serialqueue_send`) rows are executed and counted in `pysends`, never hashed. `D_ret` is SHA-256 over the return value of every row that returns
one, little-endian, with these widths: 4 bytes (int32) for `steppersync_flush`, `stepcompress_reset`, `stepcompress_set_last_position`,
`stepcompress_queue_msg`, `stepcompress_queue_mq_msg`, `itersolve_generate_steps`, `itersolve_is_active_axis`, `input_shaper_set_sk`,
`input_shaper_set_shaper_params`; 8 bytes (the 64-bit value) for `stepcompress_find_past_position` (its square root is soft-double on the chip,
which is why `D_ret` exists); 8 bytes (the IEEE bits) for `itersolve_check_active`, `itersolve_calc_position_from_coord`,
`itersolve_get_commanded_pos` and `input_shaper_get_step_generation_window`.

**Extra driver lines (chip build, hooks != NULL; none on the PC)**: `ops scenario=<id> axis=<X|Y|Z|E> steps=<n> adddf3 subdf3 muldf3 divdf3 cmp conv
total per_step=<f.2>` (X, Y, Z, E order, axes seen), `ops-note scenario=<id> shaper=<yes|no>` (Q12: whether a generate call ran on a shaper
object, i.e. whether the shaper cost is inside the X/Y rows), `ops-other scenario=<id> total=<n>` (operations outside `itersolve_generate_steps`:
all counters at the end minus at the start minus the labelled axis totals; a generate call on an object without an axis label counts here),
`trdispatch-rows scenario=<id> mcu_setup=<n> start=<n> stop=<n>`. Labels: `cartesian_stepper_alloc(axis)` = X/Y/Z, `extruder_stepper_alloc` = E, a
shaper takes the label of the object it was given with `input_shaper_set_sk`. `steps` = sum of `queue_step` counts whose oid belongs to a
stepcompress object given to a kinematics object of that axis. `per_step` = `total*100/steps` in integer arithmetic.
`conv` = the eight int/double conversions plus `__negdf2`, `cmp` = eq+ne+lt+le+gt+ge+unord, `total` = add+sub+mul+div+cmp+conv. Image lines
(`main/main.c`): `KC_P10_START scenario= pack_bytes=`, `KC_P10_RESULTS rc=` (run_qemu.sh's done pattern), `KC_P10_STACK hwm_bytes=<n>` (the raw
`uxTaskGetStackHighWaterMark(NULL)`, which in ESP-IDF 5.4.1 on xtensa is bytes: the MINIMUM FREE stack; used = 8192 - n), `KC_P10_HEAP
internal_min_free= spiram_min_free= spiram_total=`, `KC_P10_PROBE start`, `trdispatch probe ok`, `KC_P10_DONE rc=`.

**`kc_p10_replay`** (PC build, `host/cmake/kc/p10.cmake`): `kc_p10_replay [--selftest] [--selftest-ops] [--fnv] <pack.kcp1>...` replays each pack and
exits with the worst `kcp_run` code (an unreadable file is 4; 2 usage; 1 for a failed selftest). `--selftest` runs 8 checks (`vlq clamp tinypack
pysend argfirst badpack sha256 trapq-guard`) and prints `selftest: ok (8 checks)` (the count is computed from the array, amendments 81 and 86);
`--selftest-ops` runs 4 checks (`ops-cases ops-shaper ops-unlabelled ops-trdispatch`, `selftest-ops: ok (4 checks)`) with a fake counter hook;
`--fnv` adds, after each pack, `fnv scenario=<id> stepper=<i> steps= cmds= digest=` per stepcompress and `fnv scenario=<id> digest=<16 hex>`: the
FNV-1a history digest of the D2 check (F3 section 8). **`kc_p10_d2pack --b64`** (`tools/d2_scenarios.c`) prints, per scenario and flavour, `=== PACK
<name>.kcp1 <bytes>`, the pack in base64 and `=== END`.

**`tools/pack_tape.py --tape <t.tape.jsonl> --out <x.kcp1> [--dump]`**: tape T to KCP1 (contract 4.9). Exit 0 ok, 2 usage, 3 a row not replayable
(function table rows 7, 21, 35) or not in the table, 4 malformed tape; prints `packed <n> records, <bytes> bytes, <k> events`. Rules the contract
leaves open: (a) implied lengths: a length argument that accompanies an array (`serialqueue_send len`, `steppersync_alloc sc_num`,
`stepcompress_queue_msg` and `queue_mq_msg len`, `n` of `input_shaper_set_shaper_params`) is not stored, the `u16` array length stands for it, and
the packer checks that it equals the array length (both arrays of `input_shaper_set_shaper_params` must have length `n`); (b) a null handle packs as
`0xFFFF`; (c) handle ordinals are per struct name, by first appearance as an argument or a return value, restart at each CASE row, and an
ordinal past the next unused one, a struct name that does not fit the signature, an ordinal >= 64 and a handle-returning row whose `r` is not the
next ordinal of its kind are exit 4; (d) arrays hold at most 64 elements; (e) the `DRAIN` event row is dropped: no record, not counted in
`nrecords` or in `<k> events`, never an error, as `kc_replay` skips it (contract amendment 76). `--dump` first prints one JSON object per record
read back from the written bytes: `{"fn":..,"a":[..]}` for a call (implied lengths rebuilt, handles `"<struct name>:<ordinal>"` or null, integers as
integers, doubles as `float.hex()` strings) and `{"ev":"READY"}`, `{"ev":"GLINE","i":n}`, `{"ev":"CASE","id":n}` for an event.

**`ops_report.py parse <chip logs> --out-dir <dir>`** writes `opcounts-<id>.json` (keys `scenario shaper axes other_total`) and prints
`opcounts <id> shaper=<yes|no> other=<n> [ok]` and one `opcounts <id> axis=<A> ... per_step=<f.2> (SPEC 5.9 assumes ...) [ok]` line per axis; a bad
total, a repeated axis, a missing `ops-note` or `ops-other` line or no ops line at all is `[FAIL: ...]` and the old json is removed. `estimate
<json...> --speed <mm/s>` prices the counts (section "Estimate").

**`KP` subcommands**: `stage-chelper` (prints `chelper: vendored` or `chelper: staged`), `d2pack`, `pc`, `pack`, `qemu`, `qemu-install`, `image
[--scenarios a,b]`, `run [--scenarios a,b]`, `identity [--scenarios a,b]`, `ops [--branch] [--scenarios a,b]`, `ops-selftest`. Table lines:
`pc <id> x86-64 == aarch64`, `pc d2_<n> expire == keep`, `pc <id> steps <n>`, `fnv ...`, `pack <id> <n> records`, `qemu version ...`, `qemu ldd
missing=<none>`, `qemu smoke KC_PROBE add= mul=`, `image <id> build ok / wrap symbols 20 / rom __adddf3 0x40002184 / bytes 4194304 / app <n> bytes <
1048576`, `run <id> qemu rc=0 (<s> s) / psram ... / stack free= used= / heap ... / probe / trdispatch rows`, `identity <id> D_pay D_full D_batch D_ret
equal`, `opcounts ...`. Pack names: `d2_<n>` (n = 0..4; history expired: `steppersync_flush` clears history up to the move clock and
`trapq_finalize_moves` runs after every flush, the pack the chip runs) and `d2_<n>_keep` (nothing expired, as the D2 harness: the FNV check); the two
flavours change no message byte (`pc d2_<n> expire == keep`). The scenarios: `d2_0` X homing 275 mm at 50 mm/s, `d2_1` Z homing 275 mm at 15 mm/s,
`d2_2` ten 100 mm diagonal moves at 200 mm/s on X and Y, `d2_3` 40 mm squares at 60 mm/s with X, Y and E with pressure advance (forty moves),
`d2_4` 2000 short curve segments of 0.5 mm with X, Y and E with pressure advance. W1 is `w1` (`CH/w1.kcp1`, packed from `host/test/kc/tape/w1.tape.jsonl`).

## Measured numbers

All taken through the gate on the P10 branch (cluster jobs). The first table is one full run of stages 1-6 (3 Dec 2026); the wall time and the free stack vary from run to run (ranges below), the other columns do not.

**QEMU**: `qemu-system-xtensa --version` prints `QEMU emulator version 9.2.2 (esp_develop_9.2.2_20261109)` (Espressif release
esp-develop-9.2.2-20261109, sha256 `fbc3bffa9fa71192847969a627a584aabe2e86d85bed4902a096ff06c2b8a815`). `ldd` on node mini-s: no library missing
(`libSDL2-2.0.so.0`, `libslirp.so.0`, `libpixman`, `libgcrypt`, ... all found); on jogewindows, jogelab-vm and beelink `libSDL2-2.0.so.0` and
`libslirp.so.0` are not found and QEMU cannot start, which is why QEMU runs only on mini-s (`-p all -w mini-s`, at most 2 at once, `--mem=1200`;
the node is a small box that also serves live services). The boot smoke test of the probe image printed `KC_PROBE ... add=69382 mul=78470`.
`ssi_psram` lists the properties `is_octal` and `size_mbytes`.

| scenario | boot to done, QEMU wall (s) | image app (bytes) | `KC_P10_STACK` free / used (bytes) | internal heap min free | PSRAM peak used (bytes) | msgs | steps |
|---|---|---|---|---|---|---|---|
| d2_0 | 6 | 194432 | 6084 / 2108 | 375871 | 35072 | 26 | 88000 |
| d2_1 | 21 | 195712 | 5940 / 2252 | 375871 | 133376 | 71 | 880000 |
| d2_2 | 14 | 195648 | 5908 / 2284 | 373079 | 264452 | 734 | 452540 |
| d2_3 | 17 | 207488 | 5652 / 2540 | 349395 | 133380 | 1539 | 549896 |
| d2_4 | 17 | 628656 | 5732 / 2460 | 32135 | 92512 | 3932 | 445324 |
| w1 | 103 | 443472 | 5604 / 2588 | 259763 | 526604 | 5124 | 3980098 |

Every merged image is 4,194,304 bytes (padded with `0xFF`), every app binary is below the 1,048,576-byte slot, PSRAM total is 8,388,608 bytes.
The wall time and the free stack move between runs of the same image (timing of the emulated interrupts): over all runs of the track W1 took
101-104 s, its free stack was 5604-5828 bytes, and the free stack of every scenario stayed within 5604-6084 bytes (used 2108-2588 of 8192).
d2_4 exhausts internal RAM (32 KB left) and falls back to PSRAM below the 16 KB threshold (see deviations). The W1 pack is `CH/w1.kcp1`,
249,935 bytes, 17,788 records (the contract said about 189 KB from F5 section D.3).

**Q14 (does `trdispatch.c` run under FreeRTOS)**: the W1 image's replay executed its real `trdispatch_mcu_setup`, `trdispatch_start` and
`trdispatch_stop` rows 31 times each (`run w1 trdispatch rows mcu_setup=31 start=31 stop=31 rc=0`); the mutex-only `trdispatch probe` ran in every
image (`trdispatch probe ok`, `KC_P10_DONE rc=0`). The D2 scenarios have no `trdispatch` rows (`0 0 0`).

**Identity**: stage 5 prints `identity <id> D_pay D_full D_batch D_ret equal [ok]` for `d2_0 d2_1 d2_2 d2_3 d2_4 w1`; `d2_3_keep` and `d2_4_keep` ran equal
in the P10.7 rounds with `KP identity --scenarios` (they are not in the default set of `KP image`, which builds the five D2 ids plus the QEMU set). The x86-64 and aarch64 `expected-*.digest` files are byte-identical (`cmp`), 22 lines each on the P10 branch (ten D2 packs plus W1, a `digest` and a `rets` line
each; on the merged tree 76 lines for 38 packs). `D_pay` of each (the chip and both CPUs agree) and the first 16 hex digits of the others:

| scenario | D_pay | D_full | D_batch | D_ret | rets n | pysends |
|---|---|---|---|---|---|---|
| d2_0 | `3dd1b15a24ab15219920b7e70c3c3661927e7c06a7ee58c63d1b5410b71b4249` | `39329da90ecbf3ab` | `8a54bfc511acc9de` | `b5fdab78d8947eac` | 28 | 0 |
| d2_1 | `395d7a15621730ea7c5afe8a4af35952c8746c2be273e95e52fd95512173a019` | `f9406ce62a1b3e69` | `e8ed9bb5247c33ca` | `7b6436b0c98f6238` | 80 | 0 |
| d2_2 | `9eea1f907afd83d2f25b0578d2f3ec218ff887c433edad9527645e4577d31a8e` | `8b5031ab03cbe312` | `aaef8547f2c5417d` | `e3c2af35d1dfc500` | 42 | 0 |
| d2_3 | `148a27abecf2ab3539310799f241d3835e5dcf1212eafa0c5d59837a23016390` | `1df243e93009b239` | `87783aff2ce47d9c` | `d2710a3a6574fc3d` | 228 | 0 |
| d2_4 | `12cfe158a6a4bbca3db6e051ba4b86aea5d4e8cb4fdec0eb9f5b97851c0a2016` | `8c312cb6a429a84c` | `aec0e4a04be0490d` | `4925b9b6329f2434` | 212 | 0 |
| w1 | `0d11604c4b66f24e5ec64915ab10f10c54b2e48e1ef4ffdc71dd3f31aadbefed` | `abe3a1cbb25c6efe` | `a5718ea7cc7901cc` | `3b1a0a4db16d5d83` | 11546 | 217 |

The D2 history digests of F3 section 8 hold on both CPUs (`fnv d2_0_keep cde6ee6adb27158d`, `d2_1_keep 9bde78eb5cb01554`, `d2_2_keep
8dc05f52ae9d6583`, `d2_3_keep 3a6951591aaf4661`, `d2_4_keep 04a4d915e013ca4a`; per stepper `d2_3_keep` 256000/256000/37896 steps in 306/305/808
commands, `d2_4_keep` 202066/205275/37983 steps in 1933/1901/69 commands). The `[info: libm cos/sin differ from the D2 run]` line of `d2_4_keep` was
never printed: its digest equals F3's.

**Operation counts per axis (chip, informational)**: `shaper=` is the `ops-note` value of the scenario (W1 is the only run with an input shaper).

| scenario | shaper | axis | steps | adddf3 | subdf3 | muldf3 | divdf3 | cmp | conv | total | per step |
|---|---|---|---|---|---|---|---|---|---|---|---|
| d2_0 | no | X | 88000 | 707474 | 619465 | 796282 | 88619 | 444008 | 88000 | 2743848 | 31.18 |
| d2_1 | no | Z | 880000 | 7060957 | 6182619 | 7948416 | 884081 | 4425077 | 880000 | 27381150 | 31.11 |
| d2_2 | no | X | 226270 | 1791007 | 2027814 | 2312968 | 265806 | 1373596 | 226283 | 7997474 | 35.34 |
| d2_2 | no | Y | 226270 | 1791002 | 2027814 | 2312963 | 265806 | 1373596 | 226283 | 7997464 | 35.34 |
| d2_3 | no | X | 256000 | 1881398 | 2136975 | 2416280 | 272089 | 1381957 | 256000 | 8344699 | 32.59 |
| d2_3 | no | Y | 256000 | 1881360 | 2136937 | 2416233 | 272083 | 1381910 | 256000 | 8344523 | 32.59 |
| d2_3 | no | E | 37896 | 1479143 | 748432 | 2534411 | 46729 | 819555 | 38019 | 5666289 | 149.52 |
| d2_4 | no | X | 202066 | 1487323 | 1680443 | 1887989 | 213162 | 1096964 | 202084 | 6567965 | 32.50 |
| d2_4 | no | Y | 205275 | 1517021 | 1699030 | 1916940 | 216380 | 1113127 | 205293 | 6667791 | 32.48 |
| d2_4 | no | E | 37983 | 2244054 | 1071804 | 3893778 | 50012 | 1164792 | 37984 | 8462424 | 222.79 |
| w1 | yes | X | 478400 | 3959632 | 4587695 | 5195441 | 605655 | 3179813 | 478404 | 18006640 | 37.63 |
| w1 | yes | Y | 326400 | 2554051 | 2957798 | 3330407 | 382727 | 1988903 | 326410 | 11540296 | 35.35 |
| w1 | yes | Z | 3056320 | 21840386 | 26527277 | 29161656 | 3293465 | 16730130 | 3056325 | 100609239 | 32.91 |
| w1 | yes | E | 118978 | 4421564 | 2316910 | 7656550 | 143946 | 2231697 | 119007 | 16889674 | 141.95 |

SPEC 5.9 assumed about 30 operations per step for X, Y and Z and about 155 for the extruder with pressure advance. `ops-other` (operations outside
`itersolve_generate_steps`): 128, 283, 616, 4537, 80865 and 33728 for `d2_0`..`d2_4` and `w1`. The D2 scenarios have no input shaper, so their X/Y
counts exclude the shaper wrapper (Q12); W1's include it.

## Deviations from the contract and choices where it was open

- Extra files: `main/pc_main.c` (the `kc_p10_replay` entry point and its selftests), `tools/ops_report.py` and its test `test_ops_report.py`,
  `test_pack_tape.py`; extra CMake target `kc_p10_d2pack`; `kc_p10_replay` is built from `pc_main.c`, `driver_core.c`, `p10_shim.c`, `sha256.c` and
  the eight vendored `.c` files `itersolve stepcompress trapq kin_cartesian kin_extruder kin_shaper trdispatch msgblock`; first-party files build
  under `-Wall -Wextra -Werror`, the vendored ones with `-Wno-error` (gcc 15 warnings) and the vendored directory as a SYSTEM include.
- Implied-length rule and `DRAIN` rule of contract 4.9: see `pack_tape.py` above (amendment 76 for `DRAIN`).
- `conv` includes `__negdf2` (contract amendment 77 table); the 20 wrapped symbols are the 18 of F5 C.3 plus `__negdf2` and `__unorddf2`.
- Extra output lines: `rets` (amendment 47), `ops-note`, `ops-other`, `trdispatch-rows`, `KC_P10_HEAP`, `pc d2_<n> expire == keep`, `pc <id> steps`, the
  `fnv` lines, and the stage 2 self-checks (`pc selftest`, `pc test_pack_tape`, `pc test_ops_report`).
- Stage-1 line wording: `qemu version <string> ssi_psram is_octal size_mbytes [ok]`, `qemu ldd missing=<none> [ok]`, `qemu smoke KC_PROBE add= mul= [ok]`;
  a missing library is `qemu ldd missing=<libs> [FAIL: qemu: missing <libs>]`; a missing binary prints `qemu: not installed, run KP qemu-install after
  the owner's yes` and the gate adds a `[FAIL: qemu: ...]` line.
- `golden/chip` (gitignored) holds: `<id>.kcp1` (the ten D2 packs and every packed tape), `expected-x86_64.digest` and `expected-aarch64.digest`
  (every `digest` and `rets` line), `qemu-<id>.log` (the UART log), `qemu-smoke.log`, `opcounts-<id>.json`.
- Staged chelper directory: while P1's `host/third_party/klipper_chelper/` does not exist, `KP stage-chelper` copies the 17 files of contract 2.4 from
  the stage2 groundwork Klipper checkout to `host/test/kc/out/p10-chelper` (gitignored) and prints `chelper: staged`; `p10.cmake` and the image build
  prefer the vendored directory (`chelper: vendored`). The merged tree reads the vendored one.
- QEMU runs on node mini-s only and why: a library probe found `libSDL2-2.0.so.0` and `libslirp.so.0` missing on every other x86 node (no root, no
  apt, nothing may be downloaded); mini-s has them. The ESP-IDF builds and the install stay on jogewindows. At most 2 QEMU jobs at once
  (`--dependency=afterany` of the job two places earlier), `--mem=1200`, `-c 1`.
- QEMU 9.0.0 to 9.2.2 (contract amendment 87, owner-approved 2026-12-03): 9.0.0 has no ESP32-S3 PSRAM (`PSRAM ID read error`), and `d2_4` and W1 need
  it. The 9.2.2 runs use `-m 8M -global driver=ssi_psram,property=is_octal,value=true`, and 9.2.2 renamed the machine devices, so the two other
  globals are `timer.esp32s3.timg` (`wdt_disable`) and `nvram.esp32s3.efuse` (`drive`); with the 9.0.0 names (`...esp32c3...`) the first 9.2.2 run
  printed `warning: global ... has invalid class name` twice and neither took effect. Any QEMU `warning` line now fails a run and the smoke test
  (`QEMU_WARN count=0`). `KP qemu-install` (and `install_qemu.sbatch`) install this package by its pinned hash (16,006,136 bytes, sha256
  `fbc3bffa9fa71192847969a627a584aabe2e86d85bed4902a096ff06c2b8a815`, also compared with the release's checksum file) and skip everything when the
  binary exists, which is the cluster's state; a fresh install is a download and needs the owner's yes. The old 9.0.0 package stays on disk, unused,
  and no job searches the install tree for "a" binary: they use `QEMU_PKG`/`Q` of `qemu-env.sh`. `qemu-install` cannot start the binary (jogewindows
  lacks the libraries): `KP qemu` on mini-s is the proof that it runs.
- `strap_mode` dropped (controller ruling, P10.5): with `-global driver=esp32s3.gpio,property=strap_mode,value=0x07` the probe image did not boot (the
  ROM printed `boot:0x7 (UART0_BOOT)` and waited for a download); without it the ROM reports `boot:0x4 (SPI_FLASH_BOOT)` and the image runs. The eFuse
  drive pair and `-monitor none` stay.
- `esp_psram` is in the image's `COMPONENTS` (`CMakeLists.txt`): a component outside the list has no Kconfig, so `CONFIG_SPIRAM` was silently ignored
  until it was added. `sdkconfig.defaults`: `CONFIG_SPIRAM=y`, `CONFIG_SPIRAM_MODE_OCT=y`, `CONFIG_SPIRAM_SPEED_80M=y`, `CONFIG_SPIRAM_USE_MALLOC=y`
  with the default always-internal threshold of 16384 bytes; `SPIRAM_IGNORE_NOTFOUND` is not set (a missing PSRAM panics).
- PSRAM placement is not modelled: QEMU gives the PSRAM no timing and no cache, and `CONFIG_SPIRAM_USE_MALLOC` puts allocations above 16 KB in PSRAM
  while smaller ones fall back to PSRAM only when internal RAM runs out, which `d2_4` does (it appends about 4000 moves, 384 KB, up front and leaves
  32 KB of internal RAM). Which structures the real core keeps in PSRAM is plan 5's question.
- The `run` check requires the PSRAM lines of the boot log: `esp_psram: Found 8MB PSRAM device` and `SPI SRAM memory test OK` (a missing line is a FAIL),
  and fails on a PSRAM init error line. The emulated chip also prints `W MSPI Timing: tuning fail, best point is fallen back` (no real PSRAM timing in
  QEMU); the run prints it as an `[info]` line, the memory test passes and the run is fine.
- The trapq head-sentinel guard (contract amendment 85; the debug findings, the evidence and the adversarial check are in `docs/dev/kc-p10-d2_3-debug.md`): `kin_extruder.c`
  `pa_range_integrate` (and the same walk in `kin_shaper.c:81`) steps back with `list_prev_entry` past the trapq head sentinel when the first move of a
  trapq starts at print_time 1.0 plus half the smoothing time or earlier; that reads the list root inside `struct trapq` as a fake `struct move`
  whose other 80 bytes are the heap bytes before the allocation. musl x86-64, glibc and the ESP32-S3 heap gave three different values; on the chip
  `half_accel` was a NaN, which made the extruder generate spurious steps (`d2_3`: 37914 steps on the chip, 37896 on the PC), and without the guard
  the plain replay also failed on aarch64 (`errorf: Invalid sequence`). It was not the ROM soft-double, libgcc, libm, QEMU or the flags. The driver
  links a `calloc`'d all-zero guard move as the head sentinel's predecessor of every trapq it allocates (opcode 30 and a handle first seen as an
  argument) and unlinks it before `trapq_free`; no vendored file changed and the expected digests and the F3 reference stay valid. Rule for the
  stage-2 core (plan 3): every trapq the core allocates gets the same guard, or the core proves its first move starts after 1.0 + the half smoothing
  time. P1's padded `Trapq` facade (zeroed bytes in front of each trapq) is an accepted form of the guard.
- The `--selftest` count is 8 (amendments 81 and 86: `argfirst` and `trapq-guard` were added after the plan text said 6).

## Estimate (an ESTIMATE, not a measurement)

Neither F5 nor the D2 spike measured a soft-double cost per operation: D2's 9.6 microseconds is a hand count with assumed cycles (F5 section C.1).
This section therefore prices the measured operation counts above with SPEC 5.9's assumed cycles on the 240 MHz core: 60 cycles per add, sub,
compare and convert, 100 per mul, 170 per div. Command (the files of the scenarios of the run): `JP --name ${GP}gch-est -- python3
host/tools/spikes/kc_timing/tools/ops_report.py estimate host/test/kc/golden/chip/opcounts-*.json --speed 150`. At 150 mm/s the demand is 48,000 steps per
second on X or Y along one axis (33,941 per axis on a 45 degree diagonal) at 320 steps per mm, and for E the D2 ratio 0.0165 x 2,298.03 steps/mm gives
5,688 steps per second; Z has cycles and capacity but no load (a speed along Z is not a print speed). `load_1core` is demand times cycles per step
over 240 MHz, `load_2core` assumes two ideal cores.

```
ESTIMATE (SPEC 5.9 assumed cycles: 60 per add/sub/compare/convert, 100 per mul, 170 per div, 240 MHz; not measured)
estimate d2_0 axis=X shaper=no cycles_per_step=2343.53 steps_per_s_core=102410 demand_steps_per_s=48000 diag_steps_per_s=33941 load_1core=0.47 load_2core=0.23
estimate d2_1 axis=Z shaper=no cycles_per_step=2338.70 steps_per_s_core=102621 demand_steps_per_s=n/a load_1core=n/a load_2core=n/a
estimate d2_2 axis=X shaper=no cycles_per_step=2658.80 steps_per_s_core=90266 demand_steps_per_s=48000 diag_steps_per_s=33941 load_1core=0.53 load_2core=0.27
estimate d2_2 axis=Y shaper=no cycles_per_step=2658.79 steps_per_s_core=90267 demand_steps_per_s=48000 diag_steps_per_s=33941 load_1core=0.53 load_2core=0.27
estimate d2_3 axis=X shaper=no cycles_per_step=2450.25 steps_per_s_core=97949 demand_steps_per_s=48000 diag_steps_per_s=33941 load_1core=0.49 load_2core=0.25
estimate d2_3 axis=Y shaper=no cycles_per_step=2450.19 steps_per_s_core=97951 demand_steps_per_s=48000 diag_steps_per_s=33941 load_1core=0.49 load_2core=0.25
estimate d2_3 axis=E shaper=no cycles_per_step=11782.09 steps_per_s_core=20370 demand_steps_per_s=5688 load_1core=0.28 load_2core=0.14
estimate d2_4 axis=X shaper=no cycles_per_step=2440.02 steps_per_s_core=98360 demand_steps_per_s=48000 diag_steps_per_s=33941 load_1core=0.49 load_2core=0.24
estimate d2_4 axis=Y shaper=no cycles_per_step=2438.42 steps_per_s_core=98424 demand_steps_per_s=48000 diag_steps_per_s=33941 load_1core=0.49 load_2core=0.24
estimate d2_4 axis=E shaper=no cycles_per_step=17613.09 steps_per_s_core=13626 demand_steps_per_s=5688 load_1core=0.42 load_2core=0.21
estimate w1 axis=X shaper=yes cycles_per_step=2832.02 steps_per_s_core=84745 demand_steps_per_s=48000 diag_steps_per_s=33941 load_1core=0.57 load_2core=0.28
estimate w1 axis=Y shaper=yes cycles_per_step=2658.50 steps_per_s_core=90277 demand_steps_per_s=48000 diag_steps_per_s=33941 load_1core=0.53 load_2core=0.27
estimate w1 axis=Z shaper=yes cycles_per_step=2475.30 steps_per_s_core=96958 demand_steps_per_s=n/a load_1core=n/a load_2core=n/a
estimate w1 axis=E shaper=yes cycles_per_step=11224.57 steps_per_s_core=21382 demand_steps_per_s=5688 load_1core=0.27 load_2core=0.13
```

What this does and does not say: ladder rungs 3-6 of SPEC 5.9 change operation counts and are not estimated here. The answer in microseconds and the
highest sustained speed per rung wait for the on-chip steps 3-4 (plan 5), which run on real hardware with a real clock; the ROM routines' cycle costs
and the PSRAM latency are exactly what this estimate assumes.

## Open issues

State of the merged tree on `0841614` (the notes of the P10 branch about a partial gate, M tapes that "never ran", 2,400 s per run and "about 80 minutes" are superseded by this list).

- **Merged-tree run (`bash host/tools/kc_gate.sh all --track m`, 2026-12-03; the merged tree accepts no partial).** `GATE GCH: PASS`, 58 minutes. 28 tapes packed and replayed on both CPUs; the QEMU set
  (`d2_0` to `d2_4`, `w1`, `m01` to `m05`) built (7 to 10 s per image, 11 images in 2 min 18 s) and ran (QEMU wall time about 3 s per M tape, W1 about 104 s); `identity` 11 of 11 equal on the emulated
  chip; the expected digest files hold 76 lines for 38 packs (a `digest` and a `rets` line each, not the 22 lines of the branch run above); the `kc_replay` cross-check ran: 28 lines
  `pc <id> D_pay == kc_replay [ok]`. The final review also compared the WHOLE digest line (`msgs`, `queue_step`, `set_next_step_dir`, `steps`, `D_pay`, `D_full`, `D_batch`) of `kc_replay` with the chip
  driver's x86-64 line for all 28 tapes in the recorded tables: no difference (the gate itself compares `D_pay` only, PC2). The `KP run` timeout of 2,400 s and its 1 h Slurm limit still exceed the
  30-minute cluster cap (PC4) although the longest run is about 104 s, and a job pending on the one QEMU node blocks the wait loop of `run()` without a bound.
- The default image set of `KP image` is the five D2 ids plus the QEMU set; the `_keep` flavours are chip-checked only by hand (`KP image
  --scenarios ...`, `KP identity --scenarios ...`), as in the P10.7 rounds. The gate's default chip set is 11 images, the five D2 packs and 6 of the 28 tapes (`w1`, `m01` to `m05`): the final review built and ran `c00` and `m06` to `m20` once outside the
  gate (16 more tapes, all equal to x86-64 in all four hashes), so only the six W variants (the id check rejects the dot of `w1_gap0.02`) were never on the chip (PC9).
- The dispatcher (T0, frozen) prints `GATE GCH: FAIL (identity)` and exits 1 for a failing stage also with `--only`; the contract text of amendment 77(g)
  says the `--only 5` negative run ends `gate: stages 5 done (partial run, no verdict)`, which the dispatcher only prints when every named stage passes (amendment 89e).
  The FAIL line `[FAIL: d2_0 D_full differs]` is printed as specified.
- PSRAM latency, cache behaviour and the real timing of the soft-double ROM routines are not modelled by QEMU; the load figures above are estimates.
- Stack: `app_main` runs on an 8192-byte stack and uses 2.1-2.6 KB; the real core's fibers and reactor are not in this measurement.
- Contract 5.4 now says `selftest: ok (8 checks)` and the 9.2.2 QEMU package (patched after the final review, amendments 87 and 94); the plan's "6 checks" lines and its 9.0.0 download steps carry a
  "superseded" marker.
- **Pins to update when the corpus or the IDF changes:** `GCH_TAPES=28` (`gchip.sh:16`); the QEMU set `KC_GCH_QEMU` (default `w1,m01,m02,m03,m04,m05`, with the D2 ids); the selftest counts (8 and 4:
  `selftest: ok (8 checks)`, `selftest-ops: ok (4 checks)`); the D2 FNV digests and step table (`d2_checks` in `kc_p10_cluster.sh`); the ROM proxy symbol `__adddf3` at `0x40002184` (the one symbol
  that stands for the "wrapped routines are the ROM ones" claim, PC6); the QEMU pin (package `esp_develop_9.2.2_20261109`, 16,006,136 bytes, sha256
  `fbc3bffa9fa71192847969a627a584aabe2e86d85bed4902a096ff06c2b8a815`, in `qemu-env.sh` and `install_qemu.sbatch`).
- **The `load_1core` rows of the estimate are per axis and must be summed.** For the `d2_3` shape at 150 mm/s: 2 x 33,941 steps/s x 2,450 cycles (X and Y on a 45 degree diagonal) plus 5,688 steps/s x
  11,782 cycles (E) = 233.3 M of the 240 M cycles/s, about 0.97 of one core, which agrees with SPEC 5.9's "above 1.0 at 150 mm/s" (PC7). Plan 5 adds a combined row.
- **CASE-first packs.** `driver_core.c` (`case 0xf2`) prints an empty case 0 for a pack that opens with a CASE record, while `kc_replay` skips the empty implicit case 0 (amendment 89b). None of the 28 tapes
  and none of the D2 packs opens with CASE, so nothing differs today (PC8).
- **Tool versions and the smoke image.** ESP-IDF 5.4.1 with the toolchain `esp-14.2.0_20241119`, Espressif QEMU 9.2.2. The stage-1 smoke test boots the probe image of the F5 spike,
  `s2p/f5/out/kc_timing_probe_build/merged.bin` below the cluster project directory (`KP`'s `PROBE_IMG`, `kc_p10_cluster.sh:296`, overridable with `KC_PROBE_IMG`; 225,840 bytes, sha256
  `cadec4c3d83b37159f6f9713c4b62ad63ae2685a820c6d580dd380805fa2c2c9`), and requires `KC_PROBE add=<a> ... mul=<m>` with both above zero (P10.5 run: add=69382, mul=78470, the first dynamic proof of the `--wrap`
  counters).
- **Carried to plan 5 and to the publish pass (final review, P10 area).** The ESP-IDF install, `build_idf.sbatch` and `install_qemu.sbatch` are not reproducible from the repository alone (the download path of
  `install_qemu.sbatch` was never run and its `mv "$TMP" "$DEST"` nests when `DEST` exists; tool versions are not recorded by the gate); `kc_p10_replay` is never run under a sanitizer in a gate (a one-off
  run of `--selftest`, `--selftest-ops` and all 38 packs was clean, ASan and UBSan, `detect_leaks=0`); only one negative test of the gate (`GCH_BREAK`) is committed for about twenty FAIL branches (PC5);
  amendment 85's trapq-guard rule is enforced by convention only (PC10): plan 3's first task adds `git grep -n 'trapq_alloc(' -- host/src/kc host/include/ph/kc`, allowed only in
  `src/kc/chelper/chelper.cpp`.
