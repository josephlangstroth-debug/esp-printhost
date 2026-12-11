// SPDX-License-Identifier: GPL-3.0-only
// msh: the named_offsets transform of R/named_offsets.py:41-72, 253-289, 292-361, 366-380 (B.21): move and get_position with the combined offset, the
// left-to-right sum and its clamp to ZERO_OFFSET through py_isclose, the status, the stepper_enable:motor_off reset by event, the error texts and the two plan 4
// shells (offset_changed with MOVE, the macro echo), against the chain of fakes (MsRig); no integration.
#include "../kctest.h"
#include "msh_testenv.h"
#include "../../../src/kc/misc/named_offsets_impl.h"
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// the manager with the macro echo counted instead of run
struct MsOffsets : NamedOffsetManager {
    using NamedOffsetManager::NamedOffsetManager;
    void debug_echo(const std::string&, const std::string&) override { echoes++; }
    int echoes = 0;
};

}  // namespace

KC_TEST(p4msh_offsets_move_and_get_position_keep_zero_signs) {   // :347-361, F4 11: move does pos[i] += 0.0 (-0.0 becomes +0.0), get_position does pos[i] -= 0.0 (-0.0 stays)
  MsRig r(ms_cfg(kMsBedMeshDefault, "[named_offsets]\n")); auto &f = r.f, &c = r.c; Config cfg = f.root.getsection("named_offsets"); MsOffsets off(*f.printer, cfg); off.bind(c.gm);
  off.move({-0.0, 1., 2., 3.}, 9.); KC_CHECK_BITS_EQ(c.th->moves[0].first[0], 0.0); c.th->pos = {-0.0, 0., 0., 0.}; KC_CHECK_BITS_EQ(off.get_position()[0], -0.0);
  off.set_offset("toolhead_alignment", {0.5, -0.25, 0., 0.}); off.move({1., 2., 3., 4.}, 9.); CHECK(ms_bits_eq(c.th->moves[1].first, {1.5, 1.75, 3., 4.})); c.th->pos = {0., 0., 0., 0.}; CHECK(ms_bits_eq(off.get_position(), {-0.5, 0.25, 0., 0.}));
}
KC_TEST(p4msh_offsets_changed_sum_and_clamp) {   // :253-289, 380: 0.1 + 0.2 - 0.3 = 5.55e-17 is clamped to exact zero; the status is rebuilt on every change
  MsRig r(ms_cfg(kMsBedMeshDefault, "[named_offsets]\n")); auto &f = r.f, &c = r.c; Config cfg = f.root.getsection("named_offsets"); MsOffsets off(*f.printer, cfg); off.bind(c.gm);
  off.set_offset("toolhead_alignment", {0.1, 0., 0., 0.}); off.set_offset("idex_mode", {0.2, 0., 0., 0.}); KC_CHECK_BITS_EQ(off.get_status(0.).find("combined_offset")->items()[0].as_real(), 0.1 + 0.2);
  off.set_offset("true_zero_correction", {-0.3, 0., 0., 0.}); StatusVal st = off.get_status(0.); KC_CHECK_BITS_EQ(st.find("combined_offset")->items()[0].as_real(), 0.0); CHECK(st.find("combined_offset")->is_coord()); KC_CHECK_EQ(st.entries().size(), (size_t)6); KC_CHECK_EQ(st.entries()[0].first, std::string("toolhead_alignment"));
}
KC_TEST(p4msh_offsets_motor_off_resets_by_event) {   // :125-126, 324-342: motor_off removes the entries that list it (the alignment), keeps user_probe_z_offset, resets the position once, echoes once per removed entry
  MsRig r(ms_cfg(kMsBedMeshDefault, "[named_offsets]\n")); auto &f = r.f, &c = r.c; Config cfg = f.root.getsection("named_offsets"); MsOffsets off(*f.printer, cfg); off.bind(c.gm);
  off.set_offset("toolhead_alignment", {1., 0., 0., 0.}); off.set_offset("user_probe_z_offset", {0., 0., 0.5, 0.}); const int r0 = c.gm->resets, e0 = off.echoes; f.printer->send_event("stepper_enable:motor_off", EventArgs{});
  KC_CHECK_EQ(off.echoes, e0 + 1); KC_CHECK_EQ(c.gm->resets, r0 + 1); KC_CHECK_BITS_EQ(off.get_status(0.).find("combined_offset")->items()[2].as_real(), 0.5); f.printer->send_event("stepper_enable:motor_off", EventArgs{}); KC_CHECK_EQ(c.gm->resets, r0 + 1);
}
KC_TEST(p4msh_offsets_errors_and_plan4_shells) {   // :292-310 texts; an unchanged offset resets nothing; MOVE and the macro echo are plan 4
  MsRig r(ms_cfg(kMsBedMeshDefault, "[named_offsets]\n")); auto &f = r.f, &c = r.c; Config cfg = f.root.getsection("named_offsets"); MsOffsets off(*f.printer, cfg); off.bind(c.gm);
  KC_CHECK_EQ(ms_what_of([&] { off.set_offset("nosuch", {1., 0., 0., 0.}); }), std::string("Offset name 'nosuch' is not recognized.")); KC_CHECK_EQ(ms_what_of([&] { off.reset_on_event("nosuch"); }), std::string("Event 'nosuch' is not recognized."));
  off.set_offset("idex_mode", {1., 0., 0., 0.}); const int r0 = c.gm->resets; off.set_offset("idex_mode", {1., 0., 0., 0.}); KC_CHECK_EQ(c.gm->resets, r0);
  KC_CHECK_EQ(ms_what_of([&] { off.set_offset("idex_mode", {2., 0., 0., 0.}, true); }), std::string("NamedOffsetManager._offset_changed: MOVE: plan 4"));
  MsRig q(ms_cfg(kMsBedMeshDefault, "[named_offsets]\n")); Config cq = q.f.root.getsection("named_offsets"); NamedOffsetManager plain(*q.f.printer, cq); plain.bind(q.c.gm);   // a second manager in `r` would register the commands twice
  KC_CHECK_EQ(ms_what_of([&] { plain.set_offset("idex_mode", {1., 0., 0., 0.}); }), std::string("NamedOffsetManager._debug_echo: plan 4"));
}
