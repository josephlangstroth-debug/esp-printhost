// SPDX-License-Identifier: GPL-3.0-only
// ProbePointsHelper (contract 6.2, N.13): K/extras/probe.py:376-485: the constructor (the reads of the points list, horizontal_move_z and speed), the state of
// the helper and its four small methods; plan 3 (contract 4.17, hom H.10): the finalize callback, start_probe and the automatic probing loop (the bodies are in
// probe_points.cpp); the manual branch is a shell of plan 4 (it needs ManualProbeHelper). Private to host/src/kc/motion; tests reach it through this header
// and bed_mesh_impl.h, so every accessor a test names is public here.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include "ph/gcode_rt/command.h"

namespace ph::kc {

using Point2 = std::pair<double, double>;   // a probe point: Python's [x, y]
// plan 3 (contract 4.17, hom): the finalize callback msh's ProbeManager binds; true = the Python's "retry"
using FinalizeFn = std::function<bool(const std::vector<double>& offsets, const std::vector<std::vector<double>>& positions)>;

class ProbePointsHelper {
public:
    // :377-395: the points list is read when there is no default list or the option is present (`get('points', None)` first, then the required getlists with
    // count 2), then horizontal_move_z (default 5.) and speed (default 50., above 0.)
    ProbePointsHelper(Config& config, std::optional<std::vector<Point2>> default_points) : printer_(&config.get_printer()), name_(config.get_name()) {
        const bool have_default = default_points.has_value();
        if (have_default) probe_points_ = std::move(*default_points);
        if (!have_default || !is_none(config.get("points", Dflt(PyVal::none())))) {
            const PyVal rows = config.getlists("points", std::nullopt, {",", "\n"}, 2, ElemKind::Float);
            probe_points_.clear();
            for (const PyVal& row : as_list(rows)) {
                const std::vector<PyVal>& xy = as_list(row);
                probe_points_.emplace_back(as_real(xy.at(0)), as_real(xy.at(1)));
            }
        }
        default_horizontal_move_z_ = as_real(config.getfloat("horizontal_move_z", Dflt(PyVal::real(5.))));
        speed_ = as_real(config.getfloat("speed", Dflt(PyVal::real(50.)), {}, {}, PyNum::real(0.)));
        lift_speed_ = speed_;
    }

    // :396-398: ConfigError "Need at least <n> probe points for <section>"
    void minimum_points(int n) const {
        if (static_cast<int>(probe_points_.size()) < n)
            throw ConfigError("Need at least " + std::to_string(n) + " probe points for " + name_);
    }
    // :399-401
    void update_probe_points(std::vector<Point2> points, int min_points) {
        probe_points_ = std::move(points);
        minimum_points(min_points);
    }
    void use_xy_offsets(bool use_offsets) { use_offsets_ = use_offsets; }   // :402-403
    double get_lift_speed() const { return lift_speed_; }                   // :404-405
    // ---- plan 3 (contract 4.17, hom H.10; probe_points.cpp) ----
    void set_finalize_callback(FinalizeFn fn);                                    // probe.py:377 takes it in the constructor; plan 2's constructor stays and msh binds this
    // probe.py:433-468 (const: Changes 75; the body only reads gcmd): verify_no_manual_probe, the probe (lookup_object("probe", None)), METHOD lower-cased,
    // HORIZONTAL_MOVE_Z over the default; no probe or METHOD manual is the plan 4 shell of _manual_probe_start; otherwise lift_speed and the offsets of the
    // probe, the z_offset check (a command error before any move), then one probe session: the raise at the top of every pass, the callback once every point is
    // probed (true = retry: probing restarts at point 0), the move to the next point and run_probe
    void start_probe(const ph::gc::GCodeCommand& gcmd);

    const std::vector<Point2>& probe_points() const { return probe_points_; }
    double default_horizontal_move_z() const { return default_horizontal_move_z_; }
    double speed() const { return speed_; }
    bool use_offsets() const { return use_offsets_; }
    const std::string& name() const { return name_; }

private:
    Printer* printer_;                              // probe.py:383 (config.get_printer())
    std::string name_;
    std::vector<Point2> probe_points_;
    double default_horizontal_move_z_ = 5.;
    double speed_ = 50.;
    bool use_offsets_ = false;
    double lift_speed_ = 50.;                       // the probing state of :398-401: the speed, zero offsets, no manual results
    std::vector<double> probe_offsets_{0, 0, 0};   // probe.py:398, then the probe's get_offsets() (:450)
    double horizontal_move_z_ = 5.;                 // set by start_probe (probe.py:439-440)
    FinalizeFn finalize_;                           // probe.py:384 (finalize_callback); empty until set_finalize_callback

    void _move(const std::vector<std::optional<double>>& coord, double speed);   // probe.py:411-412: the toolhead's manual_move
    void _raise_tool(bool is_first = false);        // probe.py:413-418: to horizontal_move_z, at the full speed for the first probe position, else at lift_speed
    bool _invoke_callback(const std::vector<std::vector<double>>& results);   // probe.py:419-425: get_last_move_time, then the callback; true = done (not a retry)
    void _move_next(int probe_num);                 // probe.py:426-432: to the xy of the point (minus the probe's xy offsets with use_offsets), at speed
    void _manual_probe_start();                     // probe.py:469-480: NotPortedError("ProbePointsHelper._manual_probe_start", 4): it needs ManualProbeHelper
};

}  // namespace ph::kc
