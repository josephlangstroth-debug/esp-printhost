// SPDX-License-Identifier: GPL-3.0-only
// hom H.5 (contract 4.4 D9, 4.17): ProbeSessionHelper::get_probe_params (K/extras/probe.py:290-309), the probe session state (:264-289, 360-363), the two
// gcode:command_error handlers (:217-222, 268-273) and the PrinterProbe delegates (:568-577), on bare_probe. Unit prefix p4hom_probe_.
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/probe_impl.h"
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4hom_probe_params_defaults_and_overrides) {   // :290-309 over :251-261; contract 6.1 bare_probe (speed 5, lift_speed 20, samples 1); defaults sample_retract_dist 2., tolerance 0.100, retries 0, "average"
  HmRig r(hm_probe_cfg()); auto p = r.load<PrinterProbe>("probe");
  ProbeParams q = p->get_probe_params(); KC_CHECK_BITS_EQ(q.probe_speed, 5.0); KC_CHECK_BITS_EQ(q.lift_speed, 20.0); KC_CHECK_EQ(q.samples, 1); KC_CHECK_BITS_EQ(q.sample_retract_dist, 2.0);
  KC_CHECK_BITS_EQ(q.samples_tolerance, 0.100); KC_CHECK_EQ(q.samples_tolerance_retries, 0); KC_CHECK_EQ(q.samples_result, std::string("average"));
  auto g = hm_cmd(r, "PROBE PROBE_SPEED=2 LIFT_SPEED=7 SAMPLES=3 SAMPLE_RETRACT_DIST=1.5 SAMPLES_TOLERANCE=0 SAMPLES_TOLERANCE_RETRIES=2 SAMPLES_RESULT=median"); ProbeParams o = p->get_probe_params(&g);
  KC_CHECK_BITS_EQ(o.probe_speed, 2.0); KC_CHECK_BITS_EQ(o.lift_speed, 7.0); KC_CHECK_EQ(o.samples, 3); KC_CHECK_BITS_EQ(o.sample_retract_dist, 1.5); KC_CHECK_BITS_EQ(o.samples_tolerance, 0.0); KC_CHECK_EQ(o.samples_tolerance_retries, 2); KC_CHECK_EQ(o.samples_result, std::string("median"));
}

KC_TEST(p4hom_probe_params_error_texts) {   // F3 0.11 (PR/f3e1, f3e2): a real bound prints "above 0.0", an int bound prints "minimum of 1"; the other two bounds by the same rule
  HmRig r(hm_probe_cfg()); auto p = r.load<PrinterProbe>("probe");
  auto text = [&](const char* line) { auto g = hm_cmd(r, line); try { p->get_probe_params(&g); } catch (const ph::gc::CommandError& e) { return std::string(e.text()); } return std::string(); };
  KC_CHECK_EQ(text("PROBE PROBE_SPEED=0"), std::string("Error on 'PROBE PROBE_SPEED=0': PROBE_SPEED must be above 0.0"));
  KC_CHECK_EQ(text("PROBE_ACCURACY SAMPLES=0"), std::string("Error on 'PROBE_ACCURACY SAMPLES=0': SAMPLES must have minimum of 1"));
  KC_CHECK_EQ(text("PROBE SAMPLES_TOLERANCE=-1"), std::string("Error on 'PROBE SAMPLES_TOLERANCE=-1': SAMPLES_TOLERANCE must have minimum of 0.0"));
  KC_CHECK_EQ(text("PROBE SAMPLES_TOLERANCE_RETRIES=-1"), std::string("Error on 'PROBE SAMPLES_TOLERANCE_RETRIES=-1': SAMPLES_TOLERANCE_RETRIES must have minimum of 0"));
}

KC_TEST(p4hom_probe_session_state_machine) {   // :264-266, 277-289, 360-363
  HmRig r(hm_probe_cfg()); auto p = r.load<PrinterProbe>("probe");
  auto& s = p->session(); auto g = hm_cmd(r, "PROBE"); const std::string bad = "Internal probe error - start/end probe session mismatch"; CHECK(!s.multi_probe_pending());
  s.start_probe_session(g); CHECK(s.multi_probe_pending()); KC_CHECK_EQ(hm_err_of([&] { p->start_probe_session(g); }), bad);
  s.push_result_for_test({1., 2., 3.}); auto got = s.pull_probed_results(); KC_CHECK_EQ(got.size(), (size_t)1); KC_CHECK_EQ(s.results().size(), (size_t)0);   // pull empties the list
  s.end_probe_session(); CHECK(!s.multi_probe_pending()); KC_CHECK_EQ(hm_err_of([&] { s.end_probe_session(); }), bad);
}

KC_TEST(p4hom_probe_session_command_error_event_ends_session) {   // :268-273: the gcode:command_error handler ends a pending session silently; nothing without one
  HmRig r(std::string(kHmMcu) + kHmProbe + kHmStepperZProbe); r.add_toolhead(); auto p = r.load<PrinterProbe>("probe");   // no [printer]: only the two probe handlers listen
  auto& s = p->session(); auto g = hm_cmd(r, "PROBE"); r.f.printer->send_event("gcode:command_error"); CHECK(!s.multi_probe_pending());
  s.start_probe_session(g); r.f.printer->send_event("gcode:command_error"); CHECK(!s.multi_probe_pending());
}

KC_TEST(p4hom_probe_printer_probe_delegates) {   // :568-577: get_probe_params and start_probe_session of PrinterProbe are the session helper's
  HmRig r(hm_probe_cfg()); auto p = r.load<PrinterProbe>("probe");
  auto g = hm_cmd(r, "PROBE SAMPLES=4"); KC_CHECK_EQ(p->get_probe_params(&g).samples, 4); p->start_probe_session(g); CHECK(p->session().multi_probe_pending());
}
