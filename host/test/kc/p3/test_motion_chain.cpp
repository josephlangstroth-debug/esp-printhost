// SPDX-License-Identifier: GPL-3.0-only
// Motion N.14 (contract 6.2, D33, D41, 4.4; F2a 5.1, 5.2, 5.4, 0.15, 0.18): the owner chain's motion slice run as a whole (the sections in the order of the F2a 2 table:
// idle_timeout, skew_correction, input_shaper, force_move, exclude_object, bed_mesh, firmware_retraction, probe, printer, steppers, extruder), the nineteen rows of the
// factory table and the label table. Unit prefix motion_chain_, plus motion_factories_ and motion_labels_.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/bed_mesh_impl.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include "../../../src/kc/motion/skew_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/labels.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/module.h>
#include <algorithm>
#include <cstddef>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// the [bed_mesh] section of N.13 (the owner chain's shape, F2a 4.14)
const std::string kBedMesh =
    "[bed_mesh]\nprobe_count: 5,5\nmesh_min: 15,15\nmesh_max: 150,160\nmesh_pps: 2,2\nalgorithm: bicubic\nbicubic_tension: .2\nhorizontal_move_z: 5\nspeed: 200\n"
    "fade_start: 1.0\nfade_end: 10.0\nsplit_delta_z: 0.01\n";

// the [firmware_retraction] section of N.11
const std::string kRetraction = "[firmware_retraction]\nretract_length: 0.5\nretract_speed: 120\nunretract_extra_length: 0\nunretract_speed: 120\n";

// the motion slice of the owner chain, sections in the order of the F2a 2 table (idle_timeout precedes the loader of gcode_move, as in the owner chain)
const std::string kChain = kMcu + "[idle_timeout]\ntimeout: 7200\n[skew_correction]\n[input_shaper]\n[force_move]\nenable_force_move: True\n[exclude_object]\n" + kBedMesh +
                           kRetraction + kProbe + kPrinter + kStepperX + kStepperY + kStepperZ + kExtruder;

// the position of `text` in `list` after `from`, -1 when absent
long find_from(const std::vector<std::string>& list, const std::string& text, size_t from) {
  for (size_t i = from; i < list.size(); i++)
    if (list[i] == text) return static_cast<long>(i);
  return -1;
}

}  // namespace

KC_TEST(motion_chain_oid_map) {   // F2a 5.1 shifted by the probe's 6: construction oids probe 0 1, x 2 3 4, y 5 6 7, z 8, extruder 9; command queues 1 (probe), 2 (x), 3 (y)
  MotionFixture f(kChain, true);
  KC_CHECK_EQ(f.mcu().create_oid(), 10);
  KC_CHECK_EQ(f.mcu().alloc_command_queue(), 4);
}

KC_TEST(motion_chain_connect_handler_order) {   // F2a 5.2: the invoke rows of f.connect() filtered to the motion owners, in registration order
  MotionFixture f(kChain, true);
  f.identify();
  const size_t n0 = f.rows().size();
  f.connect();
  const std::set<std::string> motion_owners = {"MCU._connect",
                                               "PrinterSkew._handle_connect",
                                               "InputShaper.connect",
                                               "ExcludeObject._handle_connect",
                                               "BedMesh.handle_connect",
                                               "MCU_stepper._query_mcu_position",
                                               "PrinterMotionReport._connect",
                                               "ExtruderStepper._handle_connect"};
  std::vector<std::string> got;
  for (const std::string& row : evs(delta(f, n0))) {
    const std::string prefix = "invoke|klippy:connect|";
    if (row.rfind(prefix, 0) != 0) continue;
    const std::string owner = row.substr(prefix.size());
    if (motion_owners.count(owner)) got.push_back(owner);
  }
  KC_CHECK_EQ(got, (std::vector<std::string>{"MCU._connect", "PrinterSkew._handle_connect", "InputShaper.connect", "ExcludeObject._handle_connect", "BedMesh.handle_connect",
                                             "MCU_stepper._query_mcu_position", "PrinterMotionReport._connect", "MCU_stepper._query_mcu_position",
                                             "MCU_stepper._query_mcu_position", "MCU_stepper._query_mcu_position", "ExtruderStepper._handle_connect"}));
}

KC_TEST(motion_chain_config_text) {   // F2a 5.4 with this config's oids (the enable pins take their oids at connect)
  MotionFixture f(kChain, true);
  f.identify();
  f.connect();
  McuModel& m = f.mcu();
  CHECK(sent_index(m, "allocate_oids count=14") >= 0);
  const std::vector<std::string> want = {
      "config_endstop oid=0 pin=PA2 pull_up=1",
      "config_trsync oid=1",
      "config_stepper oid=2 step_pin=PE2 dir_pin=PE3 invert_step=0 step_pulse_ticks=336",
      "config_digital_out oid=10 pin=PE4 value=1 default_value=1 max_duration=0",
      "config_endstop oid=3 pin=PA0 pull_up=1",
      "config_trsync oid=4",
      "config_stepper oid=5 step_pin=PE5 dir_pin=PE6 invert_step=0 step_pulse_ticks=336",
      "config_digital_out oid=11 pin=PE7 value=1 default_value=1 max_duration=0",
      "config_endstop oid=6 pin=PA1 pull_up=1",
      "config_trsync oid=7",
      "config_stepper oid=8 step_pin=PD4 dir_pin=PD5 invert_step=0 step_pulse_ticks=336",
      "config_digital_out oid=12 pin=PD6 value=1 default_value=1 max_duration=0",
      "config_stepper oid=9 step_pin=PD7 dir_pin=PD8 invert_step=0 step_pulse_ticks=336",
      "config_digital_out oid=13 pin=PD9 value=1 default_value=1 max_duration=0"};
  int prev = sent_index(m, "allocate_oids count=14");
  for (const std::string& text : want) {
    const int at = sent_index(m, text);
    if (at < 0) printf("missing config line: %s\n", text.c_str());
    CHECK(at >= 0);
    if (at >= 0 && at <= prev) printf("out of order config line: %s (index %d after %d)\n", text.c_str(), at, prev);
    CHECK(at > prev);
    prev = at;
  }
}

KC_TEST(motion_chain_move_transform_chain) {   // F2a 0.15: gcode_move -> skew -> bed_mesh -> toolhead
  MotionFixture f(kChain, true);
  f.identify();
  f.connect();
  auto gm = std::dynamic_pointer_cast<GCodeMoveImpl>(f.printer->lookup_object("gcode_move"));
  auto skew = std::dynamic_pointer_cast<PrinterSkew>(f.printer->lookup_object("skew_correction"));
  auto bm = std::dynamic_pointer_cast<BedMesh>(f.printer->lookup_object("bed_mesh"));
  CHECK(gm != nullptr);
  CHECK(skew != nullptr);
  CHECK(bm != nullptr);
  if (!gm || !skew || !bm) return;
  CHECK(gm->move_transform() == static_cast<MoveTransform*>(skew.get()));
  CHECK(skew->next_transform() == static_cast<MoveTransform*>(bm.get()));
  const size_t n0 = f.rows().size();
  KC_CHECK_EQ(what_of([&] { f.printer->send_event("klippy:ready"); }), std::string());
  CHECK(gm->last_position() == (std::vector<double>{0., 0., 0., 0.}));
  const std::vector<std::string> e = evs(delta(f, n0));
  int gcode_ready = 0, idle_ready = 0;
  for (const std::string& row : e) {
    if (row == "invoke|klippy:ready|GCodeMove._handle_ready") gcode_ready++;
    if (row == "invoke|klippy:ready|IdleTimeout.handle_ready") idle_ready++;
  }
  KC_CHECK_EQ(gcode_ready, 1);
  KC_CHECK_EQ(idle_ready, 1);
  const long idle_at = find_from(e, "invoke|klippy:ready|IdleTimeout.handle_ready", 0);
  const long gcode_at = find_from(e, "invoke|klippy:ready|GCodeMove._handle_ready", 0);
  CHECK(idle_at >= 0 && gcode_at >= 0 && idle_at < gcode_at);   // slots 11 and 12 of [c00]: idle first
}

KC_TEST(motion_chain_status_flags) {   // F2a 0.18: which registry objects have get_status
  MotionFixture f(kChain, true);
  const char* with_status[] = {"idle_timeout", "gcode_move",    "exclude_object", "bed_mesh",    "stepper_enable", "firmware_retraction",
                               "probe",        "motion_report", "query_endstops", "manual_probe", "toolhead",       "extruder"};
  for (const char* name : with_status) {
    ModulePtr o = f.printer->lookup_object(name, nullptr);
    if (!o) printf("no registry object %s\n", name);
    CHECK(o != nullptr);
    if (o && !o->has_get_status()) printf("has_get_status is false for %s\n", name);
    CHECK(o && o->has_get_status());
  }
  const char* without_status[] = {"skew_correction", "input_shaper", "force_move", "homing"};
  for (const char* name : without_status) {
    ModulePtr o = f.printer->lookup_object(name, nullptr);
    if (!o) printf("no registry object %s\n", name);
    CHECK(o != nullptr);
    if (o && o->has_get_status()) printf("has_get_status is true for %s\n", name);
    CHECK(o && !o->has_get_status());
  }
  struct Cls { const char* name; const char* label; };
  const Cls classes[] = {{"toolhead", "ToolHead"}, {"extruder", "PrinterExtruder"}, {"probe", "PrinterProbe"}, {"skew_correction", "PrinterSkew"}, {"gcode_move", "GCodeMove"}};
  for (const Cls& c : classes) {
    ModulePtr o = f.printer->lookup_object(c.name, nullptr);
    CHECK(o != nullptr);
    if (o) KC_CHECK_EQ(std::string(o->class_label()), std::string(c.label));
  }
}

KC_TEST(motion_factories_table_rows) {   // contract 6.2: the nineteen motion modules, each with the unit text of its first class
  FactoryTable t;
  register_core_factories(t);
  register_mcu_factories(t);
  register_motion_factories(t);
  struct Row { const char* module; UnitStatus status; bool has_load_config; const char* unit; };
  const Row rows[] = {
      {"printer", UnitStatus::Implemented, false, "ToolHead"},
      {"stepper_x", UnitStatus::Implemented, false, "ToolHead"},
      {"stepper_y", UnitStatus::Implemented, false, "ToolHead"},
      {"stepper_z", UnitStatus::Implemented, false, "ToolHead"},
      {"extruder", UnitStatus::Implemented, false, "ToolHead"},
      {"stepper_enable", UnitStatus::Implemented, true, "PrinterStepperEnable"},
      {"force_move", UnitStatus::Implemented, true, "ForceMove"},
      {"motion_report", UnitStatus::Implemented, true, "PrinterMotionReport"},
      {"homing", UnitStatus::Implemented, true, "PrinterHoming"},
      {"query_endstops", UnitStatus::Implemented, true, "QueryEndstops"},
      {"probe", UnitStatus::Implemented, true, "PrinterProbe"},
      {"gcode_move", UnitStatus::Implemented, true, "GCodeMove"},
      {"idle_timeout", UnitStatus::Implemented, true, "IdleTimeout"},
      {"input_shaper", UnitStatus::Implemented, true, "InputShaper"},
      {"bed_mesh", UnitStatus::Implemented, true, "BedMesh"},
      {"skew_correction", UnitStatus::Implemented, true, "PrinterSkew"},
      {"exclude_object", UnitStatus::Implemented, true, "ExcludeObject"},
      {"firmware_retraction", UnitStatus::Implemented, true, "FirmwareRetraction"},
      {"manual_probe", UnitStatus::Stub, true, "ManualProbe"}};
  KC_CHECK_EQ(sizeof(rows) / sizeof(rows[0]), (size_t)19);
  for (const Row& r : rows) {
    const FactoryEntry* e = t.find(r.module);
    if (!e) printf("no table row %s\n", r.module);
    CHECK(e != nullptr);
    if (!e) continue;
    CHECK(e->status == r.status);
    CHECK((e->load_config != nullptr) == r.has_load_config);
    CHECK(e->load_config_prefix == nullptr);
    KC_CHECK_EQ(std::string(e->unit), std::string(r.unit));
  }
  // the core and mcu tables add no late hook
  std::vector<std::string> names;
  std::vector<int> orders;
  for (const auto& h : t.late_hooks()) { names.push_back(h.name); orders.push_back(h.order); }
  KC_CHECK_EQ(names, (std::vector<std::string>{"toolhead", "extruder"}));
  CHECK(orders == (std::vector<int>{10, 20}));
}

KC_TEST(motion_labels_cover_registrations) {   // D41: every label of the chain run's E rows is in all_labels()
  MotionFixture f(kChain, true);
  f.identify();
  f.connect();
  KC_CHECK_EQ(what_of([&] { f.printer->send_event("klippy:ready"); }), std::string());
  const std::vector<std::string> all = all_labels();
  std::set<std::string> collected;
  for (const std::string& row : f.rows()) {
    nlohmann::json j = nlohmann::json::parse(row);
    const std::string ev = member_text(j, "ev");
    if (ev == "event_handler" || ev == "invoke" || ev == "gcode_cmd" || ev == "timer") {
      const std::string owner = member_text(j, "owner");
      if (!owner.empty()) collected.insert(owner);
    } else if (ev == "load_object" || ev == "load_hit" || ev == "add_object") {
      const std::string by = member_text(j, "by");
      if (!by.empty()) collected.insert(by);
    } else if (ev == "send_event") {
      auto it = j.find("handlers");
      if (it != j.end() && it->is_array())
        for (const auto& h : *it)
          if (h.is_string()) collected.insert(h.get<std::string>());
    }
  }
  for (const std::string& label : collected) {
    const bool known = std::binary_search(all.begin(), all.end(), label);
    if (!known) printf("label not in all_labels(): %s\n", label.c_str());
    CHECK(known);
  }
  for (const char* anchor : {"ToolHead.__init__", "PrinterSkew._handle_connect", "ExtruderStepper._handle_connect", "BedMesh.handle_connect",
                             "HomingViaProbeHelper._handle_mcu_identify", "IdleTimeout.handle_ready"}) {
    const bool present = collected.count(anchor) != 0;
    if (!present) printf("anchor label not collected: %s\n", anchor);
    CHECK(present);
  }
  const size_t kFloor = 119;   // the count of the first green run: an empty or seed-only set cannot pass
  if (collected.size() < kFloor) printf("collected %zu labels\n", collected.size());
  CHECK(collected.size() >= kFloor);
}
