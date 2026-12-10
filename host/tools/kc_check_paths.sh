#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Path, licence and numerics-scan guard of stage 2 "kc" (Klipper-shaped core). Laptop; reads git only, runs no Python and no compiler.
# Contract: docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md section 5.5 and its amendments (4, 30, 45, 46, 53, 55, 57, 58).
#   host/tools/kc_check_paths.sh                  prints FAIL lines, "stub: <what>" lines and a last line
#                                                 "kc_check_paths: ok (10 checks, <n> stubs)"; exit status 1 on a problem
#   host/tools/kc_check_paths.sh --print-protected  prints the protected manifest (host/test/kc/protected.sha256): "<sha256>  <path>" for
#                                                 host files and "<git blob id>  <path>" for everything under firmware/, taken at the base
#                                                 commit (no firmware file body is read or hashed: settings.c holds the Wi-Fi lines)
# Check letters a..j are guards 5.11-1..10 of the spec. A failure does not stop the run. Every check judges the committed tree (HEAD);
# only host/tools/kc_base_commit and host/test/kc/protected.sha256 are read from the working tree.
#   a paths      git diff --name-only <base>..HEAD stays inside the kc paths
#   b CMake      host/CMakeLists.txt differs from the base by exactly one added line and keeps its hash of lines 4-31
#   c protected  every protected file is unchanged and present (and the manifest equals what the base gives)
#   d includes   no include of the old core headers under kc paths; link names of cmake/kc.cmake and cmake/kc/*.cmake
#   e no RatOS   no generated or owner text under host/test/kc, no marker words in the kc paths
#   f vendored   manifests, licence lines, shim directory
#   g numerics   no float/pow/exp/log outside pynum; numerics_lint present or stubbed
#   h blocking   wall-clock, blocking, switch_to, thread_local, unordered_ names confined to their files; catch (...) (also catch(...))
#                outside host/src/kc/rt/ only with "kc: rethrows FiberKilled" on the line or in a comment-only line (the FiberKilled
#                check); ESP-portability: no <iostream>, <fstream>, <filesystem>, std::cout, std::cerr, std::ifstream, std::ofstream
#                (outside comment-only lines) in host/src/kc/{printer,chan,mcu,motion,io,misc,stubs} and host/include/ph/kc, whose
#                PC-only headers run.h and fixed_hostenv.h are excluded; RTTI ratchet (plan 3 D18): dynamic_cast and dynamic_pointer_cast
#                code lines in host/src/kc and host/include/ph/kc stay at or below the literal of the check, because the firmware build
#                has RTTI off; the literal only goes down, and a track that removes casts lowers it in the same commit; PC10 (plan 3
#                T0.3): no trapq_alloc( code line in those two trees outside host/src/kc/chelper/ (the zero-padded Trapq facade)
#   i allow.json shape of the allow-list (an absent file passes); live-twin count stubbed
#   j refs.sha256 shape of the reference manifest when present, else stubbed
set -u
export LC_ALL=C
cd "$(git rev-parse --show-toplevel)" || exit 2

BASE_FILE=host/tools/kc_base_commit
PROT_FILE=host/test/kc/protected.sha256
PROT_HOST_RE='^host/src/(machine[^/]*|boardcfg|board_session|config_ini|kboard|klink|msgproto|wire|clocksync|toolhead|planner|shaping[^/]*|json_mini)\.cpp$|^host/include/ph/(machine|boardcfg|board_session|config_ini|kboard|klink|msgproto|wire|clocksync|toolhead|planner|shaping|json_mini)\.h$'

# print_protected <base>: host files keyed by sha256, firmware files by git blob id (ls-tree only), host files first.
print_protected() {
	local base=$1 p
	git ls-tree -r --name-only "$base" | grep -E "$PROT_HOST_RE" | while IFS= read -r p; do
		printf '%s  %s\n' "$(git show "$base:$p" | sha256sum | cut -d' ' -f1)" "$p"
	done
	git ls-tree -r "$base" -- firmware | awk -F'\t' '{ split($1, a, " "); print a[3] "  " $2 }'
}

if [ "${1:-}" = "--print-protected" ]; then
	[ -f "$BASE_FILE" ] || { echo "kc_check_paths: $BASE_FILE is missing" >&2; exit 2; }
	print_protected "$(cat "$BASE_FILE")"
	exit 0
fi

bad=0
stubs=0
fail() { echo "kc_check_paths: FAIL ($1)"; bad=1; }
stub() { echo "stub: $1"; stubs=$((stubs + 1)); }
first() { head -n 3 | cut -c1-160 | tr '\n' ' '; }

ALL=$(git ls-tree -r --name-only HEAD)          # every committed path
has() { printf '%s\n' "$ALL" | grep -qxF -- "$1"; }
show() { git show "HEAD:$1" 2>/dev/null; }      # content of a committed file

BASE=$(cat "$BASE_FILE" 2>/dev/null || true)
if [ -z "$BASE" ] || ! git cat-file -e "$BASE^{commit}" 2>/dev/null; then
	fail "a: base commit '$BASE' of $BASE_FILE is not a commit of this repository"
	BASE=
fi

# a. every path changed since the base lies in the kc paths
ALLOWED_RE='^(host/include/ph/kc/|host/src/kc/|host/third_party/klipper_chelper/|host/third_party/klipper_libm/|host/test/kc/|host/tools/kc_(ref|cmp|num|g3|twin|gate)/|host/tools/spikes/kc_timing/|host/cmake/kc/)'
ALLOWED_RE="$ALLOWED_RE"'|^(host/tools/(kc_gate\.sh|kc_gen_dict\.py|kc_check_paths\.sh|kc_base_commit|kc_path_exceptions\.txt)|host/cmake/kc\.cmake|host/CMakeLists\.txt)$'
ALLOWED_RE="$ALLOWED_RE"'|^docs/dev/kc-[^/]*\.md$|^docs/superpowers/specs/[^/]*(kc|klippy-core)[^/]*$|^docs/superpowers/plans/2026-12-0[28]-stage2-'
if [ -n "$BASE" ]; then
	EXC=$(show host/tools/kc_path_exceptions.txt | grep -v -E '^[[:space:]]*(#|$)' || true)
	out=$(git diff --name-only --no-renames "$BASE..HEAD" | grep -v -E "$ALLOWED_RE" | while IFS= read -r p; do
		# additive edits to the cfg and gcode_rt trees are allowed only with a line in kc_path_exceptions.txt and no deleted line
		case "$p" in
		host/include/ph/cfg/* | host/src/cfg/* | host/include/ph/gcode_rt/* | host/src/gcode_rt/*)
			if printf '%s\n' "$EXC" | awk -v p="$p" '$0 == p || (substr($0, length($0)) == "/" && index(p, $0) == 1) { f = 1 } END { exit !f }'; then
				del=$(git diff --numstat "$BASE..HEAD" -- "$p" | awk '{ print $2 }')
				[ "${del:-0}" = "0" ] && continue
			fi ;;
		esac
		echo "$p"
	done)
	[ -z "$out" ] || fail "a: paths outside the kc paths since $BASE: $(printf '%s\n' "$out" | first)"
fi

# b. host/CMakeLists.txt: exactly one added line, lines 4-31 unchanged
if [ -n "$BASE" ]; then
	d=$(git diff -U0 "$BASE" HEAD -- host/CMakeLists.txt | sed -n '/^@@/,$p' | grep -E '^[+-]' || true)
	[ "$d" = "+include(cmake/kc.cmake)" ] || fail "b: host/CMakeLists.txt differs from $BASE by: $(printf '%s\n' "$d" | tr '\n' ' ' | cut -c1-200)"
fi
h=$(show host/CMakeLists.txt | sed -n 4,31p | sha256sum | cut -d' ' -f1)
[ "$h" = "f972682e416e16297e1fa0b13d44c2ff41dadeed043c5b07755aba4ce6d244e3" ] || fail "b: lines 4-31 of host/CMakeLists.txt hash to $h"

# c. protected files unchanged, none missing; the manifest is what the base gives
if [ ! -f "$PROT_FILE" ]; then
	fail "c: $PROT_FILE is missing"
else
	FW=$(git ls-tree -r HEAD -- firmware | awk -F'\t' '{ split($1, a, " "); print a[3] "  " $2 }')
	out=$(while IFS= read -r line; do
		[ -n "$line" ] || continue
		want=${line%%  *}
		p=${line#*  }
		case "$p" in
		firmware/*) got=$(printf '%s\n' "$FW" | awk -v p="$p" '{ k = substr($0, 43) } k == p { print substr($0, 1, 40) }') ;;
		*) got=$(git show "HEAD:$p" 2>/dev/null | sha256sum | cut -d' ' -f1)
		   has "$p" || got= ;;
		esac
		if [ -z "$got" ]; then echo "$p (missing)"; elif [ "$got" != "$want" ]; then echo "$p (changed)"; fi
	done < "$PROT_FILE")
	[ -z "$out" ] || fail "c: protected files differ from $PROT_FILE: $(printf '%s\n' "$out" | first)"
	if [ -n "$BASE" ]; then
		cmp -s "$PROT_FILE" <(print_protected "$BASE") || fail "c: $PROT_FILE does not equal the protected files of $BASE (host/tools/kc_check_paths.sh --print-protected)"
	fi
fi

# d. includes of the old core, link names of the kc CMake files
SCAN_DIRS="host/include/ph/kc host/src/kc host/test/kc host/tools/spikes/kc_timing"
# shellcheck disable=SC2086
out=$(git grep -n -E '#[[:space:]]*include[[:space:]]*[<"]ph/(machine|boardcfg|toolhead|board_session|config_ini|shaping)\.h[>"]' HEAD -- $SCAN_DIRS | sed 's/^HEAD://' || true)
[ -z "$out" ] || fail "d: include of an old core header: $(printf '%s\n' "$out" | first)"

# link names: every target_link_libraries(<tgt> ...) call, and the LIBS list of kc_test_exe(<tgt> ...) / kc_tool_exe(<tgt> ...), which
# forward to target_link_libraries. Names starting with $ (variables, generator expressions) are skipped.
LINKS=$(printf '%s\n' "$ALL" | grep -E '^host/cmake/(kc\.cmake|kc/[^/]*\.cmake)$' | while IFS= read -r f; do
	show "$f" | awk '
	{ sub(/#.*/, ""); buf = buf " " $0 }
	END {
		s = buf
		while (match(s, /(target_link_libraries|kc_test_exe|kc_tool_exe)[ \t]*\(/)) {
			call = substr(s, RSTART, RLENGTH); sub(/[ \t]*\($/, "", call)
			s = substr(s, RSTART + RLENGTH)
			e = index(s, ")"); body = substr(s, 1, e - 1); s = substr(s, e + 1)
			n = split(body, w, /[ \t]+/); tgt = ""; inlibs = (call == "target_link_libraries")
			for (i = 1; i <= n; i++) {
				if (w[i] == "") continue
				if (tgt == "") { tgt = w[i]; continue }
				if (call != "target_link_libraries") { if (w[i] == "LIBS") inlibs = 1; else if (w[i] == "DIR" || w[i] == "SOURCES") inlibs = 0; if (w[i] == "LIBS" || w[i] == "DIR" || w[i] == "SOURCES") continue }
				if (!inlibs || w[i] ~ /^\$/ || w[i] ~ /^(PUBLIC|PRIVATE|INTERFACE|debug|optimized|general)$/) continue
				print tgt " " w[i]
			}
		}
	}'
done)
out=$(printf '%s\n' "$LINKS" | while read -r tgt lib; do
	[ -n "$lib" ] || continue
	case "$lib" in
	ph_cfg | ph_cfg_pc | ph_cfg_gcrt | ph_gcode_rt | ph_kjinja | Threads::Threads | kc_testmain | ph_kc | ph_kc_*) ;;
	kc_p2_trace) case "$tgt" in kc_p2_tests | kc_trace_run) ;; *) echo "$tgt links $lib" ;; esac ;;
	m) case "$tgt" in kc_p10_replay | kc_p10_d2pack) ;; *) echo "$tgt links $lib" ;; esac ;;
	*) echo "$tgt links $lib" ;;
	esac
done)
[ -z "$out" ] || fail "d: link name not allowed: $(printf '%s\n' "$out" | first)"

# e. nothing generated from RatOS text, no owner files, no bare .cfg
out=$(printf '%s\n' "$ALL" | grep -E '^host/test/kc/(ref|golden|tape|out|fuzz)(/|$)' || true)
[ -z "$out" ] || fail "e: committed generated files: $(printf '%s\n' "$out" | first)"
# shellcheck disable=SC2086
out=$(git grep -n -F -e 'gcode_macro RatOS' -e 'RATOS_' -e PRIME_BLOB HEAD -- host/include/ph/kc host/src/kc host/third_party/klipper_chelper \
	host/third_party/klipper_libm host/test/kc host/tools/kc_ref host/tools/kc_cmp host/tools/kc_num host/tools/kc_g3 host/tools/kc_twin \
	host/tools/kc_gate host/tools/spikes/kc_timing host/tools/kc_gate.sh host/tools/kc_gen_dict.py host/cmake/kc.cmake host/cmake/kc \
	| sed 's/^HEAD://' | cut -d: -f1,2 || true)
[ -z "$out" ] || fail "e: RatOS marker words in $(printf '%s\n' "$out" | first)"
out=$(printf '%s\n' "$ALL" | grep -E 'printer\.cfg$|RatOS\.cfg$|ratos-variables\.cfg$' || true)
[ -z "$out" ] || fail "e: owner config files committed: $(printf '%s\n' "$out" | first)"
out=$(printf '%s\n' "$ALL" | grep -E '^host/test/kc/.*\.cfg$' || true)
[ -z "$out" ] || fail "e: bare .cfg files under host/test/kc (use .kcfg): $(printf '%s\n' "$out" | first)"

# f. vendored directories: manifest line per file, licence lines, shim directory
for D in host/third_party/klipper_chelper host/third_party/klipper_libm; do
	FILES=$(printf '%s\n' "$ALL" | grep -E "^$D/" | grep -v -E "^$D/(MANIFEST\.sha256|VENDORED\.md|PATCHES/)" || true)
	[ -n "$FILES" ] || continue
	if ! has "$D/MANIFEST.sha256"; then
		fail "f: $D has files but no MANIFEST.sha256"
	else
		MAN=$(show "$D/MANIFEST.sha256")
		out=$(printf '%s\n' "$FILES" | while IFS= read -r p; do
			rel=${p#"$D/"}
			sha=$(git show "HEAD:$p" | sha256sum | cut -d' ' -f1)
			printf '%s\n' "$MAN" | grep -qxF -- "$sha  $rel" || echo "$rel"
		done)
		[ -z "$out" ] || fail "f: no matching line in $D/MANIFEST.sha256 for: $(printf '%s\n' "$out" | first)"
	fi
	case "$D" in
	*klipper_chelper)
		out=$(printf '%s\n' "$FILES" | grep -E '\.c$' | while IFS= read -r p; do
			show "$p" | grep -q -E 'GNU GPLv3|SPDX-License-Identifier|Copyright' || echo "${p#"$D/"}"
		done)
		[ -z "$out" ] || fail "f: no licence line in $D/: $(printf '%s\n' "$out" | first)" ;;
	*klipper_libm)
		has "$D/COPYRIGHT" || fail "f: $D has no COPYRIGHT file"
		{ has "$D/VENDORED.md" && show "$D/VENDORED.md" | grep -q -i -E 'licen[cs]e'; } || fail "f: $D/VENDORED.md is missing or does not mention the licence" ;;
	esac
done
# PATCHES/: each patch states a reason and its removal gate
for D in host/third_party/klipper_chelper host/third_party/klipper_libm; do
	out=$(printf '%s\n' "$ALL" | grep -E "^$D/PATCHES/" | while IFS= read -r p; do
		{ show "$p" | grep -q -i 'reason' && show "$p" | grep -q -i -E 'removal gate|removed_by'; } || echo "$p"
	done)
	[ -z "$out" ] || fail "f: patch without reason and removal gate: $(printf '%s\n' "$out" | first)"
done
out=$(printf '%s\n' "$ALL" | grep -E '^host/src/kc/shim/' | grep -v -x -E 'host/src/kc/shim/(kc_shim\.h|kc_shim\.c)' || true)
[ -z "$out" ] || fail "f: host/src/kc/shim holds more than kc_shim.h and kc_shim.c: $(printf '%s\n' "$out" | first)"

# g. numerics scan (the lint itself runs on the cluster, stage paths)
out=$(git grep -n -E '\bfloat\b|long double|\bpow\(|std::pow|\bexp\(|\blog\(' HEAD -- host/src/kc host/include/ph/kc | sed 's/^HEAD://' \
	| grep -v -E '^(host/src/kc/pynum/|host/include/ph/kc/(pynum|kc_libm)\.h:)' || true)
[ -z "$out" ] || fail "g: float/pow/exp/log outside pynum: $(printf '%s\n' "$out" | first)"
if has host/tools/kc_num/numerics_lint.py; then
	echo "numerics_lint present (run by the gate stage paths on the cluster)"
else
	stub "numerics_lint absent"
fi

# h. wall-clock, blocking, fiber switch, thread_local, unordered_ (scoped to the kc library paths)
scan() { git grep -n -E "$1" HEAD -- host/src/kc host/include/ph/kc | sed 's/^HEAD://' | grep -v -E "$2" || true; }
RT=host/src/kc/rt
WALL='std::chrono|clock_gettime|gettimeofday|esp_timer|(^|[^A-Za-z0-9_])time\('
# std::chrono alone is also allowed in poller_real.cpp (a duration for its timed wait, no clock read; amendment 46): its lines count only
# when they name another wall-clock name
out=$(scan "$WALL" "^$RT/clock_real\.cpp:" | awk -v pr="$RT/poller_real.cpp:" 'index($0, pr) == 1 && $0 !~ /clock_gettime|gettimeofday|esp_timer|(^|[^A-Za-z0-9_])time\(/ { next } { print }')
[ -z "$out" ] || fail "h: wall-clock name outside clock_real.cpp: $(printf '%s\n' "$out" | first)"
BLOCK='sleep|usleep|nanosleep|sleep_for|sleep_until|condition_variable|pthread_cond|pthread_create|std::thread|this_thread|sem_wait|vTaskDelay|xSemaphoreTake|ulTaskNotifyTake|swapcontext|makecontext'
out=$(scan "(^|[^A-Za-z0-9_])($BLOCK)" "^$RT/(fiber_thread|clock_real|poller_real)\.cpp:")
[ -z "$out" ] || fail "h: blocking name outside fiber_thread.cpp, clock_real.cpp, poller_real.cpp: $(printf '%s\n' "$out" | first)"
out=$(scan '(^|[^A-Za-z0-9_])switch_to\(' "^($RT/(reactor|fiber_[^/]*)\.cpp|host/include/ph/kc/fiber\.h):")
[ -z "$out" ] || fail "h: switch_to( outside reactor.cpp, fiber_*.cpp, fiber.h: $(printf '%s\n' "$out" | first)"
out=$(scan '(while|for) *\(.*monotonic\(\)' "^$RT/reactor\.cpp:")
[ -z "$out" ] || fail "h: monotonic() loop outside reactor.cpp: $(printf '%s\n' "$out" | first)"
out=$(scan '(^|[^A-Za-z0-9_])thread_local([^A-Za-z0-9_]|$)|std::rand' '^$^')
[ -z "$out" ] || fail "h: thread_local or std::rand: $(printf '%s\n' "$out" | first)"
# FiberKilled check: catch (...) swallows the fiber-kill exception unless it rethrows; the form without a space counts too
COMMENT_ONLY='^[^:]+:[0-9]+:[[:space:]]*(//|/\*|\*)'
out=$(scan 'catch[[:space:]]*\(\.\.\.\)' "^$RT/|kc: rethrows FiberKilled|$COMMENT_ONLY")
[ -z "$out" ] || fail "h: catch (...) without the FiberKilled rethrow marker: $(printf '%s\n' "$out" | first)"
# ESP-portability: these directories and every kc header except the PC-only two compile for the ESP build of stage 4 (run/, replay/, codec/,
# shim/ and the test tree are PC code)
out=$(git grep -n -E '<iostream>|<fstream>|<filesystem>|std::cout|std::cerr|std::ifstream|std::ofstream' HEAD -- \
	host/src/kc/printer host/src/kc/chan host/src/kc/mcu host/src/kc/motion host/src/kc/io host/src/kc/misc host/src/kc/stubs host/include/ph/kc \
	':(exclude)host/include/ph/kc/run.h' ':(exclude)host/include/ph/kc/fixed_hostenv.h' | sed 's/^HEAD://' | grep -v -E "$COMMENT_ONLY" || true)
[ -z "$out" ] || fail "h: ESP-portability: $(printf '%s\n' "$out" | first)"
RTTI=$(scan 'dynamic_(pointer_)?cast' "$COMMENT_ONLY" | wc -l)
[ "$RTTI" -le 13 ] || fail "h: RTTI ratchet: $RTTI dynamic_cast or dynamic_pointer_cast code lines, limit 13: $(scan 'dynamic_(pointer_)?cast' "$COMMENT_ONLY" | first)"
# PC10 (plan 3 T0.3): the zero pad in front of every trapq lives only in the chelper::Trapq facade, so no kc code allocates a trapq itself
out=$(scan '(^|[^A-Za-z0-9_])trapq_alloc[[:space:]]*\(' "^host/src/kc/chelper/|$COMMENT_ONLY")
[ -z "$out" ] || fail "h: trapq_alloc( outside host/src/kc/chelper/: $(printf '%s\n' "$out" | first)"
out=$(printf '%s\n' "$ALL" | grep -E '^host/(src|include/ph)/kc/(.*/)?chan_m\.cpp$' | while IFS= read -r p; do
	show "$p" | grep -n 'unordered_' | sed "s|^|$p:|"
done)
[ -z "$out" ] || fail "h: unordered_ in a file that writes channels: $(printf '%s\n' "$out" | first)"

# i. allow.json shape (absent passes, no stub); the live-twin count is a stub until plan 4
if has host/test/kc/allow.json; then
	A=$(show host/test/kc/allow.json | tr -d '\n')
	printf '%s' "$A" | grep -q -E '"version"[[:space:]]*:[[:space:]]*1[^0-9]' || fail "i: allow.json: version is not 1"
	ne=$(printf '%s' "$A" | grep -o '"channel"' | wc -l)
	[ "$ne" -le 5 ] || fail "i: allow.json has $ne entries, at most 5"
	nk=$(printf '%s' "$A" | grep -o -E '"channel"[[:space:]]*:[[:space:]]*"k"' | wc -l)
	[ "$nk" -eq "$ne" ] || fail "i: allow.json: an entry has a channel other than k"
	nr=$(printf '%s' "$A" | grep -o -E '"reason"[[:space:]]*:[[:space:]]*"[^"]+"' | wc -l)
	[ "$nr" -eq "$ne" ] || fail "i: allow.json: an entry has no reason"
	nb=$(printf '%s' "$A" | grep -o -E '"removed_by"[[:space:]]*:[[:space:]]*"G([0-9]|1[0-2])"' | wc -l)
	[ "$nb" -eq "$ne" ] || fail "i: allow.json: an entry has no removed_by in G0..G12"
fi
stub "NOT_BUILT_LIVE count (until plan 4)"

# j. refs.sha256 shape when present, else a stub
if has host/test/kc/refs.sha256; then
	R=$(show host/test/kc/refs.sha256)
	[ "$(printf '%s\n' "$R" | head -n 1)" = "# python 3.12.3" ] || fail "j: refs.sha256: first line is not '# python 3.12.3'"
	out=$(printf '%s\n' "$R" | grep -v -E '^#' | grep -v -E '^[0-9a-f]{64}  [^ ].*$' || true)
	[ -z "$out" ] || fail "j: refs.sha256: malformed line: $(printf '%s\n' "$out" | first)"
	printf '%s\n' "$R" | grep -E '^[0-9a-f]{64}  [^ ].*$' | cut -c67- | sort -c -u 2> /dev/null || fail "j: refs.sha256: keys are not sorted (bytewise) and unique"
else
	stub "refs.sha256 absent"
fi

[ "$bad" = 0 ] && echo "kc_check_paths: ok (10 checks, $stubs stubs)"
exit "$bad"
