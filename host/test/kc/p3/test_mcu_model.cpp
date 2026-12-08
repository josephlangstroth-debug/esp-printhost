// SPDX-License-Identifier: GPL-3.0-only
// U.3 (contract 4.12, 4.3, D30, D33): McuModel construction, the early hook `mcu`, the `mcu` table row and the mcu labels; unit prefixes mcu_model_,
// mcu_factories_ and mcu_labels_. Row texts: the old c00 E rows 16-32 (F1 5.1), tracker items: F1 5.1.
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/chips.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_mcu.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

std::string event_handler_row(const std::string& event, const std::string& owner) {
    return "{\"ev\":\"event_handler\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\"}";
}

// the six registrations of MCU.__init__, in order
std::vector<std::string> mcu_handler_rows() {
    return {event_handler_row("klippy:firmware_restart", "MCU._firmware_restart"), event_handler_row("klippy:mcu_identify", "MCU._mcu_identify"),
            event_handler_row("klippy:connect", "MCU._connect"),                   event_handler_row("klippy:shutdown", "MCU._shutdown"),
            event_handler_row("klippy:disconnect", "MCU._disconnect"),             event_handler_row("klippy:ready", "MCU._ready")};
}

std::string timer_register_row(const std::string& owner) {
    return "{\"ev\":\"timer\",\"op\":\"register\",\"owner\":\"" + owner + "\",\"wake\":{\"f\":\"0x1.1c37937e08000p+53\"}}";
}

// the tracker items as "<section>.<option>"
std::vector<std::string> tracked_names(McuFixture& f) {
    std::vector<std::string> out;
    for (const auto& item : f.cf->tracker().items()) out.push_back(item.first.first + "." + item.first.second);
    return out;
}

}  // namespace

KC_TEST(mcu_model_construction_rows) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    std::vector<std::string> all = f.rows(), got;
    size_t first = 0;
    while (first < all.size() && all[first] != timer_register_row("ClockSync._get_clock_event")) first++;
    CHECK(first < all.size());
    if (first == all.size()) return;
    got.assign(all.begin() + static_cast<std::ptrdiff_t>(first), all.end());
    std::vector<std::string> want = {timer_register_row("ClockSync._get_clock_event"),
        "{\"ev\":\"load_object\",\"name\":\"error_mcu\",\"module\":\"error_mcu\",\"by\":\"MCU.__init__\"}",
        event_handler_row("klippy:notify_mcu_shutdown", "PrinterMCUError._handle_notify_mcu_shutdown"),
        event_handler_row("klippy:notify_mcu_error", "PrinterMCUError._handle_notify_mcu_error")};
    for (const std::string& r : mcu_handler_rows()) want.push_back(r);
    want.push_back("{\"ev\":\"add_object\",\"name\":\"mcu\",\"by\":\"add_printer_objects\"}");
    want.push_back(timer_register_row("SecondarySync._get_clock_event"));
    want.push_back("{\"ev\":\"load_hit\",\"name\":\"error_mcu\",\"by\":\"MCU.__init__\"}");
    for (const std::string& r : mcu_handler_rows()) want.push_back(r);
    want.push_back("{\"ev\":\"add_object\",\"name\":\"mcu rpi\",\"by\":\"add_printer_objects\"}");
    KC_CHECK_EQ(got, want);
}

KC_TEST(mcu_model_tracked_reads) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    const auto& items = f.cf->tracker().items();
    KC_CHECK_EQ(tracked_names(f), (std::vector<std::string>{"mcu.serial", "mcu.baud", "mcu.max_stepper_error", "mcu rpi.serial", "mcu rpi.max_stepper_error"}));
    if (items.size() != 5) return;   // the re-reads (note_valid = false) and the default restart_method add no sixth
    CHECK(items[0].second.kind == PyVal::Kind::Str);
    KC_CHECK_EQ(items[0].second.s, std::string("/dev/null"));
    CHECK(items[1].second.kind == PyVal::Kind::Int);
    KC_CHECK_EQ(items[1].second.i, (int64_t)250000);
    CHECK(items[2].second.kind == PyVal::Kind::Float);
    KC_CHECK_BITS_EQ(items[2].second.f, 2.5e-05);
    KC_CHECK_EQ(items[3].second.s, std::string("/tmp/klipper_host_mcu"));
    CHECK(items[4].second.kind == PyVal::Kind::Float);
    KC_CHECK_BITS_EQ(items[4].second.f, 2.5e-05);
}

KC_TEST(mcu_model_chip_and_registry) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    CHECK(f.printer->pins().chip("mcu") == static_cast<PinChip*>(&f.mcu()));
    CHECK(f.printer->pins().chip("rpi") == static_cast<PinChip*>(&f.mcu("mcu rpi")));
    KC_CHECK_EQ(f.mcu().name(), std::string("mcu"));
    KC_CHECK_EQ(f.mcu("mcu rpi").name(), std::string("rpi"));
    KC_CHECK_EQ(std::string(f.mcu().class_label()), std::string("MCU"));
    CHECK(f.mcu().has_get_status());                            // mcu.py:1001 defines get_status
    std::vector<std::string> order;
    for (const ObjectEntry& e : f.printer->registry().entries())
        if (e.name == "pins" || e.name == "error_mcu" || e.name == "mcu" || e.name == "mcu rpi") order.push_back(e.name);
    KC_CHECK_EQ(order, (std::vector<std::string>{"pins", "error_mcu", "mcu", "mcu rpi"}));
    KC_CHECK_EQ(f.rec.mcus.size(), (size_t)2);
    if (f.rec.mcus.size() == 2) {
        KC_CHECK_EQ(f.rec.mcus[0].name, std::string("mcu"));
        KC_CHECK_EQ(f.rec.mcus[1].name, std::string("rpi"));
        CHECK(f.rec.mcus[0].sink.get() == &f.mcu().sink());
        CHECK(f.rec.mcus[1].sink.get() == &f.mcu("mcu rpi").sink());
    }
    CHECK(f.mcu().is_fileoutput());
    CHECK(f.mcu("mcu rpi").is_fileoutput());
}

KC_TEST(mcu_model_default_queue_first) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    KC_CHECK_EQ(f.mcu().alloc_command_queue(), 1u);       // the default queue took ordinal 0 on each sink (D30)
    KC_CHECK_EQ(f.mcu("mcu rpi").alloc_command_queue(), 1u);
    KC_CHECK_EQ(f.mcu().alloc_command_queue(), 2u);
}

KC_TEST(mcu_model_missing_serial_error) {
    bool is_config_error = false;
    try { McuFixture f("[mcu]\n"); } catch (const ConfigError&) { is_config_error = true; } catch (const std::exception&) {}
    CHECK(is_config_error);
    KC_CHECK_EQ(what_of([] { McuFixture f("[mcu]\n"); }), std::string("Option 'serial' in section 'mcu' must be specified"));
}

KC_TEST(mcu_model_max_stepper_error_value) {
    McuFixture a(kMain);
    KC_CHECK_BITS_EQ(a.mcu().get_max_stepper_error(), 0.000025);
    McuFixture b(kMain + "max_stepper_error: 0.0001\n");
    KC_CHECK_BITS_EQ(b.mcu().get_max_stepper_error(), 0.0001);
    bool is_config_error = false;
    try { McuFixture c(kMain + "max_stepper_error: -1\n"); } catch (const ConfigError&) { is_config_error = true; } catch (const std::exception&) {}
    CHECK(is_config_error);
    KC_CHECK_EQ(what_of([] { McuFixture c(kMain + "max_stepper_error: -1\n"); }), std::string("Option 'max_stepper_error' in section 'mcu' must have minimum of 0.0"));
}

// The shells of the handlers that run after the cut. Printer::register_event_handler runs every klippy:shutdown handler in its own try and drops a
// std::exception (klippy.py:211-215), so the NotPortedError of MCU._shutdown does not reach the sender: the test pins that and the owner in the row.
// MCU._disconnect cannot be reached through send_event: the earlier GCodeDispatch._handle_disconnect shell throws first.
KC_TEST(mcu_model_shell_handlers) {
    McuFixture f(kMain);
    KC_CHECK_EQ(what_of([&] { f.printer->send_event("klippy:firmware_restart"); }), std::string("MCU._firmware_restart: plan 5"));
    KC_CHECK_EQ(what_of([&] { f.printer->send_event("klippy:shutdown"); }), std::string());
    std::vector<std::string> rows = f.rows();
    size_t last_send = rows.size();
    for (size_t i = 0; i < rows.size(); i++)
        if (rows[i].find("\"ev\":\"send_event\"") != std::string::npos && rows[i].find("klippy:shutdown") != std::string::npos) last_send = i;
    CHECK(last_send < rows.size());
    if (last_send < rows.size())
        KC_CHECK_EQ(rows[last_send], std::string("{\"ev\":\"send_event\",\"event\":\"klippy:shutdown\",\"handlers\":[\"GCodeDispatch._handle_shutdown\","
                                                 "\"GCodeIO._handle_shutdown\",\"MCU._shutdown\"]}"));
    KC_CHECK_EQ(what_of([&] { f.printer->send_event("klippy:ready"); }), std::string());   // a file-mode _ready returns at once
}

KC_TEST(mcu_factories_table_rows) {
    FactoryTable t;
    register_core_factories(t);
    register_mcu_factories(t);
    const FactoryEntry* e = t.find("mcu");
    CHECK(e != nullptr);
    if (e) {
        CHECK(e->status == UnitStatus::Implemented);
        CHECK(e->load_config == nullptr);
        CHECK(e->load_config_prefix == nullptr);
        KC_CHECK_EQ(std::string(e->unit), std::string("McuModel"));
    }
    std::vector<std::string> names;
    std::vector<int> orders;
    for (const auto& h : t.early_hooks()) { names.push_back(h.name); orders.push_back(h.order); }
    KC_CHECK_EQ(names, (std::vector<std::string>{"pins", "mcu"}));
    CHECK(orders == (std::vector<int>{10, 20}));
}

KC_TEST(mcu_labels_texts) {
    KC_CHECK_EQ(std::string(lbl::MCUInit), std::string("MCU.__init__"));
    KC_CHECK_EQ(std::string(lbl::MCUFirmwareRestart), std::string("MCU._firmware_restart"));
    KC_CHECK_EQ(std::string(lbl::MCUMcuIdentify), std::string("MCU._mcu_identify"));
    KC_CHECK_EQ(std::string(lbl::MCUConnect), std::string("MCU._connect"));
    KC_CHECK_EQ(std::string(lbl::MCUShutdown), std::string("MCU._shutdown"));
    KC_CHECK_EQ(std::string(lbl::MCUDisconnect), std::string("MCU._disconnect"));
    KC_CHECK_EQ(std::string(lbl::MCUReady), std::string("MCU._ready"));
    std::vector<std::string> in_array;
    for (const char* l : lbl::kLabelsMcu) in_array.push_back(l);
    KC_CHECK_EQ(std::string(lbl::MCUFirmwareRestartBridge), std::string("MCU._firmware_restart_bridge"));   // U.4
    KC_CHECK_EQ(std::string(lbl::MCUTrsyncShutdown), std::string("MCU_trsync._shutdown"));   // U.10
    KC_CHECK_EQ(in_array.size(), (size_t)11);   // the seven above, the bridge handler of U.4, the U.2 pair and the trsync handler of U.10
    for (const char* l : {lbl::MCUInit, lbl::MCUFirmwareRestart, lbl::MCUMcuIdentify, lbl::MCUConnect, lbl::MCUShutdown, lbl::MCUDisconnect, lbl::MCUReady,
                          lbl::MCUFirmwareRestartBridge, lbl::ClockSyncGetClockEvent, lbl::SecondarySyncGetClockEvent, lbl::MCUTrsyncShutdown}) {
        int n = 0;
        for (const std::string& s : in_array) if (s == l) n++;
        KC_CHECK_EQ(n, 1);
    }
}
