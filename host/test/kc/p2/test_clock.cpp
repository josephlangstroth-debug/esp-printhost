// SPDX-License-Identifier: GPL-3.0-only
// P2.2: VirtualClock, RealClock and the kNow/kNever constants (unit prefix clock_).
#include "../kctest.h"
#include <ph/kc/clock.h>
using namespace ph::kc;

KC_TEST(clock_virtual_advance_is_a_double_add) { VirtualClock c(1.0); for (int i = 0; i < 3; i++) c.advance(0.001); KC_CHECK_BITS_EQ(c.monotonic(), ((1.0 + 0.001) + 0.001) + 0.001); }
KC_TEST(clock_advance_to_never_goes_back) { VirtualClock c(2.0); c.advance_to(1.0); KC_CHECK_BITS_EQ(c.monotonic(), 2.0); c.advance_to(3.5); KC_CHECK_BITS_EQ(c.monotonic(), 3.5); }
KC_TEST(clock_real_is_monotonic_and_ignores_advance) { RealClock c; double a = c.monotonic(); c.advance(100.0); double b = c.monotonic(); CHECK(b >= a && b - a < 10.0); }
KC_TEST(clock_constants) { KC_CHECK_BITS_EQ(kNow, 0.0); KC_CHECK_BITS_EQ(kNever, 1e16); }
