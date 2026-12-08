// SPDX-License-Identifier: GPL-3.0-only
// Motion N.10 (contract 4.17, 6.2; F2a 4.10, 4.20, 0.16; K/kinematics/extruder.py:9-189, 305-314, K/extras/motion_report.py:152-168): PrinterExtruder, ExtruderStepper and
// the connect handler of motion_report. Unit prefixes motion_extruder_ and motion_report_ (the connect lists); the flush test of the toolhead lives here because it needs
// PrinterMotionReport._connect.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/extruder_impl.h"
#include "../../../src/kc/motion/motion_report_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include "ph/gcode_rt/command.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

const std::string kBody = kMcu + kProbe + kPrinter + kStepperX + kStepperY + kStepperZ;
const std::string kFull = kBody + kExtruder;

std::string replace_text(std::string text, const std::string& from, const std::string& to) {
  const size_t at = text.find(from);
  if (at != std::string::npos) text.replace(at, from.size(), to);
  return text;
}

size_t index_of(const std::vector<std::string>& v, const std::string& want, size_t from = 0) {
  for (size_t i = from; i < v.size(); i++)
    if (v[i] == want) return i;
  return v.size();
}

// the E rows of a fixture built without the section loop: the loop and the late hooks of MotionFixture, run by hand after a snapshot
void run_sections(MotionFixture& f) {
  for (Config& s : f.root.get_prefix_sections(""))
    f.printer->load_object(f.root, s.get_name(), Printer::OnMissing::ReturnNull, lbl::PrinterReadConfig);
  for (const auto& hook : f.table.late_hooks()) hook.fn(*f.printer, f.root);
}

std::shared_ptr<PrinterExtruder> extruder_of(MotionFixture& f) { return f.printer->lookup_as<PrinterExtruder>("extruder"); }

// invokes `cmd` through the registry with the given parameters and returns the what() of what it throws
std::string run_command(MotionFixture& f, const std::string& cmd, const std::vector<std::pair<std::string, std::string>>& params) {
  ph::gc::ParamMap map;
  for (const auto& p : params) map.set(p.first, p.second);
  ph::gc::GCodeCommand gcmd(cmd, cmd, map, false, {});
  const ph::gc::Entry* entry = f.printer->gcode().registry().find(cmd);
  if (!entry) return "<no such command>";
  return what_of([&] { entry->fn(gcmd); });
}

}  // namespace

KC_TEST(motion_extruder_read_order_values) {   // F2a 4.10 listing T#3834-3890 (heater side: the fake's sensor_type)
  MotionFixture f(kFull, true);
  // the heater is set up FIRST; step_pin is read once with default None and once by PrinterStepper (one position); dir_pin and rotation_distance are not read by the
  // `or` test (F2a 0.16)
  KC_CHECK_EQ(acc(f, "extruder"), (std::vector<std::string>{"sensor_type='EPCOS 100K B57560G104F'", "nozzle_diameter=0.4", "filament_diameter=1.75",
      "max_extrude_cross_section=0.6400000000000001", "max_extrude_only_velocity=120.0", "max_extrude_only_accel=800.0", "max_extrude_only_distance=200.0",
      "instantaneous_corner_velocity=1.0", "step_pin='PD7'", "pressure_advance=0.03", "pressure_advance_smooth_time=0.02", "dir_pin='!PD8'",
      "rotation_distance=5.57", "microsteps=64", "full_steps_per_rotation=200", "gear_ratio=()", "enable_pin='!PD9'"}));
}

KC_TEST(motion_extruder_computed_defaults_recorded) {   // trace T#3869-3870: toolhead max_velocity 200 and max_accel 3000 times the default ratio
  MotionFixture f(kBody + replace_text(kExtruder, "max_extrude_only_velocity: 120\nmax_extrude_only_accel: 800\n", ""), true);
  const std::vector<std::string> items = acc(f, "extruder");
  CHECK(index_of(items, "max_extrude_only_velocity=53.21621607382886") < items.size());
  CHECK(index_of(items, "max_extrude_only_accel=798.2432411074329") < items.size());
  // the values are the computed defaults, in the same slots
  const size_t at = index_of(items, "max_extrude_only_velocity=53.21621607382886");
  if (at < items.size() && at + 1 < items.size()) KC_CHECK_EQ(items[at + 1], std::string("max_extrude_only_accel=798.2432411074329"));
  std::shared_ptr<PrinterExtruder> e = extruder_of(f);
  CHECK(e != nullptr);
  if (!e) return;
  KC_CHECK_BITS_EQ(e->max_e_velocity(), 53.21621607382886);
  KC_CHECK_BITS_EQ(e->max_e_accel(), 798.2432411074329);
}

KC_TEST(motion_extruder_rows) {   // F2a 4.10 listing T#3833-3904, 4.20; contract 4.10 (a second mux value adds no row)
  MotionFixture f(kFull, false);
  const size_t n0 = f.rows().size();
  run_sections(f);
  const std::vector<std::string> all = evs(delta(f, n0));
  const size_t from = index_of(all, "load_hit|heaters|PrinterExtruder.__init__");
  CHECK(from < all.size());
  KC_CHECK_EQ(std::vector<std::string>(all.begin() + static_cast<std::ptrdiff_t>(std::min(from, all.size())), all.end()),
      (std::vector<std::string>{"load_hit|heaters|PrinterExtruder.__init__", "event_handler|klippy:connect|MCU_stepper._query_mcu_position",
          "load_hit|stepper_enable|PrinterStepper", "load_hit|force_move|PrinterStepper", "load_hit|motion_report|PrinterStepper",
          "event_handler|klippy:connect|ExtruderStepper._handle_connect", "gcode_cmd|SET_PRESSURE_ADVANCE|<anon>", "gcode_cmd|SET_EXTRUDER_ROTATION_DISTANCE|<anon>",
          "gcode_cmd|SYNC_EXTRUDER_MOTION|<anon>", "gcode_cmd|M104|PrinterExtruder.cmd_M104", "gcode_cmd|M109|PrinterExtruder.cmd_M109",
          "gcode_cmd|ACTIVATE_EXTRUDER|<anon>", "add_object|extruder|add_printer_objects"}));
  // the null-factory row answered None in the section loop: no load row for the kind, while the object is in the registry
  for (const std::string& row : all) CHECK(row.rfind("load_object|extruder|", 0) != 0);
  std::shared_ptr<PrinterExtruder> e = extruder_of(f);
  CHECK(e != nullptr);
  if (!e) return;
  CHECK(e->has_get_status());
  KC_CHECK_EQ(std::string(e->class_label()), std::string("PrinterExtruder"));
  CHECK(e->extruder_stepper() != nullptr);
  if (!e->extruder_stepper()) return;
  // the extruder stepper is oid 9 (probe 0 1, x 2 3 4, y 5 6 7, z 8): the next oid is 10
  KC_CHECK_EQ(e->extruder_stepper()->stepper().oid(), 9);
  KC_CHECK_EQ(f.mcu().create_oid(), 10);
  KC_CHECK_EQ(e->extruder_stepper()->name(), std::string("extruder"));
  KC_CHECK_EQ(e->get_name(), std::string("extruder"));
  CHECK(e->get_heater() != nullptr);
  KC_CHECK_BITS_EQ(e->last_position(), 0.0);
  // both values of SET_PRESSURE_ADVANCE are registered, the bodies are shells of plan 3
  f.printer->gcode().registry().set_ready(true);
  KC_CHECK_EQ(run_command(f, "SET_PRESSURE_ADVANCE", {}), std::string("ExtruderStepper.cmd_default_SET_PRESSURE_ADVANCE: plan 3"));
  KC_CHECK_EQ(run_command(f, "SET_PRESSURE_ADVANCE", {{"EXTRUDER", "extruder"}}), std::string("ExtruderStepper.cmd_SET_PRESSURE_ADVANCE: plan 3"));
  KC_CHECK_EQ(run_command(f, "SET_EXTRUDER_ROTATION_DISTANCE", {{"EXTRUDER", "extruder"}}), std::string("ExtruderStepper.cmd_SET_E_ROTATION_DISTANCE: plan 3"));
  KC_CHECK_EQ(run_command(f, "SYNC_EXTRUDER_MOTION", {{"EXTRUDER", "extruder"}}), std::string("ExtruderStepper.cmd_SYNC_EXTRUDER_MOTION: plan 3"));
  KC_CHECK_EQ(run_command(f, "ACTIVATE_EXTRUDER", {{"EXTRUDER", "extruder"}}), std::string("PrinterExtruder.cmd_ACTIVATE_EXTRUDER: plan 3"));
  KC_CHECK_EQ(run_command(f, "M104", {}), std::string("PrinterExtruder.cmd_M104: plan 4"));
  KC_CHECK_EQ(run_command(f, "M109", {}), std::string("PrinterExtruder.cmd_M109: plan 4"));
  // the help rule (extruder.py:84, 105, 127, 275): the three mux commands and ACTIVATE_EXTRUDER pass a desc, M104 and M109 none
  const auto& reg = f.printer->gcode().registry();
  const char* const with_help[][2] = {{"SET_PRESSURE_ADVANCE", "Set pressure advance parameters"}, {"SET_EXTRUDER_ROTATION_DISTANCE", "Set extruder rotation distance"},
      {"SYNC_EXTRUDER_MOTION", "Set extruder stepper motion queue"}, {"ACTIVATE_EXTRUDER", "Change the active extruder"}};
  for (const auto& c : with_help) {
    CHECK(reg.find(c[0]) != nullptr);
    if (reg.find(c[0])) KC_CHECK_EQ(reg.find(c[0])->help.value_or("<none>"), std::string(c[1]));
  }
  for (const char* name : {"M104", "M109"}) {
    CHECK(reg.find(name) != nullptr);
    if (reg.find(name)) CHECK(!reg.find(name)->help.has_value());
  }
}

KC_TEST(motion_extruder_connect_chain) {   // F2a 4.10 state at ready; F5 C4 (b): the step generator, the scan time note and the look-ahead callback
  MotionFixture f(kFull, true);
  f.identify();
  const size_t n0 = f.rows().size();
  f.connect();
  const std::vector<std::string> rows = delta(f, n0);
  const std::vector<std::string> e = evs(rows);
  const size_t at = index_of(e, "invoke|klippy:connect|ExtruderStepper._handle_connect");
  CHECK(at < e.size());
  size_t count = 0, sync_at = e.size();
  for (size_t i = at; i < e.size(); i++)
    if (e[i] == "send_event|toolhead:sync_print_time|") { count++; sync_at = i; }
  KC_CHECK_EQ(count, (size_t)1);
  if (sync_at < rows.size()) CHECK(rows[sync_at].find("\"handlers\":[]") != std::string::npos);
  std::shared_ptr<ToolHeadImpl> th = f.printer->lookup_as<ToolHeadImpl>("toolhead");
  KC_CHECK_BITS_EQ(th->kin_flush_delay(), 0.01);   // the smooth time 0.02 times .5
  KC_CHECK_BITS_EQ(th->print_time(), 0.25);
  KC_CHECK_EQ(th->step_generator_count(), (size_t)4);
  CHECK(th->kin_flush_times() == (std::vector<double>{0.01}));
  std::shared_ptr<PrinterExtruder> ex = extruder_of(f);
  CHECK(ex != nullptr && ex->extruder_stepper() != nullptr);
  if (!ex || !ex->extruder_stepper()) return;
  KC_CHECK_BITS_EQ(ex->extruder_stepper()->pressure_advance(), 0.03);
  KC_CHECK_BITS_EQ(ex->extruder_stepper()->smooth_time(), 0.02);
}

KC_TEST(motion_extruder_connect_without_pressure_advance) {   // _set_pressure_advance with a zero advance: no scan-time note
  MotionFixture f(kBody + replace_text(kExtruder, "pressure_advance: 0.03\npressure_advance_smooth_time: 0.02\n", ""), true);
  f.identify();
  const size_t n0 = f.rows().size();
  f.connect();
  std::shared_ptr<ToolHeadImpl> th = f.printer->lookup_as<ToolHeadImpl>("toolhead");
  KC_CHECK_BITS_EQ(th->kin_flush_delay(), 0.001);
  CHECK(th->kin_flush_times().empty());
  KC_CHECK_BITS_EQ(th->print_time(), 0.25);
  size_t count = 0;
  for (const std::string& row : evs(delta(f, n0)))
    if (row == "send_event|toolhead:sync_print_time|") count++;
  KC_CHECK_EQ(count, (size_t)1);
  std::shared_ptr<PrinterExtruder> ex = extruder_of(f);
  CHECK(ex != nullptr && ex->extruder_stepper() != nullptr);
  if (!ex || !ex->extruder_stepper()) return;
  KC_CHECK_BITS_EQ(ex->extruder_stepper()->pressure_advance(), 0.0);
  KC_CHECK_BITS_EQ(ex->extruder_stepper()->smooth_time(), 0.04);   // the stored smooth time is the configured one (extruder.py:82-83)
}

KC_TEST(motion_extruder_dummy_replaced) {   // K/kinematics/extruder.py:182 set_extruder(self, 0.); the dummy stays without an [extruder] section
  {
    MotionFixture f(kBody, true);
    std::shared_ptr<ToolHeadImpl> th = f.printer->lookup_as<ToolHeadImpl>("toolhead");
    CHECK(dynamic_cast<DummyExtruder*>(&th->get_extruder()) != nullptr);
    th->get_extruder().update_move_time(1.0, 0.5);   // does nothing
    CHECK(f.printer->lookup_object("extruder", nullptr) == nullptr);
    th->flush_step_generation();
  }
  {
    MotionFixture f(kFull, true);
    std::shared_ptr<ToolHeadImpl> th = f.printer->lookup_as<ToolHeadImpl>("toolhead");
    std::shared_ptr<PrinterExtruder> ex = extruder_of(f);
    CHECK(ex != nullptr);
    if (!ex) return;
    CHECK(dynamic_cast<DummyExtruder*>(&th->get_extruder()) == nullptr);
    CHECK(dynamic_cast<PrinterExtruder*>(&th->get_extruder()) == ex.get());
    CHECK(th->get_position() == (std::vector<double>{0., 0., 0., 0.}));
    // the real extruder finalizes its own, empty trapq: no crash under the sanitizer run
    KC_CHECK_EQ(what_of([&] { th->flush_step_generation(); }), std::string());
    KC_CHECK_EQ(what_of([&] { ex->update_move_time(1.0, 0.5); }), std::string());
    CHECK(ex->get_trapq() != nullptr);
  }
}

KC_TEST(motion_report_connect_lists) {   // F2a 4.20; K/extras/motion_report.py:152-168
  MotionFixture f(kFull, true);
  std::shared_ptr<PrinterMotionReport> mr = f.printer->lookup_as<PrinterMotionReport>("motion_report");
  CHECK(mr != nullptr);
  if (!mr) return;
  CHECK(mr->steppers_sorted().empty());
  CHECK(mr->trapq_names().empty());
  const size_t mux_before = f.webhooks().muxes.size();
  f.identify();
  f.connect();
  KC_CHECK_EQ(mr->steppers_sorted(), (std::vector<std::string>{"extruder", "stepper_x", "stepper_y", "stepper_z"}));
  KC_CHECK_EQ(mr->trapq_names(), (std::vector<std::string>{"extruder", "toolhead"}));
  // the four dump_stepper entries came first, then dump_trapq for the toolhead and for the extruder, in that order
  const auto& muxes = f.webhooks().muxes;
  KC_CHECK_EQ(mux_before, (size_t)4);
  KC_CHECK_EQ(muxes.size(), (size_t)6);
  if (muxes.size() == 6) {
    for (size_t i = 0; i < 4; i++) KC_CHECK_EQ(muxes[i].path, std::string("motion_report/dump_stepper"));
    KC_CHECK_EQ(muxes[4].path + "|" + muxes[4].key + "|" + muxes[4].value, std::string("motion_report/dump_trapq|name|toolhead"));
    KC_CHECK_EQ(muxes[5].path + "|" + muxes[5].key + "|" + muxes[5].value, std::string("motion_report/dump_trapq|name|extruder"));
  }
  CHECK(!has_row(f, "dump_trapq"));   // a webhooks call leaves no E row
  KC_CHECK_EQ(f.webhooks().endpoints, (std::vector<std::string>{"query_endstops/status"}));   // the connect handler registers mux endpoints only
}

KC_TEST(motion_toolhead_flush_after_connect_sends_nothing) {   // K/toolhead.py:297-326: _advance_flush_time reaches every mcu's flush_moves; empty queues send nothing
  MotionFixture f(kMcu + "[mcu rpi]\nserial: /tmp/klipper_host_mcu\n" + kProbe + kPrinter + kStepperX + kStepperY + kStepperZ + kExtruder, true);
  f.identify();
  f.connect();
  McuModel& main_mcu = f.mcu();
  McuModel& rpi = *f.printer->lookup_as<McuModel>("mcu rpi");
  const size_t r_main = main_mcu.sink().records().size();
  const size_t r_rpi = rpi.sink().records().size();
  int calls_main = 0, calls_rpi = 0;
  main_mcu.register_flush_callback([&](double, uint64_t) { calls_main++; });
  rpi.register_flush_callback([&](double, uint64_t) { calls_rpi++; });
  std::shared_ptr<ToolHeadImpl> th = f.printer->lookup_as<ToolHeadImpl>("toolhead");
  KC_CHECK_EQ(what_of([&] { th->flush_step_generation(); th->flush_step_generation(); }), std::string());
  KC_CHECK_EQ(calls_main, 2);
  KC_CHECK_EQ(calls_rpi, 2);
  KC_CHECK_EQ(main_mcu.sink().records().size(), r_main);
  KC_CHECK_EQ(rpi.sink().records().size(), r_rpi);
}
