// SPDX-License-Identifier: GPL-3.0-only
// gcm GM.2 (K/extras/gcode_move.py:13-18, 109-111): the event handlers of GCodeMove. Unit prefix p4gcm_event_.
#include "../kctest.h"
#include "gcm_testenv.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <initializer_list>
#include <vector>

using namespace ph::kc;

KC_TEST(p4gcm_event_reset_last_position_on_three_events) {   // gcode_move.py:13-18, 109-111; F2 3.3
  GmRig r; double v = 1.0; for (const char* ev : {"toolhead:set_position", "toolhead:manual_move", "gcode:command_error"}) { r.tr.pos = {v, v, v, v}; r.f.printer->send_event(ev); CHECK(r.gm->last_position() == r.tr.pos); v += 1.0; }
}
