#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Laptop driver of the P10 chip check (rsync, ssh, sbatch, poll; nothing is compiled or run here). Subcommands are added by the P10 tasks.
#
#   kc_p10_cluster.sh stage-chelper   make the chelper directory the PC build reads
#   kc_p10_cluster.sh d2pack          the ten D2 packs (five scenarios, expire and keep flavour) into CH
#   kc_p10_cluster.sh pc              replay every pack of CH on x86-64 and aarch64, write the expected digests, run the D2 checks
#   kc_p10_cluster.sh pack            pack every host/test/kc/tape/*.tape.jsonl into CH/<id>.kcp1 (pack_tape.py on the cluster)
#   kc_p10_cluster.sh qemu            check that Espressif QEMU is installed (never downloads), print version and ldd, boot-smoke the probe image (job on mini-s)
#   kc_p10_cluster.sh qemu-install    install Espressif QEMU on jogewindows (the one download of the track: only after Joseph's yes)
#   kc_p10_cluster.sh image [--scenarios d2_0,d2_1,...]   build one chip image per scenario with the soft-double counters (job on jogewindows, images stay on the cluster)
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
jt() {
	local node=$1 name=$2 target=$3 cmd=$4 out=$5 cpus mem rc=0
	case $cmd in *\'*) echo "jt $name: single quote in the run string" >&2; return 2 ;; esac
	case $node in
		jogewindows) cpus=8; mem=9000 ;;
		macstudio) cpus=5; mem=6000 ;;
		jogelab-vm) cpus=4; mem=3000 ;;
		*) echo "jt $name: unknown node $node" >&2; return 2 ;;
	esac
	mkdir -p "$LOGD"
	JOGELAB_NODE=$node JOGELAB_CPUS=$cpus JOGELAB_MEM=$mem "$HOST/tools/jogelab-test.sh" --name "$name" --target "$target" --run "$cmd" \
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
	grep -E "^(digest|rets) scenario=$2 " "$1" | sed -E \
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
	local id n all=1 fails=0 names="" f c1 c2 rc1=0 rc2=0 p1 p2 run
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
		if ! printf '%s\n' "$c1" | grep -q '^digest ' || ! printf '%s\n' "$c1" | grep -q '^rets '; then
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
PROBE_IMG=${KC_PROBE_IMG:-$KS/s2p/f5/out/kc_timing_probe_build/merged.bin}   # KC_PROBE_IMG overrides the image (the missing-image negative check)

# qemu_bin: the qemu-system-xtensa under IDF_TOOLS_PATH/tools/qemu-xtensa, or nothing. Never downloads. Returns 1 if the cluster is unreachable.
qemu_bin() {
	$KSSH "find $QEMU_ROOT -name qemu-system-xtensa -type f -perm -u+x 2> /dev/null | head -n 1; true"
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
	echo "qemu-install [ok]"
}

# qemu: every job that STARTS QEMU runs on node mini-s (-p all -w mini-s, at most 2 at once: it is a 4-core box that also serves live SDR
# services). The ESP-IDF nodes (jogewindows, jogelab-vm, beelink) lack libSDL2-2.0.so.0 and libslirp.so.0, so QEMU cannot start there;
# mini-s has every library. The install itself and the ESP-IDF image builds stay on jogewindows.
qemu() {
	local W=$KW/${GP}gch-qemu bin job state f ver miss line a m rc
	f=$LOGD/qemu.job
	mkdir -p "$LOGD" "$CH"
	bin=$(qemu_bin) || { echo "qemu [FAIL: ssh jogelab failed]"; return 1; }
	if [ -z "$bin" ]; then
		echo "qemu: not installed, run KP qemu-install after Joseph's yes"
		return 1
	fi
	qemu_sync "$W"
	$KSSH "cat > $W/smoke.sbatch" <<'JOB'
#!/bin/bash
# the boot smoke test of the probe image; W and IMG are exported by the submit. Runs on mini-s (see qemu(): the libraries QEMU needs are missing on the ESP-IDF nodes)
set -u
S=/shared/home/hpc/ratos-esp
bin=$(find "$S/idf/tools/tools/qemu-xtensa" -name qemu-system-xtensa -type f | head -n 1)
mkdir -p "$W/out"
rm -f "$W/out/smoke.log"   # a run that exits before run_qemu.sh truncates the log must not leave an earlier run's KC_PROBE line behind
[ -n "$bin" ] || { echo "QEMU_BIN none"; exit 1; }
echo "QEMU_BIN $bin"
export QEMU_EFUSE=$S/kc/qemu-efuse.bin   # version and ldd only; run_qemu.sh makes its own copy per run
. "$W/src/qemu-env.sh"
echo "QEMU_VERSION $(qemu-system-xtensa --version 2>&1 | head -n 1)"
ldd "$bin" | sed 's/^/QEMU_LDD /'
miss=$(ldd "$bin" | awk '/not found/ {print $1}' | tr '\n' ' ' | sed 's/ $//')
echo "QEMU_LDD_MISSING ${miss:-none}"
[ -z "$miss" ] || exit 0
bash "$W/src/run_qemu.sh" "$IMG" "$W/out/smoke.log" 90 KC_PROBE
echo "QEMU_SMOKE_RC $?"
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
	echo "qemu version $ver [ok]"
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

case "${1:-}" in
	stage-chelper) stage_chelper ;;
	d2pack) d2pack ;;
	pc) pc ;;
	pack) pack ;;
	qemu) qemu ;;
	qemu-install) qemu_install ;;
	image) shift; image "$@" ;;
	*)
		echo "$(basename "$0"): unknown subcommand ${1:-}" >&2
		echo "usage: $0 stage-chelper | d2pack | pc | pack | qemu | qemu-install | image [--scenarios a,b,...]" >&2
		exit 2
		;;
esac
