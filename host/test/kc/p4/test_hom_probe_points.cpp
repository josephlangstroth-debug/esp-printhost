// SPDX-License-Identifier: GPL-3.0-only
// hom H.10 (contract 4.17; F3 5.3, 0.11): ProbePointsHelper::set_finalize_callback and start_probe (K/extras/probe.py:411-468), no integration: HmPointsRig
// drives the helper over the probe session and the toolhead double. Unit prefix p4hom_probe_points_. Lists of reals are compared through hm_hex (hom_testenv.h).
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/probe_points_impl.h"
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4hom_probe_points_move_sequence_with_offsets) {   // :411-419, 424-431, 433-468: nozzle = point - offset; raise at the helper speed first, then at lift_speed; 4 raises + 3 moves
  HmPointsRig r;
  r.h.use_xy_offsets(true); hm_start_probe(r, "BED_MESH_CALIBRATE"); auto& mm = r.th->manual_moves; KC_CHECK_EQ(mm.size(), (size_t)7);
  KC_CHECK_BITS_EQ(mm[0].second, 50.0); KC_CHECK_BITS_EQ(*mm[0].first[2], 5.0); KC_CHECK_BITS_EQ(mm[2].second, 20.0); KC_CHECK_EQ(mm[1].first.size(), (size_t)2);
  KC_CHECK_BITS_EQ(*mm[1].first[0], 40.0); KC_CHECK_BITS_EQ(*mm[1].first[1], 30.0); KC_CHECK_BITS_EQ(mm[1].second, 50.0); KC_CHECK_EQ(r.calls.size(), (size_t)3); CHECK(!r.s.multi_probe_pending());   // 20 - (-20), 20 - (-10)
}

KC_TEST(p4hom_probe_points_no_offsets) { HmPointsRig r; hm_start_probe(r, "BED_MESH_CALIBRATE"); KC_CHECK_BITS_EQ(*r.th->manual_moves[1].first[0], 20.0); KC_CHECK_BITS_EQ(*r.th->manual_moves[1].first[1], 20.0); }   // :415-416

KC_TEST(p4hom_probe_points_callback_gets_offsets_and_results) {   // :419-424, 456-461: get_last_move_time first, then finalize(offsets, results)
  HmPointsRig r;
  std::vector<double> off; size_t nres = 0; r.h.set_finalize_callback([&](const std::vector<double>& o, const std::vector<std::vector<double>>& res) { off = o; nres = res.size(); return false; });
  hm_start_probe(r, "BED_MESH_CALIBRATE"); KC_CHECK_EQ(hm_hex(off), hm_hex({-20., -10., 1.5})); KC_CHECK_EQ(nres, (size_t)3); KC_CHECK_EQ(r.th->lmt_calls, 1);
}

KC_TEST(p4hom_probe_points_retry_restarts_at_point_zero) {   // :461-465: true = retry; probing restarts at point 0 and the loop-top raise is not doubled
  HmPointsRig r;
  int n = 0; r.h.set_finalize_callback([&](const std::vector<double>&, const std::vector<std::vector<double>>&) { return ++n == 1; });
  r.epos(1.25); r.epos(1.5); r.epos(1.75);   // with the three of hm_start_probe, six scripted epos (two passes of three points)
  hm_start_probe(r, "BED_MESH_CALIBRATE"); KC_CHECK_EQ(r.calls.size(), (size_t)6); KC_CHECK_EQ(n, 2);
}

KC_TEST(p4hom_probe_points_errors) {   // :451-453 and F3 0.11 (PR/f3e3): plain text, before any move; :441-447: METHOD manual (lower-cased) is the plan 4 shell
  HmPointsRig r;
  KC_CHECK_EQ(hm_err_of([&] { hm_start_probe(r, "BED_MESH_CALIBRATE HORIZONTAL_MOVE_Z=1"); }), std::string("horizontal_move_z can't be less than probe's z_offset")); KC_CHECK_EQ(r.th->manual_moves.size(), (size_t)0);
  KC_CHECK_EQ(hm_err_of([&] { hm_start_probe(r, "BED_MESH_CALIBRATE METHOD=MANUAL"); }), std::string("ProbePointsHelper._manual_probe_start: plan 4"));
}
