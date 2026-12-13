// SPDX-License-Identifier: GPL-3.0-only
// hom H.6 (contract 4.14 S1, 4.10, 4.3, 5.4): ProbeSessionHelper::run_probe and _probe (K/extras/probe.py:10-14, 310-359) on the HmProbeRig, the probing move
// replaced by the session's probing hook (no integration), and the S1 seam that replaces run_probe when StartArgs::probe_model is set. Unit prefix p4hom_probe_
// and p4hom_run_probe_.
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/probe_impl.h"
#include <ph/kc/probe_model.h>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4hom_run_probe_session_and_homed_checks) {   // :311-314, 332-333; F3 0.11: both checks come before anything moves
  HmProbeRig r;
  KC_CHECK_EQ(hm_err_of([&] { r.s.run_probe(r.g); }), std::string("Internal probe error - start/end probe session mismatch")); r.begin(); r.th->homed = "xy";
  KC_CHECK_EQ(hm_err_of([&] { r.s.run_probe(r.g); }), std::string("Must home before probe")); KC_CHECK_EQ(r.calls.size(), (size_t)0); KC_CHECK_EQ(hm_k(r).size(), (size_t)0);
}

KC_TEST(p4hom_probe_single_sample_row_event_result) {   // :315-330; F3 5.1 "probe at 100.000,100.000 is z=-5.000000"; z_position = position_min = -5, speed 5
  HmProbeRig r;
  r.epos(-5.0); r.begin(); int seen_calls = 0; std::vector<double> seen;   // copied inside the handler: a.object points at _probe's local epos, gone once run_probe returns
  r.f.printer->register_event_handler("probe:update_results", "<anon>", [&](const EventArgs& a) { ++seen_calls; seen = *static_cast<const std::vector<double>*>(a.object); });
  r.s.run_probe(r.g); KC_CHECK_EQ(r.calls.size(), (size_t)1); KC_CHECK_BITS_EQ(r.calls[0].first[2], -5.0); KC_CHECK_BITS_EQ(r.calls[0].second, 5.0); KC_CHECK_EQ(seen_calls, 1); KC_CHECK_EQ(seen.size(), (size_t)4); KC_CHECK_BITS_EQ(seen.size() == 4 ? seen[2] : 0.0, -5.0);
  KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"// probe at 100.000,100.000 is z=-5.000000"})); KC_CHECK_EQ(r.s.results().size(), (size_t)1); KC_CHECK_EQ(r.s.results()[0].size(), (size_t)3); KC_CHECK_BITS_EQ(r.s.results()[0][2], -5.0);
}

KC_TEST(p4hom_probe_report_sign_bit_nan_prints_nan) {   // :328-329: Python's "%.3f"/"%.6f" print every NaN as "nan", C prints a sign-bit NaN as "-nan" (glibc)
  HmProbeRig r; const double nn = std::copysign(std::numeric_limits<double>::quiet_NaN(), -1.0);
  r.script.push_back({nn, nn, nn, 0.}); r.begin(); r.s.run_probe(r.g); KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"// probe at nan,nan is z=nan"}));
}

KC_TEST(p4hom_probe_samples_median_and_retract_moves) {   // :341-359: between samples manual_move(probexy + [pos[2] + retract], lift_speed), none after the last; values exact in binary
  HmProbeRig r;
  for (double z : {-5.0, -4.75, -5.25}) { r.epos(z); } r.g = hm_cmd(r, "PROBE SAMPLES=3 SAMPLES_RESULT=median SAMPLES_TOLERANCE=0.5"); r.begin(); r.s.run_probe(r.g);
  KC_CHECK_EQ(r.th->manual_moves.size(), (size_t)2); KC_CHECK_EQ(r.th->manual_moves[0].first.size(), (size_t)3); KC_CHECK_BITS_EQ(*r.th->manual_moves[0].first[0], 100.0);
  KC_CHECK_BITS_EQ(*r.th->manual_moves[0].first[2], -3.0); KC_CHECK_BITS_EQ(*r.th->manual_moves[1].first[2], -2.75); KC_CHECK_BITS_EQ(r.th->manual_moves[0].second, 20.0); KC_CHECK_BITS_EQ(r.s.results()[0][2], -5.0);
}

KC_TEST(p4hom_probe_samples_exceed_tolerance_and_retry) {   // :344-353; the texts of F3 5.2
  HmProbeRig r;
  r.epos(-5.0); r.epos(-4.75); r.g = hm_cmd(r, "PROBE SAMPLES=2"); r.begin(); KC_CHECK_EQ(hm_err_of([&] { r.s.run_probe(r.g); }), std::string("Probe samples exceed samples_tolerance"));   // default tolerance 0.100, retries 0
  HmProbeRig r2; for (double z : {-5.0, -4.75, -5.0, -5.0}) { r2.epos(z); } r2.g = hm_cmd(r2, "PROBE SAMPLES=2 SAMPLES_TOLERANCE_RETRIES=1"); r2.begin(); r2.s.run_probe(r2.g);   // the first pair differs: one retry, then two equal samples
  KC_CHECK_EQ(r2.calls.size(), (size_t)4); CHECK(hm_k_contains(r2, "// Probe samples exceed tolerance. Retrying...")); KC_CHECK_BITS_EQ(r2.s.results()[0][2], -5.0);
}

KC_TEST(p4hom_probe_timeout_hint_appended) {   // :318-322: a failure whose text holds "Timeout during endstop homing" gets HINT_TIMEOUT (a newline first and last)
  HmProbeRig r;
  r.begin(); r.s.set_probing_hook([](const std::vector<double>&, double) -> std::vector<double> { throw ph::gc::CommandError("Timeout during endstop homing: z"); }); std::string t = hm_err_of([&] { r.s.run_probe(r.g); }); const std::string tail = "\nconsider reducing the Z axis minimum position so the probe\ncan travel further (the Z minimum position can be negative).\n";
  CHECK(t.rfind("Timeout during endstop homing: z\nIf the probe did not move far enough to trigger, then\n", 0) == 0); CHECK(t.size() >= tail.size() && t.compare(t.size() - tail.size(), tail.size(), tail) == 0);
  // the same two assertions with the kc type of the one Python command_error (D9: both types reach the shared body)
  r.s.set_probing_hook([](const std::vector<double>&, double) -> std::vector<double> { throw CommandError("Timeout during endstop homing: z"); }); t = hm_err_of([&] { r.s.run_probe(r.g); });
  CHECK(t.rfind("Timeout during endstop homing: z\nIf the probe did not move far enough to trigger, then\n", 0) == 0); CHECK(t.size() >= tail.size() && t.compare(t.size() - tail.size(), tail.size(), tail) == 0);
}

KC_TEST(p4hom_run_probe_seam_replaces_run_probe) {   // contract 4.14 S1, 5.4: results.append([x, y, z]) with z = model(x, y) from toolhead.get_position()[:2]; nothing else happens
  SurfaceSpec sp; sp.family = SurfaceSpec::Family::Plane; sp.a = 1.0; sp.b = 0.5; sp.c = 0.25; auto model = make_probe_model(sp); HmProbeRig r(model.get()); r.th->pos = {2., 4., 0., 0.}; r.g = hm_cmd(r, "PROBE SAMPLES=0");
  r.s.run_probe(r.g); KC_CHECK_EQ(r.s.results().size(), (size_t)1); KC_CHECK_BITS_EQ(r.s.results()[0][0], 2.0); KC_CHECK_BITS_EQ(r.s.results()[0][2], 3.0);   // no session, no getter error
  KC_CHECK_EQ(r.calls.size(), (size_t)0); KC_CHECK_EQ(r.th->manual_moves.size(), (size_t)0); KC_CHECK_EQ(hm_k(r).size(), (size_t)0);
}
