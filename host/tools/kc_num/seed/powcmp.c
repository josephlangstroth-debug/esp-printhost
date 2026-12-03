/* writes pow/exp/log results of a deterministic input set as raw little-endian doubles: argv[1] = output file */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
static uint64_t s = 0x9E3779B97F4A7C15ull;
static uint64_t rnd(void){ s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
static double u01(void){ return (double)(rnd() >> 11) * (1.0/9007199254740992.0); }
int main(int argc, char **argv){
  const int N = 2000000;
  volatile double e2 = 2.0, e3 = 3.0, e13 = 1.0/3.0;
  FILE *f = fopen(argv[1], "wb");
  double buf[8];
  for (int i = 0; i < N; i++){
    double x  = exp(0) * (1e-3 + u01()*1e4);                 /* 1e-3 .. 1e4 */
    double xr = u01()*600.0;                                  /* 0 .. 600 */
    double lx = 1e-9 + u01()*1e9;
    double ex = (u01()-0.5)*100.0;                            /* -50 .. 50 */
    double yy = 0.5 + u01()*3.0;                              /* exponent 0.5 .. 3.5 */
    buf[0] = pow(x, e2); buf[1] = pow(x, e3); buf[2] = pow(xr+0.001, e13);
    buf[3] = exp(ex); buf[4] = log(lx); buf[5] = pow(x, yy); buf[6] = pow(x*1e-5, 2.0*yy); buf[7] = x*x;
    fwrite(buf, sizeof buf, 1, f);
  }
  fclose(f); return 0;
}
