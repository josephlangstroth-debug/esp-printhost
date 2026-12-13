# Stage 2 kc: as built, plan 3 mva track (P4)

Written by Task MA.14 on branch `s4-mva` (tasks MA.1 to MA.13 reviewed and committed). Every number below was printed by a cluster job named beside it, or is copied from the task reports of MA.1 to MA.13 with text filters only. The laptop ran git, text filters and `kc_check_paths.sh`; every compile and test ran on the jogelab cluster. Contract means `docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 152 ("Changes N" is an entry of its last section).

The branch holds three merges besides its own commits: the HO-0 hand-off `cbbc7aa` (the fork point), the HO-A hand-off `2cf2598` (`stage2-core` `fc32b09`: every A-set and gate A) and the exchange X3 `ff7f979` (`kc: exchange s4-mvk into s4-mva`: mvk's reviewed track through MK.9, the kinematics and stepper runtime that MA.13 needs). MA.1 to MA.5 are the A-set of this track (merged into `stage2-core` at its marker `79da9b2`); MA.6 to MA.14 are its second part, the second of the three motion-core merges (mvk, mva, mve) before HO-M.

## Merge readiness (contract 2.1 last paragraph, 8.4)

The verdicts below were taken on the clean committed tree `968cc9d1a7f538c2a0267aab8dec00f3e2dbc454` (the MA.13 commit). This note was the only later commit of MA.14, and it is docs only; the fix commits of the last section came later. The test counts give the HEAD values first and the `968cc9d` values as history.

| Check | Command (shorthands of the track context) | Result |
|---|---|---|
| Guard | `bash host/tools/kc_check_paths.sh` | `kc_check_paths: ok (10 checks, 1 stubs)`; no rule-6 word; no new `dynamic_cast` (the RTTI literal of `kc_check_paths.sh` stays 10, the value X3 brought) |
| The group | `UT 14 p4mva_` (job 10405, `jogewindows`; at HEAD job 10981, `s2-p4-mva-fw-1`, the tree of `0fdf0b6`) | at HEAD `62 passed, 0 failed, 0 skipped`; on `968cc9d` `59 passed, 0 failed, 0 skipped`; MA.10's test `p4mva_tmove_manual_move_replaces_given_axes_and_sends_event` (committed red under Changes 151) is green since HO-A |
| The listed names | `JW JT --name s2-p4-mva-list --target kc_p4_tests --run './kc_p4_tests --list \| grep -c ^p4mva_'` (job 10406; at HEAD job 11061, `s2-p4-mva-rw-1`) | at HEAD `62` (MA.1-MA.5: 1 + 3 + 4 + 2 + 3 + 2 = 15; MA.6-MA.13: 5 + 6 + 6 + 7 + 5 + 3 + 7 + 5 = 44; the final-review fix `0fdf0b6`: 1 + 1 + 1 = 3); on `968cc9d` `59` (15 + 44) |
| The whole executables | `JW JT --name s2-p4-mva-all --target kc_p4_tests --target kc_p3_tests --run './kc_p4_tests; ./kc_p3_tests'` (job 10407) | `kc_p4_tests` at HEAD `538 passed, 0 failed, 0 skipped` (job 10981; 62 `p4mva_` and the other tracks' tests of the merged plan 3; `--list` prints 538 names, job 11061); on `968cc9d` `300 passed, 0 failed, 0 skipped` (59 `p4mva_`, the two `p4t0_` names, the other A-sets HO-A brought and mvk's 25 that X3 brought); `kc_p3_tests` `337 passed, 0 failed, 0 skipped` (the plan 2 floor of `kc-as-built-p4-base.md`); no compiler warning in the build |
| Sanitizers | `JW JT --name s2-p4-mva-san` (job 10410, `-DKC_SANITIZE=ON`) | `asan-init kc_p4_tests 1`; `./kc_p4_tests p4mva_` last line `59 passed, 0 failed, 0 skipped` (the 59 tests of `968cc9d`; the 62 of HEAD were not re-run under the sanitizers); no `AddressSanitizer` or `runtime error:` line. The queued `Move` objects (owned by the queue through `MoveDelete`, released by `LookAheadQueue::flush`'s erase, by `reset` and by the drip signal path) leak and double-free nothing under ASan and UBSan |
| Plan 2 pins (3.8) | `command grep -n "plan 3\|NotPortedError" host/test/kc/p3/test_motion_toolhead.cpp` | lines 37 (the helper), 151 (a comment holding `plan 3`, left as it is) and 152 (the dual-carriage pin, `CartKinematics.__init__: plan 5`, mvk's renumbering) only |
| Shells (7.1) | `command grep -n "throw NotPortedError\|motion_shell_" host/src/kc/motion/toolhead.cpp host/src/kc/motion/move.cpp host/src/kc/motion/lookahead.cpp` | four lines: `toolhead.cpp:164` `motion_shell_event(lbl::ToolHeadHandleShutdown, 4)` (plan 4) and the three `throw NotPortedError("...: pause", 5)` at `toolhead.cpp:302, 479, 549` (plan 5) |
| Plan 2 motion group | `UP 14 motion_` (job 10409, name `s2-p4-mva-ut`) | `82 passed, 0 failed, 0 skipped` |
| Config-phase regression | `KG G4 --only 4,5,6,11` | `g4 pi: 74 private homes built [ok]`, 74 `g4 run <id>: ... [ok]` lines (`m01`: `objects=45 settings=98 events=202 k=1 startable=true`; `c00`: `objects=278 settings=904 events=1100 k=1 startable=true`), `g4 compare: 74 of 74 scenarios equal [ok]`, the old floors exact (`old compile-commands: 325 kc commands`), no `[FAIL`; last line `gate: stages 4,5,6,11 done (partial run, no verdict)`. The constructor of `ToolHeadImpl` changed twice (MA.4: the flush-handler timer callable; MA.12: the four command lambdas, shutdown renumbered to plan 4); labels, order and help texts are unchanged, so the config phase stays byte-identical |
| Branch gate | `KG G5 --branch` | gate A's `g5.sh` (HO-A brought it): `inputs`, `build`, `pi`, `paths`, `old` end `[ok]`; stage 3 prints `g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]` and `g5 unit p4mva: 59 passed, 0 failed, 0 skipped [ok]` (the 59 tests of `968cc9d`; 62 at HEAD, not re-gated), the other groups a partial note; `ckpt` runs in full (HO-A is in the history): `g5 ckpt: m21 ran, end=eof_restart, t=126 rows [ok]` and `g5 ckpt: m21 tape and M classes equal [ok]`; `run`, `compare`, `fuzz`, `sanitizers` print `g5 <stage> partial (needs the gate track) [ok]`; no `[FAIL`; last line `GATE G5: PASS (partial: g5 unit needs p4run p4wrt p4mvk p4mve p4gcm p4mod p4mcu p4sta, run, compare, fuzz, sanitizers)` |

Stages 1 to 5 of `KG G5 --branch` (on `968cc9d`, 59 `p4mva_` tests):

```
g5 inputs: 74 scenarios [ok]
g5 inputs: refs.sha256 holds 74 scenario keys [ok]
g5 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g5 inputs: 74 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]
g5 inputs: fuzz moves: 1000 seeds, generator deterministic [ok]
g5 inputs: fuzz moves: 0 dropped seeds match the pin [ok]
g5 build musl: kc_p4_tests [ok]
g5 build glibc: kc_run [ok]
g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]
g5 unit p4mva: 59 passed, 0 failed, 0 skipped [ok]
partial note: g5 unit needs p4run p4wrt p4mvk p4mve p4gcm p4mod p4mcu p4sta (cross-track stage not run on a branch) [ok]
g5 pi: 41 private homes built [ok]
g5 ckpt: m21 ran, end=eof_restart, t=126 rows [ok]
g5 ckpt: m21 tape and M classes equal [ok]
```

The `paths` and `old` lines:

```
paths kc_check_paths: ok (10 checks, 1 stubs) [ok]
paths clean tree [ok]
paths head 968cc9d1a7f538c2a0267aab8dec00f3e2dbc454 [ok]
paths numerics_lint [ok]
old ctest 100% tests passed [ok]
old ctest skipped 0 [ok]
old ctest total 9 [ok]
old ph_tests passed 35839 >= 35839, failed 0 [ok]
old gcode_rt_tests passed 8750 >= 8750, failed 0 [ok]
old ratos_diff match 936 >= 936, mismatch 0 [ok]
old gcode_rt_diff match 106 >= 106, mismatch 0 [ok]
old cfg_tests passed 34169 >= 34169, failed 0 [ok]
old nm ph::kc none [ok]
old compile-commands: 325 kc commands [ok]
```

Stages 6 to 9 print `partial (needs the gate track)` instead of the brief's `needs HO-B`: the branch holds gate A's `g5.sh`, which fills `inputs`, `build`, `unit`, `pi`, `ckpt`, `paths` and `old` only (contract 2.1, gate row); the four other stage bodies are gate B's and still the T0.12 stubs until gate B is merged into `stage2-core`. Either text is partial and the verdict line is the same `GATE G5: PASS (partial: ...)`. The compile-commands count is 325 (mvk's branch printed 320 at MK.9; the count follows the test files each branch holds and is not a floor).

What this branch cannot show (8.4): stages `run`, `compare`, `fuzz` and the `kc_run` part of `sanitizers` need HO-B. The first end-to-end evidence for the whole chain is G5 on the merged tree (`m01`, `m05`, `m12`, `m19`, `m20`, `m23`); a divergence found there is fixed on this branch before HO-M.

## Tests

62 `p4mva_` tests in ten files at HEAD (59 on `968cc9d`, and the three of the final-review fix `0fdf0b6`); `command grep -h "KC_TEST(p4mva_" host/test/kc/p4/test_mva_*.cpp | wc -l` prints 62; every name holds `p4mva_` once, at position 0; no test file defines a helper of its own (all come from `mva_testenv.h`, in its anonymous namespace):

- `test_mva_env.cpp` 1 (MA.1): `env_fixture_and_accessors`.
- `test_mva_small.cpp` 3 (MA.2): `note_mcu_movequeue_activity`, `check_busy`, the three getters.
- `test_mva_flush.cpp` 9: `adv_` 4 and `prime_` 2 (MA.3: `_advance_move_time`, `_check_pause`, `_priming_handler`, `dwell`, `wait_moves`), `fhandler_` 3 (MA.4: `_flush_handler`).
- `test_mva_status.cpp` 2 (MA.5): `status_with`.
- `test_mva_move.cpp` 12: `mv_` 5 (MA.6: constructor, `limit_speed`, `limit_next_junction_speed`, `move_error`, release), 6 (MA.7: `calc_junction`, `set_junction`) and 1 (`0fdf0b6`: `move_error` of a NaN).
- `test_mva_queue.cpp` 13: `queue_` 6 (MA.8: `add_move`, `reset`, `plan`) and `proc_` 7 (MA.9: `_process_moves`, `flush`, `limit_next_junction_speed`, `register_lookahead_callback`, the main state of `_flush_handler`).
- `test_mva_tmove.cpp` 5 (MA.10): `move`, `manual_move`.
- `test_mva_drip.cpp` 3 (MA.11): `drip_move`, `_update_drip_move_time`.
- `test_mva_cmd.cpp` 8: 7 (MA.12: `G4`, `M400`, `SET_VELOCITY_LIMIT`, `M204`) and 1 (`0fdf0b6`: the `SET_VELOCITY_LIMIT` report of `-nan`).
- `test_mva_integ.cpp` 6: 5 (MA.13: the m01 sequence (all eight X `itersolve_generate_steps` times of `TAPE/m01` bit for bit, `print_time` 1.986667), `set_position`, the lazy flush of kinematic moves, `m20`'s out-of-range text, the kinematic check before the extruder check) and 1 (`0fdf0b6`: the NaN texts of `Must home axis first` and `Move out of range` through `ToolHead.move`).

## Public additions to `host/src/kc/motion/toolhead_impl.h`

Contract 4.17 as amended by Changes 27 and 28 (all mva's file):

```cpp
// LookAheadQueue
std::size_t plan(bool lazy);                         // :131-173 (MA.8, Changes 27): resets junction_flush, the backward pass and its set_junction calls; returns
                                                     // the number of moves a flush processes (0 when `update_flush_count or not flush_count`)
// ToolHeadImpl, public
StatusVal status_with(StatusVal kin_status, double eventtime) const;   // :571-582 (MA.5): the nine toolhead keys set on the kinematics' dict, Python's update order
double need_check_pause() const;   double check_stall_time() const;   int print_stall() const;   double last_flush_time() const;
double min_restart_time() const;   double need_flush_time() const;    double step_gen_time() const;   bool do_kick_flush_timer() const;
const TimerPtr& flush_timer() const;   const TimerPtr& priming_timer() const;   // the ten const accessors of MA.1 (the flush chain's state)
// ToolHeadImpl, private
friend class LookAheadQueue;                         // MA.9: LookAheadQueue::flush calls process_moves
TimerPtr priming_timer_;                             // MA.1; null until the first priming, registered by check_pause, unregistered and nulled by the handler
std::shared_ptr<Completion> drip_completion_;        // MA.11: set by drip_move, read by update_drip_move_time
```

`get_status(eventtime)` is `status_with(kin_->get_status(eventtime), eventtime)`. `MoveDelete::operator()` is `delete move` (MA.6). No other declaration of 4.17 changed: `process_moves` keeps `const std::vector<Move*>&`, the four commands are constructor lambdas over private code (Changes 140), and `LookAheadQueue::flush` moved from `toolhead.cpp` to `lookahead.cpp` (MA.9; 4.17 names the function, not its file).

`host/test/kc/p4/mva_testenv.h` (MA.1, extended by MA.12): a copy of plan 2's `motion_testenv.h` over `p4_testenv.h`, every name prefixed `Mv`/`mv_`/`kMv`: the config constants `kMvMcu`, `kMvPrinter`, `kMvStepperX/Y/Z`, `kMvProbe`, `kMvExtruder` and `kMvCfg` (mcu, `[idle_timeout]`, probe, printer, three steppers); the fakes `MvFakeWebHooks`, `MvFakeMacro`, `MvFakeHeater(s)`, `MvFakeDummyModule`, `MvFakeErrorMcu`; `MvFixture` with `th()`; `mv_what_of`, `mv_member_text`, `mv_evs` (rows, and `(f, n0)`), `mv_delta`, `mv_count`; the motion doubles `MvMoveRec`, `MvExtruder` (records `move` calls, counts `check_move`, throws `throw_text`), `mv_spy` (the X generate-steps times); `MvRig` (fixture, toolhead and an installed `MvExtruder`); `mv_move`, `mv_add_x`, `mv_add_e`; and `mv_cmd` (MA.12: parse a line, run its registered handler, collect the responses; `no handler: <cmd>` instead of a null dereference).

## Retired, renumbered and new shells (contract 7.1, Changes 31)

- Retired, 9 sites (the plan 2 shells of `toolhead.cpp` at the fork `cbbc7aa`): `Move.release` (31, MA.6), `LookAheadQueue.flush` (45, MA.9), the `_flush_handler` timer (77, MA.4), `G4` (97), `M400` (98), `SET_VELOCITY_LIMIT` (99), `M204` (101, the four MA.12), `register_lookahead_callback` with a queue (188, MA.9), `ToolHead.move` (198, MA.10). Also replaced: every T0.7 stub of this track, 27 of them (18 in `toolhead.cpp`, 6 in `move.cpp`, 3 in `lookahead.cpp`), and MA.4's temporary placeholder `ToolHead._flush_handler: main state` (MA.9; Changes 128: never a plan 2 shell and never in a count).
- Renumbered, 1 site: the `klippy:shutdown` handler `ToolHead._handle_shutdown` (102 at the fork, now `toolhead.cpp:164`), plan 3 to plan 4 (MA.12, Q2).
- New, 3 plan 5 sites, the `can_pause_`-true branches (Changes 31): `ToolHead.wait_moves: pause` (`toolhead.cpp:302`, MA.3), `ToolHead._check_pause: pause` (`:479`, MA.3), `ToolHead._update_drip_move_time: pause` (`:549`, MA.11). `can_pause_` is `!is_fileoutput()` (`:84`) and every kc run is file output, so no test reaches them and none has one.
- Plan 2 tests edited (3.8, Changes 30, each in the commit of its code): `test_motion_toolhead.cpp` lines 194-195 (MA.10: the comment and the `ToolHead.move` pin, now `std::string()`, a zero move is a no-op) and line 200 (MA.12: the `cmd_G4` pin, now `std::string()`); line 199 untouched; line 152 is mvk's. `kc_p3_tests` stays 337 and its `motion_` group 82.

## What the unit tests cannot pin, and G5 must

- The one-ulp remark of `_calc_print_time` (F1 5.4): `min_print_time > print_time` compares doubles built as `(a - d) + d` (after a move `min_restart_time` is `print_time - kin_flush_delay`, then `kin_time` adds `kin_flush_delay` back), so a second `toolhead:sync_print_time` fires or not by one ulp. The port evaluates the same IEEE expression in the same order (`pynum::py_max`, `-ffp-contract=off`), which is all a port can do; therefore no unit test asserts the absence of that event after a second `get_last_move_time`, and a test asserts bits (`KC_CHECK_BITS_EQ`) only where a tape value exists (MA.13's eight m01 times); every other time is checked within 1e-9. Whether the event fires exactly where Klipper's does (m01's reference holds one, the first move's) is the E row and S compare of G5 on the merged tree.
- The consumers of the `toolhead:sync_print_time` event and of `check_busy`: both are `idle_timeout`'s (mod's file). Its `toolhead:sync_print_time` handler takes the event's third argument (the toolhead's `print_time`) for `idle_timeout:printing` (contract 4.10's swapped parameters), and its timeout timer reads `check_busy`'s `(print_time, est_print_time, lookahead_empty)` in `check_idle_timeout` and `timeout_handler` (`idle_timeout.cpp:61, 79`) to choose its next wake time. The mva tests pin the one event row of a first priming (MA.3's `p4mva_adv_check_pause_enters_priming`; the row shows the name, not the three values) and the triple of `check_busy` on an empty queue (MA.2); what the handler does with them is mod's tests' business, and G5 sees it only indirectly: its S projection (`toolhead,gcode_move,extruder`) leaves `idle_timeout` out and E is not compared before G10 (D32), so a wrong reading shows in G5 only if it moves a timer far enough to change the M, T or projected S channels, or reaches one of `idle_timeout`'s shells and ends the run loudly.
- The kinematic call order on the merged state (MA.13 test 5): `ToolHead::move` calls `kin_->check_move` before `extruder_->check_move` (toolhead.py:476-479), pinned with `MvExtruder`; with mve's real `PrinterExtruder::check_move` (its own error texts) the order is first observed by the G5 scenarios whose moves both checks refuse.
- Branches no unit test reaches: the delayed-move arm of `plan` (a move that cannot reach its smoothed speed), the Drip branch of `process_moves` with kinematic moves (hom's homing moves at HO-C), `trapq_.set_position` with a non-origin position (MA.13 sets only the origin), the `print_stall` increment and the `invoke_shutdown` paths of the two timer handlers. Each is a literal port; the tape and S compares of G5 (and G6 for drip) are their evidence.

## Deviations

- `mva_testenv.h` copies plan 2's `MotionFixture` as `MvFixture` instead of including plan 2's `motion_testenv.h` (contract Changes 29, 111: the mandated duplication). The copy differs from plan 2's only by the renames, the added `MvFixture::th()`, and the four plan 2 helpers it leaves out (`acc`, `acc_flat`, `sent_index`, `has_row`); the fixture body is otherwise identical (checked with `diff` after the renames).
- MA.10's `p4mva_tmove_manual_move_replaces_given_axes_and_sends_event` was committed red on gcm's stub text `GCodeMove.reset_last_position: plan 3` (Changes 151) and is green since HO-A, unchanged.
- MA.13's two accepted corrections: `KC_CHECK_EQ(std::string(mv_evs(f, n0).back()), ...)` (no binding of an element of a temporary) and binding only the rig members a test uses (`-Werror=unused-variable`); no expected value changed. Tests from MA.7 on bind only the `MvRig` members they use, for the same reason.
- Small additions beyond the briefs, behaviour-neutral: `priming_handler` keeps a local copy of the `TimerPtr` while it nulls the member (MA.3); `process_moves` calls the timing callbacks by index through a copy (MA.9: a callback may append); `mv_cmd`'s `no handler` guard (MA.12); `move_error` sizes its text with `snprintf(nullptr, 0, ...)` (MA.6).
- `drip_move` catches only `ph::kc::CommandError` around `move()` (MA.11): no unit that `move()` reaches throws `ph::gc::CommandError`; a later unit that did would skip the flush-timer restore (review note, not a defect today).
- Stale comments, left because no brief of this track listed the lines: `toolhead_impl.h` lines 2-4 (the file header still calls `move`, `_flush_handler` and the four command bodies shells) and line 6 (the T0.7 stub wording), and the section comment above `dwell` in `toolhead.cpp` ("NotPortedError stubs of T0.7"). Comments only; no behaviour depends on them.

## Cluster jobs of MA.14

`s2-p4-mva-ut` (jobs 10405 `p4mva_` and 10409 `UP motion_`), `s2-p4-mva-list` (10406), `s2-p4-mva-all` (10407), `s2-p4-mva-san` (10410), all on `jogewindows` 8/9000; the gate jobs of `KG G4 --only 4,5,6,11`, `KG G5 --branch` and `KG G5 --branch --only 10` (prefix `s2-p4-mva-`).

## Final-review fixes (2026-12-11)

The fix commits on `s4-mva` after `a7a1ab4` (`kc: sync stage2-core into s4-mva`), one line each:

- `0fdf0b6` (final-review wave): `Move::move_error` (`move.cpp`, K/toolhead.py:61-64) formats a copy of `end_pos` whose NaNs have their sign bit cleared, because Python's `%.3f` prints every NaN as `nan` where glibc and musl print a sign-bit NaN as `-nan` (a user's `G1 X-nan` before homing, or x86's default NaN); `end_pos` keeps its bits and no other value prints differently (tests `p4mva_mv_move_error_nan_prints_nan` and `p4mva_integ_nan_position_error_prints_nan`, RED then GREEN in job `s2-p4-mva-fw-1`, Slurm 10981; `p4mva_cmd_set_velocity_limit_nan_report_prints_nan` pins the `SET_VELOCITY_LIMIT` report of `-nan`, already correct).
- The residual wave has no fix commit: its one commit, docs only, sets this note's test counts to the HEAD values (62 `p4mva_`: move 12, integ 6, cmd 8; `kc_p4_tests` 538) and adds this section, because the note still pinned the 59 tests of `968cc9d` (`--list` job `s2-p4-mva-rw-1`, Slurm 11061).
