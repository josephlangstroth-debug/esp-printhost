// SPDX-License-Identifier: GPL-3.0-only
// Plan 3 U.6 (contract 4.5, D23, 5.2): the identify rows of the tape. The klippy:mcu_identify handler writes serialqueue_alloc (serialhdl.py:199-204,
// fd = 11 + 3 * k for the k-th sink of the recorders) and serialqueue_set_clock_est (clocksync.py:50-57, the values the sink took), as TAPE/m01 rows 39-40
// and TAPE/c00 rows 45-48 hold them. Both MCUs load the SKR2 text; only the rows matter.
#include "../kctest.h"
#include "mcu_testenv.h"
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {
const std::string kAlloc0 = "\"fn\":\"serialqueue_alloc\",\"a\":[11,102,0],\"r\":\"serialqueue:0\"}", kAlloc1 = "\"fn\":\"serialqueue_alloc\",\"a\":[14,102,0],\"r\":\"serialqueue:1\"}";
const std::string kEst0 = "\"fn\":\"serialqueue_set_clock_est\",\"a\":[\"serialqueue:0\",\"0x1.d1a94a2000000p+39\",\"0x0.0p+0\",0,0]}", kEst1 = "\"fn\":\"serialqueue_set_clock_est\",\"a\":[\"serialqueue:1\",\"0x1.d1a94a2000000p+39\",\"0x0.0p+0\",0,0]}";
std::vector<std::string> mc_sq_bodies(McFixture& f) { std::vector<std::string> out;   // the alloc and set_clock_est rows in tape order
  for (const std::string& r : f.tape()) if (r.find("\"fn\":\"serialqueue_alloc\"") != std::string::npos || r.find("\"fn\":\"serialqueue_set_clock_est\"") != std::string::npos) out.push_back(mc_body(r));
  return out; }
}
KC_TEST(p4mcu_tape_identify_rows_main) {
  McFixture f(kMcMain, true); f.identify(); KC_CHECK_EQ(mc_sq_bodies(f), (std::vector<std::string>{kAlloc0, kEst0}));
  for (const std::string& r : f.tape()) if (r.find("\"fn\":\"serialqueue_alloc\",") != std::string::npos) CHECK(r.find("\"t\":\"0x0.0p+0\"") != std::string::npos);
}
KC_TEST(p4mcu_tape_identify_rows_two_mcus) { McFixture f(kMcTwo, true, mc_skr2(), mc_skr2()); f.identify(); KC_CHECK_EQ(mc_sq_bodies(f), (std::vector<std::string>{kAlloc0, kEst0, kAlloc1, kEst1})); }
KC_TEST(p4mcu_tape_identify_log_off_writes_nothing) { McFixture f(kMcMain); f.identify(); KC_CHECK_EQ(f.rec.tape.size(), (size_t)0); CHECK(!f.rec.tape.enabled()); }
