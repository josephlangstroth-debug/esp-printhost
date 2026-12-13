# kc_twin: random twin generator for gate G2 stage 3

`twin_gen.py` drives Klipper's own `c_helper.so` (through `chelper.get_ffi()`, Klipper commit 2817b348) with random trapezoid queues and a
real file-mode `serialqueue`. For every case it writes what the vendored
C core must reproduce byte for byte: the calls made (tape T) and the step messages the real serialqueue wrote (raw M records, class S).
`kc_replay` replays the tape through the vendored chelper of this repository, and `twin_cmp.py` compares the two.

It runs in the noble sandbox only (cffi, glibc 2.39, CPython 3.12.3). Never run it on the laptop.

## Usage

```
host/tools/kc_ref/kc_noble.sh --name s2-p1-twin --cpus 4 --time 25 --fetch out/twin:$PWD/host/test/kc/tape -- \
  'python3 host/tools/kc_twin/twin_gen.py --kin extruder_pa --flips on --cases 2000 --seed 7 --out $KC_WORK/out/twin'
```

`--kin cartesian|extruder|extruder_pa`, `--flips on|off`, `--cases N`, `--seed S`, `--out DIR`. The run writes

| file | content |
|---|---|
| `DIR/<kin>-<flips>-<seed>.tape.jsonl` | tape T (contract 4.1): header with scenario `twin-<kin>-<flips>-<seed>`, one `CASE` row per case, `READY` once in case 0 |
| `DIR/<kin>-<flips>-<seed>.ref.m.jsonl` | raw M records of the S class (contract 4.2), `case` set, clocks null |
| `DIR/<kin>-<flips>-<seed>.ref.digest` | one `digest` line per case (contract 4.8), `D_full=n/a D_batch=n/a` |

and prints `twin_gen: kin=<k> flips=<f> cases=<n> rows=<r> sha256=<tape sha256>`. Exit 1 on `twin_gen: drain timeout`, on any `errorf` of
the vendored C, on a nonzero return of `itersolve_generate_steps` or `steppersync_flush`, and on a truncated reference (the bytes the
serialqueue reports as written differ from the size of the file). Roughly 15 to 50 KB of M records and 4 KB of tape per case; a run of
2000 cases takes about 20 s.

A case is a pure function of `(kin, flips, seed, case number)` (`random.Random((seed << 32) | k)`), so one case can be regenerated alone.

## Replay and comparison (the shard layout of G2 stage 3)

One shard is one `(kin, flips, seed)` triple, a few thousand cases each, so the files stay small enough for a 30-minute job. The stage runs
the six `(kin, flips)` combinations with the seeds of its shard list: `twin_gen.py` in noble writes the three files; `kc_replay --tape
<shard>.tape.jsonl --out <dir> --digest > <shard>.got.digest` replays them; then

```
twin_cmp.py --ref-m <shard>.ref.m.jsonl --got-m <dir>/m.jsonl --ref-digest <shard>.ref.digest --got-digest <shard>.got.digest
```

prints `twin_cmp: <n> cases equal` (exit 0) or `twin_cmp: FAIL case <k> <what>` (exit 1). Per case it compares the ordered S-class payload
bytes and the digest fields `msgs queue_step set_next_step_dir steps D_pay`. The reference side has no batch boundaries, so `D_full` and
`D_batch` are ignored whenever either side is `n/a`; two real hashes (x86-64 against aarch64) are compared.

## What a case is

* One real `serialqueue_alloc(fd, ord('f'), 0)` per case, writing to a temporary file; right after it
  `serialqueue_set_clock_est(sq, 1e12, <virtual t>, 0, 0)` as Klipper's clocksync does. Without an estimate messages with a `min_clock` never
  leave the `upcoming` queue and every case with steps would end in `drain timeout`. (The estimate is `conv_time * 1e12` clocks per second of
  the monotonic clock; a node with more than 208 days of uptime overflows the clock cast and shows up as a drain timeout.)
* Before `serialqueue_exit` the twin polls the raw, unproxied `serialqueue_get_stats` (10 ms steps, at most 5 s) until `ready_bytes` and
  `upcoming_bytes` are 0 (the exit barrier of F2 3.3: messages still queued would be lost and truncate the reference).
* The vendored `serialqueue_free` leaves the two pipe descriptors of its poll reactor open; the twin closes the ones the allocation created, so
  a shard of 1e5 cases does not run out of descriptors. The file descriptor argument of the tape is fixed (200) when that number is free.
* 1 to 6 moves: `accel_t`, `cruise_t`, `decel_t` drawn from 0 to 0.5 s (each phase is exactly 0 with probability 0.1), `cruise_v` 5 to 300,
  `accel` 100 to 20000, start velocity 0 or the previous end velocity. The phases are then limited so a move never goes above `cruise_v`
  while accelerating and never through zero while decelerating (velocities stay physical, step rates stay above one clock tick).
* Cartesian axis x: `axes_r` is a random unit vector (x component at least 0.3, y component zero in a quarter of the moves). The extruder
  kinds use the library's own convention (Klipper's `extruder.py`): `axes_r = (1, can_pressure_advance, 0)` with signed velocities; the
  vendored extruder does not scale its distance by `axes_r.x`, so any other vector makes `trapq_append` produce position jumps and
  `stepcompress` rejects them as an invalid sequence. A reversal is a retraction there and carries no pressure advance.
* `--flips on`: each move after the first reverses direction with probability 0.6 (start velocity 0 after a reversal); `--flips off`: never.
  With pressure advance the smoothed position also steps backwards at the end of an extruding move, so direction changes remain there.
* `step_dist` from `{0.0125, 0.005, 0.0025, 0.01, 0.03125}`, `max_error` ticks from `{4200, 840, 168}`, MCU frequency 168 MHz (W1), stepcompress
  oid 8, `stepcompress_set_invert_sdir(sc, 0)`, `itersolve_set_position` at a random start, extruder with pressure advance
  `extruder_set_pressure_advance(sk, 0, pa 0.01..0.2, smooth_time 0.02..0.04)`.
* The first move starts between 1.5 and 4.0 s, so the leading null move of `trapq.c` (up to 1.0 s long) lies in front of it. Without it the
  extruder smoothing at `kin_extruder.c:103` walks back past the head sentinel and reads heap memory (contract amendment 85). Moves are
  finalized at `flush_time - 0.05` (more than the 0.02 s smoothing window), so the walk-back never reaches the sentinel later either.
* 1 to 4 flushes at random increasing times, then a final flush 0.5 s past the end of the last move. A flush is
  `itersolve_generate_steps`, `trapq_finalize_moves`, `steppersync_flush` as in `toolhead.py`.

## Deliberate copies and the drift check

The tape proxy, the block splitter (`msgproto.py:243-262`) and the hex-float writer in `twin_gen.py` are deliberate copies of P0's
(`tapeproxy.py`, `deframe.py`, `hexfloat`): tracks share no files (contract rule 2). The drift check is `twin_gen.py --self-test`:

* (a) the twin's hex-float writer formats `0.5, -0.0, inf, nan, 6.0` as the five fixed lines of P0.4's `test_hexfloat`;
* (b) a fixed three-case call sequence (one case per kinematics, no random numbers) logged through the twin's proxy equals the committed
  `golden/proxy3.tape.jsonl` byte for byte. The golden changes only by a reviewed edit; regenerate it with
  `kc_noble.sh --name s2-p1-t17g --time 5 --fetch golden:$PWD/host/tools/kc_twin/golden -- 'mkdir -p $KC_WORK/golden && python3 host/tools/kc_twin/twin_gen.py --write-golden $KC_WORK/golden/proxy3.tape.jsonl'`
  and read it against contract 4.1.

The self-test also runs 40 cases of seed 1 twice for every `(kin, flips)` and asserts identical files, the five-key header (with the
SHA-256 of the dictionary bytes between `R"KCD(` and `)KCD"` of `host/test/kc/golden/skr2_dict.h`), only function rows of the 0-48 table and
the `READY` and `CASE` events, 40 `CASE` rows, 40 digest lines, the M record count of every case equal to its `msgs=`, at least 15 of 40
`--flips on` cases with a direction change, and a drain wait of at most 1 s (the largest wait is printed).

`twin_cmp.py --self-test` checks the comparator on a `n/a` against hash digest line (equal) and a `D_pay` difference (FAIL).
