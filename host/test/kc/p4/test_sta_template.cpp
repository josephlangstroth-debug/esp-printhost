// SPDX-License-Identifier: GPL-3.0-only
// p4sta_template_* (contract 4.11, D10, 7.2; K/extras/gcode_macro.py 62-96; F3 0.5): the GCodeTemplate handle of PrinterGCodeMacroObj (load_template_handle and
// load_template over it, the missing-option ConfigError, the plan 4 throw of a non-empty run, the one counted line of an empty run) and the GCodeMacro status
// shell (the macro variables are plan 4's).
#include "../kctest.h"
#include "sta_testenv.h"
#include <ph/kc/config.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_macro.h>
#include <cstdint>
#include <memory>
#include <string>

using namespace ph::kc;

KC_TEST(p4sta_template_handle_text_and_default) {   // gcode_macro.py:90-96: a default of "" is not None, so a missing option reads ""
  StaMisc t("[printer]\n[probe_like]\nactivate_gcode: G90\n[gcode_macro M1]\ngcode:\n  G90\n"); auto gm = t.p().load_as<PrinterGCodeMacro>(t.root.cfg, "gcode_macro", ph::kc::lbl::Anon); Config c = t.root.cfg.getsection("probe_like");
  auto a = gm->load_template_handle(c, "activate_gcode", std::string("")); KC_CHECK_EQ(a->text(), std::string("G90")); auto d = gm->load_template_handle(c, "deactivate_gcode", std::string("")); KC_CHECK_EQ(d->text(), std::string("")); }

KC_TEST(p4sta_template_load_template_returns_the_handle_text) {
  StaMisc t("[printer]\n[probe_like]\nactivate_gcode: G90\n[gcode_macro M1]\ngcode:\n  G90\n"); auto gm = t.p().load_as<PrinterGCodeMacro>(t.root.cfg, "gcode_macro", ph::kc::lbl::Anon); Config c = t.root.cfg.getsection("probe_like");
  KC_CHECK_EQ(gm->load_template(c, "activate_gcode"), std::string("G90")); KC_CHECK_EQ(gm->load_template(c, "deactivate_gcode", std::string("")), std::string("")); }

KC_TEST(p4sta_template_missing_option_error_is_unchanged) {   // the text that test_core_config.cpp:28 pins for Config::getint; get raises the same text
  StaMisc t("[printer]\n[probe_like]\nactivate_gcode: G90\n[gcode_macro M1]\ngcode:\n  G90\n"); auto gm = t.p().load_as<PrinterGCodeMacro>(t.root.cfg, "gcode_macro", ph::kc::lbl::Anon); Config c = t.root.cfg.getsection("probe_like");
  KC_CHECK_EQ(sta_what([&] { gm->load_template_handle(c, "deactivate_gcode"); }), std::string("ConfigError|Option 'deactivate_gcode' in section 'probe_like' must be specified")); }

KC_TEST(p4sta_template_nonempty_run_names_plan4) {   // D10: a non-empty template is plan 4's macro store
  StaMisc t("[printer]\n[probe_like]\nactivate_gcode: G90\n[gcode_macro M1]\ngcode:\n  G90\n"); auto gm = t.p().load_as<PrinterGCodeMacro>(t.root.cfg, "gcode_macro", ph::kc::lbl::Anon); Config c = t.root.cfg.getsection("probe_like");
  auto a = gm->load_template_handle(c, "activate_gcode", std::string("")); KC_CHECK_EQ(sta_what([&] { a->run_gcode_from_command(); }), std::string("NotPortedError|GCodeTemplate.run_gcode_from_command: plan 4")); }

KC_TEST(p4sta_template_macro_object_status_names_plan4) {   // GCodeMacro.get_status: the variables dict lives in plan 4's macro store
  StaMisc t("[printer]\n[probe_like]\nactivate_gcode: G90\n[gcode_macro M1]\ngcode:\n  G90\n"); auto gm = t.p().load_as<PrinterGCodeMacro>(t.root.cfg, "gcode_macro", ph::kc::lbl::Anon); Config c = t.root.cfg.getsection("probe_like");
  ModulePtr m = t.load("gcode_macro M1"); CHECK(m != nullptr && m->has_get_status()); if (m) KC_CHECK_EQ(sta_what([&] { m->get_status(0.0); }), std::string("NotPortedError|GCodeMacro.get_status: plan 4")); }

KC_TEST(p4sta_template_empty_run_is_one_counted_line) {   // probe.py:524-537 with the default empty template: run_script_from_command("") is one line that goes through cmd_default and counts (F3 0.5)
  StaMisc t("[printer]\n[probe_like]\nactivate_gcode: G90\n[gcode_macro M1]\ngcode:\n  G90\n"); auto gm = t.p().load_as<PrinterGCodeMacro>(t.root.cfg, "gcode_macro", ph::kc::lbl::Anon); Config c = t.root.cfg.getsection("probe_like");
  t.p().gcode().runtime().set_ready();   // cmd_default of the library answers an empty line only when ready (gcode.py cmd_default order)
  auto d = gm->load_template_handle(c, "deactivate_gcode", std::string("")); const int64_t g0 = t.p().recorders().gline; d->run_gcode_from_command();
  KC_CHECK_EQ(t.p().recorders().gline, g0 + 1); d->run_gcode_from_command(); KC_CHECK_EQ(t.p().recorders().gline, g0 + 2); }
