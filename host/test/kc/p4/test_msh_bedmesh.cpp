// SPDX-License-Identifier: GPL-3.0-only
// msh: the BedMesh transform of K/extras/bed_mesh.py:146-238 (B.8) and its status of :239-263 (B.9): set_mesh with its two fade errors, get_z_factor, get_position
// with a mesh and the fade, move without a mesh, at factor 0 and through the splitter, get_status with and without a mesh and with a stored profile, against the
// chain of fakes (MsRig); no G-code command and no integration.
#include "../kctest.h"
#include "msh_testenv.h"
#include <cstddef>
#include <string>
#include <vector>

namespace {
using namespace ph::kc;
const std::string kFade = ms_cfg(kMsBedMeshDefault + "fade_start: 1\nfade_end: 10\n");
}  // namespace

KC_TEST(p4msh_bedmesh_set_mesh_fade_errors) {   // :163-174, the missing spaces are Klipper's
  { MsRig r(ms_cfg(kMsBedMeshDefault + "fade_start: 0.01\nfade_end: 0.06\n")); auto bm = r.bed_mesh();
    KC_CHECK_EQ(ms_what_of([&] { bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); }), std::string("bed_mesh:  Mesh extends outside of the fade range, please see the fade_start and fade_end options inexample-extras.cfg. fade distance: 0.05 mesh min: -0.0100mesh max: 0.0610")); }
  { MsRig r(ms_cfg(kMsBedMeshDefault + "fade_start: 1\nfade_end: 10\nfade_target: 5\n")); auto bm = r.bed_mesh();
    KC_CHECK_EQ(ms_what_of([&] { bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); }), std::string("bed_mesh: ERROR, fade_target lies outside of mesh z range\nmin: -0.0100, max: 0.0610, fade_target: 5.0000")); }
}
KC_TEST(p4msh_bedmesh_set_mesh_error_keeps_status_and_splitter) {   // F4 13: both error exits run before splitter.initialize and update_status
  MsRig r(kFade); auto bm = r.bed_mesh(); auto first = ms_mesh(kMsParams4, kMsM4, "first"); bm->set_mesh(first); Matrix big = kMsM4; big[0][0] = 9.5;
  CHECK(!ms_what_of([&] { bm->set_mesh(ms_mesh(kMsParams4, big, "second")); }).empty());
  CHECK(bm->get_mesh() == nullptr); KC_CHECK_BITS_EQ(bm->fade_target(), 0.0); KC_CHECK_EQ(bm->status().profile_name, std::string("first")); CHECK(bm->splitter().mesh() == first.get());
}
KC_TEST(p4msh_bedmesh_get_z_factor_ranges) {   // :184-191 with fade_start 1, fade_end 10 (fade_dist 9); without fade both are 0x7FFFFFFF
  MsRig r(kFade); auto bm = r.bed_mesh(); KC_CHECK_BITS_EQ(bm->get_z_factor(0.5), 1.0); KC_CHECK_BITS_EQ(bm->get_z_factor(1.0), (10. - 1.0) / 9.); KC_CHECK_BITS_EQ(bm->get_z_factor(5.5), (10. - 5.5) / 9.); KC_CHECK_BITS_EQ(bm->get_z_factor(10.0), 0.0); KC_CHECK_BITS_EQ(bm->get_z_factor(12.0), 0.0);
  MsRig q(ms_cfg()); auto nf = q.bed_mesh(); KC_CHECK_BITS_EQ(nf->fade_end(), 2147483647.0); KC_CHECK_BITS_EQ(nf->get_z_factor(1e6), 1.0);
}
KC_TEST(p4msh_bedmesh_get_position_with_mesh_and_fade) {   // :192-217; calc_z(80, 65) = 0.028493456790123446 (RES/unit), fade_target = the average 0.03; each expected value is the same formula written out
  MsRig r(kFade); auto &c = r.c; auto bm = r.bed_mesh(); bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); const double adj = 0.028493456790123446 - 0.03;
  c.th->pos = {80., 65., 0.3, 2.}; auto p = bm->get_position(); KC_CHECK_BITS_EQ(p[2], 0.3 - (1. * adj + 0.03)); KC_CHECK_BITS_EQ(p[3], 2.0);                                        // below fade_start: factor 1
  c.th->pos = {80., 65., 12., 2.}; p = bm->get_position(); KC_CHECK_BITS_EQ(p[2], 12.0 - (0. * adj + 0.03));                                                                    // fade complete: factor 0
  c.th->pos = {80., 65., 5.5, 2.}; p = bm->get_position(); const double fac = (10. + 0.03 - 5.5) / (9. - adj); KC_CHECK_BITS_EQ(p[2], 5.5 - (fac * adj + 0.03));                      // inside the fade
}
KC_TEST(p4msh_bedmesh_move_without_mesh_or_zero_factor) {   // :218-238: toolhead.move([x, y, z + fade_target, e], speed)
  MsRig r(kFade); auto &c = r.c; auto bm = r.bed_mesh(); bm->move({10., 20., 3., 4.}, 50.); KC_CHECK_EQ(c.th->moves.size(), (size_t)1); CHECK(ms_bits_eq(c.th->moves[0].first, {10., 20., 3.0, 4.})); KC_CHECK_BITS_EQ(c.th->moves[0].second, 50.0);
  bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); c.th->moves.clear(); bm->move({10., 20., 12., 4.}, 50.); CHECK(ms_bits_eq(c.th->moves[0].first, {10., 20., 12.0 + 0.03, 4.}));
}
KC_TEST(p4msh_bedmesh_move_splits_diagonal_under_mesh) {   // no fade (factor 1, fade_target 0); the splitter starts at BedMesh's own last_position = the previous move's newpos; RES/unit:unit_splitter_diag
  MsRig r(ms_cfg()); auto &c = r.c; auto bm = r.bed_mesh(); bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); bm->move({25., 25., 0.3, 0.}, 50.); c.th->moves.clear(); bm->move({135., 105., 0.3, 1.5}, 50.);
  KC_CHECK_EQ(c.th->moves.size(), (size_t)2); CHECK(ms_bits_eq(c.th->moves[0].first, {126.09201053789856, 98.52146220938077, 0.3369324392837061, 1.3785274164258896})); CHECK(ms_bits_eq(c.th->moves[1].first, {135.0, 105.0, 0.3383162345679012, 1.5}));
}
KC_TEST(p4msh_bedmesh_status_keys_and_kinds) {   // :241-263; RES/unit mesh_matrix_6 row 0; the empty bed is the plan 2 default
  MsRig r(ms_cfg()); auto bm = r.bed_mesh(); StatusVal s0 = bm->get_status(0.);
  KC_CHECK_EQ(s0.entries().size(), (size_t)6); KC_CHECK_EQ(s0.find("profile_name")->as_str(), std::string("")); CHECK(s0.find("mesh_min")->items()[0].kind() == StatusVal::Kind::Float); KC_CHECK_EQ(s0.find("probed_matrix")->items().size(), (size_t)1); KC_CHECK_EQ(s0.find("probed_matrix")->items()[0].items().size(), (size_t)0);
  bm->set_mesh(ms_mesh(kMsParams4, kMsM4, "t")); StatusVal s = bm->get_status(0.); const char* keys[] = {"profile_name", "mesh_min", "mesh_max", "probed_matrix", "mesh_matrix", "profiles"}; for (size_t i = 0; i < 6; i++) KC_CHECK_EQ(s.entries()[i].first, std::string(keys[i]));
  KC_CHECK_BITS_EQ(s.find("mesh_max")->items()[1].as_real(), 110.0); KC_CHECK_BITS_EQ(s.find("probed_matrix")->items()[3].items()[0].as_real(), -0.01);
  const auto& row0 = s.find("mesh_matrix")->items()[0].items(); KC_CHECK_EQ(row0.size(), (size_t)10); KC_CHECK_BITS_EQ(row0[1].as_real(), 0.012519); KC_CHECK_BITS_EQ(row0[9].as_real(), 0.05); KC_CHECK_EQ(s.find("profiles")->entries().size(), (size_t)0);
}
KC_TEST(p4msh_bedmesh_status_profiles_dict_typed) {   // :1686-1713 read side: PROFILE_OPTIONS order and the kinds of the reads
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsStoredProfile)); auto bm = r.bed_mesh(); StatusVal st = bm->get_status(0.); const StatusVal* p = st.find("profiles")->find("prof1");
  const char* keys[] = {"min_x", "max_x", "min_y", "max_y", "x_count", "y_count", "mesh_x_pps", "mesh_y_pps", "algo", "tension"}; const auto& mp = p->find("mesh_params")->entries(); for (size_t i = 0; i < 10; i++) KC_CHECK_EQ(mp[i].first, std::string(keys[i]));
  CHECK(mp[0].second.kind() == StatusVal::Kind::Float); CHECK(mp[4].second.kind() == StatusVal::Kind::Int); CHECK(mp[8].second.kind() == StatusVal::Kind::Str); KC_CHECK_BITS_EQ(p->find("points")->items()[1].items()[1].as_real(), 0.022);
}
