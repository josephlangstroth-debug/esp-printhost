// SPDX-License-Identifier: GPL-3.0-only
// Motion N.5 (contract 6.2; F2a 4.2, 4.3, 7.1; K/stepper.py:237-432): load_stepper (PrinterStepper), PrinterRail and lookup_multi_rail. Unit prefix motion_rail_.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/rail_impl.h"
#include <ph/kc/chelper.h>
#include <ph/kc/chips.h>
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// a second section for the rail of stepper_x (the primary rail reads stepper_x1 as an extra stepper)
const std::string kX1 = "[stepper_x1]\nstep_pin: PE8\ndir_pin: PE9\nrotation_distance: 40\nmicrosteps: 64\n";

// the class of the exception that fn throws and its text, "" when none: "ConfigError|...", "PinError|...", "StepperError|..." or "other|..."
std::string kind_and_what(const std::function<void()>& fn) {
  try { fn(); }
  catch (const ConfigError& e) { return std::string("ConfigError|") + e.what(); }
  catch (const PinError& e) { return std::string("PinError|") + e.what(); }
  catch (const StepperError& e) { return std::string("StepperError|") + e.what(); }
  catch (const std::exception& e) { return std::string("other|") + e.what(); }
  return std::string();
}

// the rail of stepper_x for the configuration text `cfg`, built the way CartKinematics does (stepper.py:424-432)
std::string rail_x_error(const std::string& cfg) {
  return kind_and_what([&] {
    MotionFixture f(cfg);
    Config c = f.root.getsection("stepper_x");
    lookup_multi_rail(c);
  });
}

// text edits of the section of stepper_x
std::string replaced(std::string text, const std::string& from, const std::string& to) {
  const size_t at = text.find(from);
  if (at != std::string::npos) text.replace(at, from.size(), to);
  return text;
}

McuEndstop& as_mcu_endstop(const std::shared_ptr<PinObject>& p) { return dynamic_cast<McuEndstop&>(*p); }

}  // namespace

KC_TEST(motion_rail_x_read_order_and_values) {   // F2a 4.3 listing T#3683-3727 (microsteps is the rail's first read here: no TMC reads it before)
  MotionFixture f(kMcu + kStepperX + kStepperY);
  Config c = f.root.getsection("stepper_x");
  std::shared_ptr<PrinterRail> rail = lookup_multi_rail(c);
  // step_pulse_duration (default None) and the first homing_positive_dir read are untracked; second_homing_speed 25.0 is the computed default homing_speed/2 (F2a 0.6)
  KC_CHECK_EQ(acc(f, "stepper_x"), (std::vector<std::string>{"step_pin='PE2'", "dir_pin='!PE3'", "rotation_distance=40.0", "microsteps=64", "full_steps_per_rotation=200",
      "gear_ratio=()", "enable_pin='!PE4'", "endstop_pin='^PA0'", "position_endstop=0.0", "position_min=0.0", "position_max=180.0", "homing_speed=50.0",
      "second_homing_speed=25.0", "homing_retract_speed=50.0", "homing_retract_dist=5.0", "homing_positive_dir=False"}));
  // the radian form (stepper.py:276-278): rotation_distance is 2 pi and gear_ratio is required
  {
    MotionFixture g(kMcu + "[stepper_a]\nstep_pin: PE2\ndir_pin: PE3\nmicrosteps: 64\ngear_ratio: 4:1\n");
    Config ac = g.root.getsection("stepper_a");
    std::shared_ptr<McuStepperImpl> st = load_stepper(*g.printer, ac, true);
    KC_CHECK_BITS_EQ(st->step_dist(), 2. * 3.141592653589793 / (200. * 64. * 4.));
  }
  {
    MotionFixture g(kMcu + "[stepper_a]\nstep_pin: PE2\ndir_pin: PE3\nmicrosteps: 64\n");
    Config ac = g.root.getsection("stepper_a");
    CHECK(kind_and_what([&] { load_stepper(*g.printer, ac, true); }).rfind("ConfigError|", 0) == 0);
  }
}

KC_TEST(motion_rail_rows_oids_and_queues) {   // F2a 4.3, 4.7: real loads for the first rail, hits for the second
  MotionFixture f(kMcu + kStepperX + kStepperY);
  Config xc = f.root.getsection("stepper_x"), yc = f.root.getsection("stepper_y");
  size_t n0 = f.rows().size();
  std::shared_ptr<PrinterRail> x = lookup_multi_rail(xc);
  KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"event_handler|klippy:connect|MCU_stepper._query_mcu_position", "load_object|stepper_enable|PrinterStepper",
      "event_handler|gcode:request_restart|PrinterStepperEnable._handle_request_restart", "gcode_cmd|M18|PrinterStepperEnable.cmd_M18",
      "gcode_cmd|M84|PrinterStepperEnable.cmd_M18", "gcode_cmd|SET_STEPPER_ENABLE|PrinterStepperEnable.cmd_SET_STEPPER_ENABLE",
      "load_object|force_move|PrinterStepper", "gcode_cmd|STEPPER_BUZZ|ForceMove.cmd_STEPPER_BUZZ", "load_object|motion_report|PrinterStepper",
      "event_handler|klippy:connect|PrinterMotionReport._connect", "event_handler|klippy:shutdown|PrinterMotionReport._shutdown",
      "event_handler|klippy:shutdown|MCU_trsync._shutdown", "load_object|query_endstops|PrinterRail.add_extra_stepper",
      "gcode_cmd|QUERY_ENDSTOPS|QueryEndstops.cmd_QUERY_ENDSTOPS", "gcode_cmd|M119|QueryEndstops.cmd_QUERY_ENDSTOPS"}));
  size_t n1 = f.rows().size();
  std::shared_ptr<PrinterRail> y = lookup_multi_rail(yc);
  KC_CHECK_EQ(evs(delta(f, n1)), (std::vector<std::string>{"event_handler|klippy:connect|MCU_stepper._query_mcu_position", "load_hit|stepper_enable|PrinterStepper",
      "load_hit|force_move|PrinterStepper", "load_hit|motion_report|PrinterStepper", "event_handler|klippy:shutdown|MCU_trsync._shutdown",
      "load_hit|query_endstops|PrinterRail.add_extra_stepper"}));
  // oids: x stepper 0, endstop 1, trsync 2, y 3, 4, 5; the trsync queues are 1 and 2 (the default queue is 0)
  KC_CHECK_EQ(x->get_steppers()[0]->oid(), 0); KC_CHECK_EQ(y->get_steppers()[0]->oid(), 3);
  KC_CHECK_EQ(f.mcu().create_oid(), 6);
  KC_CHECK_EQ(f.mcu().alloc_command_queue(), (uint32_t)3);
  KC_CHECK_EQ(acc(f, "stepper_y1"), std::vector<std::string>{});   // has_section records nothing (F2a 7 item 15)
}

KC_TEST(motion_rail_homing_info_and_range) {   // F2a 4.3 state dump
  MotionFixture f(kMcu + kStepperX + kStepperY);
  Config c = f.root.getsection("stepper_x");
  std::shared_ptr<PrinterRail> rail = lookup_multi_rail(c);
  KC_CHECK_EQ(rail->get_range().first, 0.0); KC_CHECK_EQ(rail->get_range().second, 180.0);
  const HomingInfo h = rail->get_homing_info();
  KC_CHECK_BITS_EQ(h.speed, 50.0); KC_CHECK_BITS_EQ(h.position_endstop, 0.0); KC_CHECK_BITS_EQ(h.retract_speed, 50.0); KC_CHECK_BITS_EQ(h.retract_dist, 5.0);
  CHECK(!h.positive_dir); KC_CHECK_BITS_EQ(h.second_homing_speed, 25.0);
  KC_CHECK_EQ(rail->get_name(), std::string("stepper_x"));
  auto endstops = rail->get_endstops();
  KC_CHECK_EQ(endstops.size(), (size_t)1); KC_CHECK_EQ(endstops[0].second, std::string("x"));
  std::vector<McuStepper*> on_endstop = as_mcu_endstop(endstops[0].first).get_steppers();
  KC_CHECK_EQ(on_endstop.size(), (size_t)1); CHECK(on_endstop[0] == static_cast<McuStepper*>(rail->get_steppers()[0].get()));
}

KC_TEST(motion_rail_error_texts) {   // F2a 7.1: one fixture per case; the first four are config errors, the last a pin error
  KC_CHECK_EQ(rail_x_error(kMcu + kStepperX + "full_steps_per_rotation: 202\n"), std::string("ConfigError|full_steps_per_rotation invalid in section 'stepper_x'"));
  KC_CHECK_EQ(rail_x_error(kMcu + replaced(kStepperX, "position_endstop: 0\n", "position_endstop: 200\n")),
              std::string("ConfigError|position_endstop in section 'stepper_x' must be between position_min and position_max"));
  KC_CHECK_EQ(rail_x_error(kMcu + replaced(kStepperX, "position_endstop: 0\n", "position_endstop: 90\n")),
              std::string("ConfigError|Unable to infer homing_positive_dir in section 'stepper_x'"));
  KC_CHECK_EQ(rail_x_error(kMcu + kStepperX + "homing_positive_dir: True\n"), std::string("ConfigError|Invalid homing_positive_dir / position_endstop in 'stepper_x'"));
  KC_CHECK_EQ(kind_and_what([&] {
    MotionFixture f(kMcu + kStepperX + replaced(kStepperY, "step_pin: PE5", "step_pin: PE2"));
    Config xc = f.root.getsection("stepper_x"), yc = f.root.getsection("stepper_y");
    std::shared_ptr<PrinterRail> x = lookup_multi_rail(xc);
    lookup_multi_rail(yc);
  }), std::string("PinError|pin PE2 used multiple times in config"));
}

KC_TEST(motion_rail_extra_stepper_shares_primary_endstop) {   // K/stepper.py:379-382, 409
  MotionFixture f(kMcu + kStepperX + kX1);
  Config c = f.root.getsection("stepper_x");
  std::shared_ptr<PrinterRail> rail = lookup_multi_rail(c);
  auto steppers = rail->get_steppers();
  KC_CHECK_EQ(steppers.size(), (size_t)2); KC_CHECK_EQ(rail->get_endstops().size(), (size_t)1);
  std::vector<McuStepper*> on_endstop = as_mcu_endstop(rail->get_endstops()[0].first).get_steppers();
  KC_CHECK_EQ(on_endstop.size(), (size_t)2);
  CHECK(on_endstop[0] == static_cast<McuStepper*>(steppers[0].get())); CHECK(on_endstop[1] == static_cast<McuStepper*>(steppers[1].get()));
  KC_CHECK_EQ(steppers[0]->oid(), 0); KC_CHECK_EQ(steppers[1]->oid(), 3);   // x 0..2 (stepper, endstop, trsync), x1 stepper 3
  KC_CHECK_EQ(f.mcu().create_oid(), 4);
  bool read_endstop_pin = false;
  for (const std::string& item : acc(f, "stepper_x1"))
    if (item.rfind("endstop_pin=", 0) == 0) read_endstop_pin = true;
  CHECK(!read_endstop_pin);   // the default None is not recorded
}

KC_TEST(motion_rail_extra_stepper_same_pin_reuses_endstop) {   // K/stepper.py:401-408
  {
    MotionFixture f(kMcu + kStepperX + kX1 + "endstop_pin: ^PA0\n");
    Config c = f.root.getsection("stepper_x");
    std::shared_ptr<PrinterRail> rail = lookup_multi_rail(c);
    KC_CHECK_EQ(rail->get_endstops().size(), (size_t)1);
    KC_CHECK_EQ(as_mcu_endstop(rail->get_endstops()[0].first).get_steppers().size(), (size_t)2);
    KC_CHECK_EQ(f.mcu().create_oid(), 4);   // no second endstop: x 0..2, x1 3
  }
  {
    // the same pin without the pull-up: the typo in the text is Klipper's
    KC_CHECK_EQ(kind_and_what([&] {
      MotionFixture f(kMcu + kStepperX + kX1 + "endstop_pin: PA0\n");
      Config c = f.root.getsection("stepper_x");
      lookup_multi_rail(c);
    }), std::string("StepperError|Pinter rail stepper_x shared endstop pin mcu:PA0 must specify the same pullup/invert settings"));
  }
}

KC_TEST(motion_rail_set_trapq_and_generate_steps) {   // K/stepper.py:410-418: the calls reach every stepper
  chelper::Trapq tq;
  MotionFixture f(kMcu + kStepperX + kX1);
  Config c = f.root.getsection("stepper_x");
  std::shared_ptr<PrinterRail> rail = lookup_multi_rail(c);
  rail->setup_itersolve_cartesian('x');
  rail->set_trapq(&tq);
  KC_CHECK_EQ(what_of([&] { rail->generate_steps(0.1); }), std::string());
  auto steppers = rail->get_steppers();
  KC_CHECK_EQ(steppers.size(), (size_t)2);
  for (const auto& s : steppers) CHECK(s->get_trapq() == &tq);
}
