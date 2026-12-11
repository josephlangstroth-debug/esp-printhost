# SPDX-License-Identifier: GPL-3.0-only
# Gate G4 (the config phase of plan 2: the core's output against the 32 references, spec phase P3) of the kc gate dispatcher (host/tools/kc_gate.sh).
# Sourced, never run. Stage protocol in lib.sh; the stage table is KC_STAGES_G4 there (11 stages: inputs build unit pi run compare labels thermistor
# sanitizers paths old). Contract 3.1 and section 8; amendments 19 to 22, 26, 27, 36 and 49 of its last section.
#
# Gate milestone A (HO-G), this file so far:
#   1 inputs      noble job g4-inputs: kc_scn list, kc_cmp manifest --check, settings.jsonl and objects.jsonl of every reference (g4_inputs.sh), and
#                 on the laptop the scenario-key count of refs.sha256
#   2 build       kc_p3_tests on jogewindows (musl) and kc_run on jogelab-vm (glibc), side by side
#   3 unit        one job: --list, then the five groups core mcu motion io misc; the names are judged first (the filter is a substring match)
#   4 pi          noble job g4-pi: the private home of every scenario (g4_pi.sh)
#   5 run         (gate milestone B, G.2) job g4-run on jogelab-vm: kc_run on the private home of every scenario (g4_run.sh)
#   6 compare     (gate milestone B, G.3) noble job g4-compare: the canary (a reference copy compared with itself, with one E row and with one
#                 settings line changed) and per scenario kc_cmp normalise of a copy of the stage 5 output and kc_cmp compare --cut config
#                 (g4_compare.sh); the copies stay under G4_GOT for stage 8
#   7 labels      (gate milestone B, G.4) noble job g4-labels (kc_cmp labels --cut config over every reference) and job g4-runbuild on jogelab-vm
#                 (./kc_run --list-labels); every reference label must be in the table (comm -13 of the two sorted sets)
#   8 thermistor  the unit part (./kc_p3_tests io_thermistor_) and, from G.4, noble job g4-therm (g4_therm.sh): the three owner thermistor pairs
#                 of query_analog_in, counted in the normalised copies of stage 6 and in the references (contract 7)
#   9 sanitizers  the unit part (ASan/UBSan build of kc_p3_tests) and, from G.2, job g4-sanrun on jogelab-vm: the sanitized kc_run on c00 and m01,
#                 compared byte for byte with the output of stage 5
# Stages 10 (paths) and 11 (old) are the shared functions of lib.sh.
#
# Every job writes its lines to $LOG/<name>.lines and its exit status to $LOG/<name>.rc (g4_jt, g4_nj). A stage that runs a job calls g4_ran for it
# first: a job that printed every expected line and was then killed (the Slurm time limit, a dropped ssh) never passes. The judges (g4_judge_*,
# g4_check_names) are pure functions of a lines file and print table lines only; they never call a job, so test_gate.sh feeds them canned text.
# The helper scripts g4_inputs.sh, g4_pi.sh, g4_compare.sh and g4_therm.sh run inside a noble job (POSIX sh) and end with exit 0 after their labelled lines: their failures are
# in the lines, so a non-zero status means a killed job or a broken script.
# On a track branch (--branch) the branch is read from git (g4_branch_name) and the table of contract 8.3 (g4_branch_stages, g4_branch_needs) says
# which group stage 3 judges and which tracks the partial stages need; every stage starts with g4_plan.

G4_CL=/shared/home/hpc/ratos-esp/kc
G4_TRACKS="core mcu motion io misc"
G4_SAN_IDS="c00 m01"   # the scenarios of the sanitized kc_run (contract 8.2 row 9)
G4_THERM="heater_bed:c00:18:12005:32303 extruder:c00:26:652:32332 bare1:m01:13:1290:32303"   # name:id:oid:min:max, the owner thermistor pairs (contract 7, 8.2 row 8)

# the run strings: single-quoted, so that nothing expands on the laptop and the node expands $HOSTSRC, $t and $?; no single quote inside
G4_UNIT_RUN='./kc_p3_tests --list > g4.list; echo list-begin; cat g4.list; echo list-end; for t in core mcu motion io misc; do ./kc_p3_tests ${t}_ > g4.$t.out 2>&1; echo "group $t rc=$? $(tail -n 1 g4.$t.out)"; done'
G4_SAN_UNIT_RUN='cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p3_tests && cd ../san && echo "asan-init kc_p3_tests $(nm kc_p3_tests | grep -c __asan_init)" && ./kc_p3_tests'

# ---- (a) job helpers ----
# g4_jt <node> <name> "<targets>" "<cmd>": one jogelab-test.sh job (kc_jt) on <node>; its lines go to $LOG/<name>.lines, its status to
# $LOG/<name>.rc. Under DRY it only prints the command.
g4_jt() {
	local node=$1 name=$2 targets=$3 cmd=$4 rc
	if [ "${DRY:-0}" = 1 ]; then
		JOGELAB_NODE=$node kc_jt "$name" "$targets" "$cmd" "$LOG/$name.out"
		return 0
	fi
	JOGELAB_NODE=$node kc_jt "$name" "$targets" "$cmd" "$LOG/$name.out" > "$LOG/$name.lines" 2>&1
	rc=$?
	echo "$rc" > "$LOG/$name.rc"
}

# g4_nj <name> <kc_noble.sh arguments after --name>: one noble job; all its output goes to $LOG/<name>.lines, its status to $LOG/<name>.rc.
# Under DRY it only prints the command.
g4_nj() {
	local name=$1 rc
	shift
	if [ "${DRY:-0}" = 1 ]; then
		kc_noble --name "$name" "$@"
		return 0
	fi
	bash host/tools/kc_ref/kc_noble.sh --name "$name" "$@" > "$LOG/$name.lines" 2>&1
	rc=$?
	echo "$rc" > "$LOG/$name.rc"
}

# g4_bg <g4_jt arguments>: g4_jt in the background (under DRY in the foreground, which only prints); the caller waits
g4_bg() {
	if [ "${DRY:-0}" = 1 ]; then g4_jt "$@"; return 0; fi
	g4_jt "$@" &
}

# g4_nbg <g4_nj arguments>: g4_nj in the background (under DRY in the foreground, which only prints); the caller waits
g4_nbg() {
	if [ "${DRY:-0}" = 1 ]; then g4_nj "$@"; return 0; fi
	g4_nj "$@" &
}

# g4_ran <stage> <name>: 0 when the job <name> finished with status 0. Otherwise it prints up to three [FAIL lines of the job and
# "g4 <stage> [FAIL: job <name> exit <rc>]" and returns 1; the caller then does not judge the job's lines.
g4_ran() {
	local rc
	rc=$(cat "$LOG/$2.rc" 2> /dev/null)
	[ "$rc" = 0 ] && return 0
	grep '\[FAIL' "$LOG/$2.lines" 2> /dev/null | head -n 3
	echo "g4 $1 [FAIL: job $2 exit ${rc:-unknown}]"
	return 1
}

# g4_sec <file> <marker>: the lines between <marker>-begin and <marker>-end
g4_sec() { sed -n "/^$2-begin\$/,/^$2-end\$/p" "$1" 2> /dev/null | sed '1d;$d'; }

# ---- (b) the branch table of contract 8.3 ----
g4_branch_name() { git symbolic-ref --short HEAD 2> /dev/null || echo "(detached)"; }

# g4_branch_stages <branch>: "<stage numbers> <group of stage 3>"; returns 1 (printing nothing) for a name that is not a track branch
g4_branch_stages() {
	case $1 in
		s3-base) echo "10,11 -" ;;
		s3-core) echo "1,2,3,4,9,10,11 core" ;;
		s3-mcu) echo "1,2,3,4,9,10,11 mcu" ;;
		s3-motion) echo "1,2,3,4,9,10,11 motion" ;;
		s3-io) echo "1,2,3,4,9,10,11 io" ;;
		s3-misc) echo "1,2,3,4,9,10,11 misc" ;;
		s3-gate) echo "1,2,3,4,9,10,11 core" ;;
		*) return 1 ;;
	esac
}

# g4_branch_needs <branch>: the tracks whose code the partial stages of the branch need
g4_branch_needs() {
	case $1 in
		s3-core) echo "mcu motion io misc" ;;
		s3-mcu) echo "motion io misc" ;;
		s3-motion) echo "io misc" ;;
		s3-io) echo "motion misc" ;;
		s3-misc) echo "motion io" ;;
		s3-gate | s3-base) echo "every track" ;;
		*) return 1 ;;
	esac
}

# g4_plan: nothing without --branch. Under --branch it sets G4_BR, G4_FULL and G4_GROUP from the table; for a name that is not a track branch it
# prints the FAIL line and returns 1 (a stage then returns 0, so the dispatcher sees the [FAIL).
g4_plan() {
	local row
	[ "${BRANCH:-0}" = 1 ] || return 0
	G4_BR=$(g4_branch_name)
	if ! row=$(g4_branch_stages "$G4_BR"); then
		echo "g4 branch [FAIL: --branch on $G4_BR: not a track branch of §2.1]"
		return 1
	fi
	G4_FULL=${row%% *}
	G4_GROUP=${row#* }
}

# g4_cross <label>: 0 without --branch; under --branch the partial note "g4 <label> needs <tracks>" and 1 (the stage returns after it). It reads
# the branch name itself, so it needs no earlier g4_plan.
g4_cross() {
	[ "${BRANCH:-0}" = 1 ] || return 0
	kc_partial "g4 $1 needs $(g4_branch_needs "$(g4_branch_name)")"
	return 1
}

# ---- (c) stage 3: unit ----
# g4_check_names <listfile>: one name per line. A name starts with one of the five track tokens and holds none of them anywhere else (the registry
# filter is a substring match, contract 3.9). Prints one FAIL line per bad name (the first inside token in the order of G4_TRACKS), returns 1 then.
g4_check_names() {
	local name t start bad=0
	while IFS= read -r name; do
		[ -n "$name" ] || continue
		start=
		for t in $G4_TRACKS; do
			case $name in "${t}_"*) start=$t; break ;; esac
		done
		if [ -z "$start" ]; then
			echo "g4 unit names [FAIL: test $name: no track token at the start]"
			bad=1
			continue
		fi
		for t in $G4_TRACKS; do
			case ${name#?} in
				*"${t}_"*) echo "g4 unit names [FAIL: test $name: ${t}_ inside the name]"; bad=1; break ;;
			esac
		done
	done < "$1"
	return $bad
}

# g4_group_n <group line>: the number of passed tests of "group <t> rc=<n> <p> passed, ..."; prints nothing for a line without one
g4_group_n() { printf '%s\n' "$1" | sed -n 's/^group [^ ]* rc=[0-9]* \([0-9][0-9]*\) passed,.*$/\1/p' | head -n 1; }

# g4_judge_group <track> <group line> <number of listed names of the track>: the pass line, or the FAIL of contract 8.2 row 3 (returns 1)
g4_judge_group() {
	local t=$1 gl=$2 want=$3 rest rc last p
	case $gl in
		*" rc="*) ;;
		*) echo "g4 unit $t [FAIL: unit $t: no group line]"; return 1 ;;
	esac
	rest=${gl#*rc=}
	rc=${rest%% *}
	last=${rest#"$rc"}
	last=${last# }
	if printf '%s\n' "$last" | grep -Eq '^[1-9][0-9]* passed, 0 failed, 0 skipped$'; then
		if [ "$rc" != 0 ]; then
			echo "g4 unit $t [FAIL: unit $t: exit $rc: $last]"
			return 1
		fi
		p=$(g4_group_n "$gl")
		if [ "$p" != "$want" ]; then
			echo "g4 unit $t [FAIL: unit $t: $p passed but --list names $want]"
			return 1
		fi
		echo "g4 unit $t: $last [ok]"
		return 0
	fi
	echo "g4 unit $t [FAIL: unit $t: $last]"
	return 1
}

stage_G4_unit() {
	local f=$LOG/${GP}g4-unit.lines names=$LOG/${GP}g4-unit.names t grp gl n p sum=0 total fails=0
	g4_plan || return 0
	g4_jt jogewindows "${GP}g4-unit" "kc_p3_tests" "$G4_UNIT_RUN"
	[ "${DRY:-0}" = 1 ] && return 0
	g4_ran unit "${GP}g4-unit" || return 0
	if ! grep -qx 'list-begin' "$f" || ! grep -qx 'list-end' "$f"; then
		echo "g4 unit [FAIL: no test list]"
		return 0
	fi
	g4_sec "$f" list > "$names"
	g4_check_names "$names" || return 0
	total=$(grep -c . "$names")
	if [ "${BRANCH:-0}" = 1 ]; then
		grp=$G4_GROUP
		[ "$grp" = - ] && grp=core   # s3-base: its tests are the base's, named core_
	else
		grp=$G4_TRACKS
	fi
	for t in $grp; do
		gl=$(grep "^group $t rc=" "$f" | tail -n 1)
		n=$(grep -c "^${t}_" "$names")
		if g4_judge_group "$t" "$gl" "$n"; then
			p=$(g4_group_n "$gl")
			sum=$((sum + p))
		else
			fails=1
		fi
	done
	[ "${BRANCH:-0}" = 1 ] && return 0   # one group only: no total on a branch
	[ "$fails" = 0 ] || return 0
	if [ "$sum" -eq "$total" ]; then
		echo "g4 unit total: $total tests in five groups [ok]"
	else
		echo "g4 unit [FAIL: unit total: $sum of $total]"
	fi
	return 0
}

# ---- (d) stage 1: inputs, stage 4: pi, stage 2: build ----
# g4_judge_inputs <lines file of g4_inputs.sh>: the three pass lines, or the first FAIL in the order ids, manifest, references (KC_CORPUS_N is N)
g4_judge_inputs() {
	local f=$1 N=$KC_CORPUS_N n man rc last line u
	n=$(g4_sec "$f" ids | grep -c .)
	if [ "$n" -ne "$N" ]; then
		echo "g4 inputs [FAIL: $n scenario ids, expected $N]"
		return 1
	fi
	man=$(g4_sec "$f" manifest)
	line=$(printf '%s\n' "$man" | grep -E '^(STALE|UNKEYED|MISSING) ' | head -n 1)
	if [ -n "$line" ]; then
		echo "g4 inputs [FAIL: manifest $line]"
		return 1
	fi
	rc=$(printf '%s\n' "$man" | sed -n 's/^manifest rc=\([0-9]*\)$/\1/p' | tail -n 1)
	if [ "${rc:-x}" != 0 ]; then
		echo "g4 inputs [FAIL: manifest exit ${rc:-unknown}]"
		return 1
	fi
	last=$(printf '%s\n' "$man" | sed '/^manifest rc=/d' | tail -n 1)
	if ! u=$(kc_manifest_unchecked "$last"); then   # a key that cannot be checked is not a pass
		if [ -n "$u" ]; then
			echo "g4 inputs [FAIL: manifest $u unchecked]"
		else
			echo "g4 inputs [FAIL: manifest: ${last:-no manifest line}]"
		fi
		return 1
	fi
	if ! grep -qx 'refs-end' "$f"; then
		echo "g4 inputs [FAIL: no references section]"
		return 1
	fi
	line=$(g4_sec "$f" refs | sed -n 's/^missing \([^ ][^ ]*\) \([^ ][^ ]*\)$/\1 lacks \2/p' | head -n 1)
	if [ -n "$line" ]; then
		echo "g4 inputs [FAIL: $line]"
		return 1
	fi
	echo "g4 inputs: $n scenarios [ok]"
	echo "g4 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]"
	echo "g4 inputs: $N references hold settings.jsonl and objects.jsonl [ok]"
	return 0
}

stage_G4_inputs() {
	local out rc
	g4_plan || return 0
	g4_nj "${GP}g4-inputs" --sync host/third_party/klipper_chelper --sync host/third_party/klipper_libm --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g4_inputs.sh"
	[ "${DRY:-0}" = 1 ] && return 0
	g4_ran inputs "${GP}g4-inputs" || return 0
	out=$(g4_judge_inputs "$LOG/${GP}g4-inputs.lines"); rc=$?
	# the order of contract 8.2 row 1: the scenario count, the refs.sha256 count (a text filter on the laptop), then the other two lines
	printf '%s\n' "$out" | sed -n 1p
	[ "$rc" -eq 0 ] || return 0
	kc_corpus_check "g4 inputs:"
	printf '%s\n' "$out" | sed 1d
	return 0
}

# g4_judge_pi <lines file of g4_pi.sh>: "pi <id> rc=<n>" per scenario. One FAIL line per id whose rc is not 0, else the lines with rc 0 must number
# KC_CORPUS_N (a missing line counts as not built).
g4_judge_pi() {
	local f=$1 N=$KC_CORPUS_N bad k
	bad=$(sed -n 's/^pi \([^ ][^ ]*\) rc=\([0-9][0-9]*\)$/\1 \2/p' "$f" | awk '$2 != 0 { print "g4 pi " $1 " [FAIL: kc_ref exit " $2 "]" }')
	if [ -n "$bad" ]; then
		printf '%s\n' "$bad"
		return 1
	fi
	k=$(grep -c '^pi [^ ][^ ]* rc=0$' "$f")
	if [ "$k" -ne "$N" ]; then
		echo "g4 pi [FAIL: $k of $N private homes built]"
		return 1
	fi
	echo "g4 pi: $N private homes built [ok]"
	return 0
}

stage_G4_pi() {
	g4_plan || return 0
	g4_nj "${GP}g4-pi" --cpus 4 --time 20 --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g4_pi.sh"
	[ "${DRY:-0}" = 1 ] && return 0
	g4_ran pi "${GP}g4-pi" || return 0
	g4_judge_pi "$LOG/${GP}g4-pi.lines"
	return 0
}

stage_G4_build() {
	g4_plan || return 0
	g4_bg jogewindows "${GP}g4-build" "kc_p3_tests" "ls kc_p3_tests"
	g4_bg jogelab-vm "${GP}g4-runbuild" "kc_run" "ls kc_run"
	wait
	[ "${DRY:-0}" = 1 ] && return 0
	g4_ran build "${GP}g4-build" && echo "g4 build musl: kc_p3_tests [ok]"
	g4_ran build "${GP}g4-runbuild" && echo "g4 build glibc: kc_run [ok]"
	return 0
}

# ---- (e) stage 9 (unit part) and stage 8 (unit part) ----
# g4_judge_san_unit <lines file of the g4-san job>: the pass line, or the first FAIL in the order __asan_init, sanitizer report, summary (returns 1)
g4_judge_san_unit() {
	local f=$1 line sum
	if ! kc_asan_count_ok "$f" kc_p3_tests; then
		echo "g4 san [FAIL: san no __asan_init in kc_p3_tests]"
		return 1
	fi
	line=$(grep -E 'AddressSanitizer|runtime error:' "$f" | head -n 1)
	if [ -n "$line" ]; then
		echo "g4 san [FAIL: san report: $line]"
		return 1
	fi
	sum=$(grep -E '^[0-9]+ passed, [0-9]+ failed, [0-9]+ skipped$' "$f" | tail -n 1)
	if ! printf '%s\n' "$sum" | grep -Eq '^[1-9][0-9]* passed, 0 failed, 0 skipped$'; then
		echo "g4 san [FAIL: san unit summary '$sum']"
		return 1
	fi
	echo "g4 san unit: $sum [ok]"
	return 0
}

# g4_lab <file> <label> <id>: the last "<label> <id> <value>" line of the file with its fields after the id joined by single spaces (empty when
# there is no such line). Exact field comparison, so an id with a dot is not a pattern.
g4_lab() { awk -v l="$2" -v id="$3" '$1 == l && $2 == id { s = $3; for (i = 4; i <= NF; i++) s = s " " $i; v = s; found = 1 } END { if (found) print v }' "$1"; }

# g4_judge_san_run <lines file of the g4-sanrun job>: the asan-init check first (its FAIL line alone, returns 1); then per id of G4_SAN_IDS one line,
# the first of the four outcomes that applies: the exit status of kc_run (a missing run line is exit unknown), the sanitizer lines of its log (a
# missing san line is a FAIL, not a 0), the comparison with the stage 5 output (-1: there is none; n > 0: n files differ; a missing same line is a
# FAIL), else the pass line. Returns 1 when any line is a FAIL.
g4_judge_san_run() {
	local f=$1 id rc text n bad=0
	if ! kc_asan_count_ok "$f" kc_run; then
		echo "g4 san [FAIL: san no __asan_init in kc_run]"
		return 1
	fi
	for id in $G4_SAN_IDS; do
		rc=$(awk -v id="$id" '$1 == "run" && $2 == id && $3 ~ /^rc=[0-9]+$/ { r = substr($3, 4) } END { print r }' "$f")
		text=$(awk -v id="$id" '$1 == "run" && $2 == id && $3 ~ /^rc=[0-9]+$/ { s = ""; for (i = 4; i <= NF; i++) s = s (i > 4 ? " " : "") $i; t = s } END { print t }' "$f")
		if [ -z "$rc" ]; then
			echo "g4 san [FAIL: san run $id exit unknown: no run line]"
			bad=1
			continue
		fi
		if [ "$rc" != 0 ]; then
			echo "g4 san [FAIL: san run $id exit $rc: $text]"
			bad=1
			continue
		fi
		n=$(g4_lab "$f" san "$id")
		if [ -z "$n" ]; then
			echo "g4 san [FAIL: san run $id has no san line]"
			bad=1
			continue
		fi
		if [ "$n" != 0 ]; then
			echo "g4 san [FAIL: san run $id sanitizer report ($n lines)]"
			bad=1
			continue
		fi
		n=$(g4_lab "$f" same "$id")
		case $n in
			0) echo "g4 san run $id [ok]" ;;
			-1) echo "g4 san [FAIL: san run $id has no stage 5 output to compare]"; bad=1 ;;
			"") echo "g4 san [FAIL: san run $id has no same line]"; bad=1 ;;
			*) echo "g4 san [FAIL: san run $id output differs from stage 5 in $n files]"; bad=1 ;;
		esac
	done
	return $bad
}

stage_G4_sanitizers() {
	g4_plan || return 0
	g4_jt jogewindows "${GP}g4-san" "kc_p3_tests" "$G4_SAN_UNIT_RUN"
	if [ "${DRY:-0}" != 1 ]; then
		g4_ran san "${GP}g4-san" || return 0
		g4_judge_san_unit "$LOG/${GP}g4-san.lines" || return 0
	fi
	g4_cross "san run" || return 0
	g4_paths
	# single-quoted up to the three paths, which the laptop expands; the node expands $HOSTSRC
	g4_jt jogelab-vm "${GP}g4-sanrun" "kc_run" 'cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_run && echo "asan-init kc_run $(nm ../san/kc_run | grep -c __asan_init)" && sh $HOSTSRC/tools/kc_gate/g4_run.sh ../san/kc_run '"$G4_SANOUT $G4_PI $G4_INPUTS $G4_OUT $G4_SAN_IDS"
	[ "${DRY:-0}" = 1 ] && return 0
	g4_ran san "${GP}g4-sanrun" || return 0
	g4_judge_san_run "$LOG/${GP}g4-sanrun.lines"
	return 0
}

# g4_judge_therm_unit <lines file of the unit job>: the last line must be "4 passed, 0 failed, 0 skipped" (contract 7: exactly four tests)
g4_judge_therm_unit() {
	local last
	last=$(awk 'NF { l = $0 } END { print l }' "$1" 2> /dev/null)
	if [ "$last" = "4 passed, 0 failed, 0 skipped" ]; then
		echo "g4 thermistor unit: $last [ok]"
		return 0
	fi
	echo "g4 thermistor [FAIL: thermistor unit: $last]"
	return 1
}

# g4_judge_therm <lines file of g4_therm.sh>: one line per spec of G4_THERM, in the order of the table, from "therm <name> got=<n> ref=<n>" (- for a
# missing file). The pass line (the min and max of the spec) or the FAIL of contract 8.2 row 8: the first applying of no line for the spec, got file
# missing, reference file missing, got count not 1, reference count not 1. Returns 1 when any line is a FAIL. It needs g4_kv (stage 6).
g4_judge_therm() {
	local f=$1 spec name rest min max g r bad=0
	for spec in $G4_THERM; do
		name=${spec%%:*}
		rest=${spec#*:*:*:}   # min:max
		min=${rest%%:*}
		max=${rest#*:}
		g=$(g4_kv "$f" therm "$name" got)
		r=$(g4_kv "$f" therm "$name" ref)
		if [ -z "$g" ] && [ -z "$r" ]; then
			echo "g4 thermistor $name [FAIL: thermistor $name has no result line]"
			bad=1
		elif [ "$g" = - ]; then
			echo "g4 thermistor $name [FAIL: thermistor $name got: no file (run stage 6 first)]"
			bad=1
		elif [ "$r" = - ]; then
			echo "g4 thermistor $name [FAIL: thermistor $name reference: no file]"
			bad=1
		elif [ "$g" != 1 ]; then
			echo "g4 thermistor $name [FAIL: thermistor $name got holds ${g:-?} matching lines]"
			bad=1
		elif [ "$r" != 1 ]; then
			echo "g4 thermistor $name [FAIL: thermistor $name reference holds ${r:-?} matching lines]"
			bad=1
		else
			echo "g4 thermistor $name min_value=$min max_value=$max [ok]"
		fi
	done
	return $bad
}

stage_G4_thermistor() {
	g4_plan || return 0
	if [ "${BRANCH:-0}" != 1 ] || [ "${G4_BR:-}" = s3-io ]; then
		g4_jt jogewindows "${GP}g4-unit" "kc_p3_tests" "./kc_p3_tests io_thermistor_"
		if [ "${DRY:-0}" != 1 ]; then
			g4_ran thermistor "${GP}g4-unit" || return 0
			g4_judge_therm_unit "$LOG/${GP}g4-unit.lines" || return 0
		fi
	fi
	g4_cross thermistor || return 0
	g4_paths
	g4_nj "${GP}g4-therm" --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g4_therm.sh $G4_GOT $G4_THERM"
	[ "${DRY:-0}" = 1 ] && return 0
	g4_ran thermistor "${GP}g4-therm" || return 0
	g4_judge_therm "$LOG/${GP}g4-therm.lines"
	return 0
}

# ---- (f) stage 5: run ----
# g4_paths: the cluster paths of the run stages (the stages call it, so that --only 5 needs no earlier stage): G4_PI the private homes of stage 4,
# G4_OUT the kc_run output of stage 5 (one directory per id, the input of stage 6), G4_GOT the normalised copies that stage 6 makes of them (read by
# stage 8), G4_SANOUT that of the sanitized run of stage 9, G4_INPUTS the
# inputs directory (the default that kc_noble.sh gives the noble stages)
g4_paths() {
	G4_PI=$G4_CL/work/${GP}g4-pi/out/pi
	G4_OUT=$G4_CL/work/${GP}g4-out
	G4_GOT=$G4_CL/work/${GP}g4-compare/out/got
	G4_SANOUT=$G4_CL/work/${GP}g4-sanout
	G4_INPUTS=${KC_INPUTS:-$G4_CL/inputs}
}

# g4_judge_run <lines file of the g4-run job>: "run <id> rc=<n> <last line>" per scenario. The count of the run lines first (a single FAIL line, no
# per-id line); then one line per run line, in file order: the pass line built from the last line of kc_run, or the FAIL of contract 8.2 row 5 with
# the amendments 27 and 49 (exit 1 and startable=false are "not startable"; any other exit, or exit 0 without the done line, is "kc_run exit <n>:
# <first line>", the first line being the text after "kc_run: <id> FAIL:" when the last line has that marker and the whole line otherwise).
# Returns 1 when any line is a FAIL.
g4_judge_run() {
	local f=$1 N=$KC_CORPUS_N k line rest id rc text pfx fld first bad=0
	k=$(grep -Ec '^run [^ ]+ rc=[0-9]+( |$)' "$f")
	if [ "$k" -ne "$N" ]; then
		echo "g4 run [FAIL: $k scenarios ran, expected $N]"
		return 1
	fi
	while IFS= read -r line; do
		rest=${line#run }
		id=${rest%% *}
		rest=${rest#"$id"}
		rest=${rest# }
		rc=${rest%% *}
		rc=${rc#rc=}
		case $rest in *" "*) text=${rest#* } ;; *) text= ;; esac
		pfx="kc_run: $id config phase done: "
		fld=
		case $text in
			"$pfx"*) fld=$(printf '%s\n' "${text#"$pfx"}" | sed -n 's/^objects=\([0-9][0-9]*\) settings=\([0-9][0-9]*\) events=\([0-9][0-9]*\) k=\([0-9][0-9]*\) m=[0-9][0-9]* m2=[0-9][0-9]* startable=\(true\|false\)$/\1 \2 \3 \4 \5/p') ;;
		esac
		if [ "$rc" = 1 ]; then
			echo "g4 run $id [FAIL: not startable]"
			bad=1
		elif [ "$rc" = 0 ] && [ -n "$fld" ]; then
			set -- $fld
			if [ "$5" = true ]; then
				echo "g4 run $id: objects=$1 settings=$2 events=$3 k=$4 startable=true [ok]"
			else
				echo "g4 run $id [FAIL: not startable]"
				bad=1
			fi
		else
			first=$text
			case $text in "kc_run: $id FAIL: "*) first=${text#"kc_run: $id FAIL: "} ;; esac
			echo "g4 run $id [FAIL: kc_run exit $rc: $first]"
			bad=1
		fi
	done < <(grep -E '^run [^ ]+ rc=[0-9]+( |$)' "$f")
	return $bad
}

stage_G4_run() {
	local f=$LOG/${GP}g4-run.lines dir
	g4_plan || return 0
	g4_cross run || return 0
	g4_paths
	g4_jt jogelab-vm "${GP}g4-run" "kc_run" 'sh $HOSTSRC/tools/kc_gate/g4_run.sh ./kc_run '"$G4_OUT $G4_PI $G4_INPUTS - all"
	[ "${DRY:-0}" = 1 ] && return 0
	g4_ran run "${GP}g4-run" || return 0
	dir=$(sed -n 's/^inputs \(.*\)$/\1/p' "$f" | head -n 1)
	if [ -z "$dir" ]; then
		echo "g4 run [FAIL: no inputs line]"
		return 0
	fi
	echo "g4 run: inputs $dir [ok]"
	g4_judge_run "$f"
	return 0
}

# ---- (g) stage 6: compare ----
G4_CANARY_IDS="c00 m01"   # the references whose copies the canary compares and mutates (contract 8.2 row 6)

# g4_cmp_two <id>: 0 for a scenario with two MCUs (c00-c04, w1 and its variants), 1 for one MCU (m01-m40, h01-h10, p01-p12: any two-digit m, h
# or p id), 2 for any other id (contract 8.2 row 6; plan 3 contract 8.5)
g4_cmp_two() {
	case $1 in
		c0[0-4] | w1*) return 0 ;;
		m[0-9][0-9] | h[0-9][0-9] | p[0-9][0-9]) return 1 ;;
		*) return 2 ;;
	esac
}

# g4_judge_canary <lines file of g4_compare.sh>: the canary pass line, or "g4 compare canary [FAIL: <which>]" for the first of self-compare, E
# mutation, settings mutation (in that order, over both ids) whose line is not exactly the wanted one (a missing line included); returns 1 then
g4_judge_canary() {
	local f=$1 kind id want what
	for kind in self emut smut; do
		case $kind in
			self) what="self-compare" ;;
			emut) what="E mutation" ;;
			smut) what="settings mutation" ;;
		esac
		for id in $G4_CANARY_IDS; do
			want="canary $id $kind rc=1 tag=yes"
			[ "$kind" = self ] && want="canary $id self rc=0"
			if ! grep -qxF "$want" "$f" 2> /dev/null; then
				echo "g4 compare canary [FAIL: $what]"
				return 1
			fi
		done
	done
	echo "g4 compare canary: self-compare pass, E mutation rejected, settings mutation rejected [ok]"
	return 0
}

# g4_kv <file> <label> <id> <key>: the value of <key>=<value> on the last "<label> <id> ..." line of the file (empty when there is none)
g4_kv() {
	awk -v l="$2" -v id="$3" -v k="$4" '$1 == l && $2 == id { for (i = 3; i <= NF; i++) if (index($i, k "=") == 1) { v = substr($i, length(k) + 2); found = 1 } } END { if (found) print v }' "$1"
}

# g4_cmp_count <block text> <channel>: the count of the "kc_cmp <channel> ... <n>/<n> [ok]" line (empty when the channel has none: absent on both sides
# or not printed). Fields, never columns: the class column is padded for e, k, m and m2 and absent for cfg and obj.
g4_cmp_count() {
	printf '%s\n' "$1" | awk -v ch="$2" '$1 == "kc_cmp" && $2 == ch && $NF == "[ok]" { for (i = 3; i < NF; i++) if ($i ~ /^[0-9]+\/[0-9]+$/) { split($i, a, "/"); v = a[1] } } END { if (v != "") print v }'
}

# g4_judge_cmp_id <lines file> <id>: the kc_cmp lines of the id's block, then "g4 compare <id> [ok]" or the first FAIL of contract 8.2 row 6 in the
# order exit status of kc_cmp normalise (the "norm <id> rc=<n>" line of g4_compare.sh; a missing line is unknown), exit status of kc_cmp compare,
# failing tag, verdict text, n > 0 per channel, the four counts against meta.json of the kc_run directory, the two line counts against the class C
# counts (returns 1 for a FAIL)
g4_judge_cmp_id() {
	local f=$1 id=$2 block rc tag two=0 verdict want ch a b lines n
	if grep -qxF "cmp-missing $id" "$f"; then
		echo "g4 compare $id [FAIL: no kc_run output for $id]"
		return 1
	fi
	block=$(awk -v id="$id" '$1 == "cmp-begin" && $2 == id { on = 1; next } $1 == "cmp-end" && $2 == id { on = 0 } on' "$f")
	printf '%s\n' "$block" | grep -E '^kc_cmp[ :]'
	rc=$(g4_kv "$f" norm "$id" rc)
	if [ "${rc:-x}" != 0 ]; then
		if [ -n "$rc" ]; then
			echo "g4 compare $id [FAIL: $id normalise exit $rc]"
		else
			echo "g4 compare $id [FAIL: $id normalise exit unknown: no norm line]"
		fi
		return 1
	fi
	rc=$(printf '%s\n' "$block" | sed -n 's/^cmp rc=\([0-9][0-9]*\)$/\1/p' | tail -n 1)
	tag=$(printf '%s\n' "$block" | grep -E '^kc_cmp .*\[FAIL: [^]]*\]$' | head -n 1 | sed 's/.*\[FAIL: \([^]]*\)\]$/\1/')
	if [ "${rc:-x}" != 0 ]; then
		if [ "${rc:-x}" = 1 ] && [ -n "$tag" ]; then
			echo "g4 compare $id [FAIL: $tag]"
		else
			echo "g4 compare $id [FAIL: kc_cmp exit ${rc:-unknown}]"
		fi
		return 1
	fi
	if [ -n "$tag" ]; then
		echo "g4 compare $id [FAIL: $tag]"
		return 1
	fi
	g4_cmp_two "$id" || two=$?
	case $two in
		0) verdict="kc_cmp: PASS channels=m,m2,e,k,cfg,obj classes=C cut=config" ;;
		1) verdict="kc_cmp: PASS channels=m,e,k,cfg,obj classes=C cut=config" ;;
		*)
			echo "g4 compare $id [FAIL: $id is neither a one-MCU (m, h or p ids) nor a two-MCU (c00-c04, w1*) scenario]"
			return 1
			;;
	esac
	n=$(printf '%s\n' "$block" | grep -cxF "$verdict")   # a count read to the end, never grep -q (Changes 79): its early exit can kill printf (141)
	if ! [ "${n:-0}" -gt 0 ]; then
		want=$(printf '%s\n' "$block" | grep -E '^kc_cmp: ' | head -n 1)
		echo "g4 compare $id [FAIL: $id pass line is ${want:-(none)}]"
		return 1
	fi
	for ch in m m2 e k cfg obj; do
		[ "$ch" = m2 ] && [ "$two" = 1 ] && continue   # one MCU: "kc_cmp m2 absent on both"
		a=$(g4_cmp_count "$block" "$ch")
		if [ "${a:-0}" -le 0 ]; then
			echo "g4 compare $id [FAIL: $id $ch n=0]"
			return 1
		fi
	done
	for ch in e k cfg obj; do
		a=$(g4_cmp_count "$block" "$ch")
		b=$(g4_kv "$f" meta "$id" "$ch")
		if [ -z "$b" ]; then
			echo "g4 compare $id [FAIL: $id no kc_run counts in meta.json]"
			return 1
		fi
		if [ "$a" != "$b" ]; then
			echo "g4 compare $id [FAIL: $id $ch count $a, kc_run $b]"
			return 1
		fi
	done
	for ch in m m2; do
		b=$(g4_cmp_count "$block" "$ch")
		[ -n "$b" ] || continue
		a=$(g4_kv "$f" lines "$id" "$ch")
		case $a in "" | -) a=0 ;; esac
		if [ "$a" != "$b" ]; then
			echo "g4 compare $id [FAIL: $id $ch.jsonl has $a lines, class C has $b]"
			return 1
		fi
	done
	echo "g4 compare $id [ok]"
	return 0
}

# g4_judge_compare <lines file of g4_compare.sh>: the canary first (a failing canary is the only line: the compares below it would prove nothing);
# then the block of every scenario of the file in file order, and the last line "g4 compare: <N> of <N> scenarios equal [ok]" or
# "g4 compare [FAIL: <k> of <N> scenarios equal]" (KC_CORPUS_N is N; a scenario that is missing from the file is not equal). Returns 1 on any FAIL.
g4_judge_compare() {
	local f=$1 N=$KC_CORPUS_N id k=0 bad=0
	g4_judge_canary "$f" || return 1
	for id in $(awk '$1 == "cmp-begin" || $1 == "cmp-missing" { print $2 }' "$f"); do
		if g4_judge_cmp_id "$f" "$id"; then k=$((k + 1)); else bad=1; fi
	done
	if [ "$bad" = 0 ] && [ "$k" -eq "$N" ]; then
		echo "g4 compare: $N of $N scenarios equal [ok]"
		return 0
	fi
	echo "g4 compare [FAIL: $k of $N scenarios equal]"
	return 1
}

stage_G4_compare() {
	g4_plan || return 0
	g4_cross compare || return 0
	g4_paths
	g4_nj "${GP}g4-compare" --cpus 4 --time 20 --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g4_compare.sh $G4_OUT"
	[ "${DRY:-0}" = 1 ] && return 0
	g4_ran compare "${GP}g4-compare" || return 0
	g4_judge_compare "$LOG/${GP}g4-compare.lines"
	return 0
}

# ---- (h) stage 7: labels ----
# g4_judge_labels <reference file> <table file>: the "label <text>" lines of each file, sorted bytewise and made unique; the reference minus the table
# (comm -13) is what the table lacks. Prints the pass line, or the FAIL of contract 8.2 row 7 (no reference labels at all; or the count of the missing
# ones and the first five, each as its "label <text>" line, joined by "; "), and returns 1 for a FAIL. The files may hold any other lines. Between
# the two FAILs the "labels: <n> distinct" summary line of kc_cmp labels in the reference file must be there and equal the number of distinct label
# lines read ("labels summary line missing, <n> label lines read" or "labels summary says <s> distinct, <n> label lines read").
g4_judge_labels() {
	local n s miss k first
	n=$(grep '^label ' "$1" 2> /dev/null | LC_ALL=C sort -u | grep -c .)
	if [ "$n" -eq 0 ]; then
		echo "g4 labels [FAIL: no reference labels]"
		return 1
	fi
	s=$(awk '$1 == "labels:" && $2 ~ /^[0-9]+$/ && $3 == "distinct" && NF == 3 { v = $2 } END { print v }' "$1")
	if [ -z "$s" ]; then
		echo "g4 labels [FAIL: labels summary line missing, $n label lines read]"
		return 1
	fi
	if [ "$s" != "$n" ]; then
		echo "g4 labels [FAIL: labels summary says $s distinct, $n label lines read]"
		return 1
	fi
	miss=$(LC_ALL=C comm -13 <(grep '^label ' "$2" 2> /dev/null | LC_ALL=C sort -u) <(grep '^label ' "$1" | LC_ALL=C sort -u))
	if [ -n "$miss" ]; then
		k=$(printf '%s\n' "$miss" | grep -c .)
		first=$(printf '%s\n' "$miss" | head -n 5 | awk 'NR > 1 { printf "; " } { printf "%s", $0 } END { print "" }')
		echo "g4 labels [FAIL: $k reference labels not in the table: $first]"
		return 1
	fi
	echo "g4 labels: $n reference labels, all in the table [ok]"
	return 0
}

stage_G4_labels() {
	local bad=0
	g4_plan || return 0
	g4_cross labels || return 0
	# the glob is expanded by the sandbox's sh; the incremental build of stage 2 (same job name) runs --list-labels on the other node meanwhile
	g4_nbg "${GP}g4-labels" -- "python host/tools/kc_cmp/kc_cmp.py labels --cut config --ref host/test/kc/ref/*"
	g4_bg jogelab-vm "${GP}g4-runbuild" "kc_run" "./kc_run --list-labels"
	wait
	[ "${DRY:-0}" = 1 ] && return 0
	g4_ran labels "${GP}g4-labels" || bad=1
	g4_ran labels "${GP}g4-runbuild" || bad=1
	[ "$bad" = 0 ] || return 0
	g4_judge_labels "$LOG/${GP}g4-labels.lines" "$LOG/${GP}g4-runbuild.lines"
	return 0
}
