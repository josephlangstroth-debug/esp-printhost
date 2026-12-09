#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# T0 self-test of host/tools/kc_check_paths.sh (contract section 5.5, amendments 53, 55, 57, 58; plan 2 section 9 T0.2 and Changes 9, 23). Laptop: git and bash only, no compiler.
# Every case works in a throwaway clone (git clone -s) that receives the working-tree guard, base-commit file and protected manifest;
# a mutation is committed in the clone and must make the guard exit 1 with "FAIL (<letter>:" in its output. The clone holds committed
# HEAD, so the test also passes on the merged tree (gate G0 stage 2 runs it there).
# Run: bash host/tools/kc_gate/test_check_paths.sh        last line: check_paths tests: ok (36 mutations rejected, ...)
set -u
ROOT=$(git rev-parse --show-toplevel) || exit 2
cd "$ROOT" || exit 2
T=$(mktemp -d "${TMPDIR:-/tmp}/kc-cp-test.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
# the marker words are assembled so that this script stays clean for guard check e
m1="gcode_macro Rat""OS"
H0=$(printf '%064d' 0)
H1=$(printf '%064d' 1)

nfail=0
nmut=0
nclone=0
CL=
OUT=
RC=0
die() { echo "check_paths tests: FAIL: $*" >&2; exit 1; }

# newclone: fresh clone of committed HEAD plus the three working-tree files under test; sets CL
newclone() {
	nclone=$((nclone + 1))
	CL="$T/c$nclone"
	git clone -q -s "$ROOT" "$CL" || die "clone failed"
	cp host/tools/kc_check_paths.sh "$CL/host/tools/kc_check_paths.sh"
	cp host/tools/kc_base_commit "$CL/host/tools/kc_base_commit"
	cp host/test/kc/protected.sha256 "$CL/host/test/kc/protected.sha256"
}
commit_clone() {
	(cd "$CL" && git add -f -A && git -c user.name=kc-test -c user.email=kc-test@example.invalid commit -qam x) || die "commit in clone failed"
}
run_guard() { OUT=$(cd "$CL" && bash host/tools/kc_check_paths.sh 2>&1); RC=$?; }
# put <relative path> <content...>: writes the content plus a newline into the clone
put() { local f="$CL/$1"; shift; mkdir -p "$(dirname "$f")"; printf '%s\n' "$*" > "$f"; }
# novendor: empty both vendored directories of the clone (every tracked and untracked file), so a case that writes its own vendored
# files tests exactly that set on any tree: the directories are absent on the T0 tree and hold the real vendored files once P1 is merged
novendor() { rm -rf "$CL/host/third_party/klipper_chelper" "$CL/host/third_party/klipper_libm"; }
# mutation <id> <letter> <description>: the clone is already mutated (uncommitted); commit, run, require exit 1 and FAIL (<letter>:
mutation() {
	local id=$1 letter=$2
	commit_clone
	run_guard
	[ "$RC" -eq 1 ] || { echo "$OUT" >&2; die "$id: guard exit $RC, want 1"; }
	printf '%s\n' "$OUT" | grep -qF "FAIL ($letter:" || { echo "$OUT" >&2; die "$id: no FAIL ($letter: in the output"; }
	nmut=$((nmut + 1))
}
# fixture <id>: committed clone must pass: exit 0 and a last line starting "kc_check_paths: ok ("
fixture() {
	commit_clone
	run_guard
	[ "$RC" -eq 0 ] || { echo "$OUT" >&2; die "fixture $1: guard exit $RC, want 0"; }
	printf '%s\n' "$OUT" | tail -n 1 | grep -q '^kc_check_paths: ok (' || { echo "$OUT" >&2; die "fixture $1: last line is not ok"; }
}

# ---- clean tree: the exact final line, with the stub count worked out in the clone
newclone
n=3
[ -f "$CL/host/test/kc/refs.sha256" ] && n=$((n - 1))
[ -f "$CL/host/tools/kc_num/numerics_lint.py" ] && n=$((n - 1))
run_guard
[ "$RC" -eq 0 ] || { echo "$OUT" >&2; die "clean tree: guard exit $RC, want 0"; }
[ "$(printf '%s\n' "$OUT" | tail -n 1)" = "kc_check_paths: ok (10 checks, $n stubs)" ] || { echo "$OUT" >&2; die "clean tree: last line is not 'kc_check_paths: ok (10 checks, $n stubs)'"; }
printf '%s\n' "$OUT" | grep -qxF 'stub: NOT_BUILT_LIVE count (until plan 4)' || die "clean tree: the live-twin stub line is missing"
if [ ! -f "$CL/host/test/kc/allow.json" ] && printf '%s\n' "$OUT" | grep -qi 'allow'; then die "clean tree: an absent allow.json must add no line"; fi

# ---- protected.sha256: every firmware line is a git blob id (hard rule 2: no content hash)
nfw=$(grep -c ' firmware/' host/test/kc/protected.sha256)
[ "$nfw" -gt 0 ] || die "protected.sha256 has no firmware line"
[ "$(grep -c -E '^[0-9a-f]{40}  firmware/' host/test/kc/protected.sha256)" -eq "$nfw" ] || die "a firmware line of protected.sha256 does not match ^[0-9a-f]{40}  firmware/"

# ---- kc_path_exceptions.txt (contract 4.16): its non-comment, non-blank lines are exactly the six additive-edit paths, so a directory
# prefix (a trailing slash) or a seventh path fails here
[ -f host/tools/kc_path_exceptions.txt ] || die "host/tools/kc_path_exceptions.txt is missing"
sed '/^#/d;/^[[:space:]]*$/d' host/tools/kc_path_exceptions.txt | LC_ALL=C sort | diff - <(printf '%s\n' \
	host/include/ph/cfg/specs.h host/src/cfg/specs.cpp host/include/ph/gcode_rt/runtime.h host/src/gcode_rt/runtime.cpp \
	host/include/ph/gcode_rt/registry.h host/src/gcode_rt/registry.cpp | LC_ALL=C sort) || die "kc_path_exceptions.txt is not exactly the six paths of contract 4.16"

# ---- the 36 mutations
newclone; put host/src/not_kc.cpp 'int x;'; mutation M1 a
newclone; printf '# x\n' >> "$CL/host/CMakeLists.txt"; mutation M2 b
newclone; printf '// x\n' >> "$CL/host/src/toolhead.cpp"; mutation M3 c
newclone; put host/src/kc/inc.cpp '#include <ph/toolhead.h>'; mutation M4 d
newclone; put host/test/kc/ref/x 'x'; (cd "$CL" && git add -f host/test/kc/ref/x); mutation M5 e
newclone; put host/tools/kc_ref/x.py "$m1"; mutation M6 e
newclone; novendor; put host/third_party/klipper_chelper/a.c '// This file may be distributed under the terms of the GNU GPLv3 license.'; mutation M7 f
newclone; put host/src/kc/fl.cpp 'float f;'; mutation M8 g
newclone; put host/src/kc/ch.cpp 'auto t = std::chrono::steady_clock::now();'; mutation M9 h
newclone
e='{"channel":"k","regex":"x","reason":"r","removed_by":"G4"}'
put host/test/kc/allow.json "{\"version\":1,\"entries\":[$e,$e,$e,$e,$e,$e]}"; mutation M10 i
newclone; put host/test/kc/refs.sha256 'bad'; mutation M11 j
newclone; put host/src/kc/tm.cpp 'long t = time(nullptr);'; mutation M12 h
newclone; put host/src/kc/rt/other.cpp 'auto d = std::chrono::milliseconds(5);'; mutation M13 h
newclone; put host/cmake/kc/zz.cmake 'target_link_libraries(ph_kc_pynum PUBLIC ph_core)'; mutation M14 d
newclone; put host/cmake/kc/zz.cmake 'target_link_libraries(kc_p2_tests PRIVATE kc_testmain m)'; mutation M15 d
newclone; put host/cmake/kc/zz.cmake 'target_link_libraries(ph_kc_pynum PRIVATE kc_p2_trace)'; mutation M16 d
newclone; novendor; put host/src/kc/shim/extra.c 'int e;'; mutation M17 f
newclone; novendor
put host/third_party/klipper_chelper/b.c 'int b;'
(cd "$CL/host/third_party/klipper_chelper" && sha256sum b.c > MANIFEST.sha256)
mutation M18 f
newclone; put host/test/kc/x/printer.cfg '[printer]'; mutation M19 e
newclone; put host/test/kc/b.cfg '[printer]'; mutation M20 e
newclone; (cd "$CL" && git rm -q host/src/toolhead.cpp); mutation M21 c
newclone
put host/test/kc/refs.sha256 "# python 3.12.3
$H0  ref/w1_gap0.02/m.jsonl
$H1  ref/w1/m.jsonl"
mutation M22 j
# M23 to M26: the exceptions branch of check a (a listed path with only added lines passes, everything else is outside the paths)
newclone; put host/tools/kc_path_exceptions.txt ''; printf '// x\n' >> "$CL/host/src/cfg/specs.cpp"; mutation M23 a
newclone; put host/tools/kc_path_exceptions.txt 'host/src/cfg/specs.cpp'; sed -i '1s/$/ x/' "$CL/host/src/cfg/specs.cpp"; mutation M24 a      # a changed line: 1 added, 1 deleted
newclone; put host/tools/kc_path_exceptions.txt 'host/src/cfg/specs.cpp'; sed -i '2d' "$CL/host/src/cfg/specs.cpp"; mutation M25 a           # only a deletion
newclone; put host/tools/kc_path_exceptions.txt 'host/cmake/cfg.cmake'; printf '# x\n' >> "$CL/host/cmake/cfg.cmake"; mutation M26 a        # listed but not an allowed tree
# M27, M28: the 16-path marker scan of check e
newclone; printf '# %s\n' "$m1" >> "$CL/host/cmake/kc/p1.cmake"; mutation M27 e
newclone; printf '# %s\n' "$m1" >> "$CL/host/tools/kc_gate.sh"; mutation M28 e
# M29 to M31: check h, the FiberKilled rule and the ESP-portability include rule (review focus 2)
newclone; put host/src/kc/printer/x.cpp 'try { f(); } catch (...) { g(); }'; mutation M29 h
newclone; put host/src/kc/printer/x.cpp '#include <iostream>'; mutation M30 h
newclone; put host/src/kc/mcu/y.cpp 'void f() { std::cerr << 1; }'; mutation M31 h
# M32 to M34: plan 3 T0.2 (D18), the plan file prefix of check a and the RTTI ratchet of check h
newclone; put docs/superpowers/plans/2026-12-09-stage2-plan3-x.md 'x'; mutation M32 a          # outside the 2026-12-0[28] prefix
lim() { sed -n 's/.*"\$RTTI" -le \([0-9][0-9]*\).*/\1/p' "$CL/host/tools/kc_check_paths.sh"; }   # the literal of the script under test: a later track lowers it
rtti_fill() {   # <spelling>: append code lines to a header of the clone until the count is limit + 1
	local have want
	have=$(cd "$CL" && git grep -n -E 'dynamic_(pointer_)?cast' HEAD -- host/src/kc host/include/ph/kc | sed 's/^HEAD://' | grep -v -E '^[^:]+:[0-9]+:[[:space:]]*(//|/\*|\*)' | wc -l)
	want=$(( $(lim) + 1 - have )); [ "$want" -ge 1 ] || die "rtti_fill: $have lines already, limit $(lim)"
	for i in $(seq "$want"); do printf 'auto* rtti_%s = %s<int*>(q);\n' "$i" "$1" >> "$CL/host/include/ph/kc/events.h"; done
}
newclone; rtti_fill dynamic_cast; mutation M33 h; printf '%s\n' "$OUT" | grep -qF 'RTTI ratchet' || die "M33: no RTTI ratchet text"
newclone; rtti_fill dynamic_pointer_cast; mutation M34 h; printf '%s\n' "$OUT" | grep -qF 'RTTI ratchet' || die "M34: no RTTI ratchet text"
# M35 and M36: plan 3 T0.3 (PC10), trapq_alloc( outside host/src/kc/chelper/ fails check h
newclone; put host/src/kc/motion/x.cpp 'void f() { trapq_alloc(); }'; mutation M35 h
newclone; put host/src/kc/printer/x.cpp 'void f() { trapq_alloc(); }'; mutation M36 h
[ "$nmut" -eq 36 ] || die "ran $nmut mutations, want 36"

# ---- regression (fix round 1): check h matches a blocking name by substring after a leading boundary, as the contract's pattern does, so
# longer identifiers that start with a listed name are still caught. Not part of the 36; the counter is restored after each.
for pair in 'vTaskDelayUntil(5);' 'xSemaphoreTakeFromISR(s);' 'std::condition_variable_any cv;'; do
	newclone; put host/src/kc/bl.cpp "$pair"; mutation R-block h; nmut=$((nmut - 1))
done
# the same for the new h rules, not counted: catch(...) without a space, and an ESP-portability include in a header
newclone; put host/src/kc/printer/r.cpp 'try { f(); } catch(...) { g(); }'; mutation R-catch h; nmut=$((nmut - 1))
newclone; put host/include/ph/kc/r.h '#include <iostream>'; mutation R-header h; nmut=$((nmut - 1))

# ---- the fourteen fixtures (each committed in a fresh clone; the guard exits 0 and prints an ok line)
# (1) check h: set_time( and fill_time( are not the wall-clock name time(
newclone; put host/src/kc/st.cpp 'void set_time(double); void fill_time(double);'; fixture 1
# (2) check h: std::chrono is allowed in poller_real.cpp (a duration, no clock read)
newclone; put host/src/kc/rt/poller_real.cpp 'auto d = std::chrono::milliseconds(5);'; fixture 2
# (3) check j: a valid refs.sha256, keys in bytewise order (ref/w1/ before ref/w1_gap0.02/, which a locale-aware sort reverses)
newclone
put host/test/kc/refs.sha256 "# python 3.12.3
$H0  ref/w1/m.jsonl
$H1  ref/w1_gap0.02/m.jsonl"
fixture 3
# (4) check d: the allowed link names, m on the two P10 tools, kc_p2_trace on its two users
newclone
put host/cmake/kc/zz.cmake 'target_link_libraries(kc_p10_replay PRIVATE m)
target_link_libraries(kc_p2_tests PRIVATE kc_testmain kc_p2_trace ph_kc_rt)
target_link_libraries(kc_trace_run PRIVATE kc_p2_trace ph_kc_rt)'
fixture 4
# (5) check f: populated vendored directories (a licence line only in klipper_chelper/*.c; musl fma.c has none)
newclone; novendor
C=host/third_party/klipper_chelper
L=host/third_party/klipper_libm
put $C/a.c '// This file may be distributed under the terms of the GNU GPLv3 license.'
put $C/COPYING 'GNU GENERAL PUBLIC LICENSE'
put $C/VENDORED.md 'vendored from Klipper 2817b348'
(cd "$CL/$C" && sha256sum a.c COPYING > MANIFEST.sha256)
put $L/COPYRIGHT 'musl as a whole is licensed under the MIT license'
put $L/VENDORED.md 'musl v1.2.6 math files; the licence is in COPYRIGHT'
put $L/src/math/fma.c 'double fma(double x, double y, double z) { return x * y + z; }'
(cd "$CL/$L" && sha256sum COPYRIGHT src/math/fma.c > MANIFEST.sha256)
fixture 5
# (6) check a: the additive edit of specs.cpp WITH its exceptions line (the six lines of the committed file) (added lines only)
newclone; printf '// x\n' >> "$CL/host/src/cfg/specs.cpp"; fixture 6
# (7) check h: catch (...) with the FiberKilled marker on the same line
newclone; put host/src/kc/printer/x.cpp 'try { f(); } catch (...) { throw; }  // kc: rethrows FiberKilled'; fixture 7
# (8) check h: catch (...) under host/src/kc/rt/ is outside the rule
newclone; put host/src/kc/rt/c.cpp 'try { f(); } catch (...) { g(); }'; fixture 8
# (9) check h: a comment-only line that names catch (...)
newclone; put host/src/kc/printer/y.cpp '// catch (...) is banned here'; fixture 9
# (10) check h: PC code (run/, run.h, fixed_hostenv.h) may include <fstream>
newclone; put host/src/kc/run/run.cpp '#include <fstream>'; put host/include/ph/kc/run.h '#include <fstream>'
put host/include/ph/kc/fixed_hostenv.h '#include <fstream>'; fixture 10
# (11) check h: a comment-only line that names <iostream>
newclone; put host/src/kc/printer/z.cpp '// no <iostream> here'; fixture 11
newclone; put docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md 'x'; fixture 12                      # F12: a plan 3 file passes check a
newclone; printf '// dynamic_cast is not used here\n' >> "$CL/host/include/ph/kc/events.h"; fixture 13        # F13: a comment-only line is not counted
newclone; put host/src/kc/chelper/x.cpp 'void f() { trapq_alloc(); }'; fixture 14                          # F14: trapq_alloc( inside host/src/kc/chelper/ passes

echo "check_paths tests: ok ($nmut mutations rejected, clean tree and the fourteen fixtures pass)"
