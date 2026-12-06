// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ph/gcode_rt/status.h"
#include <ph/kc/pyval.h>
namespace ph::kc {
// None -> none, Bool, Int, Float as a double-precision real, Str, Tuple as an array. Declared here, defined in plan 4 (P8); no plan 2 code calls it.
jinja::value to_jinja(const PyVal& v);
}  // namespace ph::kc
