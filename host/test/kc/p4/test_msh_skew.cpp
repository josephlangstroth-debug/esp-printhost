// SPDX-License-Identifier: GPL-3.0-only
// msh: the PrinterSkew transform of K/extras/skew_correction.py:57-77 (B.13): calc_skew through move, the round trip with calc_unskew, _update_skew's
// reset of the last position by SET_SKEW CLEAR and SKEW_PROFILE LOAD, and the format errors of SET_SKEW (:96-125), then SKEW_PROFILE SAVE and REMOVE
// (:126-158, B.19: the pending items of configfile, the local storage and the texts), then calc_skew_factor, SET_SKEW with lengths, GET_CURRENT_SKEW and
// CALC_MEASURED_SKEW (:14-17, 78-115, B.20: the trig of HO-N), against the chain of fakes (MsRig); no integration.
#include "../kctest.h"
#include "msh_testenv.h"
#include <string>
#include <vector>

using namespace ph::kc;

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
KC_TEST(p4msh_skew_profile_save_pending_and_text) {   // :129-146: str(float) of the three factors; the profile joins the local storage
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsSkewProfiles)); auto &f = r.f; auto sk = r.skew(); ms_run(f, "SKEW_PROFILE LOAD=p2"); auto o = ms_run(f, "SKEW_PROFILE SAVE=p3");
  KC_CHECK_EQ(o.out, (std::vector<std::string>{"// Skew Correction state has been saved to profile [p3]\n// for the current session.  The SAVE_CONFIG command will\n// update the printer config file and restart the printer."}));
  StatusVal cs = f.cf->get_status(0.); const StatusVal& p = *cs.find("save_config_pending_items")->find("skew_correction p3"); KC_CHECK_EQ(p.find("xy_skew")->as_str(), std::string("0.0625")); KC_CHECK_EQ(p.find("xz_skew")->as_str(), std::string("0.03125")); KC_CHECK_EQ(p.find("yz_skew")->as_str(), std::string("0.015625")); CHECK(sk->skew_profiles().count("p3") == 1);
}
KC_TEST(p4msh_skew_profile_remove_texts) {   // :147-158: a section set this session becomes null; an unknown name has its own text
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsSkewProfiles)); auto &f = r.f; auto sk = r.skew(); ms_run(f, "SKEW_PROFILE LOAD=p2"); ms_run(f, "SKEW_PROFILE SAVE=p3");
  KC_CHECK_EQ(ms_run(f, "SKEW_PROFILE REMOVE=p3").out, (std::vector<std::string>{"// Profile [p3] removed from storage for this session.\n// The SAVE_CONFIG command will update the printer\n// configuration and restart the printer"}));
  CHECK(f.cf->get_status(0.).find("save_config_pending_items")->find("skew_correction p3")->kind() == StatusVal::Kind::None); CHECK(sk->skew_profiles().count("p3") == 0); KC_CHECK_EQ(ms_run(f, "SKEW_PROFILE REMOVE=nosuch").out, (std::vector<std::string>{"// skew_correction: No profile named [nosuch] to remove"}));
}
KC_TEST(p4msh_skew_calc_factor_vectors) {   // RES/unit:unit_skew_factor (real module); the two error classes are plain exceptions
  KC_CHECK_BITS_EQ(calc_skew_factor(141.5, 141.2, 100.0), 0.0021223946974441455); KC_CHECK_BITS_EQ(calc_skew_factor(100.2, 99.9, 70.9), 0.002998535926819172); KC_CHECK_BITS_EQ(calc_skew_factor(141.421356, 141.421356, 100.0), 0.0);
  KC_CHECK_BITS_EQ(calc_skew_factor(283.0, 282.0, 200.0), 0.003539844502772926); KC_CHECK_BITS_EQ(calc_skew_factor(150.0, 140.0, 100.0), 0.06913409073967144);
  KC_CHECK_EQ(ms_what_of([&] { calc_skew_factor(1., 1., 10.); }), std::string("math domain error")); KC_CHECK_EQ(ms_what_of([&] { calc_skew_factor(1., 1., 1.); }), std::string("float division by zero"));
}
KC_TEST(p4msh_skew_set_skew_planes_and_report) {   // :78-115: SET_SKEW XY=... sets one factor and does NOT reset the position; the report prints six decimals and two for degrees
  MsRig r(ms_cfg()); auto &c = r.c; auto sk = r.skew(); ms_run(r.f, "SET_SKEW XY=141.5,141.2,100"); KC_CHECK_BITS_EQ(sk->xy_factor(), 0.0021223946974441455); KC_CHECK_EQ(c.gm->resets, 0);
  KC_CHECK_EQ(ms_run(r.f, "GET_CURRENT_SKEW").out, (std::vector<std::string>{"// Current Printer Skew:\n// XY Skew: 0.002122 radians, 0.12 degrees\n// XZ Skew: 0.000000 radians, 0.00 degrees\n// YZ Skew: 0.000000 radians, 0.00 degrees"}));
}
KC_TEST(p4msh_skew_calc_measured_skew_text) {   // :88-95
  MsRig r(ms_cfg()); auto sk = r.skew(); KC_CHECK_EQ(ms_run(r.f, "CALC_MEASURED_SKEW AC=141.5 BD=141.2 AD=100").out, (std::vector<std::string>{"// Calculated Skew: 0.002122 radians, 0.12 degrees"}));
  CHECK(ms_run(r.f, "CALC_MEASURED_SKEW AC=0 BD=1 AD=1").error.rfind("Error on 'CALC_MEASURED_SKEW AC=0 BD=1 AD=1': AC must be above", 0) == 0);
}
KC_TEST(p4msh_skew_move_with_set_skew_factor) {   // RES/base:skew end to end through the trig: the same two toolhead positions as B.13
  MsRig r(ms_cfg()); auto &c = r.c; auto sk = r.skew(); ms_run(r.f, "SET_SKEW XY=141.5,141.2,100"); sk->move({100., 100., 0.3, 0.}, 50.); sk->move({150., 120., 5., 0.}, 50.);
  CHECK(ms_bits_eq(c.th->moves[0].first, {99.78776053025558, 100.0, 0.3, 0.0})); CHECK(ms_bits_eq(c.th->moves[1].first, {149.7453126363067, 120.0, 5.0, 0.0}));
}
KC_TEST(p4msh_skew_nan_sign_current_skew) {   // NaN-sign rule, :78-87: a stored xy_skew of -nan, loaded, prints Python's 'nan' for "%.6f" and for "%.2f" of math.degrees (the NaN stays a NaN)
  MsRig r(ms_cfg(kMsBedMeshDefault, "[skew_correction pn]\nxy_skew: -nan\nxz_skew: 0\nyz_skew: 0\n")); auto sk = r.skew(); ms_run(r.f, "SKEW_PROFILE LOAD=pn");
  KC_CHECK_EQ(ms_run(r.f, "GET_CURRENT_SKEW").out, (std::vector<std::string>{"// Current Printer Skew:\n// XY Skew: nan radians, nan degrees\n// XZ Skew: 0.000000 radians, 0.00 degrees\n// YZ Skew: 0.000000 radians, 0.00 degrees"}));
}
