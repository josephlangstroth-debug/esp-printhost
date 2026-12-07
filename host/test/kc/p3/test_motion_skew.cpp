// SPDX-License-Identifier: GPL-3.0-only
// Motion N.12 (contract 6.2; F2a 4.15, 4.17; K/extras/skew_correction.py:19-71, K/extras/exclude_object.py:11-60): the skew_correction and exclude_object units.
// Unit prefixes motion_skew_ and motion_exclude_.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/exclude_object_impl.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include "../../../src/kc/motion/skew_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/units/gcode_move.h>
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
  void register_step_generator(std::function<void(double)>) override {}
  std::vector<double> get_position() override { return {5., 6., 7., 8.}; }
  void move(const std::vector<double>&, double) override {}
};

ModulePtr load_unit(MotionFixture& f, const char* name) { return f.printer->load_object(f.root, name, Printer::OnMissing::Raise, lbl::PrinterReadConfig); }

std::shared_ptr<GCodeMoveImpl> load_gcode_move(MotionFixture& f) { return std::dynamic_pointer_cast<GCodeMoveImpl>(load_unit(f, "gcode_move")); }

std::shared_ptr<PrinterSkew> load_skew(MotionFixture& f) { return std::dynamic_pointer_cast<PrinterSkew>(load_unit(f, "skew_correction")); }

std::shared_ptr<ExcludeObject> load_exclude(MotionFixture& f) { return std::dynamic_pointer_cast<ExcludeObject>(load_unit(f, "exclude_object")); }

std::shared_ptr<FakeToolHead> add_toolhead(MotionFixture& f) {
  auto th = std::make_shared<FakeToolHead>();
  f.printer->add_object("toolhead", th, lbl::AddPrinterObjects);
  return th;
}

// the command, the label text of its owner, its description (the Python passes one for every command of both units)
struct CmdRow { const char* cmd; const char* owner; const char* help; };

const CmdRow kSkewCommands[] = {   // K/extras/skew_correction.py:28-37 in registration order; the texts of :99, :107, :120, :130 (help rule)
    {"GET_CURRENT_SKEW", "PrinterSkew.cmd_GET_CURRENT_SKEW", "Report current printer skew"},
    {"CALC_MEASURED_SKEW", "PrinterSkew.cmd_CALC_MEASURED_SKEW", "Calculate skew from measured print"},
    {"SET_SKEW", "PrinterSkew.cmd_SET_SKEW", "Set skew based on lengths of measured object"},
    {"SKEW_PROFILE", "PrinterSkew.cmd_SKEW_PROFILE", "Profile management for skew_correction"}};

const CmdRow kExcludeCommands[] = {   // K/extras/exclude_object.py:24-36 in registration order; the texts of :195-196, :204, :218, :245 (help rule)
    {"EXCLUDE_OBJECT_START", "ExcludeObject.cmd_EXCLUDE_OBJECT_START", "Marks the beginning the current object as labeled"},
    {"EXCLUDE_OBJECT_END", "ExcludeObject.cmd_EXCLUDE_OBJECT_END", "Marks the end the current object"},
    {"EXCLUDE_OBJECT", "ExcludeObject.cmd_EXCLUDE_OBJECT", "Cancel moves inside a specified objects"},
    {"EXCLUDE_OBJECT_DEFINE", "ExcludeObject.cmd_EXCLUDE_OBJECT_DEFINE", "Provides a summary of an object"}};

// the help rule: every command of the table is registered with its description (the ready table is the one that holds them all)
template <size_t N>
void check_help(MotionFixture& f, const CmdRow (&rows)[N]) {
  f.printer->gcode().registry().set_ready(true);
  for (const CmdRow& c : rows) {
    const auto* entry = f.printer->gcode().registry().find(c.cmd);
    CHECK(entry != nullptr);
    if (entry) KC_CHECK_EQ(entry->help.value_or("<none>"), std::string(c.help));
  }
}

// the sixteen commands of K/extras/gcode_move.py:26-38 in registration order: the command and the label text of its owner (the unit's rows after its load)
const CmdRow kGcodeMoveCommands[] = {
    {"G1", "GCodeMove.cmd_G1", ""}, {"G20", "GCodeMove.cmd_G20", ""}, {"G21", "GCodeMove.cmd_G21", ""}, {"M82", "GCodeMove.cmd_M82", ""},
    {"M83", "GCodeMove.cmd_M83", ""}, {"G90", "GCodeMove.cmd_G90", ""}, {"G91", "GCodeMove.cmd_G91", ""}, {"G92", "GCodeMove.cmd_G92", ""},
    {"M220", "GCodeMove.cmd_M220", ""}, {"M221", "GCodeMove.cmd_M221", ""}, {"SET_GCODE_OFFSET", "GCodeMove.cmd_SET_GCODE_OFFSET", ""},
    {"SAVE_GCODE_STATE", "GCodeMove.cmd_SAVE_GCODE_STATE", ""}, {"RESTORE_GCODE_STATE", "GCodeMove.cmd_RESTORE_GCODE_STATE", ""},
    {"G0", "GCodeMove.cmd_G1", ""}, {"M114", "GCodeMove.cmd_M114", ""}, {"GET_POSITION", "GCodeMove.cmd_GET_POSITION", ""}};

// the rows of a gcode_move load (K/extras/gcode_move.py:9-38, N.7): the given load row, seven handlers, sixteen commands
std::vector<std::string> gcode_move_rows(const std::string& load_row) {
  std::vector<std::string> rows = {load_row, "event_handler|klippy:ready|GCodeMove._handle_ready", "event_handler|klippy:shutdown|GCodeMove._handle_shutdown",
      "event_handler|toolhead:set_position|GCodeMove.reset_last_position", "event_handler|toolhead:manual_move|GCodeMove.reset_last_position",
      "event_handler|gcode:command_error|GCodeMove.reset_last_position", "event_handler|extruder:activate_extruder|GCodeMove._handle_activate_extruder",
      "event_handler|homing:home_rails_end|GCodeMove._handle_home_rails_end"};
  for (const CmdRow& c : kGcodeMoveCommands) rows.push_back(std::string("gcode_cmd|") + c.cmd + "|" + c.owner);
  return rows;
}

}  // namespace

KC_TEST(motion_skew_constructor_rows) {   // F2a 4.15: the connect handler is registered after the storage load and before the four commands
  MotionFixture f(kMcu + "[skew_correction]\n");
  const size_t n0 = f.rows().size();
  const size_t tracked0 = acc_flat(f).size();
  std::shared_ptr<PrinterSkew> skew = load_skew(f);
  CHECK(skew != nullptr);
  if (!skew) return;
  KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"load_object|skew_correction|Printer._read_config",
      "event_handler|klippy:connect|PrinterSkew._handle_connect", "gcode_cmd|GET_CURRENT_SKEW|PrinterSkew.cmd_GET_CURRENT_SKEW",
      "gcode_cmd|CALC_MEASURED_SKEW|PrinterSkew.cmd_CALC_MEASURED_SKEW", "gcode_cmd|SET_SKEW|PrinterSkew.cmd_SET_SKEW",
      "gcode_cmd|SKEW_PROFILE|PrinterSkew.cmd_SKEW_PROFILE"}));
  KC_CHECK_EQ(acc_flat(f).size(), tracked0);   // the primary section reads no option
  CHECK(!skew->has_get_status());
  KC_CHECK_EQ(std::string(skew->class_label()), std::string("PrinterSkew"));
  CHECK(skew->skew_profiles().empty());
  check_help(f, kSkewCommands);
}

KC_TEST(motion_skew_stored_profile_reads) {   // K/extras/skew_correction.py:45-56: the primary section is not a profile
  MotionFixture f(kMcu + "[skew_correction]\n[skew_correction mine]\nxy_skew: 0.1\nxz_skew: 0.2\nyz_skew: 0.3\n");
  std::shared_ptr<PrinterSkew> skew = load_skew(f);
  CHECK(skew != nullptr);
  if (!skew) return;
  KC_CHECK_EQ(acc(f, "skew_correction mine"), (std::vector<std::string>{"xy_skew=0.1", "xz_skew=0.2", "yz_skew=0.3"}));
  CHECK(acc(f, "skew_correction").empty());
  KC_CHECK_EQ(skew->skew_profiles().size(), (size_t)1);
  auto it = skew->skew_profiles().find("mine");
  CHECK(it != skew->skew_profiles().end());
  if (it != skew->skew_profiles().end()) {
    KC_CHECK_BITS_EQ(it->second.xy_skew, 0.1);
    KC_CHECK_BITS_EQ(it->second.xz_skew, 0.2);
    KC_CHECK_BITS_EQ(it->second.yz_skew, 0.3);
  }
  // a profile that lacks an option (the three reads have no default)
  MotionFixture g(kMcu + "[skew_correction]\n[skew_correction mine]\nxy_skew: 0.1\nxz_skew: 0.2\n");
  KC_CHECK_EQ(what_of([&] { load_skew(g); }), std::string("Option 'yz_skew' in section 'skew_correction mine' must be specified"));
  CHECK(g.printer->lookup_object("skew_correction", nullptr) == nullptr);   // the failed load left nothing behind
}

KC_TEST(motion_skew_connect_installs_transform) {   // K/extras/skew_correction.py:38-40, 62-65 (set_move_transform with force=True)
  // the next transform is the toolhead when only that is registered, and none when nothing is
  {
    MotionFixture f(kMcu + "[skew_correction]\n");
    std::shared_ptr<GCodeMoveImpl> gm = load_gcode_move(f);
    std::shared_ptr<PrinterSkew> skew = load_skew(f);
    CHECK(gm != nullptr && skew != nullptr);
    if (!gm || !skew) return;
    skew->handle_connect();
    CHECK(gm->move_transform() == static_cast<MoveTransform*>(skew.get()));
    CHECK(skew->next_transform() == nullptr);
  }
  {
    MotionFixture f(kMcu + "[skew_correction]\n");
    std::shared_ptr<GCodeMoveImpl> gm = load_gcode_move(f);
    std::shared_ptr<FakeToolHead> th = add_toolhead(f);
    std::shared_ptr<PrinterSkew> skew = load_skew(f);
    CHECK(gm != nullptr && skew != nullptr);
    if (!gm || !skew) return;
    skew->handle_connect();
    CHECK(skew->next_transform() == static_cast<MoveTransform*>(th.get()));
    CHECK(skew->get_position() == (std::vector<double>{5., 6., 7., 8.}));
  }
  // with a transform of its own in place: the skew goes in front of it
  MotionFixture f(kMcu + "[skew_correction]\n");
  std::shared_ptr<GCodeMoveImpl> gm = load_gcode_move(f);
  FakeTransform fake({10., 20., 30., 40.});
  CHECK(gm != nullptr);
  if (!gm) return;
  CHECK(gm->set_move_transform(&fake) == nullptr);
  std::shared_ptr<PrinterSkew> skew = load_skew(f);
  CHECK(skew != nullptr);
  if (!skew) return;
  skew->handle_connect();
  CHECK(gm->move_transform() == static_cast<MoveTransform*>(skew.get()));
  CHECK(skew->next_transform() == &fake);
  // calc_unskew (:54-58) with all three factors at 0.: the position of the next transform
  CHECK(skew->get_position() == (std::vector<double>{10., 20., 30., 40.}));
  KC_CHECK_EQ(what_of([&] { skew->move({1., 2., 3., 4.}, 5.); }), std::string("PrinterSkew.move: plan 3"));
  // the second connect: force=True, so no ConfigError (the skew is now its own next transform: get_position is not called again)
  KC_CHECK_EQ(what_of([&] { skew->handle_connect(); }), std::string());
}

KC_TEST(motion_exclude_constructor_rows) {   // F2a 4.17: gcode_move is loaded BEFORE the handlers (K/extras/exclude_object.py:15-18)
  const std::string tail = "event_handler|klippy:connect|ExcludeObject._handle_connect";
  std::vector<std::string> tail_rows = {tail, "event_handler|virtual_sdcard:reset_file|ExcludeObject._reset_file"};
  for (const CmdRow& c : kExcludeCommands) tail_rows.push_back(std::string("gcode_cmd|") + c.cmd + "|" + c.owner);
  {
    MotionFixture f(kMcu + "[exclude_object]\n");
    const size_t n0 = f.rows().size();
    const size_t tracked0 = acc_flat(f).size();
    std::shared_ptr<ExcludeObject> eo = load_exclude(f);
    CHECK(eo != nullptr);
    if (!eo) return;
    std::vector<std::string> want = {"load_object|exclude_object|Printer._read_config"};
    for (const std::string& r : gcode_move_rows("load_object|gcode_move|ExcludeObject.__init__")) want.push_back(r);
    for (const std::string& r : tail_rows) want.push_back(r);
    KC_CHECK_EQ(evs(delta(f, n0)), want);
    KC_CHECK_EQ(acc_flat(f).size(), tracked0);   // the constructor reads no option
    CHECK(eo->has_get_status());
    KC_CHECK_EQ(std::string(eo->class_label()), std::string("ExcludeObject"));
  }
  // gcode_move loaded before: the load inside the constructor is a hit
  MotionFixture f(kMcu + "[exclude_object]\n");
  CHECK(load_gcode_move(f) != nullptr);
  const size_t n0 = f.rows().size();
  CHECK(load_exclude(f) != nullptr);
  std::vector<std::string> want = {"load_object|exclude_object|Printer._read_config", "load_hit|gcode_move|ExcludeObject.__init__"};
  for (const std::string& r : tail_rows) want.push_back(r);
  KC_CHECK_EQ(evs(delta(f, n0)), want);
}

KC_TEST(motion_exclude_connect_lookup) {   // K/extras/exclude_object.py:59-60: the connect handler looks the toolhead up and nothing else
  MotionFixture f(kMcu + "[exclude_object]\n");
  std::shared_ptr<ExcludeObject> eo = load_exclude(f);
  CHECK(eo != nullptr);
  if (!eo) return;
  std::shared_ptr<GCodeMoveImpl> gm = f.printer->lookup_as<GCodeMoveImpl>("gcode_move");
  CHECK(gm != nullptr);
  if (!gm) return;
  // no toolhead registered: the lookup fails the way lookup_object does
  KC_CHECK_EQ(what_of([&] { eo->handle_connect(); }), std::string("Unknown config object 'toolhead'"));
  std::shared_ptr<FakeToolHead> th = add_toolhead(f);
  const size_t n0 = f.rows().size();
  KC_CHECK_EQ(what_of([&] { eo->handle_connect(); }), std::string());
  CHECK(eo->toolhead() == th);
  CHECK(gm->move_transform() == nullptr);   // the transform is installed at command time only
  CHECK(evs(delta(f, n0)).empty());         // a lookup writes no row
  check_help(f, kExcludeCommands);
}
