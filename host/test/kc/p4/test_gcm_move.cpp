// SPDX-License-Identifier: GPL-3.0-only
// gcm GM.3 (K/extras/gcode_move.py:78-88, 113-144): G1 and G0 for the axes X, Y, Z (the E and F branches are GM.4) and the move-transform chain. Unit
// prefixes p4gcm_g1_ and p4gcm_chain_.
#include "../kctest.h"
#include "gcm_testenv.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4gcm_g1_absolute_sets_position_and_calls_move) {   // gcode_move.py:117-125, 143
  GmRig r; gm_run(r, "G1 X10 Y-5 Z2.5"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)1); if (r.tr.moves.empty()) return;
  CHECK(r.tr.moves[0].first == (std::vector<double>{10., -5., 2.5, 0.})); KC_CHECK_BITS_EQ(r.tr.moves[0].second, 25.0);   // no F: the initial speed
  gm_run(r, "G1 Y7"); CHECK(r.tr.moves.back().first == (std::vector<double>{10., 7., 2.5, 0.}));   // an absent axis keeps its value
}
KC_TEST(p4gcm_g1_relative_adds_to_last_position) {   // :120-122
  GmRig r(true, {1., 2., 3., 4.}); gm_run(r, "G91"); gm_run(r, "G1 X10"); gm_run(r, "G1 X10 Z-1"); CHECK(r.gm->last_position() == (std::vector<double>{21., 2., 2., 4.}));
}
KC_TEST(p4gcm_g1_g0_is_the_same_handler) {   // :35
  GmRig r; gm_run(r, "G0 X5 Y6"); gm_run(r, "G1 X5 Y6"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)2); if (r.tr.moves.size() == 2) CHECK(r.tr.moves[0] == r.tr.moves[1]);
}
KC_TEST(p4gcm_g1_without_axes_still_calls_move) {   // contract 6.2 m25: "G1 XABC" is the token XABC, not an axis (parse_line); the move to the current position is still made
  GmRig r(true, {1., 2., 3., 4.}); gm_run(r, "G1 XABC"); gm_run(r, "G1"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)2);
  for (const auto& m : r.tr.moves) CHECK(m.first == (std::vector<double>{1., 2., 3., 4.}));
}
KC_TEST(p4gcm_g1_unparsable_value_text_and_partial_update) {   // :140-142, F2 3.2: X is applied before Y fails
  GmRig r; KC_CHECK_EQ(gm_err(r, "G1 X5 Y1.2.3"), std::string("Unable to parse move 'G1 X5 Y1.2.3'")); KC_CHECK_BITS_EQ(r.gm->last_position()[0], 5.0); CHECK(r.tr.moves.empty());
  KC_CHECK_EQ(gm_err(r, "G1 X"), std::string("Unable to parse move 'G1 X'"));
}
KC_TEST(p4gcm_g1_overflow_value_is_inf) {   // CPython's float() turns a digit text that overflows into inf without an error (F2 3.2: UNVERIFIED for py_float; if it rejects the text, stop and report, ph_gcode_rt is not edited). The text has no letter: "X1e999" would be split at the E (X='1', E='999') by the parse_line tokenizer, so 400 digits are used
  GmRig r; gm_run(r, "G1 X" + std::string(400, '1')); CHECK(std::isinf(r.gm->last_position()[0])); KC_CHECK_EQ(r.tr.moves.size(), (size_t)1);
}
KC_TEST(p4gcm_chain_outermost_transform_gets_move_and_position) {   // F4 2: bed_mesh (constructor, no force), skew (connect, force) keeps its next transform
  std::vector<std::string> log; GmRig r(false); GmTransform bed, skew; bed.name = "bed"; skew.name = "skew"; bed.log = skew.log = &log;
  skew.pos = {0., 0., 0., 0.};                                     // a transform's get_position gives four reals; G1 X1 writes element 0
  CHECK(r.gm->set_move_transform(&bed) == nullptr);              // the toolhead is not built yet
  CHECK(r.gm->set_move_transform(&skew, true) == &bed);
  r.reg_ready(); r.gm->handle_ready(); gm_run(r, "G1 X1");     // no toolhead lookup: a transform is set
  KC_CHECK_EQ(log, (std::vector<std::string>{"skew.get_position", "skew.move"}));
}
KC_TEST(p4gcm_chain_force_replace_returns_previous_and_switches_source) {   // :78-88
  GmRig r(false); GmTransform t1, t2; t1.name = "t1"; t2.name = "t2"; CHECK(r.gm->set_move_transform(&t1) == nullptr); r.reg_ready(); r.gm->handle_ready();
  CHECK(r.gm->set_move_transform(&t2, true) == &t1); t2.pos = {3., 3., 3., 3.}; r.gm->reset_last_position(); CHECK(r.gm->last_position() == t2.pos);
  gm_run(r, "G1 X1"); KC_CHECK_EQ(t2.moves.size(), (size_t)1); CHECK(t1.moves.empty());
}
KC_TEST(p4gcm_chain_toolhead_put_back) {   // exclude_object._unregister_transform: set_move_transform(next_transform, force=True) with the toolhead as next_transform (exclude_object.py:62-73)
  GmRig r(false); auto th = gm_add_toolhead(r); GmTransform t1; t1.name = "t1"; MoveTransform* prev = r.gm->set_move_transform(&t1);
  CHECK(prev == static_cast<MoveTransform*>(th.get())); r.gm->set_move_transform(prev, true); CHECK(r.gm->move_transform() == prev);   // the toolhead IS the transform now, not None
  th->pos = {5., 6., 7., 8.}; r.reg_ready(); r.gm->handle_ready(); CHECK(r.gm->last_position() == th->pos); gm_run(r, "G1 X1");
  KC_CHECK_EQ(th->moves.size(), (size_t)1); CHECK(t1.moves.empty());
  KC_CHECK_EQ(gm_what_of([&] { r.gm->set_move_transform(&t1); }), std::string("G-Code move transform already specified"));
}
KC_TEST(p4gcm_chain_failed_move_then_command_error_resets) {   // F2 0.1 (b), REF/m20 S#4: the S record of a failing G1 X500 still shows X 500; the gcode:command_error handler resets afterwards
  GmRig r; r.tr.throw_text = "Move out of range: 500.000 0.000 0.000 [0.000]"; r.tr.pos = {20., 0., 0., 0.}; r.gm->reset_last_position();
  KC_CHECK_EQ(gm_err(r, "G1 X500"), std::string("Move out of range: 500.000 0.000 0.000 [0.000]")); KC_CHECK_BITS_EQ(r.gm->last_position()[0], 500.0);
  r.f.printer->send_event("gcode:command_error"); KC_CHECK_BITS_EQ(r.gm->last_position()[0], 20.0);
}
