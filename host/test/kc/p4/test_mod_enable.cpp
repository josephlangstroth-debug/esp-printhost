// SPDX-License-Identifier: GPL-3.0-only
// Mod MD.2, MD.3 and MD.8 (contract 4.2, 4.10, 4.11, 4.12, 4.17, Changes 41; K/extras/stepper_enable.py:11-23, 45-71, 91-128; F2 0.6, 0.7, 8): EnableTracking::
// motor_enable and motor_disable, the shared-pin count of StepperEnablePin, the active callback that the first move fires, PrinterStepperEnable::motor_off,
// the gcode:request_restart handler, get_status, the commands M18, M84 and SET_STEPPER_ENABLE (motor_debug_enable), and the queue_digital_out messages of
// the real enable pin. Unit prefix p4mod_enable_.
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
#include <cstdint>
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

// the setup of every MD.3 and MD.8 command test: three pinless steppers registered in the order stepper_y, stepper_x, stepper_z (a sorted walk is
// wrong), every state callback logs "cb <name> on|off" to th->log; no line is enabled and the log is empty
struct MdCmdRig {
  MdFixture f{kMdMcu + md_pinless(kMdStepperX) + md_pinless(kMdStepperY) + md_pinless(kMdStepperZ)};
  std::shared_ptr<MdToolHead> th = md_toolhead(f);
  std::shared_ptr<StepperEnableImpl> en = md_load<StepperEnableImpl>(f, "stepper_enable");
  std::unique_ptr<McuStepperImpl> x = md_stepper(f, "stepper_x", "PE2", "!PE3", 40.0);
  std::unique_ptr<McuStepperImpl> y = md_stepper(f, "stepper_y", "PE5", "!PE6", 40.0);
  std::unique_ptr<McuStepperImpl> z = md_stepper(f, "stepper_z", "PD4", "!PD5", 4.0);
  MdCmdRig() {
    const std::vector<std::pair<std::string, McuStepperImpl*>> order = {{"stepper_y", y.get()}, {"stepper_x", x.get()}, {"stepper_z", z.get()}};
    for (const auto& entry : order) {
      Config c = f.root.getsection(entry.first); en->register_stepper(c, *entry.second);
      const std::string name = entry.first;
      en->lookup_enable(name).register_state_callback([this, name](double, bool e) { th->log.push_back("cb " + name + (e ? " on" : " off")); });
    }
  }
};

// the MD.3 rig: MdCmdRig, plus a probe handler of stepper_enable:motor_off that keeps its print_time in `seen` and logs "event motor_off", the last
// move time 1.5, stepper_y and stepper_z enabled at 1.0 and the log cleared
struct MdOffRig : MdCmdRig {
  double seen = 0.;
  MdOffRig() {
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

KC_TEST(p4mod_enable_cmd_m18_m84) {   // :117-119: both names run motor_off; an enabled line is disabled
  MdCmdRig r; MdFixture& f = r.f; auto& th = r.th; auto& en = r.en;
  en->lookup_enable("stepper_x").motor_enable(1.0); th->log.clear(); KC_CHECK_EQ(md_run(f, "M18").error, std::string());
  KC_CHECK_EQ(th->log, (std::vector<std::string>{"dwell 0.1", "get_last_move_time", "cb stepper_x off", "dwell 0.1"})); md_run(f, "M84"); KC_CHECK_EQ(th->dwells.size(), (size_t)4);
}

KC_TEST(p4mod_enable_cmd_set_stepper_enable) {   // :99-110, 121-128: ENABLE defaults to 1, any non-zero enables
  MdCmdRig r; MdFixture& f = r.f; auto& th = r.th; auto& en = r.en;
  md_run(f, "SET_STEPPER_ENABLE STEPPER=stepper_x"); KC_CHECK_EQ(th->log, (std::vector<std::string>{"dwell 0.1", "get_last_move_time", "cb stepper_x on", "dwell 0.1"}));
  th->log.clear(); md_run(f, "SET_STEPPER_ENABLE STEPPER=stepper_x ENABLE=0"); KC_CHECK_EQ(th->log[2], std::string("cb stepper_x off")); CHECK(!en->lookup_enable("stepper_x").is_motor_enabled());
  md_run(f, "SET_STEPPER_ENABLE STEPPER=stepper_x ENABLE=2"); CHECK(en->lookup_enable("stepper_x").is_motor_enabled());
}

KC_TEST(p4mod_enable_cmd_invalid_stepper_text) {   // :123-126: an info text and a return, not an error; a missing STEPPER prints Python's None
  MdCmdRig rig; MdFixture& f = rig.f; auto& th = rig.th;
  MdReply r = md_run(f, "SET_STEPPER_ENABLE STEPPER=nope"); KC_CHECK_EQ(r.error, std::string()); KC_CHECK_EQ(r.out, (std::vector<std::string>{"// SET_STEPPER_ENABLE: Invalid stepper \"nope\""}));
  KC_CHECK_EQ(md_run(f, "SET_STEPPER_ENABLE").out, (std::vector<std::string>{"// SET_STEPPER_ENABLE: Invalid stepper \"None\""})); KC_CHECK_EQ(th->log.size(), (size_t)0);
}

KC_TEST(p4mod_enable_cmd_bad_enable_value) {   // gcode.py:67-69
  MdCmdRig r; MdFixture& f = r.f;
  KC_CHECK_EQ(md_run(f, "SET_STEPPER_ENABLE STEPPER=stepper_x ENABLE=x").error, std::string("Error on 'SET_STEPPER_ENABLE STEPPER=stepper_x ENABLE=x': unable to parse x"));
}

KC_TEST(p4mod_enable_real_pin_messages) {   // F2 8: min_clock is the pin's previous clock (0 first), req_clock this clock; on_ticks = (value != 0) ^ invert; the disable at 0.8338802621666247 s is clock 140091884 (REF/m05)
  MdFixture f(kMdMcu + kMdStepperX); auto en = md_load<StepperEnableImpl>(f, "stepper_enable"); auto x = md_stepper(f, "stepper_x", "PE2", "!PE3", 40.0);
  Config xc = f.root.getsection("stepper_x"); en->register_stepper(xc, *x); f.identify(); f.connect();   // the stepper takes oid 0, the pin oid 1
  auto& line = en->lookup_enable("stepper_x"); line.motor_enable(0.27);
  int a = md_sent_index(f.mcu(), "queue_digital_out oid=1 clock=45360000 on_ticks=0"); CHECK(a >= 0); const auto& r0 = f.mcu().sink().records()[a].msg; KC_CHECK_EQ(r0.min_clock, (uint64_t)0); KC_CHECK_EQ(r0.req_clock, (uint64_t)45360000);
  line.motor_disable(0.8338802621666247);
  int b = md_sent_index(f.mcu(), "queue_digital_out oid=1 clock=140091884 on_ticks=1"); CHECK(b >= 0); const auto& r1 = f.mcu().sink().records()[b].msg; KC_CHECK_EQ(r1.min_clock, (uint64_t)45360000); KC_CHECK_EQ(r1.req_clock, (uint64_t)140091884);
}

KC_TEST(p4mod_enable_real_pin_shared_count) {   // :16-23 with a shared pin (oids: x 0, y 1, the pin 2, as plan 2's motion_enable_shared_pin): one message per first enable and per last disable (168 MHz: 1.0 s = 168000000)
  MdFixture g(kMdMcu + kMdStepperX + md_replace_first(kMdStepperY, "enable_pin: !PE7", "enable_pin: !PE4")); auto e2 = md_load<StepperEnableImpl>(g, "stepper_enable");
  auto x2 = md_stepper(g, "stepper_x", "PE2", "!PE3", 40.0); auto y2 = md_stepper(g, "stepper_y", "PE5", "!PE6", 40.0);
  Config xc = g.root.getsection("stepper_x"); Config yc = g.root.getsection("stepper_y"); e2->register_stepper(xc, *x2); e2->register_stepper(yc, *y2); g.identify(); g.connect();   // register_stepper takes Config&: a named object, never the temporary of getsection
  auto& lx = e2->lookup_enable("stepper_x"); auto& ly = e2->lookup_enable("stepper_y"); lx.motor_enable(1.0); ly.motor_enable(2.0); lx.motor_disable(3.0);
  CHECK(md_sent_index(g.mcu(), "queue_digital_out oid=2 clock=168000000 on_ticks=0") >= 0); CHECK(md_sent_index(g.mcu(), "queue_digital_out oid=2 clock=336000000 on_ticks=0") < 0); CHECK(md_sent_index(g.mcu(), "queue_digital_out oid=2 clock=504000000 on_ticks=1") < 0);
  ly.motor_disable(4.0); CHECK(md_sent_index(g.mcu(), "queue_digital_out oid=2 clock=672000000 on_ticks=1") >= 0);
}
