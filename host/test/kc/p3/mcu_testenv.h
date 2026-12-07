// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the mcu track (contract 3.4, 3.9 and Changes 14, 48): McuFixture (a Printer that carries dictionaries, which TestPrinter's StartArgs{} cannot),
// the configs kMain and kTwo, the two dictionary texts, the doubles FakeStepper and a fake `error_mcu` row, and the checks that U.4 to U.12 share.
// Header-only, no test names. Every type sits in an anonymous namespace and every free function is inline (an unused helper is no -Wunused-function error, and
// sent_equals may call McuModel::dictionary() before U.4 defines it): all tests link into the one kc_p3_tests, so two files with the same helper name would
// clash (contract 3.9). The same doubles are repeated in p3_testenv.h, motion_testenv.h and test_io_util.h by design (Changes 48).
#pragma once
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>
#include "ph/cfg/crc32.h"
#include "../golden/skr2_dict.h"
#include "p3_testenv.h"
#include <ph/kc/clock.h>
#include <ph/kc/cmdenc.h>
#include <ph/kc/config.h>
#include <ph/kc/configfile.h>
#include <ph/kc/errors.h>
#include <ph/kc/feed.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/poller.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/stepper.h>

namespace {

// the configs of every test file of the track: a main MCU on a serial port, and a second one on the host-MCU socket (an absent chip, no baud read)
inline const std::string kMain = "[mcu]\nserial: /dev/null\n";
inline const std::string kTwo = kMain + "[mcu rpi]\nserial: /tmp/klipper_host_mcu\n";

// an E row without the `"i":N,` that follows its opening brace
inline std::string strip_i(const std::string& row) {
    if (row.compare(0, 5, "{\"i\":") != 0) return row;
    size_t end = row.find(',', 5);
    return end == std::string::npos ? row : "{" + row.substr(end + 1);
}

// the what() of the std::exception that f throws, "" when none
inline std::string what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

inline std::string skr2_json() { return ph::kc::testdata::kSkr2DictJson; }

// a dictionary text edited through nlohmann (the keys come back in sorted order, which json_mini reads in any case)
inline std::string edit_dict(const std::string& json, const std::function<void(nlohmann::json&)>& f) {
    nlohmann::json j = nlohmann::json::parse(json);
    f(j);
    return j.dump();
}

// The dictionary of a linux-process MCU: the skr2 messages (contract 4.12: ids 8 and 6 are the same in both) with the constants of the host MCU and no `reset`.
inline std::string linux_json() {
    return edit_dict(skr2_json(), [](nlohmann::json& j) {
        j["config"] = nlohmann::json{{"ADC_MAX", 4095}, {"CLOCK_FREQ", 50000000}, {"MCU", "linux"}, {"PCA9685_MAX", 4096}, {"PWM_MAX", 32768}, {"STATS_SUMSQ_BASE", 256}};
        j["commands"].erase("reset");
    });
}

// zlib.crc32 over the lines joined by "\n" (the text that _build_config checksums)
inline uint32_t crc_of(const std::vector<std::string>& lines) {
    std::string joined;
    for (size_t i = 0; i < lines.size(); i++) { if (i) joined += "\n"; joined += lines[i]; }
    return ph::cfg::crc32_update(0, joined.data(), joined.size());
}

inline std::string hex_bytes(const std::vector<uint8_t>& b) {
    static const char* digits = "0123456789abcdef";
    std::string s;
    for (uint8_t c : b) { s += digits[c >> 4]; s += digits[c & 15]; }
    return s;
}

// A stepper that only knows its name and its MCU (the abstract McuStepper of units/stepper.h): the other two members do nothing.
struct FakeStepper : ph::kc::McuStepper {
    FakeStepper(std::string name, ph::kc::McuModel& mcu) : name_(std::move(name)), mcu_(mcu) {}
    std::string get_name(bool short_name = false) const override {
        static const std::string prefix = "stepper_";
        return short_name && name_.compare(0, prefix.size(), prefix) == 0 ? name_.substr(prefix.size()) : name_;
    }
    ph::kc::McuModel& get_mcu() const override { return mcu_; }
    void setup_default_pulse_duration(double, bool) override {}
    std::pair<double, bool> get_pulse_duration() const override { return {0.0, false}; }
private:
    std::string name_;
    ph::kc::McuModel& mcu_;
};

// the object that `error_mcu` loads (PrinterMCUError): only its class label and the two handlers its constructor registers (old c00 E rows 18-19)
struct FakeErrorMcu : ph::kc::Module {
    const char* class_label() const override { return "PrinterMCUError"; }
};

inline ph::kc::ModulePtr fake_error_mcu_factory(ph::kc::Printer& printer, ph::kc::Config&) {
    printer.register_event_handler("klippy:notify_mcu_shutdown", "PrinterMCUError._handle_notify_mcu_shutdown", [](const ph::kc::EventArgs&) {});
    printer.register_event_handler("klippy:notify_mcu_error", "PrinterMCUError._handle_notify_mcu_error", [](const ph::kc::EventArgs&) {});
    return std::make_shared<FakeErrorMcu>();
}

// The members are in TestPrinter's order (the Reactor dies before its Poller and Clock, the Printer first of all), plus the configfile object and the root
// Config. The constructor stands in for the read_config steps (a) to (c) of the start sequence and then calls every early hook of the table in order (the
// hooks `pins` and `mcu`): an exception of a hook propagates out of the constructor.
struct McuFixture {
    TestHostEnv env;
    ph::kc::VirtualClock clock{0.0};
    ph::kc::Feed feed{0.0, {}, ph::kc::kNever};
    ph::kc::VirtualPoller poller{clock, &feed, -1};
    ph::kc::Reactor reactor{clock, poller};
    ph::kc::Recorders rec;
    ph::kc::FactoryTable table;
    std::shared_ptr<const ph::cfg::Loaded> loaded;
    std::unique_ptr<ph::kc::Printer> printer;
    std::shared_ptr<ph::kc::ConfigFileObject> cf;
    ph::kc::Config root;

    // main_dict and rpi_dict are dictionary file texts for StartArgs::dictionary_json[""] and ["rpi"]; an empty text is not put there
    explicit McuFixture(const std::string& cfg_text, const std::string& main_dict = skr2_json(), const std::string& rpi_dict = std::string())
        : loaded(load_text(env, cfg_text)),
          printer(build_printer(*this, main_dict, rpi_dict)),
          cf(make_configfile(*this)),
          root(cf->read_main_config()) {
        for (const auto& hook : table.early_hooks()) hook.fn(*printer, root);
    }

    // `mcu` for the main MCU, `mcu rpi` for the second
    ph::kc::McuModel& mcu(const std::string& name = "mcu") { return *printer->lookup_as<ph::kc::McuModel>(name); }
    void identify() { printer->send_event("klippy:mcu_identify"); }
    void connect() { printer->send_event("klippy:connect"); }

    std::vector<std::string> e_rows() const { return rec.events.lines(); }
    std::vector<std::string> k_rows() const { return rec.k.lines(); }
    // the E rows without their index
    std::vector<std::string> rows() const {
        std::vector<std::string> out = e_rows();
        for (std::string& r : out) r = strip_i(r);
        return out;
    }

private:
    static std::unique_ptr<ph::kc::Printer> build_printer(McuFixture& f, const std::string& main_dict, const std::string& rpi_dict) {
        ph::kc::register_core_factories(f.table);
        ph::kc::register_mcu_factories(f.table);
        f.table.add(ph::kc::FactoryEntry{"error_mcu", ph::kc::UnitStatus::Implemented, &fake_error_mcu_factory, nullptr, "FakeErrorMcu"});
        ph::kc::StartArgs args;
        if (!main_dict.empty()) args.dictionary_json[""] = main_dict;
        if (!rpi_dict.empty()) args.dictionary_json["rpi"] = rpi_dict;
        return std::make_unique<ph::kc::Printer>(f.reactor, f.env, f.table, f.rec, std::move(args), f.loaded);
    }
    static std::shared_ptr<ph::kc::ConfigFileObject> make_configfile(McuFixture& f) {
        auto cf = std::make_shared<ph::kc::ConfigFileObject>(*f.printer, f.loaded);
        f.printer->registry().set("configfile", cf);
        return cf;
    }
};

// True when the messages that m's sink has taken are exactly `texts`, each encoded with m's dictionary and sent the way SerialReader.send sends: phase C,
// from_python, min_clock = req_clock = notify_id = 0, the default queue. Prints the first difference.
inline bool sent_equals(ph::kc::McuModel& m, const std::vector<std::string>& texts) {
    const auto& recs = m.sink().records();
    if (recs.size() != texts.size()) {
        std::printf("sent_equals: %zu messages sent, %zu expected\n", recs.size(), texts.size());
        return false;
    }
    ph::kc::CommandEncoder enc(m.dictionary());
    for (size_t i = 0; i < texts.size(); i++) {
        const auto& r = recs[i];
        std::vector<uint8_t> want;
        std::string err;
        if (!enc.create_command(texts[i], want, &err)) {
            std::printf("sent_equals: message %zu \"%s\" does not encode: %s\n", i, texts[i].c_str(), err.c_str());
            return false;
        }
        if (r.phase != 'C' || !r.msg.from_python || r.msg.min_clock != 0 || r.msg.req_clock != 0 || r.msg.notify_id != 0 || r.msg.cq != 0) {
            std::printf("sent_equals: message %zu \"%s\" has phase %c from_python %d min_clock %llu req_clock %llu notify_id %llu cq %u\n", i, texts[i].c_str(), r.phase,
                        r.msg.from_python ? 1 : 0, (unsigned long long)r.msg.min_clock, (unsigned long long)r.msg.req_clock, (unsigned long long)r.msg.notify_id, r.msg.cq);
            return false;
        }
        if (r.msg.bytes != want) {
            std::printf("sent_equals: message %zu \"%s\" is %s, expected %s\n", i, texts[i].c_str(), hex_bytes(r.msg.bytes).c_str(), hex_bytes(want).c_str());
            return false;
        }
    }
    return true;
}

}  // namespace
