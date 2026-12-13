# Stage 2 Plan 1 interface contract (T0, P0, P1, P2, P10), as amended after the plan authors

Written 2026-12-02 for the implementers of plan 1 (`/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/plans/2026-12-02-stage2-plan1-foundations.md`; this file is `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md`). Plan tasks cite its sections ("contract §3.2") instead of restating them. The last section, "Changes after the plan authors", amends the sections it names and wins over the older text. Sources: the approved design (`SPEC` = `/home/joseph/klipper-esp32-full/wt-stage2/docs/superpowers/specs/2026-12-02-stage2-klippy-core-design.md`, sections 5.1-5.4, 5.7-5.11, 11) and the fact sheets F1-F5 in this directory. The fact sheets F1-F5 live in `/home/joseph/klipper-esp32-full/stage2-groundwork/stage2-plan-inputs/` (they are not committed). Nothing here was built or run; every name below is a decision, not a measurement. Where a number or behaviour is a fact, the source is cited (`F2 §3.2` = fact sheet F2 section 3.2; `K/` = `/home/joseph/klipper-esp32-full/stage2-groundwork/klipper-src/klippy/`; `W` = `/home/joseph/klipper-esp32-full/wt-stage2`; `H` = `W/host`). "contract choice" = the spec leaves it open or the fact sheets disagree; each has one line of reason. "UNVERIFIED" = not checked.

Rules for implementers of plan 1:

1. Every name, path, signature, field, exit code and output line in this file is binding. If a task needs to change one, the implementer stops and reports it to the controller; only the controller edits this file (and tells every track that consumes the name). A task never works around a contract name locally.
2. No two tracks own the same file (section 1). A track never edits a file another track owns; it asks the controller, who asks the owner.
3. Where this file says "the plan fetches X at execution time", the plan contains the fetch step with project, version and licence, marked **Download: needs Joseph's yes before running.** An implementer never runs it without that yes. None of F1-F5 downloaded anything.
4. Marker words. Committed files outside `docs/` must not contain the literal strings `gcode_macro RatOS`, `RATOS_` or `PRIME_BLOB` (guard 5.11-5). That includes comments in Python tools and test names; the one exemption is `host/tools/kc_check_paths.sh`, which must name the words to grep for (it is not scanned by guard 5.11-5), and the guard test builds them by concatenation. Say "the RatOS boot timers" or "the init macro", not the macro names.

---

## 0. Summary of the decisions that shape everything else

| # | Decision | Where | Reason (one line) |
|---|---|---|---|
| D1 | A base task **T0** (the first task of the P0 section, own branch `s2-t0`) lands on `stage2-core` before the four track worktrees are created. It holds every shared file: the one `host/CMakeLists.txt` line, `kc.cmake`, the test registry, guard script, gate dispatcher, `kc_noble.sh`, dictionary header generator. | §1 | the spec's "no shared files" needs somebody to own the shared ones; T0 is small and frozen after merge |
| D2 | `kc.cmake` globs per-track fragments `host/cmake/kc/*.cmake` (one file per track, sorted); a fragment never references another track's target. | §2 | one include line, no CMake merge conflicts |
| D3 | No `add_test` for any kc target in plan 1. Gates call `jogelab-test.sh --target T --run './T'`. Test executables return 77 when a test skipped. | §2 | F1 §0.5 (a `Not Run` ctest test breaks the default run) and guard 5.11-10 (ctest stays at 9 tests) |
| D4 | One test executable per track (`kc_p1_tests`, `kc_p2_tests`), one umbrella custom target `kc_tests`, one INTERFACE library `ph_kc` that links every `ph_kc_*` library. Plans 2+ add the core sources as `ph_kc_core`. | §2 | the spec's names `ph_kc`/`kc_tests` kept; tracks stay independent |
| D5 | The PC Fiber backend is one OS thread per fiber with a baton (`fiber_thread.cpp`), the only backend in plan 1. | §3.3 | F4 §0.1-0.2: ucontext does not link on musl (the default node) and corrupts exception state under ASan |
| D6 | Channel files carry only raw data (payload bytes hex, queue id, phase, clocks, Python ints). One Python module `kc_chan.py` derives class, decoded text and canonical order for both sides. | §4.2 | the core is C++, the reference Python: one normaliser is the only way "formatting cannot differ" (SPEC 5.8.1) |
| D7 | Tape T logs **every** call through `ffi_lib` including setup calls, with typed arguments and per-kind handle ids. | §4.1 | F5 §0.5, F2 §3.2: the F2 proof-of-concept tape omits setup, so replay is impossible |
| D8 | Feed arrival is delivered at the exact arrival instant (no millisecond rounding); a scenario states its own EOF time. A switch `--feed-rounding ms` reproduces the spec's wording; G0 records both. | §3.3, §4.3 | F2 §8.3: the exact rule matched the real runs in 4 of 5 regimes, the spec sentence was never tried |
| D9 | The cost knob changes the reference. Each (cost, `ready_to_feed`, gap) cell has its own reference; the core is compared with the reference of the same cell. | §4.3, §5 | F2 §0.3: any cost of 0.5 ms or more changes W1 itself |
| D10 | G-chip in plan 1 is the cluster half, gate id `GCH`: step counter and QEMU digest by wrapping the libgcc entry points on the Xtensa build (`-Wl,--wrap=__adddf3` ...). | §6, §5.3 | F5 §0.1: the spec's counting C++ double type does not compile on the unmodified vendored C |
| D11 | Libm: vendor musl v1.2.6 `pow/exp/log/fma` renamed by `-D`; first-party derived FMA copies with `kc_fma` at the 21/9/23 sites; `py_pow2` uses a Dekker error term, not `fma`. | §3.1 | F3 §0.3-0.5: musl equals glibc SSE2 bit for bit, glibc's FMA variant is mostly compiler contraction, ESP `fma` is not fused |
| D12 | Committed bare configs use the extension `.kcfg`. | §7 | the loader's guard `check_paths.sh` (c) rejects committed `*.cfg` outside listed prefixes |

---

## 1. File tree (everything plan 1 creates)

Paths are under `W` (`/home/joseph/klipper-esp32-full/wt-stage2`). Owner column: T0 (base task, written in the P0 section, merged first), P0, P1, P2, P10. "gi" = gitignored (nested `host/test/kc/.gitignore`, owner T0). A directory owned by a track is owned file by file below it unless a row says otherwise.

### 1.1 T0 (base; branch `s2-t0`; merged before the tracks fork)

| Path | Responsibility |
|---|---|
| `host/CMakeLists.txt` | the single added line `include(cmake/kc.cmake)` after line 209 (`include(cmake/cfg.cmake)`); nothing else changes (`PH_SRCS` lines 4-31 keep sha256 `f972682e416e16297e1fa0b13d44c2ff41dadeed043c5b07755aba4ce6d244e3`, F1 §A.1) |
| `host/cmake/kc.cmake` | options, helper functions (§2.1), glob-includes `host/cmake/kc/*.cmake`, defines `ph_kc` (INTERFACE) and `kc_tests` (custom target) |
| `host/test/kc/.gitignore` | ignores `/ref /golden/ /tape/ /out/ /fuzz/` (`/ref` without a trailing slash: `host/test/kc/ref` is a link, amendment 84; the root `.gitignore` is not touched: guard 5.11-1 allows a nested one, F1 §D.1) |
| `host/test/kc/kctest.h`, `host/test/kc/kctest_json.h`, `host/test/kc/main.cpp` | test registry, macros, shared `main` (§2.3); `main.cpp` builds into library `kc_testmain` |
| `host/tools/kc_base_commit` | one line: `62b947be811473a0c4a5c5444b79689e5acd5e53` (full hash of the pinned base; replaces `git merge-base`, which becomes `HEAD` after the merge into `ratos-on-esp`, F1 §0.6c) |
| `host/test/kc/protected.sha256` | sha256 of every protected file at the pinned base (§5.5) |
| `host/tools/kc_check_paths.sh` | guards 5.11-1 to 5.11-10 (§5.5) |
| `host/tools/kc_gate.sh`, `host/tools/kc_gate/lib.sh` | gate dispatcher and shared shell functions (§5.4) |
| `host/tools/kc_ref/kc_noble.sh` | run a command inside the noble sandbox on jogewindows with a private `/home/pi` (§5.3); generalises `C:s2p/f2/f2_sbx.sh` (F2 §8.1) |
| `host/tools/kc_gen_dict.py` | writes `host/test/kc/golden/skr2_dict.h` from a dictionary file (§4.10) |
| `docs/dev/kc-as-built-p0.md` | seeded by T0, extended by P0 |
| `host/cmake/kc/t0.cmake`, `host/test/kc/t0/{test_registry.cpp,run_registry_checks.sh}` | executable `kc_t0_tests` (unit prefix `t0_`, 6 tests) that proves the registry on the cluster |
| `host/tools/kc_gate/{test_gen_dict.py,test_check_paths.sh,test_gate.sh,cc_check.sh}` | T0 self-tests and the compile-commands checker of the `old` stage |

### 1.2 P0 (reference harness and comparator)

| Path | Responsibility |
|---|---|
| `host/tools/kc_ref/kc_ref.py` | launcher, CLI of §5.1 |
| `host/tools/kc_ref/vtime.py` | `VirtualReactor`, `VPoll` (virtual poll), feed injection, cost charge (F2 §8.2) |
| `host/tools/kc_ref/tapeproxy.py` | the `chelper.get_ffi` proxy that writes tape T (§4.1) |
| `host/tools/kc_ref/deframe.py` | raw `.serial` de-framer (splitter loop of `rawcheck.py:6-26`; fails on any bad block or leftover byte) |
| `host/tools/kc_ref/hooks.py` | `MessageFormat.encode`/`encode_by_name` capture, ready marker (`klippy.Printer._set_state`), drain barrier, K output handler, E-tape hooks, S-status hook |
| `host/tools/kc_ref/seams.py` | ADC, probe and TMC seam spike (SPEC 5.8.6, risk 12): which seams hold, written to `docs/dev/kc-as-built-p0.md`; not a G0 criterion |
| `host/tools/kc_ref/variants.py` | sensitivity runner: private Klipper copies `base fma pow2mul sumnaive all` and the `record` variant (§4.7) |
| `host/tools/kc_ref/screen.py` | determinism screen (N jittered real reruns, class-equal check, writes the acceptance/excluded list) |
| `host/tools/kc_ref/kc_scn.py` | scenario tools: validate a `scenario.json`, generate gap/ready-to-feed variants, list the corpus |
| `host/tools/kc_ref/setup_inputs.sh` | one-time copy of inputs into `KC_INPUTS` on the cluster (§7.3) |
| `host/tools/kc_ref/kc_ref_all.sh` | runs the whole corpus (one process per scenario, `xargs -P`) |
| `host/tools/kc_ref/r4/{sbx.sh,run1.sh,run2.sh,dec.sh,setup_venv.sh,mklinux.sh,print.gcode,README.md}` | R4 reference scripts and the invented W1 input, copied from `stage2-groundwork/evidence/s2u/` (SPEC 11 call 5), marker check first |
| `host/tools/kc_ref/test_*.py` | Python self-tests of the launcher pieces (run in noble) |
| `host/tools/kc_cmp/kc_cmp.py` | comparator CLI of §5.2 |
| `host/tools/kc_cmp/kc_chan.py` | the normaliser: decode, class derivation, canonical order, channel JSON writer/reader (§4.2) |
| `host/tools/kc_cmp/rules.py`, `neg_suite.py`, `manifest.py`, `allow.py` | pass rules P1-P6, 36 mutations, `refs.sha256` handling, `allow.json` checks |
| `host/tools/kc_cmp/test_*.py` | self-tests (stdlib only; run natively with `jogelab-py.sh`) |
| `host/tools/kc_gate/g0.sh` | gate G0 (§5.4) |
| `host/test/kc/scenarios/<class>/<id>.json` and `.gcode` | scenario inputs, invented (§4.3). Plan 1 owns class `w` (W1, W-gap variants) and class `c` (C0 = owner chain with an empty script) and `m` ids `m01`-`m20` (the 20 M-class scenarios on `bare1.kcfg`, listed in plan 1 Task P0.7; with W1 they are the "W1 and at least 20 M/H scenarios" of SPEC 5.8.4 G2) |
| `host/test/kc/configs/*.kcfg` | bare configs, no RatOS text (e.g. `bare1.kcfg`) |
| `host/test/kc/allow.json` | allow-list, zero entries in plan 1 (§4.5) |
| `host/test/kc/refs.sha256` | the manifest (§4.5); P0 seeds it on its own branch as the first writer (P0.12 Step 3; no other track has committed it yet); from the merge of P0 on only the merge controller writes it: P1/P2/P10 add their lines through `kc_cmp.py manifest --add` after each merge (one writer at a time), and the controller re-runs P0's `--add` at M.1 Step 1 (idempotent, amendment 64) |
| `docs/dev/kc-as-built-p0.md` | as-built notes |

P0 has no C++ target. The spec's estimate "C++ 200" (SPEC 5.10) is the M-record writer, which this contract gives to P1 because the replay driver needs it (§3.5).

### 1.3 P1 (numerics, vendored chelper and shim, codec, facade, replay, digest)

| Path | Responsibility |
|---|---|
| `host/third_party/klipper_chelper/` | the 8 `.c` and 9 headers of §2.4, `COPYING`, `MANIFEST.sha256`, `VENDORED.md`; no other files; `PATCHES/` absent |
| `host/third_party/klipper_libm/` | musl v1.2.6 files of §3.1, `COPYRIGHT`, `MANIFEST.sha256`, `VENDORED.md` |
| `host/include/ph/kc/kc_libm.h` | C entry points of §3.1 |
| `host/include/ph/kc/pynum.h` | pynum (§3.1) |
| `host/include/ph/kc/pyvlq.h`, `dictionary.h`, `cmdenc.h` | PyVlq, dictionary, command encoder and decoder (§3.2) |
| `host/include/ph/kc/mcu_msg.h` | `McuMsg`, `McuSink`, `RecordingSink` (§3.4) |
| `host/include/ph/kc/chelper.h` | chelper facade (§3.5) |
| `host/include/ph/kc/chan_m.h` | M-record C++ type, JSON-lines writer and reader (§4.2) |
| `host/include/ph/kc/replay.h`, `digest.h`, `sha256.h` | tape replay driver, digest (§3.6) |
| `host/src/kc/pynum/{pynum.cpp,round.cpp,sum.cpp,libm_fma.c,kc_libm_glue.c}` | pynum; `libm_fma.c` is first-party derived code (keeps the MIT notice); this directory is the "pynum" exemption of guard 5.11-7 |
| `host/src/kc/codec/{pyvlq.cpp,dictionary.cpp,cmdenc.cpp,decode.cpp,mcu_sink.cpp,chan_m.cpp,sha256.cpp}` | codec |
| `host/src/kc/shim/{kc_shim.h,kc_shim.c}` | the serialqueue/pyhelper shim (§3.5); only these two files; guard 5.11-6 |
| `host/src/kc/chelper/{chelper.cpp}` | facade |
| `host/src/kc/replay/{replay.cpp,digest.cpp,kc_replay_main.cpp,kc_digest_main.cpp}` | replay driver and the two CLIs |
| `host/tools/kc_num/{gen_vectors.py,gen_streams.py,kc_libm_ref.c,run_ref.sh,sites.sh,numerics_lint.py,numerics_sites.txt}` | CPython vector generator (reference side), glibc reference binary built in noble, FMA-site counter `sites.sh` (P1.3), guard 5.11-7 lint and its table |
| `host/tools/kc_twin/{twin_gen.py,README.md}`, `host/tools/kc_twin/golden/proxy3.tape.jsonl` | G2 random twin generator: drives Klipper's own `c_helper.so`, writes tape and reference M (§5.3); the golden is the proxy drift check of P1.17 (amendment 72) |
| `host/test/kc/p1/test_*.cpp` | unit tests (name prefixes `pynum_ libm_ pyvlq_ dict_ cmdenc_ mcusink_ chelper_ shim_ replay_ digest_ sha256_`) |
| `host/test/kc/vectors/num/*.jsonl`, `host/test/kc/vectors/num.sha256` | small committed CPython vectors (§4.7) |
| `host/test/kc/vectors/vlq/*.jsonl`, `host/test/kc/vectors/vlq.sha256` | PyVlq vectors made by Klipper's own `msgproto.py` on invented values |
| `host/cmake/kc/p1.cmake` | P1 targets |
| `host/tools/kc_gate/g1.sh`, `g2.sh` | gates G1 and G2 |
| `docs/dev/kc-as-built-p1.md` | as-built notes |

### 1.4 P2 (reactor, fibers, clocks, feed)

| Path | Responsibility |
|---|---|
| `host/include/ph/kc/clock.h`, `fiber.h`, `reactor.h`, `poller.h`, `feed.h` | §3.3 |
| `host/src/kc/rt/{clock.cpp,clock_real.cpp,fiber_thread.cpp,reactor.cpp,poller_virtual.cpp,poller_real.cpp,feed.cpp}` | implementations; `clock_real.cpp`, `fiber_thread.cpp`, `poller_real.cpp` are the guard 5.11-8 exceptions |
| `host/test/kc/p2/test_*.cpp` | unit tests (prefixes `clock_ fiber_ reactor_ completion_ mutex_ poller_ feed_ trace_`) |
| `host/test/kc/reactor/trace_runner.{h,cpp}`, `host/test/kc/reactor/script_poller.{h,cpp}` | the C++ trace interpreter and `ScriptPoller` |
| `host/test/kc/reactor/traces/t01_*.trace` ... `t20_*.trace`, `host/test/kc/reactor/traces.sha256` | the 20 hand-written traces of F4 appendix D (invented, committed) |
| `host/tools/kc_g3/{g3_trace.py,g3_gen.py,run_all.sh}` | the Python harness over Klipper's real `reactor.py` (F4 appendix A, B, C), random generator |
| `host/cmake/kc/p2.cmake` | P2 targets |
| `host/tools/kc_gate/g3.sh` | gate G3 |
| `docs/dev/kc-as-built-p2.md` | as-built notes |

### 1.5 P10 (ESP spike, cluster half)

| Path | Responsibility |
|---|---|
| `host/tools/spikes/kc_timing/CMakeLists.txt`, `sdkconfig.defaults` | throwaway IDF project (F5 §A.4) |
| `host/tools/spikes/kc_timing/components/kc_chelper/CMakeLists.txt` | component over the vendored directory by absolute path (`KC_CHELPER_DIR`), flags `-ffp-contract=off -fno-fast-math -Wno-error -w` |
| `host/tools/spikes/kc_timing/main/{main.c,driver_core.c,driver_core.h,p10_shim.c,sha256.c,wrap_counters.c}` | replay driver, shim, SHA-256, `__wrap___*` counters; `driver_core.c`, `p10_shim.c`, `sha256.c` also build on the PC |
| `host/tools/spikes/kc_timing/tools/{pack_tape.py,d2_scenarios.c}` | tape to `KCP1` packer (§4.9); D2 synthetic scenarios as a fallback source |
| `host/tools/spikes/kc_timing/{install_qemu.sbatch,qemu-env.sh,run_qemu.sh,build_idf.sbatch,kc_p10_cluster.sh}` | fetch and install QEMU, build the image, run it, collect output |
| `host/cmake/kc/p10.cmake` | PC target `kc_p10_replay` (x86-64 and aarch64 builds of `driver_core.c` for the expected digest) |
| `host/tools/kc_gate/gchip.sh` | gate `GCH` |
| `docs/dev/kc-as-built-p10.md` | as-built notes |

### 1.6 Shared-file rules

- `host/CMakeLists.txt`: only T0 edits it, once.
- `.gitignore` (root): nobody edits it. `host/test/kc/.gitignore`: T0 only.
- `host/test/kc/refs.sha256`: one writer at a time, always through `kc_cmp.py manifest` (§5.2), never hand-edited except for its header lines (§4.5, amendment 65); P0 seeds it on its own branch, the merge controller owns it from the merge of P0 on (§6.2, amendment 64).
- `docs/dev/kc-as-built-*.md`: one file per track (matches the guard's `docs/dev/kc-*.md`).
- Plan files (`docs/superpowers/plans/2026-12-02-stage2-*`) are committed on `stage2-core` by the controller before any worktree is forked; guard 1 is amended to allow that path (§5.4).
- Starting material that exists only on the cluster (copy it into the repo in the first task of the owning track, after the marker check): P0 `/shared/home/hpc/ratos-esp/s2p/f2/{kc_ref_poc.py,split.py,cls.py,tcls.py,f2_setup.sh,f2_sbx.sh,f2_run.sh,f2_batch.sh}`; P2 `/shared/home/hpc/ratos-esp/s2p/g3kit/`; P10 `/shared/home/hpc/ratos-esp/s2p/f5/{kc_probe_abs,kc_timing_probe}/` and `W/../stage2-groundwork/evidence/s2d/spike/harness.c`; P1 `/shared/home/hpc/ratos-esp/s2p/f3/{powcmp.c,py/sum_model.py,py/pow2_shortcut.py}` (the rest of that directory, `ifunc.c` and `py/probe_py.py`, is not copied, amendment 72) and the same `harness.c`.

---

## 2. CMake

### 2.1 `host/cmake/kc.cmake` (T0)

Not in the ESP build: `host/CMakeLists.txt:56` is `return()` inside `if(ESP_PLATFORM)`, so nothing below is reached on the chip (F1 §A.1).

```cmake
option(KC_SANITIZE   "ASan+UBSan on kc targets"            OFF)
option(KC_COVERAGE   "gcov on kc targets"                   OFF)
option(KC_CHELPER_LTO "build the vendored chelper with -flto (twin of the default build, G2)" OFF)
set(KC_OWN_TARGETS "")  set(KC_ALL_TARGETS "")  set(KC_TEST_EXES "")
function(kc_apply_flags tgt)  # include dir, -O2 -ffp-contract=off -fno-fast-math, sanitizer/coverage; appends to no list (so any function may call it)
function(kc_target tgt)      # kc_apply_flags(tgt); appends tgt to KC_OWN_TARGETS and KC_ALL_TARGETS (PARENT_SCOPE)
function(kc_test_exe name)   # kc_test_exe(<name> DIR <dir> LIBS <libs...>): DIR is relative to the host source dir; globs <dir>/test_*.cpp (CONFIGURE_DEPENDS), links kc_testmain + LIBS; appends name to KC_TEST_EXES, KC_OWN_TARGETS and KC_ALL_TARGETS itself; target_include_directories(<name> SYSTEM PRIVATE third_party)
function(kc_tool_exe name)   # kc_tool_exe(<name> SOURCES <files...> LIBS <libs...>); appends name to KC_OWN_TARGETS and KC_ALL_TARGETS itself; target_include_directories(<name> SYSTEM PRIVATE third_party)
# every function that appends does so with its own set(<LIST> ${<LIST>} <tgt> PARENT_SCOPE); an append made by a nested call lands in the nested function's scope and is lost, so kc_test_exe and kc_tool_exe do not call kc_target; they call kc_apply_flags(<name>) themselves, so every kc target (the T0 test exe included) carries the flags below
# T0 test: `ninja kc_tests` builds kc_t0_tests (the target appears in KC_ALL_TARGETS)
add_library(kc_testmain STATIC test/kc/main.cpp)   # created through kc_target; then target_include_directories(kc_testmain SYSTEM PRIVATE third_party)
add_library(ph_kc INTERFACE)
file(GLOB KC_FRAGMENTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/kc/*.cmake")
list(SORT KC_FRAGMENTS)
foreach(f ${KC_FRAGMENTS})  include(${f})  endforeach()
add_custom_target(kc_tests DEPENDS ${KC_ALL_TARGETS})
```

`kc_apply_flags` (called by `kc_target`, `kc_test_exe` and `kc_tool_exe`) applies, PRIVATE, to every kc target, C and C++:

```
-O2 -ffp-contract=off -fno-fast-math        (after the global -Wall -Wextra -Werror -O2 of CMakeLists.txt:64-66)
```

and `target_include_directories(<tgt> PUBLIC include)`. The directory `third_party` (which makes `<nlohmann/json.hpp>` resolve, as in every existing target of `CMakeLists.txt`) is added `SYSTEM PRIVATE`, relative to the host source dir, by `kc_test_exe`, `kc_tool_exe` and `kc_testmain` only (`kctest_json.h` includes nlohmann); `kc_apply_flags` and the `ph_kc_*` libraries never add it (`ph_kc_replay` adds its own, P1.14). Never `-ffast-math`, `-flto` (except the LTO option), `-pedantic`, `-mfma`, `-march=native`. Path trap (F1 §A.1): inside an included file `CMAKE_CURRENT_LIST_DIR` is `host/cmake`; test-data directories are defined with `${CMAKE_CURRENT_SOURCE_DIR}/test/kc/...`.

`kc_test_exe` adds these compile definitions (each overridable at run time by the environment variable of the same name):

```
KCT_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/kc/vectors"
KCT_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/kc/golden"
KCT_REF_DIR   ="${CMAKE_CURRENT_SOURCE_DIR}/test/kc/ref"
KCT_TAPE_DIR  ="${CMAKE_CURRENT_SOURCE_DIR}/test/kc/tape"
```

`KC_SANITIZE` uses `-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer` on `KC_OWN_TARGETS` plus `target_link_options` on executables, and `-Wno-error=free-nonheap-object` for GCC >= 15 (mirror `cmake/cfg.cmake:78-102`). `KC_COVERAGE` uses `--coverage -O0`.

### 2.2 Targets

| Target | Kind | Owner | Sources / content | Links |
|---|---|---|---|---|
| `kc_testmain` | STATIC | T0 | `test/kc/main.cpp` | none |
| `ph_kc` | INTERFACE | T0 | umbrella | each fragment adds `target_link_libraries(ph_kc INTERFACE <its libs>)` |
| `kc_tests` | custom | T0 | depends on `${KC_ALL_TARGETS}` | |
| `kc_t0_tests` | EXE | T0 | `test/kc/t0/test_*.cpp` | `kc_testmain` |
| `ph_kc_libm` | STATIC (C) | P1 | the 7 musl files (renamed by `-D`, §3.1), `src/kc/pynum/libm_fma.c`, `src/kc/pynum/kc_libm_glue.c` | none |
| `ph_kc_chelper` | STATIC (C) | P1 | the 8 vendored `.c` | none; PUBLIC include `third_party/klipper_chelper` |
| `ph_kc_shim` | STATIC (C) | P1 | `src/kc/shim/kc_shim.c` | `ph_kc_chelper` |
| `ph_kc_pynum` | STATIC | P1 | `src/kc/pynum/{pynum,round,sum}.cpp` | `ph_kc_libm` |
| `ph_kc_codec` | STATIC | P1 | `src/kc/codec/*.cpp` plus the leaf files `src/wire.cpp src/msgproto.cpp src/json_mini.cpp` (the three compile standalone, F1 §A.2) | none |
| `ph_kc_chfacade` | STATIC | P1 | `src/kc/chelper/chelper.cpp` | `ph_kc_chelper ph_kc_shim ph_kc_codec` |
| `ph_kc_replay` | STATIC | P1 | `src/kc/replay/{replay,digest}.cpp`; the only library target that includes `third_party/nlohmann` (SYSTEM; test and tool executables and `kc_testmain` get the directory from `kc_test_exe`, `kc_tool_exe` and `kc_testmain` themselves, §2.1) | `ph_kc_chfacade ph_kc_codec` |
| `kc_replay`, `kc_digest` | EXE | P1 | `*_main.cpp` | `ph_kc_replay` |
| `kc_num_stream` | EXE | P1 | `test/kc/p1/num_stream_main.cpp` (stream-hash runner for sharded G1 sweeps, §4.7) | `ph_kc_pynum ph_kc_codec` |
| `kc_p1_tests` | EXE | P1 | `test/kc/p1/test_*.cpp` | `kc_testmain ph_kc_pynum ph_kc_codec ph_kc_chfacade ph_kc_replay` |
| `ph_kc_rt` | STATIC | P2 | `src/kc/rt/*.cpp` | `Threads::Threads` |
| `kc_p2_trace` | STATIC | P2 | `test/kc/reactor/{trace_runner,script_poller}.cpp` | `ph_kc_rt` |
| `kc_trace_run` | EXE | P2 | `test/kc/reactor/trace_main.cpp` | `kc_p2_trace ph_kc_rt` |
| `kc_p2_tests` | EXE | P2 | `test/kc/p2/test_*.cpp` | `kc_testmain kc_p2_trace ph_kc_rt` |
| `kc_p10_replay` | EXE (C, x86-64 and aarch64; links `m`) | P10 | `tools/spikes/kc_timing/main/{driver_core.c,p10_shim.c,sha256.c,pc_main.c}` plus the 8 vendored `.c`; `p10.cmake` takes them from `host/third_party/klipper_chelper` if present, else from the gitignored staged copy `host/test/kc/out/p10-chelper` (made by `kc_p10_cluster.sh stage-chelper`), else defines no target | none |
| `kc_p10_d2pack` | EXE (C) | P10 | `tools/spikes/kc_timing/tools/d2_scenarios.c` | `m` |

Rules:

- Link list of guard 5.11-4. Allowed names on any `ph_kc*` target: `ph_cfg ph_cfg_pc ph_cfg_gcrt ph_gcode_rt ph_kjinja`, other `ph_kc_*`, `Threads::Threads` (P2 only, amends the spec's list), the leaf files named above compiled in, and `kc_testmain` for test executables; **added** `kc_p2_trace`, only as a link name of `kc_p2_tests` and `kc_trace_run` (the target `kc_p2_trace` itself links only `ph_kc_rt`). Plan 1 links none of the first five. Never `ph_core`, `ph_core_fixed`, `ph_tests*` (F1 §A.2). `kc_p10_replay` and `kc_p10_d2pack` are P10 spike tools outside `ph_kc*` naming; the one name they may link is `m` (the vendored C calls `sqrt`, and an all-C target is linked by `gcc`, which does not add `-lm`), which guard check d allows on these two targets only.
- The chelper facade headers contain no vendored header: opaque forward declarations only; `chelper.cpp` includes each vendored header inside `extern "C" { ... }` (none has guards, F1 §0.7).
- `nlohmann` only in `ph_kc_replay`, tests and tools; never in `ph_kc_pynum`, `ph_kc_codec`, `ph_kc_chfacade`, `ph_kc_rt` (those must stay ESP-portable). Reason: `json_mini` number handling for uint64 is UNVERIFIED (contract choice).
- `ph_kc_chelper` flags (PRIVATE, after the global `-Werror`): `-std=gnu99 -Wno-error -ffp-contract=off` and, on x86 only, `-mfpmath=sse -msse2` guarded by `check_c_compiler_flag` (Klipper's flags, `K/chelper/__init__.py:15-18`). The vendored C fails `-Werror` on gcc 15 at `stepcompress.c:221`, `kin_cartesian.c:15,22`, `kin_shaper.c:44`, `trdispatch.c:115` (F1 §0.8), and aarch64 contracts to FMA by default in 6 of the 8 objects (F1 §0.9). Contract choice: no `-flto -fwhole-program` in the default build, because `-fwhole-program` needs all sources in one compiler invocation and `__visible` entry points (`K/chelper/__init__.py:282-287`), which a static library of separate objects is not; with `-ffp-contract=off` neither changes an IEEE result. `KC_CHELPER_LTO=ON` adds `-flto -ffat-lto-objects` to the compile options and `-flto` to the link options of `ph_kc_chelper` (fat objects, so the plain `ar` archive links; amendment 71) and G2 requires the same digests from that build (the spec's "Klipper's own flags" requirement is met by this twin build).
- `ph_kc_libm` flags: `-std=gnu99 -Wno-error -ffp-contract=off -U__FP_FAST_FMA -U__FP_FAST_FMAF -DTOINT_INTRINSICS=0`. Without `-ffp-contract=off` an aarch64 build would silently differ; musl selects its algorithm by compiler-predefined macros (`__FP_FAST_FMA` in the `__builtin_fma` branches of `log_inline`/`pow` and the table choice, `TOINT_INTRINSICS` in `exp`), and GCC predefines `__FP_FAST_FMA` on aarch64 but not on x86-64, so without the `-U`/`-D` the aarch64 SSE2-named entry points would run the FMA branches (G1 stage 6 would fail late). `kc_libm_glue.c` carries `#ifdef __FP_FAST_FMA` `#error`. The FMA variants of `libm_fma.c` use the explicit `kc_fma` at the 21/9/23 sites only; `libm_` tests run on macstudio too (G1 stage 6).
- Every executable and library compiles under the repo's global `-Wall -Wextra -Werror` except the two vendored C targets above. `ph_kc_shim` is first-party code and is not one of them: it takes `-std=gnu99` and the numeric flags of `ph_kc_chelper` (no `-Wno-error`) and is written warning-clean (`(void)p;` for unused parameters).

### 2.3 Test registry (T0: `kctest.h`, `main.cpp`)

```cpp
// host/test/kc/kctest.h
#include "../check.h"                 // CHECK, NEAR, g_fail, g_pass (counters are defined in main.cpp)
namespace kct {
using TestFn = void (*)();
struct Reg { Reg(const char* name, TestFn fn, const char* file); };   // function-local static vector
void skip(const char* why);           // records a skip for the running test
inline std::string vector_dir(); inline std::string golden_dir(); inline std::string ref_dir(); inline std::string tape_dir();   // defined inline in kctest.h (not in main.cpp: the KCT_*_DIR definitions exist on the test executable, not on kc_testmain; kctest.h gives each macro an empty-string `#ifndef` default so that main.cpp, which includes it without them, compiles, and main.cpp calls none of the four); env override, else compile-time KCT_*_DIR
template <class T, class = std::enable_if_t<std::is_integral<T>::value>> std::string show(T);   // every integral type: int, 0u, long long, 0x...ull compile (decimal text)
std::string show(double); std::string show(const std::string&); std::string show(const char*); std::string show(const void*); std::string show(const std::vector<std::string>&);
}
#define KC_TEST(name)  static void kct_##name(); static ::kct::Reg kct_reg_##name(#name, kct_##name, __FILE__); static void kct_##name()
#define KC_SKIP(why)   do { ::kct::skip(why); return; } while (0)   // only inside KC_TEST bodies (return type void)
#define KC_CHECK_EQ(a, b)       // CHECK((a)==(b)); on failure prints both sides with kct::show, each side with its own deduced type (mixed pairs compile: std::string and const char*, long long and int)
#define KC_CHECK_BITS_EQ(a, b)  // each side converted separately to double (a float argument compiles); doubles compared by bit pattern (memcpy to uint64_t), prints both as float.hex-like %a and as hex bits
```

`kctest_json.h` includes `<nlohmann/json.hpp>` and declares `std::vector<nlohmann::json> kct::read_jsonl(const std::string& path)` (skips empty and `#` lines; missing file prints `missing data file: <path>` and calls `KC_SKIP`-equivalent) and `std::string kct::sha256_hex_file(path)` is not provided (use P1's `ph::kc::sha256`).

`main.cpp` (library `kc_testmain`): `int g_fail = 0, g_pass = 0;`. Run `./kc_pN_tests [name-substring]` or `./kc_pN_tests --list`. Per test prints `ok   <name>`, `FAIL <name>` or `SKIP <name>: <why>`. Last line `<n> passed, <n> failed, <n> skipped`. Exit codes: 0 all ran and passed; 1 any failure; 2 `no test matches '<filter>'`; 77 no failure and at least one skip. Test names are lower snake case `<unit>_<behaviour>`; a vector-driven test is `<unit>_vectors`; no two tracks use the same unit prefix (the prefixes are listed in §1). A test that needs gitignored data (`golden/`, `ref/`, `tape/`) skips with the message `missing <path>; generate it with: <command>`. A stale reference is a FAIL, never a skip (SPEC 5.8.5). Every gate treats exit 77 as a failure (the loader gate does the same, `gate.sh:162`).

### 2.4 Vendored chelper set (P1; sha256 from F1 §D.5 / F3 §1.2, equal on the laptop copy and the cluster clone at `2817b348e23c779b68ae5f27f2b9b9af8cfcf0da`)

Files copied unchanged into `host/third_party/klipper_chelper/`: `itersolve.c itersolve.h trapq.c trapq.h stepcompress.c stepcompress.h kin_cartesian.c kin_extruder.c kin_shaper.c trdispatch.c msgblock.c msgblock.h list.h compiler.h serialqueue.h pyhelper.h pollreactor.h`, plus `COPYING` (GPLv3, only in the full clone `/shared/home/hpc/ratos-esp/skr2fw/klipper-src/COPYING`, sha256 `3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986`). `MANIFEST.sha256` lists `<sha256>  <file>` for each of the 17 files plus `COPYING`. Not compiled: `serialqueue.c`, `pollreactor.c`, `pyhelper.c`, the other `kin_*.c` (not copied in plan 1; copying them is allowed later but they would need manifest lines). Guard 5.11-6: each `.c` keeps its line `This file may be distributed under the terms of the GNU GPLv3 license.`; the headers have no licence line (F3 §1.1), so `VENDORED.md` carries the licence statement for them. `serialqueue.h`, `pyhelper.h` and `pollreactor.h` are vendored only for declarations/constants (`PR_NEVER`, `trdispatch.c:13`).

---

## 3. C++ API (plan 1 headers, as declarations)

Style: `// SPDX-License-Identifier: GPL-3.0-only` first line, `#pragma once`, namespaces `ph::kc` (everything), `ph::kc::pynum`, `ph::kc::chelper`. No `float`, `long double`, `thread_local`, `unordered_*` in files that write channels, no wall-clock call outside `clock_real.cpp`. Headers other than `chelper.h`/`replay.h` are portable to the ESP (no `<iostream>`, no nlohmann, exceptions allowed on the PC only; the ESP exception decision is stage 4, open question Q3).

### 3.1 pynum and the vendored libm (P1)

`host/include/ph/kc/kc_libm.h` (C, `extern "C"`):

```c
double kc_fma(double x, double y, double z);                      // correctly rounded, round-to-nearest-even; vendored musl fma.c, renamed
double kc_pow_sse2(double x, double y);  double kc_exp_sse2(double x);  double kc_log_sse2(double x);
    // the vendored musl algorithm (ARM optimized-routines) untouched: no explicit fma. Must equal glibc 2.39's SSE2 variants bit for bit
    // (musl 1.2.6 measured equal over 14,000,000 results, F3 §3.4)
double kc_pow_fma(double x, double y);   double kc_exp_fma(double x);   double kc_log_fma(double x);
    // the same algorithm with kc_fma() at exactly the instruction sites of F3 §3.3 (pow 21, exp 9, log 23; of pow's 21, 3 are explicit
    // __builtin_fma in the source and 18 are GCC contractions); first-party file libm_fma.c. Must equal glibc 2.39's FMA variants
    // (the reference: jogewindows selects them, F3 §3.1) bit for bit
```

Libm vendoring (contract choice D11): musl `v1.2.6` from `https://git.musl-libc.org/git/musl` (licence MIT, `COPYRIGHT`), files `src/math/{pow,pow_data,exp,exp_data,log,log_data,fma}.c`, the `__math_*` helpers they call, and the internal headers they include (`libm.h`, `exp_data.h`, `log_data.h`, `pow_data.h`, and whatever `features.h`-style header the closure needs). The exact closure is taken at execution time from `git ls-tree` and a compile at the tag (F3 §5.1: names from memory, UNVERIFIED); `host/third_party/klipper_libm/MANIFEST.sha256` lists it. The plan fetches the tag and records the commit hash. Rename so the node's libm is never called: compile definitions on `ph_kc_libm`: `-Dpow=kc_musl_pow -Dexp=kc_musl_exp -Dlog=kc_musl_log -Dfma=kc_musl_fma` and `-D__math_<x>=kc_musl___math_<x>` for every `__math_*` helper in the closure; `kc_libm_glue.c` defines the four names `kc_fma`, `kc_pow_sse2`, `kc_exp_sse2`, `kc_log_sse2` as thin wrappers. Fallback if the musl internal headers need more than about 60 lines of compat shim: ARM optimized-routines `math/` (MIT OR Apache-2.0 WITH LLVM-exception) at a pinned commit (open question Q4). G1 decides which source reproduces glibc; nothing is assumed from reading.

`host/include/ph/kc/pynum.h`:

```cpp
namespace ph::kc::pynum {

enum class SumMode { Neumaier312, Naive311 };       // spec 5.7; Neumaier312 is the gate default
enum class LibmVariant { Fma, Sse2 };               // Fma = the reference (glibc 2.39 ifunc on a CPU with FMA)
struct Config {                                     // process-global, set once before use (kc_run option, test fixtures)
    LibmVariant libm = LibmVariant::Fma;
    SumMode sum = SumMode::Neumaier312;
    bool pow2_exact = true;                          // false = the "x**2 as x*x" sensitivity variant (SPEC 5.8.8)
};
Config& config();

class PyError : public std::runtime_error {          // thrown where CPython raises; kind and msg checked against CPython in the vectors
public:
    enum class Kind { ZeroDivision, Overflow, Value, Unsupported };
    PyError(Kind k, std::string msg);
    Kind kind() const;
};

// float ** float, CPython 3.12 float_pow ladder (F3 §6.2): special cases first, then libm pow(|x|, y) of the selected variant,
// negate for an odd integer exponent of a negative base. A negative base with a non-integer exponent throws Unsupported (Python returns complex).
double py_pow(double x, double y);
double py_pow2(double x);        // == py_pow(x, 2.0) bit for bit for every double. Fast path only when 1e-150 <= |x| <= 1e150 (F3 §3.5; otherwise py_pow): r = x*x; Dekker error e; if |e| < 0.45*ulp(r) return r, where ulp is the spacing on the side of the error (e < 0 ? r - nextafter(r,-INF) : nextafter(r,INF) - r); otherwise py_pow. No fma call. x*x when !config().pow2_exact.
double py_math_pow(double x, double y);   // math.pow: finite path equals libm pow; ValueError("math domain error") and OverflowError per CPython; UNVERIFIED beyond the finite path (F3 §6.2)
double py_exp(double x);         // math.exp: libm exp of the selected variant; OverflowError("math range error")
double py_log(double x);         // math.log(x), one argument; ValueError("math domain error") for x <= 0
double py_sqrt(double x);        // std::sqrt (correctly rounded); ValueError for x < 0

double py_sum(const double* v, size_t n, SumMode mode);     // sum(list_of_floats), start = int 0: first element added as 0 + x (-0.0 becomes 0.0),
double py_sum(const double* v, size_t n);                   // then the exact model of F3 §6.1 (Neumaier312) or the naive left fold (Naive311); second overload uses config().sum
double py_sum(const std::vector<double>& v);
double py_round(double x, int ndigits);                     // round(x, n) -> float; n > 323 returns x, n < -308 returns 0.0*x; 0 <= n <= 323 via
                                                            // std::to_chars(fixed, n) then correctly rounded strtod; n < 0 exact decimal path; OverflowError("rounded value too large to represent")
double py_div(double a, double b);                          // a / b; ZeroDivision when b == 0
double py_floordiv(double a, double b);                     // a // b (port of float_divmod, F3 §7); ZeroDivision when b == 0
double py_mod(double a, double b);                          // a % b
double py_min(double a, double b);                          // first argument wins ties; NaN as Python (F3 §6.4)
double py_max(double a, double b);
double py_fma(double x, double y, double z);                // = kc_fma
int64_t py_int(double x);                                   // int(x): truncation; OverflowError for inf, Value for nan; |x| < 2^63 else Overflow
int64_t py_floordiv_i(int64_t a, int64_t b);                // Python integer // and %, floor semantics, ZeroDivision
int64_t py_mod_i(int64_t a, int64_t b);
}  // namespace ph::kc::pynum
```

Exception message texts are not fixed here: the vectors (§4.7) are generated by CPython 3.12.3 and carry `kind` and `msg`; the tests compare both. `ph::gc::py_float`, `py_float_repr`, `py_int`, `py_int_repr` (`H/include/ph/gcode_rt/py_num.h:14-21`) are reused later by linking `ph_cfg`; plan 1 does not link it.

The glibc dependency: `kc_*_fma` depend on `kc_fma` only. On the PC `kc_fma` is the vendored musl software `fma` (needs `<fenv.h>`: `fegetround`, `feclearexcept`, `fetestexcept`, `feraiseexcept`; present on glibc and musl; the ESP's newlib `fma` is two roundings, F3 §4.1, so the ESP gets its own `kc_fma` in stage 4).

### 3.2 PyVlq, dictionary, command encoder (P1)

`host/include/ph/kc/pyvlq.h`:

```cpp
namespace ph::kc {
enum class PT { U32, I32, U16, I16, Byte, Str, ProgmemBuf, Buf };       // msgproto.py:37-95; Str = %s, ProgmemBuf = %.*s, Buf = %*s
struct PyVlq {
    static int max_length(PT t);                                         // 5,5,3,3,2,64,64,64 (msgproto.py:37-62, 70-92)
    // Line-by-line port of PT_uint32.encode (K/msgproto.py:41-50). All integer PTs share it (the subclasses inherit encode); no range check,
    // the shifts run on the full 64-bit value so a clock above 2^32 puts bits 28-34 into the first byte (SPEC 5.4.4).
    static void encode(std::vector<uint8_t>& out, int64_t v);
    static void encode(std::vector<uint8_t>& out, PT t, int64_t v);     // t must be an integer PT; Str types use encode_string
    static void encode_string(std::vector<uint8_t>& out, const uint8_t* p, size_t n);   // length byte + bytes (PT_string.encode)
    // Port of PT_uint32.parse (msgproto.py:51-62): unsigned PTs return v & 0xffffffff (this masking is why decoded text is lossy, F2 §0.7).
    static bool decode(const uint8_t* buf, size_t len, size_t& pos, bool is_signed, int64_t& out);
};
}
```

`host/include/ph/kc/dictionary.h` (built from the dictionary JSON text, not from `MsgProto`, which cannot decode commands and truncates VLQ to 32 bits, F1 §0.10):

```cpp
namespace ph::kc {
struct MsgParam { std::string name; PT type; std::string enum_name; /* empty if not enumerated (msgproto.py lookup_params: name == enum or ends with '_'+enum) */ };
struct MsgDef {
    int id; std::string name; std::string format;          // format = the dictionary key, e.g. "queue_step oid=%c interval=%u count=%hu add=%hi"
    enum class Kind { Command, Response, Output } kind;
    std::vector<MsgParam> params; std::vector<uint8_t> id_bytes;   // msgid encoded with PyVlq (msgid_parser = PT_int32)
};
class Dictionary {
public:
    bool load_json(std::string_view json, std::string* err);       // the dictionary file bytes (plain JSON, not zlib); includes the two DefaultMessages (msgproto.py:9-12)
    const MsgDef* by_id(int id) const;   const MsgDef* by_name(std::string_view name) const;   const MsgDef* by_format(std::string_view format) const;
    bool enum_value(std::string_view enum_name, std::string_view key, int64_t& out) const;   // ranges "PA0":[0,16] expanded as fill_enumerations (msgproto.py:356-376)
    bool enum_key(std::string_view enum_name, int64_t value, std::string& out) const;        // reverse; unknown values decode as "?%d"
    bool config_num(std::string_view name, double& out) const;     // CLOCK_FREQ, STEPPER_BOTH_EDGE, ...
    const std::string& version() const;
    size_t command_count() const;  size_t response_count() const;   // exactly the number of keys of the file's `commands` and `responses` objects (identify and identify_response are already keys)
};
}
```

`host/include/ph/kc/cmdenc.h`:

```cpp
namespace ph::kc {
struct CmdValue {                                    // one argument
    enum class K { Int, Str, Bytes } k = K::Int;
    int64_t i = 0;                                   // Python int (64-bit exact)
    std::string s;                                   // enumeration key ("PB5") for enumerated params, or text for %s
    std::vector<uint8_t> b;                          // %.*s / %*s buffers
    static CmdValue Int(int64_t v); static CmdValue Str(std::string v); static CmdValue Bytes(std::vector<uint8_t> v);
};
class CommandEncoder {
public:
    explicit CommandEncoder(const Dictionary& d);
    const MsgDef* lookup_command(std::string_view msgformat, std::string* err) const;   // MessageParser.lookup_command (msgproto.py:309-318): name known and format string identical, else the Klipper error text
    bool encode(const MsgDef& m, const std::vector<CmdValue>& positional, std::vector<uint8_t>& out, std::string* err) const;         // MessageFormat.encode (msgproto.py:171-175)
    bool encode_by_name(std::string_view name, const std::vector<std::pair<std::string, CmdValue>>& named, std::vector<uint8_t>& out, std::string* err) const;   // :176-180
    bool create_command(std::string_view text, std::vector<uint8_t>& out, std::string* err) const;    // MessageParser.create_command (:324-355): "name k=v ...", ints int(value, 0), buffers hex, enumerations by key
};
struct DecodedMsg { const MsgDef* def; std::vector<std::pair<std::string, CmdValue>> args; };   // ints masked to 32 bits for unsigned PTs, as parse does
bool decode_payload(const Dictionary& d, const uint8_t* p, size_t n, DecodedMsg& out, std::string* err);   // one message, no frame
std::string format_text(const DecodedMsg& m);        // equal to MessageFormat.format_params (msgproto.py:188-194): "name k=v k=v", strings by Python repr
}
```

The text form is what `kc_cmp` prints in diffs and what `kc_chan.py` derives with its own stdlib decoder of the dictionary (no Klipper import; the independence is what P1's `replay_cmdtext_vectors` relies on); P1's `replay_cmdtext_vectors` test (renamed so it runs in G2 with P0's reference files, not in G1) requires, for every message of W1 (after P0 merged), equality with the reference `text` for `py:false` records and, for `py:true` records (whose reference arguments are 64-bit Python ints), equality with the text rebuilt from the record's `args` with each unsigned-PT argument reduced modulo 2^32 and every buffer argument written as its hex string (amendment 73); decoded text of an unsigned PT is its 32-bit masked value, `%c` included, and only `%i` and `%hi` print signed.

### 3.3 Time, fibers, reactor, poller, feed (P2)

`host/include/ph/kc/clock.h`:

```cpp
namespace ph::kc {
constexpr double kNow = 0.0, kNever = 9999999999999999.0;    // defined here (feed.h needs kNever before Reactor exists); static_assert(kNever == 1e16); reactor.h includes clock.h
class Clock { public: virtual ~Clock(); virtual double monotonic() = 0; virtual void advance(double seconds) = 0; };
class VirtualClock : public Clock {                  // now starts at t0; advance: now = now + s (a double add, never a multiply by 0.001)
public: explicit VirtualClock(double t0 = 0.0); double monotonic() override; void advance(double s) override; void advance_to(double t);   // advance_to: now = max(now, t)
};
class RealClock : public Clock {                     // clock_real.cpp only; PC steady clock, ESP clock in stage 4; advance() is a no-op
public: RealClock(); double monotonic() override; void advance(double) override;
};
}
```

`host/include/ph/kc/fiber.h` (implementable by FreeRTOS tasks with a baton later; F4 §6):

```cpp
namespace ph::kc {
class Timer;                                         // defined in reactor.h
struct FiberKilled {};                               // thrown into a killed fiber's pending switch_to; deliberately not a std::exception (F4 §2.8.3)
class Fiber {
public:
    struct Options { size_t stack_bytes = 256 * 1024; const char* name = "fiber"; void* stack_memory = nullptr; int core = -1; };  // last two reserved for FreeRTOS static creation
    using Entry = std::function<void()>;
    static std::unique_ptr<Fiber> create(Entry entry);                     // forwards Options{}; not started until the first switch_to (amendment 74: no `= {}` default argument, CWG 1397)
    static std::unique_ptr<Fiber> create(Entry entry, Options opt);        // stack size is set when the thread is created (musl default is 128 KiB)
    static Fiber* current();                          // the calling thread's fiber; the thread that first calls it is adopted as the root fiber
    double switch_to(double value);                   // run this fiber, handing it `value`; returns the value the next switch back into the caller carries.
                                                      // First switch into a new fiber starts Entry (value ignored). Only the baton holder may call it.
    Fiber* parent() const;  void set_parent(Fiber* p);
    bool started() const;   bool dead() const;
    void kill();                                      // resume with a kill flag so the pending switch_to throws FiberKilled and RAII destructors run; no-op if not started or dead
    std::shared_ptr<Timer> timer;                     // the g.timer slot of reactor.py:62
    ~Fiber();                                         // only a dead or never-started fiber may be destroyed; a started, not dead fiber: std::terminate
};
// Exception that escapes Entry is stored and rethrown in the parent's pending switch_to (greenlet semantics, K/klippy.py:176-188).
// create() records Fiber::current() as parent; switch_to on a dead fiber throws std::logic_error. Reactor::~Reactor calls finalize(); register_async_callback and async_complete before the first run() throw std::logic_error and queue nothing.
}
```

Backend: `fiber_thread.cpp`, one `pthread` per fiber, a baton (mutex plus condition variable), exactly one runnable at a time. Exception state is per thread, so no `__cxa_eh_globals` swapping is needed (F4 §5.4). ASan/UBSan clean on glibc x86-64, glibc aarch64 and musl; TSan clean on glibc x86-64 (jogelab-vm) and aarch64 (macstudio), TSan could not start in the jogewindows sandbox (F4 §5.2). Measured switch pair 3 to 24 microseconds (F4 §5.3). No ucontext backend in plan 1.

`host/include/ph/kc/poller.h`:

```cpp
namespace ph::kc {
using FdId = int;
constexpr FdId kAsyncFd = -2;                        // reserved: the reactor's async-callback wake (reactor.py:196-200)
struct PollEvent { FdId fd; bool in; bool out; bool hup; };
class Poller {
public:
    virtual ~Poller();
    virtual void add(FdId fd, bool in, bool out) = 0;      // POLLIN|POLLHUP always implied for readers (reactor.py:315-321)
    virtual void modify(FdId fd, bool in, bool out) = 0;
    virtual void remove(FdId fd) = 0;
    virtual void wait(int timeout_ms, std::vector<PollEvent>& out) = 0;   // appends events; timeout_ms == 0 never advances a virtual clock; a virtual poller may advance it
    virtual void wake() = 0;                              // thread-safe; the next wait() reports kAsyncFd
};
class VirtualPoller : public Poller {                // rules of "VTB" below
public: VirtualPoller(VirtualClock& clock, class Feed* feed, FdId feed_fd);
    void set_feed_rounding_ms(bool on);   // default false = exact arrival; true = now = now + ceil((a - now) * 1000.) / 1000.0 (VTB 3)
    // tracks add/modify/remove like select.poll: the feed fd is reported only while registered with `in`, but time still advances to the arrival when it is not;
    // the reported event is {feed_fd, in = feed->readable(now), out = false, hup = feed->at_eof(now)}
};
class RealPoller : public Poller { /* poller_real.cpp: condition variable on the PC; ESP queue with timeout in stage 4 */ };
}
```

**VTB rules (contract choice D8/D9; identical in `kc_ref` `VPoll` and `VirtualPoller::wait`).** `ms` is already `int(ceil(timeout * 1000.))` computed by the reactor (`K/reactor.py:342`):

1. If `kAsyncFd` is pending (a `wake()` since the last wait) or the feed fd is readable now (data arrived at or before `now`, or EOF reached) and is registered with `in` (like `select.poll`, an unregistered fd is never reported, it stays readable; `GCodeIO` unregisters the G-code fd at 20 or more pending commands, `gcode.py:442,454`), return those events with no time passing.
2. Else if `ms <= 0` return nothing.
3. Else `end = now + ms / 1000.0` (a division, F4 §2.1). If the feed has an arrival `a` with `now < a <= end`: `now = a` (exact, no rounding; `--feed-rounding ms` uses `now = now + ceil((a - now) * 1000.) / 1000.0` instead), report the feed fd if it is registered with `in` (otherwise report nothing: the clock has advanced to the arrival either way), return. Else `now = end`, return nothing.
4. The first dispatch iteration polls with `ms = 0` (`busy` true, `K/reactor.py:264-265`); every pass of `_check_timers` is followed by a zero-timeout poll (F4 §2.3). A literal port reproduces both without special code.
5. The clock starts at 0.0 when `run()` starts; `klippy:ready` happens at 0.0 because file-mode connect has no pause (F2 §5.2; the audit of every connect handler for pauses is UNVERIFIED, F4 §7.2.5). `ready_t0` = the clock value at the ready event.
6. Cost charge (default 0): `cpu_per_gcode_command_ms`: `clock.advance(cost_ms / 1000.0)` once per SOURCE line (amendment 83b), macro-produced lines included, immediately before the handler runs (SPEC 5.3.3 charges it in `GCodeDispatch._process_commands`; `kc_ref` charges it in the same dispatch-site wrapper that counts GLINE, §4.1). `GCodeCommand` objects built outside dispatch (`create_gcode_command` in bed_mesh and probe) charge nothing. `cpu_per_1000_steps_ms`: after each `itersolve_generate_steps` call that returns n steps, `clock.advance(fabs(n) * (cost_ms / 1000.0) / 1000.0)` (no remainder carry); INERT as built (amendment 90): the vendored `itersolve_generate_steps` returns 0 or an error code, never a step count, so n is never positive and this knob charges nothing; it must stay 0. Both are `Clock::advance`; `RealClock` ignores them. Plan 1 implements the first knob and tests it in P0/P2; the second is accepted and recorded but inert (amendment 90), and no plan-1 scenario sets it.

`host/include/ph/kc/feed.h`:

```cpp
namespace ph::kc {
struct FeedChunk { double at; std::string bytes; };           // at = seconds after t0
class Feed {                                                  // behaves like the pipe of F2 §2.4
public:
    Feed(double t0, std::vector<FeedChunk> chunks, double eof_at /* seconds after t0; kNever = no EOF */);
    bool readable(double now) const;                          // unread bytes exist whose chunk time <= t0 + at, or EOF reached
    bool at_eof(double now) const;                            // EOF time reached and no unread bytes
    size_t read(double now, uint8_t* buf, size_t cap);        // up to cap bytes of all arrived unread data (concatenating chunks like a pipe); 0 at EOF
    double next_arrival(double now) const;                    // earliest chunk or EOF time > now (absolute), or kNever
};
}
```

A chunk larger than 4,096 bytes is consumed by the caller in 4,096-byte reads (`K/gcode.py:413`), not split by the Feed. `t0 = ready_t0 + scenario.ready_to_feed`.

`host/include/ph/kc/reactor.h`:

```cpp
namespace ph::kc {
// kNow and kNever come from clock.h (F4 §2.1); H/include/ph/gcode_rt/host.h:25 has the same constant in ph::gc
using Value = std::variant<std::monostate, bool, int64_t, double, std::string>;   // None, bool, int, float, str (callback results)
class Timer { public: std::function<double(double)> callback; double waketime; };
using TimerPtr = std::shared_ptr<Timer>;
class Reactor;
class Completion {                                            // ReactorCompletion (reactor.py:18-38)
public:
    explicit Completion(Reactor& r);
    bool test() const;                                        // a separate flag: None is a valid result
    void complete(Value result);                              // second call overwrites (T09); wakes waiters with update_timer(NOW): they run in the order of their pause-timer slots, call order only until a fiber re-pauses into its old slot (amendment 91)
    Value wait(double waketime = kNever, Value waketime_result = {});   // PRIMITIVE 2; waketime is absolute; returns the result without pausing if already complete
};
class Mutex {                                                 // ReactorMutex (reactor.py:65-92): no owner, FIFO, next_pending hand-off, lock stays held across a hand-off
public:
    explicit Mutex(Reactor& r, bool locked = false);
    bool test() const; void lock(); void unlock();            // PRIMITIVE 3
    class Guard { public: explicit Guard(Mutex& m); ~Guard(); Guard(const Guard&) = delete; };
};
class Reactor {
public:
    using TimerFn = std::function<double(double eventtime)>;
    using CallbackFn = std::function<Value(double eventtime)>;
    using FdHandlePtr = std::shared_ptr<struct FdHandle>;
    Reactor(Clock& clock, Poller& poller, Fiber::Options fopt = {});
    ~Reactor();
    double monotonic();
    TimerPtr register_timer(TimerFn fn, double waketime = kNever);   // copy-on-write timer vector; appends; next_timer = min(next_timer, waketime)
    void unregister_timer(const TimerPtr& t);                        // waketime = kNever first; throws std::logic_error if not registered (Python ValueError)
    void update_timer(const TimerPtr& t, double waketime);           // waketime set, next_timer = min(...); legal on an unregistered timer
    std::shared_ptr<Completion> completion();
    std::shared_ptr<Completion> register_callback(CallbackFn fn, double waketime = kNow);   // ReactorCallback: slot fixed at registration
    void register_async_callback(CallbackFn fn, double waketime = kNow);                    // any thread; slot taken at drain time
    void async_complete(std::shared_ptr<Completion> c, Value result);                       // any thread
    std::shared_ptr<Mutex> mutex(bool is_locked = false);
    double pause(double waketime);                                   // PRIMITIVE 1; returns the eventtime of the pass that woke it (T05)
    FdHandlePtr register_fd(FdId fd, std::function<void(double)> read_cb, std::function<void(double)> write_cb = {});
    void unregister_fd(const FdHandlePtr& h);
    void set_fd_wake(const FdHandlePtr& h, bool readable, bool writeable);
    void run();  void end();  void finalize();                       // run() returns when the current dispatch fiber ends; end() only clears the process flag
    // debug accessors used by the G3 trace (STATE and ORDER lines)
    size_t timer_count() const;  double next_timer() const;  size_t free_fiber_count() const;  size_t fiber_count() const;
    void for_each_timer(const std::function<void(const TimerPtr&, bool is_pause_timer)>& f) const;
    // the cap of the trace interpreter and of any runaway test: refuse to create a fiber while fiber_count() >= cap (default 64, Q11; the trace interpreter uses 16; `fiber_count()` counts every fiber of the list, which only shrinks at finalize); throws FiberCapExceeded
    void set_fiber_cap(size_t cap);
};
struct FiberCapExceeded : std::runtime_error { using std::runtime_error::runtime_error; FiberCapExceeded() : std::runtime_error("fiber cap exceeded") {} };   // amendment 74
}
```

The reactor is a literal port of `K/reactor.py:94-308` (SelectReactor methods) and the PollReactor loop and fd methods `309-358`; the Select and Epoll loops are not ported (broken as shipped, F4 §2.6). `gc_checking` is not ported. `finalize()` kills every fiber in `all_fibers_` and ignores exceptions (`reactor.py:295-307`). A second `Reactor::run()` creates a fresh dispatch fiber (`reactor.py:286-292`; `klippy.py:176-188` relies on it, T13).

All blocking in the core goes through exactly `Reactor::pause`, `Completion::wait`, `Mutex::lock` (guard 5.11-8).

### 3.4 McuMsg, McuSink, RecordingSink (P1)

`host/include/ph/kc/mcu_msg.h`:

```cpp
namespace ph::kc {
struct McuMsg {                                      // SPEC 5.4.3
    uint32_t cq = 0;                                 // command-queue id, dense in allocation order (default queue 0); numbering is not part of the pass rule
    uint64_t min_clock = 0, req_clock = 0;           // for batch (S) messages the values at serialqueue_send_batch time (after steppersync_flush rewrote min_clock and the shim clamped it); for a from_python message the values of the `serialqueue_send` call BEFORE the clamp (the reference M record takes them from the pre-clamp tape row, SPEC P3; W1's trsync_start/set_timeout/endstop_home pass reqclock above 2^31 with minclock 0)
    uint64_t notify_id = 0;
    std::vector<uint8_t> bytes;                      // msgid VLQ + argument VLQs, no frame (P1 payload)
    std::string text;                                // optional decoded text; empty until requested
    bool from_python = true;                         // false for messages created by the vendored C and sent through send_batch
};
class McuSink {
public:
    virtual ~McuSink();
    virtual uint32_t alloc_command_queue() = 0;
    virtual void send(const McuMsg& m) = 0;                                              // serialqueue_send semantics
    virtual void send_batch(uint32_t cq, const McuMsg* msgs, size_t n) = 0;              // one steppersync_flush; list order kept
    virtual void send_one(uint32_t cq, const McuMsg& m) = 0;
    virtual void set_clock_est(double est_freq, double conv_time, uint64_t conv_clock, uint64_t last_clock) = 0;
    virtual bool is_fileoutput() const = 0;
};
class RecordingSink : public McuSink {               // PC; appends per arrival, never reorders across queues; the stage-4 sink is SerialQueueLite
public:
    explicit RecordingSink(bool fileoutput = true);
    void mark_ready();                               // the phase marker at klippy:ready: later messages have phase 'R'
    struct Rec { McuMsg msg; char phase; /* 'C' or 'R' */ int64_t case_id = -1; };
    void set_case(int64_t k);                        // later records carry case_id k; write_m_jsonl emits "case":k right after "i" when case_id >= 0
    const std::vector<Rec>& records() const;
    // McuSink overrides ...
};
}
```

### 3.5 Shim and chelper facade (P1)

`host/src/kc/shim/kc_shim.h` (C; included by `kc_shim.c` and `chelper.cpp`; this file and `kc_shim.c` are the only shim files). The shim defines, with the exact vendored signatures, the nine project symbols the eight vendored files leave undefined (measured with `nm -u`, F3 §1.3, F1 §D.5): `errorf`, `report_errno`, `serialqueue_alloc_commandqueue`, `serialqueue_free_commandqueue`, `serialqueue_send_batch`, `serialqueue_send_one`, `serialqueue_get_clock_est`, `serialqueue_add_fastreader`, `serialqueue_rm_fastreader` (signatures: `K/chelper/serialqueue.h:30-47`, `pyhelper.h:8-9`), plus the two the facade calls like Python does: `serialqueue_send` and `serialqueue_set_clock_est`. It does **not** define `get_monotonic`, `fill_time`, `dump_string`, `serialqueue_alloc/exit/free/pull/...` (no vendored file references them; the spec's "`get_monotonic` returning the Clock" is dropped, F3 §1.4). Semantics copied from `serialqueue.c:733-837` (F3 §1.4): `serialqueue_free_commandqueue` never calls `errorf("Memory leak! ...")` (the shim's `struct command_queue` is `{uint32_t id}` and messages go to the sink at once, so a queue is never non-empty; the branch of `serialqueue.c` cannot occur); `serialqueue_send` calls the sink with `is_batch_member=0` and hands it the unclamped `min_clock`/`req_clock` of the call (the SHIM's path runs `message_fill` and a private no-clamp delivery, not `send_batch`, on purpose: the real `serialqueue_send` is `message_fill` plus `serialqueue_send_one` and so clamps, `serialqueue.c:827-836`, but the reference M record carries the pre-clamp tape values, amendment 31, and the real-time sink must apply the clamp itself when it schedules the message, amendment 92); `send_batch` and C-called `send_one` call it with 1; `send_batch` clamps `min_clock` to `req_clock - 2^31` when `min_clock + 2^31 < req_clock && req_clock != BACKGROUND_PRIORITY_CLOCK`, returns without queueing if the summed `len` is 0, otherwise delivers the messages in list order; `send_one` wraps one message (a C-called `send_one` goes through the clamping `send_batch` path, `serialqueue.c:814-837`); the shim's `serialqueue_send` is not its `send_one`: it is the no-clamp delivery stated above (the real `serialqueue_send` is `send_one`, amendment 92).

```c
struct serialqueue;  struct command_queue;  struct queue_message;
typedef void (*kc_shim_sink_fn)(void* user, struct serialqueue* sq, struct command_queue* cq, const struct queue_message* qm, int is_batch_member);
struct serialqueue* kc_shim_sq_new(kc_shim_sink_fn fn, void* user);        // replaces serialqueue_alloc; owns struct serialqueue{ fn, user, clock_estimate ce, fastreader list }
void     kc_shim_sq_free(struct serialqueue* sq);
void     kc_shim_reset_ids(void);                                           // command-queue ids restart at 0 (process-global counter; PC tests only)
uint32_t kc_shim_cq_id(const struct command_queue* cq);
void     kc_shim_set_log_hook(void (*fn)(void* user, const char* line), void* user);   // errorf text goes here; kc_shim_error_count() counts calls
uint32_t kc_shim_error_count(void);
void     kc_shim_batch_boundary_hook(void (*fn)(void* user), void* user);   // called after the last message of each send_batch (for D_batch of the digest); ONE process-global slot: a second call replaces the first (SinkQueue registers one static thunk, amendment 66)
uint32_t kc_shim_fastreader_count(const struct serialqueue* sq);                    // length of the fastreader list (add_fastreader appends, rm_fastreader removes); for the shim test only (amendment 69)
```

The sink function is called once per message in list order, after the clamp, and the shim frees the message (`message_free`) after the call returns. `struct command_queue` is `{ uint32_t id; }` (the real one is private to `serialqueue.c:26-70`).

`host/include/ph/kc/chelper.h` (opaque types only; thin RAII wrappers with the signatures of `K/chelper/__init__.py:32-170`):

```cpp
struct trapq; struct stepcompress; struct steppersync; struct stepper_kinematics; struct trdispatch; struct trdispatch_mcu; struct serialqueue; struct command_queue;
namespace ph::kc::chelper {
struct PullMove { double print_time, move_t, start_v, accel, start_x, start_y, start_z, x_r, y_r, z_r; };
struct PullHistorySteps { uint64_t first_clock, last_clock; int64_t start_position; int step_count, interval, add; };
void set_error_hook(std::function<void(const std::string&)> f);   // errorf text; error_count() counts calls (a nonzero count after a replay is a failure unless the caller expects it)
uint32_t error_count();

class SinkQueue {                                                  // adapts the shim's per-message callback to McuSink
public:
    explicit SinkQueue(McuSink& s);  ~SinkQueue();  ::serialqueue* raw();
    ::command_queue* alloc_command_queue();  void free_command_queue(::command_queue*);
    // creates the queue with kc_shim_sq_new, converts each queue_message to McuMsg (cq = kc_shim_cq_id, from_python = !is_batch_member),
    // collects batch members and calls McuSink::send_batch at the boundary hook, other messages McuSink::send / send_one
    // several SinkQueues may be alive over one McuSink: the boundary thunk and the command_queue*-to-sink-id map are process-global (amendment 66)
};
class Trapq {                                                      // non-copyable, movable; frees in the destructor
public:
    Trapq();  ~Trapq();  ::trapq* raw();
    void append(double print_time, double accel_t, double cruise_t, double decel_t, double start_x, double start_y, double start_z,
                double axes_r_x, double axes_r_y, double axes_r_z, double start_v, double cruise_v, double accel);
    void finalize_moves(double print_time, double clear_history_time);
    void set_position(double print_time, double x, double y, double z);
    int extract_old(PullMove* p, int max, double start_time, double end_time);
};
class StepCompress {
public:
    explicit StepCompress(uint32_t oid);  ~StepCompress();  ::stepcompress* raw();
    void fill(uint32_t max_error, int32_t queue_step_msgtag, int32_t set_next_step_dir_msgtag);
    void set_invert_sdir(uint32_t invert_sdir);
    int reset(uint64_t last_step_clock);
    int set_last_position(uint64_t clock, int64_t last_position);
    int64_t find_past_position(uint64_t clock);
    int queue_msg(const uint32_t* data, int len);
    int queue_mq_msg(uint64_t req_clock, const uint32_t* data, int len);
    int extract_old(PullHistorySteps* p, int max, uint64_t start_clock, uint64_t end_clock);
};
class StepperKinematics {
public:
    static StepperKinematics cartesian(char axis);                // cartesian_stepper_alloc
    static StepperKinematics extruder();                          // extruder_stepper_alloc, freed with extruder_stepper_free
    static StepperKinematics input_shaper();                      // input_shaper_alloc
    StepperKinematics(StepperKinematics&&);  ~StepperKinematics();  ::stepper_kinematics* raw();
    void set_trapq(Trapq* tq);  void set_stepcompress(StepCompress* sc, double step_dist);
    int32_t generate_steps(double flush_time);  double check_active(double flush_time);  int32_t is_active_axis(char axis);
    double calc_position_from_coord(double x, double y, double z);  void set_position(double x, double y, double z);  double commanded_pos();
    void set_pressure_advance(double print_time, double pressure_advance, double smooth_time);    // extruder only
    int set_sk(StepperKinematics& orig);  int set_shaper_params(char axis, int n, const double* a, const double* t);  double step_generation_window();   // input shaper only
};
class StepperSync {
public:
    StepperSync(::serialqueue* sq, const std::vector<StepCompress*>& scs, int move_num);  ~StepperSync();
    void set_time(double time_offset, double mcu_freq);
    int flush(uint64_t move_clock, uint64_t clear_history_clock);
};
class TrDispatch {
public:
    TrDispatch();  ~TrDispatch();
    struct Mcu { ::trdispatch_mcu* raw; };
    Mcu mcu_alloc(::serialqueue* sq, ::command_queue* cq, uint32_t trsync_oid, uint32_t set_timeout_msgtag, uint32_t trigger_msgtag, uint32_t state_msgtag);
    void mcu_setup(Mcu m, uint64_t last_status_clock, uint64_t expire_clock, uint64_t expire_ticks, uint64_t min_extend_ticks);
    void start(uint32_t dispatch_reason);  void stop();
};
}
```

Destruction order is the caller's job (a kinematics object references its trapq and stepcompress; free it first). Kinematics objects other than the three above are not vendored in plan 1.

### 3.6 Replay driver, digest, SHA-256, M writer (P1)

`host/include/ph/kc/chan_m.h`:

```cpp
namespace ph::kc {
struct MRec {                                        // one M-channel record, §4.2
    int64_t i; int64_t case_id = 0; int64_t q; bool q_null; char phase; bool py; std::string name; std::string bytes_hex;
    std::vector<std::pair<std::string, std::string>> args_json;   // argument name and its JSON value text (integer or string)
    bool has_min = false, has_req = false; uint64_t min_clock = 0, req_clock = 0; uint64_t notify_id = 0;
};
void write_m_jsonl(std::FILE* f, const RecordingSink& sink, const Dictionary& d);   // raw records in arrival order; no class, no canonical reorder
bool read_m_jsonl(std::istream& in, std::vector<MRec>& out, std::string* err);
}
```

`host/include/ph/kc/sha256.h`: `struct Sha256 { void update(const void*, size_t); void final(uint8_t out[32]); };` and `std::string sha256_hex(const void*, size_t)`; dependency-free (the loader's `cfgt::sha256` lives in a test library the guard does not allow, F1 §B.3).

`host/include/ph/kc/digest.h`:

```cpp
namespace ph::kc {
// Hooked at serialqueue_send_batch (stepcompress.c:823); records of messages passed to send_batch only (class S), in call order and list order.
struct Digest {
    void add(const McuMsg& m);                       // D_pay: [len:1][payload]; D_full: [len:1][payload][min_clock:8 LE][req_clock:8 LE]
    void end_batch();                                // D_batch: D_pay stream plus one byte 0xFF after each send_batch call
    void set_tags(int32_t queue_step_msgid, int32_t set_next_step_dir_msgid);   // taken from the stepcompress_fill row; add() then counts queue_step, set_next_step_dir and steps
    void reset();                                    // start the next case
    uint64_t msgs = 0, queue_step = 0, set_next_step_dir = 0, steps = 0;   // steps = sum of |count| of queue_step
    std::string d_pay_hex() const; std::string d_full_hex() const; std::string d_batch_hex() const;   // SHA-256, lowercase hex
};
}
```

`host/include/ph/kc/replay.h`:

```cpp
namespace ph::kc {
struct ReplayOptions { bool allow_errorf = false;
    std::string dict_sha256_hex;                                          // empty = no check; else must equal the tape header's dict_sha256 (SHA-256 of the dictionary FILE bytes), else exit code 4 `dict_sha256 differs` (amendment 70)
    std::function<void(int64_t case_id, const Digest&)> on_case_done; };   // called at every CASE row (for the case that ends) and at tape end, then Digest::reset(); a tape without CASE rows is case 0
struct ReplayResult { bool ok; int exit_code; std::string error; uint64_t rows; uint32_t errorf_count; };   // errorf_count = shim error counter after the replay minus its value before it (amendment 69)
// Executes tape T rows (§4.1) in order against the vendored code through the shim: handles by (struct name, ordinal); object tables per CASE;
// serialqueue_send rows go to the sink as from_python=true; steppersync_flush batches go to the sink as from_python=false.
// Rows for functions outside the replay set of §4.1 (extract_old, get_stats, pull, other kinematics) return exit code 3.
ReplayResult replay_tape(std::istream& tape, RecordingSink& sink, Digest* digest, const ReplayOptions& opt);
}
```

---

## 4. File formats

All JSON-lines files are UTF-8, `\n` line ends, one object per line, keys in the order written below, no insignificant spaces (`separators=(',',':')`), `ensure_ascii` true. Integers are JSON integers (exact to 2^64-1). Doubles never appear as JSON numbers: they are strings produced by Python `float.hex()` (`0x1.8000000000000p+1`, `-0x0.0p+0`, `inf`, `-inf`, `nan`); the C++ side writes the same text with `%a` normalised to that shape (a helper `hexfloat()` in `chan_m.cpp` and in `tapeproxy.py`; P1 tests that the two agree on 1e5 values).

### 4.1 Tape T (written by P0 `tapeproxy.py`, read by P1 `replay_tape`, packed by P10)

File: `host/test/kc/tape/<scenario-id>.tape.jsonl` (gi). Line 1 header, then rows with `n` = 0-based sequence over all rows after the header.

```json
{"tape":1,"klipper":"2817b348e23c779b68ae5f27f2b9b9af8cfcf0da","scenario":"w1","python":"3.12.3","dict_sha256":"<hex>"}
{"n":0,"t":"0x0.0p+0","fn":"serialqueue_alloc","a":[7,102,0],"r":"serialqueue:0"}
{"n":1,"t":"0x0.0p+0","fn":"trapq_append","a":["trapq:0","0x1.0000000000000p-2", ... 12 more doubles]}
{"n":900,"t":"0x1.8000000000000p+2","ev":"READY"}
{"n":901,"t":"0x1.8000000000000p+2","ev":"GLINE","i":0}
```

- The header holds exactly the five keys shown, in that order. `dict_sha256` is the SHA-256 of the bytes of the dictionary file the run used (the `klipper.dict` JSON, not a re-serialisation); `kc_replay` compares it with `kSkr2DictSha256Hex` (or the hash of its `--dict` file) and exits 4 on a difference unless `--allow-dict-mismatch` (amendment 70). The P1 twin writes the hash of the unmodified SKR2 dictionary bytes it reads from `skr2_dict.h` (equal to `kSkr2DictSha256Hex`).
- `t` = virtual clock (real clock in real mode) as a hex float at the moment of the call. Hex floats: writers emit only the canonical `float.hex()` form (13 hex digits, `0x1.8000000000000p+2`; zero is `0x0.0p+0` or `-0x0.0p+0` and a subnormal `0x0.0000000000001p-1022`, exactly as CPython prints them); readers accept any valid hex float. Examples elsewhere in this file may abbreviate and must be read that way.
- Call row: `fn` function name, `a` argument list, `r` return value (omitted for `void`).
- Event rows (`ev`): `READY` once (wrapper of `klippy.Printer._set_state` when the message is `message_ready`, `K/klippy.py:57-62, 160`, F2 §5.2); `GLINE` with `i` = global G-code command counter (every command dispatched, macro-produced lines included; equals the S-channel `i`; counted once per source line at the dispatch site (amendment 83b): the wrapper installed by `kc_ref` carries the attribute `kc_wrapped` and is never applied twice, so a handler that Klipper re-registers (the `rename_existing` path of gcode_macro unregisters the stored, already wrapped handler and registers it again) is not double counted); `DRAIN` (the exit barrier, F2 §3.3; no payload: the wall-clock wait is informational and goes to `meta.json` as `drain_waited_ms`, never into the tape, so three runs stay byte-identical; the barrier calls the raw, unproxied lib, so `serialqueue_get_stats` is never logged); `CASE` with `id` (twin files only: resets handle numbering; replay output records carry `case`).

Argument and return encoding is chosen by the **declared C type** (`ffi.typeof(fn).args/.result`), not by the Python type:

| C type | JSON |
|---|---|
| `int`, `int32_t`, `uint32_t`, `int64_t`, `uint64_t` | integer |
| `char` | integer (`ord`; cffi receives `b'x'`, logged as 120) |
| `double` | hex-float string (a Python int passed to a double parameter is converted with `float()` first) |
| `struct X *` | string `"<X>:<k>"`, `<X>` = struct name, `<k>` = 0-based ordinal of first appearance among handles of that struct name in this tape (or case); NULL = `null`; a handle is created when first seen as an argument or a return value |
| `uint8_t *` message plus length, `uint32_t *` data | array of integers (length given by the length argument) |
| `struct stepcompress **` (`steppersync_alloc` list) | array of handle strings |
| `double a[]`, `double t[]` (`input_shaper_set_shaper_params`) | array of hex-float strings, length `n` |
| output buffers (`char *buf`, `struct pull_* *`) | `{"buf":<capacity>}`; the call is recorded but not replayable |

Not logged: `free`, every `*_free` and `ffi.gc` destructor, `get_monotonic`, `set_python_logging_callback` (the proxy hands back the raw cffi function for these, F2 §2.5). Handle identity is the object address; the proxy fails the run if an allocation returns an address already in its table (address reuse after a free would alias two handles; F2's proxy never saw one on W1, UNVERIFIED for other scenarios). Handle kinds that occur: `serialqueue command_queue steppersync stepcompress stepper_kinematics trapq trdispatch trdispatch_mcu`.

**Function table** (canonical for P0 proxy, P1 replay, P10 pack; `KCP1` opcode = zero-based position in this list; "R" = replayable in plan 1):

| # | fn | args | ret | R |
|---|---|---|---|---|
| 0 | `serialqueue_alloc` | `int fd, char type, int client` | sq | yes (shim creates a `serialqueue` with the sink) |
| 1 | `serialqueue_exit` | `sq` | | yes (no-op) |
| 2 | `serialqueue_free` | `sq` | | yes |
| 3 | `serialqueue_alloc_commandqueue` | | cq | yes |
| 4 | `serialqueue_free_commandqueue` | `cq` | | yes |
| 5 | `serialqueue_send` | `sq, cq, u8[] msg, int len, u64 min, u64 req, u64 notify` | | yes |
| 6 | `serialqueue_set_clock_est` | `sq, double est_freq, double conv_time, u64 conv_clock, u64 last_clock` | | yes |
| 7 | `serialqueue_get_stats` | `sq, buf, int len` | | no |
| 8 | `steppersync_alloc` | `sq, sc[] list, int sc_num, int move_num` | ss | yes |
| 9 | `steppersync_free` | `ss` | | yes |
| 10 | `steppersync_set_time` | `ss, double time_offset, double mcu_freq` | | yes |
| 11 | `steppersync_flush` | `ss, u64 move_clock, u64 clear_history_clock` | int | yes |
| 12 | `stepcompress_alloc` | `u32 oid` | sc | yes |
| 13 | `stepcompress_fill` | `sc, u32 max_error, i32 queue_step_tag, i32 set_next_step_dir_tag` | | yes |
| 14 | `stepcompress_set_invert_sdir` | `sc, u32` | | yes |
| 15 | `stepcompress_free` | `sc` | | yes |
| 16 | `stepcompress_reset` | `sc, u64 last_step_clock` | int | yes |
| 17 | `stepcompress_set_last_position` | `sc, u64 clock, i64 last_position` | int | yes |
| 18 | `stepcompress_find_past_position` | `sc, u64 clock` | i64 | yes |
| 19 | `stepcompress_queue_msg` | `sc, u32[] data, int len` | int | yes |
| 20 | `stepcompress_queue_mq_msg` | `sc, u64 req_clock, u32[] data, int len` | int | yes |
| 21 | `stepcompress_extract_old` | `sc, buf, int max, u64 start, u64 end` | int | no |
| 22 | `itersolve_generate_steps` | `sk, double flush_time` | i32 | yes |
| 23 | `itersolve_check_active` | `sk, double flush_time` | double | yes |
| 24 | `itersolve_is_active_axis` | `sk, char axis` | i32 | yes |
| 25 | `itersolve_set_trapq` | `sk, tq` | | yes |
| 26 | `itersolve_set_stepcompress` | `sk, sc, double step_dist` | | yes |
| 27 | `itersolve_calc_position_from_coord` | `sk, double x, y, z` | double | yes |
| 28 | `itersolve_set_position` | `sk, double x, y, z` | | yes |
| 29 | `itersolve_get_commanded_pos` | `sk` | double | yes |
| 30 | `trapq_alloc` | | tq | yes |
| 31 | `trapq_free` | `tq` | | yes |
| 32 | `trapq_append` | `tq, 13 doubles (print_time, accel_t, cruise_t, decel_t, start x,y,z, axes_r x,y,z, start_v, cruise_v, accel)` | | yes |
| 33 | `trapq_finalize_moves` | `tq, double print_time, double clear_history_time` | | yes |
| 34 | `trapq_set_position` | `tq, double print_time, x, y, z` | | yes |
| 35 | `trapq_extract_old` | `tq, buf, int max, double start, double end` | int | no |
| 36 | `cartesian_stepper_alloc` | `char axis` | sk | yes |
| 37 | `extruder_stepper_alloc` | | sk | yes |
| 38 | `extruder_stepper_free` | `sk` | | yes |
| 39 | `extruder_set_pressure_advance` | `sk, double print_time, double pa, double smooth_time` | | yes |
| 40 | `input_shaper_alloc` | | sk | yes |
| 41 | `input_shaper_set_sk` | `sk, sk orig` | int | yes |
| 42 | `input_shaper_set_shaper_params` | `sk, char axis, int n, double[] a, double[] t` | int | yes |
| 43 | `input_shaper_get_step_generation_window` | `sk` | double | yes |
| 44 | `trdispatch_alloc` | | td | yes |
| 45 | `trdispatch_mcu_alloc` | `td, sq, cq, u32 trsync_oid, u32 set_timeout_tag, u32 trigger_tag, u32 state_tag` | tdm | yes |
| 46 | `trdispatch_mcu_setup` | `tdm, u64 last_status_clock, u64 expire_clock, u64 expire_ticks, u64 min_extend_ticks` | | yes |
| 47 | `trdispatch_start` | `td, u32 reason` | | yes |
| 48 | `trdispatch_stop` | `td` | | yes |

The 36 distinct functions logged on W1 (the F2 list has 37 names; `serialqueue_get_stats` is no longer logged, 15,335 call rows derived from F2's counts) are all in rows 0-48 (F2 §2.5). Any other function of the cdef (`corexy_stepper_alloc`, `delta_*`, `dual_carriage_*`, `serialqueue_pull`, ...) is logged if called and makes replay exit 3.

### 4.2 Channels M, M2, K, S, E (written by `kc_ref`, later by `kc_run`; read by `kc_cmp`)

A scenario output directory (reference: `host/test/kc/ref/<id>/`, other runs: `host/test/kc/out/<run>/<id>/`, both gi):

```
meta.json   m.jsonl   m2.jsonl   k.jsonl   s.jsonl   e.jsonl      (+ t.tape.jsonl copied from tape/ for reference runs)
```

**Producers write raw data; `kc_chan.py` derives the rest (D6).** `kc_chan.py normalise` reads a producer directory and writes the canonical form in place of `m.jsonl`.

Canonical key order of a normalised M record: `i,q,phase,py,name,bytes,args,min_clock,req_clock,notify_id,fo,cls,text` (then `case` when present); `text` = `name k=v ...`. `kc_ref` writes raw `m.jsonl` and `meta.class_sizes` (null until `kc_chan` runs); normalisation is a separate step (`kc_cmp normalise` / `kc_chan.py normalise`). The S record `i` is the GLINE counter taken when the dispatcher's handler is entered, one S record per source line (amendment 83b; blank and comment lines go to `cmd_default` and count).

**M record** (main MCU; `m2.jsonl` has the same schema for the `[mcu rpi]` transport):

```json
{"i":0,"q":0,"phase":"C","py":true,"name":"allocate_oids","bytes":"05..","args":[["count",29]],"min_clock":0,"req_clock":0,"notify_id":0}
{"i":4519,"q":null,"phase":"R","py":false,"name":"queue_step","bytes":"..","args":[["oid",8],["interval",12345],["count",4],["add",0]],"min_clock":null,"req_clock":null,"notify_id":null}
```

- `q`: integer queue id (reference: the `serialqueue_alloc_commandqueue` order of tape T; the steppersync queue is allocated inside C and never appears there, F2 §3.2, so reference S records have `null`; the core: dense ids from the shim). `phase`: `"C"` before the ready marker, `"R"` after. `py`: true if sent by Python through `serialqueue_send`, false if created by the vendored C and sent through `send_batch`. `bytes`: lowercase hex of the payload (msgid VLQ plus argument VLQs). `args`: ordered `[name, value]` pairs; for Python-originated messages the values are the Python ints captured by the `MessageFormat.encode/encode_by_name` hook (64-bit exact, F2 §3.4), enumerated parameters carry their key string; for C-originated messages they are decoded from the bytes (32-bit masked for unsigned types); a bytes-valued (`%*s`) argument is a lowercase hex string in `args` (JSON cannot hold bytes), and `kc_chan` prints it in `text` as that same hex string verbatim, not as the Python `repr` of `MessageFormat.format_params` (amendment 63). `min_clock`/`req_clock`: integers from the `serialqueue_send` row for Python messages; `null` for reference S records (a Python proxy cannot see them, F2 §0.6); the core and `kc_replay` fill them.
- Producers may write records in any cross-queue order. The canonical file (after `normalise`) is grouped by class in this order: `C`, `S`, `T<n>` ascending, `D<oid>` ascending, `X<oid>` ascending; within a class, arrival order; `i` is the index in that canonical file; a field `fo` keeps the producer's original position; `cls` is added. Class derivation is exactly SPEC 5.1's table: phase decides C; `queue_step`, `set_next_step_dir`, `reset_step_clock` are S; `trsync_start`, `trsync_set_timeout`, `trsync_trigger`, `stepper_stop_on_trigger` (by its `trsync_oid`) and `endstop_home` (the stop message has `trsync_oid=0`, so the endstop's trsync is learned from its first non-zero start message) are `T<trsync oid>`; other runtime commands are `D<oid>`; tmcuart and adxl345 are `X<oid>`.
- Multi-case files (twin tests) add `"case":<int>` to every record; a record without it is case 0.

**K record** (console transcript, both sides add an output handler through `gcode.register_output_handler`, SPEC 5.3.4): `{"i":<index>,"g":<G-code command counter when produced, -1 before the first>,"text":"<the string given to respond_raw, unmodified>"}`.

**S record** (after every G-code command, macro-produced lines included): `{"i":<command counter>,"cmd":"<first word, upper-cased>","status":{"<object>":{...}},"pt":<V>,"cpos":[<V>,<V>,<V>,<V>],"cfg":"<sha256 hex of the canonical JSON of configfile+fastconfig status>"}`. Value encoding `V`: float -> `{"f":"<hex-float>"}`; int -> JSON integer; bool, null, string as JSON; list/tuple/namedtuple -> array; dict -> object (key order not significant). `status` holds `get_status` of every object that has one, in `printer.objects` registration order. `pt` = `toolhead.print_time`, `cpos` = `toolhead.commanded_pos`. Plan 1 writes and compares S only reference-versus-reference.

**E record** (event and structure tape): one of
`{"i":k,"ev":"load_object","name":"<section>","module":"<module>","by":"<label or null>"}`,
`{"i":k,"ev":"timer","op":"register|unregister|update","owner":"<label>","wake":{"f":"<hex>"}}`,
`{"i":k,"ev":"event_handler","event":"klippy:connect","owner":"<label>"}`,
`{"i":k,"ev":"send_event","event":"<name>","handlers":["<label>",...]}`,
`{"i":k,"ev":"gcode_cmd","op":"register|unregister","cmd":"G28","owner":"<label>"}`,
`{"i":k,"ev":"shutdown","msg":"<text>"}`.
`<label>` (contract choice, reason: both sides must produce the same text): bound method -> `<type(self).__name__>.<method name>`; plain function -> its `__qualname__`; lambda, partial or builtin -> `<anon>`. The core assigns labels explicitly at registration.

**`meta.json`**: `{"scenario":"w1","mode":"virtual|real","klipper":"2817b348e23c779b68ae5f27f2b9b9af8cfcf0da","python":"3.12.3","variant":"base","cost_ms":0.0,"cost_per_1000_steps_ms":0.0,"ready_to_feed":5.0,"feed_rounding":"exact","ready_t0":0.0,"end":"eof_restart|error_exit|limit","virtual_end":6.97,"n":{"m":5339,"m2":2},"class_sizes":{"C":45,"S":5124,"T7":135,"T10":10,"T13":10,"D20":3,"D21":2,"D22":2,"D23":2,"D24":2,"D25":2,"D28":2},"blocks":1918,"jitter_ms":null,"jitter_seed":null,"wall_s":2.4,"rss_kb":131072,"drain_waited_ms":15,"inputs":{"<key>":"<sha256>"}}`. `blocks`, `wall_s`, `rss_kb` and `drain_waited_ms` are informational and volatile (F2 §3.1; the manifest hashes `meta.json` without them, §4.5). Reference sizes for W1 are those of F2 §5.1 (C 45 = 37 config lines + 3 `query_analog_in` + 5 init `queue_digital_out`; the spec's "40 config lines" counts the three `query_analog_in`).

### 4.3 Scenario input (committed, invented; `host/test/kc/scenarios/<class>/<id>.json`)

```json
{
  "id": "w1", "title": "reference print, single chunk (R4 t4)",
  "config": {"kind": "owner"},                              // or {"kind":"file","path":"host/test/kc/configs/bare1.kcfg"}
  "dict": "skr2", "rpi_dict": "linux",                      // dictionary ids, resolved through KC_INPUTS (§7.3); bare configs may omit rpi_dict
  "ready_to_feed": 5.0,                                     // seconds after klippy:ready; the boot timers fire first (SPEC 5.3.2)
  "chunks": [{"at": 0.0, "file": "w1.gcode"}],              // "file" relative to the scenario's directory, or "gcode": "<inline text>"; at = seconds after ready_to_feed
  "eof_at": 0.0,                                            // seconds after ready_to_feed; null = same instant as the last chunk
  "cost": {"per_command_ms": 0.0, "per_1000_steps_ms": 0.0},
  "channels": ["m", "m2", "k", "s", "e", "t"],
  "expect": {"end": "eof_restart", "class_sizes": {"C": 45, "S": 5124}}   // optional sanity values checked by kc_ref (a mismatch is exit 3)
}
```

Chunks must stay under 4,096 bytes unless the scenario tests splitting (SPEC 5.3.2). W-gap scenarios are generated by `kc_scn.py gen-gap --base host/test/kc/scenarios/w/w1.json --gap 0.02` (`--base` takes the scenario file, `w1` is its id; one chunk per G-code line at `at = k*gap`, `eof_at = n*gap` as in F2's proof of concept, whose results matched the real runs, F2 §8.3). `kc_scn.load` returns one `gcode` chunk per source chunk (W1 stays one chunk, so a real-time run draws one jitter value for it); only `gen-gap` splits a chunk into lines, and `gen-r2f` and `gen-cost` keep the chunks as loaded (amendment 59). Scenario ids: `<class><nn>` (`c00`, `m01`-`m20`, `w1`, `w1_gap0.02`, `w1_r2f0.5`, `w1_cost2`); the committed corpus is 28 scenarios, and `m20` (the out-of-range move) is the only one with `expect.end` `error_exit`, all others `eof_restart`. The invented G-code contains no macro bodies. `W1`'s input is `host/tools/kc_ref/r4/print.gcode` copied to `host/test/kc/scenarios/w/w1.gcode`.

Cost cells (D9): `w1_cost<ms>` is its own scenario with its own reference. The G10 invariance sweep (plan 4) compares the core with the same-cell reference.

### 4.4 `allow.json`

`host/test/kc/allow.json`, committed:

```json
{"version":1,"entries":[]}
```

Entry schema (plan 1 ships none): `{"channel":"k","regex":"<Python regex fullmatch on a K text>","reason":"<one line>","removed_by":"G4"}`. `kc_cmp` rejects: `channel` other than `"k"` (P4: nothing on M, M2, T, E, S), more than 5 entries, a missing `reason`, a `removed_by` not in `G0..G12`, and, when run with `--gate Gn`, any entry whose `removed_by` is `Gn` or earlier. Gate order: `G0 < G1 < ... < G12`.

### 4.5 `refs.sha256`

`host/test/kc/refs.sha256`, committed (hashes only). Line 1 exactly `# python 3.12.3`. Then comment lines `# <label>: <value>` (at least `# klipper: 2817b348e23c779b68ae5f27f2b9b9af8cfcf0da`, `# configurator: 9a820c035a4f112a5c78087ab343b5523be62831`, `# generator: <git commit of the kc_ref harness>`, `# venv: cffi==1.17.1 greenlet==3.0.3 pyserial==3.4 Jinja2==2.11.3 markupsafe==1.1.1 numpy==<version found>` where numpy was installed unpinned, F2 §1.3). The header lines are written by hand when the manifest is first created (`manifest --add` has no option for them and on a missing file creates only line 1 `# python 3.12.3`); `<git commit of the kc_ref harness>` is the last commit that touched `host/tools/kc_ref` or `host/tools/kc_cmp` (amendment 65). Then entries sorted by key:

```
<64 hex>  <key>
```

two spaces, key = repo-relative path (`ref/w1/m.jsonl`, `tape/w1.tape.jsonl`, `scenarios/w/w1.json`, `vectors/num/py_sum.jsonl` ...) or a logical input key (`input:owner/printer.cfg`, `input:owner/RatOS.cfg`, `input:owner/ratos-variables.cfg`, `input:ratos-tree`, `input:dict/skr2.dict`, `input:dict/linux.dict`, `input:klipper/klippy/mcu.py`, `input:harness/kc_ref.py`, `input:baseline/t4.serial` ...). The real-time baselines of G0 stages 4 and 6 are keys too: `input:baseline/{t4,base,gap0.02,gap0.5,gap2.0}.serial`, copies made by `setup_inputs.sh` into `$KC_INPUTS/baseline/` from `s2u/out/t4.serial` and `s2d/out/{base,gap0.02,gap0.5,gap2.0}.serial` (they are the only independent evidence that the virtual reference equals real Klipper; a later job that overwrote the originals must not be able to change what is compared). The key set is explicit (`manifest --check` fails with `UNKEYED <path>` when a present file of these kinds has no line): for every committed scenario `<id>` with a reference, `ref/<id>/{m,m2,k,s,e}.jsonl` (those that exist) and `ref/<id>/meta.json` hashed without its volatile fields (`wall_s`, `blocks`, `drain_waited_ms`, `rss_kb`), `tape/<id>.tape.jsonl`, `scenarios/<class>/<id>.json`; every file of `host/tools/kc_ref/*.py` as `input:harness/<f>`; every vendored file of `klipper_chelper` and `klipper_libm` through its `MANIFEST.sha256` line (the manifest file itself is a key); `input:klipper-tree` (sha256 of the sorted `<sha256>  <path>` listing of `klippy/` of the pinned source). `input:ratos-tree` is the sha256 of the sorted `<sha256>  <relative path>` listing of the RatOS tree. `input:dict/linux.dict` is pinned by file hash only (its version string contains build time and host, F2 §0.10), plus `input:dict/linux.dict#cmds` = hash of its commands, responses, config and enumerations. Operations (`kc_cmp.py manifest`, §5.2): `--check` recomputes everything reachable and prints `STALE <key>` for a mismatch; `--add <key>...` inserts or updates; `--update` rewrites; keys that cannot be reached from the current machine print `UNCHECKED <key>` and do not fail. A `manifest` call inside noble sees the vendored files only when it passes `--sync host/third_party/klipper_chelper --sync host/third_party/klipper_libm` (`kc_noble.sh` skips absent sync paths): G0 stages 1 and 8 and every merge-controller `manifest --add|--check|--update` call pass both flags (amendment 61). The gate also fails if the first line is not `# python 3.12.3`. The reference venv's CPython is the Ubuntu 3.12.3 inside the noble rootfs (F2 §6).

### 4.6 Reactor trace format (G3, shared by Klipper's `reactor.py` driver and the C++ driver)

The grammar, the time tokens, the setup lines, the body operations and the output line format are exactly F4 §4.3, and the Python interpreter text in F4 appendix A (`g3_trace.py`) is the specification of the C++ interpreter ("port it line by line"). Binding details restated:

- Files: `host/test/kc/reactor/traces/<name>.trace` (input, committed); outputs `host/test/kc/golden/reactor/<name>.out` (from Python) and `<name>.cpp.out` (from `kc_trace_run`) (gi) for the 20 hand-written traces, compared byte for byte (`cmp`). The random set is not stored per seed: `golden/reactor/gen_traces.tar.gz` (the generated `g<seed>.trace`) and `golden/reactor/gen.sha256` (sha256 of each `g<seed>.out`, numeric seed order) are compared by sha256 of each output. `run_all.sh` modes: `py <outdir> <nseeds>` and `cpp <exe> <tracesdir> <goldendir>`. `g3_trace.py` also takes `--reactor-class <dir>:<module>:<Class>` (G3 stage 6).
- Output line: `"%04d %016x %.9f | TEXT"` = sequence, the 16 hex digits of the IEEE-754 bits of the clock, the clock as `%.9f`, then the event. Every time value inside `TEXT` is also 16 hex digits of bits (`memcpy` of the double).
- Event names, in the order of F4 §4.3: `RUN POLL INJECT FIRE LOG PAUSE PAUSERET LOCK GOT UNLOCK TESTLOCK WAIT WAITRET COMPLETE REGTIMER UNREG UPD REGCB REGFD UNREGFD RETURN CBDONE FDDONE END RAISE RUNRAISED RECOVERY RUNRETURN STATE ORDER FINAL FINALIZED CAPPED LIMIT SYSPAUSE SYSPAUSERET NOSUCH ALREADY GIVEUP` (the last five are emitted by `g3_trace.py`: `SYSPAUSE until=<bits>` and `SYSPAUSERET ret=<bits>` for a `pause` before `run()`, `NOSUCH <who> unreg|upd <name>` and `ALREADY <who> unreg <name>` for an op on a timer that was never registered or is already unregistered, `GIVEUP` after three `RUNRAISED`; `LIMIT` is `LIMIT maxpoll`). The interpreter's default `maxpoll` is 10000 (a `maxpoll` setup line overrides it; generated traces set 3000). `STATE` prints `ntimers= next= nfree= nall=` from `timer_count()`, `next_timer()` (bits), `free_fiber_count()`, `fiber_count()`; `ORDER` walks `for_each_timer` and prints `name@wakebits`, `?` for any timer the trace did not name (pause timers and `register_callback` timers; the interpreter names timers itself, so `is_pause_timer` is not needed for it).
- The fake poll advances the clock by `now = now + ms / 1000.0` (division), logs `POLL #n ms=<ms>`, runs the scripted injections of poll `n`, and an injection means no time passes (F4 §4.2). The async pipe is the reserved `kAsyncFd` (Python side: fake fds -2/-3).
- 16-fiber cap: before every `pause`, `lock` or `wait`, if 16 fibers exist the run ends with `CAPPED`.
- Python side runs `reactor.PollReactor` subclass with `chelper` stubbed, `gc_checking=False` (F4 §4.2). The hand-written set is the 20 traces `t01_order_equal_wake` ... `t20_fd_unregister_during_read` of F4 appendix D (their Python output sha256 prefixes in F4 §4.4 are checked by the gate: a different prefix means the harness drifted); the random set is `g3_gen.py SEED` for seeds `1..N`; plan 1 runs `N = 2000` (300 were run in F4, 105,441 events, 0 failures).
- Required beyond F4: `traces.sha256` (first line `# python 3.12.3`, then `<sha256>  traces/<name>.trace` for the 20 files) so a changed trace is detected.

### 4.7 G1 numerics vectors (P1)

Three families. All are generated by `host/tools/kc_num/gen_vectors.py` / `gen_streams.py` on CPython 3.12.3 (noble sandbox via `kc_noble.sh`) or, for libm streams, by `kc_libm_ref` (C program built in noble with gcc 13.3, `-O1 -fno-builtin -ffp-contract=off`, exponents passed as `volatile double`; F3 §3.4).

**V1 edge and exact vectors** (committed, `host/test/kc/vectors/num/<fn>.jsonl`, manifest `host/test/kc/vectors/num.sha256` with first line `# python 3.12.3`):

```json
{"fn":"py_pow2","in":["0x1.9000000000000p+3"],"out":"0x1.9000000000000p+6"}
{"fn":"py_pow","in":["0x0.0p+0","-0x1.0000000000000p+0"],"err":"ZeroDivision","msg":"<CPython text>"}
{"fn":"py_sum","in":[["0x1.0000000000000p+0","0x1.999999999999ap-4"]],"mode":"neumaier312","out":"0x1.1999999999999p+0"}
{"fn":"py_round","in":["0x1.57ae147ae147bp+1",2],"out":"0x1.5666666666666p+1"}
{"fn":"py_int","in":["0x1.fffffffffffffp+0"],"out":1}
```

`in` holds doubles as hex strings, integers as integers, lists as arrays; `out` is a hex string for a float result, an integer for an int result; errors have `err` (`ZeroDivision|Overflow|Value`) and `msg`. `libm_pow|libm_exp|libm_log` entries carry `"variant":"fma|sse2"`; entries CPython cannot produce (`py_pow` Unsupported, `py_int` beyond int64) carry `"host":true` and are compared on `err` only. Required sets: the F/60 feed rates for F = 1..60000 (`py_pow2`), the 18 known `x**2 != x*x` cases (161, 322, 644, 1288, 2576, ... F3 §8), signed zeros, nan, inf, subnormals, 2^±1022, exact ties for `py_round`, every `sum` special case of F3 §6.1, `min/max` NaN ties, int boundaries (`2^63`, `-2^63`, `0.5`, `-0.5`), `py_math_pow` finite path, and two int-conversion families generated by CPython: `py_int_clock.jsonl` (`int(t * 168e6)` and `int(s * freq)` for t, s = k/1000 and k/60 with k = 0..2000 plus the 0.25 start, and the `nextafter` neighbours of every integer product, the `print_time_to_clock`/`seconds_to_clock` boundaries) and `py_int_round.jsonl` (`int(x + .5)` for x in 0.49999999999999994, 0.5, 1.5, 2.5, -0.5, 2^52-0.5, 2^53); `gen_vectors.py --check` requires both. `py_pow2` vectors also include the neighbours of `sqrt(2^k)` and |x| in 1e-165..1e-150 (the Dekker range guard, §3.1). The owner's thermistor pairs (reference `min_value/max_value` 12005/32303 and 652/32332, SPEC 5.7) depend on the owner config's sensor parameters and cannot be produced in plan 1; they are checked end to end by plan 2's G4 (C class contents). Fixed tables: `host/test/kc/vectors/num/py_pow2_feed_differs.jsonl` lists every F in 1..60000 whose `(F/60)**2 != x*x` (instead of 60,000 lines; the test requires at least the 18 known cases).

**V2 stream hashes** (gitignored, `host/test/kc/golden/num/stream-<fn>-<variant>-<dist>-<seed>.sha`; `<variant>` = `fma|sse2|none`): one line per block `<block-index>\t<count>\t<sha256 hex>`. A block hash is the SHA-256 of the concatenated 8-byte little-endian IEEE bit patterns of the results for `block` consecutive inputs (default block 1,000,000). Input generator, identical in Python, C and C++: xorshift64*: `s ^= s >> 12; s ^= s << 25; s ^= s >> 27; out = s * 0x2545F4914F6CDD1D (mod 2^64)`, state starts at `seed` (nonzero), one output per draw; `u = (out >> 11) * 2^-53` (exact). Distributions: `D0`: `x = u`; `D1`: `x = u * 1000`; `D2`: `x = u * 2^(k - 20)`, `k = (next out) % 41`; `D3`: `x` = the bit pattern of the next `out`, skipped when nan or inf. Two-argument functions draw `x` from the distribution and `y = 0.5 + u2 * 3.0` (`u2` = next draw). `kc_num_stream --fn pow|exp|log|pow2|sum|round --variant fma|sse2|none --dist D0..D3 --seed S --n N --block B` prints the block lines (`--variant none` is required for `sum` and `round` and rejected, exit 2, for `pow exp log pow2`, amendment 67); the gate compares with the file produced by the reference side. Reference sides: libm functions (`pow`, `exp`, `log`) from `kc_libm_ref` under glibc 2.39 (FMA by default; `GLIBC_TUNABLES=glibc.cpu.hwcaps=-AVX2,-FMA` for the SSE2 variant, F3 §3.1); `py_pow2`, `py_sum` (lists of 2 to 4 terms from consecutive draws, including cancellation sets), `py_round` (`round(x, n)`, `n` = `next out % 6`) from CPython via `jogelab-shard.sh`. Stream rules fixed by P1 (identical in Python, C and C++): every NaN result is hashed as `0x7ff8000000000000`; `pow2` with finite input and non-finite result is hashed as eight `0xff` bytes; a `py_sum` list has `2 + next() % 3` terms and its last term becomes `-first` when the following draw has low two bits 0; `py_round` uses `n = next() % 6`; the `py_pow2` reference is glibc 2.39 `pow(x, 2.0)` from `kc_libm_ref` in noble (CPython `x**2` is exactly that call), not CPython sharded by `jogelab-shard.sh`, whose CPython runs on the node's own libc. Required totals per SPEC 5.8.4 G1: 1e9 libm inputs per function and variant (C reference, minutes per node), `py_sum` 1e8, `py_round` 1e8 (CPython, sharded; each shard well under the 30-minute job cap, F1 §C.1).

**V3 recorded inputs** (gitignored `host/test/kc/golden/num/recorded.jsonl`, produced by the `record` variant of `variants.py`, which replaces each `X**2`, `**3`, `sum(...)`, `round(...)` site and each thermistor `math.log`, `math.exp`, `math.pow(x, 1/3)` site of the owner path (extras/thermistor.py lines 23-26, 53, 54, 64, 65 and 68) by a call into a recording helper): `{"site":"toolhead.py:46","fn":"pow2","x":"0x..."}`, `{"site":"bed_mesh.py:721","fn":"sum","xs":["0x..",...]}`, `{"site":"bed_mesh.py:680","fn":"round","x":"0x..","n":2}`. Every kind is checked: `py_pow2`, `py_pow(x,3.0)`, `py_sum`, `py_round` against CPython, `py_log`, `py_exp`, `py_math_pow` against `kc_libm_ref` (glibc 2.39, SSE2 and FMA variants as in V2). `kc_num_stream --recorded <jsonl>` and `gen_streams.py recorded --in <jsonl>` handle all kinds (`fn` values `pow2 pow3 sum round log exp mathpow`) and print one line per V3 line: the 16 lowercase hex digits of the result's IEEE-754 bit pattern as a 64-bit value (NaN as `7ff8000000000000`, a `pow2` overflow as `ffffffffffffffff`, the V2 rules), so no hex-float formatter is needed on either side and the two outputs are compared with `cmp` (amendment 67). The committed fixture `host/test/kc/vectors/num/recorded_fixture.jsonl` holds at least one line of each kind, so a branch exercises this code before the merged-tree G1 stage 5 runs it on real data. This is the "every input recorded from the reference runs" part of G1; it needs P0's `variants.py` (cross-track, §6.2).

### 4.8 Digest output (`kc_digest`, `kc_replay --digest`)

One line per scenario (case), exactly:

```
digest scenario=<id> case=<k> msgs=<n> queue_step=<n> set_next_step_dir=<n> steps=<n> D_pay=<64 hex> D_full=<64 hex|n/a> D_batch=<64 hex|n/a>
```

Record definition (§3.6): D_pay `[len:1][payload]`; D_full adds `[min_clock:8 LE][req_clock:8 LE]`; D_batch is the D_pay stream with one `0xFF` after each batch. `kc_digest --m <m.jsonl> [--class S]` computes D_pay only (`D_full`/`D_batch` print `n/a` because the reference file has no clocks and no batch boundaries); `kc_replay --tape <t> --digest` computes all three. D_pay is platform independent and comparable with the reference S class after the other classes are removed; D_full/D_batch compare platform with platform (x86-64, aarch64, Xtensa). P10 produces the same lines (all three digests, `D_pay`, `D_full`, `D_batch`, on every platform) so P1 and P10 agree.

### 4.9 `KCP1` chip pack (P10 `pack_tape.py`, read by `driver_core.c`)

Little-endian. Header `"KCP1"`, `u32 version=1`, `u32 nrecords`. Each record: `u8 opcode` (function-table index of §4.1) then the arguments in table order: `u16` handle ordinal (kind implied by the signature), `u32/i32/u64/i64` at declared width, `double` as 8 raw bytes of the IEEE bits (no text on the chip), `char` as `u8`, arrays as `u16 length` + elements. Return values are not stored in the pack; the driver hashes them into the separate `D_ret` (plan P10.2, amendment 47). The handle ordinal `0xFFFF` means `NULL` (the tape writes a NULL handle as JSON `null`, `itersolve_set_trapq(sk, NULL)` among others). Length arguments that accompany an array argument (`serialqueue_send len`, `steppersync_alloc sc_num`, `stepcompress_queue_msg` and `queue_mq_msg len`, and `n` of `input_shaper_set_shaper_params`, signature `sk, char axis, int n, double[] a, double[] t`, where `n` precedes two arrays of equal length) are not stored: the `u16` array length stands for them. `char` is `u8`; handle ordinals are per struct name and restart at each CASE record; `nrecords` counts call and event records (a `DRAIN` tape row is dropped by the packer: no record, not counted, amendment 76); the scenario id is not in the pack (it is the file name without `.kcp1`; on the chip the compile-time `KC_P10_SCENARIO`). Event rows: opcode 0xF0 `READY`, 0xF1 `GLINE` (`u32 i`), 0xF2 `CASE` (`u32 id`); the tape event `DRAIN` (§4.1, no payload, no replay meaning) has no opcode: `pack_tape.py` drops it, exactly as `kc_replay` skips it. W1 packs to about 189 KB (F5 §D.3); the packed file goes into the image with `EMBED_FILES`.

### 4.10 `skr2_dict.h` (T0 `kc_gen_dict.py`)

`host/test/kc/golden/skr2_dict.h` (gi). Content:

```cpp
// generated by host/tools/kc_gen_dict.py from <path> (sha256 <hex>)
#pragma once
namespace ph::kc::testdata {
inline constexpr const char kSkr2DictSha256Hex[] = "<64 hex>";
inline constexpr const char kSkr2DictJson[] = R"KCD(<the file bytes, unmodified>)KCD";
}
```

Input `/home/joseph/klipper-esp32-full/skr2-firmware/klipper.dict` (9,370 bytes, sha256 prefix `bce533cf2f7164a3`; identical to the dictionary R4 used, SPEC 11 call 5). The generator refuses a file whose JSON does not load or that contains the closing delimiter `)KCD"`. The header is generated through `jogelab-py.sh` (the output is copied back; no Python runs on the laptop) or in noble, before `jogelab-test.sh`, because the dictionary path does not exist inside the Alpine job (F1 §0.3).

---

## 5. CLIs, gates, guards

### 5.1 `kc_ref.py` (P0)

Runs inside the noble sandbox (`kc_noble.sh`), cwd = the worktree copy root:

```
kc_ref.py --scenario <scenario.json> --out <dir> [--inputs <KC_INPUTS dir>] [--channels m,m2,k,s,e,t]
          [--variant base|fma|pow2mul|sumnaive|all|record] [--cost-ms F] [--cost-per-1000-steps-ms F] [--ready-to-feed F]
          [--feed-rounding exact|ms] [--real-time] [--jitter-ms F] [--jitter-seed N] [--max-virtual-s F] [--keep-log]
```

- Scenario fields give defaults; flags override (the override is recorded in `meta.json`). Output as §4.2 into `<out>/<id>/`. The klippy log is written to `<out>/<id>/klippy.log` only with `--keep-log` (it contains the config text; never committed).
- Default mode: virtual clock (`vtime.py`), launcher as F2 §8.2: `klippy.main()` with `-i /proc/self/fd/<pipe>`, `-o <out>/<id>/raw.serial`, `-d <skr2.dict> -d rpi=<linux.dict>`; Klipper is the unmodified checkout copy; `gc_checking=False`; a private `/home/pi` per run.
- `--real-time`: real clock, unmodified reactor; a feeder thread writes chunk `k` at wall time `ready_wall + ready_to_feed + at_k + jitter_k` (the clock starts at the ready marker, unlike R4's FIFO writer, F2 §1.6); `jitter_k = uniform(0, jitter_ms)/1000` drawn from `random.Random(jitter_seed)`, chunks stay in order; default `--jitter-ms 30` (Q1).
- Exit codes: 0 run completed and channels written (Klipper's own `error_exit` or EOF restart is not a failure; it is recorded in `meta.end`); 2 usage or input error; 3 harness invariant broken (bad block or leftover byte in the de-framer, tape and file multiset mismatch, handle address reuse, `expect` mismatch in the scenario, Klipper failed before `klippy:ready` in a scenario that expects ready); 4 limit (`--max-virtual-s`, default 600, or wall timeout); 5 stale input (an `input:` hash of the manifest does not match, §4.5).
- Determinism requirement (G0): three virtual runs of a scenario produce identical canonical channels M, M2, K, S, E, T (T and E identical byte for byte; M after canonical class order).
- `kc_ref_all.sh <dir-of-scenarios> <out> [--jobs N] [--tag rN] [--skip <id>[,<id>]] [--variant V]`: one process per scenario, `xargs -P <jobs>`; pins itself to jogewindows through `kc_noble.sh`; job names `${GATE_PREFIX}ref-<id>[-<tag>]` (`kc_gate.sh` exports `GATE_PREFIX`).

### 5.2 `kc_cmp.py` (P0; Python 3, stdlib only)

```
kc_cmp.py compare   --ref <dir> --got <dir> [--channels m,m2,t,e,k,s] [--classes S,C,...] [--p1-only] [--diff-count] [--allow host/test/kc/allow.json] [--gate Gn] [--manifest host/test/kc/refs.sha256] [--context 20]
kc_cmp.py neg-suite [--out <dir>]
kc_cmp.py self      --ref <dir>
kc_cmp.py manifest  (--check | --update | --add <key>...) [--manifest <file>] [--inputs <dir>]
kc_cmp.py normalise --dir <dir> --dict <dictionary file>          # §4.2: derive cls/text, canonical order, rewrite m.jsonl and m2.jsonl
```

Pass rule for channel M (SPEC 5.1), per class: P1 payload bytes equal in order; P2 identical ordered list per class (same count, names, argument names and values, raw oid numbers); P3 `min_clock`/`req_clock` equal for every `py` message (S records with a null reference value are not compared); P4 allow-list empty on M (an entry on M is itself a failure); P5 `allocate_oids count` and `finalize_config crc` equal; P6 M2 is exactly `allocate_oids count=0` and `finalize_config crc=3912464276` (applies only when `m2` exists: a channel file absent on both sides is reported `kc_cmp <ch> absent on both [ok]` and does not fail, which is the case of every bare-config scenario, one MCU, no `m2`; absent on one side only is exit 4). Also: the queue-partition check (the recorded `q` partition of messages is a bijection with the derived classes on each side, ignoring null `q`), `cls` recorded by a producer must equal the derived class. Channels T and E: exact line equality of the canonical JSON after dropping `n`/`i` renumbering only if both sides have equal row count and order (they never renumber otherwise). T is compared first and reported first (SPEC 5.8.2). K: exact after allow-list; S: exact. Informational (never decide pass): cross-queue timed-order check, "differs only by numbering" diagnostic, blocks.

`--p1-only` compares only P1 payload and counts per class (for a side from a raw serial file, which has no Python ints, clocks or queue ids); P3 and the partition check run only when both sides are non-null. `--classes S,C,...` restricts channels `m` and `m2` to the named classes: P1, P2, P3 and the printed `kc_cmp m <cls>` lines run for those classes only, the whole-channel rules P5, P6 and the partition check are skipped, P4 and the other channels (compared only when `--channels` names them) are unaffected, the PASS line lists exactly the named classes, and a named class absent on both sides fails at class index 0 as `P2 count` (amendment 62). Criterion tags: `P1 payload`, `P2 args`, `P2 count`, `P3 clock`, `P4 allow`, `P5 derived`, `P6 rpi`, `partition`; `T tape`, `E events`, `K text`, `S status`, `STALE` (replacing the example tag `P2 payload` below).

Output lines (stdout), exactly:

```
kc_cmp m C   45/45 [ok]
kc_cmp m S   5124/5124 [ok]
kc_cmp m S   FAIL at class index 1217: ref `queue_step oid=8 interval=.. count=.. add=..` got `...` [FAIL: P2 payload]
kc_cmp m T7  135/135 [ok]
kc_cmp t     12977/12977 [ok]
kc_cmp: PASS channels=m,m2,t,e classes=C,S,T7,T10,T13,D20,...
kc_cmp: FAIL (<n> failing rules)
```

A failing class prints the first difference with `--context` lines of both sides, the role of the oid (from its first `config_*` line), the index in the class, both values, the tape row and G-code line behind it (`tape n`, `GLINE i`). Exit codes: 0 pass; 1 differences; 2 usage; 3 stale reference (`STALE <key>` printed; a stale reference never becomes a skipped test); 4 malformed input (unparsable JSON, a channel file missing on one side only, unknown class). `--diff-count` adds one line `diff-lines <n>` before the verdict: summed over classes, the number of indices below the shorter length where the P1 payload bytes differ plus the difference of the two lengths (F2 §8.3's metric); informational.

`neg-suite`: applies the 36 mutations below to an invented stream (the generator in `neg_suite.py` builds a small stream with every class, not RatOS-derived); each must make `compare` fail with the named rule, and reference-versus-reference must pass. Prints `neg-suite: ok (36 mutations rejected, self-compare pass)` and exits 0, or `NOT REJECTED: <id> <name>` and exits 1. Mutations: N01 changed value in S; N02 changed value in T; N03 changed value in C; N04 dropped message; N05 duplicated message; N06 swapped adjacent messages in S; N07 swapped in T; N08 swapped in C; N09 swapped in D; N10 wrong oid; N11 clock + 1 in `trsync_set_timeout`; N12 `req_clock` + 1 on a Python message (P3); N13 `min_clock` + 1 (P3); N14 extra message at end; N15 extra message in the middle; N16 missing EOF tail (last 5 messages of the print dropped); N17 message moved to another queue (wrong class); N18 init `queue_digital_out` marked phase R; N19 payload byte flipped; N20 a 64-bit clock re-encoded with a 32-bit VLQ (first-byte high bits lost; must fail P1; implemented as encoding `v & 0xffffffff` of a `trsync_start` clock such as 7085679999, because the five-byte VLQ of `PT_uint32.encode` already holds bits 28-34 in the first byte); N21 argument name changed; N22 oids renumbered consistently (must FAIL, renumbering is not a pass); N23 `allocate_oids count` changed (P5); N24 `finalize_config crc` changed (P5); N25 extra message on M2 (P6); N26 M2 crc changed (P6); N27 allow entry on channel m (P4); N28 allow entry at its gate (`removed_by` <= `--gate`); N29 six allow entries; N30 stale manifest item (`STALE`, exit 3); N31 tape row argument changed; N32 tape row dropped; N33 E handler order swapped; N34 S status value changed by one ULP; N35 K text changed; N36 class count differs by one (last S message removed).

### 5.3 Other CLIs

**`kc_replay`** (P1): `kc_replay --tape <file> [--out <dir>] [--dict <dictionary.json>] [--digest] [--allow-errorf] [--allow-dict-mismatch]`. Default dictionary: the compiled-in `skr2_dict.h`. Writes `<out>/m.jsonl` (raw M records, `py:false` for batch messages, clocks filled) and prints one `digest` line per case when `--digest`; prints `dict_sha256=ok|differs` and, as its last stderr line, `errorf=<n>`. The tape header's `dict_sha256` is compared with the SHA-256 of the dictionary file bytes in use (`kSkr2DictSha256Hex` for the compiled-in one, the hash of the `--dict` file otherwise). Exit 0 ok; 1 vendored code reported `errorf` (unless `--allow-errorf`); 2 usage; 3 a tape row outside the replay set or an unknown function; 4 malformed tape, or a `dict_sha256` difference (unless `--allow-dict-mismatch`; amendment 70).

**`kc_digest`** (P1): `kc_digest --m <m.jsonl> [--class S] [--scenario <id>]`; prints the `digest` line of §4.8 (`D_pay` only). Class S is derived by name: phase `R` plus name in `queue_step`, `set_next_step_dir`, `reset_step_clock` (no `cls` field needed); `read_m_jsonl` ignores unknown keys (`cls`, `fo`, `text`). Exit 0 / 2 usage / 4 malformed.

**`kc_trace_run`** (P2): `kc_trace_run <trace> [--out <file>] [--fiber-cap N]`; writes the §4.6 output. Exit 0; 2 usage; 4 malformed trace.

**`kc_num_stream`** (P1): arguments of §4.7 plus `--fn fmacheck --n N` (prints `fmacheck n=<n> mismatches=<m>`: `kc_fma` against the node's `std::fma`, Q15) and `--recorded <jsonl>` (one result per V3 line: 16 lowercase hex digits of the IEEE bit pattern, §4.7, amendment 67); exit 0; 2 usage.

**`kc_p10_replay`** (P10): `kc_p10_replay [--selftest] [--fnv] <pack.kcp1>...`; exit 0 ok, 1 `errorf`, 2 usage, 3 row outside the replay set, 4 malformed pack. **`kc_p10_d2pack --b64`** (P10) prints the D2 packs as base64. Packs, expected digests, QEMU logs and op counts live in `host/test/kc/golden/chip/` (gi); the 4 MiB images stay on the cluster under `/shared/home/hpc/ratos-esp/kc/work/${GP}gch-img/out/`.

**`kc_noble.sh`** (T0): `kc_noble.sh --name N [--cpus C=1] [--mem MB=3000] [--time MIN=10] [--sync PATH]... [--fetch REMOTE_REL:LOCAL_DIR]... -- '<command run under sh inside the sandbox>'`. Rsyncs `host/tools/kc_ref host/tools/kc_cmp host/tools/kc_num host/tools/kc_g3 host/tools/kc_twin host/test/kc` (excluding `out/`) plus every `--sync` path of the worktree to `/shared/home/hpc/ratos-esp/kc/work/<name>/src`, runs `srun -p x86 -w jogewindows -N1 -n1 -c C --mem=MB --time=MIN` with the bwrap of `evidence/s2u/sbx.sh` (uid 1000, noble rootfs, `/shared/home/hpc/ratos-esp` bound, private `/home/pi` bound from `<work>/pi`, `PATH=<KC_INPUTS>/venv/bin:/usr/bin:/bin`, `PYTHONDONTWRITEBYTECODE=1`), cwd = `<work>/src`; env `KC_SRC`, `KC_WORK`, `KC_INPUTS`. Then rsyncs each `--fetch` pair back. `REMOTE_REL` in a `--fetch` pair is **relative to `$KC_WORK`** (never to the copy root): a job that generates repo files writes them below `$KC_WORK/<dir>` and the task fetches `<dir>:host/...`. `KC_SRC` is the copy root `<work>/src` (files at `$KC_SRC/host/...`); `KC_WORK` is `<work>`. The rsync set skips source paths that do not exist yet in the worktree (a loop with `[ -e ]`), and the script runs `mkdir -p <work>/src <work>/pi <work>/out` on the cluster first. When `$KC_INPUTS/venv` is absent (before P0.1 has run `setup_inputs.sh`) the script sets `KC_INPUTS=/shared/home/hpc/ratos-esp/s2u` (the R4 kit: `venv/`, `klipper/`) and says so on stderr, so P1.17 and P2 jobs work from the start. Exit code = the command's. Output to the terminal. (Python native jobs with no cffi/greenlet need no sandbox and use `tools/jogelab-py.sh` as is.)

**`kc_gen_dict.py`** (T0): `python3 -I host/tools/kc_gen_dict.py <dictionary file> [--out host/test/kc/golden/skr2_dict.h]`; exit 0 / 2 usage / 3 bad dictionary.

### 5.4 `kc_gate.sh`, gate stages, `GATE_PREFIX`

```
host/tools/kc_gate.sh G0|G1|G2|G3|GCH|all [--track p0|p1|p2|p10|m] [--branch] [--dry-run] [--force] [--only N[,N...]]
```

`GATE_PREFIX` (environment) overrides the default prefix of the track: `s2-p0-`, `s2-p1-`, `s2-p2-`, `s2-p10-`, `s2-m-` (merged tree). It is put in front of every cluster job and copy name (`${GP}g1-sweep`), so two runs never share a build directory (the loader's rule, `gate.sh:40`). The first part `s2-` follows the spec's `--name s2-<phase>-<x>` (SPEC 3); `s2p-` is reserved for the fact-finding jobs already on the cluster. `JOGELAB_NODE` defaults to `jogewindows` for C++ jobs (override per stage, §6.3). `kc_gate.sh` exports `GATE_PREFIX` (and `GP`) right after computing it, so child scripts (`kc_ref_all.sh`, `kc_p10_cluster.sh`) never reuse another track's job or work names. Laptop work is limited to `git`, `ssh`, `rsync`, the T0 shell self-tests (git and bash, no compile), the text scans inside `kc_check_paths.sh` and text filters over files and job output already on the laptop (`grep sed awk cmp diff base64 sha256sum wc`; small data, nothing is computed); no Python (the numerics lint included, amendment 45), compile, test executable or generator runs on the laptop.

Stage protocol (T0): `lib.sh` holds the stage name lists `KC_STAGES_<G>`; a gate script `host/tools/kc_gate/<g0|g1|g2|g3|gchip>.sh` defines one function `stage_<G>_<name>` per non-shared stage; the stages `paths` and `old` are shared and implemented by T0 (`kc_stage_paths`, `kc_stage_old`); helpers `kc_run <cmd...>` (prints `+ <cmd>`, honours `--dry-run`, returns the command's status; `run()` of `gate.sh`), `kc_jt <name> "<targets>" "<cmd>" [<outfile>]` (outfile optional, default `$LOG/<name>.out`; the node is read from the environment, `JOGELAB_NODE=<node> kc_jt ...`, default `jogewindows`; CPUS and MEM come from the §6.3 table unless both are already set in the call's environment; the three variables reach only that one job and are never exported into the dispatcher's own shell), `kc_noble <args...>` (wrapper of `host/tools/kc_ref/kc_noble.sh` with the CLI of §5.3, through `kc_run`), `kc_partial "<what>"` (under `--branch` records a partial note and succeeds, otherwise fails). A stage passes only with return code 0, at least one `[ok]` line (or a partial note) and no `[FAIL`; a missing function prints `[FAIL: stage not implemented]`. Partial notes are printed in call order joined by `, `. The test knobs `KC_GATE_SCRIPTS` and `KC_GATE_SKIP_SHARED` (and the size knobs `KC_G2_MIN_SCENARIOS`, `KC_GCH_QEMU` shorter than the default set, `KC_SWEEP_SCALE`) are honoured only with `KC_GATE_TEST=1`; the dispatcher prints every active `KC_*` override at the top of a run. `--branch` is rejected (exit 2) with `--track m` and with `all`; `all` stops at the first gate that ends `FAIL` and exits 1. The shared stage `paths` runs `kc_check_paths.sh`, then requires a clean working tree (`git status --porcelain` empty; the jobs of every gate run the working tree while the guard reads HEAD), prints `paths head <git rev-parse HEAD>` and, once `host/tools/kc_num/numerics_lint.py` exists, runs it as the cluster job `${GP}paths-lint`. Python unit-test runs pass only with the last line exactly `OK` (`OK (skipped=<n>)` is a failure). The compile-commands check (guard 5.11-7) runs inside the `old` stage job: a configure-only `cmake -DCMAKE_EXPORT_COMPILE_COMMANDS=ON` in the run command followed by `host/tools/kc_gate/cc_check.sh` (POSIX sh, no Python; prints `compile-commands: <n> kc commands [ok]`).

Every report line of a stage ends in `[ok]` or `[FAIL: <criterion>]`; a stage fails on a missing expected line; the last line is `GATE <id>: PASS` or `GATE <id>: FAIL (<stage>)`. `--branch` (pre-merge run on a track branch) prints `GATE <id>: PASS (partial: <cross-track stages not run>)` for stages that need another track's files, and exits 0; the merged-tree run (`all`, `--track m`) never accepts a partial, G2's scenario count included (a branch that lacks P0's 20 M-class scenarios prints `GATE G2: PASS (partial: <n> of 20 scenarios)` through `kc_partial`; the merged tree fails). `--only` prints `gate: stages ... done (partial run, no verdict)`. A skipped test (exit 77) is a failure everywhere.

Stages (each gate's last two stages are `paths` = `kc_check_paths.sh` and `old` = the old suites):

**G0 (P0)**: 1 `inputs` (`kc_ref/setup_inputs.sh --check`, `kc_cmp manifest --check`, and `kc_scn.py list` prints exactly the 28 ids); 2 `selftest` (`kc_cmp` unit tests, `kc_cmp neg-suite` prints `neg-suite: ok (36 ...)`, `kc_ref` unit tests in noble, at most 4 noble jobs at a time, and the laptop self-tests `test_check_paths.sh` and `test_gate.sh`); 3 `virtual` (every committed scenario run three times on jogewindows, M2/K/S/E/T identical, M identical per class); 4 `real` (every committed scenario screened with 5 jittered real runs (seeds 1-5) by `screen.py`, which writes `host/test/kc/acceptance.json` (`accepted` or `excluded` with divergence counts per scenario; hashed by the manifest); W1 must be accepted; the acceptance summary is written by `screen.py summarize` in noble (to `$KC_WORK/out/acceptance.json`, fetched as a directory; its stdout is one `acceptance <id> accepted|excluded [ok]` line per scenario) and must cover exactly the 28 ids of `kc_scn.py list` (`[FAIL: <n> of 28 scenarios screened]` otherwise, on the first-run and the compare path alike), and a committed `acceptance.json` is compared, never rewritten; W1 versus R4's `t4.serial` (the copy in `$KC_INPUTS/baseline/`): class-equal under the pass rule; a failure triggers SPEC 11 call 4); 5 `roundtrip` (every reference message of `m.jsonl` (main dictionary) and `m2.jsonl` (`--rpi-dict`, default `$KC_INPUTS/dict/linux.dict`) re-encoded from the hook-captured Python ints with Klipper's `MessageFormat.encode` equals the raw bytes; W1 prints `215 + 2`; `PyVlq` Python model of `msgproto.py:41-50` equals them; decoded text is never used); 6 `rounding` (W1, W-gap 0.02/0.5/2.0 and `ready_to_feed` 0.5/2.5 compared with the real baselines of `$KC_INPUTS/baseline/` (R2F variants and W1 against `t4.serial`, gap scenarios against their gap serials; all six must exist) under both `--feed-rounding` values, with the F2 `diff-lines` metric; the stage prints `rounding verdict: exact <= ms on <k> of <n> baselines` and FAILS when `ms` is strictly better on any baseline, when fewer than six baselines were compared, or when the exact rule exceeds F2 §8.3's measured values (0, 0, 0, 0, 0 and 3 for gap 0.5); the exact rule is the default); 7 `sensitivity` (the five variants equal to base under the pass rule for W1 and for every scenario `acceptance.json` marks accepted; informational lines for the rest); 8 `manifest` (`manifest --update` leaves `refs.sha256` unchanged); 9 `paths`; 10 `old`.

**G1 (P1)**: 1 `build` (`kc_p1_tests kc_num_stream` on jogewindows, aarch64 on macstudio); 2 `unit` (`./kc_p1_tests` units `pynum_ libm_ pyvlq_ dict_ cmdenc_ mcusink_ sha256_ numstream_`, 0 skipped); 3 `vectors` (V1 files regenerate bit-identically with `gen_vectors.py --check` in noble; C++ equals CPython on all of them); 4 `sweep` (V2 streams: libm fma and sse2 variants against glibc 2.39 for 1e9 inputs per function; `py_pow2`, `py_sum`, `py_round` against CPython, `py_pow2` also against CPython's own `x**2` through `gen_streams.py pow2cpy`; totals must equal the designed 1e9 per function and variant (1e8 for sum and round), every job exit 0 and non-empty); 5 `recorded` (V3, only on the merged tree: needs P0's `variants.py`; one record run per committed scenario, all 28); 6 `aarch64` (stage 4's streams on macstudio: identical hashes to x86-64); 7 `lint` (`numerics_lint.py --self-test`, then `numerics_lint.py` against `numerics_sites.txt`); 8 `paths`; 9 `old`.

**G2 (P1)**: 1 `build` (first the dictionary header and the CPython hex-float golden `golden/num/hexfloat-1.sha`, which `chanm_hexfloat_matches_cpython` needs and nothing else generates; then `kc_replay kc_digest kc_p1_tests`, plus the `-DKC_CHELPER_LTO=ON` twin build); 2 `replay` (units `replay_ chelper_ shim_ digest_ chanm_` with 0 skipped; W1 tape replayed: `kc_cmp compare --classes S` of the replay `m.jsonl` against the reference `ref/w1/m.jsonl` is `PASS`; the same compare per M-class tape `m01`-`m20` (reference = that scenario's normalised `m.jsonl` from `kc_ref_all.sh`); every other tape of P0's corpus (`c00`, the W variants) replays with exit 0; the number of M-class tapes replayed and compared is checked against `KC_G2_MIN_SCENARIOS` (default 20, SPEC 5.8.4 G2 "W1 and at least 20 M/H scenarios"; W1 is checked separately and not counted): fewer calls `kc_partial "<n> of 20 scenarios"`, so a branch lacking P0's corpus prints `GATE G2: PASS (partial: <n> of 20 scenarios)` and the merged tree prints `[FAIL: <n> of 20 M-class scenarios]`; the final line on the merged tree is `GATE G2: PASS`; `errorf=0` on stderr and `dict_sha256=ok` for every tape; W1's inputs on the merged tree are G0's own `tape/w1.tape.jsonl` and `ref/w1/` (checked by the whole-manifest `manifest --check` of that stage, merged tree only; on a branch the hand-off is checked by `sha256sum -c HANDOFF.sha256`); the non-S classes are compared too, for W1 and every M-class tape, `--classes <the class_sizes keys of the reference meta.json minus S> --p1-only` (in file mode this is a pass-through check of Python-sent T messages, not evidence of C-encoded ones; the stage prints `g2 replay <id> non-S records compared=<n>` and fails when no non-S class was compared, P1.19)); 3 `twin` (`twin_gen.py` drives Klipper's own `c_helper.so` in noble with 1e5 random cases per kinematics (cartesian, extruder without PA, extruder with PA), with and without direction flips, writes tape and reference M; `kc_replay` S-class equal for every case, byte for byte); 4 `lto` (digest lines of the LTO twin equal the default build's, after both files hold the expected line count; the twin really carries `-flto` and its binary differs from the default build's); 5 `aarch64` (the same replay and twin on macstudio, `digest` lines equal to x86-64's); 6 `paths`; 7 `old`. G2 runs only on a tree that contains P0 (after P1 rebased on `stage2-core` once P0 merged).

**G3 (P2)**: 1 `build` (`kc_p2_tests kc_trace_run` on jogewindows (musl), jogelab-vm (glibc x86-64, `JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000`) and macstudio (aarch64)); 2 `unit` (`./kc_p2_tests`, 0 skipped, on all three); 3 `python` (`g3_trace.py` over Klipper's real `reactor.py` for the 20 traces and `g3_gen.py` seeds 1-2000 through `kc_noble.sh`, results back to `golden/reactor/`; sha256 prefixes of the 20 hand-written outputs equal F4 §4.4's table); 4 `cpp` (`kc_trace_run` on the same files on the three nodes; `cmp` byte-equal to the Python outputs, 0 differences); 5 `sanitizers` (`-DKC_SANITIZE=ON` build of stage 2 and 4 on jogewindows and macstudio; also TSan is run once on jogelab-vm, informational); 6 `crosscheck` (merged tree only: `kc_ref/vtime.py`'s `VirtualReactor` runs the 20 traces and the output equals `g3_trace.py`'s; skipped with a partial note on a pre-merge branch); 7 `paths`; 8 `old`.

**GCH (P10)**: 1 `qemu` (`KP qemu` checks that `qemu-system-xtensa` is installed (the package `esp_develop_9.2.2_20261109` is installed by `KP qemu-install` (amendment 87 supersedes the 9.0.0 package of the earlier text), the only step that downloads, and only after the owner's yes; a missing binary fails with `qemu: not installed`), prints `ldd`, runs a boot smoke test of the probe image; if the QEMU cannot run, the stage line is `[FAIL: qemu: missing <libs>]`, the final line is `GATE GCH: FAIL (qemu)` (stage name only), and the fallback of §8 Q10 applies); 2 `pc` (the track's own checks print `[ok]` lines in this stage: `kc_p10_replay --selftest` on `jogewindows` and `macstudio` (`selftest: ok (8 checks)`), `test_pack_tape.py` and `test_ops_report.py` (last line exactly `OK`), amendment 77; x86-64 and aarch64 builds of `kc_p10_replay` run the D2 synthetic scenarios and every tape that packs (28 on the merged tree); the expected values are the `digest` lines (and the `D_ret` of the `rets` lines) the driver prints, equal across both architectures and, after P0 and P1 merge, `D_pay` equal to P1's `kc_replay` for the same tape; `KP pc` runs `KP d2pack` itself when the D2 packs are absent; on the merged tree exactly 28 tapes must pack and 28 `pc <id> x86-64 == aarch64` lines print for the ids that are tapes (those not starting with `d2_`; the ten D2 packs print their own lines too, 38 in all, amendment 77); D2's own FNV history digests (`cde6ee6adb27158d` and four more, F3 §8) are a different object and are only re-checked as a build sanity line); 3 `image` (build with the `--wrap` counters, `idf.py ... build`, `merge-bin`, pad to 4 MB; stages 3-6 cover the D2 packs and the QEMU set `KC_GCH_QEMU`, default `w1,m01,m02,m03,m04,m05`, not all 28 tapes: each is an image build and a QEMU run of up to 2,400 s, 11 runs in all, and the stage prints the set; on the merged tree the set must contain `w1,m01,m02,m03,m04,m05` and every member must have an image, a log, an identity line and an opcounts file, else `[FAIL: qemu set lacks <id>]`); 4 `run` (QEMU `-M esp32s3 -nographic -net none` with a timeout, UART output captured; the image prints the same `digest` lines and the counter table); 5 `identity` (the Xtensa `D_pay`, `D_full`, `D_batch` and `D_ret` equal x86-64's for every scenario run, and a log without a digest line fails; this is the soft-double bit-exactness claim for the step code); 6 `opcounts` (writes `host/test/kc/golden/chip/opcounts-<scenario>.json` and prints the table below; informational for the values, but `w1` and at least one `m<nn>` of the set must have counts with `total > 0` per axis seen: on the merged tree a missing one is `[FAIL: opcounts: no counts for <id>]`, under `--branch` it is the partial note `needs P0 W1 tape` or `needs P0 M tapes`, amendment 77); 7 `paths`; 8 `old`.

Counters: `conv` = the eight int/double conversion wrappers plus `__negdf2`; `cmp` = eq+ne+lt+le+gt+ge+unord; `total` = adddf3+subdf3+muldf3+divdf3+cmp+conv. Further driver lines: `ops-note scenario=<id> shaper=<yes|no>` (Q12), `ops-other scenario=<id> total=<n>` (operations outside `itersolve_generate_steps`), `errorf scenario=<id> count=<n>` when `errorf` was called, `trdispatch probe ok` (Q14), and on the chip `KC_P10_START`, `KC_P10_STACK hwm_bytes=<n>` (Q13; `n` is the raw `uxTaskGetStackHighWaterMark(NULL)` value, the minimum free stack in bytes, amendment 77), `KC_P10_DONE rc=<n>`.

Counter table line: `ops scenario=<id> axis=<X|Y|Z|E> steps=<n> adddf3=<n> subdf3=<n> muldf3=<n> divdf3=<n> cmp=<n> conv=<n> total=<n> per_step=<f.2>`; the wrapped symbols are the 18 of F5 §C.3 plus `__negdf2` and `__unorddf2`; counters are `uint64_t`.

**Old suites stage** (`old`, every gate): default `jogelab-test.sh --name ${GP}old` run as `gate.sh` stage 8 does (F1 §C.3): `ctest` reports `100% tests passed` with 0 skipped, and `ctest -N | grep "Total Tests: 9"` succeeds (a plain `ctest` run prints `tests passed, 0 tests failed out of 9`, never `Total Tests:`, which only `ctest -N` prints); baseline counts `ph_tests >= 13352`, `gcode_rt_tests >= 8685`, `ratos_diff match >= 936`, `gcode_rt_diff --synthetic match >= 48`; plus the guard-4 `nm` check: `nm -C ph_tests ph_tests_fixed | grep "ph::kc"` is empty (the run string contains no single quote, so it is written with double quotes: `jogelab-test.sh` puts the string inside single quotes remotely, amendment 54; the run command also `cd`s into the build dir). `cfg_tests` is in the default target list. kc executables are not in ctest (D3).

### 5.5 `kc_check_paths.sh` (T0)

bash, `set -u`, laptop, reads git only and runs no Python (the `nm` check runs inside the `old` stage and the numerics lint inside the `paths` stage, both on the cluster). `fail() { echo "kc_check_paths: FAIL (<letter>: ...)"; bad=1; }`, one failure does not stop the run; last line `kc_check_paths: ok (<n> checks, <s> stubs)` and exit 0, or exit 1. The base is `$(cat host/tools/kc_base_commit)`, never `git merge-base`.

| Spec guard | Plan 1 status | Exact check, with the amendments the facts require |
|---|---|---|
| 5.11-1 paths | active (check letters a..j = 5.11-1..10; stub lines are `stub: <what>`; final line `kc_check_paths: ok (10 checks, <n> stubs)` with `n = 3 - [host/test/kc/refs.sha256 exists] - [host/tools/kc_num/numerics_lint.py exists]`: 3 on the T0 tree, 2 stubs after P0 merges, 1 after P1 (always the plural word `stubs`, also for 1; `test_check_paths.sh` computes `n` in its clone of HEAD, amendment 53); flag `--print-protected` writes `protected.sha256`) | `git diff --name-only <base>..HEAD` must be a subset of: `host/include/ph/kc/`, `host/src/kc/`, `host/third_party/klipper_chelper/`, `host/third_party/klipper_libm/`, `host/test/kc/`, `host/tools/kc_*` (prefix: `kc_ref/ kc_cmp/ kc_num/ kc_g3/ kc_twin/ kc_gate/ kc_gate.sh kc_gen_dict.py kc_check_paths.sh kc_base_commit`), `host/tools/spikes/kc_timing/`, `host/cmake/kc.cmake`, `host/cmake/kc/`, `docs/dev/kc-*.md`, `docs/superpowers/specs/*kc*`, `docs/superpowers/specs/*klippy-core*`, and, **added**, `host/CMakeLists.txt` (checked by 5.11-2) and `docs/superpowers/plans/2026-12-02-stage2-*` (the plan files). Additive edits to `host/include/ph/cfg/`, `host/src/cfg/`, `host/include/ph/gcode_rt/`, `host/src/gcode_rt/` are allowed only with a `host/tools/kc_path_exceptions.txt` line (plan 1 expects none). The root `.gitignore` and `host/tools/jogelab-*` are **not** allowed (plan 1 does not need them, F1 §0.4) |
| 5.11-2 CMakeLists | active | `git diff <base> HEAD -- host/CMakeLists.txt` added/removed lines equal exactly `+include(cmake/kc.cmake)`; `sed -n 4,31p host/CMakeLists.txt \| sha256sum` equals `f972682e416e16297e1fa0b13d44c2ff41dadeed043c5b07755aba4ce6d244e3` |
| 5.11-3 protected | active | `host/test/kc/protected.sha256` (sha256 at `<base>` of): `host/src/machine*.cpp boardcfg.cpp board_session.cpp config_ini.cpp kboard.cpp klink.cpp msgproto.cpp wire.cpp clocksync.cpp toolhead.cpp planner.cpp shaping*.cpp`, **added** `json_mini.cpp` (the leaf msgproto compiles with, F1 §A.2), the headers `host/include/ph/{machine,boardcfg,board_session,config_ini,kboard,klink,msgproto,wire,clocksync,toolhead,planner,shaping,json_mini}.h`, and every file under `firmware/` (127 tracked files, F1 §G). Host files are keyed by sha256 (`<64 hex>  <path>`); firmware files by their **git blob id** read from `git ls-tree -r <base> firmware` (`<40 hex>  <path>`), because no tool may read a firmware file body (`settings.c` holds the Wi-Fi lines, hard rule 2); check c compares the blob id at HEAD (`git ls-tree`) with the manifest line. Any difference names the file |
| 5.11-4 includes and links | active | scan `host/include/ph/kc host/src/kc host/test/kc host/tools/spikes/kc_timing` for `#include <ph/(machine|boardcfg|toolhead|board_session|config_ini|shaping)\.h>` (**`shaping.h` added**, F1 §A.1); parse `host/cmake/kc.cmake host/cmake/kc/*.cmake` for `target_link_libraries` and require the allowed names of §2.2 (`Threads::Threads` **added**; `kc_p2_trace` **added**, as a link name of `kc_p2_tests` and `kc_trace_run` only, amendment 58); the `nm` check lives in the `old` stage |
| 5.11-5 no RatOS text | active, **scoped** | `git ls-files host/test/kc/ref host/test/kc/golden host/test/kc/tape host/test/kc/out host/test/kc/fuzz` is empty; `git grep -F -e 'gcode_macro RatOS' -e 'RATOS_' -e PRIME_BLOB -- host/include/ph/kc host/src/kc host/third_party/klipper_chelper host/third_party/klipper_libm host/test/kc host/tools/kc_ref host/tools/kc_cmp host/tools/kc_num host/tools/kc_g3 host/tools/kc_twin host/tools/kc_gate host/tools/spikes/kc_timing` is empty (the whole-repo grep of the spec fails today on `host/tools/ratos_oracle`, F1 §0.6b); `git ls-files '*printer.cfg' '*RatOS.cfg' '*ratos-variables.cfg'` is empty (no `host/test/kc` pathspec: a directory pathspec lists every file below it; amendment 55); `git ls-files 'host/test/kc/*.cfg'` is empty (bare configs are `.kcfg`) |
| 5.11-6 vendored | active | every file under `klipper_chelper/` and `klipper_libm/` except `MANIFEST.sha256`, `VENDORED.md` and `PATCHES/` has its sha256 in the directory's `MANIFEST.sha256` (key = path relative to the directory); each `klipper_chelper/*.c` still contains a licence line (any of `GNU GPLv3`, `SPDX-License-Identifier`, `Copyright`); `klipper_libm/` has a `COPYRIGHT` file and a `VENDORED.md` that contains the word `licence` or `license` (musl's `src/math/*.c` carry no licence comment, so no line is required in them; amendment 57); `PATCHES/` absent or each patch lists reason and removal gate; the files under `host/src/kc/shim/` are exactly `kc_shim.h kc_shim.c` |
| 5.11-7 numerics | active | the cluster compile commands of `ph_kc*` targets (read from `compile_commands.json` of a `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON` job in the `old`/`build` stage) contain `-ffp-contract=off` and no `-ffast-math`; `git grep -nE '\bfloat\b\|long double\|\bpow\(\|std::pow\|\bexp\(\|\blog\(' -- host/src/kc host/include/ph/kc` has no hit outside `host/src/kc/pynum/` and `host/include/ph/kc/pynum.h`/`kc_libm.h`; the guard itself never runs Python: when `host/tools/kc_num/numerics_lint.py` exists it prints `numerics_lint present (run by the gate stage paths on the cluster)`, else `stub: numerics_lint absent`; the lint (P1 owns it; exit 0 = ok; it finds a Klipper tree by `--klipper`, `$KC_KLIPPER`, `$KC_INPUTS/klipper/klippy`, then the R4 kit; an unlisted site fails) runs as the cluster job `${GP}paths-lint` inside the shared stage `paths` (amendment 45) |
| 5.11-8 blocking | active, scoped to `host/src/kc` and `host/include/ph/kc` only (tests and tools may use threads and clocks); `switch_to(` is also allowed in `host/include/ph/kc/fiber.h` (the declaration) | wall-clock names (`std::chrono`, `clock_gettime`, `gettimeofday`, `esp_timer`, and the regex `(^|[^A-Za-z0-9_])time\(`, which does not match `set_time(` or `fill_time(`) only in `host/src/kc/rt/clock_real.cpp`, except that `std::chrono` alone is also allowed in `host/src/kc/rt/poller_real.cpp` (its timed condition-variable wait needs a duration; it reads no clock there; amendment 46); the blocking-name pattern of F4 §7.2.2 (`sleep usleep nanosleep sleep_for sleep_until condition_variable pthread_cond pthread_create std::thread this_thread sem_wait vTaskDelay xSemaphoreTake ulTaskNotifyTake swapcontext makecontext`) only in `fiber_thread.cpp`, `clock_real.cpp`, `poller_real.cpp`; `switch_to(` only in `reactor.cpp` and `fiber_*.cpp`; `(while\|for) *\(.*monotonic\(\)` only in `reactor.cpp`; no `thread_local`; no `std::rand`; no `unordered_` in files that write channels (`chan_m.cpp`) |
| 5.11-9 allow-list, live twins | allow-list active (`kc_cmp compare --gate`; check i also shape-checks `allow.json` when present (an absent file passes and is no stub); check j shape-checks `refs.sha256` when present, its keys sorted and unique under `LC_ALL=C sort -c -u`, i.e. bytewise like Python `sorted`; amendment 55), live-twin count a **stub** (prints `stub: NOT_BUILT_LIVE count (until plan 4)`) | |
| 5.11-10 old gates | active in the `old` stage (counts of §5.4) and `kc_cmp manifest --check` internal consistency | |

---

## 6. Worktrees, branches, merge order, gates, cluster use

### 6.1 Worktrees and branches

`stage2-core` (worktree `/home/joseph/klipper-esp32-full/wt-stage2`) is the integration branch; its HEAD at the time of writing is `9fdc22e` over base `62b947b`. The controller commits the plan files on it (and the untracked `docs/superpowers/plans/2026-12-02-stage2-roadmap.md`), then T0 runs on `s2-t0` and is fast-forwarded in. Tracks fork afterwards.

| Track | Branch | Worktree (beside `tools/`, so `W/../tools` resolves, `gate.sh:30`) | Must pass before merge |
|---|---|---|---|
| T0 | `s2-t0` | `/home/joseph/klipper-esp32-full/wt-s2-t0` | `kc_check_paths.sh` ok; `kc_tests` builds `kc_testmain` and `kc_t0_tests` on the cluster (`./kc_t0_tests` ends `6 passed, 0 failed, 0 skipped`); `old` stage passes; `kc_gate.sh --dry-run G0` lists stages |
| P0 | `s2-p0` | `/home/joseph/klipper-esp32-full/wt-s2-p0` | `G0` |
| P1 | `s2-p1` | `/home/joseph/klipper-esp32-full/wt-s2-p1` | `G1` on its own branch; `G2` after rebase on `stage2-core` containing P0; `G1` and `G2` again on the merged tree |
| P2 | `s2-p2` | `/home/joseph/klipper-esp32-full/wt-s2-p2` | `G3` on its own branch; stage 6 (`crosscheck`) on the merged tree once P0 is in |
| P10 | `s2-p10` | `/home/joseph/klipper-esp32-full/wt-s2-p10` | `GCH` after P1 is merged (stage 2 `pc` also needs P0/P1's `kc_replay` for the cross-check); before that its day-one work runs on the D2 scenarios |

Create with `git worktree add -b s2-p1 /home/joseph/klipper-esp32-full/wt-s2-p1 stage2-core`. Commits stay local; nothing is pushed (roadmap). A phase merges only when its gate passes on its own branch and on the merged tree (SPEC 5.10).

### 6.2 Merge order and hand-offs

`T0` -> `P0` -> (`P2`, `P1` in either order) -> `P10`. Hand-offs between tracks that cannot share files:

- P0 publishes to `/shared/home/hpc/ratos-esp/kc/handoff/` (read-only for the others) as soon as it has them: `w1.tape.jsonl`, `w1.m.jsonl` (raw), `skr2.dict`, `scenario/` copies, `HANDOFF.sha256` (the directory is made read-only; consumers verify what they copy). P1 and P10 copy what they need into their own gitignored `host/test/kc/tape/` and `ref/`. The first deliverable of P0 after T0 is the W1 virtual run with the full tape (setup calls included): it unblocks P1's G2 and P10's replay.
- P1's vectors (V3) need P0's `variants.py`; P2's stage 6 needs P0's `vtime.py`; P10's cross-check needs P1's `kc_replay`. Those stages run only on the merged tree; branch runs print the `partial` note (§5.4).
- `refs.sha256`: P0 seeds it on its own branch (P0.12 Step 3), being the first writer when no other track has committed it; from the merge of P0 on it is written only by the merge controller after each merge with `kc_cmp manifest --add` for that track's keys (the run for P0 at M.1 Step 1 is idempotent, no diff expected; amendment 64).

### 6.3 Where jobs run

| Job | Where | How | `--name` |
|---|---|---|---|
| C++ build and tests, x86-64 (default) | `jogewindows`, Alpine (musl, g++ 15.2, 8 cpus): `JOGELAB_NODE=jogewindows` exported by the gate | `host/tools/jogelab-test.sh --name <n> --target <t> --run './<t>'` from the worktree; only `host/` is copied, `/shared` is not the real share inside this job (F1 §0.3), so every file a test reads is under `host/test/kc/` | `${GP}g<N>-<stage>` |
| C++ glibc x86-64 | `jogelab-vm` or `beelink` (`JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000`, g++ 15.2, glibc 2.43) | same script | `${GP}g<N>-glibc` |
| C++ aarch64 | `macstudio`: `JOGELAB_NODE=macstudio JOGELAB_CPUS=5 JOGELAB_MEM=6000` (conda g++ 15.3) | same script | `${GP}g<N>-a64` |
| Node triples | `JOGELAB_NODE` replaces only the node: CPUs and memory still come from the picker (8/9000 for a new name), which Slurm rejects on a small node. Always set all three, the table of `jogelab-test.sh`: jogewindows 8/9000, macstudio 5/6000, jogelab-vm 4/3000, beelink 4/5000, mini-s 4/2300 (`kc_jt` in `lib.sh` reads `JOGELAB_NODE` from the environment, default `jogewindows`, and takes CPUS and MEM from one table unless both are already set; a consumer writes `JOGELAB_NODE=macstudio kc_jt ...`; amendment 56) | | |
| 30-minute cap | every `jogelab-test.sh` job is capped at 30 minutes (`jogelab-build.sbatch:20`); `kc_noble.sh` defaults to 1 cpu and 10 minutes, so every heavy noble job passes `--cpus`/`--time` and runs its items under `xargs -P <cpus>`; long sweeps are split into several jobs (by seed range or by mode), one `--name` each; a job that ends on a Slurm timeout fails its stage | | |
| Klipper, `kc_ref`, libm reference binary (glibc 2.39), G3 Python harness | noble sandbox on `jogewindows` only | `kc_noble.sh` (§5.3) | `${GP}g<N>-ref` |
| Pure-Python (kc_cmp tests, generators with no cffi) | any node | `/home/joseph/klipper-esp32-full/tools/jogelab-py.sh --name <n> -- <cmd>`; sharded line-per-item batches with `tools/jogelab-shard.sh` (CPython sums/rounds) | `${GP}g<N>-py` |
| ESP-IDF build, QEMU | `jogewindows` only (x86-64 binaries; joge-pi cannot run them, F5 §A.1) | `sbatch -p fast -w jogewindows`, sourcing `/shared/home/hpc/ratos-esp/idf/env.sh` (never `export.sh`), `IDF_COMPONENT_MANAGER=0`; the project is copied to `/var/tmp/<name>` first | `${GP}gch-<stage>` |
| Real-time reruns of the reference | `jogewindows` noble, one core each, about 7 s per run (F2 §7); G0 stage 4 runs the 28 scenarios in two 4-core jobs (plan 1 Task P0.12) | `kc_noble.sh` | `${GP}g0-real-m`, `${GP}g0-real-cw` |

jogewindows is shared with Joseph's desktop (16 cpus): the batch scripts check the load before filling it and cap at 8 parallel jobs (F2 §0 item and §7: parallel throughput unmeasured, Q9).

---

## 7. Data locations

### 7.1 Gitignored (nested `host/test/kc/.gitignore`)

| Directory | Contents | Producer |
|---|---|---|
| `host/test/kc/ref/<id>/` | normalised reference channels `m m2 k s e` + `meta.json` | P0 `kc_ref` + `kc_chan normalise` |
| `host/test/kc/tape/<id>.tape.jsonl` | tapes T (references and twin cases) | P0, P1 `twin_gen.py` |
| `host/test/kc/golden/` | `skr2_dict.h`; `num/*` (V2, V3); `reactor/*.out`; `chip/*` (packed tapes, op counts); `twin/*` | T0, P1, P2, P10 (each its own subdirectory, no overlap) |
| `host/test/kc/out/<run>/` | outputs of `kc_replay`, `kc_run` (later), gate scratch; keep small: it is rsynced to the cluster on every `jogelab-test.sh` run (only `test/ratos/ref/` is excluded, F1 §C.1) | any |
| `host/test/kc/fuzz/` | reserved for plan 4 | |

Large run outputs (klippy logs, serial files, raw dumps) stay on the cluster under `$KC_WORK` (`/shared/home/hpc/ratos-esp/kc/work/<name>`), never inside `host/`.

### 7.2 Committed

Manifests (`refs.sha256`, `protected.sha256`, `vectors/*.sha256`, `reactor/traces.sha256`, the two `MANIFEST.sha256`), invented scenario inputs (`host/test/kc/scenarios/**`), bare configs (`host/test/kc/configs/*.kcfg`, no RatOS text), `allow.json`, the 20 reactor traces, V1 vectors, PyVlq vectors, the R4 scripts and `print.gcode` (`host/tools/kc_ref/r4/`), the vendored sources, all code and docs. Nothing derived from the owner config or the RatOS tree.

### 7.3 Where inputs are read from at test time

`KC_INPUTS` (cluster, default `/shared/home/hpc/ratos-esp/kc/inputs`), created once by `setup_inputs.sh` by **copying the existing R4 kit** (no download): 

```
$KC_INPUTS/klipper/                 copy of /shared/home/hpc/ratos-esp/s2u/klipper (Rat-OS/klipper 2817b348, full tree, RatOS symlinks made once in this private copy; c_helper.so prebuilt so the first get_ffi does not rebuild, F2 §7)
$KC_INPUTS/venv/                    copy of /shared/home/hpc/ratos-esp/s2u/venv (cffi 1.17.1, greenlet 3.0.3, ..., works only inside the noble rootfs, F2 §1.3)
$KC_INPUTS/owner/{printer.cfg,RatOS.cfg,ratos-variables.cfg}   = /home/joseph/klipper-esp32-full/stage2-groundwork/configurator/out/owner/ (sizes and sha256 match out/owner.manifest.json, F2 §1.4)
$KC_INPUTS/ratos-configuration/     copy of /shared/home/hpc/ratos-esp/s2u/ratos-configuration (the tree that produced R4); its identity with stage2-groundwork/configurator/src/configuration is UNVERIFIED (F2 §1.4): setup_inputs.sh hashes both and prints the difference; the R4 tree is the reference (Q8)
$KC_INPUTS/dict/skr2.dict           = /home/joseph/klipper-esp32-full/skr2-firmware/klipper.dict  (prefix bce533cf2f7164a3)
$KC_INPUTS/dict/linux.dict          = stage2-groundwork/evidence/dicts/linux-process.dict (prefix 60a4233aa7df14b5), rebuilt by r4/mklinux.sh only for comparison of commands (F2 §0.10)
$KC_INPUTS/baseline/                copies (cp -a on the cluster) of the real-time baselines: t4.serial from s2u/out, base.serial, gap0.02.serial, gap0.5.serial, gap2.0.serial from s2d/out; keyed input:baseline/<f> (§4.5)
```

The sandbox sees `/shared/home/hpc/ratos-esp` bound at the same path and `/home/pi` bound to the per-run private tree (`pi/printer_data/config` = the three owner files plus the symlink `RatOS -> $KC_INPUTS/ratos-configuration`; the Configurator wrote the absolute path `/home/pi/printer_data/config/ratos-variables.cfg` into `RatOS.cfg`, F2 §1.4). Parallel runs use separate `pi` trees because `save_variables` writes there (F2 §1.4). C++ tests never read owner or RatOS files in plan 1; they read `host/test/kc/{tape,ref,golden,vectors}` and the compiled-in `skr2_dict.h`.

---

## 8. Open questions (each with the default chosen)

| # | Question | Default |
|---|---|---|
| Q1 | Jitter range and seeds for the real-time reruns (SPEC 5.8.5 "plausible range") | `--jitter-ms 30`, seeds 1-5, G0 stage 4; if a scenario is not class-identical it is listed excluded with its measured divergence |
| Q2 | Python 3.11 and 3.13 interpreter matrix (SPEC 5.2 P0 list; no 3.11/3.13 exists on the cluster, F2 §6) | moved to plan 4 by the roadmap (not a G0 criterion, needs downloads); plan 1 has no step for it |
| Q3 | `PyError` and other exceptions on the ESP (exceptions are off in firmware today, `docs/dev/kjinja-esp32-size.md`; +270 KB if turned on, F4 §5.5) | PC builds throw; the ESP decision stays in stage 4; nothing in plan 1 may depend on `-fno-exceptions` |
| Q4 | musl versus ARM optimized-routines for the vendored libm | musl v1.2.6; switch to ARM `math/` if musl's internal-header shim exceeds about 60 lines (P1 records the size in `kc-as-built-p1.md`) |
| Q5 | Rounding of a feed arrival | exact arrival (D8); `--feed-rounding ms` available; G0 stage 6 reports both; G0 stage 6 prints the verdict line and fails if `ms` is strictly better on any baseline; D8 is a departure from SPEC 5.3.2 VTB a ('rounded up to a millisecond') and is a correction, not a clarification (see the corrections list) |
| Q6 | S-class `min_clock`/`req_clock` for the reference | `null` (cannot be recovered by a Python proxy, F2 §3.2); a patched-`c_helper.so` twin is not built in plan 1 |
| Q7 | `ph_kc_core` (the real core sources) | not in plan 1; plan 2 adds the target and links it into `ph_kc` |
| Q8 | RatOS tree for the reference | the R4 tree on the cluster; hash both trees and record the difference in `kc-as-built-p0.md`, do not edit either |
| Q9 | Parallel throughput of `kc_ref` on jogewindows | at most 8 concurrent noble jobs; measure in G0 stage 3 and record |
| Q10 | QEMU cannot run on jogewindows (missing `libslirp`, `libSDL2`, `libfdt`, F5 §B.4: no root, no apt) | try `-nographic -net none`; if a library is missing the plan names the package to fetch at that point; if QEMU still cannot run, GCH falls back to F5 §C.3 option (3) (D2 harness for evaluation counts per step plus the static call-site table of F5 §C.4) and the report says "soft-double bit-exactness on Xtensa NOT shown"; the gate then ends `GATE GCH: FAIL (qemu)`, it is never passed on the fallback |
| Q11 | Fiber default stack size and fiber cap on the PC | 256 KiB per fiber; cap 16 in the trace interpreter, 64 in `Reactor` by default (`set_fiber_cap` changes it) |
| Q12 | Does the vendored `kin_shaper.c` get a replay case in plan 1 | yes: W1 has `input_shaper_*` rows (F5 §0.6); the D2 scenarios in P10 have no shaper, so P10's op counts for X/Y exclude the shaper wrapper unless the W1 tape is replayed (the table prints which) |
| Q13 | Stack depth and heap of the chip replay driver | `CONFIG_ESP_MAIN_TASK_STACK_SIZE=8192`, replay in `app_main`; if QEMU shows an overflow run it in its own task (F5 §F.2, UNVERIFIED) |
| Q14 | Whether `trdispatch.c` runs (not just links) under FreeRTOS pthread | the P10 driver calls `trdispatch_alloc/start/stop` once (a mutex-only probe: with no `trdispatch_mcu` set up `trdispatch_start` returns at once) and reports; Q14 itself is answered by the W1 image, whose replay executes W1's real `trdispatch_mcu_setup/start/stop` rows (P10.6, P10.7 Step 4); not a gate criterion |
| Q15 | Machine-wide: `ph_kc_libm` on aarch64 uses the vendored software `fma`; does it equal the glibc hardware `fma` on every input | G1 stage 4 on macstudio checks 1e8 inputs plus edge cases against the node's `fma`; a difference blocks the gate |

---

## Spec corrections and clarifications (evidence)

Corrections (the spec is wrong about a fact):

1. **SPEC 5.3.2 "PC: ucontext or boost.context"** is not buildable on the default node: `getcontext/makecontext/swapcontext` are undefined references on Alpine musl (the `jogelab-test.sh` default), boost.context headers exist on no node but mini-s, and a ucontext fiber that pauses inside a `catch` block corrupts the exception stack (measured use-after-free under ASan). Evidence: F1 §0.1 and §F.1, F4 §0.1-0.2, §5.1, §5.4. Contract: thread-baton backend (D5).
2. **SPEC 5.2 vendored file list** omits `msgblock.h` (`serialqueue.h:6`, `msgblock.c:10`) and `pollreactor.h` (`trdispatch.c:13`). Evidence: F1 §0.7, F3 §0.1. The shim set is 9 project symbols plus `pthread_mutex_{init,lock,unlock}` plus libc; `get_monotonic` is not needed (F3 §0.2, §1.4).
3. **SPEC 5.9 step 1 "counting double wrapper"** does not compile on the unmodified vendored C (`trapq.h:9`, `msgblock.h:30` anonymous structs, `msgblock.c:41` goto over initialisations) and cannot see literal-only expressions. Evidence: F5 §0.1, §C.3. Contract: `-Wl,--wrap=__adddf3` and the other libgcc entry points on the Xtensa build under QEMU; one image serves steps 1 and 2.
4. **SPEC 5.7 `py_pow2` "e = fma(x,x,-r)"**: the ESP's `fma` is `__muldf3` then `__adddf3`, never fused, so `e` would always be 0. Evidence: F3 §0.5, §4.1. Contract: Dekker/Veltkamp error term (checked on 6,000,000 values: no differing case has `|e|` below `0.45 ulp`, F3 §3.5); `kc_fma` is only for the libm variants on the PC.
5. **SPEC 5.7 libm "ARM routines with fma"**: of the 21 FMA instructions in glibc's `pow` only 3 are explicit; 18 are GCC contractions (exp 9 and log 23 are the same story), so explicit-`fma` plus `-ffp-contract=off` alone would not reproduce the reference. Evidence: F3 §0.3, §3.3. Contract: derived copies with `kc_fma` at the listed sites, accepted only by G1.
6. **SPEC 5.11-1** omits `host/CMakeLists.txt`, plan files and any nested `.gitignore`; **5.11-5** as worded fails today because `host/tools/ratos_oracle/{README.md,contexts.py,effects.json,fetch_refs.py,oracle.py,runtime_oracle.py}` contain the markers; **5.11-1 with `git merge-base`** becomes vacuous after the merge into `ratos-on-esp`; **5.11-3** omits `json_mini.cpp`; **5.11-4** omits `shaping.h` and `Threads::Threads`. Evidence: F1 §0.6, §A.2, F4 §7.2.3. Contract: §5.5.
7. **SPEC 5.3.1 "three 'Pausing toolhead' lines per run"**: t4 and t5 have four (stepper_z, stepper_x, stepper_y, extruder; `C:s2u/out/t4.log` lines 6302-6305), t2 and t3 have three. Evidence: F2 §0.9.
8. **SPEC 5.3.2 invariance test "all must be class-equal to the reference"** cannot hold against a cost-0 reference: any cost of 0.5 ms or more changes W1 itself (3 lines, D22 gets 3 messages). Evidence: F2 §0.3, §8.3. Contract: per-cell references (D9).
9. **SPEC 5.1 "C 45 = the 40 config lines plus the 5 init `queue_digital_out`"**: the 40 includes three `query_analog_in`; the config text proper is 37 lines (37 + 3 + 5 = 45). Class sizes are right. Evidence: F2 §5.1.
10. **SPEC 5.8.1 "same channel writer module so formatting cannot differ"** cannot be literal: `kc_run` is C++. Contract: producers write raw data, one Python normaliser derives the rest (D6).
11. **SPEC 5.8.4 G0 "three runs ... identical on all channels"**: the file order of cross-queue messages differs between virtual runs from dump line 3662 (class-equal); blocks 1873, 1912, 1918. Identity is judged per class for M; the canonical file order (§4.2) makes the check byte-exact. Evidence: F2 §0.5, §3.1.
12. **SPEC 5.8.1 tape T "serialqueue_send calls"**: the steppersync batch (5,124 messages) goes C-to-C (`stepcompress.c:823`) and is invisible to a Python proxy; the F2 proof-of-concept tape omits every setup call, so it cannot be replayed. Contract: log all calls with typed arguments (D7); S-class reference clocks are `null`. Evidence: F2 §0.6, §3.2; F5 §0.5.
13. **SPEC 5.4.4 / G0 round trip "re-encode every reference message by `MessageFormat.encode`"**: re-encoding from decoded text fails by construction (`PT_uint32.parse` masks to 32 bits; 88 of the 217 Python messages carry an int outside 32 bits). Contract: capture the Python ints with hooks on `MessageFormat.encode`/`encode_by_name`. Evidence: F2 §0.7, §3.4.
14. **SPEC 5.9 step 3 "whether `__adddf3`... are in ROM is unverified"**: they are (ROM script `esp32s3.rom.libgcc.ld`; only `__fixunsdfdi` comes from `libgcc.a`). **SPEC 5.2 "`trdispatch.c` builds on ESP pthread (unverified)"**: it compiles and links (not run). **SPEC 5.7 "aarch64 failure cause not investigated"**: it is FMA contraction in the extruder-with-pressure-advance path, not the cast. Evidence: F5 §0.3, §A.4; F3 §0.8, §8.
15. **SPEC 5.5/5.8 `msgproto.cpp` reuse**: `MsgProto::decode` handles responses only and every repo VLQ decoder is 32-bit, so the comparator side and `kc_digest` need their own dictionary and decoder (§3.2). Evidence: F1 §0.10.

Clarifications (the spec leaves it open; not corrections): feed arrival rounding (D8), EOF time per scenario, cost charge points, `cpu_per_1000_steps` charging rule (§3.3 VTB 6), `add_test` policy (D3), chelper without `-fwhole-program` (§2.2), `ph_kc` as an INTERFACE umbrella (D4), bare-config extension (D12), nlohmann confined to tools (§2.2), `py_*` exception types (§3.1).

---

## Changes after the plan authors

Each entry amends the section it names (several are also applied in place above) and wins over any older wording. "Why" is one line. Entries marked RECONCILED settled a conflict between two tracks; the losing track's task text was edited in the plan to match.

**From the T0 and P0 author**

1. §1.1, §2.2: T0 also creates `host/cmake/kc/t0.cmake`, `host/test/kc/t0/{test_registry.cpp,run_registry_checks.sh}` (executable `kc_t0_tests`, unit prefix `t0_`, 6 tests) and `host/tools/kc_gate/{test_gen_dict.py,test_check_paths.sh,test_gate.sh,cc_check.sh}`. Why: T0 needs tests that run on the cluster; all paths are inside guard 5.11-1. The §6.1 T0 row now reads "kc_tests builds kc_testmain and kc_t0_tests".
2. §2.1: `kc_target` appends to `KC_OWN_TARGETS` and `KC_ALL_TARGETS`; `kc_test_exe` appends to `KC_TEST_EXES` and takes `DIR` relative to the host source dir; `kc_testmain` is created through `kc_target`. Why: the contract never said who fills `KC_ALL_TARGETS`, which `kc_tests` depends on.
3. §5.4: stage-table protocol (lib.sh stage lists, `stage_<G>_<name>` functions, shared `paths` and `old`, `kc_partial`, pass rule) and the compile-commands check inside the `old` stage (`cc_check.sh`, no Python in the job image). Why: the contract fixed the stage lists but not how the gate scripts plug into the dispatcher, which T0 must list with `--dry-run` before they exist.
4. §5.5: check letters a..j = 5.11-1..10; `stub: <what>` lines; clean-tree T0 line `kc_check_paths: ok (10 checks, 3 stubs)`; `--print-protected`; check g is the grep scan (the lint itself runs on the cluster, amendment 45); check i also shape-checks `allow.json`; check j shape-checks `refs.sha256`. Why: P1 and P10 need the exact stub and CLI behaviour.
5. §5.2: `kc_cmp compare --p1-only`; criterion tags (`P1 payload`, `P2 args`, `P2 count`, `P3 clock`, `P4 allow`, `P5 derived`, `P6 rpi`, `partition`, `T tape`, `E events`, `K text`, `S status`, `STALE`); P3 and the partition check run only when both sides are non-null. Why: G0 stages 4 and 6 compare a virtual reference with raw serial files that carry no Python ints, clocks or queue ids.
6. §1.2: P0 also creates `host/tools/kc_ref/poc/` (verbatim F2 proof of concept), `kc_ref/handoff.sh`, `kc_ref/roundtrip.py`, `kc_ref/test_*.py`, `kc_scn.py gen-cost`, `deframe.py --as-m --first-c N`; `kc_ref_all.sh` takes a cluster output directory. Why: §1.6 named starting material without a destination; round trip and hand-off needed owners.
7. §4.2: canonical key order, `text`, S-record numbering (one S record and one GLINE per dispatcher handler invocation). Why: writer, comparator and replay must agree byte for byte.
8. §4.1 and F2 §2.5: the drain barrier calls the raw lib, so W1 logs 36 distinct functions and 15,335 call rows. Why: F2 miscounted its own list; the barrier must not pollute the replay tape.
9. §6.2: the hand-off directory also holds `HANDOFF.sha256` and is read-only.

**From the P1 author**

10. §3.4, §3.6, §3.5: `RecordingSink::Rec::case_id` and `set_case`; `Digest::set_tags` and `reset`; `ReplayOptions::on_case_done`; `class SinkQueue`; the shim never calls the "Memory leak" `errorf`; `serialqueue_send` calls the sink with `is_batch_member=0`. Why: multi-case twin tapes, one digest line per case, and an adapter from the shim callback to `McuSink` were missing.
11. §3.2: test `cmdenc_text_vectors` is renamed `replay_cmdtext_vectors`; `command_count()` and `response_count()` count the keys of the file's `commands` and `responses` objects. Why: G1 stage 2 runs prefix `cmdenc_` without P0's reference files; the two default messages are already keys of the real dictionary.
12. §1.3: added `host/src/kc/pynum/kc_musl_compat.h`, `host/test/kc/p1/{p1util.h,numstream.h,test_sha256.cpp,test_numstream.cpp,test_pynum_sumround.cpp,test_chan_m.cpp}`, `host/tools/kc_num/seed/{powcmp.c,harness.c,py/{sum_model.py,pow2_shortcut.py}}` (`ifunc.c` and `py/probe_py.py` are not copied, amendment 72), `host/tools/kc_twin/twin_cmp.py`; `sha256.h/.cpp` and `ph_kc_codec` are created in P1.6; `digest.cpp` lives in `src/kc/replay/`.
13. §4.7: V1 and V2 rules (see the edits in place): `variant` and `host` fields, `py_pow2_feed_differs.jsonl`, NaN and pow2 hashing, sum and round draw rules, glibc `pow(x,2.0)` as the `py_pow2` reference. Why: `jogelab-shard.sh` runs the node's own CPython and libc (2.43 on several nodes), not the reference libm.
14. §5.3: `kc_num_stream --fn fmacheck` and `--recorded`; `kc_digest` derives class S by name. G1 stage 2 also runs `numstream_`; G2 stage 2 runs `replay_ chelper_ shim_ digest_ chanm_`.

**From the P2 author**

15. §3.3: `kNow` and `kNever` are defined in `clock.h`; `VirtualPoller::set_feed_rounding_ms` and its registration filter; fiber, destructor and pre-`run()` async semantics fixed. Why: `feed.h` needs `kNever` before `Reactor` exists; VTB rule 3 names the ms variant; the contract was silent on the rest.
16. §2.2, §1.4: STATIC target `kc_p2_trace` (trace interpreter and `ScriptPoller`) linked into `kc_p2_tests` and `kc_trace_run`; new files `test/kc/reactor/trace_main.cpp`, `test/kc/p2/{p2util.h,test_reactor_io.cpp}`, `host/tools/kc_g3/test_g3.py`. Why: `kc_test_exe` cannot take extra sources and `kc_testmain` already supplies `main()`.
17. §4.6: `golden/reactor/gen_traces.tar.gz` and `gen.sha256` replace 2000 per-seed outputs; `run_all.sh` modes; `g3_trace.py --reactor-class`. Why: `golden/` is rsynced on every `jogelab-test.sh` run; the C++ job has no Python to regenerate traces.
18. §5.5-8: `switch_to(` is also allowed in `fiber.h`. RECONCILED with T0: guard 8 is scoped to `host/src/kc` and `host/include/ph/kc` (P2's tests use `std::thread` and `std::chrono`).

**From the P10 author**

19. §1.5, §2.2, §4.9, §5.3: P10 files (`main/pc_main.c`, `tools/ops_report.py`, `tools/test_ops_report.py`, `tools/test_pack_tape.py`), target sources, `kc_p10_d2pack`, `p10.cmake` chelper fallback, KCP1 length-argument and ordinal rules, `host/test/kc/golden/chip/`. Why: a PC executable needs a main; P10 must work on day one before P1's vendored directory exists.
20. §4.8, §5.4: all three digests on every platform; counter definitions `conv`, `cmp`, `total`; extra output lines (`ops-note`, `ops-other`, `errorf`, `trdispatch probe ok`, `KC_P10_*`); the `qemu` stage line carries the reason and the final line is `GATE GCH: FAIL (qemu)`. Why: Q12 needs the table to say whether the shaper was counted; T0's dispatcher prints only the stage name.

**Reconciled by the assembler**

21. RECONCILED (T0 vs P1), SUPERSEDED by 45 (the lint runs on the cluster, not the laptop): `numerics_lint.py` runs with no arguments and exit 0 for guard check g. It finds a Klipper tree in the order `--klipper`, `$KC_KLIPPER`, `$KC_INPUTS/klipper/klippy`, the R4 kit, the laptop copy of the pinned source (a text scan, no cluster needed). P1.7 follows this and also provides `--self-test` and `--sites FILE`.
22. The owner thermistor pairs of §4.7 V1 are dropped from P1 (they need the owner config's sensor parameters) and move to plan 2's G4. G1 stage 5 (V3) still covers the numeric sites of the reference runs.
23. RECONCILED (P0 vs P2): P0's `vtime.VirtualReactor` subclasses Klipper's `reactor.PollReactor`, takes `gc_checking`, exposes the clock as the attribute `now`, creates its poller as `self._poll` in `__init__` (replaceable), and `vtime` imports `reactor` at module level (which imports `chelper`) but calls `chelper.get_ffi()` only in `VirtualReactor.__init__` (through `PollReactor.__init__`); G3 stage 6 (`--reactor-class`) puts a stub `chelper` (`get_ffi()[1].get_monotonic` present) on `sys.path` before importing `vtime`. Why: `reactor.py` imports `chelper` at module level (`reactor.py:7`), so "no chelper import" cannot hold; `limit`, `feed`, `cost_ms`, `cost_per_1000_steps_ms` and `feed_rounding` are plain attributes set after construction (defaults `None`, `None`, 0.0, 0.0, `'exact'`).
24. RECONCILED (P0 vs P1): `kc_chan.normalise_dir` works on a directory that holds only `m.jsonl` (creates `meta.json` with `class_sizes` when absent; `m2.jsonl` optional). P1.19 builds `ref/w1/` from the hand-off's raw `w1.m.jsonl` this way.
25. Every `kc_gate.sh` call puts the gate id first: `kc_gate.sh G1 --dry-run --track p1`. P1's text said `--dry-run G1`.
26. G1 stage 5 without `variants.py` calls `kc_partial "recorded"` (T0 helper), so the merged-tree run fails instead of accepting the partial.
27. G2 stage 2 replays every committed scenario except `w1` that P0 has (`c00`, `m01`-`m20`, the W variants), not only `m` and `h`, and prints the list.
28. Fetch steps carry exactly the marking **Download: needs Joseph's yes before running.** (P10's step 1 and 4 and P1's step 1 and its fallback).
29. RECONCILED (P0 vs P1): `kc_cmp compare` reads only the channel files named by `--channels` from directories that are already normalised (`kc_cmp normalise` is run on a `kc_replay` output directory before the compare); `meta.json` is optional. Q2 (the Python 3.11/3.13 matrix) moved to plan 4 as the roadmap says.

**From the review round (assembler, second pass)**

30. §5.5-3, §5.5-8: firmware files are keyed by git blob id in `protected.sha256` (no firmware file body is read: `settings.c` holds the Wi-Fi lines); guard 8's `time(` pattern is `(^|[^A-Za-z0-9_])time\(`. Why: hard rule 2; `set_time(` is a binding facade name.
31. §3.4, §3.5: `McuMsg` clocks of a from_python message are the pre-clamp values of the `serialqueue_send` call; only batch members are clamped. Why: the reference takes them from the pre-clamp tape row (trsync_start etc. pass reqclock above 2^31).
32. §3.3 VTB 6, §4.1: GLINE and the per-command cost charge happen once per handler invocation in one idempotent dispatch-site wrapper (attribute `kc_wrapped`); `GCodeCommand.__init__` is not wrapped. `DRAIN` has no payload; `drain_waited_ms` goes to `meta.json`. Why: rename_existing re-registers wrapped handlers; `create_gcode_command` runs outside dispatch; a wall-clock number in the tape broke byte identity.
33. §2.1, §2.3, §2.2: `kc_test_exe`/`kc_tool_exe` append to `KC_OWN_TARGETS` and `KC_ALL_TARGETS` themselves; `kct::show` is a template over all integral types plus double, string, `const char*`, pointers, `vector<string>`; `m` is linkable on `kc_p10_replay` and `kc_p10_d2pack` only. Why: otherwise `kc_tests` never builds `kc_t0_tests`, `KC_CHECK_EQ(2+2, 4)` is ambiguous, and `-lm` fails guard d.
34. §5.3, §6.3: `kc_noble.sh --fetch` bases are relative to `$KC_WORK`; `KC_SRC` is the copy root; missing sync paths are skipped; `KC_INPUTS` falls back to the R4 kit; node triples are always set together; heavy noble jobs state `--cpus`/`--time`. Why: P1's fetches brought nothing back, tracks start before P0.1 creates `$KC_INPUTS`, `JOGELAB_NODE=jogelab-vm` alone asked for 8 CPUs on a 4-CPU node.
35. §2.2 `ph_kc_libm`: `-U__FP_FAST_FMA -U__FP_FAST_FMAF -DTOINT_INTRINSICS=0`. Why: musl picks algorithms by these macros; aarch64 defines the first by default.
36. §4.5: explicit manifest key set and `UNKEYED`; §4.7: V1 `py_int_clock`/`py_int_round` families, Dekker range guard, V3 covers thermistor log/exp/pow kinds; hex floats are written in the canonical 13-digit form. Why: spec 5.8.5 and 5.8.4 G1 wording.
37. §5.4 G0 stages 4-7: screening of every committed scenario into `acceptance.json`, sensitivity for every accepted one, `--rpi-dict` in the round trip, a rounding verdict that fails when `ms` is better; G2: P0 commits 20 M-class scenarios `m01`-`m20` (28 scenarios in all), G2 stage 2 compares every M-class replay's S class with its reference, and `KC_G2_MIN_SCENARIOS` defaults to 20 (M-class tapes, W1 separate), so the merged-tree G2 meets SPEC 5.8.4 with no partial; only a branch lacking P0's corpus prints `partial: <n> of 20 scenarios` (through `kc_partial`); stage and stub wording. Why: spec 5.8.4 G2, 5.8.5, 5.8.8 and Q5.
38. CORRECTION of SPEC 5.3.2 VTB a: D8 (exact arrival) departs from 'rounded up to a millisecond'; this is a correction, backed by F2 §8.3 and re-checked by G0 stage 6, not a clarification.
39. Rule 4: `host/tools/kc_check_paths.sh` is exempt from the marker-word scan. Why: it must name the words it greps for.
40. DEFERRED to plan 5, with the reason: the spec 5.4.4 sentence about running the P0 corpus through the repo's 32-bit `MsgProto::encode` and listing the byte-different classes is not a plan-1 step (plan 5 is where stage 4 replaces the encoder; `ph_kc_codec` already links `msgproto.cpp`, so plan 5 only adds the run and the list); the G0 round trip covers Klipper's encoder and the PyVlq model only.
41. §5.5-7, P1.7: `numerics_lint.py` scans the owner-path module set named in the `# modules:` header of `numerics_sites.txt` for the full SPEC 5.11-7 pattern list (`sum( round( ** pow( // % math. int( sorted( random`), the table has an owner column, and `--self-test` injects an unlisted `int(` and ` // ` site. Why: a scan limited to `**`, `sum(`, `round(` could never fail on the other patterns.
42. §5.2/§5.1 (P0): `roundtrip.py` takes `--rpi-dict` and checks `m2.jsonl` with it; `screen.py` results are aggregated into the committed `host/test/kc/acceptance.json`; `kc_ref_all.sh` takes `--tag`. §5.4 GCH (P10): subcommand `KP pack` packs every committed-tree tape into `CH/<id>.kcp1`; stage 2 (`pc`) runs all of them and stages 3-6 run the D2 packs plus the QEMU set `KC_GCH_QEMU` (default `w1,m01,m02,m03,m04,m05`; amendment 44). Why: the round trip of the rpi stream, spec 5.8.5 screening, three runs that must not share a work directory, and a merged-tree GCH that can pass.
43. SUPERSEDED by 47 on the digest point. §3.5 P10: the opcode-5 (`serialqueue_send`) row is executed with unclamped clocks, as in P1 (it no longer reaches the digest, 47). Download steps: the optimized-routines fallback and the conda-forge libraries are two-part (lookup, then fetch) with the pin written in by the controller before Joseph is asked.
44. §5.4 GCH, §5.4 laptop rule, `bare1.kcfg` (controller decisions of 2 Dec): GCH stages 3-6 run the D2 packs and the QEMU set `KC_GCH_QEMU` (default `w1,m01,m02,m03,m04,m05`), stage 2 all 28 tapes (11 QEMU runs, about 80 minutes worst case, unchanged by the 20-scenario corpus); the laptop runs only `git`, `ssh`, `rsync`, the T0 shell self-tests, the `kc_check_paths.sh` text scans and (45) text filters over files already on the laptop (the old "light Python" is gone); `bare1.kcfg` also holds `[firmware_retraction]` (for `m17`), `position_max: 200` and `min_extrude_temp: 0`. The owner thermistor pairs (amendment 22) and the 32-bit `MsgProto::encode` run (amendment 40) stay outside plan 1 and are tracked in the roadmap. Why: G2 must meet SPEC 5.8.4 inside plan 1, and the cluster-only rule has no exception beyond the text filters stated in the plan's Global Constraints.

**From the round-2 review (assembler, third pass)**

45. §5.4 laptop rule and `paths` stage, §5.5-7, amendments 4 and 21, P1.7, T0.2, T0.3: `numerics_lint.py` runs on the cluster, not on the laptop. Guard check g is the grep scan plus the line `numerics_lint present (run by the gate stage paths on the cluster)` (or `stub: numerics_lint absent`; the stub count is unchanged); the shared stage `paths` also requires a clean working tree (`git status --porcelain` empty), prints `paths head <commit>` and runs `JP --name ${GP}paths-lint -- python3 -I host/tools/kc_num/numerics_lint.py`. The laptop may run text filters over files and job output already on it (`grep sed awk cmp diff base64 sha256sum wc`). Why: Joseph's rule "always use the cluster" has no Python exception; a gate verdict must name the commit the working-tree jobs validated.
46. §5.5-8: `std::chrono` is also allowed in `host/src/kc/rt/poller_real.cpp` (its timed condition-variable wait needs a duration; no clock is read there); the other wall-clock names stay confined to `clock_real.cpp`. T0.2 gains a fixture for it (and a failing twin in another file). Why: P2.4 could not satisfy guard 8 as written.
47. §3.6, §4.8, §4.9, §3.5 (P10), supersedes 43 on the digest point: the digest (`D_pay`, `D_full`, `D_batch`, `msgs`, `queue_step`, `set_next_step_dir`, `steps`) is fed by `send_batch` members only, in P1's `kc_replay` (a tee `McuSink`) and in P10's driver; opcode-5 (`serialqueue_send`) rows are executed and counted (`pysends`) but never hashed. P10 prints a separate line `rets scenario=<id> case=<k> n=<n> pysends=<n> D_ret=<64 hex>` (SHA-256 over the return values of the rows that return one) compared across x86-64, aarch64 and the chip, so the soft-double `sqrt` of `stepcompress_find_past_position` is compared and not only message bytes. `KCP1` handle ordinal `0xFFFF` is `NULL`. `input_shaper_set_shaper_params` is `sk, char axis, int n, double[] a, double[] t` (the length argument precedes two arrays of equal length). `kcp_shim_set_batch_end_cb` is the P10 batch-boundary hook (no `0xFF` for an empty flush). Why: contract §3.6 and §4.8 said S-only, P10 said otherwise; real tapes carry NULL handles; D2 never called the sqrt path.
48. §3.3 VTB 1 and 3, §2.1, §4.6, §4.2 `meta.json`: VTB rules carry the registration filter (the feed fd is reported only while registered with `in`; the clock still jumps to the arrival), identical in `VPoll` and `VirtualPoller`; `kc_apply_flags(tgt)` (no list append) is called by `kc_target`, `kc_test_exe` and `kc_tool_exe`; the §4.6 event list gains `SYSPAUSE SYSPAUSERET NOSUCH ALREADY GIVEUP`, `ORDER` prints `?` for any timer the trace did not name, the default `maxpoll` is 10000; `meta.json` carries the volatile fields `wall_s` and `rss_kb` (hashed away by the manifest); `TapeWriter.suspended()` keeps the S hook's status queries off the tape. Why: round-2 findings R2-01, R2-05, P2-03, P2-06, R2-10, R2-15.
49. §4.5, §5.2, §7.3, §5.1: manifest key classes `third_party/klipper_chelper/<f>`, `third_party/klipper_libm/<f>` (against `host/`), `input:klipper-tree`, `input:baseline/<f>` (the five real-time baselines, copied into `$KC_INPUTS/baseline/`), `MISSING <key>` (exit 3) for a listed repo file that is absent, `UNKEYED`, meta volatile fields, `--update` keeps `# ` lines; `kc_cmp compare` reports a channel absent on both sides as `kc_cmp <ch> absent on both [ok]` (the 20 bare scenarios have no `m2`) and takes `--diff-count`; `kc_ref_all.sh` takes `--skip` and `--variant`; scenario id suffixes of the generators are the typed argument text; `screen.py summarize` writes `acceptance.json`, divergences are `[ok]` data lines; the rounding stage names all six baselines and bounds the exact rule by F2 §8.3's values. Why: round-2 findings R2-02, R2-06, R2-07, R2-08, R2-17, gate F3, F4, F9, F19.
50. §5.4 gates (round-2): `GATE_PREFIX` exported; test knobs only with `KC_GATE_TEST=1`; `--branch` rejected with `all` and `--track m`; `ctest -N | grep "Total Tests: 9"`; `cc_check.sh` also rejects `-mfma`, `-march=native`, `-Ofast`, `-funsafe-math-optimizations`, `-ffp-contract=fast` and `-flto` outside the lto directory; G0 stage 1 pins the 28 ids and stage 2 runs the machinery self-tests; G1 stage 4 pins the designed totals and adds the CPython `pow2cpy` job, stage 5 records all 28 scenarios, stage 7 runs the lint self-test; G2 stage 1 generates the dictionary header and the hex-float golden, stage 2 uses G0's own W1 files on the merged tree, compares the C-encoded T messages, requires `errorf=0` and `dict_sha256=ok`, stages 4 and 5 check line counts and that the LTO twin is real; GCH asserts the 28-tape and QEMU-set sizes on the merged tree, `KP qemu` never downloads (`KP qemu-install` does, after Joseph's yes), identity covers `D_ret`; the merge of P0 into `stage2-core` is Task M.1 Step 1 and happens as soon as G0 passes. Why: round-2 gate-soundness, interfaces and track P1/P10 findings.

**Pre-flight amendments (2026-12-02)** (controller rulings on the pre-flight scan of this plan; the sections they name were also edited in place)

51. [T0-NLOHMANN, XC-01] §2.1, §2.2, T0.1: `kc_test_exe`, `kc_tool_exe` and `kc_testmain` call `target_include_directories(<name> SYSTEM PRIVATE third_party)` (relative to the host source dir), so `<nlohmann/json.hpp>` (included by `kctest_json.h`) resolves in every test and tool executable from T0 on. `kc_apply_flags` and the `ph_kc_*` libraries do not add it (`ph_kc_replay` keeps its own, P1.14); guard 5.11-4 is unaffected (it scans includes and link names only). Why: `kc_t0_tests` and `kc_p1_tests` could not compile (no global `third_party` include path exists), and T0 is frozen after it merges.
52. [T0-REG] §2.3, T0.1: `kct::vector_dir`, `golden_dir`, `ref_dir` and `tape_dir` are `inline` functions in `kctest.h`; `KC_CHECK_EQ` shows each side with its own deduced type and `KC_CHECK_BITS_EQ` converts each side separately to `double`, so mixed-type pairs compile; `t0_check_eq_ints_and_strings` pins `KC_CHECK_EQ(std::string("a"), "a")`, `KC_CHECK_EQ((long long)1, 1)` and `KC_CHECK_BITS_EQ(1.0, 1.0f)`; `t0_demo_skip` and `t0_demo_fail` stay among the 6 tests (they assert nothing in a plain run, `run_registry_checks.sh` asserts their effect). Why: the `KCT_*_DIR` definitions exist on the test executable only, so definitions in `main.cpp` (library `kc_testmain`) would be empty (`kctest.h` defaults each macro to an empty string so that `main.cpp` compiles, and `main.cpp` calls none of the four functions); P1 uses mixed-type pairs and T0 is frozen.
53. [G-STUBS, XC-02] §5.5, T0.2: the final line of a clean run is `kc_check_paths: ok (10 checks, <n> stubs)` with `n = 3 - [host/test/kc/refs.sha256 exists] - [host/tools/kc_num/numerics_lint.py exists]`; `test_check_paths.sh` computes `n` inside its clone of HEAD and asserts that exact line (`3 stubs` is the value of the T0 tree only; amendment 4 states that value). Why: G0 stage 2 and M.1 run the self-test on trees where `refs.sha256` (P0) and `numerics_lint.py` (P1) are committed, where the literal `3 stubs` failed.
54. [T0-RUNQUOTE] §5.4 (old stage, amendment 50), T0.3: the run string of the `old` stage contains no single quote (`ctest -N | grep "Total Tests: 9"`, `grep -c "ph::kc"`), and no `JT --run` or `kc_jt` string of any task contains one; `test_gate.sh` check 23 asserts it for the `old` stage. Why: `jogelab-test.sh` line 37 interpolates the string into `[ -n '$RUNCMD' ]`, so a quote truncates `runcmd.sh` and the job silently runs plain `ctest` (an odd number of quotes is a shell syntax error).
55. [T0-GUARD] §5.5 (checks e, i, j), T0.2: (a) the owner-file test of 5.11-5 is `git ls-files '*printer.cfg' '*RatOS.cfg' '*ratos-variables.cfg'` with no `host/test/kc` pathspec and must print nothing; (b) check j tests key order with `LC_ALL=C sort -c -u` (bytewise like Python `sorted`: `ref/w1/m.jsonl` sorts before `ref/w1_gap0.02/m.jsonl`); (c) an absent `allow.json` passes check i and adds no stub (the T0 stub count stays 3); (d) `test_check_paths.sh` runs 22 mutations (M1-M22, the `other.cpp` case being M13) and five fixtures and ends `check_paths tests: ok (22 mutations rejected, clean tree and the five fixtures pass)`; it now also covers check c (a deleted protected file), d (a link name, `m` and `kc_p2_trace` on a wrong target), e (owner file, `.cfg`), f (shim file, missing licence line) and j (unsorted keys). Why: the owner-file test as written listed every file under `host/test/kc`; a locale-aware sort would fail the P0.12 manifest; the final count and M2/M5 text were stale; several check branches had no mutation.
56. [T0-GATE, XC-10] §5.4 (helper protocol), §6.3, T0.3: `kc_jt <name> "<targets>" "<cmd>" [<outfile>]` has an optional outfile (default `$LOG/<name>.out`), reads the node from the environment variable `JOGELAB_NODE` (default `jogewindows`) and fills `JOGELAB_CPUS` and `JOGELAB_MEM` from the §6.3 table unless both are already set in the call's environment (the three reach only that one job and are never exported into the dispatcher's shell, so one call cannot leave numbers behind for the next), so consumers write `JOGELAB_NODE=macstudio kc_jt ...` (no node-triple array); `kc_run <cmd...>` is `run()` of `gate.sh` (prints `+ <cmd>`, honours `--dry-run`, returns the command's status); `kc_noble <args...>` wraps `host/tools/kc_ref/kc_noble.sh` with the §5.3 CLI through `kc_run`; with `KC_GATE_SKIP_SHARED=1` the shared stages print `<stage> skipped (test) [ok]`; the T0 acceptance command is `GATE_PREFIX=s2-t0- bash host/tools/kc_gate.sh G0 --only 9,10 --track p0`, so its job names start with `s2-t0-`. Why: the node never reached the single table of §6.3, consumers call `kc_jt` without an outfile, the protocol needs an `[ok]` on every passing stage line, and `kc_run` and `kc_noble` had no signature.
57. [XC-09] §5.5-6 (check f), T0.2: every file under `klipper_chelper/` and `klipper_libm/` except `MANIFEST.sha256`, `VENDORED.md` and `PATCHES/` has a manifest line (key = path relative to its directory); a licence line (any of `GNU GPLv3`, `SPDX-License-Identifier`, `Copyright`) is required only in `klipper_chelper/*.c`; `klipper_libm/` needs a `COPYRIGHT` file and a `VENDORED.md` containing the word `licence` or `license`; `test_check_paths.sh` has a fixture with populated vendored directories that must pass. Why: nothing said which files are exempt from the manifest or what a licence line is; musl's `src/math/fma.c` has no licence comment.
58. [P2-04] §2.2 rules (link names), §5.5-4 (check d), T0.2: `kc_p2_trace` is an allowed link name, only as a name linked by `kc_p2_tests` and `kc_trace_run` (the target `kc_p2_trace` itself links only `ph_kc_rt`); `test_check_paths.sh` has a fixture that must pass (`kc_p2_tests` and `kc_trace_run` linking it) and mutation M16 (`ph_kc_pynum` linking it) that must fail. Why: amendment 16 added the target and its links but not the guard-4 rule, so check d would have failed P2.7 Step 6 and G3 stage 7, and P2 cannot edit T0's script.
59. [P0-LOAD, P0-SCN] §4.3, P0.1, P0.3, P0.7, P0.9: `kc_scn.load` returns one `gcode` chunk per source chunk (the file text, `at` unchanged), so W1 loads as one chunk; only `gen_gap` splits a chunk into one chunk per line (13 for `print.gcode`); `gen_r2f` and `gen_cost` keep the chunks as loaded, so the committed `w1_r2f*` and `w1_cost2` files hold W1's single chunk and a real-time run draws one jitter value for them (13 for `w1_gap*`); `kc_ref.py` and the P0.9 feeder read scenarios through `load`. The CLI is `kc_scn.py gen-gap --base <scenario file> --gap <s>` (the §4.3 example now names the file; `w1` is its id); `kc_scn.py list <dir>` prints the ids one per line, sorted bytewise, exit 0; `setup_inputs.sh` rsyncs the configurator tree to a cluster scratch directory and hashes it there (never on the laptop). Why: feeding W1 as 13 chunks is a W-gap-like input (spec 5.8.7), W1 would be excluded and G0 stage 4 would fail `w1 not accepted`.
60. [P0-ACCEPT] §5.4 G0 stage 4, P0.9, P0.12: `screen.py summarize` prints one `acceptance <id> accepted|excluded [ok]` line per scenario (sorted) before `acceptance <n> scenarios [ok]`; stage 4 runs it in one noble job `${GP}g0-acc` that writes `acceptance.json`, `ids.txt` (`kc_scn.py list`) and `acc.lines` below `$KC_WORK/out`, fetched as the directory `out:host/test/kc/out/${GP}g0-acc`, and requires the ids on the lines to equal `ids.txt` (`[FAIL: <n> of 28 scenarios screened]` otherwise, first-run and compare path alike); the first run `cp`s the fetched file to `host/test/kc/acceptance.json`, a rerun `cmp`s it. Why: the count was printed, not checked, so a dead screen job could commit and hash a short file; a `--fetch` pair is relative to `$KC_WORK` and copies a directory.
61. [P0-SYNC] §4.5, §5.4 G0 stages 1 and 8, M.1 Steps 1 and 2, P0.5: every noble call that runs `kc_cmp manifest --check`, `--add` or `--update` passes `--sync host/third_party/klipper_chelper --sync host/third_party/klipper_libm` (`kc_noble.sh` skips absent sync paths, so branch runs are unaffected). Why: the noble rsync set holds no `host/third_party`, so on the merged tree every vendored key printed `MISSING` (exit 3) and `GATE G0: PASS` was unreachable.
62. [XC-04] §5.2, P0.5: `compare --classes S,C,...` restricts channels `m` and `m2` to the named classes: P1, P2, P3 and the printed class lines run for them only, P5, P6 and the partition check are skipped, P4 and the other channels are unaffected, the PASS line lists exactly the named classes, a named class absent on both sides fails at class index 0 as `P2 count`; tests `test_classes_filter` and `test_classes_absent_class_fails_p2_count`. Why: P1.19 (G2 stage 2) calls `--classes S` and `--classes T7,T10,T13 --p1-only`, and P0.5 never defined the flag.
63. [XC-05] §4.2, P0.4 (with P1.9 and P1.16): a `%*s` argument is a lowercase hex string in `args` and `kc_chan` prints it in `text` as that hex string verbatim (the dictionary format string tells which parameters are `%*s`), not as a Python `repr`; test `test_bytes_argument_text` (P0.4 now has 12 tests). Reference `text` is derived data (D6); the P1.16 text comparison must convert a decoded buffer to the same hex form before it compares. Why: P1.9 `format_text` prints buffers by Python `repr` and masks unsigned integers to 32 bits, so the reference text and a decoded text differ by construction for records with a buffer or a clock above 2^32.
64. [XC-12] §1.2, §1.6, §6.2, P0.12 Step 3, M.1 Step 1: P0 seeds `refs.sha256` on its own branch as the first writer (no other track has committed it yet); at M.1 Step 1 the controller re-runs `manifest --add` for P0's keys (idempotent, no diff expected, commit only when the file changed) and from then on is the only writer. Why: §6.2 said the controller writes the file after each merge, while P0.12 needs it committed on `s2-p0` for G0 stages 1 and 8.
65. [P0-G0, G-CLEAN, XC-03] §4.5, P0.12: the header lines of `refs.sha256` (`# python 3.12.3` first, then `# klipper:`, `# configurator:`, `# generator:`, `# venv:`) are written by hand on the laptop (text only) before the first `manifest --add`, which on a missing file creates only line 1; `# generator:` is the last commit that touched `host/tools/kc_ref` or `host/tools/kc_cmp`, so a later docs-only commit does not stale it; G0 stages 1 and 8 and the `kc_scn.py list` call run through `KN` (jobs `${GP}g0-inputs`, `${GP}g0-manifest`). P0.12 is ordered commit first, gate second: Step 5 commits `g0.sh`, `refs.sha256`, `acceptance.json` and the as-built note, Step 6 runs `kc_gate.sh G0 --branch --track p0` on that clean tree, and a docs-only follow-up commit is checked by rerunning only `--only 9`. Why: stage `paths` fails on any uncommitted change and reads HEAD, so the gate could not pass before its own files were committed; the hand-off hash check moved ahead of the commit (Step 4).
66. [P1-02] §3.5, P1.13, P1.16: several `SinkQueue`s can be alive over one `McuSink`. The first `SinkQueue` registers one static boundary thunk with `kc_shim_batch_boundary_hook` (guarded, once); the sink callback records the `SinkQueue` that received a batch member in a static current-owner pointer and the thunk flushes exactly that queue's pending members; the `command_queue*`-to-sink-id map is one static map shared by all `SinkQueue`s; a `serialqueue_alloc_commandqueue` tape row (no `sq` argument) is executed through the `SinkQueue` of the first `serialqueue_alloc` row of the case, which calls `McuSink::alloc_command_queue` once per row in tape order. New tests `chelper_two_queues_one_sink` (P1.13) and `replay_two_serialqueues_one_sink` (P1.16). Why: W1 has two `serialqueue_alloc` rows (main and rpi) over one recording sink, the shim's boundary hook is a single process-global slot without a queue argument, and the S-class messages go through the first queue while the last one constructed would own the hook.
67. [P1-05, P1-17] §4.7 (V2 and V3), §5.3, P1.5, P1.6: `kc_num_stream --recorded` and `gen_streams.py recorded --in` print one line per V3 line, the 16 lowercase hex digits of the result's IEEE-754 bit pattern (the V2 NaN and `pow2` overflow rules apply), not a hex float; the committed fixture `host/test/kc/vectors/num/recorded_fixture.jsonl` (all seven kinds), the unit test `numstream_recorded_fixture` and a `cmp` of the two outputs on the fixture in P1.6 Step 4 exercise it on the branch; `kc_num_stream` accepts `--variant none` (required for `sum` and `round`, rejected with exit 2 for `pow exp log pow2`; `numstream.h` has `variant_allowed`, test `numstream_variant_none_rules`); the `round` vector section draws 3,000 extra xorshift64* values (seed 20261202, `n = 0..6`). Why: `hexfloat()` is P1.15's, so the recorded output could not match CPython's `float.hex()` before the merged tree; nothing exercised the seven kinds; the stage-4 lines already carried the variant `none` that the CLI grammar did not accept; the round vector count was undefined.
68. [P1-06, P1-07] §5.5-7, amendment 41, P1.7: `numerics_lint.py` also takes `--modules --owner-cfg DIR`, which prints the one header line `# modules: <tokens>` by a deterministic rule (the six base paths, then `extras/<first word of each [section]>.py` of the owner `printer.cfg` and its includes, then the closure over `load_object(`, `printer.load_object(`, `load_config(`, `load_config_prefix(` and `import` of another module of the tree, sorted bytewise, then `external:` tokens sorted); `--list` prints the `--sites` file's header and one candidate row per site of its path tokens, and the table is fetched back with `--fetch list:host/tools/kc_num`. Only a regular file whose `realpath` lies inside the searched Klipper tree is a path token and is scanned; a module that resolves to a symlink leaving the tree (the RatOS extras) is the token `external:<name>`, with no rows and no source text, and its numeric sites are deferred to the plan that ports it. `--self-test` adds a fixture tree with a `load_object` chain and an external symlink, and the check that no table row holds a marker word. Why: nothing produced the `# modules:` header, and the closure over symlinked RatOS modules would have copied RatOS source lines into a committed file (Global Constraints, rule 4) and made the table depend on the search location.
69. [P1-09] §3.5, §3.6, P1.12, P1.16: `uint32_t kc_shim_fastreader_count(const struct serialqueue*)` is added to `kc_shim.h` (inside the two permitted shim files; the shim test asserts 0 -> 1 -> 0 -> 0); `kc_shim_error_count()` is a process-global counter without reset, so tests and `ReplayResult::errorf_count` use deltas (`errorf_count` = counter after the replay minus counter before it), and `kc_replay`, a fresh process, prints the absolute count as `errorf=<n>`. Why: `errorf_count == 1` held only when no earlier test of the same process had called `errorf`, and the contract API gave no way to see the fastreader list.
70. [P1-10, XC-11] §3.6, §4.1, §5.3, P1.16, P1.17: `ReplayOptions` gets `std::string dict_sha256_hex` (empty = no check; a difference from the tape header's `dict_sha256` is `ReplayResult` exit code 4, error `dict_sha256 differs`); `kc_replay` gets `--allow-dict-mismatch` and passes the compared value, `kSkr2DictSha256Hex` for the compiled-in dictionary or the SHA-256 of the `--dict` file's bytes; the tape header holds exactly the five keys of §4.1 and the twin writes the SHA-256 of the unmodified SKR2 dictionary bytes it reads from `skr2_dict.h` (equal to `kSkr2DictSha256Hex`), which `twin_gen.py --self-test` asserts. Why: the field and the flag were in P1.16's text but in no contract section (rule 1), and an unspecified twin value would have made every shard of G2 stage 3 exit 4.
71. [P1-13, XC-07] §2.2, P1.1, P1.19 stages 1 and 4: `KC_CHELPER_LTO=ON` adds `-flto -ffat-lto-objects` to the compile options of `ph_kc_chelper` and `-flto` to its link options, so the plain `ar` archive links; the job `${GP}g2-lto` configures `../lto` with `-DKC_CHELPER_LTO=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON` and the default side configure-only into `../def-cc` with `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON`, and prints `lto chelper-commands=<n> flto-commands=<m>`, `def chelper-commands=<n> flto-commands=<m>` and `sha256 default=<h> lto=<h>`; stage 4 requires `8 8` and `8 0` and two different hashes. Why: no CMake file and no job script writes `compile_commands.json`, the two binaries were built under two job names without a statement of where both hashes are printed, and an LTO static library of thin objects fails to link under plain `ar`.
72. [P1-15, P1-16] §1.3, amendment 12, P1.1, P1.3, P1.17: `host/tools/kc_num/sites.sh` (P1.3) is a file of §1.3; the seeds `ifunc.c` and `py/probe_py.py` are not copied (no task consumes them; `kc-as-built-p1.md` points to `/shared/home/hpc/ratos-esp/s2p/f3`); `ph_kc_chelper` gets `target_include_directories(... PUBLIC third_party/klipper_chelper)` in P1.1 Step 4; P1.17 adds `host/tools/kc_twin/golden/proxy3.tape.jsonl`, the golden of the check that the twin's own proxy and hex-float writer agree with P0's format. Why: a created file outside the contract, dead committed code, an include directory that §2.2 promised and no step wrote, and a deliberate duplicate with no drift check.
73. [XC-05] §3.2 (last paragraph), P1.9, P1.16: the decoded text of every unsigned PT (`%u`, `%hu`, `%c`) is its 32-bit masked value and only `%i` and `%hi` print signed (P1.9's `invert_step` expectation is 4294967295, pinned by a Klipper-made `Byte` vector in P1.8); `replay_cmdtext_vectors` compares `py:false` records with the reference `text` exactly and `py:true` records with the text rebuilt from `name` and `args` with each unsigned-PT argument reduced modulo 2^32 and every buffer argument as its hex string (the P0.4 rendering of amendment 63), prints `cmdtext compared=<n> py_false=<a> py_true=<b>` and skips no record. Why: the reference `text` of a Python-sent message carries 64-bit ints (a `trsync_set_timeout` clock of 7127679999), the decoder prints the masked 2832712703, and a comparison of the two for every record could never reach 0 failed in G2 stage 2; the bytes are the authority and the text is derived data (spec 5.1, D6).
74. [P2-01, P2-02] §3.3, P2.3, P2.5, P2.7: `Fiber::create` is two overloads, `create(Entry)` (forwards `Options{}`) and `create(Entry, Options)`, because a nested class with default member initializers cannot be used as a default argument inside its own enclosing class (CWG 1397; g++ and clang++ reject `Options opt = {}`); every call form `create(f)` and `create(f, o)` stays valid, and this is the only change to the `Fiber` declaration. `Reactor(Clock&, Poller&, Fiber::Options fopt = {})` is unaffected (`Fiber` is complete there). `FiberCapExceeded` and `ph::kc::trace::TraceMalformed` both carry `using std::runtime_error::runtime_error;` (`std::runtime_error` has no default constructor), and `FiberCapExceeded` also has a default constructor with the message `fiber cap exceeded`; tests catch by type only. Why: the contract header as written did not compile, and P2.3 and P2.5 say to write it verbatim.
75. [P2-10] §3.3, P2.2, P2.3: the comments of the contract headers are guidance, not text to copy: `clock.h` and `fiber.h` contain none of `esp_timer`, `std::chrono`, `pthread_`, `condition_variable`, `std::thread`, `sleep` (guard 5.11-8 scans `host/include/ph/kc`; `esp_timer` is a wall-clock name allowed only in `clock_real.cpp`). The two comments above were reworded in place (`RealClock`: "ESP clock in stage 4"; `Fiber::create`: "stack size is set when the thread is created"). Why: a verbatim copy of the old comments would have failed `kc_check_paths.sh` at P2.2 and P2.3 Step 5.
76. [XC-06, F11] §4.9, P10.4, P10.8: `pack_tape.py` drops `DRAIN` event rows (the exit barrier, which W1 carries twice): no record, not counted in `nrecords` or in the `<k> events` of its output line, never an error, exactly as `kc_replay` skips them; `test_known_bytes` gains a `{"ev":"DRAIN"}` row with the expected bytes unchanged. `--dump` prints one JSON object per record with only the keys `fn` and `a` (implied lengths reconstructed from the array length, handles as `"<struct name>:<ordinal>"`, `null` for `0xFFFF`, doubles as `float.hex()`) or, for an event, `ev` with `i` or `id`; `test_roundtrip` compares `fn` and `a` only; `test_w1_size` without a W1 tape prints `SKIP no w1 tape` and returns without a unittest skip, so the last line is `OK`. Why: the packer defined only READY, GLINE and CASE, so the DRAIN rows of W1 exited 3 or 4 and `test_w1_size`, `KP pack`, GCH stage 2 and M.1 Step 3 failed; the dump format was undefined and an input row cannot equal a dump that stores no `n`, `t` or `r`.
77. [F01, F02, F03, F07, F14, F15] §5.4 GCH, §4.9, P10.3, P10.6, P10.7, P10.8: (a) `expected-x86_64.digest` and `expected-aarch64.digest` hold every `digest` and every `rets` line of the PC runs and `KP pc` compares `D_pay`, `D_full`, `D_batch` and `D_ret` across the two CPUs (`[FAIL: <id> D_pay, D_full, D_batch or D_ret differ]`); the identity stage prints `[FAIL: <id> no expected line]` for a scenario of the set that has no `digest` or `rets` line in the expected file; (b) `KP pc` also prints `pc d2_<n> expire == keep [ok]` or `[FAIL: d2_<n> expire and keep differ in D_pay or D_full]` for the five D2 scenarios, and the `d2_4_keep` FNV exception prints `fnv d2_4_keep <observed hex> [info: libm cos/sin differ from the D2 run, F3 digest 04a4d915e013ca4a]` only while its per-stepper `steps=` and `cmds=` and the S digest `steps=` 445,324 still match; (c) the merged-tree count of 28 `pc <id> x86-64 == aarch64 [ok]` lines counts only ids that do not start with `d2_` (38 lines in all, the failure text stays `[FAIL: <n> of 28 tapes packed]`; M.1 Step 3 keeps its 28 `pc <id> D_pay == kc_replay [ok]` lines, tapes only); (d) GCH stage 2 also runs the track's own checks (`kc_p10_replay --selftest` on `jogewindows` and `macstudio`, `test_pack_tape.py`, `test_ops_report.py`) and prints `pc selftest <node> [ok]`, `pc test_pack_tape [ok]`, `pc test_ops_report [ok]`; (e) GCH stage 6 requires counts with `total > 0` for `w1` and at least one `m<nn>` only without `--branch`: under `--branch` a missing `w1` is the partial note `needs P0 W1 tape` and a missing `m<nn>` the note `needs P0 M tapes`, each note text passed to `kc_partial` once per run, and the P10 branch run ends `GATE GCH: PASS (partial: needs P1 kc_replay, needs P0 W1 tape, needs P0 M tapes)` when nothing else is missing; (f) `KC_P10_STACK hwm_bytes=<n>` prints the raw `uxTaskGetStackHighWaterMark(NULL)` value (ESP-IDF 5.4.1 xtensa returns bytes, so the `*4` of the old plan text overstated it by four), which is the minimum free stack, used = 8192 - n; (g) `GCH_BREAK` is read only with `KC_GATE_TEST=1`, and its negative check is an `--only 5` run that prints the FAIL line and ends `gate: stages 5 done (partial run, no verdict)`, the same run without `--only` ending `GATE GCH: FAIL (identity)`. Why: the rets lines were never stored for the identity diff, the merged-tree count was off by the ten D2 lines, the expire/keep proof and the P10 tools' own tests ran in no stage, stage 6 could not end partial on a branch without M tapes, the stack figure was four times too large, and an `--only` run prints no `GATE` line.
78. [F06, F08, F09, F12, F17] P10.1, P10.2, P10.3, P10.5, P10.6, P10.7 (no section change): `KP stage-chelper` is called first by `KP d2pack`, `KP pc` and `KP image`; `QEMU_EFUSE` is a per-run copy of `/shared/home/hpc/ratos-esp/kc/qemu-efuse.bin` made and exported by `run_qemu.sh` before it sources `qemu-env.sh`, which also adds `/shared/home/hpc/ratos-esp/kc/qemu-libs` to `LD_LIBRARY_PATH` when the directory exists; `run_qemu.sh` waits up to 5 s after the done pattern for `KC_P10_DONE` before killing QEMU (the exit code depends on the first pattern only); `p10_shim.c` defines all eleven symbols of §3.5 and its `serialqueue_send_one` is a one-element `send_batch`; the other int-returning rows hash into `D_ret` as 4 little-endian bytes and handle returns are not hashed; `KP run` and `KP image` use the same list (five D2 ids plus the `KC_GCH_QEMU` members present in `CH`) and `KP image` removes images outside it. Why: a clean worktree could not build the first target, the eFuse path pointed one directory too high and its copy was made after the variable was expanded, `KC_P10_DONE` and the stack line came after the kill, the shim lacked two symbols, five int returns had no `D_ret` width, and a stale image could be run.
79. [P0-ACCEPT, controller ruling after verification] P0.9, P0.12 stage 4, §5.4 G0 stage 4: on the compare path (a committed `acceptance.json` exists) G0 stage 4 compares only the per-scenario accepted/excluded verdicts, not the file bytes: the divergence counts of an excluded scenario come from wall-clock screening and may differ between reruns. `screen.py summarize --committed <file>` prints `committed <id> accepted|excluded` per entry (ids sorted); the stage diffs those pairs with the `acceptance <id> accepted|excluded` lines of the fresh summary and fails with `[FAIL: acceptance verdict differs: <id>]`. The 28-id completeness check, the first-run `cp` and the rule that a rerun never rewrites the committed file are unchanged.
80. [controller, after P1.2/P1.3 review, 2026-12-02] §3.1, §2.2, P1.2-P1.6 (as built, accepted): (a) the renames of `pow exp log fma` (and musl's `__sin __cos __tan` and their long double forms) to `kc_musl_*` are `#define`s in `host/src/kc/pynum/kc_musl_compat.h` placed after the host includes, not `-D` compile definitions, because `-D` breaks glibc's `math.h` on glibc nodes; the "every defined symbol starts with kc_" check (`nonkc=0`) is unchanged; (b) `klipper_libm/` holds 19 files: the closure plus `src/internal/atomic.h` (its body skipped by the shim through its include guard) and the empty `arch/generic/fp_arch.h`; the only symbol taken from the node's libm is `scalbn`; `kc_musl_compat.h` is 32 lines (Q4 settled: musl, no ARM fallback); (c) `run_vector_file(const std::string& relpath, const std::string& variant = "")` filters `libm_*` lines by variant (`"fma"` or `"sse2"`); (d) in vector comparisons any NaN equals any NaN (the V1 format carries no NaN sign); every other float compares by bit pattern; (e) `p1util.h` declares `kc_{pow,exp,log}_fma` weak and `kc_p1_tests` links with `-Wl,--undefined=kc_{pow,exp,log}_fma` (GNU ld) so the archive member is extracted; a task that edits `p1util.h` may instead declare them strongly and drop the linker option; (f) `host/tools/kc_num/sites.sh` runs in noble with `--sync host/src/kc/pynum` (it force-includes the compat header).
81. [controller, after P10.4, 2026-12-02] §5.4 GCH stage 2, P10.2, P10.4, P10.8: `kc_p10_replay --selftest` has 7 checks (P10.4 added `argfirst`); a handle ordinal first seen as an argument, equal to the next unused ordinal of its kind, gets a default object of that kind in P10's driver (gaps, freed handles and ordinals >= 64 stay exit 4), following §4.1; P1's `kc_replay` may still exit 4 on use before creation, so the two replays can differ only on such tapes; W1 has none; M.1 checks the M tapes, and kc-as-built-p10.md records the rule.
82. [controller, after P1.7/P1.8/P1.9 review, 2026-12-02] guard 5.11-7, P1.7, P1.8, P1.9 (as built, accepted): (a) `numerics_sites.txt` has an extra kind `mathfn` (19 rows, rule `none`) for `math.` functions other than log/exp/pow/sqrt; rule `none` means "not routed through pynum in plan 1; the plan that ports the module decides", so later plans treat these rows as open items; (b) the module closure of `numerics_lint.py --modules` adds two lexical rules beyond the literal `load_object`/`load_config`/`import` closure (string displays next to a non-literal load call; section names of a `.cfg` file next to a module) and retries an include whose first component is `RatOS` in the sibling `ratos-configuration` directory, because the literal closure does not reach homing, thermistor and adc_temperature; (c) `thermistor.py:64` is hand-set to kind `pow3` in the table (a `--list` regeneration would print `pow2`); (d) the repo's 32-bit `ph::vlq_encode` (wire.cpp) differs from Klipper's bytes for unsigned values >= 2^31 (7127679999 encodes as fac6df877f, Klipper as the 8a form): this is the stage-4 encoder switch of amendment 40, recorded by plan 5; `test_pyvlq.cpp` pins the current wire.cpp output and must change with that switch; (e) `PyVlq::decode` wraps a signed quantity longer than 9 continuation bytes; `encode_string` throws `std::length_error` above 255 bytes; (f) the dictionary loader sorts JSON keys (json_mini), so file-order-dependent msgproto behaviours resolve by sorted order; the SKR2 dictionary has none (pinned by `dict_order_independent`); `decode_payload` also rejects trailing bytes.
83. [controller, after P0.7-P0.9 review, 2026-12-03] §4.2, §4.3, §5.1, P0.7-P0.9 (as built, accepted): (a) `kc_ref_all.sh` also takes `--dry-run`, rejects `--jobs` outside 1..8 and an unknown `--skip` id with exit 2; (b) one GLINE, one S record and one cost charge per SOURCE line: when `cmd_default` hands an `M117`/`M118`/`M23` line to a registered handler, the handler is not counted again (this replaces "per handler invocation" in §1.2, §4.2 and the S/GLINE rows); S records are written in completion order; (c) the S status snapshot omits `configfile` and `fastconfig`, which carry only the config hash (spec 5.8.1); (d) the E channel keeps the reactor's own timers (`ReactorCallback.invoke`, pause timers as `<anon>`); whether the core reproduces them or E comparisons filter them is decided by plan 2 when the core first writes E; (e) real-time runs (`--real-time`) skip the scenario's `expect` checks so that a diverging run reaches `screen.py` as data; `feed_schedule` returns one entry per chunk plus a final EOF entry; (f) a W1-type reference directory is about 105 MB (its `s.jsonl` about 102 MB), so the 28 references total about 0.8 GB.
84. [controller, 2026-12-03] P0.12, M.1, §1.2 (gitignored references): G0 stage 3 does not copy the references to the laptop; the laptop's `host/test/kc/ref` is a symbolic link to the cluster run directory (`$GW/run1`, an NFS path) that rsync -a in `kc_noble.sh` and `jogelab-test.sh` carries as a link, so jobs read the references on NFS and no job pushes the ~0.8 GB again; `host/test/kc/.gitignore` ignores `/ref` (no trailing slash) so the link is ignored; tapes stay real files in `host/test/kc/tape/`; refs.sha256 keys are unchanged.
85. [controller, 2026-12-03, P10.7 investigation] §3.5, P10.2, P10.7: root cause of the d2_3 chip/PC difference: vendored `kin_extruder.c` `pa_range_integrate` (and the same walk in `kin_shaper.c:81`) steps back past the trapq head sentinel when the first trapq move has print_time of about 1.0 + hst or less; `list_prev_entry` of the head then reads the list root inside `struct trapq` as a fake `struct move` whose other fields are the heap bytes before the trapq allocation (musl x86-64, glibc and the ESP32-S3 heap read three different values; on the chip `half_accel` is a NaN, which yields spurious extruder steps). The P10 replay driver links a calloc'd all-zero guard move as the head sentinel's predecessor of every trapq it allocates (restored before `trapq_free`); the walk then reads zeros and stops at the tail sentinel, which is what the PC computed, so the expected digests and the F3 reference stay valid. No vendored file changes. Rule for the stage-2 core (plan 3): every trapq the core allocates gets the same guard (or the core proves its first move starts after 1.0 + hst); the ESP heap makes this a real failure, not a theoretical one.
86. [controller, after P10.7, 2026-12-03] supersedes the count in 81: `kc_p10_replay --selftest` has 8 checks (P10.7 added `trapq-guard`, which replays a pressure-advance extruder whose first move starts at 1.0 plain, with a NaN struct move in front of the trapq and the guard on, and with the guard off). Without the guard the plain replay also failed on aarch64 (errorf "Invalid sequence"): the heap bytes in front of a trapq are not harmless on the PC either, so P1's `kc_replay` applies the same guard (amendment 85).
87. [controller, after the P10.7 PSRAM round, 2026-12-03] P10.5-P10.8, §5.4 GCH, Q10 (supersedes the QEMU 9.0.0 wording of P10.5 Steps 1/3 and §5.4): QEMU runs use Espressif QEMU esp-develop-9.2.2-20261109 (owner-approved 2026-12-03; tarball qemu-xtensa-softmmu-esp_develop_9.2.2_20261109-x86_64-linux-gnu.tar.xz, 16,006,136 bytes, sha256 fbc3bffa9fa71192847969a627a584aabe2e86d85bed4902a096ff06c2b8a815, checked against the GitHub digest and the release checksum file; installed at /shared/home/hpc/ratos-esp/idf/tools/tools/qemu-xtensa/esp_develop_9.2.2_20261109) on node mini-s only (the other x86 nodes lack libSDL2 and libslirp), with 8 MB octal PSRAM: `-m 8M -global driver=ssi_psram,property=is_octal,value=true`; 9.2.2 renamed the machine devices, so the globals are `timer.esp32s3.timg` (wdt_disable) and `nvram.esp32s3.efuse` (drive), and any QEMU warning line fails the run. The chip image adds the `esp_psram` component and CONFIG_SPIRAM=y, CONFIG_SPIRAM_MODE_OCT=y, 80 MHz, CONFIG_SPIRAM_USE_MALLOC=y (allocations above 16 KB go to PSRAM; smaller ones fall back to PSRAM when internal RAM runs out, which d2_4 does). Result: d2_0..d2_4, d2_3_keep, d2_4_keep and W1 are identical on the emulated chip in D_pay, D_full, D_batch and D_ret; W1 takes 104 s of QEMU wall time and peaks at about 527 KB of heap. The old 9.0.0 package stays installed, unused; KP qemu-install must install 9.2.2 by its pinned hash before any rerun from a fresh cluster.
88. [controller, after P0.12, 2026-12-03] §4.2, §4.5, G0 stage 3: the normalised `m.jsonl` keeps the field `fo` (raw cross-queue arrival position), which is not reproducible between runs (13 of 28 scenarios differ in fo only), while refs.sha256 hashes the file bytes. G0 therefore keeps `run1` (one shared reference work directory `/shared/home/hpc/ratos-esp/kc/work/kc-g0`, independent of the job prefix) as the frozen reference and regenerates only runs 2 and 3, which are compared by class with kc_cmp (`--force` regenerates run1 and needs a manifest update). Two G0 runs with different prefixes must not run at the same time. Dropping `fo` from the normalised channel and re-keying is left to a later plan. M.1 merges P0 and P2 before running G0 and G3 (P2's keys are added first, so `manifest --check` sees no UNKEYED); the order is equivalent because the tracks own disjoint files.
89. [controller, after P1.16-P1.18 and M.1 part A, 2026-12-03] §3.6, §5.2, §5.4, P1.16-P1.19, M.1 (as built, accepted): (a) kc_replay routes `serialqueue_alloc_commandqueue` rows that come before any `serialqueue_alloc` (the real W1 tape opens with three) through a private per-case bootstrap SinkQueue instead of exit 4 (supersedes that part of amendment 66); `McuSink::alloc_command_queue` is still called once per row in tape order; (b) `on_case_done` skips the empty implicit case 0 of a tape that opens with CASE; `RecordingSink`'s phase stays R after the first READY; (c) kc_replay's m.jsonl includes the rpi queue's two sends (5341 lines for W1 against the reference's 5339), so comparisons are by class; (d) unit tests that need the W1 hand-off FAIL, not skip, when the files are absent (exit 77 is a failure everywhere); (e) the T0 dispatcher prints `GATE <id>: FAIL (<stage>)` for a failing `--only` stage; only a passing `--only` run prints `gate: stages <n> done (partial run, no verdict)`; (f) `manifest --add/--update` must edit the job's own copy at `host/test/kc/refs.sha256` (kc_cmp derives the key layout from the manifest path) and then `cp` it to `$KC_WORK/out/` for `--fetch`: the command shape `--manifest $KC_WORK/out/refs.sha256` of P0.12/M.1 prints MISSING for every key; (g) G1 stage 5 checks recorded log/exp/mathpow in both the fma and the sse2 variant. Merged-tree results so far: GATE G0: PASS and GATE G3: PASS on bea7c7c (2026-12-03, G3 stage 6 crosscheck 20 traces equal).
90. [controller, after the plan 1 final review (I5), 2026-12-03] §3.3 VTB 6, §4.1, §5.1 (`cpu_per_1000_steps_ms`): the knob is INERT and must stay 0. `kc_ref` (CLI `--cost-per-1000-steps-ms`, scenario `cost.cpu_per_1000_steps_ms`, `meta.json` `cost_per_1000_steps_ms`) accepts and records it, but the `HookedLib.itersolve_generate_steps` wrapper charges `fabs(n) * cost / 1000 / 1000` from the RETURN VALUE `n`, and the vendored `itersolve_generate_steps` (`itersolve.c`, through `itersolve_gen_steps_range`) returns 0 or the error code of `stepcompress_append`, never a step count: all 6,235 `itersolve_generate_steps` rows of W1's tape carry `"r":0`, so `n` is never positive. The only test of the knob (`StepCostCase` in `test_vtime.py`) drives a fake library that returns 2500, a value the real library cannot return. All 28 committed scenarios set 0, so no gate notices. The sweep of the invariance test needs only the per-command cost (`cpu_per_gcode_command_ms`, which works). A plan that wants a per-step cost must count the steps after the fact from the flushed `queue_step` stream. Code (plan 2 Task 0, with the one re-key of the edited `input:harness/<f>` files): `kc_scn._check` and `kc_ref.main` reject a non-zero value (exit 2), and `StepCostCase` is replaced by a test against the real chelper that `itersolve_generate_steps` returns 0. Why: a later plan that sets the knob would get references identical to cost 0 and believe the invariance sweep covers the compute-time sensitivity of step generation.
91. [controller, after the plan 1 final review (F5), 2026-12-03] §3.3 `Completion::complete`: the waiters of a completion wake in the order of their pause-timer slots (the order of reactor.py's timer list), which equals the order of their `wait()` calls only until a fiber pauses again into the slot it already holds (trace `t06_second_pause_keeps_slot`; the unit test is named `completion_two_waiters_wake_in_timer_slot_order_and_the_later_complete_wins`). The wording "in `wait()` call order" of §3.3 and of `reactor.h` is replaced; behaviour is unchanged. Why: the frozen header stated a guarantee that neither the code nor Klipper's reactor gives.
92. [controller, after the plan 1 final review (F6), 2026-12-03] §3.5 (`serialqueue_send`), amendment 31: the real `serialqueue_send` is `message_fill` plus `serialqueue_send_one` (`serialqueue.c:827-836` of the pinned Klipper), so the real library clamps `min_clock` for a Python send through `serialqueue_send_batch` (`:779-790`) like for every message. The shim's `serialqueue_send` hands the sink the unclamped values of the call on purpose (the reference M record takes them from the pre-clamp tape row), so the no-clamp delivery is a property of the replay, not of Klipper. The real-time sink of stage 4 must apply the clamp itself when it schedules a Python-sent message (`min_clock = req_clock - 2^31` when `min_clock + 2^31 < req_clock` and `req_clock != BACKGROUND_PRIORITY_CLOCK`), in particular for trsync and endstop messages whose `req_clock` is above 2^31. The comments of `kc_shim.c` and of `McuSink::send` in `mcu_msg.h` say the same; the sentence "`serialqueue_send` is not `send_one`" of §3.5 now speaks of the shim. Why: a stage 4 reader who took the old wording literally would send such messages immediately.
93. [controller, after the plan 1 final review (F7), 2026-12-03] §3.4, §3.5, spec 5.4.3 (`McuMsg::cq`): the field holds two id spaces. A message sent through `serialqueue_send` carries the id that `McuSink::alloc_command_queue()` returned for its command queue (dense in allocation order, kept in `SinkQueue`'s `command_queue*`-to-id map); a member of a `send_batch` carries `kc_shim_cq_id(cq)` of the steppersync's own queue (the vendored `steppersync_alloc` makes it with `serialqueue_alloc_commandqueue()`, which the sink never sees), the shim's own counter. Nothing collides in plan 1 (replay allocates every queue through `SinkQueue`; W1 has Python queues 0 to 19 and the steppersync queue 20; G2 compares the non-S classes with `--p1-only`). A core that calls `McuSink::alloc_command_queue()` directly gets batch id 0 equal to the id of its first queue, and kc_cmp's partition rule (`rules.py`, one queue-to-class bijection) assumes one id space. Rule until plan 3 or 4 decides (map unknown batch ids to sink ids on first sight, or keep the opaque rule and make the partition check ignore S): the cq of a batch is an opaque steppersync-queue id outside the `alloc_command_queue()` space; a sink must not look it up there. Comments on `McuMsg::cq` and `McuSink::send_batch`.
94. [controller, after the plan 1 final review (F4), 2026-12-03] superseded in-place text patched so that plan 2 can read the sections: §1.1 `.gitignore` row (`/ref`, a link, amendment 84), §3.3 VTB 6, §4.1 GLINE and §4.2 S ("once per source line", amendment 83b), §3.3 `Completion::complete` (91), §3.5 `serialqueue_send` (92), §5.4 GCH (QEMU package 9.2.2, amendment 87); the plan's lines "6 checks" and its 9.0.0 download steps carry a "superseded" marker (the download marking of that step now says "the owner's yes" instead of the name); spec line 3 and the roadmap status say what was built. Why: amendments win, but a reader of §3 does not see them.
95. [controller, after the plan 1 final review (I6, I2), 2026-12-03] §5.2, §5.4 G0 stage 2 and G1 stage 5 (code): (a) `kc_cmp compare` (`manifest.check_ref`) decides whether a `--ref` is a committed reference lexically, `os.path.abspath` of the path as written against `<manifest dir>/ref/` and never `realpath`: `host/test/kc/ref` is a link (amendment 84), so `compare --ref host/test/kc/ref/<id>` now checks the reference against `refs.sha256` without `--manifest` (a wrong hash is `STALE`, exit 3), while a scratch directory and the real path of the cluster run directory (`kc-g0/run1/<id>`) stay unchecked as designed; the G2 compare of W1 (`host/test/kc/ref/w1`) is therefore checked now. Tests `test_default_manifest_checks_a_ref_reached_through_a_link` and `test_tape_entry_is_checked_against_the_tape_of_the_reference_directory` (kc_cmp: 85 tests). (b) G1 stage 5 requires every kind of `G1_REC_KINDS` (`pow2 pow3 sum round log exp mathpow`) to have records unconditionally, the kinds that W1 recorded are an extra requirement on top, and the sse2 line is `[FAIL: no log/exp/mathpow record]` when the file holds none. `test_gate.sh` check 24 runs `g1_recorded_compare` on canned job output; the gate tests now end `gate tests: ok (24 checks)`. Why: both were silent skips in normal use (final review I6, I2).
