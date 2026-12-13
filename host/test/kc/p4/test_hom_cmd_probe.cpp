// SPDX-License-Identifier: GPL-3.0-only
// hom H.7 (F3 5.1, 4, 0.10): the commands PROBE and QUERY_PROBE of ProbeCommandHelper (K/extras/probe.py:70-82) and run_single_probe (:488-493) on the
// HmProbeRig, the probing move replaced by the session's probing hook (no integration). Unit prefixes p4hom_cmd_probe_, p4hom_cmd_query_probe_.
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/probe_impl.h"
#include <ph/kc/status.h>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4hom_cmd_probe_result_row_and_last_z) {   // :79-82; F3 5.1 K rows and S last_z_result -0x1.4000000000000p+2
  HmProbeRig r;
  r.epos(-5.0); hm_run(r, "PROBE"); KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"// probe at 100.000,100.000 is z=-5.000000", "// Result is z=-5.000000"}));
  KC_CHECK_BITS_EQ(r.p->get_status(0.0).find("last_z_result")->as_real(), -5.0); CHECK(!r.s.multi_probe_pending());   // run_single_probe ended its session
}

KC_TEST(p4hom_cmd_probe_sign_bit_nan_prints_nan) {   // :81, 328-329: "Result is z=%.6f" prints "nan" for every NaN (C: "-nan" for a sign-bit one); last_z_result keeps the NaN
  HmProbeRig r; const double nn = std::copysign(std::numeric_limits<double>::quiet_NaN(), -1.0);
  r.epos(nn); hm_run(r, "PROBE"); KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"// probe at 100.000,100.000 is z=nan", "// Result is z=nan"}));
  CHECK(std::isnan(r.p->get_status(0.0).find("last_z_result")->as_real()));
}

KC_TEST(p4hom_cmd_probe_error_leaves_session_for_the_event) {   // run_single_probe has no try/finally: the session ends at gcode:command_error (:268-273); last_z_result is untouched
  HmProbeRig r;
  r.th->homed = "xy"; KC_CHECK_EQ(hm_err(r, "PROBE"), std::string("Must home before probe")); CHECK(r.s.multi_probe_pending());
  r.f.printer->send_event("gcode:command_error"); CHECK(!r.s.multi_probe_pending()); KC_CHECK_BITS_EQ(r.p->get_status(0.0).find("last_z_result")->as_real(), 0.0);
}

KC_TEST(p4hom_cmd_query_probe_text_state_and_print_time) {   // :70-77; F3 0.10 "// probe: open", last_query the Int 0 afterwards; print time from get_last_move_time
  HmProbeRig r;
  r.th->last_move_time = 2.5; double seen = -1.; r.p->cmd_helper().query_endstop = [&](double t) { seen = t; return 0; }; hm_run(r, "QUERY_PROBE");
  KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"// probe: open"})); KC_CHECK_BITS_EQ(seen, 2.5); CHECK(r.p->get_status(0.0).find("last_query")->kind() == StatusVal::Kind::Int);
  r.p->cmd_helper().query_endstop = [](double) { return 1; }; hm_run(r, "QUERY_PROBE"); KC_CHECK_EQ(std::string(hm_k(r).back()), std::string("// probe: TRIGGERED"));   // wrapped: back() of a temporary
  r.p->cmd_helper().query_endstop = nullptr; KC_CHECK_EQ(hm_err(r, "QUERY_PROBE"), std::string("Probe does not support QUERY_PROBE"));   // :71-72: checked before the print time is read
}
