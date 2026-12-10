// SPDX-License-Identifier: GPL-3.0-only
// Mod MD.2 and MD.3 (contract 4.2, 4.10, 4.11, 4.17, Changes 41; K/extras/stepper_enable.py:11-23, 45-71, 91-98, 111-116; F2 0.6, 0.7, 8): EnableTracking::
// motor_enable and motor_disable, the shared-pin count of StepperEnablePin, the active callback that the first move fires, PrinterStepperEnable::motor_off,
// the gcode:request_restart handler and get_status. Unit prefix p4mod_enable_.
#include "../kctest.h"
#include "mod_testenv.h"
#include "../../../src/kc/motion/stepper_enable_impl.h"
#include "../../../src/kc/motion/stepper_impl.h"
#include <ph/kc/chelper.h>
#include <ph/kc/config.h>
#include <ph/kc/events.h>
#include <ph/kc/reactor.h>
#include <ph/kc/status.h>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <variant>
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

namespace {

// the setup of every MD.3 test: three pinless steppers registered in the order stepper_y, stepper_x, stepper_z (a sorted walk is wrong), every state
// callback logs "cb <name> on|off" to th->log, a probe handler of stepper_enable:motor_off keeps its print_time in `seen` and logs "event motor_off",
// the last move time is 1.5, stepper_y and stepper_z are enabled at 1.0 and the log is cleared
struct MdOffRig {
  MdFixture f{kMdMcu + md_pinless(kMdStepperX) + md_pinless(kMdStepperY) + md_pinless(kMdStepperZ)};
  std::shared_ptr<MdToolHead> th = md_toolhead(f);
  std::shared_ptr<StepperEnableImpl> en = md_load<StepperEnableImpl>(f, "stepper_enable");
  std::unique_ptr<McuStepperImpl> x = md_stepper(f, "stepper_x", "PE2", "!PE3", 40.0);
  std::unique_ptr<McuStepperImpl> y = md_stepper(f, "stepper_y", "PE5", "!PE6", 40.0);
  std::unique_ptr<McuStepperImpl> z = md_stepper(f, "stepper_z", "PD4", "!PD5", 4.0);
  double seen = 0.;
  MdOffRig() {
    const std::vector<std::pair<std::string, McuStepperImpl*>> order = {{"stepper_y", y.get()}, {"stepper_x", x.get()}, {"stepper_z", z.get()}};
    for (const auto& entry : order) {
      Config c = f.root.getsection(entry.first); en->register_stepper(c, *entry.second);
      const std::string name = entry.first;
      en->lookup_enable(name).register_state_callback([this, name](double, bool e) { th->log.push_back("cb " + name + (e ? " on" : " off")); });
    }
    f.printer->register_event_handler("stepper_enable:motor_off", "test", [this](const EventArgs& a) {
      seen = std::get<double>(a.values[0]); th->log.push_back("event motor_off");
    });
    th->last_move_time = 1.5;
    en->lookup_enable("stepper_y").motor_enable(1.0); en->lookup_enable("stepper_z").motor_enable(1.0);
    th->log.clear();
  }
};

}  // namespace

KC_TEST(p4mod_enable_motor_off_sequence) {   // :91-98, F2 8: dwell, last move time, disable of the ENABLED lines in insertion order, event, dwell
  MdOffRig r; auto& th = r.th; auto& en = r.en;
  en->motor_off();
  KC_CHECK_EQ(th->log, (std::vector<std::string>{"dwell 0.1", "get_last_move_time", "cb stepper_y off", "cb stepper_z off", "event motor_off", "dwell 0.1"}));   // stepper_x was never enabled: no callback
  CHECK(!en->lookup_enable("stepper_y").is_motor_enabled()); CHECK(!en->lookup_enable("stepper_x").is_motor_enabled());
}

KC_TEST(p4mod_enable_motor_off_event_args) {   // contract 4.10: stepper_enable:motor_off carries {print_time}; the E row follows the disables
  MdOffRig r; MdFixture& f = r.f; auto& en = r.en; double& seen = r.seen;
  size_t n0 = f.rows().size(); en->motor_off(); KC_CHECK_BITS_EQ(seen, 1.5);
  KC_CHECK_EQ(md_evs(f, n0), (std::vector<std::string>{"send_event|stepper_enable:motor_off|"}));
}

KC_TEST(p4mod_enable_request_restart_handler) {   // :115-116, F2 1.1: the EOF tail's event runs motor_off
  MdOffRig r; MdFixture& f = r.f; auto& th = r.th; auto& en = r.en;
  size_t n0 = f.rows().size(); EventArgs a; a.values = {Value(1.0)}; f.printer->send_event("gcode:request_restart", a);
  KC_CHECK_EQ(md_evs(f, n0), (std::vector<std::string>{"send_event|gcode:request_restart|", "send_event|stepper_enable:motor_off|"}));
  KC_CHECK_EQ(th->dwells.size(), (size_t)2); CHECK(!en->lookup_enable("stepper_z").is_motor_enabled());
}

KC_TEST(p4mod_enable_get_status) {   // :111-114: an insertion-ordered dict of Bool (F2 16: all false until a flush enables them)
  MdOffRig r; auto& en = r.en;
  StatusVal st = en->get_status(0.); KC_CHECK_EQ(st.entries().size(), (size_t)1); KC_CHECK_EQ(st.entries()[0].first, std::string("steppers"));
  const auto& d = st.entries()[0].second.entries(); KC_CHECK_EQ(d.size(), (size_t)3);
  KC_CHECK_EQ(d[0].first, std::string("stepper_y")); KC_CHECK_EQ(d[1].first, std::string("stepper_x")); KC_CHECK_EQ(d[2].first, std::string("stepper_z"));
  CHECK(d[0].second.as_bool()); CHECK(!d[1].second.as_bool()); CHECK(d[2].second.kind() == StatusVal::Kind::Bool);
}
