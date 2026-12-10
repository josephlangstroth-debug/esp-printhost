// SPDX-License-Identifier: GPL-3.0-only
// msh: the PrinterSkew transform of K/extras/skew_correction.py:57-77 (B.13): calc_skew through move, the round trip with calc_unskew, _update_skew's
// reset of the last position by SET_SKEW CLEAR and SKEW_PROFILE LOAD, and the format errors of SET_SKEW (:96-125), against the chain of fakes (MsRig);
// no integration.
#include "../kctest.h"
#include "msh_testenv.h"
#include <string>
#include <vector>

KC_TEST(p4msh_skew_move_applies_calc_skew) {   // RES/base:skew: factor 0.0021223946974441455 moves G1 X100 Y100 Z0.3 to [99.78776053025558, 100.0, 0.3, 0.0] and X150 Y120 Z5 to [149.7453126363067, 120.0, 5.0, 0.0]
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsSkewProfiles)); auto &c = r.c; auto sk = r.skew(); ms_run(r.f, "SKEW_PROFILE LOAD=p1"); sk->move({100., 100., 0.3, 0.}, 50.); sk->move({150., 120., 5., 0.}, 50.);
  CHECK(ms_bits_eq(c.th->moves[0].first, {99.78776053025558, 100.0, 0.3, 0.0})); CHECK(ms_bits_eq(c.th->moves[1].first, {149.7453126363067, 120.0, 5.0, 0.0})); KC_CHECK_BITS_EQ(c.th->moves[1].second, 50.0);
}
KC_TEST(p4msh_skew_calc_skew_xz_yz_round_trip) {   // :57-66 with the exact binary factors of p2: calc_skew([100,80,20,1.5]) = [94.39453125, 79.6875, 20, 1.5], and get_position unskews it back
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsSkewProfiles)); auto &c = r.c; auto sk = r.skew(); ms_run(r.f, "SKEW_PROFILE LOAD=p2"); sk->move({100., 80., 20., 1.5}, 10.); CHECK(ms_bits_eq(c.th->moves[0].first, {94.39453125, 79.6875, 20., 1.5}));
  c.th->pos = {94.39453125, 79.6875, 20., 1.5}; CHECK(ms_bits_eq(sk->get_position(), {100., 80., 20., 1.5}));
}
KC_TEST(p4msh_skew_clear_and_load_reset_last_position) {   // :72-77, 116-125: CLEAR and LOAD reset the position, an unknown profile does not
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsSkewProfiles)); auto &c = r.c; auto sk = r.skew(); KC_CHECK_EQ(ms_run(r.f, "SKEW_PROFILE LOAD=nosuch").out, (std::vector<std::string>{"// skew_correction:  Load failed, unknown profile [nosuch]"})); KC_CHECK_EQ(c.gm->resets, 0);
  ms_run(r.f, "SKEW_PROFILE LOAD=p2"); KC_CHECK_EQ(c.gm->resets, 1); KC_CHECK_BITS_EQ(sk->xy_factor(), 0.0625); ms_run(r.f, "SET_SKEW CLEAR=1"); KC_CHECK_EQ(c.gm->resets, 2); KC_CHECK_BITS_EQ(sk->xy_factor(), 0.0); KC_CHECK_BITS_EQ(sk->yz_factor(), 0.0);
}
KC_TEST(p4msh_skew_set_skew_format_errors) {   // :104-112: the error names the plane and quotes the command line
  MsRig r(ms_cfg()); auto sk = r.skew(); for (const char* l : {"SET_SKEW XY=1,2", "SET_SKEW XZ=1,2,x", "SET_SKEW YZ=1,2,3,4"}) { const std::string line = l; KC_CHECK_EQ(ms_run(r.f, line).error, "skew_correction: improperly formatted entry for plane [" + line.substr(9, 2) + "]\n" + line); }
}
