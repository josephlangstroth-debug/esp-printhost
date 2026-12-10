// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the plan 3 mcu track (contract 3.7, Changes 29, 111): McFixture (plan 2's McuFixture copied over p4_testenv.h, with the tape option), the
// configs kMcMain and kMcTwo, the print time kMcPt, the SKR2 dictionary text, the stepper double McStepper and the checks mc_body, mc_msg_is and mc_payload_has. Header-only,
// no test names. Every type sits in an anonymous namespace and every free function is inline: all plan 3 tests link into the one kc_p4_tests (contract 3.7).
// Plan 2's mcu_testenv.h belongs to kc_p3_tests and is never included here (contract 3.1).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "../golden/skr2_dict.h"
#include "p4_testenv.h"
#include <ph/kc/clock.h>
#include <ph/kc/cmdenc.h>
#include <ph/kc/config.h>
#include <ph/kc/configfile.h>
#include <ph/kc/feed.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/mcu_msg.h>
#include <ph/kc/module.h>
#include <ph/kc/poller.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/stepper.h>

namespace {

// a main MCU on a serial port, and a second one on the host-MCU socket (an absent chip, no baud read)
inline const std::string kMcMain = "[mcu]\nserial: /dev/null\n";
inline const std::string kMcTwo = kMcMain + "[mcu rpi]\nserial: /tmp/klipper_host_mcu\n";
// a print time whose print_time_to_clock at 168 MHz is 45360000, with a margin of one half tick on either side
inline constexpr double kMcPt = 45360000.5 / 168000000.0;

inline std::string mc_skr2() { return ph::kc::testdata::kSkr2DictJson; }

// A stepper that knows its name, its MCU and its oid (the abstract McuStepper of units/stepper.h): the pulse members do nothing, as plan 2's FakeStepper.
struct McStepper : ph::kc::McuStepper {
    McStepper(std::string name, ph::kc::McuModel& mcu, int oid = 0) : name_(std::move(name)), mcu_(mcu), oid_(oid) {}
    std::string get_name(bool short_name = false) const override {
        static const std::string prefix = "stepper_";
        return short_name && name_.compare(0, prefix.size(), prefix) == 0 ? name_.substr(prefix.size()) : name_;
    }
    ph::kc::McuModel& get_mcu() const override { return mcu_; }
    void setup_default_pulse_duration(double, bool) override {}
    std::pair<double, bool> get_pulse_duration() const override { return {0.0, false}; }
    int get_oid() const override { return oid_; }
private:
    std::string name_;
    ph::kc::McuModel& mcu_;
    int oid_;
};

// the object that `error_mcu` loads (PrinterMCUError): only its class label and the two handlers its constructor registers (plan 2's FakeErrorMcu)
struct McErrorMcu : ph::kc::Module {
    const char* class_label() const override { return "PrinterMCUError"; }
};

inline ph::kc::ModulePtr mc_error_mcu_factory(ph::kc::Printer& printer, ph::kc::Config&) {
    printer.register_event_handler("klippy:notify_mcu_shutdown", "PrinterMCUError._handle_notify_mcu_shutdown", [](const ph::kc::EventArgs&) {});
    printer.register_event_handler("klippy:notify_mcu_error", "PrinterMCUError._handle_notify_mcu_error", [](const ph::kc::EventArgs&) {});
    return std::make_shared<McErrorMcu>();
}

// The members are in TestPrinter's order (the Reactor dies before its Poller and Clock, the Printer first of all), plus the configfile object and the root
// Config. The constructor stands in for the read_config steps (a) to (c) of the start sequence and then calls every early hook of the table in order (the
// hooks `pins` and `mcu`): an exception of a hook propagates out of the constructor. With `tape` the tape log is begun BEFORE the Printer is built.
struct McFixture {
    TestHostEnv env;
    ph::kc::VirtualClock clock{0.0};
    ph::kc::Feed feed{0.0, {}, ph::kc::kNever};
    ph::kc::VirtualPoller poller{clock, &feed, -1};
    ph::kc::Reactor reactor{clock, poller};
    ph::kc::Recorders rec;
    bool tape_on_;                                           // right after rec: its initializer begins the tape log before the Printer exists
    ph::kc::FactoryTable table;
    std::shared_ptr<const ph::cfg::Loaded> loaded;
    std::unique_ptr<ph::kc::Printer> printer;
    std::shared_ptr<ph::kc::ConfigFileObject> cf;
    ph::kc::Config root;

    // main_dict and rpi_dict are dictionary file texts for StartArgs::dictionary_json[""] and ["rpi"]; an empty text is not put there
    explicit McFixture(const std::string& cfg_text, bool tape = false, const std::string& main_dict = mc_skr2(), const std::string& rpi_dict = std::string())
        : tape_on_(begin_tape(tape)),
          loaded(load_text(env, cfg_text)),
          printer(build_printer(*this, main_dict, rpi_dict)),
          cf(make_configfile(*this)),
          root(cf->read_main_config()) {
        for (const auto& hook : table.early_hooks()) hook.fn(*printer, root);
    }

    // `mcu` for the main MCU, `mcu rpi` for the second
    ph::kc::McuModel& mcu(const std::string& name = "mcu") { return *printer->lookup_as<ph::kc::McuModel>(name); }
    void identify() { printer->send_event("klippy:mcu_identify"); }
    void connect() { printer->send_event("klippy:connect"); }
    // the tape rows without the header line; empty while the log is off
    std::vector<std::string> tape() const {
        std::vector<std::string> out = rec.tape.lines();
        if (!out.empty()) out.erase(out.begin());
        return out;
    }

    std::vector<std::string> e_rows() const { return rec.events.lines(); }
    std::vector<std::string> k_rows() const { return rec.k.lines(); }

private:
    bool begin_tape(bool tape) {
        if (tape) rec.tape.begin("mcu_test", "bce533cf2f7164a325407871c56ebced0b14c6c608361dc3adc3177959cc967a", [this] { return clock.monotonic(); });
        return tape;
    }
    static std::unique_ptr<ph::kc::Printer> build_printer(McFixture& f, const std::string& main_dict, const std::string& rpi_dict) {
        ph::kc::register_core_factories(f.table);
        ph::kc::register_mcu_factories(f.table);
        f.table.add(ph::kc::FactoryEntry{"error_mcu", ph::kc::UnitStatus::Implemented, &mc_error_mcu_factory, nullptr, "McErrorMcu"});
        ph::kc::StartArgs args;
        if (!main_dict.empty()) args.dictionary_json[""] = main_dict;
        if (!rpi_dict.empty()) args.dictionary_json["rpi"] = rpi_dict;
        return std::make_unique<ph::kc::Printer>(f.reactor, f.env, f.table, f.rec, std::move(args), f.loaded);
    }
    static std::shared_ptr<ph::kc::ConfigFileObject> make_configfile(McFixture& f) {
        auto cf = std::make_shared<ph::kc::ConfigFileObject>(*f.printer, f.loaded);
        f.printer->registry().set("configfile", cf);
        return cf;
    }
};

// a tape row from its "fn": or "ev": key to the end (drops the n and t fields); the row unchanged when it has neither key
inline std::string mc_body(const std::string& row) {
    size_t fn = row.find("\"fn\":"), ev = row.find("\"ev\":");
    size_t at = fn < ev ? fn : ev;
    return at == std::string::npos ? row : row.substr(at);
}

// True when the sink record r is `text` encoded with m's dictionary and sent with these clocks and queue, notify_id 0 and from_python. Prints the first difference.
inline bool mc_msg_is(ph::kc::McuModel& m, const ph::kc::RecordingSink::Rec& r, const std::string& text, uint64_t min_clock, uint64_t req_clock, uint32_t cq) {
    auto hex = [](const std::vector<uint8_t>& b) {
        static const char* digits = "0123456789abcdef";
        std::string s;
        for (uint8_t c : b) { s += digits[c >> 4]; s += digits[c & 15]; }
        return s;
    };
    std::vector<uint8_t> want;
    std::string err;
    if (!ph::kc::CommandEncoder(m.dictionary()).create_command(text, want, &err)) {
        std::printf("mc_msg_is: \"%s\" does not encode: %s\n", text.c_str(), err.c_str());
        return false;
    }
    if (r.msg.bytes != want) {
        std::printf("mc_msg_is: \"%s\" is %s, expected %s\n", text.c_str(), hex(r.msg.bytes).c_str(), hex(want).c_str());
        return false;
    }
    if (r.msg.min_clock != min_clock || r.msg.req_clock != req_clock) {
        std::printf("mc_msg_is: \"%s\" has min_clock %llu req_clock %llu, expected %llu %llu\n", text.c_str(), (unsigned long long)r.msg.min_clock,
                    (unsigned long long)r.msg.req_clock, (unsigned long long)min_clock, (unsigned long long)req_clock);
        return false;
    }
    if (r.msg.cq != cq) {
        std::printf("mc_msg_is: \"%s\" has cq %u, expected %u\n", text.c_str(), r.msg.cq, cq);
        return false;
    }
    if (r.msg.notify_id != 0 || !r.msg.from_python) {
        std::printf("mc_msg_is: \"%s\" has notify_id %llu from_python %d, expected 0 1\n", text.c_str(), (unsigned long long)r.msg.notify_id, r.msg.from_python ? 1 : 0);
        return false;
    }
    return true;
}

// True when the payload bytes of the sink record r hold `bytes` as one contiguous run
inline bool mc_payload_has(const ph::kc::RecordingSink::Rec& r, std::initializer_list<int> bytes) {
    const std::vector<uint8_t> want(bytes.begin(), bytes.end());
    return std::search(r.msg.bytes.begin(), r.msg.bytes.end(), want.begin(), want.end()) != r.msg.bytes.end();
}

}  // namespace
