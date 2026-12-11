// SPDX-License-Identifier: GPL-3.0-only
// Mod MD.12 (contract 4.17, 7.1, 3.8; K/extras/input_shaper.py:24-36, 44-48, 60-62, 83-86, 126-166; F2 0.14, 10; scenario m38): the parameter update of
// InputShaperParams, the report text, the non-zero frequency shell (plan 5), and SET_INPUT_SHAPER on the mod chain after connect (the real
// ToolHeadImpl::flush_step_generation, HO-M). The none shaper's tape rows are compared by G5 on m38, not here. Unit prefix p4mod_shaper_.
#include "../kctest.h"
#include "mod_testenv.h"
#include "../../../src/kc/motion/input_shaper_impl.h"
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mod_shaper_report_text) {   // :83-86 with the defaults mzv, 0.0, 0.1 (F2 10)
  MdFixture f(kMdMcu + "[input_shaper]\n"); auto is = md_load<InputShaper>(f, "input_shaper");
  KC_CHECK_EQ(is->shapers()[0].params().report_text(), std::string("shaper_type_x:mzv shaper_freq_x:0.000 damping_ratio_x:0.100000")); KC_CHECK_EQ(is->shapers()[1].params().report_text(), std::string("shaper_type_y:mzv shaper_freq_y:0.000 damping_ratio_y:0.100000"));
}

KC_TEST(p4mod_shaper_report_nan_prints_nan) {   // :24-36, 44-48 (final review): DAMPING_RATIO_X=-nan passes minval and maxval (the comparisons are false) and CPython's %.6f and %.3f print every NaN as "nan", the sign bit included (C prints "-nan"); the frequency field is set directly (a NaN frequency stops at the plan 5 shell before a report)
  MdFixture f(kMdMcu + "[input_shaper]\n"); auto is = md_load<InputShaper>(f, "input_shaper");
  AxisInputShaper& x = is->shapers()[0]; auto g = md_command("SET_INPUT_SHAPER DAMPING_RATIO_X=-nan"); x.update(g); CHECK(std::signbit(x.params().damping_ratio));
  KC_CHECK_EQ(x.params().report_text(), std::string("shaper_type_x:mzv shaper_freq_x:0.000 damping_ratio_x:nan"));
  InputShaperParams p = is->shapers()[1].params(); p.shaper_freq = -std::nan(""); p.damping_ratio = -std::nan("");
  KC_CHECK_EQ(p.report_text(), std::string("shaper_type_y:mzv shaper_freq_y:nan damping_ratio_y:nan"));
}

KC_TEST(p4mod_shaper_update_reads_and_lowercases) {   // :24-36: SHAPER_TYPE wins over SHAPER_TYPE_X, the type is stored lower-case
  MdFixture f(kMdMcu + "[input_shaper]\n"); auto is = md_load<InputShaper>(f, "input_shaper");
  AxisInputShaper& x = is->shapers()[0]; auto g = md_command("SET_INPUT_SHAPER DAMPING_RATIO_X=0.25 SHAPER_FREQ_X=0 SHAPER_TYPE_X=MZV"); x.update(g);
  KC_CHECK_EQ(x.params().shaper_type, std::string("mzv")); KC_CHECK_BITS_EQ(x.params().damping_ratio, 0.25); KC_CHECK_EQ(x.n(), 0);
  auto h = md_command("SET_INPUT_SHAPER SHAPER_TYPE=zv SHAPER_TYPE_X=ei"); x.update(h); KC_CHECK_EQ(x.params().shaper_type, std::string("zv"));
}

KC_TEST(p4mod_shaper_update_partial_on_error) {   // :26-35: the frequency is already assigned when the type is rejected; the text keeps the case as given
  MdFixture f(kMdMcu + "[input_shaper]\n"); auto is = md_load<InputShaper>(f, "input_shaper");
  AxisInputShaper& x = is->shapers()[0]; auto g = md_command("SET_INPUT_SHAPER SHAPER_FREQ_X=40 SHAPER_TYPE_X=Foo");
  KC_CHECK_EQ(md_what_of([&] { x.update(g); }), std::string("Unsupported shaper type: Foo")); KC_CHECK_BITS_EQ(x.params().shaper_freq, 40.0); KC_CHECK_EQ(x.params().shaper_type, std::string("mzv"));
}

KC_TEST(p4mod_shaper_nonzero_freq_is_plan5_shell) {   // contract 7.1: the tables of a non-zero frequency stay a shell, now plan 5
  MdFixture f(kMdMcu + "[input_shaper]\n"); auto is = md_load<InputShaper>(f, "input_shaper");
  InputShaperParams p = is->shapers()[0].params(); p.shaper_freq = 40.; int n; std::vector<double> a, t; KC_CHECK_EQ(md_what_of([&] { p.get_shaper(n, a, t); }), std::string("InputShaperParams.get_shaper: plan 5"));
}

KC_TEST(p4mod_shaper_cmd_report_only) {   // :165-166: no parameter, no update: two respond_info lines, x then y, wrapper count unchanged
  MdFixture f(kMdChain, true); f.identify(); f.connect(); auto is = f.printer->lookup_as<InputShaper>("input_shaper");
  size_t w = is->wrapper_count(); MdReply r = md_run(f, "SET_INPUT_SHAPER"); KC_CHECK_EQ(r.error, std::string());
  KC_CHECK_EQ(r.out, (std::vector<std::string>{"// shaper_type_x:mzv shaper_freq_x:0.000 damping_ratio_x:0.100000", "// shaper_type_y:mzv shaper_freq_y:0.000 damping_ratio_y:0.100000"})); KC_CHECK_EQ(is->wrapper_count(), w);
}

KC_TEST(p4mod_shaper_cmd_with_params) {   // m38: SHAPER_FREQ_X=0 SHAPER_TYPE_X=mzv reads the none shaper through _update_input_shaping, then reports the new values
  MdFixture f(kMdChain, true); f.identify(); f.connect(); auto is = f.printer->lookup_as<InputShaper>("input_shaper");
  MdReply r = md_run(f, "SET_INPUT_SHAPER DAMPING_RATIO_X=0.2 SHAPER_FREQ_X=0 SHAPER_TYPE_X=MZV"); KC_CHECK_EQ(r.error, std::string());
  KC_CHECK_EQ(r.out.size(), (size_t)2); KC_CHECK_EQ(r.out[0], std::string("// shaper_type_x:mzv shaper_freq_x:0.000 damping_ratio_x:0.200000"));
}

KC_TEST(p4mod_shaper_cmd_errors_are_command_errors) {   // :35: a command error with Klipper's text and no report line
  MdFixture f(kMdChain, true); f.identify(); f.connect(); auto is = f.printer->lookup_as<InputShaper>("input_shaper");
  MdReply r = md_run(f, "SET_INPUT_SHAPER SHAPER_TYPE=foo"); KC_CHECK_EQ(r.error, std::string("Unsupported shaper type: foo")); KC_CHECK_EQ(r.out.size(), (size_t)0);
  KC_CHECK_EQ(std::string(md_run(f, "SET_INPUT_SHAPER SHAPER_FREQ_X=-1").error), std::string("Error on 'SET_INPUT_SHAPER SHAPER_FREQ_X=-1': SHAPER_FREQ_X must have minimum of 0.0"));
}
