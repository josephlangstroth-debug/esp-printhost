// SPDX-License-Identifier: GPL-3.0-only
// MoveSplitter of K/extras/bed_mesh.py:1294-1355, the run phase (contract 3.1, msh; B.7): initialize, build_move, _calc_z_offset, _set_next_move and split.
// The constructor (the two reads) is in bed_mesh.cpp. Every expression keeps Python's left-to-right order (the core builds with -ffp-contract=off).
// See bed_mesh_impl.h.
#include "bed_mesh_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/pynum.h>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

namespace ph::kc {

namespace {

// K/extras/bed_mesh.py:39-40
double lerp(double t, double v0, double v1) { return (1. - t) * v0 + t * v1; }

}  // namespace

// K/extras/bed_mesh.py:1303-1305
void MoveSplitter::initialize(ZMesh* mesh, double fade_offset_in) {
    z_mesh_ = mesh;
    fade_offset = fade_offset_in;
}

// K/extras/bed_mesh.py:1306-1316
void MoveSplitter::build_move(const std::vector<double>& prev, const std::vector<double>& next, double factor) {
    prev_pos_ = prev;
    next_pos_ = next;
    current_pos_ = prev;
    z_factor_ = factor;
    z_offset_ = calc_z_offset(prev);
    traverse_complete_ = false;
    distance_checked_ = 0.;
    double axes_d[4];
    for (size_t i = 0; i < 4; i++) axes_d[i] = next_pos_.at(i) - prev_pos_.at(i);
    std::vector<double> squares;
    for (size_t i = 0; i < 3; i++) squares.push_back(axes_d[i] * axes_d[i]);
    total_move_length_ = pynum::py_sqrt(pynum::py_sum(squares));
    for (size_t i = 0; i < 4; i++) axis_move_[i] = !bed_mesh_isclose(axes_d[i], 0., 1e-09, 1e-10);
}

// K/extras/bed_mesh.py:1317-1320
double MoveSplitter::calc_z_offset(const std::vector<double>& pos) const {
    const double z = z_mesh_->calc_z(pos.at(0), pos.at(1));
    const double offset = fade_offset;
    return z_factor_ * (z - offset) + offset;
}

// K/extras/bed_mesh.py:1321-1330
void MoveSplitter::set_next_move(double distance_from_prev) {
    const double t = pynum::py_div(distance_from_prev, total_move_length_);
    if (t > 1. || t < 0.) throw CommandError("bed_mesh: Slice distance is negative or greater than entire move length");
    for (size_t i = 0; i < 4; i++)
        if (axis_move_[i]) current_pos_.at(i) = lerp(t, prev_pos_.at(i), next_pos_.at(i));
}

// K/extras/bed_mesh.py:1331-1355
std::optional<std::vector<double>> MoveSplitter::split() {
    if (traverse_complete_) return std::nullopt;   // Traverse complete
    if (axis_move_[0] || axis_move_[1]) {
        // X and/or Y axis move, traverse if necessary
        while (distance_checked_ + move_check_distance < total_move_length_) {
            distance_checked_ += move_check_distance;
            set_next_move(distance_checked_);
            const double next_z = calc_z_offset(current_pos_);
            if (std::fabs(next_z - z_offset_) >= split_delta_z) {
                z_offset_ = next_z;
                return std::vector<double>{current_pos_.at(0), current_pos_.at(1), current_pos_.at(2) + z_offset_, current_pos_.at(3)};
            }
        }
    }
    // end of move reached
    current_pos_ = next_pos_;
    z_offset_ = calc_z_offset(current_pos_);
    // Its okay to add Z-Offset to the final move, since it will not be used again.
    current_pos_.at(2) += z_offset_;
    traverse_complete_ = true;
    return current_pos_;
}

}  // namespace ph::kc
