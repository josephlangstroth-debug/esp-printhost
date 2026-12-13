// SPDX-License-Identifier: GPL-3.0-only
// p4sta_shells_* (contract 4.11, 7.1, Q2; K/extras/tuning_tower.py 102-103, tmc.py 489-495, screws_tilt_adjust.py 46-48): TuningTower::is_active (false until
// plan 4's TUNING_TOWER) and the two plan 3 shells that stay, renumbered to plan 4 (TMCVirtualPinHelper.setup_pin, ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE).
#include "../kctest.h"
#include "sta_testenv.h"
#include <ph/kc/labels_core.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/tuning_tower.h>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4sta_shells_tuning_tower_is_active_false) {   // tuning_tower.py:102-103 `normal_transform is not None`; false until TUNING_TOWER runs (plan 4)
  StaMisc t("[printer]\n[tuning_tower]\n"); auto tt = t.p().load_as<TuningTower>(t.root.cfg, "tuning_tower", ph::kc::lbl::Anon); CHECK(tt != nullptr); if (!tt) return;
  KC_CHECK_EQ(std::string(tt->class_label()), std::string("TuningTower")); CHECK(!tt->is_active()); CHECK(!tt->has_get_status()); }
KC_TEST(p4sta_shells_tmc_virtual_pin_names_plan4) {   // tmc.py:489-495: the checks pass (diag_pin present), the homing machinery is plan 4
  StaRig r(kStaTmc); r.p().load_object(*r.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(sta_what([&] { r.p().pins().setup_pin("endstop", "tmc2209_stepper_x:virtual_endstop"); }), std::string("NotPortedError|TMCVirtualPinHelper.setup_pin: plan 4")); }
KC_TEST(p4sta_shells_screws_tilt_command_names_plan4) {   // screws_tilt_adjust.py:46-48 needs the probe helper session (plan 4)
  const std::string cfg = "[screws_tilt_adjust]\nscrew1: 10,20\nscrew2: 30,40\nscrew3: 50,60\nscrew_thread: CCW-M4\nhorizontal_move_z: 10\nspeed: 200\n"; StaMisc t(cfg); t.load("screws_tilt_adjust");
  t.p().gcode().registry().set_ready(true); const ph::gc::Entry* e = t.p().gcode().registry().find("SCREWS_TILT_CALCULATE"); CHECK(e != nullptr); if (!e) return;
  ph::gc::GCodeCommand g("SCREWS_TILT_CALCULATE", "SCREWS_TILT_CALCULATE", {}, false, {}); KC_CHECK_EQ(sta_what([&] { e->fn(g); }), std::string("NotPortedError|ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE: plan 4")); }
KC_TEST(p4sta_shells_screws_default_name_nan_prints_nan) {   // screws_tilt_adjust.py:22-23 (final review): the default of screwN_name is "screw at %.3f,%.3f" % coord and lands in the access
  // tracker (configfile's settings); "-nan" passes getfloatlist, and CPython's %.3f prints every NaN as "nan", the sign bit included
  const std::string cfg = "[screws_tilt_adjust]\nscrew1: -nan,-nan\nscrew2: nan,40\nscrew3: 50,-nan\n"; StaMisc t(cfg); t.load("screws_tilt_adjust");
  std::vector<std::string> names;
  for (const auto& it : t.root.cf->tracker().items()) { const std::string& opt = it.first.second; if (opt.size() > 5 && opt.compare(opt.size() - 5, 5, "_name") == 0) names.push_back(as_str(it.second)); }
  KC_CHECK_EQ(names, (std::vector<std::string>{"screw at nan,nan", "screw at nan,40.000", "screw at 50.000,nan"})); }
