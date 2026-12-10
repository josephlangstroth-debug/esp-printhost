// SPDX-License-Identifier: GPL-3.0-only
// Plan 3 U.8 (contract 4.12, 7.1): McuTrsync::start, set_home_end_time and stop (mcu.py:106-109, 191-224). Values: the M records i=21-23 of the f3h1 probe
// (the first X homing: clock 45360000, report offset 0, expire timeout 0.250) and F3 3.1's arithmetic. The stand-ins of f3h1 take two oids first, so the
// trsync is oid 2 on queue 1 and the stepper is oid 0. register_response has no counterpart: it writes no row and no tape.
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/chelper.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/reactor.h>
#include <cstddef>
#include <memory>
#include <variant>

using namespace ph::kc;

namespace {
struct TrSetup { McFixture f{kMcMain}; McuModel& m; chelper::TrDispatch trd; McStepper s; McuTrsync t; size_t n0 = 0;
  static McuModel& boot(McFixture& g) { g.identify(); g.mcu().create_oid(); g.mcu().create_oid(); return g.mcu(); }
  TrSetup() : m(boot(f)), s("stepper_x", m, 0), t(m, trd) { t.add_stepper(s); f.connect(); n0 = m.sink().records().size(); } };
}
static_assert(McuTrsync::kReasonEndstopHit == 1 && McuTrsync::kReasonHostRequest == 2 && McuTrsync::kReasonPastEndTime == 3 && McuTrsync::kReasonCommsTimeout == 4, "mcu.py:106-109");
KC_TEST(p4mcu_trsync_start_messages) {   // f3h1 i=21-23; report_ticks 12600000 and expire_ticks 42000000 are F3 3.1's measured values
  TrSetup u; auto c = std::make_shared<Completion>(u.f.reactor); u.t.start(kMcPt, 0.0, c, 0.250);
  const auto& r = u.m.sink().records(); KC_CHECK_EQ(r.size(), u.n0 + 3);
  CHECK(mc_msg_is(u.m, r[u.n0], "trsync_start oid=2 report_clock=45360000 report_ticks=12600000 expire_reason=4", 0, 45360000, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 1], "stepper_stop_on_trigger oid=0 trsync_oid=2", 0, 0, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 2], "trsync_set_timeout oid=2 clock=87360000", 0, 87360000, 1));
}
KC_TEST(p4mcu_trsync_start_report_offset) {   // mcu.py:199: report_clock = clock + int(report_ticks * offset + .5) = 45360000 + 6300000 (derived by hand, not measured: no corpus config has two trsyncs, F3 3.1)
  TrSetup u; auto c = std::make_shared<Completion>(u.f.reactor); u.t.start(kMcPt, 0.5, c, 0.250);
  const auto& r = u.m.sink().records(); KC_CHECK_EQ(r.size(), u.n0 + 3);
  CHECK(mc_msg_is(u.m, r[u.n0], "trsync_start oid=2 report_clock=51660000 report_ticks=12600000 expire_reason=4", 0, 51660000, 1));   // reqclock = report_clock (mcu.py:206-208)
  CHECK(mc_msg_is(u.m, r[u.n0 + 2], "trsync_set_timeout oid=2 clock=87360000", 0, 87360000, 1));
}
KC_TEST(p4mcu_trsync_stop_and_constants) {   // mcu.py:215-219: file mode returns REASON_ENDSTOP_HIT before any query, sending nothing
  TrSetup u; auto c = std::make_shared<Completion>(u.f.reactor); u.t.start(kMcPt, 0.0, c, 0.250); const size_t n = u.m.sink().records().size();
  KC_CHECK_EQ(u.t.stop(), McuTrsync::kReasonEndstopHit); KC_CHECK_EQ(u.m.sink().records().size(), n);
}
KC_TEST(p4mcu_trsync_set_home_end_time_sends_nothing) {   // mcu.py:213-214 only stores a clock
  TrSetup u; u.t.set_home_end_time(1.0); KC_CHECK_EQ(u.m.sink().records().size(), u.n0);
}
// Plan 3 U.9 (contract 4.12, 7.1): TriggerDispatch::start, wait_end and stop (mcu.py:258-285). The same f3h1 stand-ins: oids 0 and 1 taken, the dispatcher's
// trsync is oid 2.
namespace {
struct TdSetup {   // boot is TrSetup::boot of U.8 (same file, same anonymous namespace): identify, two oids
  McFixture f{kMcMain}; McuModel& m; McStepper s; TriggerDispatch td; size_t n0 = 0;
  TdSetup() : m(TrSetup::boot(f)), s("stepper_x", m, 0), td(m) { td.add_stepper(s); f.connect(); n0 = m.sink().records().size(); } };
}
KC_TEST(p4mcu_dispatch_start_messages_and_completion) {   // mcu.py:258-271: one trsync, so expire timeout 0.250 and report offset 0: the three messages of f3h1 i=21-23
  TdSetup u; KC_CHECK_EQ(u.td.get_oid(), 2); auto c = u.td.start(kMcPt); CHECK(c != nullptr); if (!c) return; CHECK(!c->test());
  const auto& r = u.m.sink().records(); KC_CHECK_EQ(r.size(), u.n0 + 3);
  CHECK(mc_msg_is(u.m, r[u.n0], "trsync_start oid=2 report_clock=45360000 report_ticks=12600000 expire_reason=4", 0, 45360000, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 1], "stepper_stop_on_trigger oid=0 trsync_oid=2", 0, 0, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 2], "trsync_set_timeout oid=2 clock=87360000", 0, 87360000, 1));
}
KC_TEST(p4mcu_dispatch_wait_end_completes) {   // mcu.py:272-277: file mode completes the trigger with true, and the wait returns at once
  TdSetup u; auto c = u.td.start(kMcPt); CHECK(c != nullptr); if (!c) return; u.td.wait_end(1.0);
  CHECK(c->test()); CHECK(std::get<bool>(c->wait()));
}
KC_TEST(p4mcu_dispatch_stop_returns_endstop_hit) {   // mcu.py:278-285: res[0] when no result is a communication timeout
  TdSetup u; u.td.start(kMcPt); const size_t n = u.m.sink().records().size(); KC_CHECK_EQ(u.td.stop(), McuTrsync::kReasonEndstopHit); KC_CHECK_EQ(u.m.sink().records().size(), n);
}
