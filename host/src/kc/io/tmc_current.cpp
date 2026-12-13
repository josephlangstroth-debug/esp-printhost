// SPDX-License-Identifier: GPL-3.0-only
// Port of TMCCurrentHelper._calc_current_bits, _calc_current_from_bits and _calc_current (K/extras/tmc2130.py:137-162), in the operation order
// of the Python; math.sqrt(2.) is called at each use and int() goes through py_int (D40 sites tmc2130.py:142 and 149).
#include "tmc_current.h"
#include <ph/kc/pynum.h>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ph::kc {

int tmc_current_bits(double current, double sense_resistor, bool vsense) {
    using namespace pynum;
    double sr = sense_resistor + 0.020;
    double vref = 0.32;
    if (vsense) vref = 0.18;
    int64_t cs = py_int(py_div(32. * sr * current * py_sqrt(2.), vref) + .5) - 1;
    return static_cast<int>(std::max<int64_t>(0, std::min<int64_t>(31, cs)));
}

double tmc_current_from_bits(int cs, double sense_resistor, bool vsense) {
    using namespace pynum;
    double sr = sense_resistor + 0.020;
    double vref = 0.32;
    if (vsense) vref = 0.18;
    return py_div((cs + 1) * vref, 32. * sr * py_sqrt(2.));
}

CurrentBits tmc_calc_current(double run_current, double hold_current, double sense_resistor) {
    bool vsense = true;
    int irun = tmc_current_bits(run_current, sense_resistor, true);
    if (irun == 31) {
        double cur = tmc_current_from_bits(irun, sense_resistor, true);
        if (cur < run_current) {
            int irun2 = tmc_current_bits(run_current, sense_resistor, false);
            double cur2 = tmc_current_from_bits(irun2, sense_resistor, false);
            if (std::fabs(run_current - cur2) < std::fabs(run_current - cur)) {
                vsense = false;
                irun = irun2;
            }
        }
    }
    int ihold = tmc_current_bits(pynum::py_min(hold_current, run_current), sense_resistor, vsense);
    return CurrentBits{vsense, irun, ihold};
}

}  // namespace ph::kc
