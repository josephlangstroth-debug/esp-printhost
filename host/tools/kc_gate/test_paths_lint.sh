#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# T0 self-test of the numerics-lint branch of kc_stage_paths (host/tools/kc_gate/lib.sh, contract 5.4 and amendment 45). Laptop: bash and git
# only, no cluster job: a stub jogelab-py.sh behaves like the real one (the job's output on stdout, the "jogelab python job" note and the
# "job <id>:<STATE>" trailer on stderr, the exit status of the job) and a throwaway git repository holds the stub guard and an empty
# numerics_lint.py, so the stage sees a clean tree and the lint file.
# Run: bash host/tools/kc_gate/test_paths_lint.sh        last line: paths lint tests: ok (7 checks)
set -u
ROOT=$(git rev-parse --show-toplevel) || exit 2
LIB=$ROOT/host/tools/kc_gate/lib.sh
[ -f "$LIB" ] || { echo "paths lint tests: FAIL: no $LIB" >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/kc-paths-lint-test.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
die() { echo "paths lint tests: FAIL: $*" >&2; exit 1; }
n=0
pass() { n=$((n + 1)); }

# the throwaway repository: a stub guard and an empty lint file, committed
R=$T/repo
mkdir -p "$R/host/tools/kc_num" "$T/tools" "$T/log"
printf '%s\n' '#!/bin/sh' 'echo "kc_check_paths: ok (10 checks, 2 stubs)"' > "$R/host/tools/kc_check_paths.sh"   # numerics_lint present, refs.sha256 absent: 3 - 0 - 1 stubs (GM16)
: > "$R/host/tools/kc_num/numerics_lint.py"
git -C "$R" init -q
git -C "$R" add -A
git -C "$R" -c user.name=kc-test -c user.email=kc-test@example.invalid commit -qm fixture

# the stub: STUB_MODE picks the behaviour; the arguments are recorded in $STUB_ARGS
cat > "$T/tools/jogelab-py.sh" <<'STUB'
#!/bin/sh
printf '%s\n' "$*" > "$STUB_ARGS"
echo "jogelab python job 7 (name stub, native on jogewindows, 4 cpus)" >&2
case $STUB_MODE in
	ok) echo "numerics_lint: ok (29 sites)"; echo "job 7:COMPLETED 00:00:03 0:0" >&2; exit 0 ;;
	unlisted) echo "numerics_lint: UNLISTED toolhead.py:46 int(x)"; echo "job 7:FAILED 00:00:03 1:0" >&2; exit 1 ;;
	silent) echo "job 7:COMPLETED 00:00:03 0:0" >&2; exit 0 ;;
	stderr_only) echo "numerics_lint: ok (29 sites)" >&2; echo "job 7:COMPLETED 00:00:03 0:0" >&2; exit 0 ;;
	okline_failed) echo "numerics_lint: ok (29 sites)"; echo "job 7:FAILED 00:00:03 1:0" >&2; exit 1 ;;
esac
STUB
chmod +x "$T/tools/jogelab-py.sh"

# stage <mode>: run kc_stage_paths in the repository the way the dispatcher does (sourced, DRY=0), keep its output in OUT
OUT=
stage() {
	OUT=$(cd "$R" && STUB_MODE=$1 STUB_ARGS=$T/args ROOT=$R TOOLS=$T/tools GP=s2-t0- LOG=$T/log DRY=0 BRANCH=0 bash -c ". '$LIB'; kc_stage_paths" 2>&1)
}
want() {  # <what> <fixed text that must be in OUT>
	printf '%s\n' "$OUT" | command grep -qF -- "$2" || { printf '%s\n' "$OUT" >&2; die "$1: output lacks '$2'"; }
}
refuse() {  # <what> <fixed text that must not be in OUT>
	printf '%s\n' "$OUT" | command grep -qF -- "$2" && { printf '%s\n' "$OUT" >&2; die "$1: output has '$2'"; }
	return 0
}

# 1: a clean lint run (stdout ends numerics_lint: ok, the trailer is on stderr) is ok, and the rest of the stage is ok too
stage ok
want "clean lint" "paths numerics_lint [ok]"
refuse "clean lint" "[FAIL"
want "clean lint" "paths clean tree [ok]"
want "clean lint" "paths kc_check_paths: ok (10 checks, 2 stubs) [ok]"
pass

# 2: the job is called with its own name, --no-back and the python -I command (no copy-back into the tree)
a=$(cat "$T/args")
[ "$a" = "--name s2-t0-paths-lint --no-back -- python3 -I host/tools/kc_num/numerics_lint.py" ] || die "stub called with '$a'"
pass

# 3: a failing lint (UNLISTED on stdout, exit 1) fails the stage and shows the lint line
stage unlisted
want "failing lint" "paths numerics_lint [FAIL: exit 1, last line: numerics_lint: UNLISTED toolhead.py:46 int(x)]"
want "failing lint" "numerics_lint: UNLISTED toolhead.py:46 int(x)"
pass

# 4: a lint job that prints nothing on stdout is not ok (the trailer on stderr must not be taken for the lint line)
stage silent
want "silent lint" "paths numerics_lint [FAIL"
refuse "silent lint" "paths numerics_lint [ok]"
pass

# 5: an ok line on stderr only, or an ok line with a failed job, is not ok
stage stderr_only
want "stderr-only ok line" "paths numerics_lint [FAIL"
stage okline_failed
want "failed job with an ok line" "paths numerics_lint [FAIL: exit 1"
pass

# 6: the dry run prints the same command (with --no-back) and runs nothing
OUT=$(cd "$R" && STUB_MODE=ok STUB_ARGS=$T/args2 ROOT=$R TOOLS=$T/tools GP=s2-t0- LOG=$T/log DRY=1 BRANCH=0 bash -c ". '$LIB'; kc_stage_paths" 2>&1)
want "dry run" "+ $T/tools/jogelab-py.sh --name s2-t0-paths-lint --no-back -- python3 -I host/tools/kc_num/numerics_lint.py"
[ ! -e "$T/args2" ] || die "the dry run called the stub"
pass

# 7 (GM16): the guard line must carry the exact stub count: 3 - [refs.sha256 exists] - [numerics_lint.py exists]. A stub guard that prints
# "1 stubs" while only the lint file exists (2 expected) fails the stage, so does one that prints "2 stubs" once refs.sha256 exists too (1 expected);
# with the right count in each state the guard line is ok
git_commit() { git -C "$R" add -A && git -C "$R" -c user.name=kc-test -c user.email=kc-test@example.invalid commit -qm "$1"; }
printf '%s\n' '#!/bin/sh' 'echo "kc_check_paths: ok (10 checks, 1 stubs)"' > "$R/host/tools/kc_check_paths.sh"
git_commit "stub count 1"
stage ok
want "wrong stub count (1, expected 2)" "paths kc_check_paths [FAIL"
refuse "wrong stub count (1, expected 2)" "paths kc_check_paths: ok"
mkdir -p "$R/host/test/kc"
: > "$R/host/test/kc/refs.sha256"
git_commit "refs.sha256 present"
stage ok
want "refs.sha256 present, 1 stubs" "paths kc_check_paths: ok (10 checks, 1 stubs) [ok]"
refuse "refs.sha256 present, 1 stubs" "[FAIL"
printf '%s\n' '#!/bin/sh' 'echo "kc_check_paths: ok (10 checks, 2 stubs)"' > "$R/host/tools/kc_check_paths.sh"
git_commit "stub count 2"
stage ok
want "refs.sha256 present, 2 stubs" "paths kc_check_paths [FAIL"
pass

[ "$n" -eq 7 ] || die "ran $n checks, want 7"
echo "paths lint tests: ok ($n checks)"
