// SPDX-License-Identifier: GPL-3.0-only
// Limits on one macro render. The numbers come from docs/dev/macro-runtime-measurements.md (Task 14, measured on
// the 193 templates of the V-Minion config set): the most steps any real template needs is 691 (ECHO_RATOS_VARS)
// and the deepest is 11 (HEATSOAK_SETTINGS and _START_PRINT_AFTER_HEATING_EXTRUDER). Steps and depth are counted
// in statement::execute wrapper calls (kjinja_rt.h), not in template nesting; a macro recursion level costs about
// two depth units, so Task 20 checks the depth margin on real nested macro chains.
#pragma once
#include <cstddef>
#include <cstdint>

namespace ph::gc {

// 20 x 691
inline constexpr uint64_t kRenderMaxSteps = 13820;
// max(64, 3 x 11)
inline constexpr int kRenderMaxDepth = 64;
// characters of rendered text
inline constexpr size_t kRenderMaxOutput = 262144;

}  // namespace ph::gc
