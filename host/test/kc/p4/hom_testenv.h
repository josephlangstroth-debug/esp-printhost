// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the hom track (contract 3.5, Changes 29, 48, 111): the bare configs of 6.1 as inline text, HmFixture (a verbatim copy of plan 2's MotionFixture
// and its recording doubles, the contract-mandated duplication of Changes 111; plan 2's motion_testenv.h belongs to kc_p3_tests and is never included), HmRig
// (the fixture with every section loaded and the ready table active; since H.12 with the HmMacro and HmTemplate doubles of the probe templates), the HmToolHead, HmStepperEnable (H.11), HmGCodeMove (H.8) and HmEndstop doubles and the helpers that build,
// dispatch and read G-code commands, E rows and K rows, HmProbeRig (H.6: the probe session over the toolhead double), HmPointsRig (H.10: a ProbePointsHelper
// over HmProbeRig), hm_hex (H.2, moved here by H.10: lists of reals compared bit for bit), the program helpers that read the channels of a P4Run (H.13:
// hm_count, hm_any_row, hm_s_for_cmd, hm_s_for_all, hm_k_has, hm_ok) and HmHomeRig (H.13: the real toolhead with a scripted endstop). Header-only, no test names. Every
// helper sits in an anonymous namespace and every free function and constant is inline: all fourteen test_hom_*.cpp files include it and link into the one
// kc_p4_tests (contract 3.7).
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>
#include "../golden/skr2_dict.h"
#include "../kctest.h"
#include "p4_testenv.h"
#include "../../../src/kc/motion/probe_impl.h"
#include "../../../src/kc/motion/probe_points_impl.h"
#include "../../../src/kc/motion/homing_impl.h"
#include "../../../src/kc/motion/kinematics_impl.h"
#include "../../../src/kc/motion/rail_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/registry.h"
#include <ph/kc/clock.h>
#include <ph/kc/config.h>
#include <ph/kc/configfile.h>
#include <ph/kc/endstop.h>
#include <ph/kc/errors.h>
#include <ph/kc/feed.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/poller.h>
#include <ph/kc/printer.h>
#include <ph/kc/probe_model.h>
#include <ph/kc/reactor.h>
#include <ph/kc/status.h>
#include <ph/kc/units/gcode_macro.h>
#include <ph/kc/units/gcode_move.h>
#include <ph/kc/units/heaters.h>
#include <ph/kc/units/stepper_enable.h>
#include <ph/kc/units/toolhead.h>
#include <ph/kc/units/webhooks.h>

namespace {

// ---- configs (contract 6.1) ----

// the whole config of a rig that needs only an MCU
inline constexpr const char* kHmMcu = "[mcu]\nserial: /dev/null\n";

// host/test/kc/configs/bare1.kcfg without its comment lines; it holds its own [mcu] section, so it is a complete config and nothing prefixes it with kHmMcu
inline constexpr const char* kHmBare = R"([printer]
kinematics: cartesian
max_velocity: 300
max_accel: 3000
max_z_velocity: 25
max_z_accel: 200

[force_move]
enable_force_move: True

[mcu]
serial: /dev/serial/by-id/kc-bare1-unused

[stepper_x]
step_pin: PE2
dir_pin: PE3
enable_pin: !PE4
microsteps: 16
rotation_distance: 40
endstop_pin: ^PA0
position_endstop: 0
position_min: 0
position_max: 200
homing_speed: 50

[stepper_y]
step_pin: PE5
dir_pin: PE6
enable_pin: !PE7
microsteps: 16
rotation_distance: 40
endstop_pin: ^PA1
position_endstop: 0
position_min: 0
position_max: 200
homing_speed: 50

[stepper_z]
step_pin: PD4
dir_pin: PD5
enable_pin: !PD6
microsteps: 16
rotation_distance: 8
endstop_pin: ^PA2
position_endstop: 0
position_min: 0
position_max: 200
homing_speed: 10

[extruder]
step_pin: PD7
dir_pin: PD8
enable_pin: !PD9
microsteps: 16
rotation_distance: 22.6
nozzle_diameter: 0.4
filament_diameter: 1.75
heater_pin: PB0
sensor_type: EPCOS 100K B57560G104F
sensor_pin: PC0
control: watermark
min_temp: 0
max_temp: 260
min_extrude_temp: 0
pressure_advance: 0.05

[firmware_retraction]
retract_length: 0.8
retract_speed: 35
unretract_extra_length: 0.1
unretract_speed: 25
)";

// the [probe] section of bare_probe.kcfg (contract 6.1)
inline constexpr const char* kHmProbe = "[probe]\npin: ^PA3\nx_offset: -20\ny_offset: -10\nz_offset: 1.5\nspeed: 5\nlift_speed: 20\nsamples: 1\n";

// plan 2's kStepperZ: the probe is the Z endstop, no position_endstop, position_min -5
inline constexpr const char* kHmStepperZProbe =
    "[stepper_z]\nstep_pin: PD4\ndir_pin: !PD5\nenable_pin: !PD6\nendstop_pin: probe:z_virtual_endstop\nrotation_distance: 4\nmicrosteps: 64\nposition_min: -5\n"
    "position_max: 180\nhoming_speed: 10\n";

// `text` with its one occurrence of `from` replaced by `to` (std::logic_error when `from` occurs zero times or more than once)
inline std::string hm_replace_once(const std::string& text, const std::string& from, const std::string& to) {
    const size_t at = text.find(from);
    if (at == std::string::npos || text.find(from, at + 1) != std::string::npos) throw std::logic_error("hm_replace_once: not exactly one '" + from + "'");
    return text.substr(0, at) + to + text.substr(at + from.size());
}

// bare_probe.kcfg: kHmBare with exactly the differences of 6.1 (stepper_z's endstop is the probe, no position_endstop, position_min -5; a [probe] section at the
// end), `probe_extra` appended to the [probe] section
inline std::string hm_probe_cfg(const std::string& probe_extra = "") {
    const std::string cfg = hm_replace_once(kHmBare, "endstop_pin: ^PA2\nposition_endstop: 0\nposition_min: 0\n", "endstop_pin: probe:z_virtual_endstop\nposition_min: -5\n");
    return cfg + "\n" + kHmProbe + probe_extra;
}

// bare_hmax.kcfg: kHmBare with exactly the differences of 6.1 (stepper_x: position_endstop 200, homing_retract_dist 8, second_homing_speed 20; stepper_y:
// homing_retract_dist 0)
inline std::string hm_hmax_cfg() {
    const std::string tail = "position_min: 0\nposition_max: 200\nhoming_speed: 50\n";
    std::string cfg = hm_replace_once(kHmBare, "endstop_pin: ^PA0\nposition_endstop: 0\n" + tail,
                                      "endstop_pin: ^PA0\nposition_endstop: 200\n" + tail + "homing_retract_dist: 8\nsecond_homing_speed: 20\n");
    return hm_replace_once(cfg, "endstop_pin: ^PA1\nposition_endstop: 0\n" + tail, "endstop_pin: ^PA1\nposition_endstop: 0\n" + tail + "homing_retract_dist: 0\n");
}

// ---- the recording doubles of the other tracks' units (copied from plan 2's motion_testenv.h, Changes 111) ----

// WebHooks: every registration is recorded in call order, nothing is called
struct HmFakeWebHooks : ph::kc::WebHooks {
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
struct HmFakeMacro : ph::kc::PrinterGCodeMacro {
    const char* class_label() const override { return ph::kc::PrinterGCodeMacro::kLabel; }
    std::string load_template(ph::kc::Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) override {
        ph::kc::Dflt dflt;
        if (default_text) dflt = ph::kc::PyVal::str(*default_text);
        return ph::kc::as_str(config.get(option, dflt));
    }
};

// ---- the template doubles (H.12) ----

// A GCodeTemplate whose run counts itself: run_gcode_from_command adds one to runs, then calls on_run when it is set (so a test moves the toolhead or throws
// inside the template); text() is "".
struct HmTemplate : ph::kc::GCodeTemplate {
    int runs = 0;
    std::function<void()> on_run;

    const std::string& text() const override { return text_; }
    void run_gcode_from_command() override {
        runs++;
        if (on_run) on_run();
    }

private:
    std::string text_;
};

// HmFakeMacro's copy (plan 2's FakeMacro) whose load_template_handle makes the reads of load_template and returns a new HmTemplate, kept in templates under the
// option name (a later handle of the same option replaces it). HmRig installs it as "gcode_macro".
struct HmMacro : ph::kc::PrinterGCodeMacro {
    std::map<std::string, std::shared_ptr<HmTemplate>> templates;

    const char* class_label() const override { return ph::kc::PrinterGCodeMacro::kLabel; }
    std::string load_template(ph::kc::Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) override {
        ph::kc::Dflt dflt;
        if (default_text) dflt = ph::kc::PyVal::str(*default_text);
        return ph::kc::as_str(config.get(option, dflt));
    }
    std::shared_ptr<ph::kc::GCodeTemplate> load_template_handle(ph::kc::Config& config, const std::string& option,
                                                                const std::optional<std::string>& default_text = std::nullopt) override {
        load_template(config, option, default_text);
        auto t = std::make_shared<HmTemplate>();
        templates[option] = t;
        return t;
    }
};

struct HmFakeHeater : ph::kc::Heater {
    explicit HmFakeHeater(std::string name) : name_(std::move(name)) {}
    std::string get_name() const override { return name_; }
private:
    std::string name_;
};

// PrinterHeaters: setup_heater reads sensor_type (the first read of the real class that decides what follows) and keeps the one heater
struct HmFakeHeaters : ph::kc::PrinterHeaters {
    const char* class_label() const override { return ph::kc::PrinterHeaters::kLabel; }
    std::shared_ptr<ph::kc::Heater> setup_heater(ph::kc::Config& config, const std::string&) override {
        config.get("sensor_type");
        heater_ = std::make_shared<HmFakeHeater>(config.get_name());
        return heater_;
    }
    std::shared_ptr<ph::kc::Heater> lookup_heater(const std::string& name) override {
        if (!heater_ || heater_->get_name() != name) throw ph::kc::ConfigError("Unknown heater '" + name + "'");
        return heater_;
    }
private:
    std::shared_ptr<HmFakeHeater> heater_;
};

// the statistics and tuning_tower modules (misc) that ToolHead loads: an object with no behaviour
struct HmFakeDummyModule : ph::kc::Module {
    const char* class_label() const override { return "FakeDummyModule"; }
};

inline ph::kc::ModulePtr hm_fake_dummy_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<HmFakeDummyModule>(); }

// the object that `error_mcu` loads (PrinterMCUError): the class label only, it registers no handler
struct HmFakeErrorMcu : ph::kc::Module {
    const char* class_label() const override { return "PrinterMCUError"; }
};

inline ph::kc::ModulePtr hm_fake_error_mcu_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<HmFakeErrorMcu>(); }

// ---- the fixture (plan 2's MotionFixture; the one addition: the StartArgs fields probe_model and debuginput) ----

// The members are in TestPrinter's order (the Reactor dies before its Poller and Clock, the Printer first of all), plus the configfile object and the root Config.
// The constructor stands in for the read_config steps of the start sequence (contract 4.11): (a) the configfile object, (b) the root Config, (c) the early hooks in
// order; with `sections` also (d) a load_object per section and (e) the late hooks. An exception of a hook or a factory propagates out of the constructor.
struct HmFixture {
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

    explicit HmFixture(const std::string& cfg, bool sections = false, std::function<void(ph::kc::FactoryTable&)> extra = {},
                       const ph::kc::ProbeModel* probe_model = nullptr, bool debuginput = true)
        : loaded(load_text(env, cfg)),
          printer(build_printer(*this, extra, probe_model, debuginput)),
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
    HmFakeWebHooks& webhooks() { return static_cast<HmFakeWebHooks&>(*printer->lookup_as<ph::kc::WebHooks>("webhooks")); }
    std::vector<std::string> rows() const { return rec.events.lines(); }

private:
    static std::unique_ptr<ph::kc::Printer> build_printer(HmFixture& f, const std::function<void(ph::kc::FactoryTable&)>& extra,
                                                          const ph::kc::ProbeModel* probe_model, bool debuginput) {
        ph::kc::register_core_factories(f.table);
        ph::kc::register_mcu_factories(f.table);
        ph::kc::register_motion_factories(f.table);
        f.table.add(ph::kc::FactoryEntry{"error_mcu", ph::kc::UnitStatus::Implemented, &hm_fake_error_mcu_factory, nullptr, "FakeErrorMcu"});
        f.table.add(ph::kc::FactoryEntry{"statistics", ph::kc::UnitStatus::Implemented, &hm_fake_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add(ph::kc::FactoryEntry{"tuning_tower", ph::kc::UnitStatus::Implemented, &hm_fake_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add_construction_hook("webhooks", 20, [](ph::kc::Printer& p) {
            p.add_object("webhooks", std::make_shared<HmFakeWebHooks>(), ph::kc::lbl::AddEarlyPrinterObjects);
        });
        if (extra) extra(f.table);
        ph::kc::StartArgs args;
        args.dictionary_json[""] = ph::kc::testdata::kSkr2DictJson;
        args.dictionary_json["rpi"] = ph::kc::testdata::kSkr2DictJson;   // a stand-in: a config with [mcu rpi] can identify and connect (no motion test reads an rpi constant)
        args.probe_model = probe_model;
        args.debuginput = debuginput;
        auto printer = std::make_unique<ph::kc::Printer>(f.reactor, f.env, f.table, f.rec, std::move(args), f.loaded);
        printer->registry().set("heaters", std::make_shared<HmFakeHeaters>());
        printer->registry().set("gcode_macro", std::make_shared<HmFakeMacro>());
        return printer;
    }
    static std::shared_ptr<ph::kc::ConfigFileObject> make_configfile(HmFixture& f) {
        auto cf = std::make_shared<ph::kc::ConfigFileObject>(*f.printer, f.loaded);
        f.printer->registry().set("configfile", cf);
        return cf;
    }
};

// ---- the toolhead double ----

// A ToolHead for rigs without [printer]: get_position returns pos, get_status a Dict {"homed_axes": homed}, manual_move records (coordinates, speed) and applies
// the non-null coordinates to pos, get_last_move_time counts its calls and returns last_move_time; the other members do nothing.
struct HmToolHead : ph::kc::ToolHead {
    std::vector<double> pos{0, 0, 0, 0};
    std::string homed;
    double last_move_time = 0.0;
    int lmt_calls = 0;
    std::vector<std::pair<std::vector<std::optional<double>>, double>> manual_moves;

    const char* class_label() const override { return ph::kc::ToolHead::kLabel; }
    bool has_get_status() const override { return true; }
    ph::kc::StatusVal get_status(double) override {
        ph::kc::StatusVal s = ph::kc::StatusVal::dict();
        s.set("homed_axes", ph::kc::StatusVal::str(homed));
        return s;
    }
    void flush_step_generation() override {}
    void note_step_generation_scan_time(double, double) override {}
    double get_last_move_time() override {
        lmt_calls++;
        return last_move_time;
    }
    void register_lookahead_callback(std::function<void(double)>) override {}
    void register_step_generator(std::function<void(double)>) override {}
    std::vector<double> get_position() override { return pos; }
    void manual_move(const std::vector<std::optional<double>>& coord, double speed) override {
        manual_moves.emplace_back(coord, speed);
        for (size_t i = 0; i < coord.size() && i < pos.size(); i++)
            if (coord[i]) pos[i] = *coord[i];
    }
};

// ---- the stepper_enable double (H.11) ----

// A PrinterStepperEnable for the guard of G28 (homing.py:286): motor_off counts its calls in motor_offs; it tracks no stepper (get_steppers is empty and
// lookup_enable raises the ConfigError of stepper_enable.py:131).
struct HmStepperEnable : ph::kc::PrinterStepperEnable {
    int motor_offs = 0;

    const char* class_label() const override { return ph::kc::PrinterStepperEnable::kLabel; }
    ph::kc::EnableTracking& lookup_enable(const std::string& name) override { throw ph::kc::ConfigError("Unknown stepper '" + name + "'"); }
    std::vector<std::string> get_steppers() const override { return {}; }
    void motor_off() override { motor_offs++; }
};

// ---- the gcode_move double (H.8) ----

// A GCodeMove whose get_status is a Dict {"homing_origin": Coord(0, 0, origin_z, 0)}, the one key Z_OFFSET_APPLY_PROBE reads (probe.py:161); a test registers
// it as "gcode_move" and sets origin_z. set_move_transform returns a null previous transform and records nothing; reset_last_position does nothing.
struct HmGCodeMove : ph::kc::GCodeMove {
    double origin_z = 0.0;

    const char* class_label() const override { return ph::kc::GCodeMove::kLabel; }
    bool has_get_status() const override { return true; }
    ph::kc::StatusVal get_status(double) override {
        ph::kc::StatusVal s = ph::kc::StatusVal::dict();
        s.set("homing_origin", ph::kc::StatusVal::coord(0, 0, origin_z, 0));
        return s;
    }
    ph::kc::MoveTransform* set_move_transform(ph::kc::MoveTransform*, bool) override { return nullptr; }
    void reset_last_position() override {}
};

// ---- the endstop double ----

// An EndstopObject (contract 4.12) whose answers a test scripts: get_mcu is the given mcu; query_endstop(t) records t in query_times and returns query_value;
// home_start records its print time in last_start_time and returns make_completion() (KcError when that is empty; HmHomeRig fills it from the reactor);
// home_wait(t) returns on_home_wait(t) when it is set and otherwise t (the file-mode body), so a test scripts a trigger time, a zero or a thrown command error;
// get_steppers returns steppers (empty by default: a test that runs a homing move fills it from a real rail); add_stepper records nothing.
struct HmEndstop : ph::kc::EndstopObject {
    int query_value;
    std::vector<double> query_times;
    double last_start_time = 0.0;
    std::function<std::shared_ptr<ph::kc::Completion>()> make_completion;
    std::function<double(double)> on_home_wait;
    std::vector<ph::kc::McuStepper*> steppers;

    explicit HmEndstop(ph::kc::McuModel& mcu, int query_value = 0) : query_value(query_value), mcu_(mcu) {}

    ph::kc::McuModel& get_mcu() override { return mcu_; }
    void add_stepper(ph::kc::McuStepper&) override {}
    std::vector<ph::kc::McuStepper*> get_steppers() const override { return steppers; }
    std::shared_ptr<ph::kc::Completion> home_start(double print_time, double, int, double, bool) override {
        last_start_time = print_time;
        if (!make_completion) throw ph::kc::KcError("HmEndstop: no completion source");
        return make_completion();
    }
    double home_wait(double home_end_time) override { return on_home_wait ? on_home_wait(home_end_time) : home_end_time; }
    int query_endstop(double print_time) override {
        query_times.push_back(print_time);
        return query_value;
    }

private:
    ph::kc::McuModel& mcu_;
};

// ---- the rig ----

// HmFixture with every section of `cfg` loaded in file order (a load_object per section), then the late hooks when `cfg` has a [printer] section (the real
// ToolHeadImpl and the extruders: Klipper's toolhead.add_printer_objects needs that section; without it add_toolhead() registers the HmToolHead double),
// StartArgs::probe_model = model and StartArgs::debuginput = debuginput. Before the first section loads, macro (an HmMacro, H.12) replaces the fixture's
// "gcode_macro" object in place, so every template a section takes through the handle is an HmTemplate in macro->templates. The constructor ends with the ready
// table active: every hom command is registered with when_not_ready false, and CommandRegistry::find searches the active table, whose flag defaults to false
// (ph/gcode_rt/registry.h:50-51, 72).
struct HmRig {
    HmFixture f;
    size_t k0 = 0;   // the K rows written before the rig was complete
    std::shared_ptr<HmMacro> macro = std::make_shared<HmMacro>();

    explicit HmRig(const std::string& cfg, const ph::kc::ProbeModel* model = nullptr, bool debuginput = true) : f(cfg, false, {}, model, debuginput) {
        f.printer->registry().set("gcode_macro", macro);
        for (ph::kc::Config& s : f.root.get_prefix_sections(""))
            f.printer->load_object(f.root, s.get_name(), ph::kc::Printer::OnMissing::ReturnNull, ph::kc::lbl::PrinterReadConfig);
        if (f.root.has_section("printer"))
            for (const auto& hook : f.table.late_hooks()) hook.fn(*f.printer, f.root);
        f.printer->gcode().registry().set_ready(true);
        k0 = f.rec.k.size();
    }

    // printer.load_object(config, name) (a real row or a load_hit row), then lookup_as<T>
    template <class T> std::shared_ptr<T> load(const std::string& name) {
        f.printer->load_object(f.root, name, ph::kc::Printer::OnMissing::Raise, ph::kc::lbl::PrinterReadConfig);
        return f.printer->lookup_as<T>(name);
    }

    // registers an HmToolHead as "toolhead" (no E row) and returns it
    std::shared_ptr<HmToolHead> add_toolhead() {
        auto th = std::make_shared<HmToolHead>();
        f.printer->registry().set("toolhead", th);
        return th;
    }

    // registers an HmStepperEnable as "stepper_enable" (no E row) and returns it (H.11)
    std::shared_ptr<HmStepperEnable> add_stepper_enable() {
        auto se = std::make_shared<HmStepperEnable>();
        f.printer->registry().set("stepper_enable", se);
        return se;
    }
};

// ---- helpers ----

// the E rows of the rig
inline std::vector<std::string> hm_rows(const HmRig& r) { return r.f.rows(); }

// the E rows after the first n
inline std::vector<std::string> hm_rows_since(const HmRig& r, size_t n) {
    std::vector<std::string> all = r.f.rows();
    return std::vector<std::string>(all.begin() + static_cast<std::ptrdiff_t>(std::min(n, all.size())), all.end());
}

// the command of `line` as GCodeDispatch builds it (need_ack false, respond_raw into the rig's dispatcher); a non-traditional command is reparsed with shell
// quoting, as the _get_extended_params wrapper does for every such command (gcode.py:139-140): parse_line alone leaves a leading '=' on each value
inline ph::gc::GCodeCommand hm_cmd(HmRig& r, const std::string& line) {
    ph::gc::ParsedLine pl = ph::gc::parse_line(line);
    ph::kc::GCodeDispatch& gcode = r.f.printer->gcode();
    ph::gc::GCodeCommand gcmd(pl.cmd, pl.origline, pl.params, false, [&gcode](const std::string& text) { gcode.respond_raw(text); });
    if (!ph::gc::is_traditional_gcode(gcmd.command())) gcmd.reparse_extended();
    return gcmd;
}

// the dispatch of contract 4.4 without the counted line: the entry of the active table, reparse_extended when the entry is extended, the handler; the
// handler's exception propagates (std::logic_error when no entry has the command)
inline void hm_run(HmRig& r, const std::string& line) {
    ph::gc::ParsedLine pl = ph::gc::parse_line(line);
    ph::kc::GCodeDispatch& gcode = r.f.printer->gcode();
    ph::gc::GCodeCommand gcmd(pl.cmd, pl.origline, pl.params, false, [&gcode](const std::string& text) { gcode.respond_raw(text); });
    const ph::gc::Entry* e = gcode.registry().find(gcmd.command());
    if (e == nullptr) throw std::logic_error("hm_run: no command '" + gcmd.command() + "' in the active table");
    ph::gc::Handler fn = e->fn;   // a copy, as the dispatch loop makes it
    if (e->extended) gcmd.reparse_extended();
    fn(gcmd);
}

// the what() of the std::exception that fn throws, "" when none
inline std::string hm_err_of(const std::function<void()>& fn) {
    try { fn(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

// the what() of the std::exception that hm_run(r, line) throws, "" when none
inline std::string hm_err(HmRig& r, const std::string& line) { return hm_err_of([&] { hm_run(r, line); }); }

// the texts of the K rows written since the rig was built ("// " prefixes included)
inline std::vector<std::string> hm_k(const HmRig& r) {
    std::vector<std::string> out;
    const std::vector<std::string> rows = r.f.rec.k.lines();
    for (size_t i = r.k0; i < rows.size(); i++) out.push_back(nlohmann::json::parse(rows[i]).at("text").get<std::string>());
    return out;
}

// true when one K row of hm_k(r) equals `text`
inline bool hm_k_contains(const HmRig& r, const std::string& text) {
    const std::vector<std::string> k = hm_k(r);
    return std::find(k.begin(), k.end(), text) != k.end();
}

// each real as its hex text (%a: exact, -0.0 differs from 0.0), so KC_CHECK_EQ compares two lists of reals bit for bit and prints both (kctest.h shows no list
// of reals): KC_CHECK_EQ(hm_hex(got), hm_hex({...}))
inline std::vector<std::string> hm_hex(const std::vector<double>& v) {
    std::vector<std::string> out;
    for (double d : v) {
        char b[64];
        std::snprintf(b, sizeof b, "%a", d);
        out.push_back(b);
    }
    return out;
}

// ---- the probe session rig (H.6) ----

// HmRig over kHmMcu + kHmProbe + probe_extra + kHmStepperZProbe + extra_sections (`probe_extra` ends the [probe] section, `extra_sections` follow [stepper_z]),
// StartArgs::probe_model = model, no [printer]: th is the HmToolHead double with homed "xyz" and pos {100, 100, 0, 0}; p is the PrinterProbe, s its session and
// g the command PROBE. The session's probing hook stands for the probing move: it records (pos, speed) in calls, pops the next epos of script (KcError
// "script empty" when none is left) and sets th->pos to all four elements of it, as homing_move's toolhead.set_position(haltpos) does (homing.py:131, 143;
// PROBE_ACCURACY takes each lift from toolhead.get_position(), probe.py:136-139). The hook captures this, so the rig is neither copied nor moved.
struct HmProbeRig : HmRig {
    std::shared_ptr<HmToolHead> th;
    std::shared_ptr<ph::kc::PrinterProbe> p;
    ph::kc::ProbeSessionHelper& s;
    ph::gc::GCodeCommand g;
    std::vector<std::pair<std::vector<double>, double>> calls;
    std::deque<std::vector<double>> script;

    explicit HmProbeRig(const ph::kc::ProbeModel* model = nullptr, const std::string& probe_extra = "", const std::string& extra_sections = "")
        : HmRig(std::string(kHmMcu) + kHmProbe + probe_extra + kHmStepperZProbe + extra_sections, model),
          th(add_toolhead()),
          p(load<ph::kc::PrinterProbe>("probe")),
          s(p->session()),
          g(hm_cmd(*this, "PROBE")) {
        th->homed = "xyz";
        th->pos = {100., 100., 0., 0.};
        s.set_probing_hook([this](const std::vector<double>& pos, double speed) {
            calls.emplace_back(pos, speed);
            if (script.empty()) throw ph::kc::KcError("script empty");
            std::vector<double> epos = script.front();
            script.pop_front();
            th->pos = epos;
            return epos;
        });
    }
    HmProbeRig(const HmProbeRig&) = delete;
    HmProbeRig& operator=(const HmProbeRig&) = delete;

    void epos(double z) { script.push_back({100., 100., z, 0.}); }   // the next probing move ends at (100, 100, z)
    void begin() { s.start_probe_session(g); }
};

// ---- the probe points rig (H.10) ----

// HmProbeRig with the section [probe_points_test] (horizontal_move_z 5, speed 50) after [stepper_z]; sec is that section and h the ProbePointsHelper built over
// it with the default points (20, 20), (100, 20), (100, 100) (the section has no points option). Right after building h the rig installs a finalize callback
// that returns false (done, no retry), since _invoke_callback without one is a KcError; a test replaces it.
struct HmPointsRig : HmProbeRig {
    ph::kc::Config sec;
    ph::kc::ProbePointsHelper h;

    HmPointsRig()
        : HmProbeRig(nullptr, "", "[probe_points_test]\nhorizontal_move_z: 5\nspeed: 50\n"),
          sec(f.root.getsection("probe_points_test")),
          h(sec, std::vector<ph::kc::Point2>{{20., 20.}, {100., 20.}, {100., 100.}}) {
        h.set_finalize_callback([](const std::vector<double>&, const std::vector<std::vector<double>>&) { return false; });
    }
};

// h.start_probe(hm_cmd(r, line)) with three scripted epos first (one probing move per point of a pass: z 0.25, 0.5, 0.75 at (100, 100))
inline void hm_start_probe(HmPointsRig& r, const std::string& line) {
    r.epos(0.25);
    r.epos(0.5);
    r.epos(0.75);
    r.h.start_probe(hm_cmd(r, line));
}

// ---- the program helpers (H.13): P4Run's channels read as text ----

// the number of rows (tape, K or S lines) that contain `needle`
inline size_t hm_count(const std::vector<std::string>& rows, const std::string& needle) {
    size_t n = 0;
    for (const std::string& row : rows)
        if (row.find(needle) != std::string::npos) n++;
    return n;
}

// true when a tape row of the function `fn` ("fn":"<fn>") contains `text`
inline bool hm_any_row(const std::vector<std::string>& rows, const std::string& fn, const std::string& text) {
    const std::string tag = "\"fn\":\"" + fn + "\"";
    for (const std::string& row : rows)
        if (row.find(tag) != std::string::npos && row.find(text) != std::string::npos) return true;
    return false;
}

// every S line of the run whose "cmd" is `cmd`, in file order
inline std::vector<std::string> hm_s_for_all(const P4Run& r, const std::string& cmd) {
    std::vector<std::string> out;
    for (const std::string& line : r.s_lines())
        if (nlohmann::json::parse(line).at("cmd").get<std::string>() == cmd) out.push_back(line);
    return out;
}

// the first S line of the run whose "cmd" is `cmd`, "" when there is none
inline std::string hm_s_for_cmd(const P4Run& r, const std::string& cmd) {
    const std::vector<std::string> all = hm_s_for_all(r, cmd);
    return all.empty() ? std::string() : all.front();
}

// true when the "text" of one K row contains `text`
inline bool hm_k_has(const std::vector<std::string>& rows, const std::string& text) {
    for (const std::string& row : rows)
        if (nlohmann::json::parse(row).at("text").get<std::string>().find(text) != std::string::npos) return true;
    return false;
}

// the run ends normally: run() returns 0 and the end kind is eof_restart
inline void hm_ok(P4Run& r) {
    KC_CHECK_EQ(r.run(), 0);
    KC_CHECK_EQ(r.end(), std::string("eof_restart"));
}

// ---- the homing rig (H.13) ----

// HmRig over hm_probe_cfg() with the real ToolHeadImpl th and a copy of its kinematics' rails (x, y, z), StartArgs::debuginput = debuginput; ex is an HmEndstop
// whose completions come from the printer's reactor and whose steppers are those of the x rail (use_z_rail() switches them to the z rail's). The constructor
// ends with th->set_position({100, 100, 10, 0}, {0, 1, 2}), so every axis is homed. go(movepos) is one homing move of ex (named "x") at 50 mm/s through
// HomingMove::homing_move (probe_pos false, triggered true) and returns the text of its exception, "" when none. The completion source captures this, so the
// rig is neither copied nor moved.
struct HmHomeRig {
    HmRig r;
    std::shared_ptr<ph::kc::ToolHeadImpl> th;
    std::vector<std::shared_ptr<ph::kc::PrinterRail>> rails;
    HmEndstop ex;

    explicit HmHomeRig(bool debuginput = true)
        : r(hm_probe_cfg(), nullptr, debuginput),
          th(r.f.printer->lookup_as<ph::kc::ToolHeadImpl>("toolhead")),
          rails(th->get_kinematics().rails()),
          ex(r.f.mcu()) {
        ex.make_completion = [this] { return r.f.printer->reactor().completion(); };
        use_rail(0);
        r.f.identify();
        r.f.connect();
        th->set_position({100., 100., 10., 0.}, {0, 1, 2});
    }
    HmHomeRig(const HmHomeRig&) = delete;
    HmHomeRig& operator=(const HmHomeRig&) = delete;

    void use_z_rail() { use_rail(2); }
    std::string go(const std::vector<double>& movepos, bool check_triggered = true) {
        return hm_err_of([&] { ph::kc::HomingMove(*r.f.printer, {{&ex, "x"}}).homing_move(movepos, 50., false, true, check_triggered); });
    }

private:
    void use_rail(size_t i) {
        ex.steppers.clear();
        for (const std::shared_ptr<ph::kc::McuStepperImpl>& s : rails.at(i)->get_steppers()) ex.steppers.push_back(s.get());
    }
};

}  // namespace
