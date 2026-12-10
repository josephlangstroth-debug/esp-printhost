// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the mod track (contract 3.7, 4.11, Changes 29, 102, 111; MD.1): the config constants of the owner chain's motion side and the mod chain,
// MdFixture (a verbatim copy of plan 2's MotionFixture over p4_testenv.h: plan 2's motion_testenv.h belongs to kc_p3_tests and is never included), the
// recording fakes of the other tracks' units, MdToolHead (stands for the ToolHead until HO-A), md_run (stands for the dispatch loop), and the helpers that
// read E rows and the messages an MCU has taken. The copied fixture is the duplication that Changes 29 mandates and records (Changes 111).
// Header-only, no test names. Every type sits in an anonymous namespace and every free function is inline: all plan 3 tests link into the one
// kc_p4_tests (contract 3.7), and every name carries the prefix Md, md_ or kMd.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>
#include "../golden/skr2_dict.h"
#include "p4_testenv.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/registry.h"
#include "../../../src/kc/motion/stepper_enable_impl.h"
#include "../../../src/kc/motion/stepper_impl.h"
#include <ph/kc/chips.h>
#include <ph/kc/clock.h>
#include <ph/kc/cmdenc.h>
#include <ph/kc/config.h>
#include <ph/kc/configfile.h>
#include <ph/kc/errors.h>
#include <ph/kc/feed.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/poller.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/gcode_macro.h>
#include <ph/kc/units/heaters.h>
#include <ph/kc/units/toolhead.h>
#include <ph/kc/units/webhooks.h>

namespace {

// ---- config constants (copies of plan 2's kMcu, kPrinter, kStepperX/Y/Z, kProbe, kExtruder: the pins are those of bare1.kcfg's F5 C10 stream) ----

inline const std::string kMdMcu = "[mcu]\nserial: /dev/null\n";

inline const std::string kMdPrinter =
    "[printer]\nkinematics: cartesian\nmax_velocity: 200\nmax_accel: 3000\nminimum_cruise_ratio: 0.5\nmax_z_velocity: 15\nmax_z_accel: 200\nsquare_corner_velocity: 5\n";

inline const std::string kMdStepperX =
    "[stepper_x]\nstep_pin: PE2\ndir_pin: !PE3\nenable_pin: !PE4\nendstop_pin: ^PA0\nrotation_distance: 40\nmicrosteps: 64\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 180\nhoming_speed: 50\n";

inline const std::string kMdStepperY =
    "[stepper_y]\nstep_pin: PE5\ndir_pin: !PE6\nenable_pin: !PE7\nendstop_pin: ^PA1\nrotation_distance: 40\nmicrosteps: 64\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 180\nhoming_speed: 50\n";

inline const std::string kMdStepperZ =
    "[stepper_z]\nstep_pin: PD4\ndir_pin: !PD5\nenable_pin: !PD6\nendstop_pin: probe:z_virtual_endstop\nrotation_distance: 4\nmicrosteps: 64\nposition_min: -5\n"
    "position_max: 180\nhoming_speed: 10\n";

inline const std::string kMdProbe =
    "[probe]\npin: ^PA2\nz_offset: 0\nx_offset: -27.8\ny_offset: -12\nspeed: 15\nlift_speed: 50\nsamples: 1\nsample_retract_dist: 2\nsamples_result: median\n"
    "samples_tolerance: 0.02\nsamples_tolerance_retries: 5\n";

inline const std::string kMdExtruder =
    "[extruder]\nsensor_type: EPCOS 100K B57560G104F\nstep_pin: PD7\ndir_pin: !PD8\nenable_pin: !PD9\nrotation_distance: 5.57\nmicrosteps: 64\nnozzle_diameter: 0.4\n"
    "filament_diameter: 1.75\nmax_extrude_only_velocity: 120\nmax_extrude_only_accel: 800\nmax_extrude_only_distance: 200\npressure_advance: 0.03\n"
    "pressure_advance_smooth_time: 0.02\n";

// the bare1 values of [firmware_retraction] (F2 16)
inline const std::string kMdRetraction =
    "[firmware_retraction]\nretract_length: 0.8\nretract_speed: 35\nunretract_extra_length: 0.1\nunretract_speed: 25\n";

// the mod chain: every mod section beside the motion side of the owner chain
inline const std::string kMdChain = kMdMcu + "[idle_timeout]\n[input_shaper]\n[force_move]\nenable_force_move: True\n" + kMdRetraction + kMdProbe + kMdPrinter
    + kMdStepperX + kMdStepperY + kMdStepperZ + kMdExtruder;

// ---- text helpers ----

// the text without its `enable_pin:` lines (a stepper with no enable pin: StepperEnableImpl gives it a dummy line)
inline std::string md_pinless(const std::string& text) {
    std::string out;
    size_t at = 0;
    while (at < text.size()) {
        size_t nl = text.find('\n', at);
        size_t end = nl == std::string::npos ? text.size() : nl + 1;
        if (text.compare(at, 11, "enable_pin:") != 0) out.append(text, at, end - at);
        at = end;
    }
    return out;
}

// the text with the first occurrence of `from` replaced by `to` (unchanged when there is none)
inline std::string md_replace_first(std::string text, const std::string& from, const std::string& to) {
    size_t at = text.find(from);
    if (at != std::string::npos) text.replace(at, from.size(), to);
    return text;
}

// the shortest "%.<p>g" text (p = 1..17; the smaller p on a tie) that reads back equal to v: 0.27 is "0.27", 10.0 is "10" (not the "1e+01" of p = 1)
inline std::string md_num(double v) {
    std::string best;
    for (int p = 1; p <= 17; p++) {
        char buf[40];
        std::snprintf(buf, sizeof buf, "%.*g", p, v);
        if (std::strtod(buf, nullptr) == v && (best.empty() || std::string(buf).size() < best.size())) best = buf;
    }
    if (best.empty()) {   // NaN never reads back equal
        char buf[40];
        std::snprintf(buf, sizeof buf, "%.17g", v);
        best = buf;
    }
    return best;
}

// the what() of the std::exception that f throws, "" when none
inline std::string md_what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

// a JSON member as text: a string as it is, any other present non-null value as its JSON text, "" when absent or null
inline std::string md_member_text(const nlohmann::json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) return std::string();
    return it->is_string() ? it->get<std::string>() : it->dump();
}

// ---- the recording fakes of the other tracks' units ----

// WebHooks: every registration is recorded in call order, nothing is called
struct MdWebHooks : ph::kc::WebHooks {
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
struct MdMacro : ph::kc::PrinterGCodeMacro {
    const char* class_label() const override { return ph::kc::PrinterGCodeMacro::kLabel; }
    std::string load_template(ph::kc::Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) override {
        ph::kc::Dflt dflt;
        if (default_text) dflt = ph::kc::PyVal::str(*default_text);
        return ph::kc::as_str(config.get(option, dflt));
    }
};

struct MdHeater : ph::kc::Heater {
    explicit MdHeater(std::string name) : name_(std::move(name)) {}
    std::string get_name() const override { return name_; }
private:
    std::string name_;
};

// PrinterHeaters: setup_heater reads sensor_type (the first read of the real class that decides what follows) and keeps the one heater
struct MdHeaters : ph::kc::PrinterHeaters {
    const char* class_label() const override { return ph::kc::PrinterHeaters::kLabel; }
    std::shared_ptr<ph::kc::Heater> setup_heater(ph::kc::Config& config, const std::string&) override {
        config.get("sensor_type");
        heater_ = std::make_shared<MdHeater>(config.get_name());
        return heater_;
    }
    std::shared_ptr<ph::kc::Heater> lookup_heater(const std::string& name) override {
        if (!heater_ || heater_->get_name() != name) throw ph::kc::ConfigError("Unknown heater '" + name + "'");
        return heater_;
    }
private:
    std::shared_ptr<MdHeater> heater_;
};

// the statistics and tuning_tower modules (misc) that ToolHead loads: an object with no behaviour
struct MdDummyModule : ph::kc::Module {
    const char* class_label() const override { return "FakeDummyModule"; }
};

inline ph::kc::ModulePtr md_dummy_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<MdDummyModule>(); }

// the object that `error_mcu` loads (PrinterMCUError): the class label only, it registers no handler
struct MdErrorMcu : ph::kc::Module {
    const char* class_label() const override { return "PrinterMCUError"; }
};

inline ph::kc::ModulePtr md_error_mcu_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<MdErrorMcu>(); }

// ---- the fixture (MotionFixture of plan 2, renamed) ----

// The members are in TestPrinter's order (the Reactor dies before its Poller and Clock, the Printer first of all), plus the configfile object and the root Config.
// The constructor stands in for the read_config steps of the start sequence (contract 4.11): (a) the configfile object, (b) the root Config, (c) the early hooks in
// order; with `sections` also (d) a load_object per section and (e) the late hooks. An exception of a hook or a factory propagates out of the constructor.
struct MdFixture {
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

    explicit MdFixture(const std::string& cfg, bool sections = false, std::function<void(ph::kc::FactoryTable&)> extra = {})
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
    MdWebHooks& webhooks() { return static_cast<MdWebHooks&>(*printer->lookup_as<ph::kc::WebHooks>("webhooks")); }
    std::vector<std::string> rows() const { return rec.events.lines(); }

private:
    static std::unique_ptr<ph::kc::Printer> build_printer(MdFixture& f, const std::function<void(ph::kc::FactoryTable&)>& extra) {
        ph::kc::register_core_factories(f.table);
        ph::kc::register_mcu_factories(f.table);
        ph::kc::register_motion_factories(f.table);
        f.table.add(ph::kc::FactoryEntry{"error_mcu", ph::kc::UnitStatus::Implemented, &md_error_mcu_factory, nullptr, "FakeErrorMcu"});
        f.table.add(ph::kc::FactoryEntry{"statistics", ph::kc::UnitStatus::Implemented, &md_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add(ph::kc::FactoryEntry{"tuning_tower", ph::kc::UnitStatus::Implemented, &md_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add_construction_hook("webhooks", 20, [](ph::kc::Printer& p) {
            p.add_object("webhooks", std::make_shared<MdWebHooks>(), ph::kc::lbl::AddEarlyPrinterObjects);
        });
        if (extra) extra(f.table);
        ph::kc::StartArgs args;
        args.dictionary_json[""] = ph::kc::testdata::kSkr2DictJson;
        args.dictionary_json["rpi"] = ph::kc::testdata::kSkr2DictJson;   // a stand-in: a config with [mcu rpi] can identify and connect (no motion test reads an rpi constant)
        auto printer = std::make_unique<ph::kc::Printer>(f.reactor, f.env, f.table, f.rec, std::move(args), f.loaded);
        printer->registry().set("heaters", std::make_shared<MdHeaters>());
        printer->registry().set("gcode_macro", std::make_shared<MdMacro>());
        return printer;
    }
    static std::shared_ptr<ph::kc::ConfigFileObject> make_configfile(MdFixture& f) {
        auto cf = std::make_shared<ph::kc::ConfigFileObject>(*f.printer, f.loaded);
        f.printer->registry().set("configfile", cf);
        return cf;
    }
};

// ---- the ToolHead fake (stands for ToolHeadImpl until HO-A) ----

// Every call of the functions below is logged in call order; get_position returns `pos`, check_busy returns `busy` (neither is logged); the scan-time,
// lookahead and generator functions are no-ops. The other plan 3 functions keep the throwing defaults of contract 4.11.
struct MdToolHead : ph::kc::ToolHead {
    std::vector<std::string> log;
    std::vector<double> dwells;
    double last_move_time = 0.;
    std::vector<double> pos = {0, 0, 0, 0};
    BusyInfo busy = {0., 0., true};

    const char* class_label() const override { return kLabel; }
    void flush_step_generation() override { log.push_back("flush_step_generation"); }
    void note_step_generation_scan_time(double, double) override {}
    double get_last_move_time() override { log.push_back("get_last_move_time"); return last_move_time; }
    void register_lookahead_callback(std::function<void(double)>) override {}
    void register_step_generator(std::function<void(double)>) override {}
    void dwell(double delay) override { log.push_back("dwell " + md_num(delay)); dwells.push_back(delay); }
    void wait_moves() override { log.push_back("wait_moves"); }
    std::vector<double> get_position() override { return pos; }
    void set_position(const std::vector<double>& newpos, const std::vector<int>& homing_axes = {}) override {
        std::string coords, axes;
        for (size_t i = 0; i < newpos.size(); i++) coords += (i ? "," : "") + md_num(newpos[i]);
        for (size_t i = 0; i < homing_axes.size(); i++) axes += (i ? "," : "") + std::to_string(homing_axes[i]);
        log.push_back("set_position " + coords + " " + axes);
    }
    void note_mcu_movequeue_activity(double mq_time, bool = false) override { log.push_back("note_mcu_movequeue_activity " + md_num(mq_time)); }
    BusyInfo check_busy(double) override { return busy; }
};

// registers a new MdToolHead as the object "toolhead" and returns it
inline std::shared_ptr<MdToolHead> md_toolhead(MdFixture& f) {
    auto th = std::make_shared<MdToolHead>();
    f.printer->registry().set("toolhead", th);
    return th;
}

// ---- the dispatcher stand-in ----

struct MdReply {
    std::string error;                  // the text of a ph::gc::CommandError or ph::kc::CommandError, "" when the handler returned
    std::vector<std::string> out;       // the raw respond lines (respond_info lines start with "// ")
};

// Runs one line as the dispatch loop does after ready: parse_line, the command looked up in the READY table (the flag is set for the call and restored
// after it), reparse_extended() for an extended entry, then the handler. `error` is "<no such command>" when the registry holds none. Any exception other
// than the two CommandError classes propagates (a NotPortedError shell is read with md_what_of).
inline MdReply md_run(MdFixture& f, const std::string& line) {
    MdReply r;
    ph::gc::ParsedLine parsed = ph::gc::parse_line(line);
    ph::gc::CommandRegistry& reg = f.printer->gcode().registry();
    struct ReadyFlag {
        ph::gc::CommandRegistry& reg; bool was;
        ~ReadyFlag() { reg.set_ready(was); }
    } flag{reg, reg.ready()};
    reg.set_ready(true);
    const ph::gc::Entry* entry = reg.find(parsed.cmd);
    if (!entry) {
        r.error = "<no such command>";
        return r;
    }
    ph::gc::Handler fn = entry->fn;      // a copy: the handler may change the tables
    const bool extended = entry->extended;
    ph::gc::GCodeCommand gcmd(parsed.cmd, parsed.origline, parsed.params, false, [&r](const std::string& msg) { r.out.push_back(msg); });
    try {
        if (extended) gcmd.reparse_extended();
        fn(gcmd);
    } catch (const ph::gc::CommandError& e) {
        r.error = e.text();
    } catch (const ph::kc::CommandError& e) {
        r.error = e.what();
    }
    return r;
}

// a command as the dispatch loop builds it: parse_line, an empty respond function, need_ack false, reparse_extended() unless the command is traditional
// G-code (so values of extended commands keep their case)
inline ph::gc::GCodeCommand md_command(const std::string& line) {
    ph::gc::ParsedLine parsed = ph::gc::parse_line(line);
    ph::gc::GCodeCommand gcmd(parsed.cmd, parsed.origline, parsed.params, false, {});
    if (!ph::gc::is_traditional_gcode(parsed.cmd)) gcmd.reparse_extended();
    return gcmd;
}

// ---- unit helpers ----

// a stepper on the given pins (plan 2's make_stepper; N.2: steps per rotation 12800 = 200 full steps and 64 microsteps)
inline std::unique_ptr<ph::kc::McuStepperImpl> md_stepper(MdFixture& f, const std::string& name, const std::string& step, const std::string& dir,
                                                          double rotation_distance) {
    ph::kc::KcPinParams& sp = f.printer->pins().lookup_pin(step, true);
    ph::kc::KcPinParams& dp = f.printer->pins().lookup_pin(dir, true);
    return std::make_unique<ph::kc::McuStepperImpl>(*f.printer, name, sp, dp, rotation_distance, 12800.0, std::nullopt);
}

// the same with the constructor's units_in_radians true
inline std::unique_ptr<ph::kc::McuStepperImpl> md_stepper_radians(MdFixture& f, const std::string& name, const std::string& step, const std::string& dir,
                                                                  double rotation_distance) {
    ph::kc::KcPinParams& sp = f.printer->pins().lookup_pin(step, true);
    ph::kc::KcPinParams& dp = f.printer->pins().lookup_pin(dir, true);
    return std::make_unique<ph::kc::McuStepperImpl>(*f.printer, name, sp, dp, rotation_distance, 12800.0, std::nullopt, true);
}

// an enable line with no McuDigitalOut (MD.2, contract Changes 41): send_digital records (print_time, value) instead of calling set_digital, so the
// A-set tests need no McuDigitalOut::set_digital (mcu U.3, HO-A)
struct MdPin : ph::kc::StepperEnablePin {
    MdPin() : ph::kc::StepperEnablePin(nullptr, 0) {}
    std::vector<std::pair<double, int>> writes;
    void send_digital(double print_time, int value) override { writes.emplace_back(print_time, value); }
};

// the unit of one section, loaded as the section loop of Printer._read_config does, cast to T (no RTTI: the caller names the class of the row)
template <class T> std::shared_ptr<T> md_load(MdFixture& f, const std::string& name) {
    ph::kc::ModulePtr m = f.printer->load_object(f.root, name, ph::kc::Printer::OnMissing::Raise, ph::kc::lbl::PrinterReadConfig);
    return std::static_pointer_cast<T>(m);
}

// The E rows after the snapshot n0 = f.rows().size(), each reduced to "<ev>|<a>|<b>": a is the first present of name, event, cmd, op, msg, k; b is the
// value of owner or by, empty when absent or null (plan 2's evs of its delta).
inline std::vector<std::string> md_evs(const MdFixture& f, size_t n0) {
    std::vector<std::string> all = f.rows();
    std::vector<std::string> out;
    for (size_t i = std::min(n0, all.size()); i < all.size(); i++) {
        nlohmann::json j = nlohmann::json::parse(all[i]);
        std::string a, b;
        for (const char* key : {"name", "event", "cmd", "op", "msg", "k"}) {
            a = md_member_text(j, key);
            if (!a.empty()) break;
        }
        for (const char* key : {"owner", "by"}) {
            b = md_member_text(j, key);
            if (!b.empty()) break;
        }
        out.push_back(md_member_text(j, "ev") + "|" + a + "|" + b);
    }
    return out;
}

// the index of the first record of m's sink whose phase is C and whose bytes are `text` encoded with m's dictionary; -1 when there is none
inline int md_sent_index(ph::kc::McuModel& m, const std::string& text) {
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
