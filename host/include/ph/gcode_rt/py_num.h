// SPDX-License-Identifier: GPL-3.0-only
// Python number rules for the G-code runtime: int(), float() and repr() as CPython 3.12 does them.
// Documented deviations (test py_num_documented_deviations): ASCII-only digits and whitespace,
// and ints beyond int64 are rejected.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace ph::gc {

// Python int(s): strips ASCII whitespace (space, \t..\r), optional sign, ASCII digits with single '_' between
// digits, no base prefix. False where Python raises or the value does not fit int64.
bool py_int(std::string_view s, int64_t& out);
// Python float(s): strips ASCII whitespace; "1e5", ".5", "5.", "1_0", "inf", "infinity", "nan" in any
// case with sign. False where Python raises.
bool py_float(std::string_view s, double& out);
// Python repr(float).
std::string py_float_repr(double v);
// Python repr(int).
std::string py_int_repr(int64_t v);

}  // namespace ph::gc
