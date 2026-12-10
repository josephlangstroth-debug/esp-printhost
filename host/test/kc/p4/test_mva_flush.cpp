// SPDX-License-Identifier: GPL-3.0-only
// mva MA.3, MA.4 (contract 4.11, 4.16, 4.17): the flush chain of the run phase, _advance_move_time (K/toolhead.py:317-326), _check_pause (:385-416), _priming_handler
// (:417-427), _flush_handler (:428-456), dwell (:491-494) and wait_moves (:495-502). Fixture kMvCfg, kin_flush_delay 0.001, so pt_delay is 0.051; the values are hand-derived from
// toolhead.py:297-326. Unit prefixes p4mva_adv_, p4mva_prime_ and p4mva_fhandler_.
#include "../kctest.h"
#include "mva_testenv.h"
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mva_adv_dwell_groups) {   // dwell(1.2): get_last_move_time -> 0.25; next 1.45; flush_time 0.199 -> want 1.399 in steps of 0.5: three groups, generator times flush_time + 0.050, the last capped by print_time - 0.001
  MvFixture f(kMvCfg, true); auto th = f.th(); auto spy = mv_spy(*th); const size_t n0 = f.rows().size(); th->dwell(1.2);
  KC_CHECK_EQ(spy->size(), (size_t)3); CHECK(std::fabs((*spy)[0] - 0.749) < 1e-9 && std::fabs((*spy)[1] - 1.249) < 1e-9 && std::fabs((*spy)[2] - 1.449) < 1e-9);
  CHECK(std::fabs(th->print_time() - 1.45) < 1e-9 && std::fabs(th->last_flush_time() - 1.399) < 1e-9);
  KC_CHECK_EQ(mv_evs(f, n0), (std::vector<std::string>{"send_event|toolhead:sync_print_time|", "timer|register|ToolHead._priming_handler", "timer|update|ToolHead._priming_handler"})); }
KC_TEST(p4mva_adv_dwell_zero_and_negative_still_flush_once) {   // max(0., delay); the do-while of :323-326 runs at least once
  MvFixture f(kMvCfg, true); auto th = f.th(); auto spy = mv_spy(*th); th->dwell(-5.); KC_CHECK_EQ(spy->size(), (size_t)1); KC_CHECK_BITS_EQ(th->print_time(), 0.25); }
KC_TEST(p4mva_adv_check_pause_enters_priming) {   // :390-402; the priming timer wakes at eventtime + max(0.100, buffer_time - 1.0) = 0.0 + 0.1
  MvFixture f(kMvCfg, true); auto th = f.th(); th->dwell(0.); KC_CHECK_EQ(th->special_queuing_state(), std::string("Priming")); KC_CHECK_BITS_EQ(th->need_check_pause(), -1.0);
  CHECK(th->priming_timer() != nullptr); KC_CHECK_BITS_EQ(th->priming_timer()->waketime, 0.1);
  const size_t n0 = f.rows().size(); th->dwell(0.); const auto e = mv_evs(f, n0); KC_CHECK_EQ(mv_count(e, "timer|register|ToolHead._priming_handler"), (size_t)0); KC_CHECK_EQ(mv_count(e, "timer|update|ToolHead._priming_handler"), (size_t)1); }   // registered once, updated on every pass
KC_TEST(p4mva_adv_check_pause_never_beyond_buffer_high) {   // :403-409: buffer_time 3.25 > 2.0 and can_pause false (file mode): need_check_pause = NEVER
  MvFixture f(kMvCfg, true); auto th = f.th(); th->dwell(3.0); CHECK(!th->can_pause()); KC_CHECK_BITS_EQ(th->need_check_pause(), kNever); KC_CHECK_EQ(th->special_queuing_state(), std::string("Priming")); }
KC_TEST(p4mva_prime_handler_flushes_and_sets_stall_time) {   // :417-427; F1 5.5: the timer row, the flush, check_stall_time = print_time
  MvFixture f(kMvCfg, true); auto th = f.th(); th->dwell(0.); auto t = th->priming_timer(); const size_t n0 = f.rows().size(); const double r = t->callback(0.1);   // copy the pointer first: the handler unregisters the timer and nulls the member while its own callable runs
  KC_CHECK_BITS_EQ(r, kNever); CHECK(th->priming_timer() == nullptr); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); KC_CHECK_BITS_EQ(th->check_stall_time(), th->print_time());
  KC_CHECK_EQ(mv_evs(f, n0), (std::vector<std::string>{"timer|unregister|ToolHead._priming_handler"})); }
KC_TEST(p4mva_prime_handler_ignored_after_wait_moves) {   // F1 probe s3f1e: M400 turns Priming into NeedPrime and the handler does nothing but unregister
  MvFixture f(kMvCfg, true); auto th = f.th(); th->dwell(0.); th->wait_moves(); auto t = th->priming_timer(); CHECK(t != nullptr); t->callback(0.1);
  CHECK(th->priming_timer() == nullptr); KC_CHECK_BITS_EQ(th->check_stall_time(), 0.0); }
KC_TEST(p4mva_fhandler_advances_to_need_flush_time) {   // :445-456 from a fresh state: end_flush = 0 + 0.250 > last_flush 0; buffer 0 - 0 not above 0.200; ftime 0.4; one group at min(0.250, 0.4); then last_flush >= end_flush
  MvFixture f(kMvCfg, true); auto th = f.th(); th->note_mcu_movequeue_activity(0.0); CHECK(!th->do_kick_flush_timer()); auto spy = mv_spy(*th);
  const double r = th->flush_timer()->callback(0.0); KC_CHECK_BITS_EQ(r, kNever); KC_CHECK_EQ(spy->size(), (size_t)1); KC_CHECK_BITS_EQ((*spy)[0], 0.25);   // sg_flush_want = min(0.25 + 0.05, 0 - 0.001), sg_flush_time = max(that, 0.25)
  KC_CHECK_BITS_EQ(th->last_flush_time(), 0.25); CHECK(th->do_kick_flush_timer()); }
KC_TEST(p4mva_fhandler_reschedules_while_buffer_is_high) {   // :450-454: after dwell(1.2) last_flush_time is 1.399; need_flush_time 2.0 so end_flush 2.250; buffer 1.399 > 0.200: return eventtime + buffer - 0.200
  MvFixture f(kMvCfg, true); auto th = f.th(); th->dwell(1.2); th->note_mcu_movequeue_activity(2.0); auto spy = mv_spy(*th);
  const double r = th->flush_timer()->callback(0.0); CHECK(std::fabs(r - 1.199) < 1e-9); KC_CHECK_EQ(spy->size(), (size_t)0); }
KC_TEST(p4mva_fhandler_exception_paths) {   // :430-433 bare except: invoke_shutdown("Exception in flush_handler"); a NotPortedError is not swallowed (a shell must fail loudly, contract 7.2)
  MvFixture f(kMvCfg, true); auto th = f.th(); th->register_step_generator([](double) { throw StepperError("boom"); });
  KC_CHECK_BITS_EQ(th->flush_timer()->callback(0.0), kNever); CHECK(f.printer->is_shutdown());
  MvFixture g(kMvCfg, true); auto t2 = g.th(); t2->register_step_generator([](double) { throw NotPortedError("X.y", 4); });
  KC_CHECK_EQ(mv_what_of([&] { t2->flush_timer()->callback(0.0); }), std::string("X.y: plan 4")); }
