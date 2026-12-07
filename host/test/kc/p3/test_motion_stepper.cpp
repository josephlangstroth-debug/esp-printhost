// SPDX-License-Identifier: GPL-3.0-only
// Motion N.2 (contract 4.17, Changes 33; F2a 4.1, 0.9, 5.4; K/stepper.py:20-234): McuStepperImpl, the stepper of the motion track. Unit prefix motion_stepper_.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/stepper_impl.h"
#include <ph/kc/chelper.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_motion.h>
#include <memory>
#include <string>
#include <utility>

extern "C" {
#include "itersolve.h"
}

using namespace ph::kc;

KC_TEST(motion_stepper_construction_rows) {   // F2a 4.1 items 2, 5, 7: the oid is taken at construction, one connect handler is registered
  MotionFixture f(kMcu); KcPinParams& sp = f.printer->pins().lookup_pin("PE2", true); KcPinParams& dp = f.printer->pins().lookup_pin("!PE3", true);
  size_t n0 = f.rows().size(); McuStepperImpl s(*f.printer, "stepper_x", sp, dp, 40.0, 12800.0, std::nullopt);
  auto d = evs(delta(f, n0)); KC_CHECK_EQ(d.size(), (size_t)1); KC_CHECK_EQ(d[0], std::string("event_handler|klippy:connect|MCU_stepper._query_mcu_position"));
  CHECK(&s.get_mcu() == &f.mcu()); KC_CHECK_EQ(s.oid(), 0); KC_CHECK_EQ(f.mcu().create_oid(), 1);
}

KC_TEST(motion_stepper_names_and_step_dist) {   // F2a 4.1 item 1; K/stepper.py:57-60
  MotionFixture f(kMcu);
  KcPinParams& xs = f.printer->pins().lookup_pin("PE2", true); KcPinParams& xd = f.printer->pins().lookup_pin("!PE3", true);
  KcPinParams& zs = f.printer->pins().lookup_pin("PD4", true); KcPinParams& zd = f.printer->pins().lookup_pin("!PD5", true);
  KcPinParams& es = f.printer->pins().lookup_pin("PD7", true); KcPinParams& ed = f.printer->pins().lookup_pin("!PD8", true);
  McuStepperImpl x(*f.printer, "stepper_x", xs, xd, 40.0, 12800.0, std::nullopt);
  McuStepperImpl z(*f.printer, "stepper_z", zs, zd, 4.0, 12800.0, std::nullopt);
  McuStepperImpl e(*f.printer, "extruder", es, ed, 5.57, 12800.0, std::nullopt);
  KC_CHECK_EQ(x.get_name(), std::string("stepper_x")); KC_CHECK_EQ(x.get_name(true), std::string("x"));
  KC_CHECK_EQ(z.get_name(), std::string("stepper_z")); KC_CHECK_EQ(z.get_name(true), std::string("z"));
  KC_CHECK_EQ(e.get_name(), std::string("extruder")); KC_CHECK_EQ(e.get_name(true), std::string("extruder"));
  KC_CHECK_BITS_EQ(x.step_dist(), 0.003125); KC_CHECK_BITS_EQ(z.step_dist(), 0.0003125); KC_CHECK_BITS_EQ(e.step_dist(), 0.00043515625);
  KC_CHECK_EQ(x.oid(), 0); KC_CHECK_EQ(z.oid(), 1); KC_CHECK_EQ(e.oid(), 2);
}

KC_TEST(motion_stepper_build_config_text) {   // F2a 0.9, 4.1 (_build_config), 5.4; the [m01] stream (F5 C10); K/stepper.py:74-105
  const std::string kPlain = "config_stepper oid=0 step_pin=PE2 dir_pin=PE3 invert_step=0 step_pulse_ticks=336";
  const std::string kBoth = "config_stepper oid=0 step_pin=PE2 dir_pin=PE3 invert_step=-1 step_pulse_ticks=0";
  {   // (a) no TMC: the default pulse of 2 us, 336 ticks at 168 MHz
    MotionFixture f(kMcu); KcPinParams& sp = f.printer->pins().lookup_pin("PE2", true); KcPinParams& dp = f.printer->pins().lookup_pin("!PE3", true);
    McuStepperImpl s(*f.printer, "stepper_x", sp, dp, 40.0, 12800.0, std::nullopt);
    f.identify(); f.connect();
    CHECK(sent_index(f.mcu(), kPlain) >= 0); CHECK(sent_index(f.mcu(), kBoth) < 0);
    KC_CHECK_BITS_EQ(s.get_pulse_duration().first, 0.000002); CHECK(!s.get_pulse_duration().second);
  }
  {   // (b) the TMC default, applied before connect: both edges, pulse 0 (state at ready)
    MotionFixture f(kMcu); KcPinParams& sp = f.printer->pins().lookup_pin("PE2", true); KcPinParams& dp = f.printer->pins().lookup_pin("!PE3", true);
    McuStepperImpl s(*f.printer, "stepper_x", sp, dp, 40.0, 12800.0, std::nullopt);
    s.setup_default_pulse_duration(0.0000001, true);
    f.identify(); f.connect();
    CHECK(sent_index(f.mcu(), kBoth) >= 0); CHECK(sent_index(f.mcu(), kPlain) < 0);
    std::pair<double, bool> p = s.get_pulse_duration(); KC_CHECK_BITS_EQ(p.first, 0.0); CHECK(p.second);
  }
  {   // (c) a pulse duration given at construction wins over the default (contract 5.8 c01)
    MotionFixture f(kMcu); KcPinParams& sp = f.printer->pins().lookup_pin("PE2", true); KcPinParams& dp = f.printer->pins().lookup_pin("!PE3", true);
    McuStepperImpl s(*f.printer, "stepper_x", sp, dp, 40.0, 12800.0, 0.000002);
    s.setup_default_pulse_duration(0.0000001, true);
    f.identify(); f.connect();
    CHECK(sent_index(f.mcu(), kPlain) >= 0); CHECK(sent_index(f.mcu(), kBoth) < 0);
    CHECK(!s.get_pulse_duration().second);
  }
}

KC_TEST(motion_stepper_dir_pin_other_chip_error) {   // K/stepper.py:28-37: the oid and the callback are taken before the check
  MotionFixture f(kMcu + "[mcu rpi]\nserial: /tmp/klipper_host_mcu\n");
  KcPinParams& sp = f.printer->pins().lookup_pin("PE2", true); KcPinParams& dp = f.printer->pins().lookup_pin("rpi:gpio4", true);
  KC_CHECK_EQ(what_of([&] { McuStepperImpl s(*f.printer, "stepper_x", sp, dp, 40.0, 12800.0, std::nullopt); }), std::string("Stepper dir pin must be on same mcu as step pin"));
  KC_CHECK_EQ(f.mcu().create_oid(), 1);
}

KC_TEST(motion_stepper_kinematics_and_trapq) {   // F2a 4.1 (setup_itersolve, set_trapq); K/stepper.py:144-176, 206-229; contract Changes 33
  MotionFixture f(kMcu); KcPinParams& sp = f.printer->pins().lookup_pin("PE2", true); KcPinParams& dp = f.printer->pins().lookup_pin("!PE3", true);
  chelper::Trapq tq;
  McuStepperImpl s(*f.printer, "stepper_x", sp, dp, 40.0, 12800.0, std::nullopt);
  s.setup_itersolve_cartesian('x');
  KC_CHECK_EQ(s.get_mcu_position(), 0);
  chelper::StepperKinematics* cart = s.get_stepper_kinematics(); CHECK(cart != nullptr);
  CHECK(s.get_trapq() == nullptr);
  CHECK(s.set_trapq(&tq) == nullptr); CHECK(s.get_trapq() == &tq); CHECK(s.set_trapq(nullptr) == &tq); CHECK(s.get_trapq() == nullptr); CHECK(s.set_trapq(&tq) == nullptr);
  CHECK(cart->raw()->tq == tq.raw());
  KC_CHECK_EQ(what_of([&] { s.generate_steps(0.1); }), std::string());
  // a replacement by an input shaper: the replaced one is returned and stays alive, the trapq is applied again, the position is kept
  auto shaper = std::make_unique<chelper::StepperKinematics>(chelper::StepperKinematics::input_shaper());
  chelper::StepperKinematics* is = shaper.get();
  CHECK(s.set_stepper_kinematics(std::move(shaper)) == cart);
  CHECK(s.get_stepper_kinematics() == is); CHECK(s.get_stepper_kinematics() != cart);
  CHECK(is->raw()->tq == tq.raw()); KC_CHECK_EQ(s.get_mcu_position(), 0);
  // the pointer overload puts the original back
  CHECK(s.set_stepper_kinematics(cart) == is);
  CHECK(s.get_stepper_kinematics() == cart); KC_CHECK_EQ(s.get_mcu_position(), 0);
  chelper::StepperKinematics* stranger = nullptr;
  KC_CHECK_EQ(what_of([&] { s.set_stepper_kinematics(stranger); }), std::string("set_stepper_kinematics: the kinematics is not owned by this stepper"));
  CHECK(s.get_stepper_kinematics() == cart);
  // the offset survives a replacement: the old kinematics is read first, then the new one gets set_mcu_position
  s.set_mcu_position(100);
  KC_CHECK_EQ(s.get_mcu_position(), 100); KC_CHECK_EQ(s.get_mcu_position(0.3125), 200);
  s.setup_itersolve_cartesian('x');
  KC_CHECK_EQ(s.get_mcu_position(), 100);
  // an active callback on a trapq that holds no move: check_active returns 0, nothing runs and the callback stays
  int called = 0; s.add_active_callback([&](double) { called++; });
  KC_CHECK_EQ(what_of([&] { s.generate_steps(0.1); }), std::string());
  KC_CHECK_EQ(called, 0); KC_CHECK_EQ(s.active_callback_count(), (size_t)1);
}

KC_TEST(motion_stepper_shells) {   // contract Changes 33: three shells; the rest of the position arithmetic is real
  MotionFixture f(kMcu); KcPinParams& sp = f.printer->pins().lookup_pin("PE2", true); KcPinParams& dp = f.printer->pins().lookup_pin("!PE3", true);
  McuStepperImpl s(*f.printer, "stepper_x", sp, dp, 40.0, 12800.0, std::nullopt);
  KC_CHECK_EQ(what_of([&] { s.set_position({0., 0., 0.}); }), std::string("MCU_stepper.set_position: plan 3"));
  KC_CHECK_EQ(what_of([&] { s.get_past_mcu_position(0.); }), std::string("MCU_stepper.get_past_mcu_position: plan 3"));
  KC_CHECK_EQ(what_of([&] { s.mcu_to_commanded_position(0); }), std::string("MCU_stepper.mcu_to_commanded_position: plan 3"));
  s.setup_itersolve_cartesian('x');
  KC_CHECK_EQ(what_of([&] { s.get_mcu_position(); s.get_commanded_position(); }), std::string());
  KC_CHECK_EQ(what_of([&] { f.identify(); f.connect(); }), std::string());   // the _query_mcu_position handler returns at once in file mode (K/stepper.py:189)
}
