// SPDX-License-Identifier: GPL-3.0-only
// mva MA.10 (contract 4.10, 4.11, 7.1; F1 5.4): ToolHead.move (K/toolhead.py:472-483) and manual_move (:484-490) on MvRig. Every move is extrude-only (the
// kinematics' check_move is mvk's; its order before the extruder's check is pinned in MA.13), so MvExtruder answers check_move and no trapq entry is made.
// Unit prefix p4mva_tmove_.
#include "../kctest.h"
#include "mva_testenv.h"
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mva_tmove_zero_length_is_noop) {   // :473-474: an all-zero move changes nothing, the extruder is not even asked
  MvRig r; auto& f = r.f; auto& th = r.th; auto& ex = r.ex;
  const size_t n0 = f.rows().size(); th->move({0, 0, 0, 0}, 50.); CHECK(th->lookahead().empty()); KC_CHECK_EQ(ex.check_calls, 0); KC_CHECK_EQ(mv_evs(f, n0).size(), (size_t)0); }
KC_TEST(p4mva_tmove_extrude_only_queues_and_checks_pause) {   // :479-483: extruder.check_move once, commanded_pos = end_pos, queued; print_time (0.0) > need_check_pause (-1.0) so _check_pause: Priming
  MvRig r; auto& th = r.th; auto& ex = r.ex;
  th->move({0, 0, 0, 5}, 50.); KC_CHECK_EQ(ex.check_calls, 1); CHECK((th->get_commanded_pos() == std::vector<double>{0, 0, 0, 5})); CHECK(!th->lookahead().empty()); KC_CHECK_EQ(th->special_queuing_state(), std::string("Priming")); CHECK(th->priming_timer() != nullptr); }
KC_TEST(p4mva_tmove_extruder_error_changes_nothing) {   // the checks run before any state change (F1 5.4)
  MvRig r; auto& th = r.th; auto& ex = r.ex;
  ex.throw_text = "Extrude only move too long (5.000mm vs 2.000mm)"; KC_CHECK_EQ(mv_what_of([&] { th->move({0, 0, 0, 5}, 50.); }), ex.throw_text); CHECK(th->lookahead().empty()); CHECK((th->get_commanded_pos() == std::vector<double>{0, 0, 0, 0})); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); }
KC_TEST(p4mva_tmove_manual_move_replaces_given_axes_and_sends_event) {   // :484-490: a nullopt entry keeps the commanded value; the event follows the move
  MvRig r; auto& f = r.f; auto& th = r.th;
  const size_t n0 = f.rows().size(); th->manual_move({std::nullopt, std::nullopt, std::nullopt, 2.5}, 50.); CHECK((th->get_commanded_pos() == std::vector<double>{0, 0, 0, 2.5})); const auto e = mv_evs(f, n0); KC_CHECK_EQ(e.back(), std::string("send_event|toolhead:manual_move|")); }
KC_TEST(p4mva_tmove_idle_stall_counts_after_priming_flush) {   // :390-394: the priming handler sets check_stall_time = print_time; the next move's _check_pause counts a stall (est_print_time 0.0 < check_stall_time) and clears it
  MvRig r; auto& th = r.th;
  th->dwell(0.); auto t = th->priming_timer(); t->callback(0.1); KC_CHECK_EQ(th->print_stall(), 0); th->move({0, 0, 0, 1}, 50.); KC_CHECK_EQ(th->print_stall(), 1); KC_CHECK_BITS_EQ(th->check_stall_time(), 0.0); KC_CHECK_EQ(th->special_queuing_state(), std::string("Priming")); }
