# Stage 2 roadmap: the Klipper-shaped core (ph_kc)

Spec: `docs/superpowers/specs/2026-12-02-stage2-klippy-core-design.md`, approved by Joseph on 2026-12-02. This file lists the plans that build it, in order. Every plan follows the spec's phases (section 5.10) and ends in the spec's gates (section 5.8.4). Gates are cumulative: a plan's gate script also runs every earlier gate and the old suites (`ph_tests`, `ph_tests_fixed`, `cfg_tests`, `gcode_rt_tests`, `ratos_diff`, `gcode_rt_diff`).

The spec's phases are not written into one plan. The later phases build on interfaces the first ones create, and the first ones may teach us things the later plans must use: the tape format, the virtual-time validation, the measured costs. Each plan is written once the plan before it has frozen its interfaces, against the as-built code, not against guesses.

| Plan | Phases | Gates | Starts when | Status |
|---|---|---|---|---|
| 1. Foundations | P0 reference harness and comparator; P1 numerics, vendored chelper, PyVlq, tape replay; P2 Reactor and fibers; P10 steps 1-2 (cluster op counter, QEMU digest) | G0, G1, G2, G3; cluster half of G-chip | now (T0, then four parallel tracks) | built 2026-12-03: G0-G3 PASS, GCH PASS |
| 2. Config phase | Task 0, verification-stack upkeep from the plan 1 final review (I1 the run1 probe and the `fo` re-key, I3 standing runs for the T0 safety nets, I4 job names that change with the tracked file list, I5 the inert per-1000-steps knob, I7 `VirtualPoller` and `Feed` made identical to P0's and a permanent differential, and the F12 code: one corpus and gate table; the list is in the open items of `docs/dev/kc-as-built.md`); then P3: `Printer`, `ModuleRegistry`, `EventBus`, `McuModel` family, every oid-allocating constructor, `configfile`, stubs with schema replay, `RecordingSink`, `kc_run`; the owner thermistor pairs of `query_analog_in` (moved here from P1: they need the owner's sensor parameters, so they are checked as C-class contents) | G4 | plan 1 merged | after plan 1 |
| 3. Motion | P4 toolhead, kinematics, extruder, stepper generation, force_move, stepper_enable, idle_timeout (every trapq gets the zero guard move of contract amendment 85: upstream kin_extruder/kin_shaper walk past the head sentinel when the first move starts within 1.0 + hst); P5 homing, trsync and endstops, probe; P6 bed mesh, skew, exclude_object and named_offsets transforms | G5, G6, G7 | plan 2 merged | after plan 2 |
| 4. Thermal, TMC, RatOS, integration | P7 heaters, fans, TMC and the oracles of 5.8.6; P8 RatOS ports, status providers, command takeovers, GcodeIo, `run_blocking`, virtual_sdcard, pause_resume; P9 whole runs, W-gap, invariance sweep, fuzz at scale, aarch64, sanitizers, guards; the Python 3.11/3.13 interpreter matrix of SPEC 5.2 (moved here from P0: it is not a gate criterion and needs downloads) | G8 to G12 | P7 may start after plan 2; P8 and P9 after plan 3 | after plan 2/3 |
| 5. Before stage 4 | P11 live twins and `SimBoard`; P10 steps 3-4 on the chip (two flashes, each only with Joseph's go-ahead) and the 16 MB tier; the spec 5.4.4 record of the corpus run through the repo's 32-bit `MsgProto::encode` (which classes differ in bytes, expected for the stage 4 encoder switch) | live gate; G-chip | after plan 4 (P10 flashes whenever Joseph says yes) | later |

Stage 2 is done when G0 to G12 are green on `stage2-core` and `stage2-core` is merged into `ratos-on-esp` locally (spec section 11, call 3). Plan 5 is tracked separately and must pass before stage 4 starts.

## How each plan is executed

- Each task is implemented in its own worktree off `stage2-core` (or the track branch the plan names), then reviewed by a fresh reviewer, then fixed. Tasks with no shared files run in parallel.
- Every compile, test, reference run and batch job runs on the jogelab cluster, spread over every capable node (Joseph's standing instruction). C++: `host/tools/jogelab-test.sh`. Python: `/home/joseph/klipper-esp32-full/tools/jogelab-py.sh`. Batches: `/home/joseph/klipper-esp32-full/tools/jogelab-shard.sh`. aarch64: `JOGELAB_NODE=macstudio`. The laptop only edits, drives jobs and runs git.
- Commits stay local; nothing is pushed. RatOS config and macro text, and anything generated from it, is never committed (manifests only).
- What was actually built goes into `docs/dev/kc-as-built.md`, which the next plan is written against.
