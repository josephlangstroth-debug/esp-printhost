// SPDX-License-Identifier: GPL-3.0-only
// ConfigFileObject::get_status (contract 4.9, configfile.py:457-458, 499-536): the key order, the merged config built once at read_main_config (regular
// text, then the autosave block; every value the raw text), the three warning shapes, the typed settings, and the cfg hash of the S record over the real
// status (the same value as W.5's vector). set, remove_section and the pending state (D12, configfile.py:317-343): they act on the autosave block alone.
#include "../kctest.h"
#include "p4_testenv.h"
#include "wrt_testenv.h"
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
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
// the two pending keys of the status, as JSON text
std::string items(ConfigFileObject& cf) {
    std::string o = st(cf);
    size_t p = o.find("\"save_config_pending\"");
    return o.substr(p, o.find(",\"settings\"") - p);
}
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

KC_TEST(p4wrt_configfile_set_str_forms) {
    TestPrinter tp("");
    auto r = tp.root("[sec]\nopt: 1\n");
    const std::pair<PyVal, const char*> c[] = {{PyVal::integer(5), "5"}, {PyVal::real(0.1), "0.1"}, {PyVal::real(1e-07), "1e-07"}, {PyVal::real(3.0), "3.0"},
                                               {PyVal::boolean(true), "True"}, {PyVal::none(), "None"}, {PyVal::str("a b"), "a b"}};
    std::string want = "\"save_config_pending\":true,\"save_config_pending_items\":{\"s\":{";
    for (size_t k = 0; k < 7; k++) {
        r.cf->set("s", "o" + std::to_string(k), c[k].first);
        want += std::string(k ? "," : "") + "\"o" + std::to_string(k) + "\":\"" + c[k].second + "\"";
    }
    KC_CHECK_EQ(items(*r.cf), want + "}}");
    bool threw = false;
    try {
        r.cf->set("s", "t", PyVal::tuple({PyVal::integer(1)}));
    } catch (const std::logic_error&) {
        threw = true;
    }
    KC_CHECK_EQ(threw, true);   // str(value): Python reprs; no caller sets a tuple
}

KC_TEST(p4wrt_configfile_set_pending_order) {
    TestPrinter tp("");
    auto r = tp.root("[sec]\nopt: 1\n");
    r.cf->set("bed_mesh preload", "points", PyVal::str("0.1"));
    r.cf->set("skew x", "a", PyVal::str("1"));
    r.cf->set("bed_mesh preload", "extra", PyVal::str("2"));
    r.cf->set("bed_mesh preload", "points", PyVal::str("0.3"));
    // an existing section and option keep their place and take the new value
    KC_CHECK_EQ(items(*r.cf), wr_S("\"save_config_pending\":true,\"save_config_pending_items\":{\"bed_mesh preload\":{\"points\":\"0.3\",\"extra\":\"2\"},\"skew x\":{\"a\":\"1\"}}"));
}

KC_TEST(p4wrt_configfile_remove_section_cases) {
    TestPrinter tp("");
    auto r = tp.root(std::string("[sec]\nopt: 1\n") + kHdr + "#*# [saved]\n#*# val = 3\n");
    ConfigFileObject& cf = *r.cf;
    cf.remove_section("nosuch");
    cf.remove_section("sec");
    // not in the autosave block: no change (the regular text is not `fileconfig`)
    KC_CHECK_EQ(cf.save_config_pending(), false);
    KC_CHECK_EQ(items(cf), wr_S("\"save_config_pending\":false,\"save_config_pending_items\":{}"));
    cf.remove_section("saved");
    KC_CHECK_EQ(items(cf), wr_S("\"save_config_pending\":true,\"save_config_pending_items\":{\"saved\":null}"));
    // set this session: removed, kept as None
    cf.set("x", "o", PyVal::str("1"));
    cf.remove_section("x");
    KC_CHECK_EQ(items(cf), wr_S("\"save_config_pending\":true,\"save_config_pending_items\":{\"saved\":null,\"x\":null}"));
    // a pending None becomes a new Dict in its place
    cf.set("saved", "val", PyVal::str("9"));
    KC_CHECK_EQ(items(cf), wr_S("\"save_config_pending\":true,\"save_config_pending_items\":{\"saved\":{\"val\":\"9\"},\"x\":null}"));
}

KC_TEST(p4wrt_configfile_save_pending_flag) {
    TestPrinter tp("");
    auto r = tp.root("[sec]\nopt: 1\n");
    KC_CHECK_EQ(r.cf->save_config_pending(), false);
    r.cf->remove_section("nosuch");
    KC_CHECK_EQ(r.cf->save_config_pending(), false);
    r.cf->set("s", "o", PyVal::integer(1));
    KC_CHECK_EQ(r.cf->save_config_pending(), true);
}
