// SPDX-License-Identifier: GPL-3.0-only
// WebHooks and the shell helpers (contract 4.17, 6.4 row webhooks; K/webhooks.py:304-316, 417-431, 459-470; F2c 3.12): the seeded paths in Klipper's order,
// the duplicate and mux errors, and the four shells.
#include "../kctest.h"
#include "p3_testenv.h"
#include "../../../src/kc/misc/shell.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/units/webhooks.h>
#include <exception>
#include <functional>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

const char* const kCfg0 = "[printer]\n";

// index of the first row from `from` that contains the needle, else -1
int at(const std::vector<std::string>& rows, const std::string& needle, size_t from = 0) {
    for (size_t i = from; i < rows.size(); i++)
        if (rows[i].find(needle) != std::string::npos) return static_cast<int>(i);
    return -1;
}

void add_misc(FactoryTable& f) { register_misc_factories(f); }

// "<type>|<what>" of the exception that f throws, "" when none
std::string thrown(const std::function<void()>& f) {
    try { f(); } catch (const ConfigError& e) { return std::string("ConfigError|") + e.what(); }
    catch (const WebRequestError& e) { return std::string("WebRequestError|") + e.what(); }
    catch (const NotPortedError& e) { return std::string("NotPortedError|") + e.what(); }
    catch (const std::exception& e) { return std::string("other|") + e.what(); }
    return std::string();
}

}  // namespace

KC_TEST(misc_webhooks_seeded_paths) {   // K/webhooks.py:304-316, 417-431, 459-470; F2c 3.12
    TestPrinter t(kCfg0, add_misc);
    auto wh = t.printer->lookup_as<WebHooks>("webhooks");
    KC_CHECK_EQ(std::string(wh->class_label()), "WebHooks");
    CHECK(wh->has_get_status());
    CHECK(at(t.e_rows(), R"("ev":"add_object","name":"webhooks","by":"add_early_printer_objects")") >= 0);
    for (const char* p : {"list_endpoints", "info", "emergency_stop", "register_remote_method", "gcode/help", "gcode/script", "gcode/restart",
                          "gcode/firmware_restart", "gcode/subscribe_output", "objects/list", "objects/query", "objects/subscribe"})
        KC_CHECK_EQ(thrown([&] { wh->register_endpoint(p, {}); }), "WebRequestError|Path already registered to an endpoint");
    KC_CHECK_EQ(thrown([&] { wh->register_endpoint("x/new", {}); }), "");
    KC_CHECK_EQ(thrown([&] { wh->register_endpoint("x/new", {}); }), "WebRequestError|Path already registered to an endpoint");
}

KC_TEST(misc_webhooks_mux_errors) {
    TestPrinter t(kCfg0, add_misc);
    auto wh = t.printer->lookup_as<WebHooks>("webhooks");
    KC_CHECK_EQ(thrown([&] { wh->register_mux_endpoint("x/mux", "stepper", std::string("a"), {}); }), "");
    KC_CHECK_EQ(thrown([&] { wh->register_mux_endpoint("x/mux", "stepper", std::string("b"), {}); }), "");
    KC_CHECK_EQ(thrown([&] { wh->register_mux_endpoint("x/mux", "other", std::string("c"), {}); }),
                "ConfigError|mux endpoint x/mux other c may have only one key (stepper)");
    KC_CHECK_EQ(thrown([&] { wh->register_mux_endpoint("x/mux", "stepper", std::string("a"), {}); }),
                "ConfigError|mux endpoint x/mux stepper a already registered ({'a', 'b'})");
    KC_CHECK_EQ(thrown([&] { wh->register_endpoint("x/mux", {}); }), "WebRequestError|Path already registered to an endpoint");
    KC_CHECK_EQ(thrown([&] { wh->register_mux_endpoint("x/m2", "k", std::nullopt, {}); }), "");
    KC_CHECK_EQ(thrown([&] { wh->register_mux_endpoint("x/m2", "k", std::nullopt, {}); }),
                "ConfigError|mux endpoint x/m2 k None already registered ({None})");
    // a mux path that a plain endpoint took first: the duplicate error of register_endpoint
    KC_CHECK_EQ(thrown([&] { wh->register_mux_endpoint("info", "k", std::string("v"), {}); }), "WebRequestError|Path already registered to an endpoint");
}

KC_TEST(misc_webhooks_shell_handler_throws_not_ported) {
    ph::gc::GCodeCommand g("X", "X", {}, false, {});
    KC_CHECK_EQ(thrown([&] { shell_handler("A.cmd_B", 4)(g); }), "NotPortedError|A.cmd_B: plan 4");
    KC_CHECK_EQ(thrown([&] { shell_timer("A.t", 4)(0.0); }), "NotPortedError|A.t: plan 4");
    KC_CHECK_EQ(thrown([&] { shell_event("A.e", 4)(EventArgs{}); }), "NotPortedError|A.e: plan 4");
    KC_CHECK_EQ(thrown([&] { shell_endpoint("A.p", 4)(); }), "NotPortedError|A.p: plan 4");
}
