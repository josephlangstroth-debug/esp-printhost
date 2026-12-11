// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the mvk track (contract 3.5, Changes 29, 32, 111): the kMk* config constants, MkFixture (a copy of plan 2's MotionFixture over p4_testenv.h's
// TestHostEnv: a Printer that carries the SKR 2 dictionary and stands in for the read_config steps), the recording fakes of the other tracks' units and the
// helpers that read E rows, and mk_stepper (MK.2, MK.6). Plan 2's motion_testenv.h belongs to kc_p3_tests and is never included (contract 3.1). Header-only,
// no test names. Every type sits in an anonymous namespace and every free function is inline: all plan 3 tests link into the one kc_p4_tests (contract 3.7).
#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "../golden/skr2_dict.h"
#include "p4_testenv.h"
#include "../../../src/kc/motion/stepper_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include <ph/kc/chips.h>
#include <ph/kc/clock.h>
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

// ---- config constants (plan 2's kMcu, kPrinter, kStepperX, kStepperY; the z rail has a real endstop and no probe) ----
// Three rails with range 0 to 180 on every axis: axes_min {0, 0, 0, 0}, axes_max {180, 180, 180, 0}.

inline const std::string kMkMcu = "[mcu]\nserial: /dev/null\n";

inline const std::string kMkPrinter =
    "[printer]\nkinematics: cartesian\nmax_velocity: 200\nmax_accel: 3000\nminimum_cruise_ratio: 0.5\nmax_z_velocity: 15\nmax_z_accel: 200\nsquare_corner_velocity: 5\n";

inline const std::string kMkStepperX =
    "[stepper_x]\nstep_pin: PE2\ndir_pin: !PE3\nenable_pin: !PE4\nendstop_pin: ^PA0\nrotation_distance: 40\nmicrosteps: 64\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 180\nhoming_speed: 50\n";

inline const std::string kMkStepperY =
    "[stepper_y]\nstep_pin: PE5\ndir_pin: !PE6\nenable_pin: !PE7\nendstop_pin: ^PA1\nrotation_distance: 40\nmicrosteps: 64\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 180\nhoming_speed: 50\n";

inline const std::string kMkStepperZ =
    "[stepper_z]\nstep_pin: PD4\ndir_pin: !PD5\nenable_pin: !PD6\nendstop_pin: ^PA2\nrotation_distance: 4\nmicrosteps: 64\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 180\nhoming_speed: 10\n";

// a second stepper of the x rail (lookup_multi_rail reads stepper_x1)
inline const std::string kMkX1 = "[stepper_x1]\nstep_pin: PE8\ndir_pin: PE9\nrotation_distance: 40\nmicrosteps: 64\n";

inline const std::string kMkSections = "[idle_timeout]\n" + kMkPrinter + kMkStepperX + kMkStepperY + kMkStepperZ;

// ---- the recording fakes of the other tracks' units ----

// WebHooks: every registration is recorded in call order, nothing is called
struct MkWebHooks : ph::kc::WebHooks {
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
struct MkMacro : ph::kc::PrinterGCodeMacro {
    const char* class_label() const override { return ph::kc::PrinterGCodeMacro::kLabel; }
    std::string load_template(ph::kc::Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) override {
        ph::kc::Dflt dflt;
        if (default_text) dflt = ph::kc::PyVal::str(*default_text);
        return ph::kc::as_str(config.get(option, dflt));
    }
};

struct MkHeater : ph::kc::Heater {
    explicit MkHeater(std::string name) : name_(std::move(name)) {}
    std::string get_name() const override { return name_; }
private:
    std::string name_;
};

// PrinterHeaters: setup_heater reads sensor_type (the first read of the real class that decides what follows) and keeps the one heater
struct MkHeaters : ph::kc::PrinterHeaters {
    const char* class_label() const override { return ph::kc::PrinterHeaters::kLabel; }
    std::shared_ptr<ph::kc::Heater> setup_heater(ph::kc::Config& config, const std::string&) override {
        config.get("sensor_type");
        heater_ = std::make_shared<MkHeater>(config.get_name());
        return heater_;
    }
    std::shared_ptr<ph::kc::Heater> lookup_heater(const std::string& name) override {
        if (!heater_ || heater_->get_name() != name) throw ph::kc::ConfigError("Unknown heater '" + name + "'");
        return heater_;
    }
private:
    std::shared_ptr<MkHeater> heater_;
};

// the statistics and tuning_tower modules that ToolHead loads: an object with no behaviour
struct MkDummy : ph::kc::Module {
    const char* class_label() const override { return "FakeDummyModule"; }
};

inline ph::kc::ModulePtr mk_dummy_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<MkDummy>(); }

// the object that `error_mcu` loads (PrinterMCUError): the class label only, it registers no handler
struct MkErrorMcu : ph::kc::Module {
    const char* class_label() const override { return "PrinterMCUError"; }
};

inline ph::kc::ModulePtr mk_error_mcu_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<MkErrorMcu>(); }

// ---- the fixture ----

// The members are in TestPrinter's order (the Reactor dies before its Poller and Clock, the Printer first of all), plus the configfile object and the root Config.
// The constructor stands in for the read_config steps of the start sequence (contract 4.11): (a) the configfile object, (b) the root Config, (c) the early hooks in
// order; with `sections` also (d) a load_object per section and (e) the late hooks. An exception of a hook or a factory propagates out of the constructor.
struct MkFixture {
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

    explicit MkFixture(const std::string& cfg, bool sections = false, std::function<void(ph::kc::FactoryTable&)> extra = {})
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
    std::shared_ptr<ph::kc::ToolHeadImpl> toolhead() { return printer->lookup_as<ph::kc::ToolHeadImpl>("toolhead"); }
    std::vector<std::string> rows() const { return rec.events.lines(); }

private:
    static std::unique_ptr<ph::kc::Printer> build_printer(MkFixture& f, const std::function<void(ph::kc::FactoryTable&)>& extra) {
        ph::kc::register_core_factories(f.table);
        ph::kc::register_mcu_factories(f.table);
        ph::kc::register_motion_factories(f.table);
        f.table.add(ph::kc::FactoryEntry{"error_mcu", ph::kc::UnitStatus::Implemented, &mk_error_mcu_factory, nullptr, "FakeErrorMcu"});
        f.table.add(ph::kc::FactoryEntry{"statistics", ph::kc::UnitStatus::Implemented, &mk_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add(ph::kc::FactoryEntry{"tuning_tower", ph::kc::UnitStatus::Implemented, &mk_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add_construction_hook("webhooks", 20, [](ph::kc::Printer& p) {
            p.add_object("webhooks", std::make_shared<MkWebHooks>(), ph::kc::lbl::AddEarlyPrinterObjects);
        });
        if (extra) extra(f.table);
        ph::kc::StartArgs args;
        args.dictionary_json[""] = ph::kc::testdata::kSkr2DictJson;
        args.dictionary_json["rpi"] = ph::kc::testdata::kSkr2DictJson;   // a stand-in: a config with [mcu rpi] can identify and connect
        auto printer = std::make_unique<ph::kc::Printer>(f.reactor, f.env, f.table, f.rec, std::move(args), f.loaded);
        printer->registry().set("heaters", std::make_shared<MkHeaters>());
        printer->registry().set("gcode_macro", std::make_shared<MkMacro>());
        return printer;
    }
    static std::shared_ptr<ph::kc::ConfigFileObject> make_configfile(MkFixture& f) {
        auto cf = std::make_shared<ph::kc::ConfigFileObject>(*f.printer, f.loaded);
        f.printer->registry().set("configfile", cf);
        return cf;
    }
};

// ---- helpers ----

// the what() of the std::exception that f throws, "" when none
inline std::string mk_what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

// the E rows after the snapshot n0 = f.rows().size()
inline std::vector<std::string> mk_delta(const MkFixture& f, size_t n0) {
    std::vector<std::string> all = f.rows();
    return std::vector<std::string>(all.begin() + static_cast<std::ptrdiff_t>(std::min(n0, all.size())), all.end());
}

// a stepper "stepper_<axis>" on the fixture's mcu (K/stepper.py:21-54): rotation distance 32.0 over 4096.0 steps per rotation, so the step distance is
// 2^-7 exactly, then the cartesian kinematics of `axis` (setup_itersolve)
inline std::unique_ptr<ph::kc::McuStepperImpl> mk_stepper(MkFixture& f, const std::string& step_pin = "PE2", const std::string& dir_pin = "!PE3", char axis = 'x') {
    ph::kc::KcPinParams& sp = f.printer->pins().lookup_pin(step_pin, true);
    ph::kc::KcPinParams& dp = f.printer->pins().lookup_pin(dir_pin, true);
    auto s = std::make_unique<ph::kc::McuStepperImpl>(*f.printer, std::string("stepper_") + axis, sp, dp, 32.0, 4096.0, std::nullopt);
    s->setup_itersolve_cartesian(axis);
    return s;
}

}  // namespace
