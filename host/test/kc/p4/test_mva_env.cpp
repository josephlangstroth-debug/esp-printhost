// SPDX-License-Identifier: GPL-3.0-only
// mva MA.1 (contract 3.7, 4.17, Changes 28, 29): the track's test environment (mva_testenv.h) and the ToolHeadImpl accessors of the flush chain's state,
// read in the initial state of K/toolhead.py:212-295. Unit prefix p4mva_env_.
#include "../kctest.h"
#include "mva_testenv.h"
#include <cstddef>
#include <memory>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mva_env_fixture_and_accessors) {   // initial state of K/toolhead.py:212-295 (F1 5.1); plan 2's motion_toolhead_state_and_shells reads the same values
  MvFixture f(kMvCfg, true); auto th = f.th(); CHECK(th != nullptr); if (!th) return;
  KC_CHECK_BITS_EQ(th->need_check_pause(), -1.0); KC_CHECK_BITS_EQ(th->check_stall_time(), 0.0); KC_CHECK_EQ(th->print_stall(), 0);
  KC_CHECK_BITS_EQ(th->last_flush_time(), 0.0); KC_CHECK_BITS_EQ(th->min_restart_time(), 0.0); KC_CHECK_BITS_EQ(th->need_flush_time(), 0.0); KC_CHECK_BITS_EQ(th->step_gen_time(), 0.0);
  CHECK(th->do_kick_flush_timer()); CHECK(th->priming_timer() == nullptr); CHECK(th->flush_timer() != nullptr); KC_CHECK_BITS_EQ(th->flush_timer()->waketime, kNever);
  auto spy = mv_spy(*th); th->flush_step_generation(); KC_CHECK_EQ(spy->size(), (size_t)1); KC_CHECK_BITS_EQ((*spy)[0], 0.0);   // the generator argument max(min(0 + 0.050, 0 - 0.001), 0)
}
