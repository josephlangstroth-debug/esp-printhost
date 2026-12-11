// SPDX-License-Identifier: GPL-3.0-only
// hom H.8 (F3 5.1, 0.11, 10; contract 4.9, 7.1): the commands PROBE_ACCURACY and Z_OFFSET_APPLY_PROBE of ProbeCommandHelper (K/extras/probe.py:113-173) on the
// HmProbeRig, the probing move replaced by the session's probing hook (no integration), and PROBE_CALIBRATE, which stays a plan 4 shell. Unit prefixes
// p4hom_cmd_probe_accuracy_, p4hom_cmd_z_offset_apply_probe, p4hom_cmd_probe_calibrate_.
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/probe_impl.h"
#include <ph/kc/configfile.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/status.h>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4hom_cmd_probe_accuracy_header_results_and_retracts) {   // :113-157; F3 5.1 texts, three samples of -5.0; F3 10: one retract after EVERY sample incl. the last, [None, None, pos[2] + 2.0] at lift_speed; every lift is -3.0 because the HmProbeRig hook sets the toolhead position to the trigger epos (homing_move's set_position), as in Klipper
  HmProbeRig r; r.th->pos = {100., 100., -5., 0.};
  for (int i = 0; i < 3; i++) { r.epos(-5.0); } hm_run(r, "PROBE_ACCURACY SAMPLES=3"); std::vector<std::string> k = hm_k(r);
  KC_CHECK_EQ(k.front(), std::string("// PROBE_ACCURACY at X:100.000 Y:100.000 Z:-5.000 (samples=3 retract=2.000 speed=5.0 lift_speed=20.0)"));
  KC_CHECK_EQ(k.back(), std::string("// probe accuracy results: maximum -5.000000, minimum -5.000000, range 0.000000, average -5.000000, median -5.000000, standard deviation 0.000000"));
  KC_CHECK_EQ(r.calls.size(), (size_t)3); KC_CHECK_BITS_EQ(r.p->get_status(0.0).find("last_z_result")->as_real(), 0.0);   // PROBE_ACCURACY leaves last_z_result alone
  KC_CHECK_EQ(r.th->manual_moves.size(), (size_t)3); for (const auto& m : r.th->manual_moves) { CHECK(!m.first[0].has_value() && !m.first[1].has_value()); KC_CHECK_BITS_EQ(*m.first[2], -3.0); KC_CHECK_BITS_EQ(m.second, 20.0); }
}

KC_TEST(p4hom_cmd_probe_accuracy_statistics) {   // :140-157: z -5.25, -5.0, -4.75: sigma = (sum of pow(z - avg, 2.) / n) ** 0.5 = 0.2041241452...
  HmProbeRig r; r.th->pos = {100., 100., -5., 0.};
  for (double z : {-5.25, -5.0, -4.75}) { r.epos(z); } hm_run(r, "PROBE_ACCURACY SAMPLES=3");
  KC_CHECK_EQ(std::string(hm_k(r).back()), std::string("// probe accuracy results: maximum -4.750000, minimum -5.250000, range 0.500000, average -5.000000, median -5.000000, standard deviation 0.204124"));   // wrapped: back() of a temporary
}

KC_TEST(p4hom_cmd_probe_accuracy_sign_bit_nan_prints_nan) {   // :113-121, 154-157: a typed -nan passes above=0. (NaN compares false) and reaches the header; a NaN z reaches every result; Python prints "nan" for every NaN, C "-nan" for a sign-bit one
  HmProbeRig r; const double nn = std::copysign(std::numeric_limits<double>::quiet_NaN(), -1.0); r.th->pos = {nn, nn, nn, 0.};
  r.script.push_back({100., 100., nn, 0.}); hm_run(r, "PROBE_ACCURACY SAMPLES=1 SAMPLE_RETRACT_DIST=-nan PROBE_SPEED=-nan LIFT_SPEED=-nan"); const std::vector<std::string> k = hm_k(r);
  KC_CHECK_EQ(k.front(), std::string("// PROBE_ACCURACY at X:nan Y:nan Z:nan (samples=1 retract=nan speed=nan lift_speed=nan)"));
  KC_CHECK_EQ(k.back(), std::string("// probe accuracy results: maximum nan, minimum nan, range nan, average nan, median nan, standard deviation nan"));
}

KC_TEST(p4hom_cmd_probe_accuracy_samples_error) {   // F3 0.11 PR/f3e1: raised before any row and before any probe
  HmProbeRig r; r.th->pos = {100., 100., -5., 0.};
  KC_CHECK_EQ(hm_err(r, "PROBE_ACCURACY SAMPLES=0"), std::string("Error on 'PROBE_ACCURACY SAMPLES=0': SAMPLES must have minimum of 1")); KC_CHECK_EQ(hm_k(r).size(), (size_t)0); KC_CHECK_EQ(r.calls.size(), (size_t)0);
}

KC_TEST(p4hom_cmd_z_offset_apply_probe) {   // :159-173; F3 5.1 (PR/f3e5): offset 0 prints "Nothing to do"; else one K row with embedded newlines and configfile.set("probe", "z_offset", "1.300")
  HmProbeRig r; r.th->pos = {100., 100., -5., 0.};
  std::shared_ptr<HmGCodeMove> gm = std::make_shared<HmGCodeMove>(); r.f.printer->registry().set("gcode_move", gm);
  std::shared_ptr<ConfigFileObject> cf = r.f.printer->lookup_as<ConfigFileObject>("configfile");
  gm->origin_z = 0.0; hm_run(r, "Z_OFFSET_APPLY_PROBE"); KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"// Nothing to do: Z Offset is 0"})); CHECK(!cf->save_config_pending());
  gm->origin_z = 0.2; hm_run(r, "Z_OFFSET_APPLY_PROBE"); CHECK(cf->save_config_pending());   // z_offset 1.5 - 0.2 = 1.3
  KC_CHECK_EQ(std::string(hm_k(r).back()), std::string("// probe: z_offset: 1.300\n// The SAVE_CONFIG command will update the printer config file\n// with the above and restart the printer."));   // wrapped: back() of a temporary
}

KC_TEST(p4hom_cmd_z_offset_apply_probe_sign_bit_nan_prints_nan) {   // :166-173: SET_GCODE_OFFSET Z=-nan leaves a sign-bit NaN in homing_origin.z; offset == 0 is false, z_offset - offset is a NaN, and "%.3f" gives "nan" in the text and the pending value
  HmProbeRig r; std::shared_ptr<HmGCodeMove> gm = std::make_shared<HmGCodeMove>(); r.f.printer->registry().set("gcode_move", gm);
  std::shared_ptr<ConfigFileObject> cf = r.f.printer->lookup_as<ConfigFileObject>("configfile");
  gm->origin_z = std::copysign(std::numeric_limits<double>::quiet_NaN(), -1.0); hm_run(r, "Z_OFFSET_APPLY_PROBE");
  KC_CHECK_EQ(hm_k(r), (std::vector<std::string>{"// probe: z_offset: nan\n// The SAVE_CONFIG command will update the printer config file\n// with the above and restart the printer."}));
  const StatusVal st = cf->get_status(0.0); const StatusVal* items = st.find("save_config_pending_items"); const StatusVal* sec = items ? items->find("probe") : nullptr;
  const StatusVal* v = sec ? sec->find("z_offset") : nullptr; CHECK(v != nullptr); KC_CHECK_EQ(std::string(v ? v->as_str() : std::string()), std::string("nan"));
}

KC_TEST(p4hom_cmd_probe_calibrate_stays_a_plan_4_shell) {   // contract 7.1: needs the interactive ManualProbeHelper
  HmProbeRig r; r.th->pos = {100., 100., -5., 0.};
  KC_CHECK_EQ(hm_err(r, "PROBE_CALIBRATE"), std::string(lbl::ProbeCommandHelperCmdPROBECALIBRATE) + ": plan 4");
}
