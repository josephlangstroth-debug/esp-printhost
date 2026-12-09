// SPDX-License-Identifier: GPL-3.0-only
// math.isclose (contract 4.15; num). A std::logic_error stub of T0.7; the num track writes it. See pynum.h.
#include <ph/kc/pynum.h>
#include <stdexcept>

namespace ph::kc::pynum {

bool py_isclose(double, double, double, double) { throw std::logic_error("py_isclose: plan 3 track num"); }

}  // namespace ph::kc::pynum
