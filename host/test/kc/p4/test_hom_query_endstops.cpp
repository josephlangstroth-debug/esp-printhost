// SPDX-License-Identifier: GPL-3.0-only
// hom H.3: QueryEndstops::cmd_QUERY_ENDSTOPS (K/extras/query_endstops.py:34-42) behind QUERY_ENDSTOPS and M119 (:17-19), against HmToolHead and three HmEndstop
// doubles on an MCU-only rig (no integration). Unit prefix p4hom_query_endstops_.
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/query_endstops_impl.h"
#include <ph/kc/labels_motion.h>
#include <ph/kc/status.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4hom_query_endstops_cmd_open_text_and_ints) {   // :34-42; F3 0.10 PR/f3h1: K row "x:open y:open z:open", S last_query {"x":0,"y":0,"z":0}
  HmRig r(kHmMcu); auto th = r.add_toolhead(); th->last_move_time = 1.5; auto qe = r.load<QueryEndstops>("query_endstops");
  auto ex = std::make_shared<HmEndstop>(r.f.mcu()), ey = std::make_shared<HmEndstop>(r.f.mcu()), ez = std::make_shared<HmEndstop>(r.f.mcu());
  qe->register_endstop(ex, "x"); qe->register_endstop(ey, "y"); qe->register_endstop(ez, "z");
  hm_run(r, "QUERY_ENDSTOPS"); const std::vector<std::string> k = hm_k(r); KC_CHECK_EQ(k, (std::vector<std::string>{"x:open y:open z:open"}));
  const StatusVal lq = *qe->get_status(0.0).find("last_query"); KC_CHECK_EQ(lq.entries().size(), (size_t)3); KC_CHECK_EQ(lq.entries()[0].first, std::string("x")); KC_CHECK_EQ(lq.entries()[2].first, std::string("z"));
  for (const auto& e : lq.entries()) { CHECK(e.second.kind() == StatusVal::Kind::Int); KC_CHECK_EQ(e.second.as_int(), (int64_t)0); }
  KC_CHECK_EQ(th->lmt_calls, 1); for (auto* e : {ex.get(), ey.get(), ez.get()}) { KC_CHECK_EQ(e->query_times.size(), (size_t)1); KC_CHECK_BITS_EQ(e->query_times[0], 1.5); }   // :36-38: one print time, registration order
}

KC_TEST(p4hom_query_endstops_cmd_triggered_text) {   // :40-41: ["open", "TRIGGERED"][not not t]: any non-zero value
  HmRig r(kHmMcu); auto th = r.add_toolhead(); th->last_move_time = 1.5; auto qe = r.load<QueryEndstops>("query_endstops");
  auto ex = std::make_shared<HmEndstop>(r.f.mcu()), ey = std::make_shared<HmEndstop>(r.f.mcu()), ez = std::make_shared<HmEndstop>(r.f.mcu());
  qe->register_endstop(ex, "x"); qe->register_endstop(ey, "y"); qe->register_endstop(ez, "z");
  ey->query_value = 1; ez->query_value = 7; hm_run(r, "M119"); const std::vector<std::string> k = hm_k(r); KC_CHECK_EQ(k, (std::vector<std::string>{"x:open y:TRIGGERED z:TRIGGERED"}));
  KC_CHECK_EQ(qe->get_status(0.0).find("last_query")->entries()[2].second.as_int(), (int64_t)7);
}

KC_TEST(p4hom_query_endstops_m119_is_the_same_entry) {   // :17-18: one handler and owner for both names, help only on QUERY_ENDSTOPS; the owner is read from the two gcode_cmd E rows (ph::gc::Entry holds only fn, extended and help)
  HmRig r(kHmMcu); r.add_toolhead(); size_t n0 = hm_rows(r).size(); r.load<QueryEndstops>("query_endstops"); const auto& reg = r.f.printer->gcode().registry();
  CHECK(reg.find("M119") != nullptr && reg.find("QUERY_ENDSTOPS") != nullptr); CHECK(reg.find("QUERY_ENDSTOPS")->help.has_value() && !reg.find("M119")->help.has_value());
  std::vector<std::string> g; for (const std::string& row : hm_rows_since(r, n0)) if (row.find("\"ev\":\"gcode_cmd\"") != std::string::npos) g.push_back(row);
  KC_CHECK_EQ(g.size(), (size_t)2); for (size_t i = 0; i < g.size() && i < 2; i++) CHECK(g[i].find(std::string("\"op\":\"register\",\"cmd\":\"") + (i == 0 ? "QUERY_ENDSTOPS" : "M119") + "\",\"owner\":\"" + lbl::QueryEndstopsCmdQUERYENDSTOPS + "\"") != std::string::npos);
}
