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
// NotPortedError, "protocol: <what>" for a ProtocolError, "other: <what>" otherwise
std::string pin_thrown(const std::function<void()>& f) {
    try { f(); }
    catch (const PinError& e) { return std::string("pin: ") + e.what(); }
    catch (const McuError& e) { return std::string("mcu: ") + e.what(); }
    catch (const NotPortedError& e) { return std::string("not ported: ") + e.what(); }
    catch (const ProtocolError& e) { return std::string("protocol: ") + e.what(); }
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

// ---- U.8: McuPwm, unit prefix mcu_pwm_ (F1 5.3, [c00] lines 7-10 and 39-40, mcu.py:398-483) ----

namespace {

// a PWM pin of the fixture's MCU with the given pin text, set up the way a heater or fan setup does it
struct PwmSetup {
    double max_duration;
    double cycle_time;
    bool hardware;
    double start;
    double shutdown;
};

}  // namespace

KC_TEST(mcu_pwm_software_lines) {
    {   // a heater and a fan: [c00] lines 7-10 (config) and 39-40 (init, after the finalize line), oids renumbered
        McuFixture f(kMain);
        f.identify();
        McuModel& m = f.mcu();
        KcPinParams heater_params = f.printer->pins().parse_pin("PD7", true);
        McuPwm heater(m, heater_params);
        heater.setup_max_duration(5.0);
        heater.setup_cycle_time(0.1, false);
        heater.setup_start_value(0., 0.);
        KcPinParams fan_params = f.printer->pins().parse_pin("PB7", true);
        McuPwm fan(m, fan_params);
        fan.setup_max_duration(0.);
        fan.setup_cycle_time(0.01, false);
        fan.setup_start_value(0., 1.);
        f.connect();
        const std::vector<std::string> body = {"allocate_oids count=2",
                                               "config_digital_out oid=0 pin=PD7 value=0 default_value=0 max_duration=840000000",
                                               "set_digital_out_pwm_cycle oid=0 cycle_ticks=16800000",
                                               "config_digital_out oid=1 pin=PB7 value=0 default_value=1 max_duration=0",
                                               "set_digital_out_pwm_cycle oid=1 cycle_ticks=1680000"};
        std::vector<std::string> all = body;
        all.push_back("finalize_config crc=" + std::to_string(crc_of(body)));
        all.push_back("queue_digital_out oid=0 clock=33600000 on_ticks=0");
        all.push_back("queue_digital_out oid=1 clock=33600000 on_ticks=0");
        CHECK(sent_equals(m, all));
        KC_CHECK_EQ(m.alloc_command_queue(), 3u);   // the default queue is 0, the heater's is 1 and the fan's is 2
        KC_CHECK_EQ(m.create_oid(), 2);
        KC_CHECK_EQ(pin_thrown([&] { heater.set_pwm(0., 0.5); }), std::string("not ported: MCU_pwm.set_pwm: plan 4"));
        CHECK(&heater.get_mcu() == &m);
    }
    {   // a start value of 0.5 with no max duration: value = start >= 1.0 is 0 and the init on_ticks is int(0.5 * 16800000 + 0.5)
        McuFixture f(kMain);
        f.identify();
        McuModel& m = f.mcu();
        KcPinParams params = f.printer->pins().parse_pin("PB7", true);
        McuPwm pwm(m, params);
        pwm.setup_max_duration(0.);
        pwm.setup_start_value(0.5, 0.);
        f.connect();
        const std::vector<std::string> body = {"allocate_oids count=1", "config_digital_out oid=0 pin=PB7 value=0 default_value=0 max_duration=0",
                                               "set_digital_out_pwm_cycle oid=0 cycle_ticks=16800000"};
        std::vector<std::string> all = body;
        all.push_back("finalize_config crc=" + std::to_string(crc_of(body)));
        all.push_back("queue_digital_out oid=0 clock=33600000 on_ticks=8400000");
        CHECK(sent_equals(m, all));
    }
}

KC_TEST(mcu_pwm_hardware_truncation) {
    {   // 0.5 x 255.0 is 127.5: the %d of a float truncates (mcu.py:441-446), the queue_pwm_out init line of the restart list is not sent
        McuFixture f(kMain);
        f.identify();
        McuModel& m = f.mcu();
        KcPinParams params = f.printer->pins().parse_pin("PB7", true);
        McuPwm pwm(m, params);
        pwm.setup_cycle_time(0.01, true);
        pwm.setup_start_value(0.5, 0.5);
        f.connect();
        const std::vector<std::string> body = {"allocate_oids count=1",
                                               "config_pwm_out oid=0 pin=PB7 cycle_ticks=1680000 value=127 default_value=127 max_duration=336000000"};
        CHECK(sent_equals(m, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))}));
        KC_CHECK_EQ(m.alloc_command_queue(), 2u);   // the pin's own queue is 1
    }
    {   // 1.0 x 255.0 is exact
        McuFixture f(kMain);
        f.identify();
        McuModel& m = f.mcu();
        KcPinParams params = f.printer->pins().parse_pin("PB7", true);
        McuPwm pwm(m, params);
        pwm.setup_cycle_time(0.01, true);
        pwm.setup_start_value(1.0, 1.0);
        f.connect();
        const std::vector<std::string> body = {"allocate_oids count=1",
                                               "config_pwm_out oid=0 pin=PB7 cycle_ticks=1680000 value=255 default_value=255 max_duration=336000000"};
        CHECK(sent_equals(m, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))}));
    }
}

KC_TEST(mcu_pwm_start_value_invert) {
    {   // an inverted pin: 1 - v is 0.75 and 0.25
        McuFixture f(kMain);
        f.identify();
        McuModel& m = f.mcu();
        KcPinParams params = f.printer->pins().parse_pin("!PB7", true);
        McuPwm pwm(m, params);
        pwm.setup_max_duration(0.);
        pwm.setup_cycle_time(0.01, true);
        pwm.setup_start_value(0.25, 0.75);
        f.connect();
        const std::vector<std::string> body = {"allocate_oids count=1",
                                               "config_pwm_out oid=0 pin=PB7 cycle_ticks=1680000 value=191 default_value=63 max_duration=0"};
        CHECK(sent_equals(m, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))}));
    }
    {   // a plain pin clamps to [0, 1]
        McuFixture f(kMain);
        f.identify();
        McuModel& m = f.mcu();
        KcPinParams params = f.printer->pins().parse_pin("PB7", true);
        McuPwm pwm(m, params);
        pwm.setup_max_duration(0.);
        pwm.setup_cycle_time(0.01, true);
        pwm.setup_start_value(2.0, -1.0);
        f.connect();
        const std::vector<std::string> body = {"allocate_oids count=1",
                                               "config_pwm_out oid=0 pin=PB7 cycle_ticks=1680000 value=255 default_value=0 max_duration=0"};
        CHECK(sent_equals(m, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))}));
    }
    {   // an inverted pin with no setup call starts at 1.0 (float(invert)): soft pwm value = start >= 1.0 and default_value = shutdown >= 0.5
        McuFixture f(kMain);
        f.identify();
        McuModel& m = f.mcu();
        KcPinParams params = f.printer->pins().parse_pin("!PB7", true);
        McuPwm pwm(m, params);
        f.connect();
        const std::vector<std::string> body = {"allocate_oids count=1", "config_digital_out oid=0 pin=PB7 value=1 default_value=1 max_duration=336000000",
                                               "set_digital_out_pwm_cycle oid=0 cycle_ticks=16800000"};
        std::vector<std::string> all = body;
        all.push_back("finalize_config crc=" + std::to_string(crc_of(body)));
        all.push_back("queue_digital_out oid=0 clock=33600000 on_ticks=16800000");
        CHECK(sent_equals(m, all));
    }
}

KC_TEST(mcu_pwm_errors) {
    // the connect-time failure of a pin set up by `setup`, with an optional dictionary text
    auto failure = [](const std::string& pin, const PwmSetup& s, const std::string& dict) {
        McuFixture f(kMain, dict);
        f.identify();
        KcPinParams params = f.printer->pins().parse_pin(pin, true);
        McuPwm pwm(f.mcu(), params);
        pwm.setup_max_duration(s.max_duration);
        pwm.setup_cycle_time(s.cycle_time, s.hardware);
        pwm.setup_start_value(s.start, s.shutdown);
        return pin_thrown([&] { f.connect(); });
    };
    const std::string skr2 = skr2_json();
    KC_CHECK_EQ(failure("PB7", {0., 0.1, false, 0., 0.5}, skr2), std::string("pin: shutdown value must be 0.0 or 1.0 on soft pwm"));
    KC_CHECK_EQ(failure("PB7", {2., 0.1, false, 0., 1.}, skr2), std::string("pin: Pin with max duration must have start value equal to shutdown value"));
    KC_CHECK_EQ(failure("PB7", {13.0, 0.1, false, 0., 0.}, skr2), std::string("pin: PWM pin max duration too large"));
    KC_CHECK_EQ(failure("PB7", {13.0, 0.1, true, 0., 0.}, skr2), std::string("pin: PWM pin max duration too large"));   // checked before the branch
    KC_CHECK_EQ(failure("PB7", {0., 13.0, false, 0., 0.}, skr2), std::string("pin: PWM pin cycle time too large"));
    // a hardware pin does not check its cycle time against 31 bits, and a software pin takes the shutdown value 1.0
    KC_CHECK_EQ(failure("PB7", {0., 13.0, true, 0., 0.}, skr2), std::string());
    KC_CHECK_EQ(failure("PB7", {0., 0.1, false, 0., 1.}, skr2), std::string());
    const std::string no_pwm_max = edit_dict(skr2, [](nlohmann::json& j) { j["config"].erase("PWM_MAX"); });
    KC_CHECK_EQ(failure("PB7", {0., 0.01, true, 0., 0.}, no_pwm_max), std::string("protocol: mcu 'mcu': Firmware constant 'PWM_MAX' not found"));
    // the software branch never reads PWM_MAX
    KC_CHECK_EQ(failure("PB7", {0., 0.01, false, 0., 0.}, no_pwm_max), std::string());
}

KC_TEST(mcu_pwm_move_slots) {
    // one move slot per oid-creating object, software and hardware alike: 300 PWM pins and 199 digital outs fill 499 of the 500
    auto connect_n = [](int pwms, int outs, bool hardware) {
        McuFixture f(kMain);
        f.identify();
        KcPinParams params = f.printer->pins().parse_pin("PB7", true);
        std::vector<std::unique_ptr<McuPwm>> pwm_pins;
        std::vector<std::unique_ptr<McuDigitalOut>> out_pins;
        for (int i = 0; i < pwms; i++) {
            pwm_pins.push_back(std::make_unique<McuPwm>(f.mcu(), params));
            pwm_pins.back()->setup_max_duration(0.);
            pwm_pins.back()->setup_cycle_time(0.01, hardware);
        }
        for (int i = 0; i < outs; i++) out_pins.push_back(std::make_unique<McuDigitalOut>(f.mcu(), params));
        return pin_thrown([&] { f.connect(); });
    };
    KC_CHECK_EQ(connect_n(300, 199, false), std::string());
    KC_CHECK_EQ(connect_n(300, 200, false), std::string());
    KC_CHECK_EQ(connect_n(301, 200, false), std::string("mcu: Too few moves available on MCU 'mcu'"));
    KC_CHECK_EQ(connect_n(300, 200, true), std::string());
    KC_CHECK_EQ(connect_n(301, 200, true), std::string("mcu: Too few moves available on MCU 'mcu'"));
}
