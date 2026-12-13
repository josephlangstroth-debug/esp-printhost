// SPDX-License-Identifier: GPL-3.0-only
// GCodeDispatch and GCodeIo (contract 4.10, 4.16, gcode.py:91-113, 370-390): the construction rows, the one-row wrappers over the command registry, the
// owner labels of registrations made inside library calls, and the ready and shutdown handlers with their K rows.
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels.h>
#include <algorithm>
#include <exception>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// the what() of the std::exception that f throws, "" when none
std::string what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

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

KC_TEST(core_gcode_construction_rows) { TestPrinter tp("");   // contract 4.10 and F1 2.1; E rows 1-13 of the old c00 tape, now with the add_object rows
  std::vector<std::string> want = {"timer|register|ReactorCallback.invoke", "event_handler|klippy:ready|GCodeDispatch._handle_ready", "event_handler|klippy:shutdown|GCodeDispatch._handle_shutdown", "event_handler|klippy:disconnect|GCodeDispatch._handle_disconnect"};
  for (const char* c : {"M110", "M112", "M115", "RESTART", "FIRMWARE_RESTART", "ECHO", "STATUS", "HELP"}) want.push_back(std::string("gcode_cmd|") + c + "|GCodeDispatch.cmd_" + c);
  for (auto& s : std::vector<std::string>{"add_object|gcode|add_early_printer_objects", "event_handler|klippy:ready|GCodeIO._handle_ready", "event_handler|klippy:shutdown|GCodeIO._handle_shutdown", "add_object|gcode_io|add_early_printer_objects"}) want.push_back(s);
  CHECK(tp.printer->gcode().has_get_status()); KC_CHECK_EQ(evs(tp.e_rows()), want); KC_CHECK_EQ(tp.printer->registry().entries()[0].name, std::string("gcode"));   // gcode.py:165 defines get_status
   KC_CHECK_EQ(std::string(ModuleRegistry::class_of(tp.printer->registry().entries()[1])), std::string("GCodeIO"));
  auto& r = tp.printer->gcode().registry(); KC_CHECK_EQ(*r.find("RESTART")->help, std::string("Reload config file and restart host software")); KC_CHECK_EQ(*r.find("FIRMWARE_RESTART")->help, std::string("Restart firmware, host, and reload config"));
  KC_CHECK_EQ(*r.find("STATUS")->help, std::string("Report the printer status")); KC_CHECK_EQ(*r.find("HELP")->help, std::string("Report the list of available extended G-Code commands")); CHECK(!r.find("M110")->help);   // gcode.py:341-357
  auto all = all_labels(); for (const auto& s : want) { auto o = s.substr(s.rfind('|') + 1); if (!o.empty()) CHECK(std::binary_search(all.begin(), all.end(), o)); } }   // every label is in the table
KC_TEST(core_gcode_wrapper_writes_one_row) { TestPrinter tp(""); auto& g = tp.printer->gcode(); ph::gc::Handler h; size_t n0 = tp.e_rows().size();   // contract 4.10 and 4.16 (the muted listener)
  g.register_command("FOO", "Foo.cmd", h); auto e = g.take_command("FOO"); CHECK(e.has_value()); g.put_command("FOO", *e); CHECK(!g.take_command("NOPE").has_value()); g.register_mux_command("MUXC", "K", std::string("a"), h); g.register_mux_command("MUXC", "K", std::string("b"), h);
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"gcode_cmd|FOO|Foo.cmd", "gcode_cmd|FOO|Foo.cmd", "gcode_cmd|FOO|Foo.cmd", "gcode_cmd|NOPE|", "gcode_cmd|MUXC|<anon>"}));   // register, unregister, register (the remembered label), unregister with null owner, first mux value only
  KC_CHECK_EQ(std::string(delta(tp, n0)[3]), "{\"i\":" + std::to_string(n0 + 3) + ",\"ev\":\"gcode_cmd\",\"op\":\"unregister\",\"cmd\":\"NOPE\",\"owner\":null}");
  KC_CHECK_EQ(what_of([&] { g.register_mux_command("MUXC", "K", std::string("a"), h); }).rfind("mux command MUXC K a already registered (", 0), (size_t)0); KC_CHECK_EQ(what_of([&] { g.register_command("FOO", "Foo.cmd", h); }), std::string("gcode command FOO already registered"));   // kc::ConfigError
  // a rename (take X, put Y): the put writes the label remembered by the take of X, whatever the names; that put uses the label up, so a second put has none (null)
  size_t n1 = tp.e_rows().size(); g.register_command("M84", "Ren.cmd", h); auto t = g.take_command("M84"); CHECK(t.has_value()); g.put_command("M84.1", *t); g.put_command("M84.2", *t);
  KC_CHECK_EQ(evs(delta(tp, n1)), (std::vector<std::string>{"gcode_cmd|M84|Ren.cmd", "gcode_cmd|M84|Ren.cmd", "gcode_cmd|M84.1|Ren.cmd", "gcode_cmd|M84.2|"}));
  KC_CHECK_EQ(std::string(delta(tp, n1)[3]), "{\"i\":" + std::to_string(n1 + 3) + ",\"ev\":\"gcode_cmd\",\"op\":\"register\",\"cmd\":\"M84.2\",\"owner\":null}"); }
KC_TEST(core_gcode_listener_owner_labels) { TestPrinter tp(""); auto& g = tp.printer->gcode(); ph::gc::Handler h; size_t n0 = tp.e_rows().size();   // contract 4.16 (informative, core-owned)
  { GCodeDispatch::OwnerScope s(g, "GCodeMacro.cmd"); g.registry().register_command("LIBCMD", h); g.set_name_label("LIBCMD2", "Fixed.label"); g.registry().register_command("LIBCMD2", h); auto t = g.registry().take_command("LIBCMD"); g.registry().put_command("LIBCMD", *t); }
  g.registry().register_command("LIBCMD3", h);
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"gcode_cmd|LIBCMD|GCodeMacro.cmd", "gcode_cmd|LIBCMD2|Fixed.label", "gcode_cmd|LIBCMD|GCodeMacro.cmd", "gcode_cmd|LIBCMD|GCodeMacro.cmd", "gcode_cmd|LIBCMD3|<anon>"}));   // take writes the remembered label, put the same one
  // gcode_macro rename_existing inside the library (take M84, put M84.1, register M84): the put of the OTHER name writes the label of the take, the scope label goes only to the
  // new registration; the put uses the label up (a second put writes null); the most recent take decides, and a take that finds nothing remembers "none"
  size_t n1 = tp.e_rows().size(); g.register_command("M85", "Old.cmd", h);
  { GCodeDispatch::OwnerScope s(g, "GCodeMacro.cmd"); auto t = g.registry().take_command("M85"); g.registry().put_command("M85.1", *t); g.registry().register_command("M85", h); g.registry().put_command("M85.2", *t);
    auto t2 = g.registry().take_command("M85.1"); auto t3 = g.registry().take_command("NOSUCH"); CHECK(t2.has_value()); CHECK(!t3.has_value()); g.registry().put_command("M85.3", *t2); }
  KC_CHECK_EQ(evs(delta(tp, n1)), (std::vector<std::string>{"gcode_cmd|M85|Old.cmd", "gcode_cmd|M85|Old.cmd", "gcode_cmd|M85.1|Old.cmd", "gcode_cmd|M85|GCodeMacro.cmd", "gcode_cmd|M85.2|",
                                                           "gcode_cmd|M85.1|Old.cmd", "gcode_cmd|NOSUCH|", "gcode_cmd|M85.3|"})); }
KC_TEST(core_gcode_ready_writes_k_row) { TestPrinter tp(""); tp.printer->send_event("klippy:ready"); KC_CHECK_EQ(tp.k_rows(), (std::vector<std::string>{"{\"i\":0,\"g\":-1,\"text\":\"// Klipper state: Ready\"}"})); CHECK(tp.printer->gcode().runtime().is_ready());   // gcode.py:174; contract 6.1
  tp.printer->send_event("klippy:shutdown"); KC_CHECK_EQ(std::string(tp.k_rows()[1]), std::string("{\"i\":1,\"g\":-1,\"text\":\"// Klipper state: Shutdown\"}")); tp.printer->send_event("klippy:disconnect"); KC_CHECK_EQ(std::string(tp.k_rows()[2]), std::string("{\"i\":2,\"g\":-1,\"text\":\"// Klipper state: Disconnect\"}")); }
