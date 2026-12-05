/* SPDX-License-Identifier: GPL-3.0-only
 * Operation counters of the chip image: the 20 libgcc soft-double entry points of the step code, wrapped with -Wl,--wrap=__<name>
 * (main/CMakeLists.txt). Each __wrap___<name> counts one call in kc_ops[KO_*] and calls __real___<name>, the libgcc (ROM) routine.
 * Contract 5.4 GCH, counter table: the 18 symbols of F5 section C.3 plus __negdf2 and __unorddf2. */
#include <stdint.h>
#include <string.h>

#include "driver_core.h"

uint64_t kc_ops[KCP_NOPS];

#define WRAP2D(N, KO)                                          \
    double __real___##N(double, double);                       \
    double __wrap___##N(double a, double b) {                  \
        kc_ops[KO]++;                                          \
        return __real___##N(a, b);                             \
    }
#define WRAPCMP(N, KO)                                         \
    int __real___##N(double, double);                          \
    int __wrap___##N(double a, double b) {                     \
        kc_ops[KO]++;                                          \
        return __real___##N(a, b);                             \
    }
#define WRAP1(RT, AT, N, KO)                                   \
    RT __real___##N(AT);                                       \
    RT __wrap___##N(AT a) {                                    \
        kc_ops[KO]++;                                          \
        return __real___##N(a);                                \
    }

WRAP2D(adddf3, KO_ADD)
WRAP2D(subdf3, KO_SUB)
WRAP2D(muldf3, KO_MUL)
WRAP2D(divdf3, KO_DIV)
WRAP1(double, double, negdf2, KO_NEG)
WRAPCMP(eqdf2, KO_EQ)
WRAPCMP(nedf2, KO_NE)
WRAPCMP(ltdf2, KO_LT)
WRAPCMP(ledf2, KO_LE)
WRAPCMP(gtdf2, KO_GT)
WRAPCMP(gedf2, KO_GE)
WRAPCMP(unorddf2, KO_UNORD)
WRAP1(double, int, floatsidf, KO_I2D)
WRAP1(double, unsigned int, floatunsidf, KO_U2D)
WRAP1(double, long long, floatdidf, KO_LL2D)
WRAP1(double, unsigned long long, floatundidf, KO_ULL2D)
WRAP1(int, double, fixdfsi, KO_D2I)
WRAP1(long long, double, fixdfdi, KO_D2LL)
WRAP1(unsigned long long, double, fixunsdfdi, KO_D2ULL)
WRAP1(unsigned int, double, fixunsdfsi, KO_D2U)

/* The linker drops a wrapper that nothing references (--gc-sections), and __negdf2, __unorddf2 and __fixunsdfsi have no call site in the
 * step code (F5 section 0 item 7). kcp_ops_read takes the address of this array, which references all 20. */
const void* const kc_wrap_keep[] = {
    (void*)__wrap___adddf3,     (void*)__wrap___subdf3,     (void*)__wrap___muldf3,      (void*)__wrap___divdf3,
    (void*)__wrap___negdf2,     (void*)__wrap___eqdf2,      (void*)__wrap___nedf2,       (void*)__wrap___ltdf2,
    (void*)__wrap___ledf2,      (void*)__wrap___gtdf2,      (void*)__wrap___gedf2,       (void*)__wrap___unorddf2,
    (void*)__wrap___floatsidf,  (void*)__wrap___floatunsidf, (void*)__wrap___floatdidf,  (void*)__wrap___floatundidf,
    (void*)__wrap___fixdfsi,    (void*)__wrap___fixdfdi,    (void*)__wrap___fixunsdfdi,  (void*)__wrap___fixunsdfsi,
};

static const void* const* volatile keep_sink;

void kcp_ops_read(uint64_t out[KCP_NOPS]) {
    keep_sink = kc_wrap_keep;
    memcpy(out, kc_ops, sizeof kc_ops);
}
