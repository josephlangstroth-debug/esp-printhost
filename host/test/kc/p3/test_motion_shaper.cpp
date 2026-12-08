// SPDX-License-Identifier: GPL-3.0-only
// Motion N.11 (contract 6.2; F2a 4.13, 4.16; K/extras/input_shaper.py:11-169, K/extras/firmware_retraction.py:7-74): the input_shaper and firmware_retraction units.
// Unit prefixes motion_shaper_ and motion_retract_.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/firmware_retraction_impl.h"
#include "../../../src/kc/motion/input_shaper_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include "ph/gcode_rt/command.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace ph::kc;

namespace {

// the fixture of N.10 (the extruder aside) with the input_shaper section right after the mcu section
const std::string kShaperBody = kMcu + "[input_shaper]\n" + kProbe + kPrinter + kStepperX + kStepperY + kStepperZ;

ModulePtr load_unit(MotionFixture& f, const char* name) { return f.printer->load_object(f.root, name, Printer::OnMissing::Raise, lbl::PrinterReadConfig); }

// invokes `cmd` through the registry and returns the what() of what it throws
std::string run_command(MotionFixture& f, const std::string& cmd) {
  ph::gc::ParamMap map;
  ph::gc::GCodeCommand gcmd(cmd, cmd, map, false, {});
  const ph::gc::Entry* entry = f.printer->gcode().registry().find(cmd);
  if (!entry) return "<no such command>";
  return what_of([&] { entry->fn(gcmd); });
}

// the E rows of the load of one section, as `evs` lines
std::vector<std::string> load_rows(MotionFixture& f, const char* name) {
  const size_t n0 = f.rows().size();
  load_unit(f, name);
  return evs(delta(f, n0));
}

}  // namespace

KC_TEST(motion_shaper_reads_and_rows) {   // F2a 4.13 listing T#3068-3079: the connect handler is registered BEFORE any read; shaper_type is read twice (one position)
  MotionFixture f(kMcu + "[input_shaper]\n");
  const std::vector<std::string> rows = load_rows(f, "input_shaper");
  KC_CHECK_EQ(acc(f, "input_shaper"), (std::vector<std::string>{"shaper_type='mzv'", "shaper_type_x='mzv'", "damping_ratio_x=0.1", "shaper_freq_x=0.0",
      "shaper_type_y='mzv'", "damping_ratio_y=0.1", "shaper_freq_y=0.0"}));
  KC_CHECK_EQ(rows, (std::vector<std::string>{"load_object|input_shaper|Printer._read_config", "event_handler|klippy:connect|InputShaper.connect",
      "gcode_cmd|SET_INPUT_SHAPER|InputShaper.cmd_SET_INPUT_SHAPER"}));
  std::shared_ptr<InputShaper> is = f.printer->lookup_as<InputShaper>("input_shaper");
  CHECK(is != nullptr);
  if (!is) return;
  CHECK(!is->has_get_status());
  KC_CHECK_EQ(std::string(is->class_label()), std::string("InputShaper"));
  // both shapers are the none shaper (F2a 4.13: ('mzv', 0.1, 0.0, 0, [], []))
  KC_CHECK_EQ(is->get_shapers().size(), (size_t)2);
  KC_CHECK_EQ(is->get_shapers().at(0).get_name(), std::string("shaper_x"));
  KC_CHECK_EQ(is->get_shapers().at(1).get_name(), std::string("shaper_y"));
  for (const AxisInputShaper& s : is->get_shapers()) {
    KC_CHECK_EQ(s.params().shaper_type, std::string("mzv"));
    KC_CHECK_BITS_EQ(s.params().damping_ratio, 0.1);
    KC_CHECK_BITS_EQ(s.params().shaper_freq, 0.0);
    KC_CHECK_EQ(s.n(), 0);
    CHECK(s.a().empty());
    CHECK(s.t().empty());
  }
  KC_CHECK_EQ(is->wrapper_count(), (size_t)0);
  KC_CHECK_EQ(is->original_count(), (size_t)0);
  // the help rule (K/extras/input_shaper.py:159, :99-100): the command passes a desc
  f.printer->gcode().registry().set_ready(true);
  const auto* entry = f.printer->gcode().registry().find("SET_INPUT_SHAPER");
  CHECK(entry != nullptr);
  if (entry) KC_CHECK_EQ(entry->help.value_or("<none>"), std::string("Set cartesian parameters for input shaper"));
  KC_CHECK_EQ(run_command(f, "SET_INPUT_SHAPER"), std::string("InputShaper.cmd_SET_INPUT_SHAPER: plan 3"));
}

KC_TEST(motion_shaper_unsupported_type_and_frequency) {   // K/extras/input_shaper.py:18-19; the shaper tables are plan 3's
  {
    MotionFixture f(kMcu + "[input_shaper]\nshaper_type: foo\n");
    KC_CHECK_EQ(what_of([&] { load_unit(f, "input_shaper"); }), std::string("Unsupported shaper type: foo"));
    CHECK(f.printer->lookup_object("input_shaper", nullptr) == nullptr);
  }
  {   // the per-axis type is validated, the type of the other axis does not matter
    MotionFixture f(kMcu + "[input_shaper]\nshaper_type: zv\nshaper_type_y: bogus\n");
    KC_CHECK_EQ(what_of([&] { load_unit(f, "input_shaper"); }), std::string("Unsupported shaper type: bogus"));
  }
  {   // the type is checked before any frequency is used, and a case other than the six names is no type
    MotionFixture f(kMcu + "[input_shaper]\nshaper_type_x: MZV\nshaper_freq_x: 50\n");
    KC_CHECK_EQ(what_of([&] { load_unit(f, "input_shaper"); }), std::string("Unsupported shaper type: MZV"));
  }
  {   // a non-zero frequency needs the tables of plan 3; the reads of the axis before it were made, the Y options were not
    MotionFixture f(kMcu + "[input_shaper]\nshaper_freq_x: 50\n");
    KC_CHECK_EQ(what_of([&] { load_unit(f, "input_shaper"); }), std::string("InputShaperParams.get_shaper: plan 3"));
    KC_CHECK_EQ(acc(f, "input_shaper"), (std::vector<std::string>{"shaper_type='mzv'", "shaper_type_x='mzv'", "damping_ratio_x=0.1", "shaper_freq_x=50.0"}));
    CHECK(f.printer->lookup_object("input_shaper", nullptr) == nullptr);
  }
  {   // the Y axis alone
    MotionFixture f(kMcu + "[input_shaper]\nshaper_freq_y: 40.5\n");
    KC_CHECK_EQ(what_of([&] { load_unit(f, "input_shaper"); }), std::string("InputShaperParams.get_shaper: plan 3"));
  }
  {   // the bounds of the other two reads
    MotionFixture f(kMcu + "[input_shaper]\ndamping_ratio_x: 1.5\n");
    KC_CHECK_EQ(what_of([&] { load_unit(f, "input_shaper"); }), std::string("Option 'damping_ratio_x' in section 'input_shaper' must have maximum of 1.0"));
  }
  {   // every one of the six names loads; shaper_type_<axis> overrides shaper_type
    for (const char* type : {"zv", "mzv", "zvd", "ei", "2hump_ei", "3hump_ei"}) {
      MotionFixture f(kMcu + "[input_shaper]\nshaper_type: " + type + "\nshaper_type_y: ei\n");
      std::shared_ptr<InputShaper> is = std::dynamic_pointer_cast<InputShaper>(load_unit(f, "input_shaper"));
      CHECK(is != nullptr);
      if (!is) continue;
      KC_CHECK_EQ(is->get_shapers().at(0).params().shaper_type, std::string(type));
      KC_CHECK_EQ(is->get_shapers().at(1).params().shaper_type, std::string("ei"));
    }
  }
}

KC_TEST(motion_shaper_connect_wraps_xy) {   // F2a 4.13 tape#130-159: the wrapper on X and Y, the Z wrapper rolled back; the none shaper's window is 0 before and after
  {
    MotionFixture f(kShaperBody, true);
    f.identify();
    std::shared_ptr<ToolHeadImpl> th = f.printer->lookup_as<ToolHeadImpl>("toolhead");
    std::shared_ptr<InputShaper> is = f.printer->lookup_as<InputShaper>("input_shaper");
    CHECK(th != nullptr && is != nullptr);
    if (!th || !is) return;
    const std::vector<std::shared_ptr<McuStepperImpl>> steppers = th->get_kinematics().get_steppers();
    KC_CHECK_EQ(steppers.size(), (size_t)3);
    if (steppers.size() != 3) return;
    std::vector<chelper::StepperKinematics*> orig;
    for (const auto& s : steppers) {
      orig.push_back(s->get_stepper_kinematics());
      CHECK(orig.back() != nullptr);
    }
    const double delay0 = th->kin_flush_delay();
    const std::vector<double> times0 = th->kin_flush_times();
    is->connect();
    CHECK(steppers[0]->get_stepper_kinematics() != orig[0]);   // x and y: the wrappers
    CHECK(steppers[1]->get_stepper_kinematics() != orig[1]);
    CHECK(steppers[0]->get_stepper_kinematics() != nullptr);
    CHECK(steppers[1]->get_stepper_kinematics() != nullptr);
    CHECK(steppers[0]->get_stepper_kinematics() != steppers[1]->get_stepper_kinematics());
    CHECK(steppers[2]->get_stepper_kinematics() == orig[2]);   // z: input_shaper_set_sk returned -1 and the wrapper was rolled back
    KC_CHECK_EQ(is->wrapper_count(), (size_t)2);
    KC_CHECK_EQ(is->original_count(), (size_t)3);
    // the window of the none shaper is 0 before and after: no scan time note
    KC_CHECK_BITS_EQ(th->kin_flush_delay(), delay0);
    CHECK(th->kin_flush_times() == times0);
    // a second update: the wrappers are kept (a wrapper is found in the list of wrappers, the original of Z in the list of originals), nothing is allocated again
    const chelper::StepperKinematics* wx = steppers[0]->get_stepper_kinematics();
    const chelper::StepperKinematics* wy = steppers[1]->get_stepper_kinematics();
    is->connect();
    CHECK(steppers[0]->get_stepper_kinematics() == wx);
    CHECK(steppers[1]->get_stepper_kinematics() == wy);
    CHECK(steppers[2]->get_stepper_kinematics() == orig[2]);
    KC_CHECK_EQ(is->wrapper_count(), (size_t)2);
    KC_CHECK_EQ(is->original_count(), (size_t)3);
    KC_CHECK_BITS_EQ(th->kin_flush_delay(), delay0);
  }
  {   // through the event: InputShaper.connect runs before the steppers' own handlers, and the pass-through wrappers leave the flush delay alone
    MotionFixture f(kShaperBody, true);
    f.identify();
    const size_t n0 = f.rows().size();
    f.connect();
    const std::vector<std::string> e = evs(delta(f, n0));
    size_t shaper_at = e.size(), query_at = e.size();
    for (size_t i = 0; i < e.size(); i++) {
      if (e[i] == "invoke|klippy:connect|InputShaper.connect" && shaper_at == e.size()) shaper_at = i;
      if (e[i] == "invoke|klippy:connect|MCU_stepper._query_mcu_position" && query_at == e.size()) query_at = i;
    }
    CHECK(shaper_at < e.size());
    CHECK(shaper_at < query_at);
    std::shared_ptr<InputShaper> is = f.printer->lookup_as<InputShaper>("input_shaper");
    CHECK(is != nullptr);
    if (!is) return;
    KC_CHECK_EQ(is->wrapper_count(), (size_t)2);
    KC_CHECK_EQ(is->original_count(), (size_t)3);
    std::shared_ptr<ToolHeadImpl> th = f.printer->lookup_as<ToolHeadImpl>("toolhead");
    KC_CHECK_BITS_EQ(th->kin_flush_delay(), 0.001);
    KC_CHECK_BITS_EQ(th->print_time(), 0.0);   // no extruder: nothing asks for the last move time at connect
  }
}

KC_TEST(motion_retract_reads_rows) {   // F2a 4.16 listing T#3383-3392; K/extras/firmware_retraction.py:10-14: the extra length is read BEFORE unretract_speed
  MotionFixture f(kMcu + "[firmware_retraction]\nretract_length: 0.5\nretract_speed: 120\nunretract_extra_length: 0\nunretract_speed: 120\n");
  const std::vector<std::string> rows = load_rows(f, "firmware_retraction");
  KC_CHECK_EQ(acc(f, "firmware_retraction"),
      (std::vector<std::string>{"retract_length=0.5", "retract_speed=120.0", "unretract_extra_length=0.0", "unretract_speed=120.0"}));
  KC_CHECK_EQ(rows, (std::vector<std::string>{"load_object|firmware_retraction|Printer._read_config",
      "gcode_cmd|SET_RETRACTION|FirmwareRetraction.cmd_SET_RETRACTION", "gcode_cmd|GET_RETRACTION|FirmwareRetraction.cmd_GET_RETRACTION",
      "gcode_cmd|G10|FirmwareRetraction.cmd_G10", "gcode_cmd|G11|FirmwareRetraction.cmd_G11"}));
  std::shared_ptr<FirmwareRetraction> fr = f.printer->lookup_as<FirmwareRetraction>("firmware_retraction");
  CHECK(fr != nullptr);
  if (!fr) return;
  CHECK(fr->has_get_status());
  KC_CHECK_EQ(std::string(fr->class_label()), std::string("FirmwareRetraction"));
  KC_CHECK_BITS_EQ(fr->retract_length(), 0.5);
  KC_CHECK_BITS_EQ(fr->retract_speed(), 120.0);
  KC_CHECK_BITS_EQ(fr->unretract_extra_length(), 0.0);
  KC_CHECK_BITS_EQ(fr->unretract_speed(), 120.0);
  KC_CHECK_BITS_EQ(fr->unretract_length(), 0.5);
  CHECK(!fr->is_retracted());
  // the help rule (firmware_retraction.py:33, :46; G10 and G11 pass none) and the shells (plan 4)
  f.printer->gcode().registry().set_ready(true);
  const auto& reg = f.printer->gcode().registry();
  const char* const with_help[][2] = {{"SET_RETRACTION", "Set firmware retraction parameters"}, {"GET_RETRACTION", "Report firmware retraction paramters"}};
  for (const auto& c : with_help) {
    CHECK(reg.find(c[0]) != nullptr);
    if (reg.find(c[0])) KC_CHECK_EQ(reg.find(c[0])->help.value_or("<none>"), std::string(c[1]));
  }
  for (const char* name : {"G10", "G11"}) {
    CHECK(reg.find(name) != nullptr);
    if (reg.find(name)) CHECK(!reg.find(name)->help.has_value());
  }
  for (const char* name : {"SET_RETRACTION", "GET_RETRACTION", "G10", "G11"}) {
    const std::string text = run_command(f, name);
    KC_CHECK_EQ(text, std::string("FirmwareRetraction.cmd_") + std::string(name) + ": plan 4");
  }
}

KC_TEST(motion_retract_defaults_and_bounds) {   // K/extras/firmware_retraction.py:10-14: the typed defaults and the bounds
  {
    MotionFixture f(kMcu + "[firmware_retraction]\n");
    load_unit(f, "firmware_retraction");
    KC_CHECK_EQ(acc(f, "firmware_retraction"),
        (std::vector<std::string>{"retract_length=0.0", "retract_speed=20.0", "unretract_extra_length=0.0", "unretract_speed=10.0"}));
    std::shared_ptr<FirmwareRetraction> fr = f.printer->lookup_as<FirmwareRetraction>("firmware_retraction");
    CHECK(fr != nullptr);
    if (fr) {
      KC_CHECK_BITS_EQ(fr->retract_speed(), 20.0);
      KC_CHECK_BITS_EQ(fr->unretract_speed(), 10.0);
      KC_CHECK_BITS_EQ(fr->unretract_length(), 0.0);
    }
  }
  {   // the speed bound is the int 1, printed as 1
    MotionFixture f(kMcu + "[firmware_retraction]\nretract_speed: 0.5\n");
    KC_CHECK_EQ(what_of([&] { load_unit(f, "firmware_retraction"); }), std::string("Option 'retract_speed' in section 'firmware_retraction' must have minimum of 1"));
    CHECK(f.printer->lookup_object("firmware_retraction", nullptr) == nullptr);
  }
  {
    MotionFixture f(kMcu + "[firmware_retraction]\nunretract_speed: 0\n");
    KC_CHECK_EQ(what_of([&] { load_unit(f, "firmware_retraction"); }), std::string("Option 'unretract_speed' in section 'firmware_retraction' must have minimum of 1"));
  }
  {   // the length bound is the float 0.0; the unretract length is the sum
    MotionFixture f(kMcu + "[firmware_retraction]\nretract_length: -1\n");
    KC_CHECK_EQ(what_of([&] { load_unit(f, "firmware_retraction"); }), std::string("Option 'retract_length' in section 'firmware_retraction' must have minimum of 0.0"));
  }
  {
    MotionFixture f(kMcu + "[firmware_retraction]\nretract_length: 0.75\nunretract_extra_length: 0.25\n");
    std::shared_ptr<FirmwareRetraction> fr = std::dynamic_pointer_cast<FirmwareRetraction>(load_unit(f, "firmware_retraction"));
    CHECK(fr != nullptr);
    if (fr) KC_CHECK_BITS_EQ(fr->unretract_length(), 1.0);
  }
}
