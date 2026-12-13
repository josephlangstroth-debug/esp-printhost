// SPDX-License-Identifier: GPL-3.0-only
// io_tmccurrent_* (contract 6.3, F2b 6.4): the TMC current helper numerics of tmc2130.py:137-162 through pynum.
#include "../kctest.h"
#include "../../../src/kc/io/tmc_current.h"

using namespace ph::kc;

KC_TEST(io_tmccurrent_bits_owner_drivers) {
  CurrentBits x = tmc_calc_current(0.8, 2.0, 0.110);   KC_CHECK_EQ(x.vsense, true); KC_CHECK_EQ(x.irun, 25); KC_CHECK_EQ(x.ihold, 25);
  CurrentBits e = tmc_calc_current(0.707, 2.0, 0.110); KC_CHECK_EQ(e.vsense, true); KC_CHECK_EQ(e.irun, 22); KC_CHECK_EQ(e.ihold, 22);
  KC_CHECK_EQ(tmc_current_bits(0.8, 0.110, true), 25); }
KC_TEST(io_tmccurrent_vsense_retry_and_clamp) {
  CurrentBits a = tmc_calc_current(2.0, 2.0, 0.110); KC_CHECK_EQ(a.vsense, false); KC_CHECK_EQ(a.irun, 31); KC_CHECK_EQ(a.ihold, 31);
  CurrentBits b = tmc_calc_current(0.1, 2.0, 0.110); KC_CHECK_EQ(b.vsense, true); KC_CHECK_EQ(b.irun, 2); KC_CHECK_EQ(b.ihold, 2);
  CurrentBits c = tmc_calc_current(0.8, 0.4, 0.110); KC_CHECK_EQ(c.irun, 25); KC_CHECK_EQ(c.ihold, 12);
  KC_CHECK_EQ(tmc_current_bits(100.0, 0.110, true), 31); KC_CHECK_EQ(tmc_current_bits(0.001, 0.110, true), 0); }
KC_TEST(io_tmccurrent_from_bits_status_values) {   // the run_current and hold_current of the status, re-derived from the bits
  KC_CHECK_BITS_EQ(tmc_current_from_bits(25, 0.110, true), 0x1.974b2334f2345p-1); KC_CHECK_BITS_EQ(tmc_current_from_bits(22, 0.110, true), 0x1.684c50601155bp-1); }
