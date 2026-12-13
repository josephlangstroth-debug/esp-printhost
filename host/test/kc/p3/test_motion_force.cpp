// SPDX-License-Identifier: GPL-3.0-only
// Motion N.3 (contract 4.17; F2a 4.5; K/extras/force_move.py:32-57): ForceMoveImpl, the force_move module. Unit prefix motion_force_.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/force_move_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

std::shared_ptr<ForceMoveImpl> load_force(MotionFixture& f) {
  ModulePtr m = f.printer->load_object(f.root, "force_move", Printer::OnMissing::Raise, lbl::PrinterReadConfig);
  return std::dynamic_pointer_cast<ForceMoveImpl>(m);
}

}  // namespace

KC_TEST(motion_force_constructor_rows_enabled) {   // F2a 4.5
  MotionFixture f(kMcu + "[force_move]\nenable_force_move: True\n"); size_t n0 = f.rows().size();
  std::shared_ptr<ForceMoveImpl> fm = load_force(f); CHECK(fm != nullptr);
  KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"load_object|force_move|Printer._read_config", "gcode_cmd|STEPPER_BUZZ|ForceMove.cmd_STEPPER_BUZZ",
      "gcode_cmd|FORCE_MOVE|ForceMove.cmd_FORCE_MOVE", "gcode_cmd|SET_KINEMATIC_POSITION|ForceMove.cmd_SET_KINEMATIC_POSITION"}));
  KC_CHECK_EQ(acc(f, "force_move"), (std::vector<std::string>{"enable_force_move=True"}));
  // the help rule: every command passes its cmd_<name>_help
  f.printer->gcode().registry().set_ready(true);
  const auto& reg = f.printer->gcode().registry();
  CHECK(reg.find("STEPPER_BUZZ") != nullptr && reg.find("FORCE_MOVE") != nullptr && reg.find("SET_KINEMATIC_POSITION") != nullptr);
  KC_CHECK_EQ(reg.find("STEPPER_BUZZ")->help.value_or("<none>"), std::string("Oscillate a given stepper to help id it"));
  KC_CHECK_EQ(reg.find("FORCE_MOVE")->help.value_or("<none>"), std::string("Manually move a stepper; invalidates kinematics"));
  KC_CHECK_EQ(reg.find("SET_KINEMATIC_POSITION")->help.value_or("<none>"), std::string("Force a low-level kinematic position"));
  CHECK(!fm->has_get_status()); KC_CHECK_EQ(std::string(fm->class_label()), std::string("ForceMove"));   // F2a 4.5: no get_status
}

KC_TEST(motion_force_constructor_rows_default) {   // no [force_move] section: the default False is recorded (only None is not) and only STEPPER_BUZZ registers
  MotionFixture f(kMcu); size_t n0 = f.rows().size();
  std::shared_ptr<ForceMoveImpl> fm = load_force(f); CHECK(fm != nullptr);
  KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"load_object|force_move|Printer._read_config", "gcode_cmd|STEPPER_BUZZ|ForceMove.cmd_STEPPER_BUZZ"}));
  KC_CHECK_EQ(acc(f, "force_move"), (std::vector<std::string>{"enable_force_move=False"}));
  f.printer->gcode().registry().set_ready(true);
  const auto& reg = f.printer->gcode().registry();
  CHECK(reg.find("STEPPER_BUZZ") != nullptr); CHECK(reg.find("FORCE_MOVE") == nullptr); CHECK(reg.find("SET_KINEMATIC_POSITION") == nullptr);
}

KC_TEST(motion_force_lookup_stepper) {   // K/extras/force_move.py:53-58: the text has no quotes
  MotionFixture f(kMcu + kStepperX); std::shared_ptr<ForceMoveImpl> fm = load_force(f);
  KcPinParams& sp = f.printer->pins().lookup_pin("PE2", true); KcPinParams& dp = f.printer->pins().lookup_pin("!PE3", true);
  McuStepperImpl x(*f.printer, "stepper_x", sp, dp, 40.0, 12800.0, std::nullopt);
  Config xc = f.root.getsection("stepper_x"); fm->register_stepper(xc, x);
  CHECK(&fm->lookup_stepper("stepper_x") == static_cast<McuStepper*>(&x));
  KC_CHECK_EQ(what_of([&] { fm->lookup_stepper("nope"); }), std::string("Unknown stepper nope"));
  bool is_config_error = false;
  try { fm->lookup_stepper("nope"); } catch (const ConfigError&) { is_config_error = true; } catch (const std::exception&) {}
  CHECK(is_config_error);
}
