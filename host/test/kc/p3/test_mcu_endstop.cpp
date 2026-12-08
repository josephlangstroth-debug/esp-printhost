// SPDX-License-Identifier: GPL-3.0-only
// U.11 (contract 4.12): McuEndstop and McuModel::setup_pin; unit prefixes mcu_endstop_ and mcu_pin_setup_. Values: F1 5.2 and 5.3, [c00] lines 19-20
// (config_endstop and config_trsync with the oids renumbered), mcu.py:287-353 and mcu.py:844-849.
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/chips.h>
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/stepper.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

using namespace ph::kc;

// the registered callback captures `this`: no pin object may be copied or moved
static_assert(!std::is_copy_constructible_v<McuEndstop> && !std::is_move_constructible_v<McuEndstop>, "McuEndstop must not be copied or moved");
static_assert(!std::is_copy_assignable_v<McuEndstop> && !std::is_move_assignable_v<McuEndstop>, "McuEndstop must not be assigned");

namespace {

// the class and text that f throws: "" when it throws nothing, "pin: <what>" for a PinError, "not ported: <what>" for a NotPortedError, "other: <what>" otherwise
std::string endstop_thrown(const std::function<void()>& f) {
    try { f(); }
    catch (const PinError& e) { return std::string("pin: ") + e.what(); }
    catch (const NotPortedError& e) { return std::string("not ported: ") + e.what(); }
    catch (const std::exception& e) { return std::string("other: ") + e.what(); }
    return std::string();
}

// the klippy:shutdown row of one MCU_trsync._shutdown registration (F2a 4.7)
const std::string kEndstopShutdownRow = "{\"ev\":\"event_handler\",\"event\":\"klippy:shutdown\",\"owner\":\"MCU_trsync._shutdown\"}";

// the stream of one endstop on pin `pin` with pull_up `pullup`: allocate_oids, config_endstop (oid 0), config_trsync (oid 1) and the checksum line
std::vector<std::string> endstop_stream(const std::string& pin, int pullup) {
    const std::vector<std::string> body = {"allocate_oids count=2", "config_endstop oid=0 pin=" + pin + " pull_up=" + std::to_string(pullup), "config_trsync oid=1"};
    return {body[0], body[1], body[2], "finalize_config crc=" + std::to_string(crc_of(body))};
}

// connects a fresh main MCU with one endstop set up through the pin registry
bool endstop_connects_with(const std::string& desc, const std::string& pin, int pullup) {
    McuFixture f(kMain);
    f.identify();
    std::shared_ptr<PinObject> e = f.printer->pins().setup_pin("endstop", desc);
    f.connect();
    return sent_equals(f.mcu(), endstop_stream(pin, pullup));
}

}  // namespace

KC_TEST(mcu_endstop_lines_and_pullup) {
    CHECK(endstop_connects_with("^PE4", "PE4", 1));    // [c00] lines 19-20 (oids renumbered): the endstop callback runs before the trsync one
    CHECK(endstop_connects_with("PC1", "PC1", 0));
    CHECK(endstop_connects_with("~PA0", "PA0", -1));
}

KC_TEST(mcu_endstop_oid_order) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    const std::vector<std::string> before = f.rows();
    std::shared_ptr<PinObject> e = f.printer->pins().setup_pin("endstop", "^PE4");
    const std::vector<std::string> after = f.rows();
    CHECK(after.size() == before.size() + 1);   // the one MCU_trsync._shutdown registration of the dispatcher
    if (after.size() == before.size() + 1) KC_CHECK_EQ(after.back(), kEndstopShutdownRow);
    KC_CHECK_EQ(m.create_oid(), 2);              // the endstop took oid 0 and its trsync oid 1
    KC_CHECK_EQ(m.alloc_command_queue(), 2u);    // the default queue is 0 and the trsync's own queue 1
}

KC_TEST(mcu_pin_setup_dispatch) {
    {   // each pin type gives its class
        McuFixture f(kMain);
        f.identify();
        std::shared_ptr<PinObject> e = f.printer->pins().setup_pin("endstop", "PE4");
        std::shared_ptr<PinObject> d = f.printer->pins().setup_pin("digital_out", "PD6");
        std::shared_ptr<PinObject> p = f.printer->pins().setup_pin("pwm", "PB0");
        std::shared_ptr<PinObject> a = f.printer->pins().setup_pin("adc", "PC1");
        CHECK(dynamic_cast<McuEndstop*>(e.get()) != nullptr);
        CHECK(dynamic_cast<McuDigitalOut*>(d.get()) != nullptr);
        CHECK(dynamic_cast<McuPwm*>(p.get()) != nullptr);
        CHECK(dynamic_cast<McuAdc*>(a.get()) != nullptr);
        CHECK(dynamic_cast<McuEndstop*>(d.get()) == nullptr);
    }
    {   // the model keeps the objects alive: their callbacks still run after the returned pointers are dropped
        McuFixture f(kMain);
        f.identify();
        f.printer->pins().setup_pin("digital_out", "PD6");
        f.connect();
        const std::vector<std::string> body = {"allocate_oids count=1", "config_digital_out oid=0 pin=PD6 value=0 default_value=0 max_duration=336000000"};
        CHECK(sent_equals(f.mcu(), {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))}));
    }
}

KC_TEST(mcu_pin_setup_unsupported_type) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    KcPinParams params = f.printer->pins().parse_pin("PE4", false);
    KC_CHECK_EQ(endstop_thrown([&] { m.setup_pin("foo", params); }), std::string("pin: pin type foo not supported on mcu"));
    KC_CHECK_EQ(endstop_thrown([&] { f.printer->pins().setup_pin("foo", "PD6"); }), std::string("pin: pin type foo not supported on mcu"));
}

KC_TEST(mcu_endstop_shells) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    std::shared_ptr<PinObject> p = f.printer->pins().setup_pin("endstop", "^PE4");
    McuEndstop* e = dynamic_cast<McuEndstop*>(p.get());
    CHECK(e != nullptr);
    if (e == nullptr) return;
    KC_CHECK_EQ(endstop_thrown([&] { e->home_start(0., 0.001, 1, 0.); }), std::string("not ported: MCU_endstop.home_start: plan 3"));
    KC_CHECK_EQ(endstop_thrown([&] { e->home_wait(1.); }), std::string("not ported: MCU_endstop.home_wait: plan 3"));
    KC_CHECK_EQ(endstop_thrown([&] { e->query_endstop(0.); }), std::string("not ported: MCU_endstop.query_endstop: plan 3"));
    FakeStepper s("stepper_x", m);
    e->add_stepper(s);   // forwarded to the dispatcher
    KC_CHECK_EQ(e->get_steppers().size(), (size_t)1);
    CHECK(e->get_steppers().front() == &s);
    CHECK(&e->get_mcu() == &m);
}
