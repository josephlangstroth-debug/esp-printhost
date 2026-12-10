// SPDX-License-Identifier: GPL-3.0-only
// mva MA.2 (contract 4.11, 4.17): the small ToolHead bodies, note_mcu_movequeue_activity (K/toolhead.py:606-612), check_busy (:565-568) and the three
// getters of the attributes print_time, commanded_pos and extruder.get_name(). Unit prefix p4mva_small_.
#include "../kctest.h"
#include "mva_testenv.h"
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mva_small_note_activity_kicks_flush_timer_once) {   // toolhead.py:606-612; E rows `timer update` (F1 8.2: "timer update to 0.0, once")
  MvFixture f(kMvCfg, true); auto th = f.th(); const size_t n0 = f.rows().size();
  th->note_mcu_movequeue_activity(1.5); KC_CHECK_BITS_EQ(th->need_flush_time(), 1.5); KC_CHECK_BITS_EQ(th->step_gen_time(), 0.0); CHECK(!th->do_kick_flush_timer()); KC_CHECK_BITS_EQ(th->flush_timer()->waketime, kNow);
  KC_CHECK_EQ(mv_evs(f, n0), (std::vector<std::string>{"timer|update|ToolHead._flush_handler"}));
  th->note_mcu_movequeue_activity(0.5, true); KC_CHECK_BITS_EQ(th->need_flush_time(), 1.5); KC_CHECK_BITS_EQ(th->step_gen_time(), 0.5);   // max() keeps the larger need_flush_time
  KC_CHECK_EQ(mv_evs(f, n0).size(), (size_t)1); }   // no second row: the kick is once per do_kick_flush_timer
KC_TEST(p4mva_small_check_busy_empty_queue) {   // toolhead.py:565-568; the estimate is 0.0 in file mode (K/mcu.py:672-675)
  MvFixture f(kMvCfg, true); auto th = f.th(); auto b = th->check_busy(7.0);
  KC_CHECK_BITS_EQ(b.print_time, 0.0); KC_CHECK_BITS_EQ(b.est_print_time, 0.0); CHECK(b.lookahead_empty);
  th->get_last_move_time(); KC_CHECK_BITS_EQ(th->check_busy(7.0).print_time, 0.25); }   // _calc_print_time: max(0 + 0.250, max(0 + 0.100, 0) + 0.001)
KC_TEST(p4mva_small_getters_and_extruder_name) {
  MvFixture f(kMvCfg, true); auto th = f.th(); MvExtruder ex; ex.name = "extruder"; th->set_extruder(ex, 2.5);
  CHECK((th->get_commanded_pos() == std::vector<double>{0., 0., 0., 2.5})); KC_CHECK_EQ(th->get_extruder_name(), std::string("extruder")); KC_CHECK_BITS_EQ(th->get_print_time(), 0.0); }
