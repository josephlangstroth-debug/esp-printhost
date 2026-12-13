# SPDX-License-Identifier: GPL-3.0-only
# The shared library of gates G5, G6 and G7 (plan 3 contract docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md sections 8.1-8.4,
# Changes 57, 59, 62, 80): the job helpers, the branch table of 2.1, the hand-off rule and the KC_IDS knob of 8.4. Sourced by g5.sh, g6.sh and
# g7.sh (after lib.sh), never run. One parametrised library: gx_set <5|6|7> selects the gate, and the table function g<n>_tab of the gate script
# sets the gate's variables:
#   GX_IDS       the scenario ids of the run and compare stages            GX_SOBJ     the default --s-objects list
#   GX_OVR       "<id>:<object>" words, the object an id adds to GX_SOBJ   GX_GROUPS   the unit groups of stage 3 (tokens of contract 3.7)
#   GX_CANARY    "<id>:<listed object>:<unlisted object>" of the canary     GX_SAN_IDS  the scenarios of the sanitized kc_run
#   GX_FUZZ      the fuzz family (moves, surf or -)                         GX_NEED     the hand-off the run stages need on a branch
#   GX_TCLASS    1 when the compare checks the T<n> class lines (G6)        GX_HOMES    the extra private homes of stage pi (G5: the fuzz home)
#
# Every job writes its lines to $LOG/<name>.lines and its exit status to $LOG/<name>.rc (gx_jt, gx_nj; the pattern of g4.sh). A stage that runs a
# job calls gx_ran for it first: a job that printed every expected line and was then killed never passes. The judges are pure functions of a lines
# file and print table lines only; they never call a job, so test_gate.sh feeds them canned text.
#
# DRY rule of the gate track (Changes 80): run_stage of kc_gate.sh returns a stage function's status under --dry-run too, and all --dry-run stops at
# the first stage that returns non-zero. So EVERY stage function of g5.sh, g6.sh and g7.sh returns 0 under DRY=1 after printing the commands it
# would run: a stage that is still a stub keeps its first line [ "${DRY:-0}" = 1 ] && return 0, and a stage that replaces a stub never calls
# kc_partial or a judge under DRY (gx_need prints an [info] line there instead of a partial note, and gx_ids records none).

GX_CL=/shared/home/hpc/ratos-esp/kc
GX_PROGRAMS=1000   # the fuzz program count of contract 5.6
GX_DETN=20         # the determinism sample of contract 5.6: the first 20 kept indexes, referenced twice
GX_TOKENS="p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom p4msh"   # the twelve test-name tokens of contract 3.7 (without "_")

# gx_set <n>: GX_N, GX_TAG (g<n>), then the table of the gate (g<n>_tab of g<n>.sh)
gx_set() {
	GX_N=$1
	GX_TAG=g$1
	"g$1_tab"
}

# gx_paths: the cluster paths of the stages (each stage calls it, so that --only <n> needs no earlier stage): GX_PI the private homes of stage pi,
# GX_OUT the kc_run output of stage run, GX_GOT the normalised copies of stage compare, GX_SANOUT the sanitized run, GX_CKOUT the checkpoint run
# (G5 stage ckpt), GX_FZOUT the fuzz runs, GX_INPUTS the inputs directory (the default that kc_noble.sh gives the noble stages)
gx_paths() {
	GX_PI=$GX_CL/work/${GP}${GX_TAG}-pi/out/pi
	GX_OUT=$GX_CL/work/${GP}${GX_TAG}-out
	GX_GOT=$GX_CL/work/${GP}${GX_TAG}-compare/out/got
	GX_SANOUT=$GX_CL/work/${GP}${GX_TAG}-sanout
	GX_CKOUT=$GX_CL/work/${GP}${GX_TAG}-ckout
	GX_FZOUT=$GX_CL/work/${GP}${GX_TAG}-fzout
	GX_INPUTS=${KC_INPUTS:-$GX_CL/inputs}
}

# ---- (a) job helpers (g4.sh's, with the gate tag) ----
# gx_jt <node> <name> "<targets>" "<cmd>": one jogelab-test.sh job (kc_jt) on <node>; its lines go to $LOG/<name>.lines, its status to
# $LOG/<name>.rc. Under DRY it only prints the command.
gx_jt() {
	local node=$1 name=$2 targets=$3 cmd=$4 rc
	if [ "${DRY:-0}" = 1 ]; then
		JOGELAB_NODE=$node kc_jt "$name" "$targets" "$cmd" "$LOG/$name.out"
		return 0
	fi
	JOGELAB_NODE=$node kc_jt "$name" "$targets" "$cmd" "$LOG/$name.out" > "$LOG/$name.lines" 2>&1
	rc=$?
	echo "$rc" > "$LOG/$name.rc"
}

# gx_nj <name> <kc_noble.sh arguments after --name>: one noble job; all its output goes to $LOG/<name>.lines, its status to $LOG/<name>.rc.
# Under DRY it only prints the command.
gx_nj() {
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

# gx_bg <gx_jt arguments>: gx_jt in the background (under DRY in the foreground, which only prints); the caller waits
gx_bg() {
	if [ "${DRY:-0}" = 1 ]; then gx_jt "$@"; return 0; fi
	gx_jt "$@" &
}

# gx_nbg <gx_nj arguments>: gx_nj in the background (under DRY in the foreground, which only prints); the caller waits
gx_nbg() {
	if [ "${DRY:-0}" = 1 ]; then gx_nj "$@"; return 0; fi
	gx_nj "$@" &
}

# gx_ran <stage> <name>: 0 when the job <name> finished with status 0. Otherwise it prints up to three [FAIL lines of the job and
# "<tag> <stage> [FAIL: job <name> exit <rc>]" and returns 1; the caller then does not judge the job's lines.
gx_ran() {
	local rc
	rc=$(cat "$LOG/$2.rc" 2> /dev/null)
	[ "$rc" = 0 ] && return 0
	grep '\[FAIL' "$LOG/$2.lines" 2> /dev/null | head -n 3
	echo "${GX_TAG} $1 [FAIL: job $2 exit ${rc:-unknown}]"
	return 1
}

# gx_sec <file> <marker>: the lines between <marker>-begin and <marker>-end
gx_sec() { sed -n "/^$2-begin\$/,/^$2-end\$/p" "$1" 2> /dev/null | sed '1d;$d'; }

# gx_kv <file> <label> <id> <key>: the value of <key>=<value> on the last "<label> <id> ..." line of the file (empty when there is none)
gx_kv() {
	awk -v l="$2" -v id="$3" -v k="$4" '$1 == l && $2 == id { for (i = 3; i <= NF; i++) if (index($i, k "=") == 1) { v = substr($i, length(k) + 2); found = 1 } } END { if (found) print v }' "$1"
}

# gx_lab <file> <label> <id>: the last "<label> <id> <value>" line of the file with its fields after the id joined by single spaces (empty when
# there is no such line). Exact field comparison, so an id with a dot is not a pattern.
gx_lab() { awk -v l="$2" -v id="$3" '$1 == l && $2 == id { s = $3; for (i = 4; i <= NF; i++) s = s " " $i; v = s; found = 1 } END { if (found) print v }' "$1"; }

# ---- (b) the branch table of contract 2.1 and 8.4 ----
gx_branch_name() { git symbolic-ref --short HEAD 2> /dev/null || echo "(detached)"; }

# gx_branch_group <branch>: the unit tokens that stage unit judges in full on the branch: p4t0 plus the track's own token (s4-base, s4-num and
# s4-gate have none of their own); returns 1 and prints nothing for a name that is not one of the fourteen track branches of 2.1
gx_branch_group() {
	case $1 in
		s4-base | s4-num | s4-gate) echo "p4t0" ;;
		s4-run | s4-wrt | s4-mva | s4-mvk | s4-mve | s4-gcm | s4-mod | s4-mcu | s4-sta | s4-hom | s4-msh) echo "p4t0 p4${1#s4-}" ;;
		*) return 1 ;;
	esac
}

# gx_plan: nothing without --branch. Under --branch it sets GX_BR (the branch name) and GX_OWN (its gx_branch_group tokens); for a name that is not
# a track branch it prints the FAIL line of 8.4 and returns 1 (a stage then returns 0, so the dispatcher sees the [FAIL).
gx_plan() {
	[ "${BRANCH:-0}" = 1 ] || return 0
	GX_BR=$(gx_branch_name)
	if ! GX_OWN=$(gx_branch_group "$GX_BR"); then
		echo "${GX_TAG} branch [FAIL: --branch on $GX_BR: not a track branch of 2.1]"
		return 1
	fi
}

# gx_need <HO-x> <label>: 0 off a branch or when the hand-off is in the history of HEAD (kc_hand_off_present). On a branch without it: under DRY an
# [info] line "<tag> <label> would be partial: needs <HO-x>" and 0 (no partial note, so that a dry run prints the commands the stage would run with
# the hand-off present); otherwise the partial note "<tag> <label> needs <HO-x>" and 1 (the stage returns after it).
gx_need() {
	[ "${BRANCH:-0}" = 1 ] || return 0
	kc_hand_off_present "$1" && return 0
	if [ "${DRY:-0}" = 1 ]; then
		echo "${GX_TAG} $2 would be partial: needs $1 [info]"
		return 0
	fi
	kc_partial "${GX_TAG} $2 needs $1"
	return 1
}

# gx_ids <label>: sets GX_RUN_IDS, the ids that the stage <label> runs. GX_IDS unless KC_IDS (a comma list, 8.4) is set: off a branch it is ignored
# (an [info] line); on a branch every id must be one of GX_IDS (else one FAIL line per foreign id, and 1), GX_RUN_IDS becomes those ids in the order
# of GX_IDS, and the restriction line and its partial note follow (no note under DRY: the DRY rule above).
gx_ids() {
	local want id bad=0 run=""
	GX_RUN_IDS=$GX_IDS
	[ -n "${KC_IDS:-}" ] || return 0
	if [ "${BRANCH:-0}" != 1 ]; then
		echo "${GX_TAG} $1: KC_IDS=$KC_IDS ignored (not a branch run) [info]"
		return 0
	fi
	want=$(printf '%s\n' "$KC_IDS" | tr ',' ' ')
	for id in $want; do
		case " $GX_IDS " in
			*" $id "*) ;;
			*) echo "${GX_TAG} $1 [FAIL: KC_IDS names $id, not a scenario of this gate]"; bad=1 ;;
		esac
	done
	[ "$bad" = 0 ] || return 1
	for id in $GX_IDS; do
		case " $want " in *" $id "*) run="$run${run:+ }$id" ;; esac
	done
	GX_RUN_IDS=$run
	echo "${GX_TAG} $1: ids restricted to $KC_IDS (branch run, not a verdict) [ok]"
	[ "${DRY:-0}" = 1 ] && return 0
	kc_partial "${GX_TAG} $1: ids restricted to $KC_IDS"
}

# gx_sobj <id>: the --s-objects list of the id: GX_SOBJ, plus ",<object>" when GX_OVR holds "<id>:<object>"
gx_sobj() {
	local w
	for w in $GX_OVR; do
		if [ "${w%%:*}" = "$1" ]; then
			echo "$GX_SOBJ,${w#*:}"
			return 0
		fi
	done
	echo "$GX_SOBJ"
}

# ---- (c) stage 3: unit (contract 8.2 row 3, 3.7, 8.4; Changes 58) ----
# gx_check_names <listfile>: one name per line. A name starts with exactly one "<token>_" of GX_TOKENS and holds none of them anywhere else (the
# registry filter is a substring match, contract 3.7; the inside check reads the name minus its first character). One FAIL line per bad name (the
# first inside token in the order of GX_TOKENS); returns 1 then.
gx_check_names() {
	local name t start bad=0
	while IFS= read -r name; do
		[ -n "$name" ] || continue
		start=
		for t in $GX_TOKENS; do
			case $name in "${t}_"*) start=$t; break ;; esac
		done
		if [ -z "$start" ]; then
			echo "${GX_TAG} unit names [FAIL: test $name: no track token at the start]"
			bad=1
			continue
		fi
		for t in $GX_TOKENS; do
			case ${name#?} in
				*"${t}_"*) echo "${GX_TAG} unit names [FAIL: test $name: ${t}_ inside the name]"; bad=1; break ;;
			esac
		done
	done < "$1"
	return $bad
}

# gx_group_n <group line>: the number of passed tests of "group <t> rc=<n> <p> passed, ..."; prints nothing for a line without one
gx_group_n() { printf '%s\n' "$1" | sed -n 's/^group [^ ]* rc=[0-9]* \([0-9][0-9]*\) passed,.*$/\1/p' | head -n 1; }

# gx_judge_group <token> <group line> <number of listed names of the token>: the pass line, or the FAIL of contract 8.2 row 3 (returns 1). A group
# passes only with exit 0 and the last line "<n> passed, 0 failed, 0 skipped", n > 0 and equal to the listed names (exit 77 is a failure).
gx_judge_group() {
	local t=$1 gl=$2 want=$3 rest rc last p n
	case $gl in
		*" rc="*) ;;
		*) echo "${GX_TAG} unit $t [FAIL: unit $t: no group line]"; return 1 ;;
	esac
	rest=${gl#*rc=}
	rc=${rest%% *}
	last=${rest#"$rc"}
	last=${last# }
	n=$(printf '%s\n' "$last" | grep -cE '^[1-9][0-9]* passed, 0 failed, 0 skipped$')   # a count read to the end, never grep -q (Changes 79)
	if [ "${n:-0}" -gt 0 ]; then
		if [ "$rc" != 0 ]; then
			echo "${GX_TAG} unit $t [FAIL: unit $t: exit $rc: $last]"
			return 1
		fi
		p=$(gx_group_n "$gl")
		if [ "$p" != "$want" ]; then
			echo "${GX_TAG} unit $t [FAIL: unit $t: $p passed but --list names $want]"
			return 1
		fi
		echo "${GX_TAG} unit $t: $last [ok]"
		return 0
	fi
	echo "${GX_TAG} unit $t [FAIL: unit $t: $last]"
	return 1
}

# gx_judge_unit <lines file> "<tokens judged>" <full 0|1>: the list between list-begin and list-end (distinct names, sort -u) is name-checked first
# (every name, against all twelve tokens; a bad name stops the judge), then one gx_judge_group per judged token. With <full> 1 (the merged tree) the
# total line follows when every group passed: T counts only the listed names that start with a token of GX_GROUPS (Changes 58: the executable also
# holds the tests of the later gates, which are name-checked and not counted here). Returns 1 after any FAIL line.
gx_judge_unit() {
	local f=$1 toks=$2 full=$3 names t gl n p sum=0 total=0 k=0 fails=0
	if ! grep -qx 'list-begin' "$f" 2> /dev/null || ! grep -qx 'list-end' "$f" 2> /dev/null; then
		echo "${GX_TAG} unit [FAIL: no test list]"
		return 1
	fi
	names=$(gx_sec "$f" list | sed '/^$/d' | LC_ALL=C sort -u)
	printf '%s\n' "$names" | gx_check_names /dev/stdin || return 1
	for t in $GX_GROUPS; do
		n=$(printf '%s\n' "$names" | grep -c "^${t}_")
		total=$((total + n))
	done
	for t in $toks; do
		k=$((k + 1))
		gl=$(grep "^group $t rc=" "$f" | tail -n 1)
		n=$(printf '%s\n' "$names" | grep -c "^${t}_")
		if gx_judge_group "$t" "$gl" "$n"; then
			p=$(gx_group_n "$gl")
			sum=$((sum + p))
		else
			fails=1
		fi
	done
	[ "$fails" = 0 ] || return 1
	[ "$full" = 1 ] || return 0   # a branch judges its own groups only: no total
	if [ "$sum" -eq "$total" ]; then
		echo "${GX_TAG} unit total: $total tests in $k groups [ok]"
		return 0
	fi
	echo "${GX_TAG} unit [FAIL: unit total: $sum of $total]"
	return 1
}

# gx_unit_partial: nothing (and 0) unless BRANCH is 1. On a branch the partial note "<tag> unit needs <tokens>" for the tokens of GX_GROUPS that are
# not in the branch's gx_branch_group (8.4: other groups are partial on a branch whatever the history holds); nothing when there are none.
gx_unit_partial() {
	local own t miss=""
	[ "${BRANCH:-0}" = 1 ] || return 0
	own=$(gx_branch_group "$(gx_branch_name)") || return 0
	for t in $GX_GROUPS; do
		case " $own " in *" $t "*) ;; *) miss="$miss${miss:+ }$t" ;; esac
	done
	[ -n "$miss" ] || return 0
	kc_partial "${GX_TAG} unit needs $miss"
}

# gx_unit: the body of stage 3 of G5, G6 and G7. One job ${GP}<tag>-unit on jogewindows (target kc_p4_tests): the --list between list-begin and
# list-end, then one "group <t> rc=<exit> <last line>" per token. Off a branch the tokens are every token of GX_GROUPS and the total is judged; on a
# branch only the tokens of GX_GROUPS that are also in gx_branch_group run, in the order of GX_GROUPS (8.2 row 3: per token of the gate's group
# list; a token of a later gate is never judged here; every listed name is still checked) and gx_unit_partial follows. Under DRY it only prints the
# command.
gx_unit() {
	local name=${GP}${GX_TAG}-unit toks full run t
	gx_plan || return 0
	if [ "${BRANCH:-0}" = 1 ]; then
		toks=""
		for t in $GX_GROUPS; do
			case " $GX_OWN " in *" $t "*) toks="$toks${toks:+ }$t" ;; esac
		done
		full=0
	else
		toks=$GX_GROUPS
		full=1
	fi
	run="./kc_p4_tests --list > $GX_TAG.list; echo list-begin; cat $GX_TAG.list; echo list-end; for t in $toks; do ./kc_p4_tests \${t}_ > $GX_TAG.\$t.out 2>&1; echo \"group \$t rc=\$? \$(tail -n 1 $GX_TAG.\$t.out)\"; done"
	gx_jt jogewindows "$name" "kc_p4_tests" "$run"
	[ "${DRY:-0}" = 1 ] && return 0
	gx_ran unit "$name" || return 0
	gx_judge_unit "$LOG/$name.lines" "$toks" "$full" || return 0
	gx_unit_partial
	return 0
}

# ---- (d) stage 1 inputs, stage 2 build, stage 4 pi (contract 8.2 rows 1, 2, 4; 8.3; 5.6; Changes 11) ----
# gx_judge_inputs <lines file of g5_inputs.sh> <family|->: the pass lines, or the first FAIL in the order scenario count (distinct ids against
# KC_CORPUS_N), manifest, references, fuzz generator check, dropped seeds. The family-less form (G6) has no fuzz lines. The check line must be
# "check rc=0 kc_fuzz_<family>: ok (<GX_PROGRAMS> seeds)"; the dropped seeds are one call of kc_fuzz_dropped_check (lib.sh, Changes 11) with the
# n and sha of the last "dropped" line, its own line discarded (it is no table line): the judge never re-implements the pin test. The line
# "refs.sha256 holds <N> scenario keys" is not the judge's: the stage prints it second (kc_corpus_check on the laptop).
gx_judge_inputs() {
	local f=$1 fam=$2 N=$KC_CORPUS_N n man rc last line u fz chk crc dn ds
	n=$(gx_sec "$f" ids | sed '/^$/d' | LC_ALL=C sort -u | grep -c .)
	if [ "$n" -ne "$N" ]; then
		echo "${GX_TAG} inputs [FAIL: $n scenario ids, expected $N]"
		return 1
	fi
	man=$(gx_sec "$f" manifest)
	line=$(printf '%s\n' "$man" | awk '/^(STALE|UNKEYED|MISSING) / { print; exit }')
	if [ -n "$line" ]; then
		echo "${GX_TAG} inputs [FAIL: manifest $line]"
		return 1
	fi
	rc=$(printf '%s\n' "$man" | sed -n 's/^manifest rc=\([0-9]*\)$/\1/p' | tail -n 1)
	if [ "${rc:-x}" != 0 ]; then
		echo "${GX_TAG} inputs [FAIL: manifest exit ${rc:-unknown}]"
		return 1
	fi
	last=$(printf '%s\n' "$man" | sed '/^manifest rc=/d' | tail -n 1)
	if ! u=$(kc_manifest_unchecked "$last"); then   # a key that cannot be checked is not a pass
		if [ -n "$u" ]; then
			echo "${GX_TAG} inputs [FAIL: manifest $u unchecked]"
		else
			echo "${GX_TAG} inputs [FAIL: manifest: ${last:-no manifest line}]"
		fi
		return 1
	fi
	if ! grep -qx 'refs-end' "$f"; then
		echo "${GX_TAG} inputs [FAIL: no references section]"
		return 1
	fi
	line=$(gx_sec "$f" refs | sed -n 's/^missing \([^ ][^ ]*\) \([^ ][^ ]*\)$/\1 lacks \2/p' | head -n 1)
	if [ -n "$line" ]; then
		echo "${GX_TAG} inputs [FAIL: $line]"
		return 1
	fi
	if [ "$fam" != - ]; then
		fz=$(gx_sec "$f" fuzz)
		chk=$(printf '%s\n' "$fz" | awk '$1 == "check" { l = $0 } END { print l }')
		crc=$(printf '%s\n' "$chk" | sed -n 's/^check rc=\([0-9]*\).*$/\1/p')
		last=$(printf '%s\n' "$chk" | sed -n 's/^check rc=[0-9]* *//p')
		if [ -z "$chk" ]; then
			echo "${GX_TAG} inputs [FAIL: fuzz generator check: no check line]"
			return 1
		fi
		if [ "${crc:-x}" != 0 ] || [ "$last" != "kc_fuzz_$fam: ok ($GX_PROGRAMS seeds)" ]; then
			echo "${GX_TAG} inputs [FAIL: fuzz generator check: ${last:-exit ${crc:-unknown}}]"
			return 1
		fi
		dn=$(printf '%s\n' "$fz" | awk '$1 == "dropped" { v = ""; for (i = 2; i <= NF; i++) if (index($i, "n=") == 1) v = substr($i, 3) } END { print v }')
		ds=$(printf '%s\n' "$fz" | awk '$1 == "dropped" { v = ""; for (i = 2; i <= NF; i++) if (index($i, "sha=") == 1) v = substr($i, 5) } END { print v }')
		if ! kc_fuzz_dropped_check "$fam" "$dn" "$ds" > /dev/null; then
			echo "${GX_TAG} inputs [FAIL: dropped seeds changed after Task 0]"
			return 1
		fi
	fi
	echo "${GX_TAG} inputs: $n scenarios [ok]"
	echo "${GX_TAG} inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]"
	echo "${GX_TAG} inputs: $N references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]"
	[ "$fam" != - ] || return 0
	echo "${GX_TAG} inputs: fuzz $fam: $GX_PROGRAMS seeds, generator deterministic [ok]"
	echo "${GX_TAG} inputs: fuzz $fam: $dn dropped seeds match the pin [ok]"
	return 0
}

# gx_inputs: the body of stage 1. Noble job ${GP}<tag>-inputs (g5_inputs.sh with the gate's family GX_FUZZ), then the judge; the order of contract
# 8.2 row 1: the scenario count, the refs.sha256 count (kc_corpus_check, a text filter on the laptop), then the judge's other lines. Under DRY it only
# prints the command.
gx_inputs() {
	local name=${GP}${GX_TAG}-inputs out rc
	gx_plan || return 0
	gx_nj "$name" --sync host/third_party/klipper_chelper --sync host/third_party/klipper_libm --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g5_inputs.sh $GX_FUZZ"
	[ "${DRY:-0}" = 1 ] && return 0
	gx_ran inputs "$name" || return 0
	out=$(gx_judge_inputs "$LOG/$name.lines" "$GX_FUZZ"); rc=$?
	printf '%s\n' "$out" | sed -n 1p
	[ "$rc" -eq 0 ] || return 0
	kc_corpus_check "${GX_TAG} inputs:"
	printf '%s\n' "$out" | sed 1d
	return 0
}

# gx_build: the body of stage 2: ${GP}<tag>-build (kc_p4_tests, musl, jogewindows) and ${GP}<tag>-runbuild (kc_run, glibc, jogelab-vm) side by side
gx_build() {
	gx_plan || return 0
	gx_bg jogewindows "${GP}${GX_TAG}-build" "kc_p4_tests" "ls kc_p4_tests"
	gx_bg jogelab-vm "${GP}${GX_TAG}-runbuild" "kc_run" "ls kc_run"
	wait
	[ "${DRY:-0}" = 1 ] && return 0
	gx_ran build "${GP}${GX_TAG}-build" && echo "${GX_TAG} build musl: kc_p4_tests [ok]"
	gx_ran build "${GP}${GX_TAG}-runbuild" && echo "${GX_TAG} build glibc: kc_run [ok]"
	return 0
}

# gx_judge_pi <lines file of g5_pi.sh> <expected homes>: "pi <id> rc=<n>" per home. One FAIL line per distinct failing (id, rc), else the DISTINCT
# ids with an rc=0 line must number <expected homes> (a missing line counts as not built, a repeated line never counts twice).
gx_judge_pi() {
	local f=$1 want=$2 bad k
	bad=$(sed -n 's/^pi \([^ ][^ ]*\) rc=\([0-9][0-9]*\)$/\1 \2/p' "$f" 2> /dev/null | awk -v t="$GX_TAG" '$2 != 0 && !seen[$0]++ { print t " pi " $1 " [FAIL: kc_ref exit " $2 "]" }')
	if [ -n "$bad" ]; then
		printf '%s\n' "$bad"
		return 1
	fi
	k=$(sed -n 's/^pi \([^ ][^ ]*\) rc=0$/\1/p' "$f" 2> /dev/null | LC_ALL=C sort -u | grep -c .)
	if [ "$k" -ne "$want" ]; then
		echo "${GX_TAG} pi [FAIL: $k of $want private homes built]"
		return 1
	fi
	echo "${GX_TAG} pi: $want private homes built [ok]"
	return 0
}

# gx_pi: the body of stage 4. Noble job ${GP}<tag>-pi (--cpus 4 --time 20): g5_pi.sh <family> <GX_IDS>, the family GX_FUZZ when GX_HOMES is not 0
# (G5: the home "fuzz" of the moves family) and "-" otherwise; the pass line counts the ids plus GX_HOMES. Under DRY it only prints the command.
gx_pi() {
	local name=${GP}${GX_TAG}-pi fam=- id want=$GX_HOMES
	gx_plan || return 0
	[ "$GX_HOMES" = 0 ] || fam=$GX_FUZZ
	for id in $GX_IDS; do want=$((want + 1)); done
	gx_nj "$name" --cpus 4 --time 20 --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g5_pi.sh $fam $GX_IDS"
	[ "${DRY:-0}" = 1 ] && return 0
	gx_ran pi "$name" || return 0
	gx_judge_pi "$LOG/$name.lines" "$want"
	return 0
}

# ---- (e) the compare block of g5_cmp.sh, its judge, and stage 5 ckpt (contract 8.2 rows 5, 7, 8; 8.1, 5.3, 4.6; D29; Changes 59) ----
# gx_block <lines file> <id>: the lines between "cmp-begin <id>" and "cmp-end <id>" (exact field comparison, so an id is never a pattern)
gx_block() { awk -v id="$2" '$1 == "cmp-end" && $2 == id { on = 0 } on { print } $1 == "cmp-begin" && $2 == id { on = 1 }' "$1" 2> /dev/null; }

# gx_cmp_fail <block text>: the tag of the first failing kc_cmp line of the block ("kc_cmp ... [FAIL: <tag>]"), empty when there is none
gx_cmp_fail() { printf '%s\n' "$1" | grep -E '^kc_cmp .*\[FAIL: [^]]*\]$' | head -n 1 | sed 's/.*\[FAIL: \([^]]*\)\]$/\1/'; }

# gx_num_eq <a> <b>: true when the two numbers are equal for awk == (5 equals 5.0: the %.17g of kc_run against the repr of the reference); two
# texts that are not both numbers must be equal as strings
gx_num_eq() {
	awk -v a="$1" -v b="$2" 'BEGIN { num = "^[-+]?([0-9]+[.]?[0-9]*|[.][0-9]+)([eE][-+]?[0-9]+)?$"; if (a ~ num && b ~ num) exit (a + 0 == b + 0) ? 0 : 1; exit (a == b) ? 0 : 1 }'
}

# gx_judge_cmp_id <lines file of g5_cmp.sh> <id> <scn|fz>: one id of a compare block. Mode scn (stage compare) prints the id's kc_cmp lines and the
# "  gline:" line of PH9 (block order), then "<tag> compare <id> [ok]" or one "<tag> compare <id> [FAIL: ...]" with the texts of contract 8.2 row 7
# (the id repeated inside the brackets); mode fz (stage fuzz) prints only the failing kc_cmp lines and the "  gline:" line, then one
# "<tag> fuzz <id> [FAIL: ...]" with the texts of row 8 (no id inside the brackets), and nothing at all for a pass. The first failure decides, in the
# order: no kc_run output (cmp-missing), the exit status of kc_cmp normalise, the exit status of kc_cmp compare (1 with a failing line is the tag of
# the first failing line, any other non-zero status "kc_cmp exit <n>"), a failing line under exit 0, the verdict line (exactly "kc_cmp: PASS
# channels=m,t,s classes=<refcls> s-objects=<gx_sobj id>", refcls from the "refcls <id>" line), with GX_TCLASS 1 (G6, contract 8.3) a printed line
# "kc_cmp m T<n> <c>/<c> [ok]" for every T<n> class of refcls (the trsyncs the reference exercised; else "[FAIL: <id> no T class]"), n > 0 on every
# m, t and s line (a channel without a line counts as n=0), meta.json "end" equal to the reference's, "virtual_end" equal to it numerically
# (awk ==). Returns 1 after a FAIL.
gx_judge_cmp_id() {
	local f=$1 id=$2 mode=$3 p q block rc tag cls verdict want ch bad a b n
	if [ "$mode" = fz ]; then p="${GX_TAG} fuzz $id"; q=""; else p="${GX_TAG} compare $id"; q="$id "; fi
	if grep -qxF "cmp-missing $id" "$f" 2> /dev/null; then
		echo "$p [FAIL: ${q}no kc_run output]"
		return 1
	fi
	block=$(gx_block "$f" "$id")
	if [ "$mode" = fz ]; then
		printf '%s\n' "$block" | grep -E '^(kc_cmp .*\[FAIL|  gline: )'
	else
		printf '%s\n' "$block" | grep -E '^(kc_cmp[ :]|  gline: )'
	fi
	rc=$(gx_kv "$f" norm "$id" rc)
	if [ "${rc:-x}" != 0 ]; then
		echo "$p [FAIL: ${q}normalise exit ${rc:-unknown}]"
		return 1
	fi
	rc=$(printf '%s\n' "$block" | sed -n 's/^cmp rc=\([0-9][0-9]*\)$/\1/p' | tail -n 1)
	tag=$(gx_cmp_fail "$block")
	if [ "${rc:-x}" != 0 ]; then
		if [ "${rc:-x}" = 1 ] && [ -n "$tag" ]; then
			echo "$p [FAIL: $tag]"
		else
			echo "$p [FAIL: kc_cmp exit ${rc:-unknown}]"
		fi
		return 1
	fi
	if [ -n "$tag" ]; then
		echo "$p [FAIL: $tag]"
		return 1
	fi
	cls=$(gx_lab "$f" refcls "$id")
	verdict="kc_cmp: PASS channels=m,t,s classes=$cls s-objects=$(gx_sobj "$id")"
	n=$(printf '%s\n' "$block" | grep -cxF "$verdict")   # a count read to the end, never grep -q (Changes 79): its early exit can kill printf (141)
	if ! [ "${n:-0}" -gt 0 ]; then
		want=$(printf '%s\n' "$block" | grep -E '^kc_cmp: ' | head -n 1)
		echo "$p [FAIL: ${q}pass line is ${want:-(none)}]"
		return 1
	fi
	if [ "${GX_TCLASS:-0}" = 1 ] && ! printf '%s\n' "$block" | awk -v cls="$cls" '
		BEGIN { n = split(cls, c, ","); for (i = 1; i <= n; i++) if (c[i] ~ /^T[0-9]+$/) want[c[i]] = 1 }
		$1 == "kc_cmp" && $2 == "m" && ($3 in want) && NF == 5 && $5 == "[ok]" && split($4, x, "/") == 2 && x[1] ~ /^[0-9]+$/ && x[1] == x[2] { got[$3] = 1 }
		END { for (k in want) if (!(k in got)) exit 1 }'; then
		echo "$p [FAIL: ${q}no T class]"
		return 1
	fi
	for ch in m t s; do
		bad=$(printf '%s\n' "$block" | awk -v ch="$ch" '$1 == "kc_cmp" && $2 == ch && $NF == "[ok]" { n = ""; for (i = 3; i < NF; i++) if ($i ~ /^[0-9]+\/[0-9]+$/) { split($i, x, "/"); n = x[1] } k++; if (n == "" || n + 0 == 0) z = 1 } END { print (k == 0 || z) ? 1 : 0 }')
		if [ "$bad" = 1 ]; then
			echo "$p [FAIL: ${q}$ch n=0]"
			return 1
		fi
	done
	a=$(gx_kv "$f" meta "$id" end)
	b=$(gx_kv "$f" refmeta "$id" end)
	if [ -z "$a" ] || [ "$a" != "$b" ]; then
		echo "$p [FAIL: ${q}end ${a:-(none)}, reference ${b:-(none)}]"
		return 1
	fi
	a=$(gx_kv "$f" meta "$id" virtual_end)
	b=$(gx_kv "$f" refmeta "$id" virtual_end)
	if [ -z "$a" ] || [ -z "$b" ] || ! gx_num_eq "$a" "$b"; then
		echo "$p [FAIL: ${q}virtual_end ${a:-(none)}, reference ${b:-(none)}]"
		return 1
	fi
	[ "$mode" = fz ] || echo "$p [ok]"
	return 0
}

# gx_run_fields <last stdout line of kc_run>: "<end> <lines> <s> <t>" for a line "kc_run: <id> run done: end=<end> virtual_end=<v> lines=<n> m=<n>
# m2=<n> s=<n> t=<n> k=<n> e=<n>" (contract 4.6) that holds all four fields; nothing for any other line (a FAIL line among them)
gx_run_fields() {
	printf '%s\n' "$1" | awk 'NR == 1 && $1 == "kc_run:" && $3 == "run" && $4 == "done:" {
		for (i = 5; i <= NF; i++) { j = index($i, "="); if (j > 1) v[substr($i, 1, j - 1)] = substr($i, j + 1) }
		if (("end" in v) && ("lines" in v) && ("s" in v) && ("t" in v)) print v["end"], v["lines"], v["s"], v["t"]
	}'
}

# gx_judge_ckpt <lines of job ckpt> <lines of job ckptcmp>: the checkpoint m21 of milestone A (contract 8.2 row 5, D29). The first line comes from the
# "run m21 rc=<n> <last stdout line of kc_run>" line of the run job: "<tag> ckpt: m21 ran, end=eof_restart, t=<t> rows [ok]" (gx_run_fields), else
# "<tag> ckpt [FAIL: kc_run exit <n>: <first line>]" (the text after "kc_run: m21 FAIL: ") or, kc_run having exited 0 with another end (error_exit),
# "<tag> ckpt [FAIL: m21 ended <end>, expected eof_restart]", and nothing more. The second comes from the compare
# block of g5_cmp.sh (--no-k, channels m,t, no --s-objects): "<tag> ckpt: m21 tape and M classes equal [ok]" only when the verdict line is exactly
# "kc_cmp: PASS channels=m,t classes=<L>", L the "refcls m21" classes (the reference's self-compare); else, in this order, the FAIL of a missing
# kc_run output, of the normalise exit, "<tag> ckpt [FAIL: <tag of the first failing kc_cmp line>]" with the "  gline:" line of PH9 under it,
# "kc_cmp exit <n>", or "<tag> ckpt [FAIL: ckpt pass line is <text>]". Returns 1 after a FAIL.
gx_judge_ckpt() {
	local rf=$1 cf=$2 id=m21 p="${GX_TAG} ckpt" line rc text fields block tag cls want n
	line=$(grep -E "^run $id rc=[0-9]+( |\$)" "$rf" 2> /dev/null | tail -n 1)
	if [ -z "$line" ]; then
		echo "$p [FAIL: no kc_run line for $id]"
		return 1
	fi
	rc=$(printf '%s\n' "$line" | sed -n 's/^run [^ ]* rc=\([0-9][0-9]*\).*$/\1/p')
	text=${line#"run $id rc=$rc"}
	text=${text# }
	if [ "$rc" != 0 ]; then
		echo "$p [FAIL: kc_run exit $rc: ${text#"kc_run: $id FAIL: "}]"
		return 1
	fi
	fields=$(gx_run_fields "$text")
	if [ -z "$fields" ]; then
		echo "$p [FAIL: kc_run exit 0 without a run done line: ${text:-(none)}]"
		return 1
	fi
	set -- $fields
	if [ "$1" != eof_restart ]; then   # kc_run exits 0 on error_exit too, and the m,t compare reads no meta.json end: row 5 pins eof_restart
		echo "$p [FAIL: $id ended $1, expected eof_restart]"
		return 1
	fi
	echo "$p: $id ran, end=$1, t=$4 rows [ok]"
	if grep -qxF "cmp-missing $id" "$cf" 2> /dev/null; then
		echo "$p [FAIL: $id no kc_run output]"
		return 1
	fi
	rc=$(gx_kv "$cf" norm "$id" rc)
	if [ "${rc:-x}" != 0 ]; then
		echo "$p [FAIL: $id normalise exit ${rc:-unknown}]"
		return 1
	fi
	block=$(gx_block "$cf" "$id")
	rc=$(printf '%s\n' "$block" | sed -n 's/^cmp rc=\([0-9][0-9]*\)$/\1/p' | tail -n 1)
	tag=$(gx_cmp_fail "$block")
	case ${rc:-x}:${tag:+tag} in
		1:tag | 0:tag)   # exit 1 with a failing line, or a failing line under exit 0: the tag, with the gline line of PH9 under it
			echo "$p [FAIL: $tag]"
			printf '%s\n' "$block" | grep -E '^  gline: '
			return 1
			;;
		0:) ;;
		*)
			echo "$p [FAIL: kc_cmp exit ${rc:-unknown}]"
			return 1
			;;
	esac
	cls=$(gx_lab "$cf" refcls "$id")
	n=$(printf '%s\n' "$block" | grep -cxF "kc_cmp: PASS channels=m,t classes=$cls")   # a count read to the end, never grep -q (Changes 79)
	if ! [ "${n:-0}" -gt 0 ]; then
		want=$(printf '%s\n' "$block" | grep -E '^kc_cmp: ' | head -n 1)
		echo "$p [FAIL: ckpt pass line is ${want:-(none)}]"
		return 1
	fi
	echo "$p: $id tape and M classes equal [ok]"
	return 0
}

# gx_ckpt: the body of stage 5 of G5 (8.4: needs HO-A on a branch). Job ${GP}<tag>-ckpt on jogelab-vm (target kc_run): kc_run --mode run
# --channels m,t on m21 with the private home that stage pi built under the same prefix (so the checkpoint is run as --only 4,5), into
# $GX_CKOUT/m21 cleared first as g5_run.sh clears <out>/<id> (kc_run only creates --out, and g5_cmp.sh copies the whole directory, so a file of an
# earlier run under the same prefix must never stand in for one this build did not write); when kc_run exited 0, the noble job
# ${GP}<tag>-ckptcmp: g5_cmp.sh --no-k over the run's output against ref/m21; then gx_judge_ckpt. Under DRY it only prints the two commands.
gx_ckpt() {
	local run=${GP}${GX_TAG}-ckpt cmp=${GP}${GX_TAG}-ckptcmp rc
	gx_plan || return 0
	gx_need HO-A ckpt || return 0
	gx_paths
	gx_jt jogelab-vm "$run" kc_run "rm -rf $GX_CKOUT/m21 && mkdir -p $GX_CKOUT/m21 && ./kc_run --mode run --channels m,t --scenario \$HOSTSRC/test/kc/scenarios/m/m21.json --inputs $GX_INPUTS --pi $GX_PI/m21 --out $GX_CKOUT/m21 > ckpt.log 2>&1; echo \"run m21 rc=\$? \$(tail -n 1 ckpt.log)\""
	if [ "${DRY:-0}" != 1 ]; then
		gx_ran ckpt "$run" || return 0
		rc=$(sed -n 's/^run m21 rc=\([0-9][0-9]*\).*$/\1/p' "$LOG/$run.lines" | tail -n 1)
		if [ "${rc:-x}" != 0 ]; then   # kc_run failed (or printed no run line): the judge prints its FAIL, no compare runs
			gx_judge_ckpt "$LOG/$run.lines" /dev/null
			return 0
		fi
	fi
	gx_nj "$cmp" --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g5_cmp.sh --no-k --got-root $GX_CKOUT --channels m,t --gate G5 m21"
	[ "${DRY:-0}" = 1 ] && return 0
	gx_ran ckpt "$cmp" || return 0
	gx_judge_ckpt "$LOG/$run.lines" "$LOG/$cmp.lines"
	return 0
}

# ---- (f) stage 6 run (contract 8.2 row 6, 4.6, 8.4; Changes 59) ----
# gx_run_line <lines file> <id>: the last "run <id> rc=<n> ..." line of the file (exact fields, so an id is never a pattern); empty when there is none
gx_run_line() { awk -v id="$2" '$1 == "run" && $2 == id && $3 ~ /^rc=[0-9]+$/ { l = $0 } END { if (l != "") print l }' "$1" 2> /dev/null; }

# gx_judge_run <lines file of g5_run.sh> <ids...>: the "run <id> rc=<n> <last stdout line of kc_run>" lines of the given ids (lines of other ids are
# not judged). The count first: the DISTINCT given ids that have a run line must number the given ids (a repeated line never counts twice, a missing
# id counts as not run), else the single line "<tag> run [FAIL: <k> scenarios ran, expected <n>]" and no per-id line. Then per id, in the order
# given, from its last run line: a "run done" line (gx_run_fields) with exit 0 is "<tag> run <id>: end=<end> lines=<n> s=<n> t=<n> [ok]" (kc_run
# exits 0 only when the run ended as the scenario's expect.end says, 4.6); exit 4 with the line "kc_run: <id> FAIL: ended <end>, expected <e>" (the
# shape kc_run prints when the run ended otherwise, Changes 17), or exit 4 with a "run done" line, is "<tag> run <id> [FAIL: <id> ended <end>,
# expected <expect.end>]", expect.end from the "expect <id> <end>" line (<e> when there is none); any other exit, or neither line, is "<tag> run
# <id> [FAIL: kc_run exit <n>: <first line>]", the first line being the text after "kc_run: <id> FAIL: " when the line has that marker and the
# whole text otherwise.
# Returns 1 after any FAIL line.
gx_judge_run() {
	local f=$1 id k=0 n=0 line rc text fields end lines s t exp why bad=0
	shift
	for id in $(printf '%s\n' "$@" | LC_ALL=C sort -u); do
		n=$((n + 1))
		[ -z "$(gx_run_line "$f" "$id")" ] || k=$((k + 1))
	done
	if [ "$k" -ne "$n" ]; then
		echo "${GX_TAG} run [FAIL: $k scenarios ran, expected $n]"
		return 1
	fi
	for id in "$@"; do
		line=$(gx_run_line "$f" "$id")
		rc=$(printf '%s\n' "$line" | sed -n 's/^run [^ ]* rc=\([0-9][0-9]*\).*$/\1/p')
		text=${line#"run $id rc=$rc"}
		text=${text# }
		fields=$(gx_run_fields "$text")
		read -r end lines s t <<< "$fields"
		exp=
		why=${text#"kc_run: $id FAIL: "}
		if [ "$rc" = 4 ] && [ -z "$fields" ] && [ "$why" != "$text" ]; then   # the real shape of an other end (Changes 17): "ended <end>, expected <e>"
			fields=$(printf '%s\n' "$why" | sed -n 's/^ended \([^ ,][^ ,]*\), expected \([^ ][^ ]*\)$/\1 \2/p')
			read -r end exp <<< "$fields"
		fi
		if [ "$rc" = 0 ] && [ -n "$fields" ]; then
			echo "${GX_TAG} run $id: end=$end lines=$lines s=$s t=$t [ok]"
		elif [ "$rc" = 4 ] && [ -n "$fields" ]; then
			why=$(gx_lab "$f" expect "$id")
			[ -n "$why" ] && [ "$why" != - ] && exp=$why   # the scenario's expect.end as g5_run.sh read it; kc_run's own <e> when there is none
			echo "${GX_TAG} run $id [FAIL: $id ended $end, expected ${exp:-(none)}]"
			bad=1
		else
			echo "${GX_TAG} run $id [FAIL: kc_run exit $rc: ${text#"kc_run: $id FAIL: "}]"
			bad=1
		fi
	done
	return $bad
}

# gx_run: the body of stage 6 (8.4: needs GX_NEED on a branch; KC_IDS restricts the ids there, gx_ids). Job ${GP}<tag>-run on jogelab-vm (target
# kc_run): g5_run.sh over the ids with the private homes of stage pi (mode each, every channel, no plain run), then "<tag> run: inputs <dir> [ok]"
# from the job's inputs line and gx_judge_run. Under DRY it only prints the command.
gx_run() {
	local name=${GP}${GX_TAG}-run dir
	gx_plan || return 0
	gx_ids run || return 0
	gx_need "$GX_NEED" run || return 0
	gx_paths
	gx_jt jogelab-vm "$name" kc_run "sh \$HOSTSRC/tools/kc_gate/g5_run.sh ./kc_run $GX_OUT $GX_INPUTS - - each $GX_PI $GX_RUN_IDS"
	[ "${DRY:-0}" = 1 ] && return 0
	gx_ran run "$name" || return 0
	dir=$(sed -n 's/^inputs \(.*\)$/\1/p' "$LOG/$name.lines" | head -n 1)
	if [ -z "$dir" ]; then
		echo "${GX_TAG} run [FAIL: no inputs line]"
		return 0
	fi
	echo "${GX_TAG} run: inputs $dir [ok]"
	gx_judge_run "$LOG/$name.lines" $GX_RUN_IDS
	return 0
}

# ---- (g) stage 7 compare: the canary, the per-id compares, the K summary (contract 8.2 row 7, 8.1, 8.3, 5.3; D32; Changes 61) ----
# gx_judge_canary <lines file of g5_cmp.sh --canary>: the canary pass line of 8.2 row 7, or "<tag> compare canary [FAIL: <which>]" for the first
# criterion whose line is not exactly the wanted one (a missing line counts), in the order self-compare ("canary self rc=0 tag=-"), T mutation
# ("canary tmut rc=1 tag=yes gline=yes": the T tape tag and the gline: line of PH9), S mutation (framing and listed object: "canary sframe rc=1
# tag=yes" and "canary slisted rc=1 tag=yes"), unlisted mutation ("canary sunlisted rc=0 tag=-"). Returns 1 after the FAIL line.
gx_judge_canary() {
	local f=$1 w what
	for w in "self-compare:canary self rc=0 tag=-" "T mutation:canary tmut rc=1 tag=yes gline=yes" "S mutation:canary sframe rc=1 tag=yes" \
		"S mutation:canary slisted rc=1 tag=yes" "unlisted mutation:canary sunlisted rc=0 tag=-"; do
		what=${w%%:*}
		if ! grep -qxF "${w#*:}" "$f" 2> /dev/null; then
			echo "${GX_TAG} compare canary [FAIL: $what]"
			return 1
		fi
	done
	echo "${GX_TAG} compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]"
	return 0
}

# gx_judge_compare <lines file of the compare job> <ids...>: the canary first (a failing canary is the only line: the compares below it would prove
# nothing); then each DISTINCT id, in the order given, through gx_judge_cmp_id ... scn (its kc_cmp lines and its pass or FAIL line); then
# "<tag> compare: <N> of <N> scenarios equal [ok]" or "<tag> compare [FAIL: <k> of <N> scenarios equal]" (N the distinct ids, k those that passed);
# then, even after a FAIL, so that a difference stays visible, the K summary of 8.1 "<tag> compare k: <a> of <N> scenarios equal on K [info]",
# a the ids whose last "kcmp <id>" line says rc=0 (no line counts as a difference), with " (first difference: <id>)" before " [info]" when a < N,
# the first such id in the order given. The K summary never decides (D32). Returns 1 after a FAIL.
gx_judge_compare() {
	local f=$1 id ids="" N=0 k=0 a=0 first="" bad=0
	shift
	gx_judge_canary "$f" || return 1
	for id in "$@"; do
		case " $ids " in *" $id "*) continue ;; esac
		ids="$ids $id"
		N=$((N + 1))
		if gx_judge_cmp_id "$f" "$id" scn; then k=$((k + 1)); else bad=1; fi
		if [ "$(gx_kv "$f" kcmp "$id" rc)" = 0 ]; then
			a=$((a + 1))
		elif [ -z "$first" ]; then
			first=$id
		fi
	done
	if [ "$bad" = 0 ] && [ "$k" -eq "$N" ]; then
		echo "${GX_TAG} compare: $N of $N scenarios equal [ok]"
	else
		echo "${GX_TAG} compare [FAIL: $k of $N scenarios equal]"
	fi
	if [ "$a" -lt "$N" ]; then
		echo "${GX_TAG} compare k: $a of $N scenarios equal on K (first difference: $first) [info]"
	else
		echo "${GX_TAG} compare k: $a of $N scenarios equal on K [info]"
	fi
	return $bad
}

# gx_compare: the body of stage 7 of G5 (and of the compare stage of G6 and G7; 8.4: needs GX_NEED on a branch; KC_IDS restricts the ids there,
# gx_ids). One noble job ${GP}<tag>-compare (--cpus 4 --time 20): first g5_cmp.sh --canary over the canary scenario of GX_CANARY (its listed and
# unlisted object, the scenario's gx_sobj list), then g5_cmp.sh over the kc_run output of stage run, every id with its gx_sobj list (channels
# m,t,s, --gate G<n>, the K compare included); kc_noble.sh gives the job KC_WORK=$GX_CL/work/${GP}<tag>-compare, so the normalised got copies stay
# under GX_GOT. Then gx_judge_compare over the ids. Under DRY it only prints the command.
gx_compare() {
	local name=${GP}${GX_TAG}-compare cid listed unl id ws=""
	gx_plan || return 0
	gx_ids compare || return 0
	gx_need "$GX_NEED" compare || return 0
	gx_paths
	cid=${GX_CANARY%%:*}
	listed=${GX_CANARY#*:}
	unl=${listed#*:}
	listed=${listed%%:*}
	for id in $GX_RUN_IDS; do ws="$ws $id:$(gx_sobj "$id")"; done
	gx_nj "$name" --cpus 4 --time 20 --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g5_cmp.sh --canary $cid $listed $unl $(gx_sobj "$cid") --channels m,t,s --gate G$GX_N; sh host/tools/kc_gate/g5_cmp.sh --got-root $GX_OUT --channels m,t,s --gate G$GX_N$ws"
	[ "${DRY:-0}" = 1 ] && return 0
	gx_ran compare "$name" || return 0
	gx_judge_compare "$LOG/$name.lines" $GX_RUN_IDS
	return 0
}

# ---- (h) stage 9 sanitizers: the ASan/UBSan unit part and the sanitized kc_run (contract 8.2 row 9, 2.4, 8.3, 8.4; Changes 59, 60) ----
# the run string of the unit job ${GP}<tag>-san (single-quoted: the node expands $HOSTSRC and the $(nm ...) count)
GX_SAN_UNIT_RUN='cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo "asan-init kc_p4_tests $(nm kc_p4_tests | grep -c __asan_init)" && ./kc_p4_tests'

# gx_judge_san_unit <lines file of the san job>: the pass line "<tag> san unit: <n> passed, 0 failed, 0 skipped [ok]" (n > 0; exit 77 of a skipped
# test prints a non-zero skipped count, so it fails here), or the first FAIL in the order __asan_init, sanitizer report (the first line holding
# AddressSanitizer or "runtime error:"), summary (the last summary line; none prints ''). Returns 1 after the FAIL. g4_judge_san_unit is the pattern.
gx_judge_san_unit() {
	local f=$1 line sum n
	if ! kc_asan_count_ok "$f" kc_p4_tests; then
		echo "${GX_TAG} san [FAIL: san no __asan_init in kc_p4_tests]"
		return 1
	fi
	line=$(grep -E 'AddressSanitizer|runtime error:' "$f" | head -n 1)
	if [ -n "$line" ]; then
		echo "${GX_TAG} san [FAIL: san report: $line]"
		return 1
	fi
	sum=$(grep -E '^[0-9]+ passed, [0-9]+ failed, [0-9]+ skipped$' "$f" | tail -n 1)
	n=$(printf '%s\n' "$sum" | grep -cE '^[1-9][0-9]* passed, 0 failed, 0 skipped$')   # a count read to the end, never grep -q (Changes 79)
	if ! [ "${n:-0}" -gt 0 ]; then
		echo "${GX_TAG} san [FAIL: san unit summary '$sum']"
		return 1
	fi
	echo "${GX_TAG} san unit: $sum [ok]"
	return 0
}

# gx_judge_san_run <lines file of the sanrun job> <ids...>: the asan-init check of kc_run first (its FAIL line alone, returns 1); then per DISTINCT
# id, in the order given, one line from the lines g5_run.sh printed for it, the first of these outcomes that applies: the exit status of the
# sanitized kc_run from its last run line (no run line is exit unknown; the text is the one after "kc_run: <id> FAIL: " when the line has that
# marker), the sanitizer lines of its log (a missing san line is a FAIL, not a 0), the same count over s.jsonl and t.tape.jsonl against the plain
# run of stage run (-1: no plain output; n > 0: s or t differs; a missing same line is a FAIL), else "<tag> san run <id> [ok]". Returns 1 after any
# FAIL line. g4_judge_san_run is the pattern.
gx_judge_san_run() {
	local f=$1 id ids="" line rc text n bad=0
	shift
	if ! kc_asan_count_ok "$f" kc_run; then
		echo "${GX_TAG} san [FAIL: san no __asan_init in kc_run]"
		return 1
	fi
	for id in "$@"; do
		case " $ids " in *" $id "*) continue ;; esac
		ids="$ids $id"
		line=$(gx_run_line "$f" "$id")
		if [ -z "$line" ]; then
			echo "${GX_TAG} san [FAIL: san run $id exit unknown: no run line]"
			bad=1
			continue
		fi
		rc=$(printf '%s\n' "$line" | sed -n 's/^run [^ ]* rc=\([0-9][0-9]*\).*$/\1/p')
		text=${line#"run $id rc=$rc"}
		text=${text# }
		if [ "$rc" != 0 ]; then
			echo "${GX_TAG} san [FAIL: san run $id exit $rc: ${text#"kc_run: $id FAIL: "}]"
			bad=1
			continue
		fi
		n=$(gx_lab "$f" san "$id")
		if [ -z "$n" ]; then
			echo "${GX_TAG} san [FAIL: san run $id has no san line]"
			bad=1
			continue
		fi
		if [ "$n" != 0 ]; then
			echo "${GX_TAG} san [FAIL: san run $id sanitizer report ($n lines)]"
			bad=1
			continue
		fi
		n=$(gx_lab "$f" same "$id")
		case $n in
			0) echo "${GX_TAG} san run $id [ok]" ;;
			-1) echo "${GX_TAG} san [FAIL: san run $id: no plain run output]"; bad=1 ;;
			"") echo "${GX_TAG} san [FAIL: san run $id has no same line]"; bad=1 ;;
			*) echo "${GX_TAG} san [FAIL: san run $id: s or t differs from the plain run]"; bad=1 ;;
		esac
	done
	return $bad
}

# gx_san: the body of stage 9 of G5 (and of the sanitizers stage of G6 and G7, Changes 60). The unit part always runs (8.4): job ${GP}<tag>-san on
# jogewindows (target kc_p4_tests, the run string GX_SAN_UNIT_RUN: a KC_SANITIZE build of kc_p4_tests, its __asan_init count, every test), then
# gx_judge_san_unit; a failing unit part ends the stage. The kc_run part needs GX_NEED on a branch (gx_need "san run"): job ${GP}<tag>-sanrun on
# jogelab-vm (target kc_run) builds kc_run the same way and runs g5_run.sh over GX_SAN_IDS (out GX_SANOUT, plain root GX_OUT of stage run, every
# channel, mode each on the homes of stage pi), then gx_judge_san_run. Under DRY it only prints the two commands (with gx_need's [info] line
# between them on a branch without the hand-off).
gx_san() {
	local unit=${GP}${GX_TAG}-san run=${GP}${GX_TAG}-sanrun
	gx_plan || return 0
	gx_jt jogewindows "$unit" kc_p4_tests "$GX_SAN_UNIT_RUN"
	if [ "${DRY:-0}" != 1 ]; then
		gx_ran san "$unit" || return 0
		gx_judge_san_unit "$LOG/$unit.lines" || return 0
	fi
	gx_need "$GX_NEED" "san run" || return 0
	gx_paths
	# single-quoted up to the paths and ids, which the laptop expands; the node expands $HOSTSRC and the $(nm ...) count
	gx_jt jogelab-vm "$run" kc_run 'cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_run && echo "asan-init kc_run $(nm ../san/kc_run | grep -c __asan_init)" && sh $HOSTSRC/tools/kc_gate/g5_run.sh ../san/kc_run '"$GX_SANOUT $GX_INPUTS $GX_OUT - each $GX_PI $GX_SAN_IDS"
	[ "${DRY:-0}" = 1 ] && return 0
	gx_ran san "$run" || return 0
	gx_judge_san_run "$LOG/$run.lines" $GX_SAN_IDS
	return 0
}

# ---- (i) stage 8 fuzz, part 1: the reference shards and the determinism pass (contract 8.2 row 8, 5.6, 2.4, 8.3; Changes 59) ----
# gx_fzcat <files...>: the readable files one after another (a missing file reads as no lines, so a judge still prints its count FAIL)
gx_fzcat() {
	local f
	for f in "$@"; do
		if [ -r "$f" ]; then cat "$f"; fi
	done
}

# gx_judge_fzref <lines files...>: the "RESULT <id> rc=<n> end=<end> ms=<n> pi=<ok|->" lines of the reference shards (g5_fuzz.sh ref, which passes
# kc_fuzz_ref.sh's lines through), the family from GX_FUZZ. Every RESULT line is judged and a program fails on its first failing line: "<tag> fuzz
# <id> [FAIL: reference ended <end>]" for an rc other than 0 or an end other than eof_restart (end "-" when the line has none), else, for surf,
# "<tag> fuzz <id> [FAIL: <id> has no home]" for a pi other than ok (kc_run of the surf family reads its config only from that home). One FAIL line
# per failing program, in the order of first appearance, and nothing after them. Else the DISTINCT ids must number GX_PROGRAMS (a repeated line never
# counts twice, a missing program counts as not referenced): "<tag> fuzz [FAIL: <k> programs, expected <GX_PROGRAMS>]", or the pass line "<tag> fuzz
# reference: <n> programs, 0 failed [ok]" (surf: "<tag> fuzz reference: <n> programs, <n> homes, 0 failed [ok]"). Returns 1 after a FAIL.
gx_judge_fzref() {
	gx_fzcat "$@" | awk -v t="$GX_TAG" -v fam="$GX_FUZZ" -v want="$GX_PROGRAMS" '
		$1 == "RESULT" && NF >= 2 {
			id = $2; rc = ""; end = ""; pi = ""
			for (i = 3; i <= NF; i++) {
				if (index($i, "rc=") == 1) rc = substr($i, 4)
				else if (index($i, "end=") == 1) end = substr($i, 5)
				else if (index($i, "pi=") == 1) pi = substr($i, 4)
			}
			if (!(id in seen)) { seen[id] = 1; n++ }
			if (id in bad) next
			if (rc != "0" || end != "eof_restart") why = "reference ended " (end == "" ? "-" : end)
			else if (fam == "surf" && pi != "ok") why = id " has no home"
			else next
			bad[id] = 1
			nb++
			line[nb] = t " fuzz " id " [FAIL: " why "]"
		}
		END {
			if (nb > 0) { for (j = 1; j <= nb; j++) print line[j]; exit 1 }
			if (n + 0 != want + 0) { print t " fuzz [FAIL: " (n + 0) " programs, expected " want "]"; exit 1 }
			if (fam == "surf") print t " fuzz reference: " n " programs, " n " homes, 0 failed [ok]"
			else print t " fuzz reference: " n " programs, 0 failed [ok]"
		}'
}

# gx_judge_fzdet <lines file of g5_fuzz.sh det>: the determinism pass of contract 5.6 over the "detres <a|b> RESULT <id> rc=<n> end=<end> ..." lines
# (the two reference runs of the first GX_DETN kept indexes) and the "det <id> rc=<n> tag=<tag|-> pass=<yes|no>" lines (kc_cmp compare --ref a/<id>
# --got b/<id> --channels m,t,s; a tag may hold spaces, the fields are split on whitespace). The ids are taken in the order of first appearance (the
# helper prints them bytewise); per id, the first of these that applies is printed and ends the judge (return 1, no count line): "<tag> fuzz [FAIL:
# fuzz determinism run <a|b> <id> ended <end> rc=<n>]" for a detres line of run a, then of run b, with an rc other than 0 or an end other than
# eof_restart (end "-" when the line has none); "[FAIL: fuzz determinism <id> <tag>]" for a det line with a tag; "[FAIL: fuzz determinism <id> exit
# <n>]" for an rc other than 0 without a tag (kc_cmp exit 3 or 4: malformed input, a channel file on one side only, a missing b/<id>); "[FAIL: fuzz
# determinism <id> no pass line]" for rc=0 without pass=yes. With no such line, an id is compared and equal only when it has a detres line of each
# run and a det line (a missing verdict never counts): fewer than GX_DETN such ids is "<tag> fuzz [FAIL: fuzz determinism <k> of <GX_DETN> programs
# compared]", else the pass line "<tag> fuzz determinism: <GX_DETN> programs rerun, equal on m t s [ok]".
gx_judge_fzdet() {
	gx_fzcat "$1" | awk -v t="$GX_TAG" -v want="$GX_DETN" '
		function first(id) { if (!(id in ids)) { ids[id] = 1; m++; order[m] = id } }
		$1 == "detres" && ($2 == "a" || $2 == "b") && $3 == "RESULT" && NF >= 4 {
			id = $4; rc = ""; end = ""
			for (i = 5; i <= NF; i++) {
				if (index($i, "rc=") == 1) rc = substr($i, 4)
				else if (index($i, "end=") == 1) end = substr($i, 5)
			}
			first(id)
			k = $2 SUBSEP id
			res[k] = 1
			if (!(k in rbad) && (rc != "0" || end != "eof_restart"))
				rbad[k] = "run " $2 " " id " ended " (end == "" ? "-" : end) " rc=" (rc == "" ? "unknown" : rc)
		}
		$1 == "det" && NF >= 2 {
			id = $2; rc = ""; tag = ""; pass = ""; last = NF
			if (index($NF, "pass=") == 1) { pass = substr($NF, 6); last = NF - 1 }
			if (NF >= 3 && index($3, "rc=") == 1) rc = substr($3, 4)
			if (NF >= 4 && last >= 4 && index($4, "tag=") == 1) { tag = substr($4, 5); for (i = 5; i <= last; i++) tag = tag " " $i }
			first(id)
			dseen[id] = 1
			if (!(id in dbad)) {
				if (tag != "" && tag != "-") dbad[id] = id " " tag
				else if (rc != "0") dbad[id] = id " exit " (rc == "" ? "unknown" : rc)
				else if (pass != "yes") dbad[id] = id " no pass line"
			}
		}
		END {
			for (j = 1; j <= m; j++) {
				id = order[j]
				if (("a" SUBSEP id) in rbad) { print t " fuzz [FAIL: fuzz determinism " rbad["a" SUBSEP id] "]"; exit 1 }
				if (("b" SUBSEP id) in rbad) { print t " fuzz [FAIL: fuzz determinism " rbad["b" SUBSEP id] "]"; exit 1 }
				if (id in dbad) { print t " fuzz [FAIL: fuzz determinism " dbad[id] "]"; exit 1 }
				if ((("a" SUBSEP id) in res) && (("b" SUBSEP id) in res) && (id in dseen)) k++
			}
			if (k + 0 < want + 0) { print t " fuzz [FAIL: fuzz determinism " (k + 0) " of " want " programs compared]"; exit 1 }
			print t " fuzz determinism: " want " programs rerun, equal on m t s [ok]"
		}'
}

# gx_fuzz_ref: the first two steps of the fuzz stage (contract 8.2 row 8, 2.4): the nine noble jobs side by side (--cpus 2 --time 20, each with the
# helper g5_fuzz.sh synced), the reference shards ${GP}<tag>-fz0 ... fz7 ("g5_fuzz.sh ref <GX_FUZZ> <a> <b>": shard k covers the kept-list indexes
# 125k+1 to 125k+125, eight shards of 125 = GX_PROGRAMS; each job's KC_WORK keeps out/scn and out/ref for the kc_run batch and the compare) and the
# determinism job ${GP}<tag>-fzdet ("g5_fuzz.sh det <GX_FUZZ>"); it waits for all nine. It judges nothing: the stage calls gx_ran for each job, then
# gx_judge_fzref over the eight lines files and gx_judge_fzdet over the ninth. Under DRY it only prints the nine commands.
gx_fuzz_ref() {
	local k a
	for k in 0 1 2 3 4 5 6 7; do
		a=$((125 * k + 1))
		gx_nbg "${GP}${GX_TAG}-fz$k" --cpus 2 --time 20 --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g5_fuzz.sh ref $GX_FUZZ $a $((a + 124))"
	done
	gx_nbg "${GP}${GX_TAG}-fzdet" --cpus 2 --time 20 --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g5_fuzz.sh det $GX_FUZZ"
	wait
}

# ---- (j) stage 8 fuzz, part 2: the kc_run batch, the compare shards and the stage (contract 8.2 row 8, 8.3, 2.4, 5.6; G9; Changes 59) ----
# gx_judge_fzrun <lines files...>: the "run <id> rc=<n> <last stdout line of kc_run>" lines of the four kc_run jobs (g5_run.sh; its other lines are
# not read). Per DISTINCT id, in the order of first appearance, its last run line decides (G9: the last line of kc_run must say end=eof_restart):
# exit 0 with a "run done" line (contract 4.6) that says end=eof_restart passes; a "run done" line with another end under exit 0 or 4, or exit 4
# with the line "kc_run: <id> FAIL: ended <end>, expected <e>" (the shape kc_run prints for an other end, Changes 17), is "<tag> fuzz <id> [FAIL:
# ended <end>, expected eof_restart]"; anything else is "<tag> fuzz <id> [FAIL: kc_run exit <n>: <first line>]", the first line being the text
# after "kc_run: <id> FAIL: " when the line has that marker and the whole text otherwise. One FAIL line per failing program, and nothing after them
# (gx_judge_fzref's rule). Else the distinct ids must number GX_PROGRAMS (a repeated line never counts twice, a missing program counts as not run):
# "<tag> fuzz [FAIL: <k> programs, expected <GX_PROGRAMS>]" (Changes 59), or the pass line "<tag> fuzz run: <n> programs [ok]". Returns 1 after a
# FAIL.
gx_judge_fzrun() {
	gx_fzcat "$@" | awk -v t="$GX_TAG" -v want="$GX_PROGRAMS" '
		$1 == "run" && NF >= 3 && $3 ~ /^rc=[0-9]+$/ {
			if (!($2 in last)) { n++; order[n] = $2 }
			last[$2] = $0
		}
		END {
			for (j = 1; j <= n; j++) {
				id = order[j]
				line = last[id]
				split(line, f, " ")
				rc = substr(f[3], 4)
				pre = "run " id " rc=" rc
				text = substr(line, length(pre) + 1)
				sub(/^ /, "", text)
				marker = "kc_run: " id " FAIL: "
				why = (index(text, marker) == 1) ? substr(text, length(marker) + 1) : text
				done = 0; end = ""
				m = split(text, w, " ")
				if (m >= 4 && w[1] == "kc_run:" && w[3] == "run" && w[4] == "done:")
					for (i = 5; i <= m; i++) if (index(w[i], "end=") == 1) { end = substr(w[i], 5); done = 1 }
				if (!done && rc == "4" && why != text && why ~ /^ended [^ ,]+, expected [^ ]+$/) {
					end = substr(why, 7); sub(/,.*$/, "", end); done = 1
				}
				if (done && rc == "0" && end == "eof_restart") continue
				if (done && (rc == "0" || rc == "4") && end != "eof_restart") msg = "ended " end ", expected eof_restart"
				else msg = "kc_run exit " rc ": " why
				nb++
				print t " fuzz " id " [FAIL: " msg "]"
			}
			if (nb > 0) exit 1
			if (n + 0 != want + 0) { print t " fuzz [FAIL: " (n + 0) " programs, expected " want "]"; exit 1 }
			print t " fuzz run: " n " programs [ok]"
		}'
}

# gx_judge_fzcmp <lines files...>: the compare blocks of the four compare jobs (g5_cmp.sh --no-k --all; contract 8.2 row 8 with the evidence rule G9).
# The ids are the "refcls <id>" lines (g5_cmp.sh prints one first for every id it compares), DISTINCT, in the order of first appearance; each id is
# judged in the first file that names it, through gx_judge_cmp_id <file> <id> fz (verdict line exactly as 8.1 with the gx_sobj list, n > 0 on
# m, t and s, meta.json end and virtual_end equal to the reference's). The kc_cmp lines of passing ids are not printed; of the failing ids only the
# first one's lines are printed (its failing kc_cmp lines, the "  gline:" line of PH9 and "<tag> fuzz <id> [FAIL: ...]"), the others are counted.
# Then one last line: "<tag> fuzz compare [FAIL: fuzz compare <k> of <GX_PROGRAMS> programs equal]" when an id failed, else "<tag> fuzz [FAIL: <n>
# programs, expected <GX_PROGRAMS>]" when the distinct ids do not number GX_PROGRAMS (Changes 59), else "<tag> fuzz compare: <n> of <n> programs
# equal [ok]". Returns 1 after a FAIL.
gx_judge_fzcmp() {
	local f id ids=" " N=0 k=0 bad=0 out
	for f in "$@"; do
		for id in $(awk '$1 == "refcls" && NF >= 2 { print $2 }' "$f" 2> /dev/null); do
			case $ids in *" $id "*) continue ;; esac
			ids="$ids$id "
			N=$((N + 1))
			if out=$(gx_judge_cmp_id "$f" "$id" fz); then
				k=$((k + 1))
			else
				[ "$bad" = 1 ] || printf '%s\n' "$out"
				bad=1
			fi
		done
	done
	if [ "$bad" = 1 ]; then
		echo "${GX_TAG} fuzz compare [FAIL: fuzz compare $k of $GX_PROGRAMS programs equal]"
		return 1
	fi
	if [ "$N" -ne "$GX_PROGRAMS" ]; then
		echo "${GX_TAG} fuzz [FAIL: $N programs, expected $GX_PROGRAMS]"
		return 1
	fi
	echo "${GX_TAG} fuzz compare: $N of $N programs equal [ok]"
	return 0
}

# gx_fuzz: the body of stage 8 of G5 (and of the fuzz stage of G7; 8.4: needs GX_NEED on a branch). The steps of the row, in its order, each with its
# jobs (2.4), stopping at the first stage line that is a FAIL: (1, 2) gx_fuzz_ref, the eight reference shards and the determinism job, then gx_ran
# for each and gx_judge_fzref over the eight shards and gx_judge_fzdet over the determinism job; (3) four kc_jt jobs ${GP}<tag>-fzrun<j> on
# jogelab-vm side by side (target kc_run), job j over the scenario directories of the shards 2j and 2j+1 (out/scn of their KC_WORK):
# g5_run.sh ./kc_run GX_FZOUT GX_INPUTS - m,t,s with the home mode "one GX_PI/fuzz" (moves: every program against the stage pi home fuzz, so
# stage 8 is run as --only 4,8 or after stage 4 under the same prefix) or "shard -" (surf: the home out/ref/pi/<id> of the program's own shard,
# 5.6), then gx_ran for each and gx_judge_fzrun over the four; (4) four noble jobs ${GP}<tag>-fzcmp<j> side by side (--cpus 2 --time 20):
# g5_cmp.sh --no-k --all with the out/ref directories of the shards 2j and 2j+1 as --ref-root, --got-root GX_FZOUT, channels m,t,s, --gate G<n>
# and --sobj GX_SOBJ (--all compares every id of the roots that holds s.jsonl, so the pi/ of a surf root is never an id), then gx_ran for each and
# gx_judge_fzcmp over the four. Under DRY it prints the seventeen commands (nine reference, four run, four compare) and judges nothing.
gx_fuzz() {
	local k j home
	local -a fr=() fz=() fc=()
	gx_plan || return 0
	gx_need "$GX_NEED" fuzz || return 0
	gx_paths
	gx_fuzz_ref
	if [ "${DRY:-0}" != 1 ]; then
		for k in 0 1 2 3 4 5 6 7; do
			gx_ran fuzz "${GP}${GX_TAG}-fz$k" || return 0
			fr+=("$LOG/${GP}${GX_TAG}-fz$k.lines")
		done
		gx_judge_fzref "${fr[@]}" || return 0
		gx_ran fuzz "${GP}${GX_TAG}-fzdet" || return 0
		gx_judge_fzdet "$LOG/${GP}${GX_TAG}-fzdet.lines" || return 0
	fi
	if [ "$GX_FUZZ" = surf ]; then home="shard -"; else home="one $GX_PI/fuzz"; fi
	for j in 0 1 2 3; do
		gx_bg jogelab-vm "${GP}${GX_TAG}-fzrun$j" kc_run "sh \$HOSTSRC/tools/kc_gate/g5_run.sh ./kc_run $GX_FZOUT $GX_INPUTS - m,t,s $home $GX_CL/work/${GP}${GX_TAG}-fz$((2 * j))/out/scn $GX_CL/work/${GP}${GX_TAG}-fz$((2 * j + 1))/out/scn"
	done
	wait
	if [ "${DRY:-0}" != 1 ]; then
		for j in 0 1 2 3; do
			gx_ran fuzz "${GP}${GX_TAG}-fzrun$j" || return 0
			fz+=("$LOG/${GP}${GX_TAG}-fzrun$j.lines")
		done
		gx_judge_fzrun "${fz[@]}" || return 0
	fi
	for j in 0 1 2 3; do
		gx_nbg "${GP}${GX_TAG}-fzcmp$j" --cpus 2 --time 20 --sync host/tools/kc_gate -- "sh host/tools/kc_gate/g5_cmp.sh --no-k --all --ref-root $GX_CL/work/${GP}${GX_TAG}-fz$((2 * j))/out/ref --ref-root $GX_CL/work/${GP}${GX_TAG}-fz$((2 * j + 1))/out/ref --got-root $GX_FZOUT --channels m,t,s --gate G$GX_N --sobj $GX_SOBJ"
	done
	wait
	[ "${DRY:-0}" = 1 ] && return 0
	for j in 0 1 2 3; do
		gx_ran fuzz "${GP}${GX_TAG}-fzcmp$j" || return 0
		fc+=("$LOG/${GP}${GX_TAG}-fzcmp$j.lines")
	done
	gx_judge_fzcmp "${fc[@]}"
	return 0
}
