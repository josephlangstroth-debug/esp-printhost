// SPDX-License-Identifier: GPL-3.0-only
// [delayed_gcode NAME] sections (K/extras/delayed_gcode.py:10-24; F2c 3.5, 7.3, 0.11; contract 4.16 A1, A2, 6.4 row delayed_gcode).
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/gcode_rt/registry.h>
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
#include <ph/kc/events.h>
#include <ph/kc/printer.h>
#include <string>
#include <utility>
#include <vector>

using namespace ph::kc;

namespace {

using Root = TestRoot;

void add_misc(FactoryTable& f) { register_misc_factories(f); }

ModulePtr load(TestPrinter& t, Root& r, const std::string& section) {
    return t.printer->load_object(r.cfg, section, Printer::OnMissing::ReturnNull, "Printer._read_config");
}

std::string hit(const std::string& name, const std::string& by) { return "\"ev\":\"load_hit\",\"name\":\"" + name + "\",\"by\":\"" + by + "\""; }
std::string lo(const std::string& name, const std::string& module, const std::string& by) {
    return "\"ev\":\"load_object\",\"name\":\"" + name + "\",\"module\":\"" + module + "\",\"by\":\"" + by + "\"";
}
std::string gc(const std::string& op, const std::string& cmd, const std::string& owner) {
    return "\"ev\":\"gcode_cmd\",\"op\":\"" + op + "\",\"cmd\":\"" + cmd + "\",\"owner\":\"" + owner + "\"";
}
std::string eh(const std::string& event, const std::string& owner) { return "\"ev\":\"event_handler\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\""; }
std::string inv(const std::string& event, const std::string& owner) { return "\"ev\":\"invoke\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\""; }
std::string tmr(const std::string& op, const std::string& owner, const std::string& wake_hex) {
    return "\"ev\":\"timer\",\"op\":\"" + op + "\",\"owner\":\"" + owner + "\",\"wake\":{\"f\":\"" + wake_hex + "\"}";
}

// the rows from `from` on, each with its `{"i":N,` prefix cut off
std::vector<std::string> bare_rows(const TestPrinter& t, size_t from) {
    std::vector<std::string> out;
    const auto all = t.e_rows();
    for (size_t i = from; i < all.size(); i++) out.push_back(all[i].substr(all[i].find("\"ev\"")));
    return out;
}

// index of the first row from `from` that contains the needle, else -1
int at(const std::vector<std::string>& rows, const std::string& needle, size_t from = 0) {
    for (size_t i = from; i < rows.size(); i++)
        if (rows[i].find(needle) != std::string::npos) return static_cast<int>(i);
    return -1;
}

// number of rows that contain the needle
int count_of(const std::vector<std::string>& rows, const std::string& needle) {
    int n = 0;
    for (const std::string& r : rows)
        if (r.find(needle) != std::string::npos) n++;
    return n;
}

// the five sections of the tests: initial_duration absent, 0, 2.0, 0.1, 2.0
const char* const kFive =
    "[printer]\n\n"
    "[delayed_gcode d1]\ngcode: M117 x\n\n"
    "[delayed_gcode d2]\ngcode: M117 x\ninitial_duration: 0\n\n"
    "[delayed_gcode d3]\ngcode: M117 x\ninitial_duration: 2.0\n\n"
    "[delayed_gcode d4]\ngcode: M117 x\ninitial_duration: 0.1\n\n"
    "[delayed_gcode d5]\ngcode: M117 x\ninitial_duration: 2.0\n";

const char* const kNeverHex = "0x1.1c37937e08000p+53";

// what() of the ConfigError that f throws, "" when none
template <class F> std::string config_error_of(F&& f) {
    try { f(); } catch (const ConfigError& e) { return e.what(); }
    return std::string();
}
}  // namespace

KC_TEST(misc_delayed_event_order) {   // contract 4.16; K/delayed_gcode.py:15-24; F2c 3.5, 7.3
    TestPrinter t(kFive, add_misc);
    Root r = t.root(kFive);
    const char* const names[5] = {"delayed_gcode d1", "delayed_gcode d2", "delayed_gcode d3", "delayed_gcode d4", "delayed_gcode d5"};
    std::vector<std::vector<std::string>> per;
    const size_t m = t.e_rows().size();
    for (int i = 0; i < 5; i++) {
        const size_t before = t.e_rows().size();
        CHECK(load(t, r, names[i]) != nullptr);
        per.push_back(bare_rows(t, before));
    }
    const std::vector<std::string> all = bare_rows(t, m);
    const int h = at(all, eh("klippy:ready", "DelayedGcode._handle_ready"));
    const int u = at(all, gc("register", "UPDATE_DELAYED_GCODE", "<anon>"));
    CHECK(h >= 0);
    CHECK(u >= 0);
    CHECK(h < u);   // Klipper registers the ready handler before the mux
    KC_CHECK_EQ(count_of(all, "\"cmd\":\"UPDATE_DELAYED_GCODE\""), 1);
    KC_CHECK_EQ(count_of(all, eh("klippy:ready", "DelayedGcode._handle_ready")), 5);
    KC_CHECK_EQ(count_of(all, "\"ev\":\"gcode_cmd\""), 1);
    // the first load writes the module object, the others only a hit (delayed_gcode.py:15)
    if (per.size() == 5) {
        CHECK(at(per[0], lo("gcode_macro", "gcode_macro", "DelayedGcode.__init__")) >= 0);
        for (int i = 1; i < 5; i++) {
            CHECK(at(per[i], hit("gcode_macro", "DelayedGcode.__init__")) >= 0);
            KC_CHECK_EQ(at(per[i], "\"ev\":\"load_object\",\"name\":\"gcode_macro\""), -1);
        }
    }
    // the mux command carries its description (delayed_gcode.py:21-24, 42)
    t.printer->gcode().registry().set_ready(true);
    const ph::gc::Entry* e = t.printer->gcode().registry().find("UPDATE_DELAYED_GCODE");
    CHECK(e != nullptr && e->help.has_value());
    if (e && e->help) KC_CHECK_EQ(*e->help, std::string("Update the duration of a delayed_gcode"));
}

KC_TEST(misc_delayed_ready_timers) {   // K/delayed_gcode.py:25-29; F2c 0.11
    TestPrinter t(kFive, add_misc);
    Root r = t.root(kFive);
    const char* const names[5] = {"delayed_gcode d1", "delayed_gcode d2", "delayed_gcode d3", "delayed_gcode d4", "delayed_gcode d5"};
    for (int i = 0; i < 5; i++) CHECK(load(t, r, names[i]) != nullptr);
    const size_t m = t.e_rows().size();
    t.printer->events().run_loop("klippy:ready", [] { return true; });
    const std::vector<std::string> rows = bare_rows(t, m);
    const char* const wakes[5] = {kNeverHex, kNeverHex, "0x1.0000000000000p+1", "0x1.999999999999ap-4", "0x1.0000000000000p+1"};
    const std::string owner = "DelayedGcode._gcode_timer_event";
    KC_CHECK_EQ(count_of(rows, inv("klippy:ready", "DelayedGcode._handle_ready")), 5);
    KC_CHECK_EQ(count_of(rows, "\"ev\":\"timer\""), 5);
    // each handler writes its own `invoke` row and then its timer row, in section order
    size_t from = 0;
    for (int i = 0; i < 5; i++) {
        const int iv = at(rows, inv("klippy:ready", "DelayedGcode._handle_ready"), from);
        CHECK(iv >= 0);
        if (iv < 0) return;
        const int tr = at(rows, tmr("register", owner, wakes[i]), static_cast<size_t>(iv));
        CHECK(tr > iv);
        if (tr < 0) return;
        const int next = at(rows, inv("klippy:ready", "DelayedGcode._handle_ready"), static_cast<size_t>(iv) + 1);
        CHECK(next < 0 || tr < next);
        from = static_cast<size_t>(iv) + 1;
    }
}

KC_TEST(misc_delayed_reads_label_and_error) {   // K/delayed_gcode.py:16-17; F2c 3.5
    {
        const char* cfg = "[printer]\n\n[delayed_gcode d1]\ngcode: M117 x\n";
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        ModulePtr obj = load(t, r, "delayed_gcode d1");
        CHECK(obj != nullptr);
        if (!obj) return;
        KC_CHECK_EQ(std::string(obj->class_label()), "DelayedGcode");
        CHECK(!obj->has_get_status());
        std::vector<std::pair<std::string, PyVal>> mine;
        for (const auto& it : r.cf->tracker().items())
            if (it.first.first == "delayed_gcode d1") mine.emplace_back(it.first.second, it.second);
        KC_CHECK_EQ(mine.size(), (size_t)2);
        if (mine.size() == 2) {
            KC_CHECK_EQ(mine[0].first, std::string("gcode"));
            CHECK(mine[0].second.same_as(PyVal::str("M117 x")));
            KC_CHECK_EQ(mine[1].first, std::string("initial_duration"));
            CHECK(mine[1].second.same_as(PyVal::real(0.0)));
        }
    }
    {
        const char* cfg = "[printer]\n\n[delayed_gcode d1]\ngcode: M117 x\ninitial_duration: -1\n";
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        KC_CHECK_EQ(config_error_of([&] { load(t, r, "delayed_gcode d1"); }),
                    std::string("Option 'initial_duration' in section 'delayed_gcode d1' must have minimum of 0.0"));
    }
}
