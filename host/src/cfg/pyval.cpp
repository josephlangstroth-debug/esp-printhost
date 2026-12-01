// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/pyval.h"

#include "ph/cfg/pyrules.h"
#include "ph/gcode_rt/py_num.h"

#include <cmath>

namespace ph::cfg {

PyVal PyVal::none() { return PyVal{}; }
PyVal PyVal::boolean(bool v) {
    PyVal p;
    p.kind = Kind::Bool;
    p.b = v;
    return p;
}
PyVal PyVal::integer(int64_t v) {
    PyVal p;
    p.kind = Kind::Int;
    p.i = v;
    return p;
}
PyVal PyVal::real(double v) {
    PyVal p;
    p.kind = Kind::Float;
    p.f = v;
    return p;
}
PyVal PyVal::str(std::string v) {
    PyVal p;
    p.kind = Kind::Str;
    p.s = std::move(v);
    return p;
}
PyVal PyVal::tuple(std::vector<PyVal> v) {
    PyVal p;
    p.kind = Kind::Tuple;
    p.t = std::move(v);
    return p;
}

std::string PyVal::repr() const {
    switch (kind) {
        case Kind::None: return "None";
        case Kind::Bool: return b ? "True" : "False";
        case Kind::Int: return ph::gc::py_int_repr(i);
        case Kind::Float: return ph::gc::py_float_repr(f);
        case Kind::Str: return py_repr_str(s).text;
        case Kind::Tuple: {
            std::string r = "(";
            for (size_t k = 0; k < t.size(); ++k) {
                if (k) r += ", ";
                r += t[k].repr();
            }
            if (t.size() == 1) r += ",";
            return r + ")";
        }
    }
    return "";
}

std::string PyVal::to_str() const { return kind == Kind::Str ? s : repr(); }

bool PyVal::same_as(const PyVal& o) const {
    if (kind != o.kind) return false;
    switch (kind) {
        case Kind::None: return true;
        case Kind::Bool: return b == o.b;
        case Kind::Int: return i == o.i;
        case Kind::Float: return (std::isnan(f) && std::isnan(o.f)) || (f == o.f && std::signbit(f) == std::signbit(o.f));
        case Kind::Str: return s == o.s;
        case Kind::Tuple:
            if (t.size() != o.t.size()) return false;
            for (size_t k = 0; k < t.size(); ++k)
                if (!t[k].same_as(o.t[k])) return false;
            return true;
    }
    return false;
}

PyNum PyNum::integer(int64_t v) {
    PyNum n;
    n.i = v;
    return n;
}
PyNum PyNum::real(double v) {
    PyNum n;
    n.is_float = true;
    n.f = v;
    return n;
}
std::string PyNum::to_str() const { return is_float ? ph::gc::py_float_repr(f) : ph::gc::py_int_repr(i); }

namespace {
int cmp_ii(int64_t a, int64_t b) { return a < b ? -1 : a > b ? 1 : 0; }
int cmp_dd(double a, double b) {
    if (std::isnan(a) || std::isnan(b)) return 2;
    return a < b ? -1 : a > b ? 1 : 0;
}
// d against an int64, exactly.
int cmp_di(double d, int64_t n) {
    if (std::isnan(d)) return 2;
    if (d >= 9223372036854775808.0) return 1;
    if (d < -9223372036854775808.0) return -1;
    double fl = std::floor(d);
    int64_t fi = static_cast<int64_t>(fl);  // in range: -2^63 <= fl < 2^63
    if (fi < n) return -1;
    if (fi > n) return 1;
    return d > fl ? 1 : 0;
}
}  // namespace

int py_num_cmp(const PyVal& v, const PyNum& n) {
    bool v_float = v.kind == PyVal::Kind::Float;
    int64_t vi = v.kind == PyVal::Kind::Bool ? (v.b ? 1 : 0) : v.i;
    if (!v_float && !n.is_float) return cmp_ii(vi, n.i);
    if (v_float && n.is_float) return cmp_dd(v.f, n.f);
    if (v_float) return cmp_di(v.f, n.i);
    int r = cmp_di(n.f, vi);
    return r == 2 ? 2 : -r;
}

bool py_eq(const PyVal& a, const PyVal& b) {
    using K = PyVal::Kind;
    auto numeric = [](const PyVal& v) { return v.kind == K::Bool || v.kind == K::Int || v.kind == K::Float; };
    if (numeric(a) && numeric(b)) {
        PyNum n;
        if (b.kind == K::Float) n = PyNum::real(b.f);
        else n = PyNum::integer(b.kind == K::Bool ? (b.b ? 1 : 0) : b.i);
        return py_num_cmp(a, n) == 0;
    }
    if (a.kind != b.kind) return false;
    switch (a.kind) {
        case K::None: return true;
        case K::Str: return a.s == b.s;
        case K::Tuple:
            if (a.t.size() != b.t.size()) return false;
            for (size_t k = 0; k < a.t.size(); ++k)
                if (!py_eq(a.t[k], b.t[k])) return false;
            return true;
        default: return false;
    }
}

}  // namespace ph::cfg
