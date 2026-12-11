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
/******************************************************************/
/*     MODULE_NAME:uasncs.c                                       */
/*                                                                */
/*     FUNCTIONS: uasin                                           */
/*                uacos                                           */
/* FILES NEEDED: dla.h endian.h mydefs.h  usncs.h                 */
/*               sincos.tbl  asincos.tbl  powtwo.tbl root.tbl     */
/*                                                                */
/******************************************************************/
#include "endian.h"
#include "mydefs.h"
#include "asincos.tbl"
#include "root.tbl"
#include "powtwo.tbl"
#include "uasncs.h"
#include <float.h>
#include <math.h>
#include <math_private.h>
#include <math-underflow.h>
#include <libm-alias-finite.h>
#include <ph/kc/kc_libm.h>

/* glibc's sysdeps/x86_64/fpu/multiarch/e_asin-fma.c compiles this source with -mfma -mavx2 as __ieee754_asin_fma and __ieee754_acos_fma
   (one object; its other renames, __doasin, __docos, __dubcos and __dubsin, name nothing this source uses, and its SECTION only places the
   code). The kc twin (task NU.11, host/third_party/klipper_libm/VENDORED.md) is that object without -mfma: each fused multiply-add that GCC
   puts into it is a kc_fma call marked "site asin <n>" (61) or "site acos <n>" (60), in source order; a nested polynomial is written as one
   statement per site, and a product that GCC fuses into a later statement is a comment where it stood. Every other operation is unchanged.
   kc uses only acos (kc_acos_fma); asin is kept so that the twin is the whole object. */
#undef __ieee754_asin
#define __ieee754_asin kc_glibc___ieee754_asin_fma
#undef __ieee754_acos
#define __ieee754_acos kc_glibc___ieee754_acos_fma

#ifndef SECTION
# define SECTION
#endif

/* asin with max ULP of ~0.516 based on random sampling.  */
double
SECTION
__ieee754_asin(double x){
  double x2,xx,res1,p,t,res,r,cor,cc,y,c,z;
  mynumber u,v;
  int4 k,m,n;

  u.x = x;
  m = u.i[HIGH_HALF];
  k = 0x7fffffff&m;              /* no sign */

  if (k < 0x3e500000)
    {
      math_check_force_underflow (x);
      return x;  /* for x->0 => sin(x)=x */
    }
  /*----------------------2^-26 <= |x| < 2^ -3    -----------------*/
  else
  if (k < 0x3fc00000) {
    x2 = x*x;
    t = kc_fma (x2, f6, f5); /* site asin 1 */
    t = kc_fma (t, x2, f4); /* site asin 2 */
    t = kc_fma (t, x2, f3); /* site asin 3 */
    t = kc_fma (t, x2, f2); /* site asin 4 */
    t = kc_fma (t, x2, f1); /* site asin 5 */
    /* t = (...)*(x2*x); and res = x+t; are one fused multiply-add */
    res = kc_fma (t, x2*x, x); /* site asin 6 */ /*  res=arcsin(x) according to Taylor series  */
    /* Max ULP is 0.513.  */
    return res;
  }
  /*---------------------0.125 <= |x| < 0.5 -----------------------------*/
  else if (k < 0x3fe00000) {
    if (k<0x3fd00000) n = 11*((k&0x000fffff)>>15);
    else n = 11*((k&0x000fffff)>>14)+352;
    if (m>0) xx = x - asncs.x[n];
    else xx = -x - asncs.x[n];
    /* t = asncs.x[n+1]*xx; and t+=p; are one fused multiply-add (below); the polynomial p is one statement per site */
    p = kc_fma (xx, asncs.x[n+6], asncs.x[n+5]); /* site asin 7 */
    p = kc_fma (xx, p, asncs.x[n+4]); /* site asin 8 */
    p = kc_fma (xx, p, asncs.x[n+3]); /* site asin 9 */
    p = kc_fma (xx, p, asncs.x[n+2]); /* site asin 10 */
    p = kc_fma (xx * xx, p, asncs.x[n+7]); /* site asin 11 */
    t = kc_fma (asncs.x[n+1], xx, p); /* site asin 12 */
    res =asncs.x[n+8] +t;
    /* Max ULP is 0.524.  */
    return (m>0)?res:-res;
  }    /*   else  if (k < 0x3fe00000)    */
  /*-------------------- 0.5 <= |x| < 0.75 -----------------------------*/
  else
  if (k < 0x3fe80000) {
    n = 1056+((k&0x000fe000)>>11)*3;
    if (m>0) xx = x - asncs.x[n];
    else xx = -x - asncs.x[n];
    /* t = asncs.x[n+1]*xx; and t+=p; are one fused multiply-add (below); the polynomial p is one statement per site */
    p = kc_fma (xx, asncs.x[n+7], asncs.x[n+6]); /* site asin 13 */
    p = kc_fma (xx, p, asncs.x[n+5]); /* site asin 14 */
    p = kc_fma (xx, p, asncs.x[n+4]); /* site asin 15 */
    p = kc_fma (xx, p, asncs.x[n+3]); /* site asin 16 */
    p = kc_fma (xx, p, asncs.x[n+2]); /* site asin 17 */
    p = kc_fma (xx * xx, p, asncs.x[n+8]); /* site asin 18 */
    t = kc_fma (asncs.x[n+1], xx, p); /* site asin 19 */
    res =asncs.x[n+9] +t;
    /* Max ULP is 0.505.  */
    return (m>0)?res:-res;
  }    /*   else  if (k < 0x3fe80000)    */
  /*--------------------- 0.75 <= |x|< 0.921875 ----------------------*/
  else
  if (k < 0x3fed8000) {
    n = 992+((k&0x000fe000)>>13)*13;
    if (m>0) xx = x - asncs.x[n];
    else xx = -x - asncs.x[n];
    /* t = asncs.x[n+1]*xx; and t+=p; are one fused multiply-add (below); the polynomial p is one statement per site */
    p = kc_fma (xx, asncs.x[n+8], asncs.x[n+7]); /* site asin 20 */
    p = kc_fma (xx, p, asncs.x[n+6]); /* site asin 21 */
    p = kc_fma (xx, p, asncs.x[n+5]); /* site asin 22 */
    p = kc_fma (xx, p, asncs.x[n+4]); /* site asin 23 */
    p = kc_fma (xx, p, asncs.x[n+3]); /* site asin 24 */
    p = kc_fma (xx, p, asncs.x[n+2]); /* site asin 25 */
    p = kc_fma (xx * xx, p, asncs.x[n+9]); /* site asin 26 */
    t = kc_fma (asncs.x[n+1], xx, p); /* site asin 27 */
    res =asncs.x[n+10] +t;
    /* Max ULP is 0.505.  */
    return (m>0)?res:-res;
  }    /*   else  if (k < 0x3fed8000)    */
  /*-------------------0.921875 <= |x| < 0.953125 ------------------------*/
  else
  if (k < 0x3fee8000) {
    n = 884+((k&0x000fe000)>>13)*14;
    if (m>0) xx = x - asncs.x[n];
    else xx = -x - asncs.x[n];
    /* t = asncs.x[n+1]*xx; and t+=p; are one fused multiply-add (below); the polynomial p is one statement per site */
    p = kc_fma (xx, asncs.x[n+9], asncs.x[n+8]); /* site asin 28 */
    p = kc_fma (xx, p, asncs.x[n+7]); /* site asin 29 */
    p = kc_fma (xx, p, asncs.x[n+6]); /* site asin 30 */
    p = kc_fma (xx, p, asncs.x[n+5]); /* site asin 31 */
    p = kc_fma (xx, p, asncs.x[n+4]); /* site asin 32 */
    p = kc_fma (xx, p, asncs.x[n+3]); /* site asin 33 */
    p = kc_fma (xx, p, asncs.x[n+2]); /* site asin 34 */
    p = kc_fma (xx * xx, p, asncs.x[n+10]); /* site asin 35 */
    t = kc_fma (asncs.x[n+1], xx, p); /* site asin 36 */
    res =asncs.x[n+11] +t;
    /* Max ULP is 0.505.  */
    return (m>0)?res:-res;
  }    /*   else  if (k < 0x3fee8000)    */

  /*--------------------0.953125 <= |x| < 0.96875 ------------------------*/
  else
  if (k < 0x3fef0000) {
    n = 768+((k&0x000fe000)>>13)*15;
    if (m>0) xx = x - asncs.x[n];
    else xx = -x - asncs.x[n];
    /* t = asncs.x[n+1]*xx; and t+=p; are one fused multiply-add (below); the polynomial p is one statement per site */
    p = kc_fma (xx, asncs.x[n+10], asncs.x[n+9]); /* site asin 37 */
    p = kc_fma (xx, p, asncs.x[n+8]); /* site asin 38 */
    p = kc_fma (xx, p, asncs.x[n+7]); /* site asin 39 */
    p = kc_fma (xx, p, asncs.x[n+6]); /* site asin 40 */
    p = kc_fma (xx, p, asncs.x[n+5]); /* site asin 41 */
    p = kc_fma (xx, p, asncs.x[n+4]); /* site asin 42 */
    p = kc_fma (xx, p, asncs.x[n+3]); /* site asin 43 */
    p = kc_fma (xx, p, asncs.x[n+2]); /* site asin 44 */
    p = kc_fma (xx * xx, p, asncs.x[n+11]); /* site asin 45 */
    t = kc_fma (asncs.x[n+1], xx, p); /* site asin 46 */
    res =asncs.x[n+12] +t;
    /* Max ULP is 0.505.  */
    return (m>0)?res:-res;
  }    /*   else  if (k < 0x3fef0000)    */
  /*--------------------0.96875 <= |x| < 1 --------------------------------*/
  else
  if (k<0x3ff00000)  {
    z = 0.5*((m>0)?(1.0-x):(1.0+x));
    v.x=z;
    k=v.i[HIGH_HALF];
    t=inroot[(k&0x001fffff)>>14]*powtwo[511-(k>>21)];
    r = kc_fma (-(t*t), z, 1.0); /* site asin 47 */
    t = t*kc_fma (r, kc_fma (r, kc_fma (r, rt3, rt2) /* site asin 48 */, rt1) /* site asin 49 */, rt0); /* site asin 50 */
    c=t*z;
    /* t=c*(1.5-0.5*t*c); : t holds the factor 1.5-0.5*t*c, and its product with c is fused into t+y below */
    t = kc_fma (-(0.5*t), c, 1.5); /* site asin 51 */
    y=(c+t24)-t24;
    cc = kc_fma (-y, y, z) /* site asin 52 */ / kc_fma (c, t, y); /* site asin 53 */
    p = kc_fma (z, f6, f5); /* site asin 54 */
    p = kc_fma (p, z, f4); /* site asin 55 */
    p = kc_fma (p, z, f3); /* site asin 56 */
    p = kc_fma (p, z, f2); /* site asin 57 */
    p = kc_fma (p, z, f1); /* site asin 58 */
    p = p*z;
    cor = kc_fma (-(2.0*(y+cc)), p, kc_fma (-2.0, cc, hp1.x) /* site asin 59 */); /* site asin 60 */
    res1 = kc_fma (-2.0, y, hp0.x); /* site asin 61 */
    res =res1 + cor;
    /* Max ULP is 0.5015.  */
    return (m>0)?res:-res;
  }    /*   else  if (k < 0x3ff00000)    */
  /*---------------------------- |x|>=1 -------------------------------*/
  else if (k==0x3ff00000 && u.i[LOW_HALF]==0) return (m>0)?hp0.x:-hp0.x;
  else
    return (x - x) / (x - x);
}
#ifndef __ieee754_asin
libm_alias_finite (__ieee754_asin, __asin)
#endif

/*******************************************************************/
/*                                                                 */
/*         End of arcsine,  below is arccosine                     */
/*                                                                 */
/*******************************************************************/

/* acos with max ULP of ~0.523 based on random sampling.  */
double
SECTION
__ieee754_acos(double x)
{
  double x2,xx,res1,p,t,res,r,cor,cc,y,c,z;
  mynumber u,v;
  int4 k,m,n;
  u.x = x;
  m = u.i[HIGH_HALF];
  k = 0x7fffffff&m;
  /*-------------------  |x|<2.77556*10^-17 ----------------------*/
  if (k < 0x3c880000) return hp0.x;

  /*-----------------  2.77556*10^-17 <= |x| < 2^-3 --------------*/
  else
  if (k < 0x3fc00000) {
    x2 = x*x;
    t = kc_fma (x2, f6, f5); /* site acos 1 */
    t = kc_fma (t, x2, f4); /* site acos 2 */
    t = kc_fma (t, x2, f3); /* site acos 3 */
    t = kc_fma (t, x2, f2); /* site acos 4 */
    t = kc_fma (t, x2, f1); /* site acos 5 */
    /* t = (...)*(x2*x); and the -t of cor are one fused multiply-add */
    r=hp0.x-x;
    cor = kc_fma (-t, x2*x, ((hp0.x-r)-x)+hp1.x); /* site acos 6 */
    res = r+cor;
    /* Max ULP is 0.502.  */
    return res;
  }    /*   else  if (k < 0x3fc00000)    */
  /*----------------------  0.125 <= |x| < 0.5 --------------------*/
  else
  if (k < 0x3fe00000) {
    if (k<0x3fd00000) n = 11*((k&0x000fffff)>>15);
    else n = 11*((k&0x000fffff)>>14)+352;
    if (m>0) xx = x - asncs.x[n];
    else xx = -x - asncs.x[n];
    /* t = asncs.x[n+1]*xx; and t+=p; are one fused multiply-add (below); the polynomial p is one statement per site */
    p = kc_fma (xx, asncs.x[n+6], asncs.x[n+5]); /* site acos 7 */
    p = kc_fma (xx, p, asncs.x[n+4]); /* site acos 8 */
    p = kc_fma (xx, p, asncs.x[n+3]); /* site acos 9 */
    p = kc_fma (xx, p, asncs.x[n+2]); /* site acos 10 */
    p = kc_fma (xx * xx, p, asncs.x[n+7]); /* site acos 11 */
    t = kc_fma (asncs.x[n+1], xx, p); /* site acos 12 */
    y = (m>0)?(hp0.x-asncs.x[n+8]):(hp0.x+asncs.x[n+8]);
    t = (m>0)?(hp1.x-t):(hp1.x+t);
    res = y+t;
   /* Max ULP is 0.51.  */
    return res;
  }    /*   else  if (k < 0x3fe00000)    */

  /*--------------------------- 0.5 <= |x| < 0.75 ---------------------*/
  else
  if (k < 0x3fe80000) {
    n = 1056+((k&0x000fe000)>>11)*3;
    if (m>0) {xx = x - asncs.x[n]; }
    else {xx = -x - asncs.x[n]; }
    /* t = asncs.x[n+1]*xx; and t+=p; are one fused multiply-add (below); the polynomial p is one statement per site */
    p = kc_fma (xx, asncs.x[n+7], asncs.x[n+6]); /* site acos 13 */
    p = kc_fma (xx, p, asncs.x[n+5]); /* site acos 14 */
    p = kc_fma (xx, p, asncs.x[n+4]); /* site acos 15 */
    p = kc_fma (xx, p, asncs.x[n+3]); /* site acos 16 */
    p = kc_fma (xx, p, asncs.x[n+2]); /* site acos 17 */
    p = kc_fma (xx * xx, p, asncs.x[n+8]); /* site acos 18 */
    t = kc_fma (asncs.x[n+1], xx, p); /* site acos 19 */
   y = (m>0)?(hp0.x-asncs.x[n+9]):(hp0.x+asncs.x[n+9]);
   t = (m>0)?(hp1.x-t):(hp1.x+t);
   res = y+t;
   /* Max ULP is 0.523 based on random sampling.  */
   return res;
  }    /*   else  if (k < 0x3fe80000)    */

/*------------------------- 0.75 <= |x| < 0.921875 -------------*/
  else
  if (k < 0x3fed8000) {
    n = 992+((k&0x000fe000)>>13)*13;
    if (m>0) {xx = x - asncs.x[n]; }
    else {xx = -x - asncs.x[n]; }
    /* t = asncs.x[n+1]*xx; and t+=p; are one fused multiply-add (below); the polynomial p is one statement per site */
    p = kc_fma (xx, asncs.x[n+8], asncs.x[n+7]); /* site acos 20 */
    p = kc_fma (xx, p, asncs.x[n+6]); /* site acos 21 */
    p = kc_fma (xx, p, asncs.x[n+5]); /* site acos 22 */
    p = kc_fma (xx, p, asncs.x[n+4]); /* site acos 23 */
    p = kc_fma (xx, p, asncs.x[n+3]); /* site acos 24 */
    p = kc_fma (xx, p, asncs.x[n+2]); /* site acos 25 */
    p = kc_fma (xx * xx, p, asncs.x[n+9]); /* site acos 26 */
    t = kc_fma (asncs.x[n+1], xx, p); /* site acos 27 */
    y = (m>0)?(hp0.x-asncs.x[n+10]):(hp0.x+asncs.x[n+10]);
    t = (m>0)?(hp1.x-t):(hp1.x+t);
    res = y+t;
   /* Max ULP is 0.523 based on random sampling.  */
    return res;
  }    /*   else  if (k < 0x3fed8000)    */

/*-------------------0.921875 <= |x| < 0.953125 ------------------*/
  else
  if (k < 0x3fee8000) {
    n = 884+((k&0x000fe000)>>13)*14;
    if (m>0) {xx = x - asncs.x[n]; }
    else {xx = -x - asncs.x[n]; }
    /* t = asncs.x[n+1]*xx; and t+=p; are one fused multiply-add (below); the polynomial p is one statement per site */
    p = kc_fma (xx, asncs.x[n+9], asncs.x[n+8]); /* site acos 28 */
    p = kc_fma (xx, p, asncs.x[n+7]); /* site acos 29 */
    p = kc_fma (xx, p, asncs.x[n+6]); /* site acos 30 */
    p = kc_fma (xx, p, asncs.x[n+5]); /* site acos 31 */
    p = kc_fma (xx, p, asncs.x[n+4]); /* site acos 32 */
    p = kc_fma (xx, p, asncs.x[n+3]); /* site acos 33 */
    p = kc_fma (xx, p, asncs.x[n+2]); /* site acos 34 */
    p = kc_fma (xx * xx, p, asncs.x[n+10]); /* site acos 35 */
    t = kc_fma (asncs.x[n+1], xx, p); /* site acos 36 */
    y = (m>0)?(hp0.x-asncs.x[n+11]):(hp0.x+asncs.x[n+11]);
    t = (m>0)?(hp1.x-t):(hp1.x+t);
    res = y+t;
   /* Max ULP is 0.523 based on random sampling.  */
    return res;
  }    /*   else  if (k < 0x3fee8000)    */

  /*--------------------0.953125 <= |x| < 0.96875 ----------------*/
  else
  if (k < 0x3fef0000) {
    n = 768+((k&0x000fe000)>>13)*15;
    if (m>0) {xx = x - asncs.x[n]; }
    else {xx = -x - asncs.x[n]; }
    /* t = asncs.x[n+1]*xx; and t+=p; are one fused multiply-add (below); the polynomial p is one statement per site */
    p = kc_fma (xx, asncs.x[n+10], asncs.x[n+9]); /* site acos 37 */
    p = kc_fma (xx, p, asncs.x[n+8]); /* site acos 38 */
    p = kc_fma (xx, p, asncs.x[n+7]); /* site acos 39 */
    p = kc_fma (xx, p, asncs.x[n+6]); /* site acos 40 */
    p = kc_fma (xx, p, asncs.x[n+5]); /* site acos 41 */
    p = kc_fma (xx, p, asncs.x[n+4]); /* site acos 42 */
    p = kc_fma (xx, p, asncs.x[n+3]); /* site acos 43 */
    p = kc_fma (xx, p, asncs.x[n+2]); /* site acos 44 */
    p = kc_fma (xx * xx, p, asncs.x[n+11]); /* site acos 45 */
    t = kc_fma (asncs.x[n+1], xx, p); /* site acos 46 */
    y = (m>0)?(hp0.x-asncs.x[n+12]):(hp0.x+asncs.x[n+12]);
   t = (m>0)?(hp1.x-t):(hp1.x+t);
   res = y+t;
   /* Max ULP is 0.523 based on random sampling.  */
   return res;
  }    /*   else  if (k < 0x3fef0000)    */
  /*-----------------0.96875 <= |x| < 1 ---------------------------*/

  else
  if (k<0x3ff00000)  {
    z = 0.5*((m>0)?(1.0-x):(1.0+x));
    v.x=z;
    k=v.i[HIGH_HALF];
    t=inroot[(k&0x001fffff)>>14]*powtwo[511-(k>>21)];
    r = kc_fma (-(t*t), z, 1.0); /* site acos 47 */
    t = t*kc_fma (r, kc_fma (r, kc_fma (r, rt3, rt2) /* site acos 48 */, rt1) /* site acos 49 */, rt0); /* site acos 50 */
    c=t*z;
    /* t=c*(1.5-0.5*t*c); : t holds the factor 1.5-0.5*t*c, and its product with c is fused into t+y below */
    t = kc_fma (-(0.5*t), c, 1.5); /* site acos 51 */
    y = kc_fma (-t27, c, kc_fma (t27, c, c) /* site acos 52 */); /* site acos 53 */
    cc = kc_fma (-y, y, z) /* site acos 54 */ / kc_fma (c, t, y); /* site acos 55 */
    p = kc_fma (z, f6, f5); /* site acos 56 */
    p = kc_fma (p, z, f4); /* site acos 57 */
    p = kc_fma (p, z, f3); /* site acos 58 */
    p = kc_fma (p, z, f2); /* site acos 59 */
    p = kc_fma (p, z, f1); /* site acos 60 */
    p = p*z;
    /* not fused in glibc's object: GCC computes the product (y+cc)*p of the two branches once, before the test, and adds it unfused */
    if (m<0) {
      cor = (hp1.x - cc)-(y+cc)*p;
      res1 = hp0.x - y;
      res =res1 + cor;
      /* Max ULP is 0.501.  */
      return (res+res);
    }
    else {
      cor = cc+p*(y+cc);
      res = y + cor;
      /* Max ULP is 0.515.  */
      return (res+res);
    }
  }    /*   else  if (k < 0x3ff00000)    */

  /*---------------------------- |x|>=1 -----------------------*/
  else
  if (k==0x3ff00000 && u.i[LOW_HALF]==0) return (m>0)?0:2.0*hp0.x;
  else
    return (x - x) / (x - x);
}
#ifndef __ieee754_acos
libm_alias_finite (__ieee754_acos, __acos)
#endif
