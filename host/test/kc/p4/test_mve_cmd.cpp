// SPDX-License-Identifier: GPL-3.0-only
// mve ME.2, ME.3, ME.5 and ME.6 (contract D9, D21; K/kinematics/extruder.py:52-65, 66-104, 106-132, 276-284): SET_PRESSURE_ADVANCE in its named form (EXTRUDER=<name>) and its default form (no EXTRUDER value: the
// active extruder's stepper), the two texts it answers, the scan-time notes of _set_pressure_advance and the parameter errors with real bounds (scenarios m22, m27, m36);
// then ACTIVATE_EXTRUDER (already active, as m37 sends it; the switch with its flush and event) and the default form on an extruder without a stepper; then SET_EXTRUDER_ROTATION_DISTANCE (report,
// set, a negative distance flipping the direction, zero and an unparsable value; m37); then SYNC_EXTRUDER_MOTION (clear, back to the extruder, invalid names, the default
// SET_PRESSURE_ADVANCE of an unsynced stepper; m37).
#include "../kctest.h"
#include "mve_testenv.h"
#include "../../../src/kc/motion/extruder_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include <cmath>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mve_cmd_pa_named_values_and_text) {   // connect state: advance 0.03, smooth 0.02, kin_flush_times {0.01}
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto th = f.th(); auto ex = f.ex(); auto es = ex->extruder_stepper();
  CHECK(ex && es); if (!ex || !es) return;
  std::string out; KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=0.04 SMOOTH_TIME=0.03", &out), std::string());
  KC_CHECK_EQ(out, std::string("// pressure_advance: 0.040000\n// pressure_advance_smooth_time: 0.030000"));
  KC_CHECK_BITS_EQ(es->pressure_advance(), 0.04); KC_CHECK_BITS_EQ(es->smooth_time(), 0.03); CHECK(th->kin_flush_times() == (std::vector<double>{0.015})); KC_CHECK_BITS_EQ(th->kin_flush_delay(), 0.015); }   // note_step_generation_scan_time(0.03 * .5, old_delay=0.02 * .5)
KC_TEST(p4mve_cmd_pa_zero_advance_quirk) {   // :66-83: a zero advance forces both smooth times to 0 for the scan time, but the stored smooth_time is the one read
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto th = f.th(); auto ex = f.ex(); auto es = ex->extruder_stepper();
  CHECK(ex && es); if (!ex || !es) return;
  std::string out; KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=0", &out), std::string());
  KC_CHECK_EQ(out, std::string("// pressure_advance: 0.000000\n// pressure_advance_smooth_time: 0.020000")); KC_CHECK_BITS_EQ(es->pressure_advance(), 0.0); KC_CHECK_BITS_EQ(es->smooth_time(), 0.02);
  CHECK(th->kin_flush_times().empty()); KC_CHECK_BITS_EQ(th->kin_flush_delay(), 0.001);   // SDS_CHECK_TIME
  KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=0.05"), std::string()); CHECK(th->kin_flush_times() == (std::vector<double>{0.01})); }   // old smooth time forced to 0 because the advance was 0
KC_TEST(p4mve_cmd_pa_unchanged_smooth_time_adds_no_scan_note) {   // the defaults are the current values
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto th = f.th(); auto ex = f.ex(); auto es = ex->extruder_stepper();
  CHECK(ex && es); if (!ex || !es) return;
  std::string out; KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=0.07", &out), std::string());
  KC_CHECK_EQ(out, std::string("// pressure_advance: 0.070000\n// pressure_advance_smooth_time: 0.020000")); CHECK(th->kin_flush_times() == (std::vector<double>{0.01}));
  KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder SMOOTH_TIME=0.02"), std::string()); CHECK(th->kin_flush_times() == (std::vector<double>{0.01})); KC_CHECK_BITS_EQ(es->pressure_advance(), 0.07); }
KC_TEST(p4mve_cmd_pa_parameter_errors) {   // gcode.py:67-72 with real bounds (minval=0., maxval=.200): "0.0" and "0.2"; m27 sends the default form
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto th = f.th(); auto ex = f.ex(); auto es = ex->extruder_stepper();
  CHECK(ex && es); if (!ex || !es) return;
  KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=-1"), std::string("Error on 'SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=-1': ADVANCE must have minimum of 0.0"));
  KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder SMOOTH_TIME=0.3"), std::string("Error on 'SET_PRESSURE_ADVANCE EXTRUDER=extruder SMOOTH_TIME=0.3': SMOOTH_TIME must have maximum of 0.2"));
  KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder SMOOTH_TIME=-0.1"), std::string("Error on 'SET_PRESSURE_ADVANCE EXTRUDER=extruder SMOOTH_TIME=-0.1': SMOOTH_TIME must have minimum of 0.0"));
  KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE ADVANCE=-1"), std::string("Error on 'SET_PRESSURE_ADVANCE ADVANCE=-1': ADVANCE must have minimum of 0.0")); KC_CHECK_BITS_EQ(es->pressure_advance(), 0.03); }   // nothing changed
KC_TEST(p4mve_cmd_pa_default_form_forwards) {   // :85-92: no EXTRUDER value, the active extruder's stepper
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto th = f.th(); auto ex = f.ex(); auto es = ex->extruder_stepper();
  CHECK(ex && es); if (!ex || !es) return;
  std::string out; KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE ADVANCE=0.05", &out), std::string()); KC_CHECK_EQ(out, std::string("// pressure_advance: 0.050000\n// pressure_advance_smooth_time: 0.020000")); KC_CHECK_BITS_EQ(es->pressure_advance(), 0.05); }
KC_TEST(p4mve_cmd_pa_nan_prints_unsigned) {   // :93-104: '-nan' passes minval and maxval (a NaN compares false) and Python's "%.6f" prints every NaN as 'nan'; C prints a sign-bit NaN as '-nan'
  // pressure_advance: 0, so connect's extruder_set_pressure_advance returns before it appends and the chelper's pa_params list keeps its single initial entry: a NaN smooth
  // time with two or more entries unlinks all but the last without freeing them (kin_extruder.c:147-155, upstream); and the NaN reaches the chelper only in the last
  // command, after that command's flush (with a NaN half smooth time a flush never meets the exit test of itersolve_generate_steps, itersolve.c:207)
  const std::string ext = "[extruder]\nsensor_type: EPCOS 100K B57560G104F\nstep_pin: PD7\ndir_pin: !PD8\nenable_pin: !PD9\nrotation_distance: 5.57\nmicrosteps: 64\nnozzle_diameter: 0.4\n"
                          "filament_diameter: 1.75\npressure_advance: 0\npressure_advance_smooth_time: 0.02\n";
  MeFixture f(kMeBody + ext, true); f.identify(); f.connect(); auto ex = f.ex(); auto es = ex->extruder_stepper();
  CHECK(ex && es); if (!ex || !es) return;
  std::string out; KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder SMOOTH_TIME=-nan", &out), std::string());   // a zero advance passes 0 to the chelper (:71-72)
  KC_CHECK_EQ(out, std::string("// pressure_advance: 0.000000\n// pressure_advance_smooth_time: nan")); CHECK(std::isnan(es->smooth_time()) && std::signbit(es->smooth_time()));   // the stored value keeps its sign, as Python's float('-nan') does
  KC_CHECK_BITS_EQ(es->pressure_advance(), 0.0);
  out.clear(); KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE EXTRUDER=extruder ADVANCE=-nan", &out), std::string());   // the stored -nan smooth time is SMOOTH_TIME's default
  KC_CHECK_EQ(out, std::string("// pressure_advance: nan\n// pressure_advance_smooth_time: nan")); CHECK(std::isnan(es->pressure_advance()) && std::signbit(es->pressure_advance()));
  CHECK(std::isnan(es->smooth_time()) && std::signbit(es->smooth_time())); }
KC_TEST(p4mve_cmd_activate_already_active) {   // :277-279
  MeFixture f(kMeBody + kMeExt + kMeExt1, true); f.identify(); f.connect();
  std::string out; const size_t n0 = f.rows().size(); KC_CHECK_EQ(me_cmd(f, "ACTIVATE_EXTRUDER EXTRUDER=extruder", &out), std::string()); KC_CHECK_EQ(out, std::string("// Extruder extruder already active"));
  for (const std::string& r : me_delta(f, n0)) CHECK(r.find("extruder:activate_extruder") == std::string::npos); }
KC_TEST(p4mve_cmd_activate_switch) {   // :280-284: text, flush, set_extruder, event
  MeFixture f(kMeBody + kMeExt + kMeExt1, true); f.identify(); f.connect();
  auto th = f.th(); auto spy = me_spy(*th); std::string out; const size_t n0 = f.rows().size(); const std::string w = me_cmd(f, "ACTIVATE_EXTRUDER EXTRUDER=extruder1", &out);
  KC_CHECK_EQ(w, std::string());   // gcm's handler, real since HO-A
  KC_CHECK_EQ(out, std::string("// Activating extruder extruder1")); KC_CHECK_EQ(th->get_extruder().get_name(), std::string("extruder1")); KC_CHECK_EQ(spy->size(), (size_t)1);   // flush_step_generation ran once
  const auto pos = th->get_position(); KC_CHECK_BITS_EQ(pos[3], 0.0); int ev = 0; for (const std::string& r : me_delta(f, n0)) if (r.find("\"event\":\"extruder:activate_extruder\"") != std::string::npos) ev++; KC_CHECK_EQ(ev, 1);
  out.clear(); me_cmd(f, "ACTIVATE_EXTRUDER EXTRUDER=extruder1", &out); KC_CHECK_EQ(out, std::string("// Extruder extruder1 already active")); }
KC_TEST(p4mve_cmd_pa_default_no_stepper) {   // :86-87: extruder1 has no stepper
  MeFixture f(kMeBody + kMeExt + kMeExt1, true); f.identify(); f.connect();
  me_cmd(f, "ACTIVATE_EXTRUDER EXTRUDER=extruder1"); KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE ADVANCE=0.05"), std::string("Active extruder does not have a stepper")); }
KC_TEST(p4mve_cmd_rotation_report) {   // :121-126: no DISTANCE reports without a flush
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return; auto& st = ex->extruder_stepper()->stepper();
  auto spy = me_spy(*f.th()); std::string out; KC_CHECK_EQ(me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder", &out), std::string());
  KC_CHECK_EQ(out, std::string("// Extruder 'extruder' rotation distance set to 5.570000")); KC_CHECK_EQ(spy->size(), (size_t)0); KC_CHECK_BITS_EQ(st.get_rotation_distance().first, 5.57); }
KC_TEST(p4mve_cmd_rotation_set) {   // :113-117: flush, set_rotation_distance, set_dir_inverted(orig)
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return; auto& st = ex->extruder_stepper()->stepper();
  auto spy = me_spy(*f.th()); std::string out; KC_CHECK_EQ(me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE=22.5", &out), std::string());
  KC_CHECK_EQ(out, std::string("// Extruder 'extruder' rotation distance set to 22.500000")); KC_CHECK_EQ(spy->size(), (size_t)1); KC_CHECK_BITS_EQ(st.get_rotation_distance().first, 22.5); }
KC_TEST(p4mve_cmd_rotation_negative_flips_direction) {   // :111-116, 122-124
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return; auto& st = ex->extruder_stepper()->stepper();
  const auto init = st.get_dir_inverted(); std::string out; KC_CHECK_EQ(me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE=-22.5", &out), std::string());
  KC_CHECK_EQ(out, std::string("// Extruder 'extruder' rotation distance set to -22.500000")); KC_CHECK_BITS_EQ(st.get_rotation_distance().first, 22.5); const auto now = st.get_dir_inverted(); CHECK(now.first == !init.second && now.second == init.second);
  out.clear(); me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE=22.5", &out); KC_CHECK_EQ(out, std::string("// Extruder 'extruder' rotation distance set to 22.500000")); CHECK(st.get_dir_inverted() == init); }
KC_TEST(p4mve_cmd_rotation_nan_prints_unsigned) {   // :106-126 without DISTANCE: a configured rotation_distance of -nan passes above=0. (a NaN compares false) and Python's "%0.6f" prints 'nan'
  // (a NaN DISTANCE never reaches the text: set_rotation_distance's get_mcu_position raises on int(nan), stepper.py)
  const std::string ext = "[extruder]\nsensor_type: EPCOS 100K B57560G104F\nstep_pin: PD7\ndir_pin: !PD8\nenable_pin: !PD9\nrotation_distance: -nan\nmicrosteps: 64\nnozzle_diameter: 0.4\n"
                          "filament_diameter: 1.75\n";
  MeFixture f(kMeBody + ext, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return;
  const double rd = ex->extruder_stepper()->stepper().get_rotation_distance().first; CHECK(std::isnan(rd) && std::signbit(rd));
  std::string out; KC_CHECK_EQ(me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder", &out), std::string());
  KC_CHECK_EQ(out, std::string("// Extruder 'extruder' rotation distance set to nan")); }
KC_TEST(p4mve_cmd_rotation_zero_and_unparsable) {   // :108-109 and gcode.py:62-66
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return; auto& st = ex->extruder_stepper()->stepper();
  KC_CHECK_EQ(me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE=0"), std::string("Rotation distance can not be zero"));
  KC_CHECK_EQ(me_cmd(f, "SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE=abc"), std::string("Error on 'SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE=abc': unable to parse abc")); KC_CHECK_BITS_EQ(st.get_rotation_distance().first, 5.57); }
KC_TEST(p4mve_cmd_sync_clear) {   // :53-58, 130-132
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return;
  auto spy = me_spy(*f.th()); std::string out; KC_CHECK_EQ(me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder MOTION_QUEUE=", &out), std::string()); KC_CHECK_EQ(out, std::string("// Extruder 'extruder' now syncing with ''"));
  CHECK(ex->extruder_stepper()->stepper().get_trapq() == nullptr); CHECK(!ex->extruder_stepper()->motion_queue().has_value()); KC_CHECK_EQ(spy->size(), (size_t)1); }
KC_TEST(p4mve_cmd_sync_to_extruder_and_status) {   // :60-65: back to the extruder's own trapq, motion_queue is the name
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return;
  me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder MOTION_QUEUE="); std::string out; KC_CHECK_EQ(me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder MOTION_QUEUE=extruder", &out), std::string());
  KC_CHECK_EQ(out, std::string("// Extruder 'extruder' now syncing with 'extruder'")); CHECK(ex->extruder_stepper()->stepper().get_trapq() == ex->get_trapq());
  StatusVal s = ex->get_status(0.0); CHECK(s.find("motion_queue") && s.find("motion_queue")->kind() == StatusVal::Kind::Str && s.find("motion_queue")->as_str() == "extruder"); }
KC_TEST(p4mve_cmd_sync_invalid_name) {   // :59-62: the flush happens first; stepper_x is not a PrinterExtruder
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return;
  auto spy = me_spy(*f.th()); KC_CHECK_EQ(me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder MOTION_QUEUE=stepper_x"), std::string("'stepper_x' is not a valid extruder."));
  KC_CHECK_EQ(me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder MOTION_QUEUE=nosuch"), std::string("'nosuch' is not a valid extruder.")); KC_CHECK_EQ(spy->size(), (size_t)2); CHECK(ex->extruder_stepper()->stepper().get_trapq() == ex->get_trapq());
  KC_CHECK_EQ(me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder"), std::string("Error on 'SYNC_EXTRUDER_MOTION EXTRUDER=extruder': missing MOTION_QUEUE")); }
KC_TEST(p4mve_cmd_pa_default_unable_to_infer) {   // :88-90: the stepper no longer follows the extruder's trapq
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return;
  me_cmd(f, "SYNC_EXTRUDER_MOTION EXTRUDER=extruder MOTION_QUEUE="); KC_CHECK_EQ(me_cmd(f, "SET_PRESSURE_ADVANCE ADVANCE=0.05"), std::string("Unable to infer active extruder stepper")); }
