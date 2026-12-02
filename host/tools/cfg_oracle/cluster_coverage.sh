#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Line coverage of src/cfg (gate G9). Runs on a cluster node inside the build job:
#   host/tools/jogelab-test.sh --name cfgcov --run 'sh $HOSTSRC/tools/cfg_oracle/cluster_coverage.sh'
# Configures ../cov with -DCFG_COVERAGE=ON (gcov instrumentation at -O0), builds cfg_tests and cfg_diff, runs both (cfg_tests, then
# `cfg_diff gate`), runs gcov on every object of src/cfg and prints one line per file and a total:
#   src/cfg lines executed: <p>% of <n>
# Needs the same inputs as the gate (vectors, chains, goldens, fuzz files, the RPK1 pack): the job copies host/ whole.
set -e
SRC=${HOSTSRC:?HOSTSRC is set by host/tools/jogelab-test.sh}
cmake -S "$SRC" -B ../cov -G Ninja -DCFG_COVERAGE=ON > ../cov.configure.log 2>&1 || { tail -20 ../cov.configure.log; exit 1; }
ninja -C ../cov cfg_tests cfg_diff > ../cov.build.log 2>&1 || { tail -30 ../cov.build.log; exit 1; }
find ../cov -name '*.gcda' -delete
../cov/cfg_tests | tail -2
../cov/cfg_diff gate "$SRC/test/cfg" || true
cd ../cov
for g in $(find . -path '*src/cfg/*' -name '*.gcda' | sort); do
	gcov -n "$g" 2>/dev/null
done > gcov.summary
awk '
	/^File / { f = $2; gsub(sprintf("%c", 39), "", f); keep = (f ~ /\/src\/cfg\/[A-Za-z0-9_]+\.cpp$/) }
	/^Lines executed:/ && keep {
		split($2, a, ":"); pct = a[2]; sub(/%/, "", pct)
		n = $4 + 0
		sub(/^.*\/src\/cfg\//, "src/cfg/", f)
		if (!(f in seen)) { seen[f] = 1; order[++k] = f; lines[f] = n; exec[f] = pct * n / 100 }
		keep = 0
	}
	END {
		for (i = 1; i <= k; i++) { f = order[i]; printf "%s: %.2f%% of %d\n", f, lines[f] ? 100 * exec[f] / lines[f] : 0, lines[f]; tot += lines[f]; ex += exec[f] }
		printf "src/cfg lines executed: %.2f%% of %d\n", tot ? 100 * ex / tot : 0, tot
	}' gcov.summary > cov.report
cat cov.report
# the lines never executed in every file below 90% (such a file gets tests named after its uncovered branches)
for g in $(find . -path '*src/cfg/*' -name '*.gcda' | sort); do
	gcov "$g" > /dev/null 2>&1 || true
done
for f in $(awk -F': ' '/^src\/cfg\/[a-z_0-9]+\.cpp: / { split($2, a, "%"); if (a[1] + 0 < 90) { sub(/^src\/cfg\//, "", $1); print $1 } }' cov.report); do
	echo "uncovered in $f:"
	awk -F: '$1 ~ /#####/ { n = $2 + 0; if (!(n in seen)) { seen[n] = 1; sub(/^[^:]*:[^:]*:/, ""); printf "  %d: %s\n", n, $0 } }' "$f.gcov"
done
