// SPDX-License-Identifier: GPL-3.0-only
// Motion N.8 and N.9 (contract 6.2, 4.1, 4.17; F2a 4.9, 4.10, 5.5, 5.6; K/toolhead.py:211-295, 458-459, 615-618, 676-678, K/kinematics/cartesian.py:11-51,
// K/extras/probe.py:196-200): the ToolHead constructor, CartKinematics, DummyExtruder and the null-factory rows. Unit prefix motion_toolhead_; the identify test
// of the probe lives here because it needs the toolhead.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/probe_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include "ph/gcode_rt/command.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// the owner chain's motion side as the fixture reads it: idle_timeout preloaded by its section (so it is a hit for ToolHead), then probe, printer, the three steppers
const std::string kSections = "[idle_timeout]\n" + kProbe + kPrinter + kStepperX + kStepperY + kStepperZ;

std::string replace_text(std::string text, const std::string& from, const std::string& to) {
  const size_t at = text.find(from);
  if (at != std::string::npos) text.replace(at, from.size(), to);
  return text;
}

// the class of the exception that fn throws and its text, "" when none
std::string kind_and_what(const std::function<void()>& fn) {
  try { fn(); }
  catch (const ConfigError& e) { return std::string("ConfigError|") + e.what(); }
  catch (const PinError& e) { return std::string("PinError|") + e.what(); }
  catch (const NotPortedError& e) { return std::string("NotPortedError|") + e.what(); }
  catch (const StepperError& e) { return std::string("StepperError|") + e.what(); }
  catch (const std::exception& e) { return std::string("other|") + e.what(); }
  return std::string();
}

std::shared_ptr<ToolHeadImpl> toolhead_of(MotionFixture& f) { return f.printer->lookup_as<ToolHeadImpl>("toolhead"); }

// the sixteen commands of gcode_move.py:26-38 (command, owner) in registration order
const char* const kGcodeMoveCmds[][2] = {{"G1", "GCodeMove.cmd_G1"}, {"G20", "GCodeMove.cmd_G20"}, {"G21", "GCodeMove.cmd_G21"}, {"M82", "GCodeMove.cmd_M82"},
    {"M83", "GCodeMove.cmd_M83"}, {"G90", "GCodeMove.cmd_G90"}, {"G91", "GCodeMove.cmd_G91"}, {"G92", "GCodeMove.cmd_G92"}, {"M220", "GCodeMove.cmd_M220"},
    {"M221", "GCodeMove.cmd_M221"}, {"SET_GCODE_OFFSET", "GCodeMove.cmd_SET_GCODE_OFFSET"}, {"SAVE_GCODE_STATE", "GCodeMove.cmd_SAVE_GCODE_STATE"},
    {"RESTORE_GCODE_STATE", "GCodeMove.cmd_RESTORE_GCODE_STATE"}, {"G0", "GCodeMove.cmd_G1"}, {"M114", "GCodeMove.cmd_M114"},
    {"GET_POSITION", "GCodeMove.cmd_GET_POSITION"}};

size_t index_of(const std::vector<std::string>& v, const std::string& want, size_t from = 0) {
  for (size_t i = from; i < v.size(); i++)
    if (v[i] == want) return i;
  return v.size();
}

}  // namespace

KC_TEST(motion_toolhead_read_order_values) {   // F2a 4.9 listing T#3676-3682 and 4.10 T#3799-3802: the z-limit reads come AFTER the three rails
  MotionFixture f(kMcu + kSections, true);
  KC_CHECK_EQ(acc(f, "printer"), (std::vector<std::string>{"max_velocity=200.0", "max_accel=3000.0", "minimum_cruise_ratio=0.5", "square_corner_velocity=5.0",
      "kinematics='cartesian'", "max_z_velocity=15.0", "max_z_accel=200.0"}));
  // the flat order of the first appearance of the four sections
  std::vector<std::string> flat = acc_flat(f), order;
  size_t last_z = 0, z_velocity = flat.size();
  for (size_t i = 0; i < flat.size(); i++) {
    const std::string sec = flat[i].substr(0, flat[i].find('.'));
    if (sec != "printer" && sec != "stepper_x" && sec != "stepper_y" && sec != "stepper_z") continue;
    if (std::find(order.begin(), order.end(), sec) == order.end()) order.push_back(sec);
    if (sec == "stepper_z") last_z = i;
    if (flat[i] == "printer.max_z_velocity=15.0") z_velocity = i;
  }
  KC_CHECK_EQ(order, (std::vector<std::string>{"printer", "stepper_x", "stepper_y", "stepper_z"}));
  CHECK(z_velocity > last_z);
  // the kinematics read comes before the first read of the x rail
  size_t first_x = flat.size();
  for (size_t i = 0; i < flat.size() && first_x == flat.size(); i++)
    if (flat[i].rfind("stepper_x.", 0) == 0) first_x = i;
  CHECK(index_of(flat, "printer.kinematics='cartesian'") < first_x);
}

KC_TEST(motion_toolhead_constructor_rows) {   // F2a 4.9 listings; hits and real loads follow the fixture (idle_timeout preloaded by its section, gcode_move and homing not)
  MotionFixture f(kMcu + kSections, true);
  CHECK(has_row(f, "0x1.1c37937e08000p+53"));   // the flush timer's wake is NEVER
  const std::vector<std::string> rows = evs(f.rows());
  const size_t timer = index_of(rows, "timer|register|ToolHead._flush_handler");
  const size_t g4 = index_of(rows, "gcode_cmd|G4|ToolHead.cmd_G4");
  const size_t motor_off = index_of(rows, "event_handler|stepper_enable:motor_off|CartKinematics._motor_off");
  CHECK(timer < rows.size());
  CHECK(g4 < rows.size());
  CHECK(motor_off < rows.size());
  // the rails sit between the timer and the commands; the motor_off handler is registered once, right after the z rail and before G4
  if (timer < motor_off && motor_off + 1 == g4) {
    KC_CHECK_EQ(rows[timer + 1], std::string("event_handler|klippy:connect|MCU_stepper._query_mcu_position"));
    size_t steppers = 0;
    for (size_t i = timer; i < motor_off; i++)
      if (rows[i] == "event_handler|klippy:connect|MCU_stepper._query_mcu_position") steppers++;
    KC_CHECK_EQ(steppers, (size_t)3);
  } else {
    CHECK(false);
  }
  KC_CHECK_EQ(index_of(rows, "event_handler|stepper_enable:motor_off|CartKinematics._motor_off", motor_off + 1), rows.size());
  std::vector<std::string> want = {"gcode_cmd|G4|ToolHead.cmd_G4", "gcode_cmd|M400|ToolHead.cmd_M400",
      "gcode_cmd|SET_VELOCITY_LIMIT|ToolHead.cmd_SET_VELOCITY_LIMIT", "gcode_cmd|M204|ToolHead.cmd_M204", "event_handler|klippy:shutdown|ToolHead._handle_shutdown",
      "load_object|gcode_move|ToolHead.__init__", "event_handler|klippy:ready|GCodeMove._handle_ready", "event_handler|klippy:shutdown|GCodeMove._handle_shutdown",
      "event_handler|toolhead:set_position|GCodeMove.reset_last_position", "event_handler|toolhead:manual_move|GCodeMove.reset_last_position",
      "event_handler|gcode:command_error|GCodeMove.reset_last_position", "event_handler|extruder:activate_extruder|GCodeMove._handle_activate_extruder",
      "event_handler|homing:home_rails_end|GCodeMove._handle_home_rails_end"};
  for (const auto& c : kGcodeMoveCmds) want.push_back(std::string("gcode_cmd|") + c[0] + "|" + c[1]);
  const std::vector<std::string> rest = {"load_object|homing|ToolHead.__init__", "gcode_cmd|G28|PrinterHoming.cmd_G28", "load_hit|idle_timeout|ToolHead.__init__",
      "load_object|statistics|ToolHead.__init__", "load_object|manual_probe|ToolHead.__init__", "load_hit|gcode_move|ManualProbe.__init__",
      "gcode_cmd|MANUAL_PROBE|ManualProbe.cmd_MANUAL_PROBE", "load_object|tuning_tower|ToolHead.__init__", "add_object|toolhead|add_printer_objects"};
  want.insert(want.end(), rest.begin(), rest.end());
  KC_CHECK_EQ(std::vector<std::string>(rows.begin() + static_cast<std::ptrdiff_t>(std::min(g4, rows.size())), rows.end()), want);
  // the null-factory kinds produce no row (D33: load_object answers None and the load row is dropped)
  for (const char* kind : {"printer", "stepper_x", "stepper_y", "stepper_z"})
    for (const char* ev : {"load_object|", "load_hit|"}) KC_CHECK_EQ(index_of(rows, std::string(ev) + kind + "|Printer._read_config"), rows.size());
}

KC_TEST(motion_toolhead_oids_and_all_mcus) {   // F2a 5.1 shifted by the probe's 6; K/klippy.py:81-89
  {
    MotionFixture f(kMcu + kSections, true);
    // probe 0 and 1, x 2 3 4, y 5 6 7, z 8; command queues 1 (probe), 2 (x), 3 (y)
    KC_CHECK_EQ(f.mcu().create_oid(), 9);
    KC_CHECK_EQ(f.mcu().alloc_command_queue(), (uint32_t)4);
    std::shared_ptr<ToolHeadImpl> th = toolhead_of(f);
    KC_CHECK_EQ(th->all_mcus().size(), (size_t)1);
    KC_CHECK_EQ(th->step_generator_count(), (size_t)3);
  }
  {
    MotionFixture f(kMcu + "[mcu rpi]\nserial: /dev/null\n" + kSections, true);
    std::vector<std::string> names;
    for (McuModel* m : toolhead_of(f)->all_mcus()) names.push_back(m->name());
    KC_CHECK_EQ(names, (std::vector<std::string>{"mcu", "rpi"}));
  }
}

KC_TEST(motion_toolhead_kinematics_wrap) {   // contract 4.1; K/toolhead.py:270-281
  // an unknown kinematics name and an error that is neither ConfigError nor PinError become the wrap's ConfigError
  KC_CHECK_EQ(kind_and_what([&] { MotionFixture f(kMcu + replace_text(kSections, "kinematics: cartesian", "kinematics: corexy"), true); }),
              std::string("ConfigError|Error loading kinematics 'corexy'"));
  KC_CHECK_EQ(kind_and_what([&] { MotionFixture f(kMcu + kSections + "[stepper_x1]\nstep_pin: PE8\ndir_pin: PE9\nrotation_distance: 40\nmicrosteps: 64\nendstop_pin: PA0\n", true); }),
              std::string("ConfigError|Error loading kinematics 'cartesian'"));
  // a ConfigError keeps its own text, a PinError stays a PinError
  KC_CHECK_EQ(kind_and_what([&] { MotionFixture f(kMcu + replace_text(kSections, "position_endstop: 0\nposition_min: 0\nposition_max: 180\nhoming_speed: 50\n[stepper_y]",
                                                                      "position_endstop: 200\nposition_min: 0\nposition_max: 180\nhoming_speed: 50\n[stepper_y]"), true); }),
              std::string("ConfigError|position_endstop in section 'stepper_x' must be between position_min and position_max"));
  KC_CHECK_EQ(kind_and_what([&] { MotionFixture f(kMcu + replace_text(kSections, "[stepper_y]\nstep_pin: PE5", "[stepper_y]\nstep_pin: PE2"), true); }),
              std::string("PinError|pin PE2 used multiple times in config"));
  // a dual carriage is not built: it stays visible as a shell of plan 3
  KC_CHECK_EQ(kind_and_what([&] { MotionFixture f(kMcu + kSections + "[dual_carriage]\naxis: x\n", true); }), std::string("NotPortedError|CartKinematics.__init__: plan 3"));
}

KC_TEST(motion_toolhead_state_and_shells) {   // F2a 4.9 state dump; K/toolhead.py:224-232, 615-618
  {
    MotionFixture f(kMcu + kSections, true);
    std::shared_ptr<ToolHeadImpl> th = toolhead_of(f);
    CHECK(th != nullptr);
    if (!th) return;
    KC_CHECK_BITS_EQ(th->max_velocity(), 200.0);
    KC_CHECK_BITS_EQ(th->max_accel(), 3000.0);
    KC_CHECK_BITS_EQ(th->square_corner_velocity(), 5.0);
    KC_CHECK_BITS_EQ(th->junction_deviation(), 0.0034517796864424596);
    KC_CHECK_BITS_EQ(th->max_accel_to_decel(), 1500.0);
    KC_CHECK_BITS_EQ(th->min_cruise_ratio(), 0.5);
    KC_CHECK_BITS_EQ(th->kin_flush_delay(), 0.001);
    CHECK(th->kin_flush_times().empty());
    CHECK(!th->can_pause());
    KC_CHECK_BITS_EQ(th->print_time(), 0.0);
    KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime"));
    KC_CHECK_EQ(th->step_generator_count(), (size_t)3);
    CHECK(th->get_position() == (std::vector<double>{0., 0., 0., 0.}));
    KC_CHECK_BITS_EQ(th->lookahead().junction_flush(), 2.0);   // set_flush_time(BUFFER_TIME_HIGH) in the constructor (toolhead.py:214-215)
    CHECK(th->has_get_status());
    KC_CHECK_EQ(std::string(th->class_label()), std::string("ToolHead"));
    KC_CHECK_BITS_EQ(th->get_max_velocity().first, 200.0);
    KC_CHECK_BITS_EQ(th->get_max_velocity().second, 3000.0);
    CHECK(th->get_trapq() != nullptr);
    // the kinematics: three rails, three steppers, the axis limits
    CartKinematics& kin = th->get_kinematics();
    KC_CHECK_EQ(kin.rails().size(), (size_t)3);
    KC_CHECK_EQ(kin.get_steppers().size(), (size_t)3);
    CHECK(kin.axes_min() == (std::vector<double>{0., 0., -5., 0.}));
    CHECK(kin.axes_max() == (std::vector<double>{180., 180., 180., 0.}));
    // the dummy extruder is in place and set_extruder stores another one and the extrude position (toolhead.py:503-505)
    DummyExtruder* dummy = dynamic_cast<DummyExtruder*>(&th->get_extruder());
    CHECK(dummy != nullptr);
    DummyExtruder other;
    th->set_extruder(other, 7.5);
    CHECK(&th->get_extruder() == &other);
    CHECK(th->get_position() == (std::vector<double>{0., 0., 0., 7.5}));
    th->set_extruder(*dummy, 0.);
    // the shells
    KC_CHECK_EQ(what_of([&] { th->move({0., 0., 0., 0.}, 1.0); }), std::string());   // a zero move is a no-op (toolhead.py:473-474)
    f.printer->gcode().registry().set_ready(true);
    const auto& reg = f.printer->gcode().registry();
    ph::gc::GCodeCommand cmd("G4", "G4", ph::gc::ParamMap(), false, {});
    CHECK(reg.find("G4") != nullptr);
    if (reg.find("G4")) KC_CHECK_EQ(what_of([&] { reg.find("G4")->fn(cmd); }), std::string("ToolHead.cmd_G4: plan 3"));
    // the help rule: only SET_VELOCITY_LIMIT passes a desc (toolhead.py:285, 626)
    for (const char* name : {"G4", "M400", "SET_VELOCITY_LIMIT", "M204"}) CHECK(reg.find(name) != nullptr);
    if (reg.find("G4") && reg.find("M400") && reg.find("M204") && reg.find("SET_VELOCITY_LIMIT")) {
      CHECK(!reg.find("G4")->help.has_value());
      CHECK(!reg.find("M400")->help.has_value());
      CHECK(!reg.find("M204")->help.has_value());
      KC_CHECK_EQ(reg.find("SET_VELOCITY_LIMIT")->help.value_or("<none>"), std::string("Set printer velocity limits"));
    }
  }
  {
    // max_accel_to_decel stands in for the absent minimum_cruise_ratio and is deprecated (toolhead.py:224-231)
    MotionFixture f(kMcu + replace_text(kSections, "minimum_cruise_ratio: 0.5\n", "max_accel_to_decel: 1500\n"), true);
    std::shared_ptr<ToolHeadImpl> th = toolhead_of(f);
    KC_CHECK_BITS_EQ(th->min_cruise_ratio(), 0.5);
    KC_CHECK_BITS_EQ(th->max_accel_to_decel(), 1500.0);
    bool found = false;
    for (const auto& w : f.cf->deprecations().status_warnings())
      if (w.message == "Option 'max_accel_to_decel' in section 'printer' is deprecated.") found = true;
    CHECK(found);
    // the second read records the computed default at the place of the first
    const std::vector<std::string> items = acc(f, "printer");
    CHECK(items.size() >= 4);
    if (items.size() >= 4) {
      KC_CHECK_EQ(items[2], std::string("max_accel_to_decel=1500.0"));
      KC_CHECK_EQ(items[3], std::string("minimum_cruise_ratio=0.5"));
    }
  }
  {
    MotionFixture f(kMcu + replace_text(kSections, "minimum_cruise_ratio: 0.5\n", "max_accel_to_decel: 4000\n"), true);
    KC_CHECK_BITS_EQ(toolhead_of(f)->min_cruise_ratio(), 0.0);   // min(1., 4000 / 3000) = 1.
  }
}

KC_TEST(motion_probe_identify_adds_z_stepper) {   // K/extras/probe.py:196-200, F2a 0.5: the Z rail added its stepper already; the handler adds it again without a duplicate
  MotionFixture f(kMcu + kSections, true);
  std::shared_ptr<PrinterProbe> probe = std::dynamic_pointer_cast<PrinterProbe>(f.printer->lookup_object("probe"));
  CHECK(probe != nullptr);
  if (!probe) return;
  CHECK(probe->mcu_probe()->get_steppers().size() == 1);
  f.identify();
  std::vector<McuStepper*> steppers = probe->mcu_probe()->get_steppers();
  KC_CHECK_EQ(steppers.size(), (size_t)1);
  if (steppers.size() == 1) KC_CHECK_EQ(steppers[0]->get_name(), std::string("stepper_z"));
}

KC_TEST(motion_toolhead_flush_step_generation) {   // K/toolhead.py:374-377, 297-326 on a fresh toolhead (print_time 0, kin_flush_delay 0.001)
  MotionFixture f(kMcu + kSections, true);
  std::shared_ptr<ToolHeadImpl> th = toolhead_of(f);
  CHECK(th != nullptr);
  if (!th) return;
  std::vector<double> got;
  th->register_step_generator([&](double t) { got.push_back(t); });
  KC_CHECK_EQ(th->step_generator_count(), (size_t)4);
  const size_t n0 = f.rows().size();
  th->flush_step_generation();
  // sg_flush_time = max(min(0 + 0.050, 0 - 0.001), 0) = 0 (the three kinematics generators ran before the extra one)
  KC_CHECK_EQ(got.size(), (size_t)1);
  if (got.size() == 1) KC_CHECK_BITS_EQ(got[0], 0.0);
  KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime"));
  KC_CHECK_BITS_EQ(th->lookahead().junction_flush(), 2.0);
  KC_CHECK_BITS_EQ(th->print_time(), 0.0);
  CHECK(delta(f, n0).empty());
}

KC_TEST(motion_toolhead_scan_time_and_lookahead_callback) {   // the chain of ExtruderStepper._handle_connect, F5 C4 (b); K/toolhead.py:327-336, 378-384, 592-605
  MotionFixture f(kMcu + kSections, true);
  std::shared_ptr<ToolHeadImpl> th = toolhead_of(f);
  CHECK(th != nullptr);
  if (!th) return;
  const size_t n0 = f.rows().size();
  th->note_step_generation_scan_time(0.01, 0.);
  KC_CHECK_BITS_EQ(th->kin_flush_delay(), 0.01);
  CHECK(th->kin_flush_times() == (std::vector<double>{0.01}));
  double seen = -1.;
  th->register_lookahead_callback([&](double t) { seen = t; });
  // _calc_print_time: max(0 + .250, max(0 + .100, 0) + .01)
  KC_CHECK_BITS_EQ(seen, 0.25);
  KC_CHECK_BITS_EQ(th->print_time(), 0.25);
  const std::vector<std::string> rows = delta(f, n0);
  const std::vector<std::string> e = evs(rows);
  size_t count = 0, at = e.size();
  for (size_t i = 0; i < e.size(); i++)
    if (e[i] == "send_event|toolhead:sync_print_time|") { count++; at = i; }
  KC_CHECK_EQ(count, (size_t)1);
  if (at < rows.size()) CHECK(rows[at].find("\"handlers\":[]") != std::string::npos);
}

KC_TEST(motion_toolhead_repeat_get_last_move_time) {   // K/toolhead.py:378-384, 327-336, 592-599
  MotionFixture f(kMcu + kSections, true);
  std::shared_ptr<ToolHeadImpl> th = toolhead_of(f);
  CHECK(th != nullptr);
  if (!th) return;
  th->note_step_generation_scan_time(0.01, 0.);
  th->register_lookahead_callback([](double) {});
  const size_t n0 = f.rows().size();
  KC_CHECK_BITS_EQ(th->get_last_move_time(), 0.25);
  // min_print_time is not above print_time: no second sync row
  for (const std::string& row : delta(f, n0)) CHECK(row.find("toolhead:sync_print_time") == std::string::npos);
  th->note_step_generation_scan_time(0.02, 0.01);
  CHECK(th->kin_flush_times() == (std::vector<double>{0.02}));
  KC_CHECK_BITS_EQ(th->kin_flush_delay(), 0.02);
}
