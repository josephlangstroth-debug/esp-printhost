// SPDX-License-Identifier: GPL-3.0-only
// hom H.12 (contract 4.10, 4.11, 4.12; F3 0.5): the runtime of ProbeEndstopWrapper (K/extras/probe.py:501-559: no cast, the templates through the handle,
// probe_prepare, probe_finish, the multi probe states, the toolhead check of _lower_probe and _raise_probe) and the four homing handlers of HomingViaProbeHelper
// (:176-229). Unit prefixes p4hom_wrapper_ and p4hom_probe_helper_. The last test needs HO-A (gcm's handlers of the real toolhead run first).
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/homing_impl.h"
#include "../../../src/kc/motion/kinematics_impl.h"
#include "../../../src/kc/motion/rail_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include <ph/kc/chips.h>
#include <ph/kc/endstop.h>
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4hom_wrapper_is_endstop_object) {   // contract 4.12: no cast; the rail's as_endstop() reaches the wrapper; get_position_endstop is z_offset
  HmProbeRig r; auto w = r.p->mcu_probe(); EndstopObject* e = static_cast<PinObject&>(*w).as_endstop(); CHECK(e == static_cast<EndstopObject*>(w.get()));
  KC_CHECK_BITS_EQ(*e->get_position_endstop(), 1.5); CHECK(&w->mcu_endstop() != static_cast<EndstopObject*>(w.get()));   // the inner endstop is the one the pin made
}
KC_TEST(p4hom_wrapper_stow_each_sample_prepare_finish) {   // :524-557, stow_on_each_sample true: one activate per prepare, one deactivate per finish, multi stays Off (F3 0.5: two counted lines per move)
  HmProbeRig r; auto w = r.p->mcu_probe(); auto act = r.macro->templates["activate_gcode"], deact = r.macro->templates["deactivate_gcode"];
  w->probe_prepare(nullptr); KC_CHECK_EQ(act->runs, 1); w->probe_finish(nullptr); KC_CHECK_EQ(deact->runs, 1); w->probe_prepare(nullptr); KC_CHECK_EQ(act->runs, 2);
}
KC_TEST(p4hom_wrapper_multi_probe_states) {   // :538-557, deactivate_on_each_sample False: begin -> First; the first prepare lowers once and goes On; finish does nothing; end raises once and goes Off
  HmProbeRig r(nullptr, "deactivate_on_each_sample: False\n"); auto w = r.p->mcu_probe(); auto act = r.macro->templates["activate_gcode"], deact = r.macro->templates["deactivate_gcode"];
  w->multi_probe_begin(); w->probe_prepare(nullptr); w->probe_prepare(nullptr); KC_CHECK_EQ(act->runs, 1); w->probe_finish(nullptr); KC_CHECK_EQ(deact->runs, 0); w->multi_probe_end(); KC_CHECK_EQ(deact->runs, 1);
}
KC_TEST(p4hom_wrapper_toolhead_moved_errors) {   // :524-537: the first three coordinates of get_position must not change across the template
  HmProbeRig r; auto w = r.p->mcu_probe(); auto act = r.macro->templates["activate_gcode"], deact = r.macro->templates["deactivate_gcode"];
  act->on_run = [&] { r.th->pos[0] += 1.0; }; KC_CHECK_EQ(hm_err_of([&] { w->probe_prepare(nullptr); }), std::string("Toolhead moved during probe activate_gcode script"));
  deact->on_run = [&] { r.th->pos[1] += 1.0; }; KC_CHECK_EQ(hm_err_of([&] { w->probe_finish(nullptr); }), std::string("Toolhead moved during probe deactivate_gcode script"));
}
KC_TEST(p4hom_probe_helper_move_events_only_for_the_probe_endstop) {   // :203-208
  HmRig r(hm_probe_cfg()); auto w = r.load<PrinterProbe>("probe")->mcu_probe(); auto act = r.macro->templates["activate_gcode"], deact = r.macro->templates["deactivate_gcode"]; HmEndstop other(r.f.mcu());
  HomingMove with(*r.f.printer, {{static_cast<EndstopObject*>(w.get()), "probe"}}), without(*r.f.printer, {{&other, "x"}});
  r.f.printer->send_event("homing:homing_move_begin", EventArgs{{}, &without}); KC_CHECK_EQ(act->runs, 0); r.f.printer->send_event("homing:homing_move_begin", EventArgs{{}, &with}); KC_CHECK_EQ(act->runs, 1);
  r.f.printer->send_event("homing:homing_move_end", EventArgs{{}, &with}); KC_CHECK_EQ(deact->runs, 1);
}
KC_TEST(p4hom_probe_helper_home_rails_and_error_reset) {   // :209-229: the z rail holds the wrapper, the x rail does not; the command_error handler swallows an error of multi_probe_end; needs HO-A (gcm's real home_rails_end and command_error handlers run first)
  HmRig r(hm_probe_cfg("deactivate_on_each_sample: False\n")); r.load<PrinterProbe>("probe"); auto deact = r.macro->templates["deactivate_gcode"];
  auto rails = r.f.printer->lookup_as<ToolHeadImpl>("toolhead")->get_kinematics().rails(); std::vector<std::shared_ptr<PrinterRail>> xs{rails[0]}, zs{rails[2]};
  Homing hs(*r.f.printer);   // contract 4.10: object is the Homing* (empty axes); gcm's handler, registered before the probe's, reads get_axes() through it
  auto ev = [&](const char* n, const std::vector<std::shared_ptr<PrinterRail>>& v) { r.f.printer->send_event(n, EventArgs{{}, &hs, const_cast<void*>(static_cast<const void*>(&v))}); };
  ev("homing:home_rails_begin", xs); ev("homing:home_rails_end", xs); KC_CHECK_EQ(deact->runs, 0);   // the x rail does not hold the wrapper
  ev("homing:home_rails_begin", zs); ev("homing:home_rails_end", zs); KC_CHECK_EQ(deact->runs, 1);   // multi_probe_end raised the probe once
  ev("homing:home_rails_begin", zs); deact->on_run = [] { throw ph::kc::CommandError("x"); }; r.f.printer->send_event("gcode:command_error"); KC_CHECK_EQ(deact->runs, 2);   // the handler ran multi_probe_end and swallowed its error
  deact->on_run = nullptr; ev("homing:home_rails_end", zs); KC_CHECK_EQ(deact->runs, 2);   // the pending flag was cleared: the end event does nothing
}
