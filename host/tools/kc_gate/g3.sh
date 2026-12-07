# SPDX-License-Identifier: GPL-3.0-only
# Gate G3 (track P2): the C++ Reactor reproduces the trace of Klipper's reactor.py, trace for trace. Sourced by host/tools/kc_gate.sh, never run.
# Contract 5.4 (G3, eight stages), 5.5, 6.3 and amendments 17, 50, 54, 56. Stages 7 `paths` and 8 `old` are the shared ones of lib.sh.
#   1 build       kc_p2_tests and kc_trace_run on jogewindows (musl), jogelab-vm (glibc x86-64) and macstudio (aarch64)
#   2 unit        ./kc_p2_tests on the three nodes: N passed, 0 failed, 0 skipped, every test prefix listed
#   3 python      Klipper's real reactor.py over the 20 traces and 2000 generated seeds (noble), results back to golden/reactor, anti-drift digests
#   4 cpp         kc_trace_run on the same traces on the three nodes: byte equal to the Python outputs, 0 differences; then the permanent poller differential (vp_py.py against kc_vp_run, 300 sequences)
#   5 sanitizers  ASan+UBSan build of stages 2 and 4 on jogewindows and macstudio; TSan once on jogelab-vm (informational)
#   6 crosscheck  P0's vtime.VirtualReactor runs the 20 traces through g3_trace.py --reactor-class (merged tree; partial note on a branch)
# Every job is a cluster job (jogelab-test.sh through kc_jt, kc_noble.sh); the laptop only drives them and filters text with grep, sed and sha256sum.
# The run strings contain no single quote (contract amendment 54). Jobs of one stage that run on different nodes run side by side.

# Anti-drift records of Task P2.1 Step 5 (commit f0c335f "kc: P2 G3 kit, traces and Python harness", taken from the unmodified kit scripts g3_trace.py,
# g3_gen.py, run_all.sh): the event count of the 2000-seed run and the sha256 of its gen.sha256. A later edit of g3_trace.py or g3_gen.py that changes
# the 2000 generated outputs consistently (so stage 4 would still say "equal") cannot pass stage 3.
G3_EVENTS=686778
G3_GEN_DIGEST=3ef5ea3b5fd962ea25b6a101fd4c958b94e893395ea6d66220bfc381c37a22c4

# test knob: GATE_BREAK is honoured only together with KC_GATE_TEST=1 (contract amendment 50)
if [ -n "${GATE_BREAK:-}" ] && [ "${KC_GATE_TEST:-}" != 1 ]; then
	echo "gate: ignoring test knob GATE_BREAK"
	unset GATE_BREAK
fi

# the three C++ nodes: <label used in job names> <node>; jogewindows is the default node of kc_jt (no prefix), the others name theirs
G3_NODES="musl:jogewindows glibc:jogelab-vm a64:macstudio"

# g3_job <node> <name> "<targets>" "<cmd>": one jogelab-test.sh job on <node>; status = the job's
g3_job() {
	local node=$1 name=$2 targets=$3 cmd=$4
	case $node in
		jogewindows) kc_jt "$name" "$targets" "$cmd" "$LOG/$name.out" ;;
		*) JOGELAB_NODE=$node kc_jt "$name" "$targets" "$cmd" "$LOG/$name.out" ;;
	esac
}

# g3_bg <node> <name> "<targets>" "<cmd>": g3_job in the background (under --dry-run in the foreground, which only prints the command); the lines the job
# printed go to $LOG/<name>.lines, its status to $LOG/<name>.rc. g3_wait waits for all of them.
g3_bg() {
	if [ "${DRY:-0}" = 1 ]; then g3_job "$@"; return 0; fi
	( g3_job "$@" > "$LOG/$2.lines" 2>&1; echo $? > "$LOG/$2.rc" ) &
}
g3_wait() { wait; }

# g3_jobok <stage> <label> <name>: false (after printing the failure) unless the job <name> finished with status 0
g3_jobok() {
	local rc
	rc=$(cat "$LOG/$3.rc" 2> /dev/null)
	if [ "$rc" = 0 ]; then return 0; fi
	grep '\[FAIL' "$LOG/$3.lines" | head -n 3
	echo "$1 $2 [FAIL: job $3 exit ${rc:-unknown}]"
	return 1
}

# ---- 1 build ----
stage_G3_build() {
	local spec label node
	for spec in $G3_NODES; do
		label=${spec%%:*}; node=${spec#*:}
		g3_bg "$node" "${GP}g3-$label" "kc_p2_tests kc_trace_run" "ls kc_p2_tests kc_trace_run"
	done
	g3_wait
	[ "${DRY:-0}" = 1 ] && return 0
	for spec in $G3_NODES; do
		label=${spec%%:*}
		g3_jobok build "$label" "${GP}g3-$label" || continue
		if grep -qx kc_p2_tests "$LOG/${GP}g3-$label.lines" && grep -qx kc_trace_run "$LOG/${GP}g3-$label.lines"; then
			echo "build $label kc_p2_tests kc_trace_run [ok]"
		else
			echo "build $label [FAIL: kc_p2_tests or kc_trace_run missing after the build]"
		fi
	done
	return 0
}

# ---- 2 unit ----
stage_G3_unit() {
	local spec label node f n p bench
	for spec in $G3_NODES; do
		label=${spec%%:*}; node=${spec#*:}
		g3_bg "$node" "${GP}g3-$label" "kc_p2_tests kc_trace_run" "./kc_p2_tests; ./kc_p2_tests --list"
	done
	g3_wait
	[ "${DRY:-0}" = 1 ] && return 0
	for spec in $G3_NODES; do
		label=${spec%%:*}; node=${spec#*:}; f=$LOG/${GP}g3-$label.lines
		g3_jobok unit "$node" "${GP}g3-$label" || continue
		# the summary of the run is the one line of this shape; --list prints bare names, so the last line of the output is never the summary
		n=$(grep -E '^[0-9]+ passed, [0-9]+ failed, [0-9]+ skipped$' "$f" | tail -n 1)
		if [ -z "$n" ]; then
			echo "unit $node [FAIL: no summary line (the test executable did not finish)]"
			continue
		fi
		case $n in
			*" passed, 0 failed, 0 skipped") ;;
			*) grep -E '^(FAIL|SKIP) ' "$f" | head -n 5; echo "unit $node [FAIL: $n]"; continue ;;
		esac
		for p in clock fiber reactor completion mutex poller feed trace; do
			if ! grep -q "^${p}_" "$f"; then echo "unit $node [FAIL: no listed test with prefix ${p}_]"; continue 2; fi
		done
		echo "unit $node $n [ok]"
		bench=$(sed -n 's/^bench fiber_switch_pair_us=\(.*\)$/\1/p' "$f" | head -n 1)
		if [ -n "$bench" ]; then
			echo "bench $node fiber_switch_pair_us=$bench (informational) [ok]"
		else
			echo "bench $node [FAIL: no fiber_switch_pair_us line]"
		fi
	done
	return 0
}

# P2.1's table (F4 section 4.4): the first 16 hex digits of the sha256 of each hand-written trace's Python output, one name per line
G3_OUT_TABLE() {
	cat <<'TABLE'
t01_order_equal_wake 1564231d8e5229a3
t02_register_during_pass f8c583aeb52b9753
t03_update_timer_now 234a59928f6750b4
t04_unregister_in_pass 409033d4343441fe
t05_pause_from_timer_handoff 3c4f307d4347da27
t06_second_pause_keeps_slot 8047c7f017c26a0a
t07_nested_pause_free_list 6c1db38501170d8e
t08_mutex_three_waiters 163c92a2d92d0972
t09_completion_timeouts dc2a0854354015d5
t10_poll_rounding 7516935dd9adb82f
t11_async d0d2403e2b8bb3d9
t12_end_from_nested_fiber 9d7aa978fb70ffd8
t13_exception_and_rerun 1fb8ecc3dc35547f
t14_sys_pause_before_run bbbdc58ef28ec163
t15_yield_interleave 3e0f31752e51e028
t16_mutex_with_pause_and_callback dcd035e799128cb6
t17_pause_now_yield 3d81f2cf4ee0d21c
t18_locked_mutex_timer_unlock d63965e18d3f3bfc
t19_fd_read_callback_pauses e3ce51a6840d2818
t20_fd_unregister_during_read 37e3df6b70e7778c
TABLE
}

# ---- 3 python ----
stage_G3_python() {
	local o=$LOG/${GP}g3-ref.out rc line name want got s gd bad=0 n20 gold=host/test/kc/golden/reactor
	local run
	# all of it in the one noble job: the 2000-seed run bracketed by date +%s, the hashes of the 20 outputs (nothing is hashed on the laptop), the
	# committed trace hashes, the harness's own unit tests (run once in P2.1) and the digest of gen.sha256
	run='rm -rf $KC_WORK/reactor; t0=$(date +%s); sh host/tools/kc_g3/run_all.sh py $KC_WORK/reactor 2000; echo "run_all rc $?"; t1=$(date +%s); echo "elapsed-s $((t1 - t0))"'
	run="$run"'; (cd $KC_WORK/reactor && sha256sum t[0-9][0-9]_*.out | sed "s/^/out /")'
	run="$run"'; echo "gen-digest $(sha256sum < $KC_WORK/reactor/gen.sha256 | cut -d" " -f1)"'
	run="$run"'; (cd $KC_SRC/host/test/kc/reactor && grep -v "^#" traces.sha256 | sha256sum -c - > $KC_WORK/tc.log 2>&1; echo "trace-check rc $?"; sed "s/^/trace-check /" $KC_WORK/tc.log)'
	run="$run"'; python -m unittest discover -s host/tools/kc_g3 -p test_g3.py > $KC_WORK/ut.log 2>&1; echo "unittest rc $?"; echo "unittest last $(tail -n 1 $KC_WORK/ut.log)"; tail -n 6 $KC_WORK/ut.log | sed "s/^/unittest /"'
	if [ "${DRY:-0}" = 1 ]; then
		kc_noble --name "${GP}g3-ref" --time 25 --fetch "reactor:$ROOT/$gold" -- "$run"
		return 0
	fi
	kc_noble --name "${GP}g3-ref" --time 25 --fetch "reactor:$ROOT/$gold" -- "$run" > "$o" 2>&1
	rc=$?
	if [ "$rc" -ne 0 ]; then
		tail -n 12 "$o" | sed 's/^/    /'
		echo "python noble job ${GP}g3-ref [FAIL: kc_noble exit $rc]"
		return 0
	fi
	# the summary of run_all.sh is found by grep: the combined command prints more after it
	line=$(grep '^g3 python 20 traces, 2000 seeds, 0 failures,' "$o" | tail -n 1)
	if [ "$line" = "g3 python 20 traces, 2000 seeds, 0 failures, $G3_EVENTS events" ]; then
		echo "python ${line#g3 python } [ok]"
	elif [ -n "$line" ]; then
		echo "python [FAIL: $line (P2.1 recorded $G3_EVENTS events)]"
	else
		grep -E '^(FAIL|NONDETERMINISTIC|seed |g3 python)' "$o" | head -n 8
		echo "python [FAIL: no line starting g3 python 20 traces, 2000 seeds, 0 failures,]"
	fi
	s=$(sed -n 's/^elapsed-s \([0-9][0-9]*\)$/\1/p' "$o" | head -n 1)
	if [ -n "$s" ]; then echo "elapsed python 2000 seeds $s s [ok]"; else echo "elapsed python [FAIL: no elapsed-s line]"; fi
	n20=0
	while read -r name want; do
		[ -n "$name" ] || continue
		got=$(sed -n "s/^out \([0-9a-f]\{64\}\)  $name\.out\$/\1/p" "$o" | head -n 1)
		if [ -n "$got" ] && [ "${got:0:16}" = "$want" ]; then
			echo "python $name $want [ok]"
			n20=$((n20 + 1))
		else
			echo "python $name [FAIL: sha256 prefix ${got:0:16} differs from P2.1's $want]"
		fi
	done < <(G3_OUT_TABLE)
	[ "$n20" = 20 ] || echo "python [FAIL: $n20 of 20 hand-written outputs match P2.1's table]"
	if [ "$(sed -n 's/^trace-check rc //p' "$o" | head -n 1)" = 0 ] && [ "$(grep -c '^trace-check traces/t[0-9][0-9]_.*\.trace: OK$' "$o")" = 20 ]; then
		echo "python traces.sha256 20 traces OK [ok]"
	else
		grep '^trace-check' "$o" | head -n 6
		echo "python traces.sha256 [FAIL: sha256sum -c did not report 20 OK lines]"
	fi
	if [ "$(sed -n 's/^unittest rc //p' "$o" | head -n 1)" = 0 ] && [ "$(sed -n 's/^unittest last //p' "$o" | head -n 1)" = OK ]; then
		echo "python unittest test_g3 OK [ok]"
	else
		grep '^unittest' "$o" | head -n 8
		echo "python unittest test_g3 [FAIL: the last line is not exactly OK]"
	fi
	gd=$(sed -n 's/^gen-digest \([0-9a-f]\{64\}\)$/\1/p' "$o" | head -n 1)
	if [ "$gd" = "$G3_GEN_DIGEST" ]; then
		echo "python gen.sha256 digest ${gd:0:16} equals P2.1 [ok]"
	else
		echo "python gen.sha256 digest [FAIL: ${gd:-missing} differs from P2.1's $G3_GEN_DIGEST]"
	fi
	# the copy that came back to golden/reactor (stage 4 and the C++ jobs read it) is the one the job hashed
	for name in $(sed -n 's/^out [0-9a-f]\{64\}  \(t[0-9][0-9]_.*\)\.out$/\1/p' "$o"); do
		got=$(sha256sum < "$gold/$name.out" 2> /dev/null | cut -d' ' -f1)
		want=$(sed -n "s/^out \([0-9a-f]\{64\}\)  $name\.out\$/\1/p" "$o" | head -n 1)
		[ -n "$got" ] && [ "$got" = "$want" ] || bad=$((bad + 1))
	done
	got=$(sha256sum < "$gold/gen.sha256" 2> /dev/null | cut -d' ' -f1)
	[ "$got" = "$G3_GEN_DIGEST" ] || bad=$((bad + 1))
	if [ "$bad" = 0 ] && [ -s "$gold/gen_traces.tar.gz" ]; then
		echo "python fetched golden/reactor equals the job's outputs [ok]"
	else
		echo "python fetched golden/reactor [FAIL: $bad of the 21 fetched files differ from the job's, or gen_traces.tar.gz is missing]"
	fi
	return 0
}

# the run string of stage 4: the cpp run bracketed by date +%s inside the job (no single quote inside, contract amendment 54)
G3_CPP_RUN='t0=$(date +%s); sh $HOSTSRC/tools/kc_g3/run_all.sh cpp ./kc_trace_run $HOSTSRC/test/kc/reactor/traces $HOSTSRC/test/kc/golden/reactor; echo "g3 rc $?"; t1=$(date +%s); echo "elapsed-s $((t1 - t0))"'

# the permanent differential of VirtualPoller and Feed (T0.13): a noble job generates the scripted sequences with vtime.VPoll over real pipes (the
# corner features all on: empty chunk, modify after EOF, null end time) and writes spec.txt, py.txt and feat.txt; a jogewindows job replays spec.txt
# through kc_vp_run and compares with py.txt. G3_VP_N sequences; no single quote in either run string (contract amendment 54).
G3_VP_N=300
G3_VPY_RUN='mkdir -p $KC_WORK/vpoll && python host/tools/kc_g3/vp_py.py '$G3_VP_N' $KC_WORK/vpoll 1 1 1'
G3_VP_RUN='./kc_vp_run $HOSTSRC/test/kc/golden/vpoll/spec.txt > vp.cpp.txt; cmp vp.cpp.txt $HOSTSRC/test/kc/golden/vpoll/py.txt && echo "g3 vpoll $(grep -c "^SCN " vp.cpp.txt) sequences equal"'

# g3_vp_features <feat file>: a text filter over the four "FEAT <name> <n>" lines vp_py.py counted while it generated. Prints the stage's line and
# returns 0 when every count is at least 1; otherwise prints the FAIL line (the first name in the order empty, modify_after_eof, null_eof,
# hup_without_in whose count is 0, or "no feature counts" for a missing file or a missing line) and returns 1.
g3_vp_features() {
	local r
	r=$(awk '
		$1 == "FEAT" && NF == 3 && $3 ~ /^[0-9]+$/ { n[$2] = $3 }
		END {
			split("empty modify_after_eof null_eof hup_without_in", names, " ")
			for (i = 1; i <= 4; i++) if (!(names[i] in n)) { print "nocounts"; exit }
			for (i = 1; i <= 4; i++) if (n[names[i]] < 1) { print "never " names[i]; exit }
			print "ok " n["empty"] " " n["modify_after_eof"] " " n["null_eof"] " " n["hup_without_in"]
		}' "$1" 2> /dev/null)
	case $r in
		"ok "*) set -- $r; echo "g3 vpoll features: empty $2 modify_after_eof $3 null_eof $4 hup_without_in $5 [ok]"; return 0 ;;
		"never "*) echo "cpp vpoll [FAIL: feature ${r#never } never generated]"; return 1 ;;
		*) echo "cpp vpoll [FAIL: no feature counts]"; return 1 ;;
	esac
}

# g3_vp_stage: the two jobs of the differential and their verdict lines (stage 4's last part); under --dry-run it only prints the two commands
g3_vp_stage() {
	local rc n o=$LOG/${GP}g3-vpy.out l=$LOG/${GP}g3-vp.lines
	if [ "${DRY:-0}" = 1 ]; then
		kc_noble --name "${GP}g3-vpy" --cpus 2 --time 10 --fetch "vpoll:$ROOT/host/test/kc/golden/vpoll" -- "$G3_VPY_RUN"
		g3_job jogewindows "${GP}g3-vp" kc_vp_run "$G3_VP_RUN"
		return 0
	fi
	# a stale spec.txt, py.txt or feat.txt of an earlier run must never be reused: the fetch below refills the directory
	rm -rf "$ROOT/host/test/kc/golden/vpoll"
	kc_noble --name "${GP}g3-vpy" --cpus 2 --time 10 --fetch "vpoll:$ROOT/host/test/kc/golden/vpoll" -- "$G3_VPY_RUN" > "$o" 2>&1
	rc=$?
	if [ "$rc" -ne 0 ]; then
		tail -n 12 "$o" | sed 's/^/    /'
		echo "cpp vpoll [FAIL: job ${GP}g3-vpy exit $rc]"
		return 0
	fi
	g3_job jogewindows "${GP}g3-vp" kc_vp_run "$G3_VP_RUN" > "$l"
	rc=$?
	if [ "$rc" -ne 0 ]; then
		tail -n 6 "$l" | sed 's/^/    /'
		echo "cpp vpoll [FAIL: job ${GP}g3-vp exit $rc]"
		return 0
	fi
	n=$(sed -n 's/^g3 vpoll \([0-9][0-9]*\) sequences equal$/\1/p' "$l" | tail -n 1)
	if [ "$n" = "$G3_VP_N" ]; then
		echo "g3 vpoll $n sequences equal [ok]"
	elif [ -n "$n" ]; then
		echo "cpp vpoll [FAIL: $n sequences equal, expected $G3_VP_N]"
		return 0
	else
		echo "cpp vpoll [FAIL: sequences differ or no result line]"
		return 0
	fi
	g3_vp_features host/test/kc/golden/vpoll/feat.txt
	return 0
}

# ---- 4 cpp ----
stage_G3_cpp() {
	local spec label node f line s t05=host/test/kc/golden/reactor/t05_pause_from_timer_handoff.out d new broke=0
	if [ "${GATE_BREAK:-}" = 1 ] && [ "${KC_GATE_TEST:-}" = 1 ] && [ "${DRY:-0}" != 1 ]; then
		# test switch: flip the first hex digit of line 1 of one golden output (restored below), the stage must then say [FAIL: differ
		[ -f "$t05" ] || { echo "cpp [FAIL: differ test switch: $t05 is missing]"; return 0; }
		cp "$t05" "$LOG/t05.orig" || return 1
		d=$(sed -n '1s/^[0-9]\{4\} \(.\).*/\1/p' "$t05")
		if [ "$d" = 0 ]; then new=1; else new=0; fi
		sed -i "1s/^\([0-9]\{4\} \)./\1$new/" "$t05"
		broke=1
		echo "gate: test switch GATE_BREAK flipped one hex digit of $t05"
	fi
	for spec in $G3_NODES; do
		label=${spec%%:*}; node=${spec#*:}
		g3_bg "$node" "${GP}g3-$label" "kc_trace_run" "$G3_CPP_RUN"
	done
	g3_wait
	if [ "$broke" = 1 ]; then cp "$LOG/t05.orig" "$t05"; fi
	if [ "${DRY:-0}" = 1 ]; then g3_vp_stage; return 0; fi
	for spec in $G3_NODES; do
		label=${spec%%:*}; node=${spec#*:}; f=$LOG/${GP}g3-$label.lines
		g3_jobok cpp "$node" "${GP}g3-$label" || continue
		line=$(grep '^g3 cpp ' "$f" | tail -n 1)
		if [ "$line" = "g3 cpp 20 traces equal, 2000 generated equal, 0 differences" ]; then
			echo "cpp $node ${line#g3 cpp } [ok]"
		elif [ -n "$line" ]; then
			echo "cpp $node [FAIL: differ: $line]"
		else
			echo "cpp $node [FAIL: no g3 cpp result line]"
			continue
		fi
		s=$(sed -n 's/^elapsed-s \([0-9][0-9]*\)$/\1/p' "$f" | head -n 1)
		if [ -n "$s" ]; then echo "elapsed cpp $node $s s [ok]"; else echo "elapsed cpp $node [FAIL: no elapsed-s line]"; fi
	done
	g3_vp_stage
	return 0
}

# ---- 5 sanitizers ----
G3_SAN_RUN='cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p2_tests kc_trace_run && cd ../san && echo "asan-init kc_p2_tests $(nm kc_p2_tests | grep -c __asan_init)" && ./kc_p2_tests && sh $HOSTSRC/tools/kc_g3/run_all.sh cpp ./kc_trace_run $HOSTSRC/test/kc/reactor/traces $HOSTSRC/test/kc/golden/reactor'
G3_TSAN_RUN='cmake -S $HOSTSRC -B ../tsan -G Ninja -DCMAKE_CXX_FLAGS="-fsanitize=thread -fno-omit-frame-pointer" -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread >/dev/null && ninja -C ../tsan kc_p2_tests && cd ../tsan && ./kc_p2_tests; echo "tsan-rc $?"'

stage_G3_sanitizers() {
	local node f n bad rc tsan
	for node in jogewindows macstudio; do
		g3_bg "$node" "${GP}g3-san-$node" "kc_p2_tests" "$G3_SAN_RUN"
	done
	g3_bg jogelab-vm "${GP}g3-san-tsan" "kc_p2_tests" "$G3_TSAN_RUN"
	g3_wait
	[ "${DRY:-0}" = 1 ] && return 0
	for node in jogewindows macstudio; do
		f=$LOG/${GP}g3-san-$node.lines
		g3_jobok san "$node" "${GP}g3-san-$node" || continue
		bad=$(grep -E 'AddressSanitizer|LeakSanitizer|UndefinedBehaviorSanitizer|runtime error:' "$f" | head -n 3)
		if [ -n "$bad" ]; then
			printf '%s\n' "$bad" | sed 's/^/    /'
			echo "san $node [FAIL: sanitizer report in the output]"
			continue
		fi
		n=$(grep -E '^[0-9]+ passed, [0-9]+ failed, [0-9]+ skipped$' "$f" | tail -n 1)
		if printf '%s\n' "$n" | grep -Eq '^[1-9][0-9]* passed, 0 failed, 0 skipped$'; then   # n above 0: "0 passed" is not a pass (GM12)
			echo "san $node unit $n [ok]"
		else
			echo "san $node [FAIL: unit summary '${n:-missing}']"; continue
		fi
		if kc_asan_count_ok "$f" kc_p2_tests; then
			echo "san $node asan-init kc_p2_tests [ok]"
		else
			echo "san $node [FAIL: no __asan_init in kc_p2_tests]"; continue
		fi
		if grep -qx 'g3 cpp 20 traces equal, 2000 generated equal, 0 differences' "$f"; then
			echo "san $node cpp 20 traces equal, 2000 generated equal, 0 differences [ok]"
		else
			echo "san $node [FAIL: no g3 cpp result line with 0 differences]"
			continue
		fi
		echo "san $node no ASan or UBSan report [ok]"
	done
	# TSan once, informational: the result is reported, never a stage failure
	f=$LOG/${GP}g3-san-tsan.lines
	rc=$(cat "$LOG/${GP}g3-san-tsan.rc" 2> /dev/null)
	n=$(grep -E '^[0-9]+ passed, [0-9]+ failed, [0-9]+ skipped$' "$f" | tail -n 1)
	tsan=fail
	case $n in *" passed, 0 failed, 0 skipped") [ "$rc" = 0 ] && [ "$(sed -n 's/^tsan-rc //p' "$f" | tail -n 1)" = 0 ] && ! grep -q ThreadSanitizer "$f" && tsan=pass ;; esac
	if [ "$tsan" = pass ]; then
		echo "tsan jogelab-vm pass (informational) [ok]"
	else
		grep -E 'ThreadSanitizer|^FAIL ' "$f" | head -n 5 | sed 's/^/    /'
		echo "tsan jogelab-vm fail (informational) [ok]"
	fi
	return 0
}

# ---- 6 crosscheck ----
stage_G3_crosscheck() {
	local o=$LOG/${GP}g3-xchk.out rc run n d
	if [ ! -f host/tools/kc_ref/vtime.py ]; then
		kc_partial "crosscheck needs host/tools/kc_ref/vtime.py from P0"
		return $?
	fi
	run='for f in host/test/kc/reactor/traces/*.trace; do b=$(basename $f .trace); if python host/tools/kc_g3/g3_trace.py --klippy $KC_INPUTS/klipper/klippy --reactor-class host/tools/kc_ref:vtime:VirtualReactor $f | cmp - host/test/kc/golden/reactor/$b.out; then echo "xchk $b equal"; else echo "xchk $b DIFFERENT"; fi; done'
	if [ "${DRY:-0}" = 1 ]; then
		kc_noble --name "${GP}g3-xchk" --time 10 -- "$run"
		return 0
	fi
	kc_noble --name "${GP}g3-xchk" --time 10 -- "$run" > "$o" 2>&1
	rc=$?
	if [ "$rc" -ne 0 ]; then
		tail -n 12 "$o" | sed 's/^/    /'
		echo "crosscheck noble job ${GP}g3-xchk [FAIL: kc_noble exit $rc]"
		return 0
	fi
	n=$(grep -c '^xchk t[0-9][0-9]_.* equal$' "$o")
	d=$(grep '^xchk .* DIFFERENT$' "$o" | head -n 5)
	if [ "$n" = 20 ] && [ -z "$d" ]; then
		echo "crosscheck 20 traces equal [ok]"
	else
		[ -z "$d" ] || printf '%s\n' "$d" | sed 's/^/    /'
		echo "crosscheck [FAIL: $n of 20 traces equal to golden/reactor]"
	fi
	return 0
}
