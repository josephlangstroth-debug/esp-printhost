// SPDX-License-Identifier: GPL-3.0-only
// py_json (contract 4.18): NotPortedError stubs of T0.7; msh writes the CPython-exact bodies. See py_json.h.
#include "py_json.h"
#include <ph/kc/errors.h>
#include <string>
#include <string_view>

namespace ph::kc {

StatusVal py_json_loads(std::string_view) { throw NotPortedError("py_json_loads", 3); }

std::string py_json_dumps(const StatusVal&) { throw NotPortedError("py_json_dumps", 3); }

}  // namespace ph::kc
