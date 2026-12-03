# Stage 2 kc: as built, plan 1 track P2 (reactor, fibers, clocks, poller, feed; gate G3)

Written by Task P2.8. The binding text is the plan 1 contract (`docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md`) and its last
section "Changes after the plan authors"; this file records what track P2 built where the contract left a choice, the numbers measured at
gate G3, and the places where the code differs from the amended contract or from Klipper's `reactor.py`.

## Frozen interfaces

Plan 2 consumes these; nothing below changes without a contract amendment.

**Headers (`host/include/ph/kc/`, contract 3.3 as amended 15, 16, 18, 46, 48, 74, 75)**
- `clock.h`: `kNow = 0.0` and `kNever = 9999999999999999.0` (exactly `1e16`, a `static_assert`) live here, so `feed.h` needs no `Reactor`
  (amendment 15). `Clock` (`monotonic`, `advance`), `VirtualClock` (`advance_to`: `now = max(now, t)`), `RealClock` (`advance` is a no-op).
- `poller.h`: `Poller` (`add modify remove wait wake`), `kAsyncFd = -2`, `VirtualPoller(clock, feed, feed_fd)` with
  `set_feed_rounding_ms(bool)` (default false: the clock lands exactly on the arrival; true: `now + ceil((a - now) * 1000.) / 1000.0`) and the
  registration filter (the feed fd is reported only while it is registered with `in`; the clock still jumps to the arrival; amendment 48),
  `RealPoller`. Both hide their members behind `struct Impl; std::unique_ptr<Impl>` (guard 5.11-8).
- `feed.h`: `Feed`, `FeedChunk`; `fiber.h`: `Fiber` with the two `create` overloads, `create(Entry)` and `create(Entry, Options)`
  (amendment 74), `switch_to(` allowed in this header (amendment 18), `FiberKilled`; `reactor.h`: `Value`, `Timer`, `Completion`, `Mutex`
  (with `Guard`), `Reactor`, `FiberCapExceeded` (default constructor, message `fiber cap exceeded`; amendment 74).
- No header of the track contains a blocking-primitive name or a wall-clock name; the comments are reworded, not copied (amendment 75).

**Extra files and targets (not in the contract's first tree)**
- Test helpers `host/test/kc/p2/p2util.h` (the `Rig`: a `VirtualClock`, a `LogPoller` that records every `wait` timeout, a `Reactor`;
  `stop_at(t)`, `ev(name)`; `hex(double)`, the `V` alias) and `host/test/kc/p2/test_reactor_io.cpp`.
- `host/test/kc/reactor/trace_main.cpp` (the `kc_trace_run` main), `trace_runner.{h,cpp}` (the trace interpreter), `script_poller.{h,cpp}`
  (the poller that replays the trace's injections); STATIC target `kc_p2_trace` links them, linked into `kc_p2_tests` and `kc_trace_run`
  (amendments 16 and 58). Fragment `host/cmake/kc/p2.cmake`; library `ph_kc_rt` (`host/src/kc/rt/*.cpp`).
- `host/tools/kc_g3/test_g3.py` (the harness's own tests, run inside noble) and `g3_trace.py --reactor-class <dir>:<module>:<Class>`
  (amendment 17, details below). `host/tools/kc_gate/g3.sh` is the gate script.
- `golden/reactor/gen_traces.tar.gz` plus `gen.sha256` (`<sha256>  g<seed>.out`, seed order) instead of 2000 shipped `.out` files
  (amendment 17); `golden/` is gitignored and written by G3 stage 3.

**`kc_trace_run <trace> [--out <file>] [--fiber-cap N]`**: exit 0; 2 usage (also an unreadable trace or output file); 4 malformed trace.

**`run_all.sh` modes (`host/tools/kc_g3/run_all.sh`)**
- `py <outdir> <nseeds>` (inside noble): the 20 traces with `--fakepipe 1`, each rerun and compared, the t11 real-pipe comparison, seeds
  `1..nseeds` (each under `timeout 20`, rerun and compared); writes the 20 `.out` files, `gen_traces.tar.gz`, `gen.sha256`; last line
  `g3 python <T> traces, <N> seeds, <F> failures, <E> events`; exit 1 exactly when `F > 0`.
- `cpp <exe> <tracesdir> <goldendir>` (POSIX sh, no Python): runs `<exe>` on the 20 traces (`<name>.cpp.out` compared byte for byte with
  `<name>.out`), unpacks `gen_traces.tar.gz`, compares the sha256 of every generated output with `gen.sha256`; last line
  `g3 cpp 20 traces equal, <N> generated equal, 0 differences`; on a difference `g3 cpp DIFFERENT: <up to 10 names>` and exit 1.

**`g3_trace.py --reactor-class <dir>:<module>:<Class>`**: the harness reactor subclasses that class (module found in `<dir>`, appended to
`sys.path` after the Klipper directory, constructed with `gc_checking=False`) instead of `reactor.PollReactor`; the clock is the reactor's own
`now` attribute (`vt.now` reads and writes `R.now`, set to the trace's `clock` right after construction). `FakePoll` stays, so the stage
exercises the reactor core of `VirtualReactor`, not `VPoll`. A class "defines" `_sys_pause` or `_setup_async_callbacks` when
`getattr(cls, name) is not getattr(reactor.SelectReactor, name)` (a plain `hasattr` is always true: every `PollReactor` subclass inherits both
names); a class that defines one keeps it, and `--fakepipe` applies only when the class does not define `_setup_async_callbacks`. The harness
assigns `tr`, `injections`, `maxpoll`, `pending_fd` and `_poll` after construction, and the `chelper` stub (`get_ffi()[1].get_monotonic`) is
installed before the module import. Without the option the output is byte-identical to P2.1's. Pinned by `test_reactor_class_stub`.

## Measured numbers

Gate G3 on `s2-p2` at `bce3aed`, verdict `GATE G3: PASS (partial: crosscheck needs host/tools/kc_ref/vtime.py from P0)`, stages 1-5, 7, 8 `[ok]`.

- Python event count `E = 686778` for the 2000-seed run, and `sha256(gen.sha256) =
  3ef5ea3b5fd962ea25b6a101fd4c958b94e893395ea6d66220bfc381c37a22c4`, both recorded at P2.1 Step 5 (commit `f0c335f`, "kc: P2 G3 kit, traces and
  Python harness", from the unmodified kit scripts) and embedded in `g3.sh`; G3 stage 3 reproduces both, so a later edit of `g3_trace.py` or
  `g3_gen.py` that changes the 2000 outputs consistently cannot pass stage 4 as `equal`.
- `fiber_switch_pair_us` (one pair of baton switches, thread backend): jogewindows (musl, x86-64) 22.60, jogelab-vm (glibc, x86-64) 11.01,
  macstudio (aarch64) 27.59.
- Unit tests of `kc_p2_tests`: 61 passed, 0 failed, 0 skipped on each of the three nodes, also in the ASan+UBSan build on jogewindows and
  macstudio.
- 2000-seed wall times: Python (noble, jogewindows, `run_all.sh py`, 20 traces plus 2000 seeds each run twice) 159 s; C++ (`run_all.sh cpp`,
  20 traces plus 2000 generated, includes the tar unpack) 8 s on jogewindows, 6 s on jogelab-vm, 9 s on macstudio.
- TSan (`kc_p2_tests`, jogelab-vm): pass, no `ThreadSanitizer` report (informational). ASan+UBSan: no report on jogewindows or macstudio.
- Negative checks: `KC_GATE_TEST=1 GATE_BREAK=1 ... --only 4` flips one hex digit of a copy of `t05_pause_from_timer_handoff.out` and every node
  prints `[FAIL: differ`; the same switches without `--only` end `GATE G3: FAIL (cpp)`; without `KC_GATE_TEST=1` the knob is ignored.
- Stage 6 (`crosscheck`, P0's `vtime.VirtualReactor` through `--reactor-class`) did not run: P0's `vtime.py` is not on this branch. It runs on
  the merged tree (`bash host/tools/kc_gate.sh G3 --track m`) and must print `crosscheck 20 traces equal [ok]` with no `partial`.

## Deviations from the contract

- `Reactor::pause` before `run()` under `RealClock` does not wait (`RealClock::advance` is a no-op; UNVERIFIED use).
- `register_async_callback` and `async_complete` before the first `run()` throw `std::logic_error` and queue nothing (Python queues the entry
  and raises `TypeError` at the pipe write).
- An event for an fd that is no longer registered is skipped (Python raises `KeyError` at `self._fds[fd]`, F4 2.3: UNSPECIFIED).
- The `kAsyncFd` drain callback is registered on the first `run()` only (and again after `finalize`).
- `Fiber` keeps its state in a namespace-level `struct FiberImpl` (`std::unique_ptr<FiberImpl>`), not a nested `Fiber::Impl`: a private nested
  type cannot be named by the file-local baton and thread-entry helpers of `fiber_thread.cpp` (P2.3). No public member differs.
- `reactor.h` declares the private members that P2.6 needs (`fds_`, `async_queue_`, `async_mutex_`, `async_ready_`) so that P2.6 touched only
  `reactor.cpp` (pre-flight ruling P2-05).
- `finalize()` also drops the pause timers of the fibers it kills, and `unregister_fd` throws `std::logic_error` for a stale handle of a re-registered
  fd instead of removing the new registration (commit `46d9f42`),
  so a `Reactor` may `run()` again after `finalize()`; Python's `finalize` leaves those timers behind (a dead greenlet resumes harmlessly there).
- The `VirtualPoller` reports `kAsyncFd` before the feed fd when both are pending, and in rounding mode the landing time is not capped at the
  end of the wait (literal VTB 3); both were contract-silent readings of P2.4, to be compared against `vtime.py` in G3 stage 6.
- The trace interpreter rejects inputs that Python's harness accepts or crashes on (an unknown `inject` kind, float tokens with `_` or hex, an
  integer beyond int64) and keeps every labelled timer alive so `ORDER` never reuses an address (Python's `id()` reuse could mislabel a pause
  timer; no trace hits it).
