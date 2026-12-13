// SPDX-License-Identifier: GPL-3.0-only
// Motion N.4 (contract 4.17; F2a 4.8, 4.20, 5.8; K/extras/motion_report.py:133-151, query_endstops.py:7-22, homing.py:238-243): PrinterMotionReport, QueryEndstops and
// PrinterHoming. Unit prefixes motion_report_, motion_query_endstops_ and motion_homing_.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/homing_impl.h"
#include "../../../src/kc/motion/motion_report_impl.h"
#include "../../../src/kc/motion/query_endstops_impl.h"
#include "../../../src/kc/motion/stepper_impl.h"
#include <ph/kc/chips.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

template <class T> std::shared_ptr<T> load_unit(MotionFixture& f, const std::string& section) {
  ModulePtr m = f.printer->load_object(f.root, section, Printer::OnMissing::Raise, lbl::PrinterReadConfig);
  return std::dynamic_pointer_cast<T>(m);
}

std::unique_ptr<McuStepperImpl> make_stepper(MotionFixture& f, const std::string& name, const std::string& step, const std::string& dir, double rotation_distance) {
  KcPinParams& sp = f.printer->pins().lookup_pin(step, true); KcPinParams& dp = f.printer->pins().lookup_pin(dir, true);
  return std::make_unique<McuStepperImpl>(*f.printer, name, sp, dp, rotation_distance, 12800.0, std::nullopt);
}

// the recorded mux registrations of the webhooks fake as "<path>|<key>|<value>"
std::vector<std::string> mux_texts(MotionFixture& f) {
  std::vector<std::string> out;
  for (const auto& m : f.webhooks().muxes) out.push_back(m.path + "|" + m.key + "|" + m.value);
  return out;
}

struct DummyEndstop : PinObject {};

}  // namespace

KC_TEST(motion_report_constructor_rows) {   // F2a 4.9 listing T#3701-3704
  MotionFixture f(kMcu); size_t n0 = f.rows().size(); size_t t0 = acc_flat(f).size();
  std::shared_ptr<PrinterMotionReport> mr = load_unit<PrinterMotionReport>(f, "motion_report"); CHECK(mr != nullptr);
  KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"load_object|motion_report|Printer._read_config", "event_handler|klippy:connect|PrinterMotionReport._connect",
      "event_handler|klippy:shutdown|PrinterMotionReport._shutdown"}));
  KC_CHECK_EQ(acc_flat(f).size(), t0);   // the constructor reads no option
  CHECK(mr->has_get_status()); KC_CHECK_EQ(std::string(mr->class_label()), std::string("PrinterMotionReport"));
}

KC_TEST(motion_report_register_stepper_endpoints) {   // F2a 4.20, 5.8: one mux endpoint per stepper, webhooks leave no E row
  MotionFixture f(kMcu + kStepperX + kStepperY + kExtruder);
  std::shared_ptr<PrinterMotionReport> mr = load_unit<PrinterMotionReport>(f, "motion_report");
  std::unique_ptr<McuStepperImpl> x = make_stepper(f, "stepper_x", "PE2", "!PE3", 40.0), y = make_stepper(f, "stepper_y", "PE5", "!PE6", 40.0),
                                  e = make_stepper(f, "extruder", "PD7", "!PD8", 5.57);
  size_t n0 = f.rows().size();
  Config xc = f.root.getsection("stepper_x"), yc = f.root.getsection("stepper_y"), ec = f.root.getsection("extruder");
  mr->register_stepper(xc, *x); mr->register_stepper(yc, *y); mr->register_stepper(ec, *e);
  KC_CHECK_EQ(mux_texts(f), (std::vector<std::string>{"motion_report/dump_stepper|name|stepper_x", "motion_report/dump_stepper|name|stepper_y",
      "motion_report/dump_stepper|name|extruder"}));
  CHECK(f.webhooks().endpoints.empty());
  KC_CHECK_EQ(delta(f, n0).size(), static_cast<size_t>(0));   // F2a 5.8: webhooks registrations write no E row
}

KC_TEST(motion_query_endstops_constructor) {   // F2a 4.20
  MotionFixture f(kMcu); size_t n0 = f.rows().size();
  std::shared_ptr<QueryEndstops> qe = load_unit<QueryEndstops>(f, "query_endstops"); CHECK(qe != nullptr);
  KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"load_object|query_endstops|Printer._read_config", "gcode_cmd|QUERY_ENDSTOPS|QueryEndstops.cmd_QUERY_ENDSTOPS",
      "gcode_cmd|M119|QueryEndstops.cmd_QUERY_ENDSTOPS"}));
  KC_CHECK_EQ(f.webhooks().endpoints, (std::vector<std::string>{"query_endstops/status"}));
  CHECK(f.webhooks().muxes.empty());
  // the help rule: QUERY_ENDSTOPS passes its cmd_QUERY_ENDSTOPS_help, M119 passes none
  f.printer->gcode().registry().set_ready(true);
  const auto& reg = f.printer->gcode().registry();
  CHECK(reg.find("QUERY_ENDSTOPS") != nullptr && reg.find("M119") != nullptr);
  KC_CHECK_EQ(reg.find("QUERY_ENDSTOPS")->help.value_or("<none>"), std::string("Report on the status of each endstop"));
  CHECK(!reg.find("M119")->help.has_value());
  CHECK(qe->has_get_status()); KC_CHECK_EQ(std::string(qe->class_label()), std::string("QueryEndstops"));
  CHECK(qe->endstops().empty());
}

KC_TEST(motion_query_endstops_register_order) {   // K/extras/query_endstops.py:20-22
  MotionFixture f(kMcu); std::shared_ptr<QueryEndstops> qe = load_unit<QueryEndstops>(f, "query_endstops");
  std::shared_ptr<PinObject> a = std::make_shared<DummyEndstop>(), b = std::make_shared<DummyEndstop>(), c = std::make_shared<DummyEndstop>();
  qe->register_endstop(a, "x"); qe->register_endstop(b, "y"); qe->register_endstop(c, "z");
  const auto& es = qe->endstops();
  KC_CHECK_EQ(es.size(), static_cast<size_t>(3));
  KC_CHECK_EQ(es[0].second, std::string("x")); KC_CHECK_EQ(es[1].second, std::string("y")); KC_CHECK_EQ(es[2].second, std::string("z"));
  CHECK(es[0].first == a && es[1].first == b && es[2].first == c);
}

KC_TEST(motion_homing_g28_row) {   // F2a 4.8
  MotionFixture f(kMcu); size_t n0 = f.rows().size(); size_t t0 = acc_flat(f).size();
  std::shared_ptr<PrinterHoming> h = load_unit<PrinterHoming>(f, "homing"); CHECK(h != nullptr);
  KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"load_object|homing|Printer._read_config", "gcode_cmd|G28|PrinterHoming.cmd_G28"}));
  KC_CHECK_EQ(acc_flat(f).size(), t0);   // the tracker is untouched
  CHECK(!h->has_get_status()); KC_CHECK_EQ(std::string(h->class_label()), std::string("PrinterHoming"));
  // G28 is not a when_not_ready command: the active table does not hold it before set_ready
  CHECK(f.printer->gcode().registry().find("G28") == nullptr);
  f.printer->gcode().registry().set_ready(true);
  const auto& reg = f.printer->gcode().registry();
  CHECK(reg.find("G28") != nullptr); CHECK(!reg.find("G28")->help.has_value());
}
