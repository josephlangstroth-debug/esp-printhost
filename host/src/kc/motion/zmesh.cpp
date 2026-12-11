// SPDX-License-Identifier: GPL-3.0-only
// ZMesh of K/extras/bed_mesh.py:1358-1673, the run phase (contract 3.1, msh): the construction, build_mesh, the three samplers and the accessors (B.4); the
// zero reference, the mesh offsets, calc_z, the z range and average and _get_linear_index (B.5); the rounded matrices, the two texts and their yields (B.6).
// Every expression keeps Python's left-to-right order (the core builds with -ffp-contract=off); the integer % and // are py_mod_i and py_floordiv_i.
// See bed_mesh_impl.h.
#include "bed_mesh_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/pynum.h>
#include <ph/kc/pyval.h>
#include <algorithm>
#include <array>
#include <cmath>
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

// K/extras/bed_mesh.py:35-40: constrain (on an int and on a real) and lerp
int64_t constrain_i(int64_t val, int64_t min_val, int64_t max_val) { return std::min(max_val, std::max(min_val, val)); }
double constrain(double val, double min_val, double max_val) { return pynum::py_min(max_val, pynum::py_max(min_val, val)); }
double lerp(double t, double v0, double v1) { return (1. - t) * v0 + t * v1; }

// min(list) and max(list) of reals: a left fold in which the earlier element wins a tie; an empty list is Python's ValueError
double list_min(const std::vector<double>& v) {
    if (v.empty()) throw pynum::PyError(pynum::PyError::Kind::Value, "min() arg is an empty sequence");
    double m = v[0];
    for (size_t k = 1; k < v.size(); k++) m = pynum::py_min(m, v[k]);
    return m;
}
double list_max(const std::vector<double>& v) {
    if (v.empty()) throw pynum::PyError(pynum::PyError::Kind::Value, "max() arg is an empty sequence");
    double m = v[0];
    for (size_t k = 1; k < v.size(); k++) m = pynum::py_max(m, v[k]);
    return m;
}

// "<fmt>" % (x,) of one real ("%f", "%.4f", "%.2f"): C formats a real as Python does once a NaN has lost its sign bit (Python prints 'nan' for every
// NaN, glibc's printf '-nan' for a NaN with the sign bit)
std::string fmt_real(const char* fmt, double x) {
    if (std::isnan(x)) x = std::fabs(x);
    const int n = std::snprintf(nullptr, 0, fmt, x);
    std::string s(static_cast<size_t>(n), '\0');
    std::snprintf(&s[0], s.size() + 1, fmt, x);
    return s;
}

// [self._reactor_yield([round(z, 6) for z in line]) for line in m] of :1403-1405 and :1408-1410: one yield after each row
template <class YieldRow>
Matrix rounded_rows(const Matrix& m, YieldRow yield_row) {
    Matrix out;
    for (const std::vector<double>& line : m) {
        std::vector<double> row;
        for (double z : line) row.push_back(pynum::py_round(z, 6));
        yield_row();
        out.push_back(std::move(row));
    }
    return out;
}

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
    print_mesh([](const std::string&) {});   // self.print_mesh(logging.debug): the debug text is dropped, its yields stay
    reactor_yield();
}

Matrix ZMesh::get_mesh_matrix() {
    if (aliased_ || mesh_matrix_) return rounded_rows(mesh_matrix(), [this] { reactor_yield(); });
    return Matrix{std::vector<double>()};
}

Matrix ZMesh::get_probed_matrix() {
    if (probed_matrix_) return rounded_rows(*probed_matrix_, [this] { reactor_yield(); });
    return Matrix{std::vector<double>()};
}

void ZMesh::print_probed_matrix(const PrintFn& print_func) const {
    if (probed_matrix_) {
        std::string msg = "Mesh Leveling Probed Z positions:\n";
        for (const std::vector<double>& line : *probed_matrix_) {
            for (double x : line) msg += fmt_real(" %f", x);
            msg += "\n";
        }
        print_func(msg);
    } else {
        print_func("bed_mesh: bed has not been probed");
    }
}

void ZMesh::print_mesh(const PrintFn& print_func, std::optional<double> move_z) {
    const Matrix matrix = get_mesh_matrix();
    reactor_yield();
    // matrix is not None: get_mesh_matrix never returns None
    char buf[64];
    std::snprintf(buf, sizeof buf, "Mesh X,Y: %d,%d\n", mesh_x_count_, mesh_y_count_);
    std::string msg = buf;
    if (move_z) {
        // "%d" % (move_z) of a real truncates toward zero
        std::snprintf(buf, sizeof buf, "Search Height: %d\n", static_cast<int>(*move_z));
        msg += buf;
    }
    msg += "Mesh Offsets: X=" + fmt_real("%.4f", mesh_offsets_[0]) + ", Y=" + fmt_real("%.4f", mesh_offsets_[1]) + "\n";
    msg += "Mesh Average: " + fmt_real("%.2f", get_z_average()) + "\n";
    const std::pair<double, double> rng = get_z_range();
    msg += "Mesh Range: min=" + fmt_real("%.4f", rng.first) + " max=" + fmt_real("%.4f", rng.second) + "\n";
    msg += "Interpolation Algorithm: " + as_str(param(mesh_params_, "algo")) + "\n";
    msg += "Measured points:\n";
    reactor_yield();
    for (int y_line = mesh_y_count_ - 1; y_line > -1; y_line--) {
        for (double z : matrix.at(static_cast<size_t>(y_line))) msg += fmt_real("  %f", z);
        msg += "\n";
        reactor_yield();
    }
    print_func(msg);
}

void ZMesh::set_zero_reference(double xpos, double ypos) {
    const double offset = calc_z(xpos, ypos);
    // (the logging.info line is not kept) for matrix in [self.probed_matrix, self.mesh_matrix]: with the algorithm direct both names hold one list, so
    // its values lose the offset twice
    std::optional<Matrix>* const matrices[2] = {&probed_matrix_, aliased_ ? &probed_matrix_ : &mesh_matrix_};
    for (std::optional<Matrix>* matrix : matrices) {
        if (!*matrix) throw KcError("object of type 'NoneType' has no len()");
        for (std::vector<double>& row : **matrix)
            for (double& v : row) v -= offset;
    }
}

void ZMesh::set_mesh_offsets(const std::array<std::optional<double>, 2>& offsets) {
    for (size_t i = 0; i < offsets.size(); i++)
        if (offsets[i]) mesh_offsets_[i] = *offsets[i];
}

double ZMesh::get_x_coordinate(int index) const { return mesh_x_min_ + mesh_x_dist_ * static_cast<double>(index); }

double ZMesh::get_y_coordinate(int index) const { return mesh_y_min_ + mesh_y_dist_ * static_cast<double>(index); }

double ZMesh::calc_z(double x, double y) const {
    if (aliased_ || mesh_matrix_) {
        const Matrix& tbl = mesh_matrix();
        const auto [tx, xidx] = get_linear_index(x + mesh_offsets_[0], 0);
        const auto [ty, yidx] = get_linear_index(y + mesh_offsets_[1], 1);
        const std::vector<double>& row0 = tbl.at(static_cast<size_t>(yidx));
        const std::vector<double>& row1 = tbl.at(static_cast<size_t>(yidx + 1));
        const double z0 = lerp(tx, row0.at(static_cast<size_t>(xidx)), row0.at(static_cast<size_t>(xidx + 1)));
        const double z1 = lerp(tx, row1.at(static_cast<size_t>(xidx)), row1.at(static_cast<size_t>(xidx + 1)));
        return lerp(ty, z0, z1);
    }
    // No mesh table generated, no z-adjustment
    return 0.;
}

std::pair<double, double> ZMesh::get_z_range() const {
    if (aliased_ || mesh_matrix_) {
        const Matrix& mm = mesh_matrix();
        std::vector<double> mins;
        std::vector<double> maxs;
        for (const std::vector<double>& x : mm) mins.push_back(list_min(x));
        const double mesh_min = list_min(mins);
        for (const std::vector<double>& x : mm) maxs.push_back(list_max(x));
        const double mesh_max = list_max(maxs);
        return {mesh_min, mesh_max};
    }
    return {0., 0.};
}

double ZMesh::get_z_average() const {
    if (aliased_ || mesh_matrix_) {
        const Matrix& mm = mesh_matrix();
        std::vector<double> sums;
        int64_t count = 0;
        for (const std::vector<double>& x : mm) sums.push_back(pynum::py_sum(x));
        for (const std::vector<double>& x : mm) count += static_cast<int64_t>(x.size());
        const double avg_z = pynum::py_div(pynum::py_sum(sums), static_cast<double>(count));
        // Round average to the nearest 100th.  This should produce an offset that is divisible by common z step distances
        return pynum::py_round(avg_z, 2);
    }
    return 0.;
}

std::pair<double, int> ZMesh::get_linear_index(double coord, int axis) const {
    double mesh_min;
    int mesh_cnt;
    double mesh_dist;
    if (axis == 0) {
        // X-axis
        mesh_min = mesh_x_min_;
        mesh_cnt = mesh_x_count_;
        mesh_dist = mesh_x_dist_;
    } else {
        // Y-axis
        mesh_min = mesh_y_min_;
        mesh_cnt = mesh_y_count_;
        mesh_dist = mesh_y_dist_;
    }
    int64_t idx = pynum::py_int(std::floor(pynum::py_div(coord - mesh_min, mesh_dist)));
    idx = constrain_i(idx, 0, mesh_cnt - 2);
    const int i = static_cast<int>(idx);
    const double t = pynum::py_div(coord - (axis == 0 ? get_x_coordinate(i) : get_y_coordinate(i)), mesh_dist);
    return {constrain(t, 0., 1.), i};
}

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
        total += pynum::py_div(z * n, d);   // coincident points (d == 0) are Python's ZeroDivisionError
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
