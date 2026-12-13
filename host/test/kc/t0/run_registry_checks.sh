#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# T0: asserts the five behaviours of the kc test registry on the executable given as argument 1 (kc_t0_tests).
# Run on the cluster: JT --target kc_tests --run "sh $HOSTSRC/test/kc/t0/run_registry_checks.sh ./kc_t0_tests"
exe=${1:-}
[ -n "$exe" ] || { echo "usage: run_registry_checks.sh <kc_t0_tests executable>" >&2; exit 2; }
[ -x "$exe" ] || { echo "registry checks: FAIL: $exe is not executable" >&2; exit 2; }
fail() { echo "registry checks: FAIL: $1" >&2; exit 1; }

# 1. plain run: exit 0, last line "<n> passed, 0 failed, 0 skipped"
out=$("$exe" 2>&1); rc=$?
[ "$rc" -eq 0 ] || { echo "$out" >&2; fail "plain run exits $rc, want 0"; }
printf '%s\n' "$out" | tail -n 1 | grep -Eq '^[0-9]+ passed, 0 failed, 0 skipped$' || { echo "$out" >&2; fail "plain run: bad last line"; }

# 2. --list names the tests
out=$("$exe" --list 2>&1); rc=$?
[ "$rc" -eq 0 ] || fail "--list exits $rc, want 0"
printf '%s\n' "$out" | grep -Fxq 't0_check_eq_ints_and_strings' || { echo "$out" >&2; fail "--list lacks t0_check_eq_ints_and_strings"; }

# 3. a filter that matches nothing: exit 2 and the message
out=$("$exe" nomatch_zz 2>&1); rc=$?
[ "$rc" -eq 2 ] || { echo "$out" >&2; fail "filter nomatch_zz exits $rc, want 2"; }
printf '%s\n' "$out" | grep -Fq "no test matches 'nomatch_zz'" || { echo "$out" >&2; fail "filter nomatch_zz: message missing"; }

# 4. a skip: exit 77 and the SKIP line
out=$(KCT_T0_DEMO=skip "$exe" t0_demo_skip 2>&1); rc=$?
[ "$rc" -eq 77 ] || { echo "$out" >&2; fail "demo skip exits $rc, want 77"; }
printf '%s\n' "$out" | grep -Fq 'SKIP t0_demo_skip: demo' || { echo "$out" >&2; fail "demo skip: SKIP line missing"; }

# 5. a bit-pattern failure: exit 1 and the hex float of negative zero in the output
out=$(KCT_T0_DEMO=fail "$exe" t0_demo_fail 2>&1); rc=$?
[ "$rc" -eq 1 ] || { echo "$out" >&2; fail "demo fail exits $rc, want 1"; }
printf '%s\n' "$out" | grep -Fq -- '-0x0p+0' || { echo "$out" >&2; fail "demo fail: -0x0p+0 missing"; }

echo "registry checks: ok (5)"
