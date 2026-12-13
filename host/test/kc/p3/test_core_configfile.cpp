// SPDX-License-Identifier: GPL-3.0-only
// ConfigFileObject getters and tracker (contract 4.8, configfile.py:466-519): the SAVE_CONFIG registration, the shared access tracker and the deprecation log.
#include "../kctest.h"
#include "p3_testenv.h"
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// each E line reduced to <ev>|<a>|<b>: a the first present of name event cmd op msg k, b the value of owner or by (empty when absent or null)
std::vector<std::string> evs(const std::vector<std::string>& rows) {
    std::vector<std::string> out;
    for (const std::string& line : rows) {
        nlohmann::json j = nlohmann::json::parse(line);
        std::string a, b;
        for (const char* k : {"name", "event", "cmd", "op", "msg", "k"}) {
            if (!j.contains(k)) continue;
            a = j[k].is_string() ? j[k].get<std::string>() : j[k].dump();
            break;
        }
        for (const char* k : {"owner", "by"}) {
            if (!j.contains(k) || j[k].is_null()) continue;
            b = j[k].get<std::string>();
            break;
        }
        out.push_back(j["ev"].get<std::string>() + "|" + a + "|" + b);
    }
    return out;
}

// the E rows from index n0
std::vector<std::string> delta(TestPrinter& tp, size_t n0) {
    auto all = tp.e_rows();
    return std::vector<std::string>(all.begin() + static_cast<std::ptrdiff_t>(n0), all.end());
}

}  // namespace

KC_TEST(core_configfile_save_config_row) { TestPrinter tp(""); size_t n0 = tp.e_rows().size(); auto cf = std::make_shared<ConfigFileObject>(*tp.printer, load_text(tp.env, "[sec]\nopt: 1\n"));   // configfile.py:252; E row 15 of the old tape
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"gcode_cmd|SAVE_CONFIG|ConfigAutoSave.cmd_SAVE_CONFIG"})); KC_CHECK_EQ(std::string(cf->class_label()), std::string("PrinterConfig")); CHECK(cf->has_get_status());
  tp.printer->send_event("klippy:ready"); KC_CHECK_EQ(*tp.printer->gcode().registry().find("SAVE_CONFIG")->help, std::string("Overwrite config file and restart")); }   // registered with when_not_ready false: only the ready table holds it
KC_TEST(core_configfile_shared_tracker) { TestPrinter tp(""); auto cf = std::make_shared<ConfigFileObject>(*tp.printer, load_text(tp.env, "[sec]\nopt: 1\n"));
  Config root = cf->read_main_config(); KC_CHECK_EQ(root.get_name(), std::string("printer")); KC_CHECK_EQ(root.getsection("sec").getint("opt").i, (int64_t)1);
  CHECK(cf->tracker().contains("sec", "opt")); CHECK(cf->settings().empty()); CHECK(cf->loaded().config != nullptr); }
KC_TEST(core_configfile_deprecation_warnings) { TestPrinter tp(""); auto r = tp.root("[sec]\nold: 1\n"); auto& w = r.cf->deprecations().status_warnings(); Config s = r.cfg.getsection("sec");   // F1 3.2 and 3.5 texts
  s.deprecate("old"); s.deprecate("old"); KC_CHECK_EQ(w.size(), (size_t)1); KC_CHECK_EQ(w[0].message, std::string("Option 'old' in section 'sec' is deprecated."));   // the same key and text twice: one record
  s.deprecate("old", std::string("x")); KC_CHECK_EQ(w.size(), (size_t)2); KC_CHECK_EQ(w[1].message, std::string("Value 'x' in option 'old' in section 'sec' is deprecated."));
  s.deprecate("absent"); KC_CHECK_EQ(w.size(), (size_t)2);   // an absent option adds nothing
  r.cf->runtime_warning("hello"); KC_CHECK_EQ(w.size(), (size_t)3); KC_CHECK_EQ(w[0].type, std::string("runtime_warning")); KC_CHECK_EQ(w[0].message, std::string("hello")); }   // runtime warnings come first
