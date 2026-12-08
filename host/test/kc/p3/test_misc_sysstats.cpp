// SPDX-License-Identifier: GPL-3.0-only
// error_mcu and statistics with system_stats (K/extras/statistics.py:9-74, K/extras/error_mcu.py:61-68; F2c 3.13, 3.14): construction rows, labels, and a
// ready pass that arms nothing in file mode.
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/kc/events.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/registry.h>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

using Root = TestRoot;

const char* const kCfg0 = "[printer]\n";
const char* const kNeverHex = "0x1.1c37937e08000p+53";   // contract 5.3

void add_misc(FactoryTable& f) { register_misc_factories(f); }

ModulePtr load(TestPrinter& t, Root& r, const std::string& section) {
    return t.printer->load_object(r.cfg, section, Printer::OnMissing::ReturnNull, "Printer._read_config");
}

std::string eh(const std::string& event, const std::string& owner) { return "\"ev\":\"event_handler\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\""; }
std::string inv(const std::string& event, const std::string& owner) { return "\"ev\":\"invoke\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\""; }
std::string hit(const std::string& name, const std::string& by) { return "\"ev\":\"load_hit\",\"name\":\"" + name + "\",\"by\":\"" + by + "\""; }
std::string lo(const std::string& name, const std::string& module, const std::string& by) {
    return "\"ev\":\"load_object\",\"name\":\"" + name + "\",\"module\":\"" + module + "\",\"by\":\"" + by + "\"";
}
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

}  // namespace

KC_TEST(misc_sysstats_mcuerror_registers_two_handlers) {   // K/error_mcu.py:61-68; F2c 3.14
    TestPrinter t(kCfg0, add_misc);
    Root r = t.root(kCfg0);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "error_mcu");
    CHECK(obj != nullptr);
    if (!obj) return;
    const std::vector<std::string> rows = bare_rows(t, m);
    KC_CHECK_EQ(rows.size(), (size_t)3);
    CHECK(rows[0].rfind("\"ev\":\"load_object\",\"name\":\"error_mcu\",\"module\":\"error_mcu\",\"by\":\"Printer._read_config\"", 0) == 0);
    CHECK(rows[1].find(eh("klippy:notify_mcu_shutdown", "PrinterMCUError._handle_notify_mcu_shutdown")) == 0);
    CHECK(rows[2].find(eh("klippy:notify_mcu_error", "PrinterMCUError._handle_notify_mcu_error")) == 0);
    KC_CHECK_EQ(std::string(obj->class_label()), "PrinterMCUError");
    CHECK(!obj->has_get_status());
    CHECK(r.cf->tracker().items().empty());
    // a second load is a hit and nothing else
    const size_t m2 = t.e_rows().size();
    CHECK(load(t, r, "error_mcu") == obj);
    const std::vector<std::string> again = bare_rows(t, m2);
    KC_CHECK_EQ(again.size(), (size_t)1);
    CHECK(again[0].find(hit("error_mcu", "Printer._read_config")) == 0);
}

KC_TEST(misc_sysstats_statistics_construction_rows) {   // K/statistics.py:9-30, 51-75; F2c 3.13
    TestPrinter t(kCfg0, add_misc);
    Root r = t.root(kCfg0);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "statistics");
    CHECK(obj != nullptr);
    if (!obj) return;
    const std::vector<std::string> rows = bare_rows(t, m);
    KC_CHECK_EQ(rows.size(), (size_t)5);
    CHECK(rows[0].find(lo("statistics", "statistics", "Printer._read_config")) == 0);
    CHECK(rows[1].find(eh("klippy:disconnect", "PrinterSysStats._disconnect")) == 0);
    CHECK(rows[2].find("\"ev\":\"add_object\",\"name\":\"system_stats\",\"by\":\"load_config\"") == 0);
    CHECK(rows[3].find(tmr("register", "PrinterStats.generate_stats", kNeverHex)) == 0);
    CHECK(rows[4].find(eh("klippy:ready", "PrinterStats.handle_ready")) == 0);
    const auto& names = t.printer->registry().entries();
    CHECK(names.size() >= 2);
    KC_CHECK_EQ(names[names.size() - 2].name, "system_stats");
    KC_CHECK_EQ(names[names.size() - 1].name, "statistics");
    KC_CHECK_EQ(std::string(ModuleRegistry::class_of(names[names.size() - 2])), "PrinterSysStats");
    KC_CHECK_EQ(std::string(ModuleRegistry::class_of(names[names.size() - 1])), "PrinterStats");
    CHECK(names[names.size() - 2].obj->has_get_status());
    CHECK(!names[names.size() - 1].obj->has_get_status());
    CHECK(r.cf->tracker().items().empty());
}

KC_TEST(misc_sysstats_statistics_ready_arms_nothing) {   // K/statistics.py:62: file mode has a debug output, so no update_timer
    TestPrinter t(kCfg0, add_misc);
    Root r = t.root(kCfg0);
    ModulePtr obj = load(t, r, "statistics");
    CHECK(obj != nullptr);
    if (!obj) return;
    const size_t m = t.e_rows().size();
    t.printer->events().run_loop("klippy:ready", [] { return true; });
    const auto rows = bare_rows(t, m);
    bool seen = false;
    for (const std::string& row : rows) {
        if (row.find(inv("klippy:ready", "PrinterStats.handle_ready")) == 0) seen = true;
        CHECK(row.find("\"op\":\"update\"") == std::string::npos);
    }
    CHECK(seen);
}
