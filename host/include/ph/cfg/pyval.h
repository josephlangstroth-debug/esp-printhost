// SPDX-License-Identifier: GPL-3.0-only
// The few Python values a Klipper config getter can return or take as a default (design 5.4): None, bool, int, float, str and
// tuples of those, with Python's repr and str().
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ph::cfg {

struct PyVal {
    enum class Kind { None, Bool, Int, Float, Str, Tuple };
    Kind kind = Kind::None;
    bool b = false;
    int64_t i = 0;
    double f = 0;
    std::string s;
    std::vector<PyVal> t;
    static PyVal none();
    static PyVal boolean(bool);
    static PyVal integer(int64_t);
    static PyVal real(double);
    static PyVal str(std::string);
    static PyVal tuple(std::vector<PyVal>);
    std::string repr() const;    // Python repr: None, True, 12, 0.0, 'text', (1, 'a'), (1,)
    std::string to_str() const;  // Python str(): a str is itself, everything else as repr
    // Type-exact identity: integer(0) is not same_as real(0.0); nan same_as nan; 0.0 is not -0.0. NOT Python's ==.
    bool same_as(const PyVal&) const;
};

// Python's ==, for the kinds a config getter produces: bool, int and float compare as numbers (True == 1 == 1.0, nan != nan),
// str with str, None with None, tuples element-wise; anything else is unequal.
bool py_eq(const PyVal& a, const PyVal& b);

using Dflt = std::optional<PyVal>;  // nullopt = Klipper's `sentinel` (required); PyVal::none() = None

struct PyNum {
    bool is_float = false;
    int64_t i = 0;
    double f = 0;
    static PyNum integer(int64_t);
    static PyNum real(double);
    std::string to_str() const;  // str(minval): "0" or "0.0"
};

// Python's comparison of v (Int or Float; Bool counts as 0/1) with n, exact for int against float (no rounding of an int64).
// Returns -1, 0, 1, or 2 when unordered (nan): every Python comparison with nan is false.
int py_num_cmp(const PyVal& v, const PyNum& n);

}  // namespace ph::cfg
