// SPDX-License-Identifier: GPL-3.0-only
// mve ME.1 (contract 4.1, 4.2, 4.11, 7.2; K/kinematics/extruder.py:45-48, 190-195): the status of ExtruderStepper and of PrinterExtruder, the record of the
// object `extruder` that G5 compares (REF/m05 S#0: temperature, target, power, can_extrude, pressure_advance, smooth_time, motion_queue).
#include "../kctest.h"
#include "mve_testenv.h"
#include "../../../src/kc/motion/extruder_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include <ph/kc/status.h>
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mve_status_stepper_dict) {   // K/kinematics/extruder.py:45-48
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return;
  StatusVal s = ex->extruder_stepper()->get_status(0.0); KC_CHECK_EQ(s.entries().size(), (size_t)3);
  KC_CHECK_EQ(s.entries()[0].first, std::string("pressure_advance")); KC_CHECK_EQ(s.entries()[1].first, std::string("smooth_time")); KC_CHECK_EQ(s.entries()[2].first, std::string("motion_queue"));
  CHECK(s.entries()[0].second.kind() == StatusVal::Kind::Float); KC_CHECK_BITS_EQ(s.entries()[0].second.as_real(), 0.03); KC_CHECK_BITS_EQ(s.entries()[1].second.as_real(), 0.02); CHECK(s.entries()[2].second.kind() == StatusVal::Kind::None); }
KC_TEST(p4mve_status_extruder_key_order_and_kinds) {   // :190-195; REF/m05 S#0 (F2 16): a real 0.0 and a bool, never an int
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return; StatusVal s = ex->get_status(0.0);
  const std::vector<std::string> want = {"temperature", "target", "power", "can_extrude", "pressure_advance", "smooth_time", "motion_queue"}; KC_CHECK_EQ(s.entries().size(), want.size());
  for (size_t i = 0; i < want.size() && i < s.entries().size(); i++) KC_CHECK_EQ(s.entries()[i].first, want[i]);
  for (const char* k : {"temperature", "target", "power", "pressure_advance", "smooth_time"}) CHECK(s.find(k) && s.find(k)->kind() == StatusVal::Kind::Float);
  CHECK(s.find("can_extrude") && s.find("can_extrude")->kind() == StatusVal::Kind::Bool && s.find("can_extrude")->as_bool());
  me_heater(*ex).can_extrude_v = false; StatusVal t = ex->get_status(1.0); CHECK(t.find("can_extrude") && !t.find("can_extrude")->as_bool()); }
KC_TEST(p4mve_status_extruder_without_stepper) {   // :193-194: the stepper keys are added only when extruder_stepper is not None
  MeFixture f(kMeBody + kMeNoStepper, true); auto ex = f.ex(); CHECK(ex != nullptr && ex->extruder_stepper() == nullptr); if (!ex) return; StatusVal s = ex->get_status(0.0);
  KC_CHECK_EQ(s.entries().size(), (size_t)4); KC_CHECK_EQ(s.entries()[3].first, std::string("can_extrude")); }
