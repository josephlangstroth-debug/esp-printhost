// SPDX-License-Identifier: GPL-3.0-only
// BoardPins (contract 6.1, F1 4.2, board_pins.py:7-24): the aliases and reservations over the pin resolvers, the E row and the class label, the access
// order, and the two error texts.
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/kc/chips.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/registry.h>
#include <exception>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>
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

// the chip registry as "pins" with the one chip "mcu" (the state of the printer after the [mcu] section was read)
void add_pins_and_mcu(TestPrinter& tp) {
    tp.printer->add_object("pins", std::make_shared<ChipRegistry>(tp.printer->pin_space()), lbl::AddPrinterObjects);
    tp.printer->pins().register_chip("mcu", nullptr, ph::cfg::ChipKind::UartMcu);
}

}  // namespace

KC_TEST(core_board_pins_aliases_and_reserves) { TestPrinter tp(""); add_pins_and_mcu(tp); auto r = tp.root("[board_pins btt]\naliases: x_step=PE3, spare=<spare>\n"); size_t n0 = tp.e_rows().size();
  tp.printer->load_object(r.cfg, "board_pins btt", Printer::OnMissing::Raise, lbl::PrinterReadConfig);
  auto& rv = tp.printer->pins().get_pin_resolver("mcu"); KC_CHECK_EQ(rv.aliases().at("x_step"), std::string("PE3")); KC_CHECK_EQ(rv.reserved().at("spare"), std::string("<spare>"));   // board_pins.py:15-21
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"load_object|board_pins btt|Printer._read_config"})); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(tp.printer->registry().entries().back())), std::string("PrinterBoardAliases"));
  auto& it = r.cf->tracker().items(); KC_CHECK_EQ(it[0].first.second, std::string("mcu")); CHECK(it[0].second.kind == PyVal::Kind::Tuple && it[0].second.t.size() == 1 && it[0].second.t[0].s == "mcu"); KC_CHECK_EQ(it[1].first.second, std::string("aliases")); }   // getlist('mcu', ('mcu',)) first, then aliases
KC_TEST(core_board_pins_errors) { TestPrinter tp(""); add_pins_and_mcu(tp); auto r = tp.root("[board_pins a]\nmcu: nosuch\naliases: p=q\n[board_pins b]\nmcu: mcu\n");
  std::string pe; try { tp.printer->load_object(r.cfg, "board_pins a", Printer::OnMissing::Raise, "S.s"); } catch (const PinError& e) { pe = e.what(); } KC_CHECK_EQ(pe, std::string("Unknown chip name 'nosuch'"));   // the kc PinError class (a ph::cfg::PinError that escaped translate_errors is not caught here and fails the test), with Klipper's text
  KC_CHECK_EQ(what_of([&] { tp.printer->load_object(r.cfg, "board_pins b", Printer::OnMissing::Raise, "S.s"); }), std::string("Option 'aliases' in section 'board_pins b' must be specified")); }
