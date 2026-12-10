// SPDX-License-Identifier: GPL-3.0-only
// Mod MD.2 (contract 4.11, 4.17, Changes 41; K/extras/stepper_enable.py:11-23, 45-71; F2 0.7, 8): EnableTracking::motor_enable and motor_disable, the
// shared-pin count of StepperEnablePin, and the active callback that the first move fires. Unit prefix p4mod_enable_.
#include "../kctest.h"
#include "mod_testenv.h"
#include "../../../src/kc/motion/stepper_enable_impl.h"
#include "../../../src/kc/motion/stepper_impl.h"
#include <ph/kc/chelper.h>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mod_enable_motor_enable_order) {   // :54-59: every callback (t, True) in registration order, then set_enable, then the flag; a second call does nothing
  MdFixture f(kMdMcu + kMdStepperX + kMdStepperY); auto x = md_stepper(f, "stepper_x", "PE2", "!PE3", 40.0); auto pin = std::make_shared<MdPin>(); EnableTrackingImpl line(*x, pin);
  std::vector<std::string> log; line.register_state_callback([&](double, bool e) { log.push_back(e ? "a on" : "a off"); }); line.register_state_callback([&](double, bool e) { log.push_back(e ? "b on" : "b off"); });
  line.motor_enable(0.27); KC_CHECK_EQ(log, (std::vector<std::string>{"a on", "b on"})); KC_CHECK_EQ(pin->writes.size(), (size_t)1); KC_CHECK_BITS_EQ(pin->writes[0].first, 0.27); KC_CHECK_EQ(pin->writes[0].second, 1); CHECK(line.is_motor_enabled());
  line.motor_enable(0.5); KC_CHECK_EQ(log.size(), (size_t)2); KC_CHECK_EQ(pin->writes.size(), (size_t)1);
}

KC_TEST(p4mod_enable_motor_disable_rearm) {   // :60-67: only when enabled; callbacks (t, False), set_disable, flag, the active callback is armed again (F2 0.7)
  MdFixture f(kMdMcu + kMdStepperX + kMdStepperY); auto x = md_stepper(f, "stepper_x", "PE2", "!PE3", 40.0); auto pin = std::make_shared<MdPin>(); EnableTrackingImpl line(*x, pin);
  line.motor_disable(0.1); KC_CHECK_EQ(pin->writes.size(), (size_t)0); KC_CHECK_EQ(x->active_callback_count(), (size_t)1);   // not enabled: nothing; the constructor armed one
  line.motor_enable(0.27); line.motor_disable(0.8); KC_CHECK_EQ(pin->writes.size(), (size_t)2); KC_CHECK_EQ(pin->writes[1].second, 0); CHECK(!line.is_motor_enabled()); KC_CHECK_EQ(x->active_callback_count(), (size_t)2);
}

KC_TEST(p4mod_enable_shared_pin_count) {   // :16-23: a pin shared by two lines is written on the first enable and the last disable only
  MdFixture f(kMdMcu + kMdStepperX + kMdStepperY); auto x = md_stepper(f, "stepper_x", "PE2", "!PE3", 40.0); auto pin = std::make_shared<MdPin>(); EnableTrackingImpl line(*x, pin);
  auto y = md_stepper(f, "stepper_y", "PE5", "!PE6", 40.0); EnableTrackingImpl other(*y, pin);
  line.motor_enable(1.0); other.motor_enable(2.0); line.motor_disable(3.0); KC_CHECK_EQ(pin->writes.size(), (size_t)1);
  other.motor_disable(4.0); KC_CHECK_EQ(pin->writes.size(), (size_t)2); KC_CHECK_BITS_EQ(pin->writes[1].first, 4.0); KC_CHECK_EQ(pin->writes[1].second, 0);
}

KC_TEST(p4mod_enable_no_pin_line) {   // :27-30: StepperEnablePin(None, 9999) never reaches set_digital; the state still toggles
  MdFixture f(kMdMcu + kMdStepperX + kMdStepperY); auto x = md_stepper(f, "stepper_x", "PE2", "!PE3", 40.0); auto pin = std::make_shared<MdPin>(); EnableTrackingImpl line(*x, pin);
  EnableTrackingImpl bare(*x, std::make_shared<StepperEnablePin>(nullptr, 9999));
  KC_CHECK_EQ(md_what_of([&] { bare.motor_enable(1.0); }), std::string()); CHECK(bare.is_motor_enabled());
  KC_CHECK_EQ(md_what_of([&] { bare.motor_disable(2.0); }), std::string()); CHECK(!bare.is_motor_enabled());
}

KC_TEST(p4mod_enable_first_move_enables) {   // F2 0.7: the active callback fires with the first move's start time (REF/m01 T#114: itersolve_check_active returns 0.27)
  MdFixture f(kMdMcu + kMdStepperX + kMdStepperY); auto x = md_stepper(f, "stepper_x", "PE2", "!PE3", 40.0); auto pin = std::make_shared<MdPin>(); EnableTrackingImpl line(*x, pin);
  chelper::Trapq tq; x->setup_itersolve_cartesian('x'); x->set_trapq(&tq);
  tq.append(0.27, 0., 0.1, 0., 0., 0., 0., 1., 0., 0., 0., 100., 0.); x->generate_steps(1.0);
  CHECK(line.is_motor_enabled()); KC_CHECK_EQ(pin->writes.size(), (size_t)1); KC_CHECK_BITS_EQ(pin->writes[0].first, 0.27); x->set_trapq(nullptr);
}
