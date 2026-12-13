// SPDX-License-Identifier: GPL-3.0-only
// ProbeSessionHelper, the run phase (contract 3.1, hom): K/extras/probe.py:268-363, the session state, get_probe_params and the command_error
// handler (H.5), _probe and run_probe with the S1 seam (H.6). The constructor is in probe.cpp. See probe_impl.h.
#include "probe_impl.h"
#include "homing_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/probe_model.h>
#include <ph/kc/reactor.h>
#include <ph/kc/status.h>
#include <ph/kc/units/toolhead.h>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

// a real for a "%.Nf" text (the copy of probe.cpp's): Python's %-format prints every NaN as "nan", C's printf prints a NaN with its sign bit set as "-nan"
// (glibc), so a NaN loses its sign first; every other value, an infinity included, passes unchanged
double py_fmt_real(double v) { return std::isnan(v) ? std::fabs(v) : v; }

}  // namespace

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

// K/extras/probe.py:310-330
std::vector<double> ProbeSessionHelper::_probe(double speed) {
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    const double curtime = printer_.reactor().monotonic();
    const StatusVal status = toolhead->get_status(curtime);
    const StatusVal* homed_axes = status.find("homed_axes");
    if (homed_axes == nullptr) throw KcError("KeyError: 'homed_axes'");
    if (homed_axes->as_str().find('z') == std::string::npos) throw CommandError("Must home before probe");
    std::vector<double> pos = toolhead->get_position();
    pos.at(2) = z_position_;
    std::vector<double> epos;
    try {
        epos = probing_hook_ ? probing_hook_(pos, speed) : mcu_probe_->probing_move(pos, speed);
    } catch (const std::exception&) {   // except self.printer.command_error (D9: both types, one body)
        const std::optional<std::string> t = command_error_text(std::current_exception());
        if (!t) throw;
        std::string reason = *t;
        if (reason.find("Timeout during endstop homing") != std::string::npos) reason += HINT_TIMEOUT;
        throw CommandError(reason);
    }
    // Allow axis_twist_compensation to update results
    EventArgs args;
    args.object = &epos;
    printer_.send_event("probe:update_results", args);
    // Report results
    char text[1024];   // room for three reals of any magnitude (at most 317 characters each with six decimals)
    std::snprintf(text, sizeof text, "probe at %.3f,%.3f is z=%.6f", py_fmt_real(epos.at(0)), py_fmt_real(epos.at(1)), py_fmt_real(epos.at(2)));
    printer_.gcode().respond_info(text);
    return std::vector<double>(epos.begin(), epos.begin() + 3);
}

// K/extras/probe.py:331-359
void ProbeSessionHelper::run_probe(const ph::gc::GCodeCommand& gcmd) {
    // seam S1 (contract 4.14, D5): surface.py replaces this whole method by the model's height at the toolhead position (PC only)
    if (const ProbeModel* model = printer_.start_args().probe_model) {
        const std::vector<double> pos = printer_.lookup_as<ToolHead>("toolhead")->get_position();
        results_.push_back({pos.at(0), pos.at(1), model->z(pos.at(0), pos.at(1))});
        return;
    }
    if (!multi_probe_pending_) _probe_state_error();
    const ProbeParams params = get_probe_params(&gcmd);
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    const std::vector<double> probexy = toolhead->get_position();   // [:2]
    int retries = 0;
    std::vector<std::vector<double>> positions;
    const size_t sample_count = static_cast<size_t>(params.samples);
    while (positions.size() < sample_count) {
        // Probe position
        const std::vector<double> pos = _probe(params.probe_speed);
        positions.push_back(pos);
        // Check samples tolerance: max() and min() keep the first of equal values, as Python's do
        double zmax = positions[0][2], zmin = positions[0][2];
        for (const std::vector<double>& p : positions) {
            if (p[2] > zmax) zmax = p[2];
            if (p[2] < zmin) zmin = p[2];
        }
        if (zmax - zmin > params.samples_tolerance) {
            if (retries >= params.samples_tolerance_retries) throw CommandError("Probe samples exceed samples_tolerance");
            gcmd.respond_info("Probe samples exceed tolerance. Retrying...");
            retries += 1;
            positions.clear();
        }
        // Retract
        if (positions.size() < sample_count)
            toolhead->manual_move({probexy.at(0), probexy.at(1), pos[2] + params.sample_retract_dist}, params.lift_speed);
    }
    // Calculate result
    results_.push_back(calc_probe_z_average(positions, params.samples_result));
}

}  // namespace ph::kc
