/*
 * The FMA variants of pow, exp and log: kc_pow_fma, kc_exp_fma, kc_log_fma (task P1.3, contract 3.1).
 *
 * Derived from the musl libc v1.2.6 files src/math/{pow,exp,log}.c (host/third_party/klipper_libm), which are ARM Optimized Routines code:
 *
 *   Copyright (c) 2018, Arm Limited.
 *   SPDX-License-Identifier: MIT
 *
 * glibc 2.39 builds the same algorithms with -mfma -mavx2 and selects those objects on a CPU with FMA (ifunc); there GCC fuses every
 * a*b+c it may (-ffp-contract=fast) and the sources take their __FP_FAST_FMA branches. This file is the musl source with exactly that
 * done by hand: the code of the __FP_FAST_FMA branches (musl's non-fused branches are dropped) and kc_fma(a, b, c), the correctly rounded
 * software fused multiply-add of the vendored musl fma.c, in place of every explicit __builtin_fma and of every contracted a*b+c that
 * the compiler fuses. Nothing else changes: every other operation, branch and constant is the musl text. Each fused site carries a marker
 * comment of the form "site <function> <n>" (pow 21, exp 9, log 23; host/tools/kc_num/sites.sh counts the FMA instructions that GCC puts
 * into the vendored files and gets the same three numbers, and the unit tests compare the results with glibc's own output).
 *
 * Compiled with -ffp-contract=off (the library's flags), so no other a*b+c is fused here; the aarch64 predefine __FP_FAST_FMA is not used.
 * The data tables are the vendored ones (renamed kc_musl_*), the error helpers __math_* too.
 */
#include <math.h>
#include <stdint.h>
#include "libm.h"
#include "exp_data.h"
#include "pow_data.h"
#include "log_data.h"
#include <ph/kc/kc_libm.h>

/* Top 12 bits of a double (sign and exponent bits).  */
static inline uint32_t top12(double x)
{
	return asuint64(x) >> 52;
}

/* ------------------------------------------------------------------------------------------------------------------------------ pow */

#define T __pow_log_data.tab
#define A __pow_log_data.poly
#define Ln2hi __pow_log_data.ln2hi
#define Ln2lo __pow_log_data.ln2lo
#define N (1 << POW_LOG_TABLE_BITS)
#define OFF 0x3fe6955500000000

/* Compute y+TAIL = log(x) where the rounded result is y and TAIL has about
   additional 15 bits precision.  IX is the bit representation of x, but
   normalized in the subnormal range using the sign bit for the exponent.  */
static inline double_t pow_log_inline(uint64_t ix, double_t *tail)
{
	double_t z, r, y, invc, logc, logctail, kd, hi, t1, t2, lo, lo1, lo2;
	uint64_t iz, tmp;
	int k, i;

	tmp = ix - OFF;
	i = (tmp >> (52 - POW_LOG_TABLE_BITS)) % N;
	k = (int64_t)tmp >> 52; /* arithmetic shift */
	iz = ix - (tmp & 0xfffULL << 52);
	z = asdouble(iz);
	kd = (double_t)k;

	/* log(x) = k*Ln2 + log(c) + log1p(z/c-1).  */
	invc = T[i].invc;
	logc = T[i].logc;
	logctail = T[i].logctail;

	r = kc_fma(z, invc, -1.0); /* site pow 1 */

	/* k*Ln2 + log(c) + r.  */
	t1 = kc_fma(kd, Ln2hi, logc); /* site pow 2 */
	t2 = t1 + r;
	lo1 = kc_fma(kd, Ln2lo, logctail); /* site pow 3 */
	lo2 = t1 - t2 + r;

	double_t ar, ar2, ar3, lo3, lo4;
	ar = A[0] * r; /* A[0] = -0.5.  */
	ar2 = r * ar;
	ar3 = r * ar2;
	/* k*Ln2 + log(c) + r + A[0]*r*r.  */
	hi = t2 + ar2;
	lo3 = kc_fma(ar, r, -ar2); /* site pow 4 */
	lo4 = t2 - hi + ar2;
	/* p = log1p(r) - r - A[0]*r*r.  */
	double_t p12 = kc_fma(r, A[2], A[1]); /* site pow 5 */
	double_t p34 = kc_fma(r, A[4], A[3]); /* site pow 6 */
	double_t p56 = kc_fma(r, A[6], A[5]); /* site pow 7 */
	double_t p3456 = kc_fma(ar2, p56, p34); /* site pow 8 */
	double_t p1_6 = kc_fma(ar2, p3456, p12); /* site pow 9 */
	lo = lo1 + lo2 + lo3 + lo4;
	lo = kc_fma(ar3, p1_6, lo); /* site pow 10 */
	y = hi + lo;
	*tail = hi - y + lo;
	return y;
}

#undef N
#undef T
#define N (1 << EXP_TABLE_BITS)
#define InvLn2N __exp_data.invln2N
#define NegLn2hiN __exp_data.negln2hiN
#define NegLn2loN __exp_data.negln2loN
#define Shift __exp_data.shift
#define T __exp_data.tab
#define C2 __exp_data.poly[5 - EXP_POLY_ORDER]
#define C3 __exp_data.poly[6 - EXP_POLY_ORDER]
#define C4 __exp_data.poly[7 - EXP_POLY_ORDER]
#define C5 __exp_data.poly[8 - EXP_POLY_ORDER]

/* Handle cases that may overflow or underflow when computing the result that
   is scale*(1+TMP) without intermediate rounding (pow's copy; see exp_specialcase for exp's).  */
static inline double pow_specialcase(double_t tmp, uint64_t sbits, uint64_t ki)
{
	double_t scale, y;

	if ((ki & 0x80000000) == 0) {
		/* k > 0, the exponent of scale might have overflowed by <= 460.  */
		sbits -= 1009ull << 52;
		scale = asdouble(sbits);
		y = 0x1p1009 * kc_fma(scale, tmp, scale); /* site pow 11 */
		return eval_as_double(y);
	}
	/* k < 0, need special care in the subnormal range.  */
	sbits += 1022ull << 52;
	/* Note: sbits is signed scale.  */
	scale = asdouble(sbits);
	y = scale + scale * tmp;
	if (fabs(y) < 1.0) {
		double_t hi, lo, one = 1.0;
		if (y < 0.0)
			one = -1.0;
		lo = scale - y + scale * tmp;
		hi = one + y;
		lo = one - hi + y + lo;
		y = eval_as_double(hi + lo) - one;
		/* Fix the sign of 0.  */
		if (y == 0.0)
			y = asdouble(sbits & 0x8000000000000000);
		/* The underflow exception needs to be signaled explicitly.  */
		fp_force_eval(fp_barrier(0x1p-1022) * 0x1p-1022);
	}
	y = 0x1p-1022 * y;
	return eval_as_double(y);
}

#define SIGN_BIAS (0x800 << EXP_TABLE_BITS)

/* Computes sign*exp(x+xtail) where |xtail| < 2^-8/N and |xtail| <= |x|.
   The sign_bias argument is SIGN_BIAS or 0 and sets the sign to -1 or 1.  */
static inline double pow_exp_inline(double_t x, double_t xtail, uint32_t sign_bias)
{
	uint32_t abstop;
	uint64_t ki, idx, top, sbits;
	double_t kd, r, r2, scale, tail, tmp;

	abstop = top12(x) & 0x7ff;
	if (predict_false(abstop - top12(0x1p-54) >=
			  top12(512.0) - top12(0x1p-54))) {
		if (abstop - top12(0x1p-54) >= 0x80000000) {
			/* Avoid spurious underflow for tiny x.  */
			/* Note: 0 is common input.  */
			double_t one = WANT_ROUNDING ? 1.0 + x : 1.0;
			return sign_bias ? -one : one;
		}
		if (abstop >= top12(1024.0)) {
			/* Note: inf and nan are already handled.  */
			if (asuint64(x) >> 63)
				return __math_uflow(sign_bias);
			else
				return __math_oflow(sign_bias);
		}
		/* Large x is special cased below.  */
		abstop = 0;
	}

	/* exp(x) = 2^(k/N) * exp(r), with exp(r) in [2^(-1/2N),2^(1/2N)].  */
	/* x = ln2/N*k + r, with int k and r in [-ln2/2N, ln2/2N].  */
	/* z - kd is in [-1, 1] in non-nearest rounding modes.  */
	kd = kc_fma(InvLn2N, x, Shift); /* site pow 12 */
	ki = asuint64(kd);
	kd -= Shift;
	r = kc_fma(kd, NegLn2hiN, x); /* site pow 13 */
	r = kc_fma(kd, NegLn2loN, r); /* site pow 14 */
	/* The code assumes 2^-200 < |xtail| < 2^-8/N.  */
	r += xtail;
	/* 2^(k/N) ~= scale * (1 + tail).  */
	idx = 2 * (ki % N);
	top = (ki + sign_bias) << (52 - EXP_TABLE_BITS);
	tail = asdouble(T[idx]);
	/* This is only a valid scale when -1023*N < k < 1024*N.  */
	sbits = T[idx + 1] + top;
	/* exp(x) = 2^(k/N) * exp(r) ~= scale + scale * (tail + exp(r) - 1).  */
	r2 = r * r;
	double_t c23 = kc_fma(r, C3, C2); /* site pow 15 */
	double_t c45 = kc_fma(r, C5, C4); /* site pow 16 */
	tmp = tail + r;
	tmp = kc_fma(r2, c23, tmp); /* site pow 17 */
	tmp = kc_fma(r2 * r2, c45, tmp); /* site pow 18 */
	if (predict_false(abstop == 0))
		return pow_specialcase(tmp, sbits, ki);
	scale = asdouble(sbits);
	return eval_as_double(kc_fma(scale, tmp, scale)); /* site pow 19 */
}

/* Returns 0 if not int, 1 if odd int, 2 if even int.  The argument is
   the bit representation of a non-zero finite floating-point value.  */
static inline int checkint(uint64_t iy)
{
	int e = iy >> 52 & 0x7ff;
	if (e < 0x3ff)
		return 0;
	if (e > 0x3ff + 52)
		return 2;
	if (iy & ((1ULL << (0x3ff + 52 - e)) - 1))
		return 0;
	if (iy & (1ULL << (0x3ff + 52 - e)))
		return 1;
	return 2;
}

/* Returns 1 if input is the bit representation of 0, infinity or nan.  */
static inline int zeroinfnan(uint64_t i)
{
	return 2 * i - 1 >= 2 * asuint64(INFINITY) - 1;
}

double kc_pow_fma(double x, double y)
{
	uint32_t sign_bias = 0;
	uint64_t ix, iy;
	uint32_t topx, topy;

	ix = asuint64(x);
	iy = asuint64(y);
	topx = top12(x);
	topy = top12(y);
	if (predict_false(topx - 0x001 >= 0x7ff - 0x001 ||
			  (topy & 0x7ff) - 0x3be >= 0x43e - 0x3be)) {
		/* Special cases: (x < 0x1p-126 or inf or nan) or
		   (|y| < 0x1p-65 or |y| >= 0x1p63 or nan).  */
		if (predict_false(zeroinfnan(iy))) {
			if (2 * iy == 0)
				return issignaling_inline(x) ? x + y : 1.0;
			if (ix == asuint64(1.0))
				return issignaling_inline(y) ? x + y : 1.0;
			if (2 * ix > 2 * asuint64(INFINITY) ||
			    2 * iy > 2 * asuint64(INFINITY))
				return x + y;
			if (2 * ix == 2 * asuint64(1.0))
				return 1.0;
			if ((2 * ix < 2 * asuint64(1.0)) == !(iy >> 63))
				return 0.0; /* |x|<1 && y==inf or |x|>1 && y==-inf.  */
			return y * y;
		}
		if (predict_false(zeroinfnan(ix))) {
			double_t x2 = x * x;
			if (ix >> 63 && checkint(iy) == 1)
				x2 = -x2;
			return iy >> 63 ? fp_barrier(1 / x2) : x2;
		}
		/* Here x and y are non-zero finite.  */
		if (ix >> 63) {
			/* Finite x < 0.  */
			int yint = checkint(iy);
			if (yint == 0)
				return __math_invalid(x);
			if (yint == 1)
				sign_bias = SIGN_BIAS;
			ix &= 0x7fffffffffffffff;
			topx &= 0x7ff;
		}
		if ((topy & 0x7ff) - 0x3be >= 0x43e - 0x3be) {
			/* Note: sign_bias == 0 here because y is not odd.  */
			if (ix == asuint64(1.0))
				return 1.0;
			if ((topy & 0x7ff) < 0x3be) {
				/* |y| < 2^-65, x^y ~= 1 + y*log(x).  */
				if (WANT_ROUNDING)
					return ix > asuint64(1.0) ? 1.0 + y :
								    1.0 - y;
				else
					return 1.0;
			}
			return (ix > asuint64(1.0)) == (topy < 0x800) ?
				       __math_oflow(0) :
				       __math_uflow(0);
		}
		if (topx == 0) {
			/* Normalize subnormal x so exponent becomes negative.  */
			ix = asuint64(x * 0x1p52);
			ix &= 0x7fffffffffffffff;
			ix -= 52ULL << 52;
		}
	}

	double_t lo;
	double_t hi = pow_log_inline(ix, &lo);
	double_t ehi, elo;
	ehi = y * hi;
	elo = kc_fma(y, hi, -ehi); /* site pow 20 */
	elo = kc_fma(y, lo, elo); /* site pow 21 */
	return pow_exp_inline(ehi, elo, sign_bias);
}

#undef A
#undef Ln2hi
#undef Ln2lo
#undef OFF

/* ------------------------------------------------------------------------------------------------------------------------------ exp */

/* N, InvLn2N, NegLn2hiN, NegLn2loN, Shift, T and C2..C5 are still the exp macros defined before pow_specialcase.  */

static inline double exp_specialcase(double_t tmp, uint64_t sbits, uint64_t ki)
{
	double_t scale, y;

	if ((ki & 0x80000000) == 0) {
		/* k > 0, the exponent of scale might have overflowed by <= 460.  */
		sbits -= 1009ull << 52;
		scale = asdouble(sbits);
		y = 0x1p1009 * kc_fma(scale, tmp, scale); /* site exp 1 */
		return eval_as_double(y);
	}
	/* k < 0, need special care in the subnormal range.  */
	sbits += 1022ull << 52;
	scale = asdouble(sbits);
	y = scale + scale * tmp;
	if (y < 1.0) {
		double_t hi, lo;
		lo = scale - y + scale * tmp;
		hi = 1.0 + y;
		lo = 1.0 - hi + y + lo;
		y = eval_as_double(hi + lo) - 1.0;
		/* Avoid -0.0 with downward rounding.  */
		if (WANT_ROUNDING && y == 0.0)
			y = 0.0;
		/* The underflow exception needs to be signaled explicitly.  */
		fp_force_eval(fp_barrier(0x1p-1022) * 0x1p-1022);
	}
	y = 0x1p-1022 * y;
	return eval_as_double(y);
}

double kc_exp_fma(double x)
{
	uint32_t abstop;
	uint64_t ki, idx, top, sbits;
	double_t kd, r, r2, scale, tail, tmp;

	abstop = top12(x) & 0x7ff;
	if (predict_false(abstop - top12(0x1p-54) >= top12(512.0) - top12(0x1p-54))) {
		if (abstop - top12(0x1p-54) >= 0x80000000)
			/* Avoid spurious underflow for tiny x.  */
			/* Note: 0 is common input.  */
			return WANT_ROUNDING ? 1.0 + x : 1.0;
		if (abstop >= top12(1024.0)) {
			if (asuint64(x) == asuint64(-INFINITY))
				return 0.0;
			if (abstop >= top12(INFINITY))
				return 1.0 + x;
			if (asuint64(x) >> 63)
				return __math_uflow(0);
			else
				return __math_oflow(0);
		}
		/* Large x is special cased below.  */
		abstop = 0;
	}

	/* exp(x) = 2^(k/N) * exp(r), with exp(r) in [2^(-1/2N),2^(1/2N)].  */
	/* x = ln2/N*k + r, with int k and r in [-ln2/2N, ln2/2N].  */
	/* z - kd is in [-1, 1] in non-nearest rounding modes.  */
	kd = kc_fma(InvLn2N, x, Shift); /* site exp 2 */
	ki = asuint64(kd);
	kd -= Shift;
	r = kc_fma(kd, NegLn2hiN, x); /* site exp 3 */
	r = kc_fma(kd, NegLn2loN, r); /* site exp 4 */
	/* 2^(k/N) ~= scale * (1 + tail).  */
	idx = 2 * (ki % N);
	top = ki << (52 - EXP_TABLE_BITS);
	tail = asdouble(T[idx]);
	/* This is only a valid scale when -1023*N < k < 1024*N.  */
	sbits = T[idx + 1] + top;
	/* exp(x) = 2^(k/N) * exp(r) ~= scale + scale * (tail + exp(r) - 1).  */
	r2 = r * r;
	double_t c23 = kc_fma(r, C3, C2); /* site exp 5 */
	double_t c45 = kc_fma(r, C5, C4); /* site exp 6 */
	tmp = tail + r;
	tmp = kc_fma(r2, c23, tmp); /* site exp 7 */
	tmp = kc_fma(r2 * r2, c45, tmp); /* site exp 8 */
	if (predict_false(abstop == 0))
		return exp_specialcase(tmp, sbits, ki);
	scale = asdouble(sbits);
	return eval_as_double(kc_fma(scale, tmp, scale)); /* site exp 9 */
}

#undef N
#undef InvLn2N
#undef NegLn2hiN
#undef NegLn2loN
#undef Shift
#undef T
#undef C2
#undef C3
#undef C4
#undef C5

/* ------------------------------------------------------------------------------------------------------------------------------ log */

#define T __log_data.tab
#define B __log_data.poly1
#define A __log_data.poly
#define Ln2hi __log_data.ln2hi
#define Ln2lo __log_data.ln2lo
#define N (1 << LOG_TABLE_BITS)
#define OFF 0x3fe6000000000000

double kc_log_fma(double x)
{
	double_t w, z, r, r2, r3, y, invc, logc, kd, hi, lo;
	uint64_t ix, iz, tmp;
	uint32_t top;
	int k, i;

	ix = asuint64(x);
	top = asuint64(x) >> 48;
#define LO asuint64(1.0 - 0x1p-4)
#define HI asuint64(1.0 + 0x1.09p-4)
	if (predict_false(ix - LO < HI - LO)) {
		/* Handle close to 1.0 inputs separately.  */
		/* Fix sign of zero with downward rounding when x==1.  */
		if (WANT_ROUNDING && predict_false(ix == asuint64(1.0)))
			return 0;
		r = x - 1.0;
		r2 = r * r;
		r3 = r * r2;
		/* y = r3 * (B1 + r*B2 + r2*B3 + r3*(B4 + r*B5 + r2*B6 + r3*(B7 + r*B8 + r2*B9 + r3*B10))), the last product fused with lo below */
		double_t q = kc_fma(r, B[8], B[7]); /* site log 1 */
		q = kc_fma(r2, B[9], q); /* site log 2 */
		q = kc_fma(r3, B[10], q); /* site log 3 */
		double_t m = kc_fma(r, B[5], B[4]); /* site log 4 */
		m = kc_fma(r2, B[6], m); /* site log 5 */
		m = kc_fma(r3, q, m); /* site log 6 */
		double_t o = kc_fma(r, B[2], B[1]); /* site log 7 */
		o = kc_fma(r2, B[3], o); /* site log 8 */
		o = kc_fma(r3, m, o); /* site log 9 */
		/* Worst-case error is around 0.507 ULP.  */
		double_t rhi = kc_fma(r, 0x1p27, r); /* site log 10 */
		rhi = kc_fma(-r, 0x1p27, rhi); /* site log 11 */
		double_t rlo = r - rhi;
		w = rhi * rhi;
		hi = kc_fma(w, B[0], r); /* site log 12 */ /* B[0] == -0.5.  */
		lo = kc_fma(w, B[0], r - hi); /* site log 13 */
		lo = kc_fma(B[0] * rlo, rhi + r, lo); /* site log 14 */
		y = kc_fma(r3, o, lo); /* site log 15 */
		y += hi;
		return eval_as_double(y);
	}
	if (predict_false(top - 0x0010 >= 0x7ff0 - 0x0010)) {
		/* x < 0x1p-1022 or inf or nan.  */
		if (ix * 2 == 0)
			return __math_divzero(1);
		if (ix == asuint64(INFINITY)) /* log(inf) == inf.  */
			return x;
		if ((top & 0x8000) || (top & 0x7ff0) == 0x7ff0)
			return __math_invalid(x);
		/* x is subnormal, normalize it.  */
		ix = asuint64(x * 0x1p52);
		ix -= 52ULL << 52;
	}

	/* x = 2^k z; where z is in range [OFF,2*OFF) and exact.
	   The range is split into N subintervals.
	   The ith subinterval contains z and c is near its center.  */
	tmp = ix - OFF;
	i = (tmp >> (52 - LOG_TABLE_BITS)) % N;
	k = (int64_t)tmp >> 52; /* arithmetic shift */
	iz = ix - (tmp & 0xfffULL << 52);
	invc = T[i].invc;
	logc = T[i].logc;
	z = asdouble(iz);

	/* log(x) = log1p(z/c-1) + log(c) + k*Ln2.  */
	/* r ~= z/c - 1, |r| < 1/(2*N).  */
	/* rounding error: 0x1p-55/N.  */
	r = kc_fma(z, invc, -1.0); /* site log 16 */
	kd = (double_t)k;

	/* hi + lo = r + log(c) + k*Ln2.  */
	w = kc_fma(kd, Ln2hi, logc); /* site log 17 */
	hi = w + r;
	lo = kc_fma(kd, Ln2lo, w - hi + r); /* site log 18 */

	/* log(x) = lo + (log1p(r) - r) + hi.  */
	r2 = r * r; /* rounding error: 0x1p-54/N^2.  */
	double_t a12 = kc_fma(r, A[2], A[1]); /* site log 19 */
	double_t a34 = kc_fma(r, A[4], A[3]); /* site log 20 */
	double_t a1_4 = kc_fma(r2, a34, a12); /* site log 21 */
	y = kc_fma(r2, A[0], lo); /* site log 22 */
	y = kc_fma(r * r2, a1_4, y); /* site log 23 */
	y = y + hi;
	return eval_as_double(y);
}
