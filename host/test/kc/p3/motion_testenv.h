// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the motion track (contract 3.5, 3.9 and Changes 16, 48; N.2): the config constants of the owner chain's motion side, MotionFixture (a Printer that
// carries dictionaries and stands in for the read_config steps), the recording fakes of the other tracks' units (D24: WebHooks, PrinterGCodeMacro, PrinterHeaters, the
// statistics and tuning_tower modules and the error_mcu row), and the helpers that read E rows, the access tracker and the messages an MCU has taken.
// Header-only, no test names. Every type sits in an anonymous namespace and every free function is inline: all tests link into the one kc_p3_tests, so two files
// with the same helper name would clash (contract 3.9). The same doubles are repeated in p3_testenv.h, mcu_testenv.h and test_io_util.h by design (Changes 48).
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>
#include "../golden/skr2_dict.h"
#include "p3_testenv.h"
#include <ph/kc/clock.h>
#include <ph/kc/cmdenc.h>
#include <ph/kc/config.h>
#include <ph/kc/configfile.h>
#include <ph/kc/errors.h>
#include <ph/kc/feed.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/poller.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/gcode_macro.h>
#include <ph/kc/units/heaters.h>
#include <ph/kc/units/webhooks.h>

namespace {

// ---- config constants (F2a 2.1 without the owner's pin aliases; the pins are those of bare1.kcfg's F5 C10 stream) ----

inline const std::string kMcu = "[mcu]\nserial: /dev/null\n";

inline const std::string kPrinter =
    "[printer]\nkinematics: cartesian\nmax_velocity: 200\nmax_accel: 3000\nminimum_cruise_ratio: 0.5\nmax_z_velocity: 15\nmax_z_accel: 200\nsquare_corner_velocity: 5\n";

inline const std::string kStepperX =
    "[stepper_x]\nstep_pin: PE2\ndir_pin: !PE3\nenable_pin: !PE4\nendstop_pin: ^PA0\nrotation_distance: 40\nmicrosteps: 64\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 180\nhoming_speed: 50\n";

inline const std::string kStepperY =
    "[stepper_y]\nstep_pin: PE5\ndir_pin: !PE6\nenable_pin: !PE7\nendstop_pin: ^PA1\nrotation_distance: 40\nmicrosteps: 64\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 180\nhoming_speed: 50\n";

inline const std::string kStepperZ =
    "[stepper_z]\nstep_pin: PD4\ndir_pin: !PD5\nenable_pin: !PD6\nendstop_pin: probe:z_virtual_endstop\nrotation_distance: 4\nmicrosteps: 64\nposition_min: -5\n"
    "position_max: 180\nhoming_speed: 10\n";

inline const std::string kProbe =
    "[probe]\npin: ^PA2\nz_offset: 0\nx_offset: -27.8\ny_offset: -12\nspeed: 15\nlift_speed: 50\nsamples: 1\nsample_retract_dist: 2\nsamples_result: median\n"
    "samples_tolerance: 0.02\nsamples_tolerance_retries: 5\n";

inline const std::string kExtruder =
    "[extruder]\nsensor_type: EPCOS 100K B57560G104F\nstep_pin: PD7\ndir_pin: !PD8\nenable_pin: !PD9\nrotation_distance: 5.57\nmicrosteps: 64\nnozzle_diameter: 0.4\n"
    "filament_diameter: 1.75\nmax_extrude_only_velocity: 120\nmax_extrude_only_accel: 800\nmax_extrude_only_distance: 200\npressure_advance: 0.03\n"
    "pressure_advance_smooth_time: 0.02\n";

// ---- helpers ----

// the what() of the std::exception that f throws, "" when none
inline std::string what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

// a JSON member as text: a string as it is, any other present non-null value as its JSON text, "" when absent or null
inline std::string member_text(const nlohmann::json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) return std::string();
    return it->is_string() ? it->get<std::string>() : it->dump();
}

// Each E row reduced to "<ev>|<a>|<b>": a is the first present of name, event, cmd, op, msg, k; b is the value of owner or by, empty when absent or null.
inline std::vector<std::string> evs(const std::vector<std::string>& rows) {
    std::vector<std::string> out;
    for (const std::string& row : rows) {
        nlohmann::json j = nlohmann::json::parse(row);
        std::string a, b;
        for (const char* key : {"name", "event", "cmd", "op", "msg", "k"}) {
            a = member_text(j, key);
            if (!a.empty()) break;
        }
        for (const char* key : {"owner", "by"}) {
            b = member_text(j, key);
            if (!b.empty()) break;
        }
        out.push_back(member_text(j, "ev") + "|" + a + "|" + b);
    }
    return out;
}

// ---- the recording fakes of the other tracks' units ----

// WebHooks: every registration is recorded in call order, nothing is called
struct FakeWebHooks : ph::kc::WebHooks {
    struct Mux { std::string path, key, value; };    // a nullopt value is recorded as "None" (the text the real class prints)
    std::vector<std::string> endpoints;              // the paths of register_endpoint
    std::vector<Mux> muxes;                          // register_mux_endpoint
    const char* class_label() const override { return ph::kc::WebHooks::kLabel; }
    void register_endpoint(const std::string& path, EndpointFn) override { endpoints.push_back(path); }
    void register_mux_endpoint(const std::string& path, const std::string& key, std::optional<std::string> value, EndpointFn) override {
        muxes.push_back(Mux{path, key, value ? *value : std::string("None")});
    }
};

// PrinterGCodeMacro: load_template reads the option (so the tracker sees it) and returns the text, no template is compiled
struct FakeMacro : ph::kc::PrinterGCodeMacro {
    const char* class_label() const override { return ph::kc::PrinterGCodeMacro::kLabel; }
    std::string load_template(ph::kc::Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) override {
        ph::kc::Dflt dflt;
        if (default_text) dflt = ph::kc::PyVal::str(*default_text);
        return ph::kc::as_str(config.get(option, dflt));
    }
};

struct FakeHeater : ph::kc::Heater {
    explicit FakeHeater(std::string name) : name_(std::move(name)) {}
    std::string get_name() const override { return name_; }
private:
    std::string name_;
};

// PrinterHeaters: setup_heater reads sensor_type (the first read of the real class that decides what follows) and keeps the one heater
struct FakeHeaters : ph::kc::PrinterHeaters {
    const char* class_label() const override { return ph::kc::PrinterHeaters::kLabel; }
    std::shared_ptr<ph::kc::Heater> setup_heater(ph::kc::Config& config, const std::string&) override {
        config.get("sensor_type");
        heater_ = std::make_shared<FakeHeater>(config.get_name());
        return heater_;
    }
    std::shared_ptr<ph::kc::Heater> lookup_heater(const std::string& name) override {
        if (!heater_ || heater_->get_name() != name) throw ph::kc::ConfigError("Unknown heater '" + name + "'");
        return heater_;
    }
private:
    std::shared_ptr<FakeHeater> heater_;
};

// the statistics and tuning_tower modules (misc) that ToolHead loads: an object with no behaviour
struct FakeDummyModule : ph::kc::Module {
    const char* class_label() const override { return "FakeDummyModule"; }
};

inline ph::kc::ModulePtr fake_dummy_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<FakeDummyModule>(); }

// the object that `error_mcu` loads (PrinterMCUError): the class label only, it registers no handler
struct FakeErrorMcu : ph::kc::Module {
    const char* class_label() const override { return "PrinterMCUError"; }
};

inline ph::kc::ModulePtr fake_error_mcu_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<FakeErrorMcu>(); }

// ---- the fixture ----

// The members are in TestPrinter's order (the Reactor dies before its Poller and Clock, the Printer first of all), plus the configfile object and the root Config.
// The constructor stands in for the read_config steps of the start sequence (contract 4.11): (a) the configfile object, (b) the root Config, (c) the early hooks in
// order; with `sections` also (d) a load_object per section and (e) the late hooks. An exception of a hook or a factory propagates out of the constructor.
struct MotionFixture {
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

    explicit MotionFixture(const std::string& cfg, bool sections = false, std::function<void(ph::kc::FactoryTable&)> extra = {})
        : loaded(load_text(env, cfg)),
          printer(build_printer(*this, extra)),
          cf(make_configfile(*this)),
          root(cf->read_main_config()) {
        for (const auto& hook : table.early_hooks()) hook.fn(*printer, root);
        if (!sections) return;
        // the section list is taken before the loop (Printer::read_config): a factory may load further objects
        for (ph::kc::Config& s : root.get_prefix_sections(""))
            printer->load_object(root, s.get_name(), ph::kc::Printer::OnMissing::ReturnNull, ph::kc::lbl::PrinterReadConfig);
        for (const auto& hook : table.late_hooks()) hook.fn(*printer, root);
    }

    ph::kc::McuModel& mcu() { return *printer->lookup_as<ph::kc::McuModel>("mcu"); }
    void identify() { printer->send_event("klippy:mcu_identify"); }
    void connect() { printer->events().run_loop("klippy:connect", [] { return true; }); }
    FakeWebHooks& webhooks() { return static_cast<FakeWebHooks&>(*printer->lookup_as<ph::kc::WebHooks>("webhooks")); }
    std::vector<std::string> rows() const { return rec.events.lines(); }

private:
    static std::unique_ptr<ph::kc::Printer> build_printer(MotionFixture& f, const std::function<void(ph::kc::FactoryTable&)>& extra) {
        ph::kc::register_core_factories(f.table);
        ph::kc::register_mcu_factories(f.table);
        ph::kc::register_motion_factories(f.table);
        f.table.add(ph::kc::FactoryEntry{"error_mcu", ph::kc::UnitStatus::Implemented, &fake_error_mcu_factory, nullptr, "FakeErrorMcu"});
        f.table.add(ph::kc::FactoryEntry{"statistics", ph::kc::UnitStatus::Implemented, &fake_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add(ph::kc::FactoryEntry{"tuning_tower", ph::kc::UnitStatus::Implemented, &fake_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add_construction_hook("webhooks", 20, [](ph::kc::Printer& p) {
            p.add_object("webhooks", std::make_shared<FakeWebHooks>(), ph::kc::lbl::AddEarlyPrinterObjects);
        });
        if (extra) extra(f.table);
        ph::kc::StartArgs args;
        args.dictionary_json[""] = ph::kc::testdata::kSkr2DictJson;
        args.dictionary_json["rpi"] = ph::kc::testdata::kSkr2DictJson;   // a stand-in: a config with [mcu rpi] can identify and connect (no motion test reads an rpi constant)
        auto printer = std::make_unique<ph::kc::Printer>(f.reactor, f.env, f.table, f.rec, std::move(args), f.loaded);
        printer->registry().set("heaters", std::make_shared<FakeHeaters>());
        printer->registry().set("gcode_macro", std::make_shared<FakeMacro>());
        return printer;
    }
    static std::shared_ptr<ph::kc::ConfigFileObject> make_configfile(MotionFixture& f) {
        auto cf = std::make_shared<ph::kc::ConfigFileObject>(*f.printer, f.loaded);
        f.printer->registry().set("configfile", cf);
        return cf;
    }
};

// the E rows after the snapshot n0 = f.rows().size()
inline std::vector<std::string> delta(const MotionFixture& f, size_t n0) {
    std::vector<std::string> all = f.rows();
    return std::vector<std::string>(all.begin() + static_cast<std::ptrdiff_t>(std::min(n0, all.size())), all.end());
}

// true when some E row contains `substr`
inline bool has_row(const MotionFixture& f, const std::string& substr) {
    for (const std::string& row : f.rows())
        if (row.find(substr) != std::string::npos) return true;
    return false;
}

// the tracker items of one section as "<option>=<repr>", in access order
inline std::vector<std::string> acc(MotionFixture& f, const std::string& section) {
    std::vector<std::string> out;
    for (const auto& item : f.cf->tracker().items())
        if (item.first.first == section) out.push_back(item.first.second + "=" + item.second.repr());
    return out;
}

// every tracker item as "<section>.<option>=<repr>", in access order
inline std::vector<std::string> acc_flat(MotionFixture& f) {
    std::vector<std::string> out;
    for (const auto& item : f.cf->tracker().items()) out.push_back(item.first.first + "." + item.first.second + "=" + item.second.repr());
    return out;
}

// the index of the first record of m's sink whose phase is C and whose bytes are `text` encoded with m's dictionary; -1 when there is none
inline int sent_index(ph::kc::McuModel& m, const std::string& text) {
    std::vector<uint8_t> want;
    std::string err;
    ph::kc::CommandEncoder enc(m.dictionary());
    if (!enc.create_command(text, want, &err)) return -1;
    const auto& recs = m.sink().records();
    for (size_t i = 0; i < recs.size(); i++)
        if (recs[i].phase == 'C' && recs[i].msg.bytes == want) return static_cast<int>(i);
    return -1;
}

}  // namespace
