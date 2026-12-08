// SPDX-License-Identifier: GPL-3.0-only
// Motion N.7 (contract 6.2; F2a 4.11, 4.12, 4.21; K/extras/gcode_move.py:9-111, idle_timeout.py:19-43, manual_probe.py:9-62): the gcode_move, manual_probe and
// idle_timeout units. Unit prefixes motion_gcode_move_, motion_manual_probe_ and motion_idle_timeout_.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include "../../../src/kc/motion/idle_timeout_impl.h"
#include "../../../src/kc/motion/manual_probe_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/units/toolhead.h>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace ph::kc;

namespace {

// a move transform that stands at a fixed position
struct FakeTransform : MoveTransform {
  explicit FakeTransform(std::vector<double> pos) : pos_(std::move(pos)) {}
  std::vector<double> get_position() override { return pos_; }
  void move(const std::vector<double>&, double) override {}
  std::vector<double> pos_;
};

// the registered toolhead of a test: a ToolHead that is also a MoveTransform (the shape of the real class)
struct FakeToolHead : ToolHead, MoveTransform {
  const char* class_label() const override { return ToolHead::kLabel; }
  void flush_step_generation() override {}
  void note_step_generation_scan_time(double, double) override {}
  double get_last_move_time() override { return 0.; }
  void register_lookahead_callback(std::function<void(double)>) override {}
  void register_step_generator(std::function<void(double)> ) override {}
  std::vector<double> get_position() override { return {5., 6., 7., 8.}; }
  void move(const std::vector<double>&, double) override {}
};

std::shared_ptr<GCodeMoveImpl> load_gcode_move(MotionFixture& f) {
  ModulePtr m = f.printer->load_object(f.root, "gcode_move", Printer::OnMissing::Raise, lbl::PrinterReadConfig);
  return std::dynamic_pointer_cast<GCodeMoveImpl>(m);
}

std::shared_ptr<ManualProbe> load_manual_probe(MotionFixture& f) {
  ModulePtr m = f.printer->load_object(f.root, "manual_probe", Printer::OnMissing::Raise, lbl::PrinterReadConfig);
  return std::dynamic_pointer_cast<ManualProbe>(m);
}

std::shared_ptr<IdleTimeout> load_idle_timeout(MotionFixture& f) {
  ModulePtr m = f.printer->load_object(f.root, "idle_timeout", Printer::OnMissing::Raise, lbl::PrinterReadConfig);
  return std::dynamic_pointer_cast<IdleTimeout>(m);
}

std::shared_ptr<FakeToolHead> add_toolhead(MotionFixture& f) {
  auto th = std::make_shared<FakeToolHead>();
  f.printer->add_object("toolhead", th, lbl::AddPrinterObjects);
  return th;
}

// the sixteen commands of K/extras/gcode_move.py:26-38 in registration order: the command, the label text of its owner, its description ("" for none)
struct CmdRow { const char* cmd; const char* owner; const char* help; };
const CmdRow kGcodeMoveCommands[] = {
    {"G1", "GCodeMove.cmd_G1", ""}, {"G20", "GCodeMove.cmd_G20", ""}, {"G21", "GCodeMove.cmd_G21", ""}, {"M82", "GCodeMove.cmd_M82", ""},
    {"M83", "GCodeMove.cmd_M83", ""}, {"G90", "GCodeMove.cmd_G90", ""}, {"G91", "GCodeMove.cmd_G91", ""}, {"G92", "GCodeMove.cmd_G92", ""},
    {"M220", "GCodeMove.cmd_M220", ""}, {"M221", "GCodeMove.cmd_M221", ""},
    {"SET_GCODE_OFFSET", "GCodeMove.cmd_SET_GCODE_OFFSET", "Set a virtual offset to g-code positions"},                             // K/extras/gcode_move.py:189
    {"SAVE_GCODE_STATE", "GCodeMove.cmd_SAVE_GCODE_STATE", "Save G-Code coordinate state"},                                       // :209
    {"RESTORE_GCODE_STATE", "GCodeMove.cmd_RESTORE_GCODE_STATE", "Restore a previously saved G-Code state"},                       // :221
    {"G0", "GCodeMove.cmd_G1", ""}, {"M114", "GCodeMove.cmd_M114", ""},
    {"GET_POSITION", "GCodeMove.cmd_GET_POSITION", "Return information on the current location of the toolhead"}};                // :243

// K/extras/idle_timeout.py:8-13, character for character
const char kDefaultIdleGcode[] = "\n{% if 'heaters' in printer %}\n   TURN_OFF_HEATERS\n{% endif %}\nM84\n";

// the string value of one tracker item, "<absent>" when the option was never read
std::string tracker_text(MotionFixture& f, const std::string& section, const std::string& option) {
  for (const auto& item : f.cf->tracker().items())
    if (item.first.first == section && item.first.second == option) return as_str(item.second);
  return std::string("<absent>");
}

}  // namespace

KC_TEST(motion_gcode_move_constructor_rows) {   // F2a 4.11 listing T#3084-3108: seven handlers, then sixteen commands
  MotionFixture f(kMcu);
  const size_t n0 = f.rows().size();
  const size_t tracked0 = acc_flat(f).size();
  std::shared_ptr<GCodeMoveImpl> gm = load_gcode_move(f);
  CHECK(gm != nullptr);
  std::vector<std::string> want = {"load_object|gcode_move|Printer._read_config", "event_handler|klippy:ready|GCodeMove._handle_ready",
      "event_handler|klippy:shutdown|GCodeMove._handle_shutdown", "event_handler|toolhead:set_position|GCodeMove.reset_last_position",
      "event_handler|toolhead:manual_move|GCodeMove.reset_last_position", "event_handler|gcode:command_error|GCodeMove.reset_last_position",
      "event_handler|extruder:activate_extruder|GCodeMove._handle_activate_extruder", "event_handler|homing:home_rails_end|GCodeMove._handle_home_rails_end"};
  for (const CmdRow& c : kGcodeMoveCommands) want.push_back(std::string("gcode_cmd|") + c.cmd + "|" + c.owner);
  KC_CHECK_EQ(evs(delta(f, n0)), want);
  KC_CHECK_EQ(acc_flat(f).size(), tracked0);   // the constructor reads no option
  CHECK(gm->has_get_status());
  KC_CHECK_EQ(std::string(gm->class_label()), std::string("GCodeMove"));
  // the state after the constructor (F2a 4.11)
  CHECK(gm->last_position() == (std::vector<double>{0., 0., 0., 0.}));
  CHECK(gm->move_transform() == nullptr);
}

KC_TEST(motion_gcode_move_not_ready_flags_and_help) {   // K/extras/gcode_move.py:26-38: M114 and GET_POSITION run before ready; the help rule
  MotionFixture f(kMcu);
  std::shared_ptr<GCodeMoveImpl> gm = load_gcode_move(f);
  CHECK(gm != nullptr);
  const auto& reg = f.printer->gcode().registry();
  CHECK(reg.find("M114") != nullptr);
  CHECK(reg.find("GET_POSITION") != nullptr);
  CHECK(reg.find("G1") == nullptr);
  CHECK(reg.find("G92") == nullptr);
  CHECK(reg.find("G0") == nullptr);
  f.printer->gcode().registry().set_ready(true);
  for (const CmdRow& c : kGcodeMoveCommands) {
    const auto* entry = reg.find(c.cmd);
    CHECK(entry != nullptr);
    if (!entry) continue;
    const std::string want = c.help[0] ? std::string(c.help) : std::string("<none>");
    KC_CHECK_EQ(entry->help.value_or("<none>"), want);
  }
}

KC_TEST(motion_gcode_move_set_move_transform) {   // K/extras/gcode_move.py:78-88
  FakeTransform t1({1., 2., 3., 4.});
  FakeTransform t2({9., 9., 9., 9.});
  {
    MotionFixture f(kMcu);
    std::shared_ptr<GCodeMoveImpl> gm = load_gcode_move(f);
    CHECK(gm->set_move_transform(&t1) == nullptr);   // no toolhead yet: the previous transform is None
    CHECK(gm->move_transform() == &t1);
    KC_CHECK_EQ(what_of([&] { gm->set_move_transform(&t2); }), std::string("G-Code move transform already specified"));
    bool is_config_error = false;
    try { gm->set_move_transform(&t2); } catch (const ConfigError&) { is_config_error = true; } catch (const std::exception&) {}
    CHECK(is_config_error);
    CHECK(gm->move_transform() == &t1);   // a refused call changes nothing
    CHECK(gm->set_move_transform(&t2, true) == &t1);
    CHECK(gm->move_transform() == &t2);
  }
  {
    MotionFixture f(kMcu);
    std::shared_ptr<FakeToolHead> th = add_toolhead(f);
    std::shared_ptr<GCodeMoveImpl> gm = load_gcode_move(f);
    // the first call returns the toolhead as the previous transform (gcode_move.py:84-86)
    CHECK(gm->set_move_transform(&t1) == static_cast<MoveTransform*>(th.get()));
    CHECK(gm->set_move_transform(&t2, true) == &t1);
  }
}

KC_TEST(motion_gcode_move_ready_handler) {   // K/extras/gcode_move.py:52-58, 109-111
  FakeTransform t1({1., 2., 3., 4.});
  {
    MotionFixture f(kMcu);
    std::shared_ptr<GCodeMoveImpl> gm = load_gcode_move(f);
    gm->set_move_transform(&t1);
    gm->reset_last_position();   // not ready: the call does nothing
    CHECK(gm->last_position() == (std::vector<double>{0., 0., 0., 0.}));
    gm->handle_ready();
    CHECK(gm->last_position() == (std::vector<double>{1., 2., 3., 4.}));
  }
  {
    MotionFixture f(kMcu);   // the same through the bus: the handler of klippy:ready is the real one
    std::shared_ptr<GCodeMoveImpl> gm = load_gcode_move(f);
    gm->set_move_transform(&t1);
    f.printer->send_event("klippy:ready");
    CHECK(gm->last_position() == (std::vector<double>{1., 2., 3., 4.}));
  }
  {
    MotionFixture f(kMcu);   // no transform: the toolhead provides the position
    std::shared_ptr<FakeToolHead> th = add_toolhead(f);
    std::shared_ptr<GCodeMoveImpl> gm = load_gcode_move(f);
    gm->handle_ready();
    CHECK(gm->last_position() == (std::vector<double>{5., 6., 7., 8.}));
  }
  {
    MotionFixture f(kMcu);   // no transform and no toolhead: lookup_object raises
    std::shared_ptr<GCodeMoveImpl> gm = load_gcode_move(f);
    KC_CHECK_EQ(what_of([&] { gm->handle_ready(); }), std::string("Unknown config object 'toolhead'"));
  }
}

KC_TEST(motion_manual_probe_constructor) {   // F2a 4.21; K/extras/manual_probe.py:11-49
  MotionFixture f(kMcu + kPrinter + kStepperZ);
  ModulePtr gm = load_gcode_move(f);   // preloaded: the load inside manual_probe is a hit
  CHECK(gm != nullptr);
  const size_t n0 = f.rows().size();
  std::shared_ptr<ManualProbe> mp = load_manual_probe(f);
  CHECK(mp != nullptr);
  KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"load_object|manual_probe|Printer._read_config", "load_hit|gcode_move|ManualProbe.__init__",
      "gcode_cmd|MANUAL_PROBE|ManualProbe.cmd_MANUAL_PROBE"}));
  // the REQUIRED get of the kinematics (manual_probe.py:44) is tracked; the four position_endstop reads are not (note_valid false)
  KC_CHECK_EQ(acc(f, "printer"), (std::vector<std::string>{"kinematics='cartesian'"}));
  CHECK(acc(f, "stepper_z").empty());
  CHECK(mp->has_get_status());
  KC_CHECK_EQ(std::string(mp->class_label()), std::string("ManualProbe"));
  f.printer->gcode().registry().set_ready(true);
  const auto& reg = f.printer->gcode().registry();
  CHECK(reg.find("MANUAL_PROBE") != nullptr);
  CHECK(reg.find("Z_ENDSTOP_CALIBRATE") == nullptr);
  CHECK(reg.find("Z_OFFSET_APPLY_ENDSTOP") == nullptr);
  if (reg.find("MANUAL_PROBE")) KC_CHECK_EQ(reg.find("MANUAL_PROBE")->help.value_or("<none>"), std::string("Start manual probe helper script"));
}

KC_TEST(motion_manual_probe_endstop_commands) {   // K/extras/manual_probe.py:35-48
  {
    MotionFixture f(kMcu + kPrinter + kStepperZ + "position_endstop: 0.5\n");   // the option lands in [stepper_z], the last section
    load_gcode_move(f);
    const size_t n0 = f.rows().size();
    CHECK(load_manual_probe(f) != nullptr);
    KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"load_object|manual_probe|Printer._read_config", "load_hit|gcode_move|ManualProbe.__init__",
        "gcode_cmd|MANUAL_PROBE|ManualProbe.cmd_MANUAL_PROBE", "gcode_cmd|Z_ENDSTOP_CALIBRATE|ManualProbe.cmd_Z_ENDSTOP_CALIBRATE",
        "gcode_cmd|Z_OFFSET_APPLY_ENDSTOP|ManualProbe.cmd_Z_OFFSET_APPLY_ENDSTOP"}));
    f.printer->gcode().registry().set_ready(true);
    const auto& reg = f.printer->gcode().registry();
    CHECK(reg.find("Z_ENDSTOP_CALIBRATE") != nullptr && reg.find("Z_OFFSET_APPLY_ENDSTOP") != nullptr);
    if (reg.find("Z_ENDSTOP_CALIBRATE")) KC_CHECK_EQ(reg.find("Z_ENDSTOP_CALIBRATE")->help.value_or("<none>"), std::string("Calibrate a Z endstop"));
    if (reg.find("Z_OFFSET_APPLY_ENDSTOP")) KC_CHECK_EQ(reg.find("Z_OFFSET_APPLY_ENDSTOP")->help.value_or("<none>"), std::string("Adjust the z endstop_position"));
  }
  {
    // a delta printer registers the same name with the delta handler (manual_probe.py:44-48)
    MotionFixture f(kMcu + "[printer]\nkinematics: delta\n");
    load_gcode_move(f);
    const size_t n0 = f.rows().size();
    CHECK(load_manual_probe(f) != nullptr);
    KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"load_object|manual_probe|Printer._read_config", "load_hit|gcode_move|ManualProbe.__init__",
        "gcode_cmd|MANUAL_PROBE|ManualProbe.cmd_MANUAL_PROBE", "gcode_cmd|Z_OFFSET_APPLY_ENDSTOP|ManualProbe.cmd_Z_OFFSET_APPLY_DELTA_ENDSTOPS"}));
  }
}

KC_TEST(motion_idle_timeout_reads_rows_and_ready) {   // F2a 4.12; K/extras/idle_timeout.py:18-43
  {
    MotionFixture f(kMcu + "[idle_timeout]\ntimeout: 7200\ngcode: M117 idle\n");
    const size_t n0 = f.rows().size();
    std::shared_ptr<IdleTimeout> it = load_idle_timeout(f);
    CHECK(it != nullptr);
    KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"load_object|idle_timeout|Printer._read_config", "event_handler|klippy:ready|IdleTimeout.handle_ready",
        "load_hit|gcode_macro|IdleTimeout.__init__", "gcode_cmd|SET_IDLE_TIMEOUT|IdleTimeout.cmd_SET_IDLE_TIMEOUT"}));
    KC_CHECK_EQ(acc(f, "idle_timeout"), (std::vector<std::string>{"timeout=7200.0", "gcode='M117 idle'"}));
    CHECK(it->has_get_status());
    KC_CHECK_EQ(std::string(it->class_label()), std::string("IdleTimeout"));
    KC_CHECK_EQ(it->idle_gcode(), std::string("M117 idle"));
    f.printer->gcode().registry().set_ready(true);
    const auto* entry = f.printer->gcode().registry().find("SET_IDLE_TIMEOUT");
    CHECK(entry != nullptr);
    if (entry) KC_CHECK_EQ(entry->help.value_or("<none>"), std::string("Set the idle timeout in seconds"));
  }
  {
    // an empty section records the defaults; the default gcode is Klipper's own text
    MotionFixture f(kMcu + "[idle_timeout]\n");
    std::shared_ptr<IdleTimeout> it = load_idle_timeout(f);
    CHECK(it != nullptr);
    std::vector<std::string> items = acc(f, "idle_timeout");
    CHECK(items.size() == 2);
    if (items.size() == 2) KC_CHECK_EQ(items[0], std::string("timeout=600.0"));
    KC_CHECK_EQ(tracker_text(f, "idle_timeout", "gcode"), std::string(kDefaultIdleGcode));
    KC_CHECK_EQ(it->idle_gcode(), std::string(kDefaultIdleGcode));
  }
  {
    // klippy:ready: the toolhead is looked up (no row), the timer registers with wake NEVER, then the handler of toolhead:sync_print_time
    MotionFixture f(kMcu + "[idle_timeout]\n");
    std::shared_ptr<FakeToolHead> th = add_toolhead(f);
    std::shared_ptr<IdleTimeout> it = load_idle_timeout(f);
    const size_t n0 = f.rows().size();
    f.printer->send_event("klippy:ready");
    // the send_event and invoke rows of the bus are not this unit's: only the registrations the handler makes are compared
    std::vector<std::string> made;
    for (const std::string& row : evs(delta(f, n0)))
      if (row.rfind("timer|", 0) == 0 || row.rfind("event_handler|", 0) == 0) made.push_back(row);
    KC_CHECK_EQ(made, (std::vector<std::string>{"timer|register|IdleTimeout.timeout_handler",
        "event_handler|toolhead:sync_print_time|IdleTimeout.handle_sync_print_time"}));
    CHECK(has_row(f, "0x1.1c37937e08000p+53"));
  }
}
