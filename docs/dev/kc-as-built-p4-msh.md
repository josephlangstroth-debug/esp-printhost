# Stage 2 kc: as built, plan 3 msh track (P4 to P6, the mesh family)

Written by Task B.22 on branch `s4-msh`, the close of the track (B.1 to B.21 reviewed and committed; the track has no A-set and merges once, after HO-C and before HO-D). Every number below was printed by a cluster job named beside it, or by a text filter or `git` on the committed tree `7e0ff2d` (the tree every verdict of Steps 1 to 4 was taken on). The laptop ran `git`, text filters and `kc_check_paths.sh`; every compile, test and gate job ran on the jogelab cluster. Contract means `docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 156 ("Changes N" is an entry of its last section). `K/` is the pinned Klipper tree (2817b348), `R/` the pinned `named_offsets.py` of F2c.

The branch holds, besides its own commits, the HO-0 hand-off `cbbc7aa` (the fork point), HO-A `596050b`, the sync `cb15cc1` (`kc: sync stage2-core into s4-msh`, which brought HO-N `c40a7f1` before B.20), HO-M `0a7bf93`, HO-B `dc8579e` (with mcu's 64-bit M record fix of Changes 156), HO-C `0c609ed` and the sync `7e0ff2d` (`kc: sync stage2-core into s4-msh`, which brought gate D's real `g7.sh`: G.14, G.15 and G.16 Steps 1 to 4, merged into `stage2-core` as `4dfa8e4`). The hand-off loop of contract 8.4 prints `HO-A 9`, `HO-M 4`, `HO-B 4`, `HO-C 2`, `HO-N 1`.

Commits of the track: `a9a4254` B.1 (`py_json` loads), `0084cda` B.2 (`py_json` dumps), `4261b53` B.3 (`msh_testenv.h`), `412b24e` B.4 (ZMesh sampling), `44433fc` B.5 (lookup and zero reference), `7e81d27` B.6 (texts and yields), `9ae0dd6` B.7 (`MoveSplitter`), `288beb7` B.8 (the BedMesh transform), `6457c65` B.9 (status), `98be097` B.10 (`BED_MESH_OUTPUT`, `MAP`, `CLEAR`, `OFFSET`), `e5ffdbf` B.11 (BedMeshCalibrate configuration), `f69935a` B.12 (`BED_MESH_CALIBRATE`), `590e1df` B.13 (the PrinterSkew transform), `bea5b88` B.14 (ExcludeObject commands and status), `d15ff0d` B.15 (the ExcludeObject transform), `a76f922` B.16 (native `ADAPTIVE`), `1b659da` (the controller's B.4 fix: `calc_lagrange` divides through `py_div`, Changes 153), `8c46e72` B.17 (`ProfileManager`), `91baed1` B.18 (`probe_finalize`), `1c3ba92` B.19 (skew profile save and remove), `72ccfc2` B.20 (the skew trig commands), `867a18d` B.21 (the `named_offsets` transform); this note is B.22's only commit.

## Merge readiness (contract 2.1 last paragraph, 8.3, 8.4)

The verdicts below were taken on the clean committed tree `7e0ff2d8ca9f994f200351d75837960c7a56fee2` (the controller's sync; B.21 `867a18d` is the track's last code commit). This note is the only later commit, and it is docs only; after it only the `paths` stage of G7 was rerun (Step 6). Shorthands as in the track context: `JW` = `JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000`, `JT` = `host/tools/jogelab-test.sh`, `KG` = `GATE_PREFIX=s2-p4-msh- bash host/tools/kc_gate.sh --track p4`.

| Check | Command | Result |
|---|---|---|
| Tree | Step 1: `git status --short`; the hand-off loop of contract 8.4 | nothing; `HO-A 9`, `HO-M 4`, `HO-B 4`, `HO-C 2`, `HO-N 1` |
| Test names | `command grep -h "KC_TEST(p4msh_" host/test/kc/p4/test_msh_*.cpp \| wc -l` | `79` at B.22 (the plan's 78 plus the controller's B.4 fix test, Changes 153); `87` at HEAD (the final-review wave added 8, below) |
| Shells | the brief's `command grep -nE "(motion_shell_(handler\|event\|timer)\|shell_(handler\|event)\|NotPortedError)\(.*, 3\)"` over the eight sources and four private headers of the track | nothing: every plan 3 shell of the track is retired |
| Plan 2 pins | `command grep -n "plan 3"` over `test_motion_bedmesh.cpp`, `test_motion_skew.cpp`, `test_misc_offsets.cpp` | nothing (the five lines of contract 3.8 were edited in B.8, B.13 and B.21) |
| RTTI | `command grep -c "dynamic_cast\|dynamic_pointer_cast" host/src/kc/motion/bed_mesh.cpp`; the same over the other track files | `1` (the plan 2 line of `toolhead_transform`, present at HO-0, `bed_mesh.cpp:1087` now); no code line in any other track file |
| Guard | `bash host/tools/kc_check_paths.sh` | `kc_check_paths: ok (10 checks, 1 stubs)` (RTTI literal 9) |
| The group | Step 2: `JW JT --name s2-p4-msh-ut --target kc_p4_tests --run './kc_p4_tests p4msh_'` (Slurm 10660) | `79 passed, 0 failed, 0 skipped`; at HEAD `87 passed, 0 failed, 0 skipped` (`s2-p4-msh-rw-1`, Slurm 11058) |
| Listed names | `JW JT --name s2-p4-msh-list ... --run './kc_p4_tests --list \| grep -c ^p4msh_'` (Slurm 10662) | `79`; at HEAD `87` (Slurm 11058) |
| Old executables | `JW JT --name s2-p4-msh-all` with the four targets (Slurm 10663) | `kc_t0_tests` `6 passed, 0 failed, 0 skipped`; `kc_p2_tests` `67 ...`; `kc_p3_tests` `337 ...` (the floors of `kc-as-built-p4-base.md`); `kc_p4_tests` `535 passed, 0 failed, 0 skipped` (456 of the other tracks and `p4t0_` + 79); at HEAD `543 passed, 0 failed, 0 skipped` (456 + 87, Slurm 11058) |
| `kc_p1_tests` | `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000 JT --name s2-p4-msh-all-p1 --target kc_p1_tests` (Slurm 10661) | `151 passed, 0 failed, 0 skipped` (131 + 1 + 17 `pynum_` + 2 `numstream_`, the count of Changes 156) |
| Sanitizers | Step 3: `JW JT --name s2-p4-msh-san` with `-DKC_SANITIZE=ON` (Slurm 10664; a second run on the same build, Slurm 10665, counted the lines of the whole output) | `asan-init kc_p4_tests 1`; last line `79 passed, 0 failed, 0 skipped`; 0 lines with `AddressSanitizer` or `runtime error:` in the whole output; no compiler warning in the kc paths (the 19 warnings are in `third_party/klipper_chelper`) |
| Config phase | Step 4: `KG G4 --only 4,5,6,11` | no `[FAIL`, every stage ends `[ok]`: `g4 pi: 74 private homes built`, 74 `g4 run <id>` lines (`m01` `objects=45 settings=98 events=202 k=1 startable=true`, `p01` `objects=49 settings=128 events=244`, `p09` `objects=49 settings=140 events=244`), the canary, `g4 compare: 74 of 74 scenarios equal`, the old floors exact, `old compile-commands: 364 kc commands`; last line `gate: stages 4,5,6,11 done (partial run, no verdict)`. The constructor edits (`BedMesh`, `BedMeshCalibrate`, `ProfileManager`) leave the config phase byte-identical |
| G5 | `KG G5 --branch` | `GATE G5: PASS (partial: g5 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta)`: `g5 ckpt` both lines `[ok]`, `g5 compare: 40 of 40 scenarios equal [ok]`, `g5 compare k: 40 of 40 scenarios equal on K [info]`, `g5 fuzz compare: 1000 of 1000 programs equal [ok]`, `g5 san unit: 535 passed, 0 failed, 0 skipped [ok]`, `g5 san run m01`, `m17`, `m33` `[ok]` |
| G6 | `KG G6 --branch` | `GATE G6: PASS (partial: g6 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom)`: `g6 compare: 10 of 10 scenarios equal [ok]`, `g6 compare k: 10 of 10 scenarios equal on K [info]`, `g6 san run h01`, `h07` `[ok]` |
| G7 | `KG G7 --branch` (the real `g7.sh` of gate D; HO-C is in the history, so `run`, `compare`, `fuzz`, `sanitizers` run in full) | `GATE G7: PASS (partial: g7 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom)`, 0 `[FAIL` lines (the second run; the first run's one FAIL was the judge race of the open items, not a divergence). The lines are below |
| Paths after the note | Step 6: `KG G7 --branch --only 9` | run after this commit (a note cannot quote a run on its own commit): the B.22 task report holds its lines; the brief wants the `paths` lines `[ok]`, no `[FAIL` and the last line `gate: stages 9 done (partial run, no verdict)` |

### G7 on the branch (`KG G7 --branch`, second run, every line but the per-class `kc_cmp` lines)

```
g7 inputs: 74 scenarios [ok]
g7 inputs: refs.sha256 holds 74 scenario keys [ok]
g7 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g7 inputs: 74 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]
g7 inputs: fuzz surf: 1000 seeds, generator deterministic [ok]
g7 inputs: fuzz surf: 0 dropped seeds match the pin [ok]
g7 build musl: kc_p4_tests [ok]
g7 build glibc: kc_run [ok]
g7 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]
g7 unit p4msh: 79 passed, 0 failed, 0 skipped [ok]
partial note: g7 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom (cross-track stage not run on a branch) [ok]
g7 pi: 12 private homes built [ok]
g7 run: inputs /shared/home/hpc/ratos-esp/kc/inputs [ok]
g7 run p01: end=eof_restart lines=5 s=5 t=173 [ok]
g7 run p02: end=eof_restart lines=26 s=26 t=373 [ok]
g7 run p03: end=eof_restart lines=27 s=27 t=429 [ok]
g7 run p04: end=eof_restart lines=28 s=28 t=386 [ok]
g7 run p05: end=eof_restart lines=27 s=27 t=403 [ok]
g7 run p06: end=eof_restart lines=27 s=27 t=509 [ok]
g7 run p07: end=eof_restart lines=29 s=29 t=396 [ok]
g7 run p08: end=eof_restart lines=28 s=28 t=685 [ok]
g7 run p09: end=eof_restart lines=32 s=32 t=329 [ok]
g7 run p10: end=eof_restart lines=28 s=28 t=516 [ok]
g7 run p11: end=eof_restart lines=26 s=26 t=414 [ok]
g7 run p12: end=eof_restart lines=42 s=42 t=445 [ok]
g7 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]
g7 compare p01 [ok]
  ... (p02 to p11, each [ok])
g7 compare p12 [ok]
g7 compare: 12 of 12 scenarios equal [ok]
g7 compare k: 12 of 12 scenarios equal on K [info]
g7 fuzz reference: 1000 programs, 1000 homes, 0 failed [ok]
g7 fuzz determinism: 20 programs rerun, equal on m t s [ok]
g7 fuzz run: 1000 programs [ok]
g7 fuzz compare: 1000 of 1000 programs equal [ok]
g7 san unit: 535 passed, 0 failed, 0 skipped [ok]
g7 san run p03 [ok]
g7 san run p09 [ok]
paths kc_check_paths: ok (10 checks, 1 stubs) [ok]
paths clean tree [ok]
paths head 7e0ff2d8ca9f994f200351d75837960c7a56fee2 [ok]
paths numerics_lint [ok]
old ctest 100% tests passed [ok]
  ... (the old floors, each [ok]: ph_tests 35839, gcode_rt_tests 8750, ratos_diff 936, gcode_rt_diff 106, cfg_tests 34169, ctest total 9, skipped 0, nm ph::kc none)
old compile-commands: 364 kc commands [ok]
GATE G7: PASS (partial: g7 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom)
```

## Frozen interfaces

Every header below is private to its directory (`host/src/kc/motion`, `host/src/kc/misc`); no public header under `host/include/ph/kc` was changed by this track. The members listed are those the track added beyond the plan 2 constructors, accessors and connect handlers.

### `bed_mesh_impl.h`, `ZMesh` (`K/extras/bed_mesh.py:1358-1673`, B.4 to B.6)

- `using Matrix = std::vector<std::vector<double>>`, `using MeshParamList = std::vector<std::pair<std::string, PyVal>>` (Python's `mesh_params` dict in insertion order), `using PrintFn = std::function<void(const std::string&)>`.
- `bool bed_mesh_isclose(double a, double b, double rel_tol = 1e-09, double abs_tol = 0.0)` (`:25-26`, the module's own transcription, never `py_isclose`).
- `ZMesh(const MeshParamList& params, std::optional<std::string> name, Yield yield = {})` with `using Yield = std::function<void()>` (Python's reactor: `_reactor_yield` calls it when set); a nullopt or empty name becomes `adaptive-%X` of `this`; a missing key is `std::out_of_range` (KeyError).
- `set_yield`, `build_mesh(const Matrix&)` (the matrix is copied; algorithm `direct` aliases the mesh matrix to the probed one, `aliased()`), `get_mesh_matrix()` and `get_probed_matrix()` (copies rounded by `py_round(z, 6)`, one yield per row), `get_mesh_params()`, `get_profile_name()`, `print_probed_matrix(const PrintFn&)`, `print_mesh(const PrintFn&, std::optional<double> move_z)`, `set_zero_reference(x, y)`, `set_mesh_offsets(std::array<std::optional<double>, 2>)`, `calc_z(x, y)`, `get_z_range()`, `get_z_average()`, and the read accessors `mesh_x_count`, `mesh_y_count`, `mesh_x_dist`, `mesh_y_dist`, `mesh_matrix`, `probed_matrix`, `aliased`.

### `bed_mesh_impl.h`, `MoveSplitter` (`:1294-1355`, B.7)

- `fade_offset`, `initialize(ZMesh*, double fade_offset)`, `build_move(prev, next, factor)`, `std::optional<std::vector<double>> split()` (the segments, the end of the move last, then nullopt), `traverse_complete()`, `total_move_length()`, `axis_move()`, `mesh()`; the error `bed_mesh: Slice distance is negative or greater than entire move length` is `ph::kc::CommandError`.

### `bed_mesh_impl.h`, `BedMesh` (`:93-303`, B.8 to B.10)

- `void set_mesh(std::shared_ptr<ZMesh>)` (`:146-183`, nullptr is None), `double get_z_factor(double z_pos) const` (`:184-191`), `get_position()` and `move(newpos, speed)` with a mesh (`:192-238`), `void update_status()` (`:241-263`), `StatusVal get_status(double)` (the six keys of contract 4.1, 4.2), `ZMesh* get_mesh() const` (`:264-265`), `std::shared_ptr<ZMesh> z_mesh() const`, `void save_profile(const std::string&)` (`:119`, forwards to the manager).
- `void yield()`: Python's `pause(self.reactor)`, the yield hook when one is set, else `bed_mesh_pause(reactor)` (`:19-22`, `reactor.pause(monotonic() + 0.006)`); `ProfileManager` and `probe_finalize` call it too.
- `void set_yield_hook(std::function<void()>)`: the test seam (MS-D5).
- The status record `BedMeshStatus` (`profile_name`, `mesh_min`, `mesh_max`, `probed_matrix`, `mesh_matrix`, `profiles`) and the accessors `bmc()`, `splitter()`, `pmgr()`, `status()`, `fade_target()`, `tool_offset()` and the other config reads.
- The commands `BED_MESH_OUTPUT`, `BED_MESH_MAP` (`mesh_map_output ` + `py_json_dumps`), `BED_MESH_CLEAR`, `BED_MESH_OFFSET` are lambdas of the constructor (D21; labels, help texts and registration order of plan 2).

### `bed_mesh_impl.h`, `BedMeshCalibrate` and `ProbeManager` (`:339-1057`, B.11, B.12, B.16, B.18)

- `std::pair<int, int> parse_gcmd_pair(gcmd, name, minval, maxval)` and `Point2 parse_gcmd_coord(gcmd, name)` (`:62-89`, free functions).
- `BedMeshCalibrate(Config&, BedMesh&)` (the plan 2 constructor gains the owning `BedMesh`), `void update_config(const GCodeCommand&)` (`:585-652`), `void print_generated_points(const PrintFn&, bool force = false)` (`:372-401`), `bool set_adaptive_mesh(const GCodeCommand&)` (`:475-583`), `void probe_finalize(const std::vector<double>& offsets, const Matrix& positions)` (`:678-825`), `profile_name()` and `profile_name_is_none()` (MS-D6), `probe_mgr()`.
- `ProbeManager::FinalizeFn`, `set_finalize(FinalizeFn)` and `start_probe(const GCodeCommand&)` (`:903-913`; the binding of MS-D7).

### `bed_mesh_impl.h` and `profile.cpp`, `ProfileManager` (`:1676-1816`, B.17)

- `ProfileManager(Config&, BedMesh&)` (the owning `BedMesh` added), `struct Profile { points; mesh_params; }`, `get_profiles()`, `incompatible_profiles()`, `save_profile(name)`, `load_profile(name)`, `remove_profile(name)`, `cmd_BED_MESH_PROFILE(gcmd)`, `kVersion = 1`.

### `skew_impl.h`, `PrinterSkew` (`K/extras/skew_correction.py:14-162`, B.13, B.19, B.20)

- `double calc_skew_factor(double ac, double bd, double ad)` (`:14-17`, free function: `py_sqrt`, `py_div`, `py_acos`, `py_tan` in Python's order).
- `move(newpos, speed)` (`:69-71`: `calc_skew`, then the next transform), the private `calc_skew` (`:57-61`) and `update_skew` (`:72-77`); `SET_SKEW`, `GET_CURRENT_SKEW`, `CALC_MEASURED_SKEW` and `SKEW_PROFILE` (LOAD, SAVE, REMOVE) are constructor lambdas.

### `exclude_object_impl.h`, `ExcludeObject` (`K/extras/exclude_object.py:11-302`, B.14, B.15)

- The class is now also a `MoveTransform`: `get_position()` (`:94-99`) and `move(newpos, speed)` (`:180-193`), `StatusVal get_status(double)` (`:172-178`); the private `register_transform`, `unregister_transform` (Changes 135), `reset_state`, `reset_file`, `get_extrusion_offsets`, `normal_move`, `ignore_move`, `move_into_excluded_region`, `move_from_excluded_region`, `test_in_excluded_region`, `add_object_definition`, `exclude_object`, `unexclude_object`, `list_objects`, `list_excluded_objects` (Python's names without the leading underscore).

### `named_offsets_impl.h`, `NamedOffsetManager` (`R/named_offsets.py:41-140, 253-380`, B.21; a file outside 3.5, MS-D2)

- `get_position()`, `move(newpos, speed)` (`:347-361`), `void bind(std::shared_ptr<GCodeMove>)` (the last two lines of `_handle_connect`: keep `gcode_move`, `set_move_transform(this, force=True)`), `set_offset(name, offset, move = false)`, `reset(name, move = false)`, `reset_on_event(event, move = false)`, `offset_changed(move = false, move_speed = nullopt)` (`:253-289`), `handle_motor_off()`, `StatusVal get_status(double)`, `virtual void debug_echo(prefix, msg)` (a plan 4 shell by default; tests override it, MS-D3).

### `py_json.h` (contract 4.18, B.1, B.2)

- `StatusVal py_json_loads(std::string_view)` (CPython's `json.loads`; a malformed text is `KcError("json: <reason>")`) and `std::string py_json_dumps(const StatusVal&)` (`json.dumps` with the default separators, `ensure_ascii`, insertion order, `py_float_repr` for reals, `Infinity`, `-Infinity`, `NaN`).
- Nesting caps (final review, `f7195d8` and `0a022f5`): loads stops at 32 levels of `[` and `{` (`kMaxNesting`), the 33rd throws `KcError("json: maximum nesting depth exceeded (char <pos>)")`; dumps stops at 34 (`kMaxDumpNesting = kMaxNesting + 2`), the 35th throws `KcError("json: maximum nesting depth exceeded")`. The writer's 2 extra levels are `list_objects`' `objects` list and object dict around a parsed `POLYGON` or wrapped `CENTER` (`exclude_object.py:290-295`), so `EXCLUDE_OBJECT_DEFINE JSON=1` lists every `POLYGON` (up to 32 levels) and `CENTER` (up to 31, 32 with its `[...]` wrapper) that the parser accepted; `BED_MESH_MAP` dumps 3 levels. `KcError` is neither a `CommandError` nor a `NotPortedError`, so `gcode_loop`'s bare-except path answers `Internal error on command:"<CMD>"` and shuts down, as Klipper does for CPython's `RecursionError` past its limit. Deviation (contract entry 158, MS-D11): depths 33 to about 9,990 of a text, which CPython 3.12's `_json` accepts, raise in kc; the cap bounds the fiber stack.

### `host/test/kc/p4/msh_testenv.h` (B.3, outside 3.5, MS-D4)

Header-only, no test names; every name sits in one anonymous namespace with the prefix `Ms`, `ms_` or `kMs`:

- Configs: `kMsMcu`, `kMsPrinter`, `kMsStepperX`, `kMsStepperY`, `kMsStepperZ`, `kMsExtruder`, `kMsProbe`, `kMsBedMeshDefault`, `ms_cfg(bed_mesh_body, extra)`, `kMsStoredProfile`, `kMsSkewProfiles`, `kMsAutosaveHeader`, `ms_autosave`, `ms_cfg_saved`.
- Mesh constants and builders: `kMsM4`, `kMsM3`, `ms_params`, `kMsParams4`, `kMsParamsL3`, `kMsParamsD4`, `ms_ramp`, `ms_positions`, `ms_bits_eq`, `ms_mesh`.
- Fakes and the fixture: `MsWebHooks`, `MsMacro`, `MsHeater`, `MsHeaters`, `MsDummyModule`, `ms_dummy_factory`, `MsErrorMcu`, `ms_error_mcu_factory`, `MsFixture` (a copy of plan 2's `MotionFixture`), `MsToolHead` (with the `get_print_time` and `get_commanded_pos` overrides of Changes 152), `MsGCodeMove`, `MsTuningTower`, `MsChain`, `MsRig` (the fixture and the chain; loaders `bed_mesh()`, `skew()`, `exclude()`, `probe()`).
- Readers and commands: `ms_what_of`, `ms_member_text`, `ms_evs`, `ms_delta`, `ms_has_row`, `ms_acc`, `ms_acc_flat`, `ms_sent_index`, `ms_k`, `MsReply`, `ms_run`, `ms_command`, `MsYields`.

### The 87 `p4msh_` tests by file (at HEAD; 79 at B.22)

- `test_msh_pyjson.cpp` (6): `p4msh_pyjson_int_float_kinds`, `p4msh_pyjson_strings_and_nonfinite`, `p4msh_pyjson_malformed_text`, `p4msh_pyjson_dumps_separators_and_repr`, `p4msh_pyjson_dumps_ascii_nonfinite_order`, `p4msh_pyjson_nesting_cap_32`
- `test_msh_env.cpp` (1): `p4msh_env_fixture_and_fakes`
- `test_msh_zmesh.cpp` (11): `p4msh_zmesh_bicubic_vectors`, `p4msh_zmesh_lagrange_vectors`, `p4msh_zmesh_direct_alias_and_name`, `p4msh_zmesh_calc_z_vectors`, `p4msh_zmesh_range_and_average`, `p4msh_zmesh_zero_reference_direct_twice`, `p4msh_zmesh_mesh_offsets_shift_lookup`, `p4msh_zmesh_texts_probed_and_mesh`, `p4msh_zmesh_yield_counts`, `p4msh_zmesh_lagrange_coincident_points_zero_division`, `p4msh_zmesh_nan_sign_output_texts`
- `test_msh_splitter.cpp` (4): `p4msh_splitter_diag_two_segments`, `p4msh_splitter_diag_fade_half`, `p4msh_splitter_axis_move_isclose_and_z_only`, `p4msh_splitter_split_after_complete_is_none`
- `test_msh_bedmesh.cpp` (25): `p4msh_bedmesh_set_mesh_fade_errors`, `p4msh_bedmesh_set_mesh_error_keeps_status_and_splitter`, `p4msh_bedmesh_get_z_factor_ranges`, `p4msh_bedmesh_get_position_with_mesh_and_fade`, `p4msh_bedmesh_move_without_mesh_or_zero_factor`, `p4msh_bedmesh_move_splits_diagonal_under_mesh`, `p4msh_bedmesh_status_keys_and_kinds`, `p4msh_bedmesh_status_profiles_dict_typed`, `p4msh_bedmesh_cmd_output_texts`, `p4msh_bedmesh_cmd_map_json`, `p4msh_bedmesh_cmd_clear_resets_state`, `p4msh_bedmesh_cmd_offset`, `p4msh_calibrate_parse_gcmd_pair_and_coord`, `p4msh_calibrate_update_config_resets_from_orig`, `p4msh_calibrate_update_config_command_errors`, `p4msh_calibrate_print_generated_points_texts`, `p4msh_calibrate_generate_points_zero_ref_modes`, `p4msh_calibrate_cmd_blank_profile_and_mesh_kept`, `p4msh_calibrate_cmd_config_error_is_command_error`, `p4msh_calibrate_start_probe_guard_and_automatic_branch`, `p4msh_calibrate_adaptive_rectangular_texts`, `p4msh_calibrate_adaptive_round_branch`, `p4msh_calibrate_adaptive_fallbacks`, `p4msh_bedmesh_nan_sign_fade_target_text`, `p4msh_calibrate_nan_sign_generated_points`
- `test_msh_skew.cpp` (11): `p4msh_skew_move_applies_calc_skew`, `p4msh_skew_calc_skew_xz_yz_round_trip`, `p4msh_skew_clear_and_load_reset_last_position`, `p4msh_skew_set_skew_format_errors`, `p4msh_skew_profile_save_pending_and_text`, `p4msh_skew_profile_remove_texts`, `p4msh_skew_calc_factor_vectors`, `p4msh_skew_set_skew_planes_and_report`, `p4msh_skew_calc_measured_skew_text`, `p4msh_skew_move_with_set_skew_factor`, `p4msh_skew_nan_sign_current_skew`
- `test_msh_exclude.cpp` (13): `p4msh_exclude_object_define_sorted_and_list`, `p4msh_exclude_object_status_kinds`, `p4msh_exclude_object_start_end_texts`, `p4msh_exclude_object_list_current_and_unexclude`, `p4msh_exclude_object_define_reset_and_reset_file`, `p4msh_exclude_object_define_bad_json_is_internal_error`, `p4msh_exclude_object_define_nesting_cap_internal_error`, `p4msh_exclude_object_list_json_deepest_polygon_and_center`, `p4msh_exclude_object_register_and_unregister_transform`, `p4msh_exclude_object_tuning_tower_active_skips_transform`, `p4msh_exclude_object_ignore_and_leave_region`, `p4msh_exclude_object_get_position_adds_extrusion_offset`, `p4msh_exclude_object_end_with_transform_message`
- `test_msh_profile.cpp` (6): `p4msh_profile_save_pending_items`, `p4msh_profile_save_status_text_and_pauses`, `p4msh_profile_load_and_unknown`, `p4msh_profile_remove_texts`, `p4msh_profile_command_branches`, `p4msh_profile_nan_sign_saved_points`
- `test_msh_finalize.cpp` (6): `p4msh_finalize_matrix_rows_and_status`, `p4msh_finalize_zero_ref_probe_mode_pops_last`, `p4msh_finalize_zero_ref_in_mesh_direct_twice`, `p4msh_finalize_faulty_region_substitutes`, `p4msh_finalize_round_bed_padding`, `p4msh_finalize_errors_and_pause_total`
- `test_msh_offsets.cpp` (4): `p4msh_offsets_move_and_get_position_keep_zero_signs`, `p4msh_offsets_changed_sum_and_clamp`, `p4msh_offsets_motor_off_resets_by_event`, `p4msh_offsets_errors_and_plan4_shells`

## Measured numbers

- Tests per file at HEAD (87: 79 of Changes 153 plus the 8 of the final-review wave): `test_msh_pyjson.cpp` 6, `test_msh_env.cpp` 1, `test_msh_zmesh.cpp` 11, `test_msh_splitter.cpp` 4, `test_msh_bedmesh.cpp` 25, `test_msh_skew.cpp` 11, `test_msh_exclude.cpp` 13, `test_msh_profile.cpp` 6, `test_msh_finalize.cpp` 6, `test_msh_offsets.cpp` 4 (`grep -c 'KC_TEST(p4msh_'` per file; `./kc_p4_tests --list | grep -c ^p4msh_` printed `87`, Slurm 11058).
- Tests per task, as measured (`^+KC_TEST(p4msh_` lines of each commit): B.1 3, B.2 2, B.3 1, B.4 3 plus 1 (the controller's fix `1b659da`, `p4msh_zmesh_lagrange_coincident_points_zero_division`, Changes 153), B.5 4, B.6 2, B.7 4, B.8 6, B.9 2, B.10 4, B.11 5, B.12 3, B.13 4, B.14 6, B.15 5, B.16 3, B.17 5, B.18 6, B.19 2, B.20 4, B.21 4; total 79, where the brief and contract entry 136 say 78 (entry 153 sets 79; Q1 is with-trig, entry 146, so the fallback figure 74 does not arise). The final-review wave added 8 (`f7195d8` 2, `ae96f05` 5, `0a022f5` 1): 87 at HEAD.
- Executables (Step 2): `kc_t0_tests` 6, `kc_p1_tests` 151 (on `jogelab-vm`), `kc_p2_tests` 67, `kc_p3_tests` 337, `kc_p4_tests` 535 = 79 + 456 (`p4t0` 2, `run` 69, `wrt` 41, `mva` 59, `mvk` 25, `mve` 32, `gcm` 38, `mod` 63, `mcu` 34, `sta` 24, `hom` 69); every run `0 failed, 0 skipped`. At HEAD `kc_p4_tests` is 543 = 87 + 456 (the other groups unchanged on this branch; listed and run by Slurm 11058).
- Stage times of Step 4 (wall clock on the laptop that drove the gate, from the stage header to the next; the cluster was shared, so queue waits are included):
  - `KG G4 --only 4,5,6,11`: pi 37 s, run 173 s, compare 88 s, old 346 s; total 687 s.
  - `KG G5 --branch`: inputs 46 s, build 205 s, unit 182 s, pi 35 s, ckpt 206 s, run 170 s, compare 76 s, fuzz 1244 s, sanitizers 569 s, paths 77 s, old 55 s; total 2870 s.
  - `KG G6 --branch`: inputs 51 s, build 231 s, unit 173 s, pi 35 s, run 192 s, compare 46 s, sanitizers 510 s, paths 14 s, old 56 s; total 1312 s.
  - `KG G7 --branch`, first run: inputs 62 s, build 207 s, unit 183 s, pi 35 s, run 169 s, compare 51 s, fuzz 1170 s (ended on the judge race below, so sanitizers, paths and old did not run); total 1882 s.
  - `KG G7 --branch`, second run (the verdict; the node-local build dirs of the first run made build, unit and run incremental): inputs 24 s, build 47 s, unit 31 s, pi 8 s, run 28 s, compare 23 s, fuzz 525 s, sanitizers 540 s, paths 15 s, old 54 s; total 1300 s.
- G7 per scenario (`g7 run` lines: lines, s records, tape rows; every end `eof_restart`): `p01` 5/5/173, `p02` 26/26/373, `p03` 27/27/429, `p04` 28/28/386, `p05` 27/27/403, `p06` 27/27/509, `p07` 29/29/396, `p08` 28/28/685, `p09` 32/32/329, `p10` 28/28/516, `p11` 26/26/414, `p12` 42/42/445. Verdicts: `p01` `classes=C,S,D14 s-objects=toolhead,gcode_move,extruder,bed_mesh,probe`; `p09` `classes=C,S,D12,D13,D14` with `,cfg`; `p12` the same classes with `,exclude_object`; the other nine `classes=C,S,D12,D13,D14 s-objects=toolhead,gcode_move,extruder,bed_mesh`. K summary: `g7 compare k: 12 of 12 scenarios equal on K [info]`.
- Defects found by the G7 loop: 0. Every P scenario and all 1000 surface programs were equal on m, t and s in both runs (in the first run the compare of every program, `fs0899` included, printed its exact `kc_cmp: PASS` verdict); no `p4msh_` regression test was added, so the counts stayed 79 until the final-review wave (87 at HEAD, below). The one FAIL line of the first run (`g7 fuzz fs0899 [FAIL: pass line is kc_cmp: PASS channels=m,t,s classes=C,S,D12,D13,D14 s-objects=toolhead,gcode_move,extruder,bed_mesh]`) quotes the very verdict the judge wanted: a race in the gate library's judge, not a divergence (open items). Before B.22 the track's only defect after review was B.4's plain `/` in `calc_lagrange` (Changes 153, fixed in `zmesh.cpp` by `1b659da`).
- Shells that remain by plan, all plan 4: `RapidScanHelper.perform_rapid_scan` (`bed_mesh.cpp:246`, `NotPortedError(..., 4)`, MS-D1); in `named_offsets.cpp` the three commands `GET_NAMED_OFFSETS`, `SET_NAMED_OFFSET`, `RESET_NAMED_OFFSET` (`shell_handler(..., 4)`, lines 72, 74, 76), `NamedOffsetManager._offset_changed: MOVE` (line 167), `NamedOffsetManager._debug_echo` (line 193) and the takeover site of `SAVE_GCODE_STATE`, `RESTORE_GCODE_STATE` and `GET_POSITION` (line 213, `shell_handler(owner, 4)`); the `bed_mesh/dump_mesh` endpoint stays plan 2's empty endpoint (`bed_mesh.cpp:1067`). The track retired the 19 plan 2 shells of contract 7.1 (7 `bed_mesh`, 5 `skew`, 5 `exclude_object`, 2 `named_offsets`) and every `py_json` stub of T0.7; the five plan 2 pins of contract 3.8 were edited in the commits that retired their shells (B.8, B.13, B.21).

## Deviations from the contract

- MS-D1. The rapid scan stays `NotPortedError("RapidScanHelper.perform_rapid_scan", 4)` (`bed_mesh.cpp:246`) because D34 defers `atan`, `sin` and `cos`; contract 6.4's "ported, unit-tested" applies to `ADAPTIVE` (and the round bed and faulty regions) only, not to the rapid scan.
- MS-D2. `host/src/kc/misc/named_offsets_impl.h` is a file outside contract 3.5 (which lists `named_offsets.cpp` alone for msh); B.21 created it so the tests reach `NamedOffsetManager`.
- MS-D3. `NamedOffsetManager::offset_changed(move = true)` (`NotPortedError("NamedOffsetManager._offset_changed: MOVE", 4)`) and `debug_echo` (`NotPortedError("NamedOffsetManager._debug_echo", 4)`) are plan 4 shells: plan 3 has no `last_position`, `move_with_transform` or macro runtime to call. The three offset commands and the three takeovers (`SAVE_GCODE_STATE`, `RESTORE_GCODE_STATE`, `GET_POSITION`) stay plan 4 shells too.
- MS-D4. `host/test/kc/p4/msh_testenv.h` is outside contract 3.5 (as `mva_testenv.h` is).
- MS-D5. `BedMesh::set_yield_hook` and `ZMesh::Yield` are test seams of a private header (they count the pauses that Python's reactor would take).
- MS-D6. The profile name of `BedMeshCalibrate` is a `std::optional<std::string>` internally (nullopt is Python's None after an adaptive mesh); the accessors are `profile_name()` (`""` for None) and `profile_name_is_none()`.
- MS-D7. `probe_finalize` is bound to the `ProbePointsHelper` at the first `ProbeManager::start_probe`, not at construction (Python passes `finalize_cb` to the constructor; the plan 2 constructor takes none, so `BedMeshCalibrate` sets it with `set_finalize` and `start_probe` binds it to the helper).
- MS-D8. The private methods of `ExcludeObject` drop Python's leading underscore (`register_transform` for `_register_transform`, and so on: the directory's convention, as `handle_connect`); no cross-track name is affected.
- MS-D9. `py_json_loads` reports a malformed text as `KcError("json: <CPython's decoder message> (char <pos>)")` (CPython's line and column part is dropped; the contract fixes only the `json: ` prefix) and keeps a lone `\uD8xx` surrogate as its three-byte form; `py_json_dumps` has its own escaper (it dumps such a surrogate as `\ud800`, where wrt's `chan::json_str` maps it to U+FFFD). No scenario reaches either.
- MS-D10. `print_generated_points` and `start_probe` reach the probe through `lookup_as<PrinterProbe>("probe")` (the RTTI ratchet forbids a cast): a `probe` object of another class would be a `KcError` where Python duck-types `get_offsets()` and `get_status()`; no plan 3 config has one.
- MS-D11. `py_json_loads` stops at 32 nesting levels and `py_json_dumps` at 34 (final review, `f7195d8` and `0a022f5`; contract entry 158): depths 33 to about 9,990 of a text, which CPython 3.12 accepts, raise in kc (`KcError`, the internal-error shutdown of the command) to bound the fiber stack. The corpus's only `EXCLUDE_OBJECT_DEFINE` lines (`p12`, two) nest 2 levels.

## Final-review fixes (2026-12-11)

The commits of the plan 3 final review and of its residual wave on `s4-msh` (`git log --oneline c9d6130..HEAD`, after the sync `c9d6130` `kc: sync stage2-core into s4-msh`). The rest of this note describes B.22's tree `7e0ff2d` except where it names HEAD: the gate transcripts and stage lines above (`g7 unit p4msh: 79 passed`, `g5 san unit` and `g7 san unit: 535 passed`, the sanitizer run's `79 passed`) are B.22's runs and were not rerun, and its line numbers are B.22's (`bed_mesh.cpp:246`, `:1067`, `:1087` are `:253`, `:1074`, `:1094` at HEAD, moved by `ae96f05`).

- `f7195d8` (`py_json` nesting cap): `Parser::value` and `Writer::value` count the `[` and `{` levels and the 33rd throws `KcError`; the recursion had no limit, so a deep `EXCLUDE_OBJECT_DEFINE POLYGON=` or `CENTER=` overflowed the fiber stack (SIGSEGV) where Klipper parses it or takes the bare-except internal-error path through `RecursionError`. Tests `p4msh_pyjson_nesting_cap_32`, `p4msh_exclude_object_define_nesting_cap_internal_error`.
- `2da15d5` (B.12 test): `p4msh_calibrate_start_probe_guard_and_automatic_branch` accepts only the post-HO-C text `ProbePointsHelper._manual_probe_start: plan 4`; it still accepted the two pre-HO-C stub texts, so a stub regression would have passed. Test only.
- `ae96f05` (NaN sign): every `%f`-family format of the track that can see a NaN clears its sign bit first (`bed_mesh.cpp` `py_fmt_arg` in `fmt_real` and in every argument of `py_format`, `zmesh.cpp` `fmt_real`, `profile.cpp` `fmt6`, `skew.cpp` `skew_text` through `unsigned_nan`), because CPython prints `nan` for every NaN and glibc's printf `-nan` for a sign-bit NaN, which a typed `-nan` keeps (`get_float`, a config float); finite and infinite values print as before. Tests `p4msh_bedmesh_nan_sign_fade_target_text`, `p4msh_calibrate_nan_sign_generated_points`, `p4msh_zmesh_nan_sign_output_texts`, `p4msh_profile_nan_sign_saved_points`, `p4msh_skew_nan_sign_current_skew`.
- `0a022f5` (writer cap 34): the writer stops at `kMaxDumpNesting = kMaxNesting + 2`; its cap of 32 counted the whole tree, so `EXCLUDE_OBJECT_DEFINE JSON=1` shut down on a `POLYGON` of 31 or 32 levels or a `CENTER` of 30 or 31 that the define had accepted, where Klipper prints the list. Test `p4msh_exclude_object_list_json_deepest_polygon_and_center`; `p4msh_pyjson_nesting_cap_32` now dumps 33- and 34-level trees and throws at 35.
- `48d3967` (residual): `p4msh_zmesh_nan_sign_output_texts` no longer runs `BED_MESH_OFFSET X=-nan Y=-nan` and pins the reachable `Mesh Offsets: X=0.0000, Y=0.0000`; Klipper cannot print `X=nan` (`BED_MESH_OFFSET` calls `reset_last_position`, `bed_mesh.py:301`, then `get_position` `:201` and `calc_z`, where `_get_linear_index`'s `int(math.floor(nan))` at `:1515` raises `ValueError`), and the rig's fake `gcode_move` had hidden that. Test only.
- This note's commit (residual, docs only): the counts above, the `py_json` nesting paragraph, MS-D11 and this section.

Counts at HEAD: 87 `p4msh_` (`f7195d8` 2, `ae96f05` 5, `0a022f5` 1 added to the 79), `kc_p4_tests` 543. Cluster job `s2-p4-msh-rw-1` (Slurm 11058, `jogewindows`, on the tree of `48d3967`): `./kc_p4_tests p4msh_` `87 passed, 0 failed, 0 skipped`, `./kc_p4_tests` `543 passed, 0 failed, 0 skipped`, `--list` 87 `p4msh_` names of 543. The fixers' RED and GREEN jobs: Slurm 10957 and 10959 (`f7195d8`, `ae96f05`), 11041 and 11042 (`0a022f5`).

## Open items

- `p09`'s `cfg` hash is the only observation of `ConfigFileObject::set` for a multi-line value (the `points` of the autosave profile, D28; contract 10.2).
- The `adaptive-%X` name (Python's `id(self)`) is not reproducible and not compared; `ADAPTIVE`, round beds and faulty regions are unit-tested only (6.4).
- `dump_mesh` (the `bed_mesh/dump_mesh` endpoint, registered as an empty endpoint) and `dump_calibration` are plan 4.
- The E rows of the 107 pauses per calibration are not compared before G10 (E is not a compared channel before G10, D2, D32).
- The gate library's judge has a rare race (owner: the gate track, `host/tools/kc_gate/g5_lib.sh`, `gx_judge_cmp_id`): under the `set -uo pipefail` of `kc_gate.sh`, `printf '%s\n' "$block" | grep -qxF "$verdict"` fails when `grep -q` exits on the verdict line before bash's `printf` has written the rest of the block, because bash's builtin `printf` writes a multi-line block to a pipe in several `write` calls (seen with `strace`), and the late write then dies of SIGPIPE (status 141). This is the trap that Changes 79 names for `git log | grep -q`. It struck once in about 3,100 judgements of this task's gate runs (`fs0899` in the first `KG G7 --branch` run; the saved compare output judged again on the laptop gave `1000 of 1000 programs equal` three times, and the second gate run passed). A count (`grep -cxF`) or a here-string in place of the pipe would remove it; the merged-tree gates (HO-D) can meet it too.
- The track's verdicts here are branch runs; milestone D (`kc_gate.sh G7 --track m` on the merged tree, HO-D) is the controller's after the merge of `s4-msh`.

### Cluster jobs of B.22

`s2-p4-msh-ut` (Slurm 10660, `jogewindows`), `s2-p4-msh-all-p1` (10661, `jogelab-vm` 4/3000), `s2-p4-msh-list` (10662, `jogewindows`), `s2-p4-msh-all` (10663, `jogewindows`), `s2-p4-msh-san` (10664 and 10665, `jogewindows`), and the stage jobs of the gates (prefix `s2-p4-msh-`): `KG G4 --only 4,5,6,11` (`g4-pi`, `g4-run`, `g4-compare` and the `old` job), `KG G5 --branch` (`g5-inputs`, `g5-build`, `g5-runbuild`, `g5-unit`, `g5-pi`, `g5-ckpt`, `g5-ckptcmp`, `g5-run`, `g5-compare`, `g5-fz0` to `g5-fz7`, `g5-fzdet`, `g5-fzrun0` to `g5-fzrun3`, `g5-fzcmp0` to `g5-fzcmp3`, `g5-san`, `g5-sanrun`, the `paths` lint and `old` jobs), `KG G6 --branch` (`g6-inputs`, `g6-build`, `g6-runbuild`, `g6-unit`, `g6-pi`, `g6-run`, `g6-compare`, `g6-san`, `g6-sanrun`, `paths`, `old`), `KG G7 --branch` twice (`g7-inputs`, `g7-build`, `g7-runbuild`, `g7-unit`, `g7-pi`, `g7-run`, `g7-compare`, `g7-fz0` to `g7-fz7`, `g7-fzdet`, `g7-fzrun0` to `g7-fzrun3`, `g7-fzcmp0` to `g7-fzcmp3`, `g7-san`, `g7-sanrun`, `paths`, `old`; the first run stopped after `fuzz`) and `KG G7 --branch --only 9` (the `paths` lint job).
