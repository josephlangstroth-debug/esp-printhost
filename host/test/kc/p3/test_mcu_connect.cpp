// SPDX-License-Identifier: GPL-3.0-only
// U.6 (contract 4.12): the config API and the klippy:connect body of McuModel; unit prefix mcu_connect_. Values: F1 0 item 3, F1 5.3, F1 5.5, F1 7, F5 C10
// (the rpi pair), mcu.py:678-679 (live callback list), 717-722, 761-768 (file-mode get_config, move slots), serialhdl.py:256-258 (send).
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

const std::string kDigitalOut = "config_digital_out oid=0 pin=PA1 value=0 default_value=0 max_duration=0";

// What connect() throws for one config line on a fresh main MCU (oid 0 created, the line added): "" when nothing, else the class and what(). An
// EnumerationError also gives its two fields; the catches go from the most derived class to the least.
std::string connect_error(const std::string& cmd) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    m.create_oid();
    m.add_config_cmd(cmd);
    try { f.connect(); }
    catch (const EnumerationError& e) { return "enumeration: " + std::string(e.what()) + " [" + e.enum_name + "][" + e.enum_value + "]"; }
    catch (const ProtocolError& e) { return std::string("protocol: ") + e.what(); }
    catch (const ConfigError& e) { return std::string("config: ") + e.what(); }
    catch (const PinError& e) { return std::string("pin: ") + e.what(); }
    catch (const McuError& e) { return std::string("mcu: ") + e.what(); }
    catch (const std::exception& e) { return std::string("other: ") + e.what(); }
    return std::string();
}

// the class and text that f throws, "" when it throws nothing
std::string connect_thrown(const std::function<void()>& f) {
    try { f(); }
    catch (const ProtocolError& e) { return std::string("protocol: ") + e.what(); }
    catch (const McuError& e) { return std::string("mcu: ") + e.what(); }
    catch (const std::exception& e) { return std::string("other: ") + e.what(); }
    return std::string();
}

}  // namespace

KC_TEST(mcu_connect_config_api_oids_and_callbacks) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    KC_CHECK_EQ(m.create_oid(), 0);
    KC_CHECK_EQ(m.create_oid(), 1);
    KC_CHECK_EQ(m.create_oid(), 2);
    m.register_config_callback([&m] { m.add_config_cmd("config_trsync oid=0"); });
    m.add_config_cmd("queue_digital_out oid=0 clock=0 on_ticks=0", true, true);   // is_init wins over on_restart: the init list
    m.add_config_cmd("update_digital_out oid=0 value=1", false, true);            // the restart list: resolved, never sent
    KC_CHECK_EQ(m.sink().records().size(), (size_t)0);
    f.connect();
    const std::vector<std::string> body = {"allocate_oids count=3", "config_trsync oid=0"};
    CHECK(sent_equals(m, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body)), "queue_digital_out oid=0 clock=0 on_ticks=0"}));
}

KC_TEST(mcu_connect_rpi_stream) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    f.identify();
    f.connect();
    McuModel& r = f.mcu("mcu rpi");
    const auto& recs = r.sink().records();
    KC_CHECK_EQ(recs.size(), (size_t)2);
    if (recs.size() == 2) {
        KC_CHECK_EQ(hex_bytes(recs[0].msg.bytes), std::string("0800"));
        KC_CHECK_EQ(hex_bytes(recs[1].msg.bytes), std::string("068ec9cdef14"));
        for (const auto& rec : recs) {
            KC_CHECK_EQ(rec.msg.cq, 0u);
            KC_CHECK_EQ(rec.msg.min_clock, (uint64_t)0);
            KC_CHECK_EQ(rec.msg.req_clock, (uint64_t)0);
            KC_CHECK_EQ(rec.msg.notify_id, (uint64_t)0);
            CHECK(rec.msg.from_python);
            CHECK(rec.phase == 'C');
        }
    }
    CHECK(sent_equals(r, {"allocate_oids count=0", "finalize_config crc=3912464276"}));
    // the main MCU holds a pair of its own on its own sink (D30)
    KC_CHECK_EQ(f.mcu().sink().records().size(), (size_t)2);
    CHECK(&f.mcu().sink() != &r.sink());
}

KC_TEST(mcu_connect_rpi_command_in_stream) {   // review focus 3: the secondary model builds its stream by the same code as the main one (no hard-coded pair of lines)
    McuFixture f(kTwo, skr2_json(), linux_json());
    f.identify();
    McuModel& r = f.mcu("mcu rpi");
    KC_CHECK_EQ(r.create_oid(), 0);
    const std::string cmd = kDigitalOut;
    r.add_config_cmd(cmd);
    f.connect();
    const std::vector<std::string> body = {"allocate_oids count=1", cmd};
    CHECK(sent_equals(r, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))}));   // the pin is resolved by the rpi resolver
    CHECK(crc_of(body) != 3912464276u);   // not the crc of the empty pair
    const std::vector<std::string> own = {"allocate_oids count=0"};
    CHECK(sent_equals(f.mcu(), {own[0], "finalize_config crc=" + std::to_string(crc_of(own))}));   // the main sink holds only its own pair
}

KC_TEST(mcu_connect_callbacks_live_list) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    std::vector<std::string> order;
    m.register_config_callback([&] {
        order.push_back("A");
        m.register_config_callback([&] { order.push_back("B"); });   // registered while the list is being run: called in the same pass, after C
    });
    m.register_config_callback([&] { order.push_back("C"); });
    f.connect();
    KC_CHECK_EQ(order, (std::vector<std::string>{"A", "C", "B"}));
}

KC_TEST(mcu_connect_pin_alias_crc) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    f.printer->pins().get_pin_resolver("mcu").alias_pin("x_dir_pin", "PE1");
    m.create_oid();
    m.add_config_cmd("config_digital_out oid=0 pin=x_dir_pin value=0 default_value=0 max_duration=0");
    f.connect();
    const std::vector<std::string> body = {"allocate_oids count=1", "config_digital_out oid=0 pin=PE1 value=0 default_value=0 max_duration=0"};
    // finalize_config is added after the rewrite and is not in the crc
    CHECK(sent_equals(m, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))}));
}

KC_TEST(mcu_connect_error_mapping) {
    KC_CHECK_EQ(connect_error("config_digital_out oid=0 pin=NOPE value=0 default_value=0 max_duration=0"),
                std::string("config: Pin 'NOPE' is not a valid pin name on mcu 'mcu'"));
    KC_CHECK_EQ(connect_error("no_such_cmd oid=1"), std::string("protocol: mcu 'mcu': Unknown command: no_such_cmd"));
    // PH0 is reserved by the identify of the skr2 dictionary: the library's PinError reaches the sender as the kc PinError
    KC_CHECK_EQ(connect_error("config_digital_out oid=0 pin=PH0 value=0 default_value=0 max_duration=0"), std::string("pin: pin PH0 is reserved for crystal"));
    // an enumeration other than pin: the text as it is (no prefix, F1 7), with the two fields
    KC_CHECK_EQ(connect_error("spi_set_bus oid=0 spi_bus=NOSUCH mode=3 rate=5000000"),
                std::string("enumeration: Unknown value 'NOSUCH' in enumeration 'spi_bus' [spi_bus][NOSUCH]"));
}

KC_TEST(mcu_connect_get_config_lookup_first) {
    McuFixture f(kMain, edit_dict(skr2_json(), [](nlohmann::json& j) { j["commands"].erase("get_config"); }));
    f.identify();
    McuModel& m = f.mcu();
    bool ran = false;
    m.register_config_callback([&ran] { ran = true; });
    m.add_config_cmd("config_trsync oid=0");
    KC_CHECK_EQ(connect_thrown([&] { f.connect(); }), std::string("protocol: mcu 'mcu': Unknown command: get_config"));
    CHECK(!ran);
    CHECK(m.sink().records().empty());
}

KC_TEST(mcu_connect_too_few_moves) {
    {
        McuFixture f(kMain);
        f.identify();
        for (int i = 0; i < 499; i++) f.mcu().request_move_queue_slot();
        KC_CHECK_EQ(connect_thrown([&] { f.connect(); }), std::string());
    }
    McuFixture g(kMain);
    g.identify();
    for (int i = 0; i < 501; i++) g.mcu().request_move_queue_slot();   // move_count is 500 in file mode
    KC_CHECK_EQ(connect_thrown([&] { g.connect(); }), std::string("mcu: Too few moves available on MCU 'mcu'"));
}

KC_TEST(mcu_connect_ready_returns) {
    McuFixture f(kMain);
    f.identify();
    f.connect();
    KC_CHECK_EQ(what_of([&] { f.printer->send_event("klippy:ready"); }), std::string());   // MCU._ready returns at once in file mode
}

namespace {

// a pin of one type set up through the pin registry, as the class it really is
template <class T>
T& pin_as(const std::shared_ptr<PinObject>& p) {
    T* t = dynamic_cast<T*>(p.get());
    if (t == nullptr) throw std::runtime_error("pin object of another class");
    return *t;
}

// One rail of the m01 construction order (F2b 4): the stepper first (its oid is taken at once, its line is added by the callback), then the enable pin and
// the endstop, whose oids come at connect and at the endstop's own construction.
void bare1_rail(McuFixture& f, const std::string& step, const std::string& dir, const std::string& enable, const std::string& endstop) {
    McuModel& m = f.mcu();
    const int oid = m.create_oid();
    m.register_config_callback([&m, oid, step, dir] {
        m.add_config_cmd("config_stepper oid=" + std::to_string(oid) + " step_pin=" + step + " dir_pin=" + dir + " invert_step=0 step_pulse_ticks=336");
    });
    pin_as<McuDigitalOut>(f.printer->pins().setup_pin("digital_out", enable)).setup_max_duration(0.);
    f.printer->pins().setup_pin("endstop", endstop);
}

}  // namespace

KC_TEST(mcu_connect_bare1_stream) {   // the whole config stream of [m01] (bare1.kcfg), built with the model's own API in the order of F2b 4
    McuFixture f(std::string("[mcu]\nserial: /dev/serial/by-id/kc-bare1-unused\n"));
    f.identify();
    McuModel& m = f.mcu();
    bare1_rail(f, "PE2", "PE3", "!PE4", "^PA0");
    bare1_rail(f, "PE5", "PE6", "!PE7", "^PA1");
    bare1_rail(f, "PD4", "PD5", "!PD6", "^PA2");
    // the extruder: its thermistor, its heater pin, its stepper and its enable pin
    McuAdc& adc = pin_as<McuAdc>(f.printer->pins().setup_pin("adc", "PC0"));
    adc.setup_adc_sample(0.001, 8, 1290.5 / 32760.0, 32302.5 / 32760.0, 4);
    adc.setup_adc_callback(0.3, [](double, double) {});
    McuPwm& heater = pin_as<McuPwm>(f.printer->pins().setup_pin("pwm", "PB0"));
    heater.setup_max_duration(5.0);
    heater.setup_cycle_time(0.1, false);
    heater.setup_start_value(0., 0.);
    const int e_oid = m.create_oid();
    m.register_config_callback([&m, e_oid] {
        m.add_config_cmd("config_stepper oid=" + std::to_string(e_oid) + " step_pin=PD7 dir_pin=PD8 invert_step=0 step_pulse_ticks=336");
    });
    pin_as<McuDigitalOut>(f.printer->pins().setup_pin("digital_out", "!PD9")).setup_max_duration(0.);
    f.connect();
    const std::string stepper_tail = " invert_step=0 step_pulse_ticks=336";
    const std::vector<std::string> body = {
        "allocate_oids count=16",
        "config_stepper oid=0 step_pin=PE2 dir_pin=PE3" + stepper_tail,
        "config_digital_out oid=10 pin=PE4 value=1 default_value=1 max_duration=0",
        "config_endstop oid=1 pin=PA0 pull_up=1",
        "config_trsync oid=2",
        "config_stepper oid=3 step_pin=PE5 dir_pin=PE6" + stepper_tail,
        "config_digital_out oid=11 pin=PE7 value=1 default_value=1 max_duration=0",
        "config_endstop oid=4 pin=PA1 pull_up=1",
        "config_trsync oid=5",
        "config_stepper oid=6 step_pin=PD4 dir_pin=PD5" + stepper_tail,
        "config_digital_out oid=12 pin=PD6 value=1 default_value=1 max_duration=0",
        "config_endstop oid=7 pin=PA2 pull_up=1",
        "config_trsync oid=8",
        "config_analog_in oid=13 pin=PC0",
        "config_digital_out oid=14 pin=PB0 value=0 default_value=0 max_duration=840000000",
        "set_digital_out_pwm_cycle oid=14 cycle_ticks=16800000",
        "config_stepper oid=9 step_pin=PD7 dir_pin=PD8" + stepper_tail,
        "config_digital_out oid=15 pin=PD9 value=1 default_value=1 max_duration=0"};
    KC_CHECK_EQ(body.size(), (size_t)18);
    KC_CHECK_EQ(crc_of(body), 3215279577u);
    std::vector<std::string> all = body;
    all.push_back("finalize_config crc=3215279577");
    all.push_back("query_analog_in oid=13 clock=189840000 sample_ticks=168000 sample_count=8 rest_ticks=50400000 min_value=1290 max_value=32303 range_check_count=4");
    all.push_back("queue_digital_out oid=14 clock=33600000 on_ticks=0");
    CHECK(sent_equals(m, all));
}
