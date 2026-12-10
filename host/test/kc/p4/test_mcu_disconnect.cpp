// SPDX-License-Identifier: GPL-3.0-only
// Plan 3 U.4, U.7 (contract 4.12, 4.5, 7.1): McuModel::handle_disconnect (mcu.py:905-907, 966-968; serialhdl.py:208-216) and its tape rows DRAIN and
// serialqueue_exit (hooks.py install_drain: only while the serialqueue exists, the event before the exit; TAPE/m01 rows 180-181, TAPE/c00 rows 386-389).
// The plan 2 GCodeDispatch._handle_disconnect shell stops the klippy:disconnect chain before MCU._disconnect until HO-A, so the tests reach the private
// handler through the friend McuTestAccess (contract Changes 42).
#include "../kctest.h"
#include "mcu_testenv.h"
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <vector>

using namespace ph::kc;

namespace ph::kc { struct McuTestAccess { static void disconnect(McuModel& m) { m.handle_disconnect(); } }; }

KC_TEST(p4mcu_disconnect_resets_steppersync) {   // mcu.py:905-907 _steppersync = None; flush_moves then returns before every callback (mcu.py:966-967)
  McFixture f(kMcMain); f.identify(); f.connect(); McuModel& m = f.mcu();
  int calls = 0; m.register_flush_callback([&](double, uint64_t) { calls++; });
  m.flush_moves(1.0, -1.0); KC_CHECK_EQ(calls, 1);
  McuTestAccess::disconnect(m); m.flush_moves(2.0, -1.0); KC_CHECK_EQ(calls, 1);
}

KC_TEST(p4mcu_disconnect_before_identify_is_quiet) {   // no serialqueue yet: serialhdl.py:209 skips everything, and _steppersync is already None
  McFixture f(kMcMain); std::string what; try { McuTestAccess::disconnect(f.mcu()); } catch (const std::exception& x) { what = x.what(); }
  KC_CHECK_EQ(what, std::string()); KC_CHECK_EQ(f.mcu().sink().records().size(), (size_t)0);
}

namespace { const std::string kDrain = "\"ev\":\"DRAIN\"}", kExit0 = "\"fn\":\"serialqueue_exit\",\"a\":[\"serialqueue:0\"]}", kExit1 = "\"fn\":\"serialqueue_exit\",\"a\":[\"serialqueue:1\"]}";
  size_t mc_drains(McFixture& f) { size_t n = 0; for (const std::string& r : f.tape()) if (r.find("\"ev\":\"DRAIN\"") != std::string::npos) n++; return n; } }
KC_TEST(p4mcu_disconnect_tape_drain_then_exit) {
  McFixture f(kMcMain, true); f.identify(); f.connect(); f.clock.advance(5.0); McuTestAccess::disconnect(f.mcu());
  const auto rows = f.tape(); const size_t n = rows.size(); CHECK(n >= 2); if (n < 2) return;
  KC_CHECK_EQ(mc_body(rows[n - 2]), kDrain); KC_CHECK_EQ(mc_body(rows[n - 1]), kExit0); CHECK(rows[n - 2].find("\"t\":\"0x1.4000000000000p+2\"") != std::string::npos);
}
KC_TEST(p4mcu_disconnect_tape_two_mcus_in_order) {   // TAPE/c00 rows 386-389
  McFixture f(kMcTwo, true, mc_skr2(), mc_skr2()); f.identify(); McuTestAccess::disconnect(f.mcu()); McuTestAccess::disconnect(f.mcu("mcu rpi"));
  const auto rows = f.tape(); const size_t n = rows.size(); CHECK(n >= 4); if (n < 4) return;
  KC_CHECK_EQ(mc_body(rows[n - 4]), kDrain); KC_CHECK_EQ(mc_body(rows[n - 3]), kExit0); KC_CHECK_EQ(mc_body(rows[n - 2]), kDrain); KC_CHECK_EQ(mc_body(rows[n - 1]), kExit1);
}
KC_TEST(p4mcu_disconnect_tape_before_identify_nothing) { McFixture f(kMcMain, true); const size_t n0 = f.tape().size(); McuTestAccess::disconnect(f.mcu()); KC_CHECK_EQ(f.tape().size(), n0); }
KC_TEST(p4mcu_disconnect_tape_twice_once) { McFixture f(kMcMain, true); f.identify(); McuTestAccess::disconnect(f.mcu()); McuTestAccess::disconnect(f.mcu()); KC_CHECK_EQ(mc_drains(f), (size_t)1); }
