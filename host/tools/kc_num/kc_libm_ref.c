/* SPDX-License-Identifier: GPL-3.0-only
 * kc_libm_ref: the glibc libm reference of the numerics vectors (contract 4.7). Built and run inside the noble sandbox (glibc 2.39) by
 * run_ref.sh; it calls the node's own pow, exp and log and prints their results, so which variant runs (FMA or SSE2) is chosen by glibc's
 * ifunc selection: the default CPU selection is the FMA variant, GLIBC_TUNABLES=glibc.cpu.hwcaps=-AVX2,-FMA the SSE2 variant (run_ref.sh).
 * Compile flags: -O1 -fno-builtin -ffp-contract=off, and every argument goes through a volatile double, so the compiler can neither fold a
 * call nor change the arithmetic around it.
 *
 *   kc_libm_ref vec --fn pow|exp|log     stdin: one input per line (pow: "x y"; exp and log: "x"), each a hex float as C strtod reads it
 *                                        ("0x1.8p+1", "inf", "-inf", "nan"); stdout: one line per input, the IEEE-754 bit pattern of the
 *                                        result as 16 lowercase hex digits (a NaN keeps its sign bit, which float.hex() would drop)
 * Exit 0; 2 usage or a malformed input line.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int parse(const char **p, double *out) {
	char *end;
	*out = strtod(*p, &end);
	if (end == *p) return 0;
	*p = end;
	return 1;
}

int main(int argc, char **argv) {
	if (argc != 4 || strcmp(argv[1], "vec") != 0 || strcmp(argv[2], "--fn") != 0) {
		fprintf(stderr, "usage: kc_libm_ref vec --fn pow|exp|log < inputs\n");
		return 2;
	}
	int fn = !strcmp(argv[3], "pow") ? 0 : !strcmp(argv[3], "exp") ? 1 : !strcmp(argv[3], "log") ? 2 : -1;
	if (fn < 0) {
		fprintf(stderr, "kc_libm_ref: unknown function '%s'\n", argv[3]);
		return 2;
	}
	char line[256];
	long lineno = 0;
	while (fgets(line, sizeof line, stdin)) {
		lineno++;
		const char *p = line;
		volatile double x, y = 0;
		double v;
		if (!parse(&p, &v)) { fprintf(stderr, "kc_libm_ref: line %ld: no number\n", lineno); return 2; }
		x = v;
		if (fn == 0) {
			if (!parse(&p, &v)) { fprintf(stderr, "kc_libm_ref: line %ld: pow needs two numbers\n", lineno); return 2; }
			y = v;
		}
		double r = fn == 0 ? pow(x, y) : fn == 1 ? exp(x) : log(x);
		uint64_t u;
		memcpy(&u, &r, sizeof u);
		printf("%016llx\n", (unsigned long long)u);
	}
	return 0;
}
