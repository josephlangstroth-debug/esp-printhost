// SPDX-License-Identifier: GPL-3.0-only
// Limits on one macro render. The numbers come from docs/dev/macro-runtime-measurements.md. Task 14 measured one
// template at a time (most steps 691, deepest 11); Task 20 measured them again with every scenario running to its
// end, through the runtime (docs/dev/macro-runtime-scoreboard.md, maxima): the most steps one render needs is 5126
// (_TIP_FORMING, a loop) and the deepest wrapper depth is 11 (HEATSOAK_SETTINGS), the deepest macro chain 10 frames
// (limit 16, kMaxFrames 32). Steps and depth are counted in statement::execute wrapper calls (kjinja_rt.h), not in
// template nesting; a macro recursion level costs about two depth units, but a macro call is a separate render.
#pragma once
#include <cstddef>
#include <cstdint>

namespace ph::gc {

// 20 x 5126 (it was 20 x 691 = 13820 until Task 20 found that a real render needs 5126, a margin of only 2.7)
inline constexpr uint64_t kRenderMaxSteps = 102520;
// max(64, 3 x 11)
inline constexpr int kRenderMaxDepth = 64;
// characters of rendered text
inline constexpr size_t kRenderMaxOutput = 262144;

}  // namespace ph::gc
