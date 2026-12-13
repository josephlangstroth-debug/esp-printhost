# SPDX-License-Identifier: GPL-3.0-only
# Gate GCH (the cluster half of G-chip) of the kc gate dispatcher (host/tools/kc_gate.sh). Sourced, never run. Contract 5.4 GCH and
# amendments 77, 81, 85, 86, 87; stage protocol in lib.sh. Eight stages: qemu pc image run identity opcounts paths old (the last two are shared).
#
# Every stage is a thin call of a subcommand of the P10 laptop driver (KP = host/tools/spikes/kc_timing/kc_p10_cluster.sh), which submits the
# cluster jobs; the job names start with ${GP}gch-, so the default prefix of --track p10 is s2-p10-. Stage 2 also runs the track's own checks.
# The stages run inside a pipeline (a subshell), so what one stage tells the next goes through files in $LOG (gch-partial.txt).
#
# Merged tree (no --branch): a missing cross-track input is a FAIL (kc_partial fails). On a branch it is a partial note, each text once per run.
# Test knobs, honoured only with KC_GATE_TEST=1: KC_GCH_QEMU (the QEMU set, dropped by the dispatcher otherwise) and GCH_BREAK (below).

GCH_KP=host/tools/spikes/kc_timing/kc_p10_cluster.sh
GCH_KT=host/tools/spikes/kc_timing
GCH_CH=host/test/kc/golden/chip
GCH_QEMU_DEFAULT=w1,m01,m02,m03,m04,m05
GCH_TAPES=$KC_CORPUS_N   # tapes that pack on the merged tree: one per scenario of the corpus (lib.sh)

# gch_set: the effective QEMU set, comma separated. A set that lacks a member of the default is only honoured on a branch.
gch_set() {
	local s=${KC_GCH_QEMU:-} id
	[ -n "$s" ] || { echo "$GCH_QEMU_DEFAULT"; return 0; }
	if [ "${BRANCH:-0}" != 1 ]; then
		for id in ${GCH_QEMU_DEFAULT//,/ }; do
			case ",$s," in *",$id,"*) ;; *) echo "$GCH_QEMU_DEFAULT"; return 0 ;; esac
		done
	fi
	echo "$s"
}

# gch_kp <out file> <KP args...>: runs KP with the effective set, prints its output, keeps it in <out file>, returns KP's status
gch_kp() {
	local out=$1 rc
	shift
	KC_GCH_QEMU=$(gch_set) bash "$GCH_KP" "$@" 2>&1 | tee "$out"
	rc=${PIPESTATUS[0]}
	return "$rc"
}

# gch_partial <text>: one kc_partial call per text and run ($LOG/gch-partial.txt remembers the texts already passed)
gch_partial() {
	if grep -Fxq -- "$1" "$LOG/gch-partial.txt" 2> /dev/null; then
		echo "partial note: $1 (noted once, an earlier stage has it) [ok]"
		return 0
	fi
	printf '%s\n' "$1" >> "$LOG/gch-partial.txt"
	kc_partial "$1"
}

# gch_kp_status <stage word> <rc> <out file>: a KP command that failed without printing a [FAIL line still fails the stage
gch_kp_status() {
	if [ "$2" -ne 0 ] && ! grep -q '\[FAIL' "$3"; then
		echo "$1 [FAIL: $1: $(basename "$GCH_KP") exited $2 without a table line]"
	fi
	return "$2"
}

# ---- stage 1: QEMU installed, libraries present, probe image boots ----
stage_GCH_qemu() {
	local out=$LOG/gch-qemu.out rc=0
	if [ "${DRY:-0}" = 1 ]; then
		kc_run bash "$GCH_KP" qemu   # never qemu-install: that one downloads
		return 0
	fi
	gch_kp "$out" qemu || rc=$?
	# "qemu: not installed" and every other early exit print no [FAIL line of their own
	gch_kp_status qemu "$rc" "$out" || true
	return "$rc"
}

# gch_run_own <name> <node-or-py> ...: see stage 2 (4); results go to files so that the four jobs can run side by side
gch_selftest_job() {   # <node> <name> <out>
	JOGELAB_NODE=$1 kc_jt "$2" kc_p10_replay "./kc_p10_replay --selftest" "$3" > "$3.table" 2>&1
}

gch_pytest_job() {   # <name> <script> <out>
	"$TOOLS/jogelab-py.sh" --name "$1" --no-back -- python3 "$GCH_KT/tools/$2" > "$3" 2> "$3.err"
}

# ---- stage 2: the PC side: dictionary header, packs, x86-64 and aarch64 replays, the track's own checks, the kc_replay cross-check ----
stage_GCH_pc() {
	local fw hdr=host/test/kc/golden/skr2_dict.h out rc bad=0 id ids="" n last t node
	local selx=$LOG/gch-selftest-x86.out sela=$LOG/gch-selftest-a64.out tp=$LOG/gch-t-pack.out to=$LOG/gch-t-ops.out
	fw=${GCH_FW_DIR:-$(cd "$ROOT/.." && pwd)/skr2-firmware}
	if [ "${DRY:-0}" = 1 ]; then
		kc_run "$TOOLS/jogelab-py.sh" --name "${GP}gch-dict" --also "$fw" -- python3 -I host/tools/kc_gen_dict.py "$fw/klipper.dict"
		kc_run bash "$GCH_KP" pack
		kc_run bash "$GCH_KP" pc
		JOGELAB_NODE=jogewindows kc_jt "${GP}gch-selftest-x86" kc_p10_replay "./kc_p10_replay --selftest" "$selx"
		JOGELAB_NODE=macstudio kc_jt "${GP}gch-selftest-a64" kc_p10_replay "./kc_p10_replay --selftest" "$sela"
		kc_run "$TOOLS/jogelab-py.sh" --name "${GP}gch-t-pack" --no-back -- python3 "$GCH_KT/tools/test_pack_tape.py"
		kc_run "$TOOLS/jogelab-py.sh" --name "${GP}gch-t-ops" --no-back -- python3 "$GCH_KT/tools/test_ops_report.py"
		if [ -f host/src/kc/replay/kc_replay_main.cpp ]; then
			kc_jt "${GP}gch-xcheck" kc_replay "<kc_replay --tape <t> --digest for every packed tape>" "$LOG/gch-xcheck.out"
		else
			echo "(no host/src/kc/replay/kc_replay_main.cpp: the cross-check would be a partial note)"
		fi
		return 0
	fi

	# (1) the dictionary header: kc_replay_main and kc_replay have an #error without it, and the cluster copy of the tree needs it
	out=$LOG/gch-dict.out
	if "$TOOLS/jogelab-py.sh" --name "${GP}gch-dict" --also "$fw" -- python3 -I host/tools/kc_gen_dict.py "$fw/klipper.dict" > "$out" 2> "$out.err" && [ -s "$hdr" ]; then
		echo "pc dictionary header $hdr [ok]"
	else
		tail -n 5 "$out" "$out.err" | sed 's/^/    /'
		echo "pc dictionary header [FAIL: job ${GP}gch-dict did not write $hdr]"
		return 1
	fi

	# (2) the packs first: KP pc replays only the CH/*.kcp1 that exist when it starts
	out=$LOG/gch-pack.out
	rc=0
	gch_kp "$out" pack || rc=$?
	gch_kp_status pack "$rc" "$out" || bad=1
	for id in $(sed -n 's/^pack \([^ ]*\) [0-9][0-9]* records \[ok\]$/\1/p' "$out"); do ids="$ids $id"; done
	n=$(printf '%s\n' $ids | sed '/^$/d' | wc -l | tr -d ' ')
	[ "$bad" -eq 0 ] || return 1

	# (3) the replays on x86-64 and aarch64 (KP stage-chelper, KP d2pack when the D2 packs are absent)
	out=$LOG/gch-pc.out
	rc=0
	gch_kp "$out" pc || rc=$?
	gch_kp_status pc "$rc" "$out" || bad=1
	if [ "${BRANCH:-0}" != 1 ]; then   # merged tree: every tape of the corpus packs and prints its own x86-64 == aarch64 line (the ten D2 lines are extra)
		t=$(sed -n 's/^pc \([^ ]*\) x86-64 == aarch64 \[ok\]$/\1/p' "$out" | grep -vc '^d2_' || true)
		if [ "${n:-0}" != "$GCH_TAPES" ] || [ "${t:-0}" != "$GCH_TAPES" ]; then
			echo "pc tapes [FAIL: $n of $GCH_TAPES tapes packed, $t of $GCH_TAPES x86-64 == aarch64 lines for tapes]"
			bad=1
		else
			echo "pc tapes $n of $GCH_TAPES packed, $t x86-64 == aarch64 lines (plus the D2 packs) [ok]"
		fi
	fi

	# (4) the track's own checks, four cluster jobs side by side: a later edit or a merge-time regression of the P10 tools fails this stage
	gch_selftest_job jogewindows "${GP}gch-selftest-x86" "$selx" &
	gch_selftest_job macstudio "${GP}gch-selftest-a64" "$sela" &
	gch_pytest_job "${GP}gch-t-pack" test_pack_tape.py "$tp" &
	gch_pytest_job "${GP}gch-t-ops" test_ops_report.py "$to" &
	wait
	for node in x86:jogewindows a64:macstudio; do
		out=$LOG/gch-selftest-${node%%:*}.out
		if grep -q '^selftest: ok (8 checks)$' "$out" 2> /dev/null && ! grep -q '\[FAIL' "$out.table" 2> /dev/null; then
			echo "pc selftest ${node##*:} [ok]"
		else
			grep '\[FAIL' "$out.table" 2> /dev/null | sed 's/ \[FAIL/ (FAIL/'
			tail -n 8 "$out" 2> /dev/null | sed 's/^/    /'
			echo "pc selftest ${node##*:} [FAIL: kc_p10_replay --selftest on ${node##*:} did not print selftest: ok (8 checks)]"
			bad=1
		fi
	done
	for t in "test_pack_tape:$tp" "test_ops_report:$to"; do
		out=${t##*:}
		last=$(sed '/^[[:space:]]*$/d' "$out" 2> /dev/null | tail -n 1 || true)
		if [ "$last" = OK ]; then
			echo "pc ${t%%:*} [ok]"
		else
			tail -n 8 "$out" "$out.err" 2> /dev/null | sed 's/^/    /'
			echo "pc ${t%%:*} [FAIL: the last line is '${last:-<none>}', want exactly OK]"
			bad=1
		fi
	done

	# (5) P1's kc_replay on every packed tape against the chip driver's D_pay (host replays only)
	if [ -f host/src/kc/replay/kc_replay_main.cpp ]; then
		if [ -z "$ids" ]; then
			echo "pc kc_replay [FAIL: no tape packed, nothing to compare with kc_replay]"
			bad=1
		else
			gch_xcheck "$ids" || bad=1
		fi
	else
		gch_partial "needs P1 kc_replay" || bad=1
	fi

	# (6) last, so that the call order gives "needs P1 kc_replay, needs P0 W1 tape": no tape at all means the W1 tape is missing
	if [ -z "$ids" ] && grep -q '^pack: no tape in host/test/kc/tape' "$LOG/gch-pack.out"; then
		gch_partial "needs P0 W1 tape" || bad=1
	fi
	return "$bad"
}

# gch_xcheck "<ids>": one cluster job runs kc_replay --digest over the tapes; D_pay of every case must equal the chip driver's x86-64 line
gch_xcheck() {
	local ids=$1 id run out=$LOG/gch-xcheck.out bad=0 want got code
	run="C=\$HOSTSRC/test/kc/tape; for n in $ids; do echo \"=== \$n\"; ./kc_replay --tape \$C/\$n.tape.jsonl --digest; echo \"exit \$? \$n\"; done"
	if ! kc_jt "${GP}gch-xcheck" kc_replay "$run" "$out" > "$out.table" 2>&1; then
		cat "$out.table"
		echo "pc kc_replay [FAIL: job ${GP}gch-xcheck failed]"
		return 1
	fi
	for id in $ids; do
		code=$(sed -n "s/^exit \\([0-9][0-9]*\\) $id\$/\\1/p" "$out.table" | head -n 1)
		got=$(awk -v id="$id" '$0 == "=== " id { on = 1; next } /^exit [0-9]+ / && $3 == id { on = 0 } on && /^digest /' "$out.table" | sed -n 's/.* D_pay=\([0-9a-f]*\) .*/\1/p')
		want=$(grep "^digest scenario=$id " "$GCH_CH/expected-x86_64.digest" | sed -n 's/.* D_pay=\([0-9a-f]*\) .*/\1/p')
		if [ "$code" != 0 ]; then
			echo "pc $id D_pay == kc_replay [FAIL: $id kc_replay exit ${code:-missing}]"; bad=1
		elif [ -z "$got" ] || [ -z "$want" ]; then
			echo "pc $id D_pay == kc_replay [FAIL: $id no digest line from kc_replay or from the chip driver]"; bad=1
		elif [ "$got" = "$want" ]; then
			echo "pc $id D_pay == kc_replay [ok]"
		else
			echo "pc $id D_pay == kc_replay [FAIL: $id D_pay of kc_replay differs from the chip driver's]"; bad=1
		fi
	done
	return "$bad"
}

# gch_set_lacks <stage word> <out file> <line pattern per id, with ID in it>: on the merged tree every member of the QEMU set must have its line
gch_set_lacks() {
	local word=$1 out=$2 pat=$3 id bad=0
	[ "${BRANCH:-0}" != 1 ] || return 0
	for id in $(gch_set | tr ',' ' '); do
		if ! grep -q -- "${pat//ID/$id}" "$out"; then
			echo "$word $id [FAIL: qemu set lacks $id]"
			bad=1
		fi
	done
	return "$bad"
}

# ---- stage 3: one chip image per D2 pack and per member of the QEMU set ----
stage_GCH_image() {
	local out=$LOG/gch-image.out rc=0 want have ids="" id
	if [ "${DRY:-0}" = 1 ]; then
		kc_run bash "$GCH_KP" image
		return 0
	fi
	want=${KC_GCH_QEMU:-}
	[ -z "$want" ] || [ "$want" = "$(gch_set)" ] || echo "gate: KC_GCH_QEMU=$want lacks a member of the default set, the default $GCH_QEMU_DEFAULT is used"
	gch_kp "$out" image || rc=$?
	gch_kp_status image "$rc" "$out" || true
	have=$(gch_set | tr ',' ' ')
	for id in $have; do
		grep -q "^image $id build ok \[ok\]" "$out" && ids="$ids,$id"
	done
	ids=${ids#,}
	echo "gch qemu set: ${ids:-none} [ok]"
	gch_set_lacks image "$out" '^image ID build ok \[ok\]' || rc=1
	return "$rc"
}

# ---- stage 4: every image under QEMU on mini-s ----
stage_GCH_run() {
	local out=$LOG/gch-run.out rc=0
	if [ "${DRY:-0}" = 1 ]; then
		kc_run bash "$GCH_KP" run
		return 0
	fi
	gch_kp "$out" run || rc=$?
	gch_kp_status run "$rc" "$out" || true
	gch_set_lacks run "$out" '^run ID qemu rc=0 .*\[ok\]' || rc=1
	return "$rc"
}

# ---- stage 5: the chip's D_pay, D_full, D_batch and D_ret equal x86-64's: the soft-double bit-exactness claim ----
# GCH_BREAK=1 (only with KC_GATE_TEST=1) flips one hex digit of the D_full of d2_0 in the chip log before the comparison; the log is restored afterwards.
stage_GCH_identity() {
	local out=$LOG/gch-identity.out rc=0 log=$GCH_CH/qemu-d2_0.log bak=$LOG/gch-break.qemu-d2_0.log d n
	if [ "${DRY:-0}" = 1 ]; then
		kc_run bash "$GCH_KP" identity
		return 0
	fi
	if [ -n "${GCH_BREAK:-}" ] && [ "${KC_GATE_TEST:-}" != 1 ]; then echo "gate: ignoring test knob GCH_BREAK"; fi
	if [ "${GCH_BREAK:-}" = 1 ] && [ "${KC_GATE_TEST:-}" = 1 ]; then
		echo "gate: GCH_BREAK=1, one hex digit of D_full in $log is flipped for this stage"
		cp -f "$log" "$bak" || { echo "identity [FAIL: GCH_BREAK: no $log]"; return 1; }
		trap "cp -f '$bak' '$log'" EXIT   # expanded now: the locals are gone when the stage subshell exits
		d=$(sed -n 's/^digest scenario=d2_0 case=0 .* D_full=\(.\).*/\1/p' "$log" | head -n 1)
		n=1; [ "$d" = 1 ] && n=0
		sed -i "/^digest scenario=d2_0 case=0 /s/ D_full=./ D_full=$n/" "$log"
	fi
	gch_kp "$out" identity || rc=$?
	[ ! -f "$bak" ] || cp -f "$bak" "$log"
	gch_kp_status identity "$rc" "$out" || true
	gch_set_lacks identity "$out" '^identity ID D_pay D_full D_batch D_ret equal \[ok\]' || rc=1
	return "$rc"
}

# ---- stage 6: operation counts per axis (informational values; a scenario without counts fails) and the load estimate ----
stage_GCH_opcounts() {
	local out=$LOG/gch-ops.out rc=0 est=$LOG/gch-estimate.txt text brflag="" id files=""
	[ "${BRANCH:-0}" != 1 ] || brflag=--branch
	if [ "${DRY:-0}" = 1 ]; then
		kc_run bash "$GCH_KP" ops $brflag
		kc_run "$TOOLS/jogelab-py.sh" --name "${GP}gch-est" --no-back -- python3 "$GCH_KT/tools/ops_report.py" estimate "$GCH_CH/opcounts-*.json" --speed 150
		return 0
	fi
	gch_kp "$out" ops $brflag > "$out.shown" || rc=$?
	grep -v '^partial: ' "$out.shown"
	gch_kp_status opcounts "$rc" "$out" || true
	while IFS= read -r text; do
		gch_partial "${text#partial: }" || rc=1
	done < <(grep '^partial: ' "$out.shown" || true)
	if [ "${BRANCH:-0}" != 1 ]; then   # a missing w1 or m<nn> of the set (KP ops only judges the scenarios that have a pack)
		for id in $(gch_set | tr ',' ' '); do
			if [ ! -s "$GCH_CH/opcounts-$id.json" ] && ! grep -q "opcounts $id \[FAIL" "$out"; then
				echo "opcounts $id [FAIL: opcounts: no counts for $id]"
				rc=1
			fi
		done
	fi
	# the ESTIMATE of SPEC 5.9's assumed cycles over the counts of this run (not a glob: a file of an earlier run with other scenarios must not enter it);
	# printed here, pasted into docs/dev/kc-as-built-p10.md
	for id in $(sed -n 's/^opcounts \([^ ]*\) shaper=.*/\1/p' "$out"); do files="$files $GCH_CH/opcounts-$id.json"; done
	if [ -n "$files" ] && "$TOOLS/jogelab-py.sh" --name "${GP}gch-est" --no-back -- python3 "$GCH_KT/tools/ops_report.py" estimate $files --speed 150 > "$est" 2> "$est.err" && grep -q '^estimate ' "$est"; then
		cat "$est"
		echo "opcounts estimate at 150 mm/s, SPEC 5.9 assumed cycles (an estimate, not a measurement) [ok]"
	else
		tail -n 5 "$est" "$est.err" | sed 's/^/    /'
		echo "opcounts estimate [FAIL: job ${GP}gch-est printed no estimate line]"
		rc=1
	fi
	return "$rc"
}
