// SPDX-License-Identifier: GPL-3.0-only
// Current helper numerics of K/extras/tmc2130.py (TMCCurrentHelper._calc_current_bits, _calc_current_from_bits, _calc_current) through pynum.
#pragma once

namespace ph::kc {

constexpr double kTmcMaxCurrent = 2.000;   // tmc2130.py MAX_CURRENT

struct CurrentBits {
    bool vsense;
    int irun;
    int ihold;
};

// tmc2130.py:137-143; int(...) through py_int, clamped to 0..31. sense_resistor is the configured value (0.020 is added inside).
int tmc_current_bits(double current, double sense_resistor, bool vsense);
// tmc2130.py:144-149
double tmc_current_from_bits(int cs, double sense_resistor, bool vsense);
// tmc2130.py:150-162, including the irun == 31 retry with vsense false
CurrentBits tmc_calc_current(double run_current, double hold_current, double sense_resistor);

}  // namespace ph::kc
