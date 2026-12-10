// SPDX-License-Identifier: GPL-3.0-only
// Test helpers of the run track (contract 3.3, Changes 16 and 29): header-only, every name prefixed ru_ or Ru, every function inline and every name in an
// anonymous namespace, because all plan 3 tests link into the one kc_p4_tests (contract 3.7). No test names.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>
#include "p4_testenv.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/registry.h"
#include "ph/gcode_rt/step.h"
#include <ph/kc/gcode_object.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/toolhead.h>

namespace {

// the what() of the std::exception that f throws, "" when none
inline std::string ru_what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

// each E line reduced to <ev>|<a>|<b>: a the first present of name event cmd op msg k, b the value of owner or by (empty when absent or null); a copy of
// evs of host/test/kc/p3/test_core_gcode.cpp
inline std::vector<std::string> ru_evs(const std::vector<std::string>& rows) {
    std::vector<std::string> out;
    for (const std::string& line : rows) {
        nlohmann::json j = nlohmann::json::parse(line);
        std::string a, b;
        for (const char* k : {"name", "event", "cmd", "op", "msg", "k"}) {
            if (!j.contains(k)) continue;
            a = j[k].is_string() ? j[k].get<std::string>() : j[k].dump();
            break;
        }
        for (const char* k : {"owner", "by"}) {
            if (!j.contains(k) || j[k].is_null()) continue;
            b = j[k].get<std::string>();
            break;
        }
        out.push_back(j["ev"].get<std::string>() + "|" + a + "|" + b);
    }
    return out;
}

// each K row {"i":<i>,"g":<g>,"text":"<t>"} (the form of chan_k.cpp) reduced to <g>|<t>, the JSON escapes of <t> kept as written (a newline is the two
// characters \n); a row of any other shape is kept whole, so that the check that reads it fails and shows it
inline std::vector<std::string> ru_k(const std::vector<std::string>& rows) {
    static const std::string kG = ",\"g\":";
    static const std::string kText = ",\"text\":\"";
    std::vector<std::string> out;
    for (const std::string& row : rows) {
        const size_t g = row.find(kG);
        const size_t t = g == std::string::npos ? std::string::npos : row.find(kText, g + kG.size());
        const size_t body = t == std::string::npos ? 0 : t + kText.size();
        if (row.rfind("{\"i\":", 0) != 0 || t == std::string::npos || row.size() < body + 2 || row.compare(row.size() - 2, 2, "\"}") != 0) {
            out.push_back(row);
            continue;
        }
        out.push_back(row.substr(g + kG.size(), t - g - kG.size()) + "|" + row.substr(body, row.size() - 2 - body));
    }
    return out;
}

// the GCodeCommand of one source line as the dispatcher builds it: parse_line, an empty respond callback, and reparse_extended() when the name is not a
// traditional G-code (gcode.py:191-208 and the register_command wrapper of gcode.py:134-140)
inline ph::gc::GCodeCommand ru_cmd(const std::string& line, bool need_ack = false) {
    ph::gc::ParsedLine p = ph::gc::parse_line(line);
    ph::gc::GCodeCommand g(p.cmd, p.origline, p.params, need_ack, {});
    if (!ph::gc::CommandRegistry::is_traditional(g.command())) g.reparse_extended();
    return g;
}

// a handler that counts into *counter (when given) and is done at once
inline ph::gc::Handler ru_nop(int* counter = nullptr) {
    return [counter](ph::gc::GCodeCommand&) { if (counter) ++*counter; return ph::gc::Step::done(); };
}

// A ToolHead double for the loop's toolhead calls (request_restart, the EOF tail): get_last_move_time logs its name and returns lmt, dwell logs
// "dwell <d as %g>", wait_moves logs its name and keeps the K row count of that moment in k_at_wait; the other pure virtuals do nothing. The log is one
// static vector (RuFixture clears it), so that a test handler can append its own entries in call order. get_print_time and get_commanded_pos are the
// attributes toolhead.print_time and toolhead.commanded_pos that the S writer reads for pt and cpos (contract 4.3): a fresh toolhead's 0.0 and four zeros
// (toolhead.py:220, 248), not logged; without them the base's NotPortedError ends any channel-s run at its first S record.
class RuToolHead : public ph::kc::ToolHead {
public:
    explicit RuToolHead(ph::kc::Printer& printer) : printer_(printer) {}
    const char* class_label() const override { return ph::kc::ToolHead::kLabel; }   // lookup_as<ToolHead>("toolhead") checks this label
    void flush_step_generation() override {}
    void note_step_generation_scan_time(double, double) override {}
    double get_last_move_time() override { log().push_back("get_last_move_time"); return lmt; }
    void register_lookahead_callback(std::function<void(double)>) override {}
    void register_step_generator(std::function<void(double)>) override {}
    void dwell(double d) override { char b[64]; std::snprintf(b, sizeof b, "dwell %g", d); log().push_back(b); }
    void wait_moves() override { log().push_back("wait_moves"); k_at_wait = printer_.recorders().k.size(); }
    double get_print_time() const override { return 0.0; }
    std::vector<double> get_commanded_pos() const override { return {0.0, 0.0, 0.0, 0.0}; }
    static std::vector<std::string>& log() { static std::vector<std::string> v; return v; }
    double lmt = 1.5;
    size_t k_at_wait = 0;
private:
    ph::kc::Printer& printer_;
};

// A Printer in config mode (run_mode false) or run mode (true) over the inline config text: StartArgs with run_after_ready = run_mode, gcode_fd 7 (the
// VirtualPoller's feed id), read_gcode over the chunk queue of queue(), the cost per counted line charged into clock.advance and the M115 version text.
// The Feed never ends (eof_at kNever), so no EOF read ends a run before a test's timers; queue() serves only direct process_data calls. The members die in
// reverse order after the destructor body has finalized the Reactor (D22): the Printer and its dispatcher Mutex die before the Reactor, and a fiber that a
// pause parked must be unwound while that Mutex still exists.
struct RuFixture {
    TestHostEnv env;
    ph::kc::VirtualClock clock{0.0};
    ph::kc::Feed feed{0.0, {}, ph::kc::kNever};
    ph::kc::VirtualPoller poller{clock, &feed, 7};
    ph::kc::Reactor reactor{clock, poller};
    ph::kc::Recorders rec;
    ph::kc::FactoryTable table;
    std::unique_ptr<ph::kc::Printer> printer;
    std::shared_ptr<RuToolHead> head;            // the toolhead ready() added (null when one was registered already)
    std::deque<std::string> chunks;              // what read_gcode hands out, front first

    RuFixture(bool run_mode, const std::string& cfg = "", const std::function<void(ph::kc::FactoryTable&)>& rows = {}, double cost_ms = 0.0,
              std::string software_version = "?") {
        RuToolHead::log().clear();
        auto loaded = load_text(env, cfg);
        ph::kc::register_core_factories(table);
        if (rows) rows(table);
        ph::kc::StartArgs args;
        args.run_after_ready = run_mode;
        args.gcode_fd = 7;
        args.read_gcode = [this](double, uint8_t* buf, size_t cap) -> size_t {   // the front chunk, at most cap bytes (the rest stays in front); 0 when empty
            if (chunks.empty()) return 0;
            std::string& front = chunks.front();
            const size_t n = std::min(cap, front.size());
            std::memcpy(buf, front.data(), n);
            if (n == front.size()) chunks.pop_front(); else front.erase(0, n);
            return n;
        };
        args.cost_per_command_ms = cost_ms;
        args.charge_clock = [this](double s) { clock.advance(s); };
        args.software_version = std::move(software_version);
        printer = std::make_unique<ph::kc::Printer>(reactor, env, table, rec, std::move(args), loaded);
    }
    ~RuFixture() { reactor.finalize(); }
    RuFixture(const RuFixture&) = delete;
    RuFixture& operator=(const RuFixture&) = delete;

    void queue(std::string chunk) { chunks.push_back(std::move(chunk)); }
    // adds a RuToolHead as "toolhead" when none is registered, then sends klippy:ready
    void ready() {
        if (!printer->registry().contains("toolhead")) {
            head = std::make_shared<RuToolHead>(*printer);
            printer->registry().add("toolhead", head);
        }
        printer->send_event("klippy:ready");
    }
    ph::kc::GCodeDispatch& g() { return printer->gcode(); }
    ph::kc::GCodeIo& io() { return *printer->lookup_as<ph::kc::GCodeIo>("gcode_io"); }
    std::vector<std::string> k() const { return ru_k(rec.k.lines()); }
    void cmd(const std::string& name, ph::gc::Handler handler) { g().register_command(name, "Ru.cmd", std::move(handler)); }
};

// The text of host/test/kc/configs/bare1.kcfg with its comments dropped (as kHmBare of hom): a complete config with its own [mcu] section, for P4Run over
// full_factory_table().
inline constexpr const char kRuBare[] = R"RU([printer]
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
)RU";

struct RuHeadUnit : ph::kc::Module {
    const char* class_label() const override { return "RuHeadUnit"; }
};

// the factory of [ru_head]: a RuToolHead as toolhead, and three commands: T_NOP is done at once, T_BAD throws ph::gc::CommandError("boom"), T_PAUSE pauses
// its fiber for 1 s of virtual time (reactor().pause(monotonic() + 1.0)) and is then done
inline ph::kc::ModulePtr ru_make_head(ph::kc::Printer& p, ph::kc::Config&) {
    p.add_object("toolhead", std::make_shared<RuToolHead>(p), "Ru.head");
    ph::kc::Printer* pp = &p;
    p.gcode().register_command("T_NOP", "Ru.head", ru_nop());
    p.gcode().register_command("T_BAD", "Ru.head", [](ph::gc::GCodeCommand&) -> ph::gc::Step { throw ph::gc::CommandError("boom"); });
    p.gcode().register_command("T_PAUSE", "Ru.head", [pp](ph::gc::GCodeCommand&) {
        pp->reactor().pause(pp->reactor().monotonic() + 1.0);
        return ph::gc::Step::done();
    });
    return std::make_shared<RuHeadUnit>();
}

// the rows of the run track's P4Run tests: ru_head (P4Run(cfg, gcode, channels, ru_add_rows) adds them to register_core_factories)
inline void ru_add_rows(ph::kc::FactoryTable& t) { t.add({"ru_head", ph::kc::UnitStatus::Implemented, ru_make_head, nullptr, "RuHead"}); }

}  // namespace
