// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the io track (contract 3.6, 3.9 and Changes 17 (a), 41, 48): IoRig, a Printer with the core, mcu and io rows and the early hooks run, the row
// builders and readers that the io tests share, skr2_without (a plain text edit of the skr2 dictionary) and the test doubles of the units that io consumes
// (the abstract classes of contract 4.17). Header-only, no test names. Every type sits in an anonymous namespace and every free function is inline: all tests link
// into the one kc_p3_tests, so two files with the same helper name would clash (contract 3.9), and a non-inline function of an anonymous namespace that a test
// file includes and does not use is a -Wunused-function error. The same doubles are repeated in p3_testenv.h, mcu_testenv.h and motion_testenv.h by design
// (Changes 48); no io file includes mcu_testenv.h, which would redefine FakeStepper.
#pragma once
#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "../kctest.h"
#include "../golden/skr2_dict.h"
#include "p3_testenv.h"
#include <ph/kc/clock.h>
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/feed.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/poller.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/force_move.h>
#include <ph/kc/units/gcode_macro.h>
#include <ph/kc/units/stepper.h>
#include <ph/kc/units/stepper_enable.h>
#include <ph/kc/units/toolhead.h>
#include <ph/kc/units/webhooks.h>
#include "ph/cfg/wrapper.h"

namespace {

// ---- test doubles: each answers class_label() with the kLabel of the class it stands for ----

// the object that `error_mcu` loads (PrinterMCUError has no abstract class: its two handlers are what its constructor registers)
struct FakeErrorMcu : ph::kc::Module {
    const char* class_label() const override { return "PrinterMCUError"; }
};

struct FakeMacro : ph::kc::PrinterGCodeMacro {
    const char* class_label() const override { return kLabel; }
    std::string load_template(ph::kc::Config&, const std::string&, const std::optional<std::string>&) override { return std::string(); }
};

struct FakeEnable : ph::kc::EnableTracking {
    bool dedicated = true;
    bool is_motor_enabled() const override { return false; }
    bool has_dedicated_enable() const override { return dedicated; }
    void register_state_callback(std::function<void(double, bool)>) override { callbacks_++; }
    size_t callbacks() const { return callbacks_; }
private:
    size_t callbacks_ = 0;
};

struct FakeStepperEnable : ph::kc::PrinterStepperEnable {
    explicit FakeStepperEnable(std::vector<std::string> names = {}) : names_(std::move(names)) {}
    const char* class_label() const override { return kLabel; }
    std::vector<std::string> get_steppers() const override { return names_; }
    ph::kc::EnableTracking& lookup_enable(const std::string& name) override { return enable(name); }
    FakeEnable& enable(const std::string& name) {
        auto it = enables_.find(name);
        if (it == enables_.end()) it = enables_.emplace(name, std::make_unique<FakeEnable>()).first;
        return *it->second;
    }
private:
    std::vector<std::string> names_;
    std::map<std::string, std::unique_ptr<FakeEnable>> enables_;
};

struct FakeStepper : ph::kc::McuStepper {
    FakeStepper(std::string name, ph::kc::McuModel* mcu) : name_(std::move(name)), mcu_(mcu) {}
    std::string get_name(bool short_name = false) const override {
        static const std::string prefix = "stepper_";
        return short_name && name_.compare(0, prefix.size(), prefix) == 0 ? name_.substr(prefix.size()) : name_;
    }
    ph::kc::McuModel& get_mcu() const override { return *mcu_; }
    void setup_default_pulse_duration(double pulse_duration, bool step_both_edge) override { pulse_ = pulse_duration; both_edges_ = step_both_edge; }
    std::pair<double, bool> get_pulse_duration() const override { return {0.0, true}; }
    double default_pulse() const { return pulse_; }
    bool default_both_edges() const { return both_edges_; }
private:
    std::string name_;
    ph::kc::McuModel* mcu_;
    double pulse_ = 0.0;
    bool both_edges_ = false;
};

struct FakeForceMove : ph::kc::ForceMove {
    const char* class_label() const override { return kLabel; }
    void add(std::shared_ptr<FakeStepper> stepper) { steppers_.push_back(std::move(stepper)); }
    ph::kc::McuStepper& lookup_stepper(const std::string& name) override {
        for (auto& s : steppers_) if (s->get_name() == name) return *s;
        throw ph::kc::ConfigError("Unknown stepper " + name);
    }
private:
    std::vector<std::shared_ptr<FakeStepper>> steppers_;
};

// every method throws: a test that sets one up for a unit that must not call it sees the std::logic_error
struct FakeToolHead : ph::kc::ToolHead {
    const char* class_label() const override { return kLabel; }
    void flush_step_generation() override { throw std::logic_error("FakeToolHead.flush_step_generation"); }
    void note_step_generation_scan_time(double, double) override { throw std::logic_error("FakeToolHead.note_step_generation_scan_time"); }
    double get_last_move_time() override { throw std::logic_error("FakeToolHead.get_last_move_time"); }
    void register_lookahead_callback(std::function<void(double)>) override { throw std::logic_error("FakeToolHead.register_lookahead_callback"); }
    void register_step_generator(std::function<void(double)>) override { throw std::logic_error("FakeToolHead.register_step_generator"); }
};

struct FakeWebHooks : ph::kc::WebHooks {
    const char* class_label() const override { return kLabel; }
    void register_endpoint(const std::string&, EndpointFn) override {}
    void register_mux_endpoint(const std::string& path, const std::string& key, std::optional<std::string> value, EndpointFn) override {
        calls_.push_back(path + " " + key + " " + (value ? *value : std::string("None")));
    }
    std::vector<std::string> mux_calls() const { return calls_; }
private:
    std::vector<std::string> calls_;
};

// the two handlers that PrinterMCUError's constructor registers (old c00 E rows 18-19)
inline ph::kc::ModulePtr io_error_mcu_factory(ph::kc::Printer& printer, ph::kc::Config&) {
    printer.register_event_handler("klippy:notify_mcu_shutdown", "PrinterMCUError._handle_notify_mcu_shutdown", [](const ph::kc::EventArgs&) {});
    printer.register_event_handler("klippy:notify_mcu_error", "PrinterMCUError._handle_notify_mcu_error", [](const ph::kc::EventArgs&) {});
    return std::make_shared<FakeErrorMcu>();
}
inline ph::kc::ModulePtr io_macro_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<FakeMacro>(); }
inline ph::kc::ModulePtr io_stepper_enable_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<FakeStepperEnable>(); }
inline ph::kc::ModulePtr io_force_move_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<FakeForceMove>(); }

// the four rows of the objects that other tracks own and that an io unit loads (status Stub: the unit text is "TestDouble")
inline void add_doubles(ph::kc::FactoryTable& t) {
    t.add(ph::kc::FactoryEntry{"error_mcu", ph::kc::UnitStatus::Stub, &io_error_mcu_factory, nullptr, "TestDouble"});
    t.add(ph::kc::FactoryEntry{"gcode_macro", ph::kc::UnitStatus::Stub, &io_macro_factory, nullptr, "TestDouble"});
    t.add(ph::kc::FactoryEntry{"stepper_enable", ph::kc::UnitStatus::Stub, &io_stepper_enable_factory, nullptr, "TestDouble"});
    t.add(ph::kc::FactoryEntry{"force_move", ph::kc::UnitStatus::Stub, &io_force_move_factory, nullptr, "TestDouble"});
}

inline void io_add_rows(ph::kc::FactoryTable& t) {
    ph::kc::register_mcu_factories(t);
    ph::kc::register_io_factories(t);
    add_doubles(t);
}

// ---- the rig ----

// A Printer that carries a dictionary, built in the member order of TestPrinter (the Reactor dies before its Poller and Clock, the Printer first of all):
// used when the rig is given a dictionary text, which TestPrinter's StartArgs{} cannot carry.
struct IoOwnPrinter {
    TestHostEnv env;
    ph::kc::VirtualClock clock{0.0};
    ph::kc::Feed feed{0.0, {}, ph::kc::kNever};
    ph::kc::VirtualPoller poller{clock, &feed, -1};
    ph::kc::Reactor reactor{clock, poller};
    ph::kc::Recorders rec;
    ph::kc::FactoryTable table;
    std::unique_ptr<ph::kc::Printer> printer;

    IoOwnPrinter(const std::string& cfg_text, const std::string& dict_json) {
        auto loaded = load_text(env, cfg_text);
        ph::kc::register_core_factories(table);
        io_add_rows(table);
        ph::kc::StartArgs args;
        args.dictionary_json[""] = dict_json;
        printer = std::make_unique<ph::kc::Printer>(reactor, env, table, rec, std::move(args), loaded);
    }
};

// A Printer with the rows of core, mcu and io and the doubles, over `cfg_text`. TestPrinter keeps no Loaded, so the rig loads the text again and builds the root
// Config over its own AccessTracker (the settings an io unit records are read back from it), then runs the early hooks of the table in order (`pins`, `mcu`).
// Handlers are called directly by the tests (handle_ready()): send_event would also run MCU._connect.
struct IoRig {
private:
    // declared first, so that the Printer is destroyed after the root Config that points at it
    std::unique_ptr<TestPrinter> tp_;
    std::unique_ptr<IoOwnPrinter> own_;
    TestHostEnv* env_ = nullptr;
    ph::kc::FactoryTable* table_ = nullptr;
    ph::kc::Recorders* rec_ = nullptr;
    ph::kc::Printer* printer_ = nullptr;

public:
    explicit IoRig(const std::string& cfg_text, const std::string& dict_json = "") {
        if (dict_json.empty()) {
            tp_ = std::make_unique<TestPrinter>(cfg_text, io_add_rows);
            env_ = &tp_->env;
            table_ = &tp_->table;
            rec_ = &tp_->rec;
            printer_ = tp_->printer.get();
        } else {
            own_ = std::make_unique<IoOwnPrinter>(cfg_text, dict_json);
            env_ = &own_->env;
            table_ = &own_->table;
            rec_ = &own_->rec;
            printer_ = own_->printer.get();
        }
        loaded = load_text(*env_, cfg_text);
        root = std::make_unique<ph::kc::Config>(*printer_, ph::cfg::ConfigWrapper(*loaded->config, tracker, "printer"));
        for (const auto& hook : table_->early_hooks()) hook.fn(*printer_, *root);
    }

    ph::kc::Printer& p() { return *printer_; }
    // a section of the root config; the rig keeps it, so that a test can hand it to a unit method that takes a Config&
    ph::kc::Config& sec(const std::string& section) { sections_.push_back(root->getsection(section)); return sections_.back(); }
    size_t mark() { return rec_->events.size(); }
    // the E rows after `mark` without the leading {"i":<n>,
    std::vector<std::string> since(size_t mark) {
        std::vector<std::string> all = rec_->events.lines(), out;
        for (size_t i = mark; i < all.size(); i++) {
            const std::string& r = all[i];
            size_t comma = r.compare(0, 5, "{\"i\":") == 0 ? r.find(',', 5) : std::string::npos;
            out.push_back(comma == std::string::npos ? r : r.substr(comma + 1));
        }
        return out;
    }
    // the help text of a registered command: nullopt for a command that has none (and a failed CHECK for one that is not registered)
    std::optional<std::string> help_of(const std::string& cmd) {
        p().gcode().registry().set_ready(true);
        const ph::gc::Entry* found = p().gcode().registry().find(cmd);
        CHECK(found != nullptr);
        if (!found) return std::nullopt;
        return found->help;
    }
    void identify() { p().send_event("klippy:mcu_identify"); }
    void connect() { p().events().run_loop("klippy:connect", [] { return true; }); }

    std::shared_ptr<const ph::cfg::Loaded> loaded;
    ph::cfg::AccessTracker tracker;
    std::unique_ptr<ph::kc::Config> root;

private:
    std::deque<ph::kc::Config> sections_;
};

// ---- the row tails of contract 5.3 (what since() returns) ----

inline std::string e_load(const std::string& name, const std::string& module, const std::string& by) {
    return "\"ev\":\"load_object\",\"name\":\"" + name + "\",\"module\":\"" + module + "\",\"by\":\"" + by + "\"}";
}
inline std::string e_hit(const std::string& name, const std::string& by) { return "\"ev\":\"load_hit\",\"name\":\"" + name + "\",\"by\":\"" + by + "\"}"; }
inline std::string e_add(const std::string& name, const std::string& by) { return "\"ev\":\"add_object\",\"name\":\"" + name + "\",\"by\":\"" + by + "\"}"; }
inline std::string e_handler(const std::string& event, const std::string& owner) {
    return "\"ev\":\"event_handler\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\"}";
}
inline std::string e_cmd(const std::string& cmd, const std::string& owner) {
    return "\"ev\":\"gcode_cmd\",\"op\":\"register\",\"cmd\":\"" + cmd + "\",\"owner\":\"" + owner + "\"}";
}
inline std::string e_timer(const std::string& op, const std::string& owner, const std::string& wake_hex) {
    return "\"ev\":\"timer\",\"op\":\"" + op + "\",\"owner\":\"" + owner + "\",\"wake\":{\"f\":\"" + wake_hex + "\"}}";
}

// `<option>=<repr>` for each item that the tracker holds for the section (lower case), in access order
inline std::vector<std::string> settings_of(const ph::cfg::AccessTracker& tracker, const std::string& section_lower) {
    std::vector<std::string> out;
    for (const auto& item : tracker.items())
        if (item.first.first == section_lower) out.push_back(item.first.second + "=" + item.second.repr());
    return out;
}

// the skr2 dictionary text without the entry of one message format (`"<msgformat>":<id>` and its trailing comma): a plain text edit of the compact JSON
inline std::string skr2_without(const std::string& msgformat) {
    std::string text = ph::kc::testdata::kSkr2DictJson;
    const std::string key = "\"" + msgformat + "\":";
    size_t at = text.find(key);
    CHECK(at != std::string::npos);
    if (at == std::string::npos) return text;
    size_t end = at + key.size();
    while (end < text.size() && text[end] >= '0' && text[end] <= '9') end++;
    if (end < text.size() && text[end] == ',') end++;
    else if (at > 0 && text[at - 1] == ',') at--;
    text.erase(at, end - at);
    return text;
}

}  // namespace
