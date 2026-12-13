// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the mve track (contract 3.1, 3.7 and Changes 29): the config texts of the extruder tests, the recording fakes of the other tracks' units (a
// heater whose status and extrude flag a test sets), MeFixture (a Printer that carries the SKR 2 dictionary and stands in for the read_config steps) and the
// helpers that run a command line, read E rows and spy on the step generation flushes. MeFixture and the fakes are verbatim copies of plan 2's MotionFixture and
// its doubles (motion_testenv.h belongs to kc_p3_tests and is never included here), the duplication that contract Changes 29 records. Header-only, no test
// names; every type, constant and function sits in an anonymous namespace (all plan 3 tests link into the one kc_p4_tests, contract 3.7).
#pragma once
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "../golden/skr2_dict.h"
#include "p4_testenv.h"
#include "ph/gcode_rt/command.h"
#include "../../../src/kc/motion/extruder_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include <ph/kc/config.h>
#include <ph/kc/configfile.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
#include <ph/kc/units/gcode_macro.h>
#include <ph/kc/units/heaters.h>
#include <ph/kc/units/webhooks.h>

namespace {

// ---- config texts (plan 2's kBody and kExtruder of test_motion_extruder.cpp and motion_testenv.h) ----

// [mcu], [probe], [printer] and the three cartesian steppers
inline const std::string kMeBody =
    "[mcu]\nserial: /dev/null\n"
    "[probe]\npin: ^PA2\nz_offset: 0\nx_offset: -27.8\ny_offset: -12\nspeed: 15\nlift_speed: 50\nsamples: 1\nsample_retract_dist: 2\nsamples_result: median\n"
    "samples_tolerance: 0.02\nsamples_tolerance_retries: 5\n"
    "[printer]\nkinematics: cartesian\nmax_velocity: 200\nmax_accel: 3000\nminimum_cruise_ratio: 0.5\nmax_z_velocity: 15\nmax_z_accel: 200\nsquare_corner_velocity: 5\n"
    "[stepper_x]\nstep_pin: PE2\ndir_pin: !PE3\nenable_pin: !PE4\nendstop_pin: ^PA0\nrotation_distance: 40\nmicrosteps: 64\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 180\nhoming_speed: 50\n"
    "[stepper_y]\nstep_pin: PE5\ndir_pin: !PE6\nenable_pin: !PE7\nendstop_pin: ^PA1\nrotation_distance: 40\nmicrosteps: 64\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 180\nhoming_speed: 50\n"
    "[stepper_z]\nstep_pin: PD4\ndir_pin: !PD5\nenable_pin: !PD6\nendstop_pin: probe:z_virtual_endstop\nrotation_distance: 4\nmicrosteps: 64\nposition_min: -5\n"
    "position_max: 180\nhoming_speed: 10\n";

// the extruder with its stepper: pressure_advance 0.03, smooth time 0.02, extrude-only velocity 120, accel 800, distance 200
inline const std::string kMeExt =
    "[extruder]\nsensor_type: EPCOS 100K B57560G104F\nstep_pin: PD7\ndir_pin: !PD8\nenable_pin: !PD9\nrotation_distance: 5.57\nmicrosteps: 64\nnozzle_diameter: 0.4\n"
    "filament_diameter: 1.75\nmax_extrude_only_velocity: 120\nmax_extrude_only_accel: 800\nmax_extrude_only_distance: 200\npressure_advance: 0.03\n"
    "pressure_advance_smooth_time: 0.02\n";

// kMeExt without the three extrude-only lines: the defaults 53.21621607382886, 798.2432411074329 and 50 apply
inline const std::string kMeExtDefaults =
    "[extruder]\nsensor_type: EPCOS 100K B57560G104F\nstep_pin: PD7\ndir_pin: !PD8\nenable_pin: !PD9\nrotation_distance: 5.57\nmicrosteps: 64\nnozzle_diameter: 0.4\n"
    "filament_diameter: 1.75\npressure_advance: 0.03\npressure_advance_smooth_time: 0.02\n";

// a second extruder without a stepper
inline const std::string kMeExt1 = "[extruder1]\nsensor_type: EPCOS 100K B57560G104F\nnozzle_diameter: 0.4\nfilament_diameter: 1.75\n";

// the first extruder without a stepper
inline const std::string kMeNoStepper = "[extruder]\nsensor_type: EPCOS 100K B57560G104F\nnozzle_diameter: 0.4\nfilament_diameter: 1.75\n";

// ---- the recording fakes of the other tracks' units ----

// WebHooks: every registration is recorded in call order, nothing is called
struct MeWebHooks : ph::kc::WebHooks {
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
struct MeMacro : ph::kc::PrinterGCodeMacro {
    const char* class_label() const override { return ph::kc::PrinterGCodeMacro::kLabel; }
    std::string load_template(ph::kc::Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) override {
        ph::kc::Dflt dflt;
        if (default_text) dflt = ph::kc::PyVal::str(*default_text);
        return ph::kc::as_str(config.get(option, dflt));
    }
};

// a heater whose status (temperature temp_v, target and power 0.) and extrude flag the test sets
struct MeHeater : ph::kc::Heater {
    explicit MeHeater(std::string name) : name_(std::move(name)) {}
    bool can_extrude_v = true;
    double temp_v = 0.;
    std::string get_name() const override { return name_; }
    ph::kc::StatusVal get_status(double) override {
        ph::kc::StatusVal s = ph::kc::StatusVal::dict();
        s.set("temperature", ph::kc::StatusVal::real(temp_v));
        s.set("target", ph::kc::StatusVal::real(0.));
        s.set("power", ph::kc::StatusVal::real(0.));
        return s;
    }
    bool can_extrude() const override { return can_extrude_v; }
private:
    std::string name_;
};

// PrinterHeaters: setup_heater reads sensor_type (the first read of the real class that decides what follows) and keeps the one heater
struct MeHeaters : ph::kc::PrinterHeaters {
    const char* class_label() const override { return ph::kc::PrinterHeaters::kLabel; }
    std::shared_ptr<ph::kc::Heater> setup_heater(ph::kc::Config& config, const std::string&) override {
        config.get("sensor_type");
        heater_ = std::make_shared<MeHeater>(config.get_name());
        return heater_;
    }
    std::shared_ptr<ph::kc::Heater> lookup_heater(const std::string& name) override {
        if (!heater_ || heater_->get_name() != name) throw ph::kc::ConfigError("Unknown heater '" + name + "'");
        return heater_;
    }
private:
    std::shared_ptr<MeHeater> heater_;
};

// the statistics and tuning_tower modules (misc) that ToolHead loads: an object with no behaviour
struct MeDummy : ph::kc::Module {
    const char* class_label() const override { return "MeDummy"; }
};

inline ph::kc::ModulePtr me_dummy_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<MeDummy>(); }

// the object that `error_mcu` loads (PrinterMCUError): the class label only, it registers no handler
struct MeErrorMcu : ph::kc::Module {
    const char* class_label() const override { return "PrinterMCUError"; }
};

inline ph::kc::ModulePtr me_error_mcu_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<MeErrorMcu>(); }

// ---- the fixture ----

// The members are in TestPrinter's order (the Reactor dies before its Poller and Clock, the Printer first of all), plus the configfile object and the root Config.
// The constructor stands in for the read_config steps of the start sequence (contract 4.11): (a) the configfile object, (b) the root Config, (c) the early hooks in
// order; with `sections` also (d) a load_object per section and (e) the late hooks. An exception of a hook or a factory propagates out of the constructor.
struct MeFixture {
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

    explicit MeFixture(const std::string& cfg, bool sections = false, std::function<void(ph::kc::FactoryTable&)> extra = {})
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
    MeWebHooks& webhooks() { return static_cast<MeWebHooks&>(*printer->lookup_as<ph::kc::WebHooks>("webhooks")); }
    std::vector<std::string> rows() const { return rec.events.lines(); }
    std::shared_ptr<ph::kc::ToolHeadImpl> th() { return printer->lookup_as<ph::kc::ToolHeadImpl>("toolhead"); }
    std::shared_ptr<ph::kc::PrinterExtruder> ex(const std::string& name = "extruder") { return printer->lookup_as<ph::kc::PrinterExtruder>(name); }

private:
    static std::unique_ptr<ph::kc::Printer> build_printer(MeFixture& f, const std::function<void(ph::kc::FactoryTable&)>& extra) {
        ph::kc::register_core_factories(f.table);
        ph::kc::register_mcu_factories(f.table);
        ph::kc::register_motion_factories(f.table);
        f.table.add(ph::kc::FactoryEntry{"error_mcu", ph::kc::UnitStatus::Implemented, &me_error_mcu_factory, nullptr, "MeErrorMcu"});
        f.table.add(ph::kc::FactoryEntry{"statistics", ph::kc::UnitStatus::Implemented, &me_dummy_factory, nullptr, "MeDummy"});
        f.table.add(ph::kc::FactoryEntry{"tuning_tower", ph::kc::UnitStatus::Implemented, &me_dummy_factory, nullptr, "MeDummy"});
        f.table.add_construction_hook("webhooks", 20, [](ph::kc::Printer& p) {
            p.add_object("webhooks", std::make_shared<MeWebHooks>(), ph::kc::lbl::AddEarlyPrinterObjects);
        });
        if (extra) extra(f.table);
        ph::kc::StartArgs args;
        args.dictionary_json[""] = ph::kc::testdata::kSkr2DictJson;
        args.dictionary_json["rpi"] = ph::kc::testdata::kSkr2DictJson;   // a stand-in: a config with [mcu rpi] can identify and connect (no mve test reads an rpi constant)
        auto printer = std::make_unique<ph::kc::Printer>(f.reactor, f.env, f.table, f.rec, std::move(args), f.loaded);
        printer->registry().set("heaters", std::make_shared<MeHeaters>());
        printer->registry().set("gcode_macro", std::make_shared<MeMacro>());
        return printer;
    }
    static std::shared_ptr<ph::kc::ConfigFileObject> make_configfile(MeFixture& f) {
        auto cf = std::make_shared<ph::kc::ConfigFileObject>(*f.printer, f.loaded);
        f.printer->registry().set("configfile", cf);
        return cf;
    }
};

// ---- helpers ----

// the fake heater of an extruder built by MeFixture
inline MeHeater& me_heater(ph::kc::PrinterExtruder& ex) { return static_cast<MeHeater&>(*ex.get_heater()); }

// the what() of the std::exception that f throws, "" when none
inline std::string me_what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

// the E rows after the snapshot n0 = f.rows().size()
inline std::vector<std::string> me_delta(const MeFixture& f, size_t n0) {
    std::vector<std::string> all = f.rows();
    return std::vector<std::string>(all.begin() + static_cast<std::ptrdiff_t>(std::min(n0, all.size())), all.end());
}

// registers one more step generator on the toolhead; the returned vector collects the flush_time of every call, in order
inline std::shared_ptr<std::vector<double>> me_spy(ph::kc::ToolHeadImpl& th) {
    auto calls = std::make_shared<std::vector<double>>();
    th.register_step_generator([calls](double flush_time) { calls->push_back(flush_time); });
    return calls;
}

// Runs one command line through the registry: the first word is the command, every further word is KEY=value (the key upper-cased, the value kept as it
// is, an empty value allowed), so no reparse is needed (contract Changes 102). The command's commandline is `line` and its responses are appended to *out.
// The registry is set ready once. Returns the what() of what the handler throws, "" when none.
inline std::string me_cmd(MeFixture& f, const std::string& line, std::string* out = nullptr) {
    std::vector<std::string> words;
    size_t at = 0;
    while (at < line.size()) {
        while (at < line.size() && std::isspace(static_cast<unsigned char>(line[at]))) at++;
        size_t end = at;
        while (end < line.size() && !std::isspace(static_cast<unsigned char>(line[end]))) end++;
        if (end > at) words.push_back(line.substr(at, end - at));
        at = end;
    }
    if (words.empty()) return "me_cmd: empty line";
    ph::gc::ParamMap params;
    for (size_t i = 1; i < words.size(); i++) {
        const size_t eq = words[i].find('=');
        if (eq == std::string::npos) return "me_cmd: no '=' in '" + words[i] + "'";
        std::string key = words[i].substr(0, eq);
        for (char& c : key) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        params.set(key, words[i].substr(eq + 1));
    }
    ph::gc::GCodeCommand gcmd(words[0], line, params, false, [out](const std::string& msg) { if (out) *out += msg; });
    ph::gc::CommandRegistry& reg = f.printer->gcode().registry();
    if (!reg.ready()) reg.set_ready(true);
    const ph::gc::Entry* entry = reg.find(words[0]);
    if (!entry) return "me_cmd: no command " + words[0];
    return me_what_of([&] { entry->fn(gcmd); });
}

}  // namespace
