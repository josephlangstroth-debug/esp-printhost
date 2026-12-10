// SPDX-License-Identifier: GPL-3.0-only
// gcm GM.2, GM.10 (K/extras/gcode_move.py:13-18, 59-77, 109-111): the event handlers of GCodeMove. Unit prefix p4gcm_event_.
#include "../kctest.h"
#include "gcm_testenv.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <initializer_list>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4gcm_event_reset_last_position_on_three_events) {   // gcode_move.py:13-18, 109-111; F2 3.3
  GmRig r; double v = 1.0; for (const char* ev : {"toolhead:set_position", "toolhead:manual_move", "gcode:command_error"}) { r.tr.pos = {v, v, v, v}; r.f.printer->send_event(ev); CHECK(r.gm->last_position() == r.tr.pos); v += 1.0; }
}
KC_TEST(p4gcm_event_shutdown_clears_ready) {   // :59-69
  GmRig r; r.f.printer->send_event("klippy:shutdown"); r.tr.pos = {7., 7., 7., 7.}; r.f.printer->send_event("toolhead:set_position");
  CHECK(r.gm->last_position() == (std::vector<double>{0., 0., 0., 0.}));                               // not ready: reset_last_position does nothing
}
KC_TEST(p4gcm_event_activate_extruder_resets_factor_and_base_e) {   // :70-73
  GmRig r; gm_run(r, "M221 S50"); gm_run(r, "G1 E4"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 2.0); r.tr.pos = {0., 0., 0., 3.}; r.f.printer->send_event("extruder:activate_extruder");
  KC_CHECK_BITS_EQ(gm_real(r, "extrude_factor"), 1.0); CHECK(gm_coord(r, "position") == (std::vector<double>{0., 0., 0., 3.})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{0., 0., 0., 0.}));
}
KC_TEST(p4gcm_event_home_rails_end_base_from_homing_position) {   // :74-77 through apply_home_rails_end
  GmRig r; gm_run(r, "SET_GCODE_OFFSET X=1.5 Z=0.25"); gm_run(r, "G1 X10 Y10"); gm_run(r, "G92 Y3"); r.tr.pos = {0., 0., 0., 0.};     // homing moved the toolhead to the origin
  r.gm->apply_home_rails_end({0, 2}); CHECK(r.gm->last_position() == (std::vector<double>{0., 0., 0., 0.}));
  CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{-1.5, -7., -0.25, 0.}));                   // X and Z bases are the homing offsets, Y keeps its G92 base (10 - 3)
  KC_CHECK_EQ(gm_what_of([&] { r.f.printer->send_event("homing:home_rails_end"); }), std::string("homing:home_rails_end without a Homing object"));   // contract 4.10: object is the Homing*; a null one is refused, never dereferenced
}
