/* SPDX-License-Identifier: GPL-3.0-only
 * kc_libm_ref: the glibc libm reference of the numerics vectors and streams (contract 4.7). Built and run inside the noble sandbox (glibc 2.39)
 * by run_ref.sh; it calls the node's own pow, exp, log, tan and acos and prints their results, so which variant runs (FMA or SSE2) is chosen by
 * glibc's ifunc selection: the default CPU selection is the FMA variant, GLIBC_TUNABLES=glibc.cpu.hwcaps=-AVX2,-FMA the SSE2 variant
 * (run_ref.sh). Compile flags: -O1 -fno-builtin -ffp-contract=off, and every argument goes through a volatile double, so the compiler can
 * neither fold a call nor change the arithmetic around it.
 *
 *   kc_libm_ref vec --fn pow|exp|log|tan|acos
 *                                        stdin: one input per line (pow: "x y"; the others: "x"), each a hex float as C strtod reads it
 *                                        ("0x1.8p+1", "inf", "-inf", "nan"); stdout: one line per input, the IEEE-754 bit pattern of the
 *                                        result as 16 lowercase hex digits (a NaN keeps its sign bit, which float.hex() would drop)
 *   kc_libm_ref stream --fn pow|exp|log|pow2|tan|acos --dist D0..D3 --seed S --n N
 *                                        no stdin; the inputs are the xorshift64* stream of contract 4.7 (the same generator as numstream.h
 *                                        and gen_streams.py: pow draws x, then y = 0.5 + u*3.0; pow2 is pow(x, 2.0); tan draws x; acos
 *                                        draws x, replaces an x with |x| > 1 by its frexp mantissa (same sign, magnitude in [0.5, 1)), then
 *                                        negates x when the low bit of one more next() is 1: the acos input rule of plan 3 NU.7, written
 *                                        identically in numstream.h); stdout: the N results
 *                                        as raw 8-byte little-endian bit patterns, with the stream rules of P1: every NaN is
 *                                        0x7ff8000000000000, and a pow2 of a finite input with a non-finite result is eight 0xff bytes.
 *                                        run_ref.sh hashes it in blocks through gen_streams.py hash-stdin.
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

static int fn_code(const char *name, int allow_pow2) {
	if (!strcmp(name, "pow")) return 0;
	if (!strcmp(name, "exp")) return 1;
	if (!strcmp(name, "log")) return 2;
	if (allow_pow2 && !strcmp(name, "pow2")) return 3;
	if (!strcmp(name, "tan")) return 4;
	if (!strcmp(name, "acos")) return 5;
	return -1;
}

/* the result of one unary function (exp, log, tan, acos; fn as fn_code returns it) */
static double unary(int fn, volatile double x) {
	switch (fn) {
	case 1: return exp(x);
	case 2: return log(x);
	case 4: return tan(x);
	default: return acos(x);
	}
}

static int vec_mode(const char *fnname) {
	int fn = fn_code(fnname, 0);
	if (fn < 0) {
		fprintf(stderr, "kc_libm_ref: unknown function '%s'\n", fnname);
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
		double r = fn == 0 ? pow(x, y) : unary(fn, x);
		uint64_t u;
		memcpy(&u, &r, sizeof u);
		printf("%016llx\n", (unsigned long long)u);
	}
	return 0;
}

/* xorshift64* of contract 4.7 */
static uint64_t xs_state;
static uint64_t xs_next(void) {
	xs_state ^= xs_state >> 12;
	xs_state ^= xs_state << 25;
	xs_state ^= xs_state >> 27;
	return xs_state * 0x2545F4914F6CDD1DULL;
}
static double xs_u(void) { return (double)(xs_next() >> 11) * 0x1p-53; }

static double draw(int dist) {
	switch (dist) {
	case 0: return xs_u();
	case 1: return xs_u() * 1000.0;
	case 2: {
		double u = xs_u();
		int k = (int)(xs_next() % 41);
		return ldexp(u, k - 20);
	}
	default:
		for (;;) {
			uint64_t b = xs_next();
			double x;
			memcpy(&x, &b, sizeof x);
			if (!isnan(x) && !isinf(x)) return x;
		}
	}
}

static int stream_mode(int argc, char **argv) {
	const char *fnname = NULL, *dist = NULL, *seed = NULL, *count = NULL;
	if (argc != 10) goto usage;
	for (int i = 2; i < argc; i += 2) {
		if (!strcmp(argv[i], "--fn")) fnname = argv[i + 1];
		else if (!strcmp(argv[i], "--dist")) dist = argv[i + 1];
		else if (!strcmp(argv[i], "--seed")) seed = argv[i + 1];
		else if (!strcmp(argv[i], "--n")) count = argv[i + 1];
		else goto usage;
	}
	if (!fnname || !dist || !seed || !count) goto usage;
	int fn = fn_code(fnname, 1);
	if (fn < 0 || strlen(dist) != 2 || dist[0] != 'D' || dist[1] < '0' || dist[1] > '3') goto usage;
	char *end;
	unsigned long long s = strtoull(seed, &end, 10);
	if (*seed == '\0' || *end != '\0' || s == 0) goto usage;
	unsigned long long n = strtoull(count, &end, 10);
	if (*count == '\0' || *end != '\0' || count[0] == '-') goto usage;
	xs_state = s;
	int d = dist[1] - '0';
	enum { CHUNK = 8192 };
	static uint8_t buf[CHUNK * 8];
	size_t fill = 0;
	for (unsigned long long i = 0; i < n; i++) {
		volatile double x, y = 2.0;
		uint64_t u;
		double v = draw(d);
		if (fn == 5) {                    /* the acos input rule (plan 3 NU.7; numstream.h writes it identically) */
			int e;
			if (fabs(v) > 1.0) v = frexp(v, &e);
			if (xs_next() & 1) v = -v;
		}
		x = v;
		if (fn == 0) y = 0.5 + xs_u() * 3.0;
		double r = fn == 0 || fn == 3 ? pow(x, y) : unary(fn, x);
		if (fn == 3 && isfinite(x) && !isfinite(r)) u = ~(uint64_t)0;
		else if (isnan(r)) u = 0x7ff8000000000000ULL;
		else memcpy(&u, &r, sizeof u);
		for (int b = 0; b < 8; b++) buf[fill + b] = (uint8_t)(u >> (8 * b));
		fill += 8;
		if (fill == sizeof buf) {
			if (fwrite(buf, 1, fill, stdout) != fill) return 1;
			fill = 0;
		}
	}
	if (fill && fwrite(buf, 1, fill, stdout) != fill) return 1;
	return fflush(stdout) == 0 ? 0 : 1;
usage:
	fprintf(stderr, "usage: kc_libm_ref stream --fn pow|exp|log|pow2|tan|acos --dist D0..D3 --seed S --n N\n");
	return 2;
}

int main(int argc, char **argv) {
	if (argc == 4 && !strcmp(argv[1], "vec") && !strcmp(argv[2], "--fn")) return vec_mode(argv[3]);
	if (argc >= 2 && !strcmp(argv[1], "stream")) return stream_mode(argc, argv);
	fprintf(stderr, "usage: kc_libm_ref vec --fn pow|exp|log|tan|acos < inputs\n"
	                "       kc_libm_ref stream --fn pow|exp|log|pow2|tan|acos --dist D0..D3 --seed S --n N\n");
	return 2;
}
