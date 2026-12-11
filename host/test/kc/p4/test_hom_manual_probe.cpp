// SPDX-License-Identifier: GPL-3.0-only
// hom H.9 (contract 4.17 last item, 7.1, Q2; F3 0.13): verify_no_manual_probe (K/extras/manual_probe.py:117-124) and the four manual_probe commands renumbered
// from plan 3 to plan 4. Unit prefixes p4hom_verify_no_manual_probe_, p4hom_manual_probe_.
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/manual_probe_impl.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/step.h"
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4hom_verify_no_manual_probe_rows) {   // F3 0.13: register ACCEPT, then unregister ACCEPT, both rows owner <anon>; the command table is unchanged afterwards
  HmRig r(kHmBare); size_t n0 = hm_rows(r).size(); verify_no_manual_probe(*r.f.printer); std::vector<std::string> d = hm_rows_since(r, n0); KC_CHECK_EQ(d.size(), (size_t)2);
  for (int i = 0; i < 2; i++) CHECK(d[i].find("gcode_cmd") != std::string::npos && d[i].find("ACCEPT") != std::string::npos && d[i].find("<anon>") != std::string::npos);
  CHECK(d[0].find("unregister") == std::string::npos && d[1].find("unregister") != std::string::npos); CHECK(r.f.printer->gcode().registry().find("ACCEPT") == nullptr);
}

KC_TEST(p4hom_verify_no_manual_probe_already_active) {   // :118-122: a second ACCEPT gives "Already in a manual Z probe. Use ABORT to abort it."
  HmRig r(kHmBare);
  r.f.printer->gcode().register_command("ACCEPT", lbl::Anon, [](ph::gc::GCodeCommand&) { return ph::gc::Step::done(); });
  KC_CHECK_EQ(hm_err_of([&] { verify_no_manual_probe(*r.f.printer); }), std::string("Already in a manual Z probe. Use ABORT to abort it."));
}

KC_TEST(p4hom_manual_probe_commands_are_plan_4_shells) {   // contract 7.1: the four sites are renumbered from 3 to 4
  HmRig r(kHmBare); r.load<ManualProbe>("manual_probe"); r.f.printer->gcode().registry().set_ready(true);
  for (const char* c : {"MANUAL_PROBE", "Z_ENDSTOP_CALIBRATE", "Z_OFFSET_APPLY_ENDSTOP"}) CHECK(hm_err(r, c).find(": plan 4") != std::string::npos);   // the delta variant has the same edit, no bare config reaches it
}
