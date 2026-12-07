// SPDX-License-Identifier: GPL-3.0-only
// U.7 (contract 4.12): McuDigitalOut; unit prefix mcu_digital_out_. Values: F1 5.3, [c00] line 5 (config_digital_out with the oid renumbered), [m01] line 2
// (start = shutdown = invert), mcu.py:355-396.
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/chips.h>
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// the class and text that f throws: "" when it throws nothing, "pin: <what>" for a PinError, "mcu: <what>" for a McuError, "not ported: <what>" for a
// NotPortedError, "other: <what>" otherwise
std::string pin_thrown(const std::function<void()>& f) {
    try { f(); }
    catch (const PinError& e) { return std::string("pin: ") + e.what(); }
    catch (const McuError& e) { return std::string("mcu: ") + e.what(); }
    catch (const NotPortedError& e) { return std::string("not ported: ") + e.what(); }
    catch (const std::exception& e) { return std::string("other: ") + e.what(); }
    return std::string();
}

}  // namespace

KC_TEST(mcu_digital_out_lines) {
    {   // [c00] line 5: start 1, shutdown 0, no max duration; the oid is renumbered to 0
        McuFixture f(kMain);
        f.identify();
        McuModel& m = f.mcu();
        KcPinParams params = f.printer->pins().parse_pin("PC13", true);
        McuDigitalOut d(m, params);
        d.setup_max_duration(0.);
        d.setup_start_value(1., 0.);
        f.connect();
        const std::vector<std::string> body = {"allocate_oids count=1", "config_digital_out oid=0 pin=PC13 value=1 default_value=0 max_duration=0"};
        CHECK(sent_equals(m, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))}));
        KC_CHECK_EQ(m.alloc_command_queue(), 2u);   // the default queue is 0 and the pin's own queue is 1
        KC_CHECK_EQ(m.create_oid(), 1);
        KC_CHECK_EQ(pin_thrown([&] { d.set_digital(0., 1); }), std::string("not ported: MCU_digital_out.set_digital: plan 4"));
        CHECK(&d.get_mcu() == &m);
    }
    {   // [m01] line 2: an inverted pin has start = shutdown = 1
        McuFixture f(kMain);
        f.identify();
        McuModel& m = f.mcu();
        KcPinParams params = f.printer->pins().parse_pin("!PE4", true);
        McuDigitalOut d(m, params);
        d.setup_max_duration(0.);
        f.connect();
        const std::vector<std::string> body = {"allocate_oids count=1", "config_digital_out oid=0 pin=PE4 value=1 default_value=1 max_duration=0"};
        CHECK(sent_equals(m, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))}));
    }
    {   // no setup call: the default max duration of 2.0 s is 336000000 ticks at 168 MHz
        McuFixture f(kMain);
        f.identify();
        McuModel& m = f.mcu();
        KcPinParams params = f.printer->pins().parse_pin("PD6", true);
        McuDigitalOut d(m, params);
        f.connect();
        const std::vector<std::string> body = {"allocate_oids count=1", "config_digital_out oid=0 pin=PD6 value=0 default_value=0 max_duration=336000000"};
        CHECK(sent_equals(m, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))}));
    }
}

KC_TEST(mcu_digital_out_errors) {
    {   // a max duration other than 0 needs start == shutdown
        McuFixture f(kMain);
        f.identify();
        KcPinParams params = f.printer->pins().parse_pin("PC13", true);
        McuDigitalOut d(f.mcu(), params);
        d.setup_start_value(1., 0.);
        KC_CHECK_EQ(pin_thrown([&] { f.connect(); }), std::string("pin: Pin with max duration must have start value equal to shutdown value"));
    }
    {   // 13 s x 168 MHz does not fit in 31 bits
        McuFixture f(kMain);
        f.identify();
        KcPinParams params = f.printer->pins().parse_pin("PC13", true);
        McuDigitalOut d(f.mcu(), params);
        d.setup_max_duration(13.0);
        KC_CHECK_EQ(pin_thrown([&] { f.connect(); }), std::string("pin: Digital pin max duration too large"));
    }
}

KC_TEST(mcu_digital_out_move_slot_count) {
    // each object reserves exactly one move slot: the file-mode get_config answers 500 (mcu.py:717-722, 761-762)
    auto connect_n = [](int n) {
        McuFixture f(kMain);
        f.identify();
        KcPinParams params = f.printer->pins().parse_pin("PC13", true);   // one params object shared by every pin of the test
        std::vector<std::unique_ptr<McuDigitalOut>> pins;
        for (int i = 0; i < n; i++) pins.push_back(std::make_unique<McuDigitalOut>(f.mcu(), params));
        return pin_thrown([&] { f.connect(); });
    };
    KC_CHECK_EQ(connect_n(499), std::string());
    KC_CHECK_EQ(connect_n(500), std::string());
    KC_CHECK_EQ(connect_n(501), std::string("mcu: Too few moves available on MCU 'mcu'"));
}
