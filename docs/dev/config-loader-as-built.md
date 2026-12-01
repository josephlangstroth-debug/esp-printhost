# Configuration loader (ph_cfg), phase 1: as built

Each task of `docs/superpowers/plans/2026-11-26-config-loader-phase1.md` appends a section: interfaces as built, every deviation
from the plan with its reason, and the notes later tasks need. Where this file and the plan disagree, this file wins.

## Baseline counts after the merge

Measured on the cluster (`host/tools/jogelab-test.sh --name cfg1`, job 1688 and its neighbours, 2026-12-01) at the tip of branch
`config-loader` = `d3a6c37` (the merge of `ratos-on-esp` made before task 1; see the note below). Task 18 compares against these
numbers, not against any written before the merge.

| Program | Result |
|---|---|
| default run (`ctest`) | `100% tests passed, 0 tests failed out of 5` (ph_tests, ph_tests_fixed, oled_tests, gcode_rt_tests, ratos_diff) |
| `ph_tests` | 13352 passed, 0 failed |
| `gcode_rt_tests` | 8685 passed, 0 failed |
| `ratos_diff $HOSTSRC/test/ratos/golden --skip-if-missing --groups 10` | cases 936, match 936, mismatch 0 (193 macros, all match) |
| `gcode_rt_diff --synthetic` (target built on request, not in ctest) | scenarios 48, match 48, mismatch 0, state-violations 0, leaks 0 |
| `gcode_rt_diff $HOSTSRC/test/ratos/golden` (same) | scenarios 2199, match 2199, mismatch 0 (case 936, fault 135, perturb 1128) |

`python3 host/tools/ratos_oracle/make_golden.py` ends `golden.sha256: verified (9 files)`; `macros_raw.json` has 188 macros and 5
delayed gcodes (the plan's `188 5`). The `docs/dev/macro-runtime-as-built.md` figures (13294/6248/936 at its task 10, 13352/8685/936 at
its end) agree with the counts above for the three programs it names.

Note on the merge: `config-loader` already contained the merge commit `d3a6c37` when task 1 began, so plan step 1's merge command was
not repeated. Since then `ratos-on-esp` has two more commits (`e274c55` raises `kRenderMaxSteps`, `86022f8` makes the runtime
render and run all RatOS macros identically); `git merge-tree --write-tree config-loader ratos-on-esp` exits 0 (no conflict). That merge
was attempted in this task and refused by the permission classifier, so it is NOT done: the counts above are for `d3a6c37`. Whoever
merges it must re-run `make_golden.py` (the golden may change) and re-measure this table.

## Task 1: Reference reading, bring-up, notes, and amending the design

No code. Files: `docs/dev/config-loader-reference-notes.md` (sections N1 to N9), this file, design amendments, `host/tools/ratos_oracle/fetch_refs.py`,
`host/tools/ratos_oracle/refs.sha256`, `.gitignore`.

- `fetch_refs.py` `KLIPPER_FILES` gained `pins.py`, `board_pins.py` (from `klippy/extras/board_pins.py`), `mcu.py`, `stepper.py` and `msgproto.py`.
  `fetch_refs.py --update` ended `refs: 5 files fetched, 53 already cached, 58 total; hash check ok`; no old hash changed; a second run ends `hash check ok`.
  The new files sit flat under `host/test/ratos/ref/klippy/` (gitignored).
- `.gitignore` gained `host/test/cfg/ref/`, `host/test/cfg/golden/`, `host/test/cfg/fuzz/`, `host/test/ratos/pack/`.
- Design amendments: 18 lines carrying `plan, task 1)` (P1 to P8, U3 and U6 settled, section 14 refused paths, G2 counts, G10, the N9 re-checks);
  31 `Amended 2026-11-26` lines in all.
- Deviations from the plan: (1) the plan's citation of `glob.py:126-130` for the hidden-name rule is `glob.py:105-109` in this interpreter's file
  (the rule itself is as the plan says); (2) design row 10 corrected (indented `[include x]` after an option line is a continuation); (3) amendments for table
  rows and code blocks stand under the table or fence, not between rows, so the markdown stays valid; (4) the second `ratos-on-esp` merge is not
  done (see above).
- Notes for later tasks: `_find_autosave_data` with a header on line 1 returns the corrupt result, not a clean "no header" (N7); a second
  header right after the first is accepted as block text (N7); `getlists` on an `aliases` value with a newline instead of a comma is the
  `must have 2 elements` error (N4, run today); `glob` with a trailing slash returns the slash (N2); the include-chain depth of the owner
  chain is 4 nested `_parse_config` calls (N9).
