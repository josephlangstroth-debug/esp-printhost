// SPDX-License-Identifier: GPL-3.0-only
// ConfigFileObject::get_status (contract 4.9, configfile.py:457-458, 499-536): the key order, the merged config built once at read_main_config (regular
// text, then the autosave block; every value the raw text), the three warning shapes, the typed settings, and the cfg hash of the S record over the real
// status (the same value as W.5's vector).
#include "../kctest.h"
#include "p4_testenv.h"
#include "wrt_testenv.h"
#include <memory>
#include <string>
#include <vector>
#include <ph/kc/chan_json.h>
#include <ph/kc/chan_s.h>
#include <ph/kc/config.h>
#include <ph/kc/configfile.h>
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
using namespace ph::kc;

namespace {
// AUTOSAVE_HEADER of configfile.py:238-241
const char* const kHdr = "\n#*# <---------------------- SAVE_CONFIG ---------------------->\n#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n";
std::string st(ConfigFileObject& cf) { std::string o; chan::json_status(o, cf.get_status(0.0), false); return o; }
}  // namespace

KC_TEST(p4wrt_configfile_status_key_order) {
    TestPrinter tp("");
    auto r = tp.root("[sec]\nopt: 1\n");
    std::vector<std::string> k;
    StatusVal v = r.cf->get_status(0.0);
    for (const auto& e : v.entries()) k.push_back(e.first);
    KC_CHECK_EQ(k, (std::vector<std::string>{"config", "warnings", "save_config_pending", "save_config_pending_items", "settings"}));
}

KC_TEST(p4wrt_configfile_status_config_dict) {
    TestPrinter tp("");
    const std::string text = std::string("[sec]\nopt: 1\nrate: 0.5\n") + kHdr + "#*# [saved]\n#*# val = 3\n";
    auto early = std::make_shared<ConfigFileObject>(*tp.printer, load_text(tp.env, text));
    // nothing before read_main_config
    KC_CHECK_EQ(st(*early), wr_S("{\"config\":{},\"warnings\":[],\"save_config_pending\":false,\"save_config_pending_items\":{},\"settings\":{}}"));
    early->read_main_config();
    // the merged config: regular text, then the autosave block; every value is the raw text
    KC_CHECK_EQ(st(*early), wr_S("{\"config\":{\"sec\":{\"opt\":\"1\",\"rate\":\"0.5\"},\"saved\":{\"val\":\"3\"}},\"warnings\":[],\"save_config_pending\":false,\"save_config_pending_items\":{},\"settings\":{}}"));
}

KC_TEST(p4wrt_configfile_status_warnings_shapes) {
    TestPrinter tp("");
    auto r = tp.root("[sec]\nold: 1\n");
    Config s = r.cfg.getsection("sec");
    r.cf->runtime_warning("hello");
    s.deprecate("old");
    s.deprecate("old", std::string("x"));
    KC_CHECK_EQ(st(*r.cf).substr(st(*r.cf).find("\"warnings\"")), wr_S("\"warnings\":[{\"type\":\"runtime_warning\",\"message\":\"hello\"},{\"type\":\"deprecated_option\",\"message\":\"Option 'old' in section 'sec' is deprecated.\",\"section\":\"sec\",\"option\":\"old\"},{\"type\":\"deprecated_value\",\"value\":\"x\",\"message\":\"Value 'x' in option 'old' in section 'sec' is deprecated.\",\"section\":\"sec\",\"option\":\"old\"}],\"save_config_pending\":false,\"save_config_pending_items\":{},\"settings\":{}}"));
}

KC_TEST(p4wrt_configfile_status_settings_kinds) {
    TestPrinter tp("");
    auto r = tp.root("[sec]\nopt: 1\nrate: 0.5\nrows: 1, 2\n");
    Config s = r.cfg.getsection("sec");
    s.getint("opt");
    s.getfloat("rate");
    s.getintlist("rows");
    r.cf->check_unused_options(r.cfg);
    // typed values; a Tuple is a List
    KC_CHECK_EQ(st(*r.cf).substr(st(*r.cf).find("\"settings\"")), wr_S("\"settings\":{\"sec\":{\"opt\":1,\"rate\":{\"f\":\"0x1.0000000000000p-1\"},\"rows\":[1,2]}}}"));
}

KC_TEST(p4wrt_s_cfg_from_real_configfile) {
    TestPrinter tp("");
    auto r = tp.root("[sec]\nopt: 1\n");
    tp.printer->registry().set("gcode", nullptr);
    tp.rec.s.enable(true);
    tp.printer->write_s_record(0, "G90");
    // the same hash as W.5's vector: the real status equals the fake one
    KC_CHECK_EQ(std::string(tp.rec.s.lines().at(0)), wr_S("{\"i\":0,\"cmd\":\"G90\",\"status\":{},\"pt\":null,\"cpos\":null,\"cfg\":\"1a9101209e1c6f4c99a1b1de4ff382962af129b30fa6baecb285a485d6da922f\"}"));
}
