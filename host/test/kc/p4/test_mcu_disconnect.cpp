// SPDX-License-Identifier: GPL-3.0-only
// Plan 3 U.4 (contract 4.12, 7.1): McuModel::handle_disconnect without the tape rows (mcu.py:905-907, 966-968; serialhdl.py:208-216). The rows DRAIN and
// serialqueue_exit come in U.7. The plan 2 GCodeDispatch._handle_disconnect shell stops the klippy:disconnect chain before MCU._disconnect until HO-A, so the
// tests reach the private handler through the friend McuTestAccess (contract Changes 42).
#include "../kctest.h"
#include "mcu_testenv.h"
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>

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
