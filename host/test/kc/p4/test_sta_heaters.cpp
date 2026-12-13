// SPDX-License-Identifier: GPL-3.0-only
// p4sta_heaters_* (contract 4.2, 4.11, 7.1, 7.3; K/extras/heaters.py 104-110, 243-245, 306-312; F7 3.11 b): Heater::set_temp, PrinterHeaters::turn_off_all_heaters, the
// gcode:request_restart handler that calls it and PrinterHeaters::get_status.
#include "../kctest.h"
#include "sta_testenv.h"
#include "../../../src/kc/io/heater.h"
#include "../../../src/kc/io/heaters.h"
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
#include <cmath>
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
KC_TEST(p4sta_heaters_set_temp_range_error_text_is_never_cut) {   // :105-108 (final review): Python's %-format has no length limit; %.1f of 1e300 is 303 characters (the exact decimal), the text 352
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0");
  const std::string big = "1000000000000000052504760255204420248704468581108159154915854115511802457988908195786371375080447864043704443832883878176942523235360430575644792184786706982848387200926575803737830233794788090059368953234970799945081119038967640880074652742780142494579258788820056842838115669472196386865459400540160.0";
  KC_CHECK_EQ(big.size(), (size_t)303);
  KC_CHECK_EQ(sta_what([&] { e->set_temp(1e300); }), "CommandError|Requested temperature (" + big + ") out of range (0.0:270.0)");
  KC_CHECK_EQ(sta_what([&] { e->set_temp(-1e300); }), "CommandError|Requested temperature (-" + big + ") out of range (0.0:270.0)"); KC_CHECK_BITS_EQ(e->get_status(0.0).find("target")->as_real(), 0.0); }
KC_TEST(p4sta_heaters_set_temp_range_error_nan_bound_prints_nan) {   // :105-108 (final review): "-nan" passes minval and above (the comparisons are false); CPython's %.1f prints every NaN as "nan", the sign bit included
  const std::string head = kStaMcu + "[extruder]\nheater_pin: PD7\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\ncontrol: pid\npid_Kp: 22.2\npid_Ki: 1.08\npid_Kd: 114\n";
  { StaRig r(head + "min_temp: -nan\nmax_temp: 270\n"); auto e = sta_heater(r, "extruder", "T0"); CHECK(std::isnan(e->min_temp()) && std::signbit(e->min_temp()));
    KC_CHECK_EQ(sta_what([&] { e->set_temp(300.0); }), std::string("CommandError|Requested temperature (300.0) out of range (nan:270.0)")); }
  { StaRig r(head + "min_temp: 0\nmax_temp: -nan\n"); auto e = sta_heater(r, "extruder", "T0"); CHECK(std::isnan(e->max_temp()) && std::signbit(e->max_temp()));
    KC_CHECK_EQ(sta_what([&] { e->set_temp(-5.0); }), std::string("CommandError|Requested temperature (-5.0) out of range (0.0:nan)")); }
  { StaRig r(head + "min_temp: nan\nmax_temp: 270\n"); auto e = sta_heater(r, "extruder", "T0");
    KC_CHECK_EQ(sta_what([&] { e->set_temp(300.0); }), std::string("CommandError|Requested temperature (300.0) out of range (nan:270.0)")); } }
KC_TEST(p4sta_heaters_turn_off_all_zeroes_every_target) {   // :310-312; the print_time argument is ignored; called through the interface class
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0"); auto b = sta_heater(r, "heater_bed", "B"); e->set_temp(200.0); b->set_temp(60.0);
  PrinterHeaters& base = *r.p().lookup_as<HeatersUnit>("heaters"); base.turn_off_all_heaters(12.5);
  KC_CHECK_BITS_EQ(e->get_status(0.0).find("target")->as_real(), 0.0); KC_CHECK_BITS_EQ(b->get_status(0.0).find("target")->as_real(), 0.0); base.turn_off_all_heaters(); }   // the default argument compiles and does not throw
KC_TEST(p4sta_heaters_request_restart_event_turns_heaters_off) {   // :243-245: the handler of gcode:request_restart (REF/m01 E row 209)
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0"); e->set_temp(215.0); EventArgs a; a.values.push_back(Value(12.5)); size_t m = r.mark();
  r.p().send_event("gcode:request_restart", a); KC_CHECK_BITS_EQ(e->get_status(0.0).find("target")->as_real(), 0.0); auto rows = r.since(m); KC_CHECK_EQ(rows.size(), (size_t)1); if (!rows.empty()) CHECK(rows[0].find("\"ev\":\"send_event\"") != std::string::npos && rows[0].find("PrinterHeaters.turn_off_all_heaters") != std::string::npos); }   // the handler writes no row of its own; the one row is the send_event row (REF/m01 e.jsonl row 209)
KC_TEST(p4sta_heaters_status_empty_lists_in_key_order) {   // REF/m01: available_monitors is [], a List, not None
  StaRig r(kStaBed); auto hs = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); StatusVal s = hs->get_status(0.0);
  const std::vector<std::string> want = {"available_heaters", "available_sensors", "available_monitors"}; KC_CHECK_EQ(s.entries().size(), want.size());
  for (size_t i = 0; i < want.size() && i < s.entries().size(); i++) { KC_CHECK_EQ(s.entries()[i].first, want[i]); CHECK(s.entries()[i].second.kind() == StatusVal::Kind::List); KC_CHECK_EQ(s.entries()[i].second.items().size(), (size_t)0); } }
KC_TEST(p4sta_heaters_status_lists_hold_section_names_in_registration_order) {   // setup_heater appends the section name to heaters and sensors (:268-278, 294-303); register_monitor to monitors (:304)
  StaRig r(kStaBed); auto e = sta_heater(r, "extruder", "T0"); auto b = sta_heater(r, "heater_bed", "B"); auto hs = r.p().lookup_as<HeatersUnit>("heaters"); hs->register_monitor(r.sec("heater_bed"));
  StatusVal s = hs->get_status(0.0); auto names = [&](const char* k) { std::vector<std::string> v; for (const StatusVal& x : s.find(k)->items()) { CHECK(x.kind() == StatusVal::Kind::Str); v.push_back(x.as_str()); } return v; };
  KC_CHECK_EQ(names("available_heaters"), (std::vector<std::string>{"extruder", "heater_bed"})); KC_CHECK_EQ(names("available_sensors"), (std::vector<std::string>{"extruder", "heater_bed"})); KC_CHECK_EQ(names("available_monitors"), (std::vector<std::string>{"heater_bed"})); }
KC_TEST(p4sta_heaters_status_through_the_registry_object) {   // the S writer's route (contract 4.3): ModuleRegistry::get("heaters")->get_status
  StaRig r(kStaBed); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); sta_heater(r, "extruder", "T0"); ModulePtr m = r.p().registry().get("heaters"); CHECK(m && m->has_get_status());
  if (m) KC_CHECK_EQ(m->get_status(0.0).find("available_heaters")->items().size(), (size_t)1); }
