#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Laptop driver of the P10 chip check (rsync, ssh, sbatch, poll; nothing is compiled or run here). Subcommands are added by the P10 tasks.
#
#   kc_p10_cluster.sh stage-chelper   make the chelper directory the PC build reads
#   kc_p10_cluster.sh d2pack          the ten D2 packs (five scenarios, expire and keep flavour) into CH
#   kc_p10_cluster.sh pc              replay every pack of CH on x86-64 and aarch64, write the expected digests, run the D2 checks
#   kc_p10_cluster.sh pack            pack every host/test/kc/tape/*.tape.jsonl into CH/<id>.kcp1 (pack_tape.py on the cluster)
#   kc_p10_cluster.sh qemu            check that Espressif QEMU (the package named in qemu-env.sh: 9.2.2 with octal PSRAM) is installed (never downloads), print version, PSRAM device properties and ldd, boot-smoke the probe image (job on mini-s)
#   kc_p10_cluster.sh qemu-install    install Espressif QEMU esp-develop-9.2.2-20261109 on jogewindows by its pinned hash (skipped when it is installed; a fresh install is a download: only after the owner's yes)
#   kc_p10_cluster.sh image [--scenarios d2_0,d2_1,...]   build one chip image per scenario with the soft-double counters (job on jogewindows, images stay on the cluster)
#   kc_p10_cluster.sh run [--scenarios a,b]       run every chip image (8 MB octal PSRAM) under QEMU on mini-s (at most 2 at once), CH/qemu-<id>.log back, check each log
#   kc_p10_cluster.sh identity [--scenarios a,b]  chip digest and rets hashes against CH/expected-x86_64.digest
#   kc_p10_cluster.sh ops [--branch] [--scenarios a,b]   CH/opcounts-<id>.json and the table from the chip logs (ops_report.py parse)
#   kc_p10_cluster.sh ops-selftest                kc_p10_replay --selftest-ops on x86-64 and aarch64
#
# Abbreviations as in the plan: CH = host/test/kc/golden/chip (gitignored), JT = host/tools/jogelab-test.sh.
# GATE_PREFIX (exported by kc_gate.sh, default s2-p10-) starts every job name, so a merged-tree run never reuses a branch run's build.
#
# stage-chelper: prints "chelper: vendored" if host/third_party/klipper_chelper/itersolve.c exists (P1's directory), otherwise copies the
# 17 files of contract 2.4 from the stage2-groundwork Klipper checkout to host/test/kc/out/p10-chelper (gitignored by the out/ rule of
# host/test/kc/.gitignore) and prints "chelper: staged". host/cmake/kc/p10.cmake prefers the vendored directory. Idempotent.
#
# d2pack: stage-chelper, then builds and runs kc_p10_d2pack --b64 on jogelab-vm (glibc) and decodes the output into CH/d2_<n>.kcp1 and
# CH/d2_<n>_keep.kcp1; prints "wrote CH/<name>.kcp1" for each.
#
# pc: stage-chelper; d2pack unless all ten D2 packs exist; then one job per CPU (jogewindows x86-64, macstudio aarch64) that runs
# kc_p10_replay over d2_* and every other CH/*.kcp1 (the *_keep packs with --fnv). Writes every digest and rets line to
# CH/expected-x86_64.digest and CH/expected-aarch64.digest and prints the table lines (each ends [ok] or [FAIL: ...]):
#   pc <id> x86-64 == aarch64 [ok]            D_pay, D_full, D_batch and D_ret equal on the two CPUs (every pack, the D2 ones included)
#   pc d2_<n> expire == keep [ok]             history expiry changes no byte (D_pay, D_full)
#   pc <id> steps <n> [ok]                    the S digest steps= of the D2 packs
#   fnv <id> <hex> [ok]                       FNV-1a of the D2 _keep history against F3 section 8 (see the d2_4_keep exception below)
#   fnv <id> stepper=<i> steps=<n> cmds=<n> [ok]
# d2_4_keep is the one scenario that uses cos and sin, which can differ in the last bit between libm versions: if only its FNV differs,
# its D_pay is equal on both CPUs, its per-stepper steps and cmds match and its S digest steps is 445324, the line is
# "fnv d2_4_keep <observed> [info: libm cos/sin differ from the D2 run, F3 digest <expected>]" and is not a failure.
set -euo pipefail

KT=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT=$(cd "$KT/../../../.." && pwd)
HOST=$ROOT/host
. "$HOST/tools/kc_gate/lib.sh"   # kc_job_suffix and kc_reap_src (T0.9): every job name below carries the hash of the file list; the reap runs once, before the dispatch at the end
CH=$HOST/test/kc/golden/chip
LOGD=$HOST/test/kc/out/p10-logs
GP=${GATE_PREFIX:-s2-p10-}
SRC=/home/joseph/klipper-esp32-full/stage2-groundwork/klipper-src/klippy/chelper
CH_FILES="itersolve.c itersolve.h trapq.c trapq.h stepcompress.c stepcompress.h kin_cartesian.c kin_extruder.c kin_shaper.c trdispatch.c msgblock.c msgblock.h list.h compiler.h serialqueue.h pyhelper.h pollreactor.h"
D2_IDS="d2_0 d2_1 d2_2 d2_3 d2_4"

stage_chelper() {
	if [ -f "$HOST/third_party/klipper_chelper/itersolve.c" ]; then
		echo "chelper: vendored"
		return 0
	fi
	local dst=$HOST/test/kc/out/p10-chelper f
	mkdir -p "$dst"
	for f in $CH_FILES; do
		[ -f "$SRC/$f" ] || { echo "stage-chelper: missing $SRC/$f" >&2; return 1; }
		cp -f "$SRC/$f" "$dst/$f"
	done
	echo "chelper: staged"
}

# jt <node> <job name> <target> <run string> <out file>: one host/tools/jogelab-test.sh job. The node triple is set together (contract 6.3);
# the lines the run string printed (after the run marker of jogelab-test.sh) go to <out file>, the whole job output to <out file>.job.
# Returns the job's status; on failure the end of the job output is printed. A single quote in the run string is refused (jogelab-test.sh
# puts the string between single quotes remotely).
# The job is named <job name>-<8 hex>, the hash of the file list of the repository (kc_job_suffix of lib.sh, T0.9: a deleted or renamed file must not
# survive in a reused build copy); <out file> keeps the plain name. jt reaps nothing: pc starts two jobs side by side, and a reap between them could
# remove the src of the sibling that is still in its rsync phase (kc_reap_src runs once, at the start of the run, below).
jt() {
	local node=$1 name=$2 target=$3 cmd=$4 out=$5 cpus mem rc=0 sfx
	case $cmd in *\'*) echo "jt $name: single quote in the run string" >&2; return 2 ;; esac
	case $node in
		jogewindows) cpus=8; mem=9000 ;;
		macstudio) cpus=5; mem=6000 ;;
		jogelab-vm) cpus=4; mem=3000 ;;
		*) echo "jt $name: unknown node $node" >&2; return 2 ;;
	esac
	mkdir -p "$LOGD"
	sfx=$(kc_job_suffix "$ROOT") || sfx=
	[ -n "$sfx" ] || { echo "jt $name: no file list hash (kc_job_suffix printed nothing)" >&2; return 2; }
	JOGELAB_NODE=$node JOGELAB_CPUS=$cpus JOGELAB_MEM=$mem "$HOST/tools/jogelab-test.sh" --name "$name-$sfx" --target "$target" --run "$cmd" \
		> "$out.job" 2>&1 || rc=$?
	sed -n '/^----- run output -----$/,$p' "$out.job" | sed '1d' > "$out"
	if [ "$rc" -ne 0 ]; then
		echo "job $name (node $node): exit $rc" >&2
		tail -n 15 "$out.job" | sed 's/^/    /' >&2
	fi
	return "$rc"
}

d2pack() {
	stage_chelper
	local out=$LOGD/d2pack.out parts=$LOGD/d2pack.parts name want got n=0
	mkdir -p "$LOGD" "$CH"
	jt jogelab-vm "${GP}gch-d2pack" kc_p10_d2pack './kc_p10_d2pack --b64' "$out" || { echo "d2pack [FAIL: job ${GP}gch-d2pack failed]"; return 1; }
	rm -rf "${parts:?}"
	mkdir -p "$parts"
	awk -v dir="$parts" '
		/^=== PACK / { name = $3; out = dir "/" name ".b64"; printf "" > out; next }
		/^=== END$/ { if (out != "") { close(out); print name >> (dir "/list") }; out = ""; next }
		out != "" { print >> out }' "$out"
	[ -f "$parts/list" ] || { echo "d2pack [FAIL: no pack in the output of ${GP}gch-d2pack]"; return 1; }
	while read -r name; do
		want=$(sed -n "s/^=== PACK $name \\([0-9][0-9]*\\)\$/\\1/p" "$out" | head -n 1)
		base64 -d "$parts/$name.b64" > "$CH/$name.tmp"
		got=$(wc -c < "$CH/$name.tmp" | tr -d ' ')
		if [ "$got" != "$want" ]; then
			echo "d2pack [FAIL: $name decoded to $got bytes, the job said $want]"
			rm -f "${CH:?}/${name:?}.tmp"
			return 1
		fi
		mv -f "$CH/$name.tmp" "$CH/$name"
		echo "wrote CH/$name"
		n=$((n + 1))
	done < "$parts/list"
	if [ "$n" -ne 10 ]; then echo "d2pack [FAIL: $n packs, want 10]"; return 1; fi
}

# canon <file> <id>: the digest and rets lines of one scenario reduced to scenario, case and the four hashes
canon() {
	tr -d '\r' < "$1" 2> /dev/null | grep -a -E "^(digest|rets) scenario=$2 " | sed -E \
		-e 's/^digest (scenario=[^ ]+ case=[0-9]+) .* (D_pay=[^ ]+ D_full=[^ ]+ D_batch=[^ ]+)$/digest \1 \2/' \
		-e 's/^rets (scenario=[^ ]+ case=[0-9]+) .* (D_ret=[^ ]+)$/rets \1 \2/' || true
}

# field <file> <id> <field>: the value of D_pay, D_full or steps on the case-0 digest line of one scenario
field() {
	sed -n "s/^digest scenario=$2 case=0 .* $3=\\([^ ]*\\).*\$/\\1/p" "$1" | head -n 1
}

# the D2 checks on the x86-64 output $1 (the aarch64 output $2 only decides the d2_4_keep exception): returns the number of failures
d2_checks() {
	local X=$1 A=$2 bad=0 n id k a b want got exp i steps_ok line wsteps wcmds
	local STEPS="d2_0:88000 d2_1:880000 d2_2:452540 d2_3:549896 d2_4:445324"
	local FNVS="d2_0_keep:cde6ee6adb27158d d2_1_keep:9bde78eb5cb01554 d2_2_keep:8dc05f52ae9d6583 d2_3_keep:3a6951591aaf4661 d2_4_keep:04a4d915e013ca4a"
	# history expiry changes no byte
	for n in 0 1 2 3 4; do
		for k in D_pay D_full; do
			a=$(field "$X" "d2_$n" "$k"); b=$(field "$X" "d2_${n}_keep" "$k")
			if [ -z "$a" ] || [ "$a" != "$b" ]; then
				bad=$((bad + 1)); echo "pc d2_$n expire == keep [FAIL: d2_$n expire and keep differ in D_pay or D_full]"
				continue 2
			fi
		done
		echo "pc d2_$n expire == keep [ok]"
	done
	# steps= of the S digest line, both flavours
	for want in $STEPS; do
		id=${want%%:*}; want=${want##*:}
		for n in "$id" "${id}_keep"; do
			got=$(field "$X" "$n" steps)
			if [ "$got" = "$want" ]; then
				echo "pc $n steps $got [ok]"
			else
				bad=$((bad + 1)); echo "pc $n steps [FAIL: $n steps ${got:-missing}, want $want]"
			fi
		done
	done
	# per-stepper steps and cmds (F3 section 8)
	steps_ok=1
	for want in d2_3_keep:0:256000:306 d2_3_keep:1:256000:305 d2_3_keep:2:37896:808 d2_4_keep:0:202066:1933 d2_4_keep:1:205275:1901 d2_4_keep:2:37983:69; do
		IFS=: read -r id i wsteps wcmds <<< "$want"
		line=$(grep "^fnv scenario=$id stepper=$i " "$X" | head -n 1 || true)
		if [ -z "$line" ] || ! printf '%s\n' "$line" | grep -q " steps=$wsteps cmds=$wcmds digest="; then
			bad=$((bad + 1))
			[ "$id" = d2_4_keep ] && steps_ok=0
			echo "fnv $id stepper=$i [FAIL: $id stepper $i is ${line:-missing}, want steps=$wsteps cmds=$wcmds]"
		else
			echo "fnv $id stepper=$i steps=$wsteps cmds=$wcmds [ok]"
		fi
	done
	# the scenario digests
	for want in $FNVS; do
		id=${want%%:*}; exp=${want##*:}
		got=$(sed -n "s/^fnv scenario=$id digest=\\([0-9a-f]*\\)\$/\\1/p" "$X" | head -n 1)
		if [ "$got" = "$exp" ]; then
			echo "fnv $id $got [ok]"
		elif [ "$id" = d2_4_keep ] && [ -n "$got" ] && [ "$steps_ok" = 1 ] && [ "$(field "$X" d2_4_keep steps)" = 445324 ] \
			&& [ "$(field "$X" d2_4_keep D_pay)" = "$(field "$A" d2_4_keep D_pay)" ]; then
			echo "fnv $id $got [info: libm cos/sin differ from the D2 run, F3 digest $exp]"
		else
			bad=$((bad + 1)); echo "fnv $id ${got:-missing} [FAIL: $id fnv digest ${got:-missing}, F3 digest $exp]"
		fi
	done
	return "$bad"
}

pc() {
	stage_chelper
	local id n all=1 fails=0 names="" f c1 c2 rc1=0 rc2=0 p1 p2 run nd nr
	local X=$LOGD/pc-x86.out A=$LOGD/pc-a64.out
	for id in $D2_IDS; do
		if [ ! -f "$CH/$id.kcp1" ] || [ ! -f "$CH/${id}_keep.kcp1" ]; then all=0; fi
	done
	if [ "$all" = 0 ]; then d2pack || return 1; fi
	for id in $D2_IDS; do names="$names $id ${id}_keep"; done   # the D2 packs first, then every other pack of CH
	for f in "$CH"/*.kcp1; do
		n=$(basename "$f" .kcp1)
		case $n in d2_*) ;; *) names="$names $n" ;; esac
	done
	# one loop in one job per node; the run string has no single quote
	run="C=\$HOSTSRC/test/kc/golden/chip; for n in$names; do case \$n in *_keep) o=--fnv ;; *) o= ;; esac; ./kc_p10_replay \$o \$C/\$n.kcp1; echo \"exit \$? \$n\"; done"
	mkdir -p "$LOGD"
	jt jogewindows "${GP}gch-pc-x86" kc_p10_replay "$run" "$X" & p1=$!
	jt macstudio "${GP}gch-pc-a64" kc_p10_replay "$run" "$A" & p2=$!
	wait "$p1" || rc1=$?
	wait "$p2" || rc2=$?
	if [ "$rc1" -ne 0 ] || [ "$rc2" -ne 0 ]; then
		echo "pc [FAIL: replay job failed (x86 exit $rc1, aarch64 exit $rc2)]"
		return 1
	fi
	grep -E '^(digest|rets) ' "$X" > "$CH/expected-x86_64.digest" || true
	grep -E '^(digest|rets) ' "$A" > "$CH/expected-aarch64.digest" || true
	grep '^digest ' "$X" || true
	for n in $names; do   # every pack replays with exit 0 on both CPUs, and the two CPUs agree on the four hashes
		c1=$(grep "^exit [0-9]* $n\$" "$X" | head -n 1 | cut -d' ' -f2 || true)
		c2=$(grep "^exit [0-9]* $n\$" "$A" | head -n 1 | cut -d' ' -f2 || true)
		if [ "$c1" != 0 ] || [ "$c2" != 0 ]; then
			echo "pc $n x86-64 == aarch64 [FAIL: $n kc_p10_replay exit ${c1:-missing} on x86-64, ${c2:-missing} on aarch64]"
			fails=$((fails + 1))
			continue
		fi
		c1=$(canon "$CH/expected-x86_64.digest" "$n")
		c2=$(canon "$CH/expected-aarch64.digest" "$n")
		nd=$(printf '%s\n' "$c1" | grep -c '^digest ' || true); nr=$(printf '%s\n' "$c1" | grep -c '^rets ' || true)   # counts read to the end, never grep -q (Changes 79): its early exit can kill printf (141); || true: a count of 0 exits 1 (set -e)
		if ! [ "${nd:-0}" -gt 0 ] || ! [ "${nr:-0}" -gt 0 ]; then
			echo "pc $n x86-64 == aarch64 [FAIL: $n no digest or rets line]"
			fails=$((fails + 1))
		elif [ "$c1" = "$c2" ]; then
			echo "pc $n x86-64 == aarch64 [ok]"
		else
			echo "pc $n x86-64 == aarch64 [FAIL: $n D_pay, D_full, D_batch or D_ret differ]"
			fails=$((fails + 1))
		fi
	done
	c1=0
	d2_checks "$X" "$A" || c1=$?
	fails=$((fails + c1))
	[ "$fails" -eq 0 ]
}

# pack: pack_tape.py over every tape. host/test/kc/tape/*.tape.jsonl (gitignored; P0 writes them) travel to the cluster with the
# tree copy of JP, one job (${GP}gch-pack) packs each into CH/<id>.kcp1 and the files come back with the job's own copy-back. Prints
#   pack <id> <n> records [ok]               n = the record count of the pack's header; the file came back with the size the job reported
#   pack <id> [FAIL: <exit code>]            the packer rejected the tape (3 row outside the replay set or not in the table, 4 malformed)
# A CH/<id>.kcp1 left by an earlier run is removed first, so a failed tape never leaves a stale pack behind. Returns 1 on any FAIL.
pack() {
	local JP=${JOGELAB_PY:-/home/joseph/klipper-esp32-full/tools/jogelab-py.sh}
	local f id ids="" fails=0 out=$LOGD/pack.out line rc want got n run
	mkdir -p "$LOGD" "$CH"
	for f in "$HOST"/test/kc/tape/*.tape.jsonl; do
		[ -f "$f" ] || continue
		id=$(basename "$f" .tape.jsonl)
		ids="$ids $id"
		rm -f "${CH:?}/$id.kcp1"
	done
	if [ -z "$ids" ]; then
		echo "pack: no tape in host/test/kc/tape"
		return 0
	fi
	# the run string has no single quote: JP quotes it with printf %q
	run='mkdir -p host/test/kc/golden/chip; for f in host/test/kc/tape/*.tape.jsonl; do id=$(basename $f .tape.jsonl); o=$(python3 host/tools/spikes/kc_timing/tools/pack_tape.py --tape $f --out host/test/kc/golden/chip/$id.kcp1 2>&1); rc=$?; echo "pack_result $id $rc $(echo $o)"; done'
	if ! (cd "$ROOT" && "$JP" --name "${GP}gch-pack" -- sh -c "$run") > "$out" 2> "$out.err"; then
		echo "pack [FAIL: job ${GP}gch-pack failed]"
		tail -n 15 "$out.err" | sed 's/^/    /' >&2
		return 1
	fi
	for id in $ids; do
		line=$(grep "^pack_result $id " "$out" | head -n 1 || true)
		rc=$(printf '%s\n' "$line" | cut -d' ' -f3)
		if [ -z "$line" ]; then
			echo "pack $id [FAIL: no result line]"; fails=$((fails + 1)); rm -f "${CH:?}/$id.kcp1"
		elif [ "$rc" != 0 ]; then
			echo "pack $id [FAIL: $rc]"; fails=$((fails + 1)); rm -f "${CH:?}/$id.kcp1"
			printf '    %s\n' "$line" >&2
		else
			n=$(printf '%s\n' "$line" | sed -n 's/^pack_result [^ ]* 0 packed \([0-9][0-9]*\) records, .*/\1/p')
			want=$(printf '%s\n' "$line" | sed -n 's/^.* records, \([0-9][0-9]*\) bytes, .*/\1/p')
			got=$(wc -c 2> /dev/null < "$CH/$id.kcp1" | tr -d ' ' || true)
			if [ -z "$n" ] || [ "$got" != "$want" ]; then
				echo "pack $id [FAIL: ${id}.kcp1 is ${got:-missing} bytes here, the job packed ${want:-?}]"
				fails=$((fails + 1)); rm -f "${CH:?}/$id.kcp1"
			else
				echo "pack $id $n records [ok]"
			fi
		fi
	done
	[ "$fails" -eq 0 ]
}

# ---- QEMU (Task P10.5) ----
KS=/shared/home/hpc/ratos-esp
KW=$KS/kc/work
KSSH="ssh -o BatchMode=yes jogelab"
QEMU_ROOT=$KS/idf/tools/tools/qemu-xtensa
# The one QEMU every job uses is named in qemu-env.sh (QEMU_PKG): Espressif esp_develop_9.2.2_20261109 since P10.7 fix round 1 (octal PSRAM for the
# ESP32-S3; the 9.0.0 package stays installed and unused, so no job may search the install tree for "a" qemu-system-xtensa).
QEMU_PKG=$(sed -n 's/^QEMU_PKG=//p' "$KT/qemu-env.sh" | head -n 1)
QEMU_VERSION_WANT="QEMU emulator version $(printf '%s' "${QEMU_PKG#esp_develop_}" | sed 's/_[0-9]*$//') ($QEMU_PKG)"
PROBE_IMG=${KC_PROBE_IMG:-$KS/s2p/f5/out/kc_timing_probe_build/merged.bin}   # KC_PROBE_IMG overrides the image (the missing-image negative check)

# qemu_bin: the qemu-system-xtensa of package $QEMU_PKG, or nothing. Never downloads. Returns 1 if the cluster is unreachable.
qemu_bin() {
	[ -n "$QEMU_PKG" ] || return 0
	$KSSH "f=$QEMU_ROOT/$QEMU_PKG/qemu/bin/qemu-system-xtensa; [ -f \$f ] && [ -x \$f ] && echo \$f; true"
}

# qemu_sync <work dir>: the kc_timing tree to <work dir>/src on the cluster
qemu_sync() {
	$KSSH "mkdir -p $1/src $1/out"
	rsync -a --delete -e "ssh -o BatchMode=yes" --exclude 'build*/' --exclude 'managed_components/' "$KT/" "jogelab:$1/src/"
}

# qemu_wait <job id>: waits for the Slurm job (at most 30 minutes) and prints its final state
qemu_wait() {
	$KSSH "n=0; while [ \$n -lt 600 ]; do s=\$(sacct -j $1 -X -n -o State | tr -d ' '); case \"\$s\" in ''|PENDING|RUNNING|COMPLETING) sleep 3; n=\$((n + 1)) ;; *) break ;; esac; done; sacct -j $1 -X -n -o State | tr -d ' '"
}

qemu_install() {
	local W=$KW/${GP}gch-qemu job state rc=0
	mkdir -p "$LOGD"
	qemu_sync "$W"
	job=$($KSSH "sbatch --parsable -p fast -w jogewindows -J ${GP}gch-qemu-install -o $W/install.out $W/src/install_qemu.sbatch")
	echo "qemu-install: job $job submitted"
	state=$(qemu_wait "$job")
	$KSSH "cat $W/install.out" | tee "$LOGD/qemu-install.out"
	if [ "$state" != COMPLETED ]; then echo "qemu-install [FAIL: job $job ended $state]"; return 1; fi
	command grep -q '^INSTALL-DONE' "$LOGD/qemu-install.out" || rc=1
	[ "$rc" -eq 0 ] || { echo "qemu-install [FAIL: no INSTALL-DONE line]"; return 1; }
	echo "qemu-install [ok] (KP qemu on mini-s checks that this QEMU runs: the libraries it needs are missing on jogewindows)"
}

# qemu: every job that STARTS QEMU runs on node mini-s (-p all -w mini-s, at most 2 at once: it is a 4-core box that also serves live SDR
# services). The ESP-IDF nodes (jogewindows, jogelab-vm, beelink) lack libSDL2-2.0.so.0 and libslirp.so.0, so QEMU cannot start there;
# mini-s has every library. The install itself and the ESP-IDF image builds stay on jogewindows.
qemu() {
	local W=$KW/${GP}gch-qemu bin job state f ver miss line a m rc props qw
	f=$LOGD/qemu.job
	mkdir -p "$LOGD" "$CH"
	bin=$(qemu_bin) || { echo "qemu [FAIL: ssh jogelab failed]"; return 1; }
	if [ -z "$bin" ]; then
		echo "qemu: not installed, run KP qemu-install after the owner's yes"
		return 1
	fi
	qemu_sync "$W"
	$KSSH "cat > $W/smoke.sbatch" <<'JOB'
#!/bin/bash
# the boot smoke test of the probe image; W and IMG are exported by the submit. Runs on mini-s (see qemu(): the libraries QEMU needs are missing on the ESP-IDF nodes)
set -u
S=/shared/home/hpc/ratos-esp
mkdir -p "$W/out"
rm -f "$W/out/smoke.log"   # a run that exits before run_qemu.sh truncates the log must not leave an earlier run's KC_PROBE line behind
export QEMU_EFUSE=$S/kc/qemu-efuse.bin   # version and ldd only; run_qemu.sh makes its own copy per run
. "$W/src/qemu-env.sh"   # Q = the bin directory of the one package every run uses (the 9.0.0 package also sits in the install tree: never search it)
bin=$Q/qemu-system-xtensa
[ -x "$bin" ] || { echo "QEMU_BIN none ($bin)"; exit 1; }
echo "QEMU_BIN $bin"
echo "QEMU_VERSION $("$bin" --version 2>&1 | head -n 1)"
# the PSRAM device of the 8 MB octal PSRAM (qemu-env.sh): its two properties
echo "QEMU_PSRAM_PROPS $("$bin" -M esp32s3 -device ssi_psram,help 2>&1 | sed -n 's/^ *\(is_octal\|size_mbytes\)=.*/\1/p' | tr '\n' ' ' | sed 's/ $//')"
ldd "$bin" | sed 's/^/QEMU_LDD /'
miss=$(ldd "$bin" | awk '/not found/ {print $1}' | tr '\n' ' ' | sed 's/ $//')
echo "QEMU_LDD_MISSING ${miss:-none}"
[ -z "$miss" ] || exit 0
bash "$W/src/run_qemu.sh" "$IMG" "$W/out/smoke.log" 90 KC_PROBE
echo "QEMU_SMOKE_RC $?"
echo "QEMU_WARN count=$(grep -a -c warning "$W/out/smoke.log.qemu" 2> /dev/null || true) $(grep -a -m1 warning "$W/out/smoke.log.qemu" 2> /dev/null | cut -c1-140 || true)"
JOB
	job=$($KSSH "sbatch --parsable -p all -w mini-s -J ${GP}gch-qemu -c 2 --mem=1500 --time=00:10:00 --export=ALL,W=$W,IMG=$PROBE_IMG -o $W/smoke.out $W/smoke.sbatch")
	state=$(qemu_wait "$job")
	$KSSH "cat $W/smoke.out" > "$f" || true
	if [ "$state" != COMPLETED ]; then
		echo "qemu [FAIL: job $job ended ${state:-unknown}]"
		tail -n 15 "$f" | sed 's/^/    /' >&2
		return 1
	fi
	ver=$(sed -n 's/^QEMU_VERSION //p' "$f" | head -n 1)
	miss=$(sed -n 's/^QEMU_LDD_MISSING //p' "$f" | head -n 1)
	if [ -z "$ver" ]; then echo "qemu version [FAIL: no version line in the job output]"; return 1; fi
	if [ "$ver" != "$QEMU_VERSION_WANT" ]; then
		echo "qemu version $ver [FAIL: qemu: version is '$ver', want '$QEMU_VERSION_WANT' (qemu-env.sh QEMU_PKG)]"
		return 1
	fi
	props=$(sed -n 's/^QEMU_PSRAM_PROPS //p' "$f" | head -n 1)
	case " $props " in
		*" is_octal "*) ;;
		*) echo "qemu version $ver [FAIL: qemu: device ssi_psram lacks is_octal and size_mbytes (properties seen: ${props:-none})]"; return 1 ;;
	esac
	case " $props " in
		*" size_mbytes "*) ;;
		*) echo "qemu version $ver [FAIL: qemu: device ssi_psram lacks is_octal and size_mbytes (properties seen: ${props:-none})]"; return 1 ;;
	esac
	echo "qemu version $ver ssi_psram is_octal size_mbytes [ok]"
	if [ "$miss" = none ]; then
		echo "qemu ldd missing=<none> [ok]"
	else
		echo "qemu ldd missing=${miss:-unknown} [FAIL: qemu: missing ${miss:-unknown}]"
		return 1
	fi
	$KSSH "cat $W/out/smoke.log" > "$CH/qemu-smoke.log" 2> /dev/null || : > "$CH/qemu-smoke.log"
	rc=$(sed -n 's/^QEMU_SMOKE_RC //p' "$f" | head -n 1)
	if [ "$rc" != 0 ]; then
		echo "qemu smoke KC_PROBE [FAIL: QEMU_SMOKE_RC ${rc:-missing}, not 0 ($(wc -c < "$CH/qemu-smoke.log" | tr -d ' ') bytes in CH/qemu-smoke.log)]"
		return 1
	fi
	line=$(command grep -a '^KC_PROBE msgs=' "$CH/qemu-smoke.log" | head -n 1 || true)
	a=$(printf '%s\n' "$line" | sed -n 's/.* add=\([0-9][0-9]*\).*/\1/p')
	m=$(printf '%s\n' "$line" | sed -n 's/.* mul=\([0-9][0-9]*\).*/\1/p')
	if [ -z "$line" ]; then
		echo "qemu smoke KC_PROBE [FAIL: no KC_PROBE line in CH/qemu-smoke.log ($(wc -c < "$CH/qemu-smoke.log" | tr -d ' ') bytes, $(sed -n 's/^QEMU_SMOKE_RC //p' "$f") rc)]"
		return 1
	fi
	qw=$(sed -n 's/^QEMU_WARN count=\([0-9]*\).*/\1/p' "$f" | head -n 1)
	if [ "${qw:-x}" != 0 ]; then
		echo "qemu smoke KC_PROBE [FAIL: QEMU printed ${qw:-an unknown number of} warning line(s), a -global of qemu-env.sh took no effect: $(sed -n 's/^QEMU_WARN count=[0-9]* //p' "$f" | head -n 1)]"
		return 1
	fi
	if [ "${a:-0}" -gt 0 ] && [ "${m:-0}" -gt 0 ]; then
		echo "qemu smoke KC_PROBE add=$a mul=$m [ok]"
	else
		echo "qemu smoke KC_PROBE add=${a:-?} mul=${m:-?} [FAIL: counters not above zero]"
		return 1
	fi
}


# ---- chip image (Task P10.6) ----
GCH_QEMU_DEFAULT=w1,m01,m02,m03,m04,m05
IMG_BYTES=4194304
IMG_APP_MAX=1048576

# qemu_set_ids: the members of the QEMU set (KC_GCH_QEMU, default w1,m01,m02,m03,m04,m05; kc_gate.sh drops the variable outside tests), one per line
qemu_set_ids() {
	printf '%s\n' "${KC_GCH_QEMU:-$GCH_QEMU_DEFAULT}" | tr ',' '\n' | sed '/^$/d'
}

# image_default_ids: the five D2 ids plus the members of the QEMU set that have a pack in CH, one per line (the list KP run of Task P10.7 uses too)
image_default_ids() {
	local id
	for id in $D2_IDS $(qemu_set_ids); do
		[ -f "$CH/$id.kcp1" ] && echo "$id"
	done
	return 0
}

# image [--scenarios a,b,...]: one image per scenario, built on jogewindows by build_idf.sbatch, kept on the cluster in
# $KW/${GP}gch-img/out/<id>.bin (4 MiB each, never fetched). Before the build, every out/*.bin whose scenario is neither in the default
# list (the D2 ids and the whole QEMU set, whether or not a pack exists yet) nor named by --scenarios is removed. Prints, per scenario
#   image <id> build ok [ok]                          idf.py set-target, build and merge-bin succeeded
#   image <id> wrap symbols 20 [ok]                   nm of the ELF shows the 20 __wrap___ functions (FAIL text lists the missing names)
#   image <id> rom __adddf3 0x40002184 [ok]           the map file puts __adddf3 at the ROM address
#   image <id> bytes 4194304 [ok]                     merged image padded with 0xFF
#   image <id> app <n> bytes < 1048576 [ok]           the app binary fits one OTA-sized slot
# and the job's elapsed time. Returns 1 on any FAIL.
image() {
	local scen="" W=$KW/${GP}gch-img id ids="" keep="" f=$LOGD/image.out job state el bad=0 n miss rom app bytes rc secs
	local files=() want=20
	while [ $# -gt 0 ]; do
		case $1 in
			--scenarios) [ $# -ge 2 ] || { echo "image: --scenarios needs a list" >&2; return 2; }; scen=$2; shift 2 ;;
			*) echo "image: unknown argument $1" >&2; return 2 ;;
		esac
	done
	stage_chelper || return 1
	[ -f "$KT/main/main.c" ] || { echo "image: no main/main.c"; return 1; }
	if [ -z "$scen" ]; then
		ids=$(image_default_ids | tr '\n' ' ')
	else
		ids=$(printf '%s' "$scen" | tr ',' ' ')
	fi
	ids=$(printf '%s' "$ids" | sed 's/ *$//')
	[ -n "$ids" ] || { echo "image: no pack in CH (run KP d2pack)"; return 1; }
	for id in $ids; do
		case $id in *[!A-Za-z0-9_]*) echo "image: bad scenario id $id" >&2; return 2 ;; esac
		[ -f "$CH/$id.kcp1" ] || { echo "image: no pack CH/$id.kcp1"; return 1; }
		files+=("$CH/$id.kcp1")
	done
	keep="$D2_IDS $(qemu_set_ids | tr '\n' ' ') $ids"
	mkdir -p "$LOGD"
	$KSSH "bash -s" <<REMOTE || { echo "image [FAIL: ssh jogelab failed]"; return 1; }
set -e
mkdir -p $W/out
rm -rf $W/packs $W/tree $W/img.out
mkdir -p $W/packs $W/tree/host/third_party $W/tree/host/test/kc/out
for f in $W/out/*.bin; do
	[ -e "\$f" ] || continue
	n=\$(basename "\$f" .bin)
	case " $keep " in *" \$n "*) ;; *) rm -f "\$f" ;; esac
done
printf '%s\n' $ids > $W/scenarios
REMOTE
	rsync -a --delete -e "ssh -o BatchMode=yes" --exclude 'build*/' --exclude 'managed_components/' "$KT/" "jogelab:$W/src/"
	rsync -a -e "ssh -o BatchMode=yes" "${files[@]}" "jogelab:$W/packs/"
	if [ -f "$HOST/third_party/klipper_chelper/itersolve.c" ]; then
		rsync -a --delete -e "ssh -o BatchMode=yes" "$HOST/third_party/klipper_chelper/" "jogelab:$W/tree/host/third_party/klipper_chelper/"
	else
		rsync -a --delete -e "ssh -o BatchMode=yes" "$HOST/test/kc/out/p10-chelper/" "jogelab:$W/tree/host/test/kc/out/p10-chelper/"
	fi
	job=$($KSSH "sbatch --parsable -p fast -w jogewindows -J ${GP}gch-img -c 8 --mem=6000 --time=00:30:00 --export=ALL,W=$W,GP=$GP -o $W/img.out $W/src/build_idf.sbatch")
	echo "image: job $job submitted for: $ids"
	state=$(qemu_wait "$job")
	$KSSH "cat $W/img.out" > "$f" || true
	el=$($KSSH "sacct -j $job -X -n -o Elapsed | tr -d ' '" || true)
	if [ "$state" != COMPLETED ]; then
		echo "image [FAIL: job $job ended ${state:-unknown}]"
		tail -n 15 "$f" | sed 's/^/    /' >&2
		return 1
	fi
	if ! command grep -q '^IMG-DONE' "$f"; then echo "image [FAIL: no IMG-DONE line in the output of job $job]"; return 1; fi
	for id in $ids; do
		rc=$(sed -n "s/^IMG $id build rc=\\([0-9-]*\\) secs=.*/\\1/p" "$f" | head -n 1)
		secs=$(sed -n "s/^IMG $id build rc=[0-9-]* secs=\\([0-9]*\\).*/\\1/p" "$f" | head -n 1)
		if [ -z "$rc" ]; then
			bad=$((bad + 1)); echo "image $id build [FAIL: no result line for $id in the job output]"; continue
		elif [ "$rc" != 0 ]; then
			bad=$((bad + 1)); echo "image $id build [FAIL: idf.py failed (exit $rc), log in $f]"
			sed -n "/^BUILD-LOG $id\$/,/^BUILD-LOG-END $id\$/p" "$f" | sed 's/^/    /' >&2
			continue
		fi
		echo "image $id build ok [ok] (${secs:-?} s)"
		n=$(sed -n "s/^IMG $id wrap count=\\([0-9]*\\) missing=.*/\\1/p" "$f" | head -n 1)
		miss=$(sed -n "s/^IMG $id wrap count=[0-9]* missing=\\(.*\\)/\\1/p" "$f" | head -n 1)
		if [ "${n:-}" = "$want" ]; then
			echo "image $id wrap symbols $n [ok]"
		else
			bad=$((bad + 1)); echo "image $id wrap symbols ${n:-?} [FAIL: want $want __wrap___ functions, missing ${miss:-unknown}]"
		fi
		rom=$(sed -n "s/^IMG $id rom __adddf3=\\(.*\\)/\\1/p" "$f" | head -n 1)
		if [ "$rom" = 0x40002184 ]; then
			echo "image $id rom __adddf3 $rom [ok]"
		else
			bad=$((bad + 1)); echo "image $id rom __adddf3 [FAIL: map has __adddf3 at ${rom:-nothing}, want 0x40002184]"
		fi
		bytes=$(sed -n "s/^IMG $id bytes=\\([0-9]*\\)/\\1/p" "$f" | head -n 1)
		if [ "$bytes" = "$IMG_BYTES" ]; then
			echo "image $id bytes $bytes [ok]"
		else
			bad=$((bad + 1)); echo "image $id bytes [FAIL: ${bytes:-no} bytes, want $IMG_BYTES]"
		fi
		app=$(sed -n "s/^IMG $id app=\\([0-9]*\\)/\\1/p" "$f" | head -n 1)
		if [ -n "$app" ] && [ "$app" -lt "$IMG_APP_MAX" ]; then
			echo "image $id app $app bytes < $IMG_APP_MAX [ok]"
		else
			bad=$((bad + 1)); echo "image $id app [FAIL: app binary ${app:-missing} bytes, want < $IMG_APP_MAX]"
		fi
	done
	echo "image job $job elapsed ${el:-?} for $(printf '%s' "$ids" | wc -w | tr -d ' ') images (out: $W/out) [ok]"
	[ "$bad" -eq 0 ]
}


# ---- QEMU runs, identity check, operation counts (Task P10.7) ----
EXPECTED=$CH/expected-x86_64.digest
QEMU_TMO_DEFAULT=2400
STACK_BYTES=8192
STACK_MIN_FREE=1024

# parse_stage_args <command name> <args...>: the options of run, identity and ops: --scenarios a,b,... (default: the list of image) and,
# for ops, --branch (pre-merge: a missing W1 tape or M tape is a "partial:" line instead of a FAIL). Sets SCEN and OPT_BRANCH.
parse_stage_args() {
	local cmd=$1
	shift
	SCEN=""
	OPT_BRANCH=0
	while [ $# -gt 0 ]; do
		case $1 in
			--scenarios) [ $# -ge 2 ] || { echo "$cmd: --scenarios needs a list" >&2; return 2; }; SCEN=$2; shift 2 ;;
			--branch) OPT_BRANCH=1; shift ;;
			*) echo "$cmd: unknown argument $1" >&2; return 2 ;;
		esac
	done
	case $SCEN in *[!A-Za-z0-9_,]*) echo "$cmd: bad scenario list $SCEN" >&2; return 2 ;; esac
	return 0
}

# stage_ids: the scenarios of the stage, one per line: --scenarios, else the five D2 ids plus the QEMU-set members with a pack in CH
stage_ids() {
	if [ -n "$SCEN" ]; then
		printf '%s\n' "$SCEN" | tr ',' '\n' | sed '/^$/d'
	else
		image_default_ids
	fi
}

# run: one QEMU run per scenario of the list, every job on mini-s (-p all -w mini-s, --mem=1200: the node offers about 2500 MB to
# Slurm), at most 2 at once: scenario i starts only after scenario i-2 ended (--dependency=afterany), whatever its state. The image is
# $KW/${GP}gch-img/out/<id>.bin (KP image). Each job runs run_qemu.sh with the done pattern KC_P10_RESULTS and KC_P10_QEMU_TIMEOUT
# (default 2400 s), sbatch --time=01:00:00; CH/qemu-<id>.log comes back. Table lines per scenario:
#   run <id> qemu rc=0 (<n> s) [ok]               run_qemu.sh exit 0, KC_P10_START, KC_P10_RESULTS rc=0, one boot banner and reset
#                                                 reason, exactly as many digest lines as the PC run has cases, no errorf line
#   run <id> [FAIL: <id> run: <what is missing>]  a timeout (exit 124), a boot loop, a missing line, an errorf line
#   run <id> stack free=<n> used=<8192-n> [ok]    KC_P10_STACK hwm_bytes (the minimum free stack); FAIL below 1024 bytes free
#   run <id> psram Found 8MB PSRAM device, Speed: 80MHz, SPI SRAM memory test OK [ok]   (+ an [info] line when the emulated chip prints its MSPI timing fall-back)
#   run <id> heap internal_min_free=<n> spiram_min_free=<n> spiram_total=<n> spiram_peak_used=<n> [ok]   KC_P10_HEAP; FAIL when spiram_total or spiram_min_free is 0
#   (a PSRAM init failure line in the boot log, or no "Found 8MB PSRAM device" line, is [FAIL: <id> run: PSRAM init failed (...)] / [FAIL: <id> run: no 'Found 8MB PSRAM device' line ...])
#   run <id> probe [ok] / [info: ...]             KC_P10_PROBE start, "trdispatch probe ok", KC_P10_DONE rc=0 (not a failure if absent)
#   run <id> trdispatch rows ...                  the trdispatch_mcu_setup, trdispatch_start, trdispatch_stop rows the replay executed (Q14)
#   run d2_0 ops ...                              axis X steps=88000, adddf3 > 0, muldf3 > 0, ops-note shaper=no
# Before the jobs, CH/qemu-<id>.log of every scenario of the list is removed (a log of an earlier run never stands for this one).
run_check() {
	local id=$1 state=$2 secs=$3 rc=$4 qw=${5:-} qwt=${6:-} f exp got banners rsts panic hwm line a m steps note rows psram_err hline hi hs ht
	f=$LOGD/qemu-$id.clean   # (a separate statement: in one `local` line $id would still be the caller's)
	tr -d '\r' < "$CH/qemu-$id.log" > "$f" 2> /dev/null || : > "$f"
	exp=$(command grep -c "^digest scenario=$id " "$EXPECTED" 2> /dev/null || true)
	got=$(command grep -a -c "^digest scenario=$id " "$f" || true)
	banners=$(command grep -a -c '^ESP-ROM:' "$f" || true)
	rsts=$(command grep -a -c '^rst:0x' "$f" || true)
	panic=$(command grep -a -c -E 'Rebooting\.\.\.|Guru Meditation|abort\(\) was called|[Ww]atchdog|wdt timeout' "$f" || true)
	psram_err=$(command grep -a -m1 -E 'PSRAM ID read error|PSRAM enabled but initialization failed|Failed to init external RAM|SPI SRAM memory test fail|External RAM could not be added|No enough psram' "$f" | cut -c1-120 || true)
	if [ "$state" != COMPLETED ]; then
		echo "run $id [FAIL: $id run: job ended ${state:-unknown}]"; return 1
	elif [ -n "$psram_err" ]; then
		echo "run $id [FAIL: $id run: PSRAM init failed ($psram_err)]"; return 1
	elif [ "$rc" = 124 ]; then
		echo "run $id [FAIL: $id run: timeout (run_qemu.sh exit 124 after ${secs:-?} s, KC_P10_RESULTS not seen)]"; return 1
	elif [ "$rc" = 125 ]; then
		echo "run $id [FAIL: $id run: boot loop (run_qemu.sh exit 125 after ${secs:-?} s, ${banners:-0} boot banners, ${rsts:-0} reset reasons; first panic: $(command grep -a -m1 -E 'Guru Meditation|abort\(\)|wdt timeout' "$f" | cut -c1-100 || true))]"; return 1
	elif [ "$rc" != 0 ]; then
		echo "run $id [FAIL: $id run: run_qemu.sh exit ${rc:-missing}]"; return 1
	elif [ "${banners:-0}" != 1 ] || [ "${rsts:-0}" != 1 ] || [ "${panic:-0}" != 0 ]; then
		echo "run $id [FAIL: $id run: boot loop or reset (${banners:-0} boot banners, ${rsts:-0} reset reasons, ${panic:-0} panic or watchdog lines)]"; return 1
	elif ! command grep -aq 'esp_psram: Found 8MB PSRAM device' "$f"; then
		echo "run $id [FAIL: $id run: no 'Found 8MB PSRAM device' line in the boot log (PSRAM not initialised)]"; return 1
	elif ! command grep -aq 'SPI SRAM memory test OK' "$f"; then
		echo "run $id [FAIL: $id run: no 'SPI SRAM memory test OK' line in the boot log (the PSRAM memory test was not reported)]"; return 1
	elif ! command grep -aq '^KC_P10_START ' "$f"; then
		echo "run $id [FAIL: $id run: no KC_P10_START line]"; return 1
	elif ! command grep -aq '^KC_P10_RESULTS rc=0' "$f"; then
		echo "run $id [FAIL: $id run: no KC_P10_RESULTS rc=0 line ($(command grep -a '^KC_P10_RESULTS' "$f" | head -n 1 || true))]"; return 1
	elif [ "${exp:-0}" = 0 ]; then
		echo "run $id [FAIL: $id run: no digest line in the PC run to count the cases against (run KP pc)]"; return 1
	elif [ "${got:-0}" != "$exp" ]; then
		echo "run $id [FAIL: $id run: $got digest lines, the pack has $exp cases]"; return 1
	elif command grep -aq '^errorf ' "$f"; then
		echo "run $id [FAIL: $id run: $(command grep -a '^errorf ' "$f" | head -n 1)]"; return 1
	elif [ -z "$qw" ]; then
		echo "run $id [FAIL: $id run: no QEMU_WARN line in the job output]"; return 1
	elif [ "$qw" != 0 ]; then
		echo "run $id [FAIL: $id run: QEMU printed $qw warning line(s), a -global of qemu-env.sh took no effect: $qwt]"; return 1
	fi
	echo "run $id qemu rc=0 (${secs:-?} s) [ok]"
	# the PSRAM of the boot log (the Found line and the memory test line are required above); the MSPI timing fall-back message is reported, not judged
	hline=$(command grep -a -m1 'esp_psram: Speed:' "$f" | sed 's/^.*esp_psram: //' || true)
	echo "run $id psram Found 8MB PSRAM device, ${hline:-Speed: ?}, SPI SRAM memory test OK [ok]"
	if command grep -aq 'MSPI Timing: tuning fail' "$f"; then
		echo "run $id psram [info: 'MSPI Timing: tuning fail, best point is fallen back' is printed by the emulated chip (no real PSRAM timing in QEMU); the memory test passed and the run is fine]"
	fi
	hwm=$(sed -n 's/^KC_P10_STACK hwm_bytes=\([0-9][0-9]*\).*/\1/p' "$f" | head -n 1)
	if [ -z "$hwm" ]; then
		echo "run $id stack [FAIL: $id run: no KC_P10_STACK line]"; return 1
	elif [ "$hwm" -lt "$STACK_MIN_FREE" ]; then
		echo "run $id stack [FAIL: $id run: only $hwm of $STACK_BYTES stack bytes stay free, want >= $STACK_MIN_FREE]"; return 1
	fi
	echo "run $id stack free=$hwm used=$((STACK_BYTES - hwm)) [ok]"
	# the heap line: the image must see its PSRAM (spiram_total > 0) and the run must not have used all of it (spiram_min_free > 0)
	hline=$(command grep -a '^KC_P10_HEAP ' "$f" | head -n 1 || true)
	hi=$(printf '%s\n' "$hline" | sed -n 's/.* internal_min_free=\([0-9][0-9]*\).*/\1/p')
	hs=$(printf '%s\n' "$hline" | sed -n 's/.* spiram_min_free=\([0-9][0-9]*\).*/\1/p')
	ht=$(printf '%s\n' "$hline" | sed -n 's/.* spiram_total=\([0-9][0-9]*\).*/\1/p')
	if [ -z "$hi" ] || [ -z "$hs" ] || [ -z "$ht" ]; then
		echo "run $id heap [FAIL: $id run: no complete KC_P10_HEAP line (${hline:-missing})]"; return 1
	elif [ "$ht" -le 0 ] || [ "$hs" -le 0 ]; then
		echo "run $id heap [FAIL: $id run: KC_P10_HEAP has spiram_total=$ht spiram_min_free=$hs, want both above 0 (PSRAM missing from the heap or used up)]"; return 1
	fi
	echo "run $id heap internal_min_free=$hi spiram_min_free=$hs spiram_total=$ht spiram_peak_used=$((ht - hs)) [ok]"
	if command grep -aq '^KC_P10_PROBE start' "$f" && command grep -aq '^trdispatch probe ok' "$f" && command grep -aq '^KC_P10_DONE rc=0' "$f"; then
		echo "run $id probe trdispatch probe ok, KC_P10_DONE rc=0 [ok]"
	else
		echo "run $id probe [info: the trdispatch probe crashed or did not return]"
	fi
	rows=$(sed -n "s/^trdispatch-rows scenario=$id //p" "$f" | head -n 1)
	if [ -n "$rows" ]; then
		echo "run $id trdispatch rows $rows rc=0 [ok]"
	else
		echo "run $id trdispatch rows [FAIL: $id run: no trdispatch-rows line]"; return 1
	fi
	if [ "$id" = d2_0 ]; then
		line=$(command grep -a '^ops scenario=d2_0 axis=X ' "$f" | head -n 1 || true)
		steps=$(printf '%s\n' "$line" | sed -n 's/.* steps=\([0-9]*\) .*/\1/p')
		a=$(printf '%s\n' "$line" | sed -n 's/.* adddf3=\([0-9]*\) .*/\1/p')
		m=$(printf '%s\n' "$line" | sed -n 's/.* muldf3=\([0-9]*\) .*/\1/p')
		note=$(command grep -a '^ops-note scenario=d2_0 ' "$f" | head -n 1 || true)
		if [ "$steps" = 88000 ] && [ "${a:-0}" -gt 0 ] && [ "${m:-0}" -gt 0 ] && [ "$note" = "ops-note scenario=d2_0 shaper=no" ]; then
			echo "run d2_0 ops axis=X steps=88000 adddf3=$a muldf3=$m shaper=no [ok]"
		else
			echo "run d2_0 ops [FAIL: d2_0 run: ops line is '${line:-missing}' and '${note:-no ops-note}', want axis=X steps=88000, adddf3 > 0, muldf3 > 0, shaper=no]"
			return 1
		fi
	fi
	return 0
}

run() {
	local ids id W=$KW/${GP}gch-run tmo=${KC_P10_QEMU_TIMEOUT:-$QEMU_TMO_DEFAULT} bad=0 n=0 jid dep csv state secs rc
	local sub=() subids=() out qw qwt
	parse_stage_args run "$@" || return 2
	ids=$(stage_ids | tr '\n' ' ')
	[ -n "${ids// /}" ] || { echo "run: no pack in CH (run KP d2pack)"; return 1; }
	case $tmo in ''|*[!0-9]*) echo "run: KC_P10_QEMU_TIMEOUT must be a number of seconds" >&2; return 2 ;; esac
	mkdir -p "$LOGD" "$CH"
	for id in $ids; do rm -f "${CH:?}/qemu-$id.log"; done
	qemu_sync "$W"
	$KSSH "cat > $W/run_one.sbatch" <<'JOB'
#!/bin/bash
# one QEMU run of one chip image on mini-s; W, ID, IMG and TMO are exported by the submit (kc_p10_cluster.sh run)
set -u
mkdir -p "$W/out"
rm -f "$W/out/qemu-$ID.log" "$W/out/qemu-$ID.log.img" "$W/out/qemu-$ID.log.efuse" "$W/out/qemu-$ID.log.qemu"
T0=$(date +%s)
bash "$W/src/run_qemu.sh" "$IMG" "$W/out/qemu-$ID.log" "$TMO" KC_P10_RESULTS
rc=$?
echo "QEMU_RUN $ID rc=$rc secs=$(( $(date +%s) - T0 ))"
# QEMU's own stderr (<log>.qemu): a "warning:" line, for example "global ... has invalid class name", means a -global of qemu-env.sh took no effect
echo "QEMU_WARN $ID count=$(grep -a -c 'warning' "$W/out/qemu-$ID.log.qemu" 2> /dev/null || true) $(grep -a -m1 'warning' "$W/out/qemu-$ID.log.qemu" 2> /dev/null | cut -c1-140 || true)"
rm -f "$W/out/qemu-$ID.log.img"   # the padded copy of the 4 MiB image
JOB
	for id in $ids; do
		if ! $KSSH "test -f $KW/${GP}gch-img/out/$id.bin"; then
			bad=$((bad + 1)); echo "run $id [FAIL: $id run: no image $id.bin on the cluster (run KP image)]"; continue
		fi
		dep=""
		[ "$n" -ge 2 ] && dep="--dependency=afterany:${sub[$((n - 2))]}"
		jid=$($KSSH "rm -f $W/out/slurm-$id.out; sbatch --parsable -p all -w mini-s -J ${GP}gch-run-$id -c 1 --mem=1200 --time=01:00:00 $dep --export=ALL,W=$W,ID=$id,IMG=$KW/${GP}gch-img/out/$id.bin,TMO=$tmo -o $W/out/slurm-$id.out $W/run_one.sbatch") \
			|| { bad=$((bad + 1)); echo "run $id [FAIL: $id run: sbatch failed]"; continue; }
		sub+=("$jid"); subids+=("$id"); n=$((n + 1))
		echo "run: job $jid for $id"
	done
	if [ "$n" -gt 0 ]; then
		csv=$(IFS=,; echo "${sub[*]}")
		$KSSH "while [ -n \"\$(squeue -h -j $csv 2> /dev/null)\" ]; do sleep 5; done"
	fi
	for ((n = 0; n < ${#sub[@]}; n++)); do
		id=${subids[$n]}; jid=${sub[$n]}
		state=$($KSSH "sacct -j $jid -X -n -o State | tr -d ' '")
		out=$LOGD/run-$id.job
		$KSSH "cat $W/out/slurm-$id.out" > "$out" 2> /dev/null || : > "$out"
		$KSSH "cat $W/out/qemu-$id.log" > "$CH/qemu-$id.log" 2> /dev/null || : > "$CH/qemu-$id.log"
		rc=$(sed -n "s/^QEMU_RUN $id rc=\\([0-9]*\\) secs=.*/\\1/p" "$out" | head -n 1)
		secs=$(sed -n "s/^QEMU_RUN $id rc=[0-9]* secs=\\([0-9]*\\).*/\\1/p" "$out" | head -n 1)
		qw=$(sed -n "s/^QEMU_WARN $id count=\\([0-9]*\\).*/\\1/p" "$out" | head -n 1)
		qwt=$(sed -n "s/^QEMU_WARN $id count=[0-9]* //p" "$out" | head -n 1)
		run_check "$id" "$state" "$secs" "$rc" "$qw" "$qwt" || bad=$((bad + 1))
	done
	[ "$bad" -eq 0 ]
}

# identity: the three hashes of every digest line and the D_ret of every rets line of CH/qemu-<id>.log against CH/expected-x86_64.digest
# (the PC run of KP pc). Per scenario of the list:
#   identity <id> D_pay D_full D_batch D_ret equal [ok]
#   identity <id> [FAIL: <id> <field> differs]       field is D_pay, D_full, D_batch or D_ret ("case lines" if only the case numbers differ)
#   identity <id> [FAIL: <id> no digest line]        the chip log has no digest or no rets line for it (an empty log must not pass a diff)
#   identity <id> [FAIL: <id> no expected line]      the expected file has none (a missing expected side must not pass either)
identity() {
	local ids id cc ce k bad=0 a b nd nr ed er
	parse_stage_args identity "$@" || return 2
	ids=$(stage_ids | tr '\n' ' ')
	[ -n "${ids// /}" ] || { echo "identity: no pack in CH (run KP d2pack)"; return 1; }
	for id in $ids; do
		cc=$(canon "$CH/qemu-$id.log" "$id")
		ce=$(canon "$EXPECTED" "$id")
		nd=$(printf '%s\n' "$cc" | command grep -c '^digest ' || true); nr=$(printf '%s\n' "$cc" | command grep -c '^rets ' || true)   # counts read to the end, never grep -q (Changes 79)
		ed=$(printf '%s\n' "$ce" | command grep -c '^digest ' || true); er=$(printf '%s\n' "$ce" | command grep -c '^rets ' || true)
		if ! [ "${nd:-0}" -gt 0 ] || ! [ "${nr:-0}" -gt 0 ]; then
			bad=$((bad + 1)); echo "identity $id [FAIL: $id no digest line]"
		elif ! [ "${ed:-0}" -gt 0 ] || ! [ "${er:-0}" -gt 0 ]; then
			bad=$((bad + 1)); echo "identity $id [FAIL: $id no expected line]"
		elif [ "$cc" = "$ce" ]; then
			echo "identity $id D_pay D_full D_batch D_ret equal [ok]"
		else
			k=""
			for a in D_pay D_full D_batch D_ret; do
				b=$(printf '%s\n' "$cc" | sed -n "s/.* $a=\\([^ ]*\\).*/\\1/p")
				if [ "$b" != "$(printf '%s\n' "$ce" | sed -n "s/.* $a=\\([^ ]*\\).*/\\1/p")" ]; then k=$a; break; fi
			done
			bad=$((bad + 1)); echo "identity $id [FAIL: $id ${k:-case lines} differs]"
		fi
	done
	[ "$bad" -eq 0 ]
}

# ops: ops_report.py parse over CH/qemu-<id>.log of the list (one cluster job through JP), writes CH/opcounts-<id>.json and prints its table
# ("opcounts <id> shaper=... [ok]", one "opcounts <id> axis=<A> ... per_step=<f.2> (SPEC 5.9 assumes ...) [ok]" line per axis seen).
# Then: every scenario of the list must have a file and total > 0 for every axis seen, else "opcounts <id> [FAIL: opcounts: no counts for
# <id>]". Without --branch (merged tree) w1 and at least one m<nn> must be in the list; with --branch a list without w1 prints
# "partial: needs P0 W1 tape" and one without any m<nn> "partial: needs P0 M tapes" (the gate passes these texts to kc_partial).
ops() {
	local ids id out f logs="" bad=0 bad_one haveW1=0 haveM=0 rows t mid
	local JP=${JOGELAB_PY:-/home/joseph/klipper-esp32-full/tools/jogelab-py.sh}
	parse_stage_args ops "$@" || return 2
	ids=$(stage_ids | tr '\n' ' ')
	[ -n "${ids// /}" ] || { echo "ops: no pack in CH (run KP d2pack)"; return 1; }
	mkdir -p "$LOGD" "$CH"
	out=$LOGD/ops.out
	for id in $ids; do
		rm -f "${CH:?}/opcounts-$id.json"
		logs="$logs host/test/kc/golden/chip/qemu-$id.log"
	done
	# the run string has no single quote: JP quotes it with printf %q
	(cd "$ROOT" && "$JP" --name "${GP}gch-ops" -- python3 host/tools/spikes/kc_timing/tools/ops_report.py parse $logs --out-dir host/test/kc/golden/chip) \
		> "$out" 2> "$out.err" || true
	command grep '^opcounts ' "$out" || true
	if ! command grep -q '^opcounts ' "$out"; then
		echo "opcounts [FAIL: job ${GP}gch-ops printed no opcounts line]"; tail -n 15 "$out.err" | sed 's/^/    /' >&2; return 1
	fi
	for id in $ids; do
		case $id in w1) haveW1=1 ;; m[0-9][0-9]) haveM=1 ;; esac
		f=$CH/opcounts-$id.json
		rows=$(command grep "^opcounts $id axis=" "$out" || true)
		bad_one=0
		if [ ! -f "$f" ] || [ -z "$rows" ]; then
			bad_one=1
		else
			while read -r t; do
				[ "${t:-0}" -gt 0 ] || bad_one=1
			done < <(printf '%s\n' "$rows" | sed -n 's/.* total=\([0-9][0-9]*\) .*/\1/p')
		fi
		if [ "$bad_one" = 1 ]; then
			bad=$((bad + 1)); echo "opcounts $id [FAIL: opcounts: no counts for $id]"
		fi
	done
	if [ "$haveW1" = 0 ]; then
		if [ "$OPT_BRANCH" = 1 ]; then echo "partial: needs P0 W1 tape"; else bad=$((bad + 1)); echo "opcounts w1 [FAIL: opcounts: no counts for w1]"; fi
	fi
	if [ "$haveM" = 0 ]; then
		if [ "$OPT_BRANCH" = 1 ]; then
			echo "partial: needs P0 M tapes"
		else
			mid=$(qemu_set_ids | command grep -E '^m[0-9][0-9]$' | head -n 1 || true)
			bad=$((bad + 1)); echo "opcounts ${mid:-m01} [FAIL: opcounts: no counts for ${mid:-m01}]"
		fi
	fi
	[ "$bad" -eq 0 ]
}

# ops-selftest: kc_p10_replay --selftest-ops (the operation counters of driver_core.c with a fake counter hook) on x86-64 and aarch64
ops_selftest() {
	local bad=0 node out
	mkdir -p "$LOGD"
	for node in jogewindows macstudio; do
		out=$LOGD/opstest-$node.out
		if jt "$node" "${GP}gch-opstest-${node}" kc_p10_replay './kc_p10_replay --selftest-ops' "$out" && command grep -q '^selftest-ops: ok ([0-9]* checks)$' "$out"; then
			echo "ops-selftest $node $(command grep '^selftest-ops: ok' "$out") [ok]"
		else
			bad=$((bad + 1)); echo "ops-selftest $node [FAIL: kc_p10_replay --selftest-ops did not end ok on $node]"
		fi
	done
	[ "$bad" -eq 0 ]
}

# The one reap of old shared job copies of this run (kc_reap_src of lib.sh): serial, before any subcommand starts a job; jt() reaps nothing.
kc_reap_src

case "${1:-}" in
	stage-chelper) stage_chelper ;;
	d2pack) d2pack ;;
	pc) pc ;;
	pack) pack ;;
	qemu) qemu ;;
	qemu-install) qemu_install ;;
	image) shift; image "$@" ;;
	run) shift; run "$@" ;;
	identity) shift; identity "$@" ;;
	ops) shift; ops "$@" ;;
	ops-selftest) ops_selftest ;;
	*)
		echo "$(basename "$0"): unknown subcommand ${1:-}" >&2
		echo "usage: $0 stage-chelper | d2pack | pc | pack | qemu | qemu-install | image [--scenarios a,b,...] | run [--scenarios a,b,...] | identity [--scenarios a,b,...] | ops [--branch] [--scenarios a,b,...] | ops-selftest" >&2
		exit 2
		;;
esac
