// SPDX-License-Identifier: GPL-3.0-only
// Mod MD.7 (contract 4.2, 4.11, 7.1; K/extras/motion_report.py:105-117, 130-145, 203-230; F2 0.13, 12, 16): PrinterMotionReport::get_status, the five keys
// in Klipper's order, the constructor's value before klippy:connect, the toolhead position from the trapq history and the STATUS_REFRESH_TIME gate. The
// estimated print time is 0.0 at every eventtime in file mode (F2 0.13). Unit prefix p4mod_report_.
#include "../kctest.h"
#include "mod_testenv.h"
#include "../../../src/kc/motion/motion_report_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include <ph/kc/chelper.h>
#include <ph/kc/status.h>
#include <cstddef>
#include <memory>
#include <string>

using namespace ph::kc;

KC_TEST(p4mod_report_status_keys_and_lists) {   // F2 12, 16: five keys in this order, constant zeros, sorted lists
  MdFixture f(kMdChain, true); f.identify(); f.connect(); auto mr = f.printer->lookup_as<PrinterMotionReport>("motion_report");
  StatusVal s = mr->get_status(1.0); const char* keys[] = {"live_position", "live_velocity", "live_extruder_velocity", "steppers", "trapq"}; KC_CHECK_EQ(s.entries().size(), (size_t)5);
  for (size_t i = 0; i < 5; i++) KC_CHECK_EQ(s.entries()[i].first, std::string(keys[i]));
  CHECK(s.find("live_position")->is_coord()); KC_CHECK_BITS_EQ(s.find("live_position")->items()[3].as_real(), 0.0); KC_CHECK_BITS_EQ(s.find("live_velocity")->as_real(), 0.0); KC_CHECK_BITS_EQ(s.find("live_extruder_velocity")->as_real(), 0.0);
  const auto& st = s.find("steppers")->items(); KC_CHECK_EQ(st.size(), (size_t)4); KC_CHECK_EQ(st[0].as_str(), std::string("extruder")); KC_CHECK_EQ(st[3].as_str(), std::string("stepper_z"));
  const auto& tq = s.find("trapq")->items(); KC_CHECK_EQ(tq.size(), (size_t)2); KC_CHECK_EQ(tq[0].as_str(), std::string("extruder")); KC_CHECK_EQ(tq[1].as_str(), std::string("toolhead"));
}

KC_TEST(p4mod_report_status_before_connect) {   // :141-145: empty lists and Coord(0., 0., 0., 0.) from the constructor (builds its own fixture)
  MdFixture g(kMdMcu); auto m = md_load<PrinterMotionReport>(g, "motion_report"); StatusVal s = m->get_status(1.0);
  KC_CHECK_EQ(s.find("steppers")->items().size(), (size_t)0); KC_CHECK_EQ(s.find("trapq")->items().size(), (size_t)0); CHECK(s.find("live_position")->is_coord());
}

KC_TEST(p4mod_report_live_position_from_history) {   // :105-117, 213-216: a history move covering print_time 0.0 (start x 5 at -1.0 s, 10 mm/s, 2 s long): move_time min(2, 0 - (-1)) = 1, dist 10, pos 15, velocity 10
  MdFixture f(kMdChain, true); f.identify(); f.connect(); auto mr = f.printer->lookup_as<PrinterMotionReport>("motion_report");
  auto* tq = f.printer->lookup_as<ToolHeadImpl>("toolhead")->get_trapq(); tq->append(-1.0, 0., 2.0, 0., 5., 0., 0., 1., 0., 0., 10., 10., 0.); tq->finalize_moves(1.5, -100.0);
  StatusVal s = mr->get_status(1.0); KC_CHECK_BITS_EQ(s.find("live_position")->items()[0].as_real(), 15.0); KC_CHECK_BITS_EQ(s.find("live_position")->items()[1].as_real(), 0.0); KC_CHECK_BITS_EQ(s.find("live_velocity")->as_real(), 10.0);
}

KC_TEST(p4mod_report_status_refresh_gate) {   // :204-206: STATUS_REFRESH_TIME 0.250: before next_status_time the stored dict, at it a recomputation (print_time is 0.0 at every eventtime in file mode)
  MdFixture f(kMdChain, true); f.identify(); f.connect(); auto mr = f.printer->lookup_as<PrinterMotionReport>("motion_report");
  auto* tq = f.printer->lookup_as<ToolHeadImpl>("toolhead")->get_trapq(); tq->append(-1.0, 0., 2.0, 0., 5., 0., 0., 1., 0., 0., 10., 10., 0.); tq->finalize_moves(1.5, -100.0); mr->get_status(1.0);   // stores 15.0, next_status_time 1.25
  tq->append(-0.5, 0., 1.0, 0., 100., 0., 0., 1., 0., 0., 10., 10., 0.); tq->finalize_moves(1.5, -100.0);   // a newer history entry covering print_time 0.0: move_time min(1, 0 - (-0.5)) = 0.5, pos 100 + 10 * 0.5 = 105; trapq_extract_old walks from the newest entry, so the recomputation finds it (nothing is cleared: trapq_finalize_moves keeps the newest history entry)
  KC_CHECK_BITS_EQ(mr->get_status(1.1).find("live_position")->items()[0].as_real(), 15.0); KC_CHECK_BITS_EQ(mr->get_status(1.25).find("live_position")->items()[0].as_real(), 105.0);
}
