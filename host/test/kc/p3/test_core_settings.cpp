// SPDX-License-Identifier: GPL-3.0-only
// check_unused_options, the settings list it builds, and the settings and objects writers (contract 4.8, 4.13, 5.2; klippy.py:127, configfile.py:430-452).
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/kc/chan_cfg.h>
#include <ph/kc/errors.h>
#include <ph/kc/registry.h>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace ph::kc;

namespace {

// the what() of the std::exception that f throws, "" when none
std::string what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

struct TestMod : Module {
    explicit TestMod(std::string l) : label(std::move(l)) {}
    const char* class_label() const override { return label.c_str(); }
    std::string label;
};

// rewinds f, reads it to the end into a string and closes it
std::string read_all(std::FILE* f) {
    std::rewind(f);
    std::string out;
    char buf[256];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return out;
}

}  // namespace

KC_TEST(core_configfile_check_unused_texts) { TestPrinter tp(""); auto r = tp.root("[known]\na: 1\nb: 2\n[Ghost Town]\nq: 1\n"); auto& cf = r.cf; Config& root = r.cfg;   // klippy.py:127; configfile.py:430-452; first problem, section lower-cased
  root.getsection("known").getint("a");
  KC_CHECK_EQ(what_of([&] { cf->check_unused_options(root); }), std::string("Option 'b' is not valid in section 'known'")); CHECK(cf->settings().empty() && !cf->tracker().items().empty());   // a failure clears nothing
  root.getsection("known").getint("b");
  KC_CHECK_EQ(what_of([&] { cf->check_unused_options(root); }), std::string("Section 'ghost town' is not a valid config section"));
  tp.printer->registry().set("Ghost Town", std::make_shared<TestMod>("T")); KC_CHECK_EQ(what_of([&] { cf->check_unused_options(root); }), std::string("Section 'ghost town' is not a valid config section"));   // an object registered with capitals never matches (C17)
  tp.printer->registry().set("ghost town", std::make_shared<TestMod>("T")); KC_CHECK_EQ(what_of([&] { cf->check_unused_options(root); }), std::string("Option 'q' is not valid in section 'ghost town'"));   // the name is valid, the unread option is not
  root.getsection("Ghost Town").getint("q"); cf->check_unused_options(root); KC_CHECK_EQ(cf->settings().size(), (size_t)3); }   // known.a, known.b, ghost town.q
KC_TEST(core_configfile_settings_order) { TestPrinter tp(""); auto r = tp.root("[known]\nb: 2\na: 1\n[Mixed Case]\nx: 1\n[other]\nz: 3\n"); auto& cf = r.cf; Config& root = r.cfg;   // contract 5.2: grouped by section at first access, acc = flat index, file = defined in some section of the merged config
  root.getsection("known").getint("b"); root.getsection("other").getint("z"); root.getsection("known").getint("a"); root.getsection("known").getint("c", PyVal::integer(9)); root.getsection("Mixed Case").getint("x");
  cf->check_unused_options(root); auto& s = cf->settings(); KC_CHECK_EQ(s.size(), (size_t)5);
  auto line = [&](size_t i) { return s[i].section + "|" + s[i].option + "|" + std::to_string(s[i].access_index) + "|" + (s[i].in_file ? "1" : "0"); };
  KC_CHECK_EQ(line(0), std::string("known|b|0|1")); KC_CHECK_EQ(line(1), std::string("known|a|2|1")); KC_CHECK_EQ(line(2), std::string("known|c|3|0")); KC_CHECK_EQ(line(3), std::string("other|z|1|1")); KC_CHECK_EQ(line(4), std::string("mixed case|x|4|1"));
  CHECK(cf->tracker().items().empty()); CHECK(s[2].value.kind == PyVal::Kind::Int && s[2].value.i == 9); }   // the tracker is cleared on success, as Klipper does
KC_TEST(core_configfile_settings_sources) {   // contract 5.2: the autosave block, [DEFAULT] and a repeated read (the c01-c04 scenarios depend on all three)
  const std::string auto_hdr = "\n#*# <---------------------- SAVE_CONFIG ---------------------->\n#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n";   // ph/cfg/autosave.h
  TestPrinter tp(""); auto r = tp.root("[DEFAULT]\ndopt: 4\n[sec]\nr: 1\n" + auto_hdr + "#*# [sec]\n#*# ao = 7\n#*# aunread = 8\n"); Config s = r.cfg.getsection("sec");
  s.getint("r"); s.getint("ao"); s.getint("dopt"); s.getint("twice", PyVal::integer(1)); s.getint("twice", PyVal::integer(2));   // aunread is never read
  r.cf->check_unused_options(r.cfg); auto& v = r.cf->settings();   // (a) an unread autosave option is no "Option 'aunread' is not valid" error and has no settings line
  KC_CHECK_EQ(v.size(), (size_t)4); auto line = [&](size_t i) { return v[i].option + "|" + std::to_string(v[i].access_index) + "|" + (v[i].in_file ? "1" : "0") + "|" + std::to_string(v[i].value.i); };
  KC_CHECK_EQ(line(0), std::string("r|0|1|1")); KC_CHECK_EQ(line(1), std::string("ao|1|1|7"));   // (b) an autosave-only option that is read: in_file true
  KC_CHECK_EQ(line(2), std::string("dopt|2|1|4"));   // (c) a [DEFAULT] option read through a section: in_file true
  KC_CHECK_EQ(line(3), std::string("twice|3|0|2")); }   // (d) one line at the first position, the last value; not in the file
KC_TEST(core_cfg_writers_shapes) { std::vector<SettingLine> v = {{"mcu", "serial", PyVal::str("/dev/example"), 0, true}, {"mcu", "baud", PyVal::integer(250000), 1, false}, {"stepper_x", "gear_ratio", PyVal::tuple({}), 57, false}, {"fan", "max_power", PyVal::real(1.0), 58, false}};   // the four shape lines of contract 5.2
  std::FILE* f = std::tmpfile(); chan::write_settings_jsonl(f, v);
  KC_CHECK_EQ(read_all(f), std::string("{\"i\":0,\"sec\":\"mcu\",\"opt\":\"serial\",\"ty\":\"str\",\"val\":\"/dev/example\",\"acc\":0,\"file\":true}\n" "{\"i\":1,\"sec\":\"mcu\",\"opt\":\"baud\",\"ty\":\"int\",\"val\":250000,\"acc\":1,\"file\":false}\n"
    "{\"i\":2,\"sec\":\"stepper_x\",\"opt\":\"gear_ratio\",\"ty\":\"tuple\",\"val\":[],\"acc\":57,\"file\":false}\n" "{\"i\":3,\"sec\":\"fan\",\"opt\":\"max_power\",\"ty\":\"float\",\"val\":{\"f\":\"0x1.0000000000000p+0\"},\"acc\":58,\"file\":false}\n"));
  ModuleRegistry r; r.add("gcode", std::make_shared<TestMod>("GCodeDispatch")); r.add("adc_temperature", nullptr); std::FILE* g2 = std::tmpfile(); chan::write_objects_jsonl(g2, r);
  KC_CHECK_EQ(read_all(g2), std::string("{\"i\":0,\"name\":\"gcode\",\"cls\":\"GCodeDispatch\"}\n" "{\"i\":1,\"name\":\"adc_temperature\",\"cls\":\"NoneType\"}\n")); }
