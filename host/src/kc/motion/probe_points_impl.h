// SPDX-License-Identifier: GPL-3.0-only
// ProbePointsHelper (contract 6.2, N.13): K/extras/probe.py:376-405, the constructor path only: the reads of the points list, horizontal_move_z and speed, the
// state of the helper and its four small methods. start_probe, finalize and the probing loop run after the cut and belong to plan 3. Private to host/src/kc/motion;
// tests reach it through bed_mesh_impl.h, so every accessor a test names is public here.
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
    ProbePointsHelper(Config& config, std::optional<std::vector<Point2>> default_points) : name_(config.get_name()) {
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
    // ---- plan 3 (contract 4.17, hom; probe_points.cpp): NotPortedError("ProbePointsHelper.<fn>", 3) stubs of T0.7 ----
    void set_finalize_callback(FinalizeFn fn);                                    // probe.py:377 takes it in the constructor; plan 2's constructor stays and msh binds this
    void start_probe(const ph::gc::GCodeCommand& gcmd);                           // probe.py:433-468 (const: Changes 75; the body only reads gcmd)

    const std::vector<Point2>& probe_points() const { return probe_points_; }
    double default_horizontal_move_z() const { return default_horizontal_move_z_; }
    double speed() const { return speed_; }
    bool use_offsets() const { return use_offsets_; }
    const std::string& name() const { return name_; }

private:
    std::string name_;
    std::vector<Point2> probe_points_;
    double default_horizontal_move_z_ = 5.;
    double speed_ = 50.;
    bool use_offsets_ = false;
    double lift_speed_ = 50.;                       // the probing state of :398-401: the speed, zero offsets, no manual results
};

}  // namespace ph::kc
