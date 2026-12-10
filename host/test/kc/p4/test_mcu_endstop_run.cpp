// SPDX-License-Identifier: GPL-3.0-only
// Plan 3 U.10 (contract 4.12, 7.1): McuEndstop::home_start, home_wait and query_endstop (mcu.py:322-353), reached through as_endstop(). Values: the M records
// i=21-24 of the f3h1 probe (the four messages of the first X homing) and i=158 (the stop message), F3 3.1's arithmetic. The stand-in takes oid 0 for the
// stepper first, so the endstop is oid 1 and its trsync oid 2 on queue 1, as in f3h1.
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/endstop.h>
#include <ph/kc/mcu_model.h>
#include <cstddef>
#include <memory>
#include <type_traits>

using namespace ph::kc;

namespace {
struct EpSetup { McFixture f; McuModel& m; std::shared_ptr<PinObject> pin; McStepper s; EndstopObject* e = nullptr; size_t n0 = 0;
  static McuModel& boot(McFixture& g) { g.identify(); g.mcu().create_oid(); return g.mcu(); }
  explicit EpSetup(const char* desc = "^PE4", bool tape = false) : f(kMcMain, tape), m(boot(f)), pin(f.printer->pins().setup_pin("endstop", desc)), s("stepper_x", m, 0) {
    e = pin->as_endstop(); if (e) e->add_stepper(s); f.connect(); n0 = m.sink().records().size(); } };
}
KC_TEST(p4mcu_endstop_home_start_messages) {   // f3h1 i=21-24 (T#809-814 of w1 has the same order)
  EpSetup u; CHECK(u.e != nullptr); if (!u.e) return; auto c = u.e->home_start(kMcPt, 0.000015, 4, 0.00025, true); CHECK(c != nullptr);
  const auto& r = u.m.sink().records(); KC_CHECK_EQ(r.size(), u.n0 + 4);
  CHECK(mc_msg_is(u.m, r[u.n0], "trsync_start oid=2 report_clock=45360000 report_ticks=12600000 expire_reason=4", 0, 45360000, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 1], "stepper_stop_on_trigger oid=0 trsync_oid=2", 0, 0, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 2], "trsync_set_timeout oid=2 clock=87360000", 0, 87360000, 1));
  CHECK(mc_msg_is(u.m, r[u.n0 + 3], "endstop_home oid=1 clock=45360000 sample_ticks=2520 sample_count=4 rest_ticks=42000 pin_value=1 trsync_oid=2 trigger_reason=1", 0, 45360000, 1));
}
KC_TEST(p4mcu_endstop_home_start_pin_value_inverted) {   // mcu.py:328 triggered ^ invert: an inverted pin gives 0 (derived from the source: F3 3.1 says a "!" pin is not exercised by any reference)
  EpSetup u("^!PE4"); CHECK(u.e != nullptr); if (!u.e) return; u.e->home_start(kMcPt, 0.000015, 4, 0.00025, true);
  const auto& r = u.m.sink().records(); KC_CHECK_EQ(r.size(), u.n0 + 4);
  CHECK(mc_msg_is(u.m, r[u.n0 + 3], "endstop_home oid=1 clock=45360000 sample_ticks=2520 sample_count=4 rest_ticks=42000 pin_value=0 trsync_oid=2 trigger_reason=1", 0, 45360000, 1));
}
KC_TEST(p4mcu_endstop_home_wait_message_and_result) {   // f3h1 i=158: the all-zero stop message on the trsync queue; file mode returns home_end_time (mcu.py:343-344)
  EpSetup u; CHECK(u.e != nullptr); if (!u.e) return; auto c = u.e->home_start(kMcPt, 0.000015, 4, 0.00025, true); const size_t n = u.m.sink().records().size();
  const double res = u.e->home_wait(123.456); KC_CHECK_BITS_EQ(res, 123.456); CHECK(c->test());
  const auto& r = u.m.sink().records(); KC_CHECK_EQ(r.size(), n + 1);
  CHECK(mc_msg_is(u.m, r[n], "endstop_home oid=1 clock=0 sample_ticks=0 sample_count=0 rest_ticks=0 pin_value=0 trsync_oid=0 trigger_reason=0", 0, 0, 1));
  auto c2 = u.e->home_start(kMcPt, 0.000015, 4, 0.00025, true); CHECK(c2 != c); CHECK(!c2->test());   // mcu.py:261: a new completion per start
}
KC_TEST(p4mcu_endstop_query_file_mode) {   // mcu.py:348-353: the clock is computed, file mode returns the int 0 and sends nothing (F3 0.10)
  EpSetup u; CHECK(u.e != nullptr); if (!u.e) return; static_assert(std::is_same_v<decltype(u.e->query_endstop(0.)), int>, "ints, not bools");
  KC_CHECK_EQ(u.e->query_endstop(1.0), 0); KC_CHECK_EQ(u.m.sink().records().size(), u.n0);
}
