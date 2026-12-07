// SPDX-License-Identifier: GPL-3.0-only
// ChipRegistry (contract 4.9, pins.py:60-138): chip registration over the PinSpace, the shared pin record and its error classes, the flags of setup_pin.
#include "../kctest.h"
#include <ph/kc/chips.h>
#include <ph/kc/errors.h>
#include <functional>
#include <memory>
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

// records pin_type:pin:invert:pullup of each setup_pin call
struct FakeChip : PinChip {
    std::shared_ptr<PinObject> setup_pin(const std::string& pin_type, KcPinParams& params) override {
        seen.push_back(pin_type + ":" + params.p.pin + ":" + std::to_string(params.p.invert) + ":" + std::to_string(params.p.pullup));
        return std::make_shared<PinObject>();
    }
    std::vector<std::string> seen;
};

}  // namespace

KC_TEST(core_chips_register_and_resolver) { ph::cfg::PinSpace space; ChipRegistry reg(space); FakeChip a, b;
  reg.register_chip("mcu", &a); reg.register_chip("rpi", &b); KC_CHECK_EQ(what_of([&] { reg.register_chip("mcu", &b); }), std::string("Duplicate chip name 'mcu'"));   // PinError
  CHECK(reg.chip("mcu") == &a && reg.chip("zz") == nullptr); KC_CHECK_EQ(space.chip_names(), (std::vector<std::string>{"mcu", "rpi"})); KC_CHECK_EQ(what_of([&] { reg.get_pin_resolver("zz"); }), std::string("Unknown chip name 'zz'"));
  space.register_chip("late", ph::cfg::ChipKind::UartMcu); CHECK(reg.chip("late") == nullptr); std::optional<std::string> st("t"); CHECK(reg.lookup_pin("late:PA1", false, false, st).chip == nullptr);   // looked up before attach_chip: the record has no chip yet
  FakeChip c; reg.attach_chip("late", &c); CHECK(reg.chip("late") == &c); CHECK(reg.lookup_pin("late:PA1", false, false, st).chip == &c); }   // [mcu] chips come from ph::cfg::load_mcu, then attach_chip; the next lookup refreshes the shared record
KC_TEST(core_chips_shared_pin_identity) { ph::cfg::PinSpace space; ChipRegistry reg(space); FakeChip m; reg.register_chip("mcu", &m); std::optional<std::string> st("tmc_uart_rx");   // pins.py:96-113; F1 4.2 (class slot shared by every user)
  KcPinParams& r1 = reg.lookup_pin("PA1", false, false, st); r1.user = std::make_shared<int>(5); KcPinParams& r2 = reg.lookup_pin("PA1", false, false, st); CHECK(&r1 == &r2 && *std::static_pointer_cast<int>(r2.user) == 5 && r1.chip == reg.chip("mcu"));
  KC_CHECK_EQ(what_of([&] { reg.lookup_pin("PA1"); }), std::string("pin PA1 used multiple times in config")); bool is_pin_error = false; try { reg.lookup_pin("PA1"); } catch (const PinError&) { is_pin_error = true; } CHECK(is_pin_error);   // the kc class, not ph::cfg::PinError: Printer::connect catches the kc classes only
  reg.lookup_pin("!PB2", true, false, st);
  KC_CHECK_EQ(what_of([&] { reg.lookup_pin("PB2", true, false, st); }), std::string("Shared pin PB2 must have same polarity"));
  reg.reset_pin_sharing(r1); reg.lookup_pin("PA1");   // freed; allowed again
  reg.allow_multi_use_pin("PD0"); CHECK(&reg.lookup_pin("PD0") == &reg.lookup_pin("PD0")); }
KC_TEST(core_chips_setup_pin_flags) { ph::cfg::PinSpace space; ChipRegistry reg(space); FakeChip f; reg.register_chip("mcu", &f); reg.setup_pin("endstop", "^!PC2"); KC_CHECK_EQ(f.seen.back(), std::string("endstop:PC2:1:1")); reg.setup_pin("digital_out", "!PC3"); KC_CHECK_EQ(f.seen.back(), std::string("digital_out:PC3:1:0"));   // pins.py:114-118
  KC_CHECK_EQ(what_of([&] { reg.parse_pin("^PA1"); }), std::string("Invalid pin description '^PA1'\nFormat is: [chip_name:] pin_name")); KC_CHECK_EQ(what_of([&] { reg.parse_pin("a:b:c"); }), std::string("Unknown pin chip name 'a'")); }   // F1 4.1 [p2] verbatim
