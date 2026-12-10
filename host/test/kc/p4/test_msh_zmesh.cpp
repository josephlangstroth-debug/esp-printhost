// SPDX-License-Identifier: GPL-3.0-only
// msh: ZMesh of K/extras/bed_mesh.py:1358-1673 (B.4): the construction, the three samplers (bicubic, lagrange, direct) and the accessors, against the results
// of the real pinned module (RES/unit).
#include "../kctest.h"
#include "msh_testenv.h"
#include <cstddef>
#include <optional>
#include <string>

namespace {
using namespace ph::kc;
}  // namespace

KC_TEST(p4msh_zmesh_bicubic_vectors) {   // RES/unit:unit_bicubic4x4 (4x4 probes, pps 2, tension 0.2, x 20..140, y 20..110)
  ZMesh z(kMsParams4, std::string("b")); z.build_mesh(kMsM4);
  KC_CHECK_EQ(z.mesh_x_count(), 10); KC_CHECK_EQ(z.mesh_y_count(), 10); KC_CHECK_BITS_EQ(z.mesh_x_dist(), 13.333333333333334); KC_CHECK_BITS_EQ(z.mesh_y_dist(), 10.0); CHECK(!z.aliased()); CHECK(z.probed_matrix() == kMsM4);
  CHECK(ms_bits_eq(z.mesh_matrix()[0], {0.01, 0.012518518518518519, 0.016814814814814814, 0.02, 0.024185185185185185, 0.030592592592592595, 0.035, 0.03955555555555556, 0.04611111111111111, 0.05}));
  CHECK(ms_bits_eq(z.mesh_matrix()[9], {-0.01, -0.00757037037037037, -0.0033629629629629634, 0.0, 0.005785185185185185, 0.01485925925925926, 0.021, 0.026555555555555554, 0.034377777777777785, 0.039}));
}
KC_TEST(p4msh_zmesh_lagrange_vectors) {   // RES/unit:unit_lagrange3x3 (3x3 probes, pps 2, x 20..140, y 20..100)
  ZMesh z(kMsParamsL3, std::string("l")); z.build_mesh(kMsM3); KC_CHECK_EQ(z.mesh_x_count(), 7); KC_CHECK_BITS_EQ(z.mesh_x_dist(), 20.0); KC_CHECK_BITS_EQ(z.mesh_y_dist(), 13.333333333333334);
  CHECK(ms_bits_eq(z.mesh_matrix()[0], {0.01, 0.012777777777777777, 0.01611111111111111, 0.02, 0.024444444444444446, 0.029444444444444447, 0.035}));
  CHECK(ms_bits_eq(z.mesh_matrix()[6], {0.005, 0.009111111111111111, 0.013444444444444441, 0.018, 0.022777777777777775, 0.027777777777777776, 0.033}));
}
KC_TEST(p4msh_zmesh_direct_alias_and_name) {   // RES/unit:unit_direct4x4 ("alias": true); a nullopt name is "adaptive-<hex>"
  ZMesh z(kMsParamsD4, std::string("d")); z.build_mesh(kMsM4); KC_CHECK_EQ(z.mesh_x_count(), 4); KC_CHECK_BITS_EQ(z.mesh_x_dist(), 40.0); KC_CHECK_BITS_EQ(z.mesh_y_dist(), 30.0); CHECK(z.aliased()); CHECK(z.mesh_matrix() == kMsM4);
  KC_CHECK_EQ(ZMesh(kMsParams4, std::nullopt).get_profile_name().rfind("adaptive-", 0), (size_t)0);
}
