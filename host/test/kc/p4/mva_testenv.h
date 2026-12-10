// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the mva track (contract 3.7, 4.17 and Changes 29, 111): a copy of plan 2's motion_testenv.h (another executable's header, so it is copied,
// never included) over p4_testenv.h, every name prefixed Mv/mv_/kMv: the config constants of the owner chain's motion side, MvFixture (a Printer that carries
// dictionaries and stands in for the read_config steps, plus th()), the recording fakes of the other tracks' units (D24) and the E-row helpers; then the mva
// additions: MvExtruder (a recording MotionExtruder), the step-generator spy, MvRig, the three Move builders and mv_cmd.
// Header-only, no test names. Every type sits in an anonymous namespace and every free function is inline: all plan 3 tests link into the one kc_p4_tests, so
// two files with the same helper name would clash (contract 3.7). The verbatim copy of MotionFixture is the duplication that Changes 29 mandates.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>
#include "../golden/skr2_dict.h"
#include "p4_testenv.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/registry.h"
#include "../../../src/kc/motion/move.h"
#include "../../../src/kc/motion/toolhead_impl.h"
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

// ---- config constants (F2a 2.1 without the owner's pin aliases; the pins are those of bare1.kcfg's F5 C10 stream) ----

inline const std::string kMvMcu = "[mcu]\nserial: /dev/null\n";

inline const std::string kMvPrinter =
    "[printer]\nkinematics: cartesian\nmax_velocity: 200\nmax_accel: 3000\nminimum_cruise_ratio: 0.5\nmax_z_velocity: 15\nmax_z_accel: 200\nsquare_corner_velocity: 5\n";

inline const std::string kMvStepperX =
    "[stepper_x]\nstep_pin: PE2\ndir_pin: !PE3\nenable_pin: !PE4\nendstop_pin: ^PA0\nrotation_distance: 40\nmicrosteps: 64\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 180\nhoming_speed: 50\n";

inline const std::string kMvStepperY =
    "[stepper_y]\nstep_pin: PE5\ndir_pin: !PE6\nenable_pin: !PE7\nendstop_pin: ^PA1\nrotation_distance: 40\nmicrosteps: 64\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 180\nhoming_speed: 50\n";

inline const std::string kMvStepperZ =
    "[stepper_z]\nstep_pin: PD4\ndir_pin: !PD5\nenable_pin: !PD6\nendstop_pin: probe:z_virtual_endstop\nrotation_distance: 4\nmicrosteps: 64\nposition_min: -5\n"
    "position_max: 180\nhoming_speed: 10\n";

inline const std::string kMvProbe =
    "[probe]\npin: ^PA2\nz_offset: 0\nx_offset: -27.8\ny_offset: -12\nspeed: 15\nlift_speed: 50\nsamples: 1\nsample_retract_dist: 2\nsamples_result: median\n"
    "samples_tolerance: 0.02\nsamples_tolerance_retries: 5\n";

inline const std::string kMvExtruder =
    "[extruder]\nsensor_type: EPCOS 100K B57560G104F\nstep_pin: PD7\ndir_pin: !PD8\nenable_pin: !PD9\nrotation_distance: 5.57\nmicrosteps: 64\nnozzle_diameter: 0.4\n"
    "filament_diameter: 1.75\nmax_extrude_only_velocity: 120\nmax_extrude_only_accel: 800\nmax_extrude_only_distance: 200\npressure_advance: 0.03\n"
    "pressure_advance_smooth_time: 0.02\n";

// the chain of plan 2's test_motion_toolhead.cpp (its kSections) behind the mcu: idle_timeout preloaded by its section (so it is a hit for ToolHead), then
// probe, printer, the three steppers
inline const std::string kMvCfg = kMvMcu + "[idle_timeout]\n" + kMvProbe + kMvPrinter + kMvStepperX + kMvStepperY + kMvStepperZ;

// ---- helpers ----

// the what() of the std::exception that f throws, "" when none
inline std::string mv_what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

// a JSON member as text: a string as it is, any other present non-null value as its JSON text, "" when absent or null
inline std::string mv_member_text(const nlohmann::json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) return std::string();
    return it->is_string() ? it->get<std::string>() : it->dump();
}

// Each E row reduced to "<ev>|<a>|<b>": a is the first present of name, event, cmd, op, msg, k; b is the value of owner or by, empty when absent or null.
inline std::vector<std::string> mv_evs(const std::vector<std::string>& rows) {
    std::vector<std::string> out;
    for (const std::string& row : rows) {
        nlohmann::json j = nlohmann::json::parse(row);
        std::string a, b;
        for (const char* key : {"name", "event", "cmd", "op", "msg", "k"}) {
            a = mv_member_text(j, key);
            if (!a.empty()) break;
        }
        for (const char* key : {"owner", "by"}) {
            b = mv_member_text(j, key);
            if (!b.empty()) break;
        }
        out.push_back(mv_member_text(j, "ev") + "|" + a + "|" + b);
    }
    return out;
}

// the number of rows equal to `text`
inline size_t mv_count(const std::vector<std::string>& rows, const std::string& text) {
    return static_cast<size_t>(std::count(rows.begin(), rows.end(), text));
}

// ---- the recording fakes of the other tracks' units ----

// WebHooks: every registration is recorded in call order, nothing is called
struct MvFakeWebHooks : ph::kc::WebHooks {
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
struct MvFakeMacro : ph::kc::PrinterGCodeMacro {
    const char* class_label() const override { return ph::kc::PrinterGCodeMacro::kLabel; }
    std::string load_template(ph::kc::Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) override {
        ph::kc::Dflt dflt;
        if (default_text) dflt = ph::kc::PyVal::str(*default_text);
        return ph::kc::as_str(config.get(option, dflt));
    }
};

struct MvFakeHeater : ph::kc::Heater {
    explicit MvFakeHeater(std::string name) : name_(std::move(name)) {}
    std::string get_name() const override { return name_; }
private:
    std::string name_;
};

// PrinterHeaters: setup_heater reads sensor_type (the first read of the real class that decides what follows) and keeps the one heater
struct MvFakeHeaters : ph::kc::PrinterHeaters {
    const char* class_label() const override { return ph::kc::PrinterHeaters::kLabel; }
    std::shared_ptr<ph::kc::Heater> setup_heater(ph::kc::Config& config, const std::string&) override {
        config.get("sensor_type");
        heater_ = std::make_shared<MvFakeHeater>(config.get_name());
        return heater_;
    }
    std::shared_ptr<ph::kc::Heater> lookup_heater(const std::string& name) override {
        if (!heater_ || heater_->get_name() != name) throw ph::kc::ConfigError("Unknown heater '" + name + "'");
        return heater_;
    }
private:
    std::shared_ptr<MvFakeHeater> heater_;
};

// the statistics and tuning_tower modules (misc) that ToolHead loads: an object with no behaviour
struct MvFakeDummyModule : ph::kc::Module {
    const char* class_label() const override { return "FakeDummyModule"; }
};

inline ph::kc::ModulePtr mv_fake_dummy_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<MvFakeDummyModule>(); }

// the object that `error_mcu` loads (PrinterMCUError): the class label only, it registers no handler
struct MvFakeErrorMcu : ph::kc::Module {
    const char* class_label() const override { return "PrinterMCUError"; }
};

inline ph::kc::ModulePtr mv_fake_error_mcu_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<MvFakeErrorMcu>(); }

// ---- the fixture ----

// The members are in TestPrinter's order (the Reactor dies before its Poller and Clock, the Printer first of all), plus the configfile object and the root Config.
// The constructor stands in for the read_config steps of the start sequence (contract 4.11): (a) the configfile object, (b) the root Config, (c) the early hooks in
// order; with `sections` also (d) a load_object per section and (e) the late hooks. An exception of a hook or a factory propagates out of the constructor.
struct MvFixture {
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

    explicit MvFixture(const std::string& cfg, bool sections = false, std::function<void(ph::kc::FactoryTable&)> extra = {})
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
    MvFakeWebHooks& webhooks() { return static_cast<MvFakeWebHooks&>(*printer->lookup_as<ph::kc::WebHooks>("webhooks")); }
    std::vector<std::string> rows() const { return rec.events.lines(); }
    // the toolhead object (null when the chain has no [printer] section)
    std::shared_ptr<ph::kc::ToolHeadImpl> th() { return printer->lookup_as<ph::kc::ToolHeadImpl>("toolhead"); }

private:
    static std::unique_ptr<ph::kc::Printer> build_printer(MvFixture& f, const std::function<void(ph::kc::FactoryTable&)>& extra) {
        ph::kc::register_core_factories(f.table);
        ph::kc::register_mcu_factories(f.table);
        ph::kc::register_motion_factories(f.table);
        f.table.add(ph::kc::FactoryEntry{"error_mcu", ph::kc::UnitStatus::Implemented, &mv_fake_error_mcu_factory, nullptr, "FakeErrorMcu"});
        f.table.add(ph::kc::FactoryEntry{"statistics", ph::kc::UnitStatus::Implemented, &mv_fake_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add(ph::kc::FactoryEntry{"tuning_tower", ph::kc::UnitStatus::Implemented, &mv_fake_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add_construction_hook("webhooks", 20, [](ph::kc::Printer& p) {
            p.add_object("webhooks", std::make_shared<MvFakeWebHooks>(), ph::kc::lbl::AddEarlyPrinterObjects);
        });
        if (extra) extra(f.table);
        ph::kc::StartArgs args;
        args.dictionary_json[""] = ph::kc::testdata::kSkr2DictJson;
        args.dictionary_json["rpi"] = ph::kc::testdata::kSkr2DictJson;   // a stand-in: a config with [mcu rpi] can identify and connect (no motion test reads an rpi constant)
        auto printer = std::make_unique<ph::kc::Printer>(f.reactor, f.env, f.table, f.rec, std::move(args), f.loaded);
        printer->registry().set("heaters", std::make_shared<MvFakeHeaters>());
        printer->registry().set("gcode_macro", std::make_shared<MvFakeMacro>());
        return printer;
    }
    static std::shared_ptr<ph::kc::ConfigFileObject> make_configfile(MvFixture& f) {
        auto cf = std::make_shared<ph::kc::ConfigFileObject>(*f.printer, f.loaded);
        f.printer->registry().set("configfile", cf);
        return cf;
    }
};

// the E rows after the snapshot n0 = f.rows().size()
inline std::vector<std::string> mv_delta(const MvFixture& f, size_t n0) {
    std::vector<std::string> all = f.rows();
    return std::vector<std::string>(all.begin() + static_cast<std::ptrdiff_t>(std::min(n0, all.size())), all.end());
}

// the reduced E rows (mv_evs) after the snapshot n0
inline std::vector<std::string> mv_evs(const MvFixture& f, size_t n0) { return mv_evs(mv_delta(f, n0)); }

// ---- the mva additions ----

// what MvExtruder::move saw of one move
struct MvMoveRec { double print_time, accel_t, cruise_t, decel_t, start_v, cruise_v; };

// A recording extruder: check_move counts its calls and throws CommandError(throw_text) when the text is non-empty; calc_junction returns calc_value, or
// move.max_cruise_v2 when it is NaN (the dummy's answer); move records the timing of the move; get_name returns name.
struct MvExtruder : ph::kc::MotionExtruder {
    std::string name;
    int check_calls = 0;
    std::string throw_text;
    double calc_value = std::numeric_limits<double>::quiet_NaN();
    std::vector<MvMoveRec> moves;
    void update_move_time(double, double) override {}
    void check_move(ph::kc::Move&) override {
        check_calls++;
        if (!throw_text.empty()) throw ph::kc::CommandError(throw_text);
    }
    double calc_junction(const ph::kc::Move&, const ph::kc::Move& move) override { return std::isnan(calc_value) ? move.max_cruise_v2 : calc_value; }
    void move(double print_time, ph::kc::Move& move) override {
        moves.push_back(MvMoveRec{print_time, move.accel_t, move.cruise_t, move.decel_t, move.start_v, move.cruise_v});
    }
    const std::string& get_name() const override { return name; }
};

// registers a step generator on th that records every flush_time it is called with
inline std::shared_ptr<std::vector<double>> mv_spy(ph::kc::ToolHeadImpl& th) {
    auto seen = std::make_shared<std::vector<double>>();
    th.register_step_generator([seen](double flush_time) { seen->push_back(flush_time); });
    return seen;
}

// the fixture over kMvCfg, its toolhead and a MvExtruder installed with set_extruder(ex, 0.)
struct MvRig {
    MvFixture f{kMvCfg, true};
    std::shared_ptr<ph::kc::ToolHeadImpl> th;
    MvExtruder ex;
    MvRig() : th(f.th()) { th->set_extruder(ex, 0.); }
    MvRig(const MvRig&) = delete;
    MvRig& operator=(const MvRig&) = delete;
};

// a Move of th from start to end (four elements each); the stub's NotPortedError until MA.6
inline std::unique_ptr<ph::kc::Move, ph::kc::MoveDelete> mv_move(ph::kc::ToolHeadImpl& th, const std::vector<double>& start, const std::vector<double>& end,
                                                                 double speed) {
    return std::unique_ptr<ph::kc::Move, ph::kc::MoveDelete>(new ph::kc::Move(th, start, end, speed));
}

// the kinematic Move from {x0,0,0,0} to {x1,0,0,0}, appended with lookahead().add_move; returns the raw pointer (the queue owns the move)
inline ph::kc::Move* mv_add_x(ph::kc::ToolHeadImpl& th, double x0, double x1, double speed) {
    auto move = mv_move(th, {x0, 0., 0., 0.}, {x1, 0., 0., 0.}, speed);
    ph::kc::Move* raw = move.get();
    th.lookahead().add_move(std::move(move));
    return raw;
}

// Runs one G-code line through its registered handler (MA.12; contract Changes 102): parse_line, a GCodeCommand whose respond callback appends each message
// and a newline to out, reparse_extended() for a command that is not traditional G-code, the ready table, then the handler. Returns the what() of a thrown
// exception, "" otherwise ("no handler: <cmd>" when the command is not registered).
inline std::string mv_cmd(MvFixture& f, const std::string& line, std::string& out) {
    return mv_what_of([&] {
        ph::gc::ParsedLine pl = ph::gc::parse_line(line);
        ph::gc::GCodeCommand cmd(pl.cmd, pl.origline, pl.params, false, [&out](const std::string& msg) { out += msg + "\n"; });
        if (!ph::gc::is_traditional_gcode(pl.cmd)) cmd.reparse_extended();
        auto& reg = f.printer->gcode().registry();
        reg.set_ready(true);
        const auto* entry = reg.find(pl.cmd);
        if (entry == nullptr) throw std::runtime_error("no handler: " + pl.cmd);
        entry->fn(cmd);
    });
}

// the extrude-only Move from {0,0,0,0} to {0,0,0,e}, appended with lookahead().add_move; returns the raw pointer
inline ph::kc::Move* mv_add_e(ph::kc::ToolHeadImpl& th, double e, double speed) {
    auto move = mv_move(th, {0., 0., 0., 0.}, {0., 0., 0., e}, speed);
    ph::kc::Move* raw = move.get();
    th.lookahead().add_move(std::move(move));
    return raw;
}

}  // namespace
