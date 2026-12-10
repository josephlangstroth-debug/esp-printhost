// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the msh track (contract 3.1, 3.7 and Changes 29, 102, 111; B.3): MsFixture (a copy of plan 2's MotionFixture with its recording fakes, renamed:
// motion_testenv.h belongs to kc_p3_tests and is never included), the configs of the mesh family (bare_mesh of contract 6.1 as inline text, the stored
// profiles, the autosave block), the mesh constants and builders (ms_mesh: a built ZMesh, B.4), the fakes that stand for ToolHead, GCodeMove and TuningTower until the merges (MsChain, MsRig),
// the command helpers (ms_run, ms_command), the K reader and the yield counter.
// Header-only, no test names. Every type sits in an anonymous namespace and every free function is inline: all plan 3 tests link into the one kc_p4_tests
// (contract 3.7). Every name is prefixed Ms, ms_ or kMs.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <initializer_list>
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
#include "ph/gcode_rt/step.h"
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
#include <ph/kc/pyval.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/gcode_macro.h>
#include <ph/kc/units/gcode_move.h>
#include <ph/kc/units/heaters.h>
#include <ph/kc/units/toolhead.h>
#include <ph/kc/units/tuning_tower.h>
#include <ph/kc/units/webhooks.h>
#include "../../../src/kc/motion/bed_mesh_impl.h"
#include "../../../src/kc/motion/exclude_object_impl.h"
#include "../../../src/kc/motion/probe_impl.h"
#include "../../../src/kc/motion/skew_impl.h"

namespace {

// ---- config constants: the bare1.kcfg text of [mcu] (serial unused), [printer], the three steppers and [extruder] (contract 6.1) ----

inline const std::string kMsMcu = "[mcu]\nserial: /dev/null\n";

inline const std::string kMsPrinter = "[printer]\nkinematics: cartesian\nmax_velocity: 300\nmax_accel: 3000\nmax_z_velocity: 25\nmax_z_accel: 200\n";

inline const std::string kMsStepperX =
    "[stepper_x]\nstep_pin: PE2\ndir_pin: PE3\nenable_pin: !PE4\nmicrosteps: 16\nrotation_distance: 40\nendstop_pin: ^PA0\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 200\nhoming_speed: 50\n";

inline const std::string kMsStepperY =
    "[stepper_y]\nstep_pin: PE5\ndir_pin: PE6\nenable_pin: !PE7\nmicrosteps: 16\nrotation_distance: 40\nendstop_pin: ^PA1\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 200\nhoming_speed: 50\n";

inline const std::string kMsStepperZ =
    "[stepper_z]\nstep_pin: PD4\ndir_pin: PD5\nenable_pin: !PD6\nmicrosteps: 16\nrotation_distance: 8\nendstop_pin: ^PA2\nposition_endstop: 0\nposition_min: 0\n"
    "position_max: 200\nhoming_speed: 10\n";

inline const std::string kMsExtruder =
    "[extruder]\nstep_pin: PD7\ndir_pin: PD8\nenable_pin: !PD9\nmicrosteps: 16\nrotation_distance: 22.6\nnozzle_diameter: 0.4\nfilament_diameter: 1.75\n"
    "heater_pin: PB0\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PC0\ncontrol: watermark\nmin_temp: 0\nmax_temp: 260\nmin_extrude_temp: 0\n"
    "pressure_advance: 0.05\n";

// the [probe] of bare_mesh.kcfg (contract 6.1)
inline const std::string kMsProbe = "[probe]\npin: ^PA3\nx_offset: -20\ny_offset: -10\nz_offset: 1.2\nspeed: 15\nlift_speed: 50\n";

// the body of the [bed_mesh] of bare_mesh.kcfg (contract 6.1)
inline const std::string kMsBedMeshDefault = "speed: 200\nhorizontal_move_z: 5\nmesh_min: 20, 20\nmesh_max: 180, 180\nprobe_count: 5, 5\n";

// bare_mesh.kcfg with another [bed_mesh] body, then `extra`
inline std::string ms_cfg(const std::string& bed_mesh_body = kMsBedMeshDefault, const std::string& extra = "") {
    return kMsMcu + kMsPrinter + kMsStepperX + kMsStepperY + kMsStepperZ + kMsExtruder + kMsProbe + "[bed_mesh]\n" + bed_mesh_body + "[skew_correction]\n" +
           "[exclude_object]\n" + extra;
}

// ---- mesh constants (the types are B.4's MeshParamList and Matrix of bed_mesh_impl.h) ----

inline const std::vector<std::vector<double>> kMsM4 = {
    {0.01, 0.02, 0.035, 0.05}, {0.015, 0.022, 0.04, 0.061}, {0.005, 0.018, 0.033, 0.047}, {-0.01, 0.0, 0.021, 0.039}};
inline const std::vector<std::vector<double>> kMsM3 = {{0.01, 0.02, 0.035}, {0.015, 0.022, 0.04}, {0.005, 0.018, 0.033}};

// the mesh parameters in the key order x_count y_count mesh_x_pps mesh_y_pps algo tension min_x max_x min_y max_y; one pps for both axes, tension 0.2
inline std::vector<std::pair<std::string, ph::kc::PyVal>> ms_params(int x_count, int y_count, int pps, const std::string& algo, double min_x, double max_x,
                                                                     double min_y, double max_y) {
    using ph::kc::PyVal;
    return {{"x_count", PyVal::integer(x_count)}, {"y_count", PyVal::integer(y_count)}, {"mesh_x_pps", PyVal::integer(pps)}, {"mesh_y_pps", PyVal::integer(pps)},
            {"algo", PyVal::str(algo)},       {"tension", PyVal::real(0.2)},          {"min_x", PyVal::real(min_x)},        {"max_x", PyVal::real(max_x)},
            {"min_y", PyVal::real(min_y)},    {"max_y", PyVal::real(max_y)}};
}

inline const std::vector<std::pair<std::string, ph::kc::PyVal>> kMsParams4 = ms_params(4, 4, 2, "bicubic", 20., 140., 20., 110.);
inline const std::vector<std::pair<std::string, ph::kc::PyVal>> kMsParamsL3 = ms_params(3, 3, 2, "lagrange", 20., 140., 20., 100.);
inline const std::vector<std::pair<std::string, ph::kc::PyVal>> kMsParamsD4 = ms_params(4, 4, 0, "direct", 20., 140., 20., 110.);

// rows x cols, entry 0.125 * (i + j)
inline std::vector<std::vector<double>> ms_ramp(int rows, int cols) {
    std::vector<std::vector<double>> m;
    for (int i = 0; i < rows; i++) {
        std::vector<double> row;
        for (int j = 0; j < cols; j++) row.push_back(0.125 * static_cast<double>(i + j));
        m.push_back(row);
    }
    return m;
}

// n probe results {0., 0., z0 + 0.125 * i}
inline std::vector<std::vector<double>> ms_positions(int n, double z0) {
    std::vector<std::vector<double>> out;
    for (int i = 0; i < n; i++) out.push_back({0., 0., z0 + 0.125 * static_cast<double>(i)});
    return out;
}

// true when both lists have the same length and every element the same bits
inline bool ms_bits_eq(const std::vector<double>& got, std::initializer_list<double> want) {
    if (got.size() != want.size()) return false;
    size_t i = 0;
    for (double w : want) {
        uint64_t a = 0, b = 0;
        std::memcpy(&a, &got[i], sizeof a);
        std::memcpy(&b, &w, sizeof b);
        if (a != b) return false;
        i++;
    }
    return true;
}

// a ZMesh over params, built from matrix (B.4); yield is its yield function (none: no yield is counted)
inline std::shared_ptr<ph::kc::ZMesh> ms_mesh(const ph::kc::MeshParamList& params, const ph::kc::Matrix& matrix, const std::string& name = "t",
                                              ph::kc::ZMesh::Yield yield = {}) {
    auto z = std::make_shared<ph::kc::ZMesh>(params, name, std::move(yield));
    z->build_mesh(matrix);
    return z;
}

// ---- stored profiles and the autosave block ----

// a stored mesh profile as BedMeshProfileManager.save_profile writes it (K/extras/bed_mesh.py:1741-1751): the points of kMsM3 as indented "%.6f" rows
inline const std::string kMsStoredProfile = [] {
    std::string points;
    for (const std::vector<double>& row : kMsM3) {
        points += "\n  ";
        for (size_t j = 0; j < row.size(); j++) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.6f", row[j]);
            points += (j == 0 ? "" : ", ") + std::string(buf);
        }
    }
    return "[bed_mesh prof1]\nversion: 1\npoints:" + points +
           "\nx_count: 3\ny_count: 3\nmesh_x_pps: 2\nmesh_y_pps: 2\nalgo: lagrange\ntension: 0.2\nmin_x: 20.0\nmax_x: 140.0\nmin_y: 20.0\nmax_y: 100.0\n";
}();

// two stored skew profiles
inline const std::string kMsSkewProfiles =
    "[skew_correction p1]\nxy_skew: 0.0021223946974441455\nxz_skew: 0\nyz_skew: 0\n[skew_correction p2]\nxy_skew: 0.0625\nxz_skew: 0.03125\nyz_skew: 0.015625\n";

// AUTOSAVE_HEADER of K/configfile.py:238-241
inline const std::string kMsAutosaveHeader =
    "\n#*# <---------------------- SAVE_CONFIG ---------------------->\n#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n";

// the header, then every line of `text` prefixed "#*# " (an empty line becomes "#*#"); a final line end adds no line
inline std::string ms_autosave(const std::string& text) {
    std::string out = kMsAutosaveHeader;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(start, end - start);
        out += line.empty() ? std::string("#*#\n") : "#*# " + line + "\n";
        start = end + 1;
    }
    return out;
}

// ms_cfg followed by the AUTOSAVE BLOCK of `saved_text`: the one place where ConfigFileObject::remove_section acts on a section the file already holds
// (contract 4.9, Changes 26); the merged config still contains those sections, so ProfileManager reads them as stored profiles
inline std::string ms_cfg_saved(const std::string& bed_mesh_body, const std::string& saved_text, const std::string& extra = "") {
    return ms_cfg(bed_mesh_body, extra) + ms_autosave(saved_text);
}

// ---- helpers of the MotionFixture copy ----

// the what() of the std::exception that f throws, "" when none
inline std::string ms_what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

// a JSON member as text: a string as it is, any other present non-null value as its JSON text, "" when absent or null
inline std::string ms_member_text(const nlohmann::json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) return std::string();
    return it->is_string() ? it->get<std::string>() : it->dump();
}

// Each E row reduced to "<ev>|<a>|<b>": a is the first present of name, event, cmd, op, msg, k; b is the value of owner or by, empty when absent or null.
inline std::vector<std::string> ms_evs(const std::vector<std::string>& rows) {
    std::vector<std::string> out;
    for (const std::string& row : rows) {
        nlohmann::json j = nlohmann::json::parse(row);
        std::string a, b;
        for (const char* key : {"name", "event", "cmd", "op", "msg", "k"}) {
            a = ms_member_text(j, key);
            if (!a.empty()) break;
        }
        for (const char* key : {"owner", "by"}) {
            b = ms_member_text(j, key);
            if (!b.empty()) break;
        }
        out.push_back(ms_member_text(j, "ev") + "|" + a + "|" + b);
    }
    return out;
}

// ---- the recording fakes of the other tracks' units (the MotionFixture copy) ----

// WebHooks: every registration is recorded in call order, nothing is called
struct MsWebHooks : ph::kc::WebHooks {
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
struct MsMacro : ph::kc::PrinterGCodeMacro {
    const char* class_label() const override { return ph::kc::PrinterGCodeMacro::kLabel; }
    std::string load_template(ph::kc::Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) override {
        ph::kc::Dflt dflt;
        if (default_text) dflt = ph::kc::PyVal::str(*default_text);
        return ph::kc::as_str(config.get(option, dflt));
    }
};

struct MsHeater : ph::kc::Heater {
    explicit MsHeater(std::string name) : name_(std::move(name)) {}
    std::string get_name() const override { return name_; }
private:
    std::string name_;
};

// PrinterHeaters: setup_heater reads sensor_type (the first read of the real class that decides what follows) and keeps the one heater
struct MsHeaters : ph::kc::PrinterHeaters {
    const char* class_label() const override { return ph::kc::PrinterHeaters::kLabel; }
    std::shared_ptr<ph::kc::Heater> setup_heater(ph::kc::Config& config, const std::string&) override {
        config.get("sensor_type");
        heater_ = std::make_shared<MsHeater>(config.get_name());
        return heater_;
    }
    std::shared_ptr<ph::kc::Heater> lookup_heater(const std::string& name) override {
        if (!heater_ || heater_->get_name() != name) throw ph::kc::ConfigError("Unknown heater '" + name + "'");
        return heater_;
    }
private:
    std::shared_ptr<MsHeater> heater_;
};

// the statistics and tuning_tower modules (misc) that ToolHead loads: an object with no behaviour
struct MsDummyModule : ph::kc::Module {
    const char* class_label() const override { return "FakeDummyModule"; }
};

inline ph::kc::ModulePtr ms_dummy_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<MsDummyModule>(); }

// the object that `error_mcu` loads (PrinterMCUError): the class label only, it registers no handler
struct MsErrorMcu : ph::kc::Module {
    const char* class_label() const override { return "PrinterMCUError"; }
};

inline ph::kc::ModulePtr ms_error_mcu_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<MsErrorMcu>(); }

// ---- the fixture (the MotionFixture copy) ----

// The members are in TestPrinter's order (the Reactor dies before its Poller and Clock, the Printer first of all), plus the configfile object and the root Config.
// The constructor stands in for the read_config steps of the start sequence (contract 4.11): (a) the configfile object, (b) the root Config, (c) the early hooks in
// order; with `sections` also (d) a load_object per section and (e) the late hooks. An exception of a hook or a factory propagates out of the constructor.
struct MsFixture {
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

    explicit MsFixture(const std::string& cfg, bool sections = false, std::function<void(ph::kc::FactoryTable&)> extra = {})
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
    MsWebHooks& webhooks() { return static_cast<MsWebHooks&>(*printer->lookup_as<ph::kc::WebHooks>("webhooks")); }
    std::vector<std::string> rows() const { return rec.events.lines(); }

private:
    static std::unique_ptr<ph::kc::Printer> build_printer(MsFixture& f, const std::function<void(ph::kc::FactoryTable&)>& extra) {
        ph::kc::register_core_factories(f.table);
        ph::kc::register_mcu_factories(f.table);
        ph::kc::register_motion_factories(f.table);
        f.table.add(ph::kc::FactoryEntry{"error_mcu", ph::kc::UnitStatus::Implemented, &ms_error_mcu_factory, nullptr, "FakeErrorMcu"});
        f.table.add(ph::kc::FactoryEntry{"statistics", ph::kc::UnitStatus::Implemented, &ms_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add(ph::kc::FactoryEntry{"tuning_tower", ph::kc::UnitStatus::Implemented, &ms_dummy_factory, nullptr, "FakeDummyModule"});
        f.table.add_construction_hook("webhooks", 20, [](ph::kc::Printer& p) {
            p.add_object("webhooks", std::make_shared<MsWebHooks>(), ph::kc::lbl::AddEarlyPrinterObjects);
        });
        if (extra) extra(f.table);
        ph::kc::StartArgs args;
        args.dictionary_json[""] = ph::kc::testdata::kSkr2DictJson;
        args.dictionary_json["rpi"] = ph::kc::testdata::kSkr2DictJson;   // a stand-in: a config with [mcu rpi] can identify and connect (no motion test reads an rpi constant)
        auto printer = std::make_unique<ph::kc::Printer>(f.reactor, f.env, f.table, f.rec, std::move(args), f.loaded);
        printer->registry().set("heaters", std::make_shared<MsHeaters>());
        printer->registry().set("gcode_macro", std::make_shared<MsMacro>());
        return printer;
    }
    static std::shared_ptr<ph::kc::ConfigFileObject> make_configfile(MsFixture& f) {
        auto cf = std::make_shared<ph::kc::ConfigFileObject>(*f.printer, f.loaded);
        f.printer->registry().set("configfile", cf);
        return cf;
    }
};

// the E rows after the snapshot n0 = f.rows().size()
inline std::vector<std::string> ms_delta(const MsFixture& f, size_t n0) {
    std::vector<std::string> all = f.rows();
    return std::vector<std::string>(all.begin() + static_cast<std::ptrdiff_t>(std::min(n0, all.size())), all.end());
}

// true when some E row contains `substr`
inline bool ms_has_row(const MsFixture& f, const std::string& substr) {
    for (const std::string& row : f.rows())
        if (row.find(substr) != std::string::npos) return true;
    return false;
}

// the tracker items of one section as "<option>=<repr>", in access order
inline std::vector<std::string> ms_acc(MsFixture& f, const std::string& section) {
    std::vector<std::string> out;
    for (const auto& item : f.cf->tracker().items())
        if (item.first.first == section) out.push_back(item.first.second + "=" + item.second.repr());
    return out;
}

// every tracker item as "<section>.<option>=<repr>", in access order
inline std::vector<std::string> ms_acc_flat(MsFixture& f) {
    std::vector<std::string> out;
    for (const auto& item : f.cf->tracker().items()) out.push_back(item.first.first + "." + item.first.second + "=" + item.second.repr());
    return out;
}

// the index of the first record of m's sink whose phase is C and whose bytes are `text` encoded with m's dictionary; -1 when there is none
inline int ms_sent_index(ph::kc::McuModel& m, const std::string& text) {
    std::vector<uint8_t> want;
    std::string err;
    ph::kc::CommandEncoder enc(m.dictionary());
    if (!enc.create_command(text, want, &err)) return -1;
    const auto& recs = m.sink().records();
    for (size_t i = 0; i < recs.size(); i++)
        if (recs[i].phase == 'C' && recs[i].msg.bytes == want) return static_cast<int>(i);
    return -1;
}

// the `text` of every K row from row n0 on (n0 = f.rec.k.size() before the step), JSON escapes undone
inline std::vector<std::string> ms_k(MsFixture& f, size_t n0) {
    std::vector<std::string> rows = f.rec.k.lines(), out;
    for (size_t i = n0; i < rows.size(); i++) out.push_back(nlohmann::json::parse(rows[i]).at("text").get<std::string>());
    return out;
}

// ---- the fakes of the chain (ToolHead, GCodeMove, TuningTower) until the merges ----

// the toolhead: also the first move transform. move records (newpos, speed) and takes newpos as the position; every other ToolHead function does nothing
struct MsToolHead : ph::kc::ToolHead, ph::kc::MoveTransform {
    std::vector<double> pos{0., 0., 0., 0.};
    std::vector<std::pair<std::vector<double>, double>> moves;
    std::string extruder = "extruder";
    const char* class_label() const override { return ph::kc::ToolHead::kLabel; }
    void flush_step_generation() override {}
    void note_step_generation_scan_time(double, double) override {}
    double get_last_move_time() override { return 0.; }
    void register_lookahead_callback(std::function<void(double)>) override {}
    void register_step_generator(std::function<void(double)>) override {}
    void dwell(double) override {}
    void wait_moves() override {}
    std::vector<double> get_position() override { return pos; }
    void set_position(const std::vector<double>&, const std::vector<int>&) override {}
    void manual_move(const std::vector<std::optional<double>>&, double) override {}
    void drip_move(const std::vector<double>&, double, std::shared_ptr<ph::kc::Completion>) override {}
    void note_mcu_movequeue_activity(double, bool) override {}
    BusyInfo check_busy(double) override { return BusyInfo{0., 0., true}; }
    double get_print_time() const override { return 0.; }
    std::vector<double> get_commanded_pos() const override { return pos; }
    std::string get_extruder_name() override { return extruder; }
    void move(const std::vector<double>& newpos, double speed) override {
        moves.emplace_back(newpos, speed);
        pos = newpos;
    }
};

// gcode_move: set_move_transform counts, records its arguments and returns the transform installed before (MsChain starts it at the MsToolHead)
struct MsGCodeMove : ph::kc::GCodeMove {
    const char* class_label() const override { return kLabel; }
    ph::kc::MoveTransform* set_move_transform(ph::kc::MoveTransform* transform, bool force = false) override {
        calls++;
        last = transform;
        last_force = force;
        ph::kc::MoveTransform* before = current;
        current = transform;
        return before;
    }
    void reset_last_position() override { resets++; }
    ph::kc::MoveTransform* current = nullptr;   // the transform installed now
    int resets = 0;
    int calls = 0;
    ph::kc::MoveTransform* last = nullptr;
    bool last_force = false;
};

// tuning_tower: is_active answers `active`
struct MsTuningTower : ph::kc::TuningTower {
    const char* class_label() const override { return kLabel; }
    bool is_active() const override { return active; }
    bool active = false;
};

struct MsChain {
    std::shared_ptr<MsGCodeMove> gm = std::make_shared<MsGCodeMove>();
    std::shared_ptr<MsToolHead> th = std::make_shared<MsToolHead>();
    std::shared_ptr<MsTuningTower> tt = std::make_shared<MsTuningTower>();
    MsChain() { gm->current = th.get(); }
};

// The fixture over `cfg` (sections not loaded) with the chain registered as gcode_move, toolhead and tuning_tower (no E row). Each loader loads its section
// with load_object (the [mcu] is already loaded by the fixture's early hook) and, for the three units, runs handle_connect().
// The rig IS the fixture and the chain, and `f` and `c` name it: the opening statement of every msh test, `auto &f = r.f, &c = r.c;`, deduces one type for
// both declarators, which two members of different types would not give (a compile error). `f` is used as the MsFixture, `c` as the MsChain.
struct MsRig : MsFixture, MsChain {
    MsRig& f;
    MsRig& c;
    explicit MsRig(const std::string& cfg) : MsFixture(cfg), MsChain(), f(*this), c(*this) {
        printer->registry().set("gcode_move", gm);
        printer->registry().set("toolhead", th);
        printer->registry().set("tuning_tower", tt);
    }
    MsRig(const MsRig&) = delete;
    MsRig& operator=(const MsRig&) = delete;
    std::shared_ptr<ph::kc::BedMesh> bed_mesh() { return load_connected<ph::kc::BedMesh>("bed_mesh"); }
    std::shared_ptr<ph::kc::PrinterSkew> skew() { return load_connected<ph::kc::PrinterSkew>("skew_correction"); }
    std::shared_ptr<ph::kc::ExcludeObject> exclude() { return load_connected<ph::kc::ExcludeObject>("exclude_object"); }
    // as plan 2's load_probe: no connect (print_generated_points reads only probe_offsets()); without this call there is no `probe` object
    std::shared_ptr<ph::kc::PrinterProbe> probe() {
        f.printer->load_object(f.root, "probe", ph::kc::Printer::OnMissing::Raise, ph::kc::lbl::PrinterReadConfig);
        return f.printer->lookup_as<ph::kc::PrinterProbe>("probe");
    }

private:
    template <class T> std::shared_ptr<T> load_connected(const char* section) {
        f.printer->load_object(f.root, section, ph::kc::Printer::OnMissing::Raise, ph::kc::lbl::PrinterReadConfig);
        std::shared_ptr<T> unit = f.printer->lookup_as<T>(section);
        unit->handle_connect();
        return unit;
    }
};

// ---- commands ----

struct MsReply {
    std::string error;                // the text of a ph::gc::CommandError or ph::kc::CommandError; "<no such command>" when the ready table has no entry
    std::vector<std::string> out;     // the respond texts of the command
};

// One line as GCodeDispatch::process_commands runs it (contract 4.4): the ready table, parse_line, reparse_extended() for an extended entry, the handler. Any
// exception other than the two command errors propagates.
inline MsReply ms_run(MsFixture& f, const std::string& line) {
    MsReply reply;
    ph::gc::CommandRegistry& reg = f.printer->gcode().registry();
    reg.set_ready(true);
    ph::gc::ParsedLine pl = ph::gc::parse_line(line);
    ph::gc::GCodeCommand gcmd(pl.cmd, pl.origline, pl.params, false, [&reply](const std::string& msg) { reply.out.push_back(msg); });
    const ph::gc::Entry* e = reg.find(gcmd.command());
    if (e == nullptr) {
        reply.error = "<no such command>";
        return reply;
    }
    ph::gc::Handler fn = e->fn;   // copies, as the loop makes them
    const bool extended = e->extended;
    try {
        if (extended) gcmd.reparse_extended();
        ph::gc::Step st = fn(gcmd);
        if (st.kind != ph::gc::Step::Kind::Done) throw ph::kc::NotPortedError("GCodeDispatch.process_commands: Step::push", 4);
    } catch (const ph::gc::CommandError& err) {
        reply.error = err.text();
    } catch (const ph::kc::CommandError& err) {
        reply.error = err.what();
    }
    return reply;
}

// The command object of one line, as ms_run builds it: parse_line, the command (need_ack false) whose respond function appends to *out when out is set, then
// reparse_extended() when the command is not traditional G-code (gcode.py:139-140: without it every value keeps the leading '=' of the traditional split)
inline ph::gc::GCodeCommand ms_command(const std::string& line, std::vector<std::string>* out = nullptr) {
    ph::gc::ParsedLine pl = ph::gc::parse_line(line);
    ph::gc::GCodeCommand gcmd(pl.cmd, pl.origline, pl.params, false, [out](const std::string& msg) {
        if (out != nullptr) out->push_back(msg);
    });
    if (!ph::gc::is_traditional_gcode(gcmd.command())) gcmd.reparse_extended();
    return gcmd;
}

// ---- yields ----

// counts the calls of the functions fn() hands out (a ZMesh yield)
struct MsYields {
    int n = 0;
    std::function<void()> fn() { return [this] { n++; }; }
};

}  // namespace
