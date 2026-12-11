// SPDX-License-Identifier: GPL-3.0-only
// msh: BedMeshCalibrate.probe_finalize of K/extras/bed_mesh.py:364-371, 678-825 (B.18): the matrix rows (odd rows inserted at index 0), the zero reference in
// PROBE mode (the last point's z becomes the z offset) and IN_MESH mode (direct: the offset is subtracted twice), the faulty-region substitutes, the round-bed
// padding, the size error and the yield total, against the chain of fakes (MsRig); no integration.
#include "../kctest.h"
#include "msh_testenv.h"
#include <cstddef>
#include <string>
#include <vector>

namespace {
using namespace ph::kc;
// base points (20,20) (60,20) (100,20) | (100,60) (60,60) (20,60) | (20,100) (60,100) (100,100), default lagrange pps 2
const std::string kBody3 = "mesh_min: 20, 20\nmesh_max: 100, 100\nprobe_count: 3, 3\nhorizontal_move_z: 5\nspeed: 200\n";
}  // namespace

KC_TEST(p4msh_finalize_matrix_rows_and_status) {   // :744-780, 808-825: odd rows are inserted at index 0, z_offset 1.25 is subtracted, the mesh is set and saved under the profile name
  MsRig r(ms_cfg(kBody3)); auto &f = r.f; auto bm = r.bed_mesh(); const size_t k0 = f.printer->recorders().k.size(); bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(9, 1.25));
  CHECK(bm->get_mesh()->probed_matrix() == (Matrix{{0., 0.125, 0.25}, {0.625, 0.5, 0.375}, {0.75, 0.875, 1.0}})); KC_CHECK_EQ(bm->status().profile_name, std::string("default")); KC_CHECK_EQ(std::string(ms_k(f, k0)[0]), std::string("// Mesh Bed Leveling Complete"));
}
KC_TEST(p4msh_finalize_zero_ref_probe_mode_pops_last) {   // :685-692: zero_reference_position outside the mesh adds a tenth point whose z (3.125) becomes the z_offset
  MsRig r(ms_cfg(kBody3 + "zero_reference_position: 10, 10\n")); auto bm = r.bed_mesh(); bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(10, 2.0)); CHECK(bm->get_mesh()->probed_matrix()[0] == (std::vector<double>{-1.125, -1.0, -0.875}));
}
KC_TEST(p4msh_finalize_zero_ref_in_mesh_direct_twice) {   // :1455-1464, 815-819, F4 0.6: with mesh_pps 0,0 (direct) and the reference on the node (60, 60) the offset 0.5 is subtracted twice
  MsRig r(ms_cfg(kBody3 + "mesh_pps: 0, 0\nzero_reference_position: 60, 60\n")); auto bm = r.bed_mesh(); bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(9, 1.25));
  CHECK(bm->get_mesh()->probed_matrix() == (Matrix{{-1.0, -0.875, -0.75}, {-0.375, -0.5, -0.625}, {-0.25, -0.125, 0.0}}));
}
KC_TEST(p4msh_finalize_faulty_region_substitutes) {   // :706-733: the region 50..70 around (60, 60) probes four substitutes whose z average (1.9375 - 1.25) replaces the point
  MsRig r(ms_cfg(kBody3 + "faulty_region_1_min: 50, 50\nfaulty_region_1_max: 70, 70\n")); auto bm = r.bed_mesh(); KC_CHECK_EQ(bm->std_path_len(), (size_t)12); bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(12, 1.25));
  CHECK(bm->get_mesh()->probed_matrix() == (Matrix{{0., 0.125, 0.25}, {1.0, 0.6875, 0.375}, {1.125, 1.25, 1.375}}));
}
KC_TEST(p4msh_finalize_round_bed_padding) {   // :782-806: radius 40, 3 points: five probes in rows of 1, 3, 1; each short row is padded with its end values
  MsRig r(ms_cfg("mesh_radius: 40\nround_probe_count: 3\nhorizontal_move_z: 5\nspeed: 200\n")); auto bm = r.bed_mesh(); KC_CHECK_EQ(bm->std_path_len(), (size_t)5); bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(5, 1.25));
  CHECK(bm->get_mesh()->probed_matrix() == (Matrix{{0., 0., 0.}, {0.375, 0.25, 0.125}, {0.5, 0.5, 0.5}}));
}
KC_TEST(p4msh_finalize_errors_and_pause_total) {   // :738-743 the size text; lagrange 3x3 pps 2 totals 3 + 17 + 10 + 26 = 56 yields (F4 3.10, measured 56)
  MsRig r(ms_cfg(kBody3)); auto bm = r.bed_mesh(); MsYields y; bm->set_yield_hook(y.fn()); KC_CHECK_EQ(ms_what_of([&] { bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(8, 1.25)); }), std::string("bed_mesh: invalid position list size, generated count: 9, probed count: 8"));
  y.n = 0; bm->bmc().probe_finalize({-20., -10., 1.25}, ms_positions(9, 1.25)); KC_CHECK_EQ(y.n, 56);
}
