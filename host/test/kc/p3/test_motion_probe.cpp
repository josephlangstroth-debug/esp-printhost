// SPDX-License-Identifier: GPL-3.0-only
// Motion N.6 (contract 6.2; F2a 4.6, 0.5, 0.14; K/extras/probe.py:38-62, 176-267, 366-372, 501-580): the probe unit (endstop wrapper, the helpers, the chip `probe`).
// Unit prefix motion_probe_.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/probe_impl.h"
#include "../../../src/kc/motion/rail_impl.h"
#include <ph/kc/chips.h>
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// the section loop of Printer._read_config loads the section `probe`
std::shared_ptr<PrinterProbe> load_probe(MotionFixture& f) {
  ModulePtr m = f.printer->load_object(f.root, "probe", Printer::OnMissing::Raise, lbl::PrinterReadConfig);
  return std::dynamic_pointer_cast<PrinterProbe>(m);
}

// a pin chip that has no behaviour (a second user of the name `probe`)
struct DummyChip : PinChip {
  std::shared_ptr<PinObject> setup_pin(const std::string&, KcPinParams&) override { return nullptr; }
};

// the class of the exception that fn throws and its text, "" when none: "PinError|..." or "other|..."
std::string pin_error_of(const std::function<void()>& fn) {
  try { fn(); }
  catch (const PinError& e) { return std::string("PinError|") + e.what(); }
  catch (const std::exception& e) { return std::string("other|") + e.what(); }
  return std::string();
}

// the text of setup_pin("endstop", pin) in a fresh printer with the probe loaded (a pin may be looked up once: pins.py:104-110)
std::string setup_error(const std::string& pin) {
  return pin_error_of([&] {
    MotionFixture f(kMcu + kProbe);
    load_probe(f);
    f.printer->pins().setup_pin("endstop", pin);
  });
}

std::string without(std::string text, const std::string& line) {
  const size_t at = text.find(line);
  if (at != std::string::npos) text.erase(at, line.size());
  return text;
}

}  // namespace

KC_TEST(motion_probe_read_order_and_values) {   // F2a 4.6 listing T#3591-3628; the second z_offset read and stepper_z.position_min (note_valid false) add no entry
  MotionFixture f(kMcu + kPrinter + kStepperZ + kProbe);
  std::shared_ptr<PrinterProbe> probe = load_probe(f);
  CHECK(probe != nullptr);
  KC_CHECK_EQ(acc(f, "probe"), (std::vector<std::string>{"z_offset=0.0", "deactivate_on_each_sample=True", "activate_gcode=''", "deactivate_gcode=''", "pin='^PA2'",
      "x_offset=-27.8", "y_offset=-12.0", "speed=15.0", "lift_speed=50.0", "samples=1", "sample_retract_dist=2.0", "samples_result='median'",
      "samples_tolerance=0.02", "samples_tolerance_retries=5"}));
  // the default of lift_speed is the value of speed that was just read (probe.py:250)
  MotionFixture g(kMcu + without(kProbe, "lift_speed: 50\n"));
  load_probe(g);
  std::vector<std::string> items = acc(g, "probe");
  KC_CHECK_EQ(items.size(), (size_t)14);
  KC_CHECK_EQ(items[8], std::string("lift_speed=15.0"));
}

KC_TEST(motion_probe_constructor_rows_and_oids) {   // F2a 4.6 listing T#3590-3629, 4.7: one load row, the real endstop and trsync, five commands, seven handlers
  MotionFixture f(kMcu + kProbe);
  size_t n0 = f.rows().size();
  std::shared_ptr<PrinterProbe> probe = load_probe(f);
  CHECK(probe != nullptr);
  KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"load_object|probe|Printer._read_config", "load_hit|gcode_macro|ProbeEndstopWrapper.__init__",
      "event_handler|klippy:shutdown|MCU_trsync._shutdown",
      "gcode_cmd|QUERY_PROBE|ProbeCommandHelper.cmd_QUERY_PROBE", "gcode_cmd|PROBE|ProbeCommandHelper.cmd_PROBE", "gcode_cmd|PROBE_CALIBRATE|ProbeCommandHelper.cmd_PROBE_CALIBRATE",
      "gcode_cmd|PROBE_ACCURACY|ProbeCommandHelper.cmd_PROBE_ACCURACY", "gcode_cmd|Z_OFFSET_APPLY_PROBE|ProbeCommandHelper.cmd_Z_OFFSET_APPLY_PROBE",
      "event_handler|klippy:mcu_identify|HomingViaProbeHelper._handle_mcu_identify", "event_handler|homing:homing_move_begin|HomingViaProbeHelper._handle_homing_move_begin",
      "event_handler|homing:homing_move_end|HomingViaProbeHelper._handle_homing_move_end", "event_handler|homing:home_rails_begin|HomingViaProbeHelper._handle_home_rails_begin",
      "event_handler|homing:home_rails_end|HomingViaProbeHelper._handle_home_rails_end", "event_handler|gcode:command_error|HomingViaProbeHelper._handle_command_error",
      "event_handler|gcode:command_error|ProbeSessionHelper._handle_command_error"}));
  // the help rule: all five commands pass a desc (probe.py:69, 78, 94, 112, 158)
  f.printer->gcode().registry().set_ready(true);
  const auto& reg = f.printer->gcode().registry();
  const std::vector<std::pair<std::string, std::string>> helps = {{"QUERY_PROBE", "Return the status of the z-probe"}, {"PROBE", "Probe Z-height at current XY position"},
      {"PROBE_CALIBRATE", "Calibrate the probe's z_offset"}, {"PROBE_ACCURACY", "Probe Z-height accuracy at current XY position"},
      {"Z_OFFSET_APPLY_PROBE", "Adjust the probe's z_offset"}};
  for (const auto& h : helps) {
    CHECK(reg.find(h.first) != nullptr && reg.find(h.first)->help.has_value());
    if (reg.find(h.first) != nullptr) KC_CHECK_EQ(reg.find(h.first)->help.value_or(""), h.second);
  }
  CHECK(probe->has_get_status()); KC_CHECK_EQ(std::string(probe->class_label()), std::string("PrinterProbe"));
  // every command body and every handler is a shell of plan 3, except the identify handler (real since N.8: it looks the toolhead up, and this fixture has none)
  KC_CHECK_EQ(what_of([&] { f.printer->send_event("klippy:mcu_identify"); }), std::string("Unknown config object 'toolhead'"));
  KC_CHECK_EQ(what_of([&] { f.printer->send_event("homing:home_rails_begin"); }), std::string("HomingViaProbeHelper._handle_home_rails_begin: plan 3"));
  KC_CHECK_EQ(what_of([&] { f.printer->send_event("gcode:command_error"); }), std::string("HomingViaProbeHelper._handle_command_error: plan 3"));
  // the endstop took oid 0, its trsync oid 1 and queue 1 (F2a 4.7: endstop first, then the trsync)
  KC_CHECK_EQ(f.mcu().create_oid(), 2);
  KC_CHECK_EQ(f.mcu().alloc_command_queue(), (uint32_t)2);
}

KC_TEST(motion_probe_chip_and_virtual_endstop) {   // K/extras/probe.py:224-229, K/pins.py:126-131
  {
    MotionFixture f(kMcu + kProbe);
    std::shared_ptr<PrinterProbe> probe = load_probe(f);
    CHECK(f.printer->pins().chip("probe") != nullptr);
    std::shared_ptr<PinObject> endstop = f.printer->pins().setup_pin("endstop", "probe:z_virtual_endstop");
    CHECK(endstop != nullptr);
    CHECK(endstop.get() == static_cast<PinObject*>(probe->mcu_probe().get()));   // the wrapper itself, never a new object
    DummyChip other;
    KC_CHECK_EQ(pin_error_of([&] { f.printer->pins().register_chip("probe", &other); }), std::string("PinError|Duplicate chip name 'probe'"));
  }
  KC_CHECK_EQ(setup_error("!probe:z_virtual_endstop"), std::string("PinError|Can not pullup/invert probe virtual endstop"));
  KC_CHECK_EQ(setup_error("^probe:z_virtual_endstop"), std::string("PinError|Can not pullup/invert probe virtual endstop"));
  KC_CHECK_EQ(setup_error("~probe:z_virtual_endstop"), std::string("PinError|Can not pullup/invert probe virtual endstop"));
  KC_CHECK_EQ(setup_error("probe:other"), std::string("PinError|Probe virtual endstop only useful as endstop pin"));
  // the chip is virtual: only an endstop is ever made from it
  KC_CHECK_EQ(pin_error_of([&] {
    MotionFixture f(kMcu + kProbe);
    load_probe(f);
    f.printer->pins().setup_pin("digital_out", "probe:z_virtual_endstop");
  }), std::string("PinError|Probe virtual endstop only useful as endstop pin"));
}

KC_TEST(motion_probe_z_rail_uses_the_wrapper) {   // F2a 0.5, 4.6: the Z rail takes the probe's endstop, its position and the probe's trsync
  MotionFixture f(kMcu + kProbe + kStepperZ);
  std::shared_ptr<PrinterProbe> probe = load_probe(f);
  Config zc = f.root.getsection("stepper_z");
  std::shared_ptr<PrinterRail> rail = lookup_multi_rail(zc);
  // no position_endstop read (stepper.py:313-315); position_min is read by the rail after the probe's untracked read
  KC_CHECK_EQ(acc(f, "stepper_z"), (std::vector<std::string>{"step_pin='PD4'", "dir_pin='!PD5'", "rotation_distance=4.0", "microsteps=64", "full_steps_per_rotation=200",
      "gear_ratio=()", "enable_pin='!PD6'", "endstop_pin='probe:z_virtual_endstop'", "position_min=-5.0", "position_max=180.0", "homing_speed=10.0",
      "second_homing_speed=5.0", "homing_retract_speed=10.0", "homing_retract_dist=5.0", "homing_positive_dir=False"}));
  KC_CHECK_BITS_EQ(rail->get_homing_info().position_endstop, 0.0);   // the probe's z_offset
  auto endstops = rail->get_endstops();
  KC_CHECK_EQ(endstops.size(), (size_t)1);
  CHECK(endstops[0].first.get() == static_cast<PinObject*>(probe->mcu_probe().get()));
  KC_CHECK_EQ(endstops[0].second, std::string("z"));
  // the Z rail added its stepper to the probe's trsync at construction (F2a 0.5)
  std::vector<McuStepper*> steppers = probe->mcu_probe()->get_steppers();
  KC_CHECK_EQ(steppers.size(), (size_t)1);
  if (steppers.size() == 1) KC_CHECK_EQ(steppers[0]->get_name(), std::string("stepper_z"));
  // oids: endstop 0, trsync 1, z stepper 2; the trsync of the probe is the only queue
  KC_CHECK_EQ(rail->get_steppers()[0]->oid(), 2);
  KC_CHECK_EQ(f.mcu().create_oid(), 3);
  KC_CHECK_EQ(f.mcu().alloc_command_queue(), (uint32_t)2);
}

KC_TEST(motion_probe_z_position_source) {   // K/extras/probe.py:239-246: both reads are untracked
  {
    MotionFixture f(kMcu + kPrinter + kStepperZ + kProbe);
    std::shared_ptr<PrinterProbe> probe = load_probe(f);
    KC_CHECK_BITS_EQ(probe->probe_session().z_position(), -5.0);
    KC_CHECK_EQ(acc(f, "stepper_z"), std::vector<std::string>{});
  }
  {
    MotionFixture f(kMcu + kPrinter + kProbe);   // no [stepper_z]: printer.minimum_z_position, default 0.0
    std::shared_ptr<PrinterProbe> probe = load_probe(f);
    KC_CHECK_BITS_EQ(probe->probe_session().z_position(), 0.0);
    KC_CHECK_EQ(acc(f, "printer"), std::vector<std::string>{});
  }
  {
    MotionFixture f(kMcu + kPrinter + "minimum_z_position: -2.5\n" + kProbe);
    std::shared_ptr<PrinterProbe> probe = load_probe(f);
    KC_CHECK_BITS_EQ(probe->probe_session().z_position(), -2.5);
    KC_CHECK_EQ(acc(f, "printer"), std::vector<std::string>{});
  }
}
