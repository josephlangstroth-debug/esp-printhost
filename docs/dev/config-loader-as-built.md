# Configuration loader (ph_cfg), phase 1: as built

Each task of `docs/superpowers/plans/2026-11-26-config-loader-phase1.md` appends a section: interfaces as built, every deviation
from the plan with its reason, and the notes later tasks need. Where this file and the plan disagree, this file wins.

## Baseline counts after the merge

Measured on the cluster (`host/tools/jogelab-test.sh --name cfg1`, 2026-12-01) at branch `config-loader` after the merge commit
`37389c0` (the merge of `ratos-on-esp` up to `86022f8`, made in the fix round of task 1; the earlier merge `d3a6c37` was already in).
Task 18 compares against these numbers, not against any written before the merge.

| Program | Result |
|---|---|
| default run (`ctest`) | `100% tests passed, 0 tests failed out of 6` (ph_tests, ph_tests_fixed, oled_tests, gcode_rt_tests, gcode_rt_diff_synthetic, ratos_diff); `86022f8` added `gcode_rt_diff_synthetic` to ctest |
| `ph_tests` | 13352 passed, 0 failed |
| `gcode_rt_tests` | 8685 passed, 0 failed |
| `ratos_diff $HOSTSRC/test/ratos/golden --skip-if-missing --groups 10` | cases 936, match 936, mismatch 0 (193 macros with cases, all match in every case) |
| `gcode_rt_diff --synthetic` | scenarios 48, match 48, mismatch 0, state-violations 0, leaks 0 (now in ctest) |
| `gcode_rt_diff $HOSTSRC/test/ratos/golden` (built with `--target gcode_rt_diff`, not in ctest) | scenarios 2199, match 2199, mismatch 0 (case 936, fault 135, perturb 1128) |

`python3 host/tools/ratos_oracle/make_golden.py` (re-run after the merge) ends `golden.sha256: verified (9 files)`; `macros_raw.json`
has 188 macros and 5 delayed gcodes (`188 5`). The counts equal those measured before the merge at `d3a6c37` (13352 / 8685 / 936; 48 and
2199): `86022f8` changed limits and one test line but no pass count. The ctest total rose from 5 to 6 because of the new test.


Re-checked 2026-12-01 at 2f30304 (after merging a25cb8f, which adds gcode_rt_diff to the default cluster targets) from a
CLEAN build directory: "100% tests passed, 0 tests failed out of 6". Before that merge the default run from a clean build
directory failed gcode_rt_diff_synthetic as "Not Run" (the Task 1 reviewer's finding); the 6-of-6 row above held only in a
build directory where gcode_rt_diff had been built earlier.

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
  rows and code blocks stand under the table or fence, not between rows, so the markdown stays valid; (4) the second `ratos-on-esp` merge (`e274c55`, `86022f8`) was refused by the classifier in the first attempt and done in the fix round as `37389c0`; the baseline table was re-measured after it.
- Notes for later tasks: `_find_autosave_data` with a header on line 1 returns the corrupt result, not a clean "no header" (N7); a second
  header right after the first is accepted as block text (N7); `getlists` on an `aliases` value with a newline instead of a comma is the
  `must have 2 elements` error (N4, run today); `glob` with a trailing slash returns the slash (N2); the include-chain depth of the owner
  chain is 4 nested `_parse_config` calls (N9).
- Fix round: besides the merge, the reviewer's open point on N6 is recorded here for Tasks 9 and 10: `SaveVariables.__init__`
  (`save_variables.py:15-16`) can raise `OSError` from `open(filename, 'w')` when the directory is unwritable; that is not a `command_error`,
  so Klipper does not turn it into `config.error`. Task 9 or 10 must decide how the C++ side reports it. Do not run a cluster job while
  `make_golden.py` is writing `host/test/ratos/golden` (rsync fails with code 23).
