// SPDX-License-Identifier: GPL-3.0-only
// ProbePointsHelper, the run phase (contract 4.17, hom H.10): K/extras/probe.py:384, 411-480: the finalize callback, start_probe and the automatic probing loop;
// the manual branch (_manual_probe_start) is a shell of plan 4. See probe_points_impl.h.
#include "probe_points_impl.h"
#include "manual_probe_impl.h"
#include "probe_impl.h"
#include <ph/cfg/pyrules.h>
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/toolhead.h>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

// K/extras/probe.py:384: the finalize callback (plan 2's constructor stays; msh binds it here)
void ProbePointsHelper::set_finalize_callback(FinalizeFn fn) { finalize_ = std::move(fn); }

// K/extras/probe.py:411-412
void ProbePointsHelper::_move(const std::vector<std::optional<double>>& coord, double speed) {
    printer_->lookup_as<ToolHead>("toolhead")->manual_move(coord, speed);
}

// K/extras/probe.py:413-418: full speed to the first probe position, lift_speed otherwise
void ProbePointsHelper::_raise_tool(bool is_first) {
    const double speed = is_first ? speed_ : lift_speed_;
    _move({std::nullopt, std::nullopt, horizontal_move_z_}, speed);
}

// K/extras/probe.py:419-425: flush the lookahead queue, then the callback; its true is the Python's "retry", so done is its negation
bool ProbePointsHelper::_invoke_callback(const std::vector<std::vector<double>>& results) {
    printer_->lookup_as<ToolHead>("toolhead")->get_last_move_time();
    if (!finalize_) throw KcError("ProbePointsHelper: no finalize callback");
    const bool retry = finalize_(probe_offsets_, results);
    return !retry;
}

// K/extras/probe.py:426-432: the two-element coordinate of the next xy probe point
void ProbePointsHelper::_move_next(int probe_num) {
    const Point2& point = probe_points_.at(static_cast<size_t>(probe_num));
    double x = point.first, y = point.second;
    if (use_offsets_) {
        x -= probe_offsets_.at(0);
        y -= probe_offsets_.at(1);
    }
    _move({x, y}, speed_);
}

// K/extras/probe.py:433-468
void ProbePointsHelper::start_probe(const ph::gc::GCodeCommand& gcmd) {
    verify_no_manual_probe(*printer_);
    // Lookup objects: lookup_object('probe', None) writes no row; a probe object of another class is the KcError of lookup_as
    std::shared_ptr<PrinterProbe> probe;
    if (printer_->lookup_object("probe", nullptr)) probe = printer_->lookup_as<PrinterProbe>("probe");
    const std::optional<std::string> method_arg = gcmd.get_opt("METHOD");
    const std::string method = ph::cfg::ascii_lower(method_arg ? *method_arg : std::string("automatic"));
    horizontal_move_z_ = gcmd.get_float_or("HORIZONTAL_MOVE_Z", default_horizontal_move_z_);
    if (!probe || method == "manual") {
        // Manual probe (manual_results, :445, belongs to the plan 4 branch)
        lift_speed_ = speed_;
        probe_offsets_ = {0., 0., 0.};
        _manual_probe_start();
        return;
    }
    // Perform automatic probing
    lift_speed_ = probe->get_probe_params(&gcmd).lift_speed;
    probe_offsets_ = probe->get_offsets();
    if (horizontal_move_z_ < probe_offsets_.at(2)) throw ph::gc::CommandError("horizontal_move_z can't be less than probe's z_offset");   // gcmd.error
    ProbeSessionHelper& probe_session = probe->start_probe_session(gcmd);
    int probe_num = 0;
    while (true) {
        _raise_tool(probe_num == 0);
        if (probe_num >= static_cast<int>(probe_points_.size())) {
            const std::vector<std::vector<double>> results = probe_session.pull_probed_results();
            const bool done = _invoke_callback(results);
            if (done) break;
            // Caller wants a "retry" - restart probing
            probe_num = 0;
        }
        _move_next(probe_num);
        probe_session.run_probe(gcmd);
        probe_num += 1;
    }
    probe_session.end_probe_session();
}

// K/extras/probe.py:469-480: the interactive ManualProbeHelper is plan 4 (contract 7.1, Changes 71)
void ProbePointsHelper::_manual_probe_start() { throw NotPortedError("ProbePointsHelper._manual_probe_start", 4); }

}  // namespace ph::kc
