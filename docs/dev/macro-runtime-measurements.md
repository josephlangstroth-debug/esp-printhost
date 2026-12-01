# Macro runtime, phase 1: measurements the design asked for

Taken 2026-11-26 with `kj_measure` (`host/tools/kj_measure.cpp`, counting allocator `host/tools/alloc_count.cpp`),
built on the Task 13 tree (36e6f21) plus the Task 14 commit that adds the tool. Compiler g++ 15.2.0 (Alpine), `-O2`.
x86-64, musl, -O2 on jogewindows; the ESP32-S3 is not measured.

Inputs: the golden RatOS cases (`host/test/ratos/golden/`, gitignored, produced by
`python3 host/tools/ratos_oracle/make_golden.py`). Counts are computed from that set: `macros.json` holds 193
templates (the key count of the file; 188 `gcode_macro` and 5 whose name starts with `delayed_gcode `) and
`cases.jsonl` holds 936 cases. Only aggregates and macro NAMES are recorded here; per-template and per-case rows
are never written to a file. Reproduce with

    host/tools/jogelab-test.sh --name NAME --target kj_measure --run './kj_measure $HOSTSRC/test/ratos/golden parse-size; ./kj_measure $HOSTSRC/test/ratos/golden render-time; ./kj_measure $HOSTSRC/test/ratos/golden limits; ./kj_measure $HOSTSRC/test/ratos/golden stack'

(the `stack` mode forks about 120 children and takes about a minute).

## 1. AST size (`parse-size`)

Heap bytes retained by each compiled `KjTemplate` (requested sizes seen by the counting `operator new`, the 16-byte
header and malloc's own overhead not counted; the source string and the template name are subtracted).

| metric | value |
|---|---|
| templates compiled | 193 |
| total retained AST bytes | 3,320,178 (3.17 MiB) |
| total template source bytes | 182,975 |
| retained bytes per source byte | 18.1 |
| median retained bytes per template | 5,438 |
| p95 retained bytes per template | 59,609 |
| max retained bytes per template | 337,374 (START_PRINT) |
| max transient peak above baseline while compiling one template | 607,904 (START_PRINT) |
| peak live bytes above baseline while loading all 193 with ASTs kept | 3,527,011 |

Decision: the total is 3.32 MB, at most 4 MB, so the rule is: parse at load and keep every AST. The byte-budgeted
LRU cache of design section 8 stays optional. Caveats for the firmware phase, none of which this PC run can
settle: the number is for 64-bit pointers (the ESP32-S3 has 32-bit pointers, which should make it smaller, not
measured), it does not include the printer context, and the compile of START_PRINT alone briefly needs about
0.6 MB above the steady state, so the load step needs that much free PSRAM.

## 2. Render time (`render-time`)

START_PRINT, case `START_PRINT|ready|hand:slicer-full`, 200 runs after 5 warm-ups. The time covers building the
globals for every run (variables, params, rawparams, the action natives) and the render; compile is excluded and
the already converted printer object is shared.

| metric | value |
|---|---|
| render ok | yes (3,703 output bytes, 644 statement steps) |
| median render (us) | 143.4 |
| p95 render (us) | 245.1 |
| min / max (us) | 130.9 / 481.4 |
| compile once (us, cold) | 1,053 |

Decision: the median is under 2,000 us, so the design's x50 ESP estimate (about 7 ms) stays far under the 100 ms
switch-over threshold and the synchronous `RenderService` decision stands. "Async snapshot variant needed" does
not apply.

## 3. Limits (`limits`)

All 936 golden cases rendered once, one template per render, counting hook on and no caps (807 render ok, 129 end
in an error, which counts their steps up to the error).

| metric | value |
|---|---|
| max steps | 691 (ECHO_RATOS_VARS) |
| max depth seen | 11 (HEATSOAK_SETTINGS, _START_PRINT_AFTER_HEATING_EXTRUDER) |
| median / p95 steps | 23 / 185 |
| median / p95 depth | 5 / 9 |

Decision (Task 16 writes these into `limits.h`): `kRenderMaxSteps = 20 x 691 = 13,820` and
`kRenderMaxDepth = max(64, 3 x 11) = 64`. Steps and depth are measured in `statement::execute` wrapper calls (Task
11), not in template nesting: a synthetic template of 64 nested `if` blocks reaches depth 65, so 64 allows about 31
nested blocks plus the statements around them. A macro that calls another macro is a separate render, so macro
recursion is limited by the runtime's frame limit, not by these two numbers. Task 20 checked the margins (2026-12-01,
scoreboard maxima, scenarios running to their end through the runtime): the most steps one render needs is 5,126
(_TIP_FORMING), more than the 691 of this table, which renders each template once; 13,820 was only 2.7 times that, so
`kRenderMaxSteps` became 20 x 5,126 = 102,520 (the 20-fold margin of this decision). Depth 11 (limit 64, 5.8 times) and
macro chain depth 10 (limit 16; `kMaxFrames` 32) keep their limits.

## 4. Stack (`stack`)

Each render runs on a pthread whose stack is an mmap'd region of an exact size with a guard page below it
(`pthread_attr_setstack`), painted before the run so one run also gives the high-water mark. A trial is one forked
child; a signal is a failure. Both the render alone (template compiled beforehand) and compile plus render are
measured, because compiling is recursive too. The high-water marks and smallest passing sizes include the thread
control block and TLS that musl puts at the top of a thread stack. Sizes tried: 4, 6, 8, 12, 16, 24, 32, 48, 64,
128 KB.

| subject | max depth (wrapper) | high-water, render only (bytes) | high-water, compile+render (bytes) | smallest passing, render only | smallest passing, compile+render |
|---|---|---|---|---|---|
| HEATSOAK_SETTINGS (deepest real template) | 11 | 11,592 | 22,608 | 12 KB | 24 KB |
| START_PRINT (hand:slicer-full, ready) | 8 | 14,416 | 19,696 | 16 KB | 24 KB |
| nested if x8 | 9 | 9,512 | 15,160 | 12 KB | 16 KB |
| nested if x16 | 17 | 16,040 | 24,632 | 16 KB | 32 KB |
| nested if x32 | 33 | 29,096 | 43,576 | 32 KB | 48 KB |
| nested if x64 | 65 | 55,208 | 81,464 | 64 KB | 128 KB |

Bytes per nested `if` level, (depth 64 minus depth 8) / 56: 816 for the render alone and 1,184 for compile plus
render, from the high-water marks. From the smallest passing sizes the same formula gives 951 (coarse, because
the sizes are steps of the list). A fixed cost of roughly 6 KB (context, runtime, native frames) sits under every
render.

Outcome: the smallest passing stack for the deepest real template's render is 12 KB, which meets the "at most
12 KB" criterion exactly and with no slack. Doubling it for Xtensa frames gives 24 KB, still inside the design's
32 KB big-stack task, so that task has margin for rendering. START_PRINT needs more than the deepest-depth
template (14.4 KB high-water, smallest passing 16 KB), because the stack depends on the expression shapes and not
only on the wrapper depth. The point to carry into the firmware phase is the other column: compile plus render
needs 24 KB for the real templates and 128 KB for a 64-deep synthetic one, so with a doubling for Xtensa the real
templates would already need about 40 to 48 KB. Therefore templates must be compiled at load time on a larger
stack (or the PSRAM stack of the design), never lazily on the 32 KB render task. The parser has its own
nesting guard (`JINJA_RECURSIVE_LIMIT` 128 in `utils.h`); a template at that nesting would need far more than 128 KB
of stack at the rate measured here, so on the ESP the guard is not enough to protect the load step and a lower
parser limit or a bigger load stack is a firmware-phase decision.

## Engine gaps found

None. No difference between the engine and Jinja2 showed up in these measurements, and Tasks 11 and 12 found none
either.
