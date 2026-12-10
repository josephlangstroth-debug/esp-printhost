// SPDX-License-Identifier: GPL-3.0-only
// ZMesh of K/extras/bed_mesh.py:1358-1673, the run phase (contract 3.1, msh): the construction, build_mesh, the three samplers and the accessors (B.4).
// Every expression keeps Python's left-to-right order (the core builds with -ffp-contract=off); the integer % and // are py_mod_i and py_floordiv_i.
// See bed_mesh_impl.h.
#include "bed_mesh_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/pynum.h>
#include <ph/kc/pyval.h>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

// params[key] of the dict: a missing key is Python's KeyError, whose text is the repr of the key
const PyVal& param(const MeshParamList& params, const char* key) {
    for (const auto& kv : params)
        if (kv.first == key) return kv.second;
    throw std::out_of_range(std::string("'") + key + "'");
}

int param_int(const MeshParamList& params, const char* key) { return static_cast<int>(as_int(param(params, key))); }

int mod_i(int a, int b) { return static_cast<int>(pynum::py_mod_i(a, b)); }
int floordiv_i(int a, int b) { return static_cast<int>(pynum::py_floordiv_i(a, b)); }

}  // namespace

ZMesh::ZMesh(const MeshParamList& params, std::optional<std::string> name, Yield yield) : yield_(std::move(yield)) {
    // :1361: name or "adaptive-%X" % (id(self),)
    if (name && !name->empty()) {
        profile_name_ = *name;
    } else {
        char buf[48];
        std::snprintf(buf, sizeof buf, "adaptive-%llX", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(this)));
        profile_name_ = buf;
    }
    mesh_params_ = params;
    // :1367-1370 (the debug log lines are not kept)
    mesh_x_min_ = as_real(param(params, "min_x"));
    mesh_x_max_ = as_real(param(params, "max_x"));
    mesh_y_min_ = as_real(param(params, "min_y"));
    mesh_y_max_ = as_real(param(params, "max_y"));
    // :1376-1382: interpolation_algos.get(params['algo'])
    const std::string& algo = as_str(param(params, "algo"));
    if (algo == "lagrange") algo_ = Algo::Lagrange;
    else if (algo == "bicubic") algo_ = Algo::Bicubic;
    else if (algo == "direct") algo_ = Algo::Direct;
    else algo_ = Algo::None;
    // :1383-1397
    const int mesh_x_pps = param_int(params, "mesh_x_pps");
    const int mesh_y_pps = param_int(params, "mesh_y_pps");
    const int px_cnt = param_int(params, "x_count");
    const int py_cnt = param_int(params, "y_count");
    mesh_x_count_ = (px_cnt - 1) * mesh_x_pps + px_cnt;
    mesh_y_count_ = (py_cnt - 1) * mesh_y_pps + py_cnt;
    x_mult_ = mesh_x_pps + 1;
    y_mult_ = mesh_y_pps + 1;
    mesh_x_dist_ = pynum::py_div(mesh_x_max_ - mesh_x_min_, static_cast<double>(mesh_x_count_ - 1));
    mesh_y_dist_ = pynum::py_div(mesh_y_max_ - mesh_y_min_, static_cast<double>(mesh_y_count_ - 1));
}

void ZMesh::set_yield(Yield yield) { yield_ = std::move(yield); }

void ZMesh::reactor_yield() {
    if (yield_) yield_();
}

const Matrix& ZMesh::mesh_matrix() const {
    static const Matrix kNone;
    if (aliased_) return probed_matrix();
    return mesh_matrix_ ? *mesh_matrix_ : kNone;
}

const Matrix& ZMesh::probed_matrix() const {
    static const Matrix kNone;
    return probed_matrix_ ? *probed_matrix_ : kNone;
}

void ZMesh::build_mesh(const Matrix& z_matrix) {
    probed_matrix_ = z_matrix;
    switch (algo_) {
        case Algo::Lagrange: sample_lagrange(*probed_matrix_); break;
        case Algo::Bicubic: sample_bicubic(*probed_matrix_); break;
        case Algo::Direct: sample_direct(*probed_matrix_); break;
        case Algo::None: throw KcError("'NoneType' object is not callable");   // self._sample is None
    }
    reactor_yield();
}

double ZMesh::get_x_coordinate(int index) const { return mesh_x_min_ + mesh_x_dist_ * static_cast<double>(index); }

double ZMesh::get_y_coordinate(int index) const { return mesh_y_min_ + mesh_y_dist_ * static_cast<double>(index); }

void ZMesh::sample_direct(const Matrix&) {
    // self.mesh_matrix = z_matrix: z_matrix is self.probed_matrix here, so both names hold one list
    mesh_matrix_.reset();
    aliased_ = true;
}

Matrix ZMesh::spread_probed(const Matrix& z_matrix) const {
    // [[0. if ((i % x_mult) or (j % y_mult)) else z_matrix[j//y_mult][i//x_mult] for i in range(mesh_x_count)] for j in range(mesh_y_count)]
    Matrix m;
    for (int j = 0; j < mesh_y_count_; j++) {
        std::vector<double> row;
        for (int i = 0; i < mesh_x_count_; i++) {
            if (mod_i(i, x_mult_) != 0 || mod_i(j, y_mult_) != 0) row.push_back(0.);
            else row.push_back(z_matrix.at(static_cast<size_t>(floordiv_i(j, y_mult_))).at(static_cast<size_t>(floordiv_i(i, x_mult_))));
        }
        m.push_back(std::move(row));
    }
    return m;
}

void ZMesh::sample_lagrange(const Matrix& z_matrix) {
    const int x_mult = x_mult_;
    const int y_mult = y_mult_;
    mesh_matrix_ = spread_probed(z_matrix);
    Matrix& mm = *mesh_matrix_;
    const auto pts = get_lagrange_coords();
    const std::vector<double>& xpts = pts.first;
    const std::vector<double>& ypts = pts.second;
    // Interpolate X coordinates
    for (int i = 0; i < mesh_y_count_; i++) {
        // only interpolate X-rows that have probed coordinates
        if (mod_i(i, y_mult) != 0) continue;
        for (int j = 0; j < mesh_x_count_; j++) {
            if (mod_i(j, x_mult) == 0) continue;
            const double x = get_x_coordinate(j);
            mm[static_cast<size_t>(i)][static_cast<size_t>(j)] = calc_lagrange(xpts, x, i, 0);
        }
    }
    // Interpolate Y coordinates
    for (int i = 0; i < mesh_x_count_; i++) {
        for (int j = 0; j < mesh_y_count_; j++) {
            if (mod_i(j, y_mult) == 0) continue;
            const double y = get_y_coordinate(j);
            mm[static_cast<size_t>(j)][static_cast<size_t>(i)] = calc_lagrange(ypts, y, i, 1);
        }
    }
}

std::pair<std::vector<double>, std::vector<double>> ZMesh::get_lagrange_coords() const {
    std::vector<double> xpts;
    std::vector<double> ypts;
    const int x_count = param_int(mesh_params_, "x_count");
    const int y_count = param_int(mesh_params_, "y_count");
    for (int i = 0; i < x_count; i++) xpts.push_back(get_x_coordinate(i * x_mult_));
    for (int j = 0; j < y_count; j++) ypts.push_back(get_y_coordinate(j * y_mult_));
    return {xpts, ypts};
}

double ZMesh::calc_lagrange(const std::vector<double>& lpts, double c, int vec, int axis) const {
    const Matrix& mm = *mesh_matrix_;
    const size_t pt_cnt = lpts.size();
    double total = 0.;
    for (size_t i = 0; i < pt_cnt; i++) {
        double n = 1.;
        double d = 1.;
        for (size_t j = 0; j < pt_cnt; j++) {
            if (j == i) continue;
            n *= (c - lpts[j]);
            d *= (lpts[i] - lpts[j]);
        }
        const int ii = static_cast<int>(i);
        double z;
        if (axis == 0) {
            // Calc X-Axis
            z = mm.at(static_cast<size_t>(vec)).at(static_cast<size_t>(ii * x_mult_));
        } else {
            // Calc Y-Axis
            z = mm.at(static_cast<size_t>(ii * y_mult_)).at(static_cast<size_t>(vec));
        }
        total += z * n / d;
    }
    return total;
}

void ZMesh::sample_bicubic(const Matrix& z_matrix) {
    // should work for any number of probe points above 3x3
    const int x_mult = x_mult_;
    const int y_mult = y_mult_;
    const double c = as_real(param(mesh_params_, "tension"));
    mesh_matrix_ = spread_probed(z_matrix);
    Matrix& mm = *mesh_matrix_;
    reactor_yield();
    // Interpolate X values
    for (int y = 0; y < mesh_y_count_; y++) {
        if (mod_i(y, y_mult) != 0) continue;
        for (int x = 0; x < mesh_x_count_; x++) {
            if (mod_i(x, x_mult) == 0) continue;
            const CtlPts pts = get_x_ctl_pts(x, y);
            mm[static_cast<size_t>(y)][static_cast<size_t>(x)] = cardinal_spline(pts, c);
        }
        reactor_yield();
    }
    // Interpolate Y values
    for (int x = 0; x < mesh_x_count_; x++) {
        for (int y = 0; y < mesh_y_count_; y++) {
            if (mod_i(y, y_mult) == 0) continue;
            const CtlPts pts = get_y_ctl_pts(x, y);
            mm[static_cast<size_t>(y)][static_cast<size_t>(x)] = cardinal_spline(pts, c);
        }
        reactor_yield();
    }
}

// Python's negative indexes never arise here: a mesh too small for them fails first on an index past the end (std::out_of_range, Python's IndexError)
ZMesh::CtlPts ZMesh::get_x_ctl_pts(int x, int y) const {
    // Fetch control points and t for a X value in the mesh
    const int x_mult = x_mult_;
    const std::vector<double>& x_row = mesh_matrix_->at(static_cast<size_t>(y));
    const int last_pt = mesh_x_count_ - 1 - x_mult;
    auto at = [&x_row](int k) { return x_row.at(static_cast<size_t>(k)); };
    CtlPts p{};
    if (x < x_mult) {
        p.p0 = p.p1 = at(0);
        p.p2 = at(x_mult);
        p.p3 = at(2 * x_mult);
        p.t = static_cast<double>(x) / static_cast<double>(x_mult);
    } else if (x > last_pt) {
        p.p0 = at(last_pt - x_mult);
        p.p1 = at(last_pt);
        p.p2 = p.p3 = at(last_pt + x_mult);
        p.t = static_cast<double>(x - last_pt) / static_cast<double>(x_mult);
    } else {
        bool found = false;
        for (int i = x_mult; i < last_pt; i += x_mult) {
            if (x > i && x < (i + x_mult)) {
                p.p0 = at(i - x_mult);
                p.p1 = at(i);
                p.p2 = at(i + x_mult);
                p.p3 = at(i + 2 * x_mult);
                p.t = static_cast<double>(x - i) / static_cast<double>(x_mult);
                found = true;
                break;
            }
        }
        if (!found) throw BedMeshError("bed_mesh: Error finding x control points");
    }
    return p;
}

ZMesh::CtlPts ZMesh::get_y_ctl_pts(int x, int y) const {
    // Fetch control points and t for a Y value in the mesh
    const int y_mult = y_mult_;
    const int last_pt = mesh_y_count_ - 1 - y_mult;
    const Matrix& y_col = *mesh_matrix_;
    auto at = [&y_col, x](int k) { return y_col.at(static_cast<size_t>(k)).at(static_cast<size_t>(x)); };
    CtlPts p{};
    if (y < y_mult) {
        p.p0 = p.p1 = at(0);
        p.p2 = at(y_mult);
        p.p3 = at(2 * y_mult);
        p.t = static_cast<double>(y) / static_cast<double>(y_mult);
    } else if (y > last_pt) {
        p.p0 = at(last_pt - y_mult);
        p.p1 = at(last_pt);
        p.p2 = p.p3 = at(last_pt + y_mult);
        p.t = static_cast<double>(y - last_pt) / static_cast<double>(y_mult);
    } else {
        bool found = false;
        for (int i = y_mult; i < last_pt; i += y_mult) {
            if (y > i && y < (i + y_mult)) {
                p.p0 = at(i - y_mult);
                p.p1 = at(i);
                p.p2 = at(i + y_mult);
                p.p3 = at(i + 2 * y_mult);
                p.t = static_cast<double>(y - i) / static_cast<double>(y_mult);
                found = true;
                break;
            }
        }
        if (!found) throw BedMeshError("bed_mesh: Error finding y control points");
    }
    return p;
}

double ZMesh::cardinal_spline(const CtlPts& p, double tension) {
    const double t = p.t;
    const double t2 = t * t;
    const double t3 = t2 * t;
    const double m1 = tension * (p.p2 - p.p0);
    const double m2 = tension * (p.p3 - p.p1);
    const double a = p.p1 * (2. * t3 - 3. * t2 + 1.);
    const double b = p.p2 * (-2. * t3 + 3. * t2);
    const double c = m1 * (t3 - 2. * t2 + t);
    const double d = m2 * (t3 - t2);
    return a + b + c + d;
}

}  // namespace ph::kc
