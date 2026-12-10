// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the gcm track (contract 3.5, 3.7, Changes 29, 111): GmFixture (a copy of plan 2's MotionFixture and its recording fakes from motion_testenv.h,
// over p4_testenv.h's TestHostEnv: a contract-mandated duplication, plan 2's header belongs to kc_p3_tests and is never included), the recording move transform
// GmTransform, the toolhead double GmToolHead, the rig GmRig around a loaded GCodeMoveImpl, the command runner gm_run (the dispatch of contract 4.4 without
// the counted line) and the status readers. Header-only, no test names. Every name sits in an anonymous namespace with the prefix Gm, gm_ or kGm: all plan 3
// tests link into the one kc_p4_tests (contract 3.7).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "../golden/skr2_dict.h"
#include "p4_testenv.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/registry.h"
#include "ph/gcode_rt/step.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <ph/kc/clock.h>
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
#include <ph/kc/status.h>
#include <ph/kc/units/gcode_macro.h>
#include <ph/kc/units/gcode_move.h>
#include <ph/kc/units/heaters.h>
#include <ph/kc/units/toolhead.h>
#include <ph/kc/units/webhooks.h>

namespace {

inline const std::string kGmMcu = "[mcu]\nserial: /dev/null\n";

// ---- the recording fakes of the other tracks' units ----

// WebHooks: every registration is recorded in call order, nothing is called
struct GmFakeWebHooks : ph::kc::WebHooks {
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
struct GmFakeMacro : ph::kc::PrinterGCodeMacro {
    const char* class_label() const override { return ph::kc::PrinterGCodeMacro::kLabel; }
    std::string load_template(ph::kc::Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) override {
        ph::kc::Dflt dflt;
        if (default_text) dflt = ph::kc::PyVal::str(*default_text);
        return ph::kc::as_str(config.get(option, dflt));
    }
};

struct GmFakeHeater : ph::kc::Heater {
    explicit GmFakeHeater(std::string name) : name_(std::move(name)) {}
    std::string get_name() const override { return name_; }
private:
    std::string name_;
};

// PrinterHeaters: setup_heater reads sensor_type (the first read of the real class that decides what follows) and keeps the one heater
struct GmFakeHeaters : ph::kc::PrinterHeaters {
    const char* class_label() const override { return ph::kc::PrinterHeaters::kLabel; }
    std::shared_ptr<ph::kc::Heater> setup_heater(ph::kc::Config& config, const std::string&) override {
        config.get("sensor_type");
        heater_ = std::make_shared<GmFakeHeater>(config.get_name());
        return heater_;
    }
    std::shared_ptr<ph::kc::Heater> lookup_heater(const std::string& name) override {
        if (!heater_ || heater_->get_name() != name) throw ph::kc::ConfigError("Unknown heater '" + name + "'");
        return heater_;
    }
private:
    std::shared_ptr<GmFakeHeater> heater_;
};

// the statistics and tuning_tower modules (misc) that ToolHead loads: an object with no behaviour
struct GmFakeDummyModule : ph::kc::Module {
    const char* class_label() const override { return "FakeDummyModule"; }
};

inline ph::kc::ModulePtr gm_fake_dummy_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<GmFakeDummyModule>(); }

// the object that `error_mcu` loads (PrinterMCUError): the class label only, it registers no handler
struct GmFakeErrorMcu : ph::kc::Module {
    const char* class_label() const override { return "PrinterMCUError"; }
};

inline ph::kc::ModulePtr gm_fake_error_mcu_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<GmFakeErrorMcu>(); }

// ---- the fixture ----

// The members are in TestPrinter's order (the Reactor dies before its Poller and Clock, the Printer first of all), plus the configfile object and the root Config.
// The constructor stands in for the read_config steps of the start sequence (contract 4.11): (a) the configfile object, (b) the root Config, (c) the early hooks in
// order; with `sections` also (d) a load_object per section and (e) the late hooks. An exception of a hook or a factory propagates out of the constructor.
struct GmFixture {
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

    explicit GmFixture(const std::string& cfg, bool sections = false, std::function<void(ph::kc::FactoryTable&)> extra = {})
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
    GmFakeWebHooks& webhooks() { return static_cast<GmFakeWebHooks&>(*printer->lookup_as<ph::kc::WebHooks>("webhooks")); }
    std::vector<std::string> rows() const { return rec.events.lines(); }

private:
    static std::unique_ptr<ph::kc::Printer> build_printer(GmFixture& f, const std::function<void(ph::kc::FactoryTable&)>& extra) {
        ph::kc::register_core_factories(f.table);
        ph::kc::register_mcu_factories(f.table);
        ph::kc::register_motion_factories(f.table);
        f.table.add(ph::kc::FactoryEntry{"error_mcu", ph::kc::UnitStatus::Implemented, &gm_fake_error_mcu_factory, nullptr, "FakeErrorMcu"});
        f.table.add(ph::kc::FactoryEntry{"statistics", ph::kc::UnitStatus::Implemented, &gm_fake_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add(ph::kc::FactoryEntry{"tuning_tower", ph::kc::UnitStatus::Implemented, &gm_fake_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add_construction_hook("webhooks", 20, [](ph::kc::Printer& p) {
            p.add_object("webhooks", std::make_shared<GmFakeWebHooks>(), ph::kc::lbl::AddEarlyPrinterObjects);
        });
        if (extra) extra(f.table);
        ph::kc::StartArgs args;
        args.dictionary_json[""] = ph::kc::testdata::kSkr2DictJson;
        args.dictionary_json["rpi"] = ph::kc::testdata::kSkr2DictJson;   // a stand-in: a config with [mcu rpi] can identify and connect (no motion test reads an rpi constant)
        auto printer = std::make_unique<ph::kc::Printer>(f.reactor, f.env, f.table, f.rec, std::move(args), f.loaded);
        printer->registry().set("heaters", std::make_shared<GmFakeHeaters>());
        printer->registry().set("gcode_macro", std::make_shared<GmFakeMacro>());
        return printer;
    }
    static std::shared_ptr<ph::kc::ConfigFileObject> make_configfile(GmFixture& f) {
        auto cf = std::make_shared<ph::kc::ConfigFileObject>(*f.printer, f.loaded);
        f.printer->registry().set("configfile", cf);
        return cf;
    }
};

// the E rows after the snapshot n0 = f.rows().size()
inline std::vector<std::string> gm_delta(const GmFixture& f, size_t n0) {
    std::vector<std::string> all = f.rows();
    return std::vector<std::string>(all.begin() + static_cast<std::ptrdiff_t>(std::min(n0, all.size())), all.end());
}

// ---- the gcm doubles ----

// A recording move transform: get_position logs "<name>.get_position" and returns pos; move logs "<name>.move", then throws CommandError(throw_text) when
// throw_text is non-empty (nothing recorded), else records {newpos, speed}. A null log records no call.
struct GmTransform : ph::kc::MoveTransform {
    std::string name;
    std::vector<std::string>* log = nullptr;
    std::vector<double> pos;
    std::vector<std::pair<std::vector<double>, double>> moves;
    std::string throw_text;
    std::vector<double> get_position() override {
        if (log) log->push_back(name + ".get_position");
        return pos;
    }
    void move(const std::vector<double>& newpos, double speed) override {
        if (log) log->push_back(name + ".move");
        if (!throw_text.empty()) throw ph::gc::CommandError(throw_text);
        moves.emplace_back(newpos, speed);
    }
};

// the registered toolhead of a test: a ToolHead that is also a MoveTransform (the shape of the real class); it stands at pos and records every move
struct GmToolHead : ph::kc::ToolHead, ph::kc::MoveTransform {
    std::vector<double> pos{5., 6., 7., 8.};
    std::vector<std::pair<std::vector<double>, double>> moves;
    const char* class_label() const override { return ph::kc::ToolHead::kLabel; }
    void flush_step_generation() override {}
    void note_step_generation_scan_time(double, double) override {}
    double get_last_move_time() override { return 0.; }
    void register_lookahead_callback(std::function<void(double)>) override {}
    void register_step_generator(std::function<void(double)>) override {}
    std::vector<double> get_position() override { return pos; }
    void move(const std::vector<double>& newpos, double speed) override { moves.emplace_back(newpos, speed); }
};

// A loaded gcode_move over kGmMcu. When `ready`: tr stands at pos, is the move transform, the ready table is active and klippy:ready's handler has run (so
// last_position is pos). GmRig(false) only loads the object.
struct GmRig {
    GmFixture f{kGmMcu};
    GmTransform tr;
    std::shared_ptr<ph::kc::GCodeMoveImpl> gm;

    explicit GmRig(bool ready = true, std::vector<double> pos = {0., 0., 0., 0.}) {
        ph::kc::ModulePtr m = f.printer->load_object(f.root, "gcode_move", ph::kc::Printer::OnMissing::Raise, ph::kc::lbl::PrinterReadConfig);
        gm = std::dynamic_pointer_cast<ph::kc::GCodeMoveImpl>(m);
        if (!gm) throw std::logic_error("gm: gcode_move is not a GCodeMoveImpl");
        if (!ready) return;
        tr.pos = std::move(pos);
        gm->set_move_transform(&tr);
        reg_ready();
        gm->handle_ready();
    }
    void reg_ready() { f.printer->gcode().registry().set_ready(true); }
};

// registers a GmToolHead as "toolhead"
inline std::shared_ptr<GmToolHead> gm_add_toolhead(GmRig& r) {
    auto th = std::make_shared<GmToolHead>();
    r.f.printer->add_object("toolhead", th, ph::kc::lbl::AddPrinterObjects);
    return th;
}

// One line through the dispatch of contract 4.4 without the counted line: parse, a need_ack-false command whose responses are collected, the active table,
// reparse_extended() for an extended entry, the handler (whose Step must be Done). Returns the responses; a handler's exception propagates.
inline std::vector<std::string> gm_run(GmRig& r, const std::string& line) {
    std::vector<std::string> out;
    ph::gc::ParsedLine pl = ph::gc::parse_line(line);
    ph::gc::GCodeCommand gcmd(pl.cmd, pl.origline, pl.params, false, [&out](const std::string& msg) { out.push_back(msg); });
    const ph::gc::Entry* e = r.f.printer->gcode().registry().find(gcmd.command());
    if (!e) throw std::logic_error("gm_run: no command '" + gcmd.command() + "' in the active table");
    ph::gc::Handler fn = e->fn;   // a copy, as process_commands makes it
    if (e->extended) gcmd.reparse_extended();
    ph::gc::Step st = fn(gcmd);
    if (st.kind != ph::gc::Step::Kind::Done) throw std::logic_error("gm_run: the handler of '" + line + "' did not return Step::done()");
    return out;
}

// the text() of the CommandError that gm_run throws, "" when none; any other exception propagates
inline std::string gm_err(GmRig& r, const std::string& line) {
    try { gm_run(r, line); } catch (const ph::gc::CommandError& e) { return e.text(); }
    return std::string();
}

// the what() of the std::exception that f throws, "" when none
inline std::string gm_what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

// one value of r.gm->get_status(0.) (std::logic_error when the key is absent or of another kind)
inline ph::kc::StatusVal gm_status_value(GmRig& r, const std::string& key) {
    ph::kc::StatusVal s = r.gm->get_status(0.);
    const ph::kc::StatusVal* v = s.find(key);
    if (!v) throw std::logic_error("gm: no status key '" + key + "'");
    return *v;
}
inline double gm_real(GmRig& r, const std::string& key) { return gm_status_value(r, key).as_real(); }
inline bool gm_flag(GmRig& r, const std::string& key) { return gm_status_value(r, key).as_bool(); }
// the reals of a status Coord
inline std::vector<double> gm_coord(GmRig& r, const std::string& key) {
    ph::kc::StatusVal v = gm_status_value(r, key);
    if (!v.is_coord()) throw std::logic_error("gm: status key '" + key + "' is not a Coord");
    std::vector<double> out;
    for (const ph::kc::StatusVal& item : v.items()) out.push_back(item.as_real());
    return out;
}

// within 1e-9 (values that Python derives by an inexact operation)
inline bool gm_near(double a, double b) { return std::fabs(a - b) <= 1e-9; }

}  // namespace
