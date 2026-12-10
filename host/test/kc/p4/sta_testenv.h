// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the sta track (contract 3.1, 3.7, Changes 29 and 111): the config texts of the sta tests, StaRig (the io rig of plan 2's test_io_util.h over
// TestPrinter, with the mcu and io rows and the four test doubles copied under Sta names), sta_heater, sta_what and StaMisc (a TestPrinter with the misc rows and
// a GCodeMove double, copied from plan 2's test_misc_display.cpp). The plan 2 headers belong to kc_p3_tests and are copied, never included. Header-only, no test
// names; every type sits in an anonymous namespace and every free function is inline: all plan 3 tests link into the one kc_p4_tests.
#pragma once
#include <cstddef>
#include <deque>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "p4_testenv.h"
#include "../../../src/kc/io/heater.h"
#include "../../../src/kc/io/heaters.h"
#include "ph/cfg/wrapper.h"
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/force_move.h>
#include <ph/kc/units/gcode_macro.h>
#include <ph/kc/units/gcode_move.h>
#include <ph/kc/units/stepper.h>
#include <ph/kc/units/stepper_enable.h>

namespace {

// ---- the config texts ----

const std::string kStaMcu = "[mcu]\nserial: /dev/example\n";
const std::string kStaExtruder = kStaMcu +
    "[extruder]\nheater_pin: PD7\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\ncontrol: pid\npid_Kp: 22.2\npid_Ki: 1.08\npid_Kd: 114\nmin_temp: 0\nmax_temp: 270\n";
const std::string kStaBed = kStaExtruder +
    "[heater_bed]\nheater_pin: PD8\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA2\ncontrol: pid\npid_Kp: 22.2\npid_Ki: 1.08\npid_Kd: 114\nmin_temp: 0\nmax_temp: 130\n";
// kTmc of plan 2's test_io_tmc.cpp with `diag_pin: PA0` added to its [tmc2209 stepper_x] section (the virtual endstop checks of tmc.py:489-495 then pass)
const std::string kStaTmc = kStaMcu + "[stepper_x]\nmicrosteps: 64\n[stepper_y]\nmicrosteps: 64\n" +
    "[tmc2209 stepper_x]\nuart_pin: PE0\ndiag_pin: PA0\n" +
    "run_current: 0.8\ninterpolate: False\nstealthchop_threshold: 0\ndriver_TOFF: 3\ndriver_HSTRT: 0\ndriver_HEND: 3\ndriver_TBL: 1\nsense_resistor: 0.11\n" +
    "[tmc2209 stepper_y]\nuart_pin: PD3\n" +
    "run_current: 0.8\ninterpolate: False\nstealthchop_threshold: 0\ndriver_TOFF: 3\ndriver_HSTRT: 0\ndriver_HEND: 3\ndriver_TBL: 1\nsense_resistor: 0.11\n";

// ---- test doubles (test_io_util.h): each answers class_label() with the kLabel of the class it stands for ----

// the object that `error_mcu` loads (PrinterMCUError has no abstract class: its two handlers are what its constructor registers)
struct StaErrorMcu : ph::kc::Module {
    const char* class_label() const override { return "PrinterMCUError"; }
};

struct StaMacro : ph::kc::PrinterGCodeMacro {
    const char* class_label() const override { return kLabel; }
    std::string load_template(ph::kc::Config&, const std::string&, const std::optional<std::string>&) override { return std::string(); }
};

struct StaEnable : ph::kc::EnableTracking {
    bool dedicated = true;
    bool is_motor_enabled() const override { return false; }
    bool has_dedicated_enable() const override { return dedicated; }
    void register_state_callback(std::function<void(double, bool)>) override { callbacks_++; }
    size_t callbacks() const { return callbacks_; }
private:
    size_t callbacks_ = 0;
};

struct StaStepperEnable : ph::kc::PrinterStepperEnable {
    explicit StaStepperEnable(std::vector<std::string> names = {}) : names_(std::move(names)) {}
    const char* class_label() const override { return kLabel; }
    std::vector<std::string> get_steppers() const override { return names_; }
    ph::kc::EnableTracking& lookup_enable(const std::string& name) override { return enable(name); }
    StaEnable& enable(const std::string& name) {
        auto it = enables_.find(name);
        if (it == enables_.end()) it = enables_.emplace(name, std::make_unique<StaEnable>()).first;
        return *it->second;
    }
private:
    std::vector<std::string> names_;
    std::map<std::string, std::unique_ptr<StaEnable>> enables_;
};

// holds no stepper (no sta test adds one): every lookup is the unknown-stepper error
struct StaForceMove : ph::kc::ForceMove {
    const char* class_label() const override { return kLabel; }
    ph::kc::McuStepper& lookup_stepper(const std::string& name) override { throw ph::kc::ConfigError("Unknown stepper " + name); }
};

// the two handlers that PrinterMCUError's constructor registers
inline ph::kc::ModulePtr sta_error_mcu_factory(ph::kc::Printer& printer, ph::kc::Config&) {
    printer.register_event_handler("klippy:notify_mcu_shutdown", "PrinterMCUError._handle_notify_mcu_shutdown", [](const ph::kc::EventArgs&) {});
    printer.register_event_handler("klippy:notify_mcu_error", "PrinterMCUError._handle_notify_mcu_error", [](const ph::kc::EventArgs&) {});
    return std::make_shared<StaErrorMcu>();
}
inline ph::kc::ModulePtr sta_macro_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<StaMacro>(); }
inline ph::kc::ModulePtr sta_stepper_enable_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<StaStepperEnable>(); }
inline ph::kc::ModulePtr sta_force_move_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<StaForceMove>(); }

// the four rows of the objects that other tracks own and that an io unit loads (status Stub: the unit text is "TestDouble")
inline void sta_add_doubles(ph::kc::FactoryTable& t) {
    t.add(ph::kc::FactoryEntry{"error_mcu", ph::kc::UnitStatus::Stub, &sta_error_mcu_factory, nullptr, "TestDouble"});
    t.add(ph::kc::FactoryEntry{"gcode_macro", ph::kc::UnitStatus::Stub, &sta_macro_factory, nullptr, "TestDouble"});
    t.add(ph::kc::FactoryEntry{"stepper_enable", ph::kc::UnitStatus::Stub, &sta_stepper_enable_factory, nullptr, "TestDouble"});
    t.add(ph::kc::FactoryEntry{"force_move", ph::kc::UnitStatus::Stub, &sta_force_move_factory, nullptr, "TestDouble"});
}

inline void sta_add_rows(ph::kc::FactoryTable& t) {
    ph::kc::register_mcu_factories(t);
    ph::kc::register_io_factories(t);
    sta_add_doubles(t);
}

// ---- the rig (IoRig of test_io_util.h, the TestPrinter branch) ----

// A Printer with the rows of core, mcu and io and the doubles, over `cfg_text`. TestPrinter keeps no Loaded, so the rig loads the text again and builds the root
// Config over its own AccessTracker, then runs the early hooks of the table in order (`pins`, `mcu`).
struct StaRig {
private:
    // declared first, so that the Printer is destroyed after the root Config that points at it
    std::unique_ptr<TestPrinter> tp_;

public:
    explicit StaRig(const std::string& cfg_text) : tp_(std::make_unique<TestPrinter>(cfg_text, sta_add_rows)) {
        loaded = load_text(tp_->env, cfg_text);
        root = std::make_unique<ph::kc::Config>(*tp_->printer, ph::cfg::ConfigWrapper(*loaded->config, tracker, "printer"));
        for (const auto& hook : tp_->table.early_hooks()) hook.fn(*tp_->printer, *root);
    }

    ph::kc::Printer& p() { return *tp_->printer; }
    // a section of the root config; the rig keeps it, so that a test can hand it to a unit method that takes a Config&
    ph::kc::Config& sec(const std::string& section) { sections_.push_back(root->getsection(section)); return sections_.back(); }
    size_t mark() { return tp_->rec.events.size(); }
    // the E rows after `mark` without the leading {"i":<n>,
    std::vector<std::string> since(size_t mark) {
        std::vector<std::string> all = tp_->rec.events.lines(), out;
        for (size_t i = mark; i < all.size(); i++) {
            const std::string& r = all[i];
            size_t comma = r.compare(0, 5, "{\"i\":") == 0 ? r.find(',', 5) : std::string::npos;
            out.push_back(comma == std::string::npos ? r : r.substr(comma + 1));
        }
        return out;
    }

    std::shared_ptr<const ph::cfg::Loaded> loaded;
    ph::cfg::AccessTracker tracker;
    std::unique_ptr<ph::kc::Config> root;

private:
    std::deque<ph::kc::Config> sections_;
};

// loads `heaters` and sets up the heater of `section` (the extruder passes "T0", the bed "B"); the unit made the HeaterUnit, so the static cast is exact
inline std::shared_ptr<ph::kc::HeaterUnit> sta_heater(StaRig& r, const std::string& section, const std::string& gcode_id) {
    auto heaters = r.p().load_as<ph::kc::HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
    return std::static_pointer_cast<ph::kc::HeaterUnit>(heaters->setup_heater(r.sec(section), gcode_id));
}

// "<type>|<what>" of the exception that f throws, "" when none (test_misc_webhooks.cpp)
inline std::string sta_what(const std::function<void()>& f) {
    try { f(); } catch (const ph::kc::ConfigError& e) { return std::string("ConfigError|") + e.what(); }
    catch (const ph::kc::CommandError& e) { return std::string("CommandError|") + e.what(); }
    catch (const ph::kc::NotPortedError& e) { return std::string("NotPortedError|") + e.what(); }
    catch (const std::exception& e) { return std::string("other|") + e.what(); }
    return std::string();
}

// ---- the misc printer (test_misc_display.cpp) ----

// a GCodeMove that registers nothing (the real one is the motion track's)
struct StaGCodeMove : ph::kc::GCodeMove {
    const char* class_label() const override { return kLabel; }
    ph::kc::MoveTransform* set_move_transform(ph::kc::MoveTransform*, bool) override { return nullptr; }
    void reset_last_position() override {}
};

inline ph::kc::ModulePtr sta_gcode_move_factory(ph::kc::Printer&, ph::kc::Config&) { return std::make_shared<StaGCodeMove>(); }

inline void sta_misc_rows(ph::kc::FactoryTable& f) {
    ph::kc::register_misc_factories(f);
    f.add({"gcode_move", ph::kc::UnitStatus::Implemented, &sta_gcode_move_factory, nullptr, "Test"});
}

// A TestPrinter with the misc rows and the GCodeMove double, and its root Config (member `root`, declared after the base: it dies before the Printer)
struct StaMisc : TestPrinter {
    TestRoot root;
    explicit StaMisc(const std::string& printer_cfg_text) : TestPrinter(printer_cfg_text, sta_misc_rows), root(TestPrinter::root(printer_cfg_text)) {}
    ph::kc::Printer& p() { return *printer; }
    // the E rows with their {"i":<n>, prefix
    std::vector<std::string> e_rows() const { return TestPrinter::e_rows(); }
    ph::kc::ModulePtr load(const std::string& section) {
        return printer->load_object(root.cfg, section, ph::kc::Printer::OnMissing::ReturnNull, "Printer._read_config");
    }
};

}  // namespace
