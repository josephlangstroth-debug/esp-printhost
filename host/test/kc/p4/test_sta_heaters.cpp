// SPDX-License-Identifier: GPL-3.0-only
// p4sta_heaters_* (contract 4.11, 7.1; K/extras/heaters.py 104-110, 243-245, 310-312; F7 3.11 b): Heater::set_temp, PrinterHeaters::turn_off_all_heaters and the
// gcode:request_restart handler that calls it.
#include "../kctest.h"
#include "sta_testenv.h"
#include "../../../src/kc/io/heater.h"
#include "../../../src/kc/io/heaters.h"
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4sta_heaters_set_temp_stores_the_target) {   // :104-110: `degrees and (...)`, so 0 skips the range check; the bound itself is allowed
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0"); for (double d : {210.0, 270.0, 0.0}) { e->set_temp(d); KC_CHECK_BITS_EQ(e->get_status(0.0).find("target")->as_real(), d); } }
KC_TEST(p4sta_heaters_set_temp_range_error_text) {   // :105-108; %.1f shows 270.04 as 270.0; the failed call leaves the target alone
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0"); e->set_temp(100.0);
  KC_CHECK_EQ(sta_what([&] { e->set_temp(300.0); }), std::string("CommandError|Requested temperature (300.0) out of range (0.0:270.0)"));
  KC_CHECK_EQ(sta_what([&] { e->set_temp(-0.5); }), std::string("CommandError|Requested temperature (-0.5) out of range (0.0:270.0)"));
  KC_CHECK_EQ(sta_what([&] { e->set_temp(270.04); }), std::string("CommandError|Requested temperature (270.0) out of range (0.0:270.0)")); KC_CHECK_BITS_EQ(e->get_status(0.0).find("target")->as_real(), 100.0); }
KC_TEST(p4sta_heaters_turn_off_all_zeroes_every_target) {   // :310-312; the print_time argument is ignored; called through the interface class
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0"); auto b = sta_heater(r, "heater_bed", "B"); e->set_temp(200.0); b->set_temp(60.0);
  PrinterHeaters& base = *r.p().lookup_as<HeatersUnit>("heaters"); base.turn_off_all_heaters(12.5);
  KC_CHECK_BITS_EQ(e->get_status(0.0).find("target")->as_real(), 0.0); KC_CHECK_BITS_EQ(b->get_status(0.0).find("target")->as_real(), 0.0); base.turn_off_all_heaters(); }   // the default argument compiles and does not throw
KC_TEST(p4sta_heaters_request_restart_event_turns_heaters_off) {   // :243-245: the handler of gcode:request_restart (REF/m01 E row 209)
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0"); e->set_temp(215.0); EventArgs a; a.values.push_back(Value(12.5)); size_t m = r.mark();
  r.p().send_event("gcode:request_restart", a); KC_CHECK_BITS_EQ(e->get_status(0.0).find("target")->as_real(), 0.0); auto rows = r.since(m); KC_CHECK_EQ(rows.size(), (size_t)1); if (!rows.empty()) CHECK(rows[0].find("\"ev\":\"send_event\"") != std::string::npos && rows[0].find("PrinterHeaters.turn_off_all_heaters") != std::string::npos); }   // the handler writes no row of its own; the one row is the send_event row (REF/m01 e.jsonl row 209)
