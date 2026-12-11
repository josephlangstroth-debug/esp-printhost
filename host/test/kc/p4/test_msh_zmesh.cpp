// SPDX-License-Identifier: GPL-3.0-only
// msh: ZMesh of K/extras/bed_mesh.py:1358-1673: the construction, the three samplers (bicubic, lagrange, direct) and the accessors (B.4), the lookup, the
// ranges, the zero reference and the mesh offsets (B.5), against the results of the real pinned module (RES/unit); the texts and the yield counts (B.6).
#include "../kctest.h"
#include "msh_testenv.h"
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>

namespace {
using namespace ph::kc;
const double kP[8][2] = {{20., 20.}, {33.3, 41.7}, {80., 65.}, {139.999, 109.5}, {141., 111.}, {19., 19.}, {100., 20.}, {57.123456, 98.765432}};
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
KC_TEST(p4msh_zmesh_calc_z_vectors) {   // RES/unit calc_z lists; (141,111) clamps to the last cell, (19,19) to the first
  const double bic[8] = {0.01, 0.01591146816049382, 0.028493456790123446, 0.03909891373209876, 0.039, 0.01, 0.035, 0.005093898324751548};
  const double lag[8] = {0.01, 0.015280303240740738, 0.02175, 0.032999738888888894, 0.033, 0.01, 0.024444444444444446, 0.013064277401065385};
  const double dir[8] = {0.01, 0.016220141666666667, 0.02825, 0.03913288499999999, 0.039, 0.01, 0.035, 0.005940812977067517};
  ZMesh b(kMsParams4, std::string("b")); b.build_mesh(kMsM4); ZMesh l(kMsParamsL3, std::string("l")); l.build_mesh(kMsM3); ZMesh d(kMsParamsD4, std::string("d")); d.build_mesh(kMsM4);
  for (int i = 0; i < 8; i++) { KC_CHECK_BITS_EQ(b.calc_z(kP[i][0], kP[i][1]), bic[i]); KC_CHECK_BITS_EQ(l.calc_z(kP[i][0], kP[i][1]), lag[i]); KC_CHECK_BITS_EQ(d.calc_z(kP[i][0], kP[i][1]), dir[i]); }
  ZMesh none(kMsParams4, std::string("n")); KC_CHECK_BITS_EQ(none.calc_z(50., 50.), 0.0); KC_CHECK_BITS_EQ(none.get_z_average(), 0.0);
}
KC_TEST(p4msh_zmesh_range_and_average) {   // RES/unit: avg and range
  ZMesh b(kMsParams4, std::string("b")); b.build_mesh(kMsM4); KC_CHECK_BITS_EQ(b.get_z_range().first, -0.01); KC_CHECK_BITS_EQ(b.get_z_range().second, 0.061); KC_CHECK_BITS_EQ(b.get_z_average(), 0.03);
  ZMesh l(kMsParamsL3, std::string("l")); l.build_mesh(kMsM3); KC_CHECK_BITS_EQ(l.get_z_range().first, 0.005); KC_CHECK_BITS_EQ(l.get_z_range().second, 0.04); KC_CHECK_BITS_EQ(l.get_z_average(), 0.02);
}
KC_TEST(p4msh_zmesh_zero_reference_direct_twice) {   // RES/unit:unit_direct_zero_reference (probed and mesh are one list: the offset 0.02825 is subtracted twice), unit_bicubic_zero_reference
  ZMesh d(kMsParamsD4, std::string("d")); d.build_mesh(kMsM4); d.set_zero_reference(80., 65.);
  CHECK(ms_bits_eq(d.probed_matrix()[0], {-0.0465, -0.036500000000000005, -0.0215, -0.006499999999999999})); CHECK(ms_bits_eq(d.mesh_matrix()[0], {-0.0465, -0.036500000000000005, -0.0215, -0.006499999999999999}));
  ZMesh b(kMsParams4, std::string("b")); b.build_mesh(kMsM4); b.set_zero_reference(80., 65.); CHECK(ms_bits_eq(b.probed_matrix()[0], {-0.018493456790123444, -0.008493456790123446, 0.006506543209876557, 0.021506543209876557}));
  KC_CHECK_BITS_EQ(b.mesh_matrix()[0][0], -0.018493456790123444); KC_CHECK_BITS_EQ(b.mesh_matrix()[0][1], -0.015974938271604927);
}
KC_TEST(p4msh_zmesh_mesh_offsets_shift_lookup) {   // :1465-1483: the offset shifts the lookup only; nullopt keeps the stored value (25.5 + 8.0 = 33.5 is exact)
  ZMesh b(kMsParams4, std::string("b")); b.build_mesh(kMsM4); const double ref = b.calc_z(33.5, 41.0);
  b.set_mesh_offsets({8.0, std::nullopt}); KC_CHECK_BITS_EQ(b.calc_z(25.5, 41.0), ref); b.set_mesh_offsets({std::nullopt, 0.0}); KC_CHECK_BITS_EQ(b.calc_z(25.5, 41.0), ref);
}
KC_TEST(p4msh_zmesh_texts_probed_and_mesh) {   // :1416-1449 on RES/unit:unit_lagrange3x3 (average 0.02, range 0.005..0.04)
  ZMesh l(kMsParamsL3, std::string("l")); l.build_mesh(kMsM3); std::string got; l.print_probed_matrix([&](const std::string& s) { got = s; });
  KC_CHECK_EQ(got, std::string("Mesh Leveling Probed Z positions:\n 0.010000 0.020000 0.035000\n 0.015000 0.022000 0.040000\n 0.005000 0.018000 0.033000\n")); l.print_mesh([&](const std::string& s) { got = s; }, 5.0);
  const std::string head = "Mesh X,Y: 7,7\nSearch Height: 5\nMesh Offsets: X=0.0000, Y=0.0000\nMesh Average: 0.02\nMesh Range: min=0.0050 max=0.0400\nInterpolation Algorithm: lagrange\nMeasured points:\n";
  CHECK(got.rfind(head + "  0.005000  0.009111  0.013444  0.018000  0.022778  0.027778  0.033000\n", 0) == 0);   // the LAST y row prints first
  CHECK(got.size() == head.size() + 7 * 71); CHECK(got.compare(got.size() - 71, 71, "  0.010000  0.012778  0.016111  0.020000  0.024444  0.029444  0.035000\n") == 0);
}
KC_TEST(p4msh_zmesh_yield_counts) {   // F4 3.10: build_mesh = sample + print_mesh (my + 2 + my) + 1; sample = bicubic 1 + yc + mx, else 0
  auto run = [](const MeshParamList& p, const Matrix& m, int* probed, int* mesh, int* print) { MsYields y; ZMesh z(p, std::string("z"), y.fn()); z.build_mesh(m); const int b = y.n; y.n = 0; z.get_probed_matrix(); *probed = y.n; y.n = 0; z.get_mesh_matrix(); *mesh = y.n; y.n = 0; z.print_mesh([](const std::string&) {}); *print = y.n; return b; };
  int p = 0, m = 0, r = 0; KC_CHECK_EQ(run(ms_params(5, 5, 2, "bicubic", 20., 180., 20., 180.), ms_ramp(5, 5), &p, &m, &r), 48); KC_CHECK_EQ(p, 5); KC_CHECK_EQ(m, 13); KC_CHECK_EQ(r, 28);
  KC_CHECK_EQ(run(ms_params(5, 5, 0, "direct", 20., 180., 20., 180.), ms_ramp(5, 5), &p, &m, &r), 13); KC_CHECK_EQ(run(ms_params(5, 5, 0, "bicubic", 20., 180., 20., 180.), ms_ramp(5, 5), &p, &m, &r), 24); KC_CHECK_EQ(run(kMsParamsL3, kMsM3, &p, &m, &r), 17);
  ZMesh quiet(kMsParams4, std::string("q")); quiet.build_mesh(kMsM4); KC_CHECK_EQ(quiet.mesh_x_count(), 10);   // no yield function: nothing is counted and nothing throws, the mesh is still built
}
KC_TEST(p4msh_zmesh_lagrange_coincident_points_zero_division) {   // :1555-1573 (B.4 review): min_x == max_x (an ADAPTIVE zero-width object, margin 0) makes the x lagrange points coincide, d == 0: z * n / d is Python's ZeroDivisionError, never a NaN mesh
  ZMesh z(ms_params(3, 3, 2, "lagrange", 20., 20., 20., 100.), std::string("c")); KC_CHECK_EQ(ms_what_of([&] { z.build_mesh(kMsM3); }), std::string("float division by zero"));
}
KC_TEST(p4msh_zmesh_nan_sign_output_texts) {   // NaN-sign rule, :1416-1449 through BED_MESH_OUTPUT of a mesh whose probed point is -nan (a stored profile's points reach it): " %f", "%.4f", "%.2f" and "  %f" print Python's 'nan' for every NaN
  // NaN mesh offsets are unreachable: BED_MESH_OFFSET X=nan calls reset_last_position (:301 -> get_position :201 -> calc_z), and _get_linear_index's int(math.floor(nan)) (:1515) raises ValueError, so the offsets stay 0 here
  MsRig r(ms_cfg()); auto &f = r.f; auto bm = r.bed_mesh(); Matrix m = kMsM3; m[0][0] = -std::nan(""); bm->set_mesh(ms_mesh(kMsParamsL3, m)); auto o = ms_run(f, "BED_MESH_OUTPUT");
  KC_CHECK_EQ(o.out.size(), (size_t)2);
  if (o.out.size() == 2) { KC_CHECK_EQ(o.out[0], std::string("// Mesh Leveling Probed Z positions:\n// nan 0.020000 0.035000\n// 0.015000 0.022000 0.040000\n// 0.005000 0.018000 0.033000")); CHECK(o.out[1].find("Mesh Offsets: X=0.0000, Y=0.0000\n") != std::string::npos); CHECK(o.out[1].find("Mesh Average: nan\n") != std::string::npos); CHECK(o.out[1].find("-nan") == std::string::npos); }
}
