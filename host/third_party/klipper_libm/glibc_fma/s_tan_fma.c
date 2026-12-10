/*
 * IBM Accurate Mathematical Library
 * written by International Business Machines Corp.
 * Copyright (C) 2001-2024 Free Software Foundation, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program; if not, see <https://www.gnu.org/licenses/>.
 * modified: contraction sites written as kc_fma
 */
/*********************************************************************/
/*  MODULE_NAME: utan.c                                              */
/*                                                                   */
/*  FUNCTIONS: utan                                                  */
/*                                                                   */
/*  FILES NEEDED:dla.h endian.h mydefs.h utan.h                      */
/*               branred.c                                           */
/*               utan.tbl                                            */
/*                                                                   */
/*********************************************************************/

#include <errno.h>
#include <float.h>
#include "endian.h"
#include "dla_fma.h"
#include "mydefs.h"
#include <math.h>
#include <math_private.h>
#include <fenv_private.h>
#include <math-underflow.h>
#include <libm-alias-double.h>
#include <fenv.h>

/* glibc's sysdeps/x86_64/fpu/multiarch/s_tan-fma.c compiles this source with -mfma -mavx2 as __tan_fma (its other renames, __dbl_mp,
   __mpranred, __mptan and __sub, name nothing this source uses; __branred is not renamed there, so the FMA variant calls the generic one).
   The kc twin (task NU.10, host/third_party/klipper_libm/VENDORED.md) is that object without -mfma: each fused multiply-add that GCC puts
   into it is a kc_fma call marked "site tan <n>" (50 in source order; DIV2 holds two, in dla_fma.h), every other operation is unchanged. */
#undef __tan
#define __tan kc_glibc___tan_fma

#ifndef SECTION
# define SECTION
#endif

/* tan with max ULP of ~0.619 based on random sampling.  */
double
SECTION
__tan (double x)
{
#include "utan.h"
#include "utan.tbl"

  int ux, i, n;
  double a, da, a2, b, db, c, dc, fi, gi, pz,
	 s, sy, t, t1, t2, t3, t4, w, x2, xn, y, ya,
         yya, z0, z, z2;
  mynumber num, v;

  double retval;

  int __branred (double, double *, double *);

  SET_RESTORE_ROUND_53BIT (FE_TONEAREST);

  /* x=+-INF, x=NaN */
  num.d = x;
  ux = num.i[HIGH_HALF];
  if ((ux & 0x7ff00000) == 0x7ff00000)
    {
      if ((ux & 0x7fffffff) == 0x7ff00000)
	__set_errno (EDOM);
      retval = x - x;
      goto ret;
    }

  w = (x < 0.0) ? -x : x;

  /* (I) The case abs(x) <= 1.259e-8 */
  if (w <= g1.d)
    {
      math_check_force_underflow_nonneg (w);
      retval = x;
      goto ret;
    }

  /* (II) The case 1.259e-8 < abs(x) <= 0.0608 */
  if (w <= g2.d)
    {
      x2 = x * x;

      t2 = kc_fma (x2, d11.d, d9.d); /* site tan 1 */
      t2 = kc_fma (x2, t2, d7.d); /* site tan 2 */
      t2 = kc_fma (x2, t2, d5.d); /* site tan 3 */
      t2 = kc_fma (x2, t2, d3.d); /* site tan 4 */
      /* t2 *= x * x2; and y = x + t2; are one fused multiply-add */

      y = kc_fma (x * x2, t2, x); /* site tan 5 */
      retval = y;
      /* Max ULP is 0.504.  */
      goto ret;
    }

  /* (III) The case 0.0608 < abs(x) <= 0.787 */
  if (w <= g3.d)
    {
      i = ((int) kc_fma (256, w, mfftnhf.d)); /* site tan 6 */
      z = w - xfg[i][0].d;
      z2 = z * z;
      s = (x < 0.0) ? -1 : 1;
      pz = kc_fma (z * z2, kc_fma (z2, e1.d, e0.d) /* site tan 7 */, z); /* site tan 8 */
      fi = xfg[i][1].d;
      gi = xfg[i][2].d;
      t2 = pz * (gi + fi) / (gi - pz);
      y = fi + t2;
      retval = (s * y);
      /* Max ULP is 0.60.  */
      goto ret;
    }

  /* (---) The case 0.787 < abs(x) <= 25 */
  if (w <= g4.d)
    {
      /* Range reduction by algorithm i */
      t = kc_fma (x, hpinv.d, toint.d); /* site tan 9 */
      xn = t - toint.d;
      v.d = t;
      t1 = kc_fma (-xn, mp2.d, kc_fma (-xn, mp1.d, x) /* site tan 10 */); /* site tan 11 */
      n = v.i[LOW_HALF] & 0x00000001;
      /* da = xn * mp3.d; is fused into its two uses below */
      a = kc_fma (-xn, mp3.d, t1); /* site tan 12 */
      da = kc_fma (-xn, mp3.d, t1 - a); /* site tan 13 */
      if (a < 0.0)
	{
	  ya = -a;
	  yya = -da;
	  sy = -1;
	}
      else
	{
	  ya = a;
	  yya = da;
	  sy = 1;
	}

      /* (VI) The case 0.787 < abs(x) <= 25,    0 < abs(y) <= 0.0608 */
      if (ya <= gy2.d)
	{
	  a2 = a * a;
	  t2 = kc_fma (a2, d11.d, d9.d); /* site tan 14 */
	  t2 = kc_fma (a2, t2, d7.d); /* site tan 15 */
	  t2 = kc_fma (a2, t2, d5.d); /* site tan 16 */
	  t2 = kc_fma (a2, t2, d3.d); /* site tan 17 */
	  t2 = kc_fma (a * a2, t2, da); /* site tan 18 */

	  if (n)
	    {
	      /* -cot */
	      EADD (a, t2, b, db);
	      DIV2 (1.0, 0.0, b, db, c, dc, t1, t2, t3, t4); /* site tan 19 */ /* site tan 20 */
	      y = c + dc;
	      retval = (-y);
	      /* Max ULP is 0.506.  */
	      goto ret;
	    }
	  else
	    {
	      /* tan */
	      y = a + t2;
	      retval = y;
	      /* Max ULP is 0.506.  */
	      goto ret;
	    }
	}

      /* (VII) The case 0.787 < abs(x) <= 25,    0.0608 < abs(y) <= 0.787 */

      i = ((int) kc_fma (256, ya, mfftnhf.d)); /* site tan 21 */
      z = (z0 = (ya - xfg[i][0].d)) + yya;
      z2 = z * z;
      pz = kc_fma (z * z2, kc_fma (z2, e1.d, e0.d) /* site tan 22 */, z); /* site tan 23 */
      fi = xfg[i][1].d;
      gi = xfg[i][2].d;

      if (n)
	{
	  /* -cot */
	  t2 = pz * (fi + gi) / (fi + pz);
	  y = gi - t2;
	  retval = (-sy * y);
	  /* Max ULP is 0.62.  */
	  goto ret;
	}
      else
	{
	  /* tan */
	  t2 = pz * (gi + fi) / (gi - pz);
	  y = fi + t2;
	  retval = (sy * y);
	  /* Max ULP is 0.62.  */
	  goto ret;
	}
    }

  /* (---) The case 25 < abs(x) <= 1e8 */
  if (w <= g5.d)
    {
      /* Range reduction by algorithm ii */
      t = kc_fma (x, hpinv.d, toint.d); /* site tan 24 */
      xn = t - toint.d;
      v.d = t;
      t1 = kc_fma (-xn, mp2.d, kc_fma (-xn, mp1.d, x) /* site tan 25 */); /* site tan 26 */
      n = v.i[LOW_HALF] & 0x00000001;
      /* da = xn * pp3.d; is fused into its two uses below */
      t = kc_fma (-xn, pp3.d, t1); /* site tan 27 */
      da = kc_fma (-xn, pp3.d, t1 - t); /* site tan 28 */
      /* t1 = xn * pp4.d; is fused into its two uses below */
      a = kc_fma (-xn, pp4.d, t); /* site tan 29 */
      da = kc_fma (-xn, pp4.d, t - a) + da; /* site tan 30 */
      EADD (a, da, t1, t2);
      a = t1;
      da = t2;
      if (a < 0.0)
	{
	  ya = -a;
	  yya = -da;
	  sy = -1;
	}
      else
	{
	  ya = a;
	  yya = da;
	  sy = 1;
	}

      /* (VIII) The case 25 < abs(x) <= 1e8,    0 < abs(y) <= 0.0608 */
      if (ya <= gy2.d)
	{
	  a2 = a * a;
	  t2 = kc_fma (a2, d11.d, d9.d); /* site tan 31 */
	  t2 = kc_fma (a2, t2, d7.d); /* site tan 32 */
	  t2 = kc_fma (a2, t2, d5.d); /* site tan 33 */
	  t2 = kc_fma (a2, t2, d3.d); /* site tan 34 */
	  t2 = kc_fma (a * a2, t2, da); /* site tan 35 */

	  if (n)
	    {
	      /* -cot */
	      EADD (a, t2, b, db);
	      DIV2 (1.0, 0.0, b, db, c, dc, t1, t2, t3, t4); /* site tan 36 */ /* site tan 37 */
	      y = c + dc;
	      retval = (-y);
	      /* Max ULP is 0.506.  */
	      goto ret;
	    }
	  else
	    {
	      /* tan */
	      y = a + t2;
	      retval = y;
	      /* Max ULP is 0.506.  */
	      goto ret;
	    }
	}

      /* (IX) The case 25 < abs(x) <= 1e8,    0.0608 < abs(y) <= 0.787 */
      i = ((int) kc_fma (256, ya, mfftnhf.d)); /* site tan 38 */
      z = (z0 = (ya - xfg[i][0].d)) + yya;
      z2 = z * z;
      pz = kc_fma (z * z2, kc_fma (z2, e1.d, e0.d) /* site tan 39 */, z); /* site tan 40 */
      fi = xfg[i][1].d;
      gi = xfg[i][2].d;

      if (n)
	{
	  /* -cot */
	  t2 = pz * (fi + gi) / (fi + pz);
	  y = gi - t2;
	  retval = (-sy * y);
	  /* Max ULP is 0.62.  */
	  goto ret;
	}
      else
	{
	  /* tan */
	  t2 = pz * (gi + fi) / (gi - pz);
	  y = fi + t2;
	  retval = (sy * y);
	  /* Max ULP is 0.62.  */
	  goto ret;
	}
    }

  /* (---) The case 1e8 < abs(x) < 2**1024 */
  /* Range reduction by algorithm iii */
  n = (__branred (x, &a, &da)) & 0x00000001;
  EADD (a, da, t1, t2);
  a = t1;
  da = t2;
  if (a < 0.0)
    {
      ya = -a;
      yya = -da;
      sy = -1;
    }
  else
    {
      ya = a;
      yya = da;
      sy = 1;
    }

  /* (X) The case 1e8 < abs(x) < 2**1024,    0 < abs(y) <= 0.0608 */
  if (ya <= gy2.d)
    {
      a2 = a * a;
      t2 = kc_fma (a2, d11.d, d9.d); /* site tan 41 */
      t2 = kc_fma (a2, t2, d7.d); /* site tan 42 */
      t2 = kc_fma (a2, t2, d5.d); /* site tan 43 */
      t2 = kc_fma (a2, t2, d3.d); /* site tan 44 */
      t2 = kc_fma (a * a2, t2, da); /* site tan 45 */
      if (n)
	{
	  /* -cot */
	  EADD (a, t2, b, db);
	  DIV2 (1.0, 0.0, b, db, c, dc, t1, t2, t3, t4); /* site tan 46 */ /* site tan 47 */
	  y = c + dc;
	  retval = (-y);
	  /* Max ULP is 0.506.  */
	  goto ret;
	}
      else
	{
	  /* tan */
	  y = a + t2;
	  retval = y;
	  /* Max ULP is 0.507.  */
	  goto ret;
	}
    }

  /* (XI) The case 1e8 < abs(x) < 2**1024,    0.0608 < abs(y) <= 0.787 */
  i = ((int) kc_fma (256, ya, mfftnhf.d)); /* site tan 48 */
  z = (z0 = (ya - xfg[i][0].d)) + yya;
  z2 = z * z;
  pz = kc_fma (z * z2, kc_fma (z2, e1.d, e0.d) /* site tan 49 */, z); /* site tan 50 */
  fi = xfg[i][1].d;
  gi = xfg[i][2].d;

  if (n)
    {
      /* -cot */
      t2 = pz * (fi + gi) / (fi + pz);
      y = gi - t2;
      retval = (-sy * y);
      /* Max ULP is 0.62.  */
      goto ret;
    }
  else
    {
      /* tan */
      t2 = pz * (gi + fi) / (gi - pz);
      y = fi + t2;
      retval = (sy * y);
      /* Max ULP is 0.62.  */
      goto ret;
    }

ret:
  return retval;
}

#ifndef __tan
libm_alias_double (__tan, tan)
#endif
