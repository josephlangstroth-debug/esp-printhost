// SPDX-License-Identifier: GPL-3.0-only
// PrinterStepper, PrinterRail and LookupMultiRail (contract 6.2, N.5): K/stepper.py:237-432. Everything here runs in the config phase and is real: the reads, the
// pin lookups, the loads of the helper modules (stepper_enable, force_move, motion_report, query_endstops) and the endstop sharing. Private to host/src/kc/motion;
// tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/chelper.h>
#include <ph/kc/chips.h>
#include <ph/kc/config.h>
#include <ph/kc/printer.h>
#include "stepper_impl.h"

namespace ph::kc {

// K/stepper.py:237-257 PrinterStepper(config, units_in_radians): the reads of F2a 4.2 in order, the stepper, then register_stepper of stepper_enable, force_move and
// motion_report, each loaded with the label "PrinterStepper" (a hit when an earlier stepper loaded it)
std::shared_ptr<McuStepperImpl> load_stepper(Printer& printer, Config& config, bool units_in_radians = false);

// K/stepper.py:364-371: the namedtuple get_homing_info returns
struct HomingInfo {
    double speed;
    double position_endstop;
    double retract_speed;
    double retract_dist;
    bool positive_dir;
    double second_homing_speed;
};

// The two places where the rail meets the type of an endstop object (private dispatch): McuEndstop and the probe's endstop wrapper (N.6).
void endstop_add_stepper(PinObject& endstop, McuStepperImpl& stepper);           // endstop.add_stepper(stepper); KcError for a type it does not know
std::optional<double> endstop_position(PinObject& endstop);                      // get_position_endstop() of an endstop that has one (stepper.py:313), else nullopt

// K/stepper.py:299-418
class PrinterRail {
public:
    // the primary stepper through add_extra_stepper, then the position, range and homing reads (stepper.py:300-361)
    PrinterRail(Config& config, bool need_position_minmax = true, std::optional<double> default_position_endstop = std::nullopt, bool units_in_radians = false);
    PrinterRail(const PrinterRail&) = delete;
    PrinterRail& operator=(const PrinterRail&) = delete;

    std::string get_name() const;                                                // the primary stepper's name (stepper.py:309)
    std::pair<double, double> get_range() const;                                 // (position_min, position_max)
    HomingInfo get_homing_info() const;
    std::vector<std::shared_ptr<McuStepperImpl>> get_steppers() const;           // a copy of the list, as list(self.steppers)
    std::vector<std::pair<std::shared_ptr<PinObject>, std::string>> get_endstops() const;   // (endstop, short stepper name) pairs, a copy
    // stepper.py:373-409: the stepper of `config`, its endstop (a new one, a shared one, or the primary one) and add_stepper
    void add_extra_stepper(Config& config);
    // stepper.py:410-423
    void setup_itersolve_cartesian(char axis);
    void generate_steps(double flush_time);
    void set_trapq(chelper::Trapq* trapq);
    // ---- plan 3 (contract 4.17, mvk): the aliases of steppers[0] bound at stepper.py:309-311, and set_position (:419-421); NotPortedError("PrinterRail.<fn>", 3) stubs of T0.7 ----
    void set_position(const std::vector<double>& coord);
    double get_commanded_position() const;
    double calc_position_from_coord(const std::vector<double>& coord);

private:
    struct EndstopEntry {                                                        // stepper.py:394-396: endstop_map[pin_name]
        std::shared_ptr<PinObject> endstop;
        int invert;
        int pullup;
    };
    bool units_in_radians_;
    std::vector<std::shared_ptr<McuStepperImpl>> steppers_;
    std::vector<std::pair<std::shared_ptr<PinObject>, std::string>> endstops_;
    std::map<std::string, EndstopEntry> endstop_map_;
    double position_endstop_ = 0.;
    double position_min_ = 0.;
    double position_max_ = 0.;
    double homing_speed_ = 0.;
    double second_homing_speed_ = 0.;
    double homing_retract_speed_ = 0.;
    double homing_retract_dist_ = 0.;
    bool homing_positive_dir_ = false;
};

// K/stepper.py:424-432: the rail, then every section named <section><i> for i in 1..98 (the loop ends at the first missing one) as an extra stepper
std::shared_ptr<PrinterRail> lookup_multi_rail(Config& config, bool need_position_minmax = true, std::optional<double> default_position_endstop = std::nullopt,
                                               bool units_in_radians = false);

}  // namespace ph::kc
