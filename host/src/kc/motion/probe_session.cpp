// SPDX-License-Identifier: GPL-3.0-only
// ProbeSessionHelper, the run phase (contract 3.1, hom): K/extras/probe.py:268-309 and 360-363, the session state, get_probe_params and the command_error
// handler (H.5). The constructor is in probe.cpp. See probe_impl.h.
#include "probe_impl.h"
#include <ph/kc/errors.h>
#include <exception>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

// K/extras/probe.py:268-273: a failure of end_probe_session is swallowed (the Python logs it under a bare except)
void ProbeSessionHelper::_handle_command_error() {
    if (multi_probe_pending_) {
        try {
            end_probe_session();
        } catch (const NotPortedError&) {   // D10: a shell is not the bare except, it fails loudly (contract 4.4)
            throw;
        } catch (const std::exception&) {   // "Multi-probe end"
        }
    }
}

// K/extras/probe.py:274-276
void ProbeSessionHelper::_probe_state_error() const { throw CommandError("Internal probe error - start/end probe session mismatch"); }

// K/extras/probe.py:277-283
ProbeSessionHelper& ProbeSessionHelper::start_probe_session(const ph::gc::GCodeCommand&) {
    if (multi_probe_pending_) _probe_state_error();
    mcu_probe_->multi_probe_begin();
    multi_probe_pending_ = true;
    results_.clear();
    return *this;
}

// K/extras/probe.py:284-289
void ProbeSessionHelper::end_probe_session() {
    if (!multi_probe_pending_) _probe_state_error();
    results_.clear();
    multi_probe_pending_ = false;
    mcu_probe_->multi_probe_end();
}

// K/extras/probe.py:290-309: the getters in the Python order, so the first bad parameter is the one reported
ProbeParams ProbeSessionHelper::get_probe_params(const ph::gc::GCodeCommand* gcmd) const {
    const ph::gc::GCodeCommand& g = gcmd != nullptr ? *gcmd : dummy_gcode_cmd_;
    ProbeParams params;
    params.probe_speed = g.get_float_or("PROBE_SPEED", speed_, {}, {}, 0.);
    params.lift_speed = g.get_float_or("LIFT_SPEED", lift_speed_, {}, {}, 0.);
    params.samples = static_cast<int>(g.get_int_or("SAMPLES", sample_count_, 1));
    params.sample_retract_dist = g.get_float_or("SAMPLE_RETRACT_DIST", sample_retract_dist_, {}, {}, 0.);
    params.samples_tolerance = g.get_float_or("SAMPLES_TOLERANCE", samples_tolerance_, 0.);
    params.samples_tolerance_retries = static_cast<int>(g.get_int_or("SAMPLES_TOLERANCE_RETRIES", samples_retries_, 0));
    const std::optional<std::string> result = g.get_opt("SAMPLES_RESULT");
    params.samples_result = result ? *result : samples_result_;
    return params;
}

// K/extras/probe.py:360-363
std::vector<std::vector<double>> ProbeSessionHelper::pull_probed_results() {
    std::vector<std::vector<double>> res = std::move(results_);
    results_.clear();
    return res;
}

}  // namespace ph::kc
