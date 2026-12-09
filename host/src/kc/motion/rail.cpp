// SPDX-License-Identifier: GPL-3.0-only
// PrinterRail and LookupMultiRail (contract 6.2, N.5): K/stepper.py:299-432. See rail_impl.h.
#include "rail_impl.h"
#include "calc.h"
#include "probe_impl.h"
#include "query_endstops_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/mcu_model.h>
#include <string>
#include <vector>

namespace ph::kc {

void endstop_add_stepper(PinObject& endstop, McuStepperImpl& stepper) {
    if (auto* mcu_endstop = dynamic_cast<McuEndstop*>(&endstop)) {
        mcu_endstop->add_stepper(stepper);
        return;
    }
    if (auto* wrapper = dynamic_cast<ProbeEndstopWrapper*>(&endstop)) {
        wrapper->add_stepper(stepper);   // forwards to the endstop of the probe pin
        return;
    }
    throw KcError("PrinterRail: the endstop object of this pin type is not supported");
}

std::optional<double> endstop_position(PinObject& endstop) {
    if (dynamic_cast<McuEndstop*>(&endstop)) return std::nullopt;   // MCU_endstop has no get_position_endstop
    if (auto* wrapper = dynamic_cast<ProbeEndstopWrapper*>(&endstop)) return wrapper->get_position_endstop();   // the probe's z_offset
    throw KcError("PrinterRail: the endstop object of this pin type is not supported");
}

// K/stepper.py:300-361
PrinterRail::PrinterRail(Config& config, bool need_position_minmax, std::optional<double> default_position_endstop, bool units_in_radians)
    : units_in_radians_(units_in_radians) {
    add_extra_stepper(config);
    // primary endstop position (stepper.py:313-320)
    if (std::optional<double> endstop_pos = endstop_position(*endstops_[0].first)) {
        position_endstop_ = *endstop_pos;
    } else if (!default_position_endstop) {
        position_endstop_ = as_real(config.getfloat("position_endstop"));
    } else {
        position_endstop_ = as_real(config.getfloat("position_endstop", Dflt(PyVal::real(*default_position_endstop))));
    }
    // axis range (stepper.py:322-328)
    if (need_position_minmax) {
        position_min_ = as_real(config.getfloat("position_min", Dflt(PyVal::real(0.))));
        position_max_ = as_real(config.getfloat("position_max", std::nullopt, {}, {}, PyNum::real(position_min_)));
    } else {
        position_min_ = 0.;
        position_max_ = position_endstop_;
    }
    if (position_endstop_ < position_min_ || position_endstop_ > position_max_)
        throw ConfigError("position_endstop in section '" + config.get_name() + "' must be between position_min and position_max");
    // homing mechanics (stepper.py:335-361)
    homing_speed_ = as_real(config.getfloat("homing_speed", Dflt(PyVal::real(5.0)), {}, {}, PyNum::real(0.)));
    second_homing_speed_ = as_real(config.getfloat("second_homing_speed", Dflt(PyVal::real(homing_speed_ / 2.)), {}, {}, PyNum::real(0.)));
    homing_retract_speed_ = as_real(config.getfloat("homing_retract_speed", Dflt(PyVal::real(homing_speed_)), {}, {}, PyNum::real(0.)));
    homing_retract_dist_ = as_real(config.getfloat("homing_retract_dist", Dflt(PyVal::real(5.)), PyNum::real(0.)));
    const PyVal positive_dir = config.getboolean("homing_positive_dir", Dflt(PyVal::none()));
    if (is_none(positive_dir)) {
        homing_positive_dir_ = mcalc::infer_homing_positive_dir(config.get_name(), position_endstop_, position_min_, position_max_);
        config.getboolean("homing_positive_dir", Dflt(PyVal::boolean(homing_positive_dir_)));   // records the inferred value
    } else {
        homing_positive_dir_ = as_bool(positive_dir);
        mcalc::check_homing_positive_dir(config.get_name(), homing_positive_dir_, position_endstop_, position_min_, position_max_);
    }
}

std::string PrinterRail::get_name() const { return steppers_.front()->get_name(); }

std::pair<double, double> PrinterRail::get_range() const { return {position_min_, position_max_}; }

HomingInfo PrinterRail::get_homing_info() const {
    return HomingInfo{homing_speed_, position_endstop_, homing_retract_speed_, homing_retract_dist_, homing_positive_dir_, second_homing_speed_};
}

std::vector<std::shared_ptr<McuStepperImpl>> PrinterRail::get_steppers() const { return steppers_; }

std::vector<std::pair<std::shared_ptr<PinObject>, std::string>> PrinterRail::get_endstops() const { return endstops_; }

// K/stepper.py:373-409
void PrinterRail::add_extra_stepper(Config& config) {
    Printer& printer = config.get_printer();
    std::shared_ptr<McuStepperImpl> stepper = load_stepper(printer, config, units_in_radians_);
    steppers_.push_back(stepper);
    if (!endstops_.empty() && is_none(config.get("endstop_pin", Dflt(PyVal::none())))) {
        // no endstop defined: use the primary endstop
        endstop_add_stepper(*endstops_[0].first, *stepper);
        return;
    }
    const std::string endstop_pin = as_str(config.get("endstop_pin"));
    ChipRegistry& ppins = printer.pins();
    const KcPinParams pin_params = ppins.parse_pin(endstop_pin, true, true);
    // normalize the pin name
    const std::string pin_name = pin_params.p.chip_name + ":" + pin_params.p.pin;
    std::shared_ptr<PinObject> mcu_endstop;
    auto found = endstop_map_.find(pin_name);
    if (found == endstop_map_.end()) {
        // new endstop, register it
        mcu_endstop = ppins.setup_pin("endstop", endstop_pin);
        endstop_map_[pin_name] = EndstopEntry{mcu_endstop, pin_params.p.invert, pin_params.p.pullup};
        const std::string name = stepper->get_name(true);
        endstops_.emplace_back(mcu_endstop, name);
        printer.load_as<QueryEndstops>(config, "query_endstops", lbl::PrinterRailAddExtraStepper)->register_endstop(mcu_endstop, name);
    } else {
        mcu_endstop = found->second.endstop;
        if (pin_params.p.invert != found->second.invert || pin_params.p.pullup != found->second.pullup)
            throw StepperError("Pinter rail " + get_name() + " shared endstop pin " + pin_name + " must specify the same pullup/invert settings");
    }
    endstop_add_stepper(*mcu_endstop, *stepper);
}

// K/stepper.py:410-412 with setup_itersolve(cartesian_stepper_alloc, axis)
void PrinterRail::setup_itersolve_cartesian(char axis) {
    for (const auto& stepper : steppers_) stepper->setup_itersolve_cartesian(axis);
}

// K/stepper.py:413-415
void PrinterRail::generate_steps(double flush_time) {
    for (const auto& stepper : steppers_) stepper->generate_steps(flush_time);
}

// K/stepper.py:416-418
void PrinterRail::set_trapq(chelper::Trapq* trapq) {
    for (const auto& stepper : steppers_) stepper->set_trapq(trapq);
}

// K/stepper.py:424-432
std::shared_ptr<PrinterRail> lookup_multi_rail(Config& config, bool need_position_minmax, std::optional<double> default_position_endstop, bool units_in_radians) {
    auto rail = std::make_shared<PrinterRail>(config, need_position_minmax, default_position_endstop, units_in_radians);
    for (int i = 1; i < 99; i++) {
        const std::string name = config.get_name() + std::to_string(i);
        if (!config.has_section(name)) break;
        Config extra = config.getsection(name);
        rail->add_extra_stepper(extra);
    }
    return rail;
}

// ---- plan 3 (contract 4.17, mvk): NotPortedError stubs of T0.7 ----

// K/stepper.py:419-421
void PrinterRail::set_position(const std::vector<double>&) { throw NotPortedError("PrinterRail.set_position", 3); }

// K/stepper.py:309-311: the alias of steppers[0].get_commanded_position
double PrinterRail::get_commanded_position() const { throw NotPortedError("PrinterRail.get_commanded_position", 3); }

// K/stepper.py:309-311: the alias of steppers[0].calc_position_from_coord
double PrinterRail::calc_position_from_coord(const std::vector<double>&) { throw NotPortedError("PrinterRail.calc_position_from_coord", 3); }

}  // namespace ph::kc
