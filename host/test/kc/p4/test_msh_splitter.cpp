// SPDX-License-Identifier: GPL-3.0-only
// msh: MoveSplitter of K/extras/bed_mesh.py:1294-1355 (B.7): build_move, axis_move with the module's isclose, the segments of split() and the end of the move,
// against the results of the real pinned module (RES/unit), on the bicubic kMsM4 mesh; no BedMesh integration.
#include "../kctest.h"
#include "msh_testenv.h"
#include <array>
#include <cstddef>
#include <memory>
#include <vector>

namespace {
using namespace ph::kc;
struct SplitRig { MsFixture f{ms_cfg()}; Config c = f.root.getsection("bed_mesh"); MoveSplitter sp{c}; std::shared_ptr<ZMesh> z = ms_mesh(kMsParams4, kMsM4); explicit SplitRig(double fade) { sp.initialize(z.get(), fade); } };   // split_delta_z 0.025, move_check_distance 5.0
}  // namespace

KC_TEST(p4msh_splitter_diag_two_segments) {   // RES/unit:unit_splitter_diag: [25,25,0.3,0] -> [135,105,0.3,1.5] at factor 1, fade_offset 0
  SplitRig s(0.0); s.sp.build_move({25., 25., 0.3, 0.}, {135., 105., 0.3, 1.5}, 1.0); KC_CHECK_BITS_EQ(s.sp.total_move_length(), 136.01470508735443); CHECK(s.sp.axis_move() == (std::array<bool, 4>{true, true, false, true}));
  std::vector<std::vector<double>> segs; while (!s.sp.traverse_complete()) segs.push_back(*s.sp.split()); KC_CHECK_EQ(segs.size(), (size_t)2);
  CHECK(ms_bits_eq(segs[0], {126.09201053789856, 98.52146220938077, 0.3369324392837061, 1.3785274164258896})); CHECK(ms_bits_eq(segs[1], {135.0, 105.0, 0.3383162345679012, 1.5}));
}
KC_TEST(p4msh_splitter_diag_fade_half) {   // RES/unit:unit_splitter_diag_fade_half: fade_offset 0.12, factor 0.5: one segment
  SplitRig s(0.12); s.sp.build_move({25., 25., 0.3, 0.}, {135., 105., 0.3, 1.5}, 0.5); auto seg = s.sp.split(); CHECK(ms_bits_eq(*seg, {135.0, 105.0, 0.3791581172839506, 1.5})); CHECK(s.sp.traverse_complete());
}
KC_TEST(p4msh_splitter_axis_move_isclose_and_z_only) {   // :1315-1316 with the isclose of bed_mesh.py:25-26 (abs_tol 1e-10): 5e-11 is no move, 2e-10 is
  SplitRig s(0.0); s.sp.build_move({50., 50., 0.3, 0.}, {50. + 5e-11, 50. + 2e-10, 3., 0.}, 1.0); CHECK(s.sp.axis_move() == (std::array<bool, 4>{false, true, true, false}));
  s.sp.build_move({50., 50., 0.3, 0.}, {50., 50., 3., 0.}, 1.0); auto seg = s.sp.split(); KC_CHECK_BITS_EQ((*seg)[2], 3.0 + s.z->calc_z(50., 50.));   // z_offset = 1.0 * (z - 0.) + 0.
}
KC_TEST(p4msh_splitter_split_after_complete_is_none) { SplitRig s(0.0); s.sp.build_move({50., 50., 0.3, 0.}, {50., 50., 0.3, 0.}, 1.0); CHECK(s.sp.split().has_value()); CHECK(s.sp.traverse_complete()); CHECK(!s.sp.split().has_value()); }
